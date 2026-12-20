// Feats as pure functions, and Spring Step's jump against a fence.
#include "doctest/doctest.h"
#include "block/fence.hpp"
#include "core/constants.hpp"
#include "player/player.hpp"
#include "progress/feats.hpp"
#include "test_util.hpp"
#include "vitals/vitals.hpp"
#include "world/world.hpp"
#include <algorithm>
#include <string>

namespace {

constexpr Feat kAll[] = {Feat::Prospector,  Feat::GreenThumb,    Feat::SpringStep,
                         Feat::Otter,       Feat::MonsterHunter, Feat::ThickHide};

constexpr float kDt = 1.0f / 60.0f;
constexpr int kBase = 200;

struct Floor {
  World world;
  Floor() {
    world.loadChunkSync(0, 0);
    fill(world, {2, kBase, 2}, {13, kBase, 13}, BlockType::STONE);
  }
};

// How high above the floor the feet get in one jump from standing.
float apex(float scale) {
  Floor f;
  Player p({8.5f, kBase + 1.0f, 8.5f});
  p.setJumpScale(scale);
  auto step = [&](bool jump) {
    PlayerInput in;
    in.jump = jump;
    p.processKeyboard(kDt, in);
    p.update(kDt, &f.world);
  };
  for (int i = 0; i < 10; ++i) step(false);
  const float ground = p.getPosition().y;
  float top = ground;
  step(true);
  for (int i = 0; i < 90; ++i) {
    step(false);
    top = std::max(top, p.getPosition().y);
  }
  return top - ground;
}

} // namespace

TEST_CASE("feats come in three pairs, at levels 5, 10 and 15") {
  static_assert(std::size(kAll) == kFeatCount);
  for (int i = 0; i < kFeatCount; ++i) {
    CAPTURE(i);
    CHECK(featTier(kAll[i]) == i / 2);
    CHECK(featBit(kAll[i]) == 1 << i);
    CHECK_FALSE(featName(kAll[i]).empty());
    CHECK_FALSE(featText(kAll[i]).empty());
  }
  CHECK(tierLevel(0) == 5);
  CHECK(tierLevel(1) == 10);
  CHECK(tierLevel(2) == 15);
  CHECK(featName(Feat::SpringStep) == "Spring Step");
  CHECK(featName(Feat::ThickHide) == "Thick Hide");
}

TEST_CASE("choosing a feat replaces only the other of its pair") {
  uint8_t picks = chooseFeat(0, Feat::Prospector);
  CHECK(picks == featBit(Feat::Prospector));
  picks = chooseFeat(picks, Feat::Otter);
  picks = chooseFeat(picks, Feat::ThickHide);
  picks = chooseFeat(picks, Feat::GreenThumb);
  CHECK(picks == (featBit(Feat::GreenThumb) | featBit(Feat::Otter) | featBit(Feat::ThickHide)));
  CHECK(chooseFeat(picks, Feat::GreenThumb) == picks);
}

TEST_CASE("a feat works only when picked and the level is reached") {
  for (Feat f : kAll) {
    const int need = tierLevel(featTier(f));
    CHECK(hasFeat(featBit(f), need, f));
    CHECK_FALSE(hasFeat(featBit(f), need - 1, f));
    CHECK_FALSE(hasFeat(0, kMaxLevel, f));
  }
}

TEST_CASE("a feat is waiting while a reached pair has no pick") {
  CHECK_FALSE(featWaiting(0, 4));
  CHECK(featWaiting(0, 5));
  CHECK_FALSE(featWaiting(featBit(Feat::GreenThumb), 9));
  CHECK(featWaiting(featBit(Feat::GreenThumb), 10));
  const uint8_t two = featBit(Feat::Prospector) | featBit(Feat::Otter);
  CHECK_FALSE(featWaiting(two, 14));
  CHECK(featWaiting(two, 15));
  CHECK_FALSE(featWaiting(two | featBit(Feat::MonsterHunter), kMaxLevel));
}

TEST_CASE("thick hide makes each armor point cover a third more") {
  CHECK(hideCover(90) == 120);
  CHECK(hideCover(armorCover(15)) == 166);
}

TEST_CASE("an otter's breath lasts half as long again, and keeps to after a respawn") {
  auto breathAfter = [](Vitals &v, int ms) {
    Activity under;
    under.eyes_underwater = true;
    for (int t = 0; t < ms; t += 50) v.tick(50, under, false);
    return v.breath();
  };
  const int ms = Vitals::kBreathDrainMs * 6;
  Vitals plain, otter;
  otter.setBreathPercent(kOtterBreathPercent);
  CHECK(breathAfter(plain, ms) == Vitals::kBreathMax - 6);
  CHECK(breathAfter(otter, ms) == Vitals::kBreathMax - 4);
  otter.reset();
  CHECK(breathAfter(otter, ms) == Vitals::kBreathMax - 4);
}

TEST_CASE("spring step jumps higher, but not as high as a fence") {
  const float plain = apex(1.0f), sprung = apex(kSpringJump);
  CHECK(sprung > plain + 0.1f);
  CHECK(sprung < kFenceHeight);
  const float speed = kPlayerJumpStrength * kSpringJump;
  CHECK(sprung == doctest::Approx(speed * speed / (2.0f * -kGravityForce)).epsilon(0.1));
}

TEST_CASE("spring step can't get you over a fence, however you take it") {
  for (bool sprint : {false, true})
    for (float start : {7.5f, 8.0f, 8.5f, 9.0f, 9.5f, 11.0f}) {
      CAPTURE(sprint);
      CAPTURE(start);
      Floor f;
      fill(f.world, {2, kBase + 1, 6}, {13, kBase + 1, 6}, BlockType::OAK_FENCE);
      Player p({8.5f, kBase + 1.0f, start});
      p.setJumpScale(kSpringJump);
      PlayerInput in;
      in.forward = true; // the camera faces -Z
      in.jump = true;
      in.sprint = sprint;
      for (int i = 0; i < 300; ++i) {
        p.processKeyboard(kDt, in);
        p.update(kDt, &f.world);
      }
      CHECK(p.getPosition().z > 6.5f);
    }
}
