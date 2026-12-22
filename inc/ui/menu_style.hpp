#pragma once

#include "imgui/imgui.h"
#include "ui/hud_layout.hpp"

// The shared look of the title screen, pause menu and settings page: mossy
// slate panels in a timber frame, and buttons that are chunky bevelled blocks.

// The framebuffer encodes sRGB itself, so colours handed to ImGui have to be
// linear. These take the colour as it should appear on screen (0..255).
ImVec4 menuColorVec(int r, int g, int b, float a = 1.0f);
ImU32 menuColor(int r, int g, int b, float a = 1.0f);

// Blocky, roomy widgets with warm hover colours. Call once after creating the
// ImGui context; it also tidies the debug panel.
void applyMenuStyle();

// A panel centred horizontally, its centre at y_frac of the display height
// (moved as needed to stay on screen, scrolling if it still doesn't fit),
// drawn in the menu font size. Always pair with endMenuPanel().
void beginMenuPanel(const char *id, float width, float y_frac = 0.58f);
void endMenuPanel();
// Where the last panel was drawn.
Rect lastMenuPanel();

// ImGui::Button drawn as a block: lit from above, amber with a tuft of grass
// when hovered or picked with the keyboard. `primary` is the moss green of the
// obvious next step.
bool blockButton(const char *label, ImVec2 size = ImVec2(0, 0), bool primary = false);
// A full-width menu button; true when pressed.
bool menuButton(const char *label, float height = 38.0f, bool primary = false);

// The menu font size (the debug panel keeps the default).
constexpr float kMenuFontSize = 18.0f;
