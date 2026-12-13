#include "biome/swamp_biome.hpp"
#include "biome/oak_tree_generator.hpp"
#include "block/block_type.hpp"
#include "core/constants.hpp"
#include "core/settings.hpp"
#include "util/worldgen_rng.hpp"
#include <glm/gtc/noise.hpp>
#include <memory>

namespace {
constexpr float kPadPatch = 0.1f; // lily pads where their patch noise is over this
constexpr unsigned kPadOdds = 3;  // and one in this many there
} // namespace

// Flat wet land at the water's edge (worldgen v11; getHeight() flattens it):
// grass, shallow pools with lily pads, oaks here and there.
SwampBiome::SwampBiome()
    : oak_tree_spawner(0.66, std::make_unique<OakTreeGenerator>()) {}

BlockType SwampBiome::generateTopBlock(int) { return BlockType::GRASS; }

void SwampBiome::spawnDecorations(Chunk &c) {
  oak_tree_spawner.spawn(c, [](Chunk &chunk, int x, int y, int z) {
    return chunk.at(x, y, z) == BlockType::GRASS && y < kTreeLevel;
  });
  // Lily pads in patches on the pools' still water.
  const glm::vec2 pos = c.getPos();
  for (int z = 0; z < kChunkDepth; ++z)
    for (int x = 0; x < kChunkWidth; ++x) {
      if (c.at(x, kSeaLevel, z) != BlockType::WATER || c.at(x, kSeaLevel + 1, z) != BlockType::AIR)
        continue;
      const glm::vec2 world(pos.x * kChunkWidth + x + g_settings.noise_offset.x,
                            pos.y * kChunkDepth + z + g_settings.noise_offset.y);
      const bool patch = glm::perlin(world * 0.09f + glm::vec2(31.0f)) > kPadPatch;
      if (patch && worldgen::rand() % kPadOdds == 0)
        c.at(x, kSeaLevel + 1, z) = BlockType::LILY_PAD;
    }
}
