#pragma once

#include "block/block_type.hpp"
#include "ui/hud_layout.hpp"
#include <string_view>
#include <vector>

// The title drawn as a wall of blocks: a 5x7 block font where every lit cell
// is one block tile. Pure layout; the Hud draws it with the block atlas.

constexpr int kLogoGlyphW = 5;
constexpr int kLogoGlyphH = 7;
constexpr int kLogoSpaceW = 3; // a space, in cells
constexpr int kLogoGap = 1;    // cells between letters

struct LogoCell {
  int col = 0, row = 0; // row 0 at the top
  BlockType block = BlockType::STONE;
};

// The cells spelling `text` (A-Z and spaces; other characters are spaces).
// Cells with open air above are grass, the rest stone with gem ores sprinkled
// in a fixed pattern, so the logo looks the same every time.
std::vector<LogoCell> logoCells(std::string_view text);
// Width in cells.
int logoColumns(std::string_view text);

// GRUMBLE is mossy stone, GROVE oak planks with leaves on top.
inline constexpr std::string_view kTitleTop = "GRUMBLE";
inline constexpr std::string_view kTitleBottom = "GROVE";
inline constexpr std::string_view kGameTitle = "GRUMBLEGROVE";
std::vector<LogoCell> woodenCells(std::string_view text);

// One word of the logo on screen: cells of `cell` pixels from (x, y).
struct LogoLayout {
  float cell = 0;
  float x = 0, y = 0; // top-left of cell (0, 0)
  int columns = 0;
  Rect bounds() const { return {x, y, cell * columns, cell * kLogoGlyphH}; }
};

// The main page of the title screen: the two words stacked at the left, the
// tagline under them, the menu under that, and the player's figure standing
// to the right of it all.
struct TitleLayout {
  LogoLayout top, bottom;
  Rect tagline;
  Rect menu;          // its width, and the room it has downwards
  float scale = 1.0f; // for the menu's text and buttons
  Rect hero;          // the figure's picture; empty when there's no room
  float ground = 0;   // where its feet are
};
TitleLayout titleLayout(float display_w, float display_h);

// The title on one line, centred in the `room` pixels above a sub page's
// panel. A cell of 0 when that's too little to read.
LogoLayout headerLogoLayout(float display_w, float room);
