#include "doctest/doctest.h"
#include "block/block_data.hpp"
#include "audio/step_surface.hpp"
#include "block/bed.hpp"
#include "block/stairs.hpp"

TEST_CASE("every block has a footstep set") {
  for (int v = 0; v <= static_cast<int>(kLastBlockType); ++v) {
    CAPTURE(v);
    CHECK(listedStepSurface(static_cast<BlockType>(v)).has_value());
  }
}

TEST_CASE("footstep sets for each kind of surface") {
  CHECK(stepSurface(BlockType::GRASS) == StepSet::Grass);
  CHECK(stepSurface(BlockType::OAK_LEAF) == StepSet::Grass);
  CHECK(stepSurface(BlockType::TALL_GRASS) == StepSet::Grass);
  CHECK(stepSurface(BlockType::DIRT) == StepSet::Dirt);
  CHECK(stepSurface(BlockType::SAND) == StepSet::Dirt);
  CHECK(stepSurface(BlockType::FARMLAND_WET) == StepSet::Dirt);
  CHECK(stepSurface(BlockType::WHEAT_2) == StepSet::Dirt);
  CHECK(stepSurface(BlockType::SHELLS) == StepSet::Dirt);
  CHECK(stepSurface(BlockType::STONE) == StepSet::Stone);
  CHECK(stepSurface(BlockType::DIAMOND_ORE) == StepSet::Stone);
  CHECK(stepSurface(BlockType::GLASS) == StepSet::Stone);
  CHECK(stepSurface(BlockType::OAK_PLANKS) == StepSet::Wood);
  CHECK(stepSurface(BlockType::PINE_LOG) == StepSet::Wood);
  CHECK(stepSurface(BlockType::LADDER_E) == StepSet::Wood);
  CHECK(stepSurface(BlockType::FENCE_GATE_Z_OPEN) == StepSet::Wood);
  CHECK(stepSurface(BlockType::DOOR_TOP_W_OPEN) == StepSet::Wood);
  CHECK(stepSurface(BlockType::SNOW) == StepSet::Snow);
  CHECK(stepSurface(BlockType::SNOW_DIRT) == StepSet::Snow);
  CHECK(stepSurface(BlockType::RED_BLOCK) == StepSet::Cloth);
  CHECK(stepSurface(BlockType::BED_PINK_HEAD_W) == StepSet::Cloth);
  CHECK(stepSurface(BlockType::CAKE_2) == StepSet::Cloth);
  CHECK(stepSurface(BlockType::AIR) == StepSet::Silent);
  CHECK(stepSurface(BlockType::WATER) == StepSet::Silent);
  CHECK(stepSurface(BlockType::TORCH_N) == StepSet::Silent);
}

TEST_CASE("slabs and stairs sound like what they're made of") {
  CHECK(stepSurface(BlockType::OAK_SLAB) == StepSet::Wood);
  CHECK(stepSurface(BlockType::CHERRY_STAIRS_S) == StepSet::Wood);
  CHECK(stepSurface(BlockType::COBBLESTONE_SLAB) == StepSet::Stone);
  CHECK(stepSurface(BlockType::BRICK_STAIRS_N) == StepSet::Stone);
  CHECK(stepSurface(BlockType::SANDSTONE_BRICK_SLAB) == StepSet::Stone);
  CHECK(stepSurface(BlockType::SNOW_BRICK_STAIRS_W) == StepSet::Snow);
}

// ─── FootstepDirector ──────────────────────────────────────────────────

#include "audio/footstep_director.hpp"
#include <set>

namespace {

constexpr float kDt = 1.0f / 60.0f;

Walker me(glm::vec3 pos, StepSet ground = StepSet::Grass) {
  Walker w;
  w.id = 1;
  w.local = true;
  w.position = pos;
  w.on_ground = true;
  w.ground = ground;
  return w;
}

std::vector<SoundEvent> tick(FootstepDirector &d, const Walker &w, glm::vec3 listener = {}) {
  return d.update({kDt, listener, {w}});
}

// Walks `w` along +x at `speed` for `seconds`; returns every sound and the
// distance walked when each played.
struct Walked { std::vector<SoundEvent> sounds; std::vector<float> at; };
Walked walk(FootstepDirector &d, Walker &w, float speed, float seconds, glm::vec3 listener = {}) {
  Walked r;
  const glm::vec3 start = w.position;
  for (float t = 0; t < seconds; t += kDt) {
    w.position.x += speed * kDt;
    for (const SoundEvent &e : tick(d, w, listener)) {
      r.sounds.push_back(e);
      r.at.push_back(w.position.x - start.x);
    }
  }
  return r;
}

} // namespace

TEST_CASE("no steps standing still or turning on the spot") {
  FootstepDirector d(1);
  Walker w = me({0, 64, 0});
  for (int i = 0; i < 600; ++i) CHECK(tick(d, w).empty());
}

TEST_CASE("the first step comes after half a block, then every stride") {
  FootstepDirector d(1);
  Walker w = me({0, 64, 0});
  tick(d, w);
  Walked r = walk(d, w, 4.317f, 3.0f);
  REQUIRE(r.at.size() >= 4);
  CHECK(r.at[0] == doctest::Approx(FootstepDirector::kFirstStep).epsilon(0.15));
  for (std::size_t i = 1; i < r.at.size(); ++i)
    CHECK(r.at[i] - r.at[i - 1] == doctest::Approx(FootstepDirector::kStride).epsilon(0.05));
  for (const SoundEvent &e : r.sounds) {
    CHECK(e.effect == Effect::StepGrass);
    CHECK_FALSE(e.positional);
  }
}

TEST_CASE("sprinting steps come faster, crouching ones are quieter") {
  FootstepDirector walking(1), sprinting(1), crouching(1);
  Walker a = me({0, 64, 0}), b = a, c = a;
  c.crouch = true;
  tick(walking, a);
  tick(sprinting, b);
  tick(crouching, c);
  const auto walked = walk(walking, a, 4.317f, 5.0f).sounds;
  const auto sprinted = walk(sprinting, b, 5.612f, 5.0f).sounds;
  const auto crept = walk(crouching, c, 4.317f, 5.0f).sounds;
  CHECK(sprinted.size() > walked.size());
  REQUIRE(crept.size() == walked.size());
  for (const SoundEvent &e : walked) CHECK(e.volume >= 0.9f);
  for (const SoundEvent &e : crept) {
    CHECK(e.volume >= 0.45f);
    CHECK(e.volume <= 0.55f);
  }
}

TEST_CASE("standing still starts the stride count again") {
  FootstepDirector d(1);
  Walker w = me({0, 64, 0});
  tick(d, w);
  walk(d, w, 4.317f, 0.4f); // a step at 0.5, then 1.2 of the next
  for (int i = 0; i < 30; ++i) tick(d, w);
  Walked r = walk(d, w, 4.317f, 0.5f);
  REQUIRE_FALSE(r.at.empty());
  CHECK(r.at[0] == doctest::Approx(FootstepDirector::kFirstStep).epsilon(0.15));
}

TEST_CASE("no steps flying, swimming, riding or asleep") {
  for (int which = 0; which < 4; ++which) {
    CAPTURE(which);
    FootstepDirector d(1);
    Walker w = me({0, 64, 0});
    w.fly = which == 0;
    w.in_water = which == 1;
    w.riding = which == 2;
    w.sleeping = which == 3;
    tick(d, w);
    CHECK(walk(d, w, 4.317f, 3.0f).sounds.empty());
  }
}

TEST_CASE("silent ground makes no sound") {
  FootstepDirector d(1);
  Walker w = me({0, 64, 0}, StepSet::Silent);
  tick(d, w);
  CHECK(walk(d, w, 4.317f, 3.0f).sounds.empty());
}

TEST_CASE("steps never repeat a recording twice in a row and vary a little") {
  FootstepDirector d(7);
  Walker w = me({0, 64, 0}, StepSet::Stone);
  tick(d, w);
  const auto sounds = walk(d, w, 5.612f, 120.0f).sounds;
  REQUIRE(sounds.size() > 200);
  std::set<int> used;
  for (std::size_t i = 0; i < sounds.size(); ++i) {
    CHECK(sounds[i].variant >= 0);
    CHECK(sounds[i].variant < variantCount(Effect::StepStone));
    if (i) CHECK(sounds[i].variant != sounds[i - 1].variant);
    CHECK(sounds[i].pitch >= 0.94f);
    CHECK(sounds[i].pitch <= 1.06f);
    CHECK(sounds[i].volume >= 0.9f);
    CHECK(sounds[i].volume <= 1.1f);
    used.insert(sounds[i].variant);
  }
  CHECK(used.size() == static_cast<std::size_t>(variantCount(Effect::StepStone)));
}

TEST_CASE("dirt steps are grass's, pitched down") {
  FootstepDirector d(7);
  Walker w = me({0, 64, 0}, StepSet::Dirt);
  tick(d, w);
  const auto sounds = walk(d, w, 5.612f, 30.0f).sounds;
  REQUIRE(!sounds.empty());
  for (const SoundEvent &e : sounds) {
    CHECK(e.effect == Effect::StepDirt);
    CHECK(e.pitch >= 0.94f * FootstepDirector::kDirtPitch);
    CHECK(e.pitch <= 1.06f * FootstepDirector::kDirtPitch);
  }
}

namespace {

// Up with the jump speed and down again under gravity, onto `land_y`.
std::vector<SoundEvent> jump(FootstepDirector &d, Walker &w, float land_y, bool into_water = false) {
  std::vector<SoundEvent> out;
  float v = 8.0f;
  w.on_ground = false;
  for (int i = 0; i < 1000; ++i) {
    v -= 28.0f * kDt;
    w.position.y += v * kDt;
    if (v < 0 && w.position.y <= land_y) {
      w.position.y = land_y;
      w.on_ground = !into_water;
      w.in_water = into_water;
      for (const SoundEvent &e : tick(d, w)) out.push_back(e);
      break;
    }
    for (const SoundEvent &e : tick(d, w)) out.push_back(e);
  }
  return out;
}

} // namespace

TEST_CASE("landing from a jump or a fall") {
  SUBCASE("a jump on flat ground is quiet") {
    FootstepDirector d(1);
    Walker w = me({0, 64, 0}, StepSet::Stone);
    tick(d, w);
    const auto sounds = jump(d, w, 64.0f);
    REQUIRE(sounds.size() == 1u);
    CHECK(sounds[0].effect == Effect::StepStone);
    CHECK(sounds[0].volume == doctest::Approx(0.6f).epsilon(0.15));
  }
  SUBCASE("a long fall is loud") {
    FootstepDirector d(1);
    Walker w = me({0, 64, 0});
    tick(d, w);
    const auto sounds = jump(d, w, 58.0f);
    REQUIRE(sounds.size() == 1u);
    CHECK(sounds[0].volume >= 0.9f);
  }
  SUBCASE("walking down a slab is not a landing") {
    FootstepDirector d(1);
    Walker w = me({0, 64.5f, 0});
    tick(d, w);
    w.on_ground = false;
    for (int i = 0; i < 10; ++i) {
      w.position.y -= 0.05f;
      CHECK(tick(d, w).empty());
    }
    w.on_ground = true;
    CHECK(tick(d, w).empty());
  }
  SUBCASE("into water is silent") {
    FootstepDirector d(1);
    Walker w = me({0, 64, 0});
    tick(d, w);
    CHECK(jump(d, w, 60.0f, true).empty());
  }
  SUBCASE("others land silently") {
    FootstepDirector d(1);
    Walker w = me({0, 64, 0});
    w.local = false;
    tick(d, w);
    CHECK(jump(d, w, 60.0f).empty());
  }
}

TEST_CASE("ladders: a wood step per block climbed, none hanging still") {
  FootstepDirector d(1);
  Walker w = me({0, 64, 0}, StepSet::Grass);
  w.on_ground = false;
  w.climbing = true;
  tick(d, w);
  int up = 0;
  for (int i = 0; i < 240; ++i) { // 4 s at 2.5 blocks/s: 10 blocks
    w.position.y += 2.5f * kDt;
    for (const SoundEvent &e : tick(d, w)) {
      CHECK(e.effect == Effect::StepWood);
      ++up;
    }
  }
  CHECK(up == 10);
  for (int i = 0; i < 300; ++i) CHECK(tick(d, w).empty());
  int down = 0;
  for (int i = 0; i < 200; ++i) { // 1.5 blocks/s for 3.3 s: 5 blocks
    w.position.y -= 1.5f * kDt;
    down += static_cast<int>(tick(d, w).size());
  }
  CHECK(down == 5);
}

TEST_CASE("other players are heard in place, up to 16 blocks away") {
  FootstepDirector d(1);
  Walker w = me({0, 64, 0});
  w.id = 9;
  w.local = false;
  tick(d, w, {0, 64, 0});
  const auto near = walk(d, w, 4.317f, 2.0f, {0, 64, 0}).sounds;
  REQUIRE_FALSE(near.empty());
  for (const SoundEvent &e : near) CHECK(e.positional);

  Walker far = w;
  far.position = {20, 64, 0};
  far.id = 10;
  tick(d, far, {0, 64, 0});
  CHECK(walk(d, far, 4.317f, 3.0f, {0, 64, 0}).sounds.empty());

  // Over air (not on the ground), no steps either.
  Walker over_air = w;
  over_air.id = 11;
  over_air.on_ground = false;
  tick(d, over_air, w.position);
  CHECK(walk(d, over_air, 4.317f, 3.0f, w.position).sounds.empty());
}

TEST_CASE("a walker who leaves and comes back starts fresh") {
  FootstepDirector d(1);
  Walker w = me({0, 64, 0});
  tick(d, w);
  walk(d, w, 4.317f, 0.3f);
  CHECK(d.tracked() == 1u);
  d.update({kDt, {}, {}});
  CHECK(d.tracked() == 0u);
  w.position.x += 30.0f;
  CHECK(tick(d, w).empty());
  Walked r = walk(d, w, 4.317f, 0.5f);
  REQUIRE_FALSE(r.at.empty());
  CHECK(r.at[0] == doctest::Approx(FootstepDirector::kFirstStep).epsilon(0.15));
}

TEST_CASE("a teleport isn't a step or a landing") {
  FootstepDirector d(1);
  Walker w = me({0, 64, 0});
  tick(d, w);
  w.position = {100, 30, 100};
  CHECK(tick(d, w).empty());
}

// ─── Audio ─────────────────────────────────────────────────────────────

#include "audio/audio.hpp"
#include <string>

TEST_CASE("audio: every effect recording ships and decodes") {
  const EffectPaths paths = effectPaths();
  std::set<std::string> files;
  for (std::size_t e = 0; e < kEffectCount; ++e) {
    REQUIRE(paths[e].size() == static_cast<std::size_t>(kEffectVariants[e]));
    files.insert(paths[e].begin(), paths[e].end());
  }
  // 25 footsteps (dirt shares grass's), 6 door, 35 mining, 8 chest, 4 TNT,
  // 40 from the sound pass, 8 lava, 2 levelling, 13 combat, 9 enchanting,
  // 3 splashes
  CHECK(files.size() == 153u);
  // Each surface sounds like itself: no two step sets share recordings,
  // except dirt, which is grass's pitched down.
  for (std::size_t a = 0; a < kStepSetCount; ++a)
    for (std::size_t b = a + 1; b < kStepSetCount; ++b) {
      const bool dirt_and_grass = a == static_cast<std::size_t>(StepSet::Grass) &&
                                  b == static_cast<std::size_t>(StepSet::Dirt);
      CHECK((paths[a] == paths[b]) == dirt_and_grass);
    }
  for (const std::string &p : files) {
    CAPTURE(p);
    CHECK(audioFileReadable(p));
  }
}

TEST_CASE("audio: missing effect files stay silent and don't throw") {
  EffectPaths paths = effectPaths("no/such/dir");
  Audio audio({"no/such/file.mp3", "no/such/file.mp3"}, paths);
  audio.loadEffects();
  audio.loadEffects(); // once only
  audio.setListener({0, 64, 0}, {0, 0, -1});
  for (int i = 0; i < 40; ++i) {
    SoundEvent e;
    e.effect = static_cast<Effect>(i % kEffectCount);
    e.variant = i % 5;
    e.positional = i % 2;
    audio.play(e, 1.0f);
  }
  SoundEvent bad;
  bad.variant = 99;
  audio.play(bad, 1.0f);
  CHECK(audio.effectsPlaying() == 0u);
}

// ─── Door and gate cues ────────────────────────────────────────────────

TEST_CASE("door and gate cues: which recording, how loud and how high") {
  CueSounds cues(3);
  const glm::vec3 here{0, 64, 0}, door{3.5f, 65.0f, 0.5f};
  for (Cue c : {Cue::DoorOpen, Cue::DoorClose, Cue::GateOpen, Cue::GateClose}) {
    CAPTURE(static_cast<int>(c));
    const bool gate = c == Cue::GateOpen || c == Cue::GateClose;
    const bool open = c == Cue::DoorOpen || c == Cue::GateOpen;
    int last = -1;
    for (int i = 0; i < 50; ++i) {
      auto e = cues.sound({c, door}, here);
      REQUIRE(e);
      CHECK(e->effect == (open ? Effect::DoorOpen : Effect::DoorClose));
      CHECK(e->variant >= 0);
      CHECK(e->variant < variantCount(e->effect));
      CHECK(e->variant != last);
      last = e->variant;
      CHECK(e->positional);
      CHECK(e->position == door);
      const float pitch = gate ? CueSounds::kGatePitch : 1.0f;
      CHECK(e->pitch >= pitch * 0.95f);
      CHECK(e->pitch <= pitch * 1.05f);
      CHECK(e->volume == doctest::Approx(gate ? CueSounds::kGateVolume : 1.0f));
    }
  }
}

TEST_CASE("door cues out of earshot are dropped") {
  CueSounds cues(3);
  CHECK(cues.sound({Cue::DoorOpen, {16.0f, 64.0f, 0.0f}}, {0, 64, 0}));
  CHECK_FALSE(cues.sound({Cue::DoorOpen, {16.5f, 64.0f, 0.0f}}, {0, 64, 0}));
}

TEST_CASE("pickVariant covers every recording and never repeats") {
  std::mt19937 rng(5);
  std::set<int> seen;
  int last = -1;
  for (int i = 0; i < 200; ++i) {
    const int v = pickVariant(Effect::DoorClose, last, rng);
    CHECK(v != last);
    seen.insert(v);
    last = v;
  }
  CHECK(seen.size() == 4u);
}

// ─── Mining ────────────────────────────────────────────────────────────

TEST_CASE("every block has a mining set") {
  for (int v = 0; v <= static_cast<int>(kLastBlockType); ++v) {
    const BlockType b = static_cast<BlockType>(v);
    CAPTURE(v);
    const MineSet m = mineSet(b);
    if (b == BlockType::AIR || isLiquid(b))
      CHECK(m == MineSet::Silent);
    else CHECK(m != MineSet::Silent);
  }
  CHECK(mineSet(BlockType::STONE) == MineSet::Stone);
  CHECK(mineSet(BlockType::DIAMOND_ORE) == MineSet::Stone);
  CHECK(mineSet(BlockType::COBBLESTONE_STAIRS_E) == MineSet::Stone);
  CHECK(mineSet(BlockType::OAK_LOG) == MineSet::Wood);
  CHECK(mineSet(BlockType::PINE_SLAB) == MineSet::Wood);
  CHECK(mineSet(BlockType::DOOR_TOP_N_OPEN) == MineSet::Wood);
  CHECK(mineSet(BlockType::CHEST) == MineSet::Wood);
  CHECK(mineSet(BlockType::TORCH_E) == MineSet::Wood);
  CHECK(mineSet(BlockType::GLASS) == MineSet::Glass);
  CHECK(mineSet(BlockType::GLOWSTONE) == MineSet::Glass);
  CHECK(mineSet(BlockType::GLOW_CRYSTAL) == MineSet::Glass);
  CHECK(mineSet(BlockType::DIRT) == MineSet::Soft);
  CHECK(mineSet(BlockType::SAND) == MineSet::Soft);
  CHECK(mineSet(BlockType::OAK_LEAF) == MineSet::Soft);
  CHECK(mineSet(BlockType::SNOW) == MineSet::Soft);
  CHECK(mineSet(BlockType::BED_RED_FOOT_N) == MineSet::Soft);
  CHECK(mineSet(BlockType::POPPY) == MineSet::Soft);
}

TEST_CASE("break cues: the block's break sound, quieter for things picked at once") {
  CueSounds cues(4);
  const glm::vec3 here{0, 64, 0}, at{2.5f, 64.5f, 0.5f};
  auto broke = [&](BlockType b) { return cues.sound({Cue::BlockBreak, at, b}, here); };

  auto stone = broke(BlockType::STONE);
  REQUIRE(stone);
  CHECK(stone->effect == Effect::MineStone);
  CHECK(stone->pitch <= CueSounds::kStoneBreakPitch * 1.05f);
  CHECK(stone->volume == doctest::Approx(1.0f));
  CHECK(stone->positional);
  CHECK(stone->position == at);

  CHECK(broke(BlockType::OAK_PLANKS)->effect == Effect::BreakWood);
  CHECK(broke(BlockType::GLASS)->effect == Effect::BreakGlass);
  auto dirt = broke(BlockType::DIRT);
  CHECK(dirt->effect == Effect::BreakSoft);
  CHECK(dirt->pitch >= 0.95f);

  for (BlockType quiet : {BlockType::POPPY, BlockType::WHEAT_3, BlockType::TORCH}) {
    auto e = broke(quiet);
    REQUIRE(e);
    CHECK(e->volume == doctest::Approx(CueSounds::kQuietBreakVolume));
  }
  CHECK_FALSE(cues.sound({Cue::BlockBreak, {30, 64, 0}, BlockType::STONE}, here));
  CHECK_FALSE(broke(BlockType::AIR));
}

TEST_CASE("mining hits: at once, then every quarter second, while it breaks") {
  MiningSounds s(2);
  const MiningNow stone{{1, 64, 0}, BlockType::STONE};
  CHECK_FALSE(s.update(std::nullopt, 0.016f));

  auto first = s.update(stone, 0.016f);
  REQUIRE(first);
  CHECK(first->effect == Effect::MineStone);
  CHECK(first->volume == doctest::Approx(MiningSounds::kStoneHitVolume));
  CHECK(first->position == glm::vec3(1.5f, 64.5f, 0.5f));

  // 2.1 seconds at 50 fps: 8 more hits (at 0.25 s apart on average).
  int hits = 0, last = first->variant;
  for (int i = 0; i < 105; ++i)
    if (auto e = s.update(stone, 0.02f)) {
      ++hits;
      CHECK(e->variant != last);
      last = e->variant;
      CHECK(e->pitch >= 0.95f);
      CHECK(e->pitch <= 1.05f);
    }
  CHECK(hits == 8);

  // Another block hits at once; so does starting again after stopping.
  auto wood = s.update(MiningNow{{2, 64, 0}, BlockType::OAK_LOG}, 0.02f);
  REQUIRE(wood);
  CHECK(wood->effect == Effect::HitWood);
  CHECK(wood->volume == doctest::Approx(1.0f));
  CHECK_FALSE(s.update(std::nullopt, 0.02f));
  CHECK(s.update(stone, 0.02f));
  CHECK(s.update(MiningNow{{3, 64, 0}, BlockType::GLASS}, 0.02f)->effect == Effect::HitGlass);
  CHECK(s.update(MiningNow{{4, 64, 0}, BlockType::DIRT}, 0.02f)->effect == Effect::HitSoft);
}

TEST_CASE("place cues: the block's hit sound, lower; quiet for plants; wood for a boat") {
  CueSounds cues(6);
  const glm::vec3 here{0, 64, 0}, at{1.5f, 64.5f, 0.5f};
  auto placed = [&](BlockType b) { return cues.sound({Cue::BlockPlace, at, b}, here); };
  auto inPitch = [](const SoundEvent &e) {
    return e.pitch >= CueSounds::kPlacePitch * 0.95f && e.pitch <= CueSounds::kPlacePitch * 1.05f;
  };

  auto stone = placed(BlockType::COBBLESTONE);
  REQUIRE(stone);
  CHECK(stone->effect == Effect::MineStone);
  CHECK(stone->volume == doctest::Approx(CueSounds::kStonePlaceVolume));
  CHECK(inPitch(*stone));
  CHECK(stone->position == at);
  CHECK(stone->positional);

  auto wood = placed(BlockType::DOOR_BOTTOM_E_CLOSED);
  CHECK(wood->effect == Effect::HitWood);
  CHECK(wood->volume == doctest::Approx(1.0f));
  CHECK(placed(BlockType::GLASS)->effect == Effect::HitGlass);
  CHECK(placed(BlockType::FARMLAND_DRY)->effect == Effect::HitSoft);
  CHECK(placed(BlockType::RED_BLOCK)->effect == Effect::HitSoft);

  auto sprout = placed(BlockType::WHEAT_0);
  CHECK(sprout->effect == Effect::HitSoft);
  CHECK(sprout->volume == doctest::Approx(CueSounds::kQuietBreakVolume));
  auto torch = placed(BlockType::TORCH_W);
  CHECK(torch->effect == Effect::HitWood);
  CHECK(torch->volume == doctest::Approx(CueSounds::kQuietBreakVolume));

  auto boat = cues.sound({Cue::BoatPlace, at}, here);
  REQUIRE(boat);
  CHECK(boat->effect == Effect::HitWood);
  CHECK(inPitch(*boat));

  CHECK_FALSE(cues.sound({Cue::BlockPlace, {40, 64, 0}, BlockType::STONE}, here));
  CHECK_FALSE(placed(BlockType::AIR));

  int last = -1;
  for (int i = 0; i < 30; ++i) {
    auto e = placed(BlockType::OAK_PLANKS);
    CHECK(e->variant != last);
    last = e->variant;
  }
}

TEST_CASE("a chest creaks open and knocks shut, where it stands") {
  CueSounds cues(5);
  const glm::vec3 chest{3.5f, 65.0f, 2.5f}, here{0, 64, 0};
  for (Cue c : {Cue::ChestOpen, Cue::ChestClose}) {
    auto e = cues.sound({c, chest}, here);
    REQUIRE(e);
    CHECK(e->effect == (c == Cue::ChestOpen ? Effect::ChestOpen : Effect::ChestClose));
    CHECK(e->positional);
    CHECK(e->position == chest);
    CHECK(e->pitch >= 0.95f);
    CHECK(e->pitch <= 1.05f);
  }
  CHECK_FALSE(cues.sound({Cue::ChestOpen, {40, 64, 0}}, here)); // too far to hear
}

TEST_CASE("TNT fizzes where it was lit, and its boom carries three times as far") {
  CueSounds cues(5);
  const glm::vec3 tnt{3.5f, 65.0f, 2.5f}, here{0, 64, 0};
  auto fizz = cues.sound({Cue::TntFuse, tnt}, here);
  REQUIRE(fizz);
  CHECK(fizz->effect == Effect::Fuse);
  CHECK(fizz->positional);
  CHECK(fizz->position == tnt);

  auto boom = cues.boom(tnt, here);
  REQUIRE(boom);
  CHECK(boom->effect == Effect::Boom);
  CHECK(boom->positional);
  CHECK(boom->hearing == CueSounds::kBoomHearing);
  // Heard well past where a fizz is lost, but not forever.
  const glm::vec3 far = here + glm::vec3(40, 0, 0);
  CHECK_FALSE(cues.sound({Cue::TntFuse, far}, here));
  CHECK(cues.boom(far, here));
  CHECK_FALSE(cues.boom(here + glm::vec3(CueSounds::kBoomHearing + 1, 0, 0), here));
  // No two booms in a row the same.
  int last = cues.boom(tnt, here)->variant;
  for (int i = 0; i < 20; ++i) {
    auto b = cues.boom(tnt, here);
    CHECK(b->variant != last);
    last = b->variant;
  }
}

// ─── The sound pass ────────────────────────────────────────────────────

#include "item/item.hpp"

TEST_CASE("fights, drops, eating, the furnace and tools sound from where they happen") {
  CueSounds cues(7);
  const glm::vec3 at{3.5f, 65.0f, 2.5f}, here{0, 64, 0};
  const std::pair<Cue, Effect> map[] = {
      {Cue::Punch, Effect::Punch},         {Cue::Slash, Effect::Slash},
      {Cue::KnockOut, Effect::KnockOut},   {Cue::Hurt, Effect::KnockOut},
      {Cue::Drop, Effect::Drop},           {Cue::Eat, Effect::Eat},
      {Cue::FurnaceOpen, Effect::FurnaceOpen}, {Cue::FurnaceClose, Effect::FurnaceClose},
      {Cue::ToolSnap, Effect::ToolSnap}};
  for (auto [cue, effect] : map) {
    CAPTURE(static_cast<int>(cue));
    auto e = cues.sound({cue, at}, here);
    REQUIRE(e);
    CHECK(e->effect == effect);
    CHECK(e->positional);
    CHECK(e->position == at);
    CHECK(e->variant >= 0);
    CHECK(e->variant < variantCount(effect));
    CHECK_FALSE(cues.sound({cue, here + glm::vec3(17, 0, 0)}, here)); // too far
  }
  auto hurt = cues.sound({Cue::Hurt, at}, here);
  CHECK(hurt->volume == doctest::Approx(CueSounds::kHurtVolume));
  CHECK(hurt->pitch >= CueSounds::kHurtPitch * 0.95f);
  CHECK(hurt->pitch <= CueSounds::kHurtPitch * 1.05f);
}

TEST_CASE("eating is two bites, heard only close by") {
  CueSounds cues(8);
  const glm::vec3 here{0, 64, 0};
  auto bites = cues.sounds({Cue::Eat, here + glm::vec3(2, 0, 0)}, here);
  REQUIRE(bites.size() == 2u);
  CHECK(bites[0].delay == 0.0f);
  CHECK(bites[1].delay == doctest::Approx(CueSounds::kSecondBite));
  CHECK(bites[0].hearing == CueSounds::kEatHearing);
  CHECK(cues.sounds({Cue::Eat, here + glm::vec3(9, 0, 0)}, here).empty());
  CHECK(cues.sounds({Cue::Punch, here + glm::vec3(9, 0, 0)}, here).size() == 1u);
}

TEST_CASE("pickups and crafting play as if in your ear, wherever the cue says") {
  CueSounds cues(9);
  const glm::vec3 here{0, 64, 0};
  for (Cue c : {Cue::Pickup, Cue::PickupShiny, Cue::Craft}) {
    auto e = cues.sound({c, here + glm::vec3(100, 0, 0)}, here);
    REQUIRE(e);
    CHECK_FALSE(e->positional);
  }
  auto tick = cues.sound({Cue::Pickup, here}, here);
  CHECK(tick->effect == Effect::Pickup);
  CHECK(tick->volume == doctest::Approx(CueSounds::kPickupVolume));
  CHECK(tick->pitch >= CueSounds::kPickupPitch * 0.95f);
  CHECK(cues.sound({Cue::PickupShiny, here}, here)->effect == Effect::PickupShiny);
  auto knock = cues.sound({Cue::Craft, here}, here);
  CHECK(knock->effect == Effect::Craft);
  CHECK(knock->volume == doctest::Approx(CueSounds::kCraftVolume));
}

TEST_CASE("a level-up is in your own ears, and others hear it from further off") {
  CueSounds cues(11);
  const glm::vec3 here{0, 64, 0};
  auto own = cues.sound({Cue::LevelUp, here + glm::vec3(0, -1.6f, 0)}, here);
  REQUIRE(own);
  CHECK(own->effect == Effect::LevelUp);
  CHECK_FALSE(own->positional);
  CHECK(own->volume == doctest::Approx(1.0f));
  CHECK(own->pitch == doctest::Approx(1.0f));

  const glm::vec3 there = here + glm::vec3(20, 0, 0); // past other cues' earshot
  auto other = cues.sound({Cue::LevelUp, there}, here);
  REQUIRE(other);
  CHECK(other->positional);
  CHECK(other->position == there);
  CHECK(other->hearing == CueSounds::kLevelUpHearing);
  CHECK_FALSE(cues.sound({Cue::LevelUp, here + glm::vec3(CueSounds::kLevelUpHearing + 1, 0, 0)}, here));
}

TEST_CASE("enchanting shimmers in your own ear, in tune, under a level-up") {
  CueSounds cues(13);
  const glm::vec3 here{0, 64, 0};
  std::set<int> variants;
  int last = -1;
  for (int i = 0; i < 40; ++i) {
    auto e = cues.sound({Cue::Enchanted, here + glm::vec3(100, 0, 0)}, here);
    REQUIRE(e);
    CHECK(e->effect == Effect::Enchanted);
    CHECK_FALSE(e->positional);
    CHECK(e->position == here);
    CHECK(e->volume == doctest::Approx(CueSounds::kEnchantedVolume));
    CHECK(e->pitch == doctest::Approx(1.0f)); // no wobble
    CHECK(e->variant != last);
    variants.insert(last = e->variant);
  }
  CHECK(variants.size() == 3u);
}

TEST_CASE("Frost's chill sounds where the creature is, just after the hit") {
  CueSounds cues(14);
  const glm::vec3 here{0, 64, 0}, at{3, 64, 0};
  std::set<int> variants;
  for (int i = 0; i < 40; ++i) {
    auto e = cues.sound({Cue::Chill, at}, here);
    REQUIRE(e);
    CHECK(e->effect == Effect::Chill);
    CHECK(e->positional);
    CHECK(e->position == at);
    CHECK(e->volume == doctest::Approx(CueSounds::kChillVolume));
    CHECK(e->delay == doctest::Approx(CueSounds::kChillDelay));
    CHECK(e->pitch >= 0.95f);
    CHECK(e->pitch <= 1.05f);
    variants.insert(e->variant);
  }
  CHECK(variants.size() == 3u);
  CHECK_FALSE(cues.sound({Cue::Chill, here + glm::vec3(17, 0, 0)}, here)); // out of earshot
}

TEST_CASE("a bucket splashes where the water is") {
  CueSounds cues(16);
  const glm::vec3 here{0, 64, 0}, at{3, 64, 0};
  auto e = cues.sound({Cue::Splash, at}, here);
  REQUIRE(e);
  CHECK(e->effect == Effect::Splash);
  CHECK(e->positional);
  CHECK(e->position == at);
  CHECK_FALSE(cues.sound({Cue::Splash, here + glm::vec3(17, 0, 0)}, here)); // out of earshot
}

TEST_CASE("Storm's zap sounds where the lightning lands, and two aren't one loud crack") {
  CueSounds cues(15);
  const glm::vec3 here{0, 64, 0}, at{3, 64, 0};
  std::set<int> variants;
  std::set<float> delays;
  int last = -1;
  for (int i = 0; i < 40; ++i) {
    auto e = cues.sound({Cue::Zap, at}, here);
    REQUIRE(e);
    CHECK(e->effect == Effect::Zap);
    CHECK(e->positional);
    CHECK(e->position == at);
    CHECK(e->volume == doctest::Approx(CueSounds::kZapVolume));
    CHECK(e->delay >= CueSounds::kZapDelay);
    CHECK(e->delay <= CueSounds::kZapDelay + CueSounds::kZapSpread);
    CHECK(e->pitch >= 0.95f);
    CHECK(e->pitch <= 1.05f);
    CHECK(e->variant != last);
    variants.insert(last = e->variant);
    delays.insert(e->delay);
  }
  CHECK(variants.size() == 3u);
  CHECK(delays.size() > 10u);
  CHECK_FALSE(cues.sound({Cue::Zap, here + glm::vec3(17, 0, 0)}, here)); // out of earshot
}

TEST_CASE("the XP blip is quiet, in your ear, and not quite the same pitch twice") {
  CueSounds cues(12);
  const glm::vec3 here{0, 64, 0};
  std::set<float> pitches;
  for (int i = 0; i < 20; ++i) {
    auto e = cues.sound({Cue::XpGain, here + glm::vec3(100, 0, 0)}, here);
    REQUIRE(e);
    CHECK(e->effect == Effect::XpGain);
    CHECK_FALSE(e->positional);
    CHECK(e->volume == doctest::Approx(CueSounds::kXpGainVolume));
    CHECK(e->pitch >= 0.92f);
    CHECK(e->pitch <= 1.08f);
    pitches.insert(e->pitch);
  }
  CHECK(pitches.size() > 1u);
}

TEST_CASE("gems, raw gold and ingots are shiny; nothing else is") {
  std::set<ItemId> shiny;
  for (uint32_t i = 0; i <= 0xFFFF; ++i)
    if (isValidItem(static_cast<ItemId>(i)) && isShiny(static_cast<ItemId>(i)))
      shiny.insert(static_cast<ItemId>(i));
  CHECK(shiny == std::set<ItemId>{ItemId::DIAMOND, ItemId::EMERALD, ItemId::RUBY,
                                  ItemId::RAW_GOLD, ItemId::IRON_INGOT,
                                  ItemId::COPPER_INGOT, ItemId::GOLD_INGOT});
}

TEST_CASE("the inventory rustles and the journal opens, shuts and turns its pages") {
  UiSounds ui(10);
  auto effects = [](const std::vector<SoundEvent> &evs) {
    std::vector<Effect> out;
    for (const SoundEvent &e : evs) {
      CHECK_FALSE(e.positional);
      out.push_back(e.effect);
    }
    return out;
  };
  using V = std::vector<Effect>;
  CHECK(ui.update({}).empty()); // nothing open, nothing changed
  CHECK(effects(ui.update({true, false, 0})) == V{Effect::BagOpen});
  CHECK(ui.update({true, false, 0}).empty());
  CHECK(effects(ui.update({false, false, 0})) == V{Effect::BagClose});

  CHECK(effects(ui.update({false, true, 3})) == V{Effect::BookOpen}); // no page turn too
  CHECK(effects(ui.update({false, true, 4})) == V{Effect::PageTurn});
  CHECK(ui.update({false, true, 4}).empty());
  int last = -1;
  for (int p = 5; p < 25; ++p) {
    auto e = ui.update({false, true, p});
    REQUIRE(e.size() == 1u);
    CHECK(e[0].variant != last); // never the same rustle twice
    last = e[0].variant;
  }
  CHECK(effects(ui.update({false, false, 0})) == V{Effect::BookClose});
  CHECK(ui.update({false, false, 7}).empty()); // a page change with the book shut
}
