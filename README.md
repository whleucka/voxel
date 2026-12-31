# Grumblegrove

<img width="1400" height="788" alt="image" src="https://github.com/user-attachments/assets/7d10a202-0ce4-47ca-add0-c953b46a5fee" />

* A hobby voxel survival game, built from scratch in C++ and OpenGL.
* It started as an engine prototype to explore voxel rendering and chunk management, and grew into a game the family plays together on the home network.
* Fun fact: my daughter helped make some of the block textures!

## Features

- **A world to explore:** endless, seeded terrain with a dozen biomes (plains, forests, taiga, tundra, savanna, desert, swamps, bamboo, mountains, oceans, tropical islands and cherry groves), lakes, caves and caverns, a day and night cycle, and wild plants everywhere ([more](docs/world.md)).
- **Villagers:** little houses and farms out in the world, with people to chat to, trade with and defend from monsters.
- **Survival and creative:** mine, build, craft and smelt; watch your health, stamina and breath; or fly and build with everything ([more](docs/game-modes.md), [crafting](docs/crafting.md)).
- **Creatures:** farm animals to feed or hunt, horses and camels to ride, pets to tame, fish to catch, and at night zombies, mummies and skeleton archers ([more](docs/creatures.md)).
- **Tools, weapons and armor:** from wood to diamond, plus bows and arrows. Every swing rolls a d20, and you level up as you play ([more](docs/combat.md)).
- **Enchanting:** put fire, frost, extra ore and more on your gear at an Enchanting Table ([more](docs/enchanting.md)).
- **Things to build:** doors, stairs, fences, beds, chests, boats and TNT ([more](docs/building.md)).
- **A journal** of side quests and a collection of everything you find ([more](docs/journal.md)).
- **Play together:** host a world on your home network, and up to 8 players can join ([more](docs/multiplayer.md)).
- **Your own worlds:** create, rename and delete worlds; they save themselves every five minutes and when you quit.
- **Original art:** block textures hand-made in GIMP, plus generator scripts in `tools/` for the newer tiles.

Everything is explained in [the docs](docs/README.md).

---

## Getting Started

These steps get the game running on your machine. Tests and the screenshot tool are in [the developer notes](docs/developer.md).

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
    git clone https://github.com/whleucka/grumblegrove.git
    cd grumblegrove
    ```

2.  **Compile the project:**
    ```bash
    make
    ```
    This will compile all source files and create the executable in the `bin/` directory.

### Running

After successful compilation, you can run the game using:

```bash
./bin/app
```

Drawing blocks couldn't be *that* hard... *Right?*

### Launcher (Linux)

To start it from your app launcher as **Grumblegrove**, run `./install.sh`. It builds the game and adds a menu entry that starts it from this folder, so your worlds are the same ones.

## Controls

*   **W, A, S, D:** Move. **Space:** Jump. **Mouse:** Look around.
*   **Left Ctrl:** Sprint (uses stamina). **Left Shift:** Crouch, or get out of a boat.
*   **Left click:** Hit a creature, pick up an empty boat, or break a block (hold it in survival).
*   **Right click:** Place a block, put a boat on the water or get into one, feed an animal or pet, eat the food you're holding, cast and reel in a fishing rod, hold to draw a bow and release to shoot, open a chest, furnace, Crafting Table or Enchanting Table, open and shut a door or a gate, sleep in a bed, pick berries, eat a slice of cake, till, plant and water with a hoe, seeds or a watering can, fill or pour a bucket, or use compost.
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

## Ideas for next time

- **Your own look:** pick a color and a hat, so players can tell each other apart on the network
- **Quick-chat:** a wheel of "Hi!", "Follow me!" and "Help!" messages, with no typing needed
- **Hide-and-seek:** a network mini-game
- **In-game updates:** an Update button in the client that fetches the latest version and restarts the game when it's done, with an updating screen and a progress bar if possible

---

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
