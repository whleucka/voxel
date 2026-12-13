#include "biome/forest_biome.hpp"
#include "biome/oak_tree_generator.hpp"
#include "biome/pine_tree_generator.hpp"
#include "block/block_type.hpp"
#include "core/constants.hpp"
#include <memory>

// Thick oak woods (worldgen v11), a pine standing among them now and then.
ForestBiome::ForestBiome()
    : oak_tree_spawner(0.66, std::make_unique<OakTreeGenerator>()),
      pine_tree_spawner(0.9, std::make_unique<PineTreeGenerator>()) {}

BlockType ForestBiome::generateTopBlock(int) { return BlockType::GRASS; }

void ForestBiome::spawnDecorations(Chunk &c) {
  auto grass = [](Chunk &chunk, int x, int y, int z) {
    return chunk.at(x, y, z) == BlockType::GRASS && y < kTreeLevel;
  };
  pine_tree_spawner.spawn(c, grass);
  oak_tree_spawner.spawn(c, grass);
}
