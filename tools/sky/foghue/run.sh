#!/bin/sh
# The haze's dawn and dusk hue (Private/Weather/FogHue.h) with the sunset model, outside the engine. Run from anywhere.
#   tools/sky/foghue/run.sh [<out.ppm>]   checks (exit 1 on failure) and a picture of every kind of sunset
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$HERE/../../.."
SRC="$ROOT/unreal/Lyudmilovsk/Source/Lyudmilovsk/Private"
mkdir -p "$ROOT/Saved/FogHue"
clang++ -std=c++17 -O2 -Wall -Wshadow -I "$SRC" -o "$ROOT/Saved/FogHue/foghue" "$HERE/foghue.cpp" "$SRC/Sky/SunsetModel.cpp"
cd "$ROOT" && exec "$ROOT/Saved/FogHue/foghue" "$@"
