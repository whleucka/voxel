#pragma once

#include "item/item.hpp"
#include <array>
#include <cstdint>
#include <optional>

// Armor: what piece, what it's made of and how many armor points it holds.
// A piece's points are its durability: ItemStack::wear counts the ones spent,
// a point for each hit it blocks, and at none left it stays on but protects
// nothing until repaired. What it blocks is its defense (Inventory::defense).

enum class ArmorPiece : uint8_t { Helmet, Chestplate, Leggings, Gloves, Boots };
// In order of strength, which is the order of their items.
enum class ArmorMaterial : uint8_t { Copper, Gold, Iron, Emerald, Ruby, Diamond };

constexpr int kArmorPieces = 5;
constexpr int kArmorMaterials = 6;

struct Armor {
  ArmorMaterial material = ArmorMaterial::Copper;
  ArmorPiece piece = ArmorPiece::Helmet;
};

// What a player has on, by ArmorPiece (NONE: nothing): all others need to see.
using ArmorLook = std::array<ItemId, kArmorPieces>;

// Items run material by material, each in ArmorPiece order.
inline std::optional<Armor> armorOf(ItemId id) {
  if (id < ItemId::COPPER_HELMET || id > ItemId::DIAMOND_BOOTS) return std::nullopt;
  const int i = static_cast<int>(id) - static_cast<int>(ItemId::COPPER_HELMET);
  return Armor{static_cast<ArmorMaterial>(i / kArmorPieces),
               static_cast<ArmorPiece>(i % kArmorPieces)};
}

inline ItemId armorItem(ArmorMaterial material, ArmorPiece piece) {
  return static_cast<ItemId>(static_cast<int>(ItemId::COPPER_HELMET) +
                             static_cast<int>(material) * kArmorPieces + static_cast<int>(piece));
}

// The points of a fresh piece (0 for anything that isn't armor). A full set:
// copper 110, gold 165, iron 220, emerald and ruby 330, diamond 440.
inline int armorPoints(ItemId id) {
  const std::optional<Armor> a = armorOf(id);
  if (!a) return 0;
  constexpr std::array<int, kArmorPieces> kWeight = {4, 8, 6, 2, 2};
  constexpr std::array<int, kArmorMaterials> kHalves = {2, 3, 4, 6, 6, 8};
  return kWeight[static_cast<int>(a->piece)] * kHalves[static_cast<int>(a->material)] * 5 / 2;
}

// Defense comes from the points a piece holds when whole: one for every
// kPointsPerDefense, rounded, over all worn pieces with points left. A full
// set: copper 4, gold 7, iron 9, emerald and ruby 13, diamond 18.
constexpr int kPointsPerDefense = 25;

// The ingot or gem a material's armor is made and repaired with.
inline ItemId armorIngredient(ArmorMaterial material) {
  constexpr std::array<ItemId, kArmorMaterials> kItems = {
      ItemId::COPPER_INGOT, ItemId::GOLD_INGOT, ItemId::IRON_INGOT,
      ItemId::EMERALD,      ItemId::RUBY,       ItemId::DIAMOND};
  return kItems[static_cast<int>(material)];
}

// How many of them a new piece takes.
inline int armorCost(ArmorPiece piece) {
  constexpr std::array<int, kArmorPieces> kCost = {5, 8, 7, 4, 4};
  return kCost[static_cast<int>(piece)];
}
