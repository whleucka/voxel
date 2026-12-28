#pragma once

#include "entity/entity_type.hpp"
#include "item/item.hpp"
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

// A screenshot run: `./bin/app --shot out.png ...` starts a throwaway world in
// a hidden window, sets up a scene, saves one picture and quits. For checking
// how things look without a person at the keyboard. Pure parsing and file
// writing here; the Engine does the rest.
struct ShotPlan {
  std::string path;              // where the PNG goes
  std::string view = "front";    // first, behind or front
  std::optional<ItemId> hold;    // given and held (a name or an id)
  Enchant hold_enchant = Enchant::None; // "fire iron sword": what's on it
  // The inventory opened over the world: inventory or enchanting (a table is put
  // beside the player and some enchanted things are given). Empty: not opened.
  std::string screen;
  // A creative world, with this typed in the palette's search box (may be "").
  std::optional<std::string> search;
  int mouse_x = -1, mouse_y = -1; // where the pointer hovers on it (< 0: nowhere)
  bool chill = false;            // the --spawn creature is slowed by Frost
  float swing = -1.0f;           // 0..1 through a swing at the moment of the shot; < 0: none
  std::optional<EntityKind> spawn; // a creature dropped three blocks ahead (by name, any case)
  float draw = 0.0f;             // a bow drawn this far, 0..1
  bool crouch = false;
  float spin = 0.0f;             // turns the figure (not the camera), degrees
  float pitch = 0.0f;            // where the player looks, degrees; up is positive
  float wait = 4.0f;             // seconds for the world to load before setting up
  int width = 900, height = 700;
  uint32_t seed = 12345;         // the throwaway world's
  // Instead of a world, every model of a set side by side (see galleryEntries).
  std::string gallery;
  // Instead of a world, the title screen: main, worlds, multiplayer or settings.
  std::string title;
};

// The `--shot` run asked for by `args` (without the program name), or nothing
// when `--shot` isn't there. A mistake in the arguments leaves `error` set.
std::optional<ShotPlan> parseShotArgs(std::span<const std::string> args, std::string &error);

// One cell of a `--gallery` sheet: a box model, or an item as held in first
// person (`model` empty).
struct GalleryEntry {
  std::string name;
  std::vector<ModelBox> model;
  ItemId held = ItemId::NONE;
};
// The sets: animals, enemies, people, hands, hair and hair-helmet. Nothing for any other name.
std::vector<GalleryEntry> galleryEntries(const std::string &set);

// A creature kind by its name (any case), or nothing.
std::optional<EntityKind> entityByName(const std::string &name);

// An item by its name (any case) or its number.
std::optional<ItemId> itemByName(const std::string &name);

// `rgb` is width x height pixels of 3 bytes, top row first. False if the file
// can't be written.
bool writePng(const std::string &path, int width, int height, std::span<const uint8_t> rgb);
// The same, as the bytes of the file.
std::vector<uint8_t> encodePng(int width, int height, std::span<const uint8_t> rgb);
