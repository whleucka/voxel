#pragma once

#include <cstdint>

enum class BlockType : uint8_t {
  AIR = 0,
  BEDROCK,
  COBBLESTONE,
  DIRT,
  GRASS,
  SAND,
  SANDSTONE,
  SNOW,
  SNOW_DIRT,
  SNOW_STONE,
  STONE,
  OAK_LOG,
  OAK_LEAF,
  PINE_LOG,
  PINE_LEAF,
  PALM_LOG,
  PALM_LEAF,
  WATER,
  COAL_ORE,
  GOLD_ORE,
  DIAMOND_ORE,
  IRON_ORE,
  EMERALD_ORE,
  RUBY_ORE,
  COPPER_ORE,
  GLOWSTONE,   // emits block light (see blockLightEmission)
  // Append new types at the end: the numeric value is persisted in world save
  // edit deltas, so reordering would remap blocks in existing saves.
  CHERRY_LOG,
  CHERRY_LEAF,
  // Building blocks (creative palette only).
  OAK_PLANKS,
  PINE_PLANKS,
  PALM_PLANKS,
  CHERRY_PLANKS,
  BRICKS,
  STONE_BRICKS,
  GLASS,
  WHITE_BLOCK,
  RED_BLOCK,
  ORANGE_BLOCK,
  YELLOW_BLOCK,
  GREEN_BLOCK,
  BLUE_BLOCK,
  PURPLE_BLOCK,
  PINK_BLOCK,
  GLOW_CRYSTAL, // grows in caves (worldgen v2)
  CRAFTING_TABLE,
  FURNACE,
  FURNACE_LIT,  // a furnace while it burns: glows, and isn't an item
  CHEST,
  TREASURE_CHEST, // locked, in deep caves (worldgen v3): not an item, unbreakable
  // Doors: the state is in the type, in the order of block/door.hpp
  // (bottom then top half; facing N, E, S, W; closed then open).
  DOOR_BOTTOM_N_CLOSED, DOOR_BOTTOM_N_OPEN,
  DOOR_BOTTOM_E_CLOSED, DOOR_BOTTOM_E_OPEN,
  DOOR_BOTTOM_S_CLOSED, DOOR_BOTTOM_S_OPEN,
  DOOR_BOTTOM_W_CLOSED, DOOR_BOTTOM_W_OPEN,
  DOOR_TOP_N_CLOSED, DOOR_TOP_N_OPEN,
  DOOR_TOP_E_CLOSED, DOOR_TOP_E_OPEN,
  DOOR_TOP_S_CLOSED, DOOR_TOP_S_OPEN,
  DOOR_TOP_W_CLOSED, DOOR_TOP_W_OPEN,
  // Beds: the state is in the type, in the order of block/bed.hpp
  // (colour as the coloured blocks; foot then head; facing N, E, S, W).
  BED_WHITE_FOOT_N, BED_WHITE_FOOT_E, BED_WHITE_FOOT_S, BED_WHITE_FOOT_W,
  BED_WHITE_HEAD_N, BED_WHITE_HEAD_E, BED_WHITE_HEAD_S, BED_WHITE_HEAD_W,
  BED_RED_FOOT_N, BED_RED_FOOT_E, BED_RED_FOOT_S, BED_RED_FOOT_W,
  BED_RED_HEAD_N, BED_RED_HEAD_E, BED_RED_HEAD_S, BED_RED_HEAD_W,
  BED_ORANGE_FOOT_N, BED_ORANGE_FOOT_E, BED_ORANGE_FOOT_S, BED_ORANGE_FOOT_W,
  BED_ORANGE_HEAD_N, BED_ORANGE_HEAD_E, BED_ORANGE_HEAD_S, BED_ORANGE_HEAD_W,
  BED_YELLOW_FOOT_N, BED_YELLOW_FOOT_E, BED_YELLOW_FOOT_S, BED_YELLOW_FOOT_W,
  BED_YELLOW_HEAD_N, BED_YELLOW_HEAD_E, BED_YELLOW_HEAD_S, BED_YELLOW_HEAD_W,
  BED_GREEN_FOOT_N, BED_GREEN_FOOT_E, BED_GREEN_FOOT_S, BED_GREEN_FOOT_W,
  BED_GREEN_HEAD_N, BED_GREEN_HEAD_E, BED_GREEN_HEAD_S, BED_GREEN_HEAD_W,
  BED_BLUE_FOOT_N, BED_BLUE_FOOT_E, BED_BLUE_FOOT_S, BED_BLUE_FOOT_W,
  BED_BLUE_HEAD_N, BED_BLUE_HEAD_E, BED_BLUE_HEAD_S, BED_BLUE_HEAD_W,
  BED_PURPLE_FOOT_N, BED_PURPLE_FOOT_E, BED_PURPLE_FOOT_S, BED_PURPLE_FOOT_W,
  BED_PURPLE_HEAD_N, BED_PURPLE_HEAD_E, BED_PURPLE_HEAD_S, BED_PURPLE_HEAD_W,
  BED_PINK_FOOT_N, BED_PINK_FOOT_E, BED_PINK_FOOT_S, BED_PINK_FOOT_W,
  BED_PINK_HEAD_N, BED_PINK_HEAD_E, BED_PINK_HEAD_S, BED_PINK_HEAD_W,
  FARMLAND_DRY, FARMLAND_WET, // tilled soil (see block/crop.hpp)
  WHEAT_0, WHEAT_1, WHEAT_2, WHEAT_3, // crops, sprout to ripe
  CARROT_0, CARROT_1, CARROT_2, CARROT_3,
  STRAWBERRY_0, STRAWBERRY_1, STRAWBERRY_2, STRAWBERRY_3,
  // Wild plants (worldgen v7; see block/plant.hpp): small, drawn as crossed
  // planes and walked through, from TALL_GRASS to SHELLS.
  TALL_GRASS, POPPY, BUTTERCUP, CORNFLOWER, PINK_TULIP, DAISY, LAVENDER, HIBISCUS,
  FERN, RED_MUSHROOM, BROWN_MUSHROOM, DEAD_BUSH,
  BERRY_BUSH, BERRY_BUSH_BARE, // ripe, then picked
  SHELLS,                      // on beaches; a Sea Shell when picked up
  CACTUS,
  PINK_CORAL, BLUE_CORAL, YELLOW_CORAL,
  TORCH,                             // on the floor
  TORCH_N, TORCH_E, TORCH_S, TORCH_W, // on the side of the block to its N, E, S, W
  CAKE_4, CAKE_3, CAKE_2, CAKE_1,    // slices left
  SANDSTONE_BRICKS, SNOW_BRICKS,
  // Slabs and stairs (see block/stairs.hpp), in the order of kShapeMaterial;
  // each stair facing N, E, S, W (its high side that way).
  OAK_SLAB, PINE_SLAB, PALM_SLAB, CHERRY_SLAB, COBBLESTONE_SLAB, STONE_BRICK_SLAB,
  BRICK_SLAB, SANDSTONE_BRICK_SLAB, SNOW_BRICK_SLAB,
  OAK_STAIRS_N, OAK_STAIRS_E, OAK_STAIRS_S, OAK_STAIRS_W,
  PINE_STAIRS_N, PINE_STAIRS_E, PINE_STAIRS_S, PINE_STAIRS_W,
  PALM_STAIRS_N, PALM_STAIRS_E, PALM_STAIRS_S, PALM_STAIRS_W,
  CHERRY_STAIRS_N, CHERRY_STAIRS_E, CHERRY_STAIRS_S, CHERRY_STAIRS_W,
  COBBLESTONE_STAIRS_N, COBBLESTONE_STAIRS_E, COBBLESTONE_STAIRS_S, COBBLESTONE_STAIRS_W,
  STONE_BRICK_STAIRS_N, STONE_BRICK_STAIRS_E, STONE_BRICK_STAIRS_S, STONE_BRICK_STAIRS_W,
  BRICK_STAIRS_N, BRICK_STAIRS_E, BRICK_STAIRS_S, BRICK_STAIRS_W,
  SANDSTONE_BRICK_STAIRS_N, SANDSTONE_BRICK_STAIRS_E, SANDSTONE_BRICK_STAIRS_S, SANDSTONE_BRICK_STAIRS_W,
  SNOW_BRICK_STAIRS_N, SNOW_BRICK_STAIRS_E, SNOW_BRICK_STAIRS_S, SNOW_BRICK_STAIRS_W,
  // Fences, the gate and ladders (see block/fence.hpp).
  OAK_FENCE, PINE_FENCE, PALM_FENCE, CHERRY_FENCE,
  FENCE_GATE_X_CLOSED, FENCE_GATE_X_OPEN, FENCE_GATE_Z_CLOSED, FENCE_GATE_Z_OPEN,
  LADDER_N, LADDER_E, LADDER_S, LADDER_W, // on the side of the block to its N, E, S, W
  // Top slabs: a slab in the upper half of its cell, in the order of
  // kShapeMaterial. Placed from the Slab item; never an item of their own.
  OAK_TOP_SLAB, PINE_TOP_SLAB, PALM_TOP_SLAB, CHERRY_TOP_SLAB, COBBLESTONE_TOP_SLAB,
  STONE_BRICK_TOP_SLAB, BRICK_TOP_SLAB, SANDSTONE_BRICK_TOP_SLAB, SNOW_BRICK_TOP_SLAB,
  TNT, // lit with a torch: it becomes a LitTnt entity, then explodes
  LAVA, // glows, burns what goes in it, can't be broken
  // Flowing lava (see Game::tickLava): fed from above, then 1..3 blocks from
  // what feeds it, lower each step. Dries up when nothing feeds it.
  LAVA_FALL, LAVA_FLOW_1, LAVA_FLOW_2, LAVA_FLOW_3,
  OBSIDIAN, // lava that met water
  // Flowing water (see Game::tickWater): fed from above, then 1..4 blocks
  // from what feeds it, lower each step. Dries up when nothing feeds it.
  WATER_FALL, WATER_FLOW_1, WATER_FLOW_2, WATER_FLOW_3, WATER_FLOW_4,
  // The savanna (worldgen v11): its sun-dried grass, and the flat crowns of
  // its acacias (on oak logs).
  DRY_GRASS, ACACIA_LEAF,
  // Bamboo stalks (a plant that stacks, in the bamboo forest), and lily pads
  // lying on the still water of a swamp (worldgen v11).
  BAMBOO, LILY_PAD,
  // Where items are enchanted (item/enchant.hpp). This is 255, the last id a
  // uint8_t can hold: another block needs wider ids in chunks, saves and the
  // wire first.
  ENCHANTING_TABLE,
};

// The highest BlockType value. Update it when appending a type; a test in
// tests/item_test.cpp fails if a named type exists past it.
constexpr BlockType kLastBlockType = BlockType::ENCHANTING_TABLE;
