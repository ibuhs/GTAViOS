// GTA V's own cheats, run by name instead of by button sequence (cheats.cpp).
#pragma once

#include <cstddef>
#include <span>

namespace gtav {

struct Cheat {
  const char* section;
  const char* name;
  const char* note;  // may be empty
  // The button sequence as the game writes it: Y X A B, U D L R for the D-pad, and 1 2 3 4 for
  // LB LT RB RT.
  const char* buttons;
};

std::span<const Cheat> Cheats();

enum class CheatState {
  kIdle,
  kWaiting,   // the game has not looked yet
  kAccepted,  // the game took the sequence as entered
  kIgnored,   // the game did not look for this sequence in time: not possible at the moment
};

// Any thread. A request replaces one that is still waiting.
void RequestCheat(size_t index);
CheatState GetCheatState();

}  // namespace gtav
