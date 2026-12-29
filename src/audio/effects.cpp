#include "audio/effects.hpp"
#include "block/crop.hpp"
#include "block/plant.hpp"

int pickVariant(Effect e, int last, std::mt19937 &rng) {
  const int count = variantCount(e);
  if (count < 2 || last < 0 || last >= count)
    return std::uniform_int_distribution<int>(0, count - 1)(rng);
  // Skip over the last one.
  int v = std::uniform_int_distribution<int>(0, count - 2)(rng);
  return v >= last ? v + 1 : v;
}

MineSet mineSet(BlockType b) {
  if (b == BlockType::GLASS || b == BlockType::GLOWSTONE || b == BlockType::GLOW_CRYSTAL)
    return MineSet::Glass;
  if (isTorch(b)) return MineSet::Wood; // a stick
  switch (stepSurface(b)) {
  case StepSet::Stone: return MineSet::Stone;
  case StepSet::Wood: return MineSet::Wood;
  case StepSet::Grass:
  case StepSet::Dirt:
  case StepSet::Snow:
  case StepSet::Cloth: return MineSet::Soft;
  case StepSet::Silent: return MineSet::Silent;
  }
  return MineSet::Silent;
}

Effect hitEffect(MineSet m) {
  switch (m) {
  case MineSet::Wood: return Effect::HitWood;
  case MineSet::Glass: return Effect::HitGlass;
  case MineSet::Soft: return Effect::HitSoft;
  default: return Effect::MineStone;
  }
}

Effect breakEffect(MineSet m) {
  switch (m) {
  case MineSet::Wood: return Effect::BreakWood;
  case MineSet::Glass: return Effect::BreakGlass;
  case MineSet::Soft: return Effect::BreakSoft;
  default: return Effect::MineStone;
  }
}

bool quietBreak(BlockType b) { return isPlant(b) || isCrop(b) || isTorch(b) || isLilyPad(b); }

namespace {
// Played as if at the listener: only the player who did it gets these.
bool personal(Cue c) {
  return c == Cue::Pickup || c == Cue::PickupShiny || c == Cue::Craft || c == Cue::XpGain ||
         c == Cue::Enchanted;
}
} // namespace

std::vector<SoundEvent> CueSounds::sounds(const SoundCue &cue, glm::vec3 listener) {
  std::vector<SoundEvent> out;
  auto first = sound(cue, listener);
  if (!first) return out;
  out.push_back(*first);
  if (cue.cue == Cue::Eat) {
    SoundEvent bite = *first;
    bite.delay = kSecondBite;
    bite.pitch = std::uniform_real_distribution<float>(0.92f, 1.08f)(rng);
    out.push_back(bite);
  }
  return out;
}

std::optional<SoundEvent> CueSounds::sound(const SoundCue &cue, glm::vec3 listener) {
  const float hearing = cue.cue == Cue::Eat       ? kEatHearing
                        : cue.cue == Cue::LevelUp ? kLevelUpHearing
                                                  : kHearing;
  if (!personal(cue.cue) && glm::distance(cue.position, listener) > hearing) return std::nullopt;
  auto pick = [&](Effect effect) {
    SoundEvent e;
    e.effect = effect;
    int &prev = last[static_cast<std::size_t>(effect)];
    e.variant = prev = pickVariant(effect, prev, rng);
    e.position = cue.position;
    e.positional = true;
    return e;
  };
  auto wobble = [&] { return std::uniform_real_distribution<float>(0.95f, 1.05f)(rng); };
  if (cue.cue == Cue::BowShot) { // a twang and a whoosh
    SoundEvent e = pick(Effect::Whoosh);
    e.pitch = 0.8f * wobble();
    return e;
  }
  if (cue.cue == Cue::ArrowStick) { // a thud into wood or earth
    SoundEvent e = pick(Effect::HitWood);
    e.pitch = 1.3f * wobble();
    e.volume = 0.7f;
    return e;
  }
  if (cue.cue == Cue::Splash) {
    SoundEvent e = pick(Effect::Splash);
    e.pitch = wobble();
    return e;
  }
  if (cue.cue == Cue::BoatPlace) {
    SoundEvent e = pick(Effect::HitWood);
    e.pitch = kPlacePitch * wobble();
    return e;
  }
  if (cue.cue == Cue::BlockPlace) {
    const MineSet set = mineSet(cue.block);
    if (set == MineSet::Silent) return std::nullopt;
    SoundEvent e = pick(hitEffect(set));
    e.volume = (set == MineSet::Stone ? kStonePlaceVolume : 1.0f) *
               (quietBreak(cue.block) ? kQuietBreakVolume : 1.0f);
    e.pitch = kPlacePitch * wobble();
    return e;
  }
  if (cue.cue == Cue::BlockBreak) {
    const MineSet set = mineSet(cue.block);
    if (set == MineSet::Silent) return std::nullopt;
    SoundEvent e;
    e.effect = breakEffect(set);
    int &prev = last[static_cast<std::size_t>(e.effect)];
    e.variant = prev = pickVariant(e.effect, prev, rng);
    e.position = cue.position;
    e.positional = true;
    e.volume = quietBreak(cue.block) ? kQuietBreakVolume : 1.0f;
    e.pitch = (set == MineSet::Stone ? kStoneBreakPitch : 1.0f) *
              std::uniform_real_distribution<float>(0.95f, 1.05f)(rng);
    return e;
  }
  if (cue.cue == Cue::ChestOpen || cue.cue == Cue::ChestClose) {
    SoundEvent e = pick(cue.cue == Cue::ChestOpen ? Effect::ChestOpen : Effect::ChestClose);
    e.pitch = wobble();
    return e;
  }
  if (cue.cue == Cue::TntFuse) return pick(Effect::Fuse);
  if (cue.cue == Cue::Hiss) {
    SoundEvent e = pick(Effect::LavaHiss);
    e.volume = kHissVolume;
    e.pitch = wobble();
    return e;
  }
  if (cue.cue == Cue::LevelUp) {
    SoundEvent e = pick(Effect::LevelUp); // no wobble: it's a tune
    e.hearing = kLevelUpHearing;
    if (glm::distance(cue.position, listener) <= kLevelUpOwn) {
      e.positional = false;
      e.position = listener;
    }
    return e;
  }
  if (cue.cue == Cue::XpGain) {
    SoundEvent e = pick(Effect::XpGain);
    e.positional = false;
    e.position = listener;
    e.volume = kXpGainVolume;
    e.pitch = std::uniform_real_distribution<float>(0.92f, 1.08f)(rng);
    return e;
  }
  if (cue.cue == Cue::Enchanted) {
    SoundEvent e = pick(Effect::Enchanted); // no wobble: in tune with the level-up
    e.positional = false;
    e.position = listener;
    e.volume = kEnchantedVolume;
    return e;
  }
  if (cue.cue == Cue::Chill) {
    SoundEvent e = pick(Effect::Chill);
    e.volume = kChillVolume;
    e.pitch = wobble();
    e.delay = kChillDelay;
    return e;
  }
  if (cue.cue == Cue::Zap) {
    SoundEvent e = pick(Effect::Zap);
    e.volume = kZapVolume;
    e.pitch = wobble();
    e.delay = kZapDelay + std::uniform_real_distribution<float>(0.0f, kZapSpread)(rng);
    return e;
  }
  if (personal(cue.cue)) {
    SoundEvent e = pick(cue.cue == Cue::Pickup        ? Effect::Pickup
                        : cue.cue == Cue::PickupShiny ? Effect::PickupShiny
                                                      : Effect::Craft);
    e.positional = false;
    e.position = listener;
    e.volume = cue.cue == Cue::Pickup        ? kPickupVolume
               : cue.cue == Cue::PickupShiny ? kShinyVolume
                                             : kCraftVolume;
    e.pitch = (cue.cue == Cue::Pickup ? kPickupPitch : 1.0f) * wobble();
    return e;
  }
  switch (cue.cue) {
  case Cue::Punch:
  case Cue::Slash:
  case Cue::KnockOut:
  case Cue::Drop:
  case Cue::FurnaceOpen:
  case Cue::FurnaceClose:
  case Cue::ToolSnap: {
    static constexpr auto effectOf = [](Cue c) {
      switch (c) {
      case Cue::Punch: return Effect::Punch;
      case Cue::Slash: return Effect::Slash;
      case Cue::KnockOut: return Effect::KnockOut;
      case Cue::Drop: return Effect::Drop;
      case Cue::FurnaceOpen: return Effect::FurnaceOpen;
      case Cue::FurnaceClose: return Effect::FurnaceClose;
      default: return Effect::ToolSnap;
      }
    };
    SoundEvent e = pick(effectOf(cue.cue));
    e.pitch = wobble();
    return e;
  }
  case Cue::Hurt: {
    SoundEvent e = pick(Effect::KnockOut);
    e.volume = kHurtVolume;
    e.pitch = kHurtPitch * wobble();
    return e;
  }
  case Cue::Eat: {
    SoundEvent e = pick(Effect::Eat);
    e.hearing = kEatHearing;
    e.pitch = std::uniform_real_distribution<float>(0.92f, 1.08f)(rng);
    return e;
  }
  default: break; // doors and gates, below
  }
  const bool gate = cue.cue == Cue::GateOpen || cue.cue == Cue::GateClose;
  const bool open = cue.cue == Cue::DoorOpen || cue.cue == Cue::GateOpen;

  SoundEvent e;
  e.effect = open ? Effect::DoorOpen : Effect::DoorClose;
  int &prev = last[static_cast<std::size_t>(e.effect)];
  e.variant = prev = pickVariant(e.effect, prev, rng);
  e.position = cue.position;
  e.positional = true;
  e.volume = gate ? kGateVolume : 1.0f;
  e.pitch = (gate ? kGatePitch : 1.0f) * std::uniform_real_distribution<float>(0.95f, 1.05f)(rng);
  return e;
}

std::optional<SoundEvent> CueSounds::boom(glm::vec3 at, glm::vec3 listener) {
  if (glm::distance(at, listener) > kBoomHearing) return std::nullopt;
  SoundEvent e;
  e.effect = Effect::Boom;
  int &prev = last[static_cast<std::size_t>(e.effect)];
  e.variant = prev = pickVariant(e.effect, prev, rng);
  e.position = at;
  e.positional = true;
  e.hearing = kBoomHearing;
  e.pitch = std::uniform_real_distribution<float>(0.9f, 1.05f)(rng);
  return e;
}

std::optional<SoundEvent> CueSounds::word(CombatWord w, glm::vec3 at, bool mine,
                                          glm::vec3 listener) {
  if (!mine && glm::distance(at, listener) > kHearing) return std::nullopt;
  SoundEvent e;
  e.effect = w == CombatWord::Blocked                         ? Effect::ArmorBlock
             : w == CombatWord::Crit || w == CombatWord::Ouch ? Effect::CritHit
                                                              : Effect::Whoosh;
  int &prev = last[static_cast<std::size_t>(e.effect)];
  e.variant = prev = pickVariant(e.effect, prev, rng);
  e.positional = !mine;
  e.position = mine ? listener : at;
  e.volume = e.effect == Effect::Whoosh       ? kWhooshVolume
             : e.effect == Effect::ArmorBlock ? kBlockVolume
                                              : 1.0f;
  e.pitch = std::uniform_real_distribution<float>(0.95f, 1.05f)(rng);
  return e;
}

std::optional<SoundEvent> MiningSounds::update(std::optional<MiningNow> now, float dt) {
  const MineSet set = now ? mineSet(now->block) : MineSet::Silent;
  if (!now || set == MineSet::Silent) {
    pos.reset();
    return std::nullopt;
  }
  if (pos != now->pos) {
    pos = now->pos; // a new block: hit at once
    until_hit = 0.0f;
  } else {
    until_hit -= dt;
  }
  if (until_hit > 0.0f) return std::nullopt;
  until_hit += kHitSeconds;
  if (until_hit <= 0.0f) until_hit = kHitSeconds; // a long frame: don't catch up

  SoundEvent e;
  e.effect = hitEffect(set);
  e.variant = pickVariant(e.effect, e.effect == last_effect ? last_variant : -1, rng);
  last_effect = e.effect;
  last_variant = e.variant;
  e.position = glm::vec3(now->pos) + 0.5f;
  e.positional = true;
  e.volume = set == MineSet::Stone ? kStoneHitVolume : 1.0f;
  e.pitch = std::uniform_real_distribution<float>(0.95f, 1.05f)(rng);
  return e;
}

std::vector<SoundEvent> UiSounds::update(const UiState &now) {
  std::vector<SoundEvent> out;
  auto play = [&](Effect effect, int variant, float volume) {
    SoundEvent e;
    e.effect = effect;
    e.variant = variant;
    e.volume = volume;
    e.pitch = std::uniform_real_distribution<float>(0.95f, 1.05f)(rng);
    out.push_back(e); // not positional: it's your own
  };
  if (now.book != was.book) {
    play(now.book ? Effect::BookOpen : Effect::BookClose, 0, 1.0f);
  } else if (now.book && now.page != was.page) {
    last_flip = pickVariant(Effect::PageTurn, last_flip, rng);
    play(Effect::PageTurn, last_flip, 1.0f);
  }
  if (now.bag != was.bag) play(now.bag ? Effect::BagOpen : Effect::BagClose, 0, kBagVolume);
  was = now;
  return out;
}
