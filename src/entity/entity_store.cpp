#include "entity/entity_store.hpp"
#include "item/enchant.hpp"
#include "core/constants.hpp"
#include "entity/horse.hpp"
#include "world/world.hpp"
#include <cmath>
#include <vector>

namespace {

bool chunkLoaded(const World &world, glm::vec3 p) {
  int cx = static_cast<int>(std::floor(p.x / kChunkWidth));
  int cz = static_cast<int>(std::floor(p.z / kChunkDepth));
  return world.hasChunk(cx, cz);
}

} // namespace

std::optional<EntityId> EntityStore::spawn(EntityKind kind, glm::vec3 pos) {
  if (!isValidEntityKind(kind) || entities.size() >= kMaxEntities)
    return std::nullopt;

  const EntityTypeDef &def = entityType(kind);
  Entity e;
  e.id = next_id++;
  e.kind = kind;
  e.body.position = pos;
  e.body.half_width = def.half_width;
  e.body.height = def.height;
  e.body.eye_height = def.height * 0.85f;
  e.body.swims = def.fish.has_value() || def.swims;
  e.health = e.max_health = def.max_health;
  if (def.brain) e.brain = def.brain();

  EntityId id = e.id;
  entities.emplace(id, std::move(e));
  return id;
}

void EntityStore::remove(EntityId id) { entities.erase(id); }

Entity *EntityStore::find(EntityId id) {
  auto it = entities.find(id);
  return it == entities.end() ? nullptr : &it->second;
}

const Entity *EntityStore::find(EntityId id) const {
  auto it = entities.find(id);
  return it == entities.end() ? nullptr : &it->second;
}

void EntityStore::tick(const World &world, Rng &rng, std::span<const glm::vec3> players,
                       std::span<const glm::vec3> targets, float hostile_speed,
                       std::span<const int> levels,
                       std::span<const uint32_t> ids,
                       std::span<const glm::vec3> prey) {
  constexpr float dt = kTickMs / 1000.0f;
  const BrainContext ctx{world, rng, targets, levels, ids};
  // A melee monster goes for villagers as much as players. Only ones about its
  // own height (not through a cave roof), and not with a player close by: an
  // unreachable villager mustn't hide the player in front of it.
  constexpr float kPreyHeight = 4.0f;
  constexpr float kPlayerFirst = 8.0f;
  std::vector<glm::vec3> quarry;
  std::vector<int> quarry_levels;
  std::vector<uint32_t> quarry_ids;
  std::vector<EntityId> gone;

  for (auto &[id, e] : entities) {
    const EntityTypeDef &def = entityType(e.kind);
    e.age_ms += kTickMs;
    e.pickup_delay_ms = std::max(0, e.pickup_delay_ms - kTickMs);
    e.fed_cooldown_ms = std::max(0, e.fed_cooldown_ms - kTickMs);
    e.happy_ms = std::max(0, e.happy_ms - kTickMs);
    e.product_delay_ms = std::max(0, e.product_delay_ms - kTickMs);
    e.attack_cooldown_ms = std::max(0, e.attack_cooldown_ms - kTickMs);
    e.shoved_ms = std::max(0, e.shoved_ms - kTickMs);
    e.chill_ms = std::max(0, e.chill_ms - kTickMs);

    // Boats stay where they were left, and only the Game moves them (and
    // ridden horses: their riders steer).
    // Arrows too: the Game flies them.
    if (def.vehicle || e.ridden || e.kind == EntityKind::Arrow) continue;
    // Tamed pets are kept for good; strays come and go like other animals.
    if (!e.pet && def.despawn_age_ms > 0 && e.age_ms >= def.despawn_age_ms) {
      gone.push_back(id);
      continue;
    }
    // Lit TNT goes off wherever it is, so it's never tidied away.
    if (!e.pet && e.kind != EntityKind::LitTnt && !players.empty()) {
      float nearest = kDespawnDistance + 1.0f;
      for (const glm::vec3 &p : players)
        nearest = std::min(nearest, glm::distance(p, e.body.position));
      if (nearest > kDespawnDistance) {
        gone.push_back(id);
        continue;
      }
    }

    // Unloaded ground: freeze rather than fall out of the world.
    if (!chunkLoaded(world, e.body.position)) {
      e.hunting = 0;
      continue;
    }

    if (def.fish || def.swims) {
      e.stranded_ms = SwimBrain::inWater(e, world) ? 0 : e.stranded_ms + kTickMs;
      if (e.stranded_ms >= kStrandedMs) {
        gone.push_back(id);
        continue;
      }
    }

    // A freshly hit or shoved creature is knocked back, not steering.
    if (e.brain && e.hurt_ms == 0 && e.shoved_ms == 0) {
      bool hunts_villagers = false;
      if (!prey.empty() && def.enemy && !def.enemy->archer &&
          std::ranges::none_of(targets, [&](const glm::vec3 &t) {
            return glm::distance(t, e.body.position) <= kPlayerFirst;
          })) {
        quarry.assign(targets.begin(), targets.end());
        for (const glm::vec3 &v : prey)
          if (std::abs(v.y - e.body.position.y) <= kPreyHeight) quarry.push_back(v);
        hunts_villagers = quarry.size() > targets.size();
      }
      if (hunts_villagers) {
        // A villager is nobody's id, and no level puts a monster off one.
        quarry_levels.assign(levels.begin(), levels.end());
        if (!quarry_levels.empty()) quarry_levels.resize(quarry.size(), 100);
        quarry_ids.assign(ids.begin(), ids.end());
        quarry_ids.resize(quarry.size(), 0);
      }
      const BrainContext hunt{world, rng, quarry, quarry_levels, quarry_ids};
      Intent in = e.brain->think(e, hunts_villagers ? hunt : ctx);
      e.yaw = in.yaw;
      e.attacking = in.attacking;
      // Pets walk to their owners with the same brain; that's no hunt.
      e.hunting = def.enemy || def.aggressive ? in.hunting : 0;
      e.shooting = in.shoot;
      e.aim_at = in.aim_at;
      float speed = def.walk_speed * (def.enemy ? hostile_speed : 1.0f) * in.speed *
                    (e.chill_ms > 0 ? kChillSpeed : 1.0f);
      if (glm::length(in.move_dir) > 0.0f) {
        e.body.velocity.x = in.move_dir.x * speed;
        e.body.velocity.z = in.move_dir.y * speed;
      } else if (in.halt && e.body.on_ground) {
        e.body.velocity.x = e.body.velocity.z = 0.0f;
      }
      if (e.body.swims && e.body.inWater()) e.body.velocity.y = in.rise * speed;
      if (in.jump && e.body.on_ground) {
        // A stranded fish flops: a small hop.
        e.body.velocity.y = kPlayerJumpStrength * (def.fish ? 0.5f : 1.0f);
        e.body.on_ground = false;
      }
    }
    if (def.mount) {
      // Left in the water, a mount still floats, as it does ridden.
      e.body.updateWater(&world);
      e.body.swims = e.body.inWater() && !e.body.in_lava;
      if (e.body.swims)
        e.body.velocity.y = mountFloat(e.kind, e.body.position, e.body.velocity.y, world);
    }
    e.body.step(dt, &world);
    e.hurt_ms = std::max(0, e.hurt_ms - kTickMs);
    e.flee_ms = std::max(0, e.flee_ms - kTickMs);
    e.angry_ms = std::max(0, e.angry_ms - kTickMs);
    e.calm_ms = std::max(0, e.calm_ms - kTickMs);
  }

  for (EntityId id : gone) entities.erase(id);
}
