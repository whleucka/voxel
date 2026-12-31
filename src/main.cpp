#include "core/config.hpp"
#include "core/constants.hpp"
#include "core/engine.hpp"
#include "core/server.hpp"
#include "core/settings.hpp"
#include "core/shot.hpp"
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char **argv) {
  // Load voxel.properties (writing a default file on first run) before the
  // engine reads any settings.
  loadServerProperties();

  std::string error;
  const std::vector<std::string> args(argv + 1, argv + argc);

  // A dedicated server: no window, no sound, no player of its own.
  std::optional<Server::Options> server = parseServerArgs(args, error);
  if (!error.empty()) {
    std::cerr << "[server] " << error << "\n";
    return 2;
  }
  if (server) return runServer(*server);

  std::optional<ShotPlan> shot = parseShotArgs(args, error);
  if (!error.empty()) {
    std::cerr << "[shot] " << error << "\n";
    return 2;
  }

  Engine engine(g_settings.window_width, g_settings.window_height, kAppTitle);
  if (shot) engine.setShot(*shot);
  if (!engine.init())
    return -1;
  engine.run();
  return engine.exitCode();
}
