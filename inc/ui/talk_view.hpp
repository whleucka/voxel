#pragma once

#include "inventory/inventory.hpp"
#include "npc/dialogue.hpp"
#include <cstdint>
#include <optional>

class Hud;

// The player's side of a talk: whether the shop is showing, and what they
// have to trade with.
struct ShopView {
  bool open = false;
  bool trades = false; // false where there's no money
  uint32_t coins = 0;
  const Inventory *inventory = nullptr;
  const Hud *hud = nullptr; // for the icons
};

struct TalkAction {
  bool more = false;  // "Tell me more"
  bool shop = false;  // open or shut the shop
  bool close = false;
  struct Deal { uint8_t offer = 0; bool buying = true; };
  std::optional<Deal> deal;
};

// The box along the bottom of the screen while talking to a villager.
TalkAction drawTalk(uint32_t variant, const Talk &talk, const ShopView &shop);
