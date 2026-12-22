#include "entity/entity_type.hpp"
#include "entity/horse.hpp"
#include "entity/brain.hpp"
#include <glm/gtc/matrix_transform.hpp>

namespace {

std::unique_ptr<Brain> makeWander() { return std::make_unique<WanderBrain>(); }

std::unique_ptr<Brain> makeGrazer() {
  WanderOptions o;
  o.cautious = true;
  return std::make_unique<WanderBrain>(o);
}
std::unique_ptr<Brain> makeHopper() {
  WanderOptions o;
  o.cautious = true;
  o.hop = true;
  return std::make_unique<WanderBrain>(o);
}
std::unique_ptr<Brain> makeSwimmer() {
  WanderOptions o;
  o.cautious = true;
  o.can_swim = true;
  return std::make_unique<WanderBrain>(o);
}

std::unique_ptr<Brain> makePet() { return std::make_unique<PetBrain>(); }

std::unique_ptr<Brain> makeSwimBrain() { return std::make_unique<SwimBrain>(); }
std::unique_ptr<Brain> makeChaser() { return std::make_unique<ChaseBrain>(); }
std::unique_ptr<Brain> makeArcher() { return std::make_unique<ArcherBrain>(); }
std::unique_ptr<Brain> makeHoppingChaser() {
  ChaseOptions o;
  o.hop = true;
  return std::make_unique<ChaseBrain>(o);
}

// Appends four legs of the given size, inset at the corners of a footprint
// half_x wide and spanning z_front..z_back, swinging in diagonal pairs.
void addLegs(std::vector<ModelBox> &model, float half_x, float z_front, float z_back,
             glm::vec3 size, glm::vec3 color) {
  float left = -half_x, right = half_x - size.x;
  float front = z_front, back = z_back - size.z;
  model.push_back({{left, 0.0f, front}, size, color, +1});
  model.push_back({{right, 0.0f, front}, size, color, -1});
  model.push_back({{left, 0.0f, back}, size, color, -1});
  model.push_back({{right, 0.0f, back}, size, color, +1});
}

// A sock on each leg from addLegs (same arguments), `height` tall, a hair
// bigger than the leg so it shows. Each swings about its leg's top, not its
// own, so it stays on the end of the leg.
void addSocks(std::vector<ModelBox> &model, float half_x, float z_front, float z_back,
              glm::vec3 size, float height, glm::vec3 color) {
  constexpr float kOver = 0.005f;
  const glm::vec3 sock{size.x + 2 * kOver, height, size.z + 2 * kOver};
  float left = -half_x - kOver, right = half_x - size.x - kOver;
  float front = z_front - kOver, back = z_back - size.z - kOver;
  auto add = [&](float x, float z, int swing) {
    ModelBox box{{x, 0.0f, z}, sock, color, swing};
    box.pivot_y = size.y;
    model.push_back(box);
  };
  add(left, front, +1);
  add(right, front, -1);
  add(left, back, -1);
  add(right, back, +1);
}

// A pet's collar, a band `half_x` either side of the neck, and its gold tag
// hanging at the front. Neither shows on a stray.
void addCollar(std::vector<ModelBox> &model, float half_x, float y, float height, float z,
               float depth, float tag_size) {
  ModelBox band{{-half_x, y, z}, {half_x * 2, height, depth}};
  band.collar = true;
  model.push_back(band);
  ModelBox tag{{-tag_size / 2, y - tag_size, z - 0.015f}, {tag_size, tag_size, 0.02f},
               {0.98f, 0.80f, 0.25f}};
  tag.collar_tag = true;
  model.push_back(tag);
}

const glm::vec3 kEyeBlack{0.05f, 0.05f, 0.05f};

const EntityTypeDef kDroppedItem{
    "Dropped Item",
    /*half_width=*/0.125f, /*height=*/0.25f,
    /*max_health=*/0,
    /*despawn_age_ms=*/5 * 60 * 1000,
    /*walk_speed=*/0.0f,
    /*model=*/{}, // drawn from the item's own art
    /*brain=*/nullptr,
    /*drops=*/{},
    /*animal=*/std::nullopt,
};

// A small, clearly-placeholder critter: a body, a head and two eyes.
const EntityTypeDef kTestCreature{
    "Test Creature",
    /*half_width=*/0.35f, /*height=*/0.9f,
    /*max_health=*/10,
    /*despawn_age_ms=*/0,
    /*walk_speed=*/2.0f,
    /*model=*/{
        {{-0.35f, 0.1f, -0.30f}, {0.70f, 0.50f, 0.80f}, {0.62f, 0.36f, 0.85f}}, // body
        {{-0.25f, 0.45f, -0.60f}, {0.50f, 0.45f, 0.40f}, {0.72f, 0.48f, 0.95f}}, // head
        {{-0.18f, 0.70f, -0.62f}, {0.10f, 0.10f, 0.03f}, kEyeBlack},             // eye
        {{0.08f, 0.70f, -0.62f}, {0.10f, 0.10f, 0.03f}, kEyeBlack},              // eye
        {{-0.30f, 0.0f, -0.25f}, {0.15f, 0.12f, 0.15f}, {0.30f, 0.18f, 0.45f}},  // feet
        {{0.15f, 0.0f, -0.25f}, {0.15f, 0.12f, 0.15f}, {0.30f, 0.18f, 0.45f}},
        {{-0.30f, 0.0f, 0.30f}, {0.15f, 0.12f, 0.15f}, {0.30f, 0.18f, 0.45f}},
        {{0.15f, 0.0f, 0.30f}, {0.15f, 0.12f, 0.15f}, {0.30f, 0.18f, 0.45f}},
    },
    /*brain=*/makeWander,
    /*drops=*/{{ItemId::COAL, 1}},
    /*animal=*/std::nullopt,
};

// ─── Animals ───────────────────────────────────────────────────────────
// Models face -Z (head toward -Z). Colours are sRGB.

EntityTypeDef makeWoolly() {
  const glm::vec3 wool{0.95f, 0.95f, 0.92f}, face{0.25f, 0.22f, 0.22f};
  EntityTypeDef d{"Woolly", 0.45f, 1.1f, /*max_health=*/8, 0, 1.4f, {}, makeGrazer, {{ItemId::RAW_MEAT, 2}}, {}};
  d.model = {
      {{-0.45f, 0.30f, -0.40f}, {0.90f, 0.60f, 0.85f}, wool},       // fleece
      {{-0.20f, 0.55f, -0.68f}, {0.40f, 0.38f, 0.32f}, face},       // head
      {{-0.24f, 0.78f, -0.56f}, {0.48f, 0.18f, 0.20f}, wool},       // fluffy cap
      {{-0.13f, 0.72f, -0.69f}, {0.07f, 0.07f, 0.02f}, {1, 1, 1}},  // eyes
      {{0.06f, 0.72f, -0.69f}, {0.07f, 0.07f, 0.02f}, {1, 1, 1}},
      {{-0.11f, 0.72f, -0.695f}, {0.04f, 0.05f, 0.01f}, kEyeBlack},  // pupils
      {{0.08f, 0.72f, -0.695f}, {0.04f, 0.05f, 0.01f}, kEyeBlack},
      {{-0.30f, 0.72f, -0.52f}, {0.10f, 0.06f, 0.12f}, face},        // ears
      {{0.20f, 0.72f, -0.52f}, {0.10f, 0.06f, 0.12f}, face},
      {{-0.36f, 0.90f, -0.28f}, {0.72f, 0.05f, 0.56f}, wool},        // lumps of fleece
      {{-0.47f, 0.40f, -0.22f}, {0.02f, 0.30f, 0.34f}, wool},
      {{0.45f, 0.46f, 0.00f}, {0.02f, 0.30f, 0.30f}, wool},
      {{-0.24f, 0.42f, 0.45f}, {0.40f, 0.30f, 0.02f}, wool},
  };
  addLegs(d.model, 0.36f, -0.32f, 0.38f, {0.18f, 0.32f, 0.18f}, face);
  // Any leaves: whatever tree is nearest. (Not grass: breaking grass gives
  // dirt, so survival players never have any.)
  d.animal = AnimalDef{{itemForBlock(BlockType::OAK_LEAF), itemForBlock(BlockType::PINE_LEAF),
                        itemForBlock(BlockType::PALM_LEAF), itemForBlock(BlockType::CHERRY_LEAF),
                        itemForBlock(BlockType::ACACIA_LEAF)},
                       {ItemId::WOOL, 1},
                       {BiomeType::MOUNTAIN, BiomeType::PLAINS, BiomeType::TAIGA,
                        BiomeType::TUNDRA},
                       {BlockType::GRASS, BlockType::SNOW, BlockType::SNOW_DIRT}};
  return d;
}

EntityTypeDef makeBunny() {
  const glm::vec3 fur{0.80f, 0.66f, 0.50f}, pink{0.95f, 0.65f, 0.72f};
  EntityTypeDef d{"Bunny", 0.2f, 0.5f, /*max_health=*/3, 0, 2.6f, {}, makeHopper, {{ItemId::RAW_MEAT, 1}}, {}};
  d.model = {
      {{-0.17f, 0.08f, -0.15f}, {0.34f, 0.24f, 0.36f}, fur},          // body
      {{-0.12f, 0.20f, -0.33f}, {0.24f, 0.20f, 0.20f}, fur},          // head
      {{-0.11f, 0.40f, -0.26f}, {0.06f, 0.20f, 0.04f}, fur},          // ears
      {{0.05f, 0.40f, -0.26f}, {0.06f, 0.20f, 0.04f}, fur},
      {{-0.10f, 0.42f, -0.27f}, {0.04f, 0.15f, 0.01f}, pink},
      {{0.06f, 0.42f, -0.27f}, {0.04f, 0.15f, 0.01f}, pink},
      {{-0.05f, 0.16f, 0.20f}, {0.10f, 0.10f, 0.06f}, {1, 1, 1}},     // tail
      {{-0.09f, 0.31f, -0.34f}, {0.05f, 0.05f, 0.02f}, kEyeBlack},    // eyes
      {{0.04f, 0.31f, -0.34f}, {0.05f, 0.05f, 0.02f}, kEyeBlack},
      {{-0.025f, 0.26f, -0.34f}, {0.05f, 0.03f, 0.02f}, pink},        // nose
      {{-0.15f, 0.00f, -0.13f}, {0.09f, 0.10f, 0.12f}, fur, +1},      // front legs
      {{0.06f, 0.00f, -0.13f}, {0.09f, 0.10f, 0.12f}, fur, -1},
      {{-0.17f, 0.00f, 0.03f}, {0.11f, 0.10f, 0.19f}, fur, -1},       // big hind legs
      {{0.06f, 0.00f, 0.03f}, {0.11f, 0.10f, 0.19f}, fur, +1},
  };
  d.animal = AnimalDef{{itemForBlock(BlockType::CHERRY_LEAF)}, {ItemId::BERRIES, 1},
                       {BiomeType::PLAINS, BiomeType::CHERRY, BiomeType::FOREST,
                        BiomeType::TUNDRA, BiomeType::SWAMP},
                       {BlockType::GRASS, BlockType::SNOW_DIRT}};
  return d;
}

EntityTypeDef makeShellTurtle() {
  const glm::vec3 shell{0.25f, 0.50f, 0.30f}, ridge{0.16f, 0.36f, 0.20f},
      skin{0.58f, 0.72f, 0.46f}, plate{0.38f, 0.62f, 0.40f}, under{0.86f, 0.82f, 0.60f};
  EntityTypeDef d{"Shell Turtle", 0.4f, 0.5f, 0, 0, 0.7f, {}, makeSwimmer, {}, {}};
  d.model = {
      {{-0.40f, 0.12f, -0.35f}, {0.80f, 0.28f, 0.70f}, shell},        // shell
      {{-0.30f, 0.40f, -0.25f}, {0.60f, 0.08f, 0.50f}, ridge},        // shell top
      {{-0.20f, 0.48f, -0.18f}, {0.15f, 0.015f, 0.15f}, plate},       // shell pattern
      {{0.05f, 0.48f, -0.18f}, {0.15f, 0.015f, 0.15f}, plate},
      {{-0.075f, 0.48f, 0.04f}, {0.15f, 0.015f, 0.15f}, plate},
      {{-0.38f, 0.09f, -0.33f}, {0.76f, 0.03f, 0.66f}, under},        // underside
      {{-0.12f, 0.18f, -0.58f}, {0.24f, 0.18f, 0.24f}, skin},         // head
      {{-0.08f, 0.30f, -0.59f}, {0.05f, 0.05f, 0.02f}, kEyeBlack},    // eyes
      {{0.03f, 0.30f, -0.59f}, {0.05f, 0.05f, 0.02f}, kEyeBlack},
  };
  addLegs(d.model, 0.42f, -0.30f, 0.32f, {0.16f, 0.12f, 0.16f}, skin);
  d.animal = AnimalDef{{itemForBlock(BlockType::PALM_LEAF)}, {ItemId::SEA_SHELL, 1},
                       {BiomeType::TROPICAL}, {BlockType::SAND, BlockType::GRASS}}; // beach and island
  return d;
}

EntityTypeDef makeBlossomDeer() {
  const glm::vec3 coat{0.72f, 0.46f, 0.32f}, leg{0.52f, 0.33f, 0.22f},
      blossom{0.96f, 0.62f, 0.78f}, pale{0.92f, 0.84f, 0.72f}, nose{0.16f, 0.11f, 0.10f};
  EntityTypeDef d{"Blossom Deer", 0.4f, 1.5f, /*max_health=*/8, 0, 2.2f, {}, makeGrazer, {{ItemId::RAW_MEAT, 2}}, {}};
  d.model = {
      {{-0.28f, 0.70f, -0.45f}, {0.56f, 0.42f, 0.90f}, coat},          // body
      {{0.27f, 0.85f, -0.20f}, {0.02f, 0.16f, 0.16f}, blossom},        // spots
      {{0.27f, 0.80f, 0.15f}, {0.02f, 0.14f, 0.14f}, blossom},
      {{-0.29f, 0.88f, -0.05f}, {0.02f, 0.16f, 0.16f}, blossom},
      {{-0.24f, 0.69f, -0.35f}, {0.48f, 0.02f, 0.70f}, pale},          // belly
      {{-0.04f, 0.98f, 0.45f}, {0.08f, 0.10f, 0.03f}, pale},           // tail
      {{-0.05f, 1.22f, -0.79f}, {0.10f, 0.06f, 0.02f}, nose},
      {{-0.12f, 0.95f, -0.58f}, {0.24f, 0.36f, 0.20f}, coat},          // neck
      {{-0.14f, 1.20f, -0.78f}, {0.28f, 0.25f, 0.34f}, coat},          // head
      {{-0.12f, 1.45f, -0.60f}, {0.05f, 0.16f, 0.05f}, leg},           // antlers
      {{0.07f, 1.45f, -0.60f}, {0.05f, 0.16f, 0.05f}, leg},
      {{-0.15f, 1.58f, -0.63f}, {0.11f, 0.08f, 0.11f}, blossom},       // blossoms
      {{0.04f, 1.58f, -0.63f}, {0.11f, 0.08f, 0.11f}, blossom},
      {{-0.10f, 1.33f, -0.79f}, {0.05f, 0.05f, 0.02f}, kEyeBlack},     // eyes
      {{0.05f, 1.33f, -0.79f}, {0.05f, 0.05f, 0.02f}, kEyeBlack},
  };
  addLegs(d.model, 0.26f, -0.40f, 0.40f, {0.12f, 0.70f, 0.12f}, leg);
  d.animal = AnimalDef{{itemForBlock(BlockType::OAK_LEAF), itemForBlock(BlockType::FERN)},
                       {ItemId::SWEET_PETALS, 1},
                       {BiomeType::CHERRY}, {BlockType::GRASS}};
  return d;
}

EntityTypeDef makeChicken() {
  const glm::vec3 feather{0.97f, 0.96f, 0.92f}, wing{0.88f, 0.86f, 0.80f},
      red{0.88f, 0.18f, 0.16f}, beak{0.98f, 0.76f, 0.20f}, leg{0.95f, 0.58f, 0.18f};
  EntityTypeDef d{"Chicken", 0.2f, 0.7f, /*max_health=*/4, 0, 2.0f, {}, makeGrazer, {{ItemId::RAW_MEAT, 1}}, {}};
  d.model = {
      {{-0.16f, 0.22f, -0.18f}, {0.32f, 0.28f, 0.40f}, feather},      // body
      {{-0.11f, 0.42f, -0.32f}, {0.22f, 0.24f, 0.18f}, feather},      // head
      {{-0.05f, 0.50f, -0.40f}, {0.10f, 0.06f, 0.08f}, beak},
      {{-0.03f, 0.41f, -0.36f}, {0.06f, 0.09f, 0.04f}, red},          // wattle
      {{-0.03f, 0.66f, -0.30f}, {0.06f, 0.07f, 0.14f}, red},          // comb
      {{-0.09f, 0.56f, -0.325f}, {0.04f, 0.04f, 0.01f}, kEyeBlack},   // eyes
      {{0.05f, 0.56f, -0.325f}, {0.04f, 0.04f, 0.01f}, kEyeBlack},
      {{-0.18f, 0.27f, -0.12f}, {0.02f, 0.18f, 0.28f}, wing},         // wings
      {{0.16f, 0.27f, -0.12f}, {0.02f, 0.18f, 0.28f}, wing},
      {{-0.08f, 0.40f, 0.20f}, {0.16f, 0.16f, 0.06f}, feather},       // tail
      {{-0.09f, 0.00f, -0.02f}, {0.05f, 0.22f, 0.05f}, leg, +1},      // two legs
      {{0.04f, 0.00f, -0.02f}, {0.05f, 0.22f, 0.05f}, leg, -1},
  };
  d.chance_drops = {{{ItemId::FEATHER, 2}, 0.8f}}; // for fletching arrows
  // Seeds: tilling grass turns them up, and wheat gives them back.
  d.animal = AnimalDef{{ItemId::WHEAT_SEEDS}, {ItemId::EGG, 1},
                       {BiomeType::PLAINS, BiomeType::TROPICAL, BiomeType::BAMBOO_FOREST},
                       {BlockType::GRASS, BlockType::SAND}};
  return d;
}

EntityTypeDef makePig() {
  const glm::vec3 pink{0.95f, 0.66f, 0.68f}, dark{0.84f, 0.52f, 0.56f},
      snout{0.98f, 0.78f, 0.78f}, nostril{0.45f, 0.22f, 0.25f};
  EntityTypeDef d{"Pig", 0.4f, 0.9f, /*max_health=*/8, 0, 1.6f, {}, makeGrazer, {{ItemId::RAW_MEAT, 2}}, {}};
  d.model = {
      {{-0.32f, 0.28f, -0.44f}, {0.64f, 0.46f, 0.88f}, pink},          // body
      {{-0.24f, 0.36f, -0.74f}, {0.48f, 0.42f, 0.32f}, pink},          // head
      {{-0.12f, 0.42f, -0.80f}, {0.24f, 0.15f, 0.06f}, snout},
      {{-0.08f, 0.47f, -0.805f}, {0.05f, 0.05f, 0.01f}, nostril},
      {{0.03f, 0.47f, -0.805f}, {0.05f, 0.05f, 0.01f}, nostril},
      {{-0.17f, 0.63f, -0.745f}, {0.06f, 0.06f, 0.01f}, kEyeBlack},    // eyes
      {{0.11f, 0.63f, -0.745f}, {0.06f, 0.06f, 0.01f}, kEyeBlack},
      {{-0.25f, 0.72f, -0.78f}, {0.13f, 0.05f, 0.14f}, dark},          // floppy ears
      {{0.12f, 0.72f, -0.78f}, {0.13f, 0.05f, 0.14f}, dark},
      {{-0.03f, 0.56f, 0.44f}, {0.06f, 0.12f, 0.06f}, dark, 0, false, true}, // curly tail
  };
  addLegs(d.model, 0.30f, -0.38f, 0.38f, {0.16f, 0.28f, 0.16f}, dark);
  d.animal = AnimalDef{{ItemId::CARROT}, {itemForBlock(BlockType::BROWN_MUSHROOM), 1},
                       {BiomeType::PLAINS, BiomeType::FOREST, BiomeType::SWAMP},
                       {BlockType::GRASS}}; // the farmyard, the woods and the mud
  d.animal->other_products = {itemForBlock(BlockType::RED_MUSHROOM)}; // it digs one up
  return d;
}

EntityTypeDef makeCow() {
  const glm::vec3 white{0.96f, 0.95f, 0.92f}, black{0.12f, 0.11f, 0.11f},
      muzzle{0.95f, 0.70f, 0.70f}, nostril{0.45f, 0.24f, 0.26f}, horn{0.92f, 0.88f, 0.74f},
      udder{0.97f, 0.68f, 0.72f};
  EntityTypeDef d{"Cow", 0.4f, 1.3f, /*max_health=*/10, 0, 1.5f, {}, makeGrazer, {{ItemId::RAW_MEAT, 3}}, {}};
  d.model = {
      {{-0.36f, 0.55f, -0.50f}, {0.72f, 0.56f, 1.00f}, white},         // body
      {{0.36f, 0.70f, -0.30f}, {0.02f, 0.30f, 0.34f}, black},          // patches
      {{-0.38f, 0.70f, -0.32f}, {0.02f, 0.32f, 0.34f}, black},
      {{-0.38f, 0.60f, 0.20f}, {0.02f, 0.24f, 0.22f}, black},
      {{0.36f, 0.62f, 0.22f}, {0.02f, 0.22f, 0.20f}, black},
      {{-0.20f, 1.11f, -0.40f}, {0.34f, 0.02f, 0.36f}, black},
      {{-0.12f, 0.45f, 0.08f}, {0.24f, 0.10f, 0.20f}, udder},          // udder
      {{-0.24f, 0.80f, -0.82f}, {0.48f, 0.42f, 0.34f}, white},         // head
      {{-0.235f, 0.98f, -0.825f}, {0.20f, 0.22f, 0.02f}, black},       // head patch
      {{-0.16f, 0.80f, -0.90f}, {0.32f, 0.18f, 0.08f}, muzzle},
      {{-0.11f, 0.89f, -0.905f}, {0.06f, 0.05f, 0.01f}, nostril},
      {{0.05f, 0.89f, -0.905f}, {0.06f, 0.05f, 0.01f}, nostril},
      {{0.10f, 1.06f, -0.825f}, {0.07f, 0.07f, 0.01f}, kEyeBlack},     // eyes
      {{-0.17f, 1.06f, -0.825f}, {0.07f, 0.07f, 0.01f}, kEyeBlack},
      {{-0.32f, 1.14f, -0.66f}, {0.10f, 0.06f, 0.08f}, white},         // ears
      {{0.22f, 1.14f, -0.66f}, {0.10f, 0.06f, 0.08f}, white},
      {{-0.22f, 1.22f, -0.70f}, {0.06f, 0.10f, 0.06f}, horn},          // horns
      {{0.16f, 1.22f, -0.70f}, {0.06f, 0.10f, 0.06f}, horn},
      {{-0.03f, 0.62f, 0.50f}, {0.06f, 0.46f, 0.05f}, white, 0, false, true}, // tail
      {{-0.045f, 0.56f, 0.495f}, {0.09f, 0.12f, 0.06f}, black},        // its tuft
  };
  addLegs(d.model, 0.34f, -0.44f, 0.46f, {0.18f, 0.55f, 0.18f}, white);
  addSocks(d.model, 0.34f, -0.44f, 0.46f, {0.18f, 0.55f, 0.18f}, 0.10f, black); // hooves
  // Wheat: farm it from seeds that tilling grass turns up.
  d.animal = AnimalDef{{ItemId::WHEAT}, {ItemId::MILK, 1},
                       {BiomeType::PLAINS, BiomeType::CHERRY}, {BlockType::GRASS}};
  return d;
}

// ─── Wild animals that fight ───────────────────────────────────────────

std::unique_ptr<Brain> makeBearBrain() {
  return std::make_unique<WildBrain>(8.0f, 20.0f);
}

EntityTypeDef makeGrizzlyBear() {
  const glm::vec3 fur{0.45f, 0.29f, 0.16f}, dark{0.33f, 0.21f, 0.11f},
      tip{0.62f, 0.48f, 0.32f}, muzzle{0.70f, 0.55f, 0.38f}, nose{0.10f, 0.08f, 0.07f},
      claw{0.90f, 0.86f, 0.74f};
  EntityTypeDef d{"Grizzly Bear", 0.55f, 1.3f, /*max_health=*/20, 0, 1.6f, {}, makeBearBrain,
                  {{ItemId::RAW_MEAT, 4}}, {}};
  d.model = {
      {{-0.50f, 0.45f, -0.70f}, {1.00f, 0.75f, 1.40f}, fur},           // body
      {{-0.36f, 1.18f, -0.62f}, {0.72f, 0.14f, 0.50f}, tip},           // the grizzled hump
      {{-0.30f, 0.62f, -1.12f}, {0.60f, 0.54f, 0.46f}, fur},           // head
      {{-0.16f, 0.64f, -1.30f}, {0.32f, 0.24f, 0.20f}, muzzle},
      {{-0.07f, 0.78f, -1.315f}, {0.14f, 0.08f, 0.02f}, nose},
      {{-0.20f, 0.96f, -1.125f}, {0.08f, 0.07f, 0.01f}, kEyeBlack},    // eyes
      {{0.12f, 0.96f, -1.125f}, {0.08f, 0.07f, 0.01f}, kEyeBlack},
      {{-0.31f, 1.14f, -0.98f}, {0.15f, 0.13f, 0.08f}, dark},          // round ears
      {{0.16f, 1.14f, -0.98f}, {0.15f, 0.13f, 0.08f}, dark},
      {{-0.08f, 0.80f, 0.68f}, {0.16f, 0.14f, 0.08f}, dark},           // stubby tail
  };
  addLegs(d.model, 0.48f, -0.66f, 0.66f, {0.28f, 0.48f, 0.30f}, dark);
  addSocks(d.model, 0.48f, -0.66f, 0.66f, {0.28f, 0.48f, 0.30f}, 0.05f, claw); // claws
  // Berries calm it; it gives nothing back.
  d.animal = AnimalDef{{ItemId::BERRIES}, {}, {BiomeType::MOUNTAIN, BiomeType::TAIGA},
                       {BlockType::GRASS, BlockType::SNOW, BlockType::SNOW_DIRT}};
  d.aggressive = AggressiveDef{/*damage=*/3, /*notice=*/8.0f, /*give_up=*/20.0f};
  return d;
}

// ─── Mounts ────────────────────────────────────────────────────────────

std::unique_ptr<Brain> makeMountBrain() { return std::make_unique<MountBrain>(); }

EntityTypeDef makeHorse() {
  const glm::vec3 coat{0.55f, 0.36f, 0.22f}, mane{0.20f, 0.13f, 0.09f},
      blaze{0.95f, 0.93f, 0.88f}, hoof{0.22f, 0.18f, 0.15f}, leather{0.42f, 0.24f, 0.12f},
      nostril{0.15f, 0.10f, 0.08f};
  EntityTypeDef d{"Horse", 0.5f, 1.6f, /*max_health=*/12, 0, 2.0f, {}, makeMountBrain,
                  {{ItemId::RAW_MEAT, 3}}, {}};
  d.model = {
      {{-0.32f, 0.80f, -0.62f}, {0.64f, 0.56f, 1.24f}, coat},          // body
      {{-0.15f, 1.10f, -0.92f}, {0.30f, 0.62f, 0.34f}, coat},          // neck
      {{-0.16f, 1.48f, -1.30f}, {0.32f, 0.30f, 0.52f}, coat},          // head
      {{-0.12f, 1.40f, -1.32f}, {0.24f, 0.10f, 0.30f}, coat},          // muzzle
      {{-0.04f, 1.56f, -1.305f}, {0.08f, 0.20f, 0.02f}, blaze},        // white blaze
      {{-0.10f, 1.43f, -1.325f}, {0.05f, 0.05f, 0.01f}, nostril},
      {{0.05f, 1.43f, -1.325f}, {0.05f, 0.05f, 0.01f}, nostril},
      {{-0.165f, 1.64f, -1.12f}, {0.01f, 0.07f, 0.07f}, kEyeBlack},    // eyes, on the sides
      {{0.155f, 1.64f, -1.12f}, {0.01f, 0.07f, 0.07f}, kEyeBlack},
      {{-0.14f, 1.78f, -0.94f}, {0.08f, 0.14f, 0.06f}, coat},          // ears
      {{0.06f, 1.78f, -0.94f}, {0.08f, 0.14f, 0.06f}, coat},
      {{-0.05f, 1.08f, -0.62f}, {0.10f, 0.74f, 0.36f}, mane},          // mane, down the neck
      {{-0.05f, 1.64f, -0.92f}, {0.10f, 0.14f, 0.20f}, mane},          // forelock
      {{-0.06f, 0.62f, 0.60f}, {0.12f, 0.70f, 0.10f}, mane, 0, false, true}, // tail
      // Tamed: a saddle (brown leather) on a blanket in its colour.
      {{-0.34f, 1.30f, -0.30f}, {0.68f, 0.04f, 0.56f}, coat, 0, false, false, true},
      {{-0.22f, 1.34f, -0.22f}, {0.44f, 0.08f, 0.40f}, leather, 0, false, false, false, true},
      {{-0.22f, 1.34f, 0.12f}, {0.44f, 0.16f, 0.06f}, leather, 0, false, false, false, true},
  };
  addLegs(d.model, 0.30f, -0.58f, 0.58f, {0.16f, 0.80f, 0.16f}, coat);
  addSocks(d.model, 0.30f, -0.58f, 0.58f, {0.16f, 0.80f, 0.16f}, 0.10f, hoof);
  d.animal = AnimalDef{{ItemId::WHEAT, ItemId::CARROT}, {},
                       {BiomeType::PLAINS, BiomeType::SAVANNA},
                       {BlockType::GRASS, BlockType::DRY_GRASS}, /*tame_treats=*/5};
  d.mount = MountDef{kHorseGallop, kHorseJumpHeight, 1.05f, 1, kHorseSeatHeight,
                     {-kHorseSeatBack, 0.0f}};
  return d;
}

EntityTypeDef makeCamel() {
  const glm::vec3 coat{0.80f, 0.64f, 0.40f}, dark{0.62f, 0.47f, 0.28f},
      pad{0.45f, 0.34f, 0.22f}, leather{0.42f, 0.24f, 0.12f}, nostril{0.25f, 0.18f, 0.12f};
  EntityTypeDef d{"Camel", 0.55f, 2.0f, /*max_health=*/14, 0, 1.6f, {}, makeMountBrain,
                  {{ItemId::RAW_MEAT, 3}}, {}};
  d.model = {
      {{-0.40f, 1.00f, -0.70f}, {0.80f, 0.60f, 1.40f}, coat},          // body
      {{-0.28f, 1.58f, -0.45f}, {0.56f, 0.34f, 0.40f}, coat},          // front hump
      {{-0.28f, 1.58f, 0.15f}, {0.56f, 0.34f, 0.40f}, coat},           // back hump
      {{-0.13f, 0.95f, -1.08f}, {0.26f, 0.52f, 0.40f}, coat},          // neck, low...
      {{-0.12f, 1.40f, -1.22f}, {0.24f, 0.50f, 0.26f}, coat},          // ...and rising
      {{-0.15f, 1.80f, -1.52f}, {0.30f, 0.28f, 0.50f}, coat},          // head
      {{-0.08f, 1.86f, -1.525f}, {0.04f, 0.04f, 0.01f}, nostril},
      {{0.04f, 1.86f, -1.525f}, {0.04f, 0.04f, 0.01f}, nostril},
      {{-0.155f, 1.98f, -1.30f}, {0.01f, 0.06f, 0.07f}, kEyeBlack},    // eyes
      {{0.145f, 1.98f, -1.30f}, {0.01f, 0.06f, 0.07f}, kEyeBlack},
      {{-0.16f, 2.06f, -1.12f}, {0.07f, 0.08f, 0.05f}, dark},          // little ears
      {{0.09f, 2.06f, -1.12f}, {0.07f, 0.08f, 0.05f}, dark},
      {{-0.04f, 0.90f, 0.70f}, {0.08f, 0.50f, 0.06f}, dark, 0, false, true}, // tail
      // Tamed: a blanket in its colour between the humps, and a pad on each.
      {{-0.42f, 1.58f, -0.06f}, {0.84f, 0.06f, 0.22f}, coat, 0, false, false, true},
      {{-0.20f, 1.92f, -0.38f}, {0.40f, 0.05f, 0.26f}, leather, 0, false, false, false, true},
      {{-0.20f, 1.92f, 0.22f}, {0.40f, 0.05f, 0.26f}, leather, 0, false, false, false, true},
  };
  addLegs(d.model, 0.36f, -0.62f, 0.62f, {0.18f, 1.00f, 0.18f}, coat);
  addSocks(d.model, 0.36f, -0.62f, 0.62f, {0.18f, 1.00f, 0.18f}, 0.08f, pad);
  d.animal = AnimalDef{{itemForBlock(BlockType::CACTUS)}, {},
                       {BiomeType::DESERT, BiomeType::SAVANNA},
                       {BlockType::SAND, BlockType::DRY_GRASS}, /*tame_treats=*/5};
  // The driver on the front hump, a passenger on the back one.
  d.mount = MountDef{kCamelGallop, kCamelJumpHeight, 1.05f, 2, kCamelSeatHeight, {0.25f, -0.35f}};
  return d;
}

// ─── More wild animals ─────────────────────────────────────────────────

EntityTypeDef makeGiraffe() {
  const glm::vec3 coat{0.94f, 0.78f, 0.42f}, patch{0.62f, 0.38f, 0.17f},
      pale{0.98f, 0.92f, 0.76f}, hoof{0.30f, 0.22f, 0.16f};
  EntityTypeDef d{"Giraffe", 0.45f, 2.9f, /*max_health=*/14, 0, 1.6f, {}, makeGrazer,
                  {{ItemId::RAW_MEAT, 3}}, {}};
  d.model = {
      {{-0.30f, 1.30f, -0.55f}, {0.60f, 0.60f, 1.10f}, coat},          // body
      {{-0.12f, 1.75f, -0.66f}, {0.24f, 0.95f, 0.26f}, coat},          // the long neck
      {{-0.14f, 2.58f, -1.00f}, {0.28f, 0.26f, 0.48f}, coat},          // head
      {{-0.11f, 2.56f, -1.10f}, {0.22f, 0.18f, 0.14f}, pale},          // muzzle
      {{-0.10f, 2.84f, -0.74f}, {0.05f, 0.14f, 0.05f}, patch},         // ossicones
      {{0.05f, 2.84f, -0.74f}, {0.05f, 0.14f, 0.05f}, patch},
      {{-0.145f, 2.72f, -0.92f}, {0.01f, 0.06f, 0.07f}, kEyeBlack},    // eyes
      {{0.135f, 2.72f, -0.92f}, {0.01f, 0.06f, 0.07f}, kEyeBlack},
      {{-0.22f, 2.74f, -0.66f}, {0.08f, 0.05f, 0.10f}, coat},          // ears
      {{0.14f, 2.74f, -0.66f}, {0.08f, 0.05f, 0.10f}, coat},
      {{-0.03f, 1.85f, -0.41f}, {0.06f, 0.80f, 0.05f}, patch},         // mane
      {{-0.03f, 1.40f, 0.55f}, {0.06f, 0.50f, 0.05f}, patch, 0, false, true}, // tail
  };
  // Patches on both flanks and up the neck.
  for (float side : {-1.0f, 1.0f}) {
    const float x = side < 0 ? -0.305f : 0.295f;
    for (glm::vec2 p : {glm::vec2(1.45f, -0.40f), glm::vec2(1.60f, -0.05f), glm::vec2(1.42f, 0.25f),
                        glm::vec2(1.68f, 0.30f)})
      d.model.push_back({{x, p.x, p.y}, {0.01f, 0.14f, 0.16f}, patch});
    const float nx = side < 0 ? -0.125f : 0.115f;
    for (float y : {1.95f, 2.25f})
      d.model.push_back({{nx, y, -0.58f}, {0.01f, 0.14f, 0.12f}, patch});
  }
  addLegs(d.model, 0.28f, -0.50f, 0.50f, {0.13f, 1.30f, 0.13f}, coat);
  addSocks(d.model, 0.28f, -0.50f, 0.50f, {0.13f, 1.30f, 0.13f}, 0.10f, hoof);
  // Any leaves; fed, just a heart.
  d.animal = AnimalDef{{itemForBlock(BlockType::OAK_LEAF), itemForBlock(BlockType::PINE_LEAF),
                        itemForBlock(BlockType::PALM_LEAF), itemForBlock(BlockType::CHERRY_LEAF),
                        itemForBlock(BlockType::ACACIA_LEAF)},
                       {}, {BiomeType::SAVANNA}, {BlockType::DRY_GRASS, BlockType::GRASS}};
  return d;
}

std::unique_ptr<Brain> makePandaBrain() {
  return std::make_unique<WildBrain>(5.0f, 20.0f);
}

EntityTypeDef makePanda() {
  const glm::vec3 white{0.95f, 0.95f, 0.93f}, black{0.12f, 0.12f, 0.13f};
  EntityTypeDef d{"Panda", 0.5f, 1.2f, /*max_health=*/16, 0, 1.2f, {}, makePandaBrain,
                  {{ItemId::RAW_MEAT, 3}}, {}};
  d.model = {
      {{-0.45f, 0.40f, -0.65f}, {0.90f, 0.70f, 1.30f}, white},         // body
      {{-0.46f, 0.55f, -0.38f}, {0.92f, 0.56f, 0.28f}, black},         // the black band
      {{-0.30f, 0.55f, -1.05f}, {0.60f, 0.55f, 0.45f}, white},         // head
      {{-0.22f, 0.78f, -1.055f}, {0.15f, 0.14f, 0.01f}, black},        // eye patches
      {{0.07f, 0.78f, -1.055f}, {0.15f, 0.14f, 0.01f}, black},
      {{-0.17f, 0.84f, -1.06f}, {0.05f, 0.05f, 0.01f}, {1, 1, 1}},     // eyes in them
      {{0.12f, 0.84f, -1.06f}, {0.05f, 0.05f, 0.01f}, {1, 1, 1}},
      {{-0.07f, 0.64f, -1.065f}, {0.14f, 0.08f, 0.02f}, black},        // nose
      {{-0.34f, 1.05f, -0.92f}, {0.16f, 0.14f, 0.08f}, black},         // ears
      {{0.18f, 1.05f, -0.92f}, {0.16f, 0.14f, 0.08f}, black},
      {{-0.08f, 0.82f, 0.65f}, {0.16f, 0.14f, 0.06f}, white},          // stubby tail
  };
  addLegs(d.model, 0.42f, -0.60f, 0.60f, {0.26f, 0.42f, 0.28f}, black);
  // Cherry leaves calm it; it gives nothing back.
  d.animal = AnimalDef{{itemForBlock(BlockType::BAMBOO)}, {}, {BiomeType::BAMBOO_FOREST},
                       {BlockType::GRASS}};
  d.aggressive = AggressiveDef{/*damage=*/2, /*notice=*/5.0f, /*give_up=*/20.0f};
  return d;
}

std::unique_ptr<Brain> makeSharkBrain() {
  return std::make_unique<SharkBrain>(12.0f, 20.0f);
}

EntityTypeDef makeShark() {
  const glm::vec3 back{0.30f, 0.38f, 0.46f}, side{0.50f, 0.58f, 0.65f},
      belly{0.92f, 0.93f, 0.92f}, fin{0.36f, 0.44f, 0.52f}, gill{0.20f, 0.25f, 0.30f},
      mouth{0.45f, 0.14f, 0.17f}, tooth{0.98f, 0.97f, 0.93f};
  EntityTypeDef d{"Shark", 0.5f, 0.8f, /*max_health=*/16, 0, 2.0f, {}, makeSharkBrain,
                  {{ItemId::RAW_MEAT, 3}}, {}};
  auto &m = d.model;
  // One length of body, z0..z1 and `half` either side: a dark back over grey
  // flanks over a white belly, so it reads from below and from the side.
  auto section = [&](float z0, float z1, float half, float y0, float belly_top,
                     float back_bottom, float y1) {
    if (belly_top > y0) m.push_back({{-half, y0, z0}, {2 * half, belly_top - y0, z1 - z0}, belly});
    m.push_back({{-half, belly_top, z0}, {2 * half, back_bottom - belly_top, z1 - z0}, side});
    m.push_back({{-half, back_bottom, z0}, {2 * half, y1 - back_bottom, z1 - z0}, back});
  };
  // Both sides of a part on the flank: `x` is the side away from the middle.
  auto pair = [&](float x0, float x1, float y0, float y1, float z0, float z1, glm::vec3 c) {
    m.push_back({{x0, y0, z0}, {x1 - x0, y1 - y0, z1 - z0}, c});
    m.push_back({{-x1, y0, z0}, {x1 - x0, y1 - y0, z1 - z0}, c});
  };

  // Body, nose to tail, tapering at both ends.
  section(-1.40f, -1.28f, 0.12f, 0.30f, 0.30f, 0.42f, 0.50f); // pointed snout
  section(-1.28f, -1.05f, 0.20f, 0.22f, 0.30f, 0.46f, 0.54f);
  section(-1.05f, -0.65f, 0.26f, 0.14f, 0.26f, 0.48f, 0.60f); // head
  section(-0.65f, 0.30f, 0.30f, 0.10f, 0.24f, 0.50f, 0.66f);  // middle
  section(0.30f, 0.75f, 0.22f, 0.18f, 0.28f, 0.46f, 0.56f);   // toward the tail

  // The mouth under the snout, a row of teeth along the top and bottom.
  m.push_back({{-0.20f, 0.14f, -1.12f}, {0.40f, 0.08f, 0.08f}, mouth});
  for (float x : {-0.17f, -0.08f, 0.01f, 0.10f})
    m.push_back({{x, 0.18f, -1.13f}, {0.06f, 0.04f, 0.01f}, tooth});
  for (float x : {-0.125f, -0.035f, 0.055f})
    m.push_back({{x, 0.14f, -1.13f}, {0.06f, 0.03f, 0.01f}, tooth});

  pair(0.26f, 0.27f, 0.42f, 0.49f, -1.00f, -0.92f, kEyeBlack); // eyes
  for (float z : {-0.60f, -0.52f, -0.44f})                     // gill slits
    pair(0.30f, 0.31f, 0.28f, 0.48f, z, z + 0.03f, gill);

  // The dorsal fin, swept back in steps, and a little one behind it.
  m.push_back({{-0.04f, 0.66f, -0.30f}, {0.08f, 0.12f, 0.40f}, fin});
  m.push_back({{-0.04f, 0.78f, -0.20f}, {0.08f, 0.14f, 0.30f}, fin});
  m.push_back({{-0.035f, 0.92f, -0.08f}, {0.07f, 0.14f, 0.18f}, fin});
  m.push_back({{-0.03f, 1.06f, 0.02f}, {0.06f, 0.08f, 0.12f}, fin});
  m.push_back({{-0.03f, 0.56f, 0.50f}, {0.06f, 0.10f, 0.14f}, fin});

  // Side fins, reaching out and back, and the small ones under the tail.
  pair(0.30f, 0.50f, 0.14f, 0.18f, -0.50f, -0.20f, fin);
  pair(0.50f, 0.66f, 0.10f, 0.14f, -0.38f, -0.16f, fin);
  pair(0.66f, 0.76f, 0.07f, 0.10f, -0.26f, -0.14f, fin);
  pair(0.22f, 0.32f, 0.18f, 0.21f, 0.36f, 0.50f, fin);
  m.push_back({{-0.03f, 0.10f, 0.58f}, {0.06f, 0.08f, 0.12f}, fin});

  // The tail, swept side to side from where it leaves the body: a narrow
  // stalk, then a tall upper lobe raked back over a shorter lower one.
  auto tail = [&](glm::vec3 offset, glm::vec3 size, glm::vec3 c) {
    ModelBox b{offset, size, c};
    b.wag = true;
    b.sweep_z = 0.75f;
    m.push_back(b);
  };
  tail({-0.12f, 0.26f, 0.75f}, {0.24f, 0.10f, 0.30f}, side);
  tail({-0.12f, 0.36f, 0.75f}, {0.24f, 0.10f, 0.30f}, back);
  tail({-0.04f, 0.40f, 1.00f}, {0.08f, 0.40f, 0.20f}, fin);
  tail({-0.035f, 0.70f, 1.15f}, {0.07f, 0.25f, 0.20f}, fin);
  tail({-0.03f, 0.95f, 1.28f}, {0.06f, 0.10f, 0.12f}, fin);
  tail({-0.04f, 0.10f, 1.00f}, {0.08f, 0.30f, 0.18f}, fin);
  // Any raw fish calms it; it gives nothing back. It's put in the sea by
  // its own spawn rule, so `ground` is unused.
  d.animal = AnimalDef{{ItemId::RAW_PEBBLEFISH, ItemId::RAW_SUNFIN, ItemId::RAW_GLOWFIN}, {},
                       {BiomeType::OCEAN}, {BlockType::WATER}};
  d.aggressive = AggressiveDef{/*damage=*/3, /*notice=*/12.0f, /*give_up=*/20.0f, "bitten"};
  d.swims = true;
  return d;
}

// ─── Pets ──────────────────────────────────────────────────────────────
// Strays wander until tamed; then they follow their owner (PetBrain). The
// collar box only shows once a pet has an owner.

EntityTypeDef makePuppy() {
  const glm::vec3 coat{0.85f, 0.62f, 0.32f}, ear{0.55f, 0.36f, 0.18f},
      paw{0.96f, 0.93f, 0.86f}, tongue{0.95f, 0.50f, 0.58f};
  EntityTypeDef d{"Puppy", 0.3f, 0.7f, 0, 0, 3.0f, {}, makePet, {}, {}};
  d.model = {
      {{-0.20f, 0.28f, -0.25f}, {0.40f, 0.26f, 0.55f}, coat},          // body
      {{-0.17f, 0.40f, -0.52f}, {0.34f, 0.30f, 0.30f}, coat},          // head
      {{-0.08f, 0.42f, -0.62f}, {0.16f, 0.12f, 0.10f}, coat},          // snout
      {{-0.04f, 0.50f, -0.63f}, {0.08f, 0.05f, 0.02f}, kEyeBlack},     // nose
      {{-0.21f, 0.46f, -0.44f}, {0.05f, 0.22f, 0.12f}, ear},           // floppy ears
      {{0.16f, 0.46f, -0.44f}, {0.05f, 0.22f, 0.12f}, ear},
      {{-0.11f, 0.60f, -0.53f}, {0.05f, 0.05f, 0.02f}, kEyeBlack},     // eyes
      {{0.06f, 0.60f, -0.53f}, {0.05f, 0.05f, 0.02f}, kEyeBlack},
      {{-0.03f, 0.38f, -0.60f}, {0.06f, 0.05f, 0.05f}, tongue},
      {{-0.04f, 0.46f, 0.30f}, {0.08f, 0.08f, 0.22f}, coat, 0, false, true}, // tail
  };
  addCollar(d.model, 0.215f, 0.36f, 0.13f, -0.27f, 0.07f, 0.05f);
  addLegs(d.model, 0.2f, -0.22f, 0.28f, {0.12f, 0.28f, 0.12f}, coat);
  addSocks(d.model, 0.2f, -0.22f, 0.28f, {0.12f, 0.28f, 0.12f}, 0.09f, paw);
  d.sit_drop = 0.26f;
  d.animal = AnimalDef{{ItemId::BERRIES, ItemId::STRAWBERRY, ItemId::BREAD},
                       {},
                       {BiomeType::PLAINS, BiomeType::MOUNTAIN, BiomeType::TAIGA},
                       {BlockType::GRASS, BlockType::SNOW, BlockType::SNOW_DIRT},
                       /*tame_treats=*/3};
  return d;
}

EntityTypeDef makeKitten() {
  const glm::vec3 coat{0.80f, 0.56f, 0.34f}, stripe{0.52f, 0.36f, 0.24f},
      eye{0.45f, 0.80f, 0.30f}, pink{0.95f, 0.62f, 0.68f};
  EntityTypeDef d{"Kitten", 0.25f, 0.55f, 0, 0, 3.0f, {}, makePet, {}, {}};
  d.model = {
      {{-0.15f, 0.22f, -0.20f}, {0.30f, 0.20f, 0.44f}, coat},          // body
      {{-0.155f, 0.34f, -0.06f}, {0.31f, 0.09f, 0.05f}, stripe},       // stripes
      {{-0.155f, 0.34f, 0.08f}, {0.31f, 0.09f, 0.05f}, stripe},
      {{-0.14f, 0.30f, -0.42f}, {0.28f, 0.24f, 0.24f}, coat},          // head
      {{-0.12f, 0.54f, -0.34f}, {0.07f, 0.08f, 0.05f}, coat},          // pointy ears
      {{0.05f, 0.54f, -0.34f}, {0.07f, 0.08f, 0.05f}, coat},
      {{-0.09f, 0.44f, -0.43f}, {0.05f, 0.05f, 0.02f}, eye},           // eyes
      {{0.04f, 0.44f, -0.43f}, {0.05f, 0.05f, 0.02f}, eye},
      {{-0.025f, 0.38f, -0.43f}, {0.05f, 0.03f, 0.02f}, pink},         // nose
      {{-0.03f, 0.36f, 0.20f}, {0.06f, 0.34f, 0.06f}, stripe, 0, false, true}, // upright tail
  };
  addCollar(d.model, 0.165f, 0.26f, 0.11f, -0.23f, 0.07f, 0.04f);
  addLegs(d.model, 0.15f, -0.18f, 0.22f, {0.09f, 0.22f, 0.09f}, coat);
  d.sit_drop = 0.2f;
  d.animal = AnimalDef{{ItemId::RAW_PEBBLEFISH, ItemId::RAW_SUNFIN, ItemId::RAW_GLOWFIN},
                       {},
                       {BiomeType::PLAINS, BiomeType::CHERRY, BiomeType::DESERT,
                        BiomeType::FOREST, BiomeType::SAVANNA},
                       {BlockType::GRASS, BlockType::SAND, BlockType::DRY_GRASS},
                       /*tame_treats=*/3};
  return d;
}

// ─── Enemies ───────────────────────────────────────────────────────────
// Spooky but cute. Eyes glow so they read in the dark.

ItemStack glowstone(uint16_t n) { return {itemForBlock(BlockType::GLOWSTONE), n}; }
const ChanceDrop kSometimesCoal{{ItemId::COAL, 1}, 0.5f};

EntityTypeDef makeGloomling() {
  const glm::vec3 shadow{0.20f, 0.13f, 0.30f}, wisp{0.30f, 0.20f, 0.42f},
      eye{1.00f, 0.88f, 0.35f};
  EntityTypeDef d{"Gloomling", 0.3f, 0.6f, 6, 0, 3.0f, {}, makeHoppingChaser,
                  {glowstone(1)}, std::nullopt};
  d.model = {
      {{-0.30f, 0.00f, -0.30f}, {0.60f, 0.48f, 0.60f}, shadow},           // blob
      {{-0.22f, 0.48f, -0.22f}, {0.44f, 0.10f, 0.44f}, wisp},             // crown
      {{-0.08f, 0.58f, -0.06f}, {0.14f, 0.10f, 0.14f}, wisp},             // wisp tip
      {{-0.18f, 0.26f, -0.31f}, {0.12f, 0.12f, 0.02f}, eye, 0, true},     // eyes
      {{0.06f, 0.26f, -0.31f}, {0.12f, 0.12f, 0.02f}, eye, 0, true},
      {{-0.09f, 0.13f, -0.31f}, {0.18f, 0.03f, 0.02f}, wisp * 1.6f},      // mouth
      {{-0.04f, 0.68f, -0.02f}, {0.07f, 0.10f, 0.07f}, wisp},             // taller wisp
  };
  // A jagged hem all round.
  for (float at : {-0.30f, -0.06f, 0.18f}) {
    const float tall = at == -0.06f ? 0.07f : 0.13f;
    d.model.push_back({{at, 0.0f, -0.32f}, {0.12f, tall, 0.02f}, shadow});
    d.model.push_back({{at, 0.0f, 0.30f}, {0.12f, tall, 0.02f}, shadow});
    d.model.push_back({{-0.32f, 0.0f, at}, {0.02f, tall, 0.12f}, shadow});
    d.model.push_back({{0.30f, 0.0f, at}, {0.02f, tall, 0.12f}, shadow});
  }
  d.chance_drops = {kSometimesCoal};
  d.enemy = EnemyDef{/*damage=*/1, /*surface=*/true, /*vanish_at_dawn=*/true, {}};
  return d;
}

EntityTypeDef makeThornCrawler() {
  const glm::vec3 shell{0.30f, 0.38f, 0.16f}, thorn{0.52f, 0.36f, 0.20f},
      leg{0.36f, 0.40f, 0.20f}, eye{1.00f, 0.45f, 0.20f}, back{0.46f, 0.52f, 0.24f},
      mouth{0.10f, 0.08f, 0.05f}, fang{0.92f, 0.88f, 0.72f};
  EntityTypeDef d{"Thorn Crawler", 0.35f, 0.5f, 4, 0, 4.2f, {}, makeChaser,
                  {glowstone(1)}, std::nullopt};
  d.model = {
      {{-0.33f, 0.14f, -0.30f}, {0.66f, 0.24f, 0.70f}, shell},            // body
      {{-0.18f, 0.38f, -0.30f}, {0.36f, 0.01f, 0.70f}, back},             // back band
      {{-0.10f, 0.15f, -0.46f}, {0.20f, 0.03f, 0.02f}, mouth},
      {{-0.09f, 0.12f, -0.46f}, {0.04f, 0.04f, 0.02f}, fang},
      {{0.05f, 0.12f, -0.46f}, {0.04f, 0.04f, 0.02f}, fang},
      {{-0.18f, 0.12f, -0.45f}, {0.36f, 0.20f, 0.16f}, shell},            // head
      {{-0.25f, 0.38f, -0.20f}, {0.06f, 0.10f, 0.06f}, thorn},            // thorns
      {{0.15f, 0.38f, -0.10f}, {0.06f, 0.10f, 0.06f}, thorn},
      {{-0.05f, 0.38f, 0.05f}, {0.06f, 0.12f, 0.06f}, thorn},
      {{-0.20f, 0.38f, 0.25f}, {0.06f, 0.08f, 0.06f}, thorn},
      {{0.18f, 0.38f, 0.28f}, {0.06f, 0.10f, 0.06f}, thorn},
      {{-0.13f, 0.22f, -0.46f}, {0.07f, 0.06f, 0.02f}, eye, 0, true},     // eyes
      {{0.06f, 0.22f, -0.46f}, {0.07f, 0.06f, 0.02f}, eye, 0, true},
  };
  addLegs(d.model, 0.35f, -0.26f, 0.36f, {0.10f, 0.16f, 0.10f}, leg);
  d.chance_drops = {kSometimesCoal};
  d.enemy = EnemyDef{/*damage=*/2, /*surface=*/true, /*vanish_at_dawn=*/true,
                     {BiomeType::PLAINS, BiomeType::MOUNTAIN, BiomeType::CHERRY,
                      BiomeType::FOREST, BiomeType::TAIGA, BiomeType::SAVANNA, BiomeType::SWAMP,
                      BiomeType::BAMBOO_FOREST}};
  return d;
}

EntityTypeDef makeCaveGrumble() {
  const glm::vec3 rock{0.45f, 0.45f, 0.48f}, dark{0.32f, 0.32f, 0.35f},
      moss{0.30f, 0.52f, 0.22f}, eye{0.45f, 0.95f, 1.00f};
  EntityTypeDef d{"Cave Grumble", 0.4f, 1.3f, 16, 0, 1.6f, {}, makeChaser,
                  {glowstone(2)}, std::nullopt};
  d.model = {
      {{-0.40f, 0.30f, -0.32f}, {0.80f, 0.80f, 0.64f}, rock},             // body
      {{-0.42f, 1.10f, -0.34f}, {0.84f, 0.14f, 0.68f}, moss},             // mossy top
      {{-0.20f, 1.24f, -0.10f}, {0.18f, 0.06f, 0.18f}, moss},
      {{-0.26f, 0.88f, -0.34f}, {0.52f, 0.08f, 0.03f}, dark},             // brow
      {{-0.22f, 0.76f, -0.34f}, {0.12f, 0.10f, 0.02f}, eye, 0, true},     // eyes
      {{0.10f, 0.76f, -0.34f}, {0.12f, 0.10f, 0.02f}, eye, 0, true},
      {{-0.18f, 0.50f, -0.34f}, {0.36f, 0.06f, 0.02f}, dark},             // mouth
      {{-0.22f, 0.60f, 0.32f}, {0.30f, 0.20f, 0.04f}, dark},              // rock lumps
      {{0.10f, 0.82f, 0.32f}, {0.18f, 0.14f, 0.04f}, rock},
      {{0.14f, 0.34f, -0.34f}, {0.16f, 0.10f, 0.02f}, dark},
      {{-0.54f, 0.40f, -0.12f}, {0.14f, 0.50f, 0.24f}, dark, -1},         // arms
      {{0.40f, 0.40f, -0.12f}, {0.14f, 0.50f, 0.24f}, dark, +1},
      {{-0.30f, 0.00f, -0.15f}, {0.24f, 0.30f, 0.30f}, dark, +1},         // legs
      {{0.06f, 0.00f, -0.15f}, {0.24f, 0.30f, 0.30f}, dark, -1},
  };
  d.chance_drops = {kSometimesCoal};
  d.enemy = EnemyDef{/*damage=*/2, /*surface=*/false, /*vanish_at_dawn=*/false, {}};
  return d;
}

// Zombies and mummies: player-sized walkers with their arms
// held out in front. Legs swing; arms are fixed.
void addWalkerBody(std::vector<ModelBox> &m, glm::vec3 skin, glm::vec3 top,
                   glm::vec3 legs, glm::vec3 eye) {
  m.push_back({{-0.25f, 1.30f, -0.25f}, {0.50f, 0.50f, 0.50f}, skin});          // head
  m.push_back({{-0.17f, 1.56f, -0.26f}, {0.10f, 0.07f, 0.02f}, eye, 0, true});  // eyes
  m.push_back({{0.07f, 1.56f, -0.26f}, {0.10f, 0.07f, 0.02f}, eye, 0, true});
  m.push_back({{-0.25f, 0.70f, -0.13f}, {0.50f, 0.60f, 0.26f}, top});           // body
  m.push_back({{-0.37f, 1.12f, -0.68f}, {0.12f, 0.16f, 0.56f}, top});           // arms out
  m.push_back({{0.25f, 1.12f, -0.68f}, {0.12f, 0.16f, 0.56f}, top});
  m.push_back({{-0.37f, 1.12f, -0.80f}, {0.12f, 0.16f, 0.12f}, skin});          // hands
  m.push_back({{0.25f, 1.12f, -0.80f}, {0.12f, 0.16f, 0.12f}, skin});
  m.push_back({{-0.23f, 0.00f, -0.11f}, {0.22f, 0.70f, 0.22f}, legs, +1});      // legs
  m.push_back({{0.01f, 0.00f, -0.11f}, {0.22f, 0.70f, 0.22f}, legs, -1});
}

EntityTypeDef makeZombie() {
  const glm::vec3 skin{0.47f, 0.62f, 0.45f}, shirt{0.26f, 0.42f, 0.66f},
      trousers{0.22f, 0.20f, 0.30f}, eye{0.75f, 1.00f, 0.65f}, hair{0.16f, 0.13f, 0.10f},
      mouth{0.14f, 0.20f, 0.13f};
  EntityTypeDef d{"Zombie", 0.3f, 1.8f, 10, 0, 2.2f, {}, makeChaser,
                  {glowstone(1)}, std::nullopt};
  addWalkerBody(d.model, skin, shirt, trousers, eye);
  d.model.push_back({{-0.10f, 0.78f, -0.14f}, {0.16f, 0.14f, 0.02f}, skin});     // torn shirt
  d.model.push_back({{0.08f, 1.04f, -0.14f}, {0.10f, 0.10f, 0.02f}, skin});
  d.model.push_back({{-0.12f, 1.38f, -0.26f}, {0.24f, 0.04f, 0.02f}, mouth});
  d.model.push_back({{-0.26f, 1.72f, -0.26f}, {0.52f, 0.10f, 0.52f}, hair});     // messy hair
  d.model.push_back({{-0.26f, 1.60f, 0.16f}, {0.52f, 0.12f, 0.10f}, hair});
  d.model.push_back({{-0.26f, 1.66f, -0.26f}, {0.14f, 0.06f, 0.02f}, hair});
  d.model.push_back({{0.14f, 1.68f, -0.26f}, {0.12f, 0.04f, 0.02f}, hair});
  d.model.push_back({{0.01f, 0.18f, -0.12f}, {0.22f, 0.12f, 0.02f}, skin, -1});  // torn trouser leg
  d.chance_drops = {kSometimesCoal, {{ItemId::CARROT, 1}, 0.25f}};
  d.enemy = EnemyDef{/*damage=*/2, /*surface=*/true, /*vanish_at_dawn=*/true,
                     {BiomeType::PLAINS, BiomeType::MOUNTAIN, BiomeType::CHERRY,
                      BiomeType::TROPICAL, BiomeType::FOREST, BiomeType::TAIGA,
                      BiomeType::TUNDRA, BiomeType::SAVANNA, BiomeType::SWAMP,
                      BiomeType::BAMBOO_FOREST}};
  return d;
}

// A skeleton: thin, pale and carrying a bow in its left hand.
EntityTypeDef makeSkeleton() {
  const glm::vec3 bone{0.88f, 0.87f, 0.80f}, shade{0.68f, 0.67f, 0.60f},
      socket{0.10f, 0.09f, 0.09f}, eye{1.00f, 0.62f, 0.20f}, wood{0.45f, 0.30f, 0.15f},
      string{0.90f, 0.90f, 0.84f};
  EntityTypeDef d{"Skeleton", 0.3f, 1.8f, 8, 0, 2.0f, {}, makeArcher,
                  {glowstone(1)}, std::nullopt};
  d.model = {
      {{-0.25f, 1.30f, -0.25f}, {0.50f, 0.50f, 0.50f}, bone},                // skull
      {{-0.17f, 1.56f, -0.26f}, {0.10f, 0.08f, 0.02f}, eye, 0, true},        // eyes
      {{0.07f, 1.56f, -0.26f}, {0.10f, 0.08f, 0.02f}, eye, 0, true},
      {{-0.12f, 1.38f, -0.26f}, {0.24f, 0.04f, 0.02f}, socket},              // teeth
      {{-0.05f, 1.46f, -0.26f}, {0.10f, 0.08f, 0.02f}, socket},              // nose
      {{-0.06f, 0.70f, -0.07f}, {0.12f, 0.60f, 0.14f}, shade},               // spine
      {{-0.22f, 1.18f, -0.13f}, {0.44f, 0.06f, 0.26f}, bone},                // ribs
      {{-0.22f, 1.04f, -0.13f}, {0.44f, 0.06f, 0.26f}, bone},
      {{-0.22f, 0.90f, -0.13f}, {0.44f, 0.06f, 0.26f}, bone},
      {{-0.20f, 0.62f, -0.10f}, {0.40f, 0.10f, 0.20f}, bone},                // hips
      {{-0.31f, 1.18f, -0.72f}, {0.08f, 0.10f, 0.62f}, bone},                // left arm, out
      {{0.23f, 1.18f, -0.46f}, {0.08f, 0.10f, 0.36f}, bone},                 // right arm, drawn
      {{-0.32f, 0.84f, -0.80f}, {0.06f, 0.66f, 0.06f}, wood},                // the bow
      {{-0.32f, 1.46f, -0.74f}, {0.06f, 0.06f, 0.10f}, wood},
      {{-0.32f, 0.80f, -0.74f}, {0.06f, 0.06f, 0.10f}, wood},
      {{-0.30f, 0.88f, -0.68f}, {0.02f, 0.58f, 0.02f}, string},
      {{-0.17f, 0.00f, -0.07f}, {0.12f, 0.70f, 0.12f}, bone, +1},            // legs
      {{0.05f, 0.00f, -0.07f}, {0.12f, 0.70f, 0.12f}, bone, -1},
  };
  d.chance_drops = {kSometimesCoal, {{ItemId::BONE, 1}, 0.75f}, {{ItemId::ARROW, 2}, 0.5f}};
  d.enemy = EnemyDef{/*damage=*/2, /*surface=*/true, /*vanish_at_dawn=*/true,
                     {BiomeType::PLAINS, BiomeType::MOUNTAIN, BiomeType::CHERRY,
                      BiomeType::FOREST, BiomeType::TAIGA, BiomeType::TUNDRA,
                      BiomeType::SAVANNA},
                     /*archer=*/true};
  return d;
}

EntityTypeDef makeMummy() {
  const glm::vec3 wrap{0.90f, 0.85f, 0.70f}, band{0.70f, 0.63f, 0.48f},
      eye{1.00f, 0.70f, 0.20f}, gap{0.20f, 0.16f, 0.12f};
  EntityTypeDef d{"Mummy", 0.3f, 1.8f, 12, 0, 1.8f, {}, makeChaser,
                  {glowstone(1)}, std::nullopt};
  addWalkerBody(d.model, wrap, wrap, wrap, eye);
  d.model.push_back({{-0.26f, 1.42f, -0.26f}, {0.52f, 0.06f, 0.52f}, band});     // wrap bands
  d.model.push_back({{-0.26f, 0.92f, -0.14f}, {0.52f, 0.06f, 0.28f}, band});
  d.model.push_back({{-0.24f, 0.30f, -0.12f}, {0.24f, 0.06f, 0.24f}, band, +1}); // one on each leg
  d.model.push_back({{0.00f, 0.30f, -0.12f}, {0.24f, 0.06f, 0.24f}, band, -1});
  d.model.push_back({{-0.24f, 1.54f, -0.255f}, {0.48f, 0.11f, 0.01f}, gap});     // gap round the eyes
  d.model.push_back({{0.10f, 0.40f, 0.13f}, {0.08f, 0.40f, 0.02f}, wrap});       // trailing strip
  d.chance_drops = {kSometimesCoal, {{ItemId::WOOL, 1}, 0.5f}};
  d.enemy = EnemyDef{/*damage=*/2, /*surface=*/true, /*vanish_at_dawn=*/true,
                     {BiomeType::DESERT}};
  return d;
}

// ─── Fish ──────────────────────────────────────────────────────────────
// Small, facing -Z, with a tail that wags while swimming. Spots are on both
// flanks; glowing ones are drawn unlit.

struct FishLook {
  glm::vec3 body, dark, fin, spot;
  bool glowing_spots = false;
};

EntityTypeDef makeFish(std::string_view name, float half_width, float height,
                       const FishLook &look, FishDef fish) {
  EntityTypeDef d{name, half_width, height, 0, 0, 1.5f, {}, makeSwimBrain, {}, {}};
  const float w = half_width * 2.0f * 0.6f, len = half_width * 2.0f * 1.4f;
  const float x0 = -w / 2, z0 = -len / 2, h = height * 0.8f, y0 = height * 0.1f;
  d.model = {
      {{x0, y0, z0}, {w, h, len}, look.body},                                      // body
      {{x0 + w * 0.1f, y0 + h, z0 + len * 0.3f}, {w * 0.8f, height * 0.12f, len * 0.35f},
       look.fin},                                                                  // top fin
      {{x0 * 0.4f, y0 + h * 0.15f, z0 + len}, {w * 0.4f, h * 0.7f, len * 0.35f}, look.fin,
       0, false, true},                                                            // tail (wags)
      {{x0 - 0.005f, y0 + h * 0.55f, z0 + len * 0.1f}, {0.03f, 0.05f, 0.05f}, kEyeBlack},
      {{-x0 - 0.025f, y0 + h * 0.55f, z0 + len * 0.1f}, {0.03f, 0.05f, 0.05f}, kEyeBlack},
  };
  const glm::vec3 belly = glm::mix(look.body, glm::vec3(1.0f), 0.5f);
  d.model.push_back({{x0 - 0.002f, y0 + h * 0.75f, z0 - 0.002f}, {w + 0.004f, h * 0.25f + 0.002f, len + 0.004f},
                     look.dark});                                                  // back
  d.model.push_back({{x0 - 0.002f, y0 - 0.002f, z0 - 0.002f}, {w + 0.004f, h * 0.2f, len + 0.004f},
                     belly});
  d.model.push_back({{-w * 0.3f, y0 + h * 0.3f, z0 - 0.006f}, {w * 0.6f, h * 0.08f, 0.01f},
                     look.dark});                                                  // mouth
  d.model.push_back({{x0 - 0.05f, y0 + h * 0.3f, z0 + len * 0.3f}, {0.05f, 0.02f, len * 0.2f},
                     look.fin});                                                   // side fins
  d.model.push_back({{-x0, y0 + h * 0.3f, z0 + len * 0.3f}, {0.05f, 0.02f, len * 0.2f}, look.fin});
  // Spots on each flank.
  for (float z : {0.35f, 0.6f})
    for (float side : {-1.0f, 1.0f}) {
      float x = side < 0 ? x0 - 0.005f : -x0 - 0.025f;
      d.model.push_back({{x, y0 + h * 0.3f, z0 + len * z}, {0.03f, h * 0.25f, len * 0.1f},
                         look.spot, 0, look.glowing_spots});
    }
  d.fish = std::move(fish);
  return d;
}

const EntityTypeDef kPebblefish = makeFish(
    "Pebblefish", 0.2f, 0.3f,
    {{0.49f, 0.59f, 0.47f}, {0.25f, 0.31f, 0.24f}, {0.67f, 0.73f, 0.59f}, {0.36f, 0.42f, 0.34f}},
    {{BiomeType::PLAINS, BiomeType::MOUNTAIN, BiomeType::CHERRY, BiomeType::DESERT,
      BiomeType::FOREST, BiomeType::TAIGA, BiomeType::TUNDRA, BiomeType::SAVANNA,
      BiomeType::SWAMP, BiomeType::BAMBOO_FOREST}, false,
     ItemId::RAW_PEBBLEFISH});
const EntityTypeDef kSunfin = makeFish(
    "Sunfin", 0.25f, 0.4f,
    {{0.96f, 0.55f, 0.16f}, {0.59f, 0.27f, 0.04f}, {1.0f, 0.84f, 0.24f}, {1.0f, 0.84f, 0.24f}},
    {{BiomeType::OCEAN, BiomeType::TROPICAL}, false, ItemId::RAW_SUNFIN});
const EntityTypeDef kGlowfin = makeFish(
    "Glowfin", 0.2f, 0.3f,
    {{0.14f, 0.24f, 0.51f}, {0.05f, 0.09f, 0.25f}, {0.20f, 0.34f, 0.62f}, {0.35f, 0.94f, 0.94f},
     true},
    {{}, true, ItemId::RAW_GLOWFIN});

// Red below, white on top. The Game moves it: no brain.
const EntityTypeDef kBobber{
    "Bobber", 0.1f, 0.2f, 0, 0, 0.0f,
    {{{-0.1f, 0.0f, -0.1f}, {0.2f, 0.1f, 0.2f}, {0.86f, 0.16f, 0.16f}},
     {{-0.1f, 0.1f, -0.1f}, {0.2f, 0.08f, 0.2f}, {0.96f, 0.96f, 0.96f}},
     {{-0.02f, 0.18f, -0.02f}, {0.04f, 0.06f, 0.04f}, {0.86f, 0.16f, 0.16f}}},
    nullptr, {}, {}};

// Shot from a bow. The Game flies it, so it has no brain or physics of its own;
// it's centred on its own position and its point is toward -Z.
const EntityTypeDef kArrow{
    "Arrow", 0.05f, 0.1f, 0, 0, 0.0f,
    {{{-0.012f, -0.012f, -0.30f}, {0.024f, 0.024f, 0.60f}, {0.62f, 0.45f, 0.27f}},   // shaft
     {{-0.02f, -0.018f, -0.37f}, {0.04f, 0.036f, 0.08f}, {0.58f, 0.60f, 0.64f}},     // head
     {{-0.045f, -0.003f, 0.20f}, {0.09f, 0.006f, 0.12f}, {0.96f, 0.95f, 0.90f}},     // fletching
     {{-0.003f, -0.045f, 0.20f}, {0.006f, 0.09f, 0.12f}, {0.96f, 0.95f, 0.90f}}},
    nullptr, {}, {}};

// A wooden hull with low sides and two seats, the bow toward -Z. Its box is
// narrower than the hull so it fits one-block canals; the Game moves it.
EntityTypeDef makeBoat() {
  const glm::vec3 wood{0.62f, 0.45f, 0.27f}, dark{0.45f, 0.31f, 0.17f}, seat{0.74f, 0.56f, 0.35f};
  EntityTypeDef d{"Boat", 0.45f, 0.6f, 0, 0, 0.0f,
                  {{{-0.5f, 0.0f, -0.8f}, {1.0f, 0.12f, 1.6f}, dark},   // bottom
                   {{-0.5f, 0.12f, -0.8f}, {0.1f, 0.38f, 1.6f}, wood},  // sides
                   {{0.4f, 0.12f, -0.8f}, {0.1f, 0.38f, 1.6f}, wood},
                   {{-0.4f, 0.12f, -0.8f}, {0.8f, 0.38f, 0.1f}, wood},  // bow
                   {{-0.4f, 0.12f, 0.7f}, {0.8f, 0.38f, 0.1f}, wood},   // stern
                   {{-0.4f, 0.2f, -0.4f}, {0.8f, 0.06f, 0.2f}, seat},   // front seat
                   {{-0.4f, 0.2f, 0.2f}, {0.8f, 0.06f, 0.2f}, seat}},   // back seat
                  nullptr, {}, {}};
  d.vehicle = true;
  return d;
}
const EntityTypeDef kBoat = makeBoat();

// Each villager looks different (npc/villager.hpp), so this has only a size.
std::unique_ptr<Brain> makeHomeBrain() { return std::make_unique<HomeBrain>(); }
const EntityTypeDef kVillager{"Villager", 0.3f, 1.8f, 0, 0, 1.2f, {}, makeHomeBrain, {}, {}};

// A whole block, drawn with the TNT tiles; it falls but has no brain, and
// the Game counts its fuse down.
const EntityTypeDef kLitTnt{"TNT", 0.49f, 0.98f, 0, 0, 0.0f, {}, nullptr, {}, {}};

const EntityTypeDef kGloomling = makeGloomling();
const EntityTypeDef kThornCrawler = makeThornCrawler();
const EntityTypeDef kCaveGrumble = makeCaveGrumble();
const EntityTypeDef kZombie = makeZombie();
const EntityTypeDef kSkeleton = makeSkeleton();
const EntityTypeDef kMummy = makeMummy();

const EntityTypeDef kWoolly = makeWoolly();
const EntityTypeDef kBunny = makeBunny();
const EntityTypeDef kShellTurtle = makeShellTurtle();
const EntityTypeDef kBlossomDeer = makeBlossomDeer();
const EntityTypeDef kPuppy = makePuppy();
const EntityTypeDef kKitten = makeKitten();
const EntityTypeDef kChicken = makeChicken();
const EntityTypeDef kPig = makePig();
const EntityTypeDef kCow = makeCow();
const EntityTypeDef kGrizzlyBear = makeGrizzlyBear();
const EntityTypeDef kHorse = makeHorse();
const EntityTypeDef kCamel = makeCamel();
const EntityTypeDef kGiraffe = makeGiraffe();
const EntityTypeDef kPanda = makePanda();
const EntityTypeDef kShark = makeShark();

// White, red, orange, yellow, green, blue, purple, pink: the beds' colours.
constexpr glm::vec3 kCollars[kCollarColours] = {
    {0.95f, 0.95f, 0.95f}, {0.85f, 0.20f, 0.20f}, {0.95f, 0.55f, 0.15f}, {0.95f, 0.85f, 0.20f},
    {0.30f, 0.70f, 0.25f}, {0.25f, 0.45f, 0.90f}, {0.60f, 0.30f, 0.80f}, {0.95f, 0.55f, 0.75f}};

} // namespace

bool isValidEntityKind(EntityKind kind) {
  switch (kind) {
    case EntityKind::DroppedItem:
    case EntityKind::TestCreature:
    case EntityKind::Woolly:
    case EntityKind::Bunny:
    case EntityKind::ShellTurtle:
    case EntityKind::BlossomDeer:
    case EntityKind::Gloomling:
    case EntityKind::ThornCrawler:
    case EntityKind::CaveGrumble:
    case EntityKind::Pebblefish:
    case EntityKind::Sunfin:
    case EntityKind::Glowfin:
    case EntityKind::Bobber:
    case EntityKind::Zombie:
    case EntityKind::Mummy:
    case EntityKind::Boat:
    case EntityKind::Puppy:
    case EntityKind::Kitten:
    case EntityKind::LitTnt:
    case EntityKind::Chicken:
    case EntityKind::Pig:
    case EntityKind::Cow:
    case EntityKind::GrizzlyBear:
    case EntityKind::Horse:
    case EntityKind::Giraffe:
    case EntityKind::Camel:
    case EntityKind::Panda:
    case EntityKind::Arrow:
    case EntityKind::Skeleton:
    case EntityKind::Villager:
    case EntityKind::Shark:        return true;
  }
  return false;
}

glm::mat4 tailWag(const ModelBox &box, float angle) {
  if (box.sweep_z >= 0.0f) {
    const glm::vec3 pivot(0.0f, 0.0f, box.sweep_z);
    return glm::translate(glm::mat4(1.0f), pivot) *
           glm::rotate(glm::mat4(1.0f), angle, glm::vec3(0, 1, 0)) *
           glm::translate(glm::mat4(1.0f), -pivot);
  }
  // A tail standing up sways from its base; one lying back, from its front edge.
  const bool upright = box.size.y > box.size.z;
  const glm::vec3 pivot =
      box.offset + (upright ? glm::vec3(box.size.x * 0.5f, 0.0f, box.size.z * 0.5f)
                            : glm::vec3(box.size.x * 0.5f, box.size.y * 0.5f, 0.0f));
  const glm::vec3 axis = upright ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
  return glm::translate(glm::mat4(1.0f), pivot) * glm::rotate(glm::mat4(1.0f), angle, axis) *
         glm::translate(glm::mat4(1.0f), -pivot);
}

const EntityTypeDef &entityType(EntityKind kind) {
  switch (kind) {
    case EntityKind::DroppedItem:  return kDroppedItem;
    case EntityKind::TestCreature: return kTestCreature;
    case EntityKind::Woolly:       return kWoolly;
    case EntityKind::Bunny:        return kBunny;
    case EntityKind::ShellTurtle:  return kShellTurtle;
    case EntityKind::BlossomDeer:  return kBlossomDeer;
    case EntityKind::Gloomling:    return kGloomling;
    case EntityKind::ThornCrawler: return kThornCrawler;
    case EntityKind::CaveGrumble:  return kCaveGrumble;
    case EntityKind::Pebblefish:   return kPebblefish;
    case EntityKind::Sunfin:       return kSunfin;
    case EntityKind::Glowfin:      return kGlowfin;
    case EntityKind::Bobber:       return kBobber;
    case EntityKind::Zombie:       return kZombie;
    case EntityKind::Mummy:        return kMummy;
    case EntityKind::Boat:         return kBoat;
    case EntityKind::Puppy:        return kPuppy;
    case EntityKind::Kitten:       return kKitten;
    case EntityKind::LitTnt:       return kLitTnt;
    case EntityKind::Chicken:      return kChicken;
    case EntityKind::Pig:          return kPig;
    case EntityKind::Cow:          return kCow;
    case EntityKind::GrizzlyBear:  return kGrizzlyBear;
    case EntityKind::Horse:        return kHorse;
    case EntityKind::Giraffe:      return kGiraffe;
    case EntityKind::Camel:        return kCamel;
    case EntityKind::Panda:        return kPanda;
    case EntityKind::Shark:        return kShark;
    case EntityKind::Arrow:        return kArrow;
    case EntityKind::Skeleton:     return kSkeleton;
    case EntityKind::Villager:     return kVillager;
  }
  return kTestCreature;
}

glm::vec3 collarColour(uint8_t collar) {
  if (collar < 1 || collar > kCollarColours) return glm::vec3(1.0f);
  return kCollars[collar - 1];
}
