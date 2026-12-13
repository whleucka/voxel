#pragma once

#include "biome/biome.hpp"
#include "biome/tree_spawner.hpp"

class TundraBiome : public Biome {
public:
  TundraBiome();
  ~TundraBiome() override = default;
  BlockType generateTopBlock(int y) override;
  void spawnDecorations(Chunk &chunk) override;

private:
  TreeSpawner pine_tree_spawner;
};
