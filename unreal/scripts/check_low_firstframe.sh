#!/bin/sh
# Checks on the Mac, in a real window, that a Low level stored by the Graphics page applies before the first frame
# (LyudGraphics::ApplyBeforeFirstFrame at OnPostEngineInit, commit 3a964221), so no Lumen render target is ever made.
#   unreal/scripts/check_low_firstframe.sh [worktree] [--from-epic]
# worktree: the checkout to run (default: the one this script lives in).
# --from-epic: GameUserSettings.ini's [ScalabilityGroups] say Epic (sg.*=3) while the page's Levels say Low, so the
#   engine starts at Epic and the log must show "applied before the first map". Default: sg.*=0 as the page writes them
#   (the engine starts at Low already; "levels already matched").
# A 1280x720 window opens for ~30 s (do not touch it); then the run quits by itself. GameUserSettings.ini is backed up
# and put back whatever happens. Env: UE_ROOT, WAIT (s before the dump, 20), TIMEOUT (s, 300).
# PASS: the levels applied before the first map (or already matched) and no "Lumen." target in the render target pool.
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
FROM_EPIC=0
for A in "$@"; do
    case "$A" in
        --from-epic) FROM_EPIC=1 ;;
        -h|--help) sed -n 2,11p "$0"; exit 0 ;;
        *) ROOT="$(cd "$A" && pwd)" || exit 2 ;;
    esac
done
UE="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
BIN="$UE/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
PROJ="$ROOT/unreal/Lyudmilovsk/Lyudmilovsk.uproject"
PROBE="$ROOT/unreal/scripts/low_firstframe_probe.py"
TOOLS="$(cd "$(dirname "$0")/../../tools" && pwd)"
[ -x "$TOOLS/wait_ue_queue.sh" ] || TOOLS="$ROOT/tools"
for F in "$BIN" "$PROJ" "$PROBE"; do [ -e "$F" ] || { echo "check_low_firstframe: missing $F"; exit 2; }; done

GUS="$ROOT/unreal/Lyudmilovsk/Saved/Config/MacEditor/GameUserSettings.ini"
BAK="$GUS.lowcheck-backup"
LOG="$ROOT/unreal/Lyudmilovsk/Saved/Logs/lowcheck_$(date +%Y%m%d-%H%M%S).log"
mkdir -p "$(dirname "$GUS")" "$(dirname "$LOG")"
[ -e "$BAK" ] && { echo "check_low_firstframe: $BAK exists (an earlier run did not finish?): put it back by hand first"; exit 2; }

HAD=0
restore() {
    if [ "$HAD" = 1 ]; then mv -f "$BAK" "$GUS"; else rm -f "$GUS"; fi
    echo "check_low_firstframe: GameUserSettings.ini restored"
}

# a slot in the queue like every other -game run (tools/wait_ue_queue.sh; waits while /tmp/lyud_dima_playing exists)
"$TOOLS/wait_ue_queue.sh" 1800 || exit 1

if [ -f "$GUS" ]; then cp -p "$GUS" "$BAK" && HAD=1 || exit 2; fi
trap 'restore' EXIT
trap 'exit 130' INT TERM HUP

SG=0; [ "$FROM_EPIC" = 1 ] && SG=3
# a fresh ini with just the page's Low (LyudGraphics.cpp Load/Store: [Lyudmilovsk.Graphics] Levels, ten groups in
# GroupNames order, Auto=False so Auto does not repick) and the engine's [ScalabilityGroups]; nothing else (a stored
# Window/WindowSize would override the 1280x720 window)
cat > "$GUS" <<INI
[ScalabilityGroups]
sg.ViewDistanceQuality=$SG
sg.AntiAliasingQuality=$SG
sg.ShadowQuality=$SG
sg.GlobalIlluminationQuality=$SG
sg.ReflectionQuality=$SG
sg.PostProcessQuality=$SG
sg.TextureQuality=$SG
sg.EffectsQuality=$SG
sg.FoliageQuality=$SG
sg.ShadingQuality=$SG

[Lyudmilovsk.Graphics]
Levels=0,0,0,0,0,0,0,0,0,0
Auto=False
INI

echo "check_low_firstframe: $ROOT, engine starts at sg=$SG, page Low; a window opens for ~$(( ${WAIT:-20} + 10 )) s; log $LOG"
# windowed and interactive on purpose: no -RenderOffscreen, no -unattended (LyudGraphics' Interactive() skips both)
LYUD_LOWCHECK_WAIT="${WAIT:-20}" "$TOOLS/ue_watchdog.sh" "$LOG" "${TIMEOUT:-300}" \
    "$BIN" "$PROJ" -game -windowed -ResX=1280 -ResY=720 -nosplash -NoVerifyGC \
    -dpcvars=lyud.MainMenuOnStart=0 -log -abslog="$LOG" "-ExecCmds=py $PROBE" > "$LOG.stdout" 2>&1
RC=$?
grep -a "^ue_watchdog:" "$LOG.stdout"
rm -f "$LOG.stdout"

[ -f "$LOG" ] || { echo "check_low_firstframe: FAIL, no log (exit $RC)"; exit 1; }
APPLIED=$(grep -a "the player's levels applied before the first map" "$LOG" | head -1)
DUMP=$(sed -n '/LOWCHECK dump begin/,/LOWCHECK dump end/p' "$LOG")
GFX=$(echo "$DUMP" | grep -a "GFXTEST" | sed 's/.*GFXTEST/GFXTEST/')
TOTAL=$(echo "$DUMP" | grep -a "MB total" | sed -E 's/^.*Log[A-Za-z]*: *(Display: |Log: )?//' | head -1)
LUMEN=$(echo "$DUMP" | grep -a "Lumen\." | grep -av "GFXTEST")
OK=1
if [ -z "$DUMP" ]; then echo "check_low_firstframe: FAIL, no dump in the log (the probe did not run?)"; OK=0; fi
if [ -n "$APPLIED" ]; then
    echo "applied: ${APPLIED#*Graphics: }"
elif [ "$FROM_EPIC" = 1 ]; then
    echo "check_low_firstframe: FAIL, the engine started at Epic and no 'applied before the first map' line"; OK=0
else
    echo "applied: the levels already matched (the engine started at Low)"
fi
# the levels now must be Low everywhere
echo "$GFX" | grep -q . && echo "$GFX"
echo "render target pool: ${TOTAL:-not found}"
if [ -n "$LUMEN" ]; then
    echo "check_low_firstframe: FAIL, Lumen render targets in the pool:"; echo "$LUMEN" | sed -E 's/^.*Log[A-Za-z]*: *(Display: |Log: )?/  /' | head -20; OK=0
fi
if [ "$OK" = 1 ]; then echo "check_low_firstframe: PASS ($LOG)"; exit 0; fi
echo "check_low_firstframe: see $LOG"; exit 1
