#include "doctest/doctest.h"
#include "item/recipes.hpp"
#include "item/smelting.hpp"
#include "npc/shop.hpp"
#include "npc/villager.hpp"
#include <algorithm>
#include <map>

namespace {

std::vector<uint32_t> everyShop() {
  std::vector<uint32_t> out;
  for (int biome = 0; biome <= static_cast<int>(BiomeType::BAMBOO_FOREST); ++biome)
    for (int role = 0; role < kVillagerRoles; ++role)
      out.push_back(villagerVariant(static_cast<BiomeType>(biome),
                                    static_cast<VillagerRole>(role), 1));
  return out;
}

// The cheapest a thing can be had, and the most anyone pays for it, by the one.
struct Prices {
  std::map<ItemId, double> cost, worth;
  Prices() {
    for (uint32_t v : everyShop())
      for (const Offer &o : shopOffers(v)) {
        if (o.buy) {
          const double each = double(o.buy) / o.lot.count;
          auto [it, fresh] = cost.try_emplace(o.lot.id, each);
          it->second = std::min(it->second, each);
        }
        if (o.sell) worth[o.lot.id] = std::max(worth[o.lot.id], double(o.sell) / o.lot.count);
      }
  }
};

} // namespace

TEST_CASE("nothing sells for what it can be bought for") {
  const Prices p;
  for (const auto &[id, worth] : p.worth) {
    CAPTURE(static_cast<int>(id));
    if (auto it = p.cost.find(id); it != p.cost.end()) CHECK(worth < it->second);
  }
}

// Buy, swap, craft and cook in any order, as cheaply as can be: none of it
// may be worth selling.
TEST_CASE("no chain of buying, swapping, crafting and cooking turns a profit") {
  const Prices p;
  std::map<ItemId, double> cost = p.cost;
  std::vector<Recipe> ways = recipes();
  int traders = 0;
  for (uint32_t seed = 0; seed < 4000; ++seed) {
    const uint32_t v = villagerVariant(BiomeType::PLAINS, VillagerRole::Farmer, seed * 4099);
    for (const Recipe &s : swapOffers(v)) ways.push_back(s);
    traders += isTrader(v);
  }
  REQUIRE(traders > 0);
  bool cheaper = true;
  for (int round = 0; cheaper && round < 50; ++round) {
    cheaper = false;
    auto offer = [&](ItemId id, double each) {
      auto [it, fresh] = cost.try_emplace(id, each);
      if (!fresh && each >= it->second - 1e-9) return;
      it->second = each;
      cheaper = true;
    };
    for (const Recipe &r : ways) {
      double total = 0.0;
      bool have = true;
      for (const Ingredient &in : r.needs) {
        double best = -1.0;
        for (ItemId id : in.any_of)
          if (cost.contains(id) && (best < 0 || cost.at(id) < best)) best = cost.at(id);
        have &= best >= 0;
        total += best * in.count;
      }
      if (have) offer(r.makes.id, total / r.makes.count);
    }
    for (const auto &[id, each] : std::map(cost))
      if (const auto cooked = smeltResult(id)) offer(*cooked, each);
  }
  CHECK_FALSE(cheaper); // a way to get things ever cheaper would be a loop too
  for (const auto &[id, worth] : p.worth) {
    CAPTURE(static_cast<int>(id));
    if (cost.contains(id)) CHECK(worth < cost.at(id));
  }
}

TEST_CASE("only traders swap, two different things, and all of a swap or none") {
  const uint32_t trader = villagerVariant(BiomeType::PLAINS, VillagerRole::Fisher, 0);
  const uint32_t other = villagerVariant(BiomeType::PLAINS, VillagerRole::Fisher, 1u << 20);
  REQUIRE(isTrader(trader));
  CHECK_FALSE(isTrader(other));
  CHECK(swapOffers(other).empty());
  for (uint32_t seed = 0; seed < 500; ++seed) {
    const auto swaps = swapOffers(villagerVariant(BiomeType::PLAINS, VillagerRole::Fisher, seed));
    REQUIRE(swaps.size() == 2);
    CHECK(swaps[0].makes.id != swaps[1].makes.id);
    for (const Recipe &s : swaps) {
      Inventory inv;
      CHECK_FALSE(craftOnce(s, inv));
      for (const Ingredient &in : s.needs) inv.add({in.any_of.front(), in.count});
      const auto after = craftOnce(s, inv);
      REQUIRE(after);
      CHECK(countOf(*after, {{s.makes.id}, 1}) == s.makes.count);
    }
  }
}

TEST_CASE("every shop has things to sell, and a list short enough to number") {
  for (uint32_t v : everyShop()) {
    const std::vector<Offer> offers = shopOffers(v);
    CHECK(offers.size() < 256);
    CHECK(std::ranges::any_of(offers, [](const Offer &o) { return o.buy > 0; }));
    for (const Offer &o : offers) {
      CHECK(o.lot.id != ItemId::NONE);
      CHECK(o.lot.count >= 1);
      CHECK(o.lot.count <= itemDef(o.lot.id).max_stack);
      CHECK((o.buy || o.sell));
    }
  }
}

TEST_CASE("a lot is bought or sold whole, or not at all") {
  const Offer bread{{ItemId::BREAD, 2}, 8, 2};
  Inventory inv;
  CHECK_FALSE(sellLot(bread, inv)); // none to sell
  inv.set(3, {ItemId::BREAD, 1});
  CHECK_FALSE(sellLot(bread, inv)); // not enough
  const auto bought = buyLot(bread, inv);
  REQUIRE(bought);
  CHECK(countOf(*bought, {{ItemId::BREAD}, 1}) == 3);
  const auto sold = sellLot(bread, *bought);
  REQUIRE(sold);
  CHECK(countOf(*sold, {{ItemId::BREAD}, 1}) == 1);
  Inventory full;
  for (int i = 0; i < kInventorySlots; ++i) full.set(i, {ItemId::COAL, 64});
  CHECK_FALSE(buyLot(bread, full));
}
