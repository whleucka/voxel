#pragma once

#include "core/constants.hpp"
#include "item/armor.hpp"
#include "item/item_stack.hpp"
#include <array>
#include <cstdint>

constexpr int kStorageSlots = 30; // 3 rows of 10 below the hotbar
constexpr int kInventorySlots = kHotbarSlots + kStorageSlots;
// The slot ids of what's worn, one per ArmorPiece, clear of the inventory's
// own and of a container's (kContainerSlot0).
constexpr int kArmorSlot0 = 100;

// Puts an ingot or gem to damaged armor made of it, using one up and giving
// back half the piece's points (rounded up). False, changing nothing, if
// that isn't what these two are. Wherever the two stacks are.
bool repairArmor(ItemStack &material, ItemStack &armor);

// A player's items. Slots 0..kHotbarSlots-1 are the hotbar, the rest are
// storage, and the armor slots (kArmorSlot0..) hold what they're wearing;
// add() never fills those and they take only their own piece. Pure logic: the Game owns one per player and is the only thing
// that changes it.
class Inventory {
public:
  using Slots = std::array<ItemStack, kInventorySlots>;

  using ArmorSlots = std::array<ItemStack, kArmorPieces>;

  static bool armorSlot(int i) { return i >= kArmorSlot0 && i < kArmorSlot0 + kArmorPieces; }
  static bool validSlot(int i) { return (i >= 0 && i < kInventorySlots) || armorSlot(i); }
  // Whether this item may be put in this slot.
  static bool accepts(int slot, ItemId id);

  const Slots &slots() const { return slots_; }
  const ArmorSlots &armor() const { return armor_; }
  const ItemStack &slot(int i) const {
    return armorSlot(i) ? armor_[i - kArmorSlot0] : slots_.at(i);
  }

  // Armor points: those left in what's worn, and what it holds when whole.
  int armorLeft() const;
  int armorMax() const;
  // Spends armor points on a hit, a point at a time from the least worn
  // piece, and returns the damage that got through. A point soaks `cover`
  // twentieths of damage; what a hit doesn't use of its last point is kept
  // for the next.
  int absorb(int damage, int cover = 20);
  void set(int i, ItemStack s);

  // Tops up matching stacks first, then fills empty slots, both in slot
  // order (so the hotbar before storage). Returns what didn't fit.
  ItemStack add(ItemStack stack);

  // Removes up to n from a slot and returns them.
  ItemStack take(int i, uint16_t n);

  // Moves count items (0 = the whole stack) from one slot to another:
  // into an empty slot, merged onto the same item (remainder stays), or
  // swapped with a different item when moving the whole stack. Moving an ingot
  // or gem onto damaged armor made of it repairs it, using one up. Returns
  // false, leaving everything unchanged, for anything else.
  bool move(int from, int to, uint16_t count);

private:
  Slots slots_{};
  ArmorSlots armor_{};
  int cover_left = 0; // of the last point spent, in twentieths

  ItemStack &ref(int i) { return armorSlot(i) ? armor_[i - kArmorSlot0] : slots_[i]; }
};

// The items worn, for others to see.
inline ArmorLook wornBy(const Inventory::ArmorSlots &armor) {
  ArmorLook look{};
  for (int i = 0; i < kArmorPieces; ++i) look[i] = armor[i].id;
  return look;
}
