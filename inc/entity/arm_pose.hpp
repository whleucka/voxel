#pragma once

#include <cstdint>

// How a player's right arm and head are turned in the third-person figure,
// and how a swing seen from afar is timed. Pure maths: the renderer turns the
// numbers into rotations. Angles are in radians, forward and up positive
// (the figure faces -Z; see ModelBox).

constexpr float kSwingSeconds = 0.3f; // one swing, 6 ticks at 20 per second
constexpr float kArmReady = 0.70f;    // radians: the arm held forward with something in the hand
constexpr float kArmAim = 1.45f;      // and out straight, drawing a bow (looking level)

// How far the right arm is raised forward about the shoulder (0 hangs down,
// pi/2 points straight ahead, pi straight up). `walk` is the arm's own walking
// swing, `holding` whether something's in the hand (it's carried a little
// forward, and swings half as much), and `swing` how far through an attack,
// dig or build it is (0 when not swinging): a wind-up up high, a chop down,
// and back to rest.
float rightArmRaise(float walk, bool holding, float swing);

// The head follows where the player looks: `pitch` is the camera's, degrees,
// positive up, and the tilt keeps within what a neck could do.
float headTilt(float pitch_degrees);

// Another player's swings arrive as a counter that goes up with each one. A
// change starts a swing here; the first one seen only sets the count, so
// someone coming into view doesn't swing.
class SwingTracker {
public:
  // `digging`: they're still working on a block, so one swing follows another.
  void see(uint8_t counter, double now, bool digging = false);
  // 0 when not swinging, else how far through, up to 1.
  float progress(double now) const;

private:
  bool seen_ = false;
  uint8_t last_ = 0;
  double start_ = -1.0e9;
};
