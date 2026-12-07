#version 330 core

// Packed vertex attributes
layout(location=0) in vec3 aPosPacked;  // int16 * 16, decoded as short
layout(location=1) in int aFaceId;      // bits[2:0]=face 0-5, bits[6:3]=block light 0-15
layout(location=2) in ivec2 aTileXY;    // Atlas tile coordinates
layout(location=3) in ivec2 aUV;        // Base UV (0-255)
layout(location=4) in ivec2 aChunkOffset; // Chunk world offset (X, Z)
layout(location=5) in int aAO;            // Ambient occlusion level (0-3)

uniform mat4 view, projection;
uniform mat4 uLightSpaceMatrix;
uniform ivec2 uLavaTile; // lava's atlas tile (kLavaTile): drawn glowing and flowing
uniform ivec2 uWaterFallTile; // falling water's sides (kWaterFallTile): run downward

// Atlas constants
const float TILE_SIZE = 32.0;
const float ATLAS_SIZE = 512.0;
const float TILE_STEP = TILE_SIZE / ATLAS_SIZE;  // 0.0625
const float PADDING = 0.5 / ATLAS_SIZE;          // Half texel padding

// Normal lookup table (indexed by faceId)
const vec3 NORMALS[6] = vec3[6](
    vec3( 0.0,  1.0,  0.0),  // 0: Top    (+Y)
    vec3( 0.0, -1.0,  0.0),  // 1: Bottom (-Y)
    vec3(-1.0,  0.0,  0.0),  // 2: Left   (-X)
    vec3( 1.0,  0.0,  0.0),  // 3: Right  (+X)
    vec3( 0.0,  0.0,  1.0),  // 4: Front  (+Z)
    vec3( 0.0,  0.0, -1.0)   // 5: Back   (-Z)
);

out vec3 vNormal;
out vec2 vBaseUV;
out vec2 vTileOffset;
out vec2 vTileSpan;
out vec3 vWorldPos;
out vec4 vLightSpacePos;
out float vAO;
out float vSkyLight;
out float vBlockLight;
flat out float vCutoutThreshold;
flat out int vLava;
flat out int vWaterFall;

// Alpha below which a cutout tile's texel becomes a hole, indexed by the 2-bit
// cutout class in ao bits[7:6].  Order must match CutoutClass in block_data.hpp.
// Each leaf tile was drawn with a different alpha range, so they cannot share a
// threshold; 0.0 means "no alpha test" and is what every non-leaf block gets.
const float CUTOUT_THRESHOLD[4] = float[4](0.0, 0.67, 0.80, 0.92);

void main() {
    // Decode local position (stored to 1/16 of a block)
    vec3 localPos = aPosPacked * (1.0 / 16.0); // kPosScale

    // Add chunk offset to get world position
    vec3 worldPos = localPos + vec3(float(aChunkOffset.x), 0.0, float(aChunkOffset.y));

    gl_Position = projection * view * vec4(worldPos, 1.0);

    // Pass world position to fragment shader for fog calculation
    vWorldPos = worldPos;

    // Light-space position for shadow mapping
    vLightSpacePos = uLightSpaceMatrix * vec4(worldPos, 1.0);

    // faceId byte packs the face (bits[2:0]) and block light (bits[6:3])
    int faceId = aFaceId & 7;
    vBlockLight = float((aFaceId >> 3) & 15) / 15.0;

    // Lookup normal from face ID
    vNormal = NORMALS[faceId];

    // Pass base UV as float (for texture repeating)
    vBaseUV = vec2(aUV);

    // Compute tile offset in atlas with padding
    vTileOffset = vec2(aTileXY) * TILE_STEP + vec2(PADDING);

    // Tile span with padding removed from both sides
    vTileSpan = vec2(TILE_STEP - 2.0 * PADDING);

    // Unpack ao byte: bits[1:0] = AO level (0-3), bits[5:2] = sky light (0-15),
    // bits[7:6] = cutout class (0-3)
    int aoLevel  = aAO & 3;
    int skyLevel = (aAO >> 2) & 15;
    vCutoutThreshold = CUTOUT_THRESHOLD[(aAO >> 6) & 3];

    const float AO_CURVE[4] = float[4](0.20, 0.50, 0.75, 1.00);
    vAO = AO_CURVE[clamp(aoLevel, 0, 3)];
    vSkyLight = float(skyLevel) / 15.0;
    vLava = aTileXY == uLavaTile ? 1 : 0;
    vWaterFall = aTileXY == uWaterFallTile ? 1 : 0;
}
