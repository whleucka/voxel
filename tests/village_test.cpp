#include "doctest/doctest.h"
#include "block/bed.hpp"
#include "block/crop.hpp"
#include "block/door.hpp"
#include "item/farming.hpp"
#include "entity/brain.hpp"
#include "entity/entity_store.hpp"
#include "npc/dialogue.hpp"
#include "item/recipes.hpp"
#include "npc/homestead.hpp"
#include "npc/shop.hpp"
#include "npc/villager.hpp"
#include "core/constants.hpp"
#include "sim/local_connection.hpp"
#include "sim/game.hpp"
#include "test_util.hpp"
#include <cmath>
#include <set>

namespace {

constexpr glm::ivec2 kHome{0, 0}; // the cell these look at

void loadSite(World &world, glm::ivec2 corner) {
  for (int x = static_cast<int>(std::floor((corner.x - 3) / 16.0f));
       x <= static_cast<int>(std::floor((corner.x + 8) / 16.0f)); ++x)
    for (int z = static_cast<int>(std::floor((corner.y - 3) / 16.0f));
         z <= static_cast<int>(std::floor((corner.y + 10) / 16.0f)); ++z)
      if (!world.hasChunk(x, z)) world.loadChunkSync(x, z);
}

// A game with one player, and the ground of one cell loaded.
struct VillageGame {
  ScopedSeed seed;
  ScopedRenderDistance rd{0};
  Game game;
  LocalConnection conn;
  PlayerId id = 0;

  VillageGame() {
    game.spawner() = Spawner{};
    game.enableVillages();
    game.addClient(conn);
    conn.send(Join{});
    game.pump();
    std::vector<Event> events;
    conn.poll(events);
    for (const Event &e : events)
      if (const auto *j = std::get_if<Joined>(&e)) id = j->id;
    for (int n = 0; n < homestead::kCandidates; ++n)
      loadSite(game.world(), homestead::candidate(game_seed(), kHome, n));
    // Over the middle of the cell, well above any house.
    game.findPlayer(id)->position = {80.0f, 250.0f, 80.0f};
  }
  static uint32_t game_seed() { return g_settings.world_seed; }

  void seconds(int n) {
    for (int i = 0; i < n * 1000 / Game::kTickMs; ++i) game.tick();
  }
  // Waits for the house, then walks to within sight of it.
  void visit() {
    seconds(3);
    const auto r = record();
    REQUIRE(r);
    REQUIRE(r->built);
    game.findPlayer(id)->position = homestead::doorstep(r->origin) + glm::vec3(30.0f, 0, 0);
    seconds(2);
  }
  std::optional<WorldSave::VillageRecord> record() const {
    const auto all = game.villageRecords();
    const auto it = all.find({kHome.x, kHome.y});
    if (it == all.end()) return std::nullopt;
    return it->second;
  }
  const Entity *villager() {
    for (const auto &[eid, e] : game.entities().all())
      if (e.kind == EntityKind::Villager) return &e;
    return nullptr;
  }
};

BlockType blockAt(const World &w, glm::ivec3 p) { return w.getBlockAt(glm::vec3(p) + 0.5f); }

} // namespace

TEST_CASE("a villager's number holds who they are") {
  const uint32_t v = villagerVariant(BiomeType::SWAMP, VillagerRole::Fisher, 0xABCDEF);
  CHECK(villagerBiome(v) == BiomeType::SWAMP);
  CHECK(villagerRole(v) == VillagerRole::Fisher);
  CHECK(villagerSeed(v) == 0xABCDEF);
  CHECK(villagerBiome(31u) == BiomeType::PLAINS); // nonsense reads as the first
  CHECK_FALSE(villagerModel(v).empty());
}

TEST_CASE("names go with figures") {
  std::set<std::string_view> boys, girls;
  for (uint32_t seed = 0; seed < 2000; ++seed) {
    const uint32_t v = villagerVariant(BiomeType::PLAINS, VillagerRole::Farmer, seed);
    (villagerGirl(v) ? girls : boys).insert(villagerName(v));
  }
  CHECK(boys.size() > 5);
  CHECK(girls.size() > 5);
  for (std::string_view name : girls) CHECK_FALSE(boys.contains(name));
}

TEST_CASE("every villager has something to say, and neighbours say it differently") {
  std::set<std::string> hellos;
  for (int biome = 0; biome <= static_cast<int>(BiomeType::BAMBOO_FOREST); ++biome)
    for (int role = 0; role < kVillagerRoles; ++role)
      for (uint32_t seed = 0; seed < 40; ++seed) {
        const uint32_t v = villagerVariant(static_cast<BiomeType>(biome),
                                           static_cast<VillagerRole>(role), seed * 7919);
        std::string last;
        for (int turn = 0; turn < 12; ++turn) {
          const std::string line = villagerLine(v, {9 * 3600.0f, turn % 3 * 8 - 1, turn});
          REQUIRE_FALSE(line.empty());
          CHECK(line != last);
          last = line;
        }
        hellos.insert(villagerLine(v, {}));
      }
  CHECK(hellos.size() >= 30); // of the 40 seeds
}

TEST_CASE_FIXTURE(VillageGame, "a house goes up with someone living in it") {
  CHECK_FALSE(record());
  visit();
  const auto r = record();
  CHECK(isDoor(blockAt(game.world(), r->origin + glm::ivec3(2, 1, 4))));
  CHECK(isBed(blockAt(game.world(), r->origin + glm::ivec3(1, 1, 1))));
  const Entity *e = villager();
  REQUIRE(e);
  CHECK(e->variant == r->variant);
  CHECK(e->max_health == 0); // nothing can hurt them yet

  SUBCASE("they stop and listen") {
    const EntityId them = e->id;
    game.findPlayer(id)->position = e->body.position + glm::vec3(1.0f, 0.0f, 0.0f);
    conn.send(InteractEntity{them});
    game.pump();
    CHECK(game.entities().find(them)->talk_ms > 0);
  }
  SUBCASE("one villager, however long you stay") {
    seconds(5);
    int about = 0;
    for (const auto &[eid, other] : game.entities().all())
      about += other.kind == EntityKind::Villager && other.variant == r->variant;
    CHECK(about == 1);
  }
}

TEST_CASE_FIXTURE(VillageGame, "no house goes up over what someone has changed") {
  // A block in every place the cell would try.
  for (int n = 0; n < homestead::kCandidates; ++n) {
    const glm::ivec2 c = homestead::candidate(game_seed(), kHome, n);
    if (const auto floor = homestead::floorAt(game.world(), c)) {
      game.world().setBlockAt({c.x + 1, *floor + 1, c.y + 1}, BlockType::COBBLESTONE);
      CHECK_FALSE(homestead::floorAt(game.world(), c));
    }
  }
  seconds(3);
  REQUIRE(record());
  CHECK_FALSE(record()->built);
  CHECK_FALSE(villager());
}

TEST_CASE("houses are kept with the world") {
  TempDir dir;
  const std::vector<WorldSave::VillageRecord> villages{
      {{0, -1}, true, {12, 90, -40}, villagerVariant(BiomeType::DESERT, VillagerRole::Tinker, 99)},
      {{3, 3}, false, {}, 0}};
  REQUIRE(WorldSave::saveVillages(dir.path.string(), villages));
  std::vector<WorldSave::VillageRecord> back;
  REQUIRE(WorldSave::loadVillages(dir.path.string(), back));
  CHECK(back == villages);
}

TEST_CASE_FIXTURE(VillageGame, "a villager isn't about for someone far below") {
  visit();
  const auto r = record();
  REQUIRE(villager());
  game.findPlayer(id)->position = homestead::doorstep(r->origin) - glm::vec3(0, 110.0f, 0);
  seconds(2);
  CHECK_FALSE(villager());
}

TEST_CASE("a villager potters by their door without spinning about") {
  World world;
  for (int cx = 0; cx < 3; ++cx)
    for (int cz = 0; cz < 3; ++cz) world.loadChunkSync(cx, cz);
  constexpr int kBase = 200; // clear sky above the generated terrain
  fill(world, {4, kBase, 4}, {43, kBase, 43}, BlockType::STONE);
  const glm::vec3 home{24.5f, kBase + 1.0f, 24.5f};
  EntityStore store;
  Rng rng{7};
  const EntityId id = *store.spawn(EntityKind::Villager, home);
  store.find(id)->home = home;
  const std::vector<glm::vec3> players{home + glm::vec3(10.0f, 0.0f, 0.0f)};

  int about_turns = 0, since = 1000;
  float last = store.find(id)->yaw, furthest = 0.0f;
  for (int i = 0; i < 2400; ++i) { // two minutes
    store.tick(world, rng, players, {});
    const Entity &e = *store.find(id);
    ++since;
    if (std::abs(std::remainder(e.yaw - last, 360.0f)) > 100.0f) {
      about_turns += since < 10; // twice within half a second
      since = 0;
    }
    last = e.yaw;
    furthest = std::max(furthest, glm::distance(e.body.position, home));
  }
  CHECK(about_turns < 3);
  CHECK(furthest < 8.0f);
}

TEST_CASE_FIXTURE(VillageGame, "trading moves goods and coins, and only when it can") {
  visit();
  const Entity *e = villager();
  REQUIRE(e);
  const EntityId them = e->id;
  const std::vector<Offer> offers = shopOffers(e->variant);
  const auto selling = std::ranges::find_if(offers, [](const Offer &o) { return o.buy > 0; });
  REQUIRE(selling != offers.end());
  const uint8_t n = static_cast<uint8_t>(selling - offers.begin());
  PlayerState &me = *game.findPlayer(id);
  me.position = e->body.position + glm::vec3(1.0f, 0.0f, 0.0f);
  me.inventory = Inventory{};
  auto trade = [&](EntityId who, uint8_t offer, bool buying) {
    conn.send(Trade{who, offer, buying});
    game.pump();
  };

  trade(them, n, true);
  CHECK(countOf(me.inventory, {{selling->lot.id}, 1}) == 0); // no money
  me.coins = selling->buy + 3;
  trade(them, n, true);
  CHECK(countOf(me.inventory, {{selling->lot.id}, 1}) == selling->lot.count);
  CHECK(me.coins == 3);
  trade(them, 250, true);
  trade(999999, n, true);
  CHECK(me.coins == 3);

  const auto wanted = std::ranges::find_if(offers, [](const Offer &o) { return o.sell > 0; });
  if (wanted != offers.end()) {
    const uint8_t w = static_cast<uint8_t>(wanted - offers.begin());
    me.inventory = Inventory{};
    trade(them, w, false);
    CHECK(me.coins == 3); // nothing to sell
    me.inventory.add(wanted->lot);
    trade(them, w, false);
    CHECK(me.coins == 3 + wanted->sell);
    CHECK(countOf(me.inventory, {{wanted->lot.id}, 1}) == 0);
  }

  me.coins = 1000;
  me.position += glm::vec3(40.0f, 0.0f, 0.0f);
  trade(them, n, true);
  CHECK(me.coins == 1000); // too far
}

TEST_CASE_FIXTURE(VillageGame, "a swap takes what's asked and hands over the goods") {
  visit();
  REQUIRE(villager());
  const EntityId them = villager()->id;
  game.entities().find(them)->variant = villagerVariant(BiomeType::PLAINS, VillagerRole::Fisher, 0);
  const Recipe swap = swapOffers(game.entities().find(them)->variant)[0];
  PlayerState &me = *game.findPlayer(id);
  me.position = game.entities().find(them)->body.position + glm::vec3(1.0f, 0.0f, 0.0f);
  me.inventory = Inventory{};
  conn.send(Barter{them, 0});
  game.pump();
  CHECK(countOf(me.inventory, {{swap.makes.id}, 1}) == 0);
  for (const Ingredient &in : swap.needs) me.inventory.add({in.any_of.front(), in.count});
  conn.send(Barter{them, 0});
  game.pump();
  CHECK(countOf(me.inventory, {{swap.makes.id}, 1}) == swap.makes.count);
  for (const Ingredient &in : swap.needs) CHECK(countOf(me.inventory, in) == 0);
}

namespace {

// Midnight, someone watching from a distance, and a zombie beside the villager.
EntityId raid(VillageGame &g) {
  g.visit();
  g.conn.send(SetTimeOfDay{65800.0f});
  g.game.pump();
  const Entity *v = g.villager();
  REQUIRE(v);
  const auto z = g.game.entities().spawn(EntityKind::Zombie, v->body.position + glm::vec3(0.8f, 0, 0));
  REQUIRE(z);
  return *z;
}

} // namespace

TEST_CASE_FIXTURE(VillageGame, "a monster beats a villager, who is back after a rest") {
  ScopedDifficulty difficulty{Difficulty::Normal};
  const EntityId zombie = raid(*this);
  for (int i = 0; i < 40 && villager(); ++i) seconds(1);
  CHECK_FALSE(villager());
  game.entities().remove(zombie);
  seconds(60);
  CHECK_FALSE(villager()); // still resting
  seconds(Game::kVillagerRestMs / 1000);
  // This test's tiny render distance has let the ground go by now.
  loadSite(game.world(), {record()->origin.x, record()->origin.z});
  seconds(2);
  CHECK(villager());
}

TEST_CASE_FIXTURE(VillageGame, "Peaceful leaves villagers be") {
  ScopedDifficulty difficulty{Difficulty::Peaceful};
  raid(*this);
  seconds(30);
  CHECK(villager());
}

TEST_CASE_FIXTURE(VillageGame, "a player can't hurt a villager") {
  visit();
  const Entity *v = villager();
  REQUIRE(v);
  const EntityId them = v->id;
  game.findPlayer(id)->position = v->body.position + glm::vec3(1.0f, 0, 0);
  for (int i = 0; i < 40; ++i) {
    conn.send(AttackEntity{them});
    seconds(1);
  }
  CHECK(villager());
}

TEST_CASE_FIXTURE(VillageGame, "talking to a villager goes in the journal") {
  visit();
  const Entity *v = villager();
  REQUIRE(v);
  game.findPlayer(id)->position = v->body.position + glm::vec3(1.0f, 0, 0);
  CHECK_FALSE(game.findPlayer(id)->journal.did(Deed::TalkedVillager));
  conn.send(InteractEntity{v->id});
  game.pump();
  CHECK(game.findPlayer(id)->journal.did(Deed::TalkedVillager));
}

TEST_CASE_FIXTURE(VillageGame, "a farm is sown beside the house, and grows") {
  // Look through cells until one gets a farmer with room for a plot.
  std::optional<glm::ivec3> plot;
  for (int cx = 0; cx < 40 && !plot; ++cx) {
    const glm::ivec2 cell{cx * 3, 0};
    for (int n = 0; n < homestead::kCandidates; ++n)
      loadSite(game.world(), homestead::candidate(game_seed(), cell, n));
    game.findPlayer(id)->position = {cell.x * homestead::kCell + 80.0f, 250.0f, 80.0f};
    seconds(4);
    for (const auto &[key, r] : game.villageRecords()) {
      const glm::ivec3 at = r.origin + glm::ivec3(homestead::kFarmAt, 0, 0);
      if (r.built && isFarmland(blockAt(game.world(), at))) plot = at;
    }
  }
  REQUIRE(plot);
  CHECK(blockAt(game.world(), *plot + glm::ivec3(2, 0, 2)) == BlockType::WATER);
  auto growth = [&] {
    int stages = 0, crops = 0;
    for (int x = 0; x < homestead::kFarmSize; ++x)
      for (int z = 0; z < homestead::kFarmSize; ++z) {
        const BlockType b = blockAt(game.world(), *plot + glm::ivec3(x, 1, z));
        if (!isCrop(b)) continue;
        ++crops;
        stages += cropStage(b);
      }
    CHECK(crops == homestead::kFarmSize * homestead::kFarmSize - 1);
    return stages;
  };
  const int before = growth();
  seconds((kStageMs + kStageJitterMs) / 1000 + 2);
  CHECK(growth() > before);
}

TEST_CASE_FIXTURE(VillageGame, "building a house leaves placed logs alone") {
  visit();
  REQUIRE(record());
  const glm::ivec3 origin = record()->origin;
  // A log someone placed where a farm-wide clearing would reach.
  const glm::ivec3 log = origin + glm::ivec3(12, 2, 2);
  game.world().setBlockAt(log, BlockType::OAK_LOG);
  for (const BlockEdit &e : homestead::build(game.world(), BiomeType::PLAINS, origin, true))
    CHECK(e.pos != log);
}
