#include "doctest/doctest.h"
#include "combat/dice.hpp"
#include <set>

TEST_CASE("dice: a player's 1 misses and a 20 crits, a sword's 19 too") {
  CHECK(swingRoll(1, 20, 0, true) == Roll::Miss);
  CHECK(swingRoll(2, 0, 0, false) == Roll::Hit);
  CHECK(swingRoll(19, 0, 0, false) == Roll::Hit);
  CHECK(swingRoll(19, 0, 0, true) == Roll::Crit);
  CHECK(swingRoll(20, 0, 0, false) == Roll::Crit);
}

TEST_CASE("dice: a creature above your level is harder to hit") {
  // Same level or below: only a 1 misses.
  CHECK(swingRoll(2, 5, 5, false) == Roll::Hit);
  CHECK(swingRoll(2, 10, 0, false) == Roll::Hit);
  // Ten levels up: under 7 misses, six faces in twenty (30%).
  CHECK(swingRoll(6, 0, 10, false) == Roll::Miss);
  CHECK(swingRoll(7, 0, 10, false) == Roll::Hit);
  // A 20 still lands, even twenty levels up.
  CHECK(swingRoll(20, 0, 20, false) == Roll::Crit);
  CHECK(swingRoll(11, 0, 20, false) == Roll::Miss);
  CHECK(swingRoll(12, 0, 20, false) == Roll::Hit);
}

TEST_CASE("dice: a creature's 1 misses and its 20 crits") {
  CHECK(blowRoll(1) == Roll::Miss);
  CHECK(blowRoll(10) == Roll::Hit);
  CHECK(blowRoll(20) == Roll::Crit);
}

TEST_CASE("dice: rolls cover their range, and fixed dice roll the middle") {
  Dice dice(7);
  std::set<int> seen;
  for (int i = 0; i < 2000; ++i) {
    const int r = dice.d20();
    CHECK(r >= 1);
    CHECK(r <= 20);
    seen.insert(r);
  }
  CHECK(seen.size() == 20);
  dice.fix(20);
  CHECK(dice.d20() == 20);
  CHECK(dice.between(80, 120) == 100);
  CHECK(dice.oneIn(4));
  dice.fix(10);
  CHECK_FALSE(dice.oneIn(4));
  dice.fix(std::nullopt);
  int ones = 0;
  for (int i = 0; i < 4000; ++i) ones += dice.oneIn(4);
  CHECK(ones > 850);
  CHECK(ones < 1150);
  CHECK(blockLow(17) == 8);
  CHECK(blockLow(1) == 0);
}
