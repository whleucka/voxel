#include "entity/player_model.hpp"
#include "entity/arm_pose.hpp"
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <utility>

namespace {
constexpr float kCrouchLean = 0.45f; // radians, forward about the hips
constexpr float kCrouchDrop = 0.06f; // the leaning body sinks a little

// How far up the head, from its bottom, hair may reach under something worn
// on top. A helmet's shell starts lower than a hat does.
constexpr float kUnderHelmet = 0.295f, kUnderHat = 0.36f;

// The hair, on a head whose bottom is at height `y`. Heights here are from
// there. With a `cover`, whatever would poke out of a hat or helmet is cut off
// at that height; what hangs below it still shows.
void addHair(std::vector<ModelBox> &m, const ResolvedLook &look, float y,
             std::optional<float> cover) {
  const glm::vec3 hair = look.hair, shade = hair * 0.76f, tie = look.shirt;
  const glm::vec3 light = glm::mix(hair, glm::vec3(1.0f), 0.12f);
  auto add = [&](ModelPart part, float x, float ly, float z, glm::vec3 size, glm::vec3 c) {
    // Inside this a hat or helmet hides it anyway.
    const bool pokes_out = std::abs(x) > 0.226f || std::abs(x + size.x) > 0.226f ||
                           std::abs(z) > 0.226f || std::abs(z + size.z) > 0.226f ||
                           ly + size.y > 0.447f;
    if (cover && pokes_out && ly + size.y > *cover) {
      // Each colour is cut a hair apart, or the cut tops would flicker.
      const float cut = *cover - (c == hair ? 0.0f : c == shade ? 0.002f : 0.004f);
      if (ly > cut - 0.008f) return;
      size.y = cut - ly;
    }
    m.push_back({{x, y + ly, z}, size, c});
    m.back().part = part;
  };
  auto box = [&](float x, float ly, float z, glm::vec3 size, glm::vec3 c) {
    add(ModelPart::Head, x, ly, z, size, c);
  };
  // Below the chin, hair stays with the body, so that looking up and down
  // doesn't swing it through the chest or back.
  auto hang = [&](float x, float ly, float z, glm::vec3 size, glm::vec3 c) {
    add(ModelPart::Body, x, ly, z, size, c);
  };

  // The pieces most styles share.
  auto cap = [&] { box(-0.21f, 0.30f, -0.21f, {0.42f, 0.12f, 0.42f}, hair); };
  auto back = [&] { box(-0.21f, 0.10f, 0.10f, {0.42f, 0.25f, 0.11f}, hair); };
  auto ears = [&] {
    for (float x : {-0.225f, 0.20f}) box(x, 0.13f, -0.04f, {0.025f, 0.09f, 0.08f}, look.skin);
  };
  // A fringe swept to one side, and a tuft on top.
  auto fringe = [&] { box(-0.215f, 0.285f, -0.222f, {0.19f, 0.03f, 0.02f}, hair); };
  auto tuft = [&] { box(-0.08f, 0.42f, -0.12f, {0.20f, 0.025f, 0.24f}, hair); };
  const glm::vec3 shine = glm::mix(hair, glm::vec3(1.0f), 0.24f);

  switch (look.hair_style) {
  case HairStyle::Auto: // the hair each figure had before there were styles
    cap(), fringe(), tuft();
    if (look.girl) {
      box(-0.21f, -0.20f, 0.10f, {0.42f, 0.62f, 0.12f}, hair); // up to the top of the cap
      for (float x : {-0.225f, 0.195f}) // over the ears
        box(x, 0.02f, -0.06f, {0.03f, 0.30f, 0.18f}, hair);
      for (float x : {-0.21f, 0.17f}) // framing the cheeks
        box(x, 0.05f, -0.215f, {0.04f, 0.25f, 0.02f}, hair);
    } else {
      back(), ears();
    }
    break;
  case HairStyle::Short: // cropped, with a quiff in front and a tidy nape
    cap(), ears(), fringe();
    box(-0.215f, 0.25f, -0.224f, {0.07f, 0.04f, 0.022f}, hair);
    box(-0.14f, 0.40f, -0.236f, {0.23f, 0.075f, 0.12f}, hair); // the quiff
    box(-0.10f, 0.47f, -0.232f, {0.17f, 0.03f, 0.08f}, shine);
    box(0.04f, 0.42f, 0.07f, {0.055f, 0.06f, 0.055f}, hair); // a cowlick
    for (float x : {-0.214f, 0.196f}) // sideburns
      box(x, 0.17f, -0.13f, {0.018f, 0.14f, 0.06f}, hair);
    box(-0.21f, 0.18f, 0.10f, {0.42f, 0.17f, 0.11f}, hair);
    box(-0.13f, 0.09f, 0.14f, {0.26f, 0.10f, 0.068f}, shade); // down the neck
    for (float x : {-0.214f, 0.144f}) box(x, 0.145f, 0.15f, {0.07f, 0.05f, 0.066f}, hair);
    box(-0.15f, 0.325f, 0.205f, {0.21f, 0.035f, 0.009f}, shine);
    box(0.09f, 0.292f, 0.205f, {0.07f, 0.035f, 0.009f}, shine);
    break;
  case HairStyle::Long: // parted, down past the shoulders and flicking out in locks
    cap(), tuft();
    for (float x : {-0.215f, 0.055f}) box(x, 0.285f, -0.222f, {0.16f, 0.035f, 0.02f}, hair);
    box(-0.012f, 0.445f, -0.11f, {0.024f, 0.004f, 0.22f}, shade); // the parting
    for (float x : {-0.23f, 0.195f}) // over the ears
      box(x, 0.005f, -0.06f, {0.035f, 0.325f, 0.18f}, hair);
    for (float x : {-0.215f, 0.17f}) // framing the cheeks
      box(x, 0.02f, -0.218f, {0.045f, 0.29f, 0.03f}, hair);
    box(-0.215f, 0.02f, 0.10f, {0.43f, 0.33f, 0.125f}, hair);
    hang(-0.25f, -0.09f, 0.134f, {0.50f, 0.13f, 0.11f}, hair);
    hang(-0.27f, -0.175f, 0.14f, {0.16f, 0.105f, 0.112f}, hair);
    hang(-0.08f, -0.205f, 0.137f, {0.16f, 0.125f, 0.102f}, shade);
    hang(0.11f, -0.175f, 0.14f, {0.16f, 0.105f, 0.112f}, hair);
    // A shine across the back, and strands running down it.
    box(-0.17f, 0.30f, 0.218f, {0.34f, 0.035f, 0.012f}, shine);
    for (float x : {-0.11f, 0.085f}) {
      box(x, 0.07f, 0.22f, {0.028f, 0.21f, 0.01f}, shade);
      hang(x, -0.075f, 0.24f, {0.028f, 0.13f, 0.009f}, shade);
    }
    break;
  case HairStyle::Ponytail: // high, and swishing to one side so it shows from the front
    cap(), back(), ears(), fringe();
    box(-0.062f, 0.332f, 0.213f, {0.124f, 0.10f, 0.032f}, tie);
    box(-0.075f, 0.30f, 0.235f, {0.15f, 0.21f, 0.12f}, hair);
    box(-0.05f, 0.47f, 0.25f, {0.10f, 0.06f, 0.09f}, shine);
    box(-0.15f, 0.12f, 0.222f, {0.19f, 0.22f, 0.143f}, hair);
    hang(-0.27f, -0.03f, 0.226f, {0.21f, 0.17f, 0.125f}, shade);
    hang(-0.35f, -0.12f, 0.20f, {0.18f, 0.14f, 0.113f}, hair);
    hang(-0.38f, -0.17f, 0.19f, {0.11f, 0.09f, 0.09f}, shade);
    break;
  case HairStyle::Pigtails:
    cap(), back(), ears(), fringe(), tuft();
    for (float side : {-1.0f, 1.0f}) {
      auto out = [&](float from, float ly, float z, glm::vec3 size, glm::vec3 c) {
        box(side < 0.0f ? -from - size.x : from, ly, z, size, c);
      };
      out(0.20f, 0.19f, 0.055f, {0.055f, 0.11f, 0.12f}, tie);
      out(0.245f, 0.07f, 0.04f, {0.12f, 0.22f, 0.15f}, hair);
      out(0.27f, -0.05f, 0.058f, {0.09f, 0.13f, 0.114f}, shade);
    }
    break;
  case HairStyle::Bun:
    cap(), back(), ears(), fringe();
    box(-0.125f, 0.415f, -0.005f, {0.25f, 0.045f, 0.23f}, tie);
    box(-0.11f, 0.46f, 0.01f, {0.22f, 0.11f, 0.20f}, hair);
    box(-0.07f, 0.57f, 0.045f, {0.14f, 0.035f, 0.13f}, light);
    break;
  case HairStyle::Braids: // two plaits, over the shoulders and down the front
    cap(), back(), fringe();
    // Parted down the middle, over the top and down the back.
    box(-0.012f, 0.42f, -0.20f, {0.024f, 0.004f, 0.40f}, shade);
    box(-0.012f, 0.10f, 0.21f, {0.024f, 0.30f, 0.004f}, shade);
    // Woven close to the head at the back, chevron under chevron.
    for (float ly : {0.141f, 0.214f, 0.293f, 0.366f})
      for (float x : {-0.105f, 0.012f}) {
        box(x, ly, 0.206f, {0.05f, 0.033f, 0.01f}, light);
        box(x + (x < 0.0f ? 0.05f : -0.007f), ly - 0.033f, 0.206f, {0.05f, 0.033f, 0.01f}, light);
      }
    for (float side : {-1.0f, 1.0f}) {
      // Mirrored: `from` is the edge nearer the middle.
      auto out = [&](bool hanging, float from, float ly, float z, glm::vec3 size, glm::vec3 c) {
        const float x = side < 0.0f ? -from - size.x : from;
        hanging ? hang(x, ly, z, size, c) : box(x, ly, z, size, c);
      };
      out(false, 0.195f, 0.02f, -0.06f, {0.03f, 0.30f, 0.18f}, hair); // over the ears
      out(false, 0.165f, 0.22f, -0.224f, {0.058f, 0.09f, 0.05f}, hair);
      // The plait: fat and thin links in two shades.
      auto fat = [&](bool hanging, float ly) {
        out(hanging, 0.138f, ly, -0.236f, {0.092f, 0.07f, 0.076f}, hair);
      };
      auto thin = [&](bool hanging, float ly) {
        out(hanging, 0.154f, ly, -0.224f, {0.060f, 0.07f, 0.054f}, shade);
      };
      fat(false, 0.15f), thin(false, 0.08f), fat(false, 0.01f);
      thin(true, -0.06f), fat(true, -0.13f);
      out(true, 0.146f, -0.165f, -0.23f, {0.076f, 0.035f, 0.064f}, tie);
      out(true, 0.156f, -0.22f, -0.222f, {0.056f, 0.055f, 0.05f}, hair);
    }
    break;
  case HairStyle::Curly: { // a big round head of curls
    box(-0.234f, 0.29f, -0.214f, {0.468f, 0.15f, 0.448f}, hair);
    box(-0.228f, 0.055f, 0.092f, {0.456f, 0.255f, 0.148f}, hair);
    for (float x : {-0.249f, 0.193f}) box(x, 0.08f, -0.028f, {0.056f, 0.23f, 0.172f}, hair);
    struct Curl {
      float x, y, z, size;
    };
    constexpr Curl kLight[] = {
        {-0.19f, 0.41f, -0.19f, 0.11f}, {0.05f, 0.43f, -0.13f, 0.12f},
        {-0.10f, 0.425f, 0.02f, 0.13f}, {0.11f, 0.40f, 0.09f, 0.12f},
        {-0.235f, 0.385f, 0.10f, 0.11f}, {-0.155f, 0.296f, -0.248f, 0.088f},
        {0.075f, 0.30f, -0.246f, 0.082f},
        {-0.275f, 0.17f, -0.045f, 0.09f}, {0.187f, 0.09f, -0.04f, 0.094f},
        {-0.266f, 0.01f, 0.045f, 0.096f}, {0.178f, 0.23f, 0.075f, 0.098f},
        {-0.14f, 0.16f, 0.18f, 0.10f},  {0.05f, 0.05f, 0.176f, 0.11f},
    };
    constexpr Curl kDark[] = {
        {-0.26f, 0.282f, -0.14f, 0.10f}, {0.166f, 0.31f, -0.16f, 0.102f},
        {-0.04f, 0.315f, -0.242f, 0.074f}, {-0.256f, 0.072f, -0.07f, 0.082f},
        {0.172f, 0.19f, -0.065f, 0.092f}, {0.16f, 0.02f, 0.07f, 0.096f},
        {-0.257f, 0.23f, 0.09f, 0.094f}, {-0.05f, 0.11f, 0.17f, 0.104f},
        {0.09f, 0.24f, 0.165f, 0.108f},
    };
    for (const Curl &c : kLight) box(c.x, c.y, c.z, glm::vec3(c.size), light);
    for (const Curl &c : kDark) box(c.x, c.y, c.z, glm::vec3(c.size), shade);
    break;
  }
  case HairStyle::Spiky: {
    box(-0.21f, 0.30f, -0.21f, {0.42f, 0.11f, 0.42f}, hair);
    back(), ears(), fringe();
    // Each spike a stair of blocks narrowing to a bright point as it leans
    // away from the middle. Few and tall, with air between, so they read from
    // across a field.
    struct Spike {
      float x, z, tall, lean_x, lean_z;
    };
    constexpr Spike kSpikes[] = {
        {-0.145f, -0.11f, 0.22f, -0.11f, -0.07f}, {0.0f, -0.12f, 0.29f, 0.01f, -0.09f},
        {0.145f, -0.105f, 0.21f, 0.11f, -0.065f}, {-0.14f, 0.10f, 0.21f, -0.11f, 0.07f},
        {0.005f, 0.09f, 0.30f, 0.0f, 0.06f},      {0.14f, 0.105f, 0.20f, 0.11f, 0.075f},
    };
    for (const Spike &s : kSpikes) {
      auto block = [&](float up, float tall, float lean, float wide, glm::vec3 c) {
        box(s.x + s.lean_x * lean - wide * 0.5f, 0.40f + up * s.tall,
            s.z + s.lean_z * lean - wide * 0.5f, {wide, tall * s.tall, wide}, c);
      };
      block(0.0f, 0.34f, 0.0f, 0.124f, hair);
      block(0.34f, 0.25f, 0.33f, 0.092f, hair);
      block(0.59f, 0.22f, 0.66f, 0.062f, light);
      block(0.81f, 0.19f, 1.0f, 0.034f, shine);
    }
    // And a few sticking out at the back, unless a helmet's neck guard is there.
    for (float x : {-0.14f, -0.025f, 0.09f}) {
      if (cover == kUnderHelmet) break;
      box(x, 0.19f, 0.205f, {0.05f, 0.075f, 0.05f}, hair);
      box(x + 0.01f, 0.18f, 0.25f, {0.03f, 0.045f, 0.035f}, shine);
    }
    break;
  }
  case HairStyle::Mohawk: {
    const glm::vec3 stubble = glm::mix(look.skin, hair, 0.35f);
    box(-0.204f, 0.30f, -0.204f, {0.408f, 0.104f, 0.408f}, stubble); // shaved sides
    box(-0.204f, 0.13f, 0.12f, {0.408f, 0.17f, 0.084f}, stubble);
    ears();
    // The crest, fin by fin from the forehead to the nape.
    box(-0.052f, 0.33f, -0.232f, {0.104f, 0.17f, 0.085f}, hair);
    box(-0.050f, 0.404f, -0.147f, {0.10f, 0.176f, 0.092f}, light);
    box(-0.052f, 0.404f, -0.055f, {0.104f, 0.216f, 0.095f}, hair);
    box(-0.050f, 0.404f, 0.040f, {0.10f, 0.196f, 0.092f}, light);
    box(-0.052f, 0.34f, 0.132f, {0.104f, 0.21f, 0.102f}, hair);
    box(-0.050f, 0.12f, 0.187f, {0.10f, 0.22f, 0.048f}, light);
    break;
  }
  case HairStyle::Bald: // a shine on top
    ears();
    box(-0.13f, 0.398f, -0.13f, {0.09f, 0.007f, 0.07f},
        glm::mix(look.skin, glm::vec3(1.0f), 0.4f));
    break;
  }
}

// The hat, on a head whose bottom is at height `y`. The cap, beanie and cowboy
// hat go over hair trimmed to fit (hidesHair); the others sit on top of it, so
// they stand further out or higher to clear a head of curls.
void addHat(std::vector<ModelBox> &m, const ResolvedLook &look, float y) {
  auto box = [&](float x, float ly, float z, glm::vec3 size, glm::vec3 c) {
    m.push_back({{x, y + ly, z}, size, c});
    m.back().part = ModelPart::Head;
  };
  // A pair, mirrored about the middle: `from` is the edge nearer it.
  auto pair = [&](float from, float ly, float z, glm::vec3 size, glm::vec3 c) {
    box(-from - size.x, ly, z, size, c);
    box(from, ly, z, size, c);
  };
  // A square ring of four bars, `r` out from the middle and `thick` wide.
  auto ring = [&](float r, float thick, float ly, float tall, glm::vec3 c) {
    for (float z : {-r, r - thick}) box(-r, ly, z, {2 * r, tall, thick}, c);
    pair(r - thick, ly, -r + thick, {thick, tall, 2 * (r - thick)}, c);
  };
  const bool curly = look.hair_style == HairStyle::Curly;
  const glm::vec3 white{0.97f, 0.96f, 0.92f}, gold{1.0f, 0.80f, 0.16f};
  const glm::vec3 pink{0.98f, 0.42f, 0.66f};

  switch (look.hat) {
  case Hat::None: break;
  case Hat::Bow: { // big and red, on one side of the forehead
    const glm::vec3 red{0.93f, 0.13f, 0.24f}, deep = red * 0.74f;
    constexpr float kMid = 0.128f; // of the knot
    const float up = curly ? 0.045f : 0.0f;
    for (float side : {-1.0f, 1.0f}) {
      auto wing = [&](float from, float ly, float wide, float tall, float z, glm::vec3 c) {
        const float x = side < 0.0f ? kMid - from - wide : kMid + from;
        box(x, ly + up, z, {wide, tall, 0.075f}, c);
      };
      wing(0.025f, 0.365f, 0.05f, 0.112f, -0.272f, red);
      wing(0.075f, 0.335f, 0.065f, 0.17f, -0.276f, red);
      wing(0.082f, 0.385f, 0.035f, 0.07f, -0.279f, deep); // the fold
    }
    box(kMid - 0.033f, 0.377f + up, -0.292f, {0.066f, 0.086f, 0.10f}, deep); // knot
    break;
  }
  case Hat::FlowerCrown: {
    const glm::vec3 leaf{0.24f, 0.62f, 0.22f};
    const float r = curly ? 0.262f : 0.233f, ly = curly ? 0.405f : 0.352f;
    ring(r, 0.04f, ly, 0.05f, leaf);
    // A blossom, its petals a cross and its middle standing proud, facing out
    // along x or z.
    auto flower = [&](float x, float z, bool sideways, float out, glm::vec3 petal, glm::vec3 eye) {
      auto at = [&](float along, float up, float depth, float wide, float tall, float thick,
                    glm::vec3 c) {
        const float d = out < 0.0f ? -depth - thick : depth;
        if (sideways) box(x + d, ly + up, z + along, {thick, tall, wide}, c);
        else box(x + along, ly + up, z + d, {wide, tall, thick}, c);
      };
      at(-0.054f, -0.004f, -0.020f, 0.108f, 0.0635f, 0.044f, petal);
      at(-0.031f, -0.028f, -0.018f, 0.062f, 0.110f, 0.040f, petal);
      at(-0.019f, 0.008f, 0.024f, 0.038f, 0.038f, 0.012f, eye);
    };
    const float f = r + 0.004f;
    flower(0.0f, -f, false, -1.0f, pink, gold);
    flower(-0.15f, -f + 0.008f, false, -1.0f, white, gold);
    flower(0.15f, -f + 0.008f, false, -1.0f, {0.66f, 0.42f, 0.95f}, gold);
    for (float side : {-1.0f, 1.0f}) {
      flower(side * f, -0.07f, true, side, gold, {0.95f, 0.45f, 0.10f});
      flower(side * f, 0.11f, true, side, pink, gold);
    }
    flower(-0.09f, f, false, 1.0f, white, gold);
    flower(0.09f, f, false, 1.0f, {0.66f, 0.42f, 0.95f}, gold);
    break;
  }
  case Hat::Cap: { // red, white-fronted, peak forward
    const glm::vec3 red{0.90f, 0.16f, 0.16f}, deep = red * 0.72f;
    box(-0.233f, 0.312f, -0.233f, {0.466f, 0.142f, 0.466f}, red);
    box(-0.19f, 0.454f, -0.19f, {0.38f, 0.045f, 0.38f}, red);
    box(-0.035f, 0.499f, -0.035f, {0.07f, 0.024f, 0.07f}, white); // button
    box(-0.13f, 0.335f, -0.243f, {0.26f, 0.112f, 0.012f}, white);
    box(-0.045f, 0.362f, -0.249f, {0.09f, 0.065f, 0.008f}, red); // badge
    box(-0.19f, 0.305f, -0.40f, {0.38f, 0.033f, 0.17f}, deep);    // peak
    box(-0.072f, 0.318f, 0.232f, {0.144f, 0.055f, 0.006f}, deep); // strap
    break;
  }
  case Hat::Beanie: { // knitted, striped, with a fat bobble
    const glm::vec3 wool{0.52f, 0.27f, 0.82f}, deep = wool * 0.70f;
    box(-0.243f, 0.2945f, -0.243f, {0.486f, 0.082f, 0.486f}, deep); // turned-up edge
    for (float x : {-0.195f, -0.092f, 0.011f, 0.114f}) // its ribbing
      for (float z : {-0.249f, 0.241f}) box(x, 0.304f, z, {0.081f, 0.066f, 0.008f}, wool);
    box(-0.232f, 0.378f, -0.232f, {0.464f, 0.072f, 0.464f}, wool);
    box(-0.236f, 0.3995f, -0.236f, {0.472f, 0.031f, 0.472f}, gold); // stripe
    box(-0.195f, 0.45f, -0.195f, {0.39f, 0.05f, 0.39f}, wool);
    box(-0.13f, 0.50f, -0.13f, {0.26f, 0.032f, 0.26f}, wool);
    box(-0.07f, 0.532f, -0.07f, {0.14f, 0.12f, 0.14f}, white); // bobble
    box(-0.086f, 0.552f, -0.05f, {0.172f, 0.08f, 0.10f}, white);
    box(-0.05f, 0.554f, -0.086f, {0.10f, 0.076f, 0.172f}, white);
    break;
  }
  case Hat::CatEars: { // white and pink, on a band
    const float up = curly ? 0.055f : 0.0f;
    box(-0.236f, 0.428f + up, -0.175f, {0.472f, 0.03f, 0.05f}, pink); // the band
    pair(0.208f, 0.217f, -0.175f, {0.028f, 0.211f + up, 0.05f}, pink);
    pair(0.045f, 0.452f + up, -0.1915f, {0.22f, 0.08f, 0.08f}, white);
    pair(0.075f, 0.532f + up, -0.1885f, {0.17f, 0.065f, 0.074f}, white);
    pair(0.11f, 0.597f + up, -0.184f, {0.11f, 0.055f, 0.068f}, white);
    pair(0.14f, 0.652f + up, -0.181f, {0.055f, 0.04f, 0.062f}, white);
    pair(0.085f, 0.468f + up, -0.198f, {0.14f, 0.07f, 0.008f}, pink); // inside
    pair(0.11f, 0.54f + up, -0.195f, {0.095f, 0.055f, 0.008f}, pink);
    pair(0.135f, 0.597f + up, -0.192f, {0.05f, 0.035f, 0.008f}, pink);
    break;
  }
  case Hat::Cowboy: { // a wide brim rolled up at the sides, a creased crown
    const glm::vec3 felt{0.70f, 0.47f, 0.22f}, edge = felt * 0.74f;
    const glm::vec3 band{0.55f, 0.10f, 0.10f};
    box(-0.36f, 0.3335f, -0.36f, {0.72f, 0.0365f, 0.72f}, felt);  // brim
    box(-0.25f, 0.322f, -0.425f, {0.50f, 0.034f, 0.065f}, felt); // dipping in front
    box(-0.25f, 0.324f, 0.36f, {0.50f, 0.034f, 0.05f}, felt);    // and behind
    pair(0.335f, 0.352f, -0.33f, {0.07f, 0.06f, 0.66f}, felt);   // rolled sides
    pair(0.375f, 0.412f, -0.28f, {0.05f, 0.045f, 0.56f}, edge);
    box(-0.234f, 0.37f, -0.234f, {0.468f, 0.17f, 0.468f}, felt); // crown
    pair(0.05f, 0.54f, -0.215f, {0.165f, 0.06f, 0.43f}, felt);  // either side of the crease
    box(-0.05f, 0.54f, -0.205f, {0.10f, 0.014f, 0.41f}, edge);
    box(-0.242f, 0.374f, -0.242f, {0.484f, 0.052f, 0.484f}, band);
    // A sheriff's star.
    box(-0.02f, 0.372f, -0.258f, {0.04f, 0.115f, 0.014f}, gold);
    box(-0.058f, 0.418f, -0.261f, {0.116f, 0.033f, 0.015f}, gold);
    box(-0.042f, 0.386f, -0.255f, {0.084f, 0.028f, 0.011f}, gold);
    break;
  }
  }
}

// Whether the hat covers the top of the head, so hair is cut to fit under it.
bool hidesHair(Hat hat) { return hat == Hat::Cap || hat == Hat::Beanie || hat == Hat::Cowboy; }

// Red frames round the eyes, with arms back to the ears.
void addGlasses(std::vector<ModelBox> &m, float y) {
  const glm::vec3 frame{0.86f, 0.12f, 0.16f};
  auto box = [&](float x, float ly, float z, glm::vec3 size) {
    m.push_back({{x, y + ly, z}, size, frame});
    m.back().part = ModelPart::Head;
  };
  for (float x : {-0.155f, 0.017f}) { // the left edge of each rim
    box(x, 0.248f, -0.244f, {0.138f, 0.022f, 0.012f});
    box(x, 0.138f, -0.244f, {0.138f, 0.022f, 0.012f});
    for (float side : {x, x + 0.118f}) box(side, 0.160f, -0.244f, {0.020f, 0.088f, 0.012f});
  }
  box(-0.017f, 0.222f, -0.242f, {0.034f, 0.018f, 0.01f}); // bridge
  for (float side : {-1.0f, 1.0f}) {
    box(side < 0.0f ? -0.217f : 0.155f, 0.226f, -0.241f, {0.062f, 0.018f, 0.014f});
    box(side < 0.0f ? -0.217f : 0.201f, 0.227f, -0.227f, {0.016f, 0.017f, 0.215f});
  }
}

// One at each ear lobe, hanging clear of whatever hair is over the ears, and
// facing forward so they show beside the face. Chunkier than life, to read
// across a garden.
void addEarrings(std::vector<ModelBox> &m, const ResolvedLook &look, float y) {
  if (look.earrings == Earrings::None) return;
  const float out = look.hair_style == HairStyle::Curly ? 0.277f : 0.233f;
  const glm::vec3 gold{1.0f, 0.79f, 0.14f};
  for (float side : {-1.0f, 1.0f}) {
    // `from` is out from the hair, toward neither side; `deep` is half its z.
    // Sizes here are before scaling, up from just above the chin.
    constexpr float kScale = 1.35f, kFoot = 0.004f;
    auto box = [&](float from, float ly, float wide, float tall, float deep, glm::vec3 c) {
      from *= kScale, wide *= kScale, tall *= kScale, deep *= kScale;
      ly = kFoot + (ly - kFoot) * kScale;
      const float x = side < 0.0f ? -out - from - wide : out + from;
      m.push_back({{x, y + ly, -0.035f - deep}, {wide, tall, 2 * deep}, c});
      m.back().part = ModelPart::Head;
    };
    // The post, from the lobe.
    const float lobe = 0.2085f; // inside the ear and whatever is over it
    m.push_back({{side < 0.0f ? -out - 0.028f : lobe, y + 0.158f, -0.048f},
                 {out + 0.028f - lobe, 0.027f, 0.026f},
                 gold});
    m.back().part = ModelPart::Head;
    switch (look.earrings) {
    case Earrings::None: break;
    case Earrings::Hoops:
      box(0.008f, 0.106f, 0.07f, 0.024f, 0.013f, gold);
      box(0.008f, 0.012f, 0.07f, 0.024f, 0.013f, gold);
      box(-0.010f, 0.034f, 0.024f, 0.074f, 0.012f, gold);
      box(0.072f, 0.034f, 0.024f, 0.074f, 0.012f, gold);
      break;
    case Earrings::Pearls: {
      const glm::vec3 pearl{0.97f, 0.95f, 0.98f};
      box(0.006f, 0.092f, 0.038f, 0.038f, 0.019f, pearl);
      box(0.015f, 0.076f, 0.02f, 0.016f, 0.008f, gold);
      box(-0.008f, 0.008f, 0.066f, 0.068f, 0.033f, pearl);
      break;
    }
    case Earrings::Hearts: {
      const glm::vec3 rose{1.0f, 0.24f, 0.55f};
      box(0.012f, 0.104f, 0.02f, 0.026f, 0.008f, gold);
      box(-0.014f, 0.082f, 0.034f, 0.026f, 0.016f, rose); // the two humps
      box(0.028f, 0.082f, 0.034f, 0.026f, 0.016f, rose);
      box(-0.022f, 0.046f, 0.092f, 0.036f, 0.018f, rose);
      box(0.000f, 0.024f, 0.048f, 0.022f, 0.015f, rose);
      box(0.013f, 0.005f, 0.022f, 0.019f, 0.013f, rose);
      break;
    }
    case Earrings::Gems: { // long blue drops
      const glm::vec3 blue{0.12f, 0.72f, 1.0f};
      box(0.012f, 0.098f, 0.022f, 0.032f, 0.009f, gold);
      box(0.008f, 0.074f, 0.030f, 0.024f, 0.015f, blue);
      box(-0.008f, 0.030f, 0.062f, 0.044f, 0.022f, blue);
      box(0.006f, 0.006f, 0.034f, 0.024f, 0.016f, blue);
      box(0.000f, 0.046f, 0.022f, 0.022f, 0.025f, glm::vec3(0.82f, 0.96f, 1.0f)); // sparkle
      break;
    }
    }
  }
}

// The head, its bottom at height `y`: the same standing and sitting.
void addHead(std::vector<ModelBox> &m, const ResolvedLook &look, float y,
             std::optional<float> cover) {
  const size_t first = m.size();
  const glm::vec3 white{0.95f, 0.95f, 0.93f}, lash{0.06f, 0.05f, 0.06f};
  const glm::vec3 nose = look.skin * 0.88f;
  const glm::vec3 mouth = look.skin * glm::vec3(0.62f, 0.42f, 0.42f);
  m.push_back({{-0.20f, y, -0.20f}, {0.40f, 0.40f, 0.40f}, look.skin});       // head
  for (float x : {-0.13f, 0.04f}) {
    m.push_back({{x, y + 0.17f, -0.21f}, {0.09f, 0.07f, 0.015f}, white});     // eyes
    m.push_back({{x + 0.02f, y + 0.171f, -0.215f}, {0.05f, 0.059f, 0.01f}, look.eyes});
    m.push_back({{x + 0.026f, y + 0.203f, -0.219f}, {0.018f, 0.02f, 0.006f}, {1, 1, 1}}); // glint
    m.push_back({{x, y + 0.265f, -0.21f}, {0.09f, 0.02f, 0.015f}, look.hair}); // eyebrows
  }
  m.push_back({{-0.03f, y + 0.11f, -0.225f}, {0.06f, 0.07f, 0.03f}, nose});
  m.push_back({{-0.06f, y + 0.06f, -0.21f}, {0.12f, 0.02f, 0.015f}, mouth});
  if (look.girl)
    for (float x : {-0.135f, 0.035f}) // lashes
      m.push_back({{x, y + 0.24f, -0.218f}, {0.10f, 0.012f, 0.02f}, lash});
  for (size_t i = first; i < m.size(); ++i) m[i].part = ModelPart::Head;
  addHair(m, look, y, cover); // which says for itself what turns with the head
  if (look.glasses) addGlasses(m, y);
  addEarrings(m, look, y);
}

bool helmeted(const ArmorLook &armor) {
  return armorOf(armor[static_cast<int>(ArmorPiece::Helmet)]).has_value();
}

// The head and everything on it. A helmet, or the caller's own hat, takes the
// place of the look's.
void addHeadwear(std::vector<ModelBox> &m, ResolvedLook look, float y, const ArmorLook &armor,
                 bool hatted) {
  if (helmeted(armor) || hatted) look.hat = Hat::None;
  std::optional<float> cover;
  if (helmeted(armor)) cover = kUnderHelmet;
  else if (hatted || hidesHair(look.hat)) cover = kUnderHat;
  addHead(m, look, y, cover);
  addHat(m, look, y);
}

// The girl's narrower body, arms and legs, or the boy's.
struct Build {
  float leg_x, leg_w, body_x, body_w, arm_x, arm_w;
};
Build buildOf(const ResolvedLook &look) {
  if (look.girl) return {0.22f, 0.21f, 0.22f, 0.44f, 0.33f, 0.11f};
  return {0.25f, 0.24f, 0.26f, 0.52f, 0.40f, 0.14f};
}

// The shirt's collar and open neck, and a belt: `hips` is the body's bottom.
void addTorso(std::vector<ModelBox> &m, const ResolvedLook &look, float hips) {
  const Build b = buildOf(look);
  const glm::vec3 leather{0.23f, 0.14f, 0.07f}, brass{0.90f, 0.72f, 0.28f};
  // By corner and size: a difference of two heights wouldn't come out the
  // same standing and sitting.
  auto box = [&](float x, float y, float z, glm::vec3 size, glm::vec3 c) {
    m.push_back({{x, hips + y, z}, size, c});
  };
  box(-b.body_x - 0.004f, 0.001f, -0.132f, {b.body_w + 0.008f, 0.054f, 0.264f}, leather);
  box(-0.035f, 0.006f, -0.14f, {0.07f, 0.043f, 0.008f}, brass);
  box(-0.055f, 0.59f, -0.134f, {0.11f, 0.062f, 0.004f}, look.skin);
  for (float x : {-0.125f, 0.055f})
    box(x, 0.585f, -0.137f, {0.07f, 0.068f, 0.008f}, look.shirt * 0.72f);
}

// A hand or shoe on the end of a limb, swinging about the limb's top
// (`pivot_y`) so it stays on the end of it. Limbs stop where these start:
// overlapping boxes share faces, which flicker.
ModelBox cuff(glm::vec3 offset, glm::vec3 size, glm::vec3 color, int swing, float pivot_y) {
  ModelBox box{offset, size, color, swing};
  box.pivot_y = pivot_y;
  return box;
}

// By ArmorMaterial.
glm::vec3 armorColor(ArmorMaterial material) {
  constexpr std::array<std::array<int, 3>, kArmorMaterials> kRgb = {{{200, 117, 73},
                                                                     {245, 205, 60},
                                                                     {200, 204, 210},
                                                                     {46, 190, 100},
                                                                     {210, 40, 70},
                                                                     {90, 220, 225}}};
  const auto &c = kRgb[static_cast<int>(material)];
  return glm::vec3(c[0], c[1], c[2]) / 255.0f;
}

// The worn pieces, a little bigger than what they cover. No two faces lie in
// the same plane where they overlap, which would flicker.
void addArmor(std::vector<ModelBox> &m, const ResolvedLook &look, const ArmorLook &armor,
              bool seated) {
  const Build b = buildOf(look);
  const float drop = seated ? -0.75f : 0.0f; // everything above the hips
  glm::vec3 color{}, trim{}, light{};
  auto wears = [&](ArmorPiece piece) {
    const std::optional<Armor> a = armorOf(armor[static_cast<int>(piece)]);
    if (!a) return false;
    color = armorColor(a->material);
    trim = color * 0.62f;
    light = glm::min(color * 1.16f + 0.04f, glm::vec3(1.0f));
    return true;
  };
  // By opposite corners. `pivot_y` matters to swinging boxes only.
  ModelPart part = ModelPart::Body; // what the boxes being added belong to
  auto box = [&](glm::vec3 lo, glm::vec3 hi, glm::vec3 c, int swing = 0, float pivot_y = -1.0f) {
    m.push_back(cuff(lo, hi - lo, c, seated ? 0 : swing, pivot_y));
    m.back().part = part;
  };
  // Left then right: where each leg starts and its swing.
  const std::array<std::pair<float, int>, 2> legs = {
      {{-b.leg_x, +1}, {-b.leg_x + b.leg_w + 0.02f, -1}}};
  // A box around a leg, reaching `out` beyond its outer side and `in` beyond
  // its inner one (small, or the two legs' boxes would meet).
  auto aroundLeg = [&](int i, float out, float in, float y0, float y1, float z0, float z1,
                       glm::vec3 c) {
    const float x = legs[i].first;
    part = ModelPart::Legs;
    box({x - (i == 0 ? out : in), y0, z0}, {x + b.leg_w + (i == 0 ? in : out), y1, z1}, c,
        legs[i].second, 0.75f);
    part = ModelPart::Body;
  };
  // The same for an arm, mirrored about the body's middle.
  auto aroundArm = [&](int i, float out, float in, float y0, float y1, float z, glm::vec3 c) {
    const float lo = -b.arm_x - out, hi = -b.body_x + in;
    part = i == 1 ? ModelPart::RightArm : ModelPart::Body;
    box({i == 0 ? lo : -hi, y0 + drop, -z}, {i == 0 ? hi : -lo, y1 + drop, z}, c,
        i == 0 ? -1 : +1, 1.40f);
    part = ModelPart::Body;
  };

  if (wears(ArmorPiece::Helmet)) {
    part = ModelPart::Head;
    const float y = 1.40f + drop; // the head's bottom; the face stays bare
    box({-0.245f, y + 0.29f, -0.245f}, {0.245f, y + 0.45f, 0.245f}, color);
    box({-0.252f, y + 0.288f, -0.252f}, {0.252f, y + 0.325f, 0.252f}, trim); // brim
    box({-0.035f, y + 0.43f, -0.20f}, {0.035f, y + 0.485f, 0.20f}, trim);    // crest
    for (float x : {-0.235f, 0.205f}) // over the ears
      box({x, y + 0.05f, -0.17f}, {x + 0.03f, y + 0.30f, 0.232f}, color);
    box({-0.23f, y + 0.06f, 0.19f}, {0.23f, y + 0.305f, 0.238f}, color); // neck guard
    part = ModelPart::Body;
  }
  if (wears(ArmorPiece::Chestplate)) {
    const float x = b.body_x + 0.012f;
    box({-x, 0.80f + drop, -0.145f}, {x, 1.41f + drop, 0.145f}, color);
    box({-0.16f, 1.02f + drop, -0.152f}, {0.16f, 1.34f + drop, -0.14f}, light);  // breastplate
    box({-0.06f, 1.12f + drop, -0.158f}, {0.06f, 1.24f + drop, -0.152f}, trim);   // emblem
    for (int i : {0, 1}) { // shoulders, and sleeves down to the hands
      aroundArm(i, 0.017f, 0.007f, 0.915f, 1.18f, 0.133f, color);
      aroundArm(i, 0.025f, 0.005f, 1.17f, 1.43f, 0.138f, light);
      aroundArm(i, 0.031f, 0.008f, 1.166f, 1.21f, 0.151f, trim);
    }
  }
  if (wears(ArmorPiece::Leggings)) {
    const float hips = b.body_x + 0.006f, belt = b.body_x + 0.024f;
    box({-hips, 0.73f + drop, -0.138f}, {hips, 0.83f + drop, 0.138f}, color);
    box({-belt, 0.765f + drop, -0.15f}, {belt, 0.815f + drop, 0.15f}, trim);
    color *= 0.82f; // the legs a shade under the chestplate
    for (int i : {0, 1}) {
      const float x = legs[i].first;
      if (seated) {
        aroundLeg(i, 0.015f, 0.006f, -0.006f, 0.252f, -0.25f, 0.134f, color);
        box({x + 0.05f, 0.24f, -0.20f}, {x + b.leg_w - 0.05f, 0.266f, -0.11f}, trim); // knee
      } else {
        aroundLeg(i, 0.015f, 0.006f, 0.22f, 0.76f, -0.134f, 0.134f, color);
        part = ModelPart::Legs;
        box({x + 0.05f, 0.40f, -0.148f}, {x + b.leg_w - 0.05f, 0.49f, -0.12f}, trim,
            legs[i].second, 0.75f);
        part = ModelPart::Body;
      }
    }
  }
  if (wears(ArmorPiece::Gloves)) {
    for (int i : {0, 1}) {
      aroundArm(i, 0.014f, 0.014f, 0.77f, 0.93f, 0.137f, color);
      aroundArm(i, 0.02f, 0.019f, 0.89f, 0.938f, 0.142f, trim);
    }
  }
  if (wears(ArmorPiece::Boots)) {
    for (int i : {0, 1}) {
      if (seated) { // the feet point forwards
        aroundLeg(i, 0.018f, 0.008f, -0.01f, 0.29f, -0.495f, -0.24f, color);
        aroundLeg(i, 0.023f, 0.009f, -0.014f, 0.296f, -0.285f, -0.233f, trim);
      } else {
        aroundLeg(i, 0.018f, 0.008f, -0.005f, 0.24f, -0.155f, 0.15f, color);
        aroundLeg(i, 0.023f, 0.009f, 0.20f, 0.246f, -0.162f, 0.157f, trim);
      }
    }
  }
}

} // namespace

std::vector<ModelBox> playerModel(const ResolvedLook &look, const ArmorLook &armor, bool hatted) {
  const glm::vec3 pants{0.20f, 0.24f, 0.40f}, shoes{0.15f, 0.12f, 0.10f};
  const Build b = buildOf(look);
  const float right_leg = -b.leg_x + b.leg_w + 0.02f;
  std::vector<ModelBox> m = {
      {{-b.leg_x, 0.10f, -0.12f}, {b.leg_w, 0.65f, 0.24f}, pants, +1},  // legs
      {{right_leg, 0.10f, -0.12f}, {b.leg_w, 0.65f, 0.24f}, pants, -1},
      cuff({-b.leg_x, 0.00f, -0.14f}, {b.leg_w, 0.10f, 0.28f}, shoes, +1, 0.75f), // shoes
      cuff({right_leg, 0.00f, -0.14f}, {b.leg_w, 0.10f, 0.28f}, shoes, -1, 0.75f),
      {{-b.body_x, 0.75f, -0.13f}, {b.body_w, 0.65f, 0.26f}, look.shirt}, // body
      {{-b.arm_x, 0.90f, -0.12f}, {b.arm_w, 0.50f, 0.24f}, look.shirt, -1}, // arms
      {{b.body_x, 0.90f, -0.12f}, {b.arm_w, 0.50f, 0.24f}, look.shirt, +1},
      cuff({-b.arm_x, 0.78f, -0.12f}, {b.arm_w, 0.12f, 0.24f}, look.skin, -1, 1.40f), // hands
      cuff({b.body_x, 0.78f, -0.12f}, {b.arm_w, 0.12f, 0.24f}, look.skin, +1, 1.40f),
  };
  for (int i = 0; i < 4; ++i) m[i].part = ModelPart::Legs; // legs and shoes
  m[6].part = m[8].part = ModelPart::RightArm; // the right arm and its hand
  addHeadwear(m, look, 1.40f, armor, hatted);
  addTorso(m, look, 0.75f);
  addArmor(m, look, armor, false);
  return m;
}

std::vector<ModelBox> firstPersonArm(const ResolvedLook &look, const ArmorLook &armor) {
  // In the arm's own space: the grip at the origin, z back toward the elbow,
  // x to the right and y up.
  std::vector<ModelBox> m;
  auto box = [&](glm::vec3 lo, glm::vec3 hi, glm::vec3 c) { m.push_back({lo, hi - lo, c}); };
  auto worn = [&](ArmorPiece piece, glm::vec3 &color) {
    const std::optional<Armor> a = armorOf(armor[static_cast<int>(piece)]);
    if (a) color = armorColor(a->material);
    return a.has_value();
  };
  glm::vec3 glove = look.skin, sleeve = look.shirt;
  const bool gloved = worn(ArmorPiece::Gloves, glove);
  const bool plated = worn(ArmorPiece::Chestplate, sleeve);
  // One square arm, as blocky as the figure's: the hand, then the sleeve.
  box({-0.068f, -0.068f, -0.09f}, {0.068f, 0.068f, 0.15f}, glove);
  if (gloved) box({-0.072f, -0.072f, 0.11f}, {0.072f, 0.072f, 0.149f}, glove * 0.62f);
  box({-0.076f, -0.076f, 0.15f}, {0.076f, 0.076f, 0.19f}, sleeve * (plated ? 0.62f : 0.72f));
  box({-0.074f, -0.074f, 0.19f}, {0.074f, 0.074f, 0.75f}, sleeve);
  return m;
}

glm::vec3 rightShoulder(const ResolvedLook &look) {
  const Build b = buildOf(look);
  return {b.body_x + b.arm_w * 0.5f, 1.40f, 0.0f};
}

glm::vec3 neck() { return {0.0f, 1.40f, 0.0f}; }

glm::mat4 heldItemInHand(const ResolvedLook &look, bool small) {
  const Build b = buildOf(look);
  if (small) { // food and the like: a little thing held up in the fingers
    glm::mat4 m = glm::translate(glm::mat4(1.0f), {b.body_x + b.arm_w * 0.5f, 0.84f, -0.13f});
    m = glm::rotate(m, glm::radians(60.0f), {0, 1, 0});
    m = glm::scale(m, glm::vec3(0.32f));
    return glm::translate(m, {-0.5f, -0.35f, 0.0f});
  }
  // A clenched fist, thumb on top, holds the handle: the blade comes straight
  // out of the hand's front face (-Z in the arm's own space, so it points
  // forward and up with the arm held ready), a touch raised. The guard sits on
  // that face and the handle runs back through the fist. The flat side faces
  // out (+X), so it shows broadside from the side.
  constexpr float kRaise = 10.0f; // degrees above straight out of the face
  const glm::vec3 blade = glm::normalize(glm::vec3(0.0f, std::sin(glm::radians(kRaise)),
                                                   -std::cos(glm::radians(kRaise))));
  const glm::vec3 face(1.0f, 0.0f, 0.0f);
  const glm::vec3 side = glm::cross(blade, face);
  // The picture's x and y run along and across the diagonal its handle and tip
  // lie on; its z is the face's normal (a right-handed turn, so it isn't mirrored).
  const float r = 0.70710678f;
  const glm::mat4 turn(glm::vec4((blade + side) * r, 0.0f), glm::vec4((blade - side) * r, 0.0f),
                       glm::vec4(face, 0.0f), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
  glm::mat4 m = glm::translate(glm::mat4(1.0f), {b.body_x + b.arm_w * 0.5f, 0.84f, 0.05f});
  m *= turn;
  m = glm::scale(m, glm::vec3(0.90f));
  return glm::translate(m, {-0.2f, -0.2f, 0.0f});
}

glm::mat4 heldBlockInHand(const ResolvedLook &look) {
  const Build b = buildOf(look);
  // A small block held out in front of the fist, turned a corner-on so two
  // sides and the top show; the picture's 0..1 cell is its own.
  glm::mat4 m = glm::translate(glm::mat4(1.0f), {b.body_x + b.arm_w * 0.5f, 0.86f, -0.22f});
  m = glm::rotate(m, glm::radians(45.0f), {0, 1, 0});
  m = glm::scale(m, glm::vec3(0.30f));
  return glm::translate(m, glm::vec3(-0.5f));
}

glm::mat4 crouchLean() {
  const glm::vec3 hip{0.0f, 0.75f, 0.0f};
  glm::mat4 m = glm::translate(glm::mat4(1.0f), {0.0f, -kCrouchDrop, 0.0f});
  m = glm::translate(m, hip);
  m = glm::rotate(m, -kCrouchLean, {1, 0, 0}); // forward is -Z
  return glm::translate(m, -hip);
}

std::vector<ModelBox> seatedPlayerModel(const ResolvedLook &look, const ArmorLook &armor) {
  const glm::vec3 pants{0.20f, 0.24f, 0.40f}, shoes{0.15f, 0.12f, 0.10f};
  const Build b = buildOf(look);
  const float right_leg = -b.leg_x + b.leg_w + 0.02f;
  // Everything above the hips sits 0.75 lower than standing.
  std::vector<ModelBox> m = {
      {{-b.leg_x, 0.00f, -0.38f}, {b.leg_w, 0.24f, 0.50f}, pants},  // legs, out in front
      {{right_leg, 0.00f, -0.38f}, {b.leg_w, 0.24f, 0.50f}, pants},
      cuff({-b.leg_x, 0.00f, -0.48f}, {b.leg_w, 0.28f, 0.10f}, shoes, 0, -1.0f), // shoes
      cuff({right_leg, 0.00f, -0.48f}, {b.leg_w, 0.28f, 0.10f}, shoes, 0, -1.0f),
      {{-b.body_x, 0.00f, -0.13f}, {b.body_w, 0.65f, 0.26f}, look.shirt}, // body
      {{-b.arm_x, 0.15f, -0.12f}, {b.arm_w, 0.50f, 0.24f}, look.shirt},   // arms
      {{b.body_x, 0.15f, -0.12f}, {b.arm_w, 0.50f, 0.24f}, look.shirt},
      cuff({-b.arm_x, 0.03f, -0.12f}, {b.arm_w, 0.12f, 0.24f}, look.skin, 0, -1.0f), // hands
      cuff({b.body_x, 0.03f, -0.12f}, {b.arm_w, 0.12f, 0.24f}, look.skin, 0, -1.0f),
  };
  addHeadwear(m, look, 0.65f, armor, false);
  addTorso(m, look, 0.0f);
  addArmor(m, look, armor, true);
  return m;
}

std::optional<glm::vec2> projectToScreen(glm::vec3 point, const glm::mat4 &view_projection,
                                         float width, float height) {
  glm::vec4 clip = view_projection * glm::vec4(point, 1.0f);
  if (clip.w <= 1e-4f) return std::nullopt;
  glm::vec3 ndc = glm::vec3(clip) / clip.w;
  if (ndc.z > 1.0f) return std::nullopt;
  return glm::vec2((ndc.x * 0.5f + 0.5f) * width, (1.0f - (ndc.y * 0.5f + 0.5f)) * height);
}
