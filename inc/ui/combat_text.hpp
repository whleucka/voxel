#pragma once

#include "sim/protocol.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <string_view>
#include <vector>

// The words a fight floats up: "Miss", "Crit!", "Blocked"... They rise and
// fade over kLife seconds. Those about you (a blow at you) show under the
// crosshair, since your own head is out of sight.

struct FloatingWord {
  CombatWord word = CombatWord::Miss;
  glm::vec3 position{0.0f};
  bool mine = false; // about the one watching
  double born = 0.0;
};

std::string_view combatLabel(CombatWord w);
// RGB: gold for crits, steel for blocks, grey for misses, red for blows at you.
uint32_t combatColour(CombatWord w);

class CombatTextView {
public:
  static constexpr double kLife = 0.9;   // seconds
  static constexpr float kRise = 0.6f;   // blocks over its life
  static constexpr float kRange = 24.0f; // further off, it isn't shown
  static constexpr std::size_t kMost = 16;

  // Keeps it if it's yours or close enough to `eye` to read.
  void add(const CombatText &t, PlayerId me, glm::vec3 eye, double now);
  void prune(double now);
  const std::vector<FloatingWord> &words() const { return words_; }

  // 0 when born, 1 when gone.
  static float age(const FloatingWord &w, double now) {
    return static_cast<float>(glm::clamp((now - w.born) / kLife, 0.0, 1.0));
  }

private:
  std::vector<FloatingWord> words_;
};
