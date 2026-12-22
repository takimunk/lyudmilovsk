#!/bin/sh
# Builds and runs the station halls' walkers outside the engine (tools/hallwalk/hallwalk.cpp on
# Private/Transport/HallWalk.cpp; docs/audits/people-spacing/station_hall.md). Run from anywhere.
#   tools/hallwalk/run.sh [test] [trials]   each hall's floor, then its life at 60 Hz: no walker within 40 cm of anybody,
#                                           none in the stairwell, none stuck, no allocation per frame (default 6 trials)
#   tools/hallwalk/run.sh layout            the halls' floors only: furniture, places reachable, platform spots
#   tools/hallwalk/run.sh bench [trials]    the cost per walker-step and per route
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$ROOT/unreal/Lyudmilovsk/Source/Lyudmilovsk/Private"
mkdir -p "$ROOT/Saved/HallWalk"
clang++ -std=c++17 -O2 $EXTRA_CXXFLAGS -Wall -Wextra -Wshadow -Woverloaded-virtual -Werror -Wno-unused-function -o "$ROOT/Saved/HallWalk/hallwalk" \
	"$ROOT/tools/hallwalk/hallwalk.cpp" "$SRC/Transport/HallWalk.cpp" -I"$SRC"
exec "$ROOT/Saved/HallWalk/hallwalk" --root "$ROOT" "$@"
