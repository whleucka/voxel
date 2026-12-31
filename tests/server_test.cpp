#include "doctest/doctest.h"
#include "core/server.hpp"
#include "core/settings.hpp"
#include "net/net_connection.hpp"
#include "test_util.hpp"
#include <chrono>
#include <fstream>
#include <functional>
#include <thread>

namespace {

struct ServerRig {
  ScopedRenderDistance rd{1};
  ScopedSeed seed;
  TempDir dir;
  std::string saved_world = g_settings.world_name;
  std::string error;
  std::unique_ptr<Server> server;

  ServerRig() { g_settings.world_seed = 1234; }
  ~ServerRig() {
    server.reset();
    g_settings.world_name = saved_world;
  }

  std::string world() const { return (dir.path / "home").string(); }
  bool has(const char *file) const { return std::filesystem::exists(dir.path / "home" / file); }

  void start(std::string owner = "") {
    Server::Options o;
    o.world = "home";
    o.owner = std::move(owner);
    o.root = dir.path.string();
    o.beacon = false;
    server = Server::start(o, error);
    REQUIRE_MESSAGE(server, error);
    server->game().spawner() = Spawner{};
  }

  // Runs the server until `done` (3 s at most).
  bool until(const std::function<bool()> &done) {
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (std::chrono::steady_clock::now() < deadline) {
      server->frame(Game::kTickSeconds, 0.0);
      if (done()) return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
  }

  // The first event of type T the guest hears.
  template <class T> std::optional<T> hear(NetConnection &guest) {
    std::optional<T> heard;
    until([&] {
      std::vector<Event> got;
      guest.poll(got);
      for (const Event &e : got)
        if (const T *t = std::get_if<T>(&e); t && !heard) heard = *t;
      return heard.has_value();
    });
    return heard;
  }

  std::unique_ptr<NetConnection> join(const std::string &name) {
    auto guest = std::make_unique<NetConnection>();
    REQUIRE(guest->connect("127.0.0.1", server->port(), error));
    guest->send(Join{name});
    return guest;
  }

  // A world someone hosted from the game: their character, a pet and a boat.
  void hostedWorld() {
    WorldSave::LevelData level;
    level.seed = 1234;
    WorldSave::PlayerData pd;
    pd.position = {40.0f, 200.0f, 8.0f};
    REQUIRE(WorldSave::save(world(), level, pd, {}));
    std::vector<ItemStack> slots(3);
    slots[2] = {ItemId::DIAMOND, 7};
    REQUIRE(WorldSave::saveInventory(world(), slots));
    WorldSave::Progress progress;
    progress.coins = 55;
    REQUIRE(WorldSave::saveProgress(world(), progress));
    WorldSave::PetRecord pet;
    pet.kind = static_cast<uint16_t>(EntityKind::Kitten);
    pet.position = pd.position;
    REQUIRE(WorldSave::savePets(world(), std::vector{pet}));
  }
};

} // namespace

TEST_CASE("--server's arguments") {
  std::string error;
  auto parse = [&](std::vector<std::string> args) {
    error.clear();
    return parseServerArgs(args, error);
  };
  CHECK_FALSE(parse({}));
  CHECK_FALSE(parse({"--shot", "a.png"}));
  CHECK(error.empty());

  auto plain = parse({"--server"});
  REQUIRE(plain);
  CHECK(plain->world == g_settings.world_name);
  CHECK(plain->port == g_settings.server_port);
  CHECK(plain->owner.empty());

  auto full = parse({"--server", "--world", "our home", "--port", "5000", "--owner", "Pat"});
  REQUIRE(full);
  CHECK(full->world == "our home");
  CHECK(full->port == 5000);
  CHECK(full->owner == "Pat");

  for (std::vector<std::string> args : {std::vector<std::string>{"--server", "--world"},
                                        {"--server", "--port", "70000"},
                                        {"--server", "--port", "0"},
                                        {"--server", "--port", "12x"},
                                        {"--server", "--fast"}}) {
    CHECK_FALSE(parse(args));
    CHECK_FALSE(error.empty());
  }
}

TEST_CASE_FIXTURE(ServerRig, "a server makes its world, and time stands still while it's empty") {
  start();
  CHECK(has("level.dat"));
  const float then = server->game().clock().time_of_day;
  for (int i = 0; i < 40; ++i) server->frame(Game::kTickSeconds, 0.0);
  CHECK(server->game().clock().time_of_day == then);

  auto guest = join("Bea");
  REQUIRE(hear<Joined>(*guest));
  for (int i = 0; i < 40; ++i) server->frame(Game::kTickSeconds, 0.0);
  CHECK(server->game().clock().time_of_day > then);
}

TEST_CASE_FIXTURE(ServerRig, "a guest leaving saves the world, and no host is made up") {
  start();
  auto guest = join("Bea");
  REQUIRE(hear<Joined>(*guest));
  CHECK_FALSE(has("edits.dat"));
  guest.reset();
  REQUIRE(until([&] { return server->game().playerCount() == 0; }));
  CHECK(has("edits.dat"));
  CHECK(has("players/Bea.dat"));
  CHECK_FALSE(has("player.dat"));
  CHECK_FALSE(has("inventory.dat"));
}

TEST_CASE_FIXTURE(ServerRig, "guests don't replace the character of whoever hosted the world") {
  hostedWorld();
  start();
  auto guest = join("Bea");
  auto joined = hear<Joined>(*guest);
  REQUIRE(joined);
  CHECK(joined->position != glm::vec3(40.0f, 200.0f, 8.0f));
  server->stop();

  WorldSave::PlayerData pd;
  REQUIRE(WorldSave::loadPlayer(world(), pd));
  CHECK(pd.position == glm::vec3(40.0f, 200.0f, 8.0f));
  std::vector<ItemStack> slots;
  REQUIRE(WorldSave::loadInventory(world(), slots));
  CHECK(slots[2] == ItemStack{ItemId::DIAMOND, 7});
}

TEST_CASE_FIXTURE(ServerRig, "--owner makes the host's character a guest's, once") {
  hostedWorld();
  start("Pat");
  CHECK_FALSE(has("player.dat"));
  CHECK(has("player.dat.moved"));
  CHECK(has("inventory.dat.moved"));

  auto guest = join("Pat");
  auto joined = hear<Joined>(*guest);
  REQUIRE(joined);
  CHECK(joined->position == glm::vec3(40.0f, 200.0f, 8.0f));
  const PlayerState *pat = server->game().findPlayer(joined->id);
  REQUIRE(pat);
  CHECK(pat->inventory.slot(2) == ItemStack{ItemId::DIAMOND, 7});
  CHECK(pat->coins == 55);
  server.reset();
  std::vector<WorldSave::PetRecord> pets;
  REQUIRE(WorldSave::loadPets(world(), pets));
  REQUIRE(pets.size() == 1);
  CHECK_FALSE(pets[0].host);
  CHECK(pets[0].name == "Pat");

  // Started the same way again, as a service would be: nothing more to move.
  start("Pat");
  REQUIRE(server->game().guestRecord("Pat"));
  CHECK(server->game().guestRecord("Pat")->progress.coins == 55);
}

TEST_CASE_FIXTURE(ServerRig, "stopping says goodbye") {
  start();
  auto guest = join("Bea");
  REQUIRE(hear<Joined>(*guest));
  server->stop();
  std::optional<Disconnected> bye;
  for (int i = 0; i < 300 && !bye; ++i) {
    std::vector<Event> got;
    guest->poll(got);
    for (const Event &e : got)
      if (const auto *d = std::get_if<Disconnected>(&e)) bye = *d;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  REQUIRE(bye);
  CHECK(bye->reason == "The server stopped");
}

TEST_CASE_FIXTURE(ServerRig, "a world that won't load is refused, not replaced") {
  std::filesystem::create_directories(world());
  { std::ofstream(world() + "/level.dat") << "not a level"; }
  Server::Options o;
  o.world = "home";
  o.root = dir.path.string();
  o.beacon = false;
  CHECK_FALSE(Server::start(o, error));
  CHECK_FALSE(error.empty());
  CHECK(has("level.dat"));
}
