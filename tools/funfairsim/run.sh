#!/bin/sh
# The fair's rides outside the engine (Private/City/FunfairModel.h, docs/weekend_fair.md). Run from anywhere.
#   tools/funfairsim/run.sh            -> everything below but nothing slow: model, clock, calendar, data, then weekend_fair.py --check
#   tools/funfairsim/run.sh model      -> the cycles, the turning rides' rest, the chain swing's fly-out, the swing boats and the
#                                         hero's pumping
#   tools/funfairsim/run.sh clock      -> funfair.json's four rides over whole cycles at three clocks: no NaN, no jump across the
#                                         cycle's wrap, every seat back on its spot at each stand (clockchecks.h)
#   tools/funfairsim/run.sh calendar   -> StreetLifeModel.h's fair conditions every five minutes of 2026-2028 (clockchecks.h)
#   tools/funfairsim/run.sh data       -> the fair's data against itself and the code (check_fair_data.py)
# The people's side: tools/peoplesim/run.sh wfair, wfair_edges.
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$ROOT/unreal/Lyudmilovsk/Source/Lyudmilovsk/Private"
MODE="${1:-all}"
build() {
	mkdir -p "$ROOT/Saved/Funfair"
	clang++ -std=c++17 -O2 $EXTRA_CXXFLAGS -Wall -Wextra -Wshadow -I"$SRC/City" -o "$ROOT/Saved/Funfair/funfairtest" "$ROOT/tools/funfairsim/funfairtest.cpp"
}
rides() {
	# one line a ride: id kind run stand offset turns ramp arm chain top lift hang swing seats boats
	python3 - "$ROOT/unreal/Lyudmilovsk/Content/City/funfair.json" <<'PY'
import json, sys
for r in json.load(open(sys.argv[1], encoding="utf-8"))["rides"]:
    seats = len(r["seats"]) if isinstance(r.get("seats"), list) else r.get("seats", r.get("gondolas", 1))
    print(r["id"], r["kind"], *r["cycle"], r.get("turns", 1), r.get("ramp", 1), r.get("arm", 0), r.get("chain", 0), r.get("top", 0),
          r.get("lift", 0), r.get("hang", 0), r.get("swing", 0), seats, r.get("boats", 0))
PY
}
case "$MODE" in
model|calendar) build; "$ROOT/Saved/Funfair/funfairtest" "$MODE" ;;
clock) build; rides | "$ROOT/Saved/Funfair/funfairtest" clock ;;
data) python3 "$ROOT/tools/funfairsim/check_fair_data.py" ;;
all)
	build
	set +e
	"$ROOT/Saved/Funfair/funfairtest" model; A=$?
	rides | "$ROOT/Saved/Funfair/funfairtest" clock; B=$?
	"$ROOT/Saved/Funfair/funfairtest" calendar; C=$?
	python3 "$ROOT/tools/funfairsim/check_fair_data.py"; D=$?
	python3 "$ROOT/tools/town/weekend_fair.py" --check && echo "weekend_fair.py: up to date"; E=$?
	python3 "$ROOT/tools/town/wfair_check.py" --check; F=$?
	[ $A -eq 0 ] && [ $B -eq 0 ] && [ $C -eq 0 ] && [ $D -eq 0 ] && [ $E -eq 0 ] && [ $F -eq 0 ]
	exit $? ;;
*) echo "unknown mode $MODE (model, clock, calendar, data)"; exit 2 ;;
esac
