#include "ui/enchant_panel.hpp"
#include <algorithm>

std::vector<EnchantRow> enchantRows(const SeenItems &seen, bool creative,
                                    const Inventory &inventory, const ItemStack &item) {
  std::vector<EnchantRow> rows;
  for (const EnchantDef &def : enchants()) {
    EnchantRow row;
    row.enchant = def.id;
    row.known = creative || knowsEnchant(def.id, seen);
    row.fits = !item.empty() && enchantFits(def.id, item.id);
    row.on = !item.empty() && item.enchant == def.id;
    row.affordable = creative || timesAffordable(Recipe{{}, def.needs}, inventory) > 0;
    rows.push_back(row);
  }
  auto order = [](const EnchantRow &r) { return (r.fits ? 0 : 2) + (r.known ? 0 : 1); };
  std::ranges::stable_sort(rows, {}, order);
  return rows;
}
