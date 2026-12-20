#include "ui/combat_text.hpp"
#include <algorithm>

std::string_view combatLabel(CombatWord w) {
  switch (w) {
  case CombatWord::Miss: return "Miss";
  case CombatWord::Crit: return "Crit!";
  case CombatWord::Blocked: return "Blocked";
  case CombatWord::Missed: return "Missed";
  case CombatWord::Ouch: return "Ouch!";
  }
  return "";
}

uint32_t combatColour(CombatWord w) {
  switch (w) {
  case CombatWord::Crit: return 0xffd23c;
  case CombatWord::Blocked: return 0x9fc8ff;
  case CombatWord::Ouch: return 0xff5a4a;
  case CombatWord::Miss:
  case CombatWord::Missed: return 0xc8c8c8;
  }
  return 0xffffff;
}

void CombatTextView::add(const CombatText &t, PlayerId me, glm::vec3 eye, double now) {
  const bool mine = me != 0 && t.player == me;
  if (!mine && glm::distance(t.position, eye) > kRange) return;
  if (words_.size() >= kMost) words_.erase(words_.begin()); // the oldest makes room
  words_.push_back({t.word, t.position, mine, now});
}

void CombatTextView::prune(double now) {
  std::erase_if(words_, [&](const FloatingWord &w) { return now - w.born >= kLife; });
}
