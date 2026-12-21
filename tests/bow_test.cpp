#include "doctest/doctest.h"
#include "item/bow.hpp"
#include "render/camera.hpp"

TEST_CASE("a bow draws in a second, and a draw is never more than full") {
  CHECK(drawFraction(0.0f) == 0.0f);
  CHECK(drawFraction(kBowFullDrawSeconds * 0.5f) == doctest::Approx(0.5f));
  CHECK(drawFraction(kBowFullDrawSeconds) == 1.0f);
  CHECK(drawFraction(10.0f) == 1.0f);
  CHECK(drawFraction(-1.0f) == 0.0f);
}

TEST_CASE("a harder pull sends the arrow faster and hits harder") {
  float speed = 0.0f;
  int points = 0;
  for (float d = 0.0f; d <= 1.0f; d += 0.05f) {
    CHECK(arrowSpeed(d) >= speed);
    CHECK(arrowPoints(d) >= points);
    speed = arrowSpeed(d);
    points = arrowPoints(d);
  }
  CHECK(arrowSpeed(1.0f) == doctest::Approx(40.0f));
  CHECK(arrowSpeed(0.0f) > 5.0f);          // even a light pull flies
  CHECK(arrowPoints(0.0f) == 1);
  CHECK(arrowPoints(1.0f) == 7);           // an iron sword is 6
  CHECK(arrowPoints(7.0f) == arrowPoints(1.0f)); // past full counts as full
}

TEST_CASE("an aim is where the camera looks") {
  for (float yaw : {-90.0f, 0.0f, 45.0f, 170.0f})
    for (float pitch : {-80.0f, -10.0f, 0.0f, 33.0f, 80.0f}) {
      Camera cam;
      cam.yaw = yaw;
      cam.pitch = pitch;
      cam.processMouseMovement(0.0f, 0.0f); // refreshes `front`
      const glm::vec3 aim = aimDirection(yaw, pitch);
      CHECK(glm::length(aim) == doctest::Approx(1.0f));
      CHECK(glm::distance(aim, cam.front) < 1e-4f);
    }
}

TEST_CASE("an arrow points along its flight") {
  // Flying toward -Z: a model facing -Z, level.
  CHECK(arrowYaw({0, 0, -5}) == doctest::Approx(0.0f));
  CHECK(arrowPitch({0, 0, -5}) == doctest::Approx(0.0f));
  // Toward +X it's turned a quarter, as the models' yaw goes.
  CHECK(arrowYaw({5, 0, 0}) == doctest::Approx(90.0f));
  CHECK(arrowYaw({0, 0, 5}) == doctest::Approx(180.0f).epsilon(0.001));
  CHECK(arrowPitch({0, 5, -5}) == doctest::Approx(45.0f));  // rising: nose up
  CHECK(arrowPitch({0, -5, -5}) == doctest::Approx(-45.0f)); // falling: nose down
  CHECK(arrowPitch({0, 3, 0}) == doctest::Approx(90.0f));
}

TEST_CASE("the draw crosses the network as a byte, where 0 means not drawing") {
  CHECK(drawByte(0.0f) == 1); // the lightest pull is still a pull
  CHECK(drawByte(1.0f) == 255);
  CHECK(drawFromByte(0) == 0.0f);
  CHECK(drawFromByte(1) == 0.0f);
  CHECK(drawFromByte(255) == doctest::Approx(1.0f));
  for (float d : {0.0f, 0.25f, 0.5f, 0.99f, 1.0f}) {
    CHECK(drawByte(d) >= 1);
    CHECK(drawFromByte(drawByte(d)) == doctest::Approx(d).epsilon(0.01).scale(1.0));
  }
}
