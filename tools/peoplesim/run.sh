#!/bin/sh
# Builds and runs the people's life outside the engine (tools/peoplesim/peoplesim.cpp). Run from the repo root.
#   tools/peoplesim/run.sh test                  behaviour checks (a small made-up town, then the real map if built)
#   tools/peoplesim/run.sh town                  the town (town_places.json, townsfolk.json: docs/town_life.md): a day and a night
#   tools/peoplesim/run.sh weather               weather and night indoors: the town dry, in the rain, in the heat (docs/indoor_weather.md)
#   tools/peoplesim/run.sh week                  the town over a simulated week: invariants (docs/town_life.md, Tests)
#   tools/peoplesim/run.sh guests                the sanatorium's guests over three weeks: the Saturday trains, rooms, chairs
#   tools/peoplesim/run.sh winter                winter play on the town (also part of test): the rink, the ice hole, the banya
#   tools/peoplesim/run.sh herobench             the hero on a public bench: his seat held for the life, a friend beside him (also part of test)
#   tools/peoplesim/run.sh heroseats             the hero on any other seat (a diner booth, a friend's sofa...): held the same way (also part of test)
#   tools/peoplesim/run.sh days [n] [off]        the town over n days (7): diaries, how alike the days are, colds, plans, errands (town_days.h; off: as before)
#   tools/peoplesim/run.sh pursuits [n] [off]    the town over n days (7): things carried, errands for them, the circles, onlookers (town_pursuits.h)
#                                                and what keeps out of whose way (14 days: books back, nobody stuck; ~5 min)
#   tools/peoplesim/run.sh pursuits_rules        the pursuits' rules one at a time: a thing's most, the same things for the same day,
#                                                no bread to be had, the crumbs tame nobody for the player (pursuits_rules.h; ~1 min)
#   tools/peoplesim/run.sh circles [n]           the hero at the circles' meetings: the rules alone, then the town over n days (14) (circle_guest.h, docs/circles.md)
#                                                and the circles' own meetings: each gathers 3+ at once (the choir 5+, on its stage chairs),
#                                                nobody on an off day, FWorld::MeetNow 4 in the model's window (~5 min; the rules alone: tools/circlesim)
#   tools/peoplesim/run.sh bookclub              the library's book club on Thursday evenings (book_club_people.h)
#   tools/peoplesim/run.sh cruise                the motor ship's people over a voyage: watches, meals, berths, the twins (cruise_people.h)
#   tools/peoplesim/run.sh street                the street's everyday life: the barrel and the cart, the dawn, the yards, the seasons (street_people.h)
#   tools/peoplesim/run.sh dances                the dances at the Vaults on Friday and Saturday evenings (dance_people.h)
#   tools/peoplesim/run.sh promenade             the summer evenings: dances on the square, the Sunday band, the evening walk (promenade_people.h)
#   tools/peoplesim/run.sh wfair                 the weekend fair on the promenade: the crew, the lane, the queues, the rides (wfair_people.h)
#   tools/peoplesim/run.sh festcrowd             a holiday's crowd: the Big Sun's zenith and City Day's concert, played and jumped to (fest_people.h)
#   tools/peoplesim/run.sh wfair_edges           the fair's Sunday closing, a Saturday shower, a Monday; the riders against the rides' goes (wfair_people.h)
#   tools/peoplesim/run.sh groups [minutes]     the promenade and the weekend fair: how natural the people standing together look (spacing_people.h)
#   tools/peoplesim/run.sh sailing               the sailing school's members over a May and a July week (sailing_people.h, docs/yacht_school.md)
#   tools/peoplesim/run.sh bench [weekday hour seconds hz]  ms per step as the game steps it (Wednesday noon, 60 s at 60 Hz) and a checksum (bench_people.h)
#   tools/peoplesim/run.sh day [start_hour hours] -> Saved/PeopleSim/day.csv + acts.txt
#   tools/peoplesim/run.sh trace <key> [start_hour hours [weekday]]   (LYUD_TRACE_SCORES=1: every choice's scores too)
#   tools/peoplesim/run.sh alive [quick]         does the town look alive to somebody who stops and watches: the same minute,
#                                                the same thing again, standing for nothing, the rain (alive_people.h; ~2 min)
#   tools/peoplesim/run.sh summary [start_hour hours [weekday]]   a day of the Academgorodok's residents, one line each
#   tools/peoplesim/run.sh watch [weekday from hours]  what one sees standing about on Sun Square, the promenade, the streets,
#                                                the stations over a day: what they do, standing for nothing, all at one thing (watch_people.h)
#   tools/peoplesim/run.sh soak [part]          a long soak of the bodies: a week of each season, the festivals' days, a storm, by parts of
#                                                a few minutes (winter1..autumn2, storm, fest1..4): people in each other, in furniture, two in
#                                                one seat, the crowds let out (soak_people.h; soak_table.py: a table of the parts)
#   tools/peoplesim/run.sh unique [days]         one person, one place: everybody over a week (7) from the game's start, every 5 s:
#                                                one slot each, company links both ways, nobody leading and following (unique_people.h; ~9 min)
#   tools/peoplesim/run.sh soakflow [part]      a long soak of the town's flow, a week a season (parts winter_a .. autumn_b, all;
#                                                each ~5 min): stuck, in circles, empty places, nobody home at 04:00 (soakflow_people.h)
# The sea railway's timetable (Content/Railway/railway_built.json, python3 tools/railway.py) drives the train rides.
# The walk grid (Content/AnimalsData/animal_world.bin) is stored in LFS: a checkout without LFS has only its pointer
# file, and then the grid is built once into Saved/PeopleSim/animals (python3 tools/animal_map.py, ~20 s).
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$ROOT/unreal/Lyudmilovsk/Source/Lyudmilovsk/Private"
mkdir -p "$ROOT/Saved/PeopleSim"
GRID="$ROOT/unreal/Lyudmilovsk/Content/AnimalsData/animal_world.bin"
if [ -z "$LYUD_ANIMALS_DIR" ] && [ "$(head -c 7 "$GRID" 2>/dev/null | tr -d '\0')" = "version" ]; then
	LYUD_ANIMALS_DIR="$ROOT/Saved/PeopleSim/animals"
	if [ ! -s "$LYUD_ANIMALS_DIR/animal_world.bin" ]; then
		echo "(animal_world.bin is only a pointer: building the walk grid into Saved/PeopleSim/animals)"
		python3 "$ROOT/tools/animal_map.py" --out "$LYUD_ANIMALS_DIR" > /dev/null
	fi
	export LYUD_ANIMALS_DIR
fi
clang++ -std=c++17 -O2 $EXTRA_CXXFLAGS -Wall -Wno-unused-function -o "$ROOT/Saved/PeopleSim/peoplesim" "$ROOT/tools/peoplesim/peoplesim.cpp" "$SRC/People/PeopleSim.cpp" "$SRC/People/PeopleDays.cpp" "$SRC/People/PeopleShift.cpp" "$SRC/People/PeopleBrowse.cpp" "$SRC/People/PeoplePursuits.cpp" "$SRC/People/PeopleManners.cpp" "$SRC/Animals/AnimalSim.cpp" "$SRC/Animals/AnimalFriendSim.cpp" "$SRC/Animals/AnimalPetsSim.cpp" "$SRC/Railway/RailRun.cpp" "$SRC/Weather/WindModel.cpp" "$SRC/Weather/WeatherModel.cpp" "$SRC/Weather/RainModel.cpp" "$SRC/Festival/FestivalCalendar.cpp" -I"$SRC/Weather" -I"$SRC"
cd "$ROOT"
if [ "$1" = "week" ]; then
	# the generated data first (check_town_data.py), then the week; both run, either failing fails
	set +e
	python3 "$ROOT/tools/peoplesim/check_town_data.py"
	DATA=$?
	"$ROOT/Saved/PeopleSim/peoplesim" "$@"
	SIM=$?
	[ $DATA -eq 0 ] && [ $SIM -eq 0 ]
	exit $?
fi
exec "$ROOT/Saved/PeopleSim/peoplesim" "$@"
