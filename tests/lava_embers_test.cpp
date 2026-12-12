// Embers rising off open lava.
#include "doctest/doctest.h"
#include "render/lava_embers.hpp"
#include <algorithm>

namespace {
// A lava sea at y <= 0 under open air.
BlockType sea(glm::ivec3 p) { return p.y <= 0 ? BlockType::LAVA : BlockType::AIR; }
// The same, but under a stone lid.
BlockType capped(glm::ivec3 p) {
  return p.y <= 0 ? BlockType::LAVA : p.y == 1 ? BlockType::STONE : BlockType::AIR;
}
BlockType stone(glm::ivec3 p) { return p.y <= 0 ? BlockType::STONE : BlockType::AIR; }
} // namespace

TEST_CASE("open lava near the camera gives off embers that rise and go out") {
  LavaEmbers embers(7);
  const glm::vec3 camera{0.0f, 3.0f, 0.0f};
  for (int i = 0; i < 30; ++i) embers.update(1.0f / 60.0f, camera, sea);
  REQUIRE_FALSE(embers.cubes().empty());
  CHECK(embers.cubes().size() <= LavaEmbers::kMaxEmbers);
  for (const auto &e : embers.cubes()) {
    CHECK(e.glow);
    CHECK(e.position.y > 0.5f); // off the top of the lava
    CHECK(e.velocity.y > 0.0f);
    CHECK(e.sizeNow() < 0.15f);
  }
  const float y0 = embers.cubes().front().position.y;
  embers.update(0.25f, camera, stone); // no new ones over stone
  CHECK(embers.cubes().front().position.y > y0);
  for (int i = 0; i < 30; ++i) embers.update(0.25f, camera, stone);
  CHECK(embers.cubes().empty());
}

TEST_CASE("no embers from lava under a lid, from stone, or past the range") {
  LavaEmbers a(1), b(2), c(3);
  for (int i = 0; i < 60; ++i) {
    a.update(1.0f / 60.0f, {0.0f, 3.0f, 0.0f}, capped);
    b.update(1.0f / 60.0f, {0.0f, 3.0f, 0.0f}, stone);
    c.update(1.0f / 60.0f, {0.0f, 3.0f + LavaEmbers::kRange + 2, 0.0f}, sea);
  }
  CHECK(a.cubes().empty());
  CHECK(b.cubes().empty());
  CHECK(c.cubes().empty());
}

TEST_CASE("over a lava sea they settle at a steady few, never past kMaxEmbers") {
  LavaEmbers embers(9);
  size_t most = 0;
  for (int i = 0; i < 600; ++i) {
    embers.update(1.0f / 60.0f, {0.0f, 1.0f, 0.0f}, sea);
    most = std::max(most, embers.cubes().size());
  }
  CHECK(most <= LavaEmbers::kMaxEmbers);
  CHECK(embers.cubes().size() > 10);
}
