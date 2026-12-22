#pragma once

#include "biome/biome_type.hpp"
#include "entity/entity_type.hpp"
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Villagers. Who one is (their land, job, name, looks and nature) all comes
// from one number, their variant, so it needs sending and saving only once.
// Bits 0-4: biome. Bits 5-7: role. The rest: a seed.

enum class VillagerRole : uint8_t { Farmer, Woodcutter, Fisher, Herbalist, Tinker };
constexpr int kVillagerRoles = 5;

enum class Nature : uint8_t { Cheery, Grumpy, Shy, Dreamy, Boastful };
constexpr int kNatures = 5;

constexpr uint32_t villagerVariant(BiomeType biome, VillagerRole role, uint32_t seed) {
  return static_cast<uint32_t>(biome) | static_cast<uint32_t>(role) << 5 | seed << 8;
}
// Anything out of range (a bad save or a bad peer) reads as the first.
constexpr BiomeType villagerBiome(uint32_t variant) {
  const uint32_t b = variant & 31u;
  return b <= static_cast<uint32_t>(BiomeType::BAMBOO_FOREST) ? static_cast<BiomeType>(b)
                                                              : BiomeType::PLAINS;
}
constexpr VillagerRole villagerRole(uint32_t variant) {
  return static_cast<VillagerRole>(((variant >> 5) & 7u) % kVillagerRoles);
}
constexpr uint32_t villagerSeed(uint32_t variant) { return variant >> 8; }
constexpr bool villagerGirl(uint32_t variant) { return (villagerSeed(variant) >> 4) & 1; }
constexpr Nature villagerNature(uint32_t variant) {
  return static_cast<Nature>((villagerSeed(variant) >> 16) % kNatures);
}

std::string_view villagerName(uint32_t variant);
std::string_view villagerJob(VillagerRole role);
// "Bramble the Farmer"
std::string villagerTitle(uint32_t variant);
// Their figure, dressed for their land and job (as EntityTypeDef::model).
std::vector<ModelBox> villagerModel(uint32_t variant);
