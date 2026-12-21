#pragma once

// Climate: temperature and moisture fields over the world, and the snow line
// they set. All pure functions of the seed (g_settings.noise_offset) and the
// world's generator version, so every chunk agrees on them.
//
// Before worldgen v11 (kClimate) snow lay on anything at or above kSnowLevel,
// whatever the climate. From v11 the snow line follows temperature: low in
// the cold, high in the heat, with a little wobble so it isn't a ruled line.
namespace climate {

// 0 (cold) .. 1 (hot), and 0 (dry) .. 1 (wet), at a world position.
float temperature(float wx, float wz);
float moisture(float wx, float wz);

// From v11 the biomes and the snow go by these: temperature and moisture
// stretched out from the middle, where Perlin noise bunches, so the cold,
// the heat, the dry and the wet all show.
float warmth(float wx, float wz);
float wetness(float wx, float wz);

// Land colder than this is tundra (v11): snow lies right down to the shore.
constexpr float kTundraWarmth = 0.2f;
// And colder than this, taiga.
constexpr float kTaigaWarmth = 0.36f;
// Warmer than this is hot: desert, savanna or the tropics.
constexpr float kHotWarmth = 0.64f;
// From v12 the hot belt is wider, so desert, savanna and the tropics are bigger.
float hotWarmth();
// How fast the grove noise (cherry, bamboo) and the moisture change across
// the land: slower from v12, so the patches are bigger.
float groveFreq();

// How much of a swamp the land is (v11), 0..1: very wet, and neither cold
// nor hot. getHeight() flattens the land to the water's edge as this rises,
// so a swamp's hollows fill with shallow water.
float swampness(float wx, float wz);

// The lowest y at which the surface is snow.
int snowLine(float wx, float wz);

} // namespace climate
