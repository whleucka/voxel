#include "doctest/doctest.h"
#include "block/crop.hpp"
#include "block/plant.hpp"
#include "item/mining.hpp"

TEST_CASE("bare hands: slow, and stone and ore give nothing") {
  CHECK(breakMs(BlockType::DIRT, ItemId::NONE) == 1500);
  CHECK(breakMs(BlockType::OAK_LOG, ItemId::NONE) == 9000);
  CHECK(breakMs(BlockType::STONE, ItemId::NONE) == 22500);
  CHECK(breakMs(BlockType::DIAMOND_ORE, ItemId::NONE) == 30000);
  CHECK(dropsWith(BlockType::DIRT, ItemId::NONE));
  CHECK(dropsWith(BlockType::OAK_LOG, ItemId::NONE)); // you can always get started
  CHECK_FALSE(dropsWith(BlockType::STONE, ItemId::NONE));
  CHECK_FALSE(dropsWith(BlockType::COAL_ORE, ItemId::NONE));
}

TEST_CASE("the right tool divides the time by its speed; the wrong one is slow") {
  CHECK(breakMs(BlockType::STONE, ItemId::WOOD_PICKAXE) == 3750);
  CHECK(breakMs(BlockType::STONE, ItemId::DIAMOND_PICKAXE) == 312);
  CHECK(breakMs(BlockType::OAK_LOG, ItemId::STONE_AXE) == 750);
  CHECK(breakMs(BlockType::SAND, ItemId::IRON_SHOVEL) == 93);
  CHECK(breakMs(BlockType::STONE, ItemId::DIAMOND_SHOVEL) == 22500);
  CHECK(breakMs(BlockType::OAK_LOG, ItemId::DIAMOND_PICKAXE) == 9000);
  CHECK(breakMs(BlockType::OAK_LEAF, ItemId::WOOD_SWORD) == 150); // swords cut leaves
  CHECK(breakMs(BlockType::STONE, itemForBlock(BlockType::DIRT)) == 22500); // a block in hand
}

TEST_CASE("without the right tool it is slower, up to half a minute") {
  CHECK(breakMs(BlockType::COBBLESTONE, ItemId::WOOD_AXE) == 22500);
  CHECK(breakMs(BlockType::DIRT, ItemId::DIAMOND_PICKAXE) == 1500);
  CHECK(breakMs(BlockType::SNOW, ItemId::NONE) == 1500);
  CHECK(breakMs(BlockType::CRAFTING_TABLE, ItemId::NONE) == 9000);
  CHECK(breakMs(BlockType::GLASS, ItemId::NONE) == 1800);
  CHECK(breakMs(BlockType::COAL_ORE, ItemId::NONE) == 30000);
  CHECK(breakMs(BlockType::OBSIDIAN, ItemId::NONE) == 60000); // already past the cap
  CHECK(breakMs(BlockType::OAK_LEAF, ItemId::NONE) == 300);   // leaves don't care
  CHECK(breakMs(BlockType::OAK_LEAF, ItemId::WOOD_PICKAXE) == 300);
  CHECK(breakMs(BlockType::TNT, ItemId::NONE) == 0);
  // With the right tool nothing has changed.
  CHECK(breakMs(BlockType::DIRT, ItemId::WOOD_SHOVEL) == 375);
  CHECK(breakMs(BlockType::OAK_LOG, ItemId::WOOD_AXE) == 1500);
  CHECK(breakMs(BlockType::DIAMOND_ORE, ItemId::IRON_PICKAXE) == 1500);
  CHECK(breakMs(BlockType::OBSIDIAN, ItemId::DIAMOND_PICKAXE) == 2500);
}

TEST_CASE("ore gates: each ore needs a good enough pickaxe to drop") {
  struct Gate { BlockType ore; ItemId too_weak; ItemId enough; };
  const Gate gates[] = {
      {BlockType::STONE, ItemId::NONE, ItemId::WOOD_PICKAXE},
      {BlockType::COAL_ORE, ItemId::WOOD_PICKAXE, ItemId::STONE_PICKAXE},
      {BlockType::COPPER_ORE, ItemId::WOOD_PICKAXE, ItemId::STONE_PICKAXE},
      {BlockType::IRON_ORE, ItemId::STONE_PICKAXE, ItemId::COPPER_PICKAXE},
      {BlockType::GOLD_ORE, ItemId::STONE_PICKAXE, ItemId::COPPER_PICKAXE},
      {BlockType::RUBY_ORE, ItemId::COPPER_PICKAXE, ItemId::IRON_PICKAXE},
      {BlockType::DIAMOND_ORE, ItemId::COPPER_PICKAXE, ItemId::IRON_PICKAXE},
  };
  for (const Gate &g : gates) {
    CAPTURE(static_cast<int>(g.ore));
    CHECK_FALSE(dropsWith(g.ore, g.too_weak));
    CHECK(dropsWith(g.ore, g.enough));
    CHECK(dropsWith(g.ore, ItemId::DIAMOND_PICKAXE));
    CHECK_FALSE(dropsWith(g.ore, ItemId::DIAMOND_AXE)); // only a pickaxe counts
  }
}

TEST_CASE("ore names the pickaxe it needs, until you hold one good enough") {
  CHECK(pickaxeNeeded(BlockType::DIAMOND_ORE, ItemId::WOOD_PICKAXE) == ItemId::IRON_PICKAXE);
  CHECK(pickaxeNeeded(BlockType::DIAMOND_ORE, ItemId::NONE) == ItemId::IRON_PICKAXE);
  CHECK(pickaxeNeeded(BlockType::COAL_ORE, ItemId::WOOD_PICKAXE) == ItemId::STONE_PICKAXE);
  CHECK(pickaxeNeeded(BlockType::DIAMOND_ORE, ItemId::IRON_PICKAXE) == ItemId::NONE);
  CHECK(pickaxeNeeded(BlockType::COAL_ORE, ItemId::DIAMOND_PICKAXE) == ItemId::NONE);
  // Only ore holds back: stone still breaks by hand, so no one is walled in.
  CHECK(pickaxeNeeded(BlockType::STONE, ItemId::NONE) == ItemId::NONE);
  CHECK(pickaxeNeeded(BlockType::DIRT, ItemId::NONE) == ItemId::NONE);
}

TEST_CASE("glass needs a pickaxe to come back; bedrock never breaks") {
  CHECK_FALSE(dropsWith(BlockType::GLASS, ItemId::NONE));
  CHECK(dropsWith(BlockType::GLASS, ItemId::WOOD_PICKAXE));
  CHECK(breakMs(BlockType::BEDROCK, ItemId::DIAMOND_PICKAXE) == -1);
  CHECK(breakMs(BlockType::WATER, ItemId::NONE) == -1);
  CHECK_FALSE(dropsWith(BlockType::BEDROCK, ItemId::DIAMOND_PICKAXE));
}

TEST_CASE("every breakable block breaks in a sensible time") {
  for (uint16_t v = 1; v <= static_cast<uint16_t>(kLastBlockType); ++v) {
    BlockType b = static_cast<BlockType>(v);
    CAPTURE(v);
    int ms = breakMs(b, ItemId::NONE);
    if (ms < 0) continue;
    if (isCrop(b) || isPlant(b) || isTorch(b) || isCake(b) || isLilyPad(b) ||
        b == BlockType::TNT) { // picked at once
      CHECK(ms == 0);
      continue;
    }
    CHECK(ms >= 300);
    // Obsidian is meant to be a slog (5 s with a diamond pickaxe).
    CHECK(ms <= (b == BlockType::OBSIDIAN ? 60000 : 30000));
    CHECK(breakMs(b, ItemId::DIAMOND_PICKAXE) <= ms);
  }
}

TEST_CASE("which blocks are ore") {
  CHECK(isOre(BlockType::COAL_ORE));
  CHECK(isOre(BlockType::DIAMOND_ORE));
  CHECK_FALSE(isOre(BlockType::STONE));
  CHECK_FALSE(isOre(BlockType::GLOWSTONE));
}
