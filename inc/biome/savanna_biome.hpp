#pragma once

#include "biome/biome.hpp"
#include "biome/tree_spawner.hpp"

class SavannaBiome : public Biome {
public:
  SavannaBiome();
  ~SavannaBiome() override = default;
  BlockType generateTopBlock(int y) override;
  void spawnDecorations(Chunk &chunk) override;

private:
  TreeSpawner acacia_tree_spawner;
};
