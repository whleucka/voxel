#include "ui/settings_page.hpp"
#include "core/config.hpp"
#include "core/constants.hpp"
#include <cfloat>
#include "imgui/imgui.h"
#include "ui/menu_style.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <random>
#include <span>
#include <string>

namespace {

SettingsPage::Preview g_preview;

std::string capitalized(const char *name) {
  std::string out = name;
  if (!out.empty()) out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
  return out;
}

// Steps through a list of names with an arrow either side, round and round.
void stepperRow(const char *label, std::span<const char *const> names, uint8_t &value,
                const char *first) {
  constexpr float kNameWidth = 120.0f;
  const int count = static_cast<int>(names.size());
  int at = value < count ? value : 0;
  ImGui::PushID(label);
  ImGui::TextUnformatted(label);
  if (ImGui::ArrowButton("##back", ImGuiDir_Left)) at = (at + count - 1) % count;
  ImGui::SameLine(0, 8);
  std::string name = at == 0 ? first : capitalized(names[at]);
  std::replace(name.begin(), name.end(), '-', ' ');
  const float left = ImGui::GetCursorPosX();
  ImGui::SetCursorPosX(left + (kNameWidth - ImGui::CalcTextSize(name.c_str()).x) / 2);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(name.c_str());
  ImGui::SameLine(0, 0);
  ImGui::SetCursorPosX(left + kNameWidth + 8);
  if (ImGui::ArrowButton("##next", ImGuiDir_Right)) at = (at + 1) % count;
  ImGui::PopID();
  value = static_cast<uint8_t>(at);
}

// Every choice but the figure, picked at random.
void surprise(PlayerLook &look) {
  static std::mt19937 rng{std::random_device{}()};
  auto pick = [](size_t count) {
    return static_cast<uint8_t>(std::uniform_int_distribution<size_t>(0, count - 1)(rng));
  };
  // Skin stays as chosen.
  for (LookPart part : {LookPart::Shirt, LookPart::Hair, LookPart::Eyes, LookPart::Bottom,
                        LookPart::Shoes})
    lookField(look, part) = pick(lookSwatches(part).size());
  look.hair_style = pick(std::size(kHairStyleNames));
  look.hat = pick(std::size(kHatNames));
  look.glasses = pick(std::size(kGlassesNames));
  look.earrings = pick(std::size(kEarringNames));
  look.top = pick(std::size(kTopNames));
  look.bottom = pick(std::size(kBottomNames));
}

// One row of colours. The framebuffer encodes sRGB itself, so ImGui's colours
// go in linear, to match the figure.
void swatchRow(const char *label, LookPart part, PlayerLook &look, const std::string &name) {
  constexpr float kSize = 24.0f;
  // Long lists take two rows; the shirts are the longest single one.
  const size_t kPerRow = part == LookPart::Hair ? 8 : part == LookPart::Bottom ? 6 : 11;
  ImGui::TextUnformatted(label);
  ImGui::PushID(label);
  uint8_t &value = lookField(look, part);
  std::span<const LookSwatch> swatches = lookSwatches(part);
  for (size_t i = 0; i < swatches.size(); ++i) {
    const bool is_auto = part == LookPart::Shirt && i == 0;
    const glm::vec3 c = is_auto ? playerColor(name) : swatches[i].color;
    if (i % kPerRow != 0) ImGui::SameLine(0, 4);
    ImGui::PushID(static_cast<int>(i));
    if (ImGui::ColorButton("##swatch",
                           ImVec4(std::pow(c.r, 2.2f), std::pow(c.g, 2.2f), std::pow(c.b, 2.2f), 1.0f),
                           ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoBorder,
                           ImVec2(kSize, kSize)))
      value = static_cast<uint8_t>(i);
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", is_auto ? "Auto (from your name)" : capitalized(swatches[i].name).c_str());
    if (value == i)
      ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                          IM_COL32(255, 255, 255, 255), 3.0f, 0, 2.5f);
    ImGui::PopID();
  }
  ImGui::PopID();
}

} // namespace

void SettingsPage::setPreview(Preview preview) { g_preview = std::move(preview); }

bool SettingsPage::back() {
  if (on_credits) {
    on_credits = false;
    return true;
  }
  if (!on_character) return false;
  on_character = false;
  saveServerProperties();
  return true;
}

void SettingsPage::drawCredits() {
  beginMenuPanel("##credits", 480, 0.55f);
  ImGui::TextUnformatted("Credits");
  ImGui::Separator();
  // Scrolls if the window is short, so Done always shows.
  ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0),
                                      ImVec2(FLT_MAX, ImGui::GetIO().DisplaySize.y * 0.6f));
  ImGui::BeginChild("##credits_list", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY);
  ImGui::TextUnformatted("Created by William Hleucka");
  ImGui::TextUnformatted("Built for Alex and Aria");
  ImGui::Spacing();
  ImGui::TextUnformatted("Music");
  ImGui::TextWrapped("\"Morning\" Kevin MacLeod (incompetech.com). Licensed under Creative "
                     "Commons: By Attribution 4.0, creativecommons.org/licenses/by/4.0/");
  ImGui::TextWrapped("\"Bluebonnet in B Major\" by Kistol, CC0");
  ImGui::TextWrapped("\"The Last Leaf of the Fall\" by HitCtrl (opengameart.org), CC BY 3.0, "
                     "creativecommons.org/licenses/by/3.0/");
  ImGui::TextWrapped("\"Starlight, Starbright\" by Tsorthan Grove, CC0");
  ImGui::TextWrapped("\"Determined Pursuit\" by Emma_MA, CC0");
  ImGui::TextWrapped("Tracks were trimmed, faded, volume-matched and re-encoded.");
  ImGui::Spacing();
  ImGui::TextUnformatted("Sound effects");
  ImGui::TextUnformatted("RPG Audio and Impact Sounds by Kenney");
  ImGui::TextUnformatted("(kenney.nl), CC0");
  ImGui::Spacing();
  ImGui::TextUnformatted("Built with");
  ImGui::TextWrapped("GLFW, GLAD, Dear ImGui, stb_image, stb_vorbis, miniaudio");
  ImGui::EndChild();
  ImGui::Spacing();
  bool done = menuButton("Done", 38.0f, true);
  endMenuPanel();
  if (done) on_credits = false;
}

void SettingsPage::drawCharacter(Settings &s) {
  constexpr float kFigureWidth = 170.0f, kFigureHeight = 270.0f;
  beginMenuPanel("##character", 750, 0.55f);
  ImGui::TextUnformatted("Character");
  ImGui::Separator();

  if (g_preview) {
    // Twice the pixels it's shown at, so the edges stay clean. Flipped: GL's
    // rows start at the bottom.
    unsigned int texture = g_preview(s.player_look, s.player_name, static_cast<int>(kFigureWidth * 2),
                                     static_cast<int>(kFigureHeight * 2));
    ImGui::Image(static_cast<ImTextureID>(texture), ImVec2(kFigureWidth, kFigureHeight),
                 ImVec2(0, 1), ImVec2(1, 0));
    ImGui::SameLine(0, 16);
  }
  // Beside the figure, a half at a time: what's picked from a list on the
  // left, colours on the right.
  ImGui::BeginGroup();
  for (uint8_t i = 0; i < std::size(kFigureNames); ++i) {
    if (i > 0) ImGui::SameLine(0, 16);
    if (ImGui::RadioButton(capitalized(kFigureNames[i]).c_str(), s.player_look.figure == i))
      s.player_look.figure = i;
  }
  ImGui::SameLine(0, 40);
  if (blockButton("Head", ImVec2(100, 0), !on_clothes)) on_clothes = false;
  ImGui::SameLine();
  if (blockButton("Clothes", ImVec2(100, 0), on_clothes)) on_clothes = true;
  ImGui::Spacing();

  ImGui::BeginGroup();
  ImGui::Dummy(ImVec2(184, 0)); // both halves' left columns are this wide
  if (!on_clothes) {
    // Hair's "auto" is each figure's own, from before there were styles.
    stepperRow("Hair style", kHairStyleNames, s.player_look.hair_style, "Classic");
    stepperRow("Hat", kHatNames, s.player_look.hat, "None");
    stepperRow("Earrings", kEarringNames, s.player_look.earrings, "None");
    bool glasses = s.player_look.glasses != 0;
    if (ImGui::Checkbox("Glasses", &glasses)) s.player_look.glasses = glasses ? 1 : 0;
  } else {
    stepperRow("Top", kTopNames, s.player_look.top, "Classic");
    // A dress is the whole outfit, so what's under it can't be chosen.
    ImGui::BeginDisabled(s.player_look.top == static_cast<uint8_t>(TopStyle::Dress));
    stepperRow("Bottom", kBottomNames, s.player_look.bottom, "Classic");
    ImGui::EndDisabled();
  }
  ImGui::Spacing();
  if (blockButton("Surprise me", ImVec2(184, 0))) surprise(s.player_look);
  ImGui::EndGroup();

  ImGui::SameLine(0, 24);
  ImGui::BeginGroup();
  if (!on_clothes) {
    swatchRow("Hair colour", LookPart::Hair, s.player_look, s.player_name);
    swatchRow("Skin", LookPart::Skin, s.player_look, s.player_name);
    swatchRow("Eyes", LookPart::Eyes, s.player_look, s.player_name);
  } else {
    swatchRow("Shirt", LookPart::Shirt, s.player_look, s.player_name);
    ImGui::BeginDisabled(s.player_look.top == static_cast<uint8_t>(TopStyle::Dress));
    swatchRow("Trousers and skirt", LookPart::Bottom, s.player_look, s.player_name);
    ImGui::EndDisabled();
    swatchRow("Shoes", LookPart::Shoes, s.player_look, s.player_name);
  }
  ImGui::EndGroup();
  ImGui::EndGroup();

  ImGui::Spacing();
  bool done = menuButton("Done", 38.0f, true);
  endMenuPanel();
  if (done) back();
}

bool SettingsPage::draw(Settings &s, bool difficulty_locked) {
  if (on_character) {
    drawCharacter(s);
    return false;
  }
  if (on_credits) {
    drawCredits();
    return false;
  }
  // Tighter rows in a short window, so the whole page fits at 800x600.
  const bool compact = ImGui::GetIO().DisplaySize.y < 700.0f;
  if (compact) {
    const ImGuiStyle &style = ImGui::GetStyle();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(style.FramePadding.x, 3.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(style.ItemSpacing.x, 5.0f));
  }
  beginMenuPanel("##settings", 500, 0.55f);
  ImGui::TextUnformatted("Settings");
  ImGui::Separator();
  ImGui::PushItemWidth(-170);

  // Game
  static const char *kDifficulties[] = {"Peaceful", "Easy", "Normal", "Hard"};
  int difficulty = static_cast<int>(s.difficulty);
  ImGui::BeginDisabled(difficulty_locked);
  if (ImGui::Combo("Difficulty", &difficulty, kDifficulties, 4))
    s.difficulty = static_cast<Difficulty>(difficulty);
  ImGui::EndDisabled();
  if (difficulty_locked) ImGui::TextDisabled("The host chooses the difficulty.");

  // View
  int chunks = std::clamp(s.render_distance / kChunkWidth, kMinChunks, kMaxChunks);
  if (ImGui::SliderInt("Render distance", &chunks, kMinChunks, kMaxChunks, "%d chunks"))
    s.render_distance = chunks * kChunkWidth;
  ImGui::PushTextWrapPos(0.0f);
  ImGui::TextDisabled("Render distance applies the next time a world loads.");
  ImGui::PopTextWrapPos();
  ImGui::SliderFloat("Field of view", &s.fov, 50.0f, 110.0f, "%.0f deg");
  ImGui::SliderFloat("Mouse sensitivity", &s.mouse_sensitivity, 0.01f, 0.30f, "%.3f");

  // Audio
  ImGui::SliderFloat("Music volume", &s.music_volume, 0.0f, 1.0f, "%.2f");
  ImGui::SliderFloat("Effects volume", &s.sfx_volume, 0.0f, 1.0f, "%.2f");

  // Display
  ImGui::Checkbox("Fullscreen", &s.fullscreen);
  ImGui::SameLine(0, 40);
  ImGui::Checkbox("VSync", &s.vsync);
  ImGui::Checkbox("Clouds", &s.clouds_enabled);
  ImGui::SameLine(0, 40 + ImGui::CalcTextSize("Fullscreen").x - ImGui::CalcTextSize("Clouds").x);
  ImGui::Checkbox("Shadows", &s.shadows_enabled);
  ImGui::Checkbox("Minimap", &s.show_minimap);
  ImGui::Checkbox("Held item", &s.show_held_item);
  ImGui::SameLine(0, 40);
  ImGui::Checkbox("View bobbing", &s.view_bobbing);
  ImGui::PopItemWidth();

  ImGui::Spacing();
  const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
  if (blockButton("Character", ImVec2(half, 0))) on_character = true;
  ImGui::SameLine();
  if (blockButton("Credits", ImVec2(half, 0))) on_credits = true;
  ImGui::Separator();
  // Also resets what only the F12 panel shows (time speed, fog, cloud and
  // shadow details), so a stray change there is easy to undo.
  if (!confirm_reset) {
    if (blockButton("Reset to defaults", ImVec2(-1, 0))) confirm_reset = true;
  } else {
    ImGui::TextColored(ImVec4(1.f, 0.6f, 0.3f, 1.f),
                       "Reset every setting? Your name, character and worlds are kept.");
    if (blockButton("Yes, reset")) {
      Difficulty kept = s.difficulty;
      s = defaultsKeepingIdentity(s);
      if (difficulty_locked) s.difficulty = kept; // the host's, not ours
      confirm_reset = false;
    }
    ImGui::SameLine();
    if (blockButton("Cancel")) confirm_reset = false;
  }
  bool done = menuButton("Done", 38.0f, true);
  if (ImGui::IsWindowAppearing()) ImGui::SetItemDefaultFocus();
  endMenuPanel();
  if (compact) ImGui::PopStyleVar(2);
  if (done) close();
  return done;
}

void SettingsPage::close() {
  confirm_reset = false;
  on_character = false;
  on_credits = false;
  saveServerProperties();
}
