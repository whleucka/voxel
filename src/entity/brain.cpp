#include "entity/brain.hpp"
#include "progress/creature_level.hpp"
#include "entity/entity.hpp"
#include "entity/entity_store.hpp"
#include "block/block_data.hpp"
#include "biome/biome_manager.hpp"
#include "core/constants.hpp"
#include "world/world.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

Intent WanderBrain::think(const Entity &self, const BrainContext &ctx) {
  const World &world = ctx.world;
  Rng &rng = ctx.rng;
  if (self.flee_ms > 0) return flee(self, world);
  timer_ms -= EntityStore::kTickMs;
  if (timer_ms <= 0) {
    std::uniform_int_distribution<int> percent(0, 99);
    walking = percent(rng) < 60;
    if (walking) {
      std::uniform_real_distribution<float> angle(0.0f, 2.0f * 3.14159265f);
      float a = angle(rng);
      dir = {std::sin(a), -std::cos(a)}; // yaw 0 faces -Z
      yaw = glm::degrees(a);
      timer_ms = std::uniform_int_distribution<int>(2000, 5000)(rng);
    } else {
      timer_ms = std::uniform_int_distribution<int>(1000, 3000)(rng);
    }
  }

  Intent in;
  in.yaw = yaw;
  if (!walking) return in;

  // Water or a cliff ahead, or the land it suits ending: turn around instead
  // of going on.
  auto blocked = [&] {
    // A hopper steers in the air too: it mustn't leap, or be carried, into water.
    const bool checks = opts.cautious && (self.body.on_ground || opts.hop);
    return (checks && !safeAhead(self, world, !self.body.on_ground)) || !habitatAhead(self);
  };
  if (blocked()) {
    dir = -dir;
    yaw = std::fmod(yaw + 180.0f, 360.0f);
    in.yaw = yaw;
    // Blocked both ways (a narrow ledge): stand still until the next decision.
    if (blocked()) {
      walking = false;
      return in;
    }
  }

  in.move_dir = dir;
  if (opts.hop && self.body.on_ground) {
    in.jump = true;
    return in;
  }
  // Something solid just ahead at body height: hop over it.
  glm::vec3 ahead = self.body.position +
                    glm::vec3(dir.x, 0.0f, dir.y) * (self.body.half_width + 0.3f);
  in.jump = self.body.on_ground && self.body.collidesAt(&world, ahead);
  return in;
}

bool WanderBrain::suits(const Entity &self, int cx, int cz) {
  for (const ChunkSuit &c : suit_cache)
    if (c.valid && c.cx == cx && c.cz == cz) return c.ok;
  const auto &biomes = entityType(self.kind).animal->biomes;
  const BiomeType here = BiomeManager::getBiomeForChunk(cx, cz);
  // The sea (and the beaches that count as it) is for the water and cliff
  // checks to guard, so a turtle can swim out and nothing is stranded on a shore.
  const bool ok = here == BiomeType::OCEAN ||
                  std::find(biomes.begin(), biomes.end(), here) != biomes.end();
  suit_cache[suit_next] = {cx, cz, true, ok};
  suit_next = (suit_next + 1) % suit_cache.size();
  return ok;
}

bool WanderBrain::habitatAhead(const Entity &self) {
  const EntityTypeDef &def = entityType(self.kind);
  if (!def.animal || def.animal->biomes.empty() || self.pet) return true;
  auto chunkOf = [](float v, int size) { return static_cast<int>(std::floor(v / size)); };
  const glm::vec3 at = self.body.position;
  const int here_x = chunkOf(at.x, kChunkWidth), here_z = chunkOf(at.z, kChunkDepth);
  const int ahead_x = chunkOf(at.x + dir.x * kHabitatLook, kChunkWidth);
  const int ahead_z = chunkOf(at.z + dir.y * kHabitatLook, kChunkDepth);
  if (ahead_x == here_x && ahead_z == here_z) return true;
  // Already out of its land (knocked, grown over): it may walk where it likes.
  if (!suits(self, here_x, here_z)) return true;
  // Cutting a corner crosses the chunks beside it too.
  if (ahead_x != here_x && ahead_z != here_z &&
      (!suits(self, ahead_x, here_z) || !suits(self, here_x, ahead_z)))
    return false;
  return suits(self, ahead_x, ahead_z);
}

// Hit: run straight away from whoever did it, faster than a walk; along a
// wall or cliff edge (whichever side is safe) when straight away isn't.
// It stands for a moment once it's over it.
Intent WanderBrain::flee(const Entity &self, const World &world) {
  glm::vec2 away{self.body.position.x - self.flee_from.x, self.body.position.z - self.flee_from.z};
  if (glm::length(away) < 1e-3f) away = {std::sin(glm::radians(self.yaw)), -std::cos(glm::radians(self.yaw))};
  away = glm::normalize(away);
  Intent in;
  in.speed = kFleeSpeed;
  bool found = false;
  for (glm::vec2 d : {away, glm::vec2(-away.y, away.x), glm::vec2(away.y, -away.x)}) {
    dir = d;
    if (!opts.cautious || !self.body.on_ground || safeAhead(self, world)) {
      found = true;
      break;
    }
  }
  yaw = glm::degrees(std::atan2(dir.x, -dir.y));
  in.yaw = yaw;
  walking = false; // when it calms down, a pause first
  timer_ms = 1000;
  if (!found) return in; // cornered: it stands its ground
  in.move_dir = dir;
  if (opts.hop && self.body.on_ground) {
    in.jump = true;
    return in;
  }
  glm::vec3 ahead = self.body.position +
                    glm::vec3(dir.x, 0.0f, dir.y) * (self.body.half_width + 0.3f);
  in.jump = self.body.on_ground && self.body.collidesAt(&world, ahead);
  return in;
}

bool WanderBrain::safeAhead(const Entity &self, const World &world, bool airborne) const {
  glm::vec3 probe = self.body.position +
                    glm::vec3(dir.x, 0.0f, dir.y) *
                        (self.body.half_width + (opts.hop ? kHopReach : 0.4f));
  int x = static_cast<int>(std::floor(probe.x));
  int z = static_cast<int>(std::floor(probe.z));
  int feet = static_cast<int>(std::floor(self.body.position.y + 0.01f));
  auto block = [&](int y) {
    return world.getBlockAt(glm::vec3(x + 0.5f, y + 0.5f, z + 0.5f));
  };

  // Nothing walks into lava, swimmer or not.
  if (isLava(block(feet)) || (!opts.can_swim && isLiquid(block(feet)))) return false;
  // Scan down for the ground it would land on.
  const int reach = airborne ? kMaxSafeDrop + 4 : kMaxSafeDrop + 1;
  for (int down = 1; down <= reach; ++down) {
    BlockType b = block(feet - down);
    if (isLava(b)) return false;
    if (isLiquid(b)) return opts.can_swim;
    if (b != BlockType::AIR) return true;
  }
  return airborne; // on the ground, a drop of more than kMaxSafeDrop
}

// ─── Swimming ──────────────────────────────────────────────────────────

bool SwimBrain::inWater(const Entity &self, const World &world) {
  glm::vec3 mid = self.body.position + glm::vec3(0.0f, self.body.height * 0.5f, 0.0f);
  return isWater(world.getBlockAt(mid));
}

bool SwimBrain::waterAhead(const Entity &self, const World &world, glm::vec3 dir, float dist) {
  const PhysicsBody &b = self.body;
  glm::vec3 base = b.position + dir * dist;
  // The corners of the body's box there, nudged inward so a body flush with
  // a block face doesn't count as touching it.
  const float w = b.half_width - 0.01f;
  for (float y : {0.01f, b.height - 0.01f})
    for (float x : {-w, w})
      for (float z : {-w, w})
        if (!isWater(world.getBlockAt(base + glm::vec3(x, y, z)))) return false;
  return true;
}

Intent SwimBrain::think(const Entity &self, const BrainContext &ctx) {
  constexpr float kLook = 0.4f; // blocks ahead it checks before swimming on
  Intent in;

  if (!inWater(self, ctx.world)) {
    // Stranded: flop about in a random direction.
    std::uniform_real_distribution<float> angle(0.0f, 2.0f * 3.14159265f);
    float a = angle(ctx.rng);
    in.move_dir = {std::sin(a), -std::cos(a)};
    in.jump = self.body.on_ground;
    in.yaw = glm::degrees(a);
    swimming = false;
    return in;
  }

  timer_ms -= EntityStore::kTickMs;
  if (timer_ms <= 0) {
    std::uniform_int_distribution<int> percent(0, 99);
    swimming = percent(ctx.rng) < 70;
    if (swimming) {
      std::uniform_real_distribution<float> angle(0.0f, 2.0f * 3.14159265f);
      std::uniform_real_distribution<float> tilt(-0.4f, 0.4f);
      float a = angle(ctx.rng);
      dir = glm::normalize(glm::vec3(std::sin(a), tilt(ctx.rng), -std::cos(a)));
      yaw = glm::degrees(a);
      timer_ms = std::uniform_int_distribution<int>(1500, 4000)(ctx.rng);
    } else {
      timer_ms = std::uniform_int_distribution<int>(800, 2500)(ctx.rng);
    }
  }

  in.yaw = yaw;
  if (!swimming) return in;

  if (!waterAhead(self, ctx.world, dir, kLook)) {
    // Try level, then turning round, before giving up until the next choice.
    glm::vec3 level = glm::vec3(dir.x, 0.0f, dir.z);
    glm::vec3 tries[] = {glm::normalize(level), -glm::normalize(level),
                         glm::vec3(-dir.z, 0.0f, dir.x), glm::vec3(dir.z, 0.0f, -dir.x)};
    bool found = false;
    for (glm::vec3 t : tries) {
      if (waterAhead(self, ctx.world, t, kLook)) {
        dir = t;
        yaw = glm::degrees(std::atan2(dir.x, -dir.z));
        found = true;
        break;
      }
    }
    if (!found) {
      swimming = false;
      return in;
    }
  }
  in.yaw = yaw;
  in.move_dir = {dir.x, dir.z};
  in.rise = dir.y;
  return in;
}

// ─── Chasing ───────────────────────────────────────────────────────────

namespace {

glm::ivec3 feetCell(glm::vec3 p) {
  return {static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y + 0.01f)),
          static_cast<int>(std::floor(p.z))};
}

float horizontalDistance(glm::vec3 a, glm::vec3 b) {
  return glm::length(glm::vec2(a.x - b.x, a.z - b.z));
}

WanderOptions chaseWander(const ChaseOptions &o) {
  WanderOptions w;
  w.cautious = true;
  w.hop = o.hop;
  return w;
}

// Whether `self` leaves target `i`, `dist` away, alone for now: it's far
// above them, they haven't come close or hit it, and it isn't them it's
// after (`quarry`). A fight with one player doesn't draw it to the others.
// Targets without ids are taken as one: `engaged` or hit by anyone.
bool holdsBack(const Entity &self, const BrainContext &ctx, size_t i, float dist, bool engaged,
               uint32_t quarry) {
  if (i >= ctx.levels.size() || self.level - ctx.levels[i] < kWaryGap) return false;
  const bool known = i < ctx.ids.size();
  if (engaged && (!known || ctx.ids[i] == quarry)) return false;
  const bool hit = self.last_hit_by != 0 && self.age_ms - self.last_hit_age_ms <= kKillCreditMs &&
                   (!known || ctx.ids[i] == self.last_hit_by);
  return !hit && (known || self.angry_ms <= 0) && dist > kWaryRange;
}

// The id of the chosen target, if targets have them.
uint32_t idOf(const BrainContext &ctx, const glm::vec3 *target) {
  const size_t i = target ? static_cast<size_t>(target - ctx.targets.data()) : ctx.ids.size();
  return i < ctx.ids.size() ? ctx.ids[i] : 0;
}

} // namespace

ChaseBrain::ChaseBrain(ChaseOptions options) : opts(options), wander(chaseWander(options)) {}

Intent ChaseBrain::think(const Entity &self, const BrainContext &ctx) {
  const glm::vec3 pos = self.body.position;
  const glm::vec3 *target = nullptr;
  float nearest = std::numeric_limits<float>::max();
  for (size_t i = 0; i < ctx.targets.size(); ++i) {
    const glm::vec3 &t = ctx.targets[i];
    float d = glm::distance(t, pos);
    if (d <= opts.sense_range && d < nearest && !holdsBack(self, ctx, i, d, have_target, quarry)) {
      nearest = d;
      target = &t;
    }
  }
  have_target = target != nullptr;
  quarry = idOf(ctx, target);
  if (!target) {
    have_path = false;
    return wander.think(self, ctx);
  }

  replan_ms -= EntityStore::kTickMs;
  if (!have_path || replan_ms <= 0 || glm::distance(*target, planned_for) > kReplanMove) {
    PathParams params = opts.path;
    params.height_cells = std::max(1, static_cast<int>(std::ceil(self.body.height)));
    path = findPath(ctx.world, feetCell(pos), feetCell(*target), params)
               .value_or(std::vector<glm::ivec3>{});
    next = 0;
    have_path = !path.empty() || feetCell(pos) == feetCell(*target);
    planned_for = *target;
    replan_ms = kReplanMs;
  }
  // No way there: wander until the next plan.
  if (!have_path) return wander.think(self, ctx);

  while (next < path.size() &&
         horizontalDistance(pos, glm::vec3(path[next]) + glm::vec3(0.5f, 0.0f, 0.5f)) <
             kWaypointReached)
    ++next;

  // Follow the waypoints; past the last one, close in on the player.
  glm::vec3 goal = next < path.size() ? glm::vec3(path[next]) + glm::vec3(0.5f, 0.0f, 0.5f)
                                      : *target;
  glm::vec2 to(goal.x - pos.x, goal.z - pos.z);
  glm::vec2 face(target->x - pos.x, target->z - pos.z);

  Intent in;
  in.hunting = quarry;
  in.yaw = self.yaw; // with nowhere to look, it keeps its facing
  if (glm::length(face) > 1e-3f) in.yaw = glm::degrees(std::atan2(face.x, -face.y));
  // Touching the player (on their level): it stands there facing them, and
  // contact does the hitting. Closing in further only walks it through
  // them, turning round every tick.
  if (std::abs(target->y - pos.y) < 0.5f &&
      glm::length(face) <= self.body.half_width + kPlayerHalfWidth + kTouching) {
    in.halt = true;
    return in;
  }
  if (glm::length(to) < 0.05f) return in;
  in.move_dir = glm::normalize(to);
  in.yaw = glm::degrees(std::atan2(in.move_dir.x, -in.move_dir.y));

  if (!self.body.on_ground) return in;
  bool climb = next < path.size() && path[next].y > feetCell(pos).y;
  glm::vec3 ahead = pos + glm::vec3(in.move_dir.x, 0.0f, in.move_dir.y) *
                              (self.body.half_width + 0.3f);
  in.jump = opts.hop || climb || self.body.collidesAt(&ctx.world, ahead);
  return in;
}

// ─── Pets ──────────────────────────────────────────────────────────────

namespace {

WanderOptions petWander() {
  WanderOptions w;
  w.cautious = true;
  return w;
}

} // namespace

PetBrain::PetBrain() : wander(petWander()) {}

Intent PetBrain::think(const Entity &self, const BrainContext &ctx) {
  const bool sitting = self.pet && self.pet->sitting;
  if (sitting || !self.follow) {
    going = false;
    stuck_ms = 0;
    // A stray wanders; a pet whose owner is away waits where it is.
    if (!self.pet) return wander.think(self, ctx);
    Intent in;
    in.yaw = self.yaw;
    in.halt = true;
    return in;
  }

  const glm::vec3 owner = *self.follow;
  const float dist = horizontalDistance(self.body.position, owner);
  if (!going && dist > kFollowFrom) {
    going = true;
    best = dist;
    stuck_ms = 0;
  } else if (going && dist <= kStopAt) {
    going = false;
    stuck_ms = 0;
  }

  if (!going) {
    // Close by: stand and look at them.
    Intent in;
    in.halt = true;
    glm::vec2 face(owner.x - self.body.position.x, owner.z - self.body.position.z);
    in.yaw = glm::length(face) > 1e-3f ? glm::degrees(std::atan2(face.x, -face.y)) : self.yaw;
    return in;
  }

  if (dist < best - kProgress) {
    best = dist;
    stuck_ms = 0;
  } else {
    stuck_ms += EntityStore::kTickMs;
  }
  const glm::vec3 target[] = {owner};
  return walk.think(self, BrainContext{ctx.world, ctx.rng, target});
}

// ─── Wild animals that fight ───────────────────────────────────────────

namespace {
ChaseOptions wildChase() {
  ChaseOptions o;
  o.sense_range = std::numeric_limits<float>::max(); // WildBrain picks who
  return o;
}
WanderOptions wildWander() {
  WanderOptions o;
  o.cautious = true;
  return o;
}
} // namespace

WildBrain::WildBrain(float notice_range, float give_up_range)
    : notice(notice_range), give_up(give_up_range), wander(wildWander()), chase(wildChase()) {}

Intent WildBrain::think(const Entity &self, const BrainContext &ctx) {
  if (self.calm_ms > 0) {
    engaged_ = false;
    return wander.think(self, ctx);
  }
  const glm::vec3 *target = nullptr;
  float nearest = std::numeric_limits<float>::max();
  for (size_t i = 0; i < ctx.targets.size(); ++i) {
    const glm::vec3 &t = ctx.targets[i];
    const float d = glm::distance(t, self.body.position);
    if (d < nearest && !holdsBack(self, ctx, i, d, engaged_, quarry)) {
      nearest = d;
      target = &t;
    }
  }
  const bool angry = self.angry_ms > 0;
  const float reach = engaged_ ? (angry ? std::max(give_up, kAngryRange) : give_up)
                               : (angry ? kAngryRange : notice);
  if (!target || nearest > reach) {
    engaged_ = false;
    return wander.think(self, ctx);
  }
  engaged_ = true;
  quarry = idOf(ctx, target);
  const glm::vec3 only = *target;
  const BrainContext one{ctx.world, ctx.rng, std::span<const glm::vec3>(&only, 1)};
  Intent in = chase.think(self, one);
  in.hunting = chase.hasPath() ? quarry : 0;
  in.speed = kChargeSpeed;
  in.attacking = true;
  return in;
}

// ─── Mounts ────────────────────────────────────────────────────────────

MountBrain::MountBrain() : wander(wildWander()) {}

Intent MountBrain::think(const Entity &self, const BrainContext &ctx) {
  if (!self.pet) return wander.think(self, ctx);
  Intent in;
  in.yaw = self.yaw;
  in.halt = true; // tamed: it waits where it was left
  return in;
}

// ─── Villagers ─────────────────────────────────────────────────────────

HomeBrain::HomeBrain() : wander(WanderOptions{.cautious = true}) {}

Intent HomeBrain::think(const Entity &self, const BrainContext &ctx) {
  if (self.talk_ms > 0 && self.follow) {
    Intent in;
    const glm::vec2 to(self.follow->x - self.body.position.x,
                       self.follow->z - self.body.position.z);
    in.yaw = glm::length(to) > 1e-3f ? glm::degrees(std::atan2(to.x, -to.y)) : self.yaw;
    in.halt = true;
    return in;
  }
  // Once on the way home it goes all the way: turning back at the edge would
  // only have the wandering take it straight out again.
  const float dist = horizontalDistance(self.body.position, self.home);
  if (!going && dist > kRange) {
    going = true;
  } else if (going && dist <= kHomeAt) {
    going = false;
    wander = WanderBrain(WanderOptions{.cautious = true}); // a fresh heading
  }
  if (!going) return wander.think(self, ctx);
  const glm::vec3 target[] = {self.home};
  return walk.think(self, BrainContext{ctx.world, ctx.rng, target});
}

// ─── Sharks ────────────────────────────────────────────────────────────

SharkBrain::SharkBrain(float notice_range, float give_up_range)
    : notice(notice_range), give_up(give_up_range) {}

bool SharkBrain::swimming(const World &world, glm::vec3 feet) {
  return isWater(world.getBlockAt(feet + glm::vec3(0.0f, 0.4f, 0.0f))) ||
         isWater(world.getBlockAt(feet + glm::vec3(0.0f, 1.2f, 0.0f)));
}

Intent SharkBrain::think(const Entity &self, const BrainContext &ctx) {
  if (self.calm_ms > 0 || !SwimBrain::inWater(self, ctx.world)) {
    engaged = false;
    return swim.think(self, ctx);
  }
  const glm::vec3 mid = self.body.position + glm::vec3(0.0f, self.body.height * 0.5f, 0.0f);
  const glm::vec3 *target = nullptr;
  float nearest = std::numeric_limits<float>::max();
  for (size_t i = 0; i < ctx.targets.size(); ++i) {
    const glm::vec3 &t = ctx.targets[i];
    if (!swimming(ctx.world, t)) continue;
    const float d = glm::distance(t, self.body.position);
    if (d < nearest && !holdsBack(self, ctx, i, d, engaged, quarry)) {
      nearest = d;
      target = &t;
    }
  }
  const bool angry = self.angry_ms > 0;
  const float reach = engaged ? (angry ? std::max(give_up, kAngryRange) : give_up)
                              : (angry ? kAngryRange : notice);
  if (!target || nearest > reach) {
    engaged = false;
    return swim.think(self, ctx);
  }
  engaged = true;
  quarry = idOf(ctx, target);

  Intent in;
  in.hunting = quarry;
  in.attacking = true;
  in.speed = kChargeSpeed;
  in.yaw = self.yaw;
  glm::vec3 to = *target + glm::vec3(0.0f, 0.9f, 0.0f) - mid;
  if (glm::length(to) < 0.05f) return in;
  // Right under (or over) them, which way they lie flips about with every
  // nudge: it keeps its heading and only rises or dives, else it would spin
  // on the spot (under a rider at the surface, say, out of its reach).
  if (glm::length(glm::vec2(to.x, to.z)) < kOverhead) {
    const glm::vec3 up(0.0f, to.y > 0.0f ? 1.0f : -1.0f, 0.0f);
    if (SwimBrain::waterAhead(self, ctx.world, up, 0.5f)) in.rise = up.y;
    return in;
  }
  glm::vec3 dir = glm::normalize(to);
  // Never out of the water: along the level if it would break the surface
  // (or touch bottom), else it waits where it is.
  if (!SwimBrain::waterAhead(self, ctx.world, dir, 0.5f)) {
    const glm::vec3 flat(dir.x, 0.0f, dir.z);
    if (glm::length(flat) > 1e-3f && SwimBrain::waterAhead(self, ctx.world, glm::normalize(flat), 0.5f))
      dir = glm::normalize(flat);
    else
      return in;
  }
  in.move_dir = {dir.x, dir.z};
  in.rise = dir.y;
  // It sweeps round toward them rather than snapping.
  const float want = glm::degrees(std::atan2(dir.x, -dir.z));
  const float d = std::fmod(want - self.yaw + 540.0f, 360.0f) - 180.0f;
  const float step = kTurnSpeed * EntityStore::kTickMs / 1000.0f;
  in.yaw = std::fmod(self.yaw + std::clamp(d, -step, step) + 360.0f, 360.0f);
  return in;
}

Intent ArcherBrain::think(const Entity &self, const BrainContext &ctx) {
  const glm::vec3 eye = self.body.position + glm::vec3(0.0f, kEyeHeight, 0.0f);
  const glm::vec3 *target = nullptr;
  float nearest = kShootRange;
  for (const glm::vec3 &t : ctx.targets) {
    const float d = glm::distance(t, self.body.position);
    if (d < nearest) {
      nearest = d;
      target = &t;
    }
  }
  glm::vec3 chest(0.0f), to(0.0f);
  float dist = 0.0f;
  bool seen = false;
  if (target) {
    chest = *target + glm::vec3(0.0f, kChest, 0.0f);
    to = chest - eye;
    dist = glm::length(to);
    // Nothing solid between its eye and their chest.
    const RaycastResult ray = ctx.world.raycast(eye, to / dist, dist);
    seen = dist > 0.01f && (!ray.hit || ray.distance >= dist - 0.3f);
  }
  if (!seen) {
    aim_ms = 0;
    return ChaseBrain::think(self, ctx);
  }
  aim_ms = std::min(aim_ms + EntityStore::kTickMs, kAimMs);
  Intent in;
  in.hunting = idOf(ctx, target);
  in.yaw = glm::degrees(std::atan2(to.x, -to.z));
  in.halt = true;
  const glm::vec2 flat(to.x, to.z);
  if (glm::length(flat) < kKeepAway && glm::length(flat) > 1e-3f) {
    in.move_dir = -glm::normalize(flat);
    in.halt = false;
  }
  in.shoot = aim_ms >= kAimMs;
  in.aim_at = chest;
  return in;
}
