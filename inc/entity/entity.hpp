#pragma once

#include "entity/brain.hpp"
#include "entity/entity_type.hpp"
#include "item/item_stack.hpp"
#include "physics/physics_body.hpp"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

using EntityId = uint32_t;

// Whose pet it is: the host, or a guest by name (names outlast PlayerIds).
struct PetOwner {
  bool host = true;
  std::string name; // guests only
  uint8_t collar = 1; // 1..kCollarColours
  bool sitting = false;
};

// Anything in the world that isn't a block or a player. Owned and simulated by
// the Game's EntityStore; clients only ever see snapshots.
struct Entity {
  EntityId id = 0;
  EntityKind kind = EntityKind::TestCreature;
  PhysicsBody body;
  float yaw = 0.0f;
  int health = 0;
  int max_health = 0; // what it appeared with, level and difficulty included
  uint8_t level = 0;  // by where it appeared (progress/creature_level.hpp)
  bool elite = false; // a rare named one
  int damage_carry = 99; // hundredths of a hit not yet taken off health
  int hurt_ms = 0;  // red flash time left
  int burning_ms = 0;   // set alight (a ruby sword): time left
  int burn_tick_ms = 0; // toward the next point of burn damage
  int chill_ms = 0;     // slowed by Frost: time left
  bool lucky = false;   // last hit with Lucky: it may drop more
  int age_ms = 0;
  int attack_cooldown_ms = 0; // enemies: until the next contact hit
  std::unique_ptr<Brain> brain;

  // Animals only
  int fed_cooldown_ms = 0;  // not hungry again until this runs out
  int happy_ms = 0;         // showing a heart
  int product_delay_ms = 0; // until the product pops out
  bool product_pending = false;
  int flee_ms = 0;          // hit: running from flee_from until this runs out
  int angry_ms = 0;         // aggressive ones, hit: they charge from further off
  int calm_ms = 0;          // aggressive ones, fed: they leave everyone be
  // Archers: aimed and ready to shoot at `aim_at`; the Game looses the arrow
  // once `reload_ms` is up.
  bool shooting = false;
  glm::vec3 aim_at{0.0f};
  int reload_ms = 0;
  bool attacking = false;   // aggressive ones: on the attack (contact hurts)
  glm::vec3 flee_from{0.0f};
  uint32_t hunting = 0;     // enemies and aggressive ones: the PlayerId they're after (Intent)

  uint32_t last_hit_by = 0; // the PlayerId to credit if it falls
  int last_hit_age_ms = 0;  // age_ms at that hit
  bool no_xp = false;       // spawned by the debug panel
  bool ridden = false; // horses: someone's on it, so only the Game moves it

  // Pets only
  int treats = 0;                   // strays: toward taming
  std::optional<PetOwner> pet;      // set once tamed
  std::optional<glm::vec3> follow;  // the owner's feet, set by the Game each tick

  // Villagers only
  uint32_t variant = 0;       // who they are (npc/villager.hpp)
  glm::vec3 home{0.0f};       // the doorstep they keep near
  int talk_ms = 0;            // someone's talking: stand and face `follow`

  // Fish only
  int stranded_ms = 0; // out of water this long; it vanishes at kStrandedMs

  // Bobbers only
  uint32_t owner = 0;  // the PlayerId fishing with it
  bool biting = false; // dipped under: reel in now

  // Arrows only (the shooter is `owner`, a PlayerId): pointing along its flight
  EntityKind shooter = EntityKind::Arrow; // an enemy's arrow: who shot it (`level` is theirs);
                                          // Arrow itself means a player's (`owner`)
  float pitch = 0.0f;    // degrees, nose up positive (yaw is `yaw`)
  bool stuck = false;    // in a block, going nowhere
  int stuck_ms = 0;
  int arrow_points = 0;  // hit points it carries, before the shooter's power
  Enchant arrow_enchant = Enchant::None; // the bow's

  // Lit TNT only: until it explodes
  int fuse_ms = 0;
  // Thrown by an explosion: its brain doesn't steer until this runs out.
  int shoved_ms = 0;

  // Dropped items only
  ItemStack item;
  int pickup_delay_ms = 0;
};
