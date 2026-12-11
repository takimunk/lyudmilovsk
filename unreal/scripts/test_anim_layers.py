"""Offscreen check of what the game layers over the A_Human_* clips (docs/characters.md "Clips"), no window, no PIE:

  unreal/scripts/test_anim_layers.sh  (runs this in Lvl_Scene01 -game -RenderOffscreen)

1. manners: for each manner (manners.json, the boat's sail_* aside) `lyud.People.Manner <m>`, then up to three drawn
   people near the promenade shot from ~2 m: the smallest (a child), the tallest and one in between. For each, LAYERS
   lines give how far each fingertip (index/middle/thumb _03) is from the manner's prop (its mesh's box: 0 = touching,
   negative = inside) and each ankle's height over the body's origin (the ground).
2. seats: three drawn people (small, middle, tall) sent to sit on a bench (activities.json sit_bench), followed while
   they walk up, sit down and sit; then sent walking (stand up). Shots every SEAT_EVERY s.
Screenshots: Saved/Screenshots/MacEditor/layers_*.png (the .sh moves them).
LAYERS=manners,seats picks the stages; LAYER_MANNERS=a,b limits the manners.
"""
import json
import math
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import city_plan as C  # noqa: E402
import world_map as W  # noqa: E402

STAGES = os.environ.get("LAYERS", "manners,seats").split(",")
_m = json.load(open(os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "PeopleData", "manners.json")))["manners"]
MANNERS = []
for _r in _m:
    if _r["id"] not in MANNERS and not _r["id"].startswith("sail_"):
        MANNERS.append(_r["id"])
if os.environ.get("LAYER_MANNERS"):
    MANNERS = os.environ["LAYER_MANNERS"].split(",")
WHEN = unreal.DateTime(2026, 10, 21, 15, 0, 0, 0)
T1 = -36.2
TIPS = ["index_03_%s", "middle_03_%s", "thumb_03_%s"]
SEAT_EVERY = float(os.environ.get("SEAT_EVERY", "1.5"))
st = {"t": 0.0, "i": 0, "t0": 0.0, "wait": 0.0}


def p(s, y, z):
    x, yy = C.to_map(s, y)
    return W.to_unreal(x, yy, z, 790.0)


CENTRE = p(110, 880, T1)


def world():
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_name() == "Lvl_Scene01" and unreal.GameplayStatics.get_player_controller(w, 0):
            return w


def cmd(w, c):
    unreal.SystemLibrary.execute_console_command(w, c)


def life(w):
    return unreal.PeopleLifeSubsystem.get_people_life(w)


def log(m):
    unreal.log_warning("LAYERS " + m)


def all_bodies(w):
    return [a for a in unreal.ObjectIterator(unreal.NpcBody) if a.get_world() == w and not a.get_name().startswith("Default__")]


def mesh_of(a):
    for c in a.get_components_by_class(unreal.SkeletalMeshComponent):
        if c.does_socket_exist("hand_l") and c.is_visible():
            return c
    return None


def height(a):
    m = mesh_of(a)
    if not m:
        return 0.0
    return m.get_socket_location("head").z - a.get_actor_location().z


def drawn(w):
    out = []
    c = cam_loc(w)
    for a in all_bodies(w):
        root = a.root_component
        if not root or not root.is_visible() or not mesh_of(a):
            continue
        loc = a.get_actor_location()
        if abs(loc.z - c.z) > 1500.0 or math.hypot(loc.x - c.x, loc.y - c.y) > 5000.0:
            continue
        out.append(a)
    return out


def person_of(w, a):
    """The life's record nearest the body (id, record)."""
    l = life(w)
    loc = a.get_actor_location()
    best = None
    for i in range(l.num_people()):
        r = l.get_person(i)
        if isinstance(r, tuple):
            r = r[1] if r[0] else None
        if not r or r.pose == unreal.PersonPose.HIDDEN:
            continue
        d = math.hypot(r.location.x - loc.x, r.location.y - loc.y)
        if best is None or d < best[0]:
            best = (d, r)
    return best[1] if best and best[0] < 300.0 else None


def three(w):
    """The smallest, the tallest and the middle one of the drawn bodies (fewer if fewer are drawn)."""
    bs = [(height(a), a) for a in drawn(w)]
    bs = [b for b in bs if b[0] > 50.0]
    if not bs:
        return []
    bs.sort(key=lambda x: x[0])
    pick = [("small", bs[0]), ("tall", bs[-1]), ("mid", bs[len(bs) // 2])]
    out, seen = [], set()
    for k, (h, a) in pick:
        if a.get_name() not in seen:
            seen.add(a.get_name())
            out.append((k, h, a))
    return out


def place(w, eye, target):
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    pawn = pc.get_controlled_pawn()
    if hasattr(pawn, "character_movement"):
        pawn.character_movement.set_movement_mode(unreal.MovementMode.MOVE_FLYING)
    pawn.set_actor_enable_collision(False)
    off = 0.0
    cam = pawn.get_component_by_class(unreal.CameraComponent)
    if cam:
        off = cam.get_world_location().z - pawn.get_actor_location().z
    pawn.set_actor_location(unreal.Vector(eye[0], eye[1], eye[2] - off), False, True)
    dx, dy, dz = target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]
    pc.set_control_rotation(unreal.Rotator(roll=0, pitch=math.degrees(math.atan2(dz, math.hypot(dx, dy))),
                                           yaw=math.degrees(math.atan2(dy, dx))))


def cam_loc(w):
    return unreal.GameplayStatics.get_player_controller(w, 0).player_camera_manager.get_camera_location()


def frame(w, a, back=210.0, side=0.6, aim=0.62):
    """In front of the body, a little to the side, looking at its hands' height (aim: share of its height)."""
    t = a.get_actor_location()
    f = a.root_component.get_right_vector()
    n = math.hypot(f.x, f.y) or 1.0
    fx, fy = f.x / n, f.y / n
    h = max(80.0, height(a))
    ex, ey = t.x + fx * back - fy * back * side, t.y + fy * back + fx * back * side
    place(w, (ex, ey, t.z + h * 0.85), (t.x, t.y, t.z + h * aim))


def always_tick(w):
    for a in all_bodies(w):
        try:
            a.root_component.set_editor_property("visibility_based_anim_tick_option",
                                                 unreal.VisibilityBasedAnimTickOption.ALWAYS_TICK_POSE_AND_REFRESH_BONES)
        except Exception:  # noqa: BLE001
            pass


def box_dist(comp, pt):
    """cm from pt to the component's mesh box (negative inside)."""
    lo, hi = comp.get_local_bounds()
    x = comp.get_world_transform()
    q = x.inverse_transform_location(pt)
    s = x.scale3d
    d = []
    inside = []
    for ax, sc in (("x", s.x), ("y", s.y), ("z", s.z)):
        v, a, b = getattr(q, ax), getattr(lo, ax), getattr(hi, ax)
        d.append(max(a - v, 0.0, v - b) * abs(sc))
        inside.append(min(v - a, b - v) * abs(sc))
    out = math.sqrt(sum(v * v for v in d))
    return out if out > 0.0 else -min(inside)


def props(a, m):
    out = []
    for c in a.get_components_by_class(unreal.StaticMeshComponent):
        if c.is_visible() and c.get_name() not in ("Blanket",) and c.static_mesh:
            out.append(c)
    return out


def measure(w, tag, a):
    m = mesh_of(a)
    if not m:
        log("%s: no mesh" % tag)
        return
    base = a.get_actor_location().z
    feet = [m.get_socket_location("foot_" + s).z - base for s in "lr"]
    r = person_of(w, a)
    line = "%s %s age %s h %.0f pose %s: ankles %.1f/%.1f cm" % (
        tag, r.key if r else a.get_name(), r.age if r else "?", height(a), str(r.pose).split(".")[-1] if r else "?",
        feet[0], feet[1])
    for c in props(a, m):
        tips = {}
        for s in "lr":
            tips[s] = min(box_dist(c, m.get_socket_location(t % s)) for t in TIPS)
        line += " | prop %s (%s): tips l %.1f r %.1f cm" % (c.static_mesh.get_name(), c.get_attach_socket_name(),
                                                           tips["l"], tips["r"])
    log(line)


STEPS = []


def step(fn, wait=1.0):
    STEPS.append((fn, wait))


def s_start(w):
    for c in ["lyud.Prefetch 0", "ghost", "r.MotionBlurQuality 0", "t.MaxFPS 0", "lyud.Weather.Preset clear"]:
        cmd(w, c)
    for cal in unreal.ObjectIterator(unreal.GameCalendar):
        if cal.get_world() == w:
            cal.set_now(WHEN)
    place(w, (CENTRE[0] - 600.0, CENTRE[1], CENTRE[2] + 300.0), (CENTRE[0], CENTRE[1], CENTRE[2] + 100.0))
    log("start people=%d" % life(w).num_people())


step(s_start, 30.0)


def s_census(w):
    bs = drawn(w)
    log("drawn %d: %s" % (len(bs), ", ".join("%s h%.0f" % (a.get_name(), height(a)) for a in bs[:40])))
    if len(bs) < 3:                                       # move to where people are
        l = life(w)
        for i in range(l.num_people()):
            r = l.get_person(i)
            if isinstance(r, tuple):
                r = r[1] if r[0] else None
            if r and r.pose != unreal.PersonPose.HIDDEN and r.place.startswith("S-"):
                t = r.location
                place(w, (t.x - 500.0, t.y, t.z + 250.0), (t.x, t.y, t.z + 100.0))
                log("moved to %s" % r.key)
                break


step(s_census, 15.0)

if "manners" in STAGES:
    for mn in MANNERS:
        def _force(w, mn=mn):
            cmd(w, "lyud.People.Manner %s" % mn)
            always_tick(w)
            st["who"] = three(w)
        step(_force, 3.0)
        for k in range(3):
            def _shoot(w, mn=mn, k=k):
                who = st.get("who") or []
                if k >= len(who):
                    return
                kind, h, a = who[k]
                if not a.root_component or not a.root_component.is_visible():
                    log("%s %s: gone" % (mn, kind))
                    return
                always_tick(w)
                frame(w, a)
                measure(w, "manner %s %s" % (mn, kind), a)
                cmd(w, "HighResShot 1600x900 filename=layers_manner_%s_%s" % (mn, kind))
            step(_shoot, 2.2)
    step(lambda w: cmd(w, "lyud.People.Manner auto"), 3.0)

if "seats" in STAGES:
    def s_seat(w):
        st["seat"] = []
        for kind, h, a in three(w):
            r = person_of(w, a)
            if r:
                ok = life(w).order(r.id, "sit_bench", "")
                st["seat"].append((kind, r.id, r.key))
                log("seat %s %s age %d h %.0f: sit_bench %s" % (kind, r.key, r.age, h, ok))
    step(s_seat, 1.0)

    def follow(tag, k):
        def fn(w):
            seat = st.get("seat", [])
            if k >= len(seat):
                return
            kind, pid, key = seat[k]
            l = life(w)
            r = l.get_person(pid)
            if isinstance(r, tuple):
                r = r[1] if r[0] else None
            if not r or not r.actor:
                log("%s %s %s: not drawn (%s)" % (tag, kind, key, r.state if r else "?"))
                return
            always_tick(w)
            frame(w, r.actor, back=260.0, side=1.6, aim=0.45)
            n = st.setdefault("n", {}).get(k, 0)
            st["n"][k] = n + 1
            measure(w, "%s %s %s %s" % (tag, kind, r.state, r.activity), r.actor)
            cmd(w, "HighResShot 1600x900 filename=layers_%s_%s_%03d" % (tag, kind, n))
        return fn
    for i in range(int(float(os.environ.get("SEAT_FOLLOW", "45")) / SEAT_EVERY)):
        for k in range(3):
            step(follow("sit", k), SEAT_EVERY / 3.0)

    def s_stand(w):
        for kind, pid, key in st.get("seat", []):
            log("stand %s %s: walk %s" % (kind, key, life(w).order(pid, "walk", "")))
    step(s_stand, 0.3)
    for i in range(8):
        for k in range(3):
            step(follow("stand", k), 0.4)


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
    w = world()
    if not w or st["t"] < 8.0:
        return
    if st["t"] - st["t0"] < st["wait"] or st["i"] >= len(STEPS):
        return
    fn, wait = STEPS[st["i"]]
    st["i"] += 1
    try:
        fn(w)
    except Exception as e:  # noqa: BLE001
        log("step %d failed: %s" % (st["i"], e))
    st["t0"] = st["t"]
    st["wait"] = wait


unreal.register_slate_post_tick_callback(tick)
