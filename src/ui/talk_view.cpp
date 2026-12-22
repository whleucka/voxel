#include "ui/talk_view.hpp"
#include "imgui/imgui.h"
#include "item/item.hpp"
#include "item/recipes.hpp"
#include "npc/shop.hpp"
#include "npc/villager.hpp"
#include "ui/hud.hpp"
#include "ui/menu_style.hpp"
#include <algorithm>
#include <string>

namespace {

// One row for each thing they trade: what it is, how many you have, and a
// button to buy it or sell it.
void drawShop(uint32_t variant, const ShopView &shop, TalkAction &action) {
  const std::vector<Offer> offers = shopOffers(variant);
  const float row = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
  const float height = std::min(row * (offers.size() + 0.5f), ImGui::GetIO().DisplaySize.y * 0.5f);
  ImGui::Separator();
  ImGui::Text("Your coins: %u", shop.coins);
  ImGui::BeginChild("##offers", ImVec2(0, height));
  const float width = ImGui::GetContentRegionAvail().x;
  for (int i = 0; i < static_cast<int>(offers.size()); ++i) {
    const Offer &o = offers[i];
    ImGui::PushID(i);
    const float icon = ImGui::GetFrameHeight();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    shop.hud->drawItemIcon(ImGui::GetWindowDrawList(), {at.x, at.y, icon, icon}, o.lot.id, 1.0f, 1.0f);
    ImGui::Dummy(ImVec2(icon, icon));
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    const std::string_view name = itemDef(o.lot.id).name;
    ImGui::Text("%.*s x%d", static_cast<int>(name.size()), name.data(), o.lot.count);
    ImGui::SameLine(width * 0.54f);
    const int have = countOf(*shop.inventory, {{o.lot.id}, 1});
    ImGui::TextDisabled("have %d", have);
    if (o.buy) {
      ImGui::SameLine(width * 0.68f);
      ImGui::BeginDisabled(shop.coins < o.buy || !buyLot(o, *shop.inventory));
      if (ImGui::Button(("Buy " + std::to_string(o.buy)).c_str(), ImVec2(width * 0.15f, 0)))
        action.deal = TalkAction::Deal{static_cast<uint8_t>(i), true};
      ImGui::EndDisabled();
    }
    if (o.sell) {
      ImGui::SameLine(width * 0.84f);
      ImGui::BeginDisabled(!sellLot(o, *shop.inventory));
      if (ImGui::Button(("Sell " + std::to_string(o.sell)).c_str(), ImVec2(width * 0.15f, 0)))
        action.deal = TalkAction::Deal{static_cast<uint8_t>(i), false};
      ImGui::EndDisabled();
    }
    ImGui::PopID();
  }
  ImGui::EndChild();
}

void itemLine(const ShopView &shop, ItemId id, int count) {
  const float icon = ImGui::GetFrameHeight();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  shop.hud->drawItemIcon(ImGui::GetWindowDrawList(), {at.x, at.y, icon, icon}, id, 1.0f, 1.0f);
  ImGui::Dummy(ImVec2(icon, icon));
  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
  const std::string_view name = itemDef(id).name;
  ImGui::Text("%.*s x%d", static_cast<int>(name.size()), name.data(), count);
}

// Each swap: what you get, then what they want for it and how much you have.
void drawSwaps(uint32_t variant, const ShopView &shop, TalkAction &action) {
  const std::vector<Recipe> swaps = swapOffers(variant);
  for (int i = 0; i < static_cast<int>(swaps.size()); ++i) {
    const Recipe &s = swaps[i];
    ImGui::PushID(i);
    ImGui::Separator();
    itemLine(shop, s.makes.id, s.makes.count);
    ImGui::SameLine(ImGui::GetContentRegionMax().x - 110.0f);
    ImGui::BeginDisabled(!craftOnce(s, *shop.inventory));
    if (ImGui::Button("Swap", ImVec2(110.0f, 0))) action.swap = static_cast<uint8_t>(i);
    ImGui::EndDisabled();
    ImGui::TextDisabled("for");
    for (const Ingredient &in : s.needs) {
      itemLine(shop, in.any_of.front(), in.count);
      ImGui::SameLine(ImGui::GetContentRegionMax().x * 0.68f);
      ImGui::TextDisabled("have %d", countOf(*shop.inventory, in));
    }
    ImGui::PopID();
  }
}

} // namespace

TalkAction drawTalk(uint32_t variant, const Talk &talk, const ShopView &shop) {
  TalkAction action;
  const ImGuiIO &io = ImGui::GetIO();
  ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.92f),
                          ImGuiCond_Always, ImVec2(0.5f, 1.0f));
  ImGui::SetNextWindowSize(ImVec2(std::min(620.0f, io.DisplaySize.x - 32.0f), 0),
                           ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.9f);
  ImGui::Begin("##talk", nullptr,
               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar);
  ImGui::PushFont(nullptr, kMenuFontSize);
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.00f, 0.86f, 0.60f, 1.0f));
  ImGui::TextUnformatted(villagerTitle(variant).c_str());
  ImGui::PopStyleColor();
  ImGui::Separator();
  ImGui::PushTextWrapPos(0.0f);
  ImGui::TextUnformatted(villagerLine(variant, talk).c_str());
  ImGui::PopTextWrapPos();
  ImGui::Spacing();
  // The buttons share the box's width: traders have one more.
  const int buttons = 2 + (shop.trades ? 1 + (isTrader(variant) ? 1 : 0) : 0);
  const ImVec2 size((ImGui::GetContentRegionAvail().x -
                     ImGui::GetStyle().ItemSpacing.x * (buttons - 1)) / buttons,
                    0);
  action.more = ImGui::Button("Tell me more", size);
  if (shop.trades) {
    ImGui::SameLine();
    const bool open = shop.page == TalkPage::Shop;
    if (ImGui::Button(open ? "Close shop" : "Trade", size))
      action.turn_to = open ? TalkPage::Chat : TalkPage::Shop;
    if (isTrader(variant)) {
      ImGui::SameLine();
      const bool swapping = shop.page == TalkPage::Swaps;
      if (ImGui::Button(swapping ? "Close swaps" : "Swap", size))
        action.turn_to = swapping ? TalkPage::Chat : TalkPage::Swaps;
    }
  }
  ImGui::SameLine();
  action.close = ImGui::Button("Goodbye", size);
  if (shop.page == TalkPage::Shop) drawShop(variant, shop, action);
  if (shop.page == TalkPage::Swaps) drawSwaps(variant, shop, action);
  ImGui::PopFont();
  ImGui::End();
  return action;
}
