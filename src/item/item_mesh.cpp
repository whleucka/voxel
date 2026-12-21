#include "item/item_mesh.hpp"
#include <glm/glm.hpp>

namespace {

struct Corner {
  glm::vec3 p;
  glm::vec2 uv;
};

// Two triangles for a quad given counter-clockwise as seen from outside.
void quad(ItemMesh &m, glm::vec3 n, Corner a, Corner b, Corner c, Corner d) {
  for (const Corner *t : {&a, &b, &c, &a, &c, &d})
    m.vertices.insert(m.vertices.end(),
                      {t->p.x, t->p.y, t->p.z, n.x, n.y, n.z, t->uv.x, t->uv.y});
}

} // namespace

ItemMesh extrudeSprite(std::span<const uint8_t> alpha, int size) {
  ItemMesh m;
  if (size <= 0 || alpha.size() < static_cast<size_t>(size) * size) return m;
  const float n = static_cast<float>(size);
  const float h = kItemThickness * 0.5f;
  auto solid = [&](int x, int y) {
    return x >= 0 && y >= 0 && x < size && y < size && alpha[y * size + x] > 127;
  };
  bool any = false;
  for (int y = 0; y < size && !any; ++y)
    for (int x = 0; x < size && !any; ++x) any = solid(x, y);
  if (!any) return m;

  // The faces you see: the whole picture, the shader drops the empty pixels.
  quad(m, {0, 0, 1}, {{0, 0, h}, {0, 1}}, {{1, 0, h}, {1, 1}}, {{1, 1, h}, {1, 0}},
       {{0, 1, h}, {0, 0}});
  quad(m, {0, 0, -1}, {{1, 0, -h}, {1, 1}}, {{0, 0, -h}, {0, 1}}, {{0, 1, -h}, {0, 0}},
       {{1, 1, -h}, {1, 0}});

  // Top and bottom walls: runs of pixels along a row, one quad per run.
  // The edge faces up (dy = -1) or down (dy = +1) at the neighbour's row.
  for (int dy : {-1, 1}) {
    for (int y = 0; y < size; ++y) {
      for (int x = 0; x < size;) {
        if (!solid(x, y) || solid(x, y + dy)) { ++x; continue; }
        int x1 = x;
        while (x1 + 1 < size && solid(x1 + 1, y) && !solid(x1 + 1, y + dy)) ++x1;
        const float u0 = x / n, u1 = (x1 + 1) / n, v = (y + 0.5f) / n;
        const float edge = 1.0f - (dy < 0 ? y : y + 1) / n;
        if (dy < 0) // faces up
          quad(m, {0, 1, 0}, {{u0, edge, h}, {u0, v}}, {{u1, edge, h}, {u1, v}},
               {{u1, edge, -h}, {u1, v}}, {{u0, edge, -h}, {u0, v}});
        else
          quad(m, {0, -1, 0}, {{u0, edge, -h}, {u0, v}}, {{u1, edge, -h}, {u1, v}},
               {{u1, edge, h}, {u1, v}}, {{u0, edge, h}, {u0, v}});
        x = x1 + 1;
      }
    }
  }

  // Left and right walls: runs down a column.
  for (int dx : {-1, 1}) {
    for (int x = 0; x < size; ++x) {
      for (int y = 0; y < size;) {
        if (!solid(x, y) || solid(x + dx, y)) { ++y; continue; }
        int y1 = y;
        while (y1 + 1 < size && solid(x, y1 + 1) && !solid(x + dx, y1 + 1)) ++y1;
        const float v0 = y / n, v1 = (y1 + 1) / n, u = (x + 0.5f) / n;
        const float edge = (dx < 0 ? x : x + 1) / n;
        const float top = 1.0f - y / n, bottom = 1.0f - (y1 + 1) / n;
        if (dx < 0) // faces left
          quad(m, {-1, 0, 0}, {{edge, top, -h}, {u, v0}}, {{edge, bottom, -h}, {u, v1}},
               {{edge, bottom, h}, {u, v1}}, {{edge, top, h}, {u, v0}});
        else
          quad(m, {1, 0, 0}, {{edge, top, h}, {u, v0}}, {{edge, bottom, h}, {u, v1}},
               {{edge, bottom, -h}, {u, v1}}, {{edge, top, -h}, {u, v0}});
        y = y1 + 1;
      }
    }
  }
  return m;
}
