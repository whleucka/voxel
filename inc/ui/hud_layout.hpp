#pragma once

#include "inventory/inventory.hpp"
#include "item/chest.hpp"
#include <glm/glm.hpp>
#include <optional>

// Axis-aligned screen rectangle in display coordinates (origin top-left).
struct Rect {
  float x = 0, y = 0, w = 0, h = 0;

  float right() const { return x + w; }
  float bottom() const { return y + h; }
  glm::vec2 center() const { return {x + w * 0.5f, y + h * 0.5f}; }
  // Half-open, so neighbouring rects never both claim a point.
  bool contains(float px, float py) const {
    return px >= x && px < right() && py >= y && py < bottom();
  }
};

// Where every HUD element goes for a given display size. Pure geometry: the
// Hud draws with it and the inventory screen hit-tests with it, so drawing and
// clicking always agree.
class HudLayout {
public:
  static constexpr float kSlotFraction = 0.06f; // of display height
  static constexpr float kMinSlot = 32.0f;
  static constexpr float kMaxSlot = 80.0f;

  HudLayout(float display_w, float display_h);

  float slotSize() const { return slot; }
  float gap() const { return gap_; }

  // ─── In-game hotbar ─────────────────────────────────────────────────
  Rect hotbarSlot(int i) const;  // 0..kHotbarSlots-1, bottom centre
  Rect barStrip() const;         // the row of the HP and SP bars
  Rect healthBar() const;        // its left half
  Rect staminaBar() const;       // and its right
  static constexpr int kShieldCols = 13, kShieldRows = 14; // its pixel art
  Rect armorBadge() const;       // the armor shield, between HP and SP
  Rect xpBar() const;            // full width, between those and the hotbar
  Rect coinArea() const;         // the wallet, just right of the hotbar
  Rect breathStrip() const;      // breath bubbles, above the bar strip
  Rect nameArea() const;         // held-item name popup, above the breath strip
  // An enchanted item's popup: what the enchantment does, with the name above it.
  Rect effectArea() const;
  Rect enchantedNameArea() const;
  Rect noticeArea() const;       // "New recipe!" popup, above either name popup
  Rect bitePromptArea() const;   // "Bite! Right-click!", above the notice
  // Chat, bottom-left beside the hotbar: recent lines while closed, and
  // the taller panel with the text box while open.
  Rect chatArea() const;
  Rect chatPanel() const;
  // The minimap, a square in the top-left corner, above the chat.
  Rect minimapArea() const;

  // ─── Inventory screen ───────────────────────────────────────────────
  Rect screenPanel() const;
  // Any inventory slot: storage rows on top, the hotbar row at the bottom.
  Rect screenSlot(int i) const;
  // The panel above it with the armor slots (screenSlot takes their ids).
  Rect armorPanel() const;
  std::optional<int> hitTestScreen(float px, float py) const;

  // ─── Creative palette (right of the inventory screen) ───────────────
  // As tall as the crafting panel: a search box, then a grid of full-size
  // slots, up to kPaletteCols across, with a scroll bar beside it. It
  // scrolls by whole rows; `first` is the row at the top.
  static constexpr int kPaletteCols = 7;
  Rect palettePanel() const;
  Rect paletteSearch() const;
  int paletteCols() const;
  int paletteVisibleRows() const;
  // The furthest `first` can go with `count` items.
  int paletteMaxScroll(int count) const;
  Rect paletteSlot(int cell) const; // cells on screen, row by row
  // The item (0..count-1) under the point.
  std::optional<int> hitTestPalette(float px, float py, int first, int count) const;
  Rect paletteTrack() const;
  Rect paletteThumb(int first, int count) const;
  // The row to scroll to with the thumb's middle dragged to `py`.
  int paletteScrollAt(float py, int count) const;

  // ─── Crafting (left of the inventory screen) ────────────────────────
  // The panel holds a title line ("Crafting", how many are still hidden)
  // and as many recipe rows as fit; the rest scroll.
  Rect craftingPanel() const;
  Rect craftingTitle() const;
  float craftingRowHeight() const;
  int craftingVisibleRows() const;
  // The visible row `i` (0 = the top one on screen).
  Rect craftingRow(int i) const;
  // Which visible row is under the point.
  std::optional<int> hitTestCrafting(float px, float py) const;

  // ─── Furnace (in the crafting panel's place while one is open) ──────
  Rect furnacePanel() const;
  Rect furnaceTitle() const;
  // 0 = input, 1 = fuel, 2 = output.
  Rect furnaceSlot(int i) const;
  Rect furnaceArrow() const; // cooking progress, input -> output
  Rect furnaceFlame() const; // fuel left, beside the fuel slot
  std::optional<int> hitTestFurnace(float px, float py) const;

  // ─── Chest (in the crafting panel's place while one is open) ────────
  static constexpr int kChestCols = 5; // kChestSlots in rows of this many
  Rect chestPanel() const;
  Rect chestTitle() const;
  float chestCell() const; // a slot, shrunk if the panel is narrow
  Rect chestSlot(int i) const;
  std::optional<int> hitTestChest(float px, float py) const;

  // ─── Enchanting (in the crafting panel's place at its table) ────────
  // A wider panel than crafting's where there's room: a title, the slot for
  // the item with its name and stats beside it, then rows with an
  // enchantment's name, what it does and what it costs.
  Rect enchantPanel() const;
  Rect enchantTitle() const;
  Rect enchantSlot() const;
  Rect enchantInfo() const; // beside the slot
  // Too narrow for a row's effect on one line: rows are taller, for two.
  bool enchantNarrow() const;
  float enchantRowHeight() const;
  int enchantVisibleRows() const;
  Rect enchantRow(int i) const;
  std::optional<int> hitTestEnchant(float px, float py) const;

private:
  float w, h;
  float slot, gap_;
  float rowWidth() const;
  float barWidth() const;
  float enchantMargin() const; // each side of its panel
  float enchantPad() const;    // and inside it
  float barHeight() const;
};
