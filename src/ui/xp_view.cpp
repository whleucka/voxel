#include "ui/xp_view.hpp"
#include "imgui/imgui.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

// ─── Logic ─────────────────────────────────────────────────────────────

namespace {

double barTarget(uint32_t xp) {
  const LevelProgress p = levelProgress(xp);
  if (p.need == 0) return kMaxLevel;
  return p.level + static_cast<double>(p.into) / p.need;
}

constexpr double kFullHold = 0.18; // seconds the full bar stays up

} // namespace

void XpBarAnim::snap(uint32_t xp) {
  pos = barTarget(xp);
  hold = 0.0;
}

void XpBarAnim::step(uint32_t xp, double dt) {
  const double target = barTarget(xp);
  if (target < pos) {
    snap(xp);
    return;
  }
  if (hold > 0.0) {
    hold = std::max(0.0, hold - dt);
    return;
  }
  const double left = target - pos;
  if (left <= 0.0 || dt <= 0.0) return;
  // Ease in, with a floor so the last bit doesn't crawl.
  const double move = std::min(left, std::max(left * (1.0 - std::exp(-5.0 * dt)), 0.25 * dt));
  const double boundary = std::floor(pos) + 1.0;
  if (pos + move >= boundary) { // stop at full before starting the next level
    pos = boundary;
    hold = kFullHold;
  } else {
    pos += move;
  }
}

XpBarState xpBarState(const XpBarAnim &anim, uint32_t xp) {
  XpBarState s;
  const bool filled = anim.hold > 0.0; // a full bar for the level just done
  s.level = static_cast<int>(anim.pos) - (filled ? 1 : 0);
  s.level = std::clamp(s.level, 0, kMaxLevel);
  if (s.level >= kMaxLevel) {
    s.fill = 1.0f;
    s.label = "LVL " + std::to_string(kMaxLevel) + "  MAX";
    return s;
  }
  s.fill = std::clamp(static_cast<float>(anim.pos - s.level), 0.0f, 1.0f);
  const uint32_t need = xpCost(s.level);
  const LevelProgress real = levelProgress(xp);
  uint32_t into = static_cast<uint32_t>(std::lround(s.fill * need));
  if (!filled && real.level == s.level && anim.pos >= barTarget(xp)) into = real.into;
  s.label = "LVL " + std::to_string(s.level) + "  XP " + std::to_string(into) + "/" +
            std::to_string(need);
  return s;
}

void XpView::reset() { *this = XpView{}; }

void XpView::set(uint32_t xp) {
  total = xp;
  known = true;
  anim.snap(xp);
}

void XpView::gained(uint32_t xp_total, uint32_t amount, XpSource source, double now) {
  if (!known) set(xp_total >= amount ? xp_total - amount : 0);
  if (xp_total < total) {
    set(xp_total);
    return;
  }
  const int before = levelFor(total), after = levelFor(xp_total);
  total = xp_total;

  if (after > before) {
    const bool title = levelTitle(after) != levelTitle(before);
    // One already up keeps its new-title line.
    const bool running = banner.active && (!banner.shown || now - banner.at < kBannerSeconds);
    banner = {after, title || (running && banner.new_title), now, false, true};
  }
  if (amount == 0) return;
  flash_pending = true;

  auto same = std::find_if(pops.begin(), pops.end(), [&](const XpPopup &p) {
    return p.source == source && (!p.shown || now - p.at <= kMergeSeconds);
  });
  if (same != pops.end()) {
    XpPopup merged = *same;
    merged.amount += amount;
    merged.at = now;
    pops.erase(same);
    pops.push_back(merged); // the newest goes to the front
  } else {
    pops.push_back({source, amount, now, now, false});
    if (static_cast<int>(pops.size()) > kMaxPopups) pops.erase(pops.begin());
  }
}

void XpView::update(double now) {
  const double dt = last_update < 0.0 ? 0.0 : std::clamp(now - last_update, 0.0, 0.1);
  last_update = now;
  anim.step(total, dt);

  if (flash_pending) {
    flash_since = now;
    flash_pending = false;
  }
  for (XpPopup &p : pops)
    if (!p.shown) {
      p.shown = true;
      p.born = p.at = now;
    }
  std::erase_if(pops, [&](const XpPopup &p) { return now - p.at >= kPopupSeconds; });
  if (banner.active) {
    if (!banner.shown) {
      banner.shown = true;
      banner.at = now;
    }
    if (now - banner.at >= kBannerSeconds) banner.active = false;
  }
}

// ─── Drawing ───────────────────────────────────────────────────────────

namespace {

ImU32 rgba(int r, int g, int b, float a) {
  return IM_COL32(r, g, b, static_cast<int>(std::clamp(a, 0.0f, 1.0f) * 255));
}

ImVec2 textSize(float size, const char *text) {
  return ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
}

// As the HUD's: a 1px drop shadow.
void shadowText(ImDrawList *dl, float size, ImVec2 pos, ImU32 col, float alpha, const char *text) {
  dl->AddText(nullptr, size, ImVec2(pos.x + 1, pos.y + 1), rgba(0, 0, 0, alpha * 0.8f), text);
  dl->AddText(nullptr, size, pos, col, text);
}

// Big blocky lettering: a thick black edge and a drop below, centred on c.
void chunkyText(ImDrawList *dl, float size, ImVec2 c, ImU32 col, float alpha, const char *text) {
  // In steps, so an animating size doesn't bake a new font every frame.
  size = std::max(8.0f, std::round(size / 4.0f) * 4.0f);
  const ImVec2 ext = textSize(size, text);
  const ImVec2 at(std::round(c.x - ext.x * 0.5f), std::round(c.y - ext.y * 0.5f));
  const float e = std::max(1.0f, std::round(size / 14.0f));
  const ImU32 edge = rgba(40, 20, 0, alpha * alpha);
  dl->AddText(nullptr, size, ImVec2(at.x, at.y + e * 2.5f), rgba(0, 0, 0, alpha * 0.5f), text);
  for (int dx = -1; dx <= 1; ++dx)
    for (int dy = -1; dy <= 1; ++dy)
      if (dx || dy) dl->AddText(nullptr, size, ImVec2(at.x + dx * e, at.y + dy * e), edge, text);
  dl->AddText(nullptr, size, at, col, text);
}

// A fixed scatter, 0..1, so particles need no state.
float noise(int i, int k) {
  const float v = std::sin(i * 127.1f + k * 311.7f) * 43758.547f;
  return v - std::floor(v);
}

// Overshoots 1 a little and settles.
float easeOutBack(float t) {
  t = std::clamp(t, 0.0f, 1.0f) - 1.0f;
  return 1.0f + t * t * (2.7f * t + 1.7f);
}

void drawBar(ImDrawList *dl, const Rect &r, const XpBarState &s, float flash, bool filling,
             float glow) {
  const float out = 1.0f + std::round(std::max(flash, glow) * 2.0f);
  if (flash > 0 || glow > 0)
    dl->AddRectFilled(ImVec2(r.x - out - 2, r.y - out - 2),
                      ImVec2(r.right() + out + 2, r.bottom() + out + 2),
                      rgba(255, 215, 90, std::max(flash * 0.55f, glow * 0.8f)));
  dl->AddRectFilled(ImVec2(r.x - 1, r.y - 1), ImVec2(r.right() + 1, r.bottom() + 1),
                    IM_COL32(0, 0, 0, 200));
  dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), IM_COL32(60, 60, 60, 230));
  const float fill = std::round(r.w * s.fill);
  const float light = std::max(flash, glow);
  const auto mix = [light](int from, int to) {
    return static_cast<int>(from + (to - from) * light);
  };
  dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.x + fill, r.bottom()),
                    IM_COL32(mix(140, 225), mix(65, 170), mix(200, 255), 255));
  // A bright leading edge while it runs.
  if (filling && fill > 0)
    dl->AddRectFilled(ImVec2(r.x + std::max(0.0f, fill - 3), r.y), ImVec2(r.x + fill, r.bottom()),
                      IM_COL32(255, 245, 210, 255));
  const float size = std::round(r.h * 1.05f);
  const ImVec2 ext = textSize(size, s.label.c_str());
  shadowText(dl, size, ImVec2(std::round(r.center().x - ext.x * 0.5f), r.y + (r.h - size) * 0.5f),
             rgba(255, 255, 255, 1.0f), 1.0f, s.label.c_str());
}

// Newest nearest the crosshair's right, older ones above it, all drifting up.
void drawPopups(ImDrawList *dl, const std::vector<XpPopup> &pops, ImVec2 d, double now) {
  const float base = std::max(14.0f, d.y * 0.026f);
  const int n = static_cast<int>(pops.size());
  for (int i = 0; i < n; ++i) {
    const XpPopup &p = pops[n - 1 - i];
    const float age = static_cast<float>(now - p.at);
    const float alpha =
        std::clamp((static_cast<float>(XpView::kPopupSeconds) - age) / 0.5f, 0.0f, 1.0f);
    const float pop = 1.0f + 0.6f * std::max(0.0f, 1.0f - age / 0.2f);
    // Big merged totals read a little bigger.
    const float weight = 1.0f + std::min(0.3f, p.amount / 300.0f);
    const float size = std::round(base * pop * weight / 4.0f) * 4.0f; // few font sizes
    const float rise = std::min(1.0f, static_cast<float>(now - p.born) / 1.0f);
    const float x = d.x * 0.5f + d.y * 0.055f;
    const float y = d.y * 0.515f - i * base * 1.25f - rise * (2.0f - rise) * base - size * 0.5f;
    const std::string amount = "+" + std::to_string(p.amount) + " XP";
    const std::string source(xpSourceName(p.source));
    shadowText(dl, size, ImVec2(x, y), rgba(255, 220, 80, alpha), alpha, amount.c_str());
    shadowText(dl, size, ImVec2(x + textSize(size, amount.c_str()).x + size * 0.45f, y),
               rgba(235, 215, 255, alpha), alpha, source.c_str());
  }
}

// The celebration: golden edges, turning rays, a ring, a burst of blocks and
// the words. Nothing of it reaches down to the XP bar.
void drawLevelUp(ImDrawList *dl, const HudLayout &layout, const XpLevelUp &up, ImVec2 d,
                 double now) {
  const float t = static_cast<float>(now - up.at);
  const float alpha =
      std::clamp((static_cast<float>(XpView::kBannerSeconds) - t) / 0.8f, 0.0f, 1.0f);
  const float floor_y = layout.xpBar().y - layout.gap() * 2;
  const ImVec2 c(std::round(d.x * 0.5f), std::round(d.y * 0.25f));

  // Edge glow on the top and sides (the bottom is the hotbar's).
  const float e = std::min(std::min(d.x, d.y) * 0.14f, layout.hotbarSlot(0).x);
  const float pulse = 0.8f + 0.2f * std::sin(t * 7.0f);
  const float a = 0.6f * pulse * std::clamp(t / 0.15f, 0.0f, 1.0f) *
                  std::clamp(1.0f - t / 2.8f, 0.0f, 1.0f);
  const ImU32 gold = rgba(255, 195, 50, a), clear = rgba(255, 195, 50, 0.0f);
  dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(d.x, e), gold, gold, clear, clear);
  dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(e, d.y), gold, clear, clear, gold);
  dl->AddRectFilledMultiColor(ImVec2(d.x - e, 0), d, clear, gold, gold, clear);

  // Rays.
  const float reach = std::min(d.y * 0.28f, floor_y - c.y) * easeOutBack(t / 0.5f);
  constexpr int kRays = 14;
  for (int i = 0; i < kRays; ++i) {
    const float angle = i * 6.2831855f / kRays + t * 0.35f;
    const float len = reach * (i % 2 ? 0.75f : 1.0f);
    const float half = 0.09f;
    dl->AddTriangleFilled(
        c, ImVec2(c.x + std::cos(angle - half) * len, c.y + std::sin(angle - half) * len),
        ImVec2(c.x + std::cos(angle + half) * len, c.y + std::sin(angle + half) * len),
        rgba(255, 210, 80, 0.22f * alpha));
  }

  // A shock ring.
  if (t < 0.6f) {
    const float k = t / 0.6f;
    dl->AddCircle(c, std::min(d.y * 0.4f, floor_y - c.y) * (1.0f - (1.0f - k) * (1.0f - k)),
                  rgba(255, 240, 180, 1.0f - k), 64, d.y * 0.012f * (1.0f - k) + 1.0f);
  }

  // Two bursts of little blocks, thrown out and falling.
  constexpr int kParticles = 60;
  constexpr float kLife = 1.7f;
  for (int burst = 0; burst < 2; ++burst) {
    const float age = t - burst * 0.55f;
    if (age < 0.0f || age > kLife) continue;
    const float fade = std::clamp((kLife - age) / 0.6f, 0.0f, 1.0f);
    for (int i = 0; i < kParticles; ++i) {
      const int id = i + burst * kParticles;
      const float angle = noise(id, 1) * 6.2831855f;
      const float speed = d.y * (0.15f + 0.4f * noise(id, 2));
      const float out = speed * (1.0f - std::exp(-2.5f * age)) / 2.5f * 1.8f;
      const float x = c.x + std::cos(angle) * out * 1.4f;
      const float y = c.y + std::sin(angle) * out + d.y * 0.11f * age * age;
      const float s = std::round(d.y * (0.004f + 0.006f * noise(id, 3)));
      if (y + s + 1 >= floor_y) continue;
      const ImU32 col = i % 3 == 0   ? rgba(255, 255, 220, fade)
                        : i % 3 == 1 ? rgba(255, 200, 40, fade)
                                     : rgba(185, 110, 240, fade);
      dl->AddRectFilled(ImVec2(x - s - 1, y - s - 1), ImVec2(x + s + 1, y + s + 1),
                        rgba(0, 0, 0, fade * 0.6f));
      dl->AddRectFilled(ImVec2(x - s, y - s), ImVec2(x + s, y + s), col);
    }
  }

  // The words: slammed in, then the lines under them.
  const float big = d.y * 0.095f;
  const float slam = 2.2f - 1.2f * easeOutBack(t / 0.35f);
  const float shine = 0.5f + 0.5f * std::sin(t * 6.0f);
  chunkyText(dl, big * slam, c,
             rgba(255, 205 + static_cast<int>(40 * shine), 50 + static_cast<int>(110 * shine), alpha),
             alpha, "LEVEL UP!");
  if (t > 0.3f) {
    const float in = std::clamp((t - 0.3f) / 0.3f, 0.0f, 1.0f);
    const std::string level = "Level " + std::to_string(up.level);
    chunkyText(dl, big * 0.55f * (0.6f + 0.4f * easeOutBack(in)), ImVec2(c.x, c.y + big * 0.85f),
               rgba(255, 255, 255, alpha * in), alpha * in, level.c_str());
  }
  if (up.new_title && t > 0.8f) {
    const float in = std::clamp((t - 0.8f) / 0.3f, 0.0f, 1.0f);
    const std::string title = "New title: " + std::string(levelTitle(up.level));
    chunkyText(dl, big * 0.42f * (0.6f + 0.4f * easeOutBack(in)), ImVec2(c.x, c.y + big * 1.5f),
               rgba(210, 160, 255, alpha * in), alpha * in, title.c_str());
  }
}

} // namespace

void XpView::draw(const HudLayout &layout, double now) {
  update(now);
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  const ImVec2 d = ImGui::GetIO().DisplaySize;

  if (banner.active) drawLevelUp(dl, layout, banner, d, now);

  const float flash = static_cast<float>(
      std::clamp(1.0 - (now - flash_since) / kFlashSeconds, 0.0, 1.0));
  float glow = 0.0f; // the bar throbs while the banner is up
  if (banner.active)
    glow = static_cast<float>(std::max(0.0, 1.0 - (now - banner.at) / 1.5) *
                              (0.7 + 0.3 * std::sin((now - banner.at) * 14.0)));
  drawBar(dl, layout.xpBar(), xpBarState(anim, total), flash,
          anim.hold <= 0.0 && anim.pos < barTarget(total), glow);
  drawPopups(dl, pops, d, now);
}
