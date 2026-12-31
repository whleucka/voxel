#include "sim/game.hpp"
#include "item/enchant.hpp"
#include "item/smelting.hpp"
#include "biome/caves.hpp"
#include "entity/horse.hpp"
#include "block/block_data.hpp"
#include "block/door.hpp"
#include "block/flow.hpp"
#include "block/water_fill.hpp"
#include "biome/biome_manager.hpp"
#include "biome/plants.hpp"
#include "item/bow.hpp"
#include "item/farming.hpp"
#include "item/mining.hpp"
#include "npc/shop.hpp"
#include "progress/coins.hpp"
#include "progress/creature_level.hpp"
#include "item/tools.hpp"
#include "entity/animals.hpp"
#include "entity/boat.hpp"
#include "entity/enemies.hpp"
#include "entity/fish.hpp"
#include "core/settings.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <iostream>

namespace {

// An inventory as the save keeps it: its slots, then the armor worn. Older
// files have only the first part.
std::vector<ItemStack> savedSlots(const Inventory &inv) {
  std::vector<ItemStack> out(inv.slots().begin(), inv.slots().end());
  out.insert(out.end(), inv.armor().begin(), inv.armor().end());
  return out;
}

void restoreSlots(Inventory &inv, const std::vector<ItemStack> &saved) {
  for (int i = 0; i < static_cast<int>(saved.size()) && i < kInventorySlots + kArmorPieces; ++i)
    inv.set(i < kInventorySlots ? i : kArmorSlot0 + i - kInventorySlots, saved[i]);
}


// The files of a saved world, other than its guests.
constexpr const char *kWorldFiles[] = {"level.dat",     "player.dat",     "edits.dat",
                                       "inventory.dat", "discovered.dat", "furnaces.dat",
                                       "chests.dat",    "farms.dat",      "boats.dat",
                                       "pets.dat",      "journal.dat",
                                       "progress.dat",
                                        "villagers.dat"};

// What digging a block that was there all along earns (0: nothing). Only the
// world's own blocks count, so there's nothing in putting one down to dig it.
uint32_t xpForBlock(BlockType b) {
  using enum BlockType;
  switch (b) {
  case COAL_ORE: return 3;
  case COPPER_ORE: return 4;
  case IRON_ORE: return 6;
  case GOLD_ORE: return 8;
  case RUBY_ORE: case EMERALD_ORE: case DIAMOND_ORE: return 15;
  case STONE: case DIRT: case GRASS: case DRY_GRASS: case SAND: case SANDSTONE:
  case SNOW: case SNOW_DIRT: case SNOW_STONE: case OBSIDIAN:
  case OAK_LOG: case PINE_LOG: case PALM_LOG: case CHERRY_LOG:
    return 1;
  default: return 0;
  }
}

// A joining player's HP and SP: full for their level, or the HP they left
// with (none left: they respawn, so quitting is no way round dying).
void restoreHealth(PlayerState &ps, int saved_health) {
  ps.vitals.setLevel(levelFor(ps.xp));
  ps.vitals.reset();
  if (saved_health >= 0) ps.vitals.setHealth(saved_health);
  ps.death_told = ps.vitals.dead(); // told when it happened
}

std::vector<ItemId> seenList(const SeenItems &seen) {
  std::vector<ItemId> out;
  for (size_t v = 0; v < seen.size(); ++v)
    if (seen.test(v)) out.push_back(static_cast<ItemId>(v));
  return out;
}

} // namespace

// ─── Setup ─────────────────────────────────────────────────────────────

Game::Game()
    : seed_(g_settings.world_seed), noise_offset_(g_settings.noise_offset),
      worldgen_(g_settings.worldgen) {
  registerAnimalSpawns(spawner_);
  registerEnemySpawns(spawner_);
  registerFishSpawns(spawner_);
}

bool Game::load(const std::string &dir) {
  save_dir = dir;
  seed_ = g_settings.world_seed;
  noise_offset_ = g_settings.noise_offset;
  worldgen_ = g_settings.worldgen;

  // A file that is there but won't load is set aside, so the next save
  // doesn't replace it with less. Without level.dat the rest can't be used.
  auto setAside = [&](const char *file) { WorldSave::setAside(dir, file); };
  WorldSave::LevelData level;
  if (!WorldSave::loadLevel(dir, level)) {
    if (std::filesystem::exists(std::filesystem::path(dir) / "level.dat"))
      for (const char *file : kWorldFiles) setAside(file);
    return false;
  }

  g_settings.world_seed   = level.seed;
  g_settings.noise_offset = level.noise_offset;
  g_settings.worldgen     = level.worldgen;
  seed_ = level.seed;
  noise_offset_ = level.noise_offset;
  worldgen_ = level.worldgen;

  // A cut-short edits.dat still gives what it has: better than none.
  WorldEdits edits;
  if (!WorldSave::loadEdits(dir, edits)) setAside("edits.dat");
  std::optional<WorldSave::PlayerData> player;
  if (WorldSave::PlayerData pd; WorldSave::loadPlayer(dir, pd)) player = pd;
  else setAside("player.dat");
  std::optional<std::vector<ItemStack>> inventory;
  if (std::vector<ItemStack> inv; WorldSave::loadInventory(dir, inv))
    inventory = std::move(inv);
  else setAside("inventory.dat");

  restore(level, std::move(edits), player, std::move(inventory));
  if (std::vector<ItemId> ids; WorldSave::loadDiscovered(dir, ids))
    saved_discovered = std::move(ids);
  else setAside("discovered.dat");
  saved_progress.reset();
  if (WorldSave::Progress pr; WorldSave::loadProgress(dir, pr)) saved_progress = pr;
  else setAside("progress.dat");
  saved_journal.reset();
  if (JournalProgress j; WorldSave::loadJournal(dir, j)) saved_journal = j;
  else setAside("journal.dat");
  furnaces_.clear();
  if (std::vector<WorldSave::FurnaceRecord> fs; WorldSave::loadFurnaces(dir, fs))
    for (const auto &r : fs) furnaces_[r.pos] = r.furnace;
  else setAside("furnaces.dat");
  chests_.clear();
  if (std::vector<WorldSave::ChestRecord> cs; WorldSave::loadChests(dir, cs))
    for (const auto &r : cs) chests_[r.pos] = r.chest;
  else setAside("chests.dat");
  crops_.clear();
  soil_.clear();
  if (WorldSave::Farms farms; WorldSave::loadFarms(dir, farms)) {
    for (const auto &r : farms.crops) crops_[r.pos] = {r.left_ms};
    for (const auto &r : farms.soil) soil_[r.pos] = {r.wet_ms, r.by_water};
  } else {
    setAside("farms.dat");
  }
  // Without boats.dat (a world from before boats) there are none.
  saved_seats.clear();
  if (std::vector<WorldSave::BoatRecord> bs; WorldSave::loadBoats(dir, bs)) {
    for (const auto &r : bs)
      if (auto id = entities_.spawn(EntityKind::Boat, r.position)) {
        entities_.find(*id)->yaw = r.yaw;
        if (r.seats != SavedSeats{}) saved_seats[*id] = r.seats;
      }
  } else {
    setAside("boats.dat");
  }
  // Without pets.dat (a world from before pets) there are none. Kinds this
  // build doesn't know as pets are skipped.
  if (std::vector<WorldSave::PetRecord> ps; WorldSave::loadPets(dir, ps)) {
    for (const auto &r : ps) {
      const auto kind = static_cast<EntityKind>(r.kind);
      if (!isPetKind(kind)) continue;
      if (auto id = entities_.spawn(kind, r.position)) {
        Entity &e = *entities_.find(*id);
        e.yaw = r.yaw;
        e.pet = PetOwner{r.host, r.name,
                         static_cast<uint8_t>(std::clamp<int>(r.collar, 1, kCollarColours)),
                         r.sitting};
      }
    }
  } else {
    setAside("pets.dat");
  }
  if (std::vector<WorldSave::VillageRecord> vs; WorldSave::loadVillages(dir, vs)) {
    for (const WorldSave::VillageRecord &r : vs) villages_[{r.cell.x, r.cell.y}].record = r;
  } else {
    setAside("villagers.dat");
  }
  WorldSave::loadGuests(dir, guest_records);
  return true;
}

bool Game::save() {
  if (save_dir.empty()) return false;

  WorldSave::LevelData level;
  level.seed         = g_settings.world_seed;
  level.noise_offset = g_settings.noise_offset;
  level.worldgen     = worldgen_;
  level.time_of_day  = clock_.time_of_day;
  level.mode         = mode_;

  // The save format holds one player: the host, who joined first. A saved
  // player that never rejoined is written back unchanged. A dedicated server
  // has no host: its guests all have records of their own.
  WorldSave::PlayerData pd = saved_player.value_or(WorldSave::PlayerData{});
  const PlayerState *host = nullptr;
  for (const Client &c : clients) {
    if (!c.player || c.role != Role::Host) continue;
    if (!host || *c.player < host->id) host = &players.at(*c.player);
  }
  if (host) {
    pd.position      = standingPosition(*host); // a rider stands beside their boat
    pd.yaw           = host->yaw;
    pd.pitch         = host->pitch;
    pd.selected_slot = host->selected_slot;
    pd.fly_mode      = host->fly ? 1 : 0;
    pd.bed           = host->bed;
    pd.pins          = host->pins;
  }

  // Same rule for the inventory; with neither a host nor a saved one there is
  // nothing to write, and the next join gets the starter kit.
  std::optional<std::vector<ItemStack>> inv = saved_inventory;
  if (host) inv = savedSlots(host->inventory);
  std::optional<std::vector<ItemId>> discovered = saved_discovered;
  if (host) discovered = seenList(host->seen);
  std::optional<JournalProgress> journal = saved_journal;
  if (host) journal = host->journal;
  std::optional<WorldSave::Progress> progress = saved_progress;
  if (host) progress = WorldSave::Progress{host->xp, seenList(host->crafted), host->vitals.health(), host->zones_found, host->feats, host->coins};

  // Guests in the game now, then everyone who has ever played here.
  for (const Client &c : clients)
    if (c.player && c.role == Role::Guest) storeGuest(players.at(*c.player));
  bool guests_ok = true;
  for (const auto &[name, rec] : guest_records)
    guests_ok &= WorldSave::saveGuest(save_dir, name, rec);

  std::vector<WorldSave::FurnaceRecord> furnaces;
  for (const auto &[pos, f] : furnaces_) furnaces.push_back({pos, f});
  std::vector<WorldSave::ChestRecord> chests;
  for (const auto &[pos, c] : chests_) chests.push_back({pos, c});
  WorldSave::Farms farms;
  for (const auto &[pos, c] : crops_) farms.crops.push_back({pos, c.left_ms});
  for (const auto &[pos, s] : soil_) farms.soil.push_back({pos, s.wet_ms, s.by_water});
  // Each boat with who's in it: riders here now, else ones still to come back.
  std::vector<WorldSave::BoatRecord> boats;
  for (const auto &[id, e] : entities_.all()) {
    if (e.kind != EntityKind::Boat) continue;
    WorldSave::BoatRecord r{e.body.position, e.yaw};
    if (auto it = saved_seats.find(id); it != saved_seats.end()) r.seats = it->second;
    for (const auto &[pid, ps] : players) {
      if (!ps.riding || ps.riding->boat != id) continue;
      r.seats[ps.riding->seat] =
          &ps == host ? WorldSave::BoatRecord::Seat{WorldSave::BoatRecord::Rider::Host, ""}
                      : WorldSave::BoatRecord::Seat{WorldSave::BoatRecord::Rider::Guest, ps.name};
    }
    boats.push_back(r);
  }
  std::vector<WorldSave::PetRecord> pets;
  for (const auto &[id, e] : entities_.all())
    if (e.pet)
      pets.push_back({static_cast<uint16_t>(e.kind), e.body.position, e.yaw, e.pet->host,
                      e.pet->name, e.pet->collar, e.pet->sitting});

  // A lit TNT is saved as the block, unlit, in the cell it's in: nothing
  // goes off on loading, and nothing is lost.
  WorldEdits edits = world_.snapshotEdits();
  for (const auto &[id, e] : entities_.all()) {
    if (e.kind != EntityKind::LitTnt) continue;
    const glm::ivec3 cell(glm::floor(e.body.position + glm::vec3(0.0f, 0.5f, 0.0f)));
    if (cell.y < 0 || cell.y >= kChunkHeight) continue;
    const BlockType there = world_.getBlockAt(glm::vec3(cell) + 0.5f);
    if (there != BlockType::AIR && !isLiquid(there)) continue; // somewhere better is taken
    const int cx = static_cast<int>(std::floor(static_cast<float>(cell.x) / kChunkWidth));
    const int cz = static_cast<int>(std::floor(static_cast<float>(cell.z) / kChunkDepth));
    const uint32_t idx = (cell.x - cx * kChunkWidth) +
                         kChunkWidth * ((cell.z - cz * kChunkDepth) + kChunkDepth * cell.y);
    edits[{cx, cz}][idx] = static_cast<uint8_t>(BlockType::TNT);
  }
  std::vector<WorldSave::VillageRecord> villages;
  for (const auto &[key, v] : villages_) villages.push_back(v.record);
  if (!WorldSave::saveLevel(save_dir, level) ||
      ((host || saved_player) && !WorldSave::savePlayer(save_dir, pd)) ||
      !WorldSave::saveEdits(save_dir, edits) ||
      !WorldSave::saveVillages(save_dir, villages) ||
      !WorldSave::saveFurnaces(save_dir, furnaces) ||
      !WorldSave::saveChests(save_dir, chests) ||
      !WorldSave::saveFarms(save_dir, farms) ||
      !WorldSave::saveBoats(save_dir, boats) ||
      !WorldSave::savePets(save_dir, pets) ||
      (inv && !WorldSave::saveInventory(save_dir, *inv)) ||
      (discovered && !WorldSave::saveDiscovered(save_dir, *discovered)) ||
      (journal && !WorldSave::saveJournal(save_dir, *journal)) ||
      (progress && !WorldSave::saveProgress(save_dir, *progress)) || !guests_ok) {
    std::cerr << "Failed to save world '" << g_settings.world_name << "'\n";
    return false;
  }
  std::cout << "Saved world '" << g_settings.world_name << "'\n";
  return true;
}

void Game::restore(const WorldSave::LevelData &level, WorldEdits edits,
                   std::optional<WorldSave::PlayerData> player,
                   std::optional<std::vector<ItemStack>> inventory) {
  clock_.time_of_day = level.time_of_day;
  mode_ = level.mode;
  world_.setLoadedEdits(std::move(edits));
  saved_player = std::move(player);
  saved_inventory = std::move(inventory);
}

void Game::addClient(ClientLink &link, Role role) { clients.push_back({&link, {}, role}); }

void Game::removeClient(ClientLink &link) {
  auto it = std::find_if(clients.begin(), clients.end(),
                         [&](const Client &c) { return c.link == &link; });
  if (it == clients.end()) return;
  std::optional<PlayerId> gone = it->player;
  bool guest = it->role == Role::Guest;
  clients.erase(it);
  if (!gone) return;
  endLine(players.at(*gone));
  // A guest's stuff is written straight away, so a host crash can't lose it.
  if (guest) {
    const PlayerState &ps = players.at(*gone);
    storeGuest(ps);
    if (!save_dir.empty() &&
        !WorldSave::saveGuest(save_dir, ps.name, guest_records.at(ps.name)))
      std::cerr << "[game] couldn't save guest '" << ps.name << "'\n";
  }
  std::string name = players.at(*gone).name;
  players.erase(*gone);
  broadcast(PlayerLeft{*gone});
  postChat(0, "", name + " left the game");
}

bool Game::giveHostCharacterTo(const std::string &name) {
  if (!saved_player || !validName(name) || guestRecord(name)) return false;
  WorldSave::GuestRecord rec;
  rec.player = *saved_player;
  rec.inventory = saved_inventory ? *saved_inventory : savedSlots(starterKit());
  rec.discovered = saved_discovered.value_or(std::vector<ItemId>{});
  rec.journal = saved_journal.value_or(JournalProgress{});
  rec.progress = saved_progress.value_or(WorldSave::Progress{});
  guest_records[name] = std::move(rec);
  saved_player.reset();
  saved_inventory.reset();
  saved_discovered.reset();
  saved_journal.reset();
  saved_progress.reset();
  for (const auto &[id, e] : entities_.all())
    if (e.pet && e.pet->host) {
      PetOwner &owner = *entities_.find(id)->pet;
      owner.host = false;
      owner.name = name;
    }
  using Rider = WorldSave::BoatRecord::Rider;
  for (auto &[id, seats] : saved_seats)
    for (auto &seat : seats)
      if (seat.rider == Rider::Host) seat = {Rider::Guest, name};

  // The new record is on disk before the old files are moved out of the way.
  if (save_dir.empty()) return true;
  if (!save()) return false;
  for (const char *file : {"player.dat", "inventory.dat", "discovered.dat", "journal.dat",
                           "progress.dat"}) {
    const std::filesystem::path from = std::filesystem::path(save_dir) / file;
    std::error_code ec;
    if (std::filesystem::exists(from, ec))
      std::filesystem::rename(from, from.string() + ".moved", ec);
    if (ec) std::cerr << "[save] couldn't move " << from << ": " << ec.message() << "\n";
  }
  return true;
}

const WorldSave::GuestRecord *Game::guestRecord(const std::string &name) const {
  auto it = guest_records.find(name);
  return it == guest_records.end() ? nullptr : &it->second;
}

void Game::storeGuest(const PlayerState &ps) {
  WorldSave::GuestRecord rec;
  rec.player = {standingPosition(ps), ps.yaw, ps.pitch, ps.selected_slot,
                static_cast<uint8_t>(ps.fly ? 1 : 0), ps.bed, ps.pins};
  rec.inventory = savedSlots(ps.inventory);
  rec.discovered = seenList(ps.seen);
  rec.journal = ps.journal;
  rec.progress = {ps.xp, seenList(ps.crafted), ps.vitals.health(), ps.zones_found, ps.feats, ps.coins};
  guest_records[ps.name] = std::move(rec);
}

bool Game::validName(std::string_view name) {
  if (name.empty() || name.size() > kMaxNameLength) return false;
  return std::all_of(name.begin(), name.end(), [](char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-';
  });
}

const PlayerState *Game::findPlayer(PlayerId id) const {
  auto it = players.find(id);
  return it == players.end() ? nullptr : &it->second;
}

PlayerState *Game::playerFor(const Client &client) {
  if (!client.player) return nullptr;
  auto it = players.find(*client.player);
  return it == players.end() ? nullptr : &it->second;
}

void Game::reject(Client &client, std::string reason) {
  client.link->deliver(CommandRejected{std::move(reason)});
}

// Debug-panel cheats belong to the host; a guest's attempt is refused.
bool Game::hostOnly(Client &client, std::string_view what) {
  if (client.role == Role::Host) return true;
  reject(client, std::string(what) + ": host only");
  return false;
}

void Game::broadcast(const Event &ev) {
  for (Client &client : clients) client.link->deliver(ev);
}

// ─── Chat ──────────────────────────────────────────────────────────────

uint16_t Game::localMinute() {
  std::time_t now = std::time(nullptr);
  std::tm local{};
  localtime_r(&now, &local);
  return static_cast<uint16_t>(local.tm_hour * 60 + local.tm_min);
}

void Game::postChat(PlayerId from, const std::string &name, const std::string &text) {
  ChatMessage msg{chat_minute(), from, name, text, false};
  chat_history.push_back(msg);
  while (chat_history.size() > kChatHistory) chat_history.pop_front();
  for (Client &client : clients)
    if (client.player) client.link->deliver(msg);
}

void Game::apply(Client &client, const Chat &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps) return;
  std::optional<std::string> text = cleanChatText(cmd.text);
  if (!text) return;
  switch (ps->chat_limit.check(*text, static_cast<int64_t>(nowMs()))) {
    case ChatLimiter::Verdict::TooFast: return client.link->deliver(Notice{"Slow down!"});
    case ChatLimiter::Verdict::Repeat:  return;
    case ChatLimiter::Verdict::Ok:      break;
  }
  postChat(ps->id, ps->name, *text);
}

void Game::announceDeaths() {
  std::vector<std::string> lines;
  for (auto &[id, ps] : players) {
    if (!ps.vitals.dead()) {
      ps.death_told = false;
      continue;
    }
    if (ps.death_told) continue;
    ps.death_told = true;
    // Out of breath means the water got them, whatever hurt them before.
    std::string how = ps.vitals.breath() == 0 ? "drowned"
                      : ps.hurt_by.empty()    ? "died"
                                              : ps.hurt_by;
    lines.push_back(ps.name + " " + how);
  }
  for (const std::string &line : lines) postChat(0, "", line);
}

void Game::sendInventory(Client &client, PlayerState &ps) {
  // Every way an item arrives (pickups, crafting, the palette, the kit, a
  // loaded save) ends here, so this is where items count as seen.
  for (const ItemStack &s : ps.inventory.slots()) see(ps.seen, s.id);
  for (const ItemStack &s : ps.inventory.armor()) see(ps.seen, s.id);
  refreshBreath(ps); // a helmet on or off
  client.link->deliver(InventoryContents{ps.inventory.slots(), ps.inventory.armor()});
  SeenItems fresh = ps.seen & ~ps.seen_sent;
  if (fresh.any()) {
    client.link->deliver(KnownItems{seenList(fresh)});
    ps.seen_sent |= fresh;
  }
}

void Game::refreshBreath(PlayerState &ps) {
  const bool gills = ps.inventory.slot(kArmorSlot0 + static_cast<int>(ArmorPiece::Helmet)).enchant ==
                     Enchant::Gills;
  ps.vitals.setBreathPercent((hasFeat(ps, Feat::Otter) ? kOtterBreathPercent : 100) *
                             (gills ? kGillsPercent : 100) / 100);
}

Inventory Game::starterKit() {
  Inventory kit;
  // Lamps for the first night: torches need coal, and glowstone never
  // generates naturally.
  kit.set(0, {itemForBlock(BlockType::GLOWSTONE), 8});
  return kit;
}

bool Game::tableInReach(const PlayerState &ps) const {
  return craftingTableWithinReach(world_, ps.eyePosition());
}

namespace {
bool blockWithinReach(const World &world, glm::vec3 eye, BlockType wanted) {
  constexpr float kHalfBlockDiagonal = 0.8660254f; // as in inReach()
  const glm::ivec3 at = glm::floor(eye);
  const int r = static_cast<int>(std::ceil(kPlayerReach + 1.0f));
  for (int dy = -r; dy <= r; ++dy)
    for (int dz = -r; dz <= r; ++dz)
      for (int dx = -r; dx <= r; ++dx) {
        glm::ivec3 p = at + glm::ivec3(dx, dy, dz);
        if (world.getBlockAt(glm::vec3(p) + 0.5f) == wanted &&
            glm::distance(eye, glm::vec3(p) + 0.5f) <= kPlayerReach + kHalfBlockDiagonal)
          return true;
      }
  return false;
}
} // namespace

bool Game::craftingTableWithinReach(const World &world, glm::vec3 eye) {
  return blockWithinReach(world, eye, BlockType::CRAFTING_TABLE);
}

bool Game::enchantingTableWithinReach(const World &world, glm::vec3 eye) {
  return blockWithinReach(world, eye, BlockType::ENCHANTING_TABLE);
}

// The client's raycast measures reach to the face it hit; the block's centre
// can be up to half a block-diagonal further than that.
bool Game::inReach(const PlayerState &ps, const glm::ivec3 &block) const {
  constexpr float kHalfBlockDiagonal = 0.8660254f; // sqrt(3) / 2
  glm::vec3 centre = glm::vec3(block) + 0.5f;
  return glm::distance(ps.eyePosition(), centre) <=
         kPlayerReach + kHalfBlockDiagonal;
}

bool Game::overlapsAnyPlayer(const glm::ivec3 &block) const {
  const glm::vec3 bmin(block);
  const glm::vec3 bmax = bmin + 1.0f;
  for (const auto &[id, ps] : players) {
    const glm::vec3 pmin = ps.position - glm::vec3(kPlayerHalfWidth, 0.0f, kPlayerHalfWidth);
    const glm::vec3 pmax = ps.position + glm::vec3(kPlayerHalfWidth, ps.height(), kPlayerHalfWidth);
    bool overlaps = pmin.x < bmax.x && pmax.x > bmin.x &&
                    pmin.y < bmax.y && pmax.y > bmin.y &&
                    pmin.z < bmax.z && pmax.z > bmin.z;
    if (overlaps) return true;
  }
  return false;
}

bool Game::creatureInDoorway(const glm::ivec3 &cell, glm::vec3 lo, glm::vec3 hi) const {
  auto overlap = [](glm::vec3 a0, glm::vec3 a1, glm::vec3 b0, glm::vec3 b1) {
    return glm::all(glm::lessThan(a0, b1)) && glm::all(glm::greaterThan(a1, b0));
  };
  const glm::vec3 at(cell);
  for (const auto &[id, e] : entities_.all()) {
    const EntityTypeDef &def = entityType(e.kind);
    if (!def.animal && !def.fish && !isEnemy(e.kind) && !isAggressive(e.kind) && !isVehicle(e.kind) &&
        e.kind != EntityKind::Villager)
      continue; // dropped items and the like don't count
    const glm::vec3 half(e.body.half_width, 0.0f, e.body.half_width);
    if (overlap(e.body.position - half,
                e.body.position + half + glm::vec3(0.0f, e.body.height, 0.0f), at, at + 1.0f))
      return true;
    // Turned as the renderer turns it; each box's bounds after the turn.
    const glm::mat4 turn = glm::rotate(glm::translate(glm::mat4(1.0f), e.body.position),
                                       -glm::radians(e.yaw), glm::vec3(0, 1, 0));
    for (const ModelBox &box : def.model) {
      glm::vec3 b0(std::numeric_limits<float>::max()), b1(std::numeric_limits<float>::lowest());
      for (int i = 0; i < 8; ++i) {
        const glm::vec3 pick(i & 1, (i >> 1) & 1, (i >> 2) & 1);
        const glm::vec3 p(turn * glm::vec4(box.offset + box.size * pick, 1.0f));
        b0 = glm::min(b0, p);
        b1 = glm::max(b1, p);
      }
      if (overlap(b0, b1, at + lo, at + hi)) return true;
    }
  }
  return false;
}

// ─── Loop ──────────────────────────────────────────────────────────────

void Game::pump() {
  std::vector<Command> cmds;
  for (Client &client : clients) {
    cmds.clear();
    client.link->drain(cmds);
    for (const Command &cmd : cmds) apply(client, cmd);
  }
  updateInterestPoints();
  flushVitals();
  flushSleep();
  flushWaypoints();
}

void Game::updateInterestPoints() {
  std::vector<glm::vec3> points;
  points.reserve(players.size());
  for (const auto &[id, ps] : players) points.push_back(ps.position);
  world_.setInterestPoints(points);
}

int Game::advance(float dt) {
  constexpr int64_t kTickUs = kTickMs * 1000;
  tick_accumulator_us += std::llround(static_cast<double>(dt) * 1e6);
  int ticks = 0;
  while (tick_accumulator_us >= kTickUs) {
    tick_accumulator_us -= kTickUs;
    tick();
    ++ticks;
  }
  return ticks;
}

void Game::tick() {
  clock_.scale = g_settings.time_scale;
  clock_.update(kTickSeconds);

  for (Client &client : clients) {
    PlayerState *ps = playerFor(client);
    if (!ps) continue;
    ps->attack_cooldown_ms = std::max(0, ps->attack_cooldown_ms - kTickMs);
    ps->prick_cooldown_ms = std::max(0, ps->prick_cooldown_ms - kTickMs);
    if (ps->vitals.dead()) {
      ps->dead_ms += kTickMs;
      if (ps->dead_ms >= kRespawnDelayMs) respawn(client, *ps);
    } else if (rules().drain) {
      ps->vitals.tick(kTickMs, ps->activity, needsFood(g_settings.difficulty));
    } else {
      ps->vitals.reset(); // creative: always full
    }
  }

  std::vector<glm::vec3> positions, living;
  std::vector<int> living_levels; // alongside living, where levels count
  std::vector<uint32_t> living_ids;
  for (const auto &[id, ps] : players) {
    positions.push_back(ps.position);
    if (ps.vitals.dead() || !rules().enemies_target) continue;
    // A rider is hunted at their mount, which may be down in the water
    // (where sharks look for prey) while the rider sits up out of it.
    const Entity *mount = ps.riding ? entities_.find(ps.riding->boat) : nullptr;
    living.push_back(mount && isMount(mount->kind) ? mount->body.position : ps.position);
    if (rules().xp) living_levels.push_back(levelFor(ps.xp));
    living_ids.push_back(ps.id);
  }
  setPetTargets();
  markRidden();
  entities_.tick(world_, rng_, positions, living, speedScale(g_settings.difficulty),
                 living_levels, living_ids, villagerPrey());
  catchUpPets();
  tickBoats();
  tickFishing();
  tickTnt();
  tickArchers();
  tickArrows();
  removeEnemies();
  enemyAttacks();
  villagerAttacks();
  prickPlayers();
  burnPlayers();
  spawner_.tick(entities_, world_, rng_, positions, clock_.fractionOfDay(),
                g_settings.difficulty, spawnHooks());
  releaseAnimalProducts();
  burnEntities();
  tickFurnaces();
  tickWater();
  tickLava();
  if (tick_count % (1000 / kTickMs) == 0) growFarms(1000);
  mergeDroppedItems();
  pickUpDroppedItems();
  tickSleep();
  tickVillages();
  if (tick_count % (1000 / kTickMs) == 0) tickJournal();
  if (tick_count % (1000 / kTickMs) == 0) announceZones();
  announceDeaths();

  ++tick_count;
  flushVitals();
  flushSleep();
  flushWaypoints();
  flushJournal();
  sendEntitySnapshots();
  if (tick_count % kTimeSyncTicks == 0)
    for (Client &client : clients)
      if (client.player && client.role == Role::Guest)
        client.link->deliver(TimeSync{clock_.time_of_day, clock_.scale});
  if (tick_count % kTimeSyncTicks == 0) sendMapPlayers();
  if (!save_dir.empty() && tick_count % kAutosaveTicks == 0) save();
}

namespace {
// Lit TNT blinks white four times a second, and faster in its last second.
bool tntFlash(const Entity &e) {
  if (e.kind != EntityKind::LitTnt) return false;
  const int period = e.fuse_ms > 1000 ? 250 : 100;
  return e.fuse_ms % period < period / 2;
}
} // namespace

// Danger starts with something after the player that's close, or an archer
// about to shoot, and lasts until nothing after them is anywhere near. The gap
// between the two distances keeps it from flickering as they back away.
bool Game::inDanger(const PlayerState &ps) const {
  for (const auto &[id, e] : entities_.all()) {
    if (e.hunting != ps.id) continue;
    const float d = glm::distance(e.body.position, ps.position);
    if (d <= kDangerNear || e.shooting || (ps.in_danger && d <= kDangerFar)) return true;
  }
  return false;
}

void Game::sendEntitySnapshots() {
  for (Client &client : clients) {
    PlayerState *ps = playerFor(client);
    if (!ps) continue;
    EntitySnapshot snap;
    snap.tick = tick_count;
    snap.in_danger = ps->in_danger = inDanger(*ps);
    for (const auto &[id, e] : entities_.all()) {
      if (glm::distance(e.body.position, ps->position) > kEntityViewRange) continue;
      snap.entities.push_back({id, e.kind, e.body.position, e.yaw, e.item.id,
                               e.hurt_ms > 0, e.happy_ms > 0, e.burning_ms > 0, e.owner,
                               e.biting, false, static_cast<uint8_t>(e.pet ? e.pet->collar : 0),
                               e.pet && !isMount(e.kind) && (e.pet->sitting || !e.follow),
                               tntFlash(e), e.level,
                               static_cast<uint16_t>(std::clamp(e.health, 0, 65535)),
                               static_cast<uint16_t>(std::clamp(e.max_health, 0, 65535)), e.elite,
                               e.pitch, e.variant, e.chill_ms > 0,
                               e.kind == EntityKind::Arrow ? e.arrow_enchant : e.item.enchant});
    }
    for (const auto &[pid, other] : players) {
      if (pid == ps->id || other.vitals.dead()) continue;
      if (glm::distance(other.position, ps->position) > kEntityViewRange) continue;
      snap.players.push_back({pid, other.name, other.position, other.yaw, other.pitch,
                              other.crouch, other.sleeping_in.has_value(), false,
                              other.riding ? other.riding->boat : 0,
                              static_cast<uint8_t>(other.riding ? other.riding->seat : 0),
                              other.look, wornBy(other.inventory.armor()),
                              static_cast<uint8_t>(levelFor(other.xp)),
                              other.inventory.slot(other.selected_slot).id, other.swings,
                              other.breaking && nowMs() - other.breaking->since_ms < kDigShownMs,
                              other.drawing_since_ms
                                  ? drawByte(drawFraction(
                                        static_cast<float>(nowMs() - *other.drawing_since_ms) / 1000.0f))
                                  : uint8_t(0),
                              other.inventory.slot(other.selected_slot).enchant});
    }
    client.link->deliver(std::move(snap));
  }
}

// ─── Vitals ────────────────────────────────────────────────────────────

void Game::flushVitals() {
  for (Client &client : clients) {
    PlayerState *ps = playerFor(client);
    if (!ps) continue;
    const Vitals &v = ps->vitals;
    VitalsChanged now{v.health(), v.stamina(), v.breath(), v.canSprint(), v.dead()};
    now.fed_s = (v.fedMs() + 999) / 1000;
    now.max_health = v.maxHealth();
    now.max_stamina = v.maxStamina();
    now.regen_blocked = rules().drain && needsFood(g_settings.difficulty) && !v.dead() &&
                        !v.wellFed() && v.health() < v.maxHealth();
    if (ps->vitals_sent == now) continue;
    ps->vitals_sent = now;
    client.link->deliver(now);
  }
}

glm::vec3 Game::respawnPoint() {
  if (!respawn_point) respawn_point = world_.findSpawn();
  return *respawn_point;
}

// ─── Zones and creature levels ─────────────────────────────────────────

float Game::distanceFromSpawn(glm::vec3 at) {
  const glm::vec3 spawn = respawnPoint();
  return glm::distance(glm::vec2(at.x, at.z), glm::vec2(spawn.x, spawn.z));
}

bool Game::nearBed(glm::vec3 at) const {
  constexpr float kSafe = 32.0f;
  auto close = [&](const std::optional<glm::ivec3> &bed) {
    return bed && glm::distance(glm::vec3(*bed) + 0.5f, at) <= kSafe &&
           bedStillAt(*bed); // a bed taken away guards nothing
  };
  for (const auto &[id, ps] : players)
    if (close(ps.bed)) return true;
  for (const auto &[name, rec] : guest_records) // theirs too, while they're away
    if (close(rec.player.bed)) return true;
  return false;
}

SpawnHooks Game::spawnHooks() {
  SpawnHooks hooks;
  hooks.allow = [this](const SpawnRule &rule, glm::vec3 at) {
    return !rule.hostile || !nearBed(at);
  };
  hooks.spawned = [this](Entity &e, const SpawnRule &rule) {
    const int zone = zoneAt(distanceFromSpawn(e.body.position));
    const bool cave =
        rule.placement == Placement::Cave || rule.placement == Placement::CaveWater;
    const float day = clock_.fractionOfDay();
    std::uniform_int_distribution<int> roll(0, kZones[zone].max_level - kZones[zone].min_level);
    e.level = static_cast<uint8_t>(
        creatureLevel(zone, roll(rng_), cave ? depthLevels(e.body.position.y, kSeaLevel) : 0,
                      isNight(day)));
    e.health = e.max_health = creatureHealth(e.health, e.level);
    if ((isEnemy(e.kind) || isAggressive(e.kind)) && zone > 0 &&
        g_settings.difficulty != Difficulty::Peaceful && // no prizes without a fight
        std::uniform_real_distribution<float>(0.0f, 1.0f)(rng_) < kEliteChance)
      makeElite(e);
  };
  return hooks;
}

bool Game::makeElite(Entity &e) {
  for (const auto &[id, other] : entities_.all())
    if (other.elite && glm::distance(other.body.position, e.body.position) < kEliteSpacing)
      return false;
  e.elite = true;
  e.level = static_cast<uint8_t>(std::min(kMaxLevel, e.level + kEliteLevels));
  e.health = e.max_health = e.max_health * kEliteHealth;
  for (Client &client : clients) {
    PlayerState *ps = playerFor(client);
    if (ps && glm::distance(ps->position, e.body.position) <= kEliteNotice)
      client.link->deliver(Notice{"Something fierce is near: " + std::string(eliteName(e.id))});
  }
  return true;
}

void Game::announceZones() {
  if (!rules().xp) return;
  for (Client &client : clients) {
    PlayerState *ps = playerFor(client);
    if (!ps || ps->vitals.dead()) continue;
    const float distance = distanceFromSpawn(ps->position);
    const int now = ps->zone < 0 ? zoneAt(distance) : zoneFrom(ps->zone, distance);
    const Zone &z = kZones[now];
    const std::string levels = std::string(z.name) + ": creatures level " +
                               std::to_string(z.min_level) + " to " + std::to_string(z.max_level);
    const uint8_t bit = static_cast<uint8_t>(1u << now);
    if (now > 0 && !(ps->zones_found & bit)) { // the first time: it's worth XP
      ps->zones_found |= bit;
      client.link->deliver(Notice{"You discovered " + levels});
      awardXp(*ps, kZoneXp[now], XpSource::Discovery);
    } else if (ps->zone >= 0 && now != ps->zone) {
      client.link->deliver(Notice{levels});
    }
    ps->zone = now;
  }
}

// Back to their bed, or the world spawn, with full vitals. The inventory is
// kept.
void Game::respawn(Client &client, PlayerState &ps) {
  ps.vitals.reset();
  ps.fall.reset();
  ps.burning_ms = ps.burn_tick_ms = 0;
  ps.dead_ms = 0;
  if (ps.bed && !bedStillAt(*ps.bed)) {
    ps.bed.reset();
    client.link->deliver(Notice{"Your bed is missing"});
  }
  ps.position = ps.bed ? besideBed(*ps.bed) : respawnPoint();
  ++ps.respawn;
  client.link->deliver(Respawned{ps.position, ps.respawn});
}

void Game::rescueFromVoid(Client &client, PlayerState &ps) {
  glm::vec3 to = respawnPoint();
  const int x = static_cast<int>(std::floor(ps.position.x));
  const int z = static_cast<int>(std::floor(ps.position.z));
  for (int y = kChunkHeight - 1; y >= 0; --y)
    if (world_.getBlockAt(glm::vec3(x + 0.5f, y + 0.5f, z + 0.5f)) != BlockType::AIR) {
      to = glm::vec3(x + 0.5f, y + 1.0f, z + 0.5f);
      break;
    }
  ps.fall.reset();
  ps.position = to;
  ++ps.respawn; // moves sent from down there are stale now
  client.link->deliver(Respawned{ps.position, ps.respawn});
}

// ─── Deaths and burning ────────────────────────────────────────────────

void Game::killEntity(EntityId id) {
  Entity *e = entities_.find(id);
  if (!e) return;
  const EntityTypeDef &def = entityType(e->kind);
  std::uniform_real_distribution<float> side(-1.0f, 1.0f);
  std::uniform_real_distribution<float> roll(0.0f, 1.0f);
  glm::vec3 at = e->body.position + glm::vec3(0.0f, 0.3f, 0.0f);
  const bool lucky = e->lucky && killCredited(*e);
  for (ItemStack drop : def.drops) {
    if (lucky && std::uniform_int_distribution<int>(1, kLuckyDropOdds)(rng_) == 1) ++drop.count;
    dropItem(drop, at, {side(rng_), 4.0f, side(rng_)}, kBreakDropDelayMs);
  }
  for (const ChanceDrop &drop : def.chance_drops)
    if (roll(rng_) < drop.chance || (lucky && roll(rng_) < drop.chance)) // Lucky: a second go
      dropItem(drop.stack, at, {side(rng_), 4.0f, side(rng_)}, kBreakDropDelayMs);
  // An elite's prize: gems, more and better the higher it was.
  if (e->elite && killCredited(*e)) {
    const ItemId gem = roll(rng_) < 0.5f ? ItemId::EMERALD : ItemId::RUBY;
    dropItem({gem, static_cast<uint16_t>(1 + e->level / 8)}, at, {side(rng_), 4.0f, side(rng_)},
             kBreakDropDelayMs);
    if (e->level >= 14)
      dropItem({ItemId::DIAMOND, 1}, at, {side(rng_), 4.0f, side(rng_)}, kBreakDropDelayMs);
  }
  awardKill(*e);
  entities_.remove(id);
}

bool Game::touchesLava(glm::vec3 feet, float half_width, float height) const {
  const glm::ivec3 lo(glm::floor(feet - glm::vec3(half_width, 0.0f, half_width)));
  const glm::ivec3 hi(glm::floor(feet + glm::vec3(half_width, height, half_width)));
  for (int y = std::max(lo.y, 0); y <= std::min(hi.y, kChunkHeight - 1); ++y)
    for (int z = lo.z; z <= hi.z; ++z)
      for (int x = lo.x; x <= hi.x; ++x)
        if (isLava(world_.getBlockAt(glm::vec3(x, y, z) + 0.5f))) return true;
  return false;
}

void Game::burnEntities() {
  std::vector<EntityId> dead;
  for (auto &[id, e] : entities_.all()) {
    // A creature in lava catches fire, and burns four times as fast while
    // it's in it. Not a tamed pet: it got there following its owner. Nor
    // what can't be hurt (a dropped item, a boat, lit TNT), nor an animal:
    // only a hunter's hits hurt those.
    const bool in_lava = entityType(e.kind).max_health > 0 && !e.pet && !isAnimal(e.kind) &&
                         touchesLava(e.body.position, e.body.half_width, e.body.height);
    if (in_lava && e.burning_ms < kBurnMs - kTickMs) // in it goes
      broadcast(SoundCue{Cue::Hiss, e.body.position});
    if (in_lava) e.burning_ms = std::max(e.burning_ms, kBurnMs);
    if (e.burning_ms <= 0) continue;
    e.burning_ms -= kTickMs;
    e.burn_tick_ms += in_lava ? 4 * kTickMs : kTickMs;
    if (e.burn_tick_ms < 1000) continue;
    e.burn_tick_ms -= 1000;
    e.health -= 1;
    e.hurt_ms = kHurtFlashMs;
    if (e.health <= 0) dead.push_back(id);
  }
  for (EntityId id : dead) killEntity(id);
}

// ─── Furnaces ──────────────────────────────────────────────────────────

const Furnace *Game::furnaceAt(glm::ivec3 pos) const {
  auto it = furnaces_.find(pos);
  return it == furnaces_.end() ? nullptr : &it->second;
}

void Game::tickFurnaces() {
  // Viewers see slot changes at once and the gauges move four times a second.
  const bool gauges = tick_count % (250 / kTickMs) == 0;
  for (auto &[pos, furnace] : furnaces_) {
    FurnaceStep step = tickFurnace(furnace, kTickMs);
    if (step.lit_changed) showFurnaceLit(pos, furnace.lit());
    if (step.slots_changed || step.lit_changed || (gauges && furnace.lit()))
      sendContainerToViewers(pos);
  }
  // Walked away, or the furnace or chest is gone: it closes for them.
  for (Client &c : clients)
    if (PlayerState *ps = playerFor(c);
        ps && ps->open_container && !openFurnace(*ps) && !openChest(*ps))
      closeContainer(c, *ps);
}

void Game::showFurnaceLit(glm::ivec3 pos, bool lit) {
  BlockType look = lit ? BlockType::FURNACE_LIT : BlockType::FURNACE;
  world_.applyEdit(pos, look); // recorded even if the chunk isn't loaded
  broadcast(BlockChanged{pos, look});
}

void Game::spillFurnace(glm::ivec3 pos) {
  auto it = furnaces_.find(pos);
  if (it == furnaces_.end()) return;
  std::uniform_real_distribution<float> side(-1.0f, 1.0f);
  for (const ItemStack &s : {it->second.input, it->second.fuel, it->second.output})
    if (!s.empty())
      dropItem(s, glm::vec3(pos) + glm::vec3(0.5f, 0.3f, 0.5f), {side(rng_), 4.0f, side(rng_)},
               kBreakDropDelayMs);
  furnaces_.erase(it);
}

// ─── Chests ────────────────────────────────────────────────────────────

const Chest *Game::chestAt(glm::ivec3 pos) const {
  auto it = chests_.find(pos);
  return it == chests_.end() ? nullptr : &it->second;
}

void Game::spillChest(glm::ivec3 pos) {
  auto it = chests_.find(pos);
  if (it == chests_.end()) return;
  std::uniform_real_distribution<float> side(-1.0f, 1.0f);
  for (const ItemStack &s : it->second)
    if (!s.empty())
      dropItem(s, glm::vec3(pos) + glm::vec3(0.5f, 0.3f, 0.5f), {side(rng_), 4.0f, side(rng_)},
               kBreakDropDelayMs);
  chests_.erase(it);
}

bool Game::unlockTreasure(Client &client, PlayerState &ps, glm::ivec3 pos) {
  if (ps.inventory.slot(ps.selected_slot).id != ItemId::TREASURE_KEY) return false;
  ps.inventory.take(ps.selected_slot, 1);
  sendInventory(client, ps);
  recordDeed(ps, Deed::OpenedTreasure);
  world_.setBlockAt(pos, BlockType::CHEST);
  broadcast(BlockChanged{pos, BlockType::CHEST});
  chests_[pos] = rollTreasure(rng_);
  return true;
}

// ─── Commands ──────────────────────────────────────────────────────────

// Every Command alternative needs an apply() overload; a missing one is a
// compile error here rather than a silently dropped command.
void Game::apply(Client &client, const Command &cmd) {
  std::visit([&](const auto &c) { apply(client, c); }, cmd);
}

void Game::apply(Client &client, const Join &cmd) {
  if (client.player) return; // already joined

  PlayerState ps;
  ps.id = next_player_id;
  ps.name = cmd.name.empty() ? "Player" + std::to_string(ps.id) : cmd.name;
  if (!validName(ps.name))
    return client.link->deliver(JoinRefused{"Names are 1-16 letters, digits, _ or -"});
  ps.look = sanitized(cmd.look);
  for (const auto &[id, other] : players)
    if (other.name == ps.name) return client.link->deliver(JoinRefused{"Name already in use"});
  if (players.size() >= kMaxPlayers) return client.link->deliver(JoinRefused{"Game is full"});
  ++next_player_id;
  const WorldSave::GuestRecord *rec =
      client.role == Role::Guest ? guestRecord(ps.name) : nullptr;
  const bool saved_host = !rec && client.role == Role::Host && saved_player;
  if (rec) {
    ps.position = rec->player.position;
    ps.yaw = rec->player.yaw;
    ps.pitch = rec->player.pitch;
    ps.selected_slot = rec->player.selected_slot;
    ps.fly = rec->player.fly_mode != 0;
    ps.bed = rec->player.bed;
    ps.pins = rec->player.pins;
  } else if (client.role == Role::Host && saved_player) {
    ps.position = saved_player->position;
    ps.yaw = saved_player->yaw;
    ps.pitch = saved_player->pitch;
    ps.selected_slot = saved_player->selected_slot;
    ps.fly = saved_player->fly_mode != 0;
    ps.bed = saved_player->bed;
    ps.pins = saved_player->pins;
    saved_player.reset();
  } else {
    ps.position = respawnPoint();
  }
  // A guest gets their record's inventory and the host takes over the saved
  // one, like the saved player; anyone without one starts with the kit.
  if (rec) {
    restoreSlots(ps.inventory, rec->inventory);
    for (ItemId id : rec->discovered) see(ps.seen, id);
    ps.journal = rec->journal;
    ps.xp = rec->progress.xp;
    for (ItemId id : rec->progress.crafted) see(ps.crafted, id);
    restoreHealth(ps, rec->progress.health);
    ps.zones_found = rec->progress.zones;
    ps.feats = rec->progress.feats;
    ps.coins = rec->progress.coins;
  } else if (client.role == Role::Host && saved_inventory) {
    restoreSlots(ps.inventory, *saved_inventory);
    saved_inventory.reset();
  } else {
    ps.inventory = starterKit();
  }

  if (client.role == Role::Host && saved_discovered) {
    for (ItemId id : *saved_discovered) see(ps.seen, id);
    saved_discovered.reset();
  }
  if (client.role == Role::Host && saved_journal) {
    ps.journal = *saved_journal;
    saved_journal.reset();
  }
  if (client.role == Role::Host && saved_progress) {
    ps.xp = saved_progress->xp;
    for (ItemId id : saved_progress->crafted) see(ps.crafted, id);
    restoreHealth(ps, saved_progress->health);
    ps.zones_found = saved_progress->zones;
    ps.feats = saved_progress->feats;
    ps.coins = saved_progress->coins;
    saved_progress.reset();
  }
  // A pet tamed before the journal still counts.
  if (mode_ == GameMode::Survival)
    for (const auto &[eid, e] : entities_.all())
      if (e.pet && ownsPet(client, ps, *e.pet)) ps.journal.set(Deed::TamedPet);

  // A guest builds its own copy of the world before it hears it has joined.
  if (client.role == Role::Guest)
    client.link->deliver(Welcome{seed_, noise_offset_,
                                 clock_.time_of_day, g_settings.time_scale,
                                 world_.editList(), worldgen_});
  for (Client &other : clients)
    if (other.player) other.link->deliver(PlayerJoined{ps.id, ps.name});
  PlayerState &joined = players[ps.id] = std::move(ps);
  client.player = joined.id;
  // Flying from a creative visit doesn't carry into survival.
  if (!rules().fly) joined.fly = false;
  // A saved slot is only a hint: one off the hotbar (a damaged file) is the first.
  if (joined.selected_slot < 0 || joined.selected_slot >= kHotbarSlots) joined.selected_slot = 0;
  client.link->deliver(Joined{joined.id, joined.position, joined.yaw, joined.pitch,
                              joined.selected_slot, joined.fly, mode_});
  sendInventory(client, joined);
  refreshBreath(joined);
  client.link->deliver(ProgressState{joined.xp, 0, XpSource::Mining, joined.feats});
  client.link->deliver(CoinState{joined.coins, 0});
  if (rules().xp && featWaiting(joined.feats, levelFor(joined.xp)))
    client.link->deliver(Notice{"You have a feat to choose: press K"});
  retakeSeat(client, joined, saved_host);
  size_t skip = chat_history.size() > kChatOnJoin ? chat_history.size() - kChatOnJoin : 0;
  for (size_t i = skip; i < chat_history.size(); ++i) {
    ChatMessage old = chat_history[i];
    old.history = true;
    client.link->deliver(old);
  }
  postChat(0, "", joined.name + " joined the game");
}

void Game::apply(Client &client, const MovePlayer &cmd) {
  PlayerState *ps = playerFor(client);
  // The dead stay put until they respawn, and moves from before the respawn
  // (still in flight when it happened) are stale.
  if (!ps || ps->vitals.dead() || cmd.respawn != ps->respawn) return;
  // In bed, the Game holds them there; they get up with LeaveBed.
  if (ps->sleeping_in) return;
  // In a boat, they sit in their seat and only look around; the driver
  // also says where they steered the boat.
  if (ps->riding) {
    ps->yaw = cmd.yaw;
    ps->pitch = cmd.pitch;
    ps->crouch = false;
    ps->activity = {};
    ps->fall.reset();
    Entity *boat = entities_.find(ps->riding->boat);
    if (!boat) return;
    if (ps->riding->seat == 0 && cmd.boat == boat->id) {
      const bool ok = isMount(boat->kind)
                          ? horseMoveAllowed(world_, boat->body.position, cmd.boat_position,
                                             boat->kind)
                          : boatMoveAllowed(world_, boat->body.position, cmd.boat_position);
      if (ok) {
        boat->body.position = cmd.boat_position;
        boat->yaw = std::fmod(std::fmod(cmd.boat_yaw, 360.0f) + 360.0f, 360.0f);
      } else {
        // Back where the Game has it, so the two agree again.
        client.link->deliver(Riding{boat->id, 0, boat->body.position, boat->yaw, boat->kind});
      }
    }
    seatRiders(*boat);
    return;
  }
  if (cmd.position.y < kVoidY) {
    ps->position = cmd.position;
    return rescueFromVoid(client, *ps);
  }
  ps->position = cmd.position;
  ps->yaw = cmd.yaw;
  ps->pitch = cmd.pitch;
  ps->fly = cmd.fly;
  ps->crouch = cmd.crouch;
  ps->activity = {cmd.sprinting, cmd.eyes_underwater, cmd.fly};

  // A ladder is safe, like water: a fall onto one hurts nothing, and the
  // next is measured from there. The Game looks for itself.
  PhysicsBody body;
  body.position = cmd.position;
  const bool on_ladder = body.onLadder(&world_);
  int fall = ps->fall.update(cmd.position.y, cmd.on_ground, cmd.in_water || on_ladder, cmd.fly);
  if (fall > 0 && rules().damage) {
    const bool light = ps->inventory.slot(kArmorSlot0 + static_cast<int>(ArmorPiece::Boots))
                           .enchant == Enchant::FeatherFall;
    hurt(*ps, fall * Vitals::kHpScale / (light ? 2 : 1), Harm::Plain);
    ps->hurt_by = "fell too far";
  }
}

void Game::apply(Client &client, const SelectSlot &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps) return;
  // Same rule as the client's Player: out-of-range selections are ignored.
  if (cmd.slot < 0 || cmd.slot >= kHotbarSlots)
    return reject(client, "hotbar slot out of range");
  ps->selected_slot = cmd.slot;
  ps->drawing_since_ms.reset(); // a bow half drawn is put down
}

void Game::apply(Client &client, const BreakBlock &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead()) return;
  if (ps->sleeping_in) return reject(client, "break: in bed");
  if (ps->riding) return reject(client, "break: in a boat");
  if (cmd.pos.y < 0 || cmd.pos.y >= kChunkHeight)
    return reject(client, "break: outside world height");
  if (!inReach(*ps, cmd.pos)) return reject(client, "break: out of reach");

  BlockType target = world_.getBlockAt(glm::vec3(cmd.pos) + 0.5f);
  if (target == BlockType::AIR) return reject(client, "break: nothing there");
  if (target == BlockType::BEDROCK || isLiquid(target) ||
      target == BlockType::TREASURE_CHEST)
    return reject(client, "break: unbreakable block");

  // Survival: ore holds until there's a pickaxe good enough to get its drop.
  const ItemStack in_hand = working(ps->inventory.slot(ps->selected_slot)); // worn out: a bare hand
  const ItemId held = in_hand.id;
  const Enchant enchant = in_hand.enchant;
  if (rules().block_drops && pickaxeNeeded(target, held) != ItemId::NONE)
    return reject(client, "break: needs a better pickaxe");

  // Survival: it takes as long as the block and the tool in hand say, from
  // the StartBreak on this block (judged by what's held now).
  if (rules().timed_mining) {
    int need = breakMs(target, held, enchant);
    if (rules().xp) need = minedMs(need, miningPercent(levelFor(ps->xp)));
    bool started = ps->breaking && ps->breaking->pos == cmd.pos;
    if (!started || nowMs() - ps->breaking->since_ms + kBreakSlackMs < static_cast<uint64_t>(need))
      return reject(client, "break: not yet");
    ps->breaking.reset();
  }

  ++ps->swings;
  const bool natural = !world_.edited(cmd.pos); // asked before it's cleared
  const BlockType dug = target;
  const bool ripe = isCrop(target) && cropRipe(target);

  clearBlock(cmd.pos);
  // One sound for what was hit; whatever falls with it is quiet.
  broadcast(SoundCue{Cue::BlockBreak, glm::vec3(cmd.pos) + 0.5f, target});
  spillFurnace(cmd.pos);
  spillChest(cmd.pos);
  // A door goes as a whole, whichever half was hit, and drops one door.
  if (isDoor(target)) {
    glm::ivec3 other = cmd.pos + glm::ivec3(0, doorTop(target) ? -1 : 1, 0);
    if (isDoor(world_.getBlockAt(glm::vec3(other) + 0.5f))) {
      clearBlock(other);
    }
    target = doorBlock(false, doorFacing(target), false);
  }
  // So does a bed, dropping one of its colour.
  if (isBed(target)) {
    glm::ivec3 other = bedOther(cmd.pos, target);
    if (isBed(world_.getBlockAt(glm::vec3(other) + 0.5f))) {
      clearBlock(other);
    }
    target = bedBlock(bedColour(target), false, bedFacing(target));
  }
  popDoorAbove(cmd.pos);
  popBedAbove(cmd.pos);
  popCropAbove(cmd.pos);
  popUnsupported(cmd.pos);
  crops_.erase(cmd.pos);
  soil_.erase(cmd.pos);

  // Timber and Wide take more with it, for the one use; crouch for just one.
  if (!ps->crouch) {
    std::vector<glm::ivec3> more;
    if (enchant == Enchant::Timber && natural && isTreeLog(dug)) more = treeFrom(cmd.pos, dug);
    if (enchant == Enchant::Wide && natural && toughness(dug).best == ToolKind::Shovel)
      more = patchAround(cmd.pos, *ps);
    for (glm::ivec3 pos : more) breakWith(*ps, pos, held);
  }

  // Survival: collect the drop, if the tool was good enough for it; a crop
  // gives its harvest.
  if (!rules().block_drops) return;
  auto lucky = [&](Feat f) {
    return hasFeat(*ps, f) && std::uniform_int_distribution<int>(1, kLuckyOdds)(rng_) == 1;
  };
  if (isCrop(target)) {
    std::vector<ItemStack> crop = harvest(target, rng_);
    if (ripe && !crop.empty() && lucky(Feat::GreenThumb)) ++crop.front().count;
    if (ripe && !crop.empty() && enchant == Enchant::Bounty) ++crop.front().count;
    for (const ItemStack &got : crop) giveOrDrop(*ps, got, cmd.pos);
  } else if (auto drop = dropOf(target); drop && dropsWith(target, held)) {
    ItemStack got{*drop, 1};
    // A second from ore: half the time with a diamond pickaxe, one in three
    // with an emerald one.
    const int odds = held == ItemId::DIAMOND_PICKAXE   ? 2
                     : held == ItemId::EMERALD_PICKAXE ? 3
                                                       : 0;
    if (odds && isOre(target) && std::uniform_int_distribution<int>(1, odds)(rng_) == 1)
      got.count = 2;
    // Only the world's own ore: one put back gives nothing more.
    if (natural && isOre(target) && lucky(Feat::Prospector)) ++got.count;
    if (natural && isOre(target) && enchant == Enchant::Paydirt &&
        std::uniform_int_distribution<int>(1, kPaydirtOdds)(rng_) == 1)
      ++got.count;
    if (isOre(target) && enchant == Enchant::Molten)
      if (const std::optional<ItemId> ingot = smeltResult(got.id)) got.id = *ingot;
    giveOrDrop(*ps, got, cmd.pos);
  }
  // What's picked at once (crops, plants, torches) doesn't wear the tool.
  if (rules().timed_mining && toughness(target).hand_ms > 0) wearHeldTool(client, *ps);
  sendInventory(client, *ps);
  if (ripe) awardXp(*ps, kXpHarvest, XpSource::Farming);
  else if (natural && dropsWith(dug, held)) awardXp(*ps, xpForBlock(dug), XpSource::Mining);
}

void Game::breakWith(PlayerState &ps, glm::ivec3 pos, ItemId held) {
  const BlockType b = world_.getBlockAt(glm::vec3(pos) + 0.5f);
  clearBlock(pos);
  popDoorAbove(pos);
  popBedAbove(pos);
  popCropAbove(pos);
  popUnsupported(pos);
  crops_.erase(pos);
  soil_.erase(pos);
  // A felled tree's leaves are lost: there'd be a pack full of them.
  if (!rules().block_drops || isTreeLeaf(b) || !dropsWith(b, held)) return;
  if (auto drop = dropOf(b)) giveOrDrop(ps, {*drop, 1}, pos);
}

std::vector<glm::ivec3> Game::treeFrom(glm::ivec3 cut, BlockType log) const {
  constexpr size_t kMostLogs = 96, kMostLeaves = 400;
  constexpr int kReach = 7;     // sideways from the cut
  constexpr int kLeafSteps = 4; // from the nearest of its logs
  constexpr int kOthers = 3;    // leaves this near another tree's log are that tree's
  auto at = [&](glm::ivec3 p) { return world_.getBlockAt(glm::vec3(p) + 0.5f); };
  auto near = [&](glm::ivec3 p) {
    return p.y >= 0 && p.y < kChunkHeight && std::abs(p.x - cut.x) <= kReach &&
           std::abs(p.z - cut.z) <= kReach;
  };
  std::vector<glm::ivec3> logs{cut};
  auto has = [](const std::vector<glm::ivec3> &all, glm::ivec3 p) {
    return std::find(all.begin(), all.end(), p) != all.end();
  };
  for (size_t i = 0; i < logs.size() && logs.size() < kMostLogs; ++i)
    for (int dy = -1; dy <= 1; ++dy)
      for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
          const glm::ivec3 p = logs[i] + glm::ivec3(dx, dy, dz);
          if (near(p) && at(p) == log && !world_.edited(p) && !has(logs, p)) logs.push_back(p);
        }

  std::vector<glm::ivec3> leaves, edge = logs;
  for (int step = 0; step < kLeafSteps; ++step) {
    std::vector<glm::ivec3> next;
    for (glm::ivec3 from : edge)
      for (glm::ivec3 d : {glm::ivec3{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}) {
        const glm::ivec3 p = from + d;
        if (leaves.size() >= kMostLeaves || !near(p) || !isTreeLeaf(at(p)) || world_.edited(p) ||
            has(leaves, p))
          continue;
        leaves.push_back(p);
        next.push_back(p);
      }
    edge = std::move(next);
  }
  std::erase_if(leaves, [&](glm::ivec3 leaf) {
    for (int dy = -kOthers; dy <= kOthers; ++dy)
      for (int dz = -kOthers; dz <= kOthers; ++dz)
        for (int dx = -kOthers; dx <= kOthers; ++dx) {
          const glm::ivec3 p = leaf + glm::ivec3(dx, dy, dz);
          if (isTreeLog(at(p)) && !has(logs, p)) return true;
        }
    return false;
  });

  logs.erase(logs.begin()); // the cut one is gone already
  logs.insert(logs.end(), leaves.begin(), leaves.end());
  return logs;
}

std::vector<glm::ivec3> Game::patchAround(glm::ivec3 pos, const PlayerState &ps) const {
  // Flat when they look well up or down, else a wall across their way, which
  // never goes below their feet.
  const glm::vec3 look = glm::abs(aimDirection(ps.yaw, ps.pitch));
  const int across = look.y > 0.7f ? 1 : look.x > look.z ? 0 : 2;
  const int floor = static_cast<int>(std::floor(ps.position.y + 0.01f));
  std::vector<glm::ivec3> out;
  for (int a = -1; a <= 1; ++a)
    for (int b = -1; b <= 1; ++b) {
      if (a == 0 && b == 0) continue;
      glm::ivec3 p = pos;
      p[(across + 1) % 3] += a;
      p[(across + 2) % 3] += b;
      if (p.y < 0 || p.y >= kChunkHeight || world_.edited(p)) continue;
      if (across != 1 && p.y < floor && pos.y >= floor) continue;
      const BlockType type = world_.getBlockAt(glm::vec3(p) + 0.5f);
      if (toughness(type).best == ToolKind::Shovel && !isFarmland(type)) out.push_back(p);
    }
  return out;
}

void Game::apply(Client &client, const StartBreak &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead() || ps->riding) return;
  ps->breaking = PlayerState::Breaking{cmd.pos, nowMs()};
  ++ps->swings; // they've started in on it
}

void Game::apply(Client &client, const StopBreak &) {
  if (PlayerState *ps = playerFor(client)) ps->breaking.reset();
}

bool Game::wearHeldTool(Client &client, PlayerState &ps) {
  if (toolOf(ps.inventory.slot(ps.selected_slot).id).kind == ToolKind::None) return false;
  return spendUse(client, ps);
}

bool Game::spendUse(Client &client, PlayerState &ps) {
  ItemStack held = ps.inventory.slot(ps.selected_slot);
  int uses = usesOf(held.id);
  if (uses <= 0 || wornOut(held)) return false;
  if (held.enchant == Enchant::Sturdy && dice_.oneIn(kSturdyOdds)) return false; // cost nothing
  if (++held.wear >= uses && held.enchant != Enchant::None) { // kept, to be mended
    ps.inventory.set(ps.selected_slot, held);
    client.link->deliver(Notice{"Your " + stackName(held) + " is worn out! Repair it to use it again."});
    broadcast(SoundCue{Cue::ToolSnap, ps.position + glm::vec3(0.0f, ps.height() / 2, 0.0f)});
  } else if (held.wear >= uses) {
    ps.inventory.set(ps.selected_slot, {});
    client.link->deliver(ToolBroke{held.id});
    broadcast(SoundCue{Cue::ToolSnap, ps.position + glm::vec3(0.0f, ps.height() / 2, 0.0f)});
  } else {
    ps.inventory.set(ps.selected_slot, held);
  }
  return true;
}

void Game::apply(Client &client, const PlaceBlock &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead()) return;
  if (ps->sleeping_in) return reject(client, "place: in bed");
  if (ps->riding) return reject(client, "place: in a boat");

  const ItemStack &held = ps->inventory.slot(ps->selected_slot);
  if (held.empty()) return reject(client, "place: nothing held");
  if (held.id == ItemId::WOODEN_DOOR) return placeDoor(client, *ps, cmd.pos);
  if (isBedItem(held.id)) return placeBed(client, *ps, cmd.pos);
  std::optional<BlockType> block = itemDef(held.id).places;
  if (!block) return reject(client, "place: held item isn't a block");

  if (cmd.pos.y < 0 || cmd.pos.y >= kChunkHeight)
    return reject(client, "place: outside world height");
  if (!inReach(*ps, cmd.pos)) return reject(client, "place: out of reach");

  // An unloaded cell reads as AIR but World::setBlockAt would drop the edit.
  int cx = static_cast<int>(std::floor(static_cast<float>(cmd.pos.x) / kChunkWidth));
  int cz = static_cast<int>(std::floor(static_cast<float>(cmd.pos.z) / kChunkDepth));
  if (!world_.hasChunk(cx, cz)) return reject(client, "place: chunk not loaded");
  ++ps->swings;

  BlockType placed = *block;
  glm::ivec3 pos = cmd.pos;
  // A slab goes in the top of its cell when put under a block, or on a side
  // aimed at above its middle, so what's built on it sits flush.
  const glm::ivec3 under = cmd.pos - glm::ivec3(0, 1, 0);
  const glm::ivec3 over = cmd.pos + glm::ivec3(0, 1, 0);
  const bool top_slab = isSlab(placed) && (cmd.against == glm::ivec3(0, 1, 0) ||
                                           (cmd.against.y == 0 && cmd.upper));
  if (top_slab) placed = topSlabBlock(shapeMaterialIndex(placed));
  // A slab put on top of the same slab, or a top slab under the same top
  // slab, makes the two one full block.
  if (isSlab(placed) && !top_slab && cmd.against == glm::ivec3(0, -1, 0) &&
      world_.getBlockAt(glm::vec3(under) + 0.5f) == placed) {
    pos = under;
    placed = shapeMaterial(placed);
  } else if (top_slab && cmd.against == glm::ivec3(0, 1, 0) &&
             world_.getBlockAt(glm::vec3(over) + 0.5f) == placed) {
    pos = over;
    placed = shapeMaterial(placed);
  } else {
    // Only air, liquid or grassy plants can be replaced.
    BlockType existing = world_.getBlockAt(glm::vec3(cmd.pos) + 0.5f);
    if (existing != BlockType::AIR && !isLiquid(existing) && !isReplaceable(existing))
      return reject(client, "place: cell occupied");
    // A plant, a torch or a cake goes on its own ground (a torch on a floor
    // or a wall), in the air.
    if (needsSupport(placed)) {
      if (isLiquid(existing)) return reject(client, "place: not in water");
      if (placed == BlockType::TORCH) {
        std::optional<BlockType> torch = torchFor(cmd.against);
        if (!torch) return reject(client, "place: torches go on floors and walls");
        placed = *torch;
      }
      if (placed == BlockType::LADDER_N) {
        std::optional<BlockType> ladder = ladderFor(cmd.against);
        if (!ladder) return reject(client, "place: ladders go on the side of a block");
        placed = *ladder;
      }
      const BlockType ground = world_.getBlockAt(glm::vec3(cmd.pos + supportOf(placed)) + 0.5f);
      if (!growsOn(placed, ground, isSolidGround(ground)))
        return reject(client, "place: it can't go there");
    }
    // A stair's high side goes away from whoever places it.
    if (isStair(placed)) placed = turned(placed, doorFacingForYaw(ps->yaw));
    // A gate goes across the way they look, shut.
    if (isGate(placed)) {
      const DoorFacing f = doorFacingForYaw(ps->yaw);
      placed = gateBlock(f == DoorFacing::North || f == DoorFacing::South, false);
    }
  }
  // What's walked through can go where someone stands.
  if (blocksMovement(placed) && overlapsAnyPlayer(pos))
    return reject(client, "place: inside a player");
  if (blocksMovement(placed) && overlapsCreature(pos))
    return reject(client, "place: something is there");
  if (overlapsBoat(pos)) return reject(client, "place: a boat is there");

  // A bush put back has to ripen again: moving one mustn't be a free harvest.
  if (placed == BlockType::BERRY_BUSH && rules().consume_blocks) {
    placed = BlockType::BERRY_BUSH_BARE;
    crops_[pos] = {kBushRipenMs};
  }
  world_.setBlockAt(pos, placed);
  broadcast(BlockChanged{pos, placed});
  broadcast(SoundCue{Cue::BlockPlace, glm::vec3(pos) + 0.5f, placed});
  packSoilUnder(pos);
  wakeLavaAround(pos); // it may plug a flow, or be lava
  // It may plug a flow of water too; and a slab or a stair in water holds
  // water in the half it leaves, which flows on into any air beside it.
  wakeWaterAround(pos);
  if (*block == BlockType::FURNACE) furnaces_[pos] = Furnace{};
  if (*block == BlockType::CHEST) chests_[pos] = Chest{};
  if (rules().consume_blocks) {
    ps->inventory.take(ps->selected_slot, 1);
    sendInventory(client, *ps);
  }
}

// ─── Doors ─────────────────────────────────────────────────────────────

void Game::setDoor(glm::ivec3 bottom, BlockType bottom_half) {
  const glm::ivec3 top = bottom + glm::ivec3(0, 1, 0);
  const BlockType top_half = doorBlock(true, doorFacing(bottom_half), doorOpen(bottom_half));
  world_.setBlockAt(bottom, bottom_half);
  world_.setBlockAt(top, top_half);
  wakeLavaAround(bottom);
  wakeLavaAround(top);
  broadcast(BlockChanged{bottom, bottom_half});
  broadcast(BlockChanged{top, top_half});
}

void Game::placeDoor(Client &client, PlayerState &ps, glm::ivec3 pos) {
  if (pos.y < 1 || pos.y + 1 >= kChunkHeight)
    return reject(client, "place: outside world height");
  if (!inReach(ps, pos)) return reject(client, "place: out of reach");
  int cx = static_cast<int>(std::floor(static_cast<float>(pos.x) / kChunkWidth));
  int cz = static_cast<int>(std::floor(static_cast<float>(pos.z) / kChunkDepth));
  if (!world_.hasChunk(cx, cz)) return reject(client, "place: chunk not loaded");

  // Two clear cells, standing on something solid.
  const glm::ivec3 top = pos + glm::ivec3(0, 1, 0);
  for (glm::ivec3 cell : {pos, top}) {
    BlockType existing = world_.getBlockAt(glm::vec3(cell) + 0.5f);
    if (existing != BlockType::AIR && !isLiquid(existing) && !isReplaceable(existing))
      return reject(client, "place: no room for a door");
    if (overlapsAnyPlayer(cell)) return reject(client, "place: inside a player");
    if (overlapsBoat(cell)) return reject(client, "place: a boat is there");
    if (overlapsCreature(cell)) return reject(client, "place: something is there");
  }
  BlockType below = world_.getBlockAt(glm::vec3(pos) + glm::vec3(0.5f, -0.5f, 0.5f));
  if (!blocksMovement(below) || isDoor(below) || isBed(below))
    return reject(client, "place: a door needs ground under it");

  const BlockType bottom = doorBlock(false, doorFacingForYaw(ps.yaw), false);
  setDoor(pos, bottom);
  broadcast(SoundCue{Cue::BlockPlace, glm::vec3(pos) + glm::vec3(0.5f, 1.0f, 0.5f), bottom});
  packSoilUnder(pos);
  if (rules().consume_blocks) {
    ps.inventory.take(ps.selected_slot, 1);
    sendInventory(client, ps);
  }
}

void Game::popDoorAbove(glm::ivec3 below) {
  const glm::ivec3 bottom = below + glm::ivec3(0, 1, 0);
  BlockType b = world_.getBlockAt(glm::vec3(bottom) + 0.5f);
  if (!isDoor(b) || doorTop(b)) return;
  for (glm::ivec3 cell : {bottom, bottom + glm::ivec3(0, 1, 0)}) {
    if (!isDoor(world_.getBlockAt(glm::vec3(cell) + 0.5f))) continue;
    clearBlock(cell);
  }
  if (rules().block_drops)
    dropItem({ItemId::WOODEN_DOOR, 1}, glm::vec3(bottom) + glm::vec3(0.5f, 0.3f, 0.5f),
             {0.0f, 3.0f, 0.0f}, kBreakDropDelayMs);
}

void Game::apply(Client &client, const UseDoor &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead()) return;
  if (cmd.pos.y < 0 || cmd.pos.y >= kChunkHeight)
    return reject(client, "door: outside world height");
  BlockType hit = world_.getBlockAt(glm::vec3(cmd.pos) + 0.5f);
  if (!isDoor(hit) && !isGate(hit)) return reject(client, "door: that isn't a door");
  if (!inReach(*ps, cmd.pos)) return reject(client, "door: out of reach");

  // A gate is one cell: it swings open or shut where it is.
  if (isGate(hit)) {
    const BlockType swung = gateBlock(gateAlongX(hit), !gateOpen(hit));
    if (!gateOpen(swung) && overlapsAnyPlayer(cmd.pos))
      return reject(client, "door: someone's in the way");
    // A shut gate stands across the middle of its cell.
    const glm::vec3 across = gateAlongX(hit) ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0);
    if (!gateOpen(swung) &&
        creatureInDoorway(cmd.pos, across * 0.375f, glm::vec3(1.0f) - across * 0.375f)) {
      client.link->deliver(Notice{"Something's in the way"});
      return reject(client, "door: something's in the way");
    }
    world_.setBlockAt(cmd.pos, swung);
    broadcast(BlockChanged{cmd.pos, swung});
    broadcast(SoundCue{gateOpen(swung) ? Cue::GateOpen : Cue::GateClose,
                       glm::vec3(cmd.pos) + 0.5f});
    return;
  }

  const glm::ivec3 bottom = cmd.pos - glm::ivec3(0, doorTop(hit) ? 1 : 0, 0);
  const BlockType swung = doorBlock(false, doorFacing(hit), !doorOpen(hit));
  // Shutting it on someone would trap them in a solid cell.
  if (!doorOpen(swung) &&
      (overlapsAnyPlayer(bottom) || overlapsAnyPlayer(bottom + glm::ivec3(0, 1, 0))))
    return reject(client, "door: someone's in the way");
  if (!doorOpen(swung)) {
    const DoorBox panel = doorPanel(swung);
    for (const glm::ivec3 cell : {bottom, bottom + glm::ivec3(0, 1, 0)})
      if (creatureInDoorway(cell, panel.lo, panel.hi)) {
        client.link->deliver(Notice{"Something's in the way"});
        return reject(client, "door: something's in the way");
      }
  }
  setDoor(bottom, swung);
  // From the middle of the doorway, where the two halves meet.
  broadcast(SoundCue{doorOpen(swung) ? Cue::DoorOpen : Cue::DoorClose,
                     glm::vec3(bottom) + glm::vec3(0.5f, 1.0f, 0.5f)});
}

// ─── Beds ──────────────────────────────────────────────────────────────

void Game::placeBed(Client &client, PlayerState &ps, glm::ivec3 pos) {
  if (pos.y < 1 || pos.y >= kChunkHeight) return reject(client, "place: outside world height");
  if (!inReach(ps, pos)) return reject(client, "place: out of reach");

  // The foot where you clicked, the head the way you look; both clear (not
  // even water), on something solid.
  const BedColour colour = bedItemColour(ps.inventory.slot(ps.selected_slot).id);
  const DoorFacing facing = doorFacingForYaw(ps.yaw);
  const glm::ivec3 head = pos + facingStep(facing);
  for (glm::ivec3 cell : {pos, head}) {
    int cx = static_cast<int>(std::floor(static_cast<float>(cell.x) / kChunkWidth));
    int cz = static_cast<int>(std::floor(static_cast<float>(cell.z) / kChunkDepth));
    if (!world_.hasChunk(cx, cz)) return reject(client, "place: chunk not loaded");
  }
  for (glm::ivec3 cell : {pos, head}) {
    const BlockType existing = world_.getBlockAt(glm::vec3(cell) + 0.5f);
    if (existing != BlockType::AIR && !isReplaceable(existing))
      return reject(client, "place: no room for a bed");
    if (overlapsAnyPlayer(cell)) return reject(client, "place: inside a player");
    if (overlapsBoat(cell)) return reject(client, "place: a boat is there");
    if (overlapsCreature(cell)) return reject(client, "place: something is there");
    BlockType below = world_.getBlockAt(glm::vec3(cell) + glm::vec3(0.5f, -0.5f, 0.5f));
    if (!blocksMovement(below) || isDoor(below) || isBed(below))
      return reject(client, "place: a bed needs ground under it");
  }

  const BlockType foot_half = bedBlock(colour, false, facing);
  const BlockType head_half = bedBlock(colour, true, facing);
  world_.setBlockAt(pos, foot_half);
  world_.setBlockAt(head, head_half);
  wakeLavaAround(pos);
  wakeLavaAround(head);
  broadcast(BlockChanged{pos, foot_half});
  broadcast(BlockChanged{head, head_half});
  broadcast(SoundCue{Cue::BlockPlace, glm::vec3(pos) + 0.5f, foot_half});
  packSoilUnder(pos);
  packSoilUnder(head);
  if (rules().consume_blocks) {
    ps.inventory.take(ps.selected_slot, 1);
    sendInventory(client, ps);
  }
}

void Game::popBedAbove(glm::ivec3 below) {
  const glm::ivec3 cell = below + glm::ivec3(0, 1, 0);
  BlockType b = world_.getBlockAt(glm::vec3(cell) + 0.5f);
  if (!isBed(b)) return;
  for (glm::ivec3 half : {cell, bedOther(cell, b)}) {
    if (!isBed(world_.getBlockAt(glm::vec3(half) + 0.5f))) continue;
    clearBlock(half);
  }
  if (rules().block_drops)
    dropItem({bedItem(bedColour(b)), 1}, glm::vec3(cell) + glm::vec3(0.5f, 0.3f, 0.5f),
             {0.0f, 3.0f, 0.0f}, kBreakDropDelayMs);
}

namespace {

// The camera yaw (degrees) that looks along a facing.
float yawOf(DoorFacing facing) {
  switch (facing) {
    case DoorFacing::North: return -90.0f;
    case DoorFacing::East:  return 0.0f;
    case DoorFacing::South: return 90.0f;
    case DoorFacing::West:
    default:                return 180.0f;
  }
}

} // namespace

bool Game::bedStillAt(glm::ivec3 foot) const {
  // A bed only ever comes from an edit, so an unloaded chunk's edits know.
  int cx = static_cast<int>(std::floor(static_cast<float>(foot.x) / kChunkWidth));
  int cz = static_cast<int>(std::floor(static_cast<float>(foot.z) / kChunkDepth));
  BlockType b = world_.hasChunk(cx, cz) ? world_.getBlockAt(glm::vec3(foot) + 0.5f)
                                        : world_.editAt(foot).value_or(BlockType::AIR);
  return isBed(b) && !bedHead(b);
}

glm::vec3 Game::besideBed(glm::ivec3 foot) const {
  BlockType b = world_.getBlockAt(glm::vec3(foot) + 0.5f);
  if (isBed(b)) {
    const glm::ivec3 head = bedOther(foot, b);
    const glm::ivec3 along = head - foot;
    const glm::ivec3 across(along.z, 0, -along.x);
    // Beside the foot, then beside the head, then off either end.
    const glm::ivec3 spots[] = {foot + across, foot - across, head + across,
                                head - across, foot - along, head + along};
    for (glm::ivec3 c : spots) {
      auto at = [&](int dy) { return world_.getBlockAt(glm::vec3(c) + glm::vec3(0.5f, dy + 0.5f, 0.5f)); };
      if (!blocksMovement(at(0)) && !blocksMovement(at(1)) && !isLiquid(at(0)) &&
          blocksMovement(at(-1)) && !isBed(at(-1)))
        return glm::vec3(c) + glm::vec3(0.5f, 0.0f, 0.5f);
    }
  }
  return glm::vec3(foot) + glm::vec3(0.5f, kBedHeight, 0.5f);
}

Game::Client *Game::clientOf(PlayerId id) {
  for (Client &c : clients)
    if (c.player == id) return &c;
  return nullptr;
}

void Game::apply(Client &client, const UseBed &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead() || ps->sleeping_in) return;
  if (ps->riding) return reject(client, "bed: in a boat");
  if (cmd.pos.y < 0 || cmd.pos.y >= kChunkHeight) return reject(client, "bed: outside world height");
  BlockType hit = world_.getBlockAt(glm::vec3(cmd.pos) + 0.5f);
  if (!isBed(hit)) return reject(client, "bed: that isn't a bed");
  if (!inReach(*ps, cmd.pos)) return reject(client, "bed: out of reach");

  // It's their respawn point now, whether or not they can sleep.
  const glm::ivec3 foot = bedFoot(cmd.pos, hit);
  const bool new_spawn = ps->bed != foot;
  ps->bed = foot;
  auto refuse = [&](std::string why) {
    client.link->deliver(Notice{new_spawn ? "Respawn point set. " + why : why});
  };

  if (!isNight(clock_.fractionOfDay())) return refuse("You can only sleep at night");
  const glm::vec3 middle =
      glm::vec3(foot) + glm::vec3(0.5f, kBedHeight, 0.5f) + glm::vec3(facingStep(bedFacing(hit))) * 0.5f;
  for (const auto &[eid, e] : entities_.all())
    if (isEnemy(e.kind) && glm::distance(e.body.position, middle) <= kSleepEnemyRange)
      return refuse("You can't sleep, monsters are nearby!");
  for (const auto &[pid, other] : players)
    if (other.sleeping_in == foot) return refuse("This bed is taken");

  // Down they go: on the bed, head on the pillow. The client jumps there,
  // and moves sent before it are stale.
  if (new_spawn) client.link->deliver(Notice{"Respawn point set"});
  ps->sleeping_in = foot;
  ps->sleep_ms = 0;
  ps->sleep_health = ps->vitals.health();
  ps->breaking.reset();
  ps->position = middle;
  ps->yaw = yawOf(bedFacing(hit));
  ps->crouch = false;
  ps->fall.reset();
  ++ps->respawn;
  client.link->deliver(Respawned{ps->position, ps->respawn});
  int living = 0, sleepers = 0;
  for (const auto &[pid, other] : players) {
    if (other.vitals.dead()) continue;
    ++living;
    sleepers += other.sleeping_in.has_value();
  }
  postChat(0, "", ps->name + " is sleeping (" + std::to_string(sleepers) + " of " +
                      std::to_string(living) + ")");
  flushSleep();
}

bool Game::hasFeat(const PlayerState &ps, Feat f) const {
  return rules().xp && ::hasFeat(ps.feats, levelFor(ps.xp), f);
}

void Game::apply(Client &client, const ChooseFeat &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps) return;
  if (!rules().xp) return reject(client, "feat: none in this mode");
  if (cmd.feat >= kFeatCount) return reject(client, "feat: no such feat");
  const Feat feat = static_cast<Feat>(cmd.feat);
  if (levelFor(ps->xp) < tierLevel(featTier(feat))) return reject(client, "feat: not yet");
  ps->feats = chooseFeat(ps->feats, feat);
  refreshBreath(*ps);
  client.link->deliver(ProgressState{ps->xp, 0, XpSource::Mining, ps->feats});
}

void Game::apply(Client &client, const LeaveBed &) {
  PlayerState *ps = playerFor(client);
  if (ps && ps->sleeping_in) wake(client, *ps);
}

void Game::wake(Client &client, PlayerState &ps) {
  const glm::ivec3 foot = *ps.sleeping_in;
  ps.sleeping_in.reset();
  ps.sleep_ms = 0;
  ps.position = besideBed(foot);
  ps.fall.reset();
  ++ps.respawn;
  client.link->deliver(Respawned{ps.position, ps.respawn});
  flushSleep();
}

void Game::tickSleep() {
  const bool night = isNight(clock_.fractionOfDay());
  int living = 0, rested = 0;
  for (auto &[pid, ps] : players) {
    if (ps.vitals.dead()) {
      ps.sleeping_in.reset(); // died in bed: nothing to wake from
      continue;
    }
    ++living;
    if (!ps.sleeping_in) continue;
    // The bed went, they got hurt, or the night's over on its own.
    if (!bedStillAt(*ps.sleeping_in) || ps.vitals.health() < ps.sleep_health || !night) {
      if (Client *c = clientOf(pid)) wake(*c, ps);
      continue;
    }
    ps.sleep_health = ps.vitals.health();
    ps.sleep_ms += kTickMs;
    if (ps.sleep_ms >= kSleepMs) ++rested;
  }
  if (living == 0 || rested < living) return;

  // Everyone's asleep: morning, and up they get.
  clock_.time_of_day = kWakeTime;
  for (auto &[pid, ps] : players)
    if (ps.sleeping_in) {
      recordDeed(ps, Deed::Slept);
      if (Client *c = clientOf(pid)) wake(*c, ps);
    }
  for (Client &c : clients)
    if (c.player && c.role == Role::Guest)
      c.link->deliver(TimeSync{clock_.time_of_day, clock_.scale});
}

void Game::flushSleep() {
  uint8_t living = 0, sleepers = 0;
  for (const auto &[pid, ps] : players) {
    if (ps.vitals.dead()) continue;
    ++living;
    sleepers += ps.sleeping_in.has_value();
  }
  for (Client &client : clients) {
    PlayerState *ps = playerFor(client);
    if (!ps) continue;
    SleepState now{ps->sleeping_in.has_value(), ps->sleeping_in.value_or(glm::ivec3(0)),
                   sleepers, living};
    if (ps->sleep_sent == now) continue;
    // Nobody in bed, and never was: nothing worth sending.
    if (!ps->sleep_sent && sleepers == 0) continue;
    ps->sleep_sent = now;
    client.link->deliver(now);
  }
}

// ─── Map ───────────────────────────────────────────────────────────────

namespace {
// How close (in blocks) a player has to stand to pick a pin back up.
constexpr int kPinReach = 3;
} // namespace

void Game::apply(Client &client, const SetLook &cmd) {
  if (PlayerState *ps = playerFor(client)) ps->look = sanitized(cmd.look);
}

void Game::apply(Client &client, const TogglePin &) {
  PlayerState *ps = playerFor(client);
  if (!ps) return;
  if (ps->vitals.dead()) return reject(client, "pin: dead");
  const glm::ivec3 here(glm::floor(ps->position));
  auto &pins = ps->pins;
  auto near = std::find_if(pins.begin(), pins.end(), [&](const Pin &p) {
    const glm::ivec3 d = p.pos - here;
    return d.x * d.x + d.y * d.y + d.z * d.z <= kPinReach * kPinReach;
  });
  if (near != pins.end()) {
    pins.erase(near);
    return client.link->deliver(Notice{"Pin picked up"});
  }
  if (pins.size() >= kMaxPins)
    return client.link->deliver(Notice{"All your pins are out. Pick one up first"});
  // The first colour not in use, so a pin keeps its colour while others come and go.
  uint8_t colour = 0;
  while (std::any_of(pins.begin(), pins.end(), [&](const Pin &p) { return p.colour == colour; }))
    ++colour;
  pins.push_back({here, colour});
  client.link->deliver(Notice{"Pin dropped"});
}

glm::ivec3 Game::home(const PlayerState &ps) {
  if (ps.bed && bedStillAt(*ps.bed)) return *ps.bed;
  return glm::ivec3(glm::floor(respawnPoint()));
}

void Game::flushWaypoints() {
  std::vector<SharedPin> all;
  for (const auto &[pid, other] : players)
    for (const Pin &pin : other.pins) all.push_back({pid, pin});
  std::sort(all.begin(), all.end(), [](const SharedPin &a, const SharedPin &b) {
    return a.owner != b.owner ? a.owner < b.owner : a.pin.colour < b.pin.colour;
  });
  for (Client &client : clients) {
    PlayerState *ps = playerFor(client);
    if (!ps) continue;
    Waypoints now{home(*ps), ps->pins, {}};
    for (const SharedPin &shared : all)
      if (shared.owner != ps->id) now.others.push_back(shared);
    if (ps->waypoints_sent == now) continue;
    ps->waypoints_sent = now;
    client.link->deliver(now);
  }
}

void Game::sendMapPlayers() {
  for (Client &client : clients) {
    PlayerState *ps = playerFor(client);
    if (!ps) continue;
    MapPlayers marks;
    for (const auto &[pid, other] : players)
      if (pid != ps->id && !other.vitals.dead())
        marks.players.push_back({pid, other.name, other.position, other.yaw, other.look});
    std::sort(marks.players.begin(), marks.players.end(),
              [](const MapPlayer &a, const MapPlayer &b) { return a.id < b.id; });
    // Nobody to show, again: nothing to say.
    if (marks.players.empty() && !ps->map_players_sent) continue;
    ps->map_players_sent = !marks.players.empty();
    client.link->deliver(std::move(marks));
  }
}

// ─── Journal ───────────────────────────────────────────────────────────

void Game::recordDeed(PlayerState &ps, Deed deed) {
  if (mode_ != GameMode::Survival) return;
  if (!ps.journal.did(deed)) awardXp(ps, kXpDeed, XpSource::Journal);
  ps.journal.set(deed);
}

// Sights the journal asks for: a great cavern (standing in one), the lava
// sea (lava at its level within kSightRange) and a waterfall underground
// (falling water within kSightRange, well under the sea's surface).
void Game::noticeSights(PlayerState &ps) {
  const glm::ivec3 at = glm::ivec3(glm::floor(ps.position));
  if (!ps.journal.did(Deed::FoundCavern) && g_settings.worldgen >= worldgen::kCaverns &&
      at.y < caves::kCavernTop && caves::isCavern(at))
    recordDeed(ps, Deed::FoundCavern);
  const bool lava_sea = !ps.journal.did(Deed::SawLavaSea);
  const bool waterfall = !ps.journal.did(Deed::SawWaterfall) && at.y < kSeaLevel - kUnderground;
  if (!lava_sea && !waterfall) return;
  for (int dy = -kSightRange; dy <= kSightRange; ++dy)
    for (int dz = -kSightRange; dz <= kSightRange; ++dz)
      for (int dx = -kSightRange; dx <= kSightRange; ++dx) {
        const glm::ivec3 p = at + glm::ivec3(dx, dy, dz);
        const BlockType b = world_.getBlockAt(glm::vec3(p) + 0.5f);
        if (lava_sea && p.y <= caves::kLavaSea && isLava(b)) recordDeed(ps, Deed::SawLavaSea);
        if (waterfall && b == BlockType::WATER_FALL) recordDeed(ps, Deed::SawWaterfall);
      }
}

void Game::tickJournal() {
  if (mode_ != GameMode::Survival) return;
  std::vector<std::string> lines;
  for (auto &[pid, ps] : players) {
    Client *client = clientOf(pid);
    // Finished chains: a stamp, and the gift (what won't fit lands at their feet).
    if (!ps.vitals.dead() && client)
      for (int index : chainsToStamp(ps.seen, ps.journal)) {
        const Chain &chain = chains()[index];
        ps.journal.stamps.set(static_cast<size_t>(index));
        awardXp(ps, kXpStamp, XpSource::Journal);
        ItemStack left = ps.inventory.add(chain.gift);
        while (!left.empty()) {
          ItemStack stack = split(left, itemDef(left.id).max_stack);
          if (!dropItem(stack, ps.position + glm::vec3(0, 0.5f, 0), {0, 2.0f, 0},
                        kThrowDropDelayMs))
            break;
        }
        sendInventory(*client, ps);
        client->link->deliver(Notice{"Journal: " + std::string(chain.title) + " done! You got " +
                                     std::string(chain.gift_text)});
        lines.push_back(ps.name + " finished " + std::string(chain.title) + "!");
      }

    // What they arrived with isn't a find; who's standing by them then is.
    if (!ps.journal_noted)
      ps.journal_noted = PlayerState::JournalNoted{ps.seen, ps.journal};

    if (!ps.vitals.dead()) noticeSights(ps);
    if (!ps.vitals.dead())
      for (const auto &[eid, e] : entities_.all()) {
        if (!isJournalCreature(e.kind) || ps.journal.hasMet(e.kind)) continue;
        if (isEnemy(e.kind) && e.health <= 0) continue;
        if (glm::distance(e.body.position, ps.position) <= kMeetRange) ps.journal.meet(e.kind);
      }

    const auto &noted = *ps.journal_noted;
    for (const Entry *e : newlyFilled(noted.seen, noted.progress, ps.seen, ps.journal))
      if (client) {
        client->link->deliver(Notice{"New in your journal: " + std::string(entryName(*e))});
        awardXp(ps, kXpNewEntry, XpSource::Journal);
      }
    for (int p = 0; p < kPageCount; ++p) {
      const JournalPage page = static_cast<JournalPage>(p);
      const PageCount was = pageCount(page, noted.seen, noted.progress);
      const PageCount now = pageCount(page, ps.seen, ps.journal);
      if (now.filled == now.total && was.filled < was.total)
        lines.push_back(ps.name + " found every " + std::string(pageEvery(page)) + "!");
    }
    ps.journal_noted = PlayerState::JournalNoted{ps.seen, ps.journal};
  }
  for (const std::string &line : lines) postChat(0, "", line);
}

void Game::flushJournal() {
  for (Client &client : clients) {
    PlayerState *ps = playerFor(client);
    if (!ps || ps->journal_sent == ps->journal) continue;
    ps->journal_sent = ps->journal;
    client.link->deliver(toWire(ps->journal));
  }
}

// ─── Farming ───────────────────────────────────────────────────────────

namespace {
constexpr glm::ivec3 kUp{0, 1, 0};

bool chunkLoaded(const World &world, glm::ivec3 pos) {
  int cx = static_cast<int>(std::floor(static_cast<float>(pos.x) / kChunkWidth));
  int cz = static_cast<int>(std::floor(static_cast<float>(pos.z) / kChunkDepth));
  return world.hasChunk(cx, cz);
}
} // namespace

void Game::apply(Client &client, const UseItemOn &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead()) return;
  if (ps->sleeping_in) return reject(client, "use: in bed");
  if (ps->riding) return reject(client, "use: in a boat");
  if (cmd.pos.y < 0 || cmd.pos.y + 1 >= kChunkHeight)
    return reject(client, "use: outside world height");
  if (!inReach(*ps, cmd.pos)) return reject(client, "use: out of reach");
  if (!chunkLoaded(world_, cmd.pos)) return reject(client, "use: chunk not loaded");
  ++ps->swings;

  // A ripe bush is picked and a cake eaten, whatever's in hand.
  const BlockType target = world_.getBlockAt(glm::vec3(cmd.pos) + 0.5f);
  const ItemId held = working(ps->inventory.slot(ps->selected_slot)).id;
  if (target == BlockType::TNT && held == itemForBlock(BlockType::TORCH)) {
    if (!lightTnt(cmd.pos, kTntFuseMs)) reject(client, "use: too many things about");
    return;
  }
  if (target == BlockType::BERRY_BUSH) return pickBerries(client, *ps, cmd.pos);
  if (isCake(target)) return eatCake(client, *ps, cmd.pos);
  if (held == ItemId::COMPOST) return useCompost(client, *ps, cmd.pos);
  if (target == BlockType::BERRY_BUSH_BARE) {
    // One picked before its time was kept (a lost farms.dat): it starts now.
    if (!crops_.count(cmd.pos)) crops_[cmd.pos] = {kBushRipenMs};
    return client.link->deliver(Notice{"No berries yet. Come back later!"});
  }
  if (held == ItemId::BOAT) return placeBoat(client, *ps, cmd.pos);
  if (toolOf(held).kind == ToolKind::Hoe) return till(client, *ps, cmd.pos);
  if (cropForSeed(held)) return plant(client, *ps, cmd.pos);
  if (held == ItemId::WATERING_CAN) return water(client, *ps, cmd.pos);
  if (held == ItemId::BUCKET) return fillBucket(client, *ps, cmd.pos);
  if (held == ItemId::WATER_BUCKET) return pourBucket(client, *ps, cmd.pos);
  reject(client, "use: nothing to use");
}

void Game::till(Client &client, PlayerState &ps, glm::ivec3 pos) {
  auto at = [&](glm::ivec3 p) { return world_.getBlockAt(glm::vec3(p) + 0.5f); };
  const BlockType target = at(pos);
  if (!tillable(target)) return reject(client, "till: only grass and dirt");
  if (at(pos + kUp) != BlockType::AIR) return reject(client, "till: something's on it");

  const Soil soil{0, nearWater(pos, at)};
  const BlockType tilled = soil.by_water ? BlockType::FARMLAND_WET : BlockType::FARMLAND_DRY;
  world_.setBlockAt(pos, tilled);
  broadcast(BlockChanged{pos, tilled});
  broadcast(SoundCue{Cue::BlockPlace, glm::vec3(pos) + 0.5f, tilled});
  soil_[pos] = soil;
  recordDeed(ps, Deed::Tilled);
  // Grass sometimes turns up a seed, which pops out of the soil.
  if (rules().block_drops)
    if (auto seed = seedFromTilling(target, rng_))
      dropItem({*seed, 1}, glm::vec3(pos) + glm::vec3(0.5f, 1.1f, 0.5f), {0.0f, 3.0f, 0.0f},
               kBreakDropDelayMs);
  if (rules().timed_mining && wearHeldTool(client, ps)) sendInventory(client, ps);
}

void Game::plant(Client &client, PlayerState &ps, glm::ivec3 pos) {
  auto at = [&](glm::ivec3 p) { return world_.getBlockAt(glm::vec3(p) + 0.5f); };
  if (!isFarmland(at(pos))) return reject(client, "plant: seeds go on farmland");
  const glm::ivec3 cell = pos + kUp;
  if (at(cell) != BlockType::AIR) return reject(client, "plant: something's there");

  const BlockType sprout = cropBlock(*cropForSeed(ps.inventory.slot(ps.selected_slot).id), 0);
  world_.setBlockAt(cell, sprout);
  broadcast(BlockChanged{cell, sprout});
  broadcast(SoundCue{Cue::BlockPlace, glm::vec3(cell) + 0.5f, sprout});
  crops_[cell] = {stageMs(rng_)};
  if (rules().consume_blocks) {
    ps.inventory.take(ps.selected_slot, 1);
    sendInventory(client, ps);
  }
}

void Game::water(Client &client, PlayerState &ps, glm::ivec3 pos) {
  auto at = [&](glm::ivec3 p) { return world_.getBlockAt(glm::vec3(p) + 0.5f); };
  ItemStack can = ps.inventory.slot(ps.selected_slot);
  const BlockType target = at(pos);
  // Dipped in water, it fills up.
  if (target == BlockType::WATER) {
    if (can.wear == 0) return;
    can.wear = 0;
    ps.inventory.set(ps.selected_slot, can);
    return sendInventory(client, ps);
  }
  // Poured on a crop, it waters the soil the crop is in.
  const glm::ivec3 centre = isCrop(target) ? pos - kUp : pos;
  if (!isFarmland(at(centre))) return reject(client, "water: only on farmland");
  if (rules().timed_mining && can.wear >= kCanSplashes)
    return reject(client, "water: the can is empty");

  for (int dz = -kSplashRadius; dz <= kSplashRadius; ++dz)
    for (int dx = -kSplashRadius; dx <= kSplashRadius; ++dx) {
      const glm::ivec3 p = centre + glm::ivec3(dx, 0, dz);
      const BlockType b = at(p);
      if (!isFarmland(b)) continue;
      soil_[p].wet_ms = kWetMs;
      if (b == BlockType::FARMLAND_DRY) setFarmBlock(p, BlockType::FARMLAND_WET);
    }
  // Survival: each splash uses some of the water; it empties, but never breaks.
  if (rules().timed_mining) {
    ++can.wear;
    ps.inventory.set(ps.selected_slot, can);
    sendInventory(client, ps);
  }
}

void Game::fillBucket(Client &client, PlayerState &ps, glm::ivec3 pos) {
  if (world_.getBlockAt(glm::vec3(pos) + 0.5f) != BlockType::WATER)
    return reject(client, "bucket: only still water fills it");
  // In a lake or the sea the water round it closes straight over the gap.
  clearBlock(pos);
  popUnsupported(pos); // a lily pad on it
  broadcast(SoundCue{Cue::Splash, glm::vec3(pos) + 0.5f});
  const ItemStack full{ItemId::WATER_BUCKET, 1};
  ps.inventory.take(ps.selected_slot, 1);
  if (ps.inventory.slot(ps.selected_slot).empty())
    ps.inventory.set(ps.selected_slot, full); // the last of a stack: it stays in hand
  else
    giveOrDrop(ps, full, pos);
  sendInventory(client, ps);
}

void Game::pourBucket(Client &client, PlayerState &ps, glm::ivec3 pos) {
  const BlockType there = world_.getBlockAt(glm::vec3(pos) + 0.5f);
  if (there == BlockType::WATER) return reject(client, "bucket: it's water already");
  if (there != BlockType::AIR && !isFlowingWater(there) && !isReplaceable(there))
    return reject(client, "bucket: no room for water");
  world_.setBlockAt(pos, BlockType::WATER);
  broadcast(BlockChanged{pos, BlockType::WATER});
  broadcast(SoundCue{Cue::Splash, glm::vec3(pos) + 0.5f});
  wakeWaterAround(pos); // it runs out from here
  wakeLavaAround(pos);  // and hardens lava it touches
  // Creative: it never runs dry.
  if (rules().consume_blocks) {
    ps.inventory.set(ps.selected_slot, {ItemId::BUCKET, 1});
    sendInventory(client, ps);
  }
}

void Game::growFarms(int ms) {
  auto at = [&](glm::ivec3 p) { return world_.getBlockAt(glm::vec3(p) + 0.5f); };
  // Soil first: what dries now stops what grows on it now.
  for (auto it = soil_.begin(); it != soil_.end();) {
    const glm::ivec3 pos = it->first;
    Soil &soil = it->second;
    const std::optional<BlockType> b = farmBlockAt(pos);
    if (!b || !isFarmland(*b)) {
      it = soil_.erase(it);
      continue;
    }
    // Water can only be looked for where the world is loaded; elsewhere the
    // soil keeps what it last knew.
    if (chunkLoaded(world_, pos)) soil.by_water = nearWater(pos, at);
    soil.wet_ms = std::max(0, soil.wet_ms - ms);
    const BlockType want =
        soil.by_water || soil.wet_ms > 0 ? BlockType::FARMLAND_WET : BlockType::FARMLAND_DRY;
    if (*b != want) setFarmBlock(pos, want);
    ++it;
  }
  for (auto it = crops_.begin(); it != crops_.end();) {
    const glm::ivec3 pos = it->first;
    const std::optional<BlockType> b = farmBlockAt(pos);
    // A picked berry bush ripens again in its time, watered or not.
    if (b == BlockType::BERRY_BUSH_BARE) {
      if ((it->second.left_ms -= ms) > 0) {
        ++it;
        continue;
      }
      setFarmBlock(pos, BlockType::BERRY_BUSH);
      it = crops_.erase(it);
      continue;
    }
    if (!b || !isCrop(*b) || cropRipe(*b)) {
      it = crops_.erase(it);
      continue;
    }
    // On dry soil it waits.
    if (farmBlockAt(pos - kUp) != BlockType::FARMLAND_WET || (it->second.left_ms -= ms) > 0) {
      ++it;
      continue;
    }
    const BlockType next = cropBlock(cropKind(*b), cropStage(*b) + 1);
    setFarmBlock(pos, next);
    if (cropRipe(next)) {
      it = crops_.erase(it);
      continue;
    }
    it->second.left_ms += stageMs(rng_);
    ++it;
  }
}

std::optional<int> Game::cropTimeLeft(glm::ivec3 pos) const {
  auto it = crops_.find(pos);
  if (it == crops_.end()) return std::nullopt;
  return it->second.left_ms;
}

std::optional<BlockType> Game::farmBlockAt(glm::ivec3 pos) const {
  if (chunkLoaded(world_, pos)) return world_.getBlockAt(glm::vec3(pos) + 0.5f);
  return world_.editAt(pos);
}

void Game::setFarmBlock(glm::ivec3 pos, BlockType type) {
  world_.applyEdit(pos, type); // kept for when the chunk loads, if it isn't
  broadcast(BlockChanged{pos, type});
}

void Game::popCropAbove(glm::ivec3 below) {
  const glm::ivec3 cell = below + kUp;
  const BlockType b = world_.getBlockAt(glm::vec3(cell) + 0.5f);
  if (!isCrop(b)) return;
  clearBlock(cell);
  crops_.erase(cell);
  if (rules().block_drops)
    dropItem({seedFor(cropKind(b)), 1}, glm::vec3(cell) + glm::vec3(0.5f, 0.3f, 0.5f),
             {0.0f, 3.0f, 0.0f}, kBreakDropDelayMs);
}

void Game::pickBerries(Client &client, PlayerState &ps, glm::ivec3 pos) {
  setFarmBlock(pos, BlockType::BERRY_BUSH_BARE);
  crops_[pos] = {kBushRipenMs};
  const bool extra = hasFeat(ps, Feat::GreenThumb) &&
                     std::uniform_int_distribution<int>(1, kLuckyOdds)(rng_) == 1;
  giveOrDrop(ps, {ItemId::BERRIES, static_cast<uint16_t>(kBerriesPicked + (extra ? 1 : 0))}, pos);
  awardXp(ps, kXpHarvest, XpSource::Farming);
  sendInventory(client, ps);
}

void Game::eatCake(Client &client, PlayerState &ps, glm::ivec3 pos) {
  // The same rule as eating from your hand.
  if (ps.vitals.health() >= ps.vitals.maxHealth() && ps.vitals.fedMs() >= Vitals::kMaxFedMs)
    return reject(client, "eat: not hungry");
  const int left = cakeSlices(world_.getBlockAt(glm::vec3(pos) + 0.5f)) - 1;
  if (left > 0) {
    world_.setBlockAt(pos, cakeBlock(left));
    broadcast(BlockChanged{pos, cakeBlock(left)});
  } else {
    clearBlock(pos);
  }
  ps.vitals.heal(kCakeSliceHeal * Vitals::kHpScale);
  ps.vitals.feed(kCakeSliceHeal);
}

void Game::useCompost(Client &client, PlayerState &ps, glm::ivec3 pos) {
  auto at = [&](glm::ivec3 p) { return world_.getBlockAt(glm::vec3(p) + 0.5f); };
  const BlockType target = at(pos);
  bool used = false;
  if (isCrop(target) && !cropRipe(target)) {
    // A growing crop goes up a stage.
    const BlockType next = cropBlock(cropKind(target), cropStage(target) + 1);
    setFarmBlock(pos, next);
    if (cropRipe(next)) crops_.erase(pos);
    else crops_[pos] = {stageMs(rng_)};
    used = true;
  } else if (target == BlockType::BERRY_BUSH_BARE) {
    setFarmBlock(pos, BlockType::BERRY_BUSH);
    crops_.erase(pos);
    used = true;
  } else if (target == BlockType::GRASS || target == BlockType::DRY_GRASS ||
             target == BlockType::SAND) {
    // The biome's plants sprout round it, on the same ground with room above.
    const int cx = static_cast<int>(std::floor(static_cast<float>(pos.x) / kChunkWidth));
    const int cz = static_cast<int>(std::floor(static_cast<float>(pos.z) / kChunkDepth));
    const BiomeType biome = BiomeManager::getBiomeForChunk(cx, cz);
    std::uniform_int_distribution<int> off(-kCompostReach, kCompostReach);
    int grown = 0;
    for (int i = 0; i < kCompostSprouts * 4 && grown < kCompostSprouts; ++i) {
      const glm::ivec3 ground = i == 0 ? pos : pos + glm::ivec3(off(rng_), 0, off(rng_));
      const glm::ivec3 cell = ground + kUp;
      if (at(ground) != target || at(cell) != BlockType::AIR || !chunkLoaded(world_, cell))
        continue;
      std::optional<BlockType> plant = plants::sprout(biome, target, rng_);
      if (!plant) break; // nothing grows on this ground here
      world_.setBlockAt(cell, *plant);
      broadcast(BlockChanged{cell, *plant});
      ++grown;
    }
    if (grown == 0) return reject(client, "compost: nothing grows here");
    used = true;
  }
  if (!used) return reject(client, "compost: on a crop, a bush, grass or sand");
  if (rules().consume_blocks) {
    ps.inventory.take(ps.selected_slot, 1);
    sendInventory(client, ps);
  }
}

// ─── Water ─────────────────────────────────────────────────────────────

namespace {
constexpr int kWaterFlowMs = 250; // a step of flowing water
constexpr int kWaterStepCells = 16; // the most cells one step changes
const glm::ivec3 kWaterSides[] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
} // namespace

std::optional<BlockType> Game::waterChange(glm::ivec3 pos) const {
  if (pos.y < 0 || pos.y >= kChunkHeight || !chunkLoaded(world_, pos)) return std::nullopt;
  return waterChangeAt(flowAt(), pos);
}

void Game::wakeWaterAround(glm::ivec3 pos) {
  auto wake = [&](glm::ivec3 p) {
    if (p.y < 0 || p.y >= kChunkHeight) return;
    if (water_queued_.insert(p).second) water_queue_.push_back(p);
  };
  wake(pos);
  wake(pos + kUp);
  wake(pos - kUp);
  for (glm::ivec3 side : kWaterSides) {
    wake(pos + side);
    // What the water above stood on changed, so what it feeds may change.
    wake(pos + kUp + side);
  }
}

void Game::clearBlock(glm::ivec3 pos) {
  world_.setBlockAt(pos, BlockType::AIR);
  wakeLavaAround(pos);
  wakeWaterAround(pos);
  // Under water, or at its edge: the water takes the cell straight back.
  BlockType now = BlockType::AIR;
  if (std::optional<BlockType> water = waterChange(pos)) {
    now = *water;
    world_.setBlockAt(pos, now);
  }
  broadcast(BlockChanged{pos, now});
}

void Game::tickWater() {
  if (water_queue_.empty() || tick_count % (kWaterFlowMs / kTickMs) != 0) return;
  // Judged as the world stood at the start of the step, so it moves a cell a
  // step whichever order the cells come in. What doesn't change now is
  // dropped: a change beside it wakes it again.
  std::vector<std::pair<glm::ivec3, BlockType>> changes;
  for (glm::ivec3 p : water_queue_)
    if (auto to = waterChange(p)) changes.push_back({p, *to});
  water_queue_.clear();
  water_queued_.clear();
  // Falling water first, then the lowest cells, the longest waiting first.
  std::stable_sort(changes.begin(), changes.end(), [](const auto &a, const auto &b) {
    const bool fa = a.second == BlockType::WATER_FALL, fb = b.second == BlockType::WATER_FALL;
    if (fa != fb) return fa;
    return a.first.y < b.first.y;
  });
  const size_t n = std::min(changes.size(), static_cast<size_t>(kWaterStepCells));
  bool hissed = false;
  for (size_t i = 0; i < n; ++i) {
    const auto &[p, to] = changes[i];
    hissHardening(p, to, hissed);
    world_.setBlockAt(p, to);
    broadcast(BlockChanged{p, to});
  }
  // The rest wait their turn, ahead of what this step's water wakes.
  for (size_t i = n; i < changes.size(); ++i)
    if (water_queued_.insert(changes[i].first).second) water_queue_.push_back(changes[i].first);
  for (size_t i = 0; i < n; ++i) {
    wakeWaterAround(changes[i].first);
    wakeLavaAround(changes[i].first); // lava beside it hardens
  }
}

// ─── Lava ──────────────────────────────────────────────────────────────

namespace {
constexpr int kLavaFlowMs = 750;   // a step of flowing lava
constexpr int kLavaStepCells = 16; // the most cells one step changes
} // namespace

void Game::wakeLavaAround(glm::ivec3 pos) {
  auto wake = [&](glm::ivec3 p) {
    if (p.y < 0 || p.y >= kChunkHeight) return;
    if (lava_queued_.insert(p).second) lava_queue_.push_back(p);
  };
  wake(pos);
  wake(pos + kUp);
  wake(pos - kUp);
  for (glm::ivec3 side : kWaterSides) {
    wake(pos + side);
    // What the lava above stood on changed, so what it feeds may change.
    wake(pos + kUp + side);
  }
}

std::optional<BlockType> Game::lavaChange(glm::ivec3 pos) const {
  if (!chunkLoaded(world_, pos)) return std::nullopt;
  return lavaChangeAt(flowAt(), pos);
}

// Lava at `p` about to turn to `to`: if it's hardening, a hiss, the first
// time in a step (a whole waterfall landing on lava is one hiss, not fifty).
void Game::hissHardening(glm::ivec3 p, BlockType to, bool &hissed) {
  if (hissed || (to != BlockType::OBSIDIAN && to != BlockType::COBBLESTONE)) return;
  if (!isLava(world_.getBlockAt(glm::vec3(p) + 0.5f))) return;
  broadcast(SoundCue{Cue::Hiss, glm::vec3(p) + 0.5f});
  hissed = true;
}

void Game::tickLava() {
  if (lava_queue_.empty() || tick_count % (kLavaFlowMs / kTickMs) != 0) return;
  // Judged as the world stood at the start of the step, like water.
  std::vector<std::pair<glm::ivec3, BlockType>> changes;
  for (glm::ivec3 p : lava_queue_)
    if (auto to = lavaChange(p)) changes.push_back({p, *to});
  lava_queue_.clear();
  lava_queued_.clear();
  const size_t n = std::min(changes.size(), static_cast<size_t>(kLavaStepCells));
  bool hissed = false;
  for (size_t i = 0; i < n; ++i) {
    const auto &[p, to] = changes[i];
    hissHardening(p, to, hissed);
    world_.setBlockAt(p, to);
    broadcast(BlockChanged{p, to});
  }
  // The rest wait their turn, ahead of what this step wakes.
  for (size_t i = n; i < changes.size(); ++i)
    if (lava_queued_.insert(changes[i].first).second) lava_queue_.push_back(changes[i].first);
  for (size_t i = 0; i < n; ++i) {
    wakeLavaAround(changes[i].first);
    wakeWaterAround(changes[i].first); // dried up, it leaves room for water
  }
}

void Game::popUnsupported(glm::ivec3 gone) {
  const BlockType ground = world_.getBlockAt(glm::vec3(gone) + 0.5f);
  const glm::ivec3 around[] = {{0, 1, 0}, {0, 0, -1}, {1, 0, 0}, {0, 0, 1}, {-1, 0, 0}};
  for (glm::ivec3 step : around) {
    const glm::ivec3 cell = gone + step;
    if (cell.y < 0 || cell.y >= kChunkHeight) continue;
    const BlockType b = world_.getBlockAt(glm::vec3(cell) + 0.5f);
    // Only what `gone` held up: the thing above, or a torch on its side.
    if (!needsSupport(b) || cell + supportOf(b) != gone) continue;
    if (growsOn(b, ground, isSolidGround(ground))) continue;
    clearBlock(cell);
    crops_.erase(cell); // a picked bush's regrowing
    if (rules().block_drops)
      if (std::optional<ItemId> drop = dropOf(b))
        dropItem({*drop, 1}, glm::vec3(cell) + glm::vec3(0.5f, 0.3f, 0.5f), {0.0f, 3.0f, 0.0f},
                 kBreakDropDelayMs);
    popUnsupported(cell); // a cactus stack goes all the way up
  }
}

std::optional<ItemId> Game::dropOf(BlockType b) {
  constexpr int kGrassSeedOdds = 8; // one in this many
  if (b == BlockType::TALL_GRASS)
    return std::uniform_int_distribution<int>(1, kGrassSeedOdds)(rng_) == 1
               ? std::optional(ItemId::WHEAT_SEEDS)
               : std::nullopt;
  return dropFor(b);
}

void Game::packSoilUnder(glm::ivec3 placed) {
  const glm::ivec3 below = placed - kUp;
  if (!isFarmland(world_.getBlockAt(glm::vec3(below) + 0.5f))) return;
  if (!blocksMovement(world_.getBlockAt(glm::vec3(placed) + 0.5f))) return;
  world_.setBlockAt(below, BlockType::DIRT);
  broadcast(BlockChanged{below, BlockType::DIRT});
  soil_.erase(below);
}

void Game::giveOrDrop(PlayerState &ps, ItemStack stack, glm::ivec3 pos) {
  ItemStack left = ps.inventory.add(stack);
  // No room: it pops out of the block instead.
  if (left.empty()) return;
  std::uniform_real_distribution<float> side(-1.0f, 1.0f);
  dropItem(left, glm::vec3(pos) + glm::vec3(0.5f, 0.3f, 0.5f), {side(rng_), 4.0f, side(rng_)},
           kBreakDropDelayMs);
}

// ─── Archery ───────────────────────────────────────────────────────────

void Game::apply(Client &client, const DrawBow &) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead() || ps->riding || ps->sleeping_in) return;
  if (working(ps->inventory.slot(ps->selected_slot)).id != ItemId::BOW)
    return reject(client, "draw: no bow held");
  if (rules().timed_mining) {
    const auto &slots = ps->inventory.slots();
    const bool has = std::any_of(slots.begin(), slots.end(), [](const ItemStack &s) {
      return s.id == ItemId::ARROW && s.count > 0;
    });
    if (!has) return reject(client, "draw: no arrows");
  }
  ps->drawing_since_ms = nowMs(); // a new draw starts from nothing
}

void Game::apply(Client &client, const FireBow &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || !ps->drawing_since_ms) return;
  const float seconds = static_cast<float>(nowMs() - *ps->drawing_since_ms) / 1000.0f;
  ps->drawing_since_ms.reset();
  if (!cmd.loose || ps->vitals.dead()) return; // let down, or in no state to shoot
  if (working(ps->inventory.slot(ps->selected_slot)).id != ItemId::BOW)
    return reject(client, "fire: no bow held");
  const float draw = drawFraction(seconds);
  if (draw < kBowMinDraw) return; // let go too soon: nothing's loosed, nothing's spent

  const bool survival = rules().timed_mining;
  int arrow_slot = -1;
  if (survival) {
    const auto &slots = ps->inventory.slots();
    for (int i = 0; i < static_cast<int>(slots.size()); ++i)
      if (slots[i].id == ItemId::ARROW && slots[i].count > 0) {
        arrow_slot = i;
        break;
      }
    if (arrow_slot < 0) return reject(client, "fire: no arrows");
  }
  const glm::vec3 dir = aimDirection(ps->yaw, ps->pitch);
  const auto id = entities_.spawn(EntityKind::Arrow, ps->eyePosition() + dir * 0.5f);
  if (!id) return reject(client, "fire: entity cap reached");
  Entity &arrow = *entities_.find(*id);
  arrow.owner = ps->id;
  arrow.body.velocity = dir * arrowSpeed(draw);
  arrow.yaw = arrowYaw(dir);
  arrow.pitch = arrowPitch(dir);
  arrow.arrow_enchant = ps->inventory.slot(ps->selected_slot).enchant;
  arrow.arrow_points = arrowPoints(draw) +
                       (arrow.arrow_enchant == Enchant::Frost ? kFrostPoints : 0);
  if (arrow.arrow_enchant == Enchant::Triple) // one more each side, at half the strength
    for (float off : {-kTripleSpread, kTripleSpread}) {
      const glm::vec3 way = aimDirection(ps->yaw + off, ps->pitch);
      const auto extra = entities_.spawn(EntityKind::Arrow, ps->eyePosition() + way * 0.5f);
      if (!extra) break; // too crowded: just the one
      Entity &beside = *entities_.find(*extra);
      beside.owner = ps->id;
      beside.body.velocity = way * arrowSpeed(draw);
      beside.yaw = arrowYaw(way);
      beside.pitch = arrowPitch(way);
      beside.arrow_enchant = Enchant::Triple;
      beside.arrow_points = std::max(1, arrowPoints(draw) / 2);
    }
  if (survival) {
    ps->inventory.take(arrow_slot, 1);
    spendUse(client, *ps); // the bow wears
    sendInventory(client, *ps);
  }
  broadcast(SoundCue{Cue::BowShot, ps->eyePosition()});
}

// What can be hurt, and is at `at`: not other arrows, drops, pets or boats.
EntityId Game::arrowTarget(const Entity &arrow, glm::vec3 at) const {
  constexpr float kSlack = 0.08f; // the arrow's own thickness
  for (const auto &[id, e] : entities_.all()) {
    if (id == arrow.id || e.pet) continue;
    const EntityTypeDef &def = entityType(e.kind);
    if (def.max_health <= 0 || def.vehicle || e.kind == EntityKind::Arrow) continue;
    const float grown = e.elite ? kEliteSize : 1.0f;
    const glm::vec3 lo = e.body.position - glm::vec3(e.body.half_width, 0, e.body.half_width) * grown;
    const glm::vec3 hi =
        e.body.position + glm::vec3(e.body.half_width, e.body.height, e.body.half_width) * grown;
    if (at.x >= lo.x - kSlack && at.x <= hi.x + kSlack && at.y >= lo.y - kSlack &&
        at.y <= hi.y + kSlack && at.z >= lo.z - kSlack && at.z <= hi.z + kSlack)
      return id;
  }
  return 0;
}

void Game::tickArrows() {
  constexpr float dt = kTickMs / 1000.0f;
  // A bow isn't drawn once it's out of the hand.
  for (auto &[pid, ps] : players)
    if (ps.drawing_since_ms && working(ps.inventory.slot(ps.selected_slot)).id != ItemId::BOW)
      ps.drawing_since_ms.reset();

  std::vector<EntityId> gone;
  std::vector<std::pair<EntityId, EntityId>> struck; // arrow, what it hit
  std::vector<std::pair<EntityId, PlayerId>> struck_players; // an enemy's arrow, who it hit
  for (auto &[id, a] : entities_.all()) {
    if (a.kind != EntityKind::Arrow) continue;
    if (a.stuck) {
      a.stuck_ms += kTickMs;
      if (a.stuck_ms >= kArrowStuckMs) gone.push_back(id);
      continue;
    }
    if (a.age_ms >= kArrowFlightMs || a.body.position.y < -16.0f ||
        !chunkLoaded(world_, a.body.position)) {
      gone.push_back(id);
      continue;
    }
    // In small steps, so a fast arrow can't skip over a thin wall or a rabbit.
    const int steps =
        std::max(1, static_cast<int>(std::ceil(glm::length(a.body.velocity) * dt / 0.25f)));
    const float h = dt / static_cast<float>(steps);
    for (int i = 0; i < steps; ++i) {
      a.body.velocity.y -= kArrowGravity * h;
      const glm::vec3 next = a.body.position + a.body.velocity * h;
      if (a.shooter != EntityKind::Arrow) {
        if (const PlayerId victim = arrowPlayerTarget(next)) {
          struck_players.push_back({id, victim});
          break;
        }
      } else if (const EntityId victim = arrowTarget(a, next)) {
        struck.push_back({id, victim});
        break;
      }
      if (world_.isSolidBlock(static_cast<int>(std::floor(next.x)),
                              static_cast<int>(std::floor(next.y)),
                              static_cast<int>(std::floor(next.z)))) {
        a.stuck = true;
        a.body.velocity = glm::vec3(0.0f);
        broadcast(SoundCue{Cue::ArrowStick, a.body.position});
        break;
      }
      a.body.position = next;
    }
    if (!a.stuck && glm::length(a.body.velocity) > 0.1f) {
      a.yaw = arrowYaw(a.body.velocity);
      a.pitch = arrowPitch(a.body.velocity);
    }
  }
  for (const auto &[arrow, victim] : struck) arrowHits(arrow, victim);
  for (const auto &[arrow, victim] : struck_players) arrowHitsPlayer(arrow, victim);
  for (EntityId id : gone) entities_.remove(id);
}

// ─── Archers ───────────────────────────────────────────────────────────

namespace {
constexpr float kEnemyArrowSpeed = 24.0f; // slow enough to dodge
constexpr float kArcherSpread = 0.03f;    // aim off by this much per block of range
constexpr int kArcherReloadMs = 2200;
} // namespace

void Game::tickArchers() {
  std::vector<EntityId> ready;
  for (auto &[id, e] : entities_.all()) {
    const EntityTypeDef &def = entityType(e.kind);
    if (!def.enemy || !def.enemy->archer) continue;
    e.reload_ms = std::max(0, e.reload_ms - kTickMs);
    if (e.shooting && e.reload_ms == 0 && e.hurt_ms == 0) ready.push_back(id);
  }
  if (!rules().enemies_target) return;
  for (EntityId id : ready) archerShoots(id);
}

void Game::archerShoots(EntityId id) {
  Entity *e = entities_.find(id);
  if (!e) return;
  const glm::vec3 from = e->body.position + glm::vec3(0.0f, 1.5f, 0.0f);
  const float dist = glm::distance(e->aim_at, from);
  if (dist < 0.5f) return;
  // Aim a little high, for the drop over the flight, and a little wide.
  const float flight = dist / kEnemyArrowSpeed;
  std::uniform_real_distribution<float> wobble(-1.0f, 1.0f);
  glm::vec3 aim = e->aim_at;
  aim.y += 0.5f * kArrowGravity * flight * flight;
  aim += glm::vec3(wobble(rng_), wobble(rng_), wobble(rng_)) * (kArcherSpread * dist);
  const glm::vec3 dir = glm::normalize(aim - from);
  const EntityKind kind = e->kind;
  const uint8_t level = e->level;
  e->reload_ms = kArcherReloadMs;
  const auto arrow_id = entities_.spawn(EntityKind::Arrow, from + dir * 0.6f);
  if (!arrow_id) return;
  Entity &arrow = *entities_.find(*arrow_id);
  arrow.shooter = kind;
  arrow.level = level;
  arrow.body.velocity = dir * kEnemyArrowSpeed;
  arrow.yaw = arrowYaw(dir);
  arrow.pitch = arrowPitch(dir);
  arrow.stuck_ms = kArrowStuckMs - 8000; // theirs don't linger
  broadcast(SoundCue{Cue::BowShot, from});
}

PlayerId Game::arrowPlayerTarget(glm::vec3 at) const {
  constexpr float kSlack = 0.08f;
  for (const auto &[pid, ps] : players) {
    if (ps.vitals.dead()) continue;
    const glm::vec3 lo = ps.position - glm::vec3(kPlayerHalfWidth, 0.0f, kPlayerHalfWidth);
    const glm::vec3 hi = ps.position + glm::vec3(kPlayerHalfWidth, ps.height(), kPlayerHalfWidth);
    if (at.x >= lo.x - kSlack && at.x <= hi.x + kSlack && at.y >= lo.y - kSlack &&
        at.y <= hi.y + kSlack && at.z >= lo.z - kSlack && at.z <= hi.z + kSlack)
      return pid;
  }
  return 0;
}

// A skeleton's arrow finds a player: it rolls like a blow (a miss on a 1, a
// crit on a 20), and is spent either way.
void Game::arrowHitsPlayer(EntityId arrow_id, PlayerId victim) {
  Entity *arrow = entities_.find(arrow_id);
  PlayerState *ps = findPlayer(victim);
  if (!arrow || !ps) return;
  const EntityKind shooter = arrow->shooter;
  const uint8_t level = arrow->level;
  const glm::vec3 heading = arrow->body.velocity;
  entities_.remove(arrow_id);
  if (!isValidEntityKind(shooter) || !entityType(shooter).enemy) return;

  const EntityTypeDef &def = entityType(shooter);
  const glm::vec3 head = ps->position + glm::vec3(0.0f, ps->height(), 0.0f);
  const Roll roll = blowRoll(dice_.d20());
  if (roll == Roll::Miss) {
    combatText(CombatWord::Missed, head, ps->id);
    return;
  }
  int blow = creatureDamage(scaledDamage(def.enemy->damage, g_settings.difficulty) * Vitals::kHpScale,
                            level);
  if (roll == Roll::Crit) {
    blow = blow * kBlowCritPercent / 100;
    combatText(CombatWord::Ouch, head, ps->id);
  }
  hurt(*ps, blow, Harm::Armored);
  ps->hurt_by = "was shot by a " + std::string(def.name);
  glm::vec2 away(heading.x, heading.z);
  if (glm::length(away) > 1e-3f) {
    away = glm::normalize(away) * kEnemyKnockback * 0.5f;
    for (Client &client : clients)
      if (playerFor(client) == ps) client.link->deliver(KnockedBack{{away.x, kEnemyKnockUp * 0.5f, away.y}});
  }
  broadcast(SoundCue{Cue::Hurt, ps->position + glm::vec3(0.0f, ps->height() / 2, 0.0f)});
}

// The arrow hits `victim_id` as a player's blow would, and is spent.
void Game::arrowHits(EntityId arrow_id, EntityId victim_id) {
  Entity *arrow = entities_.find(arrow_id);
  Entity *e = entities_.find(victim_id);
  if (!arrow || !e) return;
  const PlayerState *shooter = findPlayer(arrow->owner);
  const glm::vec3 heading = arrow->body.velocity;
  const int points = arrow->arrow_points;
  const uint32_t owner = arrow->owner;
  const Enchant enchant = arrow->arrow_enchant;
  entities_.remove(arrow_id);

  int power = shooter && rules().xp ? meleePercent(levelFor(shooter->xp)) : 100;
  if (shooter && hasFeat(*shooter, Feat::MonsterHunter) &&
      (isEnemy(e->kind) || isAggressive(e->kind)))
    power = power * kHunterPercent / 100;
  power = power * dice_.between(kSpreadLow, kSpreadHigh) / 100;
  const glm::vec3 middle = e->body.position + glm::vec3(0.0f, e->body.height / 2, 0.0f);
  if (dice_.d20() == 20) { // a lucky shot: it always hits, but it can crit
    power = power * kSwingCritPercent / 100;
    combatText(CombatWord::Crit, middle);
  }
  e->damage_carry += points * power;
  e->health -= std::max(1, e->damage_carry / 100);
  e->damage_carry %= 100;
  e->last_hit_by = owner;
  e->last_hit_age_ms = e->age_ms;
  e->hurt_ms = kHurtFlashMs;
  enchantHit(*e, enchant);

  glm::vec2 away(heading.x, heading.z);
  if (glm::length(away) > 1e-3f) {
    away = glm::normalize(away) * kKnockback * 0.6f;
    e->body.velocity = {away.x, kKnockUp * 0.6f, away.y};
    e->body.on_ground = false;
  }
  if (isAggressive(e->kind)) {
    e->angry_ms = kAngryMs;
    e->calm_ms = 0;
  } else if (isAnimal(e->kind)) {
    e->flee_ms = kFleeMs;
    e->flee_from = shooter ? shooter->position : e->body.position - heading;
  }
  broadcast(SoundCue{e->health <= 0 ? Cue::KnockOut : Cue::Punch, middle});
  if (e->health <= 0) killEntity(victim_id);
  if (enchant == Enchant::Storm) storm(middle, victim_id, owner);
}

void Game::apply(Client &client, const SetTimeOfDay &cmd) {
  if (!hostOnly(client, "time")) return;
  clock_.time_of_day = std::fmod(std::max(cmd.seconds, 0.0f), 86400.0f);
}

void Game::apply(Client &client, const Save &) {
  if (hostOnly(client, "save")) save();
}

void Game::apply(Client &client, const GiveItem &cmd) {
  PlayerState *ps = playerFor(client);
  // The creative palette is for everyone; otherwise it's a host cheat.
  if (!ps || (!rules().palette && !hostOnly(client, "give"))) return;
  if (!isValidItem(cmd.id) || cmd.count == 0)
    return reject(client, "give: unknown item");
  // Same as collecting a drop: whatever doesn't fit lands at your feet.
  const bool plain = cmd.enchant == Enchant::None;
  if (!plain && !enchantFits(cmd.enchant, cmd.id))
    return reject(client, "give: that enchantment doesn't go on that");
  ItemStack left = ps->inventory.add({cmd.id, cmd.count, 0, cmd.enchant});
  sendInventory(client, *ps);
  while (!left.empty()) {
    ItemStack stack = split(left, itemDef(left.id).max_stack);
    if (!dropItem(stack, ps->position + glm::vec3(0, 0.5f, 0), {0, 2.0f, 0},
                  kThrowDropDelayMs))
      break;
  }
}

namespace {

bool isContainerSlot(int slot) {
  return slot >= kContainerSlot0 && slot < kContainerSlot0 + kChestSlots;
}
bool isFurnaceSlot(int slot) { return slot >= kFurnaceInput && slot <= kFurnaceOutput; }

// What a slot will take: anything in the inventory; smeltables in the input,
// fuel in the fuel slot, nothing put into the output.
bool accepts(int slot, ItemId id) {
  if (slot == kFurnaceInput) return smeltResult(id).has_value();
  if (slot == kFurnaceFuel) return fuelMs(id) > 0;
  if (slot == kFurnaceOutput) return false;
  return true;
}

ItemStack *furnaceSlot(Furnace &f, int slot) {
  if (slot == kFurnaceInput) return &f.input;
  if (slot == kFurnaceFuel) return &f.fuel;
  if (slot == kFurnaceOutput) return &f.output;
  return nullptr;
}

} // namespace

void Game::apply(Client &client, const MoveItems &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps) return;
  if (!isContainerSlot(cmd.from) && !isContainerSlot(cmd.to)) {
    if (!ps->inventory.move(cmd.from, cmd.to, cmd.count))
      return reject(client, "move: not allowed");
    return sendInventory(client, *ps);
  }

  // To or from the open furnace or chest. A chest's slots take anything.
  Furnace *f = openFurnace(*ps);
  Chest *chest = f ? nullptr : openChest(*ps);
  if (!f && !chest) return reject(client, "move: nothing open");
  auto slotOf = [&](int s) -> ItemStack * {
    if (f) return furnaceSlot(*f, s);
    return &(*chest)[s - kContainerSlot0];
  };
  auto takes = [&](int s, ItemId id) { return !f || accepts(s, id); };
  auto valid = [&](int s) {
    return Inventory::validSlot(s) || (f ? isFurnaceSlot(s) : isContainerSlot(s));
  };
  if (!valid(cmd.from) || !valid(cmd.to) || cmd.from == cmd.to)
    return reject(client, "move: not allowed");
  ItemStack src = isContainerSlot(cmd.from) ? *slotOf(cmd.from) : ps->inventory.slot(cmd.from);
  ItemStack dst = isContainerSlot(cmd.to) ? *slotOf(cmd.to) : ps->inventory.slot(cmd.to);
  bool swapping = !dst.empty() && dst.id != src.id;
  // Mending works across a chest and the inventory too; anything else is a
  // move, which both ends must allow.
  if (src.empty() ||
      !(repairItem(src, dst) ||
        (takes(cmd.to, src.id) && (!swapping || takes(cmd.from, dst.id)) &&
         Inventory::accepts(cmd.to, src.id) &&
         (!swapping || Inventory::accepts(cmd.from, dst.id)) && moveStack(src, dst, cmd.count))))
    return reject(client, "move: not allowed");

  auto store = [&](int slot, const ItemStack &s) {
    if (isContainerSlot(slot)) *slotOf(slot) = s;
    else ps->inventory.set(slot, s);
  };
  store(cmd.from, src);
  store(cmd.to, dst);
  sendInventory(client, *ps);
  sendContainerToViewers(*ps->open_container);
}

void Game::apply(Client &client, const OpenContainer &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead()) return;
  if (!inReach(*ps, cmd.pos)) return reject(client, "open: out of reach");
  BlockType b = world_.getBlockAt(glm::vec3(cmd.pos) + 0.5f);
  if (b == BlockType::TREASURE_CHEST) {
    if (!unlockTreasure(client, *ps, cmd.pos))
      return reject(client, "open: locked (needs a Treasure Key)");
  } else if (b == BlockType::CHEST) {
    chests_.try_emplace(cmd.pos); // a chest block with no record yet starts empty
  } else if (b == BlockType::FURNACE || b == BlockType::FURNACE_LIT) {
    furnaces_.try_emplace(cmd.pos); // a furnace block with no record yet starts empty
  } else {
    return reject(client, "open: that isn't a furnace or a chest");
  }
  if (ps->open_container != cmd.pos) {
    if (ps->open_container) leaveContainer(*ps);
    // The lid creaks open for the first to look in.
    if (chestAt(cmd.pos) && chestViewers(cmd.pos) == 0)
      broadcast(SoundCue{Cue::ChestOpen, glm::vec3(cmd.pos) + glm::vec3(0.5f, 1.0f, 0.5f)});
    // A furnace's door latches open for the first to look in, too.
    if (furnaceAt(cmd.pos) && chestViewers(cmd.pos) == 0)
      broadcast(SoundCue{Cue::FurnaceOpen, glm::vec3(cmd.pos) + 0.5f});
  }
  ps->open_container = cmd.pos;
  sendContainer(client, cmd.pos);
}

void Game::apply(Client &client, const CloseContainer &) {
  if (PlayerState *ps = playerFor(client); ps && ps->open_container) leaveContainer(*ps);
}

void Game::leaveContainer(PlayerState &ps) {
  const glm::ivec3 pos = *ps.open_container;
  ps.open_container.reset();
  // A chest that's gone (broken) makes its own sound.
  if (chestAt(pos) && chestViewers(pos) == 0)
    broadcast(SoundCue{Cue::ChestClose, glm::vec3(pos) + glm::vec3(0.5f, 1.0f, 0.5f)});
  if (furnaceAt(pos) && chestViewers(pos) == 0)
    broadcast(SoundCue{Cue::FurnaceClose, glm::vec3(pos) + 0.5f});
}

int Game::chestViewers(glm::ivec3 pos) {
  int n = 0;
  for (Client &c : clients)
    if (PlayerState *ps = playerFor(c); ps && ps->open_container == pos) ++n;
  return n;
}

Furnace *Game::openFurnace(const PlayerState &ps) {
  if (!ps.open_container || !inReach(ps, *ps.open_container)) return nullptr;
  return furnaceAt(*ps.open_container);
}

Chest *Game::openChest(const PlayerState &ps) {
  if (!ps.open_container || !inReach(ps, *ps.open_container)) return nullptr;
  return chestAt(*ps.open_container);
}

void Game::sendContainer(Client &client, glm::ivec3 pos) {
  ContainerView view;
  view.pos = pos;
  if (const Chest *c = chestAt(pos)) {
    view.kind = ContainerKind::Chest;
    view.slots.assign(c->begin(), c->end());
  } else if (const Furnace *f = furnaceAt(pos)) {
    view.input = f->input;
    view.fuel = f->fuel;
    view.output = f->output;
    if (f->burn_total_ms > 0) view.burn = static_cast<uint8_t>(f->burn_ms * 255 / f->burn_total_ms);
    view.cook = static_cast<uint8_t>(f->cook_ms * 255 / kSmeltMs);
  } else {
    view.open = false;
  }
  client.link->deliver(view);
}

void Game::sendContainerToViewers(glm::ivec3 pos) {
  for (Client &c : clients)
    if (PlayerState *ps = playerFor(c); ps && ps->open_container == pos) sendContainer(c, pos);
}

void Game::closeContainer(Client &client, PlayerState &ps) {
  ContainerView closed;
  closed.pos = *ps.open_container;
  closed.open = false;
  leaveContainer(ps);
  client.link->deliver(closed);
}

// ─── Dropped items ─────────────────────────────────────────────────────

void Game::apply(Client &client, const DropItem &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead()) return;
  const ItemStack &held = ps->inventory.slot(ps->selected_slot);
  if (held.empty()) return reject(client, "drop: nothing held");

  ItemStack thrown = ps->inventory.take(ps->selected_slot, cmd.whole_stack ? held.count : 1);
  sendInventory(client, *ps);

  // Throw along the look direction (same convention as the camera).
  float yaw = glm::radians(ps->yaw), pitch = glm::radians(ps->pitch);
  glm::vec3 look{std::cos(yaw) * std::cos(pitch), std::sin(pitch),
                 std::sin(yaw) * std::cos(pitch)};
  glm::vec3 from = ps->eyePosition() - glm::vec3(0.0f, 0.3f, 0.0f);
  dropItem(thrown, from, look * 6.0f + glm::vec3(0.0f, 2.0f, 0.0f), kThrowDropDelayMs);
  broadcast(SoundCue{Cue::Drop, from});
}

bool Game::dropItem(ItemStack stack, glm::vec3 pos, glm::vec3 velocity,
                    int pickup_delay_ms) {
  if (stack.empty()) return true;
  auto id = entities_.spawn(EntityKind::DroppedItem, pos);
  if (!id) {
    std::cerr << "[game] entity cap reached; dropped item lost\n";
    return false;
  }
  Entity *e = entities_.find(*id);
  e->item = stack;
  e->body.velocity = velocity;
  e->pickup_delay_ms = pickup_delay_ms;
  return true;
}

// Identical items lying close together become one stack (the older entity
// keeps it), so a pile of drops stays one pickup and one draw.
void Game::mergeDroppedItems() {
  auto &all = entities_.all();
  std::vector<EntityId> merged;
  for (auto a = all.begin(); a != all.end(); ++a) {
    Entity &ea = a->second;
    if (ea.kind != EntityKind::DroppedItem || ea.item.empty()) continue;
    for (auto b = std::next(a); b != all.end(); ++b) {
      Entity &eb = b->second;
      if (eb.kind != EntityKind::DroppedItem || eb.item.empty()) continue;
      if (eb.item.id != ea.item.id) continue;
      if (glm::distance(ea.body.position, eb.body.position) > kMergeRange) continue;
      mergeInto(ea.item, eb.item);
      ea.pickup_delay_ms = std::max(ea.pickup_delay_ms, eb.pickup_delay_ms);
      if (eb.item.empty()) merged.push_back(b->first);
    }
  }
  for (EntityId id : merged) entities_.remove(id);
}

void Game::pickUpDroppedItems() {
  std::vector<EntityId> taken;
  for (Client &client : clients) {
    PlayerState *ps = playerFor(client);
    if (!ps || ps->vitals.dead()) continue;
    glm::vec3 centre = ps->position + glm::vec3(0.0f, 0.9f, 0.0f);
    bool changed = false, shiny = false;
    for (auto &[id, e] : entities_.all()) {
      if (e.kind != EntityKind::DroppedItem || e.item.empty()) continue;
      if (e.pickup_delay_ms > 0) continue;
      if (glm::distance(e.body.position, centre) > kPickupRange) continue;
      ItemStack before = e.item;
      e.item = ps->inventory.add(e.item);
      if (e.item == before) continue; // no room at all
      changed = true;
      shiny = shiny || isShiny(before.id);
      if (e.item.empty()) taken.push_back(id);
    }
    if (changed) {
      sendInventory(client, *ps);
      client.link->deliver(SoundCue{shiny ? Cue::PickupShiny : Cue::Pickup, centre});
    }
  }
  for (EntityId id : taken) entities_.remove(id);
}

// ─── Hitting entities ──────────────────────────────────────────────────

void Game::apply(Client &client, const AttackEntity &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead()) return;
  if (ps->riding) return reject(client, "attack: in a boat");
  Entity *e = entities_.find(cmd.id);
  if (!e) return reject(client, "attack: no such entity");
  if (e->kind == EntityKind::Boat) return pickUpBoat(client, *ps, cmd.id);
  const EntityTypeDef &def = entityType(e->kind);
  if (def.max_health <= 0) return reject(client, "attack: can't hit that");
  if (e->pet) return reject(client, "attack: that's " + e->pet->name + "'s");
  if (ps->attack_cooldown_ms > 0) return reject(client, "attack: too soon");

  if (!inReachOf(*ps, *e)) return reject(client, "attack: out of reach");

  ps->attack_cooldown_ms = kAttackCooldownMs;
  ++ps->swings;
  const ItemStack in_hand = working(ps->inventory.slot(ps->selected_slot)); // worn out: a bare hand
  const ItemId held = in_hand.id;
  const Enchant enchant = in_hand.enchant;
  const bool mighty = ps->inventory.slot(kArmorSlot0 + static_cast<int>(ArmorPiece::Gloves)).enchant ==
                      Enchant::Mighty;
  int power = rules().xp ? meleePercent(levelFor(ps->xp)) : 100;
  if (hasFeat(*ps, Feat::MonsterHunter) && (isEnemy(e->kind) || isAggressive(e->kind)))
    power = power * kHunterPercent / 100;
  // Out of survival, levels don't count: only a 1 misses.
  const int level = rules().xp ? levelFor(ps->xp) : e->level;
  const Roll roll = swingRoll(dice_.d20(), level, e->level,
                             toolOf(held).kind == ToolKind::Sword);
  const glm::vec3 middle = e->body.position + glm::vec3(0.0f, e->body.height / 2, 0.0f);
  if (roll == Roll::Miss) { // the swing's spent and the tool's used all the same
    combatText(CombatWord::Miss, middle);
    if (rules().timed_mining && wearHeldTool(client, *ps)) sendInventory(client, *ps);
    return;
  }
  power = power * dice_.between(kSpreadLow, kSpreadHigh) / 100;
  if (roll == Roll::Crit) {
    power = power * kSwingCritPercent / 100;
    combatText(CombatWord::Crit, middle);
  }
  e->damage_carry += (attackDamage(held) + (enchant == Enchant::Frost ? kFrostPoints : 0) +
                      (mighty ? kMightyPoints : 0)) * power;
  e->health -= std::max(1, e->damage_carry / 100); // a hit always tells
  e->damage_carry %= 100;
  e->last_hit_by = ps->id;
  e->last_hit_age_ms = e->age_ms;
  e->hurt_ms = kHurtFlashMs;
  if (held == ItemId::RUBY_SWORD) e->burning_ms = kBurnMs; // and it catches fire
  enchantHit(*e, enchant);
  if (held == ItemId::RUBY_SWORD && enchant == Enchant::Fire) // both burn, for longer
    e->burning_ms = kBurnMs + kEnchantBurnMs;
  if (rules().timed_mining && wearHeldTool(client, *ps)) sendInventory(client, *ps);

  // Knock it away from the attacker (straight back if they overlap).
  glm::vec2 away(e->body.position.x - ps->position.x, e->body.position.z - ps->position.z);
  if (glm::length(away) < 1e-3f) {
    float yaw = glm::radians(ps->yaw);
    away = {std::cos(yaw), std::sin(yaw)};
  }
  const bool gust = enchant == Enchant::Gust;
  away = glm::normalize(away) * kKnockback * (gust ? kGustPush : 1.0f);
  e->body.velocity = {away.x, kKnockUp * (gust ? kGustLift : 1.0f), away.y};
  e->body.on_ground = false;
  if (isAggressive(e->kind)) { // it fights back
    e->angry_ms = kAngryMs;
    e->calm_ms = 0;
  } else if (isAnimal(e->kind)) { // it runs for it
    e->flee_ms = kFleeMs;
    e->flee_from = ps->position;
  }

  const Cue hit = e->health <= 0                          ? Cue::KnockOut
                  : toolOf(held).kind == ToolKind::Sword ? Cue::Slash
                                                          : Cue::Punch;
  broadcast(SoundCue{hit, e->body.position + glm::vec3(0.0f, e->body.height / 2, 0.0f)});
  if (e->health <= 0) killEntity(cmd.id);
  if (enchant == Enchant::Storm) storm(middle, cmd.id, ps->id);
}

void Game::storm(glm::vec3 from, EntityId struck, PlayerId by) {
  std::vector<std::pair<float, EntityId>> near;
  for (const auto &[id, e] : entities_.all()) {
    if (id == struck || e.pet || e.health <= 0) continue;
    if (!isEnemy(e.kind) && !(isAggressive(e.kind) && e.angry_ms > 0)) continue;
    const float away = glm::distance(e.body.position, from);
    if (away <= kStormRange) near.push_back({away, id});
  }
  std::sort(near.begin(), near.end());
  if (near.size() > kStormJumps) near.resize(kStormJumps);
  for (const auto &[away, id] : near) {
    Entity &e = *entities_.find(id);
    const glm::vec3 to = e.body.position + glm::vec3(0.0f, e.body.height / 2, 0.0f);
    e.health -= kStormDamage;
    e.last_hit_by = by;
    e.last_hit_age_ms = e.age_ms;
    e.hurt_ms = kHurtFlashMs;
    e.lucky = false;
    broadcast(Lightning{from, to});
    broadcast(SoundCue{Cue::Zap, to});
    if (e.health > 0) continue;
    broadcast(SoundCue{Cue::KnockOut, to});
    killEntity(id);
  }
}

void Game::enchantHit(Entity &e, Enchant enchant) {
  e.lucky = enchant == Enchant::Lucky;
  if (enchant == Enchant::Fire) e.burning_ms = std::max(e.burning_ms, kEnchantBurnMs);
  if (enchant == Enchant::Frost) {
    if (e.chill_ms == 0) broadcast(SoundCue{Cue::Chill, e.body.position});
    e.chill_ms = kChillMs;
  }
}

void Game::apply(Client &client, const SpawnDebugEntity &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead() || !hostOnly(client, "spawn")) return;
  if (!isValidEntityKind(cmd.kind)) return reject(client, "spawn: unknown kind");
  float yaw = glm::radians(ps->yaw);
  glm::vec3 ahead{std::cos(yaw), 0.0f, std::sin(yaw)};
  const auto id = entities_.spawn(cmd.kind, ps->position + ahead * 3.0f + glm::vec3(0, 0.5f, 0));
  if (!id) return reject(client, "spawn: entity cap reached");
  entities_.find(*id)->no_xp = true; // conjured: nothing earned
}

// Reach is measured to the nearest point of the entity's box, matching the
// client's ray against that box.
bool Game::inReachOf(const PlayerState &ps, const Entity &e) const {
  const float grown = e.elite ? kEliteSize : 1.0f; // as it's drawn
  glm::vec3 lo = e.body.position - glm::vec3(e.body.half_width, 0, e.body.half_width) * grown;
  glm::vec3 hi = e.body.position + glm::vec3(e.body.half_width, e.body.height,
                                             e.body.half_width) * grown;
  glm::vec3 eye = ps.eyePosition();
  return glm::distance(eye, glm::clamp(eye, lo, hi)) <= kPlayerReach;
}

// ─── Animals and food ──────────────────────────────────────────────────

void Game::apply(Client &client, const InteractEntity &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead()) return;
  Entity *e = entities_.find(cmd.id);
  if (!e || (!isAnimal(e->kind) && e->kind != EntityKind::Villager))
    return reject(client, "interact: nothing to do");
  if (!inReachOf(*ps, *e)) return reject(client, "interact: out of reach");
  if (e->kind == EntityKind::Villager) return talkTo(*ps, *e);
  if (isPetKind(e->kind)) return interactPet(client, *ps, *e);

  const AnimalDef &animal = *entityType(e->kind).animal;
  const ItemStack &held = ps->inventory.slot(ps->selected_slot);
  if (held.empty() ||
      std::find(animal.eats.begin(), animal.eats.end(), held.id) == animal.eats.end())
    return reject(client, "feed: it doesn't want that");
  if (e->fed_cooldown_ms > 0) return reject(client, "feed: not hungry yet");

  ps->inventory.take(ps->selected_slot, 1);
  sendInventory(client, *ps);
  recordDeed(*ps, Deed::FedAnimal);
  awardXp(*ps, kXpFeed, XpSource::Farming);
  e->happy_ms = kHappyMs;
  e->fed_cooldown_ms = kFedCooldownMs;
  if (isAggressive(e->kind)) { // calmed, not grateful: no gift
    e->calm_ms = kCalmMs;
    e->angry_ms = 0;
    return;
  }
  if (animal.product.empty()) return; // a heart is thanks enough (a Giraffe)
  e->product_delay_ms = kProductDelayMs;
  e->product_pending = true;
}

// ─── Pets ──────────────────────────────────────────────────────────────

bool Game::ownsPet(const Client &client, const PlayerState &ps, const PetOwner &owner) {
  if (owner.host) return client.role == Role::Host;
  return client.role == Role::Guest && ps.name == owner.name;
}

int Game::petsOf(const Client &client, const PlayerState &ps) const {
  int n = 0;
  for (const auto &[id, e] : entities_.all())
    n += e.pet && !isMount(e.kind) && ownsPet(client, ps, *e.pet);
  return n;
}

void Game::interactPet(Client &client, PlayerState &ps, Entity &e) {
  const EntityTypeDef &def = entityType(e.kind);
  const AnimalDef &animal = *def.animal;
  const ItemStack &held = ps.inventory.slot(ps.selected_slot);
  const bool treat = !held.empty() && std::find(animal.eats.begin(), animal.eats.end(),
                                                held.id) != animal.eats.end();

  if (e.pet && def.mount) { // anyone may ride it; a treat is just a heart
    if (!treat) return board(client, ps, e);
    e.happy_ms = kHappyMs;
    ps.inventory.take(ps.selected_slot, 1);
    sendInventory(client, ps);
    return;
  }
  if (e.pet) {
    e.happy_ms = kHappyMs;
    if (!ownsPet(client, ps, *e.pet))
      return reject(client, "pet: that's " + e.pet->name + "'s pet");
    if (treat) { // a "good dog" treat: just a heart
      ps.inventory.take(ps.selected_slot, 1);
      sendInventory(client, ps);
    } else {
      e.pet->sitting = !e.pet->sitting;
    }
    return;
  }

  // A stray: treats tame it.
  if (!treat) return reject(client, "feed: it doesn't want that");
  if (e.fed_cooldown_ms > 0) return reject(client, "feed: not so fast");
  const bool last = e.treats + 1 >= animal.tame_treats;
  if (last && !def.mount && petsOf(client, ps) >= kMaxPets)
    return reject(client, "pet: you have lots of pets already");

  ps.inventory.take(ps.selected_slot, 1);
  sendInventory(client, ps);
  e.happy_ms = kHappyMs;
  e.fed_cooldown_ms = kTreatCooldownMs;
  ++e.treats;
  if (!last) return;
  std::uniform_int_distribution<int> colour(1, kCollarColours);
  e.pet = PetOwner{client.role == Role::Host, ps.name, static_cast<uint8_t>(colour(rng_)),
                   false};
  e.flee_ms = 0;
  e.level = 0; // pets have none, so theirs is the same after a reload
  e.max_health = def.max_health;
  e.health = std::min(e.health, e.max_health);
  if (def.mount) {
    client.link->deliver(Notice{"The " + std::string(def.name) + " is yours! Right-click to ride"});
    return;
  }
  recordDeed(ps, Deed::TamedPet);
  client.link->deliver(Notice{"The " + std::string(def.name) + " is your pet now!"});
}

// Ridden horses are moved by their riders' reports, not by their brains.
void Game::markRidden() {
  for (auto &[id, e] : entities_.all()) e.ridden = false;
  for (const auto &[pid, ps] : players)
    if (ps.riding)
      if (Entity *e = entities_.find(ps.riding->boat)) e->ridden = true;
}

void Game::setPetTargets() {
  for (auto &[id, e] : entities_.all()) {
    if (!e.pet || isMount(e.kind)) continue; // a horse stays where it's left
    e.follow.reset();
    for (const Client &client : clients) {
      const PlayerState *ps = client.player ? findPlayer(*client.player) : nullptr;
      if (ps && !ps->vitals.dead() && ownsPet(client, *ps, *e.pet)) {
        e.follow = ps->position;
        break;
      }
    }
  }
}

std::optional<glm::vec3> Game::groundNear(glm::vec3 near, float half_width,
                                          float height) const {
  PhysicsBody body;
  body.half_width = half_width;
  body.height = height;
  const glm::ivec3 c = glm::ivec3(glm::floor(near));
  std::optional<glm::vec3> best;
  float best_d = 0.0f;
  for (int dx = -kCatchUpRange; dx <= kCatchUpRange; ++dx)
    for (int dz = -kCatchUpRange; dz <= kCatchUpRange; ++dz)
      for (int dy = 1; dy >= -2; --dy) {
        const glm::ivec3 cell = c + glm::ivec3(dx, dy, dz);
        const glm::vec3 at{cell.x + 0.5f, static_cast<float>(cell.y), cell.z + 0.5f};
        if (!isSolidGround(world_.getBlockAt(at - glm::vec3(0.0f, 0.5f, 0.0f)))) continue;
        if (body.collidesAt(&world_, at)) continue;
        if (isLiquid(world_.getBlockAt(at + glm::vec3(0.0f, 0.1f, 0.0f)))) continue;
        float d = glm::distance(at, near);
        if (!best || d < best_d) {
          best = at;
          best_d = d;
        }
        break; // the highest open floor in this column
      }
  return best;
}

void Game::catchUpPets() {
  if (tick_count % (1000 / kTickMs) != 0) return;
  for (auto &[id, e] : entities_.all()) {
    if (!e.pet || e.pet->sitting || !e.follow) continue;
    const auto *brain = dynamic_cast<const PetBrain *>(e.brain.get());
    const bool stuck = brain && brain->stuckMs() >= kStuckMs;
    if (glm::distance(e.body.position, *e.follow) <= kCatchUpDistance && !stuck) continue;
    auto spot = groundNear(*e.follow, e.body.half_width, e.body.height);
    if (!spot) continue; // the owner's on water or in the air: try again soon
    e.body.position = *spot;
    e.body.velocity = glm::vec3(0.0f);
    e.brain = entityType(e.kind).brain(); // a fresh start: no old path or stuck time
  }
}

// A fed animal's product pops out once its short delay has passed.
void Game::releaseAnimalProducts() {
  std::vector<std::pair<ItemStack, glm::vec3>> out;
  for (auto &[id, e] : entities_.all()) {
    if (!e.product_pending || e.product_delay_ms > 0) continue;
    e.product_pending = false;
    const AnimalDef &animal = *entityType(e.kind).animal;
    ItemStack gift = animal.product;
    if (!animal.other_products.empty()) {
      const auto n = static_cast<int>(animal.other_products.size());
      const int pick = std::uniform_int_distribution<int>(0, n)(rng_);
      if (pick > 0) gift.id = animal.other_products[pick - 1];
    }
    out.push_back({gift,
                   e.body.position + glm::vec3(0.0f, e.body.height * 0.6f, 0.0f)});
  }
  // Spawn after iterating: dropItem adds to the store being walked.
  std::uniform_real_distribution<float> side(-1.0f, 1.0f);
  for (auto &[stack, at] : out)
    dropItem(stack, at, {side(rng_), 3.5f, side(rng_)}, kBreakDropDelayMs);
}

void Game::apply(Client &client, const Craft &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead()) return;
  if (cmd.recipe >= recipes().size()) return reject(client, "craft: no such recipe");
  const Recipe &recipe = recipes()[cmd.recipe];
  if (mode_ != GameMode::Creative && !knows(recipe, ps->seen))
    return reject(client, "craft: you haven't discovered that yet");
  if (recipe.needs_table && !tableInReach(*ps))
    return reject(client, "craft: needs a Crafting Table nearby");
  if (timesAffordable(recipe, ps->inventory) < 1)
    return reject(client, "craft: missing ingredients");

  int made = 0;
  while (auto after = craftOnce(recipe, ps->inventory)) {
    ps->inventory = *after;
    ++made;
    if (!cmd.all) break;
  }
  if (made == 0) return reject(client, "craft: no room in your inventory");
  sendInventory(client, *ps);
  client.link->deliver(SoundCue{Cue::Craft, ps->eyePosition()});
  const auto made_id = static_cast<size_t>(recipe.makes.id);
  if (made_id < ps->crafted.size() && !ps->crafted.test(made_id) && rules().xp) {
    see(ps->crafted, recipe.makes.id);
    awardXp(*ps, kXpNewCraft, XpSource::Crafting);
  }
}

void Game::apply(Client &client, const EnchantItem &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead()) return;
  if (cmd.enchant == Enchant::None || !isKnownEnchant(cmd.enchant))
    return reject(client, "enchant: no such enchantment");
  const bool creative = mode_ == GameMode::Creative;
  if (!creative && !knowsEnchant(cmd.enchant, ps->seen))
    return reject(client, "enchant: you haven't discovered that yet");
  if (!enchantingTableWithinReach(world_, ps->eyePosition()))
    return reject(client, "enchant: needs an Enchanting Table nearby");
  const auto after = enchantOnce(cmd.enchant, cmd.slot, ps->inventory, creative);
  if (!after) return reject(client, "enchant: that won't work");
  ps->inventory = *after;
  sendInventory(client, *ps);
  client.link->deliver(SoundCue{Cue::Enchanted, ps->eyePosition()});
  if (rules().xp) awardXp(*ps, kXpNewCraft, XpSource::Crafting);
}

void Game::apply(Client &client, const EatItem &) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead()) return;
  const ItemStack &held = ps->inventory.slot(ps->selected_slot);
  if (held.empty() || itemDef(held.id).food_heal <= 0)
    return reject(client, "eat: that isn't food");
  if (ps->vitals.health() >= ps->vitals.maxHealth() && ps->vitals.fedMs() >= Vitals::kMaxFedMs)
    return reject(client, "eat: not hungry");

  int heal = itemDef(held.id).food_heal;
  ps->inventory.take(ps->selected_slot, 1);
  sendInventory(client, *ps);
  ps->vitals.heal(heal * Vitals::kHpScale);
  ps->vitals.feed(heal);
  broadcast(SoundCue{Cue::Eat, ps->eyePosition()});
}

// ─── Fishing ───────────────────────────────────────────────────────────

namespace {

bool inWaterAt(const World &world, glm::vec3 p) { return isWater(world.getBlockAt(p)); }

} // namespace

void Game::apply(Client &client, const CastLine &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead()) return;
  if (working(ps->inventory.slot(ps->selected_slot)).id != ItemId::FISHING_ROD)
    return reject(client, "cast: no fishing rod held");
  glm::vec3 dir = cmd.dir;
  if (!std::isfinite(dir.x) || !std::isfinite(dir.y) || !std::isfinite(dir.z) ||
      glm::length(dir) < 0.1f)
    return reject(client, "cast: bad direction");
  dir = glm::normalize(dir);

  endLine(*ps); // one line each: a new cast replaces the old
  auto id = entities_.spawn(EntityKind::Bobber, ps->eyePosition() + dir * 0.6f);
  if (!id) return reject(client, "cast: entity cap reached");
  Entity &bobber = *entities_.find(*id);
  bobber.owner = ps->id;
  bobber.body.swims = true; // no sinking: it floats
  bobber.body.glides = true;
  bobber.body.velocity = dir * kCastSpeed + glm::vec3(0.0f, kCastLift, 0.0f);
  ps->fishing = PlayerState::Fishing{*id};
}

void Game::apply(Client &client, const ReelIn &) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead()) return;
  if (!ps->fishing) return reject(client, "reel: no line out");
  const Entity *bobber = entities_.find(ps->fishing->bobber);
  bool bite = bobber && ps->fishing->window_end_ms != 0;
  glm::vec3 at = bobber ? bobber->body.position : glm::vec3(0.0f);
  endLine(*ps);
  if (!bite) return; // too early, or on land: nothing on the hook

  glm::ivec3 cell(std::floor(at.x), std::floor(at.y + 0.1f), std::floor(at.z));
  ItemStack got = rollCatch(world_, cell, rng_);
  ItemStack left = ps->inventory.add(got);
  if (!left.empty())
    dropItem(left, ps->position + glm::vec3(0.0f, 0.5f, 0.0f), glm::vec3(0.0f),
             kBreakDropDelayMs);
  client.link->deliver(Caught{got.id});
  awardXp(*ps, kXpFish, XpSource::Fishing);
  // Only the rod wears, even if they've switched since the line's last check.
  if (rules().timed_mining && working(ps->inventory.slot(ps->selected_slot)).id == ItemId::FISHING_ROD)
    spendUse(client, *ps);
  sendInventory(client, *ps);
}

void Game::endLine(PlayerState &ps) {
  if (!ps.fishing) return;
  entities_.remove(ps.fishing->bobber);
  ps.fishing.reset();
}

void Game::tickFishing() {
  const uint64_t now = nowMs();
  for (auto &[pid, ps] : players) {
    if (!ps.fishing) continue;
    PlayerState::Fishing &line = *ps.fishing;
    Entity *bobber = entities_.find(line.bobber);
    // The line breaks: switching away from the rod, walking off, dying.
    if (!bobber || ps.vitals.dead() ||
        working(ps.inventory.slot(ps.selected_slot)).id != ItemId::FISHING_ROD ||
        glm::distance(ps.position, bobber->body.position) > kLineBreakDistance) {
      endLine(ps);
      continue;
    }

    PhysicsBody &body = bobber->body;
    if (!inWaterAt(world_, body.position + glm::vec3(0.0f, 0.1f, 0.0f))) {
      // On land or still flying: nothing will bite.
      line.bite_at_ms = line.window_end_ms = 0;
      bobber->biting = false;
      continue;
    }
    // Float at the top of the water, a little sunk.
    glm::vec3 top = body.position + glm::vec3(0.0f, 0.1f, 0.0f);
    while (inWaterAt(world_, top + glm::vec3(0.0f, 1.0f, 0.0f))) top.y += 1.0f;
    body.position.y = std::floor(top.y) + 1.0f - 0.12f;
    body.velocity = glm::vec3(0.0f);

    auto rollWait = [&] {
      bool near = false;
      for (const auto &[id, e] : entities_.all())
        near |= isFish(e.kind) && glm::distance(e.body.position, body.position) <= kFishNearBobber;
      const bool lure = ps.inventory.slot(ps.selected_slot).enchant == Enchant::Lure;
      line.bite_at_ms = now + biteWaitMs(rng_, near) * (lure ? kLurePercent : 100) / 100;
    };
    if (line.bite_at_ms == 0) rollWait();
    if (line.window_end_ms == 0 && now >= line.bite_at_ms) {
      line.window_end_ms = now + kBiteWindowMs;
    } else if (line.window_end_ms != 0 && now > line.window_end_ms + kBreakSlackMs) {
      line.window_end_ms = 0; // missed it: the fish swims off
      rollWait();
    }
    bobber->biting = line.window_end_ms != 0;
  }
}

// ─── Enemies ───────────────────────────────────────────────────────────

void Game::removeEnemies() {
  bool peaceful = g_settings.difficulty == Difficulty::Peaceful;
  bool day = !isNight(clock_.fractionOfDay());
  std::vector<EntityId> gone;
  for (auto &[id, e] : entities_.all()) {
    // Peaceful: wild animals that fight stay calm instead of going away.
    if (peaceful && isAggressive(e.kind)) e.calm_ms = std::max(e.calm_ms, 2 * kTickMs);
    if (!isEnemy(e.kind)) continue;
    if (peaceful) {
      gone.push_back(id);
      continue;
    }
    // Sunrise: surface enemies out under the sky simply vanish (no drops).
    const glm::vec3 &p = e.body.position;
    glm::ivec3 feet(std::floor(p.x), std::floor(p.y + 0.01f), std::floor(p.z));
    if (day && !e.elite && entityType(e.kind).enemy->vanish_at_dawn && // elites stay
        world_.getSkyLightAt(feet) >= kSurfaceEnemyMinSkyLight)
      gone.push_back(id);
  }
  for (EntityId id : gone) entities_.remove(id);
}

namespace {

// Distance between two boxes (0 when they touch or overlap).
float boxGap(glm::vec3 a_lo, glm::vec3 a_hi, glm::vec3 b_lo, glm::vec3 b_hi) {
  glm::vec3 gap = glm::max(glm::vec3(0.0f), glm::max(a_lo - b_hi, b_lo - a_hi));
  return glm::length(gap);
}

} // namespace

void Game::prickPlayers() {
  if (!rules().damage) return;
  for (auto &[id, ps] : players) {
    if (ps.vitals.dead() || ps.riding || ps.prick_cooldown_ms > 0) continue;
    // The cells round the player's box, a hair bigger, so leaning on a
    // cactus counts.
    const glm::vec3 reach(kPlayerHalfWidth + kPrickRange, 0.0f, kPlayerHalfWidth + kPrickRange);
    const glm::ivec3 lo(glm::floor(ps.position - reach - glm::vec3(0, kPrickRange, 0)));
    const glm::ivec3 hi(glm::floor(ps.position + reach + glm::vec3(0, ps.height(), 0)));
    bool touching = false;
    for (int y = lo.y; y <= hi.y && !touching; ++y)
      for (int z = lo.z; z <= hi.z && !touching; ++z)
        for (int x = lo.x; x <= hi.x && !touching; ++x)
          touching = world_.getBlockAt(glm::vec3(x, y, z) + 0.5f) == BlockType::CACTUS;
    if (!touching) continue;
    hurt(ps, kPrickDamage, Harm::Armored);
    ps.hurt_by = "was pricked by a cactus";
    ps.prick_cooldown_ms = kPrickCooldownMs;
  }
}

int Game::hurt(PlayerState &ps, int amount, Harm harm) {
  if (ps.vitals.dead() || amount <= 0) return 0;
  int through = amount;
  bool worn = false;
  if (harm == Harm::Armored) {
    // Armor takes some off each blow and a point for it, whatever its size.
    const int defense = ps.inventory.defense();
    const int block = defense > 0 ? dice_.between(blockLow(defense), defense) : 0;
    if (block > 0) {
      through = std::max(0, amount - block);
      // Thick Hide: one blocked blow in kHideOdds costs nothing.
      if (!(hasFeat(ps, Feat::ThickHide) && dice_.oneIn(kHideOdds)))
        worn = ps.inventory.wearArmor();
      if (through == 0)
        combatText(CombatWord::Blocked, ps.position + glm::vec3(0.0f, ps.height(), 0.0f), ps.id);
    }
  }
  ps.vitals.damage(through);
  if (ps.sleeping_in) ps.sleep_health = std::numeric_limits<int>::max(); // a hit wakes, felt or not
  if (worn)
    if (Client *c = clientOf(ps.id)) sendInventory(*c, ps);
  return through;
}

void Game::combatText(CombatWord word, glm::vec3 at, PlayerId player) {
  broadcast(CombatText{word, at, player});
}

void Game::awardXp(PlayerState &ps, uint32_t amount, XpSource source) {
  if (!rules().xp || amount == 0) return;
  int highest = 0;
  for (const auto &[id, other] : players) highest = std::max(highest, levelFor(other.xp));
  const int before = levelFor(ps.xp);
  amount = std::min(source == XpSource::Discovery ? amount // the same for all
                                    : withCatchUp(amount, before, highest, ps.xp_tenths), maxXp() - std::min(ps.xp, maxXp()));
  if (amount == 0) return; // at the top
  ps.xp += amount;
  if (Client *c = clientOf(ps.id)) c->link->deliver(ProgressState{ps.xp, amount, source, ps.feats});
  const int after = levelFor(ps.xp);
  if (after == before) return;
  ps.vitals.levelUp(after);
  refreshBreath(ps);
  if (before / 5 != after / 5 && after / 5 <= kFeatTiers) // 5, 10 or 15 passed
    for (Client &client : clients)
      if (playerFor(client) == &ps)
        client.link->deliver(Notice{"A new feat to choose: press K"});
  broadcast(SoundCue{Cue::LevelUp, ps.position + glm::vec3(0.0f, ps.height() / 2, 0.0f)});
  std::string line = ps.name + " reached level " + std::to_string(after) + "!";
  if (levelTitle(after) != levelTitle(before))
    line += " (" + std::string(levelTitle(after)) + ")";
  postChat(0, "", line);
}

bool Game::killCredited(const Entity &e) const {
  return !e.no_xp && e.last_hit_by != 0 && e.age_ms - e.last_hit_age_ms <= kKillCreditMs;
}

void Game::awardKill(const Entity &e) {
  // Only a fight's end pays: not lava finding something hit long ago.
  if (!killCredited(e)) return;
  const EntityTypeDef &def = entityType(e.kind);
  if (isEnemy(e.kind) || isAggressive(e.kind)) { // everyone there shares it
    for (auto &[id, ps] : players)
      if (id == e.last_hit_by ||
          (!ps.vitals.dead() && glm::distance(ps.position, e.body.position) <= kXpShareRange))
        awardXp(ps,
                xpForKill(xpForMonster(def.max_health), e.level, levelFor(ps.xp)) *
                    (e.elite ? kEliteXp : 1),
                XpSource::Fighting);
    if (isEnemy(e.kind)) { // one roll, and everyone there gets as much
      std::uniform_int_distribution<int> luck(0, kCoinRolls - 1);
      const uint32_t coins = coinsForKill(def.max_health, e.level, luck(rng_), e.elite);
      for (auto &[id, ps] : players)
        if (id == e.last_hit_by ||
            (!ps.vitals.dead() && glm::distance(ps.position, e.body.position) <= kXpShareRange))
          awardCoins(ps, coins);
    }
  } else if (def.animal) {
    if (auto it = players.find(e.last_hit_by); it != players.end())
      awardXp(it->second,
              xpForKill(xpForAnimal(def.max_health), e.level, levelFor(it->second.xp)),
              XpSource::Fighting);
  }
}

void Game::awardCoins(PlayerState &ps, uint32_t amount) {
  if (!rules().money) return;
  amount = std::min(amount, kMaxCoins - std::min(ps.coins, kMaxCoins));
  if (amount == 0) return; // the wallet is full
  ps.coins += amount;
  if (Client *c = clientOf(ps.id)) c->link->deliver(CoinState{ps.coins, amount});
}

void Game::apply(Client &client, const Trade &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead()) return;
  if (!rules().money) return reject(client, "trade: no money in this mode");
  Entity *e = entities_.find(cmd.villager);
  if (!e || e->kind != EntityKind::Villager) return reject(client, "trade: nobody there");
  if (!inReachOf(*ps, *e)) return reject(client, "trade: out of reach");
  const std::vector<Offer> offers = shopOffers(e->variant);
  if (cmd.offer >= offers.size()) return reject(client, "trade: no such thing");
  const Offer &offer = offers[cmd.offer];
  if (cmd.buying && ps->coins < offer.buy) return reject(client, "trade: not enough coins");
  const std::optional<Inventory> after =
      cmd.buying ? buyLot(offer, ps->inventory) : sellLot(offer, ps->inventory);
  if (!after) return reject(client, cmd.buying ? "trade: can't buy that" : "trade: can't sell that");
  talkTo(*ps, *e);
  recordDeed(*ps, Deed::Traded);
  ps->inventory = *after;
  sendInventory(client, *ps);
  if (cmd.buying) {
    ps->coins -= offer.buy;
    client.link->deliver(CoinState{ps->coins, 0});
  } else {
    awardCoins(*ps, offer.sell);
  }
}

void Game::apply(Client &client, const Barter &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps || ps->vitals.dead()) return;
  if (!rules().money) return reject(client, "swap: not in this mode"); // as the shops
  Entity *e = entities_.find(cmd.villager);
  if (!e || e->kind != EntityKind::Villager) return reject(client, "swap: nobody there");
  if (!inReachOf(*ps, *e)) return reject(client, "swap: out of reach");
  const std::vector<Recipe> swaps = swapOffers(e->variant);
  if (cmd.swap >= swaps.size()) return reject(client, "swap: no such thing");
  const std::optional<Inventory> after = craftOnce(swaps[cmd.swap], ps->inventory);
  if (!after) return reject(client, "swap: you haven't got what they want");
  talkTo(*ps, *e);
  recordDeed(*ps, Deed::Swapped);
  ps->inventory = *after;
  sendInventory(client, *ps);
}

void Game::burnPlayers() {
  for (auto &[id, ps] : players) {
    if (!rules().damage || ps.vitals.dead() || ps.fly) {
      ps.burning_ms = ps.burn_tick_ms = 0;
      continue;
    }
    if (touchesLava(ps.position, kPlayerHalfWidth, ps.height())) {
      if (ps.burning_ms < kLavaBurnMs) broadcast(SoundCue{Cue::Hiss, ps.position}); // in they go
      ps.burning_ms = kLavaBurnMs; // from when they get out
      ps.burn_tick_ms += kTickMs;
      if (ps.burn_tick_ms >= kLavaIntervalMs) {
        ps.burn_tick_ms -= kLavaIntervalMs;
        hurt(ps, kLavaDamage, Harm::Plain);
        ps.hurt_by = "tried to swim in lava";
      }
      continue;
    }
    if (ps.burning_ms <= 0) continue;
    // Out, but still alight; water puts it out.
    if (isWater(world_.getBlockAt(ps.position + glm::vec3(0.0f, 0.1f, 0.0f)))) {
      ps.burning_ms = ps.burn_tick_ms = 0;
      continue;
    }
    ps.burning_ms -= kTickMs;
    ps.burn_tick_ms += kTickMs;
    if (ps.burn_tick_ms >= 1000) {
      ps.burn_tick_ms -= 1000;
      hurt(ps, kLavaBurnDamage, Harm::Plain);
      ps.hurt_by = "burned to a crisp";
    }
    if (ps.burning_ms <= 0) ps.burn_tick_ms = 0;
  }
}

// An enemy touching a living player hurts them and knocks them away, then
// waits out its own cooldown.
void Game::enemyAttacks() {
  if (!rules().enemies_target) return;
  for (Client &client : clients) {
    PlayerState *ps = playerFor(client);
    if (!ps || ps->vitals.dead()) continue;
    glm::vec3 p_lo = ps->position - glm::vec3(kPlayerHalfWidth, 0.0f, kPlayerHalfWidth);
    glm::vec3 p_hi = ps->position + glm::vec3(kPlayerHalfWidth, ps->height(), kPlayerHalfWidth);
    // On a mount, whatever reaches the mount reaches its rider.
    const Entity *mount = ps->riding ? entities_.find(ps->riding->boat) : nullptr;
    const bool mounted = mount && isMount(mount->kind);
    if (mounted) {
      const glm::vec3 half(mount->body.half_width, 0.0f, mount->body.half_width);
      p_lo = glm::min(p_lo, mount->body.position - half);
      p_hi = glm::max(p_hi, mount->body.position + half + glm::vec3(0.0f, mount->body.height, 0.0f));
    }

    // Thorns prick back, for as long as the chestplate has points left.
    const ItemStack &chest =
        ps->inventory.slot(kArmorSlot0 + static_cast<int>(ArmorPiece::Chestplate));
    const bool thorns = chest.enchant == Enchant::Thorns && chest.wear < armorPoints(chest.id);
    std::vector<EntityId> pricked_to_death; // not while going through them

    for (auto &[id, e] : entities_.all()) {
      if (e.health <= 0) continue;
      // Enemies hurt on contact; aggressive animals only while on the attack.
      const bool fights = isEnemy(e.kind) || (isAggressive(e.kind) && e.attacking && e.calm_ms == 0);
      if (!fights || e.attack_cooldown_ms > 0) continue;
      glm::vec3 half(e.body.half_width, 0.0f, e.body.half_width);
      glm::vec3 e_lo = e.body.position - half;
      glm::vec3 e_hi = e.body.position + half + glm::vec3(0.0f, e.body.height, 0.0f);
      if (boxGap(p_lo, p_hi, e_lo, e_hi) > kEnemyContactRange) continue;

      const EntityTypeDef &def = entityType(e.kind);
      if (def.swims && ps->riding && !mounted) continue; // safe in a boat
      const glm::vec3 head = ps->position + glm::vec3(0.0f, ps->height(), 0.0f);
      const Roll roll = blowRoll(dice_.d20());
      if (roll == Roll::Miss) { // a swing and a miss: it still has to wind up again
        combatText(CombatWord::Missed, head, ps->id);
        e.attack_cooldown_ms = kEnemyAttackCooldownMs;
        continue;
      }
      const int damage = def.enemy ? def.enemy->damage : def.aggressive->damage;
      // Scaled after the difficulty, so its rounding is as it always was.
      int blow = creatureDamage(scaledDamage(damage, g_settings.difficulty) * Vitals::kHpScale,
                                e.level);
      if (roll == Roll::Crit) {
        blow = blow * kBlowCritPercent / 100;
        combatText(CombatWord::Ouch, head, ps->id);
      }
      if (thorns) {
        e.health -= kThornsDamage;
        e.last_hit_by = ps->id;
        e.last_hit_age_ms = e.age_ms;
        e.hurt_ms = kHurtFlashMs;
        if (e.health <= 0) pricked_to_death.push_back(id);
      }
      hurt(*ps, blow, Harm::Armored); // may move the inventory: `chest` is done with
      ps->hurt_by = def.enemy ? "was beaten by a " + std::string(def.name)
                              : "was " + std::string(def.aggressive->verb) + " by a " +
                                    std::string(def.name);
      e.attack_cooldown_ms = kEnemyAttackCooldownMs;

      glm::vec2 away(ps->position.x - e.body.position.x, ps->position.z - e.body.position.z);
      if (glm::length(away) < 1e-3f) {
        float yaw = glm::radians(e.yaw); // straight ahead of the enemy
        away = {std::sin(yaw), -std::cos(yaw)};
      }
      away = glm::normalize(away) * kEnemyKnockback;
      client.link->deliver(KnockedBack{{away.x, kEnemyKnockUp, away.y}});
      broadcast(SoundCue{Cue::Hurt, ps->position + glm::vec3(0.0f, ps->height() / 2, 0.0f)});
      if (ps->vitals.dead()) break;
    }
    for (EntityId id : pricked_to_death) killEntity(id);
  }
}

// ─── TNT ───────────────────────────────────────────────────────────────

bool Game::lightTnt(glm::ivec3 pos, int fuse_ms) {
  auto id = entities_.spawn(EntityKind::LitTnt, glm::vec3(pos) + glm::vec3(0.5f, 0.0f, 0.5f));
  if (!id) return false;
  Entity *e = entities_.find(*id);
  e->fuse_ms = fuse_ms;
  // A little hop as it's lit, as in Bedrock, a touch to one side.
  const float a = std::uniform_real_distribution<float>(0.0f, 6.2831853f)(rng_);
  e->body.velocity = {std::cos(a) * kTntNudge, kTntHop, std::sin(a) * kTntNudge};
  clearBlock(pos);
  popDoorAbove(pos);
  popBedAbove(pos);
  popCropAbove(pos);
  popUnsupported(pos);
  broadcast(SoundCue{Cue::TntFuse, glm::vec3(pos) + 0.5f});
  return true;
}

void Game::tickTnt() {
  std::vector<EntityId> burnt;
  for (auto &[id, e] : entities_.all()) {
    if (e.kind != EntityKind::LitTnt) continue;
    e.fuse_ms -= kTickMs;
    if (e.fuse_ms <= 0) burnt.push_back(id);
  }
  for (EntityId id : burnt) {
    const Entity &e = *entities_.find(id);
    const glm::vec3 centre = e.body.position + glm::vec3(0.0f, e.body.height / 2, 0.0f);
    blasts_.push_back({centre, isWater(world_.getBlockAt(centre))});
    entities_.remove(id);
  }
  for (int n = 0; n < kMaxBlastsPerTick && !blasts_.empty(); ++n) {
    const Blast blast = blasts_.front();
    blasts_.pop_front();
    explode(blast);
  }
}

void Game::explode(const Blast &blast) {
  const glm::vec3 centre = blast.centre;
  broadcast(Exploded{centre});
  std::uniform_real_distribution<float> roll(0.0f, 1.0f);

  // ── The crater ── (none in water). Each block within the radius breaks,
  // and past it, out to the edge, fewer and fewer: a rough ball.
  std::vector<glm::ivec3> cleared;
  std::vector<glm::ivec3> fuses; // TNT caught in it, lit
  std::map<ItemId, int> drops;
  const bool drop = rules().block_drops;
  auto addDrop = [&](ItemStack s) {
    if (!s.empty()) drops[s.id] += s.count;
  };
  if (!blast.in_water) {
    std::set<glm::ivec3, BlockLess> taken;
    const int reach = static_cast<int>(std::ceil(kBlastEdge));
    const glm::ivec3 c(glm::floor(centre));
    auto at = [&](glm::ivec3 p) { return world_.getBlockAt(glm::vec3(p) + 0.5f); };
    for (int dy = -reach; dy <= reach; ++dy)
      for (int dz = -reach; dz <= reach; ++dz)
        for (int dx = -reach; dx <= reach; ++dx) {
          const glm::ivec3 p = c + glm::ivec3(dx, dy, dz);
          if (p.y < 0 || p.y >= kChunkHeight || !chunkLoaded(world_, p)) continue;
          const float d = glm::distance(glm::vec3(p) + 0.5f, centre);
          if (d > kBlastEdge) continue;
          if (d > kBlastRadius && roll(rng_) > (kBlastEdge - d) / (kBlastEdge - kBlastRadius))
            continue;
          BlockType b = at(p);
          // Air, water, bedrock and the treasure chest hold.
          if (!toughness(b).breakable || taken.count(p)) continue;
          if (b == BlockType::TNT) {
            fuses.push_back(p);
            continue;
          }
          taken.insert(p);
          cleared.push_back(p);
          // A door or a bed goes as a whole and drops one, as when it's broken.
          if (isDoor(b) || isBed(b)) {
            const glm::ivec3 other = isDoor(b) ? p + glm::ivec3(0, doorTop(b) ? -1 : 1, 0)
                                               : bedOther(p, b);
            const BlockType ob = at(other);
            if ((isDoor(b) && isDoor(ob)) || (isBed(b) && isBed(ob))) {
              if (!taken.insert(other).second) continue; // its other half dropped it
              cleared.push_back(other);
            }
            b = isDoor(b) ? doorBlock(false, doorFacing(b), false)
                          : bedBlock(bedColour(b), false, bedFacing(b));
          }
          if (!drop) continue;
          if (isCrop(b)) {
            for (const ItemStack &got : harvest(b, rng_)) addDrop(got);
          } else if (auto d_item = dropOf(b)) {
            addDrop({*d_item, 1}); // no pickaxe needed: the blast digs it
          }
        }
  }
  if (!cleared.empty()) {
    std::vector<BlockEdit> edits;
    edits.reserve(cleared.size());
    for (glm::ivec3 p : cleared) edits.push_back({p, BlockType::AIR});
    world_.setBlocks(edits);
    broadcast(BlocksChanged{std::move(edits)});
    for (glm::ivec3 p : cleared) {
      crops_.erase(p);
      soil_.erase(p);
      spillFurnace(p);
      spillChest(p);
      // Water round the crater flows in, as into any emptied cell.
      if (water_queued_.insert(p).second) water_queue_.push_back(p);
    }
    // What the crater held up pops off (a torch on its rim, a plant above).
    for (glm::ivec3 p : cleared) {
      popDoorAbove(p);
      popBedAbove(p);
      popCropAbove(p);
      popUnsupported(p);
    }
  }

  // ── Hurting and shoving ── more the closer, nothing past the reach.
  auto push = [&](glm::vec3 middle) -> std::optional<std::pair<float, glm::vec3>> {
    const float d = glm::distance(middle, centre);
    if (d >= kBlastReach) return std::nullopt;
    const float f = 1.0f - d / kBlastReach;
    const glm::vec3 away = d > 1e-3f ? (middle - centre) / d : glm::vec3(0, 1, 0);
    return std::pair{f, away * (kBlastShove * f) + glm::vec3(0.0f, kBlastLift * f, 0.0f)};
  };
  for (Client &client : clients) {
    PlayerState *ps = playerFor(client);
    if (!ps || ps->vitals.dead()) continue;
    auto hit = push(ps->position + glm::vec3(0.0f, ps->height() / 2, 0.0f));
    if (!hit) continue;
    if (rules().damage) {
      const int damage =
          static_cast<int>(std::lround(kBlastDamage * Vitals::kHpScale * hit->first));
      if (damage > 0) {
        hurt(*ps, damage, Harm::Armored);
        ps->hurt_by = "was blown up by TNT";
      }
    }
    if (!ps->riding) client.link->deliver(KnockedBack{hit->second});
  }
  std::vector<EntityId> dead;
  for (auto &[id, e] : entities_.all()) {
    if (e.kind == EntityKind::Bobber || isVehicle(e.kind)) continue; // the Game moves them
    auto hit = push(e.body.position + glm::vec3(0.0f, e.body.height / 2, 0.0f));
    if (!hit) continue;
    e.body.velocity += hit->second;
    e.body.on_ground = false;
    e.shoved_ms = kShovedMs;
    // Only what can be hit is hurt, and not an animal: only a hunter's hits
    // hurt those. Animals and pets are just thrown.
    const int damage = static_cast<int>(std::lround(kBlastDamage * hit->first));
    if (entityType(e.kind).max_health > 0 && !isAnimal(e.kind) && damage > 0) {
      e.health -= damage;
      e.hurt_ms = kHurtFlashMs;
      if (e.health <= 0) dead.push_back(id);
    }
  }
  for (EntityId id : dead) killEntity(id);

  // ── The drops ── fly out of the crater, a stack of each kind.
  std::uniform_real_distribution<float> side(-3.0f, 3.0f), up(3.0f, 6.0f);
  for (const auto &[item, total] : drops)
    for (int left = total; left > 0;) {
      const int n = std::min<int>(left, itemDef(item).max_stack);
      dropItem({item, static_cast<uint16_t>(n)}, centre, {side(rng_), up(rng_), side(rng_)},
               kBreakDropDelayMs);
      left -= n;
    }

  // ── TNT caught in it ── goes off a moment later.
  std::uniform_int_distribution<int> fuse(kChainFuseMinMs / kTickMs, kChainFuseMaxMs / kTickMs);
  for (glm::ivec3 p : fuses) lightTnt(p, fuse(rng_) * kTickMs);
}

// ─── Boats ─────────────────────────────────────────────────────────────

namespace {

// A boat's box at `pos`.
std::pair<glm::vec3, glm::vec3> boatBox(glm::vec3 pos) {
  const EntityTypeDef &def = entityType(EntityKind::Boat);
  const glm::vec3 half(def.half_width, 0.0f, def.half_width);
  return {pos - half, pos + half + glm::vec3(0.0f, def.height, 0.0f)};
}

bool boxesOverlap(std::pair<glm::vec3, glm::vec3> a, std::pair<glm::vec3, glm::vec3> b) {
  return a.first.x < b.second.x && a.second.x > b.first.x && a.first.y < b.second.y &&
         a.second.y > b.first.y && a.first.z < b.second.z && a.second.z > b.first.z;
}

} // namespace

void Game::placeBoat(Client &client, PlayerState &ps, glm::ivec3 pos) {
  auto at = [&](glm::ivec3 p) { return world_.getBlockAt(glm::vec3(p) + 0.5f); };
  if (!isWater(at(pos))) return reject(client, "boat: boats go on water");
  // Aimed at the water from below its top: it goes on the top.
  glm::ivec3 top = pos;
  while (top.y + 1 < kChunkHeight && isWater(at(top + glm::ivec3(0, 1, 0)))) ++top.y;
  const glm::vec3 spot{top.x + 0.5f, floatHeight(top.y + 1.0f), top.z + 0.5f};

  const EntityTypeDef &def = entityType(EntityKind::Boat);
  PhysicsBody body;
  body.half_width = def.half_width;
  body.height = def.height;
  if (body.collidesAt(&world_, spot)) return reject(client, "boat: no room");
  const auto box = boatBox(spot);
  for (const auto &[id, e] : entities_.all())
    if (e.kind == EntityKind::Boat && boxesOverlap(box, boatBox(e.body.position)))
      return reject(client, "boat: there's a boat there");
  for (const auto &[pid, other] : players) {
    const glm::vec3 half(kPlayerHalfWidth, 0.0f, kPlayerHalfWidth);
    const auto player = std::pair(other.position - half,
                                  other.position + half + glm::vec3(0.0f, other.height(), 0.0f));
    if (boxesOverlap(box, player)) return reject(client, "boat: a player is there");
  }

  auto id = entities_.spawn(EntityKind::Boat, spot);
  if (!id) return reject(client, "boat: entity cap reached");
  entities_.find(*id)->yaw = std::fmod(boatYawFor(ps.yaw) + 360.0f, 360.0f);
  broadcast(SoundCue{Cue::BoatPlace, spot});
  if (rules().consume_blocks) {
    ps.inventory.take(ps.selected_slot, 1);
    sendInventory(client, ps);
  }
}

void Game::pickUpBoat(Client &client, PlayerState &ps, EntityId id) {
  const Entity *boat = entities_.find(id);
  if (!inReachOf(ps, *boat)) return reject(client, "boat: out of reach");
  for (int seat = 0; seat < kBoatSeats; ++seat)
    if (riderIn(id, seat)) return reject(client, "boat: someone's in it");
  const glm::ivec3 cell = glm::floor(boat->body.position + glm::vec3(0.0f, 0.5f, 0.0f));
  entities_.remove(id);
  saved_seats.erase(id);
  giveOrDrop(ps, {ItemId::BOAT, 1}, cell);
  sendInventory(client, ps);
}

PlayerState *Game::riderIn(EntityId boat, int seat) {
  for (auto &[pid, ps] : players)
    if (ps.riding && ps.riding->boat == boat && ps.riding->seat == seat) return &ps;
  return nullptr;
}

bool Game::overlapsBoat(const glm::ivec3 &block) const {
  const auto cube = std::pair(glm::vec3(block), glm::vec3(block) + 1.0f);
  for (const auto &[id, e] : entities_.all())
    if (e.kind == EntityKind::Boat && boxesOverlap(cube, boatBox(e.body.position))) return true;
  return false;
}

bool Game::overlapsCreature(const glm::ivec3 &block) const {
  const auto cube = std::pair(glm::vec3(block), glm::vec3(block) + 1.0f);
  for (const auto &[id, e] : entities_.all()) {
    // Items and floats are walked through; boats have their own check.
    if (e.kind == EntityKind::DroppedItem || e.kind == EntityKind::Bobber ||
        e.kind == EntityKind::Boat)
      continue;
    const glm::vec3 half(e.body.half_width, 0.0f, e.body.half_width);
    const auto box = std::pair(e.body.position - half,
                               e.body.position + half + glm::vec3(0.0f, e.body.height, 0.0f));
    if (boxesOverlap(cube, box)) return true;
  }
  return false;
}

void Game::seatRiders(const Entity &boat) {
  for (auto &[pid, ps] : players)
    if (ps.riding && ps.riding->boat == boat.id)
      ps.position = riderSeat(boat.kind, boat.body.position, boat.yaw, ps.riding->seat);
}

void Game::apply(Client &client, const BoardBoat &cmd) {
  PlayerState *ps = playerFor(client);
  if (!ps) return;
  Entity *e = entities_.find(cmd.id);
  if (!e) return reject(client, "board: that isn't a boat");
  board(client, *ps, *e);
}

void Game::board(Client &client, PlayerState &player, Entity &mount) {
  PlayerState *ps = &player;
  const Entity *boat = &mount;
  if (ps->vitals.dead() || ps->sleeping_in) return;
  if (ps->riding) return reject(client, "board: already in a boat");
  const bool horse = isMount(boat->kind);
  if (horse && !boat->pet) return reject(client, "board: it isn't tame");
  if (!horse && boat->kind != EntityKind::Boat) return reject(client, "board: that isn't a boat");
  if (!inReachOf(*ps, *boat)) return reject(client, "board: out of reach");
  const int seats = horse ? entityType(boat->kind).mount->seats : kBoatSeats;
  // The first one in drives; the driver's seat is free again once they leave.
  int seat = 0;
  while (seat < seats && riderIn(boat->id, seat)) ++seat;
  if (seat == seats) return reject(client, horse ? "board: someone's riding it" : "board: the boat is full");

  ps->riding = PlayerState::Riding{boat->id, seat};
  if (!horse) recordDeed(*ps, Deed::Sailed);
  ps->breaking.reset();
  ps->crouch = false;
  ps->fall.reset();
  ps->position = riderSeat(boat->kind, boat->body.position, boat->yaw, seat);
  // Moves sent before they sat down are stale.
  ++ps->respawn;
  client.link->deliver(Riding{boat->id, static_cast<uint8_t>(seat), boat->body.position, boat->yaw,
                              boat->kind});
  client.link->deliver(Respawned{ps->position, ps->respawn});
}

void Game::apply(Client &client, const LeaveBoat &) {
  PlayerState *ps = playerFor(client);
  if (ps && ps->riding) unseat(client, *ps);
}

void Game::unseat(Client &client, PlayerState &ps) {
  const Entity *boat = entities_.find(ps.riding->boat);
  ps.riding.reset();
  ps.position = boat ? beside(*boat) : ps.position;
  ps.fall.reset();
  ++ps.respawn;
  client.link->deliver(Riding{});
  client.link->deliver(Respawned{ps.position, ps.respawn});
}

glm::vec3 Game::besideBoat(glm::vec3 boat, float yaw) const {
  auto blocks = [&](glm::ivec3 c) { return blocksMovement(world_.getBlockAt(glm::vec3(c) + 0.5f)); };
  auto liquid = [&](glm::ivec3 c) { return isLiquid(world_.getBlockAt(glm::vec3(c) + 0.5f)); };
  const glm::ivec3 up(0, 1, 0);
  const glm::vec3 ahead = boatForward(yaw), side(-ahead.z, 0.0f, ahead.x);
  const glm::vec3 around[] = {side * 1.2f,           -side * 1.2f,
                              ahead * 1.5f,          -ahead * 1.5f,
                              (side + ahead) * 1.1f, (side - ahead) * 1.1f,
                              (ahead - side) * 1.1f, (-side - ahead) * 1.1f};
  const int hull = static_cast<int>(std::floor(boat.y + 0.05f)); // the row the hull sits in
  auto cellAt = [&](glm::vec3 offset, int y) {
    return glm::ivec3(std::floor(boat.x + offset.x), y, std::floor(boat.z + offset.z));
  };
  auto standOn = [](glm::ivec3 c, float y) { return glm::vec3(c.x + 0.5f, y, c.z + 0.5f); };

  // Dry land beside it, or a block further off (pulled up near the shore):
  // at the waterline, or a step up.
  for (float reach : {1.0f, 2.0f})
    for (int dy : {1, 2})
      for (glm::vec3 o : around) {
        glm::ivec3 c = cellAt(o * reach, hull + dy);
        if (!blocks(c) && !blocks(c + up) && !liquid(c) && blocks(c - up) && !liquid(c - up))
          return standOn(c, static_cast<float>(c.y));
      }
  // Else the water beside it, head above the surface.
  for (glm::vec3 o : around) {
    glm::ivec3 c = cellAt(o, hull);
    if (liquid(c) && !blocks(c + up) && !blocks(c + up + up))
      return standOn(c, hull + 0.4f);
  }
  // Hemmed in: straight up, to the first gap a player fits.
  for (int y = hull + 1; y + 1 < kChunkHeight; ++y) {
    glm::ivec3 c = cellAt(glm::vec3(0.0f), y);
    if (!blocks(c) && !blocks(c + up)) return standOn(c, static_cast<float>(y));
  }
  return boat + glm::vec3(0.0f, 1.0f, 0.0f);
}

glm::vec3 Game::standingPosition(const PlayerState &ps) const {
  if (!ps.riding) return ps.position;
  const Entity *boat = entities_.find(ps.riding->boat);
  return boat ? beside(*boat) : ps.position;
}

glm::vec3 Game::beside(const Entity &mount) const {
  return isMount(mount.kind) ? besideHorse(mount.body.position, mount.yaw)
                             : besideBoat(mount.body.position, mount.yaw);
}

// Where a rider gets off a horse: the ground at its side (either side, then
// front or back), a step up or down; else where it stands (creatures don't
// push players about).
glm::vec3 Game::besideHorse(glm::vec3 horse, float yaw) const {
  auto blocks = [&](glm::ivec3 c) { return blocksMovement(world_.getBlockAt(glm::vec3(c) + 0.5f)); };
  auto liquid = [&](glm::ivec3 c) { return isLiquid(world_.getBlockAt(glm::vec3(c) + 0.5f)); };
  const glm::ivec3 up(0, 1, 0);
  const glm::vec3 ahead = boatForward(yaw), side(-ahead.z, 0.0f, ahead.x);
  const int feet = static_cast<int>(std::floor(horse.y + 0.05f));
  for (glm::vec3 o : {side * 1.1f, -side * 1.1f, ahead * 1.6f, -ahead * 1.6f})
    for (int dy : {0, 1, -1}) {
      const glm::ivec3 c(std::floor(horse.x + o.x), feet + dy, std::floor(horse.z + o.z));
      if (!blocks(c) && !blocks(c + up) && !liquid(c) && blocks(c - up))
        return {c.x + 0.5f, static_cast<float>(c.y), c.z + 0.5f};
    }
  return horse;
}

void Game::tickBoats() {
  for (Client &client : clients) {
    PlayerState *ps = playerFor(client);
    if (!ps || !ps->riding) continue;
    if (ps->vitals.dead()) { // they respawn on foot
      ps->riding.reset();
      client.link->deliver(Riding{});
      continue;
    }
    const Entity *boat = entities_.find(ps->riding->boat);
    if (!boat) {
      ps->riding.reset();
      client.link->deliver(Riding{});
      continue;
    }
    ps->position = riderSeat(boat->kind, boat->body.position, boat->yaw, ps->riding->seat);
  }
}

void Game::retakeSeat(Client &client, PlayerState &ps, bool saved_host) {
  using Rider = WorldSave::BoatRecord::Rider;
  for (auto it = saved_seats.begin(); it != saved_seats.end(); ++it)
    for (int seat = 0; seat < kBoatSeats; ++seat) {
      WorldSave::BoatRecord::Seat &s = it->second[seat];
      bool mine = (s.rider == Rider::Host && saved_host) ||
                  (s.rider == Rider::Guest && client.role == Role::Guest && s.name == ps.name);
      if (!mine) continue;
      s = {};
      const EntityId id = it->first;
      if (it->second == SavedSeats{}) saved_seats.erase(it);
      // Gone, or someone else sat down: they stay where they were saved,
      // beside it.
      const Entity *boat = entities_.find(id);
      if (!boat || riderIn(id, seat)) return;
      ps.riding = PlayerState::Riding{id, seat};
      ps.position = seatPosition(boat->body.position, boat->yaw, seat);
      ++ps.respawn;
      client.link->deliver(Riding{id, static_cast<uint8_t>(seat), boat->body.position, boat->yaw});
      client.link->deliver(Respawned{ps.position, ps.respawn});
      return;
    }
}
