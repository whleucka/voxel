// Sharks: aggressive swimmers in the deep sea that go for players in the water.
#include "doctest/doctest.h"
#include "block/block_data.hpp"
#include "entity/animals.hpp"
#include "entity/brain.hpp"
#include "entity/entity_store.hpp"
#include "entity/horse.hpp"
#include "sim/game.hpp"
#include "sim/local_connection.hpp"
#include "test_util.hpp"
#include "world/world.hpp"

namespace {

constexpr int kBase = 200;

// A pool 6 deep filling chunk (0,0), in the sky: water y kBase-5..kBase,
// stone under it, air over it.
void pool(World &world) {
  world.loadChunkSync(0, 0);
  fill(world, {0, kBase - 7, 0}, {15, kBase - 6, 15}, BlockType::STONE);
  fill(world, {0, kBase - 5, 0}, {15, kBase, 15}, BlockType::WATER);
  fill(world, {0, kBase + 1, 0}, {15, kBase + 6, 15}, BlockType::AIR);
}

// A shark in the pool; the player's feet at `me`.
struct Tank {
  ScopedRenderDistance rd{0};
  World world;
  EntityStore store;
  Rng rng{9};
  EntityId id = 0;
  std::vector<glm::vec3> players;
  static inline const glm::vec3 kSharkAt{8.0f, kBase - 3.0f, 8.0f};

  explicit Tank(glm::vec3 me) : players{me} {
    pool(world);
    auto s = store.spawn(EntityKind::Shark, kSharkAt);
    REQUIRE(s);
    id = *s;
  }
  Entity &shark() { return *store.find(id); }
  void tick() { store.tick(world, rng, players, players); }
  // A few ticks with the shark put back each time: is it going for them?
  bool attacking(int ticks = 5) {
    const glm::vec3 at = shark().body.position;
    for (int i = 0; i < ticks; ++i) {
      tick();
      shark().body.position = at;
      shark().body.velocity = glm::vec3(0.0f);
    }
    return shark().attacking;
  }
};

} // namespace

TEST_CASE("a shark is an aggressive swimmer of the open ocean, hunted for meat, calmed with fish") {
  const EntityTypeDef &d = entityType(EntityKind::Shark);
  REQUIRE(isAnimal(EntityKind::Shark));
  CHECK(isAggressive(EntityKind::Shark));
  CHECK_FALSE(isFish(EntityKind::Shark)); // not caught on a rod
  CHECK(d.swims);
  CHECK(d.max_health == 16);
  CHECK(d.aggressive->damage == 3);
  CHECK(d.aggressive->notice == 12.0f);
  CHECK(d.aggressive->verb == "bitten");
  CHECK(d.drops[0].id == ItemId::RAW_MEAT);
  CHECK(d.drops[0].count == 3);
  CHECK(d.animal->eats ==
        std::vector<ItemId>{ItemId::RAW_PEBBLEFISH, ItemId::RAW_SUNFIN, ItemId::RAW_GLOWFIN});
  CHECK(d.animal->biomes == std::vector<BiomeType>{BiomeType::OCEAN});
  ScopedRenderDistance rd{0};
  World world;
  world.loadChunkSync(0, 0);
  EntityStore store;
  auto s = store.spawn(EntityKind::Shark, {8.0f, kBase, 8.0f});
  REQUIRE(s);
  CHECK(store.find(*s)->body.swims);
}

TEST_CASE("a shark goes for a swimmer close by, and no one out of the water") {
  // Swimming, 7 blocks off.
  Tank t({8.0f, kBase - 3.0f, 15.0f});
  CHECK(t.attacking());
  // Just over the water (in a boat, or on the shore): left alone.
  t.players = {{8.0f, kBase + 1.0f, 12.0f}};
  CHECK_FALSE(t.attacking());
}

TEST_CASE("a shark notices swimmers 12 blocks off, or further once hit; fed, it leaves them be") {
  Tank t({14.5f, kBase - 3.0f, 14.5f});
  t.shark().body.position = {1.5f, kBase - 3.0f, 1.5f}; // ~18 off, across the pool
  CHECK_FALSE(t.attacking());
  t.shark().angry_ms = 10000;
  CHECK(t.attacking());
  t.shark().angry_ms = 0;
  t.players = {{8.0f, kBase - 3.0f, 8.0f}}; // close by now
  CHECK(t.attacking());
  t.shark().calm_ms = 10000;
  CHECK_FALSE(t.attacking());
}

TEST_CASE("a charging shark closes in on a swimmer, and never leaves the water") {
  Tank t({2.0f, kBase - 1.0f, 2.0f});
  const float start = glm::distance(t.shark().body.position, t.players[0]);
  for (int i = 0; i < 40; ++i) {
    t.tick();
    REQUIRE(SwimBrain::inWater(t.shark(), t.world));
  }
  CHECK(t.shark().attacking);
  CHECK(glm::distance(t.shark().body.position, t.players[0]) < start - 3.0f);
  // Someone standing on the edge, feet just over the water: it stays in
  // the pool below them, however long it tries.
  t.players = {{8.0f, kBase + 1.0f, 8.0f}};
  for (int i = 0; i < 200; ++i) {
    t.tick();
    REQUIRE(SwimBrain::inWater(t.shark(), t.world));
  }
}

TEST_CASE("a shark under a rider at the surface circles in, and never spins on the spot") {
  // A rider's mount afloat right over the shark: it can't follow up there.
  const float waterline = kMountWaterline * entityType(EntityKind::Horse).height;
  Tank t({8.5f, kBase + 1.0f - waterline, 8.5f});
  float turned = 0.0f, worst = 0.0f;
  for (int i = 0; i < 20 * 6; ++i) { // six seconds
    const float before = t.shark().yaw;
    t.tick();
    REQUIRE(t.shark().attacking);
    const float step = std::abs(std::fmod(t.shark().yaw - before + 540.0f, 360.0f) - 180.0f);
    worst = std::max(worst, step);
    if (i >= 20 * 3) turned += step; // once it's got there
  }
  CHECK(worst <= SharkBrain::kTurnSpeed * Game::kTickSeconds + 0.01f);
  CHECK(turned < 90.0f); // over the last three seconds: settled, not spinning
  CHECK(SwimBrain::inWater(t.shark(), t.world));
}

TEST_CASE("sharks spawn in deep ocean water, out of sight of land") {
  ScopedRenderDistance rd{0};
  World world;
  auto ocean = findBiomeChunk(BiomeType::OCEAN);
  auto plains = findBiomeChunk(BiomeType::PLAINS);
  REQUIRE((ocean && plains));
  for (glm::ivec2 c : {*ocean, *plains}) {
    world.loadChunkSync(c.x, c.y);
    const glm::ivec3 lo{c.x * kChunkWidth, 180, c.y * kChunkDepth};
    fill(world, lo, lo + glm::ivec3(15, 6, 15), BlockType::WATER);
    fill(world, lo + glm::ivec3(0, 7, 0), lo + glm::ivec3(15, 10, 15), BlockType::AIR);
  }
  const glm::ivec3 open{ocean->x * kChunkWidth + 8, 183, ocean->y * kChunkDepth + 8};
  CHECK(sharkCanSpawn(world, open, 0.5f));
  CHECK_FALSE(sharkCanSpawn(world, open + glm::ivec3(0, 4, 0), 0.5f)); // in the air
  // Land (a rock) within kSharkShoreDistance: no.
  world.setBlockAt(open + glm::ivec3(kSharkShoreDistance, 0, 0), BlockType::STONE);
  CHECK_FALSE(sharkCanSpawn(world, open, 0.5f));
  world.setBlockAt(open + glm::ivec3(kSharkShoreDistance, 0, 0), BlockType::WATER);
  // Too shallow: no.
  fill(world, open + glm::ivec3(-8, 2, -8), open + glm::ivec3(7, 3, 7), BlockType::STONE);
  fill(world, open + glm::ivec3(-8, -3, -8), open + glm::ivec3(7, -2, 7), BlockType::STONE);
  CHECK_FALSE(sharkCanSpawn(world, open, 0.5f)); // 3 deep
  // Deep water, but not the ocean: no.
  const glm::ivec3 lake{plains->x * kChunkWidth + 8, 183, plains->y * kChunkDepth + 8};
  CHECK_FALSE(sharkCanSpawn(world, lake, 0.5f));
}

// ─── In the Game ───────────────────────────────────────────────────────

namespace {

std::vector<Event> pollAll(LocalConnection &conn) {
  std::vector<Event> out;
  conn.poll(out);
  return out;
}
template <class T> std::optional<T> find(const std::vector<Event> &evs) {
  for (const Event &e : evs)
    if (const T *t = std::get_if<T>(&e)) return *t;
  return std::nullopt;
}

// A swimmer in the pool, a shark right beside them, both held in place.
struct Swim {
  ScopedRenderDistance rd{0};
  ScopedDifficulty difficulty{Difficulty::Normal};
  Game game;
  LocalConnection conn;
  PlayerId id = 0;
  EntityId shark = 0;
  static inline const glm::vec3 kMe{8.5f, kBase - 3.0f, 8.5f};

  Swim() {
    game.spawner() = Spawner{};
    game.setMode(GameMode::Survival);
    game.addClient(conn);
    conn.send(Join{});
    game.pump();
    auto joined = find<Joined>(pollAll(conn));
    REQUIRE(joined);
    id = joined->id;
    pool(game.world());
    auto s = game.entities().spawn(EntityKind::Shark, kMe + glm::vec3(0.0f, 0.0f, -0.9f));
    REQUIRE(s);
    shark = *s;
    place(); // in the water, but no time passes: no bite yet
    pollAll(conn);
  }
  PlayerState &me() { return *game.findPlayer(id); }
  int health() { return me().vitals.health(); }
  void place() {
    MovePlayer m;
    m.position = kMe;
    m.in_water = true;
    m.respawn = me().respawn;
    conn.send(m);
    game.pump();
  }
  std::vector<Event> tick() {
    place();
    if (Entity *e = game.entities().find(shark)) {
      e->body.position = kMe + glm::vec3(0.0f, 0.0f, -0.9f);
      e->body.velocity = glm::vec3(0.0f);
    }
    game.advance(Game::kTickSeconds);
    return pollAll(conn);
  }
};

} // namespace

TEST_CASE_FIXTURE(Swim, "a shark beside a swimmer bites") {
  const int before = health();
  for (int i = 0; i < 5 && health() == before; ++i) tick();
  CHECK(health() == before - Vitals::kHpScale * entityType(EntityKind::Shark).aggressive->damage);
  CHECK(me().hurt_by == "was bitten by a Shark");
}

TEST_CASE_FIXTURE(Swim, "raw fish calms a shark: no more bites") {
  me().inventory.set(me().selected_slot, {ItemId::RAW_SUNFIN, 1});
  conn.send(InteractEntity{shark});
  game.pump();
  const auto rejected = find<CommandRejected>(pollAll(conn));
  CHECK_MESSAGE(!rejected, (rejected ? rejected->reason : ""));
  CHECK(game.entities().find(shark)->calm_ms == Game::kCalmMs);
  const int before = health();
  for (int i = 0; i < 40; ++i) tick();
  CHECK(health() == before);
}

TEST_CASE_FIXTURE(Swim, "on Peaceful a shark never bites") {
  g_settings.difficulty = Difficulty::Peaceful;
  const int before = health();
  for (int i = 0; i < 40; ++i) tick();
  CHECK(health() == before);
  CHECK(game.entities().find(shark)); // and it stays
}

TEST_CASE_FIXTURE(Swim, "riding a horse through the sea is no escape: a shark bites the rider") {
  // A tamed horse afloat at its waterline, its rider sat up out of the water.
  const float waterline = kMountWaterline * entityType(EntityKind::Horse).height;
  const glm::vec3 at{8.5f, kBase + 1.0f - waterline, 8.5f};
  auto h = game.entities().spawn(EntityKind::Horse, at);
  REQUIRE(h);
  game.entities().find(*h)->pet = PetOwner{};
  conn.send(BoardBoat{*h});
  game.pump();
  pollAll(conn);
  REQUIRE(me().riding);
  CHECK_FALSE(SharkBrain::swimming(game.world(), me().position)); // the rider's dry

  const int before = health();
  for (int i = 0; i < 40 && health() == before; ++i) {
    Entity *horse = game.entities().find(*h);
    horse->body.position = at;
    horse->body.velocity = glm::vec3(0.0f);
    game.entities().find(shark)->body.position = at + glm::vec3(0.0f, -1.0f, -1.2f);
    game.advance(Game::kTickSeconds);
    pollAll(conn);
  }
  CHECK(health() < before);
  CHECK(me().hurt_by == "was bitten by a Shark");
}
