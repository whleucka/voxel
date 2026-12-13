#include "biome/acacia_tree_generator.hpp"
#include "block/block_type.hpp"
#include "core/constants.hpp"
#include "util/worldgen_rng.hpp"

void AcaciaTreeGenerator::generate(Chunk &chunk, int x, int y, int z) {
  auto inside = [](int bx, int by, int bz) {
    return bx >= 0 && bx < kChunkWidth && by >= 0 && by < kChunkHeight && bz >= 0 &&
           bz < kChunkDepth;
  };
  auto log = [&](int bx, int by, int bz) {
    if (inside(bx, by, bz)) chunk.at(bx, by, bz) = BlockType::OAK_LOG;
  };
  auto leaf = [&](int bx, int by, int bz) {
    if (inside(bx, by, bz) && chunk.at(bx, by, bz) == BlockType::AIR)
      chunk.at(bx, by, bz) = BlockType::ACACIA_LEAF;
  };

  if (y <= 0 || y >= kChunkHeight - 12) return;

  // The trunk: straight for a few blocks, then a step aside, then up again.
  // TreeSpawner keeps kBiomeTreeBorder (4) clear of the chunk's edge, so a
  // lean of 1 and a crown of radius 3 stay inside it.
  static constexpr int kLeanX[4] = {1, -1, 0, 0}, kLeanZ[4] = {0, 0, 1, -1};
  const int dir = static_cast<int>(worldgen::rand() % 4);
  const int straight = 2 + static_cast<int>(worldgen::rand() % 2); // 2-3
  const int upper = 2 + static_cast<int>(worldgen::rand() % 2);    // 2-3
  int tx = x, tz = z, ty = y;
  for (int j = 0; j < straight; ++j) log(tx, ++ty, tz);
  tx += kLeanX[dir];
  tz += kLeanZ[dir];
  for (int j = 0; j < upper; ++j) log(tx, ++ty, tz);

  // The crown: a wide flat layer at the trunk's top, a smaller one above,
  // its corners left off so it reads as round.
  for (int dx = -3; dx <= 3; ++dx)
    for (int dz = -3; dz <= 3; ++dz)
      if (dx * dx + dz * dz <= 10) leaf(tx + dx, ty, tz + dz);
  for (int dx = -2; dx <= 2; ++dx)
    for (int dz = -2; dz <= 2; ++dz)
      if (dx * dx + dz * dz <= 5) leaf(tx + dx, ty + 1, tz + dz);
}
