#include "doctest/doctest.h"
#include "item/item_mesh.hpp"
#include "item/tools.hpp"
#include "ui/item_icon_geometry.hpp"
#include <glm/glm.hpp>
#include <stb_image.h>
#include <string>
#include <vector>

namespace {

constexpr int kTile = 32;

// A picture from rows of text: '#' is solid, anything else is clear.
std::vector<uint8_t> picture(const std::vector<std::string> &rows) {
  std::vector<uint8_t> a;
  for (const std::string &r : rows)
    for (char c : r) a.push_back(c == '#' ? 255 : 0);
  return a;
}

struct Tri {
  glm::vec3 p[3], n;
  glm::vec2 uv[3];
};

std::vector<Tri> triangles(const ItemMesh &m) {
  std::vector<Tri> out;
  for (int t = 0; t + 2 < m.vertexCount(); t += 3) {
    Tri tri;
    for (int k = 0; k < 3; ++k) {
      const float *v = &m.vertices[(t + k) * 8];
      tri.p[k] = {v[0], v[1], v[2]};
      tri.n = {v[3], v[4], v[5]};
      tri.uv[k] = {v[6], v[7]};
    }
    out.push_back(tri);
  }
  return out;
}

int quads(const ItemMesh &m) { return m.vertexCount() / 6; }

} // namespace

TEST_CASE("an empty picture has no slab") {
  CHECK(extrudeSprite(picture({"....", "....", "....", "...."}), 4).vertexCount() == 0);
  CHECK(extrudeSprite({}, 4).vertexCount() == 0);
  CHECK(extrudeSprite(picture({"#"}), 0).vertexCount() == 0);
  // Too few pixels for the size it claims.
  CHECK(extrudeSprite(picture({"##"}), 4).vertexCount() == 0);
}

TEST_CASE("one pixel is a box: two faces and four walls") {
  ItemMesh m = extrudeSprite(picture({"#"}), 1);
  CHECK(quads(m) == 6);
  // It fills the 0..1 square, kItemThickness deep around z = 0.
  glm::vec3 lo(9), hi(-9);
  for (const Tri &t : triangles(m))
    for (const glm::vec3 &p : t.p) {
      lo = glm::min(lo, p);
      hi = glm::max(hi, p);
    }
  CHECK(lo == glm::vec3(0, 0, -kItemThickness / 2));
  CHECK(hi == glm::vec3(1, 1, kItemThickness / 2));
}

TEST_CASE("a solid block of pixels has walls only round its outside") {
  // Merged into one wall a side, however wide.
  CHECK(quads(extrudeSprite(picture({"###", "###", "###"}), 3)) == 6);
  CHECK(quads(extrudeSprite(picture({"##", "##"}), 2)) == 6);
}

TEST_CASE("a hole in the picture gets walls inside it") {
  ItemMesh ring = extrudeSprite(picture({"###", "#.#", "###"}), 3);
  CHECK(quads(ring) == 2 + 4 + 4); // faces, outside walls, the hole's walls
}

TEST_CASE("a gap splits a wall in two") {
  // Two pixels in a row with a clear one between: each has its own walls.
  CHECK(quads(extrudeSprite(picture({"#.#", "...", "..."}), 3)) == 2 + 4 + 4);
}

TEST_CASE("a staircase's walls follow its steps") {
  ItemMesh m = extrudeSprite(picture({"#..", "##.", "###"}), 3);
  // Faces; a top and a right wall for each of the three steps; one flat
  // wall down the left and one along the bottom.
  CHECK(quads(m) == 2 + 3 + 3 + 1 + 1);
}

TEST_CASE("every triangle winds counter-clockwise as seen from its normal") {
  ItemMesh m = extrudeSprite(picture({"#...", "##..", "#.##", "####"}), 4);
  REQUIRE(m.vertexCount() > 0);
  for (const Tri &t : triangles(m)) {
    glm::vec3 face = glm::cross(t.p[1] - t.p[0], t.p[2] - t.p[0]);
    CHECK(glm::dot(face, t.n) > 0.0f);
    CHECK(glm::length(t.n) == doctest::Approx(1.0f));
  }
}

TEST_CASE("a wall takes the colour of the pixel it grows from") {
  // Picture coordinates: u across, v down, a pixel's middle at +0.5.
  std::vector<std::string> rows = {".#..", ".##.", "....", "...."};
  std::vector<uint8_t> alpha = picture(rows);
  ItemMesh m = extrudeSprite(alpha, 4);
  for (const Tri &t : triangles(m)) {
    if (std::abs(t.n.z) > 0.5f) continue; // the two faces
    for (int k = 0; k < 3; ++k) {
      const int x = static_cast<int>(t.uv[k].x * 4), y = static_cast<int>(t.uv[k].y * 4);
      // Inside the picture, and on the pixel's own middle row or column.
      REQUIRE(x >= 0);
      REQUIRE(y >= 0);
      REQUIRE(x <= 4);
      REQUIRE(y <= 4);
      const float cu = t.uv[k].x * 4 - std::floor(t.uv[k].x * 4);
      const float cv = t.uv[k].y * 4 - std::floor(t.uv[k].y * 4);
      CHECK((cu == doctest::Approx(0.5f) || cv == doctest::Approx(0.5f)));
    }
  }
}

TEST_CASE("the front and back show the picture the right way up") {
  ItemMesh m = extrudeSprite(picture({"#.", ".."}), 2);
  bool front = false;
  for (const Tri &t : triangles(m)) {
    if (t.n.z < 0.5f) continue;
    front = true;
    for (int k = 0; k < 3; ++k) {
      // The top row of the picture (v = 0) is the top of the slab (y = 1).
      CHECK(t.uv[k].x == doctest::Approx(t.p[k].x));
      CHECK(t.uv[k].y == doctest::Approx(1.0f - t.p[k].y));
    }
  }
  CHECK(front);
}

TEST_CASE("every tool in the item atlas makes a sensible slab") {
  int w = 0, h = 0, ch = 0;
  unsigned char *atlas = stbi_load("res/item_atlas.png", &w, &h, &ch, 4);
  REQUIRE(atlas != nullptr);
  for (int kind = 1; kind <= 5; ++kind)
    for (int tier = 1; tier <= 7; ++tier) {
      const ItemId id = toolItem(static_cast<ToolKind>(kind), static_cast<Tier>(tier));
      CAPTURE(kind);
      CAPTURE(tier);
      const glm::ivec2 tile = itemDef(id).icon.tile;
      std::vector<uint8_t> alpha(kTile * kTile);
      int solid = 0;
      for (int y = 0; y < kTile; ++y)
        for (int x = 0; x < kTile; ++x) {
          alpha[y * kTile + x] = atlas[((tile.y * kTile + y) * w + tile.x * kTile + x) * 4 + 3];
          solid += alpha[y * kTile + x] > 127;
        }
      REQUIRE(solid > 0); // there is a picture
      ItemMesh m = extrudeSprite(alpha, kTile);
      CHECK(m.vertexCount() >= 6 * 6);
      // Walls follow the outline, not every pixel: a modest number of quads.
      CHECK(quads(m) < 2 + 4 * solid);
      // Every wall samples a solid pixel.
      for (const Tri &t : triangles(m)) {
        if (std::abs(t.n.z) > 0.5f) continue;
        // The middle of the triangle is on the wall's own pixels.
        const glm::vec2 mid = (t.uv[0] + t.uv[1] + t.uv[2]) / 3.0f;
        const int px = std::min(kTile - 1, static_cast<int>(mid.x * kTile));
        const int py = std::min(kTile - 1, static_cast<int>(mid.y * kTile));
        CHECK(alpha[py * kTile + px] > 127);
      }
    }
  stbi_image_free(atlas);
}
