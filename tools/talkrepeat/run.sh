#!/bin/sh
# What a player hears from the townsfolk over a week (tools/talkrepeat/talkrepeat.cpp): lines a day, how soon a line
# comes back, the generic share, lines by temper and job, condition values never heard. From the repo root.
#   tools/talkrepeat/run.sh [month] [lang]      month 1..12 (10), lang of the printed samples (en); TALK_QUIET=1: no samples;
#                                              TALK_LOG=file: every line heard (minute, set, key, speaker, kind)
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$ROOT/unreal/Lyudmilovsk/Source/Lyudmilovsk/Private"
GRID="$ROOT/unreal/Lyudmilovsk/Content/AnimalsData/animal_world.bin"
# (the walk grid is an LFS pointer in some checkouts: build one from the map, as tools/yardsim does)
if [ -z "$LYUD_ANIMALS_DIR" ] && [ "$(head -c 7 "$GRID" 2>/dev/null)" = "version" ]; then
	LYUD_ANIMALS_DIR="$ROOT/Saved/PeopleSim/animals"
	if [ ! -s "$LYUD_ANIMALS_DIR/animal_world.bin" ]; then
		mkdir -p "$LYUD_ANIMALS_DIR"
		python3 "$ROOT/tools/animal_map.py" --out "$LYUD_ANIMALS_DIR" > /dev/null
	fi
	export LYUD_ANIMALS_DIR
fi
mkdir -p "$ROOT/Saved/TalkRepeat"
clang++ -std=c++17 -O2 -Wall -Wshadow -Wno-unused-function -o "$ROOT/Saved/TalkRepeat/talkrepeat" \
	"$ROOT/tools/talkrepeat/talkrepeat.cpp" "$SRC/People/TownBarks.cpp" "$SRC/People/PeopleManners.cpp" "$SRC/People/Friends.cpp" "$SRC/People/PeopleSim.cpp" "$SRC/People/PeopleDays.cpp" "$SRC/People/PeopleShift.cpp" "$SRC/People/PeopleBrowse.cpp" "$SRC/People/PeoplePursuits.cpp" "$SRC/Animals/AnimalSim.cpp" "$SRC/Animals/AnimalFriendSim.cpp" "$SRC/Animals/AnimalPetsSim.cpp" "$SRC/Railway/RailRun.cpp"
cd "$ROOT" && exec "$ROOT/Saved/TalkRepeat/talkrepeat" "$@"
