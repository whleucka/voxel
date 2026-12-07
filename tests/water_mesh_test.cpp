#include "doctest/doctest.h"
#include "chunk/chunk.hpp"
#include "block/block_data.hpp"
#include "chunk/chunk_mesh.hpp"
#include "test_util.hpp"
#include "world/world.hpp"
#include <set>

namespace {

constexpr int kBase = 200; // clear sky above chunk (0,0)

// Which faces (by faceId) the chunk's blended mesh has around one cell.
std::multiset<int> waterFacesAt(World &world, glm::ivec3 cell) {
  auto chunk = world.getChunk(0, 0);
  REQUIRE(chunk);
  ChunkMesh mesh;
  TextureManager unused; // generateCPU doesn't touch it, and makes no GL calls
  mesh.generateCPU(&world, *chunk, unused);
  const auto &v = mesh.transparentVertexData();
  std::multiset<int> faces;
  for (size_t i = 0; i + 3 < v.size(); i += 4) {
    // A face's four corners, positions scaled; its cell is their minimum.
    glm::ivec3 lo(1 << 30);
    for (size_t k = i; k < i + 4; ++k)
      lo = glm::min(lo, glm::ivec3(v[k].posX, v[k].posY, v[k].posZ) / int(kPosScale));
    // Top faces sit at y + 1, +X at x + 1, +Z at z + 1.
    int f = v[i].faceId;
    glm::ivec3 c = lo - glm::ivec3(f == 3 ? 1 : 0, f == 0 ? 1 : 0, f == 4 ? 1 : 0);
    if (c == cell) faces.insert(f);
  }
  return faces;
}

// How many of the blended mesh's faces of kind `face` lie on `cell`'s top
// (Top or Bottom faces at y + 1) and cover it, merged faces included.
int waterFacesOverTop(World &world, glm::ivec3 cell, int face) {
  auto chunk = world.getChunk(0, 0);
  REQUIRE(chunk);
  ChunkMesh mesh;
  TextureManager unused;
  mesh.generateCPU(&world, *chunk, unused);
  const auto &v = mesh.transparentVertexData();
  int n = 0;
  for (size_t i = 0; i + 3 < v.size(); i += 4) {
    if ((v[i].faceId & 7) != face) continue;
    glm::ivec3 lo(1 << 30), hi(-(1 << 30));
    for (size_t k = i; k < i + 4; ++k) {
      glm::ivec3 p = glm::ivec3(v[k].posX, v[k].posY, v[k].posZ) / int(kPosScale);
      lo = glm::min(lo, p);
      hi = glm::max(hi, p);
    }
    if (lo.y == cell.y + 1 && lo.x <= cell.x && hi.x > cell.x && lo.z <= cell.z &&
        hi.z > cell.z)
      ++n;
  }
  return n;
}

} // namespace

TEST_CASE("a pool beside open air shows its sides; one walled in shows only its top") {
  World world;
  world.loadChunkSync(0, 0);
  fill(world, {0, kBase - 2, 0}, {15, kBase + 4, 15}, BlockType::AIR);
  fill(world, {2, kBase - 1, 2}, {12, kBase - 1, 12}, BlockType::STONE); // the floor

  // A cave pool: one block of water on the floor, open air all round.
  glm::ivec3 pool{5, kBase, 5};
  fill(world, pool, pool, BlockType::WATER);
  std::multiset<int> faces = waterFacesAt(world, pool);
  CHECK(faces.count(Face::Top) == 1);
  CHECK(faces.count(Face::Left) == 1);
  CHECK(faces.count(Face::Right) == 1);
  CHECK(faces.count(Face::Front) == 1);
  CHECK(faces.count(Face::Back) == 1);
  CHECK(faces.count(Face::Bottom) == 0); // it sits on rock

  // Walled in by stone on three sides and more water on the fourth: top only.
  fill(world, {4, kBase, 4}, {6, kBase, 6}, BlockType::STONE);
  fill(world, pool, pool + glm::ivec3(0, 0, 1), BlockType::WATER);
  faces = waterFacesAt(world, pool);
  CHECK(faces.count(Face::Top) == 1);
  CHECK(faces.size() == 1);
}

TEST_CASE("a slab in the sea's top layer leaves no dry pocket; seabed coral isn't walled") {
  World world;
  world.loadChunkSync(0, 0);
  fill(world, {0, kBase - 2, 0}, {15, kBase + 4, 15}, BlockType::AIR);
  fill(world, {2, kBase - 2, 2}, {12, kBase - 2, 12}, BlockType::STONE); // the seabed
  fill(world, {3, kBase - 1, 3}, {11, kBase, 11}, BlockType::WATER);     // two deep

  // A slab in the top layer: the water fills the half it leaves, so none of
  // the water round it walls it, nor the water under it.
  const glm::ivec3 slab{6, kBase, 6};
  for (BlockType b : {BlockType::OAK_SLAB, BlockType::OAK_TOP_SLAB}) {
    CAPTURE(static_cast<int>(b));
    fill(world, slab, slab, b);
    CHECK(waterFacesAt(world, slab + glm::ivec3(-1, 0, 0)).count(Face::Right) == 0);
    CHECK(waterFacesAt(world, slab + glm::ivec3(1, 0, 0)).count(Face::Left) == 0);
    CHECK(waterFacesAt(world, slab + glm::ivec3(0, 0, -1)).count(Face::Front) == 0);
    CHECK(waterFacesAt(world, slab + glm::ivec3(0, 0, 1)).count(Face::Back) == 0);
    CHECK(waterFacesOverTop(world, slab - glm::ivec3(0, 1, 0), Face::Top) == 0);
    // Over a bottom slab the surface runs on, both ways up; a top slab is it.
    const int bottom = b == BlockType::OAK_SLAB ? 1 : 0;
    CHECK(waterFacesOverTop(world, slab, Face::Top) == bottom);
    CHECK(waterFacesOverTop(world, slab, Face::Bottom) == bottom);
  }
  { // and no water corner is darkened by the slab beside it
    ChunkMesh mesh;
    TextureManager unused;
    mesh.generateCPU(&world, *world.getChunk(0, 0), unused);
    for (const BlockVertex &v : mesh.transparentVertexData()) CHECK((v.ao & 3) == 3);
  }

  // A slab in the top layer with something on it: no surface over it, under a
  // full block or a wet top slab.
  const glm::ivec3 under{7, kBase - 1, 7};
  fill(world, under, under, BlockType::OAK_SLAB);
  for (BlockType over : {BlockType::OAK_PLANKS, BlockType::OAK_TOP_SLAB}) {
    CAPTURE(static_cast<int>(over));
    fill(world, under + glm::ivec3(0, 1, 0), under + glm::ivec3(0, 1, 0), over);
    CHECK(waterFacesOverTop(world, under, Face::Top) == 0);
    CHECK(waterFacesOverTop(world, under, Face::Bottom) == 0);
  }
  fill(world, under, under + glm::ivec3(0, 1, 0), BlockType::WATER);

  // A slab on the surface, over the water: the surface shows under it.
  const glm::ivec3 dock{8, kBase + 1, 8};
  fill(world, dock, dock, BlockType::OAK_SLAB);
  CHECK(waterFacesOverTop(world, dock - glm::ivec3(0, 1, 0), Face::Top) == 1);

  // Coral on the seabed, water over it: no walls round it.
  const glm::ivec3 coral{9, kBase - 1, 9};
  fill(world, coral, coral, BlockType::BLUE_CORAL);
  CHECK(waterFacesAt(world, coral + glm::ivec3(-1, 0, 0)).count(Face::Right) == 0);
  CHECK(waterFacesAt(world, coral + glm::ivec3(0, 0, 1)).count(Face::Back) == 0);

  // A block dug out of the top layer leaves a hole walled with water.
  const glm::ivec3 hole{4, kBase, 9};
  fill(world, hole, hole, BlockType::AIR);
  CHECK(waterFacesAt(world, hole + glm::ivec3(1, 0, 0)).count(Face::Left) == 1);
}

TEST_CASE("water at the edge of the loaded world doesn't wall itself off") {
  World world;
  world.loadChunkSync(0, 0); // chunk (1, 0), past +X, isn't loaded
  fill(world, {0, kBase - 2, 0}, {15, kBase + 4, 15}, BlockType::AIR);
  fill(world, {12, kBase - 1, 2}, {15, kBase - 1, 12}, BlockType::STONE);
  fill(world, {12, kBase, 2}, {15, kBase, 12}, BlockType::STONE);
  glm::ivec3 edge{15, kBase, 5};
  fill(world, edge, edge, BlockType::WATER);
  fill(world, edge + glm::ivec3(0, 0, 1), edge + glm::ivec3(0, 0, 1), BlockType::AIR);
  std::multiset<int> faces = waterFacesAt(world, edge);
  CHECK(faces.count(Face::Right) == 0); // toward the unloaded chunk
  CHECK(faces.count(Face::Front) == 1); // toward the air beside it
}

TEST_CASE("a door is drawn as its thin panel, and its neighbours keep their faces") {
  World world;
  world.loadChunkSync(0, 0);
  fill(world, {0, kBase - 2, 0}, {15, kBase + 4, 15}, BlockType::AIR);
  fill(world, {2, kBase - 1, 2}, {12, kBase - 1, 12}, BlockType::STONE);
  const glm::ivec3 cell{5, kBase, 5};
  for (bool open : {false, true}) {
    CAPTURE(open);
    BlockType door = doorBlock(false, DoorFacing::North, open);
    fill(world, cell, cell, door);
    fill(world, cell + glm::ivec3(1, 0, 0), cell + glm::ivec3(1, 0, 0), BlockType::STONE);

    auto chunk = world.getChunk(0, 0);
    ChunkMesh mesh;
    TextureManager unused;
    mesh.generateCPU(&world, *chunk, unused);
    // The door's corners: everything strictly inside its cell's span.
    glm::vec3 lo(1e9f), hi(-1e9f);
    int corners = 0;
    bool stone_face_toward_door = false;
    for (const BlockVertex &v : mesh.vertexData()) {
      glm::vec3 p = glm::vec3(v.posX, v.posY, v.posZ) / kPosScale;
      if ((v.faceId & 7) == Face::Left && p.x == cell.x + 1 && p.y >= cell.y &&
          p.y <= cell.y + 1 && p.z >= cell.z && p.z <= cell.z + 1)
        stone_face_toward_door = true;
      if (v.tileY != kDoorBottomTile.y || v.tileX < kDoorBottomTile.x ||
          v.tileX > kDoorEdgeTile.x)
        continue;
      ++corners;
      lo = glm::min(lo, p);
      hi = glm::max(hi, p);
    }
    CHECK(corners == 24); // six faces
    DoorBox box = doorPanel(door);
    CHECK(lo == glm::vec3(cell) + box.lo);
    CHECK(hi == glm::vec3(cell) + box.hi);
    CHECK(stone_face_toward_door);
  }
}

TEST_CASE("a bed is drawn low, with its pillow at the head end, and its neighbours keep their faces") {
  World world;
  world.loadChunkSync(0, 0);
  fill(world, {0, kBase - 2, 0}, {15, kBase + 4, 15}, BlockType::AIR);
  fill(world, {2, kBase - 1, 2}, {12, kBase - 1, 12}, BlockType::STONE);
  const glm::ivec3 foot{5, kBase, 5}, head{6, kBase, 5}; // facing east
  fill(world, foot, foot, bedBlock(BedColour::Green, false, DoorFacing::East));
  fill(world, head, head, bedBlock(BedColour::Green, true, DoorFacing::East));
  fill(world, head + glm::ivec3(1, 0, 0), head + glm::ivec3(1, 0, 0), BlockType::STONE);

  auto chunk = world.getChunk(0, 0);
  ChunkMesh mesh;
  TextureManager unused;
  mesh.generateCPU(&world, *chunk, unused);
  const glm::ivec2 blanket = bedBlanketTile(BedColour::Green);
  glm::vec3 lo(1e9f), hi(-1e9f), pillow_lo(1e9f), pillow_hi(-1e9f);
  int blanket_corners = 0;
  bool stone_face_toward_bed = false;
  for (const BlockVertex &v : mesh.vertexData()) {
    glm::vec3 p = glm::vec3(v.posX, v.posY, v.posZ) / kPosScale;
    glm::ivec2 tile(v.tileX, v.tileY);
    if ((v.faceId & 7) == Face::Left && p.x == head.x + 1 && p.y >= head.y &&
        p.y <= head.y + 1 && p.z >= head.z && p.z <= head.z + 1)
      stone_face_toward_bed = true;
    if (tile != kBedFrameTile && tile != kBedPillowTile && tile != blanket) continue;
    lo = glm::min(lo, p);
    hi = glm::max(hi, p);
    blanket_corners += tile == blanket;
    if (tile == kBedPillowTile) {
      pillow_lo = glm::min(pillow_lo, p);
      pillow_hi = glm::max(pillow_hi, p);
    }
  }
  CHECK(lo == glm::vec3(foot));
  CHECK(hi == glm::vec3(foot) + glm::vec3(2.0f, kBedHeight, 1.0f));
  CHECK(blanket_corners > 0);
  // The pillow sits on the head's far half.
  CHECK(pillow_lo.x >= head.x + 0.5f);
  CHECK(pillow_hi.x < head.x + 1.0f);
  CHECK(pillow_hi.y == doctest::Approx(head.y + kBedHeight));
  CHECK(stone_face_toward_bed);
}

namespace {

// A channel one block wide (z = 5, walled at z 4 and 6) on a stone floor:
// still water at x = 3, then flowing water a block further each, out to
// x = 7, then open floor.
void channel(World &world) {
  world.loadChunkSync(0, 0);
  fill(world, {0, kBase - 2, 0}, {15, kBase + 4, 15}, BlockType::AIR);
  fill(world, {0, kBase - 1, 0}, {15, kBase - 1, 15}, BlockType::STONE);
  fill(world, {2, kBase, 4}, {9, kBase, 4}, BlockType::STONE);
  fill(world, {2, kBase, 6}, {9, kBase, 6}, BlockType::STONE);
  fill(world, {2, kBase, 5}, {2, kBase, 5}, BlockType::STONE);
  fill(world, {3, kBase, 5}, {3, kBase, 5}, BlockType::WATER);
  for (int d = 1; d <= kWaterFlowReach; ++d)
    fill(world, {3 + d, kBase, 5}, {3 + d, kBase, 5}, waterFlow(d));
}

struct Meshed {
  ChunkMesh mesh;
  explicit Meshed(World &world) {
    TextureManager unused;
    mesh.generateCPU(&world, *world.getChunk(0, 0), unused);
  }
  // The surface's height (in 1/kPosScale) at world corner (x, z), from the
  // blended Top faces that meet there; -1 if none does.
  int topAt(int x, int z) const {
    const auto &v = mesh.transparentVertexData();
    int best = -1;
    for (const BlockVertex &p : v)
      if ((p.faceId & 7) == Face::Top && p.posX == x * int(kPosScale) && p.posZ == z * int(kPosScale))
        best = std::max(best, int(p.posY));
    return best;
  }
};

} // namespace

TEST_CASE("flowing water is drawn in the blended pass, sloping down from still water") {
  World world;
  channel(world);
  Meshed m(world);
  // None of it in the opaque pass.
  for (const BlockVertex &p : m.mesh.vertexData())
    CHECK_FALSE((p.posX >= 4 * int(kPosScale) && p.posX <= 8 * int(kPosScale) &&
                 p.posZ == 5 * int(kPosScale) && p.posY >= kBase * int(kPosScale) &&
                 (p.faceId & 7) == Face::Top && p.posY > kBase * int(kPosScale)));
  // Level with the still water where it leaves it, then down a block at a time.
  const int full = (kBase + 1) * int(kPosScale);
  CHECK(m.topAt(4, 5) == full);
  CHECK(m.topAt(4, 6) == full);
  int last = full;
  for (int x = 5; x <= 8; ++x) {
    CHECK(m.topAt(x, 5) < last);
    CHECK(m.topAt(x, 5) == m.topAt(x, 6)); // level across the channel
    last = m.topAt(x, 5);
  }
  CHECK(last > kBase * int(kPosScale)); // never flat on the floor
}

TEST_CASE("flowing water shows no face toward still water or more of it") {
  World world;
  channel(world);
  // Between the still water and the first flow, and between flows: none.
  CHECK(waterFacesAt(world, {3, kBase, 5}).count(Face::Right) == 0);
  CHECK(waterFacesAt(world, {4, kBase, 5}).count(Face::Left) == 0);
  CHECK(waterFacesAt(world, {5, kBase, 5}).count(Face::Right) == 0);
  // Toward the open floor at its end, its rim.
  CHECK(waterFacesAt(world, {7, kBase, 5}).count(Face::Right) == 1);
  // And still water under a flow shows no top.
  fill(world, {5, kBase - 1, 5}, {5, kBase - 1, 5}, BlockType::WATER);
  // (A flow's sloped top sits within its cell, not on the one below's top.)
  Meshed m(world);
  for (const BlockVertex &p : m.mesh.transparentVertexData())
    CHECK_FALSE((p.posY == kBase * int(kPosScale) && p.posX >= 5 * int(kPosScale) &&
                 p.posX <= 6 * int(kPosScale) && p.posZ >= 5 * int(kPosScale) &&
                 p.posZ <= 6 * int(kPosScale)));
}

TEST_CASE("the stone beside flowing water shows its face above the water") {
  World world;
  channel(world);
  // The wall at z = 4 beside the flow at x = 6: its +Z face is drawn (merged
  // along the wall, maybe, so any +Z face at z = 5 spanning x = 6).
  Meshed m(world);
  const auto &v = m.mesh.vertexData();
  int walls = 0;
  for (size_t i = 0; i + 3 < v.size(); i += 4) {
    if ((v[i].faceId & 7) != Face::Front || v[i].posZ != 5 * int(kPosScale)) continue;
    int lo = 1 << 30, hi = -(1 << 30), top = -(1 << 30);
    for (size_t k = i; k < i + 4; ++k) {
      lo = std::min(lo, int(v[k].posX));
      hi = std::max(hi, int(v[k].posX));
      top = std::max(top, int(v[k].posY));
    }
    if (lo <= 6 * int(kPosScale) && hi >= 7 * int(kPosScale) && top == (kBase + 1) * int(kPosScale))
      ++walls;
  }
  CHECK(walls == 1);
}

TEST_CASE("falling water wears the fall tile on its sides, for block.frag to run down") {
  World world;
  world.loadChunkSync(0, 0);
  fill(world, {0, kBase - 2, 0}, {15, kBase + 4, 15}, BlockType::AIR);
  fill(world, {5, kBase + 1, 5}, {5, kBase + 1, 5}, BlockType::WATER);
  fill(world, {5, kBase, 5}, {5, kBase, 5}, BlockType::WATER_FALL);
  ChunkMesh mesh;
  TextureManager unused;
  mesh.generateCPU(&world, *world.getChunk(0, 0), unused);
  int falls = 0;
  for (const BlockVertex &v : mesh.transparentVertexData()) {
    const int f = v.faceId & 7;
    const glm::ivec2 tile(v.tileX, v.tileY);
    if (f == Face::Top || f == Face::Bottom) CHECK(tile != kWaterFallTile);
    else falls += tile == kWaterFallTile;
  }
  CHECK(falls == 4 * 4); // four sides, four corners each
}
