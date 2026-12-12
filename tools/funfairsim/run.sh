#!/bin/sh
# The fair's rides outside the engine (Private/City/FunfairModel.h, docs/weekend_fair.md). Run from anywhere.
#   tools/funfairsim/run.sh   -> the cycles, the turning rides' rest, the chain swing's fly-out, the swing boats and the hero's
#                                pumping; then the generated data as tools/town/weekend_fair.py makes it
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$ROOT/unreal/Lyudmilovsk/Source/Lyudmilovsk/Private"
mkdir -p "$ROOT/Saved/Funfair"
clang++ -std=c++17 -O2 $EXTRA_CXXFLAGS -Wall -Wextra -Wshadow -I"$SRC/City" -o "$ROOT/Saved/Funfair/funfairtest" "$ROOT/tools/funfairsim/funfairtest.cpp"
"$ROOT/Saved/Funfair/funfairtest"
python3 "$ROOT/tools/town/weekend_fair.py" --check && echo "weekend_fair.py: up to date"
python3 "$ROOT/tools/town/wfair_check.py" --check
