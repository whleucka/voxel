#include "biome/tundra_biome.hpp"
#include "biome/pine_tree_generator.hpp"
#include "block/block_type.hpp"
#include "core/constants.hpp"
#include <memory>

// The coldest land (worldgen v11). Its grass is snowed over wherever the
// climate's snow line comes down to the shore (see climate::snowLine), so
// the edge of the snow follows the cold, not the chunks. A lone pine here
// and there.
TundraBiome::TundraBiome()
    : pine_tree_spawner(0.88, std::make_unique<PineTreeGenerator>()) {}

BlockType TundraBiome::generateTopBlock(int) { return BlockType::GRASS; }

void TundraBiome::spawnDecorations(Chunk &c) {
  pine_tree_spawner.spawn(c, [](Chunk &chunk, int x, int y, int z) {
    const BlockType b = chunk.at(x, y, z);
    return (b == BlockType::GRASS || b == BlockType::SNOW_DIRT) && y < kTreeLevel;
  });
}
