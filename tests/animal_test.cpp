#include "doctest/doctest.h"
#include "item/smelting.hpp"
#include "block/block_data.hpp"
#include "entity/entity_store.hpp"
#include "biome/biome_manager.hpp"
#include "core/seed.hpp"
#include "core/settings.hpp"
#include "test_util.hpp"
#include "world/world.hpp"

namespace {

constexpr int kBase = 200; // clear sky above chunk (0,0)

// An entity with a chosen brain on a hand-built rig in the sky.
struct BrainRig {
  World world;
  EntityStore store;
  Rng rng{77};
  std::vector<glm::vec3> players{{8.0f, kBase + 1.0f, 8.0f}};
  EntityId id = 0;

  BrainRig() { world.loadChunkSync(0, 0); }

  void spawn(glm::vec3 at, WanderOptions opts) {
    auto e = store.spawn(EntityKind::TestCreature, at);
    REQUIRE(e);
    id = *e;
    store.find(id)->brain = std::make_unique<WanderBrain>(opts);
  }
  const Entity &e() const { return *store.find(id); }
  void tick() { store.tick(world, rng, players); }
};

WanderOptions cautious(bool swim = false) {
  WanderOptions o;
  o.cautious = true;
  o.can_swim = swim;
  return o;
}

} // namespace

TEST_CASE("a cautious walker stays on an island ringed by water") {
  BrainRig r;
  fill(r.world, {2, kBase, 2}, {13, kBase, 13}, BlockType::WATER);
  fill(r.world, {6, kBase, 6}, {9, kBase, 9}, BlockType::STONE);
  r.spawn({8.0f, kBase + 1.0f, 8.0f}, cautious());
  for (int i = 0; i < 20 * 40; ++i) {
    r.tick();
    glm::vec3 p = r.e().body.position;
    REQUIRE(p.x > 5.4f);
    REQUIRE(p.x < 10.6f);
    REQUIRE(p.z > 5.4f);
    REQUIRE(p.z < 10.6f);
    REQUIRE_FALSE(r.e().body.inWater());
  }
}

TEST_CASE("a cautious walker won't step off a high platform") {
  BrainRig r;
  fill(r.world, {6, kBase, 6}, {9, kBase, 9}, BlockType::STONE); // nothing below
  r.spawn({8.0f, kBase + 1.0f, 8.0f}, cautious());
  for (int i = 0; i < 20 * 40; ++i) {
    r.tick();
    REQUIRE(r.e().body.position.y > kBase + 0.5f);
  }
}

TEST_CASE("a cautious walker steps down a single block") {
  BrainRig r;
  fill(r.world, {1, kBase, 1}, {14, kBase, 14}, BlockType::STONE);
  fill(r.world, {7, kBase + 1, 7}, {8, kBase + 1, 8}, BlockType::STONE);
  r.spawn({8.0f, kBase + 2.0f, 8.0f}, cautious());
  bool stepped_down = false;
  for (int i = 0; i < 20 * 60 && !stepped_down; ++i) {
    r.tick();
    stepped_down = r.e().body.on_ground && r.e().body.position.y < kBase + 1.5f;
  }
  CHECK(stepped_down);
}

TEST_CASE("a swimmer may walk into water") {
  BrainRig r;
  fill(r.world, {2, kBase, 2}, {13, kBase, 13}, BlockType::STONE);
  fill(r.world, {2, kBase + 1, 2}, {13, kBase + 1, 5}, BlockType::WATER);
  fill(r.world, {2, kBase + 1, 10}, {13, kBase + 1, 13}, BlockType::WATER);
  fill(r.world, {2, kBase + 1, 2}, {4, kBase + 1, 13}, BlockType::WATER);
  fill(r.world, {11, kBase + 1, 2}, {13, kBase + 1, 13}, BlockType::WATER);
  r.spawn({8.0f, kBase + 1.0f, 8.0f}, cautious(/*swim=*/true));
  bool swam = false;
  for (int i = 0; i < 20 * 60 && !swam; ++i) {
    r.tick();
    swam = r.e().body.inWater();
  }
  CHECK(swam);
}

TEST_CASE("a hopper jumps while walking on flat ground") {
  BrainRig r;
  fill(r.world, {1, kBase, 1}, {14, kBase, 14}, BlockType::STONE);
  WanderOptions o;
  o.hop = true;
  r.spawn({8.0f, kBase + 1.0f, 8.0f}, o);
  bool hopped = false;
  for (int i = 0; i < 20 * 20 && !hopped; ++i) {
    r.tick();
    hopped = r.e().body.position.y > kBase + 1.3f;
  }
  CHECK(hopped);
}

// ─── Animal definitions and spawning ───────────────────────────────────

#include "biome/biome_manager.hpp"
#include "block/crop.hpp"
#include "entity/animals.hpp"
#include "chunk/chunk.hpp"
#include "core/seed.hpp"
#include "world/worldgen_version.hpp"
#include <map>
#include "item/farming.hpp"

namespace {

// Something a survival player can get: a block that drops itself, or what a
// ripe crop gives (its produce and seeds; tilling grass turns up seeds too).
bool survivalFood(ItemId food) {
  if (food == ItemId::BERRIES) return true; // picked off berry bushes
  if (food == ItemId::RAW_PEBBLEFISH || food == ItemId::RAW_SUNFIN || food == ItemId::RAW_GLOWFIN)
    return true; // caught on a rod
  if (auto b = itemDef(food).places) return dropFor(*b) == food;
  std::mt19937 rng{5};
  for (int v = 1; v < 256; ++v) {
    auto b = static_cast<BlockType>(v);
    if (!isCrop(b)) continue;
    for (int i = 0; i < 20; ++i)
      for (const ItemStack &s : harvest(b, rng))
        if (s.id == food) return true;
  }
  return false;
}

} // namespace

TEST_CASE("most animals are hunted for raw meat; pets and the Shell Turtle can't be hit") {
  for (EntityKind k : kAnimalKinds) {
    const EntityTypeDef &d = entityType(k);
    CAPTURE(d.name);
    if (k == EntityKind::ShellTurtle) {
      CHECK(d.max_health == 0);
      CHECK(d.drops.empty());
      continue;
    }
    CHECK(d.max_health > 0);
    REQUIRE(d.drops.size() == 1); // meat only: feeding is how to get the rest
    CHECK(d.drops[0].id == ItemId::RAW_MEAT);
    CHECK(d.drops[0].count >= 1);
    if (k == EntityKind::Chicken) { // the one with a second drop: feathers, for arrows
      REQUIRE(d.chance_drops.size() == 1);
      CHECK(d.chance_drops[0].stack.id == ItemId::FEATHER);
      CHECK(d.chance_drops[0].stack.count >= 1);
      CHECK(d.chance_drops[0].chance > 0.5f);
      CHECK(d.chance_drops[0].chance <= 1.0f);
    } else {
      CHECK(d.chance_drops.empty());
    }
  }
  for (EntityKind k : kPetKinds) {
    CAPTURE(entityType(k).name);
    CHECK(entityType(k).max_health == 0);
  }
  // Bigger animals take more hits and give more.
  CHECK(entityType(EntityKind::Cow).max_health > entityType(EntityKind::Chicken).max_health);
  CHECK(entityType(EntityKind::Cow).drops[0].count > entityType(EntityKind::Bunny).drops[0].count);
}

TEST_CASE("raw meat cooks into cooked meat, which is a good meal") {
  CHECK(smeltResult(ItemId::RAW_MEAT) == ItemId::COOKED_MEAT);
  CHECK_FALSE(smeltResult(ItemId::COOKED_MEAT));
  CHECK(itemDef(ItemId::RAW_MEAT).food_heal > 0);
  CHECK(itemDef(ItemId::COOKED_MEAT).food_heal > itemDef(ItemId::RAW_MEAT).food_heal);
  CHECK(itemDef(ItemId::COOKED_MEAT).food_heal >= itemDef(ItemId::COOKED_SUNFIN).food_heal);
}

TEST_CASE("the animals are sized and fed") {
  for (EntityKind k : kAnimalKinds) {
    const EntityTypeDef &d = entityType(k);
    CAPTURE(d.name);
    REQUIRE(isAnimal(k));
    CHECK(d.walk_speed > 0.0f);
    CHECK(d.brain);
    REQUIRE_FALSE(d.animal->eats.empty());
    for (ItemId food : d.animal->eats) {
      CAPTURE(itemDef(food).name);
      CHECK(survivalFood(food));
    }
    if (isAggressive(k) || isMount(k) || k == EntityKind::Giraffe)
      CHECK(d.animal->product.empty()); // no gift: a heart's thanks enough
    else CHECK(isValidItem(d.animal->product.id));
    for (ItemId other : d.animal->other_products) CHECK(isValidItem(other));
    CHECK_FALSE(d.animal->biomes.empty());
    CHECK_FALSE(d.animal->ground.empty());
    int swinging = 0;
    for (const ModelBox &b : d.model) swinging += b.swing != 0;
    // A chicken has two legs; hooves (socks) swing with their legs. A
    // shark has none: its tail wags.
    if (entityType(k).swims) {
      CHECK(swinging == 0);
      continue;
    }
    const int legs = k == EntityKind::Chicken ? 2 : 4;
    CHECK(swinging > 0);
    CHECK(swinging % legs == 0);
    CHECK(swinging <= 2 * legs);
  }
  CHECK_FALSE(isAnimal(EntityKind::TestCreature));
  CHECK_FALSE(isAnimal(EntityKind::DroppedItem));
  CHECK(entityType(EntityKind::Bunny).animal->product.id == ItemId::BERRIES);
  CHECK(entityType(EntityKind::BlossomDeer).animal->product.id == ItemId::SWEET_PETALS);
  CHECK(entityType(EntityKind::Chicken).animal->product.id == ItemId::EGG);
  CHECK(entityType(EntityKind::Cow).animal->eats == std::vector<ItemId>{ItemId::WHEAT});
  CHECK(entityType(EntityKind::Cow).animal->product.id == ItemId::MILK);
  const AnimalDef &pig = *entityType(EntityKind::Pig).animal;
  CHECK(pig.eats == std::vector<ItemId>{ItemId::CARROT});
  CHECK(pig.product.id == itemForBlock(BlockType::BROWN_MUSHROOM));
  CHECK(pig.other_products == std::vector<ItemId>{itemForBlock(BlockType::RED_MUSHROOM)});
}

TEST_CASE("each animal spawns only in its biome, on its ground, by day") {
  for (EntityKind k : kAnimalKinds) {
    const AnimalDef &a = *entityType(k).animal;
    CAPTURE(entityType(k).name);
    World world;
    auto home = findBiomeChunk(a.biomes[0]);
    REQUIRE(home);
    glm::ivec3 good = groundIn(world, *home, a.ground[0]);

    CHECK(animalCanSpawn(k, world, good, 0.5f));            // noon
    CHECK_FALSE(animalCanSpawn(k, world, good, 0.0f));      // midnight
    CHECK_FALSE(animalCanSpawn(k, world, good, 0.9f));      // late evening

    glm::ivec3 rock = good + glm::ivec3(2, 0, 0);
    fill(world, rock, rock, BlockType::BEDROCK);            // nobody's ground
    CHECK_FALSE(animalCanSpawn(k, world, rock, 0.5f));

    // A biome it doesn't live in.
    BiomeType elsewhere = BiomeType::DESERT;
    for (BiomeType b : {BiomeType::DESERT, BiomeType::OCEAN, BiomeType::MOUNTAIN})
      if (std::find(a.biomes.begin(), a.biomes.end(), b) == a.biomes.end()) {
        elsewhere = b;
        break;
      }
    auto away = findBiomeChunk(elsewhere);
    REQUIRE(away);
    glm::ivec3 wrong = groundIn(world, *away, a.ground[0]);
    CHECK_FALSE(animalCanSpawn(k, world, wrong, 0.5f));
  }
}

TEST_CASE("on generated terrain, animals appear only where they live") {
  World world;
  for (int cx = -5; cx <= 5; ++cx)
    for (int cz = -5; cz <= 5; ++cz) world.loadChunkSync(cx, cz);
  EntityStore store;
  Spawner spawner;
  registerAnimalSpawns(spawner);
  Rng rng{2024};
  std::vector<glm::vec3> players{{8.0f, 100.0f, 8.0f}};
  for (int i = 0; i < 20 * 60; ++i) spawner.tick(store, world, rng, players, 0.5f);

  REQUIRE(store.size() > 0); // something lives around the origin
  for (const auto &[id, e] : store.all()) {
    REQUIRE(isAnimal(e.kind));
    const AnimalDef &a = *entityType(e.kind).animal;
    int cx = static_cast<int>(std::floor(e.body.position.x / kChunkWidth));
    int cz = static_cast<int>(std::floor(e.body.position.z / kChunkDepth));
    BiomeType b = BiomeManager::getBiomeForChunk(cx, cz);
    CAPTURE(entityType(e.kind).name);
    CHECK(std::find(a.biomes.begin(), a.biomes.end(), b) != a.biomes.end());
  }
}

TEST_CASE("no land animals spawn at night") {
  World world;
  for (int cx = -5; cx <= 5; ++cx)
    for (int cz = -5; cz <= 5; ++cz) world.loadChunkSync(cx, cz);
  EntityStore store;
  Spawner spawner;
  registerAnimalSpawns(spawner);
  Rng rng{2024};
  std::vector<glm::vec3> players{{8.0f, 100.0f, 8.0f}};
  for (int i = 0; i < 20 * 30; ++i) spawner.tick(store, world, rng, players, 0.0f);
  // Sharks keep to the deep sea at any hour; land animals wait for daylight.
  for (const auto &[id, e] : store.all()) CHECK(e.kind == EntityKind::Shark);
}

// ─── Wild animals that fight ───────────────────────────────────────────

namespace {
// A bear on a stone floor, held where it's put; the player's feet at `me`.
struct BearRig {
  BrainRig r;
  BearRig(glm::vec3 bear, glm::vec3 me) {
    fill(r.world, {0, kBase, 0}, {15, kBase, 15}, BlockType::STONE);
    fill(r.world, {0, kBase + 1, 0}, {15, kBase + 4, 15}, BlockType::AIR);
    auto e = r.store.spawn(EntityKind::GrizzlyBear, bear);
    REQUIRE(e);
    r.id = *e;
    r.players = {me};
  }
  Entity &bear() { return *r.store.find(r.id); }
  // A few ticks, the bear put back each time: is it going for them?
  void tick() { r.store.tick(r.world, r.rng, r.players, r.players); }
  bool attacking(int ticks = 5) {
    const glm::vec3 at = bear().body.position;
    for (int i = 0; i < ticks; ++i) {
      tick();
      bear().body.position = at;
      bear().body.velocity = glm::vec3(0.0f);
    }
    return bear().attacking;
  }
};
constexpr glm::vec3 kBearAt{8.0f, kBase + 1.0f, 8.0f};
} // namespace

TEST_CASE("a grizzly bear is a wild animal that fights, hunted for meat and calmed with berries") {
  const EntityTypeDef &d = entityType(EntityKind::GrizzlyBear);
  REQUIRE(isAnimal(EntityKind::GrizzlyBear));
  REQUIRE(isAggressive(EntityKind::GrizzlyBear));
  CHECK_FALSE(isEnemy(EntityKind::GrizzlyBear));
  CHECK_FALSE(isPetKind(EntityKind::GrizzlyBear));
  CHECK(d.max_health == 20);
  CHECK(d.aggressive->damage == 3);
  CHECK(d.drops[0].count == 4);
  CHECK(d.animal->eats == std::vector<ItemId>{ItemId::BERRIES});
  CHECK(d.animal->biomes == std::vector<BiomeType>{BiomeType::MOUNTAIN, BiomeType::TAIGA});
  for (EntityKind k : kAnimalKinds)
    CHECK(isAggressive(k) == (k == EntityKind::GrizzlyBear || k == EntityKind::Panda ||
                              k == EntityKind::Shark));
}

TEST_CASE("a bear leaves you be until you come close, then gives up once you're far off") {
  const float notice = entityType(EntityKind::GrizzlyBear).aggressive->notice;
  const float give_up = entityType(EntityKind::GrizzlyBear).aggressive->give_up;
  BearRig b(kBearAt, kBearAt + glm::vec3(notice + 2.0f, 0.0f, 0.0f));
  CHECK_FALSE(b.attacking());
  b.r.players = {kBearAt + glm::vec3(notice - 2.0f, 0.0f, 0.0f)};
  CHECK(b.attacking());
  // Backing off past where it noticed you isn't enough...
  b.r.players = {kBearAt + glm::vec3(notice + 4.0f, 0.0f, 0.0f)};
  CHECK(b.attacking());
  // ...but past give_up it is.
  b.r.players = {kBearAt + glm::vec3(give_up + 1.0f, 0.0f, 0.0f)};
  CHECK_FALSE(b.attacking());
}

TEST_CASE("a hit bear charges from further off; a fed one leaves everyone be") {
  BearRig b(kBearAt, kBearAt + glm::vec3(16.0f, 0.0f, 0.0f));
  CHECK_FALSE(b.attacking());
  b.bear().angry_ms = 10000;
  CHECK(b.attacking());
  b.bear().calm_ms = 10000;
  CHECK_FALSE(b.attacking());
  b.r.players = {kBearAt + glm::vec3(2.0f, 0.0f, 0.0f)}; // even right beside it
  CHECK_FALSE(b.attacking());
}

TEST_CASE("a charging bear closes in, faster than it walks") {
  BearRig b(kBearAt + glm::vec3(-4.0f, 0.0f, 0.0f), kBearAt + glm::vec3(3.0f, 0.0f, 0.0f));
  const float start = b.bear().body.position.x;
  for (int i = 0; i < 30; ++i) b.tick(); // a second and a half
  CHECK(b.bear().attacking);
  const float walk = entityType(EntityKind::GrizzlyBear).walk_speed;
  CHECK(b.bear().body.position.x - start > walk * 1.5f * 1.1f); // further than a walk
}

TEST_CASE("with no one to chase (Peaceful), a bear just wanders") {
  BearRig b(kBearAt, kBearAt + glm::vec3(1.0f, 0.0f, 0.0f));
  b.r.players.clear();
  b.bear().angry_ms = 10000;
  CHECK_FALSE(b.attacking(40));
}

TEST_CASE("a panda is grumpy: closer before it charges, softer than a bear, calmed by cherry leaves") {
  const EntityTypeDef &p = entityType(EntityKind::Panda), &b = entityType(EntityKind::GrizzlyBear);
  REQUIRE(isAggressive(EntityKind::Panda));
  CHECK(p.aggressive->notice == 5.0f);
  CHECK(p.aggressive->damage == 2);
  CHECK(p.max_health == 16);
  CHECK(p.aggressive->notice < b.aggressive->notice);
  CHECK(p.drops[0].count == 3);
  CHECK(p.animal->eats == std::vector<ItemId>{itemForBlock(BlockType::BAMBOO)});
  CHECK(p.animal->biomes == std::vector<BiomeType>{BiomeType::BAMBOO_FOREST});

  BearRig r(kBearAt, kBearAt + glm::vec3(6.5f, 0.0f, 0.0f));
  r.r.store.remove(r.r.id);
  auto panda = r.r.store.spawn(EntityKind::Panda, kBearAt);
  REQUIRE(panda);
  r.r.id = *panda;
  CHECK_FALSE(r.attacking()); // a bear would come for you here
  r.r.players = {kBearAt + glm::vec3(4.0f, 0.0f, 0.0f)};
  CHECK(r.attacking());
}

TEST_CASE("hooves and paws swing with the legs they sit on") {
  // A sock (a hoof, a paw) at a leg's foot, both swinging: it must pivot
  // about the leg's top as the leg does, or it slides off the leg's end.
  for (EntityKind k : {EntityKind::Cow, EntityKind::Horse, EntityKind::Panda,
                       EntityKind::GrizzlyBear}) {
    const EntityTypeDef &d = entityType(k);
    int socks = 0;
    for (const ModelBox &sock : d.model) {
      if (sock.swing == 0 || sock.pivot_y >= 0.0f) continue;
      for (const ModelBox &leg : d.model) {
        if (&leg == &sock || leg.swing != sock.swing || leg.size.y <= sock.size.y) continue;
        bool inside = leg.offset.x >= sock.offset.x && leg.offset.z >= sock.offset.z &&
                      leg.offset.x + leg.size.x <= sock.offset.x + sock.size.x &&
                      leg.offset.z + leg.size.z <= sock.offset.z + sock.size.z;
        if (inside) ++socks; // a sock swinging about its own top
      }
    }
    CHECK_MESSAGE(socks == 0, d.name);
  }
}

TEST_CASE("every land biome has animals, and fish in its water") {
  for (BiomeType b : {BiomeType::PLAINS, BiomeType::MOUNTAIN, BiomeType::DESERT,
                      BiomeType::TROPICAL, BiomeType::CHERRY, BiomeType::FOREST,
                      BiomeType::TAIGA, BiomeType::TUNDRA, BiomeType::SAVANNA, BiomeType::SWAMP,
                      BiomeType::BAMBOO_FOREST}) {
    CAPTURE(static_cast<int>(b));
    int animals = 0, fish = 0;
    for (EntityKind k : kAnimalKinds) {
      const auto &biomes = entityType(k).animal->biomes;
      animals += std::find(biomes.begin(), biomes.end(), b) != biomes.end();
    }
    for (EntityKind k : kFishKinds) {
      const auto &biomes = entityType(k).fish->biomes;
      fish += std::find(biomes.begin(), biomes.end(), b) != biomes.end();
    }
    CHECK(animals >= 1);
    CHECK(fish >= 1);
  }
}

// Where each creature lives. Changing a home is a choice: change it here too.
TEST_CASE("each creature spawns in its own biomes") {
  using enum BiomeType;
  using B = std::vector<BiomeType>;
  auto animal = [](EntityKind k) { return entityType(k).animal->biomes; };
  CHECK(animal(EntityKind::Woolly) == B{MOUNTAIN, PLAINS, TAIGA, TUNDRA});
  CHECK(animal(EntityKind::Bunny) == B{PLAINS, CHERRY, FOREST, TUNDRA, SWAMP});
  CHECK(animal(EntityKind::ShellTurtle) == B{TROPICAL});
  CHECK(animal(EntityKind::BlossomDeer) == B{CHERRY});
  CHECK(animal(EntityKind::Chicken) == B{PLAINS, TROPICAL, BAMBOO_FOREST});
  CHECK(animal(EntityKind::Pig) == B{PLAINS, FOREST, SWAMP});
  CHECK(animal(EntityKind::Cow) == B{PLAINS, CHERRY});
  CHECK(animal(EntityKind::GrizzlyBear) == B{MOUNTAIN, TAIGA});
  CHECK(animal(EntityKind::Horse) == B{PLAINS, SAVANNA});
  CHECK(animal(EntityKind::Giraffe) == B{SAVANNA});
  CHECK(animal(EntityKind::Camel) == B{DESERT, SAVANNA});
  CHECK(animal(EntityKind::Panda) == B{BAMBOO_FOREST});
  CHECK(animal(EntityKind::Shark) == B{OCEAN});
  CHECK(animal(EntityKind::Puppy) == B{PLAINS, MOUNTAIN, TAIGA});
  CHECK(animal(EntityKind::Kitten) == B{PLAINS, CHERRY, DESERT, FOREST, SAVANNA});
  // Farm animals and pets never in the wilds' extremes.
  for (EntityKind k : {EntityKind::Pig, EntityKind::Cow, EntityKind::Chicken}) {
    CAPTURE(static_cast<int>(k));
    for (BiomeType b : {MOUNTAIN, TUNDRA, DESERT, OCEAN}) {
      const auto homes = animal(k);
      CHECK(std::find(homes.begin(), homes.end(), b) == homes.end());
    }
  }
}

// Each animal's listed biomes must really offer the ground it stands on in
// generated land (v11), or it would never be seen there: the spawner wants
// both the chunk's biome and the animal's ground block under clear air.
TEST_CASE("every animal finds ground to spawn on in each of its biomes") {
  ScopedSeed seed;
  ScopedWorldgen v11(worldgen::kClimate);
  g_settings.world_seed = 12345;
  g_settings.noise_offset = noiseOffsetFor(12345);
  // A few chunks of each land biome, spread out.
  std::map<BiomeType, std::vector<std::vector<BlockType>>> sample;
  for (int cz = -60; cz < 60; cz += 5)
    for (int cx = -60; cx < 60; cx += 5) {
      const BiomeType b = BiomeManager::getBiomeForChunk(cx, cz);
      if (b == BiomeType::OCEAN || sample[b].size() >= 4) continue;
      Chunk c(cx, cz);
      c.init();
      auto &blocks = sample[b].emplace_back();
      for (int z = 0; z < kChunkDepth; ++z)
        for (int x = 0; x < kChunkWidth; ++x) {
          // The spawner's ground: the first block from the top it can't
          // walk through, with room over it.
          int y = kChunkHeight - 3;
          while (y > 0 && isPassable(c.at(x, y, z))) --y;
          if (isPassable(c.at(x, y + 1, z)) && isPassable(c.at(x, y + 2, z)))
            blocks.push_back(c.at(x, y, z));
        }
    }
  for (EntityKind k : kAnimalKinds) {
    if (k == EntityKind::Shark) continue; // the open sea, not ground
    const AnimalDef &a = *entityType(k).animal;
    for (BiomeType b : a.biomes) {
      CAPTURE(entityType(k).name);
      CAPTURE(static_cast<int>(b));
      REQUIRE_FALSE(sample[b].empty());
      int found = 0;
      for (const auto &chunk : sample[b])
        found += std::count_if(chunk.begin(), chunk.end(), [&](BlockType g) {
          return std::find(a.ground.begin(), a.ground.end(), g) != a.ground.end();
        });
      CHECK(found >= 32); // plenty, over a few chunks
    }
  }
}

// ─── Staying in the land they suit ─────────────────────────────────────

TEST_CASE("a wild animal turns back at the edge of the biomes it suits") {
  ScopedSeed seed_guard; // before the World, which reads the settings as it generates
  ScopedWorldgen version(worldgen::kBiomes);
  g_settings.world_seed = 12345;
  g_settings.noise_offset = noiseOffsetFor(12345);

  const auto &suits = entityType(EntityKind::Woolly).animal->biomes;
  auto fits = [&](int cx, int cz) {
    const BiomeType b = BiomeManager::getBiomeForChunk(cx, cz);
    return b == BiomeType::OCEAN || std::find(suits.begin(), suits.end(), b) != suits.end();
  };
  // A chunk it suits, with one it doesn't just to the east, and land it suits
  // to the west and along the sides, so it has somewhere to turn back to.
  std::optional<glm::ivec2> edge;
  for (int cz = -60; cz < 60 && !edge; ++cz)
    for (int cx = -60; cx < 60 && !edge; ++cx)
      if (fits(cx, cz) && !fits(cx + 1, cz) && fits(cx - 1, cz) &&
          BiomeManager::getBiomeForChunk(cx, cz) != BiomeType::OCEAN)
        edge = glm::ivec2(cx, cz);
  REQUIRE(edge);

  World world;
  for (int dx = -1; dx <= 1; ++dx)
    for (int dz = -1; dz <= 1; ++dz) world.loadChunkSync(edge->x + dx, edge->y + dz);
  const int x0 = (edge->x - 1) * kChunkWidth, x1 = (edge->x + 2) * kChunkWidth - 1;
  const int z0 = (edge->y - 1) * kChunkDepth, z1 = (edge->y + 2) * kChunkDepth - 1;
  fill(world, {x0, kBase, z0}, {x1, kBase, z1}, BlockType::STONE);
  fill(world, {x0, kBase + 1, z0}, {x1, kBase + 6, z1}, BlockType::AIR);

  EntityStore store;
  Rng rng{5};
  const float east_edge = static_cast<float>((edge->x + 1) * kChunkWidth);
  const auto id = store.spawn(EntityKind::Woolly, {east_edge - 1.0f, kBase + 1.0f,
                                                   (edge->y + 0.5f) * kChunkDepth});
  REQUIRE(id);
  bool strayed = false;
  for (int i = 0; i < 20 * 120; ++i) { // two minutes of wandering
    store.tick(world, rng, {});
    const glm::vec3 p = store.find(*id)->body.position;
    // From a chunk it suits, it never sets foot in one that doesn't.
    strayed |= !fits(static_cast<int>(std::floor(p.x / kChunkWidth)),
                     static_cast<int>(std::floor(p.z / kChunkDepth)));
  }
  CHECK_FALSE(strayed);
}

TEST_CASE("a turtle may swim out of its tropical shore into the sea") {
  CHECK(entityType(EntityKind::ShellTurtle).animal->biomes ==
        std::vector<BiomeType>{BiomeType::TROPICAL});
  ScopedSeed seed_guard;
  ScopedWorldgen version(worldgen::kBiomes);
  // Tropical land with the sea just to the east, in some world or other.
  std::optional<glm::ivec2> shore;
  for (uint32_t seed : {12345u, 7u, 99u, 2024u, 31u, 8u}) {
    g_settings.world_seed = seed;
    g_settings.noise_offset = noiseOffsetFor(seed);
    for (int cz = -80; cz < 80 && !shore; ++cz)
      for (int cx = -80; cx < 80 && !shore; ++cx)
        if (BiomeManager::getBiomeForChunk(cx, cz) == BiomeType::TROPICAL &&
            BiomeManager::getBiomeForChunk(cx + 1, cz) == BiomeType::OCEAN)
          shore = glm::ivec2(cx, cz);
    if (shore) break;
  }
  REQUIRE(shore);
  World world;
  for (int dx = 0; dx <= 1; ++dx) world.loadChunkSync(shore->x + dx, shore->y);
  const int x0 = shore->x * kChunkWidth, z0 = shore->y * kChunkDepth;
  fill(world, {x0, kBase, z0}, {x0 + 31, kBase + 3, z0 + 15}, BlockType::WATER);
  EntityStore store;
  Rng rng{9};
  const float east_edge = static_cast<float>(x0 + kChunkWidth);
  const auto id = store.spawn(EntityKind::ShellTurtle, {east_edge - 1.0f, kBase + 1.0f, z0 + 8.0f});
  REQUIRE(id);
  float furthest = -1e9f;
  for (int i = 0; i < 20 * 120; ++i) {
    store.tick(world, rng, {});
    furthest = std::max(furthest, store.find(*id)->body.position.x);
  }
  CHECK(furthest > east_edge); // it went out over the sea chunk
}

// ─── Water ─────────────────────────────────────────────────────────────

TEST_CASE("a bunny hopping about never lands in the water beside it") {
  World world;
  world.loadChunkSync(0, 0);
  fill(world, {0, kBase - 1, 0}, {15, kBase - 1, 15}, BlockType::STONE);
  fill(world, {0, kBase, 0}, {15, kBase + 4, 15}, BlockType::AIR);
  fill(world, {0, kBase, 0}, {15, kBase, 15}, BlockType::STONE);
  fill(world, {7, kBase, 0}, {10, kBase, 15}, BlockType::WATER); // a river across it
  fill(world, {7, kBase - 1, 0}, {10, kBase - 1, 15}, BlockType::STONE);
  int wet_ticks = 0;
  for (uint32_t seed = 1; seed <= 8; ++seed) {
    EntityStore store;
    Rng rng{seed};
    const auto id = store.spawn(EntityKind::Bunny, {5.5f, kBase + 1.0f, 8.0f});
    REQUIRE(id);
    for (int i = 0; i < 20 * 90; ++i) {
      store.tick(world, rng, {});
      const glm::vec3 p = store.find(*id)->body.position;
      if (isLiquid(world.getBlockAt(glm::vec3(p.x, p.y + 0.1f, p.z)))) ++wet_ticks;
    }
  }
  CHECK(wet_ticks == 0);
}

// ─── Crowding ──────────────────────────────────────────────────────────

TEST_CASE("animals spawn in small herds, not crowds") {
  World world;
  for (int cx = -3; cx <= 3; ++cx)
    for (int cz = -3; cz <= 3; ++cz) world.loadChunkSync(cx, cz);
  fill(world, {-48, kBase, -48}, {47, kBase, 47}, BlockType::STONE);
  fill(world, {-48, kBase + 1, -48}, {47, kBase + 4, 47}, BlockType::AIR);

  EntityStore store;
  Spawner spawner;
  SpawnRule rule;
  rule.kind = EntityKind::Cow;
  rule.max_per_player = 200; // the cap isn't what limits it here
  rule.interval_ms = EntityStore::kTickMs;
  spawner.addRule(rule);
  Rng rng{11};
  int worst = 0, spawned = 0;
  SpawnHooks hooks;
  hooks.spawned = [&](Entity &fresh, const SpawnRule &) {
    ++spawned;
    int others = 0;
    for (const auto &[id, e] : store.all())
      if (&e != &fresh && e.kind == fresh.kind &&
          glm::length(glm::vec2(e.body.position.x - fresh.body.position.x,
                                e.body.position.z - fresh.body.position.z)) <= Spawner::kHerdRadius)
        ++others;
    worst = std::max(worst, others);
  };
  std::vector<glm::vec3> players{{0.0f, kBase + 1.0f, 0.0f}};
  for (int i = 0; i < 20 * 600; ++i) spawner.tick(store, world, rng, players, 0.5f, Difficulty::Normal, hooks);
  REQUIRE(spawned > 10);
  CHECK(worst < Spawner::kHerdMax); // never a newcomer into a crowd
}

TEST_CASE("crowded counts only its own kind, and not tamed pets") {
  EntityStore store;
  const glm::vec3 at{10.0f, 100.0f, 10.0f};
  for (int i = 0; i < Spawner::kHerdMax; ++i) store.spawn(EntityKind::Pig, at + glm::vec3(i, 0, 0));
  CHECK(Spawner::crowded(store, EntityKind::Pig, at));
  CHECK_FALSE(Spawner::crowded(store, EntityKind::Cow, at));
  CHECK_FALSE(Spawner::crowded(store, EntityKind::Pig, at + glm::vec3(Spawner::kHerdRadius + 2, 0, 0)));
  for (auto &[id, e] : store.all()) {
    e.pet = PetOwner{};
  }
  CHECK_FALSE(Spawner::crowded(store, EntityKind::Pig, at));
}
