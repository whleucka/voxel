#!/usr/bin/env bash
# Builds Grumblegrove and adds it to the app launcher. Run it again after
# moving the folder; to remove it, delete the .desktop file it names.
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
entry="$apps/grumblegrove.desktop"

make -C "$root" -j"$(nproc)"

mkdir -p "$apps"
# The game finds res/, saves/ and its settings from the folder it starts in,
# so Path is what keeps your worlds the same as when run from a terminal.
cat >"$entry" <<DESKTOP
[Desktop Entry]
Type=Application
Name=Grumblegrove
Comment=A family voxel survival game
Exec="$root/bin/app"
Path=$root
Icon=$root/assets/icon.png
Terminal=false
Categories=Game;
DESKTOP

command -v update-desktop-database >/dev/null && update-desktop-database "$apps" || true
echo "Installed $entry"
