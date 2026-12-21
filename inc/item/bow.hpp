#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>

// How a bow shoots. Pure numbers and maths, shared by the Game (which does the
// shooting) and the client (which shows the draw).

constexpr float kBowFullDrawSeconds = 1.0f; // held this long, the pull is full
constexpr float kBowMinDraw = 0.2f;         // lighter than this and it isn't loosed
constexpr float kArrowGravity = 14.0f;      // blocks per second per second
constexpr int kArrowStuckMs = 30000;        // how long one stays in a block
constexpr int kArrowFlightMs = 30000;       // and how long it can fly

// How far drawn, 0 to 1, after `seconds` of pulling.
inline float drawFraction(float seconds) {
  return std::clamp(seconds / kBowFullDrawSeconds, 0.0f, 1.0f);
}

// How fast the arrow leaves the bow, in blocks per second.
inline float arrowSpeed(float draw) { return 14.0f + 26.0f * std::clamp(draw, 0.0f, 1.0f); }

// Hit points before a player's power is applied: 1 for a flick, 7 at full
// draw (an iron sword is 6).
inline int arrowPoints(float draw) {
  return 1 + static_cast<int>(std::lround(6.0f * std::clamp(draw, 0.0f, 1.0f)));
}

// The way a camera with this yaw and pitch (degrees) looks.
inline glm::vec3 aimDirection(float yaw_deg, float pitch_deg) {
  const float yaw = glm::radians(yaw_deg), pitch = glm::radians(pitch_deg);
  return glm::normalize(
      glm::vec3(std::cos(yaw) * std::cos(pitch), std::sin(pitch), std::sin(yaw) * std::cos(pitch)));
}

// An arrow's heading as a model is turned: yaw 0 faces -Z and positive yaw
// turns toward +X; pitch is positive nose up. Degrees.
inline float arrowYaw(glm::vec3 velocity) {
  return glm::degrees(std::atan2(velocity.x, -velocity.z));
}
inline float arrowPitch(glm::vec3 velocity) {
  return glm::degrees(std::atan2(velocity.y, std::hypot(velocity.x, velocity.z)));
}

// A draw as a byte, for the network: 0 is not drawing, so any pull is at least 1.
inline uint8_t drawByte(float draw) {
  return static_cast<uint8_t>(std::clamp(1 + static_cast<int>(draw * 254.0f), 1, 255));
}
inline float drawFromByte(uint8_t b) { return b == 0 ? 0.0f : (b - 1) / 254.0f; }
