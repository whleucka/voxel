#pragma once

#include "inventory/inventory.hpp"
#include "npc/dialogue.hpp"
#include <cstdint>
#include <optional>

class Hud;

// The player's side of a talk: which list is showing, and what they have to
// trade with.
enum class TalkPage : uint8_t { Chat, Shop, Swaps };
struct ShopView {
  TalkPage page = TalkPage::Chat;
  bool trades = false; // false where there's no money
  uint32_t coins = 0;
  const Inventory *inventory = nullptr;
  const Hud *hud = nullptr; // for the icons
};

struct TalkAction {
  bool more = false;  // "Tell me more"
  std::optional<TalkPage> turn_to; // open the shop or swaps, or shut them
  bool close = false;
  struct Deal { uint8_t offer = 0; bool buying = true; };
  std::optional<Deal> deal;
  std::optional<uint8_t> swap; // which of swapOffers()
};

// The box along the bottom of the screen while talking to a villager.
TalkAction drawTalk(uint32_t variant, const Talk &talk, const ShopView &shop);
