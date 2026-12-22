#pragma once

#include "inventory/inventory.hpp"
#include "item/item_stack.hpp"
#include "item/recipes.hpp"
#include <cstdint>
#include <optional>
#include <vector>

// What villagers trade, by their job and their land. Both sides work it out
// from the villager's variant; the Game decides every purchase and sale.
//
// Selling always pays less than buying costs, and nothing made from bought
// goods sells for more than they cost (tests/shop_test.cpp).

struct Offer {
  ItemStack lot;     // what changes hands at a time
  uint32_t buy = 0;  // coins to buy the lot; 0: they don't sell it
  uint32_t sell = 0; // coins they give for the lot; 0: they don't want it
};

std::vector<Offer> shopOffers(uint32_t variant);

// The inventory after buying or selling a lot. Nothing if there's no room,
// or not enough to sell. Coins are the caller's to check.
std::optional<Inventory> buyLot(const Offer &offer, const Inventory &inventory);
std::optional<Inventory> sellLot(const Offer &offer, const Inventory &inventory);

// Some villagers also swap: the right things for something hard to come by,
// no coins involved. A swap is made like a recipe (craftOnce()).
bool isTrader(uint32_t variant);
std::vector<Recipe> swapOffers(uint32_t variant); // none unless isTrader()
