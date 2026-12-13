#include "chunk/chunk_mesh.hpp"
#include "block/block_data.hpp"
#include "block/water_fill.hpp"
#include "chunk/chunk.hpp"
#include "core/constants.hpp"
#include "world/world.hpp"
#include <array>
#include <cmath>
#include <cstring>

namespace {

// The chunk and a one-block border from its eight neighbours, copied once, so
// a mesh build reads plain arrays instead of asking the World for every
// neighbouring block. Coordinates are the chunk's own, -1 to 16 across.
class Area {
public:
  Area(World *world, const Chunk &chunk)
      : blocks(kCells, BlockType::AIR), sky(kCells, 0), light(kCells, 0) {
    const glm::ivec2 pos = chunk.getPos();
    for (int dz = -1; dz <= 1; ++dz)
      for (int dx = -1; dx <= 1; ++dx) {
        if (dx == 0 && dz == 0) {
          copy(chunk, 0, 0);
          continue;
        }
        std::shared_ptr<const Chunk> n = world->getChunk(pos.x + dx, pos.y + dz);
        loaded[region(dx * kChunkWidth, dz * kChunkDepth)] = n != nullptr;
        if (n) copy(*n, dx, dz);
      }
    for (top_ = kChunkHeight - 1; top_ >= 0; --top_)
      if (!layerEmpty(top_)) break;
  }

  // The chunk's highest non-air layer (-1 if it is all air).
  int top() const { return top_; }

  // As Chunk::at, within the chunk.
  BlockType at(int x, int y, int z) const { return blocks[index(x, y, z)]; }
  // As Chunk::safeAt: AIR outside the chunk.
  BlockType safeAt(int x, int y, int z) const {
    if (x < 0 || x >= kChunkWidth || y < 0 || y >= kChunkHeight || z < 0 ||
        z >= kChunkDepth)
      return BlockType::AIR;
    return at(x, y, z);
  }
  // A cell here or across a border; `unloaded` stands in for a chunk not
  // loaded yet.
  BlockType block(int x, int y, int z, BlockType unloaded = BlockType::AIR) const {
    if (y < 0 || y >= kChunkHeight) return BlockType::AIR;
    if (!loaded[region(x, z)]) return unloaded;
    return blocks[index(x, y, z)];
  }
  // Sky light: full above the world and from a chunk not loaded yet.
  uint8_t skyLight(int x, int y, int z) const {
    if (y >= kChunkHeight) return 15;
    if (y < 0) return 0;
    if (!loaded[region(x, z)]) return 15;
    return sky[index(x, y, z)];
  }
  // Block light: none outside the world or from a chunk not loaded yet.
  uint8_t blockLight(int x, int y, int z) const {
    if (y < 0 || y >= kChunkHeight) return 0;
    if (!loaded[region(x, z)]) return 0;
    return light[index(x, y, z)];
  }

private:
  static constexpr int kSide = kChunkWidth + 2;
  static constexpr size_t kCells = static_cast<size_t>(kSide) * kSide * kChunkHeight;

  static size_t index(int x, int y, int z) {
    return static_cast<size_t>(x + 1) + kSide * (static_cast<size_t>(z + 1) + kSide * y);
  }
  // Which of the 3x3 chunks (x, z) falls in, 4 being this one.
  static int region(int x, int z) {
    auto third = [](int v, int size) { return v < 0 ? 0 : v < size ? 1 : 2; };
    return third(x, kChunkWidth) + 3 * third(z, kChunkDepth);
  }

  // Copies the part of `c`, the chunk at (dx, dz) from this one, that the
  // border holds: all of it for this chunk, one row or column for the rest.
  void copy(const Chunk &c, int dx, int dz) {
    const int x0 = dx < 0 ? kChunkWidth - 1 : 0, x1 = dx > 0 ? 0 : kChunkWidth - 1;
    const int z0 = dz < 0 ? kChunkDepth - 1 : 0, z1 = dz > 0 ? 0 : kChunkDepth - 1;
    const size_t n = x1 - x0 + 1;
    std::lock_guard lock(c.data_mutex);
    for (int y = 0; y < kChunkHeight; ++y)
      for (int z = z0; z <= z1; ++z) {
        const size_t from = x0 + kChunkWidth * (z + static_cast<size_t>(kChunkDepth) * y);
        const size_t to = index(x0 + dx * kChunkWidth, y, z + dz * kChunkDepth);
        std::memcpy(&blocks[to], c.blockData() + from, n * sizeof(BlockType));
        std::memcpy(&sky[to], c.skyLightData() + from, n);
        std::memcpy(&light[to], c.blockLightData() + from, n);
      }
  }

  bool layerEmpty(int y) const {
    for (int z = 0; z < kChunkDepth; ++z)
      for (int x = 0; x < kChunkWidth; ++x)
        if (at(x, y, z) != BlockType::AIR) return false;
    return true;
  }

  std::vector<BlockType> blocks;
  std::vector<uint8_t> sky, light;
  int top_ = -1;
  bool loaded[9] = {true, true, true, true, true, true, true, true, true};
};

// Packs a local position into int16, to 1/16 of a block.
inline int16_t packPos(float v) {
  return static_cast<int16_t>(std::lround(v * kPosScale));
}

struct MeshBuffers {
  std::vector<BlockVertex>& vertices;
  std::vector<unsigned int>& indices;
  std::vector<BlockVertex>& transparentVertices;
  std::vector<unsigned int>& transparentIndices;
};

// ─── Ambient Occlusion ─────────────────────────────────────────────────

// Returns true if the block at (x,y,z) should occlude for AO purposes.
// Opaque blocks occlude; transparent/air do not.
inline bool isAOSolid(const Area& area, int x, int y, int z) {
  BlockType b = area.block(x, y, z);
  return b != BlockType::AIR && !isTransparent(b) && !isLiquid(b) &&
         !isCutout(b);
}

// Computes AO level for a single vertex corner.
// side1, side2 = the two edge-adjacent blocks on the face plane
// corner = the diagonally-adjacent block
// Returns 0 (darkest) to 3 (brightest).
inline int vertexAO(bool side1, bool side2, bool corner) {
  if (side1 && side2) return 0;
  return 3 - (int(side1) + int(side2) + int(corner));
}

// Computes AO for all 4 corners of a face at block position (x,y,z).
// Returns {TL, TR, BR, BL} matching the vertex order in addQuad.
// The corner ordering must match the vertex positions emitted per face.
using AO4 = std::array<uint8_t, 4>;

AO4 computeFaceAO(const Area& area, int x, int y, int z, Face face) {
  // Water isn't shaded by what's round it: a slab beside a water wall would
  // darken its corners, smeared across the quad's two triangles as dark wedges.
  // Nor is lava, which glows.
  if (isLiquid(area.block(x, y, z))) return {{3, 3, 3, 3}};

  // For each face, we need to sample 8 neighbors on the face's plane.
  // The face plane is offset by the face normal from (x,y,z).
  // We define two tangent axes (a, b) on the face plane.
  // Neighbors are at: (-a,-b), (0,-b), (+a,-b), (-a,0), (+a,0), (-a,+b), (0,+b), (+a,+b)
  // For each corner, we pick the 2 edges + 1 corner.

  // Lambda to check solidity relative to face
  auto S = [&](int dx, int dy, int dz) -> bool {
    return isAOSolid(area, x + dx, y + dy, z + dz);
  };

  switch (face) {
    case Face::Top: { // +Y face: plane at y+1, tangent axes = x, z
      // Neighbors in the y+1 plane
      bool xn = S(-1, 1,  0); // -X edge
      bool xp = S( 1, 1,  0); // +X edge
      bool zn = S( 0, 1, -1); // -Z edge
      bool zp = S( 0, 1,  1); // +Z edge
      bool xnzn = S(-1, 1, -1);
      bool xpzn = S( 1, 1, -1);
      bool xpzp = S( 1, 1,  1);
      bool xnzp = S(-1, 1,  1);
      // Vertex order: TL(-x,-z), TR(+x,-z), BR(+x,+z), BL(-x,+z)
      return {{
        static_cast<uint8_t>(vertexAO(xn, zn, xnzn)),  // TL
        static_cast<uint8_t>(vertexAO(xp, zn, xpzn)),  // TR
        static_cast<uint8_t>(vertexAO(xp, zp, xpzp)),  // BR
        static_cast<uint8_t>(vertexAO(xn, zp, xnzp)),  // BL
      }};
    }
    case Face::Bottom: { // -Y face: plane at y-1
      bool xn = S(-1, -1,  0);
      bool xp = S( 1, -1,  0);
      bool zn = S( 0, -1, -1);
      bool zp = S( 0, -1,  1);
      bool xnzn = S(-1, -1, -1);
      bool xpzn = S( 1, -1, -1);
      bool xpzp = S( 1, -1,  1);
      bool xnzp = S(-1, -1,  1);
      // Vertex order: TL(-x,+z), TR(+x,+z), BR(+x,-z), BL(-x,-z)
      return {{
        static_cast<uint8_t>(vertexAO(xn, zp, xnzp)),  // TL
        static_cast<uint8_t>(vertexAO(xp, zp, xpzp)),  // TR
        static_cast<uint8_t>(vertexAO(xp, zn, xpzn)),  // BR
        static_cast<uint8_t>(vertexAO(xn, zn, xnzn)),  // BL
      }};
    }
    case Face::Front: { // +Z face: plane at z+1, tangent axes = x (horiz), y (vert)
      bool xn = S(-1, 0, 1);
      bool xp = S( 1, 0, 1);
      bool yn = S( 0,-1, 1);
      bool yp = S( 0, 1, 1);
      bool xnyp = S(-1, 1, 1);
      bool xpyp = S( 1, 1, 1);
      bool xpyn = S( 1,-1, 1);
      bool xnyn = S(-1,-1, 1);
      // Vertex order: TL(-x,+y), TR(+x,+y), BR(+x,-y), BL(-x,-y)
      return {{
        static_cast<uint8_t>(vertexAO(xn, yp, xnyp)),  // TL
        static_cast<uint8_t>(vertexAO(xp, yp, xpyp)),  // TR
        static_cast<uint8_t>(vertexAO(xp, yn, xpyn)),  // BR
        static_cast<uint8_t>(vertexAO(xn, yn, xnyn)),  // BL
      }};
    }
    case Face::Back: { // -Z face: plane at z-1
      bool xn = S(-1, 0, -1);
      bool xp = S( 1, 0, -1);
      bool yn = S( 0,-1, -1);
      bool yp = S( 0, 1, -1);
      bool xnyp = S(-1, 1, -1);
      bool xpyp = S( 1, 1, -1);
      bool xpyn = S( 1,-1, -1);
      bool xnyn = S(-1,-1, -1);
      // Vertex order: TL(+x,+y), TR(-x,+y), BR(-x,-y), BL(+x,-y)
      return {{
        static_cast<uint8_t>(vertexAO(xp, yp, xpyp)),  // TL
        static_cast<uint8_t>(vertexAO(xn, yp, xnyp)),  // TR
        static_cast<uint8_t>(vertexAO(xn, yn, xnyn)),  // BR
        static_cast<uint8_t>(vertexAO(xp, yn, xpyn)),  // BL
      }};
    }
    case Face::Right: { // +X face: plane at x+1, tangent axes = z (horiz), y (vert)
      bool zn = S(1, 0, -1);
      bool zp = S(1, 0,  1);
      bool yn = S(1,-1,  0);
      bool yp = S(1, 1,  0);
      bool znyp = S(1, 1, -1);
      bool zpyp = S(1, 1,  1);
      bool zpyn = S(1,-1,  1);
      bool znyn = S(1,-1, -1);
      // Vertex order: TL(-z,+y), TR(+z,+y), BR(+z,-y), BL(-z,-y)
      return {{
        static_cast<uint8_t>(vertexAO(zn, yp, znyp)),  // TL
        static_cast<uint8_t>(vertexAO(zp, yp, zpyp)),  // TR
        static_cast<uint8_t>(vertexAO(zp, yn, zpyn)),  // BR
        static_cast<uint8_t>(vertexAO(zn, yn, znyn)),  // BL
      }};
    }
    case Face::Left: { // -X face: plane at x-1
      bool zn = S(-1, 0, -1);
      bool zp = S(-1, 0,  1);
      bool yn = S(-1,-1,  0);
      bool yp = S(-1, 1,  0);
      bool znyp = S(-1, 1, -1);
      bool zpyp = S(-1, 1,  1);
      bool zpyn = S(-1,-1,  1);
      bool znyn = S(-1,-1, -1);
      // Vertex order: TL(+z,+y), TR(-z,+y), BR(-z,-y), BL(+z,-y)
      return {{
        static_cast<uint8_t>(vertexAO(zp, yp, zpyp)),  // TL
        static_cast<uint8_t>(vertexAO(zn, yp, znyp)),  // TR
        static_cast<uint8_t>(vertexAO(zn, yn, znyn)),  // BR
        static_cast<uint8_t>(vertexAO(zp, yn, zpyn)),  // BL
      }};
    }
  }
  return {{3, 3, 3, 3}}; // fallback: no occlusion
}

// A glow crystal grows away from the rock it's on: one with something solid
// above it and nothing below hangs from a ceiling, so its shards are drawn
// upside down (see addCrystal). Anything else points up.
bool crystalHangs(const Area& area, BlockType type, int x, int y, int z) {
  return type == BlockType::GLOW_CRYSTAL &&
         blocksMovement(area.block(x, y + 1, z)) &&
         !blocksMovement(area.block(x, y - 1, z));
}

void addQuad(MeshBuffers& buffers,
             int posX, int posY, int posZ,
             int sizeA, int sizeB,
             int tileX, int tileY,
             Face face,
             int16_t chunkWorldX, int16_t chunkWorldZ,
             bool transparent,
             uint8_t cutoutClass,
             const AO4& ao,
             uint8_t skyLight,
             uint8_t blockLight,
             bool flipV = false) {
  auto& vertices = transparent ? buffers.transparentVertices : buffers.vertices;
  auto& indices = transparent ? buffers.transparentIndices : buffers.indices;

  unsigned int start_index = static_cast<unsigned int>(vertices.size());
  // Pack block light (0-15) into the high bits of the faceId byte; faceId only
  // needs 3 bits (0-5), so bits[6:3] carry block light. Shader unpacks both.
  uint8_t faceId = static_cast<uint8_t>(static_cast<uint8_t>(face) |
                                        ((blockLight & 0xF) << 3));

  // Lambda to add a vertex with packed data.
  // ao byte packs: bits[1:0] = AO level (0-3), bits[5:2] = sky light (0-15),
  // bits[7:6] = cutout class.  The class travels per-vertex rather than as a
  // uniform because each leaf tile needs its own alpha threshold, and because a
  // global test would erase water (a uniform alpha 153 tile).
  const uint8_t cutoutBits = static_cast<uint8_t>((cutoutClass & 0x3) << 6);

  auto V = [&](float px, float py, float pz, uint8_t uvX, uint8_t uvY, uint8_t aoVal) {
    vertices.push_back({
      packPos(px), packPos(py), packPos(pz),
      faceId,
      static_cast<uint8_t>(tileX), static_cast<uint8_t>(tileY),
      uvX, static_cast<uint8_t>(flipV ? sizeB - uvY : uvY), // flipV: tile upside down
      static_cast<uint8_t>(cutoutBits | ((skyLight & 0xF) << 2) | (aoVal & 0x3)),
      chunkWorldX, chunkWorldZ
    });
  };

  // Blocks occupy [posX, posX+1] x [posY, posY+1] x [posZ, posZ+1] in world space,
  // matching the data/physics coordinate system exactly.
  switch (face) {
  case Face::Top:                                                           // +Y  (y = posY+1)
    V(posX,         posY + 1, posZ,         0, 0,         ao[0]); // TL
    V(posX + sizeA, posY + 1, posZ,         sizeA, 0,     ao[1]); // TR
    V(posX + sizeA, posY + 1, posZ + sizeB, sizeA, sizeB, ao[2]); // BR
    V(posX,         posY + 1, posZ + sizeB, 0, sizeB,     ao[3]); // BL
    break;

  case Face::Bottom:                                                        // -Y  (y = posY)
    V(posX,         posY, posZ + sizeB, 0, 0,         ao[0]); // TL
    V(posX + sizeA, posY, posZ + sizeB, sizeA, 0,     ao[1]); // TR
    V(posX + sizeA, posY, posZ,         sizeA, sizeB, ao[2]); // BR
    V(posX,         posY, posZ,         0, sizeB,     ao[3]); // BL
    break;

  case Face::Front:                                                         // +Z  (z = posZ+1)
    V(posX,         posY + sizeB, posZ + 1, 0, 0,         ao[0]); // TL
    V(posX + sizeA, posY + sizeB, posZ + 1, sizeA, 0,     ao[1]); // TR
    V(posX + sizeA, posY,         posZ + 1, sizeA, sizeB, ao[2]); // BR
    V(posX,         posY,         posZ + 1, 0, sizeB,     ao[3]); // BL
    break;

  case Face::Back:                                                          // -Z  (z = posZ)
    V(posX + sizeA, posY + sizeB, posZ, 0, 0,         ao[0]); // TL
    V(posX,         posY + sizeB, posZ, sizeA, 0,     ao[1]); // TR
    V(posX,         posY,         posZ, sizeA, sizeB, ao[2]); // BR
    V(posX + sizeA, posY,         posZ, 0, sizeB,     ao[3]); // BL
    break;

  case Face::Right:                                                         // +X  (x = posX+1)
    V(posX + 1, posY + sizeB, posZ,         0, 0,         ao[0]); // TL
    V(posX + 1, posY + sizeB, posZ + sizeA, sizeA, 0,     ao[1]); // TR
    V(posX + 1, posY,         posZ + sizeA, sizeA, sizeB, ao[2]); // BR
    V(posX + 1, posY,         posZ,         0, sizeB,     ao[3]); // BL
    break;

  case Face::Left:                                                          // -X  (x = posX)
    V(posX, posY + sizeB, posZ + sizeA, 0, 0,         ao[0]); // TL
    V(posX, posY + sizeB, posZ,         sizeA, 0,     ao[1]); // TR
    V(posX, posY,         posZ,         sizeA, sizeB, ao[2]); // BR
    V(posX, posY,         posZ + sizeA, 0, sizeB,     ao[3]); // BL
    break;
  }

  // Quad flip: choose the triangle diagonal that avoids AO interpolation artifacts.
  // When AO values differ across opposite corners, we flip the diagonal so the
  // brighter pair shares the triangle edge, preventing a dark seam artifact.
  bool flip = (ao[0] + ao[2]) < (ao[1] + ao[3]);

  // The base winding order differs between face groups to maintain CCW front-facing.
  // Left/Right faces use a different vertex arrangement, so their index order differs.
  switch (face) {
  case Face::Top:
  case Face::Bottom:
  case Face::Front:
  case Face::Back:
    if (!flip) {
      indices.push_back(start_index + 0);
      indices.push_back(start_index + 3);
      indices.push_back(start_index + 2);
      indices.push_back(start_index + 2);
      indices.push_back(start_index + 1);
      indices.push_back(start_index + 0);
    } else {
      indices.push_back(start_index + 1);
      indices.push_back(start_index + 0);
      indices.push_back(start_index + 3);
      indices.push_back(start_index + 3);
      indices.push_back(start_index + 2);
      indices.push_back(start_index + 1);
    }
    break;

  case Face::Left:
  case Face::Right:
    if (!flip) {
      indices.push_back(start_index + 0);
      indices.push_back(start_index + 1);
      indices.push_back(start_index + 2);
      indices.push_back(start_index + 2);
      indices.push_back(start_index + 3);
      indices.push_back(start_index + 0);
    } else {
      indices.push_back(start_index + 3);
      indices.push_back(start_index + 0);
      indices.push_back(start_index + 1);
      indices.push_back(start_index + 1);
      indices.push_back(start_index + 2);
      indices.push_back(start_index + 3);
    }
    break;
  }
}

// The tiles a box wears on each face.
struct BoxTiles {
  glm::ivec2 top, bottom, front, back, right, left;
};

// Each face's light, by light step (-x, +x, -y, +y, -z, +z; see
// kLightStepCount): usually all the cell's own.
struct BoxLight {
  uint8_t sky[kLightStepCount];
  uint8_t block[kLightStepCount];
  BoxLight(uint8_t s, uint8_t b) {
    std::fill(std::begin(sky), std::end(sky), s);
    std::fill(std::begin(block), std::end(block), b);
  }
};

// One face of a box, without AO, lit as `lit` has it for that side. Corners
// go in the order addQuad uses for each face, so the winding matches.
void addBoxFace(MeshBuffers &buffers, Face f, glm::ivec2 tile,
                const std::array<glm::vec3, 4> &corners, uint8_t cutout, int16_t chunkWorldX,
                int16_t chunkWorldZ, const BoxLight &lit, bool flipV = false) {
  const uint8_t cutoutBits = static_cast<uint8_t>((cutout & 0x3) << 6);
  int step = 0;
  switch (f) {
    case Face::Left:   step = 0; break;
    case Face::Right:  step = 1; break;
    case Face::Bottom: step = 2; break;
    case Face::Top:    step = 3; break;
    case Face::Back:   step = 4; break;
    case Face::Front:  step = 5; break;
  }
  const uint8_t light =
      static_cast<uint8_t>(cutoutBits | ((lit.sky[step] & 0xF) << 2) | 3);
  unsigned int start = static_cast<unsigned int>(buffers.vertices.size());
  const uint8_t faceId =
      static_cast<uint8_t>(static_cast<uint8_t>(f) | ((lit.block[step] & 0xF) << 3));
  const uint8_t uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  for (int i = 0; i < 4; ++i)
    buffers.vertices.push_back({packPos(corners[i].x), packPos(corners[i].y),
                                packPos(corners[i].z), faceId,
                                static_cast<uint8_t>(tile.x), static_cast<uint8_t>(tile.y),
                                uv[i][0], static_cast<uint8_t>(flipV ? 1 - uv[i][1] : uv[i][1]),
                                light, chunkWorldX, chunkWorldZ});
  const bool sideways = f == Face::Left || f == Face::Right;
  const unsigned int order[2][6] = {{0, 3, 2, 2, 1, 0}, {0, 1, 2, 2, 3, 0}};
  for (unsigned int k : order[sideways]) buffers.indices.push_back(start + k);
}

// The corners of a box's face, in addBoxFace's order.
std::array<glm::vec3, 4> boxFace(Face f, glm::vec3 lo, glm::vec3 hi) {
  switch (f) {
    case Face::Top:
      return {{{lo.x, hi.y, lo.z}, {hi.x, hi.y, lo.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}}};
    case Face::Bottom:
      return {{{lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, lo.y, lo.z}, {lo.x, lo.y, lo.z}}};
    case Face::Front:
      return {{{lo.x, hi.y, hi.z}, {hi.x, hi.y, hi.z}, {hi.x, lo.y, hi.z}, {lo.x, lo.y, hi.z}}};
    case Face::Back:
      return {{{hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z}, {lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}}};
    case Face::Right:
      return {{{hi.x, hi.y, lo.z}, {hi.x, hi.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, lo.y, lo.z}}};
    case Face::Left:
    default:
      return {{{lo.x, hi.y, hi.z}, {lo.x, hi.y, lo.z}, {lo.x, lo.y, lo.z}, {lo.x, lo.y, hi.z}}};
  }
}

// A box inside a cell (doors, beds): all six faces, lit by the cell itself
// (light gets into the cell, since these don't fill it) unless `lit` says
// otherwise, and without AO.
void addBox(MeshBuffers &buffers, glm::vec3 lo, glm::vec3 hi, const BoxTiles &tiles,
            uint8_t cutout, int16_t chunkWorldX, int16_t chunkWorldZ, const BoxLight &lit) {
  auto face = [&](Face f, glm::ivec2 tile, const std::array<glm::vec3, 4> &corners) {
    addBoxFace(buffers, f, tile, corners, cutout, chunkWorldX, chunkWorldZ, lit);
  };

  face(Face::Top, tiles.top,
       {{{lo.x, hi.y, lo.z}, {hi.x, hi.y, lo.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}}});
  face(Face::Bottom, tiles.bottom,
       {{{lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, lo.y, lo.z}, {lo.x, lo.y, lo.z}}});
  face(Face::Front, tiles.front,
       {{{lo.x, hi.y, hi.z}, {hi.x, hi.y, hi.z}, {hi.x, lo.y, hi.z}, {lo.x, lo.y, hi.z}}});
  face(Face::Back, tiles.back,
       {{{hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z}, {lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}}});
  face(Face::Right, tiles.right,
       {{{hi.x, hi.y, lo.z}, {hi.x, hi.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, lo.y, lo.z}}});
  face(Face::Left, tiles.left,
       {{{lo.x, hi.y, hi.z}, {lo.x, hi.y, lo.z}, {lo.x, lo.y, lo.z}, {lo.x, lo.y, hi.z}}});
}

void addBox(MeshBuffers &buffers, glm::vec3 lo, glm::vec3 hi, const BoxTiles &tiles,
            uint8_t cutout, int16_t chunkWorldX, int16_t chunkWorldZ, uint8_t skyLight,
            uint8_t blockLight) {
  addBox(buffers, lo, hi, tiles, cutout, chunkWorldX, chunkWorldZ, BoxLight(skyLight, blockLight));
}

// Lava or water, by the liquid a cell holds: so lava's corners ask only
// lava, and water's only water.
bool sameLiquid(BlockType kind, BlockType b) { return isLava(kind) ? isLava(b) : isWater(b); }

// How high a liquid's surface stands at a corner of a cell: the corner where
// the four cells x-1..x, z-1..z (at height y) meet. Every cell round a corner
// gets the same answer, so neighbouring cells meet edge to edge and a flow
// slopes down from its source instead of stepping. The surfaces averaged: a
// cell with more of it over it (a fall pouring in) as full, a source counted
// several times so a pool stays level to its edge, and anything open as
// nothing, so a flow's rim runs down to the ground. A solid block doesn't
// count. Still water fills its cell to the top, so a corner it touches (or
// the water a slab in it holds) is at the top: a flow runs on from it level.
float liquidCorner(const Area &area, BlockType kind, int x, int y, int z) {
  constexpr float kSourceWeight = 4.0f;
  const bool water = isWater(kind);
  auto blockAt = [&](int bx, int by, int bz) { return area.block(bx, by, bz); };
  float sum = 0.0f, weight = 0.0f;
  for (int dz = -1; dz <= 0; ++dz)
    for (int dx = -1; dx <= 0; ++dx) {
      const BlockType b = area.block(x + dx, y, z + dz, BlockType::STONE);
      if (water && (b == BlockType::WATER || halfShapeWet(blockAt, x + dx, y, z + dz)))
        return 1.0f;
      if (sameLiquid(kind, b)) {
        const bool covered = sameLiquid(kind, area.block(x + dx, y + 1, z + dz));
        const float w = b == BlockType::LAVA ? kSourceWeight : 1.0f;
        sum += (covered ? 1.0f : water ? waterHeight(b) : lavaHeight(b)) * w;
        weight += w;
      } else if (shouldRenderFace(BlockType::STONE, b)) {
        weight += 1.0f; // open: counts as a surface on the floor
      }
    }
  // Never flat on the floor: a sliver, at least, of every cell shows.
  return std::max(sum / weight, 1.0f / kPosScale);
}

// Lava, or flowing water: a cell filled to its corners' heights
// (liquidCorner), its top sloping between them; full, under more of it. It
// shows a face toward anything open. The same liquid beside it meets it at
// the same corners, so no face there, but for a fall: it shows its side down
// to where the liquid beside it stands, so it pours in. Lava is lit by
// block.frag itself; water goes in the blended pass, lit by its cell.
void addLiquid(MeshBuffers &buffers, const Area &area, int x, int y, int z, BlockType type,
               int16_t chunkWorldX, int16_t chunkWorldZ) {
  const bool water = isWater(type);
  auto same = [&](BlockType b) { return sameLiquid(type, b); };
  const bool covered = same(area.block(x, y + 1, z));
  // The surface at a corner of the cell, by world x and z.
  float corner[2][2];
  for (int cz = 0; cz < 2; ++cz)
    for (int cx = 0; cx < 2; ++cx)
      corner[cz][cx] = covered ? 1.0f : liquidCorner(area, type, x + cx, y, z + cz);
  // Raise a face's top corners (those at the cell's top) to the surface.
  auto slope = [&](std::array<glm::vec3, 4> c) {
    for (glm::vec3 &p : c)
      if (p.y > float(y) + 0.5f)
        p.y = float(y) + corner[int(p.z) - z][int(p.x) - x];
    return c;
  };
  const glm::vec3 lo(x, y, z), hi = lo + glm::vec3(1.0f);
  const BlockTexture &tiles = block_data.at(type);
  const BoxLight lit = water ? BoxLight(area.skyLight(x, y, z), area.blockLight(x, y, z))
                             : BoxLight(15, 15); // ignored: lava lights itself
  auto blockAt = [&](int bx, int by, int bz) { return area.block(bx, by, bz); };
  auto open = [&](int nx, int ny, int nz) { // nothing there to hide a face
    const BlockType b = area.block(nx, ny, nz, BlockType::STONE);
    if (water && halfShapeWet(blockAt, nx, ny, nz)) return false;
    return !same(b) && shouldRenderFace(BlockType::STONE, b);
  };
  MeshBuffers blended{buffers.transparentVertices, buffers.transparentIndices,
                      buffers.transparentVertices, buffers.transparentIndices};
  MeshBuffers &out = water ? blended : buffers;
  auto face = [&](Face f, const std::array<glm::vec3, 4> &corners) {
    const glm::ivec2 tile = f == Face::Top ? tiles.top : f == Face::Bottom ? tiles.bottom : tiles.side;
    addBoxFace(out, f, tile, corners, kCutoutNone, chunkWorldX, chunkWorldZ, lit);
  };
  if (!covered) face(Face::Top, slope(boxFace(Face::Top, lo, hi)));
  if (open(x, y - 1, z)) face(Face::Bottom, boxFace(Face::Bottom, lo, hi));
  const struct { Face face; glm::ivec3 step; } sides[] = {
      {Face::Front, {0, 0, 1}}, {Face::Back, {0, 0, -1}},
      {Face::Right, {1, 0, 0}}, {Face::Left, {-1, 0, 0}}};
  for (const auto &[f, step] : sides) {
    const int nx = x + step.x, nz = z + step.z;
    const BlockType n = area.block(nx, y, nz);
    if (open(nx, y, nz)) {
      face(f, slope(boxFace(f, lo, hi)));
    } else if (covered && same(n) && n != BlockType::WATER && !same(area.block(nx, y + 1, nz))) {
      // A fall beside a flow with an open top: from that flow's surface up.
      auto c = slope(boxFace(f, lo, hi));
      for (glm::vec3 &p : c)
        if (p.y < float(y) + 0.5f) p.y = float(y) + liquidCorner(area, type, int(p.x), y, int(p.z));
      face(f, c);
    }
  }
}

// Light for a box of a door, slab or stair (`box`, in cell space): a face on a
// side the block covers (lightWalls) is lit from the cell beyond it, since no
// light crosses that side; so a closed door is dark outside a lit room, and a
// slab roof's top is lit by the sky. Other faces are lit by the cell's own.
template <class LightAt>
BoxLight wallLight(BlockType type, const DoorBox &box, uint8_t sky, uint8_t lit,
                   LightAt &&beyond) {
  BoxLight out(sky, lit);
  const uint8_t walls = lightWalls(type);
  for (int d = 0; d < kLightStepCount; ++d) {
    const int axis = d / 2;
    const bool onSide = d % 2 ? box.hi[axis] >= 1.0f : box.lo[axis] <= 0.0f;
    if (!((walls >> d) & 1) || !onSide) continue;
    glm::ivec3 step(0);
    step[axis] = d % 2 ? 1 : -1;
    const auto [s, b] = beyond(step);
    out.sky[d] = s;
    out.block[d] = b;
  }
  return out;
}

// A door: its panel, a thin box. The two big faces wear the half's tile; the
// thin edges, the edge tile.
template <class LightAt>
void addDoor(MeshBuffers &buffers, int x, int y, int z, BlockType type,
             int16_t chunkWorldX, int16_t chunkWorldZ, uint8_t skyLight, uint8_t blockLight,
             LightAt &&beyond) {
  const DoorBox box = doorPanel(type);
  const glm::vec3 lo = glm::vec3(x, y, z) + box.lo, hi = glm::vec3(x, y, z) + box.hi;
  const BlockTexture &tex = block_data.at(type);
  const glm::vec3 size = hi - lo;
  auto tileFor = [&](float w) { return w > 0.5f ? tex.side : tex.top; };
  const glm::ivec2 xs = tileFor(size.x), zs = tileFor(size.z);
  addBox(buffers, lo, hi, {tex.top, tex.bottom, xs, xs, zs, zs}, cutoutClass(type),
         chunkWorldX, chunkWorldZ, wallLight(type, box, skyLight, blockLight, beyond));
}

// A bed half: a wooden frame with a blanket on it, and at the head a pillow
// at the far end. The boxes are laid out for a bed facing north (head at
// -Z) and turned to the bed's facing.
void addBed(MeshBuffers &buffers, int x, int y, int z, BlockType type,
            int16_t chunkWorldX, int16_t chunkWorldZ, uint8_t skyLight, uint8_t blockLight) {
  constexpr float s = 1.0f / 16.0f;
  constexpr float frame_top = 5 * s;
  const glm::ivec2 frame = kBedFrameTile, pillow = kBedPillowTile;
  const glm::ivec2 blanket = bedBlanketTile(bedColour(type));
  const DoorFacing facing = bedFacing(type);

  // (x, z) in a north-facing cell to the same point in this bed's cell.
  auto turn = [&](float u, float v) -> glm::vec2 {
    switch (facing) {
      case DoorFacing::North: return {u, v};
      case DoorFacing::South: return {1 - u, 1 - v};
      case DoorFacing::East:  return {1 - v, u};
      case DoorFacing::West:
      default:                return {v, 1 - u};
    }
  };
  auto box = [&](glm::vec3 lo, glm::vec3 hi, const BoxTiles &tiles) {
    glm::vec2 a = turn(lo.x, lo.z), b = turn(hi.x, hi.z);
    glm::vec3 cell(x, y, z);
    addBox(buffers, cell + glm::vec3(std::min(a.x, b.x), lo.y, std::min(a.y, b.y)),
           cell + glm::vec3(std::max(a.x, b.x), hi.y, std::max(a.y, b.y)), tiles, kCutoutNone,
           chunkWorldX, chunkWorldZ, skyLight, blockLight);
  };
  const BoxTiles wood{frame, frame, frame, frame, frame, frame};
  const BoxTiles cover{blanket, frame, blanket, blanket, blanket, blanket};
  const BoxTiles plump{pillow, pillow, pillow, pillow, pillow, pillow};

  box({0, 0, 0}, {1, frame_top, 1}, wood);
  if (!bedHead(type)) {
    box({0, frame_top, 0}, {1, kBedHeight, 1}, cover);
  } else {
    box({0, frame_top, 8 * s}, {1, kBedHeight, 1}, cover);
    box({s, frame_top, s}, {1 - s, kBedHeight, 8 * s}, plump);
  }
}

// A crop or a wild plant: four flat planes in a # across the cell, so plants
// side by side never share a face and a field can be seen into. Each plane is
// a box with no thickness: its front and back faces are the plant seen from
// either side.
void addCrop(MeshBuffers &buffers, int x, int y, int z, BlockType type,
             int16_t chunkWorldX, int16_t chunkWorldZ, uint8_t skyLight, uint8_t blockLight) {
  const glm::ivec2 plant = block_data.at(type).side;
  const BoxTiles tiles{kCropTopTile, kCropTopTile, plant, plant, plant, plant};
  const glm::vec3 cell(x, y, z);
  for (float at : {4.0f / 16.0f, 12.0f / 16.0f}) {
    addBox(buffers, cell + glm::vec3(0, 0, at), cell + glm::vec3(1, 1, at), tiles,
           cutoutClass(type), chunkWorldX, chunkWorldZ, skyLight, blockLight);
    addBox(buffers, cell + glm::vec3(at, 0, 0), cell + glm::vec3(at, 1, 1), tiles,
           cutoutClass(type), chunkWorldX, chunkWorldZ, skyLight, blockLight);
  }
}

// A glow crystal: the shards on four flat planes in a # across the cell, as a
// plant is drawn, so there's no flat end to it. They point away from the rock
// it grows on: upside down when it hangs.
void addCrystal(MeshBuffers &buffers, const Area &area, int x, int y, int z, BlockType type,
                int16_t chunkWorldX, int16_t chunkWorldZ, uint8_t skyLight, uint8_t blockLight) {
  const glm::ivec2 shards = block_data.at(type).side;
  const bool hangs = crystalHangs(area, type, x, y, z);
  const BoxLight lit(skyLight, blockLight);
  const glm::vec3 cell(x, y, z);
  auto plane = [&](glm::vec3 lo, glm::vec3 hi, Face a, Face b) {
    for (Face f : {a, b})
      addBoxFace(buffers, f, shards, boxFace(f, cell + lo, cell + hi), cutoutClass(type),
                 chunkWorldX, chunkWorldZ, lit, hangs);
  };
  for (float at : {4.0f / 16.0f, 12.0f / 16.0f}) {
    plane({0, 0, at}, {1, 1, at}, Face::Front, Face::Back);
    plane({at, 0, 0}, {at, 1, 1}, Face::Right, Face::Left);
  }
}

// A torch: two flat planes crossed through the middle of the cell, wearing
// the stick-and-flame tile. One on a wall stands against it, a little higher.
void addTorch(MeshBuffers &buffers, int x, int y, int z, BlockType type,
              int16_t chunkWorldX, int16_t chunkWorldZ, uint8_t skyLight, uint8_t blockLight) {
  const glm::ivec2 tile = block_data.at(type).side;
  const BoxTiles tiles{kCropTopTile, kCropTopTile, tile, tile, tile, tile};
  const glm::ivec3 wall = torchSupport(type);
  glm::vec3 base(x, y, z);
  if (wall.y == 0) base += glm::vec3(wall) * 0.35f + glm::vec3(0.0f, 0.2f, 0.0f);
  addBox(buffers, base + glm::vec3(0, 0, 0.5f), base + glm::vec3(1, 1, 0.5f), tiles,
         cutoutClass(type), chunkWorldX, chunkWorldZ, skyLight, blockLight);
  addBox(buffers, base + glm::vec3(0.5f, 0, 0), base + glm::vec3(0.5f, 1, 1), tiles,
         cutoutClass(type), chunkWorldX, chunkWorldZ, skyLight, blockLight);
}

// A cactus: a box a little inside its cell, so a stack of them shows ridges.
void addCactus(MeshBuffers &buffers, int x, int y, int z, BlockType type,
               int16_t chunkWorldX, int16_t chunkWorldZ, uint8_t skyLight, uint8_t blockLight) {
  constexpr float s = 1.0f / 16.0f;
  const BlockTexture &tex = block_data.at(type);
  const glm::vec3 cell(x, y, z);
  addBox(buffers, cell + glm::vec3(s, 0, s), cell + glm::vec3(1 - s, 1, 1 - s),
         {tex.top, tex.top, tex.side, tex.side, tex.side, tex.side}, kCutoutNone, chunkWorldX,
         chunkWorldZ, skyLight, blockLight);
}

// A lily pad: a leaf lying flat just over the water's surface (the top of
// the cell below), seen from above and from under the water.
void addLilyPad(MeshBuffers &buffers, int x, int y, int z, BlockType type,
                int16_t chunkWorldX, int16_t chunkWorldZ, uint8_t skyLight, uint8_t blockLight) {
  const glm::ivec2 pad = block_data.at(type).top;
  const BoxLight lit(skyLight, blockLight);
  const glm::vec3 lo(x, y + kLilyPadLift, z), hi(x + 1, y + kLilyPadLift, z + 1);
  for (Face f : {Face::Top, Face::Bottom})
    addBoxFace(buffers, f, pad, boxFace(f, lo, hi), cutoutClass(type), chunkWorldX, chunkWorldZ,
               lit);
}

// A cake: a low round of sponge, with the eaten slices gone from its +X
// end, which shows the inside where it's been cut.
void addCake(MeshBuffers &buffers, int x, int y, int z, BlockType type,
             int16_t chunkWorldX, int16_t chunkWorldZ, uint8_t skyLight, uint8_t blockLight) {
  constexpr float s = 1.0f / 16.0f;
  const BlockTexture &tex = block_data.at(type); // bottom holds the cut
  const int slices = cakeSlices(type);
  const float end = s + 14 * s * static_cast<float>(slices) / kCakeSlices;
  const glm::ivec2 cut = slices < kCakeSlices ? tex.bottom : tex.side;
  const glm::vec3 cell(x, y, z);
  addBox(buffers, cell + glm::vec3(s, 0, s), cell + glm::vec3(end, kCakeHeight, 1 - s),
         {tex.top, tex.side, tex.side, tex.side, cut, tex.side}, kCutoutNone, chunkWorldX,
         chunkWorldZ, skyLight, blockLight);
}

// A slab or a stair: its solid boxes (blockBoxes), in its material's tiles.
// A half-height side shows the whole tile, squeezed, as a bed's does.
template <class LightAt>
void addShape(MeshBuffers &buffers, int x, int y, int z, BlockType type,
              int16_t chunkWorldX, int16_t chunkWorldZ, uint8_t skyLight, uint8_t blockLight,
              LightAt &&beyond) {
  const BlockTexture &tex = block_data.at(type);
  const BoxTiles tiles{tex.top, tex.bottom, tex.side, tex.side, tex.side, tex.side};
  const glm::vec3 cell(x, y, z);
  for (const DoorBox &box : blockBoxes(type))
    addBox(buffers, cell + box.lo, cell + box.hi, tiles, kCutoutNone, chunkWorldX, chunkWorldZ,
           wallLight(type, box, skyLight, blockLight, beyond));
}

// A fence: a post, and two rails out to each side it joins (`around`, the
// blocks beside it N E S W). Drawn a block tall; it stops bodies higher.
void addFence(MeshBuffers &buffers, int x, int y, int z, BlockType type,
              const BlockType (&around)[4], int16_t chunkWorldX, int16_t chunkWorldZ,
              uint8_t skyLight, uint8_t blockLight) {
  constexpr float s = 1.0f / 16.0f;
  const glm::ivec2 t = block_data.at(type).side;
  const BoxTiles tiles{t, t, t, t, t, t};
  const glm::vec3 cell(x, y, z);
  auto box = [&](glm::vec3 lo, glm::vec3 hi) {
    addBox(buffers, cell + lo, cell + hi, tiles, kCutoutNone, chunkWorldX, chunkWorldZ, skyLight,
           blockLight);
  };
  box({kFencePostLo, 0, kFencePostLo}, {kFencePostHi, 1, kFencePostHi});
  for (int i = 0; i < 4; ++i) {
    if (!fenceJoins(around[i], kSides[i])) continue;
    for (float y0 : {6 * s, 12 * s}) {
      const float y1 = y0 + 3 * s;
      switch (i) {
        case 0: box({kFenceRailLo, y0, 0}, {kFenceRailHi, y1, kFencePostLo}); break;
        case 1: box({kFencePostHi, y0, kFenceRailLo}, {1, y1, kFenceRailHi}); break;
        case 2: box({kFenceRailLo, y0, kFencePostHi}, {kFenceRailHi, y1, 1}); break;
        default: box({0, y0, kFenceRailLo}, {kFencePostLo, y1, kFenceRailHi}); break;
      }
    }
  }
}

// The gate: a post at each end of its line and, shut, two rails and an
// upright between them; open, each half swung back off its post. Laid out
// along X, then turned for a gate along Z.
void addGate(MeshBuffers &buffers, int x, int y, int z, BlockType type, int16_t chunkWorldX,
             int16_t chunkWorldZ, uint8_t skyLight, uint8_t blockLight) {
  constexpr float s = 1.0f / 16.0f;
  const glm::ivec2 t = block_data.at(type).side;
  const BoxTiles tiles{t, t, t, t, t, t};
  const glm::vec3 cell(x, y, z);
  const bool along_x = gateAlongX(type);
  auto box = [&](glm::vec3 lo, glm::vec3 hi) {
    if (!along_x) { // swap x and z
      lo = {lo.z, lo.y, lo.x};
      hi = {hi.z, hi.y, hi.x};
    }
    addBox(buffers, cell + lo, cell + hi, tiles, kCutoutNone, chunkWorldX, chunkWorldZ, skyLight,
           blockLight);
  };
  const float lo = kFenceRailLo, hi = kFenceRailHi;
  box({0, 0, lo}, {2 * s, 1, hi}); // posts
  box({14 * s, 0, lo}, {1, 1, hi});
  for (float y0 : {6 * s, 12 * s}) {
    const float y1 = y0 + 3 * s;
    if (!gateOpen(type)) {
      box({2 * s, y0, lo}, {14 * s, y1, hi});
    } else {
      box({0, y0, hi}, {2 * s, y1, hi + 6 * s});
      box({14 * s, y0, hi}, {1, y1, hi + 6 * s});
    }
  }
  if (!gateOpen(type)) box({7 * s, 6 * s, lo}, {9 * s, 15 * s, hi});
}

// A ladder: a thin panel against the block it hangs on, see-through between
// its rungs.
void addLadder(MeshBuffers &buffers, int x, int y, int z, BlockType type, int16_t chunkWorldX,
               int16_t chunkWorldZ, uint8_t skyLight, uint8_t blockLight) {
  constexpr float near = 0.01f, far = 1.0f / 16.0f;
  const glm::ivec2 t = block_data.at(type).side;
  const glm::ivec3 wall = ladderSupport(type);
  glm::vec3 lo(0.0f), hi(1.0f);
  if (wall.z < 0) { lo.z = near; hi.z = far; }
  else if (wall.z > 0) { lo.z = 1 - far; hi.z = 1 - near; }
  else if (wall.x > 0) { lo.x = 1 - far; hi.x = 1 - near; }
  else { lo.x = near; hi.x = far; }
  const glm::vec3 cell(x, y, z);
  addBox(buffers, cell + lo, cell + hi, {t, t, t, t, t, t}, cutoutClass(type), chunkWorldX,
         chunkWorldZ, skyLight, blockLight);
}

} // namespace

ChunkMesh::ChunkMesh() {
  // GL objects created lazily in upload() on main thread
}

ChunkMesh::~ChunkMesh() {
  if (VAO) glDeleteVertexArrays(1, &VAO);
  if (VBO) glDeleteBuffers(1, &VBO);
  if (EBO) glDeleteBuffers(1, &EBO);
  if (transparentVAO) glDeleteVertexArrays(1, &transparentVAO);
  if (transparentVBO) glDeleteBuffers(1, &transparentVBO);
  if (transparentEBO) glDeleteBuffers(1, &transparentEBO);
}

void ChunkMesh::generateCPU(World *world, const Chunk &chunk,
                            TextureManager &) {
  const Area area(world, chunk);
  // Above the highest block there is only air, which has no faces.
  const int top = area.top();
  cpuReady = false;
  // gpuUploaded intentionally NOT reset — old GPU buffers keep rendering
  // while this CPU rebuild runs; upload() will overwrite them in-place.
  vertices.clear();
  indices.clear();
  transparentVertices.clear();
  transparentIndices.clear();

  // Compute chunk world offset for batch rendering
  const int16_t chunkWorldX = static_cast<int16_t>(chunk.getPos().x * kChunkWidth);
  const int16_t chunkWorldZ = static_cast<int16_t>(chunk.getPos().y * kChunkDepth);

  MeshBuffers buffers{vertices, indices, transparentVertices, transparentIndices};

  // A slab or a stair in water: the water fills the half it leaves
  // (halfShapeWet, as the Game has it). Otherwise one put in the top layer of
  // the sea would leave a dry pocket walled with water.
  auto blockAt = [&](int x, int y, int z) { return area.block(x, y, z); };
  auto wet = [&](int x, int y, int z) { return halfShapeWet(blockAt, x, y, z); };
  // Water there: a liquid, or the half a slab or a stair in water leaves.
  auto watery = [&](int x, int y, int z, BlockType unloaded = BlockType::AIR) {
    return isWater(area.block(x, y, z, unloaded)) || wet(x, y, z);
  };

  // Side faces. Water shows one toward open air (a cave pool's rim, a hole
  // dug in the sea) and toward a cell at the surface that doesn't fill its
  // space (a plant, a fence), which is dry above whatever is in it.
  // Never toward land, more water or a slab in the water, nor toward such a
  // cell under the surface (coral on the seabed would be boxed in), nor
  // toward a chunk that hasn't loaded (it would wall off the sea at the edge
  // of view until it did).
  auto sideShows = [&](BlockType type, int nx, int ny, int nz) {
    if (!isWater(type)) return shouldRenderFace(type, area.block(nx, ny, nz));
    BlockType n = area.block(nx, ny, nz, BlockType::WATER);
    if (n == BlockType::AIR) return true;
    if (isWater(n) || !shouldRenderFace(BlockType::STONE, n)) return false;
    if (wet(nx, ny, nz)) return false;
    return !watery(nx, ny + 1, nz, BlockType::WATER);
  };
  // Top faces: water's none under a slab in the water, which carries it on.
  auto topShows = [&](BlockType type, int x, int y, int z) {
    if (!shouldRenderFace(type, area.block(x, y + 1, z))) return false;
    return !isWater(type) || !wet(x, y + 1, z);
  };

  // Front face (+Z)
  for (int z = 0; z < kChunkDepth; ++z) {
    bool mask[kChunkWidth][kChunkHeight] = {false};
    for (int y = 0; y <= top; ++y) {
      for (int x = 0; x < kChunkWidth; ++x) {
        if (mask[x][y]) continue;

        BlockType type = area.at(x, y, z);
        if (type == BlockType::AIR || hasOwnShape(type))
          continue; // addDoor, addBed, addCrop

        if (sideShows(type, x, y, z + 1)) {
          const auto &tex = block_data.at(type);
          AO4 ao = computeFaceAO(area, x, y, z, Face::Front);
          uint8_t skyLight = area.skyLight(x, y, z + 1);
          uint8_t blockLight = area.blockLight(x, y, z + 1);

          int width = 1;
          while (x + width < kChunkWidth && !mask[x + width][y] &&
                 area.safeAt(x + width, y, z) == type &&
                 sideShows(type, x + width, y, z + 1) &&
                 area.skyLight(x + width, y, z + 1) == skyLight &&
                 area.blockLight(x + width, y, z + 1) == blockLight &&
                 computeFaceAO(area, x + width, y, z, Face::Front) == ao) {
            width++;
          }

          int height = 1;
          bool can_expand = true;
          while (y + height < kChunkHeight && can_expand) {
            for (int i = 0; i < width; ++i) {
              if (mask[x + i][y + height] ||
                  area.safeAt(x + i, y + height, z) != type ||
                  !sideShows(type, x + i, y + height, z + 1) ||
                  area.skyLight(x + i, y + height, z + 1) != skyLight ||
                  area.blockLight(x + i, y + height, z + 1) != blockLight ||
                  computeFaceAO(area, x + i, y + height, z, Face::Front) != ao) {
                can_expand = false;
                break;
              }
            }
            if (can_expand) height++;
          }

          for (int i = 0; i < height; ++i)
            for (int j = 0; j < width; ++j)
              mask[x + j][y + i] = true;

          addQuad(buffers, x, y, z, width, height,
                  tex.side.x, tex.side.y, Face::Front, chunkWorldX, chunkWorldZ,
                  isTransparent(type), cutoutClass(type), ao, skyLight, blockLight);
        }
      }
    }
  }

  // Back face (-Z)
  for (int z = kChunkDepth - 1; z >= 0; --z) {
    bool mask[kChunkWidth][kChunkHeight] = {false};
    for (int y = 0; y <= top; ++y) {
      for (int x = 0; x < kChunkWidth; ++x) {
        if (mask[x][y]) continue;

        BlockType type = area.at(x, y, z);
        if (type == BlockType::AIR || hasOwnShape(type))
          continue; // addDoor, addBed, addCrop

        if (sideShows(type, x, y, z - 1)) {
          const auto &tex = block_data.at(type);
          AO4 ao = computeFaceAO(area, x, y, z, Face::Back);
          uint8_t skyLight = area.skyLight(x, y, z - 1);
          uint8_t blockLight = area.blockLight(x, y, z - 1);

          int width = 1;
          while (x + width < kChunkWidth && !mask[x + width][y] &&
                 area.safeAt(x + width, y, z) == type &&
                 sideShows(type, x + width, y, z - 1) &&
                 area.skyLight(x + width, y, z - 1) == skyLight &&
                 area.blockLight(x + width, y, z - 1) == blockLight &&
                 computeFaceAO(area, x + width, y, z, Face::Back) == ao) {
            width++;
          }

          int height = 1;
          bool can_expand = true;
          while (y + height < kChunkHeight && can_expand) {
            for (int i = 0; i < width; ++i) {
              if (mask[x + i][y + height] ||
                  area.safeAt(x + i, y + height, z) != type ||
                  !sideShows(type, x + i, y + height, z - 1) ||
                  area.skyLight(x + i, y + height, z - 1) != skyLight ||
                  area.blockLight(x + i, y + height, z - 1) != blockLight ||
                  computeFaceAO(area, x + i, y + height, z, Face::Back) != ao) {
                can_expand = false;
                break;
              }
            }
            if (can_expand) height++;
          }

          for (int i = 0; i < height; ++i)
            for (int j = 0; j < width; ++j)
              mask[x + j][y + i] = true;

          addQuad(buffers, x, y, z, width, height,
                  tex.side.x, tex.side.y, Face::Back, chunkWorldX, chunkWorldZ,
                  isTransparent(type), cutoutClass(type), ao, skyLight, blockLight);
        }
      }
    }
  }

  // Top face (+Y)
  for (int y = 0; y <= top; ++y) {
    bool mask[kChunkDepth][kChunkWidth] = {false};
    for (int z = 0; z < kChunkDepth; ++z) {
      for (int x = 0; x < kChunkWidth; ++x) {
        if (mask[z][x]) continue;

        BlockType type = area.at(x, y, z);
        if (type == BlockType::AIR || hasOwnShape(type))
          continue; // addDoor, addBed, addCrop

        BlockType neighbor = area.block(x, y + 1, z);
        if (topShows(type, x, y, z)) {
          const auto &tex = block_data.at(type);
          AO4 ao = computeFaceAO(area, x, y, z, Face::Top);
          uint8_t skyLight = area.skyLight(x, y + 1, z);
          uint8_t blockLight = area.blockLight(x, y + 1, z);

          int width = 1;
          while (x + width < kChunkWidth && !mask[z][x + width] &&
                 area.safeAt(x + width, y, z) == type &&
                 topShows(type, x + width, y, z) &&
                 area.skyLight(x + width, y + 1, z) == skyLight &&
                 area.blockLight(x + width, y + 1, z) == blockLight &&
                 computeFaceAO(area, x + width, y, z, Face::Top) == ao) {
            width++;
          }

          int depth = 1;
          bool can_expand = true;
          while (z + depth < kChunkDepth && can_expand) {
            for (int i = 0; i < width; ++i) {
              if (mask[z + depth][x + i] ||
                  area.safeAt(x + i, y, z + depth) != type ||
                  !topShows(type, x + i, y, z + depth) ||
                  area.skyLight(x + i, y + 1, z + depth) != skyLight ||
                  area.blockLight(x + i, y + 1, z + depth) != blockLight ||
                  computeFaceAO(area, x + i, y, z + depth, Face::Top) != ao) {
                can_expand = false;
                break;
              }
            }
            if (can_expand) depth++;
          }

          for (int i = 0; i < depth; ++i)
            for (int j = 0; j < width; ++j)
              mask[z + i][x + j] = true;

          addQuad(buffers, x, y, z, width, depth,
                  tex.top.x, tex.top.y, Face::Top, chunkWorldX, chunkWorldZ,
                  isTransparent(type), cutoutClass(type), ao, skyLight, blockLight);

          // For water at the surface (air above), also render bottom face
          // so it's visible from underwater looking up
          if (isWater(type) && neighbor == BlockType::AIR) {
            AO4 noAO = {{3, 3, 3, 3}};
            addQuad(buffers, x, y + 1, z, width, depth,
                    tex.bottom.x, tex.bottom.y, Face::Bottom, chunkWorldX, chunkWorldZ,
                    true, kCutoutNone, noAO, skyLight, blockLight);
          }
        }
      }
    }
  }

  // Bottom face (-Y)
  for (int y = top; y >= 0; --y) {
    bool mask[kChunkDepth][kChunkWidth] = {false};
    for (int z = 0; z < kChunkDepth; ++z) {
      for (int x = 0; x < kChunkWidth; ++x) {
        if (mask[z][x]) continue;

        BlockType type = area.at(x, y, z);
        if (type == BlockType::AIR || hasOwnShape(type))
          continue; // addDoor, addBed, addCrop
        if (isWater(type)) continue;

        BlockType neighbor = area.block(x, y - 1, z);
        if (shouldRenderFace(type, neighbor)) {
          const auto &tex = block_data.at(type);
          AO4 ao = computeFaceAO(area, x, y, z, Face::Bottom);
          uint8_t skyLight = area.skyLight(x, y - 1, z);
          uint8_t blockLight = area.blockLight(x, y - 1, z);

          int width = 1;
          while (x + width < kChunkWidth && !mask[z][x + width] &&
                 area.safeAt(x + width, y, z) == type &&
                 shouldRenderFace(type, area.block(x + width, y - 1, z)) &&
                 area.skyLight(x + width, y - 1, z) == skyLight &&
                 area.blockLight(x + width, y - 1, z) == blockLight &&
                 computeFaceAO(area, x + width, y, z, Face::Bottom) == ao) {
            width++;
          }

          int depth = 1;
          bool can_expand = true;
          while (z + depth < kChunkDepth && can_expand) {
            for (int i = 0; i < width; ++i) {
              if (mask[z + depth][x + i] ||
                  area.safeAt(x + i, y, z + depth) != type ||
                  !shouldRenderFace(type, area.block(x + i, y - 1, z + depth)) ||
                  area.skyLight(x + i, y - 1, z + depth) != skyLight ||
                  area.blockLight(x + i, y - 1, z + depth) != blockLight ||
                  computeFaceAO(area, x + i, y, z + depth, Face::Bottom) != ao) {
                can_expand = false;
                break;
              }
            }
            if (can_expand) depth++;
          }

          for (int i = 0; i < depth; ++i)
            for (int j = 0; j < width; ++j)
              mask[z + i][x + j] = true;

          addQuad(buffers, x, y, z, width, depth,
                  tex.bottom.x, tex.bottom.y, Face::Bottom, chunkWorldX, chunkWorldZ,
                  isTransparent(type), cutoutClass(type), ao, skyLight, blockLight);
        }
      }
    }
  }

  // Right face (+X)
  for (int x = 0; x < kChunkWidth; ++x) {
    bool mask[kChunkHeight][kChunkDepth] = {false};
    for (int y = 0; y <= top; ++y) {
      for (int z = 0; z < kChunkDepth; ++z) {
        if (mask[y][z]) continue;

        BlockType type = area.at(x, y, z);
        if (type == BlockType::AIR || hasOwnShape(type))
          continue; // addDoor, addBed, addCrop

        if (sideShows(type, x + 1, y, z)) {
          const auto &tex = block_data.at(type);
          AO4 ao = computeFaceAO(area, x, y, z, Face::Right);
          uint8_t skyLight = area.skyLight(x + 1, y, z);
          uint8_t blockLight = area.blockLight(x + 1, y, z);

          int depth = 1;
          while (z + depth < kChunkDepth && !mask[y][z + depth] &&
                 area.safeAt(x, y, z + depth) == type &&
                 sideShows(type, x + 1, y, z + depth) &&
                 area.skyLight(x + 1, y, z + depth) == skyLight &&
                 area.blockLight(x + 1, y, z + depth) == blockLight &&
                 computeFaceAO(area, x, y, z + depth, Face::Right) == ao) {
            depth++;
          }

          int height = 1;
          bool can_expand = true;
          while (y + height < kChunkHeight && can_expand) {
            for (int i = 0; i < depth; ++i) {
              if (mask[y + height][z + i] ||
                  area.safeAt(x, y + height, z + i) != type ||
                  !sideShows(type, x + 1, y + height, z + i) ||
                  area.skyLight(x + 1, y + height, z + i) != skyLight ||
                  area.blockLight(x + 1, y + height, z + i) != blockLight ||
                  computeFaceAO(area, x, y + height, z + i, Face::Right) != ao) {
                can_expand = false;
                break;
              }
            }
            if (can_expand) height++;
          }

          for (int i = 0; i < height; ++i)
            for (int j = 0; j < depth; ++j)
              mask[y + i][z + j] = true;

          addQuad(buffers, x, y, z, depth, height,
                  tex.side.x, tex.side.y, Face::Right, chunkWorldX, chunkWorldZ,
                  isTransparent(type), cutoutClass(type), ao, skyLight, blockLight);
        }
      }
    }
  }

  // Left face (-X)
  for (int x = kChunkWidth - 1; x >= 0; --x) {
    bool mask[kChunkHeight][kChunkDepth] = {false};
    for (int y = 0; y <= top; ++y) {
      for (int z = 0; z < kChunkDepth; ++z) {
        if (mask[y][z]) continue;

        BlockType type = area.at(x, y, z);
        if (type == BlockType::AIR || hasOwnShape(type))
          continue; // addDoor, addBed, addCrop

        if (sideShows(type, x - 1, y, z)) {
          const auto &tex = block_data.at(type);
          AO4 ao = computeFaceAO(area, x, y, z, Face::Left);
          uint8_t skyLight = area.skyLight(x - 1, y, z);
          uint8_t blockLight = area.blockLight(x - 1, y, z);

          int depth = 1;
          while (z + depth < kChunkDepth && !mask[y][z + depth] &&
                 area.safeAt(x, y, z + depth) == type &&
                 sideShows(type, x - 1, y, z + depth) &&
                 area.skyLight(x - 1, y, z + depth) == skyLight &&
                 area.blockLight(x - 1, y, z + depth) == blockLight &&
                 computeFaceAO(area, x, y, z + depth, Face::Left) == ao) {
            depth++;
          }

          int height = 1;
          bool can_expand = true;
          while (y + height < kChunkHeight && can_expand) {
            for (int i = 0; i < depth; ++i) {
              if (mask[y + height][z + i] ||
                  area.safeAt(x, y + height, z + i) != type ||
                  !sideShows(type, x - 1, y + height, z + i) ||
                  area.skyLight(x - 1, y + height, z + i) != skyLight ||
                  area.blockLight(x - 1, y + height, z + i) != blockLight ||
                  computeFaceAO(area, x, y + height, z + i, Face::Left) != ao) {
                can_expand = false;
                break;
              }
            }
            if (can_expand) height++;
          }

          for (int i = 0; i < height; ++i)
            for (int j = 0; j < depth; ++j)
              mask[y + i][z + j] = true;

          addQuad(buffers, x, y, z, depth, height,
                  tex.side.x, tex.side.y, Face::Left, chunkWorldX, chunkWorldZ,
                  isTransparent(type), cutoutClass(type), ao, skyLight, blockLight);
        }
      }
    }
  }

  // Doors, beds, crops, plants, torches, cactus and cake, which the passes
  // above leave out.
  for (int y = 0; y <= top; ++y)
    for (int z = 0; z < kChunkDepth; ++z)
      for (int x = 0; x < kChunkWidth; ++x) {
        BlockType type = area.at(x, y, z);
        // The light in the cell a step away, for a door's or slab's covered sides.
        auto beyond = [&](glm::ivec3 s) {
          return std::pair<uint8_t, uint8_t>{area.skyLight(x + s.x, y + s.y, z + s.z),
                                             area.blockLight(x + s.x, y + s.y, z + s.z)};
        };
        if (isLava(type) || isFlowingWater(type))
          addLiquid(buffers, area, x, y, z, type, chunkWorldX, chunkWorldZ);
        else if (isDoor(type))
          addDoor(buffers, x, y, z, type, chunkWorldX, chunkWorldZ,
                  area.skyLight(x, y, z), area.blockLight(x, y, z), beyond);
        else if (isBed(type))
          addBed(buffers, x, y, z, type, chunkWorldX, chunkWorldZ,
                 area.skyLight(x, y, z), area.blockLight(x, y, z));
        else if (isCrop(type) || isPlant(type))
          addCrop(buffers, x, y, z, type, chunkWorldX, chunkWorldZ,
                  area.skyLight(x, y, z), area.blockLight(x, y, z));
        else if (type == BlockType::GLOW_CRYSTAL)
          addCrystal(buffers, area, x, y, z, type, chunkWorldX, chunkWorldZ,
                     area.skyLight(x, y, z), area.blockLight(x, y, z));
        else if (isTorch(type))
          addTorch(buffers, x, y, z, type, chunkWorldX, chunkWorldZ,
                   area.skyLight(x, y, z), area.blockLight(x, y, z));
        else if (isLilyPad(type))
          addLilyPad(buffers, x, y, z, type, chunkWorldX, chunkWorldZ, area.skyLight(x, y, z),
                     area.blockLight(x, y, z));
        else if (type == BlockType::CACTUS)
          addCactus(buffers, x, y, z, type, chunkWorldX, chunkWorldZ,
                    area.skyLight(x, y, z), area.blockLight(x, y, z));
        else if (isCake(type))
          addCake(buffers, x, y, z, type, chunkWorldX, chunkWorldZ,
                  area.skyLight(x, y, z), area.blockLight(x, y, z));
        else if (isHalfShape(type)) {
          addShape(buffers, x, y, z, type, chunkWorldX, chunkWorldZ,
                   area.skyLight(x, y, z), area.blockLight(x, y, z), beyond);
          // In the top layer of the water, the surface runs on over it, seen
          // from above and from under it. A top slab is the surface itself,
          // and under water (or a slab or a stair in it) or a block there's
          // no surface.
          BlockType above = area.block(x, y + 1, z);
          if (!isTopSlab(type) && !watery(x, y + 1, z) &&
              shouldRenderFace(BlockType::STONE, above) && wet(x, y, z)) {
            const BlockTexture &water = block_data.at(BlockType::WATER);
            const AO4 noAO = {{3, 3, 3, 3}};
            const uint8_t sky = area.skyLight(x, y + 1, z);
            const uint8_t lit = area.blockLight(x, y + 1, z);
            addQuad(buffers, x, y, z, 1, 1, water.top.x, water.top.y, Face::Top, chunkWorldX,
                    chunkWorldZ, true, kCutoutNone, noAO, sky, lit);
            addQuad(buffers, x, y + 1, z, 1, 1, water.bottom.x, water.bottom.y, Face::Bottom,
                    chunkWorldX, chunkWorldZ, true, kCutoutNone, noAO, sky, lit);
          }
        }
        else if (isFence(type)) {
          BlockType around[4];
          for (int i = 0; i < 4; ++i)
            around[i] = area.block(x + kSides[i].x, y, z + kSides[i].z);
          addFence(buffers, x, y, z, type, around, chunkWorldX, chunkWorldZ,
                   area.skyLight(x, y, z), area.blockLight(x, y, z));
        } else if (isGate(type))
          addGate(buffers, x, y, z, type, chunkWorldX, chunkWorldZ,
                  area.skyLight(x, y, z), area.blockLight(x, y, z));
        else if (isLadder(type))
          addLadder(buffers, x, y, z, type, chunkWorldX, chunkWorldZ,
                    area.skyLight(x, y, z), area.blockLight(x, y, z));
      }

  int16_t lo = INT16_MAX, hi = INT16_MIN;
  for (const auto *list : {&vertices, &transparentVertices})
    for (const BlockVertex &v : *list) {
      lo = std::min(lo, v.posY);
      hi = std::max(hi, v.posY);
    }
  cpu_min_y = lo / kPosScale;
  cpu_max_y = hi / kPosScale;

  cpuReady = !vertices.empty() || !transparentVertices.empty();
}

void ChunkMesh::setupVAO(GLuint vao, GLuint vbo, GLuint ebo,
                          const std::vector<BlockVertex>& verts,
                          const std::vector<unsigned int>& inds) {
  glBindVertexArray(vao);

  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(BlockVertex),
               verts.data(), GL_STATIC_DRAW);

  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, inds.size() * sizeof(unsigned int),
               inds.data(), GL_STATIC_DRAW);

  // Position: 3 x int16 at offset 0
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_SHORT, GL_FALSE, sizeof(BlockVertex),
                        (void *)0);

  // FaceId: uint8 at offset 6
  glEnableVertexAttribArray(1);
  glVertexAttribIPointer(1, 1, GL_UNSIGNED_BYTE, sizeof(BlockVertex),
                         (void *)offsetof(BlockVertex, faceId));

  // TileXY: 2 x uint8 at offset 7
  glEnableVertexAttribArray(2);
  glVertexAttribIPointer(2, 2, GL_UNSIGNED_BYTE, sizeof(BlockVertex),
                         (void *)offsetof(BlockVertex, tileX));

  // UV: 2 x uint8 at offset 9
  glEnableVertexAttribArray(3);
  glVertexAttribIPointer(3, 2, GL_UNSIGNED_BYTE, sizeof(BlockVertex),
                         (void *)offsetof(BlockVertex, uvX));

  // ChunkOffset: 2 x int16 at offset 12
  glEnableVertexAttribArray(4);
  glVertexAttribIPointer(4, 2, GL_SHORT, sizeof(BlockVertex),
                         (void *)offsetof(BlockVertex, chunkX));

  // AO: uint8 at offset 11
  glEnableVertexAttribArray(5);
  glVertexAttribIPointer(5, 1, GL_UNSIGNED_BYTE, sizeof(BlockVertex),
                         (void *)offsetof(BlockVertex, ao));

  glBindVertexArray(0);
}

void ChunkMesh::upload() {
  if (!cpuReady)
    return;

  if (!vertices.empty()) {
    if (!VAO) {
      glGenVertexArrays(1, &VAO);
      glGenBuffers(1, &VBO);
      glGenBuffers(1, &EBO);
    }
    setupVAO(VAO, VBO, EBO, vertices, indices);
  }

  if (!transparentVertices.empty()) {
    if (!transparentVAO) {
      glGenVertexArrays(1, &transparentVAO);
      glGenBuffers(1, &transparentVBO);
      glGenBuffers(1, &transparentEBO);
    }
    setupVAO(transparentVAO, transparentVBO, transparentEBO,
             transparentVertices, transparentIndices);
  }

  // Snapshot counts before marking GPU data as live.
  // These are the only values the render methods will ever read from the CPU
  // side — the raw vectors may be cleared/rebuilt by the mesh thread at any
  // time after this point.
  opaque_index_count      = static_cast<GLsizei>(indices.size());
  transparent_index_count = static_cast<GLsizei>(transparentIndices.size());
  gpu_min_y = cpu_min_y;
  gpu_max_y = cpu_max_y;
  gpuUploaded = true;
}

void ChunkMesh::renderOpaque() {
  if (!gpuUploaded || opaque_index_count == 0)
    return;

  glBindVertexArray(VAO);
  glDrawElements(GL_TRIANGLES, opaque_index_count, GL_UNSIGNED_INT, 0);
  glBindVertexArray(0);
}

void ChunkMesh::renderTransparent() {
  if (!gpuUploaded || transparent_index_count == 0)
    return;

  glBindVertexArray(transparentVAO);
  glDrawElements(GL_TRIANGLES, transparent_index_count, GL_UNSIGNED_INT, 0);
  glBindVertexArray(0);
}
