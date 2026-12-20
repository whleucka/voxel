#include "vitals/vitals.hpp"
#include <algorithm>
#include <cmath>

// ─── Vitals ────────────────────────────────────────────────────────────

void Vitals::tick(int dt_ms, const Activity &a, bool needs_food) {
  if (dead() || dt_ms <= 0) return;

  // Stamina: sprinting drains it; after a short rest it recovers.
  if (a.sprinting && !a.fly) {
    stamina_rest = 0;
    stamina_acc += dt_ms;
    while (stamina_acc >= kSprintDrainMs && stamina_ > 0) {
      stamina_acc -= kSprintDrainMs;
      --stamina_;
    }
    if (stamina_ == 0) {
      exhausted = true;
      stamina_acc = 0;
    }
  } else {
    if (stamina_rest < kStaminaRestMs) {
      stamina_rest += dt_ms;
      stamina_acc = 0;
    } else {
      stamina_acc += dt_ms;
      while (stamina_acc >= kStaminaRegenMs && stamina_ < max_) {
        stamina_acc -= kStaminaRegenMs;
        ++stamina_;
      }
      if (stamina_ == max_) stamina_acc = 0;
    }
  }
  if (exhausted && stamina_ >= max_ * kSprintResumePercent / 100) exhausted = false;

  // Breath: drains with eyes underwater, then drowning hurts every second.
  if (a.eyes_underwater) {
    if (breath_ > 0) {
      breath_acc += dt_ms;
      const int drain_ms = kBreathDrainMs * breath_percent_ / 100;
      while (breath_acc >= drain_ms && breath_ > 0) {
        breath_acc -= drain_ms;
        --breath_;
      }
      if (breath_ == 0) breath_acc = drown_acc = 0;
    } else {
      drown_acc += dt_ms;
      while (drown_acc >= kDrownIntervalMs && !dead()) {
        drown_acc -= kDrownIntervalMs;
        damage(kDrownDamage);
      }
    }
  } else {
    drown_acc = 0;
    breath_acc += dt_ms;
    while (breath_acc >= kBreathRefillMs && breath_ < kBreathMax) {
      breath_acc -= kBreathRefillMs;
      ++breath_;
    }
    if (breath_ == kBreathMax) breath_acc = 0;
  }
  if (dead()) return;

  // Health: regenerates once a while has passed without damage, and (when
  // food is needed) only while well fed.
  bool can_regen = !needs_food || fed_ms > 0;
  fed_ms = std::max(0, fed_ms - dt_ms);
  if (since_damage < kRegenDelayMs) {
    since_damage += dt_ms;
  } else if (!can_regen) {
    regen_acc = 0;
  } else if (health_ < max_) {
    regen_acc += dt_ms;
    while (regen_acc >= kRegenMs && health_ < max_) {
      regen_acc -= kRegenMs;
      ++health_;
    }
  }
}

void Vitals::damage(int amount) {
  if (dead() || amount <= 0) return;
  health_ = std::max(0, health_ - amount);
  since_damage = 0;
  regen_acc = 0;
}

void Vitals::heal(int amount) {
  if (dead() || amount <= 0) return;
  health_ = std::min(max_, health_ + amount);
}

void Vitals::feed(int food_points) {
  if (dead() || food_points <= 0) return;
  fed_ms = std::min(kMaxFedMs, fed_ms + food_points * kFedPerPointMs);
}

void Vitals::setLevel(int level) {
  max_ = maxFor(level);
  health_ = std::min(health_, max_);
  stamina_ = std::min(stamina_, max_);
}

void Vitals::levelUp(int level) {
  setLevel(level);
  if (dead()) return;
  health_ = stamina_ = max_;
  exhausted = false;
}

void Vitals::setHealth(int hp) { health_ = std::clamp(hp, 0, max_); }

void Vitals::reset() {
  const int max = max_, breath_percent = breath_percent_;
  *this = Vitals{};
  breath_percent_ = breath_percent;
  max_ = health_ = stamina_ = max;
}

// ─── FallTracker ───────────────────────────────────────────────────────

int FallTracker::update(float y, bool on_ground, bool in_water, bool fly) {
  if (fly || in_water) {
    airborne = false;
    have_ground = true;
    ground_y = y;
    return 0;
  }
  if (!on_ground) {
    if (!airborne) {
      airborne = true;
      peak = have_ground ? std::max(ground_y, y) : y;
    } else {
      peak = std::max(peak, y);
    }
    return 0;
  }

  int dmg = 0;
  if (airborne) {
    float fall = peak - y;
    // A hair of slack so an exact 4-block drop counts as 4, not 3.9999.
    dmg = std::max(0, static_cast<int>(std::floor(fall - kSafeFall + 1e-3f)));
  }
  airborne = false;
  have_ground = true;
  ground_y = y;
  return dmg;
}
