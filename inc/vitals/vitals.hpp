#pragma once

#include <cstdint>

// What the player was doing during a tick, as reported by their client.
struct Activity {
  bool sprinting = false;
  bool eyes_underwater = false;
  bool fly = false;
};

// Health, stamina and breath for one player. HP and SP have a maximum that
// grows with their level; breath is always out of kBreathMax. Pure logic driven by the Game's tick. Rates are integer "milliseconds per
// point" accumulated from whole-millisecond ticks, so values change at exact,
// testable times.
class Vitals {
public:
  static constexpr int kBreathMax = 20;
  // HP for each point of harm or healing the world deals in (a block fallen,
  // a food point, a creature's hit).
  static constexpr int kHpScale = 5;
  // The most HP, and SP, at a level: 60 at the start, 5 more each level.
  static constexpr int maxFor(int level) { return 60 + 5 * level; }

  // Stamina
  static constexpr int kSprintDrainMs = 100;   // 10 SP / s while sprinting
  static constexpr int kStaminaRestMs = 1000;  // pause before recovering
  static constexpr int kStaminaRegenMs = 50;   // 20 SP / s
  static constexpr int kSprintResumePercent = 30; // exhausted until back to this
  // Breath
  static constexpr int kBreathDrainMs = 500;   // 2 points / s: 10 s underwater
  static constexpr int kBreathRefillMs = 100;  // 10 points / s
  static constexpr int kDrownIntervalMs = 1000;
  static constexpr int kDrownDamage = 2 * kHpScale; // a second
  // Health
  static constexpr int kRegenDelayMs = 4000;   // since the last damage
  static constexpr int kRegenMs = 400;         // 2.5 HP / s
  // Well fed: eating gives this much per food point, up to the cap.
  static constexpr int kFedPerPointMs = 45 * 1000;
  static constexpr int kMaxFedMs = 10 * 60 * 1000;

  int health() const { return health_; }
  int maxHealth() const { return max_; }
  int maxStamina() const { return max_; }
  int stamina() const { return stamina_; }
  int breath() const { return breath_; }
  bool dead() const { return health_ <= 0; }
  bool canSprint() const { return !exhausted && stamina_ > 0; }
  int fedMs() const { return fed_ms; }
  bool wellFed() const { return fed_ms > 0; }

  // needs_food: health only regenerates while well fed (Normal and Hard).
  void tick(int dt_ms, const Activity &a, bool needs_food = false);
  void damage(int amount); // resets the regen delay; ignored once dead
  void heal(int amount);   // HP, up to maxHealth(); ignored once dead
  // Sets the maximums for a level, keeping what they have (no more than the
  // new maximum).
  void setLevel(int level);
  void levelUp(int level); // setLevel, and full HP and SP as a reward
  // How long a breath lasts, as a percentage of the usual.
  void setBreathPercent(int percent) { breath_percent_ = percent; }
  void setHealth(int hp);  // from a save; clamped, and 0 is dead
  void feed(int food_points); // adds well-fed time, up to kMaxFedMs
  void reset();            // full everything (respawn), at the same level

private:
  int max_ = maxFor(0);
  int breath_percent_ = 100;
  int health_ = maxFor(0);
  int stamina_ = maxFor(0);
  int breath_ = kBreathMax;
  bool exhausted = false;

  int stamina_acc = 0;  // ms toward the next stamina change
  int stamina_rest = 0; // ms since sprinting stopped
  int breath_acc = 0;
  int drown_acc = 0;
  int since_damage = kRegenDelayMs;
  int regen_acc = 0;
  int fed_ms = 0;       // well-fed time left
};

// Fall damage from the client's reported positions: the drop from the highest
// point of an airborne stretch (or the ground it left) to where it lands.
class FallTracker {
public:
  static constexpr float kSafeFall = 3.0f; // blocks

  // Feed every reported position. Returns the damage on landing, else 0.
  // Water and fly mode are safe and restart the measurement.
  int update(float y, bool on_ground, bool in_water, bool fly);
  void reset() { airborne = false; have_ground = false; }

private:
  bool airborne = false;
  bool have_ground = false;
  float peak = 0.0f;     // highest point since leaving the ground
  float ground_y = 0.0f; // last height stood on (or swum/flown at)
};
