#include "doctest/doctest.h"
#include "item/recipes.hpp"
#include "item/tools.hpp"

TEST_CASE("a bow is strung sticks, and arrows need a stick, a head and a feather") {
  const Recipe *bow = nullptr, *arrows = nullptr;
  for (const Recipe &r : recipes()) {
    if (r.makes.id == ItemId::BOW) bow = &r;
    if (r.makes.id == ItemId::ARROW) arrows = &r;
  }
  REQUIRE(bow);
  REQUIRE(arrows);
  CHECK(bow->makes.count == 1);
  CHECK(bow->needs_table);
  CHECK(bow->needs.size() == 2);
  CHECK(arrows->makes.count == 4);
  REQUIRE(arrows->needs.size() == 3);
  bool feather = false, head = false, stick = false;
  for (const Ingredient &in : arrows->needs) {
    for (ItemId id : in.any_of) {
      feather |= id == ItemId::FEATHER;
      head |= id == ItemId::COAL || id == ItemId::CHARCOAL;
      stick |= id == ItemId::STICKS;
    }
  }
  CHECK(feather);
  CHECK(head);
  CHECK(stick);
}

TEST_CASE("a bow wears out, and is one to a stack") {
  CHECK(usesOf(ItemId::BOW) > 0);
  CHECK(itemDef(ItemId::BOW).max_stack == 1);
  CHECK(itemDef(ItemId::ARROW).max_stack == 64);
  CHECK(usesOf(ItemId::ARROW) == 0);
}
