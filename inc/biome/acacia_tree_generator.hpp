#pragma once

#include "tree_generator.hpp"

// The savanna's acacia (worldgen v11): an oak-log trunk that leans one way
// partway up, under a wide, flat crown of acacia leaves.
class AcaciaTreeGenerator : public TreeGenerator {
public:
  void generate(Chunk &chunk, int x, int y, int z) override;
};
