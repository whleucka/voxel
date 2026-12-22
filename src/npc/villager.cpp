#include "npc/villager.hpp"
#include "npc/shop.hpp"
#include "entity/player_model.hpp"

namespace {

constexpr std::string_view kNames[] = {
    "Bramble", "Poppy",  "Alder",  "Juniper", "Barnaby", "Clover", "Fern",    "Hazel",
    "Ivo",     "Mabel",  "Nettle", "Otto",    "Pip",     "Quill",  "Rowan",   "Sorrel",
    "Tansy",   "Umber",  "Wren",   "Yarrow",  "Basil",   "Dilly",  "Elm",     "Figgy",
    "Gus",     "Heather", "Inky",  "Jory",    "Kit",     "Linden", "Marigold", "Nim",
    "Olive",   "Peregrine", "Rusk", "Saffron", "Thistle", "Ursa",  "Willow",  "Ziggy",
};

struct Clothes { glm::vec3 shirt, hat; };
// By BiomeType, in its order.
constexpr Clothes kClothes[] = {
    {{0.35f, 0.55f, 0.25f}, {0.85f, 0.72f, 0.35f}}, // plains: green, straw
    {{0.45f, 0.40f, 0.38f}, {0.55f, 0.20f, 0.18f}}, // mountain
    {{0.90f, 0.82f, 0.62f}, {0.95f, 0.93f, 0.85f}}, // desert: pale, against the sun
    {{0.20f, 0.35f, 0.60f}, {0.85f, 0.85f, 0.90f}}, // ocean
    {{0.95f, 0.45f, 0.25f}, {0.30f, 0.65f, 0.35f}}, // tropical
    {{0.92f, 0.60f, 0.70f}, {0.98f, 0.82f, 0.86f}}, // cherry
    {{0.28f, 0.40f, 0.22f}, {0.45f, 0.30f, 0.16f}}, // forest
    {{0.55f, 0.18f, 0.16f}, {0.35f, 0.25f, 0.18f}}, // taiga
    {{0.75f, 0.85f, 0.95f}, {0.55f, 0.40f, 0.30f}}, // tundra: furs
    {{0.78f, 0.50f, 0.20f}, {0.60f, 0.45f, 0.22f}}, // savanna
    {{0.38f, 0.40f, 0.28f}, {0.25f, 0.30f, 0.20f}}, // swamp
    {{0.45f, 0.62f, 0.40f}, {0.80f, 0.75f, 0.45f}}, // bamboo forest
};

} // namespace

std::string_view villagerName(uint32_t variant) {
  return kNames[villagerSeed(variant) % std::size(kNames)];
}

std::string_view villagerJob(VillagerRole role) {
  constexpr std::string_view kJobs[kVillagerRoles] = {"Farmer", "Woodcutter", "Fisher",
                                                      "Herbalist", "Tinker"};
  return kJobs[static_cast<int>(role) % kVillagerRoles];
}

std::string villagerTitle(uint32_t variant) {
  return std::string(villagerName(variant)) + " the " +
         std::string(villagerJob(villagerRole(variant)));
}

std::vector<ModelBox> villagerModel(uint32_t variant) {
  const uint32_t seed = villagerSeed(variant);
  const Clothes &clothes = kClothes[static_cast<int>(villagerBiome(variant))];
  PlayerLook look;
  look.figure = (seed >> 4) & 1;
  look.hair = static_cast<uint8_t>((seed >> 5) % lookSwatches(LookPart::Hair).size());
  look.skin = static_cast<uint8_t>((seed >> 9) % lookSwatches(LookPart::Skin).size());
  look.eyes = static_cast<uint8_t>((seed >> 12) % lookSwatches(LookPart::Eyes).size());
  ResolvedLook resolved = resolveLook(look, villagerName(variant));
  resolved.shirt = clothes.shirt;
  std::vector<ModelBox> model = playerModel(resolved);

  // A hat for the land.
  model.push_back({{-0.34f, 1.74f, -0.34f}, {0.68f, 0.05f, 0.68f}, clothes.hat});
  model.push_back({{-0.25f, 1.79f, -0.25f}, {0.50f, 0.12f, 0.50f}, clothes.hat});

  // An apron for the job: straps, bib, a tie round the waist, and a skirt
  // with a pocket. The body's front is at z = -0.13.
  constexpr glm::vec3 kApron[kVillagerRoles] = {{0.80f, 0.68f, 0.48f},  // farmer: canvas
                                                {0.66f, 0.45f, 0.24f},  // woodcutter: leather
                                                {0.35f, 0.62f, 0.75f},  // fisher
                                                {0.90f, 0.90f, 0.84f},  // herbalist: linen
                                                {0.52f, 0.52f, 0.58f}}; // tinker
  const glm::vec3 cloth = kApron[static_cast<int>(villagerRole(variant))];
  const glm::vec3 trim = cloth * 0.65f;
  for (const float x : {-0.14f, 0.09f})
    model.push_back({{x, 1.24f, -0.145f}, {0.05f, 0.16f, 0.015f}, trim});  // straps
  model.push_back({{-0.14f, 1.02f, -0.15f}, {0.28f, 0.22f, 0.02f}, cloth});  // bib
  model.push_back({{-0.265f, 0.96f, -0.155f}, {0.53f, 0.06f, 0.31f}, trim}); // waist tie
  model.push_back({{-0.21f, 0.56f, -0.165f}, {0.42f, 0.40f, 0.02f}, cloth}); // skirt
  model.push_back({{-0.12f, 0.70f, -0.175f}, {0.24f, 0.13f, 0.01f}, trim});  // pocket
  if (isTrader(variant)) { // a full pack on their back (+Z)
    model.push_back({{-0.20f, 0.84f, 0.13f}, {0.40f, 0.48f, 0.20f}, {0.50f, 0.34f, 0.20f}});
    model.push_back({{-0.22f, 1.32f, 0.11f}, {0.44f, 0.12f, 0.24f}, {0.62f, 0.20f, 0.18f}}); // bedroll
    model.push_back({{-0.14f, 0.90f, 0.33f}, {0.28f, 0.18f, 0.04f}, {0.36f, 0.24f, 0.14f}}); // pocket
  }
  return model;
}
