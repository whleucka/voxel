#include "core/server.hpp"
#include "core/settings.hpp"
#include "net/wire.hpp"
#include "world/world_list.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <iostream>
#include <thread>
#include <unistd.h>

namespace {

volatile std::sig_atomic_t stop_asked = 0;
void askToStop(int) { stop_asked = 1; }

// This computer's name up to its first dot, for "World - elitedesk's game".
std::string computerName() {
  char buf[256] = {};
  if (gethostname(buf, sizeof buf - 1) != 0) return "server";
  std::string name(buf);
  name = name.substr(0, std::min(name.find('.'), Game::kMaxNameLength));
  return Game::validName(name) ? name : "server";
}

} // namespace

std::unique_ptr<Server> Server::start(const Options &opts, std::string &error) {
  if (!validWorldName(opts.world)) {
    error = "World names are 1-32 letters, digits, spaces, _ or -";
    return nullptr;
  }
  if (!opts.owner.empty() && !Game::validName(opts.owner)) {
    error = "--owner: names are 1-16 letters, digits, _ or -";
    return nullptr;
  }

  // Before the Game is made: its World reads this once.
  g_settings.render_distance = std::min(g_settings.render_distance, kLoadDistance);
  g_settings.world_name = opts.world;

  // Never loads over a folder it can't read: createWorld refuses one.
  const std::string dir = (std::filesystem::path(opts.root) / opts.world).string();
  if (WorldSave::LevelData level; !WorldSave::loadLevel(dir, level)) {
    if (auto problem = createWorld(opts.root, opts.world, std::to_string(g_settings.world_seed))) {
      error = *problem + ", but its level.dat won't load";
      return nullptr;
    }
    std::cout << "[server] made a new world, '" << opts.world << "'\n";
  }

  std::unique_ptr<Server> s(new Server);
  s->opts = opts;
  s->host_name = computerName();
  s->game_ = std::make_unique<Game>();
  Game &game = *s->game_;
  game.world().simulateOnly();

  // Listening comes first: if the port is taken, by another copy of this
  // server say, the world is left alone.
  s->net_ = std::make_unique<NetServer>(game);
  if (!s->net_->listen(opts.port, error)) {
    error = "Can't host on port " + std::to_string(opts.port) + ": " + error;
    s->stopped = true; // nothing loaded, so nothing to save
    return nullptr;
  }
  if (!game.load(dir)) {
    error = "Couldn't load '" + dir + "'";
    s->stopped = true;
    return nullptr;
  }
  game.enableVillages();

  if (!opts.owner.empty()) {
    if (game.guestRecord(opts.owner)) {
      std::cout << "[server] " << opts.owner << " already has a character here\n";
    } else if (!game.hasHostCharacter()) {
      std::cout << "[server] no host character here to give " << opts.owner << "\n";
    } else if (game.giveHostCharacterTo(opts.owner)) {
      std::cout << "[server] the host's character is now " << opts.owner << "'s\n";
    } else {
      error = "Couldn't give the host's character to " + opts.owner;
      s->stopped = true;
      return nullptr;
    }
  } else if (game.hasHostCharacter()) {
    std::cout << "[server] whoever hosted this world has a character nobody can play here; "
                 "--owner NAME gives it to that player\n";
  }

  std::string beacon_error;
  if (opts.beacon && !s->beacon.start(beacon_error))
    std::cerr << "[net] no LAN beacon (" << beacon_error << "); guests can type the address\n";
  return s;
}

Server::~Server() { stop(); }

void Server::frame(float dt, double now) {
  net_->poll();
  game_->pump();
  if (game_->playerCount() > 0) game_->advance(dt);
  net_->flush();

  const size_t count = game_->playerCount();
  if (count != players) {
    std::cout << "[server] " << count << (count == 1 ? " player" : " players") << " in the game\n";
    // The autosave stops with the ticks.
    if (count == 0) game_->save();
    players = count;
  }
  beacon.tick(now, {wire::kProtocolVersion, opts.world, host_name, static_cast<uint8_t>(count),
                    static_cast<uint8_t>(Game::kMaxPlayers), net_->port(), game_->mode()});
}

void Server::stop() {
  if (stopped) return;
  stopped = true;
  game_->save();
  net_->shutdown("The server stopped");
}

std::optional<Server::Options> parseServerArgs(std::span<const std::string> args,
                                               std::string &error) {
  if (std::find(args.begin(), args.end(), "--server") == args.end()) return std::nullopt;
  auto bad = [&](std::string why) {
    error = std::move(why) + " (usage: --server [--world NAME] [--port N] [--owner NAME])";
    return std::nullopt;
  };
  auto port = [](const std::string &text) -> std::optional<uint16_t> {
    uint16_t n = 0;
    auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), n);
    if (ec != std::errc() || end != text.data() + text.size() || n == 0) return std::nullopt;
    return n;
  };

  Server::Options o;
  o.world = g_settings.world_name;
  std::string port_text = std::to_string(g_settings.server_port);
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &a = args[i];
    if (a == "--server") continue;
    std::string *value = a == "--world"   ? &o.world
                         : a == "--port"  ? &port_text
                         : a == "--owner" ? &o.owner
                                          : nullptr;
    if (!value) return bad("unknown argument " + a);
    if (++i == args.size() || args[i].empty()) return bad(a + " needs a value");
    *value = args[i];
  }
  if (auto n = port(port_text)) o.port = *n;
  else return bad("the port must be from 1 to 65535, not " + port_text);
  return o;
}

int runServer(const Server::Options &opts) {
  std::cout << std::unitbuf; // each line reaches a log as it happens
  std::signal(SIGINT, askToStop);
  std::signal(SIGTERM, askToStop);

  std::string error;
  std::unique_ptr<Server> server = Server::start(opts, error);
  if (!server) {
    std::cerr << "[server] " << error << "\n";
    return 1;
  }
  std::cout << "[server] '" << opts.world << "' is open on port " << server->port();
  for (const std::string &a : net::lanAddresses()) std::cout << "  " << a << ":" << server->port();
  std::cout << "\n";

  using Clock = std::chrono::steady_clock;
  const Clock::time_point began = Clock::now();
  Clock::time_point last = began;
  while (!stop_asked) {
    const Clock::time_point now = Clock::now();
    // After a stall (the computer slept) it carries on, rather than catching up.
    const float dt = std::min(std::chrono::duration<float>(now - last).count(), 0.25f);
    last = now;
    server->frame(dt, std::chrono::duration<double>(now - began).count());
    std::this_thread::sleep_for(
        std::chrono::milliseconds(server->game().playerCount() > 0 ? 5 : 50));
  }
  std::cout << "[server] stopping\n";
  server->stop();
  return 0;
}
