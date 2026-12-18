#!/bin/sh
# Builds and runs the animal life outside the engine (tools/animalsim/animalsim.cpp). Run from the repo root.
#   tools/animalsim/run.sh day [start_hour hours]   -> Saved/AnimalSim/day.csv, then python3 tools/animalsim/render_animals.py
#   tools/animalsim/run.sh bench [hour seconds hz]   ms per step as the game steps it (60 s at 60 Hz, midday) and a checksum
#   tools/animalsim/run.sh test            (ANIM_ONLY=friends: only the friendship tests)
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$ROOT/unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Animals"
mkdir -p "$ROOT/Saved/AnimalSim"
clang++ -std=c++17 -O2 $EXTRA_CXXFLAGS -Wall -Wno-unused-function -o "$ROOT/Saved/AnimalSim/animalsim" "$ROOT/tools/animalsim/animalsim.cpp" "$SRC/AnimalSim.cpp" "$SRC/AnimalFriendSim.cpp" "$SRC/AnimalPetsSim.cpp"
cd "$ROOT" && exec "$ROOT/Saved/AnimalSim/animalsim" "$@"
