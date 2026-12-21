# Grumblegrove

<img width="1400" height="788" alt="image" src="https://github.com/user-attachments/assets/7d10a202-0ce4-47ca-add0-c953b46a5fee" />

* A hobby voxel survival game, built from scratch in C++ and OpenGL.
* It started as an engine prototype to explore voxel rendering and chunk management, and grew into a game the family plays together on the home network.
* Fun fact: my daughter helped make some of the block textures!

## Features

- **A world to explore:** endless terrain streamed in chunks across plains, forests, pine taiga, snowy tundra, savanna, swamps, bamboo forests, mountains, deserts, oceans, tropical islands and cherry groves. The climate runs from cold to hot, and mountains rise in ranges, snow-capped where it is cold; there are lakes on the flatter land, trees, a day/night cycle, clouds and shadows.
- **Caves:** new worlds have winding tunnels with glow crystals, shallow pools and gems in the walls, great caverns held up by stone pillars, waterfalls and lavafalls, and a lava sea at the very bottom ([more below](#caves)).
- **Wild plants:** every biome grows its own flowers, ferns, mushrooms, cactus, berry bushes or coral. Flowers make the dyes, and there are torches, stew, cookies and a cake to share ([more below](#wild-plants)).
- **Survival:** break blocks to collect them and place them to build. Watch your health, stamina and breath, and dig for coal, iron, copper, gold, emerald, ruby and diamond.
- **Creatures:**
  - Friendly Woollies, Bunnies, Shell Turtles, Blossom Deer, Chickens, Pigs and Cows. Feed them and they give you something back: a Woolly eats any leaves and gives you wool, a Chicken eats wheat seeds and lays an egg (cook it in a furnace for a Fried Egg), a Pig eats a carrot and digs up a mushroom, and a Cow eats wheat and gives milk (with an egg and wheat, that makes Pancakes). Or hunt them: a hit animal runs off, and one that falls drops **Raw Meat** (cook it in a furnace for Cooked Meat, a big meal). Pets and Shell Turtles are never hunted.
  - **Horses** gallop on the plains and the savanna. Give a wild one five treats of wheat or carrots and it's yours, with a saddle; then right-click to ride. W gallops (it turns where you look), S backs up, Space jumps a fence, and Shift gets off. Into deep water it swims, slowly, with you dry on its back (but sharks will still have a go), and Space heaves it out up a bank. A tamed horse waits where you leave it, anyone can ride it, and it's never hunted.
  - **Camels** plod across the desert and the savanna. Five cactus tame one, and then two can ride: the first in front steers, the second sits behind. Slower than a horse, and it only hops a block.
  - **Giraffes** tower over the savanna's acacias. They nibble any leaves, and a heart is all the thanks you get.
  - **Grizzly Bears** roam the mountains and pine woods. Get within about eight blocks, or hit one, and it charges; it gives up once you're well away. A handful of berries calms it down for a minute. On Peaceful they leave you be.
  - **Pandas** sit about in the bamboo forests. They're grumpy rather than fierce: come within five blocks, or hit one, and it comes for you, but it's softer than a bear. Bamboo calms it.
  - **Sharks** cruise the deep ocean, well out from shore. Swim within twelve blocks of one and it comes for you; climb into a boat or get out of the water and it gives up. Any raw fish calms it, and it's hunted for meat like the rest. On Peaceful they leave you be.
  - At night, Gloomlings, Thorn Crawlers, Zombies and bow-wielding Skeletons come out, Mummies shuffle through the desert (and stay after sunrise), and Cave Grumbles lurk in the dark underground.
  - Pebblefish, Sunfin and glowing Glowfin swim in lakes, the sea and cave pools.
- **Journal:** press **J** for your own book of side quests, with a stamp and a gift for each one you finish, and a collection of every creature, fish, gem and plant, each a "???" with a clue until you find it ([more below](#journal)).
- **Crafting:** discover recipes as you collect things, and build a Crafting Table for the bigger ones ([more below](#crafting)).
- **Smelting:** a furnace that cooks raw ore into ingots, and sand into glass, while you're off exploring ([more below](#smelting)).
- **Doors:** craft wooden doors, right-click to open and shut them; nothing gets through a closed one ([more below](#doors)).
- **Stairs and slabs:** half-block steps and floors in planks, cobblestone and four kinds of brick; walk up them without jumping ([more below](#stairs-and-slabs)).
- **Fences and ladders:** fence in a garden or a pen with a gate, and climb ladders up walls and down mine shafts ([more below](#fences-gates-and-ladders)).
- **Beds:** craft a bed in one of 8 colours, sleep through the night, and wake up there after you die ([more below](#beds)).
- **Chests:** craft chests to keep your things in, and hunt deep caves for locked treasure chests ([more below](#chests-and-treasure)).
- **Fishing:** make a rod, cast it, and reel in when the bobber dips. Cook your catch, or find treasure ([more below](#fishing)).
- **Pets:** tame a stray Puppy or Kitten with three treats, and it wears a collar, follows you everywhere and sits when you ask ([more below](#pets)).
- **Boats:** make a boat from planks, put it on the water and sail it, with a friend in the front seat ([more below](#boats)).
- **TNT:** craft it from coal and sand, light it with a torch, and stand back ([more below](#tnt)).
- **Farming:** till soil with a hoe, plant wheat, carrots and strawberries, keep them watered, and harvest them for food ([more below](#farming)).
- **Tools and weapons:** pickaxes, axes, shovels, swords and hoes from wood to diamond; mining takes time and the best ore needs the best picks ([more below](#tools-and-weapons)).
- **Armor:** helmets, chestplates, leggings, gloves and boots in copper, gold, iron, emerald, ruby and diamond ([more below](#armor)).
- **Dice:** every swing rolls a d20, so you can miss, crit or have your armor block a blow whole ([more below](#dice)).
- **Levels:** playing earns XP, from level 0 to 20 ([more below](#levels)).
- **Creative mode:** fly, build without running out, and pick from every block, including planks, bricks, glass, eight bright colors, lamps and glowing lava. Lava is hot: it burns, and you keep burning a moment after you climb out, unless you jump in water. It runs slowly, falling off ledges and spreading up to three blocks across the ground, and dries up if you plug its source. Where it meets water it hardens: a source into **obsidian** (dig it with an iron pickaxe or better), flowing lava into cobblestone.
- **Water:** dig into a lake or the sea and the water runs out after you: it pours over ledges and spreads up to four blocks across the ground from where it lands, sloping down as it goes, so a waterfall into a cave makes a pool at its foot instead of flooding the cave. Plug what feeds it and it dries up; a hole dug in the sea's surface just fills back in.
- **Play together:** host a world on your home network, and up to 8 players can join from the title screen.
- **Your own worlds:** create, rename and delete worlds. Each one saves its edits, inventories and mode, by itself every five minutes and when you quit.
- **Engine:**
  - Greedy meshing with frustum culling, multi-threaded chunk generation and deterministic, seeded worldgen.
  - Sky and block lighting, shadow mapping, and transparent and cut-out blocks.
  - A Dear ImGui debug panel (F12).
- **Original art:** block textures hand-made in GIMP, plus generator scripts in `tools/` for the newer tiles.

## Ideas for next time

- **Your own look:** pick a color and a hat, so players can tell each other apart on the network
- **Quick-chat:** a wheel of "Hi!", "Follow me!" and "Help!" messages, with no typing needed
- **Hide-and-seek:** a network mini-game
- **Better world generation:** some biomes (savanna, desert) come out very small, so animals spawn in them and wander off into places they don't belong, like giraffes in the forest. Bigger, more believable biomes, and animals that stay in the kind of land they suit
- **Fewer, smarter animals:** some areas get crowded. Spawning should look at how many are already about, and spread them out
- **Animals under water:** rabbits (and other land animals) can spawn in water. They should only spawn on dry ground
- **In-game updates:** an Update button in the client that fetches the latest version and restarts the game when it's done, with an updating screen and a progress bar if possible

---

## Getting Started

These instructions will get you a copy of the project up and running on your local machine for development and testing purposes.

### Prerequisites

You will need a C++ compiler (like g++), `make`, and the necessary OpenGL and GLFW development libraries installed on your system.

For Debian/Ubuntu-based systems, you might need (I use arch btw):

```bash
sudo apt update
sudo apt install build-essential libglfw3-dev libgl-dev libx11-dev libxrandr-dev libxi-dev libglm-dev
```

Arch

```bash
sudo pacman -S glm glfw
```

### Building

1.  **Clone the repository:**
    ```bash
    git clone https://github.com/whleucka/voxel.git
    cd voxel
    ```

2.  **Compile the project:**
    ```bash
    make
    ```
    This will compile all source files and create the executable in the `bin/` directory.

### Testing

```bash
make test
```

This builds and runs the unit tests in `tests/` (doctest). They exercise the
game simulation directly and never open a window, so they also run in CI.

### Running

After successful compilation, you can run the game using:

```bash
./bin/app
```

Drawing blocks couldn't be *that* hard... *Right?*

### Screenshots from the command line

```bash
./bin/app --shot out.png --hold "iron sword" --view front --swing 0.4
```

This opens a throwaway world (`saves/shot`, wiped each time, so your own worlds
are never touched) in a hidden window, sets the scene up, saves one picture and
quits. It's for checking how things look without playing: `--view` is `first`,
`behind` or `front`; `--hold` an item's name or number; `--swing` how far
through a swing (0 to 1); `--crouch`; `--spin` turns the figure (degrees) and
`--pitch` tilts where it looks; `--wait` is the seconds to let the world load
(default 4); `--size 900x700`; `--seed`; `--spawn skeleton` drops a creature three
blocks ahead (enemies that vanish by day make it an evening shot).

To launch it from your app launcher as **Grumblegrove** (Linux), run `./install.sh`. It builds the game and adds a menu entry that starts it from this folder, so your worlds are the same ones.

## Controls

*   **W, A, S, D:** Move. **Space:** Jump. **Mouse:** Look around.
*   **Left Ctrl:** Sprint (uses stamina). **Left Shift:** Crouch, or get out of a boat.
*   **Left click:** Hit a creature, pick up an empty boat, or break a block (hold it in survival).
*   **Right click:** Place a block, put a boat on the water or get into one, feed an animal or pet, eat the food you're holding, cast and reel in a fishing rod, hold to draw a bow and release to shoot, open a chest, furnace or Crafting Table, open and shut a door or a gate, sleep in a bed, pick berries, eat a slice of cake, till, plant and water with a hoe, seeds or a watering can, or use compost.
*   **E:** Inventory. **J:** Journal (survival). **1-0 / scroll:** Hotbar. **Q / Ctrl+Q:** Drop one / the stack.
*   **F:** Toggle fly mode (creative worlds only). Space and Shift fly up and down.
*   **T:** Chat. Type and press Enter (or click Send); Esc closes it.
*   **P:** Drop a map pin where you stand, or pick up the one next to you.
*   **V:** Change the view: first person, from behind, or from in front.
*   **ESC:** Close the inventory or the journal, or open the pause menu (Resume, Settings,
    Save game, Return to title screen, Exit game). Single player pauses.
*   **F5:** Save the world. **F11:** Toggle fullscreen.
*   **K:** Your feats (survival).
*   **F12:** Debug panel (info, stats, where each frame's time goes on the CPU and GPU, wireframe, V-sync and host cheats).

## Your character

**Settings > Character** lets you choose a boy or girl figure and the colours
of the shirt, hair, skin and eyes, next to a turning figure so you can see the
result. **Auto** shirts take their colour from your name. Your choices are
saved with your settings, so they follow you into every world, and other
players see them straight away, even if you change them during a game. Press
**V** to see your character in the world.

## The map

The minimap in the top-left corner turns with you, so straight ahead is
always up. Outside it shows the land from above; underground it shows the
caves around your feet instead, open space light and rock dark, so you can find
your way back out. A little house marks home (your bed, or where the world
began if you haven't slept in one), and when home is too far to fit, the house
waits on the edge of the map, pointing the way.
Press **P** to drop up to eight coloured pins at places worth finding again,
like a cave mouth. They're saved with you. In multiplayer everyone sees
everyone's pins (other players' pins are diamonds, and only the player who
dropped one can pick it up), and the other players show as arrows in their
shirt colours, at any distance. Of everything waiting on the edge, the nearest
shows how many blocks away it is. The map can be turned off in Settings.

## Game modes

Each world is **Survival** or **Creative**, chosen when you create it and
changeable from the world list.

*   **Survival:** break blocks to collect them, place them to use them up,
    and watch your health, stamina and breath. No flying.
*   **Creative:** fly, place without running out, pick any item from the
    palette beside the inventory, and nothing can hurt you.

### Difficulty and food

Pick a difficulty in Settings (the host's applies to everyone):

*   **Peaceful:** no enemies.
*   **Easy:** fewer enemies, weaker and slower.
*   **Normal:** enemies as they're meant to be.
*   **Hard:** half as many enemies again, with half as much health again,
    and they hit harder.

Food heals you right away and also makes you **well fed**: 45 seconds per
point of food, up to 10 minutes (a loaf of Bread is 6 minutes). A loaf
next to your HP bar shows you're well fed, and blinks in the last 30
seconds. On **Normal and Hard** your health only comes back by itself
while you're well fed; when it can't, your HP bar looks darker. On
Peaceful and Easy it always comes back.

### Building blocks

Creative worlds also have blocks made for building: oak, pine, palm and
cherry **planks**, **bricks**, **stone bricks**, see-through **glass**, eight
bright **colored blocks** and a **lamp** that lights up a room. They're in
the palette beside the inventory.

The tiles are original pixel art drawn by `tools/gen_building_tiles.py`.
Each has a GIMP source in `assets/blocks/` (and a layer in
`assets/atlas/block_atlas.xcf`) for anyone who'd like to repaint it.
To try a new version, export your painting over its cell in
`res/block_atlas.png` (32×32 pixels; the cell is the layer's position in
the atlas). Clear pixels show as see-through on glass, leaves and glow
crystals. To go back to the generated art, run
`python3 tools/gen_building_tiles.py --only glow_crystal` (or any tile's name).

## Journal

Press **J** to open your journal. It has two tabs.

**Notes** are side quests, written by you to yourself: *"I bet a furnace
could melt this iron down."* Each note is a small goal, and it ticks itself
off when you do it, then the next note in the chain shows up. Finish a whole
chain and it gets a **DONE!** stamp and a gift, once:

| Chain | What you do | Gift |
|---|---|---|
| Settling in | Make a Crafting Table, make a bed, sleep through a night | 8 Torches |
| Hot stuff | Find iron, melt it into an ingot, make an iron pickaxe | 3 Iron Ingots |
| Making friends | Feed an animal, tame a pet, go for a boat ride | 3 Berry Cookies |
| Green thumb | Till soil, grow wheat, bake bread, make a cake | 4 Compost |
| Gone fishing | Make a rod, catch a fish, cook it, catch a Glowfin | a Treasure Key |
| Deep down | Find a glow crystal, open a treasure chest, find a diamond | a Diamond |
| Fire and water | Find a great cavern, see the lava sea, dig obsidian, find a waterfall underground | 4 Obsidian |

The other chains show up once you've made your first Crafting Table. When
someone finishes a chain, everyone playing sees it in chat.

The **Collections** tab has four pages:
**Creatures**, **Fish**, **Gems & Ores** and **Plants**. Each entry is a dark
"???" until you find it, and hovering over it shows a clue to where it lives.

- **Creatures** are filled in when you get near one, friendly or not.
- **Fish, gems and plants** are filled in the first time you hold one, even if
  a friend gave it to you.
- **New finds:** each one pops up "New in your journal". Fill a whole page
  and everyone playing hears about it in chat.

The journal is for survival worlds only: in creative, J does nothing. Everyone playing on the
network has their own, and it's saved with the world. Worlds from before the
journal start with everything you've already held filled in, and chains
you've already done give their gifts as soon as you join.

## Crafting

Open your inventory (**E**) and the **Crafting** panel is on the left.
Recipes are *discovered*: one shows up once you've held every ingredient,
and the rest stay as **???** until you find what they need. Each player
discovers their own.

*   **Anywhere:** planks from logs, sticks, a **Crafting Table**, a boat,
    **torches** (4 from a coal or charcoal and a stick) and **compost**
    (4 leaves of any kind).
*   **At a Crafting Table** (right-click it, or stand next to it): stone,
    sandstone and snow bricks, white blocks, colored blocks dyed with
    flowers, lamps, the Furnace, stairs and slabs, and the plant foods.

Click a recipe to make one, shift-click to make as many as you can.
Crouch and right-click to build against a table instead of opening it.

## Smelting

Build a **Furnace** (8 cobblestone at a Crafting Table), place it and
right-click it. Put something to smelt in the top-left slot and fuel in
the slot below; it cooks one item every five seconds, keeps going while
you're away, and glows while it burns.

*   **Raw iron, copper and gold** → ingots
*   **Sand** → glass, **cobblestone** → stone, **sandstone** → bricks
*   **Logs** → charcoal
*   **Raw meat** → cooked meat

Fuel: coal or charcoal smelts 8 items, a log 2, planks 1½, sticks ½.
Shift-click sends things to the right slot. Breaking a furnace drops
everything in it.

## Tools and weapons

In survival, blocks take time to break: **hold** the left button and a ring
round the crosshair fills up. The wrong tool or a bare hand is very slow
(stone and wood take three times as long, dirt, sand and snow twice), and
stone and ore give nothing without a pickaxe, so start by punching a tree and
making tools.

Make tools at a Crafting Table from sticks and a material:

| Tool | Head | Speeds up |
|---|---|---|
| Pickaxe | 3 | stone, ore, bricks, glass, furnaces |
| Axe | 3 | logs, planks, crafting tables, leaves |
| Shovel | 1 | dirt, grass, sand, snow |
| Sword | 2 | fighting |

Materials, worst to best: **wood** (planks), **stone** (cobblestone),
**copper** and **iron** (ingots from a furnace), then **ruby**, **emerald**
and **diamond**. Coal and copper ore need a stone pickaxe, iron and gold a
copper one, and gems an iron one: until you have it, ore won't budge, and
the game tells you which pickaxe you need. Tools wear out (watch the bar under the
icon). Gem tools have a trick each: a ruby sword sets enemies alight and an
emerald pickaxe sometimes doubles ore. **Diamond** is in a league of its own:
it digs six times as fast as stone, its sword hits four times as hard, its
tools last twelve times as long, and its pickaxe doubles ore half the time.
Creative breaks everything in one hit, as before.

In first person you see what you're holding in your right hand (a tool, food,
or a little block): it
swings when you hit, dig or build, rises when you change slots, and bobs as
you walk. Settings has a **Held item** switch and a **View bobbing** one.
Others see it too, and so do you in third person (V): the figure carries it
in its right hand, swings when you hit, dig or build (and keeps swinging for as
long as you dig), turns its head to where you look, and leans forward when you
crouch.

## Armor

Craft armor at a Crafting Table from ingots (copper, gold, iron) or gems (emerald, ruby, diamond): a helmet takes 5, a chestplate 8, leggings 7, gloves 4 and boots 4. Open your inventory and shift-click a piece to put it on (or move it into its slot above the inventory). Other players see what you're wearing.

Armor blocks part of every blow from a creature, a blast or a cactus: from half its defense up to all of it, so weak attackers often do nothing at all while strong ones still get through. A full set's defense is 4 in copper, 7 in gold, 9 in iron, 13 in emerald or ruby and 18 in diamond. Falls, lava, fire and drowning get past it.

Each blow armor blocks costs one armor point (AP), however big the blow. The shield between your HP and SP bars shows what's left. A full set holds 110 AP in copper, 165 in gold, 220 in iron, 330 in emerald or ruby, and 440 in diamond. A spent piece stays on but blocks nothing until it's repaired: in the inventory, put one of its own ingots or gems on it to make it good as new.

## Dice

Fights roll a d20, like a tabletop game. Your swing misses on a 1 and crits on a 20 (a sword on 19 or 20 too) for double damage, and every hit does between 80% and 120% of your weapon's damage. A creature above your level is harder to hit: ten levels up, about 30% of swings miss. Creatures roll too: theirs miss on a 1 and hit half as hard again on a 20. "Miss", "Crit!", "Blocked", "Missed" and "Ouch!" float up to tell you how it went.

## Levels

In survival, almost everything you do earns XP: digging the world's own blocks (ore is worth the most, and blocks someone placed are worth nothing), fighting, harvesting, feeding animals, fishing, making something for the first time and filling in your journal. The bar above the hotbar shows your level and how far the next one is.

Everyone starts at level 0, and 20 is the top: a long haul. Creatures have levels too (below). Monster kills count for everyone nearby, and whoever's behind the highest level on earns faster. A level brings a title (Sprout, Wanderer, Delver, Warden, Legend of the Grove) and makes you tougher: HP and SP start at 60 and grow by 5 a level, to 160, and levelling up fills both bars. It also makes you handier: mining goes from 80% of the old speed up to 130%, hitting from 75% to 125%, swimming from 85% to 130%, and walking from 98% to 110%. Your title shows beside your name, and at level 20 your name turns gold.

### Feats

At levels 5, 10 and 15 you pick one of two. Press **K** to choose; you can change your mind at any time.

| Level | Either | Or |
|---|---|---|
| 5 | **Prospector:** sometimes an extra ore | **Green Thumb:** sometimes an extra crop or berry |
| 10 | **Spring Step:** jump a little higher (still not over fences) | **Otter:** hold your breath half as long again |
| 15 | **Monster Hunter:** hit monsters a fifth harder | **Thick Hide:** a quarter of blocked hits cost no AP |

### Creature levels

Where a creature appears sets its level, so the further from the world spawn you go, the tougher it gets:

| Zone | Blocks from spawn | Levels |
|---|---|---|
| The Grove | 0 to 300 | 0 to 2 |
| The Meadows | 300 to 700 | 3 to 6 |
| The Wilds | 700 to 1200 | 7 to 11 |
| The Deepwild | 1200 to 1800 | 12 to 16 |
| The Far Reaches | beyond 1800 | 17 to 20 |

Deep caves add up to 5 levels, and night adds 2 outside the Grove. A level 20 creature has 4 times the health and hits 2.6 times as hard. No monsters appear within 32 blocks of a bed.

Aim at a creature to see its name, level and health before you go near. The colour compares it with you: grey (trivial), green, yellow (a fair fight), orange, red, and a skull for 6 or more levels above you. Kills pay more XP the higher the creature's level, and very little once you're well past it.

A monster 6 or more levels above you leaves you be unless you come within 5 blocks or hit it.

Outside the Grove you may run into an **elite**: a named monster, bigger than the rest, 3 levels higher, with 3 times the health and XP, and gems for whoever brings it down. You also get XP the first time you reach each zone (100 for the Meadows, up to 1,000 for the Far Reaches).

## Chests and treasure

Make a **Chest** from 8 planks at a Crafting Table, place it and
right-click it: it holds 20 stacks. Shift-click moves things between the
chest and your inventory. Breaking a chest drops everything in it.

Somewhere deep in the caves, far below the sea, there are **treasure
chests**: dark wood with gold bands and a lock. They're rare, there's no
sign pointing to them, and you can't break them open. You need a
**Treasure Key** (2 gold ingots and a ruby, emerald or diamond at a
Crafting Table). Hold it and right-click the chest: the key is used up
and the chest is full of treasure, like ingots, gems, glow crystals, food,
sometimes a good tool, and now and then another key. After that it's an
ordinary chest you can keep using.

Treasure chests are only in worlds made from now on. Older worlds keep
exactly the terrain they had.

## Doors

Make **Wooden Doors** from 6 planks (any wood) at a Crafting Table: you
get two. Place one on the ground with two blocks of room above it, and it
faces you. Right-click either half to open or shut it; crouch to place a
block against it instead. It has a window in the top half, so you can see
who's outside.

A **closed door is a wall** to everything: players, enemies and
animals. Only players can open or break a door, so a house with one is a
safe place to spend the night. Leave it open and enemies can follow you
in. Breaking either half gives the door back.

## Stairs and slabs

Make them at a Crafting Table from oak, pine, palm or cherry **planks**,
**cobblestone**, **stone bricks**, **bricks**, **sandstone bricks** or
**snow bricks**: 6 make 4 **stairs**, and 3 make 6 **slabs**.

*   A **slab** is half a block high. Walk onto it without jumping, or use a
    row of them for a porch or a low floor. Put a slab on top of the same
    kind of slab and the two become one full block.
*   A slab goes in the **bottom half** of its space when you put it on top
    of something, and in the **top half** when you put it under a block or
    on the upper half of a block's side. Build a roof or a dock from
    top-half slabs and whatever you put on it (a block, a fence, a torch)
    sits flush on top. A top-half slab under the same kind of top-half slab
    makes a full block too.
*   A **stair** is two half steps. It goes down with its high side away
    from you, so walking forward goes up. Walk up a staircase without
    pressing jump. From behind or the sides it's a wall a block tall.

Creatures walk up them too. They break like the block they're made of,
and a stair always gives back the same stair, whichever way it faced.

## Fences, gates and ladders

All three are made at a Crafting Table from planks and **Sticks**.

| Recipe | Makes |
|---|---|
| 4 planks of one wood + 2 Sticks | 3 Oak, Pine, Palm or Cherry **Fences** |
| 2 planks of any wood + 4 Sticks | 1 **Fence Gate** |
| 7 Sticks | 3 **Ladders** |

*   **Fences** join up by themselves, to other fences, to a gate in line
    with them, and to walls. They're too tall to jump over, for you and for
    creatures, so a fenced pen keeps Woollies and stray pets in and enemies
    out.
*   A **Fence Gate** goes across the way you're looking. Right-click it to
    open and shut it. Only players can open gates, and a gate won't shut
    on someone standing in it.
*   A **Ladder** goes on the side of a block. Walk into it (or hold jump)
    to climb, crouch to hold on, and let go to slide slowly down. You don't
    get hurt falling onto a ladder. If the block behind it is broken, the
    ladder drops off.

## Beds

Make a **White Bed** from 3 wool (feed a Woolly some leaves) and 3 planks
(any wood) at a Crafting Table, then dye it with one of the coloured blocks' dyes for a **red**
(poppy), **orange** (hibiscus), **yellow** (buttercup), **green** (cactus),
**blue** (cornflower), **purple** (lavender) or **pink** (pink tulip) one.
Place it on the floor: its head goes the way you're looking. A bed is low,
so you can climb on and bounce about on it.

Right-click a bed and it becomes **your respawn point**: die, and you wake
up next to it. At **night**, right-clicking also puts you to bed. Once
**every player** is in bed, the night skips to 6:30 in the morning. You
can't sleep with a monster within 8 blocks, or in someone else's bed. Press
a movement key or jump to get up, and getting hurt wakes you. Break your bed
and you go back to the world spawn; breaking either half gives the bed back.

## Fishing

Fish swim in the world's water: **Pebblefish** in lakes, **Sunfin** in the
sea and round tropical islands, and **Glowfin**, with glowing spots, in dark
cave pools. They can't be hurt, and they never leave the water.

Make a **Fishing Rod** at a Crafting Table from 3 sticks and 2 wool (a
Woolly gives you wool). Right-click to cast, and watch the bobber. After a
while it dips under and **"Bite! Right-click!"** appears: right-click quickly
to reel in. Too early and the hook comes back empty; miss it and just wait
for the next bite. Cast where you can see fish swimming and they bite twice
as fast.

You'll mostly catch the fish that lives in that water, but now and then
something else: a shell, some sticks, a soggy boot, or, if you're lucky,
gold, an emerald or a diamond. Raw fish heal a little. Cook them in a
furnace and they heal a lot more. A rod lasts 64 catches.

## Bows and arrows

Make a **Bow** at a Crafting Table from 3 sticks and 3 wool. **Arrows** are
1 coal or charcoal, 1 stick and 1 feather, and you get 4. Chickens drop
feathers.

Hold the bow and **hold right-click** to pull it back: a ring fills around the
crosshair, and it takes a second to draw fully. Let go to loose an arrow where
you're looking. A light pull is slow and weak; a full draw flies fast and hits
about as hard as an iron sword. Arrows arc downward over distance, stick in
blocks for a while, and credit you for any kill. Each shot uses one arrow and
one use of the bow (250 in all). Creative mode needs neither. Switching items
puts the bow down without shooting.

### Skeletons

**Skeletons** walk the grass, mountains and snow at night. They don't rush you:
they stop at range (up to 18 blocks), take aim for a moment if they can see
you, and shoot an arrow every couple of seconds, aiming a little ahead for the
drop but not always straight. Get inside 6 blocks and they back away. Break
their line of sight with a wall or a tree and they come after you instead.
Their arrows roll like a blow (a miss on a 1, a crit on a 20), your armor helps,
and they harm only you, never creatures. They drop **bones**, sometimes arrows
and coal, and vanish at sunrise like Zombies.

## Boats

Make a **Boat** from 5 planks of any wood. You don't need a Crafting Table,
so you can make one at the shore. Right-click the water with it, and it
floats there facing the way you're looking.

Right-click the boat to get in. The first one in **drives** from the back
seat and a friend can ride in the front. **W** goes, **S** slows down and
then backs up, and the boat turns toward where you're looking. It's faster
than sprinting, and it doesn't tire you out. **Shift** gets you out, onto
the shore if there's some close by, or into the water beside the boat.

From a boat you can look all round, fish, eat and use your inventory, but
not build, break or fight. A boat stops at the shore and won't move on land.
Hit an empty boat to pick it up again. Boats never break, and a boat you
leave stays where you left it, even after you quit. Quit while you're in one
and you'll be back in your seat when you return.

## TNT

Make **TNT** at a Crafting Table from 5 coal or charcoal and 4 sand. Place it
like any block, then right-click it while holding a **torch** to light it
(the torch isn't used up). Crouch to put the torch on it instead. Breaking
TNT just gives it back; it never goes off by itself.

Lit TNT hops up, fizzes and flashes white, faster near the end, and
explodes four seconds later. The blast blows a rough crater about 7 blocks
across, and every block in it pops out as its item, so blasting ore gives
you the ore even without the right pickaxe (in creative nothing drops).
Bedrock, water and treasure chests hold. TNT that goes off underwater breaks
no blocks.

It hurts anyone close by, up to 60 HP right beside it and nothing past 7
blocks, and throws everyone and everything back. A new player only
just survives one; higher levels shrug it off better. Pets and animals are only thrown, never
hurt. Other TNT caught in a blast lights and goes off a moment later, so a
row goes off one after another. Save and quit with TNT lit and it'll be
back as a TNT block, unlit.

## Pets

Stray **Puppies** wander the plains, mountains and pine woods, and stray
**Kittens** the plains, forests, cherry groves and desert. Give one three treats, right-clicking
it with each, and it's yours. It gets a coloured collar, and a heart pops up
with every treat.

| Pet | Treats (any one) |
|---|---|
| Puppy | Berries, Strawberry or Bread |
| Kitten | Any raw fish |

Your pet follows you around. If you run, fly or sail far ahead, or it gets
stuck, it catches up and turns up beside you. Right-click it with anything
that isn't a treat to make it **sit** and stay. Do it again and it follows
you. Pets can't be hurt, never wander off, and are still there when you come
back to the world. Each player can have up to 6 pets, and a friend's pet
only sits for them.

## Farming

A play-tester's idea. Make a **hoe** at a Crafting Table from 2 of a tier's material
(planks, cobblestone, an ingot or a gem) and 2 sticks. Right-click **grass
or dirt** with it to till it into **farmland**. Tilling grass sometimes turns
up **Wheat Seeds** or **Carrot Seeds**; for **Strawberry Seeds**, take 1
Berries (from an animal that eats Cherry Blossom) to a table for 2 seeds.
Right-click farmland with seeds to plant them.

Crops only grow on **wet** soil, which is dark brown; dry soil is light
brown, and crops on it just wait. Farmland within **4 blocks of water** stays
wet by itself. Anywhere else, use a **Watering Can** (3 copper ingots at a
table): right-click water to fill it, then right-click farmland or a crop to
wet the 3×3 patch round it. A full can holds 10 splashes, and watered soil
stays wet for a day (20 minutes).

On wet soil a crop goes from sprout to ripe in about a day, and keeps growing
while you're away, as long as the world is open. Break a **ripe** crop to
harvest it: **wheat** gives 1 Wheat and 1–2 seeds (3 Wheat make **Bread** at a
table), **carrots** and **strawberries** give 2–3 to eat and a seed. Break one
before it's ripe and you just get the seed back. A block put on farmland
packs it back into dirt.

The crop and soil tiles are placeholders with GIMP sources in `assets/blocks/`,
for repainting.

## Wild plants

Worlds made from now on grow **wild plants**, different in every biome, so
you can tell where you are from what's growing:

| Biome | What grows |
|---|---|
| Plains | tall grass, patches of poppies, buttercups and cornflowers |
| Cherry groves | tall grass, pink tulips and daisies |
| Forests | tall grass, ferns, poppies and cornflowers, mushrooms under the trees |
| Pine taiga | ferns, lavender, **berry bushes**, mushrooms under the pines |
| Tundra | tall grass where the snow thins out |
| Savanna | tall grass, buttercups and dead bushes on the dry grass |
| Swamps | ferns, cornflowers and mushrooms; **lily pads** on the pools |
| Bamboo forests | **bamboo** (craft a stalk into two sticks) and ferns |
| Mountains | ferns, lavender, and red and brown mushrooms under the pines |
| Tropics | hibiscus and **berry bushes** |
| Desert | **cactus** (it pricks!) and dead bushes |
| Ocean | pink, blue and yellow **coral** on the sea floor |
| Beaches | **shells** at the waterline |
| Caves | brown mushrooms |

Plants break at once and you walk through them. Break the ground under
one and it pops off. Put them back on the ground they grow on (flowers on
grass, cactus on sand). Tall grass sometimes gives a Wheat Seed, a dead bush
a stick, and shells a Sea Shell.

*   **Dyes:** each colour comes from its flower: red poppy, orange
    hibiscus, yellow buttercup, green cactus, blue cornflower, purple
    lavender, pink tulip. 8 white blocks and a flower make 8 coloured
    ones. **White blocks** come from 8 sand and wool, a daisy or a sea shell.
*   **Berry bushes:** right-click a ripe one for 2 Berries. It ripens again
    in 5 minutes.
*   **Torches:** right-click the floor or the side of a block. They light up
    caves and keep monsters away.
*   **Food:** **Mushroom Stew** (a red and a brown mushroom), **Berry
    Cookies** (4 from 2 wheat and a berry), and a **Cake** (3 wheat, 2
    strawberries and sweet petals). Put the cake down and anyone hungry can
    right-click it for a slice; it lasts 4 slices.
*   **Compost:** right-click a growing crop to grow it a stage, a picked
    bush to ripen it, or grass or sand to sprout that biome's plants. It
    works in older worlds too, which is how they get flowers.
*   **Bricks:** 4 sandstone or 4 snow make 4 bricks (snow bricks make good
    igloos).

The plant tiles are placeholders with GIMP sources in `assets/blocks/`,
for repainting.

## Caves

Worlds made from now on have **natural caves**: winding tunnels, some
opening onto hillsides so you can walk straight in, and now and then
opening out into a **room** 10–20 blocks across, big enough for an
underground base. Deep inside you'll find
**glow crystals** (break one to take its light home), clusters of shards
growing up from the floor and hanging from the ceiling, **pools** filling
hollows in the floor (2–3 deep, so mind your breath), and
ore in the walls. Deep down, far below the sea, there are rare **gem
pockets**: a clump of rubies, emeralds or diamonds together. Most are in a
cave wall, the rest buried in the rock. Bedrock is only the floor of the
world. Cave Grumbles only appear
in the dark, so a crystal, lamp or torch keeps the area around it safe.

In some stretches of the world the rock opens into a **cavern**: a huge
hall tens of blocks across and up to thirty high, its roof held up by
stone pillars. At the very bottom of the world is the **lava sea**: any
cave that reaches down that far ends in a glowing lake of lava, so the
deepest caverns are lit from below. Mind your step: lava bubbles and pops,
embers rise off it, and it hisses when water hardens it or something falls in.

Look out for **waterfalls** pouring from cavern walls into a pool where
they land, and deep down, **lavafalls**. Where a waterfall reaches the lava
sea, the lava it lands on has hardened to obsidian.

Worlds made before caves keep exactly the terrain they had: each world
remembers which generator made it.

## Playing together (home network)

The game opens on a title menu, with your last world slowly circling behind
it. Type your name, then:

*   **Single player:** pick a world from your list (or create, rename,
    change the mode of, or delete one), then **Play**, or **Host on network** to let others on your
    network join. F12 shows the address and port guests can use.
*   **Multiplayer:** games on your network are listed automatically; if yours
    isn't, type the host's address (e.g. `192.168.1.20`).
*   **Settings:** difficulty, render distance, field of view, mouse
    sensitivity, fullscreen, vsync, clouds and shadows. Also in the pause menu.

Up to 8 players. Press **T** to chat: messages show bottom-left with the
time and who said them, along with news like who joined, who's sleeping
and who was beaten by a Zombie. Guests keep their inventory in the host's
world under their name. The host needs TCP port 47800 and UDP port 47801 open. Only the host
can use the F12 cheats. Guests play in the host's world mode.


## Music and sound

One track plays by day and another by night, crossfading at 06:00 and 18:00,
with a minute or two of quiet between plays. Set the volume under Settings,
or with `music-volume` in `voxel.properties`. See [CREDITS.md](CREDITS.md).

You hear footsteps as you walk, quieter when you crouch, along with a thud when
you land from a jump or fall and a step for each rung of a ladder. Other
players' steps come from where they are, up to 16 blocks away. Doors creak
open and thud shut, and fence gates sound lighter; everyone within 16 blocks
hears them. Mining chips away with a sound for stone, wood, glass or soft
blocks, and everyone nearby hears a block break or go down, along with
tilling, planting and launching a boat. Lit TNT fizzes, and its boom
carries 48 blocks. Hits on creatures punch (or slash, with a sword), the last
one thumps, and so does an enemy's hit on you. Throwing something, eating, a
tool snapping and a furnace's door are heard nearby too. Only you hear items
coming into your inventory (gems and ingots jingle), crafting, and the
inventory and journal opening and turning pages. Effects follow the Effects
slider, or `sfx-volume`.

## Contributing

Contributions are welcome! If you have suggestions for improvements, bug fixes, or new features, please feel free to open an issue or submit a pull request.

## License

This project is licensed under the MIT License - see the [LICENSE](LICENSE) file for details.

## Acknowledgments

*   [LearnOpenGL.com](https://learnopengl.com/): Learning OpenGL resource.
*   [gimp](https://www.gimp.org): GNU Image Manipulation Program.
*   [GLFW](https://www.glfw.org/): For window and input management.
*   [GLAD](https://glad.dav1d.de/): For loading OpenGL function pointers.
*   [Dear ImGui](https://github.com/ocornut/imgui): For the immediate-mode GUI used for debugging.
*   [miniaudio](https://miniaud.io): For music and sound playback.
*   [stb_vorbis](https://github.com/nothings/stb/blob/master/stb_vorbis.c): For reading Ogg Vorbis sound effects.
*   [stb_image](https://github.com/nothings/stb/blob/master/stb_image.h): For easy image loading.
