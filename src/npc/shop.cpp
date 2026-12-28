#include "npc/shop.hpp"
#include "item/item.hpp"
#include "item/recipes.hpp"
#include "npc/villager.hpp"
#include <algorithm>

namespace {

using I = ItemId;

ItemId block(BlockType b) { return itemForBlock(b); }

ItemId localLog(BiomeType biome) {
  switch (biome) {
  case BiomeType::TAIGA:
  case BiomeType::TUNDRA:   return block(BlockType::PINE_LOG);
  case BiomeType::TROPICAL: return block(BlockType::PALM_LOG);
  case BiomeType::CHERRY:   return block(BlockType::CHERRY_LOG);
  default:                  return block(BlockType::OAK_LOG);
  }
}

// Something each land has that the others don't: every job there sells it.
Offer localGood(BiomeType biome) {
  switch (biome) {
  case BiomeType::MOUNTAIN:      return {{block(BlockType::STONE_BRICKS), 16}, 14, 0};
  case BiomeType::DESERT:        return {{block(BlockType::SANDSTONE), 16}, 10, 0};
  case BiomeType::TROPICAL:      return {{I::SEA_SHELL, 4}, 12, 0};
  case BiomeType::CHERRY:        return {{I::SWEET_PETALS, 4}, 12, 0};
  case BiomeType::FOREST:        return {{block(BlockType::BROWN_MUSHROOM), 4}, 12, 0};
  case BiomeType::TAIGA:         return {{I::BERRIES, 8}, 10, 0};
  case BiomeType::TUNDRA:        return {{block(BlockType::SNOW_BRICKS), 16}, 12, 0};
  case BiomeType::SAVANNA:       return {{I::FEATHER, 4}, 8, 0};
  case BiomeType::SWAMP:         return {{block(BlockType::LILY_PAD), 4}, 8, 0};
  case BiomeType::BAMBOO_FOREST: return {{block(BlockType::BAMBOO), 8}, 8, 0};
  default:                       return {{block(BlockType::DAISY), 4}, 4, 0};
  }
}

} // namespace

std::vector<Offer> shopOffers(uint32_t variant) {
  const BiomeType biome = villagerBiome(variant);
  std::vector<Offer> offers;
  switch (villagerRole(variant)) {
  case VillagerRole::Farmer:
    offers = {{{I::WHEAT_SEEDS, 8}, 6, 0},       {{I::CARROT_SEEDS, 8}, 8, 0},
              {{I::STRAWBERRY_SEEDS, 4}, 8, 0},  {{I::COMPOST, 4}, 8, 0},
              {{I::STONE_HOE, 1}, 15, 0},        {{I::WATERING_CAN, 1}, 40, 0},
              {{I::BREAD, 2}, 8, 2},             {{I::EGG, 4}, 10, 3},
              {{I::MILK, 1}, 6, 2},              {{I::WHEAT, 8}, 0, 8},
              {{I::CARROT, 8}, 0, 8},            {{I::STRAWBERRY, 8}, 0, 10}};
    break;
  case VillagerRole::Woodcutter:
    offers = {{{localLog(biome), 8}, 16, 4},          {{I::STICKS, 16}, 8, 0},
              {{I::CHARCOAL, 4}, 10, 3},              {{block(BlockType::TORCH), 8}, 8, 0},
              {{I::STONE_AXE, 1}, 20, 0},             {{I::IRON_AXE, 1}, 90, 0},
              {{I::WOODEN_DOOR, 2}, 12, 0},           {{I::WHITE_BED, 1}, 30, 0}};
    break;
  case VillagerRole::Fisher:
    offers = {{{I::FISHING_ROD, 1}, 25, 0},        {{I::BOAT, 1}, 30, 0},
              {{I::COOKED_PEBBLEFISH, 2}, 14, 0},  {{I::RAW_PEBBLEFISH, 4}, 0, 8},
              {{I::RAW_SUNFIN, 2}, 0, 8},          {{I::RAW_GLOWFIN, 1}, 0, 10},
              {{I::SEA_SHELL, 4}, 0, 6}};
    break;
  case VillagerRole::Herbalist:
    offers = {{{I::BERRIES, 8}, 10, 3},                  {{I::MUSHROOM_STEW, 1}, 10, 0},
              {{I::PANCAKES, 2}, 20, 0},                 {{I::COOKED_MEAT, 2}, 14, 0},
              {{I::WOOL, 4}, 16, 4},                     {{I::FEATHER, 4}, 8, 3},
              {{I::SWEET_PETALS, 4}, 12, 6},             {{block(BlockType::RED_MUSHROOM), 4}, 0, 6},
              {{block(BlockType::BROWN_MUSHROOM), 4}, 12, 6}};
    break;
  case VillagerRole::Tinker:
    offers = {{{block(BlockType::TORCH), 8}, 8, 0},  {{I::COAL, 8}, 16, 6},
              {{I::COPPER_INGOT, 1}, 12, 3},         {{I::IRON_INGOT, 1}, 18, 5},
              {{I::GOLD_INGOT, 1}, 25, 8},           {{I::RUBY, 1}, 80, 20},
              {{I::EMERALD, 1}, 80, 20},             {{I::DIAMOND, 1}, 150, 40},
              {{I::STONE_PICKAXE, 1}, 20, 0},        {{I::IRON_PICKAXE, 1}, 100, 0},
              {{I::IRON_SWORD, 1}, 90, 0},           {{I::ARROW, 16}, 14, 0},
              {{I::BONE, 4}, 0, 6},                  {{block(BlockType::GLASS), 8}, 10, 0}};
    break;
  }
  const Offer local = localGood(biome);
  if (std::ranges::none_of(offers, [&](const Offer &o) { return o.lot.id == local.lot.id; }))
    offers.push_back(local);
  return offers;
}

namespace {

// Everything a trader might offer. What they ask for mostly has to be
// gathered, hunted, fished or grown.
const std::vector<Recipe> &swapPool() {
  static const std::vector<Recipe> pool{
      {{I::TREASURE_KEY, 1}, {{{I::SEA_SHELL}, 6}, {{I::SWEET_PETALS}, 6}}},
      {{I::DIAMOND, 1}, {{{I::BONE}, 16}, {{I::FEATHER}, 8}}},
      {{I::EMERALD, 1}, {{{I::SOGGY_BOOT}, 3}}},
      {{I::RUBY, 1}, {{{block(BlockType::RED_MUSHROOM)}, 16}, {{I::BERRIES}, 16}}},
      {{I::ARROW, 32}, {{{I::BONE}, 8}}},
      {{I::BOW, 1}, {{{I::FEATHER}, 6}, {{I::BREAD}, 4}}},
      {{block(BlockType::GLOWSTONE), 4}, {{{I::COOKED_GLOWFIN}, 3}}},
      {{I::IRON_CHESTPLATE, 1}, {{{I::WOOL}, 12}, {{I::COOKED_MEAT}, 8}}},
      {{I::GOLD_HELMET, 1}, {{{I::CARROT}, 16}, {{I::STRAWBERRY}, 16}}},
      {{I::IRON_BOOTS, 1}, {{{I::EGG}, 8}, {{I::MILK}, 4}}},
      {{I::DIAMOND_PICKAXE, 1}, {{{I::RUBY}, 3}, {{I::EMERALD}, 3}}},
  };
  return pool;
}

} // namespace

bool isTrader(uint32_t variant) { return (villagerSeed(variant) >> 20) % 3 == 0; }

std::vector<Recipe> swapOffers(uint32_t variant) {
  if (!isTrader(variant)) return {};
  const std::vector<Recipe> &pool = swapPool();
  const uint32_t h = villagerSeed(variant) * 2654435761u;
  const size_t first = (h >> 8) % pool.size();
  const size_t second = (first + 1 + (h >> 20) % (pool.size() - 1)) % pool.size();
  return {pool[first], pool[second]};
}

std::optional<Inventory> buyLot(const Offer &offer, const Inventory &inventory) {
  if (!offer.buy) return std::nullopt;
  Inventory after = inventory;
  if (!after.add(offer.lot).empty()) return std::nullopt;
  return after;
}

std::optional<Inventory> sellLot(const Offer &offer, const Inventory &inventory) {
  if (!offer.sell || countOf(inventory, {{offer.lot.id}, offer.lot.count}) < offer.lot.count)
    return std::nullopt;
  Inventory after = inventory;
  int left = offer.lot.count; // storage first, so what's in hand goes last
  for (int i = kInventorySlots - 1; i >= 0 && left > 0; --i) {
    const ItemStack &s = after.slot(i);
    if (s.id == offer.lot.id && s.enchant == Enchant::None) // countOf leaves them out too
      left -= after.take(i, static_cast<uint16_t>(std::min<int>(left, s.count))).count;
  }
  return after;
}
