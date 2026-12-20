#include "ui/feats_view.hpp"
#include "imgui/imgui.h"
#include "ui/menu_style.hpp"
#include <algorithm>
#include <string>

namespace {

const ImVec4 kInk(1.00f, 0.86f, 0.60f, 1.0f);    // titles
const ImVec4 kChosen(0.93f, 0.63f, 0.26f, 0.85f); // the picked feat's button

} // namespace

FeatsAction drawFeats(int level, uint8_t picks) {
  FeatsAction action;
  const ImGuiIO &io = ImGui::GetIO();
  ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize,
                                                IM_COL32(0, 0, 0, 90));
  ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  const float width = std::min(620.0f, io.DisplaySize.x - 32.0f);
  ImGui::SetNextWindowSize(ImVec2(width, 0), ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.9f);
  ImGui::Begin("##feats", nullptr,
               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar);
  ImGui::PushFont(nullptr, kMenuFontSize);

  ImGui::PushStyleColor(ImGuiCol_Text, kInk);
  ImGui::PushFont(nullptr, kMenuFontSize * 1.4f);
  ImGui::TextUnformatted("My Feats");
  ImGui::PopFont();
  ImGui::PopStyleColor();
  ImGui::SameLine();
  const float close_w = 90.0f;
  ImGui::SetCursorPosX(ImGui::GetWindowWidth() - close_w - ImGui::GetStyle().WindowPadding.x);
  action.close = ImGui::Button("Close", ImVec2(close_w, 0));
  const std::string_view title = levelTitle(level);
  ImGui::Text("Level %d  %.*s", level, static_cast<int>(title.size()), title.data());
  ImGui::TextDisabled("Pick one of each pair. You can change your mind at any time.");

  const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
  for (int tier = 0; tier < kFeatTiers; ++tier) {
    const bool open = level >= tierLevel(tier);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::PushStyleColor(ImGuiCol_Text, kInk);
    ImGui::Text(open ? "Level %d" : "Level %d (locked)", tierLevel(tier));
    ImGui::PopStyleColor();
    ImGui::BeginDisabled(!open);
    for (int side = 0; side < 2; ++side) {
      const Feat f = static_cast<Feat>(tier * 2 + side);
      if (side) ImGui::SameLine();
      ImGui::BeginGroup();
      const bool mine = picks & featBit(f);
      if (mine) ImGui::PushStyleColor(ImGuiCol_Button, kChosen);
      if (ImGui::Button(std::string(featName(f)).c_str(), ImVec2(half, 0)) && !mine)
        action.chosen = f;
      if (mine) ImGui::PopStyleColor();
      const std::string_view text = featText(f);
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + half);
      ImGui::TextUnformatted(text.data(), text.data() + text.size());
      ImGui::PopTextWrapPos();
      ImGui::EndGroup();
    }
    ImGui::EndDisabled();
  }

  ImGui::PopFont();
  ImGui::End();
  return action;
}
