#include "ui/menu_style.hpp"
#include "ui/hud.hpp"
#include "block/block_data.hpp"
#include "entity/player_model.hpp"
#include "item/tools.hpp"
#include "ui/logo.hpp"
#include "imgui/imgui.h"
#include "render/texture_util.hpp"
#include "ui/item_icon_geometry.hpp"
#include "ui/portrait.hpp"
#include "vitals/vitals.hpp"
#include <algorithm>
#include <cmath>
#include <string>

namespace {

ImVec2 iv(glm::vec2 v) { return {v.x, v.y}; }

ImU32 rgba(int r, int g, int b, float a) {
  return IM_COL32(r, g, b, static_cast<int>(std::clamp(a, 0.0f, 1.0f) * 255));
}

// Text with a 1px drop shadow so it reads over any icon.
void shadowText(ImDrawList *dl, float size, ImVec2 pos, ImU32 col, float alpha,
                const char *text) {
  dl->AddText(nullptr, size, ImVec2(pos.x + 1, pos.y + 1), rgba(0, 0, 0, alpha * 0.8f), text);
  dl->AddText(nullptr, size, pos, col, text);
}

} // namespace

Hud::~Hud() { shutdown(); }

void Hud::shutdown() {
  if (block_tex) glDeleteTextures(1, &block_tex);
  if (item_tex) glDeleteTextures(1, &item_tex);
  block_tex = item_tex = 0;
}

bool Hud::init(const std::string &block_atlas, const std::string &item_atlas) {
  block_tex = loadSrgbTexture(block_atlas);
  item_tex = loadSrgbTexture(item_atlas);
  return block_tex && item_tex;
}

// ─── Pieces ────────────────────────────────────────────────────────────

void Hud::drawIcon(ImDrawList *dl, const Rect &r, ItemId id, float alpha, float tint) const {
  const int white = static_cast<int>(255 * std::clamp(tint, 0.0f, 1.0f));
  const ItemDef &def = itemDef(id);
  float pad = std::round(r.w * 0.14f);

  if (def.places) {
    if (!block_tex) return;
    auto tex = block_data.find(*def.places);
    if (tex == block_data.end()) return;
    if (hasFlatIcon(*def.places)) {
      UvRect side = tileUv(tex->second.side, kBlockAtlasTiles);
      dl->AddImage(static_cast<ImTextureID>(block_tex), ImVec2(r.x + pad, r.y + pad),
                   ImVec2(r.right() - pad, r.bottom() - pad), iv(side.uv0), iv(side.uv1),
                   rgba(white, white, white, alpha));
      return;
    }
    // Darker left, lighter right, full-bright top.
    ImTextureID t = static_cast<ImTextureID>(block_tex);
    for (const IconFace &f : iconFaces(r, pad, iconModel(*def.places))) {
      const int shade = f.shade * white / 255;
      dl->AddImageQuad(t, iv(f.quad.p[0]), iv(f.quad.p[1]), iv(f.quad.p[2]), iv(f.quad.p[3]),
                       iv(f.uv[0]), iv(f.uv[1]), iv(f.uv[2]), iv(f.uv[3]),
                       rgba(shade, shade, shade, alpha));
    }
    return;
  }

  if (!item_tex) return;
  UvRect uv = iconUv(def.icon);
  dl->AddImage(static_cast<ImTextureID>(item_tex), ImVec2(r.x + pad, r.y + pad),
               ImVec2(r.right() - pad, r.bottom() - pad), iv(uv.uv0), iv(uv.uv1),
               rgba(white, white, white, alpha));
}

void Hud::drawPortrait(ImDrawList *dl, const Rect &r, EntityKind kind, float alpha,
                       float tint) const {
  const float pad = std::round(r.w * 0.1f);
  const Rect inner{r.x + pad, r.y + pad, r.w - 2 * pad, r.h - 2 * pad};
  for (const PortraitFace &f : portraitFaces(entityType(kind).model, inner)) {
    const glm::vec3 c = glm::clamp(f.color * tint, 0.0f, 1.0f) * 255.0f;
    dl->AddQuadFilled(iv(f.quad.p[0]), iv(f.quad.p[1]), iv(f.quad.p[2]), iv(f.quad.p[3]),
                      rgba(static_cast<int>(c.r), static_cast<int>(c.g), static_cast<int>(c.b),
                           alpha));
  }
}

void Hud::drawCount(ImDrawList *dl, const Rect &r, uint16_t count, float alpha) const {
  if (count <= 1) return;
  std::string text = std::to_string(count);
  float size = std::round(r.h * 0.32f);
  ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
  ImVec2 pos(r.right() - ext.x - r.w * 0.06f, r.bottom() - ext.y - r.h * 0.02f);
  shadowText(dl, size, pos, rgba(255, 255, 255, alpha), alpha, text.c_str());
}

void Hud::drawSlot(ImDrawList *dl, const Rect &r, const ItemStack &s,
                   bool highlighted, float alpha, int number_label) const {
  ImVec2 a(r.x, r.y), b(r.right(), r.bottom());
  dl->AddRectFilled(a, b, rgba(0, 0, 0, 0.45f));
  if (highlighted)
    dl->AddRect(a, b, rgba(255, 235, 140, 1.0f), 0.0f, 0, std::max(2.0f, r.w * 0.05f));
  else
    dl->AddRect(a, b, rgba(255, 255, 255, 0.25f));

  if (number_label >= 0) {
    std::string n = std::to_string(number_label);
    shadowText(dl, std::round(r.h * 0.22f), ImVec2(r.x + 3, r.y + 1),
               rgba(255, 255, 255, 0.45f), 0.6f, n.c_str());
  }
  if (!s.empty()) {
    drawIcon(dl, r, s.id, alpha);
    drawCount(dl, r, s.count, alpha);
    // A worn tool: a bar along the bottom, shrinking from green to red.
    int uses = usesOf(s.id);
    if (uses > 0 && s.wear > 0) {
      float left = 1.0f - static_cast<float>(s.wear) / uses;
      float h = std::max(2.0f, std::round(r.h * 0.07f));
      ImVec2 a0(r.x + r.w * 0.12f, r.bottom() - h - r.h * 0.06f);
      float full = r.w * 0.76f;
      dl->AddRectFilled(a0, ImVec2(a0.x + full, a0.y + h), rgba(0, 0, 0, alpha));
      int red = static_cast<int>(255 * (1.0f - left)), green = static_cast<int>(255 * left);
      dl->AddRectFilled(a0, ImVec2(a0.x + full * left, a0.y + h), rgba(red, green, 40, alpha));
    }
  }
}

// ─── Hotbar ────────────────────────────────────────────────────────────

void Hud::drawHotbar(const HudLayout &layout, const Inventory::Slots &inv,
                     int selected, double now) {
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  for (int i = 0; i < kHotbarSlots; ++i)
    drawSlot(dl, layout.hotbarSlot(i), inv[i], i == selected, 1.0f,
             (i + 1) % kHotbarSlots);

  // Name popup: restart whenever the selected slot or what's in it changes.
  ItemId held = inv[selected].empty() ? ItemId::NONE : inv[selected].id;
  if (selected != popup_slot || held != popup_item) {
    popup_slot = selected;
    popup_item = held;
    popup_since = now;
  }
  double age = now - popup_since;
  if (held == ItemId::NONE || age > kNameShowSeconds) return;

  float alpha = age < kNameShowSeconds - kNameFadeSeconds
                    ? 1.0f
                    : static_cast<float>((kNameShowSeconds - age) / kNameFadeSeconds);
  Rect area = layout.nameArea();
  std::string name(itemDef(held).name);
  float size = area.h;
  ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, name.c_str());
  shadowText(dl, size, ImVec2(area.center().x - ext.x * 0.5f, area.y),
             rgba(255, 255, 255, alpha), alpha, name.c_str());
}

void Hud::drawCoins(const HudLayout &layout, uint32_t coins, uint32_t gained) {
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  const Rect r = layout.coinArea();
  const float radius = std::round(r.h * 0.22f);
  const ImVec2 c(r.x + radius + 1, std::round(r.center().y));
  dl->AddCircleFilled(c, radius + 1, rgba(0, 0, 0, 0.8f));
  dl->AddCircleFilled(c, radius, rgba(255, 195, 45, 1.0f));
  dl->AddCircle(c, std::round(radius * 0.55f), rgba(190, 125, 20, 1.0f), 0, 2.0f);
  const float size = std::round(r.h * 0.38f);
  const ImVec2 at(c.x + radius * 1.6f, c.y - size * 0.5f);
  const std::string total = std::to_string(coins);
  shadowText(dl, size, at, rgba(255, 235, 150, 1.0f), 1.0f, total.c_str());
  if (gained > 0) {
    const std::string more = "+" + std::to_string(gained);
    shadowText(dl, size, ImVec2(at.x, at.y - size * 1.1f), rgba(255, 220, 80, 1.0f), 1.0f,
               more.c_str());
  }
}

// ─── Inventory screen ──────────────────────────────────────────────────

void Hud::drawInventoryScreen(const HudLayout &layout, const Inventory::Slots &inv,
                              const InventoryScreen &screen, glm::vec2 mouse) {
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  ImVec2 display = ImGui::GetIO().DisplaySize;
  dl->AddRectFilled(ImVec2(0, 0), display, rgba(0, 0, 0, 0.45f));

  Rect panel = layout.screenPanel();
  dl->AddRectFilled(ImVec2(panel.x, panel.y), ImVec2(panel.right(), panel.bottom()),
                    rgba(30, 30, 36, 0.92f), layout.slotSize() * 0.12f);

  std::optional<int> held = screen.held();
  std::optional<int> hover = layout.hitTestScreen(mouse.x, mouse.y);

  // What's worn, above: a faint iron piece shows what goes in an empty slot.
  const Inventory::ArmorSlots &worn = screen.armor();
  Rect above = layout.armorPanel();
  dl->AddRectFilled(ImVec2(above.x, above.y), ImVec2(above.right(), above.bottom()),
                    rgba(30, 30, 36, 0.92f), layout.slotSize() * 0.12f);
  for (int i = 0; i < kArmorPieces; ++i) {
    const Rect r = layout.screenSlot(kArmorSlot0 + i);
    const bool is_held = held && *held == kArmorSlot0 + i;
    drawSlot(dl, r, worn[i], hover && *hover == kArmorSlot0 + i, is_held ? 0.35f : 1.0f, -1);
    if (worn[i].empty())
      drawIcon(dl, r, armorItem(ArmorMaterial::Iron, static_cast<ArmorPiece>(i)), 0.2f);
  }
  auto stackAt = [&](int i) -> const ItemStack & {
    return Inventory::armorSlot(i) ? worn[i - kArmorSlot0] : inv[i];
  };

  // A stack held from a furnace slot is drawn by drawFurnace.
  if (held && !Inventory::validSlot(*held)) held.reset();
  for (int i = 0; i < kInventorySlots; ++i) {
    bool is_held = held && *held == i;
    drawSlot(dl, layout.screenSlot(i), inv[i], hover && *hover == i,
             is_held ? 0.35f : 1.0f, i < kHotbarSlots ? (i + 1) % kHotbarSlots : -1);
  }

  // Draw on the foreground list so the carried stack and tooltip sit above
  // everything, including the panel.
  ImDrawList *fg = ImGui::GetForegroundDrawList();
  if (held && !stackAt(*held).empty()) {
    float s = layout.slotSize();
    Rect carried{mouse.x - s * 0.5f, mouse.y - s * 0.5f, s, s};
    drawIcon(fg, carried, stackAt(*held).id, 1.0f);
    drawCount(fg, carried, stackAt(*held).count, 1.0f);
  } else if (hover && !stackAt(*hover).empty()) {
    const ItemStack &over = stackAt(*hover);
    std::string name(itemDef(over.id).name);
    if (const std::optional<Armor> a = armorOf(over.id)) {
      name += "  " + std::to_string(std::max(0, armorPoints(over.id) - over.wear)) + "/" +
              std::to_string(armorPoints(over.id)) + " AP";
      if (over.wear > 0)
        name += "  (repair: drop " + std::string(itemDef(armorIngredient(a->material)).name) +
                " on it)";
    }
    float size = std::round(layout.slotSize() * 0.3f);
    ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, name.c_str());
    ImVec2 pos(mouse.x + 14, mouse.y - ext.y - 6);
    fg->AddRectFilled(ImVec2(pos.x - 5, pos.y - 3),
                      ImVec2(pos.x + ext.x + 5, pos.y + ext.y + 3),
                      rgba(15, 15, 20, 0.92f), 3.0f);
    fg->AddText(nullptr, size, pos, rgba(255, 255, 255, 1.0f), name.c_str());
  }
}

void Hud::drawPalette(const HudLayout &layout, const std::vector<ItemId> &items,
                      glm::vec2 mouse) {
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  int count = static_cast<int>(items.size());
  Rect panel = layout.palettePanel(count);
  dl->AddRectFilled(ImVec2(panel.x, panel.y), ImVec2(panel.right(), panel.bottom()),
                    rgba(30, 30, 36, 0.92f), layout.slotSize() * 0.12f);
  std::optional<int> hover = layout.hitTestPalette(mouse.x, mouse.y, count);
  for (int i = 0; i < count; ++i)
    drawSlot(dl, layout.paletteSlot(i, count), {items[i], 1}, hover && *hover == i, 1.0f, -1);

  if (!hover) return;
  std::string name(itemDef(items[*hover]).name);
  float size = std::round(layout.slotSize() * 0.3f);
  ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, name.c_str());
  ImVec2 pos(mouse.x - ext.x - 14, mouse.y - ext.y - 6); // left: the panel is at the edge
  ImDrawList *fg = ImGui::GetForegroundDrawList();
  fg->AddRectFilled(ImVec2(pos.x - 5, pos.y - 3), ImVec2(pos.x + ext.x + 5, pos.y + ext.y + 3),
                    rgba(15, 15, 20, 0.92f), 3.0f);
  fg->AddText(nullptr, size, pos, rgba(255, 255, 255, 1.0f), name.c_str());
}

// ─── Furnace ───────────────────────────────────────────────────────────

void Hud::drawFurnace(const HudLayout &layout, const ContainerView &view,
                      const InventoryScreen &screen, glm::vec2 mouse) {
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  Rect panel = layout.furnacePanel();
  if (panel.w <= 0) return;
  dl->AddRectFilled(ImVec2(panel.x, panel.y), ImVec2(panel.right(), panel.bottom()),
                    rgba(30, 30, 36, 0.92f), layout.slotSize() * 0.12f);
  Rect title = layout.furnaceTitle();
  shadowText(dl, title.h, ImVec2(title.x, title.y), rgba(255, 255, 255, 1.0f), 1.0f, "Furnace");

  const ItemStack stacks[3] = {view.input, view.fuel, view.output};
  std::optional<int> held = screen.held();
  std::optional<int> hover = layout.hitTestFurnace(mouse.x, mouse.y);
  for (int i = 0; i < 3; ++i) {
    bool is_held = held && *held == kFurnaceInput + i;
    drawSlot(dl, layout.furnaceSlot(i), stacks[i], hover && *hover == i, is_held ? 0.35f : 1.0f, -1);
  }

  // Cooking: an arrow track filling left to right.
  Rect arrow = layout.furnaceArrow();
  dl->AddRectFilled(ImVec2(arrow.x, arrow.y), ImVec2(arrow.right(), arrow.bottom()),
                    rgba(0, 0, 0, 0.45f), 2.0f);
  float done = arrow.w * view.cook / 255.0f;
  if (done > 0)
    dl->AddRectFilled(ImVec2(arrow.x, arrow.y), ImVec2(arrow.x + done, arrow.bottom()),
                      rgba(240, 240, 245, 0.95f), 2.0f);
  ImVec2 point(arrow.right() + arrow.h * 0.8f, arrow.center().y);
  dl->AddTriangleFilled(ImVec2(arrow.right(), arrow.y - arrow.h * 0.5f), point,
                        ImVec2(arrow.right(), arrow.bottom() + arrow.h * 0.5f),
                        view.cook == 255 ? rgba(240, 240, 245, 0.95f) : rgba(0, 0, 0, 0.45f));

  // Fuel left: a flame that shrinks from the top as the burn runs down.
  Rect flame = layout.furnaceFlame();
  dl->AddRectFilled(ImVec2(flame.x, flame.y), ImVec2(flame.right(), flame.bottom()),
                    rgba(0, 0, 0, 0.45f), 3.0f);
  float lit = flame.h * view.burn / 255.0f;
  if (lit > 0) {
    float top = flame.bottom() - lit;
    dl->AddRectFilledMultiColor(ImVec2(flame.x + 2, top), ImVec2(flame.right() - 2, flame.bottom() - 2),
                                rgba(255, 220, 90, 1.0f), rgba(255, 220, 90, 1.0f),
                                rgba(230, 80, 20, 1.0f), rgba(230, 80, 20, 1.0f));
  }

  ImDrawList *fg = ImGui::GetForegroundDrawList();
  if (held && *held >= kFurnaceInput && *held <= kFurnaceOutput) {
    const ItemStack &carried = stacks[*held - kFurnaceInput];
    if (!carried.empty()) {
      float s = layout.slotSize();
      Rect r{mouse.x - s * 0.5f, mouse.y - s * 0.5f, s, s};
      drawIcon(fg, r, carried.id, 1.0f);
      drawCount(fg, r, carried.count, 1.0f);
    }
    return;
  }
  if (!hover) return;
  static const char *const kEmpty[3] = {"Something to smelt", "Fuel: coal, charcoal or wood",
                                        "What comes out"};
  std::string tip = stacks[*hover].empty() ? kEmpty[*hover] : std::string(itemDef(stacks[*hover].id).name);
  float size = std::round(layout.slotSize() * 0.3f);
  ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, tip.c_str());
  ImVec2 pos(mouse.x + 14, mouse.y - ext.y - 6);
  fg->AddRectFilled(ImVec2(pos.x - 5, pos.y - 3), ImVec2(pos.x + ext.x + 5, pos.y + ext.y + 3),
                    rgba(15, 15, 20, 0.92f), 3.0f);
  fg->AddText(nullptr, size, pos, rgba(255, 255, 255, 1.0f), tip.c_str());
}

// ─── Chest ─────────────────────────────────────────────────────────────

void Hud::drawChest(const HudLayout &layout, const ContainerView &view,
                    const InventoryScreen &screen, glm::vec2 mouse) {
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  Rect panel = layout.chestPanel();
  if (panel.w <= 0 || layout.chestCell() <= 0) return;
  dl->AddRectFilled(ImVec2(panel.x, panel.y), ImVec2(panel.right(), panel.bottom()),
                    rgba(30, 30, 36, 0.92f), layout.slotSize() * 0.12f);
  Rect title = layout.chestTitle();
  shadowText(dl, title.h, ImVec2(title.x, title.y), rgba(255, 255, 255, 1.0f), 1.0f, "Chest");

  auto stack = [&](int i) -> ItemStack {
    return i < static_cast<int>(view.slots.size()) ? view.slots[i] : ItemStack{};
  };
  std::optional<int> held = screen.held();
  std::optional<int> hover = layout.hitTestChest(mouse.x, mouse.y);
  for (int i = 0; i < kChestSlots; ++i) {
    bool is_held = held && *held == kContainerSlot0 + i;
    drawSlot(dl, layout.chestSlot(i), stack(i), hover && *hover == i, is_held ? 0.35f : 1.0f, -1);
  }

  ImDrawList *fg = ImGui::GetForegroundDrawList();
  if (held && *held >= kContainerSlot0 && *held < kContainerSlot0 + kChestSlots) {
    ItemStack carried = stack(*held - kContainerSlot0);
    if (!carried.empty()) {
      float s = layout.slotSize();
      Rect r{mouse.x - s * 0.5f, mouse.y - s * 0.5f, s, s};
      drawIcon(fg, r, carried.id, 1.0f);
      drawCount(fg, r, carried.count, 1.0f);
    }
    return;
  }
  if (!hover || stack(*hover).empty()) return;
  std::string tip(itemDef(stack(*hover).id).name);
  float size = std::round(layout.slotSize() * 0.3f);
  ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, tip.c_str());
  ImVec2 pos(mouse.x + 14, mouse.y - ext.y - 6);
  fg->AddRectFilled(ImVec2(pos.x - 5, pos.y - 3), ImVec2(pos.x + ext.x + 5, pos.y + ext.y + 3),
                    rgba(15, 15, 20, 0.92f), 3.0f);
  fg->AddText(nullptr, size, pos, rgba(255, 255, 255, 1.0f), tip.c_str());
}

// ─── Crafting ──────────────────────────────────────────────────────────

void Hud::drawCrafting(const HudLayout &layout, const std::vector<CraftRow> &rows, int first,
                       const Inventory &inventory, glm::vec2 mouse) {
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  Rect panel = layout.craftingPanel();
  if (panel.w <= 0) return;
  dl->AddRectFilled(ImVec2(panel.x, panel.y), ImVec2(panel.right(), panel.bottom()),
                    rgba(30, 30, 36, 0.92f), layout.slotSize() * 0.12f);

  Rect title = layout.craftingTitle();
  shadowText(dl, title.h, ImVec2(title.x, title.y), rgba(255, 255, 255, 1.0f), 1.0f, "Crafting");
  if (int hidden = hiddenCount(rows)) {
    std::string left = std::to_string(hidden) + " to discover";
    float size = std::round(title.h * 0.7f);
    ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, left.c_str());
    dl->AddText(nullptr, size, ImVec2(title.right() - ext.x, title.bottom() - ext.y),
                rgba(200, 200, 210, 0.8f), left.c_str());
  }

  std::optional<int> hover = layout.hitTestCrafting(mouse.x, mouse.y);
  const int visible = layout.craftingVisibleRows();
  for (int i = 0; i < visible && first + i < static_cast<int>(rows.size()); ++i) {
    const CraftRow &row = rows[first + i];
    Rect r = layout.craftingRow(i);
    bool lit = row.canCraft();
    dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()),
                      lit ? rgba(64, 64, 76, 0.95f) : rgba(42, 42, 50, 0.8f), 3.0f);
    if (lit && hover && *hover == i)
      dl->AddRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), rgba(255, 235, 140, 1.0f),
                  3.0f, 0, std::max(2.0f, r.h * 0.04f));

    Rect icon{r.x + 2, r.y + 2, r.h - 4, r.h - 4};
    float text_x = icon.right() + layout.gap() * 2;
    float name_size = std::round(r.h * 0.3f);
    if (!row.known) {
      dl->AddRectFilled(ImVec2(icon.x, icon.y), ImVec2(icon.right(), icon.bottom()),
                        rgba(0, 0, 0, 0.45f));
      shadowText(dl, std::round(icon.h * 0.6f), ImVec2(icon.center().x - icon.h * 0.15f, icon.y + icon.h * 0.15f),
                 rgba(160, 160, 170, 1.0f), 1.0f, "?");
      shadowText(dl, name_size, ImVec2(text_x, r.y + r.h * 0.33f), rgba(150, 150, 160, 1.0f),
                 1.0f, "???");
      continue;
    }

    const Recipe &recipe = recipes()[row.recipe];
    float alpha = lit ? 1.0f : 0.55f;
    drawIcon(dl, icon, recipe.makes.id, alpha);
    drawCount(dl, icon, recipe.makes.count, alpha);

    std::string name(itemDef(recipe.makes.id).name);
    shadowText(dl, name_size, ImVec2(text_x, r.y + r.h * 0.08f), rgba(255, 255, 255, alpha), alpha,
               name.c_str());
    if (row.needs_table) {
      const char *note = "needs a table";
      float size = std::round(name_size * 0.8f);
      ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, note);
      dl->AddText(nullptr, size, ImVec2(r.right() - ext.x - 4, r.y + r.h * 0.1f),
                  rgba(240, 190, 90, 1.0f), note);
    }

    // Ingredients: an icon and have/need each, red when short.
    float ing = std::round(r.h * 0.42f);
    float x = text_x;
    float y = r.bottom() - ing - r.h * 0.06f;
    for (const Ingredient &in : recipe.needs) {
      ItemId shown = in.any_of.front();
      for (ItemId id : in.any_of)
        for (const ItemStack &s : inventory.slots())
          if (s.id == id) shown = id;
      Rect small{x, y, ing, ing};
      drawIcon(dl, small, shown, alpha);
      int have = countOf(inventory, in);
      std::string text = std::to_string(std::min(have, 999)) + "/" + std::to_string(in.count);
      float size = std::round(ing * 0.6f);
      ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
      ImU32 col = have >= in.count ? rgba(220, 220, 225, alpha) : rgba(255, 110, 100, 1.0f);
      dl->AddText(nullptr, size, ImVec2(small.right() + 2, y + (ing - ext.y) * 0.5f), col,
                  text.c_str());
      x = small.right() + ext.x + layout.gap() * 3;
    }
  }

  // More above or below: a hint that the list scrolls.
  float hint = std::round(layout.slotSize() * 0.25f);
  if (first > 0)
    dl->AddText(nullptr, hint, ImVec2(title.center().x, title.bottom() - hint),
                rgba(200, 200, 210, 0.8f), "^");
  if (first + visible < static_cast<int>(rows.size()))
    dl->AddText(nullptr, hint * 1.2f, ImVec2(title.center().x, panel.bottom() - hint * 1.4f),
                rgba(200, 200, 210, 0.8f), "more...");

  // Tooltip: what a dimmed row is waiting for.
  if (!hover || first + *hover >= static_cast<int>(rows.size())) return;
  const CraftRow &row = rows[first + *hover];
  std::string tip = !row.known      ? "Find all of its ingredients to discover it"
                    : row.needs_table ? "Stand near a Crafting Table"
                    : row.affordable == 0 ? "Missing ingredients"
                                          : "Click: make one  -  Shift-click: make all";
  float size = std::round(layout.slotSize() * 0.3f);
  ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, tip.c_str());
  ImVec2 pos(mouse.x + 14, mouse.y - ext.y - 6);
  ImDrawList *fg = ImGui::GetForegroundDrawList();
  fg->AddRectFilled(ImVec2(pos.x - 5, pos.y - 3), ImVec2(pos.x + ext.x + 5, pos.y + ext.y + 3),
                    rgba(15, 15, 20, 0.92f), 3.0f);
  fg->AddText(nullptr, size, pos, rgba(255, 255, 255, 1.0f), tip.c_str());
}

void Hud::drawMiningRing(float progress) {
  if (progress <= 0.0f) return;
  ImDrawList *fg = ImGui::GetForegroundDrawList();
  ImVec2 c(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f);
  float r = std::max(14.0f, ImGui::GetIO().DisplaySize.y * 0.022f);
  fg->AddCircle(c, r, rgba(0, 0, 0, 0.45f), 40, 4.0f);
  constexpr float kTop = -1.5707964f; // start at twelve o'clock
  fg->PathArcTo(c, r, kTop, kTop + 6.2831855f * std::min(progress, 1.0f), 40);
  fg->PathStroke(rgba(255, 255, 255, 0.9f), 0, 3.0f);
}

void Hud::drawNotice(const HudLayout &layout, double now) {
  double age = now - notice_since;
  if (notice_text.empty() || age > kNoticeSeconds) return;
  float alpha = age < kNoticeSeconds - 0.5 ? 1.0f : static_cast<float>((kNoticeSeconds - age) / 0.5);
  Rect area = layout.noticeArea();
  float size = area.h;
  ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, notice_text.c_str());
  shadowText(ImGui::GetForegroundDrawList(), size,
             ImVec2(area.center().x - ext.x * 0.5f, area.y), rgba(255, 225, 120, alpha), alpha,
             notice_text.c_str());
}

void Hud::drawBitePrompt(const HudLayout &layout, double now) {
  constexpr const char *kText = "Bite! Right-click!";
  float pulse = 0.75f + 0.25f * static_cast<float>(std::sin(now * 12.0));
  Rect area = layout.bitePromptArea();
  float size = area.h * 1.15f;
  ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, kText);
  shadowText(ImGui::GetForegroundDrawList(), size,
             ImVec2(area.center().x - ext.x * 0.5f, area.y - (size - area.h)),
             rgba(140, 235, 255, pulse), pulse, kText);
}

std::string caughtMessage(ItemId item) {
  std::string name(itemDef(item).name);
  if (name.rfind("Raw ", 0) == 0) name = name.substr(4);
  bool vowel = !name.empty() && std::string_view("AEIOU").find(name[0]) != std::string_view::npos;
  return std::string("Caught ") + (vowel ? "an " : "a ") + name + "!";
}

// ─── Title logo ────────────────────────────────────────────────────────

// ─── Title screen ──────────────────────────────────────────────────────

namespace {

// Text on a hard shadow, for the title screen's signs.
void signText(ImDrawList *dl, float size, ImVec2 centre, const char *text) {
  const ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
  const ImVec2 at(std::round(centre.x - ext.x * 0.5f), std::round(centre.y - ext.y * 0.5f));
  const float off = std::max(1.0f, std::round(size / 12.0f));
  dl->AddText(ImGui::GetFont(), size, ImVec2(at.x + off, at.y + off), menuColor(24, 16, 10), text);
  dl->AddText(ImGui::GetFont(), size, at, menuColor(255, 236, 192), text);
}

// Leaves and blossom blowing across: the same flight for the same time.
void driftingLeaves(ImDrawList *dl, float w, float h, double now) {
  const float unit = std::max(2.0f, std::round(h / 240.0f));
  for (unsigned i = 0; i < 28; ++i) {
    unsigned r = (i + 1u) * 2654435761u;
    r ^= r >> 15;
    r *= 0x2c1b3c6du;
    r ^= r >> 13;
    const double fall = 14.0 + (r % 23);
    const double sway = std::sin(now * (0.7 + (r >> 5 & 7) * 0.1) + i);
    const float x = static_cast<float>(
        std::fmod((r >> 8 & 1023) / 1023.0 * w + now * (10.0 + (r >> 18 & 15)) + sway * 18.0, w + 40.0)) - 20.0f;
    const float y = static_cast<float>(
        std::fmod((r >> 20 & 1023) / 1023.0 * h + now * fall * h / 720.0, h + 40.0)) - 20.0f;
    const ImU32 col = i % 5 == 0   ? menuColor(248, 170, 200, 0.95f) // petal
                      : i % 5 == 1 ? menuColor(232, 178, 70, 0.95f)
                                   : menuColor(116, 178, 64, 0.95f);
    const float s = unit * (i % 3 == 0 ? 1.5f : 1.0f);
    // Two squares, stepping as it tumbles.
    const float step = sway > 0 ? s : -s;
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + s * 2, y + s), col);
    dl->AddRectFilled(ImVec2(x + step, y + s), ImVec2(x + step + s * 2, y + s * 2), col);
  }
}

} // namespace

void Hud::drawTile(ImDrawList *dl, BlockType block, const Rect &r, unsigned int tint) const {
  auto tex = block_data.find(block);
  if (!block_tex || tex == block_data.end()) return;
  const UvRect uv = tileUv(tex->second.side, kBlockAtlasTiles);
  dl->AddImage(static_cast<ImTextureID>(block_tex), ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()),
               iv(uv.uv0), iv(uv.uv1), tint);
}

void Hud::drawLogoWord(ImDrawList *dl, const LogoLayout &l, const std::vector<LogoCell> &cells,
                       double now) const {
  const float s = l.cell;
  const float line = std::max(2.0f, std::round(s * 0.3f));  // the outline
  const float depth = std::max(2.0f, std::round(s * 0.45f)); // and thickness
  bool lit[kLogoGlyphH][80] = {};
  for (const LogoCell &c : cells)
    if (c.col < 80) lit[c.row][c.col] = true;
  auto filled = [&](int col, int row) {
    return col >= 0 && col < 80 && row >= 0 && row < kLogoGlyphH && lit[row][col];
  };
  auto at = [&](const LogoCell &c) { return Rect{l.x + c.col * s, l.y + c.row * s, s, s}; };
  auto wooden = [](BlockType b) { return b == BlockType::OAK_LEAF || b == BlockType::OAK_PLANKS; };

  // A soft shadow on the scene, then the outline round the whole word.
  for (const LogoCell &c : cells) {
    const Rect r = at(c);
    dl->AddRectFilled(ImVec2(r.x + depth, r.y + depth * 2), ImVec2(r.right() + depth * 1.6f, r.bottom() + depth * 2.6f),
                      menuColor(0, 0, 0, 0.3f));
  }
  for (const LogoCell &c : cells) {
    const Rect r = at(c);
    dl->AddRectFilled(ImVec2(r.x - line, r.y - line), ImVec2(r.right() + line, r.bottom() + depth + line),
                      menuColor(22, 18, 14));
  }
  // The sides of the blocks, showing below.
  for (const LogoCell &c : cells) {
    const Rect r = at(c);
    dl->AddRectFilled(ImVec2(r.x, r.y + depth), ImVec2(r.right(), r.bottom() + depth),
                      wooden(c.block) ? menuColor(112, 70, 36) : menuColor(72, 68, 66));
  }
  const float bevel = std::max(1.0f, std::round(s * 0.14f));
  for (const LogoCell &c : cells) {
    const Rect r = at(c);
    if (block_tex) drawTile(dl, c.block, r);
    else dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), menuColor(140, 140, 140));
    // Lift the faces off the scene: pale stone, sunny leaves.
    const float wash = c.block == BlockType::STONE      ? 0.16f
                       : c.block == BlockType::OAK_LEAF ? 0.0f
                                                        : 0.07f;
    if (wash > 0.0f)
      dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), menuColor(255, 250, 232, wash));
    if (c.block == BlockType::OAK_LEAF)
      dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), menuColor(184, 232, 80, 0.3f));
    if (!filled(c.col, c.row - 1))
      dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.y + bevel), menuColor(255, 255, 230, 0.55f));
    if (!filled(c.col - 1, c.row))
      dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.x + bevel, r.bottom()), menuColor(255, 255, 230, 0.3f));
    if (!filled(c.col + 1, c.row))
      dl->AddRectFilled(ImVec2(r.right() - bevel, r.y), ImVec2(r.right(), r.bottom()), menuColor(0, 0, 0, 0.4f));
    if (!filled(c.col, c.row + 1))
      dl->AddRectFilled(ImVec2(r.x, r.bottom() - bevel), ImVec2(r.right(), r.bottom()), menuColor(0, 0, 0, 0.4f));
  }
  // Now and then a gem catches the light.
  for (const LogoCell &c : cells) {
    if (c.block == BlockType::GRASS || c.block == BlockType::STONE || wooden(c.block)) continue;
    const double t = std::fmod(now * 0.8 + c.col * 0.37 + c.row * 0.21, 5.0);
    if (t > 0.5) continue;
    const float k = static_cast<float>(std::sin(t / 0.5 * 3.14159265));
    const Rect r = at(c);
    const float cx = r.x + s * 0.35f, cy = r.y + s * 0.35f, arm = s * 0.8f * k, thin = bevel * 0.5f;
    dl->AddRectFilled(ImVec2(cx - arm, cy - thin), ImVec2(cx + arm, cy + thin), menuColor(255, 255, 255, k));
    dl->AddRectFilled(ImVec2(cx - thin, cy - arm), ImVec2(cx + thin, cy + arm), menuColor(255, 255, 255, k));
  }
}

void Hud::drawTitleHeader(float display_w, float display_h, float room, double now) {
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  dl->AddRectFilled(ImVec2(0, 0), ImVec2(display_w, display_h), menuColor(6, 14, 10, 0.55f));
  driftingLeaves(dl, display_w, display_h, now);
  LogoLayout l = headerLogoLayout(display_w, room);
  if (l.cell <= 0.0f) return;
  l.columns = logoColumns(kTitleTop);
  drawLogoWord(dl, l, logoCells(kTitleTop), now);
  l.x += l.cell * static_cast<float>(l.columns + kLogoGap);
  l.columns = logoColumns(kTitleBottom);
  drawLogoWord(dl, l, woodenCells(kTitleBottom), now);
}

void Hud::drawTitleScreen(float display_w, float display_h, unsigned int hero,
                          const std::string &name, double now) {
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  const TitleLayout t = titleLayout(display_w, display_h);

  // Shade the left side for the logo and menu, and the ground a little.
  const float fade = std::min(display_w, t.menu.right() + display_w * 0.2f);
  const float solid = t.menu.x;
  const ImU32 dark = menuColor(4, 14, 10, 0.86f), mid = menuColor(4, 14, 10, 0.74f),
              none = menuColor(4, 14, 10, 0.0f);
  dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(solid, display_h), dark, mid, mid, dark);
  dl->AddRectFilledMultiColor(ImVec2(solid, 0), ImVec2(fade, display_h), mid, none, none, mid);
  dl->AddRectFilledMultiColor(ImVec2(0, display_h * 0.68f), ImVec2(display_w, display_h), none, none,
                              dark, dark);
  driftingLeaves(dl, display_w, display_h, now);

  drawLogoWord(dl, t.top, logoCells(kTitleTop), now);

  // The tagline on a plank sign, hung from GROVE (which is drawn over its ropes).
  const Rect sign = t.tagline;
  for (float x : {sign.x + sign.w * 0.24f, sign.x + sign.w * 0.76f}) {
    const float rope = std::max(2.0f, std::round(t.top.cell * 0.25f));
    dl->AddRectFilled(ImVec2(x - rope, t.bottom.bounds().bottom() - rope), ImVec2(x + rope, sign.y),
                      menuColor(150, 112, 68));
  }
  drawLogoWord(dl, t.bottom, woodenCells(kTitleBottom), now);
  dl->AddRectFilled(ImVec2(sign.x - 3, sign.y - 3), ImVec2(sign.right() + 3, sign.bottom() + 3),
                    menuColor(22, 18, 14));
  dl->PushClipRect(ImVec2(sign.x, sign.y), ImVec2(sign.right(), sign.bottom()), true);
  for (float x = sign.x; x < sign.right(); x += sign.h)
    drawTile(dl, BlockType::OAK_PLANKS, {x, sign.y, sign.h, sign.h}, menuColor(150, 130, 116));
  dl->PopClipRect();
  signText(dl, std::round(18.0f * t.scale), ImVec2(sign.x + sign.w * 0.5f, sign.y + sign.h * 0.5f),
           "dig deep  -  sail far");

  if (t.hero.w <= 0.0f) return;
  // Your own figure, on a little island of turf that floats and bobs.
  constexpr int kAcross = 6;
  const float u = std::floor(t.hero.w * 1.08f / kAcross);
  const float bob = std::round(static_cast<float>(std::sin(now * 1.1)) * u * 0.09f);
  const float left = std::round(t.hero.x + t.hero.w * 0.5f - u * kAcross * 0.5f);
  const float top = t.ground + bob - 2.0f;
  struct Turf {
    float col;
    int row;
    BlockType block;
  };
  constexpr BlockType kG = BlockType::GRASS, kD = BlockType::DIRT, kS = BlockType::STONE;
  constexpr Turf kTurf[] = {{0, 0, kG},    {1, 0, kG},    {2, 0, kG},    {3, 0, kG},
                            {4, 0, kG},    {5, 0, kG},    {0.5f, 1, kD}, {1.5f, 1, kD},
                            {2.5f, 1, kS}, {3.5f, 1, kD}, {4.5f, 1, kD}, {1.5f, 2, kS},
                            {2.5f, 2, kD}, {3.5f, 2, kS}};
  auto cell = [&](const Turf &c) { return Rect{left + c.col * u, top + c.row * u, u, u}; };
  const float line = std::max(2.0f, std::round(u * 0.07f));
  for (const Turf &c : kTurf) {
    const Rect r = cell(c);
    dl->AddRectFilled(ImVec2(r.x - line, r.y - line), ImVec2(r.right() + line, r.bottom() + line),
                      menuColor(22, 18, 14));
  }
  for (const Turf &c : kTurf) { // darker the deeper it goes
    const int lit = 255 - c.row * 45;
    drawTile(dl, c.block, cell(c), menuColor(lit, lit, lit));
  }
  // What grows on it.
  auto plant = [&](BlockType block, float col, float size) {
    drawTile(dl, block, {left + col * u, top - u * size + 1.0f, u * size, u * size});
  };
  plant(BlockType::TALL_GRASS, 0.0f, 0.95f);
  plant(BlockType::POPPY, 0.75f, 0.8f);
  plant(BlockType::DAISY, 4.45f, 0.75f);
  plant(BlockType::RED_MUSHROOM, 5.1f, 0.85f);

  // A shadow at the feet, then the figure.
  dl->AddEllipseFilled(ImVec2(t.hero.x + t.hero.w * 0.5f, top + 2.0f),
                       ImVec2(t.hero.w * 0.24f, u * 0.14f), menuColor(0, 0, 0, 0.4f));
  if (hero) // flipped: GL's rows start at the bottom
    dl->AddImage(static_cast<ImTextureID>(hero), ImVec2(t.hero.x, t.hero.y + bob),
                 ImVec2(t.hero.right(), t.hero.bottom() + bob), ImVec2(0, 1), ImVec2(1, 0));

  // Their name, on a tag set into the turf.
  if (name.empty()) return;
  const float size = std::round(18.0f * t.scale);
  const float wide = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, name.c_str()).x + size * 1.4f;
  const ImVec2 centre(t.hero.x + t.hero.w * 0.5f, std::round(top + u * 1.5f));
  dl->AddRectFilled(ImVec2(centre.x - wide * 0.5f - 2, centre.y - size * 0.75f - 2),
                    ImVec2(centre.x + wide * 0.5f + 2, centre.y + size * 0.75f + 2),
                    menuColor(128, 90, 52), 3.0f);
  dl->AddRectFilled(ImVec2(centre.x - wide * 0.5f, centre.y - size * 0.75f),
                    ImVec2(centre.x + wide * 0.5f, centre.y + size * 0.75f),
                    menuColor(34, 42, 38), 2.0f);
  signText(dl, size, centre, name.c_str());
}

// ─── Vitals ────────────────────────────────────────────────────────────

namespace {

// Simple vector icons centred on c with size s; no art needed. `fill` is the
// colour, `outline` is drawn slightly larger behind it.
void bubble(ImDrawList *dl, ImVec2 c, float s, ImU32 col) {
  dl->AddCircleFilled(c, s * 0.38f, col);
  dl->AddCircleFilled(ImVec2(c.x - s * 0.12f, c.y - s * 0.12f), s * 0.09f,
                      IM_COL32(255, 255, 255, 220));
}

// The armor shield: o outline, r rim, f face.
constexpr const char *kShield[HudLayout::kShieldRows] = {
    " ooooooooooo ",
    "orrrrrrrrrrro",
    "orfffffffffro",
    "orfffffffffro",
    "orfffffffffro",
    "orfffffffffro",
    "orfffffffffro",
    " orfffffffro ",
    " orfffffffro ",
    "  orfffffro  ",
    "   orfffro   ",
    "    orfro    ",
    "     oro     ",
    "      o      ",
};

} // namespace

void Hud::drawBar(ImDrawList *dl, const Rect &r, const char *name, int value, int max,
                  ImU32 colour,
                  bool from_right) const {
  dl->AddRectFilled(ImVec2(r.x - 1, r.y - 1), ImVec2(r.right() + 1, r.bottom() + 1),
                    IM_COL32(0, 0, 0, 200));
  dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), IM_COL32(60, 60, 60, 230));
  const float fill = std::round(r.w * std::clamp(value, 0, max) / max);
  const float x0 = from_right ? r.right() - fill : r.x;
  dl->AddRectFilled(ImVec2(x0, r.y), ImVec2(x0 + fill, r.bottom()), colour);
  const std::string text =
      std::string(name) + " " + std::to_string(value) + "/" + std::to_string(max);
  const float size = std::round(r.h * 1.05f);
  const ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
  shadowText(dl, size, ImVec2(std::round(r.center().x - ext.x * 0.5f), r.y + (r.h - size) * 0.5f),
             rgba(255, 255, 255, 1.0f), 1.0f, text.c_str());
}

void Hud::drawBubbles(ImDrawList *dl, const Rect &strip, int breath) const {
  constexpr int kBubbles = 10;
  const float s = strip.h;
  // Two points each; they just disappear as breath runs out.
  for (int i = 0; i < kBubbles; ++i) {
    const int points = std::clamp(breath - i * 2, 0, 2);
    if (points > 0)
      bubble(dl, ImVec2(strip.x + s * 0.5f + i * s * 1.22f, strip.y + s * 0.5f),
             s * (points == 2 ? 1.0f : 0.7f), IM_COL32(90, 170, 255, 255));
  }
}

void Hud::drawVitals(const HudLayout &layout, const VitalsChanged &v, double now) {
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  Rect strip = layout.barStrip();
  // HP goes darker while hunger is stopping it from coming back.
  drawBar(dl, layout.healthBar(), "HP", v.health, std::max(1, v.max_health),
          v.regen_blocked ? IM_COL32(140, 45, 55, 255) : IM_COL32(205, 35, 45, 255));
  drawBar(dl, layout.staminaBar(), "SP", v.stamina, std::max(1, v.max_stamina),
          IM_COL32(215, 160, 20, 255), true); // mirrors HP

  // Well fed: a loaf left of the HP bar, blinking in its last 30 seconds.
  constexpr int kBlinkSeconds = 30;
  bool blink_off = v.fed_s <= kBlinkSeconds && std::fmod(now, 0.8) >= 0.4;
  if (v.fed_s > 0 && !blink_off) {
    float s = strip.h * 1.3f;
    Rect loaf{strip.x - s - strip.h * 0.4f, strip.y + (strip.h - s) * 0.5f, s, s};
    drawIcon(dl, loaf, ItemId::BREAD, 1.0f);
  }
  if (v.breath < Vitals::kBreathMax)
    drawBubbles(dl, layout.breathStrip(), v.breath);

  // Red edges fading out after damage.
  constexpr double kFlash = 0.4;
  double age = now - damage_since;
  if (age >= 0 && age < kFlash) {
    float a = static_cast<float>(1.0 - age / kFlash) * 0.55f;
    ImVec2 d = ImGui::GetIO().DisplaySize;
    float e = std::min(d.x, d.y) * 0.12f;
    ImU32 red = rgba(200, 0, 0, a), clear = rgba(200, 0, 0, 0.0f);
    ImDrawList *fg = ImGui::GetForegroundDrawList();
    fg->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(d.x, e), red, red, clear, clear);
    fg->AddRectFilledMultiColor(ImVec2(0, d.y - e), d, clear, clear, red, red);
    fg->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(e, d.y), red, clear, clear, red);
    fg->AddRectFilledMultiColor(ImVec2(d.x - e, 0), d, clear, red, red, clear);
  }
}

void Hud::drawArmor(const HudLayout &layout, const Inventory::ArmorSlots &worn) {
  int left = 0, max = 0;
  for (const ItemStack &s : worn) {
    left += std::max(0, armorPoints(s.id) - s.wear);
    max += armorPoints(s.id);
  }
  if (max == 0) return; // nothing on: no shield

  const Rect r = layout.armorBadge();
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  const float c = r.w / HudLayout::kShieldCols; // one "pixel" of the art
  // The blue drains from the top of the face (rows 2-11) as the armor wears.
  constexpr int kFaceTop = 2, kFaceBottom = 12;
  const float line =
      r.y + std::round((kFaceBottom - (kFaceBottom - kFaceTop) * static_cast<float>(left) / max) * c);
  for (int y = 0; y < HudLayout::kShieldRows; ++y)
    for (int x = 0; x < HudLayout::kShieldCols; ++x) {
      const char cell = kShield[y][x];
      if (cell == ' ') continue;
      const bool lit = x <= HudLayout::kShieldCols / 2; // light from the left
      const ImVec2 a(r.x + x * c, r.y + y * c), b(a.x + c, a.y + c);
      if (cell == 'o') {
        dl->AddRectFilled(a, b, IM_COL32(16, 18, 26, 255));
      } else if (cell == 'r') { // steel rim
        dl->AddRectFilled(a, b, lit ? IM_COL32(214, 220, 232, 255) : IM_COL32(140, 148, 168, 255));
      } else {
        dl->AddRectFilled(a, b, lit ? IM_COL32(58, 60, 70, 255) : IM_COL32(44, 46, 54, 255));
        if (b.y > line)
          dl->AddRectFilled(ImVec2(a.x, std::max(a.y, line)), b,
                            lit ? IM_COL32(84, 158, 232, 255) : IM_COL32(52, 116, 196, 255));
      }
    }

  const std::string text = std::to_string(left);
  const float size = c * 6.5f;
  const ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
  shadowText(dl, size,
             ImVec2(std::round(r.center().x - ext.x * 0.5f), std::round(r.y + c * 6 - size * 0.5f)),
             rgba(255, 255, 255, 1.0f), 1.0f, text.c_str());
}

void Hud::drawSleep(float fade, int sleepers, int living) {
  ImDrawList *fg = ImGui::GetForegroundDrawList();
  ImVec2 d = ImGui::GetIO().DisplaySize;
  fg->AddRectFilled(ImVec2(0, 0), d, rgba(6, 8, 24, 0.85f * std::clamp(fade, 0.0f, 1.0f)));

  std::string text = "Sleeping...";
  if (living > 1)
    text += " (" + std::to_string(sleepers) + " of " + std::to_string(living) + " in bed)";
  float size = std::round(d.y * 0.035f);
  ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
  shadowText(fg, size, ImVec2((d.x - ext.x) * 0.5f, d.y * 0.72f), rgba(230, 230, 240, 1.0f),
             1.0f, text.c_str());
}

void Hud::drawInLava() {
  ImDrawList *bg = ImGui::GetBackgroundDrawList();
  ImVec2 d = ImGui::GetIO().DisplaySize;
  const ImU32 hot = rgba(255, 110, 20, 0.80f), deep = rgba(150, 30, 6, 0.92f);
  bg->AddRectFilledMultiColor(ImVec2(0, 0), d, hot, hot, deep, deep);
}

void Hud::drawDeathScreen() {
  ImDrawList *fg = ImGui::GetForegroundDrawList();
  ImVec2 d = ImGui::GetIO().DisplaySize;
  fg->AddRectFilled(ImVec2(0, 0), d, rgba(90, 0, 0, 0.55f));

  const char *title = "You died";
  float size = std::round(d.y * 0.08f);
  ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, title);
  shadowText(fg, size, ImVec2((d.x - ext.x) * 0.5f, d.y * 0.38f),
             rgba(255, 255, 255, 1.0f), 1.0f, title);

  const char *sub = "Respawning...";
  float sub_size = std::round(size * 0.35f);
  ImVec2 sub_ext = ImGui::GetFont()->CalcTextSizeA(sub_size, FLT_MAX, 0.0f, sub);
  shadowText(fg, sub_size, ImVec2((d.x - sub_ext.x) * 0.5f, d.y * 0.38f + size * 1.3f),
             rgba(230, 230, 230, 1.0f), 1.0f, sub);
}

// ─── Minimap ───────────────────────────────────────────────────────────

namespace {

// Pin colours, by Pin::colour.
constexpr ImU32 kPinColours[kMaxPins] = {
    IM_COL32(230, 60, 60, 255),  IM_COL32(60, 130, 240, 255), IM_COL32(250, 210, 50, 255),
    IM_COL32(170, 90, 220, 255), IM_COL32(250, 140, 40, 255), IM_COL32(60, 210, 210, 255),
    IM_COL32(250, 130, 190, 255), IM_COL32(245, 245, 245, 255)};

// A little house: a square with a roof.
void drawHouse(ImDrawList *dl, ImVec2 c, float s) {
  const ImU32 wall = IM_COL32(250, 236, 200, 255), roof = IM_COL32(200, 64, 48, 255);
  const ImU32 edge = IM_COL32(0, 0, 0, 220);
  ImVec2 a(c.x - s * 0.6f, c.y - s * 0.05f), b(c.x + s * 0.6f, c.y + s * 0.8f);
  dl->AddRectFilled(a, b, wall);
  dl->AddRect(a, b, edge, 0.0f, 0, 1.5f);
  ImVec2 r0(c.x - s * 0.9f, c.y), r1(c.x + s * 0.9f, c.y), r2(c.x, c.y - s * 0.85f);
  dl->AddTriangleFilled(r0, r1, r2, roof);
  dl->AddTriangle(r0, r1, r2, edge, 1.5f);
  dl->AddRectFilled(ImVec2(c.x - s * 0.18f, c.y + s * 0.35f), ImVec2(c.x + s * 0.18f, c.y + s * 0.8f),
                    IM_COL32(120, 80, 40, 255));
}

} // namespace

void Hud::drawMinimap(const HudLayout &layout, const Minimap &map, glm::vec3 feet, float yaw,
                      const Waypoints *waypoints, const std::vector<MapPlayer> &others) {
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  const Rect area = layout.minimapArea();
  const glm::vec2 mid = area.center();
  const float radius = area.w * 0.5f;
  const float scale = radius / Minimap::kRadius; // pixels per block
  const ImVec2 c = iv(mid);
  constexpr float kMapRadius = Minimap::kRadius;

  dl->AddCircleFilled(c, radius + 3.0f, rgba(20, 18, 24, 0.75f), 64);

  // The cells, each turned with the map. Anti-aliased edges would show as
  // seams between them.
  const ImDrawListFlags flags = dl->Flags;
  dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;
  const glm::vec2 ex = mapOffset({1.0f, 0.0f}, yaw) * scale * 0.5f;
  const glm::vec2 ez = mapOffset({0.0f, 1.0f}, yaw) * scale * 0.5f;
  const glm::ivec3 centre = map.centre();
  const glm::vec2 here(feet.x, feet.z);
  for (int dz = -Minimap::kRadius; dz <= Minimap::kRadius; ++dz)
    for (int dx = -Minimap::kRadius; dx <= Minimap::kRadius; ++dx) {
      const glm::u8vec4 col = map.cell(dx, dz);
      if (col.a == 0) continue;
      const glm::vec2 cell(centre.x + dx + 0.5f, centre.z + dz + 0.5f);
      const glm::vec2 off = mapOffset(cell - here, yaw);
      if (glm::length(off) > kMapRadius - 0.5f) continue;
      const glm::vec2 p = mid + off * scale;
      dl->AddQuadFilled(iv(p - ex - ez), iv(p + ex - ez), iv(p + ex + ez), iv(p - ex + ez),
                        IM_COL32(col.r, col.g, col.b, 255));
    }
  dl->Flags = flags;
  dl->AddCircle(c, radius, rgba(235, 225, 200, 0.95f), 64, 3.0f);

  // North, on the rim.
  {
    const glm::vec2 n = mid + placeMarker(mapOffset({0.0f, -1e4f}, yaw), kMapRadius - 3.5f).at * scale;
    const float size = std::max(13.0f, radius * 0.16f);
    dl->AddCircleFilled(iv(n), size * 0.7f, rgba(20, 18, 24, 0.85f));
    ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, "N");
    shadowText(dl, size, ImVec2(n.x - ext.x * 0.5f, n.y - ext.y * 0.5f), rgba(255, 90, 80, 1.0f),
               1.0f, "N");
  }

  // Home, the pins and the other players: where they are, or on the rim.
  // Only the nearest one on the rim gets its distance, as labels pointing
  // the same way would land on top of each other.
  const float icon = std::max(7.0f, radius * 0.09f);
  const float text = std::max(12.0f, radius * 0.13f);
  float nearest = FLT_MAX;
  glm::vec2 nearest_at(0.0f);
  auto marker = [&](glm::vec2 at, auto draw) {
    const glm::vec2 delta = at - here;
    const MarkerSpot spot = placeMarker(mapOffset(delta, yaw), kMapRadius - 3.5f);
    const glm::vec2 p = mid + spot.at * scale;
    draw(iv(p), spot.on_rim);
    if (spot.on_rim && glm::length(delta) < nearest) {
      nearest = glm::length(delta);
      nearest_at = spot.at;
    }
  };
  auto block = [](glm::ivec3 at) { return glm::vec2(at.x + 0.5f, at.z + 0.5f); };
  if (waypoints) {
    // Someone else's pins are diamonds, so they don't pass for yours.
    for (const SharedPin &shared : waypoints->others)
      marker(block(shared.pin.pos), [&](ImVec2 p, bool) {
        const float d = icon * 0.95f;
        const ImVec2 n(p.x, p.y - d), e(p.x + d, p.y), so(p.x, p.y + d), w(p.x - d, p.y);
        dl->AddQuadFilled(n, e, so, w, kPinColours[shared.pin.colour % kMaxPins]);
        dl->AddQuad(n, e, so, w, IM_COL32(0, 0, 0, 230), 2.0f);
      });
    for (const Pin &pin : waypoints->pins)
      marker(block(pin.pos), [&](ImVec2 p, bool) {
        dl->AddCircleFilled(p, icon * 0.75f, kPinColours[pin.colour % kMaxPins]);
        dl->AddCircle(p, icon * 0.75f, IM_COL32(0, 0, 0, 230), 0, 2.0f);
      });
    marker(block(waypoints->home), [&](ImVec2 p, bool) { drawHouse(dl, p, icon); });
  }

  // The other players in their shirt colours: an arrow the way they face,
  // or a dot on the rim.
  const float s = std::max(6.0f, radius * 0.08f);
  for (const MapPlayer &other : others) {
    const glm::vec3 shirt = resolveLook(other.look, other.name).shirt;
    const ImU32 fill = IM_COL32(shirt.r * 255, shirt.g * 255, shirt.b * 255, 255);
    marker({other.position.x, other.position.z}, [&](ImVec2 p, bool on_rim) {
      if (on_rim) {
        dl->AddCircleFilled(p, s * 0.8f, fill);
        dl->AddCircle(p, s * 0.8f, IM_COL32(0, 0, 0, 230), 0, 1.5f);
        return;
      }
      const float a = glm::radians(other.yaw);
      const glm::vec2 f = glm::normalize(mapOffset({std::cos(a), std::sin(a)}, yaw)) * s * 0.85f;
      const glm::vec2 r(-f.y, f.x), at(p.x, p.y);
      const ImVec2 tip = iv(at + f * 1.2f), l = iv(at - f * 0.8f - r * 0.8f),
                   rt = iv(at - f * 0.8f + r * 0.8f), notch = iv(at - f * 0.35f);
      dl->AddTriangleFilled(tip, rt, notch, fill);
      dl->AddTriangleFilled(tip, notch, l, fill);
      const ImVec2 outline[] = {tip, rt, notch, l};
      dl->AddPolyline(outline, 4, IM_COL32(0, 0, 0, 230), ImDrawFlags_Closed, 1.5f);
    });
  }

  // How far, just inside the rim.
  if (nearest < FLT_MAX) {
    const std::string label = std::to_string(static_cast<int>(std::lround(nearest)));
    const glm::vec2 in = mid + nearest_at * scale * (1.0f - (icon * 2.6f) / radius);
    ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(text, FLT_MAX, 0.0f, label.c_str());
    shadowText(dl, text, ImVec2(in.x - ext.x * 0.5f, in.y - ext.y * 0.5f), rgba(255, 255, 255, 1.0f),
               1.0f, label.c_str());
  }

  // The player, pointing the way they face (always up).
  ImVec2 tip(c.x, c.y - s * 1.2f), l(c.x - s * 0.8f, c.y + s * 0.8f), r(c.x + s * 0.8f, c.y + s * 0.8f),
      notch(c.x, c.y + s * 0.35f);
  // Two triangles: the notch makes it concave.
  dl->AddTriangleFilled(tip, r, notch, IM_COL32(255, 255, 255, 255));
  dl->AddTriangleFilled(tip, notch, l, IM_COL32(255, 255, 255, 255));
  const ImVec2 outline[] = {tip, r, notch, l};
  dl->AddPolyline(outline, 4, IM_COL32(0, 0, 0, 230), ImDrawFlags_Closed, 1.5f);
}
