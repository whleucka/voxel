#pragma once

#include <cstdint>

enum class BiomeType: uint8_t {
  PLAINS = 0,
  MOUNTAIN,
  DESERT,
  OCEAN,
  TROPICAL,
  CHERRY,
  // From worldgen v11 (kClimate):
  FOREST,  // thick oak woods in the temperate wet
  TAIGA,   // pine woods in the cold
  TUNDRA,  // the coldest land, snow down to the shore, a pine here and there
  SAVANNA  // warm dry grassland and acacias, between the desert and the tropics
};
