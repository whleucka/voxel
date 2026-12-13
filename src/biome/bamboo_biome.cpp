#include "biome/bamboo_biome.hpp"
#include "block/block_type.hpp"
#include "core/constants.hpp"
#include "core/settings.hpp"
#include "util/worldgen_rng.hpp"
#include <glm/gtc/noise.hpp>

namespace {
constexpr float kClump = -0.1f;       // bamboo where its clump noise is over this
constexpr unsigned kStalkOdds = 3;    // and a stalk in one column in this many there
constexpr int kMinStalk = 4, kMaxStalk = 9;
} // namespace

// Groves of bamboo in the warm, wet land (worldgen v11), the pandas' home:
// clumps of tall stalks over grass.
BambooBiome::BambooBiome() = default;

BlockType BambooBiome::generateTopBlock(int) { return BlockType::GRASS; }

void BambooBiome::spawnDecorations(Chunk &c) {
  const glm::vec2 pos = c.getPos();
  for (int z = 0; z < kChunkDepth; ++z)
    for (int x = 0; x < kChunkWidth; ++x) {
      int y = kChunkHeight - kMaxStalk - 1;
      while (y > 0 && c.at(x, y, z) == BlockType::AIR) --y;
      if (y <= kSeaLevel || c.at(x, y, z) != BlockType::GRASS) continue;
      const glm::vec2 world(pos.x * kChunkWidth + x + g_settings.noise_offset.x,
                            pos.y * kChunkDepth + z + g_settings.noise_offset.y);
      if (glm::perlin(world * 0.11f + glm::vec2(-57.0f)) <= kClump) continue;
      if (worldgen::rand() % kStalkOdds != 0) continue;
      const int tall = kMinStalk + static_cast<int>(worldgen::rand() % (kMaxStalk - kMinStalk + 1));
      for (int j = 1; j <= tall; ++j) c.at(x, y + j, z) = BlockType::BAMBOO;
    }
}
