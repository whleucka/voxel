#include "ui/menu_style.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>

namespace {

Rect g_last_panel;
// Each panel's height last frame, to keep it on screen.
std::unordered_map<std::string, float> g_panel_heights;
std::string g_panel_id;

float linear(int c) { return std::pow(static_cast<float>(c) / 255.0f, 2.2f); }

struct Block {
  ImU32 face, light, shade;
};

// The wooden frame round a panel, with a stud at each corner.
void panelFrame(ImDrawList *dl, ImVec2 a, ImVec2 b) {
  dl->PushClipRect(a, b, false);
  dl->AddRect(ImVec2(a.x + 2.5f, a.y + 2.5f), ImVec2(b.x - 2.5f, b.y - 2.5f),
              menuColor(128, 90, 52), 3.0f, 0, 3.0f);
  dl->AddRect(ImVec2(a.x + 0.5f, a.y + 0.5f), ImVec2(b.x - 0.5f, b.y - 0.5f),
              menuColor(30, 22, 16), 4.0f, 0, 1.0f);
  dl->AddRect(ImVec2(a.x + 4.5f, a.y + 4.5f), ImVec2(b.x - 4.5f, b.y - 4.5f),
              menuColor(178, 134, 80, 0.55f), 2.0f, 0, 1.0f);
  for (float x : {a.x + 1.0f, b.x - 7.0f})
    for (float y : {a.y + 1.0f, b.y - 7.0f}) {
      dl->AddRectFilled(ImVec2(x, y), ImVec2(x + 6, y + 6), menuColor(58, 40, 24));
      dl->AddRectFilled(ImVec2(x + 1, y + 1), ImVec2(x + 4, y + 4), menuColor(232, 188, 108));
    }
  dl->PopClipRect();
}

} // namespace

ImVec4 menuColorVec(int r, int g, int b, float a) {
  return ImVec4(linear(r), linear(g), linear(b), a);
}

ImU32 menuColor(int r, int g, int b, float a) {
  return ImGui::ColorConvertFloat4ToU32(menuColorVec(r, g, b, a));
}

void applyMenuStyle() {
  ImGuiStyle &s = ImGui::GetStyle();
  s.WindowRounding = 4.0f;
  s.FrameRounding = 2.0f;
  s.GrabRounding = 1.0f;
  s.PopupRounding = 2.0f;
  s.ScrollbarRounding = 2.0f;
  s.TabRounding = 2.0f;
  s.WindowPadding = ImVec2(20, 18);
  s.FramePadding = ImVec2(10, 6);
  s.ItemSpacing = ImVec2(10, 8);
  s.WindowBorderSize = 0.0f;
  s.FrameBorderSize = 0.0f;

  ImVec4 *c = s.Colors;
  // ImGui's own colours are meant as seen; make them linear like ours.
  for (int i = 0; i < ImGuiCol_COUNT; ++i)
    c[i] = ImVec4(std::pow(c[i].x, 2.2f), std::pow(c[i].y, 2.2f), std::pow(c[i].z, 2.2f), c[i].w);
  c[ImGuiCol_Text] = menuColorVec(244, 238, 220);
  c[ImGuiCol_TextDisabled] = menuColorVec(160, 166, 148);
  c[ImGuiCol_WindowBg] = menuColorVec(34, 42, 38);
  c[ImGuiCol_PopupBg] = menuColorVec(34, 42, 38, 0.98f);
  c[ImGuiCol_Button] = menuColorVec(84, 96, 90);
  c[ImGuiCol_ButtonHovered] = menuColorVec(178, 118, 48);
  c[ImGuiCol_ButtonActive] = menuColorVec(208, 144, 62);
  c[ImGuiCol_FrameBg] = menuColorVec(56, 66, 60);
  c[ImGuiCol_FrameBgHovered] = menuColorVec(80, 92, 82);
  c[ImGuiCol_FrameBgActive] = menuColorVec(96, 108, 94);
  c[ImGuiCol_SliderGrab] = menuColorVec(222, 160, 76);
  c[ImGuiCol_SliderGrabActive] = menuColorVec(246, 192, 100);
  c[ImGuiCol_CheckMark] = menuColorVec(166, 214, 100);
  c[ImGuiCol_Header] = menuColorVec(92, 140, 66, 0.85f);
  c[ImGuiCol_HeaderHovered] = menuColorVec(178, 118, 48, 0.9f);
  c[ImGuiCol_HeaderActive] = menuColorVec(208, 144, 62);
  c[ImGuiCol_NavCursor] = menuColorVec(255, 226, 140);
  c[ImGuiCol_Separator] = menuColorVec(178, 134, 80, 0.45f);
  c[ImGuiCol_ScrollbarBg] = menuColorVec(24, 30, 27, 0.8f);
  c[ImGuiCol_ScrollbarGrab] = menuColorVec(108, 122, 108);
  c[ImGuiCol_ScrollbarGrabHovered] = menuColorVec(140, 156, 136);
  c[ImGuiCol_ScrollbarGrabActive] = menuColorVec(178, 118, 48);
  c[ImGuiCol_TableHeaderBg] = menuColorVec(92, 66, 42);
  c[ImGuiCol_TableBorderStrong] = menuColorVec(128, 90, 52);
  c[ImGuiCol_TableBorderLight] = menuColorVec(178, 134, 80, 0.3f);
  c[ImGuiCol_TableRowBg] = menuColorVec(46, 55, 50, 0.6f);
  c[ImGuiCol_TableRowBgAlt] = menuColorVec(56, 66, 60, 0.6f);
  c[ImGuiCol_Tab] = menuColorVec(56, 66, 60);
  c[ImGuiCol_TabHovered] = menuColorVec(178, 118, 48);
  c[ImGuiCol_TabSelected] = menuColorVec(92, 140, 66);
  c[ImGuiCol_TabSelectedOverline] = menuColorVec(166, 214, 100);
  c[ImGuiCol_TitleBg] = menuColorVec(56, 42, 28);
  c[ImGuiCol_TitleBgActive] = menuColorVec(92, 66, 42);
  c[ImGuiCol_TextSelectedBg] = menuColorVec(222, 160, 76, 0.5f);
}

void beginMenuPanel(const char *id, float width, float y_frac) {
  const ImGuiIO &io = ImGui::GetIO();
  const float w = std::min(width, io.DisplaySize.x - 16.0f);
  const float max_h = std::max(64.0f, io.DisplaySize.y - 16.0f);
  g_panel_id = id;
  const float h = std::min(g_panel_heights[g_panel_id], max_h);
  const float centre = std::max(8.0f + h * 0.5f,
                                std::min(io.DisplaySize.y * y_frac,
                                         io.DisplaySize.y - 8.0f - h * 0.5f));
  ImGui::SetNextWindowPos(ImVec2(std::round(io.DisplaySize.x * 0.5f), std::round(centre)),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSizeConstraints(ImVec2(w, 0), ImVec2(w, max_h));
  ImGui::SetNextWindowSize(ImVec2(w, 0), ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.95f);
  ImGui::Begin(id, nullptr,
               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoTitleBar);
  const ImVec2 at = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
  g_last_panel = {at.x, at.y, size.x, size.y};
  panelFrame(ImGui::GetWindowDrawList(), at, ImVec2(at.x + size.x, at.y + size.y));
  ImGui::PushFont(nullptr, kMenuFontSize);
}

void endMenuPanel() {
  g_panel_heights[g_panel_id] = ImGui::GetWindowSize().y;
  ImGui::PopFont();
  ImGui::End();
}

Rect lastMenuPanel() { return g_last_panel; }

bool blockButton(const char *label, ImVec2 size, bool primary) {
  ImDrawList *dl = ImGui::GetWindowDrawList();
  // The label first (on the upper layer), then the block behind it, once we
  // know whether it's hovered.
  ImDrawListSplitter layers;
  layers.Split(dl, 2);
  layers.SetCurrentChannel(dl, 1);
  const ImVec4 clear(0, 0, 0, 0);
  ImGui::PushStyleColor(ImGuiCol_Button, clear);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, clear);
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, clear);
  const bool pressed = ImGui::Button(label, size);
  ImGui::PopStyleColor(3);

  const bool held = ImGui::IsItemActive();
  const bool lit = ImGui::IsItemHovered() ||
                   (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
  const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
  auto col = [](int r, int g, int bl) { // fades with BeginDisabled
    return ImGui::GetColorU32(menuColorVec(r, g, bl));
  };
  const Block block =
      lit       ? Block{col(178, 118, 48), col(240, 190, 100), col(112, 70, 28)}
      : primary ? Block{col(78, 130, 58), col(136, 188, 86), col(46, 82, 38)}
                : Block{col(84, 96, 90), col(130, 146, 134), col(52, 60, 56)};
  const float edge = std::max(2.0f, std::round((b.y - a.y) * 0.09f));
  const float lip = held ? edge * 0.5f : edge * 1.6f;

  layers.SetCurrentChannel(dl, 0);
  dl->AddRectFilled(ImVec2(a.x - 2, a.y - 2), ImVec2(b.x + 2, b.y + 2), col(22, 24, 20), 3.0f);
  dl->AddRectFilled(a, b, block.face);
  dl->AddRectFilled(a, ImVec2(b.x, a.y + edge), block.light);
  dl->AddRectFilled(ImVec2(a.x, b.y - lip), b, block.shade);
  // Grain: a few darker and lighter pixels, the same for a button every time.
  const float px = 3.0f;
  unsigned h = 2166136261u;
  for (const char *p = label; *p; ++p) h = (h ^ static_cast<unsigned char>(*p)) * 16777619u;
  const int cols = static_cast<int>((b.x - a.x) / px), rows = static_cast<int>((b.y - a.y - edge - lip) / px);
  for (int i = 0; cols > 0 && rows > 0 && i < cols * rows / 34; ++i) {
    h = h * 1664525u + 1013904223u;
    const float x = a.x + static_cast<float>((h >> 8) % static_cast<unsigned>(cols)) * px;
    const float y = a.y + edge + static_cast<float>((h >> 20) % static_cast<unsigned>(rows)) * px;
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + px, y + px),
                      i % 2 ? col(0, 0, 0) & 0x18FFFFFF : col(255, 255, 255) & 0x0CFFFFFF);
  }
  if (lit) { // grass grows over the top edge
    for (float x = a.x; x + px <= b.x; x += px) {
      h = h * 1664525u + 1013904223u;
      const float up = static_cast<float>(h >> 29 & 3) * 1.0f;
      const float down = edge + static_cast<float>(h >> 27 & 3);
      dl->AddRectFilled(ImVec2(x, a.y - up), ImVec2(x + px, a.y + down),
                        h >> 26 & 1 ? col(120, 184, 68) : col(92, 154, 56));
    }
  }
  layers.Merge(dl);
  return pressed;
}

bool menuButton(const char *label, float height, bool primary) {
  return blockButton(label, ImVec2(-1, height), primary);
}
