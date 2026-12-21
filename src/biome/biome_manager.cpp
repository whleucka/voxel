#include "biome/biome_manager.hpp"
#include "biome/biome.hpp"
#include "biome/cherry_biome.hpp"
#include "biome/climate.hpp"
#include "biome/desert_biome.hpp"
#include "biome/forest_biome.hpp"
#include "biome/mountain_biome.hpp"
#include "biome/ocean_biome.hpp"
#include "biome/plains_biome.hpp"
#include "biome/bamboo_biome.hpp"
#include "biome/swamp_biome.hpp"
#include "biome/savanna_biome.hpp"
#include "biome/taiga_biome.hpp"
#include "biome/tropical_biome.hpp"
#include "biome/tundra_biome.hpp"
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
// The climate's bands below the mountains, from v11 (see landBiomeV11).
constexpr float kDesertWetness = 0.35f;
constexpr float kTropicalWetness = 0.6f;
constexpr float kForestWetness = 0.55f;
constexpr float kGroveNoise = 0.25f;
constexpr float kGroveWetness = 0.35f;
constexpr float kBambooWarmth = 0.5f;
constexpr float kBambooWetness = 0.5f;
constexpr float kBambooNoise = 0.15f;
constexpr float kSwampBiome = 0.5f; // swampness at a chunk's middle for a swamp

// The land below the mountains from v11, by climate:
//
//   cold ............................................. hot
//   tundra | taiga | plains / forest (wet) / cherry   | desert (dry)
//          |       |   groves dotted about            | savanna
//          |       |   swamp (wettest, see climate)   | tropical (wet)
//          |       |               bamboo groves (warm, wet)
//
// Cherry groves are blobs of their own noise in the temperate land, so they
// come as groves rather than a band round the tropics.
BiomeType landBiomeV11(float wx, float wz, bool below_snow) {
  const float warmth = climate::warmth(wx, wz);
  const float wetness = climate::wetness(wx, wz);
  if (warmth < climate::kTundraWarmth) return BiomeType::TUNDRA;
  if (warmth < climate::kTaigaWarmth) return BiomeType::TAIGA;
  // Bamboo forests: groves of their own noise in the warm, wet land.
  const float bamboo = glm::perlin(glm::vec2((wx + g_settings.noise_offset.x - 4000.0f) * climate::groveFreq(),
                                             (wz + g_settings.noise_offset.y - 4000.0f) * climate::groveFreq()));
  if (warmth > kBambooWarmth && warmth < climate::hotWarmth() + 0.06f &&
      wetness > kBambooWetness && bamboo > kBambooNoise)
    return BiomeType::BAMBOO_FOREST;
  if (warmth > climate::hotWarmth()) {
    if (wetness < kDesertWetness) return BiomeType::DESERT;
    if (wetness > kTropicalWetness) return BiomeType::TROPICAL;
    return BiomeType::SAVANNA;
  }
  const float grove = glm::perlin(glm::vec2((wx + g_settings.noise_offset.x + 3000.0f) * climate::groveFreq(),
                                            (wz + g_settings.noise_offset.y + 3000.0f) * climate::groveFreq()));
  // Cherries need grass to spawn on, so none above the snow line.
  if (below_snow && grove > kGroveNoise && wetness > kGroveWetness) return BiomeType::CHERRY;
  if (wetness > kForestWetness) return BiomeType::FOREST;
  return BiomeType::PLAINS;
}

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
  case BiomeType::FOREST:
    return std::make_unique<ForestBiome>();
  case BiomeType::TAIGA:
    return std::make_unique<TaigaBiome>();
  case BiomeType::TUNDRA:
    return std::make_unique<TundraBiome>();
  case BiomeType::SAVANNA:
    return std::make_unique<SavannaBiome>();
  case BiomeType::SWAMP:
    return std::make_unique<SwampBiome>();
  case BiomeType::BAMBOO_FOREST:
    return std::make_unique<BambooBiome>();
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

  // A swamp's middle may sit in its own shallow water: still a swamp (v11).
  if (climate::swampness(chunk_center_x, chunk_center_z) > kSwampBiome &&
      center_height >= kSeaLevel - 4 && biome_noise <= kMountainNoise)
    return BiomeType::SWAMP;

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
    return landBiomeV11(chunk_center_x, chunk_center_z, center_height < snow_line);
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
