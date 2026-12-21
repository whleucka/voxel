#pragma once

#include <cstdint>
#include <span>
#include <vector>

// A flat item picture turned into a thin 3D slab, as held in the hand: a
// front and a back face, and a side wall wherever an opaque pixel borders a
// transparent one (or the edge of the picture). Pure geometry, no GL.
//
// The slab fills x and y over 0..1 (y up, the picture's top row at y = 1) and
// is `kItemThickness` deep, centred on z = 0. Vertices are 8 floats each,
// the entity renderer's layout: position(3), normal(3), uv(2). The uvs are in
// the picture's own 0..1 space (v = 0 at the top), and a side wall samples
// the pixel it grows from, so it takes that pixel's colour.
constexpr float kItemThickness = 1.0f / 16.0f;

struct ItemMesh {
  std::vector<float> vertices;
  int vertexCount() const { return static_cast<int>(vertices.size() / 8); }
};

// `alpha` is `size` x `size` bytes, row by row from the top; a pixel is
// solid above 127 (what the shader keeps). An empty picture gives no mesh.
ItemMesh extrudeSprite(std::span<const uint8_t> alpha, int size);
