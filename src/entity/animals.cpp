#include "entity/animals.hpp"
#include "block/block_data.hpp"
#include "biome/biome_manager.hpp"
#include "core/constants.hpp"
#include "world/world.hpp"
#include <algorithm>
#include <cmath>

bool animalCanSpawn(EntityKind kind, const World &world, glm::ivec3 ground,
                    float time_of_day) {
  if (!isAnimal(kind)) return false;
  if (time_of_day < kDaylightStart || time_of_day > kDaylightEnd) return false;

  const AnimalDef &a = *entityType(kind).animal;
  BlockType below = world.getBlockAt(glm::vec3(ground) + 0.5f);
  if (std::find(a.ground.begin(), a.ground.end(), below) == a.ground.end())
    return false;

  int cx = static_cast<int>(std::floor(static_cast<float>(ground.x) / kChunkWidth));
  int cz = static_cast<int>(std::floor(static_cast<float>(ground.z) / kChunkDepth));
  BiomeType biome = BiomeManager::getBiomeForChunk(cx, cz);
  return std::find(a.biomes.begin(), a.biomes.end(), biome) != a.biomes.end();
}

bool sharkCanSpawn(const World &world, glm::ivec3 cell, float) {
  auto water = [&](glm::ivec3 c) { return isWater(world.getBlockAt(glm::vec3(c) + 0.5f)); };
  if (!water(cell)) return false;
  // Deep: kSharkMinDepth of water in the column here.
  int depth = 1;
  for (int y = cell.y + 1; water({cell.x, y, cell.z}) && depth < kSharkMinDepth; ++y) ++depth;
  for (int y = cell.y - 1; water({cell.x, y, cell.z}) && depth < kSharkMinDepth; --y) ++depth;
  if (depth < kSharkMinDepth) return false;
  // Out at sea: water all round, kSharkShoreDistance off.
  for (glm::ivec3 o : {glm::ivec3(kSharkShoreDistance, 0, 0), glm::ivec3(-kSharkShoreDistance, 0, 0),
                       glm::ivec3(0, 0, kSharkShoreDistance), glm::ivec3(0, 0, -kSharkShoreDistance)})
    if (!water(cell + o)) return false;
  int cx = static_cast<int>(std::floor(static_cast<float>(cell.x) / kChunkWidth));
  int cz = static_cast<int>(std::floor(static_cast<float>(cell.z) / kChunkDepth));
  return BiomeManager::getBiomeForChunk(cx, cz) == BiomeType::OCEAN;
}

namespace {

// SpawnRule takes a plain function pointer, so one instantiation per kind.
template <EntityKind K>
bool canSpawn(const World &world, glm::ivec3 ground, float time_of_day) {
  return animalCanSpawn(K, world, ground, time_of_day);
}

} // namespace

void registerAnimalSpawns(Spawner &spawner) {
  spawner.addRule({EntityKind::Woolly, kAnimalsPerPlayer, kAnimalSpawnIntervalMs,
                   canSpawn<EntityKind::Woolly>});
  spawner.addRule({EntityKind::Bunny, kAnimalsPerPlayer, kAnimalSpawnIntervalMs,
                   canSpawn<EntityKind::Bunny>});
  spawner.addRule({EntityKind::ShellTurtle, kAnimalsPerPlayer, kAnimalSpawnIntervalMs,
                   canSpawn<EntityKind::ShellTurtle>});
  spawner.addRule({EntityKind::BlossomDeer, kAnimalsPerPlayer, kAnimalSpawnIntervalMs,
                   canSpawn<EntityKind::BlossomDeer>});
  spawner.addRule({EntityKind::Chicken, kAnimalsPerPlayer, kAnimalSpawnIntervalMs,
                   canSpawn<EntityKind::Chicken>});
  spawner.addRule({EntityKind::Pig, kAnimalsPerPlayer, kAnimalSpawnIntervalMs,
                   canSpawn<EntityKind::Pig>});
  spawner.addRule({EntityKind::Cow, kAnimalsPerPlayer, kAnimalSpawnIntervalMs,
                   canSpawn<EntityKind::Cow>});
  spawner.addRule({EntityKind::GrizzlyBear, kBearsPerPlayer, kAnimalSpawnIntervalMs,
                   canSpawn<EntityKind::GrizzlyBear>});
  spawner.addRule({EntityKind::Horse, kHorsesPerPlayer, kAnimalSpawnIntervalMs,
                   canSpawn<EntityKind::Horse>});
  spawner.addRule({EntityKind::Camel, kHorsesPerPlayer, kAnimalSpawnIntervalMs,
                   canSpawn<EntityKind::Camel>});
  spawner.addRule({EntityKind::Giraffe, kGiraffesPerPlayer, kAnimalSpawnIntervalMs,
                   canSpawn<EntityKind::Giraffe>});
  spawner.addRule({EntityKind::Panda, kBearsPerPlayer, kAnimalSpawnIntervalMs,
                   canSpawn<EntityKind::Panda>});
  spawner.addRule({EntityKind::Shark, kSharksPerPlayer, kAnimalSpawnIntervalMs, sharkCanSpawn,
                   Placement::Water});
  spawner.addRule({EntityKind::Puppy, kStraysPerPlayer, kStraySpawnIntervalMs,
                   canSpawn<EntityKind::Puppy>});
  spawner.addRule({EntityKind::Kitten, kStraysPerPlayer, kStraySpawnIntervalMs,
                   canSpawn<EntityKind::Kitten>});
}
