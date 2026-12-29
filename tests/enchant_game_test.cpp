// Enchantments through the Game, as a client drives it. No window.
#include "doctest/doctest.h"
#include "entity/enemies.hpp"
#include "item/armor.hpp"
#include "item/bow.hpp"
#include "item/enchant.hpp"
#include "item/mining.hpp"
#include "item/tools.hpp"
#include "progress/creature_level.hpp"
#include "sim/game.hpp"
#include "sim/local_connection.hpp"
#include "test_util.hpp"
#include "world/world_save.hpp"
#include <algorithm>
#include <cmath>
#include <memory>

namespace {

std::vector<Event> pollAll(LocalConnection &conn) {
  std::vector<Event> out;
  conn.poll(out);
  return out;
}

std::string reason(const std::vector<Event> &evs) {
  for (const Event &e : evs)
    if (const auto *r = std::get_if<CommandRejected>(&e)) return r->reason;
  return "";
}

int cueCount(const std::vector<Event> &evs, Cue c) {
  int n = 0;
  for (const Event &e : evs)
    if (const auto *s = std::get_if<SoundCue>(&e)) n += s->cue == c;
  return n;
}

PlayerId joinGame(Game &game, LocalConnection &conn, Game::Role role = Game::Role::Host,
                  std::string name = "") {
  game.addClient(conn, role);
  conn.send(Join{std::move(name)});
  game.pump();
  for (const Event &e : pollAll(conn))
    if (const auto *j = std::get_if<Joined>(&e)) return j->id;
  FAIL("didn't join");
  return 0;
}

constexpr int kBoots = kArmorSlot0 + static_cast<int>(ArmorPiece::Boots);
constexpr int kChestplate = kArmorSlot0 + static_cast<int>(ArmorPiece::Chestplate);
constexpr int kSlackMs = 150; // Game::kBreakSlackMs, which is private

// A player in chunk (0,0) on a stone strip with clear air above. Fights are
// fixed to a plain middling hit, so one-in-n chances from the dice never
// come up unless a test says so.
struct MagicGame {
  ScopedWorldgen gen{worldgen::kLakes};
  ScopedRenderDistance rd{0};
  Game game;
  LocalConnection conn, other;
  PlayerId id = 0;
  int ground = 0;
  glm::vec3 me_pos;

  MagicGame() {
    game.spawner() = Spawner{};
    game.dice().fix(10);
    game.world().loadChunkSync(0, 0);
    for (int y = kChunkHeight - 1; y >= 0; --y) {
      const BlockType b = game.world().getBlockAt(glm::vec3(5.5f, y + 0.5f, 5.5f));
      if (b != BlockType::AIR && b != BlockType::WATER) { ground = y; break; }
    }
    REQUIRE(ground > 0);
    fill(game.world(), {2, ground, 1}, {9, ground, 13}, BlockType::STONE);
    fill(game.world(), {2, ground + 1, 1}, {9, ground + 5, 13}, BlockType::AIR);
    id = joinGame(game, conn);
    joinGame(game, other);
    pollAll(conn);
    me_pos = {5.5f, ground + 1.0f, 8.5f};
    moveTo(me_pos);
  }

  PlayerState &me() { return *game.findPlayer(id); }
  const Inventory &inventory() { return me().inventory; }
  ItemStack held() { return inventory().slot(me().selected_slot); }

  void moveTo(glm::vec3 pos, float yaw = -90.0f, float pitch = 0.0f) {
    conn.send(MovePlayer{pos, yaw, pitch, false, false, true});
    game.pump();
  }
  std::vector<Event> run(Command cmd) {
    conn.send(std::move(cmd));
    game.pump();
    return pollAll(conn);
  }
  void ticks(int n) {
    for (int i = 0; i < n; ++i) game.tick();
  }
  void pass(int ms) { ticks(ms / Game::kTickMs); }

  BlockType at(glm::ivec3 p) { return game.world().getBlockAt(glm::vec3(p) + 0.5f); }

  void wield(ItemStack s) { me().inventory.set(me().selected_slot, s); }
  void wield(ItemId i, Enchant e = Enchant::None, uint16_t wear = 0) { wield({i, 1, wear, e}); }

  int count(ItemId i) {
    int n = 0;
    for (const ItemStack &s : inventory().slots())
      if (s.id == i) n += s.count;
    return n;
  }
  // The stack of this item wherever it is (inventory or worn), or empty.
  ItemStack find(ItemId i) {
    for (const ItemStack &s : inventory().slots())
      if (s.id == i) return s;
    for (const ItemStack &s : inventory().armor())
      if (s.id == i) return s;
    return {};
  }

  int needMs(BlockType b, ItemStack tool) {
    const int ms = breakMs(b, tool.id, tool.enchant);
    return game.rules().xp ? minedMs(ms, miningPercent(levelFor(me().xp))) : ms;
  }
  // Start, dig for `ms`, then break.
  std::vector<Event> dig(glm::ivec3 pos, int ms) {
    run(StartBreak{pos});
    pass(ms);
    pollAll(conn);
    return run(BreakBlock{pos});
  }
  std::vector<Event> mine(glm::ivec3 pos) {
    return dig(pos, needMs(at(pos), working(held())) + Game::kTickMs);
  }

  // Ingredients for `e`, put in storage.
  void stock(Enchant e, int times = 1) {
    for (int t = 0; t < times; ++t)
      for (const Ingredient &in : enchantDef(e).needs)
        run(GiveItem{in.any_of.front(), in.count});
  }
  int ingredients(Enchant e) {
    int n = 0;
    for (const Ingredient &in : enchantDef(e).needs) n += count(in.any_of.front());
    return n;
  }

  glm::ivec3 tableAt() const { return {3, ground + 1, 8}; }
  void table() { game.world().setBlockAt(tableAt(), BlockType::ENCHANTING_TABLE); }
};

// With a creature to hit, two blocks in front.
struct MagicFight : MagicGame {
  EntityId target = 0;
  glm::vec3 spot;

  MagicFight() {
    spot = me_pos + glm::vec3(0, 0, -2);
    auto t = game.entities().spawn(EntityKind::TestCreature, spot);
    REQUIRE(t);
    target = *t;
    creature()->health = 100;
  }
  Entity *creature() { return game.entities().find(target); }

  // What one blow of `damage` takes off at our level.
  int dealt(int damage) {
    return std::max(1, (99 + damage * meleePercent(levelFor(me().xp))) / 100);
  }
  std::vector<Event> hit() {
    creature()->damage_carry = 99;
    return run(AttackEntity{target});
  }
  // Holds the creature still while time passes.
  void hold(int n) {
    for (int i = 0; i < n; ++i) {
      if (Entity *e = creature()) {
        e->body.position = spot;
        e->body.velocity = glm::vec3(0.0f);
      }
      game.tick();
    }
  }

  std::vector<const Entity *> arrows() {
    std::vector<const Entity *> out;
    for (const auto &[eid, e] : game.entities().all())
      if (e.kind == EntityKind::Arrow) out.push_back(&e);
    return out;
  }
  // Draws the held bow all the way, at the creature's middle.
  void draw() {
    me().inventory.set(me().selected_slot == 1 ? 2 : 1, {ItemId::ARROW, 8});
    const glm::vec3 d =
        spot + glm::vec3(0, creature()->body.height / 2, 0) - me().eyePosition();
    moveTo(me_pos, glm::degrees(std::atan2(d.z, d.x)),
           glm::degrees(std::atan2(d.y, std::hypot(d.x, d.z))));
    run(DrawBow{});
    hold(1200 / Game::kTickMs);
    pollAll(conn);
  }
  void flight() {
    creature()->damage_carry = 99;
    for (int i = 0; i < 20 && !arrows().empty(); ++i) game.tick();
    REQUIRE(arrows().empty());
  }
};

// Enemies pressed against the player at midnight.
struct MagicEnemy : MagicGame {
  ScopedDifficulty difficulty{Difficulty::Normal};
  std::vector<EntityId> foes;

  MagicEnemy() {
    fill(game.world(), {2, ground + 1, 1}, {9, kChunkHeight - 1, 13}, BlockType::AIR);
    run(SetTimeOfDay{0.0f});
  }
  void wear(ItemStack chest) { me().inventory.set(kChestplate, chest); }
  EntityId spawn(float dx, float dz, int health) {
    auto e = game.entities().spawn(EntityKind::CaveGrumble, me_pos + glm::vec3(dx, 0, dz));
    REQUIRE(e);
    foes.push_back(*e);
    game.entities().find(*e)->health = health;
    return *e;
  }
  // One tick with everyone held where they are, ready to strike.
  void blow(bool ready = true) {
    moveTo(me_pos);
    for (size_t i = 0; i < foes.size(); ++i)
      if (Entity *e = game.entities().find(foes[i])) {
        e->body.position = me_pos + glm::vec3(0.1f * i, 0.0f, -0.7f);
        e->body.velocity = glm::vec3(0.0f);
        if (ready) e->attack_cooldown_ms = 0;
      }
    game.advance(Game::kTickSeconds);
  }
  int health() { return me().vitals.health(); }
};

} // namespace

// ─── The table ─────────────────────────────────────────────────────────

TEST_CASE_FIXTURE(MagicGame, "enchant: needs an Enchanting Table in reach") {
  stock(Enchant::Fire);
  wield(ItemId::IRON_SWORD);
  const int slot = me().selected_slot, had = ingredients(Enchant::Fire);
  CHECK(reason(run(EnchantItem{slot, Enchant::Fire})) ==
        "enchant: needs an Enchanting Table nearby");
  CHECK(held().enchant == Enchant::None);
  CHECK(ingredients(Enchant::Fire) == had);

  game.world().setBlockAt({5, ground + 1, 8 + 20}, BlockType::ENCHANTING_TABLE);
  CHECK(reason(run(EnchantItem{slot, Enchant::Fire})) ==
        "enchant: needs an Enchanting Table nearby");

  table();
  CHECK(Game::enchantingTableWithinReach(game.world(), me().eyePosition()));
  const auto evs = run(EnchantItem{slot, Enchant::Fire});
  CHECK(reason(evs) == "");
  CHECK(held().enchant == Enchant::Fire);
  CHECK(ingredients(Enchant::Fire) == 0);
  CHECK(cueCount(evs, Cue::Enchanted) == 1);
  CHECK(cueCount(pollAll(other), Cue::Enchanted) == 0); // the owner's alone
  bool told = false;
  for (const Event &e : evs)
    if (const auto *inv = std::get_if<InventoryContents>(&e))
      told = inv->slots[slot].enchant == Enchant::Fire;
  CHECK(told);
}

TEST_CASE_FIXTURE(MagicGame, "enchant: survival needs every ingredient seen first") {
  table();
  wield(ItemId::IRON_SWORD);
  const int slot = me().selected_slot;
  CHECK(reason(run(EnchantItem{slot, Enchant::Fire})) ==
        "enchant: you haven't discovered that yet");
  stock(Enchant::Fire);
  CHECK(reason(run(EnchantItem{slot, Enchant::Fire})) == "");
  CHECK(held().enchant == Enchant::Fire);
}

TEST_CASE_FIXTURE(MagicGame, "enchant: creative knows them all and pays nothing") {
  table();
  game.setMode(GameMode::Creative);
  wield(ItemId::IRON_SWORD);
  const Inventory before = inventory();
  CHECK(reason(run(EnchantItem{me().selected_slot, Enchant::Frost})) == "");
  CHECK(held().enchant == Enchant::Frost);
  for (int i = 0; i < kInventorySlots; ++i)
    if (i != me().selected_slot) CHECK(inventory().slot(i) == before.slot(i));
  CHECK(reason(run(EnchantItem{me().selected_slot, Enchant::Frost})) == "enchant: that won't work");
}

TEST_CASE_FIXTURE(MagicGame, "enchant: bad requests are refused and cost nothing") {
  table();
  stock(Enchant::Fire);
  wield(ItemId::IRON_PICKAXE);
  const int had = ingredients(Enchant::Fire);
  CHECK(reason(run(EnchantItem{me().selected_slot, Enchant::Fire})) == "enchant: that won't work");
  for (int slot : {-1, 40, 99, 105, 1000})
    CHECK(reason(run(EnchantItem{slot, Enchant::Fire})) == "enchant: that won't work");
  CHECK(reason(run(EnchantItem{0, Enchant::None})) == "enchant: no such enchantment");
  CHECK(reason(run(EnchantItem{0, static_cast<Enchant>(200)})) == "enchant: no such enchantment");
  CHECK(ingredients(Enchant::Fire) == had);
}

TEST_CASE_FIXTURE(MagicGame, "enchant: the dead can't") {
  table();
  stock(Enchant::Fire);
  wield(ItemId::IRON_SWORD);
  const int had = ingredients(Enchant::Fire);
  me().vitals.damage(10000);
  REQUIRE(me().vitals.dead());
  run(EnchantItem{me().selected_slot, Enchant::Fire});
  CHECK(held().enchant == Enchant::None);
  CHECK(ingredients(Enchant::Fire) == had);
}

TEST_CASE_FIXTURE(MagicGame, "enchant: GiveItem gives it enchanted, but only where it fits") {
  CHECK(reason(run(GiveItem{ItemId::IRON_SWORD, 1, Enchant::Fire})) == "");
  CHECK(find(ItemId::IRON_SWORD).enchant == Enchant::Fire);
  CHECK(reason(run(GiveItem{ItemId::STICKS, 1, Enchant::Fire})) ==
        "give: that enchantment doesn't go on that");
  CHECK(count(ItemId::STICKS) == 0);
}

// ─── Fire and Frost ────────────────────────────────────────────────────

TEST_CASE_FIXTURE(MagicFight, "enchant: Fire sets a creature alight for five seconds") {
  wield(ItemId::IRON_SWORD, Enchant::Fire);
  hit();
  const int after = 100 - dealt(attackDamage(ItemId::IRON_SWORD));
  CHECK(creature()->health == after);
  CHECK(creature()->burning_ms == kEnchantBurnMs);
  hold(5000 / Game::kTickMs + 2);
  CHECK(creature()->health == after - 5);
  CHECK(creature()->burning_ms <= 0);
  hold(2000 / Game::kTickMs);
  CHECK(creature()->health == after - 5);
}

TEST_CASE_FIXTURE(MagicFight, "enchant: a Fire ruby sword burns longer than either") {
  wield(ItemId::RUBY_SWORD, Enchant::Fire);
  hit();
  const int after = creature()->health;
  CHECK(creature()->burning_ms == Game::kBurnMs + kEnchantBurnMs);
  hold((Game::kBurnMs + kEnchantBurnMs) / Game::kTickMs + 2);
  CHECK(creature()->health == after - (Game::kBurnMs + kEnchantBurnMs) / 1000);
}

TEST_CASE_FIXTURE(MagicFight, "enchant: a missed swing neither burns nor chills") {
  game.dice().fix(1);
  for (Enchant e : {Enchant::Fire, Enchant::Frost}) {
    wield(ItemId::IRON_SWORD, e);
    hit();
    CHECK(creature()->health == 100);
    CHECK(creature()->burning_ms <= 0);
    CHECK(creature()->chill_ms == 0);
    hold(20);
  }
}

TEST_CASE_FIXTURE(MagicFight, "enchant: a fire sword's finishing burn is still your kill") {
  game.entities().remove(target);
  target = *game.entities().spawn(EntityKind::CaveGrumble, spot);
  wield(ItemId::IRON_SWORD, Enchant::Fire);
  creature()->health = dealt(attackDamage(ItemId::IRON_SWORD)) + 5; // the last burn point
  const uint32_t xp = me().xp;
  hit();
  REQUIRE(creature());
  hold(6000 / Game::kTickMs);
  CHECK_FALSE(creature());
  CHECK(me().xp > xp);
}

TEST_CASE_FIXTURE(MagicFight, "enchant: Frost hits harder, chills with one sound, and wears off") {
  wield(ItemId::IRON_SWORD, Enchant::Frost);
  auto evs = hit();
  CHECK(creature()->health == 100 - dealt(attackDamage(ItemId::IRON_SWORD) + kFrostPoints));
  CHECK(creature()->chill_ms > kChillMs - 2 * Game::kTickMs);
  CHECK(creature()->burning_ms <= 0);
  CHECK(cueCount(evs, Cue::Chill) == 1);

  // Seen by whoever is near.
  pollAll(other);
  other.send(MovePlayer{me_pos + glm::vec3(1, 0, 0), 0, 0, false, false, true});
  game.pump();
  pollAll(other);
  hold(1);
  bool chilled = false;
  Enchant seen_held = Enchant::None;
  for (const Event &e : pollAll(other))
    if (const auto *snap = std::get_if<EntitySnapshot>(&e)) {
      for (const EntityView &v : snap->entities)
        if (v.id == target) chilled = v.chilled;
      for (const PlayerView &p : snap->players)
        if (p.id == id) seen_held = p.held_enchant;
    }
  CHECK(chilled);
  CHECK(seen_held == Enchant::Frost);

  hold(20); // past the cooldown
  CHECK(cueCount(hit(), Cue::Chill) == 0); // already chilled: no second sound
  CHECK(creature()->chill_ms > kChillMs - 2 * Game::kTickMs); // and renewed
  hold(kChillMs / Game::kTickMs + 1);
  CHECK(creature()->chill_ms == 0);
}

TEST_CASE_FIXTURE(MagicEnemy, "enchant: a chilled creature walks at half speed, then recovers") {
  fill(game.world(), {2, ground, 1}, {9, ground, 15}, BlockType::STONE);
  const EntityId walker = spawn(0.0f, -6.0f, 50);
  // Its fastest step over a while, starting each look from the same place.
  auto speed = [&] {
    float best = 0.0f;
    for (int i = 0; i < 20; ++i) {
      Entity *e = game.entities().find(walker);
      e->body.position = me_pos + glm::vec3(0, 0, -6);
      e->shoved_ms = 0;
      game.tick();
      best = std::max(best, std::hypot(e->body.velocity.x, e->body.velocity.z));
    }
    return best;
  };
  const float usual = speed();
  REQUIRE(usual > 0.5f);
  game.entities().find(walker)->chill_ms = kChillMs;
  CHECK(speed() == doctest::Approx(usual * kChillSpeed).epsilon(0.05));
  ticks(kChillMs / Game::kTickMs);
  CHECK(speed() == doctest::Approx(usual).epsilon(0.05));
}

TEST_CASE_FIXTURE(MagicFight, "enchant: a fire bow's arrow burns, and carries the look of it") {
  wield(ItemId::BOW, Enchant::Fire);
  draw();
  run(FireBow{});
  REQUIRE(arrows().size() == 1);
  CHECK(arrows()[0]->arrow_enchant == Enchant::Fire);
  CHECK(arrows()[0]->arrow_points == arrowPoints(1.0f));
  flight();
  REQUIRE(creature());
  CHECK(creature()->health < 100);
  CHECK(creature()->burning_ms > kEnchantBurnMs - 1000);
  CHECK(creature()->chill_ms == 0);
}

TEST_CASE_FIXTURE(MagicFight, "enchant: a frost bow's arrow hits harder and chills") {
  wield(ItemId::BOW, Enchant::Frost);
  draw();
  run(FireBow{});
  REQUIRE(arrows().size() == 1);
  CHECK(arrows()[0]->arrow_points == arrowPoints(1.0f) + kFrostPoints);
  flight();
  CHECK(creature()->health == 100 - dealt(arrowPoints(1.0f) + kFrostPoints));
  CHECK(creature()->chill_ms > 0);
  CHECK(creature()->burning_ms <= 0);
}

TEST_CASE_FIXTURE(MagicFight, "enchant: the arrow takes the bow's enchantment as it leaves") {
  wield(ItemId::BOW); // drawn plain
  draw();
  wield(ItemId::BOW, Enchant::Fire);
  run(FireBow{});
  REQUIRE(arrows().size() == 1);
  wield(ItemId::BOW, Enchant::Frost); // changed while it flies
  flight();
  CHECK(creature()->burning_ms > 0);
  CHECK(creature()->chill_ms == 0);
}

TEST_CASE_FIXTURE(MagicFight, "enchant: a fire bow's last shot still burns as the bow wears out") {
  const int uses = usesOf(ItemId::BOW);
  wield(ItemId::BOW, Enchant::Fire, static_cast<uint16_t>(uses - 1));
  draw();
  run(FireBow{});
  CHECK(held() == ItemStack{ItemId::BOW, 1, static_cast<uint16_t>(uses), Enchant::Fire});
  flight();
  CHECK(creature()->burning_ms > 0);
}

// ─── Paydirt ───────────────────────────────────────────────────────────

namespace {

constexpr int kOres = 48;

struct MagicMine : MagicGame {
  glm::ivec3 cell(int i) const { return {3 + i % 6, ground + 1 + i / 24, 4 + i / 6 % 4}; }

  // Mines that many of a block with `tool`, natural or put there.
  void dig48(BlockType b, ItemStack tool, bool placed) {
    for (int i = 0; i < kOres; ++i) {
      if (placed) game.world().setBlockAt(cell(i), b);
      else fill(game.world(), cell(i), cell(i), b);
    }
    for (int i = 0; i < kOres; ++i) {
      wield(tool);
      mine(cell(i));
      REQUIRE(at(cell(i)) == BlockType::AIR);
    }
  }
};

} // namespace

TEST_CASE_FIXTURE(MagicMine, "enchant: Paydirt often gets one more from natural ore") {
  dig48(BlockType::COAL_ORE, {ItemId::STONE_PICKAXE, 1, 0, Enchant::Paydirt}, false);
  CHECK(count(ItemId::COAL) >= kOres + 10); // half the time, over 48
  CHECK(count(ItemId::COAL) <= kOres + 38);
}

TEST_CASE_FIXTURE(MagicMine, "enchant: Paydirt gets nothing extra from ore that was put there") {
  dig48(BlockType::COAL_ORE, {ItemId::STONE_PICKAXE, 1, 0, Enchant::Paydirt}, true);
  CHECK(count(ItemId::COAL) == kOres);
}

TEST_CASE_FIXTURE(MagicMine, "enchant: Paydirt gets nothing extra from natural stone") {
  dig48(BlockType::STONE, {ItemId::STONE_PICKAXE, 1, 0, Enchant::Paydirt}, false);
  CHECK(count(itemForBlock(BlockType::COBBLESTONE)) == kOres);
}

TEST_CASE_FIXTURE(MagicMine, "enchant: a plain pickaxe, or a Swift one, gets one each") {
  dig48(BlockType::COAL_ORE, {ItemId::STONE_PICKAXE, 1, 0, Enchant::Swift}, false);
  CHECK(count(ItemId::COAL) == kOres);
}

// ─── Swift ─────────────────────────────────────────────────────────────

TEST_CASE_FIXTURE(MagicGame, "enchant: Swift's break time is what the Game accepts") {
  const ItemStack fast{ItemId::IRON_PICKAXE, 1, 0, Enchant::Swift}, plain{ItemId::IRON_PICKAXE, 1};
  const BlockType b = BlockType::OBSIDIAN;
  CHECK(breakMs(b, fast.id, fast.enchant) == breakMs(b, plain.id) * 100 / kSwiftPercent);
  const glm::ivec3 p{5, ground + 1, 6};
  game.world().setBlockAt(p, b);

  wield(fast);
  const int quick = needMs(b, fast);
  CHECK(reason(dig(p, quick - kSlackMs - 2 * Game::kTickMs)) != "");
  CHECK(at(p) == b);

  wield(plain); // the same wait isn't long enough for a plain one
  CHECK(reason(dig(p, quick + Game::kTickMs)) != "");
  CHECK(at(p) == b);

  wield(fast);
  CHECK(reason(dig(p, quick + Game::kTickMs)) == "");
  CHECK(at(p) == BlockType::AIR);
}

TEST_CASE("enchant: Swift only speeds the tool's own work") {
  CHECK(breakMs(BlockType::DIRT, ItemId::IRON_PICKAXE, Enchant::Swift) ==
        breakMs(BlockType::DIRT, ItemId::IRON_PICKAXE));
  CHECK(breakMs(BlockType::DIRT, ItemId::IRON_SHOVEL, Enchant::Swift) <
        breakMs(BlockType::DIRT, ItemId::IRON_SHOVEL));
  CHECK(breakMs(BlockType::OAK_LOG, ItemId::IRON_AXE, Enchant::Swift) <
        breakMs(BlockType::OAK_LOG, ItemId::IRON_AXE));
  CHECK(breakMs(BlockType::BEDROCK, ItemId::IRON_PICKAXE, Enchant::Swift) == -1);
}

// ─── Sturdy ────────────────────────────────────────────────────────────

TEST_CASE_FIXTURE(MagicFight, "enchant: Sturdy's lucky use costs nothing, the rest do") {
  wield(ItemId::IRON_SWORD, Enchant::Sturdy);
  hit(); // dice on 10: unlucky
  CHECK(held().wear == 1);
  hold(20);
  game.dice().fix(20);
  hit();
  CHECK(held().wear == 1);
  CHECK(held().enchant == Enchant::Sturdy);
}

TEST_CASE_FIXTURE(MagicMine, "enchant: Sturdy wears about half as fast") {
  game.dice().fix(std::nullopt);
  wield({ItemId::STONE_PICKAXE, 1, 0, Enchant::Sturdy});
  for (int i = 0; i < kOres; ++i) {
    fill(game.world(), cell(i), cell(i), BlockType::STONE);
    mine(cell(i));
    REQUIRE(at(cell(i)) == BlockType::AIR);
  }
  CHECK(held().wear >= 10);
  CHECK(held().wear <= 38);
}

TEST_CASE_FIXTURE(MagicMine, "enchant: a Sturdy wooden tool lasts longer than its uses, then wears out") {
  game.dice().fix(std::nullopt);
  game.setMode(GameMode::Survival);
  const int uses = usesOf(ItemId::WOOD_SHOVEL);
  wield({ItemId::WOOD_SHOVEL, 1, 0, Enchant::Sturdy});
  int digs = 0;
  const glm::ivec3 p{5, ground + 1, 6};
  while (!wornOut(held()) && digs < uses * 6) {
    fill(game.world(), p, p, BlockType::DIRT);
    mine(p);
    REQUIRE(at(p) == BlockType::AIR);
    // Keep the dirt from piling up in the pack.
    for (int i = 0; i < kInventorySlots; ++i)
      if (inventory().slot(i).id == itemForBlock(BlockType::DIRT)) me().inventory.set(i, {});
    ++digs;
  }
  CHECK(held() == ItemStack{ItemId::WOOD_SHOVEL, 1, static_cast<uint16_t>(uses), Enchant::Sturdy});
  CHECK(digs > uses * 13 / 10);
  CHECK(digs < uses * 3);
}

// ─── Bounty ────────────────────────────────────────────────────────────

namespace {

struct MagicFarm : MagicGame {
  glm::ivec3 crop() const { return {5, ground + 1, 6}; }
  int reap(BlockType stage) {
    game.world().setBlockAt(crop() - glm::ivec3(0, 1, 0), BlockType::FARMLAND_WET);
    game.world().setBlockAt(crop(), stage);
    const int before = count(ItemId::WHEAT);
    mine(crop());
    REQUIRE(at(crop()) == BlockType::AIR);
    return count(ItemId::WHEAT) - before;
  }
};

} // namespace

TEST_CASE_FIXTURE(MagicFarm, "enchant: Bounty adds one to a ripe crop, hoe in hand only") {
  wield(ItemId::WOOD_HOE, Enchant::Bounty);
  CHECK(reap(BlockType::WHEAT_3) == 2);
  CHECK(held() == ItemStack{ItemId::WOOD_HOE, 1, 0, Enchant::Bounty}); // picking doesn't wear it
  CHECK(reap(BlockType::WHEAT_2) == 0);
  CHECK(reap(BlockType::WHEAT_0) == 0);

  const int slot = me().selected_slot;
  run(SelectSlot{slot == 4 ? 5 : 4}); // the hoe is carried, not held
  CHECK(reap(BlockType::WHEAT_3) == 1);
  run(SelectSlot{slot});
  wield(ItemId::WOOD_HOE);
  CHECK(reap(BlockType::WHEAT_3) == 1);
}

// ─── Featherlight ──────────────────────────────────────────────────────

namespace {

struct MagicFall : MagicGame {
  // How much health a fall from `height` costs.
  int fall(float height) {
    me().vitals.reset();
    const int before = me().vitals.health();
    auto move = [&](float y, bool ground_) {
      MovePlayer m{{20.5f, y, 20.5f}, 0, 0, false, false, ground_};
      m.respawn = me().respawn;
      run(m);
    };
    move(100.0f + height, true);
    move(100.0f + height - 0.1f, false);
    move(100.0f, true);
    return before - me().vitals.health();
  }
};

} // namespace

TEST_CASE_FIXTURE(MagicFall, "enchant: Featherlight boots halve a fall, only when worn") {
  const int bare = fall(7.0f);
  REQUIRE(bare > 0);
  me().inventory.set(5, {ItemId::IRON_BOOTS, 1, 0, Enchant::FeatherFall});
  wield(ItemId::IRON_BOOTS, Enchant::FeatherFall);
  CHECK(fall(7.0f) == bare);
  wield({});
  me().inventory.set(kBoots, {ItemId::IRON_BOOTS, 1});
  CHECK(fall(7.0f) == bare);
  me().inventory.set(kBoots, {ItemId::IRON_BOOTS, 1, 0, Enchant::FeatherFall});
  CHECK(fall(7.0f) == bare / 2);
  CHECK(inventory().slot(kBoots).wear == 0);
}

// ─── Thorny ────────────────────────────────────────────────────────────

TEST_CASE_FIXTURE(MagicEnemy, "enchant: Thorny pricks what hits you, only from the chestplate slot") {
  spawn(0, -0.7f, 50);
  wield(ItemId::DIAMOND_CHESTPLATE, Enchant::Thorns); // carried, not worn
  blow();
  CHECK(game.entities().find(foes[0])->health == 50);
  wear({ItemId::DIAMOND_CHESTPLATE, 1, 0, Enchant::Thorns});
  const int before = health();
  blow();
  CHECK(health() < before);
  CHECK(game.entities().find(foes[0])->health == 50 - kThornsDamage);
  CHECK(game.entities().find(foes[0])->last_hit_by == id);
  blow(false); // no blow, no prick
  CHECK(game.entities().find(foes[0])->health == 50 - kThornsDamage);
}

TEST_CASE_FIXTURE(MagicEnemy, "enchant: Thorny kills several attackers at once, and credits you") {
  wear({ItemId::DIAMOND_CHESTPLATE, 1, 0, Enchant::Thorns});
  for (int i = 0; i < 4; ++i) spawn(0.1f * i, -0.7f, i == 3 ? 50 : kThornsDamage);
  me().vitals.reset();
  const uint32_t xp = me().xp;
  blow();
  REQUIRE_FALSE(me().vitals.dead());
  for (int i = 0; i < 3; ++i) CHECK_FALSE(game.entities().find(foes[i]));
  REQUIRE(game.entities().find(foes[3]));
  CHECK(game.entities().find(foes[3])->health == 50 - kThornsDamage);
  CHECK(me().xp > xp);
  blow(); // and the game carries on
  CHECK(game.entities().find(foes[3])->health == 50 - 2 * kThornsDamage);
}

TEST_CASE_FIXTURE(MagicEnemy, "enchant: Thorny stops once the chestplate is spent") {
  const int points = armorPoints(ItemId::IRON_CHESTPLATE);
  wear({ItemId::IRON_CHESTPLATE, 1, static_cast<uint16_t>(points - 1), Enchant::Thorns});
  spawn(0, -0.7f, 50);
  blow(); // the last point
  CHECK(inventory().slot(kChestplate).wear == points);
  CHECK(game.entities().find(foes[0])->health == 50 - kThornsDamage);
  me().vitals.reset();
  blow();
  CHECK(game.entities().find(foes[0])->health == 50 - kThornsDamage);
  CHECK(inventory().slot(kChestplate).enchant == Enchant::Thorns); // still on, for mending
}

// ─── Keeping it ────────────────────────────────────────────────────────

TEST_CASE_FIXTURE(MagicGame, "enchant: dropping and picking up keeps it") {
  wield(ItemId::IRON_SWORD, Enchant::Frost, 9);
  run(DropItem{true});
  REQUIRE(find(ItemId::IRON_SWORD).empty());
  other.send(MovePlayer{me_pos + glm::vec3(2, 0, 2), 0, 0, false, false, true});
  game.pump();
  pollAll(other);
  ticks(1);
  Enchant seen = Enchant::None;
  for (const Event &e : pollAll(other))
    if (const auto *snap = std::get_if<EntitySnapshot>(&e))
      for (const EntityView &v : snap->entities)
        if (v.item == ItemId::IRON_SWORD) seen = v.enchant;
  CHECK(seen == Enchant::Frost);
  ticks(40); // lands
  for (auto &[eid, e] : game.entities().all())
    if (e.kind == EntityKind::DroppedItem) e.body.position = me_pos;
  ticks(Game::kThrowDropDelayMs / Game::kTickMs + 4);
  CHECK(find(ItemId::IRON_SWORD) == ItemStack{ItemId::IRON_SWORD, 1, 9, Enchant::Frost});
}

TEST_CASE_FIXTURE(MagicGame, "enchant: two dropped swords don't merge into one") {
  for (Enchant e : {Enchant::Fire, Enchant::None}) {
    wield(ItemId::IRON_SWORD, e);
    run(DropItem{true});
  }
  ticks(40);
  for (auto &[eid, e] : game.entities().all())
    if (e.kind == EntityKind::DroppedItem) e.body.position = me_pos;
  ticks(Game::kThrowDropDelayMs / Game::kTickMs + 4);
  int fire = 0, plain = 0;
  for (const ItemStack &s : inventory().slots())
    if (s.id == ItemId::IRON_SWORD) (s.enchant == Enchant::Fire ? fire : plain) += s.count;
  CHECK(fire == 1);
  CHECK(plain == 1);
}

TEST_CASE_FIXTURE(MagicGame, "enchant: a chest keeps it, and swaps two swords that differ") {
  const glm::ivec3 pos{5, ground + 1, 6};
  game.world().setBlockAt(pos, BlockType::CHEST);
  wield(ItemId::IRON_SWORD, Enchant::Fire, 4);
  const int slot = me().selected_slot;
  REQUIRE(reason(run(OpenContainer{pos})) == "");
  CHECK(reason(run(MoveItems{slot, kContainerSlot0, 0})) == "");
  CHECK(held().empty());
  wield(ItemId::IRON_SWORD, Enchant::Frost);
  const auto evs = run(MoveItems{slot, kContainerSlot0, 0});
  CHECK(reason(evs) == "");
  CHECK(held() == ItemStack{ItemId::IRON_SWORD, 1, 4, Enchant::Fire});
  bool shown = false;
  for (const Event &e : evs)
    if (const auto *v = std::get_if<ContainerView>(&e))
      shown = v->slots.at(0) == ItemStack{ItemId::IRON_SWORD, 1, 0, Enchant::Frost};
  CHECK(shown);
}

TEST_CASE_FIXTURE(MagicGame, "enchant: moving to the armor slot and back keeps it") {
  me().inventory.set(3, {ItemId::IRON_CHESTPLATE, 1, 2, Enchant::Thorns});
  run(MoveItems{3, kChestplate, 0});
  CHECK(inventory().slot(kChestplate) ==
        ItemStack{ItemId::IRON_CHESTPLATE, 1, 2, Enchant::Thorns});
  run(MoveItems{kChestplate, 3, 0});
  CHECK(inventory().slot(3).enchant == Enchant::Thorns);
}

TEST_CASE_FIXTURE(MagicGame, "enchant: death and respawn keep it") {
  wield(ItemId::IRON_SWORD, Enchant::Fire);
  me().inventory.set(kBoots, {ItemId::IRON_BOOTS, 1, 0, Enchant::FeatherFall});
  me().vitals.damage(10000);
  REQUIRE(me().vitals.dead());
  pass(Game::kRespawnDelayMs + 500);
  REQUIRE_FALSE(me().vitals.dead());
  CHECK(held().enchant == Enchant::Fire);
  CHECK(inventory().slot(kBoots).enchant == Enchant::FeatherFall);
}

TEST_CASE_FIXTURE(MagicGame, "enchant: the host, a guest and a chest keep theirs over a save and load") {
  ScopedSeed seed;
  TempDir dir;
  game.load(dir.path.string()); // nothing there yet: binds the dir
  wield(ItemId::IRON_SWORD, Enchant::Fire, 7);
  const int slot = me().selected_slot;
  me().inventory.set(kChestplate, {ItemId::IRON_CHESTPLATE, 1, 3, Enchant::Thorns});
  LocalConnection guest;
  const PlayerId bea = joinGame(game, guest, Game::Role::Guest, "Bea");
  game.findPlayer(bea)->inventory.set(9, {ItemId::BOW, 1, 2, Enchant::Frost});
  game.findPlayer(bea)->inventory.set(kBoots, {ItemId::GOLD_BOOTS, 1, 0, Enchant::FeatherFall});

  const glm::ivec3 pos{5, ground + 1, 6};
  REQUIRE(at(pos) == BlockType::AIR);
  game.world().setBlockAt(pos, BlockType::CHEST);
  run(OpenContainer{pos});
  me().inventory.set(20, {ItemId::STONE_HOE, 1, 1, Enchant::Bounty});
  REQUIRE(reason(run(MoveItems{20, kContainerSlot0 + 3, 0})) == "");
  run(Save{});

  Game loaded;
  loaded.spawner() = Spawner{};
  REQUIRE(loaded.load(dir.path.string()));
  loaded.world().loadChunkSync(0, 0);
  LocalConnection host, again;
  const PlayerId h = joinGame(loaded, host);
  CHECK(loaded.findPlayer(h)->inventory.slot(slot) ==
        ItemStack{ItemId::IRON_SWORD, 1, 7, Enchant::Fire});
  CHECK(loaded.findPlayer(h)->inventory.slot(kChestplate) ==
        ItemStack{ItemId::IRON_CHESTPLATE, 1, 3, Enchant::Thorns});
  const PlayerId b = joinGame(loaded, again, Game::Role::Guest, "Bea");
  CHECK(loaded.findPlayer(b)->inventory.slot(9) ==
        ItemStack{ItemId::BOW, 1, 2, Enchant::Frost});
  CHECK(loaded.findPlayer(b)->inventory.slot(kBoots).enchant == Enchant::FeatherFall);
  host.send(MovePlayer{me_pos, -90.0f, 0.0f, false, false, true});
  host.send(OpenContainer{pos});
  loaded.pump();
  bool found = false;
  for (const Event &e : pollAll(host))
    if (const auto *v = std::get_if<ContainerView>(&e))
      found = v->slots.at(3) == ItemStack{ItemId::STONE_HOE, 1, 1, Enchant::Bounty};
  CHECK(found);
}

// ─── The Enchanting Table block ────────────────────────────────────────

TEST_CASE_FIXTURE(MagicGame, "enchant: the table is crafted, placed, saved as id 255 and broken by hand") {
  ScopedSeed seed;
  TempDir dir;
  game.load(dir.path.string());
  const ItemId item = itemForBlock(BlockType::ENCHANTING_TABLE);
  game.world().setBlockAt({3, ground + 1, 7}, BlockType::CRAFTING_TABLE);
  const auto recipe = std::find_if(recipes().begin(), recipes().end(),
                                   [&](const Recipe &r) { return r.makes.id == item; });
  REQUIRE(recipe != recipes().end());
  for (const Ingredient &in : recipe->needs)
    run(GiveItem{in.any_of.front(), in.count});
  CHECK(reason(run(Craft{static_cast<uint16_t>(recipe - recipes().begin()), false})) == "");
  REQUIRE(count(item) == 1);

  int slot = -1;
  for (int i = 0; i < kHotbarSlots; ++i)
    if (inventory().slot(i).id == item) slot = i;
  REQUIRE(slot >= 0);
  run(SelectSlot{slot});
  const glm::ivec3 p{5, ground + 1, 6};
  CHECK(reason(run(PlaceBlock{p})) == "");
  REQUIRE(at(p) == BlockType::ENCHANTING_TABLE);
  CHECK(count(item) == 0);

  run(Save{});
  WorldEdits edits;
  REQUIRE(WorldSave::loadEdits(dir.path.string(), edits));
  const uint32_t index = p.x + kChunkWidth * (p.z + kChunkDepth * p.y);
  CHECK(edits.at({0, 0}).at(index) == 255);
  {
    Game loaded;
    REQUIRE(loaded.load(dir.path.string()));
    loaded.world().loadChunkSync(0, 0);
    CHECK(loaded.world().getBlockAt(glm::vec3(p) + 0.5f) == BlockType::ENCHANTING_TABLE);
  }

  wield({});
  CHECK(reason(mine(p)) == "");
  CHECK(at(p) == BlockType::AIR);
  CHECK(count(item) == 1);
}

// ─── Wearing out and mending ───────────────────────────────────────────

namespace {

ItemStack spent(ItemId i, Enchant e) { return {i, 1, static_cast<uint16_t>(usesOf(i)), e}; }
ItemStack lastUse(ItemId i, Enchant e) {
  return {i, 1, static_cast<uint16_t>(usesOf(i) - 1), e};
}

template <class T> int events(const std::vector<Event> &evs) {
  int n = 0;
  for (const Event &e : evs) n += std::holds_alternative<T>(e);
  return n;
}

} // namespace

TEST_CASE_FIXTURE(MagicFight, "enchant: the last use keeps an enchanted sword, with a notice") {
  wield(lastUse(ItemId::IRON_SWORD, Enchant::Fire));
  const auto evs = hit();
  CHECK(held() == spent(ItemId::IRON_SWORD, Enchant::Fire));
  CHECK(events<Notice>(evs) == 1);
  CHECK(events<ToolBroke>(evs) == 0);
  CHECK(cueCount(evs, Cue::ToolSnap) == 1);
  CHECK(creature()->burning_ms > 0); // that last blow still counted
}

TEST_CASE_FIXTURE(MagicFight, "enchant: a plain tool still breaks") {
  wield(lastUse(ItemId::IRON_SWORD, Enchant::None));
  const auto evs = hit();
  CHECK(held().empty());
  CHECK(events<ToolBroke>(evs) == 1);
  CHECK(events<Notice>(evs) == 0);
}

TEST_CASE_FIXTURE(MagicFight, "enchant: a worn-out sword hits like a bare hand, with no magic") {
  for (auto [item, e] : {std::pair{ItemId::DIAMOND_SWORD, Enchant::Fire},
                         std::pair{ItemId::RUBY_SWORD, Enchant::Frost}}) {
    creature()->health = 100;
    wield(spent(item, e));
    const auto evs = hit();
    CHECK(creature()->health == 100 - dealt(attackDamage(ItemId::NONE)));
    CHECK(creature()->burning_ms <= 0);
    CHECK(creature()->chill_ms == 0);
    CHECK(held() == spent(item, e)); // and wears no further
    CHECK(events<Notice>(evs) == 0);
    hold(20);
  }
}

TEST_CASE_FIXTURE(MagicFight, "enchant: a worn-out bow can't be drawn or fired") {
  me().inventory.set(me().selected_slot == 1 ? 2 : 1, {ItemId::ARROW, 8});
  wield(spent(ItemId::BOW, Enchant::Fire));
  CHECK(reason(run(DrawBow{})) == "draw: no bow held");
  wield(ItemId::BOW, Enchant::Fire);
  run(DrawBow{});
  hold(20);
  wield(spent(ItemId::BOW, Enchant::Fire));
  CHECK(reason(run(FireBow{})) == "fire: no bow held");
  CHECK(arrows().empty());
  CHECK(count(ItemId::ARROW) == 8);
}

TEST_CASE_FIXTURE(MagicGame, "enchant: a worn-out digging tool is a bare hand") {
  const BlockType b = BlockType::OBSIDIAN;
  const glm::ivec3 p{5, ground + 1, 6};
  game.world().setBlockAt(p, b);
  wield(spent(ItemId::DIAMOND_PICKAXE, Enchant::Swift));
  // Long enough for the pickaxe it was, not for a hand.
  CHECK(reason(dig(p, needMs(b, {ItemId::DIAMOND_PICKAXE, 1}) + Game::kTickMs)) != "");
  CHECK(at(p) == b);
  game.world().setBlockAt(p, BlockType::DIRT);
  CHECK(reason(mine(p)) == "");
  CHECK(held() == spent(ItemId::DIAMOND_PICKAXE, Enchant::Swift));
  game.world().setBlockAt(p, BlockType::COAL_ORE);
  wield(spent(ItemId::IRON_PICKAXE, Enchant::Paydirt));
  CHECK(reason(mine(p)) == "break: needs a better pickaxe");
}

TEST_CASE_FIXTURE(MagicFarm, "enchant: a worn-out hoe neither tills nor gives Bounty") {
  wield(spent(ItemId::WOOD_HOE, Enchant::Bounty));
  CHECK(reap(BlockType::WHEAT_3) == 1);
  const glm::ivec3 soil{5, ground, 6};
  game.world().setBlockAt(soil, BlockType::DIRT);
  game.world().setBlockAt(soil + glm::ivec3(0, 1, 0), BlockType::AIR);
  run(UseItemOn{soil});
  CHECK(at(soil) == BlockType::DIRT);
  CHECK(held() == spent(ItemId::WOOD_HOE, Enchant::Bounty));
}

TEST_CASE_FIXTURE(MagicGame, "enchant: the last tilling leaves an enchanted hoe worn out") {
  const glm::ivec3 soil{5, ground, 6};
  game.world().setBlockAt(soil, BlockType::DIRT);
  wield(lastUse(ItemId::STONE_HOE, Enchant::Bounty));
  const auto evs = run(UseItemOn{soil});
  CHECK(at(soil) == BlockType::FARMLAND_DRY);
  CHECK(held() == spent(ItemId::STONE_HOE, Enchant::Bounty));
  CHECK(events<Notice>(evs) == 1);
  CHECK(events<ToolBroke>(evs) == 0);
}

TEST_CASE_FIXTURE(MagicGame, "enchant: a worn-out rod can't cast") {
  wield(spent(ItemId::FISHING_ROD, Enchant::Sturdy));
  CHECK(reason(run(CastLine{{0.0f, 0.2f, -1.0f}})) == "cast: no fishing rod held");
  CHECK_FALSE(me().fishing);
}

TEST_CASE_FIXTURE(MagicGame, "enchant: a line breaks if the rod in hand is a worn-out one") {
  wield(ItemId::FISHING_ROD);
  run(CastLine{{0.0f, 0.2f, -1.0f}});
  REQUIRE(me().fishing);
  wield(spent(ItemId::FISHING_ROD, Enchant::Sturdy)); // swapped mid-cast
  ticks(1);
  CHECK_FALSE(me().fishing);
}

TEST_CASE_FIXTURE(MagicGame, "enchant: one of the right material mends it, enchantment kept") {
  me().inventory.set(3, spent(ItemId::IRON_SWORD, Enchant::Fire));
  me().inventory.set(4, {ItemId::IRON_INGOT, 5});
  CHECK(reason(run(MoveItems{4, 3, 0})) == ""); // the whole stack dragged: one used
  CHECK(inventory().slot(3) == ItemStack{ItemId::IRON_SWORD, 1, 0, Enchant::Fire});
  CHECK(inventory().slot(4) == ItemStack{ItemId::IRON_INGOT, 4});
  // Nothing to mend: no more is used.
  run(MoveItems{4, 3, 0});
  CHECK(count(ItemId::IRON_INGOT) == 4);
  CHECK(find(ItemId::IRON_SWORD).enchant == Enchant::Fire);

  me().inventory.set(5, {ItemId::WOOD_HOE, 1, 2, Enchant::Bounty}); // only part worn
  me().inventory.set(6, {itemForBlock(BlockType::PINE_PLANKS), 1});
  run(MoveItems{6, 5, 0});
  CHECK(inventory().slot(5) == ItemStack{ItemId::WOOD_HOE, 1, 0, Enchant::Bounty});
  CHECK(inventory().slot(6).empty());
}

TEST_CASE_FIXTURE(MagicGame, "enchant: the wrong material doesn't mend, nor does any on a plain tool") {
  me().inventory.set(3, spent(ItemId::IRON_SWORD, Enchant::Fire));
  me().inventory.set(4, {ItemId::COPPER_INGOT, 5});
  run(MoveItems{4, 3, 0});
  CHECK(find(ItemId::IRON_SWORD) == spent(ItemId::IRON_SWORD, Enchant::Fire));
  CHECK(count(ItemId::COPPER_INGOT) == 5);

  me().inventory.set(7, {ItemId::IRON_AXE, 1, 20});
  me().inventory.set(8, {ItemId::IRON_INGOT, 5});
  run(MoveItems{8, 7, 0});
  CHECK(find(ItemId::IRON_AXE).wear == 20);
  CHECK(count(ItemId::IRON_INGOT) == 5);
}

TEST_CASE_FIXTURE(MagicGame, "enchant: mending works across a chest, both ways") {
  const glm::ivec3 pos{5, ground + 1, 6};
  game.world().setBlockAt(pos, BlockType::CHEST);
  REQUIRE(reason(run(OpenContainer{pos})) == "");
  // Material in the pack onto a tool in the chest.
  me().inventory.set(3, spent(ItemId::BOW, Enchant::Frost));
  REQUIRE(reason(run(MoveItems{3, kContainerSlot0, 0})) == "");
  me().inventory.set(4, {ItemId::WOOL, 3});
  auto evs = run(MoveItems{4, kContainerSlot0, 0});
  CHECK(reason(evs) == "");
  CHECK(count(ItemId::WOOL) == 2);
  ItemStack in_chest;
  for (const Event &e : evs)
    if (const auto *v = std::get_if<ContainerView>(&e)) in_chest = v->slots.at(0);
  CHECK(in_chest == ItemStack{ItemId::BOW, 1, 0, Enchant::Frost});

  // Material in the chest onto a tool in the pack.
  me().inventory.set(5, {itemForBlock(BlockType::COBBLESTONE), 2});
  REQUIRE(reason(run(MoveItems{5, kContainerSlot0 + 1, 0})) == "");
  me().inventory.set(6, spent(ItemId::STONE_PICKAXE, Enchant::Paydirt));
  evs = run(MoveItems{kContainerSlot0 + 1, 6, 0});
  CHECK(reason(evs) == "");
  CHECK(inventory().slot(6) == ItemStack{ItemId::STONE_PICKAXE, 1, 0, Enchant::Paydirt});
  ItemStack left;
  for (const Event &e : evs)
    if (const auto *v = std::get_if<ContainerView>(&e)) left = v->slots.at(1);
  CHECK(left == ItemStack{itemForBlock(BlockType::COBBLESTONE), 1});
}

// ─── The second batch ──────────────────────────────────────────────────

namespace {

int dropped(Game &game, ItemId id) {
  int n = 0;
  for (const auto &[eid, e] : game.entities().all())
    if (e.kind == EntityKind::DroppedItem && e.item.id == id) n += e.item.count;
  return n;
}

// Clear air high above the strip, for trees and walls that "grew" there:
// `fill` leaves no edit behind, setBlockAt does.
struct MagicGrove : MagicGame {
  MagicGrove() { fill(game.world(), {1, ground + 1, 1}, {14, ground + 14, 14}, BlockType::AIR); }
  void tree(int x, int z) {
    fill(game.world(), {x - 1, ground + 4, z - 1}, {x + 1, ground + 6, z + 1}, BlockType::OAK_LEAF);
    fill(game.world(), {x, ground + 1, z}, {x, ground + 5, z}, BlockType::OAK_LOG);
  }
  int blocks(BlockType b) {
    int n = 0;
    for (int x = 1; x <= 14; ++x)
      for (int z = 1; z <= 14; ++z)
        for (int y = ground + 1; y <= ground + 14; ++y) n += at({x, y, z}) == b;
    return n;
  }
};

} // namespace

TEST_CASE_FIXTURE(MagicGrove, "enchant: Timber fells the whole tree for one use") {
  tree(5, 6);
  wield(ItemId::IRON_AXE, Enchant::Timber);
  mine({5, ground + 2, 6}); // a block up: the stump comes too
  CHECK(blocks(BlockType::OAK_LOG) == 0);
  CHECK(blocks(BlockType::OAK_LEAF) == 0);
  CHECK(count(itemForBlock(BlockType::OAK_LOG)) == 5);
  CHECK(count(itemForBlock(BlockType::OAK_LEAF)) == 0);
  CHECK(held().wear == 1);
}

TEST_CASE_FIXTURE(MagicGrove, "enchant: Timber leaves builds and other trees alone") {
  tree(5, 6);
  tree(11, 6);
  const int theirs = blocks(BlockType::OAK_LEAF) / 2;
  const glm::ivec3 beam{4, ground + 1, 6};
  game.world().setBlockAt(beam, BlockType::OAK_LOG); // someone put it there
  wield(ItemId::IRON_AXE, Enchant::Timber);
  mine({5, ground + 1, 6});
  CHECK(at(beam) == BlockType::OAK_LOG);
  CHECK(blocks(BlockType::OAK_LOG) == 6);
  CHECK(blocks(BlockType::OAK_LEAF) >= theirs);
  // And a log that was put there brings nothing down with it.
  tree(5, 6);
  game.world().setBlockAt({5, ground + 1, 6}, BlockType::OAK_LOG);
  mine({5, ground + 1, 6});
  CHECK(at({5, ground + 2, 6}) == BlockType::OAK_LOG);
}

TEST_CASE_FIXTURE(MagicGrove, "enchant: crouching, or a plain axe, takes just the one log") {
  tree(5, 6);
  wield(ItemId::IRON_AXE);
  mine({5, ground + 1, 6});
  CHECK(blocks(BlockType::OAK_LOG) == 4);
  wield(ItemId::IRON_AXE, Enchant::Timber);
  me().crouch = true;
  mine({5, ground + 2, 6});
  CHECK(blocks(BlockType::OAK_LOG) == 3);
}

TEST_CASE_FIXTURE(MagicGrove, "enchant: Wide digs a wall of earth, never below your feet") {
  fill(game.world(), {2, ground, 5}, {9, ground + 4, 6}, BlockType::DIRT);
  const glm::ivec3 kept{4, ground + 3, 6};
  game.world().setBlockAt(kept, BlockType::DIRT); // someone's wall
  fill(game.world(), {6, ground + 3, 6}, {6, ground + 3, 6}, BlockType::STONE);
  const int before = blocks(BlockType::DIRT);
  wield(ItemId::IRON_SHOVEL, Enchant::Wide);
  mine({5, ground + 2, 6}); // looking along -Z
  CHECK(blocks(BlockType::DIRT) == before - 7);
  CHECK(at(kept) == BlockType::DIRT);
  CHECK(at({6, ground + 3, 6}) == BlockType::STONE);
  CHECK(at({5, ground + 2, 5}) == BlockType::DIRT); // one deep
  CHECK(count(itemForBlock(BlockType::DIRT)) == 7);
  CHECK(held().wear == 1);
  mine({8, ground + 1, 6});
  CHECK(at({8, ground, 6}) == BlockType::DIRT); // the floor
}

TEST_CASE_FIXTURE(MagicGrove, "enchant: Wide digs flat looking down, and spares a farm") {
  fill(game.world(), {3, ground, 5}, {8, ground, 10}, BlockType::DIRT);
  fill(game.world(), {4, ground, 6}, {4, ground, 6}, BlockType::FARMLAND_WET);
  moveTo(me_pos, -90.0f, -80.0f);
  wield(ItemId::IRON_SHOVEL, Enchant::Wide);
  mine({5, ground, 7});
  CHECK(at({6, ground, 8}) == BlockType::AIR);
  CHECK(at({4, ground, 8}) == BlockType::AIR);
  CHECK(at({4, ground, 6}) == BlockType::FARMLAND_WET);
}

TEST_CASE_FIXTURE(MagicMine, "enchant: Molten smelts what smelts") {
  for (auto [ore, gives] : {std::pair{BlockType::IRON_ORE, ItemId::IRON_INGOT},
                            {BlockType::GOLD_ORE, ItemId::GOLD_INGOT},
                            {BlockType::COPPER_ORE, ItemId::COPPER_INGOT},
                            {BlockType::RUBY_ORE, ItemId::RUBY},
                            {BlockType::COAL_ORE, ItemId::COAL}}) {
    fill(game.world(), cell(0), cell(0), ore);
    wield(ItemId::IRON_PICKAXE, Enchant::Molten);
    mine(cell(0));
    CHECK(count(gives) == 1);
  }
  fill(game.world(), cell(0), cell(0), BlockType::STONE);
  mine(cell(0));
  CHECK(count(itemForBlock(BlockType::COBBLESTONE)) == 1);
}

TEST_CASE_FIXTURE(MagicEnemy, "enchant: Storm jumps to the two nearest monsters and credits you") {
  spawn(0, -1.5f, 50);
  spawn(1.5f, -2.0f, 50);
  spawn(-2.0f, -2.5f, kStormDamage); // its last
  spawn(3.4f, -5.0f, 50);            // near enough, but a third
  const auto pig = game.entities().spawn(EntityKind::Pig, me_pos + glm::vec3(1, 0, -1));
  REQUIRE(pig);
  const int pig_health = game.entities().find(*pig)->health;
  const uint32_t xp = me().xp;
  wield(ItemId::IRON_SWORD, Enchant::Storm);
  const auto evs = run(AttackEntity{foes[0]});
  CHECK(game.entities().find(foes[1])->health == 50 - kStormDamage);
  CHECK_FALSE(game.entities().find(foes[2]));
  CHECK(me().xp > xp);
  CHECK(game.entities().find(foes[3])->health == 50);
  CHECK(game.entities().find(*pig)->health == pig_health);
  CHECK(cueCount(evs, Cue::Zap) == 2);
  int bolts = 0;
  for (const Event &e : evs) bolts += std::holds_alternative<Lightning>(e);
  CHECK(bolts == 2);
}

TEST_CASE_FIXTURE(MagicFight, "enchant: Gust knocks further than a plain sword") {
  auto push = [&](Enchant e) {
    wield(ItemId::IRON_SWORD, e);
    me().attack_cooldown_ms = 0;
    creature()->body.position = spot;
    hit();
    return creature()->body.velocity;
  };
  const glm::vec3 plain = push(Enchant::None), gust = push(Enchant::Gust);
  CHECK(gust.z == doctest::Approx(plain.z * kGustPush));
  CHECK(gust.y == doctest::Approx(plain.y * kGustLift));
}

TEST_CASE_FIXTURE(MagicFight, "enchant: Mighty gloves hit harder, only when worn") {
  constexpr int kGloves = kArmorSlot0 + static_cast<int>(ArmorPiece::Gloves);
  auto blow = [&] {
    me().attack_cooldown_ms = 0;
    creature()->body.position = spot;
    const int before = creature()->health;
    hit();
    return before - creature()->health;
  };
  wield({});
  me().inventory.set(5, {ItemId::IRON_GLOVES, 1, 0, Enchant::Mighty});
  const int bare = blow();
  me().inventory.set(kGloves, {ItemId::IRON_GLOVES, 1, 0, Enchant::Mighty});
  CHECK(blow() >= bare + kMightyPoints);
}

TEST_CASE_FIXTURE(MagicFight, "enchant: Lucky gets more from what you kill, not from a plain sword") {
  auto meat = [&](Enchant e) {
    int got = 0;
    for (int i = 0; i < 40; ++i) {
      const auto pig = game.entities().spawn(EntityKind::Pig, spot);
      REQUIRE(pig);
      game.entities().find(*pig)->health = 1;
      wield(ItemId::IRON_SWORD, e);
      me().attack_cooldown_ms = 0;
      run(AttackEntity{*pig});
      REQUIRE_FALSE(game.entities().find(*pig));
      got += dropped(game, ItemId::RAW_MEAT);
      std::vector<EntityId> lying;
      for (const auto &[eid, d] : game.entities().all())
        if (d.kind == EntityKind::DroppedItem) lying.push_back(eid);
      for (EntityId l : lying) game.entities().remove(l);
    }
    return got;
  };
  CHECK(meat(Enchant::None) == 80);
  const int lucky = meat(Enchant::Lucky);
  CHECK(lucky > 85);
  CHECK(lucky <= 120);
}

TEST_CASE_FIXTURE(MagicFight, "enchant: Triple looses three arrows for one") {
  wield(ItemId::BOW, Enchant::Triple);
  draw();
  run(FireBow{true});
  const auto flying = arrows();
  REQUIRE(flying.size() == 3);
  int full = 0;
  for (const Entity *a : flying) {
    CHECK(a->owner == id);
    CHECK(a->arrow_points >= 1);
    full += a->arrow_points == arrowPoints(1.0f);
  }
  CHECK(full == 1);
  CHECK(count(ItemId::ARROW) == 7);
  CHECK(held().wear == 1);
}

TEST_CASE_FIXTURE(MagicGame, "enchant: Lure brings a bite sooner") {
  fill(game.world(), {3, ground, 2}, {8, ground, 6}, BlockType::WATER);
  auto wait = [&](Enchant e) {
    int total = 0;
    for (int i = 0; i < 12; ++i) {
      wield(ItemId::FISHING_ROD, e);
      run(CastLine{{0.0f, -0.4f, -1.0f}});
      REQUIRE(me().fishing);
      int waited = 0;
      while (me().fishing && me().fishing->window_end_ms == 0 && ++waited < 400) ticks(1);
      REQUIRE(me().fishing);
      REQUIRE(me().fishing->window_end_ms > 0);
      total += waited;
      wield({});
      ticks(1);
      REQUIRE_FALSE(me().fishing);
    }
    return total;
  };
  const int plain = wait(Enchant::None);
  CHECK(wait(Enchant::Lure) < plain * 7 / 10);
}

TEST_CASE_FIXTURE(MagicGame, "enchant: Gills keep your breath, from the helmet slot, and stop when it's off") {
  constexpr int kHelmet = kArmorSlot0 + static_cast<int>(ArmorPiece::Helmet);
  // How much breath five seconds under water takes.
  auto spent5 = [&] {
    for (int i = 0; i < 100; ++i) me().vitals.tick(Game::kTickMs, {}, false); // a full breath
    const int before = me().vitals.breath();
    for (int i = 0; i < 5000 / Game::kTickMs; ++i) me().vitals.tick(Game::kTickMs, {false, true, false}, false);
    return before - me().vitals.breath();
  };
  const int bare = spent5();
  CHECK(bare == 10);
  me().inventory.set(3, {ItemId::IRON_HELMET, 1, 0, Enchant::Gills});
  run(MoveItems{3, kHelmet});
  REQUIRE(inventory().slot(kHelmet).enchant == Enchant::Gills);
  CHECK(spent5() <= bare / 3 + 1);
  run(MoveItems{kHelmet, 3});
  CHECK(spent5() == bare);
}
