#!/usr/bin/env bash
# Builds the port from your own copy of the game, on Linux. On Windows start build.cmd, which runs this inside WSL.
#
#   bash build.sh <game folder>              everything; steps that are done already are left out
#   bash build.sh <game folder> <steps>      only these, made again: tools code shaders nro package
#   bash build.sh nogame tools               what needs no game: does this PC have everything?
#
# The result is sdcard/: copy the folder in it to the SD card.
#
# The tree is put together in work/: watchdogs-nx v1.0.1 from its author's repository, with the files of port/ laid over it and
# the changes of patches/ applied. BASE=<folder or URL> takes the base from somewhere else; the commit must be the same.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
GAME="${1:?the folder with your game}"; shift
[ "$GAME" != nogame ] && GAME="$(realpath "$GAME")"
BASE="${BASE:-https://github.com/BanhMi93P/watchdogs-nx.git}"
TAG=v1.0.1 COMMIT=f7cb94aeb66fee324e510a4930a56164d589608f
WORK="$HERE/work"
for t in git sha1sum sed; do command -v $t > /dev/null || { echo "not installed: $t"; exit 1; }; done

if [ ! -d "$WORK/.git" ]; then
  echo "downloading the base ($BASE $TAG)"
  rm -rf "$WORK.new"
  git -c core.autocrlf=false -c advice.detachedHead=false clone -q --depth 1 --branch "$TAG" "$BASE" "$WORK.new"
  git -C "$WORK.new" config core.autocrlf false
  git -C "$WORK.new" config core.fileMode false
  mv "$WORK.new" "$WORK"
fi
[ "$(git -C "$WORK" rev-parse HEAD)" = "$COMMIT" ] || { echo "work/ is not watchdogs-nx $TAG ($COMMIT)"; exit 1; }

STAMP="$(cd "$HERE" && find port patches -type f -print0 | LC_ALL=C sort -z | xargs -0 sha1sum | sha1sum | cut -c1-40)"
if [ "$(cat "$WORK/.git/port" 2> /dev/null)" != "$STAMP" ]; then
  echo "adding the port"
  rm -f "$WORK/.git/port"
  git -C "$WORK" checkout -q -f .
  sed -i 's/\r$//' "$WORK/sdk/src/system/xthread.cpp"  # the one file of the patches with Windows line ends
  for p in app sdk xenosrecomp; do git -C "$WORK" apply --whitespace=nowarn "$HERE/patches/$p.patch"; done
  cp -r "$HERE/port/." "$WORK/"
  echo "$STAMP" > "$WORK/.git/port"
fi

bash "$WORK/tools/build_linux.sh" "$GAME" "$@"
if [ -d "$WORK/out/sdcard" ]; then
  rm -rf "$HERE/sdcard"
  cp -r "$WORK/out/sdcard" "$HERE/sdcard"
fi
