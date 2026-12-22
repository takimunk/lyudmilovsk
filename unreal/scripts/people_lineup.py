"""Offscreen close-ups of townsfolk with joint checks (people-1222): each subject full length from the front, the side
and behind, and LINEUP lines with every elbow's and knee's bend and which way it bends (a knee that bends backwards or an
elbow that points forward is flagged), hands inside the torso, hands across the body's middle.

  unreal/scripts/people_lineup.sh            (runs this in Lvl_Scene01 -game -RenderOffscreen)
Env:
  LINEUP_N=12             subjects (nearest drawn bodies round the busiest spot, poses mixed)
  LINEUP_POSES=STAND,TALK,WALK,SIT,LOOK
  LINEUP_KEYS=a,b         these people instead (ordered to stand where they are first: none) - named cast, Nao
  LINEUP_CMDS="c1;c2"     console commands at the start (pass A)
  LINEUP_B="c1;c2"        a second pass B over the same subjects after these commands (front + side only)
  LINEUP_HOUR=12.5        game time of day (2026-10-21)
  LINEUP_RES=1280x720, LINEUP_FOV=40, LINEUP_VIEWS=front,side,back,three
  LINEUP_SETUP="c1;c2"    console commands before the settle wait (e.g. "Dev.TpAt 1634 91290;lyud.Festival.Go sun_day zenith")
  LINEUP_OUTDOOR=1        only people whose body stands under the open sky (no desks, no classrooms)
  LINEUP_CROWD=1          per pass also 3 wide crowd shots round the subjects' middle (eye height, 6-9 m)
Screenshots: Saved/Screenshots/<platform>/lineup_<pass>_<n>_<key>_<view>.png (HighResShot in the order of "shot" lines).
"""
import math
import os

import unreal

N = int(os.environ.get("LINEUP_N", "12"))
POSES = os.environ.get("LINEUP_POSES", "STAND,TALK,WALK,SIT,LOOK").split(",")
KEYS = [k for k in os.environ.get("LINEUP_KEYS", "").split(",") if k]
RES = os.environ.get("LINEUP_RES", "1280x720")
FOV = float(os.environ.get("LINEUP_FOV", "40"))
VIEWS = os.environ.get("LINEUP_VIEWS", "front,side,back,three").split(",")
HOUR = float(os.environ.get("LINEUP_HOUR", "12.5"))
WHEN = unreal.DateTime(2026, 10, 21, int(HOUR), int((HOUR % 1) * 60), 0, 0)

st = {"t": 0.0, "steps": [], "i": 0, "t0": 0.0, "subj": [], "camoff": 0.0}


def log(m):
    unreal.log_warning("LINEUP " + m)


def world():
    for w in unreal.ObjectIterator(unreal.World):
        if w.get_name() == "Lvl_Scene01" and unreal.GameplayStatics.get_player_controller(w, 0):
            return w


def cmd(w, c):
    unreal.SystemLibrary.execute_console_command(w, c)


def life(w):
    return unreal.PeopleLifeSubsystem.get_people_life(w)


def ename(e):
    return str(e).split(".")[-1].split(":")[0].strip("<> ").upper()


def V(x, y, z):
    return unreal.Vector(float(x), float(y), float(z))


def records(w):
    l = life(w)
    out = []
    for i in range(l.num_people()):
        r = l.get_person(i)
        if isinstance(r, tuple):
            r = r[1] if r[0] else None
        if r:
            out.append(r)
    return out


def mesh_of(a):
    for c in a.get_components_by_class(unreal.SkeletalMeshComponent):
        if c.does_socket_exist("hand_l"):
            return c
    return None


def bodies(w):
    """Drawn bodies: [(actor, pose, key)] matched to the sim's records by distance."""
    recs = records(w)
    out = []
    for a in unreal.ObjectIterator(unreal.NpcBody):
        if a.get_world() != w or a.get_name().startswith("Default__"):
            continue
        m = mesh_of(a)
        if not m or not m.is_visible():
            continue
        try:
            if a.get_editor_property("hidden"):  # parked in the pool: actor hidden, mesh left "visible"
                continue
        except Exception:  # noqa: BLE001
            pass
        loc = a.get_actor_location()
        best, d0 = None, 1e9
        for r in recs:
            d = math.hypot(r.location.x - loc.x, r.location.y - loc.y)
            if d < d0:
                d0, best = d, r
        out.append((a, ename(best.pose) if best and d0 < 300 else "?", best.key if best and d0 < 300 else a.get_name()))
    return out


def camera(w):
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    pawn = pc.get_controlled_pawn()
    if not st.get("pawn_ready") and pawn:
        if hasattr(pawn, "character_movement"):
            pawn.character_movement.set_movement_mode(unreal.MovementMode.MOVE_FLYING)
            pawn.character_movement.stop_movement_immediately()
        pawn.set_actor_enable_collision(False)
        for m in pawn.get_components_by_class(unreal.PrimitiveComponent):
            try:
                m.set_visibility(False, False)
            except Exception:  # noqa: BLE001
                pass
        cam = pawn.get_component_by_class(unreal.CameraComponent)
        st["camoff"] = (cam.get_world_location().z - pawn.get_actor_location().z) if cam else 0.0
        if cam:
            cam.set_editor_property("field_of_view", FOV)
        st["pawn_ready"] = True
    return pc, pawn


def look(w, eye, tgt):
    pc, pawn = camera(w)
    dx, dy, dz = tgt.x - eye.x, tgt.y - eye.y, tgt.z - eye.z
    pawn.set_actor_location(V(eye.x, eye.y, eye.z - st["camoff"]), False, True)
    pc.set_control_rotation(unreal.Rotator(roll=0.0, pitch=math.degrees(math.atan2(dz, math.hypot(dx, dy))),
                                           yaw=math.degrees(math.atan2(dy, dx))))


def frame(m):
    """The body's own axes from its bones: right (thigh_l -> thigh_r, level), forward, up."""
    s = m.get_socket_location
    r = s("thigh_r") - s("thigh_l")
    r = V(r.x, r.y, 0.0)
    if r.length() < 1e-3:
        r = V(1, 0, 0)
    r = r.normal()
    up = V(0, 0, 1)
    f = r.cross(up)   # UE: X forward, Y right, Z up -> forward = right x up
    return r, f, up


def angle(a, b, c):
    u, v = a - b, c - b
    n = u.length() * v.length()
    return math.degrees(math.acos(max(-1.0, min(1.0, u.dot(v) / n)))) if n > 1e-6 else 0.0


def seg_dist(p, a, b):
    ab = b - a
    t = max(0.0, min(1.0, (p - a).dot(ab) / max(ab.dot(ab), 1e-6)))
    return (p - (a + ab * t)).length()


def measure(w, a, key, tag):
    m = mesh_of(a)
    if not m:
        log("%s %s: no mesh" % (tag, key))
        return
    s = m.get_socket_location
    rt, fw, up = frame(m)
    # the face's forward from the head bone, to compare with the hips (twists)
    flags = []
    parts = []
    for x in "lr":
        sh, el, ha = s("upperarm_" + x), s("lowerarm_" + x), s("hand_" + x)
        ang = angle(sh, el, ha)
        mid = (sh + ha) * 0.5
        e = el - mid
        bend = e.dot(fw) / max(e.length(), 1e-3)          # + = elbow points forward (wrong when bent)
        side = (ha - s("pelvis")).dot(rt)                   # + = to the body's right
        parts.append("elbow_%s %.0f bend%+.2f hand_side%+.0f" % (x, ang, bend, side))
        if ang < 150 and bend > 0.45:
            flags.append("ELBOW_FWD_" + x)
        if ang < 35:
            flags.append("ELBOW_FOLDED_" + x)
        if (x == "l" and side > 12) or (x == "r" and side < -12):
            flags.append("HAND_CROSS_" + x)
        spine_a = s("spine_01") if m.does_socket_exist("spine_01") else s("pelvis")
        spine_b = s("neck_01") if m.does_socket_exist("neck_01") else s("head")
        d = seg_dist(ha, spine_a, spine_b)
        if d < 9.0:
            flags.append("HAND_IN_TORSO_%s(%.0f)" % (x, d))
    for x in "lr":
        hi, kn, ft = s("thigh_" + x), s("calf_" + x), s("foot_" + x)
        ang = angle(hi, kn, ft)
        k = kn - (hi + ft) * 0.5
        bend = k.dot(fw) / max(k.length(), 1e-3)          # + = knee forward (right)
        wide = (kn - hi).dot(rt) * (1 if x == "r" else -1)  # + = knee out to its own side
        parts.append("knee_%s %.0f bend%+.2f out%+.0f" % (x, ang, bend, wide))
        if ang < 165 and bend < -0.3:
            flags.append("KNEE_BACK_" + x)
        if wide < -8:
            flags.append("KNEE_IN_" + x)
    # feet: toe pitch (foot -> ball, + = toes up), ball and ankle over the ground under them (a trace), TOES_DOWN / FLOAT
    for x in "lr":
        ft = s("foot_" + x)
        bl = s("ball_" + x) if m.does_socket_exist("ball_" + x) else ft
        fb = bl - ft
        pitch = math.degrees(math.atan2(fb.z, max(math.hypot(fb.x, fb.y), 1e-3)))
        g = ground_z(w, a, bl)
        parts.append("foot_%s pitch%+.0f ball%+.1f ankle%+.1f" % (x, pitch, bl.z - g if g is not None else 0, ft.z - g if g is not None else 0))
        if pitch < -40:
            flags.append("TOES_DOWN_%s(%.0f)" % (x, pitch))
        if g is not None and bl.z - g > 6:
            flags.append("FLOAT_%s(%.0f)" % (x, bl.z - g))
    # shoulders vs hips twist (yaw between the clavicle line and the thigh line)
    cl = s("upperarm_r") - s("upperarm_l")
    tw = math.degrees(math.atan2(cl.x * rt.y - cl.y * rt.x, cl.x * rt.x + cl.y * rt.y))
    parts.append("twist %+.0f" % tw)
    if abs(tw) > 40:
        flags.append("TWIST(%+.0f)" % tw)
    hd = s("head") - s("neck_01") if m.does_socket_exist("neck_01") else V(0, 0, 1)
    parts.append("pelvis_z %.0f" % (s("pelvis").z - a.get_actor_location().z))
    g0 = ground_z(w, a, m.get_world_location())
    if g0 is not None:
        parts.append("origin%+.1f actor%+.1f" % (m.get_world_location().z - g0, a.get_actor_location().z - g0))
    log("%s %s anim=%s %s | %s" % (tag, key, m.get_animation_mode(), "; ".join(parts), " ".join(flags) if flags else "ok"))


def ground_z(w, a, p):
    """The ground's height under p (statics only; None if nothing within 1 m)."""
    try:
        hit = unreal.SystemLibrary.line_trace_single(w, p + V(0, 0, 40), p - V(0, 0, 100), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                     False, [a], unreal.DrawDebugTrace.NONE, True)
        if hit is None:
            return None
        h = hit[1] if isinstance(hit, tuple) else hit
        t = h.to_tuple()                                  # (blocking, initial overlap, ..., location, impact point, ...)
        if not t[0]:
            return None
        vecs = [x for x in t if isinstance(x, unreal.Vector)]
        return vecs[1].z if len(vecs) > 1 else vecs[0].z
    except Exception as e:  # noqa: BLE001
        log("ground trace failed: %s" % e)
        return None


def view(w, a, name):
    m = mesh_of(a)
    if not m:
        return
    rt, fw, up = frame(m)
    p = m.get_socket_location("pelvis")
    feet = min(m.get_socket_location("foot_l").z, m.get_socket_location("foot_r").z)
    head = m.get_socket_location("head").z
    h = max(head - feet + 25.0, 60.0)
    dist = h / (2 * math.tan(math.radians(FOV / 2))) * 1.25
    dirs = {"front": fw, "side": rt, "back": fw * -1.0, "three": (fw + rt * -1.0).normal()}
    if name.startswith("feet"):
        # the feet from the side at their own height: a front view hides toes hanging down and soles off the ground
        fl, fr = m.get_socket_location("foot_l"), m.get_socket_location("foot_r")
        mid = V((fl.x + fr.x) * 0.5, (fl.y + fr.y) * 0.5, feet - 5.0)
        d = {"feet": rt, "feetl": rt * -1.0, "feetf": fw}.get(name, rt)
        look(w, mid + d * 140.0 + V(0, 0, 12), mid)
        return
    d = dirs[name]
    mid = V(p.x, p.y, (feet + head) * 0.5)
    eye = mid + d * dist + V(0, 0, 15)
    look(w, eye, mid)


def step(fn, wait):
    st["steps"].append((fn, wait))


def find_key(w, key):
    """The body drawn for this person now (a pooled body can go to somebody else between steps)."""
    for b in bodies(w):
        if b[2] == key:
            return b[0]
    return None


def outdoors(w, a):
    p = a.get_actor_location()
    hit = unreal.SystemLibrary.line_trace_single(w, p + V(0, 0, 220), p + V(0, 0, 450), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                 False, [a], unreal.DrawDebugTrace.NONE, True)
    return not (hit and (hit[0] if isinstance(hit, tuple) else hit.to_tuple()[0]))


def pick(w):
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    c = pc.player_camera_manager.get_camera_location()
    bs = bodies(w)
    if KEYS:
        st["subj"] = [b for b in bs if b[2] in KEYS]
    else:
        bs.sort(key=lambda b: (b[0].get_actor_location() - c).length())
        out, seen = [], {}
        for b in bs:
            if b[1] not in POSES:
                continue
            if os.environ.get("LINEUP_OUTDOOR", "1") != "0":
                try:
                    if not outdoors(w, b[0]):
                        continue
                except Exception as e:  # noqa: BLE001
                    log("outdoor test failed: %s" % e)
            if seen.get(b[1], 0) >= max(2, N // 3):
                continue
            seen[b[1]] = seen.get(b[1], 0) + 1
            out.append(b)
            if len(out) >= N:
                break
        st["subj"] = out
    log("subjects %d of %d drawn: %s" % (len(st["subj"]), len(bs), ", ".join("%s(%s)" % (k, p) for _, p, k in st["subj"])))


def go_busy(w):
    """Camera over the place with the most people standing/talking/walking."""
    recs = [r for r in records(w) if ename(r.pose) in POSES]
    best, bn = None, -1
    for r in recs[::3]:
        n = sum(1 for q in recs if abs(q.location.x - r.location.x) < 1500 and abs(q.location.y - r.location.y) < 1500
                and abs(q.location.z - r.location.z) < 400)
        if n > bn:
            best, bn = r, n
    if best:
        t = best.location
        look(w, V(t.x - 900, t.y - 500, t.z + 400), V(t.x, t.y, t.z + 100))
        log("busy spot %s (%d people within 15 m)" % (t, bn))


def start(w):
    for c in ["lyud.Prefetch 0", "r.MotionBlurQuality 0", "lyud.Weather.Preset clear", "lyud.Birds.IgnorePlayer 1",
              "lyud.Animals.IgnorePlayer 1", "ghost"] + [c for c in os.environ.get("LINEUP_CMDS", "").split(";") if c]:
        cmd(w, c)
    for cal in unreal.ObjectIterator(unreal.GameCalendar):
        if cal.get_world() == w:
            cal.set_now(WHEN)
    log("start people=%d" % life(w).num_people())


def crowd_shots(tag):
    for k, (ang, dist, up) in enumerate([(0.0, 700.0, 160.0), (100.0, 600.0, 150.0), (200.0, 900.0, 220.0)]):
        def setc(w, ang=ang, dist=dist, up=up):
            subj = [a for a in (find_key(w, s[2]) for s in st["subj"]) if a]
            if not subj:
                # the drawn bodies nearest the camera instead
                pc = unreal.GameplayStatics.get_player_controller(w, 0)
                cam = pc.player_camera_manager.get_camera_location()
                subj = sorted((b[0] for b in bodies(w)), key=lambda a: (a.get_actor_location() - cam).length())[:20]
            if not subj:
                return
            c = V(sum(a.get_actor_location().x for a in subj) / len(subj), sum(a.get_actor_location().y for a in subj) / len(subj),
                  sum(a.get_actor_location().z for a in subj) / len(subj))
            r = math.radians(ang)
            look(w, c + V(math.cos(r) * dist, math.sin(r) * dist, up), c + V(0, 0, 100))
        def shoot(w, k=k):
            cmd(w, "lyud.People.Overlaps")
            cmd(w, "HighResShot %s" % RES)
            log("shot lineup_%s_crowd_%d" % (tag, k))
        step(setc, 0.5)
        step(shoot, 2.0)


LOOKS = [y for y in os.environ.get("LINEUP_LOOK", "").split(",") if y]   # yaws for lyud.People.LookTest (+ = their left)


def add_pass(tag, views):
    if os.environ.get("LINEUP_CROWD", "1") != "0":
        crowd_shots(tag)
    for n in range(N if not KEYS else len(KEYS)):
        for y in (LOOKS or [None]):
            if y is not None:
                def lookat(w, n=n, y=y):
                    if n < len(st["subj"]):
                        cmd(w, "lyud.People.LookTest %s %s 12 1" % (st["subj"][n][2], y))
                step(lookat, 0.2)
                step(lambda w: None, 1.8)   # the head, then the chest, get there
            suffix = "" if y is None else "_look%s" % y.replace("-", "m")
            for v in views:
                def setv(w, n=n, v=v):
                    if n < len(st["subj"]):
                        a = find_key(w, st["subj"][n][2])
                        if a:
                            view(w, a, v)
                def shoot(w, n=n, v=v, suffix=suffix):
                    if n < len(st["subj"]):
                        _, p, k = st["subj"][n]
                        a = find_key(w, k)
                        if not a:
                            log("%s %s %s%s: not drawn now" % (tag, v, k, suffix))
                            return
                        measure(w, a, k + suffix, "%s %s" % (tag, v))
                        cmd(w, "HighResShot %s" % RES)
                        log("shot lineup_%s_%02d_%s%s_%s" % (tag, n, k, suffix, v))
                step(setv, 0.3)
                step(setv, 0.6)   # once more: the body moved a little while the camera went there
                step(shoot, 1.6)


step(start, 1.0)
step(lambda w: [cmd(w, c) for c in os.environ.get("LINEUP_SETUP", "").split(";") if c], 1.0)
step(lambda w: None if os.environ.get("LINEUP_SETUP") else go_busy(w), 1.0)
step(lambda w: None, float(os.environ.get("LINEUP_SETTLE", "45")))
step(pick, 1.0)
add_pass("A", VIEWS)
# more passes: LINEUP_B="cmds" (pass B), or LINEUP_PASSES="B=cmd;cmd|C=cmd" (any number, in order)
PASSES = [("B", os.environ["LINEUP_B"])] if os.environ.get("LINEUP_B") else []
PASSES += [tuple(x.split("=", 1)) for x in os.environ.get("LINEUP_PASSES", "").split("|") if "=" in x]
for name, cmds in PASSES:
    step(lambda w, cmds=cmds: [cmd(w, c) for c in cmds.split(";") if c], 1.0)
    step(lambda w: None, 8.0)
    add_pass(name, os.environ.get("LINEUP_BVIEWS", "front,side").split(","))
step(lambda w: (log("done"), cmd(w, "quit")), 2.0)


def tick(dt):
    st["t"] += dt
    w = world()
    if not w or st["t"] < float(os.environ.get("LINEUP_WARMUP", "60")):
        return
    if st["i"] >= len(st["steps"]):
        return
    fn, wait = st["steps"][st["i"]]
    if st["t"] - st["t0"] >= wait or st["i"] == 0:
        try:
            fn(w)
        except Exception as e:  # noqa: BLE001
            log("step %d failed: %s" % (st["i"], e))
        st["i"] += 1
        st["t0"] = st["t"]


unreal.register_slate_post_tick_callback(tick)
