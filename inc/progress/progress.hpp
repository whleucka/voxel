#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

// Player levels (docs/levels.md). Only total XP is kept; the level comes from
// it, so the curve can be retuned without touching saves.

constexpr int kMaxLevel = 20;

// XP to go from `level` to the next one.
inline uint32_t xpCost(int level) {
  return static_cast<uint32_t>(std::lround(100.0 + 75.0 * std::pow(level, 1.5)));
}

struct LevelProgress {
  int level = 0;
  uint32_t into = 0; // XP earned toward the next level
  uint32_t need = 0; // what that level costs; 0 at the top
};

inline LevelProgress levelProgress(uint32_t xp) {
  LevelProgress p;
  while (p.level < kMaxLevel && xp >= xpCost(p.level)) xp -= xpCost(p.level++);
  if (p.level < kMaxLevel) {
    p.into = xp;
    p.need = xpCost(p.level);
  }
  return p;
}

inline int levelFor(uint32_t xp) { return levelProgress(xp).level; }

inline std::string_view levelTitle(int level) {
  if (level >= 20) return "Legend of the Grove";
  if (level >= 15) return "Warden";
  if (level >= 10) return "Delver";
  if (level >= 5) return "Wanderer";
  return "Sprout";
}

// What XP was for, for the pop-up.
enum class XpSource : uint8_t { Mining, Fighting, Farming, Fishing, Crafting, Journal };
constexpr XpSource kLastXpSource = XpSource::Journal;

inline std::string_view xpSourceName(XpSource s) {
  switch (s) {
  case XpSource::Mining: return "Mining";
  case XpSource::Fighting: return "Fighting";
  case XpSource::Farming: return "Farming";
  case XpSource::Fishing: return "Fishing";
  case XpSource::Crafting: return "New craft";
  case XpSource::Journal: return "Journal";
  }
  return "";
}

// ─── What earns XP ─────────────────────────────────────────────────────

constexpr uint32_t kXpHarvest = 2;  // a ripe crop or a bush of berries
constexpr uint32_t kXpFeed = 2;
constexpr uint32_t kXpFish = 3;
constexpr uint32_t kXpNewCraft = 10; // the first of each thing made
constexpr uint32_t kXpNewEntry = 20; // the journal's
constexpr uint32_t kXpDeed = 50;
constexpr uint32_t kXpStamp = 100;
constexpr uint32_t kXpFarmAnimal = 2;
// A monster's kill counts for everyone this close to it.
constexpr float kXpShareRange = 48.0f;
// How long after the last hit a fall still counts.
constexpr int kKillCreditMs = 30000;

// A monster's (or fierce animal's) worth, by how tough it is.
inline uint32_t xpForMonster(int max_health) {
  return static_cast<uint32_t>(std::clamp(max_health + 6, 10, 20));
}

// Playing behind the best player on now earns more: a tenth more a level,
// up to double. `tenths` carries what doesn't make a whole point to next time,
// so single points of digging get their share too.
inline uint32_t withCatchUp(uint32_t amount, int level, int highest, uint32_t &tenths) {
  tenths += amount * (10u + static_cast<uint32_t>(std::clamp(highest - level, 0, 10)));
  const uint32_t whole = tenths / 10;
  tenths %= 10;
  return whole;
}

// XP at the top level: none is counted past it.
inline uint32_t maxXp() {
  uint32_t total = 0;
  for (int level = 0; level < kMaxLevel; ++level) total += xpCost(level);
  return total;
}

// The damage one armor point soaks, in twentieths of an HP: 4 HP at level 0,
// up to 7 at the top.
constexpr int armorCover(int level) { return 80 + 3 * level; }
