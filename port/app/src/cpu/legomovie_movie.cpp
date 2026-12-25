// The LEGO Movie: a decoder of its own for the movies' frames.
//
// The movies ("FMV!" files, 1280x720) are baseline Motion JPEG (ITU-T T.81) in which a macroblock may also be copied from the
// frame before (moved or not) or filled with one colour. The game decodes them on its main thread, and on the console that
// was 90 % of its time while a movie played.
//
// This is written for this port from the format: the bit buffer in registers, a table that gives a short AC code's run and
// value at once, blocks with nothing but a DC coefficient filled, and the AAN inverse DCT (Arai, Agui and Nakajima) four
// columns at a time in NEON. It fills the planes the game reads and leaves its decoder object as the game expects it
// (sub_8267A328(object, macroblock modes or null)); legomovie_movie_verify runs the game's too and compares the pixels.
#include "renut_pch.h"

#include "cpu/banjo_hot_guest.h"
#include "cpu/hot/banjo_hand_natives.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include <chrono>
#include <cstring>
#include <vector>

#if defined(__aarch64__)
#include <arm_neon.h>

REXCVAR_DEFINE_BOOL(legomovie_movie_native, true, "LEGO Movie",
                    "The movies' frames (Motion JPEG) decoded by a native decoder with the same result, not by the game's "
                    "recompiled one")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_INT32(legomovie_movie_verify, 0, "LEGO Movie",
                     "Diagnostic: every this many movie frames, decode the frame with the game's own decoder too and compare "
                     "the planes and the decoder's state (0: never)")
    .range(0, 100000)
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REX_EXTERN(__imp__sub_8267A328);

namespace {

using ::banjo::hand::detail::Straight;
using ::banjo::hot::Card;
using ::banjo::hot::Raw;

// Where the game keeps the decoder's state. Three components of 44 bytes; two sets of planes.
constexpr uint32_t kHuffman = 0, kHuffmanSize = 2304;  // dc 0, dc 1, ac 0, ac 1
constexpr uint32_t kBuffer = 9228, kBufferEnd = 9232;
constexpr uint32_t kDequant = 9252;  // 2 pointers to 64 floats
constexpr uint32_t kMcuX = 9260, kMcuY = 9264, kFrames = 9268 /* u16 */, kPlaneSet = 9270 /* u16 */;
constexpr uint32_t kComponent = 9272, kComponentSize = 44;
constexpr uint32_t kH = 0, kV = 4, kTq = 8 /* u16 */, kHd = 10 /* u16 */, kHa = 12 /* u16 */, kDcPred = 16, kStride = 28,
                   kPlanes = 36;  // from the component's start
constexpr uint32_t kCodeBuffer = 9448, kCodeBits = 9452, kComponents = 9456, kCounts = 9464;
constexpr uint32_t kDecoderSize = 9480;
// A Huffman table: the code index of each 10-bit prefix (255: longer), values, sizes, the end code of each length, and
// what to add to a code of that length for its index.
constexpr uint32_t kFast = 0, kValues = 1536, kSizes = 1792, kMaxCode = 2052, kDelta = 2124;

uint32_t Get32(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return __builtin_bswap32(v);
}
uint32_t Get16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
void Put32(uint8_t* p, uint32_t v) {
  v = __builtin_bswap32(v);
  std::memcpy(p, &v, 4);
}

constexpr uint8_t kNatural[64 + 16] = {
    0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13,
    6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31,
    39, 46, 53, 60, 61, 54, 47, 55, 62, 63, 0,  2,  0,  2,  0,  0,  0,  0,  0,  0,  0,  1,  0,  1,  0,  1};

struct Bits {
  const uint8_t* at;
  const uint8_t* end;
  uint32_t buffer = 0;
  int count = 0;
  // Bytes (0 past the end) until more than 24 bits are in.
  [[gnu::always_inline]] void Fill() {
    if (end - at >= 4) [[likely]] {
      const int bytes = (32 - count) >> 3;
      const uint32_t next = Get32(at);
      buffer = bytes == 4 ? next : (buffer << (8 * bytes)) | (next >> (32 - 8 * bytes));
      at += bytes;
      count += 8 * bytes;
      return;
    }
    while (count <= 24) {
      buffer = (buffer << 8) | (at < end ? *at++ : 0u);
      count += 8;
    }
  }
  [[gnu::always_inline]] uint32_t Take(int bits) {
    count -= bits;
    return (buffer >> count) & ((1u << bits) - 1u);
  }
  // A coefficient of that many bits (T.81, F.2.2.1: EXTEND).
  [[gnu::always_inline]] int Receive(int bits) {
    if (count < bits)
      Fill();
    const uint32_t v = Take(bits);
    return v >= (1u << (bits - 1)) ? int(v) : int(v) - (1 << bits) + 1;
  }
};

struct Table {
  const uint8_t* guest;
  uint32_t max_code[20];
  uint32_t delta[20];
  // For each 10-bit prefix: bits 0-7 the symbol, 8-15 the code's length (0: longer than 10 bits); with 'whole' set
  // (bit 31) the coefficient's bits are in the prefix too: 16-27 its value + 2048, 8-15 the length of both.
  uint32_t fast[1024];

  void Make(const uint8_t* g, bool ac) {
    guest = g;
    for (int s = 0; s < 18; ++s)
      max_code[s] = Get32(g + kMaxCode + 4 * s);
    max_code[18] = 0xFFFFFFFFu;
    for (int s = 0; s < 17; ++s)
      delta[s] = Get32(g + kDelta + 4 * s);
    delta[17] = delta[18] = 0;
    for (uint32_t i = 0; i < 1024; ++i) {
      const uint32_t k = g[kFast + i];
      if (k == 255) {
        fast[i] = 0;
        continue;
      }
      const uint32_t size = g[kSizes + k], symbol = g[kValues + k];
      fast[i] = symbol | (size << 8);
      const uint32_t bits = symbol & 15u;
      if (ac && bits != 0 && size + bits <= 10u) {
        const uint32_t v = (i >> (10u - size - bits)) & ((1u << bits) - 1u);
        const int value = v >= (1u << (bits - 1)) ? int(v) : int(v) - (1 << bits) + 1;
        fast[i] = symbol | ((size + bits) << 8) | (uint32_t(value + 2048) << 16) | 0x80000000u;
      }
    }
  }

  // A code longer than the table's prefix; the bit buffer holds at least 16 bits.
  [[gnu::noinline]] uint32_t Long(Bits& b) const {
    const uint32_t code = (b.buffer >> (b.count - 16)) & 0xFFFFu;
    int s = 11;
    while (code >= max_code[s])
      ++s;
    b.count -= s;
    const uint32_t index = ((b.buffer >> b.count) & (s < 17 ? (1u << s) - 1u : 0u)) + delta[s];
    return index < 256 ? guest[kValues + index] : 0u;
  }
};

// One block's coefficients, zeroed before; returns whether any but the first is set.
[[gnu::always_inline]] inline bool Block(Bits& b, const Table& dc, const Table& ac, int& prediction, int16_t* out) {
  if (b.count < 16)
    b.Fill();
  uint32_t e = dc.fast[(b.buffer >> (b.count - 10)) & 1023u];
  uint32_t symbol;
  if (e) [[likely]] {
    b.count -= int((e >> 8) & 0xFFu);
    symbol = e & 0xFFu;
  } else {
    symbol = dc.Long(b);
  }
  if (symbol)
    prediction += b.Receive(int(symbol));
  out[0] = int16_t(prediction);
  bool any = false;
  int k = 1;
  do {
    if (b.count < 16)
      b.Fill();
    e = ac.fast[(b.buffer >> (b.count - 10)) & 1023u];
    if (e & 0x80000000u) [[likely]] {
      b.count -= int((e >> 8) & 0xFFu);
      k += int((e >> 4) & 15u);
      out[kNatural[k++]] = int16_t(int((e >> 16) & 0xFFFu) - 2048);
      any = true;
      continue;
    }
    if (e) {
      b.count -= int(e >> 8);
      symbol = e & 0xFFu;
    } else {
      symbol = ac.Long(b);
    }
    const int bits = int(symbol & 15u);
    if (bits == 0) {
      if (symbol != 0xF0u)
        break;
      k += 16;
      continue;
    }
    k += int(symbol >> 4);
    out[kNatural[k++]] = int16_t(b.Receive(bits));
    any = true;
  } while (k < 64);
  return any;
}

// One dimension of the float AAN inverse DCT, with the usual constants; the odd part's one multiply-add is fused, as it is
// on the Xbox, so the pixels come out the same.
[[gnu::always_inline]] inline void Pass(float32x4_t r[8]) {
  const float32x4_t even10 = vaddq_f32(r[0], r[4]), even11 = vsubq_f32(r[0], r[4]);
  const float32x4_t even13 = vaddq_f32(r[2], r[6]);
  const float32x4_t even12 = vsubq_f32(vmulq_n_f32(vsubq_f32(r[2], r[6]), 1.4142135381698608f), even13);
  const float32x4_t e0 = vaddq_f32(even10, even13), e3 = vsubq_f32(even10, even13);
  const float32x4_t e1 = vaddq_f32(even11, even12), e2 = vsubq_f32(even11, even12);
  const float32x4_t z10 = vsubq_f32(r[5], r[3]), z13 = vaddq_f32(r[5], r[3]);
  const float32x4_t z12 = vsubq_f32(r[1], r[7]), z11 = vaddq_f32(r[1], r[7]);
  const float32x4_t z5 = vmulq_n_f32(vaddq_f32(z10, z12), 1.8477590084075928f);
  const float32x4_t o7 = vaddq_f32(z11, z13);
  const float32x4_t odd11 = vmulq_n_f32(vsubq_f32(z11, z13), 1.4142135381698608f);
  const float32x4_t odd12 = vfmaq_f32(z5, z10, vdupq_n_f32(-2.613126039505005f));
  const float32x4_t odd10 = vsubq_f32(vmulq_n_f32(z12, 1.0823922157287598f), z5);
  const float32x4_t o6 = vsubq_f32(odd12, o7), o5 = vsubq_f32(odd11, o6), o4 = vaddq_f32(odd10, o5);
  r[0] = vaddq_f32(e0, o7);
  r[7] = vsubq_f32(e0, o7);
  r[1] = vaddq_f32(e1, o6);
  r[6] = vsubq_f32(e1, o6);
  r[2] = vaddq_f32(e2, o5);
  r[5] = vsubq_f32(e2, o5);
  r[4] = vaddq_f32(e3, o4);
  r[3] = vsubq_f32(e3, o4);
}

[[gnu::always_inline]] inline void Transpose(const float32x4_t in[4], float32x4_t out[4]) {
  const float32x4_t a = vzip1q_f32(in[0], in[2]), b = vzip2q_f32(in[0], in[2]);
  const float32x4_t c = vzip1q_f32(in[1], in[3]), d = vzip2q_f32(in[1], in[3]);
  out[0] = vzip1q_f32(a, c);
  out[1] = vzip2q_f32(a, c);
  out[2] = vzip1q_f32(b, d);
  out[3] = vzip2q_f32(b, d);
}

// (int(v) >> 3) + 128, clamped to a byte. No saturating instruction: they are slow under an emulator.
[[gnu::always_inline]] inline uint16x4_t Level(float32x4_t v) {
  const int32x4_t i = vaddq_s32(vshrq_n_s32(vcvtq_s32_f32(v), 3), vdupq_n_s32(128));
  return vmovn_u32(vreinterpretq_u32_s32(vminq_s32(vmaxq_s32(i, vdupq_n_s32(0)), vdupq_n_s32(255))));
}

void InverseDct(const int16_t* c, const float* q, uint8_t* out, size_t stride) {
  float32x4_t left[8], right[8];
  int16x8_t rest = vdupq_n_s16(0);
  for (int i = 0; i < 8; ++i) {
    const int16x8_t row = vld1q_s16(c + 8 * i);
    rest = vorrq_s16(rest, row);
    left[i] = vmulq_f32(vcvtq_f32_s32(vmovl_s16(vget_low_s16(row))), vld1q_f32(q + 8 * i));
    right[i] = vmulq_f32(vcvtq_f32_s32(vmovl_high_s16(row)), vld1q_f32(q + 8 * i + 4));
  }
  Pass(left);
  if (vget_lane_u64(vreinterpret_u64_s16(vget_high_s16(rest)), 0) != 0) {
    Pass(right);
  } else {
    for (float32x4_t& r : right)
      r = vdupq_n_f32(0.0f);
  }
  for (int half = 0; half < 8; half += 4) {
    float32x4_t v[8];
    Transpose(left + half, v);
    Transpose(right + half, v + 4);
    Pass(v);
    float32x4_t a[4], b[4];
    Transpose(v, a);
    Transpose(v + 4, b);
    for (int i = 0; i < 4; ++i)
      vst1_u8(out + stride * size_t(half + i), vmovn_u16(vcombine_u16(Level(a[i]), Level(b[i]))));
  }
}

struct Plane {
  uint8_t* now;
  const uint8_t* before;
  uint32_t guest;
  int32_t stride;
};

[[gnu::always_inline]] inline void CopyBlock(const Plane& p, int x, int y, int dx, int dy, int size) {
  uint8_t* to = p.now + ptrdiff_t(p.stride) * y + x;
  const uint8_t* from = p.before + ptrdiff_t(p.stride) * (y - dy) + (x - dx);
  for (int i = 0; i < size; ++i, to += p.stride, from += p.stride)
    std::memcpy(to, from, size_t(size));
}
[[gnu::always_inline]] inline void FillBlock(const Plane& p, int x, int y, uint8_t value, int size) {
  uint8_t* to = p.now + ptrdiff_t(p.stride) * y + x;
  for (int i = 0; i < size; ++i, to += p.stride)
    std::memset(to, value, size_t(size));
}

// False: something is not as this decoder expects it (nothing has been written).
bool DecodeScan(uint8_t* base, uint32_t decoder, uint32_t modes_va) {
  if (!Straight(decoder, kDecoderSize))
    return false;
  uint8_t* const z = Raw(base, decoder);
  const int mcu_x = int(Get32(z + kMcuX)), mcu_y = int(Get32(z + kMcuY)), components = int(Get32(z + kComponents));
  const uint32_t set = Get16(z + kPlaneSet);
  const uint32_t data = Get32(z + kBuffer), data_end = Get32(z + kBufferEnd);
  if (mcu_x <= 0 || mcu_y <= 0 || mcu_x > 256 || mcu_y > 256 || components < 1 || components > 3 || set > 1 ||
      data_end < data || !Straight(data, data_end - data + 1))
    return false;

  static thread_local Table tables[4];
  static thread_local float dequant[2][64];
  struct Component {
    int h, v, prediction = 0;
    const float* q;
    const Table *dc, *ac;
    Plane plane;
  } component[3];
  for (int i = 0; i < components; ++i) {
    const uint8_t* c = z + kComponent + kComponentSize * i;
    Component& to = component[i];
    to.h = int(Get32(c + kH));
    to.v = int(Get32(c + kV));
    const uint32_t tq = Get16(c + kTq), hd = Get16(c + kHd), ha = Get16(c + kHa);
    if (to.h < 1 || to.h > 4 || to.v < 1 || to.v > 4 || tq > 1 || hd > 1 || ha > 1)
      return false;
    to.q = dequant[tq];
    to.dc = &tables[hd];
    to.ac = &tables[2 + ha];
    to.plane.stride = int32_t(Get32(c + kStride));
    to.plane.guest = Get32(c + kPlanes + 4 * set);
    const uint32_t before = Get32(c + kPlanes + 4 * (set ^ 1));
    const uint32_t bytes = uint32_t(to.plane.stride) * uint32_t(mcu_y * to.v * 8);
    if (to.plane.stride < mcu_x * to.h * 8 || to.plane.stride > 8192 || !to.plane.guest || !Straight(to.plane.guest, bytes))
      return false;
    if (modes_va && (!before || !Straight(before, bytes)))
      return false;
    to.plane.now = Raw(base, to.plane.guest);
    to.plane.before = before ? Raw(base, before) : nullptr;
  }
  if (modes_va && (components != 3 || !Straight(modes_va, uint32_t(mcu_x * mcu_y))))
    return false;
  for (int i = 0; i < 2; ++i) {
    const uint32_t q = Get32(z + kDequant + 4 * i);
    if (!q || !Straight(q, 256))
      return false;
    const uint8_t* from = Raw(base, q);
    for (int k = 0; k < 64; ++k) {
      const uint32_t word = Get32(from + 4 * k);
      std::memcpy(&dequant[i][k], &word, 4);
    }
  }
  for (int i = 0; i < 4; ++i)
    tables[i].Make(z + kHuffman + kHuffmanSize * i, i >= 2);

  const uint8_t* modes = modes_va ? Raw(base, modes_va) : nullptr;
  const bool copies = int16_t(Get16(z + kFrames) - 1u) != 0;  // the first frame's skipped blocks have none before them
  uint32_t blocks = 0, moved = 0, skipped = 0, filled = 0;
  Bits b;
  b.at = Raw(base, data);
  b.end = b.at + (data_end - data);
  const uint8_t* const start = b.at;
  alignas(16) int16_t c[64 + 16];
  for (int my = 0; my < mcu_y; ++my) {
    for (int mx = 0; mx < mcu_x; ++mx) {
      const int mode = modes ? *modes++ : 255;
      if (mode == 255) {
        for (int i = 0; i < components; ++i) {
          Component& p = component[i];
          for (int y = 0; y < p.v; ++y) {
            for (int x = 0; x < p.h; ++x) {
              std::memset(c, 0, 128);
              const bool any = Block(b, *p.dc, *p.ac, p.prediction, c);
              uint8_t* to = p.plane.now + ptrdiff_t(p.plane.stride) * ((my * p.v + y) * 8) + (mx * p.h + x) * 8;
              if (any) {
                InverseDct(c, p.q, to, size_t(p.plane.stride));
              } else {
                const int level = (vcvts_s32_f32(float(c[0]) * p.q[0]) >> 3) + 128;
                const uint8x8_t value = vdup_n_u8(uint8_t(level < 0 ? 0 : level > 255 ? 255 : level));
                for (int row = 0; row < 8; ++row, to += p.plane.stride)
                  vst1_u8(to, value);
              }
              ++blocks;
            }
          }
        }
      } else if (mode == 0) {
        if (copies) {
          CopyBlock(component[0].plane, mx * 16, my * 16, 0, 0, 16);
          CopyBlock(component[1].plane, mx * 8, my * 8, 0, 0, 8);
          CopyBlock(component[2].plane, mx * 8, my * 8, 0, 0, 8);
        }
        ++skipped;
      } else if (mode == 1) {
        if (b.count < 5)
          b.Fill();
        int dx = int(b.Take(5));
        if (b.count < 5)
          b.Fill();
        int dy = int(b.Take(5));
        dx = dx > 15 ? dx - 32 : dx;
        dy = dy > 15 ? dy - 32 : dy;
        CopyBlock(component[0].plane, mx * 16, my * 16, dx, dy, 16);
        CopyBlock(component[1].plane, mx * 8, my * 8, dx >> 1, dy >> 1, 8);
        CopyBlock(component[2].plane, mx * 8, my * 8, dx >> 1, dy >> 1, 8);
        ++moved;
      } else if (mode == 2) {
        uint8_t value[3];
        for (uint8_t& v : value) {
          if (b.count < 8)
            b.Fill();
          v = uint8_t(b.Take(8));
        }
        FillBlock(component[0].plane, mx * 16, my * 16, value[0], 16);
        FillBlock(component[1].plane, mx * 8, my * 8, value[1], 8);
        FillBlock(component[2].plane, mx * 8, my * 8, value[2], 8);
        ++filled;
      }
    }
  }
  for (int i = 0; i < components; ++i) {
    const Component& p = component[i];
    Put32(z + kComponent + kComponentSize * i + kDcPred, uint32_t(p.prediction));
    Card(base, p.plane.guest, uint32_t(p.plane.stride) * uint32_t(mcu_y * p.v * 8));
  }
  for (int i = components; i < 3; ++i)
    Put32(z + kComponent + kComponentSize * i + kDcPred, 0);
  Put32(z + kBuffer, data + uint32_t(b.at - start));
  Put32(z + kCodeBuffer, b.buffer);
  Put32(z + kCodeBits, uint32_t(b.count));
  Put32(z + kCounts, blocks);
  Put32(z + kCounts + 4, moved);
  Put32(z + kCounts + 8, skipped);
  Put32(z + kCounts + 12, filled);
  Card(base, decoder + kBuffer, kDecoderSize - kBuffer);
  return true;
}

// The frame decoded by both: the native result kept aside, the decoder and the planes put back, then the game's.
void Verify(PPCContext& __restrict ctx, uint8_t* base, uint32_t decoder, uint32_t modes) {
  uint8_t* z = Raw(base, decoder);
  const std::vector<uint8_t> state(z, z + kDecoderSize);
  struct Copy {
    uint8_t* at;
    std::vector<uint8_t> before, native;
  } planes[3];
  const uint32_t set = Get16(z + kPlaneSet), mcu_y = Get32(z + kMcuY), components = Get32(z + kComponents);
  if (components > 3 || set > 1 || mcu_y > 256)
    return __imp__sub_8267A328(ctx, base);
  for (uint32_t i = 0; i < components; ++i) {
    const uint8_t* c = z + kComponent + kComponentSize * i;
    const size_t bytes = size_t(Get32(c + kStride)) * mcu_y * Get32(c + kV) * 8;
    planes[i].at = Raw(base, Get32(c + kPlanes + 4 * set));
    planes[i].before.assign(planes[i].at, planes[i].at + bytes);
  }
  const bool done = DecodeScan(base, decoder, modes);
  const std::vector<uint8_t> native_state(z, z + kDecoderSize);
  for (uint32_t i = 0; i < components; ++i) {
    planes[i].native.assign(planes[i].at, planes[i].at + planes[i].before.size());
    std::memcpy(planes[i].at, planes[i].before.data(), planes[i].before.size());
  }
  std::memcpy(z, state.data(), state.size());
  __imp__sub_8267A328(ctx, base);
  static uint32_t frames = 0, bad = 0;
  ++frames;
  size_t differ = 0, first = 0, state_differ = 0;
  int worst = 0;
  if (done) {
    for (uint32_t i = 0; i < components; ++i)
      for (size_t k = 0; k < planes[i].native.size(); ++k)
        if (const int d = int(planes[i].native[k]) - int(planes[i].at[k])) {
          if (!differ++)
            first = (size_t(i) << 28) | k;
          worst = std::max(worst, d < 0 ? -d : d);
        }
    for (size_t k = 0; k < kDecoderSize; ++k)
      state_differ += native_state[k] != z[k];
  }
  if (!done || differ || state_differ)
    ++bad;
  if (bad <= 8 || (frames & 63) == 0)
    REXLOG_INFO("[movie] verify {}: {}, {} pixels differ (first {:X}, by up to {}), {} bytes of the decoder; {} of {} frames "
                "not the same so far", frames, done ? "decoded" : "NOT decoded natively", differ, first, worst, state_differ,
                bad, frames);
}

}  // namespace

REX_HOOK_RAW(sub_8267A328) {
  static const bool native = REXCVAR_GET(legomovie_movie_native);
  static const int verify = REXCVAR_GET(legomovie_movie_verify);
  const uint32_t decoder = ctx.r3.u32, modes = ctx.r4.u32;
  if (!native)
    return __imp__sub_8267A328(ctx, base);
  static uint32_t frame = 0;
  if (verify > 0 && frame++ % uint32_t(verify) == 0) {
    Verify(ctx, base, decoder, modes);
    return;
  }
  const auto t0 = std::chrono::steady_clock::now();
  if (!DecodeScan(base, decoder, modes)) [[unlikely]] {
    static uint32_t logged = 0;
    if (logged++ < 4)
      REXLOG_WARN("[movie] a frame the native decoder does not take (decoder {:08X}): the game's own", decoder);
    __imp__sub_8267A328(ctx, base);
    return;
  }
  ctx.r3.u64 = 1;
  static uint64_t frames = 0, ns = 0;
  ns += uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
  if (++frames == 1 || frames % 300 == 0)
    REXLOG_INFO("[movie] {} frames decoded natively, {:.2f} ms each on average", frames, double(ns) / 1e6 / double(frames));
}
#endif  // __aarch64__
