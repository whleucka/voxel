#pragma once

#include "biome/biome_type.hpp"
#include "block/block_type.hpp"
#include "item/item_stack.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <glm/glm.hpp>
#include <memory>
#include <string_view>
#include <vector>

class Brain;

// Append only: kinds are sent to clients and may later be saved.
enum class EntityKind : uint16_t {
  DroppedItem = 1,
  TestCreature = 2, // debug-panel only; exercises brains and hitting
  Woolly = 3,       // friendly animals
  Bunny = 4,
  ShellTurtle = 5,
  BlossomDeer = 6,
  Gloomling = 7,    // enemies
  ThornCrawler = 8,
  CaveGrumble = 9,
  Pebblefish = 10,  // fish
  Sunfin = 11,
  Glowfin = 12,
  Bobber = 13,      // a fishing line's float
  Zombie = 14,      // more enemies
  Mummy = 15,
  Boat = 16,        // ridden on water
  Puppy = 17,       // pets: tamed with treats, then follow their owner
  Kitten = 18,
  LitTnt = 19,      // a lit TNT block: falls, flashes, then explodes (the Game moves it on)
  Chicken = 20,     // more friendly animals
  Pig = 21,
  Cow = 22,
  GrizzlyBear = 23, // wild animals that fight (AggressiveDef)
  Horse = 24,       // tamed with treats, then ridden (mount)
  Giraffe = 25,
  Camel = 26,       // a mount, in the desert, for two
  Panda = 27,       // grumpy: aggressive, like the bear
  Shark = 28,       // aggressive, in the deep sea: goes for swimmers
  Arrow = 29,       // shot from a bow: the Game flies it (item/bow.hpp)
  Skeleton = 30,    // undead archer: keeps its distance and shoots (ArcherBrain)
  Villager = 31,    // a person with a house and something to say (npc/)
};

// What a box belongs to, for a player figure's poses: the head turns with
// where they look, the right arm swings and holds things, and the legs stay
// put when the rest of the body leans in a crouch.
enum class ModelPart : uint8_t { Body, Head, RightArm, Legs };

// One cuboid of a box model, in blocks, relative to the entity's feet
// (x/z centred on the entity, y up). Facing is -Z at yaw 0.
struct ModelBox {
  glm::vec3 offset{0.0f}; // min corner
  glm::vec3 size{1.0f};
  glm::vec3 color{1.0f};  // sRGB 0..1
  int swing = 0;          // legs: +1 / -1 swing in opposite phases while moving
  bool glow = false;      // drawn at full brightness, unlit (glowing eyes)
  bool wag = false;       // tails: swing side to side about the box's front edge
  bool collar = false;    // pets: drawn in the pet's collar colour, and only once tamed
  bool collar_tag = false; // pets: in its own colour, and only once tamed
  // Swinging boxes turn about this height (model space); below 0, about the
  // box's own top. Lets a hand or shoe swing with the whole arm or leg.
  float pivot_y = -1.0f;
  // Wagging boxes with this set (>= 0) turn instead about the upright line
  // x = 0, z = sweep_z, so a tail built of several boxes sweeps as one.
  float sweep_z = -1.0f;
  ModelPart part = ModelPart::Body;
};

// How a wagging tail (ModelBox::wag) moves, turned by `angle` radians.
glm::mat4 tailWag(const ModelBox &box, float angle);

// Collar colours, numbered 1..8 in the coloured beds' order (0: no collar).
constexpr int kCollarColours = 8;
glm::vec3 collarColour(uint8_t collar);

// Friendly animals: fed, and (most of them) hunted for meat, though never
// once tamed. Those with
// max_health 0 can't be hit: pets, stray or tamed, and the Shell Turtle.
struct AnimalDef {
  std::vector<ItemId> eats;        // block items it takes as food
  ItemStack product;               // what it gives when fed
  std::vector<BiomeType> biomes;   // where it spawns
  std::vector<BlockType> ground;   // what it spawns standing on
  // Pets: a stray becomes yours after this many treats (`eats`). 0: not a
  // pet. Pets give nothing back, so their product is empty.
  int tame_treats = 0;
  // Gifts it may give instead of `product`: each fed animal picks one of
  // product.id and these with an even chance (a Pig's two mushrooms).
  std::vector<ItemId> other_products = {};
};

// Wild animals that fight back: they go for a player who comes within
// `notice`, or who hits them, and give up once the player is past `give_up`
// (WildBrain). Contact hurts only while one is on the attack. Peaceful turns
// them off: with no one to chase, they just wander.
struct AggressiveDef {
  int damage = 3;          // per contact hit, on Normal
  float notice = 8.0f;     // blocks
  float give_up = 20.0f;   // blocks
  std::string_view verb = "mauled"; // "was <verb> by a <name>"
};

// Animals that are ridden once tamed (entity/horse.hpp): how fast and high
// they go, and where riders sit. Seat 0 steers.
struct MountDef {
  float gallop = 9.0f;        // blocks/s, flat out
  float jump_height = 1.6f;   // blocks
  float step_height = 1.05f;  // walked up without a jump
  int seats = 1;
  float seat_height = 1.42f;  // the saddle's top, above its feet
  std::array<float, 2> seat_along = {-0.1f, 0.0f}; // each seat, ahead of its middle
};

// Night and cave creatures: they chase players and hurt them on contact.
struct EnemyDef {
  int damage = 1;                // per contact hit, on Normal
  bool surface = true;           // false: spawns in caves
  bool vanish_at_dawn = false;   // removed at sunrise when under open sky
  std::vector<BiomeType> biomes; // where it spawns; empty = anywhere
  bool archer = false;           // shoots from range instead of closing in
};

// Fish: swim in water, never leave it alive, can't be hurt.
struct FishDef {
  std::vector<BiomeType> biomes; // open water in these biomes (unused for cave fish)
  bool cave = false;             // true: water with a roof over it, any biome
  ItemId raw = ItemId::NONE;     // what a rod brings up
};

// A death drop that only sometimes appears.
struct ChanceDrop {
  ItemStack stack;
  float chance = 1.0f; // 0..1
};

using BrainFactory = std::unique_ptr<Brain> (*)();

struct EntityTypeDef {
  std::string_view name;
  float half_width = 0.3f;
  float height = 1.0f;
  int max_health = 0;          // 0 = can't be hit
  int despawn_age_ms = 0;      // 0 = never by age
  float walk_speed = 0.0f;     // blocks / s for brains
  std::vector<ModelBox> model; // empty: drawn specially (dropped items)
  BrainFactory brain = nullptr;
  std::vector<ItemStack> drops;
  std::optional<AnimalDef> animal;
  std::vector<ChanceDrop> chance_drops = {};
  std::optional<EnemyDef> enemy = std::nullopt;
  std::optional<FishDef> fish = std::nullopt;
  std::optional<AggressiveDef> aggressive = std::nullopt; // animals that fight
  // Boats: kept until picked up (never despawned) and moved only by the
  // Game, so the EntityStore leaves them where they are.
  bool vehicle = false;
  float sit_drop = 0.0f; // pets: how far the body lowers when sitting (legs hidden)
  // Tamed with treats like a pet (AnimalDef::tame_treats), but ridden, not
  // followed: a tamed one stays where it's left. See entity/horse.hpp.
  std::optional<MountDef> mount = std::nullopt;
  // Lives in water like a fish (a swimming body, gone if stranded), but
  // isn't one: it can be hurt, and isn't caught on a rod (the Shark).
  bool swims = false;
};

const EntityTypeDef &entityType(EntityKind kind);
bool isValidEntityKind(EntityKind kind);
inline bool isAnimal(EntityKind kind) {
  return isValidEntityKind(kind) && entityType(kind).animal.has_value();
}

inline bool isPetKind(EntityKind kind) {
  return isAnimal(kind) && entityType(kind).animal->tame_treats > 0;
}

inline bool isEnemy(EntityKind kind) {
  return isValidEntityKind(kind) && entityType(kind).enemy.has_value();
}

inline bool isMount(EntityKind kind) {
  return isValidEntityKind(kind) && entityType(kind).mount.has_value();
}

inline bool isAggressive(EntityKind kind) {
  return isValidEntityKind(kind) && entityType(kind).aggressive.has_value();
}

inline bool isVehicle(EntityKind kind) {
  return isValidEntityKind(kind) && entityType(kind).vehicle;
}

inline bool isFish(EntityKind kind) {
  return isValidEntityKind(kind) && entityType(kind).fish.has_value();
}

constexpr EntityKind kAnimalKinds[] = {EntityKind::Woolly,      EntityKind::Bunny,
                                       EntityKind::ShellTurtle, EntityKind::BlossomDeer,
                                       EntityKind::Chicken,     EntityKind::Pig,
                                       EntityKind::Cow,         EntityKind::GrizzlyBear,
                                       EntityKind::Horse,       EntityKind::Giraffe,
                                       EntityKind::Camel,       EntityKind::Panda,
                                       EntityKind::Shark};
constexpr EntityKind kEnemyKinds[] = {EntityKind::Gloomling, EntityKind::ThornCrawler,
                                      EntityKind::CaveGrumble, EntityKind::Zombie,
                                      EntityKind::Mummy, EntityKind::Skeleton};
constexpr EntityKind kPetKinds[] = {EntityKind::Puppy, EntityKind::Kitten};
constexpr EntityKind kFishKinds[] = {EntityKind::Pebblefish, EntityKind::Sunfin,
                                     EntityKind::Glowfin};
