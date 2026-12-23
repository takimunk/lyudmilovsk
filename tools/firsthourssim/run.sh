#!/bin/sh
# The first hours' hand beats outside the engine (docs/audits/first_hours_a_1222.md): the door's lever, latch and pull
# (Private/Doors/DoorFeelModel.h), a table meal's sounds against the hand (Private/Food/BiteBeatsModel.h) and sitting
# down (Private/SitFeelModel.h); the bike set down and got on, the cabin door's sound and the book's page (Private/RideFeelModel.h,
# docs/audits/first_hours_d_1222.md). Run from anywhere.
#   tools/firsthourssim/run.sh          the checks
#   tools/firsthourssim/run.sh trace    the beats frame by frame, as tables
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$HERE/../.."
WERROR="-Werror"
if [ "$1" = "--no-werror" ]; then WERROR=""; shift; fi
mkdir -p "$ROOT/Saved/FirstHours"
clang++ -std=c++17 -O2 -Wall -Wextra -Wshadow -Wunused-variable $WERROR $EXTRA_CXXFLAGS \
  -o "$ROOT/Saved/FirstHours/firsthourssim" "$HERE/firsthourssim.cpp"
exec "$ROOT/Saved/FirstHours/firsthourssim" "$@"
