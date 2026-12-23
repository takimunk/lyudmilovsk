#!/bin/sh
# Headless check of the seabed's incremental commit (see sim.cpp). Copies ULyudSeabedComponent's tile layout and commit
# functions out of LyudSeabed.cpp as they are (extract.py), builds them against mock.h and swims.
#   tools/seabedsim/run.sh [crossings]
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$HERE/../../unreal/Lyudmilovsk/Source/Lyudmilovsk"
OUT="${TMPDIR:-/tmp}/seabedsim"
mkdir -p "$OUT"
python3 "$HERE/extract.py" "$SRC/Private/Sea/LyudSeabed.cpp" "$SRC/Public/Sea/LyudSeabed.h" "$OUT"
CXX="${CXX:-clang++}"
command -v "$CXX" >/dev/null || CXX=g++
"$CXX" -std=c++17 -O2 -Wall -Wextra -Wshadow -Werror -Wno-unused-function -Wno-unused-parameter -I"$HERE" -I"$OUT" "$HERE/sim.cpp" -o "$OUT/seabedsim"
"$OUT/seabedsim" "$@"
