#include "npc/dialogue.hpp"
#include "npc/villager.hpp"

namespace {

// Each list's order is its enum's.
constexpr const char *kHello[kNatures][3] = {
    {"Hello, hello! What a lovely face to see!", "Oh, a visitor! Come in, come in!",
     "Hi there, friend! You've made my day."},
    {"Hmph. You again? Or someone like you.", "Wipe your boots, would you?",
     "Yes, yes, hello. I suppose."},
    {"Oh! Um... hello.", "I didn't see you there... hi.", "H-hello. Nice to meet you, I think."},
    {"Hello... did you see that cloud just now?", "Oh. Are you real? I was daydreaming.",
     "Hi! I was just counting butterflies."},
    {"Ah, you've heard of me, no doubt!", "Welcome! You stand before a legend.",
     "Greetings! Autographs are later."},
};

constexpr const char *kMorning = "Up early, aren't you?";
constexpr const char *kDay = "Fine day for it.";
constexpr const char *kEvening = "The sun's getting low.";
constexpr const char *kNight = "It's late! Watch out for what walks at night.";

constexpr const char *kJob[kVillagerRoles][4] = {
    {"Water your crops and they'll thank you for it.",
     "I talk to my carrots. They're good listeners.",
     "A hoe, some seeds and patience: that's farming.",
     "Compost makes everything grow quicker. Smells, though."},
    {"Every tree I fell, I think of the one I should plant.",
     "A stone axe is fine. An iron one is finer.",
     "Planks go a long way if you don't waste them.",
     "You can hear a good log: it goes 'thock', not 'thup'."},
    {"Fish bite for those who wait.", "I once hooked a boot. Lovely boot.",
     "A Glowfin hides where the sun doesn't reach.",
     "Take a boat out. The water's full of surprises."},
    {"Red mushroom or brown, I check twice.", "A berry bush picked today will ripen again.",
     "Flowers know the weather before we do.",
     "Eat something warm and you'll feel yourself again."},
    {"I can fix anything, given enough time and one more hammer.",
     "A furnace never sleeps if you keep it fed.",
     "Deep down there's iron, gold and things that shine.",
     "Keep a torch handy. Keep two."},
};

constexpr const char *kLand[] = {
    "These plains go on and on. Good for galloping.",           // plains
    "Mind your step up here. Bears do not share paths.",       // mountain
    "Sand in my bread, sand in my bed. I wouldn't leave.",     // desert
    "Beyond the shallows there's a fin that isn't a fish's.",  // ocean
    "Coconut weather! Every day is coconut weather.",          // tropical
    "When the petals fall it's like pink snow.",               // cherry
    "The woods are thick here. Mark your way home.",           // forest
    "Pine smoke and cold mornings: that's the taiga.",         // taiga
    "Wrap up warm. Even my eyebrows froze last week.",         // tundra
    "Have you seen the giraffes? Such long necks.",            // savanna
    "Squelch, squelch. You get used to it. Mostly.",           // swamp
    "Listen: the bamboo creaks when the pandas are about.",    // bamboo forest
};

constexpr const char *kChatter[kNatures][4] = {
    {"I baked a cake and ate it all. No regrets!", "Every day's a good day if you hum.",
     "You look like someone who does brave things.", "Come back soon, won't you?"},
    {"Too much noise. Too many zombies. Not enough soup.",
     "In my day we dug with our hands.", "The chickens look at me funny.",
     "I'm not cross. This is my face."},
    {"I like it when it's quiet like this.", "I named all the bunnies. Don't tell.",
     "You're easy to talk to, you know.", "Sometimes I practise saying hello."},
    {"What if the moon is just a very shy sun?", "I dreamt of a city under the lake.",
     "Do you think sheep count us?", "Somewhere there's a door I haven't opened."},
    {"I once punched a shark. It apologised.", "My beard, if I grew one, would be magnificent.",
     "I can hold my breath for a week. Roughly.", "Skeletons rattle when they hear my name."},
};

constexpr const char *kNewcomer = "New around here? Build a shelter before dark.";
constexpr const char *kSeasoned = "You've seen some things, I can tell. Stay sharp out there.";
constexpr const char *kHero = "Is it really you? The hero of the Grove!";

// A starting point in a list, different for each villager and each list.
template <int N> const char *pick(const char *const (&list)[N], uint32_t variant, int nth,
                                  uint32_t salt) {
  const uint32_t h = (villagerSeed(variant) ^ salt) * 2654435761u;
  return list[((h >> 16) + static_cast<uint32_t>(nth)) % N];
}

const char *timeOfDayLine(float t) {
  const float hour = t / 3600.0f;
  if (hour < 5.0f || hour >= 20.0f) return kNight;
  if (hour < 10.0f) return kMorning;
  return hour < 17.0f ? kDay : kEvening;
}

} // namespace

std::string villagerLine(uint32_t variant, const Talk &talk) {
  const int nature = static_cast<int>(villagerNature(variant));
  if (talk.turn <= 0)
    return std::string(pick(kHello[nature], variant, 0, 1)) + " I'm " +
           std::string(villagerName(variant)) + ". " + timeOfDayLine(talk.time_of_day);

  // Round the kinds of thing to say, each villager starting somewhere else.
  const int step = talk.turn - 1 + static_cast<int>(villagerSeed(variant) % 4);
  const int round = step / 4;
  switch (step % 4) {
  case 0:
    return pick(kJob[static_cast<int>(villagerRole(variant))], variant, round, 2);
  case 1:
    return pick(kChatter[nature], variant, round, 3);
  case 2:
    return kLand[static_cast<int>(villagerBiome(variant))];
  default:
    if (talk.level >= 15) return kHero;
    if (talk.level >= 5) return kSeasoned;
    if (talk.level >= 0) return kNewcomer;
    return pick(kChatter[nature], variant, round + 1, 3);
  }
}
