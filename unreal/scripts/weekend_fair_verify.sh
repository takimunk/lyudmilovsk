#!/bin/sh
# Everything the weekend fair needs checked on the Mac, in one go (docs/weekend_fair.md, "Checking on the Mac"). Builds
# nothing: build the editor and do the imports of that section first (the preflight below lists what is missing).
#   1. shots: Lvl_Scene01 -game offscreen (weekend_fair_verify.py WFV_PART=shots; UE queue, no window, no mouse capture,
#      no sound, nice 19): a Saturday through the wfair teleports and a few placed cameras, day, the rides running, the
#      games, the long table, the evening at sunset, 21:30, a Wednesday from the same spots, the hero aboard the chain
#      swing; lyud.Funfair.Info, lyud.Street.Report, lyud.City.Things, lyud.People.Report dumped into the log
#   2. bench, alone (wait_ue_queue.sh --exclusive, -ueexclusive): the look-out overview at noon on a Saturday with the
#      fair open vs a Wednesday, WFV_ROUNDS (2) times each in one process, "stat unit" + csvprofile WFV_BENCH_S (30) s,
#      RSS and physical footprint
#   3. Saved/WeekendFair/report.md (weekend_fair_report.py) next to the pictures as jpgs; exit 1 when a check failed
# Env: WFV_SKIP_SHOTS=1, WFV_SKIP_BENCH=1, WFV_SHOTS=day_overview,chain_aboard (some shots only), WFV_RES (1600x900),
#      WFV_SETTLE (s before each bench measurement, 30), WFV_BENCH_S, WFV_ROUNDS, UE_ROOT.
# Run detached:  ( nohup unreal/scripts/weekend_fair_verify.sh > unreal/Lyudmilovsk/Saved/Logs/wfair_verify.txt 2>&1 & )
UE="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PROJ="$ROOT/unreal/Lyudmilovsk/Lyudmilovsk.uproject"
CONTENT="$ROOT/unreal/Lyudmilovsk/Content"
SAVED="$ROOT/unreal/Lyudmilovsk/Saved"
OUT="$ROOT/Saved/WeekendFair"
PNG="$OUT/png"
SHOTS_LOG="$SAVED/Logs/weekend_fair_shots.log"
BENCH_LOG="$SAVED/Logs/weekend_fair_bench.log"
RES="${WFV_RES:-1600x900}"
case "$(uname -s)" in
    Darwin) BIN="$UE/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"; LOW="nice -n 19 taskpolicy -b"
            GUS="$SAVED/Config/MacEditor/GameUserSettings.ini" ;;
    *)      BIN="$UE/Engine/Binaries/Linux/UnrealEditor"; LOW="nice -n 19"; GUS="$SAVED/Config/LinuxEditor/GameUserSettings.ini" ;;
esac
COMMIT="$(git -C "$ROOT" rev-parse --short HEAD)"
git -C "$ROOT" diff --quiet HEAD -- unreal/Lyudmilovsk/Source || COMMIT="$COMMIT-dirty"
mkdir -p "$OUT" "$PNG" "$SAVED/Logs"
rm -f "$OUT"/*.jpg "$OUT"/*.png "$PNG"/*.png "$OUT/report.md"

echo "== preflight (docs/weekend_fair.md, Checking on the Mac)"
PRE="$OUT/preflight.txt"
: > "$PRE"
need() {  # need <file> <what> <how>
    if [ -e "$1" ]; then echo "ok: $2" >> "$PRE"; else echo "MISSING: $2 ($3)" >> "$PRE"; fi
}
need "$CONTENT/City/M_CityProp.uasset" "M_CityProp" "make_city_materials.py"
need "$CONTENT/Audio/Funfair/S_wfair_organ_01.uasset" "the organ's waltz" "IMPORT_ONLY=funfair import_audio.py"
need "$CONTENT/Audio/Funfair/S_wfair_organ_eve_01.uasset" "the organ's evening tune" "IMPORT_ONLY=funfair import_audio.py"
need "$CONTENT/Audio/Funfair/S_wfair_bell_01.uasset" "the keeper's bell" "IMPORT_ONLY=funfair import_audio.py"
need "$CONTENT/Characters/Humans/Props/SM_Prop_candy_apple.uasset" "the residents' candy apple" \
    "Blender -b -P blender/humans/props.py -- --only candy_apple, then import_props.sh candy_apple"
need "$CONTENT/Scene01/Lvl_Scene01.umap" "Lvl_Scene01" "build_scene01.sh"
# M_CityProp is older than its script: the coloured bulbs (UV2.y) need make_city_materials.py again
if [ -e "$CONTENT/City/M_CityProp.uasset" ] && [ "$(git -C "$ROOT" log -1 --format=%ct -- unreal/scripts/make_city_materials.py)" -gt \
        "$(git -C "$ROOT" log -1 --format=%ct -- unreal/Lyudmilovsk/Content/City/M_CityProp.uasset 2>/dev/null || echo 0)" ]; then
    echo "STALE?: M_CityProp.uasset is older than make_city_materials.py in git: run it unless it was run since" >> "$PRE"
fi
cat "$PRE"

# one offscreen -game run of weekend_fair_verify.py: run <part> <log> <timeout s> [extra args] (DPC: more dpcvars)
run() {
    PART="$1"; LOG="$2"; MAX="$3"; shift 3
    set -f  # ue_quiet_args.sh prints -ini:...[Section]... arguments: no globbing of the brackets
    # shellcheck disable=SC2046,SC2086
    WFV_PART="$PART" WFV_OUT="$PNG" WFV_RES="$RES" "$ROOT/tools/ue_watchdog.sh" "$LOG" "$MAX" \
        $LOW "$BIN" "$PROJ" /Game/Scene01/Lvl_Scene01 -game -RenderOffscreen -windowed -ResX="${RES%x*}" -ResY="${RES#*x}" \
        $("$ROOT/tools/ue_quiet_args.sh") -NoMouseCapture -dpcvars=lyud.MainMenuOnStart=0${DPC:+,$DPC} "$@" \
        -abslog="$LOG" "-ExecCmds=py $ROOT/unreal/scripts/weekend_fair_verify.py" > "$LOG.stdout" 2>&1
    set +f
    grep -a "^ue_watchdog:" "$LOG.stdout"
    if [ -f "$LOG" ]; then grep -a "Critical error" "$LOG" | head -2; else echo "$PART: no log (did the editor start? $LOG.stdout)"; fi
}

if [ "$WFV_SKIP_SHOTS" != 1 ]; then
    echo "== shots (waiting for a UE slot)"
    "$ROOT/tools/wait_ue_queue.sh" 7200
    rm -f "$SHOTS_LOG"
    run shots "$SHOTS_LOG" 2400
    [ -f "$SHOTS_LOG" ] && grep -a "WFV \(part\|shot\|sunset\|done\|step\)" "$SHOTS_LOG" | sed 's/.*WFV /WFV /'
    for F in "$PNG"/*.png; do
        [ -e "$F" ] || continue
        N="$(basename "$F" .png)"
        if command -v sips >/dev/null 2>&1; then
            sips -s format jpeg -s formatOptions 85 "$F" --out "$OUT/$N.jpg" >/dev/null 2>&1 || cp "$F" "$OUT/$N.png"
        elif python3 -c "import PIL" 2>/dev/null; then
            python3 -c "import sys; from PIL import Image; Image.open(sys.argv[1]).convert('RGB').save(sys.argv[2], quality=85)" \
                "$F" "$OUT/$N.jpg" || cp "$F" "$OUT/$N.png"
        else
            cp "$F" "$OUT/$N.png"
        fi
    done
fi

CSV_DIR="$OUT/csv"
if [ "$WFV_SKIP_BENCH" != 1 ]; then
    echo "== bench (waiting to be alone on the machine)"
    # the hold lasts while this script lives (tools/wait_ue_queue.sh)
    "$ROOT/tools/wait_ue_queue.sh" 7200 --exclusive || exit 1
    BUSY=$(pgrep -f "UnrealEditor|ShaderCompileWorker|clang" | wc -l | tr -d ' ')
    [ "$BUSY" -gt 0 ] && echo "bench: warning, $BUSY other Unreal/compiler processes are running; numbers will be noisy"
    # as bench.sh and bench_mem.sh: the editor's -game would take its levels and resolution from GameUserSettings.ini
    if [ -f "$GUS" ]; then mv "$GUS" "$GUS.wfv-backup"; fi
    restore() { rm -f "$GUS"; if [ -f "$GUS.wfv-backup" ]; then mv "$GUS.wfv-backup" "$GUS"; fi; }
    trap 'restore' EXIT
    trap 'exit 130' INT TERM HUP
    MARK="$OUT/.bench_mark"
    : > "$MARK"
    rm -rf "$CSV_DIR" "$BENCH_LOG"
    mkdir -p "$CSV_DIR"
    DPC="r.SetRes=${RES}w" run bench "$BENCH_LOG" 1800 -ueexclusive
    restore
    trap - EXIT
    # this run's csvprofile files, in the order they were written (one per measurement)
    find "$SAVED/Profiling/CSV" -name '*.csv' -newer "$MARK" 2>/dev/null | sort | while read -r F; do cp "$F" "$CSV_DIR/"; done
    rm -f "$MARK"
    [ -f "$BENCH_LOG" ] && grep -a "WFVBENCH" "$BENCH_LOG" | sed 's/.*WFVBENCH/WFVBENCH/'
fi

echo "== report"
set --
[ "$WFV_SKIP_SHOTS" != 1 ] && set -- "$@" --shots-log "$SHOTS_LOG"
[ "$WFV_SKIP_BENCH" != 1 ] && set -- "$@" --bench-log "$BENCH_LOG" --csv-dir "$CSV_DIR"
python3 "$ROOT/unreal/scripts/weekend_fair_report.py" --out "$OUT" --commit "$COMMIT" --preflight "$PRE" "$@"
RC=$?
ls "$OUT"
exit $RC
