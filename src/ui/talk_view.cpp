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
  action.more = ImGui::Button("Tell me more", ImVec2(180, 0));
  if (shop.trades) {
    ImGui::SameLine();
    action.shop = ImGui::Button(shop.open ? "Close shop" : "Trade", ImVec2(150, 0));
  }
  ImGui::SameLine();
  action.close = ImGui::Button("Goodbye", ImVec2(130, 0));
  if (shop.open) drawShop(variant, shop, action);
  ImGui::PopFont();
  ImGui::End();
  return action;
}
