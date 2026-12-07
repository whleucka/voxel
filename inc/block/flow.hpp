#pragma once

#include "block/block_data.hpp"
#include "block/water_fill.hpp"
#include <glm/glm.hpp>
#include <optional>

// How water and lava flow: what a cell becomes next, judged from the cells
// round it. The Game steps the world with these as things change in play
// (Game::tickWater, Game::tickLava); worldgen pours its cave falls with the
// same rules until they settle (caves::placeFalls), so a fall a player
// disturbs carries on as it was made.
//
// `at(glm::ivec3)` gives the block in a cell: air above and below the world.

inline constexpr glm::ivec3 kFlowSides[] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
inline constexpr glm::ivec3 kFlowUp{0, 1, 0};

// Water. Still water (WATER) stays put. Into air, or a flow already there:
// still water itself between still water on two sides with something under
// it (a hole dug in the sea's top fills level); else falling, under more
// water; else flowing, a block further than the nearest water beside it that
// sits on something (ground or still water; not air, a plant or a flow), at
// most kWaterFlowReach. So water at the edge of a drop falls, over air or over
// the water already falling from it. A flow nothing feeds dries up to air.
template <class At> std::optional<BlockType> waterChangeAt(const At &at, glm::ivec3 pos) {
  const BlockType here = at(pos);
  if (here != BlockType::AIR && !isFlowingWater(here)) return std::nullopt;
  auto blockAt = [&](int x, int y, int z) { return at(glm::ivec3(x, y, z)); };
  auto sitsOn = [&](glm::ivec3 p) {
    const BlockType under = at(p - kFlowUp);
    return under != BlockType::AIR && !isPlant(under) && !isFlowingWater(under);
  };
  // A slab or a stair in water holds still water in the half it leaves.
  int still = 0;
  int nearest = kWaterFlowReach + 1;
  for (glm::ivec3 side : kFlowSides) {
    const glm::ivec3 p = pos + side;
    const BlockType b = at(p);
    if (b == BlockType::WATER || halfShapeWet(blockAt, p.x, p.y, p.z)) {
      ++still;
      nearest = 1;
    } else if (isWater(b) && sitsOn(p)) {
      nearest = std::min(nearest, waterDistance(b) + 1);
    }
  }
  if (still >= 2 && sitsOn(pos)) return BlockType::WATER;

  std::optional<BlockType> fed;
  if (isWater(at(pos + kFlowUp)))
    fed = BlockType::WATER_FALL;
  else if (nearest <= kWaterFlowReach)
    fed = waterFlow(nearest);
  if (isFlowingWater(here)) {
    if (!fed) return BlockType::AIR;
    return *fed == here ? std::nullopt : fed;
  }
  return fed;
}

// Lava. Touching water it hardens: a source to obsidian, a flow to
// cobblestone. A source stays put otherwise. Into air (burning through
// plants on the ground, and nothing else), or a flow already there: falling
// under more lava, else flowing a block further than the nearest lava beside
// it that sits on something (ground, or a pool's still lava), at most
// kLavaReach. A flow nothing feeds dries up to air.
template <class At> std::optional<BlockType> lavaChangeAt(const At &at, glm::ivec3 pos) {
  const BlockType here = at(pos);
  if (isLava(here)) {
    bool wet = isWater(at(pos + kFlowUp)) || isWater(at(pos - kFlowUp));
    for (glm::ivec3 side : kFlowSides) wet = wet || isWater(at(pos + side));
    if (wet) return here == BlockType::LAVA ? BlockType::OBSIDIAN : BlockType::COBBLESTONE;
  }
  const bool open = here == BlockType::AIR || isPlant(here);
  if (here == BlockType::LAVA || !(open || isFlowingLava(here))) return std::nullopt;

  std::optional<BlockType> fed;
  if (isLava(at(pos + kFlowUp))) {
    fed = BlockType::LAVA_FALL;
  } else {
    int nearest = kLavaReach + 1;
    for (glm::ivec3 side : kFlowSides) {
      const BlockType b = at(pos + side);
      if (!isLava(b)) continue;
      const BlockType under = at(pos + side - kFlowUp);
      if (under == BlockType::AIR || isPlant(under) || isFlowingLava(under)) continue;
      nearest = std::min(nearest, lavaDistance(b) + 1);
    }
    if (nearest <= kLavaReach) fed = lavaFlow(nearest);
  }
  if (isFlowingLava(here)) {
    if (!fed) return BlockType::AIR;
    return *fed == here ? std::nullopt : fed;
  }
  return fed;
}
