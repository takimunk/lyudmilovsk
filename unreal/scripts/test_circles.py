"""Offscreen look at the hero's side of the circles' meetings (docs/circles.md), run by test_circles.sh.

Knitters: Dev.Tp circle_knitters, lyud.Circles meet, wait for them to gather, the hero walks up (the E prompt),
lyud.Circles report / invite / visit. Choir: Dev.Tp circle_choir, meet, and every member's distance to the nearest
stage chair of P-HALL-CHOIR. CIRCLETEST lines in the log; screenshots ("shot showui", the prompt is Slate) are named
in CIRCLETEST shot lines in the order taken.

  UnrealEditor <uproject> /Game/Scene01/Lvl_Scene01 -game -RenderOffscreen ... "-ExecCmds=py unreal/scripts/test_circles.py [warmup s]"
"""
import json
import math
import os
import sys

import unreal

WARMUP = float(sys.argv[1]) if len(sys.argv) > 1 else 40.0
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PEOPLE = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "PeopleData")
st = {"t": 0.0, "i": 0, "t0": 0.0, "wait": 0.0}


def log(msg):
    unreal.log_warning("CIRCLETEST " + msg)


def world():
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_name() == "Lvl_Scene01" and unreal.GameplayStatics.get_player_controller(w, 0):
            return w
    return None


def cmd(w, c):
    log("cmd " + c)
    unreal.SystemLibrary.execute_console_command(w, c)


def records(w):
    life = unreal.PeopleLifeSubsystem.get_people_life(w)
    out = []
    for i in range(life.num_people()):
        r = life.get_person(i)
        if isinstance(r, tuple):
            r = r[1] if r[0] else None
        if r:
            out.append(r)
    return out


def circle(cid):
    with open(os.path.join(PEOPLE, "circles.json")) as f:
        for c in json.load(f)["circles"]:
            if c["id"] == cid:
                return c
    return None


def seats(place_id):
    with open(os.path.join(PEOPLE, "town_places.json")) as f:
        data = json.load(f)
    found = []

    def walk(o):
        if isinstance(o, dict):
            if o.get("id") == place_id:
                found.append(o)
                return
            for v in o.values():
                walk(v)
        elif isinstance(o, list):
            for v in o:
                walk(v)

    walk(data)
    if not found:
        return []
    return [(s["pos"][0] * 100.0, s["pos"][1] * 100.0, s["pos"][2] * 100.0, s.get("yaw", 0.0)) for s in found[0].get("slots", [])]   # town_places.json: UE metres


def say(r):
    return "%s act=%s place=%s pose=%s state=%s at (%.0f %.0f %.0f)" % (
        r.key, getattr(r, "activity", "?"), getattr(r, "place", "?"), str(getattr(r, "pose", "?")).split(".")[-1],
        str(getattr(r, "state", "?")).split(".")[-1], r.location.x, r.location.y, r.location.z)


def members(w, cid):
    c = circle(cid)
    keys = set(c["members"]) if c else set()
    return c, [r for r in records(w) if r.key in keys]


def always_tick(w):
    for a in unreal.ObjectIterator(unreal.NpcBody):
        if a.get_world() != w or a.get_name().startswith("Default__"):
            continue
        try:
            a.root_component.set_editor_property("visibility_based_anim_tick_option",
                                                 unreal.VisibilityBasedAnimTickOption.ALWAYS_TICK_POSE_AND_REFRESH_BONES)
        except Exception:  # noqa: BLE001
            pass


def report_members(w, cid, tag):
    c, rs = members(w, cid)
    there = [r for r in rs if getattr(r, "place", "") == c["place"]]
    log("%s %s: %d members, %d at %s" % (tag, cid, len(rs), len(there), c["place"]))
    for r in rs:
        log("  " + say(r))
    return c, rs, there


def hero_to(w, there, dist=300.0, up=0.0):
    """The hero on his feet dist cm from the middle of the members there, facing them."""
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    pawn = pc.get_controlled_pawn()
    hero = pawn.get_actor_location()
    xs = [r.location for r in there]
    mid = unreal.Vector(sum(v.x for v in xs) / len(xs), sum(v.y for v in xs) / len(xs), sum(v.z for v in xs) / len(xs))
    dx, dy = hero.x - mid.x, hero.y - mid.y
    d = math.hypot(dx, dy) or 1.0
    at = unreal.Vector(mid.x + dx / d * dist, mid.y + dy / d * dist, mid.z + 100.0 + up)
    pawn.set_actor_location(at, False, True)
    pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-8.0, yaw=math.degrees(math.atan2(mid.y - at.y, mid.x - at.x))))
    log("hero at (%.0f %.0f %.0f), %.1f m from the middle (%.0f %.0f %.0f)" % (at.x, at.y, at.z, dist / 100.0, mid.x, mid.y, mid.z))


def hero_near(w, loc, dist, up=100.0, frm=None):
    """The hero on his feet dist cm from loc (on the side of frm, else of where he is), facing it."""
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    pawn = pc.get_controlled_pawn()
    f = frm or pawn.get_actor_location()
    dx, dy = f.x - loc.x, f.y - loc.y
    d = math.hypot(dx, dy) or 1.0
    at = unreal.Vector(loc.x + dx / d * dist, loc.y + dy / d * dist, loc.z + up)
    pawn.set_actor_location(at, False, True)
    pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-10.0, yaw=math.degrees(math.atan2(loc.y - at.y, loc.x - at.x))))
    log("hero at (%.0f %.0f %.0f), %.1f m from (%.0f %.0f %.0f)" % (at.x, at.y, at.z, dist / 100.0, loc.x, loc.y, loc.z))


def shot(w, name):
    log("shot %s" % name)
    cmd(w, "shot showui")


STEPS = []


def step(fn, wait=1.0):
    STEPS.append((fn, wait))


def s_start(w):
    for c in ["lyud.Language en", "lyud.Prefetch 0", "r.MotionBlurQuality 0", "t.MaxFPS 0", "lyud.Weather.Preset clear"]:
        cmd(w, c)


# --- the knitters ------------------------------------------------------------------------------------------------------
step(s_start, 2.0)
step(lambda w: cmd(w, "Dev.Tp circle_knitters"), 15.0)
step(lambda w: cmd(w, "lyud.Circles report"), 2.0)
step(lambda w: cmd(w, "lyud.Circles meet"), 45.0)
step(lambda w: report_members(w, "knitters", "knitters t+45"), 45.0)


def s_knit_walk(w):
    always_tick(w)
    c, rs, there = report_members(w, "knitters", "knitters t+90")
    st["knit_there"] = len(there)
    if not there:
        return
    span = max(math.hypot(a.location.x - b.location.x, a.location.y - b.location.y) for a in there for b in there)
    log("knitters: %d there, %.1f m between the two farthest" % (len(there), span / 100.0))
    # the hero on his feet 2.5 m from the member nearest to where the teleport left him, facing her
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    hero = pc.get_controlled_pawn().get_actor_location()
    r = min(there, key=lambda r: math.hypot(r.location.x - hero.x, r.location.y - hero.y))
    hero_near(w, r.location, 250.0)
    log("hero by %s" % r.key)


step(s_knit_walk, 8.0)
step(lambda w: cmd(w, "lyud.Circles report"), 2.0)
step(lambda w: shot(w, "knitters_prompt"), 3.0)
step(lambda w: cmd(w, "lyud.Circles invite"), 2.0)
step(lambda w: cmd(w, "lyud.Circles visit"), 3.0)
step(lambda w: shot(w, "knitters_visit"), 3.0)


# --- the choir ---------------------------------------------------------------------------------------------------------
step(lambda w: cmd(w, "Dev.Tp circle_choir"), 15.0)
step(lambda w: cmd(w, "lyud.Circles meet"), 60.0)


def s_choir(w, tag, last=False):
    always_tick(w)
    c, rs, there = report_members(w, "choir", tag)
    chairs = seats(c["place"])
    seated, used = 0, {}
    for r in there:
        best, bi = 1e9, -1
        for i, ch in enumerate(chairs):
            d = math.hypot(r.location.x - ch[0], r.location.y - ch[1])
            if d < best:
                best, bi = d, i
        near = best < 40.0
        seated += 1 if near else 0
        if near:
            used.setdefault(bi, []).append(r.key)
        if last or near:
            log("  choir %s: nearest chair %d at %.2f m, dz %.0f cm%s" % (
                r.key, bi, best / 100.0, r.location.z - chairs[bi][2], "" if near else " NOT AT A CHAIR"))
    shared = {k: v for k, v in used.items() if len(v) > 1}
    log("choir %s: %d of %d there within 0.4 m of a stage chair (%d chairs)%s" % (
        tag, seated, len(there), len(chairs), (" SHARED CHAIRS %s" % shared) if shared else ""))
    if last and chairs:
        mx = sum(ch[0] for ch in chairs) / len(chairs)
        my = sum(ch[1] for ch in chairs) / len(chairs)
        mz = sum(ch[2] for ch in chairs) / len(chairs)
        yaw = math.radians(chairs[0][3])
        mid = unreal.Vector(mx, my, mz)
        hero_near(w, mid, 550.0, 120.0, unreal.Vector(mx + math.cos(yaw) * 1000.0, my + math.sin(yaw) * 1000.0, mz))


step(lambda w: s_choir(w, "t+60"), 60.0)
for _m in range(2, 9):
    step(lambda w, _m=_m: s_choir(w, "t+%d" % (_m * 60)), 60.0)
step(lambda w: s_choir(w, "t+540", True), 8.0)
step(lambda w: cmd(w, "lyud.Circles report"), 2.0)
step(lambda w: shot(w, "choir_stage"), 4.0)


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
            w = world()
            if w:
                cmd(w, "quit")


def _tick(dt):
    st["t"] += min(dt, 1.0)
    w = world()
    if not w or st["t"] < WARMUP:
        return
    if st["t"] - st["t0"] < st["wait"] or st["i"] >= len(STEPS):
        return
    fn, wait = STEPS[st["i"]]
    st["i"] += 1
    st["t0"], st["wait"] = st["t"], wait
    fn(w)


unreal.register_slate_post_tick_callback(tick)
