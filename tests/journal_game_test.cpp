// The journal in the Game: deeds, creatures met, new finds, saving.
#include "doctest/doctest.h"
#include "biome/caves.hpp"
#include "core/seed.hpp"
#include "core/settings.hpp"
#include "block/block_data.hpp"
#include "entity/entity_store.hpp"
#include "sim/game.hpp"
#include "sim/local_connection.hpp"
#include "test_util.hpp"
#include "world/world_save.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>

namespace {

constexpr int kBase = 200;

std::vector<Event> pollAll(LocalConnection &conn) {
  std::vector<Event> out;
  conn.poll(out);
  return out;
}

template <class T> std::vector<T> all(const std::vector<Event> &evs) {
  std::vector<T> out;
  for (const Event &e : evs)
    if (auto *t = std::get_if<T>(&e)) out.push_back(*t);
  return out;
}

bool rejected(const std::vector<Event> &evs) { return !all<CommandRejected>(evs).empty(); }

bool noticed(const std::vector<Event> &evs, const std::string &text) {
  for (const Notice &n : all<Notice>(evs))
    if (n.text == text) return true;
  return false;
}

bool chatted(const std::vector<Event> &evs, const std::string &text) {
  for (const ChatMessage &m : all<ChatMessage>(evs))
    if (m.text == text) return true;
  return false;
}

// A stone field in the sky over chunks x 0..2, z 0; the host stands on it.
struct JournalGame {
  ScopedRenderDistance rd{1};
  Game game;
  LocalConnection host, guest;
  PlayerId hid = 0, gid = 0;
  static inline const glm::vec3 kStand{4.5f, kBase + 1.0f, 8.5f};

  JournalGame() {
    game.spawner() = Spawner{};
    hid = join(host, "", Game::Role::Host);
    for (int cx = 0; cx < 3; ++cx) game.world().loadChunkSync(cx, 0);
    fill(game.world(), {0, kBase - 2, 0}, {47, kBase, 15}, BlockType::STONE);
    fill(game.world(), {0, kBase + 1, 0}, {47, kBase + 12, 15}, BlockType::AIR);
    stand(host, hid, kStand);
  }

  PlayerId join(LocalConnection &conn, std::string name, Game::Role role) {
    game.addClient(conn, role);
    conn.send(Join{std::move(name)});
    game.pump();
    auto joined = all<Joined>(pollAll(conn));
    REQUIRE(joined.size() == 1);
    return joined[0].id;
  }

  PlayerState &ps(PlayerId id) { return *game.findPlayer(id); }
  std::vector<Event> run(LocalConnection &conn, Command cmd) {
    conn.send(std::move(cmd));
    game.pump();
    return pollAll(conn);
  }
  void stand(LocalConnection &conn, PlayerId id, glm::vec3 at) {
    MovePlayer m;
    m.position = at;
    m.respawn = ps(id).respawn;
    run(conn, m);
  }
  void hold(PlayerId id, ItemId item, uint16_t n = 1) {
    ps(id).inventory.set(ps(id).selected_slot, n ? ItemStack{item, n} : ItemStack{});
  }
  // A second of game time: the journal checks once a second.
  std::vector<Event> second(LocalConnection &conn) {
    game.advance(1.0f);
    return pollAll(conn);
  }
  EntityId spawn(EntityKind kind, glm::vec3 at) {
    auto id = game.entities().spawn(kind, at);
    REQUIRE(id);
    return *id;
  }
};

} // namespace

TEST_CASE_FIXTURE(JournalGame, "feeding an animal and tilling soil are deeds") {
  EntityId woolly = spawn(EntityKind::Woolly, kStand + glm::vec3(0, 0, -2));
  hold(hid, itemForBlock(BlockType::OAK_LEAF));
  REQUIRE_FALSE(rejected(run(host, InteractEntity{woolly})));
  CHECK(ps(hid).journal.did(Deed::FedAnimal));

  const glm::ivec3 soil{6, kBase, 8};
  game.world().setBlockAt(soil, BlockType::GRASS);
  hold(hid, ItemId::WOOD_HOE);
  REQUIRE_FALSE(rejected(run(host, UseItemOn{soil})));
  CHECK(ps(hid).journal.did(Deed::Tilled));
  CHECK_FALSE(ps(hid).journal.did(Deed::Slept));
}

TEST_CASE_FIXTURE(JournalGame, "taming a pet is a deed, and the owner is sent their journal") {
  EntityId pup = spawn(EntityKind::Puppy, kStand + glm::vec3(0, 0, -2));
  hold(hid, ItemId::BERRIES, 3);
  for (int i = 0; i < 3; ++i) {
    if (i) {
      Entity *e = game.entities().find(pup);
      const glm::vec3 at = e->body.position;
      game.advance(1.05f);
      e->body.position = at;
    }
    REQUIRE_FALSE(rejected(run(host, InteractEntity{pup})));
  }
  CHECK(ps(hid).journal.did(Deed::TamedPet));
  game.advance(0.05f);
  auto states = all<JournalState>(pollAll(host));
  REQUIRE_FALSE(states.empty());
  CHECK(fromWire(states.back()).did(Deed::TamedPet));
}

TEST_CASE_FIXTURE(JournalGame, "opening a treasure chest with a key is a deed") {
  const glm::ivec3 chest{6, kBase + 1, 8};
  game.world().setBlockAt(chest, BlockType::TREASURE_CHEST);
  hold(hid, ItemId::TREASURE_KEY);
  REQUIRE_FALSE(rejected(run(host, OpenContainer{chest})));
  CHECK(ps(hid).journal.did(Deed::OpenedTreasure));
}

TEST_CASE_FIXTURE(JournalGame, "lava at the sea's level nearby is seeing the lava sea") {
  constexpr int kDeep = caves::kLavaSea - 4;
  fill(game.world(), {0, kDeep - 2, 0}, {15, kDeep, 15}, BlockType::STONE);
  fill(game.world(), {0, kDeep + 1, 0}, {15, kDeep + 6, 15}, BlockType::AIR);
  stand(host, hid, {4.5f, kDeep + 1.0f, 8.5f});
  game.world().setBlockAt({12, kDeep, 8}, BlockType::LAVA); // too far
  second(host);
  CHECK_FALSE(ps(hid).journal.did(Deed::SawLavaSea));
  game.world().setBlockAt({9, kDeep, 8}, BlockType::LAVA);
  second(host);
  CHECK(ps(hid).journal.did(Deed::SawLavaSea));
  CHECK_FALSE(ps(hid).journal.did(Deed::SawWaterfall));
}

TEST_CASE_FIXTURE(JournalGame, "lava up high isn't the lava sea, and a waterfall must be underground") {
  game.world().setBlockAt({7, kBase + 1, 8}, BlockType::LAVA);
  game.world().setBlockAt({4, kBase + 3, 10}, BlockType::WATER_FALL);
  second(host);
  CHECK_FALSE(ps(hid).journal.did(Deed::SawLavaSea));
  CHECK_FALSE(ps(hid).journal.did(Deed::SawWaterfall));
}

TEST_CASE_FIXTURE(JournalGame, "falling water nearby, deep down, is finding a waterfall") {
  constexpr int kDeep = 30;
  fill(game.world(), {0, kDeep - 2, 0}, {15, kDeep, 15}, BlockType::STONE);
  fill(game.world(), {0, kDeep + 1, 0}, {15, kDeep + 8, 15}, BlockType::AIR);
  stand(host, hid, {4.5f, kDeep + 1.0f, 8.5f});
  game.world().setBlockAt({6, kDeep + 4, 10}, BlockType::WATER_FALL);
  second(host);
  CHECK(ps(hid).journal.did(Deed::SawWaterfall));
}

TEST_CASE_FIXTURE(JournalGame, "standing in a great cavern is finding one, in worlds that have them") {
  const auto seed = g_settings.world_seed;
  const auto offset = g_settings.noise_offset;
  const auto version = g_settings.worldgen;
  g_settings.world_seed = 12345;
  g_settings.noise_offset = noiseOffsetFor(12345);
  // The first cavern cell on a line out from the origin.
  std::optional<glm::ivec3> spot;
  for (int x = 0; x < 4096 && !spot; x += 4)
    for (int y = caves::kCavernBottom + 4; y < caves::kCavernTop && !spot; y += 4)
      if (caves::isCavern({x, y, 0})) spot = glm::ivec3(x, y, 0);
  REQUIRE(spot);
  const glm::vec3 at = glm::vec3(*spot) + glm::vec3(0.5f, 0.0f, 0.5f);

  g_settings.worldgen = worldgen::kPlants; // before caverns
  stand(host, hid, at);
  second(host);
  CHECK_FALSE(ps(hid).journal.did(Deed::FoundCavern));
  g_settings.worldgen = worldgen::kCaverns;
  second(host);
  CHECK(ps(hid).journal.did(Deed::FoundCavern));

  g_settings.world_seed = seed;
  g_settings.noise_offset = offset;
  g_settings.worldgen = version;
}

TEST_CASE_FIXTURE(JournalGame, "creatures within 16 blocks are met, once a second") {
  spawn(EntityKind::Bunny, kStand + glm::vec3(10, 0, 0));
  spawn(EntityKind::Woolly, kStand + glm::vec3(30, 0, 0));
  spawn(EntityKind::Pebblefish, kStand + glm::vec3(2, 0, 0));
  second(host); // the first check only takes note
  auto evs = second(host);
  CHECK(ps(hid).journal.hasMet(EntityKind::Bunny));
  CHECK_FALSE(ps(hid).journal.hasMet(EntityKind::Woolly));
  CHECK_FALSE(ps(hid).journal.hasMet(EntityKind::Pebblefish));
}

TEST_CASE_FIXTURE(JournalGame, "a new find is noticed; what you had on joining isn't") {
  // The starter kit's glowstone isn't a journal entry, but coal is.
  run(host, GiveItem{ItemId::COAL, 1});
  CHECK_FALSE(noticed(second(host), "New in your journal: Coal"));
  run(host, GiveItem{ItemId::RAW_GLOWFIN, 1});
  auto evs = second(host);
  CHECK(noticed(evs, "New in your journal: Glowfin"));
  run(host, GiveItem{ItemId::RAW_GLOWFIN, 1});
  CHECK(all<Notice>(second(host)).empty());
}

TEST_CASE_FIXTURE(JournalGame, "filling a whole page tells everyone") {
  second(host);
  for (ItemId id : {ItemId::RAW_PEBBLEFISH, ItemId::RAW_SUNFIN, ItemId::RAW_GLOWFIN})
    run(host, GiveItem{id, 1});
  CHECK_FALSE(chatted(second(host), "Host found every fish!"));
  run(host, GiveItem{ItemId::SOGGY_BOOT, 1});
  CHECK(chatted(second(host), ps(hid).name + " found every fish!"));
}

TEST_CASE_FIXTURE(JournalGame, "creative worlds record nothing in the journal") {
  game.setMode(GameMode::Creative);
  spawn(EntityKind::Bunny, kStand + glm::vec3(3, 0, 0));
  second(host);
  second(host);
  run(host, GiveItem{ItemId::RAW_GLOWFIN, 1});
  auto evs = second(host);
  CHECK_FALSE(ps(hid).journal.hasMet(EntityKind::Bunny));
  CHECK(all<Notice>(evs).empty());
  EntityId woolly = spawn(EntityKind::Woolly, kStand + glm::vec3(0, 0, -2));
  hold(hid, itemForBlock(BlockType::OAK_LEAF));
  run(host, InteractEntity{woolly});
  CHECK(ps(hid).journal.deeds.none());
}

TEST_CASE_FIXTURE(JournalGame, "host and guest journals are saved and loaded") {
  ScopedSeed seed;
  TempDir dir;
  game.load(dir.path.string());
  gid = join(guest, "Sam", Game::Role::Guest);
  ps(hid).journal.set(Deed::Sailed);
  ps(hid).journal.meet(EntityKind::Mummy);
  ps(gid).journal.set(Deed::Slept);
  ps(gid).journal.stamps.set(2);
  const JournalProgress host_j = ps(hid).journal, guest_j = ps(gid).journal;
  REQUIRE(game.save());

  ScopedRenderDistance rd0{0};
  Game again;
  again.spawner() = Spawner{};
  REQUIRE(again.load(dir.path.string()));
  LocalConnection h2, g2;
  again.addClient(h2, Game::Role::Host);
  h2.send(Join{""});
  again.addClient(g2, Game::Role::Guest);
  g2.send(Join{"Sam"});
  again.pump();
  auto hj = all<Joined>(pollAll(h2)), gj = all<Joined>(pollAll(g2));
  REQUIRE(hj.size() == 1);
  REQUIRE(gj.size() == 1);
  CHECK(again.findPlayer(hj[0].id)->journal == host_j);
  CHECK(again.findPlayer(gj[0].id)->journal == guest_j);
}

TEST_CASE("journal.dat round-trips; none is an empty journal") {
  TempDir dir;
  JournalProgress j, back;
  CHECK_FALSE(WorldSave::loadJournal(dir.path.string(), back));
  j.set(Deed::Tilled);
  j.meet(EntityKind::CaveGrumble);
  j.stamps.set(5);
  REQUIRE(WorldSave::saveJournal(dir.path.string(), j));
  REQUIRE(WorldSave::loadJournal(dir.path.string(), back));
  CHECK(back == j);
}

TEST_CASE("a guest record from before the journal loads with an empty one") {
  TempDir dir;
  WorldSave::GuestRecord rec;
  rec.discovered = {ItemId::COAL};
  rec.journal.set(Deed::Sailed);
  REQUIRE(WorldSave::saveGuest(dir.path.string(), "Sam", rec));
  // Cut off the journal (2 + 4 + 2 bytes), the level after it (4 + 4 + 4) and
  // what came later (zones, feats, coins and enchantments: 1 + 1 + 4 + 2).
  const auto file = dir.path / "players" / "Sam.dat";
  std::filesystem::resize_file(file, std::filesystem::file_size(file) - 28);
  std::map<std::string, WorldSave::GuestRecord> out;
  REQUIRE(WorldSave::loadGuests(dir.path.string(), out));
  REQUIRE(out.count("Sam"));
  CHECK(out["Sam"].discovered == rec.discovered);
  CHECK(out["Sam"].journal == JournalProgress{});
}

namespace {
int held(const PlayerState &ps, ItemId id) {
  int n = 0;
  for (const ItemStack &s : ps.inventory.slots())
    if (s.id == id) n += s.count;
  return n;
}
void giveAll(JournalGame &g, std::initializer_list<ItemId> ids) {
  for (ItemId id : ids) g.run(g.host, GiveItem{id, 1});
}
} // namespace

TEST_CASE_FIXTURE(JournalGame, "a finished chain gives its stamp and gift once, and tells everyone") {
  second(host);
  giveAll(*this, {itemForBlock(BlockType::CRAFTING_TABLE), ItemId::WHITE_BED});
  ps(hid).journal.set(Deed::Slept);
  auto evs = second(host);
  CHECK(ps(hid).journal.stamps.test(0));
  CHECK(noticed(evs, "Journal: Settling in done! You got 8 Torches"));
  CHECK(chatted(evs, ps(hid).name + " finished Settling in!"));
  CHECK(held(ps(hid), itemForBlock(BlockType::TORCH)) == 8);
  // Never again, even with the steps still done.
  evs = second(host);
  CHECK(held(ps(hid), itemForBlock(BlockType::TORCH)) == 8);
  CHECK_FALSE(chatted(evs, ps(hid).name + " finished Settling in!"));
}

TEST_CASE_FIXTURE(JournalGame, "a gift that doesn't fit lands at your feet") {
  for (int i = 0; i < kInventorySlots; ++i) ps(hid).inventory.set(i, {ItemId::SOGGY_BOOT, 1});
  see(ps(hid).seen, itemForBlock(BlockType::CRAFTING_TABLE));
  see(ps(hid).seen, ItemId::WHITE_BED);
  ps(hid).journal.set(Deed::Slept);
  second(host);
  CHECK(ps(hid).journal.stamps.test(0));
  int dropped = 0;
  for (const auto &[id, e] : game.entities().all())
    if (e.kind == EntityKind::DroppedItem && e.item.id == itemForBlock(BlockType::TORCH))
      dropped += e.item.count;
  CHECK(dropped == 8);
}

TEST_CASE_FIXTURE(JournalGame, "an old world's finished chains pay out on joining") {
  // Seen before the journal existed: done within a second, no new-find spam.
  see(ps(hid).seen, itemForBlock(BlockType::CRAFTING_TABLE));
  for (ItemId id : {ItemId::RAW_IRON, ItemId::IRON_INGOT, ItemId::IRON_PICKAXE})
    see(ps(hid).seen, id);
  auto evs = second(host);
  CHECK(ps(hid).journal.stamps.test(1));
  CHECK_FALSE(ps(hid).journal.stamps.test(0));
  CHECK(held(ps(hid), ItemId::IRON_INGOT) == 3);
}

TEST_CASE_FIXTURE(JournalGame, "creative worlds give no stamps") {
  game.setMode(GameMode::Creative);
  see(ps(hid).seen, itemForBlock(BlockType::CRAFTING_TABLE));
  for (ItemId id : {ItemId::RAW_IRON, ItemId::IRON_INGOT, ItemId::IRON_PICKAXE})
    see(ps(hid).seen, id);
  second(host);
  CHECK(ps(hid).journal.stamps.none());
}
