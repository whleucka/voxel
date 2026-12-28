#pragma once

#include "item/item.hpp"
#include <string_view>
#include <vector>

// The creative palette's search box takes this many bytes, with the ending 0.
constexpr int kPaletteSearchBytes = 32;

// The palette's items whose name has every word of `search` somewhere in it,
// in any order and any case: "pick iron" finds the Iron Pickaxe. All of them
// for an empty search.
std::vector<ItemId> paletteMatches(std::string_view search);
