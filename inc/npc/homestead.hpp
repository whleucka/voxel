#pragma once

#include "biome/biome_type.hpp"
#include "world/block_edit.hpp"
#include "world/world.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <vector>

// Villagers' houses. The country is cut into cells, each with room for one.
// The host builds it, out of ordinary blocks, on flat dry ground nobody has
// changed, so it works in old worlds too and can be altered like any build.

namespace homestead {

constexpr int kCell = 160;     // blocks across
constexpr int kCandidates = 24; // places tried in a cell
constexpr int kSize = 5;       // the house, square
constexpr int kYard = 7;       // blocks of level ground front to back
constexpr int kFarmAt = 6;     // a farm's west edge, from the house's
constexpr int kFarmSize = 5;   // square, with water in the middle

// The `n`th place to try in a cell: the house's north-west corner.
glm::ivec2 candidate(uint32_t seed, glm::ivec2 cell, int n);

// Whether every chunk the site and its surroundings touch is loaded.
bool loaded(const World &world, glm::ivec2 corner);

// The floor height a house would have there, or nothing if the ground is
// uneven, wet, or has been changed by anyone.
std::optional<int> floorAt(const World &world, glm::ivec2 corner);

// Whether the ground east of a house will take a farm too.
bool farmFits(const World &world, glm::ivec3 origin);

// Everything to change to clear the yard and raise the house, door to the
// south (+Z), with a sown farm beside it if asked. `origin` is the floor's
// north-west corner.
std::vector<BlockEdit> build(const World &world, BiomeType biome, glm::ivec3 origin,
                             bool farm = false);

// Where its villager stands, outside the door (feet).
constexpr glm::vec3 doorstep(glm::ivec3 origin) {
  return {origin.x + 2.5f, origin.y + 1.0f, origin.z + 6.5f};
}

} // namespace homestead
