#pragma once

#include "entity/entity.hpp"
#include <map>
#include <optional>
#include <span>

class World;

// Every entity in the Game, simulated at the Game's fixed tick.
class EntityStore {
public:
  static constexpr int kTickMs = 50;
  static constexpr size_t kMaxEntities = 256;
  static constexpr float kDespawnDistance = 96.0f;
  static constexpr int kStrandedMs = 3000; // a fish out of water vanishes

  // Returns nothing when the cap is reached or the kind is unknown.
  std::optional<EntityId> spawn(EntityKind kind, glm::vec3 pos);
  void remove(EntityId id);

  Entity *find(EntityId id);
  const Entity *find(EntityId id) const;
  // Ordered by id, so iteration (and anything random driven by it) is
  // deterministic.
  const std::map<EntityId, Entity> &all() const { return entities; }
  std::map<EntityId, Entity> &all() { return entities; }
  size_t size() const { return entities.size(); }

  // One tick: brains, physics, ageing and despawning. `players` are the
  // positions that keep entities alive; `targets` are the living players that
  // brains may chase. Enemies walk at hostile_speed times their speed
  // (difficulty). Entities in unloaded chunks freeze.
  void tick(const World &world, Rng &rng, std::span<const glm::vec3> players,
            std::span<const glm::vec3> targets = {}, float hostile_speed = 1.0f,
            std::span<const int> levels = {},
            std::span<const uint32_t> ids = {},
            std::span<const glm::vec3> prey = {}); // villagers: only melee monsters care

private:
  std::map<EntityId, Entity> entities;
  EntityId next_id = 1;
};
