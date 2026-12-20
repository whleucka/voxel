#pragma once

#include <cstdint>
#include <optional>
#include <random>

// Tabletop rolls for fights: every swing, a player's or a creature's, rolls
// a d20. A 1 misses, a 20 is a critical (SPEC-combat-dice).

enum class Roll : uint8_t { Miss, Hit, Crit };

// A player's swing at a creature. A 1 always misses and a 20 (19 or 20 with
// a sword) always crits; in between, a creature above the player's level is
// harder to hit: a miss under 2 + half the gap.
constexpr Roll swingRoll(int d20, int player_level, int creature_level, bool sword) {
  if (d20 <= 1) return Roll::Miss;
  if (d20 >= (sword ? 19 : 20)) return Roll::Crit;
  if (d20 < 2 + (creature_level - player_level) / 2) return Roll::Miss;
  return Roll::Hit;
}

// A creature's blow at a player.
constexpr Roll blowRoll(int d20) {
  return d20 <= 1 ? Roll::Miss : d20 >= 20 ? Roll::Crit : Roll::Hit;
}

constexpr int kSwingCritPercent = 200; // a player's critical: double damage
constexpr int kBlowCritPercent = 150;  // a creature's: half as much again
constexpr int kSpreadLow = 80, kSpreadHigh = 120; // a hit's damage, % of the weapon's

// Armor takes from half its defense up to all of it off a hit that lands.
constexpr int blockLow(int defense) { return defense / 2; }

// The game's dice: their own generator, so fights don't shift spawning or
// anything else drawn from the game's. Tests can fix them: every d20 then
// comes up `fixed`, every range rolls its middle, and a one-in-n chance
// comes up only on a fixed 20.
class Dice {
public:
  explicit Dice(uint32_t seed = 0xd20) : rng_(seed) {}

  int d20() { return fixed_ ? *fixed_ : between(1, 20); }
  // Uniform in [lo, hi].
  int between(int lo, int hi) {
    if (fixed_) return lo + (hi - lo) / 2;
    return std::uniform_int_distribution<int>(lo, hi)(rng_);
  }
  // One chance in `n`.
  bool oneIn(int n) { return fixed_ ? *fixed_ == 20 : between(1, n) == 1; }

  void fix(std::optional<int> d20) { fixed_ = d20; }

private:
  std::mt19937 rng_;
  std::optional<int> fixed_;
};
