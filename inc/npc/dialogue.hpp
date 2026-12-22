#pragma once

#include <cstdint>
#include <string>

// What villagers say, put together on each player's screen from hand-written
// pieces: who the villager is, the time of day, how far the player has come
// and how long they've been chatting. No two tell it quite the same way.

struct Talk {
  float time_of_day = 12 * 3600.0f; // seconds since midnight
  int level = -1;                   // the player's; below 0: no levels here
  int turn = 0;                     // 0: hello; then one more thing each time
};

std::string villagerLine(uint32_t variant, const Talk &talk);
