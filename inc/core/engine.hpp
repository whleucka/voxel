#pragma once
#include "net/send_rate.hpp"

#include "glad/glad.h"
#include "player/player.hpp"
#include "player/place_repeat.hpp"
#include "render/camera_view.hpp"
#include "render/camera.hpp"
#include "render/viewmodel.hpp"
#include "audio/audio.hpp"
#include "audio/footstep_director.hpp"
#include "audio/lava_bubbles.hpp"
#include "core/frame_profile.hpp"
#include "core/shot.hpp"
#include "core/session.hpp"
#include "ui/palette.hpp"
#include "ui/xp_view.hpp"
#include "ui/combat_text.hpp"
#include "ui/chat_view.hpp"
#include "ui/hud.hpp"
#include "ui/journal_view.hpp"
#include "ui/pause_menu.hpp"
#include "ui/title_menu.hpp"
#include "render/menu_scene.hpp"
#include "entity/boat.hpp"
#include "entity/horse.hpp"
#include "entity/entity_interp.hpp"
#include "render/block_outline.hpp"
#include "render/entity_renderer.hpp"
#include "render/lava_embers.hpp"
#include "render/gpu_timer.hpp"
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <memory>
#include <string>

class Engine {
public:
  Engine(int w, int h, const std::string &t)
      : win_title(t), win_width(w), win_height(h) {};
  ~Engine();

  bool init();
  void run();

  // A screenshot run (see core/shot.hpp): call before init().
  void setShot(ShotPlan plan);
  // 0 unless a screenshot run failed.
  int exitCode() const { return exit_code; }

private:
  GLFWwindow *window = nullptr;
  std::string win_title;
  int win_width, win_height;
  int win_pos_x = 0, win_pos_y = 0;
  bool shown_vsync = false, shown_fullscreen = false; // what the window has now

  // The game being played (single player, hosted or joined); null in the menu.
  std::unique_ptr<Session> session;
  Audio audio{musicPaths(), effectPaths()};
  MusicDirector music;
  bool in_danger = false; // from the last EntitySnapshot
  FootstepDirector footsteps;
  CueSounds cue_sounds; // the Game's SoundCues
  MiningSounds mining_sounds;
  LavaBubbles lava_bubbles; // lava popping near you
  UiSounds ui_sounds; // the inventory's and journal's
  BlastEffects blast_effects; // explosions' puffs and camera shake
  struct Bolt { Lightning bolt; double since; };
  std::vector<Bolt> bolts;    // Storm's lightning, for a moment
  CombatTextView combat_text; // "Miss", "Crit!", "Blocked" floating up
  LavaEmbers lava_embers;     // sparks off open lava near the camera
  void updateMusic();
  // Our steps and other players' nearby, from this frame's positions.
  void updateFootsteps();
  PlayerId player_id = 0;
  uint32_t respawn_count = 0;     // echoed in MovePlayer; see Respawned
  SendRate move_rate{60.0};       // MovePlayer pace, whatever the frame rate
  std::unique_ptr<Player> player; // the local player; created on Joined
  std::string last_rejection;     // latest CommandRejected, for the debug panel
  XpView xp_view;                    // the XP bar and level-up show
  uint32_t coins = 0;                // the wallet, as last told
  uint32_t coins_gained = 0;         // the latest gain, shown for a moment
  double coins_gained_at = 0.0;
  static constexpr double kCoinPopSeconds = 2.0;
  // Our level where levels count, else -1.
  int ownLevel() const;
  void applyLevelSpeeds();
  Inventory::Slots inventory_view{}; // the Game's latest InventoryContents
  GameMode game_mode = GameMode::Survival;   // the world's, from Joined
  PauseMenu pause;
  // Until the Game says: a new player's, full.
  static VitalsChanged fullVitals() {
    constexpr int kHp = Vitals::maxFor(0);
    return {kHp, kHp, Vitals::kBreathMax, true, false, 0, false, kHp, kHp};
  }
  VitalsChanged vitals_view = fullVitals();
  bool vitals_seen = false; // the Game has sent them this session
  // In bed: the Game's latest SleepState, since when, and whether a key has
  // been let go since lying down (so the key that walked us there doesn't
  // get us straight up again) and LeaveBed sent.
  std::optional<SleepState> sleep_view;
  double sleep_since = 0.0;
  bool bed_keys_released = false, leave_sent = false;
  bool inBed() const { return sleep_view && sleep_view->in_bed; }
  // In a boat: the Game's latest Riding, whether Shift has been let go since
  // getting in (so a held Shift doesn't get us straight out) and LeaveBoat
  // sent. Driving, the boat as we steer it, and this frame's keys for it.
  std::optional<Riding> riding_view;
  bool boat_keys_released = false, leave_boat_sent = false;
  BoatState my_boat;
  BoatInput boat_input;
  HorseState my_horse; // on a horse, steered here like the boat
  HorseInput horse_input;
  bool onHorse() const { return riding_view && isMount(riding_view->kind); }
  bool riding() const { return riding_view.has_value(); }
  bool driving() const { return riding_view && riding_view->seat == 0; }
  // The boat we're riding in, where it's drawn at `now`: our own steering
  // when we drive, else between the last two snapshots.
  std::optional<EntityView> rideView(double now) const;
  Hud hud;
  // The minimap's picture, and the Game's latest Waypoints for it.
  Minimap minimap;
  std::optional<Waypoints> waypoints;
  std::vector<MapPlayer> map_players; // the Game's latest MapPlayers
  EntityRenderer entity_renderer;
  BlockOutline block_outline;
  EntityInterpolator entity_interp;
  double last_snapshot_time = 0.0;
  std::vector<EntityView> entity_views; // this frame's interpolated entities
  std::vector<PlayerView> player_views; // this frame's other players
  PlayerLook sent_look;                 // what the Game last heard from us
  CameraView camera_view = CameraView::First; // the player's choice (V)
  CameraView shown_view = CameraView::First;  // this frame's, after bed and death
  // Our own fishing bobber in this frame's entities, if a line is out.
  const EntityView *myBobber() const {
    for (const EntityView &v : entity_views)
      if (v.kind == EntityKind::Bobber && v.owner == player_id) return &v;
    return nullptr;
  }
  InventoryScreen inventory_screen;
  SeenItems known_items;       // from KnownItems: what unlocks recipes
  JournalProgress journal;     // from JournalState
  JournalView journal_book;    // the book (J), drawn while journal_open
  bool journal_open = false;   // over the game, with the inventory's free cursor
  bool feats_open = false;     // the feats screen (K), likewise
  // Talking to a villager: which, who they are and how far in.
  struct Talking {
    EntityId id = 0;
    uint32_t variant = 0;
    int turn = 0;
    uint8_t page = 0; // a TalkPage
    double held_at = 0.0; // when they were last asked to stay
  };
  std::optional<Talking> talking;
  uint8_t feats_view = 0;      // our picks
  bool looking_in = false;     // the inventory was opened on a chest or furnace
  bool known_baseline = true;  // the first KnownItems after joining: no popup
  int crafting_scroll = 0;     // first crafting row shown
  char palette_search[kPaletteSearchBytes] = {}; // creative: typed in the palette's box
  int palette_scroll = 0;      // and the first row of it shown
  bool palette_dragging = false; // the scroll bar is held
  bool enchanting = false;     // the inventory was opened at an Enchanting Table
  int enchant_slot = 0;        // the slot whose item is on the table (it stays there)
  int enchant_scroll = 0;      // first enchanting row shown
  std::optional<ContainerView> container_view; // the furnace being looked into
  // Chat: what's been said, whether the panel is open (keys type into it),
  // whether it opened this frame, and what's typed so far.
  ChatLog chat_log;
  bool chat_open = false, chat_opening = false;
  char chat_buf[kChatBufBytes] = {};
  void setChatOpen(bool open);
  // Survival: the block the held left button is working on, and for how long.
  struct Mining {
    glm::ivec3 pos{0};
    float seconds = 0.0f;
    float progress = 0.0f;
    BlockType block = BlockType::AIR;
    bool breaking = false; // making progress this frame (so it makes hits)
  };
  std::optional<Mining> mining;
  bool swinging = false; // this press hit a creature: holding it doesn't mine
  Viewmodel viewmodel;   // the item in your hand in first person
  void updateMining(float dt);
  // The held right button: keeps placing in the first block's layer.
  std::optional<PlaceRepeat> place_repeat;
  void updatePlacing(float dt);
  // A held bow: pulled back while the right button is down, loosed on release.
  void updateBow();
  std::optional<double> bow_since; // when the draw began (glfw time)
  float bowDraw() const;
  // The crafting panel's rows right now (inventory, discoveries, a table near).
  std::vector<CraftRow> craftingRowsNow();
  // The item on the Enchanting Table (empty if it can't be enchanted).
  ItemStack enchantItem() const;
  Inventory inventoryNow() const; // as last sent, armor and all
  std::vector<EnchantRow> enchantRowsNow() const;
  TitleMenu menu;
  MenuScene scene; // the live world behind the menu
  double join_started = 0.0; // a guest waiting for Joined since then

  // Where each played frame's time goes, for the debug panel.
  FrameProfile frame_profile;
  GpuTimer gpu_timer;
  enum GpuSpan { kGpuScene, kGpuHud };
  void endProfiledFrame();

  bool first_mouse = true;
  float last_frame = 0.0f;
  float delta_time = 0.0f;
  float last_x;
  float last_y;


  static void keyCallback(GLFWwindow *window, int key, int, int action, int);
  static void framebufferSizeCallback(GLFWwindow *window, int width,
                                      int height);
  static void mouseCallback(GLFWwindow *window, double xpos, double ypos);
  static void mouseButtonCallback(GLFWwindow *window, int button, int action, int mods);
  static void scrollCallback(GLFWwindow *window, double xoffset, double yoffset);
  static void windowResize(GLFWwindow *window, int width, int height);
  World &world() { return session->world(); }
  Connection &connection() { return session->connection(); }
  // Starts playing in `s` with fresh client-side state.
  void startSession(std::unique_ptr<Session> s);
  // Opens `choice`'s world as a single player game.
  void startWorld(const TitleMenu::Choice &choice);

  // A screenshot run: the steps from an empty window to a saved picture.
  struct ShotRun {
    ShotPlan plan;
    enum class Stage { Start, Load, Give, Equip, Settle, Capture } stage = Stage::Start;
    double since = 0.0, capture_at = 0.0, swing_at = 0.0;
    bool swung = false, snap = false;
    GLuint fbo = 0, color = 0, depth = 0;
  };
  std::optional<ShotRun> shot;
  // Eating is the Game's to allow; the hand only moves once the food has gone.
  int eating_slot = -1;
  double eating_asked = 0.0;
  void askToEat();
  int exit_code = 0;
  void shotCreateTarget();
  void drawTitleArt();
  void shotPrepareTitle();
  void shotBeforeFrame();
  void shotAfterFrame();
  void shotFail(const std::string &why);
  // Saves and leaves the current game, back to the menu with `message`.
  void endSession(std::string message = {});
  bool playing() const { return session && player; }
  void menuFrame();
  bool paused() const { return pause.isOpen(); }
  void renderPalette(const HudLayout &layout);
  void pauseAction(PauseMenu::Action action);
  void applyDisplaySettings();
  void startFromMenu(const TitleMenu::Choice &choice);
  // Shows or captures the cursor to match the game's state; once per frame.
  void updateCursor();
  void debugMultiplayer();
  void processInput(GLFWwindow *window);
  void update();
  void handleEvents();
  void selectSlot(int slot);
  void setInventoryOpen(bool open);
  void render();
  void renderCrosshair();
  void renderCreatureTag(const glm::mat4 &view_projection);
  void drawCreatureTag(const glm::mat4 &view_projection, const EntityView &creature, int level);
  void renderNameTags(const glm::mat4 &view_projection);
  void renderLightning(const glm::mat4 &view_projection);
  void renderCombatText(const glm::mat4 &view_projection);
  void debug();
  void debugInventory();
  void cleanup();
};
