#include "doctest/doctest.h"
#include "ui/logo.hpp"
#include <set>

TEST_CASE("logo letters are 5 cells wide with a 1-cell gap") {
  CHECK(logoColumns("A") == 5);
  CHECK(logoColumns("AB") == 11);
  CHECK(logoColumns("A B") == 5 + 1 + 3 + 1 + 5);
  CHECK(logoColumns(kGameTitle) == 12 * 5 + 11);
  CHECK(logoColumns("ab") == logoColumns("AB"));
}

TEST_CASE("logo cells spell the letters") {
  // L: a full left column and a full bottom row.
  auto l = logoCells("L");
  CHECK(l.size() == 7 + 4);
  std::set<std::pair<int, int>> at;
  for (const LogoCell &c : l) at.insert({c.col, c.row});
  for (int r = 0; r < 7; ++r) CHECK(at.count({0, r}));
  for (int c = 0; c < 5; ++c) CHECK(at.count({c, 6}));

  // The second letter starts after the first and the gap.
  for (const LogoCell &c : logoCells("IL"))
    if (c.row == 1 && c.col >= 6) CHECK(c.col == 6);
}

TEST_CASE("grass tops the letters; stone and gems fill them, the same every time") {
  auto cells = logoCells(kGameTitle);
  std::set<std::pair<int, int>> at;
  for (const LogoCell &c : cells) at.insert({c.col, c.row});
  int gems = 0;
  for (const LogoCell &c : cells) {
    bool open_above = !at.count({c.col, c.row - 1});
    if (open_above) CHECK(c.block == BlockType::GRASS);
    else CHECK(c.block != BlockType::GRASS);
    gems += c.block != BlockType::GRASS && c.block != BlockType::STONE;
  }
  CHECK(gems > 0);
  CHECK(gems < static_cast<int>(cells.size()) / 3);

  auto again = logoCells(kGameTitle);
  REQUIRE(again.size() == cells.size());
  for (size_t i = 0; i < cells.size(); ++i) CHECK(again[i].block == cells[i].block);
}

TEST_CASE("GROVE is built of wood: planks under leaves, the same shape") {
  auto plain = logoCells(kTitleBottom), wood = woodenCells(kTitleBottom);
  REQUIRE(plain.size() == wood.size());
  for (size_t i = 0; i < plain.size(); ++i) {
    CHECK(wood[i].col == plain[i].col);
    CHECK(wood[i].row == plain[i].row);
    CHECK(wood[i].block != BlockType::GRASS);
    CHECK(wood[i].block != BlockType::STONE);
  }
}

TEST_CASE("the title page fits the screen, logo, menu and figure apart") {
  for (auto [w, h] : {std::pair{1920.f, 1080.f}, {1280.f, 720.f}, {1024.f, 600.f},
                      {800.f, 600.f}, {3840.f, 2160.f}, {800.f, 1000.f}, {640.f, 480.f}}) {
    CAPTURE(w);
    CAPTURE(h);
    TitleLayout t = titleLayout(w, h);
    for (Rect b : {t.top.bounds(), t.bottom.bounds(), t.tagline, t.menu}) {
      CHECK(b.x >= 0);
      CHECK(b.right() <= w);
      CHECK(b.bottom() <= h);
    }
    CHECK(t.bottom.y > t.top.bounds().bottom());
    CHECK(t.tagline.y > t.bottom.bounds().bottom());
    CHECK(t.menu.y >= t.tagline.bottom());
    if (h >= 600) CHECK(t.menu.h >= 260 * t.scale); // room for every button
    if (t.hero.w > 0) {
      CHECK(t.hero.x >= t.menu.right());
      CHECK(t.hero.x >= t.top.bounds().right());
      CHECK(t.hero.right() <= w);
      CHECK(t.ground < h);
    }
  }
  CHECK(titleLayout(1280, 720).hero.w > 0);
  CHECK(titleLayout(800, 600).hero.w > 0);
}

TEST_CASE("a sub page's title only shows where there's room above the panel") {
  CHECK(headerLogoLayout(1280, 20).cell == 0);
  LogoLayout l = headerLogoLayout(1280, 150);
  CHECK(l.cell >= 4);
  CHECK(l.bounds().y >= 0);
  CHECK(l.bounds().bottom() <= 150);
  CHECK(l.bounds().right() <= 1280);
}
