#include "entity/horse.hpp"
#include "entity/boat.hpp"
#include "block/block_data.hpp"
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

PhysicsBody bodyAt(glm::vec3 pos, EntityKind kind) {
  const EntityTypeDef &def = entityType(kind);
  PhysicsBody body;
  body.position = pos;
  body.half_width = def.half_width;
  body.height = def.height;
  body.step_height = def.mount->step_height;
  return body;
}

void step(HorseState &h, const HorseInput &in, const World &world, float dt) {
  const MountDef &m = *entityType(h.kind).mount;
  PhysicsBody body = bodyAt(h.position, h.kind);
  body.on_ground = h.on_ground; // so it can step up
  body.updateWater(&world);
  const bool wet = body.inWater();
  // In water (never lava) it doesn't sink: it keeps itself up, below.
  const bool afloat = wet && !body.in_lava;
  body.swims = afloat;
  if (afloat) h.vertical = mountFloat(h.kind, h.position, h.vertical, world);
  const float top = wet ? std::min(kHorseSwim, m.gallop) : m.gallop;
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
  if (in.jump && h.on_ground && !wet)
    body.velocity.y = std::sqrt(2.0f * -kGravityForce * m.jump_height);
  else if (in.jump && afloat && h.vertical <= 0.0f) // afloat: heave up onto the bank
    body.velocity.y = std::sqrt(2.0f * -kGravityForce * (m.jump_height + kMountHeaveExtra));
  body.move(dt, &world);
  h.position = body.position;
  h.vertical = body.velocity.y;
  h.on_ground = body.on_ground;
}

} // namespace

float mountFloat(EntityKind kind, glm::vec3 feet, float vertical, const World &world) {
  // Below its waterline it rises, above it it settles, and at it (give or
  // take a little) it holds: unless it's heaving itself out, faster than it
  // ever floats.
  if (vertical > kMountFloatSpeed) return vertical;
  const float waterline = kMountWaterline * entityType(kind).height;
  auto water = [&](float up) {
    return isWater(world.getBlockAt(feet + glm::vec3(0.0f, up, 0.0f)));
  };
  if (water(waterline)) return kMountFloatSpeed;
  if (water(waterline - kMountFloatBand)) return 0.0f;
  return -kMountFloatSpeed;
}

void steerHorse(HorseState &horse, const HorseInput &input, const World &world, float dt) {
  if (!isMount(horse.kind) || !loaded(world, horse.position)) return;
  // Short steps, so a long frame doesn't carry it through a wall.
  for (float left = dt; left > 1e-5f;) {
    const float d = std::min(left, 0.05f);
    step(horse, input, world, d);
    left -= d;
  }
}

bool horseMoveAllowed(const World &world, glm::vec3 from, glm::vec3 to, EntityKind kind) {
  if (!isMount(kind)) return false;
  if (!std::isfinite(to.x) || !std::isfinite(to.y) || !std::isfinite(to.z)) return false;
  const float across = glm::length(glm::vec2(to.x - from.x, to.z - from.z));
  if (across > kHorseMaxStep || to.y > from.y + kHorseMaxRise) return false;
  return !bodyAt(to, kind).collidesAt(&world, to);
}

glm::vec3 mountSeat(EntityKind kind, glm::vec3 at, float yaw, int seat) {
  const MountDef &m = *entityType(kind).mount;
  const float along = m.seat_along[std::clamp(seat, 0, m.seats - 1)];
  return at + boatForward(yaw) * along + glm::vec3(0.0f, m.seat_height, 0.0f);
}

glm::vec3 saddlePosition(glm::vec3 horse, float yaw) {
  return mountSeat(EntityKind::Horse, horse, yaw, 0);
}

glm::vec3 riderSeat(EntityKind kind, glm::vec3 at, float yaw, int seat) {
  return isMount(kind) ? mountSeat(kind, at, yaw, seat) : seatPosition(at, yaw, seat);
}
