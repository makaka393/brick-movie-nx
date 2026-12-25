#!/usr/bin/env bash
# The Linux half of build.ps1, which starts it as root in the Linux it made. PORT_GAME is the folder with the game.
# The build runs on a copy in that Linux: on the Windows disk it would take many times as long.
set -euo pipefail
REPO="$PWD"
COPY=/root/lego-movie-nx
if [ "$PORT_GAME" != nogame ] && [ ! -d "$PORT_GAME" ]; then
  echo "WSL does not see the game's folder. Copy it to drive C: and drop it on build.cmd from there."
  exit 1
fi
bash setup-arch.sh
mkdir -p "$COPY"
for f in build.sh patches port; do
  rm -rf "${COPY:?}/$f"
  cp -r "$REPO/$f" "$COPY/$f"
done
bash "$COPY/build.sh" "$PORT_GAME" "$@"
if [ -d "$COPY/sdcard" ]; then
  rm -rf "$REPO/sdcard"
  cp -r "$COPY/sdcard" "$REPO/sdcard"
fi
