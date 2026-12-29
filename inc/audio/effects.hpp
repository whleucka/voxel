#pragma once

#include "audio/step_surface.hpp"
#include "sim/protocol.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>
#include <glm/glm.hpp>

// Every group of recordings Audio can play. The steps come first, in StepSet
// order.
enum class Effect : uint8_t {
  StepGrass = 0, StepDirt, StepStone, StepWood, StepSnow, StepCloth,
  DoorOpen, DoorClose,
  MineStone, // hits and breaks: the break is pitched down
  HitWood, BreakWood, HitGlass, BreakGlass, HitSoft, BreakSoft,
  ChestOpen, ChestClose,
  Boom, Fuse, // TNT (tools/gen_tnt_sounds.py)
  // Fighting: a hit, a sword's hit, the hit that finishes it (and a player
  // getting hurt, pitched up).
  Punch, Slash, KnockOut,
  Pickup, PickupShiny, Drop, Eat, Craft,
  FurnaceOpen, FurnaceClose, ToolSnap,
  BagOpen, BagClose, BookOpen, BookClose, PageTurn, // the inventory and journal
  LavaPop, LavaHiss, // tools/gen_lava_sounds.py
  LevelUp, XpGain,   // tools/gen_xp_sounds.py
  // Combat dice: armor blocking a blow, a critical, a swing that misses.
  ArmorBlock, CritHit, Whoosh,
  Enchanted, Chill, Zap, // tools/gen_enchant_sounds.py
  Splash, // tools/gen_water_sounds.py
};
inline constexpr std::size_t kEffectCount = 46;

// How many recordings each effect has. Dirt shares grass's, a little lower
// (see effectPaths and FootstepDirector).
inline constexpr std::array<int, kEffectCount> kEffectVariants = {5, 5, 5, 5, 5, 5, 2, 4,
                                                                  5,  5,  5,  5,  5,  5,  5,
                                                                  3,  5,  3,  1,
                                                                  5,  2,  5,  5,  2,  1, 1, 5,
                                                                  1,  1,  5,  1,  1,  1, 1, 3,
                                                                  5,  3,
                                                                  1,  1,
                                                                  5,  5,  3,
                                                                  3,  3,  3,
                                                                  3};

inline Effect stepEffect(StepSet s) { return static_cast<Effect>(s); }

// What a block sounds like being mined and broken.
enum class MineSet { Stone, Wood, Glass, Soft, Silent };
MineSet mineSet(BlockType b);
Effect hitEffect(MineSet m);   // m isn't Silent
Effect breakEffect(MineSet m); // m isn't Silent
// Picked at once (plants, crops, torches): a quieter break, and a quieter
// place.
bool quietBreak(BlockType b);
inline int variantCount(Effect e) { return kEffectVariants[static_cast<std::size_t>(e)]; }

struct SoundEvent {
  Effect effect = Effect::StepGrass;
  int variant = 0;          // 0..variantCount(effect)-1
  glm::vec3 position{0.0f};
  bool positional = false;  // false: played as if at the listener
  float volume = 1.0f;      // before the effects volume
  float pitch = 1.0f;
  float hearing = 0.0f;     // heard out to here; 0: CueSounds::kHearing
  float delay = 0.0f;       // seconds before it starts
};

// A random recording of `e`, never `last` again (when it has more than one).
int pickVariant(Effect e, int last, std::mt19937 &rng);

// What the Game's SoundCues sound like, heard from `listener`.
class CueSounds {
public:
  static constexpr float kHearing = 16.0f;
  static constexpr float kGatePitch = 1.15f;
  static constexpr float kGateVolume = 0.7f;
  static constexpr float kStoneBreakPitch = 0.85f;
  static constexpr float kQuietBreakVolume = 0.6f;
  static constexpr float kPlacePitch = 0.9f;
  static constexpr float kStonePlaceVolume = 0.6f; // as loud as a hit
  static constexpr float kHurtPitch = 1.15f;
  static constexpr float kHurtVolume = 0.8f;
  static constexpr float kPickupPitch = 1.4f;
  static constexpr float kPickupVolume = 0.5f;
  static constexpr float kShinyVolume = 0.6f;
  static constexpr float kCraftVolume = 0.7f;
  static constexpr float kEatHearing = 8.0f;
  static constexpr float kSecondBite = 0.15f; // eating: two bites, this far apart
  static constexpr float kHissVolume = 0.7f;
  // A level-up carries further than other cues; within kLevelUpOwn (the one
  // who levelled, whose camera may be a few blocks back) it's in your ears.
  static constexpr float kLevelUpHearing = 32.0f;
  static constexpr float kLevelUpOwn = 6.0f;
  static constexpr float kXpGainVolume = 0.35f;
  // Enchanting: well over crafting's knock, well under a level-up.
  static constexpr float kEnchantedVolume = 0.8f;
  // Frost comes with a hit: it starts just after, and quieter.
  static constexpr float kChillVolume = 0.6f;
  static constexpr float kChillDelay = 0.05f;
  // Storm too. Up to two jump at once, so each waits a little longer at
  // random, up to kZapSpread: a crackle, not one loud crack.
  static constexpr float kZapVolume = 0.62f;
  static constexpr float kZapDelay = 0.05f;
  static constexpr float kZapSpread = 0.06f;

  explicit CueSounds(uint32_t seed = std::random_device{}()) : rng(seed) {}

  // Nothing for a cue too far away to hear.
  std::optional<SoundEvent> sound(const SoundCue &cue, glm::vec3 listener);
  // All a cue plays: eating is two bites, the rest one sound (or none).
  std::vector<SoundEvent> sounds(const SoundCue &cue, glm::vec3 listener);
  // An explosion: heard much further off than other cues.
  static constexpr float kBoomHearing = 48.0f;
  std::optional<SoundEvent> boom(glm::vec3 at, glm::vec3 listener);
  // A fight's word (combat dice): in your ears when it's about you.
  std::optional<SoundEvent> word(CombatWord w, glm::vec3 at, bool mine, glm::vec3 listener);
  static constexpr float kWhooshVolume = 0.6f;
  static constexpr float kBlockVolume = 0.8f;

private:
  std::array<int, kEffectCount> last = lastNone();
  std::mt19937 rng;
  static std::array<int, kEffectCount> lastNone() {
    std::array<int, kEffectCount> a;
    a.fill(-1);
    return a;
  }
};

// The block being mined, while it's breaking.
struct MiningNow {
  glm::ivec3 pos{0};
  BlockType block = BlockType::AIR;
};

// When the hits play while you mine: one at once, then every kHitSeconds.
// Pure logic, tested without a sound device.
class MiningSounds {
public:
  static constexpr float kHitSeconds = 0.25f;
  static constexpr float kStoneHitVolume = 0.6f;

  explicit MiningSounds(uint32_t seed = std::random_device{}()) : rng(seed) {}

  // `now`: what's breaking this frame, or nothing.
  std::optional<SoundEvent> update(std::optional<MiningNow> now, float dt);

private:
  std::optional<glm::ivec3> pos;
  float until_hit = 0.0f;
  int last_variant = -1;
  Effect last_effect = Effect::MineStone;
  std::mt19937 rng;
};

// What the inventory and journal look like this frame, for UiSounds.
struct UiState {
  bool bag = false;  // the inventory, on its own (not a chest, furnace or the journal)
  bool book = false; // the journal
  int page = 0;      // the journal's tab and page, as one number
  bool operator==(const UiState &) const = default;
};

// The inventory's and journal's sounds, from what changed since last frame.
// Client only: nobody else hears them. Pure logic, tested without a device.
class UiSounds {
public:
  static constexpr float kBagVolume = 0.6f;

  explicit UiSounds(uint32_t seed = std::random_device{}()) : rng(seed) {}

  std::vector<SoundEvent> update(const UiState &now);

private:
  UiState was;
  int last_flip = -1;
  std::mt19937 rng;
};
