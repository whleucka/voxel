#pragma once

#include "biome/biome.hpp"
#include "biome/tree_spawner.hpp"

class BambooBiome : public Biome {
public:
  BambooBiome();
  ~BambooBiome() override = default;
  BlockType generateTopBlock(int y) override;
  void spawnDecorations(Chunk &chunk) override;
};
