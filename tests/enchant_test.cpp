// Enchantments, without a Game: the rules, the panel's rows, saves and the
// wire format.
#include "doctest/doctest.h"
#include "entity/entity_type.hpp"
#include "item/armor.hpp"
#include "item/enchant.hpp"
#include "item/farming.hpp"
#include "item/smelting.hpp"
#include "item/tools.hpp"
#include "net/wire.hpp"
#include "npc/shop.hpp"
#include "npc/villager.hpp"
#include "test_util.hpp"
#include "ui/enchant_panel.hpp"
#include "world/world_save.hpp"
#include <algorithm>
#include <fstream>
#include <random>
#include <set>

namespace {

constexpr int kBoots = kArmorSlot0 + static_cast<int>(ArmorPiece::Boots);
constexpr int kChestplate = kArmorSlot0 + static_cast<int>(ArmorPiece::Chestplate);

std::vector<ItemId> allItems() {
  std::vector<ItemId> out;
  for (int v = 1; v < static_cast<int>(kItemIdSpace); ++v)
    if (isValidItem(static_cast<ItemId>(v))) out.push_back(static_cast<ItemId>(v));
  return out;
}

std::vector<Enchant> allEnchants() {
  std::vector<Enchant> out;
  for (int v = 1; v <= static_cast<int>(kLastEnchant); ++v)
    out.push_back(static_cast<Enchant>(v));
  return out;
}

// The ingredients of `e`, exactly, from slot 10 up (the first of each choice).
Inventory stocked(Enchant e) {
  Inventory inv;
  int slot = 10;
  for (const Ingredient &in : enchantDef(e).needs)
    inv.set(slot++, {in.any_of.front(), in.count});
  return inv;
}

// Something `e` goes on.
ItemId itemFor(Enchant e) {
  for (ItemId id : allItems())
    if (enchantFits(e, id)) return id;
  return ItemId::NONE;
}

int total(const Inventory &inv) {
  int n = 0;
  for (const ItemStack &s : inv.slots()) n += s.count;
  return n;
}

ItemStack sword(Enchant e, uint16_t wear = 0) { return {ItemId::IRON_SWORD, 1, wear, e}; }

} // namespace

// ─── What goes on what ─────────────────────────────────────────────────

TEST_CASE("enchant: each goes on exactly the items the spec says, across every item") {
  for (ItemId id : allItems()) {
    CAPTURE(std::string(itemDef(id).name));
    const ToolKind k = toolOf(id).kind;
    const auto armor = armorOf(id);
    const bool sword = k == ToolKind::Sword, bow = id == ItemId::BOW;
    const bool pick = k == ToolKind::Pickaxe;
    CHECK(enchantFits(Enchant::Fire, id) == (sword || bow));
    CHECK(enchantFits(Enchant::Frost, id) == (sword || bow));
    CHECK(enchantFits(Enchant::Paydirt, id) == pick);
    CHECK(enchantFits(Enchant::Swift, id) ==
          (pick || k == ToolKind::Axe || k == ToolKind::Shovel));
    CHECK(enchantFits(Enchant::Sturdy, id) ==
          (k != ToolKind::None || bow || id == ItemId::FISHING_ROD));
    CHECK(enchantFits(Enchant::Bounty, id) == (k == ToolKind::Hoe));
    CHECK(enchantFits(Enchant::FeatherFall, id) == (armor && armor->piece == ArmorPiece::Boots));
    CHECK(enchantFits(Enchant::Thorns, id) == (armor && armor->piece == ArmorPiece::Chestplate));
    const bool axe = k == ToolKind::Axe, shovel = k == ToolKind::Shovel;
    auto worn = [&](ArmorPiece p) { return armor && armor->piece == p; };
    CHECK(enchantFits(Enchant::Storm, id) == (sword || bow));
    CHECK(enchantFits(Enchant::Lucky, id) == (sword || bow));
    CHECK(enchantFits(Enchant::Gust, id) == sword);
    CHECK(enchantFits(Enchant::Triple, id) == bow);
    CHECK(enchantFits(Enchant::Timber, id) == axe);
    CHECK(enchantFits(Enchant::Molten, id) == pick);
    CHECK(enchantFits(Enchant::Wide, id) == shovel);
    CHECK(enchantFits(Enchant::Lure, id) == (id == ItemId::FISHING_ROD));
    CHECK(enchantFits(Enchant::Gills, id) == worn(ArmorPiece::Helmet));
    CHECK(enchantFits(Enchant::Speedy, id) == worn(ArmorPiece::Leggings));
    CHECK(enchantFits(Enchant::Mighty, id) == worn(ArmorPiece::Gloves));
    CHECK_FALSE(enchantFits(Enchant::None, id));
    bool any = false;
    for (Enchant e : allEnchants()) any |= enchantFits(e, id);
    CHECK(enchantable(id) == any);
  }
}

TEST_CASE("enchant: the table of them is complete, and every one fits something") {
  REQUIRE(enchants().size() == static_cast<size_t>(kLastEnchant));
  std::set<std::string_view> names;
  for (Enchant e : allEnchants()) {
    const EnchantDef &d = enchantDef(e);
    CHECK(d.id == e);
    CHECK_FALSE(d.name.empty());
    CHECK_FALSE(d.goes_on.empty());
    CHECK_FALSE(d.effect.empty());
    CHECK_FALSE(d.needs.empty());
    names.insert(d.name);
    CHECK(itemFor(e) != ItemId::NONE);
  }
  CHECK(names.size() == enchants().size());
}

TEST_CASE("enchant: items that take one never stack, smelt or burn as fuel") {
  // A furnace's slots aren't saved with enchantments, and must never need to be.
  for (ItemId id : allItems()) {
    if (!enchantable(id)) continue;
    CAPTURE(std::string(itemDef(id).name));
    CHECK(itemDef(id).max_stack == 1);
    CHECK_FALSE(smeltResult(id).has_value());
    CHECK(fuelMs(id) == 0);
  }
}

TEST_CASE("enchant: every ingredient can be got, and none can itself be enchanted") {
  std::set<ItemId> got;
  for (int b = 1; b < 256; ++b)
    if (auto d = dropFor(static_cast<BlockType>(b))) got.insert(*d);
  std::mt19937 rng(1);
  for (int b = 1; b < 256; ++b)
    for (const ItemStack &s : harvest(static_cast<BlockType>(b), rng)) got.insert(s.id);
  for (int k = 1; k <= static_cast<int>(EntityKind::Villager); ++k) {
    const EntityTypeDef &def = entityType(static_cast<EntityKind>(k));
    for (const ItemStack &s : def.drops) got.insert(s.id);
    for (const auto &c : def.chance_drops) got.insert(c.stack.id);
    if (def.animal) got.insert(def.animal->product.id); // a thank-you
    if (def.fish) got.insert(def.fish->raw);            // on a rod
  }
  for (ItemId id : allItems())
    if (auto r = smeltResult(id)) got.insert(*r);
  for (const Recipe &r : recipes()) got.insert(r.makes.id);
  got.insert(ItemId::BERRIES); // picked from the bush (Game::pickBerries)

  for (Enchant e : allEnchants())
    for (const Ingredient &in : enchantDef(e).needs) {
      CAPTURE(std::string(enchantDef(e).name));
      REQUIRE_FALSE(in.any_of.empty());
      CHECK(in.count > 0);
      bool obtainable = false;
      for (ItemId id : in.any_of) {
        CAPTURE(std::string(itemDef(id).name));
        CHECK(isValidItem(id));
        CHECK_FALSE(enchantable(id));
        obtainable |= got.count(id) > 0;
      }
      CHECK(obtainable);
    }
}

TEST_CASE("enchant: the Enchanting Table is the last block id and has a table recipe") {
  CHECK(static_cast<int>(BlockType::ENCHANTING_TABLE) == 255);
  CHECK(kLastBlockType == BlockType::ENCHANTING_TABLE);
  const auto r = std::find_if(recipes().begin(), recipes().end(), [](const Recipe &recipe) {
    return recipe.makes.id == itemForBlock(BlockType::ENCHANTING_TABLE);
  });
  REQUIRE(r != recipes().end());
  CHECK(r->needs_table);
}

// ─── Stacks ────────────────────────────────────────────────────────────

TEST_CASE("enchant: stacks that differ in enchantment never merge") {
  // No enchantable item stacks, so the rule is shown on one that does.
  ItemStack plain{ItemId::COAL, 5}, lit{ItemId::COAL, 5, 0, Enchant::Fire};
  CHECK(mergeInto(plain, lit) == 0);
  CHECK(mergeInto(lit, plain) == 0);
  CHECK(plain.count == 5);
  CHECK(lit.count == 5);
  ItemStack src = lit, dst = plain;
  CHECK_FALSE(moveStack(src, dst, 2)); // part of a stack can't swap
  CHECK(moveStack(src, dst, 0));       // the whole one swaps
  CHECK(src == plain);
  CHECK(dst == lit);
  CHECK_FALSE(plain == lit);
}

TEST_CASE("enchant: split, move and add keep it") {
  ItemStack s{ItemId::COAL, 6, 0, Enchant::Frost};
  CHECK(split(s, 2).enchant == Enchant::Frost);
  CHECK(s.enchant == Enchant::Frost);
  ItemStack empty;
  CHECK(mergeInto(empty, s) == 4);
  CHECK(empty.enchant == Enchant::Frost);

  Inventory inv;
  inv.set(0, sword(Enchant::None));
  inv.add(sword(Enchant::Fire, 3));
  CHECK(inv.slot(1) == sword(Enchant::Fire, 3));
  CHECK(inv.move(1, 30, 0));
  CHECK(inv.slot(30) == sword(Enchant::Fire, 3));
  CHECK(inv.move(30, 0, 0)); // swaps with the plain one
  CHECK(inv.slot(0) == sword(Enchant::Fire, 3));
  CHECK(inv.slot(30) == sword(Enchant::None));
  CHECK(inv.take(0, 1) == sword(Enchant::Fire, 3));
}

TEST_CASE("enchant: repairing armor keeps it, worn or in the pack") {
  Inventory inv;
  inv.set(kChestplate, {ItemId::IRON_CHESTPLATE, 1, 50, Enchant::Thorns});
  inv.set(0, {ItemId::IRON_INGOT, 2});
  CHECK(inv.move(0, kChestplate, 0));
  CHECK(inv.slot(kChestplate) == ItemStack{ItemId::IRON_CHESTPLATE, 1, 0, Enchant::Thorns});
  inv.set(5, {ItemId::DIAMOND_BOOTS, 1, 9, Enchant::FeatherFall});
  ItemStack gem{ItemId::DIAMOND, 1}, boots = inv.slot(5);
  CHECK(repairArmor(gem, boots));
  CHECK(boots.enchant == Enchant::FeatherFall);
}

// ─── Crafting, swapping and selling leave them alone ───────────────────

TEST_CASE("enchant: an enchanted item is never a crafting ingredient, nor counted as one") {
  const Recipe r{{ItemId::COAL, 1}, {{{ItemId::IRON_SWORD}, 1}}};
  Inventory inv;
  inv.set(20, sword(Enchant::Fire));
  CHECK(countOf(inv, r.needs[0]) == 0);
  CHECK(timesAffordable(r, inv) == 0);
  CHECK_FALSE(craftOnce(r, inv));

  inv.set(0, sword(Enchant::None)); // the plain one is taken, though storage goes first
  CHECK(countOf(inv, r.needs[0]) == 1);
  const auto after = craftOnce(r, inv);
  REQUIRE(after);
  CHECK(after->slot(20) == sword(Enchant::Fire));
}

TEST_CASE("enchant: villager swaps never take an enchanted item") {
  // Every swap on offer anywhere: its ingredients, but enchanted, don't count.
  int checked = 0;
  for (uint32_t v = 0; v < 4000; ++v)
    for (const Recipe &swap : swapOffers(v)) {
      Inventory inv;
      int slot = 0;
      for (const Ingredient &in : swap.needs)
        inv.set(slot++, {in.any_of.front(), in.count, 0, Enchant::Fire});
      CHECK_FALSE(craftOnce(swap, inv));
      ++checked;
    }
  CHECK(checked > 0);
}

TEST_CASE("enchant: selling a lot never takes an enchanted item") {
  const Offer offer{{ItemId::IRON_SWORD, 1}, 0, 10};
  Inventory inv;
  inv.set(30, sword(Enchant::Frost));
  CHECK_FALSE(sellLot(offer, inv));
  inv.set(0, sword(Enchant::None));
  const auto after = sellLot(offer, inv);
  REQUIRE(after);
  CHECK(after->slot(0).empty());
  CHECK(after->slot(30) == sword(Enchant::Frost));
}

// ─── enchantOnce ───────────────────────────────────────────────────────

TEST_CASE("enchant: each is paid for with exactly its ingredients") {
  for (Enchant e : allEnchants()) {
    CAPTURE(std::string(enchantDef(e).name));
    Inventory inv = stocked(e);
    inv.set(3, {itemFor(e), 1, 7});
    const auto after = enchantOnce(e, 3, inv, false);
    REQUIRE(after);
    CHECK(after->slot(3) == ItemStack{itemFor(e), 1, 7, e});
    CHECK(total(*after) == 1); // nothing left but the item
  }
}

TEST_CASE("enchant: one short of any ingredient, nothing happens") {
  for (Enchant e : allEnchants()) {
    Inventory inv = stocked(e);
    inv.set(3, {itemFor(e), 1});
    const auto &needs = enchantDef(e).needs;
    for (size_t i = 0; i < needs.size(); ++i) {
      CAPTURE(std::string(enchantDef(e).name));
      CAPTURE(i);
      Inventory short_one = inv;
      short_one.take(10 + static_cast<int>(i), 1);
      CHECK_FALSE(enchantOnce(e, 3, short_one, false));
      CHECK(enchantOnce(e, 3, short_one, true)); // free: doesn't care
    }
  }
}

TEST_CASE("enchant: extra ingredients stay, and either fuel of a choice will do") {
  Inventory inv = stocked(Enchant::Fire);
  inv.set(0, sword(Enchant::None));
  inv.set(12, {ItemId::COAL, 3});
  inv.set(13, {ItemId::CHARCOAL, 7}); // 10 of either, 8 needed
  const auto after = enchantOnce(Enchant::Fire, 0, inv, false);
  REQUIRE(after);
  CHECK(countOf(*after, {{ItemId::COAL, ItemId::CHARCOAL}, 1}) == 2);
}

TEST_CASE("enchant: the same one again, a wrong item, a bad slot or a bad value are refused") {
  Inventory inv = stocked(Enchant::Fire);
  inv.set(0, sword(Enchant::Fire));
  inv.set(1, {ItemId::IRON_PICKAXE, 1});
  inv.set(2, sword(Enchant::None));
  for (bool free : {false, true}) {
    CHECK_FALSE(enchantOnce(Enchant::Fire, 0, inv, free)); // already on
    CHECK_FALSE(enchantOnce(Enchant::Fire, 1, inv, free)); // wrong item
    CHECK_FALSE(enchantOnce(Enchant::Fire, 5, inv, free)); // empty slot
    CHECK_FALSE(enchantOnce(Enchant::Fire, 10, inv, free)); // an ingredient
    for (int slot : {-1, kInventorySlots, kArmorSlot0 - 1, kArmorSlot0 + kArmorPieces, 1000,
                     -2000000000})
      CHECK_FALSE(enchantOnce(Enchant::Fire, slot, inv, free));
    CHECK_FALSE(enchantOnce(Enchant::None, 2, inv, free));
    for (int v : {static_cast<int>(kLastEnchant) + 1, 100, 255})
      CHECK_FALSE(enchantOnce(static_cast<Enchant>(v), 2, inv, free));
  }
}

TEST_CASE("enchant: a new one takes the old one's place, for its own price") {
  Inventory inv = stocked(Enchant::Frost);
  inv.set(0, sword(Enchant::Fire, 4));
  const auto after = enchantOnce(Enchant::Frost, 0, inv, false);
  REQUIRE(after);
  CHECK(after->slot(0) == sword(Enchant::Frost, 4));
  CHECK(total(*after) == 1);
}

TEST_CASE("enchant: free consumes nothing") {
  Inventory inv = stocked(Enchant::Fire);
  inv.set(0, sword(Enchant::None));
  const auto after = enchantOnce(Enchant::Fire, 0, inv, true);
  REQUIRE(after);
  CHECK(total(*after) == total(inv));
  CHECK(after->slot(0).enchant == Enchant::Fire);
}

TEST_CASE("enchant: worn armor is enchanted where it is") {
  for (auto [e, slot, id] : {std::tuple{Enchant::Thorns, kChestplate, ItemId::IRON_CHESTPLATE},
                             std::tuple{Enchant::FeatherFall, kBoots, ItemId::GOLD_BOOTS}}) {
    Inventory inv = stocked(e);
    inv.set(slot, {id, 1, 5});
    const auto after = enchantOnce(e, slot, inv, false);
    REQUIRE(after);
    CHECK(after->slot(slot) == ItemStack{id, 1, 5, e});
    CHECK(total(*after) == 0);
  }
}

// ─── Names and tooltips ────────────────────────────────────────────────

TEST_CASE("enchant: the name goes before the item's") {
  CHECK(stackName(sword(Enchant::Fire)) == "Fire " + std::string(itemDef(ItemId::IRON_SWORD).name));
  CHECK(stackName(sword(Enchant::None)) == itemDef(ItemId::IRON_SWORD).name);
  CHECK(stackName({ItemId::IRON_BOOTS, 1, 0, Enchant::FeatherFall}) ==
        "Featherlight " + std::string(itemDef(ItemId::IRON_BOOTS).name));
}

TEST_CASE("enchant: the tooltip ends with its effect, marked with it") {
  for (Enchant e : allEnchants()) {
    const auto facts = itemFacts({itemFor(e), 1, 0, e});
    REQUIRE_FALSE(facts.empty());
    CHECK(facts.back().text == enchantDef(e).effect);
    CHECK(facts.back().enchant == e);
    for (size_t i = 0; i + 1 < facts.size(); ++i) CHECK(facts[i].enchant == Enchant::None);
  }
  for (const ItemFact &f : itemFacts(sword(Enchant::None))) CHECK(f.enchant == Enchant::None);
  CHECK(itemFacts({}).empty());
  CHECK(itemFacts({ItemId::STICKS, 3}).empty());
}

TEST_CASE("enchant: the tooltip's numbers count Frost and Swift") {
  auto has = [](const ItemStack &s, const std::string &text) {
    for (const ItemFact &f : itemFacts(s))
      if (f.text == text) return true;
    return false;
  };
  const std::string hit = std::to_string(attackDamage(ItemId::IRON_SWORD)) + " damage";
  CHECK(has(sword(Enchant::None), hit));
  CHECK(has(sword(Enchant::Frost), hit + " +2"));
  const int speed = miningSpeed(Tier::Iron);
  CHECK(has({ItemId::IRON_PICKAXE, 1}, "Digs " + std::to_string(speed) + "x speed"));
  CHECK(has({ItemId::IRON_PICKAXE, 1, 0, Enchant::Swift},
            "Digs " + std::to_string(speed * 3 / 2) + "x speed"));
}

// ─── Discovery and the panel ───────────────────────────────────────────

TEST_CASE("enchant: known once every ingredient has been seen, either of a choice") {
  for (Enchant e : allEnchants()) {
    const auto &needs = enchantDef(e).needs;
    for (size_t missing = 0; missing <= needs.size(); ++missing) {
      SeenItems seen;
      for (size_t i = 0; i < needs.size(); ++i)
        if (i != missing) see(seen, needs[i].any_of.back());
      CHECK(knowsEnchant(e, seen) == (missing == needs.size()));
    }
  }
}

TEST_CASE("enchant: rows that fit come first, known before unknown in each part") {
  SeenItems seen;
  for (Enchant e : {Enchant::Frost, Enchant::Bounty})
    for (const Ingredient &in : enchantDef(e).needs) see(seen, in.any_of.front());
  const auto rows = enchantRows(seen, false, {}, sword(Enchant::None));
  REQUIRE(rows.size() == enchants().size());
  std::set<Enchant> listed;
  int last = 0;
  for (const EnchantRow &r : rows) {
    listed.insert(r.enchant);
    CHECK(r.fits == enchantFits(r.enchant, ItemId::IRON_SWORD));
    CHECK(r.known == knowsEnchant(r.enchant, seen));
    const int order = (r.fits ? 0 : 2) + (r.known ? 0 : 1);
    CHECK(order >= last);
    last = order;
  }
  CHECK(listed.size() == rows.size());
  CHECK(rows[0].enchant == Enchant::Frost);
}

TEST_CASE("enchant: with nothing on the table every row is listed, and none is bright") {
  const auto rows = enchantRows({}, true, {}, {});
  REQUIRE(rows.size() == enchants().size());
  for (const EnchantRow &r : rows) {
    CHECK(r.known);
    CHECK(r.affordable);
    CHECK_FALSE(r.fits);
    CHECK_FALSE(r.on);
    CHECK_FALSE(r.canEnchant());
  }
}

TEST_CASE("enchant: a row is bright exactly when enchanting would work") {
  Inventory rich;
  int slot = 10;
  for (ItemId id : {itemForBlock(BlockType::GLOW_CRYSTAL), ItemId::RUBY, ItemId::COAL,
                    ItemId::DIAMOND, itemForBlock(BlockType::SNOW), ItemId::EMERALD,
                    ItemId::GOLD_INGOT, ItemId::COPPER_INGOT, ItemId::FEATHER})
    rich.set(slot++, {id, 64});
  SeenItems seen;
  for (Enchant e : allEnchants())
    if (e != Enchant::Paydirt)
      for (const Ingredient &in : enchantDef(e).needs) see(seen, in.any_of.front());

  for (ItemId id : allItems()) {
    if (!enchantable(id)) continue;
    for (Enchant on : {Enchant::None, Enchant::Sturdy, Enchant::Fire}) {
      if (on != Enchant::None && !enchantFits(on, id)) continue;
      for (bool creative : {false, true}) {
        Inventory inv = rich;
        inv.set(0, {id, 1, 0, on});
        for (const EnchantRow &r : enchantRows(seen, creative, inv, inv.slot(0))) {
          CAPTURE(std::string(itemDef(id).name));
          CAPTURE(std::string(enchantDef(r.enchant).name));
          CAPTURE(creative);
          CHECK(r.on == (r.enchant == on));
          CHECK(r.canEnchant() ==
                (r.known && enchantOnce(r.enchant, 0, inv, creative).has_value()));
        }
      }
    }
  }
}

// ─── Wearing out ───────────────────────────────────────────────────────

TEST_CASE("enchant: only an enchanted tool, bow or rod can be worn out") {
  for (ItemId id : allItems()) {
    const int uses = usesOf(id);
    if (uses <= 0 || !enchantable(id)) continue;
    CAPTURE(std::string(itemDef(id).name));
    const auto full = static_cast<uint16_t>(uses);
    const bool armor = armorOf(id).has_value();
    Enchant e = Enchant::None;
    for (Enchant x : allEnchants())
      if (enchantFits(x, id)) e = x;
    const ItemStack done{id, 1, full, e};
    CHECK(wornOut(done) == !armor);
    CHECK(working(done) == (armor ? done : ItemStack{}));
    const ItemStack almost{id, 1, static_cast<uint16_t>(full - 1), e};
    CHECK_FALSE(wornOut(almost));
    CHECK(working(almost) == almost);
    CHECK_FALSE(wornOut({id, 1, full}));
    CHECK(toolMenders({id, 1, full}).empty()); // plain: no mending
    if (armor) continue;
    const auto menders = toolMenders(done);
    CHECK_FALSE(menders.empty());
    for (ItemId m : menders) {
      CHECK(isValidItem(m));
      CHECK_FALSE(enchantable(m));
      ItemStack unit{m, 3}, tool = done;
      CHECK(repairItem(unit, tool));
      CHECK(tool == ItemStack{id, 1, 0, e});
      CHECK(unit.count == 2);
    }
  }
}

TEST_CASE("enchant: each tool mends with what its head is made of") {
  auto menders = [](ItemId id) { return toolMenders({id, 1, 1, Enchant::Sturdy}); };
  const std::vector<ItemId> planks = menders(ItemId::WOOD_SWORD);
  CHECK(planks.size() == 4);
  for (BlockType b : {BlockType::OAK_PLANKS, BlockType::PINE_PLANKS, BlockType::PALM_PLANKS,
                      BlockType::CHERRY_PLANKS})
    CHECK(std::count(planks.begin(), planks.end(), itemForBlock(b)) == 1);
  const std::pair<ItemId, ItemId> expected[] = {
      {ItemId::STONE_PICKAXE, itemForBlock(BlockType::COBBLESTONE)},
      {ItemId::IRON_SHOVEL, ItemId::IRON_INGOT},
      {ItemId::RUBY_SWORD, ItemId::RUBY},
      {ItemId::DIAMOND_HOE, ItemId::DIAMOND},
      {ItemId::BOW, ItemId::WOOL},
      {ItemId::FISHING_ROD, ItemId::WOOL}};
  for (const auto &[tool, material] : expected) CHECK(menders(tool) == std::vector{material});
}

TEST_CASE("enchant: a worn-out tool survives a save and the wire") {
  const ItemStack worn{ItemId::IRON_SWORD, 1, static_cast<uint16_t>(usesOf(ItemId::IRON_SWORD)),
                       Enchant::Fire};
  TempDir dir;
  std::vector<ItemStack> slots(kInventorySlots + kArmorPieces), got;
  slots[0] = worn;
  REQUIRE(WorldSave::saveInventory(dir.path.string(), slots));
  REQUIRE(WorldSave::loadInventory(dir.path.string(), got));
  CHECK(got[0] == worn);
  std::vector<WorldSave::ChestRecord> chests(1), back_chests;
  chests[0].chest[0] = worn;
  REQUIRE(WorldSave::saveChests(dir.path.string(), chests));
  REQUIRE(WorldSave::loadChests(dir.path.string(), back_chests));
  CHECK(back_chests[0].chest[0] == worn);

  InventoryContents inv;
  inv.slots[0] = worn;
  const auto event = wire::decodeEvent(wire::encode(Event{inv}));
  REQUIRE(event);
  CHECK(std::get<InventoryContents>(*event).slots[0] == worn);
}

// ─── Saves ─────────────────────────────────────────────────────────────

namespace {

std::vector<ItemStack> savedSlots() {
  std::vector<ItemStack> s(kInventorySlots + kArmorPieces);
  s[0] = sword(Enchant::Fire, 12);
  s[1] = sword(Enchant::None);
  s[2] = {ItemId::COAL, 40};
  s[7] = {ItemId::BOW, 1, 3, Enchant::Frost};
  s[39] = {ItemId::WOOD_HOE, 1, 1, Enchant::Bounty};
  s[kInventorySlots + static_cast<int>(ArmorPiece::Chestplate)] = {ItemId::IRON_CHESTPLATE, 1, 20,
                                                                  Enchant::Thorns};
  s[kInventorySlots + static_cast<int>(ArmorPiece::Boots)] = {ItemId::GOLD_BOOTS, 1, 0,
                                                              Enchant::FeatherFall};
  return s;
}

std::vector<ItemStack> plain(std::vector<ItemStack> s) {
  for (ItemStack &x : s) x.enchant = Enchant::None;
  return s;
}

void cut(const std::filesystem::path &file, size_t bytes) {
  std::filesystem::resize_file(file, std::filesystem::file_size(file) - bytes);
}

// Overwrites the byte `from_end` bytes before the end.
void poke(const std::filesystem::path &file, size_t from_end, uint8_t value) {
  std::fstream f(file, std::ios::binary | std::ios::in | std::ios::out);
  f.seekp(-static_cast<std::streamoff>(from_end), std::ios::end);
  f.put(static_cast<char>(value));
}

// Same items, counts and wear; enchantments either right or missing.
void checkIntact(const std::vector<ItemStack> &got, const std::vector<ItemStack> &want) {
  REQUIRE(got.size() >= want.size());
  for (size_t i = 0; i < want.size(); ++i) {
    CAPTURE(i);
    CHECK(got[i].id == want[i].id);
    CHECK(got[i].count == want[i].count);
    CHECK(got[i].wear == want[i].wear);
    CHECK((got[i].enchant == want[i].enchant || got[i].enchant == Enchant::None));
  }
}

} // namespace

TEST_CASE("enchant: the inventory and worn armor save and load") {
  TempDir dir;
  const std::string d = dir.path.string();
  const auto slots = savedSlots();
  REQUIRE(WorldSave::saveInventory(d, slots));
  std::vector<ItemStack> got;
  REQUIRE(WorldSave::loadInventory(d, got));
  CHECK(got == slots);
}

TEST_CASE("enchant: an inventory.dat without the section, or cut inside it, loads the rest") {
  const auto slots = savedSlots();
  const size_t section = 2 + slots.size();
  for (size_t gone = 1; gone <= section; ++gone) {
    CAPTURE(gone);
    TempDir dir;
    const std::string d = dir.path.string();
    REQUIRE(WorldSave::saveInventory(d, slots));
    cut(dir.path / "inventory.dat", gone);
    std::vector<ItemStack> got;
    REQUIRE(WorldSave::loadInventory(d, got));
    checkIntact(got, slots);
    if (gone == section) CHECK(got == plain(slots));
  }
}

TEST_CASE("enchant: an unknown or misfitting byte in inventory.dat drops only the enchantment") {
  const auto slots = savedSlots();
  for (uint8_t bad : {static_cast<uint8_t>(static_cast<int>(kLastEnchant) + 1), uint8_t{200},
                      uint8_t{255}, static_cast<uint8_t>(Enchant::Paydirt)}) {
    CAPTURE(int(bad));
    TempDir dir;
    const std::string d = dir.path.string();
    REQUIRE(WorldSave::saveInventory(d, slots));
    poke(dir.path / "inventory.dat", slots.size(), bad);     // slot 0: a sword
    poke(dir.path / "inventory.dat", slots.size() - 2, bad); // slot 2: coal
    std::vector<ItemStack> got;
    REQUIRE(WorldSave::loadInventory(d, got));
    auto want = slots;
    want[0].enchant = Enchant::None;
    CHECK(got == want);
  }
}

TEST_CASE("enchant: guests save and load theirs, worn armor too") {
  TempDir dir;
  const std::string d = dir.path.string();
  WorldSave::GuestRecord bea, cy;
  bea.inventory = savedSlots();
  bea.progress.coins = 77;
  cy.inventory = plain(savedSlots());
  REQUIRE(WorldSave::saveGuest(d, "Bea", bea));
  REQUIRE(WorldSave::saveGuest(d, "cy", cy));
  std::map<std::string, WorldSave::GuestRecord> got;
  REQUIRE(WorldSave::loadGuests(d, got));
  CHECK(got.at("Bea").inventory == bea.inventory);
  CHECK(got.at("Bea").progress.coins == 77);
  CHECK(got.at("cy").inventory == cy.inventory);
}

TEST_CASE("enchant: a guest file without the section, or cut inside it, loads the rest") {
  WorldSave::GuestRecord bea;
  bea.inventory = savedSlots();
  bea.progress = {120, {ItemId::STICKS}, 14, 1, 1, 77};
  bea.discovered = {ItemId::RUBY};
  const size_t section = 2 + bea.inventory.size();
  for (size_t gone = 1; gone <= section; ++gone) {
    CAPTURE(gone);
    TempDir dir;
    const std::string d = dir.path.string();
    REQUIRE(WorldSave::saveGuest(d, "Bea", bea));
    cut(dir.path / "players" / "Bea.dat", gone);
    std::map<std::string, WorldSave::GuestRecord> got;
    REQUIRE(WorldSave::loadGuests(d, got));
    REQUIRE(got.count("Bea"));
    checkIntact(got.at("Bea").inventory, bea.inventory);
    CHECK(got.at("Bea").progress.coins == 77);
    CHECK(got.at("Bea").progress.xp == 120);
    CHECK(got.at("Bea").discovered == bea.discovered);
    if (gone == section) CHECK(got.at("Bea").inventory == plain(bea.inventory));
  }
}

namespace {

std::vector<WorldSave::ChestRecord> savedChests() {
  std::vector<WorldSave::ChestRecord> chests(4);
  for (int i = 0; i < 4; ++i) chests[i].pos = {i, 70, -i};
  chests[0].chest[0] = sword(Enchant::Fire, 2);
  chests[0].chest[kChestSlots - 1] = {ItemId::BOW, 1, 0, Enchant::Frost};
  // chests[1] stays empty
  chests[2].chest[4] = {ItemId::IRON_PICKAXE, 1, 9, Enchant::Paydirt};
  chests[2].chest[5] = {ItemId::COAL, 12};
  chests[3].chest[1] = {ItemId::IRON_BOOTS, 1, 0, Enchant::FeatherFall};
  return chests;
}

std::vector<ItemStack> contents(const WorldSave::ChestRecord &r) {
  return {r.chest.begin(), r.chest.end()};
}

} // namespace

TEST_CASE("enchant: several chests, some empty, save and load theirs") {
  TempDir dir;
  const std::string d = dir.path.string();
  const auto chests = savedChests();
  REQUIRE(WorldSave::saveChests(d, chests));
  std::vector<WorldSave::ChestRecord> got;
  REQUIRE(WorldSave::loadChests(d, got));
  REQUIRE(got.size() == chests.size());
  for (size_t i = 0; i < chests.size(); ++i) {
    CHECK(got[i].pos == chests[i].pos);
    CHECK(contents(got[i]) == contents(chests[i]));
  }
}

TEST_CASE("enchant: a chests.dat without the sections, or cut inside them, loads the rest") {
  const auto chests = savedChests();
  const size_t section = chests.size() * (2 + kChestSlots);
  for (size_t gone = 1; gone <= section; ++gone) {
    CAPTURE(gone);
    TempDir dir;
    const std::string d = dir.path.string();
    REQUIRE(WorldSave::saveChests(d, chests));
    cut(dir.path / "chests.dat", gone);
    std::vector<WorldSave::ChestRecord> got;
    REQUIRE(WorldSave::loadChests(d, got));
    REQUIRE(got.size() == chests.size());
    for (size_t i = 0; i < chests.size(); ++i) {
      CHECK(got[i].pos == chests[i].pos);
      checkIntact(contents(got[i]), contents(chests[i]));
      if (gone == section)
        for (const ItemStack &s : got[i].chest) CHECK(s.enchant == Enchant::None);
    }
  }
}

TEST_CASE("enchant: an unknown byte in chests.dat drops only that enchantment") {
  TempDir dir;
  const std::string d = dir.path.string();
  const auto chests = savedChests();
  REQUIRE(WorldSave::saveChests(d, chests));
  poke(dir.path / "chests.dat", chests.size() * (2 + kChestSlots) - 2, 99); // chest 0, slot 0
  std::vector<WorldSave::ChestRecord> got;
  REQUIRE(WorldSave::loadChests(d, got));
  CHECK(got[0].chest[0] == sword(Enchant::None, 2));
  CHECK(got[0].chest[kChestSlots - 1] == chests[0].chest[kChestSlots - 1]);
  CHECK(contents(got[2]) == contents(chests[2]));
}

// ─── Wire ──────────────────────────────────────────────────────────────

namespace {

std::optional<Command> back(const Command &c) { return wire::decodeCommand(wire::encode(c)); }
std::optional<Event> back(const Event &e) { return wire::decodeEvent(wire::encode(e)); }

// The one byte that differs between the two is the enchantment: an unknown
// value there, a short payload or a long one must all be refused.
template <class V, class Decode> void refusesBadEnchant(V none, V set, Decode decode) {
  const auto a = wire::encode(none);
  auto b = wire::encode(set);
  REQUIRE(a.size() == b.size());
  std::vector<size_t> differ;
  for (size_t i = 0; i < a.size(); ++i)
    if (a[i] != b[i]) differ.push_back(i);
  REQUIRE(differ.size() == 1);
  REQUIRE(decode(b));
  for (int bad : {static_cast<int>(kLastEnchant) + 1, 128, 255}) {
    CAPTURE(bad);
    auto c = b;
    c[differ[0]] = static_cast<uint8_t>(bad);
    CHECK_FALSE(decode(c));
  }
  for (size_t n = 0; n < b.size(); ++n)
    CHECK_FALSE(decode(std::vector<uint8_t>(b.begin(), b.begin() + n)));
  b.push_back(0);
  CHECK_FALSE(decode(b));
}

auto cmdDecode = [](const std::vector<uint8_t> &b) { return wire::decodeCommand(b).has_value(); };
auto evDecode = [](const std::vector<uint8_t> &b) { return wire::decodeEvent(b).has_value(); };

} // namespace

TEST_CASE("enchant: EnchantItem and GiveItem cross the wire") {
  std::vector<Enchant> all = allEnchants();
  all.push_back(Enchant::None);
  for (Enchant e : all) {
    for (int slot : {0, 39, kChestplate, kBoots, -1}) {
      const auto got = back(Command{EnchantItem{slot, e}});
      REQUIRE(got);
      CHECK(std::get<EnchantItem>(*got).slot == slot);
      CHECK(std::get<EnchantItem>(*got).enchant == e);
    }
    const auto give = back(Command{GiveItem{ItemId::IRON_SWORD, 2, e}});
    REQUIRE(give);
    CHECK(std::get<GiveItem>(*give).enchant == e);
    CHECK(std::get<GiveItem>(*give).count == 2);
  }
}

TEST_CASE("enchant: malformed EnchantItem and GiveItem are refused") {
  refusesBadEnchant(Command{EnchantItem{3, Enchant::None}}, Command{EnchantItem{3, Enchant::Thorns}},
                    cmdDecode);
  refusesBadEnchant(Command{GiveItem{ItemId::BOW, 1}},
                    Command{GiveItem{ItemId::BOW, 1, Enchant::Frost}}, cmdDecode);
}

TEST_CASE("enchant: stacks carry it to the owner and to anyone looking in a chest") {
  InventoryContents inv;
  inv.slots[0] = sword(Enchant::Fire, 5);
  inv.slots[39] = {ItemId::BOW, 1, 0, Enchant::Frost};
  inv.armor[1] = {ItemId::IRON_CHESTPLATE, 1, 3, Enchant::Thorns};
  const auto got = back(Event{inv});
  REQUIRE(got);
  CHECK(std::get<InventoryContents>(*got).slots == inv.slots);
  CHECK(std::get<InventoryContents>(*got).armor == inv.armor);

  ContainerView view;
  view.kind = ContainerKind::Chest;
  view.slots.assign(kChestSlots, {});
  view.slots[2] = sword(Enchant::Sturdy);
  const auto chest = back(Event{view});
  REQUIRE(chest);
  CHECK(std::get<ContainerView>(*chest).slots == view.slots);

  InventoryContents none;
  InventoryContents one = none;
  none.slots[0] = sword(Enchant::None);
  one.slots[0] = sword(Enchant::Fire);
  refusesBadEnchant(Event{none}, Event{one}, evDecode);
}

TEST_CASE("enchant: chilled and enchanted entities and held items cross the wire") {
  EntitySnapshot snap;
  EntityView e;
  e.id = 4;
  e.kind = EntityKind::Arrow;
  e.chilled = true;
  e.enchant = Enchant::Frost;
  snap.entities = {e};
  PlayerView p;
  p.id = 2;
  p.name = "Bea";
  p.held = ItemId::IRON_SWORD;
  p.held_enchant = Enchant::Fire;
  snap.players = {p};
  const auto got = back(Event{snap});
  REQUIRE(got);
  const auto &s = std::get<EntitySnapshot>(*got);
  REQUIRE(s.entities.size() == 1);
  CHECK(s.entities[0].chilled);
  CHECK(s.entities[0].enchant == Enchant::Frost);
  REQUIRE(s.players.size() == 1);
  CHECK(s.players[0].held_enchant == Enchant::Fire);

  auto other = snap;
  other.entities[0].enchant = Enchant::None;
  refusesBadEnchant(Event{other}, Event{snap}, evDecode);
  other = snap;
  other.players[0].held_enchant = Enchant::None;
  refusesBadEnchant(Event{other}, Event{snap}, evDecode);
}

TEST_CASE("enchant: its sounds and block cross the wire") {
  const Lightning bolt{{1.0f, 2.0f, 3.0f}, {4.0f, 5.0f, 6.0f}};
  const auto jumped = back(Event{bolt});
  REQUIRE(jumped);
  CHECK(std::get<Lightning>(*jumped) == bolt);
  for (Cue c : {Cue::Enchanted, Cue::Chill, Cue::Zap}) {
    const auto got = back(Event{SoundCue{c, {1.0f, 2.0f, 3.0f}}});
    REQUIRE(got);
    CHECK(std::get<SoundCue>(*got).cue == c);
  }
  const auto block = back(Event{BlockChanged{{1, 70, 2}, BlockType::ENCHANTING_TABLE}});
  REQUIRE(block);
  CHECK(std::get<BlockChanged>(*block).type == BlockType::ENCHANTING_TABLE);
}
