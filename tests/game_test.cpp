// Game is exercised through a LocalConnection exactly as Engine drives it,
// without a window: World::init() (shaders) is never called.
#include "progress/coins.hpp"
#include "block/bed.hpp"
#include "doctest/doctest.h"
#include "block/door.hpp"
#include "item/bow.hpp"
#include "item/farming.hpp"
#include "item/mining.hpp"
#include "item/tools.hpp"
#include "progress/creature_level.hpp"
#include "progress/feats.hpp"
#include "core/settings.hpp"
#include "entity/enemies.hpp"
#include "entity/brain.hpp"
#include "entity/fish.hpp"
#include "sim/game.hpp"
#include "sim/local_connection.hpp"
#include "test_util.hpp"
#include <algorithm>
#include <cmath>
#include <set>

namespace {

constexpr int kFull = Vitals::maxFor(0); // a new player's HP and SP

// Joining makes the Game stream chunks around the player. Radius 0 streams
// only the chunk each player stands in, so tests don't generate a full render
// distance of terrain and know exactly which chunks can appear.
struct SmallGame {
  // Laid out on v10's land at the origin, where a fresh world spawns you
  // (v11's lower land puts the spawn a few chunks away).
  ScopedWorldgen gen{worldgen::kLakes};
  ScopedRenderDistance rd{0};
  Game game;
  // Natural spawning would add animals mid-test; tests that want it add rules.
  // Fights roll a plain hit for the middle of each range, so damage is exact;
  // tests of the dice roll them themselves.
  SmallGame() {
    game.spawner() = Spawner{};
    game.dice().fix(10);
  }
};

std::vector<Event> pollAll(LocalConnection &conn) {
  std::vector<Event> out;
  conn.poll(out);
  return out;
}

// Sends Join, pumps, and returns the Joined reply.
Joined join(Game &game, LocalConnection &conn) {
  game.addClient(conn);
  conn.send(Join{});
  game.pump();
  auto events = pollAll(conn);
  // Chat (the backlog and "joined the game") is checked on its own.
  std::erase_if(events, [](const Event &e) { return std::holds_alternative<ChatMessage>(e); });
  REQUIRE(events.size() == 7);
  REQUIRE(std::holds_alternative<Joined>(events[0]));
  REQUIRE(std::holds_alternative<InventoryContents>(events[1]));
  REQUIRE(std::holds_alternative<KnownItems>(events[2])); // the starter kit, at least
  REQUIRE(std::holds_alternative<ProgressState>(events[3]));
  REQUIRE(std::holds_alternative<CoinState>(events[4]));
  REQUIRE(std::holds_alternative<VitalsChanged>(events[5]));
  REQUIRE(std::holds_alternative<Waypoints>(events[6]));
  return std::get<Joined>(events[0]);
}

} // namespace

TEST_CASE_FIXTURE(SmallGame, "advance runs whole fixed ticks and carries the remainder") {
  CHECK(game.advance(0.125f) == 2);  // 100 ms used, 25 ms carried
  CHECK(game.advance(0.025f) == 1);  // carried 25 + 25 = one more tick
  CHECK(game.advance(0.049f) == 0);
  CHECK(game.advance(0.0f) == 0);
}

TEST_CASE_FIXTURE(SmallGame, "the clock advances only on ticks") {
  float saved_scale = g_settings.time_scale;
  g_settings.time_scale = 72.0f;

  float t0 = game.clock().time_of_day;
  game.advance(0.04f); // under one tick
  CHECK(game.clock().time_of_day == t0);
  game.advance(0.02f); // crosses the tick boundary
  CHECK(game.clock().time_of_day ==
        doctest::Approx(t0 + Game::kTickSeconds * 72.0f));

  g_settings.time_scale = saved_scale;
}

TEST_CASE_FIXTURE(SmallGame, "joining a fresh world spawns on solid ground") {
  LocalConnection conn;
  Joined j = join(game, conn);

  CHECK(j.id != 0);
  REQUIRE(game.findPlayer(j.id) != nullptr);
  CHECK(game.findPlayer(j.id)->position == j.position);

  int cx = static_cast<int>(std::floor(j.position.x / kChunkWidth));
  int cz = static_cast<int>(std::floor(j.position.z / kChunkDepth));
  game.world().loadChunkSync(cx, cz);
  CHECK(game.world().isSolidBlock(static_cast<int>(std::floor(j.position.x)),
                                  static_cast<int>(j.position.y) - 1,
                                  static_cast<int>(std::floor(j.position.z))));
}

TEST_CASE_FIXTURE(SmallGame, "the first join restores the saved player") {
  WorldSave::LevelData level;
  level.time_of_day = 1000.0f;
  level.mode = GameMode::Creative; // flying is kept only where it's allowed
  WorldSave::PlayerData pd;
  pd.position = {12.5f, 90.0f, -7.5f};
  pd.yaw = 30.0f;
  pd.pitch = -10.0f;
  pd.selected_slot = 6;
  pd.fly_mode = 1;

  game.restore(level, {}, pd);
  CHECK(game.clock().time_of_day == 1000.0f);

  LocalConnection conn;
  Joined j = join(game, conn);
  CHECK(j.position == pd.position);
  CHECK(j.yaw == pd.yaw);
  CHECK(j.pitch == pd.pitch);
  CHECK(j.slot == 6);
  CHECK(j.fly);

  // A second client gets a fresh spawn, not the same saved record.
  LocalConnection conn2;
  Joined j2 = join(game, conn2);
  CHECK(j2.id != j.id);
  CHECK(j2.position != pd.position);
}

TEST_CASE_FIXTURE(SmallGame, "joining twice on one connection is ignored") {
  LocalConnection conn;
  join(game, conn);
  conn.send(Join{});
  game.pump();
  CHECK(pollAll(conn).empty());
}

TEST_CASE_FIXTURE(SmallGame, "SetTimeOfDay sets and wraps the clock") {
  LocalConnection conn;
  join(game, conn);

  conn.send(SetTimeOfDay{6 * 3600.0f});
  game.pump();
  CHECK(game.clock().time_of_day == 6 * 3600.0f);

  conn.send(SetTimeOfDay{24 * 3600.0f});
  game.pump();
  CHECK(game.clock().time_of_day == 0.0f);
}

TEST_CASE_FIXTURE(SmallGame, "MovePlayer updates the player's state") {
  LocalConnection conn;
  Joined j = join(game, conn);

  conn.send(MovePlayer{{40.5f, 70.0f, -8.5f}, 15.0f, -20.0f, true, true});
  game.pump();

  const PlayerState *ps = game.findPlayer(j.id);
  REQUIRE(ps);
  CHECK(ps->position == glm::vec3(40.5f, 70.0f, -8.5f));
  CHECK(ps->yaw == 15.0f);
  CHECK(ps->pitch == -20.0f);
  CHECK(ps->fly);
  CHECK(ps->crouch);
  CHECK(ps->height() == kPlayerCrouchHeight);
}

TEST_CASE_FIXTURE(SmallGame, "chunks stream around each player's position") {
  LocalConnection conn;
  join(game, conn);

  const glm::vec3 far{200.5f * kChunkWidth, 80.0f, 0.5f};
  conn.send(MovePlayer{far, 0.0f, 0.0f, false, false});
  game.pump();

  CHECK(waitForChunk(game.world(), 200, 0));
}

TEST_CASE_FIXTURE(SmallGame, "SelectSlot stores valid slots and rejects others") {
  LocalConnection conn;
  Joined j = join(game, conn);

  conn.send(SelectSlot{3});
  game.pump();
  CHECK(game.findPlayer(j.id)->selected_slot == 3);
  CHECK(pollAll(conn).empty());

  conn.send(SelectSlot{42});
  conn.send(SelectSlot{-1});
  game.pump();
  CHECK(game.findPlayer(j.id)->selected_slot == 3);
  auto events = pollAll(conn);
  REQUIRE(events.size() == 2);
  CHECK(std::holds_alternative<CommandRejected>(events[0]));
}

TEST_CASE_FIXTURE(SmallGame, "commands before Join are ignored") {
  LocalConnection conn;
  game.addClient(conn);
  conn.send(MovePlayer{{1.0f, 2.0f, 3.0f}, 0.0f, 0.0f, false, false});
  conn.send(SelectSlot{2});
  game.pump();
  CHECK(pollAll(conn).empty());
}

// ─── Block edits ───────────────────────────────────────────────────────

namespace {

// A joined player standing on the terrain of chunk (0,0), next to column
// (5,5). Two connections so broadcasts can be checked.
struct EditGame : SmallGame {
  LocalConnection conn, other;
  PlayerId id = 0;
  int ground = 0; // top solid block y in column (5,5)

  EditGame() {
    game.world().loadChunkSync(0, 0);
    for (int y = kChunkHeight - 1; y >= 0; --y) {
      BlockType b = game.world().getBlockAt(glm::vec3(5.5f, y + 0.5f, 5.5f));
      if (b != BlockType::AIR && b != BlockType::WATER) { ground = y; break; }
    }
    REQUIRE(ground > 0);
    id = join(game, conn).id;
    // A second player far away, only to observe broadcasts.
    game.addClient(other);
    other.send(Join{});
    game.pump();
    pollAll(other);
    pollAll(conn); // PlayerJoined about the observer
    moveTo({5.5f, ground + 1.0f, 8.5f});
  }

  void moveTo(glm::vec3 pos, bool crouch = false) {
    conn.send(MovePlayer{pos, 0.0f, 0.0f, false, crouch});
    game.pump();
  }

  BlockType at(glm::ivec3 p) const {
    return game.world().getBlockAt(glm::vec3(p) + 0.5f);
  }

  // Sends one command, pumps, and returns this client's events.
  std::vector<Event> run(Command cmd) {
    conn.send(std::move(cmd));
    game.pump();
    return pollAll(conn);
  }

  static bool rejected(const std::vector<Event> &evs) {
    return evs.size() == 1 && std::holds_alternative<CommandRejected>(evs[0]);
  }

  static int changes(const std::vector<Event> &evs) {
    int n = 0;
    for (const Event &e : evs) n += std::holds_alternative<BlockChanged>(e);
    return n;
  }

  const Inventory &inventory() const { return game.findPlayer(id)->inventory; }

  // Gives one of a block's item and selects the hotbar slot holding it.
  void hold(BlockType b) {
    run(GiveItem{itemForBlock(b), 1});
    for (int i = 0; i < kHotbarSlots; ++i)
      if (inventory().slot(i).id == itemForBlock(b)) {
        run(SelectSlot{i});
        return;
      }
    FAIL("item didn't land in the hotbar");
  }

  // How long the Game asks for: by the block, the tool and our level.
  int needMs(BlockType b, ItemId tool) const {
    const int ms = breakMs(b, tool);
    if (!game.rules().xp) return ms;
    return minedMs(ms, miningPercent(levelFor(game.findPlayer(id)->xp)));
  }

  // Breaks a block the way a survival player does: start, keep at it for as
  // long as the block and the held tool take, then break. (Creative breaks
  // at once; the wait does no harm.)
  std::vector<Event> mine(glm::ivec3 pos) {
    run(StartBreak{pos});
    int ms = needMs(at(pos), inventory().slot(game.findPlayer(id)->selected_slot).id);
    for (int t = 0; t < ms; t += Game::kTickMs) game.tick();
    pollAll(conn);
    pollAll(other); // snapshots and the like from the wait
    return run(BreakBlock{pos});
  }

  // Puts a tool in the hand (the selected slot), as if picked up.
  void wield(ItemId tool) {
    PlayerState &me = *game.findPlayer(id);
    me.inventory.set(me.selected_slot, {tool, 1});
  }

  // Places a block of the given type the way a player would: hold it, place.
  std::vector<Event> place(glm::ivec3 pos, BlockType b) {
    hold(b);
    return run(PlaceBlock{pos});
  }
};

} // namespace

TEST_CASE_FIXTURE(EditGame, "a valid break removes the block and broadcasts once") {
  glm::ivec3 target{5, ground, 5};
  auto evs = mine(target);

  CHECK(at(target) == BlockType::AIR);
  REQUIRE(changes(evs) == 1);
  REQUIRE(std::holds_alternative<BlockChanged>(evs[0]));
  CHECK(std::get<BlockChanged>(evs[0]).pos == target);
  CHECK(std::get<BlockChanged>(evs[0]).type == BlockType::AIR);
  auto seen = pollAll(other);
  REQUIRE(seen.size() == 2); // the change, and its sound
  CHECK(std::holds_alternative<BlockChanged>(seen[0]));
  CHECK(std::holds_alternative<SoundCue>(seen[1]));
}

TEST_CASE_FIXTURE(EditGame, "a valid place sets the block and broadcasts once") {
  glm::ivec3 target{5, ground + 1, 5};
  auto evs = place(target, BlockType::COBBLESTONE);

  CHECK(at(target) == BlockType::COBBLESTONE);
  REQUIRE(changes(evs) == 1);
  CHECK(std::get<BlockChanged>(evs[0]).type == BlockType::COBBLESTONE);
  auto seen = pollAll(other);
  REQUIRE(seen.size() == 2); // the change, and its sound
  CHECK(std::holds_alternative<SoundCue>(seen[1]));
}

TEST_CASE_FIXTURE(EditGame, "bedrock, water and air cannot be broken") {
  // Placed directly: generated bedrock isn't guaranteed at any one cell.
  glm::ivec3 bedrock{5, ground + 1, 5};
  game.world().setBlockAt(bedrock, BlockType::BEDROCK);
  CHECK(rejected(mine(bedrock)));
  CHECK(at(bedrock) == BlockType::BEDROCK);

  glm::ivec3 water{5, ground + 2, 5};
  game.world().setBlockAt(water, BlockType::WATER);
  CHECK(rejected(mine(water)));
  CHECK(at(water) == BlockType::WATER);

  CHECK(rejected(mine({5, ground + 3, 5})));
  CHECK(pollAll(other).empty());
}

TEST_CASE_FIXTURE(EditGame, "edits out of reach are rejected") {
  glm::ivec3 far{5, ground, 5};
  moveTo({5.5f, ground + 1.0f, 5.5f + 8.0f});
  CHECK(rejected(mine(far)));
  CHECK(rejected(place(far + glm::ivec3(0, 1, 0), BlockType::STONE)));
  CHECK(at(far) != BlockType::AIR);
}

TEST_CASE_FIXTURE(EditGame, "placing outside the world height is rejected") {
  moveTo({5.5f, kChunkHeight - 1.0f, 8.5f});
  CHECK(rejected(place({5, kChunkHeight, 5}, BlockType::STONE)));
  moveTo({5.5f, 0.0f, 8.5f});
  CHECK(rejected(place({5, -1, 5}, BlockType::STONE)));
}

TEST_CASE_FIXTURE(EditGame, "placing with nothing held or into an occupied cell is rejected") {
  run(SelectSlot{kHotbarSlots - 1}); // empty: the kit only fills slot 0
  CHECK(rejected(run(PlaceBlock{{5, ground + 1, 5}})));
  CHECK(at({5, ground + 1, 5}) == BlockType::AIR);
  CHECK(rejected(place({5, ground, 5}, BlockType::STONE)));
}

TEST_CASE_FIXTURE(EditGame, "placing into water replaces it") {
  glm::ivec3 water{5, ground + 1, 5};
  game.world().setBlockAt(water, BlockType::WATER);
  auto evs = place(water, BlockType::SAND);
  CHECK(at(water) == BlockType::SAND);
  CHECK(changes(evs) == 1);
}

TEST_CASE_FIXTURE(EditGame, "placing inside your own box is rejected") {
  const glm::vec3 feet{5.5f, ground + 1.0f, 5.5f};
  moveTo(feet);
  CHECK(rejected(place({5, ground + 1, 5}, BlockType::STONE)));
  CHECK(rejected(place({5, ground + 2, 5}, BlockType::STONE)));
  CHECK(changes(place({5, ground + 3, 5}, BlockType::STONE)) == 1);
}

TEST_CASE_FIXTURE(EditGame, "crouching lowers the box used for placement") {
  // Feet 0.4 into the cell: standing (1.8) reaches into ground+3,
  // crouched (1.5) stops below it.
  glm::ivec3 cell{5, ground + 3, 5};
  moveTo({5.5f, ground + 1.4f, 5.5f});
  CHECK(rejected(place(cell, BlockType::STONE)));

  moveTo({5.5f, ground + 1.4f, 5.5f}, /*crouch=*/true);
  CHECK(changes(place(cell, BlockType::STONE)) == 1);
  CHECK(at(cell) == BlockType::STONE);
}

TEST_CASE_FIXTURE(EditGame, "placing inside another player's box is rejected") {
  // Move the observer next to the target cell.
  other.send(MovePlayer{{5.5f, ground + 1.0f, 6.5f}, 0, 0, false, false});
  game.pump();
  CHECK(rejected(place({5, ground + 1, 6}, BlockType::STONE)));
}

TEST_CASE_FIXTURE(EditGame, "placing into an unloaded chunk is rejected") {
  // Both players stay in chunk (0,0), so chunk (-1,0) is never streamed.
  other.send(MovePlayer{{8.5f, ground + 1.0f, 8.5f}, 0, 0, false, false});
  moveTo({0.5f, ground + 1.0f, 5.5f});
  REQUIRE(game.world().getChunk(-1, 0) == nullptr);
  CHECK(rejected(place({-1, ground + 1, 5}, BlockType::STONE)));
}

TEST_CASE_FIXTURE(EditGame, "glowstone placed through the Game lights and unlights") {
  glm::ivec3 lamp{5, ground + 2, 5};
  REQUIRE(changes(place(lamp, BlockType::GLOWSTONE)) == 1);
  CHECK(game.world().getBlockLightAt(lamp + glm::ivec3(1, 0, 0)) > 0);

  REQUIRE(changes(mine(lamp)) == 1);
  CHECK(game.world().getBlockLightAt(lamp + glm::ivec3(1, 0, 0)) == 0);
}

// ─── Save / load ───────────────────────────────────────────────────────

TEST_CASE_FIXTURE(EditGame, "a played game round-trips through save and load") {
  ScopedSeed seed;
  TempDir dir;
  CHECK_FALSE(game.load(dir.path.string())); // empty dir: fresh world
  game.setMode(GameMode::Creative);            // so the saved flying is kept

  glm::ivec3 broken{5, ground, 5};
  glm::ivec3 placed{6, ground + 1, 5};
  REQUIRE(at(placed) == BlockType::AIR);
  REQUIRE(changes(mine(broken)) == 1);
  REQUIRE(changes(place(placed, BlockType::GLOWSTONE)) == 1);
  run(GiveItem{ItemId::DIAMOND, 3});
  run(MoveItems{0, 25, 0}); // glowstone into storage
  Inventory saved_inv = inventory();
  run(SelectSlot{7});
  conn.send(MovePlayer{{7.5f, ground + 1.0f, 9.5f}, 33.0f, -4.0f, true, false});
  conn.send(SetTimeOfDay{5000.0f});
  game.pump();

  // Save through the command, as F5 does.
  run(Save{});

  ScopedRenderDistance rd2{0};
  Game loaded;
  REQUIRE(loaded.load(dir.path.string()));
  CHECK(loaded.clock().time_of_day == 5000.0f);
  CHECK(loaded.mode() == GameMode::Creative);

  loaded.world().loadChunkSync(0, 0);
  auto blockAt = [&](glm::ivec3 p) {
    return loaded.world().getBlockAt(glm::vec3(p) + 0.5f);
  };
  CHECK(blockAt(broken) == BlockType::AIR);
  CHECK(blockAt(placed) == BlockType::GLOWSTONE);

  LocalConnection c;
  Joined j = join(loaded, c);
  CHECK(j.position == glm::vec3(7.5f, ground + 1.0f, 9.5f));
  CHECK(j.yaw == 33.0f);
  CHECK(j.pitch == -4.0f);
  CHECK(j.slot == 7);
  CHECK(j.fly);
  CHECK(loaded.findPlayer(j.id)->inventory.slots() == saved_inv.slots());
}

// ─── Discovery (items seen) ────────────────────────────────────────────

namespace {
bool seen(const Game &game, PlayerId id, ItemId item) {
  return game.findPlayer(id)->seen.test(static_cast<size_t>(item));
}
int heldCount(const Inventory &inv, ItemId id) {
  int n = 0;
  for (const ItemStack &s : inv.slots()) n += s.id == id ? s.count : 0;
  return n;
}
} // namespace

TEST_CASE_FIXTURE(EditGame, "items count as seen once they've been in the inventory") {
  CHECK(seen(game, id, itemForBlock(BlockType::GLOWSTONE))); // the starter kit
  CHECK_FALSE(seen(game, id, ItemId::RUBY));
  run(GiveItem{ItemId::RUBY, 1});
  CHECK(seen(game, id, ItemId::RUBY));

  glm::ivec3 target{5, ground, 5};
  ItemId drop = *dropFor(at(target));
  mine(target);
  CHECK(seen(game, id, drop));

  // Still seen after it's gone.
  for (int i = 0; i < kInventorySlots; ++i)
    if (inventory().slot(i).id == ItemId::RUBY) {
      run(SelectSlot{i});
      run(DropItem{true});
    }
  REQUIRE(heldCount(inventory(), ItemId::RUBY) == 0);
  CHECK(seen(game, id, ItemId::RUBY));
}

TEST_CASE_FIXTURE(EditGame, "the host's discoveries are saved, even for items they no longer have") {
  ScopedSeed seed;
  TempDir dir;
  CHECK_FALSE(game.load(dir.path.string()));
  run(GiveItem{ItemId::EMERALD, 1});
  for (int i = 0; i < kHotbarSlots; ++i)
    if (inventory().slot(i).id == ItemId::EMERALD) {
      run(SelectSlot{i});
      run(DropItem{true});
    }
  run(Save{});

  ScopedRenderDistance rd2{0};
  Game loaded;
  REQUIRE(loaded.load(dir.path.string()));
  LocalConnection c;
  Joined j = join(loaded, c);
  CHECK(seen(loaded, j.id, ItemId::EMERALD));
  CHECK(heldCount(loaded.findPlayer(j.id)->inventory, ItemId::EMERALD) == 0);
}

TEST_CASE_FIXTURE(EditGame, "a world from before crafting starts discoveries from the inventory") {
  ScopedSeed seed;
  TempDir dir;
  CHECK_FALSE(game.load(dir.path.string()));
  run(GiveItem{ItemId::DIAMOND, 2});
  run(Save{});
  std::filesystem::remove(dir.path / "discovered.dat");

  ScopedRenderDistance rd2{0};
  Game loaded;
  REQUIRE(loaded.load(dir.path.string()));
  LocalConnection c;
  Joined j = join(loaded, c);
  CHECK(seen(loaded, j.id, ItemId::DIAMOND));
  CHECK_FALSE(seen(loaded, j.id, ItemId::RUBY));
}

// ─── Crafting ──────────────────────────────────────────────────────────

namespace {
constexpr uint16_t kOakPlanksRecipe = 0, kTableRecipe = 5, kStoneBricksRecipe = 6,
                   kRedRecipe = 8;

std::string reason(const std::vector<Event> &evs) {
  for (const Event &e : evs)
    if (const auto *r = std::get_if<CommandRejected>(&e)) return r->reason;
  return "";
}
} // namespace

TEST_CASE_FIXTURE(EditGame, "planks can be made anywhere, and announce themselves") {
  run(GiveItem{itemForBlock(BlockType::OAK_LOG), 2});
  auto evs = run(Craft{kOakPlanksRecipe, false});
  CHECK(heldCount(inventory(), itemForBlock(BlockType::OAK_LOG)) == 1);
  CHECK(heldCount(inventory(), itemForBlock(BlockType::OAK_PLANKS)) == 4);
  const KnownItems *known = nullptr;
  for (const Event &e : evs)
    if (const auto *k = std::get_if<KnownItems>(&e)) known = k;
  REQUIRE(known);
  CHECK(known->ids == std::vector<ItemId>{itemForBlock(BlockType::OAK_PLANKS)});
}

TEST_CASE_FIXTURE(EditGame, "\"all\" crafts as many as the ingredients allow") {
  run(GiveItem{itemForBlock(BlockType::OAK_LOG), 3});
  run(Craft{kOakPlanksRecipe, true});
  CHECK(heldCount(inventory(), itemForBlock(BlockType::OAK_LOG)) == 0);
  CHECK(heldCount(inventory(), itemForBlock(BlockType::OAK_PLANKS)) == 12);
}

TEST_CASE_FIXTURE(EditGame, "a recipe you haven't discovered is refused in survival") {
  run(GiveItem{itemForBlock(BlockType::WHITE_BLOCK), 8});
  place({5, ground + 1, 5}, BlockType::CRAFTING_TABLE);
  auto evs = run(Craft{kRedRecipe, false}); // never seen a ruby
  CHECK(reason(evs) == "craft: you haven't discovered that yet");
  CHECK(heldCount(inventory(), itemForBlock(BlockType::WHITE_BLOCK)) == 8);
}

TEST_CASE_FIXTURE(EditGame, "table recipes need a Crafting Table in reach") {
  run(GiveItem{itemForBlock(BlockType::COBBLESTONE), 4});
  CHECK(reason(run(Craft{kStoneBricksRecipe, false})) == "craft: needs a Crafting Table nearby");

  // One just out of reach doesn't count...
  game.world().setBlockAt({5, ground + 1, 15}, BlockType::CRAFTING_TABLE);
  CHECK(reason(run(Craft{kStoneBricksRecipe, false})) == "craft: needs a Crafting Table nearby");
  CHECK(heldCount(inventory(), itemForBlock(BlockType::COBBLESTONE)) == 4);

  // ...one close by does.
  game.world().setBlockAt({5, ground + 1, 6}, BlockType::CRAFTING_TABLE);
  run(Craft{kStoneBricksRecipe, false});
  CHECK(heldCount(inventory(), itemForBlock(BlockType::STONE_BRICKS)) == 4);
  CHECK(heldCount(inventory(), itemForBlock(BlockType::COBBLESTONE)) == 0);
}

TEST_CASE_FIXTURE(EditGame, "missing ingredients, unknown recipes and a full inventory change nothing") {
  CHECK(reason(run(Craft{kTableRecipe, false})) == "craft: you haven't discovered that yet");
  run(GiveItem{itemForBlock(BlockType::PINE_PLANKS), 3});
  CHECK(reason(run(Craft{kTableRecipe, false})) == "craft: missing ingredients");
  CHECK(reason(run(Craft{9999, false})) == "craft: no such recipe");

  // Two logs in one slot (so it doesn't free up) and every other slot full.
  PlayerState &me = *game.findPlayer(id);
  for (int i = 0; i < kInventorySlots; ++i) me.inventory.set(i, {ItemId::COAL, 64});
  me.inventory.set(3, {itemForBlock(BlockType::OAK_LOG), 2});
  see(me.seen, itemForBlock(BlockType::OAK_LOG));
  Inventory before = me.inventory;
  CHECK(reason(run(Craft{kOakPlanksRecipe, false})) == "craft: no room in your inventory");
  CHECK(me.inventory.slots() == before.slots());
}

TEST_CASE_FIXTURE(EditGame, "creative knows every recipe") {
  // Put the ingredients straight in, so neither counts as seen.
  PlayerState &me = *game.findPlayer(id);
  me.inventory.set(20, {itemForBlock(BlockType::WHITE_BLOCK), 8});
  me.inventory.set(21, {itemForBlock(BlockType::POPPY), 1});
  game.world().setBlockAt({5, ground + 1, 6}, BlockType::CRAFTING_TABLE);
  CHECK(reason(run(Craft{kRedRecipe, false})) == "craft: you haven't discovered that yet");

  game.setMode(GameMode::Creative);
  run(Craft{kRedRecipe, false});
  CHECK(heldCount(inventory(), itemForBlock(BlockType::RED_BLOCK)) == 8);
}

// ─── Furnaces ──────────────────────────────────────────────────────────

namespace {
void runTicks(Game &game, int ticks) {
  for (int i = 0; i < ticks; ++i) game.tick();
}
int dropped(const Game &game, ItemId id) {
  int n = 0;
  for (const auto &[eid, e] : game.entities().all())
    if (e.kind == EntityKind::DroppedItem && e.item.id == id) n += e.item.count;
  return n;
}
} // namespace

TEST_CASE_FIXTURE(EditGame, "placing a furnace makes one; breaking it spills what's inside") {
  glm::ivec3 at_{5, ground + 1, 5};
  REQUIRE(changes(place(at_, BlockType::FURNACE)) == 1);
  Furnace *f = game.furnaceAt(at_);
  REQUIRE(f);
  f->input = {ItemId::RAW_IRON, 3};
  f->output = {ItemId::IRON_INGOT, 2};
  mine(at_);
  CHECK_FALSE(game.furnaceAt(at_));
  CHECK(dropped(game, ItemId::RAW_IRON) == 3);
  CHECK(dropped(game, ItemId::IRON_INGOT) == 2);
}

TEST_CASE_FIXTURE(EditGame, "a burning furnace glows, and goes dark when the fuel runs out") {
  glm::ivec3 at_{5, ground + 1, 5};
  place(at_, BlockType::FURNACE);
  Furnace *f = game.furnaceAt(at_);
  f->input = {itemForBlock(BlockType::SAND), 1};
  f->fuel = {ItemId::STICKS, 1};
  pollAll(conn);
  runTicks(game, 1);
  CHECK(at(at_) == BlockType::FURNACE_LIT);
  CHECK(game.world().getBlockLightAt(at_ + glm::ivec3(0, 1, 0)) == 12);
  bool told = false;
  for (const Event &e : pollAll(other))
    if (const auto *b = std::get_if<BlockChanged>(&e))
      told |= b->pos == at_ && b->type == BlockType::FURNACE_LIT;
  CHECK(told);

  runTicks(game, kSmeltMs / Game::kTickMs);
  CHECK(at(at_) == BlockType::FURNACE);
  CHECK(game.world().getBlockLightAt(at_ + glm::ivec3(0, 1, 0)) == 0);
  CHECK(game.furnaceAt(at_)->output.empty()); // half a stick isn't a whole item
  // Breaking a lit furnace gives a furnace back.
  game.furnaceAt(at_)->fuel = {ItemId::COAL, 1};
  runTicks(game, 1);
  REQUIRE(at(at_) == BlockType::FURNACE_LIT);
  wield(ItemId::WOOD_PICKAXE);
  mine(at_);
  CHECK(heldCount(inventory(), itemForBlock(BlockType::FURNACE)) == 1);
}

TEST_CASE_FIXTURE(EditGame, "furnaces are saved and keep cooking where nobody is") {
  ScopedSeed seed;
  TempDir dir;
  CHECK_FALSE(game.load(dir.path.string()));
  glm::ivec3 at_{5, ground + 1, 5};
  place(at_, BlockType::FURNACE);
  Furnace *f = game.furnaceAt(at_);
  f->input = {ItemId::RAW_GOLD, 4};
  f->fuel = {ItemId::COAL, 1};
  runTicks(game, 1); // lit
  run(Save{});

  ScopedRenderDistance rd2{0};
  Game loaded;
  REQUIRE(loaded.load(dir.path.string()));
  REQUIRE(loaded.furnaceAt(at_));
  CHECK(loaded.furnaceAt(at_)->lit());
  CHECK(loaded.world().getChunkCount() == 0); // nobody here: nothing loaded
  runTicks(loaded, 5 * kSmeltMs / Game::kTickMs);
  CHECK(loaded.furnaceAt(at_)->output == ItemStack{ItemId::GOLD_INGOT, 4});
  CHECK(loaded.furnaceAt(at_)->input.empty());
  // The coal burns out while still unloaded; the block shows it once loaded.
  runTicks(loaded, 8 * kSmeltMs / Game::kTickMs);
  loaded.world().loadChunkSync(0, 0);
  loaded.world().flushPendingEdits();
  CHECK(loaded.world().getBlockAt(glm::vec3(at_) + 0.5f) == BlockType::FURNACE);
}

namespace {
std::optional<ContainerView> lastView(const std::vector<Event> &evs) {
  std::optional<ContainerView> v;
  for (const Event &e : evs)
    if (const auto *c = std::get_if<ContainerView>(&e)) v = *c;
  return v;
}
} // namespace

TEST_CASE_FIXTURE(EditGame, "opening a furnace shows it; only furnaces in reach open") {
  glm::ivec3 at_{5, ground + 1, 5};
  CHECK(reason(run(OpenContainer{at_})) == "open: that isn't a furnace or a chest");
  place(at_, BlockType::FURNACE);
  game.furnaceAt(at_)->output = {ItemId::IRON_INGOT, 3};
  std::optional<ContainerView> v = lastView(run(OpenContainer{at_}));
  REQUIRE(v);
  CHECK(v->open);
  CHECK(v->pos == at_);
  CHECK(v->output == ItemStack{ItemId::IRON_INGOT, 3});

  game.world().setBlockAt({5, ground + 1, 15}, BlockType::FURNACE);
  CHECK(reason(run(OpenContainer{{5, ground + 1, 15}})) == "open: out of reach");
}

TEST_CASE_FIXTURE(EditGame, "items go in and out of a furnace by the slot rules") {
  glm::ivec3 at_{5, ground + 1, 5};
  place(at_, BlockType::FURNACE);
  PlayerState &me = *game.findPlayer(id);
  me.inventory.set(20, {ItemId::RAW_IRON, 5});
  me.inventory.set(21, {ItemId::COAL, 3});
  me.inventory.set(22, {itemForBlock(BlockType::DIRT), 4});
  run(OpenContainer{at_});

  CHECK(reason(run(MoveItems{20, kFurnaceFuel, 0})) == "move: not allowed");   // ore isn't fuel
  CHECK(reason(run(MoveItems{22, kFurnaceInput, 0})) == "move: not allowed");  // dirt won't smelt
  CHECK(reason(run(MoveItems{21, kFurnaceOutput, 0})) == "move: not allowed"); // nothing goes in there
  run(MoveItems{20, kFurnaceInput, 0});
  run(MoveItems{21, kFurnaceFuel, 1}); // one lump
  Furnace &f = *game.furnaceAt(at_);
  CHECK(f.input == ItemStack{ItemId::RAW_IRON, 5});
  CHECK(f.fuel == ItemStack{ItemId::COAL, 1});
  CHECK(me.inventory.slot(21) == ItemStack{ItemId::COAL, 2});
  CHECK(me.inventory.slot(20).empty());

  f.output = {ItemId::IRON_INGOT, 2};
  auto evs = run(MoveItems{kFurnaceOutput, 25, 0});
  CHECK(me.inventory.slot(25) == ItemStack{ItemId::IRON_INGOT, 2});
  CHECK(f.output.empty());
  REQUIRE(lastView(evs));
  CHECK(lastView(evs)->output.empty());

  // A swap may not put the wrong thing in: dirt can't trade places with the ore.
  CHECK(reason(run(MoveItems{22, kFurnaceInput, 0})) == "move: not allowed");
  CHECK(f.input == ItemStack{ItemId::RAW_IRON, 5});
}

TEST_CASE_FIXTURE(EditGame, "moves need an open furnace, and walking away or breaking it closes it") {
  glm::ivec3 at_{5, ground + 1, 5};
  place(at_, BlockType::FURNACE);
  PlayerState &me = *game.findPlayer(id);
  me.inventory.set(20, {ItemId::RAW_IRON, 1});
  CHECK(reason(run(MoveItems{20, kFurnaceInput, 0})) == "move: nothing open");

  run(OpenContainer{at_});
  moveTo({5.5f, ground + 1.0f, 15.5f}); // out of reach
  game.tick();
  std::optional<ContainerView> v = lastView(pollAll(conn));
  REQUIRE(v);
  CHECK_FALSE(v->open);
  CHECK_FALSE(me.open_container);

  moveTo({5.5f, ground + 1.0f, 8.5f});
  run(OpenContainer{at_});
  mine(at_);
  game.tick();
  v = lastView(pollAll(conn));
  REQUIRE(v);
  CHECK_FALSE(v->open);
}

TEST_CASE_FIXTURE(EditGame, "a viewer sees the furnace cook") {
  glm::ivec3 at_{5, ground + 1, 5};
  place(at_, BlockType::FURNACE);
  Furnace &f = *game.furnaceAt(at_);
  f.input = {itemForBlock(BlockType::SAND), 1};
  f.fuel = {ItemId::COAL, 1};
  run(OpenContainer{at_});
  for (int i = 0; i < kSmeltMs / Game::kTickMs; ++i) game.tick();
  std::optional<ContainerView> v = lastView(pollAll(conn));
  REQUIRE(v);
  CHECK(v->output == ItemStack{itemForBlock(BlockType::GLASS), 1});
  CHECK(v->burn > 0);
}

// ─── Mining with tools (survival) ──────────────────────────────────────

TEST_CASE_FIXTURE(EditGame, "a break before its time is refused, and the block stays") {
  glm::ivec3 rock{5, ground + 1, 5};
  game.world().setBlockAt(rock, BlockType::STONE);
  CHECK(reason(run(BreakBlock{rock})) == "break: not yet"); // never started
  run(StartBreak{rock});
  CHECK(reason(run(BreakBlock{rock})) == "break: not yet"); // started, but just now
  CHECK(at(rock) == BlockType::STONE);

  // Starting on another block starts over.
  run(StartBreak{rock});
  for (int t = 0; t < needMs(BlockType::STONE, ItemId::NONE); t += Game::kTickMs) game.tick();
  run(StartBreak{{6, ground + 1, 5}});
  pollAll(conn);
  CHECK(reason(run(BreakBlock{rock})) == "break: not yet");
}

TEST_CASE_FIXTURE(EditGame, "the time is judged by what's held when it breaks") {
  glm::ivec3 rock{5, ground + 1, 5};
  game.world().setBlockAt(rock, BlockType::STONE);
  wield(ItemId::DIAMOND_PICKAXE);
  run(StartBreak{rock});
  for (int t = 0; t < needMs(BlockType::STONE, ItemId::DIAMOND_PICKAXE); t += Game::kTickMs)
    game.tick();
  wield(itemForBlock(BlockType::DIRT)); // swapped to something slow at the last moment
  pollAll(conn);
  CHECK(reason(run(BreakBlock{rock})) == "break: not yet");
  wield(ItemId::DIAMOND_PICKAXE);
  CHECK(changes(run(BreakBlock{rock})) == 1);
}

TEST_CASE_FIXTURE(EditGame, "creative breaks anything at once") {
  game.setMode(GameMode::Creative);
  glm::ivec3 ore{5, ground + 1, 5};
  game.world().setBlockAt(ore, BlockType::DIAMOND_ORE);
  CHECK(changes(run(BreakBlock{ore})) == 1);
}

TEST_CASE_FIXTURE(EditGame, "ore won't break without a good enough pickaxe, so it isn't wasted") {
  glm::ivec3 ore{5, ground + 1, 5};
  game.world().setBlockAt(ore, BlockType::IRON_ORE);
  wield(ItemId::STONE_PICKAXE);
  CHECK(changes(mine(ore)) == 0);
  CHECK(game.world().getBlockAt(glm::vec3(ore) + 0.5f) == BlockType::IRON_ORE);
  CHECK(heldCount(inventory(), ItemId::RAW_IRON) == 0);
  wield(ItemId::COPPER_PICKAXE);
  mine(ore);
  CHECK(heldCount(inventory(), ItemId::RAW_IRON) == 1);
}

TEST_CASE_FIXTURE(EditGame, "tools wear with each block and break when used up") {
  PlayerState &me = *game.findPlayer(id);
  glm::ivec3 rock{5, ground + 1, 5};
  game.world().setBlockAt(rock, BlockType::STONE);
  wield(ItemId::WOOD_PICKAXE);
  mine(rock);
  CHECK(me.inventory.slot(me.selected_slot) == ItemStack{ItemId::WOOD_PICKAXE, 1, 1});

  me.inventory.set(me.selected_slot, {ItemId::WOOD_PICKAXE, 1, 59}); // one use left
  game.world().setBlockAt(rock, BlockType::STONE);
  auto evs = mine(rock);
  CHECK(me.inventory.slot(me.selected_slot).empty());
  bool told = false;
  for (const Event &e : evs)
    if (const auto *b = std::get_if<ToolBroke>(&e)) told = b->item == ItemId::WOOD_PICKAXE;
  CHECK(told);
  CHECK(heldCount(inventory(), itemForBlock(BlockType::COBBLESTONE)) == 2); // the last one counted
}

TEST_CASE_FIXTURE(EditGame, "an emerald pickaxe sometimes doubles ore") {
  glm::ivec3 ore{5, ground + 1, 5};
  wield(ItemId::EMERALD_PICKAXE);
  constexpr int kOres = 60;
  for (int i = 0; i < kOres; ++i) {
    game.world().setBlockAt(ore, BlockType::COAL_ORE);
    mine(ore);
  }
  int coal = heldCount(inventory(), ItemId::COAL);
  CHECK(coal > kOres + kOres / 6);  // about a third more...
  CHECK(coal < kOres + kOres / 2);  // ...not half or more
  // Not for blocks that drop themselves.
  wield(ItemId::EMERALD_PICKAXE);
  for (int i = 0; i < 20; ++i) {
    game.world().setBlockAt(ore, BlockType::STONE);
    mine(ore);
  }
  CHECK(heldCount(inventory(), itemForBlock(BlockType::COBBLESTONE)) == 20);
}

TEST_CASE_FIXTURE(EditGame, "a diamond pickaxe doubles ore about half the time") {
  glm::ivec3 ore{5, ground + 1, 5};
  wield(ItemId::DIAMOND_PICKAXE);
  constexpr int kOres = 60;
  for (int i = 0; i < kOres; ++i) {
    game.world().setBlockAt(ore, BlockType::COAL_ORE);
    mine(ore);
  }
  const int coal = heldCount(inventory(), ItemId::COAL);
  CHECK(coal > kOres + kOres * 7 / 20);
  CHECK(coal < kOres + kOres * 13 / 20);
}

TEST_CASE_FIXTURE(EditGame, "digging the world earns XP, digging what was put there doesn't") {
  const glm::ivec3 pos{5, ground, 5};
  const auto xp = [&] { return game.findPlayer(id)->xp; };
  wield(ItemId::DIAMOND_SHOVEL);
  auto evs = mine(pos);
  CHECK(xp() == 1);
  bool told = false;
  for (const Event &e : evs)
    if (const auto *p = std::get_if<ProgressState>(&e))
      told |= p->xp == 1 && p->gained == 1 && p->source == XpSource::Mining;
  CHECK(told);
  game.world().setBlockAt(pos, BlockType::DIRT);
  mine(pos);
  CHECK(xp() == 1);
}

TEST_CASE_FIXTURE(EditGame, "only the first of a thing crafted earns XP") {
  PlayerState &me = *game.findPlayer(id);
  me.inventory.set(0, {itemForBlock(BlockType::OAK_LOG), 3});
  me.seen.set(static_cast<size_t>(itemForBlock(BlockType::OAK_LOG)));
  run(Craft{0, false});
  CHECK(me.xp == kXpNewCraft);
  run(Craft{0, false});
  CHECK(me.xp == kXpNewCraft);
}

TEST_CASE_FIXTURE(EditGame, "going up a level is heard and told, and survives a reload") {
  ScopedSeed seed;
  TempDir dir;
  CHECK_FALSE(game.load(dir.path.string()));
  PlayerState &me = *game.findPlayer(id);
  me.xp = xpCost(0) - kXpNewCraft;
  me.inventory.set(0, {itemForBlock(BlockType::OAK_LOG), 1});
  me.seen.set(static_cast<size_t>(itemForBlock(BlockType::OAK_LOG)));
  auto evs = run(Craft{0, false});
  CHECK(levelFor(me.xp) == 1);
  bool heard = false, said = false;
  for (const Event &e : evs) {
    if (const auto *cue = std::get_if<SoundCue>(&e)) heard |= cue->cue == Cue::LevelUp;
    if (const auto *chat = std::get_if<ChatMessage>(&e))
      said |= chat->text.find("reached level 1") != std::string::npos;
  }
  CHECK(heard);
  CHECK(said);
  run(Save{});

  ScopedRenderDistance rd2{0};
  Game loaded;
  REQUIRE(loaded.load(dir.path.string()));
  LocalConnection c;
  const PlayerState &back = *loaded.findPlayer(join(loaded, c).id);
  CHECK(back.xp == xpCost(0));
  CHECK(back.crafted == me.crafted);
}

TEST_CASE_FIXTURE(EditGame, "a bush put back has to ripen: no picking it over and over") {
  const glm::ivec3 pos{5, ground + 1, 5};
  game.world().setBlockAt(pos - glm::ivec3(0, 1, 0), BlockType::GRASS);
  PlayerState &me = *game.findPlayer(id);
  me.inventory.set(me.selected_slot, {itemForBlock(BlockType::BERRY_BUSH), 1});
  run(PlaceBlock{pos});
  CHECK(game.world().getBlockAt(glm::vec3(pos) + 0.5f) == BlockType::BERRY_BUSH_BARE);
}

TEST_CASE_FIXTURE(EditGame, "creative earns no XP") {
  game.setMode(GameMode::Creative);
  PlayerState &me = *game.findPlayer(id);
  me.inventory.set(0, {itemForBlock(BlockType::OAK_LOG), 1});
  run(Craft{0, false});
  CHECK(me.xp == 0);
}

TEST_CASE_FIXTURE(SmallGame, "save without a bound directory fails") {
  CHECK_FALSE(game.save());
}

// ─── Survival inventory ────────────────────────────────────────────────

namespace {

// The latest inventory snapshot in a batch of events, if any.
std::optional<Inventory::Slots> lastContents(const std::vector<Event> &evs) {
  std::optional<Inventory::Slots> out;
  for (const Event &e : evs)
    if (const auto *c = std::get_if<InventoryContents>(&e)) out = c->slots;
  return out;
}

int countOf(const Inventory &inv, ItemId id) {
  int n = 0;
  for (const ItemStack &s : inv.slots())
    if (s.id == id) n += s.count;
  return n;
}

} // namespace

TEST_CASE_FIXTURE(SmallGame, "a new player starts with the kit and is told so") {
  LocalConnection conn;
  game.addClient(conn);
  conn.send(Join{});
  game.pump();
  auto evs = pollAll(conn);

  auto contents = lastContents(evs);
  REQUIRE(contents);
  CHECK((*contents)[0] == ItemStack{itemForBlock(BlockType::GLOWSTONE), 8});
  for (int i = 1; i < kInventorySlots; ++i) CHECK((*contents)[i].empty());

  PlayerId id = std::get<Joined>(evs[0]).id;
  CHECK(game.findPlayer(id)->inventory.slots() == *contents);
}

TEST_CASE_FIXTURE(EditGame, "breaking collects the block's drop") {
  glm::ivec3 target{5, ground, 5};
  BlockType was = at(target);
  REQUIRE(dropFor(was));
  ItemId drop = *dropFor(was);

  auto evs = mine(target);
  CHECK(countOf(inventory(), drop) == 1);
  auto contents = lastContents(evs);
  REQUIRE(contents);
  CHECK(*contents == inventory().slots());
  // Only the breaker hears about their inventory.
  auto seen = pollAll(other);
  CHECK_FALSE(lastContents(seen));
}

TEST_CASE_FIXTURE(EditGame, "breaking ore collects its material") {
  glm::ivec3 ore{5, ground + 1, 5};
  game.world().setBlockAt(ore, BlockType::DIAMOND_ORE);
  wield(ItemId::IRON_PICKAXE);
  mine(ore);
  CHECK(countOf(inventory(), ItemId::DIAMOND) == 1);
  CHECK(countOf(inventory(), itemForBlock(BlockType::DIAMOND_ORE)) == 0);
}

TEST_CASE_FIXTURE(EditGame, "with a full inventory the drop pops out of the block") {
  wield(ItemId::WOOD_PICKAXE); // in place of the kit's glowstone
  run(GiveItem{itemForBlock(BlockType::SAND), 64 * kInventorySlots});
  // Every slot but the pickaxe's is now a full stack of sand.
  REQUIRE(countOf(inventory(), itemForBlock(BlockType::SAND)) ==
          64 * (kInventorySlots - 1));
  Inventory before = inventory();
  size_t entities_before = game.entities().size();

  glm::ivec3 target{5, ground + 1, 5};
  game.world().setBlockAt(target, BlockType::COBBLESTONE);
  CHECK(changes(mine(target)) == 1);
  CHECK(at(target) == BlockType::AIR);
  int held = game.findPlayer(id)->selected_slot;
  before.set(held, {ItemId::WOOD_PICKAXE, 1, 1}); // one use spent, nothing else changed
  CHECK(inventory().slots() == before.slots());

  REQUIRE(game.entities().size() == entities_before + 1);
  const Entity *drop = nullptr;
  for (const auto &[id, e] : game.entities().all())
    if (e.item.id == itemForBlock(BlockType::COBBLESTONE)) drop = &e;
  REQUIRE(drop);
  CHECK(drop->kind == EntityKind::DroppedItem);
  CHECK(drop->item.count == 1);
  CHECK(glm::distance(drop->body.position, glm::vec3(target) + 0.5f) < 1.0f);
  CHECK(drop->pickup_delay_ms > 0);
}

TEST_CASE_FIXTURE(EditGame, "placing consumes one of the held block") {
  run(GiveItem{itemForBlock(BlockType::COBBLESTONE), 3});
  int slot = -1;
  for (int i = 0; i < kHotbarSlots; ++i)
    if (inventory().slot(i).id == itemForBlock(BlockType::COBBLESTONE)) slot = i;
  REQUIRE(slot >= 0);
  run(SelectSlot{slot});

  auto evs = run(PlaceBlock{{5, ground + 1, 5}});
  CHECK(changes(evs) == 1);
  CHECK(at({5, ground + 1, 5}) == BlockType::COBBLESTONE);
  CHECK(inventory().slot(slot) == ItemStack{itemForBlock(BlockType::COBBLESTONE), 2});
  REQUIRE(lastContents(evs));
  CHECK(*lastContents(evs) == inventory().slots());

  run(PlaceBlock{{6, ground + 1, 5}});
  run(PlaceBlock{{7, ground + 1, 5}});
  CHECK(inventory().slot(slot).empty());
  CHECK(rejected(run(PlaceBlock{{8, ground + 1, 5}})));
  CHECK(at({8, ground + 1, 5}) == BlockType::AIR);
}

TEST_CASE_FIXTURE(EditGame, "the starter glowstone can be placed") {
  run(SelectSlot{0});
  CHECK(changes(run(PlaceBlock{{5, ground + 2, 5}})) == 1);
  CHECK(at({5, ground + 2, 5}) == BlockType::GLOWSTONE);
  CHECK(inventory().slot(0).count == 7);
}

TEST_CASE_FIXTURE(EditGame, "a held non-block item can't be placed") {
  run(GiveItem{ItemId::RUBY, 1});
  int slot = -1;
  for (int i = 0; i < kHotbarSlots; ++i)
    if (inventory().slot(i).id == ItemId::RUBY) slot = i;
  REQUIRE(slot >= 0);
  run(SelectSlot{slot});

  CHECK(rejected(run(PlaceBlock{{5, ground + 1, 5}})));
  CHECK(at({5, ground + 1, 5}) == BlockType::AIR);
  CHECK(countOf(inventory(), ItemId::RUBY) == 1);
}

TEST_CASE_FIXTURE(EditGame, "a rejected place keeps the item") {
  run(SelectSlot{0});
  CHECK(rejected(run(PlaceBlock{{5, ground, 5}}))); // occupied
  CHECK(inventory().slot(0).count == 8);
}

TEST_CASE_FIXTURE(EditGame, "GiveItem adds valid items and rejects unknown ones") {
  auto evs = run(GiveItem{ItemId::EMERALD, 5});
  CHECK(countOf(inventory(), ItemId::EMERALD) == 5);
  CHECK(lastContents(evs));

  CHECK(rejected(run(GiveItem{static_cast<ItemId>(9999), 1})));
  CHECK(rejected(run(GiveItem{ItemId::EMERALD, 0})));
}

TEST_CASE_FIXTURE(EditGame, "MoveItems rearranges the inventory") {
  run(GiveItem{ItemId::COAL, 10});
  REQUIRE(inventory().slot(1) == ItemStack{ItemId::COAL, 10});

  auto evs = run(MoveItems{1, 30, 4});
  CHECK(inventory().slot(1) == ItemStack{ItemId::COAL, 6});
  CHECK(inventory().slot(30) == ItemStack{ItemId::COAL, 4});
  CHECK(lastContents(evs));

  run(MoveItems{0, 1, 0}); // whole glowstone stack onto coal: swap
  CHECK(inventory().slot(0) == ItemStack{ItemId::COAL, 6});
  CHECK(inventory().slot(1) == ItemStack{itemForBlock(BlockType::GLOWSTONE), 8});

  CHECK(rejected(run(MoveItems{0, 1, 2})));  // partial onto a different item
  CHECK(rejected(run(MoveItems{5, 6, 0})));  // empty source
  CHECK(rejected(run(MoveItems{0, 99, 0}))); // out of range
}

TEST_CASE_FIXTURE(SmallGame, "an old save without inventory.dat gets the starter kit") {
  ScopedSeed seed;
  TempDir dir;
  WorldSave::LevelData level;
  WorldSave::PlayerData pd;
  pd.position = {3.5f, 90.0f, 3.5f};
  REQUIRE(WorldSave::save(dir.path.string(), level, pd, {}));

  REQUIRE(game.load(dir.path.string()));
  LocalConnection conn;
  Joined j = join(game, conn);
  CHECK(j.position == pd.position);
  CHECK(game.findPlayer(j.id)->inventory.slots() == Game::starterKit().slots());

  // Saving now writes inventory.dat, so the kit isn't handed out again.
  REQUIRE(game.save());
  std::vector<ItemStack> on_disk;
  CHECK(WorldSave::loadInventory(dir.path.string(), on_disk));
}

TEST_CASE_FIXTURE(SmallGame, "only the first join takes the saved inventory") {
  std::vector<ItemStack> saved(kInventorySlots);
  saved[4] = {ItemId::RUBY, 2};
  game.restore({}, {}, std::nullopt, saved);

  LocalConnection a, b;
  Joined ja = join(game, a);
  Joined jb = join(game, b);
  CHECK(game.findPlayer(ja.id)->inventory.slot(4) == ItemStack{ItemId::RUBY, 2});
  CHECK(game.findPlayer(jb.id)->inventory.slots() == Game::starterKit().slots());
}

TEST_CASE_FIXTURE(EditGame, "worn armor and its wear survive a save and reload") {
  ScopedSeed seed;
  TempDir dir;
  CHECK_FALSE(game.load(dir.path.string()));
  run(GiveItem{ItemId::IRON_CHESTPLATE, 1});
  for (int i = 0; i < kHotbarSlots; ++i)
    if (inventory().slot(i).id == ItemId::IRON_CHESTPLATE) run(MoveItems{i, kArmorSlot0 + 1, 0});
  REQUIRE(inventory().armor()[1].id == ItemId::IRON_CHESTPLATE);
  run(Save{});

  ScopedRenderDistance rd2{0};
  Game loaded;
  REQUIRE(loaded.load(dir.path.string()));
  LocalConnection c;
  const PlayerId id = join(loaded, c).id;
  CHECK(loaded.findPlayer(id)->inventory.armor()[1] ==
        ItemStack{ItemId::IRON_CHESTPLATE, 1});
}

TEST_CASE_FIXTURE(EditGame, "armor moves between a chest and its slot, and mends on the way") {
  run(GiveItem{ItemId::IRON_HELMET, 1});
  run(GiveItem{ItemId::COAL, 1});
  auto find = [&](ItemId item) {
    for (int i = 0; i < kInventorySlots; ++i)
      if (inventory().slot(i).id == item) return i;
    return -1;
  };
  const glm::ivec3 pos{5, ground + 1, 5};
  game.world().setBlockAt(glm::vec3(pos) + 0.5f, BlockType::CHEST);
  run(OpenContainer{pos});
  const int chest = kContainerSlot0;
  run(MoveItems{find(ItemId::IRON_HELMET), chest, 0});
  run(MoveItems{chest, kArmorSlot0, 0});
  CHECK(inventory().armor()[0].id == ItemId::IRON_HELMET);
  run(MoveItems{kArmorSlot0, chest, 0});
  CHECK(inventory().armor()[0].empty());
  // Coal in the chest can't swap its way onto a head.
  run(MoveItems{chest, kArmorSlot0, 0});
  run(MoveItems{find(ItemId::COAL), chest, 0});
  run(MoveItems{kArmorSlot0, chest, 0});
  CHECK(inventory().armor()[0].id == ItemId::IRON_HELMET);
}

// ─── Vitals ────────────────────────────────────────────────────────────

namespace {

std::optional<VitalsChanged> lastVitals(const std::vector<Event> &evs) {
  std::optional<VitalsChanged> out;
  for (const Event &e : evs)
    if (const auto *v = std::get_if<VitalsChanged>(&e)) out = *v;
  return out;
}

MovePlayer at(glm::vec3 pos, bool on_ground) {
  MovePlayer m;
  m.position = pos;
  m.on_ground = on_ground;
  return m;
}

// Joined player plus an observer, for vitals tests.
struct VitalsGame : SmallGame {
  LocalConnection conn, other;
  PlayerId id = 0;

  VitalsGame() {
    id = join(game, conn).id;
    join(game, other);
  }

  const PlayerState &me() const { return *game.findPlayer(id); }

  std::vector<Event> send(Command cmd) {
    conn.send(std::move(cmd));
    game.pump();
    return pollAll(conn);
  }

  // Falls from `height` blocks above y=100 onto y=100.
  std::vector<Event> fall(float height) {
    send(at({0.5f, 100.0f + height, 0.5f}, true));
    send(at({0.5f, 100.0f + height - 0.1f, 0.5f}, false));
    return send(at({0.5f, 100.0f, 0.5f}, true));
  }

  std::vector<Event> advance(float seconds) {
    game.advance(seconds);
    return pollAll(conn);
  }
};

} // namespace

TEST_CASE_FIXTURE(VitalsGame, "joining sends full vitals") {
  LocalConnection c;
  game.addClient(c);
  c.send(Join{});
  game.pump();
  auto v = lastVitals(pollAll(c));
  REQUIRE(v);
  CHECK(*v == VitalsChanged{kFull, kFull, Vitals::kBreathMax, true, false, 0, false, kFull, kFull});
}

namespace {

// The host wearing a full copper set (110 points), put there by their save.
struct ArmoredGame : SmallGame {
  LocalConnection conn;
  PlayerId id = 0;

  ArmoredGame() {
    std::vector<ItemStack> saved(kInventorySlots + kArmorPieces);
    for (int p = 0; p < kArmorPieces; ++p)
      saved[kInventorySlots + p] = {
          armorItem(ArmorMaterial::Copper, static_cast<ArmorPiece>(p)), 1};
    game.restore({}, {}, std::nullopt, saved);
    id = join(game, conn).id;
    pollAll(conn);
  }

  const PlayerState &me() const { return *game.findPlayer(id); }

  void send(Command cmd) {
    conn.send(std::move(cmd));
    game.pump();
  }

  void fall(float height) {
    send(at({0.5f, 100.0f + height, 0.5f}, true));
    send(at({0.5f, 100.0f + height - 0.1f, 0.5f}, false));
    send(at({0.5f, 100.0f, 0.5f}, true));
  }
};

} // namespace

TEST_CASE_FIXTURE(ArmoredGame, "armor is no help against a fall") {
  CHECK(me().inventory.armorLeft() == 110);
  fall(10.0f); // 7 blocks of damage, 35 HP
  CHECK(me().vitals.health() == kFull - 35);
  CHECK(me().inventory.armorLeft() == 110);
  for (const Event &e : pollAll(conn)) CHECK_FALSE(std::holds_alternative<InventoryContents>(e));
}

TEST_CASE_FIXTURE(ArmoredGame, "armor is no help against drowning") {
  MovePlayer under = at({0.5f, 60.0f, 0.5f}, false);
  under.in_water = under.eyes_underwater = true;
  send(under);
  game.advance(12.0f);
  CHECK(me().vitals.health() < kFull);
  CHECK(me().inventory.armorLeft() == 110);
}

TEST_CASE_FIXTURE(ArmoredGame, "a worn piece can be taken off into a chestless inventory") {
  send(MoveItems{kArmorSlot0, 12, 0});
  CHECK(me().inventory.armor()[0].empty());
  CHECK(me().inventory.slot(12).id == ItemId::COPPER_HELMET);
}

TEST_CASE_FIXTURE(VitalsGame, "a long fall hurts its owner, who alone is told") {
  pollAll(other);
  auto evs = fall(10.0f);
  CHECK(me().vitals.health() == kFull - 7 * Vitals::kHpScale);
  auto v = lastVitals(evs);
  REQUIRE(v);
  CHECK(v->health == kFull - 7 * Vitals::kHpScale);
  CHECK_FALSE(lastVitals(pollAll(other)));
}

TEST_CASE_FIXTURE(VitalsGame, "a short fall doesn't hurt and sends nothing") {
  auto evs = fall(3.0f);
  CHECK(me().vitals.health() == kFull);
  CHECK_FALSE(lastVitals(evs));
}

TEST_CASE_FIXTURE(VitalsGame, "fly mode and water make falls safe") {
  MovePlayer up = at({0.5f, 150.0f, 0.5f}, false);
  up.fly = true;
  send(up);
  send(at({0.5f, 149.0f, 0.5f}, false)); // stopped flying
  MovePlayer splash = at({0.5f, 100.0f, 0.5f}, false);
  splash.in_water = true;
  send(splash);
  send(at({0.5f, 100.0f, 0.5f}, true));
  CHECK(me().vitals.health() == kFull);
}

TEST_CASE_FIXTURE(VitalsGame, "staying underwater drowns over ticks") {
  MovePlayer under = at({0.5f, 60.0f, 0.5f}, false);
  under.in_water = under.eyes_underwater = true;
  send(under);

  auto evs = advance(5.0f);
  CHECK(me().vitals.breath() == 10);
  REQUIRE(lastVitals(evs));
  CHECK(lastVitals(evs)->breath == 10);

  advance(6.0f);
  CHECK(me().vitals.breath() == 0);
  CHECK(me().vitals.health() == kFull - Vitals::kDrownDamage);
}

TEST_CASE_FIXTURE(VitalsGame, "health regenerates over ticks") {
  fall(8.0f); // 5 blocks of damage: 25 HP
  CHECK(me().vitals.health() == kFull - 25);
  advance(6.0f);
  CHECK(me().vitals.health() == kFull - 25 + 2000 / Vitals::kRegenMs);
}

TEST_CASE_FIXTURE(VitalsGame, "sprinting until exhausted tells the client to stop") {
  MovePlayer run = at({0.5f, 70.0f, 0.5f}, true);
  run.sprinting = true;
  send(run);
  auto evs = advance(10.0f);
  auto v = lastVitals(evs);
  REQUIRE(v);
  CHECK(v->stamina == 0);
  CHECK_FALSE(v->can_sprint);
}

TEST_CASE_FIXTURE(VitalsGame, "death freezes the player, then respawns them with their items") {
  send(GiveItem{ItemId::DIAMOND, 4});
  Inventory before = me().inventory;

  auto evs = fall(40.0f);
  REQUIRE(me().vitals.dead());
  auto v = lastVitals(evs);
  REQUIRE(v);
  CHECK(v->dead);
  CHECK(v->health == 0);

  // Dead: movement and edits are ignored, without rejections.
  glm::vec3 where = me().position;
  CHECK(send(at({50.5f, 90.0f, 50.5f}, true)).empty());
  CHECK(me().position == where);
  CHECK(send(BreakBlock{{0, 99, 0}}).empty());
  CHECK(send(PlaceBlock{{0, 101, 0}}).empty());

  advance(2.9f);
  CHECK(me().vitals.dead());

  evs = advance(0.2f);
  CHECK_FALSE(me().vitals.dead());
  bool respawned = false;
  for (const Event &e : evs)
    if (const auto *r = std::get_if<Respawned>(&e)) {
      respawned = true;
      CHECK(r->position == game.world().findSpawn());
    }
  CHECK(respawned);
  REQUIRE(lastVitals(evs));
  CHECK(*lastVitals(evs) ==
        VitalsChanged{kFull, kFull, Vitals::kBreathMax, true, false, 0, false, kFull, kFull});
  CHECK(me().position == game.world().findSpawn());
  CHECK(me().inventory.slots() == before.slots());
}

TEST_CASE_FIXTURE(VitalsGame, "a fall in progress at respawn doesn't count") {
  fall(40.0f);
  advance(3.1f);
  // The client was mid-air when it died; its next report lands at spawn.
  glm::vec3 spawn = game.world().findSpawn();
  send(at(spawn, true));
  CHECK(me().vitals.health() == kFull);
}

// ─── Entity snapshots ──────────────────────────────────────────────────

namespace {

std::optional<EntitySnapshot> lastSnapshot(const std::vector<Event> &evs) {
  std::optional<EntitySnapshot> out;
  for (const Event &e : evs)
    if (const auto *s = std::get_if<EntitySnapshot>(&e)) out = *s;
  return out;
}

} // namespace

TEST_CASE_FIXTURE(VitalsGame, "every tick each player gets the entities near them") {
  glm::vec3 me_at = me().position;
  auto near = game.entities().spawn(EntityKind::TestCreature, me_at + glm::vec3(5, 0, 0));
  auto far = game.entities().spawn(EntityKind::TestCreature, me_at + glm::vec3(0, 0, 90));
  REQUIRE(near);
  REQUIRE(far);
  // The observer stands right next to the far creature.
  other.send(at(me_at + glm::vec3(0, 0, 89), true));
  game.pump();
  pollAll(other);

  auto evs = advance(0.05f);
  auto snap = lastSnapshot(evs);
  REQUIRE(snap);
  bool saw_near = false, saw_far = false;
  for (const EntityView &v : snap->entities) {
    saw_near |= v.id == *near;
    saw_far |= v.id == *far;
  }
  CHECK(saw_near);
  CHECK(saw_far); // 90 blocks: inside the 96-block range

  // Move the far one out of my range but keep it within the observer's.
  game.entities().find(*far)->body.position = me_at + glm::vec3(0, 0, 100);
  snap = lastSnapshot(advance(0.05f));
  REQUIRE(snap);
  for (const EntityView &v : snap->entities) CHECK(v.id != *far);
  auto theirs = lastSnapshot(pollAll(other));
  REQUIRE(theirs);
  bool they_see_far = false;
  for (const EntityView &v : theirs->entities) they_see_far |= v.id == *far;
  CHECK(they_see_far);
}

TEST_CASE_FIXTURE(VitalsGame, "snapshots carry what the client needs to draw") {
  auto id = game.entities().spawn(EntityKind::DroppedItem, me().position);
  REQUIRE(id);
  game.entities().find(*id)->item = {ItemId::RUBY, 3};
  game.entities().find(*id)->pickup_delay_ms = 10000; // don't pick it up
  auto snap = lastSnapshot(advance(0.05f));
  REQUIRE(snap);
  REQUIRE(snap->entities.size() == 1);
  CHECK(snap->entities[0].kind == EntityKind::DroppedItem);
  CHECK(snap->entities[0].item == ItemId::RUBY);
  CHECK(snap->tick > 0);
}

// ─── Dropped items ─────────────────────────────────────────────────────

namespace {

std::vector<const Entity *> droppedItems(const Game &g) {
  std::vector<const Entity *> out;
  for (const auto &[id, e] : g.entities().all())
    if (e.kind == EntityKind::DroppedItem) out.push_back(&e);
  return out;
}

} // namespace

TEST_CASE_FIXTURE(EditGame, "Q throws one of the held item; it can't be grabbed straight back") {
  const ItemId glow = itemForBlock(BlockType::GLOWSTONE);
  run(SelectSlot{0});
  run(DropItem{false});
  CHECK(inventory().slot(0) == ItemStack{glow, 7});
  auto drops = droppedItems(game);
  REQUIRE(drops.size() == 1);
  EntityId id = drops[0]->id;
  CHECK(drops[0]->item == ItemStack{glow, 1});

  // Hold it right at the player for most of the delay: still on the ground.
  glm::vec3 centre = game.findPlayer(this->id)->position + glm::vec3(0, 0.9f, 0);
  for (int i = 0; i < 25; ++i) { // 1.25 s
    game.entities().find(id)->body.position = centre;
    game.advance(0.05f);
  }
  REQUIRE(game.entities().find(id));
  CHECK(inventory().slot(0).count == 7);

  for (int i = 0; i < 6; ++i) { // past 1.5 s
    if (Entity *e = game.entities().find(id)) e->body.position = centre;
    game.advance(0.05f);
  }
  CHECK_FALSE(game.entities().find(id));
  CHECK(inventory().slot(0).count == 8);
}

TEST_CASE_FIXTURE(EditGame, "Ctrl+Q throws the whole stack; an empty hand throws nothing") {
  run(SelectSlot{0});
  run(DropItem{true});
  CHECK(inventory().slot(0).empty());
  auto drops = droppedItems(game);
  REQUIRE(drops.size() == 1);
  CHECK(drops[0]->item.count == 8);

  CHECK(rejected(run(DropItem{false})));
  CHECK(droppedItems(game).size() == 1);
}

TEST_CASE_FIXTURE(EditGame, "picking up takes what fits and leaves the rest") {
  run(GiveItem{itemForBlock(BlockType::SAND), 64 * (kInventorySlots - 1)});
  REQUIRE(inventory().slot(0).count == 8); // glowstone: room for 56 more
  glm::vec3 centre = game.findPlayer(id)->position + glm::vec3(0, 0.9f, 0);
  auto drop = game.entities().spawn(EntityKind::DroppedItem, centre);
  REQUIRE(drop);
  game.entities().find(*drop)->item = {itemForBlock(BlockType::GLOWSTONE), 60};
  game.entities().find(*drop)->pickup_delay_ms = 0;

  auto evs = [&] { game.advance(0.05f); return pollAll(conn); }();
  CHECK(inventory().slot(0).count == 64);
  REQUIRE(game.entities().find(*drop));
  CHECK(game.entities().find(*drop)->item.count == 4);
  CHECK(lastContents(evs));
}

TEST_CASE_FIXTURE(EditGame, "identical items lying together merge") {
  glm::vec3 spot{10.5f, ground + 1.0f, 2.5f}; // well away from the player
  auto a = game.entities().spawn(EntityKind::DroppedItem, spot);
  auto b = game.entities().spawn(EntityKind::DroppedItem, spot + glm::vec3(0.5f, 0, 0));
  auto c = game.entities().spawn(EntityKind::DroppedItem, spot + glm::vec3(0, 0, 0.4f));
  game.entities().find(*a)->item = {ItemId::COAL, 3};
  game.entities().find(*b)->item = {ItemId::COAL, 4};
  game.entities().find(*c)->item = {ItemId::RUBY, 1}; // different item: stays
  game.advance(0.05f);

  CHECK(game.entities().find(*a)->item == ItemStack{ItemId::COAL, 7});
  CHECK_FALSE(game.entities().find(*b));
  CHECK(game.entities().find(*c));
}

TEST_CASE_FIXTURE(EditGame, "merging stops at the max stack") {
  glm::vec3 spot{10.5f, ground + 1.0f, 2.5f};
  auto a = game.entities().spawn(EntityKind::DroppedItem, spot);
  auto b = game.entities().spawn(EntityKind::DroppedItem, spot + glm::vec3(0.3f, 0, 0));
  game.entities().find(*a)->item = {ItemId::COAL, 60};
  game.entities().find(*b)->item = {ItemId::COAL, 10};
  game.advance(0.05f);
  CHECK(game.entities().find(*a)->item.count == 64);
  REQUIRE(game.entities().find(*b));
  CHECK(game.entities().find(*b)->item.count == 6);
}

TEST_CASE_FIXTURE(EditGame, "give overflow lands at your feet") {
  run(GiveItem{itemForBlock(BlockType::SAND), 64 * (kInventorySlots - 1)});
  run(GiveItem{itemForBlock(BlockType::GLOWSTONE), 56}); // inventory now full
  run(GiveItem{ItemId::DIAMOND, 5});
  auto drops = droppedItems(game);
  REQUIRE(drops.size() == 1);
  CHECK(drops[0]->item == ItemStack{ItemId::DIAMOND, 5});
  CHECK(glm::distance(drops[0]->body.position, game.findPlayer(id)->position) < 1.0f);
}

// ─── Hitting entities ──────────────────────────────────────────────────

namespace {

// EditGame plus a test creature two blocks in front (-Z) of the player.
struct FightGame : EditGame {
  EntityId target = 0;
  glm::vec3 spot;

  FightGame() {
    // A flat stone strip with clear air above, under the player and the
    // creature, so terrain can't get in the way. Only changed cells are
    // written: every setBlockAt relights the chunk.
    auto put = [&](int x, int y, int z, BlockType b) {
      if (at({x, y, z}) != b) game.world().setBlockAt({x, y, z}, b);
    };
    for (int x = 4; x <= 7; ++x)
      for (int z = 1; z <= 10; ++z) {
        put(x, ground, z, BlockType::STONE);
        for (int y = ground + 1; y <= ground + 3; ++y) put(x, y, z, BlockType::AIR);
      }
    spot = game.findPlayer(id)->position + glm::vec3(0, 0, -2);
    auto t = game.entities().spawn(EntityKind::TestCreature, spot);
    REQUIRE(t);
    target = *t;
  }

  Entity *creature() { return game.entities().find(target); }

  // What `hits` blows of `damage` take off a fresh creature at our level.
  int dealt(int damage, int hits = 1) const {
    const int power = meleePercent(levelFor(game.findPlayer(id)->xp));
    int carry = 99, total = 0;
    for (int i = 0; i < hits; ++i) {
      carry += damage * power;
      total += std::max(1, carry / 100); // never a blow that does nothing
      carry %= 100;
    }
    return total;
  }

  // Wait out the cooldown, putting the creature back in place.
  void wait(float seconds) {
    game.advance(seconds);
    pollAll(conn);
    if (Entity *e = creature()) {
      e->body.position = spot;
      e->body.velocity = glm::vec3(0.0f);
    }
  }
};

} // namespace

TEST_CASE_FIXTURE(FightGame, "a hit hurts, flashes and knocks the creature away") {
  int max = entityType(EntityKind::TestCreature).max_health;
  CHECK(reason(run(AttackEntity{target})) == "");
  CHECK(creature()->health == max - dealt(attackDamage(ItemId::NONE)));
  CHECK(creature()->hurt_ms > 0);
  CHECK(creature()->body.velocity.z < -1.0f); // away from the player (-Z)
  CHECK(creature()->body.velocity.y > 0.0f);
}

TEST_CASE_FIXTURE(FightGame, "a sword hits harder than a fist, and wears with each hit") {
  int max = entityType(EntityKind::TestCreature).max_health;
  wield(ItemId::IRON_SWORD);
  run(AttackEntity{target});
  CHECK(creature()->health == max - dealt(attackDamage(ItemId::IRON_SWORD)));
  PlayerState &me = *game.findPlayer(id);
  CHECK(me.inventory.slot(me.selected_slot).wear == 1);
}

TEST_CASE_FIXTURE(FightGame, "a ruby sword sets the enemy alight") {
  const int max = 30; // tougher than usual, to watch it burn
  creature()->health = max;
  wield(ItemId::RUBY_SWORD);
  run(AttackEntity{target});
  const int hit = dealt(attackDamage(ItemId::RUBY_SWORD));
  CHECK(creature()->health == max - hit);
  CHECK(creature()->burning_ms > 0);
  for (int i = 0; i < 3000 / Game::kTickMs; ++i) game.tick();
  REQUIRE(creature());
  CHECK(creature()->health == max - hit - 3); // a point a second for three seconds
  CHECK(creature()->burning_ms <= 0);
  for (int i = 0; i < 2000 / Game::kTickMs; ++i) game.tick();
  CHECK(creature()->health == max - hit - 3); // and then it's out
}

TEST_CASE_FIXTURE(FightGame, "fire can finish an enemy off") {
  wield(ItemId::RUBY_SWORD);
  creature()->health = dealt(attackDamage(ItemId::RUBY_SWORD)) + 1;
  run(AttackEntity{target}); // one left
  REQUIRE(creature());
  for (int i = 0; i < 1000 / Game::kTickMs; ++i) game.tick();
  CHECK_FALSE(creature());
}

TEST_CASE_FIXTURE(FightGame, "creative hits don't wear the sword") {
  game.setMode(GameMode::Creative);
  wield(ItemId::WOOD_SWORD);
  run(AttackEntity{target});
  PlayerState &me = *game.findPlayer(id);
  CHECK(me.inventory.slot(me.selected_slot).wear == 0);
}

TEST_CASE_FIXTURE(FightGame, "hits have a cooldown") {
  int max = entityType(EntityKind::TestCreature).max_health;
  run(AttackEntity{target});
  CHECK(rejected(run(AttackEntity{target})));
  int hit = attackDamage(ItemId::NONE);
  CHECK(creature()->health == max - dealt(hit));
  wait(0.4f);
  run(AttackEntity{target});
  CHECK(creature()->health == max - dealt(hit, 2));
}

TEST_CASE_FIXTURE(FightGame, "creatures out of reach can't be hit") {
  creature()->body.position = spot + glm::vec3(0, 0, -6);
  CHECK(rejected(run(AttackEntity{target})));
  CHECK(creature()->health == entityType(EntityKind::TestCreature).max_health);
}

TEST_CASE_FIXTURE(FightGame, "dropped items and unknown ids can't be hit") {
  auto item = game.entities().spawn(EntityKind::DroppedItem, spot);
  game.entities().find(*item)->item = {ItemId::COAL, 1};
  CHECK(rejected(run(AttackEntity{*item})));
  CHECK(rejected(run(AttackEntity{999999})));
}

TEST_CASE_FIXTURE(FightGame, "a knocked-back creature doesn't steer until the flash ends") {
  run(AttackEntity{target});
  game.advance(0.05f);
  CHECK(creature()->body.velocity.z < -1.0f); // still flying back
}

TEST_CASE_FIXTURE(FightGame, "the dead can't attack") {
  // Fall to death first.
  // ::at is the MovePlayer helper (EditGame::at reads blocks).
  glm::vec3 p = game.findPlayer(id)->position;
  conn.send(::at(p + glm::vec3(0, 40, 0), true));
  conn.send(::at(p + glm::vec3(0, 39, 0), false));
  conn.send(::at(p, true));
  game.pump();
  REQUIRE(game.findPlayer(id)->vitals.dead());
  pollAll(conn);
  CHECK(run(AttackEntity{target}).empty());
  CHECK(creature()->health == entityType(EntityKind::TestCreature).max_health);
}

TEST_CASE_FIXTURE(FightGame, "killing a creature removes it and drops its loot") {
  int hits = 0;
  while (creature() && hits < 20) {
    run(AttackEntity{target});
    ++hits;
    wait(0.4f);
  }
  CHECK_FALSE(creature());
  // The first blow that brings the total to its health.
  const int max = entityType(EntityKind::TestCreature).max_health;
  CHECK(dealt(attackDamage(ItemId::NONE), hits - 1) < max);
  CHECK(dealt(attackDamage(ItemId::NONE), hits) >= max);
  bool loot = false;
  for (const auto &[eid, e] : game.entities().all())
    loot |= e.kind == EntityKind::DroppedItem && e.item.id == ItemId::COAL;
  // The coal may already have been picked up by the player standing nearby.
  CHECK((loot || countOf(inventory(), ItemId::COAL) == 1));
}

TEST_CASE_FIXTURE(FightGame, "killing enemies drops glowstone, and coal about half the time") {
  game.entities().remove(target);
  int coal = 0, glowstone = 0;
  const int kills = 20;
  for (int i = 0; i < kills; ++i) {
    auto e = game.entities().spawn(EntityKind::CaveGrumble, spot);
    REQUIRE(e);
    target = *e;
    for (int hits = 0; creature() && hits < 30; ++hits) { // a fist at level 0 needs 21
      run(AttackEntity{target});
      wait(0.4f);
    }
    REQUIRE_FALSE(creature());
    // Count the loot wherever it went (the player stands close enough to
    // pick it up), then clear it for the next kill.
    for (const auto &[eid, d] : game.entities().all()) {
      if (d.item.id == ItemId::COAL) coal += d.item.count;
      if (d.item.id == itemForBlock(BlockType::GLOWSTONE)) glowstone += d.item.count;
    }
    std::vector<EntityId> items;
    for (const auto &[eid, d] : game.entities().all()) items.push_back(eid);
    for (EntityId eid : items) game.entities().remove(eid);
  }
  coal += countOf(inventory(), ItemId::COAL);
  glowstone += countOf(inventory(), itemForBlock(BlockType::GLOWSTONE)) -
               countOf(Game::starterKit(), itemForBlock(BlockType::GLOWSTONE));
  CHECK(glowstone == 2 * kills);
  CHECK(coal > 0);
  CHECK(coal < kills);
}

TEST_CASE_FIXTURE(EditGame, "the debug panel can spawn a test creature in front of you") {
  conn.send(MovePlayer{game.findPlayer(id)->position, -90.0f, 0.0f}); // facing -Z
  game.pump();
  CHECK(run(SpawnDebugEntity{EntityKind::TestCreature}).empty());
  REQUIRE(game.entities().size() == 1);
  const Entity &e = game.entities().all().begin()->second;
  CHECK(e.kind == EntityKind::TestCreature);
  glm::vec3 d = e.body.position - game.findPlayer(id)->position;
  CHECK(d.z == doctest::Approx(-3.0f).epsilon(0.01));
  CHECK(rejected(run(SpawnDebugEntity{static_cast<EntityKind>(999)})));
}

// ─── Animals: feeding and eating ───────────────────────────────────────

namespace {

// FightGame's flat strip, with a woolly where the test creature stood.
struct FeedGame : FightGame {
  EntityId woolly = 0;
  FeedGame() {
    game.entities().remove(target);
    auto w = game.entities().spawn(EntityKind::Woolly, spot);
    REQUIRE(w);
    woolly = *w;
  }
  Entity *animal() { return game.entities().find(woolly); }
  int held() { return inventory().slot(game.findPlayer(id)->selected_slot).count; }
};

} // namespace

TEST_CASE("the natural spawner has a rule per animal and enemy") {
  Game g;
  CHECK(g.spawner().rules().size() ==
        std::size(kAnimalKinds) + std::size(kPetKinds) + std::size(kEnemyKinds) +
            std::size(kFishKinds));
}

TEST_CASE_FIXTURE(FeedGame, "feeding an animal its favourite makes it happy and it gives back") {
  hold(BlockType::OAK_LEAF);
  run(GiveItem{itemForBlock(BlockType::OAK_LEAF), 2}); // 3 leaves in hand
  REQUIRE(held() == 3);

  auto evs = run(InteractEntity{woolly});
  CHECK_FALSE(rejected(evs));
  CHECK(held() == 2);
  CHECK(animal()->happy_ms > 0);
  CHECK(animal()->fed_cooldown_ms > 0);

  // The product pops out after a second (and the player, close by, may grab it).
  wait(0.9f);
  bool any = false;
  for (const auto &[eid, e] : game.entities().all()) any |= e.item.id == ItemId::WOOL;
  CHECK_FALSE(any);
  game.advance(0.2f);
  any = countOf(inventory(), ItemId::WOOL) > 0;
  for (const auto &[eid, e] : game.entities().all()) any |= e.item.id == ItemId::WOOL;
  CHECK(any);
}

TEST_CASE_FIXTURE(FeedGame, "a fed animal isn't hungry for a while") {
  hold(BlockType::OAK_LEAF);
  run(GiveItem{itemForBlock(BlockType::OAK_LEAF), 1});
  run(InteractEntity{woolly});
  CHECK(rejected(run(InteractEntity{woolly})));
  CHECK(held() == 1); // the refused leaves weren't eaten
}

TEST_CASE_FIXTURE(FeedGame, "a woolly eats any leaves") {
  for (BlockType leaf : {BlockType::OAK_LEAF, BlockType::PINE_LEAF, BlockType::PALM_LEAF,
                         BlockType::CHERRY_LEAF}) {
    CAPTURE(static_cast<int>(leaf));
    hold(leaf);
    CHECK_FALSE(rejected(run(InteractEntity{woolly})));
    animal()->fed_cooldown_ms = 0; // hungry again for the next one
  }
}

namespace {

// FeedGame with a Chicken or Pig in the woolly's place, and the player
// holding `food` (a plain item, not a block).
struct FarmAnimalGame : FeedGame {
  EntityId swap(EntityKind kind, ItemId food, uint16_t count) {
    game.entities().remove(woolly);
    auto a = game.entities().spawn(kind, spot);
    REQUIRE(a);
    woolly = *a;
    run(GiveItem{food, count});
    for (int i = 0; i < kHotbarSlots; ++i)
      if (inventory().slot(i).id == food) run(SelectSlot{i});
    return woolly;
  }
  // Feeds once, lets the gift pop out, and says what it was.
  ItemId feedOnce() {
    REQUIRE_FALSE(rejected(run(InteractEntity{woolly})));
    for (int t = 0; t < 12; ++t) {
      game.advance(0.1f);
      pollAll(conn);
      animal()->body.position = spot; // grazers wander: keep it in reach
      for (const auto &[eid, e] : game.entities().all())
        if (e.kind == EntityKind::DroppedItem) {
          ItemId got = e.item.id;
          game.entities().remove(eid);
          return got;
        }
    }
    return ItemId::NONE;
  }
};

} // namespace

TEST_CASE_FIXTURE(FarmAnimalGame, "a chicken eats seeds and lays an egg") {
  swap(EntityKind::Chicken, ItemId::WHEAT_SEEDS, 2);
  REQUIRE(held() == 2);
  const int eggs = countOf(inventory(), ItemId::EGG);
  ItemId got = feedOnce();
  CHECK(held() == 1);
  CHECK((got == ItemId::EGG || countOf(inventory(), ItemId::EGG) == eggs + 1));
  CHECK(rejected(run(InteractEntity{woolly}))); // not hungry yet
  CHECK(held() == 1);
}

TEST_CASE_FIXTURE(FarmAnimalGame, "a pig eats carrots and digs up both kinds of mushroom") {
  swap(EntityKind::Pig, ItemId::CARROT, 40);
  const ItemId brown = itemForBlock(BlockType::BROWN_MUSHROOM),
               red = itemForBlock(BlockType::RED_MUSHROOM);
  int browns = 0, reds = 0;
  for (int i = 0; i < 30; ++i) {
    const int b0 = countOf(inventory(), brown), r0 = countOf(inventory(), red);
    ItemId got = feedOnce();
    if (got == ItemId::NONE) // the player, close by, grabbed it
      got = countOf(inventory(), brown) > b0 ? brown
            : countOf(inventory(), red) > r0 ? red : ItemId::NONE;
    CHECK((got == brown || got == red));
    browns += got == brown;
    reds += got == red;
    animal()->fed_cooldown_ms = 0;
  }
  CHECK(browns > 0);
  CHECK(reds > 0);
  CHECK(held() == 10);
}

TEST_CASE_FIXTURE(FarmAnimalGame, "a cow eats wheat and gives milk") {
  swap(EntityKind::Cow, ItemId::WHEAT, 1);
  const int milk = countOf(inventory(), ItemId::MILK);
  ItemId got = feedOnce();
  CHECK((got == ItemId::MILK || countOf(inventory(), ItemId::MILK) == milk + 1));
  CHECK(held() == 0);
}

TEST_CASE_FIXTURE(FarmAnimalGame, "farm animals refuse the wrong food") {
  swap(EntityKind::Pig, ItemId::WHEAT_SEEDS, 1);
  CHECK(rejected(run(InteractEntity{woolly})));
  swap(EntityKind::Chicken, ItemId::CARROT, 1);
  CHECK(rejected(run(InteractEntity{woolly})));
  swap(EntityKind::Cow, ItemId::CARROT, 1);
  CHECK(rejected(run(InteractEntity{woolly})));
}

TEST_CASE_FIXTURE(FeedGame, "animals refuse the wrong food or an empty hand") {
  hold(BlockType::STONE);
  CHECK(rejected(run(InteractEntity{woolly})));
  CHECK(held() == 1);
  hold(BlockType::GRASS); // no longer a woolly's food
  CHECK(rejected(run(InteractEntity{woolly})));
  run(SelectSlot{9}); // empty
  CHECK(rejected(run(InteractEntity{woolly})));
  CHECK(animal()->fed_cooldown_ms == 0);
}

TEST_CASE_FIXTURE(FeedGame, "feeding needs reach and an animal") {
  hold(BlockType::OAK_LEAF);
  animal()->body.position = spot + glm::vec3(0, 0, -6);
  CHECK(rejected(run(InteractEntity{woolly})));
  CHECK(held() == 1);

  auto critter = game.entities().spawn(EntityKind::TestCreature, spot);
  CHECK(rejected(run(InteractEntity{*critter})));
  CHECK(rejected(run(InteractEntity{424242})));
}

TEST_CASE_FIXTURE(FeedGame, "a hit animal flashes and runs from the hunter, faster than it walks") {
  const glm::vec3 me = game.findPlayer(id)->position;
  CHECK_FALSE(rejected(run(AttackEntity{woolly})));
  REQUIRE(animal());
  CHECK(animal()->health == entityType(EntityKind::Woolly).max_health - attackDamage(ItemId::NONE));
  CHECK(animal()->hurt_ms > 0);
  CHECK(animal()->flee_ms == Game::kFleeMs);
  const float before = glm::distance(glm::vec2(me.x, me.z),
                                     glm::vec2(animal()->body.position.x, animal()->body.position.z));
  game.advance(1.5f);
  const float after = glm::distance(glm::vec2(me.x, me.z),
                                    glm::vec2(animal()->body.position.x, animal()->body.position.z));
  CHECK(after > before + 1.5f);
  game.advance(Game::kFleeMs / 1000.0f);
  CHECK(animal()->flee_ms == 0); // and then it calms down
}

TEST_CASE_FIXTURE(FeedGame, "a hunted animal drops raw meat when it falls") {
  wield(ItemId::DIAMOND_SWORD);
  int hits = 0;
  while (animal() && hits < 10) {
    run(AttackEntity{woolly});
    ++hits;
    game.advance(0.45f);
    pollAll(conn);
    if (Entity *e = animal()) {
      e->body.position = spot;
      e->body.velocity = glm::vec3(0.0f);
    }
  }
  CHECK_FALSE(animal());
  int meat = countOf(inventory(), ItemId::RAW_MEAT);
  for (const auto &[eid, e] : game.entities().all())
    if (e.kind == EntityKind::DroppedItem && e.item.id == ItemId::RAW_MEAT) meat += e.item.count;
  CHECK(meat == entityType(EntityKind::Woolly).drops[0].count);
  CHECK(countOf(inventory(), ItemId::WOOL) == 0); // meat only
}

TEST_CASE_FIXTURE(FeedGame, "pets, stray or tamed, and shell turtles can't be hunted") {
  for (EntityKind k : {EntityKind::Puppy, EntityKind::Kitten, EntityKind::ShellTurtle}) {
    CAPTURE(entityType(k).name);
    auto e = game.entities().spawn(k, spot + glm::vec3(0.5f, 0, 0));
    REQUIRE(e);
    CHECK(rejected(run(AttackEntity{*e})));
    CHECK(game.entities().find(*e)->flee_ms == 0);
    game.entities().remove(*e);
  }
}

TEST_CASE_FIXTURE(FeedGame, "snapshots show a happy animal") {
  hold(BlockType::OAK_LEAF);
  run(InteractEntity{woolly});
  game.advance(0.05f);
  auto snap = lastSnapshot(pollAll(conn));
  REQUIRE(snap);
  bool happy = false;
  for (const EntityView &v : snap->entities)
    if (v.id == woolly) happy = v.happy;
  CHECK(happy);
}

TEST_CASE_FIXTURE(EditGame, "eating food heals and uses one up") {
  // Hurt the player with a fall first.
  glm::vec3 p = game.findPlayer(id)->position;
  conn.send(::at(p + glm::vec3(0, 12, 0), true));
  conn.send(::at(p + glm::vec3(0, 11, 0), false));
  conn.send(::at(p, true));
  game.pump();
  REQUIRE(game.findPlayer(id)->vitals.health() == kFull - 9 * Vitals::kHpScale); // 15

  run(GiveItem{ItemId::BERRIES, 3});
  for (int i = 0; i < kHotbarSlots; ++i)
    if (inventory().slot(i).id == ItemId::BERRIES) run(SelectSlot{i});
  CHECK_FALSE(rejected(run(EatItem{})));
  CHECK(game.findPlayer(id)->vitals.health() == 35);
  CHECK(countOf(inventory(), ItemId::BERRIES) == 2);

  run(EatItem{});
  run(EatItem{}); // 55 → 60: capped
  CHECK(game.findPlayer(id)->vitals.health() == kFull);
  CHECK(countOf(inventory(), ItemId::BERRIES) == 0);
}

TEST_CASE_FIXTURE(EditGame, "you can't eat when full and well fed, or eat non-food") {
  run(GiveItem{ItemId::SWEET_PETALS, 4});
  for (int i = 0; i < kHotbarSlots; ++i)
    if (inventory().slot(i).id == ItemId::SWEET_PETALS) run(SelectSlot{i});
  // Full health but not well fed: eating still tops up well-fed time.
  CHECK_FALSE(rejected(run(EatItem{})));
  CHECK(game.findPlayer(id)->vitals.fedMs() == 6 * Vitals::kFedPerPointMs);
  CHECK_FALSE(rejected(run(EatItem{})));
  CHECK_FALSE(rejected(run(EatItem{})));
  REQUIRE(game.findPlayer(id)->vitals.fedMs() == Vitals::kMaxFedMs);
  CHECK(rejected(run(EatItem{})));
  CHECK(countOf(inventory(), ItemId::SWEET_PETALS) == 1);

  run(SelectSlot{0}); // glowstone
  CHECK(rejected(run(EatItem{})));
}

namespace {

// EditGame on a chosen difficulty, with the player hurt by a fall (to 15).
struct HungryGame : EditGame {
  ScopedDifficulty difficulty;
  explicit HungryGame(Difficulty d = Difficulty::Normal) : difficulty(d) {
    glm::vec3 p = game.findPlayer(id)->position;
    conn.send(::at(p + glm::vec3(0, 12, 0), true));
    conn.send(::at(p + glm::vec3(0, 11, 0), false));
    conn.send(::at(p, true));
    game.pump();
    REQUIRE(game.findPlayer(id)->vitals.health() == 15);
  }
  int health() { return game.findPlayer(id)->vitals.health(); }
  void wait(float seconds) {
    for (float t = 0; t < seconds; t += 0.5f) game.advance(0.5f);
  }
};

} // namespace

TEST_CASE_FIXTURE(HungryGame, "on normal, health only comes back while well fed") {
  wait(20.0f);
  CHECK(health() == 15);
  auto v = game.findPlayer(id)->vitals_sent;
  REQUIRE(v);
  CHECK(v->regen_blocked);
  CHECK(v->fed_s == 0);

  run(GiveItem{ItemId::RAW_PEBBLEFISH, 1}); // 2 points: 90 s fed
  for (int i = 0; i < kHotbarSlots; ++i)
    if (inventory().slot(i).id == ItemId::RAW_PEBBLEFISH) run(SelectSlot{i});
  run(EatItem{});
  CHECK(health() == 15 + 2 * Vitals::kHpScale);
  game.advance(0.05f);
  v = game.findPlayer(id)->vitals_sent;
  REQUIRE(v);
  CHECK_FALSE(v->regen_blocked);
  CHECK(v->fed_s == 90);

  wait(20.0f);
  CHECK(health() == kFull);
}

TEST_CASE("on easy, health comes back without food") {
  HungryGame g{Difficulty::Easy};
  g.wait(30.0f);
  CHECK(g.health() == kFull);
  auto v = g.game.findPlayer(g.id)->vitals_sent;
  REQUIRE(v);
  CHECK_FALSE(v->regen_blocked);
}

TEST_CASE("on hard, health needs food too") {
  HungryGame g{Difficulty::Hard};
  g.wait(20.0f);
  CHECK(g.health() == 15);
}

// ─── Enemies ───────────────────────────────────────────────────────────

namespace {

constexpr float kMidnightSeconds = 0.0f, kNoonSeconds = 43200.0f;

// FightGame's strip opened up to the sky, at midnight, on Normal, with an
// enemy kept pressed against the player.
struct EnemyGame : FightGame {
  ScopedDifficulty difficulty{Difficulty::Normal};
  EntityId enemy = 0;
  glm::vec3 me_pos;

  EnemyGame() {
    game.entities().remove(target);
    fill(game.world(), {4, ground + 1, 1}, {7, kChunkHeight - 1, 10}, BlockType::AIR);
    run(SetTimeOfDay{kMidnightSeconds});
    me_pos = game.findPlayer(id)->position;
    enemy = spawnEnemy(EntityKind::CaveGrumble);
  }

  EntityId spawnEnemy(EntityKind k, glm::vec3 offset = {0.0f, 0.0f, -0.8f}) {
    auto e = game.entities().spawn(k, me_pos + offset);
    REQUIRE(e);
    return *e;
  }
  Entity *foe() { return game.entities().find(enemy); }
  int health() const { return game.findPlayer(id)->vitals.health(); }

  // One tick with everyone held in place (the client would be moving the
  // player; here they stand still).
  std::vector<Event> tick() {
    conn.send(MovePlayer{me_pos, 0.0f, 0.0f, false, false, true});
    game.pump();
    if (Entity *e = foe()) {
      e->body.position = me_pos + glm::vec3(0.0f, 0.0f, -0.8f);
      e->body.velocity = glm::vec3(0.0f);
    }
    game.advance(Game::kTickSeconds);
    return pollAll(conn);
  }

  static std::vector<KnockedBack> knocks(const std::vector<Event> &evs) {
    std::vector<KnockedBack> out;
    for (const Event &e : evs)
      if (auto *k = std::get_if<KnockedBack>(&e)) out.push_back(*k);
    return out;
  }
};

} // namespace

TEST_CASE_FIXTURE(EnemyGame, "an enemy touching you hurts and knocks you back") {
  auto evs = tick();
  CHECK(health() == kFull - 2 * Vitals::kHpScale);
  auto k = knocks(evs);
  REQUIRE(k.size() == 1);
  CHECK(k[0].velocity.z > 1.0f); // away from the enemy, which is at -Z
  CHECK(k[0].velocity.y > 0.0f);
  CHECK(knocks(pollAll(other)).empty()); // only the player who was hit
}

namespace {

void dress(PlayerState &ps, ArmorMaterial m) {
  for (int p = 0; p < kArmorPieces; ++p)
    ps.inventory.set(kArmorSlot0 + p, {armorItem(m, static_cast<ArmorPiece>(p)), 1});
}

std::vector<CombatText> words(const std::vector<Event> &evs) {
  std::vector<CombatText> out;
  for (const Event &e : evs)
    if (const auto *w = std::get_if<CombatText>(&e)) out.push_back(*w);
  return out;
}

} // namespace

TEST_CASE_FIXTURE(EnemyGame, "armor blocks part of a blow for a point, and its owner is told") {
  PlayerState &me = *game.findPlayer(id);
  dress(me, ArmorMaterial::Copper); // defense 4: blocks 2 to 4, a fixed 3
  auto evs = tick();
  CHECK(health() == kFull - (2 * Vitals::kHpScale - 3));
  CHECK(me.inventory.armorLeft() == 109);
  int told = 0;
  for (const Event &e : evs) told += std::holds_alternative<InventoryContents>(e);
  CHECK(told == 1);
  CHECK(words(evs).empty()); // something got through
}

TEST_CASE_FIXTURE(EnemyGame, "good armor blocks a weak blow whole, and says so") {
  PlayerState &me = *game.findPlayer(id);
  dress(me, ArmorMaterial::Diamond); // defense 18: a fixed 13 against 10
  auto evs = tick();
  CHECK(health() == kFull);
  CHECK(me.inventory.armorLeft() == 439);
  auto w = words(evs);
  REQUIRE(w.size() == 1);
  CHECK(w[0].word == CombatWord::Blocked);
  CHECK(w[0].player == id);
  CHECK(knocks(evs).size() == 1); // still shoved
}

TEST_CASE_FIXTURE(EnemyGame, "spent armor blocks nothing") {
  PlayerState &me = *game.findPlayer(id);
  for (int p = 0; p < kArmorPieces; ++p) {
    const ItemId piece = armorItem(ArmorMaterial::Iron, static_cast<ArmorPiece>(p));
    me.inventory.set(kArmorSlot0 + p, {piece, 1, static_cast<uint16_t>(armorPoints(piece))});
  }
  tick();
  CHECK(health() == kFull - 2 * Vitals::kHpScale);
  CHECK(me.inventory.armorLeft() == 0);
}

TEST_CASE_FIXTURE(EnemyGame, "an enemy that rolls a 1 misses") {
  game.dice().fix(1);
  auto evs = tick();
  CHECK(health() == kFull);
  CHECK(knocks(evs).empty());
  auto w = words(evs);
  REQUIRE(w.size() == 1);
  CHECK(w[0].word == CombatWord::Missed);
  CHECK(foe()->attack_cooldown_ms > 0); // and has to wind up again
}

TEST_CASE_FIXTURE(EnemyGame, "an enemy that rolls a 20 hits half as hard again") {
  game.dice().fix(20);
  auto evs = tick();
  CHECK(health() == kFull - 3 * Vitals::kHpScale);
  auto w = words(evs);
  REQUIRE(w.size() == 1);
  CHECK(w[0].word == CombatWord::Ouch);
}

TEST_CASE_FIXTURE(FightGame, "a swing that rolls a 1 misses, but takes its time and wears the tool") {
  const int max = creature()->health;
  wield(ItemId::IRON_SWORD);
  game.dice().fix(1);
  auto evs = run(AttackEntity{target});
  CHECK(creature()->health == max);
  CHECK(creature()->hurt_ms == 0);
  auto said = words(evs);
  REQUIRE(said.size() == 1);
  CHECK(said[0].word == CombatWord::Miss);
  PlayerState &me = *game.findPlayer(id);
  CHECK(me.inventory.slot(me.selected_slot).wear == 1);
  CHECK(rejected(run(AttackEntity{target}))); // the cooldown
}

TEST_CASE_FIXTURE(FightGame, "a 20 crits for double, and a sword crits on a 19 too") {
  creature()->health = 100;
  game.dice().fix(20);
  auto evs = run(AttackEntity{target});
  CHECK(creature()->health == 100 - dealt(2 * attackDamage(ItemId::NONE)));
  auto said = words(evs);
  REQUIRE(said.size() == 1);
  CHECK(said[0].word == CombatWord::Crit);

  wait(1.0f);
  game.dice().fix(19);
  int before = creature()->health;
  run(AttackEntity{target}); // a fist: a plain hit
  CHECK(creature()->health == before - dealt(attackDamage(ItemId::NONE)));

  wait(1.0f);
  wield(ItemId::IRON_SWORD);
  before = creature()->health;
  run(AttackEntity{target});
  CHECK(creature()->health == before - dealt(2 * attackDamage(ItemId::IRON_SWORD)));
}

TEST_CASE_FIXTURE(FightGame, "a creature well above your level is harder to hit") {
  creature()->health = 100;
  creature()->level = 20; // twenty up: under 12 misses
  game.dice().fix(11);
  run(AttackEntity{target});
  CHECK(creature()->health == 100);
  wait(1.0f);
  game.dice().fix(12);
  run(AttackEntity{target});
  CHECK(creature()->health < 100);
}

TEST_CASE_FIXTURE(EnemyGame, "each enemy hits at most once a second") {
  tick();
  int hits = 1;
  for (int i = 0; i < 19; ++i) hits += static_cast<int>(knocks(tick()).size());
  CHECK(hits == 1);
  CHECK(health() == kFull - 2 * Vitals::kHpScale);
  hits += static_cast<int>(knocks(tick()).size()); // 1 s after the first
  CHECK(hits == 2);
  CHECK(health() == kFull - 4 * Vitals::kHpScale);
}

TEST_CASE_FIXTURE(EnemyGame, "two enemies each hit") {
  spawnEnemy(EntityKind::CaveGrumble, {0.8f, 0.0f, 0.0f});
  // The second one isn't held in place, so hit on the very first tick.
  tick();
  CHECK(health() == kFull - 4 * Vitals::kHpScale);
}

TEST_CASE_FIXTURE(EnemyGame, "enemies further than the contact range don't hit") {
  game.entities().remove(enemy);
  enemy = 0;
  auto far = spawnEnemy(EntityKind::CaveGrumble, {0.0f, 0.0f, -3.0f});
  game.entities().find(far)->brain.reset(); // stays put
  for (int i = 0; i < 10; ++i) tick();
  CHECK(health() == kFull);
}

TEST_CASE_FIXTURE(EnemyGame, "easy halves the damage, but never below 1") {
  g_settings.difficulty = Difficulty::Easy;
  tick();
  CHECK(health() == kFull - 5); // a Grumble's 2 halved, times kHpScale

  game.entities().remove(enemy);
  enemy = spawnEnemy(EntityKind::Gloomling);
  for (int i = 0; i < 20; ++i) tick();
  CHECK(health() == kFull - 5 - 5); // a Gloomling's 1 stays 1
}

TEST_CASE_FIXTURE(EnemyGame, "peaceful removes enemies and spawns none") {
  spawnEnemy(EntityKind::Gloomling, {3.0f, 0.0f, 0.0f});
  g_settings.difficulty = Difficulty::Peaceful;
  tick();
  for (const auto &[eid, e] : game.entities().all()) CHECK_FALSE(isEnemy(e.kind));
  CHECK(health() == kFull);

  registerEnemySpawns(game.spawner());
  game.advance(30.0f);
  for (const auto &[eid, e] : game.entities().all()) CHECK_FALSE(isEnemy(e.kind));
}

TEST_CASE_FIXTURE(EnemyGame, "at sunrise surface enemies under the sky vanish, grumbles stay") {
  // Both inside the strip that's open to the sky (x 4..7).
  EntityId gloom = spawnEnemy(EntityKind::Gloomling, {1.2f, 0.0f, -3.0f});
  EntityId crawler = spawnEnemy(EntityKind::ThornCrawler, {-1.2f, 0.0f, -5.0f});
  tick(); // still night
  CHECK(game.entities().find(gloom));
  CHECK(game.entities().find(crawler));

  run(SetTimeOfDay{kNoonSeconds});
  tick();
  CHECK_FALSE(game.entities().find(gloom));
  CHECK_FALSE(game.entities().find(crawler));
  CHECK(foe());
  for (const auto &[eid, e] : game.entities().all())
    CHECK(e.kind != EntityKind::DroppedItem); // vanishing drops nothing
}

TEST_CASE_FIXTURE(EnemyGame, "danger starts with a hunter close by and ends once it's well away") {
  const EntityId hunter = enemy;
  enemy = 0; // placed by hand below
  // Stunned, so its brain leaves `hunting` as it's set here.
  const auto dangerAt = [&](float dist, uint32_t hunting, bool shooting = false) {
    Entity *e = game.entities().find(hunter);
    REQUIRE(e);
    e->body.position = me_pos + glm::vec3(0.0f, dist, 0.0f);
    e->body.velocity = glm::vec3(0.0f);
    e->hurt_ms = 10000;
    e->hunting = hunting;
    e->shooting = shooting;
    bool danger = false;
    for (const Event &ev : tick())
      if (const auto *s = std::get_if<EntitySnapshot>(&ev)) danger = s->in_danger;
    return danger;
  };
  CHECK_FALSE(dangerAt(5.0f, 0));       // close, but not after anyone
  CHECK_FALSE(dangerAt(5.0f, id + 1));  // after someone else
  CHECK_FALSE(dangerAt(16.0f, id));     // after us, not close yet
  CHECK(dangerAt(10.0f, id));
  CHECK(dangerAt(16.0f, id));           // backing away isn't enough
  CHECK_FALSE(dangerAt(24.0f, id));
  CHECK_FALSE(dangerAt(16.0f, id));     // and it has to come close again
  CHECK(dangerAt(16.0f, id, true));     // unless it's about to shoot
  game.entities().remove(hunter);
  bool danger = true;
  for (const Event &ev : tick())
    if (const auto *s = std::get_if<EntitySnapshot>(&ev)) danger = s->in_danger;
  CHECK_FALSE(danger);
}

TEST_CASE_FIXTURE(EnemyGame, "a skeleton shoots a player in plain sight, and the arrow hurts") {
  game.entities().remove(enemy);
  enemy = 0;
  spawnEnemy(EntityKind::Skeleton, {0.0f, 0.0f, -7.0f});
  const int before = health();
  bool arrow_seen = false;
  for (int i = 0; i < 20 * 12 && health() >= before; ++i) {
    tick();
    for (const auto &[eid, e] : game.entities().all())
      if (e.kind == EntityKind::Arrow && e.shooter == EntityKind::Skeleton) arrow_seen = true;
  }
  CHECK(arrow_seen);
  CHECK(health() < before);
  CHECK(game.findPlayer(id)->hurt_by == "was shot by a Skeleton");
}

TEST_CASE_FIXTURE(EnemyGame, "a skeleton's arrow passes creatures, and it dies with a bone or an arrow in its drops") {
  game.entities().remove(enemy);
  enemy = 0;
  const auto &drops = entityType(EntityKind::Skeleton).chance_drops;
  bool bone = false, arrow = false;
  for (const ChanceDrop &d : drops) {
    bone |= d.stack.id == ItemId::BONE;
    arrow |= d.stack.id == ItemId::ARROW;
  }
  CHECK(bone);
  CHECK(arrow);

  // A creature standing right in front of the shooter isn't hurt by its arrows.
  const EntityId sk = spawnEnemy(EntityKind::Skeleton, {0.0f, 0.0f, -7.0f});
  const glm::vec3 where = game.entities().find(sk)->body.position;
  const auto bystander = game.entities().spawn(EntityKind::TestCreature, where + glm::vec3(0, 0, 1.5f));
  REQUIRE(bystander);
  const int health_then = game.entities().find(*bystander)->health;
  for (int i = 0; i < 20 * 6; ++i) tick();
  REQUIRE(game.entities().find(*bystander));
  CHECK(game.entities().find(*bystander)->health == health_then);
}

TEST_CASE_FIXTURE(EnemyGame, "at sunrise zombies and mummies vanish") {
  EntityId zombie = spawnEnemy(EntityKind::Zombie, {1.2f, 0.0f, -3.0f});
  EntityId mummy = spawnEnemy(EntityKind::Mummy, {-1.2f, 0.0f, -5.0f});
  run(SetTimeOfDay{kNoonSeconds});
  tick();
  CHECK_FALSE(game.entities().find(zombie));
  CHECK_FALSE(game.entities().find(mummy));
}

TEST_CASE_FIXTURE(EnemyGame, "a surface enemy under a roof survives the day") {
  EntityId gloom = spawnEnemy(EntityKind::Gloomling, {2.0f, 0.0f, 0.0f});
  glm::ivec3 above(game.entities().find(gloom)->body.position);
  // A low roof over a sealed nook: no sky light reaches its feet.
  fill(game.world(), {above.x - 1, above.y - 1, above.z - 1},
       {above.x + 1, above.y + 1, above.z + 1}, BlockType::STONE);
  fill(game.world(), above, above, BlockType::AIR);
  REQUIRE(game.world().getSkyLightAt(above) < kSurfaceEnemyMinSkyLight);
  game.entities().find(gloom)->brain.reset();
  run(SetTimeOfDay{kNoonSeconds});
  tick();
  CHECK(game.entities().find(gloom));
}

TEST_CASE_FIXTURE(EnemyGame, "dying to an enemy respawns you with your items") {
  auto before = inventory().slots();
  bool died = false;
  for (int i = 0; i < 20 * 15 && !died; ++i) {
    tick();
    died = game.findPlayer(id)->vitals.dead();
  }
  REQUIRE(died);
  bool respawned = false;
  for (int i = 0; i < 20 * 4 && !respawned; ++i) {
    game.advance(Game::kTickSeconds);
    for (const Event &e : pollAll(conn)) respawned |= std::holds_alternative<Respawned>(e);
  }
  CHECK(respawned);
  CHECK(health() == kFull);
  CHECK(inventory().slots() == before);
}

TEST_CASE_FIXTURE(EnemyGame, "the dead aren't attacked") {
  conn.send(::at(me_pos + glm::vec3(0, 40, 0), true));
  conn.send(::at(me_pos + glm::vec3(0, 39, 0), false));
  conn.send(::at(me_pos, true));
  game.pump();
  REQUIRE(game.findPlayer(id)->vitals.dead());
  pollAll(conn);
  if (Entity *e = foe()) e->body.position = me_pos + glm::vec3(0.0f, 0.0f, -0.8f);
  game.advance(Game::kTickSeconds);
  CHECK(knocks(pollAll(conn)).empty());
}

// ─── Multiplayer: players ──────────────────────────────────────────────

namespace {

// A host plus guests, each on its own in-process link.
struct PartyGame : SmallGame {
  LocalConnection host;
  std::vector<std::unique_ptr<LocalConnection>> guests;

  PartyGame() {
    game.addClient(host, Game::Role::Host);
    host.send(Join{"Host"});
    game.pump();
    pollAll(host);
  }

  // Joins a guest and returns everything it was sent.
  std::vector<Event> joinGuest(std::string name) {
    guests.push_back(std::make_unique<LocalConnection>());
    game.addClient(*guests.back(), Game::Role::Guest);
    guests.back()->send(Join{std::move(name)});
    game.pump();
    return pollAll(*guests.back());
  }
  LocalConnection &guest(size_t i = 0) { return *guests[i]; }

  std::vector<Event> send(LocalConnection &c, Command cmd) {
    c.send(std::move(cmd));
    game.pump();
    return pollAll(c);
  }

  template <class T>
  static const T *find(const std::vector<Event> &evs) {
    for (const Event &e : evs)
      if (auto *t = std::get_if<T>(&e)) return t;
    return nullptr;
  }
};

} // namespace

TEST_CASE("player names: letters, digits, _ and -, up to 16") {
  CHECK(Game::validName("Ada"));
  CHECK(Game::validName("kid_2-b"));
  CHECK(Game::validName("abcdefghijklmnop"));
  CHECK_FALSE(Game::validName(""));
  CHECK_FALSE(Game::validName("abcdefghijklmnopq"));
  CHECK_FALSE(Game::validName("has space"));
  CHECK_FALSE(Game::validName("emoji\xF0\x9F\x98\x80"));
}

TEST_CASE_FIXTURE(PartyGame, "a guest joins by name and the others are told") {
  auto evs = joinGuest("Bea");
  auto *joined = find<Joined>(evs);
  REQUIRE(joined);
  CHECK(game.findPlayer(joined->id)->name == "Bea");
  auto host_evs = pollAll(host);
  auto *told = find<PlayerJoined>(host_evs);
  REQUIRE(told);
  CHECK(told->id == joined->id);
  CHECK(told->name == "Bea");
  CHECK(game.playerCount() == 2);
}

TEST_CASE_FIXTURE(PartyGame, "an empty name becomes Player<id>") {
  auto evs = joinGuest("");
  auto *joined = find<Joined>(evs);
  REQUIRE(joined);
  CHECK(game.findPlayer(joined->id)->name == "Player" + std::to_string(joined->id));
}

TEST_CASE_FIXTURE(PartyGame, "a name already in the game is refused") {
  auto evs = joinGuest("Host");
  auto *refused = find<JoinRefused>(evs);
  REQUIRE(refused);
  CHECK(refused->reason == "Name already in use");
  CHECK_FALSE(find<Joined>(evs));
  CHECK(game.playerCount() == 1);
}

TEST_CASE_FIXTURE(PartyGame, "a bad name is refused") {
  auto evs = joinGuest("no spaces please");
  CHECK(find<JoinRefused>(evs));
  CHECK(game.playerCount() == 1);
}

TEST_CASE_FIXTURE(PartyGame, "the game holds at most 8 players") {
  for (int i = 1; i < static_cast<int>(Game::kMaxPlayers); ++i)
    REQUIRE(find<Joined>(joinGuest("g" + std::to_string(i))));
  auto evs = joinGuest("late");
  auto *refused = find<JoinRefused>(evs);
  REQUIRE(refused);
  CHECK(refused->reason == "Game is full");
  CHECK(game.playerCount() == Game::kMaxPlayers);
}

TEST_CASE_FIXTURE(PartyGame, "a leaving guest is removed and everyone is told") {
  PlayerId id = find<Joined>(joinGuest("Bea"))->id;
  pollAll(host);
  game.removeClient(guest());
  CHECK(game.playerCount() == 1);
  CHECK_FALSE(game.findPlayer(id));
  auto host_evs = pollAll(host);
  auto *left = find<PlayerLeft>(host_evs);
  REQUIRE(left);
  CHECK(left->id == id);
  // The name is free again.
  CHECK(find<Joined>(joinGuest("Bea")));
}

TEST_CASE_FIXTURE(PartyGame, "removing a link that never joined is harmless") {
  LocalConnection stray;
  game.addClient(stray, Game::Role::Guest);
  game.removeClient(stray);
  game.removeClient(stray);
  CHECK(pollAll(host).empty());
}

TEST_CASE_FIXTURE(PartyGame, "cheats are for the host only") {
  joinGuest("Bea");
  auto rejectedWith = [](const std::vector<Event> &evs) {
    auto *r = find<CommandRejected>(evs);
    return r ? r->reason : std::string();
  };
  CHECK(rejectedWith(send(guest(), GiveItem{ItemId::DIAMOND, 1})) == "give: host only");
  CHECK(rejectedWith(send(guest(), SetTimeOfDay{0.0f})) == "time: host only");
  CHECK(rejectedWith(send(guest(), SpawnDebugEntity{EntityKind::TestCreature})) ==
        "spawn: host only");
  CHECK(rejectedWith(send(guest(), Save{})) == "save: host only");
  CHECK(game.entities().size() == 0);

  CHECK(rejectedWith(send(host, GiveItem{ItemId::DIAMOND, 1})).empty());
}

TEST_CASE_FIXTURE(VitalsGame, "moves from before a respawn are ignored") {
  fall(40.0f);
  REQUIRE(me().vitals.dead());
  advance(Game::kRespawnDelayMs / 1000.0f + 0.1f);
  REQUIRE_FALSE(me().vitals.dead());
  REQUIRE(me().respawn == 1);
  glm::vec3 spawn = me().position;

  MovePlayer stale = at({50.5f, 100.0f, 50.5f}, true); // respawn 0: in flight
  send(stale);
  CHECK(me().position == spawn);

  MovePlayer fresh = stale;
  fresh.respawn = 1;
  send(fresh);
  CHECK(me().position == fresh.position);
}

// ─── Multiplayer: the shared world ─────────────────────────────────────

TEST_CASE_FIXTURE(PartyGame, "a guest is welcomed with the world before it joins") {
  game.world().loadChunkSync(0, 0);
  game.world().setBlockAt({3, 200, 3}, BlockType::GLOWSTONE);
  auto evs = joinGuest("Bea");
  REQUIRE(evs.size() >= 2);
  REQUIRE(std::holds_alternative<Welcome>(evs[0]));
  CHECK(std::holds_alternative<Joined>(evs[1]));
  const Welcome &w = std::get<Welcome>(evs[0]);
  CHECK(w.seed == g_settings.world_seed);
  CHECK(w.noise_offset == g_settings.noise_offset);
  CHECK(w.worldgen == g_settings.worldgen);
  CHECK(w.time_of_day == game.clock().time_of_day);
  CHECK(w.time_scale == g_settings.time_scale);
  CHECK(std::find(w.edits.begin(), w.edits.end(),
                  BlockEdit{{3, 200, 3}, BlockType::GLOWSTONE}) != w.edits.end());
}

TEST_CASE_FIXTURE(SmallGame, "the host isn't sent a Welcome") {
  LocalConnection host;
  game.addClient(host, Game::Role::Host);
  host.send(Join{"Host"});
  game.pump();
  for (const Event &e : pollAll(host)) CHECK_FALSE(std::holds_alternative<Welcome>(e));
}

TEST_CASE_FIXTURE(PartyGame, "guests get the time once a second; the host doesn't") {
  joinGuest("Bea");
  pollAll(host);
  game.advance(Game::kTickSeconds * (Game::kTimeSyncTicks * 3));
  int syncs = 0;
  float last = -1.0f;
  for (const Event &e : pollAll(guest()))
    if (auto *t = std::get_if<TimeSync>(&e)) {
      ++syncs;
      last = t->time_of_day;
      CHECK(t->time_scale == g_settings.time_scale);
    }
  CHECK(syncs == 3);
  CHECK(last == game.clock().time_of_day);
  for (const Event &e : pollAll(host)) CHECK_FALSE(std::holds_alternative<TimeSync>(e));
}

TEST_CASE_FIXTURE(PartyGame, "snapshots show the other players but not yourself") {
  PlayerId bea = PartyGame::find<Joined>(joinGuest("Bea"))->id;
  PlayerId host_id = 0;
  for (PlayerId id = 1; id < 10; ++id)
    if (game.findPlayer(id) && game.findPlayer(id)->name == "Host") host_id = id;
  glm::vec3 near = game.findPlayer(host_id)->position + glm::vec3(2, 0, 0);
  MovePlayer move{near, 30.0f, -10.0f, false, true};
  send(guest(), move);
  pollAll(host);

  game.advance(Game::kTickSeconds);
  auto last = [](const std::vector<Event> &evs) {
    const EntitySnapshot *snap = nullptr;
    for (const Event &e : evs)
      if (auto *s = std::get_if<EntitySnapshot>(&e)) snap = s;
    REQUIRE(snap);
    return *snap;
  };
  EntitySnapshot to_host = last(pollAll(host));
  REQUIRE(to_host.players.size() == 1);
  const PlayerView &v = to_host.players[0];
  CHECK(v.id == bea);
  CHECK(v.name == "Bea");
  CHECK(v.position == near);
  CHECK(v.yaw == 30.0f);
  CHECK(v.pitch == -10.0f);
  CHECK(v.crouch);

  EntitySnapshot to_bea = last(pollAll(guest()));
  REQUIRE(to_bea.players.size() == 1);
  CHECK(to_bea.players[0].id == host_id);
}

// ─── Multiplayer: guest records ────────────────────────────────────────

namespace {

// A party bound to a save directory, so guests' records hit the disk.
struct SavedParty : PartyGame {
  ScopedSeed seed;
  TempDir dir;
  SavedParty() { game.load(dir.path.string()); } // nothing there yet: binds the dir

  PlayerId joinedId(const std::vector<Event> &evs) {
    auto *j = find<Joined>(evs);
    REQUIRE(j);
    return j->id;
  }
};

} // namespace

TEST_CASE_FIXTURE(SavedParty, "a guest who leaves is saved and comes back with their stuff") {
  game.setMode(GameMode::Creative); // so the saved flying is kept
  PlayerId id = joinedId(joinGuest("Bea"));
  MovePlayer move{{5.5f, 90.0f, 6.5f}, 12.0f, -4.0f, true};
  send(guest(), move);
  send(guest(), SelectSlot{4});
  const Inventory before = game.findPlayer(id)->inventory;

  game.removeClient(guest());
  CHECK(std::filesystem::exists(dir.path / "players" / "Bea.dat"));

  auto evs = joinGuest("Bea");
  auto *j = find<Joined>(evs);
  REQUIRE(j);
  CHECK(j->position == move.position);
  CHECK(j->yaw == 12.0f);
  CHECK(j->pitch == -4.0f);
  CHECK(j->slot == 4);
  CHECK(j->fly);
  CHECK(game.findPlayer(j->id)->inventory.slots() == before.slots());
}

TEST_CASE_FIXTURE(SavedParty, "a new name starts at spawn with the starter kit") {
  PlayerId id = joinedId(joinGuest("New"));
  CHECK(game.findPlayer(id)->inventory.slots() == Game::starterKit().slots());
  CHECK_FALSE(game.guestRecord("New"));
}

TEST_CASE_FIXTURE(SavedParty, "the host's save writes guests still playing, and load reads them") {
  joinGuest("Bea");
  MovePlayer move{{1.5f, 95.0f, 2.5f}, 0.0f, 0.0f};
  send(guest(), move);
  REQUIRE(game.save());
  CHECK(std::filesystem::exists(dir.path / "players" / "Bea.dat"));

  Game reloaded;
  reloaded.load(dir.path.string());
  const auto *rec = reloaded.guestRecord("Bea");
  REQUIRE(rec);
  CHECK(rec->player.position == move.position);
}

TEST_CASE_FIXTURE(SavedParty, "the host never takes a guest's record") {
  joinGuest("Bea");
  game.removeClient(guest());
  REQUIRE(game.guestRecord("Bea"));
  LocalConnection host2;
  game.removeClient(host);
  game.addClient(host2, Game::Role::Host);
  host2.send(Join{"Bea"}); // same name as the record, but the host
  game.pump();
  auto evs = pollAll(host2);
  auto *j = find<Joined>(evs);
  REQUIRE(j);
  CHECK(game.findPlayer(j->id)->inventory.slots() == Game::starterKit().slots());
}

// ─── Creative mode ─────────────────────────────────────────────────────

TEST_CASE_FIXTURE(EditGame, "creative: placing uses nothing up and breaking drops nothing") {
  game.setMode(GameMode::Creative);
  run(GiveItem{itemForBlock(BlockType::COBBLESTONE), 1});
  int slot = -1;
  for (int i = 0; i < kHotbarSlots; ++i)
    if (inventory().slot(i).id == itemForBlock(BlockType::COBBLESTONE)) slot = i;
  REQUIRE(slot >= 0);
  run(SelectSlot{slot});
  for (int x = 5; x < 8; ++x) CHECK(changes(run(PlaceBlock{{x, ground + 1, 5}})) == 1);
  CHECK(inventory().slot(slot) == ItemStack{itemForBlock(BlockType::COBBLESTONE), 1});

  size_t entities_before = game.entities().size();
  Inventory before = inventory();
  CHECK(changes(mine({5, ground + 1, 5})) == 1);
  CHECK(at({5, ground + 1, 5}) == BlockType::AIR);
  CHECK(inventory().slots() == before.slots());
  CHECK(game.entities().size() == entities_before);
}

TEST_CASE_FIXTURE(EditGame, "creative: every building block can be placed") {
  game.setMode(GameMode::Creative);
  const glm::ivec3 spot{5, ground + 1, 5};
  for (auto v = static_cast<uint16_t>(BlockType::OAK_PLANKS);
       v <= static_cast<uint16_t>(BlockType::PINK_BLOCK); ++v) {
    BlockType b = static_cast<BlockType>(v);
    CAPTURE(v);
    CHECK(changes(place(spot, b)) == 1);
    CHECK(at(spot) == b);
    mine(spot);
    run(DropItem{true}); // free the slot: there are more blocks than hotbar slots
  }
}

TEST_CASE_FIXTURE(EditGame, "survival: a placed brick breaks into one brick") {
  game.setMode(GameMode::Creative);
  REQUIRE(changes(place({5, ground + 1, 5}, BlockType::BRICKS)) == 1);

  game.setMode(GameMode::Survival);
  run(SelectSlot{9});
  wield(ItemId::STONE_PICKAXE);
  int before = countOf(inventory(), itemForBlock(BlockType::BRICKS));
  CHECK(changes(mine({5, ground + 1, 5})) == 1);
  CHECK(countOf(inventory(), itemForBlock(BlockType::BRICKS)) == before + 1);
}

// ─── Falling out of the world ──────────────────────────────────────────

TEST_CASE_FIXTURE(EditGame, "a player below the world is put back on top of the same column") {
  MovePlayer fell;
  fell.position = {5.5f, -1746.0f, 5.5f};
  auto evs = run(fell);
  const Respawned *back = nullptr;
  for (const Event &e : evs)
    if (const auto *r = std::get_if<Respawned>(&e)) back = r;
  REQUIRE(back);
  int top = kChunkHeight - 1;
  while (at({5, top, 5}) == BlockType::AIR) --top;
  CHECK(back->position == glm::vec3(5.5f, top + 1.0f, 5.5f));
  CHECK(game.findPlayer(id)->position == back->position);

  // Moves still in flight from down there are stale; nobody got hurt.
  run(fell);
  CHECK(game.findPlayer(id)->position == back->position);
  CHECK(game.findPlayer(id)->vitals.health() == kFull);
}

TEST_CASE_FIXTURE(VitalsGame, "creative: no fall damage, drowning or stamina drain") {
  game.setMode(GameMode::Creative);
  fall(10.0f);
  CHECK(me().vitals.health() == kFull);

  MovePlayer under = at({0.5f, 60.0f, 0.5f}, false);
  under.in_water = under.eyes_underwater = true;
  under.sprinting = true;
  send(under);
  advance(15.0f);
  CHECK(me().vitals.breath() == Vitals::kBreathMax);
  CHECK(me().vitals.stamina() == kFull);
  CHECK(me().vitals.health() == kFull);
}

TEST_CASE_FIXTURE(EnemyGame, "creative: enemies don't hit or chase you") {
  game.setMode(GameMode::Creative);
  for (int i = 0; i < 40; ++i) CHECK(knocks(tick()).empty());
  CHECK(health() == kFull);

  // Let it roam: with no targets it never closes in to touch the player.
  game.advance(5.0f);
  CHECK(health() == kFull);
}

TEST_CASE_FIXTURE(PartyGame, "creative: guests may use the palette, other cheats stay the host's") {
  game.setMode(GameMode::Creative);
  joinGuest("Bea");
  CHECK_FALSE(find<CommandRejected>(send(guest(), GiveItem{ItemId::DIAMOND, 64})));
  CHECK(find<CommandRejected>(send(guest(), SetTimeOfDay{0.0f})));
  CHECK(find<CommandRejected>(send(guest(), Save{})));
}

TEST_CASE_FIXTURE(PartyGame, "Joined tells every player the world's mode") {
  CHECK(find<Joined>(joinGuest("Bea"))->mode == GameMode::Survival);
  game.setMode(GameMode::Creative);
  CHECK(find<Joined>(joinGuest("Cy"))->mode == GameMode::Creative);
}

TEST_CASE_FIXTURE(SmallGame, "a saved flyer lands in a survival world") {
  WorldSave::PlayerData pd;
  pd.position = {0.5f, 120.0f, 0.5f};
  pd.fly_mode = 1;
  game.restore({}, {}, pd);
  LocalConnection conn;
  CHECK_FALSE(join(game, conn).fly);

  SmallGame creative;
  WorldSave::LevelData level;
  level.mode = GameMode::Creative;
  creative.game.restore(level, {}, pd);
  LocalConnection c2;
  CHECK(join(creative.game, c2).fly);
}

TEST_CASE_FIXTURE(PartyGame, "a guest crafts at the host's table, checked the same way") {
  game.world().loadChunkSync(0, 0);
  PlayerId bea_id = find<Joined>(joinGuest("Bea"))->id;
  PlayerState &bea = *game.findPlayer(bea_id);
  bea.inventory.set(0, {itemForBlock(BlockType::COBBLESTONE), 4});
  see(bea.seen, itemForBlock(BlockType::COBBLESTONE));
  CHECK(reason(send(guest(), Craft{kStoneBricksRecipe, false})) ==
        "craft: needs a Crafting Table nearby");
  glm::ivec3 near = glm::ivec3(glm::floor(bea.position)) + glm::ivec3(1, 0, 0);
  game.world().setBlockAt(near, BlockType::CRAFTING_TABLE);
  send(guest(), Craft{kStoneBricksRecipe, false});
  CHECK(heldCount(bea.inventory, itemForBlock(BlockType::STONE_BRICKS)) == 4);
}

TEST_CASE_FIXTURE(PartyGame, "two players looking in the same furnace both see it change") {
  game.world().loadChunkSync(0, 0);
  PlayerId bea_id = find<Joined>(joinGuest("Bea"))->id;
  PlayerState &bea = *game.findPlayer(bea_id);
  glm::ivec3 at_ = glm::ivec3(glm::floor(bea.position)) + glm::ivec3(1, 0, 0);
  game.world().setBlockAt(at_, BlockType::FURNACE);
  PlayerId host_id = 0;
  for (PlayerId pid = 1; pid < 10; ++pid)
    if (game.findPlayer(pid) && pid != bea_id) host_id = pid;
  REQUIRE(host_id);
  game.findPlayer(host_id)->position = bea.position; // stand together
  send(host, OpenContainer{at_});
  send(guest(), OpenContainer{at_});
  bea.inventory.set(0, {ItemId::RAW_COPPER, 2});
  send(guest(), MoveItems{0, kFurnaceInput, 0});
  game.pump();
  std::vector<Event> seen_by_host;
  host.poll(seen_by_host);
  const ContainerView *v = nullptr;
  for (const Event &e : seen_by_host)
    if (const auto *c = std::get_if<ContainerView>(&e)) v = c;
  REQUIRE(v);
  CHECK(v->input == ItemStack{ItemId::RAW_COPPER, 2});
}

// ─── Fishing ───────────────────────────────────────────────────────────

namespace {

// EditGame with a pond 2 deep just in front (-Z) of the player, who stands
// on stone with a rod in hand.
struct FishingGame : EditGame {
  FishingGame() {
    auto put = [&](int x, int y, int z, BlockType b) {
      if (at({x, y, z}) != b) game.world().setBlockAt({x, y, z}, b);
    };
    for (int x = 1; x <= 10; ++x)
      for (int z = 0; z <= 11; ++z) {
        bool pond = z <= 6;
        put(x, ground - 1, z, pond ? BlockType::WATER : BlockType::STONE);
        put(x, ground, z, pond ? BlockType::WATER : BlockType::STONE);
        for (int y = ground + 1; y <= ground + 5; ++y) put(x, y, z, BlockType::AIR);
      }
    moveTo({5.5f, ground + 1.0f, 8.5f});
    wield(ItemId::FISHING_ROD);
  }

  const PlayerState &me() { return *game.findPlayer(id); }
  Entity *bobber() {
    return me().fishing ? game.entities().find(me().fishing->bobber) : nullptr;
  }
  std::vector<Event> cast() { return run(CastLine{{0.0f, 0.2f, -1.0f}}); }
  // Ticks until the bobber bites (or the time runs out); false if it never did.
  bool waitForBite(float seconds) {
    for (int t = 0; t < static_cast<int>(seconds * 20); ++t) {
      game.tick();
      if (bobber() && bobber()->biting) return true;
    }
    return false;
  }
  static const Caught *caught(const std::vector<Event> &evs) {
    for (const Event &e : evs)
      if (const auto *c = std::get_if<Caught>(&e)) return c;
    return nullptr;
  }
};

} // namespace

TEST_CASE_FIXTURE(FishingGame, "a cast lands in the pond and floats on top") {
  CHECK(cast().empty());
  REQUIRE(bobber());
  CHECK(bobber()->owner == id);
  for (int t = 0; t < 40; ++t) game.tick();
  REQUIRE(bobber());
  glm::vec3 p = bobber()->body.position;
  CHECK(p.z < 7.0f);   // out over the water
  CHECK(p.z > 0.0f);
  CHECK(p.y == doctest::Approx(ground + 1.0f - 0.12f)); // at the surface
  CHECK(me().fishing->bite_at_ms > 0);
}

TEST_CASE_FIXTURE(FishingGame, "one bobber each: a second cast replaces the first") {
  cast();
  EntityId first = me().fishing->bobber;
  cast();
  CHECK(me().fishing->bobber != first);
  CHECK_FALSE(game.entities().find(first));
  int bobbers = 0;
  for (const auto &[eid, e] : game.entities().all()) bobbers += e.kind == EntityKind::Bobber;
  CHECK(bobbers == 1);
}

TEST_CASE_FIXTURE(FishingGame, "casting needs a rod and a real direction") {
  wield(ItemId::STICKS);
  CHECK(rejected(cast()));
  wield(ItemId::FISHING_ROD);
  CHECK(rejected(run(CastLine{{0.0f, 0.0f, 0.0f}})));
  CHECK(rejected(run(CastLine{{std::nanf(""), 0.0f, -1.0f}})));
  CHECK(rejected(run(ReelIn{}))); // no line out
  CHECK_FALSE(me().fishing);
}

TEST_CASE_FIXTURE(FishingGame, "reeling in during a bite catches a fish and wears the rod") {
  cast();
  REQUIRE(waitForBite(kBiteMaxMs / 1000.0f + 2.0f));
  pollAll(conn);
  auto evs = run(ReelIn{});
  const Caught *c = caught(evs);
  REQUIRE(c);
  CHECK(heldCount(inventory(), c->item) >= 1);
  CHECK(inventory().slot(me().selected_slot) == ItemStack{ItemId::FISHING_ROD, 1, 1});
  CHECK_FALSE(me().fishing);
  CHECK_FALSE(bobber());
}

TEST_CASE_FIXTURE(FishingGame, "reeling in early, or from land, brings up nothing and costs nothing") {
  cast();
  for (int t = 0; t < 40; ++t) game.tick(); // landed, but no bite before 5 s
  pollAll(conn);
  auto evs = run(ReelIn{});
  CHECK_FALSE(caught(evs));
  CHECK_FALSE(me().fishing);
  CHECK(inventory().slot(me().selected_slot) == ItemStack{ItemId::FISHING_ROD, 1, 0});

  // On land: straight down at the player's feet, then wait long enough.
  run(CastLine{{0.0f, -1.0f, 0.0f}});
  CHECK_FALSE(waitForBite(kBiteMaxMs / 1000.0f + 2.0f));
  CHECK_FALSE(caught(run(ReelIn{})));
}

TEST_CASE_FIXTURE(FishingGame, "a missed bite swims off and another comes later") {
  cast();
  REQUIRE(waitForBite(kBiteMaxMs / 1000.0f + 2.0f));
  // Let the window pass.
  for (int t = 0; t < (kBiteWindowMs + 400) / Game::kTickMs; ++t) game.tick();
  REQUIRE(bobber());
  CHECK_FALSE(bobber()->biting);
  CHECK(me().fishing->bite_at_ms > 0);
  CHECK(waitForBite(kBiteMaxMs / 1000.0f + 2.0f)); // still on the line
}

TEST_CASE_FIXTURE(FishingGame, "a fish near the bobber halves the wait") {
  for (int i = 0; i < 6; ++i) {
    cast();
    for (int t = 0; t < 40; ++t) game.tick();
    REQUIRE(bobber());
    auto fish = game.entities().spawn(EntityKind::Pebblefish,
                                      bobber()->body.position - glm::vec3(0.0f, 0.8f, 0.0f));
    REQUIRE(fish);
    // Re-roll with the fish there, the way a new landing would.
    game.findPlayer(id)->fishing->bite_at_ms = 0;
    CHECK(waitForBite(kBiteMaxMs / 2000.0f + 0.5f));
    game.entities().remove(*fish);
    run(ReelIn{});
  }
}

TEST_CASE_FIXTURE(FishingGame, "the line breaks on switching item, walking away or dying") {
  cast();
  REQUIRE(bobber());
  wield(ItemId::STICKS);
  game.tick();
  CHECK_FALSE(me().fishing);
  CHECK_FALSE(bobber());

  wield(ItemId::FISHING_ROD);
  cast();
  for (int t = 0; t < 40; ++t) game.tick();
  REQUIRE(bobber());
  moveTo({5.5f, ground + 1.0f, 8.5f + kLineBreakDistance + 2.0f});
  game.tick();
  CHECK_FALSE(me().fishing);

  moveTo({5.5f, ground + 1.0f, 8.5f});
  cast();
  game.findPlayer(id)->vitals.damage(kFull);
  game.tick();
  CHECK_FALSE(me().fishing);
  for (const auto &[eid, e] : game.entities().all()) CHECK(e.kind != EntityKind::Bobber);
}

TEST_CASE_FIXTURE(FishingGame, "leaving takes your bobber with you") {
  cast();
  REQUIRE(bobber());
  game.removeClient(conn);
  for (const auto &[eid, e] : game.entities().all()) CHECK(e.kind != EntityKind::Bobber);
}

TEST_CASE_FIXTURE(FishingGame, "a full inventory drops the catch at your feet") {
  PlayerState &p = *game.findPlayer(id);
  for (int i = 0; i < kInventorySlots; ++i)
    if (i != p.selected_slot) p.inventory.set(i, {itemForBlock(BlockType::DIRT), 64});
  cast();
  REQUIRE(waitForBite(kBiteMaxMs / 1000.0f + 2.0f));
  pollAll(conn);
  auto evs = run(ReelIn{});
  const Caught *c = caught(evs);
  REQUIRE(c);
  bool dropped = false;
  for (const auto &[eid, e] : game.entities().all())
    dropped |= e.kind == EntityKind::DroppedItem && e.item.id == c->item;
  CHECK(dropped);
}

TEST_CASE_FIXTURE(FishingGame, "the rod breaks after its last catch, and creative never wears it") {
  game.findPlayer(id)->inventory.set(game.findPlayer(id)->selected_slot,
                                     {ItemId::FISHING_ROD, 1, 63});
  cast();
  REQUIRE(waitForBite(kBiteMaxMs / 1000.0f + 2.0f));
  pollAll(conn);
  auto evs = run(ReelIn{});
  CHECK(caught(evs));
  CHECK(inventory().slot(me().selected_slot).empty());
  bool broke = false;
  for (const Event &e : evs)
    if (const auto *b = std::get_if<ToolBroke>(&e)) broke = b->item == ItemId::FISHING_ROD;
  CHECK(broke);

  game.setMode(GameMode::Creative);
  wield(ItemId::FISHING_ROD);
  cast();
  REQUIRE(waitForBite(kBiteMaxMs / 1000.0f + 2.0f));
  run(ReelIn{});
  CHECK(inventory().slot(me().selected_slot) == ItemStack{ItemId::FISHING_ROD, 1, 0});
}

TEST_CASE_FIXTURE(FishingGame, "fish can't be hit") {
  auto fish = game.entities().spawn(EntityKind::Sunfin, glm::vec3(5.5f, ground + 0.2f, 7.0f));
  REQUIRE(fish);
  CHECK(rejected(run(AttackEntity{*fish})));
  CHECK(game.entities().find(*fish));
}

TEST_CASE_FIXTURE(FishingGame, "bobbers in snapshots carry their owner and bite") {
  cast();
  REQUIRE(waitForBite(kBiteMaxMs / 1000.0f + 2.0f));
  pollAll(conn);
  game.tick();
  bool seen = false;
  for (const Event &e : pollAll(conn))
    if (const auto *s = std::get_if<EntitySnapshot>(&e))
      for (const EntityView &v : s->entities)
        if (v.kind == EntityKind::Bobber) seen = v.owner == id && v.biting;
  CHECK(seen);
}

// ─── Chests ────────────────────────────────────────────────────────────

TEST_CASE_FIXTURE(EditGame, "a chest takes anything, and shows every viewer") {
  glm::ivec3 at_{5, ground + 1, 5};
  place(at_, BlockType::CHEST);
  REQUIRE(game.chestAt(at_));
  PlayerState &me = *game.findPlayer(id);
  me.inventory.set(20, {itemForBlock(BlockType::DIRT), 30});
  me.inventory.set(21, {ItemId::WOOD_SWORD, 1, 5});
  CHECK(reason(run(MoveItems{20, kContainerSlot0, 0})) == "move: nothing open");

  std::optional<ContainerView> v = lastView(run(OpenContainer{at_}));
  REQUIRE(v);
  CHECK(v->kind == ContainerKind::Chest);
  CHECK(v->slots.size() == static_cast<size_t>(kChestSlots));

  run(MoveItems{20, kContainerSlot0 + 19, 10});
  auto evs = run(MoveItems{21, kContainerSlot0 + 3, 0});
  Chest &c = *game.chestAt(at_);
  CHECK(c[19] == ItemStack{itemForBlock(BlockType::DIRT), 10});
  CHECK(c[3] == ItemStack{ItemId::WOOD_SWORD, 1, 5});
  CHECK(me.inventory.slot(20) == ItemStack{itemForBlock(BlockType::DIRT), 20});
  REQUIRE(lastView(evs));
  CHECK(lastView(evs)->slots[3] == c[3]);
  // Out again, and nothing past the chest's last slot.
  run(MoveItems{kContainerSlot0 + 3, 30, 0});
  CHECK(me.inventory.slot(30) == ItemStack{ItemId::WOOD_SWORD, 1, 5});
  CHECK(reason(run(MoveItems{20, kContainerSlot0 + kChestSlots, 0})) == "move: not allowed");
  // Furnace slot rules don't apply: dirt goes in slot 2 (a furnace's output).
  CHECK(run(MoveItems{20, kContainerSlot0 + 2, 1}).size() >= 1);
  CHECK(c[2] == ItemStack{itemForBlock(BlockType::DIRT), 1});
}

TEST_CASE_FIXTURE(EditGame, "breaking a chest spills it; walking away closes it") {
  glm::ivec3 at_{5, ground + 1, 5};
  place(at_, BlockType::CHEST);
  (*game.chestAt(at_))[0] = {ItemId::DIAMOND, 3};
  run(OpenContainer{at_});
  moveTo({5.5f, ground + 1.0f, 15.5f});
  game.tick();
  std::optional<ContainerView> v = lastView(pollAll(conn));
  REQUIRE(v);
  CHECK_FALSE(v->open);

  moveTo({5.5f, ground + 1.0f, 8.5f});
  wield(ItemId::WOOD_AXE);
  mine(at_);
  CHECK_FALSE(game.chestAt(at_));
  CHECK(heldCount(inventory(), itemForBlock(BlockType::CHEST)) == 1);
  bool spilled = false;
  for (const auto &[eid, e] : game.entities().all())
    spilled |= e.kind == EntityKind::DroppedItem && e.item == ItemStack{ItemId::DIAMOND, 3};
  CHECK(spilled);
}

TEST_CASE_FIXTURE(EditGame, "chests are saved with the world") {
  ScopedSeed seed;
  TempDir dir;
  CHECK_FALSE(game.load(dir.path.string()));
  glm::ivec3 at_{5, ground + 1, 5};
  place(at_, BlockType::CHEST);
  (*game.chestAt(at_))[7] = {ItemId::RUBY, 2};
  run(Save{});

  ScopedRenderDistance rd2{0};
  Game loaded;
  REQUIRE(loaded.load(dir.path.string()));
  REQUIRE(loaded.chestAt(at_));
  CHECK((*loaded.chestAt(at_))[7] == ItemStack{ItemId::RUBY, 2});
}

TEST_CASE_FIXTURE(EditGame, "a treasure chest needs a key, then fills with loot") {
  glm::ivec3 at_{5, ground + 1, 5};
  game.world().setBlockAt(at_, BlockType::TREASURE_CHEST);
  PlayerState &me = *game.findPlayer(id);

  // No key: refused, and nothing changes.
  CHECK(reason(run(OpenContainer{at_})) == "open: locked (needs a Treasure Key)");
  CHECK(at(at_) == BlockType::TREASURE_CHEST);
  CHECK_FALSE(game.chestAt(at_));

  // Can't be broken open, in survival or creative.
  wield(ItemId::DIAMOND_PICKAXE);
  CHECK(reason(run(BreakBlock{at_})) == "break: unbreakable block");
  game.setMode(GameMode::Creative);
  CHECK(reason(run(BreakBlock{at_})) == "break: unbreakable block");
  game.setMode(GameMode::Survival);
  CHECK(at(at_) == BlockType::TREASURE_CHEST);

  me.inventory.set(me.selected_slot, {ItemId::TREASURE_KEY, 2});
  auto evs = run(OpenContainer{at_});
  CHECK(me.inventory.slot(me.selected_slot) == ItemStack{ItemId::TREASURE_KEY, 1});
  CHECK(at(at_) == BlockType::CHEST);
  REQUIRE(game.chestAt(at_));
  int stacks = 0;
  for (const ItemStack &s : *game.chestAt(at_)) stacks += !s.empty();
  CHECK(stacks >= kTreasureMinStacks);
  CHECK(stacks <= kTreasureMaxStacks);
  std::optional<ContainerView> v = lastView(evs);
  REQUIRE(v);
  CHECK(v->open);
  CHECK(v->kind == ContainerKind::Chest);
  CHECK(me.open_container == at_);
  // Everyone hears the block change.
  bool told = false;
  for (const Event &e : pollAll(other))
    if (const auto *b = std::get_if<BlockChanged>(&e))
      told |= b->pos == at_ && b->type == BlockType::CHEST;
  CHECK(told);

  // From now on it's an ordinary chest: opening again costs no key.
  run(CloseContainer{});
  run(OpenContainer{at_});
  CHECK(me.inventory.slot(me.selected_slot) == ItemStack{ItemId::TREASURE_KEY, 1});
}

TEST_CASE_FIXTURE(EditGame, "two players see the same chest") {
  glm::ivec3 at_{5, ground + 1, 5};
  place(at_, BlockType::CHEST);
  // The observer walks over and looks in too.
  other.send(MovePlayer{{6.5f, ground + 1.0f, 8.5f}, 0.0f, 0.0f, false, false});
  game.pump();
  other.send(OpenContainer{at_});
  game.pump();
  pollAll(other);
  run(OpenContainer{at_});
  game.findPlayer(id)->inventory.set(20, {ItemId::COAL, 9});
  run(MoveItems{20, kContainerSlot0, 0});
  std::optional<ContainerView> v = lastView(pollAll(other));
  REQUIRE(v);
  CHECK(v->slots[0] == ItemStack{ItemId::COAL, 9});
}

// ─── Doors ─────────────────────────────────────────────────────────────

namespace {
struct DoorGame : EditGame {
  glm::ivec3 door{5, ground + 1, 5};
  glm::ivec3 top() const { return door + glm::ivec3(0, 1, 0); }

  // Holds `n` doors and places one at `pos`, looking along `yaw`.
  std::vector<Event> placeDoor(glm::ivec3 pos, float yaw = 0.0f, uint16_t n = 1) {
    conn.send(MovePlayer{{5.5f, ground + 1.0f, 8.5f}, yaw, 0.0f, false, false});
    game.pump();
    PlayerState &me = *game.findPlayer(id);
    me.inventory.set(me.selected_slot, {ItemId::WOODEN_DOOR, n});
    pollAll(conn);
    return run(PlaceBlock{pos});
  }
};
} // namespace

TEST_CASE_FIXTURE(DoorGame, "a door is placed closed, two high, facing its placer, and used up") {
  auto evs = placeDoor(door, 0.0f, 2); // looking +X
  CHECK(changes(evs) == 2);
  CHECK(at(door) == doorBlock(false, DoorFacing::East, false));
  CHECK(at(top()) == doorBlock(true, DoorFacing::East, false));
  const PlayerState &me = *game.findPlayer(id);
  CHECK(me.inventory.slot(me.selected_slot) == ItemStack{ItemId::WOODEN_DOOR, 1});
  CHECK(changes(pollAll(other)) == 2);

  // Looking the other ways.
  glm::ivec3 next = door + glm::ivec3(-2, 0, 0);
  game.world().setBlockAt(next - glm::ivec3(0, 1, 0), BlockType::STONE);
  game.world().setBlockAt(next, BlockType::AIR);
  game.world().setBlockAt(next + glm::ivec3(0, 1, 0), BlockType::AIR);
  placeDoor(next, -90.0f);
  CHECK(at(next) == doorBlock(false, DoorFacing::North, false));
}

TEST_CASE_FIXTURE(DoorGame, "a door needs ground under it and two clear cells") {
  // No room: something in the top cell.
  game.world().setBlockAt(top(), BlockType::STONE);
  CHECK(reason(placeDoor(door)) == "place: no room for a door");
  CHECK(at(door) == BlockType::AIR);
  const PlayerState &me = *game.findPlayer(id);
  CHECK(me.inventory.slot(me.selected_slot) == ItemStack{ItemId::WOODEN_DOOR, 1});
  // Nothing under it.
  game.world().setBlockAt(top(), BlockType::AIR);
  CHECK(reason(placeDoor(top())) == "place: a door needs ground under it");
  // Not on another door either.
  placeDoor(door);
  CHECK(reason(placeDoor(top() + glm::ivec3(0, 1, 0))) == "place: a door needs ground under it");
}

TEST_CASE_FIXTURE(DoorGame, "either half opens and closes the whole door, for everyone") {
  placeDoor(door);
  pollAll(other);
  CHECK(changes(run(UseDoor{door})) == 2);
  CHECK(doorOpen(at(door)));
  CHECK(doorOpen(at(top())));
  CHECK(changes(pollAll(other)) == 2);
  run(UseDoor{top()});
  CHECK_FALSE(doorOpen(at(door)));
  CHECK_FALSE(doorOpen(at(top())));
  CHECK(doorFacing(at(door)) == DoorFacing::East); // it only swings

  CHECK(reason(run(UseDoor{door + glm::ivec3(1, 0, 0)})) == "door: that isn't a door");
  moveTo({5.5f, ground + 1.0f, 5.5f + 9.0f});
  CHECK(reason(run(UseDoor{door})) == "door: out of reach");
  CHECK_FALSE(doorOpen(at(door)));
}

TEST_CASE_FIXTURE(DoorGame, "a door won't shut on someone standing in it") {
  placeDoor(door);
  run(UseDoor{door});
  moveTo({5.5f, ground + 1.0f, 5.5f}); // in the doorway
  CHECK(reason(run(UseDoor{door})) == "door: someone's in the way");
  CHECK(doorOpen(at(door)));
}

TEST_CASE_FIXTURE(DoorGame, "a door won't shut on an animal, body or head") {
  placeDoor(door); // shuts across the west side of its cell
  run(UseDoor{door});
  const glm::vec3 floor(door.x + 0.5f, door.y, door.z + 0.5f);
  auto camel = game.entities().spawn(EntityKind::Camel, floor);
  REQUIRE(camel);
  Entity &e = *game.entities().find(*camel);
  e.yaw = 90.0f; // facing +X

  auto evs = run(UseDoor{door});
  CHECK(reason(evs) == "door: something's in the way");
  CHECK(doorOpen(at(door)));
  bool told = false;
  for (const Event &ev : evs)
    if (const auto *n = std::get_if<Notice>(&ev)) told |= n->text == "Something's in the way";
  CHECK(told);

  // Stood outside, but looking in: the head's still in the doorway.
  e.body.position.x = door.x - 1.0f;
  CHECK(reason(run(UseDoor{door})) == "door: something's in the way");
  CHECK(doorOpen(at(door)));

  // Backed right off, it shuts.
  e.body.position.x = door.x - 2.5f;
  run(UseDoor{door});
  CHECK_FALSE(doorOpen(at(door)));
}

TEST_CASE_FIXTURE(DoorGame, "a door won't shut on any kind of creature") {
  placeDoor(door);
  run(UseDoor{door});
  const glm::vec3 floor(door.x + 0.5f, door.y, door.z + 0.5f);
  int tried = 0;
  for (int i = 0; i < 256; ++i) {
    const auto kind = static_cast<EntityKind>(i);
    if (!isValidEntityKind(kind)) continue;
    if (!isAnimal(kind) && !isFish(kind) && !isEnemy(kind) && !isAggressive(kind) &&
        !isVehicle(kind))
      continue;
    CAPTURE(entityType(kind).name);
    auto id = game.entities().spawn(kind, floor);
    REQUIRE(id);
    CHECK(reason(run(UseDoor{door})) == "door: something's in the way");
    CHECK(doorOpen(at(door)));
    game.entities().remove(*id);
    ++tried;
  }
  CHECK(tried > 10);
  run(UseDoor{door}); // all gone: it shuts
  CHECK_FALSE(doorOpen(at(door)));
}

TEST_CASE_FIXTURE(DoorGame, "breaking either half takes the whole door and drops one") {
  for (glm::ivec3 hit : {door, door + glm::ivec3(0, 1, 0)}) {
    CAPTURE(hit.y - door.y);
    placeDoor(door);
    PlayerState &me = *game.findPlayer(id);
    me.inventory.set(me.selected_slot, {});
    auto evs = mine(hit);
    CHECK(changes(evs) == 2);
    CHECK(at(door) == BlockType::AIR);
    CHECK(at(top()) == BlockType::AIR);
    CHECK(heldCount(inventory(), ItemId::WOODEN_DOOR) == 1);
    me.inventory.set(me.selected_slot, {});
    for (int i = 0; i < kInventorySlots; ++i) me.inventory.set(i, {});
  }
}

TEST_CASE_FIXTURE(DoorGame, "a door pops off when the ground under it goes") {
  placeDoor(door);
  wield(ItemId::DIAMOND_SHOVEL);
  glm::ivec3 ground_cell = door - glm::ivec3(0, 1, 0);
  // Whatever the ground is, a diamond pickaxe or shovel gets through it quickly.
  if (toughness(at(ground_cell)).best == ToolKind::Pickaxe) wield(ItemId::DIAMOND_PICKAXE);
  auto evs = mine(ground_cell);
  CHECK(changes(evs) == 3);
  CHECK(at(door) == BlockType::AIR);
  CHECK(at(top()) == BlockType::AIR);
  CHECK(dropped(game, ItemId::WOODEN_DOOR) == 1);
}

namespace {
std::vector<SoundCue> cues(const std::vector<Event> &evs) {
  std::vector<SoundCue> out;
  for (const Event &e : evs)
    if (const auto *c = std::get_if<SoundCue>(&e)) out.push_back(*c);
  return out;
}
} // namespace

TEST_CASE_FIXTURE(DoorGame, "a door swinging sounds once, from the doorway, for everyone") {
  placeDoor(door); // placing has its own sound (below)
  pollAll(other);
  const glm::vec3 middle = glm::vec3(door) + glm::vec3(0.5f, 1.0f, 0.5f);

  auto opened = cues(run(UseDoor{top()}));
  REQUIRE(opened.size() == 1u);
  CHECK(opened[0] == SoundCue{Cue::DoorOpen, middle});
  CHECK(cues(pollAll(other)) == opened);

  auto shut = cues(run(UseDoor{door}));
  REQUIRE(shut.size() == 1u);
  CHECK(shut[0] == SoundCue{Cue::DoorClose, middle});

  // Refused: silent.
  run(UseDoor{door});
  moveTo({5.5f, ground + 1.0f, 5.5f});
  auto refused = run(UseDoor{door});
  CHECK(reason(refused) == "door: someone's in the way");
  CHECK(cues(refused).empty());
  moveTo({5.5f, ground + 1.0f, 5.5f + 9.0f});
  CHECK(cues(run(UseDoor{door})).empty()); // out of reach

  // Breaking it is a break, not a swing.
  moveTo({5.5f, ground + 1.0f, 8.5f});
  pollAll(other);
  auto broke = cues(mine(door));
  REQUIRE(broke.size() == 1u);
  CHECK(broke[0].cue == Cue::BlockBreak);
}

TEST_CASE_FIXTURE(EditGame, "a chest opens for the first to look in and shuts after the last") {
  glm::ivec3 at_{5, ground + 1, 5};
  place(at_, BlockType::CHEST);
  const glm::vec3 lid = glm::vec3(at_) + glm::vec3(0.5f, 1.0f, 0.5f);
  other.send(MovePlayer{{6.5f, ground + 1.0f, 8.5f}, 0.0f, 0.0f, false, false});
  game.pump();
  pollAll(other);

  auto opened = cues(run(OpenContainer{at_}));
  REQUIRE(opened.size() == 1u);
  CHECK(opened[0] == SoundCue{Cue::ChestOpen, lid});
  CHECK(cues(pollAll(other)) == opened); // everyone near hears it
  CHECK(cues(run(OpenContainer{at_})).empty()); // already looking in

  // A second viewer: no creak, and no knock until both have left.
  other.send(OpenContainer{at_});
  game.pump();
  CHECK(cues(pollAll(conn)).empty());
  CHECK(cues(run(CloseContainer{})).empty());
  other.send(CloseContainer{});
  game.pump();
  auto shut = cues(pollAll(conn));
  REQUIRE(shut.size() == 1u);
  CHECK(shut[0] == SoundCue{Cue::ChestClose, lid});
  CHECK(cues(run(CloseContainer{})).empty()); // nothing open

  // Walking away shuts it too.
  run(OpenContainer{at_});
  moveTo({5.5f, ground + 1.0f, 15.5f});
  game.tick();
  shut = cues(pollAll(conn));
  REQUIRE(shut.size() == 1u);
  CHECK(shut[0].cue == Cue::ChestClose);

  // Looking from one chest into another shuts the first.
  moveTo({5.5f, ground + 1.0f, 8.5f});
  glm::ivec3 next{6, ground + 1, 5};
  place(next, BlockType::CHEST);
  run(OpenContainer{at_});
  auto moved = cues(run(OpenContainer{next}));
  REQUIRE(moved.size() == 2u);
  CHECK(moved[0] == SoundCue{Cue::ChestClose, lid});
  CHECK(moved[1].cue == Cue::ChestOpen);

  // A furnace latches instead.
  glm::ivec3 oven{4, ground + 1, 5};
  game.world().setBlockAt(oven, BlockType::FURNACE);
  run(CloseContainer{});
  auto latched = run(OpenContainer{oven});
  CHECK(reason(latched) == "");
  REQUIRE(cues(latched).size() == 1u);
  CHECK(cues(latched)[0] == SoundCue{Cue::FurnaceOpen, glm::vec3(oven) + 0.5f});
  auto clicked = cues(run(CloseContainer{}));
  REQUIRE(clicked.size() == 1u);
  CHECK(clicked[0] == SoundCue{Cue::FurnaceClose, glm::vec3(oven) + 0.5f});
}

TEST_CASE_FIXTURE(DoorGame, "breaking a block sounds once, for everyone, with what it was") {
  moveTo({5.5f, ground + 1.0f, 8.5f});
  const glm::ivec3 spot = door;
  const glm::vec3 centre = glm::vec3(spot) + 0.5f;
  game.world().setBlockAt(spot, BlockType::DIRT);
  game.world().setBlockAt(spot + glm::ivec3(0, 1, 0), BlockType::TALL_GRASS); // falls with it

  auto evs = mine(spot);
  CHECK(reason(evs) == "");
  auto heard = cues(evs);
  REQUIRE(heard.size() == 1u);
  CHECK(heard[0] == SoundCue{Cue::BlockBreak, centre, BlockType::DIRT});
  CHECK(cues(pollAll(other)) == heard);

  // Refused: not held long enough. Silent.
  game.world().setBlockAt(spot, BlockType::STONE);
  run(StartBreak{spot});
  auto early = run(BreakBlock{spot});
  CHECK(reason(early) == "break: not yet");
  CHECK(cues(early).empty());
}

TEST_CASE_FIXTURE(DoorGame, "a door or a bed breaks with one sound") {
  placeDoor(door);
  PlayerState &me = *game.findPlayer(id);
  me.inventory.set(me.selected_slot, {});
  auto heard = cues(mine(top()));
  REQUIRE(heard.size() == 1u);
  CHECK(heard[0].cue == Cue::BlockBreak);
  CHECK(isDoor(heard[0].block));

  const BlockType foot = bedBlock(BedColour::Red, false, DoorFacing::East);
  const BlockType head = bedBlock(BedColour::Red, true, DoorFacing::East);
  game.world().setBlockAt(door, foot);
  game.world().setBlockAt(door + glm::ivec3(1, 0, 0), head);
  heard = cues(mine(door));
  REQUIRE(heard.size() == 1u);
  CHECK(isBed(heard[0].block));
}

TEST_CASE_FIXTURE(DoorGame, "placing sounds once, for everyone, with what ended up there") {
  moveTo({5.5f, ground + 1.0f, 8.5f});
  pollAll(other);
  auto heard = cues(place(door, BlockType::OAK_PLANKS));
  REQUIRE(heard.size() == 1u);
  CHECK(heard[0] == SoundCue{Cue::BlockPlace, glm::vec3(door) + 0.5f, BlockType::OAK_PLANKS});
  CHECK(cues(pollAll(other)) == heard);

  // Refused: occupied. Silent.
  auto refused = place(door, BlockType::STONE);
  CHECK(reason(refused) == "place: cell occupied");
  CHECK(cues(refused).empty());

  // A slab on the same slab: the full block, one cell down.
  const glm::ivec3 next = door + glm::ivec3(1, 0, 0);
  place(next, BlockType::OAK_SLAB);
  hold(BlockType::OAK_SLAB);
  heard = cues(run(PlaceBlock{next + glm::ivec3(0, 1, 0), {0, -1, 0}}));
  REQUIRE(heard.size() == 1u);
  CHECK(heard[0] == SoundCue{Cue::BlockPlace, glm::vec3(next) + 0.5f, BlockType::OAK_PLANKS});

  // A torch on the side of the planks: the facing torch.
  const glm::ivec3 side = door + glm::ivec3(0, 0, 1);
  game.world().setBlockAt(side, BlockType::AIR);
  hold(BlockType::TORCH);
  auto torch = run(PlaceBlock{side, {0, 0, -1}});
  CHECK(reason(torch) == "");
  heard = cues(torch);
  REQUIRE(heard.size() == 1u);
  CHECK(isTorch(heard[0].block));
  CHECK(heard[0].block != BlockType::TORCH);
}

TEST_CASE_FIXTURE(DoorGame, "a door or a bed is placed with one sound") {
  auto heard = cues(placeDoor(door));
  REQUIRE(heard.size() == 1u);
  CHECK(heard[0].cue == Cue::BlockPlace);
  CHECK(isDoor(heard[0].block));
  CHECK(heard[0].position == glm::vec3(door) + glm::vec3(0.5f, 1.0f, 0.5f));
  CHECK(cues(placeDoor(door)).empty()); // refused: no room
  pollAll(other);

  const glm::ivec3 bed = door + glm::ivec3(-2, 0, 0);
  for (glm::ivec3 cell : {bed, bed + glm::ivec3(1, 0, 0)}) { // foot, and head (east)
    game.world().setBlockAt(cell - glm::ivec3(0, 1, 0), BlockType::STONE);
    game.world().setBlockAt(cell, BlockType::AIR);
    game.world().setBlockAt(cell + glm::ivec3(0, 1, 0), BlockType::AIR);
  }
  PlayerState &me = *game.findPlayer(id);
  me.inventory.set(me.selected_slot, {ItemId::RED_BED, 1});
  auto bed_evs = run(PlaceBlock{bed});
  CHECK(reason(bed_evs) == "");
  heard = cues(bed_evs);
  REQUIRE(heard.size() == 1u);
  CHECK(isBed(heard[0].block));
  CHECK(heard[0].position == glm::vec3(bed) + 0.5f);
}

TEST_CASE_FIXTURE(DoorGame, "creative breaks sound too") {
  game.setMode(GameMode::Creative);
  moveTo({5.5f, ground + 1.0f, 8.5f});
  game.world().setBlockAt(door, BlockType::GLASS);
  auto heard = cues(run(BreakBlock{door}));
  REQUIRE(heard.size() == 1u);
  CHECK(heard[0].block == BlockType::GLASS);
}

TEST_CASE_FIXTURE(DoorGame, "doors are saved open or shut") {
  ScopedSeed seed;
  TempDir dir;
  CHECK_FALSE(game.load(dir.path.string()));
  placeDoor(door);
  run(UseDoor{door});
  run(Save{});

  ScopedRenderDistance rd{0};
  Game loaded;
  REQUIRE(loaded.load(dir.path.string()));
  loaded.world().loadChunkSync(0, 0);
  loaded.world().flushPendingEdits();
  CHECK(loaded.world().getBlockAt(glm::vec3(door) + 0.5f) ==
        doorBlock(false, DoorFacing::East, true));
  CHECK(loaded.world().getBlockAt(glm::vec3(top()) + 0.5f) ==
        doorBlock(true, DoorFacing::East, true));
}

// ─── Beds ──────────────────────────────────────────────────────────────

namespace {
struct BedGame : EditGame {
  glm::ivec3 foot{5, ground + 1, 5};
  glm::ivec3 head() const { return foot + glm::ivec3(1, 0, 0); } // looking +X

  BedGame() {
    // A flat floor round the bed, clear above it, so the terrain doesn't matter.
    for (int x = 2; x <= 9; ++x)
      for (int z = 2; z <= 9; ++z) {
        game.world().setBlockAt({x, ground, z}, BlockType::STONE);
        for (int y = ground + 1; y <= ground + 4; ++y)
          game.world().setBlockAt({x, y, z}, BlockType::AIR);
      }
  }

  // Holds `n` beds of `item` and places one at `pos`, looking along `yaw`.
  std::vector<Event> placeBed(glm::ivec3 pos, float yaw = 0.0f, uint16_t n = 1,
                              ItemId item = ItemId::RED_BED) {
    conn.send(MovePlayer{{5.5f, ground + 1.0f, 8.5f}, yaw, 0.0f, false, false});
    game.pump();
    PlayerState &me = *game.findPlayer(id);
    me.inventory.set(me.selected_slot, {item, n});
    pollAll(conn);
    return run(PlaceBlock{pos});
  }
};
} // namespace

TEST_CASE_FIXTURE(BedGame, "a bed is placed foot first, its head the way you look, and used up") {
  auto evs = placeBed(foot, 0.0f, 2); // looking +X
  CHECK(changes(evs) == 2);
  CHECK(at(foot) == bedBlock(BedColour::Red, false, DoorFacing::East));
  CHECK(at(head()) == bedBlock(BedColour::Red, true, DoorFacing::East));
  const PlayerState &me = *game.findPlayer(id);
  CHECK(me.inventory.slot(me.selected_slot) == ItemStack{ItemId::RED_BED, 1});
  CHECK(changes(pollAll(other)) == 2);

  // Looking north (-Z), in another colour.
  glm::ivec3 next = foot + glm::ivec3(-2, 0, 0);
  placeBed(next, -90.0f, 1, ItemId::GREEN_BED);
  CHECK(at(next) == bedBlock(BedColour::Green, false, DoorFacing::North));
  CHECK(at(next + glm::ivec3(0, 0, -1)) == bedBlock(BedColour::Green, true, DoorFacing::North));
}

TEST_CASE_FIXTURE(BedGame, "a bed needs two clear cells with ground under both") {
  // Something where the head would go.
  game.world().setBlockAt(head(), BlockType::STONE);
  CHECK(reason(placeBed(foot)) == "place: no room for a bed");
  CHECK(at(foot) == BlockType::AIR);
  const PlayerState &me = *game.findPlayer(id);
  CHECK(me.inventory.slot(me.selected_slot) == ItemStack{ItemId::RED_BED, 1});
  // Water's no good either.
  game.world().setBlockAt(head(), BlockType::WATER);
  CHECK(reason(placeBed(foot)) == "place: no room for a bed");
  // A hole under the head.
  game.world().setBlockAt(head(), BlockType::AIR);
  game.world().setBlockAt(head() - glm::ivec3(0, 1, 0), BlockType::AIR);
  CHECK(reason(placeBed(foot)) == "place: a bed needs ground under it");
  CHECK(at(foot) == BlockType::AIR);
  // Not on top of another bed.
  game.world().setBlockAt(head() - glm::ivec3(0, 1, 0), BlockType::STONE);
  placeBed(foot);
  CHECK(reason(placeBed(foot + glm::ivec3(0, 1, 0))) == "place: a bed needs ground under it");
  // And a door won't stand on one.
  conn.send(MovePlayer{{5.5f, ground + 1.0f, 8.5f}, 0.0f, 0.0f, false, false});
  game.pump();
  game.findPlayer(id)->inventory.set(me.selected_slot, {ItemId::WOODEN_DOOR, 1});
  CHECK(reason(run(PlaceBlock{foot + glm::ivec3(0, 1, 0)})) ==
        "place: a door needs ground under it");
}

TEST_CASE_FIXTURE(BedGame, "breaking either half takes the whole bed and drops one of its colour") {
  for (bool hit_head : {false, true}) {
    CAPTURE(hit_head);
    placeBed(foot, 0.0f, 1, ItemId::BLUE_BED);
    PlayerState &me = *game.findPlayer(id);
    me.inventory.set(me.selected_slot, {});
    auto evs = mine(hit_head ? head() : foot);
    CHECK(changes(evs) == 2);
    CHECK(at(foot) == BlockType::AIR);
    CHECK(at(head()) == BlockType::AIR);
    CHECK(heldCount(inventory(), ItemId::BLUE_BED) == 1);
    for (int i = 0; i < kInventorySlots; ++i) me.inventory.set(i, {});
  }
}

TEST_CASE_FIXTURE(BedGame, "a bed pops off when the ground under either half goes") {
  for (bool under_head : {false, true}) {
    CAPTURE(under_head);
    placeBed(foot, 0.0f, 1, ItemId::PINK_BED);
    wield(ItemId::DIAMOND_PICKAXE);
    glm::ivec3 ground_cell = (under_head ? head() : foot) - glm::ivec3(0, 1, 0);
    auto evs = mine(ground_cell);
    CHECK(changes(evs) == 3);
    CHECK(at(foot) == BlockType::AIR);
    CHECK(at(head()) == BlockType::AIR);
    CHECK(dropped(game, ItemId::PINK_BED) == (under_head ? 2 : 1));
    game.world().setBlockAt(ground_cell, BlockType::STONE);
  }
}

TEST_CASE_FIXTURE(BedGame, "beds are saved") {
  ScopedSeed seed;
  TempDir dir;
  CHECK_FALSE(game.load(dir.path.string()));
  placeBed(foot, 0.0f, 1, ItemId::YELLOW_BED);
  run(Save{});

  ScopedRenderDistance rd{0};
  Game loaded;
  REQUIRE(loaded.load(dir.path.string()));
  loaded.world().loadChunkSync(0, 0);
  loaded.world().flushPendingEdits();
  CHECK(loaded.world().getBlockAt(glm::vec3(foot) + 0.5f) ==
        bedBlock(BedColour::Yellow, false, DoorFacing::East));
  CHECK(loaded.world().getBlockAt(glm::vec3(head()) + 0.5f) ==
        bedBlock(BedColour::Yellow, true, DoorFacing::East));
}

// ─── Sleeping ──────────────────────────────────────────────────────────

namespace {

std::vector<std::string> notices(const std::vector<Event> &evs) {
  std::vector<std::string> out;
  for (const Event &e : evs)
    if (const auto *n = std::get_if<Notice>(&e)) out.push_back(n->text);
  return out;
}

std::optional<SleepState> lastSleep(const std::vector<Event> &evs) {
  std::optional<SleepState> out;
  for (const Event &e : evs)
    if (const auto *s = std::get_if<SleepState>(&e)) out = *s;
  return out;
}

std::optional<Respawned> lastRespawned(const std::vector<Event> &evs) {
  std::optional<Respawned> out;
  for (const Event &e : evs)
    if (const auto *r = std::get_if<Respawned>(&e)) out = *r;
  return out;
}

struct SleepGame : BedGame {
  ScopedDifficulty peaceful{Difficulty::Peaceful}; // nothing turns up to wake anyone
  glm::ivec3 second = foot + glm::ivec3(0, 0, 2); // another bed, for the other player

  SleepGame() {
    placeBed(second, 0.0f, 1, ItemId::BLUE_BED);
    placeBed(foot); // red, head to the east
    pollAll(other);
  }

  PlayerState &me() { return *game.findPlayer(id); }
  PlayerState &them() {
    for (PlayerId p = 1; p < 10; ++p)
      if (p != id && game.findPlayer(p)) return *game.findPlayer(p);
    FAIL("no second player");
    return me();
  }
  void night() { run(SetTimeOfDay{0.0f}); }
  std::vector<Event> ticks(int ms) {
    for (int t = 0; t < ms; t += Game::kTickMs) game.tick();
    return pollAll(conn);
  }
  // A move with the current respawn counter (sleeping bumps it).
  void walkTo(glm::vec3 pos) {
    conn.send(MovePlayer{pos, 0.0f, 0.0f, false, false, true, false, false, false,
                         me().respawn});
    game.pump();
  }
  // The observer walks over to the second bed and gets in.
  void otherSleeps() {
    other.send(MovePlayer{{5.5f, ground + 1.0f, 8.5f}, 0.0f, 0.0f, false, false});
    game.pump();
    other.send(UseBed{second});
    game.pump();
  }
};

} // namespace

TEST_CASE_FIXTURE(SleepGame, "by day a bed sets your respawn point but you can't sleep") {
  run(SetTimeOfDay{12 * 3600.0f});
  auto evs = run(UseBed{head()}); // either half
  CHECK(me().bed == foot);
  CHECK_FALSE(me().sleeping_in);
  CHECK(notices(evs) == std::vector<std::string>{"Respawn point set. You can only sleep at night"});
  // Already your bed: just the reason.
  CHECK(notices(run(UseBed{foot})) == std::vector<std::string>{"You can only sleep at night"});
}

TEST_CASE_FIXTURE(SleepGame, "at night you lie down on the bed and stay there") {
  night();
  auto evs = run(UseBed{foot});
  CHECK(notices(evs) == std::vector<std::string>{"Respawn point set"});
  REQUIRE(me().sleeping_in == foot);
  auto r = lastRespawned(evs);
  REQUIRE(r);
  CHECK(r->position == me().position);
  CHECK(me().position.y == doctest::Approx(ground + 1 + kBedHeight));
  CHECK(me().position.x == doctest::Approx(foot.x + 1.0f)); // between the halves
  CHECK(me().yaw == 0.0f);                                   // head to the east
  auto s = lastSleep(evs);
  REQUIRE(s);
  CHECK(s->in_bed);
  CHECK(s->bed == foot);
  CHECK(s->sleepers == 1);
  CHECK(s->living == 2);
  // The other player hears how many are in bed.
  auto theirs = lastSleep(pollAll(other));
  REQUIRE(theirs);
  CHECK_FALSE(theirs->in_bed);
  CHECK(theirs->sleepers == 1);

  // Moves (even with the new counter) are ignored, and so are edits.
  glm::vec3 where = me().position;
  conn.send(MovePlayer{{9.5f, ground + 1.0f, 9.5f}, 0.0f, 0.0f, false, false, true, false,
                       false, false, r->respawn});
  game.pump();
  CHECK(me().position == where);
  CHECK(reason(run(BreakBlock{foot + glm::ivec3(0, -1, -1)})) == "break: in bed");
  CHECK(reason(run(PlaceBlock{foot + glm::ivec3(0, 1, 0)})) == "place: in bed");
}

TEST_CASE_FIXTURE(SleepGame, "you can't sleep with a monster near, in a taken bed, or out of reach") {
  night();
  {
    ScopedDifficulty normal{Difficulty::Normal};
    auto e = game.entities().spawn(EntityKind::Gloomling, glm::vec3(foot) + glm::vec3(6.5f, 0, 0.5f));
    REQUIRE(e);
    CHECK(notices(run(UseBed{foot})) ==
          std::vector<std::string>{"Respawn point set. You can't sleep, monsters are nearby!"});
    CHECK_FALSE(me().sleeping_in);
    game.entities().find(*e)->body.position = glm::vec3(foot) + glm::vec3(12.5f, 0, 0.5f);
    run(UseBed{foot});
    CHECK(me().sleeping_in == foot); // far enough now
    game.entities().remove(*e);
  }
  // Someone's in it.
  other.send(MovePlayer{{5.5f, ground + 1.0f, 3.5f}, 0.0f, 0.0f, false, false});
  game.pump();
  pollAll(other);
  other.send(UseBed{foot});
  game.pump();
  CHECK(notices(pollAll(other)) == std::vector<std::string>{"Respawn point set. This bed is taken"});
  CHECK_FALSE(them().sleeping_in);

  run(LeaveBed{});
  walkTo({5.5f, ground + 1.0f, 5.5f + 9.0f});
  CHECK(reason(run(UseBed{foot})) == "bed: out of reach");
  CHECK(reason(run(UseBed{foot + glm::ivec3(0, -1, 0)})) == "bed: that isn't a bed");
}

TEST_CASE_FIXTURE(SleepGame, "the night skips only once every living player is in bed") {
  night();
  run(UseBed{foot});
  ticks(4000);
  CHECK(me().sleeping_in); // still waiting for the other player
  CHECK(game.clock().time_of_day < 3600.0f);

  otherSleeps();
  REQUIRE(them().sleeping_in);
  ticks(1000);
  CHECK(game.clock().time_of_day < 3600.0f); // not long enough yet
  auto evs = ticks(1100);
  CHECK(game.clock().time_of_day == doctest::Approx(Game::kWakeTime).epsilon(0.001));
  CHECK_FALSE(me().sleeping_in);
  CHECK_FALSE(them().sleeping_in);
  auto s = lastSleep(evs);
  REQUIRE(s);
  CHECK_FALSE(s->in_bed);
  CHECK(s->sleepers == 0);
  // Up beside the bed, on the floor.
  auto r = lastRespawned(evs);
  REQUIRE(r);
  CHECK(r->position.y == doctest::Approx(ground + 1.0f));
  CHECK(at(glm::ivec3(glm::floor(r->position))) == BlockType::AIR);
}

TEST_CASE_FIXTURE(SleepGame, "a dead player doesn't keep everyone up") {
  night();
  run(UseBed{foot});
  them().vitals.damage(1000);
  REQUIRE(them().vitals.dead());
  ticks(2100);
  CHECK(game.clock().time_of_day == doctest::Approx(Game::kWakeTime).epsilon(0.001));
  CHECK_FALSE(me().sleeping_in);
}

TEST_CASE_FIXTURE(SleepGame, "getting up, getting hurt, or losing the bed wakes you") {
  night();
  SUBCASE("getting up") {
    run(UseBed{foot});
    auto evs = run(LeaveBed{});
    CHECK_FALSE(me().sleeping_in);
    REQUIRE(lastRespawned(evs));
    CHECK(lastRespawned(evs)->position.y == doctest::Approx(ground + 1.0f));
  }
  SUBCASE("getting hurt") {
    run(UseBed{foot});
    me().vitals.damage(2);
    ticks(Game::kTickMs);
    CHECK_FALSE(me().sleeping_in);
  }
  SUBCASE("the bed broken under you") {
    otherSleeps();
    REQUIRE(them().sleeping_in);
    REQUIRE(them().sleeping_in == second);
    me().inventory.set(me().selected_slot, {});
    mine(second);
    CHECK(at(second) == BlockType::AIR);
    ticks(Game::kTickMs);
    CHECK_FALSE(them().sleeping_in);
  }
  // Morning without the skip wakes you too.
  run(UseBed{foot});
  run(SetTimeOfDay{7 * 3600.0f});
  ticks(Game::kTickMs);
  CHECK_FALSE(me().sleeping_in);
}

TEST_CASE_FIXTURE(SleepGame, "you respawn beside your bed, or at spawn if it's gone") {
  run(UseBed{foot}); // by day: just the respawn point
  REQUIRE(me().bed == foot);
  me().vitals.damage(1000);
  auto evs = ticks(Game::kRespawnDelayMs + 100);
  auto r = lastRespawned(evs);
  REQUIRE(r);
  CHECK(glm::distance(r->position, glm::vec3(foot) + glm::vec3(1.0f, 0, 0.5f)) < 2.0f);
  CHECK(r->position.y == doctest::Approx(ground + 1.0f));

  // Break it, die again: back to the world spawn.
  walkTo({5.5f, ground + 1.0f, 8.5f});
  me().inventory.set(me().selected_slot, {});
  mine(foot);
  REQUIRE(at(foot) == BlockType::AIR);
  me().vitals.damage(1000);
  evs = ticks(Game::kRespawnDelayMs + 100);
  r = lastRespawned(evs);
  REQUIRE(r);
  CHECK(r->position == game.world().findSpawn());
  CHECK_FALSE(me().bed);
  CHECK(notices(evs) == std::vector<std::string>{"Your bed is missing"});
}

TEST_CASE_FIXTURE(SleepGame, "the respawn bed is saved, for the host and for a guest") {
  ScopedSeed seed;
  TempDir dir;
  CHECK_FALSE(game.load(dir.path.string()));
  run(UseBed{foot});
  REQUIRE(me().bed == foot);
  run(Save{});

  ScopedRenderDistance rd{0};
  Game loaded;
  REQUIRE(loaded.load(dir.path.string()));
  LocalConnection again;
  Joined j = join(loaded, again);
  CHECK(loaded.findPlayer(j.id)->bed == foot);

  // A guest's record carries theirs.
  WorldSave::GuestRecord rec;
  rec.player.bed = glm::ivec3(-3, 70, 12);
  REQUIRE(WorldSave::saveGuest(dir.path.string(), "Sam", rec));
  std::map<std::string, WorldSave::GuestRecord> guests;
  REQUIRE(WorldSave::loadGuests(dir.path.string(), guests));
  CHECK(guests.at("Sam").player.bed == glm::ivec3(-3, 70, 12));
}

// ─── Farming ───────────────────────────────────────────────────────────

namespace {
// Runs the farms for `ms`, a second at a time as tick() does.
void growFor(Game &game, int ms) {
  for (int t = 0; t < ms; t += 1000) game.growFarms(1000);
}

// A patch of grass by the player at column (5,5), with no water near it.
struct FarmGame : EditGame {
  glm::ivec3 soil{5, ground, 5};
  glm::ivec3 crop() const { return soil + glm::ivec3(0, 1, 0); }

  FarmGame() {
    for (int dz = -5; dz <= 5; ++dz)
      for (int dx = -5; dx <= 5; ++dx) {
        game.world().setBlockAt(soil + glm::ivec3(dx, 0, dz), BlockType::GRASS);
        game.world().setBlockAt(soil + glm::ivec3(dx, -1, dz), BlockType::DIRT);
        for (int dy = 1; dy <= 2; ++dy)
          game.world().setBlockAt(soil + glm::ivec3(dx, dy, dz), BlockType::AIR);
      }
    pollAll(conn);
    pollAll(other);
  }

  void holding(ItemId item, uint16_t n = 1, uint16_t wear = 0) {
    PlayerState &me = *game.findPlayer(id);
    me.inventory.set(me.selected_slot, {item, n, wear});
  }
  ItemStack held() const {
    const PlayerState &me = *game.findPlayer(id);
    return me.inventory.slot(me.selected_slot);
  }
  int have(ItemId item) const {
    int n = 0;
    for (const ItemStack &s : inventory().slots())
      if (s.id == item) n += s.count;
    return n;
  }

  // Tills, then plants `seed` on the soil.
  void sow(ItemId seed, glm::ivec3 at_soil) {
    holding(ItemId::WOOD_HOE);
    run(UseItemOn{at_soil});
    holding(seed);
    run(UseItemOn{at_soil});
  }
};
} // namespace

TEST_CASE_FIXTURE(FarmGame, "a hoe tills grass or dirt into dry farmland and wears") {
  holding(ItemId::STONE_HOE);
  auto tilled = run(UseItemOn{soil});
  CHECK(changes(tilled) == 1);
  CHECK(at(soil) == BlockType::FARMLAND_DRY);
  CHECK(changes(pollAll(other)) == 1);
  REQUIRE(cues(tilled).size() == 1u);
  CHECK(cues(tilled)[0] == SoundCue{Cue::BlockPlace, glm::vec3(soil) + 0.5f, BlockType::FARMLAND_DRY});
  CHECK(held() == ItemStack{ItemId::STONE_HOE, 1, 1});
  CHECK(game.tracksSoil(soil));

  glm::ivec3 dirt = soil + glm::ivec3(1, 0, 0);
  game.world().setBlockAt(dirt, BlockType::DIRT);
  run(UseItemOn{dirt});
  CHECK(at(dirt) == BlockType::FARMLAND_DRY);

  // Not stone, not farmland again, and not under something.
  glm::ivec3 stone = soil + glm::ivec3(-1, 0, 0);
  game.world().setBlockAt(stone, BlockType::STONE);
  auto not_stone = run(UseItemOn{stone});
  CHECK(reason(not_stone) == "till: only grass and dirt");
  CHECK(cues(not_stone).empty());
  CHECK(reason(run(UseItemOn{soil})) == "till: only grass and dirt");
  glm::ivec3 covered = soil + glm::ivec3(0, 0, -1);
  game.world().setBlockAt(covered + glm::ivec3(0, 1, 0), BlockType::COBBLESTONE);
  CHECK(reason(run(UseItemOn{covered})) == "till: something's on it");
  CHECK(at(covered) == BlockType::GRASS);

  // A worn-out hoe breaks like any tool.
  glm::ivec3 last = soil + glm::ivec3(0, 0, 1);
  holding(ItemId::WOOD_HOE, 1, static_cast<uint16_t>(usesOf(ItemId::WOOD_HOE) - 1));
  run(UseItemOn{last});
  CHECK(held().empty());

  // Nothing farming in hand.
  holding(ItemId::COAL);
  CHECK(reason(run(UseItemOn{last})) == "use: nothing to use");
  moveTo({5.5f, ground + 1.0f, 5.5f + 9.0f});
  holding(ItemId::WOOD_HOE);
  CHECK(reason(run(UseItemOn{soil + glm::ivec3(2, 0, 0)})) == "use: out of reach");
}

TEST_CASE_FIXTURE(FarmGame, "tilling grass sometimes turns up seeds; dirt never does") {
  int tills = 0;
  for (int i = 0; i < 120; ++i) {
    game.world().setBlockAt(soil, BlockType::GRASS);
    holding(ItemId::DIAMOND_HOE);
    run(UseItemOn{soil});
    ++tills;
  }
  int seeds = dropped(game, ItemId::WHEAT_SEEDS) + dropped(game, ItemId::CARROT_SEEDS);
  CHECK(seeds > 0);
  CHECK(seeds < tills / 2);

  // Creative tills but turns up nothing, and the hoe doesn't wear.
  game.setMode(GameMode::Creative);
  int before = seeds;
  for (int i = 0; i < 60; ++i) {
    game.world().setBlockAt(soil, BlockType::GRASS);
    holding(ItemId::WOOD_HOE);
    run(UseItemOn{soil});
    CHECK(held().wear == 0);
  }
  CHECK(dropped(game, ItemId::WHEAT_SEEDS) + dropped(game, ItemId::CARROT_SEEDS) == before);
}

TEST_CASE_FIXTURE(FarmGame, "seeds plant on farmland only, and are used up") {
  holding(ItemId::CARROT_SEEDS, 3);
  CHECK(reason(run(UseItemOn{soil})) == "plant: seeds go on farmland");
  holding(ItemId::WOOD_HOE);
  run(UseItemOn{soil});
  holding(ItemId::CARROT_SEEDS, 3);
  auto planted = run(UseItemOn{soil});
  CHECK(changes(planted) == 1);
  CHECK(at(crop()) == BlockType::CARROT_0);
  REQUIRE(cues(planted).size() == 1u);
  CHECK(cues(planted)[0] == SoundCue{Cue::BlockPlace, glm::vec3(crop()) + 0.5f, BlockType::CARROT_0});
  CHECK(held() == ItemStack{ItemId::CARROT_SEEDS, 2});
  CHECK(game.cropTimeLeft(crop()).has_value());
  CHECK(reason(run(UseItemOn{soil})) == "plant: something's there");
}

TEST_CASE_FIXTURE(FarmGame, "crops grow only on wet soil, sprout to ripe in about a day") {
  sow(ItemId::WHEAT_SEEDS, soil);
  REQUIRE(at(soil) == BlockType::FARMLAND_DRY);
  pollAll(conn);
  game.growFarms(kWetMs * 2);
  CHECK(cues(pollAll(conn)).empty()); // the world changing itself is quiet
  CHECK(at(crop()) == BlockType::WHEAT_0); // dry: it waits

  holding(ItemId::WATERING_CAN);
  run(UseItemOn{crop()}); // poured on the crop, it waters its soil
  CHECK(at(soil) == BlockType::FARMLAND_WET);
  // A pond by the field keeps it wet past the can's day.
  game.world().setBlockAt(soil + glm::ivec3(3, 0, 0), BlockType::WATER);
  pollAll(other);
  int seconds = 0;
  while (at(crop()) != BlockType::WHEAT_3 && seconds < 3 * (kStageMs + kStageJitterMs) / 1000) {
    game.growFarms(1000);
    ++seconds;
  }
  CHECK(at(crop()) == BlockType::WHEAT_3);
  CHECK(seconds >= 3 * (kStageMs - kStageJitterMs) / 1000);
  CHECK(changes(pollAll(other)) >= 3); // everyone saw it grow
  CHECK_FALSE(game.cropTimeLeft(crop()).has_value()); // ripe: done growing
}

TEST_CASE_FIXTURE(FarmGame, "watered soil dries after a day; soil by water never does") {
  holding(ItemId::WOOD_HOE);
  run(UseItemOn{soil});
  holding(ItemId::WATERING_CAN);
  run(UseItemOn{soil});
  CHECK(at(soil) == BlockType::FARMLAND_WET);
  game.growFarms(kWetMs - 1000);
  CHECK(at(soil) == BlockType::FARMLAND_WET);
  game.growFarms(1000);
  CHECK(at(soil) == BlockType::FARMLAND_DRY);

  // Water four blocks off keeps it wet from the start.
  glm::ivec3 pond = soil + glm::ivec3(4, 0, 0);
  game.world().setBlockAt(pond, BlockType::WATER);
  glm::ivec3 next = soil + glm::ivec3(0, 0, 1);
  holding(ItemId::WOOD_HOE);
  run(UseItemOn{next});
  CHECK(at(next) == BlockType::FARMLAND_WET);
  game.growFarms(kWetMs * 3);
  CHECK(at(next) == BlockType::FARMLAND_WET);
  CHECK(at(soil) == BlockType::FARMLAND_WET); // the pond reaches it now too
  // Take the water away and it dries.
  game.world().setBlockAt(pond, BlockType::GRASS);
  game.growFarms(1000);
  CHECK(at(next) == BlockType::FARMLAND_DRY);
}

TEST_CASE_FIXTURE(FarmGame, "the watering can wets a 3x3 patch, empties, and fills at water") {
  for (int dz = -2; dz <= 2; ++dz)
    for (int dx = -2; dx <= 2; ++dx) {
      holding(ItemId::WOOD_HOE);
      run(UseItemOn{soil + glm::ivec3(dx, 0, dz)});
    }
  holding(ItemId::WATERING_CAN);
  run(UseItemOn{soil});
  CHECK(held() == ItemStack{ItemId::WATERING_CAN, 1, 1});
  for (int dz = -2; dz <= 2; ++dz)
    for (int dx = -2; dx <= 2; ++dx) {
      CAPTURE(dx);
      CAPTURE(dz);
      bool inside = std::abs(dx) <= 1 && std::abs(dz) <= 1;
      CHECK(at(soil + glm::ivec3(dx, 0, dz)) ==
            (inside ? BlockType::FARMLAND_WET : BlockType::FARMLAND_DRY));
    }
  CHECK(reason(run(UseItemOn{soil + glm::ivec3(3, 0, 0)})) == "water: only on farmland");

  for (int i = 1; i < kCanSplashes; ++i) run(UseItemOn{soil});
  CHECK(held() == ItemStack{ItemId::WATERING_CAN, 1, kCanSplashes}); // empty, not broken
  CHECK(reason(run(UseItemOn{soil})) == "water: the can is empty");

  glm::ivec3 pond = soil + glm::ivec3(0, 0, 3);
  game.world().setBlockAt(pond, BlockType::WATER);
  run(UseItemOn{pond});
  CHECK(held() == ItemStack{ItemId::WATERING_CAN, 1, 0});

  // Creative: it never runs dry.
  game.setMode(GameMode::Creative);
  for (int i = 0; i < kCanSplashes + 2; ++i) run(UseItemOn{soil});
  CHECK(held() == ItemStack{ItemId::WATERING_CAN, 1, 0});
}

TEST_CASE_FIXTURE(FarmGame, "a bucket scoops up still water and pours it out somewhere else") {
  const glm::ivec3 pond = soil + glm::ivec3(1, 0, 0), dry = soil + glm::ivec3(-3, 1, 0);
  game.world().setBlockAt(pond, BlockType::WATER);
  holding(ItemId::BUCKET);
  CHECK(cues(run(UseItemOn{pond})) == std::vector<SoundCue>{{Cue::Splash, glm::vec3(pond) + 0.5f}});
  CHECK(at(pond) == BlockType::AIR);
  CHECK(held() == ItemStack{ItemId::WATER_BUCKET, 1});

  CHECK(reason(run(UseItemOn{soil})) == "bucket: no room for water");
  CHECK(held().id == ItemId::WATER_BUCKET); // still full
  run(UseItemOn{dry});
  CHECK(at(dry) == BlockType::WATER);
  CHECK(held() == ItemStack{ItemId::BUCKET, 1});
  for (int i = 0; i < 40; ++i) game.tick();
  CHECK(isFlowingWater(at(dry + glm::ivec3(1, 0, 0)))); // it runs out over the ground
  CHECK(reason(run(UseItemOn{dry + glm::ivec3(1, 0, 0)})) == "bucket: only still water fills it");

  // Scooped up again, what ran out dries up.
  run(UseItemOn{dry});
  for (int i = 0; i < 200; ++i) game.tick();
  CHECK(at(dry) == BlockType::AIR);
  CHECK(at(dry + glm::ivec3(1, 0, 0)) == BlockType::AIR);
}

TEST_CASE_FIXTURE(FarmGame, "two buckets of water make a pool that never runs out") {
  for (int dx : {0, 1, 2}) game.world().setBlockAt(soil + glm::ivec3(dx, 0, 0), BlockType::WATER);
  const glm::ivec3 middle = soil + glm::ivec3(1, 0, 0);
  holding(ItemId::BUCKET, 3);
  run(UseItemOn{middle});
  CHECK(at(middle) == BlockType::WATER); // filled from both sides
  CHECK(held() == ItemStack{ItemId::BUCKET, 2});
  CHECK(have(ItemId::WATER_BUCKET) == 1);
}

TEST_CASE_FIXTURE(FarmGame, "a poured bucket replaces tall grass, hardens lava, and lasts in creative") {
  const glm::ivec3 grass = soil + glm::ivec3(0, 1, 0), lava = soil + glm::ivec3(1, 0, 0);
  game.world().setBlockAt(grass, BlockType::TALL_GRASS);
  game.world().setBlockAt(lava, BlockType::LAVA);
  game.setMode(GameMode::Creative);
  holding(ItemId::WATER_BUCKET);
  run(UseItemOn{grass});
  CHECK(at(grass) == BlockType::WATER);
  CHECK(held() == ItemStack{ItemId::WATER_BUCKET, 1});
  for (int i = 0; i < 60; ++i) game.tick();
  CHECK(at(lava) == BlockType::OBSIDIAN);
}

TEST_CASE_FIXTURE(FarmGame, "a ripe crop gives its harvest, an unripe one its seed back") {
  sow(ItemId::STRAWBERRY_SEEDS, soil);
  wield(ItemId::NONE);
  mine(crop());
  CHECK(at(crop()) == BlockType::AIR);
  CHECK(have(ItemId::STRAWBERRY_SEEDS) == 1);
  CHECK_FALSE(game.cropTimeLeft(crop()).has_value());

  holding(ItemId::STRAWBERRY_SEEDS);
  run(UseItemOn{soil});
  game.world().setBlockAt(soil + glm::ivec3(3, 0, 0), BlockType::WATER);
  growFor(game, 3 * (kStageMs + kStageJitterMs));
  REQUIRE(at(crop()) == BlockType::STRAWBERRY_3);
  wield(ItemId::DIAMOND_SWORD);
  mine(crop());
  CHECK(have(ItemId::STRAWBERRY) >= 2);
  CHECK(have(ItemId::STRAWBERRY_SEEDS) == 1); // the one planted comes back
  CHECK(held().wear == 0); // picking doesn't wear what's in hand
  CHECK(at(soil) == BlockType::FARMLAND_WET); // the soil stays
}

TEST_CASE_FIXTURE(FarmGame, "a crop pops off as its seed when its soil goes or is packed down") {
  sow(ItemId::WHEAT_SEEDS, soil);
  wield(ItemId::WOOD_SHOVEL);
  mine(soil);
  CHECK(at(crop()) == BlockType::AIR);
  CHECK(dropped(game, ItemId::WHEAT_SEEDS) == 1);
  CHECK(have(itemForBlock(BlockType::DIRT)) == 1); // farmland digs up as dirt
  CHECK_FALSE(game.tracksSoil(soil));

  // A block put on farmland packs it back into dirt.
  glm::ivec3 next = soil + glm::ivec3(1, 0, 0);
  holding(ItemId::WOOD_HOE);
  run(UseItemOn{next});
  place(next + glm::ivec3(0, 1, 0), BlockType::COBBLESTONE);
  CHECK(at(next) == BlockType::DIRT);
  CHECK_FALSE(game.tracksSoil(next));
}

TEST_CASE_FIXTURE(FarmGame, "farms are saved and keep growing where nobody is") {
  ScopedSeed seed;
  TempDir dir;
  CHECK_FALSE(game.load(dir.path.string()));
  sow(ItemId::CARROT_SEEDS, soil);
  holding(ItemId::WATERING_CAN);
  run(UseItemOn{soil});
  game.growFarms(1000);
  const int left = *game.cropTimeLeft(crop());
  run(Save{});

  ScopedRenderDistance rd2{0};
  Game loaded;
  REQUIRE(loaded.load(dir.path.string()));
  CHECK(loaded.world().getChunkCount() == 0); // nobody here: nothing loaded
  CHECK(loaded.cropTimeLeft(crop()) == left);
  CHECK(loaded.tracksSoil(soil));
  // It grows unloaded while the soil is still wet from the can, then the
  // soil dries out and it waits, a stage or two along.
  growFor(loaded, 2 * kWetMs);
  CHECK(loaded.cropTimeLeft(crop()).has_value());
  loaded.world().loadChunkSync(0, 0);
  loaded.world().flushPendingEdits();
  BlockType grown = loaded.world().getBlockAt(glm::vec3(crop()) + 0.5f);
  CHECK(isCrop(grown));
  CHECK(cropStage(grown) >= 2);
  CHECK(loaded.world().getBlockAt(glm::vec3(soil) + 0.5f) == BlockType::FARMLAND_DRY);
}

TEST_CASE("farms.dat round-trips crops and soil") {
  TempDir dir;
  WorldSave::Farms farms;
  farms.crops = {{{1, 70, -2}, 12345}, {{-8, 64, 3}, 1}};
  farms.soil = {{{1, 69, -2}, 600000, false}, {{4, 69, 4}, 0, true}};
  REQUIRE(WorldSave::saveFarms(dir.path.string(), farms));
  WorldSave::Farms back;
  REQUIRE(WorldSave::loadFarms(dir.path.string(), back));
  REQUIRE(back.crops.size() == 2);
  CHECK(back.crops[0].pos == glm::ivec3(1, 70, -2));
  CHECK(back.crops[0].left_ms == 12345);
  REQUIRE(back.soil.size() == 2);
  CHECK(back.soil[0].wet_ms == 600000);
  CHECK_FALSE(back.soil[0].by_water);
  CHECK(back.soil[1].by_water);
  CHECK_FALSE(WorldSave::loadFarms((dir.path / "nope").string(), back));
}

// ─── Chat ──────────────────────────────────────────────────────────────

namespace {

uint16_t sevenFortyTwo() { return 19 * 60 + 42; }

std::vector<ChatMessage> chats(const std::vector<Event> &evs) {
  std::vector<ChatMessage> out;
  for (const Event &e : evs)
    if (const auto *c = std::get_if<ChatMessage>(&e)) out.push_back(*c);
  return out;
}

std::vector<std::string> chatTexts(const std::vector<Event> &evs) {
  std::vector<std::string> out;
  for (const ChatMessage &c : chats(evs)) out.push_back(c.text);
  return out;
}

struct ChatGame : VitalsGame {
  ChatGame() {
    game.chat_minute = sevenFortyTwo;
    pollAll(conn);
    pollAll(other);
  }
  // Each message a second apart, clear of the spam limit.
  std::vector<Event> say(std::string text) {
    auto evs = send(Chat{std::move(text)});
    game.advance(1.0f);
    auto more = pollAll(conn);
    evs.insert(evs.end(), more.begin(), more.end());
    return evs;
  }
};

} // namespace

TEST_CASE_FIXTURE(ChatGame, "a chat message reaches everyone, sender included") {
  auto mine = chats(send(Chat{"  come to my house\n"}));
  REQUIRE(mine.size() == 1);
  CHECK(mine[0] == ChatMessage{sevenFortyTwo(), id, me().name, "come to my house", false});
  auto theirs = chats(pollAll(other));
  REQUIRE(theirs.size() == 1);
  CHECK(theirs[0] == mine[0]);
  CHECK(game.chatHistory().back() == mine[0]);
}

TEST_CASE_FIXTURE(ChatGame, "empty messages aren't sent, long ones are cut") {
  CHECK(chats(send(Chat{"   "})).empty());
  auto long_one = chats(send(Chat{std::string(300, 'z')}));
  REQUIRE(long_one.size() == 1);
  CHECK(long_one[0].text.size() == kMaxChatChars);
}

TEST_CASE_FIXTURE(ChatGame, "more than 5 messages in 5 seconds is too fast") {
  for (int i = 0; i < 5; ++i) CHECK(chats(send(Chat{"hi " + std::to_string(i)})).size() == 1);
  auto evs = send(Chat{"hi 5"});
  CHECK(chats(evs).empty());
  CHECK(notices(evs) == std::vector<std::string>{"Slow down!"});
  CHECK(chats(pollAll(other)).size() == 5);
}

TEST_CASE_FIXTURE(ChatGame, "saying the same thing twice in a row is dropped quietly") {
  CHECK(chats(send(Chat{"ZOMBIES"})).size() == 1);
  auto evs = send(Chat{"ZOMBIES"});
  CHECK(chats(evs).empty());
  CHECK(notices(evs).empty());
}

TEST_CASE_FIXTURE(ChatGame, "joining and leaving is news, and newcomers get the backlog") {
  for (int i = 0; i < 25; ++i) say("line " + std::to_string(i));
  pollAll(other);

  LocalConnection late;
  game.addClient(late);
  late.send(Join{"Sam"});
  game.pump();
  auto got = chats(pollAll(late));
  REQUIRE(got.size() == kChatOnJoin + 1);
  for (size_t i = 0; i < kChatOnJoin; ++i) CHECK(got[i].history);
  CHECK(got[kChatOnJoin - 1].text == "line 24");
  CHECK(got.back() == ChatMessage{sevenFortyTwo(), 0, "", "Sam joined the game", false});
  CHECK(chatTexts(pollAll(conn)) == std::vector<std::string>{"Sam joined the game"});

  game.removeClient(late);
  CHECK(chatTexts(pollAll(conn)) == std::vector<std::string>{"Sam left the game"});
}

TEST_CASE_FIXTURE(ChatGame, "the host keeps the last 50 lines") {
  for (int i = 0; i < 60; ++i) say("line " + std::to_string(i));
  REQUIRE(game.chatHistory().size() == kChatHistory);
  CHECK(game.chatHistory().back().text == "line 59");
}

TEST_CASE_FIXTURE(ChatGame, "a deadly fall is told once") {
  fall(40.0f);
  REQUIRE(me().vitals.dead());
  auto evs = advance(0.1f);
  CHECK(chatTexts(evs) == std::vector<std::string>{me().name + " fell too far"});
  CHECK(chatTexts(advance(1.0f)).empty());
  CHECK(chatTexts(pollAll(other)) == std::vector<std::string>{me().name + " fell too far"});
}

TEST_CASE_FIXTURE(ChatGame, "running out of breath is drowning") {
  MovePlayer under = at({0.5f, 100.0f, 0.5f}, false);
  under.in_water = under.eyes_underwater = true;
  std::vector<std::string> told;
  for (int s = 0; s < 40 && !me().vitals.dead(); ++s) {
    send(under);
    auto t = chatTexts(advance(1.0f));
    told.insert(told.end(), t.begin(), t.end());
  }
  REQUIRE(me().vitals.dead());
  auto t = chatTexts(advance(0.1f));
  told.insert(told.end(), t.begin(), t.end());
  CHECK(told == std::vector<std::string>{me().name + " drowned"});
}

namespace {
// EnemyGame, with a Grizzly Bear right beside the player in place of the Grumble.
struct BearGame : EnemyGame {
  BearGame() {
    game.entities().remove(enemy);
    enemy = spawnEnemy(EntityKind::GrizzlyBear);
    run(SetTimeOfDay{kNoonSeconds});
    pollAll(conn);
  }
};
} // namespace

TEST_CASE_FIXTURE(BearGame, "a bear beside you mauls you, harder than a Grumble") {
  tick();
  CHECK(health() == kFull - Vitals::kHpScale * entityType(EntityKind::GrizzlyBear).aggressive->damage);
  CHECK(game.findPlayer(id)->hurt_by == "was mauled by a Grizzly Bear");
  CHECK(foe()); // not an enemy: daylight and Peaceful leave it be
}

TEST_CASE_FIXTURE(BearGame, "berries calm a bear: no mauling, and no gift") {
  wield(ItemId::BERRIES);
  CHECK(reason(run(InteractEntity{enemy})) == "");
  CHECK(foe()->calm_ms == Game::kCalmMs);
  for (int i = 0; i < 40; ++i) tick();
  CHECK(health() == kFull);
  int dropped = 0;
  for (const auto &[eid, e] : game.entities().all()) dropped += e.kind == EntityKind::DroppedItem;
  CHECK(dropped == 0);
}

TEST_CASE_FIXTURE(BearGame, "a hit bear gets angry, not scared, and a calm one is angered again") {
  foe()->calm_ms = Game::kCalmMs;
  CHECK(reason(run(AttackEntity{enemy})) == "");
  CHECK(foe()->angry_ms == Game::kAngryMs);
  CHECK(foe()->calm_ms == 0);
  CHECK(foe()->flee_ms == 0);
}

TEST_CASE_FIXTURE(BearGame, "on Peaceful a bear stays, but never hurts") {
  g_settings.difficulty = Difficulty::Peaceful;
  for (int i = 0; i < 40; ++i) tick();
  CHECK(health() == kFull);
  REQUIRE(foe());
  CHECK_FALSE(foe()->attacking);
}

TEST_CASE_FIXTURE(EnemyGame, "being beaten by an enemy is told with its name") {
  pollAll(conn);
  std::vector<std::string> told;
  for (int i = 0; i < 400 && !game.findPlayer(id)->vitals.dead(); ++i) {
    auto t = chatTexts(tick());
    told.insert(told.end(), t.begin(), t.end());
  }
  REQUIRE(game.findPlayer(id)->vitals.dead());
  auto t = chatTexts(tick());
  told.insert(told.end(), t.begin(), t.end());
  CHECK(told == std::vector<std::string>{game.findPlayer(id)->name + " was beaten by a Cave Grumble"});
}

TEST_CASE_FIXTURE(SleepGame, "getting into bed is news, with how many are sleeping") {
  game.chat_minute = sevenFortyTwo;
  night();
  pollAll(other);
  auto evs = run(UseBed{foot});
  CHECK(chatTexts(evs) == std::vector<std::string>{me().name + " is sleeping (1 of 2)"});
  pollAll(conn);
  otherSleeps();
  CHECK(chatTexts(pollAll(conn)) == std::vector<std::string>{them().name + " is sleeping (2 of 2)"});
}

// ─── Map ───────────────────────────────────────────────────────────────

namespace {

std::optional<Waypoints> lastWaypoints(const std::vector<Event> &evs) {
  std::optional<Waypoints> out;
  for (const Event &e : evs)
    if (const auto *w = std::get_if<Waypoints>(&e)) out = *w;
  return out;
}

// EditGame's player stands at (5.5, ground + 1, 8.5).
struct PinGame : EditGame {
  glm::ivec3 feet() const { return {5, ground + 1, 8}; }
  std::vector<Event> pinAt(glm::vec3 pos) {
    moveTo(pos);
    pollAll(conn);
    return run(TogglePin{});
  }
};

} // namespace

TEST_CASE_FIXTURE(SmallGame, "joining sends the map's home: the world spawn, with no bed") {
  LocalConnection conn;
  game.addClient(conn);
  conn.send(Join{});
  game.pump();
  auto wp = lastWaypoints(pollAll(conn));
  REQUIRE(wp);
  CHECK(wp->home == glm::ivec3(glm::floor(game.world().findSpawn())));
  CHECK(wp->pins.empty());
  // Nothing changed: nothing more is sent.
  game.tick();
  CHECK_FALSE(lastWaypoints(pollAll(conn)));
}

TEST_CASE_FIXTURE(PinGame, "P drops a pin at your feet, and P beside it picks it up") {
  pollAll(conn);
  auto evs = run(TogglePin{});
  CHECK(notices(evs) == std::vector<std::string>{"Pin dropped"});
  REQUIRE(lastWaypoints(evs));
  CHECK(lastWaypoints(evs)->pins == std::vector<Pin>{{feet(), 0}});
  CHECK(game.findPlayer(id)->pins.size() == 1);

  // Two blocks off is close enough.
  evs = pinAt({7.5f, ground + 1.0f, 9.5f});
  CHECK(notices(evs) == std::vector<std::string>{"Pin picked up"});
  REQUIRE(lastWaypoints(evs));
  CHECK(lastWaypoints(evs)->pins.empty());
}

TEST_CASE_FIXTURE(PinGame, "a pin far enough away is a new pin, in the next free colour") {
  run(TogglePin{});
  // Straight below, deeper than reach: a cave under the first pin.
  auto evs = pinAt({5.5f, ground - 4.0f, 8.5f});
  CHECK(notices(evs) == std::vector<std::string>{"Pin dropped"});
  evs = pinAt({40.5f, ground + 1.0f, 8.5f});
  REQUIRE(lastWaypoints(evs));
  CHECK(lastWaypoints(evs)->pins ==
        std::vector<Pin>{{feet(), 0}, {{5, ground - 4, 8}, 1}, {{40, ground + 1, 8}, 2}});

  // Picking up the first frees red; the next pin takes it, and the others keep theirs.
  pinAt({5.5f, ground + 1.0f, 8.5f});
  evs = pinAt({-30.5f, ground + 1.0f, 8.5f});
  CHECK(lastWaypoints(evs)->pins == std::vector<Pin>{{{5, ground - 4, 8}, 1},
                                                    {{40, ground + 1, 8}, 2},
                                                    {{-31, ground + 1, 8}, 0}});
}

TEST_CASE_FIXTURE(PinGame, "there are only so many pins") {
  for (int i = 0; i < kMaxPins; ++i) pinAt({5.5f + 10.0f * i, ground + 1.0f, 8.5f});
  auto evs = pinAt({5.5f + 10.0f * kMaxPins, ground + 1.0f, 8.5f});
  CHECK(notices(evs) == std::vector<std::string>{"All your pins are out. Pick one up first"});
  CHECK_FALSE(lastWaypoints(evs));
  CHECK(game.findPlayer(id)->pins.size() == kMaxPins);
}

TEST_CASE_FIXTURE(PinGame, "the dead can't drop pins") {
  game.findPlayer(id)->vitals.damage(1000);
  pollAll(conn);
  CHECK(reason(run(TogglePin{})) == "pin: dead");
  CHECK(game.findPlayer(id)->pins.empty());
}

TEST_CASE_FIXTURE(PinGame, "pins are each player's own") {
  run(TogglePin{});
  pollAll(other);
  other.send(MovePlayer{{5.5f, ground + 1.0f, 8.5f}, 0.0f, 0.0f, false, false});
  other.send(TogglePin{});
  game.pump();
  auto wp = lastWaypoints(pollAll(other));
  REQUIRE(wp);
  CHECK(wp->pins == std::vector<Pin>{{feet(), 0}}); // a new pin, not picking up ours
  CHECK(game.findPlayer(id)->pins.size() == 1);
  // Ours is still on their map, and theirs on ours.
  REQUIRE(wp->others.size() == 1);
  CHECK(wp->others[0] == SharedPin{id, {feet(), 0}});
  wp = lastWaypoints(pollAll(conn));
  REQUIRE(wp);
  CHECK(wp->pins == std::vector<Pin>{{feet(), 0}});
  REQUIRE(wp->others.size() == 1);
  CHECK(wp->others[0].owner != id);
  CHECK(wp->others[0].pin == Pin{feet(), 0});
}

TEST_CASE_FIXTURE(PinGame, "everyone's map shows the pins you drop and pick up") {
  pollAll(other);
  run(TogglePin{});
  pinAt({40.5f, ground + 1.0f, 8.5f});
  auto wp = lastWaypoints(pollAll(other));
  REQUIRE(wp);
  CHECK(wp->pins.empty());
  CHECK(wp->others ==
        std::vector<SharedPin>{{id, {feet(), 0}}, {id, {{40, ground + 1, 8}, 1}}});

  pinAt({5.5f, ground + 1.0f, 8.5f}); // picked up
  wp = lastWaypoints(pollAll(other));
  REQUIRE(wp);
  CHECK(wp->others == std::vector<SharedPin>{{id, {{40, ground + 1, 8}, 1}}});
}

namespace {
std::optional<MapPlayers> lastMapPlayers(const std::vector<Event> &evs) {
  std::optional<MapPlayers> out;
  for (const Event &e : evs)
    if (const auto *m = std::get_if<MapPlayers>(&e)) out = *m;
  return out;
}
} // namespace

TEST_CASE_FIXTURE(EditGame, "each second, the map hears where the other players are, however far") {
  for (int i = 0; i < Game::kTimeSyncTicks; ++i) game.tick();
  auto marks = lastMapPlayers(pollAll(conn));
  REQUIRE(marks);
  REQUIRE(marks->players.size() == 1);
  const MapPlayer them = marks->players[0];
  CHECK(them.id != id);
  const PlayerState *ps = game.findPlayer(them.id);
  REQUIRE(ps);
  CHECK(them.name == ps->name);
  CHECK(them.position == ps->position);

  // Way out of view range: still on the map.
  other.send(MovePlayer{{2000.5f, ground + 1.0f, 8.5f}, 0.0f, 0.0f, true, false});
  game.pump();
  for (int i = 0; i < Game::kTimeSyncTicks; ++i) game.tick();
  marks = lastMapPlayers(pollAll(conn));
  REQUIRE(marks);
  REQUIRE(marks->players.size() == 1);
  CHECK(marks->players[0].position.x == doctest::Approx(game.findPlayer(them.id)->position.x));

  // The dead aren't shown; an empty list says so once, then nothing.
  game.findPlayer(them.id)->vitals.damage(1000);
  for (int i = 0; i < Game::kTimeSyncTicks; ++i) game.tick();
  marks = lastMapPlayers(pollAll(conn));
  REQUIRE(marks);
  CHECK(marks->players.empty());
  for (int i = 0; i < Game::kTimeSyncTicks; ++i) game.tick();
  CHECK_FALSE(lastMapPlayers(pollAll(conn)));
}

TEST_CASE_FIXTURE(SmallGame, "alone, the map hears of no one") {
  LocalConnection conn;
  join(game, conn);
  for (int i = 0; i < 3 * Game::kTimeSyncTicks; ++i) game.tick();
  CHECK_FALSE(lastMapPlayers(pollAll(conn)));
}

TEST_CASE_FIXTURE(BedGame, "home on the map is your bed while it stands") {
  const glm::ivec3 spawn(glm::floor(game.world().findSpawn()));
  placeBed(foot);
  run(SetTimeOfDay{12 * 3600.0f});
  auto evs = run(UseBed{foot});
  REQUIRE(lastWaypoints(evs));
  CHECK(lastWaypoints(evs)->home == foot);

  game.world().setBlockAt(foot, BlockType::AIR);
  game.world().setBlockAt(head(), BlockType::AIR);
  game.tick();
  evs = pollAll(conn);
  REQUIRE(lastWaypoints(evs));
  CHECK(lastWaypoints(evs)->home == spawn);
}

TEST_CASE_FIXTURE(PinGame, "the host's pins are saved") {
  ScopedSeed seed;
  TempDir dir;
  CHECK_FALSE(game.load(dir.path.string()));
  run(TogglePin{});
  pinAt({40.5f, ground + 1.0f, 8.5f});
  run(Save{});

  Game loaded;
  REQUIRE(loaded.load(dir.path.string()));
  LocalConnection again;
  loaded.addClient(again);
  again.send(Join{});
  loaded.pump();
  auto wp = lastWaypoints(pollAll(again));
  REQUIRE(wp);
  CHECK(wp->pins == std::vector<Pin>{{feet(), 0}, {{40, ground + 1, 8}, 1}});
}

namespace {
std::optional<PlayerLook> lookInSnapshot(const std::vector<Event> &evs, PlayerId who) {
  std::optional<PlayerLook> out;
  for (const Event &e : evs)
    if (const auto *snap = std::get_if<EntitySnapshot>(&e))
      for (const PlayerView &p : snap->players)
        if (p.id == who) out = p.look;
  return out;
}
std::optional<PlayerLook> lookOnMap(const std::vector<Event> &evs, PlayerId who) {
  std::optional<PlayerLook> out;
  for (const Event &e : evs)
    if (const auto *marks = std::get_if<MapPlayers>(&e))
      for (const MapPlayer &p : marks->players)
        if (p.id == who) out = p.look;
  return out;
}
struct LookGame : SmallGame {
  LocalConnection a, b;
  PlayerId id_a = 0;
  const PlayerLook chosen{kFigureGirl, 2, 3, 4, 5};
  LookGame() {
    game.addClient(a);
    a.send(Join{"Sam", chosen});
    game.pump();
    for (const Event &e : pollAll(a))
      if (const auto *j = std::get_if<Joined>(&e)) id_a = j->id;
    REQUIRE(id_a != 0);
    game.addClient(b);
    b.send(Join{"Pat"});
    game.pump();
    pollAll(b);
  }
};
} // namespace

TEST_CASE_FIXTURE(LookGame, "the other players see the look a player joined with") {
  for (int i = 0; i < Game::kTimeSyncTicks; ++i) game.tick();
  auto events = pollAll(b);
  CHECK(lookInSnapshot(events, id_a) == chosen);
  CHECK(lookOnMap(events, id_a) == chosen);
}

TEST_CASE_FIXTURE(LookGame, "a look changed during the game reaches the others") {
  const PlayerLook changed{0, 7, 1, 2, 3};
  a.send(SetLook{changed});
  game.pump();
  for (int i = 0; i < Game::kTimeSyncTicks; ++i) game.tick();
  auto events = pollAll(b);
  CHECK(lookInSnapshot(events, id_a) == changed);
  CHECK(lookOnMap(events, id_a) == changed);
}

TEST_CASE_FIXTURE(LookGame, "bad look values are cleaned up by the Game") {
  a.send(SetLook{PlayerLook{99, 99, 99, 99, 99}});
  game.pump();
  CHECK(game.findPlayer(id_a)->look == PlayerLook{});

  LocalConnection c;
  game.addClient(c);
  c.send(Join{"Cy", PlayerLook{99, 99, 99, 99, 99}});
  game.pump();
  PlayerId id_c = 0;
  for (const Event &e : pollAll(c))
    if (const auto *j = std::get_if<Joined>(&e)) id_c = j->id;
  REQUIRE(id_c != 0);
  CHECK(game.findPlayer(id_c)->look == PlayerLook{});
}

// ─── The sound pass ────────────────────────────────────────────────────

namespace {
std::vector<Cue> cueKinds(const std::vector<Event> &evs) {
  std::vector<Cue> out;
  for (const SoundCue &c : cues(evs)) out.push_back(c.cue);
  return out;
}
} // namespace

TEST_CASE_FIXTURE(FightGame, "a hit sounds: a punch, a sword's slash, a thump for the last one") {
  pollAll(other);
  auto hit = cues(run(AttackEntity{target}));
  REQUIRE(hit.size() == 1u);
  CHECK(hit[0].cue == Cue::Punch);
  CHECK(glm::distance(hit[0].position, creature()->body.position) < 1.0f);
  CHECK(cueKinds(pollAll(other)) == std::vector<Cue>{Cue::Punch}); // everyone near hears it

  CHECK(cues(run(AttackEntity{target})).empty()); // too soon: silent
  wait(0.4f);
  wield(ItemId::IRON_SWORD);
  CHECK(cueKinds(run(AttackEntity{target})) == std::vector<Cue>{Cue::Slash});

  wait(0.4f);
  creature()->health = 1;
  CHECK(cueKinds(run(AttackEntity{target})) == std::vector<Cue>{Cue::KnockOut});
  CHECK_FALSE(creature());
}

TEST_CASE_FIXTURE(FightGame, "a hit out of reach is silent") {
  creature()->body.position = spot + glm::vec3(0, 0, -8);
  auto evs = run(AttackEntity{target});
  CHECK(reason(evs) == "attack: out of reach");
  CHECK(cues(evs).empty());
}

TEST_CASE_FIXTURE(EnemyGame, "an enemy's hit thumps, for everyone near") {
  pollAll(other);
  auto heard = cues(tick());
  REQUIRE(heard.size() == 1u);
  CHECK(heard[0].cue == Cue::Hurt);
  CHECK(glm::distance(heard[0].position, game.findPlayer(id)->position) < 1.5f);
  CHECK(cueKinds(pollAll(other)) == std::vector<Cue>{Cue::Hurt});
}

TEST_CASE_FIXTURE(EditGame, "picking up ticks once, jingles for gems, and only for you") {
  const glm::vec3 centre = game.findPlayer(id)->position + glm::vec3(0, 0.9f, 0);
  auto lay = [&](ItemStack stack) {
    auto e = game.entities().spawn(EntityKind::DroppedItem, centre);
    REQUIRE(e);
    game.entities().find(*e)->item = stack;
    game.entities().find(*e)->pickup_delay_ms = 0;
  };
  pollAll(other);
  lay({ItemId::COAL, 2});
  lay({ItemId::STICKS, 3});
  lay({ItemId::BERRIES, 1});
  game.advance(0.05f);
  CHECK(cueKinds(pollAll(conn)) == std::vector<Cue>{Cue::Pickup}); // three stacks, one tick
  CHECK(cues(pollAll(other)).empty());

  lay({ItemId::COAL, 1});
  lay({ItemId::DIAMOND, 1});
  game.advance(0.05f);
  CHECK(cueKinds(pollAll(conn)) == std::vector<Cue>{Cue::PickupShiny});

  // No room: nothing comes in, and nothing sounds.
  run(GiveItem{itemForBlock(BlockType::SAND), 64 * kInventorySlots});
  lay({ItemId::RUBY, 1});
  game.advance(0.05f);
  CHECK(cues(pollAll(conn)).empty());
}

TEST_CASE_FIXTURE(EditGame, "throwing something sounds for everyone; an empty hand doesn't") {
  pollAll(other);
  run(SelectSlot{0}); // glowstone
  CHECK(cueKinds(run(DropItem{false})) == std::vector<Cue>{Cue::Drop});
  CHECK(cueKinds(pollAll(other)) == std::vector<Cue>{Cue::Drop});
  run(DropItem{true});
  auto empty = run(DropItem{false});
  CHECK(reason(empty) == "drop: nothing held");
  CHECK(cues(empty).empty());
}

TEST_CASE_FIXTURE(EditGame, "eating crunches; refused eating doesn't") {
  run(GiveItem{ItemId::SWEET_PETALS, 4});
  for (int i = 0; i < kHotbarSlots; ++i)
    if (inventory().slot(i).id == ItemId::SWEET_PETALS) run(SelectSlot{i});
  pollAll(other);
  CHECK(cueKinds(run(EatItem{})) == std::vector<Cue>{Cue::Eat});
  CHECK(cueKinds(pollAll(other)) == std::vector<Cue>{Cue::Eat});
  run(EatItem{});
  run(EatItem{});
  auto full = run(EatItem{});
  CHECK(rejected(full));
  CHECK(cues(full).empty());
}

TEST_CASE_FIXTURE(EditGame, "crafting knocks once, only for the crafter") {
  run(GiveItem{itemForBlock(BlockType::OAK_LOG), 3});
  pollAll(other);
  CHECK(cueKinds(run(Craft{kOakPlanksRecipe, true})) == std::vector<Cue>{Cue::Craft});
  CHECK(cues(pollAll(other)).empty());
  auto none = run(Craft{kOakPlanksRecipe, false});
  CHECK(reason(none) == "craft: missing ingredients");
  CHECK(cues(none).empty());
}

TEST_CASE_FIXTURE(EditGame, "a tool breaking snaps, for everyone near") {
  PlayerState &me = *game.findPlayer(id);
  glm::ivec3 rock{5, ground + 1, 5};
  game.world().setBlockAt(rock, BlockType::STONE);
  wield(ItemId::WOOD_PICKAXE);
  me.inventory.set(me.selected_slot, {ItemId::WOOD_PICKAXE, 1, 59}); // one use left
  pollAll(other);
  auto kinds = cueKinds(mine(rock));
  CHECK(std::count(kinds.begin(), kinds.end(), Cue::ToolSnap) == 1);
  auto theirs = cueKinds(pollAll(other));
  CHECK(std::count(theirs.begin(), theirs.end(), Cue::ToolSnap) == 1);
}

// ─── Levels: HP and SP ─────────────────────────────────────────────────

TEST_CASE_FIXTURE(EditGame, "levelling up restores full HP and SP, and tells the client") {
  PlayerState &me = *game.findPlayer(id);
  me.vitals.damage(30);
  me.xp = xpCost(0) - kXpNewCraft;
  me.inventory.set(0, {itemForBlock(BlockType::OAK_LOG), 1});
  me.seen.set(static_cast<size_t>(itemForBlock(BlockType::OAK_LOG)));
  run(Craft{0, false});
  REQUIRE(levelFor(me.xp) == 1);
  CHECK(me.vitals.health() == Vitals::maxFor(1));
  CHECK(me.vitals.stamina() == Vitals::maxFor(1));
  game.advance(Game::kTickSeconds);
  REQUIRE(me.vitals_sent);
  CHECK(me.vitals_sent->max_health == Vitals::maxFor(1));
  CHECK(me.vitals_sent->max_stamina == Vitals::maxFor(1));
}

TEST_CASE_FIXTURE(SavedParty, "a guest comes back with the HP they left with, at their level") {
  PlayerId id = joinedId(joinGuest("Bea"));
  PlayerState &bea = *game.findPlayer(id);
  bea.xp = xpCost(0);
  bea.vitals.levelUp(1);
  bea.vitals.damage(23);
  game.removeClient(guest());
  id = joinedId(joinGuest("Bea"));
  CHECK(game.findPlayer(id)->vitals.maxHealth() == Vitals::maxFor(1));
  CHECK(game.findPlayer(id)->vitals.health() == Vitals::maxFor(1) - 23);
  CHECK(game.findPlayer(id)->vitals.stamina() == Vitals::maxFor(1));
}

TEST_CASE_FIXTURE(SavedParty, "a guest who left dead respawns after rejoining") {
  PlayerId id = joinedId(joinGuest("Bea"));
  game.findPlayer(id)->vitals.damage(1000);
  game.removeClient(guest());
  id = joinedId(joinGuest("Bea"));
  CHECK(game.findPlayer(id)->vitals.dead());
  game.advance(Game::kRespawnDelayMs / 1000.0f - Game::kTickSeconds);
  CHECK(game.findPlayer(id)->vitals.dead());
  game.advance(2 * Game::kTickSeconds);
  CHECK(game.findPlayer(id)->vitals.health() == Vitals::maxFor(0));
}

TEST_CASE("the host's HP survives a reload; progress from before HP loads full") {
  ScopedSeed seed;
  ScopedRenderDistance rd{0};
  TempDir dir;
  const auto progress = dir.path / "progress.dat";
  {
    Game game;
    game.load(dir.path.string());
    LocalConnection conn;
    PlayerState &me = *game.findPlayer(join(game, conn).id);
    me.xp = xpCost(0);
    me.vitals.levelUp(1);
    me.vitals.damage(23);
    REQUIRE(game.save());
  }
  const auto rejoin = [&](int health) {
    Game game;
    REQUIRE(game.load(dir.path.string()));
    LocalConnection conn;
    const PlayerState &me = *game.findPlayer(join(game, conn).id);
    CHECK(me.xp == xpCost(0));
    CHECK(me.vitals.maxHealth() == Vitals::maxFor(1));
    CHECK(me.vitals.health() == health);
  };
  rejoin(Vitals::maxFor(1) - 23);
  // Stage 1 wrote no HP: the last 10 bytes (HP, zones, feats and coins).
  std::filesystem::resize_file(progress, std::filesystem::file_size(progress) - 10);
  rejoin(Vitals::maxFor(1));
}

// ─── Levels: mining and fighting ───────────────────────────────────────

TEST_CASE_FIXTURE(EditGame, "a break is accepted at the time the player's level needs") {
  const glm::ivec3 pos{5, ground + 1, 5};
  wield(ItemId::NONE);
  const int plain = breakMs(BlockType::DIRT, ItemId::NONE);
  const int quick = minedMs(plain, miningPercent(kMaxLevel));
  REQUIRE(quick < plain);
  // Starts, waits `ms`, and tries to break.
  auto after = [&](int ms) {
    game.world().setBlockAt(pos, BlockType::DIRT);
    run(StartBreak{pos});
    for (int t = 0; t < ms; t += Game::kTickMs) game.tick();
    pollAll(conn);
    return reason(run(BreakBlock{pos}));
  };

  CHECK(after(plain) == "break: not yet"); // level 0 is slower than before levels
  CHECK(after(minedMs(plain, miningPercent(0))) == "");
  CHECK(after(quick) == "break: not yet");

  game.findPlayer(id)->xp = maxXp();
  CHECK(after(quick) == "");
  CHECK(at(pos) == BlockType::AIR);
}

TEST_CASE_FIXTURE(FightGame, "blows at level 0 carry their fractions from one to the next") {
  creature()->health = 30;
  wield(ItemId::STONE_PICKAXE);
  // A pickaxe's 2 at three quarters: one and a half a blow.
  for (int left : {28, 27, 25, 24, 22}) {
    run(AttackEntity{target});
    CHECK(creature()->health == left);
    wait(0.4f);
  }
}

TEST_CASE_FIXTURE(FightGame, "a fist at level 0 still hurts with every blow") {
  creature()->health = 30;
  for (int left : {29, 28, 27, 26, 25}) {
    run(AttackEntity{target});
    CHECK(creature()->health == left);
    wait(0.4f);
  }
}

TEST_CASE_FIXTURE(FightGame, "blows at level 20 hit a quarter harder") {
  game.findPlayer(id)->xp = maxXp();
  creature()->health = 30;
  for (int left : {28, 27, 26, 25, 23}) {
    run(AttackEntity{target});
    CHECK(creature()->health == left);
    wait(0.4f);
  }
}

TEST_CASE_FIXTURE(EnemyGame, "a levelled enemy hits harder") {
  foe()->level = 10;
  tick();
  CHECK(health() == kFull - creatureDamage(2 * Vitals::kHpScale, 10));
  CHECK(creatureDamage(2 * Vitals::kHpScale, 10) == 18);
}

TEST_CASE_FIXTURE(FightGame, "snapshots carry a creature's level and health") {
  creature()->level = 7;
  creature()->max_health = 21;
  creature()->health = 13;
  bool seen = false;
  for (int i = 0; i < 10 && !seen; ++i) {
    game.tick();
    for (const Event &e : pollAll(conn))
      if (const auto *snap = std::get_if<EntitySnapshot>(&e))
        for (const EntityView &v : snap->entities)
          if (v.id == target) {
            seen = true;
            CHECK(v.level == 7);
            CHECK(v.health == 13);
            CHECK(v.max_health == 21);
          }
  }
  CHECK(seen);
}

// ─── Levels: what spawns where ─────────────────────────────────────────

namespace {

constexpr int kSpawnFloor = 200;
bool onTheFloor(const World &, glm::ivec3 ground, float) { return ground.y == kSpawnFloor; }

// A player above a wide stone floor in the sky, `away` blocks east of the
// world spawn, with one rule that only spawns on it.
struct SpawnGame {
  ScopedWorldgen gen{worldgen::kLakes};
  ScopedRenderDistance rd{4};
  ScopedDifficulty difficulty{Difficulty::Hard};
  Game game;
  LocalConnection conn;
  PlayerId id = 0;
  glm::vec3 me;

  SpawnGame() { game.spawner() = Spawner{}; }

  void start(float away, bool hostile) {
    const Joined j = join(game, conn);
    id = j.id;
    me = {j.position.x + away, kSpawnFloor + 1.0f, j.position.z};
    conn.send(MovePlayer{me, 0.0f, 0.0f, true, false});
    game.pump();
    const int cx = static_cast<int>(std::floor(me.x / kChunkWidth));
    const int cz = static_cast<int>(std::floor(me.z / kChunkDepth));
    for (int dx = -4; dx <= 4; ++dx)
      for (int dz = -4; dz <= 4; ++dz) game.world().loadChunkSync(cx + dx, cz + dz);
    const glm::ivec3 c(glm::floor(me));
    fill(game.world(), {c.x - 64, kSpawnFloor, c.z - 64}, {c.x + 64, kSpawnFloor, c.z + 64},
         BlockType::STONE);
    SpawnRule rule{EntityKind::Zombie, 8, 100, onTheFloor};
    rule.hostile = hostile;
    game.spawner().addRule(rule);
  }

  struct Arrival {
    glm::vec3 at;
    int level, health, max_health;
    bool elite;
    EntityId id;
  };

  // Twenty seconds at this time of day; everything that appears, as it was
  // on the tick it did (before it could walk off or vanish).
  std::vector<Arrival> run(float time_of_day) {
    conn.send(SetTimeOfDay{time_of_day});
    conn.send(MovePlayer{me, 0.0f, 0.0f, true, false});
    game.pump();
    std::vector<Arrival> out;
    std::set<EntityId> known;
    for (int t = 0; t < 20000 / Game::kTickMs; ++t) {
      game.tick();
      for (const auto &[eid, e] : game.entities().all())
        if (e.kind == EntityKind::Zombie && known.insert(eid).second)
          out.push_back({e.body.position, e.level, e.health, e.max_health, e.elite, eid});
    }
    pollAll(conn);
    return out;
  }

  // Everything that appears has a level in [lo, hi] and the health for it.
  void checkAll(float time_of_day, int lo, int hi) {
    const int base = scaledHealth(entityType(EntityKind::Zombie).max_health, Difficulty::Hard);
    const auto arrived = run(time_of_day);
    CHECK_FALSE(arrived.empty());
    for (const Arrival &a : arrived) checkOne(a, base, lo, hi);
  }

  static void checkOne(const Arrival &a, int base, int lo, int hi) {
    CHECK(a.health == a.max_health);
    if (!a.elite) {
      CHECK(a.level >= lo);
      CHECK(a.level <= hi);
      CHECK(a.max_health == creatureHealth(base, a.level));
      return;
    }
    CHECK(a.level >= std::min(kMaxLevel, lo + kEliteLevels));
    CHECK(a.level <= std::min(kMaxLevel, hi + kEliteLevels));
    // Three times what it had before: at the top, the level it came from is
    // whichever of those the cap swallowed.
    bool matches = false;
    for (int from = lo; from <= hi; ++from)
      matches |= std::min(kMaxLevel, from + kEliteLevels) == a.level &&
                 a.max_health == creatureHealth(base, from) * kEliteHealth;
    CHECK(matches);
  }
};

constexpr float kDay = 43200.0f, kNight = 0.0f;

} // namespace

TEST_CASE_FIXTURE(SpawnGame, "spawns by the world spawn are the Grove's, even at night") {
  start(0.0f, true);
  checkAll(kNight, kZones[0].min_level, kZones[0].max_level);
}

TEST_CASE_FIXTURE(SpawnGame, "far spawns are high levels, with health to match") {
  start(2000.0f, true);
  checkAll(kDay, kZones[4].min_level, kZones[4].max_level);
}

TEST_CASE_FIXTURE(SpawnGame, "night adds levels away from the Grove") {
  start(500.0f, true);
  checkAll(kNight, kZones[1].min_level + kNightLevels, kZones[1].max_level + kNightLevels);
}

TEST_CASE_FIXTURE(SpawnGame, "no hostile spawns within 32 blocks of a bed") {
  start(0.0f, true);
  const glm::ivec3 bed(glm::floor(me));
  game.world().setBlockAt(bed, bedBlock(BedColour::Blue, false, DoorFacing{}));
  game.findPlayer(id)->bed = bed;
  const auto arrived = run(kNight);
  CHECK_FALSE(arrived.empty()); // beyond the bed's reach they still come
  for (const auto &z : arrived) CHECK(glm::distance(glm::vec3(bed) + 0.5f, z.at) > 32.0f);
}

TEST_CASE_FIXTURE(SpawnGame, "a bed that's been taken away guards nothing") {
  start(0.0f, true);
  game.findPlayer(id)->bed = glm::ivec3(glm::floor(me)); // no bed there now
  bool near = false;
  for (const auto &z : run(kNight)) near |= glm::distance(me, z.at) <= 32.0f;
  CHECK(near);
}

TEST_CASE_FIXTURE(SpawnGame, "a bed doesn't keep harmless creatures away") {
  start(0.0f, false);
  game.findPlayer(id)->bed = glm::ivec3(glm::floor(me));
  bool near = false;
  for (const auto &z : run(kNight)) near |= glm::distance(me, z.at) <= 32.0f;
  CHECK(near);
}

// ─── Levels: zone notices ──────────────────────────────────────────────

namespace {

struct ZoneGame : SmallGame {
  LocalConnection conn;
  glm::vec3 spawn;

  PlayerId pid = 0;

  ZoneGame() {
    const Joined j = join(game, conn);
    pid = j.id;
    spawn = j.position;
  }

  // Stands `x` blocks east of the spawn for a couple of seconds and returns
  // the zone notices heard.
  std::vector<std::string> at(float x) {
    std::vector<std::string> out;
    for (int i = 0; i < 40; ++i) {
      conn.send(MovePlayer{spawn + glm::vec3(x, 0.0f, 0.0f), 0.0f, 0.0f, true, false});
      game.pump();
      game.tick();
      for (const Event &e : pollAll(conn))
        if (const auto *n = std::get_if<Notice>(&e))
          if (n->text.find("creatures level") != std::string::npos) out.push_back(n->text);
    }
    return out;
  }
};

} // namespace

TEST_CASE_FIXTURE(ZoneGame, "crossing into a zone is told once, and hovering on its border isn't") {
  using Heard = std::vector<std::string>;
  CHECK(at(0.0f).empty()); // where you start goes without saying
  for (float x : {295.0f, 305.0f, 295.0f, 307.0f}) CHECK(at(x).empty());
  CHECK(at(310.0f) == Heard{"You discovered The Meadows: creatures level 3 to 6"});
  for (float x : {295.0f, 305.0f, 293.0f}) CHECK(at(x).empty());
  CHECK(at(290.0f) == Heard{"The Grove: creatures level 0 to 2"});
  CHECK(at(310.0f) == Heard{"The Meadows: creatures level 3 to 6"}); // known by now
}

TEST_CASE_FIXTURE(ZoneGame, "creative hears nothing of zones") {
  game.setMode(GameMode::Creative);
  CHECK(at(0.0f).empty());
  CHECK(at(500.0f).empty());
}

// ─── Discovering zones ─────────────────────────────────────────────────

TEST_CASE_FIXTURE(ZoneGame, "each zone is worth its XP the first time only") {
  const PlayerState &me = *game.findPlayer(pid);
  at(0.0f);
  CHECK(me.xp == 0);
  CHECK(me.zones_found == 0);
  at(310.0f);
  CHECK(me.xp == kZoneXp[1]);
  CHECK(me.zones_found == 1 << 1);
  at(0.0f);
  at(310.0f);
  CHECK(me.xp == kZoneXp[1]);
  at(710.0f);
  CHECK(me.xp == kZoneXp[1] + kZoneXp[2]);
  CHECK(me.zones_found == ((1 << 1) | (1 << 2)));
}

TEST_CASE_FIXTURE(ZoneGame, "a long jump discovers only where it lands, and says what the XP was for") {
  at(0.0f);
  conn.send(MovePlayer{spawn + glm::vec3(1900.0f, 0.0f, 0.0f), 0.0f, 0.0f, true, false});
  game.pump();
  bool told = false;
  for (int i = 0; i < 40; ++i) {
    game.tick();
    for (const Event &e : pollAll(conn))
      if (const auto *p = std::get_if<ProgressState>(&e))
        told |= p->gained == kZoneXp[4] && p->source == XpSource::Discovery;
  }
  CHECK(told);
  const PlayerState &me = *game.findPlayer(pid);
  CHECK(me.xp == kZoneXp[4]);
  CHECK(me.zones_found == 1 << 4);
}

TEST_CASE_FIXTURE(ZoneGame, "creative discovers nothing") {
  game.setMode(GameMode::Creative);
  at(310.0f);
  const PlayerState &me = *game.findPlayer(pid);
  CHECK(me.xp == 0);
  CHECK(me.zones_found == 0);
}

TEST_CASE_FIXTURE(ZoneGame, "discovered zones are kept with the world") {
  ScopedSeed seed;
  TempDir dir;
  Game first;
  first.spawner() = Spawner{};
  CHECK_FALSE(first.load(dir.path.string()));
  LocalConnection c;
  const PlayerId theirs = join(first, c).id;
  first.findPlayer(theirs)->zones_found = 1 << 2;
  c.send(Save{});
  first.pump();

  Game again;
  REQUIRE(again.load(dir.path.string()));
  LocalConnection d;
  CHECK(again.findPlayer(join(again, d).id)->zones_found == 1 << 2);
}

// ─── Elites ────────────────────────────────────────────────────────────

namespace {

struct EliteGame : SpawnGame {
  struct Hunt {
    int arrived = 0, elites = 0;
  };
  // Twenty seconds of spawning, clearing creatures away as they come (elites
  // too unless `keep_elites`), and checking each elite and who hears of it.
  Hunt hunt(float time_of_day, int lo, int hi, bool keep_elites) {
    const int base = scaledHealth(entityType(EntityKind::Zombie).max_health, Difficulty::Hard);
    conn.send(SetTimeOfDay{time_of_day});
    conn.send(MovePlayer{me, 0.0f, 0.0f, true, false});
    game.pump();
    pollAll(conn);
    Hunt out;
    std::set<EntityId> known;
    for (int t = 0; t < 20000 / Game::kTickMs; ++t) {
      game.tick();
      std::vector<std::string> heard, expected;
      for (const Event &e : pollAll(conn))
        if (const auto *n = std::get_if<Notice>(&e))
          if (n->text.starts_with("Something fierce")) heard.push_back(n->text);
      std::vector<EntityId> gone;
      for (const auto &[eid, e] : game.entities().all()) {
        if (e.kind != EntityKind::Zombie) continue;
        if (known.insert(eid).second) {
          ++out.arrived;
          checkOne({e.body.position, e.level, e.health, e.max_health, e.elite, eid}, base, lo, hi);
          if (e.elite) {
            ++out.elites;
            if (glm::distance(me, e.body.position) <= kEliteNotice)
              expected.push_back("Something fierce is near: " + std::string(eliteName(eid)));
          }
        }
        if (!e.elite || !keep_elites) gone.push_back(eid);
      }
      CHECK(heard == expected);
      for (EntityId eid : gone) game.entities().remove(eid);
    }
    return out;
  }
};

} // namespace

TEST_CASE_FIXTURE(EliteGame, "now and then a monster far out is an elite") {
  start(2000.0f, true);
  const Hunt h = hunt(kDay, kZones[4].min_level, kZones[4].max_level, false);
  CHECK(h.elites > 0);
  CHECK(h.elites < h.arrived / 5); // rare
}

TEST_CASE_FIXTURE(EliteGame, "there's never a second elite close to one") {
  start(2000.0f, true);
  // By night, so the one kept doesn't vanish with the sun.
  const Hunt h = hunt(kNight, kZones[4].min_level + kNightLevels, kMaxLevel, true);
  CHECK(h.elites == 1);
}

TEST_CASE_FIXTURE(EliteGame, "the Grove has no elites") {
  start(0.0f, true);
  const Hunt h = hunt(kDay, kZones[0].min_level, kZones[0].max_level, false);
  CHECK(h.arrived > 50);
  CHECK(h.elites == 0);
}

TEST_CASE_FIXTURE(FightGame, "an elite is worth three times the XP and leaves gems") {
  // The onlooker well out of the fight, so the XP is all ours.
  other.send(MovePlayer{spot + glm::vec3(2.0f * kXpShareRange, 0.0f, 0.0f), 0.0f, 0.0f, true, false});
  game.pump();
  struct Case { int level, gems, diamonds; };
  for (const Case c : {Case{7, 1, 0}, Case{14, 2, 1}, Case{16, 3, 1}}) {
    CAPTURE(c.level);
    PlayerState &me = *game.findPlayer(id);
    me.xp = 0;
    me.inventory = Inventory{};
    std::vector<EntityId> all;
    for (const auto &[eid, e] : game.entities().all()) all.push_back(eid);
    for (EntityId eid : all) game.entities().remove(eid);
    target = *game.entities().spawn(EntityKind::CaveGrumble, spot);
    creature()->elite = true;
    creature()->level = static_cast<uint8_t>(c.level);
    creature()->health = 1;
    run(AttackEntity{target});
    REQUIRE_FALSE(creature());
    CHECK(me.xp == xpForKill(xpForMonster(16), c.level, 0) * kEliteXp);
    int gems = countOf(inventory(), ItemId::EMERALD) + countOf(inventory(), ItemId::RUBY);
    int diamonds = countOf(inventory(), ItemId::DIAMOND);
    for (const auto &[eid, e] : game.entities().all()) {
      if (e.item.id == ItemId::EMERALD || e.item.id == ItemId::RUBY) gems += e.item.count;
      if (e.item.id == ItemId::DIAMOND) diamonds += e.item.count;
    }
    CHECK(gems == c.gems);
    CHECK(diamonds == c.diamonds);
    wait(0.4f);
  }
}

TEST_CASE_FIXTURE(FightGame, "an elite nobody hit leaves no prize") {
  creature()->elite = true;
  creature()->level = 16;
  creature()->health = 1;
  creature()->burning_ms = 3000;
  for (int i = 0; i < 2000 / Game::kTickMs; ++i) game.tick();
  REQUIRE_FALSE(creature());
  for (const auto &[eid, e] : game.entities().all()) {
    CHECK(e.item.id != ItemId::EMERALD);
    CHECK(e.item.id != ItemId::RUBY);
    CHECK(e.item.id != ItemId::DIAMOND);
  }
}

TEST_CASE_FIXTURE(FightGame, "snapshots say which creature is an elite") {
  creature()->elite = true;
  bool seen = false;
  for (int i = 0; i < 10 && !seen; ++i) {
    game.tick();
    for (const Event &e : pollAll(conn))
      if (const auto *snap = std::get_if<EntitySnapshot>(&e))
        for (const EntityView &v : snap->entities)
          if (v.id == target) {
            seen = true;
            CHECK(v.elite);
          }
  }
  CHECK(seen);
}

// ─── Wariness in the Game ──────────────────────────────────────────────

TEST_CASE_FIXTURE(EnemyGame, "a monster far above you leaves you be until you've grown") {
  game.entities().remove(enemy);
  enemy = 0;
  const EntityId far = spawnEnemy(EntityKind::Zombie, {0.0f, 0.0f, -7.0f});
  auto zombie = [&] { return game.entities().find(far); };
  zombie()->level = kWaryGap;
  auto chasing = [&] { return static_cast<const ChaseBrain &>(*zombie()->brain).chasing(); };
  tick();
  CHECK_FALSE(chasing());
  game.findPlayer(id)->xp = xpCost(0); // level 1: the gap is one short
  tick();
  CHECK(chasing());
}

// ─── Feats ─────────────────────────────────────────────────────────────

namespace {

// The XP that puts someone exactly at `level`.
uint32_t xpAt(int level) {
  uint32_t xp = 0;
  for (int i = 0; i < level; ++i) xp += xpCost(i);
  return xp;
}

bool noticed(const std::vector<Event> &evs, const std::string &text) {
  for (const Event &e : evs)
    if (const auto *n = std::get_if<Notice>(&e))
      if (n->text == text) return true;
  return false;
}

const std::string kWaiting = "You have a feat to choose: press K";
const std::string kNewFeat = "A new feat to choose: press K";

uint8_t pick(Feat f) { return static_cast<uint8_t>(f); }

// Ore nobody has touched: written straight into the chunk, a fresh cell each.
struct OreGame : EditGame {
  static constexpr int kOres = 48;

  glm::ivec3 cell(int i) const { return {3 + i % 6, ground + 1 + i / 24, 4 + i / 6 % 4}; }

  // Mines that many coal ores and returns the coal got.
  int mineCoal(bool placed) {
    for (int i = 0; i < kOres; ++i) {
      if (placed) game.world().setBlockAt(cell(i), BlockType::COAL_ORE);
      else fill(game.world(), cell(i), cell(i), BlockType::COAL_ORE);
    }
    wield(ItemId::STONE_PICKAXE);
    for (int i = 0; i < kOres; ++i) {
      CHECK(changes(mine(cell(i))) == 1);
    }
    return heldCount(inventory(), ItemId::COAL);
  }

  void have(Feat f, int level) {
    PlayerState &me = *game.findPlayer(id);
    me.xp = xpAt(level);
    me.feats = featBit(f);
  }
};

} // namespace

TEST_CASE_FIXTURE(EditGame, "a feat is chosen only where levels count, high enough, and real") {
  PlayerState &me = *game.findPlayer(id);
  me.xp = xpAt(5) - 1;
  CHECK(reason(run(ChooseFeat{pick(Feat::Prospector)})) == "feat: not yet");
  me.xp = xpAt(5);
  CHECK(reason(run(ChooseFeat{kFeatCount})) == "feat: no such feat");
  CHECK(reason(run(ChooseFeat{255})) == "feat: no such feat");
  CHECK(reason(run(ChooseFeat{pick(Feat::SpringStep)})) == "feat: not yet");
  CHECK(me.feats == 0);
  game.setMode(GameMode::Creative);
  CHECK(reason(run(ChooseFeat{pick(Feat::Prospector)})) == "feat: none in this mode");
  CHECK(me.feats == 0);
}

TEST_CASE_FIXTURE(EditGame, "a feat can be switched for its partner at any time, and is told back") {
  PlayerState &me = *game.findPlayer(id);
  me.xp = xpAt(10);
  auto told = [&](Feat f) {
    const auto evs = run(ChooseFeat{pick(f)});
    REQUIRE(evs.size() == 1);
    const auto &p = std::get<ProgressState>(evs[0]);
    CHECK(p.xp == me.xp);
    CHECK(p.gained == 0);
    CHECK(p.feats == me.feats);
  };
  told(Feat::Prospector);
  told(Feat::Otter);
  told(Feat::GreenThumb);
  CHECK(me.feats == (featBit(Feat::GreenThumb) | featBit(Feat::Otter)));
}

TEST_CASE_FIXTURE(OreGame, "prospector sometimes finds an extra ore") {
  have(Feat::Prospector, 5);
  const int coal = mineCoal(false);
  CHECK(coal > kOres);
  CHECK(coal < kOres + kOres / 2); // about one in four
}

TEST_CASE_FIXTURE(OreGame, "prospector finds nothing extra in ore that was put there") {
  have(Feat::Prospector, 5);
  CHECK(mineCoal(true) == kOres);
}

TEST_CASE_FIXTURE(OreGame, "without prospector, natural ore gives one each") {
  have(Feat::GreenThumb, 5);
  CHECK(mineCoal(false) == kOres);
}

TEST_CASE_FIXTURE(OreGame, "prospector does nothing below its level") {
  have(Feat::Prospector, 4);
  CHECK(mineCoal(false) == kOres);
}

TEST_CASE_FIXTURE(EditGame, "green thumb sometimes gets an extra berry or grain") {
  constexpr int kTimes = 40;
  const glm::ivec3 spot{5, ground + 1, 5};
  auto berries = [&] {
    PlayerState &me = *game.findPlayer(id);
    me.inventory = Inventory{};
    for (int i = 0; i < kTimes; ++i) {
      game.world().setBlockAt(spot, BlockType::BERRY_BUSH);
      run(UseItemOn{spot});
    }
    return heldCount(inventory(), ItemId::BERRIES);
  };
  auto wheat = [&] {
    game.findPlayer(id)->inventory = Inventory{};
    for (int i = 0; i < kTimes; ++i) {
      game.world().setBlockAt(spot, BlockType::WHEAT_3);
      mine(spot);
    }
    return heldCount(inventory(), ItemId::WHEAT);
  };
  PlayerState &me = *game.findPlayer(id);
  me.feats = featBit(Feat::GreenThumb);

  me.xp = 0; // too low: the XP from picking stays short of level 5
  CHECK(berries() == kTimes * Game::kBerriesPicked);
  me.xp = 0;
  CHECK(wheat() == kTimes);

  me.xp = xpAt(5);
  const int more_berries = berries();
  CHECK(more_berries > kTimes * Game::kBerriesPicked);
  CHECK(more_berries < kTimes * Game::kBerriesPicked + kTimes / 2);
  const int more_wheat = wheat();
  CHECK(more_wheat > kTimes);
  CHECK(more_wheat < kTimes + kTimes / 2);
}

TEST_CASE_FIXTURE(FightGame, "monster hunter hits monsters a fifth harder, and nothing else") {
  PlayerState &me = *game.findPlayer(id);
  me.feats = featBit(Feat::MonsterHunter);
  const int sword = attackDamage(ItemId::IRON_SWORD);
  // What one blow takes off a fresh creature of this kind.
  auto blow = [&](EntityKind kind, int level) {
    me.xp = xpAt(level);
    std::vector<EntityId> all;
    for (const auto &[eid, e] : game.entities().all()) all.push_back(eid);
    for (EntityId eid : all) game.entities().remove(eid);
    target = *game.entities().spawn(kind, spot);
    creature()->health = 100;
    wait(0.4f);
    wield(ItemId::IRON_SWORD);
    run(AttackEntity{target});
    return 100 - creature()->health;
  };
  auto plain = [&](int level) { return (99 + sword * meleePercent(level)) / 100; };
  auto hunter = [&](int level) {
    return (99 + sword * (meleePercent(level) * kHunterPercent / 100)) / 100;
  };
  REQUIRE(hunter(15) > plain(15));
  CHECK(blow(EntityKind::CaveGrumble, 15) == hunter(15));
  CHECK(blow(EntityKind::GrizzlyBear, 15) == hunter(15));
  CHECK(blow(EntityKind::Cow, 15) == plain(15));
  CHECK(blow(EntityKind::CaveGrumble, 14) == plain(14));
  game.setMode(GameMode::Creative);
  CHECK(blow(EntityKind::CaveGrumble, 15) == sword);
}

TEST_CASE_FIXTURE(EnemyGame, "thick hide spares a blocked blow its point now and then") {
  PlayerState &me = *game.findPlayer(id);
  for (int p = 0; p < kArmorPieces; ++p)
    me.inventory.set(kArmorSlot0 + p, {armorItem(ArmorMaterial::Copper, static_cast<ArmorPiece>(p)), 1});
  me.feats = featBit(Feat::ThickHide);
  // A fixed 20 comes up on the feat's one-in-four (and crits the blow).
  game.dice().fix(20);
  SUBCASE("unlocked") {
    me.xp = xpAt(15);
    tick();
    CHECK(me.inventory.armorLeft() == 110);
  }
  SUBCASE("a level short") {
    me.xp = xpAt(14);
    tick();
    CHECK(me.inventory.armorLeft() == 109);
  }
  SUBCASE("not picked") {
    me.feats = featBit(Feat::MonsterHunter);
    me.xp = xpAt(15);
    tick();
    CHECK(me.inventory.armorLeft() == 109);
  }
}

TEST_CASE_FIXTURE(VitalsGame, "an otter holds its breath longer from the moment it's chosen") {
  PlayerState &ps = *game.findPlayer(id);
  ps.xp = xpAt(10);
  send(ChooseFeat{pick(Feat::Otter)});
  MovePlayer under = at({0.5f, 60.0f, 0.5f}, false);
  under.in_water = under.eyes_underwater = true;
  send(under);
  advance(5.0f);
  const int plain = Vitals::kBreathMax - 5000 / Vitals::kBreathDrainMs;
  const int longer = Vitals::kBreathMax - 5000 / (Vitals::kBreathDrainMs * 3 / 2);
  CHECK(me().vitals.breath() == longer);
  CHECK(longer > plain);
}

TEST_CASE_FIXTURE(EditGame, "reaching level 5 says there's a feat to choose") {
  PlayerState &me = *game.findPlayer(id);
  auto levelUpFrom = [&](int level) {
    me.xp = xpAt(level + 1) - kXpNewCraft;
    me.crafted = {};
    me.inventory.set(0, {itemForBlock(BlockType::OAK_LOG), 1});
    me.seen.set(static_cast<size_t>(itemForBlock(BlockType::OAK_LOG)));
    const auto evs = run(Craft{0, false});
    REQUIRE(levelFor(me.xp) == level + 1);
    return noticed(evs, kNewFeat);
  };
  CHECK_FALSE(levelUpFrom(3));
  CHECK(levelUpFrom(4));
  CHECK_FALSE(levelUpFrom(5));
  CHECK(levelUpFrom(9));
  CHECK(levelUpFrom(14));
  CHECK_FALSE(levelUpFrom(19));
}

TEST_CASE("picks are kept with the world, and joining says if one is waiting") {
  ScopedWorldgen gen{worldgen::kLakes};
  ScopedRenderDistance rd{0};
  ScopedSeed seed;
  TempDir dir;
  auto joinAs = [](Game &game, LocalConnection &conn, const std::string &name, Game::Role role) {
    game.addClient(conn, role);
    conn.send(Join{name});
    game.pump();
    return pollAll(conn);
  };
  auto idIn = [](const std::vector<Event> &evs) {
    for (const Event &e : evs)
      if (const auto *j = std::get_if<Joined>(&e)) return j->id;
    FAIL("not joined");
    return PlayerId{0};
  };
  auto picksIn = [](const std::vector<Event> &evs) {
    for (const Event &e : evs)
      if (const auto *p = std::get_if<ProgressState>(&e)) return int{p->feats};
    return -1;
  };
  const uint8_t host_picks = featBit(Feat::Otter), guest_picks = featBit(Feat::Prospector);
  {
    Game first;
    first.spawner() = Spawner{};
    CHECK_FALSE(first.load(dir.path.string()));
    LocalConnection h, g;
    const auto hi = joinAs(first, h, "Ann", Game::Role::Host);
    CHECK_FALSE(noticed(hi, kWaiting)); // level 0
    PlayerState &ann = *first.findPlayer(idIn(hi));
    PlayerState &bea = *first.findPlayer(idIn(joinAs(first, g, "Bea", Game::Role::Guest)));
    ann.xp = xpAt(10); // one pick of two made
    ann.feats = host_picks;
    bea.xp = xpAt(5);
    bea.feats = guest_picks;
    h.send(Save{});
    first.pump();
  }
  Game again;
  again.spawner() = Spawner{};
  REQUIRE(again.load(dir.path.string()));
  LocalConnection h, g;
  const auto hi = joinAs(again, h, "Ann", Game::Role::Host);
  CHECK(picksIn(hi) == host_picks);
  CHECK(again.findPlayer(idIn(hi))->feats == host_picks);
  CHECK(noticed(hi, kWaiting));
  const auto yo = joinAs(again, g, "Bea", Game::Role::Guest);
  CHECK(picksIn(yo) == guest_picks);
  CHECK_FALSE(noticed(yo, kWaiting));
}

// ─── Coins ─────────────────────────────────────────────────────────────

TEST_CASE("a tougher monster is worth more coins, and an elite many times more") {
  CHECK(coinsForKill(10, 0, 0, false) == 2);
  CHECK(coinsForKill(10, 0, 2, false) == 4);
  CHECK(coinsForKill(10, 10, 0, false) == 7);
  CHECK(coinsForKill(10, 10, 0, true) == 7 * kEliteCoins);
}

TEST_CASE_FIXTURE(FightGame, "beating a monster pays into the wallet") {
  game.entities().remove(target);
  run(SetTimeOfDay{kMidnightSeconds}); // or the zombie goes with the sun
  target = *game.entities().spawn(EntityKind::Zombie, spot);
  // Burning finishes it, as if `id` hit it `since_hit` ms before.
  auto finish = [&](PlayerId by, int since_hit, bool conjured) {
    creature()->health = 1;
    creature()->no_xp = conjured;
    creature()->last_hit_by = by;
    creature()->age_ms = 100000;
    creature()->last_hit_age_ms = creature()->age_ms - since_hit;
    creature()->burning_ms = 3000;
    pollAll(conn);
    std::vector<CoinState> paid;
    for (int i = 0; i < 1500 / Game::kTickMs; ++i) {
      game.tick();
      for (const Event &e : pollAll(conn))
        if (const auto *c = std::get_if<CoinState>(&e)) paid.push_back(*c);
    }
    REQUIRE_FALSE(creature());
    return paid;
  };
  const uint32_t &coins = game.findPlayer(id)->coins;
  SUBCASE("a fight") {
    const auto paid = finish(id, 0, false);
    REQUIRE(paid.size() == 1);
    const int hp = entityType(EntityKind::Zombie).max_health;
    CHECK(coins >= coinsForKill(hp, 0, 0, false));
    CHECK(coins <= coinsForKill(hp, 0, kCoinRolls - 1, false));
    CHECK(paid[0].coins == coins);
    CHECK(paid[0].gained == coins);
  }
  SUBCASE("a trap, with no hit") { CHECK(finish(0, 0, false).empty()); }
  SUBCASE("a hit long ago") { CHECK(finish(id, kKillCreditMs + 1, false).empty()); }
  SUBCASE("a conjured one") { CHECK(finish(id, 0, true).empty()); }
  SUBCASE("creative has no money") {
    game.setMode(GameMode::Creative);
    CHECK(finish(id, 0, false).empty());
    CHECK(coins == 0);
  }
  SUBCASE("an animal pays nothing") {
    game.entities().remove(target);
    target = *game.entities().spawn(EntityKind::Cow, spot);
    CHECK(finish(id, 0, false).empty());
  }
  SUBCASE("a full wallet stays full") {
    game.findPlayer(id)->coins = kMaxCoins - 1;
    finish(id, 0, false);
    CHECK(coins == kMaxCoins);
  }
}

// ─── Elites: the prize, and sunrise ────────────────────────────────────

TEST_CASE_FIXTURE(FightGame, "an elite's prize needs a hit that still counts") {
  // Hit once, then burning finishes it, `since_hit` ms after the hit.
  auto gemsAfter = [&](int since_hit, bool conjured) {
    creature()->elite = true;
    creature()->level = 7;
    creature()->health = 1;
    creature()->no_xp = conjured;
    creature()->last_hit_by = id;
    creature()->age_ms = 100000;
    creature()->last_hit_age_ms = creature()->age_ms - since_hit;
    creature()->burning_ms = 3000;
    game.findPlayer(id)->inventory = Inventory{};
    for (int i = 0; i < 1500 / Game::kTickMs; ++i) game.tick();
    REQUIRE_FALSE(creature());
    int gems = countOf(inventory(), ItemId::EMERALD) + countOf(inventory(), ItemId::RUBY);
    for (const auto &[eid, e] : game.entities().all())
      if (e.item.id == ItemId::EMERALD || e.item.id == ItemId::RUBY) gems += e.item.count;
    return gems;
  };
  SUBCASE("lately") { CHECK(gemsAfter(0, false) == 1); }
  SUBCASE("long ago") { CHECK(gemsAfter(kKillCreditMs + 1, false) == 0); }
  SUBCASE("a conjured one") { CHECK(gemsAfter(0, true) == 0); }
}

TEST_CASE_FIXTURE(EnemyGame, "an elite stays when the sun comes up") {
  const EntityId elite = spawnEnemy(EntityKind::Zombie, {1.2f, 0.0f, -3.0f});
  const EntityId other_one = spawnEnemy(EntityKind::Zombie, {-1.2f, 0.0f, -5.0f});
  game.entities().find(elite)->elite = true;
  run(SetTimeOfDay{kNoonSeconds});
  tick();
  CHECK(game.entities().find(elite));
  CHECK_FALSE(game.entities().find(other_one));
}

// ─── What others see in a player's hand ────────────────────────────────

namespace {

// `viewer`'s latest snapshot's view of player `who`.
PlayerView viewOf(Game &game, LocalConnection &viewer, PlayerId who) {
  game.advance(Game::kTickSeconds);
  auto snap = lastSnapshot(pollAll(viewer));
  REQUIRE(snap);
  for (const PlayerView &p : snap->players)
    if (p.id == who) return p;
  FAIL("the player isn't in the snapshot");
  return {};
}

} // namespace

TEST_CASE_FIXTURE(FightGame, "other players are told what's in a player's hand") {
  game.findPlayer(id)->inventory.set(game.findPlayer(id)->selected_slot, {});
  CHECK(viewOf(game, other, id).held == ItemId::NONE);
  wield(ItemId::IRON_SWORD);
  CHECK(viewOf(game, other, id).held == ItemId::IRON_SWORD);

  // Changing slots changes it.
  PlayerState &me = *game.findPlayer(id);
  me.inventory.set(3, {ItemId::STONE_PICKAXE, 1});
  run(SelectSlot{3});
  CHECK(viewOf(game, other, id).held == ItemId::STONE_PICKAXE);
}

TEST_CASE_FIXTURE(FightGame, "each swing a player makes counts, once, for everyone") {
  wield(ItemId::IRON_SWORD);
  const uint8_t before = viewOf(game, other, id).swings;

  run(AttackEntity{target});
  CHECK(viewOf(game, other, id).swings == uint8_t(before + 1));

  // Too soon after: refused, and no swing.
  CHECK(reason(run(AttackEntity{target})) == "attack: too soon");
  CHECK(viewOf(game, other, id).swings == uint8_t(before + 1));

  // Starting in on a block, and building, are swings too.
  const uint8_t now = viewOf(game, other, id).swings;
  run(StartBreak{{5, ground, 5}});
  CHECK(viewOf(game, other, id).swings == uint8_t(now + 1));
  place({5, ground + 1, 5}, BlockType::STONE);
  CHECK(viewOf(game, other, id).swings == uint8_t(now + 2));
}

TEST_CASE_FIXTURE(FightGame, "a swing counted in a snapshot isn't counted again in the next") {
  wield(ItemId::IRON_SWORD);
  run(AttackEntity{target});
  const uint8_t once = viewOf(game, other, id).swings;
  CHECK(viewOf(game, other, id).swings == once);
  CHECK(viewOf(game, other, id).swings == once);
}

TEST_CASE_FIXTURE(FightGame, "others see a player digging until they stop, or finish") {
  CHECK_FALSE(viewOf(game, other, id).digging);
  run(StartBreak{{5, ground, 5}});
  CHECK(viewOf(game, other, id).digging);
  run(StopBreak{});
  CHECK_FALSE(viewOf(game, other, id).digging);

  // Starting on another block carries on from there, and finishing one ends it.
  run(StartBreak{{5, ground, 5}});
  CHECK(game.findPlayer(id)->breaking.has_value());
  run(BreakBlock{{5, ground, 5}}); // too soon, or done: either way no dig is left running on a break
  if (!game.findPlayer(id)->breaking) CHECK_FALSE(viewOf(game, other, id).digging);
}

// ─── Bows and arrows ───────────────────────────────────────────────────

namespace {

struct BowGame : FightGame {
  // The arrows in flight or stuck.
  std::vector<const Entity *> arrows() const {
    std::vector<const Entity *> out;
    for (const auto &[eid, e] : game.entities().all())
      if (e.kind == EntityKind::Arrow) out.push_back(&e);
    return out;
  }

  int arrowsHeld() const {
    int n = 0;
    for (const ItemStack &s : game.findPlayer(id)->inventory.slots())
      if (s.id == ItemId::ARROW) n += s.count;
    return n;
  }

  // A bow in the hand, and some arrows in the pack.
  void arm(int arrows_count = 5) {
    PlayerState &me = *game.findPlayer(id);
    me.inventory.set(me.selected_slot, {ItemId::BOW, 1});
    me.inventory.set(me.selected_slot == 1 ? 2 : 1, {ItemId::ARROW, static_cast<uint16_t>(arrows_count)});
  }

  // Looking at the creature's middle from the eye.
  void aimAtCreature() {
    const PlayerState &me = *game.findPlayer(id);
    const glm::vec3 eye = me.eyePosition();
    const glm::vec3 mid = creature()->body.position + glm::vec3(0, creature()->body.height / 2, 0);
    const glm::vec3 d = mid - eye;
    run(MovePlayer{me.position, glm::degrees(std::atan2(d.z, d.x)),
                   glm::degrees(std::atan2(d.y, std::hypot(d.x, d.z)))});
  }

  // Draw for a while (the creature, which wanders, is put back where it was).
  void drawFor(float seconds) {
    run(DrawBow{});
    wait(seconds);
  }
};

} // namespace

TEST_CASE_FIXTURE(BowGame, "a bow can't be drawn without a bow in hand, or without arrows") {
  wield(ItemId::IRON_SWORD);
  CHECK(reason(run(DrawBow{})) == "draw: no bow held");
  wield(ItemId::BOW);
  CHECK(reason(run(DrawBow{})) == "draw: no arrows");
  arm();
  CHECK(reason(run(DrawBow{})) == "");
}

TEST_CASE_FIXTURE(BowGame, "a full draw looses an arrow the way they look, using one arrow and a use of the bow") {
  arm(5);
  run(MovePlayer{game.findPlayer(id)->position, -90.0f, 0.0f}); // toward -Z, level
  drawFor(1.1f);
  CHECK(reason(run(FireBow{})) == "");
  const auto flying = arrows();
  REQUIRE(flying.size() == 1);
  const Entity &a = *flying[0];
  CHECK(a.owner == id);
  CHECK(a.body.velocity.z < -30.0f);                 // away, along -Z
  CHECK(std::abs(a.body.velocity.x) < 1.0f);
  CHECK(glm::length(a.body.velocity) == doctest::Approx(arrowSpeed(1.0f)).epsilon(0.1));
  CHECK(a.arrow_points == arrowPoints(1.0f));
  CHECK(arrowsHeld() == 4);
  const PlayerState &me = *game.findPlayer(id);
  CHECK(me.inventory.slot(me.selected_slot).wear == 1);
}

TEST_CASE_FIXTURE(BowGame, "letting go too soon looses nothing and costs nothing") {
  arm(5);
  drawFor(0.1f);
  run(FireBow{});
  CHECK(arrows().empty());
  CHECK(arrowsHeld() == 5);
  const PlayerState &me = *game.findPlayer(id);
  CHECK(me.inventory.slot(me.selected_slot).wear == 0);
  CHECK_FALSE(me.drawing_since_ms.has_value());
}

TEST_CASE_FIXTURE(BowGame, "letting a bow down looses nothing, and a stale draw can't be cashed in later") {
  arm(5);
  run(DrawBow{});
  game.advance(2.0f);
  run(FireBow{false}); // down it comes
  CHECK(arrows().empty());
  CHECK(arrowsHeld() == 5);
  CHECK_FALSE(game.findPlayer(id)->drawing_since_ms.has_value());

  // A draw that was never fired or let down, then a fresh quick tap: the tap
  // is a light pull, not the old long one.
  run(DrawBow{});
  game.advance(2.0f);
  run(DrawBow{});
  game.advance(0.3f);
  run(FireBow{});
  REQUIRE(arrows().size() == 1);
  CHECK(arrows()[0]->arrow_points < arrowPoints(1.0f));
}

TEST_CASE_FIXTURE(BowGame, "a light pull is slower and weaker than a full one") {
  arm(5);
  drawFor(0.3f);
  run(FireBow{});
  REQUIRE(arrows().size() == 1);
  const Entity &light = *arrows()[0];
  CHECK(glm::length(light.body.velocity) < arrowSpeed(1.0f) - 5.0f);
  CHECK(light.arrow_points < arrowPoints(1.0f));
  CHECK(light.arrow_points >= 1);
}

TEST_CASE_FIXTURE(BowGame, "changing slots, or putting the bow away, cancels a draw") {
  arm(5);
  run(DrawBow{});
  CHECK(game.findPlayer(id)->drawing_since_ms.has_value());
  run(SelectSlot{4});
  CHECK_FALSE(game.findPlayer(id)->drawing_since_ms.has_value());
  game.advance(1.0f);
  run(FireBow{});
  CHECK(arrows().empty());
  CHECK(arrowsHeld() == 5);

  // The bow vanishes from the hand mid-draw (dropped, say): no shot either.
  run(SelectSlot{0});
  arm(5);
  run(DrawBow{});
  wield(ItemId::STICKS);
  game.advance(1.0f);
  CHECK_FALSE(game.findPlayer(id)->drawing_since_ms.has_value());
  run(FireBow{});
  CHECK(arrows().empty());
}

TEST_CASE_FIXTURE(BowGame, "an arrow that hits a creature hurts it, credits the shooter and is spent") {
  arm(5);
  aimAtCreature();
  const int before = creature()->health;
  drawFor(1.1f);
  run(FireBow{});
  for (int i = 0; i < 20 && !arrows().empty(); ++i) game.tick();
  CHECK(arrows().empty());
  REQUIRE(creature());
  CHECK(creature()->health < before);
  CHECK(creature()->last_hit_by == id);
  CHECK(creature()->hurt_ms > 0);
}

TEST_CASE_FIXTURE(BowGame, "a weak shot does less than a full one") {
  auto shoot = [&](float seconds) {
    creature()->health = creature()->max_health;
    creature()->damage_carry = 99;
    aimAtCreature();
    drawFor(seconds);
    run(FireBow{});
    for (int i = 0; i < 20 && !arrows().empty(); ++i) game.tick();
    const int taken = creature() ? creature()->max_health - creature()->health : 99;
    wait(0.0f);
    return taken;
  };
  arm(20);
  int weak = 0, strong = 0;
  for (int i = 0; i < 6; ++i) { // the damage varies a little; compare over several
    weak += shoot(0.25f);
    strong += shoot(1.0f);
  }
  CHECK(strong > weak);
}

TEST_CASE_FIXTURE(BowGame, "an arrow that finds only a block sticks in it, then goes in time") {
  arm(5);
  run(MovePlayer{game.findPlayer(id)->position, -90.0f, -60.0f}); // at the stone floor
  drawFor(1.1f);
  run(FireBow{});
  for (int i = 0; i < 40; ++i) game.tick();
  REQUIRE(arrows().size() == 1);
  const Entity &a = *arrows()[0];
  CHECK(a.stuck);
  CHECK(glm::length(a.body.velocity) == 0.0f);
  CHECK(a.pitch < -20.0f); // pointing down into the floor

  game.advance(kArrowStuckMs / 1000.0f + 1.0f);
  CHECK(arrows().empty());
}

TEST_CASE_FIXTURE(BowGame, "an arrow flies in an arc: it climbs more slowly, then falls") {
  arm(5);
  // Up and away over the open strip (the air above it is clear).
  run(MovePlayer{game.findPlayer(id)->position, -90.0f, 25.0f});
  drawFor(0.5f);
  run(FireBow{});
  REQUIRE(arrows().size() == 1);
  const float v0 = arrows()[0]->body.velocity.y;
  const float pitch0 = arrows()[0]->pitch;
  game.tick();
  REQUIRE(arrows().size() == 1);
  CHECK(arrows()[0]->body.velocity.y < v0);   // gravity at work
  CHECK(arrows()[0]->pitch < pitch0);          // the nose comes down
  CHECK(arrows()[0]->body.velocity.z < 0.0f);  // and it carries on forward
}

TEST_CASE_FIXTURE(BowGame, "other players see the bow being drawn, and the arrow tipped in flight") {
  arm(5);
  CHECK(viewOf(game, other, id).draw == 0);
  run(DrawBow{});
  game.advance(0.5f);
  const uint8_t half = viewOf(game, other, id).draw;
  CHECK(half > 100);
  CHECK(half < 160);
  game.advance(1.0f);
  CHECK(viewOf(game, other, id).draw == 255);
  run(MovePlayer{game.findPlayer(id)->position, -90.0f, 30.0f});
  run(FireBow{});
  CHECK(viewOf(game, other, id).draw == 0);

  game.advance(Game::kTickSeconds);
  auto snap = lastSnapshot(pollAll(other));
  REQUIRE(snap);
  const EntityView *arrow = nullptr;
  for (const EntityView &v : snap->entities)
    if (v.kind == EntityKind::Arrow) arrow = &v;
  REQUIRE(arrow);
  CHECK(arrow->pitch > 0.0f);   // still climbing
  CHECK(arrow->pitch < 60.0f);
}

TEST_CASE_FIXTURE(BowGame, "in creative a bow needs no arrows and wears nothing") {
  game.setMode(GameMode::Creative);
  wield(ItemId::BOW);
  run(DrawBow{});
  game.advance(1.1f);
  run(FireBow{});
  CHECK(arrows().size() == 1);
  const PlayerState &me = *game.findPlayer(id);
  CHECK(me.inventory.slot(me.selected_slot).wear == 0);
}
