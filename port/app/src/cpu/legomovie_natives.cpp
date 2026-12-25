// The LEGO Movie: the memory functions of the game's C runtime, native. The guest's own are scalar loops (8 bytes a load
// and store, each store with its card), called from about 2,600 places. A function is replaced by the strong symbol of its
// name; tools/check_hook_calls.py --fix sends the callers that go straight to the original through it.
//
// r3 (the destination) comes back as it was, as from the originals; the other registers they write are volatile.
#include "renut_pch.h"

#include "cpu/banjo_hot_guest.h"
#include "cpu/hot/banjo_hand_natives.h"

#include <cstring>

REX_EXTERN(__imp__sub_82FDF2C0);
REX_EXTERN(__imp__sub_82FE0140);
REX_EXTERN(__imp__sub_82FE1120);

using ::banjo::hand::detail::Straight;
using ::banjo::hot::Card;
using ::banjo::hot::Raw;

// void *memcpy(void *dst, const void *src, size_t n)
REX_HOOK_RAW(sub_82FDF2C0) {
  const uint32_t dst = ctx.r3.u32, src = ctx.r4.u32, n = ctx.r5.u32;
  if (n == 0u || dst == src)
    return;
  // The guest's copies forward: a destination inside the source gets bytes it has already copied. Left to the original.
  if (dst - src < n || !Straight(dst, n) || !Straight(src, n)) [[unlikely]] {
    __imp__sub_82FDF2C0(ctx, base);
    return;
  }
  std::memcpy(Raw(base, dst), Raw(base, src), n);
  Card(base, dst, n);
}

// void *memset(void *dst, int value, size_t n)
REX_HOOK_RAW(sub_82FE0140) {
  const uint32_t dst = ctx.r3.u32, n = ctx.r5.u32;
  if (n == 0u)
    return;
  if (!Straight(dst, n)) [[unlikely]] {
    __imp__sub_82FE0140(ctx, base);
    return;
  }
  std::memset(Raw(base, dst), int(ctx.r4.u32 & 0xFFu), n);
  Card(base, dst, n);
}

// void *memmove(void *dst, const void *src, size_t n)
REX_HOOK_RAW(sub_82FE1120) {
  const uint32_t dst = ctx.r3.u32, src = ctx.r4.u32, n = ctx.r5.u32;
  if (n == 0u || dst == src)
    return;
  if (!Straight(dst, n) || !Straight(src, n)) [[unlikely]] {
    __imp__sub_82FE1120(ctx, base);
    return;
  }
  std::memmove(Raw(base, dst), Raw(base, src), n);
  Card(base, dst, n);
}

// ---- The packed file stream's unpacking threads -----------------------------------------------------------------------
//
// One thread reads packed blocks into 16 buffers, two unpack them into 18, and the thread that reads the file takes the
// unpacked ones in the order of their numbers. An unpacking thread takes the lowest block off the list and waits for a free
// output buffer after that. When it is held up between the two, the other one fills every output buffer with later blocks:
// the reader waits for the block the first thread holds, the first thread for a buffer only the reader can free, and the
// loading screen never ends (block #131 held, #132-#149 done, 2026-12-24). The Xbox gives each of them a hardware thread and
// hands a semaphore's unit to the thread that has waited longest, so it does not happen there; with three cores for
// everything it does.
//
// Here the wait for a block also waits for an output buffer, before the block is taken, so the lowest block outstanding
// always has a buffer; the wait for the buffer that comes later finds it done. The threads' own code stays the game's.
REX_EXTERN(__imp__sub_82534268);  // takes a block off a list, once its semaphore has a unit
REX_EXTERN(__imp__sub_83135B58);  // WaitForSingleObject(handle, milliseconds)
REX_EXTERN(__imp__sub_83136238);  // ReleaseSemaphore(handle, count, previous)

namespace {

constexpr uint32_t kTaking = 0x82534E6C, kWaitingForBuffer = 0x82534E98;  // an unpacking thread's calls return there
constexpr uint32_t kPackedList = 848, kBufferSemaphore = 1016 + 5 * 65536 + 60768;  // in the stream object

thread_local uint32_t g_buffer_semaphore = 0;  // its address while an unpacking thread takes a block, else 0
thread_local bool g_has_buffer = false;        // a buffer's unit is this thread's already

}  // namespace

REX_HOOK_RAW(sub_82534268) {
  g_buffer_semaphore = uint32_t(ctx.lr) == kTaking ? ctx.r3.u32 - kPackedList + kBufferSemaphore : 0;
  __imp__sub_82534268(ctx, base);
  g_buffer_semaphore = 0;
}

REX_HOOK_RAW(sub_83135B58) {
  if (!g_buffer_semaphore) [[likely]] {
    if (g_has_buffer && uint32_t(ctx.lr) == kWaitingForBuffer) {
      g_has_buffer = false;
      ctx.r3.u64 = 0;  // WAIT_OBJECT_0
      return;
    }
    __imp__sub_83135B58(ctx, base);
    return;
  }
  uint32_t buffers;
  std::memcpy(&buffers, Raw(base, g_buffer_semaphore), 4);
  buffers = __builtin_bswap32(buffers);
  const uint64_t blocks = ctx.r3.u64, milliseconds = ctx.r4.u64, lr = ctx.lr;
  if (g_has_buffer) {  // the list was empty after the last wait (a reset took the block back): the buffer goes back too
    g_has_buffer = false;
    ctx.r3.u64 = buffers;
    ctx.r4.u64 = 1;
    ctx.r5.u64 = 0;
    __imp__sub_83136238(ctx, base);
    ctx.r3.u64 = blocks;
    ctx.r4.u64 = milliseconds;
    ctx.lr = lr;
  }
  __imp__sub_83135B58(ctx, base);
  const uint64_t result = ctx.r3.u64;
  ctx.r3.u64 = buffers;
  ctx.r4.u64 = 0xFFFFFFFFu;
  ctx.lr = lr;
  __imp__sub_83135B58(ctx, base);
  g_has_buffer = true;
  ctx.r3.u64 = result;
}
