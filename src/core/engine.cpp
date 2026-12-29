#include "ui/talk_view.hpp"
#include "item/farming.hpp"
#include "item/mining.hpp"
#include "core/engine.hpp"
#include "item/bow.hpp"
#include "ui/cursor.hpp"
#include "ui/menu_style.hpp"
#include "block/block_data.hpp"
#include "core/config.hpp"
#include "core/constants.hpp"
#include "core/seed.hpp"
#include "world/world_save.hpp"
#include "core/settings.hpp"
#include "render/renderer.hpp"
#include "imgui/backends/imgui_impl_glfw.h"
#include "imgui/backends/imgui_impl_opengl3.h"
#include "imgui/imgui.h"
#include "entity/player_model.hpp"
#include "physics/ray.hpp"
#include "progress/feats.hpp"
#include "ui/feats_view.hpp"
#include "progress/creature_level.hpp"
#include "util/memory.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include <GLFW/glfw3.h>
#include <glm/ext/scalar_constants.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>

Engine::~Engine() { cleanup(); }

void Engine::setShot(ShotPlan plan) {
  // A title screen picture shows the defaults, not whoever runs it.
  if (!plan.title.empty()) g_settings = Settings{};
  g_settings.fullscreen = false;
  g_settings.vsync = false;
  g_settings.window_width = plan.width;
  g_settings.window_height = plan.height;
  g_settings.world_seed = plan.seed;
  shot = ShotRun{std::move(plan)};
}

bool Engine::init() {
  // world_seed was already resolved from voxel.properties (blank = random).
  g_settings.noise_offset = noiseOffsetFor(g_settings.world_seed);
  // Note: a loaded save overrides seed/noise_offset in run() before world gen.

  if (!glfwInit()) {
    std::cerr << "Failed to initialize GLFW\n";
    return false;
  }

  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

  GLFWmonitor *primaryMonitor = glfwGetPrimaryMonitor();
  if (!primaryMonitor) {
    std::cerr << "Failed to get primary monitor\n";
    return false;
  }

  const GLFWvidmode *mode = glfwGetVideoMode(primaryMonitor);
  if (!mode) {
    std::cerr << "Failed to get video mode of primary monitor\n";
    return false;
  }

  if (g_settings.fullscreen) {
    win_width = mode->width;
    win_height = mode->height;
  } else {
    win_width = g_settings.window_width;
    win_height = g_settings.window_height;
  }
  last_x = win_width / 2.0f;
  last_y = win_height / 2.0f;

  if (shot) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE); // drawn off screen
  window = glfwCreateWindow(win_width, win_height, win_title.c_str(),
                            g_settings.fullscreen ? primaryMonitor : nullptr,
                            nullptr);
  if (!window) {
    std::cerr << "Failed to create GLFW window\n";
    glfwTerminate();
    return false;
  }

  glfwMakeContextCurrent(window);
  glfwSetWindowUserPointer(window, this);
  glfwSetKeyCallback(window, keyCallback);
  glfwSetCursorPosCallback(window, mouseCallback);
  glfwSetMouseButtonCallback(window, mouseButtonCallback);
  glfwSetScrollCallback(window, scrollCallback);
  glfwSetFramebufferSizeCallback(window, windowResize);


  if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
    std::cerr << "Failed to initialize GLAD\n";
    return false;
  }

  // OpenGL settings
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LESS);
  glEnable(GL_FRAMEBUFFER_SRGB);
  glEnable(GL_CULL_FACE);
  glCullFace(GL_BACK);
  glFrontFace(GL_CCW);
  glDisable(GL_BLEND);
  glClearDepth(1.0);
  glDepthRange(0.0, 1.0);
  glViewport(0, 0, win_width, win_height);
  if (shot) shotCreateTarget();

  glfwSwapInterval(g_settings.vsync ? 1 : 0);
  shown_vsync = g_settings.vsync;
  shown_fullscreen = g_settings.fullscreen;

  // ImGui
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

  ImGui::StyleColorsDark();
  applyMenuStyle();

  // Platform/Renderer bindings
  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init("#version 330");

  if (!hud.init("res/block_atlas.png", "res/item_atlas.png"))
    std::cerr << "HUD icons unavailable; drawing empty slots\n";
  if (!entity_renderer.init())
    std::cerr << "Entity textures unavailable\n";
  SettingsPage::setPreview([this](const PlayerLook &look, std::string_view name, int width, int height) {
    return entity_renderer.drawPreview(look, name, width, height, glfwGetTime());
  });
  block_outline.init();
  gpu_timer.init();

  return true;
}

void Engine::run() {
  menu.open();
  if (shot && !shot->plan.title.empty()) shotPrepareTitle();
  while (!glfwWindowShouldClose(window)) {
    float currentFrame = glfwGetTime();
    delta_time = currentFrame - last_frame;
    last_frame = currentFrame;
    applyDisplaySettings();
    updateCursor();
    updateMusic();

    if (shot) shotBeforeFrame();
    const bool in_game = playing();
    if (in_game) {
      {
        FrameProfile::Scoped t(frame_profile, FrameProfile::Update);
        processInput(window);
      }
      update();
      if (playing()) render(); // the update may have ended the game
      if (playing()) updateFootsteps(); // after render, which moves the others
    } else if (shot && shot->plan.gallery.empty() && shot->plan.title.empty()) {
      glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
      glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    } else if (!shot || !shot->plan.title.empty()) {
      menuFrame();
    }
    if (shot) shotAfterFrame();

    const double swap_start = glfwGetTime();
    glfwSwapBuffers(window);
    if (in_game) {
      frame_profile.add(FrameProfile::Swap, (glfwGetTime() - swap_start) * 1000.0);
      endProfiledFrame();
    }
    glfwPollEvents();
  }

  endSession(); // persist on quit
  scene.close(); // while the GL context is still alive
}

void Engine::updateMusic() {
  MusicInput in;
  in.dt = delta_time;
  in.in_world = playing();
  if (in.in_world) in.day_fraction = session->clock().time_of_day / 86400.0f;
  in.danger = in.in_world && in_danger && !vitals_view.dead;
  in.volume = g_settings.music_volume;
  in.ended = audio.ended();
  audio.apply(music.update(in));
}

void Engine::updateFootsteps() {
  if (!PauseMenu::worldRuns(session->mode() == Session::Mode::Single, paused())) return;
  // The block under a pair of feet: a slab or stair top counts.
  auto under = [this](glm::vec3 feet) { return world().getBlockAt(feet - glm::vec3(0.0f, 0.05f, 0.0f)); };

  FootstepInput in;
  in.dt = delta_time;
  in.listener = player->getCamera().position;

  Walker me;
  me.id = player_id;
  me.local = true;
  me.position = player->getFeetPosition();
  me.on_ground = player->isOnGround();
  me.crouch = player->isCrouching();
  me.fly = player->isFlyMode();
  me.in_water = player->isInWater();
  me.riding = riding();
  me.sleeping = inBed() || vitals_view.dead;
  me.climbing = player->isClimbing();
  me.ground = stepSurface(under(me.position));
  in.walkers.push_back(me);

  // Others: only where they are is known, so the ground under them decides.
  for (const PlayerView &p : player_views) {
    Walker w;
    w.id = p.id;
    w.position = p.position;
    const BlockType below = under(p.position);
    w.on_ground = blocksMovement(below);
    w.crouch = p.crouch;
    w.in_water = isWater(world().getBlockAt(p.position + glm::vec3(0.0f, 0.1f, 0.0f)));
    w.riding = p.riding != 0;
    w.sleeping = p.sleeping;
    w.climbing = isLadder(world().getBlockAt(p.position + glm::vec3(0.0f, 0.1f, 0.0f))) ||
                 isLadder(world().getBlockAt(p.position + glm::vec3(0.0f, 1.0f, 0.0f)));
    w.ground = stepSurface(below);
    in.walkers.push_back(w);
  }

  audio.setListener(in.listener, player->getCamera().front);
  for (const SoundEvent &e : footsteps.update(in)) audio.play(e, g_settings.sfx_volume);

  UiState ui;
  ui.book = journal_open || feats_open;
  ui.bag = player->isInventoryOpen() && !journal_open && !feats_open && !talking && !looking_in;
  ui.page = static_cast<int>(journal_book.tab()) * 64 + static_cast<int>(journal_book.page());
  for (const SoundEvent &e : ui_sounds.update(ui)) audio.play(e, g_settings.sfx_volume);
}

// The GPU's timings come in some frames late, and are added to the frame
// being closed.
void Engine::endProfiledFrame() {
  auto gpu = gpu_timer.endFrame();
  if (gpu[kGpuScene]) frame_profile.add(FrameProfile::GpuScene, *gpu[kGpuScene]);
  if (gpu[kGpuHud]) frame_profile.add(FrameProfile::GpuHud, *gpu[kGpuHud]);
  if (playing())
    if (auto shadows = world().getRenderStats().shadow_gpu_ms)
      frame_profile.add(FrameProfile::GpuShadows, *shadows);
  frame_profile.endFrame();
}

// ─── Display settings ──────────────────────────────────────────────────
// F11 and the settings page only change g_settings; the window follows
// here, once per frame.

void Engine::applyDisplaySettings() {
  if (g_settings.vsync != shown_vsync) {
    shown_vsync = g_settings.vsync;
    glfwSwapInterval(shown_vsync ? 1 : 0);
  }
  if (g_settings.fullscreen == shown_fullscreen) return;
  shown_fullscreen = g_settings.fullscreen;
  if (shown_fullscreen) {
    glfwGetWindowPos(window, &win_pos_x, &win_pos_y);
    glfwGetWindowSize(window, &win_width, &win_height);
    GLFWmonitor *monitor = glfwGetPrimaryMonitor();
    const GLFWvidmode *mode = glfwGetVideoMode(monitor);
    glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
  } else {
    glfwSetWindowMonitor(window, nullptr, win_pos_x, win_pos_y, win_width, win_height, 0);
  }
}

// ─── Title menu ────────────────────────────────────────────────────────

void Engine::menuFrame() {
  // A guest waits here for the host's Joined (or a refusal).
  if (session) {
    session->frame(delta_time, glfwGetTime());
    handleEvents();
    if (session && !player && glfwGetTime() - join_started > 10.0)
      endSession("The host didn't answer");
  }

  // The last played world, circling behind the menu (not while joining:
  // the scene and a guest's world can't share the global seed).
  // A screenshot run shows the scenic seed, never a person's world.
  if (!session && !scene.isOpen())
    scene.open(WorldSave::worldDir(shot ? "shot-title" : g_settings.world_name));

  glClearColor(0.10f, 0.12f, 0.16f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  scene.frame(delta_time, win_width, win_height);
  ImGui_ImplOpenGL3_NewFrame();
  ImGui_ImplGlfw_NewFrame();
  ImGui::NewFrame();
  // The scene fades in from the menu colour as its chunks arrive.
  float cover = scene.isOpen() ? scene.cover() : 1.0f;
  if (cover > 0.0f)
    ImGui::GetBackgroundDrawList()->AddRectFilled(
        ImVec2(0, 0), ImVec2(static_cast<float>(win_width), static_cast<float>(win_height)),
        IM_COL32(26, 31, 41, static_cast<int>(cover * 255)));
  std::string name = g_settings.player_name;
  std::string last_world = g_settings.world_name;
  TitleMenu::Choice choice = menu.draw(glfwGetTime(), name, last_world,
                                       static_cast<uint16_t>(g_settings.server_port));
  g_settings.player_name = name;
  drawTitleArt();
  menu.drawVersion();
  if (last_world != g_settings.world_name) { // a rename, or a world chosen to play
    g_settings.world_name = last_world;
    saveServerProperties();
  }
  ImGui::Render();
  ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

  if (session || shot) return; // already joining, or only taking a picture
  if (choice.kind == TitleMenu::Choice::Quit) glfwSetWindowShouldClose(window, true);
  else if (choice.kind != TitleMenu::Choice::None) startFromMenu(choice);
}

// Behind the menu's windows, after it has run so it matches the page shown.
void Engine::drawTitleArt() {
  const ImGuiIO &io = ImGui::GetIO();
  const float w = io.DisplaySize.x, h = io.DisplaySize.y;
  const double now = glfwGetTime();
  if (!menu.onMainPage()) {
    hud.drawTitleHeader(w, h, lastMenuPanel().y, now);
    return;
  }
  const TitleLayout t = titleLayout(w, h);
  unsigned int hero = 0;
  if (t.hero.w > 0) // twice the pixels it's shown at; turning a little to and fro
    hero = entity_renderer.drawPreview(
        g_settings.player_look, g_settings.player_name, static_cast<int>(t.hero.w * 2),
        static_cast<int>(t.hero.h * 2), now, static_cast<float>(std::sin(now * 0.5) * 22.0));
  hud.drawTitleScreen(w, h, hero, g_settings.player_name, now);
}

void Engine::shotCreateTarget() {
  ShotRun &s = *shot;
  glGenTextures(1, &s.color);
  glBindTexture(GL_TEXTURE_2D, s.color);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, s.plan.width, s.plan.height, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glGenRenderbuffers(1, &s.depth);
  glBindRenderbuffer(GL_RENDERBUFFER, s.depth);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, s.plan.width, s.plan.height);
  glGenFramebuffers(1, &s.fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, s.fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s.color, 0);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, s.depth);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    shotFail("can't make an off-screen buffer");
}

void Engine::shotFail(const std::string &why) {
  std::cerr << "[shot] " << why << "\n";
  exit_code = 1;
  glfwSetWindowShouldClose(window, true);
}

// Made-up worlds for the list in a title screen picture, in a folder of their
// own that is wiped each time.
void Engine::shotPrepareTitle() {
  const std::filesystem::path root = WorldSave::worldDir("shot-title");
  std::error_code ignored;
  std::filesystem::remove_all(root, ignored);
  createWorld(root, "Castle Hill", "4117", GameMode::Creative);
  createWorld(root, "Grumble Valley", "20261026", GameMode::Survival);
  menu.showPage(shot->plan.title, root);
}

// Each frame of a screenshot run: draw into the off-screen buffer, and move the
// scene along one step (give the item, pick the view, wait, swing, snap).
void Engine::shotBeforeFrame() {
  ShotRun &s = *shot;
  using Stage = ShotRun::Stage;
  glBindFramebuffer(GL_FRAMEBUFFER, s.fbo);
  glViewport(0, 0, s.plan.width, s.plan.height);
  win_width = s.plan.width;
  win_height = s.plan.height;
  const double now = glfwGetTime();
  if (!s.plan.title.empty()) { // the menu draws itself; wait for the scene
    if (s.stage == ShotRun::Stage::Start) s.stage = ShotRun::Stage::Settle, s.since = now;
    if (now - s.since >= s.plan.wait) s.snap = true;
    return;
  }
  if (!s.plan.gallery.empty()) { // no world: just the sheet, then done
    const auto entries = galleryEntries(s.plan.gallery);
    const int wide = s.plan.gallery == "enemies"            ? 3
                     : s.plan.gallery == "held"               ? 18
                     : s.plan.gallery.starts_with("hair") ? std::size(kHairStyleNames) - 1
                     : s.plan.gallery == "accessories" || s.plan.gallery.starts_with("outfits")
                         ? entries.size() / 4
                                                          : 5;
    const int columns = std::min<int>(wide, entries.size());
    entity_renderer.drawGallery(entries, columns, s.plan.width, s.plan.height, s.plan.spin,
                                std::max(s.plan.swing, 0.0f));
    s.snap = true;
    return;
  }
  if (s.plan.mouse_x >= 0) // no real pointer over a hidden window
    ImGui::GetIO().AddMousePosEvent(static_cast<float>(s.plan.mouse_x),
                                    static_cast<float>(s.plan.mouse_y));
  switch (s.stage) {
  case Stage::Start: {
    // Always a fresh world of its own: never a person's save.
    std::error_code ignored;
    std::filesystem::remove_all(WorldSave::worldDir("shot"), ignored);
    TitleMenu::Choice choice;
    choice.kind = TitleMenu::Choice::Play;
    choice.world = "shot";
    if (s.plan.search)
      createWorld(std::filesystem::path(WorldSave::worldDir("shot")).parent_path(), "shot", std::to_string(s.plan.seed),
                  GameMode::Creative);
    startWorld(choice);
    s.stage = Stage::Load;
    s.since = now;
    break;
  }
  case Stage::Load:
    if (playing()) {
      s.stage = Stage::Give;
      s.since = now;
    } else if (now - s.since > 60.0) {
      shotFail("the world didn't load");
    }
    break;
  case Stage::Give:
    if (now - s.since >= s.plan.wait) {
      // Noon, unless what's spawned would vanish in it (then just after dusk).
      const bool vanishes = s.plan.spawn && entityType(*s.plan.spawn).enemy &&
                            entityType(*s.plan.spawn).enemy->vanish_at_dawn;
      connection().send(SetTimeOfDay{vanishes ? 65800.0f : 43200.0f});
      if (s.plan.hold) connection().send(GiveItem{*s.plan.hold, 1, s.plan.hold_enchant});
      if (s.plan.spawn && session->game() && player) { // three blocks ahead, dropped from a little above
        const Camera &cam = player->getCamera();
        const glm::vec3 ahead = glm::normalize(glm::vec3(cam.front.x, 0.0f, cam.front.z));
        const auto id = session->game()->entities().spawn(*s.plan.spawn, player->getPosition() + ahead * 3.0f + glm::vec3(0.0f, 2.5f, 0.0f));
        if (Entity *e = id ? session->game()->entities().find(*id) : nullptr; e && s.plan.chill)
          e->chill_ms = 60000;
      }
      if (!s.plan.screen.empty()) { // something of each sort to look at
        const std::pair<ItemId, Enchant> kit[] = {
            {ItemId::IRON_SWORD, Enchant::Frost},       {ItemId::RUBY_SWORD, Enchant::Fire},
            {ItemId::DIAMOND_PICKAXE, Enchant::Paydirt}, {ItemId::STONE_AXE, Enchant::Swift},
            {ItemId::BOW, Enchant::Sturdy},              {ItemId::IRON_HOE, Enchant::Bounty},
            {ItemId::IRON_BOOTS, Enchant::FeatherFall},  {ItemId::GOLD_CHESTPLATE, Enchant::Thorns},
            {ItemId::IRON_PICKAXE, Enchant::None},       {ItemId::BREAD, Enchant::None}};
        for (const auto &[item, enchant] : kit) connection().send(GiveItem{item, 1, enchant});
        // Enough for some enchantments, short for others, and others still "???".
        const std::pair<ItemId, uint16_t> parts[] = {
            {itemForBlock(BlockType::GLOW_CRYSTAL), 12}, {ItemId::RUBY, 3}, {ItemId::COAL, 20},
            {ItemId::COPPER_INGOT, 6}, {ItemId::FEATHER, 9}, {ItemId::IRON_INGOT, 5},
            {itemForBlock(BlockType::OBSIDIAN), 1}};
        for (const auto &[item, count] : parts) connection().send(GiveItem{item, count});
        if (session->game() && player)
          session->game()->world().setBlockAt(
              glm::ivec3(glm::floor(player->getPosition())) + glm::ivec3(2, 0, 0),
              BlockType::ENCHANTING_TABLE);
      }
      s.stage = Stage::Equip;
      s.since = now;
    }
    break;
  case Stage::Equip:
    if (now - s.since >= 0.5) {
      if (s.plan.hold) {
        for (int i = 0; i < kHotbarSlots; ++i)
          if (inventory_view[i].id == *s.plan.hold) selectSlot(i);
      }
      camera_view = s.plan.view == "first"    ? CameraView::First
                    : s.plan.view == "behind" ? CameraView::Behind
                                              : CameraView::Front;
      if (!s.plan.screen.empty()) {
        enchanting = s.plan.screen == "enchanting";
        if (s.plan.search) s.plan.search->copy(palette_search, kPaletteSearchBytes - 1);
        enchant_slot = player->getSelectedHotbarSlot();
        for (int i = 0; i < kHotbarSlots; ++i) // the plain pickaxe, unless something's held
          if (!s.plan.hold && inventory_view[i].id == ItemId::IRON_PICKAXE) enchant_slot = i;
        setInventoryOpen(true);
      }
      s.stage = Stage::Settle;
      s.since = now;
    }
    break;
  case Stage::Settle:
    if (now - s.since >= 1.5) { // the item has risen, the camera has settled
      s.capture_at = now + 0.5;
      s.swing_at = s.capture_at - std::max(s.plan.swing, 0.0f) * kSwingSeconds;
      s.stage = Stage::Capture;
    }
    break;
  case Stage::Capture:
    if (s.plan.swing >= 0.0f && !s.swung && now >= s.swing_at) {
      viewmodel.swing();
      s.swung = true;
    }
    if (now >= s.capture_at) s.snap = true;
    break;
  }
}

void Engine::shotAfterFrame() {
  ShotRun &s = *shot;
  if (!s.snap) return;
  const int w = s.plan.width, h = s.plan.height;
  std::vector<uint8_t> px(static_cast<size_t>(w) * h * 3), flipped(px.size());
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
  for (int y = 0; y < h; ++y) // GL's rows run bottom to top
    std::copy_n(px.begin() + static_cast<size_t>(y) * w * 3, w * 3,
                flipped.begin() + static_cast<size_t>(h - 1 - y) * w * 3);
  if (writePng(s.plan.path, w, h, flipped)) std::cout << "[shot] wrote " << s.plan.path << "\n";
  else shotFail("can't write " + s.plan.path);
  glfwSetWindowShouldClose(window, true);
}

void Engine::startFromMenu(const TitleMenu::Choice &choice) {
  saveServerProperties(); // remember the name (and the last world) for next time
  startWorld(choice);
}

void Engine::startWorld(const TitleMenu::Choice &choice) {
  // World generation reads the global seed: the scene must be gone first.
  scene.close();

  Session::Options opts;
  opts.name = g_settings.player_name;
  opts.look = g_settings.player_look;
  sent_look = opts.look;
  opts.save_dir = WorldSave::worldDir(choice.world);
  opts.world_name = choice.world;
  opts.port = static_cast<uint16_t>(g_settings.server_port);

  std::string error;
  std::unique_ptr<Session> s;
  switch (choice.kind) {
    case TitleMenu::Choice::Play:
      s = Session::local(Session::Mode::Single, opts, error);
      break;
    case TitleMenu::Choice::Host:
      s = Session::local(Session::Mode::Host, opts, error);
      break;
    case TitleMenu::Choice::Join:
      opts.port = choice.address.port;
      menu.setStatus("Joining " + choice.address.host + "...");
      s = Session::join(choice.address.host, opts, error);
      break;
    default:
      return;
  }
  if (!s) {
    menu.open(error);
    return;
  }
  join_started = glfwGetTime();
  startSession(std::move(s));
}

void Engine::updateCursor() {
  CursorState state;
  state.playing = playing();
  state.paused = paused();
  state.debug = g_settings.show_debug;
  state.inventory = player && player->isInventoryOpen();
  state.chat = chat_open;
  bool free = cursorFree(state) || g_settings.show_cursor;

  // While captured, ImGui must not set its own cursor (it would show it).
  ImGuiIO &io = ImGui::GetIO();
  if (free) io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
  else io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

  int want = free ? GLFW_CURSOR_NORMAL : GLFW_CURSOR_DISABLED;
  if (glfwGetInputMode(window, GLFW_CURSOR) != want) {
    glfwSetInputMode(window, GLFW_CURSOR, want);
    first_mouse = true; // no camera jump when it's captured again
  }
  // On Wayland (seen on Hyprland), capturing while the pointer is over the
  // window locks the pointer and hides the cursor in one go, and the
  // compositor shows the cursor again once the lock takes effect. Asking for
  // no cursor again (this keeps the lock) makes it stick; it's one tiny
  // request a frame, and also covers anything else that brings it back.
  if (!free) glfwSetCursor(window, nullptr);
}

void Engine::startSession(std::unique_ptr<Session> s) {
  session = std::move(s);
  if (!session) return;
  audio.loadEffects(); // decoded in the background; only the first time
  // Fresh client-side view of the new game.
  player.reset();
  player_id = 0;
  respawn_count = 0;
  move_rate.reset();
  last_rejection.clear();
  inventory_view = {};
  inventory_screen.setArmor({});
  xp_view.reset();
  coins = coins_gained = 0;
  feats_view = 0;
  journal_open = feats_open = looking_in = enchanting = false;
  talking.reset();
  vitals_view = fullVitals();
  vitals_seen = false;
  sleep_view.reset();
  riding_view.reset();
  camera_view = CameraView::First;
  minimap = Minimap{};
  waypoints.reset();
  map_players.clear();
  chat_log.clear();
  setChatOpen(false);
  entity_interp = EntityInterpolator{};
  entity_views.clear();
  player_views.clear();
  world().init();
  // The Joined reply creates the local player (at once in-process; a guest
  // waits for the host in the menu).
  handleEvents();
}

void Engine::endSession(std::string message) {
  if (!session) return;
  session->end();
  session.reset();
  player.reset();
  in_danger = false;
  pause.close();
  g_settings.show_debug = false;
  menu.open(std::move(message));
}

// ─── Input Processing (polled every frame) ─────────────────────────────

void Engine::processInput(GLFWwindow *window) {
  boat_input = {};
  // Don't process movement when inventory or chat is open or while dead
  if (player->isInventoryOpen() || chat_open || vitals_view.dead || paused()) return;

  // In a boat: Shift (pressed afresh) gets out; the driver's W and S drive,
  // and the boat turns toward where they look.
  if (riding()) {
    bool shift = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;
    if (!shift) boat_keys_released = true;
    else if (boat_keys_released && !leave_boat_sent) {
      connection().send(LeaveBoat{});
      leave_boat_sent = true;
    }
    boat_input.forward = glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS;
    boat_input.back = glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS;
    boat_input.look_yaw = boatYawFor(player->getCamera().yaw);
    horse_input.forward = boat_input.forward;
    horse_input.back = boat_input.back;
    horse_input.jump = glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS;
    horse_input.look_yaw = boat_input.look_yaw;
    return;
  }

  // In bed: a movement key or jump (pressed afresh) gets us up.
  if (inBed()) {
    bool any = false;
    for (int key : {GLFW_KEY_W, GLFW_KEY_A, GLFW_KEY_S, GLFW_KEY_D, GLFW_KEY_SPACE})
      any |= glfwGetKey(window, key) == GLFW_PRESS;
    if (!any) bed_keys_released = true;
    else if (bed_keys_released && !leave_sent) {
      connection().send(LeaveBed{});
      leave_sent = true;
    }
    return;
  }

  PlayerInput input;
  input.forward  = glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS;
  input.backward = glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS;
  input.left     = glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS;
  input.right    = glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS;
  input.jump     = glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS;
  input.sprint   = glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS;
  input.crouch   = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;

  // In fly mode, space = up, shift = down
  if (player->isFlyMode()) {
    input.fly_up   = glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS;
    input.fly_down = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;
  }

  applyLevelSpeeds();
  player->processKeyboard(delta_time, input);
}

// ─── Update ────────────────────────────────────────────────────────────

void Engine::update() {
  if (!PauseMenu::worldRuns(session->mode() == Session::Mode::Single, paused())) return;
  std::optional<FrameProfile::Scoped> moving(std::in_place, frame_profile, FrameProfile::Update);
  // Physics runs locally; the Game is told where we ended up, and streams
  // chunks around every player's reported position when it pumps. In a
  // boat, the driver steers it here and everyone sits in their seat.
  std::optional<EntityView> boat;
  if (riding()) {
    if (driving() && onHorse()) steerHorse(my_horse, horse_input, world(), delta_time);
    else if (driving()) steerBoat(my_boat, boat_input, world(), delta_time);
    boat = rideView(glfwGetTime());
  }
  if (boat)
    player->sitAt(riderSeat(boat->kind, boat->position, boat->yaw, riding_view->seat),
                  kSeatedEyeHeight);
  else
    player->update(delta_time, &world());
  if (inBed()) {
    // Head on the pillow, at the far end of the head half.
    glm::ivec3 foot = sleep_view->bed;
    BlockType b = world().getBlockAt(glm::vec3(foot) + 0.5f);
    glm::vec3 along = isBed(b) ? glm::vec3(facingStep(bedFacing(b))) : glm::vec3(0.0f);
    player->getCamera().setPosition(glm::vec3(foot) + glm::vec3(0.5f, kBedHeight + 0.25f, 0.5f) +
                                    along * 1.35f);
  }
  updateMining(delta_time);
  updatePlacing(delta_time);
  updateBow();
  {
    // The hand follows the hotbar and where you look, and bobs while you walk
    // on the ground.
    const Camera &look = player->getCamera();
    const glm::vec3 v = player->getVelocity();
    const bool walking = player->isOnGround() && !player->isFlyMode() && !player->isInWater() &&
                         !riding();
    const ItemStack &held = inventory_view[player->getSelectedHotbarSlot()];
    viewmodel.setDraw(shot && shot->plan.draw > 0.0f ? shot->plan.draw : bowDraw());
    viewmodel.update(delta_time, held.empty() ? ItemId::NONE : held.id, look.yaw, look.pitch,
                     walking ? glm::length(glm::vec2(v.x, v.z)) : 0.0f, g_settings.view_bobbing);
  }
  blast_effects.update(delta_time);
  {
    const auto block_at = [&](glm::ivec3 p) { return world().getBlockAt(glm::vec3(p) + 0.5f); };
    const glm::vec3 eye = player->getCamera().getPosition();
    lava_embers.update(delta_time, eye, block_at);
    if (auto pop = lava_bubbles.update(delta_time, eye, block_at))
      audio.play(*pop, g_settings.sfx_volume);
  }
  {
    std::optional<MiningNow> now;
    if (mining && mining->breaking) now = MiningNow{mining->pos, mining->block};
    if (auto hit = mining_sounds.update(now, delta_time)) audio.play(*hit, g_settings.sfx_volume);
  }
  const Camera &cam = player->getCamera();
  MovePlayer move;
  move.position = player->getPosition();
  move.yaw = cam.yaw;
  move.pitch = cam.pitch;
  move.fly = player->isFlyMode();
  move.crouch = player->isCrouching();
  move.on_ground = player->isOnGround();
  move.sprinting = player->isSprinting();
  move.in_water = player->isInWater();
  move.eyes_underwater = player->isUnderwater();
  move.respawn = respawn_count;
  if (boat && driving()) {
    move.boat = riding_view->boat;
    move.boat_position = onHorse() ? my_horse.position : my_boat.position;
    move.boat_yaw = onHorse() ? my_horse.yaw : my_boat.yaw;
  }
  if (move_rate.due(glfwGetTime())) connection().send(move);
  session->follow(player->getPosition());
  if (g_settings.show_minimap) minimap.update(world(), player->getPosition(), delta_time);
  moving.reset();

  {
    FrameProfile::Scoped t(frame_profile, FrameProfile::Game);
    session->frame(delta_time, glfwGetTime());
    handleEvents();
  }
  if (!session) return; // the game ended (host left, connection lost)

  {
    FrameProfile::Scoped t(frame_profile, FrameProfile::Uploads);
    world().update(delta_time);
  }

  if (g_settings.wireframe) {
    glLineWidth(2.0f);
    glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
  } else {
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
  }
}

// ─── Events from the Game ──────────────────────────────────────────────

void Engine::handleEvents() {
  std::vector<Event> events;
  session->poll(events);
  for (const Event &ev : events) {
    if (const auto *joined = std::get_if<Joined>(&ev)) {
      player_id = joined->id;
      player = std::make_unique<Player>(joined->position);
      player->getCamera().setPosition(joined->position);
      Camera &cam = player->getCamera();
      cam.yaw = joined->yaw;
      cam.pitch = joined->pitch;
      cam.processMouseMovement(0.0f, 0.0f); // refresh direction vectors
      player->setSelectedHotbarSlot(joined->slot);
      game_mode = joined->mode;
      *player->getFlyModePtr() = joined->fly;
      player->setFlyAllowed(rulesFor(game_mode).fly);
      riding_view.reset();
      known_items.reset();
      journal = {};
      known_baseline = true;
      container_view.reset();
      inventory_screen.setContainer(std::nullopt);
      crafting_scroll = 0;
      menu.close();
    }
    else if (const auto *refused = std::get_if<JoinRefused>(&ev)) {
      return endSession(refused->reason);
    }
    else if (const auto *gone = std::get_if<Disconnected>(&ev)) {
      return endSession(gone->reason);
    }
    else if (const auto *rejected = std::get_if<CommandRejected>(&ev)) {
      last_rejection = rejected->reason;
    }
    else if (const auto *contents = std::get_if<InventoryContents>(&ev)) {
      // Armor that lost points while staying on took a hit: flash, as for
      // hearts. (A hit moves nothing in the inventory, unlike a swap.)
      if (contents->slots == inventory_view) for (int i = 0; i < kArmorPieces; ++i) {
        const ItemStack &was = inventory_screen.armor()[i], &is = contents->armor[i];
        if (is.id == was.id && is.wear > was.wear) hud.flashDamage(glfwGetTime());
      }
      // Food that left the hand after asking to eat it: it was eaten.
      if (eating_slot >= 0 && glfwGetTime() - eating_asked < 1.0) {
        const ItemStack &was = inventory_view[eating_slot], &is = contents->slots[eating_slot];
        if (!was.empty() && itemDef(was.id).food_heal > 0 &&
            (is.id != was.id || is.count < was.count)) {
          viewmodel.eat();
          eating_slot = -1;
        }
      }
      inventory_view = contents->slots;
      inventory_screen.setArmor(contents->armor);
      inventory_screen.sync(inventory_view);
    }
    else if (const auto *caught = std::get_if<Caught>(&ev)) {
      hud.notice(caughtMessage(caught->item), glfwGetTime());
    }
    else if (const auto *note = std::get_if<Notice>(&ev)) {
      hud.notice(note->text, glfwGetTime());
    }
    else if (const auto *chat = std::get_if<ChatMessage>(&ev)) {
      // The backlog from joining is in the panel, but doesn't pop up.
      chat_log.add({chat->minute, chat->from, chat->name, chat->text,
                    chat->history ? -kChatLineSeconds : glfwGetTime()});
    }
    else if (const auto *wp = std::get_if<Waypoints>(&ev)) {
      waypoints = *wp;
    }
    else if (const auto *marks = std::get_if<MapPlayers>(&ev)) {
      map_players = marks->players;
    }
    else if (const auto *ride = std::get_if<Riding>(&ev)) {
      if (ride->boat == 0) {
        riding_view.reset();
      } else {
        if (!riding()) {
          boat_keys_released = false;
          leave_boat_sent = false;
          hud.notice(isMount(ride->kind) ? "Press Shift to get off" : "Press Shift to get out",
                     glfwGetTime());
        }
        riding_view = *ride;
        // Driving starts (or starts again) from where the Game has the boat.
        my_boat = BoatState{ride->position, ride->yaw};
        my_horse = HorseState{ride->position, ride->yaw};
        my_horse.kind = ride->kind;
      }
    }
    else if (const auto *sleep = std::get_if<SleepState>(&ev)) {
      if (sleep->in_bed && !inBed()) {
        sleep_since = glfwGetTime();
        bed_keys_released = false;
        leave_sent = false;
      }
      sleep_view = *sleep;
    }
    else if (const auto *broke = std::get_if<ToolBroke>(&ev)) {
      hud.notice("Your " + std::string(itemDef(broke->item).name) + " broke!", glfwGetTime());
    }
    else if (const auto *view = std::get_if<ContainerView>(&ev)) {
      if (view->open) {
        container_view = *view;
        if (view->kind == ContainerKind::Chest)
          inventory_screen.setContainer(InventoryScreen::Container{ContainerKind::Chest, view->slots});
        else
          inventory_screen.setContainer(
              InventoryScreen::Container{view->input, view->fuel, view->output});
        inventory_screen.sync(inventory_view);
      } else if (container_view && container_view->pos == view->pos) {
        container_view.reset(); // walked away, or it's gone: back to crafting
        inventory_screen.setContainer(std::nullopt);
      }
    }
    else if (const auto *js = std::get_if<JournalState>(&ev)) {
      journal = fromWire(*js);
    }
    else if (const auto *known = std::get_if<KnownItems>(&ev)) {
      // Recipes this unlocks get a popup, except for the whole set on joining.
      std::vector<uint16_t> unlocked;
      SeenItems before = known_items;
      for (ItemId id : known->ids) see(known_items, id);
      for (size_t i = 0; i < recipes().size(); ++i)
        if (!knows(recipes()[i], before) && knows(recipes()[i], known_items))
          unlocked.push_back(static_cast<uint16_t>(i));
      if (!known_baseline && !unlocked.empty() && game_mode != GameMode::Creative) {
        std::string text = "New recipe: ";
        text += itemDef(recipes()[unlocked.front()].makes.id).name;
        if (unlocked.size() > 1) text += " (+" + std::to_string(unlocked.size() - 1) + " more)";
        hud.notice(std::move(text), glfwGetTime());
      }
      known_baseline = false;
    }
    else if (const auto *vitals = std::get_if<VitalsChanged>(&ev)) {
      // Not for the first word: joining hurt isn't being hit.
      if (vitals_seen && vitals->health < vitals_view.health) hud.flashDamage(glfwGetTime());
      vitals_seen = true;
      vitals_view = *vitals;
      if (vitals->dead && player && (feats_open || journal_open || talking)) setInventoryOpen(false);
      if (player) player->setSprintAllowed(vitals->can_sprint);
    }
    else if (const auto *respawned = std::get_if<Respawned>(&ev); respawned && player) {
      player->respawnAt(respawned->position);
      respawn_count = respawned->respawn;
    }
    else if (const auto *knocked = std::get_if<KnockedBack>(&ev); knocked && player) {
      player->knock(knocked->velocity);
    }
    else if (const auto *boom = std::get_if<Exploded>(&ev); boom && player) {
      const glm::vec3 ear = player->getCamera().position;
      if (auto sound = cue_sounds.boom(boom->position, ear)) audio.play(*sound, g_settings.sfx_volume);
      blast_effects.blast(boom->position, ear);
    }
    else if (const auto *bolt = std::get_if<Lightning>(&ev)) {
      bolts.push_back({*bolt, glfwGetTime()});
    }
    else if (const auto *said = std::get_if<CombatText>(&ev); said && player) {
      const glm::vec3 ear = player->getCamera().position;
      const bool mine = said->player != 0 && said->player == player_id;
      combat_text.add(*said, player_id, ear, glfwGetTime());
      if (auto sound = cue_sounds.word(said->word, said->position, mine, ear))
        audio.play(*sound, g_settings.sfx_volume);
    }
    else if (const auto *cue = std::get_if<SoundCue>(&ev); cue && player) {
      for (const SoundEvent &sound : cue_sounds.sounds(*cue, player->getCamera().position))
        audio.play(sound, g_settings.sfx_volume);
    }
    else if (const auto *wallet = std::get_if<CoinState>(&ev)) {
      coins = wallet->coins;
      if (wallet->gained > 0) {
        const double now = glfwGetTime();
        // Gains close together add up in the one pop-up.
        coins_gained = wallet->gained + (now - coins_gained_at < kCoinPopSeconds ? coins_gained : 0);
        coins_gained_at = now;
        if (player)
          for (const SoundEvent &sound : cue_sounds.sounds(
                   SoundCue{Cue::PickupShiny, player->getCamera().position},
                   player->getCamera().position))
            audio.play(sound, g_settings.sfx_volume);
      }
    }
    else if (const auto *progress = std::get_if<ProgressState>(&ev)) {
      feats_view = progress->feats;
      if (progress->gained == 0) {
        // Joining, or a feat picked: only a new total moves the bar.
        if (progress->xp != xp_view.xp()) xp_view.set(progress->xp);
      } else {
        xp_view.gained(progress->xp, progress->gained, progress->source, glfwGetTime());
        if (player)
          for (const SoundEvent &sound : cue_sounds.sounds(
                   SoundCue{Cue::XpGain, player->getCamera().position},
                   player->getCamera().position))
            audio.play(sound, g_settings.sfx_volume);
      }
    }
    else if (const auto *snap = std::get_if<EntitySnapshot>(&ev)) {
      entity_interp.push(*snap);
      in_danger = snap->in_danger;
      last_snapshot_time = glfwGetTime();
    }
    // BlockChanged, Welcome and TimeSync are world-level: the Session has
    // already applied them (a guest's world), or the world is the Game's own.
  }
}

std::optional<EntityView> Engine::rideView(double now) const {
  if (!riding_view) return std::nullopt;
  if (driving()) {
    EntityView v;
    v.id = riding_view->boat;
    v.kind = riding_view->kind;
    v.position = onHorse() ? my_horse.position : my_boat.position;
    v.yaw = onHorse() ? my_horse.yaw : my_boat.yaw;
    return v;
  }
  float alpha = static_cast<float>((now - last_snapshot_time) / Game::kTickSeconds);
  for (const EntityView &v : entity_interp.views(alpha))
    if (v.id == riding_view->boat) return v;
  // Not in a snapshot yet (just got in): where the Game said it was.
  EntityView v;
  v.id = riding_view->boat;
  v.kind = riding_view->kind;
  v.position = riding_view->position;
  v.yaw = riding_view->yaw;
  return v;
}

// ─── Render ────────────────────────────────────────────────────────────

void Engine::render() {
  std::optional<FrameProfile::Scoped> scene(std::in_place, frame_profile, FrameProfile::Scene);
  gpu_timer.begin(kGpuScene);
  glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

  // Render scene
  const Camera &camera = player->getCamera();
  shown_view = shownCameraView(camera_view, inBed(), vitals_view.dead);
  const glm::vec3 view_pos = cameraViewPosition(
      camera.position, camera.front, shown_view,
      [this](glm::vec3 origin, glm::vec3 direction, float max_distance) -> std::optional<float> {
        RaycastResult ray = world().raycast(origin, direction, max_distance);
        if (!ray.hit) return std::nullopt;
        return ray.distance;
      });
  // A blast close by shakes the view (only the view: aim stays put).
  glm::mat4 view = cameraViewMatrix(view_pos + blast_effects.shakeOffset(), camera.front, camera.up,
                                    shown_view);
  glm::mat4 proj = glm::perspective(
      glm::radians(g_settings.fov),                  // field of view from settings
      (float)win_width / (float)win_height,           // aspect ratio
      0.01f,                                          // near plane (small = less wall clipping in tight spaces)
      1000.0f                                         // far plane
  );

  // Entities are drawn between the last two snapshots (one tick behind).
  double now = glfwGetTime();
  float alpha = static_cast<float>((now - last_snapshot_time) / Game::kTickSeconds);
  entity_views = entity_interp.views(alpha);
  player_views = entity_interp.players(alpha);
  // Our own boat is drawn where we steered it, not where the Game last had it.
  if (driving())
    for (EntityView &v : entity_views)
      if (v.id == riding_view->boat) {
        v.position = onHorse() ? my_horse.position : my_boat.position;
        v.yaw = onHorse() ? my_horse.yaw : my_boat.yaw;
        if (onHorse()) v.moving = std::abs(my_horse.speed) > 0.5f; // legs going
      }
  placeRiders(player_views, entity_views);
  // From outside we're in the picture too, unless a wall has pushed the camera
  // into our own head.
  std::vector<PlayerView> drawn_players = player_views;
  if (shown_view != CameraView::First && glm::distance(view_pos, camera.position) > 1.0f) {
    PlayerView me;
    me.id = player_id;
    me.name = g_settings.player_name;
    me.look = g_settings.player_look;
    me.armor = wornBy(inventory_screen.armor());
    me.position = player->getPosition();
    me.yaw = camera.yaw;
    me.pitch = camera.pitch;
    if (shot) { // a screenshot run poses the figure
      me.yaw += shot->plan.spin;
      me.pitch = shot->plan.pitch;
    }
    const ItemStack &in_hand = inventory_view[player->getSelectedHotbarSlot()];
    me.held = in_hand.empty() ? ItemId::NONE : in_hand.id;
    me.held_enchant = in_hand.enchant;
    me.swings = viewmodel.swingCount();
    me.draw = bow_since ? drawByte(bowDraw()) : uint8_t(0);
    if (shot && shot->plan.draw > 0.0f) me.draw = drawByte(shot->plan.draw);
    me.crouch = player->isCrouching() || (shot && shot->plan.crouch);
    const glm::vec3 velocity = player->getVelocity();
    me.moving = glm::length(glm::vec2(velocity.x, velocity.z)) > 0.5f;
    if (riding_view) {
      me.riding = riding_view->boat;
      me.seat = riding_view->seat;
    }
    drawn_players.push_back(me);
    placeRiders(drawn_players, entity_views);
  }
  // The rod's tip, just below and right of the view, starts our own line.
  const Camera &eye = player->getCamera();
  glm::vec3 hand = eye.position + eye.front * 0.6f + eye.right * 0.3f - eye.up * 0.25f;

  // Entities go in before the water, so fish swim under it rather than
  // showing on top.
  world().render(view, proj, session->clock().fractionOfDay(), win_width, win_height,
                 shown_view == CameraView::First ? player->getPosition() : view_pos,
                 player->viewUnderwater(), [&] {
                   entity_renderer.draw(entity_views, drawn_players, world(), view, proj,
                                        view_pos, player->viewUnderwater(),
                                        session->clock().fractionOfDay(), now, player_id, hand);
                   entity_renderer.drawPuff(blast_effects.cubes(), world(), view, proj, view_pos,
                                            player->viewUnderwater(),
                                            session->clock().fractionOfDay());
                   entity_renderer.drawPuff(lava_embers.cubes(), world(), view, proj, view_pos,
                                            player->viewUnderwater(),
                                            session->clock().fractionOfDay());
                 });

  // Frame the block under the crosshair, while there's a crosshair to aim,
  // unless a creature or a boat is in front of it.
  if (!player->isInventoryOpen() && !vitals_view.dead) {
    float reach = kPlayerReach;
    for (const EntityView &v : entity_views) {
      if (v.kind == EntityKind::DroppedItem || v.kind == EntityKind::Bobber) continue;
      const EntityTypeDef &def = entityType(v.kind);
      const float grown = v.elite ? kEliteSize : 1.0f;
      const glm::vec3 half(def.half_width * grown, 0.0f, def.half_width * grown);
      if (auto t = rayAabb(eye.position, eye.front, v.position - half,
                           v.position + half + glm::vec3(0.0f, def.height * grown, 0.0f)))
        reach = std::min(reach, *t);
    }
    if (auto aimed = BlockOutline::target(world(), eye.position, eye.front, reach))
      block_outline.draw(*aimed, BlockOutline::boxes(world(), *aimed), view, proj);
  }

  // The item in your hand, over everything the world drew: its own near plane
  // and a cleared depth buffer keep it out of the walls.
  if (shown_view == CameraView::First && g_settings.show_held_item && !vitals_view.dead &&
      !inBed()) {
    const glm::mat4 hand_proj = glm::perspective(
        glm::radians(g_settings.fov), (float)win_width / (float)win_height, 0.05f, 10.0f);
    const ItemStack &in_hand_now = inventory_view[player->getSelectedHotbarSlot()];
    entity_renderer.drawViewmodel(viewmodel.shown(), viewmodel.hand(), view, hand_proj, world(),
                                  player->getPosition() + glm::vec3(0.0f, 0.6f, 0.0f), view_pos,
                                  player->viewUnderwater(), session->clock().fractionOfDay(),
                                  resolveLook(g_settings.player_look, g_settings.player_name),
                                  wornBy(inventory_screen.armor()),
                                  shot && shot->plan.draw > 0.0f ? shot->plan.draw : bowDraw(),
                                  in_hand_now.id == viewmodel.shown() ? in_hand_now.enchant
                                                                      : Enchant::None,
                                  glfwGetTime());
  }

  gpu_timer.end(kGpuScene);
  scene.reset();
  FrameProfile::Scoped hud_time(frame_profile, FrameProfile::Hud);

  // ImGui frame must always be opened here so both renderCrosshair() and
  // debug() can safely submit widgets regardless of game state.
  ImGui_ImplOpenGL3_NewFrame();
  ImGui_ImplGlfw_NewFrame();
  ImGui::NewFrame();

  renderCrosshair();
  renderNameTags(proj * view);
  renderCreatureTag(proj * view);
  renderLightning(proj * view);
  renderCombatText(proj * view);

  const ImGuiIO &io = ImGui::GetIO();
  HudLayout layout(io.DisplaySize.x, io.DisplaySize.y);
  if (feats_open) {
    const FeatsAction did = drawFeats(levelFor(xp_view.xp()), feats_view);
    if (did.chosen) connection().send(ChooseFeat{static_cast<uint8_t>(*did.chosen)});
    if (did.close) setInventoryOpen(false);
  } else if (talking) {
    // They may wander out of reach, or be gone altogether.
    const EntityView *them = nullptr;
    for (const EntityView &v : entity_views)
      if (v.id == talking->id && v.kind == EntityKind::Villager) them = &v;
    if (!them || glm::distance(them->position, player->getPosition()) > kPlayerReach + 2.0f) {
      setInventoryOpen(false);
    } else {
      const Talk talk{session ? static_cast<float>(session->clock().time_of_day) : 12 * 3600.0f,
                      rulesFor(game_mode).xp ? levelFor(xp_view.xp()) : -1, talking->turn};
      // They stand only so long: remind them while we're here.
      if (glfwGetTime() - talking->held_at > 4.0) {
        connection().send(InteractEntity{talking->id});
        talking->held_at = glfwGetTime();
      }
      Inventory mine;
      for (int i = 0; i < kInventorySlots; ++i) mine.set(i, inventory_view[i]);
      const ShopView shop{static_cast<TalkPage>(talking->page), rulesFor(game_mode).money, coins, &mine, &hud};
      const TalkAction did = drawTalk(talking->variant, talk, shop);
      if (did.more) ++talking->turn;
      if (did.turn_to) talking->page = static_cast<uint8_t>(*did.turn_to);
      if (did.swap) connection().send(Barter{talking->id, *did.swap});
      if (did.deal)
        connection().send(Trade{talking->id, did.deal->offer, did.deal->buying});
      if (did.close) setInventoryOpen(false);
    }
  } else if (journal_open) {
    if (journal_book.draw(hud, known_items, journal))
      setInventoryOpen(false);
  } else if (player->isInventoryOpen()) {
    hud.drawInventoryScreen(layout, inventory_view, inventory_screen,
                            {io.MousePos.x, io.MousePos.y});
    if (rulesFor(game_mode).palette)
      renderPalette(layout);
    if (container_view && container_view->kind == ContainerKind::Chest) {
      hud.drawChest(layout, *container_view, inventory_screen, {io.MousePos.x, io.MousePos.y});
    } else if (container_view) {
      hud.drawFurnace(layout, *container_view, inventory_screen, {io.MousePos.x, io.MousePos.y});
    } else if (enchanting) {
      if (!Game::enchantingTableWithinReach(world(), player->getEyePosition()))
        enchanting = false; // walked away, or it's gone: back to crafting
      const std::vector<EnchantRow> rows = enchantRowsNow();
      const int most = std::max(0, static_cast<int>(rows.size()) - layout.enchantVisibleRows());
      enchant_scroll = std::clamp(enchant_scroll, 0, most);
      hud.drawEnchanting(layout, rows, enchant_scroll, enchantItem(), inventoryNow(),
                         game_mode == GameMode::Creative, {io.MousePos.x, io.MousePos.y});
    } else {
      std::vector<CraftRow> rows = craftingRowsNow();
      int most = std::max(0, static_cast<int>(rows.size()) - layout.craftingVisibleRows());
      crafting_scroll = std::clamp(crafting_scroll, 0, most);
      Inventory inv;
      for (int i = 0; i < kInventorySlots; ++i) inv.set(i, inventory_view[i]);
      hud.drawCrafting(layout, rows, crafting_scroll, inv, {io.MousePos.x, io.MousePos.y});
    }
  } else {
    hud.drawHotbar(layout, inventory_view, player->getSelectedHotbarSlot(),
                   glfwGetTime());
    if (rulesFor(game_mode).damage) { // creative: nothing hurts or runs down
      hud.drawVitals(layout, vitals_view, glfwGetTime());
      hud.drawArmor(layout, inventory_screen.armor());
      if (rulesFor(game_mode).xp) xp_view.draw(layout, glfwGetTime());
    }
    if (rulesFor(game_mode).money) {
      const bool fresh = glfwGetTime() - coins_gained_at < kCoinPopSeconds;
      hud.drawCoins(layout, coins, fresh ? coins_gained : 0);
    }
    if (g_settings.show_minimap && !vitals_view.dead)
      hud.drawMinimap(layout, minimap, player->getPosition(), player->getCamera().yaw,
                      waypoints ? &*waypoints : nullptr, mapPlayers(map_players, player_views));
    if (chat_open) {
      ChatPanelResult said = drawChatPanel(layout.chatPanel(), chat_log, chat_buf, chat_opening);
      chat_opening = false;
      if (said.sent) connection().send(Chat{*said.sent});
      if (said.close) setChatOpen(false);
    } else {
      drawChatLines(layout.chatArea(), chat_log, glfwGetTime());
    }
  }
  if (player->eyesInLava() && shown_view == CameraView::First) hud.drawInLava();
  hud.drawNotice(layout, glfwGetTime());
  if (!player->isInventoryOpen() && myBobber() && myBobber()->biting)
    hud.drawBitePrompt(layout, glfwGetTime());
  if (mining && !player->isInventoryOpen()) hud.drawMiningRing(mining->progress);
  if (inBed())
    hud.drawSleep(static_cast<float>((glfwGetTime() - sleep_since) / (Game::kSleepMs / 1000.0)),
                  sleep_view->sleepers, sleep_view->living);
  if (vitals_view.dead) hud.drawDeathScreen();
  PauseMenu::Action action = pause.draw(session->mode() == Session::Mode::Single,
                                        session->isGuest(), glfwGetTime());
  if (g_settings.player_look != sent_look) { // changed on the Character page
    sent_look = g_settings.player_look;
    connection().send(SetLook{sent_look});
  }

  debug();
  pauseAction(action); // after the frame: it may end the game
}

void Engine::renderPalette(const HudLayout &layout) {
  const ImGuiIO &io = ImGui::GetIO();
  const std::vector<ItemId> items = paletteMatches(palette_search);
  const int count = static_cast<int>(items.size());
  palette_dragging &= glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
  if (palette_dragging) palette_scroll = layout.paletteScrollAt(io.MousePos.y, count);
  palette_scroll = std::clamp(palette_scroll, 0, layout.paletteMaxScroll(count));
  if (hud.drawPalette(layout, items, palette_scroll, palette_search, {io.MousePos.x, io.MousePos.y}))
    palette_scroll = 0; // a new search starts from the top
}

void Engine::pauseAction(PauseMenu::Action action) {
  switch (action) {
    case PauseMenu::Action::None: break;
    case PauseMenu::Action::Save:
      connection().send(Save{});
      session->frame(0.0f, glfwGetTime()); // a paused game still takes the save
      pause.saved(glfwGetTime());
      break;
    case PauseMenu::Action::ReturnToTitle: endSession(); break;
    case PauseMenu::Action::Exit:
      endSession();
      glfwSetWindowShouldClose(window, true);
      break;
  }
}

int Engine::ownLevel() const {
  return rulesFor(game_mode).xp ? levelFor(xp_view.xp()) : -1;
}

void Engine::applyLevelSpeeds() {
  const int level = ownLevel();
  player->setJumpScale(level >= 0 && hasFeat(feats_view, level, Feat::SpringStep) ? kSpringJump
                                                                               : 1.0f);
  const bool speedy = inventory_screen.armor()[static_cast<size_t>(ArmorPiece::Leggings)].enchant ==
                      Enchant::Speedy;
  const float legs = speedy ? kSpeedyPercent / 100.0f : 1.0f;
  if (level < 0) return player->setSpeedScale(legs, 1.0f);
  player->setSpeedScale(legs * walkPercent(level) / 100.0f, swimPercent(level) / 100.0f);
}

// ─── Creature tag ──────────────────────────────────────────────────────
// Aim at a creature to size it up before going near: its name, level and
// health, coloured by how dangerous it is to you.

void Engine::renderCreatureTag(const glm::mat4 &view_projection) {
  constexpr float kSizeUpRange = 24.0f;
  const int level = ownLevel();
  if (vitals_view.dead || player->isInventoryOpen()) return;

  const Camera &cam = player->getCamera();
  const RaycastResult ray = world().raycast(cam.position, cam.front, kSizeUpRange);
  float nearest = ray.hit ? ray.distance : kSizeUpRange;
  const EntityView *aimed = nullptr;
  for (const EntityView &v : entity_views) {
    // Only what can be hurt, and not pets: they have a collar and no level.
    if (v.max_health == 0 || v.collar != 0 || v.kind == EntityKind::Boat) continue;
    const EntityTypeDef &def = entityType(v.kind);
    const float grown = v.elite ? kEliteSize : 1.0f;
    const glm::vec3 half(def.half_width * grown, 0.0f, def.half_width * grown);
    auto t = rayAabb(cam.position, cam.front, v.position - half,
                     v.position + half + glm::vec3(0.0f, def.height * grown, 0.0f));
    if (t && *t <= nearest) {
      nearest = *t;
      aimed = &v;
    }
  }

  // Elites stand out: theirs shows whenever they're in sight and close by.
  for (const EntityView &v : entity_views) {
    if (!v.elite || &v == aimed) continue;
    const glm::vec3 middle =
        v.position + glm::vec3(0.0f, entityType(v.kind).height * kEliteSize * 0.5f, 0.0f);
    const float away = glm::distance(middle, cam.position);
    if (away > kSizeUpRange || away < 0.1f) continue;
    if (world().raycast(cam.position, (middle - cam.position) / away, away).hit) continue;
    drawCreatureTag(view_projection, v, level);
  }
  if (aimed) drawCreatureTag(view_projection, *aimed, level);
}

void Engine::drawCreatureTag(const glm::mat4 &view_projection, const EntityView &creature,
                             int level) {
  const EntityView *aimed = &creature;
  const EntityTypeDef &def = entityType(aimed->kind);
  auto at = projectToScreen(aimed->position + glm::vec3(0.0f, def.height * (aimed->elite ? kEliteSize : 1.0f) + 0.35f,
                                                         0.0f),
                            view_projection, static_cast<float>(win_width),
                            static_cast<float>(win_height));
  if (!at) return;

  ImU32 colour = IM_COL32(255, 255, 255, 255);
  // Where levels don't count (creative) it's plain white.
  const Threat threat = level < 0 ? Threat::Fair : threatOf(aimed->level, level);
  if (level >= 0) switch (threat) {
  case Threat::Trivial: colour = IM_COL32(160, 160, 160, 255); break;
  case Threat::Easy: colour = IM_COL32(100, 225, 100, 255); break;
  case Threat::Fair: colour = IM_COL32(255, 230, 80, 255); break;
  case Threat::Hard: colour = IM_COL32(255, 150, 40, 255); break;
  case Threat::Deadly:
  case Threat::Skull: colour = IM_COL32(255, 70, 70, 255); break;
  }

  ImDrawList *draw = ImGui::GetBackgroundDrawList();
  ImFont *font = ImGui::GetFont();
  const float size = std::round(ImGui::GetFontSize() * 1.15f);
  auto text = [&](float s, ImVec2 pos, ImU32 col, const std::string &str) {
    draw->AddText(font, s, ImVec2(pos.x + 1, pos.y + 1), IM_COL32(0, 0, 0, 220), str.c_str());
    draw->AddText(font, s, pos, col, str.c_str());
  };
  const std::string name =
      (aimed->elite ? std::string(eliteName(aimed->id)) + " (elite " + std::string(def.name) + ")"
                    : std::string(def.name)) +
      "  Lv " + std::to_string(aimed->level);
  const ImVec2 ext = font->CalcTextSizeA(size, FLT_MAX, 0.0f, name.c_str());
  const float bar_w = std::max(ext.x, size * 7.0f), bar_h = std::round(size * 0.8f);
  const float x = std::round(at->x - bar_w * 0.5f), y = std::round(at->y - bar_h);
  const ImVec2 name_at(std::round(at->x - ext.x * 0.5f), y - ext.y - 2.0f);
  text(size, name_at, colour, name);

  // A skull beside anything far out of your league.
  if (threat == Threat::Skull) {
    static constexpr const char *kSkull[] = {".#####.", "#######", "#..#..#", "#..#..#",
                                             "###.###", ".#####.", ".#.#.#."};
    const float px = std::max(1.0f, std::round(ext.y / 7.0f));
    const float sx = name_at.x - px * 9.0f;
    draw->AddRectFilled(ImVec2(sx - px, name_at.y - px), ImVec2(sx + px * 8, name_at.y + px * 8),
                        IM_COL32(0, 0, 0, 170));
    for (int r = 0; r < 7; ++r)
      for (int c = 0; c < 7; ++c)
        if (kSkull[r][c] == '#')
          draw->AddRectFilled(ImVec2(sx + c * px, name_at.y + r * px),
                              ImVec2(sx + (c + 1) * px, name_at.y + (r + 1) * px), colour);
  }

  // Health, in the style of the HUD's bars.
  draw->AddRectFilled(ImVec2(x - 1, y - 1), ImVec2(x + bar_w + 1, y + bar_h + 1),
                      IM_COL32(0, 0, 0, 200));
  draw->AddRectFilled(ImVec2(x, y), ImVec2(x + bar_w, y + bar_h), IM_COL32(60, 60, 60, 230));
  const float left =
      std::clamp(aimed->health / static_cast<float>(aimed->max_health), 0.0f, 1.0f);
  draw->AddRectFilled(ImVec2(x, y), ImVec2(x + std::round(bar_w * left), y + bar_h),
                      IM_COL32(205, 35, 45, 255));
  const std::string hp =
      std::to_string(aimed->health) + "/" + std::to_string(aimed->max_health);
  const float small = std::round(bar_h * 1.05f);
  const ImVec2 hp_ext = font->CalcTextSizeA(small, FLT_MAX, 0.0f, hp.c_str());
  text(small, ImVec2(std::round(at->x - hp_ext.x * 0.5f), y + (bar_h - small) * 0.5f),
       IM_COL32(255, 255, 255, 255), hp);
}

// ─── Name tags ─────────────────────────────────────────────────────────
// Each other player's name floats above their head, readable from any side.

void Engine::renderNameTags(const glm::mat4 &view_projection) {
  constexpr float kTagRange = 48.0f;
  ImDrawList *draw = ImGui::GetBackgroundDrawList();
  for (const PlayerView &p : player_views) {
    float height = p.riding ? kSeatedHeight : kPlayerHeight;
    glm::vec3 above = p.position + glm::vec3(0.0f, height + 0.35f, 0.0f);
    if (glm::distance(above, player->getCamera().position) > kTagRange) continue;
    auto at = projectToScreen(above, view_projection, static_cast<float>(win_width),
                              static_cast<float>(win_height));
    if (!at) continue;
    const std::string tag = rulesFor(game_mode).xp
                                ? p.name + "  Lv " + std::to_string(p.level) + "  " +
                                      std::string(levelTitle(p.level))
                                : p.name;
    ImVec2 size = ImGui::CalcTextSize(tag.c_str());
    ImVec2 lo(at->x - size.x * 0.5f - 4.0f, at->y - size.y - 2.0f);
    ImVec2 hi(at->x + size.x * 0.5f + 4.0f, at->y + 2.0f);
    draw->AddRectFilled(lo, hi, IM_COL32(0, 0, 0, 120), 3.0f);
    const glm::vec3 c = resolveLook(p.look, p.name).shirt;
    draw->AddText(ImVec2(lo.x + 4.0f, lo.y + 2.0f),
                  rulesFor(game_mode).xp && p.level >= kMaxLevel
                      ? IM_COL32(255, 205, 60, 255) // a golden name at the top
                      : IM_COL32(255, 255, 255, 255),
                  tag.c_str());
    // A small stripe in their colour, to match the shirt.
    draw->AddRectFilled(ImVec2(lo.x, hi.y - 2.0f), ImVec2(hi.x, hi.y),
                        IM_COL32(c.r * 255, c.g * 255, c.b * 255, 255));
  }
}

// ─── Combat text ───────────────────────────────────────────────────────
// A fight's words float up and fade: over a creature where it was hit, or,
// for a blow at you, just under the crosshair.

void Engine::renderLightning(const glm::mat4 &view_projection) {
  constexpr double kShown = 0.35;
  constexpr int kBends = 7;
  const double now = glfwGetTime();
  std::erase_if(bolts, [&](const Bolt &b) { return now - b.since >= kShown; });
  if (paused()) return;
  ImDrawList *draw = ImGui::GetBackgroundDrawList();
  for (const Bolt &b : bolts) {
    const float age = static_cast<float>((now - b.since) / kShown);
    const int alpha = static_cast<int>(255 * (1.0f - age * age));
    // A new jagged path every twentieth of a second, the ends held still.
    uint32_t seed = static_cast<uint32_t>(b.since * 1000.0) + static_cast<uint32_t>((now - b.since) * 20.0) * 7919u;
    auto jitter = [&] {
      seed = seed * 1664525u + 1013904223u;
      return static_cast<float>(seed >> 16) / 65535.0f - 0.5f;
    };
    std::array<ImVec2, kBends + 1> path;
    bool seen = true;
    for (int i = 0; i <= kBends && seen; ++i) {
      const float along = static_cast<float>(i) / kBends;
      glm::vec3 at = glm::mix(b.bolt.from, b.bolt.to, along);
      if (i > 0 && i < kBends) at += glm::vec3(jitter(), jitter(), jitter()) * 0.8f;
      const auto p = projectToScreen(at, view_projection, static_cast<float>(win_width),
                                     static_cast<float>(win_height));
      seen = p.has_value();
      if (seen) path[i] = ImVec2(p->x, p->y);
    }
    if (!seen) continue; // partly behind the eye
    const float wide = std::max(2.0f, win_height / 300.0f);
    draw->AddPolyline(path.data(), kBends + 1, IM_COL32(255, 225, 70, alpha / 3), 0, wide * 4.0f);
    draw->AddPolyline(path.data(), kBends + 1, IM_COL32(255, 240, 120, alpha), 0, wide * 1.8f);
    draw->AddPolyline(path.data(), kBends + 1, IM_COL32(255, 255, 240, alpha), 0, wide * 0.8f);
  }
}

void Engine::renderCombatText(const glm::mat4 &view_projection) {
  const double now = glfwGetTime();
  combat_text.prune(now);
  if (combat_text.words().empty() || paused()) return;
  ImDrawList *draw = ImGui::GetBackgroundDrawList();
  ImFont *font = ImGui::GetFont();
  const float size = std::round(ImGui::GetFontSize() * 1.4f);
  for (const FloatingWord &w : combat_text.words()) {
    const float age = CombatTextView::age(w, now);
    ImVec2 at;
    if (w.mine) {
      at = ImVec2(win_width * 0.5f, win_height * 0.5f + size * 2.5f - age * size * 1.5f);
    } else {
      auto p = projectToScreen(w.position + glm::vec3(0.0f, CombatTextView::kRise * age, 0.0f),
                               view_projection, static_cast<float>(win_width),
                               static_cast<float>(win_height));
      if (!p) continue;
      at = ImVec2(p->x, p->y - size);
    }
    const std::string_view label = combatLabel(w.word);
    const ImVec2 ext = font->CalcTextSizeA(size, FLT_MAX, 0.0f, label.data(),
                                           label.data() + label.size());
    const ImVec2 pos(std::round(at.x - ext.x * 0.5f), std::round(at.y));
    const int alpha = static_cast<int>(255 * (1.0f - age * age));
    const uint32_t rgb = combatColour(w.word);
    draw->AddText(font, size, ImVec2(pos.x + 2, pos.y + 2), IM_COL32(0, 0, 0, alpha * 200 / 255),
                  label.data(), label.data() + label.size());
    draw->AddText(font, size, pos,
                  IM_COL32((rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff, alpha),
                  label.data(), label.data() + label.size());
  }
}

// ─── Crosshair ─────────────────────────────────────────────────────────

void Engine::renderCrosshair() {
  // Dark overlay when the camera eye is inside a solid block (e.g. clipping
  // into a wall), not just its cell (the open half of a slab). Behind the HUD
  // and menus, so the pause menu stays readable.
  {
    glm::vec3 eyePos = player->getEyePosition();
    BlockType eyeBlock = world().getBlockAt(eyePos);
    if (insideBlock(eyeBlock, eyePos - glm::floor(eyePos))) {
      ImDrawList* overlay = ImGui::GetBackgroundDrawList();
      overlay->AddRectFilled(ImVec2(0, 0), ImVec2((float)win_width, (float)win_height),
                             IM_COL32(0, 0, 0, 200));
    }
  }

  // No crosshair over the inventory screen, chat or the pause menu.
  if (player->isInventoryOpen() || chat_open || paused()) return;
  // Nor when looking back at yourself, where it wouldn't mean anything.
  if (shown_view == CameraView::Front) return;

  // Draw crosshair at screen center using ImGui overlay
  ImDrawList* draw = ImGui::GetForegroundDrawList();
  float cx = win_width * 0.5f;
  float cy = win_height * 0.5f;
  float size = 10.0f;
  float thickness = 2.0f;
  ImU32 color = IM_COL32(255, 255, 255, 200);

  draw->AddLine(ImVec2(cx - size, cy), ImVec2(cx + size, cy), color, thickness);
  draw->AddLine(ImVec2(cx, cy - size), ImVec2(cx, cy + size), color, thickness);
  if (bow_since) hud.drawMiningRing(bowDraw());
}

// ─── Debug / Settings Panel ────────────────────────────────────────────

void Engine::debug() {
  if (g_settings.show_debug) {
    ImGuiIO& io  = ImGui::GetIO();

    ImGui::SetNextWindowSize(ImVec2(360, 0), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
    ImGui::Begin("Grumblegrove###Voxel Engine", nullptr,
                 ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize);

    if (ImGui::BeginTabBar("##tabs")) {

      // ── Debug tab ────────────────────────────────────────────────────
      if (ImGui::BeginTabItem("Debug")) {

        // Performance
        if (ImGui::CollapsingHeader("Performance", ImGuiTreeNodeFlags_DefaultOpen)) {
          static float fps_history[90] = {};
          static int   fps_idx = 0;
          fps_history[fps_idx % 90] = io.Framerate;
          ++fps_idx;
          char fps_overlay[32];
          std::snprintf(fps_overlay, sizeof(fps_overlay), "%.1f FPS", io.Framerate);
          ImGui::PushItemWidth(-1);
          ImGui::PlotLines("##fps", fps_history, 90, fps_idx % 90,
                           fps_overlay, 0.0f, 300.0f, ImVec2(0, 50));
          ImGui::PopItemWidth();
          ImGui::Text("Frame time : %.3f ms", 1000.0f / io.Framerate);
          ImGui::Text("Memory     : %zu MB",  getMemoryUsage());
          ImGui::Text("Chunks     : %zu",     world().getChunkCount());
          const RenderStats &rs = world().getRenderStats();
          ImGui::Text("Drawn      : %d (main)", rs.chunks_drawn);
          ImGui::Text("Shadow     : %d / %d",  rs.shadow_chunks_drawn,
                      rs.shadow_chunks_total);
          ImGui::Text("Game time  : %02d:%02d", session->clock().hour(), session->clock().minute());

          // Where the frame goes: each stage's average over the last
          // FrameProfile::kWindow frames, and its worst frame among them.
          if (ImGui::BeginTable("##stages", 3, ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("Stage");
            ImGui::TableSetupColumn("avg ms");
            ImGui::TableSetupColumn("worst");
            ImGui::TableHeadersRow();
            for (int s = 0; s < FrameProfile::kStages; ++s) {
              auto stage = static_cast<FrameProfile::Stage>(s);
              ImGui::TableNextRow();
              ImGui::TableNextColumn();
              ImGui::TextUnformatted(FrameProfile::name(stage));
              ImGui::TableNextColumn();
              ImGui::Text("%6.2f", frame_profile.average(stage));
              ImGui::TableNextColumn();
              ImGui::Text("%6.2f", frame_profile.worst(stage));
            }
            ImGui::EndTable();
          }
        }

        // Player
        if (ImGui::CollapsingHeader("Player", ImGuiTreeNodeFlags_DefaultOpen)) {
          glm::vec3 pos = player->getPosition();
          glm::vec3 vel = player->getVelocity();
          ImGui::Text("Pos  (%.1f, %.1f, %.1f)", pos.x, pos.y, pos.z);
          ImGui::Text("Vel  (%.1f, %.1f, %.1f)", vel.x, vel.y, vel.z);

          // Compact flag row
          auto flag = [](const char* label, bool v) {
            ImGui::TextDisabled("%s", label);
            ImGui::SameLine();
            ImGui::TextColored(v ? ImVec4(0.4f,1.f,0.4f,1.f)
                                 : ImVec4(0.5f,0.5f,0.5f,1.f),
                               v ? "yes" : "no");
          };
          flag("Ground",    player->isOnGround());   ImGui::SameLine(0, 12);
          flag("Water",     player->isUnderwater());
          flag("Sprint",    player->isSprinting());  ImGui::SameLine(0, 12);
          flag("Crouch",    player->isCrouching());
          const ItemStack &held = inventory_view[player->getSelectedHotbarSlot()];
          std::string_view held_name = held.empty() ? "empty" : itemDef(held.id).name;
          ImGui::Text("Hotbar slot : %d [%.*s x%d]",
                      (player->getSelectedHotbarSlot() + 1) % kHotbarSlots,
                      static_cast<int>(held_name.size()), held_name.data(),
                      held.count);
          if (!last_rejection.empty())
            ImGui::Text("Rejected   : %s", last_rejection.c_str());
        }

        debugMultiplayer();
        debugInventory();

        // Cheats are the host's: a guest's Game would refuse them anyway.
        bool cheats = !session->isGuest();
        if (ImGui::CollapsingHeader("Entities")) {
          ImGui::Text("Visible    : %zu", entity_views.size());
        }
        if (cheats && ImGui::CollapsingHeader("Spawn and difficulty")) {
          if (ImGui::Button("Spawn test creature"))
            connection().send(SpawnDebugEntity{EntityKind::TestCreature});
          // Surface enemies vanish in daylight: set the time to night first.
          for (EntityKind k : kEnemyKinds) {
            ImGui::SameLine();
            std::string label = std::string(entityType(k).name);
            if (ImGui::Button(label.c_str())) connection().send(SpawnDebugEntity{k});
          }
          // Fish spawn in front of you; stand in water first or they flop.
          for (EntityKind k : kFishKinds) {
            if (k != kFishKinds[0]) ImGui::SameLine();
            std::string label = std::string(entityType(k).name);
            if (ImGui::Button(label.c_str())) connection().send(SpawnDebugEntity{k});
          }
          // Strays, ready to tame.
          for (EntityKind k : kPetKinds) {
            if (k != kPetKinds[0]) ImGui::SameLine();
            std::string label = "Stray " + std::string(entityType(k).name);
            if (ImGui::Button(label.c_str())) connection().send(SpawnDebugEntity{k});
          }
          // Read by the Game every tick; "Save settings" writes it out.
          int difficulty = static_cast<int>(g_settings.difficulty);
          const char *kDifficulties[] = {"Peaceful", "Easy", "Normal"};
          ImGui::PushItemWidth(180);
          if (ImGui::Combo("Difficulty", &difficulty, kDifficulties, 3))
            g_settings.difficulty = static_cast<Difficulty>(difficulty);
          ImGui::PopItemWidth();
        }

        // World / Raycast
        if (ImGui::CollapsingHeader("World")) {
          const Camera&   cam = player->getCamera();
          RaycastResult   ray = world().raycast(cam.position, cam.front, kPlayerReach);
          if (ray.hit) {
            ImGui::Text("Block  (%d, %d, %d)",
                        ray.block_pos.x, ray.block_pos.y, ray.block_pos.z);
            ImGui::Text("Normal (%d, %d, %d)",
                        ray.normal.x, ray.normal.y, ray.normal.z);
            ImGui::Text("Dist   %.2f", ray.distance);
            // Light at the empty cell in front of the hit face (where a torch
            // would sit) — handy for verifying block-light propagation.
            glm::ivec3 lit = ray.block_pos + ray.normal;
            ImGui::Text("Sky %2u   Block %2u",
                        world().getSkyLightAt(lit), world().getBlockLightAt(lit));
          } else {
            ImGui::TextDisabled("Not looking at a block");
          }
        }

        ImGui::EndTabItem();
      }

      // ── Settings tab ─────────────────────────────────────────────────
      if (ImGui::BeginTabItem("Settings")) {

        // Controls
        if (ImGui::CollapsingHeader("Controls", ImGuiTreeNodeFlags_DefaultOpen)) {
          ImGui::BeginDisabled(!player->isFlyAllowed());
          ImGui::Checkbox("Fly mode (creative)", player->getFlyModePtr());
          ImGui::EndDisabled();
          ImGui::PushItemWidth(180);
          ImGui::SliderFloat("Sensitivity", &g_settings.mouse_sensitivity,
                             0.01f, 0.30f, "%.3f");
          ImGui::SliderFloat("FOV",         &g_settings.fov,
                             30.0f, 110.0f, "%.0f deg");
          ImGui::PopItemWidth();
        }

        // Rendering
        if (ImGui::CollapsingHeader("Rendering", ImGuiTreeNodeFlags_DefaultOpen)) {
          ImGui::Checkbox("VSync",      &g_settings.vsync);
          ImGui::SameLine();
          ImGui::Checkbox("Wireframe",  &g_settings.wireframe);
          ImGui::SameLine();
          ImGui::Checkbox("Fullscreen", &g_settings.fullscreen);

          ImGui::PushItemWidth(180);
          ImGui::SliderFloat("Fog start", &g_settings.fog_start,  0.f, 300.f, "%.0f");
          ImGui::SliderFloat("Fog end",   &g_settings.fog_end,    0.f, 400.f, "%.0f");
          ImGui::PopItemWidth();
        }

        // Atmosphere
        if (ImGui::CollapsingHeader("Atmosphere", ImGuiTreeNodeFlags_DefaultOpen)) {
          // Time of day in hours (0–24); changes go to the Game as a command.
          // The clock is the host's, so guests only see it.
          bool host_clock = !session->isGuest();
          float tod_hours = session->clock().time_of_day / 3600.0f;
          ImGui::PushItemWidth(180);
          ImGui::BeginDisabled(!host_clock);
          if (ImGui::SliderFloat("Time of day", &tod_hours, 0.0f, 24.0f, "%.1f h"))
            connection().send(SetTimeOfDay{tod_hours * 3600.0f});

          ImGui::SliderFloat("Time scale",       &g_settings.time_scale,
                             0.0f, 720.0f, "%.0f");
          ImGui::EndDisabled();
          ImGui::SliderFloat("Water fog",        &g_settings.water_fog_density,
                             0.0f, 0.20f,  "%.3f");
          ImGui::PopItemWidth();

          ImGui::BeginDisabled(!host_clock);
          if (ImGui::Button("Freeze time"))  g_settings.time_scale = 0.0f;
          ImGui::SameLine();
          if (ImGui::Button("Normal speed")) g_settings.time_scale = 72.0f;
          ImGui::SameLine();
          if (ImGui::Button("Fast (10x)"))   g_settings.time_scale = 720.0f;
          ImGui::EndDisabled();
        }

        // Shadows
        if (ImGui::CollapsingHeader("Shadows", ImGuiTreeNodeFlags_DefaultOpen)) {
          ImGui::Checkbox("Enabled##shadows", &g_settings.shadows_enabled);
          ImGui::PushItemWidth(180);
          ImGui::SliderFloat("Distance", &g_settings.shadow_distance,
                             40.0f, 256.0f, "%.0f");

          static const char *kSizeLabels[] = {"1024", "2048", "4096"};
          static const int   kSizeVals[]   = {1024, 2048, 4096};
          int sizeIdx = g_settings.shadow_map_size == 1024 ? 0
                      : g_settings.shadow_map_size == 4096 ? 2 : 1;
          if (ImGui::Combo("Map size", &sizeIdx, kSizeLabels, 3))
            g_settings.shadow_map_size = kSizeVals[sizeIdx];
          ImGui::PopItemWidth();
        }

        // Clouds
        if (ImGui::CollapsingHeader("Clouds", ImGuiTreeNodeFlags_DefaultOpen)) {
          ImGui::Checkbox("Enabled", &g_settings.clouds_enabled);
          ImGui::PushItemWidth(180);
          ImGui::SliderFloat("Height",  &g_settings.cloud_height,
                             100.0f, 250.0f, "%.0f");
          ImGui::SliderInt("Thickness", &g_settings.cloud_thickness,
                           1, 16);
          ImGui::SliderFloat("Speed",   &g_settings.cloud_speed,
                             0.0f, 5.0f, "%.1f");
          ImGui::PopItemWidth();
        }

        // Persist to voxel.properties
        ImGui::Separator();
        static double saved_at = -10.0;
        if (ImGui::Button("Save settings"))
          if (saveServerProperties()) saved_at = ImGui::GetTime();
        if (ImGui::GetTime() - saved_at < 2.0) {
          ImGui::SameLine();
          ImGui::TextColored(ImVec4(0.4f, 1.f, 0.4f, 1.f),
                             "Saved to voxel.properties");
        }

        static double world_saved_at = -10.0;
        if (!session->isGuest() && ImGui::Button("Save world (F5)")) {
          connection().send(Save{});
          world_saved_at = ImGui::GetTime();
        }
        if (ImGui::GetTime() - world_saved_at < 2.0) {
          ImGui::SameLine();
          ImGui::TextColored(ImVec4(0.4f, 1.f, 0.4f, 1.f), "World saved");
        }

        ImGui::EndTabItem();
      }

      ImGui::EndTabBar();
    }

    ImGui::End();
  }
  ImGui::Render();
  gpu_timer.begin(kGpuHud);
  ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
  gpu_timer.end(kGpuHud);
}

// ─── Debug: Multiplayer ────────────────────────────────────────────────
// Who is playing, and for a host the address guests can type in.

void Engine::debugMultiplayer() {
  if (!ImGui::CollapsingHeader("Multiplayer", ImGuiTreeNodeFlags_DefaultOpen)) return;
  ImGui::Text("Name       : %s", g_settings.player_name.c_str());
  switch (session->mode()) {
    case Session::Mode::Single:
      ImGui::TextDisabled("Single player (Esc for the menu to host)");
      break;
    case Session::Mode::Host: {
      ImGui::Text("Hosting    : %zu player(s)", session->game()->playerCount());
      static const std::vector<std::string> addresses = net::lanAddresses();
      for (const std::string &a : addresses)
        ImGui::Text("Address    : %s:%u", a.c_str(), session->server()->port());
      if (addresses.empty()) ImGui::TextDisabled("No network address found");
      break;
    }
    case Session::Mode::Guest:
      ImGui::Text("Guest      : %zu other player(s) nearby", player_views.size());
      break;
  }
}

// ─── Debug: Inventory ──────────────────────────────────────────────────
// Until the hud module draws a hotbar and inventory screen, the inventory is
// shown here, along with a "give item" control for testing and creative play.

void Engine::debugInventory() {
  if (!ImGui::CollapsingHeader("Inventory", ImGuiTreeNodeFlags_DefaultOpen))
    return;

  auto slotText = [](const ItemStack &s) {
    if (s.empty()) return std::string("-");
    return std::string(itemDef(s.id).name) + " x" + std::to_string(s.count);
  };

  ImGui::TextDisabled("Hotbar");
  for (int i = 0; i < kHotbarSlots; ++i) {
    bool selected = i == player->getSelectedHotbarSlot();
    ImGui::TextColored(selected ? ImVec4(1.f, 0.9f, 0.3f, 1.f)
                                : ImVec4(0.85f, 0.85f, 0.85f, 1.f),
                       "%s%d  %s", selected ? ">" : " ", (i + 1) % kHotbarSlots,
                       slotText(inventory_view[i]).c_str());
  }

  ImGui::TextDisabled("Storage");
  bool any = false;
  for (int i = kHotbarSlots; i < kInventorySlots; ++i) {
    if (inventory_view[i].empty()) continue;
    ImGui::Text("  %2d  %s", i, slotText(inventory_view[i]).c_str());
    any = true;
  }
  if (!any) ImGui::TextDisabled("  (empty)");

  // Every item this build knows, for the give combo.
  static const std::vector<ItemId> all_items = [] {
    std::vector<ItemId> out;
    for (uint16_t v = 1; v <= static_cast<uint16_t>(kLastMaterialItem); ++v)
      if (isValidItem(static_cast<ItemId>(v))) out.push_back(static_cast<ItemId>(v));
    return out;
  }();
  static int give_index = 0;
  static int give_count = 16;

  ImGui::Separator();
  ImGui::PushItemWidth(150);
  std::string_view current = itemDef(all_items[give_index]).name;
  if (ImGui::BeginCombo("##give_item", std::string(current).c_str())) {
    for (int i = 0; i < static_cast<int>(all_items.size()); ++i) {
      std::string name(itemDef(all_items[i]).name);
      if (ImGui::Selectable(name.c_str(), i == give_index)) give_index = i;
    }
    ImGui::EndCombo();
  }
  ImGui::SameLine();
  ImGui::PushItemWidth(80);
  ImGui::InputInt("##give_count", &give_count);
  give_count = std::clamp(give_count, 1, 64 * kInventorySlots);
  ImGui::PopItemWidth();
  ImGui::PopItemWidth();
  ImGui::SameLine();
  ImGui::BeginDisabled(session->isGuest()); // a cheat: the host's
  bool give = ImGui::Button("Give");
  ImGui::EndDisabled();
  if (give)
    connection().send(GiveItem{all_items[give_index],
                             static_cast<uint16_t>(give_count)});
}

// ─── Key Callback (event-based, for toggle actions) ────────────────────

void Engine::keyCallback(GLFWwindow *window, int key, int, int action, int mods) {
  Engine *engine =
      reinterpret_cast<Engine *>(glfwGetWindowUserPointer(window));

  if (action != GLFW_PRESS) return;
  // In the menu, keys belong to ImGui (typing a name or an address).
  if (!engine->playing()) return;
  // Paused, only Esc counts; ImGui has the rest for moving around the menu.
  if (engine->paused() && key != GLFW_KEY_ESCAPE) return;
  // Chat open: keys type into it, and Esc closes it without sending.
  if (engine->chat_open) {
    if (key == GLFW_KEY_ESCAPE) engine->setChatOpen(false);
    return;
  }

  // Typing in the creative search box: only Esc and the F keys are the game's.
  if (engine->player->isInventoryOpen() && ImGui::GetIO().WantTextInput &&
      key != GLFW_KEY_ESCAPE && key < GLFW_KEY_F1)
    return;

  switch (key) {
    // Debug panel toggle (the cursor follows in updateCursor). Wireframe and
    // V-sync are checkboxes in it; V-sync is on the settings page too.
    case GLFW_KEY_F12:
      g_settings.show_debug = !g_settings.show_debug;
      break;

    // Fly mode toggle
    case GLFW_KEY_F:
      engine->player->toggleFlyMode();
      break;

    // Chat, while playing (not over the inventory or in bed)
    case GLFW_KEY_T:
      if (!engine->player->isInventoryOpen() && !engine->inBed()) engine->setChatOpen(true);
      break;

    // First person, from behind, from in front
    case GLFW_KEY_V:
      if (!engine->player->isInventoryOpen())
        engine->camera_view = nextCameraView(engine->camera_view);
      break;

    // Quick-save the world
    case GLFW_KEY_F5:
      engine->connection().send(Save{});
      break;

    // Drop a map pin here, or pick up the one close by
    case GLFW_KEY_P:
      if (!engine->player->isInventoryOpen() && !engine->vitals_view.dead)
        engine->connection().send(TogglePin{});
      break;

    // Inventory toggle (closes the journal, if that's what's open)
    case GLFW_KEY_E:
      engine->setInventoryOpen(!engine->player->isInventoryOpen());
      break;

    // The journal: over the game, with a free cursor like the inventory.
    // Survival only: creative has no quests or finds to note down.
    case GLFW_KEY_J:
      if (engine->journal_open) {
        engine->setInventoryOpen(false);
      } else if (rulesFor(engine->game_mode).journal && !engine->player->isInventoryOpen() &&
                 !engine->inBed()) {
        engine->setInventoryOpen(true);
        engine->talking.reset();
        engine->journal_open = true;
      }
      break;

    // Feats: the same way, where levels count.
    case GLFW_KEY_K:
      if (engine->feats_open) {
        engine->setInventoryOpen(false);
      } else if (rulesFor(engine->game_mode).xp && !engine->player->isInventoryOpen() &&
                 !engine->inBed() && !engine->vitals_view.dead) {
        engine->setInventoryOpen(true);
        engine->talking.reset();
        engine->feats_open = true;
      }
      break;

    // Q drops one of the held item, Ctrl+Q the whole stack
    case GLFW_KEY_Q:
      if (!engine->player->isInventoryOpen() && !engine->vitals_view.dead)
        engine->connection().send(DropItem{(mods & GLFW_MOD_CONTROL) != 0});
      break;

    // Esc closes the inventory screen first; otherwise it opens the pause
    // menu, backs out of its settings, or resumes. It never leaves the game.
    case GLFW_KEY_ESCAPE:
      if (engine->player->isInventoryOpen()) {
        engine->setInventoryOpen(false);
      } else {
        engine->pause.escape();
      }
      break;

    // Hotbar slots: keys 1..9, then 0 for the tenth
    case GLFW_KEY_1: engine->selectSlot(0); break;
    case GLFW_KEY_2: engine->selectSlot(1); break;
    case GLFW_KEY_3: engine->selectSlot(2); break;
    case GLFW_KEY_4: engine->selectSlot(3); break;
    case GLFW_KEY_5: engine->selectSlot(4); break;
    case GLFW_KEY_6: engine->selectSlot(5); break;
    case GLFW_KEY_7: engine->selectSlot(6); break;
    case GLFW_KEY_8: engine->selectSlot(7); break;
    case GLFW_KEY_9: engine->selectSlot(8); break;
    case GLFW_KEY_0: engine->selectSlot(9); break;

    // Fullscreen toggle
    case GLFW_KEY_F11:
      g_settings.fullscreen = !g_settings.fullscreen; // applied next frame
      break;

    default:
      break;
  }
}

// ─── Mouse Move Callback ───────────────────────────────────────────────

void Engine::mouseCallback(GLFWwindow *window, double xpos, double ypos) {
  Engine *engine = reinterpret_cast<Engine *>(glfwGetWindowUserPointer(window));

  // Don't process mouse look in the menu, or when inventory or debug panel is open
  if (!engine->playing() || engine->player->isInventoryOpen() || engine->paused()) return;
  if (g_settings.show_debug || engine->chat_open) return;

  if (engine->first_mouse) {
    engine->last_x = xpos;
    engine->last_y = ypos;
    engine->first_mouse = false;
  }

  float xoffset = xpos - engine->last_x;
  float yoffset = engine->last_y - ypos; // inverted Y

  engine->last_x = xpos;
  engine->last_y = ypos;

  engine->player->processMouseMovement(xoffset, yoffset);
}

// ─── Mouse Button Callback ─────────────────────────────────────────────

void Engine::mouseButtonCallback(GLFWwindow *window, int button, int action, int mods) {
  Engine *engine = reinterpret_cast<Engine *>(glfwGetWindowUserPointer(window));

  if (action != GLFW_PRESS || !engine->playing() || engine->paused()) return;
  if (engine->chat_open) return; // clicks belong to the chat panel

  // Inventory screen: clicks move items instead of breaking/placing. Clicks
  // on an ImGui window (the F12 panel) belong to that window.
  if (engine->player->isInventoryOpen()) {
    if (engine->journal_open || engine->feats_open || engine->talking) return; // their windows take the clicks
    const ImGuiIO &io = ImGui::GetIO();
    if (io.WantCaptureMouse) return;
    HudLayout layout(io.DisplaySize.x, io.DisplaySize.y);
    std::optional<int> slot = layout.hitTestScreen(io.MousePos.x, io.MousePos.y);
    const Inventory::Slots &inv = engine->inventory_view;
    InventoryScreen &screen = engine->inventory_screen;
    if (engine->container_view && !slot) {
      if (engine->container_view->kind == ContainerKind::Chest) {
        if (auto c = layout.hitTestChest(io.MousePos.x, io.MousePos.y)) slot = kContainerSlot0 + *c;
      } else if (auto f = layout.hitTestFurnace(io.MousePos.x, io.MousePos.y)) {
        slot = kFurnaceInput + *f;
      }
    }

    // At an Enchanting Table: a carried item dropped on its slot, or one
    // shift-clicked, is the one to enchant (it stays where it is), and a
    // click on a bright row does it.
    if (engine->enchanting) {
      const float mx = io.MousePos.x, my = io.MousePos.y;
      if (layout.enchantSlot().contains(mx, my)) {
        if (const auto held = screen.held(); held && Inventory::validSlot(*held)) {
          engine->enchant_slot = *held;
          engine->enchant_scroll = 0;
        }
        screen.close();
        return;
      }
      if (const auto row = layout.hitTestEnchant(mx, my)) {
        const std::vector<EnchantRow> rows = engine->enchantRowsNow();
        const int index = engine->enchant_scroll + *row;
        screen.close();
        if (button == GLFW_MOUSE_BUTTON_LEFT && index < static_cast<int>(rows.size()) &&
            rows[index].canEnchant())
          engine->connection().send(EnchantItem{engine->enchant_slot, rows[index].enchant});
        return;
      }
      if (slot && button == GLFW_MOUSE_BUTTON_LEFT && (mods & GLFW_MOD_SHIFT) &&
          enchantable(engine->inventoryNow().slot(*slot).id)) {
        engine->enchant_slot = *slot;
        engine->enchant_scroll = 0;
        screen.close();
        return;
      }
    }

    // Crafting: a click makes one, shift-click as many as fit. Rows the Game
    // would refuse do nothing. (Not while a furnace takes its place.)
    if (auto row = engine->container_view || engine->enchanting ? std::nullopt
                                          : layout.hitTestCrafting(io.MousePos.x, io.MousePos.y)) {
      std::vector<CraftRow> rows = engine->craftingRowsNow();
      int index = engine->crafting_scroll + *row;
      screen.close(); // drop any pick-up; nothing was moved yet
      if (button == GLFW_MOUSE_BUTTON_LEFT && index < static_cast<int>(rows.size()) &&
          rows[index].canCraft())
        engine->connection().send(Craft{rows[index].recipe, (mods & GLFW_MOD_SHIFT) != 0});
      return;
    }

    // Creative palette: a click gives a full stack of that item.
    if (rulesFor(engine->game_mode).palette && !slot) {
      const std::vector<ItemId> items = paletteMatches(engine->palette_search);
      const int count = static_cast<int>(items.size());
      if (button == GLFW_MOUSE_BUTTON_LEFT && layout.paletteMaxScroll(count) > 0 &&
          layout.paletteTrack().contains(io.MousePos.x, io.MousePos.y)) {
        engine->palette_dragging = true;
        return;
      }
      if (auto pick = layout.hitTestPalette(io.MousePos.x, io.MousePos.y, engine->palette_scroll, count)) {
        screen.close(); // drop any pick-up; nothing was moved yet
        ItemId id = items[*pick];
        engine->connection().send(GiveItem{id, itemDef(id).max_stack});
        return;
      }
    }

    std::optional<MoveItems> move;
    if (button == GLFW_MOUSE_BUTTON_LEFT)
      move = (mods & GLFW_MOD_SHIFT) ? screen.shiftClick(slot, inv)
                                     : screen.leftClick(slot, inv);
    else if (button == GLFW_MOUSE_BUTTON_RIGHT)
      move = screen.rightClick(slot, inv);
    if (move) engine->connection().send(*move);
    return;
  }

  if (engine->vitals_view.dead || engine->inBed()) return;

  // The client only aims; the Game validates and applies the edit on the next
  // pump, which runs before the next frame renders.
  auto& player = engine->player;
  const Camera& cam = player->getCamera();
  RaycastResult ray = engine->world().raycast(cam.position, cam.front, kPlayerReach);

  // The nearest entity along the aim that `wanted` accepts, if it's nearer
  // than the block the ray hit.
  auto aimedEntity = [&](bool (*wanted)(EntityKind)) -> std::optional<EntityId> {
    std::optional<EntityId> target;
    float nearest = ray.hit ? ray.distance : kPlayerReach;
    for (const EntityView &v : engine->entity_views) {
      if (!wanted(v.kind)) continue;
      const EntityTypeDef &def = entityType(v.kind);
      const float grown = v.elite ? kEliteSize : 1.0f; // as it's drawn
      glm::vec3 lo = v.position - glm::vec3(def.half_width, 0.0f, def.half_width) * grown;
      glm::vec3 hi = v.position + glm::vec3(def.half_width, def.height, def.half_width) * grown;
      auto t = rayAabb(cam.position, cam.front, lo, hi);
      if (t && *t <= nearest) {
        nearest = *t;
        target = v.id;
      }
    }
    return target;
  };

  // In a boat: no hitting or building. A rod still fishes and food still
  // gets eaten.
  if (engine->riding()) {
    if (button != GLFW_MOUSE_BUTTON_RIGHT) return;
    const ItemStack held = working(engine->inventory_view[player->getSelectedHotbarSlot()]); // worn out: a bare hand
    if (held.id == ItemId::FISHING_ROD)
      engine->connection().send(engine->myBobber() ? Command{ReelIn{}} : Command{CastLine{cam.front}});
    else if (!held.empty() && itemDef(held.id).food_heal > 0)
      engine->askToEat();
    return;
  }

  if (button == GLFW_MOUSE_BUTTON_LEFT) {
    // Creatures get hit; an empty boat gets picked up.
    auto hittable = [](EntityKind k) {
      return entityType(k).max_health > 0 || k == EntityKind::Boat;
    };
    engine->swinging = false;
    if (auto target = aimedEntity(hittable)) {
      engine->connection().send(AttackEntity{*target});
      engine->swinging = true;
      engine->viewmodel.swing();
    }
    // Survival mines while the button is held (updateMining); creative
    // breaks on the click.
    else if (ray.hit && !rulesFor(engine->game_mode).timed_mining) {
      engine->connection().send(BreakBlock{ray.block_pos});
      engine->viewmodel.swing();
    }
  } else if (button == GLFW_MOUSE_BUTTON_RIGHT) {
    // Feed an animal, else fish with a rod, else eat held food, else place
    // a block.
    const ItemStack held = working(engine->inventory_view[player->getSelectedHotbarSlot()]); // worn out: a bare hand
    auto isBoat = [](EntityKind k) { return k == EntityKind::Boat; };
    auto isVillager = [](EntityKind k) { return k == EntityKind::Villager; };
    if (auto them = aimedEntity(isVillager)) { // whatever's in hand, say hello
      engine->connection().send(InteractEntity{*them});
      for (const EntityView &v : engine->entity_views)
        if (v.id == *them) engine->talking = Engine::Talking{v.id, v.variant, 0, 0, glfwGetTime()};
      engine->setInventoryOpen(true);
    } else if (held.id == ItemId::BOW) {
      if (!engine->bow_since) {
        engine->bow_since = glfwGetTime();
        engine->connection().send(DrawBow{});
      }
    } else if (auto boat = aimedEntity(isBoat))
      engine->connection().send(BoardBoat{*boat});
    else if (auto animal = aimedEntity(isAnimal))
      engine->connection().send(InteractEntity{*animal});
    // A boat goes on the water aimed at (the Game finds its top).
    else if (held.id == ItemId::BOAT) {
      RaycastResult wet = engine->world().raycast(cam.position, cam.front, kPlayerReach, true);
      if (wet.hit && isWater(wet.block_type))
        engine->connection().send(UseItemOn{wet.block_pos});
      else
        engine->hud.notice("Boats go on water", glfwGetTime());
    }
    else if (held.id == ItemId::FISHING_ROD) {
      if (engine->myBobber())
        engine->connection().send(ReelIn{});
      else
        engine->connection().send(CastLine{cam.front});
      engine->viewmodel.swing();
    }
    // Lie down in a bed, or at least make it home (crouch to place against
    // it instead).
    else if (ray.hit && isBed(ray.block_type) && !player->isCrouching())
      engine->connection().send(UseBed{ray.block_pos});
    // Open or shut a door (crouch to place against it instead).
    else if (ray.hit && (isDoor(ray.block_type) || isGate(ray.block_type)) &&
             !player->isCrouching())
      engine->connection().send(UseDoor{ray.block_pos});
    // Light TNT with a torch (crouch to put the torch on it instead).
    else if (ray.hit && !player->isCrouching() && ray.block_type == BlockType::TNT &&
             held.id == itemForBlock(BlockType::TORCH))
      engine->connection().send(UseItemOn{ray.block_pos});
    // Pick berries or eat a slice of cake (crouch to place against it instead).
    else if (ray.hit && !player->isCrouching() &&
             (isBerryBush(ray.block_type) || isCake(ray.block_type)))
      engine->connection().send(UseItemOn{ray.block_pos});
    // Use a Crafting Table, furnace or chest (crouch to place against it instead).
    else if (ray.hit && ray.block_type == BlockType::CRAFTING_TABLE && !player->isCrouching())
      engine->setInventoryOpen(true);
    else if (ray.hit && ray.block_type == BlockType::ENCHANTING_TABLE && !player->isCrouching()) {
      engine->enchanting = true;
      engine->enchant_slot = player->getSelectedHotbarSlot(); // what's in hand, to start with
      engine->enchant_scroll = 0;
      engine->setInventoryOpen(true);
    }
    else if (ray.hit && !player->isCrouching() &&
             (ray.block_type == BlockType::FURNACE || ray.block_type == BlockType::FURNACE_LIT ||
              ray.block_type == BlockType::CHEST)) {
      engine->connection().send(OpenContainer{ray.block_pos});
      engine->looking_in = true; // before opening: no rustle
      engine->setInventoryOpen(true);
    }
    // A treasure chest opens with a key in hand; the Game checks it too.
    else if (ray.hit && !player->isCrouching() && ray.block_type == BlockType::TREASURE_CHEST) {
      if (held.id == ItemId::TREASURE_KEY) {
        engine->connection().send(OpenContainer{ray.block_pos});
        engine->looking_in = true; // before opening: no rustle
        engine->setInventoryOpen(true);
      } else {
        engine->hud.notice("Locked! You need a Treasure Key.", glfwGetTime());
      }
    }
    // Farm: a hoe tills, seeds plant, and the watering can fills at water or
    // waters the soil.
    else if (held.id == ItemId::WATERING_CAN) {
      RaycastResult wet = engine->world().raycast(cam.position, cam.front, kPlayerReach, true);
      if (wet.hit && !isWater(wet.block_type) && held.wear >= kCanSplashes &&
          rulesFor(engine->game_mode).timed_mining)
        engine->hud.notice("The watering can is empty. Fill it at some water!", glfwGetTime());
      else if (wet.hit) {
        engine->connection().send(UseItemOn{wet.block_pos});
        engine->viewmodel.swing();
      }
    }
    // A bucket scoops up still water, and pours it out against what's aimed at.
    else if (held.id == ItemId::BUCKET) {
      RaycastResult wet = engine->world().raycast(cam.position, cam.front, kPlayerReach, true);
      if (wet.hit && isFlowingWater(wet.block_type))
        engine->hud.notice("That water is running. Scoop where it's still!", glfwGetTime());
      else if (wet.hit && wet.block_type == BlockType::WATER) {
        engine->connection().send(UseItemOn{wet.block_pos});
        engine->viewmodel.swing();
      }
    }
    else if (held.id == ItemId::WATER_BUCKET) {
      // Poured through water, but on top of lava, which it hardens.
      RaycastResult wet = engine->world().raycast(cam.position, cam.front, kPlayerReach, true);
      const RaycastResult &aim = wet.hit && isLava(wet.block_type) ? wet : ray;
      if (aim.hit) {
        engine->connection().send(UseItemOn{placementFor(aim).pos});
        engine->viewmodel.swing();
      }
    }
    else if (ray.hit && (toolOf(held.id).kind == ToolKind::Hoe || cropForSeed(held.id) ||
                         held.id == ItemId::COMPOST)) {
      engine->connection().send(UseItemOn{ray.block_pos});
      engine->viewmodel.swing();
    }
    else if (!held.empty() && itemDef(held.id).food_heal > 0)
      engine->askToEat();
    // Build on the face aimed at (tall grass and the like are built over);
    // holding the button keeps going (updatePlacing).
    else if (ray.hit) {
      PlaceBlock place = placementFor(ray);
      engine->connection().send(place);
      engine->viewmodel.swing();
      engine->place_repeat.emplace(place);
      engine->place_repeat->sent(place);
    }
  }
}

void Engine::askToEat() {
  eating_slot = player->getSelectedHotbarSlot();
  eating_asked = glfwGetTime();
  connection().send(EatItem{});
}

// ─── Scroll Callback (hotbar slot cycling) ─────────────────────────────

void Engine::scrollCallback(GLFWwindow *window, double, double yoffset) {
  Engine *engine = reinterpret_cast<Engine *>(glfwGetWindowUserPointer(window));
  if (!engine->playing() || engine->paused() || engine->chat_open) return; // chat scrolls itself
  auto& player = engine->player;

  // Over a panel with a list the wheel scrolls it (clamped when drawn).
  if (player->isInventoryOpen()) {
    if (engine->journal_open || engine->feats_open || engine->talking) return; // they scroll themselves
    const ImGuiIO &io = ImGui::GetIO();
    HudLayout layout(io.DisplaySize.x, io.DisplaySize.y);
    const int rows = yoffset > 0 ? 1 : (yoffset < 0 ? -1 : 0);
    const Rect list = engine->enchanting ? layout.enchantPanel() : layout.craftingPanel();
    if (list.contains(io.MousePos.x, io.MousePos.y)) {
      (engine->enchanting ? engine->enchant_scroll : engine->crafting_scroll) -= rows;
      return;
    }
    if (rulesFor(engine->game_mode).palette &&
        layout.palettePanel().contains(io.MousePos.x, io.MousePos.y)) {
      engine->palette_scroll -= rows;
      return;
    }
  }

  int slot = player->getSelectedHotbarSlot();
  if (yoffset < 0) {
    slot = (slot + 1) % kHotbarSlots;
  } else if (yoffset > 0) {
    slot = (slot - 1 + kHotbarSlots) % kHotbarSlots;
  }
  engine->selectSlot(slot);
}

// Survival mining: while the left button is held on a block, time it with the
// same rule the Game checks; tell the Game when it starts and when it's done.
// Letting go, looking at another block or opening a screen starts over.
void Engine::updateMining(float dt) {
  bool holding = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS &&
                 rulesFor(game_mode).timed_mining && !player->isInventoryOpen() &&
                 !chat_open && !vitals_view.dead && !inBed() && !riding() &&
                 !ImGui::GetIO().WantCaptureMouse;
  // Letting go (or aiming off) tells the Game the dig has stopped.
  auto stop = [&] {
    if (mining) connection().send(StopBreak{});
    mining.reset();
  };
  if (!holding || swinging) {
    stop();
    if (!holding) swinging = false;
    return;
  }
  const Camera &cam = player->getCamera();
  RaycastResult ray = world().raycast(cam.position, cam.front, kPlayerReach);
  if (!ray.hit) {
    stop();
    return;
  }
  if (!mining || mining->pos != ray.block_pos) {
    mining = Mining{ray.block_pos};
    connection().send(StartBreak{ray.block_pos});
  }
  mining->block = ray.block_type;
  mining->breaking = false;
  const ItemStack in_hand = working(inventory_view[player->getSelectedHotbarSlot()]);
  const ItemId held = in_hand.id;
  // Ore a weak pickaxe can't get anything from doesn't budge; say what will.
  if (ItemId pick = pickaxeNeeded(ray.block_type, held); pick != ItemId::NONE) {
    if (mining->seconds == 0.0f) {
      std::string name(itemDef(pick).name);
      const char *a = std::string_view("AEIOU").find(name[0]) != std::string_view::npos ? "an" : "a";
      hud.notice("Too hard! You need " + std::string(a) + " " + name + " or better.", glfwGetTime());
    }
    mining->seconds = -1.0f; // told once for this block
    mining->progress = 0.0f;
    return;
  }
  int need = breakMs(ray.block_type, held, in_hand.enchant);
  if (const int level = ownLevel(); level >= 0) need = minedMs(need, miningPercent(level));
  if (need < 0) { // bedrock and the like: nothing to show
    mining->progress = 0.0f;
    return;
  }
  mining->seconds += dt;
  mining->progress = need == 0 ? 1.0f : mining->seconds * 1000.0f / need;
  mining->breaking = need > 0; // picked at once: just the break
  if (!viewmodel.swinging()) viewmodel.swing(); // the tool chops while it works
  if (mining->progress >= 1.0f) {
    connection().send(BreakBlock{ray.block_pos});
    mining.reset(); // the next frame starts on whatever is behind it
  }
}

float Engine::bowDraw() const {
  return bow_since ? drawFraction(static_cast<float>(glfwGetTime() - *bow_since)) : 0.0f;
}

void Engine::updateBow() {
  if (!bow_since) return;
  const ItemStack held = working(inventory_view[player->getSelectedHotbarSlot()]);
  const bool usable = held.id == ItemId::BOW && !player->isInventoryOpen() && !chat_open &&
                      !vitals_view.dead && !inBed() && !riding() && !paused();
  const bool down = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
  if (usable && down) return; // still pulling
  // Let go: loose it, or put it down if the bow went out of the hand.
  connection().send(FireBow{usable});
  bow_since.reset();
}

void Engine::updatePlacing(float dt) {
  if (!place_repeat) return;
  bool holding = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS &&
                 !player->isInventoryOpen() && !chat_open && !vitals_view.dead && !inBed() &&
                 !riding() && !ImGui::GetIO().WantCaptureMouse &&
                 !inventory_view[player->getSelectedHotbarSlot()].empty();
  if (!holding) {
    place_repeat.reset();
    return;
  }
  const Camera &cam = player->getCamera();
  const bool crouching = player->isCrouching();
  const ItemId held_id = inventory_view[player->getSelectedHotbarSlot()].id;
  auto cast = [&](glm::vec3 origin, glm::vec3 dir) -> std::optional<RaycastResult> {
    RaycastResult ray = world().raycast(origin, dir, kPlayerReach);
    // Things a click would use instead aren't built on (crouch to, as a click).
    if (!ray.hit || (usedOnClick(ray.block_type, held_id) && !crouching)) return std::nullopt;
    return ray;
  };
  for (const PlaceBlock &place : place_repeat->sweep(dt, cam.position, cam.front, kPlayerReach, cast))
    connection().send(place);
}

std::vector<CraftRow> Engine::craftingRowsNow() {
  Inventory inv;
  for (int i = 0; i < kInventorySlots; ++i) inv.set(i, inventory_view[i]);
  bool table = player && Game::craftingTableWithinReach(world(), player->getEyePosition());
  return craftingRows(known_items, game_mode == GameMode::Creative, inv, table);
}

Inventory Engine::inventoryNow() const {
  Inventory inv;
  for (int i = 0; i < kInventorySlots; ++i) inv.set(i, inventory_view[i]);
  for (int i = 0; i < kArmorPieces; ++i) inv.set(kArmorSlot0 + i, inventory_screen.armor()[i]);
  return inv;
}

ItemStack Engine::enchantItem() const {
  const ItemStack item = inventoryNow().slot(enchant_slot);
  return enchantable(item.id) ? item : ItemStack{};
}

std::vector<EnchantRow> Engine::enchantRowsNow() const {
  return enchantRows(known_items, game_mode == GameMode::Creative, inventoryNow(), enchantItem());
}

void Engine::setChatOpen(bool open) {
  if (chat_open == open) return;
  chat_open = open;
  chat_opening = open;
  chat_buf[0] = '\0';
  first_mouse = true; // no jump in the view when looking resumes
}

void Engine::setInventoryOpen(bool open) {
  if (player->isInventoryOpen() == open) return;
  player->toggleInventory();
  if (!open) {
    journal_open = false;
    feats_open = false;
    talking.reset();
    looking_in = false;
    enchanting = false;
    palette_search[0] = '\0';
    palette_scroll = 0;
    palette_dragging = false;
    inventory_screen.close(); // drop any pick-up; nothing was moved yet
    if (container_view) {
      connection().send(CloseContainer{});
      container_view.reset();
      inventory_screen.setContainer(std::nullopt);
    }
  }
}

// The local Player mirrors the selection immediately (it picks the block to
// place); the Game holds the authoritative copy.
void Engine::selectSlot(int slot) {
  if (slot != player->getSelectedHotbarSlot()) place_repeat.reset(); // a hold builds with one item
  player->setSelectedHotbarSlot(slot);
  connection().send(SelectSlot{slot});
}

// ─── Window Resize ─────────────────────────────────────────────────────

void Engine::windowResize(GLFWwindow *window, int w, int h) {
  Engine *engine = reinterpret_cast<Engine *>(glfwGetWindowUserPointer(window));
  glViewport(0, 0, w, h);
  engine->win_width = w;
  engine->win_height = h;
}

// ─── Cleanup ───────────────────────────────────────────────────────────

void Engine::cleanup() {
  hud.shutdown(); // GL textures; must go before the context does
  block_outline.shutdown();
  entity_renderer.shutdown();
  gpu_timer.shutdown();
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();

  if (window) {
    glfwDestroyWindow(window);
    glfwTerminate();
    window = nullptr;
  }
}
