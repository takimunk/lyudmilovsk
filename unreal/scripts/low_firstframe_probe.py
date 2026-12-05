"""In-game half of unreal/scripts/check_low_firstframe.sh: waits LYUD_LOWCHECK_WAIT seconds (default 20) after the
first tick, then runs r.DumpRenderTargetPoolMemory and lyud.Gfx between "LOWCHECK dump begin/end" log lines, and quits."""
import os
import time

import unreal

WAIT = float(os.environ.get("LYUD_LOWCHECK_WAIT", "20"))
state = {"start": None, "done": False, "handle": None}


def world():
    for w in unreal.ObjectIterator(unreal.World):
        if unreal.GameplayStatics.get_player_controller(w, 0):
            return w
    return None


def tick(_dt):
    if state["done"]:
        return
    now = time.time()
    if state["start"] is None:
        state["start"] = now
        unreal.log_warning("LOWCHECK waiting %.0f s" % WAIT)
    if now - state["start"] < WAIT:
        return
    w = world()
    state["done"] = True
    unreal.log_warning("LOWCHECK dump begin")
    for cmd in ("r.DumpRenderTargetPoolMemory", "lyud.Gfx"):
        unreal.SystemLibrary.execute_console_command(w, cmd)
    unreal.log_warning("LOWCHECK dump end")
    unreal.SystemLibrary.execute_console_command(w, "quit")
    if state["handle"] is not None:
        unreal.unregister_slate_post_tick_callback(state["handle"])


state["handle"] = unreal.register_slate_post_tick_callback(tick)
