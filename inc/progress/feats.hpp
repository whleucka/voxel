#pragma once

#include "progress/progress.hpp"
#include <cstdint>
#include <string_view>

// Feats (docs/levels.md): at levels 5, 10 and 15 each player picks one of
// two, and may change the pick whenever they like. Picks are kept as a bit
// each.

enum class Feat : uint8_t { Prospector, GreenThumb, SpringStep, Otter, MonsterHunter, ThickHide };
constexpr int kFeatCount = 6;
constexpr int kFeatTiers = 3; // two feats each, in the enum's order

constexpr int featTier(Feat f) { return static_cast<int>(f) / 2; }
constexpr int tierLevel(int tier) { return 5 * (tier + 1); }
constexpr uint8_t featBit(Feat f) { return static_cast<uint8_t>(1u << static_cast<int>(f)); }

// `picks` with `f` chosen, in place of the other of its pair.
constexpr uint8_t chooseFeat(uint8_t picks, Feat f) {
  const uint8_t pair = static_cast<uint8_t>(3u << (featTier(f) * 2));
  return static_cast<uint8_t>((picks & ~pair) | featBit(f));
}
// Whether `f` is in effect: picked, and they're high enough for it.
constexpr bool hasFeat(uint8_t picks, int level, Feat f) {
  return (picks & featBit(f)) && level >= tierLevel(featTier(f));
}
// Whether there's a pick they could make and haven't.
constexpr bool featWaiting(uint8_t picks, int level) {
  for (int tier = 0; tier < kFeatTiers; ++tier)
    if (level >= tierLevel(tier) && !(picks & (3u << (tier * 2)))) return true;
  return false;
}

constexpr std::string_view featName(Feat f) {
  constexpr std::string_view kNames[] = {"Prospector",    "Green Thumb",    "Spring Step",
                                         "Otter",         "Monster Hunter", "Thick Hide"};
  return kNames[static_cast<int>(f)];
}
constexpr std::string_view featText(Feat f) {
  constexpr std::string_view kText[] = {
      "Sometimes an extra ore.",       "Sometimes an extra crop or berry.",
      "Jump a little higher.",         "Hold your breath half as long again.",
      "Hit monsters a fifth harder.",  "A quarter of blocked hits cost no AP."};
  return kText[static_cast<int>(f)];
}

// ─── What they do ──────────────────────────────────────────────────────

constexpr int kLuckyOdds = 4;             // one in this many, Prospector and Green Thumb
constexpr float kSpringJump = 1.07f;      // times the jump's speed: about 1.3 blocks up
constexpr int kOtterBreathPercent = 150;  // of the usual time
constexpr int kHunterPercent = 120;       // of the usual damage, to monsters
constexpr int kHideOdds = 4; // Thick Hide: one blocked blow in this many wears nothing
