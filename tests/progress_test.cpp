#include "doctest/doctest.h"
#include "progress/progress.hpp"

TEST_CASE("levels: the curve starts quick and gets long") {
  CHECK(levelFor(0) == 0);
  CHECK(xpCost(0) == 100);
  CHECK(levelFor(99) == 0);
  CHECK(levelFor(100) == 1);
  for (int level = 1; level < kMaxLevel; ++level) CHECK(xpCost(level) > xpCost(level - 1));
  // About the thirty hours of docs/levels.md.
  CHECK(maxXp() == 103781);
}

TEST_CASE("levels: progress toward the next, and the top") {
  const LevelProgress p = levelProgress(130);
  CHECK(p.level == 1);
  CHECK(p.into == 30);
  CHECK(p.need == xpCost(1));
  CHECK(levelProgress(maxXp() - 1).level == kMaxLevel - 1);
  CHECK(levelProgress(maxXp()).level == kMaxLevel);
  CHECK(levelProgress(maxXp() + 1000).need == 0);
  CHECK(levelTitle(0) == "Sprout");
  CHECK(levelTitle(5) == "Wanderer");
  CHECK(levelTitle(20) == "Legend of the Grove");
}

TEST_CASE("levels: catching up earns more, up to double") {
  uint32_t carry = 0;
  CHECK(withCatchUp(10, 5, 5, carry) == 10);
  CHECK(withCatchUp(10, 2, 5, carry) == 13);
  CHECK(withCatchUp(10, 0, 20, carry) == 20);
  CHECK(withCatchUp(10, 7, 3, carry) == 10);
  // Ten single points, three levels behind: thirteen.
  uint32_t total = 0;
  for (int i = 0; i < 10; ++i) total += withCatchUp(1, 2, 5, carry);
  CHECK(total == 13);
  CHECK(xpForAnimal(3) == 1);  // a Bunny
  CHECK(xpForAnimal(4) == 2);  // a Chicken
  CHECK(xpForAnimal(8) == 3);  // a Pig
  CHECK(xpForAnimal(10) == 4); // a Cow
  CHECK(xpForAnimal(14) == 5); // a Giraffe
  CHECK(xpForMonster(4) == 10);
  CHECK(xpForMonster(20) == 20);
}
