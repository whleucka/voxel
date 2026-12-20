#include "doctest/doctest.h"
#include "vitals/vitals.hpp"

namespace {

constexpr int kTick = 50; // the Game's tick, in ms
constexpr int kFull = Vitals::maxFor(0);

const Activity kIdle{};
const Activity kSprint{true, false, false};
const Activity kUnderwater{false, true, false};

void run(Vitals &v, int ms, const Activity &a, bool needs_food = false) {
  for (int t = 0; t < ms; t += kTick) v.tick(kTick, a, needs_food);
}

} // namespace

TEST_CASE("everything starts full") {
  Vitals v;
  CHECK(v.health() == 60);
  CHECK(v.stamina() == 60);
  CHECK(v.breath() == 20);
  CHECK(v.maxHealth() == 60);
  CHECK(v.maxStamina() == 60);
  CHECK(v.canSprint());
  CHECK_FALSE(v.dead());
}

// ─── Stamina ───────────────────────────────────────────────────────────

TEST_CASE("sprinting drains 10 stamina per second") {
  Vitals v;
  run(v, 1000, kSprint);
  CHECK(v.stamina() == 50);
  run(v, 4000, kSprint);
  CHECK(v.stamina() == 10);
}

TEST_CASE("6 s of sprinting exhausts; sprinting resumes at 30%") {
  Vitals v;
  run(v, 6000, kSprint);
  CHECK(v.stamina() == 0);
  CHECK_FALSE(v.canSprint());

  run(v, 1000, kIdle); // rest period: no recovery yet
  CHECK(v.stamina() == 0);
  run(v, 500, kIdle); // 20 / s
  CHECK(v.stamina() == 10);
  CHECK_FALSE(v.canSprint());
  run(v, 350, kIdle);
  CHECK(v.stamina() == 17);
  CHECK_FALSE(v.canSprint());
  run(v, 50, kIdle);
  CHECK(v.stamina() == 18);
  CHECK(v.canSprint());
}

TEST_CASE("stamina recovers fully after a rest and never overshoots") {
  Vitals v;
  run(v, 2000, kSprint); // 40
  run(v, 1000 + 1000, kIdle);
  CHECK(v.stamina() == kFull);
  run(v, 5000, kIdle);
  CHECK(v.stamina() == kFull);
}

TEST_CASE("sprinting again restarts the rest period") {
  Vitals v;
  run(v, 2000, kSprint); // 40
  run(v, 950, kIdle);
  run(v, 100, kSprint);  // 39
  run(v, 950, kIdle);
  CHECK(v.stamina() == 39);
}

TEST_CASE("fly mode doesn't drain stamina") {
  Vitals v;
  run(v, 5000, Activity{true, false, true});
  CHECK(v.stamina() == kFull);
}

// ─── Breath and drowning ───────────────────────────────────────────────

TEST_CASE("breath lasts 10 s underwater, then drowning costs 10 HP a second") {
  Vitals v;
  run(v, 5000, kUnderwater);
  CHECK(v.breath() == 10);
  CHECK(v.health() == kFull);
  run(v, 5000, kUnderwater);
  CHECK(v.breath() == 0);
  CHECK(v.health() == kFull);
  run(v, 1000, kUnderwater);
  CHECK(v.health() == 50);
  run(v, 2000, kUnderwater);
  CHECK(v.health() == 30);
}

TEST_CASE("breath refills quickly above water") {
  Vitals v;
  run(v, 6000, kUnderwater); // 8
  run(v, 1000, kIdle);
  CHECK(v.breath() == 18);
  run(v, 500, kIdle);
  CHECK(v.breath() == 20);
}

TEST_CASE("staying underwater long enough is fatal") {
  Vitals v;
  run(v, 10000 + 6000, kUnderwater);
  CHECK(v.dead());
  CHECK(v.health() == 0);
}

// ─── Health ────────────────────────────────────────────────────────────

TEST_CASE("health regenerates after a 4 s delay, 1 point per 400 ms") {
  Vitals v;
  v.damage(5);
  CHECK(v.health() == 55);
  run(v, 4000, kIdle);
  CHECK(v.health() == 55);
  run(v, 400, kIdle);
  CHECK(v.health() == 56);
  run(v, 1600, kIdle);
  CHECK(v.health() == kFull);
  run(v, 4000, kIdle);
  CHECK(v.health() == kFull);
}

TEST_CASE("damage restarts the regen delay") {
  Vitals v;
  v.damage(4);
  run(v, 4350, kIdle); // regen running, nothing gained yet
  v.damage(1);
  run(v, 4000 + 350, kIdle);
  CHECK(v.health() == 55);
  run(v, 50, kIdle);
  CHECK(v.health() == 56);
}

TEST_CASE("health clamps at 0; the dead stay dead until reset") {
  Vitals v;
  v.damage(500);
  CHECK(v.health() == 0);
  CHECK(v.dead());
  run(v, 20000, kIdle);
  CHECK(v.health() == 0);
  v.damage(3);
  CHECK(v.health() == 0);

  v.reset();
  CHECK(v.health() == kFull);
  CHECK(v.stamina() == kFull);
  CHECK(v.breath() == 20);
  CHECK_FALSE(v.dead());
}

TEST_CASE("zero or negative damage does nothing") {
  Vitals v;
  v.damage(0);
  v.damage(-3);
  CHECK(v.health() == kFull);
}

// ─── Falls ─────────────────────────────────────────────────────────────

TEST_CASE("falls of 3 blocks or less are safe; 4 blocks costs 1") {
  FallTracker f;
  f.update(70.0f, true, false, false);
  f.update(69.9f, false, false, false);
  CHECK(f.update(67.0f, true, false, false) == 0); // 3 blocks

  f.update(66.9f, false, false, false);
  CHECK(f.update(63.0f, true, false, false) == 1); // 4 blocks from the ledge

  f.update(62.9f, false, false, false);
  CHECK(f.update(53.0f, true, false, false) == 7); // 10 blocks
}

TEST_CASE("a fall is measured from the peak of a jump") {
  FallTracker f;
  f.update(70.0f, true, false, false);
  f.update(71.0f, false, false, false);
  f.update(71.25f, false, false, false); // apex
  f.update(70.5f, false, false, false);
  CHECK(f.update(70.0f, true, false, false) == 0); // a plain jump

  f.update(71.25f, false, false, false);
  f.update(68.0f, false, false, false);
  CHECK(f.update(66.0f, true, false, false) == 2); // 5.25 from the apex
}

TEST_CASE("landing in water or flying is safe") {
  FallTracker f;
  f.update(80.0f, true, false, false);
  f.update(79.0f, false, false, false);
  CHECK(f.update(60.0f, false, true, false) == 0); // splash
  CHECK(f.update(60.0f, true, false, false) == 0); // climb out at the bottom

  f.update(90.0f, false, false, true);             // flying high
  f.update(89.0f, false, false, false);            // fly switched off
  CHECK(f.update(87.0f, true, false, false) == 0); // 3 from where flying ended
}

TEST_CASE("each landing counts on its own; reset forgets the fall") {
  FallTracker f;
  f.update(70.0f, true, false, false);
  f.update(69.0f, false, false, false);
  CHECK(f.update(60.0f, true, false, false) == 7);
  CHECK(f.update(60.0f, true, false, false) == 0);

  f.update(59.0f, false, false, false);
  f.reset(); // e.g. respawned mid-fall
  f.update(40.0f, false, false, false);
  CHECK(f.update(39.0f, true, false, false) == 0);
}

TEST_CASE("heal restores health up to the max and not for the dead") {
  Vitals v;
  v.damage(10);
  v.heal(4);
  CHECK(v.health() == 54);
  v.heal(50);
  CHECK(v.health() == kFull);
  v.damage(100);
  v.heal(5);
  CHECK(v.health() == 0);
}

// ─── Well fed ──────────────────────────────────────────────────────────

TEST_CASE("eating gives 45 s of well-fed time per point, up to 10 minutes") {
  Vitals v;
  CHECK_FALSE(v.wellFed());
  v.feed(8); // Bread
  CHECK(v.fedMs() == 6 * 60 * 1000);
  v.feed(4);
  CHECK(v.fedMs() == 9 * 60 * 1000);
  v.feed(8);
  CHECK(v.fedMs() == Vitals::kMaxFedMs);
  v.feed(0);
  v.feed(-3);
  CHECK(v.fedMs() == Vitals::kMaxFedMs);
}

TEST_CASE("well-fed time counts down whether hurt or not") {
  Vitals v;
  v.feed(2); // 90 s
  run(v, 60 * 1000, kIdle);
  CHECK(v.fedMs() == 30 * 1000);
  run(v, 31 * 1000, kSprint);
  CHECK(v.fedMs() == 0);
  CHECK_FALSE(v.wellFed());
}

TEST_CASE("when food is needed, health only comes back while well fed") {
  Vitals v;
  v.damage(30);
  run(v, 20 * 1000, kIdle, true);
  CHECK(v.health() == 30);

  v.feed(1); // 45 s: plenty to heal 30 HP at 1 per 400 ms
  run(v, 400 * 4, kIdle, true); // the regen delay passed while unfed
  CHECK(v.health() == 34);
  run(v, 60 * 1000, kIdle, true);
  CHECK(v.health() == kFull);
}

TEST_CASE("regen stops when well-fed time runs out") {
  Vitals v;
  v.feed(1);                       // 45 s fed
  run(v, 31 * 1000, kIdle, true);  // 14 s left
  v.damage(58);
  run(v, 4000, kIdle, true);       // the regen delay: 10 s left
  run(v, 20 * 1000, kIdle, true);  // 50 HP's worth, but fed ends at 25
  int healed = v.health();
  CHECK(healed == 2 + 25);
  CHECK_FALSE(v.wellFed());
  run(v, 30 * 1000, kIdle, true);
  CHECK(v.health() == healed);
}

TEST_CASE("without needing food, health comes back unfed as before") {
  Vitals v;
  v.damage(4);
  run(v, 4000 + 400 * 4, kIdle, false);
  CHECK(v.health() == kFull);
}

TEST_CASE("feeding the dead does nothing; reset clears well-fed time") {
  Vitals v;
  v.feed(8);
  v.reset();
  CHECK(v.fedMs() == 0);
  v.damage(kFull);
  v.feed(8);
  CHECK(v.fedMs() == 0);
}

// ─── Levels ────────────────────────────────────────────────────────────

TEST_CASE("max HP and SP grow by 5 a level, and reset keeps the level") {
  CHECK(Vitals::maxFor(0) == 60);
  CHECK(Vitals::maxFor(1) == 65);
  CHECK(Vitals::maxFor(20) == 160);
  Vitals v;
  v.setLevel(20);
  CHECK(v.maxHealth() == 160);
  CHECK(v.maxStamina() == 160);
  CHECK(v.health() == 60); // what they had is kept
  CHECK(v.stamina() == 60);
  v.damage(1000);
  v.reset();
  CHECK(v.maxHealth() == 160);
  CHECK(v.maxStamina() == 160);
  CHECK(v.health() == 160);
  CHECK(v.stamina() == 160);
  CHECK(v.breath() == Vitals::kBreathMax);
  v.setLevel(0);
  CHECK(v.health() == 60);
  CHECK(v.stamina() == 60);
}

TEST_CASE("levelling up refills HP and SP, but doesn't raise the dead") {
  Vitals v;
  run(v, 6000, kSprint);
  v.damage(30);
  REQUIRE_FALSE(v.canSprint());
  v.levelUp(1);
  CHECK(v.health() == 65);
  CHECK(v.stamina() == 65);
  CHECK(v.canSprint());
  v.damage(1000);
  v.levelUp(2);
  CHECK(v.dead());
  CHECK(v.health() == 0);
}

TEST_CASE("sprinting resumes at 30% of the level's max") {
  Vitals v;
  v.setLevel(20);
  v.reset();
  run(v, 16000, kSprint);
  REQUIRE(v.stamina() == 0);
  run(v, 1000 + 2350, kIdle);
  CHECK(v.stamina() == 47);
  CHECK_FALSE(v.canSprint());
  run(v, 50, kIdle);
  CHECK(v.stamina() == 48);
  CHECK(v.canSprint());
}

TEST_CASE("a saved HP is clamped to the level's range") {
  Vitals v;
  v.setHealth(33);
  CHECK(v.health() == 33);
  v.setHealth(1000);
  CHECK(v.health() == 60);
  v.setHealth(0);
  CHECK(v.dead());
}
