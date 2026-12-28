#pragma once

#include <optional>

#include "render/blast_effects.hpp"
#include "render/renderer.hpp"
#include "render/shader.hpp"
#include "core/shot.hpp"
#include "entity/arm_pose.hpp"
#include "entity/entity_type.hpp"
#include "entity/player_look.hpp"
#include "entity/player_model.hpp"
#include "item/item.hpp"
#include "sim/protocol.hpp"
#include "render/texture_util.hpp"
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <vector>

class World;

// Draws entity box models: one unit cube, scaled and placed per box, with a
// flat colour or atlas tiles. Dropped items are drawn from their item's art
// (a mini block or a flat card) and spin and bob as a client-side effect.
class EntityRenderer {
public:
  EntityRenderer() = default;
  ~EntityRenderer();
  EntityRenderer(const EntityRenderer &) = delete;
  EntityRenderer &operator=(const EntityRenderer &) = delete;

  bool init(); // needs a GL context
  void shutdown();

  // `self` is the local player (not in `players`); their fishing line starts
  // at `self_hand`.
  void draw(const std::vector<EntityView> &entities, const std::vector<PlayerView> &players,
            const World &world, const glm::mat4 &view, const glm::mat4 &projection,
            glm::vec3 camera_pos, bool underwater, float time_of_day, double now,
            PlayerId self = 0, glm::vec3 self_hand = glm::vec3(0.0f));

  // An explosion's puff of cubes (see BlastEffects).
  void drawPuff(const std::vector<BlastEffects::Cube> &cubes, const World &world,
                const glm::mat4 &view, const glm::mat4 &projection, glm::vec3 camera_pos,
                bool underwater, float time_of_day);

  // The item held in front of you, on top of the finished scene: `hand` is
  // where the Viewmodel has put it (view space), `view` and `projection` are
  // the viewmodel's own, so it never sinks into a wall. Lit as at `light_at`.
  // Does nothing for an item that isn't drawn in the hand.
  void drawViewmodel(ItemId item, const glm::mat4 &hand, const glm::mat4 &view,
                     const glm::mat4 &projection, const World &world, glm::vec3 light_at,
                     glm::vec3 camera_pos, bool underwater, float time_of_day,
                     const ResolvedLook &look, const ArmorLook &armor, float draw,
                     Enchant enchant, double now);

  // A screenshot sheet: each entry in its own cell of the current framebuffer,
  // `columns` across, turned `yaw` degrees from facing the camera. Needs no world.
  void drawGallery(const std::vector<GalleryEntry> &entries, int columns, int width, int height,
                   float yaw, float swing);

  // A character slowly turning in the noon light, on a clear background, for
  // the Character page. Returns the texture it's in. Needs no world. `yaw`
  // (degrees, 0 facing the viewer) holds it at an angle instead of turning.
  GLuint drawPreview(const PlayerLook &look, std::string_view name, int width, int height,
                     double now, std::optional<float> yaw = std::nullopt);

private:
  std::unique_ptr<Shader> shader;
  GLuint vao = 0, vbo = 0;
  GLuint block_tex = 0, item_tex = 0;
  GLuint preview_fbo = 0, preview_tex = 0, preview_depth = 0;
  int preview_width = 0, preview_height = 0;

  // Held items: each flat item's picture turned into a slab, built the first
  // time it's held.
  struct HeldMesh {
    GLuint vao = 0, vbo = 0;
    int count = 0;
  };
  AlphaImage block_alpha; // and the block atlas's, for the blocks drawn flat
  AlphaImage item_alpha; // the item atlas's alpha, to find each picture's pixels
  mutable std::unordered_map<uint16_t, HeldMesh> held_meshes;
  const HeldMesh &heldMesh(ItemId item) const;
  // Each other player's swings, told by a counter in their snapshots.
  std::unordered_map<PlayerId, SwingTracker> swing_trackers;
  std::unordered_map<uint32_t, std::vector<ModelBox>> villager_models; // by variant

  void setScene(const glm::mat4 &view, const glm::mat4 &projection, glm::vec3 camera_pos,
                bool underwater, float time_of_day) const;
  void resizePreview(int width, int height);

  // How a standing player figure is posed beyond walking: the head turned to
  // where they look, and the right arm raised or swinging with something in
  // the hand (see entity/arm_pose.hpp).
  struct FigurePose {
    float head_tilt = 0.0f;       // radians, up positive
    bool arm_posed = false;       // the right arm is held up or swinging
    bool holding = false;         // something is in the hand
    bool crouch = false;          // leaning forward, low
    float swing_progress = 0.0f;  // 0 when not swinging
    bool aiming = false;          // a bow drawn: the arm out straight, along the look
    ItemId item = ItemId::NONE;
    Enchant enchant = Enchant::None; // on that item
    glm::vec3 shoulder{0.0f}, neck{0.0f};
    glm::mat4 item_in_hand{1.0f}; // the slab's place while the arm hangs
    glm::mat4 block_in_hand{1.0f}; // a held block's cell, the same
    glm::mat4 lean{1.0f};         // what a crouch does to all above the hips
  };

  // Box models (creatures and players), lit at `position`. Lying, the model
  // is laid on its back with its head along `yaw`, centred on `position`.
  // Pets: collar boxes take colour `collar` (none drawn at 0), and sitting
  // lowers the body by `sit_drop` with the legs tucked away. `wagging`: the
  // tail wags whether or not it's moving.
  void drawModel(const std::vector<ModelBox> &model, glm::vec3 position, float yaw,
                 bool moving, const World &world, double now, bool lying = false,
                 uint8_t collar = 0, float sit_drop = 0.0f, bool wagging = false,
                 float scale = 1.0f, const FigurePose *figure = nullptr,
                 float pitch = 0.0f) const;
  // The same, lit by whatever's set already.
  void drawBoxes(const std::vector<ModelBox> &model, glm::vec3 position, float yaw, bool moving,
                 double now, bool lying, uint8_t collar, float sit_drop, bool wagging,
                 float scale = 1.0f, const FigurePose *figure = nullptr,
                 float pitch = 0.0f) const;
  // A flat item's slab, in the hand or in front of the view: `model` places
  // the picture's 0..1 square. Uses the light set already.
  void drawSlab(ItemId item, const glm::mat4 &model) const;
  // A held block: its shape as in the HUD icon, in the 0..1 cell `model` places.
  void drawHeldBlock(BlockType type, const glm::mat4 &model) const;
  // The first-person hand: what it holds, or the bare arm, placed by `hand` (view
  // space). Uses the light set already.
  void drawHand(ItemId item, const glm::mat4 &hand, const glm::mat4 &view,
                const ResolvedLook &look, const ArmorLook &armor, float draw,
                Enchant enchant, double now) const;
  // Whatever's in the hand, as a slab or a block, each with its own placing,
  // and glinting if it's enchanted.
  void drawHeld(ItemId item, const glm::mat4 &flat, const glm::mat4 &block, Enchant enchant,
                double now) const;
  // The glint for the item pictures drawn next: switch it off (None) straight
  // after, so nothing else catches it.
  void setGlint(Enchant enchant, double now) const;
  void setLight(const World &world, glm::vec3 position) const;
  mutable glm::vec3 sun_dir{0.0f, 1.0f, 0.0f}; // from the last setScene, for cloud shade
  // `local` is applied before the box is placed (e.g. a leg's swing).
  void drawBox(const glm::mat4 &entity_model, glm::vec3 offset, glm::vec3 size,
               const glm::mat4 &local = glm::mat4(1.0f)) const;
  // A fishing line from a hand to a bobber, sagging a little.
  void drawLine(glm::vec3 from, glm::vec3 to, const World &world) const;
};
