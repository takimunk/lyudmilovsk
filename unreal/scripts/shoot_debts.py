"""Offscreen check shots of the features merged without a Mac look (2026-12-11 night list): no window, no PIE.

  unreal/scripts/shoot_debts.sh                       (runs this in Lvl_Scene01 -game -RenderOffscreen)
  SCENES=kites,garden unreal/scripts/shoot_debts.sh   some only

Scenes: kites (the hero's kite up, the town's kites on a summer Saturday), garden (the allotment bed planted, after 20 and
60 days), winter (the rink, the banya, the ice hole; run it alone with the winter cvars, see the .sh), instruments (the
hall piano's screen, a tune played by itself, the guitar), rounds (a paper round from the kiosk, the postman at his door),
cinema (the Rassvet's screen with today's newsreel), home (the hero's room furnished, then a night's sleep on the bed: the
clock must move), window (a flat's window opened), night (the café at 23:00 and at 07:30, the store at night).
Everything goes through developer mode (Dev.Tp, Dev.Do, the features' lyud.* commands). Prints DEBTSHOT lines;
screenshots debt_<scene>_<n>.png go to Saved/Screenshots/MacEditor (the .sh moves them).
"""
import math
import os

import unreal

SCENES = [s for s in (os.environ.get("SCENES") or "kites,garden,instruments,rounds,cinema,home,window,night").split(",") if s]
st = {"t": 0.0, "i": 0, "t0": 0.0, "wait": 0.0}
STEPS = []


def world():
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_name() == "Lvl_Scene01" and unreal.GameplayStatics.get_player_controller(w, 0):
            return w


def log(msg):
    unreal.log_warning("DEBTSHOT " + msg)


def cmd(w, c):
    unreal.SystemLibrary.execute_console_command(w, c)


def calendar(w):
    for cal in unreal.ObjectIterator(unreal.GameCalendar):
        if cal.get_world() == w:
            return cal


def step(fn, wait=1.0):
    STEPS.append((fn, wait))


def c(line, wait=1.0):
    step(lambda w: cmd(w, line), wait)


def clock(y, mo, d, h, mi, wait=12.0):
    def f(w):
        cal = calendar(w)
        if cal:
            cal.set_now(unreal.DateTime(y, mo, d, h, mi, 0, 0))
        log("clock %04d-%02d-%02d %02d:%02d" % (y, mo, d, h, mi))
    step(f, wait)


def logclock(tag):
    def f(w):
        cal = calendar(w)
        log("%s: clock now %s" % (tag, cal.get_now() if cal else "no calendar"))
    step(f, 0.5)


def look(yaw_off=None, pitch=0.0, yaw=None):
    """Turns the view: yaw absolute, or yaw_off added to the hero's yaw now."""
    def f(w):
        pc = unreal.GameplayStatics.get_player_controller(w, 0)
        r = pc.get_control_rotation()
        y = yaw if yaw is not None else r.yaw + (yaw_off or 0.0)
        pc.set_control_rotation(unreal.Rotator(roll=0, pitch=pitch, yaw=y))
    step(f, 1.5)


def back(d=300.0, up=150.0):
    """Moves the hero (a ghost: no collision) back along the view and up, for a wider look at what is in front."""
    def f(w):
        pc = unreal.GameplayStatics.get_player_controller(w, 0)
        pawn = pc.get_controlled_pawn()
        if hasattr(pawn, "character_movement"):
            pawn.character_movement.set_movement_mode(unreal.MovementMode.MOVE_FLYING)
        pawn.set_actor_enable_collision(False)
        r = pc.get_control_rotation()
        a = math.radians(r.yaw)
        p = pawn.get_actor_location()
        pawn.set_actor_location(unreal.Vector(p.x - math.cos(a) * d, p.y - math.sin(a) * d, p.z + up), False, True)
    step(f, 2.0)


def shot(name):
    def f(w):
        cmd(w, "HighResShot 1600x900 filename=debt_%s" % name)
        log("shot debt_%s" % name)
    step(f, 3.0)


def around(name, pitch=-5.0):
    for k in range(4):
        look(90.0 if k else 0.0, pitch)
        shot("%s_%d" % (name, k))


def measure(name, secs=15.0):
    """Frame times over secs seconds (the view held still) and the process's resident memory: a DEBTSHOT perf line."""
    def f(w):
        st["meas"] = {"name": name, "left": secs, "dts": []}
    step(f, secs + 1.0)

    def g(w):
        m = st.pop("meas_done", None) or {"name": name, "dts": []}
        d = sorted(m["dts"]) or [0.0]
        rss = os.popen("ps -o rss= -p %d" % os.getpid()).read().strip()
        log("perf %s: median %.2f ms, p95 %.2f ms, %d frames, rss %.0f MB" % (
            name, 1000.0 * d[len(d) // 2], 1000.0 * d[int(len(d) * 0.95)], len(m["dts"]), float(rss or 0) / 1024.0))
    step(g, 0.5)


def tp(point, wait=8.0):
    c("Dev.Tp " + point, 3.0)
    c("Walk", wait)


def s_start(w):
    for line in ["EnableCheats", "lyud.Prefetch 0", "r.MotionBlurQuality 0", "t.MaxFPS 0", "lyud.People.TownDrawDistance 6000"]:
        cmd(w, line)
    log("start scenes=%s" % ",".join(SCENES))


step(s_start, 10.0)

for s in SCENES:
    step(lambda w, s=s: log("scene %s" % s), 0.1)
    if s == "kites":
        clock(2027, 6, 12, 15, 0)
        c("lyud.Weather.Preset clear", 2.0)
        tp("kite_beach")
        around("kites_beach", 8.0)
        c("lyud.Kite.Give delta", 2.0)
        c("lyud.Kite.Launch long", 3.0)
        c("lyud.Kite.Reel -1", 6.0)
        c("lyud.Kite.Reel 0", 4.0)
        c("lyud.Kite.State", 1.0)
        around("kites_hero", 25.0)
        c("lyud.Kite.Reel off", 1.0)
    elif s == "garden":
        clock(2027, 5, 8, 10, 0)
        tp("garden_bed")
        c("Dev.Do garden.kit", 4.0)
        c("lyud.Garden.Report", 1.0)
        look(0.0, -35.0)
        shot("garden_1")
        back(250.0, 120.0)
        shot("garden_1w")
        c("lyud.Garden.Grow 480", 8.0)
        c("lyud.Garden.Report", 1.0)
        shot("garden_2w")
        c("lyud.Garden.Grow 960", 8.0)
        c("lyud.Garden.Report", 1.0)
        shot("garden_3w")
    elif s == "winter":
        clock(2027, 1, 23, 12, 30)
        c("Dev.Do winter.report", 1.0)
        tp("winter.rink", 10.0)
        c("lyud.WinterPlay.Ice 18", 6.0)
        clock(2027, 1, 24, 13, 0, 20.0)     # a Sunday: the clock jump puts the town where it would be, skaters on the ice
        c("Dev.Do winter.report", 1.0)
        around("winter_rink", -8.0)
        back(600.0, 300.0)
        look(0.0, -20.0)
        shot("winter_rink_wide")
        tp("winter.banya")
        around("winter_banya", 0.0)
        tp("winter.ice_hole")
        around("winter_icehole", -30.0)
    elif s == "instruments":
        clock(2027, 6, 14, 18, 0)
        c("Dev.Do instruments.hall_piano", 8.0)
        shot("instr_piano_screen")
        c("lyud.Instr auto korobeiniki", 6.0)
        shot("instr_piano_auto")
        c("lyud.Instr close", 2.0)
        look(0.0, 0.0)
        shot("instr_hall")
        c("Dev.Do instruments.guitar", 6.0)
        shot("instr_guitar")
        c("lyud.Instr close", 1.0)
    elif s == "rounds":
        clock(2027, 6, 14, 6, 50)
        tp("rounds.kiosk")
        shot("rounds_kiosk")
        c("lyud.Rounds paper", 6.0)
        c("lyud.Rounds status", 1.0)
        shot("rounds_paper_1")
        step(lambda w: None, 20.0)
        shot("rounds_paper_2")
        c("lyud.Rounds end", 2.0)
        tp("rounds.postman")
        around("rounds_postman", 0.0)
        c("lyud.Rounds post", 6.0)
        c("lyud.Rounds status", 1.0)
        shot("rounds_post_1")
        c("lyud.Rounds end", 1.0)
    elif s == "cinema":
        clock(2027, 6, 12, 15, 10)
        tp("city.p_club2")
        c("lyud.Cinema.Play", 6.0)
        c("lyud.Cinema.Status", 1.0)
        around("cinema", 0.0)
        c("lyud.Cinema.Stop", 1.0)
    elif s == "home":
        clock(2027, 6, 12, 21, 30)
        tp("city.p_home")
        c("lyud.Home.Fill", 3.0)
        c("lyud.Home.Report", 1.0)
        around("home", -8.0)
        logclock("home before sleep")
        c("lyud.City.Do P-HOME/bed", 5.0)
        c("lyud.City.Sleep 7", 25.0)
        logclock("home after sleep")
        shot("home_morning")
    elif s == "window":
        clock(2027, 6, 13, 11, 0)
        c("lyud.City.Go P-RISER1/home_window", 6.0)
        c("Walk", 3.0)
        shot("window_shut")
        c("Dev.Do interiors.window_nearest", 3.0)
        shot("window_open")
        look(180.0, 0.0)
        shot("window_room")
    elif s == "bench_kites":
        clock(2027, 6, 12, 15, 0)
        c("lyud.Weather.Preset clear", 2.0)
        tp("kite_beach", 10.0)
        look(0.0, 15.0)
        measure("kites off a")
        c("lyud.Kite.Test 10", 10.0)
        measure("kites 10 on")
        c("lyud.Kite.Test 0", 6.0)
        measure("kites off b")
    elif s == "bench_rink":
        clock(2027, 1, 23, 12, 30)
        tp("winter.rink", 10.0)
        look(0.0, -10.0)
        c("lyud.WinterPlay.Ice -1", 8.0)
        measure("rink weather ice a")
        c("lyud.WinterPlay.Ice 18", 6.0)
        clock(2027, 1, 24, 13, 0, 20.0)
        c("Dev.Do winter.report", 1.0)
        measure("rink 18 cm skaters")
        c("lyud.WinterPlay.Ice -1", 10.0)
        measure("rink weather ice b")
    elif s == "bench_instr":
        clock(2027, 6, 14, 18, 0)
        c("Dev.Do instruments.hall_piano", 8.0)
        c("lyud.Instr close", 4.0)
        measure("hall piano closed a")
        c("lyud.Instr auto korobeiniki", 4.0)
        measure("hall piano auto")
        c("lyud.Instr close", 4.0)
        measure("hall piano closed b")
    elif s == "night":
        clock(2027, 6, 16, 23, 0)
        tp("city.p_cafe")
        around("night_cafe_2300", -5.0)
        tp("city.p_store")
        around("night_store_2300", -5.0)
        clock(2027, 6, 17, 7, 30)
        tp("city.p_cafe")
        around("night_cafe_0730", -5.0)


def s_end(w):
    log("done")
    cmd(w, "quit")


step(s_end, 1.0)


def tick(dt):
    try:
        _tick(dt)
    except Exception as e:  # noqa: BLE001
        if not st.get("err"):
            st["err"] = 1
            log("tick failed: %s" % e)
            cmd(world(), "quit")


def _tick(dt):
    st["t"] += dt
    m = st.get("meas")
    if m:
        m["dts"].append(dt)
        m["left"] -= dt
        if m["left"] <= 0:
            st["meas_done"] = st.pop("meas")
    w = world()
    if not w or st["t"] < 8.0:
        return
    if st["t"] - st["t0"] < st["wait"] or st["i"] >= len(STEPS):
        return
    fn, wait = STEPS[st["i"]]
    try:
        fn(w)
    except Exception as e:  # noqa: BLE001
        log("step %d failed: %s" % (st["i"] + 1, e))
    st["i"] += 1
    st["t0"] = st["t"]
    st["wait"] = wait


unreal.register_slate_post_tick_callback(tick)
