#include "core/shot.hpp"
#include "item/enchant.hpp"
#include <algorithm>
#include <cctype>
#include "entity/player_look.hpp"
#include "entity/player_model.hpp"
#include "item/armor.hpp"
#include "npc/villager.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdio>

namespace {

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
  return s;
}

template <class T> bool number(const std::string &s, T &out) {
  const char *end = s.data() + s.size();
  return !s.empty() && std::from_chars(s.data(), end, out).ptr == end;
}

bool floatNumber(const std::string &s, float &out) {
  try {
    size_t used = 0;
    out = std::stof(s, &used);
    return used == s.size();
  } catch (...) {
    return false;
  }
}

uint32_t crc32(const uint8_t *data, size_t n, uint32_t crc = 0) {
  static const std::array<uint32_t, 256> table = [] {
    std::array<uint32_t, 256> t{};
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      t[i] = c;
    }
    return t;
  }();
  crc = ~crc;
  for (size_t i = 0; i < n; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

void put32(std::vector<uint8_t> &out, uint32_t v) {
  for (int shift = 24; shift >= 0; shift -= 8) out.push_back(static_cast<uint8_t>(v >> shift));
}

void chunk(std::vector<uint8_t> &out, const char type[4], const std::vector<uint8_t> &data) {
  put32(out, static_cast<uint32_t>(data.size()));
  const size_t from = out.size();
  out.insert(out.end(), type, type + 4);
  out.insert(out.end(), data.begin(), data.end());
  put32(out, crc32(out.data() + from, out.size() - from));
}

// Turned about its own middle, for a view from behind.
std::vector<ModelBox> turnedAbout(std::vector<ModelBox> model) {
  for (ModelBox &b : model) {
    b.offset.x = -b.offset.x - b.size.x;
    b.offset.z = -b.offset.z - b.size.z;
  }
  return model;
}

// A figure without its legs, and turned about for a view from behind.
std::vector<ModelBox> headAndShoulders(std::vector<ModelBox> model, bool behind) {
  std::erase_if(model, [](const ModelBox &b) { return b.part == ModelPart::Legs; });
  return behind ? turnedAbout(std::move(model)) : model;
}

} // namespace

std::optional<ItemId> itemByName(const std::string &name) {
  uint32_t id = 0;
  if (number(name, id)) {
    const ItemId item = static_cast<ItemId>(id);
    if (isValidItem(item)) return item;
    return std::nullopt;
  }
  const std::string want = lower(name);
  for (uint32_t i = 1; i <= static_cast<uint32_t>(kLastMaterialItem); ++i) {
    const ItemId item = static_cast<ItemId>(i);
    if (isValidItem(item) && lower(std::string(itemDef(item).name)) == want) return item;
  }
  return std::nullopt;
}

std::optional<EntityKind> entityByName(const std::string &name) {
  const std::string want = lower(name);
  for (int v = 1; v < 256; ++v) {
    const EntityKind kind = static_cast<EntityKind>(v);
    if (isValidEntityKind(kind) && lower(std::string(entityType(kind).name)) == want) return kind;
  }
  return std::nullopt;
}

std::vector<GalleryEntry> galleryEntries(const std::string &set) {
  std::vector<GalleryEntry> out;
  auto kinds = [&](std::initializer_list<EntityKind> list) {
    for (EntityKind k : list)
      out.push_back({std::string(entityType(k).name), entityType(k).model});
  };
  using K = EntityKind;
  if (set == "animals") {
    kinds({K::Woolly, K::Bunny, K::ShellTurtle, K::BlossomDeer, K::Chicken, K::Pig, K::Cow,
           K::GrizzlyBear, K::Horse, K::Giraffe, K::Camel, K::Panda, K::Shark, K::Puppy,
           K::Kitten, K::Pebblefish, K::Sunfin, K::Glowfin, K::Boat, K::Bobber});
  } else if (set == "enemies") {
    kinds({K::Gloomling, K::ThornCrawler, K::CaveGrumble, K::Zombie, K::Skeleton, K::Mummy});
  } else if (set == "people") {
    for (uint8_t figure : {uint8_t(0), kFigureGirl}) {
      PlayerLook look;
      look.figure = figure;
      const ResolvedLook r = resolveLook(look, figure ? "Wren" : "Alder");
      const char *name = figure ? "girl" : "boy";
      out.push_back({name, playerModel(r)});
      ArmorLook iron{};
      for (int p = 0; p < kArmorPieces; ++p)
        iron[p] = armorItem(ArmorMaterial::Iron, static_cast<ArmorPiece>(p));
      out.push_back({std::string(name) + " iron", playerModel(r, iron)});
      for (int p = 0; p < kArmorPieces; ++p)
        iron[p] = armorItem(ArmorMaterial::Diamond, static_cast<ArmorPiece>(p));
      out.push_back({std::string(name) + " diamond", playerModel(r, iron)});
    }
    for (uint32_t i = 0; i < 12; ++i) { // every job, in a few lands
      const uint32_t v = villagerVariant(static_cast<BiomeType>(i / kVillagerRoles * 2),
                                         static_cast<VillagerRole>(i % kVillagerRoles),
                                         (i * 2654435761u) >> 8);
      out.push_back({villagerTitle(v), villagerModel(v)});
    }
  } else if (set == "hair" || set == "hair-helmet") {
    // A column for each style, in kHairStyleNames' order after "auto". Rows:
    // girl from the front, girl from the back, boy from the front, boy from
    // the back. Head and shoulders, down to the hips.
    ArmorLook armor{};
    if (set == "hair-helmet")
      armor[static_cast<int>(ArmorPiece::Helmet)] =
          armorItem(ArmorMaterial::Iron, ArmorPiece::Helmet);
    for (uint8_t figure : {kFigureGirl, uint8_t(0)}) {
      for (bool behind : {false, true}) {
        for (uint8_t style = 1; style < std::size(kHairStyleNames); ++style) {
          PlayerLook look;
          look.figure = figure;
          look.hair = figure ? 3 : 0; // ginger and brown
          look.shirt = figure ? 7 : 2; // teal and blue
          look.hair_style = style;
          std::vector<ModelBox> model =
              headAndShoulders(playerModel(resolveLook(look, ""), armor), behind);
          out.push_back({std::string(figure ? "girl " : "boy ") + kHairStyleNames[style] +
                             (behind ? " back" : " front"),
                         std::move(model)});
        }
      }
    }
  } else if (set == "accessories") {
    // A column for each thing to wear: the hats in kHatNames' order after
    // "none", glasses, then the earrings. Rows: girl from the front, girl from
    // the back, boy from the front, boy from the back. Head and shoulders.
    std::vector<std::pair<std::string, PlayerLook>> things;
    for (uint8_t hat = 1; hat < std::size(kHatNames); ++hat)
      things.push_back({kHatNames[hat], {.hat = hat}});
    things.push_back({"glasses", {.glasses = 1}});
    for (uint8_t ear = 1; ear < std::size(kEarringNames); ++ear)
      things.push_back({kEarringNames[ear], {.earrings = ear}});
    for (uint8_t figure : {kFigureGirl, uint8_t(0)}) {
      for (bool behind : {false, true}) {
        for (auto [name, look] : things) {
          look.figure = figure;
          look.hair = figure ? 2 : 0; // blond and brown
          look.shirt = figure ? 7 : 2; // teal and blue
          look.hair_style =
              static_cast<uint8_t>(figure ? HairStyle::Long : HairStyle::Short);
          std::vector<ModelBox> model = headAndShoulders(playerModel(resolveLook(look, "")), behind);
          out.push_back({std::string(figure ? "girl " : "boy ") + name +
                             (behind ? " back" : " front"),
                         std::move(model)});
        }
      }
    }
  } else if (set == "outfits" || set == "outfits-armor") {
    // A column for each outfit: the tops in kTopNames' order, then shorts and a
    // skirt, then overalls over each of those. Rows as for "hair", whole figures.
    struct Outfit {
      const char *name;
      TopStyle top;
      BottomStyle bottom;
    };
    std::vector<Outfit> outfits;
    for (uint8_t top = 0; top < std::size(kTopNames); ++top)
      outfits.push_back({kTopNames[top], static_cast<TopStyle>(top), BottomStyle::Classic});
    outfits.push_back({"shorts", TopStyle::TShirt, BottomStyle::Shorts});
    outfits.push_back({"skirt", TopStyle::TShirt, BottomStyle::Skirt});
    outfits.push_back({"overalls shorts", TopStyle::Overalls, BottomStyle::Shorts});
    outfits.push_back({"overalls skirt", TopStyle::Overalls, BottomStyle::Skirt});
    ArmorLook armor{};
    if (set == "outfits-armor")
      for (int p = 0; p < kArmorPieces; ++p)
        armor[p] = armorItem(ArmorMaterial::Iron, static_cast<ArmorPiece>(p));
    for (uint8_t figure : {kFigureGirl, uint8_t(0)}) {
      for (bool behind : {false, true}) {
        for (const Outfit &o : outfits) {
          PlayerLook look;
          look.figure = figure;
          look.hair = figure ? 2 : 0; // blond and brown
          look.shirt = figure ? 8 : 3; // pink and green
          look.top = static_cast<uint8_t>(o.top);
          look.bottom = static_cast<uint8_t>(o.bottom);
          look.bottom_colour = 1; // denim
          look.shoe_colour = 4;   // red
          look.hair_style =
              static_cast<uint8_t>(figure ? HairStyle::Ponytail : HairStyle::Short);
          std::vector<ModelBox> model = playerModel(resolveLook(look, ""), armor);
          if (behind) model = turnedAbout(std::move(model));
          out.push_back({std::string(figure ? "girl " : "boy ") + o.name +
                             (behind ? " back" : " front"),
                         std::move(model)});
        }
      }
    }
  } else if (set == "held") {
    for (uint32_t i = 1; i <= static_cast<uint32_t>(kLastMaterialItem); ++i) {
      const ItemId id = static_cast<ItemId>(i);
      if (isValidItem(id)) out.push_back({std::string(itemDef(id).name), {}, id});
    }
  } else if (set == "hands") {
    for (const char *name : {"", "iron sword", "stone pickaxe", "iron axe", "wooden shovel",
                             "iron hoe", "bow", "fishing rod", "watering can", "bucket", "water bucket", "arrow", "bread",
                             "apple", "carrot", "coal", "sticks", "torch", "dirt", "stone",
                             "oak log", "crafting table"}) {
      if (!*name) out.push_back({"empty", {}, ItemId::NONE});
      else if (auto id = itemByName(name)) out.push_back({name, {}, *id});
    }
  }
  return out;
}

std::optional<ShotPlan> parseShotArgs(std::span<const std::string> args, std::string &error) {
  error.clear();
  if (std::find(args.begin(), args.end(), "--shot") == args.end()) return std::nullopt;
  ShotPlan plan;
  auto bad = [&](const std::string &why) {
    error = why;
    return std::nullopt;
  };
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &a = args[i];
    auto value = [&]() -> const std::string * { return i + 1 < args.size() ? &args[++i] : nullptr; };
    if (a == "--crouch") {
      plan.crouch = true;
      continue;
    }
    if (a == "--chill") {
      plan.chill = true;
      continue;
    }
    const bool known = a == "--shot" || a == "--view" || a == "--hold" || a == "--swing" ||
                       a == "--spin" || a == "--pitch" || a == "--wait" || a == "--size" ||
                       a == "--seed" || a == "--spawn" || a == "--draw" || a == "--gallery" ||
                       a == "--title" || a == "--screen" || a == "--mouse" ||
                       a == "--search";
    if (!known) return bad("unknown argument " + a);
    const std::string *v = value();
    if (!v) return bad(a + " needs a value");
    if (a == "--shot") {
      plan.path = *v;
    } else if (a == "--view") {
      if (*v != "first" && *v != "behind" && *v != "front") return bad("--view is first, behind or front");
      plan.view = *v;
    } else if (a == "--gallery") {
      if (galleryEntries(*v).empty()) return bad(
          "--gallery is animals, enemies, people, hands, held, hair, hair-helmet, accessories, "
          "outfits or outfits-armor");
      plan.gallery = *v;
    } else if (a == "--title") {
      if (*v != "main" && *v != "worlds" && *v != "multiplayer" && *v != "settings" &&
          *v != "character")
        return bad("--title is main, worlds, multiplayer, settings or character");
      plan.title = *v;
    } else if (a == "--screen") {
      if (*v != "inventory" && *v != "enchanting") return bad("--screen is inventory or enchanting");
      plan.screen = *v;
    } else if (a == "--search") {
      plan.search = *v;
      if (plan.screen.empty()) plan.screen = "inventory";
    } else if (a == "--mouse") {
      uint32_t x = 0, y = 0;
      const size_t comma = v->find(',');
      if (comma == std::string::npos || !number(v->substr(0, comma), x) ||
          !number(v->substr(comma + 1), y) || x > 4096 || y > 4096)
        return bad("--mouse is X,Y in pixels");
      plan.mouse_x = static_cast<int>(x), plan.mouse_y = static_cast<int>(y);
    } else if (a == "--hold") {
      plan.hold = itemByName(*v);
      for (const EnchantDef &def : enchants()) { // "fire iron sword"
        if (plan.hold || v->size() <= def.name.size() + 1 || (*v)[def.name.size()] != ' ') continue;
        const bool named = std::equal(def.name.begin(), def.name.end(), v->begin(), [](char a, char b) {
          return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
        });
        if (!named) continue;
        plan.hold = itemByName(v->substr(def.name.size() + 1));
        if (plan.hold && enchantFits(def.id, *plan.hold)) plan.hold_enchant = def.id;
        else plan.hold.reset();
      }
      if (!plan.hold) return bad("no item called " + *v);
    } else if (a == "--draw") {
      if (!floatNumber(*v, plan.draw) || plan.draw < 0.0f || plan.draw > 1.0f)
        return bad("--draw is 0 to 1");
    } else if (a == "--spawn") {
      plan.spawn = entityByName(*v);
      if (!plan.spawn) return bad("no creature called " + *v);
    } else if (a == "--swing") {
      if (!floatNumber(*v, plan.swing) || plan.swing < 0.0f || plan.swing > 1.0f)
        return bad("--swing is 0 to 1");
    } else if (a == "--spin") {
      if (!floatNumber(*v, plan.spin)) return bad("--spin is degrees");
    } else if (a == "--pitch") {
      if (!floatNumber(*v, plan.pitch) || plan.pitch < -89.0f || plan.pitch > 89.0f)
        return bad("--pitch is -89 to 89");
    } else if (a == "--wait") {
      if (!floatNumber(*v, plan.wait) || plan.wait < 0.0f || plan.wait > 120.0f)
        return bad("--wait is 0 to 120 seconds");
    } else if (a == "--seed") {
      if (!number(*v, plan.seed)) return bad("--seed is a number");
    } else if (a == "--size") {
      const size_t x = v->find('x');
      if (x == std::string::npos || !number(v->substr(0, x), plan.width) ||
          !number(v->substr(x + 1), plan.height) || plan.width < 64 || plan.height < 64 ||
          plan.width > 4096 || plan.height > 4096)
        return bad("--size is WIDTHxHEIGHT, 64 to 4096");
    }
  }
  if (plan.path.empty()) return bad("--shot needs a file name");
  return plan;
}

std::vector<uint8_t> encodePng(int width, int height, std::span<const uint8_t> rgb) {
  // Each row is a filter byte (none) and its pixels.
  std::vector<uint8_t> raw;
  raw.reserve(static_cast<size_t>(height) * (width * 3 + 1));
  for (int y = 0; y < height; ++y) {
    raw.push_back(0);
    raw.insert(raw.end(), rgb.begin() + static_cast<size_t>(y) * width * 3,
               rgb.begin() + static_cast<size_t>(y + 1) * width * 3);
  }
  // zlib, with the data in stored (uncompressed) blocks: big but simple.
  std::vector<uint8_t> z = {0x78, 0x01};
  uint32_t a = 1, b = 0;
  for (uint8_t byte : raw) {
    a = (a + byte) % 65521;
    b = (b + a) % 65521;
  }
  for (size_t at = 0; at < raw.size() || at == 0;) {
    const size_t n = std::min<size_t>(65535, raw.size() - at);
    const bool last = at + n >= raw.size();
    z.push_back(last ? 1 : 0);
    z.push_back(static_cast<uint8_t>(n & 0xFF));
    z.push_back(static_cast<uint8_t>(n >> 8));
    z.push_back(static_cast<uint8_t>(~n & 0xFF));
    z.push_back(static_cast<uint8_t>((~n >> 8) & 0xFF));
    z.insert(z.end(), raw.begin() + at, raw.begin() + at + n);
    at += n;
    if (last) break;
  }
  put32(z, (b << 16) | a);

  std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  std::vector<uint8_t> header;
  put32(header, static_cast<uint32_t>(width));
  put32(header, static_cast<uint32_t>(height));
  header.insert(header.end(), {8, 2, 0, 0, 0}); // 8 bit RGB
  chunk(out, "IHDR", header);
  chunk(out, "IDAT", z);
  chunk(out, "IEND", {});
  return out;
}

bool writePng(const std::string &path, int width, int height, std::span<const uint8_t> rgb) {
  if (width <= 0 || height <= 0 || rgb.size() != static_cast<size_t>(width) * height * 3) return false;
  const std::vector<uint8_t> bytes = encodePng(width, height, rgb);
  FILE *f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
  return std::fclose(f) == 0 && ok;
}
