#include "render/viewmodel.hpp"
#include "block/block_data.hpp"
#include "item/tools.hpp"
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace {

constexpr float kPi = 3.14159265358979f;

glm::mat4 rotate(float degrees, glm::vec3 axis) {
  return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), axis);
}
glm::mat4 move(float x, float y, float z) {
  return glm::translate(glm::mat4(1.0f), glm::vec3(x, y, z));
}

float wrapDegrees(float d) {
  d = std::fmod(d + 180.0f, 360.0f);
  return (d < 0 ? d + 360.0f : d) - 180.0f;
}

} // namespace

HeldShape heldShape(ItemId id) {
  if (!isValidItem(id)) return HeldShape::None;
  const std::optional<BlockType> places = itemDef(id).places;
  return places && !hasFlatIcon(*places) ? HeldShape::Block : HeldShape::Flat;
}

HeldPose heldPose(ItemId id) {
  switch (heldShape(id)) {
  case HeldShape::None: return HeldPose::Empty;
  case HeldShape::Block: return HeldPose::Block;
  case HeldShape::Flat: break;
  }
  if (id == ItemId::BOW) return HeldPose::Bow;
  if (itemDef(id).places) return HeldPose::Upright; // a torch, a flower
  if (toolOf(id).kind != ToolKind::None || id == ItemId::FISHING_ROD || id == ItemId::STICKS ||
      id == ItemId::BONE || id == ItemId::ARROW)
    return HeldPose::Tool;
  return HeldPose::Morsel;
}

SwingStyle swingStyle(ItemId id) {
  if (!isValidItem(id)) return SwingStyle::Punch;
  if (toolOf(id).kind == ToolKind::Sword) return SwingStyle::Slash;
  return heldPose(id) == HeldPose::Tool ? SwingStyle::Chop : SwingStyle::Jab;
}

glm::mat4 armTransform(float swing, float equip, SwingStyle style) {
  swing = std::clamp(swing, 0.0f, 1.0f);
  equip = std::clamp(equip, 0.0f, 1.0f);
  const float root = std::sqrt(swing);
  const float there = std::sin(root * kPi), across = std::sin(swing * kPi);
  // At rest: the grip is low on the right, a little way in front; lowered, it
  // dips out of the bottom of the screen.
  const glm::mat4 rest = move(0.46f, -0.35f - (1.0f - equip) * 0.6f, -0.72f);
  if (style == SwingStyle::Chop) {
    // Up and back, then down and forward into what's being dug.
    glm::mat4 m = move(-0.20f * there, 0.16f * std::sin(root * 2.0f * kPi), -0.10f * across);
    m *= rest;
    m *= rotate(std::sin(swing * 2.0f * kPi) * 18.0f - across * 38.0f, {1, 0, 0});
    return m * rotate(there * 12.0f, {0, 0, 1});
  }
  if (style == SwingStyle::Jab) {
    glm::mat4 m = move(-0.24f * there, 0.14f * there, -0.20f * across);
    m *= rest;
    return m * rotate(there * -25.0f, {1, 0, 0}) * rotate(there * 20.0f, {0, 1, 0});
  }
  if (style == SwingStyle::Punch) {
    // The arm keeps its slant, so it's the hand you see and not the sleeve.
    glm::mat4 m = move(-0.27f * there, 0.10f * there, -0.16f * across);
    m *= rest;
    return m * rotate(there * 10.0f, {1, 0, 0}) * rotate(there * -8.0f, {0, 1, 0});
  }
  // A slash: the swing carries the hand in towards the middle and away, then back.
  glm::mat4 m = move(-0.4f * there, 0.2f * std::sin(root * 2.0f * kPi), -0.2f * across);
  m *= rest;
  // The blade sweeps over to the left and forward, keeping its flat to you.
  m *= rotate(std::sin(swing * swing * kPi) * 20.0f, {0, 1, 0});
  m *= rotate(there * 45.0f, {0, 0, 1});
  return m * rotate(there * -30.0f, {1, 0, 0});
}

glm::mat4 forearmDisplay() {
  const glm::vec3 back = glm::normalize(glm::vec3(0.50f, -0.46f, 0.74f));
  const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), back));
  const glm::vec3 up = glm::cross(back, side);
  const glm::mat4 arm(glm::vec4(side, 0.0f), glm::vec4(up, 0.0f), glm::vec4(back, 0.0f),
                      glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
  return arm * rotate(32.0f, {0, 0, 1}); // rolled, so the back of the hand faces you
}

glm::mat4 handheldDisplayFor(ItemId id) {
  switch (heldPose(id)) {
  case HeldPose::Bow: return bowDisplay();
  case HeldPose::Morsel: { // held up in the fingers, facing you
    glm::mat4 m = move(-0.02f, 0.06f, -0.03f) * rotate(-28.0f, {0, 1, 0});
    m *= rotate(-14.0f, {1, 0, 0});
    m = glm::scale(m, glm::vec3(id == ItemId::WATERING_CAN || isBucket(id) ? 0.42f : 0.36f));
    return m * move(-0.5f, -0.40f, 0.0f);
  }
  case HeldPose::Upright: { // stood up out of the fist
    glm::mat4 m = rotate(-25.0f, {0, 1, 0}) * rotate(-18.0f, {1, 0, 0}) * rotate(10.0f, {0, 0, 1});
    m = glm::scale(m, glm::vec3(0.46f));
    return m * move(-0.5f, -0.22f, 0.0f);
  }
  default: return handheldDisplay();
  }
}

glm::mat4 blockDisplay() {
  glm::mat4 m = move(-0.02f, 0.10f, -0.05f);
  m *= rotate(12.0f, {1, 0, 0});
  m *= rotate(45.0f, {0, 1, 0});
  m *= glm::scale(glm::mat4(1.0f), glm::vec3(0.26f));
  return m * move(-0.5f, -0.5f, -0.5f);
}

glm::mat4 handheldDisplay() {
  // Held by the handle (the picture's lower left corner), its head up and
  // forward, leaning in toward the middle of the view, turned so it's seen
  // at a slant.
  glm::mat4 m = rotate(-48.0f, {0, 1, 0});
  m *= rotate(-18.0f, {1, 0, 0});
  m *= rotate(68.0f, {0, 0, 1});
  m = glm::scale(m, glm::vec3(0.56f));
  return m * move(-0.2f, -0.2f, 0.0f);
}

glm::mat4 bowDisplay() {
  // Turned part of the way to the aim, so its curve still shows. Half as
  // thick as other items, or its string would look like a plank.
  glm::mat4 m = move(-0.06f, 0.085f, 0.0f) * rotate(34.0f, {0, 1, 0});
  m *= rotate(-8.0f, {1, 0, 0});
  m = glm::scale(m, glm::vec3(0.46f, 0.46f, 0.23f));
  return m * move(-0.5f, -0.5f, 0.0f);
}

void Viewmodel::swing() {
  if (!swinging_ || swing_t_ >= kSwingSeconds * 0.5f) {
    swinging_ = true;
    swing_t_ = 0.0f;
    ++swing_count_;
  }
}

void Viewmodel::eat() {
  if (!eating()) eat_t_ = 0.0f;
}

void Viewmodel::update(float dt, ItemId held, float yaw, float pitch, float speed, bool bobbing) {
  dt = std::clamp(dt, 0.0f, 0.1f);

  if (swinging_) {
    swing_t_ += dt;
    if (swing_t_ >= kSwingSeconds) {
      swinging_ = false;
      swing_t_ = 0.0f;
    }
  }

  if (eating()) {
    eat_t_ += dt;
    if (eat_t_ >= kEatSeconds) eat_t_ = -1.0f;
  }

  // Lower the old item, swap it, raise the new one. Food being eaten stays up.
  const float target = shown_ == held || eating() ? 1.0f : 0.0f;
  const float step = kEquipPerSecond * dt;
  equip_ += std::clamp(target - equip_, -step, step);
  if (equip_ <= 0.0f && shown_ != held && !eating()) shown_ = held;

  // The bob eases in as you start walking, out as you stop; one stride is
  // about a block and a half.
  const float strength = bobbing ? std::min(0.1f, speed * 0.05f) : 0.0f;
  bob_ += (strength - bob_) * (1.0f - std::pow(0.5f, dt * 20.0f));
  bob_phase_ += speed * dt * 0.6f;

  // The hand trails behind where you look and catches up: what's left of
  // each turn fades out, a little less than half a tick at a time.
  if (!looked_) {
    prev_yaw_ = yaw;
    prev_pitch_ = pitch;
    looked_ = true;
  }
  const float fade = std::pow(0.5f, dt * 20.0f);
  sway_yaw_ = (sway_yaw_ + wrapDegrees(yaw - prev_yaw_)) * fade;
  sway_pitch_ = (sway_pitch_ + (pitch - prev_pitch_)) * fade;
  prev_yaw_ = yaw;
  prev_pitch_ = pitch;
}

glm::mat4 Viewmodel::hand() const {
  const float phase = -bob_phase_ * kPi;
  glm::mat4 m = move(std::sin(phase) * bob_ * 0.5f, -std::abs(std::cos(phase) * bob_), 0.0f);
  m *= rotate(std::sin(phase) * bob_ * 3.0f, {0, 0, 1});
  m *= rotate(std::abs(std::cos(phase - 0.2f) * bob_) * 5.0f, {1, 0, 0});
  // Trailing the look: turn the other way, a tenth as far. (Looking up
  // lowers the hand, since pitch is positive up here.)
  m *= rotate(-sway_pitch_ * 0.1f, {1, 0, 0});
  m *= rotate(sway_yaw_ * 0.1f, {0, 1, 0});
  // Eating: in to the middle and up to the mouth, nodding with each bite.
  if (eating()) {
    const float t = eat_t_ / kEatSeconds;
    const float in = std::clamp(std::min(t, 1.0f - t) * 4.0f, 0.0f, 1.0f);
    const float ease = in * in * (3.0f - 2.0f * in);
    const float bite = std::abs(std::sin(eat_t_ * 18.0f));
    m *= move(-0.34f * ease, (0.14f + 0.035f * bite) * ease, 0.10f * ease);
  }
  // A bare arm comes further in, where it can be seen.
  if (shown_ == ItemId::NONE) m *= move(-0.08f, 0.11f, -0.03f);
  // A bow drawn is held up toward the middle, and trembles at full draw.
  const float shake = draw_ >= 1.0f ? 0.004f * std::sin(bob_phase_ * 90.0f + draw_ * 40.0f) : 0.0f;
  const float draw = shown_ == ItemId::BOW ? draw_ : 0.0f;
  m *= move(-0.24f * draw + shake, 0.11f * draw, 0.06f * draw);
  return m * armTransform(swingProgress(), equip_, swingStyle(shown_));
}
