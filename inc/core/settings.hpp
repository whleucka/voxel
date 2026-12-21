#pragma once

#include "world/worldgen_version.hpp"
#include "core/difficulty.hpp"
#include "entity/player_look.hpp"
#include <glm/vec2.hpp>
#include <cstdint>
#include <string>

struct Settings {
  // World
  std::string world_name;    // save under saves/<world_name>/
  uint32_t   world_seed;
  glm::vec2  noise_offset;  // added to all noise coordinates for seeding
  uint8_t    worldgen;      // the world's generator version (worldgen_version.hpp)
  int        render_distance; // how far (in world units) chunks stay loaded
  Difficulty difficulty;      // enemies; read by the Game every tick

  // Multiplayer
  std::string player_name;   // shown above your head; also your guest record
  PlayerLook player_look;    // the Character page's choices
  int        server_port;    // TCP port a host listens on

  // UI
  bool show_debug;
  bool show_minimap;

  // Rendering
  int   window_width;  // windowed-mode width  (ignored while fullscreen)
  int   window_height; // windowed-mode height (ignored while fullscreen)
  bool  wireframe;
  bool  vsync;
  bool  fullscreen;
  bool  show_cursor;
  float fov;
  float fog_start;
  float fog_end;
  bool  show_held_item; // the tool in your hand, in first person
  bool  view_bobbing;   // it sways as you walk

  // Controls
  float mouse_sensitivity;

  // Atmosphere
  float time_scale;        // in-game seconds per real second (72 ≈ 20 min day)
  float water_fog_density; // underwater exponential fog density

  // Audio
  float music_volume;      // 0..1; 0 turns music off
  float sfx_volume;        // 0..1; 0 turns sound effects off

  // Clouds
  bool  clouds_enabled;
  float cloud_height;      // world Y of the cloud band's base
  int   cloud_thickness;   // band depth in cells — how many layers deep clouds stack
  float cloud_speed;       // drift speed multiplier
  float cloud_opacity;     // base opacity (0..1)

  // Shadows
  bool  shadows_enabled;
  float shadow_distance;   // how far from camera the shadow map covers
  int   shadow_map_size;   // depth texture resolution (1024/2048/4096)

  Settings()
      : world_name("world"),
        world_seed(0), noise_offset(0.0f, 0.0f), worldgen(worldgen::kLatest),
        render_distance(320),
        difficulty(Difficulty::Easy),
        player_name("Player"), server_port(47800),
        show_debug(false), show_minimap(true),
        window_width(1600), window_height(900),
        wireframe(false), vsync(false), fullscreen(true), show_cursor(false),
        fov(70.0f), fog_start(80.0f), fog_end(260.0f),
        show_held_item(true), view_bobbing(true),
        mouse_sensitivity(0.05f),
        time_scale(35.0f), water_fog_density(0.04f),
        music_volume(0.25f), sfx_volume(0.5f),
        clouds_enabled(true), cloud_height(225.0f), cloud_thickness(8),
        cloud_speed(1.0f), cloud_opacity(0.85f),
        shadows_enabled(true), shadow_distance(120.0f),
        shadow_map_size(2048) {}
};

inline Settings g_settings;

// Every setting back to its default, except who and where you are: the world,
// its seed, your name and look, the server port and the windowed size are kept.
inline Settings defaultsKeepingIdentity(const Settings &s) {
  Settings d;
  d.world_name = s.world_name;
  d.world_seed = s.world_seed;
  d.noise_offset = s.noise_offset;
  d.worldgen = s.worldgen;
  d.player_name = s.player_name;
  d.player_look = s.player_look;
  d.server_port = s.server_port;
  d.window_width = s.window_width;
  d.window_height = s.window_height;
  d.show_debug = s.show_debug;
  return d;
}
