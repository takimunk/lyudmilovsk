"""Offscreen engine run of an interact list (docs/interact_run.md): waits for the town to come up, then hands the list to the
game's own driver, lyud.Run.Interact (Private/Dev/LyudInteractRun.cpp), which walks the hero from item to item, logs an
"InteractRun: <item> PASS|FAIL|SKIP <reason>" line per item, writes Saved/InteractRun/<run>/<item>.png and quits when done.

  UnrealEditor <uproject> /Game/Scene01/Lvl_Scene01 -game -RenderOffscreen ... "-ExecCmds=py unreal/scripts/test_interact_run.py <list> [warmup s] [only] [empty|bag]"
unreal/scripts/test_interact_run.sh runs it, copies the log and builds the page (tools/interact_run_report.py).
"""
import sys

import unreal

LIST = sys.argv[1] if len(sys.argv) > 1 else "Dev/interact_run/run_a.json"
WARMUP = float(sys.argv[2]) if len(sys.argv) > 2 else 45.0
ONLY = sys.argv[3] if len(sys.argv) > 3 and sys.argv[3] not in ("", "-", "all") else ""
HAND = sys.argv[4] if len(sys.argv) > 4 and sys.argv[4] in ("empty", "bag") else ""
state = {"t": 0.0, "sent": False}


def world():
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_name() == "Lvl_Scene01" and unreal.GameplayStatics.get_player_pawn(w, 0):
            return w
    return None


def tick(dt):
    if state["sent"]:
        return
    w = world()
    if not w:
        return
    state["t"] += min(dt, 0.25)
    if state["t"] < WARMUP:
        return
    state["sent"] = True
    cmd = "lyud.Run.Interact %s%s%s quit" % (LIST, (" only=" + ONLY) if ONLY else "", (" hand=" + HAND) if HAND else "")
    unreal.log_warning("InteractRun: py %s" % cmd)
    unreal.SystemLibrary.execute_console_command(w, cmd)


unreal.register_slate_post_tick_callback(tick)
