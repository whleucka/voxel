#include "doctest/doctest.h"
#include "ui/xp_view.hpp"

namespace {

// Draw-less frames at 60 fps.
double run(XpView &v, double from, double seconds) {
  double t = from;
  while (t < from + seconds) v.update(t += 1.0 / 60);
  return t;
}

} // namespace

TEST_CASE("xp view: the baseline shows at once, with no effects") {
  XpView v;
  v.set(xpCost(0) + 40);
  v.update(1.0);
  const XpBarState s = xpBarState(v.bar(), v.xp());
  CHECK(s.level == 1);
  CHECK(s.label == "LVL 1  XP 40/" + std::to_string(xpCost(1)));
  CHECK(v.popups().empty());
  CHECK_FALSE(v.levelUp().active);
}

TEST_CASE("xp view: the bar fills smoothly and ends exact") {
  XpView v;
  v.set(0);
  v.update(0.0);
  v.gained(60, 60, XpSource::Mining, 0.0);
  v.update(1.0 / 60);
  CHECK(xpBarState(v.bar(), v.xp()).fill > 0.0f);
  CHECK(xpBarState(v.bar(), v.xp()).fill < 0.5f);
  run(v, 0.02, 3.0);
  CHECK(xpBarState(v.bar(), v.xp()).label == "LVL 0  XP 60/100");
}

TEST_CASE("xp view: levelling runs the bar through full and wraps") {
  XpView v;
  v.set(90);
  v.update(0.0);
  v.gained(130, 40, XpSource::Fighting, 0.0);
  CHECK(v.levelUp().level == 1);
  bool full = false;
  for (double t = 0.0; t < 3.0; t += 1.0 / 60) {
    v.update(t);
    const XpBarState s = xpBarState(v.bar(), v.xp());
    if (s.level == 0 && s.fill == 1.0f) full = true;
  }
  CHECK(full);
  CHECK(xpBarState(v.bar(), v.xp()).label == "LVL 1  XP 30/175");
}

TEST_CASE("xp view: level-ups and new titles come from the totals") {
  XpView v;
  uint32_t to5 = 0;
  for (int l = 0; l < 5; ++l) to5 += xpCost(l);
  v.set(to5 - 1);
  v.gained(to5 - 1, 0, XpSource::Mining, 0.0);
  CHECK_FALSE(v.levelUp().active);
  v.gained(to5, 1, XpSource::Mining, 0.0);
  CHECK(v.levelUp().active);
  CHECK(v.levelUp().level == 5);
  CHECK(v.levelUp().new_title);
  // Another level while it's up keeps the title line.
  v.gained(to5 + xpCost(5), xpCost(5), XpSource::Journal, 0.5);
  CHECK(v.levelUp().level == 6);
  CHECK(v.levelUp().new_title);
  run(v, 1.0, XpView::kBannerSeconds + 0.1);
  CHECK_FALSE(v.levelUp().active);
}

TEST_CASE("xp view: without a baseline the old total is worked out") {
  XpView v;
  v.gained(105, 10, XpSource::Farming, 0.0);
  CHECK(v.levelUp().level == 1);
}

TEST_CASE("xp view: the top level reads MAX") {
  XpView v;
  v.set(10'000'000);
  CHECK(xpBarState(v.bar(), v.xp()).label == "LVL 20  MAX");
  CHECK(xpBarState(v.bar(), v.xp()).fill == 1.0f);
  v.gained(10'000'005, 5, XpSource::Mining, 0.0);
  CHECK_FALSE(v.levelUp().active);
}

TEST_CASE("xp view: quick repeats of one source merge into one pop-up") {
  XpView v;
  v.set(0);
  v.update(0.0);
  v.gained(5, 5, XpSource::Mining, 0.0);
  v.update(0.0);
  v.gained(8, 3, XpSource::Fishing, 0.2);
  v.gained(13, 5, XpSource::Mining, 0.5);
  v.update(0.5);
  REQUIRE(v.popups().size() == 2);
  CHECK(v.popups().back().source == XpSource::Mining);
  CHECK(v.popups().back().amount == 10);
  CHECK(v.popups().back().born == 0.0);
  CHECK(v.popups().back().at == 0.5);
  // Too late to merge: a fresh one.
  v.gained(18, 5, XpSource::Mining, 0.6 + XpView::kMergeSeconds);
  CHECK(v.popups().back().amount == 5);
  run(v, 2.0, XpView::kPopupSeconds + 0.1);
  CHECK(v.popups().empty());
}

TEST_CASE("xp view: what was earned unseen still plays when next drawn") {
  XpView v;
  v.set(95);
  v.update(0.0);
  v.gained(105, 10, XpSource::Crafting, 1.0);
  v.update(60.0);
  CHECK(v.popups().size() == 1);
  CHECK(v.levelUp().active);
  CHECK(v.levelUp().at == 60.0);
  v.reset();
  CHECK(v.xp() == 0);
  CHECK(v.popups().empty());
  CHECK_FALSE(v.levelUp().active);
}
