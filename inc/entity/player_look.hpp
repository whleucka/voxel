#pragma once

#include <glm/vec3.hpp>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

// What a player chose on the Character page. Every value indexes a list below,
// and the defaults look like the figure did before there was a choice.
constexpr uint8_t kDefaultSkin = 1;
struct PlayerLook {
  uint8_t figure = 0; // kFigureNames
  uint8_t shirt = 0;  // 0: Auto, the colour from the name
  uint8_t hair = 0;
  uint8_t skin = kDefaultSkin;
  uint8_t eyes = 0;
  uint8_t hair_style = 0; // HairStyle; 0 (Auto) is the figure's own
  uint8_t hat = 0;        // Hat
  uint8_t glasses = 0;    // kGlassesNames
  uint8_t earrings = 0;   // Earrings
  uint8_t top = 0;        // TopStyle
  uint8_t bottom = 0;     // BottomStyle
  uint8_t bottom_colour = 0;
  uint8_t shoe_colour = 0;
  bool operator==(const PlayerLook &) const = default;
};

enum class LookPart { Shirt, Hair, Skin, Eyes, Bottom, Shoes };
struct LookSwatch {
  const char *name; // also its value in voxel.properties
  glm::vec3 color;  // sRGB; Auto's is unused
};
std::span<const LookSwatch> lookSwatches(LookPart part);
uint8_t &lookField(PlayerLook &look, LookPart part);

constexpr uint8_t kFigureGirl = 1;
constexpr const char *kFigureNames[] = {"boy", "girl"};
// Any style goes on either figure. PlayerLook holds one as its value here.
enum class HairStyle : uint8_t {
  Auto, Short, Long, Ponytail, Pigtails, Bun, Braids, Curly, Spiky, Mohawk, Bald
};
constexpr const char *kHairStyleNames[] = {"auto",   "short", "long",  "ponytail", "pigtails", "bun",
                                           "braids", "curly", "spiky", "mohawk",   "bald"};
// Worn over any hair. An armor helmet hides the hat. Saved by name and sent by
// position, so new ones go on the end.
enum class Hat : uint8_t { None, Bow, FlowerCrown, Cap, Beanie, CatEars, Cowboy };
constexpr const char *kHatNames[] = {"none",   "bow",      "flower-crown", "cap",
                                     "beanie", "cat-ears", "cowboy"};
constexpr const char *kGlassesNames[] = {"off", "on"};
enum class Earrings : uint8_t { None, Hoops, Pearls, Hearts, Gems };
constexpr const char *kEarringNames[] = {"none", "hoops", "pearls", "hearts", "gems"};
// What goes on the body and legs, on either figure. Classic is the shirt and
// trousers the figure always had. A dress takes the place of the bottom.
// Overalls go with any bottom. Saved by name and sent by position, so new ones
// go on the end.
enum class TopStyle : uint8_t { Classic, TShirt, Stripes, Star, Hoodie, Overalls, Dress };
constexpr const char *kTopNames[] = {"classic", "t-shirt",  "stripes", "star",
                                     "hoodie",  "overalls", "dress"};
enum class BottomStyle : uint8_t { Classic, Shorts, Skirt };
constexpr const char *kBottomNames[] = {"classic", "shorts", "skirt"};

std::optional<uint8_t> parseFigure(std::string_view name);
std::optional<uint8_t> parseHairStyle(std::string_view name);
std::optional<uint8_t> parseHat(std::string_view name);
std::optional<uint8_t> parseGlasses(std::string_view name);
std::optional<uint8_t> parseEarrings(std::string_view name);
std::optional<uint8_t> parseTop(std::string_view name);
std::optional<uint8_t> parseBottom(std::string_view name);
std::optional<uint8_t> parseSwatch(LookPart part, std::string_view name);

// Anything out of range (a bad save or a bad peer) back to its default.
PlayerLook sanitized(PlayerLook look);

// The bright, distinct shirts Auto chooses from.
constexpr int kPlayerColors = 8;
const glm::vec3 &playerColor(std::string_view name);

// A look's actual colours, safe to call with any values.
struct ResolvedLook {
  bool girl = false;
  glm::vec3 shirt, hair, skin, eyes;
  HairStyle hair_style = HairStyle::Auto; // Auto: as the figure had it before styles
  Hat hat = Hat::None;
  bool glasses = false;
  Earrings earrings = Earrings::None;
  TopStyle top = TopStyle::Classic;
  BottomStyle bottom = BottomStyle::Classic;
  glm::vec3 bottom_colour{0.20f, 0.24f, 0.40f}, shoe_colour{0.15f, 0.12f, 0.10f};
};
ResolvedLook resolveLook(PlayerLook look, std::string_view name);
