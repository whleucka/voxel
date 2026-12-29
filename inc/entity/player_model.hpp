#pragma once

#include "entity/entity_type.hpp"
#include "entity/player_look.hpp"
#include "item/armor.hpp"
#include <glm/glm.hpp>
#include <optional>
#include <string_view>
#include <vector>

// How players look: a blocky figure in the colours they chose.
// The figure (1.8 tall, 0.6 wide, facing -Z), legs and arms swinging.
// Any armor worn goes over it, after all the figure's own boxes. A helmet, or
// a hat the caller adds (`hatted`), takes the place of the look's hat and cuts
// off the hair it would cover.
std::vector<ModelBox> playerModel(const ResolvedLook &look, const ArmorLook &armor = {},
                                  bool hatted = false);
// The same figure sitting: hips at the feet position (a seat's top), legs
// out in front, arms down, nothing swinging.
std::vector<ModelBox> seatedPlayerModel(const ResolvedLook &look, const ArmorLook &armor = {});
// Where the right arm turns (the shoulder) and the head does (the neck), in
// the standing figure's own space, for posing its ModelPart boxes.
glm::vec3 rightShoulder(const ResolvedLook &look);
glm::vec3 neck();
// The bare arm seen in first person with nothing in hand, in the arm's own space: the grip at
// the origin, +z back toward the elbow. In the player's skin and shirt, or
// their gloves and chestplate.
std::vector<ModelBox> firstPersonArm(const ResolvedLook &look, const ArmorLook &armor = {});
// Where a held flat item's slab (x and y over 0..1, see item/item_mesh.hpp)
// goes while the arm hangs at rest, in the standing figure's space: in the
// right hand. Turn it with the arm to follow the hand.
enum class HandGrip {
  Handle,   // by the handle, the picture's lower right side facing down
  EdgeDown, // the same turned over: an axe's or hoe's head is drawn on the
            // upper left, and has to lead when the arm chops down
  Bow,      // by its middle, square to the arm: upright when it's out to aim
  Hanging,  // a watering can: by the loop on top, level, spout forward
  Bucket,   // the same, by the middle of its handle
  Small,    // food and the like, in the fingers
};
glm::mat4 heldItemInHand(const ResolvedLook &look, HandGrip grip = HandGrip::Handle);
// The same for a held block: its 0..1 cell, a small cube out in front of the
// right fist.
glm::mat4 heldBlockInHand(const ResolvedLook &look);
// A crouch: everything above the hips (not ModelPart::Legs) leans forward and
// sinks a little, in the standing figure's space.
glm::mat4 crouchLean();
// PlayerView::yaw is the camera's (0 = +X, -90 = -Z); models use 0 = -Z.
inline float playerModelYaw(float camera_yaw) { return camera_yaw + 90.0f; }

// Where a world point lands on screen (pixels, origin top-left), or nothing
// if it is behind the camera. For name tags.
std::optional<glm::vec2> projectToScreen(glm::vec3 point, const glm::mat4 &view_projection,
                                         float width, float height);
