#pragma once

#include "entity/arm_pose.hpp"
#include "item/item.hpp"
#include <glm/glm.hpp>

// The item held in front of you in first person: where it sits, how it
// swings when you attack, mine or build, how it rises when you change slots,
// and how it bobs and lags behind as you walk and look around. Pure maths:
// the renderer only draws what this works out.
//
// Everything is in view space (the camera at the origin, looking down -z), in
// blocks, with the right hand on the +x side.

// What an item looks like in the hand: a flat picture stood up as a thin slab
// (tools, food, ingots, a torch), a small model of the block (anything a
// player builds with), or nothing (an empty hand).
enum class HeldShape { None, Flat, Block };
HeldShape heldShape(ItemId id);
inline bool heldInHand(ItemId id) { return heldShape(id) != HeldShape::None; }

constexpr float kEquipPerSecond = 6.0f; // raising or lowering takes about 1/6 s

// The hand's pose, at the grip: `swing` 0..1 through a swing (0 at rest),
// `equip` 1 fully raised down to 0 fully lowered. At rest it's at the lower
// right; a swing sweeps it across and down, turning about the grip.
glm::mat4 armTransform(float swing, float equip);

// Where a flat item's slab (x and y over 0..1, see item/item_mesh.hpp) goes
// relative to the grip: held by its handle (the picture's lower left), stood
// up and shrunk. The hand is the origin, so a swing turns about the handle.
glm::mat4 handheldDisplay();
// A bow is held by its middle, upright, its belly pointing away and its
// string toward you.
glm::mat4 bowDisplay();
inline glm::mat4 handheldDisplayFor(ItemId id) {
  return id == ItemId::BOW ? bowDisplay() : handheldDisplay();
}
// Where a held block's 0..1 cell goes relative to the grip: a small cube just
// above and in front of it, turned corner-on with its top showing.
glm::mat4 blockDisplay();

// The state that moves from frame to frame.
class Viewmodel {
public:
  // Starts a swing. One already under way is only restarted past its halfway,
  // so quick clicks make quick swings and never cut one short.
  void swing();
  bool swinging() const { return swinging_; }
  // Goes up by one each time a swing starts: what other players are told.
  uint8_t swingCount() const { return swing_count_; }

  // Advances by `dt` seconds. `held` is what the hotbar has selected, `yaw`
  // and `pitch` where the player looks (degrees), `speed` how fast they're
  // walking along the ground (0 in the air, swimming or flying), and
  // `bobbing` turns the walking bob off.
  void update(float dt, ItemId held, float yaw, float pitch, float speed, bool bobbing);

  // How far a bow is drawn, 0..1: the hand comes in toward the middle.
  void setDraw(float d) { draw_ = d; }

  // What's drawn now: it lags `held` while the old item is lowered away.
  ItemId shown() const { return shown_; }
  float equip() const { return equip_; }
  float swingProgress() const { return swinging_ ? swing_t_ / kSwingSeconds : 0.0f; }

  // View space -> the hand: bob, lag, swing and raise all in one.
  glm::mat4 hand() const;

private:
  ItemId shown_ = ItemId::NONE;
  float equip_ = 0.0f;
  bool swinging_ = false;
  uint8_t swing_count_ = 0;
  float swing_t_ = 0.0f;
  float draw_ = 0.0f;
  float bob_ = 0.0f;       // how strongly it bobs, easing in and out
  float bob_phase_ = 0.0f; // grows with the distance walked
  float prev_yaw_ = 0.0f, prev_pitch_ = 0.0f; // where the player looked last frame
  float sway_yaw_ = 0.0f, sway_pitch_ = 0.0f; // how far the hand trails behind, degrees
  bool looked_ = false;
};
