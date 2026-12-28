#include "ui/hud_layout.hpp"
#include <algorithm>
#include <cmath>

namespace {

constexpr int kCols = kHotbarSlots;                  // 10 wide everywhere
constexpr int kStorageRows = kStorageSlots / kCols;  // 3

} // namespace

HudLayout::HudLayout(float display_w, float display_h)
    : w(display_w), h(display_h),
      slot(std::clamp(display_h * kSlotFraction, kMinSlot, kMaxSlot)),
      gap_(std::round(slot * 0.08f)) {}

float HudLayout::rowWidth() const { return kCols * slot + (kCols - 1) * gap_; }

// ─── In-game hotbar ────────────────────────────────────────────────────

Rect HudLayout::hotbarSlot(int i) const {
  float x0 = std::round((w - rowWidth()) * 0.5f);
  float y = h - slot - std::round(slot * 0.3f);
  return {x0 + i * (slot + gap_), y, slot, slot};
}

Rect HudLayout::barStrip() const {
  Rect xp = xpBar();
  return {xp.x, xp.y - gap_ - barHeight(), xp.w, barHeight()};
}

// In the space between HP and SP; taller than them, standing on their line.
Rect HudLayout::armorBadge() const {
  Rect strip = barStrip();
  // Whole screen pixels per pixel of the art, so it stays crisp.
  float c = std::max(2.0f, std::round(slot * 0.05f));
  float bw = kShieldCols * c, bh = kShieldRows * c;
  return {std::round(strip.center().x - bw * 0.5f), strip.bottom() - bh, bw, bh};
}

Rect HudLayout::xpBar() const {
  Rect first = hotbarSlot(0);
  return {first.x, first.y - 2 * gap_ - barHeight(), rowWidth(), barHeight()};
}

Rect HudLayout::coinArea() const {
  Rect last = hotbarSlot(kHotbarSlots - 1);
  return {last.right() + 2 * gap_, last.y, slot * 2, slot};
}

// One height for every labelled bar.
float HudLayout::barHeight() const { return std::round(slot * 0.35f); }

// Two bars share the hotbar's width, with a clear space between them.
float HudLayout::barWidth() const { return std::floor(rowWidth() * 0.46f); }

Rect HudLayout::healthBar() const {
  Rect strip = barStrip();
  return {strip.x, strip.y, barWidth(), strip.h};
}

Rect HudLayout::staminaBar() const {
  Rect strip = barStrip();
  return {strip.right() - barWidth(), strip.y, barWidth(), strip.h};
}

Rect HudLayout::breathStrip() const {
  Rect strip = barStrip();
  return {strip.x, strip.y - gap_ - strip.h, strip.w, strip.h};
}

Rect HudLayout::chatArea() const {
  float margin = gap_ * 3;
  float beside = std::round((w - rowWidth()) * 0.5f) - 2 * margin;
  float width = std::min(beside, slot * 9);
  float bottom = hotbarSlot(0).bottom();
  float height = std::round(slot * 5);
  return {margin, bottom - height, width, height};
}

Rect HudLayout::chatPanel() const {
  Rect area = chatArea();
  float top = std::round(h * 0.3f);
  return {area.x, top, area.w, area.bottom() - top};
}

Rect HudLayout::minimapArea() const {
  float margin = gap_ * 3;
  float size = std::clamp(std::round(h * 0.22f), 120.0f, 260.0f);
  return {margin, margin, size, size};
}

Rect HudLayout::nameArea() const {
  Rect strip = breathStrip();
  float name_h = std::round(slot * 0.4f);
  return {strip.x, strip.y - gap_ - name_h, strip.w, name_h};
}

Rect HudLayout::effectArea() const {
  Rect strip = breathStrip();
  float line = std::round(slot * 0.3f);
  return {strip.x, strip.y - gap_ - line, strip.w, line};
}

Rect HudLayout::enchantedNameArea() const {
  Rect effect = effectArea();
  float name_h = nameArea().h;
  return {effect.x, effect.y - gap_ - name_h, effect.w, name_h};
}

Rect HudLayout::noticeArea() const {
  Rect name = enchantedNameArea();
  return {name.x, name.y - gap_ - name.h, name.w, name.h};
}

Rect HudLayout::bitePromptArea() const {
  Rect notice = noticeArea();
  return {notice.x, notice.y - gap_ - notice.h, notice.w, notice.h};
}

// ─── Inventory screen ──────────────────────────────────────────────────

namespace {
// Extra space between the storage rows and the hotbar row on the screen.
float separator(float slot) { return std::round(slot * 0.5f); }
float padding(float slot) { return std::round(slot * 0.4f); }
} // namespace

Rect HudLayout::screenPanel() const {
  float pad = padding(slot);
  float grid_h = (kStorageRows + 1) * slot + (kStorageRows - 1) * gap_ + separator(slot);
  float pw = rowWidth() + 2 * pad;
  float ph = grid_h + 2 * pad;
  return {std::round((w - pw) * 0.5f), std::round((h - ph) * 0.5f), pw, ph};
}

Rect HudLayout::screenSlot(int i) const {
  Rect panel = screenPanel();
  float pad = padding(slot);
  float left = panel.x + pad;
  float top = panel.y + pad;

  if (Inventory::armorSlot(i)) {
    Rect worn = armorPanel();
    return {worn.x + pad + (i - kArmorSlot0) * (slot + gap_), worn.y + pad, slot, slot};
  }

  if (i < kHotbarSlots) {
    float y = top + kStorageRows * slot + (kStorageRows - 1) * gap_ + separator(slot);
    return {left + i * (slot + gap_), y, slot, slot};
  }
  int s = i - kHotbarSlots;
  int row = s / kCols, col = s % kCols;
  return {left + col * (slot + gap_), top + row * (slot + gap_), slot, slot};
}

Rect HudLayout::armorPanel() const {
  Rect inv = screenPanel();
  float pad = padding(slot);
  float pw = kArmorPieces * slot + (kArmorPieces - 1) * gap_ + 2 * pad;
  float ph = slot + 2 * pad;
  return {std::round(inv.center().x - pw * 0.5f), inv.y - gap_ * 2 - ph, pw, ph};
}

std::optional<int> HudLayout::hitTestScreen(float px, float py) const {
  for (int i = kArmorSlot0; i < kArmorSlot0 + kArmorPieces; ++i)
    if (screenSlot(i).contains(px, py)) return i;
  for (int i = 0; i < kInventorySlots; ++i)
    if (screenSlot(i).contains(px, py)) return i;
  return std::nullopt;
}

// ─── Creative palette ──────────────────────────────────────────────────

namespace {
float trackWidth(float slot) { return std::max(8.0f, std::round(slot * 0.2f)); }
} // namespace

int HudLayout::paletteCols() const {
  const float pad = padding(slot);
  // A pad each side of the panel and each side inside it, and the scroll bar.
  const float room = w - screenPanel().right() - 4 * pad - gap_ - trackWidth(slot);
  return std::clamp(static_cast<int>((room + gap_) / (slot + gap_)), 1, kPaletteCols);
}

Rect HudLayout::palettePanel() const {
  const float pad = padding(slot);
  const Rect left = craftingPanel();
  const int cols = paletteCols();
  const float pw = cols * slot + (cols - 1) * gap_ + gap_ + trackWidth(slot) + 2 * pad;
  return {screenPanel().right() + pad, left.y, pw, left.h};
}

Rect HudLayout::paletteSearch() const {
  const Rect panel = palettePanel();
  const float pad = padding(slot);
  return {panel.x + pad, panel.y + pad, panel.w - 2 * pad, std::round(slot * 0.6f)};
}

int HudLayout::paletteVisibleRows() const {
  const float room = palettePanel().bottom() - padding(slot) - (paletteSearch().bottom() + 2 * gap_);
  return std::max(1, static_cast<int>((room + gap_) / (slot + gap_)));
}

int HudLayout::paletteMaxScroll(int count) const {
  const int cols = paletteCols();
  return std::max(0, (count + cols - 1) / cols - paletteVisibleRows());
}

Rect HudLayout::paletteSlot(int cell) const {
  const Rect search = paletteSearch();
  const int row = cell / paletteCols(), col = cell % paletteCols();
  return {search.x + col * (slot + gap_), search.bottom() + 2 * gap_ + row * (slot + gap_), slot, slot};
}

std::optional<int> HudLayout::hitTestPalette(float px, float py, int first, int count) const {
  const int skipped = first * paletteCols(), cells = paletteCols() * paletteVisibleRows();
  for (int i = 0; i < cells && skipped + i < count; ++i)
    if (paletteSlot(i).contains(px, py)) return skipped + i;
  return std::nullopt;
}

Rect HudLayout::paletteTrack() const {
  const Rect search = paletteSearch(), top = paletteSlot(0);
  const float tw = trackWidth(slot);
  const int rows = paletteVisibleRows();
  return {search.right() - tw, top.y, tw, rows * slot + (rows - 1) * gap_};
}

Rect HudLayout::paletteThumb(int first, int count) const {
  const Rect track = paletteTrack();
  const int most = paletteMaxScroll(count);
  if (most == 0) return track;
  const float rows = static_cast<float>(paletteVisibleRows());
  const float th = std::max(track.w * 2, std::round(track.h * rows / (rows + most)));
  return {track.x, track.y + (track.h - th) * std::clamp(first, 0, most) / most, track.w, th};
}

int HudLayout::paletteScrollAt(float py, int count) const {
  const Rect track = paletteTrack();
  const int most = paletteMaxScroll(count);
  const float travel = track.h - paletteThumb(0, count).h;
  if (most == 0 || travel <= 0.0f) return 0;
  const float at = (py - track.y - paletteThumb(0, count).h * 0.5f) / travel;
  return static_cast<int>(std::round(std::clamp(at, 0.0f, 1.0f) * most));
}

// ─── Crafting ──────────────────────────────────────────────────────────

Rect HudLayout::craftingPanel() const {
  Rect inv = screenPanel();
  float pad = padding(slot);
  // As wide as 6.5 slots, or whatever fits between the left edge and the
  // inventory; as tall as the screen allows, centred like the palette.
  float pw = std::min(std::round(slot * 6.5f), inv.x - 2 * pad);
  float ph = std::round(h * 0.8f);
  return {std::max(pad, inv.x - pad - pw), std::round((h - ph) * 0.5f), std::max(0.0f, pw), ph};
}

Rect HudLayout::craftingTitle() const {
  Rect panel = craftingPanel();
  float pad = padding(slot);
  return {panel.x + pad, panel.y + pad, panel.w - 2 * pad, std::round(slot * 0.45f)};
}

float HudLayout::craftingRowHeight() const { return std::round(slot * 1.05f); }

int HudLayout::craftingVisibleRows() const {
  Rect panel = craftingPanel();
  Rect title = craftingTitle();
  float pad = padding(slot);
  float room = panel.bottom() - pad - (title.bottom() + gap_);
  return std::max(0, static_cast<int>((room + gap_) / (craftingRowHeight() + gap_)));
}

Rect HudLayout::craftingRow(int i) const {
  Rect title = craftingTitle();
  float rh = craftingRowHeight();
  return {title.x, title.bottom() + gap_ + i * (rh + gap_), title.w, rh};
}

std::optional<int> HudLayout::hitTestCrafting(float px, float py) const {
  for (int i = 0; i < craftingVisibleRows(); ++i)
    if (craftingRow(i).contains(px, py)) return i;
  return std::nullopt;
}

// ─── Furnace ───────────────────────────────────────────────────────────

Rect HudLayout::furnacePanel() const {
  Rect left = craftingPanel();
  Rect inv = screenPanel();
  float pad = padding(slot);
  float ph = std::round(slot * 3.0f + 3 * gap_ + 2 * pad + slot * 0.45f);
  return {left.x, std::round(inv.center().y - ph * 0.5f), left.w, ph};
}

Rect HudLayout::furnaceTitle() const {
  Rect panel = furnacePanel();
  float pad = padding(slot);
  return {panel.x + pad, panel.y + pad, panel.w - 2 * pad, std::round(slot * 0.45f)};
}

Rect HudLayout::furnaceSlot(int i) const {
  Rect panel = furnacePanel();
  Rect title = furnaceTitle();
  // Input and output on one row with the arrow between; fuel under the input.
  float row1 = title.bottom() + gap_ * 2;
  float row2 = row1 + slot + std::round(slot * 0.6f);
  float span = std::min(panel.w - 2 * padding(slot), slot * 4.0f);
  float x0 = std::round(panel.center().x - span * 0.5f);
  if (i == 0) return {x0, row1, slot, slot};
  if (i == 1) return {x0, row2, slot, slot};
  return {x0 + span - slot, row1, slot, slot};
}

Rect HudLayout::furnaceArrow() const {
  Rect in = furnaceSlot(0), out = furnaceSlot(2);
  float h_ = std::round(slot * 0.3f);
  float x = in.right() + gap_ * 2;
  float point = h_ * 0.8f; // the arrowhead drawn past the track's end
  return {x, std::round(in.center().y - h_ * 0.5f), std::max(0.0f, out.x - gap_ * 2 - point - x), h_};
}

Rect HudLayout::furnaceFlame() const {
  Rect fuel = furnaceSlot(1);
  float s = std::round(slot * 0.6f);
  return {fuel.right() + gap_ * 2, std::round(fuel.center().y - s * 0.5f), s, s};
}

std::optional<int> HudLayout::hitTestFurnace(float px, float py) const {
  for (int i = 0; i < 3; ++i)
    if (furnaceSlot(i).contains(px, py)) return i;
  return std::nullopt;
}

// ─── Chest ─────────────────────────────────────────────────────────────

float HudLayout::chestCell() const {
  float pad = padding(slot);
  float room = craftingPanel().w - 2 * pad - (kChestCols - 1) * gap_;
  return std::max(0.0f, std::min(slot, std::floor(room / kChestCols)));
}

Rect HudLayout::chestPanel() const {
  Rect left = craftingPanel();
  Rect inv = screenPanel();
  float pad = padding(slot);
  int rows = (kChestSlots + kChestCols - 1) / kChestCols;
  float ph = std::round(slot * 0.45f + gap_ * 2 + rows * chestCell() + (rows - 1) * gap_ + 2 * pad);
  return {left.x, std::round(inv.center().y - ph * 0.5f), left.w, ph};
}

Rect HudLayout::chestTitle() const {
  Rect panel = chestPanel();
  float pad = padding(slot);
  return {panel.x + pad, panel.y + pad, panel.w - 2 * pad, std::round(slot * 0.45f)};
}

Rect HudLayout::chestSlot(int i) const {
  Rect panel = chestPanel();
  Rect title = chestTitle();
  float cell = chestCell();
  float grid_w = kChestCols * cell + (kChestCols - 1) * gap_;
  float x0 = std::round(panel.center().x - grid_w * 0.5f);
  float y0 = title.bottom() + gap_ * 2;
  int col = i % kChestCols, row = i / kChestCols;
  return {x0 + col * (cell + gap_), y0 + row * (cell + gap_), cell, cell};
}

std::optional<int> HudLayout::hitTestChest(float px, float py) const {
  for (int i = 0; i < kChestSlots; ++i)
    if (chestSlot(i).contains(px, py)) return i;
  return std::nullopt;
}

// ─── Enchanting ────────────────────────────────────────────────────────

namespace {
constexpr float kEnchantWide = 8.0f;    // slots across, where there's room
constexpr float kEnchantOneLine = 6.0f; // and what an effect on one line needs
} // namespace

// Close to the edges on a small screen, where every pixel is wanted for text.
float HudLayout::enchantMargin() const {
  const float pad = padding(slot);
  const float room = screenPanel().x - 2 * pad;
  return room >= slot * kEnchantOneLine + 2 * pad ? pad : gap_ * 2;
}

float HudLayout::enchantPad() const {
  const float pad = padding(slot);
  return enchantPanel().w >= slot * kEnchantOneLine + 2 * pad ? pad : gap_ * 3;
}

bool HudLayout::enchantNarrow() const { return enchantTitle().w < slot * kEnchantOneLine; }

Rect HudLayout::enchantPanel() const {
  const Rect inv = screenPanel(), left = craftingPanel();
  const float margin = enchantMargin();
  const float pw = std::max(0.0f, std::min(std::round(slot * kEnchantWide), inv.x - 2 * margin));
  return {std::max(margin, inv.x - margin - pw), left.y, pw, left.h};
}

Rect HudLayout::enchantTitle() const {
  const Rect panel = enchantPanel();
  const float pad = enchantPad();
  return {panel.x + pad, panel.y + pad, std::max(0.0f, panel.w - 2 * pad), std::round(slot * 0.45f)};
}

Rect HudLayout::enchantSlot() const {
  const Rect title = enchantTitle();
  const float cell = std::min(std::round(slot * 1.3f), title.w);
  return {title.x, title.bottom() + gap_ * 2, cell, cell};
}

Rect HudLayout::enchantInfo() const {
  const Rect title = enchantTitle();
  const Rect cell = enchantSlot();
  const float x = cell.right() + gap_ * 3;
  // Names and stats wrap on a narrow panel, so there's room below the slot's line.
  const float tall = std::round(slot * (enchantNarrow() ? 2.2f : 1.35f));
  return {x, cell.y, std::max(0.0f, title.right() - x), std::max(cell.h, tall)};
}

float HudLayout::enchantRowHeight() const {
  return std::round(slot * (enchantNarrow() ? 1.75f : 1.4f));
}

int HudLayout::enchantVisibleRows() const {
  // The crafting panel's padding at the bottom, whatever the sides have: the
  // "more" hint goes there.
  const float room = enchantPanel().bottom() - padding(slot) - enchantRow(0).y;
  return std::max(0, static_cast<int>((room + gap_) / (enchantRowHeight() + gap_)));
}

Rect HudLayout::enchantRow(int i) const {
  const Rect title = enchantTitle();
  const float rh = enchantRowHeight();
  return {title.x, enchantInfo().bottom() + gap_ * 3 + i * (rh + gap_), title.w, rh};
}

std::optional<int> HudLayout::hitTestEnchant(float px, float py) const {
  for (int i = 0; i < enchantVisibleRows(); ++i)
    if (enchantRow(i).contains(px, py)) return i;
  return std::nullopt;
}
