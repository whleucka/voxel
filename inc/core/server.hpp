#pragma once

#include "net/discovery.hpp"
#include "net/net_server.hpp"
#include "sim/game.hpp"
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>

// A dedicated server: `./bin/app --server` runs one world for the home network
// with no window and no player of its own, so everyone who plays is a guest.
// While nobody is in the game, its time stands still.
class Server {
public:
  // How far round each player it keeps the world loaded, at most. It draws
  // nothing, so this only has to cover what the Game simulates (houses are
  // settled 144 blocks out); eight players apart still fit World's chunk limit.
  static constexpr int kLoadDistance = 160;

  struct Options {
    std::string world;     // under `root`; made if it isn't there
    uint16_t port = 0;     // TCP; 0 = any
    std::string owner;     // the player who gets the old host's character
    std::string root = "saves";
    bool beacon = true;    // announce on the LAN
  };

  // Loads (or makes) the world and starts listening. Nothing on failure
  // (error says why).
  static std::unique_ptr<Server> start(const Options &opts, std::string &error);
  ~Server();

  // The network, then the Game's commands and, with someone playing, ticks.
  // `now` is wall time in seconds (beacon pacing).
  void frame(float dt, double now);
  // Saves and says goodbye to everyone. Idempotent; the destructor calls it.
  void stop();

  Game &game() { return *game_; }
  uint16_t port() const { return net_->port(); }

private:
  Server() = default;

  Options opts;
  std::string host_name; // shown in the list of games
  size_t players = 0;    // as of the last frame
  bool stopped = false;
  std::unique_ptr<Game> game_;
  std::unique_ptr<NetServer> net_; // after the Game it's attached to
  discovery::BeaconSender beacon;
};

// The server asked for by `args` (without the program name), or nothing when
// `--server` isn't there. What isn't given comes from g_settings. A mistake in
// the arguments leaves `error` set.
std::optional<Server::Options> parseServerArgs(std::span<const std::string> args,
                                               std::string &error);

// Runs until Ctrl+C or a SIGTERM (systemd's stop), then saves. Returns the
// program's exit code.
int runServer(const Server::Options &opts);
