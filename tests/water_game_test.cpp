// Water in the Game: a block taken out of water leaves water, not air, and
// water runs into the space a break opens beside or under it: falling, and
// flowing a few blocks along the ground, lower each block.
#include "doctest/doctest.h"
#include "item/item.hpp"
#include "sim/game.hpp"
#include "sim/local_connection.hpp"
#include "test_util.hpp"

namespace {

constexpr int kBase = 200; // the yard's floor: clear sky above

// A stone yard in the sky over chunk (0,0), with a pool in it two deep
// (x and z 4..6, y kBase+1..kBase+2), and one creative player beside it.
struct Pool {
  ScopedRenderDistance rd{0};
  Game game;
  LocalConnection a;
  PlayerId id = 0;

  Pool() {
    game.spawner() = Spawner{};
    game.setMode(GameMode::Creative);
    game.addClient(a);
    a.send(Join{});
    game.pump();
    std::vector<Event> evs;
    a.poll(evs);
    for (const Event &e : evs)
      if (const auto *j = std::get_if<Joined>(&e)) id = j->id;
    game.world().loadChunkSync(0, 0);
    fill(game.world(), {0, kBase, 0}, {15, kBase, 15}, BlockType::STONE);
    fill(game.world(), {0, kBase + 1, 0}, {15, kBase + 12, 15}, BlockType::AIR);
    fill(game.world(), {4, kBase + 1, 4}, {6, kBase + 2, 6}, BlockType::WATER);
    MovePlayer m;
    m.position = {3.5f, kBase + 1.0f, 3.5f};
    m.on_ground = true;
    a.send(m);
    game.pump();
    a.poll(evs);
  }

  BlockType at(glm::ivec3 p) const { return game.world().getBlockAt(glm::vec3(p) + 0.5f); }
  void set(glm::ivec3 p, BlockType b) { fill(game.world(), p, p, b); }
  void breakAt(glm::ivec3 p) {
    a.send(BreakBlock{p});
    game.pump();
  }
  void stand(glm::vec3 at) {
    MovePlayer m;
    m.position = at;
    m.on_ground = true;
    a.send(m);
    game.pump();
  }
  void place(glm::ivec3 cell, BlockType b) {
    PlayerState &ps = *game.findPlayer(id);
    ps.inventory.set(ps.selected_slot, {itemForBlock(b), 1});
    a.send(PlaceBlock{cell, {0, -1, 0}});
    game.pump();
  }
  // One step of flowing water.
  void flow() {
    for (int i = 0; i < 5; ++i) game.tick();
  }
  // Until the water stops changing.
  void settle() {
    for (int i = 0; i < 400 && game.waterFlowing(); ++i) flow();
    REQUIRE_FALSE(game.waterFlowing());
  }
};

} // namespace

TEST_CASE("a block broken in water leaves water") {
  Pool p;
  const glm::ivec3 cell{5, kBase + 1, 5};
  p.set(cell, BlockType::DIRT); // as if placed in the pool
  p.breakAt(cell);
  CHECK(p.at(cell) == BlockType::WATER);
}

TEST_CASE("a block broken at the water's surface leaves water") {
  Pool p;
  const glm::ivec3 cell{5, kBase + 2, 5};
  p.set(cell, BlockType::DIRT);
  p.breakAt(cell);
  CHECK(p.at(cell) == BlockType::WATER);
}

TEST_CASE("a block broken away from water leaves air") {
  Pool p;
  const glm::ivec3 cell{2, kBase + 1, 6};
  p.set(cell, BlockType::DIRT);
  p.breakAt(cell);
  CHECK(p.at(cell) == BlockType::AIR);
  p.flow();
  CHECK(p.at(cell) == BlockType::AIR);
}

TEST_CASE("a block broken in a stack of slabs in water leaves water") {
  Pool p;
  // A slab on each side of the cell, and a top slab over it: no water
  // touches it, but the half each slab beside it leaves is water, and flows in.
  const glm::ivec3 cell{5, kBase + 1, 5};
  for (glm::ivec3 s : {glm::ivec3(1, 0, 0), glm::ivec3(-1, 0, 0), glm::ivec3(0, 0, 1),
                       glm::ivec3(0, 0, -1)})
    p.set(cell + s, BlockType::OAK_SLAB);
  p.set(cell + glm::ivec3(0, 1, 0), BlockType::OAK_TOP_SLAB);
  p.set(cell, BlockType::OAK_PLANKS);
  p.breakAt(cell);
  CHECK(p.at(cell) == BlockType::WATER);

}

TEST_CASE("a slab put in water beside an air pocket lets the water in") {
  Pool p;
  // A pocket at the pool's edge, walled in, then a slab beside it in the water.
  const glm::ivec3 pocket{5, kBase + 1, 5};
  for (glm::ivec3 s : {glm::ivec3(1, 0, 0), glm::ivec3(-1, 0, 0), glm::ivec3(0, 0, 1),
                       glm::ivec3(0, 0, -1)})
    p.set(pocket + s, BlockType::DIRT);
  p.set(pocket + glm::ivec3(0, 1, 0), BlockType::DIRT);
  p.set(pocket, BlockType::AIR);
  p.set(pocket + glm::ivec3(1, 0, 0), BlockType::WATER);
  p.place(pocket + glm::ivec3(1, 0, 0), BlockType::OAK_SLAB);
  REQUIRE(p.at(pocket + glm::ivec3(1, 0, 0)) == BlockType::OAK_SLAB);
  p.flow();
  // Still water on one side only: it flows in, a little below the top.
  CHECK(p.at(pocket) == BlockType::WATER_FLOW_1);
}

TEST_CASE("a hole between still water on two sides fills still") {
  Pool p;
  // The pool's top layer, a cell of it taken out and walled on two sides.
  const glm::ivec3 cell{5, kBase + 2, 5};
  p.set(cell + glm::ivec3(1, 0, 0), BlockType::DIRT);
  p.set(cell + glm::ivec3(0, 0, 1), BlockType::DIRT);
  p.set(cell, BlockType::DIRT);
  p.breakAt(cell);
  CHECK(p.at(cell) == BlockType::WATER);
}

TEST_CASE("water runs out of a pool a few blocks, lower each block, and no further") {
  Pool p;
  const glm::ivec3 wall{7, kBase + 1, 5};
  p.set(wall, BlockType::DIRT);
  p.breakAt(wall);
  CHECK(p.at(wall) == BlockType::WATER_FLOW_1);
  CHECK(p.at({8, kBase + 1, 5}) == BlockType::AIR); // not yet
  p.flow();
  CHECK(p.at({8, kBase + 1, 5}) == BlockType::WATER_FLOW_2);
  p.settle();
  // The pool's top spills over the edge and falls beside it, then runs on
  // along the floor from where it lands.
  CHECK(p.at(wall) == BlockType::WATER_FALL);
  CHECK(p.at({8, kBase + 1, 5}) == BlockType::WATER_FLOW_1);
  CHECK(p.at({11, kBase + 1, 5}) == BlockType::WATER_FLOW_4);
  CHECK(p.at({12, kBase + 1, 5}) == BlockType::AIR);
  // It never rises above where it came from.
  for (int x = 0; x < 16; ++x)
    for (int z = 0; z < 16; ++z) CHECK(p.at({x, kBase + 3, z}) == BlockType::AIR);
  // The pool itself is still there, still.
  CHECK(p.at({5, kBase + 2, 5}) == BlockType::WATER);
}

TEST_CASE("flowing water dries up when what feeds it is plugged") {
  Pool p;
  // A lone source on the yard, away from the pool, let out by a break.
  const glm::ivec3 source{11, kBase + 1, 11};
  p.stand({9.5f, kBase + 1.0f, 9.5f});
  p.set(source, BlockType::WATER);
  p.set(source + glm::ivec3(1, 0, 0), BlockType::DIRT);
  p.breakAt(source + glm::ivec3(1, 0, 0));
  p.settle();
  CHECK(p.at({15, kBase + 1, 11}) == BlockType::WATER_FLOW_4);
  CHECK(p.at({11, kBase + 1, 15}) == BlockType::WATER_FLOW_4);
  CHECK(p.at({13, kBase + 1, 13}) == BlockType::WATER_FLOW_4); // round a corner
  CHECK(p.at({14, kBase + 1, 13}) == BlockType::AIR);
  p.place(source, BlockType::DIRT);
  REQUIRE(p.at(source) == BlockType::DIRT);
  p.settle();
  for (int x = 7; x < 16; ++x)
    for (int z = 7; z < 16; ++z) CHECK_FALSE(isWater(p.at({x, kBase + 1, z})));
}

TEST_CASE("water falls through a hole broken under it") {
  Pool p;
  const glm::ivec3 floor{5, kBase, 5};
  const glm::ivec3 below = floor - glm::ivec3(0, 1, 0);
  p.set(below, BlockType::AIR);
  p.set(below - glm::ivec3(0, 1, 0), BlockType::STONE); // something to land on
  p.breakAt(floor);
  CHECK(p.at(floor) == BlockType::WATER_FALL);
  p.flow();
  CHECK(p.at(below) == BlockType::WATER_FALL);
}

TEST_CASE("water pours off the edge of a drop and falls to the bottom") {
  Pool p;
  // A shaft through the yard's floor beside the pool, onto a ledge below.
  fill(p.game.world(), {8, kBase - 6, 5}, {8, kBase, 5}, BlockType::AIR);
  fill(p.game.world(), {2, kBase - 7, 0}, {15, kBase - 7, 10}, BlockType::STONE);
  const glm::ivec3 wall{7, kBase + 1, 5};
  p.set(wall, BlockType::DIRT);
  p.breakAt(wall);
  p.settle();
  for (int y = kBase - 6; y <= kBase; ++y) CHECK(p.at({8, y, 5}) == BlockType::WATER_FALL);
  // At the bottom it spreads its few blocks, and no further.
  CHECK(p.at({12, kBase - 6, 5}) == BlockType::WATER_FLOW_4);
  CHECK(p.at({13, kBase - 6, 5}) == BlockType::AIR);
  // Not out across the air beside the fall on the way down.
  CHECK(p.at({9, kBase - 3, 5}) == BlockType::AIR);
}

TEST_CASE("a cave dug into from under water gets a fall that pools on its floor") {
  Pool p;
  // A closed 3x3x3 room under the pool's floor.
  fill(p.game.world(), {3, kBase - 4, 3}, {7, kBase - 1, 7}, BlockType::STONE);
  fill(p.game.world(), {4, kBase - 3, 4}, {6, kBase - 1, 6}, BlockType::AIR);
  p.breakAt({5, kBase, 5});
  REQUIRE(p.at({5, kBase, 5}) == BlockType::WATER_FALL);
  p.settle();
  for (int y = kBase - 3; y <= kBase - 1; ++y) CHECK(p.at({5, y, 5}) == BlockType::WATER_FALL);
  // The floor round its foot runs with water; the rest of the room stays dry.
  CHECK(p.at({4, kBase - 3, 5}) == BlockType::WATER_FLOW_1);
  CHECK(p.at({4, kBase - 3, 4}) == BlockType::WATER_FLOW_2);
  for (int y = kBase - 2; y <= kBase - 1; ++y)
    for (int x = 4; x <= 6; ++x)
      for (int z = 4; z <= 6; ++z)
        if (x != 5 || z != 5) CHECK(p.at({x, y, z}) == BlockType::AIR);
  // The pool above doesn't drain.
  CHECK(p.at({5, kBase + 1, 5}) == BlockType::WATER);
}
