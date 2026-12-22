#include "sim/game.hpp"
#include "biome/biome_manager.hpp"
#include "core/constants.hpp"
#include "npc/homestead.hpp"
#include "npc/villager.hpp"
#include <algorithm>
#include <cmath>

// Villagers: a house for each cell of the country, built when someone first
// comes by, and the person who lives there, about while anyone is near.

namespace {

constexpr float kSettleRange = 144.0f; // cells with a player this close are decided
constexpr float kAppearClose = 24.0f;  // a house never goes up closer than this
constexpr float kAboutRange = 72.0f;   // its villager is about within this
constexpr float kStrayed = 24.0f;      // further from home than this: back they go
constexpr int kTalkMs = 8000;          // how long they stand and listen

float across(glm::vec3 a, glm::vec3 b) { return glm::distance(glm::vec2(a.x, a.z), glm::vec2(b.x, b.z)); }
int cellOf(float v) { return static_cast<int>(std::floor(v / homestead::kCell)); }

} // namespace

void Game::tickVillages() {
  if (!villages_on_) return;
  for (auto &[id, e] : entities_.all())
    if (e.kind == EntityKind::Villager && e.talk_ms > 0) e.talk_ms -= kTickMs;
  if (tick_count % (1000 / kTickMs) != 0) return;

  // One new cell a second at most: looking over the ground takes a while.
  [&] {
    for (const auto &[id, ps] : players) {
      const int x = cellOf(ps.position.x), z = cellOf(ps.position.z);
      for (int dx = -1; dx <= 1; ++dx)
        for (int dz = -1; dz <= 1; ++dz) {
          const glm::ivec2 cell{x + dx, z + dz};
          const glm::vec2 lo = glm::vec2(cell) * static_cast<float>(homestead::kCell);
          const glm::vec2 p{ps.position.x, ps.position.z};
          const glm::vec2 nearest = glm::clamp(p, lo, lo + static_cast<float>(homestead::kCell));
          if (glm::distance(p, nearest) > kSettleRange || villages_.contains({cell.x, cell.y}))
            continue;
          settle(cell);
          if (villages_.contains({cell.x, cell.y})) return;
        }
    }
  }();

  for (auto &[key, v] : villages_) {
    if (!v.record.built) continue;
    const glm::vec3 home = homestead::doorstep(v.record.origin);
    Entity *e = v.villager ? entities_.find(v.villager) : nullptr;
    if (e && (e->kind != EntityKind::Villager || e->variant != v.record.variant)) e = nullptr;
    if (e) {
      if (across(e->body.position, home) > kStrayed) entities_.remove(v.villager);
      continue;
    }
    const bool near = std::ranges::any_of(players, [&](const auto &p) {
      // In a straight line, as creatures are tidied away: not from deep below.
      return glm::distance(p.second.position, home) <= kAboutRange;
    });
    const int cx = static_cast<int>(std::floor(home.x / kChunkWidth));
    const int cz = static_cast<int>(std::floor(home.z / kChunkDepth));
    if (!near || !world_.hasChunk(cx, cz)) continue;
    if (auto id = entities_.spawn(EntityKind::Villager, home)) {
      Entity &born = *entities_.find(*id);
      born.variant = v.record.variant;
      born.home = home;
      born.yaw = 180.0f; // facing south, away from the door
      v.villager = *id;
    }
  }
}

// Decides a cell's house: the first of its places that will do. Nothing is
// recorded while the answer isn't known yet.
void Game::settle(glm::ivec2 cell) {
  for (int n = 0; n < homestead::kCandidates; ++n) {
    const glm::ivec2 corner = homestead::candidate(seed_, cell, n);
    if (!homestead::loaded(world_, corner)) return; // wait for someone to come closer
    const glm::ivec2 middle = corner + glm::ivec2(homestead::kSize / 2);
    const BiomeType biome = BiomeManager::getBiomeForChunk(
        static_cast<int>(std::floor(static_cast<float>(middle.x) / kChunkWidth)),
        static_cast<int>(std::floor(static_cast<float>(middle.y) / kChunkDepth)));
    if (biome == BiomeType::OCEAN) continue;
    const std::optional<int> floor = homestead::floorAt(world_, corner);
    if (!floor) continue;
    const glm::ivec3 origin{corner.x, *floor, corner.y};
    const glm::vec3 door = homestead::doorstep(origin);
    for (const auto &[id, ps] : players)
      if (across(ps.position, door) < kAppearClose) return; // not before their eyes

    std::vector<BlockEdit> edits = homestead::build(world_, biome, origin);
    world_.setBlocks(edits);
    broadcast(BlocksChanged{std::move(edits)});
    std::uniform_int_distribution<uint32_t> any(0, 0xffffffu);
    std::uniform_int_distribution<int> job(0, kVillagerRoles - 1);
    const auto role = static_cast<VillagerRole>(job(rng_));
    villages_[{cell.x, cell.y}].record = {cell, true, origin,
                                          villagerVariant(biome, role, any(rng_))};
    return;
  }
  villages_[{cell.x, cell.y}].record = {cell, false, {}, 0};
}

void Game::talkTo(PlayerState &ps, Entity &villager) {
  villager.talk_ms = kTalkMs;
  villager.follow = ps.position;
}

const std::map<std::pair<int, int>, WorldSave::VillageRecord> Game::villageRecords() const {
  std::map<std::pair<int, int>, WorldSave::VillageRecord> out;
  for (const auto &[key, v] : villages_) out[key] = v.record;
  return out;
}
