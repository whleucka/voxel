#pragma once

#include "core/constants.hpp"
#include <array>
#include <optional>
#include <glm/glm.hpp>

class Chunk;

// Natural caves (worldgen v2): winding tunnels, gems on their walls, glow
// crystals and shallow pools. Everything here is a pure function of the
// world seed and world position, so caves cross chunk borders without seams
// and come out the same on every machine.
namespace caves {

constexpr int kFloor = 12;        // nothing is carved below this y
constexpr int kSafeRoof = 6;      // rock kept above a cave near water
constexpr int kOpenAbove = 4;     // caves may open where ground > sea + this

// Each column's ground height (blocks y < height are ground), as carve()
// found it, so decorate() needn't work it out again.
using Surfaces = std::array<int, kChunkWidth * kChunkDepth>;

// Tunnels, carved right after the terrain (before ores, water and trees).
void carve(Chunk &chunk, Surfaces &surfaces);

// Wall ores, glow crystals and pools, once the chunk is otherwise complete.
void decorate(Chunk &chunk, const Surfaces &surfaces);

// Treasure (worldgen v3): now and then a locked chest in a nook of a deep
// cave floor. Its own random stream, so the rest of the chunk is exactly v2.
constexpr int kTreasureDepth = 20;   // below sea level
constexpr unsigned kTreasureOdds = 40; // one chunk in this many gets one
void placeTreasure(Chunk &chunk, const Surfaces &surfaces);

// Gem pockets (worldgen v4): the only gems in the chunk, a clump of 3-6 of
// one kind, deep down. Most chunks have none; some pockets are in a cave
// wall, the rest buried. Its own random stream.
constexpr int kPocketDepth = 20;           // below sea level
constexpr int kPocketFloor = 6;            // above the bedrock floor
constexpr int kPocketMin = 3, kPocketMax = 6;
constexpr unsigned kPocketNoneOdds = 40;   // in 100 chunks: no pocket...
constexpr unsigned kPocketOneOdds = 40;    // ...one, and the rest two
constexpr unsigned kPocketInWallOdds = 75; // in 100 pockets, where a cave shows it
void placeGemPockets(Chunk &chunk, const Surfaces &surfaces);

// Pools (worldgen v6): cave water only where it fills a hollow in the floor,
// 2-3 deep, with rock under it and round it; the only open face is its flat
// surface. Deep enough hollows are rare, so each chunk also digs up to two
// bowls into low spots of floor where it finds room. Clears decorate()'s
// one-block pools first, which still run so every other block comes out as
// in v5. Inside the chunk, never on a border. Its own random stream.
constexpr int kPoolDepth = 25;                 // below sea level, as before
constexpr int kPoolMinDepth = 2, kPoolMaxDepth = 3;
constexpr int kPoolMinSurface = 4, kPoolMaxSurface = 60;
constexpr int kBowlsPerChunk = 2;              // at most
constexpr int kBowlTries = 80;                 // floor spots tried for them
constexpr int kBowlMinRadius = 2, kBowlMaxRadius = 3;
void placePools(Chunk &chunk, const Surfaces &surfaces);

// Rooms (worldgen v5): now and then a tunnel opens into a room, 10-20
// blocks across and 6-10 high, with a flattish floor. At most one in each
// kRoomCell x kRoomCell square of the world, centred on a tunnel so it
// always joins the caves, and kept under the same roof as the tunnels.
constexpr int kRoomCell = 48;
constexpr unsigned kRoomOdds = 70;   // in 100 squares that find a tunnel to grow from
constexpr int kRoomMinRadius = 5, kRoomMaxRadius = 10; // across
constexpr int kRoomMinHalfHeight = 4, kRoomMaxHalfHeight = 6;

struct Room {
  glm::ivec3 centre;
  glm::vec3 radius; // x, y (above the centre), z
};
// The room in square (sx, sz), if it has one. A pure function of the seed.
std::optional<Room> roomIn(int sx, int sz);
// Whether (x, y, z) in world space is inside a room's shape (before the
// roof and floor limits carve() applies). Slow: for tests.
bool inRoom(const Room &room, glm::ivec3 world);

// Whether carve() makes (x, y, z) in world space a cave. Slow: for tests.
bool isTunnel(glm::ivec3 world);

// Caverns (worldgen v8): now and then the rock opens into a great cavern, tens
// of blocks across and up to ~30 high, between kCavernBottom and kCavernTop,
// carved by carve() with the tunnels. A low-frequency field on the same
// lattice, faded out toward the band's ends so each has a floor and a roof,
// and a regional mask so whole stretches of the world have none. Stone
// pillars stand in them, at most one in each kPillarCell square.
constexpr int kCavernBottom = kFloor;
constexpr int kCavernTop = kSeaLevel - 35;
constexpr int kPillarCell = 12;
// The lava sea: from v8 every cave cell at or below this y, tunnel, room or
// cavern, is lava, so the deepest caves end in a glowing lake.
constexpr int kLavaSea = 20;

// Whether carve() opens (x, y, z) in world space as cavern (pillars left
// standing, the column's roof kept). Slow: for tests.
bool isCavern(glm::ivec3 world);
// Whether a pillar stands at (x, y, z) in world space. A pure function of the
// seed.
bool inPillar(glm::ivec3 world);

// Falls (worldgen v9): in each chunk where one fits, water, and deep down
// lava, pours from a cave wall over a drop of at least kFallMinDrop into a
// bowl dug in the floor where it lands, and runs on from there as it would
// in play: the source is set in the wall, and the flow rules
// (block/flow.hpp) run until it settles. Where water meets lava, the lava
// hardens. A fall that would reach the chunk's border or the open air isn't
// made. Its own random stream.
constexpr int kFallMinDrop = 8;
constexpr int kFallRoof = 6;             // rock kept over the source
constexpr int kLavaFallTop = 60;         // lava pours only from below this y
constexpr int kFallBowlRadius = 2;
void placeFalls(Chunk &chunk, const Surfaces &surfaces);

} // namespace caves
