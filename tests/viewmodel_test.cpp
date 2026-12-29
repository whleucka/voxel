#include "doctest/doctest.h"
#include "item/tools.hpp"
#include "render/viewmodel.hpp"
#include <glm/gtc/matrix_transform.hpp>

namespace {

const ItemId kSword = toolItem(ToolKind::Sword, Tier::Iron);
const ItemId kPick = toolItem(ToolKind::Pickaxe, Tier::Stone);

// Run a viewmodel for a while at a steady pace.
void run(Viewmodel &vm, float seconds, ItemId held, float speed = 0.0f, bool bobbing = true,
         float yaw = 0.0f, float pitch = 0.0f) {
  for (float t = 0; t < seconds; t += 1.0f / 60.0f) vm.update(1.0f / 60.0f, held, yaw, pitch, speed, bobbing);
}

// Where a point of the item's picture ends up in view space.
glm::vec3 at(const glm::mat4 &hand, glm::vec2 sprite) {
  return glm::vec3(hand * handheldDisplay() * glm::vec4(sprite.x, sprite.y, 0.0f, 1.0f));
}

// Is a view-space point inside the picture, for a 70 degree, 16:9 view?
bool onScreen(glm::vec3 p) {
  const glm::vec4 c = glm::perspective(glm::radians(70.0f), 16.0f / 9.0f, 0.05f, 10.0f) *
                      glm::vec4(p, 1.0f);
  return c.w > 0 && std::abs(c.x / c.w) <= 1.0f && std::abs(c.y / c.w) <= 1.0f;
}

} // namespace

TEST_CASE("tools, food and the like are held flat, blocks as a cube, and a bare hand not at all") {
  for (int kind = 1; kind <= 5; ++kind)
    CHECK(heldShape(toolItem(static_cast<ToolKind>(kind), Tier::Wood)) == HeldShape::Flat);
  CHECK(heldShape(ItemId::FISHING_ROD) == HeldShape::Flat);
  CHECK(heldShape(ItemId::WATERING_CAN) == HeldShape::Flat);
  CHECK(heldShape(ItemId::COAL) == HeldShape::Flat);
  CHECK(heldShape(ItemId::BREAD) == HeldShape::Flat);
  CHECK(heldShape(itemForBlock(BlockType::DIRT)) == HeldShape::Block);
  CHECK(heldShape(itemForBlock(BlockType::STONE)) == HeldShape::Block);
  // A block drawn as a flat picture (a torch) is held like one.
  CHECK(heldShape(itemForBlock(BlockType::TORCH)) == HeldShape::Flat);
  CHECK(heldShape(ItemId::NONE) == HeldShape::None);
  CHECK(heldShape(static_cast<ItemId>(60000)) == HeldShape::None);
  CHECK(heldInHand(ItemId::BREAD));
  CHECK_FALSE(heldInHand(ItemId::NONE));
}

TEST_CASE("a held block is a small cube just above and in front of the grip, in view") {
  const glm::mat4 hand = armTransform(0.0f, 1.0f);
  const glm::mat4 m = hand * blockDisplay();
  const glm::vec3 centre = glm::vec3(m * glm::vec4(0.5f, 0.5f, 0.5f, 1.0f));
  CHECK(centre.z < -0.3f);
  CHECK(centre.x > 0.0f); // the right
  CHECK(onScreen(centre));
  for (float x : {0.0f, 1.0f})
    for (float y : {0.0f, 1.0f})
      for (float z : {0.0f, 1.0f}) CHECK(onScreen(glm::vec3(m * glm::vec4(x, y, z, 1.0f))));
  // Sized like a block in a hand, not a boulder.
  const float edge = glm::length(glm::vec3(m * glm::vec4(1, 0, 0, 1)) - glm::vec3(m * glm::vec4(0, 0, 0, 1)));
  CHECK(edge > 0.25f);
  CHECK(edge < 0.45f);
}

TEST_CASE("at rest the item stands at the lower right, wholly in view") {
  const glm::mat4 hand = armTransform(0.0f, 1.0f);
  const glm::vec3 handle = at(hand, {0.2f, 0.2f}), tip = at(hand, {0.8f, 0.8f});
  // In front of the camera, on the right, with the tip higher than the handle.
  CHECK(handle.z < -0.1f);
  CHECK(handle.x > 0.0f);
  CHECK(handle.y < 0.0f);
  CHECK(tip.y > handle.y);
  for (glm::vec2 corner : {glm::vec2(0.2f, 0.2f), glm::vec2(0.5f, 0.5f), glm::vec2(0.8f, 0.8f)})
    CHECK(onScreen(at(hand, corner)));
}

TEST_CASE("lowering takes the item out of the bottom of the view") {
  const glm::vec3 raised = at(armTransform(0.0f, 1.0f), {0.5f, 0.5f});
  const glm::vec3 lowered = at(armTransform(0.0f, 0.0f), {0.5f, 0.5f});
  CHECK(lowered.y < raised.y - 0.4f);
  CHECK_FALSE(onScreen(lowered));
  // And it goes smoothly between.
  CHECK(at(armTransform(0.0f, 0.5f), {0.5f, 0.5f}).y < raised.y);
  CHECK(at(armTransform(0.0f, 0.5f), {0.5f, 0.5f}).y > lowered.y);
}

TEST_CASE("a swing starts and ends at rest, and sweeps in between") {
  const glm::mat4 rest = armTransform(0.0f, 1.0f);
  const glm::mat4 end = armTransform(1.0f, 1.0f);
  for (int c = 0; c < 4; ++c)
    for (int r = 0; r < 4; ++r) CHECK(end[c][r] == doctest::Approx(rest[c][r]).epsilon(1e-4));
  // Halfway it has moved well away from where it rests, and stays in view.
  const glm::vec3 a = at(rest, {0.5f, 0.5f}), mid = at(armTransform(0.5f, 1.0f), {0.5f, 0.5f});
  CHECK(glm::distance(a, mid) > 0.2f);
  for (float s = 0.0f; s <= 1.0f; s += 0.1f)
    CHECK(onScreen(at(armTransform(s, 1.0f), {0.5f, 0.5f})));
}

TEST_CASE("a swing runs for its time and then stops") {
  Viewmodel vm;
  run(vm, 1.0f, kSword); // raised
  CHECK_FALSE(vm.swinging());
  CHECK(vm.swingProgress() == 0.0f);
  vm.swing();
  CHECK(vm.swinging());
  run(vm, kSwingSeconds * 0.5f, kSword);
  CHECK(vm.swingProgress() == doctest::Approx(0.5f).epsilon(0.1));
  run(vm, kSwingSeconds, kSword);
  CHECK_FALSE(vm.swinging());
  CHECK(vm.swingProgress() == 0.0f);
}

TEST_CASE("a second click mid-swing restarts it only past the halfway") {
  Viewmodel vm;
  run(vm, 1.0f, kSword);
  vm.swing();
  run(vm, kSwingSeconds * 0.25f, kSword);
  const float early = vm.swingProgress();
  vm.swing(); // too soon: carries on
  CHECK(vm.swingProgress() == doctest::Approx(early));
  run(vm, kSwingSeconds * 0.4f, kSword);
  const float late = vm.swingProgress();
  CHECK(late > 0.5f);
  vm.swing(); // far enough along: starts again
  CHECK(vm.swingProgress() < late);
  CHECK(vm.swinging());
}

TEST_CASE("changing item lowers the old one, swaps, and raises the new") {
  Viewmodel vm;
  CHECK(vm.shown() == ItemId::NONE);
  run(vm, 1.0f, kSword);
  CHECK(vm.shown() == kSword);
  CHECK(vm.equip() == doctest::Approx(1.0f));

  // Part way through the change: the old item is still the one on show.
  for (int i = 0; i < 3; ++i) vm.update(1.0f / 60.0f, kPick, 0, 0, 0, true);
  CHECK(vm.shown() == kSword);
  CHECK(vm.equip() < 1.0f);

  run(vm, 0.2f, kPick);
  // It's been swapped by now, and goes on rising.
  CHECK(vm.shown() == kPick);
  run(vm, 1.0f, kPick);
  CHECK(vm.equip() == doctest::Approx(1.0f));
}

TEST_CASE("the first item you hold is raised, not just there") {
  Viewmodel vm;
  vm.update(1.0f / 60.0f, kSword, 0, 0, 0, true);
  CHECK(vm.equip() < 1.0f);
  run(vm, 1.0f, kSword);
  CHECK(vm.equip() == doctest::Approx(1.0f));
}

TEST_CASE("nothing in hand lowers whatever was there") {
  Viewmodel vm;
  run(vm, 1.0f, kSword);
  run(vm, 1.0f, ItemId::NONE);
  CHECK(vm.shown() == ItemId::NONE);
}

TEST_CASE("walking bobs the hand; standing still, or bobbing off, doesn't") {
  auto sway = [](bool bobbing, float speed) {
    Viewmodel vm;
    run(vm, 1.0f, kSword, speed, bobbing);
    float lo = 9, hi = -9;
    for (int i = 0; i < 120; ++i) {
      vm.update(1.0f / 60.0f, kSword, 0, 0, speed, bobbing);
      const float y = glm::vec3(vm.hand() * glm::vec4(0, 0, 0, 1)).y;
      lo = std::min(lo, y);
      hi = std::max(hi, y);
    }
    return hi - lo;
  };
  CHECK(sway(true, 4.3f) > 0.02f);
  CHECK(sway(true, 0.0f) < 1e-4f);
  CHECK(sway(false, 4.3f) < 1e-4f);
}

TEST_CASE("the hand trails a turn, then catches up") {
  Viewmodel vm;
  run(vm, 1.0f, kSword);
  const glm::mat4 still = vm.hand();
  // Turn right quickly.
  float yaw = 0;
  for (int i = 0; i < 6; ++i) vm.update(1.0f / 60.0f, kSword, yaw += 8.0f, 0, 0, true);
  const glm::mat4 turning = vm.hand();
  CHECK(glm::distance(glm::vec3(still * glm::vec4(0, 0, -1, 1)),
                      glm::vec3(turning * glm::vec4(0, 0, -1, 1))) > 1e-3f);
  // Stop turning: it settles back.
  for (int i = 0; i < 120; ++i) vm.update(1.0f / 60.0f, kSword, yaw, 0, 0, true);
  const glm::mat4 settled = vm.hand();
  for (int c = 0; c < 4; ++c)
    for (int r = 0; r < 4; ++r) CHECK(settled[c][r] == doctest::Approx(still[c][r]).epsilon(1e-3));
}

TEST_CASE("turning across the 180 degree seam doesn't make the hand spin") {
  Viewmodel vm;
  run(vm, 1.0f, kSword, 0, true, 179.0f);
  const glm::mat4 before = vm.hand();
  vm.update(1.0f / 60.0f, kSword, -179.0f, 0, 0, true); // two degrees round, not 358
  const glm::mat4 after = vm.hand();
  for (int c = 0; c < 4; ++c)
    for (int r = 0; r < 4; ++r) CHECK(after[c][r] == doctest::Approx(before[c][r]).epsilon(0.05));
}

TEST_CASE("a long frame can't throw the animation") {
  Viewmodel vm;
  vm.swing();
  vm.update(5.0f, kSword, 0, 0, 100.0f, true); // a hitch: capped
  CHECK(vm.swingProgress() <= 1.0f);
  CHECK(vm.equip() >= 0.0f);
  CHECK(vm.equip() <= 1.0f);
  for (int c = 0; c < 4; ++c)
    for (int r = 0; r < 4; ++r) CHECK(std::isfinite(vm.hand()[c][r]));
}

TEST_CASE("each kind of item has its own way of being held and swung") {
  CHECK(heldPose(ItemId::NONE) == HeldPose::Empty);
  CHECK(heldPose(kSword) == HeldPose::Tool);
  CHECK(heldPose(ItemId::FISHING_ROD) == HeldPose::Tool);
  CHECK(heldPose(ItemId::BOW) == HeldPose::Bow);
  CHECK(heldPose(ItemId::BREAD) == HeldPose::Morsel);
  CHECK(heldPose(itemForBlock(BlockType::TORCH)) == HeldPose::Upright);
  CHECK(heldPose(itemForBlock(BlockType::DIRT)) == HeldPose::Block);
  CHECK(swingStyle(kSword) == SwingStyle::Slash);
  CHECK(swingStyle(kPick) == SwingStyle::Chop);
  CHECK(swingStyle(ItemId::NONE) == SwingStyle::Punch);
  CHECK(swingStyle(ItemId::BREAD) == SwingStyle::Jab);
}

TEST_CASE("every swing starts and ends at rest, and stays in view") {
  for (SwingStyle style : {SwingStyle::Slash, SwingStyle::Chop, SwingStyle::Jab, SwingStyle::Punch}) {
    CAPTURE(static_cast<int>(style));
    const glm::mat4 rest = armTransform(0.0f, 1.0f, style);
    const glm::mat4 end = armTransform(1.0f, 1.0f, style);
    for (int c = 0; c < 4; ++c)
      for (int r = 0; r < 4; ++r) CHECK(end[c][r] == doctest::Approx(rest[c][r]).epsilon(1e-4));
    for (float s = 0.0f; s <= 1.0f; s += 0.1f)
      CHECK(onScreen(at(armTransform(s, 1.0f, style), {0.5f, 0.5f})));
  }
}

TEST_CASE("eating keeps the food up until it's done, even the last of it") {
  Viewmodel vm;
  run(vm, 1.0f, ItemId::BREAD);
  const float rest = glm::vec3(vm.hand() * glm::vec4(0, 0, 0, 1)).x;
  vm.eat();
  run(vm, kEatSeconds * 0.5f, ItemId::NONE); // that was the last slice
  CHECK(vm.eating());
  CHECK(vm.shown() == ItemId::BREAD);
  CHECK(glm::vec3(vm.hand() * glm::vec4(0, 0, 0, 1)).x < rest - 0.2f); // in to the mouth
  run(vm, 1.0f, ItemId::NONE);
  CHECK_FALSE(vm.eating());
  CHECK(vm.shown() == ItemId::NONE);
}
