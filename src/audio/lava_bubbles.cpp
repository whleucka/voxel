#include "audio/lava_bubbles.hpp"
#include "block/block_data.hpp"
#include <algorithm>

std::optional<SoundEvent> LavaBubbles::update(float dt, glm::vec3 listener,
                                              const BlockAt &block_at) {
  const glm::ivec3 centre = glm::ivec3(glm::floor(listener));
  for (Spot &s : spots) s.age += dt;
  std::erase_if(spots, [&](const Spot &s) {
    const glm::ivec3 d = glm::abs(s.cell - centre);
    return s.age >= kSpotSeconds || std::max({d.x, d.y, d.z}) > kRange;
  });

  looks_owed += kLooksPerSecond * std::min(dt, 0.25f);
  std::uniform_int_distribution<int> off(-kRange, kRange);
  for (; looks_owed >= 1.0f; looks_owed -= 1.0f) {
    const glm::ivec3 cell = centre + glm::ivec3(off(rng), off(rng), off(rng));
    if (!isLava(block_at(cell)) || block_at(cell + glm::ivec3(0, 1, 0)) != BlockType::AIR)
      continue;
    auto known = std::find_if(spots.begin(), spots.end(),
                              [&](const Spot &s) { return s.cell == cell; });
    if (known != spots.end()) {
      known->age = 0.0f;
    } else if (spots.size() < kMaxSpots) {
      spots.push_back({cell});
    } else { // in place of the stalest
      *std::max_element(spots.begin(), spots.end(), [](const Spot &a, const Spot &b) {
        return a.age < b.age;
      }) = {cell};
    }
  }

  wait -= dt;
  if (spots.empty()) {
    wait = std::max(wait, 0.0f); // the first pop comes soon after finding lava
    return std::nullopt;
  }
  if (wait > 0.0f) return std::nullopt;
  std::uniform_real_distribution<float> gap(kMinGap, kMaxGap), wobble(0.85f, 1.15f);
  wait = gap(rng);
  const Spot &s = spots[std::uniform_int_distribution<std::size_t>(0, spots.size() - 1)(rng)];
  SoundEvent e;
  e.effect = Effect::LavaPop;
  e.variant = last = pickVariant(Effect::LavaPop, last, rng);
  e.position = glm::vec3(s.cell) + glm::vec3(0.5f, 0.9f, 0.5f);
  e.positional = true;
  e.volume = kVolume;
  e.pitch = wobble(rng);
  e.hearing = kHearing;
  return e;
}
