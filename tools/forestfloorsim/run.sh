#!/bin/sh
# Headless check of the forest floor's incremental commit (see sim.cpp). Copies AForestFloor's commit functions out of
# ForestFloor.cpp as they are, builds them against mock.h and walks.   tools/forestfloorsim/run.sh [metres]
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$HERE/../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Plants/ForestFloor.cpp"
OUT="${TMPDIR:-/tmp}/forestfloorsim"
mkdir -p "$OUT"
: > "$OUT/commit_extract.inc"
for F in CommitKind CommitKindFull CommitKindIncremental CommitFallingIncremental ReleaseCellKind; do
    awk -v name="AForestFloor::$F(" 'index($0, name) == 1 || (index($0, " " name) && $0 !~ /^[ \t]/) { on = 1 } on { print } on && /^}/ { on = 0; print "" }' "$SRC" >> "$OUT/commit_extract.inc"
done
grep -c "^[a-z].* AForestFloor::" "$OUT/commit_extract.inc" | grep -q '^5$' || { echo "could not find the 5 commit functions in ForestFloor.cpp"; exit 1; }
CXX="${CXX:-clang++}"
command -v "$CXX" >/dev/null || CXX=g++
"$CXX" -std=c++17 -O2 -Wall -Wshadow -Werror -Wno-unused-function -I"$HERE" -I"$OUT" "$HERE/sim.cpp" -o "$OUT/forestfloorsim"
"$OUT/forestfloorsim" "$@"
