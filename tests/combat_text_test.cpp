#include "doctest/doctest.h"
#include "ui/combat_text.hpp"

TEST_CASE("combat text: every word has a label") {
  for (int w = 0; w <= static_cast<int>(kLastCombatWord); ++w)
    CHECK_FALSE(combatLabel(static_cast<CombatWord>(w)).empty());
}

TEST_CASE("combat text: yours always shows, others only close by, and all fade") {
  CombatTextView view;
  const glm::vec3 eye(0.0f);
  view.add({CombatWord::Blocked, {100.0f, 0.0f, 0.0f}, 3}, 3, eye, 0.0); // yours, far
  view.add({CombatWord::Crit, {5.0f, 0.0f, 0.0f}, 0}, 3, eye, 0.0);      // close
  view.add({CombatWord::Miss, {100.0f, 0.0f, 0.0f}, 0}, 3, eye, 0.0);    // far: dropped
  view.add({CombatWord::Ouch, {100.0f, 0.0f, 0.0f}, 9}, 3, eye, 0.0);    // someone else's
  REQUIRE(view.words().size() == 2);
  CHECK(view.words()[0].mine);
  CHECK_FALSE(view.words()[1].mine);
  CHECK(CombatTextView::age(view.words()[0], CombatTextView::kLife / 2) == doctest::Approx(0.5));
  view.prune(CombatTextView::kLife / 2);
  CHECK(view.words().size() == 2);
  view.prune(CombatTextView::kLife);
  CHECK(view.words().empty());
}

TEST_CASE("combat text: a crowd keeps only the newest") {
  CombatTextView view;
  for (int i = 0; i < 40; ++i) view.add({CombatWord::Miss, {}, 0}, 1, {}, i * 0.01);
  CHECK(view.words().size() == CombatTextView::kMost);
  CHECK(view.words().back().born == doctest::Approx(0.39));
}

#include "audio/effects.hpp"

TEST_CASE("combat text: each word has its sound, in your ears when it's about you") {
  CueSounds sounds(1);
  const glm::vec3 ear(0.0f), near(3.0f, 0.0f, 0.0f), far(100.0f, 0.0f, 0.0f);
  auto blocked = sounds.word(CombatWord::Blocked, far, true, ear);
  REQUIRE(blocked);
  CHECK(blocked->effect == Effect::ArmorBlock);
  CHECK_FALSE(blocked->positional);
  auto crit = sounds.word(CombatWord::Crit, near, false, ear);
  REQUIRE(crit);
  CHECK(crit->effect == Effect::CritHit);
  CHECK(crit->positional);
  CHECK(sounds.word(CombatWord::Miss, near, false, ear)->effect == Effect::Whoosh);
  CHECK(sounds.word(CombatWord::Missed, near, true, ear)->effect == Effect::Whoosh);
  CHECK_FALSE(sounds.word(CombatWord::Miss, far, false, ear));
}
