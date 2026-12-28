#include "inventory/inventory.hpp"
#include "item/enchant.hpp"
#include <algorithm>
#include <utility>

void Inventory::set(int i, ItemStack s) {
  if (!validSlot(i) || (!s.empty() && !accepts(i, s.id))) return;
  ref(i) = s.empty() ? ItemStack{} : s;
}

ItemStack Inventory::add(ItemStack stack) {
  if (stack.empty()) return {};

  for (ItemStack &s : slots_) {
    if (stack.empty()) break;
    if (!s.empty() && s.id == stack.id) mergeInto(s, stack);
  }
  for (ItemStack &s : slots_) {
    if (stack.empty()) break;
    if (s.empty()) mergeInto(s, stack);
  }
  return stack;
}

ItemStack Inventory::take(int i, uint16_t n) {
  if (!validSlot(i)) return {};
  return split(ref(i), n);
}

bool Inventory::move(int from, int to, uint16_t count) {
  if (!validSlot(from) || !validSlot(to) || from == to) return false;
  ItemStack &src = ref(from);
  ItemStack &dst = ref(to);
  if (src.empty()) return false;

  if (repairItem(src, dst)) return true;

  // Armor slots take only their own piece, coming or going in a swap.
  if (!accepts(to, src.id) || (!dst.empty() && !accepts(from, dst.id))) return false;
  return moveStack(src, dst, count);
}

bool repairArmor(ItemStack &material, ItemStack &armor) {
  const std::optional<Armor> a = armorOf(armor.id);
  if (!a || armor.wear == 0 || material.empty() || material.id != armorIngredient(a->material))
    return false;
  armor.wear = 0; // good as new
  split(material, 1);
  return true;
}

bool repairItem(ItemStack &material, ItemStack &item) {
  if (repairArmor(material, item)) return true;
  if (material.empty() || item.wear == 0 ||
      std::ranges::count(toolMenders(item), material.id) == 0)
    return false;
  item.wear = 0;
  split(material, 1);
  return true;
}

bool Inventory::accepts(int slot, ItemId id) {
  if (!armorSlot(slot)) return true;
  const std::optional<Armor> a = armorOf(id);
  return a && static_cast<int>(a->piece) == slot - kArmorSlot0;
}

int Inventory::armorLeft() const {
  int n = 0;
  for (const ItemStack &s : armor_) n += std::max(0, armorPoints(s.id) - s.wear);
  return n;
}

int Inventory::armorMax() const {
  int n = 0;
  for (const ItemStack &s : armor_) n += armorPoints(s.id);
  return n;
}

int Inventory::defense() const {
  int points = 0;
  for (const ItemStack &s : armor_)
    if (armorPoints(s.id) > s.wear) points += armorPoints(s.id);
  return (points + kPointsPerDefense / 2) / kPointsPerDefense;
}

bool Inventory::wearArmor() {
  ItemStack *best = nullptr;
  int best_left = 0, best_max = 1;
  for (ItemStack &s : armor_) {
    const int max = armorPoints(s.id), left = max - s.wear;
    if (left <= 0) continue;
    // The fuller fraction, or of two as full, the bigger piece.
    const int order = left * best_max - best_left * max;
    if (!best || order > 0 || (order == 0 && max > best_max)) {
      best = &s;
      best_left = left;
      best_max = max;
    }
  }
  if (!best) return false;
  ++best->wear;
  return true;
}
