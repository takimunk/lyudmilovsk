#!/bin/sh
# Offscreen check of the layers over the human clips (test_anim_layers.py) in Lvl_Scene01: never opens a window.
#   unreal/scripts/test_anim_layers.sh          LAYERS / LAYER_MANNERS / SEAT_* env as in test_anim_layers.py
#   OUT=<dir> where the screenshots go (default Saved/AnimLayers)
UE="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PROJ="$ROOT/unreal/Lyudmilovsk/Lyudmilovsk.uproject"
LOG="$ROOT/unreal/Lyudmilovsk/Saved/Logs/test_anim_layers.log"
SHOTS="$ROOT/unreal/Lyudmilovsk/Saved/Screenshots/MacEditor"
OUT="${OUT:-$ROOT/Saved/AnimLayers}"
mkdir -p "$(dirname "$LOG")" "$OUT"
rm -f "$SHOTS"/layers_*.png
sh "$ROOT/tools/wait_ue_queue.sh"
nice -n 19 taskpolicy -b "$UE/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PROJ" /Game/Scene01/Lvl_Scene01 \
    -game -RenderOffscreen -windowed -ResX=1600 -ResY=900 -unattended -nosplash -nosound \
    -dpcvars=lyud.MainMenuOnStart=0 $EXTRA \
    -abslog="$LOG" "-ExecCmds=py $ROOT/unreal/scripts/test_anim_layers.py" > "$LOG.stdout" 2>&1 &
PID=$!
( sleep "${TIMEOUT:-1800}"; kill "$PID" 2>/dev/null ) &
DOG=$!
wait "$PID"
kill "$DOG" 2>/dev/null
for F in "$SHOTS"/layers_*.png; do [ -e "$F" ] && mv "$F" "$OUT/"; done
grep -h "LAYERS " "$LOG" | grep -v LogInit | sed 's/^.*LAYERS /LAYERS /'
