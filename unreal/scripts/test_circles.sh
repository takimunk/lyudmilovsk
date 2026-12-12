#!/bin/sh
# Offscreen look at the hero at the circles' meetings (docs/circles.md, test_circles.py): the knitters meet, the hero
# walks up (the E prompt), report / invite / visit; then the choir meets on the stage of the Vaults and every member's
# distance to a stage chair is logged. Prints the CIRCLETEST and LogLyudCircles lines; fails on an error or ensure from
# the circles, on a report line missing, or on a failed python step. Screenshots ("shot showui") are copied to
# Saved/circles_shots/<name>.png. Run it through tools/wait_ue_queue.sh. WARMUP=s before the first step.
UE="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PROJ="$ROOT/unreal/Lyudmilovsk/Lyudmilovsk.uproject"
SAVED="$ROOT/unreal/Lyudmilovsk/Saved"
LOG="$SAVED/Logs/test_circles.log"
SHOTS="$SAVED/circles_shots"
mkdir -p "$(dirname "$LOG")" "$SHOTS"
MARK="$SAVED/circles_shots/.start"
touch "$MARK"
"$UE/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PROJ" /Game/Scene01/Lvl_Scene01 -game -RenderOffscreen \
    -windowed -ResX=1600 -ResY=900 -unattended -nosplash -nosound -notrace -dpcvars=lyud.MainMenuOnStart=0 $EXTRA \
    -abslog="$LOG" "-ExecCmds=py $ROOT/unreal/scripts/test_circles.py ${WARMUP:-40}" > "$LOG.stdout" 2>&1 &
PID=$!
( sleep "${TIMEOUT:-1800}"; kill "$PID" 2>/dev/null ) &
DOG=$!
wait "$PID"
RC=$?
kill "$DOG" 2>/dev/null
grep -E "CIRCLETEST|LogLyudCircles" "$LOG" | sed 's/^\[[^]]*\]\[[ 0-9]*\]//' | cat
# the screenshots of this run, oldest first, named after the CIRCLETEST shot lines
NAMES=$(grep -o "CIRCLETEST shot [a-z_]*" "$LOG" | awk '{print $3}')
FILES=$(find "$SAVED/Screenshots" -name '*.png' -newer "$MARK" 2>/dev/null | xargs ls -tr 2>/dev/null)
set -- $FILES
for N in $NAMES; do
    [ -n "$1" ] || break
    cp "$1" "$SHOTS/$N.png" && echo "shot $SHOTS/$N.png"
    shift
done
FAIL=0
grep -E "LogLyudCircles: (Error|Fatal)|Ensure condition failed.*LyudCircles|LyudCircles.*Ensure" "$LOG" && FAIL=1
grep -q "CIRCLETEST tick failed" "$LOG" && FAIL=1
grep -q "CIRCLETEST done" "$LOG" || { echo "FAIL: the steps did not finish (ue exit $RC)"; FAIL=1; }
for L in "Circles: day " "knitters: level" "choir: level" "meets now"; do
    grep -q "$L" "$LOG" || { echo "FAIL: no line '$L'"; FAIL=1; }
done
[ $FAIL = 0 ] && echo "test_circles: ok" || echo "test_circles: FAILED"
exit $FAIL
