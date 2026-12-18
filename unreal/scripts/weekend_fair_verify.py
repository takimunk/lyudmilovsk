"""In-game half of unreal/scripts/weekend_fair_verify.sh (docs/weekend_fair.md, "Checking on the Mac"): Lvl_Scene01 -game
offscreen, no PIE, no window. Two parts, chosen by WFV_PART:

  shots  a Saturday (lyud.City.Weekday sat, lyud.Street.Force wfair_out/wfair_open/fair_rides 1, then wfair_eve 1 for
         the evening), the developer teleports of Content/Dev/teleports/wfair.json (Dev.Tp wfair.*) and a few cameras
         placed from Content/City/funfair.json (the look-out, the games, the rides from the lane); a HighResShot per view
         into WFV_OUT/<name>.png. The rides' clock is the calendar (ALyudFunfair::ClockSeconds), so each ride shot sets
         the clock a little before a go and waits for it to run. Then evening at today's sunset, 21:30, a Wednesday from
         the same spots, and last the hero aboard the chain swing (lyud.Funfair.Ride P-WFAIR-CHAIN/chain_gate).
  bench  run alone (-ueexclusive): the look-out overview on a Saturday at noon with the fair open vs the same spot on a
         Wednesday, WFV_ROUNDS times each (A B A B, one process: docs/benchmark.md, compare only inside a process). Each
         variant settles WFV_SETTLE s, then "stat unit" and a csvprofile run WFV_BENCH_S s while the frame times are
         taken from the Slate tick; the process's RSS and (macOS) physical footprint after each.

Log lines: "WFV ..." (steps), "WFV shot <name> ...", "WFV dump begin <what>" / "WFV dump end" around the console dumps
(lyud.Funfair.Info, lyud.Street.Report, lyud.People.Report, lyud.City.Things), "WFVBENCH <variant> ..." per measurement.
unreal/scripts/weekend_fair_report.py turns the log into the report.
"""
import datetime
import json
import math
import os
import re
import subprocess
import time

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
CONTENT = os.path.join(REPO, "unreal", "Lyudmilovsk", "Content")
PART = os.environ.get("WFV_PART", "shots")
OUT = os.environ.get("WFV_OUT", os.path.join(REPO, "Saved", "WeekendFair", "png"))
RES = os.environ.get("WFV_RES", "1600x900")
ONLY = [s for s in os.environ.get("WFV_SHOTS", "").split(",") if s]
SETTLE = float(os.environ.get("WFV_SETTLE", "30"))
BENCH_S = float(os.environ.get("WFV_BENCH_S", "30"))
ROUNDS = int(os.environ.get("WFV_ROUNDS", "2"))
M = unreal.MathLibrary

# --- the fair's frame (tools/town/weekend_fair.py writes funfair.json in Unreal metres) -------------------------------
FAIR = json.load(open(os.path.join(CONTENT, "City", "funfair.json"), encoding="utf-8"))
K0 = FAIR["frame"]["kerb"]
SEA_YAW = math.radians(FAIR["frame"]["sea_yaw"])
SEA = (math.cos(SEA_YAW), math.sin(SEA_YAW))
ALONG = (-SEA[1], SEA[0])
RIDES = {r["id"]: r for r in FAIR["rides"]}
PROPS = {}
for _p in FAIR["props"]:
    PROPS.setdefault(_p["kind"], _p)


def W(a, i, dz=0.0):
    """Fair frame (a metres north along the kerb, i metres inland, dz over the paving) -> Unreal cm."""
    return ((K0[0] + a * ALONG[0] - i * SEA[0]) * 100.0, (K0[1] + a * ALONG[1] - i * SEA[1]) * 100.0, (K0[2] + dz) * 100.0)


def UE(p, dz=0.0):
    """Unreal metres (funfair.json, extra_places.json) -> cm."""
    return (p[0] * 100.0, p[1] * 100.0, (p[2] + dz) * 100.0)


def look_out():
    """P-WFAIR-LOOK, the kerb at the fair's north end (tools/city/extra_places.json, Unreal metres)."""
    try:
        ex = json.load(open(os.path.join(REPO, "tools", "city", "extra_places.json"), encoding="utf-8"))
        for e in ex["places"]:
            if e["id"] == "P-WFAIR-LOOK":
                return e["front"]
    except (OSError, KeyError, ValueError):
        pass
    a, i = 58.0, 1.3
    return [K0[0] + a * ALONG[0] - i * SEA[0], K0[1] + a * ALONG[1] - i * SEA[1], K0[2]]


LOOK = look_out()


def facing(prop, back, up=1.7, at_up=1.2):
    """A camera `back` metres before a prop (its yaw is the way it faces), looking at it."""
    p = PROPS.get(prop)
    if not p:
        return None
    y = math.radians(p["yaw"])
    a = p["at"]
    return ((a[0] + back * math.cos(y), a[1] + back * math.sin(y), a[2] + up), (a[0], a[1], a[2] + at_up))


def ride_from_lane(rid, dist, up=2.2, side=0.0):
    """A camera `dist` metres seaward of a ride (from the lane) and `side` metres north, looking at its crown."""
    r = RIDES[rid]
    a = r["at"]
    return ((a[0] + dist * SEA[0] + side * ALONG[0], a[1] + dist * SEA[1] + side * ALONG[1], a[2] + up),
            (a[0], a[1], a[2] + 3.0))


CHAIN_LANE = ride_from_lane("chain", 17.0, side=-8.0)     # south of the axis: the cans' booth is not in the way
# the overview: from the look-out down the lane to the middle of the tents
OVERVIEW = ((LOOK[0], LOOK[1], LOOK[2] + 1.7), tuple(c / 100.0 for c in W(-5.0, 14.0, 1.0)))
TENTS = (tuple(c / 100.0 for c in W(-58.0, 16.5, 1.7)), tuple(c / 100.0 for c in W(-5.0, 9.6, 1.4)))

st = {"t": 0.0, "plan": None, "step": 0, "frames": None, "last": None, "res": []}


# --- helpers -----------------------------------------------------------------------------------------------------------
def log(msg):
    unreal.log_warning("WFV " + msg)


def world():
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_name() == "Lvl_Scene01" and unreal.GameplayStatics.get_player_pawn(w, 0):
            return w
    return None


def cmd(w, c):
    unreal.SystemLibrary.execute_console_command(w, c)


def dump(w, what, cmds):
    log("dump begin " + what)
    for c in cmds:
        cmd(w, c)
    log("dump end " + what)


def calendar(w):
    for cal in unreal.ObjectIterator(unreal.GameCalendar):
        if cal.get_world() == w:
            return cal
    return None


def now_py(w):
    b = calendar(w).now()
    return datetime.datetime(M.get_year(b), M.get_month(b), M.get_day(b), M.get_hour(b), M.get_minute(b),
                             M.get_second(b), M.get_millisecond(b) * 1000)


def start_py(w):
    s = calendar(w).get_editor_property("start_date")
    return datetime.datetime(M.get_year(s), M.get_month(s), M.get_day(s), M.get_hour(s), M.get_minute(s), M.get_second(s))


def set_clock(w, hour, ride=None, phase=None):
    """Today at `hour` (float hours); with a ride, moved on (< one period) until the ride's cycle is at `phase` s
    (ALyudFunfair::ClockSeconds: seconds since UGameCalendar::StartDate; FunfairModel.h Phase)."""
    cal = calendar(w)
    if not cal:
        log("no calendar")
        return
    d = now_py(w)
    when = datetime.datetime(d.year, d.month, d.day) + datetime.timedelta(hours=hour)
    if ride:
        run, stand, off = RIDES[ride]["cycle"]
        period = run + stand
        t = (when - start_py(w)).total_seconds()
        when += datetime.timedelta(seconds=(phase - (t - off)) % period)
    cal.set_now(unreal.DateTime(when.year, when.month, when.day, when.hour, when.minute, when.second,
                                when.microsecond // 1000))
    log("clock %s%s" % (when.strftime("%a %Y-%m-%d %H:%M:%S"), " (%s at %.0f s of its cycle)" % (ride, phase) if ride else ""))


def sunset_hour(d, lat=54.96, lon=20.40, tz=2.0):
    """Local sunset (hours, UTC+2 as LyudEphemeris::TownSunTimes) by the almanac's sunrise equation (zenith 90.833)."""
    n = d.timetuple().tm_yday
    lng_h = lon / 15.0
    t = n + (18.0 - lng_h) / 24.0
    m = 0.9856 * t - 3.289
    rad = math.radians
    lon_sun = (m + 1.916 * math.sin(rad(m)) + 0.020 * math.sin(rad(2 * m)) + 282.634) % 360.0
    ra = math.degrees(math.atan(0.91764 * math.tan(rad(lon_sun)))) % 360.0
    ra = (ra + (math.floor(lon_sun / 90.0) * 90.0 - math.floor(ra / 90.0) * 90.0)) / 15.0
    sin_dec = 0.39782 * math.sin(rad(lon_sun))
    cos_dec = math.cos(math.asin(sin_dec))
    cos_h = (math.cos(rad(90.833)) - sin_dec * math.sin(rad(lat))) / (cos_dec * math.cos(rad(lat)))
    if cos_h < -1.0 or cos_h > 1.0:
        return 17.0
    h = math.degrees(math.acos(cos_h)) / 15.0
    ut = (h + ra - 0.06571 * t - 6.622 - lng_h) % 24.0
    return (ut + tz) % 24.0


def pawn_of(w):
    return unreal.GameplayStatics.get_player_controller(w, 0).get_controlled_pawn()


def walk(w):
    """Back on the feet after a placed camera (Dev.Tp then lands him on the ground)."""
    pawn = pawn_of(w)
    if hasattr(pawn, "character_movement"):
        pawn.character_movement.set_movement_mode(unreal.MovementMode.MOVE_WALKING)
    pawn.set_actor_enable_collision(True)


def place(w, cam_m, tgt_m):
    """The view at cam (Unreal metres) looking at tgt: the pawn flies there (as test_public_spaces.py)."""
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    pawn = pc.get_controlled_pawn()
    if hasattr(pawn, "character_movement"):
        pawn.character_movement.set_movement_mode(unreal.MovementMode.MOVE_FLYING)
    a = [c * 100.0 for c in cam_m]
    b = [c * 100.0 for c in tgt_m]
    eye = 0.0
    cam_comp = pawn.get_component_by_class(unreal.CameraComponent)
    if cam_comp:
        eye = cam_comp.get_world_location().z - pawn.get_actor_location().z
    pawn.set_actor_enable_collision(False)
    pawn.set_actor_location(unreal.Vector(a[0], a[1], a[2] - eye), False, True)
    dx, dy, dz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
    pc.set_control_rotation(unreal.Rotator(roll=0, pitch=math.degrees(math.atan2(dz, math.hypot(dx, dy))),
                                           yaw=math.degrees(math.atan2(dy, dx))))


def look_down(w):
    """Aboard: the view a little down, over the chairs and the lane."""
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-12.0, yaw=pc.get_control_rotation().yaw))


def tp(w, point):
    walk(w)
    cmd(w, "Dev.Tp " + point)


def shot(w, name, what):
    """FUNFAIR state, then the picture (the report pairs the FUNFAIR lines before a WFV shot line with it)."""
    cmd(w, "lyud.Funfair.Info")
    pawn = pawn_of(w)
    d = now_py(w)
    where = pawn.get_actor_location() if pawn else "-"
    log("shot %s at %s, %s, pawn %s: %s" % (name, d.strftime("%a %H:%M:%S"), d.strftime("%Y-%m-%d"), where, what))
    cmd(w, "HighResShot %s filename=%s/%s.png" % (RES, OUT, name))


def saturday(w, eve=0):
    cmd(w, "lyud.City.Weekday sat")
    for c, v in (("wfair_out", 1), ("wfair_open", 1), ("fair_rides", 1), ("wfair_eve", eve)):
        cmd(w, "lyud.Street.Force %s %d" % (c, v))


def wednesday(w):
    cmd(w, "lyud.City.Weekday wed")
    cmd(w, "lyud.Street.Auto")
    cmd(w, "lyud.Street.Replan")


# --- the shots ---------------------------------------------------------------------------------------------------------
def shots_plan():
    out = []
    t = [12.0]                    # the plan's clock (s of the Slate tick since the pawn appeared)

    def add(wait, f):
        out.append((t[0], f))
        t[0] += wait

    def want(name):
        return not ONLY or name in ONLY

    def view(name, how, hour, wait, what, ride=None, phase=None):
        """One shot: placed (a camera pair) or teleported (a wfair.json id); the clock set after the teleport (Dev.Tp
        sets its point's time of day); hour None: the clock runs on (a second view of the same go)."""
        if not want(name):
            return

        def go(w):
            if isinstance(how, str):
                keep = calendar(w).now()
                tp(w, how)
                if hour is None:
                    calendar(w).set_now(keep)
            else:
                place(w, how[0], how[1])
            if hour is not None:
                set_clock(w, hour, ride, phase)
        add(wait, go)
        add(2.0, lambda w: shot(w, name, what))

    eve = {}

    def at_sunset(w):
        eve["h"] = sunset_hour(now_py(w).date())
        log("sunset %.2f" % eve["h"])

    # Saturday noon, the fair open; the people need a while to come to it
    add(1.0, lambda w: [cmd(w, c) for c in ("t.MaxFPS 0", "lyud.Weather.Preset clear", "Inventory.Equip none")])
    add(1.0, lambda w: saturday(w))
    add(1.0, lambda w: tp(w, "wfair.lane"))
    add(45.0, lambda w: set_clock(w, 12.0))
    noon = ["lyud.Funfair.Info", "lyud.Street.Report", "lyud.City.Things", "lyud.People.Report"]
    add(2.0, lambda w: dump(w, "saturday noon", noon))
    view("day_overview", OVERVIEW, 12.0, 8.0, "the fair from the look-out at noon")
    view("day_lane", "wfair.lane", 12.0, 6.0, "down the lane from its south end")
    view("tents", TENTS, 12.0, 6.0, "the five tents and their sellers from the lane")
    view("tent_apples", "wfair.apples", 12.0, 6.0, "the toffee apples' tent, its seller and queue")
    view("cash", "wfair.cash", 12.0, 6.0, "the cash booth and the poster")
    # the rides: the clock 15 s (chain) / 10 s (boats) before a go, the shot ~40 s into it
    view("chain_running", CHAIN_LANE, 12.0 + 20 / 60.0, 55.0, "the chain swing at speed, from the lane",
         "chain", 165.0)
    view("chain_gate", "wfair.chain", None, 0.5, "the chain swing from its gate, same go")
    view("boats", "wfair.boats", 12.0 + 30 / 60.0, 55.0, "the swing boats swinging", "boats", 140.0)
    view("boats_lane", ride_from_lane("boats", 12.0, 1.8), None, 0.5, "the swing boats from the lane, same go")
    cans, luck = facing("cans_booth", 5.0), facing("luck_booth", 5.0)
    if cans:
        view("cans", cans, 12.5, 6.0, "tin can alley")
    if luck:
        view("luck", luck, 12.5, 6.0, "the wheel of luck")
    view("organ", "wfair.organ", 12.5, 6.0, "the barrel organ and its listeners")
    view("hoopla", "wfair.rings", 12.5, 6.0, "the hoopla and its barker")
    view("table", "wfair.table", 13.0, 6.0, "the long table by the tea tent")

    def go_evening(w, how, dm):
        if isinstance(how, str):
            tp(w, how)
        else:
            place(w, *how)
        set_clock(w, eve.get("h", 17.0) + dm / 60.0)

    # the evening: wfair_eve on at today's sunset; the bulbs fade up over ~20 s
    add(0.5, at_sunset)
    add(0.5, lambda w: saturday(w, eve=1))
    for name, how, dm, wait, what in (
            ("evening_overview", OVERVIEW, 0, 30.0, "the fair lit at sunset from the look-out"),
            ("evening_lane", "wfair.evening", 4, 6.0, "down the lane under the bulbs, sunset"),
            ("evening_close", "wfair.apples", 6, 6.0, "a tent's counter under its warm light, sunset"),
            ("evening_chain", CHAIN_LANE, 8, 6.0, "the chain swing's lamps at sunset")):
        if want(name):
            add(wait, lambda w, how=how, dm=dm: go_evening(w, how, dm))
            add(2.0, lambda w, name=name, what=what: shot(w, name, what))
    add(2.0, lambda w: dump(w, "saturday sunset", ["lyud.Funfair.Info", "lyud.Street.Report"]))
    view("night_overview", OVERVIEW, 21.5, 10.0, "the fair at 21:30 from the look-out")
    view("night_lane", "wfair.evening", 21.5, 6.0, "the lane at 21:30")
    view("night_table", "wfair.table", 21.5, 6.0, "the long table at 21:30")
    add(2.0, lambda w: dump(w, "saturday night", ["lyud.Funfair.Info", "lyud.Street.Report"]))

    # a Wednesday from the same spots: nothing there
    add(1.0, lambda w: wednesday(w))
    add(15.0, lambda w: (tp(w, "wfair.lane"), set_clock(w, 12.0)))
    view("wed_overview", OVERVIEW, 12.0, 8.0, "Wednesday noon from the look-out: no fair")
    view("wed_lane", "wfair.lane", 12.0, 6.0, "Wednesday noon down the lane")
    add(2.0, lambda w: dump(w, "wednesday noon", ["lyud.Funfair.Info", "lyud.Street.Report", "lyud.City.Things"]))

    # Saturday again: the hero aboard the chain swing (a ticket, the gate ~32 s before the go, the shot ~45 s into it)
    if want("chain_aboard"):
        add(6.0, lambda w: saturday(w))          # the street hands the forced conditions out within a few seconds
        add(1.0, lambda w: cmd(w, "Inventory.Give fair_ticket 2"))
        add(8.0, lambda w: (tp(w, "wfair.chain"), set_clock(w, 12.0, "chain", 140.0)))
        add(2.0, lambda w: (log("asking for a go"), cmd(w, "lyud.Funfair.Ride P-WFAIR-CHAIN/chain_gate")))
        add(75.0, lambda w: (dump(w, "aboard, before the go", ["lyud.Funfair.Info"]), look_down(w)))
        add(6.0, lambda w: shot(w, "chain_aboard", "the hero aboard the chain swing, ~45 s into the go"))
        add(2.0, lambda w: shot(w, "chain_aboard2", "the hero aboard, 6 s later"))
        add(2.0, lambda w: dump(w, "aboard, in the go", ["lyud.Funfair.Info"]))
    add(3.0, lambda w: log("done"))
    add(1.0, lambda w: cmd(w, "quit"))
    return out


# --- the bench ---------------------------------------------------------------------------------------------------------
def rss_mb():
    try:
        return int(subprocess.check_output(["ps", "-o", "rss=", "-p", str(os.getpid())]).strip()) / 1024.0
    except (OSError, ValueError, subprocess.CalledProcessError):
        return -1.0


def footprint_mb():
    """macOS physical footprint (as tools/bench_mem.sh samples it from outside); -1 where there is no footprint(1)."""
    try:
        txt = subprocess.check_output(["footprint", "-f", "bytes", "-p", str(os.getpid())], stderr=subprocess.DEVNULL,
                                      timeout=20).decode("utf-8", "ignore")
    except (OSError, subprocess.CalledProcessError, subprocess.TimeoutExpired):
        return -1.0
    m = re.search(r"phys_footprint:\s*([0-9,]+)", txt)
    return int(m.group(1).replace(",", "")) / 1048576.0 if m else -1.0


def pct(xs, p):
    s = sorted(xs)
    return s[min(len(s) - 1, int(p / 100.0 * len(s)))] if s else 0.0


def bench_start(w, name):
    st["cur"] = name
    st["frames"] = []
    cmd(w, "csvprofile start")
    log("bench %s: measuring %.0f s" % (name, BENCH_S))


def bench_stop(w, rnd):
    cmd(w, "csvprofile stop")
    f = st["frames"] or [0.0]
    st["frames"] = None
    rss, fp = rss_mb(), footprint_mb()
    unreal.log_warning("WFVBENCH %s round %d: %d frames, mean %.2f ms, median %.2f ms, p95 %.2f ms, p99 %.2f ms, "
                       "worst %.2f ms, rss %.0f MB, footprint %.0f MB" % (
                           st["cur"], rnd, len(f), sum(f) / len(f), pct(f, 50), pct(f, 95), pct(f, 99), max(f), rss, fp))


def bench_plan():
    out = []
    t = [12.0]

    def add(wait, f):
        out.append((t[0], f))
        t[0] += wait

    def cvars(w):
        for n in ("r.ScreenPercentage", "sg.ViewDistanceQuality", "sg.ShadowQuality", "sg.GlobalIlluminationQuality",
                  "sg.FoliageQuality", "sg.EffectsQuality", "lyud.Gfx.Governor"):
            log("cvar %s = %s" % (n, unreal.SystemLibrary.get_console_variable_float_value(n)))

    add(1.0, lambda w: [cmd(w, c) for c in ("t.MaxFPS 0", "lyud.Weather.Preset clear", "Inventory.Equip none")])
    add(1.0, cvars)
    add(1.0, lambda w: cmd(w, "stat unit"))
    for rnd in range(1, ROUNDS + 1):
        for name, day in (("saturday_fair", saturday), ("wednesday", wednesday)):
            # the same spot, noon, the chain swing's go starting 20 s in (it turns through the measurement on Saturday)
            add(1.0, lambda w, day=day: day(w))
            add(SETTLE, lambda w: (place(w, *OVERVIEW), set_clock(w, 12.0, "chain", 160.0)))
            add(BENCH_S, lambda w, n=name: bench_start(w, n))
            add(2.0, lambda w, r=rnd: bench_stop(w, r))
            add(1.0, lambda w, n=name: dump(w, "bench " + n, ["lyud.Funfair.Info"]))
    add(1.0, lambda w: log("done"))
    add(1.0, lambda w: cmd(w, "quit"))
    return out


# --- the tick ----------------------------------------------------------------------------------------------------------
def tick(dt):
    now = time.perf_counter()
    if st["frames"] is not None and st["last"] is not None:
        st["frames"].append((now - st["last"]) * 1000.0)
    st["last"] = now
    w = world()
    if not w:
        return
    st["t"] += min(dt, 0.25)
    if st["plan"] is None:
        os.makedirs(OUT, exist_ok=True)
        st["plan"] = bench_plan() if PART == "bench" else shots_plan()
        log("part %s, %d steps, about %.0f s" % (PART, len(st["plan"]), st["plan"][-1][0]))
    plan = st["plan"]
    while st["step"] < len(plan) and st["t"] > plan[st["step"]][0]:
        try:
            plan[st["step"]][1](w)
        except Exception as e:  # noqa: BLE001
            unreal.log_error("WFV step %d raised %s" % (st["step"], e))
        st["step"] += 1


unreal.register_slate_post_tick_callback(tick)
