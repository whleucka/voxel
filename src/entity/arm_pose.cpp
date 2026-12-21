#include "entity/arm_pose.hpp"
#include <algorithm>
#include <cmath>

namespace {
constexpr float kPi = 3.14159265358979f;
constexpr float kReady = 0.70f; // the arm held forward, ready, with something in the hand
} // namespace

namespace {

float smooth(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

// How far past its rest the arm goes through a swing 0..1: up high for the
// wind-up, down in a fast chop, then easing back.
float chop(float a) {
  constexpr float kWindUp = 0.30f, kStrike = 0.55f;
  constexpr float kHigh = 2.0f, kLow = 0.35f;
  if (a < kWindUp) return kHigh * smooth(a / kWindUp);
  if (a < kStrike) {
    const float t = (a - kWindUp) / (kStrike - kWindUp);
    return kHigh + (kLow - kHigh) * t * t; // speeding up into the blow
  }
  return kLow * (1.0f - smooth((a - kStrike) / (1.0f - kStrike)));
}

} // namespace

float rightArmRaise(float walk, bool holding, float swing) {
  const float rest = holding ? walk * 0.5f + kReady : walk;
  return swing > 0.0f ? rest + chop(std::clamp(swing, 0.0f, 1.0f)) : rest;
}

float headTilt(float pitch_degrees) {
  return std::clamp(pitch_degrees, -70.0f, 70.0f) * kPi / 180.0f;
}

void SwingTracker::see(uint8_t counter, double now) {
  if (!seen_) {
    seen_ = true;
    last_ = counter;
    return;
  }
  if (counter != last_) {
    last_ = counter;
    start_ = now;
  }
}

float SwingTracker::progress(double now) const {
  const double t = (now - start_) / kSwingSeconds;
  return t > 0.0 && t < 1.0 ? static_cast<float>(t) : 0.0f;
}
