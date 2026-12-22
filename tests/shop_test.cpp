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

TEST_CASE("making something from bought goods never turns a profit") {
  const Prices p;
  auto worth = [&](ItemId id) { return p.worth.contains(id) ? p.worth.at(id) : 0.0; };
  for (const Recipe &r : recipes()) {
    double cost = 0.0;
    bool buyable = true;
    for (const Ingredient &in : r.needs) {
      double best = -1.0;
      for (ItemId id : in.any_of)
        if (p.cost.contains(id) && (best < 0 || p.cost.at(id) < best)) best = p.cost.at(id);
      buyable &= best >= 0;
      cost += best * in.count;
    }
    if (!buyable) continue;
    CAPTURE(static_cast<int>(r.makes.id));
    CHECK(worth(r.makes.id) * r.makes.count < cost);
  }
  for (const auto &[id, each] : p.cost)
    if (const auto cooked = smeltResult(id)) {
      CAPTURE(static_cast<int>(id));
      CHECK(worth(*cooked) < each);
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
