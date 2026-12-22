"""Frame time of a crowd with variants, in one -game process (people_perf.sh): the hero stands at a spot, the people
settle, then each variant's console commands run in turn, ROUNDS times, and PERF lines log the frame times (ms) over
MEASURE seconds after WAIT seconds.

  PERF_SETUP   ';'-separated commands once at the start (e.g. "Dev.TpAt 1634 91290;lyud.Festival.Go sun_day zenith")
  PERF_VARIANTS  "name=cmd;cmd|name=cmd" (default pool=lyud.People.OwnBodies 0|own=lyud.People.OwnBodies 1)
  PERF_ROUNDS (2), PERF_WAIT (15), PERF_MEASURE (25), PERF_SETTLE (60), PERF_WARMUP (60)
"""
import os
import statistics

import unreal

SETUP = [c for c in os.environ.get("PERF_SETUP", "").split(";") if c]
VARIANTS = []
for part in os.environ.get("PERF_VARIANTS", "pool=lyud.People.OwnBodies 0|own=lyud.People.OwnBodies 1").split("|"):
    name, _, cmds = part.partition("=")
    VARIANTS.append((name, [c for c in cmds.split(";") if c]))
ROUNDS = int(os.environ.get("PERF_ROUNDS", "2"))
WAIT = float(os.environ.get("PERF_WAIT", "15"))
MEASURE = float(os.environ.get("PERF_MEASURE", "25"))
SETTLE = float(os.environ.get("PERF_SETTLE", "60"))
WARMUP = float(os.environ.get("PERF_WARMUP", "60"))

st = {"t": 0.0, "phase": "warmup", "t0": 0.0, "i": 0, "dts": [], "res": {}}
plan = []
for r in range(ROUNDS):
    for v in VARIANTS:
        plan.append(v)


def world():
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_name() == "Lvl_Scene01" and unreal.GameplayStatics.get_player_controller(w, 0):
            return w


def census(w):
    """Drawn bodies: all, and of them on the townsfolk's own models (Humans/Town)."""
    n = own = 0
    for a in unreal.ObjectIterator(unreal.NpcBody):
        if a.get_world() != w or a.get_name().startswith("Default__") or a.get_editor_property("hidden"):
            continue
        m = a.get_component_by_class(unreal.SkeletalMeshComponent)
        if not m or not m.is_visible():
            continue
        n += 1
        sk = m.get_skeletal_mesh_asset() if hasattr(m, "get_skeletal_mesh_asset") else m.skeletal_mesh
        if sk and "/Town/" in sk.get_path_name():
            own += 1
    return n, own


def cmd(w, c):
    unreal.SystemLibrary.execute_console_command(w, c)


def log(s):
    unreal.log_warning("PERF " + s)


def tick(dt):
    st["t"] += dt
    w = world()
    if not w:
        return
    ph = st["phase"]
    if ph == "warmup":
        if st["t"] >= WARMUP:
            for c in ["lyud.Animals.IgnorePlayer 1"] + SETUP:
                cmd(w, c)
            log("setup done")
            st["phase"], st["t0"] = "settle", st["t"]
    elif ph == "settle":
        if st["t"] - st["t0"] >= SETTLE:
            st["phase"] = "next"
    elif ph == "next":
        if st["i"] >= len(plan):
            for name, _ in VARIANTS:
                a = st["res"].get(name, [])
                if a:
                    log("SUMMARY %s median %.2f mean %.2f p95 %.2f ms (%d frames)" % (
                        name, statistics.median(a), statistics.mean(a), sorted(a)[int(len(a) * 0.95)], len(a)))
            log("done")
            cmd(w, "quit")
            st["phase"] = "end"
            return
        name, cmds = plan[st["i"]]
        for c in cmds:
            cmd(w, c)
        log("variant %s (%s)" % (name, "; ".join(cmds)))
        st["phase"], st["t0"], st["dts"] = "wait", st["t"], []
    elif ph == "wait":
        if st["t"] - st["t0"] >= WAIT:
            log("%s drawn %d, own models %d" % ((plan[st["i"]][0],) + census(w)))
            st["phase"], st["t0"] = "measure", st["t"]
    elif ph == "measure":
        st["dts"].append(dt * 1000.0)
        if st["t"] - st["t0"] >= MEASURE:
            name = plan[st["i"]][0]
            a = st["dts"][5:]
            st["res"].setdefault(name, []).extend(a)
            log("%s round median %.2f mean %.2f p95 %.2f ms (%d frames)" % (
                name, statistics.median(a), statistics.mean(a), sorted(a)[int(len(a) * 0.95)], len(a)))
            st["i"] += 1
            st["phase"] = "next"


unreal.register_slate_post_tick_callback(tick)
