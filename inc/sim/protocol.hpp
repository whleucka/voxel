#pragma once

#include "progress/progress.hpp"
#include "world/worldgen_version.hpp"
#include "block/block_type.hpp"
#include "core/game_mode.hpp"
#include "entity/entity_type.hpp"
#include "entity/player_look.hpp"
#include "item/chest.hpp"
#include "inventory/inventory.hpp"
#include "world/block_edit.hpp"
#include "world/pin.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <variant>
#include <vector>

// Messages between a client (Engine) and the authoritative Game. Plain structs
// for now; the multiplayer module adds a wire format.

using PlayerId = uint32_t;
using EntityId = uint32_t;

// ─── Commands (client → sim) ───────────────────────────────────────────

// The first command on every link. An empty name becomes "Player<id>".
struct Join { std::string name; PlayerLook look = {}; };

// The player changed their character during the game.
struct SetLook { PlayerLook look; };
// Pick a feat (progress/feats.hpp), in place of the other of its pair.
struct ChooseFeat { uint8_t feat = 0; };

// Movement is client-authoritative: the client runs physics and reports where
// it ended up. Fine on a home LAN, and it keeps movement smooth.
struct MovePlayer {
  glm::vec3 position{0.0f};
  float yaw = -90.0f;
  float pitch = 0.0f;
  bool fly = false;
  bool crouch = false;
  // Physics state the Game needs for vitals (fall damage, stamina, breath).
  bool on_ground = false;
  bool sprinting = false;
  bool in_water = false;        // feet or eyes in water
  bool eyes_underwater = false;
  // The latest Respawned counter this client has seen. Moves sent before a
  // respawn arrive with the old one and are ignored.
  uint32_t respawn = 0;
  // Driving a boat (its id, 0 if not): where the client steered it to. A
  // rider's own position is ignored; they sit in their seat.
  EntityId boat = 0;
  glm::vec3 boat_position{0.0f};
  float boat_yaw = 0.0f;
};

struct BreakBlock { glm::ivec3 pos{0}; };
// Places the block item held in the selected hotbar slot; the Game decides
// what that is, not the client. `against` is the step from `pos` to the
// block clicked on, which a torch hangs from (down: the floor).
struct PlaceBlock {
  glm::ivec3 pos{0};
  glm::ivec3 against{0, -1, 0};
  // A side was clicked in its upper half: a slab goes in the top of its cell.
  bool upper = false;
};
struct SelectSlot { int slot = 0; };
struct Save {};
struct SetTimeOfDay { float seconds = 0.0f; }; // debug panel
struct GiveItem { ItemId id = ItemId::NONE; uint16_t count = 0; Enchant enchant = Enchant::None; }; // debug panel
// Right-click on an entity: feed an animal the (held) block it eats.
struct InteractEntity { EntityId id = 0; };
// Eat one of the held food item.
struct EatItem {};
// Debug panel: put an entity a few blocks in front of the player.
struct SpawnDebugEntity { EntityKind kind = EntityKind::TestCreature; };
// Hit an entity the client is aiming at. The Game checks reach and cooldown.
struct AttackEntity { EntityId id = 0; };
// Throw the held item (one, or the whole stack) forward from the eyes.
struct DropItem { bool whole_stack = false; };
// Move count items (0 = the whole stack) between inventory slots; see
// Inventory::move for the merge/swap rules.
// Slots are inventory slots, or these for the container the mover has open.
constexpr int kContainerSlot0 = 1000;
constexpr int kFurnaceInput = kContainerSlot0, kFurnaceFuel = kContainerSlot0 + 1,
              kFurnaceOutput = kContainerSlot0 + 2;
// A chest's slots are kContainerSlot0 + 0 .. kChestSlots - 1.
struct MoveItems { int from = 0; int to = 0; uint16_t count = 0; };

// Survival: the left button went down on a block (or the aim moved to a new
// one). The BreakBlock that follows is checked against the time since.
struct StartBreak { glm::ivec3 pos{0}; };
// The button came up, or the aim left the block: they've stopped digging.
struct StopBreak {};

// Archery. DrawBow starts pulling the held bow back (the Game times it, so the
// strength can't be claimed); FireBow lets go, and the arrow flies the way the
// player is looking (or, with `loose` off, just lets the bow down). Changing
// slots, or anything but a bow in hand, cancels too.
struct DrawBow {};
struct FireBow { bool loose = true; }; // false: let it down without shooting

// Look inside a furnace or chest (in reach) until CloseContainer or walking
// away. On a treasure chest it unlocks it, using up the held Treasure Key.
struct OpenContainer { glm::ivec3 pos{0}; };
struct CloseContainer {};

// Make a recipe (its index in recipes()) once, or as many times as fit.
// The Game checks it's discovered, the ingredients, room for the result,
// and a Crafting Table in reach when the recipe needs one.
struct Craft { uint16_t recipe = 0; bool all = false; };

// Put `enchant` on what's in inventory (or worn) slot `slot`, at an Enchanting
// Table in reach. The Game checks it fits, is discovered and can be paid for;
// creative pays nothing.
struct EnchantItem { int slot = 0; Enchant enchant = Enchant::None; };

// With a fishing rod held: throw the bobber along `dir` (the aim), replacing
// any line already out. ReelIn brings it back, with a catch if it was biting.
struct CastLine { glm::vec3 dir{0.0f, 0.0f, -1.0f}; };
struct ReelIn {};
// Opens or closes the door at `pos` (either half). The Game swings both.
struct UseDoor { glm::ivec3 pos{0}; };
// Right-click on a bed (either half): it becomes the player's respawn point,
// and at night they lie down in it if they can. LeaveBed gets them up.
struct UseBed { glm::ivec3 pos{0}; };
struct LeaveBed {};
// Right-click on the block at `pos` with a farming tool in hand: a hoe tills
// it, seeds plant on it, and the watering can fills from water or splashes
// the soil round it. An empty bucket scoops up the still water at `pos`; a full
// one pours its water into that cell.
struct UseItemOn { glm::ivec3 pos{0}; };
// Say something to everyone. The Game cleans and rate-limits it.
struct Chat { std::string text; };
// Drop a pin where the player stands, or pick up their own pin close by.
struct TogglePin {};
// Get into a boat in reach: the driver's seat if it's free, else the
// passenger's; or onto a tamed horse. LeaveBoat gets out (or off), beside it.
struct BoardBoat { EntityId id = 0; };
struct LeaveBoat {};

// Buy a lot from a villager in reach, or sell them one: `offer` is its place
// in shopOffers() for them.
struct Trade {
  EntityId villager = 0;
  uint8_t offer = 0;
  bool buying = true;
};

// Swap items with a trader in reach: `swap` is its place in swapOffers().
struct Barter {
  EntityId villager = 0;
  uint8_t swap = 0;
};

using Command = std::variant<Join, MovePlayer, BreakBlock, PlaceBlock,
                             SelectSlot, Save, SetTimeOfDay, GiveItem,
                             MoveItems, DropItem, AttackEntity,
                             SpawnDebugEntity, InteractEntity, EatItem, Craft,
                             OpenContainer, CloseContainer, StartBreak,
                             CastLine, ReelIn, UseDoor, UseBed, LeaveBed, UseItemOn,
                             Chat, TogglePin, BoardBoat, LeaveBoat, SetLook, ChooseFeat,
                             StopBreak, DrawBow, FireBow, Trade, Barter, EnchantItem>;

// ─── Events (sim → client) ─────────────────────────────────────────────

struct Joined {
  PlayerId id = 0;
  glm::vec3 position{0.0f};
  float yaw = -90.0f;
  float pitch = 0.0f;
  int slot = 0;
  bool fly = false;
  GameMode mode = GameMode::Survival; // the world's
};

// Sent to a guest before Joined: everything needed to build its own copy of
// the host's world (terrain comes from the seed; edits are replayed on top).
struct Welcome {
  uint32_t seed = 0;
  glm::vec2 noise_offset{0.0f};
  float time_of_day = 0.0f; // seconds
  float time_scale = 1.0f;
  std::vector<BlockEdit> edits;
  uint8_t worldgen = worldgen::kOriginal; // the host world's generator
};

// Whether the owner is in bed (the foot of it), and how many of the living
// players are, sent whenever any of it changes.
struct SleepState {
  bool in_bed = false;
  glm::ivec3 bed{0};
  uint8_t sleepers = 0;
  uint8_t living = 0;
  bool operator==(const SleepState &) const = default;
};

// Something the owner should read on the HUD ("This bed is taken").
struct Notice { std::string text; };

// A chat line for everyone. `minute` is the host's clock (minutes since
// midnight); `from` 0 is game news ("Sam joined the game"). `history`
// marks the backlog sent on joining: listed, but not popped up on screen.
struct ChatMessage {
  uint16_t minute = 0;
  PlayerId from = 0;
  std::string name;
  std::string text;
  bool history = false;
  bool operator==(const ChatMessage &) const = default;
};

// A pin another player dropped: on everyone's map, but only `owner` can pick
// it up.
struct SharedPin {
  PlayerId owner = 0;
  Pin pin;
  bool operator==(const SharedPin &) const = default;
};

// What the owner's map marks: home (their bed, or the world spawn without
// one), their pins, and the other players' pins (by owner, then colour).
// Sent on joining and whenever any of it changes.
struct Waypoints {
  glm::ivec3 home{0};
  std::vector<Pin> pins;
  std::vector<SharedPin> others = {};
  bool operator==(const Waypoints &) const = default;
};

// Where each other living player is, at any distance, for the map: once a
// second. (Those in view range come every tick in the EntitySnapshot.)
struct MapPlayer {
  PlayerId id = 0;
  std::string name;
  glm::vec3 position{0.0f}; // feet
  float yaw = -90.0f;       // camera convention (degrees)
  PlayerLook look = {};
  bool operator==(const MapPlayer &) const = default;
};
struct MapPlayers { std::vector<MapPlayer> players; };

// The owner got into a boat or onto a horse (`boat`, of `kind`, in `seat`:
// 0 drives), or out or off (boat 0). A driver starts steering from
// `position` and `yaw`; it's sent again to put it back when the Game
// refuses a move.
struct Riding {
  EntityId boat = 0;
  uint8_t seat = 0;
  glm::vec3 position{0.0f};
  float yaw = 0.0f;
  EntityKind kind = EntityKind::Boat;
};

// The host's clock, once a second, so every guest's sky matches.
struct TimeSync { float time_of_day = 0.0f; float time_scale = 1.0f; };

struct BlockChanged { glm::ivec3 pos{0}; BlockType type = BlockType::AIR; };
// Many blocks at once (an explosion's crater), applied as one batch.
struct BlocksChanged { std::vector<BlockEdit> edits; };
// Something blew up here: the client plays the boom, the puff and the shake.
struct Exploded { glm::vec3 position{0.0f}; };
// Another player joined or left (never sent about yourself).
struct PlayerJoined { PlayerId id = 0; std::string name; };
struct PlayerLeft { PlayerId id = 0; };
struct CommandRejected { std::string reason; };
// The link to the host is gone: the host quit (it sends this first) or the
// connection failed (the guest's NetConnection reports it). Back to the menu.
struct Disconnected { std::string reason; };

// The Join was refused (name in use, game full); the link is then closed.
struct JoinRefused { std::string reason; };

// The owner's full inventory, sent after joining and after every change.
// 40 slots is small enough that a snapshot beats tracking deltas.
struct InventoryContents {
  Inventory::Slots slots{};
  Inventory::ArmorSlots armor{};
};

// The owner's vitals, sent after joining and whenever a shown value changes.
struct VitalsChanged {
  int health = 0;
  int stamina = 0;
  int breath = 0;
  bool can_sprint = true;
  bool dead = false;
  int fed_s = 0;              // well-fed time left, whole seconds rounded up
  bool regen_blocked = false; // hurt, unfed, and food is needed to heal
  int max_health = 0;         // by level
  int max_stamina = 0;
  bool operator==(const VitalsChanged &) const = default;
};

// The Game moved this player (respawn); the client must jump there and stop.
struct Respawned { glm::vec3 position{0.0f}; uint32_t respawn = 0; };

// An enemy hit this player: the client adds this to its velocity (movement is
// client-side, so the Game can't push the player itself).
struct KnockedBack { glm::vec3 velocity{0.0f}; };

// What a client needs to draw one entity.
struct EntityView {
  EntityId id = 0;
  EntityKind kind = EntityKind::TestCreature;
  glm::vec3 position{0.0f}; // feet
  float yaw = 0.0f;
  ItemId item = ItemId::NONE; // dropped items: what to draw
  bool hurt = false;          // flash red
  bool happy = false;         // fed animal: show a heart
  bool burning = false;       // set alight: glow orange
  PlayerId owner = 0;         // bobbers: who's fishing (draws the line)
  bool biting = false;        // bobbers: dipped under
  bool moving = false;        // set client-side by the interpolator
  uint8_t collar = 0;         // pets: 1..8 a collar colour (0: a stray, none)
  bool sitting = false;       // pets: sitting, or waiting for their owner
  bool flash = false;         // lit TNT: blinking white
  uint8_t level = 0;          // creatures
  uint16_t health = 0;        // what's left, of max_health
  uint16_t max_health = 0;    // 0: nothing that can be hurt
  bool elite = false;         // a named one (progress/creature_level.hpp)
  float pitch = 0.0f;         // arrows: nose up positive (degrees)
  uint32_t variant = 0;       // villagers: who they are (npc/villager.hpp)
  bool chilled = false;       // slowed by Frost: tint it icy
  Enchant enchant = Enchant::None; // on a dropped item, or an arrow in flight
};

// Another living player, as a client draws them.
struct PlayerView {
  PlayerId id = 0;
  std::string name;
  glm::vec3 position{0.0f}; // feet
  float yaw = -90.0f;       // camera convention (degrees)
  float pitch = 0.0f;
  bool crouch = false;
  bool sleeping = false;    // lying on a bed, head along `yaw`
  bool moving = false;      // set client-side by the interpolator
  EntityId riding = 0;      // sitting in this boat (0: on foot)
  uint8_t seat = 0;
  PlayerLook look = {};
  ArmorLook armor = {};     // what they're wearing
  uint8_t level = 0;        // for their name tag
  ItemId held = ItemId::NONE; // what's in their hand (the selected slot)
  // Goes up by one (and wraps) each time they swing: hit, dig, build or use.
  // A change is a swing, however many arrive between two snapshots.
  uint8_t swings = 0;
  bool digging = false; // working on a block now: they keep swinging
  uint8_t draw = 0;     // a bow pulled back: 0 not drawing, else 1..255 (item/bow.hpp)
  Enchant held_enchant = Enchant::None; // on what's in their hand
};

// Every entity and other player within range of this player, sent every tick.
// One that isn't listed is gone (or out of range). Never includes yourself.
struct EntitySnapshot {
  uint32_t tick = 0;
  std::vector<EntityView> entities;
  std::vector<PlayerView> players = {};
  bool in_danger = false; // something close is after this player: danger music
};

// Items the owner has now had for the first time (all of them, on joining):
// they unlock recipes. The client keeps the running set.
struct KnownItems { std::vector<ItemId> ids; };

// The owner's tool wore out and is gone.
struct ToolBroke { ItemId item = ItemId::NONE; };

// The owner reeled something in (it's in their inventory, or at their feet).
struct Caught { ItemId item = ItemId::NONE; };

// The owner's journal: deeds done, creature kinds met (by EntityKind value)
// and chain stamps, as bits. Sent on joining and whenever any changes; the
// item side of the journal comes from KnownItems.
struct JournalState {
  uint16_t deeds = 0;
  uint32_t met = 0;
  uint16_t stamps = 0;
  bool operator==(const JournalState &) const = default;
};

// The open furnace, to everyone looking in: when they open it, when its
// slots change, and a few times a second while it burns. `open` false: it's
// closed for them (out of reach, or the furnace is gone).
enum class ContainerKind : uint8_t { Furnace, Chest };
struct ContainerView {
  glm::ivec3 pos{0};
  bool open = true;
  ContainerKind kind = ContainerKind::Furnace;
  std::vector<ItemStack> slots; // a chest's kChestSlots
  ItemStack input, fuel, output; // a furnace's
  uint8_t burn = 0; // fuel left in the current burn, 0-255
  uint8_t cook = 0; // progress on the item cooking, 0-255
};

// A sound for everyone near `position` to hear. The client picks which
// recording plays, so a cue only says what happened.
// Most go to everyone (each hears what's near); Pickup, PickupShiny and
// Craft go only to the player who did it.
enum class Cue : uint8_t { DoorOpen, DoorClose, GateOpen, GateClose, BlockBreak, BlockPlace,
                           BoatPlace, ChestOpen, ChestClose, TntFuse,
                           Punch, Slash, KnockOut, Hurt, Drop, Eat, FurnaceOpen, FurnaceClose,
                           ToolSnap, Pickup, PickupShiny, Craft,
                           Hiss,   // lava hardening, or something falling in
                           LevelUp,  // a player went up a level
                           XpGain,   // the owner's XP ticked up (client-made)
                           BowShot,  // an arrow loosed
                           ArrowStick, // an arrow stuck in a block
                           Enchanted,  // the owner enchanted something
                           Chill,      // Frost taking hold of a creature
                           Zap,        // Storm's lightning jumping to a monster
                           Splash };   // a bucket filled or poured out
inline constexpr Cue kLastCue = Cue::Splash;
struct SoundCue {
  Cue cue = Cue::DoorOpen;
  glm::vec3 position{0.0f};
  BlockType block = BlockType::AIR; // BlockBreak, BlockPlace: which block
  bool operator==(const SoundCue &) const = default;
};

// The owner's total XP: on joining (gained 0) and whenever it goes up, with
// what the latest was for.
struct ProgressState {
  uint32_t xp = 0;
  uint32_t gained = 0;
  XpSource source = XpSource::Mining;
  uint8_t feats = 0; // their picks, a bit each
};

// The owner's wallet: on joining (gained 0) and whenever coins come in.
struct CoinState {
  uint32_t coins = 0;
  uint32_t gained = 0;
};

// A word from a fight, floated over whoever it's about: a player's swing
// that missed or crit, a creature's blow that missed or crit, or armor that
// blocked a hit whole. `player` is the one hurt (0: a creature), so they see
// it on their own screen.
enum class CombatWord : uint8_t { Miss, Crit, Blocked, Missed, Ouch };
inline constexpr CombatWord kLastCombatWord = CombatWord::Ouch;
struct CombatText {
  CombatWord word = CombatWord::Miss;
  glm::vec3 position{0.0f};
  PlayerId player = 0;
  bool operator==(const CombatText &) const = default;
};

// Storm's lightning, jumping from what was hit to a monster nearby.
struct Lightning {
  glm::vec3 from{0.0f};
  glm::vec3 to{0.0f};
  bool operator==(const Lightning &) const = default;
};

using Event = std::variant<Joined, BlockChanged, PlayerJoined, PlayerLeft,
                           CommandRejected, InventoryContents, VitalsChanged,
                           Respawned, EntitySnapshot, KnockedBack, JoinRefused,
                           Welcome, TimeSync, Disconnected, KnownItems,
                           ContainerView, ToolBroke, Caught, SleepState, Notice,
                           ChatMessage, Waypoints, Riding, MapPlayers,
                           SoundCue, JournalState, BlocksChanged, Exploded,
                           ProgressState, CombatText, CoinState, Lightning>;
