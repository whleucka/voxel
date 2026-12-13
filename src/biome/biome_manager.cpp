#include "biome/biome_manager.hpp"
#include "biome/biome.hpp"
#include "biome/cherry_biome.hpp"
#include "biome/climate.hpp"
#include "biome/desert_biome.hpp"
#include "biome/mountain_biome.hpp"
#include "biome/ocean_biome.hpp"
#include "biome/plains_biome.hpp"
#include "biome/tropical_biome.hpp"
#include "core/constants.hpp"
#include "core/settings.hpp"
#include "world/worldgen_version.hpp"
#include <glm/gtc/noise.hpp>
#include <glm/vec3.hpp>
#include <memory>

namespace {
// From v11: a mountain is ground this high, or ground kMountainRise over the
// sea where the ranges rise (biome noise over kMountainNoise).
constexpr int kMountainHeight = 150;
constexpr float kMountainNoise = 0.62f;
constexpr int kMountainRise = 25;
} // namespace

std::unique_ptr<Biome> BiomeManager::createBiome(BiomeType type) {
  switch (type) {
  case BiomeType::MOUNTAIN:
    return std::make_unique<MountainBiome>();
  case BiomeType::DESERT:
    return std::make_unique<DesertBiome>();
  case BiomeType::OCEAN:
    return std::make_unique<OceanBiome>();
  case BiomeType::TROPICAL:
    return std::make_unique<TropicalBiome>();
  case BiomeType::CHERRY:
    return std::make_unique<CherryBiome>();
  default:
    return std::make_unique<PlainsBiome>();
  };
}

BiomeType BiomeManager::getBiomeForChunk(int cx, int cz) {
  float chunk_center_x = (cx + 0.5f) * kChunkWidth;
  float chunk_center_z = (cz + 0.5f) * kChunkDepth;

  float biome_noise;
  int center_height =
      Biome::getHeight({chunk_center_x, chunk_center_z}, &biome_noise);

  // --- Ocean: anything below sea level ---
  if (center_height < kSeaLevel) {
    return BiomeType::OCEAN;
  }

  // --- Temperature & moisture for biome variety (see biome/climate.hpp) ---
  const float temperature = climate::temperature(chunk_center_x, chunk_center_z);
  const float moisture = climate::moisture(chunk_center_x, chunk_center_z);
  const int snow_line = climate::snowLine(chunk_center_x, chunk_center_z);

  // From v11 mountains are the ranges getHeight() raises where biome_noise
  // is high, and the high ground anywhere.
  if (g_settings.worldgen >= worldgen::kClimate) {
    if (center_height >= kMountainHeight ||
        (biome_noise > kMountainNoise && center_height >= kSeaLevel + kMountainRise))
      return BiomeType::MOUNTAIN;
  } else {
    if (center_height >= 150) return BiomeType::MOUNTAIN;
    if (center_height >= 130 && biome_noise > 0.45f) return BiomeType::MOUNTAIN;
  }

  // --- Land biome selection based on temperature & moisture ---
  // Hot + dry  -> Desert
  // Hot + wet  -> Tropical
  // Mild + wet -> Cherry
  // Otherwise  -> Plains, with mountain at high biome_noise

  if (temperature > 0.6f && moisture < 0.35f) {
    return BiomeType::DESERT;
  }

  if (temperature > 0.55f && moisture > 0.5f) {
    return BiomeType::TROPICAL;
  }

  // Elevated terrain with high biome_noise -> mountain
  if (g_settings.worldgen < worldgen::kClimate && center_height >= 115 && biome_noise > 0.55f) {
    return BiomeType::MOUNTAIN;
  }

  // Mild + wet -> Cherry blossom grove.  This sits between the cold/dry plains
  // and the hot/wet tropics: a temperate band carved out of what was plains.
  // Kept below the snow line because generateTerrain() turns any surface at or
  // above it into SNOW_DIRT — cherries need grass to spawn on, so a
  // grove up there would generate as a bare snowfield.
  if (center_height < snow_line && temperature > 0.35f &&
      temperature < 0.55f && moisture > 0.55f) {
    return BiomeType::CHERRY;
  }

  return BiomeType::PLAINS;
}
