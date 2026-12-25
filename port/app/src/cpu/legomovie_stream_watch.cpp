// The LEGO Movie, a diagnostic: the compressed file stream (one object, 0x8357D8D8 points to it) when it stands still.
//
// A thread that reads a packed file (sub_825349E8) takes unpacked blocks by number from a list. One thread reads packed
// blocks (sub_82537B78), two unpack them (sub_82534E08). When a block never comes, the taker waits for ever and so does the
// loading screen; this prints the object once a block that should come has not for some seconds.
#include "renut_pch.h"

#include "cpu/banjo_hot_guest.h"
#include "cpu/hot/banjo_hand_natives.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include <chrono>
#include <string>

#include <fmt/format.h>

REXCVAR_DEFINE_INT32(legomovie_stream_watch_s, 3, "LEGO Movie",
                     "Diagnostic: log the state of the game's packed file stream when a block it waits for has not come for "
                     "this many seconds (0: off)")
    .range(0, 600)
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace legomovie {

// From D3DDevice_Swap, each frame.
void StreamWatch(uint8_t* base) {
  static const int limit = REXCVAR_GET(legomovie_stream_watch_s);
  if (limit <= 0)
    return;
  const auto word = [base](uint32_t va) {
    uint32_t v;
    std::memcpy(&v, ::banjo::hot::Raw(base, va), 4);
    return __builtin_bswap32(v);
  };
  const uint32_t s = word(0x8357D8D8u);
  if (s < 0x10000u || (s & 3u))
    return;
  const uint32_t file = word(s + 16);
  if (file < 0x10000u || (file & 3u))
    return;
  const uint32_t next = word(s + 5 * 65536 + 61988), taken = word(s + 5 * 65536 + 61992);
  using clock = std::chrono::steady_clock;
  static uint64_t last = 0;
  static clock::time_point since = clock::now();
  static bool told = false;
  static uint32_t streams = 0;
  const uint64_t state = (uint64_t(next) << 32) ^ taken ^ (uint64_t(file) << 20) ^ (uint64_t(word(s + 28)) << 8);
  if (state != last) {
    if (told)
      REXLOG_INFO("[stream] moves again after {:.1f} s", std::chrono::duration<double>(clock::now() - since).count());
    last = state;
    since = clock::now();
    told = false;
    ++streams;
    return;
  }
  if (told || taken >= word(file + 28) || clock::now() - since < std::chrono::seconds(limit))
    return;
  told = true;
  const auto list = [&](uint32_t at) {
    std::string out = fmt::format("{} [", int32_t(word(at + 128)));
    for (uint32_t i = 0; i < std::min(word(at + 128), 8u); ++i) {
      const uint32_t b = word(at + 4 * i);
      out += b ? fmt::format("{:08X}:#{} {}/{} at {:08X}, ", b, int32_t(word(b)), word(b + 16), word(b + 12), word(b + 8))
               : std::string("0, ");
    }
    return out + "] signalled " + std::to_string(int32_t(word(at + 136)));
  };
  const uint32_t t = s + 5 * 65536;
  REXLOG_WARN("[stream] stands still for {} s: object {:08X}, file {:08X} (start {:X}{:08X}, at {:X}{:08X}, {} packed bytes, "
              "{} unpacked, packing {}), reader at {:X}{:08X}, its next block #{}; the taker wants #{} and has {} bytes; idle "
              "readers {}, paused {}, pause flag {}, cancel flag {}; free packed buffers {} (signalled {}), free unpacked {} "
              "(signalled {})",
              limit, s, file, word(file + 8), word(file + 12), word(file + 16), word(file + 20), word(file + 24),
              word(file + 28), word(file + 40), word(s + 24), word(s + 28), int32_t(word(s + 288)), int32_t(next), taken,
              int32_t(word(t + 61996)), int32_t(word(t + 62000)), int32_t(word(t + 62004)), int32_t(word(t + 62008)),
              int32_t(word(s + 808)), int32_t(word(s + 816)), int32_t(word(t + 61780)), int32_t(word(t + 61788)));
  REXLOG_WARN("[stream] packed blocks to do: {}", list(s + 848));
  REXLOG_WARN("[stream] unpacked blocks: {}", list(t + 61820));
}

}  // namespace legomovie
