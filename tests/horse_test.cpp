// Horses: tamed with treats, then ridden like a boat on land.
#include "doctest/doctest.h"
#include "block/block_data.hpp"
#include "entity/boat.hpp"
#include "entity/brain.hpp"
#include "entity/entity_store.hpp"
#include "entity/horse.hpp"
#include "physics/physics_body.hpp"
#include "sim/game.hpp"
#include "sim/local_connection.hpp"
#include "test_util.hpp"
#include "world/world.hpp"
#include <cmath>

namespace {

constexpr int kBase = 200; // a stone field in the sky: clear air above

// A stone field over chunks x 0..2, z 0, with a horse on it facing +X.
struct Paddock {
  ScopedRenderDistance rd{0};
  World world;
  HorseState horse;
  static constexpr float kGround = kBase + 1.0f;

  Paddock() {
    for (int cx = 0; cx < 3; ++cx) world.loadChunkSync(cx, 0);
    fill(world, {0, kBase - 2, 0}, {47, kBase, 15}, BlockType::STONE);
    fill(world, {0, kBase + 1, 0}, {47, kBase + 10, 15}, BlockType::AIR);
    horse.position = {4.5f, kGround, 8.0f};
    horse.yaw = 90.0f;
    ride(0.1f, {}); // settle onto the ground
  }
  void ride(float seconds, HorseInput in, float dt = 1.0f / 60.0f) {
    for (float t = 0.0f; t < seconds; t += dt) steerHorse(horse, in, world, dt);
  }
  static HorseInput ahead(float look = 90.0f) { return {true, false, false, look}; }
};

} // namespace

// ─── The animal ────────────────────────────────────────────────────────

TEST_CASE("a horse is a plains animal tamed with five treats of wheat or carrots, and ridden") {
  const EntityTypeDef &d = entityType(EntityKind::Horse);
  REQUIRE(isAnimal(EntityKind::Horse));
  CHECK(isMount(EntityKind::Horse));
  CHECK(isPetKind(EntityKind::Horse)); // tamed like one, so it's saved like one
  CHECK_FALSE(isAggressive(EntityKind::Horse));
  CHECK(d.animal->tame_treats == 5);
  CHECK(d.animal->eats == std::vector<ItemId>{ItemId::WHEAT, ItemId::CARROT});
  CHECK(d.animal->biomes == std::vector<BiomeType>{BiomeType::PLAINS, BiomeType::SAVANNA});
  CHECK(d.animal->product.empty());
  CHECK(d.max_health > 0); // a wild one can be hunted
  CHECK(d.drops[0].id == ItemId::RAW_MEAT);
  for (EntityKind k : kAnimalKinds)
    CHECK(isMount(k) == (k == EntityKind::Horse || k == EntityKind::Camel));
  // A saddle shows once tamed.
  int saddle = 0;
  for (const ModelBox &b : d.model) saddle += b.collar || b.collar_tag;
  CHECK(saddle >= 2);
}

TEST_CASE("a wild horse grazes; a tamed one stands where it's left") {
  ScopedRenderDistance rd{0};
  World world;
  world.loadChunkSync(0, 0);
  fill(world, {0, kBase, 0}, {15, kBase, 15}, BlockType::STONE);
  fill(world, {0, kBase + 1, 0}, {15, kBase + 4, 15}, BlockType::AIR);
  EntityStore store;
  Rng rng{3};
  const glm::vec3 at{8.0f, kBase + 1.0f, 8.0f};
  auto wild = store.spawn(EntityKind::Horse, at);
  auto tame = store.spawn(EntityKind::Horse, at + glm::vec3(0.0f, 0.0f, 3.0f));
  REQUIRE((wild && tame));
  store.find(*tame)->pet = PetOwner{};
  std::vector<glm::vec3> players{at + glm::vec3(1.0f, 0.0f, 0.0f)};
  bool wandered = false;
  for (int i = 0; i < 20 * 20; ++i) {
    store.tick(world, rng, players);
    wandered |= glm::distance(store.find(*wild)->body.position, at) > 1.0f;
    REQUIRE(glm::distance(store.find(*tame)->body.position, at + glm::vec3(0.0f, 0.0f, 3.0f)) < 0.05f);
  }
  CHECK(wandered);
}

// ─── Riding ────────────────────────────────────────────────────────────

TEST_CASE_FIXTURE(Paddock, "W gallops up to 9 blocks a second, toward the look") {
  ride(2.0f, ahead());
  CHECK(horse.speed == doctest::Approx(kHorseGallop));
  const float x = horse.position.x;
  ride(1.0f, ahead());
  CHECK(horse.position.x - x == doctest::Approx(kHorseGallop).epsilon(0.05));
  CHECK(horse.position.z == doctest::Approx(8.0f));
  ride(1.0f, ahead(180.0f)); // look +Z: it turns that way
  CHECK(horse.yaw == doctest::Approx(180.0f));
  CHECK(horse.position.z > 9.0f);
}

TEST_CASE_FIXTURE(Paddock, "it pulls up with no keys, and S backs it up slowly") {
  ride(1.5f, ahead());
  ride(1.0f, {});
  CHECK(horse.speed == 0.0f);
  const float x = horse.position.x;
  ride(1.0f, {false, true, false, 90.0f});
  CHECK(horse.speed == doctest::Approx(-kHorseReverse));
  CHECK(horse.position.x < x);
}

TEST_CASE_FIXTURE(Paddock, "Space jumps about 1.6 blocks, from the ground only") {
  CHECK(horse.on_ground);
  float top = horse.position.y;
  ride(0.05f, {false, false, true, 90.0f});
  for (int i = 0; i < 60; ++i) {
    ride(1.0f / 60.0f, {false, false, true, 90.0f}); // held: no jumping in the air
    top = std::max(top, horse.position.y);
  }
  CHECK(top - kGround == doctest::Approx(kHorseJumpHeight).epsilon(0.1));
  CHECK(top - kGround < 2.0f);
}

TEST_CASE_FIXTURE(Paddock, "it walks up a block without jumping, and jumps a fence") {
  fill(world, {8, kBase + 1, 0}, {47, kBase + 1, 15}, BlockType::STONE); // a step up
  ride(2.0f, ahead());
  CHECK(horse.position.x > 12.0f);
  CHECK(horse.position.y == doctest::Approx(kGround + 1.0f));

  // A fence across the field: it stops at it, then clears it with a jump.
  fill(world, {20, kBase + 2, 0}, {20, kBase + 2, 15}, BlockType::OAK_FENCE);
  ride(3.0f, ahead());
  CHECK(horse.position.x < 20.0f);
  for (int i = 0; i < 120 && horse.position.x < 21.0f; ++i)
    ride(1.0f / 60.0f, {true, false, true, 90.0f});
  CHECK(horse.position.x > 21.0f);
}

TEST_CASE_FIXTURE(Paddock, "it never ends up inside a wall, however long the frame") {
  fill(world, {12, kBase + 1, 0}, {12, kBase + 4, 15}, BlockType::STONE);
  ride(3.0f, ahead(), 0.5f);
  PhysicsBody body;
  body.half_width = entityType(EntityKind::Horse).half_width;
  body.height = entityType(EntityKind::Horse).height;
  CHECK_FALSE(body.collidesAt(&world, horse.position));
  CHECK(horse.position.x < 12.0f);
}

TEST_CASE_FIXTURE(Paddock, "the Game takes moves along the ground, and nothing too far, high or solid") {
  const glm::vec3 from = horse.position;
  CHECK(horseMoveAllowed(world, from, from + glm::vec3(0.45f, 0.0f, 0.0f)));
  CHECK(horseMoveAllowed(world, from, from + glm::vec3(0.0f, 1.2f, 0.0f))); // a jump
  CHECK_FALSE(horseMoveAllowed(world, from, from + glm::vec3(kHorseMaxStep + 0.5f, 0.0f, 0.0f)));
  CHECK_FALSE(horseMoveAllowed(world, from, from + glm::vec3(0.0f, kHorseMaxRise + 0.5f, 0.0f)));
  CHECK_FALSE(horseMoveAllowed(world, from, from - glm::vec3(0.0f, 1.0f, 0.0f))); // into the ground
  CHECK_FALSE(horseMoveAllowed(world, from, glm::vec3(NAN, from.y, from.z)));
}

TEST_CASE("the saddle is on the horse's back, a little behind the middle") {
  const glm::vec3 at{1.0f, 2.0f, 3.0f};
  const glm::vec3 seat = saddlePosition(at, 90.0f); // facing +X
  CHECK(seat.y == doctest::Approx(at.y + kHorseSeatHeight));
  CHECK(seat.x < at.x);
  CHECK(riderSeat(EntityKind::Horse, at, 90.0f, 0) == seat);
  CHECK(riderSeat(EntityKind::Boat, at, 90.0f, 1) == seatPosition(at, 90.0f, 1));
}

// ─── In the water ──────────────────────────────────────────────────────

namespace {

// The paddock with a deep pool from x 12 to 40, its surface level with the
// field, and a bank a block higher past it.
struct Pond : Paddock {
  static constexpr float kSurface = kBase + 1.0f;
  static constexpr int kFloor = kBase - 5;
  Pond() {
    fill(world, {12, kFloor - 1, 0}, {47, kBase, 15}, BlockType::STONE);
    fill(world, {12, kFloor, 0}, {40, kBase, 15}, BlockType::WATER);
    fill(world, {41, kBase + 1, 0}, {47, kBase + 1, 15}, BlockType::STONE);
  }
  float waterline() const { return kMountWaterline * entityType(horse.kind).height; }
  void afloat(float x) {
    horse.position = {x, kSurface - 2.0f, 8.0f}; // underwater, to start
    horse.speed = horse.vertical = 0.0f;
    ride(3.0f, {});
  }
};

} // namespace

TEST_CASE_FIXTURE(Pond, "ridden into deep water, a horse floats with its back out and paddles") {
  ride(4.0f, ahead()); // off the field, into the pool
  REQUIRE(horse.position.x > 14.0f);
  CHECK(horse.position.y > kFloor + 1.0f); // not walking the bottom
  CHECK(horse.position.y + waterline() == doctest::Approx(kSurface).epsilon(0.001));
  // The rider sits clear of the water.
  CHECK(saddlePosition(horse.position, horse.yaw).y > kSurface);
  CHECK(horse.speed <= kHorseSwim);
  // It holds there, neither sinking nor bobbing off.
  const float y = horse.position.y;
  ride(2.0f, {});
  CHECK(horse.position.y == doctest::Approx(y).epsilon(0.001));
}

TEST_CASE_FIXTURE(Pond, "from deep down, it comes up to the surface") {
  afloat(20.5f);
  CHECK(horse.position.y + waterline() == doctest::Approx(kSurface).epsilon(0.001));
}

TEST_CASE_FIXTURE(Pond, "a horse can't climb a bank from the water, but Space heaves it out") {
  afloat(38.0f);
  ride(2.0f, ahead());
  CHECK(horse.position.x < 41.0f); // stuck against the bank
  ride(0.4f, {true, false, true, 90.0f}); // one heave
  ride(1.0f, {});                          // and pull up on the bank
  CHECK(horse.position.x > 41.0f);
  CHECK(horse.position.y == doctest::Approx(kBase + 2.0f).epsilon(0.0001));
  CHECK(horse.on_ground);
}

TEST_CASE_FIXTURE(Pond, "a camel floats, and heaves out, the same") {
  horse.kind = EntityKind::Camel;
  afloat(38.0f);
  CHECK(horse.position.y + waterline() == doctest::Approx(kSurface).epsilon(0.001));
  CHECK(mountSeat(EntityKind::Camel, horse.position, horse.yaw, 1).y > kSurface);
  ride(2.0f, ahead()); // up against the bank
  ride(0.5f, {true, false, true, 90.0f});
  ride(1.0f, {});
  CHECK(horse.position.x > 41.0f);
  CHECK(horse.position.y == doctest::Approx(kBase + 2.0f).epsilon(0.0001));
}

TEST_CASE_FIXTURE(Pond, "left in the water, a horse or camel still floats; wild ones too") {
  for (EntityKind kind : {EntityKind::Horse, EntityKind::Camel}) {
    CAPTURE(static_cast<int>(kind));
    for (bool tamed : {true, false}) {
      EntityStore store;
      Rng rng{3};
      const std::vector<glm::vec3> near{{20.5f, kSurface, 4.0f}}; // someone close by
      auto id = store.spawn(kind, {20.5f, kSurface - 3.0f, 8.0f});
      REQUIRE(id);
      if (tamed) store.find(*id)->pet = PetOwner{};
      for (int i = 0; i < 20 * 5; ++i) store.tick(world, rng, near); // five seconds
      const Entity &e = *store.find(*id);
      const float waterline = kMountWaterline * entityType(kind).height;
      CHECK(e.body.position.y + waterline == doctest::Approx(kSurface).epsilon(0.001));
    }
  }
}

TEST_CASE_FIXTURE(Pond, "it doesn't float on lava") {
  fill(world, {12, kFloor, 0}, {40, kBase, 15}, BlockType::LAVA);
  afloat(20.5f);
  CHECK(horse.position.y < kSurface - 2.0f); // it sinks, slowly
}

// ─── In the Game ───────────────────────────────────────────────────────

namespace {

std::vector<Event> pollAll(LocalConnection &conn) {
  std::vector<Event> out;
  conn.poll(out);
  return out;
}
template <class T> std::optional<T> find(const std::vector<Event> &evs) {
  for (const Event &e : evs)
    if (const T *t = std::get_if<T>(&e)) return *t;
  return std::nullopt;
}
bool rejected(const std::vector<Event> &evs) { return find<CommandRejected>(evs).has_value(); }
bool noticed(const std::vector<Event> &evs, std::string_view start) {
  for (const Event &e : evs)
    if (const auto *n = std::get_if<Notice>(&e))
      if (n->text.starts_with(start)) return true;
  return false;
}

// Two players on a stone field over chunk (0,0), a wild horse beside them.
struct Ranch {
  ScopedRenderDistance rd{0};
  Game game;
  LocalConnection a, b;
  PlayerId ida = 0, idb = 0;
  EntityId horse = 0;
  static inline const glm::vec3 kStand{4.5f, kBase + 1.0f, 8.5f};
  static inline const glm::vec3 kHorseAt{6.5f, kBase + 1.0f, 8.5f};

  Ranch() {
    game.spawner() = Spawner{};
    game.setMode(GameMode::Survival);
    ida = join(a);
    idb = join(b);
    game.world().loadChunkSync(0, 0);
    fill(game.world(), {0, kBase - 2, 0}, {15, kBase, 15}, BlockType::STONE);
    fill(game.world(), {0, kBase + 1, 0}, {15, kBase + 10, 15}, BlockType::AIR);
    stand(a, ida, kStand);
    stand(b, idb, kStand + glm::vec3(0.0f, 0.0f, 1.0f));
    auto h = game.entities().spawn(EntityKind::Horse, kHorseAt);
    REQUIRE(h);
    horse = *h;
  }
  PlayerId join(LocalConnection &conn) {
    game.addClient(conn);
    conn.send(Join{});
    game.pump();
    auto joined = find<Joined>(pollAll(conn));
    REQUIRE(joined);
    return joined->id;
  }
  PlayerState &ps(PlayerId id) { return *game.findPlayer(id); }
  Entity *h() { return game.entities().find(horse); }
  std::vector<Event> run(LocalConnection &conn, Command cmd) {
    conn.send(std::move(cmd));
    game.pump();
    return pollAll(conn);
  }
  MovePlayer move(PlayerId id, glm::vec3 at) {
    MovePlayer m;
    m.position = at;
    m.on_ground = true;
    m.respawn = ps(id).respawn;
    return m;
  }
  void stand(LocalConnection &conn, PlayerId id, glm::vec3 at) { run(conn, move(id, at)); }
  void hold(PlayerId id, ItemId item, uint16_t n = 1) {
    ps(id).inventory.set(ps(id).selected_slot, {item, n});
  }
  // Feeds it a treat, waiting out the treat cooldown first, the horse kept
  // in place.
  std::vector<Event> treat(LocalConnection &conn) {
    game.advance(1.05f);
    pollAll(conn);
    h()->body.position = kHorseAt;
    h()->body.velocity = glm::vec3(0.0f);
    return run(conn, InteractEntity{horse});
  }
  void tame() {
    hold(ida, ItemId::WHEAT, 5);
    for (int i = 0; i < 5; ++i) REQUIRE_FALSE(rejected(treat(a)));
    REQUIRE(h()->pet);
  }
};

} // namespace

TEST_CASE_FIXTURE(Ranch, "five treats tame a horse, which gets a saddle and stays put") {
  hold(ida, ItemId::CARROT, 5);
  for (int i = 0; i < 4; ++i) {
    REQUIRE_FALSE(rejected(treat(a)));
    CHECK_FALSE(h()->pet);
  }
  auto evs = treat(a);
  REQUIRE(h()->pet);
  CHECK(noticed(evs, "The Horse is yours!"));
  CHECK(h()->pet->collar >= 1); // the saddle blanket's colour
  // It doesn't follow its owner about, and it isn't drawn sitting.
  stand(a, ida, kStand + glm::vec3(0.0f, 0.0f, 5.0f));
  game.advance(1.0f);
  CHECK_FALSE(h()->follow);
  game.advance(0.05f);
  auto snap = find<EntitySnapshot>(pollAll(a));
  REQUIRE(snap);
  for (const EntityView &v : snap->entities)
    if (v.id == horse) CHECK_FALSE(v.sitting);
}

TEST_CASE_FIXTURE(Ranch, "taming takes a creature's level away") {
  const int base = entityType(EntityKind::Horse).max_health;
  h()->level = 5;
  h()->max_health = h()->health = base * 2;
  tame();
  CHECK(h()->level == 0);
  CHECK(h()->max_health == base);
  CHECK(h()->health == base);
}

TEST_CASE_FIXTURE(Ranch, "a tamed horse can't be hunted; a wild one can") {
  tame();
  CHECK(rejected(run(a, AttackEntity{horse})));
  CHECK(h()->health == entityType(EntityKind::Horse).max_health);
  auto wild = game.entities().spawn(EntityKind::Horse, kHorseAt + glm::vec3(0.0f, 0.0f, -2.0f));
  REQUIRE(wild);
  CHECK_FALSE(rejected(run(b, AttackEntity{*wild})));
}

TEST_CASE_FIXTURE(Ranch, "a wild horse can't be ridden") {
  CHECK(rejected(run(a, BoardBoat{horse})));
  CHECK(rejected(run(a, InteractEntity{horse}))); // and empty hands don't feed it
  CHECK_FALSE(ps(ida).riding);
}

TEST_CASE_FIXTURE(Ranch, "anyone can ride a tamed horse, one at a time") {
  tame();
  // Someone else's horse: b gets on with a right-click.
  hold(idb, ItemId::NONE, 0);
  auto evs = run(b, InteractEntity{horse});
  REQUIRE_FALSE(rejected(evs));
  auto riding = find<Riding>(evs);
  REQUIRE(riding);
  CHECK(riding->boat == horse);
  CHECK(riding->kind == EntityKind::Horse);
  REQUIRE(ps(idb).riding);
  CHECK(ps(idb).position == saddlePosition(h()->body.position, h()->yaw));
  // The owner can't get on too.
  CHECK(rejected(run(a, BoardBoat{horse})));
  // And a treat for a ridden horse is just a heart.
  hold(ida, ItemId::WHEAT, 1);
  CHECK_FALSE(rejected(run(a, InteractEntity{horse})));
  CHECK_FALSE(ps(ida).riding);
}

TEST_CASE_FIXTURE(Ranch, "the rider steers the horse; the Game refuses a bad move and puts it back") {
  tame();
  hold(ida, ItemId::NONE, 0);
  REQUIRE_FALSE(rejected(run(a, InteractEntity{horse})));
  const glm::vec3 from = h()->body.position;

  MovePlayer m = move(ida, {0, 0, 0}); // a rider's own position is ignored
  m.boat = horse;
  m.boat_position = from + glm::vec3(0.0f, 0.0f, -1.5f);
  m.boat_yaw = 0.0f;
  CHECK_FALSE(find<Riding>(run(a, m)));
  CHECK(h()->body.position == m.boat_position);
  CHECK(ps(ida).position == saddlePosition(m.boat_position, 0.0f));

  // Into the ground, or too far at once: put back.
  for (glm::vec3 to : {m.boat_position - glm::vec3(0.0f, 1.0f, 0.0f),
                       m.boat_position + glm::vec3(kHorseMaxStep + 1.0f, 0.0f, 0.0f)}) {
    MovePlayer bad = move(ida, {0, 0, 0});
    bad.boat = horse;
    bad.boat_position = to;
    auto back = find<Riding>(run(a, bad));
    REQUIRE(back);
    CHECK(back->position == m.boat_position);
    CHECK(back->kind == EntityKind::Horse);
  }
}

TEST_CASE_FIXTURE(Ranch, "a ridden horse moves only as its rider says") {
  tame();
  hold(ida, ItemId::NONE, 0);
  REQUIRE_FALSE(rejected(run(a, InteractEntity{horse})));
  const glm::vec3 at = h()->body.position;
  h()->body.velocity = {3.0f, 0.0f, 0.0f}; // nothing should carry it off
  game.advance(2.0f);
  CHECK(h()->body.position == at);
  CHECK(h()->ridden);
}

TEST_CASE_FIXTURE(Ranch, "getting off puts you on the ground beside it") {
  tame();
  hold(ida, ItemId::NONE, 0);
  REQUIRE_FALSE(rejected(run(a, InteractEntity{horse})));
  auto evs = run(a, LeaveBoat{});
  auto off = find<Riding>(evs);
  REQUIRE(off);
  CHECK(off->boat == 0);
  CHECK_FALSE(ps(ida).riding);
  const glm::vec3 p = ps(ida).position;
  CHECK(p.y == doctest::Approx(kBase + 1.0f));
  CHECK(glm::distance(glm::vec2(p.x, p.z), glm::vec2(kHorseAt.x, kHorseAt.z)) > 0.8f);
  CHECK(glm::distance(glm::vec2(p.x, p.z), glm::vec2(kHorseAt.x, kHorseAt.z)) < 2.5f);
  game.advance(0.2f);
  CHECK_FALSE(h()->ridden); // and it's its own horse again
}

TEST_CASE_FIXTURE(Ranch, "horses don't count toward the pet limit, and riding one isn't sailing") {
  for (int i = 0; i < Game::kMaxPets; ++i) {
    auto pup = game.entities().spawn(EntityKind::Puppy, kStand + glm::vec3(0.0f, 0.0f, -3.0f));
    REQUIRE(pup);
    game.entities().find(*pup)->pet = PetOwner{true, ps(ida).name, 1, true};
  }
  tame(); // the sixth treat-tamed animal, but a horse: allowed
  hold(ida, ItemId::NONE, 0);
  REQUIRE_FALSE(rejected(run(a, InteractEntity{horse})));
  CHECK_FALSE(ps(ida).journal.did(Deed::Sailed));
}

// ─── Camels ────────────────────────────────────────────────────────────

TEST_CASE("a camel lives in the desert, is tamed with five cactus, and carries two") {
  const EntityTypeDef &d = entityType(EntityKind::Camel);
  REQUIRE(isMount(EntityKind::Camel));
  CHECK(d.animal->tame_treats == 5);
  CHECK(d.animal->eats == std::vector<ItemId>{itemForBlock(BlockType::CACTUS)});
  CHECK(d.animal->biomes == std::vector<BiomeType>{BiomeType::DESERT, BiomeType::SAVANNA});
  CHECK(d.animal->ground == std::vector<BlockType>{BlockType::SAND, BlockType::DRY_GRASS});
  CHECK(d.mount->seats == 2);
  CHECK(d.mount->gallop < entityType(EntityKind::Horse).mount->gallop);
  CHECK(d.mount->jump_height < entityType(EntityKind::Horse).mount->jump_height);
  CHECK(d.drops[0].id == ItemId::RAW_MEAT);
  // The driver on the front hump, the passenger behind.
  const glm::vec3 front = mountSeat(EntityKind::Camel, {0, 0, 0}, 0.0f, 0);
  const glm::vec3 back = mountSeat(EntityKind::Camel, {0, 0, 0}, 0.0f, 1);
  CHECK(front.z < back.z); // yaw 0 faces -Z
  CHECK(front.y == doctest::Approx(kCamelSeatHeight));
}

TEST_CASE_FIXTURE(Paddock, "a camel plods at 6 blocks a second and hops a block") {
  horse.kind = EntityKind::Camel;
  ride(2.0f, ahead());
  CHECK(horse.speed == doctest::Approx(kCamelGallop));
  ride(2.0f, {});
  float top = horse.position.y;
  for (int i = 0; i < 60; ++i) {
    ride(1.0f / 60.0f, {false, false, true, 90.0f});
    top = std::max(top, horse.position.y);
  }
  CHECK(top - kGround == doctest::Approx(kCamelJumpHeight).epsilon(0.1));
}

TEST_CASE_FIXTURE(Ranch, "two can ride a tamed camel: the first drives, the second sits behind") {
  game.entities().remove(horse);
  auto c = game.entities().spawn(EntityKind::Camel, kHorseAt);
  REQUIRE(c);
  horse = *c;
  // Not until it's tamed.
  CHECK(rejected(run(a, BoardBoat{horse})));
  hold(ida, itemForBlock(BlockType::CACTUS), 5);
  for (int i = 0; i < 5; ++i) REQUIRE_FALSE(rejected(treat(a)));
  REQUIRE(h()->pet);

  hold(ida, ItemId::NONE, 0);
  hold(idb, ItemId::NONE, 0);
  auto ra = find<Riding>(run(a, InteractEntity{horse}));
  auto rb = find<Riding>(run(b, InteractEntity{horse}));
  REQUIRE((ra && rb));
  CHECK(ra->seat == 0);
  CHECK(rb->seat == 1);
  CHECK(rb->kind == EntityKind::Camel);
  CHECK(ps(idb).position == mountSeat(EntityKind::Camel, h()->body.position, h()->yaw, 1));

  // The driver steers, and the passenger goes along.
  MovePlayer m = move(ida, {0, 0, 0});
  m.boat = horse;
  m.boat_position = h()->body.position + glm::vec3(0.0f, 0.0f, 1.0f);
  m.boat_yaw = 180.0f;
  run(a, m);
  CHECK(h()->body.position == m.boat_position);
  CHECK(ps(idb).position == mountSeat(EntityKind::Camel, m.boat_position, 180.0f, 1));
  // The passenger's say doesn't move it.
  MovePlayer p = move(idb, {0, 0, 0});
  p.boat = horse;
  p.boat_position = m.boat_position + glm::vec3(1.0f, 0.0f, 0.0f);
  run(b, p);
  CHECK(h()->body.position == m.boat_position);
}

// ─── Giraffes ──────────────────────────────────────────────────────────

TEST_CASE_FIXTURE(Ranch, "a giraffe eats leaves, and a heart is all it gives") {
  game.entities().remove(horse);
  auto g = game.entities().spawn(EntityKind::Giraffe, kHorseAt);
  REQUIRE(g);
  CHECK(entityType(EntityKind::Giraffe).height > 2.5f);
  CHECK(entityType(EntityKind::Giraffe).animal->biomes == std::vector<BiomeType>{BiomeType::SAVANNA});
  hold(ida, itemForBlock(BlockType::OAK_LEAF), 1);
  CHECK_FALSE(rejected(run(a, InteractEntity{*g})));
  CHECK(game.entities().find(*g)->happy_ms > 0);
  game.advance(2.0f);
  for (const auto &[id, e] : game.entities().all()) CHECK(e.kind != EntityKind::DroppedItem);
  // A wild one can be hunted.
  CHECK_FALSE(rejected(run(b, AttackEntity{*g})));
}
