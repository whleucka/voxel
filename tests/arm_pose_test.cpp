#include "doctest/doctest.h"
#include "entity/arm_pose.hpp"
#include <cmath>

namespace {
constexpr float kPi = 3.14159265358979f;
}

TEST_CASE("an empty hand keeps its walking swing; a held item sits a little forward") {
  CHECK(rightArmRaise(0.4f, false, 0.0f) == doctest::Approx(0.4f));
  CHECK(rightArmRaise(0.0f, false, 0.0f) == 0.0f);
  CHECK(rightArmRaise(0.0f, true, 0.0f) == doctest::Approx(kArmReady));
  CHECK(rightArmRaise(0.4f, true, 0.0f) == doctest::Approx(0.2f + kArmReady));
}

TEST_CASE("a swing winds up high, chops down, and settles back to rest") {
  const float rest = rightArmRaise(0.0f, true, 0.0f);
  float peak = 0.0f, peak_at = 0.0f;
  for (float a = 0.01f; a < 1.0f; a += 0.01f) {
    const float raise = rightArmRaise(0.0f, true, a);
    if (raise > peak) {
      peak = raise;
      peak_at = a;
    }
  }
  CHECK(peak > rest + 1.5f);        // well up for the wind-up
  CHECK(rest + 2.1f > peak);
  CHECK(peak < kPi);                // never over the top and round
  CHECK(peak_at < 0.4f);            // the wind-up comes first
  // Then it comes down through the blow, ahead of the body, and recovers.
  CHECK(rightArmRaise(0.0f, true, 0.55f) < peak - 1.0f);
  CHECK(rightArmRaise(0.0f, true, 1.0f) == doctest::Approx(rest).epsilon(1e-3));
  CHECK(rightArmRaise(0.0f, false, 0.3f) > 1.0f); // an empty hand swings too
}

TEST_CASE("the head follows where they look, within what a neck can do") {
  CHECK(headTilt(0.0f) == 0.0f);
  CHECK(headTilt(30.0f) == doctest::Approx(30.0f * kPi / 180.0f));
  CHECK(headTilt(-30.0f) == doctest::Approx(-30.0f * kPi / 180.0f));
  CHECK(headTilt(89.0f) == doctest::Approx(70.0f * kPi / 180.0f));
  CHECK(headTilt(-89.0f) == doctest::Approx(-70.0f * kPi / 180.0f));
}

TEST_CASE("a swing starts when the counter changes, and runs its course") {
  SwingTracker t;
  t.see(7, 10.0); // the first sighting only learns the count
  CHECK(t.progress(10.0) == 0.0f);
  CHECK(t.progress(10.1) == 0.0f);

  t.see(8, 11.0);
  CHECK(t.progress(11.0 + kSwingSeconds * 0.5) == doctest::Approx(0.5f));
  CHECK(t.progress(11.0 + kSwingSeconds * 1.1) == 0.0f);

  t.see(8, 12.0); // no change: no swing
  CHECK(t.progress(12.05) == 0.0f);
}

TEST_CASE("several swings between snapshots are one swing, and the counter wraps") {
  SwingTracker t;
  t.see(250, 0.0);
  t.see(3, 5.0); // six swings (250 -> 3 round the wrap), seen as a change
  CHECK(t.progress(5.0 + kSwingSeconds * 0.25) == doctest::Approx(0.25f));
  // A newer change restarts it.
  t.see(4, 5.2);
  CHECK(t.progress(5.2 + kSwingSeconds * 0.5) == doctest::Approx(0.5f));
}

TEST_CASE("while someone keeps digging, one swing follows another, and it stops when they do") {
  SwingTracker t;
  t.see(0, 0.0, true); // seen already digging: swinging from the start
  CHECK(t.progress(kSwingSeconds * 0.5) == doctest::Approx(0.5f));
  t.see(0, kSwingSeconds * 0.9, true); // not over yet: not restarted
  CHECK(t.progress(kSwingSeconds * 0.95) == doctest::Approx(0.95f).epsilon(0.01));
  t.see(0, kSwingSeconds * 1.01, true); // over: the next begins
  CHECK(t.progress(kSwingSeconds * 1.01 + kSwingSeconds * 0.5) == doctest::Approx(0.5f));
  // They stop: the one under way finishes, and no more.
  const double stopped = kSwingSeconds * 1.2;
  t.see(0, stopped, false);
  CHECK(t.progress(stopped + 0.01) > 0.0f);
  t.see(0, kSwingSeconds * 3.0, false);
  CHECK(t.progress(kSwingSeconds * 3.0) == 0.0f);
}
