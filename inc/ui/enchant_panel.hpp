#pragma once

#include "inventory/inventory.hpp"
#include "item/enchant.hpp"
#include <vector>

// What the Enchanting Table's panel shows. Pure, with the same rules the Game
// checks, so a bright row is one the Game will accept.
//
// The item on the table never leaves the inventory: the panel only marks a
// slot, so walking away can't lose it.
struct EnchantRow {
  Enchant enchant = Enchant::None;
  bool known = false;      // false: a "???" row
  bool fits = false;       // goes on the item on the table
  bool on = false;         // is already on it
  bool affordable = false; // the ingredients are there (always, in creative)
  bool canEnchant() const { return known && fits && !on && affordable; }
};

// With an item on the table, those that fit it first; otherwise all of them.
// Known before "???" in each part. `item` may be empty (nothing on the table).
std::vector<EnchantRow> enchantRows(const SeenItems &seen, bool creative,
                                    const Inventory &inventory, const ItemStack &item);
