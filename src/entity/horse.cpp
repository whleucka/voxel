#include "entity/horse.hpp"
#include "entity/boat.hpp"
#include "physics/physics_body.hpp"
#include "world/world.hpp"
#include <algorithm>
#include <cmath>

namespace {

bool loaded(const World &world, glm::vec3 p) {
  int cx = static_cast<int>(std::floor(p.x / kChunkWidth));
  int cz = static_cast<int>(std::floor(p.z / kChunkDepth));
  return world.hasChunk(cx, cz);
}

float turnToward(float from, float to, float step) {
  float d = std::fmod(to - from + 540.0f, 360.0f) - 180.0f;
  return std::fmod(from + std::clamp(d, -step, step) + 360.0f, 360.0f);
}

float approach(float v, float target, float step) {
  return v < target ? std::min(target, v + step) : std::max(target, v - step);
}

PhysicsBody bodyAt(glm::vec3 pos) {
  const EntityTypeDef &def = entityType(EntityKind::Horse);
  PhysicsBody body;
  body.position = pos;
  body.half_width = def.half_width;
  body.height = def.height;
  body.step_height = kHorseStepHeight;
  return body;
}

void step(HorseState &h, const HorseInput &in, const World &world, float dt) {
  PhysicsBody body = bodyAt(h.position);
  body.on_ground = h.on_ground; // so it can step up
  body.updateWater(&world);
  const float top = body.inWater() ? kHorseSwim : kHorseGallop;
  if (in.forward) {
    h.yaw = turnToward(h.yaw, in.look_yaw, kHorseTurnSpeed * dt);
    h.speed = approach(h.speed, top, kHorseAccel * dt);
  } else if (in.back) {
    h.speed = approach(h.speed, -kHorseReverse, kHorseDrag * dt);
  } else {
    h.speed = approach(h.speed, 0.0f, kHorseDrag * dt);
  }
  h.speed = std::min(h.speed, top);

  const glm::vec3 ahead = boatForward(h.yaw) * h.speed;
  body.velocity = {ahead.x, h.vertical, ahead.z};
  if (in.jump && h.on_ground && !body.inWater())
    body.velocity.y = std::sqrt(2.0f * -kGravityForce * kHorseJumpHeight);
  body.move(dt, &world);
  h.position = body.position;
  h.vertical = body.velocity.y;
  h.on_ground = body.on_ground;
}

} // namespace

void steerHorse(HorseState &horse, const HorseInput &input, const World &world, float dt) {
  if (!loaded(world, horse.position)) return;
  // Short steps, so a long frame doesn't carry it through a wall.
  for (float left = dt; left > 1e-5f;) {
    const float d = std::min(left, 0.05f);
    step(horse, input, world, d);
    left -= d;
  }
}

bool horseMoveAllowed(const World &world, glm::vec3 from, glm::vec3 to) {
  if (!std::isfinite(to.x) || !std::isfinite(to.y) || !std::isfinite(to.z)) return false;
  const float across = glm::length(glm::vec2(to.x - from.x, to.z - from.z));
  if (across > kHorseMaxStep || to.y > from.y + kHorseMaxRise) return false;
  return !bodyAt(to).collidesAt(&world, to);
}

glm::vec3 saddlePosition(glm::vec3 horse, float yaw) {
  return horse - boatForward(yaw) * kHorseSeatBack + glm::vec3(0.0f, kHorseSeatHeight, 0.0f);
}

glm::vec3 riderSeat(EntityKind kind, glm::vec3 at, float yaw, int seat) {
  return kind == EntityKind::Horse ? saddlePosition(at, yaw) : seatPosition(at, yaw, seat);
}
