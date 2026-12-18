#!/bin/sh
# Builds and runs the wolf pack outside the engine (tools/wolfsim/wolfsim.cpp + Private/Animals/WolfPack.cpp).
#   tools/wolfsim/run.sh test        the checks (exit 1 on a failure)
#   tools/wolfsim/run.sh night       a night's log, a line every 10 s: phase, howling, where the pack is
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$ROOT/unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Animals"
mkdir -p "$ROOT/Saved/WolfSim"
python3 "$ROOT/tools/wolfsim/flatten.py" "$ROOT/unreal/Lyudmilovsk/Content/AnimalsData/wolves.json" "$ROOT/Saved/WolfSim/wolves.txt"
${CXX:-clang++} -std=c++17 -O2 $EXTRA_CXXFLAGS -Wall -Wextra -Wshadow -Wno-unused-parameter -o "$ROOT/Saved/WolfSim/wolfsim" "$ROOT/tools/wolfsim/wolfsim.cpp" "$SRC/WolfPack.cpp"
cd "$ROOT" && exec "$ROOT/Saved/WolfSim/wolfsim" "$ROOT/Saved/WolfSim/wolves.txt" "$@"
