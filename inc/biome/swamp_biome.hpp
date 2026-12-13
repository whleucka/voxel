#pragma once

#include "biome/biome.hpp"
#include "biome/tree_spawner.hpp"

class SwampBiome : public Biome {
public:
  SwampBiome();
  ~SwampBiome() override = default;
  BlockType generateTopBlock(int y) override;
  void spawnDecorations(Chunk &chunk) override;
  bool hasBeaches() const override { return false; }

private:
  TreeSpawner oak_tree_spawner;
};
