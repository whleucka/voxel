#pragma once

#include "item/item.hpp"
#include <array>
#include <cstdint>
#include <optional>

// Armor: what piece, what it's made of and how many armor points it holds.
// A piece's points are its durability: ItemStack::wear counts the ones spent,
// and at none left it stays on but protects nothing until repaired.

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
// copper 22, gold 33, iron 44, emerald and ruby 66, diamond 88.
inline int armorPoints(ItemId id) {
  const std::optional<Armor> a = armorOf(id);
  if (!a) return 0;
  constexpr std::array<int, kArmorPieces> kWeight = {4, 8, 6, 2, 2};
  constexpr std::array<int, kArmorMaterials> kHalves = {2, 3, 4, 6, 6, 8};
  return kWeight[static_cast<int>(a->piece)] * kHalves[static_cast<int>(a->material)] / 2;
}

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
