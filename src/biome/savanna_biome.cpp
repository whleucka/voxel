#include "biome/savanna_biome.hpp"
#include "biome/acacia_tree_generator.hpp"
#include "block/block_type.hpp"
#include "core/constants.hpp"
#include "util/worldgen_rng.hpp"
#include <memory>

// Warm grassland between the desert and the tropics (worldgen v11): grass
// dried yellow in the sun, a green patch here and there, and acacias
// standing well apart.
SavannaBiome::SavannaBiome()
    : acacia_tree_spawner(0.80, std::make_unique<AcaciaTreeGenerator>()) {}

BlockType SavannaBiome::generateTopBlock(int) {
  return worldgen::rand() % 8 == 0 ? BlockType::GRASS : BlockType::DRY_GRASS;
}

void SavannaBiome::spawnDecorations(Chunk &c) {
  acacia_tree_spawner.spawn(c, [](Chunk &chunk, int x, int y, int z) {
    const BlockType b = chunk.at(x, y, z);
    return (b == BlockType::DRY_GRASS || b == BlockType::GRASS) && y < kTreeLevel;
  });
}
