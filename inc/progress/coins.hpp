#pragma once

#include <algorithm>
#include <cstdint>

// Money. Monsters drop coins straight into the wallets of those who fought
// them; there is no coin item to carry or lose.

constexpr uint32_t kMaxCoins = 999'999'999;
constexpr int kCoinRolls = 3;     // luck: 0 up to this less one, on top
constexpr uint32_t kEliteCoins = 5; // times

// What a monster's defeat is worth to each player there: more for a tougher
// kind (by its base health) and a higher level.
constexpr uint32_t coinsForKill(int max_health, int level, int roll, bool elite) {
  const int coins = 1 + max_health / 6 + level / 2 + std::clamp(roll, 0, kCoinRolls - 1);
  return static_cast<uint32_t>(coins) * (elite ? kEliteCoins : 1);
}
