#!/bin/sh
# Offscreen engine run of an interact list (docs/interact_run.md): the hero is walked from thing to thing in Lvl_Scene01 and
# uses each with the player's own keys; the game's driver (lyud.Run.Interact) checks hand, sound, state and save per item and
# takes one screenshot each. Then one page: Saved/InteractRun/<run>/index.html (tools/interact_run_report.py), and the exit
# code is the report's (1 on any FAIL or an item never reached). Never opens a window or takes the mouse; waits for a free
# slot of the UE queue; the watchdog kills only this run.
#   unreal/scripts/test_interact_run.sh [run_a|run_b|<path under Content/>] [item,item]
# Env: HAND (empty: nothing in the hand before every item; bag: the feed bag in it, as a new game starts while
# lyud.StartFeed is on, and every touch must see the bag back after; unset: as the game leaves it; the page goes to
# Saved/InteractRun/<run>_<HAND>/), WARMUP (s before the run starts, 45), TIMEOUT (s, 1500), RES (1600x900), EXTRA (more engine args), DPC (more
# dpcvars, ",a=b"), UE_ROOT, WAIT (the queue script).
set -e
UE="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PROJ="$ROOT/unreal/Lyudmilovsk/Lyudmilovsk.uproject"
RUN="${1:-run_a}"
ONLY="${2:-all}"
case "$RUN" in
    */*|*.json) LIST="$RUN" ;;
    *) LIST="Dev/interact_run/$RUN.json" ;;
esac
NAME=$(python3 -c "import json,sys; print(json.load(open(sys.argv[1])).get('run') or sys.argv[2])" "$ROOT/unreal/Lyudmilovsk/Content/$LIST" "$(basename "$LIST" .json)")
case "${HAND:-}" in
    "") ;;
    empty|bag) NAME="${NAME}_$HAND" ;;
    *) echo "HAND must be empty or bag" >&2; exit 2 ;;
esac
OUT="$ROOT/unreal/Lyudmilovsk/Saved/InteractRun/$NAME"
LOG="$ROOT/unreal/Lyudmilovsk/Saved/Logs/test_interact_run_$NAME.log"
mkdir -p "$(dirname "$LOG")" "$OUT"
# the list must be sound before an hour of the Mac goes on it
python3 "$ROOT/tools/check_interact_run.py" "$ROOT/unreal/Lyudmilovsk/Content/$LIST"
QUIET=$("$ROOT/tools/ue_quiet_args.sh")
RES="${RES:-1600x900}"
sh "${WAIT:-$ROOT/tools/wait_ue_queue.sh}" 7200
rm -f "$OUT"/*.png "$OUT/results.txt" "$OUT/index.html"
"$ROOT/tools/ue_watchdog.sh" "$LOG" "${TIMEOUT:-1500}" \
    "$UE/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PROJ" /Game/Scene01/Lvl_Scene01 -game \
    -RenderOffscreen -windowed -ResX="${RES%x*}" -ResY="${RES#*x}" $QUIET -dpcvars=lyud.MainMenuOnStart=0$DPC $EXTRA \
    -abslog="$LOG" "-ExecCmds=py $ROOT/unreal/scripts/test_interact_run.py $LIST ${WARMUP:-45} $ONLY ${HAND:--}" > "$LOG.stdout" 2>&1 || true
cp "$LOG" "$OUT/run.log" 2>/dev/null || true
grep -a -E "InteractRun: |LogScript.*Error|Critical error" "$LOG" | grep -av "InteractRun:   " | sed 's/^\[[^]]*\]\[[^]]*\]//; s/LogTemp: Warning: //' || true
python3 "$ROOT/tools/interact_run_report.py" "$OUT/run.log" "$ROOT/unreal/Lyudmilovsk/Content/$LIST" "$OUT" ${ONLY:+--only "$ONLY"}
