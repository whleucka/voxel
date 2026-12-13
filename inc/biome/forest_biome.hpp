#pragma once

#include "biome/biome.hpp"
#include "biome/tree_spawner.hpp"

class ForestBiome : public Biome {
public:
  ForestBiome();
  ~ForestBiome() override = default;
  BlockType generateTopBlock(int y) override;
  void spawnDecorations(Chunk &chunk) override;

private:
  TreeSpawner oak_tree_spawner;
  TreeSpawner pine_tree_spawner;
};
