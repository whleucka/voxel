// Creature levels and what a player's level does, as pure functions.
#include "doctest/doctest.h"
#include "progress/creature_level.hpp"

TEST_CASE("zones start where the table says") {
  CHECK(zoneAt(0.0f) == 0);
  CHECK(zoneAt(299.9f) == 0);
  CHECK(zoneAt(300.0f) == 1);
  CHECK(zoneAt(700.0f) == 2);
  CHECK(zoneAt(1200.0f) == 3);
  CHECK(zoneAt(1799.9f) == 3);
  CHECK(zoneAt(1800.0f) == 4);
  CHECK(zoneAt(100000.0f) == kZoneCount - 1);
}

TEST_CASE("a zone border has to be crossed by a margin") {
  CHECK(zoneFrom(0, 300.0f + kZoneMargin - 0.5f) == 0);
  CHECK(zoneFrom(0, 300.0f + kZoneMargin) == 1);
  CHECK(zoneFrom(1, 300.0f - kZoneMargin) == 1);
  CHECK(zoneFrom(1, 300.0f - kZoneMargin - 0.5f) == 0);
  CHECK(zoneFrom(1, 400.0f) == 1);
  CHECK(zoneFrom(0, 2000.0f) == 4); // a long jump goes straight there
  CHECK(zoneFrom(4, 0.0f) == 0);
}

TEST_CASE("depth adds a level every 16 blocks, up to 5") {
  CHECK(depthLevels(64.0f, 64) == 0);
  CHECK(depthLevels(100.0f, 64) == 0);
  CHECK(depthLevels(48.5f, 64) == 0);
  CHECK(depthLevels(48.0f, 64) == 1);
  CHECK(depthLevels(32.0f, 64) == 2);
  CHECK(depthLevels(-16.0f, 64) == 5);
  CHECK(depthLevels(-500.0f, 64) == 5);
}

TEST_CASE("a creature's level stays within the zone's roll and the top") {
  CHECK(creatureLevel(0, -3, 0, false) == 0);
  CHECK(creatureLevel(0, 9, 0, false) == 2);
  CHECK(creatureLevel(1, 0, 0, false) == 3);
  CHECK(creatureLevel(1, 3, 2, false) == 8);
  CHECK(creatureLevel(1, 0, 0, true) == 3 + kNightLevels);
  CHECK(creatureLevel(0, 2, 0, true) == 2); // no night in the Grove
  CHECK(creatureLevel(4, 3, 5, true) == kMaxLevel);
}

TEST_CASE("health and damage grow with level") {
  CHECK(creatureHealth(10, 0) == 10);
  CHECK(creatureHealth(10, 10) == 25);
  CHECK(creatureHealth(10, 20) == 40);
  CHECK(creatureDamage(10, 0) == 10);
  CHECK(creatureDamage(10, 10) == 18);
  CHECK(creatureDamage(10, 20) == 26);
}

TEST_CASE("a kill's XP goes by the gap between the levels") {
  // 100 at creature level 10: doubled, then by the gap.
  CHECK(xpForKill(100, 10, 16) == 20);  // 6 below
  CHECK(xpForKill(100, 10, 15) == 100); // 5 below
  CHECK(xpForKill(100, 10, 13) == 100); // 3 below
  CHECK(xpForKill(100, 10, 12) == 200);
  CHECK(xpForKill(100, 10, 8) == 200);  // 2 above
  CHECK(xpForKill(100, 10, 7) == 250);
  CHECK(xpForKill(100, 10, 5) == 250);  // 5 above
  CHECK(xpForKill(100, 10, 4) == 300);
  CHECK(xpForKill(1, 0, 20) == 1); // never nothing
}

TEST_CASE("how dangerous a creature looks") {
  CHECK(threatOf(4, 10) == Threat::Trivial);
  CHECK(threatOf(5, 10) == Threat::Easy);
  CHECK(threatOf(7, 10) == Threat::Easy);
  CHECK(threatOf(8, 10) == Threat::Fair);
  CHECK(threatOf(12, 10) == Threat::Fair);
  CHECK(threatOf(13, 10) == Threat::Hard);
  CHECK(threatOf(14, 10) == Threat::Hard);
  CHECK(threatOf(15, 10) == Threat::Deadly);
  CHECK(threatOf(16, 10) == Threat::Skull);
}

TEST_CASE("what a player's level does, in percent of before levels") {
  CHECK(miningPercent(0) == 80);
  CHECK(miningPercent(5) == 105);
  CHECK(miningPercent(20) == 130);
  CHECK(meleePercent(0) == 75);
  CHECK(meleePercent(5) == 100);
  CHECK(meleePercent(20) == 125);
  CHECK(swimPercent(0) == 85);
  CHECK(swimPercent(5) == 108);
  CHECK(swimPercent(20) == 130);
  CHECK(walkPercent(0) == 98);
  CHECK(walkPercent(5) == 104);
  CHECK(walkPercent(20) == 110);
  CHECK(miningPercent(-1) == 80);
  CHECK(miningPercent(99) == 130);
}

TEST_CASE("break times shorten with mining speed") {
  CHECK(minedMs(1500, 80) == 1875);
  CHECK(minedMs(1500, 100) == 1500);
  CHECK(minedMs(1500, 130) == 1153);
  CHECK(minedMs(0, 80) == 0);   // instant stays instant
  CHECK(minedMs(-1, 80) == -1); // and unbreakable unbreakable
}
