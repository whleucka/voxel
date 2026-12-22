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
    // A hair below the leg's foot too, so their undersides don't fight.
    ModelBox box{{x, -0.002f, z}, sock, color, swing};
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
const glm::vec3 kGlint{1.0f, 1.0f, 1.0f};

using Model = std::vector<ModelBox>;

// A box by its opposite corners.
ModelBox &box(Model &m, glm::vec3 lo, glm::vec3 hi, glm::vec3 color) {
  m.push_back({lo, hi - lo, color});
  return m.back();
}

// The same box on both sides: `lo` and `hi` are the +x one.
void both(Model &m, glm::vec3 lo, glm::vec3 hi, glm::vec3 color) {
  box(m, lo, hi, color);
  box(m, {-hi.x, lo.y, lo.z}, {-lo.x, hi.y, hi.z}, color);
}

// A pair of eyes on a face at `z` that looks toward -Z: each `x0..x1` from the
// middle and `y0..y1` up, with a fleck of light high on the same side of both,
// which is what makes them look awake.
void eyes(Model &m, float x0, float x1, float y0, float y1, float z,
          glm::vec3 color = kEyeBlack) {
  both(m, {x0, y0, z - 0.008f}, {x1, y1, z + 0.004f}, color);
  const float w = (x1 - x0) * 0.4f, h = (y1 - y0) * 0.4f;
  for (float x : {x0, -x1})
    box(m, {x + 0.004f, y1 - h - 0.004f, z - 0.012f}, {x + 0.004f + w, y1 - 0.004f, z - 0.004f},
        kGlint);
}

// Eyes on the sides of a long head `half` wide.
void sideEyes(Model &m, float half, float y0, float y1, float z0, float z1) {
  both(m, {half - 0.004f, y0, z0}, {half + 0.008f, y1, z1}, kEyeBlack);
  const float h = (y1 - y0) * 0.4f, d = (z1 - z0) * 0.4f;
  both(m, {half + 0.004f, y1 - h - 0.004f, z0 + 0.004f}, {half + 0.012f, y1 - 0.004f, z0 + 0.004f + d},
       kGlint);
}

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
  const glm::vec3 muzzle{0.42f, 0.36f, 0.34f}, pink{0.88f, 0.55f, 0.60f},
      shade{0.89f, 0.89f, 0.86f}, hoof{0.12f, 0.10f, 0.10f};
  auto &m = d.model;
  box(m, {-0.40f, 0.32f, -0.36f}, {0.40f, 0.86f, 0.42f}, wool);      // fleece...
  box(m, {-0.32f, 0.86f, -0.30f}, {0.32f, 0.93f, 0.36f}, wool);      // ...in lumps,
  box(m, {-0.20f, 0.93f, -0.14f}, {0.22f, 0.98f, 0.24f}, shade);     // which round it off
  both(m, {0.40f, 0.40f, -0.28f}, {0.46f, 0.78f, 0.34f}, wool);
  box(m, {-0.30f, 0.40f, 0.42f}, {0.30f, 0.78f, 0.48f}, shade);
  box(m, {-0.30f, 0.36f, -0.40f}, {0.30f, 0.54f, -0.355f}, shade);   // chest ruff
  box(m, {-0.09f, 0.62f, 0.48f}, {0.09f, 0.76f, 0.55f}, wool);       // tail
  box(m, {-0.19f, 0.52f, -0.68f}, {0.19f, 0.90f, -0.36f}, face);     // head
  box(m, {-0.12f, 0.54f, -0.72f}, {0.12f, 0.66f, -0.68f}, muzzle);
  box(m, {-0.04f, 0.615f, -0.728f}, {0.04f, 0.65f, -0.72f}, pink);   // nose
  both(m, {0.045f, 0.71f, -0.69f}, {0.135f, 0.80f, -0.68f}, {1, 1, 1}); // eyes
  eyes(m, 0.06f, 0.115f, 0.72f, 0.785f, -0.69f);
  box(m, {-0.22f, 0.86f, -0.64f}, {0.22f, 0.98f, -0.40f}, wool);     // fluffy cap
  box(m, {-0.12f, 0.98f, -0.60f}, {0.12f, 1.03f, -0.46f}, wool);
  both(m, {0.19f, 0.74f, -0.56f}, {0.33f, 0.81f, -0.46f}, face);     // ears, out sideways
  both(m, {0.22f, 0.755f, -0.568f}, {0.30f, 0.795f, -0.56f}, muzzle);
  addLegs(d.model, 0.34f, -0.30f, 0.38f, {0.16f, 0.34f, 0.16f}, face);
  addSocks(d.model, 0.34f, -0.30f, 0.38f, {0.16f, 0.34f, 0.16f}, 0.07f, hoof);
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
  const glm::vec3 pale{0.94f, 0.87f, 0.76f}, white{0.98f, 0.97f, 0.95f};
  auto &m = d.model;
  box(m, {-0.16f, 0.08f, -0.13f}, {0.16f, 0.31f, 0.20f}, fur);        // body
  box(m, {-0.13f, 0.31f, 0.02f}, {0.13f, 0.35f, 0.18f}, fur);         // rounded back
  both(m, {0.16f, 0.08f, 0.02f}, {0.19f, 0.27f, 0.20f}, fur);         // haunches
  box(m, {-0.09f, 0.10f, -0.15f}, {0.09f, 0.21f, -0.13f}, pale);      // bib
  box(m, {-0.13f, 0.20f, -0.34f}, {0.13f, 0.42f, -0.12f}, fur);       // head
  box(m, {-0.085f, 0.21f, -0.365f}, {0.085f, 0.28f, -0.34f}, pale);   // muzzle
  box(m, {-0.025f, 0.265f, -0.375f}, {0.025f, 0.295f, -0.365f}, pink); // nose
  box(m, {-0.022f, 0.182f, -0.355f}, {0.022f, 0.21f, -0.34f}, white); // two teeth
  eyes(m, 0.05f, 0.105f, 0.31f, 0.37f, -0.34f);
  both(m, {0.035f, 0.42f, -0.24f}, {0.11f, 0.66f, -0.19f}, fur);      // ears
  both(m, {0.05f, 0.45f, -0.248f}, {0.095f, 0.62f, -0.24f}, pink);
  box(m, {-0.07f, 0.17f, 0.20f}, {0.07f, 0.31f, 0.28f}, white);       // tail
  box(m, {-0.15f, 0.00f, -0.15f}, {-0.06f, 0.10f, -0.01f}, pale).swing = +1; // front paws
  box(m, {0.06f, 0.00f, -0.15f}, {0.15f, 0.10f, -0.01f}, pale).swing = -1;
  box(m, {-0.18f, 0.00f, 0.03f}, {-0.07f, 0.10f, 0.23f}, fur).swing = -1;  // big hind feet
  box(m, {0.07f, 0.00f, 0.03f}, {0.18f, 0.10f, 0.23f}, fur).swing = +1;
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
  auto &m = d.model;
  box(m, {-0.40f, 0.12f, -0.35f}, {0.40f, 0.38f, 0.35f}, shell);       // shell
  box(m, {-0.42f, 0.14f, -0.37f}, {0.42f, 0.19f, 0.37f}, ridge);       // its rim
  box(m, {-0.30f, 0.38f, -0.25f}, {0.30f, 0.46f, 0.25f}, ridge);       // the dome
  box(m, {-0.20f, 0.46f, -0.18f}, {0.20f, 0.50f, 0.18f}, shell);
  box(m, {-0.08f, 0.50f, -0.09f}, {0.08f, 0.515f, 0.09f}, plate);      // shell pattern
  for (float z : {-0.17f, 0.04f}) {
    both(m, {0.31f, 0.38f, z}, {0.38f, 0.395f, z + 0.13f}, plate);
    both(m, {0.21f, 0.46f, z + 0.02f}, {0.27f, 0.475f, z + 0.11f}, plate);
  }
  box(m, {-0.38f, 0.09f, -0.33f}, {0.38f, 0.121f, 0.33f}, under);       // underside
  box(m, {-0.12f, 0.17f, -0.58f}, {0.12f, 0.36f, -0.35f}, skin);       // head
  box(m, {-0.08f, 0.19f, -0.62f}, {0.08f, 0.26f, -0.58f}, under);      // beaky snout
  eyes(m, 0.035f, 0.09f, 0.28f, 0.34f, -0.58f);
  box(m, {-0.04f, 0.145f, 0.35f}, {0.04f, 0.20f, 0.46f}, skin);        // little tail
  addLegs(d.model, 0.42f, -0.30f, 0.32f, {0.16f, 0.12f, 0.16f}, skin);
  addSocks(d.model, 0.42f, -0.30f, 0.32f, {0.16f, 0.12f, 0.16f}, 0.035f, under);
  d.animal = AnimalDef{{itemForBlock(BlockType::PALM_LEAF)}, {ItemId::SEA_SHELL, 1},
                       {BiomeType::TROPICAL}, {BlockType::SAND, BlockType::GRASS}}; // beach and island
  return d;
}

EntityTypeDef makeBlossomDeer() {
  const glm::vec3 coat{0.72f, 0.46f, 0.32f}, leg{0.52f, 0.33f, 0.22f},
      blossom{0.96f, 0.62f, 0.78f}, pale{0.92f, 0.84f, 0.72f}, nose{0.16f, 0.11f, 0.10f};
  EntityTypeDef d{"Blossom Deer", 0.4f, 1.5f, /*max_health=*/8, 0, 2.2f, {}, makeGrazer, {{ItemId::RAW_MEAT, 2}}, {}};
  auto &m = d.model;
  box(m, {-0.24f, 0.72f, -0.40f}, {0.24f, 1.10f, 0.44f}, coat);       // body
  box(m, {-0.26f, 0.70f, -0.46f}, {0.26f, 1.07f, -0.22f}, coat);      // shoulders
  box(m, {-0.26f, 0.76f, 0.24f}, {0.26f, 1.12f, 0.49f}, coat);        // rump
  box(m, {-0.20f, 0.69f, -0.22f}, {0.20f, 0.72f, 0.24f}, pale);       // belly
  for (glm::vec2 spot : {glm::vec2(0.96f, -0.14f), glm::vec2(0.84f, -0.01f),
                         glm::vec2(1.00f, 0.10f)})                    // blossom spots
    both(m, {0.238f, spot.x, spot.y}, {0.248f, spot.x + 0.08f, spot.y + 0.08f}, blossom);
  both(m, {0.258f, 0.92f, 0.32f}, {0.268f, 1.00f, 0.40f}, blossom);
  box(m, {-0.06f, 0.98f, 0.49f}, {0.06f, 1.15f, 0.55f}, pale);        // tail
  box(m, {-0.10f, 0.95f, -0.58f}, {0.10f, 1.32f, -0.38f}, coat);      // neck
  box(m, {-0.05f, 0.97f, -0.592f}, {0.05f, 1.22f, -0.58f}, pale);     // throat
  box(m, {-0.14f, 1.22f, -0.76f}, {0.14f, 1.46f, -0.48f}, coat);      // head
  box(m, {-0.09f, 1.23f, -0.88f}, {0.09f, 1.34f, -0.76f}, pale);      // muzzle
  box(m, {-0.045f, 1.29f, -0.892f}, {0.045f, 1.345f, -0.876f}, nose);
  eyes(m, 0.06f, 0.11f, 1.35f, 1.42f, -0.76f);
  both(m, {0.14f, 1.36f, -0.57f}, {0.27f, 1.45f, -0.51f}, coat);      // ears
  both(m, {0.16f, 1.375f, -0.578f}, {0.25f, 1.435f, -0.57f}, pale);
  both(m, {0.05f, 1.46f, -0.61f}, {0.09f, 1.64f, -0.57f}, leg);       // branched antlers
  both(m, {0.09f, 1.54f, -0.61f}, {0.17f, 1.575f, -0.57f}, leg);
  both(m, {0.14f, 1.575f, -0.61f}, {0.17f, 1.66f, -0.57f}, leg);
  both(m, {0.03f, 1.62f, -0.64f}, {0.12f, 1.69f, -0.54f}, blossom);   // in flower
  both(m, {0.12f, 1.64f, -0.63f}, {0.19f, 1.70f, -0.55f}, pale);
  addLegs(d.model, 0.25f, -0.40f, 0.42f, {0.11f, 0.72f, 0.11f}, leg);
  addSocks(d.model, 0.25f, -0.40f, 0.42f, {0.11f, 0.72f, 0.11f}, 0.09f, nose);
  d.animal = AnimalDef{{itemForBlock(BlockType::OAK_LEAF), itemForBlock(BlockType::FERN)},
                       {ItemId::SWEET_PETALS, 1},
                       {BiomeType::CHERRY}, {BlockType::GRASS}};
  return d;
}

EntityTypeDef makeChicken() {
  const glm::vec3 feather{0.97f, 0.96f, 0.92f}, wing{0.88f, 0.86f, 0.80f},
      red{0.88f, 0.18f, 0.16f}, beak{0.98f, 0.76f, 0.20f}, leg{0.95f, 0.58f, 0.18f};
  EntityTypeDef d{"Chicken", 0.2f, 0.7f, /*max_health=*/4, 0, 2.0f, {}, makeGrazer, {{ItemId::RAW_MEAT, 1}}, {}};
  const glm::vec3 bill{0.90f, 0.60f, 0.14f};
  auto &m = d.model;
  box(m, {-0.16f, 0.22f, -0.17f}, {0.16f, 0.48f, 0.21f}, feather);    // body
  box(m, {-0.12f, 0.25f, -0.21f}, {0.12f, 0.40f, -0.17f}, feather);   // puffed breast
  box(m, {-0.11f, 0.42f, -0.32f}, {0.11f, 0.68f, -0.14f}, feather);   // head
  box(m, {-0.05f, 0.52f, -0.41f}, {0.05f, 0.57f, -0.32f}, beak);
  box(m, {-0.035f, 0.495f, -0.37f}, {0.035f, 0.52f, -0.32f}, bill);
  box(m, {-0.028f, 0.41f, -0.355f}, {0.028f, 0.495f, -0.32f}, red);   // wattle
  box(m, {-0.03f, 0.68f, -0.30f}, {0.03f, 0.76f, -0.23f}, red);       // comb
  box(m, {-0.03f, 0.68f, -0.23f}, {0.03f, 0.725f, -0.17f}, red);
  eyes(m, 0.045f, 0.095f, 0.57f, 0.625f, -0.32f);
  both(m, {0.16f, 0.27f, -0.12f}, {0.19f, 0.43f, 0.14f}, wing);       // wings
  both(m, {0.16f, 0.30f, 0.14f}, {0.18f, 0.39f, 0.22f}, wing);
  box(m, {-0.10f, 0.40f, 0.21f}, {0.10f, 0.56f, 0.27f}, feather);     // tail, cocked up
  box(m, {-0.07f, 0.52f, 0.25f}, {0.07f, 0.66f, 0.31f}, wing);
  for (int side : {-1, 1}) { // two legs, with feet
    const float x = side < 0 ? -0.09f : 0.04f;
    ModelBox &shin = box(m, {x, 0.03f, -0.02f}, {x + 0.05f, 0.22f, 0.03f}, leg);
    shin.swing = -side;
    ModelBox &foot = box(m, {x - 0.02f, 0.00f, -0.09f}, {x + 0.07f, 0.03f, 0.04f}, leg);
    foot.swing = -side;
    foot.pivot_y = 0.22f;
  }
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
  const glm::vec3 blush{0.93f, 0.50f, 0.56f}, hoof{0.55f, 0.34f, 0.36f};
  auto &m = d.model;
  box(m, {-0.32f, 0.28f, -0.42f}, {0.32f, 0.74f, 0.42f}, pink);        // body
  box(m, {-0.26f, 0.74f, -0.30f}, {0.26f, 0.78f, 0.34f}, pink);        // round back
  box(m, {-0.26f, 0.32f, 0.42f}, {0.26f, 0.70f, 0.46f}, pink);         // and behind
  box(m, {-0.25f, 0.36f, -0.74f}, {0.25f, 0.80f, -0.40f}, pink);       // head
  box(m, {-0.13f, 0.42f, -0.82f}, {0.13f, 0.58f, -0.74f}, snout);
  both(m, {0.035f, 0.47f, -0.826f}, {0.085f, 0.53f, -0.818f}, nostril);
  box(m, {-0.07f, 0.385f, -0.746f}, {0.07f, 0.40f, -0.74f}, nostril);  // a small smile
  both(m, {0.105f, 0.62f, -0.746f}, {0.19f, 0.70f, -0.74f}, {1, 1, 1});
  eyes(m, 0.11f, 0.16f, 0.625f, 0.69f, -0.746f);
  both(m, {0.17f, 0.50f, -0.745f}, {0.23f, 0.55f, -0.74f}, blush);     // rosy cheeks
  both(m, {0.12f, 0.80f, -0.66f}, {0.23f, 0.90f, -0.60f}, dark);       // ears, flopped
  both(m, {0.13f, 0.86f, -0.73f}, {0.22f, 0.90f, -0.66f}, dark);       // over forward
  for (float z : {0.0f, 1.0f}) { // a curly tail
    ModelBox &curl = box(m, {-0.025f, 0.58f + z * 0.06f, 0.46f + z * 0.05f},
                         {0.025f, 0.64f + z * 0.06f, 0.54f + z * 0.02f}, dark);
    curl.wag = true;
    curl.sweep_z = 0.46f;
  }
  addLegs(d.model, 0.30f, -0.38f, 0.38f, {0.16f, 0.28f, 0.16f}, dark);
  addSocks(d.model, 0.30f, -0.38f, 0.38f, {0.16f, 0.28f, 0.16f}, 0.07f, hoof);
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
      {{-0.32f, 1.14f, -0.66f}, {0.10f, 0.06f, 0.08f}, white},         // ears
      {{0.22f, 1.14f, -0.66f}, {0.10f, 0.06f, 0.08f}, white},
      {{-0.22f, 1.22f, -0.70f}, {0.06f, 0.10f, 0.06f}, horn},          // horns
      {{0.16f, 1.22f, -0.70f}, {0.06f, 0.10f, 0.06f}, horn},
      {{-0.03f, 0.62f, 0.50f}, {0.06f, 0.46f, 0.05f}, white, 0, false, true}, // tail
      {{-0.045f, 0.56f, 0.495f}, {0.09f, 0.12f, 0.06f}, black},        // its tuft
  };
  both(d.model, {0.09f, 1.045f, -0.836f}, {0.18f, 1.14f, -0.82f}, {1.0f, 1.0f, 0.98f}); // whites
  eyes(d.model, 0.105f, 0.165f, 1.055f, 1.125f, -0.836f);
  both(d.model, {0.25f, 1.15f, -0.668f}, {0.30f, 1.185f, -0.66f}, udder);   // inner ears
  box(d.model, {-0.09f, 0.72f, -0.80f}, {0.09f, 0.80f, -0.74f}, black);     // collar strap
  box(d.model, {-0.055f, 0.62f, -0.81f}, {0.055f, 0.72f, -0.73f}, {0.95f, 0.76f, 0.22f}); // bell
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
  auto &m = d.model;
  box(m, {-0.48f, 0.45f, -0.62f}, {0.48f, 1.18f, 0.66f}, fur);         // body
  box(m, {-0.36f, 1.18f, -0.60f}, {0.36f, 1.32f, -0.12f}, tip);        // the grizzled hump
  box(m, {-0.40f, 1.18f, -0.12f}, {0.40f, 1.23f, 0.52f}, fur);
  box(m, {-0.42f, 0.50f, 0.66f}, {0.42f, 1.10f, 0.73f}, fur);          // rump
  box(m, {-0.30f, 0.62f, -1.10f}, {0.30f, 1.16f, -0.62f}, fur);        // head
  box(m, {-0.17f, 0.64f, -1.30f}, {0.17f, 0.88f, -1.10f}, muzzle);
  box(m, {-0.075f, 0.80f, -1.325f}, {0.075f, 0.885f, -1.29f}, nose);
  box(m, {-0.012f, 0.70f, -1.308f}, {0.012f, 0.80f, -1.30f}, nose);    // mouth
  box(m, {-0.08f, 0.68f, -1.308f}, {0.08f, 0.70f, -1.30f}, nose);
  eyes(m, 0.11f, 0.19f, 0.93f, 1.01f, -1.10f);
  both(m, {0.09f, 1.03f, -1.115f}, {0.23f, 1.065f, -1.10f}, dark);     // heavy brows
  both(m, {0.17f, 1.16f, -0.98f}, {0.33f, 1.30f, -0.88f}, dark);       // round ears
  both(m, {0.21f, 1.18f, -0.99f}, {0.29f, 1.26f, -0.98f}, muzzle);
  box(m, {-0.08f, 0.82f, 0.73f}, {0.08f, 0.96f, 0.80f}, dark);         // stubby tail
  addLegs(d.model, 0.50f, -0.66f, 0.68f, {0.29f, 0.48f, 0.31f}, dark);
  addSocks(d.model, 0.50f, -0.66f, 0.68f, {0.29f, 0.48f, 0.31f}, 0.05f, claw); // claws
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
  const glm::vec3 muzzle{0.38f, 0.25f, 0.17f}, iron{0.70f, 0.72f, 0.76f};
  auto &m = d.model;
  box(m, {-0.30f, 0.80f, -0.56f}, {0.30f, 1.36f, 0.56f}, coat);        // body
  box(m, {-0.32f, 0.82f, -0.66f}, {0.32f, 1.33f, -0.34f}, coat);       // chest
  box(m, {-0.32f, 0.86f, 0.32f}, {0.32f, 1.38f, 0.63f}, coat);         // rump
  box(m, {-0.14f, 1.12f, -0.90f}, {0.14f, 1.72f, -0.60f}, coat);       // neck
  box(m, {-0.16f, 1.48f, -1.22f}, {0.16f, 1.78f, -0.82f}, coat);       // head
  box(m, {-0.13f, 1.42f, -1.36f}, {0.13f, 1.65f, -1.20f}, muzzle);
  both(m, {0.04f, 1.53f, -1.368f}, {0.09f, 1.58f, -1.36f}, nostril);
  box(m, {-0.04f, 1.65f, -1.232f}, {0.04f, 1.76f, -1.22f}, blaze);     // white blaze
  box(m, {-0.03f, 1.55f, -1.368f}, {0.03f, 1.65f, -1.36f}, blaze);
  sideEyes(m, 0.16f, 1.62f, 1.71f, -1.09f, -1.01f);
  both(m, {0.05f, 1.78f, -0.94f}, {0.13f, 1.92f, -0.88f}, coat);       // ears
  both(m, {0.07f, 1.80f, -0.948f}, {0.11f, 1.88f, -0.94f}, muzzle);
  box(m, {-0.05f, 1.30f, -0.60f}, {0.05f, 1.80f, -0.46f}, mane);       // mane, down the neck
  box(m, {-0.05f, 1.72f, -0.86f}, {0.05f, 1.84f, -0.60f}, mane);
  box(m, {-0.06f, 1.765f, -1.10f}, {0.06f, 1.83f, -0.86f}, mane);      // forelock
  auto swish = [&](glm::vec3 lo, glm::vec3 hi) {
    ModelBox &t = box(m, lo, hi, mane);
    t.wag = true;
    t.sweep_z = 0.63f;
  };
  swish({-0.06f, 1.16f, 0.63f}, {0.06f, 1.30f, 0.72f});                // tail
  swish({-0.09f, 0.66f, 0.65f}, {0.09f, 1.16f, 0.78f});
  // Tamed: a saddle (brown leather) on a blanket in its colour, with stirrups.
  m.push_back({{-0.34f, 1.30f, -0.30f}, {0.68f, 0.07f, 0.56f}, coat, 0, false, false, true});
  m.push_back({{-0.22f, 1.37f, -0.22f}, {0.44f, 0.05f, 0.40f}, leather, 0, false, false, false, true});
  m.push_back({{-0.22f, 1.37f, 0.12f}, {0.44f, 0.13f, 0.06f}, leather, 0, false, false, false, true});
  for (float x : {-0.36f, 0.34f})
    m.push_back({{x, 1.02f, -0.08f}, {0.02f, 0.30f, 0.05f}, leather, 0, false, false, false, true});
  for (float x : {-0.375f, 0.335f})
    m.push_back({{x, 0.96f, -0.11f}, {0.04f, 0.06f, 0.11f}, iron, 0, false, false, false, true});
  addLegs(d.model, 0.30f, -0.60f, 0.58f, {0.16f, 0.80f, 0.16f}, coat);
  addSocks(d.model, 0.30f, -0.60f, 0.58f, {0.16f, 0.80f, 0.16f}, 0.10f, hoof);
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
      {{-0.08f, 1.87f, -1.608f}, {0.04f, 0.04f, 0.01f}, nostril},
      {{0.04f, 1.87f, -1.608f}, {0.04f, 0.04f, 0.01f}, nostril},
      {{-0.16f, 2.06f, -1.12f}, {0.07f, 0.08f, 0.05f}, dark},          // little ears
      {{0.09f, 2.06f, -1.12f}, {0.07f, 0.08f, 0.05f}, dark},
      {{-0.04f, 0.90f, 0.70f}, {0.08f, 0.50f, 0.06f}, dark, 0, false, true}, // tail
      // Tamed: a blanket in its colour between the humps, and a pad on each.
      {{-0.42f, 1.581f, -0.06f}, {0.84f, 0.06f, 0.22f}, coat, 0, false, false, true},
      {{-0.22f, 1.93f, -0.38f}, {0.44f, 0.06f, 0.26f}, leather, 0, false, false, false, true},
      {{-0.22f, 1.93f, 0.22f}, {0.44f, 0.06f, 0.26f}, leather, 0, false, false, false, true},
  };
  const glm::vec3 pale{0.90f, 0.79f, 0.58f};
  sideEyes(d.model, 0.15f, 1.96f, 2.03f, -1.32f, -1.25f);
  both(d.model, {0.146f, 2.03f, -1.34f}, {0.166f, 2.055f, -1.24f}, dark);   // sleepy lids
  box(d.model, {-0.13f, 1.80f, -1.60f}, {0.13f, 1.93f, -1.52f}, pale);      // soft muzzle
  box(d.model, {-0.07f, 1.825f, -1.606f}, {0.07f, 1.84f, -1.60f}, nostril); // mouth
  box(d.model, {-0.09f, 2.08f, -1.36f}, {0.09f, 2.13f, -1.20f}, dark);      // tuft
  box(d.model, {-0.20f, 1.92f, -0.40f}, {0.20f, 1.965f, -0.10f}, dark);     // shaggy hump tops
  box(d.model, {-0.20f, 1.92f, 0.20f}, {0.20f, 1.965f, 0.50f}, dark);
  box(d.model, {-0.06f, 0.78f, 0.69f}, {0.06f, 0.90f, 0.77f}, pad);         // tail tuft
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
  sideEyes(d.model, 0.14f, 2.70f, 2.78f, -0.93f, -0.85f);
  both(d.model, {0.04f, 2.96f, -0.75f}, {0.11f, 3.01f, -0.68f}, hoof);      // ossicone knobs
  both(d.model, {0.04f, 2.64f, -1.108f}, {0.08f, 2.68f, -1.10f}, hoof);     // nostrils
  box(d.model, {-0.07f, 2.585f, -1.108f}, {0.07f, 2.60f, -1.10f}, patch);   // mouth
  box(d.model, {-0.06f, 1.26f, 0.54f}, {0.06f, 1.42f, 0.62f}, hoof);        // tail tuft
  for (glm::vec2 p : {glm::vec2(-0.16f, -0.30f), glm::vec2(0.04f, 0.02f), glm::vec2(-0.14f, 0.30f)})
    box(d.model, {p.x, 1.90f, p.y}, {p.x + 0.13f, 1.908f, p.y + 0.15f}, patch); // on its back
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
  auto &m = d.model;
  box(m, {-0.45f, 0.40f, -0.62f}, {0.45f, 1.10f, 0.62f}, white);       // body
  box(m, {-0.38f, 1.10f, -0.14f}, {0.38f, 1.16f, 0.52f}, white);       // round back
  box(m, {-0.38f, 0.46f, 0.62f}, {0.38f, 1.02f, 0.69f}, white);        // and rump
  box(m, {-0.47f, 0.42f, -0.54f}, {0.47f, 1.13f, -0.14f}, black);      // shoulders
  box(m, {-0.30f, 0.56f, -1.02f}, {0.30f, 1.10f, -0.60f}, white);      // head
  box(m, {-0.15f, 0.58f, -1.10f}, {0.15f, 0.78f, -1.015f}, white);     // muzzle
  box(m, {-0.065f, 0.70f, -1.115f}, {0.065f, 0.776f, -1.09f}, black);  // nose
  box(m, {-0.012f, 0.63f, -1.108f}, {0.012f, 0.70f, -1.10f}, black);   // mouth
  box(m, {-0.06f, 0.62f, -1.108f}, {0.06f, 0.64f, -1.10f}, black);
  both(m, {0.07f, 0.82f, -1.028f}, {0.20f, 0.96f, -1.02f}, black);     // eye patches,
  both(m, {0.13f, 0.77f, -1.027f}, {0.23f, 0.82f, -1.02f}, black);     // drooping outward
  both(m, {0.085f, 0.855f, -1.034f}, {0.165f, 0.935f, -1.028f}, {1, 1, 1});
  eyes(m, 0.095f, 0.145f, 0.865f, 0.925f, -1.034f);
  both(m, {0.17f, 1.06f, -0.92f}, {0.36f, 1.23f, -0.80f}, black);      // ears
  box(m, {-0.09f, 0.82f, 0.69f}, {0.09f, 0.97f, 0.75f}, black);        // stubby tail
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
  m.push_back({{-0.20f, 0.142f, -1.12f}, {0.40f, 0.076f, 0.08f}, mouth});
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
  auto &m = d.model;
  box(m, {-0.19f, 0.28f, -0.24f}, {0.19f, 0.54f, 0.30f}, coat);        // body
  box(m, {-0.11f, 0.29f, -0.283f}, {0.11f, 0.38f, -0.235f}, paw);      // bib
  box(m, {-0.17f, 0.40f, -0.52f}, {0.17f, 0.71f, -0.22f}, coat);       // head
  box(m, {-0.09f, 0.40f, -0.63f}, {0.09f, 0.53f, -0.52f}, paw);        // snout
  box(m, {-0.045f, 0.49f, -0.648f}, {0.045f, 0.545f, -0.62f}, kEyeBlack); // nose
  box(m, {-0.035f, 0.355f, -0.60f}, {0.035f, 0.40f, -0.54f}, tongue);
  eyes(m, 0.055f, 0.115f, 0.57f, 0.64f, -0.52f);
  both(m, {0.075f, 0.655f, -0.526f}, {0.125f, 0.68f, -0.52f}, ear);    // eyebrows
  both(m, {0.17f, 0.46f, -0.46f}, {0.22f, 0.70f, -0.32f}, ear);        // floppy ears
  both(m, {0.09f, 0.69f, -0.46f}, {0.21f, 0.73f, -0.34f}, ear);
  for (int i = 0; i < 2; ++i) { // a wagging tail with a pale tip
    ModelBox &tail = box(m, {-0.04f, 0.46f + i * 0.08f, 0.30f + i * 0.09f},
                         {0.04f - i * 0.004f, 0.55f + i * 0.08f, 0.41f + i * 0.08f}, i ? paw : coat);
    if (i) tail.offset.x += 0.004f, tail.size.x -= 0.004f;
    tail.wag = true;
    tail.sweep_z = 0.30f;
  }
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
  const glm::vec3 pale{0.95f, 0.85f, 0.70f};
  auto &m = d.model;
  box(m, {-0.14f, 0.22f, -0.19f}, {0.14f, 0.42f, 0.24f}, coat);        // body
  for (float z : {-0.02f, 0.11f})                                      // stripes
    box(m, {-0.145f, 0.34f, z}, {0.145f, 0.428f, z + 0.05f}, stripe);
  box(m, {-0.09f, 0.23f, -0.215f}, {0.09f, 0.31f, -0.19f}, pale);      // bib
  box(m, {-0.14f, 0.32f, -0.42f}, {0.14f, 0.56f, -0.18f}, coat);       // head
  box(m, {-0.075f, 0.33f, -0.445f}, {0.075f, 0.40f, -0.42f}, pale);    // muzzle
  box(m, {-0.022f, 0.38f, -0.455f}, {0.022f, 0.41f, -0.445f}, pink);   // nose
  both(m, {0.045f, 0.43f, -0.428f}, {0.115f, 0.50f, -0.42f}, eye);     // green eyes
  eyes(m, 0.065f, 0.095f, 0.438f, 0.492f, -0.428f);
  box(m, {-0.035f, 0.515f, -0.428f}, {0.035f, 0.56f, -0.42f}, stripe); // forehead
  both(m, {0.075f, 0.355f, -0.428f}, {0.20f, 0.362f, -0.424f}, pale);  // whiskers
  both(m, {0.075f, 0.385f, -0.428f}, {0.19f, 0.392f, -0.424f}, pale);
  both(m, {0.055f, 0.56f, -0.35f}, {0.135f, 0.61f, -0.29f}, coat);     // pointy ears
  both(m, {0.075f, 0.61f, -0.35f}, {0.12f, 0.65f, -0.29f}, coat);
  both(m, {0.07f, 0.565f, -0.358f}, {0.12f, 0.60f, -0.35f}, pink);
  for (int i = 0; i < 2; ++i) { // an upright tail with a pale tip
    ModelBox &tail = box(m, {-0.03f, i ? 0.62f : 0.36f, i ? 0.22f : 0.24f},
                         {0.03f, i ? 0.72f : 0.62f, i ? 0.28f : 0.30f}, i ? pale : stripe);
    tail.wag = true;
    tail.sweep_z = 0.24f;
  }
  addCollar(d.model, 0.165f, 0.26f, 0.11f, -0.23f, 0.07f, 0.04f);
  addLegs(d.model, 0.15f, -0.18f, 0.22f, {0.09f, 0.22f, 0.09f}, coat);
  addSocks(d.model, 0.15f, -0.18f, 0.22f, {0.09f, 0.22f, 0.09f}, 0.05f, pale);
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
  const glm::vec3 dark{0.08f, 0.04f, 0.12f}, bulge{0.25f, 0.17f, 0.37f},
      fang{0.95f, 0.92f, 1.00f};
  auto &m = d.model;
  box(m, {-0.28f, 0.00f, -0.28f}, {0.28f, 0.46f, 0.28f}, shadow);       // blob
  both(m, {0.28f, 0.14f, -0.22f}, {0.32f, 0.38f, 0.22f}, bulge);        // round sides
  box(m, {-0.22f, 0.14f, 0.28f}, {0.22f, 0.38f, 0.32f}, bulge);
  box(m, {-0.22f, 0.46f, -0.22f}, {0.22f, 0.55f, 0.22f}, wisp);         // crown
  box(m, {-0.10f, 0.55f, -0.09f}, {0.10f, 0.63f, 0.11f}, wisp);         // a wisp that
  box(m, {-0.02f, 0.63f, 0.00f}, {0.11f, 0.70f, 0.11f}, bulge);         // curls over
  box(m, {0.07f, 0.70f, 0.02f}, {0.15f, 0.76f, 0.10f}, wisp);
  for (float x : {0.05f, -0.18f})                                       // big eyes
    m.push_back({{x, 0.24f, -0.30f}, {0.13f, 0.14f, 0.02f}, eye, 0, true});
  both(m, {0.075f, 0.255f, -0.308f}, {0.135f, 0.335f, -0.30f}, dark);
  both(m, {0.075f, 0.31f, -0.314f}, {0.10f, 0.335f, -0.308f}, kGlint);
  both(m, {0.05f, 0.385f, -0.30f}, {0.12f, 0.415f, -0.28f}, bulge);     // cross brows
  both(m, {0.12f, 0.41f, -0.30f}, {0.20f, 0.44f, -0.28f}, bulge);
  box(m, {-0.10f, 0.13f, -0.29f}, {0.10f, 0.19f, -0.28f}, dark);        // mouth
  both(m, {0.045f, 0.155f, -0.298f}, {0.08f, 0.19f, -0.29f}, fang);
  // A jagged hem all round.
  for (float at : {-0.29f, -0.06f, 0.17f}) {
    const float tall = at == -0.06f ? 0.07f : 0.12f;
    box(m, {at, 0.0f, -0.31f}, {at + 0.12f, tall, -0.28f}, shadow);
    box(m, {at, 0.0f, 0.28f}, {at + 0.12f, tall, 0.31f}, shadow);
    both(m, {0.28f, 0.0f, at}, {0.31f, tall, at + 0.12f}, shadow);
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
  auto &m = d.model;
  box(m, {-0.30f, 0.13f, -0.28f}, {0.30f, 0.33f, 0.40f}, shell);        // body
  box(m, {-0.33f, 0.16f, -0.24f}, {0.33f, 0.22f, 0.36f}, leg);          // rim
  box(m, {-0.24f, 0.33f, -0.22f}, {0.24f, 0.40f, 0.34f}, shell);        // domed back
  box(m, {-0.10f, 0.40f, -0.20f}, {0.10f, 0.43f, 0.32f}, back);
  // Thorns, each with a pale point.
  for (glm::vec3 at : {glm::vec3(-0.20f, 0.40f, -0.16f), glm::vec3(0.14f, 0.40f, -0.08f),
                       glm::vec3(-0.035f, 0.43f, 0.04f), glm::vec3(-0.19f, 0.40f, 0.18f),
                       glm::vec3(0.13f, 0.40f, 0.22f)}) {
    box(m, at, at + glm::vec3(0.07f, 0.07f, 0.07f), thorn);
    box(m, at + glm::vec3(0.018f, 0.07f, 0.018f), at + glm::vec3(0.052f, 0.13f, 0.052f), fang);
  }
  box(m, {-0.18f, 0.11f, -0.46f}, {0.18f, 0.32f, -0.28f}, leg);         // head
  for (float x : {0.05f, -0.14f})                                       // eyes
    m.push_back({{x, 0.20f, -0.475f}, {0.09f, 0.08f, 0.02f}, eye, 0, true});
  both(m, {0.075f, 0.215f, -0.482f}, {0.105f, 0.265f, -0.475f}, mouth);
  box(m, {-0.07f, 0.13f, -0.466f}, {0.07f, 0.17f, -0.46f}, mouth);
  both(m, {0.09f, 0.10f, -0.52f}, {0.14f, 0.16f, -0.45f}, fang);        // pincers
  both(m, {0.045f, 0.10f, -0.55f}, {0.11f, 0.14f, -0.52f}, fang);
  both(m, {0.08f, 0.32f, -0.44f}, {0.11f, 0.42f, -0.41f}, leg);         // feelers
  both(m, {0.09f, 0.40f, -0.50f}, {0.12f, 0.43f, -0.44f}, leg);
  addLegs(d.model, 0.40f, -0.26f, 0.38f, {0.10f, 0.16f, 0.10f}, leg);
  box(m, {-0.42f, 0.00f, 0.01f}, {-0.32f, 0.16f, 0.11f}, leg).swing = -1; // middle pair
  box(m, {0.32f, 0.00f, 0.01f}, {0.42f, 0.16f, 0.11f}, leg).swing = +1;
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
  const glm::vec3 pit{0.12f, 0.11f, 0.13f}, tooth{0.85f, 0.83f, 0.72f},
      crystal{0.45f, 0.82f, 0.90f};
  auto &m = d.model;
  box(m, {-0.36f, 0.30f, -0.30f}, {0.36f, 1.10f, 0.30f}, rock);         // body
  both(m, {0.36f, 0.86f, -0.20f}, {0.57f, 1.13f, 0.20f}, rock);         // boulder shoulders
  box(m, {-0.40f, 1.10f, -0.33f}, {0.40f, 1.20f, 0.33f}, moss);         // mossy top
  box(m, {-0.22f, 1.20f, -0.14f}, {0.10f, 1.26f, 0.16f}, moss);
  box(m, {-0.34f, 1.00f, -0.33f}, {-0.22f, 1.10f, -0.30f}, moss);       // moss drips
  box(m, {0.14f, 1.04f, -0.33f}, {0.32f, 1.10f, -0.30f}, moss);
  box(m, {0.16f, 1.20f, 0.02f}, {0.26f, 1.34f, 0.12f}, crystal);        // crystals
  box(m, {0.25f, 1.20f, -0.08f}, {0.31f, 1.29f, -0.02f}, crystal);
  box(m, {-0.28f, 0.86f, -0.36f}, {0.28f, 0.95f, -0.30f}, dark);        // heavy brow
  for (float x : {0.08f, -0.21f})                                       // eyes
    m.push_back({{x, 0.74f, -0.32f}, {0.13f, 0.11f, 0.03f}, eye, 0, true});
  both(m, {0.11f, 0.755f, -0.328f}, {0.16f, 0.815f, -0.32f}, pit);
  box(m, {-0.07f, 0.64f, -0.36f}, {0.07f, 0.78f, -0.30f}, dark);        // nose
  box(m, {-0.24f, 0.42f, -0.36f}, {0.24f, 0.60f, -0.30f}, dark);        // jutting jaw
  box(m, {-0.18f, 0.54f, -0.366f}, {0.18f, 0.60f, -0.36f}, pit);        // mouth
  both(m, {0.10f, 0.55f, -0.372f}, {0.15f, 0.65f, -0.362f}, tooth);     // tusks
  box(m, {-0.22f, 0.60f, 0.30f}, {0.08f, 0.80f, 0.35f}, dark);          // rock lumps
  box(m, {0.10f, 0.82f, 0.30f}, {0.28f, 0.96f, 0.36f}, rock);
  for (int side : {-1, 1}) {
    const float s = static_cast<float>(side);
    auto limb = [&](float x0, float x1, float y0, float y1, float z0, float z1, int swing,
                    float pivot, glm::vec3 c) {
      ModelBox &b = box(m, {std::min(s * x0, s * x1), y0, z0}, {std::max(s * x0, s * x1), y1, z1}, c);
      b.swing = swing;
      b.pivot_y = pivot;
    };
    limb(0.40f, 0.55f, 0.46f, 0.92f, -0.12f, 0.12f, side, -1.0f, dark); // arm
    limb(0.38f, 0.60f, 0.24f, 0.46f, -0.16f, 0.14f, side, 0.92f, rock); // fist
    limb(0.08f, 0.30f, 0.10f, 0.30f, -0.15f, 0.15f, -side, -1.0f, dark); // leg
    limb(0.05f, 0.34f, 0.00f, 0.10f, -0.24f, 0.17f, -side, 0.30f, rock); // foot
  }
  d.chance_drops = {kSometimesCoal};
  d.enemy = EnemyDef{/*damage=*/2, /*surface=*/false, /*vanish_at_dawn=*/false, {}};
  return d;
}

// Zombies and mummies: player-sized walkers with their arms
// held out in front. Legs swing; arms are fixed.
void addWalkerBody(Model &m, glm::vec3 skin, glm::vec3 top, glm::vec3 legs, glm::vec3 shoes,
                   glm::vec3 eye) {
  m.push_back({{-0.25f, 1.30f, -0.25f}, {0.50f, 0.50f, 0.50f}, skin});          // head
  m.push_back({{-0.17f, 1.55f, -0.26f}, {0.11f, 0.09f, 0.02f}, eye, 0, true});  // eyes
  m.push_back({{0.06f, 1.55f, -0.26f}, {0.11f, 0.09f, 0.02f}, eye, 0, true});
  both(m, {0.075f, 1.565f, -0.268f}, {0.12f, 1.61f, -0.26f}, kEyeBlack);
  m.push_back({{-0.25f, 0.70f, -0.13f}, {0.50f, 0.60f, 0.26f}, top});           // body
  both(m, {0.25f, 1.12f, -0.50f}, {0.37f, 1.28f, -0.10f}, top);                 // arms out
  both(m, {0.262f, 1.132f, -0.70f}, {0.358f, 1.268f, -0.50f}, skin);
  both(m, {0.25f, 1.11f, -0.82f}, {0.37f, 1.27f, -0.70f}, skin);                // hands
  both(m, {0.265f, 1.07f, -0.82f}, {0.355f, 1.11f, -0.77f}, skin);              // fingers
  for (int side : {-1, 1}) { // legs, then feet swinging with them
    const float x = side < 0 ? -0.23f : 0.01f;
    ModelBox &leg = box(m, {x, 0.11f, -0.11f}, {x + 0.22f, 0.70f, 0.11f}, legs);
    leg.swing = -side;
    ModelBox &foot = box(m, {x, 0.00f, -0.15f}, {x + 0.22f, 0.11f, 0.11f}, shoes);
    foot.swing = -side;
    foot.pivot_y = 0.70f;
  }
}

EntityTypeDef makeZombie() {
  const glm::vec3 skin{0.47f, 0.62f, 0.45f}, shirt{0.26f, 0.42f, 0.66f},
      trousers{0.22f, 0.20f, 0.30f}, eye{0.75f, 1.00f, 0.65f}, hair{0.16f, 0.13f, 0.10f},
      mouth{0.14f, 0.20f, 0.13f};
  EntityTypeDef d{"Zombie", 0.3f, 1.8f, 10, 0, 2.2f, {}, makeChaser,
                  {glowstone(1)}, std::nullopt};
  const glm::vec3 shoe{0.20f, 0.14f, 0.10f}, belt{0.14f, 0.10f, 0.08f}, tooth{0.90f, 0.90f, 0.75f};
  addWalkerBody(d.model, skin, shirt, trousers, shoe, eye);
  box(d.model, {-0.255f, 0.698f, -0.135f}, {0.255f, 0.76f, 0.135f}, belt);
  box(d.model, {-0.04f, 1.45f, -0.29f}, {0.04f, 1.53f, -0.25f}, skin);             // nose
  box(d.model, {0.04f, 1.40f, -0.268f}, {0.08f, 1.425f, -0.26f}, tooth);           // one tooth
  box(d.model, {-0.09f, 1.24f, -0.14f}, {0.09f, 1.30f, -0.13f}, skin);             // open collar
  both(d.model, {0.25f, 1.38f, -0.06f}, {0.29f, 1.52f, 0.06f}, skin);              // ears
  d.model.push_back({{-0.10f, 0.80f, -0.14f}, {0.16f, 0.14f, 0.02f}, skin});     // torn shirt
  d.model.push_back({{0.08f, 1.04f, -0.14f}, {0.10f, 0.10f, 0.02f}, skin});
  d.model.push_back({{-0.12f, 1.38f, -0.26f}, {0.24f, 0.04f, 0.02f}, mouth});
  d.model.push_back({{-0.26f, 1.72f, -0.26f}, {0.52f, 0.10f, 0.52f}, hair});     // messy hair
  d.model.push_back({{-0.26f, 1.60f, 0.16f}, {0.52f, 0.12f, 0.10f}, hair});
  d.model.push_back({{-0.26f, 1.66f, -0.26f}, {0.14f, 0.06f, 0.02f}, hair});
  d.model.push_back({{0.14f, 1.68f, -0.26f}, {0.12f, 0.04f, 0.02f}, hair});
  d.model.push_back({{0.02f, 0.22f, -0.12f}, {0.20f, 0.12f, 0.02f}, skin, -1});  // torn trouser leg
  d.model.back().pivot_y = 0.70f;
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
  auto &m = d.model;
  box(m, {-0.24f, 1.42f, -0.24f}, {0.24f, 1.80f, 0.24f}, bone);                 // skull
  box(m, {-0.18f, 1.30f, -0.23f}, {0.18f, 1.40f, 0.12f}, bone);                 // jaw
  box(m, {-0.14f, 1.40f, -0.20f}, {0.14f, 1.42f, 0.10f}, socket);
  both(m, {0.05f, 1.52f, -0.252f}, {0.19f, 1.66f, -0.24f}, socket);             // sockets,
  for (float x : {0.085f, -0.155f})                                             // and in them
    m.push_back({{x, 1.555f, -0.262f}, {0.07f, 0.07f, 0.012f}, eye, 0, true});  // the eyes
  box(m, {-0.03f, 1.46f, -0.252f}, {0.03f, 1.52f, -0.24f}, socket);             // nose
  for (float x : {-0.10f, -0.04f, 0.02f, 0.08f})                                // teeth
    box(m, {x, 1.335f, -0.238f}, {x + 0.02f, 1.40f, -0.23f}, socket);
  box(m, {-0.05f, 0.70f, -0.05f}, {0.05f, 1.30f, 0.07f}, shade);                // spine
  box(m, {-0.30f, 1.22f, -0.09f}, {0.30f, 1.29f, 0.09f}, bone);                 // shoulders
  for (float y : {0.91f, 1.01f, 1.11f})                                         // ribs
    box(m, {-0.21f + (y < 1.0f ? 0.04f : 0.0f), y, -0.13f},
        {0.21f - (y < 1.0f ? 0.04f : 0.0f), y + 0.055f, 0.12f}, bone);
  box(m, {-0.03f, 0.92f, -0.145f}, {0.03f, 1.22f, -0.13f}, bone);               // breastbone
  box(m, {-0.20f, 0.66f, -0.10f}, {0.20f, 0.72f, 0.10f}, bone);                 // hips
  both(m, {0.10f, 0.72f, -0.09f}, {0.20f, 0.77f, 0.09f}, bone);
  box(m, {-0.30f, 1.18f, -0.72f}, {-0.22f, 1.27f, -0.09f}, bone);               // left arm, out
  box(m, {0.22f, 1.18f, -0.46f}, {0.30f, 1.27f, -0.09f}, bone);                 // right, drawn
  box(m, {-0.31f, 1.17f, -0.46f}, {-0.21f, 1.28f, -0.38f}, shade);              // elbows
  box(m, {0.21f, 1.17f, -0.30f}, {0.31f, 1.28f, -0.23f}, shade);
  box(m, {0.21f, 1.17f, -0.55f}, {0.31f, 1.28f, -0.46f}, bone);                 // right hand
  box(m, {-0.32f, 0.96f, -0.82f}, {-0.26f, 1.36f, -0.76f}, wood);               // the bow,
  for (float y : {1.34f, 0.84f})                                                // curving
    box(m, {-0.318f, y, -0.775f}, {-0.262f, y + 0.14f, -0.715f}, wood);         // back to
  for (float y : {1.46f, 0.80f})                                                // its tips
    box(m, {-0.316f, y, -0.73f}, {-0.264f, y + 0.06f, -0.65f}, wood);
  box(m, {-0.297f, 0.85f, -0.675f}, {-0.277f, 1.47f, -0.655f}, string);
  for (int side : {-1, 1}) { // legs, knees and feet, all swinging from the hip
    const float x = side < 0 ? -0.16f : 0.06f;
    auto part = [&](glm::vec3 lo, glm::vec3 hi, glm::vec3 c) {
      ModelBox &b = box(m, lo, hi, c);
      b.swing = -side;
      b.pivot_y = 0.70f;
    };
    part({x, 0.06f, -0.05f}, {x + 0.10f, 0.66f, 0.05f}, bone);
    part({x - 0.012f, 0.32f, -0.062f}, {x + 0.112f, 0.40f, 0.062f}, shade);
    part({x - 0.012f, 0.00f, -0.15f}, {x + 0.112f, 0.06f, 0.07f}, bone);
  }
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
  addWalkerBody(d.model, wrap, wrap, wrap, band, eye);
  d.model.push_back({{-0.26f, 1.42f, -0.26f}, {0.52f, 0.06f, 0.52f}, band});     // wrap bands
  d.model.push_back({{-0.26f, 0.92f, -0.14f}, {0.52f, 0.06f, 0.28f}, band});
  for (float y : {0.24f, 0.50f}) // round each leg
    for (int side : {-1, 1}) {
      const float x = side < 0 ? -0.235f : 0.005f;
      ModelBox &b = box(d.model, {x, y + (side < 0 ? 0.0f : 0.06f), -0.12f},
                        {x + 0.23f, y + (side < 0 ? 0.06f : 0.12f), 0.12f}, band);
      b.swing = -side;
      b.pivot_y = 0.70f;
    }
  box(d.model, {-0.26f, 1.73f, -0.26f}, {0.26f, 1.77f, 0.26f}, band);            // head wraps
  box(d.model, {-0.26f, 1.34f, -0.26f}, {0.10f, 1.38f, 0.26f}, band);
  box(d.model, {-0.255f, 1.10f, -0.135f}, {0.10f, 1.15f, 0.135f}, band);
  box(d.model, {-0.10f, 0.76f, -0.135f}, {0.255f, 0.81f, 0.135f}, band);
  both(d.model, {0.245f, 1.115f, -0.44f}, {0.375f, 1.285f, -0.38f}, band);        // arm wraps
  both(d.model, {0.256f, 1.126f, -0.64f}, {0.364f, 1.274f, -0.59f}, band);
  box(d.model, {-0.33f, 0.86f, -0.62f}, {-0.29f, 1.132f, -0.58f}, wrap);          // loose ends
  box(d.model, {0.30f, 0.96f, -0.36f}, {0.34f, 1.12f, -0.32f}, band);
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
  const float z0 = -len / 2, h = height * 0.8f, y0 = height * 0.1f;
  auto &m = d.model;
  const glm::vec3 belly = glm::mix(look.body, glm::vec3(1.0f), 0.5f);
  // One length of body: a pale belly, then the sides, then a dark back.
  auto section = [&](float from, float to, float half, float low, float high) {
    const float za = z0 + len * from, zb = z0 + len * to;
    const float ya = y0 + h * low, yb = y0 + h * high, tall = yb - ya;
    box(m, {-half, ya, za}, {half, ya + tall * 0.25f, zb}, belly);
    box(m, {-half, ya + tall * 0.25f, za}, {half, yb - tall * 0.25f, zb}, look.body);
    box(m, {-half, yb - tall * 0.25f, za}, {half, yb, zb}, look.dark);
  };
  // Snout, shoulders and tail end: thin at both ends, deep in the middle.
  section(0.00f, 0.16f, w * 0.34f, 0.20f, 0.80f);
  section(0.16f, 0.66f, w * 0.50f, 0.02f, 1.00f);
  section(0.66f, 0.86f, w * 0.34f, 0.18f, 0.82f);
  section(0.86f, 1.00f, w * 0.18f, 0.32f, 0.68f);
  box(m, {-w * 0.06f, y0 + h, z0 + len * 0.28f}, {w * 0.06f, y0 + h * 1.22f, z0 + len * 0.62f},
      look.fin); // top fin
  box(m, {-w * 0.06f, y0 + h * 1.22f, z0 + len * 0.46f},
      {w * 0.06f, y0 + h * 1.36f, z0 + len * 0.66f}, look.fin);
  box(m, {-w * 0.06f, y0 - h * 0.14f, z0 + len * 0.40f},
      {w * 0.06f, y0 + h * 0.02f, z0 + len * 0.56f}, look.fin); // bottom fin
  // A forked tail, swept from where it leaves the body.
  auto tail = [&](float from, float to, float low, float high) {
    ModelBox &b = box(m, {-w * 0.07f, y0 + h * low, z0 + len * from},
                      {w * 0.07f, y0 + h * high, z0 + len * to}, look.fin);
    b.wag = true;
    b.sweep_z = z0 + len;
  };
  tail(1.00f, 1.10f, 0.28f, 0.72f);
  tail(1.10f, 1.34f, 0.60f, 1.02f);
  tail(1.10f, 1.34f, -0.02f, 0.40f);
  // The eyes: a white ring with a dark middle on each side of the snout.
  const float side = w * 0.34f;
  both(m, {side, y0 + h * 0.44f, z0 + len * 0.02f}, {side + 0.006f, y0 + h * 0.70f, z0 + len * 0.15f},
       kGlint);
  both(m, {side + 0.004f, y0 + h * 0.48f, z0 + len * 0.04f},
       {side + 0.012f, y0 + h * 0.64f, z0 + len * 0.11f}, kEyeBlack);
  box(m, {-w * 0.22f, y0 + h * 0.34f, z0 - 0.006f}, {w * 0.22f, y0 + h * 0.42f, z0 + 0.004f},
      look.dark); // mouth
  both(m, {w * 0.50f, y0 + h * 0.24f, z0 + len * 0.28f},
       {w * 0.50f + 0.05f, y0 + h * 0.30f, z0 + len * 0.48f}, look.fin); // side fins
  // Spots on each flank.
  for (float z : {0.34f, 0.52f})
    for (float x : {-w * 0.5f - 0.006f, w * 0.5f - 0.014f}) {
      ModelBox &spot = box(m, {x, y0 + h * 0.36f, z0 + len * z},
                           {x + 0.02f, y0 + h * 0.60f, z0 + len * (z + 0.09f)}, look.spot);
      spot.glow = look.glowing_spots;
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
  const glm::vec3 rim{0.80f, 0.62f, 0.38f};
  EntityTypeDef d{"Boat", 0.45f, 0.6f, 0, 0, 0.0f,
                  {{{-0.5f, 0.0f, -0.8f}, {1.0f, 0.12f, 1.6f}, dark},   // bottom
                   {{-0.5f, 0.12f, -0.8f}, {0.1f, 0.38f, 1.6f}, wood},  // sides
                   {{0.4f, 0.12f, -0.8f}, {0.1f, 0.38f, 1.6f}, wood},
                   {{-0.4f, 0.12f, -0.8f}, {0.8f, 0.38f, 0.1f}, wood},  // bow
                   {{-0.4f, 0.12f, 0.7f}, {0.8f, 0.38f, 0.1f}, wood},   // stern
                   {{-0.4f, 0.2f, -0.4f}, {0.8f, 0.06f, 0.2f}, seat},   // front seat
                   {{-0.4f, 0.2f, 0.2f}, {0.8f, 0.06f, 0.2f}, seat}},   // back seat
                  nullptr, {}, {}};
  auto &m = d.model;
  box(m, {-0.34f, 0.08f, -0.92f}, {0.34f, 0.48f, -0.80f}, wood);       // the bow comes
  box(m, {-0.18f, 0.16f, -1.02f}, {0.18f, 0.52f, -0.92f}, wood);       // to a point
  box(m, {-0.05f, 0.20f, -1.07f}, {0.05f, 0.64f, -1.02f}, dark);       // stem post
  both(m, {0.37f, 0.50f, -0.80f}, {0.53f, 0.55f, 0.80f}, rim);         // gunwales
  box(m, {-0.37f, 0.50f, -0.82f}, {0.37f, 0.55f, -0.69f}, rim);
  box(m, {-0.37f, 0.50f, 0.69f}, {0.37f, 0.55f, 0.82f}, rim);
  both(m, {0.50f, 0.26f, -0.79f}, {0.515f, 0.32f, 0.79f}, dark);       // a plank line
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
