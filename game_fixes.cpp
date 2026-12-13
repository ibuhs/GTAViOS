// GTA V: game-specific host code.
//
// Every address belongs to default.xex 0.0.0.9 of the Play disc (title 545408A7, media 79E465C5),
// as pinned in disc-manifest.json.

#include "gtav_pch.h"

#include <sched.h>
#include <time.h>

#include <array>
#include <chrono>

#include <rex/logging/log_category.h>

#include "frame_threads.h"

// Direct3D's waits for the GPU (ring buffer space, fences, resources) call this check in a loop.
// Its pause of 32 db16cyc instructions, about 2,000 cycles on the console, translates to nothing,
// so a waiting thread would spin a whole core. A check that says "keep waiting" yields for the
// first millisecond of a wait and then sleeps 0.1 ms. r3 is the wait record, +20 its starting time.
REX_EXTERN(__imp__sub_82220140);
REX_HOOK_RAW(sub_82220140) {
  using Clock = std::chrono::steady_clock;
  thread_local u32 wait_record = 0;
  thread_local u32 wait_started_tb = 0;
  thread_local Clock::time_point wait_started;
  const u32 record = ctx.r3.u32;
  __imp__sub_82220140(ctx, base);
  if (ctx.r3.u32 == 0) {
    return;
  }
  const u32 started_tb = REX_LOAD_U32(record + 20);
  const auto now = Clock::now();
  if (record != wait_record || started_tb != wait_started_tb) {
    wait_record = record;
    wait_started_tb = started_tb;
    wait_started = now;
  }
  if (now - wait_started < std::chrono::milliseconds(1)) {
    sched_yield();
  } else {
    const timespec pause = {0, 100000};
    nanosleep(&pause, nullptr);
  }
}

// XamSwapDisc(disc, event, strings), through the game's wrapper. The game asks for disc 2 on every
// start once it has found the Install disc's packages. Its caller (sub_8299BD70) treats the answer
// 87 (invalid parameter) as "that disc is already in the drive" and goes on at once.
// ReXGlue's XamSwapDisc only returns success, so the game showed "Please insert disc 2" and waited
// for an event nobody signals. This port always runs from disc 2.
REX_EXTERN(__imp__sub_8364D6C8);
REX_HOOK_RAW(sub_8364D6C8) {
  constexpr u32 kAlreadyInDrive = 87;
  const u32 disc = ctx.r3.u32 & 0xFF;
  if (disc == 2) {
    REXLOG_INFO("XamSwapDisc(2): disc 2 is in the drive");
    ctx.r3.u64 = kAlreadyInDrive;
    return;
  }
  REXLOG_ERROR("XamSwapDisc({}): only disc 2 is available", disc);
  __imp__sub_8364D6C8(ctx, base);
}

// Streamed sound (cutscenes, dialogue, radio, ambience) arrives in packets, each with its own XMA
// context. The console's decoder writes 512 samples for every frame, the first frame included.
// ReXGlue's decoder writes nothing for the first frame. The game counts samples (decoder update
// sub_83140340) and frees a packet only when its whole count has come out, so a packet that plays
// to its end stayed one frame short for good: the sound froze, the packet after it never started,
// and the story stopped at the second cutscene, which waits for the first one's sound to end.
//
// XMAPlaybackResumePlayback, from the function that starts a packet (sub_83140060): puts the
// missing first frame into the output buffer as silence. A start position inside a frame skips
// 0-3 subframes of 128 samples (XMAPlaybackSetDecodePosition), and the game counts those as
// already done, so the silence is that much shorter. What follows lands where the console puts it.
REX_EXTERN(__imp__sub_836A95B0);
REX_HOOK_RAW(sub_836A95B0) {
  constexpr u32 kStartPacketReturn = 0x831402E0;
  constexpr u32 kContextIsLocal = 0x20000;
  constexpr u32 kSubframesPerFrame = 4;
  constexpr u32 kBlockBytes = 256;  // one subframe of one channel
  const u32 playback = ctx.r3.u32;
  if (static_cast<u32>(ctx.lr) == kStartPacketReturn && REX_LOAD_U32(playback) == 1 &&
      (REX_LOAD_U32(playback + 4) & kContextIsLocal)) {
    const u32 context = REX_LOAD_U32(playback + 8);
    const u32 word0 = REX_LOAD_U32(context);
    const u32 word1 = REX_LOAD_U32(context + 4);
    const u32 skipped = (word1 >> 24) & 7;
    const u32 channels = 1 + ((word1 >> 29) & 1);
    const u32 capacity = (word0 >> 22) & 31;
    const u32 written = word0 >> 27;
    const u32 blocks = skipped < kSubframesPerFrame ? (kSubframesPerFrame - skipped) * channels : 0;
    if (written == 0 && blocks < capacity) {
      const u32 output = REX_LOAD_U32(context + 68);
      for (u32 offset = 0; offset < blocks * kBlockBytes; offset += 4) {
        REX_STORE_U32(output + offset, 0);
      }
      REX_STORE_U32(context, word0 | (blocks << 27));
    }
  }
  __imp__sub_836A95B0(ctx, base);
}

// The decoder update's copy of decoded samples into the sound's ring: r3 the ring, which is 8 bytes
// into the decoder, r4 the samples (16-bit, mono), r5 their size in bytes. A packet that continues
// another one starts 384 samples in, 128 samples before the first decoded one, so the silence above
// would be heard as a gap of about 3 ms in every such join. Draws a straight line across it.
REX_EXTERN(__imp__sub_826B4608);
REX_HOOK_RAW(sub_826B4608) {
  constexpr u32 kDecoderUpdateReturn = 0x83140628;
  constexpr u32 kContinuedStart = 384;
  constexpr u32 kFrameSamples = 512;
  const u32 ring = ctx.r3.u32;
  if (static_cast<u32>(ctx.lr) == kDecoderUpdateReturn) {
    const u32 decoder = ring - 8;
    const u32 packet = decoder + 2632 + 40 * (REX_LOAD_U32(decoder + 2712) & 1);
    const u32 gap = kFrameSamples - kContinuedStart;
    const u32 samples = ctx.r4.u32;
    const u32 size = REX_LOAD_U32(ring + 4);
    if (REX_LOAD_U32(packet + 12) == kContinuedStart &&
        REX_LOAD_U32(packet + 20) == kContinuedStart && REX_LOAD_U32(ring + 16) >= 2 && size >= 2) {
      const u32 count = ctx.r5.u32 / 2;
      const u32 last = (REX_LOAD_U32(ring + 12) + size - 2) % size;
      const i32 from = static_cast<i16>(REX_LOAD_U16(REX_LOAD_U32(ring) + last));
      const i32 to = count > gap ? static_cast<i16>(REX_LOAD_U16(samples + gap * 2)) : 0;
      for (u32 i = 0; i < gap && i < count; ++i) {
        const i32 step = static_cast<i32>(i + 1);
        const i32 value = from + (to - from) * step / static_cast<i32>(gap + 1);
        REX_STORE_U16(samples + i * 2, static_cast<u16>(value));
      }
    }
  }
  __imp__sub_826B4608(ctx, base);
}

// D3DDevice_Swap, where a picture is handed to the renderer. Only measures: one log line for every
// 300 pictures says how many came 31 to 36 ms after the one before. The game paces itself evenly, so
// it has no use for the hold that GTA IV and Max Payne 3 needed.
REX_EXTERN(__imp__sub_822D41E8);
REX_HOOK_RAW(sub_822D41E8) {
  using Clock = std::chrono::steady_clock;
  static Clock::time_point last = Clock::now();
  static std::array<u32, 5> gaps = {};
  static u32 pictures = 0;
  const auto now = Clock::now();
  const double ms = std::chrono::duration<double, std::milli>(now - last).count();
  last = now;
  ++gaps[ms < 25 ? 0 : ms < 31 ? 1 : ms <= 36 ? 2 : ms <= 50 ? 3 : 4];
  if (++pictures % 300 == 0) {
    REXLOG_INFO("Pacing: ms between pictures: under 25: {}, to 31: {}, 31 to 36: {}, to 50: {}, over: {}",
                gaps[0], gaps[1], gaps[2], gaps[3], gaps[4]);
    gaps.fill(0);
  }
  __imp__sub_822D41E8(ctx, base);
}

// The threads of a frame and its sound, marked as each starts (see frame_threads.h).

// The main thread's own start function.
REX_EXTERN(__imp__sub_82232F00);
REX_HOOK_RAW(sub_82232F00) {
  gtav::MarkFrameThread("main");
  __imp__sub_82232F00(ctx, base);
}

// Every thread the engine makes starts here; r3 is its record, +0 the function to run. Loading,
// network and path-finding threads stay as they are.
REX_EXTERN(__imp__sub_831955A8);
REX_HOOK_RAW(sub_831955A8) {
  struct Thread {
    u32 function;
    const char* what;
  };
  static constexpr std::array<Thread, 8> kFrameThreads{{
      {0x83483158, "render"},
      {0x83197450, "worker"},
      {0x83194AE0, "scheduler"},
      {0x8299BAE0, "control manager"},
      {0x82EFB9F8, "particles"},
      {0x82918BB0, "post-scan helper"},
      {0x83166328, "audio engine"},
      {0x827522E0, "audio update"},
  }};
  const u32 function = REX_LOAD_U32(ctx.r3.u32);
  for (const Thread& thread : kFrameThreads) {
    if (thread.function == function) {
      gtav::MarkFrameThread(thread.what);
      break;
    }
  }
  __imp__sub_831955A8(ctx, base);
}

// XAudio2's mixing thread, the busiest of all: it decodes, mixes and filters every sound.
REX_EXTERN(__imp__sub_83670AD8);
REX_HOOK_RAW(sub_83670AD8) {
  gtav::MarkFrameThread("audio mixer");
  __imp__sub_83670AD8(ctx, base);
}

// XAudio2's output callback, which submits a finished 5.3 ms of sound. Runs on the runtime's
// audio thread.
REX_EXTERN(__imp__sub_83674850);
REX_HOOK_RAW(sub_83674850) {
  thread_local bool marked = false;
  if (!marked) {
    marked = true;
    gtav::MarkFrameThread("audio output");
  }
  __imp__sub_83674850(ctx, base);
}
