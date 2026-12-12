#include "render/lava_embers.hpp"
#include "block/block_data.hpp"
#include <algorithm>
#include <cmath>

void LavaEmbers::update(float dt, glm::vec3 camera, const BlockAt &block_at) {
  // Move the ones there are on: up, slowing, with a wander side to side.
  std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
  for (BlastEffects::Cube &e : embers_) {
    e.age += dt;
    e.velocity.x += unit(rng) * 1.5f * dt;
    e.velocity.z += unit(rng) * 1.5f * dt;
    e.velocity *= std::exp(-0.8f * dt);
    e.position += e.velocity * dt;
  }
  std::erase_if(embers_, [](const BlastEffects::Cube &e) { return e.age >= e.life; });

  // Look at a few cells for new ones.
  looks_owed += kLooksPerSecond * std::min(dt, 0.25f);
  const glm::ivec3 centre = glm::ivec3(glm::floor(camera));
  std::uniform_int_distribution<int> off(-kRange, kRange);
  std::uniform_real_distribution<float> chance(0.0f, 1.0f), across(0.1f, 0.9f);
  for (; looks_owed >= 1.0f; looks_owed -= 1.0f) {
    if (embers_.size() >= kMaxEmbers) {
      looks_owed = 0.0f;
      break;
    }
    const glm::ivec3 cell = centre + glm::ivec3(off(rng), off(rng), off(rng));
    const BlockType b = block_at(cell);
    if (!isLava(b) || chance(rng) >= kSparkOdds) continue;
    if (block_at(cell + glm::ivec3(0, 1, 0)) != BlockType::AIR) continue; // only open lava
    BlastEffects::Cube e;
    const float top = b == BlockType::LAVA ? 0.9f : 0.5f;
    e.position = glm::vec3(cell) + glm::vec3(across(rng), top, across(rng));
    e.velocity = {unit(rng) * 0.3f, 1.0f + 0.8f * chance(rng), unit(rng) * 0.3f};
    e.life = 1.2f + 1.4f * chance(rng);
    e.size = 0.05f + 0.06f * chance(rng);
    e.color = glm::mix(glm::vec3(1.0f, 0.42f, 0.08f), glm::vec3(1.0f, 0.82f, 0.32f), chance(rng));
    e.glow = true;
    embers_.push_back(e);
  }
}
