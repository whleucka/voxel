#include "biome/caves.hpp"
#include "biome/biome.hpp"
#include "biome/lakes.hpp"
#include "block/block_data.hpp"
#include "block/flow.hpp"
#include "chunk/chunk.hpp"
#include "core/constants.hpp"
#include "core/settings.hpp"
#include "util/worldgen_rng.hpp"
#include <algorithm>
#include <array>
#include <glm/gtc/noise.hpp>
#include <random>
#include <unordered_map>

namespace caves {

namespace {

// Two noise fields; a tunnel runs where both are near zero, which traces
// long, winding worms instead of blobs. y is stretched so tunnels wander
// sideways more than up and down.
constexpr float kFrequency = 0.03f;
constexpr float kVerticalStretch = 1.6f;
constexpr float kRadius = 0.085f; // in noise units: tunnels ~3-5 blocks across
const glm::vec3 kSecondField{113.7f, 51.1f, 87.3f};

// Caves come in systems: a low-frequency mask leaves most ground solid, and
// tunnels narrow to nothing at a system's edge instead of being cut off.
constexpr float kRegionFrequency = 0.011f;
const glm::vec2 kRegionOffset{71.3f, 19.7f};
constexpr float kRegionEdge = 0.05f, kRegionCore = 0.25f;

// Caverns (v8): a third, low-frequency field, squashed in y so caverns are
// wide rather than tall. A cavern opens where it is above a threshold that
// rises toward the ends of the band and outside a cavern region, so it closes
// with a floor and a roof, and fades out at a region's edge.
constexpr float kCavernFrequency = 0.012f;
constexpr float kCavernStretch = 2.0f;
const glm::vec3 kCavernField{-41.3f, 7.9f, 203.1f};
constexpr float kCavernThreshold = 0.16f; // in a region's core, mid-band
constexpr float kCavernClosed = 0.6f;     // added where the strength is 0
constexpr float kCavernFade = 8.0f;       // blocks, at each end of the band
constexpr float kCavernRegionFrequency = 0.005f;
const glm::vec2 kCavernRegionOffset{-133.1f, 57.7f};
constexpr float kCavernRegionEdge = -0.05f, kCavernRegionCore = 0.15f;

// Pillars: the odds in 100 that a square has one, how far it keeps from the
// square's edge, and how thick it is (its radius wanders up and down it).
constexpr unsigned kPillarOdds = 45;
constexpr int kPillarMargin = 4;
constexpr float kPillarMinRadius = 2.0f, kPillarMaxRadius = 3.5f;
constexpr float kPillarWobble = 0.35f, kPillarWobbleFrequency = 0.13f;

// What grows inside: depths are below sea level, odds are one in N.
constexpr float kPoolFrequency = 0.12f;
constexpr float kPoolThreshold = 0.42f;
constexpr int kCrystalDepth = 15;
constexpr unsigned kCrystalOdds = 60;
constexpr unsigned kWallOreOdds = 20;
constexpr int kGemDepth = 30;

// The fields are sampled every kStep blocks and blended in between, which
// keeps a chunk cheap. Lattice points are world-aligned, so two chunks agree
// exactly on the shared values at their border.
constexpr int kStep = 4;
constexpr int kLatticeX = kChunkWidth / kStep + 1;
constexpr int kLatticeY = kChunkHeight / kStep + 1;
constexpr int kLatticeZ = kChunkDepth / kStep + 1;

struct Fields { float a, b; };

glm::vec3 noisePos(glm::ivec3 w) {
  return glm::vec3(w.x + g_settings.noise_offset.x, w.y * kVerticalStretch,
                   w.z + g_settings.noise_offset.y) * kFrequency;
}

Fields fieldsAt(glm::ivec3 lattice_world) {
  glm::vec3 p = noisePos(lattice_world);
  return {glm::perlin(p), glm::perlin(p + kSecondField)};
}

float lerp(float a, float b, float t) { return a + (b - a) * t; }

// Blends the eight lattice corners around a block; `c` is indexed
// [dx + 2 * (dy + 2 * dz)].
Fields blend(const std::array<Fields, 8> &c, float fx, float fy, float fz) {
  auto one = [&](float Fields::*f) {
    float x00 = lerp(c[0].*f, c[1].*f, fx), x10 = lerp(c[2].*f, c[3].*f, fx);
    float x01 = lerp(c[4].*f, c[5].*f, fx), x11 = lerp(c[6].*f, c[7].*f, fx);
    return lerp(lerp(x00, x10, fy), lerp(x01, x11, fy), fz);
  };
  return {one(&Fields::a), one(&Fields::b)};
}

int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

int surfaceAt(int wx, int wz) {
  const int h = std::min(Biome::getHeight({wx, wz}), kChunkHeight - 1);
  return g_settings.worldgen >= worldgen::kLakes ? lakes::at(wx, wz, h).ground : h;
}

int floorDivPillar(int a) { return a >= 0 ? a / kPillarCell : -((-a + kPillarCell - 1) / kPillarCell); }

struct Pillar {
  glm::vec2 centre; // world x, z
  float radius;
  float phase; // where its wobble starts
};

// The pillar in square (px, pz), if it has one. A pure function of the seed.
std::optional<Pillar> pillarIn(int px, int pz) {
  uint64_t h = worldgen::mix(g_settings.world_seed ^ 0x9111ull);
  h = worldgen::mix(h ^ static_cast<uint32_t>(px));
  h = worldgen::mix(h ^ static_cast<uint32_t>(pz));
  std::mt19937 rng(static_cast<uint32_t>(h ^ (h >> 32)));
  if (rng() % 100 >= kPillarOdds) return std::nullopt;
  const int span = kPillarCell - 2 * kPillarMargin;
  Pillar p;
  p.centre = {px * kPillarCell + kPillarMargin + float(rng() % span) + 0.5f,
              pz * kPillarCell + kPillarMargin + float(rng() % span) + 0.5f};
  p.radius = kPillarMinRadius + (kPillarMaxRadius - kPillarMinRadius) * float(rng() % 101) / 100.0f;
  p.phase = float(rng() % 1000) * 0.1f;
  return p;
}

// Everything about a column that decides how high its caves may go.
struct Column {
  int surface = 0; // blocks y < surface are ground
  int ceiling = 0; // caves stay below this y
  float radius = 0.0f;
  float cavern = 0.0f; // how strongly caverns open here, 0..1 (v8)
  // The pillar whose square holds this column: how far the column is from
  // its middle (blocks), and the pillar. No pillar: far away.
  float pillar_distance = 1e9f;
  Pillar pillar{};
};

float cavernEnvelope(int y) {
  return glm::smoothstep(float(kCavernBottom), kCavernBottom + kCavernFade, float(y)) *
         (1.0f - glm::smoothstep(kCavernTop - kCavernFade, float(kCavernTop), float(y)));
}

float cavernFieldAt(glm::ivec3 w) {
  return glm::perlin(glm::vec3(w.x + g_settings.noise_offset.x, w.y * kCavernStretch,
                               w.z + g_settings.noise_offset.y) *
                         kCavernFrequency +
                     kCavernField);
}

bool pillarAt(const Column &c, int y) {
  if (c.pillar_distance >= kPillarMaxRadius * (1.0f + kPillarWobble)) return false;
  const float r = c.pillar.radius *
                  (1.0f + kPillarWobble * glm::perlin(glm::vec2(y * kPillarWobbleFrequency,
                                                                c.pillar.phase)));
  return c.pillar_distance < r;
}

// Whether a cavern opens at height y of column c, the field there being v.
bool cavern(float v, const Column &c, int y) {
  if (y < kCavernBottom || y >= kCavernTop || y >= c.ceiling || c.cavern <= 0.0f) return false;
  const float strength = cavernEnvelope(y) * c.cavern;
  return v > kCavernThreshold + (1.0f - strength) * kCavernClosed && !pillarAt(c, y);
}

Column columnAt(int wx, int wz, int (*height)(int, int, const void *), const void *ctx) {
  Column c;
  c.surface = height(wx, wz, ctx);
  // Water lies on any column at or below sea level. Caves may only open to
  // the sky where all the ground around is high and dry; anywhere else they
  // keep a roof of rock under the lowest neighbour, so no cave touches the
  // sea or a lake.
  int lowest = c.surface;
  for (int dx = -1; dx <= 1; ++dx)
    for (int dz = -1; dz <= 1; ++dz)
      if (dx || dz) lowest = std::min(lowest, height(wx + dx, wz + dz, ctx));
  c.ceiling = lowest > kSeaLevel + kOpenAbove ? c.surface : lowest - kSafeRoof;
  // Nor under a lake or its shore (from version 10).
  if (g_settings.worldgen >= worldgen::kLakes && lakes::at(wx, wz, c.surface).near)
    c.ceiling = std::min(c.ceiling, lowest - kSafeRoof);

  float mask = glm::perlin((glm::vec2(wx, wz) + g_settings.noise_offset) * kRegionFrequency +
                           kRegionOffset);
  c.radius = kRadius * glm::smoothstep(kRegionEdge, kRegionCore, mask);
  if (g_settings.worldgen >= worldgen::kCaverns) {
    float region = glm::perlin((glm::vec2(wx, wz) + g_settings.noise_offset) *
                                   kCavernRegionFrequency +
                               kCavernRegionOffset);
    c.cavern = glm::smoothstep(kCavernRegionEdge, kCavernRegionCore, region);
    if (auto p = pillarIn(floorDivPillar(wx), floorDivPillar(wz))) {
      c.pillar = *p;
      c.pillar_distance = glm::length(glm::vec2(wx + 0.5f, wz + 0.5f) - p->centre);
    }
  }
  return c;
}

bool tunnel(const Fields &f, const Column &c, int y) {
  return y >= kFloor && y < c.ceiling && f.a * f.a + f.b * f.b < c.radius * c.radius;
}

int directHeight(int wx, int wz, const void *) { return surfaceAt(wx, wz); }

// Heights for a chunk and a one-block rim around it, computed once.
struct Heights {
  glm::ivec2 origin; // world x, z of index (0, 0)
  std::array<int, (kChunkWidth + 2) * (kChunkDepth + 2)> h{};
  int &at(int wx, int wz) {
    return h[(wx - origin.x) + (kChunkWidth + 2) * (wz - origin.y)];
  }
};

int cachedHeight(int wx, int wz, const void *ctx) {
  return const_cast<Heights *>(static_cast<const Heights *>(ctx))->at(wx, wz);
}

BlockType wallOre(std::mt19937 &rng, bool deep) {
  unsigned roll = rng() % 10;
  if (deep) {
    // From version 4 the gems are in pockets instead.
    if (g_settings.worldgen >= worldgen::kPockets && roll <= 5) return BlockType::IRON_ORE;
    if (roll == 0) return BlockType::DIAMOND_ORE;
    if (roll <= 3) return BlockType::EMERALD_ORE;
    if (roll <= 5) return BlockType::RUBY_ORE;
    if (roll <= 7) return BlockType::GOLD_ORE;
    return BlockType::IRON_ORE;
  }
  if (roll <= 3) return BlockType::COAL_ORE;
  if (roll <= 6) return BlockType::COPPER_ORE;
  return BlockType::IRON_ORE;
}

// The floor sits closer to the centre than the roof, so a room is a flattish
// dome rather than a ball, and its edge wobbles so it doesn't look turned.
constexpr float kRoomFloor = 0.55f; // of the height above the centre
constexpr float kRoomWobble = 0.25f;
constexpr float kRoomWobbleFrequency = 0.18f;
constexpr int kRoomTries = 96; // spots tried for a tunnel to grow from

} // namespace

namespace {

std::optional<Room> findRoom(int sx, int sz) {
  uint64_t h = worldgen::mix(g_settings.world_seed ^ 0x2003ull);
  h = worldgen::mix(h ^ static_cast<uint32_t>(sx));
  h = worldgen::mix(h ^ static_cast<uint32_t>(sz));
  std::mt19937 rng(static_cast<uint32_t>(h ^ (h >> 32)));
  if (rng() % 100 >= kRoomOdds) return std::nullopt;

  Room room;
  room.radius = {kRoomMinRadius + float(rng() % (kRoomMaxRadius - kRoomMinRadius + 1)),
                 kRoomMinHalfHeight + float(rng() % (kRoomMaxHalfHeight - kRoomMinHalfHeight + 1)),
                 kRoomMinRadius + float(rng() % (kRoomMaxRadius - kRoomMinRadius + 1))};
  // Grow it from a tunnel, so it joins the caves: try a few spots, keeping
  // clear of the square's edge so neighbouring rooms don't merge.
  const int margin = kRoomMaxRadius + 2;
  for (int tries = 0; tries < kRoomTries; ++tries) {
    glm::ivec3 p{sx * kRoomCell + margin + int(rng() % (kRoomCell - 2 * margin)),
                 kFloor + int(room.radius.y * kRoomFloor) + 1 + int(rng() % (kSeaLevel - kFloor)),
                 sz * kRoomCell + margin + int(rng() % (kRoomCell - 2 * margin))};
    if (isTunnel(p)) {
      room.centre = p;
      return room;
    }
  }
  return std::nullopt;
}

} // namespace

// Every chunk near a square asks for its room, so each worker thread keeps
// the answers (for this seed) rather than searching for tunnels again.
std::optional<Room> roomIn(int sx, int sz) {
  struct Cache {
    uint32_t seed = 0;
    glm::vec2 offset{0.0f};
    std::unordered_map<int64_t, std::optional<Room>> rooms;
  };
  thread_local Cache cache;
  if (cache.seed != g_settings.world_seed || cache.offset != g_settings.noise_offset ||
      cache.rooms.size() > 4096) {
    cache = {g_settings.world_seed, g_settings.noise_offset, {}};
  }
  const int64_t key = (static_cast<int64_t>(sx) << 32) ^ static_cast<uint32_t>(sz);
  auto it = cache.rooms.find(key);
  if (it == cache.rooms.end()) it = cache.rooms.emplace(key, findRoom(sx, sz)).first;
  return it->second;
}

bool inRoom(const Room &room, glm::ivec3 w) {
  glm::vec3 d = glm::vec3(w - room.centre);
  glm::vec3 r = room.radius;
  if (d.y < 0) r.y *= kRoomFloor;
  float wobble = 1.0f + kRoomWobble * glm::perlin((glm::vec3(w) + glm::vec3(g_settings.noise_offset.x, 0.0f,
                                                                               g_settings.noise_offset.y)) *
                                                  kRoomWobbleFrequency);
  glm::vec3 n = d / r;
  return glm::dot(n, n) < wobble * wobble;
}

bool isTunnel(glm::ivec3 w) {
  int gx = floorDiv(w.x, kStep), gy = floorDiv(w.y, kStep), gz = floorDiv(w.z, kStep);
  std::array<Fields, 8> corners;
  for (int dz = 0; dz < 2; ++dz)
    for (int dy = 0; dy < 2; ++dy)
      for (int dx = 0; dx < 2; ++dx)
        corners[dx + 2 * (dy + 2 * dz)] =
            fieldsAt({(gx + dx) * kStep, (gy + dy) * kStep, (gz + dz) * kStep});
  Fields f = blend(corners, float(w.x - gx * kStep) / kStep, float(w.y - gy * kStep) / kStep,
                   float(w.z - gz * kStep) / kStep);
  return tunnel(f, columnAt(w.x, w.z, directHeight, nullptr), w.y);
}

bool isCavern(glm::ivec3 w) {
  int gx = floorDiv(w.x, kStep), gy = floorDiv(w.y, kStep), gz = floorDiv(w.z, kStep);
  float c[8];
  for (int dz = 0; dz < 2; ++dz)
    for (int dy = 0; dy < 2; ++dy)
      for (int dx = 0; dx < 2; ++dx)
        c[dx + 2 * (dy + 2 * dz)] =
            cavernFieldAt({(gx + dx) * kStep, (gy + dy) * kStep, (gz + dz) * kStep});
  const float fx = float(w.x - gx * kStep) / kStep, fy = float(w.y - gy * kStep) / kStep,
              fz = float(w.z - gz * kStep) / kStep;
  const float v = lerp(lerp(lerp(c[0], c[1], fx), lerp(c[2], c[3], fx), fy),
                       lerp(lerp(c[4], c[5], fx), lerp(c[6], c[7], fx), fy), fz);
  return cavern(v, columnAt(w.x, w.z, directHeight, nullptr), w.y);
}

bool inPillar(glm::ivec3 w) {
  return pillarAt(columnAt(w.x, w.z, directHeight, nullptr), w.y);
}

namespace {

// Caverns (v8), carved under each column's roof like the tunnels.
void carveCaverns(Chunk &chunk, const std::array<Column, kChunkWidth * kChunkDepth> &columns) {
  const int wx0 = chunk.getPos().x * kChunkWidth;
  const int wz0 = chunk.getPos().y * kChunkDepth;
  bool any = false;
  for (const Column &c : columns) any |= c.cavern > 0.0f && c.ceiling > kCavernBottom;
  if (!any) return;
  // The field on the lattice, over the band only.
  constexpr int kLy0 = kCavernBottom / kStep, kLy1 = kCavernTop / kStep + 1;
  constexpr int kLys = kLy1 - kLy0 + 1;
  std::vector<float> lattice(kLatticeX * kLatticeZ * kLys);
  auto node = [&](int lx, int ly, int lz) -> float & {
    return lattice[lx + kLatticeX * (lz + kLatticeZ * (ly - kLy0))];
  };
  for (int ly = kLy0; ly <= kLy1; ++ly)
    for (int lz = 0; lz < kLatticeZ; ++lz)
      for (int lx = 0; lx < kLatticeX; ++lx)
        node(lx, ly, lz) = cavernFieldAt({wx0 + lx * kStep, ly * kStep, wz0 + lz * kStep});
  for (int y = kCavernBottom; y < kCavernTop; ++y) {
    const int ly = y / kStep;
    const float fy = float(y - ly * kStep) / kStep;
    for (int z = 0; z < kChunkDepth; ++z) {
      const int lz = z / kStep;
      const float fz = float(z - lz * kStep) / kStep;
      for (int x = 0; x < kChunkWidth; ++x) {
        const Column &c = columns[x + kChunkWidth * z];
        if (y >= c.ceiling || c.cavern <= 0.0f) continue;
        const int lx = x / kStep;
        const float fx = float(x - lx * kStep) / kStep;
        const float v =
            lerp(lerp(lerp(node(lx, ly, lz), node(lx + 1, ly, lz), fx),
                      lerp(node(lx, ly + 1, lz), node(lx + 1, ly + 1, lz), fx), fy),
                 lerp(lerp(node(lx, ly, lz + 1), node(lx + 1, ly, lz + 1), fx),
                      lerp(node(lx, ly + 1, lz + 1), node(lx + 1, ly + 1, lz + 1), fx), fy),
                 fz);
        if (cavern(v, c, y)) chunk.at(x, y, z) = BlockType::AIR;
      }
    }
  }
}

// The lava sea (v8): every cave cell at or below kLavaSea becomes lava.
void fillLavaSea(Chunk &chunk, const Surfaces &surfaces) {
  for (int z = 0; z < kChunkDepth; ++z)
    for (int x = 0; x < kChunkWidth; ++x) {
      const int top = std::min(kLavaSea, surfaces[x + kChunkWidth * z] - 1);
      for (int y = kFloor; y <= top; ++y)
        if (chunk.at(x, y, z) == BlockType::AIR) chunk.at(x, y, z) = BlockType::LAVA;
    }
}

// The rooms whose squares reach into this chunk, carved under each column's
// roof, like the tunnels.
void carveRooms(Chunk &chunk, const std::array<Column, kChunkWidth * kChunkDepth> &columns) {
  const int wx0 = chunk.getPos().x * kChunkWidth;
  const int wz0 = chunk.getPos().y * kChunkDepth;
  for (int sx = floorDiv(wx0, kRoomCell) - 1; sx <= floorDiv(wx0 + kChunkWidth - 1, kRoomCell) + 1; ++sx)
    for (int sz = floorDiv(wz0, kRoomCell) - 1; sz <= floorDiv(wz0 + kChunkDepth - 1, kRoomCell) + 1; ++sz) {
      std::optional<Room> room = roomIn(sx, sz);
      if (!room) continue;
      const glm::ivec3 reach = glm::ivec3(glm::ceil(room->radius * (1.0f + kRoomWobble))) + 1;
      const glm::ivec3 lo = room->centre - reach, hi = room->centre + reach;
      for (int z = std::max(lo.z, wz0); z <= std::min(hi.z, wz0 + kChunkDepth - 1); ++z)
        for (int x = std::max(lo.x, wx0); x <= std::min(hi.x, wx0 + kChunkWidth - 1); ++x) {
          const Column &c = columns[(x - wx0) + kChunkWidth * (z - wz0)];
          for (int y = std::max(lo.y, kFloor); y <= std::min(hi.y, c.ceiling - 1); ++y)
            if (inRoom(*room, {x, y, z})) chunk.at(x - wx0, y, z - wz0) = BlockType::AIR;
        }
    }
}

void carveTunnels(Chunk &chunk, const std::array<Column, kChunkWidth * kChunkDepth> &columns) {
  const int wx0 = chunk.getPos().x * kChunkWidth;
  const int wz0 = chunk.getPos().y * kChunkDepth;

  static_assert(kChunkWidth % kStep == 0 && kChunkHeight % kStep == 0);
  std::vector<Fields> lattice(kLatticeX * kLatticeY * kLatticeZ);
  auto node = [&](int lx, int ly, int lz) -> Fields & {
    return lattice[lx + kLatticeX * (lz + kLatticeZ * ly)];
  };
  for (int ly = 0; ly < kLatticeY; ++ly)
    for (int lz = 0; lz < kLatticeZ; ++lz)
      for (int lx = 0; lx < kLatticeX; ++lx)
        node(lx, ly, lz) = fieldsAt({wx0 + lx * kStep, ly * kStep, wz0 + lz * kStep});

  for (int y = kFloor; y < kChunkHeight; ++y) {
    const int ly = y / kStep;
    const float fy = float(y - ly * kStep) / kStep;
    for (int z = 0; z < kChunkDepth; ++z) {
      const int lz = z / kStep;
      const float fz = float(z - lz * kStep) / kStep;
      for (int x = 0; x < kChunkWidth; ++x) {
        const Column &c = columns[x + kChunkWidth * z];
        if (y >= c.ceiling || c.radius <= 0.0f) continue;
        const int lx = x / kStep;
        std::array<Fields, 8> corners;
        for (int dz = 0; dz < 2; ++dz)
          for (int dy = 0; dy < 2; ++dy)
            for (int dx = 0; dx < 2; ++dx)
              corners[dx + 2 * (dy + 2 * dz)] = node(lx + dx, ly + dy, lz + dz);
        Fields f = blend(corners, float(x - lx * kStep) / kStep, fy, fz);
        if (tunnel(f, c, y)) chunk.at(x, y, z) = BlockType::AIR;
      }
    }
  }
}

} // namespace

void carve(Chunk &chunk, Surfaces &surfaces) {
  const int wx0 = chunk.getPos().x * kChunkWidth;
  const int wz0 = chunk.getPos().y * kChunkDepth;

  Heights heights{{wx0 - 1, wz0 - 1}};
  for (int z = -1; z <= kChunkDepth; ++z)
    for (int x = -1; x <= kChunkWidth; ++x) heights.at(wx0 + x, wz0 + z) = surfaceAt(wx0 + x, wz0 + z);
  for (int z = 0; z < kChunkDepth; ++z)
    for (int x = 0; x < kChunkWidth; ++x) surfaces[x + kChunkWidth * z] = heights.at(wx0 + x, wz0 + z);

  std::array<Column, kChunkWidth * kChunkDepth> columns;
  bool any = false;
  for (int z = 0; z < kChunkDepth; ++z)
    for (int x = 0; x < kChunkWidth; ++x) {
      Column &c = columns[x + kChunkWidth * z] =
          columnAt(wx0 + x, wz0 + z, cachedHeight, &heights);
      any |= c.radius > 0.0f && c.ceiling > kFloor;
    }
  if (g_settings.worldgen >= worldgen::kRooms) carveRooms(chunk, columns);
  const bool caverns = g_settings.worldgen >= worldgen::kCaverns;
  if (caverns) carveCaverns(chunk, columns);
  if (any) carveTunnels(chunk, columns);
  if (caverns) fillLavaSea(chunk, surfaces);
}

void decorate(Chunk &chunk, const Surfaces &surface) {
  const int wx0 = chunk.getPos().x * kChunkWidth;
  const int wz0 = chunk.getPos().y * kChunkDepth;
  const int top = *std::max_element(surface.begin(), surface.end());

  auto ground = [&](int x, int z) { return surface[x + kChunkWidth * z]; };
  auto caveAir = [&](int x, int y, int z) {
    return x >= 0 && x < kChunkWidth && z >= 0 && z < kChunkDepth && y >= 0 &&
           y < ground(x, z) && chunk.at(x, y, z) == BlockType::AIR;
  };
  auto rockAt = [&](int x, int y, int z) {
    if (x < 0 || x >= kChunkWidth || z < 0 || z >= kChunkDepth || y < 0 || y >= kChunkHeight)
      return false;
    BlockType b = chunk.at(x, y, z);
    return b != BlockType::AIR && !isLiquid(b) && b != BlockType::GLOW_CRYSTAL;
  };

  // Its own stream, so the rest of generation draws exactly what it always did.
  uint64_t h = worldgen::mix(g_settings.world_seed ^ 0xCA7Eull);
  h = worldgen::mix(h ^ static_cast<uint32_t>(chunk.getPos().x));
  h = worldgen::mix(h ^ static_cast<uint32_t>(chunk.getPos().y));
  std::mt19937 rng(static_cast<uint32_t>(h ^ (h >> 32)));

  for (int y = kFloor; y < top; ++y)
    for (int z = 0; z < kChunkDepth; ++z)
      for (int x = 0; x < kChunkWidth; ++x) {
        BlockType &b = chunk.at(x, y, z);
        if (caveAir(x, y, z)) {
          const bool floor = rockAt(x, y - 1, z);
          // Shallow pools on low floors: one block of water on rock, so
          // nobody's head goes under.
          if (floor && y < kSeaLevel - kPoolDepth) {
            glm::vec2 p = (glm::vec2(wx0 + x, wz0 + z) + g_settings.noise_offset) *
                              kPoolFrequency + glm::vec2(y * 0.37f);
            if (glm::perlin(p) > kPoolThreshold) {
              b = BlockType::WATER;
              continue;
            }
          }
          // Glow crystals on floors and ceilings, deep enough to be dark.
          if ((floor || rockAt(x, y + 1, z)) && y < kSeaLevel - kCrystalDepth &&
              rng() % kCrystalOdds == 0)
            b = BlockType::GLOW_CRYSTAL;
        } else if (b == BlockType::STONE || b == BlockType::COBBLESTONE) {
          // Gems in the walls, and better ones deeper down.
          const bool wall = caveAir(x + 1, y, z) || caveAir(x - 1, y, z) ||
                            caveAir(x, y + 1, z) || caveAir(x, y - 1, z) ||
                            caveAir(x, y, z + 1) || caveAir(x, y, z - 1);
          if (wall && rng() % kWallOreOdds == 0)
            b = wallOre(rng, y < kSeaLevel - kGemDepth);
        }
      }
}

void placeTreasure(Chunk &chunk, const Surfaces &surface) {
  uint64_t h = worldgen::mix(g_settings.world_seed ^ 0x7EA5u);
  h = worldgen::mix(h ^ static_cast<uint32_t>(chunk.getPos().x));
  h = worldgen::mix(h ^ static_cast<uint32_t>(chunk.getPos().y));
  std::mt19937 rng(static_cast<uint32_t>(h ^ (h >> 32)));
  if (rng() % kTreasureOdds != 0) return;

  auto rock = [&](int x, int y, int z) {
    BlockType b = chunk.at(x, y, z);
    return b != BlockType::AIR && !isLiquid(b) && b != BlockType::GLOW_CRYSTAL;
  };
  // A nook: cave air on a rock floor, under the ground, with rock on at
  // least three sides. Inside the chunk, so it never depends on a neighbour.
  std::vector<glm::ivec3> nooks;
  for (int z = 1; z < kChunkDepth - 1; ++z)
    for (int x = 1; x < kChunkWidth - 1; ++x) {
      const int ground = surface[x + kChunkWidth * z];
      for (int y = kFloor; y < std::min(ground, kSeaLevel - kTreasureDepth); ++y) {
        if (chunk.at(x, y, z) != BlockType::AIR || !rock(x, y - 1, z)) continue;
        int sides = rock(x + 1, y, z) + rock(x - 1, y, z) + rock(x, y, z + 1) + rock(x, y, z - 1);
        if (sides >= 3) nooks.push_back({x, y, z});
      }
    }
  if (nooks.empty()) return;
  glm::ivec3 at = nooks[rng() % nooks.size()];
  chunk.at(at.x, at.y, at.z) = BlockType::TREASURE_CHEST;
}

void placeGemPockets(Chunk &chunk, const Surfaces &surface) {
  uint64_t h = worldgen::mix(g_settings.world_seed ^ 0x6E35u);
  h = worldgen::mix(h ^ static_cast<uint32_t>(chunk.getPos().x));
  h = worldgen::mix(h ^ static_cast<uint32_t>(chunk.getPos().y));
  std::mt19937 rng(static_cast<uint32_t>(h ^ (h >> 32)));

  auto host = [&](glm::ivec3 p) {
    if (p.x < 0 || p.x >= kChunkWidth || p.z < 0 || p.z >= kChunkDepth || p.y < kPocketFloor ||
        p.y >= kSeaLevel - kPocketDepth)
      return false;
    BlockType b = chunk.at(p.x, p.y, p.z);
    return b == BlockType::STONE || b == BlockType::COBBLESTONE || b == BlockType::COAL_ORE ||
           b == BlockType::COPPER_ORE || b == BlockType::IRON_ORE;
  };
  // Cave air: open, and under the ground (not the sky over a low valley).
  auto caveAir = [&](glm::ivec3 p) {
    if (p.x < 0 || p.x >= kChunkWidth || p.z < 0 || p.z >= kChunkDepth) return false;
    BlockType b = chunk.at(p.x, p.y, p.z);
    return (b == BlockType::AIR || b == BlockType::WATER || b == BlockType::GLOW_CRYSTAL) &&
           p.y < surface[p.x + kChunkWidth * p.z];
  };
  const glm::ivec3 kSides[] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};

  // Spots in a cave wall, so some pockets can be found by exploring.
  std::vector<glm::ivec3> walls;
  for (int y = kPocketFloor; y < kSeaLevel - kPocketDepth; ++y)
    for (int z = 0; z < kChunkDepth; ++z)
      for (int x = 0; x < kChunkWidth; ++x) {
        glm::ivec3 p{x, y, z};
        if (!host(p)) continue;
        for (glm::ivec3 d : kSides)
          if (caveAir(p + d)) {
            walls.push_back(p);
            break;
          }
      }

  unsigned roll = rng() % 100;
  int pockets = roll < kPocketNoneOdds ? 0 : roll < kPocketNoneOdds + kPocketOneOdds ? 1 : 2;
  for (int i = 0; i < pockets; ++i) {
    glm::ivec3 at;
    if (!walls.empty() && rng() % 100 < kPocketInWallOdds) {
      at = walls[rng() % walls.size()];
    } else {
      at = {static_cast<int>(rng() % kChunkWidth),
            kPocketFloor + static_cast<int>(rng() % (kSeaLevel - kPocketDepth - kPocketFloor)),
            static_cast<int>(rng() % kChunkDepth)};
      if (!host(at)) continue;
    }
    unsigned kind = rng() % 10;
    BlockType gem = kind < 2   ? BlockType::DIAMOND_ORE
                    : kind < 6 ? BlockType::EMERALD_ORE
                               : BlockType::RUBY_ORE;
    // A small clump: grow from the spot through rock next to what's there.
    int want = kPocketMin + static_cast<int>(rng() % (kPocketMax - kPocketMin + 1));
    std::vector<std::pair<glm::ivec3, BlockType>> cells{{at, chunk.at(at.x, at.y, at.z)}};
    chunk.at(at.x, at.y, at.z) = gem;
    for (int tries = 0; static_cast<int>(cells.size()) < want && tries < 40; ++tries) {
      glm::ivec3 next = cells[rng() % cells.size()].first + kSides[rng() % 6];
      if (!host(next)) continue;
      cells.push_back({next, chunk.at(next.x, next.y, next.z)});
      chunk.at(next.x, next.y, next.z) = gem;
    }
    // Too cramped to make a pocket: leave the rock as it was.
    if (static_cast<int>(cells.size()) < kPocketMin)
      for (const auto &[p, was] : cells) chunk.at(p.x, p.y, p.z) = was;
  }
}

void placePools(Chunk &chunk, const Surfaces &surface) {
  auto ground = [&](int x, int z) { return surface[x + kChunkWidth * z]; };
  // decorate()'s pools go: any water under the ground is cave water.
  for (int z = 0; z < kChunkDepth; ++z)
    for (int x = 0; x < kChunkWidth; ++x)
      for (int y = 0; y < ground(x, z); ++y)
        if (chunk.at(x, y, z) == BlockType::WATER) chunk.at(x, y, z) = BlockType::AIR;

  uint64_t h = worldgen::mix(g_settings.world_seed ^ 0x9001u);
  h = worldgen::mix(h ^ static_cast<uint32_t>(chunk.getPos().x));
  h = worldgen::mix(h ^ static_cast<uint32_t>(chunk.getPos().y));
  std::mt19937 rng(static_cast<uint32_t>(h ^ (h >> 32)));

  const int highest = kSeaLevel - kPoolDepth - 1; // the highest surface a pool may have
  auto edge = [](glm::ivec3 p) {
    return p.x <= 0 || p.x >= kChunkWidth - 1 || p.z <= 0 || p.z >= kChunkDepth - 1;
  };
  auto caveAir = [&](glm::ivec3 p) {
    return chunk.at(p.x, p.y, p.z) == BlockType::AIR && p.y < ground(p.x, p.z);
  };
  // What may hold water in: plain rock, not a crystal, chest or gem.
  auto bank = [&](glm::ivec3 p) {
    BlockType b = chunk.at(p.x, p.y, p.z);
    return b != BlockType::AIR && !isLiquid(b) && b != BlockType::GLOW_CRYSTAL &&
           b != BlockType::TREASURE_CHEST && b != BlockType::DIAMOND_ORE &&
           b != BlockType::EMERALD_ORE && b != BlockType::RUBY_ORE;
  };
  const glm::ivec3 kSides[] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}};
  const glm::ivec3 kUp{0, 1, 0};
  auto index = [](glm::ivec3 p) { return p.x + kChunkWidth * (p.z + kChunkDepth * p.y); };
  std::vector<uint8_t> in(kChunkWidth * kChunkHeight * kChunkDepth, 0);

  // Whether `body`, marked in `in`, holds water with its surface at `level`:
  // inside the chunk, 2-3 deep, rock below and round it, and above it only
  // more of the pool or, over the surface, open cave air or rock.
  auto holds = [&](const std::vector<glm::ivec3> &body, int level) {
    int bottom = level;
    for (glm::ivec3 p : body) {
      if (edge(p)) return false;
      bottom = std::min(bottom, p.y);
      for (glm::ivec3 d : kSides)
        if (!in[index(p + d)] && !bank(p + d)) return false;
      glm::ivec3 q = p + kUp;
      if (!in[index(q)] && (p.y < level ? !bank(q) : !(caveAir(q) || bank(q)))) return false;
    }
    const int depth = level - bottom + 1;
    return depth >= kPoolMinDepth && depth <= kPoolMaxDepth;
  };
  auto fill = [&](const std::vector<glm::ivec3> &body) {
    for (glm::ivec3 p : body) chunk.at(p.x, p.y, p.z) = BlockType::WATER;
  };
  auto unmark = [&](const std::vector<glm::ivec3> &body) {
    for (glm::ivec3 p : body) in[index(p)] = 0;
  };

  // Hollows the caves left: work down from the highest surface, so a hollow
  // fills from as near its brim as the depth limit allows.
  std::vector<glm::ivec3> body;
  for (int level = highest; level > kFloor; --level) {
    std::array<bool, kChunkWidth * kChunkDepth> seen{};
    for (int z = 1; z < kChunkDepth - 1; ++z)
      for (int x = 1; x < kChunkWidth - 1; ++x) {
        if (seen[x + kChunkWidth * z] || !caveAir({x, level, z})) continue;
        // The surface: one patch of cave air at this level.
        body.assign(1, {x, level, z});
        seen[x + kChunkWidth * z] = true;
        for (size_t i = 0; i < body.size(); ++i)
          for (int k = 0; k < 4; ++k) {
            glm::ivec3 q = body[i] + kSides[k];
            if (q.x < 0 || q.x >= kChunkWidth || q.z < 0 || q.z >= kChunkDepth) continue;
            if (!seen[q.x + kChunkWidth * q.z] && caveAir(q)) {
              seen[q.x + kChunkWidth * q.z] = true;
              body.push_back(q);
            }
          }
        const int area = static_cast<int>(body.size());
        if (area < kPoolMinSurface || area > kPoolMaxSurface) continue;
        // Then all the air under it the water would run into, sideways or
        // down, giving up once that is too much for a pool.
        for (glm::ivec3 p : body) in[index(p)] = 1;
        bool small = true;
        for (size_t i = 0; small && i < body.size(); ++i)
          for (glm::ivec3 d : kSides) {
            glm::ivec3 q = body[i] + d;
            if (edge(body[i]) || level - q.y >= kPoolMaxDepth) {
              small = false;
              break;
            }
            if (!in[index(q)] && caveAir(q)) {
              in[index(q)] = 1;
              body.push_back(q);
            }
          }
        if (small && holds(body, level)) fill(body);
        unmark(body);
      }
  }

  // Too few hollows are deep enough, so dig bowls into low spots of floor:
  // a round dish, deepest in the middle, its surface level with the floor
  // round it.
  std::vector<glm::ivec3> floors; // the top rock of a cave floor
  for (int z = 1; z < kChunkDepth - 1; ++z)
    for (int x = 1; x < kChunkWidth - 1; ++x)
      for (int y = kFloor + kPoolMaxDepth; y <= highest; ++y)
        if (bank({x, y, z}) && caveAir({x, y + 1, z})) floors.push_back({x, y, z});
  int dug = 0;
  for (int tries = 0; tries < kBowlTries && !floors.empty(); ++tries) {
    const glm::ivec3 c = floors[rng() % floors.size()];
    const int radius = kBowlMinRadius + static_cast<int>(rng() % (kBowlMaxRadius - kBowlMinRadius + 1));
    const int deepest = kPoolMinDepth + static_cast<int>(rng() % (kPoolMaxDepth - kPoolMinDepth + 1));
    const float r = radius + 0.5f;
    body.clear();
    bool rock = true;
    int open = 0;
    for (int dz = -radius; dz <= radius; ++dz)
      for (int dx = -radius; dx <= radius; ++dx) {
        const float t = (dx * dx + dz * dz) / (r * r);
        const glm::ivec3 top = c + glm::ivec3(dx, 0, dz);
        if (t > 1.0f) continue;
        if (edge(top) || !bank(top)) rock = false;
        // Where the floor rises, its rock is the bank: dig only under open air.
        if (!rock || !caveAir(top + kUp)) continue;
        ++open;
        // Full depth across the middle, shelving to one block at the rim.
        const int depth = std::max(1, static_cast<int>(std::lround(deepest * (1.0f - t * t))));
        for (int k = 0; k < depth; ++k) {
          glm::ivec3 p = top + glm::ivec3(0, -k, 0);
          if (bank(p)) body.push_back(p);
          else rock = false;
        }
      }
    if (open < kPoolMinSurface) continue;
    if (!rock) continue;
    for (glm::ivec3 p : body) in[index(p)] = 1;
    const bool ok = holds(body, c.y);
    unmark(body);
    if (ok) {
      fill(body);
      if (++dug == kBowlsPerChunk) return;
    }
  }
}

namespace {

constexpr int kFallMaxCells = 400; // more than a fall's worth: it's gone astray

// Rock a fall's source may sit in, or its bowl be dug from: plain rock, not
// a crystal, a chest or a gem.
bool fallRock(BlockType b) {
  return b != BlockType::AIR && !isLiquid(b) && !isPlant(b) && b != BlockType::GLOW_CRYSTAL &&
         b != BlockType::TREASURE_CHEST && b != BlockType::DIAMOND_ORE &&
         b != BlockType::EMERALD_ORE && b != BlockType::RUBY_ORE;
}

bool inChunk(glm::ivec3 p) {
  return p.x >= 0 && p.x < kChunkWidth && p.z >= 0 && p.z < kChunkDepth && p.y >= 0 &&
         p.y < kChunkHeight;
}

// Pours `liquid` (WATER or LAVA) from a source in `wall` out into `out`, the
// cave air beside it, and lets it settle, by both liquids' rules: where water
// meets lava (a waterfall onto the lava sea), the lava hardens. Leaves the
// chunk as it was and returns false if the fall goes where it mustn't.
bool pourFall(Chunk &chunk, const Surfaces &surfaces, glm::ivec3 wall, glm::ivec3 out,
              BlockType liquid) {
  auto ground = [&](glm::ivec3 p) { return surfaces[p.x + kChunkWidth * p.z]; };
  // What's beyond the chunk stands in as rock: a change on the border fails
  // the fall, so nothing that settles inside leans on it.
  auto at = [&](glm::ivec3 p) {
    if (p.y < 0 || p.y >= kChunkHeight) return BlockType::AIR;
    if (!inChunk(p)) return BlockType::STONE;
    return chunk.at(p.x, p.y, p.z);
  };
  std::vector<std::pair<glm::ivec3, BlockType>> was; // to undo it
  auto set = [&](glm::ivec3 p, BlockType b) {
    was.push_back({p, chunk.at(p.x, p.y, p.z)});
    chunk.at(p.x, p.y, p.z) = b;
  };
  auto undo = [&] {
    for (auto it = was.rbegin(); it != was.rend(); ++it)
      chunk.at(it->first.x, it->first.y, it->first.z) = it->second;
    return false;
  };

  set(wall, liquid);
  // The bowl: where it lands, the floor's top rock in a round dish, if the
  // floor there is level enough to hold it, a block deeper in the middle.
  glm::ivec3 floor = out - kFlowUp;
  while (floor.y > 0 && at(floor) == BlockType::AIR) floor -= kFlowUp;
  if (fallRock(at(floor))) {
    std::vector<glm::ivec3> bowl;
    const int r = kFallBowlRadius;
    for (int dz = -r; dz <= r; ++dz)
      for (int dx = -r; dx <= r; ++dx) {
        const glm::ivec3 c = floor + glm::ivec3(dx, 0, dz);
        if (dx * dx + dz * dz <= r * r + 1 && inChunk(c) && fallRock(at(c)) &&
            at(c + kFlowUp) == BlockType::AIR)
          bowl.push_back(c);
      }
    if (fallRock(at(floor - kFlowUp))) bowl.push_back(floor - kFlowUp);
    auto inBowl = [&](glm::ivec3 p) { return std::find(bowl.begin(), bowl.end(), p) != bowl.end(); };
    bool holds = true;
    for (glm::ivec3 c : bowl) {
      for (glm::ivec3 s : kFlowSides)
        if (!inBowl(c + s) && !fallRock(at(c + s))) holds = false;
      if (!inBowl(c - kFlowUp) && !fallRock(at(c - kFlowUp))) holds = false;
    }
    if (holds)
      for (glm::ivec3 c : bowl) set(c, liquid);
  }

  // Settle it, as Game::tickWater and Game::tickLava would.
  const size_t volume = size_t(kChunkWidth) * kChunkDepth * kChunkHeight;
  std::vector<uint8_t> queued(volume, 0);
  auto index = [](glm::ivec3 p) {
    return size_t(p.x) + kChunkWidth * (size_t(p.z) + kChunkDepth * size_t(p.y));
  };
  std::vector<glm::ivec3> queue;
  size_t next = 0;
  auto wake = [&](glm::ivec3 p) {
    auto one = [&](glm::ivec3 q) {
      if (!inChunk(q) || queued[index(q)]) return;
      queued[index(q)] = 1;
      queue.push_back(q);
    };
    one(p);
    one(p + kFlowUp);
    one(p - kFlowUp);
    for (glm::ivec3 s : kFlowSides) {
      one(p + s);
      one(p + kFlowUp + s);
    }
  };
  for (const auto &[p, b] : std::vector(was)) wake(p);
  int changes = 0;
  while (next < queue.size()) {
    const glm::ivec3 p = queue[next++];
    queued[index(p)] = 0;
    // Both liquids' rules, so where the fall meets the other it hardens.
    std::optional<BlockType> to = lavaChangeAt(at, p);
    if (!to && !isLava(at(p))) to = waterChangeAt(at, p);
    if (!to) continue;
    const bool border = p.x == 0 || p.x == kChunkWidth - 1 || p.z == 0 || p.z == kChunkDepth - 1;
    if (border || p.y >= ground(p) - 1 || ++changes > kFallMaxCells) return undo();
    set(p, *to);
    wake(p);
  }
  return true;
}

} // namespace

void placeFalls(Chunk &chunk, const Surfaces &surfaces) {
  uint64_t h = worldgen::mix(g_settings.world_seed ^ 0x9003u);
  h = worldgen::mix(h ^ static_cast<uint32_t>(chunk.getPos().x));
  h = worldgen::mix(h ^ static_cast<uint32_t>(chunk.getPos().y));
  std::mt19937 rng(static_cast<uint32_t>(h ^ (h >> 32)));

  // Spots: rock in a wall, deep under the ground, with cave air beside it
  // over a drop. Kept well in from the chunk's border, which a fall mustn't
  // reach.
  struct Spot {
    glm::ivec3 wall, out;
  };
  std::vector<Spot> spots;
  const glm::ivec3 origin(chunk.getPos().x * kChunkWidth, 0, chunk.getPos().y * kChunkDepth);
  auto air = [&](glm::ivec3 p) { return chunk.at(p.x, p.y, p.z) == BlockType::AIR; };
  for (int z = 2; z < kChunkDepth - 2; ++z)
    for (int x = 2; x < kChunkWidth - 2; ++x) {
      const int top = std::min(surfaces[x + kChunkWidth * z] - kFallRoof, kChunkHeight - 2);
      for (int y = kFloor + kFallMinDrop; y < top; ++y) {
        const glm::ivec3 wall{x, y, z};
        // In a wall, not the roof: rock over it and under it.
        if (!fallRock(chunk.at(x, y, z)) || !fallRock(chunk.at(x, y + 1, z)) ||
            !fallRock(chunk.at(x, y - 1, z)))
          continue;
        for (glm::ivec3 s : kFlowSides) {
          const glm::ivec3 out = wall + s;
          // Room round where it lands for the flow to run out on the floor.
          constexpr int kRoom = kWaterFlowReach + 1;
          if (out.x < kRoom || out.x >= kChunkWidth - kRoom || out.z < kRoom ||
              out.z >= kChunkDepth - kRoom)
            continue;
          bool drop = true;
          for (int k = 0; drop && k <= kFallMinDrop; ++k) drop = air(out - k * kFlowUp);
          // Not out of a pillar standing in a cavern: from its wall.
          if (drop && !inPillar(origin + wall)) spots.push_back({wall, out});
        }
      }
    }
  if (spots.empty()) return;

  constexpr int kTries = 16;
  auto pour = [&](BlockType liquid, int highest) {
    for (int t = 0; t < kTries; ++t) {
      const Spot &s = spots[rng() % spots.size()];
      if (s.wall.y > highest || chunk.at(s.wall.x, s.wall.y, s.wall.z) == liquid) continue;
      if (!fallRock(chunk.at(s.wall.x, s.wall.y, s.wall.z)) ||
          chunk.at(s.out.x, s.out.y, s.out.z) != BlockType::AIR)
        continue; // the other fall took it
      if (pourFall(chunk, surfaces, s.wall, s.out, liquid)) return;
    }
  };
  pour(BlockType::WATER, kChunkHeight);
  pour(BlockType::LAVA, kLavaFallTop);
}

} // namespace caves
