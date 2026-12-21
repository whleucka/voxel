// World generation must be a pure function of (seed, chunk position): the same
// chunk has to come out identical on every machine and every reload, whatever
// order or thread it was generated on.
#include "doctest/doctest.h"
#include "biome/biome.hpp"
#include "biome/caves.hpp"
#include "biome/climate.hpp"
#include "biome/lakes.hpp"
#include "biome/biome_manager.hpp"
#include "block/block_data.hpp"
#include "block/flow.hpp"
#include "chunk/chunk.hpp"
#include "core/constants.hpp"
#include "core/seed.hpp"
#include "core/settings.hpp"
#include "test_util.hpp"
#include "world/world.hpp"
#include <algorithm>
#include <map>
#include <memory>
#include <tuple>
#include <set>
#include <thread>
#include <vector>

namespace {

std::vector<BlockType> blocksOf(const Chunk &c) {
  std::vector<BlockType> out;
  out.reserve(kChunkWidth * kChunkHeight * kChunkDepth);
  for (int y = 0; y < kChunkHeight; ++y)
    for (int z = 0; z < kChunkDepth; ++z)
      for (int x = 0; x < kChunkWidth; ++x) out.push_back(c.at(x, y, z));
  return out;
}

std::vector<BlockType> generate(int cx, int cz) {
  Chunk c(cx, cz);
  c.init();
  return blocksOf(c);
}

} // namespace

TEST_CASE("a chunk generates identically regardless of what ran before it") {
  // Covers several biomes, so trees, ores and the bedrock layer are exercised.
  for (int cx = -2; cx <= 2; ++cx) {
    for (int cz = -2; cz <= 2; ++cz) {
      auto first = generate(cx, cz);
      generate(cx + 7, cz - 3); // perturb any shared generator state
      auto second = generate(cx, cz);
      CHECK_MESSAGE(first == second, "chunk ", cx, ",", cz);
    }
  }
}

TEST_CASE("a chunk generates identically on another thread") {
  auto here = generate(1, -1);

  std::vector<BlockType> there;
  std::thread t([&] {
    generate(40, 40);
    there = generate(1, -1);
  });
  t.join();

  CHECK(here == there);
}

TEST_CASE("different seeds give different chunks") {
  uint32_t saved = g_settings.world_seed;
  g_settings.world_seed = 1;
  auto a = generate(0, 0);
  g_settings.world_seed = 2;
  auto b = generate(0, 0);
  g_settings.world_seed = saved;

  // Terrain shape follows noise_offset (unchanged here); the seeded parts
  // (bedrock mix, ores, tree shapes) must still differ.
  CHECK(a != b);
}

// ─── Old worlds keep their terrain ─────────────────────────────────────

namespace {

uint64_t fnv1a(const std::vector<BlockType> &blocks) {
  uint64_t h = 0xcbf29ce484222325ull;
  for (BlockType b : blocks) {
    h ^= static_cast<uint8_t>(b);
    h *= 0x100000001b3ull;
  }
  return h;
}

// Seeds the generator like a loaded world, and puts it back afterwards.
struct SeededWorld {
  uint32_t saved_seed = g_settings.world_seed;
  glm::vec2 saved_offset = g_settings.noise_offset;
  uint8_t saved_worldgen = g_settings.worldgen;
  SeededWorld(uint32_t seed, uint8_t version) {
    g_settings.world_seed = seed;
    g_settings.noise_offset = noiseOffsetFor(seed);
    g_settings.worldgen = version;
  }
  ~SeededWorld() {
    g_settings.world_seed = saved_seed;
    g_settings.noise_offset = saved_offset;
    g_settings.worldgen = saved_worldgen;
  }
};

} // namespace

TEST_CASE("version 1 terrain is block-for-block what it was before caves") {
  // Recorded on main at 8288eb2, before caves existed. A world saved
  // before caves must regenerate exactly, or edits land on the wrong terrain.
  SeededWorld world(12345, worldgen::kOriginal);
  const std::pair<glm::ivec2, uint64_t> golden[] = {
      {{0, 0}, 7253626337975457968ull},    {{5, -3}, 9952782697928643798ull},
      {{-20, 14}, 10457763427820496660ull}, {{37, 2}, 3171172932800387816ull},
      {{-8, -40}, 7604037320953062175ull},  {{90, 61}, 3652691629932540463ull},
  };
  for (const auto &[pos, hash] : golden) {
    CAPTURE(pos.x);
    CAPTURE(pos.y);
    CHECK(fnv1a(generate(pos.x, pos.y)) == hash);
  }
}

TEST_CASE("version 3 terrain is block-for-block what it was before gem pockets") {
  // Recorded on main at 7262f84, before version 4. Worlds made with caves
  // and chests must regenerate exactly, or edits land on the wrong terrain.
  SeededWorld world(12345, worldgen::kChests);
  const std::pair<glm::ivec2, uint64_t> golden[] = {
      {{0, 0}, 7253626337975457968ull},      {{5, -3}, 9952782697928643798ull},
      {{-20, 14}, 4628817095330574992ull},   {{37, 2}, 15918804729390741490ull},
      {{-8, -40}, 2036547142840156546ull},   {{90, 61}, 3652691629932540463ull},
      {{-40, -40}, 11627408748525792241ull}, {{20, 20}, 7543263588685442860ull},
  };
  for (const auto &[pos, hash] : golden) {
    CAPTURE(pos.x);
    CAPTURE(pos.y);
    CHECK(fnv1a(generate(pos.x, pos.y)) == hash);
  }
}

TEST_CASE("version 4 terrain is block-for-block what it was before cave rooms") {
  SeededWorld world(12345, worldgen::kPockets);
  const std::pair<glm::ivec2, uint64_t> golden[] = {
      {{0, 0}, 15990417736575297952ull},     {{5, -3}, 17682583551023169804ull},
      {{-20, 14}, 8197031622458482333ull},   {{37, 2}, 2454193737634482255ull},
      {{-8, -40}, 11389343274010357360ull},  {{90, 61}, 18059106823071587643ull},
      {{-40, -40}, 2056980498654124889ull},  {{20, 20}, 7434592498413195312ull},
  };
  for (const auto &[pos, hash] : golden) {
    CAPTURE(pos.x);
    CAPTURE(pos.y);
    CHECK(fnv1a(generate(pos.x, pos.y)) == hash);
  }
}

// ─── Caves (version 2) ─────────────────────────────────────────────────

namespace {

int surfaceOf(int wx, int wz) {
  return std::min(Biome::getHeight({wx, wz}), kChunkHeight - 1);
}

bool isLog(BlockType b) {
  return b == BlockType::OAK_LOG || b == BlockType::PINE_LOG || b == BlockType::PALM_LOG ||
         b == BlockType::CHERRY_LOG;
}

// Chunks spread over land, coast and sea for seed 12345.
const glm::ivec2 kSample[] = {{-40, -40}, {-40, 0}, {-20, 20}, {0, -20}, {0, 40},
                              {20, -40},  {20, 20}, {40, 0},   {40, 40}, {-60, 10}};

// Cave cells: air (or what decorate() puts in a cave) below the ground.
bool inCave(BlockType b) {
  return b == BlockType::AIR || b == BlockType::WATER || b == BlockType::GLOW_CRYSTAL;
}

} // namespace

TEST_CASE("version 2 carves caves; version 1 has none") {
  for (uint8_t version : {worldgen::kOriginal, worldgen::kCaves}) {
    SeededWorld world(12345, version);
    long carved = 0;
    for (glm::ivec2 pos : kSample) {
      Chunk c(pos.x, pos.y);
      c.init();
      for (int x = 0; x < kChunkWidth; ++x)
        for (int z = 0; z < kChunkDepth; ++z) {
          int h = surfaceOf(pos.x * kChunkWidth + x, pos.y * kChunkDepth + z);
          for (int y = 0; y < h; ++y) carved += c.at(x, y, z) == BlockType::AIR;
        }
    }
    CAPTURE(version);
    if (version == worldgen::kOriginal) CHECK(carved == 0);
    else CHECK(carved > 500);
  }
}

TEST_CASE("caves follow one world-wide pattern, so they meet across chunk borders") {
  SeededWorld world(12345, worldgen::kCaves);
  // Two neighbours: x = 15 of one and x = 0 of the next are side by side.
  for (glm::ivec2 pos : {glm::ivec2{-40, 0}, glm::ivec2{-39, 0}, glm::ivec2{20, 20}}) {
    Chunk c(pos.x, pos.y);
    c.init();
    for (int x : {0, 7, 15})
      for (int z : {0, 15}) {
        int wx = pos.x * kChunkWidth + x, wz = pos.y * kChunkDepth + z;
        int h = surfaceOf(wx, wz);
        for (int y = 1; y < h; ++y) {
          CAPTURE(wx);
          CAPTURE(y);
          CAPTURE(wz);
          if (caves::isTunnel({wx, y, wz})) CHECK(inCave(c.at(x, y, z)));
          else CHECK(c.at(x, y, z) != BlockType::AIR);
        }
      }
  }
}

TEST_CASE("caves keep away from the sea and only open onto high ground") {
  SeededWorld world(12345, worldgen::kCaves);
  long openings = 0;
  for (glm::ivec2 pos : kSample) {
    Chunk c(pos.x, pos.y);
    c.init();
    for (int x = 0; x < kChunkWidth; ++x)
      for (int z = 0; z < kChunkDepth; ++z) {
        int h = surfaceOf(pos.x * kChunkWidth + x, pos.y * kChunkDepth + z);
        if (h > 0 && c.at(x, h - 1, z) == BlockType::AIR) {
          ++openings;
          CHECK(h > kSeaLevel + caves::kOpenAbove);
        }
        for (int y = caves::kFloor; y < h; ++y) {
          if (c.at(x, y, z) != BlockType::AIR) continue;
          // No sea or lake water (water at or above its column's ground) next to a cave.
          const glm::ivec3 sides[] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, 1, 0}};
          for (glm::ivec3 d : sides) {
            int nx = x + d.x, ny = y + d.y, nz = z + d.z;
            if (nx < 0 || nx >= kChunkWidth || nz < 0 || nz >= kChunkDepth) continue;
            int nh = surfaceOf(pos.x * kChunkWidth + nx, pos.y * kChunkDepth + nz);
            if (ny >= nh) CHECK(c.at(nx, ny, nz) != BlockType::WATER);
          }
        }
      }
  }
  CHECK(openings > 0);
}

TEST_CASE("no tree floats over a cave mouth") {
  SeededWorld world(12345, worldgen::kCaves);
  for (glm::ivec2 pos : kSample) {
    Chunk c(pos.x, pos.y);
    c.init();
    for (int x = 0; x < kChunkWidth; ++x)
      for (int z = 0; z < kChunkDepth; ++z)
        for (int y = 1; y < kChunkHeight; ++y)
          if (isLog(c.at(x, y, z))) CHECK(c.at(x, y - 1, z) != BlockType::AIR);
  }
}

TEST_CASE("caves hold glow crystals, shallow pools and extra gems") {
  auto gemsIn = [](const Chunk &c) {
    long n = 0;
    for (int y = 0; y < kChunkHeight; ++y)
      for (int z = 0; z < kChunkDepth; ++z)
        for (int x = 0; x < kChunkWidth; ++x) {
          BlockType b = c.at(x, y, z);
          n += b == BlockType::DIAMOND_ORE || b == BlockType::EMERALD_ORE ||
               b == BlockType::RUBY_ORE;
        }
    return n;
  };
  auto solid = [](BlockType b) {
    return b != BlockType::AIR && b != BlockType::WATER && b != BlockType::GLOW_CRYSTAL;
  };

  long gems_v1 = 0;
  {
    SeededWorld world(12345, worldgen::kOriginal);
    for (glm::ivec2 pos : kSample) {
      Chunk c(pos.x, pos.y);
      c.init();
      gems_v1 += gemsIn(c);
    }
  }

  SeededWorld world(12345, worldgen::kCaves);
  long crystals = 0, pools = 0, gems_v2 = 0;
  for (glm::ivec2 pos : kSample) {
    Chunk c(pos.x, pos.y);
    c.init();
    gems_v2 += gemsIn(c);
    for (int x = 0; x < kChunkWidth; ++x)
      for (int z = 0; z < kChunkDepth; ++z) {
        int h = surfaceOf(pos.x * kChunkWidth + x, pos.y * kChunkDepth + z);
        for (int y = 1; y < h; ++y) {
          CAPTURE(y);
          BlockType b = c.at(x, y, z);
          if (b == BlockType::GLOW_CRYSTAL) {
            ++crystals;
            CHECK(y < kSeaLevel - 15);
            CHECK((solid(c.at(x, y - 1, z)) || solid(c.at(x, y + 1, z))));
          } else if (b == BlockType::WATER) {
            ++pools;
            CHECK(y < kSeaLevel - 25);
            CHECK(solid(c.at(x, y - 1, z)));             // on rock...
            CHECK(c.at(x, y + 1, z) != BlockType::WATER); // ...one block deep
          }
        }
      }
  }
  CHECK(crystals > 0);
  CHECK(pools > 0);
  CHECK(gems_v2 > gems_v1);
}

// ─── Treasure (version 3) ──────────────────────────────────────────────

TEST_CASE("version 3 is version 2 plus treasure chests, and nothing else") {
  int chests = 0;
  for (const glm::ivec2 &c : kSample) {
    CAPTURE(c.x);
    CAPTURE(c.y);
    std::vector<BlockType> v2, v3;
    {
      SeededWorld world(12345, worldgen::kCaves);
      v2 = generate(c.x, c.y);
    }
    {
      SeededWorld world(12345, worldgen::kChests);
      v3 = generate(c.x, c.y);
    }
    for (BlockType &b : v3)
      if (b == BlockType::TREASURE_CHEST) {
        b = BlockType::AIR; // a chest only ever fills cave air
        ++chests;
      }
    CHECK(v3 == v2);
  }
  CHECK(chests <= 2); // rare
}

TEST_CASE("treasure chests are rare, deep, and tucked into cave nooks") {
  SeededWorld world(12345, worldgen::kChests);
  int chests = 0, chunks = 0;
  for (int cx = -12; cx < 12; ++cx)
    for (int cz = -12; cz < 12; ++cz) {
      Chunk c(cx, cz);
      c.init();
      ++chunks;
      for (int y = 0; y < kChunkHeight; ++y)
        for (int z = 0; z < kChunkDepth; ++z)
          for (int x = 0; x < kChunkWidth; ++x) {
            if (c.at(x, y, z) != BlockType::TREASURE_CHEST) continue;
            ++chests;
            CAPTURE(cx);
            CAPTURE(cz);
            CHECK(y < kSeaLevel - caves::kTreasureDepth);
            CHECK(y >= caves::kFloor);
            auto rock = [&](int dx, int dy, int dz) {
              BlockType b = c.at(x + dx, y + dy, z + dz);
              return b != BlockType::AIR && !isLiquid(b) && b != BlockType::GLOW_CRYSTAL;
            };
            CHECK(rock(0, -1, 0)); // on the floor
            CHECK(rock(1, 0, 0) + rock(-1, 0, 0) + rock(0, 0, 1) + rock(0, 0, -1) >= 3);
            // Never in sight of the sky: under the ground.
            CHECK(y < surfaceOf(cx * kChunkWidth + x, cz * kChunkDepth + z));
          }
    }
  CHECK(chests > 0);                                 // they exist...
  CHECK(chests <= chunks / static_cast<int>(caves::kTreasureOdds) * 2 + 2); // ...but rarely
  // And the same again: generation is a pure function of seed and position.
  Chunk again(-12, -12), first(-12, -12);
  again.init();
  first.init();
  CHECK(blocksOf(again) == blocksOf(first));
}

// ─── Gem pockets and a bedrock floor (version 4) ───────────────────────

namespace {

bool isGem(BlockType b) {
  return b == BlockType::DIAMOND_ORE || b == BlockType::EMERALD_ORE || b == BlockType::RUBY_ORE;
}

} // namespace

TEST_CASE("version 4 keeps bedrock to the floor") {
  SeededWorld world(12345, worldgen::kPockets);
  for (glm::ivec2 pos : kSample) {
    Chunk c(pos.x, pos.y);
    c.init();
    CAPTURE(pos.x);
    CAPTURE(pos.y);
    long floor = 0, above = 0;
    for (int y = 0; y < kChunkHeight; ++y)
      for (int z = 0; z < kChunkDepth; ++z)
        for (int x = 0; x < kChunkWidth; ++x) {
          if (c.at(x, y, z) != BlockType::BEDROCK) continue;
          (y < 4 ? floor : above) += 1;
        }
    CHECK(above == 0);
    CHECK(floor >= kChunkWidth * kChunkDepth); // y 0 is solid, and a rough edge above
    for (int z = 0; z < kChunkDepth; ++z)
      for (int x = 0; x < kChunkWidth; ++x) CHECK(c.at(x, 0, z) == BlockType::BEDROCK);
  }
}

TEST_CASE("version 4 gems come in rare, deep pockets of one kind") {
  long gems_v3 = 0, gems_v4 = 0;
  for (glm::ivec2 pos : kSample) {
    SeededWorld world(12345, worldgen::kChests);
    for (BlockType b : generate(pos.x, pos.y)) gems_v3 += isGem(b);
  }
  SeededWorld world(12345, worldgen::kPockets);
  int with_pockets = 0, chunks = 0;
  for (int cx = -6; cx < 6; ++cx)
    for (int cz = -6; cz < 6; ++cz) {
      Chunk c(cx, cz);
      c.init();
      ++chunks;
      bool any = false;
      for (int y = 0; y < kChunkHeight; ++y)
        for (int z = 0; z < kChunkDepth; ++z)
          for (int x = 0; x < kChunkWidth; ++x) {
            BlockType b = c.at(x, y, z);
            if (!isGem(b)) continue;
            any = true;
            CAPTURE(cx);
            CAPTURE(cz);
            CHECK(y < kSeaLevel - caves::kPocketDepth);
            CHECK(y >= caves::kPocketFloor);
            // Part of a clump: a gem of the same kind right next to it.
            auto same = [&](int dx, int dy, int dz) {
              int a = x + dx, b2 = z + dz;
              return a >= 0 && a < kChunkWidth && b2 >= 0 && b2 < kChunkDepth &&
                     c.at(a, y + dy, b2) == b;
            };
            CHECK((same(1, 0, 0) || same(-1, 0, 0) || same(0, 1, 0) || same(0, -1, 0) ||
                   same(0, 0, 1) || same(0, 0, -1)));
          }
      with_pockets += any;
    }
  CHECK(with_pockets > 0);           // they exist...
  CHECK(with_pockets < chunks * 3 / 4); // ...but plenty of chunks have none
  for (glm::ivec2 pos : kSample)
    for (BlockType b : generate(pos.x, pos.y)) gems_v4 += isGem(b);
  CHECK(gems_v4 * 3 < gems_v3);       // far fewer than version 3
}

// ─── Rooms (version 5) ─────────────────────────────────────────────────

TEST_CASE("version 5 caves open into rooms, joined to the tunnels") {
  SeededWorld world(12345, worldgen::kRooms);
  int rooms = 0, squares = 0;
  for (int sx = -4; sx < 4; ++sx)
    for (int sz = -4; sz < 4; ++sz) {
      ++squares;
      std::optional<caves::Room> room = caves::roomIn(sx, sz);
      if (!room) continue;
      ++rooms;
      CAPTURE(sx);
      CAPTURE(sz);
      // Inside its own square, and grown from a tunnel.
      CHECK(room->centre.x >= sx * caves::kRoomCell);
      CHECK(room->centre.x < (sx + 1) * caves::kRoomCell);
      CHECK(room->centre.z >= sz * caves::kRoomCell);
      CHECK(room->centre.z < (sz + 1) * caves::kRoomCell);
      CHECK(caves::isTunnel(room->centre));
      CHECK(room->radius.x >= caves::kRoomMinRadius);
      CHECK(room->radius.x <= caves::kRoomMaxRadius);
      CHECK(room->radius.y >= caves::kRoomMinHalfHeight);
      CHECK(room->radius.y <= caves::kRoomMaxHalfHeight);
      CHECK(room->centre.y > caves::kFloor);
      if (rooms > 3) continue; // generating chunks is slow: check a few
      // Its middle is open in the generated world, across chunk borders.
      int open = 0, cells = 0;
      const glm::ivec3 half = glm::ivec3(room->radius / 2.0f);
      std::map<glm::ivec2, std::vector<BlockType>, bool (*)(glm::ivec2, glm::ivec2)> chunks(
          [](glm::ivec2 a, glm::ivec2 b) { return a.x != b.x ? a.x < b.x : a.y < b.y; });
      for (int x = -half.x; x <= half.x; ++x)
        for (int z = -half.z; z <= half.z; ++z)
          for (int y = -1; y <= 1; ++y) {
            glm::ivec3 w = room->centre + glm::ivec3(x, y, z);
            glm::ivec2 c(w.x >> 4, w.z >> 4);
            auto it = chunks.find(c);
            if (it == chunks.end()) it = chunks.emplace(c, generate(c.x, c.y)).first;
            BlockType b = it->second[(w.x & 15) + kChunkWidth * ((w.z & 15) + kChunkDepth * w.y)];
            ++cells;
            open += b == BlockType::AIR || b == BlockType::WATER || b == BlockType::GLOW_CRYSTAL;
          }
      CHECK(open * 10 >= cells * 9);
    }
  CHECK(rooms * 8 >= squares); // common enough to find
  CHECK(rooms < squares);      // but not everywhere
  // The same answer again, whatever was cached in between.
  std::optional<caves::Room> first = caves::roomIn(1, 1);
  {
    SeededWorld other(999, worldgen::kRooms);
    caves::roomIn(1, 1);
  }
  std::optional<caves::Room> again = caves::roomIn(1, 1);
  REQUIRE(first.has_value() == again.has_value());
  if (first) CHECK(first->centre == again->centre);
}

TEST_CASE("version 5 terrain is block-for-block what it was before cave pools") {
  // Recorded before version 6, which changed only cave water.
  SeededWorld world(12345, worldgen::kRooms);
  const std::pair<glm::ivec2, uint64_t> golden[] = {
      {{0, 0}, 15990417736575297952ull},     {{5, -3}, 17682583551023169804ull},
      {{-20, 14}, 14835799640475723344ull},  {{37, 2}, 2454193737634482255ull},
      {{-8, -40}, 11389343274010357360ull},  {{90, 61}, 18059106823071587643ull},
      {{-40, -40}, 2056980498654124889ull},  {{20, 20}, 7434592498413195312ull},
  };
  for (const auto &[pos, hash] : golden) {
    CAPTURE(pos.x);
    CAPTURE(pos.y);
    CHECK(fnv1a(generate(pos.x, pos.y)) == hash);
  }
}

// ─── Pools (version 6) ─────────────────────────────────────────────────

namespace {

// Cave water in a chunk: water below the ground.
long caveWaterIn(const Chunk &c, glm::ivec2 pos) {
  long n = 0;
  for (int z = 0; z < kChunkDepth; ++z)
    for (int x = 0; x < kChunkWidth; ++x) {
      int h = surfaceOf(pos.x * kChunkWidth + x, pos.y * kChunkDepth + z);
      for (int y = 0; y < h; ++y) n += c.at(x, y, z) == BlockType::WATER;
    }
  return n;
}

} // namespace

TEST_CASE("version 6 is version 5 but for cave water") {
  for (const glm::ivec2 &pos : kSample) {
    std::vector<BlockType> v5, v6;
    {
      SeededWorld world(12345, worldgen::kRooms);
      v5 = generate(pos.x, pos.y);
    }
    {
      SeededWorld world(12345, worldgen::kPools);
      v6 = generate(pos.x, pos.y);
    }
    CAPTURE(pos.x);
    CAPTURE(pos.y);
    // Old pools dried up, new ones filled (some in rock a bowl dug out).
    long other = 0;
    for (size_t i = 0; i < v5.size(); ++i)
      other += v5[i] != v6[i] && v5[i] != BlockType::WATER && v6[i] != BlockType::WATER;
    CHECK(other == 0);
  }
}

TEST_CASE("version 6 pools fill hollows: walled in, 2-3 deep, never a lone block") {
  auto solid = [](BlockType b) {
    return b != BlockType::AIR && b != BlockType::WATER && b != BlockType::GLOW_CRYSTAL &&
           b != BlockType::TREASURE_CHEST;
  };
  long pools = 0;
  for (const glm::ivec2 &pos : kSample) {
    SeededWorld world(12345, worldgen::kPools);
    Chunk c(pos.x, pos.y);
    c.init();
    CAPTURE(pos.x);
    CAPTURE(pos.y);
    std::vector<bool> seen(kChunkWidth * kChunkHeight * kChunkDepth, false);
    auto index = [](glm::ivec3 p) { return p.x + kChunkWidth * (p.z + kChunkDepth * p.y); };
    for (int z = 0; z < kChunkDepth; ++z)
      for (int x = 0; x < kChunkWidth; ++x) {
        int h = surfaceOf(pos.x * kChunkWidth + x, pos.y * kChunkDepth + z);
        for (int y = 0; y < h; ++y) {
          if (c.at(x, y, z) != BlockType::WATER || seen[index({x, y, z})]) continue;
          // One pool: the water joined to this block.
          ++pools;
          std::vector<glm::ivec3> body{{x, y, z}};
          seen[index({x, y, z})] = true;
          for (size_t i = 0; i < body.size(); ++i) {
            const glm::ivec3 p = body[i];
            CAPTURE(p.x);
            CAPTURE(p.y);
            CAPTURE(p.z);
            CHECK(p.y < kSeaLevel - caves::kPoolDepth);
            REQUIRE(p.x > 0);
            REQUIRE(p.x < kChunkWidth - 1);
            REQUIRE(p.z > 0);
            REQUIRE(p.z < kChunkDepth - 1);
            for (glm::ivec3 d : {glm::ivec3{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1},
                                 {0, -1, 0}, {0, 1, 0}}) {
              const glm::ivec3 q = p + d;
              const BlockType b = c.at(q.x, q.y, q.z);
              if (b == BlockType::WATER) {
                if (!seen[index(q)]) {
                  seen[index(q)] = true;
                  body.push_back(q);
                }
              } else if (d.y <= 0) {
                CHECK(solid(b)); // rock below and round it
              } else {
                CHECK((b == BlockType::AIR || solid(b))); // open, or under rock
              }
            }
          }
          // A flat surface, 2-3 deep, at least 4 blocks across the top.
          int top = 0, bottom = kChunkHeight;
          for (glm::ivec3 p : body) {
            top = std::max(top, p.y);
            bottom = std::min(bottom, p.y);
          }
          int surface = 0;
          for (glm::ivec3 p : body)
            if (c.at(p.x, p.y + 1, p.z) != BlockType::WATER) {
              CHECK(p.y == top);
              ++surface;
            }
          CHECK(top - bottom + 1 >= caves::kPoolMinDepth);
          CHECK(top - bottom + 1 <= caves::kPoolMaxDepth);
          CHECK(surface >= caves::kPoolMinSurface);
          CHECK(surface <= caves::kPoolMaxSurface);
        }
      }
  }
  CHECK(pools > 0);
}

TEST_CASE("version 6 has about as much cave water as version 5") {
  // A wide patch: pools are few, so ten chunks would say little.
  long water[2] = {0, 0};
  const uint8_t versions[2] = {worldgen::kRooms, worldgen::kPools};
  for (int v = 0; v < 2; ++v) {
    SeededWorld world(12345, versions[v]);
    for (int cx = -6; cx < 6; ++cx)
      for (int cz = -6; cz < 6; ++cz) {
        Chunk c(cx, cz);
        c.init();
        water[v] += caveWaterIn(c, {cx, cz});
      }
  }
  CAPTURE(water[0]);
  CAPTURE(water[1]);
  CHECK(water[1] * 2 >= water[0]);
  CHECK(water[1] <= water[0] * 2);
}

// ─── Plants (version 7) ────────────────────────────────────────────────

namespace {

bool grownWild(BlockType b) {
  return isPlant(b) || b == BlockType::CACTUS || isCoral(b);
}

// The chunks round the first one of `biome` that are that biome too.
std::vector<glm::ivec2> chunksOf(BiomeType biome, int want) {
  std::vector<glm::ivec2> out;
  auto home = findBiomeChunk(biome);
  REQUIRE(home);
  for (int r = 0; r < 12 && static_cast<int>(out.size()) < want; ++r)
    for (int dx = -r; dx <= r; ++dx)
      for (int dz = -r; dz <= r; ++dz) {
        if (std::abs(dx) != r && std::abs(dz) != r) continue;
        glm::ivec2 c = *home + glm::ivec2(dx, dz);
        if (static_cast<int>(out.size()) < want &&
            BiomeManager::getBiomeForChunk(c.x, c.y) == biome)
          out.push_back(c);
      }
  return out;
}

// How many of each block grew in `chunks`, above and below the ground.
struct Census {
  std::map<BlockType, int> surface, caves;
};
Census census(const std::vector<glm::ivec2> &chunks) {
  Census n;
  for (glm::ivec2 pos : chunks) {
    Chunk c(pos.x, pos.y);
    c.init();
    for (int z = 0; z < kChunkDepth; ++z)
      for (int x = 0; x < kChunkWidth; ++x) {
        int h = surfaceOf(pos.x * kChunkWidth + x, pos.y * kChunkDepth + z);
        for (int y = 1; y < kChunkHeight; ++y) {
          BlockType b = c.at(x, y, z);
          if (grownWild(b)) ++(y < h - 3 ? n.caves : n.surface)[b];
        }
      }
  }
  return n;
}

} // namespace

TEST_CASE("version 7 is version 6 with plants added in the air and water") {
  for (const glm::ivec2 &pos : kSample) {
    std::vector<BlockType> v6, v7;
    {
      SeededWorld world(12345, worldgen::kPools);
      v6 = generate(pos.x, pos.y);
    }
    {
      SeededWorld world(12345, worldgen::kPlants);
      v7 = generate(pos.x, pos.y);
    }
    CAPTURE(pos.x);
    CAPTURE(pos.y);
    long other = 0;
    for (size_t i = 0; i < v6.size(); ++i)
      if (v6[i] != v7[i])
        other += !grownWild(v7[i]) ||
                 (v6[i] != BlockType::AIR && v6[i] != BlockType::WATER);
    CHECK(other == 0);
  }
}

TEST_CASE("version 7 plants sit on their own ground") {
  SeededWorld world(12345, worldgen::kPlants);
  long plants = 0;
  for (const glm::ivec2 &pos : kSample) {
    Chunk c(pos.x, pos.y);
    c.init();
    for (int z = 0; z < kChunkDepth; ++z)
      for (int x = 0; x < kChunkWidth; ++x)
        for (int y = 1; y < kChunkHeight; ++y) {
          BlockType b = c.at(x, y, z), below = c.at(x, y - 1, z);
          if (!grownWild(b)) continue;
          ++plants;
          CAPTURE(blockName(b));
          CAPTURE(blockName(below));
          if (isCoral(b))
            CHECK((blocksMovement(below)));
          else
            CHECK(growsOn(b, below, isSolidGround(below)));
        }
  }
  CHECK(plants > 0);
}

TEST_CASE("each biome grows its own plants in version 7") {
  SeededWorld world(12345, worldgen::kPlants);
  using enum BlockType;
  auto has = [](const std::map<BlockType, int> &m, std::initializer_list<BlockType> any) {
    for (BlockType b : any)
      if (m.count(b)) return true;
    return false;
  };
  auto only = [](const std::map<BlockType, int> &m, std::set<BlockType> allowed) {
    for (const auto &[b, n] : m)
      if (!allowed.count(b)) {
        CAPTURE(blockName(b));
        return false;
      }
    return true;
  };

  SUBCASE("plains: tall grass, and patches of poppies, buttercups and cornflowers") {
    Census n = census(chunksOf(BiomeType::PLAINS, 12));
    CHECK(n.surface[TALL_GRASS] >= 12 * 5);
    CHECK(n.surface[TALL_GRASS] <= 12 * 30);
    CHECK(has(n.surface, {POPPY, BUTTERCUP, CORNFLOWER}));
    CHECK(only(n.surface, {TALL_GRASS, POPPY, BUTTERCUP, CORNFLOWER, SHELLS}));
  }
  SUBCASE("cherry groves: tulips and daisies") {
    Census n = census(chunksOf(BiomeType::CHERRY, 12));
    CHECK(n.surface[TALL_GRASS] > 0);
    CHECK(has(n.surface, {PINK_TULIP, DAISY}));
    CHECK(only(n.surface, {TALL_GRASS, PINK_TULIP, DAISY, SHELLS}));
  }
  SUBCASE("mountains: ferns, lavender, and mushrooms under the pines") {
    Census n = census(chunksOf(BiomeType::MOUNTAIN, 16));
    CHECK(n.surface[FERN] > 0);
    CHECK(has(n.surface, {RED_MUSHROOM, BROWN_MUSHROOM}));
    CHECK(only(n.surface, {FERN, LAVENDER, RED_MUSHROOM, BROWN_MUSHROOM}));
  }
  SUBCASE("tropics: hibiscus and berry bushes") {
    Census n = census(chunksOf(BiomeType::TROPICAL, 12));
    CHECK(n.surface[BERRY_BUSH] > 0);
    CHECK(has(n.surface, {HIBISCUS}));
    CHECK(only(n.surface, {TALL_GRASS, HIBISCUS, BERRY_BUSH, SHELLS}));
  }
  SUBCASE("deserts: cactus and dead bushes") {
    Census n = census(chunksOf(BiomeType::DESERT, 12));
    CHECK(n.surface[CACTUS] > 0);
    CHECK(n.surface[DEAD_BUSH] > 0);
    CHECK(only(n.surface, {CACTUS, DEAD_BUSH}));
  }
  SUBCASE("oceans: coral on the sea floor") {
    Census n = census(chunksOf(BiomeType::OCEAN, 16));
    CHECK(has(n.surface, {PINK_CORAL, BLUE_CORAL, YELLOW_CORAL}));
  }
}

TEST_CASE("version 7 has shells on beaches and mushrooms in caves") {
  SeededWorld world(12345, worldgen::kPlants);
  std::vector<glm::ivec2> all;
  for (int cx = -6; cx < 6; ++cx)
    for (int cz = -6; cz < 6; ++cz) all.push_back({cx, cz});
  Census n = census(all);
  CHECK(n.caves[BlockType::BROWN_MUSHROOM] > 0);
  CHECK(n.surface.count(BlockType::SHELLS) + n.caves.count(BlockType::SHELLS) > 0);
  for (const auto &[b, count] : n.caves) {
    CAPTURE(blockName(b));
    CHECK((b == BlockType::BROWN_MUSHROOM || isCoral(b)));
  }
}

// ─── Caverns (version 8) ───────────────────────────────────────────────

TEST_CASE("version 7 terrain is block-for-block what it was before caverns") {
  // Recorded before version 8.
  SeededWorld world(12345, worldgen::kPlants);
  const std::pair<glm::ivec2, uint64_t> golden[] = {
      {{0, 0}, 3895133770658151696ull},     {{5, -3}, 12194013895180316155ull},
      {{-20, 14}, 4517427413245667212ull},  {{37, 2}, 13525065162308365529ull},
      {{-8, -40}, 7272525566411466621ull},  {{90, 61}, 5214364092566246357ull},
      {{-40, -40}, 3590074716169945681ull}, {{20, 20}, 7434592498413195312ull},
  };
  for (const auto &[pos, hash] : golden) {
    CAPTURE(pos.x);
    CAPTURE(pos.y);
    CHECK(fnv1a(generate(pos.x, pos.y)) == hash);
  }
}

namespace {

// Cavern spots for seed 12345, on a coarse grid at y = 40 over 512 x 512
// blocks round the origin: whether each is open.
struct CavernScan {
  static constexpr int kStep = 4, kHalf = 256, kN = 2 * kHalf / kStep, kY = 40;
  std::vector<char> open = std::vector<char>(kN * kN, 0);
  CavernScan() {
    for (int i = 0; i < kN; ++i)
      for (int j = 0; j < kN; ++j) open[i + kN * j] = caves::isCavern(world(i, j));
  }
  static glm::ivec3 world(int i, int j) { return {i * kStep - kHalf, kY, j * kStep - kHalf}; }
  bool at(int i, int j) const { return open[i + kN * j]; }
};

// The cells of a generated chunk a test looks at, in world space.
BlockType blockAt(const Chunk &c, glm::ivec3 w) {
  return c.at(w.x - c.getPos().x * kChunkWidth, w.y, w.z - c.getPos().y * kChunkDepth);
}

} // namespace

TEST_CASE("version 8 opens great caverns, tens of blocks across, in some stretches of the world") {
  SeededWorld world(12345, worldgen::kCaverns);
  CavernScan scan;
  const int n = CavernScan::kN;
  long open = std::count(scan.open.begin(), scan.open.end(), 1);
  CHECK(open > 0);
  CHECK(open * 4 < long(scan.open.size())); // most of the rock stays solid
  // The widest cavern: its spots joined on the grid, measured across.
  std::vector<char> seen(scan.open.size(), 0);
  int widest = 0;
  for (int s = 0; s < n * n; ++s) {
    if (!scan.open[s] || seen[s]) continue;
    std::vector<int> stack{s};
    seen[s] = 1;
    int lo_i = n, hi_i = 0, lo_j = n, hi_j = 0;
    while (!stack.empty()) {
      const int k = stack.back();
      stack.pop_back();
      const int i = k % n, j = k / n;
      lo_i = std::min(lo_i, i), hi_i = std::max(hi_i, i);
      lo_j = std::min(lo_j, j), hi_j = std::max(hi_j, j);
      for (glm::ivec2 d : {glm::ivec2{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
        const int ni = i + d.x, nj = j + d.y;
        if (ni < 0 || nj < 0 || ni >= n || nj >= n) continue;
        const int nk = ni + n * nj;
        if (scan.open[nk] && !seen[nk]) seen[nk] = 1, stack.push_back(nk);
      }
    }
    widest = std::max(widest, std::max(hi_i - lo_i, hi_j - lo_j) * CavernScan::kStep);
  }
  CHECK(widest >= 40);
  // None in version 7.
  SeededWorld older(12345, worldgen::kPlants);
  for (int s = 0; s < n * n; s += 7) CHECK_FALSE(caves::isCavern(CavernScan::world(s % n, s / n)));
}

TEST_CASE("version 8 caverns are carved where isCavern says, across chunk borders, round their pillars") {
  SeededWorld world(12345, worldgen::kCaverns);
  CavernScan scan;
  const int n = CavernScan::kN;
  int chunks = 0, pillars = 0;
  for (int s = 0; s < n * n && chunks < 3; s += 37) {
    if (!scan.at(s % n, s / n)) continue;
    const glm::ivec3 spot = CavernScan::world(s % n, s / n);
    // The chunk holding it and its neighbour to the east share a border.
    const int cx = spot.x >> 4, cz = spot.z >> 4;
    for (int dx = 0; dx < 2; ++dx) {
      Chunk c(cx + dx, cz);
      c.init();
      for (int x : {0, 5, 10, 15})
        for (int z : {0, 7, 15}) {
          const int wx = (cx + dx) * kChunkWidth + x, wz = cz * kChunkDepth + z;
          for (int y = caves::kCavernBottom; y < caves::kCavernTop; ++y) {
            const glm::ivec3 w{wx, y, wz};
            CAPTURE(w);
            const BlockType b = blockAt(c, w);
            if (caves::isCavern(w))
              CHECK((y <= caves::kLavaSea ? b == BlockType::LAVA : inCave(b)));
            if (caves::inPillar(w)) {
              CHECK_FALSE(caves::isCavern(w));
              pillars += caves::isCavern(w + glm::ivec3(4, 0, 0)) ||
                         caves::isCavern(w - glm::ivec3(4, 0, 0));
            }
          }
        }
    }
    ++chunks;
  }
  CHECK(chunks == 3);
  CHECK(pillars > 0); // pillars stand where the cavern opens round them
}

TEST_CASE("version 8 fills the deepest caves with a lava sea, kept from any water") {
  SeededWorld world(12345, worldgen::kCaverns);
  CavernScan scan;
  std::vector<glm::ivec2> chunks(std::begin(kSample), std::end(kSample));
  // And a few under caverns, where the sea is most likely.
  for (int s = 0, n = CavernScan::kN; s < n * n && chunks.size() < std::size(kSample) + 4; s += 53)
    if (scan.at(s % n, s / n)) {
      const glm::ivec3 w = CavernScan::world(s % n, s / n);
      chunks.push_back({w.x >> 4, w.z >> 4});
    }
  long lava = 0;
  for (glm::ivec2 pos : chunks) {
    Chunk c(pos.x, pos.y);
    c.init();
    CAPTURE(pos);
    for (int z = 0; z < kChunkDepth; ++z)
      for (int x = 0; x < kChunkWidth; ++x) {
        const int h = surfaceOf(pos.x * kChunkWidth + x, pos.y * kChunkDepth + z);
        for (int y = 0; y < h; ++y) {
          const BlockType b = c.at(x, y, z);
          if (y >= caves::kFloor && y <= caves::kLavaSea) CHECK(b != BlockType::AIR);
          if (b != BlockType::LAVA) continue;
          ++lava;
          CHECK(y <= caves::kLavaSea);
          const glm::ivec3 sides[] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
          for (glm::ivec3 d : sides) {
            const glm::ivec3 q = glm::ivec3(x, y, z) + d;
            if (q.x < 0 || q.x >= kChunkWidth || q.z < 0 || q.z >= kChunkDepth) continue;
            CHECK_FALSE(isWater(c.at(q.x, q.y, q.z)));
          }
        }
      }
  }
  CHECK(lava > 100);
  // Not in version 7.
  SeededWorld older(12345, worldgen::kPlants);
  for (glm::ivec2 pos : chunks) {
    Chunk c(pos.x, pos.y);
    c.init();
    for (int y = 0; y < kChunkHeight; ++y)
      for (int z = 0; z < kChunkDepth; ++z)
        for (int x = 0; x < kChunkWidth; ++x) CHECK(c.at(x, y, z) != BlockType::LAVA);
  }
}

TEST_CASE("version 8 caverns keep under a roof of rock near the sea") {
  SeededWorld world(12345, worldgen::kCaverns);
  CavernScan scan;
  for (glm::ivec2 pos : kSample) {
    Chunk c(pos.x, pos.y);
    c.init();
    for (int x = 0; x < kChunkWidth; ++x)
      for (int z = 0; z < kChunkDepth; ++z) {
        const int wx = pos.x * kChunkWidth + x, wz = pos.y * kChunkDepth + z;
        int lowest = surfaceOf(wx, wz);
        for (int dx = -1; dx <= 1; ++dx)
          for (int dz = -1; dz <= 1; ++dz) lowest = std::min(lowest, surfaceOf(wx + dx, wz + dz));
        if (lowest > kSeaLevel + caves::kOpenAbove) continue; // high and dry
        for (int y = lowest - caves::kSafeRoof; y < lowest; ++y)
          CHECK_FALSE(caves::isCavern({wx, y, wz}));
      }
  }
}

// ─── Falls (version 9) ─────────────────────────────────────────────────

TEST_CASE("version 8 terrain is block-for-block what it was before falls") {
  // Recorded before version 9.
  SeededWorld world(12345, worldgen::kCaverns);
  const std::pair<glm::ivec2, uint64_t> golden[] = {
      {{0, 0}, 13072632716129402552ull},    {{5, -3}, 10713113599707749109ull},
      {{-20, 14}, 6640864784006645329ull},  {{37, 2}, 13525065162308365529ull},
      {{-8, -40}, 8036698485891750774ull},  {{90, 61}, 1273073798568804670ull},
      {{-40, -40}, 3590074716169945681ull}, {{20, 20}, 11625399793331430796ull},
  };
  for (const auto &[pos, hash] : golden) {
    CAPTURE(pos.x);
    CAPTURE(pos.y);
    CHECK(fnv1a(generate(pos.x, pos.y)) == hash);
  }
}

namespace {

// The chunks of a 16 x 16 square round the origin that have a fall in them,
// for seed 12345 at version 9, each generated once.
struct FallScan {
  std::vector<std::unique_ptr<Chunk>> chunks; // with a fall
  int water = 0, lava = 0;
  FallScan() {
    SeededWorld world(12345, worldgen::kFalls);
    for (int cz = -8; cz < 8; ++cz)
      for (int cx = -8; cx < 8; ++cx) {
        auto c = std::make_unique<Chunk>(cx, cz);
        c->init();
        bool w = false, l = false;
        for (int y = 0; y < kChunkHeight; ++y)
          for (int z = 0; z < kChunkDepth; ++z)
            for (int x = 0; x < kChunkWidth; ++x) {
              w = w || isFlowingWater(c->at(x, y, z));
              l = l || isFlowingLava(c->at(x, y, z));
            }
        water += w;
        lava += l;
        if (w || l) chunks.push_back(std::move(c));
      }
  }
  static const FallScan &get() {
    static FallScan scan;
    return scan;
  }
};

// A chunk's blocks as block/flow.hpp reads them: rock past its sides.
auto flowAtOf(const Chunk &c) {
  return [&c](glm::ivec3 p) {
    if (p.y < 0 || p.y >= kChunkHeight) return BlockType::AIR;
    if (p.x < 0 || p.x >= kChunkWidth || p.z < 0 || p.z >= kChunkDepth) return BlockType::STONE;
    return c.at(p.x, p.y, p.z);
  };
}

} // namespace

TEST_CASE("version 9 pours waterfalls and lavafalls from cave walls") {
  const FallScan &scan = FallScan::get();
  CHECK(scan.water >= 6);
  CHECK(scan.lava >= 2);
  // Each one falls a long way: a column of falling water or lava.
  for (const auto &c : scan.chunks) {
    int tallest = 0;
    for (int z = 0; z < kChunkDepth; ++z)
      for (int x = 0; x < kChunkWidth; ++x) {
        int run = 0;
        for (int y = 0; y < kChunkHeight; ++y) {
          const BlockType b = c->at(x, y, z);
          run = b == BlockType::WATER_FALL || b == BlockType::LAVA_FALL ? run + 1 : 0;
          tallest = std::max(tallest, run);
        }
      }
    CHECK(tallest >= caves::kFallMinDrop - 1);
  }
}

TEST_CASE("a fall is made settled: nothing round it would flow on in play") {
  for (const auto &cp : FallScan::get().chunks) {
    const Chunk &c = *cp;
    auto at = flowAtOf(c);
    std::set<std::tuple<int, int, int>> near;
    for (int y = 0; y < kChunkHeight; ++y)
      for (int z = 0; z < kChunkDepth; ++z)
        for (int x = 0; x < kChunkWidth; ++x) {
          const BlockType b = c.at(x, y, z);
          if (!isFlowingWater(b) && !isFlowingLava(b)) continue;
          // Kept off the chunk's border, and under the ground.
          CHECK(x > 0);
          CHECK(x < kChunkWidth - 1);
          CHECK(z > 0);
          CHECK(z < kChunkDepth - 1);
          for (int dy = -1; dy <= 1; ++dy)
            for (int dz = -1; dz <= 1; ++dz)
              for (int dx = -1; dx <= 1; ++dx) near.insert({x + dx, y + dy, z + dz});
        }
    for (const auto &[x, y, z] : near) {
      if (x < 0 || x >= kChunkWidth || z < 0 || z >= kChunkDepth) continue;
      CAPTURE(x);
      CAPTURE(y);
      CAPTURE(z);
      CHECK_FALSE(waterChangeAt(at, {x, y, z}));
      CHECK_FALSE(lavaChangeAt(at, {x, y, z}));
    }
  }
}

TEST_CASE("in version 9 water never touches lava: where a fall met it, it hardened") {
  for (const auto &cp : FallScan::get().chunks) {
    const Chunk &c = *cp;
    auto at = flowAtOf(c);
    for (int y = 1; y < kChunkHeight - 1; ++y)
      for (int z = 0; z < kChunkDepth; ++z)
        for (int x = 0; x < kChunkWidth; ++x) {
          if (!isLava(c.at(x, y, z))) continue;
          for (glm::ivec3 d : {glm::ivec3(1, 0, 0), glm::ivec3(-1, 0, 0), glm::ivec3(0, 1, 0),
                               glm::ivec3(0, -1, 0), glm::ivec3(0, 0, 1), glm::ivec3(0, 0, -1)})
            CHECK_FALSE(isWater(at(glm::ivec3(x, y, z) + d)));
        }
  }
}

// ─── Lakes (version 10) ────────────────────────────────────────────────

TEST_CASE("version 9 terrain is block-for-block what it was before lakes") {
  // Recorded before version 10.
  SeededWorld world(12345, worldgen::kFalls);
  const std::pair<glm::ivec2, uint64_t> golden[] = {
      {{0, 0}, 13072632716129402552ull},    {{5, -3}, 10713113599707749109ull},
      {{-20, 14}, 1680193859002207445ull},  {{37, 2}, 13525065162308365529ull},
      {{-8, -40}, 8036698485891750774ull},  {{90, 61}, 1273073798568804670ull},
      {{-40, -40}, 3590074716169945681ull}, {{20, 20}, 1165675625738615539ull},
  };
  for (const auto &[pos, hash] : golden) {
    CAPTURE(pos.x);
    CAPTURE(pos.y);
    CHECK(fnv1a(generate(pos.x, pos.y)) == hash);
  }
}


namespace {

// The lakes of seed 12345 at version 10 in a 1024-block square round the
// origin: each one's water columns, by its square.
struct LakeScan {
  std::map<std::pair<int, int>, std::vector<glm::ivec2>> lakes;
  std::map<std::pair<int, int>, int> levels;
  LakeScan() {
    SeededWorld world(12345, worldgen::kLakes);
    for (int wz = -512; wz < 512; ++wz)
      for (int wx = -512; wx < 512; ++wx) {
        const int h = std::min(Biome::getHeight({wx, wz}), kChunkHeight - 1);
        const lakes::Column c = lakes::at(wx, wz, h);
        if (!c.water) continue;
        const std::pair<int, int> sq{wx >= 0 ? wx / lakes::kCell : -1 - (-wx - 1) / lakes::kCell,
                                     wz >= 0 ? wz / lakes::kCell : -1 - (-wz - 1) / lakes::kCell};
        lakes[sq].push_back({wx, wz});
        auto [it, fresh] = levels.emplace(sq, c.water);
        if (!fresh) CHECK(it->second == c.water); // one level for a whole lake
      }
  }
  static const LakeScan &get() {
    static LakeScan scan;
    return scan;
  }
};

} // namespace

TEST_CASE("version 10 lays lakes on the land, above the sea") {
  const LakeScan &scan = LakeScan::get();
  CHECK(scan.lakes.size() >= 8); // of 64 squares
  for (const auto &[sq, level] : scan.levels) CHECK(level > kSeaLevel + 2);
  for (const auto &[sq, cells] : scan.lakes) CHECK(cells.size() >= size_t(lakes::kMinCells));
}

TEST_CASE("before version 10 there are no lakes") {
  SeededWorld world(12345, worldgen::kFalls);
  const auto &[sq, cells] = *LakeScan::get().lakes.begin();
  const glm::ivec2 c = cells[cells.size() / 2];
  auto chunk = generate(c.x >= 0 ? c.x / kChunkWidth : -1 - (-c.x - 1) / kChunkWidth,
                        c.y >= 0 ? c.y / kChunkDepth : -1 - (-c.y - 1) / kChunkDepth);
  const int lx = ((c.x % kChunkWidth) + kChunkWidth) % kChunkWidth;
  const int lz = ((c.y % kChunkDepth) + kChunkDepth) % kChunkDepth;
  for (int y = kSeaLevel + 1; y < kChunkHeight; ++y)
    CHECK(chunk[lx + kChunkWidth * (lz + kChunkDepth * y)] != BlockType::WATER);
}

TEST_CASE("a lake is made settled, sand-bedded and held in by its banks") {
  SeededWorld seeded(12345, worldgen::kLakes);
  const LakeScan &scan = LakeScan::get();
  int checked = 0;
  for (const auto &[sq, cells] : scan.lakes) {
    if (checked++ == 3) break;
    const int level = scan.levels.at(sq);
    World world;
    std::set<std::pair<int, int>> chunks;
    auto chunkOf = [](int w) { return w >= 0 ? w / kChunkWidth : -1 - (-w - 1) / kChunkWidth; };
    for (glm::ivec2 c : cells)
      for (int d = -1; d <= 1; ++d) {
        chunks.insert({chunkOf(c.x + d), chunkOf(c.y)});
        chunks.insert({chunkOf(c.x), chunkOf(c.y + d)});
      }
    for (auto [cx, cz] : chunks) world.loadChunkSync(cx, cz);
    auto at = [&](glm::ivec3 p) { return world.getBlockAt(glm::vec3(p)); };
    for (glm::ivec2 c : cells) {
      CAPTURE(c.x);
      CAPTURE(c.y);
      CHECK(at({c.x, level - 1, c.y}) == BlockType::WATER); // full to the top
      CHECK_FALSE(isWater(at({c.x, level, c.y}))); // (a tree may lean over it)
      int bed = level - 1;
      while (at({c.x, bed, c.y}) == BlockType::WATER) --bed;
      CHECK(at({c.x, bed, c.y}) == BlockType::SAND);
      CHECK(level - 1 - bed <= lakes::kMaxDepth + lakes::kMaxBank);
      // Nothing in or round it would flow in play: no air beside or under it.
      for (int y = bed; y <= level; ++y) {
        CHECK_FALSE(waterChangeAt(at, {c.x, y, c.y}));
        for (glm::ivec3 s : kFlowSides) CHECK_FALSE(waterChangeAt(at, glm::ivec3(c.x, y, c.y) + s));
      }
    }
  }
  CHECK(checked > 0);
}

// ─── Version 11: lower land, mountain ranges, a snow line set by climate ───

namespace {

// Seed 12345, from the generator before version 11 went in (heights and
// biomes didn't change from version 1 to 10).
constexpr uint64_t kHeightsBeforeV11 = 0x724c560aa94410afull;
// Every block of chunks (0,0), (25,-40) and (26,-40), snowy peaks, at v10.
constexpr uint64_t kChunksAtV10 = 0x1a12aef3c04ac924ull;

// Of the land chunks in a square 120 chunks across round the origin, the
// share whose middle is at or above its snow line.
float snowyShare() {
  int land = 0, snowy = 0;
  for (int cz = -60; cz < 60; cz += 2)
    for (int cx = -60; cx < 60; cx += 2) {
      if (BiomeManager::getBiomeForChunk(cx, cz) == BiomeType::OCEAN) continue;
      const float x = (cx + 0.5f) * kChunkWidth, z = (cz + 0.5f) * kChunkDepth;
      ++land;
      snowy += Biome::getHeight({x, z}) >= climate::snowLine(x, z);
    }
  REQUIRE(land > 0);
  return float(snowy) / float(land);
}

// A fingerprint of the heights and biomes over a square round the origin.
uint64_t terrainPrint() {
  uint64_t h = 1469598103934665603ull;
  auto mix = [&](uint64_t v) { h = (h ^ v) * 1099511628211ull; };
  for (int cz = -40; cz < 40; cz += 3)
    for (int cx = -40; cx < 40; cx += 3) {
      mix(static_cast<uint64_t>(BiomeManager::getBiomeForChunk(cx, cz)));
      for (int i = 0; i < 4; ++i)
        mix(static_cast<uint64_t>(Biome::getHeight({cx * kChunkWidth + i * 5, cz * kChunkDepth + i * 3})));
    }
  return h;
}

} // namespace

TEST_CASE("version 11 leaves older worlds' terrain and biomes as they were") {
  for (uint8_t version : {worldgen::kOriginal, worldgen::kLakes}) {
    SeededWorld world(12345, version);
    CHECK(terrainPrint() == kHeightsBeforeV11);
  }
  SeededWorld world(12345, worldgen::kLakes);
  uint64_t h = 1469598103934665603ull;
  for (glm::ivec2 c : {glm::ivec2(0, 0), glm::ivec2(25, -40), glm::ivec2(26, -40)})
    for (BlockType b : generate(c.x, c.y)) h = (h ^ static_cast<uint64_t>(b)) * 1099511628211ull;
  CHECK(h == kChunksAtV10);
}

TEST_CASE("version 11 keeps most land below the snow; older versions bury it") {
  {
    SeededWorld world(12345, worldgen::kLakes);
    CHECK(snowyShare() > 0.5f);
  }
  SeededWorld world(12345, worldgen::kClimate);
  CHECK(snowyShare() < 0.2f);
  CHECK(snowyShare() > 0.0f); // the peaks still have it
}

TEST_CASE("before version 11 the snow line is level; from 11 the cold brings it down") {
  // In the tundra, the coldest land, it comes right down to the shore.
  {
    SeededWorld world(12345, worldgen::kLakes);
    for (float x : {-900.0f, 0.0f, 1234.0f}) CHECK(climate::snowLine(x, x * 0.5f) == kSnowLevel);
  }
  SeededWorld world(12345, worldgen::kClimate);
  float coldest = 1.0f, hottest = 0.0f;
  int cold_line = 0, hot_line = 0;
  for (int z = -3000; z <= 3000; z += 100)
    for (int x = -3000; x <= 3000; x += 100) {
      const float t = climate::warmth(x, z);
      if (t < coldest) coldest = t, cold_line = climate::snowLine(x, z);
      if (t > hottest) hottest = t, hot_line = climate::snowLine(x, z);
    }
  REQUIRE(coldest < climate::kTundraWarmth - 0.05f);
  CHECK(cold_line == kSeaLevel + 1);
  CHECK(hot_line > kSnowLineCold + 30);
  CHECK(hot_line <= kSnowLineHot + 5);
}

TEST_CASE("version 11 lays mountains in ranges, not over whole continents") {
  SeededWorld world(12345, worldgen::kClimate);
  int land = 0, mountain = 0;
  for (int cz = -60; cz < 60; cz += 2)
    for (int cx = -60; cx < 60; cx += 2) {
      const BiomeType b = BiomeManager::getBiomeForChunk(cx, cz);
      land += b != BiomeType::OCEAN;
      mountain += b == BiomeType::MOUNTAIN;
    }
  CHECK(mountain > 0);
  CHECK(float(mountain) / float(land) < 0.35f);
}

TEST_CASE("version 11 still has lakes") {
  SeededWorld world(12345, worldgen::kClimate);
  int lake_columns = 0;
  for (int wz = -512; wz < 512; wz += 2)
    for (int wx = -512; wx < 512; wx += 2)
      lake_columns += lakes::at(wx, wz, std::min(Biome::getHeight({wx, wz}), kChunkHeight - 1)).water != 0;
  CHECK(lake_columns > 50);
}

// ─── Version 11's new biomes: forest, taiga and tundra ───

namespace {

std::map<BiomeType, int> biomeCounts() {
  std::map<BiomeType, int> n;
  for (int cz = -100; cz < 100; cz += 2)
    for (int cx = -100; cx < 100; cx += 2) ++n[BiomeManager::getBiomeForChunk(cx, cz)];
  return n;
}

// A chunk of a biome well inland: off the beach, its neighbours all the
// same biome.
std::optional<glm::ivec2> inlandChunk(BiomeType b) {
  for (int r = 0; r < 200; ++r)
    for (int dx = -r; dx <= r; ++dx)
      for (int dz = -r; dz <= r; ++dz) {
        if (std::abs(dx) != r && std::abs(dz) != r) continue;
        bool all = Biome::getHeight({dx * kChunkWidth + 8.0f, dz * kChunkDepth + 8.0f}) >
                   kSeaLevel + 4;
        for (int nz = -1; nz <= 1 && all; ++nz)
          for (int nx = -1; nx <= 1 && all; ++nx)
            all = BiomeManager::getBiomeForChunk(dx + nx, dz + nz) == b;
        if (all) return glm::ivec2(dx, dz);
      }
  return std::nullopt;
}

// The block on top of each column of an inland chunk of a biome (leaves
// and all).
std::vector<BlockType> topsOf(BiomeType b) {
  const auto c = inlandChunk(b);
  REQUIRE(c);
  const auto blocks = generate(c->x, c->y);
  std::vector<BlockType> tops;
  for (int z = 0; z < kChunkDepth; ++z)
    for (int x = 0; x < kChunkWidth; ++x)
      for (int y = kChunkHeight - 1; y > 0; --y) {
        const BlockType t = blocks[x + kChunkWidth * (z + kChunkDepth * y)];
        if (t == BlockType::AIR || !blocksMovement(t)) continue; // plants

        tops.push_back(t);
        break;
      }
  return tops;
}

int countOf(const std::vector<BlockType> &blocks, BlockType b) {
  return static_cast<int>(std::count(blocks.begin(), blocks.end(), b));
}

} // namespace

TEST_CASE("version 11 has forests, taiga and tundra; older worlds have none") {
  {
    SeededWorld world(12345, worldgen::kLakes);
    auto n = biomeCounts();
    CHECK(n[BiomeType::FOREST] + n[BiomeType::TAIGA] + n[BiomeType::TUNDRA] +
            n[BiomeType::SAVANNA] + n[BiomeType::SWAMP] + n[BiomeType::BAMBOO_FOREST] ==
        0);
  }
  SeededWorld world(12345, worldgen::kClimate);
  auto n = biomeCounts();
  int land = 0;
  for (auto [b, count] : n) land += b == BiomeType::OCEAN ? 0 : count;
  // Each of the land biomes has a fair share somewhere in 3200 blocks.
  for (BiomeType b : {BiomeType::PLAINS, BiomeType::MOUNTAIN, BiomeType::DESERT,
                      BiomeType::TROPICAL, BiomeType::CHERRY, BiomeType::FOREST,
                      BiomeType::TAIGA, BiomeType::TUNDRA, BiomeType::SAVANNA, BiomeType::SWAMP,
                      BiomeType::BAMBOO_FOREST}) {
    CAPTURE(static_cast<int>(b));
    CHECK(n[b] > land / 80);
    CHECK(n[b] < land / 3); // and none takes over
  }
}

TEST_CASE("version 11 keeps the snow and the desert apart") {
  // The climate comes in broad zones: tundra never lies a few chunks from
  // desert or the tropics, there's always temperate land between.
  SeededWorld world(12345, worldgen::kClimate);
  auto hot = [](BiomeType b) {
    return b == BiomeType::DESERT || b == BiomeType::TROPICAL || b == BiomeType::SAVANNA;
  };
  for (int cz = -80; cz < 80; cz += 2)
    for (int cx = -80; cx < 80; cx += 2) {
      if (BiomeManager::getBiomeForChunk(cx, cz) != BiomeType::TUNDRA) continue;
      for (int dz = -3; dz <= 3; ++dz)
        for (int dx = -3; dx <= 3; ++dx) CHECK_FALSE(hot(BiomeManager::getBiomeForChunk(cx + dx, cz + dz)));
    }
}

TEST_CASE("the tundra is snowed over, the taiga and forest are thick with trees") {
  SeededWorld world(12345, worldgen::kClimate);
  const auto tundra = topsOf(BiomeType::TUNDRA);
  CHECK(countOf(tundra, BlockType::SNOW_DIRT) > static_cast<int>(tundra.size()) / 2);

  const auto plains = topsOf(BiomeType::PLAINS), forest = topsOf(BiomeType::FOREST),
             taiga = topsOf(BiomeType::TAIGA);
  const int plains_leaves = countOf(plains, BlockType::OAK_LEAF);
  CHECK(countOf(forest, BlockType::OAK_LEAF) > plains_leaves + 20);
  CHECK(countOf(taiga, BlockType::PINE_LEAF) > 20);
}

TEST_CASE("the savanna is dry grass under acacias, flat-topped on oak trunks") {
  SeededWorld world(12345, worldgen::kClimate);
  const auto tops = topsOf(BiomeType::SAVANNA);
  CHECK(countOf(tops, BlockType::DRY_GRASS) > static_cast<int>(tops.size()) / 3);
  CHECK(countOf(tops, BlockType::ACACIA_LEAF) > 10);
  // An acacia's crown is flat: wide, and at most two leaves deep.
  const auto c = inlandChunk(BiomeType::SAVANNA);
  REQUIRE(c);
  const auto blocks = generate(c->x, c->y);
  for (int z = 0; z < kChunkDepth; ++z)
    for (int x = 0; x < kChunkWidth; ++x) {
      int run = 0;
      for (int y = 0; y < kChunkHeight; ++y) {
        const bool leaf = blocks[x + kChunkWidth * (z + kChunkDepth * y)] == BlockType::ACACIA_LEAF;
        run = leaf ? run + 1 : 0;
        CHECK(run <= 2);
      }
    }
}

TEST_CASE("a swamp is flat land at the water's edge, its pools mud-bedded under lily pads") {
  SeededWorld world(12345, worldgen::kClimate);
  int water = 0, pads = 0, sand = 0, cols = 0, chunks = 0;
  for (int cz = -40; cz < 40 && chunks < 12; cz += 2)
    for (int cx = -40; cx < 40 && chunks < 12; cx += 2) {
      if (BiomeManager::getBiomeForChunk(cx, cz) != BiomeType::SWAMP) continue;
      ++chunks;
      const auto blocks = generate(cx, cz);
      auto at = [&](int x, int y, int z) { return blocks[x + kChunkWidth * (z + kChunkDepth * y)]; };
      for (int z = 0; z < kChunkDepth; ++z)
        for (int x = 0; x < kChunkWidth; ++x) {
          ++cols;
          const BlockType surface = at(x, kSeaLevel, z), above = at(x, kSeaLevel + 1, z);
          if (surface == BlockType::WATER) {
            ++water;
            int y = kSeaLevel;
            while (y > 0 && at(x, y, z) == BlockType::WATER) --y;
            sand += at(x, y, z) == BlockType::SAND;
          }
          if (above == BlockType::LILY_PAD) {
            CHECK(surface == BlockType::WATER); // only ever on water
            ++pads;
          }
        }
    }
  REQUIRE(chunks > 0);
  CHECK(water > cols / 10);  // pools...
  CHECK(water < cols * 2 / 3); // ...in land
  CHECK(pads > 0);
  CHECK(sand < water / 10); // mud, not a beach
}

TEST_CASE("a bamboo forest stands thick with stalks, each on grass or the stalk below") {
  SeededWorld world(12345, worldgen::kClimate);
  const auto c = inlandChunk(BiomeType::BAMBOO_FOREST);
  REQUIRE(c);
  const auto blocks = generate(c->x, c->y);
  auto at = [&](int x, int y, int z) { return blocks[x + kChunkWidth * (z + kChunkDepth * y)]; };
  int stalks = 0;
  for (int z = 0; z < kChunkDepth; ++z)
    for (int x = 0; x < kChunkWidth; ++x)
      for (int y = 1; y < kChunkHeight; ++y) {
        if (at(x, y, z) != BlockType::BAMBOO) continue;
        CHECK(growsOn(BlockType::BAMBOO, at(x, y - 1, z), true));
        if (at(x, y - 1, z) != BlockType::BAMBOO) {
          ++stalks;
          int tall = 0;
          while (at(x, y + tall, z) == BlockType::BAMBOO) ++tall;
          CHECK(tall >= 4);
        }
      }
  CHECK(stalks > 20);
}

// ─── Version 12: bigger biomes ───

TEST_CASE("worlds made before version 12 keep their biomes") {
  SeededWorld world(12345, worldgen::kClimate);
  const int expected[12] = {3, 11, 3, 3, 3, 1, 1, 3, 3, 6, 2, 0};
  for (int i = 0; i < 12; ++i) {
    CAPTURE(i);
    CHECK(static_cast<int>(BiomeManager::getBiomeForChunk(i * 37 - 200, i * 53 - 300)) == expected[i]);
  }
  // And the ground itself, which the climate shapes near swamps.
  const int heights[10] = {120, 115, 101, 109, 82, 102, 131, 108, 80, 66};
  for (int i = 0; i < 10; ++i) {
    CAPTURE(i);
    CHECK(Biome::getHeight({i * 211.0f - 900.0f, i * 173.0f - 700.0f}) == heights[i]);
  }
}

TEST_CASE("version 12 has more desert, savanna and tropics than version 11") {
  auto hotShare = [](uint32_t seed, uint8_t version) {
    SeededWorld world(seed, version);
    auto n = biomeCounts();
    int land = 0;
    for (auto [b, count] : n) land += b == BiomeType::OCEAN ? 0 : count;
    return static_cast<float>(n[BiomeType::DESERT] + n[BiomeType::SAVANNA] + n[BiomeType::TROPICAL]) /
           static_cast<float>(land);
  };
  for (uint32_t seed : {12345u, 7u}) {
    CAPTURE(seed);
    CHECK(hotShare(seed, worldgen::kBiomes) > hotShare(seed, worldgen::kClimate) + 0.04f);
  }
}

TEST_CASE("version 12's biomes come in bigger patches") {
  // The same land, sampled each way: the patches of savanna are larger.
  auto meanPatch = [](uint8_t version) {
    SeededWorld world(12345, version);
    constexpr int R = 120, N = 2 * R;
    std::vector<BiomeType> g(N * N);
    for (int z = 0; z < N; ++z)
      for (int x = 0; x < N; ++x) g[z * N + x] = BiomeManager::getBiomeForChunk(x - R, z - R);
    std::vector<char> seen(g.size(), 0);
    long total = 0;
    int patches = 0;
    for (int i = 0; i < N * N; ++i) {
      if (seen[i] || g[i] != BiomeType::SAVANNA) continue;
      int size = 0;
      std::vector<int> stack{i};
      seen[i] = 1;
      while (!stack.empty()) {
        const int c = stack.back();
        stack.pop_back();
        ++size;
        const int x = c % N, z = c / N;
        for (auto [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
          const int nx = x + dx, nz = z + dz;
          if (nx < 0 || nz < 0 || nx >= N || nz >= N) continue;
          const int j = nz * N + nx;
          if (!seen[j] && g[j] == BiomeType::SAVANNA) {
            seen[j] = 1;
            stack.push_back(j);
          }
        }
      }
      total += size;
      ++patches;
    }
    REQUIRE(patches > 0);
    return static_cast<float>(total) / static_cast<float>(patches);
  };
  CHECK(meanPatch(worldgen::kBiomes) > meanPatch(worldgen::kClimate) * 1.3f);
}

TEST_CASE("version 12 still has every land biome in a fair share, and none takes over") {
  SeededWorld world(12345, worldgen::kBiomes);
  auto n = biomeCounts();
  int land = 0;
  for (auto [b, count] : n) land += b == BiomeType::OCEAN ? 0 : count;
  for (BiomeType b : {BiomeType::PLAINS, BiomeType::MOUNTAIN, BiomeType::DESERT,
                      BiomeType::TROPICAL, BiomeType::CHERRY, BiomeType::FOREST,
                      BiomeType::TAIGA, BiomeType::TUNDRA, BiomeType::SAVANNA, BiomeType::SWAMP,
                      BiomeType::BAMBOO_FOREST}) {
    CAPTURE(static_cast<int>(b));
    CHECK(n[b] > land / 80);
    CHECK(n[b] < land / 3);
  }
}
