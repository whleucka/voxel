#include "entity/player_model.hpp"
#include "entity/arm_pose.hpp"
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <utility>

namespace {
constexpr float kCrouchLean = 0.45f; // radians, forward about the hips
constexpr float kCrouchDrop = 0.06f; // the leaning body sinks a little

// The head, its bottom at height `y`: the same standing and sitting.
void addHead(std::vector<ModelBox> &m, const ResolvedLook &look, float y) {
  const size_t first = m.size();
  const glm::vec3 white{0.95f, 0.95f, 0.93f}, lash{0.06f, 0.05f, 0.06f};
  const glm::vec3 nose = look.skin * 0.88f;
  const glm::vec3 mouth = look.skin * glm::vec3(0.62f, 0.42f, 0.42f);
  m.push_back({{-0.20f, y, -0.20f}, {0.40f, 0.40f, 0.40f}, look.skin});       // head
  m.push_back({{-0.21f, y + 0.30f, -0.21f}, {0.42f, 0.12f, 0.42f}, look.hair}); // hair
  for (float x : {-0.13f, 0.04f}) {
    m.push_back({{x, y + 0.17f, -0.21f}, {0.09f, 0.07f, 0.015f}, white});     // eyes
    m.push_back({{x + 0.02f, y + 0.171f, -0.215f}, {0.05f, 0.059f, 0.01f}, look.eyes});
    m.push_back({{x + 0.026f, y + 0.203f, -0.219f}, {0.018f, 0.02f, 0.006f}, {1, 1, 1}}); // glint
    m.push_back({{x, y + 0.265f, -0.21f}, {0.09f, 0.02f, 0.015f}, look.hair}); // eyebrows
  }
  m.push_back({{-0.03f, y + 0.11f, -0.225f}, {0.06f, 0.07f, 0.03f}, nose});
  m.push_back({{-0.06f, y + 0.06f, -0.21f}, {0.12f, 0.02f, 0.015f}, mouth});
  if (look.girl) {
    m.push_back({{-0.21f, y - 0.20f, 0.10f}, {0.42f, 0.62f, 0.12f}, look.hair}); // long hair, up to the top of the cap
    for (float x : {-0.225f, 0.195f}) // over the ears
      m.push_back({{x, y + 0.02f, -0.06f}, {0.03f, 0.30f, 0.18f}, look.hair});
    for (float x : {-0.21f, 0.17f}) // framing the cheeks
      m.push_back({{x, y + 0.05f, -0.215f}, {0.04f, 0.25f, 0.02f}, look.hair});
    for (float x : {-0.135f, 0.035f}) // lashes
      m.push_back({{x, y + 0.24f, -0.218f}, {0.10f, 0.012f, 0.02f}, lash});
  } else {
    m.push_back({{-0.21f, y + 0.10f, 0.10f}, {0.42f, 0.25f, 0.11f}, look.hair});
    for (float x : {-0.225f, 0.20f}) // ears
      m.push_back({{x, y + 0.13f, -0.04f}, {0.025f, 0.09f, 0.08f}, look.skin});
  }
  // A fringe swept to one side, and a tuft on top.
  m.push_back({{-0.215f, y + 0.285f, -0.222f}, {0.19f, 0.03f, 0.02f}, look.hair});
  m.push_back({{-0.08f, y + 0.42f, -0.12f}, {0.20f, 0.025f, 0.24f}, look.hair});
  for (size_t i = first; i < m.size(); ++i) m[i].part = ModelPart::Head;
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

std::vector<ModelBox> playerModel(const ResolvedLook &look, const ArmorLook &armor) {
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
  addHead(m, look, 1.40f);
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
  addHead(m, look, 0.65f);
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
