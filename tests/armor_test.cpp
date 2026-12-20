#include "doctest/doctest.h"
#include "inventory/inventory.hpp"
#include "item/recipes.hpp"
#include "item/tools.hpp"
#include "progress/progress.hpp"
#include "ui/hud_layout.hpp"
#include "ui/inventory_screen.hpp"
#include <set>

namespace {

constexpr int kHelmet = kArmorSlot0, kChest = kArmorSlot0 + 1;

Inventory dressed(ArmorMaterial m) {
  Inventory inv;
  for (int p = 0; p < kArmorPieces; ++p)
    inv.set(kArmorSlot0 + p, {armorItem(m, static_cast<ArmorPiece>(p)), 1});
  return inv;
}

} // namespace

TEST_CASE("armor: every material has five named pieces that don't stack") {
  std::set<std::string_view> names;
  for (int m = 0; m < kArmorMaterials; ++m)
    for (int p = 0; p < kArmorPieces; ++p) {
      const ItemId id = armorItem(static_cast<ArmorMaterial>(m), static_cast<ArmorPiece>(p));
      REQUIRE(isValidItem(id));
      CHECK(itemDef(id).max_stack == 1);
      CHECK(usesOf(id) == armorPoints(id));
      CHECK(toolOf(id).kind == ToolKind::None);
      names.insert(itemDef(id).name);
    }
  CHECK(names.size() == kArmorMaterials * kArmorPieces);
}

TEST_CASE("armor: full sets hold more the better the material") {
  const int expected[kArmorMaterials] = {110, 165, 220, 330, 330, 440};
  for (int m = 0; m < kArmorMaterials; ++m)
    CHECK(dressed(static_cast<ArmorMaterial>(m)).armorMax() == expected[m]);
}

TEST_CASE("armor: each piece has a recipe from its ingot or gem") {
  for (int m = 0; m < kArmorMaterials; ++m)
    for (int p = 0; p < kArmorPieces; ++p) {
      const auto material = static_cast<ArmorMaterial>(m);
      const ItemId id = armorItem(material, static_cast<ArmorPiece>(p));
      int found = 0;
      for (const Recipe &r : recipes()) {
        if (r.makes.id != id) continue;
        ++found;
        REQUIRE(r.needs.size() == 1);
        CHECK(r.needs[0].any_of == std::vector<ItemId>{armorIngredient(material)});
        CHECK(r.needs[0].count == armorCost(static_cast<ArmorPiece>(p)));
      }
      CHECK(found == 1);
    }
}

TEST_CASE("armor: full sets defend more the better the material") {
  const int expected[kArmorMaterials] = {4, 7, 9, 13, 13, 18};
  for (int m = 0; m < kArmorMaterials; ++m)
    CHECK(dressed(static_cast<ArmorMaterial>(m)).defense() == expected[m]);
  CHECK(Inventory{}.defense() == 0);
  Inventory one;
  one.set(kChest, {ItemId::IRON_CHESTPLATE, 1}); // 80 points
  CHECK(one.defense() == 3);
}

TEST_CASE("armor: each blocked hit spends a point, and spent pieces defend nothing") {
  Inventory inv = dressed(ArmorMaterial::Copper);
  CHECK(inv.wearArmor());
  CHECK(inv.armorLeft() == 109);
  // The least worn piece goes first: the chestplate (40) had the most.
  CHECK(inv.slot(kChest).wear == 1);
  for (int i = 0; i < 108; ++i) CHECK(inv.wearArmor());
  CHECK(inv.armorLeft() == 1);
  CHECK(inv.defense() > 0);
  CHECK(inv.wearArmor());
  CHECK(inv.defense() == 0);
  CHECK_FALSE(inv.wearArmor());
  // Spent pieces stay on.
  for (const ItemStack &s : inv.armor()) CHECK_FALSE(s.empty());
  // A spent chestplate drops out of a mixed set's defense.
  Inventory mixed = dressed(ArmorMaterial::Copper);
  mixed.set(kChest, {ItemId::COPPER_CHESTPLATE, 1, 40});
  CHECK(mixed.defense() == 3); // 70 points of the 110
}

TEST_CASE("armor: a slot takes only its own piece, and add never fills one") {
  Inventory inv;
  inv.add({ItemId::IRON_HELMET, 1});
  CHECK(inv.armor()[0].empty());
  CHECK_FALSE(inv.move(0, kChest, 0));
  CHECK(inv.move(0, kHelmet, 0));
  CHECK(inv.slot(kHelmet).id == ItemId::IRON_HELMET);
  inv.set(1, {ItemId::COAL, 1});
  CHECK_FALSE(inv.move(kHelmet, 1, 0)); // would swap coal onto their head
  CHECK_FALSE(inv.move(1, kHelmet, 0));
  inv.set(2, {ItemId::GOLD_HELMET, 1});
  CHECK(inv.move(2, kHelmet, 0)); // helmets swap
  CHECK(inv.slot(2).id == ItemId::IRON_HELMET);
  inv.set(kChest, {ItemId::COAL, 1});
  CHECK(inv.slot(kChest).empty());
}

TEST_CASE("armor: one of its own ingot or gem repairs a piece fully") {
  Inventory inv;
  inv.set(kChest, {ItemId::IRON_CHESTPLATE, 1, 80}); // 80 points, all spent
  inv.set(0, {ItemId::COPPER_INGOT, 3});
  CHECK_FALSE(inv.move(0, kChest, 0)); // the wrong metal
  inv.set(1, {ItemId::IRON_INGOT, 3});
  CHECK(inv.move(1, kChest, 0));
  CHECK(inv.slot(kChest).wear == 0);
  CHECK(inv.slot(1).count == 2);
  CHECK_FALSE(inv.move(1, kChest, 0)); // nothing to mend
  CHECK(inv.slot(1).count == 2);
  // In the inventory too, not only when worn.
  inv.set(5, {ItemId::DIAMOND_BOOTS, 1, 1});
  inv.set(6, {ItemId::DIAMOND, 1});
  CHECK(inv.move(6, 5, 0));
  CHECK(inv.slot(5).wear == 0);
  CHECK(inv.slot(6).empty());
}

TEST_CASE("armor: shift-click puts it on and takes it off") {
  InventoryScreen screen;
  Inventory inv;
  inv.set(3, {ItemId::RUBY_BOOTS, 1});
  auto on = screen.shiftClick(3, inv.slots());
  REQUIRE(on);
  CHECK(on->to == kArmorSlot0 + 4);
  REQUIRE(inv.move(on->from, on->to, on->count));
  screen.setArmor(inv.armor());
  auto off = screen.shiftClick(on->to, inv.slots());
  REQUIRE(off);
  CHECK(off->from == kArmorSlot0 + 4);
  CHECK(off->to == kHotbarSlots); // into storage first
  CHECK(inv.move(off->from, off->to, off->count));
  CHECK(inv.armor()[4].empty());
}

TEST_CASE("armor: slots and shield have their own room at every screen size") {
  for (auto [w, h] : {std::pair{800.0f, 600.0f}, {1280.0f, 720.0f}, {1920.0f, 1200.0f},
                      {3840.0f, 2160.0f}}) {
    CAPTURE(w);
    const HudLayout l(w, h);
    CHECK(l.armorPanel().y >= 0);
    CHECK(l.armorPanel().bottom() <= l.screenPanel().y);
    for (int i = kArmorSlot0; i < kArmorSlot0 + kArmorPieces; ++i) {
      const Rect r = l.screenSlot(i);
      CHECK(l.hitTestScreen(r.center().x, r.center().y) == i);
    }
    const Rect badge = l.armorBadge();
    CHECK(l.healthBar().right() <= badge.x);
    CHECK(badge.right() <= l.staminaBar().x);
    CHECK(badge.bottom() <= l.xpBar().y);
    CHECK(badge.y >= l.nameArea().bottom());
    CHECK(l.breathStrip().bottom() <= l.healthBar().y);
    CHECK(l.xpBar().h == l.healthBar().h);
    CHECK(l.xpBar().bottom() <= l.hotbarSlot(0).y);
  }
}

TEST_CASE("armor: repair works on any two stacks, and only the right two") {
  ItemStack ingots{ItemId::GOLD_INGOT, 1}, boots{ItemId::GOLD_BOOTS, 1, 3};
  CHECK(repairArmor(ingots, boots));
  CHECK(ingots.empty());
  CHECK(boots.wear == 0);
  CHECK_FALSE(repairArmor(ingots, boots));
}
