#include "biome/climate.hpp"
#include "core/constants.hpp"
#include "core/settings.hpp"
#include "world/worldgen_version.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/noise.hpp>

namespace climate {
namespace {

// Biome patches got smaller in v11: the fields change faster across the land.
float field(float wx, float wz, float offset, float old_freq, float new_freq) {
  const float freq = g_settings.worldgen >= worldgen::kClimate ? new_freq : old_freq;
  glm::vec2 p((wx + g_settings.noise_offset.x + offset) * freq,
              (wz + g_settings.noise_offset.y + offset) * freq);
  return glm::clamp(glm::perlin(p) * 0.5f + 0.5f, 0.0f, 1.0f);
}

constexpr float kZoneFreq = 0.0016f;
constexpr float kSwampWetFrom = 0.68f, kSwampWetTo = 0.8f; // swamp from the wet to the wettest

} // namespace

// The +1000/+2000 offsets keep these apart from each other and from the
// terrain's own noise.
float temperature(float wx, float wz) {
  if (g_settings.worldgen < worldgen::kClimate) return field(wx, wz, 1000.0f, 0.003f, 0.003f);
  // From v11: broad climate zones, hundreds of blocks across, so the cold
  // and the heat each have room for their own biomes, with a little faster
  // change on top so a zone's edge isn't smooth.
  return glm::clamp(field(wx, wz, 1000.0f, 0.0f, kZoneFreq) * 0.8f +
                        field(wx, wz, 5000.0f, 0.0f, kZoneFreq * 4.0f) * 0.2f,
                    0.0f, 1.0f);
}
float moisture(float wx, float wz) {
  const float v11 = 0.0055f, v12 = 0.0030f;
  return field(wx, wz, 2000.0f, 0.004f, g_settings.worldgen >= worldgen::kBiomes ? v12 : v11);
}

float hotWarmth() { return g_settings.worldgen >= worldgen::kBiomes ? 0.58f : kHotWarmth; }
float groveFreq() { return g_settings.worldgen >= worldgen::kBiomes ? 0.0035f : 0.007f; }

float warmth(float wx, float wz) {
  return glm::clamp((temperature(wx, wz) - 0.5f) * 1.6f + 0.5f, 0.0f, 1.0f);
}

float wetness(float wx, float wz) {
  return glm::clamp((moisture(wx, wz) - 0.5f) * 1.6f + 0.5f, 0.0f, 1.0f);
}

float swampness(float wx, float wz) {
  if (g_settings.worldgen < worldgen::kClimate) return 0.0f;
  const float wet = wetness(wx, wz);
  if (wet < kSwampWetFrom) return 0.0f; // most of the world: skip the rest
  const float warm = warmth(wx, wz);
  return glm::smoothstep(kSwampWetFrom, kSwampWetTo, wet) *
         glm::smoothstep(kTaigaWarmth, kTaigaWarmth + 0.08f, warm) *
         (1.0f - glm::smoothstep(hotWarmth() - 0.08f, hotWarmth(), warm));
}

int snowLine(float wx, float wz) {
  if (g_settings.worldgen < worldgen::kClimate) return kSnowLevel;
  // A little wobble, so neither the line up a mountain nor the edge of the
  // tundra is ruled straight.
  const float wobble = glm::perlin(glm::vec2((wx + g_settings.noise_offset.x) * 0.05f,
                                             (wz + g_settings.noise_offset.y) * 0.05f));
  const float t = warmth(wx, wz);
  if (t + wobble * 0.03f < kTundraWarmth) return kSeaLevel + 1; // tundra: all of it
  const float above = (t - kTundraWarmth) / (1.0f - kTundraWarmth);
  return static_cast<int>(glm::mix(kSnowLineCold, kSnowLineHot, above) + wobble * 4.0f);
}

} // namespace climate
