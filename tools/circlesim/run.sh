#!/bin/sh
# Builds and runs the hero at the circles' meetings outside the engine (tools/circlesim/circlesim.cpp on
# Private/People/CircleGuestModel.h, Friends.cpp and City/CityThingsModel.h; docs/circles.md). Run from anywhere.
#   tools/circlesim/run.sh [all]    the rules and the data (default; a few seconds)
#   tools/circlesim/run.sh rules    the rules alone: levels, leaving early, missed meetings, reminders, invitations, the sets
#                                   of rounds, things brought and given back (a pocket standing in for the inventory), saving
#   tools/circlesim/run.sh data     the data: days and hours against circles.json, the activities and the board's notices,
#                                   the words in ru/en/ja, the items, the bond (friends.json), the collection «Кружки города»
# The town itself (do the circles gather, the choir on its chairs): tools/peoplesim/run.sh circles.
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$ROOT/unreal/Lyudmilovsk/Source/Lyudmilovsk/Private"
mkdir -p "$ROOT/Saved/CircleSim"
clang++ -std=c++17 -O1 $EXTRA_CXXFLAGS -Wall -Wshadow -Wunreachable-code-loop-increment -Wno-unused-function -include algorithm -I"$SRC" \
	-o "$ROOT/Saved/CircleSim/circlesim" "$ROOT/tools/circlesim/circlesim.cpp" "$SRC/People/Friends.cpp"
cd "$ROOT" && exec "$ROOT/Saved/CircleSim/circlesim" "$@"
