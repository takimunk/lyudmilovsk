#!/bin/sh
# Memory and GPU per graphics level (docs/benchmark.md, "Memory per level"): for each level one offscreen -game run
# with the hero at a fixed spot; after SETTLE seconds the game logs its memory views (memreport -full, rhi.DumpMemory,
# rhi.DumpResourceMemory, r.Streaming.PoolSize, lyud.Gfx) and then flies the benchmark's terrace segment for frame and
# GPU times. From outside, the process's physical footprint and RSS are sampled every SAMPLE seconds.
#   tools/bench_mem.sh                 levels 0 (Low) and 3 (Epic)
#   tools/bench_mem.sh 0,1,2,3,4       every level (4 = Cinematic)
#   SETTLE=120 LABEL=pool800 SETUP="r.Streaming.PoolSize 800" tools/bench_mem.sh 0
# Env: SETTLE (s at the spot before the capture, default 60), FRAMES (timed seconds at the end of the wait, 10),
#      SPOT (console command placing the hero, default "Dev.TpMap 0 30 -90": the bench route's terrace; any Dev.Tp <id>
#      of Content/Dev/teleports works), BENCH (1: the terrace segment after the capture, 0: quit), SAMPLE (s, 5),
#      SETUP (console commands, ';'-separated, run after the level is set and before the wait),
#      START_AT (level: the process starts at the measured level, -LyudLevel=<n> applies it at engine init before the
#      first frame, so a Low run holds nothing Epic allocated; default: the old way, it starts at the default levels
#      (Epic) and switches after the first frames, keeping Epic's never-freed Lumen targets and heap slack; default level),
#      RES, MAP, LABEL, EXTRA, UE_ROOT as bench.sh, MEM_TIMEOUT (s per level, default 900).
# Output: bench/results/<machine>/mem/<date>_<commit>[_<label>]/ with L<n>.json (tools/mem_report.py --build),
#      L<n>.memreport.gz, L<n>.samples.csv (epoch, s, RSS, footprint, peak: footprint's peak on macOS, VmHWM on
#      Linux; MB), L<n>.bench.json, L<n>.probe.json, L<n>.log (the probe's lines and dumps; the whole log is in
#      Saved/Logs/benchmem_*), and summary.md (printed at the end).
# Runs alone (wait_ue_queue.sh --exclusive; -ueexclusive keeps others out while it runs), never opens a window.
#   tools/bench_mem.sh --parse-footprint < text   prints "footprint_mb peak_mb" (mem_report.py --selftest uses it)
set -e

# footprint / vmmap text on stdin -> "footprint_mb peak_mb" (- where absent). Accepts footprint(1) in any unit
# ("phys_footprint: 13246909235 B" with -f bytes, "phys_footprint: 12 GB" by default, the header "Footprint: ..."
# as a last resort; a bare number above 10^7 is bytes) and vmmap --summary ("Physical footprint: 12.3G", "Physical footprint (peak): 14.1G").
fp_parse() {
    awk '
        function mb(s,   v, u) { v = s; gsub(/,/, "", v); v = v + 0; u = s; sub(/^[0-9.,]+[ \t]*/, "", u)
                                 u = toupper(substr(u, 1, 1)); if (u !~ /[GMKB]/ && v > 10000000) u = "B"
                                 return u == "G" ? v * 1024 : (u == "K" ? v / 1024 : (u == "B" ? v / 1048576 : v)) }
        function after(rx) { return (match($0, rx) && substr($0, RSTART + RLENGTH) ~ /^[0-9]/) ? mb(substr($0, RSTART + RLENGTH)) : "" }
        { v = after("(phys_footprint_peak|Physical footprint \\(peak\\)):[ \t]*"); if (v != "") { pk = v; next } }
        { v = after("(phys_footprint|Physical footprint):[ \t]*"); if (v != "") { fp = v; next } }
        hd == "" { v = after("Footprint:[ \t]*"); if (v != "") hd = v }
        END { if (fp == "") fp = hd
              printf "%s %s\n", (fp == "" ? "-" : sprintf("%.1f", fp)), (pk == "" ? "-" : sprintf("%.1f", pk)) }'
}
if [ "$1" = "--parse-footprint" ]; then fp_parse; exit 0; fi

LEVELS="${1:-0,3}"
SETTLE="${SETTLE:-60}"; FRAMES="${FRAMES:-10}"; SAMPLE="${SAMPLE:-5}"; BENCH="${BENCH:-1}"
SPOT="${SPOT:-Dev.TpMap 0 30 -90}"
START_AT="${START_AT:-level}"
case "$START_AT" in level|default) ;; *) echo "bench_mem: START_AT is level or default, not '$START_AT'"; exit 2 ;; esac
RES="${RES:-1920x1080}"
MAP="${MAP:-/Game/Scene01/Lvl_Scene01}"
UE="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PROJ="$ROOT/unreal/Lyudmilovsk/Lyudmilovsk.uproject"
SAVED="$ROOT/unreal/Lyudmilovsk/Saved"
case "$(uname -s)" in
    Darwin) BIN="$UE/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"; GUS="$SAVED/Config/MacEditor/GameUserSettings.ini" ;;
    *)      BIN="$UE/Engine/Binaries/Linux/UnrealEditor"; GUS="$SAVED/Config/LinuxEditor/GameUserSettings.ini" ;;
esac

COMMIT="$(git -C "$ROOT" rev-parse --short HEAD)"
git -C "$ROOT" diff --quiet HEAD -- unreal/Lyudmilovsk/Source || COMMIT="$COMMIT-dirty"
# as bench.sh on a Mac; elsewhere the architecture and the CPU's name
if sysctl -n hw.model >/dev/null 2>&1; then
    MACHINE="$(sysctl -n hw.model | tr ',' '-')-$(sysctl -n machdep.cpu.brand_string 2>/dev/null | tr -cd 'A-Za-z0-9' || true)"
else
    MACHINE="$(uname -m)-$(awk -F: '/model name/ {print $2; exit}' /proc/cpuinfo 2>/dev/null | tr -cd 'A-Za-z0-9')"
fi
STAMP="$(date +%Y%m%d-%H%M%S)"
DIR="$ROOT/bench/results/$MACHINE/mem/${STAMP}_${COMMIT}${LABEL:+_$LABEL}"
mkdir -p "$DIR" "$SAVED/Logs"

# MB from one sample of process $1: "rss footprint footprint_peak" (empty fields as -)
mem_sample() {
    P="$1"; RSS=-; FP=-; PK=-
    if [ -r "/proc/$P/status" ]; then
        RSS=$(awk '/^VmRSS:/ {printf "%.1f", $2 / 1024}' "/proc/$P/status")
        PK=$(awk '/^VmHWM:/ {printf "%.1f", $2 / 1024}' "/proc/$P/status")
    else
        RSS=$(ps -o rss= -p "$P" 2>/dev/null | awk 'NF {printf "%.1f", $1 / 1024}')
        # footprint(1) rounds to whole units by default (12 GB): ask for bytes; where that flag is not known, vmmap
        # --summary (one decimal, "12.3G"), then plain footprint
        set -- - -
        if command -v footprint >/dev/null 2>&1; then
            set -- $(footprint -f bytes -p "$P" 2>/dev/null | fp_parse)
        fi
        if [ "$1" = "-" ] && command -v vmmap >/dev/null 2>&1; then
            set -- $(vmmap --summary "$P" 2>/dev/null | fp_parse)
        fi
        if [ "$1" = "-" ] && command -v footprint >/dev/null 2>&1; then
            set -- $(footprint -p "$P" 2>/dev/null | fp_parse)
        fi
        FP="${1:--}"; PK="${2:--}"
    fi
    echo "${RSS:--} $FP $PK"
}

# a memory probe runs alone; the hold lasts while this script lives, so the levels run back to back
"$ROOT/tools/wait_ue_queue.sh" 7200 --exclusive || exit 1
BUSY=$(pgrep -f "UnrealEditor|UnrealEditor-Cmd|ShaderCompileWorker|clang" | wc -l | tr -d ' ')
if [ "$BUSY" -gt 0 ]; then echo "bench_mem: warning, $BUSY other Unreal/compiler processes are running; numbers will be noisy"; fi
# as bench.sh: the editor's -game would take its levels and resolution from GameUserSettings.ini
if [ -f "$GUS" ]; then mv "$GUS" "$GUS.bench-backup"; fi
restore() { rm -f "$GUS"; if [ -f "$GUS.bench-backup" ]; then mv "$GUS.bench-backup" "$GUS"; fi; }
trap 'restore' EXIT
trap 'exit 130' INT TERM HUP

echo "bench_mem: levels $LEVELS, start at $START_AT, spot '$SPOT', settle ${SETTLE}s, $RES, commit $COMMIT -> $DIR"
for L in $(echo "$LEVELS" | tr ',' ' '); do
    TAG="lyudmem-$STAMP-L$L"
    LOG="$SAVED/Logs/benchmem_${STAMP}_L$L.log"
    CSV="$DIR/L$L.samples.csv"
    MARK="$DIR/.mark_L$L"
    : > "$MARK"
    echo "epoch,t_s,rss_mb,footprint_mb,peak_mb" > "$CSV"
    echo "bench_mem: level $L"
    # START_AT=level: the run is at the level from engine init on (LyudGraphics.cpp, StartLevelSwitch)
    STARTARG=""; if [ "$START_AT" = level ]; then STARTARG="-LyudLevel=$L"; fi
    set -f  # ue_quiet_args.sh prints -ini:...[Section]... arguments: no globbing of the brackets
    LYUD_MEMPROBE_LEVEL="$L" LYUD_MEMPROBE_SPOT="$SPOT" LYUD_MEMPROBE_SETTLE="$SETTLE" LYUD_MEMPROBE_FRAMES="$FRAMES" \
    LYUD_MEMPROBE_OUT="$DIR/L$L.probe.json" LYUD_MEMPROBE_BENCH="$BENCH" LYUD_MEMPROBE_SETUP="$SETUP" LYUD_MEMPROBE_START="$START_AT" \
    "$ROOT/tools/ue_watchdog.sh" "$LOG" "${MEM_TIMEOUT:-900}" \
        "$BIN" "$PROJ" "$MAP" -game -RenderOffscreen -windowed -ResX="${RES%x*}" -ResY="${RES#*x}" \
        $("$ROOT/tools/ue_quiet_args.sh") -dpcvars=lyud.MainMenuOnStart=0,r.SetRes=${RES}w -ueexclusive -LyudMemProbe="$TAG" $STARTARG \
        -LyudBenchSegments=terrace -LyudBenchPresets="$L" -LyudBenchOut="$DIR/L$L.bench.json" -LyudBenchLabel="$COMMIT mem L$L${LABEL:+ $LABEL}" \
        "-ExecCmds=py $ROOT/unreal/scripts/mem_probe.py" $EXTRA -abslog="$LOG" > "$LOG.stdout" 2>&1 &
    WPID=$!
    set +f
    T0=$(date +%s)
    # sample from outside while the run lives (the watchdog's child is the game: find it by its own tag)
    while kill -0 "$WPID" 2>/dev/null; do
        P=$(pgrep -f -- "-LyudMemProbe=$TAG" 2>/dev/null | while read -r X; do
                case "$(ps -o comm= -p "$X" 2>/dev/null)" in (*UnrealEditor*) echo "$X"; break ;; esac
            done)
        if [ -n "$P" ]; then
            NOW=$(date +%s)
            set -- $(mem_sample "$P")
            echo "$NOW,$((NOW - T0)),$1,$2,$3" >> "$CSV"
        fi
        sleep "$SAMPLE"
    done
    wait "$WPID" || true
    grep -a "^ue_watchdog:" "$LOG.stdout" || true
    rm -f "$LOG.stdout"
    # memreport -full lands in Saved/Profiling/MemReports/<something>/<name>.memreport: keep this run's newest
    MR=""
    for F in $(find "$SAVED/Profiling/MemReports" -name '*.memreport' -newer "$MARK" 2>/dev/null); do
        { [ -z "$MR" ] || [ "$F" -nt "$MR" ]; } && MR="$F"
    done
    if [ -n "$MR" ]; then gzip -c "$MR" > "$DIR/L$L.memreport.gz"; else echo "bench_mem: level $L wrote no memreport"; fi
    rm -f "$MARK"
    # the full log stays in Saved/Logs; the results keep the probe's own lines and the capture's dumps
    awk '/MEMPROBE capture begin/ {on = 1} on || /MEMPROBE|GFXTEST|BENCH/ {print} /MEMPROBE capture end/ {on = 0}' "$LOG" > "$DIR/L$L.log" 2>/dev/null || true
    grep -a "MEMPROBE level\|MEMPROBE frames\|MEMPROBE done\|MEMPROBE handing\|BENCH wrote" "$LOG" | sed 's/.*MEMPROBE/MEMPROBE/; s/.*BENCH/BENCH/' || true
    python3 "$ROOT/tools/mem_report.py" --build "$DIR" "$L" || echo "bench_mem: level $L, no result (see $LOG)"
done
python3 "$ROOT/tools/mem_report.py" "$DIR"/L[0-9].json | tee "$DIR/summary.md"
