#pragma once

#include "entity/entity_type.hpp"
#include <glm/glm.hpp>

class World;

// How a ridden horse (or camel: any mount, MountDef) runs and jumps. Like
// a boat, the rider's client runs steerHorse() and reports where it got to;
// the Game checks each move with horseMoveAllowed(). Its position is its
// feet and its yaw an entity's (0 faces -Z), as for any entity.

// The horse's own MountDef numbers.
constexpr float kHorseGallop = 9.0f;      // blocks/s: well past sprinting
constexpr float kHorseJumpHeight = 1.6f;  // clears a fence
constexpr float kHorseSeatHeight = 1.42f; // the saddle's top, above its feet
constexpr float kHorseSeatBack = 0.1f;    // the saddle, behind its middle
// The camel's: slower, a smaller jump, two riders on its humps.
constexpr float kCamelGallop = 6.0f;
constexpr float kCamelJumpHeight = 1.1f;
constexpr float kCamelSeatHeight = 1.95f;
// Every mount's.
constexpr float kHorseReverse = 2.0f;     // backing up is slow
constexpr float kHorseSwim = 3.0f;        // in water it paddles
constexpr float kMountWaterline = 0.55f;  // floats with the water this far up it, of its height
constexpr float kMountFloatSpeed = 2.0f;  // blocks/s: rising (or settling) to the surface
constexpr float kMountFloatBand = 0.15f;  // how far its waterline may sit over the surface
constexpr float kMountHeaveExtra = 0.5f;  // a jump from the water goes this much higher
constexpr float kHorseAccel = 10.0f;      // full gallop in about a second
constexpr float kHorseDrag = 14.0f;       // pulls up quicker than it gets going
constexpr float kHorseTurnSpeed = 150.0f; // degrees/s, toward where the rider looks
// The Game refuses a reported move longer than this, or a rise higher.
constexpr float kHorseMaxStep = 4.0f;
constexpr float kHorseMaxRise = 3.0f;

struct HorseState {
  glm::vec3 position{0.0f};
  float yaw = 0.0f;
  float speed = 0.0f;     // along the facing; negative backs up
  float vertical = 0.0f;  // falling or jumping
  bool on_ground = false;
  EntityKind kind = EntityKind::Horse; // which mount: its MountDef
};

struct HorseInput {
  bool forward = false;
  bool back = false;
  bool jump = false;
  float look_yaw = 0.0f; // where the rider looks, as an entity yaw
};

// One step of riding. W gallops and turns toward the look, S slows and then
// backs up, and with neither it pulls up. Space jumps from the ground. It
// falls and walks up single blocks like any body. In deep water it floats
// up to its waterline and paddles (slowly), the rider dry on its back;
// Space there heaves it up, out onto a bank. In unloaded ground it holds
// still.
void steerHorse(HorseState &horse, const HorseInput &input, const World &world, float dt);

// How fast a mount whose feet are in water (not lava) moves up or down to
// float at its waterline, given how fast it's moving now. Ridden, steerHorse
// uses it; left alone in the water, the EntityStore does.
float mountFloat(EntityKind kind, glm::vec3 feet, float vertical, const World &world);

// Whether the Game takes a rider's report of the horse moving from `from` to
// `to`: a number, not too far, not rising too high, and not inside blocks.
bool horseMoveAllowed(const World &world, glm::vec3 from, glm::vec3 to,
                      EntityKind kind = EntityKind::Horse);

// Where a rider sits on a horse: in the saddle.
glm::vec3 saddlePosition(glm::vec3 horse, float yaw);
// Where the rider in `seat` sits on a mount of `kind`.
glm::vec3 mountSeat(EntityKind kind, glm::vec3 at, float yaw, int seat);
// Where a rider sits on whatever they ride: a boat's seat, or a saddle.
glm::vec3 riderSeat(EntityKind kind, glm::vec3 at, float yaw, int seat);
