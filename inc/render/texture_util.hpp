#pragma once

#include <glad/glad.h>
#include <cstdint>
#include <string>
#include <vector>

// Loads a PNG as an sRGB texture with nearest filtering and clamped edges,
// matching the block atlas, so sampled colours come back as painted through
// the sRGB framebuffer. Returns 0 (and logs) on failure. Needs a GL context.
GLuint loadSrgbTexture(const std::string &path);

// A PNG's alpha channel, row by row, for building meshes from pictures (no GL
// needed). Empty, and logged, on failure.
struct AlphaImage {
  int width = 0, height = 0;
  std::vector<uint8_t> alpha;
};
AlphaImage loadAlphaImage(const std::string &path);
