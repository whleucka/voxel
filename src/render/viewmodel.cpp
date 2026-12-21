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

glm::mat4 armTransform(float swing, float equip) {
  swing = std::clamp(swing, 0.0f, 1.0f);
  equip = std::clamp(equip, 0.0f, 1.0f);
  const float root = std::sqrt(swing);
  // The swing carries the hand in towards the middle and away, then back.
  glm::mat4 m = move(-0.4f * std::sin(root * kPi), 0.2f * std::sin(root * 2.0f * kPi),
                     -0.2f * std::sin(swing * kPi));
  // At rest: the grip is low on the right, a little way in front; lowered, it
  // dips out of the bottom of the screen.
  m *= move(0.42f, -0.30f - (1.0f - equip) * 0.6f, -0.62f);
  // And the chop: the wrist turns in, the hand pitches forward.
  const float f = std::sin(swing * swing * kPi);
  const float f1 = std::sin(root * kPi);
  m *= rotate(45.0f - f * 20.0f, {0, 1, 0});
  m *= rotate(f1 * 55.0f, {0, 0, 1});
  m *= rotate(f1 * -30.0f, {1, 0, 0});
  m *= rotate(-45.0f, {0, 1, 0});
  return m;
}

glm::mat4 blockDisplay() {
  glm::mat4 m = move(0.0f, 0.22f, -0.06f);
  m *= rotate(25.0f, {1, 0, 0});
  m *= rotate(45.0f, {0, 1, 0});
  m *= glm::scale(glm::mat4(1.0f), glm::vec3(0.34f));
  return m * move(-0.5f, -0.5f, -0.5f);
}

glm::mat4 handheldDisplay() {
  // Held by the handle (the picture's lower left corner): stood up, leaning
  // away a little, with its flat side turned a little towards you.
  glm::mat4 m = rotate(-30.0f, {0, 1, 0});
  m *= rotate(-25.0f, {1, 0, 0});
  m *= rotate(50.0f, {0, 0, 1});
  m = glm::scale(m, glm::vec3(0.48f));
  return m * move(-0.2f, -0.2f, 0.0f);
}

glm::mat4 bowDisplay() {
  glm::mat4 m = move(-0.16f, 0.16f, 0.0f) * rotate(60.0f, {0, 1, 0});
  m *= rotate(-8.0f, {1, 0, 0});
  m = glm::scale(m, glm::vec3(0.58f));
  return m * move(-0.5f, -0.5f, 0.0f);
}

void Viewmodel::swing() {
  if (!swinging_ || swing_t_ >= kSwingSeconds * 0.5f) {
    swinging_ = true;
    swing_t_ = 0.0f;
    ++swing_count_;
  }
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

  // Lower the old item, swap it, raise the new one.
  const float target = shown_ == held ? 1.0f : 0.0f;
  const float step = kEquipPerSecond * dt;
  equip_ += std::clamp(target - equip_, -step, step);
  if (equip_ <= 0.0f && shown_ != held) shown_ = held;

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
  // A bow drawn is held up toward the middle, and trembles at full draw.
  const float shake = draw_ >= 1.0f ? 0.004f * std::sin(bob_phase_ * 90.0f + draw_ * 40.0f) : 0.0f;
  m *= move(-0.04f * draw_ + shake, 0.02f * draw_, 0.14f * draw_);
  return m * armTransform(swingProgress(), equip_);
}
