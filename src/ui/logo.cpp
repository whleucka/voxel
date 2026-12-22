#include "ui/logo.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace {

using Glyph = std::array<const char *, kLogoGlyphH>;

// Classic 5x7 capitals.
constexpr std::array<Glyph, 26> kGlyphs = {{
    {".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}, // A
    {"####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."}, // B
    {".####", "#....", "#....", "#....", "#....", "#....", ".####"}, // C
    {"####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."}, // D
    {"#####", "#....", "#....", "####.", "#....", "#....", "#####"}, // E
    {"#####", "#....", "#....", "####.", "#....", "#....", "#...."}, // F
    {".####", "#....", "#....", "#.###", "#...#", "#...#", ".###."}, // G
    {"#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}, // H
    {"#####", "..#..", "..#..", "..#..", "..#..", "..#..", "#####"}, // I
    {"..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.."}, // J
    {"#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"}, // K
    {"#....", "#....", "#....", "#....", "#....", "#....", "#####"}, // L
    {"#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"}, // M
    {"#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#"}, // N
    {".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}, // O
    {"####.", "#...#", "#...#", "####.", "#....", "#....", "#...."}, // P
    {".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"}, // Q
    {"####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"}, // R
    {".####", "#....", "#....", ".###.", "....#", "....#", "####."}, // S
    {"#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."}, // T
    {"#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}, // U
    {"#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."}, // V
    {"#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#"}, // W
    {"#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"}, // X
    {"#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."}, // Y
    {"#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"}, // Z
}};

const Glyph *glyphFor(char c) {
  if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  return c >= 'A' && c <= 'Z' ? &kGlyphs[c - 'A'] : nullptr;
}

// Gems sprinkled through the stone: about one cell in eight, by position.
BlockType stoneOrGem(int col, int row) {
  constexpr BlockType kGems[] = {BlockType::DIAMOND_ORE, BlockType::RUBY_ORE,
                                 BlockType::EMERALD_ORE, BlockType::GOLD_ORE};
  unsigned h = static_cast<unsigned>(col) * 73856093u ^ static_cast<unsigned>(row) * 19349663u;
  h ^= h >> 13;
  h *= 0x5bd1e995u;
  h ^= h >> 15;
  return h % 8 == 0 ? kGems[(h / 8) % 4] : BlockType::STONE;
}

} // namespace

int logoColumns(std::string_view text) {
  int cols = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    if (i > 0) cols += kLogoGap;
    cols += glyphFor(text[i]) ? kLogoGlyphW : kLogoSpaceW;
  }
  return cols;
}

std::vector<LogoCell> logoCells(std::string_view text) {
  std::vector<LogoCell> out;
  int x = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    if (i > 0) x += kLogoGap;
    const Glyph *g = glyphFor(text[i]);
    if (!g) {
      x += kLogoSpaceW;
      continue;
    }
    for (int row = 0; row < kLogoGlyphH; ++row)
      for (int col = 0; col < kLogoGlyphW; ++col) {
        if ((*g)[row][col] != '#') continue;
        bool open_above = row == 0 || (*g)[row - 1][col] != '#';
        out.push_back({x + col, row, open_above ? BlockType::GRASS : stoneOrGem(x + col, row)});
      }
    x += kLogoGlyphW;
  }
  return out;
}

std::vector<LogoCell> woodenCells(std::string_view text) {
  std::vector<LogoCell> out = logoCells(text);
  for (LogoCell &c : out) {
    if (c.block == BlockType::GRASS) c.block = BlockType::OAK_LEAF;
    else if (c.block == BlockType::STONE) c.block = BlockType::OAK_PLANKS;
  }
  return out;
}

TitleLayout titleLayout(float w, float h) {
  TitleLayout t;
  t.scale = std::clamp(h / 720.0f, 0.9f, 1.6f);
  const float left = std::round(std::max(24.0f, w * 0.055f));
  // As wide as the longer word allows, and no taller than about a third of
  // the screen for both.
  const float wide = std::min(std::max(w * 0.36f, 300.0f), w - 2 * left);
  t.top.columns = logoColumns(kTitleTop);
  t.bottom.columns = logoColumns(kTitleBottom);
  const float cell = std::floor(std::max(
      3.0f, std::min(wide / static_cast<float>(t.top.columns), h * 0.27f / (2 * kLogoGlyphH + 2))));
  t.top.cell = t.bottom.cell = cell;
  t.top.x = left;
  t.top.y = std::round(h * 0.065f);
  const float word = cell * static_cast<float>(t.top.columns);
  t.bottom.x = std::round(left + (word - cell * static_cast<float>(t.bottom.columns)) * 0.5f);
  t.bottom.y = t.top.y + cell * (kLogoGlyphH + 2);

  const float column = std::clamp(word, std::min(300.0f, w - 2 * left), 340.0f * t.scale);
  const float centre = left + word * 0.5f;
  const float tag_h = std::round(30.0f * t.scale);
  t.tagline = {std::round(centre - column * 0.4f), std::round(t.bottom.bounds().bottom() + cell * 1.6f),
               std::round(column * 0.8f), tag_h};
  const float menu_x = std::round(std::max(8.0f, centre - column * 0.5f));
  const float menu_y = t.tagline.bottom() + std::round(8.0f * t.scale);
  t.menu = {menu_x, menu_y, std::round(column), std::max(0.0f, h - menu_y - 8.0f)};

  // The figure, in what's left to the right of the logo and menu.
  const float from = std::max(t.top.bounds().right(), t.menu.right()) + 24.0f;
  const float room = w - from;
  const float tall = std::round(std::min(h * 0.56f, room * 1.35f));
  const float across = std::round(tall * 0.65f);
  if (tall >= 160.0f) {
    const float mid = from + room * 0.52f;
    t.ground = std::round(h * 0.77f);
    // The preview's camera puts the feet 92% of the way down its picture.
    t.hero = {std::round(mid - across * 0.5f), std::round(t.ground - tall * 0.92f), across, tall};
  }
  return t;
}

LogoLayout headerLogoLayout(float display_w, float room) {
  LogoLayout l;
  l.columns = std::max(1, logoColumns(kGameTitle));
  const float cell = std::floor(std::min((room - 20.0f) / (kLogoGlyphH + 1.0f),
                                         display_w * 0.6f / static_cast<float>(l.columns)));
  if (cell < 4.0f) return l;
  l.cell = std::min(cell, 16.0f);
  l.x = std::round((display_w - l.cell * static_cast<float>(l.columns)) * 0.5f);
  l.y = std::round((room - l.cell * kLogoGlyphH) * 0.5f);
  return l;
}
