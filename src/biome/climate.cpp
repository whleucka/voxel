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

} // namespace

// The +1000/+2000 offsets keep these apart from each other and from the
// terrain's own noise.
float temperature(float wx, float wz) { return field(wx, wz, 1000.0f, 0.003f, 0.0045f); }
float moisture(float wx, float wz) { return field(wx, wz, 2000.0f, 0.004f, 0.0055f); }

int snowLine(float wx, float wz) {
  if (g_settings.worldgen < worldgen::kClimate) return kSnowLevel;
  // Perlin's output bunches near the middle: stretch it so the cold and the
  // heat both show.
  const float t = glm::clamp((temperature(wx, wz) - 0.5f) * 1.6f + 0.5f, 0.0f, 1.0f);
  const float wobble = glm::perlin(glm::vec2((wx + g_settings.noise_offset.x) * 0.05f,
                                             (wz + g_settings.noise_offset.y) * 0.05f)) * 4.0f;
  return static_cast<int>(glm::mix(kSnowLineCold, kSnowLineHot, t) + wobble);
}

} // namespace climate
