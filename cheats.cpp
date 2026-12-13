// Runs GTA V's own cheats on request.
//
// The game keeps the last 20 gamepad buttons as letters (sub_8244D238) and the hash of the last 6
// to 19 of them. Its cheat script asks every frame, for each cheat, whether a hash has just been
// entered (the script function HAS_CHEAT_WITH_HASH_BEEN_ACTIVATED, through sub_827AC7F0). A request
// answers that question once with yes. Everything after it is the game's own: the checks whether
// the cheat is allowed now, its effect, its message, and switching achievements off.
//
// Addresses belong to default.xex 0.0.0.9 (title 545408A7, media 79E465C5).

#include "cheats.h"

#include "gtav_pch.h"

#include <atomic>
#include <chrono>
#include <cstring>

#include <rex/logging/log_category.h>

namespace gtav {
namespace {

constexpr Cheat kCheats[] = {
    {"Player", "Max health and armor", "", "B1Y4AXBRX111"},
    {"Player", "Give weapons", "", "Y4L1ARYDX111"},
    {"Player", "Give parachute", "", "LR12344LLR1"},
    {"Player", "Recharge special ability", "", "AAX31ARLA"},
    {"Player", "Lower wanted level", "One star", "33B4RLRLRL"},
    {"Player", "Raise wanted level", "One star", "33B4LRLRLR"},
    {"Powers", "Invincibility", "Five minutes; again to turn off", "RARLR3RLAY"},
    {"Powers", "Fast run", "Again to turn off", "YLRR21X"},
    {"Powers", "Fast swim", "Again to turn off", "LL1RR4L2R"},
    {"Powers", "Super jump", "Hold jump; again to turn off", "LLYYRRLRX34"},
    {"Powers", "Explosive melee attacks", "Again to turn off", "RLAY3BBB2"},
    {"Powers", "Explosive bullets", "Again to turn off", "RXAL34LRR111"},
    {"Powers", "Flaming bullets", "Again to turn off", "13X3L43LXR11"},
    {"Powers", "Slow motion aim", "Three levels, then off", "X23YLX2RA"},
    {"Powers", "Drunk", "Again to turn off", "YRRLRXBL"},
    {"Powers", "Skyfall", "Starts high in the air", "1234LRLR1234LRLR"},
    {"World", "Change weather", "Next kind each time", "4A11222X"},
    {"World", "Slow motion", "Three levels, then off", "YLRRX43"},
    {"World", "Moon gravity", "Again to turn off", "LL131RL1L"},
    {"World", "Slippery cars", "Again to turn off", "Y33L3141"},
    {"Vehicles", "Buzzard attack helicopter", "", "BB1BBB123YBY"},
    {"Vehicles", "Stunt plane", "", "BR12L311LLAY"},
    {"Vehicles", "Duster", "Crop duster plane", "RL333LYYAB11"},
    {"Vehicles", "Comet", "Sports car", "3B4R12AAX3"},
    {"Vehicles", "Rapid GT", "Sports car", "41BR13RLB4"},
    {"Vehicles", "Limousine", "", "4R2LL31BR"},
    {"Vehicles", "Trashmaster", "Garbage truck", "B3B3LL31BR"},
    {"Vehicles", "Caddy", "Golf cart", "B1L32A31BA"},
    {"Vehicles", "PCJ-600", "Motorcycle", "3RLR4LRXR211"},
    {"Vehicles", "Sanchez", "Dirt bike", "BA1BB1B34211"},
    {"Vehicles", "BMX", "Bicycle", "LLRRLRXBY34"},
};

constexpr u32 HashButtons(const char* text) {
  u32 hash = 0;
  for (; *text; ++text) {
    const char c = *text;
    hash += static_cast<u8>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    hash += hash << 10;
    hash ^= hash >> 6;
  }
  hash += hash << 3;
  hash ^= hash >> 11;
  return hash + (hash << 15);
}

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

constexpr int64_t kWaitMs = 3000;

std::atomic<int> g_request{-1};
std::atomic<int64_t> g_deadline{0};
std::atomic<CheatState> g_state{CheatState::kIdle};

}  // namespace

std::span<const Cheat> Cheats() { return kCheats; }

void RequestCheat(size_t index) {
  if (index >= std::size(kCheats)) {
    return;
  }
  g_deadline.store(NowMs() + kWaitMs);
  g_state.store(CheatState::kWaiting);
  g_request.store(static_cast<int>(index));
}

CheatState GetCheatState() {
  if (int index = g_request.load(); index >= 0 && NowMs() > g_deadline.load() &&
                                    g_request.compare_exchange_strong(index, -1)) {
    g_state.store(CheatState::kIgnored);
    REXLOG_INFO("Cheat '{}': the game did not ask for it", kCheats[index].name);
  }
  return g_state.load();
}

}  // namespace gtav

// Whether a button sequence was just entered: r3 its hash, r4 its length.
REX_EXTERN(__imp__sub_827AC7F0);
REX_HOOK_RAW(sub_827AC7F0) {
  using namespace gtav;
  if (int index = g_request.load(std::memory_order_relaxed); index >= 0) {
    const Cheat& cheat = kCheats[index];
    // A request the pause menu or a loading screen outlasted must not take effect afterwards.
    if (ctx.r3.u32 == HashButtons(cheat.buttons) && ctx.r4.u32 == std::strlen(cheat.buttons) &&
        GetCheatState() == CheatState::kWaiting && g_request.compare_exchange_strong(index, -1)) {
      g_state.store(CheatState::kAccepted);
      REXLOG_INFO("Cheat '{}' entered", cheat.name);
      ctx.r3.u64 = 1;
      return;
    }
  }
  __imp__sub_827AC7F0(ctx, base);
}
