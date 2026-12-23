#!/bin/sh
# Builds and runs the sound and weather models outside the engine (tools/audiosim). Run from the repo root.
#   tools/audiosim/run.sh weather            the weather's climate per month and the days round the scene's start
#   tools/audiosim/run.sh render <voice> ... renders a procedural voice to Saved/AudioSim/<name>.wav (see audiosim.cpp)
#   tools/audiosim/run.sh fountain           renders the fountain (FountainDSP) to Saved/AudioSim/fountain.wav and checks it
#   tools/audiosim/run.sh test               checks the voices (levels, loops, no clicks or NaNs) and the day's rules
#   tools/audiosim/run.sh day [place [day]]  whole days at five places in every weather -> tables, Saved/AudioSim/day.csv
#   tools/audiosim/run.sh walk               the surf from the club's cliff top down to the waterline
#   tools/audiosim/run.sh places             the indoor places: the bed inside each in every weather, steps, layers
#   tools/audiosim/run.sh outdoor [place]     round 4: the outdoor places at 9, 13, 20 and 0:30 h through six kinds of day
#   tools/audiosim/run.sh north              the North: the steaming cone's far grumble by place, the valley's vents in step or not
#   tools/audiosim/run.sh map [--rev REV]    every room on the map by ear (map_ear.py): silent, one loop alone, alike, in step
set -e
if [ "$1" = "map" ]; then
	shift
	exec python3 "$(dirname "$0")/map_ear.py" "$@"
fi
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$ROOT/unreal/Lyudmilovsk/Source/Lyudmilovsk/Private"
mkdir -p "$ROOT/Saved/AudioSim"
clang++ -std=c++17 -O2 $EXTRA_CXXFLAGS -Wall -Wno-unused-function -o "$ROOT/Saved/AudioSim/audiosim" "$ROOT/tools/audiosim/audiosim.cpp" "$ROOT/tools/audiosim/weather.cpp" "$ROOT/tools/audiosim/day.cpp" "$ROOT/tools/audiosim/places.cpp" \
	"$SRC/Weather/RainModel.cpp" "$SRC/Weather/WindModel.cpp" "$SRC/Weather/WeatherModel.cpp" "$SRC/Audio/AmbienceDSP.cpp" "$SRC/Audio/AmbienceWeather.cpp" "$SRC/Audio/FountainDSP.cpp"
cd "$ROOT" && exec "$ROOT/Saved/AudioSim/audiosim" "$@"
