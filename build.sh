#!/bin/sh
# Linux build: ./build.sh, then out/build/linux-release/MXUnleashed
# Needs clang, lld or binutils, cmake, ninja, git, and the development packages SDL builds against (on Ubuntu:
# libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev libxtst-dev libxkbcommon-dev
# libwayland-dev wayland-protocols libdecor-0-dev libpulse-dev libasound2-dev libpipewire-0.3-dev libudev-dev
# libdbus-1-dev libdrm-dev libgbm-dev libegl-dev).
set -e
cd "$(dirname "$0")"
if [ ! -f assets/default.xbe ]; then
    echo "Put the full game files in the assets folder first: it needs default.xbe with the game's folders beside it."
    exit 1
fi
for tool in clang++ cmake ninja git; do
    command -v "$tool" >/dev/null || { echo "Missing: $tool. Install it, then run this again."; exit 1; }
done
OUT=out/build/linux-release
[ -f "$OUT/build.ninja" ] || cmake --preset linux-release
cmake --build "$OUT" "$@"
[ -e "$OUT/assets" ] || ln -s "$(pwd)/assets" "$OUT/assets"
echo "Built: $OUT/MXUnleashed"
