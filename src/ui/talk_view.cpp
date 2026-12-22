#include "ui/talk_view.hpp"
#include "imgui/imgui.h"
#include "npc/villager.hpp"
#include "ui/menu_style.hpp"
#include <algorithm>

TalkAction drawTalk(uint32_t variant, const Talk &talk) {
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
  ImGui::SameLine();
  action.close = ImGui::Button("Goodbye", ImVec2(130, 0));
  ImGui::PopFont();
  ImGui::End();
  return action;
}
