// Lava bubbling near you.
#include "doctest/doctest.h"
#include "audio/lava_bubbles.hpp"

namespace {
BlockType sea(glm::ivec3 p) { return p.y <= 0 ? BlockType::LAVA : BlockType::AIR; }
BlockType capped(glm::ivec3 p) {
  return p.y <= 0 ? BlockType::LAVA : p.y == 1 ? BlockType::STONE : BlockType::AIR;
}
BlockType stone(glm::ivec3 p) { return p.y <= 0 ? BlockType::STONE : BlockType::AIR; }

// Pops over `seconds` at 60 frames a second.
std::vector<SoundEvent> listen(LavaBubbles &b, float seconds, glm::vec3 at,
                               const LavaBubbles::BlockAt &world) {
  std::vector<SoundEvent> out;
  for (int i = 0; i < static_cast<int>(seconds * 60); ++i)
    if (auto e = b.update(1.0f / 60.0f, at, world)) out.push_back(*e);
  return out;
}
} // namespace

TEST_CASE("beside open lava it pops every so often, from the lava, quietly") {
  LavaBubbles b(4);
  const glm::vec3 ear{0.0f, 2.0f, 0.0f};
  auto pops = listen(b, 10.0f, ear, sea);
  CHECK(pops.size() >= static_cast<size_t>(10.0f / LavaBubbles::kMaxGap) - 1);
  CHECK(pops.size() <= static_cast<size_t>(10.0f / LavaBubbles::kMinGap) + 1);
  for (size_t i = 0; i < pops.size(); ++i) {
    const SoundEvent &e = pops[i];
    CHECK(e.effect == Effect::LavaPop);
    CHECK(e.positional);
    CHECK(e.position.y < 1.0f); // at the lava's surface
    CHECK(e.volume < 1.0f);
    CHECK(e.variant >= 0);
    CHECK(e.variant < variantCount(Effect::LavaPop));
    if (i) CHECK(e.variant != pops[i - 1].variant);
  }
}

TEST_CASE("no pops over stone or capped lava, and it goes quiet when you walk off") {
  LavaBubbles a(1), c(2);
  CHECK(listen(a, 5.0f, {0, 2, 0}, stone).empty());
  CHECK(listen(c, 5.0f, {0, 2, 0}, capped).empty());

  LavaBubbles b(3);
  REQUIRE_FALSE(listen(b, 3.0f, {0, 2, 0}, sea).empty());
  const glm::vec3 away{0.0f, 2.0f + LavaBubbles::kRange + 5, 0.0f};
  listen(b, 0.1f, away, sea);
  CHECK(b.spotsKnown() == 0);
  CHECK(listen(b, 5.0f, away, sea).empty());
}
