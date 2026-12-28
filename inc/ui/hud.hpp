#pragma once

#include "ui/logo.hpp"
#include "inventory/inventory.hpp"
#include "render/texture_util.hpp"
#include "sim/protocol.hpp"
#include "ui/crafting_panel.hpp"
#include "ui/enchant_panel.hpp"
#include "ui/hud_layout.hpp"
#include "ui/inventory_screen.hpp"
#include "ui/minimap.hpp"
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <string>

struct ImDrawList;

// Draws the hotbar and the inventory screen with ImGui draw lists. Owns its own
// copies of the block and item atlases (sRGB, nearest filtering, matching the
// world's colours). All geometry comes from HudLayout / item_icon_geometry.
// The popup for a catch: "Caught a Sunfin!" (raw fish are named by kind).
std::string caughtMessage(ItemId item);

class Hud {
public:
  Hud() = default;
  ~Hud();
  Hud(const Hud &) = delete;
  Hud &operator=(const Hud &) = delete;

  // Needs a current GL context. Returns false if an atlas fails to load; the
  // HUD then draws slots without icons.
  bool init(const std::string &block_atlas, const std::string &item_atlas);
  // Frees the textures; call while the GL context is still current.
  void shutdown();

  // In-game hotbar plus the held-item name popup. `now` is in seconds.
  void drawHotbar(const HudLayout &layout, const Inventory::Slots &inv,
                  int selected, double now);

  // The HP and SP bars and (when below full) breath bubbles, plus the
  // damage flash. Drawn with the hotbar during play.
  void drawVitals(const HudLayout &layout, const VitalsChanged &v, double now);
  // Full-screen "You died" while waiting to respawn.
  // The armor shield between HP and SP: points left of what's worn. Nothing with
  // no armor on.
  void drawArmor(const HudLayout &layout, const Inventory::ArmorSlots &worn);
  void drawDeathScreen();
  // The wallet beside the hotbar: a gold coin and the total, with what just
  // came in floating over it (0: nothing new).
  void drawCoins(const HudLayout &layout, uint32_t coins, uint32_t gained);
  // Seen from inside lava: the view swims in orange (under the rest of the HUD).
  void drawInLava();
  // In bed: the screen darkens over `fade` (0..1), with how many of the
  // living players are in bed when there's more than one.
  void drawSleep(float fade, int sleepers, int living);

  // Start the red edge flash shown after taking damage.
  void flashDamage(double now) { damage_since = now; }

  // The inventory screen, the stack being carried, and the hover tooltip.
  void drawInventoryScreen(const HudLayout &layout, const Inventory::Slots &inv,
                           const InventoryScreen &screen, glm::vec2 mouse);
  // The title screen's art, behind the menu: on the main page the shaded left
  // side, the logo, the tagline, the player's figure (`hero`, a texture, or 0)
  // on its turf with their name under it, and drifting leaves. On a sub page a
  // dimmed scene and the title on one line in the `room` above the panel.
  void drawTitleScreen(float display_w, float display_h, unsigned int hero,
                       const std::string &name, double now);
  void drawTitleHeader(float display_w, float display_h, float room, double now);

  // The creative palette beside it: a search box (typed into `search`, of
  // kPaletteSearchBytes), then `items` from row `first` down, with a tooltip.
  // True when what's typed changed.
  bool drawPalette(const HudLayout &layout, const std::vector<ItemId> &items, int first,
                   char *search, glm::vec2 mouse);

  // An open furnace, in the crafting panel's place: its slots, the cooking
  // arrow and the flame, plus the stack carried from one of its slots.
  void drawFurnace(const HudLayout &layout, const ContainerView &view,
                   const InventoryScreen &screen, glm::vec2 mouse);

  // An open chest, in the crafting panel's place, plus the stack carried
  // from one of its slots.
  void drawChest(const HudLayout &layout, const ContainerView &view,
                 const InventoryScreen &screen, glm::vec2 mouse);

  // The crafting panel left of it, from row `first` down.
  void drawCrafting(const HudLayout &layout, const std::vector<CraftRow> &rows, int first,
                    const Inventory &inventory, glm::vec2 mouse);

  // The Enchanting Table's panel, in the crafting panel's place: the item on
  // the table (`item`, empty for none), its stats, and the enchantments from
  // row `first` down. In `creative` they cost nothing.
  void drawEnchanting(const HudLayout &layout, const std::vector<EnchantRow> &rows, int first,
                      const ItemStack &item, const Inventory &inventory, bool creative,
                      glm::vec2 mouse);

  // A short message above the hotbar ("New recipe: ..."), shown for a few
  // seconds from `now`; drawNotice draws it while it lasts.
  void notice(std::string text, double now) {
    notice_text = std::move(text);
    notice_since = now;
  }
  void drawNotice(const HudLayout &layout, double now);
  // While the local player's bobber is biting: a pulsing prompt to reel in.
  void drawBitePrompt(const HudLayout &layout, double now);

  // How far the block being mined has got, 0..1, as a ring round the crosshair.
  void drawMiningRing(float progress);

  // The minimap in its corner, turned so that `yaw` (the camera's) is up:
  // the player's arrow in the middle, north, home, everyone's pins and the
  // other players. Markers too far away sit on the rim with how far they are.
  void drawMinimap(const HudLayout &layout, const Minimap &map, glm::vec3 feet, float yaw,
                   const Waypoints *waypoints, const std::vector<MapPlayer> &others);

  // For the journal: an item's icon, or a creature's portrait. `tint` 0 is
  // a dark silhouette (not found yet), 1 the real colours.
  void drawItemIcon(ImDrawList *dl, const Rect &r, ItemId id, float alpha, float tint) const {
    drawIcon(dl, r, id, alpha, tint);
  }
  void drawPortrait(ImDrawList *dl, const Rect &r, EntityKind kind, float alpha,
                    float tint) const;

private:
  // One block's side face, flat (nothing without the atlas).
  void drawTile(ImDrawList *dl, BlockType block, const Rect &r, unsigned int tint = 0xFFFFFFFFu) const;
  // A word of the title as a wall of blocks.
  void drawLogoWord(ImDrawList *dl, const LogoLayout &l, const std::vector<LogoCell> &cells,
                    double now) const;

  static constexpr double kNameShowSeconds = 1.5;
  static constexpr double kNameFadeSeconds = 0.5;
  static constexpr double kEffectShowSeconds = 3.0; // with an enchantment to read

  GLuint block_tex = 0;
  GLuint item_tex = 0;
  AlphaImage item_shapes; // the item atlas's outlines, for the enchanted glow
  bool carrying = false;  // the inventory screen drew a stack at the mouse

  // What the name popup last showed, to notice selection/item changes.
  int popup_slot = -1;
  ItemId popup_item = ItemId::NONE;
  Enchant popup_enchant = Enchant::None;
  double popup_since = -100.0;
  double damage_since = -100.0;
  std::string notice_text;
  double notice_since = -100.0;
  static constexpr double kNoticeSeconds = 3.0;

  void drawSlot(ImDrawList *dl, const Rect &r, const ItemStack &s,
                bool highlighted, float alpha, int number_label) const;
  void drawIcon(ImDrawList *dl, const Rect &r, ItemId id, float alpha, float tint = 1.0f) const;
  // A stack's icon; with an enchantment, a rim round the item in its colour, a
  // glint that crosses it now and then, and its sign in the top right corner.
  // Worn out, it's dim, with only the sign.
  void drawStackIcon(ImDrawList *dl, const Rect &r, const ItemStack &s, float alpha) const;
  void drawGlow(ImDrawList *dl, const Rect &r, const ItemStack &s, float alpha) const;
  // The stack picked up, at the mouse.
  void drawCarried(const HudLayout &layout, const ItemStack &s, glm::vec2 mouse) const;
  void drawCount(ImDrawList *dl, const Rect &r, uint16_t count, float alpha) const;
  // A labelled bar ("HP 14/20"), and the row of breath bubbles. `colour` is
  // an ImGui packed colour (ImU32).
  void drawBar(ImDrawList *dl, const Rect &r, const char *name, int value, int max,
               unsigned int colour,
               bool from_right = false) const;
  void drawBubbles(ImDrawList *dl, const Rect &strip, int breath) const;
};
