#!/bin/sh
# Offscreen check shots of the features merged without a Mac look (shoot_debts.py) in Lvl_Scene01: never opens a window.
#   unreal/scripts/shoot_debts.sh                            -> shots_out/debt_<scene>_<n>.png (OUT=<dir> for another)
#   SCENES=kites,garden unreal/scripts/shoot_debts.sh
#   SCENES=winter WINTER=1 unreal/scripts/shoot_debts.sh     the winter scene, with test_winter.sh's deep snow and ice
#   SCENES=bench_kites,bench_rink,bench_instr EXCL=1 TAG=bench unreal/scripts/shoot_debts.sh   frame times alone (exclusive)
#   UE_QUEUE=<path to a wait_ue_queue.sh> (default tools/wait_ue_queue.sh)
UE="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PROJ="$ROOT/unreal/Lyudmilovsk/Lyudmilovsk.uproject"
TAG="${TAG:-debts}"
LOG="$ROOT/unreal/Lyudmilovsk/Saved/Logs/shoot_$TAG.log"
SHOTS="$ROOT/unreal/Lyudmilovsk/Saved/Screenshots/MacEditor"
OUT="${OUT:-$ROOT/shots_out}"
CV="lyud.MainMenuOnStart=0"
[ -n "$WINTER" ] && CV="$CV,lyud.Winter.Snow=35,lyud.Winter.Drift=1,lyud.Winter.DriftFrom=250,lyud.Winter.Snowfall=0,lyud.Winter.Age=1,lyud.Winter.Canopy=0.8,lyud.Winter.Ice=1,lyud.Winter.IceCm=25,lyud.Weather.Rain=0,lyud.Weather.Cloud=0.35,lyud.Weather.Temp=-6"
mkdir -p "$(dirname "$LOG")" "$OUT"
rm -f "$SHOTS"/debt_*.png
if [ -n "$EXCL" ]; then sh "${UE_QUEUE:-$ROOT/tools/wait_ue_queue.sh}" 7200 --exclusive; EXTRA="$EXTRA -ueexclusive"; else sh "${UE_QUEUE:-$ROOT/tools/wait_ue_queue.sh}" 7200; fi
SCENES="$SCENES" nice -n 19 taskpolicy -b "$UE/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PROJ" /Game/Scene01/Lvl_Scene01 \
    -game -RenderOffscreen -windowed -ResX=1600 -ResY=900 -unattended -nosplash -nosound \
    -dpcvars=$CV${DPCVARS:+,$DPCVARS} $EXTRA \
    -abslog="$LOG" "-ExecCmds=py $ROOT/unreal/scripts/shoot_debts.py" > "$LOG.stdout" 2>&1 &
PID=$!
echo "$PID" > "$LOG.pid"
( sleep "${TIMEOUT:-1800}"; kill "$PID" 2>/dev/null ) &
DOG=$!
wait "$PID"
kill "$DOG" 2>/dev/null
for F in "$SHOTS"/debt_*.png; do [ -e "$F" ] && mv "$F" "$OUT/"; done
grep -h "DEBTSHOT\|KITE \|GARDEN\|Rounds\|CINEMA\|HOME\|WINTERPLAY" "$LOG" | grep -v LogInit | sed 's/^.*\(DEBTSHOT\)/\1/' | head -200
grep -E "Ensure|ensure condition|Fatal|Assertion" "$LOG" | head -10
