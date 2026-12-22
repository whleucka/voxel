#include "npc/homestead.hpp"
#include "block/bed.hpp"
#include "block/block_data.hpp"
#include "block/crop.hpp"
#include "block/door.hpp"
#include "block/plant.hpp"
#include "core/constants.hpp"
#include <algorithm>
#include <cmath>
#include <map>

namespace homestead {
namespace {

constexpr int kMargin = 3;   // round the house and yard, cleared of trees
constexpr int kHeadroom = 9; // above the floor, cleared over the house and yard

constexpr uint32_t mix(uint32_t h) {
  h ^= h >> 16;
  h *= 0x7feb352du;
  h ^= h >> 15;
  h *= 0x846ca68bu;
  return h ^ (h >> 16);
}

int chunkOf(int v, int size) { return static_cast<int>(std::floor(static_cast<float>(v) / size)); }

BlockType at(const World &w, int x, int y, int z) {
  return w.getBlockAt(glm::vec3(x + 0.5f, y + 0.5f, z + 0.5f));
}

bool isTree(BlockType b) {
  switch (b) {
  case BlockType::OAK_LOG: case BlockType::OAK_LEAF: case BlockType::PINE_LOG:
  case BlockType::PINE_LEAF: case BlockType::PALM_LOG: case BlockType::PALM_LEAF:
  case BlockType::CHERRY_LOG: case BlockType::CHERRY_LEAF: case BlockType::ACACIA_LEAF:
    return true;
  default:
    return false;
  }
}

// The top of the ground in a column: trees, plants and air don't count.
// Nothing where water or lava lies on top.
std::optional<int> groundTop(const World &w, int x, int z) {
  for (int y = kChunkHeight - 1; y > 0; --y) {
    const BlockType b = at(w, x, y, z);
    if (b == BlockType::AIR || isTree(b) || isPlant(b) || b == BlockType::CACTUS) continue;
    if (isLiquid(b) || !w.isSolidBlock(x, y, z)) return std::nullopt;
    return y;
  }
  return std::nullopt;
}

struct Style {
  BlockType floor, wall, corner, roof_south, roof_north, ridge;
  BedColour bed;
};

Style styleFor(BiomeType biome) {
  using B = BlockType;
  const Style oak{B::OAK_PLANKS, B::OAK_PLANKS, B::OAK_LOG, B::OAK_STAIRS_S,
                  B::OAK_STAIRS_N, B::OAK_SLAB, BedColour::Red};
  switch (biome) {
  case BiomeType::MOUNTAIN:
    return {B::OAK_PLANKS, B::STONE_BRICKS, B::COBBLESTONE, B::COBBLESTONE_STAIRS_S,
            B::COBBLESTONE_STAIRS_N, B::COBBLESTONE_SLAB, BedColour::Blue};
  case BiomeType::DESERT:
    return {B::SANDSTONE, B::SANDSTONE, B::SANDSTONE, B::SANDSTONE_BRICK_STAIRS_S,
            B::SANDSTONE_BRICK_STAIRS_N, B::SANDSTONE_BRICK_SLAB, BedColour::Orange};
  case BiomeType::TROPICAL:
    return {B::PALM_PLANKS, B::PALM_PLANKS, B::PALM_LOG, B::PALM_STAIRS_S,
            B::PALM_STAIRS_N, B::PALM_SLAB, BedColour::Yellow};
  case BiomeType::CHERRY:
    return {B::CHERRY_PLANKS, B::CHERRY_PLANKS, B::CHERRY_LOG, B::CHERRY_STAIRS_S,
            B::CHERRY_STAIRS_N, B::CHERRY_SLAB, BedColour::Pink};
  case BiomeType::TAIGA:
    return {B::PINE_PLANKS, B::PINE_PLANKS, B::PINE_LOG, B::PINE_STAIRS_S,
            B::PINE_STAIRS_N, B::PINE_SLAB, BedColour::Red};
  case BiomeType::TUNDRA:
    return {B::PINE_PLANKS, B::SNOW_BRICKS, B::SNOW_BRICKS, B::SNOW_BRICK_STAIRS_S,
            B::SNOW_BRICK_STAIRS_N, B::SNOW_BRICK_SLAB, BedColour::White};
  case BiomeType::SWAMP:
    return {B::OAK_PLANKS, B::OAK_PLANKS, B::OAK_LOG, B::PINE_STAIRS_S,
            B::PINE_STAIRS_N, B::PINE_SLAB, BedColour::Green};
  case BiomeType::SAVANNA:
  case BiomeType::BAMBOO_FOREST:
    return {B::OAK_PLANKS, B::OAK_PLANKS, B::OAK_LOG, B::PALM_STAIRS_S,
            B::PALM_STAIRS_N, B::PALM_SLAB, BedColour::Green};
  default:
    return {B::OAK_PLANKS, B::OAK_PLANKS, B::OAK_LOG, B::BRICK_STAIRS_S,
            B::BRICK_STAIRS_N, B::BRICK_SLAB, oak.bed};
  }
}

} // namespace

glm::ivec2 candidate(uint32_t seed, glm::ivec2 cell, int n) {
  uint32_t h = mix(seed ^ mix(static_cast<uint32_t>(cell.x) * 0x9e3779b9u));
  h = mix(h ^ static_cast<uint32_t>(cell.y) * 0x85ebca6bu);
  h = mix(h + static_cast<uint32_t>(n));
  constexpr int kInset = 16; // houses in neighbouring cells stay apart
  constexpr uint32_t kSpan = kCell - 2 * kInset;
  return {cell.x * kCell + kInset + static_cast<int>(h % kSpan),
          cell.y * kCell + kInset + static_cast<int>((h >> 12) % kSpan)};
}

bool loaded(const World &world, glm::ivec2 corner) {
  for (int cx = chunkOf(corner.x - kMargin, kChunkWidth);
       cx <= chunkOf(corner.x + kSize - 1 + kMargin, kChunkWidth); ++cx)
    for (int cz = chunkOf(corner.y - kMargin, kChunkDepth);
         cz <= chunkOf(corner.y + kYard - 1 + kMargin, kChunkDepth); ++cz)
      if (!world.hasChunk(cx, cz)) return false;
  return true;
}

std::optional<int> floorAt(const World &world, glm::ivec2 corner) {
  std::map<int, int> heights; // how many columns top out at each
  int lowest = kChunkHeight, highest = 0;
  for (int x = corner.x; x < corner.x + kSize; ++x)
    for (int z = corner.y; z < corner.y + kYard; ++z) {
      const std::optional<int> top = groundTop(world, x, z);
      if (!top) return std::nullopt;
      ++heights[*top];
      lowest = std::min(lowest, *top);
      highest = std::max(highest, *top);
      if (highest - lowest > 2) return std::nullopt;
    }
  const int floor = std::max_element(heights.begin(), heights.end(), [](auto &a, auto &b) {
                      return a.second < b.second;
                    })->first;
  if (floor + kHeadroom >= kChunkHeight) return std::nullopt;
  for (int x = corner.x - kMargin; x < corner.x + kSize + kMargin; ++x)
    for (int z = corner.y - kMargin; z < corner.y + kYard + kMargin; ++z)
      for (int y = floor - 3; y <= floor + kHeadroom; ++y)
        if (world.edited({x, y, z})) return std::nullopt;
  return floor;
}

bool farmFits(const World &world, glm::ivec3 origin) {
  for (int x = kFarmAt - 1; x <= kFarmAt + kFarmSize; ++x)
    for (int z = -1; z <= kFarmSize; ++z) {
      const std::optional<int> top = groundTop(world, origin.x + x, origin.z + z);
      if (!top || std::abs(*top - origin.y) > 1) return false;
      for (int y = -3; y <= kHeadroom; ++y)
        if (world.edited({origin.x + x, origin.y + y, origin.z + z})) return false;
    }
  return true;
}

std::vector<BlockEdit> build(const World &world, BiomeType biome, glm::ivec3 origin, bool farm) {
  // Later writes to a cell replace earlier ones.
  std::map<std::tuple<int, int, int>, BlockType> cells;
  auto put = [&](int x, int y, int z, BlockType b) {
    cells[{origin.x + x, origin.y + y, origin.z + z}] = b;
  };

  const BlockType ground =
      at(world, origin.x + 2, groundTop(world, origin.x + 2, origin.z + 6).value_or(origin.y),
         origin.z + 6);

  // A clearing: no trees on or right beside the house.
  const int east = farm ? kFarmAt + kFarmSize : kSize;
  for (int x = -kMargin; x < east + kMargin; ++x)
    for (int z = -kMargin; z < kYard + kMargin; ++z)
      for (int y = -1; y <= kHeadroom + 4; ++y)
        // Wild trees only: what someone placed stays.
        if (isTree(at(world, origin.x + x, origin.y + y, origin.z + z)) &&
            !world.edited({origin.x + x, origin.y + y, origin.z + z}))
          put(x, y, z, BlockType::AIR);

  // Level ground.
  for (int x = 0; x < kSize; ++x)
    for (int z = 0; z < kYard; ++z) {
      for (int y = -2; y <= 0; ++y)
        if (!world.isSolidBlock(origin.x + x, origin.y + y, origin.z + z) ||
            isTree(at(world, origin.x + x, origin.y + y, origin.z + z)))
          put(x, y, z, ground);
      for (int y = 1; y <= kHeadroom; ++y)
        if (at(world, origin.x + x, origin.y + y, origin.z + z) != BlockType::AIR)
          put(x, y, z, BlockType::AIR);
    }

  const Style s = styleFor(biome);
  constexpr int kLast = kSize - 1;
  for (int x = 0; x < kSize; ++x)
    for (int z = 0; z < kSize; ++z) {
      put(x, 0, z, s.floor);
      const bool side = x == 0 || x == kLast, end = z == 0 || z == kLast;
      if (side || end)
        for (int y = 1; y <= 3; ++y) put(x, y, z, side && end ? s.corner : s.wall);
    }
  // A pitched roof, ridge running east to west, and the gables under it.
  for (int x = 0; x < kSize; ++x) {
    put(x, 4, 0, s.roof_south);
    put(x, 5, 1, s.roof_south);
    put(x, 6, 2, s.ridge);
    put(x, 5, 3, s.roof_north);
    put(x, 4, 4, s.roof_north);
  }
  for (int x : {0, kLast}) {
    for (int z = 1; z <= 3; ++z) put(x, 4, z, s.wall);
    put(x, 5, 2, s.wall);
  }
  put(0, 2, 2, BlockType::GLASS);
  put(kLast, 2, 2, BlockType::GLASS);
  put(2, 2, 0, BlockType::GLASS);
  put(2, 1, kLast, doorBlock(false, DoorFacing::North, false));
  put(2, 2, kLast, doorBlock(true, DoorFacing::North, false));
  put(1, 1, 2, bedBlock(s.bed, false, DoorFacing::North));
  put(1, 1, 1, bedBlock(s.bed, true, DoorFacing::North));
  put(3, 1, 1, BlockType::CRAFTING_TABLE);
  put(3, 1, 3, BlockType::TORCH);

  if (farm) {
    // Three rows of one crop and two of another, part grown.
    const uint32_t h = mix(static_cast<uint32_t>(origin.x) * 0x9e3779b9u ^
                           static_cast<uint32_t>(origin.z));
    constexpr CropKind kKinds[] = {CropKind::Wheat, CropKind::Carrot, CropKind::Strawberry};
    for (int x = 0; x < kFarmSize; ++x)
      for (int z = 0; z < kFarmSize; ++z) {
        const int fx = kFarmAt + x;
        for (int y = -2; y < 0; ++y)
          if (!world.isSolidBlock(origin.x + fx, origin.y + y, origin.z + z))
            put(fx, y, z, ground);
        for (int y = 1; y <= kHeadroom; ++y)
          if (at(world, origin.x + fx, origin.y + y, origin.z + z) != BlockType::AIR)
            put(fx, y, z, BlockType::AIR);
        if (x == kFarmSize / 2 && z == kFarmSize / 2) {
          put(fx, 0, z, BlockType::WATER);
          continue;
        }
        put(fx, 0, z, BlockType::FARMLAND_WET);
        const CropKind kind = kKinds[((h >> 4) + (x < 3 ? 0 : 1)) % 3];
        put(fx, 1, z, cropBlock(kind, static_cast<int>(mix(h + x * 31 + z) % 4)));
      }
  }

  std::vector<BlockEdit> out;
  out.reserve(cells.size());
  for (const auto &[p, b] : cells)
    out.push_back({{std::get<0>(p), std::get<1>(p), std::get<2>(p)}, b});
  return out;
}

} // namespace homestead
