"""In-game half of tools/bench_mem.sh (docs/benchmark.md, "Memory per level"): one graphics level, the hero at one
spot, wait for streaming to settle, then log the engine's own memory views and quit (or hand over to the benchmark's
terrace segment for frame and GPU times). Driven by environment variables that bench_mem.sh sets:

  LYUD_MEMPROBE_LEVEL    graphics preset for lyud.Gfx.Preset (0 Low .. 4 Cinematic), default 3
  LYUD_MEMPROBE_SPOT     console command that puts the hero somewhere, default "Dev.TpMap 0 30 -90" (the bench terrace)
  LYUD_MEMPROBE_SETTLE   seconds at the spot before the capture, default 60
  LYUD_MEMPROBE_FRAMES   the last this many seconds of the wait are timed (frame ms from the Slate tick), default 10
  LYUD_MEMPROBE_OUT      JSON written at the capture (frame times, console variables, wall-clock time of the capture)
  LYUD_MEMPROBE_BENCH    1: after the capture run "lyud.Bench <level>" (the command line carries -LyudBenchSegments
                         and -LyudBenchOut), which writes its JSON and quits; 0: quit after the capture
  LYUD_MEMPROBE_SETUP    console commands (';'-separated) run after the preset, before the wait: a variant to measure
  LYUD_MEMPROBE_START    how the process started, recorded in the JSON: "level" (-LyudLevel=<level> on the command line,
                         at the level from engine init on) or "default" (at the default levels, Epic, until the preset)

Log lines: "MEMPROBE ..." (steps), "MEMPROBE capture begin" / "MEMPROBE capture end" around the dumps, so that
tools/mem_report.py can cut the rhi.DumpMemory / rhi.DumpResourceMemory output out of the log.
"""
import json
import os
import time

import unreal

LEVEL = int(os.environ.get("LYUD_MEMPROBE_LEVEL", "3"))
SPOT = os.environ.get("LYUD_MEMPROBE_SPOT", "Dev.TpMap 0 30 -90")
SETTLE = float(os.environ.get("LYUD_MEMPROBE_SETTLE", "60"))
FRAMES = float(os.environ.get("LYUD_MEMPROBE_FRAMES", "10"))
OUT = os.environ.get("LYUD_MEMPROBE_OUT", "")
BENCH = os.environ.get("LYUD_MEMPROBE_BENCH", "1") == "1"
START_AT = os.environ.get("LYUD_MEMPROBE_START", "default")
SETUP = [c.strip() for c in os.environ.get("LYUD_MEMPROBE_SETUP", "").split(";") if c.strip()]

START = 3.0  # seconds after the pawn appears: the level, the teleport
CVARS_INT = ["r.Streaming.PoolSize", "r.Streaming.UseFixedPoolSize", "r.Streaming.LimitPoolSizeToVRAM",
             "sg.ViewDistanceQuality", "sg.ShadowQuality", "sg.GlobalIlluminationQuality", "sg.ReflectionQuality",
             "sg.FoliageQuality", "sg.EffectsQuality", "sg.PostProcessQuality", "sg.TextureQuality", "sg.ShadingQuality",
             "sg.AntiAliasingQuality", "r.Lumen.DiffuseIndirect.Allow", "r.Shadow.Virtual.Enable",
             "r.DistanceFields.AtlasSizeZ", "r.Nanite"]
CVARS_FLOAT = ["r.ScreenPercentage", "r.Streaming.PoolSizeVRAMPercentage", "r.Shadow.Virtual.MaxPhysicalPages"]

state = {"t": 0.0, "phase": 0, "frames": [], "end": None}


def world():
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_name() == "Lvl_Scene01" and unreal.GameplayStatics.get_player_pawn(w, 0):
            return w
    return None


def run(w, cmd):
    unreal.log_warning("MEMPROBE exec %s" % cmd)
    unreal.SystemLibrary.execute_console_command(w, cmd)


def pct(xs, p):
    if not xs:
        return 0.0
    s = sorted(xs)
    return s[min(len(s) - 1, int(p / 100.0 * len(s)))]


def capture(w):
    pawn = unreal.GameplayStatics.get_player_pawn(w, 0)
    loc = pawn.get_actor_location() if pawn else None
    cv = {}
    for n in CVARS_INT:
        cv[n] = unreal.SystemLibrary.get_console_variable_int_value(n)
    for n in CVARS_FLOAT:
        cv[n] = unreal.SystemLibrary.get_console_variable_float_value(n)
    f = state["frames"]
    data = {
        "level": LEVEL, "start_at": START_AT, "spot": SPOT, "setup": ";".join(SETUP), "settle_s": SETTLE, "capture_epoch": time.time(),
        "pawn": [loc.x, loc.y, loc.z] if loc else None,
        "frame_ms": {"frames": len(f), "median": pct(f, 50), "p95": pct(f, 95), "p99": pct(f, 99),
                     "mean": sum(f) / len(f) if f else 0.0, "max": max(f) if f else 0.0},
        "cvars": cv,
    }
    unreal.log_warning("MEMPROBE capture begin")
    run(w, "lyud.Gfx")
    for n in ("r.Streaming.PoolSize", "r.ScreenPercentage"):
        run(w, n)  # the console's own readback line, as well as the JSON's
    for cat in ("LogRHI", "LogRenderTargetPool"):
        run(w, "log %s Log" % cat)  # the dumps print at Log verbosity: keep them if a config lowered the category
    run(w, "rhi.DumpMemory")
    run(w, "rhi.DumpResourceMemory all")
    run(w, "r.DumpRenderTargetPoolMemory")
    run(w, "memreport -full")
    unreal.log_warning("MEMPROBE capture end")
    if OUT:
        with open(OUT, "w") as fp:
            json.dump(data, fp, indent=1)
    unreal.log_warning("MEMPROBE frames %d median %.2f ms p95 %.2f ms; pool %d MB; wrote %s" % (
        len(f), data["frame_ms"]["median"], data["frame_ms"]["p95"], cv["r.Streaming.PoolSize"], OUT or "-"))


def tick(dt):
    w = world()
    if not w:
        return
    state["t"] += dt
    t = state["t"]
    if state["phase"] == 0 and t > START:
        state["phase"] = 1
        unreal.log_warning("MEMPROBE level %d (started at %s), spot '%s', settle %.0f s" % (LEVEL, START_AT, SPOT, SETTLE))
        run(w, "lyud.Gfx.Preset %d" % LEVEL)
        run(w, "r.VSync 0")
        run(w, "t.MaxFPS 0")
        for c in SETUP:
            run(w, c)
        run(w, SPOT)
    elif state["phase"] == 1:
        if t > START + SETTLE - FRAMES:
            state["frames"].append(dt * 1000.0)
        if t > START + SETTLE:
            state["phase"] = 2
            capture(w)
            state["end"] = t
    elif state["phase"] == 2 and t > state["end"] + 3.0:
        state["phase"] = 3
        if BENCH:
            unreal.log_warning("MEMPROBE handing over to lyud.Bench %d" % LEVEL)
            run(w, "lyud.Bench %d" % LEVEL)
        else:
            unreal.log_warning("MEMPROBE done")
            run(w, "quit")


unreal.register_slate_post_tick_callback(tick)
