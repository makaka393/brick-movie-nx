#!/usr/bin/env bash
# The start-up card (app/splash/src/splash.html) as the pictures the NRO embeds: 1280x720 for the console's own screen,
# 1920x1080 for the dock, in English and Russian.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
T=$(mktemp -d)
for lang in en ru; do
  for s in "720 1" "1080 1.5"; do
    set -- $s
    chromium --headless=new --disable-gpu --hide-scrollbars --allow-file-access-from-files --user-data-dir="$T/p" \
      --window-size=1280,720 --force-device-scale-factor=$2 --virtual-time-budget=4000 \
      --screenshot="$T/$lang$1.png" "file://$PWD/src/splash.html?lang=$lang" > /dev/null 2>&1
    magick "$T/$lang$1.png" -strip -sampling-factor 4:4:4 -quality 90 "marea_${lang}_$1.jpg"
  done
done
rm -rf "$T"
ls -la marea_*.jpg
