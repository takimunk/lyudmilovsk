#!/bin/sh
# The longer activities a player returns to, played start to finish outside the engine (docs/audits/long_activities_f_1222.md):
# fishing (Private/Fishing/FishingModel + FishFeelModel.h) and the film camera (Private/Photo/PhotoModel, PhotoContestModel +
# PhotoFeelModel.h): every beat against what the game plays, every sound the code names against the soundscape's pools,
# the imported sounds and the stand-ins, every catchable fish against the meshes it can show. Run from anywhere.
#   tools/longsim/run.sh          the checks
#   tools/longsim/run.sh trace    the beats as tables
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
SRC="$ROOT/unreal/Lyudmilovsk/Source/Lyudmilovsk/Private"
OUT="$ROOT/Saved/LongSim"
WERROR="-Werror"
if [ "$1" = "--no-werror" ]; then WERROR=""; shift; fi
mkdir -p "$OUT"
CXX="${CXX:-clang++}"
"$CXX" -std=c++17 -O2 -Wall -Wextra -Wshadow -Wunused-variable -Wno-unused-parameter $WERROR $EXTRA_CXXFLAGS -I"$SRC/Fishing" -I"$SRC/Sea" \
  -o "$OUT/longsim" "$HERE/longsim.cpp" "$SRC/Fishing/FishingModel.cpp" "$SRC/Sea/FishModel.cpp" "$SRC/Sea/SeaCurrent.cpp" \
  "$SRC/Photo/PhotoModel.cpp" "$SRC/Photo/PhotoContestModel.cpp" "$SRC/Festival/FestivalCalendar.cpp"
LONGSIM_ROOT="$ROOT" exec "$OUT/longsim" "$@"
