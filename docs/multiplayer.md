# Playing together

[Back to the docs](README.md)

## Playing together (home network)

The game opens on a title screen, with your last world slowly circling behind
it and your character standing on its own patch of turf, name tag and all
(change the look in **Settings**, **Character**). Type your name, then:

*   **Single player:** pick a world from your list (or create, rename,
    change the mode of, or delete one), then **Play**, or **Host on network** to let others on your
    network join. F12 shows the address and port guests can use.
*   **Multiplayer:** games on your network are listed automatically; if yours
    isn't, type the host's address (e.g. `192.168.1.20`).
*   **Settings:** difficulty, render distance, field of view, mouse
    sensitivity, fullscreen, vsync, clouds and shadows. Also in the pause menu.

Up to 8 players. Everyone needs the same version of the game (otherwise
joining says **"Different game version"**), so update all the computers
together. Press **T** to chat: messages show bottom-left with the
time and who said them, along with news like who joined, who's sleeping
and who was beaten by a Zombie. Guests keep their inventory in the host's
world under their name. The host needs TCP port 47800 and UDP port 47801 open. Only the host
can use the F12 cheats. Guests play in the host's world mode.

## A world that's always open (dedicated server)

```bash
./bin/app --server --world "our home"
```

This runs one world with no window, sound or player of its own, so a computer
without a screen can keep it open all day. It shows up in everyone's
**Multiplayer** list as that computer's game.

*   `--world` is the folder under `saves/`; it's made if it isn't there. Without
    it, `world-name` in `voxel.properties` is used. That file also sets the
    difficulty, how fast days pass and, for a new world, the seed.
*   `--port` if not `server-port` (47800).
*   `--owner NAME` is for a world somebody used to host: see below.

While nobody is playing, time stands still: no crops grow and no nights pass.
The world is saved regularly during play, when the last player leaves, and when
the server stops (Ctrl+C). Nobody is the host, so nobody has the F12 cheats.

### Moving a world you already have

Copy its folder from `saves/` to the server's `saves/`, and keep the original as
a backup. Guests carry on where they were. The host's character has no name in
the save, so say whose it is the first time:

```bash
./bin/app --server --world "our home" --owner Pat
```

Pat then joins as **Pat** and has the same things, level and pets. This only
works if Pat has no guest character in that world yet. Leaving `--owner` on
later does nothing more.

### Starting it with the computer (Linux, systemd)

On the server, install the packages in the [README](../README.md) (the game
links to the graphics libraries even though it doesn't open a window here) and
build with `make`. Then save this as
`~/.config/systemd/user/grumblegrove.service`, with your own folder and world:

```ini
[Unit]
Description=Grumblegrove server

[Service]
WorkingDirectory=%h/grumblegrove
ExecStart=%h/grumblegrove/bin/app --server --world "our home"
Restart=on-failure
RestartSec=5

[Install]
WantedBy=default.target
```

```bash
systemctl --user daemon-reload
systemctl --user enable --now grumblegrove
sudo loginctl enable-linger "$USER"      # run without anyone logged in
journalctl --user -u grumblegrove -f     # what it's saying
```

To update, on the server as well as every other computer: `git pull`, `make`,
then `systemctl --user restart grumblegrove`.
