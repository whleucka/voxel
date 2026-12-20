// Wariness: a creature far above a player leaves them be unless they come
// close, provoke it, or it's already after someone.
#include "doctest/doctest.h"
#include "entity/brain.hpp"
#include "entity/entity_store.hpp"
#include "progress/creature_level.hpp"
#include "progress/progress.hpp"
#include "test_util.hpp"
#include "world/world.hpp"

namespace {

constexpr int kBase = 200;
constexpr int kLevel = 10; // the creature's
constexpr int kFarBelow = kLevel - kWaryGap, kNear = kFarBelow + 1;

// One creature over a stone floor (or in a pool of water), thinking about a
// player `away` blocks east of it.
struct Wary {
  ScopedRenderDistance rd{0};
  World world;
  EntityStore store;
  Rng rng{5};
  EntityId id = 0;
  glm::vec3 at;

  Wary(EntityKind kind, bool water) : at{2.5f, water ? kBase - 3.0f : kBase + 1.0f, 8.5f} {
    world.loadChunkSync(0, 0);
    fill(world, {0, kBase - 7, 0}, {15, kBase, 15}, BlockType::STONE);
    fill(world, {0, kBase + 1, 0}, {15, kBase + 6, 15}, BlockType::AIR);
    if (water) fill(world, {0, kBase - 5, 0}, {15, kBase, 15}, BlockType::WATER);
    auto e = store.spawn(kind, at);
    REQUIRE(e);
    id = *e;
    self().level = kLevel;
  }
  Entity &self() { return *store.find(id); }

  void think(float away, std::vector<int> levels) {
    const std::vector<glm::vec3> targets{at + glm::vec3(away, 0.0f, 0.0f)};
    self().brain->think(self(), {world, rng, targets, levels});
  }
};

struct Chaser : Wary {
  Chaser() : Wary(EntityKind::Zombie, false) {}
  bool after() { return static_cast<const ChaseBrain &>(*self().brain).chasing(); }
};
struct Bear : Wary {
  Bear() : Wary(EntityKind::GrizzlyBear, false) {}
  bool after() { return static_cast<const WildBrain &>(*self().brain).engaged(); }
};
struct Shark : Wary {
  bool attacking = false;
  Shark() : Wary(EntityKind::Shark, true) {}
  void think(float away, std::vector<int> levels) {
    const std::vector<glm::vec3> targets{at + glm::vec3(away, 0.0f, 0.0f)};
    attacking = self().brain->think(self(), {world, rng, targets, levels}).attacking;
  }
  bool after() const { return attacking; }
};

// `away` is within the creature's notice but beyond kWaryRange.
template <class C> void checkWariness() {
  constexpr float away = 7.0f;
  {
    C c;
    c.think(away, {kFarBelow});
    CHECK_FALSE(c.after());
    c.think(kWaryRange + 0.1f, {kFarBelow});
    CHECK_FALSE(c.after());
    c.think(kWaryRange, {kFarBelow}); // too close
    CHECK(c.after());
    c.think(away, {kFarBelow}); // and now it's after them
    CHECK(c.after());
  }
  {
    C c;
    c.think(away, {kNear}); // one level less of a gap
    CHECK(c.after());
  }
  {
    C c;
    c.think(away, {}); // no levels (creative): fair game
    CHECK(c.after());
  }
  {
    C c;
    c.self().last_hit_by = 1;
    c.self().age_ms = 100000;
    c.self().last_hit_age_ms = c.self().age_ms - kKillCreditMs - 1;
    c.think(away, {kFarBelow}); // long forgotten
    CHECK_FALSE(c.after());
    c.self().last_hit_age_ms = c.self().age_ms - kKillCreditMs;
    c.think(away, {kFarBelow});
    CHECK(c.after());
  }
  {
    C c;
    c.self().angry_ms = 1000;
    c.think(away, {kFarBelow});
    CHECK(c.after());
  }
}

} // namespace

TEST_CASE("a chaser far above a player holds back unless provoked") { checkWariness<Chaser>(); }
TEST_CASE("a bear far above a player holds back unless provoked") { checkWariness<Bear>(); }
TEST_CASE("a shark far above a swimmer holds back unless provoked") { checkWariness<Shark>(); }

TEST_CASE("a wary chaser goes for the one it outclasses less") {
  Chaser c;
  const std::vector<glm::vec3> targets{c.at + glm::vec3(7.0f, 0.0f, 0.0f),
                                       c.at + glm::vec3(0.0f, 0.0f, -7.5f)};
  const std::vector<int> levels{kFarBelow, kNear};
  const Intent in = c.self().brain->think(c.self(), {c.world, c.rng, targets, levels});
  CHECK(c.after());
  CHECK(in.move_dir.y < 0.0f); // north, not the nearer one to the east
}

TEST_CASE("fighting one player doesn't draw a wary chaser to another") {
  Chaser c;
  const std::vector<int> levels{kNear, kFarBelow};
  const std::vector<uint32_t> ids{1, 2};
  auto think = [&](float veteran, float friendly) {
    const std::vector<glm::vec3> targets{c.at + glm::vec3(veteran, 0.0f, 0.0f),
                                         c.at + glm::vec3(0.0f, 0.0f, friendly)};
    c.self().brain->think(c.self(), {c.world, c.rng, targets, levels, ids});
  };
  think(9.0f, 30.0f); // after the veteran
  CHECK(c.after());
  c.self().last_hit_by = 1; // who hits it
  // The friend is nearer, but not close, and the veteran has left: not theirs.
  think(30.0f, 7.0f);
  CHECK_FALSE(c.after());
}

