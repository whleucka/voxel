#include "npc/villager.hpp"
#include "npc/shop.hpp"
#include "entity/player_model.hpp"

namespace {

constexpr std::string_view kBoyNames[] = {
    "Bramble", "Alder",  "Barnaby", "Ivo",    "Otto",      "Pip",  "Quill",
    "Rowan",   "Umber",  "Basil",   "Elm",    "Gus",       "Jory", "Kit",
    "Linden",  "Nim",    "Rusk",    "Thistle", "Peregrine", "Ziggy",
};
constexpr std::string_view kGirlNames[] = {
    "Poppy",   "Juniper", "Clover",  "Fern",   "Hazel",  "Mabel",    "Nettle",
    "Sorrel",  "Tansy",   "Wren",    "Dilly",  "Figgy",  "Heather",  "Inky",
    "Marigold", "Olive",  "Saffron", "Ursa",   "Willow", "Yarrow",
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
  const uint32_t seed = villagerSeed(variant);
  return villagerGirl(variant) ? kGirlNames[seed % std::size(kGirlNames)]
                               : kBoyNames[seed % std::size(kBoyNames)];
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
  look.figure = villagerGirl(variant) ? kFigureGirl : 0;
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
  // with a pocket. The body's front is at z = -0.13, and the girl's is the
  // narrower (player_model.cpp).
  const float fit = villagerGirl(variant) ? 0.44f / 0.52f : 1.0f;
  auto worn = [&](glm::vec3 at, glm::vec3 size, glm::vec3 colour) {
    model.push_back({{at.x * fit, at.y, at.z}, {size.x * fit, size.y, size.z}, colour});
  };
  constexpr glm::vec3 kApron[kVillagerRoles] = {{0.80f, 0.68f, 0.48f},  // farmer: canvas
                                                {0.66f, 0.45f, 0.24f},  // woodcutter: leather
                                                {0.35f, 0.62f, 0.75f},  // fisher
                                                {0.90f, 0.90f, 0.84f},  // herbalist: linen
                                                {0.52f, 0.52f, 0.58f}}; // tinker
  const glm::vec3 cloth = kApron[static_cast<int>(villagerRole(variant))];
  const glm::vec3 trim = cloth * 0.65f;
  for (const float x : {-0.14f, 0.09f})
    worn({x, 1.24f, -0.145f}, {0.05f, 0.16f, 0.015f}, trim);  // straps
  worn({-0.14f, 1.02f, -0.15f}, {0.28f, 0.22f, 0.02f}, cloth);  // bib
  worn({-0.265f, 0.96f, -0.155f}, {0.53f, 0.06f, 0.31f}, trim); // waist tie
  worn({-0.21f, 0.56f, -0.165f}, {0.42f, 0.40f, 0.02f}, cloth); // skirt
  worn({-0.12f, 0.70f, -0.175f}, {0.24f, 0.13f, 0.01f}, trim);  // pocket
  if (isTrader(variant)) { // a full pack on their back (+Z), under long hair
    const bool girl = villagerGirl(variant);
    const float low = girl ? 0.76f : 0.84f, tall = girl ? 0.31f : 0.48f;
    worn({-0.20f, low, 0.13f}, {0.40f, tall, 0.20f}, {0.50f, 0.34f, 0.20f});
    worn({-0.22f, low + tall, 0.11f}, {0.44f, 0.12f, 0.24f}, {0.62f, 0.20f, 0.18f}); // bedroll
    worn({-0.14f, low + 0.05f, 0.33f}, {0.28f, 0.16f, 0.04f}, {0.36f, 0.24f, 0.14f}); // pocket
  }
  return model;
}
