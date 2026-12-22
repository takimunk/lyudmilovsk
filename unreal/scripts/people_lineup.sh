#!/bin/sh
# Offscreen close-ups of townsfolk with joint checks (people_lineup.py) in Lvl_Scene01: never opens a window.
#   unreal/scripts/people_lineup.sh [tag]     LINEUP_* env as in people_lineup.py; shots to Saved/Lineup/<tag>
UE="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TAG="${1:-base}"
PROJ="$ROOT/unreal/Lyudmilovsk/Lyudmilovsk.uproject"
LOG="$ROOT/unreal/Lyudmilovsk/Saved/Logs/people_lineup_$TAG.log"
SHOTS="$ROOT/unreal/Lyudmilovsk/Saved/Screenshots/MacEditor"
OUT="${OUT:-$ROOT/Saved/Lineup/$TAG}"
mkdir -p "$(dirname "$LOG")" "$OUT" "$SHOTS"
STAMP="$OUT/.start"; : > "$STAMP"
[ -n "$NO_QUEUE" ] || sh "$ROOT/tools/wait_ue_queue.sh"
nice -n 19 taskpolicy -b "$UE/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PROJ" /Game/Scene01/Lvl_Scene01 \
    -game -RenderOffscreen -windowed -ResX=1280 -ResY=720 -unattended -nosplash -nosound \
    -dpcvars=lyud.MainMenuOnStart=0${DPCVARS:+,$DPCVARS} $EXTRA \
    -abslog="$LOG" "-ExecCmds=py $ROOT/unreal/scripts/people_lineup.py" > "$LOG.stdout" 2>&1 &
PID=$!
echo "$PID" > "$OUT/.pid"
( sleep "${TIMEOUT:-1500}"; kill "$PID" 2>/dev/null; sleep 20; kill -9 "$PID" 2>/dev/null ) &   # a crash handler ignores TERM
DOG=$!
wait "$PID"
kill "$DOG" 2>/dev/null
# HighResShot names its files itself: take the new ones in time order and name them after the "shot" lines
python3 - "$LOG" "$SHOTS" "$OUT" "$STAMP" <<'P'
import os, re, shutil, sys
log, shots, out, stamp = sys.argv[1:5]
names = [m.group(1) for m in re.finditer(r"LINEUP shot (\S+)", open(log, errors="ignore").read())]
t0 = os.path.getmtime(stamp)
files = sorted((f for f in os.listdir(shots) if f.endswith(".png") and os.path.getmtime(os.path.join(shots, f)) > t0),
               key=lambda f: os.path.getmtime(os.path.join(shots, f)))
for n, f in zip(names, files):
    shutil.move(os.path.join(shots, f), os.path.join(out, n + ".png"))
print("moved %d shots of %d names" % (min(len(names), len(files)), len(names)))
P
grep -h "LINEUP " "$LOG" | grep -v "LINEUP shot" | sed 's/^.*LINEUP /LINEUP /'
