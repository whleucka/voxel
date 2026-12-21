#include "biome/lakes.hpp"
#include "biome/climate.hpp"
#include "biome/biome.hpp"
#include "core/constants.hpp"
#include "core/settings.hpp"
#include "util/worldgen_rng.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/gtc/noise.hpp>
#include <memory>
#include <random>
#include <unordered_map>
#include <vector>

namespace lakes {
namespace {

constexpr float kShoreFrequency = 0.09f; // how often the shore wobbles in and out
constexpr uint8_t kNoRise = 255;

// One square's lake: a grid of columns round it, each with its water's depth
// (0 outside the lake) and whether it's shore or beach.
struct Lake {
  glm::ivec2 lo;  // world x, z of cells[0]
  int size = 0;   // the grid is size x size
  int level = 0;  // the water fills up to (not including) this y
  struct Cell {
    uint8_t depth = 0;
    uint8_t rise = kNoRise; // the bank: the ground at most this far above the water
    bool near = false;
    bool sand = false;
  };
  std::vector<Cell> cells;
  const Cell *at(int wx, int wz) const {
    const int i = wx - lo.x, j = wz - lo.y;
    if (i < 0 || j < 0 || i >= size || j >= size) return nullptr;
    return &cells[i + size * j];
  }
};

int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

int heightAt(int wx, int wz) {
  return std::min(Biome::getHeight({wx, wz}), kChunkHeight - 1);
}

// A lake at a spot in square (cx, cz) drawn from rng, if the land there
// suits one.
std::unique_ptr<Lake> tryLake(int cx, int cz, std::mt19937 &rng) {
  const glm::ivec2 centre(cx * kCell + kMargin + static_cast<int>(rng() % (kCell - 2 * kMargin)),
                          cz * kCell + kMargin + static_cast<int>(rng() % (kCell - 2 * kMargin)));
  const float radius = float(kMinRadius + static_cast<int>(rng() % (kMaxRadius - kMinRadius + 1)));
  const int deepest = kMinDepth + static_cast<int>(rng() % (kMaxDepth - kMinDepth + 1));
  const glm::vec2 phase(float(rng() % 1000), float(rng() % 1000));

  // Quick no: the middle is in the sea, or up against the top of the world.
  const int middle = heightAt(centre.x, centre.y);
  if (middle <= kSeaLevel + 2 || middle >= kChunkHeight - kMaxBank - 8) return nullptr;

  auto lake = std::make_unique<Lake>();
  const int half = static_cast<int>(std::ceil(radius * (1.0f + kWobble))) + kBankReach + 2;
  lake->size = 2 * half + 1;
  lake->lo = centre - glm::ivec2(half);
  const int n = lake->size;
  static_assert(kMargin > kMaxRadius * (1.0f + kWobble) + kBankReach + 2, "a lake fits its square");

  // How far out each column is, as a share of the shore's distance there:
  // under 1 is in the lake.
  std::vector<float> out(n * n);
  std::vector<int> ground(n * n);
  for (int j = 0; j < n; ++j)
    for (int i = 0; i < n; ++i) {
      const glm::vec2 p(lake->lo.x + i, lake->lo.y + j);
      const float shore =
          radius * (1.0f + kWobble * glm::perlin(p * kShoreFrequency + phase));
      out[i + n * j] = glm::length(p - glm::vec2(centre)) / shore;
      ground[i + n * j] = heightAt(lake->lo.x + i, lake->lo.y + j);
    }
  auto inside = [&](int i, int j) {
    return i >= 0 && j >= 0 && i < n && j < n && out[i + n * j] < 1.0f;
  };
  // How far each column is from the water (0 in it), up to kBankReach + 2.
  constexpr int kFar = kBankReach + 2;
  std::vector<float> away(n * n, float(kFar));
  for (int j = 0; j < n; ++j)
    for (int i = 0; i < n; ++i) {
      float &d = away[i + n * j];
      if (inside(i, j)) {
        d = 0.0f;
        continue;
      }
      for (int dj = -kFar; dj <= kFar; ++dj)
        for (int di = -kFar; di <= kFar; ++di)
          if (inside(i + di, j + dj)) d = std::min(d, std::sqrt(float(di * di + dj * dj)));
    }
  auto touches = [&](int i, int j, int reach) {
    return away[i + n * j] < reach + 0.5f;
  };

  // The water stands level with the lowest ground round its shore (the
  // columns touching it, corners too), so that holds it in everywhere.
  int low = kChunkHeight, cells = 0, top = 0;
  for (int j = 0; j < n; ++j)
    for (int i = 0; i < n; ++i) {
      if (inside(i, j)) {
        ++cells;
        top = std::max(top, ground[i + n * j]);
      } else if (touches(i, j, 1)) {
        low = std::min(low, ground[i + n * j]);
      }
    }
  const int level = low;
  if (cells < kMinCells || level <= kSeaLevel + 2 || level >= kChunkHeight - kBankReach - 8 ||
      top - level > kMaxBank)
    return nullptr;
  // The bank slopes down to the water, a block for each block nearer it, out
  // to kBankReach: the land just past that mustn't stand much higher, or the
  // slope would end in a cliff.
  for (int j = 0; j < n; ++j)
    for (int i = 0; i < n; ++i) {
      const float d = away[i + n * j];
      if (d > kBankReach && d <= kBankReach + 1.5f &&
          ground[i + n * j] > level + kBankReach + kMaxStep)
        return nullptr;
    }
  lake->level = level;

  lake->cells.resize(n * n);
  for (int j = 0; j < n; ++j)
    for (int i = 0; i < n; ++i) {
      Lake::Cell &c = lake->cells[i + n * j];
      const int g = ground[i + n * j];
      if (inside(i, j)) {
        const float s = out[i + n * j];
        c.depth = static_cast<uint8_t>(1 + std::lround((deepest - 1) * (1.0f - s * s)));
        c.near = c.sand = true;
      } else {
        const float d = away[i + n * j];
        if (d <= kBankReach) c.rise = static_cast<uint8_t>(d);
        c.near = touches(i, j, kNear);
        // A beach where the shore is just above the water, below the snow.
        c.sand = touches(i, j, 1) && g <= level + 1 &&
                 level + 1 < climate::snowLine(lake->lo.x + i, lake->lo.y + j);
      }
    }
  return lake;
}

std::unique_ptr<Lake> makeLake(int cx, int cz) {
  uint64_t h = worldgen::mix(g_settings.world_seed ^ 0x1a4eu);
  h = worldgen::mix(h ^ static_cast<uint32_t>(cx));
  h = worldgen::mix(h ^ static_cast<uint32_t>(cz));
  std::mt19937 rng(static_cast<uint32_t>(h ^ (h >> 32)));
  if (static_cast<int>(rng() % 100) >= kOdds) return nullptr;
  for (int i = 0; i < kTries; ++i)
    if (auto lake = tryLake(cx, cz, rng)) return lake;
  return nullptr;
}

// Each worker thread keeps the lakes it has looked at, by square, seed and generator version.
const Lake *lakeFor(int cx, int cz) {
  thread_local std::unordered_map<uint64_t, std::unique_ptr<Lake>> cache;
  uint32_t ox, oz;
  std::memcpy(&ox, &g_settings.noise_offset.x, sizeof ox);
  std::memcpy(&oz, &g_settings.noise_offset.y, sizeof oz);
  uint64_t key = worldgen::mix(g_settings.world_seed);
  key = worldgen::mix(key ^ ox);
  key = worldgen::mix(key ^ oz);
  key = worldgen::mix(key ^ g_settings.worldgen); // lakes follow the climate, which follows the version
  key = worldgen::mix(key ^ static_cast<uint32_t>(cx));
  key = worldgen::mix(key ^ static_cast<uint32_t>(cz));
  auto it = cache.find(key);
  if (it == cache.end()) {
    if (cache.size() > 4096) cache.clear();
    it = cache.emplace(key, makeLake(cx, cz)).first;
  }
  return it->second.get();
}

} // namespace

Column at(int wx, int wz, int h) {
  Column col{h};
  const Lake *lake = lakeFor(floorDiv(wx, kCell), floorDiv(wz, kCell));
  const Lake::Cell *c = lake ? lake->at(wx, wz) : nullptr;
  if (!c) return col;
  col.near = c->near;
  col.sand = c->sand;
  if (c->depth > 0) {
    col.ground = std::min(h, lake->level - c->depth);
    col.water = lake->level;
  } else if (c->rise != kNoRise) {
    col.ground = std::min(h, lake->level + c->rise);
  }
  return col;
}

} // namespace lakes
