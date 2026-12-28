#include "core/shot.hpp"
#include "doctest/doctest.h"
#include <stb_image.h>
#include <cstdio>
#include <filesystem>

namespace {
std::optional<ShotPlan> parse(std::vector<std::string> args, std::string &error) {
  return parseShotArgs(args, error);
}
} // namespace

TEST_CASE("a normal launch is not a screenshot run") {
  std::string error;
  CHECK_FALSE(parse({}, error));
  CHECK(error.empty());
  CHECK_FALSE(parse({"--view", "front"}, error));
}

TEST_CASE("a screenshot run's options are read") {
  std::string error;
  auto plan = parse({"--shot", "a.png", "--view", "behind", "--hold", "iron sword", "--swing", "0.4",
                     "--crouch", "--spin", "90", "--pitch", "-20", "--wait", "2", "--size", "640x480",
                     "--seed", "7"},
                    error);
  REQUIRE(plan);
  CHECK(error.empty());
  CHECK(plan->path == "a.png");
  CHECK(plan->view == "behind");
  CHECK(plan->hold == ItemId::IRON_SWORD);
  CHECK(plan->swing == doctest::Approx(0.4f));
  CHECK(plan->crouch);
  CHECK(plan->spin == doctest::Approx(90.0f));
  CHECK(plan->pitch == doctest::Approx(-20.0f));
  CHECK(plan->wait == doctest::Approx(2.0f));
  CHECK(plan->width == 640);
  CHECK(plan->height == 480);
  CHECK(plan->seed == 7);
}

TEST_CASE("a title screen picture names its page") {
  std::string error;
  auto plan = parse({"--shot", "t.png", "--title", "worlds"}, error);
  REQUIRE(plan);
  CHECK(plan->title == "worlds");
  CHECK_FALSE(parse({"--shot", "t.png", "--title", "credits"}, error));
  CHECK_FALSE(parse({"--shot", "t.png", "--title"}, error));
}

TEST_CASE("a screenshot run has sensible defaults") {
  std::string error;
  auto plan = parse({"--shot", "x.png"}, error);
  REQUIRE(plan);
  CHECK(plan->view == "front");
  CHECK_FALSE(plan->hold);
  CHECK(plan->swing < 0.0f);
  CHECK_FALSE(plan->crouch);
}

TEST_CASE("mistakes in the options are named, not guessed at") {
  std::string error;
  CHECK_FALSE(parse({"--shot"}, error));
  CHECK(error.find("needs") != std::string::npos);
  CHECK_FALSE(parse({"--shot", "x.png", "--view", "sideways"}, error));
  CHECK_FALSE(parse({"--shot", "x.png", "--hold", "no such thing"}, error));
  CHECK(error.find("no such thing") != std::string::npos);
  CHECK_FALSE(parse({"--shot", "x.png", "--swing", "2"}, error));
  CHECK_FALSE(parse({"--shot", "x.png", "--size", "big"}, error));
  CHECK_FALSE(parse({"--shot", "x.png", "--wat"}, error));
  CHECK(error.find("--wat") != std::string::npos);
  CHECK_FALSE(parse({"--shot", "x.png", "--spin"}, error));
}

TEST_CASE("items are found by name in any case, or by number") {
  CHECK(itemByName("Iron Sword") == ItemId::IRON_SWORD);
  CHECK(itemByName("iron sword") == ItemId::IRON_SWORD);
  CHECK(itemByName(std::to_string(static_cast<int>(ItemId::COAL))) == ItemId::COAL);
  CHECK_FALSE(itemByName("nothing like it"));
  CHECK_FALSE(itemByName("60000"));
  CHECK_FALSE(itemByName(""));
}

TEST_CASE("a PNG we write can be read back, pixel for pixel") {
  for (auto [w, h] : {std::pair{3, 2}, {1, 1}, {300, 70}}) { // the last is over one stored block
    std::vector<uint8_t> rgb(static_cast<size_t>(w) * h * 3);
    for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = static_cast<uint8_t>(i * 7 + (i >> 3));
    const std::vector<uint8_t> bytes = encodePng(w, h, rgb);
    int rw = 0, rh = 0, rc = 0;
    uint8_t *px = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &rw, &rh, &rc, 3);
    REQUIRE(px);
    CHECK(rw == w);
    CHECK(rh == h);
    CHECK(std::equal(rgb.begin(), rgb.end(), px));
    stbi_image_free(px);
  }
}

TEST_CASE("writing a PNG to a file works, and a bad size or path is refused") {
  const std::string path = (std::filesystem::temp_directory_path() / "voxel_shot_test.png").string();
  std::vector<uint8_t> rgb(2 * 2 * 3, 200);
  CHECK(writePng(path, 2, 2, rgb));
  CHECK(std::filesystem::file_size(path) > 40);
  std::remove(path.c_str());
  CHECK_FALSE(writePng(path, 3, 3, rgb));
  CHECK_FALSE(writePng("/no/such/dir/x.png", 2, 2, rgb));
}

TEST_CASE("--search opens the creative inventory, with or without words") {
  std::string error;
  const std::vector<std::string> args{"--shot", "a.png", "--search", ""};
  const auto plan = parseShotArgs(args, error);
  REQUIRE(plan);
  CHECK(plan->screen == "inventory");
  CHECK(plan->search == "");
}
