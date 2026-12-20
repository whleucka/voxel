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
  const int expected[kArmorMaterials] = {22, 33, 44, 66, 66, 88};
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

TEST_CASE("armor: points soak damage, and what's left over gets through") {
  Inventory inv = dressed(ArmorMaterial::Copper);
  CHECK(inv.absorb(5) == 0);
  CHECK(inv.armorLeft() == 17);
  CHECK(inv.absorb(20) == 3);
  CHECK(inv.armorLeft() == 0);
  CHECK(inv.absorb(4) == 4);
  // Spent pieces stay on.
  for (const ItemStack &s : inv.armor()) CHECK_FALSE(s.empty());
  CHECK(Inventory{}.absorb(3) == 3);
}

TEST_CASE("armor: a point's cover grows with level, and what's left of it carries") {
  CHECK(armorCover(0) == 80);   // 4 HP
  CHECK(armorCover(20) == 140); // 7 HP

  Inventory low = dressed(ArmorMaterial::Copper);
  CHECK(low.absorb(5, armorCover(0)) == 0); // two points, 3 HP of the second left
  CHECK(low.armorLeft() == 20);
  CHECK(low.absorb(3, armorCover(0)) == 0); // all from what was left
  CHECK(low.armorLeft() == 20);
  CHECK(low.absorb(1, armorCover(0)) == 0);
  CHECK(low.armorLeft() == 19);
  CHECK(low.absorb(100, armorCover(0)) == 100 - 3 - 19 * 4);
  CHECK(low.armorLeft() == 0);

  Inventory top = dressed(ArmorMaterial::Copper);
  CHECK(top.absorb(5, armorCover(20)) == 0); // one point, 2 HP left
  CHECK(top.armorLeft() == 21);
  CHECK(top.absorb(2, armorCover(20)) == 0);
  CHECK(top.armorLeft() == 21);
  CHECK(top.absorb(1, armorCover(20)) == 0);
  CHECK(top.armorLeft() == 20);
  CHECK(top.absorb(200, armorCover(20)) == 200 - 6 - 20 * 7);

  // Taken off, nothing carries over to the next set.
  Inventory off = dressed(ArmorMaterial::Copper);
  CHECK(off.absorb(1, armorCover(0)) == 0);
  for (int p = 0; p < kArmorPieces; ++p) off.set(kArmorSlot0 + p, {});
  CHECK(off.absorb(1, armorCover(0)) == 1);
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

TEST_CASE("armor: its own ingot or gem repairs half a piece at a time") {
  Inventory inv;
  inv.set(kChest, {ItemId::IRON_CHESTPLATE, 1, 16}); // 16 points, all spent
  inv.set(0, {ItemId::COPPER_INGOT, 3});
  CHECK_FALSE(inv.move(0, kChest, 0)); // the wrong metal
  inv.set(1, {ItemId::IRON_INGOT, 3});
  CHECK(inv.move(1, kChest, 0));
  CHECK(inv.slot(kChest).wear == 8);
  CHECK(inv.slot(1).count == 2);
  CHECK(inv.move(1, kChest, 1));
  CHECK(inv.slot(kChest).wear == 0);
  CHECK_FALSE(inv.move(1, kChest, 0)); // nothing to mend
  CHECK(inv.slot(1).count == 1);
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
  CHECK(boots.wear == 1);
  CHECK_FALSE(repairArmor(ingots, boots));
}
