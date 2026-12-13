#pragma once

#include <string>

constexpr int kChunkHeight = 256;
constexpr int kChunkDepth = 16;
constexpr int kChunkWidth = 16;

constexpr int kMaxAllowedChunks = 12000;
constexpr int kChunkPreloadRadius = 20;
constexpr int kMaxChunksPerFrame = 16;
constexpr int kMaxUploadsPerFrame = 4;

// Note: view distance and window resolution are runtime settings loaded from
// voxel.properties (see Settings::render_distance / window_width/height).

constexpr int kSeaLevel = (kChunkHeight * 2) / 5;
constexpr int kSnowLevel = 130;     // the snow line before worldgen v11
constexpr float kSnowLineCold = 128.0f; // from v11 (see biome/climate.hpp): the
constexpr float kSnowLineHot = 190.0f;  // snow line in the coldest and hottest land
constexpr int kTreeLevel = 180;

constexpr int kBiomeTreeBorder = 4;
constexpr float kBiomeFreq = 0.04f;
constexpr float kBiomeAmp = 35.0f;
constexpr float kBiomeOctaves = 4.0f;
constexpr float kBiomeLacunarity = 1.2f;
constexpr float kBiomeGain = 0.5f;

// Player dimensions (AABB)
constexpr float kPlayerHeight = 1.8f;
constexpr float kPlayerWidth = 0.6f;           // AABB width and depth
constexpr float kPlayerHalfWidth = kPlayerWidth / 2.0f;
constexpr float kPlayerEyeHeight = 1.62f;      // eye level within player box
constexpr float kPlayerCrouchEyeHeight = 1.27f; // eye level when crouching
constexpr float kPlayerCrouchHeight = 1.5f;    // AABB height when crouching

// Player speeds
constexpr float kPlayerMoveSpeed = 4.317f;     // Minecraft walk speed (blocks/s)
constexpr float kPlayerSprintSpeed = 5.612f;   // Minecraft sprint speed (blocks/s)
constexpr float kPlayerCrouchSpeed = 1.295f;   // Minecraft sneak speed (blocks/s)
constexpr float kPlayerWaterSpeed = 2.2f;       // swim speed
constexpr float kPlayerWaterSprintSpeed = 4.0f; // fast swim

// Jump and gravity
constexpr float kPlayerJumpStrength = 8.0f;    // upward velocity on jump
constexpr float kPlayerWaterJumpStrength = 2.5f; // swim-up velocity
constexpr float kGravityForce = -28.0f;        // gravity acceleration
constexpr float kWaterGravityMultiplier = 0.15f; // reduced gravity in water
constexpr float kTerminalVelocity = -60.0f;    // max fall speed
constexpr float kWaterDrag = 0.8f;             // speed kept in water per 1/friction_rate s
constexpr float kLavaDrag = 0.6f;              // lava is thicker
constexpr float kLavaSpeedFactor = 0.45f;      // of the speed in water (or on land)
constexpr float kPlayerLavaJumpStrength = 1.6f; // swim-up velocity in lava

// Interaction
constexpr float kPlayerReach = 5.0f;           // block interaction reach distance
constexpr int kHotbarSlots = 10;               // hotbar slots, keys 1..9 and 0

// Collision
constexpr float kCollisionEpsilon = 0.001f;    // small offset to prevent z-fighting with block faces
constexpr float kLadderClimbSpeed = 2.5f;     // up a ladder, blocks / s
constexpr float kLadderSlideSpeed = 1.5f;     // down one, letting go
constexpr float kPlayerStepHeight = 0.6f;      // max height player can auto-step up (Minecraft-style)

inline const std::string kAppTitle = "Grumblegrove";
