#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

// Player levels (docs/levels.md). Only total XP is kept; the level comes from
// it, so the curve can be retuned without touching saves.

constexpr int kMaxLevel = 20;

// XP to go from `level` to the next one. The first few come quickly; the
// climb steepens, so the top is a long haul.
inline uint32_t xpCost(int level) {
  return static_cast<uint32_t>(
      std::lround((100.0 + 75.0 * std::pow(level, 1.5)) * (1.0 + level / 14.0)));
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
enum class XpSource : uint8_t { Mining, Fighting, Farming, Fishing, Crafting, Journal, Discovery };
constexpr XpSource kLastXpSource = XpSource::Discovery;

inline std::string_view xpSourceName(XpSource s) {
  switch (s) {
  case XpSource::Mining: return "Mining";
  case XpSource::Fighting: return "Fighting";
  case XpSource::Farming: return "Farming";
  case XpSource::Fishing: return "Fishing";
  case XpSource::Crafting: return "New craft";
  case XpSource::Journal: return "Journal";
  case XpSource::Discovery: return "Discovery";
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
// A monster's kill counts for everyone this close to it.
constexpr float kXpShareRange = 48.0f;
// How long after the last hit a fall still counts.
constexpr int kKillCreditMs = 30000;

// A farm animal's worth: a point for every three of its health, rounded up.
inline uint32_t xpForAnimal(int max_health) {
  return static_cast<uint32_t>((std::max(0, max_health) + 2) / 3);
}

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

// ─── What a level does to what you can do ──────────────────────────────
// Percentages of the game before levels, front-loaded so the slow start
// passes quickly (docs/levels.md).

inline int levelPercent(int at_start, int at_top, int level) {
  const double t = std::sqrt(std::clamp(level, 0, kMaxLevel) / static_cast<double>(kMaxLevel));
  return static_cast<int>(std::lround(at_start + (at_top - at_start) * t));
}
inline int miningPercent(int level) { return levelPercent(80, 130, level); }
inline int meleePercent(int level) { return levelPercent(75, 125, level); }
inline int swimPercent(int level) { return levelPercent(85, 130, level); }
inline int walkPercent(int level) { return levelPercent(98, 110, level); }

// A break time at a mining speed. The client's timer and the Game's check
// both use this, so they agree.
inline int minedMs(int ms, int percent) { return ms > 0 ? ms * 100 / percent : ms; }
