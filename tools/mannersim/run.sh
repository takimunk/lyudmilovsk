#!/bin/sh
# Builds and runs the townsfolk's characters and manners outside the engine (tools/mannersim/mannersim.cpp,
# docs/town_manners.md). From the repo root.
#   tools/mannersim/run.sh            checks: manners.json reads clean, the personas' spread, a day of the town in four
#                                     weathers (mild, a shower, frost, a warm day) and at the sea festival (a Friday), what people notice, the cost
#   tools/mannersim/run.sh day        the mild day hour by hour: how many do what
#   tools/mannersim/run.sh who [key]  personas: everybody's (a summary) or one person's
#   tools/mannersim/run.sh friends    the friends among the residents (docs/friends.md)
#   tools/mannersim/run.sh alive      what somebody who stops and watches sees: the same manner twice running, a view starting
#                                     one gesture in one second, the rain, the low sun, greetings, the player near (a weekday, a Saturday; ~3 min)
#   tools/mannersim/run.sh fair       the weekend fair's crew at work: Friday's set-up and a Saturday (docs/weekend_fair.md)
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$ROOT/unreal/Lyudmilovsk/Source/Lyudmilovsk/Private"
mkdir -p "$ROOT/Saved/MannerSim"
clang++ -std=c++17 -O2 -Wall -Wshadow -Wunreachable-code-loop-increment -Wno-unused-function -o "$ROOT/Saved/MannerSim/mannersim" \
	"$ROOT/tools/mannersim/mannersim.cpp" "$SRC/People/PeopleManners.cpp" "$SRC/People/Friends.cpp" "$SRC/People/PeopleSim.cpp" "$SRC/People/PeopleDays.cpp" "$SRC/People/PeopleShift.cpp" "$SRC/People/PeopleBrowse.cpp" "$SRC/People/PeoplePursuits.cpp" "$SRC/Animals/AnimalSim.cpp" "$SRC/Animals/AnimalFriendSim.cpp" "$SRC/Animals/AnimalPetsSim.cpp" "$SRC/Railway/RailRun.cpp"
cd "$ROOT" && exec "$ROOT/Saved/MannerSim/mannersim" "$@"
