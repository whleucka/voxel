#include "biome/taiga_biome.hpp"
#include "biome/pine_tree_generator.hpp"
#include "block/block_type.hpp"
#include "core/constants.hpp"
#include "util/worldgen_rng.hpp"
#include <memory>

// Pine woods in the cold (worldgen v11), the floor grass and bare earth.
TaigaBiome::TaigaBiome()
    : pine_tree_spawner(0.64, std::make_unique<PineTreeGenerator>()) {}

BlockType TaigaBiome::generateTopBlock(int) {
  return worldgen::rand() % 5 == 0 ? BlockType::DIRT : BlockType::GRASS;
}

void TaigaBiome::spawnDecorations(Chunk &c) {
  pine_tree_spawner.spawn(c, [](Chunk &chunk, int x, int y, int z) {
    const BlockType b = chunk.at(x, y, z);
    return (b == BlockType::GRASS || b == BlockType::SNOW_DIRT) && y < kTreeLevel;
  });
}
