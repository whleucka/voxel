#pragma once

#include "physics/path.hpp"
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <random>
#include <span>
#include <vector>

struct Entity;
class World;

using Rng = std::mt19937;

// What a creature wants to do this tick. The store turns it into velocity.
struct Intent {
  glm::vec2 move_dir{0.0f}; // horizontal, normalised or zero
  bool jump = false;
  float rise = 0.0f;        // swimmers: vertical, -1..1
  float yaw = 0.0f;         // degrees; 0 faces -Z
  bool halt = false;        // stop dead rather than coast (on the ground)
  float speed = 1.0f;       // times the creature's walk speed
  bool attacking = false;   // aggressive animals: going for someone
  bool shoot = false;       // archers: aimed, and may loose an arrow
  glm::vec3 aim_at{0.0f};   // at this point
  // The PlayerId it's after and can get at: along a path, or in its sights.
  // 0: no one, or no way to them (a zombie in a sealed cave under a house).
  uint32_t hunting = 0;
};

// What a brain can see: the world, the Game's RNG and where the living
// players are (feet positions).
struct BrainContext {
  const World &world;
  Rng &rng;
  std::span<const glm::vec3> targets;
  std::span<const int> levels = {}; // theirs, alongside targets; empty: all fair game
  std::span<const uint32_t> ids = {}; // and who each is (PlayerId)
};

// Decides a creature's movement each tick. Pure decision-making: the store
// applies the result through the entity's PhysicsBody.
class Brain {
public:
  virtual ~Brain() = default;
  virtual Intent think(const Entity &self, const BrainContext &ctx) = 0;
};

struct WanderOptions {
  // Look before stepping: turn around rather than walk into water (unless
  // can_swim) or off a drop of more than kMaxSafeDrop blocks.
  bool cautious = false;
  bool can_swim = false;
  bool hop = false; // jump whenever on the ground while walking (bunnies)
};

// Walks in a random direction for a while, stands still for a while, and
// jumps when something is in the way.
class WanderBrain : public Brain {
public:
  static constexpr int kMaxSafeDrop = 2;
  // A hopper's leap carries it this far past its edge before it can steer
  // again, so it looks that far ahead.
  static constexpr float kHopReach = 1.7f;
  static constexpr float kFleeSpeed = 1.8f; // times the walk speed, while fleeing
  static constexpr float kHabitatLook = 3.0f; // how far ahead it checks it's still at home

  explicit WanderBrain(WanderOptions options = {}) : opts(options) {}
  Intent think(const Entity &self, const BrainContext &ctx) override;

private:
  WanderOptions opts;
  // `airborne`: mid-leap, only water and lava matter (a drop is just the fall).
  bool safeAhead(const Entity &self, const World &world, bool airborne = false) const;
  // Wild animals stay in the land they suit: false when the way ahead leaves
  // their biomes (and they're in them now). Chunks asked about are remembered.
  bool habitatAhead(const Entity &self);
  bool suits(const Entity &self, int cx, int cz);
  Intent flee(const Entity &self, const World &world);

  int timer_ms = 0;
  bool walking = false;
  glm::vec2 dir{0.0f};
  float yaw = 0.0f;
  struct ChunkSuit { int cx = 0, cz = 0; bool valid = false, ok = true; };
  std::array<ChunkSuit, 4> suit_cache{}; // the last few chunks it was asked about
  size_t suit_next = 0;
};

// Drifts through water in random 3D directions with pauses, and turns away
// from anything that isn't water so it never leaves it. Out of water it
// flops about until the store removes it.
class SwimBrain : public Brain {
public:
  Intent think(const Entity &self, const BrainContext &ctx) override;
  // Whether the whole body would still be in water after moving `dist`
  // along `dir` (normalised, x y z).
  static bool waterAhead(const Entity &self, const World &world, glm::vec3 dir, float dist);
  // Whether the body's middle is in water.
  static bool inWater(const Entity &self, const World &world);

private:
  int timer_ms = 0;
  bool swimming = false;
  glm::vec3 dir{0.0f};
  float yaw = 0.0f;
};

struct ChaseOptions {
  bool hop = false;  // bounce along while moving (Gloomlings)
  PathParams path;   // height_cells is taken from the creature's own height
  float sense_range = 24.0f; // players further off are ignored
};

// Hunts the nearest living player within kSenseRange along an A* path,
// re-planning every second or when the player moves away from the planned
// goal. With no one in range, or no way there, it wanders cautiously.
class ChaseBrain : public Brain {
public:
  static constexpr float kSenseRange = 24.0f;
  static constexpr int kReplanMs = 1000;
  static constexpr float kReplanMove = 2.0f;
  static constexpr float kWaypointReached = 0.3f; // horizontal, from the cell centre
  static constexpr float kTouching = 0.1f;        // gap to the player it stops at

  explicit ChaseBrain(ChaseOptions options = {});
  Intent think(const Entity &self, const BrainContext &ctx) override;
  bool chasing() const { return have_target; }
  bool hasPath() const { return have_target && have_path; }

private:
  ChaseOptions opts;
  WanderBrain wander;
  std::vector<glm::ivec3> path;
  size_t next = 0;
  bool have_target = false;
  uint32_t quarry = 0; // who it's after, where targets have ids
  bool have_path = false;
  glm::vec3 planned_for{0.0f};
  int replan_ms = 0;
};

// Skeletons: chases like anything else until a player is within shooting range
// and in plain sight, then stops to aim. After kAimMs of a clear view it may
// shoot (the Game paces the shots), and it backs away from anyone closer than
// kKeepAway.
class ArcherBrain : public ChaseBrain {
public:
  static constexpr float kShootRange = 18.0f;
  static constexpr float kKeepAway = 6.0f;
  static constexpr int kAimMs = 700;
  static constexpr float kEyeHeight = 1.5f; // above its feet
  static constexpr float kChest = 1.2f;     // where it aims, above a player's feet

  Intent think(const Entity &self, const BrainContext &ctx) override;

private:
  int aim_ms = 0;
};

// Wild animals that fight (AggressiveDef). It wanders like a grazer until a
// living player comes within `notice` (or kAngryRange, for a while after
// it's hit), then charges the nearest one along a path, a little faster
// than it walks, until they're past `give_up` (or kAngryRange). Fed, it
// leaves everyone be.
class WildBrain : public Brain {
public:
  static constexpr float kAngryRange = 32.0f;
  static constexpr float kChargeSpeed = 1.5f; // times the walk speed

  WildBrain(float notice, float give_up);
  Intent think(const Entity &self, const BrainContext &ctx) override;
  bool engaged() const { return engaged_; }

private:
  float notice, give_up;
  WanderBrain wander;
  ChaseBrain chase;
  bool engaged_ = false;
  uint32_t quarry = 0;
};

// Sharks: aggressive swimmers (AggressiveDef). It drifts like a fish until
// a player swimming (in the water, not in a boat or on the shore) comes
// within `notice`, or kAngryRange for a while after it's hit; then it
// swims straight at the nearest, up and down too, never out of the water,
// until they're past `give_up` or out of the water. Fed, it leaves
// everyone be.
class SharkBrain : public Brain {
public:
  static constexpr float kAngryRange = 32.0f;
  static constexpr float kChargeSpeed = 1.5f; // times its cruising speed
  static constexpr float kTurnSpeed = 240.0f; // degrees/s, at most, while charging
  static constexpr float kOverhead = 0.6f;    // blocks across: "right under them"

  SharkBrain(float notice, float give_up);
  Intent think(const Entity &self, const BrainContext &ctx) override;
  // Someone with their feet at `feet` is in the water.
  static bool swimming(const World &world, glm::vec3 feet);

private:
  float notice, give_up;
  SwimBrain swim;
  bool engaged = false;
  uint32_t quarry = 0;
};

// Mounts (horses). A wild one grazes like any animal (and runs when hit);
// a tamed one stands where it was left, turning its head now and then.
class MountBrain : public Brain {
public:
  MountBrain();
  Intent think(const Entity &self, const BrainContext &ctx) override;

private:
  WanderBrain wander;
};

// Villagers: potter about by their own door, walk back (round the house, if
// need be) once they've strayed, and stand and listen while someone talks.
class HomeBrain : public Brain {
public:
  static constexpr float kRange = 4.0f;   // from the doorstep before heading back
  static constexpr float kHomeAt = 1.5f; // and how close before pottering again

  HomeBrain();
  Intent think(const Entity &self, const BrainContext &ctx) override;

private:
  WanderBrain wander;
  ChaseBrain walk; // aimed at the doorstep alone
  bool going = false;
};

// Pets. A stray wanders cautiously. A pet that's sitting, or whose owner
// isn't here, stays put. Otherwise it walks over to its owner (`follow`)
// once they're more than kFollowFrom away, along a path, and stops within
// kStopAt. It counts how long it has gone without getting closer, so the
// Game can bring a stuck pet along.
class PetBrain : public Brain {
public:
  static constexpr float kFollowFrom = 3.0f;
  static constexpr float kStopAt = 2.0f;
  static constexpr float kProgress = 0.5f; // closer by this much resets the stuck timer

  PetBrain();
  Intent think(const Entity &self, const BrainContext &ctx) override;
  int stuckMs() const { return stuck_ms; }

private:
  WanderBrain wander;
  ChaseBrain walk; // aimed at the owner alone
  bool going = false;
  float best = 0.0f;
  int stuck_ms = 0;
};
