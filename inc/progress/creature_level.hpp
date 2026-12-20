#pragma once

#include "progress/progress.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

// Creature levels (docs/enemy-levels.md). The place a creature appears sets
// its level, never who is playing, so hard ones are always out there and a
// veteran can't drag them into a new player's back yard.

struct Zone {
  std::string_view name;
  float from = 0.0f; // blocks from the world spawn, across the ground
  int min_level = 0;
  int max_level = 0;
};

constexpr Zone kZones[] = {
    {"The Grove", 0.0f, 0, 2},       {"The Meadows", 300.0f, 3, 6},
    {"The Wilds", 700.0f, 7, 11},    {"The Deepwild", 1200.0f, 12, 16},
    {"The Far Reaches", 1800.0f, 17, 20},
};
constexpr int kZoneCount = static_cast<int>(std::size(kZones));

constexpr int zoneAt(float distance) {
  int zone = 0;
  while (zone + 1 < kZoneCount && distance >= kZones[zone + 1].from) ++zone;
  return zone;
}

// The zone someone in zone `was` is in now: a border has to be crossed by a
// little, so walking along one doesn't flicker between the two.
constexpr float kZoneMargin = 8.0f;
constexpr int zoneFrom(int was, float distance) {
  const int now = zoneAt(distance);
  if (now > was && zoneAt(distance - kZoneMargin) <= was) return was;
  if (now < was && zoneAt(distance + kZoneMargin) >= was) return was;
  return now;
}

// Extra levels underground: none near sea level, one for every 16 blocks
// down, up to 5.
constexpr int depthLevels(float y, int sea_level) {
  return std::clamp(static_cast<int>((sea_level - y) / 16.0f), 0, 5);
}
constexpr int kNightLevels = 2; // outside the first zone

// `roll` is where in the zone's range it falls (0 up to its width).
constexpr int creatureLevel(int zone, int roll, int depth, bool night) {
  const Zone &z = kZones[zone];
  const int base = z.min_level + std::clamp(roll, 0, z.max_level - z.min_level);
  return std::min(kMaxLevel, base + depth + (night && zone > 0 ? kNightLevels : 0));
}

// Health and damage at a level: 4 times and 2.6 times at level 20.
inline int creatureHealth(int health, int level) {
  return static_cast<int>(std::lround(health * (1.0 + 0.15 * level)));
}
inline int creatureDamage(int damage, int level) {
  return static_cast<int>(std::lround(damage * (1.0 + 0.08 * level)));
}

// What a kill is worth to one player: `base` (by kind), a tenth more for each
// of the creature's levels, then by how it compares with theirs. Never
// nothing.
inline uint32_t xpForKill(uint32_t base, int creature_level, int player_level) {
  const int gap = creature_level - player_level;
  const double by_gap = gap <= -6 ? 0.1 : gap <= -3 ? 0.5 : gap <= 2 ? 1.0 : gap <= 5 ? 1.25 : 1.5;
  const double xp = base * (1.0 + 0.1 * creature_level) * by_gap;
  return std::max<uint32_t>(1, static_cast<uint32_t>(std::lround(xp)));
}

// How dangerous a creature is to someone, for the colour of its tag.
enum class Threat : uint8_t { Trivial, Easy, Fair, Hard, Deadly, Skull };
constexpr Threat threatOf(int creature_level, int player_level) {
  const int gap = creature_level - player_level;
  if (gap <= -6) return Threat::Trivial;
  if (gap <= -3) return Threat::Easy;
  if (gap <= 2) return Threat::Fair;
  if (gap <= 4) return Threat::Hard;
  if (gap == 5) return Threat::Deadly;
  return Threat::Skull;
}

// A monster far above someone doesn't go for them unless they come this
// close, or hit it.
constexpr int kWaryGap = 6;
constexpr float kWaryRange = 5.0f;

// Elites: rare, named, tougher, and worth it. None in the first zone.
constexpr float kEliteChance = 0.04f;    // of a monster spawning outside it
constexpr float kEliteSpacing = 200.0f;  // never two this close together
constexpr float kEliteNotice = 64.0f;    // who hears that one's about
constexpr int kEliteLevels = 3;          // above what it would have been
constexpr int kEliteHealth = 3;          // times
constexpr uint32_t kEliteXp = 3;         // times
constexpr float kEliteSize = 1.35f;      // drawn this much bigger

constexpr std::string_view kEliteNames[] = {
    "Old Mossjaw",  "Bramblefang", "Grimroot",  "The Pale Howler",
    "Cindermaw",    "Sister Thorn", "Murkwell", "Rattlebones",
    "Gloomfather",  "Ashen Molly",  "Krag the Patient", "Nettlewick",
};
// The same name on every screen: it goes by the creature's id.
constexpr std::string_view eliteName(uint32_t id) { return kEliteNames[id % std::size(kEliteNames)]; }

// XP for first setting foot in each zone.
constexpr uint32_t kZoneXp[kZoneCount] = {0, 100, 300, 600, 1000};
