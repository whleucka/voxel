#pragma once

#include "audio/effects.hpp"
#include "block/block_type.hpp"
#include <functional>
#include <glm/glm.hpp>
#include <optional>
#include <random>
#include <vector>

// The bubbling of lava near you: now and then a thick pop from a spot of open
// lava close by. Client-only. Like the embers, it looks at a few random
// cells round the listener each frame, remembers the open lava it finds for
// a while, and pops from one of those spots; so a lava sea bubbles away,
// a small pool now and then, and it goes quiet once you walk off.
class LavaBubbles {
public:
  static constexpr int kRange = 10;              // blocks round the listener, each way
  static constexpr float kLooksPerSecond = 2000; // cells looked at
  static constexpr float kSpotSeconds = 3.0f;    // a spot not seen again is forgotten
  static constexpr std::size_t kMaxSpots = 12;
  static constexpr float kMinGap = 0.35f, kMaxGap = 1.1f; // seconds between pops
  static constexpr float kVolume = 0.45f;
  static constexpr float kHearing = 14.0f;

  using BlockAt = std::function<BlockType(glm::ivec3)>;

  explicit LavaBubbles(uint32_t seed = std::random_device{}()) : rng(seed) {}

  std::optional<SoundEvent> update(float dt, glm::vec3 listener, const BlockAt &block_at);
  std::size_t spotsKnown() const { return spots.size(); }

private:
  struct Spot {
    glm::ivec3 cell;
    float age = 0.0f;
  };
  std::mt19937 rng;
  std::vector<Spot> spots;
  float looks_owed = 0.0f;
  float wait = 0.0f; // till the next pop
  int last = -1;
};
