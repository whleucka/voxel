#include "npc/villager.hpp"
#include "progress/creature_level.hpp"
#include "render/entity_renderer.hpp"
#include "block/block_data.hpp"
#include "core/settings.hpp"
#include "entity/entity_type.hpp"
#include "entity/entity_interp.hpp"
#include "entity/player_model.hpp"
#include "item/enchant.hpp"
#include "item/item_mesh.hpp"
#include "item/tools.hpp"
#include "render/viewmodel.hpp"
#include "render/texture_util.hpp"
#include "ui/item_icon_geometry.hpp"
#include "world/world.hpp"
#include <cmath>
#include <optional>
#include <glm/gtc/matrix_transform.hpp>

namespace {

// A unit cube, 6 faces x 2 triangles. Each face lists its corners as seen
// from outside (top-left, top-right, bottom-right, bottom-left) so its texture
// reads upright and unmirrored. Layout: pos(3) normal(3) uv(2).
std::vector<float> unitCube() {
  struct Face { glm::vec3 n, tl, tr, br, bl; };
  const Face faces[] = {
      {{1, 0, 0}, {1, 1, 1}, {1, 1, 0}, {1, 0, 0}, {1, 0, 1}},
      {{-1, 0, 0}, {0, 1, 0}, {0, 1, 1}, {0, 0, 1}, {0, 0, 0}},
      {{0, 0, 1}, {0, 1, 1}, {1, 1, 1}, {1, 0, 1}, {0, 0, 1}},
      {{0, 0, -1}, {1, 1, 0}, {0, 1, 0}, {0, 0, 0}, {1, 0, 0}},
      {{0, 1, 0}, {0, 1, 0}, {1, 1, 0}, {1, 1, 1}, {0, 1, 1}},
      {{0, -1, 0}, {0, 0, 1}, {1, 0, 1}, {1, 0, 0}, {0, 0, 0}},
  };
  std::vector<float> v;
  auto put = [&](glm::vec3 p, glm::vec3 n, glm::vec2 uv) {
    v.insert(v.end(), {p.x, p.y, p.z, n.x, n.y, n.z, uv.x, uv.y});
  };
  for (const Face &f : faces) {
    put(f.tl, f.n, {0, 0}); put(f.bl, f.n, {0, 1}); put(f.br, f.n, {1, 1});
    put(f.tl, f.n, {0, 0}); put(f.br, f.n, {1, 1}); put(f.tr, f.n, {1, 0});
  }
  return v;
}

glm::vec3 enchantColour(Enchant e) {
  const EnchantDef &def = enchantDef(e);
  return glm::vec3(def.r, def.g, def.b) / 255.0f;
}

// An arrow from an enchanted bow: head and feathers alight in the
// enchantment's colour, and in flight a tail of shrinking cubes behind it.
std::vector<ModelBox> makeArrow(Enchant e, bool flying) {
  const glm::vec3 colour = enchantColour(e);
  const glm::vec3 bright = glm::min(colour * 1.43f, glm::vec3(1.0f)); // as the glint's band
  std::vector<ModelBox> model = entityType(EntityKind::Arrow).model;
  for (ModelBox &b : model) b.color = glm::mix(b.color, colour, 0.9f), b.glow = true;
  // A chunky ember, or ice, round the head.
  model.push_back({.offset = {-0.04f, -0.04f, -0.39f}, .size = {0.08f, 0.08f, 0.12f},
                   .color = bright, .glow = true});
  if (!flying) return model;
  constexpr int kTail = 4;
  for (int i = 0; i < kTail; ++i) {
    const float s = 0.085f - 0.017f * static_cast<float>(i);
    const float z = 0.38f + 0.15f * static_cast<float>(i);
    const float side = i % 2 ? 0.02f : -0.02f; // not quite in line, like sparks
    model.push_back({.offset = {side - s / 2, -side - s / 2, z}, .size = glm::vec3(s),
                     .color = glm::mix(bright, colour, static_cast<float>(i) / (kTail - 1)),
                     .glow = true});
  }
  return model;
}

const std::vector<ModelBox> &arrowModel(Enchant e, bool flying) {
  if (e != Enchant::Fire && e != Enchant::Frost && e != Enchant::Storm)
    return entityType(EntityKind::Arrow).model;
  static const std::vector<ModelBox> models[3][2] = {
      {makeArrow(Enchant::Fire, false), makeArrow(Enchant::Fire, true)},
      {makeArrow(Enchant::Frost, false), makeArrow(Enchant::Frost, true)},
      {makeArrow(Enchant::Storm, false), makeArrow(Enchant::Storm, true)}};
  return models[e == Enchant::Fire ? 0 : e == Enchant::Frost ? 1 : 2][flying];
}

} // namespace

EntityRenderer::~EntityRenderer() { shutdown(); }

bool EntityRenderer::init() {
  shader = std::make_unique<Shader>("assets/shaders/entity.vert",
                                    "assets/shaders/entity.frag");
  std::vector<float> cube = unitCube();
  glGenVertexArrays(1, &vao);
  glGenBuffers(1, &vbo);
  glBindVertexArray(vao);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, cube.size() * sizeof(float), cube.data(), GL_STATIC_DRAW);
  const GLsizei stride = 8 * sizeof(float);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void *)0);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void *)(3 * sizeof(float)));
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void *)(6 * sizeof(float)));
  glEnableVertexAttribArray(2);
  glBindVertexArray(0);

  block_tex = loadSrgbTexture("res/block_atlas.png");
  item_tex = loadSrgbTexture("res/item_atlas.png");
  item_alpha = loadAlphaImage("res/item_atlas.png");
  block_alpha = loadAlphaImage("res/block_atlas.png");
  return block_tex && item_tex;
}

void EntityRenderer::shutdown() {
  for (auto &[id, m] : held_meshes) {
    if (m.vbo) glDeleteBuffers(1, &m.vbo);
    if (m.vao) glDeleteVertexArrays(1, &m.vao);
  }
  held_meshes.clear();
  if (vbo) glDeleteBuffers(1, &vbo);
  if (vao) glDeleteVertexArrays(1, &vao);
  if (preview_fbo) glDeleteFramebuffers(1, &preview_fbo);
  if (preview_tex) glDeleteTextures(1, &preview_tex);
  if (preview_depth) glDeleteRenderbuffers(1, &preview_depth);
  preview_fbo = preview_tex = preview_depth = 0;
  if (block_tex) glDeleteTextures(1, &block_tex);
  if (item_tex) glDeleteTextures(1, &item_tex);
  vao = vbo = block_tex = item_tex = 0;
  shader.reset();
}

void EntityRenderer::drawBox(const glm::mat4 &entity_model, glm::vec3 offset,
                             glm::vec3 size, const glm::mat4 &local) const {
  glm::mat4 m = glm::scale(glm::translate(entity_model * local, offset), size);
  shader->setMat4("uModel", m);
  glm::mat3 normal_mat = glm::transpose(glm::inverse(glm::mat3(m)));
  glUniformMatrix3fv(glGetUniformLocation(shader->ID, "uNormalMat"), 1, GL_FALSE,
                     &normal_mat[0][0]);
  glDrawArrays(GL_TRIANGLES, 0, 36);
}

const EntityRenderer::HeldMesh &EntityRenderer::heldMesh(ItemId item) const {
  auto [it, fresh] = held_meshes.try_emplace(static_cast<uint16_t>(item));
  HeldMesh &m = it->second;
  if (!fresh) return m;
  // The picture's pixels: its tile of the atlas.
  constexpr int kTile = 32;
  const ItemIcon &icon = itemDef(item).icon;
  const glm::ivec2 tile = icon.tile;
  const AlphaImage &atlas = icon.atlas == ItemIcon::Atlas::Block ? block_alpha : item_alpha;
  std::vector<uint8_t> alpha(kTile * kTile, 0);
  if (atlas.width >= (tile.x + 1) * kTile && atlas.height >= (tile.y + 1) * kTile)
    for (int y = 0; y < kTile; ++y)
      for (int x = 0; x < kTile; ++x)
        alpha[y * kTile + x] = atlas.alpha[(tile.y * kTile + y) * atlas.width + tile.x * kTile + x];
  const ItemMesh mesh = extrudeSprite(alpha, kTile);
  m.count = mesh.vertexCount();
  if (m.count == 0) return m;
  glGenVertexArrays(1, &m.vao);
  glGenBuffers(1, &m.vbo);
  glBindVertexArray(m.vao);
  glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
  glBufferData(GL_ARRAY_BUFFER, mesh.vertices.size() * sizeof(float), mesh.vertices.data(),
               GL_STATIC_DRAW);
  const GLsizei stride = 8 * sizeof(float);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void *)0);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void *)(3 * sizeof(float)));
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void *)(6 * sizeof(float)));
  glEnableVertexAttribArray(2);
  glBindVertexArray(0);
  return m;
}

void EntityRenderer::drawViewmodel(ItemId item, const glm::mat4 &hand, const glm::mat4 &view,
                                   const glm::mat4 &projection, const World &world,
                                   glm::vec3 light_at, glm::vec3 camera_pos, bool underwater,
                                   float time_of_day, const ResolvedLook &look,
                                   const ArmorLook &armor, float draw,
                                   Enchant enchant, double now) {
  if (!shader) return;

  // Whatever the world left in the depth buffer must not hide it.
  glClear(GL_DEPTH_BUFFER_BIT);
  glDisable(GL_CULL_FACE);
  setScene(view, projection, camera_pos, underwater, time_of_day);
  setLight(world, light_at);
  shader->setFloat("uHurt", 0.0f);
  shader->setFloat("uBurn", 0.0f);

  glBindVertexArray(vao);
  drawHand(item, hand, view, look, armor, draw, enchant, now);
  glBindVertexArray(0);
  glEnable(GL_CULL_FACE);
}

void EntityRenderer::drawHand(ItemId item, const glm::mat4 &hand, const glm::mat4 &view,
                              const ResolvedLook &look, const ArmorLook &armor,
                              float draw, Enchant enchant, double now) const {
  // The hand is placed in view space; the shader lights in world space.
  const glm::mat4 at = glm::inverse(view) * hand;
  drawHeld(item, at * handheldDisplayFor(item), at * blockDisplay(), enchant, now);
  glBindVertexArray(vao);
  shader->setInt("uMode", 0);
  // Only an empty hand shows the arm: anything held is seen by itself.
  if (!heldInHand(item)) {
    const glm::mat4 arm = at * forearmDisplay();
    for (const ModelBox &b : firstPersonArm(look, armor)) {
      shader->setVec3("uColor", b.color);
      drawBox(arm, b.offset, b.size);
    }
  }
  // An arrow on the string, coming back as the bow is drawn, toward the aim.
  if (item == ItemId::BOW && draw > 0.0f) {
    const glm::mat4 nocked = glm::translate(at, {-0.012f, 0.012f, -0.30f + 0.10f * draw});
    for (const ModelBox &b : arrowModel(enchant, false)) {
      shader->setVec3("uColor", b.color);
      shader->setBool("uGlow", b.glow);
      drawBox(nocked, b.offset * 0.6f, b.size * 0.6f);
    }
    shader->setBool("uGlow", false);
  }
}

void EntityRenderer::drawSlab(ItemId item, const glm::mat4 &model) const {
  if (!isValidItem(item)) return;
  const HeldMesh &mesh = heldMesh(item);
  if (mesh.count == 0) return;
  shader->setInt("uMode", 3);
  shader->setFloat("uTileSpan", 1.0f / kItemAtlasTiles);
  const glm::vec2 tile = iconUv(itemDef(item).icon).uv0;
  glUniform2fv(glGetUniformLocation(shader->ID, "uTileSide"), 1, &tile[0]);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, itemDef(item).icon.atlas == ItemIcon::Atlas::Block ? block_tex : item_tex);
  shader->setMat4("uModel", model);
  const glm::mat3 normal_mat = glm::transpose(glm::inverse(glm::mat3(model)));
  glUniformMatrix3fv(glGetUniformLocation(shader->ID, "uNormalMat"), 1, GL_FALSE,
                     &normal_mat[0][0]);
  glBindVertexArray(mesh.vao);
  glDrawArrays(GL_TRIANGLES, 0, mesh.count);
  glBindVertexArray(vao); // the boxes' cube again
  shader->setInt("uMode", 0);
}

void EntityRenderer::drawHeldBlock(BlockType type, const glm::mat4 &model) const {
  glBindVertexArray(vao);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, block_tex);
  shader->setInt("uMode", 1);
  shader->setFloat("uTileSpan", 1.0f / kBlockAtlasTiles);
  shader->setVec3("uColor", glm::vec3(1.0f));
  auto tile = [&](const char *name, glm::ivec2 t) {
    glm::vec2 uv = glm::vec2(t) / float(kBlockAtlasTiles);
    glUniform2fv(glGetUniformLocation(shader->ID, name), 1, &uv[0]);
  };
  for (const IconBox &b : iconModel(type)) {
    tile("uTileTop", b.top);
    tile("uTileSide", b.side);
    tile("uTileBottom", b.bottom);
    shader->setVec3("uCellLo", b.lo);
    shader->setVec3("uCellHi", b.hi);
    drawBox(model, b.lo, b.hi - b.lo);
  }
  shader->setInt("uMode", 0);
}

void EntityRenderer::setGlint(Enchant enchant, double now) const {
  const bool on = enchant != Enchant::None && isKnownEnchant(enchant);
  shader->setBool("uGlint", on);
  if (!on) return;
  shader->setVec3("uGlintColor", enchantColour(enchant));
  // A slow sweep that starts and ends clear of the picture, with a rest
  // between, so it never blinks.
  constexpr double kPeriod = 3.5;
  const float t = static_cast<float>(std::fmod(now, kPeriod) / kPeriod);
  shader->setFloat("uGlintAt", -0.2f + 1.9f * t);
}

void EntityRenderer::drawHeld(ItemId item, const glm::mat4 &flat, const glm::mat4 &block,
                              Enchant enchant, double now) const {
  setGlint(enchant, now);
  switch (heldShape(item)) {
  case HeldShape::Flat: drawSlab(item, flat); break;
  case HeldShape::Block: drawHeldBlock(*itemDef(item).places, block); break;
  case HeldShape::None: break;
  }
  setGlint(Enchant::None, now);
}

void EntityRenderer::drawLine(glm::vec3 from, glm::vec3 to, const World &world) const {
  constexpr int kSegments = 10;
  constexpr float kThickness = 0.015f;
  const float sag = 0.04f * glm::distance(from, to);
  auto at = [&](float s) {
    return glm::mix(from, to, s) - glm::vec3(0.0f, sag * 4.0f * s * (1.0f - s), 0.0f);
  };
  setLight(world, glm::mix(from, to, 0.5f));
  shader->setInt("uMode", 0);
  shader->setVec3("uColor", {0.85f, 0.85f, 0.88f});
  for (int i = 0; i < kSegments; ++i) {
    glm::vec3 a = at(static_cast<float>(i) / kSegments);
    glm::vec3 b = at(static_cast<float>(i + 1) / kSegments);
    float len = glm::distance(a, b);
    if (len < 1e-4f) continue;
    // A thin box along a->b: its z axis is the segment.
    glm::vec3 z = (b - a) / len;
    glm::vec3 up = std::abs(z.y) < 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    glm::vec3 x = glm::normalize(glm::cross(up, z));
    glm::vec3 y = glm::cross(z, x);
    glm::mat4 m(glm::vec4(x, 0), glm::vec4(y, 0), glm::vec4(z, 0), glm::vec4(a, 1));
    drawBox(m, {-kThickness / 2, -kThickness / 2, 0.0f}, {kThickness, kThickness, len});
  }
}

void EntityRenderer::setLight(const World &world, glm::vec3 position) const {
  glm::ivec3 cell = glm::ivec3(glm::floor(position + glm::vec3(0.0f, 0.5f, 0.0f)));
  shader->setFloat("uSkyLight", world.getSkyLightAt(cell) / 15.0f);
  shader->setFloat("uBlockLight", world.getBlockLightAt(cell) / 15.0f);
  shader->setFloat("uCloudShade", world.cloudShadeAt(position + glm::vec3(0.0f, 0.5f, 0.0f), sun_dir));
}

void EntityRenderer::drawModel(const std::vector<ModelBox> &model, glm::vec3 position,
                               float yaw, bool moving, const World &world, double now,
                               bool lying, uint8_t collar, float sit_drop, bool wagging,
                               float scale, const FigurePose *figure, float pitch) const {
  setLight(world, position);
  drawBoxes(model, position, yaw, moving, now, lying, collar, sit_drop, wagging, scale, figure,
            pitch);
}

void EntityRenderer::drawBoxes(const std::vector<ModelBox> &model, glm::vec3 position, float yaw,
                               bool moving, double now, bool lying, uint8_t collar,
                               float sit_drop, bool wagging, float scale,
                               const FigurePose *figure, float pitch) const {
  const bool sitting = sit_drop > 0.0f;
  if (lying || sitting) figure = nullptr; // posed standing only
  if (sitting) moving = false;
  // Models face -Z at yaw 0; positive yaw turns toward +X.
  glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), position), -glm::radians(yaw),
                            glm::vec3(0, 1, 0));
  if (pitch != 0.0f) m = glm::rotate(m, glm::radians(pitch), glm::vec3(1, 0, 0)); // nose up
  if (scale != 1.0f) m = glm::scale(m, glm::vec3(scale));
  if (lying) {
    // Turned round, then tipped back about X: the head ends up along the
    // facing, the face up, and the body (1.8 long) centred on `position`.
    m = glm::rotate(m, glm::radians(180.0f), glm::vec3(0, 1, 0));
    m = glm::translate(m, glm::vec3(0.0f, 0.3f, -0.9f));
    m = glm::rotate(m, glm::radians(90.0f), glm::vec3(1, 0, 0));
  }
  shader->setInt("uMode", 0);
  float swing = moving && !lying ? std::sin(static_cast<float>(now) * 10.0f) * glm::radians(30.0f)
                                 : 0.0f;
  if (sitting) m = glm::translate(m, glm::vec3(0.0f, -sit_drop, 0.0f));
  // A figure's turned head, and its right arm held up or swinging (the walk
  // swing included, so it takes over from the plain one).
  const glm::mat4 up = glm::mat4(1.0f);
  glm::mat4 head_local = up, arm_local = up;
  if (figure) {
    head_local = glm::translate(up, figure->neck) *
                 glm::rotate(up, figure->head_tilt, glm::vec3(1, 0, 0)) *
                 glm::translate(up, -figure->neck);
    const float raise = figure->aiming ? kArmAim + figure->head_tilt
                                       : rightArmRaise(swing, figure->holding, figure->swing_progress);
    arm_local = glm::translate(up, figure->shoulder) * glm::rotate(up, raise, glm::vec3(1, 0, 0)) *
                glm::translate(up, -figure->shoulder);
  }
  const glm::mat4 lean = figure && figure->crouch ? figure->lean : up;
  for (const ModelBox &box : model) {
    if ((box.collar || box.collar_tag) && collar == 0) continue;
    if (sitting && box.swing != 0) continue; // legs tucked under
    shader->setVec3("uColor", box.collar ? collarColour(collar) : box.color);
    if (box.glow) shader->setBool("uGlow", true);
    // Everything above the hips leans with a crouch; the legs don't.
    const glm::mat4 &upper = box.part == ModelPart::Legs ? up : lean;
    if (figure && box.part == ModelPart::Head && figure->head_tilt != 0.0f) {
      drawBox(m, box.offset, box.size, upper * head_local);
    } else if (figure && figure->arm_posed && box.part == ModelPart::RightArm) {
      drawBox(m, box.offset, box.size, upper * arm_local);
    } else if (box.wag && (swing != 0.0f || wagging)) {
      drawBox(m, box.offset, box.size,
              tailWag(box, std::sin(static_cast<float>(now) * 10.0f) * glm::radians(30.0f)));
    } else if (box.swing == 0 || swing == 0.0f) {
      drawBox(m, box.offset, box.size, upper);
    } else {
      // Legs (and arms) swing forward and back about the top of the box.
      glm::vec3 pivot = box.offset + glm::vec3(box.size.x * 0.5f, box.size.y, box.size.z * 0.5f);
      if (box.pivot_y >= 0.0f) pivot.y = box.pivot_y;
      glm::mat4 local = upper * glm::translate(glm::mat4(1.0f), pivot) *
                        glm::rotate(glm::mat4(1.0f), swing * box.swing, glm::vec3(1, 0, 0)) *
                        glm::translate(glm::mat4(1.0f), -pivot);
      drawBox(m, box.offset, box.size, local);
    }
    if (box.glow) shader->setBool("uGlow", false);
  }
  // What's in the hand goes with the arm.
  if (figure && figure->holding) {
    const glm::mat4 hand = m * lean * arm_local;
    drawHeld(figure->item, hand * figure->item_in_hand, hand * figure->block_in_hand,
             figure->enchant, now);
  }
}

void EntityRenderer::setScene(const glm::mat4 &view, const glm::mat4 &projection,
                              glm::vec3 camera_pos, bool underwater, float time_of_day) const {
  SceneLighting light = Renderer::sceneLighting(time_of_day);
  shader->use();
  shader->setMat4("view", view);
  shader->setMat4("projection", projection);
  shader->setVec3("uSunDir", light.sun_dir);
  sun_dir = light.sun_dir;
  shader->setFloat("uCloudShade", 1.0f); // until setLight finds the clouds
  shader->setVec3("uSunColor", light.sun_color);
  shader->setVec3("uAmbientColor", light.ambient);
  shader->setVec3("uFogColor", light.fog_color);
  shader->setVec3("uWaterFogColor", light.water_fog_color);
  shader->setFloat("uFogStart", g_settings.fog_start);
  shader->setFloat("uFogEnd", g_settings.fog_end);
  shader->setFloat("uWaterFogDensity", g_settings.water_fog_density);
  shader->setVec3("uCameraPos", camera_pos);
  shader->setBool("uUnderwater", underwater);
  shader->setInt("uAtlas", 0);
  shader->setBool("uGlow", false);
  shader->setFloat("uFlash", 0.0f);
  shader->setFloat("uChill", 0.0f);
  shader->setBool("uGlint", false);
}

void EntityRenderer::drawPuff(const std::vector<BlastEffects::Cube> &cubes, const World &world,
                              const glm::mat4 &view, const glm::mat4 &projection,
                              glm::vec3 camera_pos, bool underwater, float time_of_day) {
  if (!shader || cubes.empty()) return;
  setScene(view, projection, camera_pos, underwater, time_of_day);
  glBindVertexArray(vao);
  shader->setInt("uMode", 0);
  shader->setFloat("uHurt", 0.0f);
  shader->setFloat("uBurn", 0.0f);
  for (const BlastEffects::Cube &c : cubes) {
    const float s = c.sizeNow();
    if (s <= 0.0f) continue;
    setLight(world, c.position);
    shader->setBool("uGlow", c.glow);
    shader->setVec3("uColor", c.color);
    drawBox(glm::translate(glm::mat4(1.0f), c.position), glm::vec3(-s / 2), glm::vec3(s));
  }
  shader->setBool("uGlow", false);
  glBindVertexArray(0);
}

void EntityRenderer::resizePreview(int width, int height) {
  if (width == preview_width && height == preview_height) return;
  preview_width = width;
  preview_height = height;
  if (!preview_fbo) {
    glGenFramebuffers(1, &preview_fbo);
    glGenTextures(1, &preview_tex);
    glGenRenderbuffers(1, &preview_depth);
  }
  // sRGB, like the screen: drawn in linear, and read back the same by ImGui.
  glBindTexture(GL_TEXTURE_2D, preview_tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindRenderbuffer(GL_RENDERBUFFER, preview_depth);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
  glBindFramebuffer(GL_FRAMEBUFFER, preview_fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, preview_tex, 0);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, preview_depth);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

GLuint EntityRenderer::drawPreview(const PlayerLook &look, std::string_view name, int width,
                                   int height, double now, std::optional<float> yaw) {
  if (!shader) return 0;
  resizePreview(width, height);
  GLint viewport[4];
  glGetIntegerv(GL_VIEWPORT, viewport);
  const GLboolean blend = glIsEnabled(GL_BLEND);
  GLint target = 0; // a screenshot run draws into its own buffer
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &target);
  glBindFramebuffer(GL_FRAMEBUFFER, preview_fbo);
  glViewport(0, 0, width, height);
  glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);

  // In front of the figure (which faces -Z), far enough that it fits.
  const glm::vec3 eye(0.0f, 0.95f, -4.2f);
  glm::mat4 view = glm::lookAt(eye, glm::vec3(0.0f, 0.95f, 0.0f), glm::vec3(0, 1, 0));
  glm::mat4 projection = glm::perspective(
      glm::radians(30.0f), static_cast<float>(width) / static_cast<float>(height), 0.1f, 20.0f);
  setScene(view, projection, eye, false, 0.5f);
  shader->setFloat("uSkyLight", 1.0f);
  shader->setFloat("uBlockLight", 0.0f);
  shader->setFloat("uHurt", 0.0f);
  shader->setFloat("uBurn", 0.0f);
  glBindVertexArray(vao);
  drawBoxes(playerModel(resolveLook(look, name)), glm::vec3(0.0f),
            yaw.value_or(static_cast<float>(now) * 40.0f),
            false, now, false, 0, 0.0f, false);
  glBindVertexArray(0);

  glEnable(GL_CULL_FACE);
  if (blend) glEnable(GL_BLEND);
  glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(target));
  glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
  return preview_tex;
}

void EntityRenderer::drawGallery(const std::vector<GalleryEntry> &entries, int columns, int width,
                                 int height, float yaw, float swing) {
  if (!shader || entries.empty() || columns < 1) return;
  const int rows = (static_cast<int>(entries.size()) + columns - 1) / columns;
  const int cw = width / columns, ch = height / rows;
  glEnable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
  glViewport(0, 0, width, height);
  glClearColor(0.05f, 0.05f, 0.06f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glEnable(GL_SCISSOR_TEST);
  for (int i = 0; i < static_cast<int>(entries.size()); ++i) {
    const GalleryEntry &e = entries[i];
    const int x = (i % columns) * cw, y = height - (i / columns + 1) * ch;
    glViewport(x, y, cw, ch);
    glScissor(x + 1, y + 1, cw - 2, ch - 2);
    glClearColor(0.22f, 0.33f, 0.45f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    const float aspect = static_cast<float>(cw) / static_cast<float>(ch);
    glm::vec3 eye(0.0f);
    glm::mat4 view(1.0f), projection;
    glm::vec3 centre(0.0f);
    if (e.model.empty()) {
      projection = glm::perspective(glm::radians(70.0f), aspect, 0.05f, 10.0f);
    } else {
      glm::vec3 lo(1e9f), hi(-1e9f);
      for (const ModelBox &b : e.model) {
        lo = glm::min(lo, b.offset);
        hi = glm::max(hi, b.offset + b.size);
      }
      centre = (lo + hi) * 0.5f;
      const float radius = glm::length(hi - lo) * 0.5f;
      const float fov = glm::radians(24.0f);
      const float away = radius / std::sin(fov * 0.5f * std::min(1.0f, aspect));
      eye = centre + glm::normalize(glm::vec3(0.0f, 0.3f, -1.0f)) * away;
      view = glm::lookAt(eye, centre, glm::vec3(0, 1, 0));
      projection = glm::perspective(fov, aspect, 0.05f, 100.0f);
    }
    setScene(view, projection, eye, false, 0.5f);
    shader->setFloat("uSkyLight", 1.0f);
    shader->setFloat("uBlockLight", 0.0f);
    shader->setFloat("uHurt", 0.0f);
    shader->setFloat("uBurn", 0.0f);
    glBindVertexArray(vao);
    if (e.model.empty()) {
      drawHand(e.held, armTransform(swing, 1.0f, swingStyle(e.held)), glm::mat4(1.0f), resolveLook({}, "Alder"), {}, 0.0f,
               Enchant::None, 0.0);
    } else {
      // Turned about the model's own middle, so a long one stays in its cell.
      const float turn = glm::radians(yaw);
      const glm::vec3 flat(centre.x, 0.0f, centre.z);
      const glm::vec3 turned(glm::rotate(glm::mat4(1.0f), -turn, {0, 1, 0}) *
                             glm::vec4(flat, 1.0f));
      drawBoxes(e.model, flat - turned, yaw, false, 0.0, false, 0, 0.0f, false);
    }
    glBindVertexArray(0);
  }
  glDisable(GL_SCISSOR_TEST);
  glViewport(0, 0, width, height);
  glEnable(GL_CULL_FACE);
}

// How the figure's fist holds a flat item.
static HandGrip handGrip(ItemId id) {
  if (id == ItemId::WATERING_CAN) return HandGrip::Hanging;
  if (isBucket(id)) return HandGrip::Bucket;
  switch (heldPose(id)) {
  case HeldPose::Bow: return HandGrip::Bow;
  case HeldPose::Morsel: return HandGrip::Small;
  default: break;
  }
  const ToolKind tool = isValidItem(id) ? toolOf(id).kind : ToolKind::None;
  return tool == ToolKind::Axe || tool == ToolKind::Hoe ? HandGrip::EdgeDown : HandGrip::Handle;
}

void EntityRenderer::draw(const std::vector<EntityView> &entities,
                          const std::vector<PlayerView> &players, const World &world,
                          const glm::mat4 &view, const glm::mat4 &projection,
                          glm::vec3 camera_pos, bool underwater, float time_of_day,
                          double now, PlayerId self, glm::vec3 self_hand) {
  if (!shader || (entities.empty() && players.empty())) return;

  setScene(view, projection, camera_pos, underwater, time_of_day);

  // Thin item cards are seen from both sides, so no culling for this pass.
  glDisable(GL_CULL_FACE);
  glBindVertexArray(vao);
  glActiveTexture(GL_TEXTURE0);

  for (const EntityView &e : entities) {
    setLight(world, e.position);
    shader->setFloat("uHurt", e.hurt ? 0.55f : 0.0f);
    shader->setFloat("uBurn", e.burning ? 0.45f : 0.0f);
    shader->setFloat("uFlash", e.flash ? 0.7f : 0.0f);
    // Fire hides the ice, and it thins for a hurt flash so that still reads red.
    shader->setFloat("uChill", !e.chilled || e.burning ? 0.0f : e.hurt ? 0.25f : 0.8f);

    if (e.kind == EntityKind::DroppedItem) {
      if (!isValidItem(e.item)) continue;
      // Client-side flourish: spin and bob, out of phase per entity.
      float phase = static_cast<float>(e.id % 97);
      float spin = static_cast<float>(now) * 70.0f + phase * 37.0f;
      float bob = 0.06f + 0.05f * std::sin(static_cast<float>(now) * 2.5f + phase);
      glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), e.position),
                                glm::radians(spin), glm::vec3(0, 1, 0));
      const ItemDef &def = itemDef(e.item);
      setGlint(e.enchant, now + phase * 0.37); // not all in step
      if (def.places && hasFlatIcon(*def.places)) {
        // A flat picture, like the item icons, cut from the block atlas.
        glBindTexture(GL_TEXTURE_2D, block_tex);
        shader->setInt("uMode", 2);
        shader->setFloat("uTileSpan", 1.0f / kBlockAtlasTiles);
        glm::vec2 t = glm::vec2(block_data.at(*def.places).side) / float(kBlockAtlasTiles);
        glUniform2fv(glGetUniformLocation(shader->ID, "uTileSide"), 1, &t[0]);
        drawBox(m, {-0.175f, bob, -0.015f}, {0.35f, 0.35f, 0.03f});
      } else if (def.places) {
        // A little model of the block, its shape as the HUD icon's.
        constexpr float kScale = 0.25f;
        glBindTexture(GL_TEXTURE_2D, block_tex);
        shader->setInt("uMode", 1);
        shader->setFloat("uTileSpan", 1.0f / kBlockAtlasTiles);
        shader->setVec3("uColor", glm::vec3(1.0f));
        auto tile = [&](const char *name, glm::ivec2 t) {
          glm::vec2 uv = glm::vec2(t) / float(kBlockAtlasTiles);
          glUniform2fv(glGetUniformLocation(shader->ID, name), 1, &uv[0]);
        };
        const glm::vec3 corner(-kScale / 2, bob, -kScale / 2);
        for (const IconBox &b : iconModel(*def.places)) {
          tile("uTileTop", b.top);
          tile("uTileSide", b.side);
          tile("uTileBottom", b.bottom);
          shader->setVec3("uCellLo", b.lo);
          shader->setVec3("uCellHi", b.hi);
          drawBox(m, corner + b.lo * kScale, (b.hi - b.lo) * kScale);
        }
      } else {
        glBindTexture(GL_TEXTURE_2D, item_tex);
        shader->setInt("uMode", 2);
        shader->setFloat("uTileSpan", 1.0f / kItemAtlasTiles);
        glm::vec2 t = iconUv(def.icon).uv0;
        glUniform2fv(glGetUniformLocation(shader->ID, "uTileSide"), 1, &t[0]);
        drawBox(m, {-0.175f, bob, -0.015f}, {0.35f, 0.35f, 0.03f});
      }
      setGlint(Enchant::None, now);
      continue;
    }

    if (e.kind == EntityKind::LitTnt) {
      // The TNT block itself, blinking white.
      const EntityTypeDef &tnt = entityType(e.kind);
      const BlockTexture &tiles = block_data.at(BlockType::TNT);
      glBindTexture(GL_TEXTURE_2D, block_tex);
      shader->setInt("uMode", 1);
      shader->setFloat("uTileSpan", 1.0f / kBlockAtlasTiles);
      shader->setVec3("uColor", glm::vec3(1.0f));
      auto tile = [&](const char *name, glm::ivec2 t) {
        glm::vec2 uv = glm::vec2(t) / float(kBlockAtlasTiles);
        glUniform2fv(glGetUniformLocation(shader->ID, name), 1, &uv[0]);
      };
      tile("uTileTop", tiles.top);
      tile("uTileSide", tiles.side);
      tile("uTileBottom", tiles.bottom);
      shader->setVec3("uCellLo", glm::vec3(0.0f));
      shader->setVec3("uCellHi", glm::vec3(1.0f));
      drawBox(glm::translate(glm::mat4(1.0f), e.position), {-tnt.half_width, 0.0f, -tnt.half_width},
              {2 * tnt.half_width, tnt.height, 2 * tnt.half_width});
      shader->setFloat("uFlash", 0.0f);
      continue;
    }
    const EntityTypeDef &def = entityType(e.kind);
    if (e.kind == EntityKind::Bobber) {
      // It rides the ripples, and dips under when something bites.
      float phase = static_cast<float>(e.id % 31);
      float dip = e.biting ? -0.14f + 0.04f * std::sin(static_cast<float>(now) * 25.0f)
                           : 0.02f * std::sin(static_cast<float>(now) * 2.0f + phase);
      glm::vec3 top = e.position + glm::vec3(0.0f, dip, 0.0f);
      drawModel(def.model, top, 0.0f, false, world, now);
      // The line, from whoever's holding the rod.
      std::optional<glm::vec3> hand;
      if (e.owner == self && self != 0) hand = self_hand;
      for (const PlayerView &p : players)
        if (p.id == e.owner) {
          float yaw = glm::radians(p.yaw);
          hand = p.position + glm::vec3(0.0f, 1.45f, 0.0f) +
                 glm::vec3(std::cos(yaw), 0.0f, std::sin(yaw)) * 0.9f;
        }
      if (hand) drawLine(*hand, top + glm::vec3(0.0f, def.height, 0.0f), world);
      continue;
    }
    const std::vector<ModelBox> *model = &def.model;
    if (e.kind == EntityKind::Villager) { // each their own, made once
      auto [it, fresh] = villager_models.try_emplace(e.variant);
      if (fresh) it->second = villagerModel(e.variant);
      model = &it->second;
    }
    if (e.kind == EntityKind::Arrow) model = &arrowModel(e.enchant, e.moving);
    drawModel(*model, e.position, e.yaw, e.moving, world, now, false, e.collar,
              e.sitting ? def.sit_drop : 0.0f,
              petWags(e, players, self != 0 ? std::optional(self_hand) : std::nullopt),
              e.elite ? kEliteSize : 1.0f, nullptr, e.pitch);

    // A fed animal shows a little bobbing heart above its head (not turned
    // with the body, so it always reads as a heart).
    if (e.happy) {
      float bob = 0.08f * std::sin(static_cast<float>(now) * 4.0f);
      glm::mat4 h = glm::translate(glm::mat4(1.0f),
                                   e.position + glm::vec3(0.0f, def.height + 0.35f + bob, 0.0f));
      shader->setFloat("uHurt", 0.0f);
      shader->setFloat("uBurn", 0.0f);
      shader->setFloat("uChill", 0.0f);
      shader->setVec3("uColor", {0.92f, 0.15f, 0.25f});
      drawBox(h, {-0.12f, 0.05f, -0.03f}, {0.10f, 0.10f, 0.06f}); // lobes
      drawBox(h, {0.02f, 0.05f, -0.03f}, {0.10f, 0.10f, 0.06f});
      drawBox(h, {-0.09f, -0.03f, -0.03f}, {0.18f, 0.09f, 0.06f}); // body
      drawBox(h, {-0.04f, -0.09f, -0.03f}, {0.08f, 0.07f, 0.06f}); // point
    }
  }

  // Other players: blocky figures in the colours they chose.
  shader->setFloat("uHurt", 0.0f);
  shader->setFloat("uBurn", 0.0f);
  shader->setFloat("uChill", 0.0f);
  for (const PlayerView &p : players) {
    const ResolvedLook look = resolveLook(p.look, p.name);
    if (p.riding) {
      drawModel(seatedPlayerModel(look, p.armor), p.position, playerModelYaw(p.yaw), false, world, now);
      continue;
    }
    SwingTracker &swings = swing_trackers[p.id];
    swings.see(p.swings, now, p.digging);
    FigurePose pose;
    pose.head_tilt = headTilt(p.pitch);
    pose.holding = heldInHand(p.held);
    pose.item = p.held;
    pose.enchant = p.held_enchant;
    pose.swing_progress = swings.progress(now);
    pose.aiming = p.draw > 0;
    pose.arm_posed = pose.holding || pose.swing_progress > 0.0f || pose.aiming;
    pose.crouch = p.crouch;
    pose.lean = crouchLean();
    pose.block_in_hand = heldBlockInHand(look);
    pose.shoulder = rightShoulder(look);
    pose.neck = neck();
    pose.item_in_hand = heldItemInHand(look, handGrip(p.held));
    drawModel(playerModel(look, p.armor), p.position, playerModelYaw(p.yaw), p.moving, world, now,
              p.sleeping, 0, 0.0f, false, 1.0f, &pose);
  }

  glBindVertexArray(0);
  glEnable(GL_CULL_FACE);
}
