#include "item/enchant.hpp"
#include "item/armor.hpp"
#include "item/bow.hpp"
#include "item/tools.hpp"
#include <algorithm>

namespace {

ItemId block(BlockType b) { return itemForBlock(b); }

// Crystals carry the magic: every enchantment takes some.
Ingredient crystals() { return {{block(BlockType::GLOW_CRYSTAL)}, 4}; }

std::string number(int n) { return std::to_string(n); }

} // namespace

std::span<const EnchantDef> enchants() {
  static const std::vector<EnchantDef> all = {
      {Enchant::Fire, "Fire", "Swords and bows", "Sets what it hits on fire", 255, 140, 50,
       {crystals(), {{ItemId::RUBY}, 2}, {{ItemId::COAL, ItemId::CHARCOAL}, 8}}},
      {Enchant::Frost, "Frost", "Swords and bows", "Hits harder and slows what it hits", 120, 210, 255,
       {crystals(), {{ItemId::DIAMOND}, 1}, {{block(BlockType::SNOW)}, 16}}},
      {Enchant::Paydirt, "Paydirt", "Pickaxes", "Often digs up extra ore", 255, 214, 80,
       {crystals(), {{ItemId::EMERALD}, 1}, {{ItemId::GOLD_INGOT}, 4}}},
      {Enchant::Swift, "Swift", "Pickaxes, axes and shovels", "Digs half as fast again", 130, 240, 170,
       {crystals(), {{ItemId::COPPER_INGOT}, 4}, {{ItemId::FEATHER}, 8}}},
      {Enchant::Sturdy, "Sturdy", "Tools, swords, bows and rods", "Lasts about twice as long", 190, 170, 255,
       {crystals(), {{ItemId::IRON_INGOT}, 4}, {{block(BlockType::OBSIDIAN)}, 2}}},
      {Enchant::Bounty, "Bounty", "Hoes", "Hold it to pick an extra crop", 170, 230, 70,
       {crystals(), {{ItemId::COMPOST}, 4}, {{ItemId::WHEAT}, 8}}},
      {Enchant::FeatherFall, "Featherlight", "Boots", "Falls hurt half as much", 235, 240, 255,
       {crystals(), {{ItemId::FEATHER}, 12}, {{ItemId::WOOL}, 4}}},
      {Enchant::Thorns, "Thorny", "Chestplates", "Hurts creatures that hit you", 110, 200, 90,
       {crystals(), {{block(BlockType::CACTUS)}, 8}, {{ItemId::BONE}, 4}}},
  };
  return all;
}

const EnchantDef &enchantDef(Enchant e) {
  return enchants()[static_cast<size_t>(e) - 1];
}

bool enchantFits(Enchant e, ItemId id) {
  const ToolKind kind = toolOf(id).kind;
  const std::optional<Armor> armor = armorOf(id);
  switch (e) {
  case Enchant::None: return false;
  case Enchant::Fire:
  case Enchant::Frost: return kind == ToolKind::Sword || id == ItemId::BOW;
  case Enchant::Paydirt: return kind == ToolKind::Pickaxe;
  case Enchant::Swift:
    return kind == ToolKind::Pickaxe || kind == ToolKind::Axe || kind == ToolKind::Shovel;
  case Enchant::Sturdy:
    return kind != ToolKind::None || id == ItemId::BOW || id == ItemId::FISHING_ROD;
  case Enchant::Bounty: return kind == ToolKind::Hoe;
  case Enchant::FeatherFall: return armor && armor->piece == ArmorPiece::Boots;
  case Enchant::Thorns: return armor && armor->piece == ArmorPiece::Chestplate;
  }
  return false;
}

bool enchantable(ItemId id) {
  return std::ranges::any_of(enchants(), [&](const EnchantDef &d) { return enchantFits(d.id, id); });
}

bool knowsEnchant(Enchant e, const SeenItems &seen) {
  return knows(Recipe{{}, enchantDef(e).needs}, seen);
}

std::optional<Inventory> enchantOnce(Enchant e, int slot, const Inventory &inventory, bool free) {
  if (e == Enchant::None || !isKnownEnchant(e) || !Inventory::validSlot(slot)) return std::nullopt;
  const ItemStack &item = inventory.slot(slot);
  if (item.empty() || item.count != 1 || item.enchant == e || !enchantFits(e, item.id))
    return std::nullopt;
  std::optional<Inventory> after =
      free ? std::optional(inventory) : craftOnce(Recipe{{}, enchantDef(e).needs}, inventory);
  if (!after) return std::nullopt;
  ItemStack done = after->slot(slot); // what's enchanted is never an ingredient
  done.enchant = e;
  after->set(slot, done);
  return after;
}

bool wornOut(const ItemStack &s) {
  const int uses = usesOf(s.id);
  return s.enchant != Enchant::None && !armorOf(s.id) && uses > 0 && s.wear >= uses;
}

ItemStack working(const ItemStack &s) { return wornOut(s) ? ItemStack{} : s; }

std::vector<ItemId> toolMenders(const ItemStack &s) {
  if (s.empty() || s.enchant == Enchant::None) return {};
  if (s.id == ItemId::BOW || s.id == ItemId::FISHING_ROD) return {ItemId::WOOL};
  switch (toolOf(s.id).tier) {
  case Tier::Hand: return {};
  case Tier::Wood:
    return {block(BlockType::OAK_PLANKS), block(BlockType::PINE_PLANKS),
            block(BlockType::PALM_PLANKS), block(BlockType::CHERRY_PLANKS)};
  case Tier::Stone: return {block(BlockType::COBBLESTONE)};
  case Tier::Copper: return {ItemId::COPPER_INGOT};
  case Tier::Iron: return {ItemId::IRON_INGOT};
  case Tier::Ruby: return {ItemId::RUBY};
  case Tier::Emerald: return {ItemId::EMERALD};
  case Tier::Diamond: return {ItemId::DIAMOND};
  }
  return {};
}

std::string stackName(const ItemStack &s) {
  std::string name(itemDef(s.id).name);
  if (s.enchant == Enchant::None || !isKnownEnchant(s.enchant)) return name;
  return std::string(enchantDef(s.enchant).name) + " " + name;
}

std::vector<ItemFact> itemFacts(const ItemStack &s) {
  std::vector<ItemFact> facts;
  if (s.empty()) return facts;
  const Tool tool = toolOf(s.id);
  if (const std::optional<Armor> a = armorOf(s.id)) {
    const int points = armorPoints(s.id), left = std::max(0, points - s.wear);
    facts.push_back({number(left) + "/" + number(points) + " AP"});
    if (s.wear > 0)
      facts.push_back({"Repair: drop " + std::string(itemDef(armorIngredient(a->material)).name) +
                       " on it"});
  } else {
    if (tool.kind != ToolKind::None) {
      std::string hit = number(attackDamage(s.id)) + " damage";
      if (s.enchant == Enchant::Frost) hit += " +" + number(kFrostPoints);
      facts.push_back({hit});
    }
    if (s.id == ItemId::BOW) {
      std::string hit = "Up to " + number(arrowPoints(1.0f)) + " damage";
      if (s.enchant == Enchant::Frost) hit += " +" + number(kFrostPoints);
      facts.push_back({hit});
    }
    if (tool.kind == ToolKind::Pickaxe || tool.kind == ToolKind::Axe ||
        tool.kind == ToolKind::Shovel) {
      const int percent = miningSpeed(tool.tier) * (s.enchant == Enchant::Swift ? kSwiftPercent : 100);
      facts.push_back({"Digs " + number(percent / 100) + "x speed"});
    }
    if (const int uses = usesOf(s.id); uses > 0) {
      const std::string left = number(std::max(0, uses - s.wear)) + "/" + number(uses);
      facts.push_back({left + (s.id == ItemId::WATERING_CAN ? " splashes" : " uses left")});
      if (const std::vector<ItemId> menders = toolMenders(s); s.wear > 0 && !menders.empty())
        facts.push_back({(wornOut(s) ? "Worn out! Repair: drop " : "Repair: drop ") +
                         (menders.size() > 1 ? "any Planks" : std::string(itemDef(menders[0]).name)) +
                         " on it"});
    }
  }
  if (const int heal = itemDef(s.id).food_heal; heal > 0)
    facts.push_back({"Food"});
  if (s.enchant != Enchant::None && isKnownEnchant(s.enchant))
    facts.push_back({std::string(enchantDef(s.enchant).effect), s.enchant});
  return facts;
}
