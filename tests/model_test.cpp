#include "doctest/doctest.h"
#include "entity/entity_type.hpp"
#include "npc/villager.hpp"
#include <algorithm>
#include <cmath>

namespace {

// Two faces pointing the same way, in one plane and overlapping: they flicker.
bool flicker(const ModelBox &a, const ModelBox &b) {
  const glm::vec3 a1 = a.offset + a.size, b1 = b.offset + b.size;
  for (int k = 0; k < 3; ++k) {
    bool overlap = true;
    for (int j : {(k + 1) % 3, (k + 2) % 3})
      overlap &= std::min(a1[j], b1[j]) - std::max(a.offset[j], b.offset[j]) > 1e-4f;
    if (overlap && (std::abs(a.offset[k] - b.offset[k]) < 1e-4f || std::abs(a1[k] - b1[k]) < 1e-4f))
      return true;
  }
  return false;
}

// Boxes of one colour may share a face: there's nothing to see flicker.
void checkFaces(const std::vector<ModelBox> &model) {
  for (size_t i = 0; i < model.size(); ++i)
    for (size_t j = i + 1; j < model.size(); ++j) {
      if (model[i].color == model[j].color && !model[i].collar && !model[j].collar) continue;
      CAPTURE(i);
      CAPTURE(j);
      CHECK_FALSE(flicker(model[i], model[j]));
    }
}

} // namespace

TEST_CASE("no creature has two faces fighting for the same spot") {
  for (int v = 1; v < 256; ++v) {
    const EntityKind kind = static_cast<EntityKind>(v);
    if (!isValidEntityKind(kind)) continue;
    CAPTURE(entityType(kind).name);
    checkFaces(entityType(kind).model);
  }
}

TEST_CASE("nor has any villager") {
  for (uint32_t i = 0; i < 400; ++i) {
    const uint32_t v = i * 7919u;
    CAPTURE(v);
    checkFaces(villagerModel(v));
  }
}
