#pragma once

// Lakes (worldgen v10): still water lying in a bowl on fairly flat land.
//
// A lake is a pure function of the seed, like the caves' rooms and pillars,
// so every chunk it crosses agrees on it without looking at its neighbours.
// The world is cut into squares kCell wide, and a square has at most one
// lake, well inside it. Its shore is a wobbly circle; its water stands level
// with the lowest ground round its shore, so the bank holds it in everywhere,
// and its bed dips deepest in the middle. Higher ground round it is cut back
// into a slope, a block up for each block out, so no cliff stands over it.
// Where the land round it is too steep or too low (the sea) the square has
// none.
//
// Caves keep a roof of rock under a lake and its shore (see caves.cpp), so
// none drains it.
namespace lakes {

constexpr int kCell = 128;       // at most one lake in each square this wide
constexpr int kMargin = 30;      // a lake keeps this far in from its square's edge
constexpr int kOdds = 70;        // the chance in 100 that a square tries for one
constexpr int kTries = 3;        // spots it tries, for one where the land suits
constexpr int kMinRadius = 6;
constexpr int kMaxRadius = 14;
constexpr float kWobble = 0.3f;  // the shore strays this much of the radius in or out
constexpr int kMinDepth = 2;     // the deepest water, in the middle of the lake
constexpr int kMaxDepth = 5;
constexpr int kMaxBank = 6;      // how much ground in the lake may stand over the water
constexpr int kBankReach = 8;    // the bank slopes down to the water from this far out
constexpr int kMaxStep = 2;      // the most the land past that may rise over the slope
constexpr int kNear = 2;         // columns this close to the water count as its shore
constexpr int kMinCells = 40;    // smaller puddles aren't kept

// What a lake makes of one column.
struct Column {
  int ground;          // the ground: blocks fill y < ground
  int water = 0;       // lake water fills ground <= y < water; 0 for none
  bool sand = false;   // the top block is sand: the lake bed, or a beach
  bool near = false;   // the lake or its shore, within kNear of the water
};

// Column (wx, wz), whose ground stands at h without lakes (Biome::getHeight).
Column at(int wx, int wz, int h);

} // namespace lakes
