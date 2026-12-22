#!/bin/sh
# Offscreen crowd frame-time A/B (people_perf.py): PERF_* env; log Saved/Logs/people_perf_<tag>.log
#   unreal/scripts/people_perf.sh [tag]     PERF_* env as in people_perf.py; runs alone (exclusive queue, -ueexclusive), full priority
UE="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TAG="${1:-base}"
PROJ="$ROOT/unreal/Lyudmilovsk/Lyudmilovsk.uproject"
LOG="$ROOT/unreal/Lyudmilovsk/Saved/Logs/people_perf_$TAG.log"
OUT="${OUT:-$ROOT/Saved/PeoplePerf/$TAG}"
mkdir -p "$(dirname "$LOG")" "$OUT"
STAMP="$OUT/.start"; : > "$STAMP"
[ -n "$NO_QUEUE" ] || sh "$ROOT/tools/wait_ue_queue.sh" 7200 --exclusive || exit 1
"$UE/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PROJ" /Game/Scene01/Lvl_Scene01 \
    -game -RenderOffscreen -windowed -ResX=1920 -ResY=1080 -unattended -nosplash -nosound \
    -dpcvars=lyud.MainMenuOnStart=0${DPCVARS:+,$DPCVARS} -ueexclusive $EXTRA \
    -abslog="$LOG" "-ExecCmds=py $ROOT/unreal/scripts/people_perf.py" > "$LOG.stdout" 2>&1 &
PID=$!
echo "$PID" > "$OUT/.pid"
( sleep "${TIMEOUT:-1500}"; kill "$PID" 2>/dev/null; sleep 20; kill -9 "$PID" 2>/dev/null ) &   # a crash handler ignores TERM
DOG=$!
wait "$PID"
kill "$DOG" 2>/dev/null
grep -h "PERF " "$LOG" | sed "s/^.*PERF /PERF /"
