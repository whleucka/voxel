#include "entity/arm_pose.hpp"
#include "doctest/doctest.h"
#include <cmath>
#include "entity/entity_interp.hpp"
#include "entity/player_model.hpp"
#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>
#include <set>
#include <utility>

TEST_CASE("a player's colour comes from their name, and names spread out") {
  CHECK(playerColor("Bea") == playerColor("Bea"));
  std::set<std::tuple<float, float, float>> seen;
  for (const char *n : {"Bea", "Cy", "Dad", "Mum", "Ada", "Sam", "Kid_2", "Host", "Zed", "Ivy"}) {
    glm::vec3 c = playerColor(n);
    seen.insert({c.r, c.g, c.b});
  }
  CHECK(seen.size() >= 5);
  CHECK(seen.size() <= kPlayerColors);
}

TEST_CASE("the player figure stands on its feet, about a player tall") {
  auto model = playerModel(resolveLook({}, "Bea"));
  float top = 0.0f, bottom = 1.0f;
  int swinging = 0;
  for (const ModelBox &b : model) {
    top = std::max(top, b.offset.y + b.size.y);
    bottom = std::min(bottom, b.offset.y);
    swinging += b.swing != 0;
  }
  CHECK(bottom == 0.0f);
  CHECK(top == doctest::Approx(1.82f).epsilon(0.02));
  CHECK(swinging == 8); // legs, shoes, arms, hands
}

TEST_CASE("hands and shoes swing with their limbs, and don't overlap them") {
  for (bool girl : {false, true}) {
    PlayerLook look;
    look.figure = girl ? kFigureGirl : 0;
    auto model = playerModel(resolveLook(look, "Bea"));
    auto pivot = [](const ModelBox &b) {
      return b.pivot_y >= 0.0f ? b.pivot_y : b.offset.y + b.size.y;
    };
    for (const ModelBox &cuff : model) {
      if (cuff.swing == 0 || cuff.pivot_y < 0.0f) continue; // the limbs themselves
      int limbs = 0;
      for (const ModelBox &limb : model) {
        if (&limb == &cuff || limb.swing != cuff.swing || limb.pivot_y >= 0.0f) continue;
        if (limb.offset.x != cuff.offset.x) continue;
        ++limbs;
        CHECK(pivot(cuff) == pivot(limb));           // same hinge
        CHECK(limb.offset.y == cuff.offset.y + cuff.size.y); // limb starts where it ends
      }
      CHECK(limbs == 1);
    }
  }
}

namespace {
int countColor(const std::vector<ModelBox> &model, glm::vec3 color) {
  int n = 0;
  for (const ModelBox &b : model) n += b.color == color;
  return n;
}
float width(const std::vector<ModelBox> &model) {
  float lo = 0.0f, hi = 0.0f;
  for (const ModelBox &b : model) {
    lo = std::min(lo, b.offset.x);
    hi = std::max(hi, b.offset.x + b.size.x);
  }
  return hi - lo;
}
const PlayerLook kAllChosen{0, 3, 2, 4, 2}; // green, blond, brown, blue
PlayerLook asGirl(PlayerLook look) {
  look.figure = kFigureGirl;
  return look;
}
} // namespace

TEST_CASE("the defaults keep the shirt from the name, and the old colours") {
  const ResolvedLook look = resolveLook({}, "Bea");
  CHECK(look.shirt == playerColor("Bea"));
  CHECK_FALSE(look.girl);
  CHECK(look.skin == glm::vec3(0.93f, 0.76f, 0.60f));
  CHECK(look.hair == glm::vec3(0.30f, 0.20f, 0.12f));
  CHECK(look.eyes == glm::vec3(0.08f, 0.08f, 0.10f));
}

TEST_CASE("a chosen shirt beats the name, and each part has its own colour") {
  const ResolvedLook look = resolveLook(kAllChosen, "Bea");
  CHECK(look.shirt == lookSwatches(LookPart::Shirt)[3].color);
  CHECK(look.hair == lookSwatches(LookPart::Hair)[2].color);
  CHECK(look.skin == lookSwatches(LookPart::Skin)[4].color);
  CHECK(look.eyes == lookSwatches(LookPart::Eyes)[2].color);
}

TEST_CASE("every Auto shirt colour is one of the shirt swatches") {
  auto shirts = lookSwatches(LookPart::Shirt);
  CHECK(shirts[0].name == std::string_view("auto"));
  bool found = false;
  for (size_t i = 1; i <= kPlayerColors; ++i) found |= shirts[i].color == playerColor("Bea");
  CHECK(found);
}

TEST_CASE("out-of-range values fall back to the defaults") {
  const PlayerLook bad{200, 200, 200, 200, 200, 200};
  CHECK(sanitized(bad) == PlayerLook{});
  CHECK(sanitized(kAllChosen) == kAllChosen);
  CHECK(sanitized(asGirl(kAllChosen)) == asGirl(kAllChosen));
  CHECK(resolveLook(bad, "Bea").skin == resolveLook({}, "Bea").skin);
}

TEST_CASE("names parse back to their values") {
  for (LookPart part : {LookPart::Shirt, LookPart::Hair, LookPart::Skin, LookPart::Eyes}) {
    auto swatches = lookSwatches(part);
    for (size_t i = 0; i < swatches.size(); ++i)
      CHECK(parseSwatch(part, swatches[i].name) == static_cast<uint8_t>(i));
    CHECK_FALSE(parseSwatch(part, "plaid"));
  }
  CHECK(parseFigure("boy") == uint8_t{0});
  CHECK(parseFigure("girl") == kFigureGirl);
  CHECK_FALSE(parseFigure("robot"));
}

TEST_CASE("the face is there on both figures, standing and sitting") {
  for (PlayerLook chosen : {kAllChosen, asGirl(kAllChosen)}) {
    const ResolvedLook look = resolveLook(chosen, "Bea");
    for (const auto &model : {playerModel(look), seatedPlayerModel(look)}) {
      CHECK(countColor(model, {0.95f, 0.95f, 0.93f}) == 2); // eye whites
      CHECK(countColor(model, look.eyes) == 2);             // irises
      CHECK(countColor(model, look.skin * 0.88f) == 1);     // nose
      CHECK(countColor(model, look.skin * glm::vec3(0.62f, 0.42f, 0.42f)) == 1); // mouth
      CHECK(countColor(model, look.hair) >= 4);             // hair, eyebrows
    }
  }
}

TEST_CASE("the head is the same standing and sitting, 0.75 lower") {
  for (PlayerLook chosen : {kAllChosen, asGirl(kAllChosen)}) {
    const ResolvedLook look = resolveLook(chosen, "Bea");
    auto standing = playerModel(look), sitting = seatedPlayerModel(look);
    REQUIRE(standing.size() == sitting.size());
    for (size_t i = 9; i < standing.size(); ++i) {
      CHECK(standing[i].offset.x == sitting[i].offset.x);
      CHECK(standing[i].offset.y == doctest::Approx(sitting[i].offset.y + 0.75f));
      CHECK(standing[i].offset.z == sitting[i].offset.z);
      CHECK(standing[i].size == sitting[i].size);
      CHECK(standing[i].color == sitting[i].color);
    }
  }
}

TEST_CASE("only the girl figure has long hair and lashes, and she is narrower, not shorter") {
  const glm::vec3 lash{0.06f, 0.05f, 0.06f};
  const auto boy = playerModel(resolveLook(kAllChosen, "Bea"));
  const auto girl = playerModel(resolveLook(asGirl(kAllChosen), "Bea"));
  auto hair_bottom = [&](const std::vector<ModelBox> &model) {
    float lowest = 9.0f;
    for (const ModelBox &b : model)
      if (b.color == lookSwatches(LookPart::Hair)[2].color) lowest = std::min(lowest, b.offset.y);
    return lowest;
  };
  CHECK(countColor(boy, lash) == 0);
  CHECK(countColor(girl, lash) == 2);
  CHECK(hair_bottom(girl) < 1.40f); // below the head
  CHECK(hair_bottom(boy) >= 1.40f);
  CHECK(width(girl) < width(boy));
  auto top = [](const std::vector<ModelBox> &model) {
    float t = 0.0f;
    for (const ModelBox &b : model) t = std::max(t, b.offset.y + b.size.y);
    return t;
  };
  CHECK(top(girl) == top(boy));
  int swinging = 0;
  for (const ModelBox &b : girl) swinging += b.swing != 0;
  CHECK(swinging == 8);
}

TEST_CASE("hair covers the back of the head with no gap, on both figures") {
  for (PlayerLook chosen : {kAllChosen, asGirl(kAllChosen)}) {
    const ResolvedLook look = resolveLook(chosen, "Bea");
    for (const auto &model : {playerModel(look), seatedPlayerModel(look)}) {
      std::vector<std::pair<float, float>> spans; // hair behind the back of the head
      for (const ModelBox &b : model)
        if (b.color == look.hair && b.offset.z + b.size.z > 0.20f)
          spans.push_back({b.offset.y, b.offset.y + b.size.y});
      REQUIRE(spans.size() >= 2);
      std::sort(spans.begin(), spans.end());
      float reached = spans[0].first;
      for (const auto &[bottom, top] : spans) {
        CHECK(bottom <= reached); // a strip of bare head if not
        reached = std::max(reached, top);
      }
    }
  }
}

TEST_CASE("camera yaw turns into model yaw") {
  // Camera yaw -90 looks down -Z, which is a model's yaw 0.
  CHECK(playerModelYaw(-90.0f) == 0.0f);
  CHECK(playerModelYaw(0.0f) == 90.0f); // facing +X
}

TEST_CASE("points project onto the screen, and behind the camera they don't") {
  glm::mat4 view = glm::lookAt(glm::vec3(0, 0, 0), glm::vec3(0, 0, -1), glm::vec3(0, 1, 0));
  glm::mat4 proj = glm::perspective(glm::radians(70.0f), 2.0f, 0.1f, 100.0f);
  auto centre = projectToScreen({0, 0, -10}, proj * view, 800, 400);
  REQUIRE(centre);
  CHECK(centre->x == doctest::Approx(400.0f));
  CHECK(centre->y == doctest::Approx(200.0f));
  auto above = projectToScreen({0, 3, -10}, proj * view, 800, 400);
  REQUIRE(above);
  CHECK(above->y < 200.0f); // up is up the screen
  CHECK_FALSE(projectToScreen({0, 0, 10}, proj * view, 800, 400));
}

TEST_CASE("other players are interpolated between snapshots") {
  EntityInterpolator interp;
  EntitySnapshot a, b;
  a.players = {{2, "Bea", {0, 70, 0}, 0.0f, 0.0f, false, false}};
  b.players = {{2, "Bea", {1, 70, 0}, 90.0f, 10.0f, false, false},
               {3, "Cy", {5, 70, 5}, 0.0f, 0.0f, true, false}};
  interp.push(a);
  interp.push(b);
  auto views = interp.players(0.5f);
  REQUIRE(views.size() == 2);
  CHECK(views[0].position.x == doctest::Approx(0.5f));
  CHECK(views[0].yaw == doctest::Approx(45.0f));
  CHECK(views[0].pitch == doctest::Approx(5.0f));
  CHECK(views[0].moving);
  CHECK(views[0].name == "Bea");
  CHECK(views[1].position == glm::vec3(5, 70, 5)); // new: where it is now
  CHECK_FALSE(views[1].moving);
  CHECK(views[1].crouch);
}

namespace {
ArmorLook fullSet(ArmorMaterial material) {
  ArmorLook armor{};
  for (int i = 0; i < kArmorPieces; ++i)
    armor[i] = armorItem(material, static_cast<ArmorPiece>(i));
  return armor;
}
bool sameBox(const ModelBox &a, const ModelBox &b) {
  return a.offset == b.offset && a.size == b.size && a.color == b.color && a.swing == b.swing &&
         a.pivot_y == b.pivot_y;
}
// Two faces pointing the same way, in one plane and overlapping: they flicker.
bool flicker(const ModelBox &a, const ModelBox &b) {
  const glm::vec3 a1 = a.offset + a.size, b1 = b.offset + b.size;
  for (int k = 0; k < 3; ++k) {
    bool overlap = true;
    for (int j : {(k + 1) % 3, (k + 2) % 3})
      overlap &= std::min(a1[j], b1[j]) - std::max(a.offset[j], b.offset[j]) > 1e-4f;
    if (overlap && (std::abs(a.offset[k] - b.offset[k]) < 1e-4f || std::abs(a1[k] - b1[k]) < 1e-4f))
      return true;
  }
  return false;
}
} // namespace

TEST_CASE("armor goes on top of the figure, which stays as it was") {
  for (PlayerLook chosen : {kAllChosen, asGirl(kAllChosen)}) {
    const ResolvedLook look = resolveLook(chosen, "Bea");
    for (bool seated : {false, true}) {
      auto build = [&](const ArmorLook &armor) {
        return seated ? seatedPlayerModel(look, armor) : playerModel(look, armor);
      };
      const auto bare = build({});
      const auto worn = build(fullSet(ArmorMaterial::Ruby));
      REQUIRE(worn.size() > bare.size());
      for (size_t i = 0; i < bare.size(); ++i) CHECK(sameBox(bare[i], worn[i]));
      for (size_t i = bare.size(); i < worn.size(); ++i) {
        if (seated) CHECK(worn[i].swing == 0);
        for (size_t j = 0; j < worn.size(); ++j) {
          if (i == j) continue;
          CAPTURE(i);
          CAPTURE(j);
          CAPTURE(seated);
          CAPTURE(look.girl);
          CHECK_FALSE(flicker(worn[i], worn[j]));
        }
      }
    }
  }
}

TEST_CASE("each armor piece shows alone, in its material's own colour") {
  const ResolvedLook look = resolveLook({}, "Bea");
  const size_t bare = playerModel(look).size();
  std::set<std::tuple<float, float, float>> colours;
  for (int material = 0; material < kArmorMaterials; ++material) {
    for (int piece = 0; piece < kArmorPieces; ++piece) {
      ArmorLook armor{};
      armor[piece] = armorItem(static_cast<ArmorMaterial>(material), static_cast<ArmorPiece>(piece));
      const auto model = playerModel(look, armor);
      REQUIRE(model.size() > bare);
      const glm::vec3 c = model[bare].color;
      colours.insert({c.r, c.g, c.b});
    }
  }
  CHECK(colours.size() == kArmorMaterials);
}

TEST_CASE("armor on limbs swings with them") {
  const ResolvedLook look = resolveLook({}, "Bea");
  const size_t bare = playerModel(look).size();
  const auto model = playerModel(look, fullSet(ArmorMaterial::Iron));
  int swinging = 0;
  for (size_t i = bare; i < model.size(); ++i) {
    const ModelBox &b = model[i];
    if (!b.swing) continue;
    ++swinging;
    const float x = b.offset.x + b.size.x * 0.5f;
    const bool arm = b.pivot_y == 1.40f;
    CHECK((arm || b.pivot_y == 0.75f));
    CHECK(b.swing == ((x < 0.0f) != arm ? 1 : -1)); // as the limb under it
  }
  CHECK(swinging == 18);
}

TEST_CASE("a chestplate covers the arms from shoulder to hand") {
  for (PlayerLook chosen : {PlayerLook{}, asGirl({})}) {
    const ResolvedLook look = resolveLook(chosen, "Bea");
    ArmorLook armor{};
    armor[static_cast<int>(ArmorPiece::Chestplate)] = ItemId::IRON_CHESTPLATE;
    const size_t bare = playerModel(look).size();
    const auto model = playerModel(look, armor);
    // Up each arm's middle, clear of the hand: armor all the way.
    for (const ModelBox &arm : playerModel(look)) {
      if (!arm.swing || arm.offset.y != 0.90f) continue;
      const float x = arm.offset.x + arm.size.x * 0.5f;
      for (float y = 0.92f; y < 1.40f; y += 0.01f) {
        bool covered = false;
        for (size_t i = bare; i < model.size(); ++i) {
          const ModelBox &b = model[i];
          covered |= x > b.offset.x && x < b.offset.x + b.size.x && y >= b.offset.y &&
                     y <= b.offset.y + b.size.y && b.swing == arm.swing;
        }
        CAPTURE(y);
        CHECK(covered);
      }
    }
  }
}

// ─── Posing: the head and the right arm ────────────────────────────────

namespace {

int count(const std::vector<ModelBox> &m, ModelPart part) {
  return static_cast<int>(
      std::count_if(m.begin(), m.end(), [&](const ModelBox &b) { return b.part == part; }));
}

ArmorLook wearing(ItemId helmet, ItemId chest) {
  ArmorLook a{};
  a[static_cast<int>(ArmorPiece::Helmet)] = helmet;
  a[static_cast<int>(ArmorPiece::Chestplate)] = chest;
  return a;
}

} // namespace

TEST_CASE("the right arm and its hand are tagged to be posed, and nothing else swinging is") {
  for (bool girl : {false, true}) {
    PlayerLook look;
    look.figure = girl ? kFigureGirl : 0;
    auto model = playerModel(resolveLook(look, "Bea"));
    CHECK(count(model, ModelPart::RightArm) == 2); // the arm and the hand
    for (const ModelBox &b : model)
      if (b.part == ModelPart::RightArm) {
        CHECK(b.swing == +1);
        CHECK(b.offset.x > 0.0f); // the +x side is the right
      }
  }
}

TEST_CASE("the head, its face and hair are tagged to turn with the look") {
  auto model = playerModel(resolveLook({}, "Bea"));
  CHECK(count(model, ModelPart::Head) >= 8);
  for (const ModelBox &b : model)
    if (b.part == ModelPart::Head) CHECK(b.offset.y >= 1.40f - 0.25f); // up in the head
  // Nothing from the neck down is.
  for (const ModelBox &b : model)
    if (b.offset.y + b.size.y <= 1.40f) CHECK(b.part != ModelPart::Head);
}

TEST_CASE("worn armor turns with what it covers") {
  const ArmorLook iron = wearing(armorItem(ArmorMaterial::Iron, ArmorPiece::Helmet),
                                 armorItem(ArmorMaterial::Iron, ArmorPiece::Chestplate));
  auto bare = playerModel(resolveLook({}, "Bea"));
  auto worn = playerModel(resolveLook({}, "Bea"), iron);
  // A helmet's boxes go with the head; the right sleeve goes with the arm and
  // the left one stays.
  CHECK(count(worn, ModelPart::Head) > count(bare, ModelPart::Head));
  const int sleeves = count(worn, ModelPart::RightArm) - count(bare, ModelPart::RightArm);
  CHECK(sleeves == 3);
  for (const ModelBox &b : worn)
    if (b.part == ModelPart::RightArm) CHECK(b.swing == +1);
  // And the seated figure's, though it isn't posed, are tagged the same way.
  CHECK(count(seatedPlayerModel(resolveLook({}, "Bea"), iron), ModelPart::Head) > 8);
}

TEST_CASE("a held item's handle is in the right fist, its blade out to the side") {
  for (bool girl : {false, true}) {
    PlayerLook look;
    look.figure = girl ? kFigureGirl : 0;
    const ResolvedLook r = resolveLook(look, "Bea");
    const glm::mat4 m = heldItemInHand(r);
    const glm::vec3 grip = glm::vec3(m * glm::vec4(0.2f, 0.2f, 0.0f, 1.0f));
    const glm::vec3 tip = glm::vec3(m * glm::vec4(0.9f, 0.9f, 0.0f, 1.0f));
    auto model = playerModel(r);
    const ModelBox &hand = model[8];
    CHECK(hand.part == ModelPart::RightArm);
    // The grip is at the middle of the hand's front face.
    CHECK(grip.x >= hand.offset.x);
    CHECK(grip.x <= hand.offset.x + hand.size.x);
    // The grip is low on it, so the guard above the handle is on the face.
    CHECK(grip.y >= hand.offset.y - 0.1f);
    CHECK(grip.y <= hand.offset.y + hand.size.y);
    const glm::vec3 guard = glm::vec3(m * glm::vec4(0.35f, 0.35f, 0.0f, 1.0f));
    CHECK(guard.y >= hand.offset.y);
    CHECK(guard.y <= hand.offset.y + hand.size.y + 0.05f);
    CHECK(grip.z >= hand.offset.z);          // through the middle of the fist
    CHECK(grip.z <= hand.offset.z + hand.size.z);
    // The tip is out in front (-Z) and higher.
    CHECK(tip.z < grip.z - 0.6f);  // out of the hand's front face, pointing forward
    CHECK(tip.y >= grip.y);        // level with the hand or a touch above
    CHECK(std::abs(tip.x - grip.x) < 0.05f); // not leaning to either side
    const glm::vec3 guard2 = glm::vec3(m * glm::vec4(0.35f, 0.35f, 0.0f, 1.0f));
    CHECK(guard2.z <= hand.offset.z + 0.02f); // the guard is at the front face
    CHECK(guard2.z >= hand.offset.z - 0.08f);
    CHECK(glm::length(tip - grip) > 0.7f);  // a long blade, as tall as the head above the fist
    CHECK(glm::length(tip - grip) < 1.1f);
  }
}

TEST_CASE("an axe's edge faces down and forward in the fist, not back at its holder") {
  const ResolvedLook r = resolveLook({}, "Bea");
  auto at = [](const glm::mat4 &m, float x, float y) {
    return glm::vec3(m * glm::vec4(x, y, 0.0f, 1.0f));
  };
  const glm::mat4 plain = heldItemInHand(r), turned = heldItemInHand(r, HandGrip::EdgeDown);
  // Held in the same place, by the same handle.
  for (float d : {0.2f, 0.9f}) CHECK(glm::distance(at(plain, d, d), at(turned, d, d)) < 1e-4f);
  // The head is drawn on the picture's upper left.
  CHECK(at(turned, 0.45f, 0.85f).y < at(turned, 0.65f, 0.65f).y - 0.1f);
  CHECK(at(plain, 0.45f, 0.85f).y > at(plain, 0.65f, 0.65f).y + 0.1f);
  // Turned over, not mirrored.
  CHECK(glm::determinant(glm::mat3(turned)) > 0.0f);
}

TEST_CASE("a bow is held by its middle and a watering can by its loop") {
  const ResolvedLook r = resolveLook({}, "Bea");
  const ModelBox hand = playerModel(r)[8];
  struct Held {
    HandGrip grip;
    float raise;
    glm::vec2 at; // the point on the picture that's in the fist
  };
  for (const Held &h : {Held{HandGrip::Bow, kArmAim, {0.70f, 0.52f}},
                        Held{HandGrip::Hanging, kArmReady, {0.36f, 0.88f}},
                        Held{HandGrip::Bucket, kArmReady, {0.50f, 0.90f}}}) {
    const glm::mat4 m = heldItemInHand(r, h.grip);
    const glm::vec3 fist(m * glm::vec4(h.at, 0.0f, 1.0f));
    for (int i = 0; i < 3; ++i) {
      CHECK(fist[i] >= hand.offset[i]);
      CHECK(fist[i] <= hand.offset[i] + hand.size[i]);
    }
    // With the arm raised to use it, the picture stands upright, its right side forward.
    const glm::mat4 posed = glm::rotate(glm::mat4(1.0f), h.raise, {1, 0, 0}) * m;
    const glm::vec3 right = glm::normalize(glm::vec3(posed[0])), up = glm::normalize(glm::vec3(posed[1]));
    CHECK(right.z == doctest::Approx(-1.0f));
    CHECK(up.y == doctest::Approx(1.0f));
    CHECK(glm::determinant(glm::mat3(m)) > 0.0f);
  }
}

TEST_CASE("the shoulder and neck are where the arm and head turn") {
  const ResolvedLook r = resolveLook({}, "Bea");
  CHECK(rightShoulder(r).y == doctest::Approx(1.40f)); // top of the arm
  CHECK(rightShoulder(r).x > 0.0f);
  CHECK(neck().y == doctest::Approx(1.40f));          // bottom of the head
  CHECK(neck().x == 0.0f);
}

// ─── Crouching and held blocks ─────────────────────────────────────────

TEST_CASE("legs and shoes are tagged to stay put in a crouch, armor on them too") {
  const ResolvedLook r = resolveLook({}, "Bea");
  auto bare = playerModel(r);
  CHECK(count(bare, ModelPart::Legs) == 4);
  for (const ModelBox &b : bare)
    if (b.part == ModelPart::Legs) CHECK(b.offset.y + b.size.y <= 0.76f);
  const ArmorLook legs = [] {
    ArmorLook a{};
    a[static_cast<int>(ArmorPiece::Leggings)] = armorItem(ArmorMaterial::Iron, ArmorPiece::Leggings);
    a[static_cast<int>(ArmorPiece::Boots)] = armorItem(ArmorMaterial::Iron, ArmorPiece::Boots);
    return a;
  }();
  auto worn = playerModel(r, legs);
  CHECK(count(worn, ModelPart::Legs) > 4);
  // Whatever swings below the hips is a leg; the arms' boxes never are.
  for (const ModelBox &b : worn) {
    if (b.swing != 0 && b.offset.y + b.size.y <= 0.8f) CHECK(b.part == ModelPart::Legs);
    if (b.part == ModelPart::Legs) CHECK(b.swing != 0);
  }
}

TEST_CASE("a crouch leans the body forward from the hips and lowers it") {
  const glm::mat4 lean = crouchLean();
  const glm::vec3 neck_at = glm::vec3(lean * glm::vec4(neck(), 1.0f));
  CHECK(neck_at.z < -0.2f);      // forward is -Z
  CHECK(neck_at.y < neck().y);   // and down
  CHECK(neck_at.y > 1.0f);       // but not folded in half
  // The hips hardly move: only the little sink.
  const glm::vec3 hip = glm::vec3(lean * glm::vec4(0.0f, 0.75f, 0.0f, 1.0f));
  CHECK(hip.z == doctest::Approx(0.0f));
  CHECK(hip.y == doctest::Approx(0.75f - 0.06f));
  // Still the same size: no stretching.
  CHECK(glm::length(glm::vec3(lean * glm::vec4(0, 1, 0, 0))) == doctest::Approx(1.0f));
}

TEST_CASE("a held block sits in front of the right fist, about a third of a block across") {
  for (bool girl : {false, true}) {
    PlayerLook look;
    look.figure = girl ? kFigureGirl : 0;
    const ResolvedLook r = resolveLook(look, "Bea");
    const glm::mat4 m = heldBlockInHand(r);
    auto model = playerModel(r);
    const ModelBox &hand = model[8];
    const glm::vec3 centre = glm::vec3(m * glm::vec4(0.5f, 0.5f, 0.5f, 1.0f));
    CHECK(centre.x >= hand.offset.x);
    CHECK(centre.x <= hand.offset.x + hand.size.x);
    CHECK(centre.y == doctest::Approx(hand.offset.y + hand.size.y * 0.5f).epsilon(0.15));
    CHECK(centre.z < hand.offset.z);                // out in front of the fist
    CHECK(centre.z > hand.offset.z - 0.25f);        // not floating off
    const float edge = glm::length(glm::vec3(m * glm::vec4(1, 0, 0, 1)) - glm::vec3(m * glm::vec4(0, 0, 0, 1)));
    CHECK(edge == doctest::Approx(0.30f));
  }
}

// ─── Hair styles ───────────────────────────────────────────────────────

namespace {

constexpr uint8_t kStyles = std::size(kHairStyleNames);

PlayerLook styled(uint8_t figure, uint8_t style) {
  PlayerLook look = kAllChosen;
  look.figure = figure;
  look.hair_style = style;
  return look;
}
uint8_t value(HairStyle style) { return static_cast<uint8_t>(style); }

bool sameModel(const std::vector<ModelBox> &a, const std::vector<ModelBox> &b) {
  return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const ModelBox &x, const ModelBox &y) {
    return sameBox(x, y) && x.part == y.part;
  });
}

// The highest and lowest of the boxes in the hair's colour or its shades.
std::pair<float, float> hairReach(const std::vector<ModelBox> &model, const ResolvedLook &look) {
  float low = 9.0f, high = 0.0f;
  for (const ModelBox &b : model)
    if (b.color == look.hair) {
      low = std::min(low, b.offset.y);
      high = std::max(high, b.offset.y + b.size.y);
    }
  return {low, high};
}

} // namespace

TEST_CASE("hair styles have names, parse back, and default to auto") {
  CHECK(kStyles == value(HairStyle::Bald) + 1);
  CHECK(PlayerLook{}.hair_style == value(HairStyle::Auto));
  CHECK(kHairStyleNames[0] == std::string_view("auto"));
  for (uint8_t i = 0; i < kStyles; ++i) CHECK(parseHairStyle(kHairStyleNames[i]) == i);
  CHECK_FALSE(parseHairStyle("mullet"));
  CHECK(sanitized(styled(0, kStyles)).hair_style == 0);
  CHECK(sanitized(styled(0, kStyles - 1)).hair_style == kStyles - 1);
}

TEST_CASE("auto stays auto, and any style goes on either figure") {
  for (uint8_t figure : {uint8_t(0), kFigureGirl})
    for (uint8_t style = 0; style < kStyles; ++style)
      CHECK(value(resolveLook(styled(figure, style), "Bea").hair_style) == style);
}

TEST_CASE("auto is the hair each figure had before there were styles") {
  const float chin = 1.40f;
  for (bool girl : {false, true}) {
    const ResolvedLook look = resolveLook(styled(girl ? kFigureGirl : 0, 0), "Bea");
    std::vector<std::pair<glm::vec3, glm::vec3>> was = {
        {{-0.21f, 0.30f, -0.21f}, {0.42f, 0.12f, 0.42f}},
        {{-0.215f, 0.285f, -0.222f}, {0.19f, 0.03f, 0.02f}},
        {{-0.08f, 0.42f, -0.12f}, {0.20f, 0.025f, 0.24f}},
    };
    if (girl) {
      was.push_back({{-0.21f, -0.20f, 0.10f}, {0.42f, 0.62f, 0.12f}});
      for (float x : {-0.225f, 0.195f}) was.push_back({{x, 0.02f, -0.06f}, {0.03f, 0.30f, 0.18f}});
      for (float x : {-0.21f, 0.17f}) was.push_back({{x, 0.05f, -0.215f}, {0.04f, 0.25f, 0.02f}});
    } else {
      was.push_back({{-0.21f, 0.10f, 0.10f}, {0.42f, 0.25f, 0.11f}});
    }
    const auto model = playerModel(look);
    int hairs = 0;
    for (const ModelBox &b : model)
      hairs += b.color == look.hair && b.size.y != 0.02f; // not the eyebrows
    CHECK(hairs == static_cast<int>(was.size()));
    for (const auto &[at, size] : was)
      CHECK(std::count_if(model.begin(), model.end(), [&](const ModelBox &b) {
              return b.color == look.hair && b.part == ModelPart::Head && b.size == size &&
                     b.offset == glm::vec3(at.x, chin + at.y, at.z);
            }) == 1);
  }
}

TEST_CASE("every style is a different shape") {
  for (uint8_t figure : {uint8_t(0), kFigureGirl})
    for (uint8_t a = 1; a < kStyles; ++a)
      for (uint8_t b = a + 1; b < kStyles; ++b) {
        CAPTURE(a);
        CAPTURE(b);
        CHECK_FALSE(sameModel(playerModel(resolveLook(styled(figure, a), "Bea")),
                              playerModel(resolveLook(styled(figure, b), "Bea"))));
      }
}

TEST_CASE("no style flickers, standing or sitting, bare-headed or covered") {
  for (uint8_t figure : {uint8_t(0), kFigureGirl})
    for (uint8_t style = 0; style < kStyles; ++style) {
      const ResolvedLook look = resolveLook(styled(figure, style), "Bea");
      const std::vector<ModelBox> models[] = {
          playerModel(look),
          seatedPlayerModel(look),
          playerModel(look, {}, true),
          playerModel(look, fullSet(ArmorMaterial::Ruby)),
          seatedPlayerModel(look, fullSet(ArmorMaterial::Ruby)),
      };
      for (const auto &model : models)
        for (size_t i = 0; i < model.size(); ++i)
          for (size_t j = i + 1; j < model.size(); ++j) {
            // In one colour a shared face can't be seen to flicker.
            if (model[i].color == model[j].color) continue;
            // The first nine are the limbs and body, which no style touches.
            // (Sitting, the legs' sides have always met the body's.)
            if (j < 9) continue;
            CAPTURE(figure);
            CAPTURE(style);
            CAPTURE(i);
            CAPTURE(j);
            CHECK_FALSE(flicker(model[i], model[j]));
          }
    }
}

TEST_CASE("every style sits and turns like the rest of the head") {
  for (uint8_t figure : {uint8_t(0), kFigureGirl})
    for (uint8_t style = 1; style < kStyles; ++style) {
      CAPTURE(style);
      const ResolvedLook look = resolveLook(styled(figure, style), "Bea");
      const auto standing = playerModel(look), sitting = seatedPlayerModel(look);
      REQUIRE(standing.size() == sitting.size());
      for (size_t i = 9; i < standing.size(); ++i) {
        CHECK(standing[i].offset.y == doctest::Approx(sitting[i].offset.y + 0.75f));
        CHECK(standing[i].size == sitting[i].size);
        CHECK(standing[i].part == sitting[i].part);
      }
      for (const ModelBox &b : standing) {
        if (b.part == ModelPart::Head) CHECK(b.offset.y >= 1.40f - 0.25f);
        if (b.color == look.hair && b.offset.y >= 1.40f)
          CHECK(b.part == ModelPart::Head);
        CHECK(b.offset.y + b.size.y <= 2.10f); // not towering
      }
    }
}

TEST_CASE("ears show unless the style covers them") {
  for (uint8_t figure : {uint8_t(0), kFigureGirl})
    for (uint8_t style = 1; style < kStyles; ++style) {
      CAPTURE(style);
      const ResolvedLook look = resolveLook(styled(figure, style), "Bea");
      int ears = 0;
      for (const ModelBox &b : playerModel(look))
        ears += b.color == look.skin && b.size.x == 0.025f;
      const HairStyle s = look.hair_style;
      const bool covered = s == HairStyle::Long || s == HairStyle::Braids || s == HairStyle::Curly;
      CHECK(ears == (covered ? 0 : 2));
    }
}

TEST_CASE("lashes go with the girl figure, whatever the hair") {
  const glm::vec3 lash{0.06f, 0.05f, 0.06f};
  for (uint8_t style = 0; style < kStyles; ++style) {
    CHECK(countColor(playerModel(resolveLook(styled(kFigureGirl, style), "Bea")), lash) == 2);
    CHECK(countColor(playerModel(resolveLook(styled(0, style), "Bea")), lash) == 0);
  }
}

TEST_CASE("a helmet or hat hides the top of the hair, and what hangs still shows") {
  ArmorLook helmet{};
  helmet[static_cast<int>(ArmorPiece::Helmet)] = ItemId::IRON_HELMET;
  for (uint8_t figure : {uint8_t(0), kFigureGirl})
    for (uint8_t style = 1; style < kStyles; ++style) {
      CAPTURE(style);
      const ResolvedLook look = resolveLook(styled(figure, style), "Bea");
      const auto bare = playerModel(look);
      const auto armored = playerModel(look, helmet);
      // Nothing of the figure's own pokes out above or beside the shell.
      for (const auto &model : {armored, seatedPlayerModel(look, helmet)}) {
        const float chin = model.size() && model[0].offset.y == 0.10f ? 1.40f : 0.65f;
        for (const ModelBox &b : model) {
          if (b.color != look.hair || b.offset.y + b.size.y <= chin + 0.30f) continue;
          CHECK(b.offset.y + b.size.y <= chin + 0.45f);
          CHECK(std::abs(b.offset.x) <= 0.245f);
          CHECK(std::abs(b.offset.x + b.size.x) <= 0.245f);
          CHECK(b.offset.z + b.size.z <= 0.245f);
        }
      }
      CHECK(hairReach(playerModel(look, {}, true), look).second <= 1.40f + 0.447f);
      const HairStyle s = look.hair_style;
      if (s == HairStyle::Long || s == HairStyle::Ponytail || s == HairStyle::Braids)
        CHECK(hairReach(armored, look).first == hairReach(bare, look).first);
    }
}

// ─── Hats, glasses and earrings ────────────────────────────────────────

namespace {

constexpr uint8_t kHats = std::size(kHatNames), kEars = std::size(kEarringNames);

PlayerLook wearing(PlayerLook look, uint8_t hat, uint8_t glasses = 0, uint8_t earrings = 0) {
  look.hat = hat;
  look.glasses = glasses;
  look.earrings = earrings;
  return look;
}

// The boxes of `worn` that `bare` doesn't have.
std::vector<ModelBox> added(const std::vector<ModelBox> &bare, std::vector<ModelBox> worn) {
  for (const ModelBox &b : bare) {
    auto it = std::find_if(worn.begin(), worn.end(), [&](const ModelBox &w) {
      return sameBox(w, b) && w.part == b.part;
    });
    if (it != worn.end()) worn.erase(it);
  }
  return worn;
}

// One of each thing there is to wear.
std::vector<PlayerLook> eachThing(PlayerLook look) {
  std::vector<PlayerLook> out;
  for (uint8_t hat = 1; hat < kHats; ++hat) out.push_back(wearing(look, hat));
  out.push_back(wearing(look, 0, 1));
  for (uint8_t ear = 1; ear < kEars; ++ear) out.push_back(wearing(look, 0, 0, ear));
  return out;
}

} // namespace

TEST_CASE("things to wear have names, parse back, and default to nothing") {
  CHECK(PlayerLook{}.hat == 0);
  CHECK(PlayerLook{}.glasses == 0);
  CHECK(PlayerLook{}.earrings == 0);
  CHECK(kHats == static_cast<int>(Hat::Cowboy) + 1);
  CHECK(kEars == static_cast<int>(Earrings::Gems) + 1);
  for (uint8_t i = 0; i < kHats; ++i) CHECK(parseHat(kHatNames[i]) == i);
  for (uint8_t i = 0; i < 2; ++i) CHECK(parseGlasses(kGlassesNames[i]) == i);
  for (uint8_t i = 0; i < kEars; ++i) CHECK(parseEarrings(kEarringNames[i]) == i);
  CHECK_FALSE(parseHat("crown"));
  CHECK_FALSE(parseGlasses("yes"));
  CHECK_FALSE(parseEarrings("diamonds"));
  CHECK(sanitized(wearing({}, kHats, 2, kEars)) == PlayerLook{});
  const PlayerLook last = wearing({}, kHats - 1, 1, kEars - 1);
  CHECK(sanitized(last) == last);
  const ResolvedLook r = resolveLook(last, "Bea");
  CHECK(r.hat == Hat::Cowboy);
  CHECK(r.glasses);
  CHECK(r.earrings == Earrings::Gems);
}

TEST_CASE("each thing worn is its own shape, on the head, over the same figure") {
  for (uint8_t figure : {uint8_t(0), kFigureGirl}) {
    PlayerLook base = kAllChosen; // the figure's own hair, which nothing here sticks out of
    base.figure = figure;
    const auto bare = playerModel(resolveLook(base, "Bea"));
    std::vector<std::vector<ModelBox>> seen;
    for (const PlayerLook &look : eachThing(base)) {
      const auto worn = playerModel(resolveLook(look, "Bea"));
      const auto extra = added(bare, worn);
      REQUIRE_FALSE(extra.empty());
      CHECK(worn.size() == bare.size() + extra.size()); // nothing of the figure changes
      for (const ModelBox &b : extra) CHECK(b.part == ModelPart::Head);
      for (const auto &other : seen) CHECK_FALSE(sameModel(extra, other));
      seen.push_back(extra);
    }
  }
}

TEST_CASE("nothing worn flickers, with any hair, standing, sitting or armored") {
  for (uint8_t figure : {uint8_t(0), kFigureGirl})
    for (uint8_t style = 0; style < kStyles; ++style)
      for (uint8_t hat = 0; hat < kHats; ++hat) {
        const uint8_t ear = (hat + style) % kEars;
        const ResolvedLook look =
            resolveLook(wearing(styled(figure, style), hat, 1, ear), "Bea");
        const std::vector<ModelBox> models[] = {
            playerModel(look),
            seatedPlayerModel(look),
            playerModel(look, fullSet(ArmorMaterial::Ruby)),
            seatedPlayerModel(look, fullSet(ArmorMaterial::Ruby)),
        };
        for (const auto &model : models)
          for (size_t i = 0; i < model.size(); ++i)
            for (size_t j = std::max<size_t>(i + 1, 9); j < model.size(); ++j) {
              if (model[i].color == model[j].color) continue;
              CAPTURE(figure);
              CAPTURE(style);
              CAPTURE(hat);
              CAPTURE(ear);
              CAPTURE(i);
              CAPTURE(j);
              CHECK_FALSE(flicker(model[i], model[j]));
            }
      }
}

TEST_CASE("what is worn sits with the head, and a hat doesn't tower") {
  for (uint8_t figure : {uint8_t(0), kFigureGirl})
    for (uint8_t style = 0; style < kStyles; ++style)
      for (uint8_t hat = 0; hat < kHats; ++hat) {
        const ResolvedLook look = resolveLook(
            wearing(styled(figure, style), hat, 1, 1 + hat % (kEars - 1)), "Bea");
        const auto standing = playerModel(look), sitting = seatedPlayerModel(look);
        REQUIRE(standing.size() == sitting.size());
        for (size_t i = 9; i < standing.size(); ++i) {
          CHECK(standing[i].offset.y == doctest::Approx(sitting[i].offset.y + 0.75f));
          CHECK(standing[i].size == sitting[i].size);
          CHECK(standing[i].part == sitting[i].part);
          CHECK(standing[i].offset.y + standing[i].size.y <= 2.15f);
        }
      }
}

TEST_CASE("a helmet, or a hat of the caller's, takes the place of the look's") {
  ArmorLook helmet{};
  helmet[static_cast<int>(ArmorPiece::Helmet)] = ItemId::IRON_HELMET;
  for (uint8_t style = 0; style < kStyles; ++style) {
    const ResolvedLook none = resolveLook(styled(kFigureGirl, style), "Bea");
    for (uint8_t hat = 1; hat < kHats; ++hat) {
      const ResolvedLook look = resolveLook(wearing(styled(kFigureGirl, style), hat), "Bea");
      CHECK(sameModel(playerModel(look, helmet), playerModel(none, helmet)));
      CHECK(sameModel(seatedPlayerModel(look, helmet), seatedPlayerModel(none, helmet)));
      CHECK(sameModel(playerModel(look, {}, true), playerModel(none, {}, true)));
    }
  }
}

TEST_CASE("the cap, beanie and cowboy hat have the hair tucked under them") {
  for (uint8_t figure : {uint8_t(0), kFigureGirl})
    for (uint8_t style = 0; style < kStyles; ++style)
      for (Hat hat : {Hat::Cap, Hat::Beanie, Hat::Cowboy}) {
        CAPTURE(style);
        const ResolvedLook look =
            resolveLook(wearing(styled(figure, style), static_cast<uint8_t>(hat)), "Bea");
        for (const ModelBox &b : playerModel(look)) {
          if (b.color != look.hair || b.offset.y + b.size.y <= 1.40f + 0.361f) continue;
          CHECK(std::abs(b.offset.x) <= 0.232f);
          CHECK(std::abs(b.offset.x + b.size.x) <= 0.232f);
          CHECK(std::abs(b.offset.z) <= 0.232f);
          CHECK(std::abs(b.offset.z + b.size.z) <= 0.232f);
          CHECK(b.offset.y + b.size.y <= 1.40f + 0.447f);
        }
      }
}

TEST_CASE("earrings stand out past the hair beside them, on both ears") {
  for (uint8_t figure : {uint8_t(0), kFigureGirl})
    for (uint8_t style = 0; style < kStyles; ++style)
      for (uint8_t ear = 1; ear < kEars; ++ear) {
        CAPTURE(figure);
        CAPTURE(style);
        CAPTURE(ear);
        const PlayerLook base = styled(figure, style);
        const ResolvedLook look = resolveLook(wearing(base, 0, 0, ear), "Bea");
        const auto bare = playerModel(resolveLook(base, "Bea"));
        const auto rings = added(bare, playerModel(look));
        for (float side : {-1.0f, 1.0f}) {
          auto outer = [&](const ModelBox &b) {
            return side < 0.0f ? -b.offset.x : b.offset.x + b.size.x;
          };
          float ring = 0.0f, hair = 0.0f;
          for (const ModelBox &b : rings) ring = std::max(ring, outer(b));
          for (const ModelBox &b : bare) {
            const bool beside = b.offset.y < 1.55f && b.offset.y + b.size.y > 1.42f &&
                                b.offset.z < -0.01f && b.offset.z + b.size.z > -0.06f &&
                                b.color != look.shirt;
            if (beside) hair = std::max(hair, outer(b));
          }
          CHECK(ring >= hair + 0.04f);
        }
        for (const ModelBox &b : rings) CHECK(b.offset.y >= 1.40f); // clear of the shoulders
      }
}

// ─── Outfits ────────────────────────────────────────────────────────────

namespace {

// Every top with every bottom, on both figures.
std::vector<PlayerLook> everyOutfit() {
  std::vector<PlayerLook> out;
  for (uint8_t figure : {uint8_t(0), kFigureGirl})
    for (uint8_t top = 0; top < std::size(kTopNames); ++top)
      for (uint8_t bottom = 0; bottom < std::size(kBottomNames); ++bottom)
        out.push_back({.figure = figure, .shirt = 3, .top = top, .bottom = bottom,
                       .bottom_colour = 1, .shoe_colour = 4});
  return out;
}
std::vector<ModelBox> built(const PlayerLook &look, const ArmorLook &armor, bool seated) {
  const ResolvedLook r = resolveLook(look, "Bea");
  return seated ? seatedPlayerModel(r, armor) : playerModel(r, armor);
}
bool inside(const ModelBox &b, glm::vec3 p) {
  for (int k = 0; k < 3; ++k)
    if (p[k] < b.offset[k] - 1e-4f || p[k] > b.offset[k] + b.size[k] + 1e-4f) return false;
  return true;
}

} // namespace

TEST_CASE("the default outfit is the figure as it was, in the old trouser and shoe colours") {
  const ResolvedLook look = resolveLook({}, "Bea");
  CHECK(look.top == TopStyle::Classic);
  CHECK(look.bottom == BottomStyle::Classic);
  CHECK(look.bottom_colour == glm::vec3(0.20f, 0.24f, 0.40f));
  CHECK(look.shoe_colour == glm::vec3(0.15f, 0.12f, 0.10f));
  for (bool seated : {false, true}) {
    const auto model = built({}, {}, seated);
    CHECK(model[0].color == look.bottom_colour);
    CHECK(model[2].color == look.shoe_colour);
    CHECK(model[5].color == look.shirt);
    CHECK(countColor(model, look.bottom_colour) == 2); // the legs, nothing added
    CHECK(countColor(model, look.shoe_colour) == 2);
  }
}

TEST_CASE("outfit names and swatches parse back, and bad values are the defaults") {
  for (size_t i = 0; i < std::size(kTopNames); ++i)
    CHECK(parseTop(kTopNames[i]) == static_cast<uint8_t>(i));
  for (size_t i = 0; i < std::size(kBottomNames); ++i)
    CHECK(parseBottom(kBottomNames[i]) == static_cast<uint8_t>(i));
  CHECK_FALSE(parseTop("toga"));
  CHECK_FALSE(parseBottom("kilt"));
  for (LookPart part : {LookPart::Bottom, LookPart::Shoes}) {
    const auto swatches = lookSwatches(part);
    for (size_t i = 0; i < swatches.size(); ++i) {
      CHECK(parseSwatch(part, swatches[i].name) == static_cast<uint8_t>(i));
      PlayerLook look;
      lookField(look, part) = static_cast<uint8_t>(i);
      CHECK(sanitized(look) == look);
    }
    PlayerLook bad;
    lookField(bad, part) = static_cast<uint8_t>(swatches.size());
    CHECK(sanitized(bad) == PlayerLook{});
  }
  CHECK(sanitized({.top = 200, .bottom = 200}) == PlayerLook{});
}

TEST_CASE("every outfit stands, swings and is posed like the plain figure") {
  for (const PlayerLook &chosen : everyOutfit()) {
    CAPTURE(int(chosen.top));
    CAPTURE(int(chosen.bottom));
    const auto model = built(chosen, {}, false);
    float bottom = 1.0f;
    for (const ModelBox &b : model) {
      bottom = std::min(bottom, b.offset.y);
      if (b.swing) { // whatever swings turns about a shoulder or a hip
        const float pivot = b.pivot_y >= 0.0f ? b.pivot_y : b.offset.y + b.size.y;
        CHECK((pivot == doctest::Approx(1.40f) || pivot == doctest::Approx(0.75f)));
      }
      if (b.part == ModelPart::RightArm) {
        CHECK(b.swing == +1);
        CHECK(b.offset.x + b.size.x * 0.5f > 0.0f);
      }
    }
    CHECK(bottom == 0.0f);
    for (const ModelBox &b : built(chosen, {}, true)) CHECK(b.swing == 0);
  }
}

TEST_CASE("short sleeves bare the arms, and shorts and skirts the legs") {
  for (const PlayerLook &chosen : everyOutfit()) {
    const ResolvedLook look = resolveLook(chosen, "Bea");
    const auto model = playerModel(look);
    const bool short_sleeves = look.top == TopStyle::TShirt || look.top == TopStyle::Star ||
                               look.top == TopStyle::Dress;
    const bool bare = look.top == TopStyle::Dress || look.bottom != BottomStyle::Classic;
    CHECK(model[5].color == (short_sleeves ? look.skin : look.shirt));
    CHECK(model[0].color == (bare ? look.skin : look.bottom_colour));
    float arm_top = 0.0f;
    for (const ModelBox &b : firstPersonArm(look))
      if (b.color == look.skin) arm_top = std::max(arm_top, b.offset.z + b.size.z);
    CHECK(arm_top == doctest::Approx(short_sleeves ? 0.42f : 0.26f));
  }
}

TEST_CASE("a dress is the same whatever bottom is chosen") {
  PlayerLook dress{.top = static_cast<uint8_t>(TopStyle::Dress)};
  const auto first = built(dress, {}, false);
  dress.bottom = static_cast<uint8_t>(BottomStyle::Shorts);
  const auto second = built(dress, {}, false);
  REQUIRE(first.size() == second.size());
  for (size_t i = 0; i < first.size(); ++i) CHECK(sameBox(first[i], second[i]));
}

TEST_CASE("no outfit flickers, bare or armored") {
  for (const PlayerLook &chosen : everyOutfit())
    for (bool seated : {false, true})
      for (int worn = -1; worn <= kArmorPieces; ++worn) { // nothing, each piece, all
        ArmorLook armor{};
        for (int p = 0; p < kArmorPieces; ++p)
          if (worn == p || worn == kArmorPieces)
            armor[p] = armorItem(ArmorMaterial::Ruby, static_cast<ArmorPiece>(p));
        const auto model = built(chosen, armor, seated);
        // Only what the outfit brings: two boxes the plain figure also has are
        // its own business.
        const auto plain = built({.figure = chosen.figure}, armor, seated);
        auto own = [&](const ModelBox &b) {
          return std::none_of(plain.begin(), plain.end(), [&](const ModelBox &p) {
            return p.offset == b.offset && p.size == b.size;
          });
        };
        int bad = 0; // at rest, when swinging limbs line up with everything
        for (size_t i = 0; i < model.size(); ++i)
          for (size_t j = i + 1; j < model.size(); ++j)
            // One colour in one plane looks the same either way.
            bad += (own(model[i]) || own(model[j])) && model[i].color != model[j].color &&
                   flicker(model[i], model[j]);
        CAPTURE(int(chosen.figure));
        CAPTURE(int(chosen.top));
        CAPTURE(int(chosen.bottom));
        CAPTURE(seated);
        CAPTURE(worn);
        CHECK(bad == 0);
      }
}

TEST_CASE("a full set of armor covers every outfit") {
  const ArmorLook armor = fullSet(ArmorMaterial::Ruby);
  for (const PlayerLook &chosen : everyOutfit())
    for (bool seated : {false, true}) {
      // The plain figure in the same armor: what the armor was made to fit.
      const auto plain = built({.figure = chosen.figure}, armor, seated);
      int out = 0;
      for (const ModelBox &b : built(chosen, armor, seated)) {
        if (b.part == ModelPart::Head) continue;
        if (std::any_of(plain.begin(), plain.end(), [&](const ModelBox &p) {
              return p.offset == b.offset && p.size == b.size;
            }))
          continue;
        // Its corners, edges and middles are each within that.
        for (int n = 0; n < 27; ++n) {
          const glm::vec3 p = b.offset + b.size * glm::vec3(n % 3, n / 3 % 3, n / 9) * 0.5f;
          out += std::none_of(plain.begin(), plain.end(),
                              [&](const ModelBox &c) { return inside(c, p); });
        }
      }
      CAPTURE(int(chosen.figure));
      CAPTURE(int(chosen.top));
      CAPTURE(int(chosen.bottom));
      CAPTURE(seated);
      CHECK(out == 0);
    }
}
