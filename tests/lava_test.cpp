// Lava: the block, how it's drawn, how bodies move in it, and how it burns
// players and creatures in the Game.
#include "doctest/doctest.h"
#include "block/block_data.hpp"
#include "chunk/chunk.hpp"
#include "chunk/chunk_mesh.hpp"
#include "item/item.hpp"
#include "item/mining.hpp"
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
  // Puts a block as a creative player would (so the lava round it wakes).
  void place(glm::ivec3 p, BlockType b) {
    game.setMode(GameMode::Creative);
    stand({p.x + 0.5f, kBase + 1.0f, p.z - 1.5f}); // in reach
    ps().inventory.set(ps().selected_slot, {itemForBlock(b), 1});
    auto evs = run(PlaceBlock{p, {0, -1, 0}});
    auto rejected = find<CommandRejected>(evs);
    REQUIRE_MESSAGE(!rejected, (rejected ? rejected->reason : ""));
  }
  // Until the lava has stopped moving (or a minute has gone).
  void settle() {
    for (int i = 0; i < 60 * 1000 / Game::kTickMs && game.lavaFlowing(); ++i) game.tick();
    CHECK_FALSE(game.lavaFlowing());
  }
  // Every lava cell in the yard over the floor.
  int lavaOnFloor() const {
    int n = 0;
    for (int y = kBase + 1; y <= kBase + 8; ++y)
      for (int z = 0; z < 16; ++z)
        for (int x = 0; x < 16; ++x) n += isLava(at({x, y, z}));
    return n;
  }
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

TEST_CASE("lava, still or flowing, has a tile of its own, on every face") {
  for (BlockType b : {BlockType::LAVA, BlockType::LAVA_FALL, BlockType::LAVA_FLOW_1,
                      BlockType::LAVA_FLOW_2, BlockType::LAVA_FLOW_3}) {
    const BlockTexture &t = block_data.at(b);
    CHECK(t.top == kLavaTile);
    CHECK(t.side == kLavaTile);
    CHECK(t.bottom == kLavaTile);
  }
  for (const auto &[type, tex] : block_data) {
    if (isLava(type)) continue;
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


// ─── Flowing ───────────────────────────────────────────────────────────

TEST_CASE("flowing lava's levels") {
  CHECK(isFlowingLava(BlockType::LAVA_FLOW_2));
  CHECK_FALSE(isFlowingLava(BlockType::LAVA));
  CHECK(lavaDistance(BlockType::LAVA) == 0);
  CHECK(lavaDistance(BlockType::LAVA_FALL) == 0);
  CHECK(lavaDistance(BlockType::LAVA_FLOW_3) == 3);
  CHECK(lavaFlow(1) == BlockType::LAVA_FLOW_1);
  CHECK(lavaFlow(kLavaReach) == BlockType::LAVA_FLOW_3);
  CHECK(lavaHeight(BlockType::LAVA_FLOW_1) < lavaHeight(BlockType::LAVA));
  CHECK(lavaHeight(BlockType::LAVA_FLOW_3) < lavaHeight(BlockType::LAVA_FLOW_2));
  // Only a source is ever held.
  const auto &palette = paletteItems();
  for (BlockType b : {BlockType::LAVA_FALL, BlockType::LAVA_FLOW_1, BlockType::LAVA_FLOW_3})
    CHECK(std::find(palette.begin(), palette.end(), itemForBlock(b)) == palette.end());
}

TEST_CASE_FIXTURE(Pit, "lava on the ground spreads three blocks, lower each block") {
  stand({12.5f, kBase + 1.0f, 3.5f});
  place({3, kBase + 1, 12}, BlockType::LAVA);
  settle();
  CHECK(at({3, kBase + 1, 12}) == BlockType::LAVA);
  CHECK(at({4, kBase + 1, 12}) == BlockType::LAVA_FLOW_1);
  CHECK(at({5, kBase + 1, 12}) == BlockType::LAVA_FLOW_2);
  CHECK(at({6, kBase + 1, 12}) == BlockType::LAVA_FLOW_3);
  CHECK(at({7, kBase + 1, 12}) == BlockType::AIR);
  CHECK(at({4, kBase + 1, 13}) == BlockType::LAVA_FLOW_2); // round the corner
  CHECK(at({3, kBase + 2, 12}) == BlockType::AIR);         // never up
}

TEST_CASE_FIXTURE(Pit, "lava moves slower than water: a block every few steps") {
  stand({12.5f, kBase + 1.0f, 3.5f});
  place({3, kBase + 1, 12}, BlockType::LAVA);
  for (int i = 0; i < 500 / Game::kTickMs; ++i) game.tick();
  CHECK(at({5, kBase + 1, 12}) == BlockType::AIR); // not two blocks in half a second
}

TEST_CASE_FIXTURE(Pit, "lava falls off a ledge and spreads again where it lands") {
  stand({12.5f, kBase + 1.0f, 12.5f});
  fill(game.world(), {3, kBase + 1, 3}, {3, kBase + 3, 3}, BlockType::STONE); // a pillar
  place({3, kBase + 4, 3}, BlockType::LAVA);
  settle();
  CHECK(at({4, kBase + 4, 3}) == BlockType::LAVA_FLOW_1); // off the edge...
  CHECK(at({5, kBase + 4, 3}) == BlockType::AIR);         // ...it falls, not on out
  CHECK(at({4, kBase + 2, 3}) == BlockType::LAVA_FALL);
  CHECK(at({4, kBase + 1, 3}) == BlockType::LAVA_FALL);   // where it lands
  CHECK(at({5, kBase + 1, 3}) == BlockType::LAVA_FLOW_1);
  CHECK(at({7, kBase + 1, 3}) == BlockType::LAVA_FLOW_3);
  CHECK(at({8, kBase + 1, 3}) == BlockType::AIR);
}

TEST_CASE_FIXTURE(Pit, "plug the source and its flow dries up") {
  stand({12.5f, kBase + 1.0f, 3.5f});
  place({3, kBase + 1, 12}, BlockType::LAVA);
  settle();
  REQUIRE(lavaOnFloor() > 1);
  place({3, kBase + 1, 12}, BlockType::COBBLESTONE);
  settle();
  CHECK(lavaOnFloor() == 0);
  CHECK(at({3, kBase + 1, 12}) == BlockType::COBBLESTONE);
}

TEST_CASE_FIXTURE(Pit, "break the floor under a flow and the lava pours through") {
  stand({12.5f, kBase + 1.0f, 3.5f});
  place({3, kBase + 1, 12}, BlockType::LAVA);
  settle();
  run(BreakBlock{{5, kBase, 12}});
  settle();
  CHECK(at({5, kBase, 12}) == BlockType::LAVA_FALL);
  // It falls rather than going on along the floor past the hole.
  CHECK(at({6, kBase + 1, 12}) == BlockType::AIR);
}

TEST_CASE_FIXTURE(Pit, "lava burns through tall grass in its way") {
  stand({12.5f, kBase + 1.0f, 3.5f});
  fill(game.world(), {4, kBase + 1, 12}, {4, kBase + 1, 12}, BlockType::TALL_GRASS);
  place({3, kBase + 1, 12}, BlockType::LAVA);
  settle();
  CHECK(at({4, kBase + 1, 12}) == BlockType::LAVA_FLOW_1);
}

TEST_CASE_FIXTURE(Pit, "flowing lava that meets water hardens to cobblestone") {
  stand({12.5f, kBase + 1.0f, 3.5f});
  fill(game.world(), {6, kBase + 1, 12}, {6, kBase + 1, 12}, BlockType::WATER);
  place({3, kBase + 1, 12}, BlockType::LAVA);
  settle();
  CHECK(at({5, kBase + 1, 12}) == BlockType::COBBLESTONE);
  CHECK(at({4, kBase + 1, 12}) == BlockType::LAVA_FLOW_1);
  CHECK(at({6, kBase + 1, 12}) == BlockType::WATER);
}

TEST_CASE_FIXTURE(Pit, "a lava source that meets water hardens to obsidian") {
  stand({12.5f, kBase + 1.0f, 3.5f});
  fill(game.world(), {6, kBase + 1, 12}, {6, kBase + 1, 12}, BlockType::WATER);
  place({5, kBase + 1, 12}, BlockType::LAVA);
  settle();
  CHECK(at({5, kBase + 1, 12}) == BlockType::OBSIDIAN);
  CHECK(lavaOnFloor() == 0); // and what it had begun to feed dried up
}

TEST_CASE_FIXTURE(Pit, "water running onto lava hardens it") {
  // Water in the floor, one block of stone from the lava pit's edge.
  fill(game.world(), {12, kBase, 9}, {12, kBase, 9}, BlockType::WATER);
  game.setMode(GameMode::Creative);
  stand({12.5f, kBase + 1.0f, 6.5f});
  run(BreakBlock{{11, kBase, 9}}); // the water runs into the gap...
  CHECK(at({11, kBase, 9}) == BlockType::WATER);
  for (int i = 0; i < 400 && (game.waterFlowing() || game.lavaFlowing()); ++i) game.tick();
  // ...and the pit's lava it touches hardens.
  CHECK(at({10, kBase, 9}) == BlockType::OBSIDIAN);
  CHECK(at({9, kBase, 9}) == BlockType::LAVA); // only where it touched
}

// ─── Obsidian ──────────────────────────────────────────────────────────

TEST_CASE("obsidian is dug with an iron pickaxe or better, slowly, and drops itself") {
  CHECK(blockName(BlockType::OBSIDIAN) == "Obsidian");
  CHECK(dropFor(BlockType::OBSIDIAN) == itemForBlock(BlockType::OBSIDIAN));
  CHECK(dropsWith(BlockType::OBSIDIAN, ItemId::IRON_PICKAXE));
  CHECK(dropsWith(BlockType::OBSIDIAN, ItemId::DIAMOND_PICKAXE));
  CHECK_FALSE(dropsWith(BlockType::OBSIDIAN, ItemId::STONE_PICKAXE));
  CHECK(breakMs(BlockType::OBSIDIAN, ItemId::DIAMOND_PICKAXE) >= 5000);
  CHECK(block_data.at(BlockType::OBSIDIAN).side == kObsidianTile);
  CHECK(blocksMovement(BlockType::OBSIDIAN));
}

// ─── Drawing a flow ────────────────────────────────────────────────────

TEST_CASE("a flow's surface stands lower the further it has come; under lava it fills the cell") {
  ScopedRenderDistance rd{0};
  World world;
  world.loadChunkSync(0, 0);
  fill(world, {0, kBase - 2, 0}, {15, kBase + 4, 15}, BlockType::AIR);
  fill(world, {2, kBase - 1, 2}, {12, kBase - 1, 12}, BlockType::STONE);
  fill(world, {4, kBase, 4}, {4, kBase, 4}, BlockType::LAVA_FLOW_3);
  fill(world, {8, kBase, 8}, {8, kBase + 1, 8}, BlockType::LAVA); // two deep
  fill(world, {9, kBase, 8}, {9, kBase, 8}, BlockType::STONE);    // beside it
  auto chunk = world.getChunk(0, 0);
  REQUIRE(chunk);
  ChunkMesh mesh;
  TextureManager unused;
  mesh.generateCPU(&world, *chunk, unused);
  const auto &v = mesh.vertexData();
  auto topAt = [&](int x, int z) -> std::vector<int> {
    std::vector<int> ys;
    for (size_t i = 0; i + 3 < v.size(); i += 4) {
      if (glm::ivec2(v[i].tileX, v[i].tileY) != kLavaTile || (v[i].faceId & 7) != Face::Top)
        continue;
      if (v[i].posX / int(kPosScale) == x && v[i].posZ / int(kPosScale) == z)
        ys.push_back(v[i].posY);
    }
    return ys;
  };
  const int s = int(kPosScale);
  CHECK(topAt(4, 4) == std::vector<int>{kBase * s + 5});
  // The deep pool: only its top cell's top, a little below the brim.
  CHECK(topAt(8, 8) == std::vector<int>{(kBase + 1) * s + 14});
  // The stone beside the pool shows its face toward it, above its surface.
  bool stone_face = false;
  for (size_t i = 0; i + 3 < v.size(); i += 4) {
    if ((v[i].faceId & 7) != Face::Left || v[i].posX != 9 * s ||
        glm::ivec2(v[i].tileX, v[i].tileY) == kLavaTile)
      continue;
    int lo_y = 1 << 30, lo_z = 1 << 30, hi_z = -(1 << 30);
    for (size_t k = i; k < i + 4; ++k) {
      lo_y = std::min<int>(lo_y, v[k].posY);
      lo_z = std::min<int>(lo_z, v[k].posZ);
      hi_z = std::max<int>(hi_z, v[k].posZ);
    }
    if (lo_y == kBase * s && lo_z <= 8 * s && hi_z >= 9 * s) stone_face = true;
  }
  CHECK(stone_face);
}
