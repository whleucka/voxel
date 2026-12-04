// Lava: the block, how it's drawn, how bodies move in it, and how it burns
// players and creatures in the Game.
#include "doctest/doctest.h"
#include "block/block_data.hpp"
#include "chunk/chunk.hpp"
#include "chunk/chunk_mesh.hpp"
#include "item/item.hpp"
#include "physics/physics_body.hpp"
#include "sim/game.hpp"
#include "sim/local_connection.hpp"
#include "test_util.hpp"
#include "world/world.hpp"
#include <algorithm>

namespace {

constexpr int kBase = 200; // the floor: clear sky above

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

// A stone floor in the sky over chunk (0,0) with a lava pool two deep in it
// (x and z 8..10, y kBase-1..kBase), and one player standing off to the side.
struct Pit {
  ScopedRenderDistance rd{0};
  Game game;
  LocalConnection a;
  PlayerId id = 0;
  static inline const glm::vec3 kDry{3.5f, kBase + 1.0f, 3.5f};
  static inline const glm::vec3 kInLava{9.5f, kBase - 1.0f, 9.5f};

  Pit() {
    game.spawner() = Spawner{};
    game.setMode(GameMode::Survival);
    game.addClient(a);
    a.send(Join{});
    game.pump();
    auto joined = find<Joined>(pollAll(a));
    REQUIRE(joined);
    id = joined->id;
    game.world().loadChunkSync(0, 0);
    fill(game.world(), {0, kBase - 3, 0}, {15, kBase, 15}, BlockType::STONE);
    fill(game.world(), {0, kBase + 1, 0}, {15, kBase + 12, 15}, BlockType::AIR);
    fill(game.world(), {8, kBase - 1, 8}, {10, kBase, 10}, BlockType::LAVA);
    stand(kDry);
  }
  PlayerState &ps() { return *game.findPlayer(id); }
  std::vector<Event> run(Command cmd) {
    a.send(std::move(cmd));
    game.pump();
    return pollAll(a);
  }
  void stand(glm::vec3 at) {
    MovePlayer m;
    m.position = at;
    m.on_ground = true;
    m.respawn = ps().respawn;
    run(m);
  }
  void ticks(int n) {
    for (int i = 0; i < n; ++i) game.tick();
  }
  BlockType at(glm::ivec3 p) const { return game.world().getBlockAt(glm::vec3(p) + 0.5f); }
};

constexpr int kTicksPerHit = Game::kLavaIntervalMs / Game::kTickMs;

} // namespace

// ─── The block ─────────────────────────────────────────────────────────

TEST_CASE("lava is a liquid, but not water") {
  CHECK(isLava(BlockType::LAVA));
  CHECK(isLiquid(BlockType::LAVA));
  CHECK_FALSE(isWater(BlockType::LAVA));
  CHECK(isWater(BlockType::WATER));
  CHECK_FALSE(isLava(BlockType::WATER));
  // Waded through, never stood on, and no spawn or path goes through it.
  CHECK_FALSE(blocksMovement(BlockType::LAVA));
  CHECK_FALSE(isPassable(BlockType::LAVA));
  CHECK_FALSE(isTransparent(BlockType::LAVA)); // drawn with the solid blocks
}

TEST_CASE("lava lights up round it as brightly as a lamp, and the sky doesn't get through") {
  CHECK(blockLightEmission(BlockType::LAVA) == 15);
  CHECK(skyLightOpacity(BlockType::LAVA) == 15);
  CHECK(blockName(BlockType::LAVA) == "Lava");
}

TEST_CASE("lava has a tile of its own, on every face") {
  const BlockTexture &t = block_data.at(BlockType::LAVA);
  CHECK(t.top == kLavaTile);
  CHECK(t.side == kLavaTile);
  CHECK(t.bottom == kLavaTile);
  for (const auto &[type, tex] : block_data) {
    if (type == BlockType::LAVA) continue;
    CAPTURE(blockName(type));
    CHECK(tex.top != kLavaTile);
    CHECK(tex.side != kLavaTile);
    CHECK(tex.bottom != kLavaTile);
  }
}

TEST_CASE("lava is in the creative palette, and breaking it gives nothing") {
  const auto &palette = paletteItems();
  CHECK(std::find(palette.begin(), palette.end(), itemForBlock(BlockType::LAVA)) != palette.end());
  CHECK_FALSE(dropFor(BlockType::LAVA));
}

// ─── Drawing ───────────────────────────────────────────────────────────

TEST_CASE("lava is drawn with the solid blocks, with no shading at its corners") {
  ScopedRenderDistance rd{0};
  World world;
  world.loadChunkSync(0, 0);
  fill(world, {0, kBase - 2, 0}, {15, kBase + 4, 15}, BlockType::AIR);
  fill(world, {4, kBase - 2, 4}, {12, kBase - 1, 12}, BlockType::STONE);
  fill(world, {5, kBase, 5}, {6, kBase, 6}, BlockType::LAVA);
  fill(world, {7, kBase, 5}, {7, kBase + 1, 5}, BlockType::STONE); // beside it, to shade
  auto chunk = world.getChunk(0, 0);
  REQUIRE(chunk);
  ChunkMesh mesh;
  TextureManager unused; // generateCPU makes no GL calls
  mesh.generateCPU(&world, *chunk, unused);
  auto isLavaTile = [](const BlockVertex &v) {
    return glm::ivec2(v.tileX, v.tileY) == kLavaTile;
  };
  const auto &opaque = mesh.vertexData();
  const auto &blended = mesh.transparentVertexData();
  CHECK(std::none_of(blended.begin(), blended.end(), isLavaTile));
  int faces = 0;
  for (size_t i = 0; i + 3 < opaque.size(); i += 4) {
    if (!isLavaTile(opaque[i])) continue;
    ++faces;
    for (size_t k = i; k < i + 4; ++k) CHECK((opaque[k].ao & 0x3) == 3);
  }
  // Its top, and its sides toward the air (not toward the stone beside it).
  CHECK(faces > 0);
}

// ─── Moving in it ──────────────────────────────────────────────────────

TEST_CASE("a body in lava swims, slowed far more than in water") {
  ScopedRenderDistance rd{0};
  World world;
  world.loadChunkSync(0, 0);
  fill(world, {0, kBase - 4, 0}, {15, kBase + 4, 15}, BlockType::AIR);
  fill(world, {0, kBase - 4, 0}, {15, kBase - 4, 15}, BlockType::STONE);
  fill(world, {1, kBase - 3, 1}, {6, kBase + 1, 14}, BlockType::WATER);
  fill(world, {9, kBase - 3, 1}, {14, kBase + 1, 14}, BlockType::LAVA);

  auto drift = [&](glm::vec3 from) {
    PhysicsBody b;
    b.position = from;
    b.velocity = {4.0f, 0.0f, 0.0f};
    b.updateWater(&world);
    for (int i = 0; i < 10; ++i) b.step(1.0f / 20.0f, &world);
    return b;
  };
  const PhysicsBody water = drift({2.5f, kBase - 2.0f, 8.5f});
  const PhysicsBody lava = drift({10.5f, kBase - 2.0f, 8.5f});
  CHECK(water.underwater);
  CHECK_FALSE(water.in_lava);
  CHECK_FALSE(water.eyes_in_lava);
  CHECK(lava.underwater);
  CHECK(lava.in_lava);
  CHECK(lava.eyes_in_lava);
  CHECK(lava.position.x - 10.5f < water.position.x - 2.5f);
}

// ─── Burning ───────────────────────────────────────────────────────────

TEST_CASE_FIXTURE(Pit, "lava hurts every half second while you're in it") {
  ticks(1);
  CHECK(ps().vitals.health() == Vitals::kMax); // beside it: fine

  stand(kInLava);
  ticks(kTicksPerHit - 1);
  CHECK(ps().vitals.health() == Vitals::kMax);
  ticks(1);
  CHECK(ps().vitals.health() == Vitals::kMax - Game::kLavaDamage);
  ticks(kTicksPerHit);
  CHECK(ps().vitals.health() == Vitals::kMax - 2 * Game::kLavaDamage);
  CHECK(ps().hurt_by == "tried to swim in lava");
}

TEST_CASE_FIXTURE(Pit, "lava is deadly if you stay in it") {
  stand(kInLava);
  ticks(Vitals::kMax / Game::kLavaDamage * kTicksPerHit + 1);
  CHECK(ps().vitals.dead());
}

TEST_CASE_FIXTURE(Pit, "out of lava you burn a point a second for a while, then stop") {
  stand(kInLava);
  ticks(kTicksPerHit);
  const int hurt = ps().vitals.health();
  stand(kDry);
  ticks(1000 / Game::kTickMs);
  CHECK(ps().vitals.health() == hurt - Game::kLavaBurnDamage);
  ticks(Game::kLavaBurnMs / Game::kTickMs);
  const int after = ps().vitals.health();
  CHECK(after == hurt - (Game::kLavaBurnMs / 1000) * Game::kLavaBurnDamage);
  CHECK(ps().hurt_by == "burned to a crisp");
  ticks(4000 / Game::kTickMs);
  CHECK(ps().vitals.health() >= after); // put out (and healing, if anything)
  CHECK(ps().burning_ms == 0);
}

TEST_CASE_FIXTURE(Pit, "jumping in water puts the fire out") {
  fill(game.world(), {2, kBase + 1, 12}, {2, kBase + 1, 12}, BlockType::WATER);
  stand(kInLava);
  ticks(kTicksPerHit);
  const int hurt = ps().vitals.health();
  stand({2.5f, kBase + 1.0f, 12.5f});
  ticks(2000 / Game::kTickMs);
  CHECK(ps().vitals.health() == hurt);
  CHECK(ps().burning_ms == 0);
}

TEST_CASE_FIXTURE(Pit, "lava doesn't hurt in creative") {
  game.setMode(GameMode::Creative);
  stand(kInLava);
  ticks(40);
  CHECK(ps().vitals.health() == Vitals::kMax);
}

TEST_CASE_FIXTURE(Pit, "a creature in lava burns fast; a tamed pet and a dropped item don't") {
  auto creature = game.entities().spawn(EntityKind::TestCreature, kInLava);
  auto puppy = game.entities().spawn(EntityKind::Puppy, kInLava);
  auto item = game.entities().spawn(EntityKind::DroppedItem, kInLava);
  REQUIRE((creature && puppy && item));
  game.entities().find(*puppy)->pet = PetOwner{};
  game.entities().find(*item)->item = {ItemId::RUBY, 1};
  const int full = game.entities().find(*creature)->health;
  auto hold = [&] { // they wander and fall: keep them in it
    for (auto eid : {*creature, *puppy, *item})
      if (Entity *e = game.entities().find(eid)) {
        e->body.position = kInLava;
        e->body.velocity = glm::vec3(0.0f);
      }
  };
  for (int t = 0; t < 1000 / Game::kTickMs; ++t) {
    hold();
    game.tick();
  }
  const Entity *c = game.entities().find(*creature);
  CHECK((!c || c->health <= full - 4)); // four points a second, or dead
  const Entity *p = game.entities().find(*puppy);
  REQUIRE(p);
  CHECK(p->burning_ms == 0);
  REQUIRE(game.entities().find(*item));
}

// ─── Breaking, placing and water ───────────────────────────────────────

TEST_CASE_FIXTURE(Pit, "lava can't be broken") {
  game.setMode(GameMode::Creative);
  stand({8.5f, kBase + 1.0f, 7.5f});
  auto evs = run(BreakBlock{{8, kBase, 8}});
  auto rejected = find<CommandRejected>(evs);
  REQUIRE(rejected);
  CHECK(rejected->reason == "break: unbreakable block");
  CHECK(at({8, kBase, 8}) == BlockType::LAVA);
}

TEST_CASE_FIXTURE(Pit, "a block put in lava takes its place") {
  game.setMode(GameMode::Creative);
  stand({8.5f, kBase + 1.0f, 6.5f});
  ps().inventory.set(ps().selected_slot, {itemForBlock(BlockType::COBBLESTONE), 1});
  auto evs = run(PlaceBlock{{8, kBase, 8}, {0, 0, -1}});
  CHECK_FALSE(find<CommandRejected>(evs));
  CHECK(at({8, kBase, 8}) == BlockType::COBBLESTONE);
}

TEST_CASE_FIXTURE(Pit, "a block broken under lava leaves air: lava doesn't run like water") {
  game.setMode(GameMode::Creative);
  stand({8.5f, kBase + 1.0f, 6.5f});
  const glm::ivec3 under{9, kBase - 2, 9};
  run(BreakBlock{under});
  ticks(20);
  CHECK(at(under) == BlockType::AIR);
}
