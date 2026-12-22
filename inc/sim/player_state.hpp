#pragma once

#include "core/constants.hpp"
#include "entity/boat.hpp"
#include "inventory/inventory.hpp"
#include "item/recipes.hpp"
#include "journal/journal.hpp"
#include "vitals/vitals.hpp"
#include "sim/chat.hpp"
#include "sim/protocol.hpp"
#include <glm/glm.hpp>
#include <optional>

// The Game's authoritative record of one connected player. The client-side
// Player (physics, camera) reports into this via MovePlayer.
struct PlayerState {
  PlayerId id = 0;
  std::string name;
  PlayerLook look;         // from the player, each game; not saved
  uint32_t respawn = 0;    // bumped on every respawn; see MovePlayer::respawn
  glm::vec3 position{0.0f}; // feet
  float yaw = -90.0f;
  float pitch = 0.0f;
  int selected_slot = 0;
  bool fly = false;
  bool crouch = false;
  Inventory inventory;
  SeenItems seen;          // every item they've ever had: unlocks recipes
  uint32_t xp = 0;         // toward their level (progress/progress.hpp)
  uint32_t coins = 0;      // their wallet (progress/coins.hpp)
  uint8_t feats = 0;       // picks (progress/feats.hpp)
  uint8_t zones_found = 0; // a bit for each zone they've reached
  int zone = -1;           // where they are (progress/creature_level.hpp)
  uint32_t xp_tenths = 0;  // of a point, left over from catching up
  SeenItems crafted;       // what they've made before
  SeenItems seen_sent;     // the part of `seen` their client has been told
  JournalProgress journal;                    // deeds, creatures met, stamps
  std::optional<JournalProgress> journal_sent; // last JournalState sent to the owner
  // What the journal last took note of: finds since are "new". Unset until
  // the first journal check after joining, so old finds aren't announced.
  struct JournalNoted { SeenItems seen; JournalProgress progress; };
  std::optional<JournalNoted> journal_noted;
  std::optional<glm::ivec3> open_container; // the furnace they're looking in
  struct Breaking { glm::ivec3 pos{0}; uint64_t since_ms = 0; };
  std::optional<Breaking> breaking;         // from StartBreak (survival)
  // A line out: its bobber, when the next bite comes (0 until the bobber is
  // in water), and when the current bite's window closes (0: no bite).
  struct Fishing { EntityId bobber = 0; uint64_t bite_at_ms = 0; uint64_t window_end_ms = 0; };
  std::optional<Fishing> fishing;
  // The foot of the bed they respawn at, and of the bed they're lying in.
  std::optional<glm::ivec3> bed;
  std::optional<glm::ivec3> sleeping_in;
  int sleep_ms = 0;        // time in bed, toward skipping the night
  int sleep_health = 0;    // health when last checked in bed: losing any wakes them
  std::optional<SleepState> sleep_sent; // last SleepState sent to the owner
  std::vector<Pin> pins;   // their map pins (see TogglePin)
  // The boat they're sitting in, and which seat (0 drives). Their position
  // is the seat's, kept there by the Game.
  struct Riding { EntityId boat = 0; int seat = 0; };
  std::optional<Riding> riding;
  std::optional<Waypoints> waypoints_sent; // last Waypoints sent to the owner
  bool map_players_sent = false; // the last MapPlayers listed someone
  bool in_danger = false; // as last sent (EntitySnapshot::in_danger)

  Vitals vitals;
  FallTracker fall;
  Activity activity;       // from the latest MovePlayer
  int dead_ms = 0;         // time spent dead, toward respawn
  int attack_cooldown_ms = 0;
  std::optional<uint64_t> drawing_since_ms; // pulling a bow back since (Game::nowMs)
  uint8_t swings = 0;      // counted for everyone who can see them (PlayerView::swings)
  int prick_cooldown_ms = 0; // until a cactus can prick them again
  int burning_ms = 0;        // alight from lava: time left
  int burn_tick_ms = 0;      // toward the next point of burn damage
  std::optional<VitalsChanged> vitals_sent; // last snapshot sent to the owner
  // For the death line in chat: what last hurt them ("fell too far",
  // "was beaten by a Zombie"), and whether this death has been told.
  std::string hurt_by;
  bool death_told = false;
  ChatLimiter chat_limit;

  float height() const {
    return riding ? kSeatedHeight : crouch ? kPlayerCrouchHeight : kPlayerHeight;
  }
  glm::vec3 eyePosition() const {
    float eye = riding ? kSeatedEyeHeight : crouch ? kPlayerCrouchEyeHeight : kPlayerEyeHeight;
    return position + glm::vec3(0.0f, eye, 0.0f);
  }
};
