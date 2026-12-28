# Game modes

[Back to the docs](README.md)

## Your character

**Settings > Character** lets you choose a boy or girl figure, a hair style
(short, long, ponytail, pigtails, bun, braids, curly, spiky, mohawk, bald, or
the figure's own Classic), a hat
(bow, flower crown, cap, beanie, cat ears, cowboy hat), earrings, glasses, a
top (t-shirt, stripes, star shirt, hoodie, overalls, dress), shorts or a skirt,
and the colours of the hair, skin, eyes, shirt, trousers and shoes, next to a turning figure so you can see the
result. **Auto** shirts take their colour from your name. Your choices are
saved with your settings, so they follow you into every world, and other
players see them straight away, even if you change them during a game. Press
**V** to see your character in the world.

## Game modes

Each world is **Survival** or **Creative**, chosen when you create it and
changeable from the world list.

*   **Survival:** break blocks to collect them, place them to use them up,
    and watch your health, stamina and breath. No flying.
*   **Creative:** fly, place without running out, pick any item from the
    palette beside the inventory, and nothing can hurt you. Type in its box
    to search ("iron pick"), or scroll with the wheel or the bar.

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

## Creative mode, lava and water

fly, build without running out, and pick from every block, including planks, bricks, glass, eight bright colors, lamps and glowing lava. Lava is hot: it burns, and you keep burning a moment after you climb out, unless you jump in water. It runs slowly, falling off ledges and spreading up to three blocks across the ground, and dries up if you plug its source. Where it meets water it hardens: a source into **obsidian** (dig it with an iron pickaxe or better), flowing lava into cobblestone.

dig into a lake or the sea and the water runs out after you: it pours over ledges and spreads up to four blocks across the ground from where it lands, sloping down as it goes, so a waterfall into a cave makes a pool at its foot instead of flooding the cave. Plug what feeds it and it dries up; a hole dug in the sea's surface just fills back in.
