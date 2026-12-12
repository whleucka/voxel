#pragma once

#include "block/block_type.hpp"
#include "render/blast_effects.hpp"
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <random>
#include <vector>

// Embers: little glowing sparks that rise off open lava near the camera,
// drift, flicker and wink out. Client-only, like a blast's puff, and drawn
// the same way (EntityRenderer::drawPuff). Pure logic: the world comes in as
// a block lookup, so it's tested without one.
//
// Each frame it looks at a few random cells round the camera, and a lava
// cell with open air above it may give off an ember: so a lava sea sparks
// often, and a lone pool now and then.
class LavaEmbers {
public:
  static constexpr int kRange = 16;              // blocks round the camera, each way
  static constexpr float kLooksPerSecond = 3000; // cells looked at
  static constexpr float kSparkOdds = 0.15f;     // that a lava surface looked at sparks
  static constexpr size_t kMaxEmbers = 80;

  using BlockAt = std::function<BlockType(glm::ivec3)>;

  explicit LavaEmbers(uint32_t seed = std::random_device{}()) : rng(seed) {}

  void update(float dt, glm::vec3 camera, const BlockAt &block_at);
  const std::vector<BlastEffects::Cube> &cubes() const { return embers_; }

private:
  std::mt19937 rng;
  std::vector<BlastEffects::Cube> embers_;
  float looks_owed = 0.0f;
};
