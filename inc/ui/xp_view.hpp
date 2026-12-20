#pragma once

#include "progress/progress.hpp"
#include "ui/hud_layout.hpp"
#include <cstdint>
#include <string>
#include <vector>

// The level display: the XP bar above the hotbar, the floating "+6 XP
// Mining" pop-ups and the level-up celebration. Everything is drawn on the
// background draw list, so it takes no input and menus stay on top.

// Where the bar stands, in levels: 3.5 is halfway through level 3. It chases
// the real value and stops for a moment at full on the way into each level.
struct XpBarAnim {
  double pos = 0.0;
  double hold = 0.0; // seconds left showing a just-filled bar

  void snap(uint32_t xp);
  void step(uint32_t xp, double dt);
};

// What the bar shows at that moment.
struct XpBarState {
  int level = 0;
  float fill = 0.0f; // 0..1
  std::string label; // "LVL 3  XP 120/280", or "LVL 20  MAX"
};
XpBarState xpBarState(const XpBarAnim &anim, uint32_t xp);

struct XpPopup {
  XpSource source = XpSource::Mining;
  uint32_t amount = 0;
  double born = 0.0; // first put on screen
  double at = 0.0;   // latest gain: restarts the pop and the fade
  bool shown = false;
};

struct XpLevelUp {
  int level = 0;
  bool new_title = false;
  double at = 0.0;
  bool shown = false;
  bool active = false;
};

class XpView {
public:
  static constexpr double kPopupSeconds = 2.0;
  static constexpr double kMergeSeconds = 1.2;
  static constexpr int kMaxPopups = 5;
  static constexpr double kBannerSeconds = 4.0;
  static constexpr double kFlashSeconds = 0.4;

  void reset();          // new game session
  void set(uint32_t xp); // baseline on joining: no effects
  // XP went up to `xp_total`.
  void gained(uint32_t xp_total, uint32_t amount, XpSource source, double now);
  void draw(const HudLayout &layout, double now);

  // Advances the animations; draw() calls it. Effects that happened while
  // nothing was drawn (crafting in the inventory) start here.
  void update(double now);

  uint32_t xp() const { return total; }
  const XpBarAnim &bar() const { return anim; }
  const std::vector<XpPopup> &popups() const { return pops; } // oldest first
  const XpLevelUp &levelUp() const { return banner; }

private:
  uint32_t total = 0;
  bool known = false; // a baseline has arrived
  XpBarAnim anim;
  std::vector<XpPopup> pops;
  XpLevelUp banner;
  double flash_since = -100.0;
  bool flash_pending = false;
  double last_update = -1.0;
};
