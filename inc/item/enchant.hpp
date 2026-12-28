#pragma once

#include "item/item_stack.hpp"
#include "item/recipes.hpp"
#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Enchantments: what each does, what it goes on and what it costs. An item
// holds one at a time (ItemStack::enchant), put on at an Enchanting Table; a
// new one takes the old one's place. Pure data and logic: the Game applies
// them, and the enchanting panel shows the same rules. See docs/enchanting.md.

struct EnchantDef {
  Enchant id = Enchant::None;
  std::string_view name;   // goes before the item's: "Fire" Iron Sword
  std::string_view goes_on; // "Swords and bows"
  std::string_view effect; // one short line for the tooltip
  uint8_t r = 255, g = 255, b = 255; // its colour, everywhere it shows
  std::vector<Ingredient> needs;
};

// Every enchantment, in Enchant order (None left out).
std::span<const EnchantDef> enchants();
// Precondition: `e` is a known one, not None.
const EnchantDef &enchantDef(Enchant e);
inline bool isKnownEnchant(Enchant e) { return e <= kLastEnchant; }

// Whether `e` can go on this kind of item (never None).
bool enchantFits(Enchant e, ItemId id);
// Whether any can.
bool enchantable(ItemId id);

// An enchantment shows once every ingredient has been seen, like a recipe.
bool knowsEnchant(Enchant e, const SeenItems &seen);

// The inventory with `e` put on what's in `slot` (worn armor's slots too).
// Ingredients are used up unless `free`. Nothing if it doesn't fit, is
// already on, or an ingredient is short.
std::optional<Inventory> enchantOnce(Enchant e, int slot, const Inventory &inventory, bool free);

// ─── Wearing out ───────────────────────────────────────────────────────
// An enchanted tool, bow or rod doesn't break when its last use is gone: it
// stays, enchantment and all, but is no better than a bare hand until mended.

// All used up, and waiting to be mended.
bool wornOut(const ItemStack &s);
// The stack as it works in the hand: nothing if it's worn out.
ItemStack working(const ItemStack &s);
// What mends an enchanted tool, any one of them: its head's material, or wool
// for a bow or rod. Empty for anything that can't be mended this way.
std::vector<ItemId> toolMenders(const ItemStack &s);

// ─── What they do ──────────────────────────────────────────────────────

constexpr int kEnchantBurnMs = 5000;   // Fire: alight this long, on top of a ruby sword's
constexpr int kChillMs = 4000;         // Frost: slowed this long
constexpr float kChillSpeed = 0.5f;    // to this much of its speed
constexpr int kFrostPoints = 2;        // and this much more damage, before power
constexpr int kPaydirtOdds = 2;        // Paydirt: one more from ore, one time in this
constexpr int kSwiftPercent = 150;     // Swift: digging speed
constexpr int kSturdyOdds = 2;         // Sturdy: one use in this many costs nothing
constexpr int kThornsDamage = 2;       // Thorns: to what hits the wearer
constexpr float kStormRange = 6.0f;    // Storm: how far the lightning jumps
constexpr size_t kStormJumps = 2;      // to this many monsters
constexpr int kStormDamage = 3;        // and what it does to each
constexpr float kGustPush = 2.2f;      // Gust: times the usual knock back
constexpr float kGustLift = 1.5f;      // and up
constexpr int kLuckyDropOdds = 2;         // Lucky: one more of a sure drop, one time in this
constexpr float kTripleSpread = 9.0f;  // Triple: degrees between the arrows
constexpr int kLurePercent = 40;       // Lure: of the usual wait for a bite
constexpr int kGillsPercent = 300;     // Gills: how long a breath lasts
constexpr int kSpeedyPercent = 125;    // Speedy: walking and running speed
constexpr int kMightyPoints = 2;       // Mighty: more damage by hand, before power

// ─── Naming and stats ──────────────────────────────────────────────────

// "Fire Iron Sword"; just the item's name with nothing on it.
std::string stackName(const ItemStack &s);

// The lines under the name in a tooltip: damage, digging speed, defense, uses
// or armor points left, food, then the enchantment. Empty for plain things.
struct ItemFact {
  std::string text;
  Enchant enchant = Enchant::None; // set on the enchantment's own line
};
std::vector<ItemFact> itemFacts(const ItemStack &s);
