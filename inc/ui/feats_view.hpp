#pragma once

#include "progress/feats.hpp"
#include <cstdint>
#include <optional>

// The feats screen (K): your level and title, and a pick of two at 5, 10
// and 15.
struct FeatsAction {
  bool close = false;
  std::optional<Feat> chosen;
};

FeatsAction drawFeats(int level, uint8_t picks);
