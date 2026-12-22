"""Seven walks of our own (and two _Heavy variants) for the townsfolk, posed on the clips' body (Guy_a) with poser.py
like run_clip.py, carried over to A_Human_Walk_<Style> by retarget_clips.py (clips.json source "gait", actions Gait_<Clip>).

    Blender -b -P blender/humans/gait_clips.py -- [--standin] [--only Walk_Old,Walk_Bag] [--preview DIR] [--no-export]

    --standin   pose on standin_rig.py's body instead of Guy_a's glb (the cloud; check only, never import that bake)
    --only      clip names (Walk_Child ...)
    --preview   contact strips DIR/<Clip>.png (8 moments, side above front, the ground and the planted feet marked)
                and DIR/gaits_side.png (every clip's side row)
    --no-export skip Saved/ClipSources/gaits.glb

The game's contract (numbers at Guy_a's size; the game scales by body size; belt = ground covered at rate 1):
    Walk_Child    1.50 m/s  ~2.5 steps/s   quick and bouncy, a bit of a skip, arms free and a little wide
    Walk_Old      0.70 m/s  ~1.6           stooped ~13 deg, the head up to look ahead, knees never straight, short low steps
    Walk_Heavy    0.85 m/s  ~1.7           wide track, rolling side to side, arms out from the body, heavy heel strike
    Walk_Hurry    1.45 m/s  ~2.05          brisk, leaning ~5 deg, elbows ~75 deg pumping, long stride, head forward
    Walk_Pockets  0.85 m/s  ~1.7           hands in the front pockets, shoulders up as in the cold, arms ride
    Walk_Back     0.75 m/s  ~1.55          a stroll with the hands clasped behind (the left holds the right wrist)
    Walk_Bag      0.90 m/s  ~1.8           a shopping bag in the right hand (arm near straight, 8 cm off the thigh), the
                                           trunk leaning ~3 deg left against it
    Walk_Pockets_Heavy, Walk_Back_Heavy    the two for heavy builds (the same belt, cadence and phase): the hands in the
                                           pockets of / behind a heavy body (standin_rig's heavy surface scaled to the
                                           rig, as talk_clips.heavy_surface), the elbows out round it
Every walk: the left heel strikes at phase 0.156 of the cycle (the shared Walk's, so walk<->run switch on the same foot),
one cycle = two steps, a seamless loop (all of it periodic functions of the phase, the swing joined to the stance with
the stance's own velocity). On the ground the foot rolls heel -> flat -> ball: the heel, then the ball, moves back at
exactly the belt speed (no slide at rate 1). The pelvis is set as high as lets the straightest leg keep its style's
knee bend (never locked); it bobs (highest over the standing foot), sways over it, yaws with the forward leg, the free
hip drops; the chest turns against the pelvis and the head is held steady on the gaze. Body surfaces (pockets, the
small of the back, the thigh beside the bag) are measured on the body mesh, lengths on the rig: nothing is the
stand-in's numbers.
Blender character space: faces -Y, its left is +X, up +Z; metres. In place (the actor moves), 30 fps.
"""
import math
import os
import sys

import bpy
from mathutils import Matrix, Quaternion, Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import poser  # noqa: E402
from poser import X, Y, Z, FPS, ROOT, Poser  # noqa: E402

TAU = 2 * math.pi
STRIKE_L = 0.156                 # the left heel's touch-down, phase of the cycle (A_Human_Walk's)
PREFIX = "Gait_"
NH = 12                          # harmonics of the pelvis height curve (6 couldn't follow the double support's dip: the
                                 # whole curve went down with it and every stance knee bent 23-34 deg, a crouch)

# per clip: belt m/s, frames per cycle (two steps), duty (share of the cycle a foot is down), the foot's roll (heel
# strike pitch, toe-off pitch, deg + toes up), swing lift (m, the ankle over its rest early in the swing), track (x the
# hips' width), toe-out deg, kmin (the straightest knee, deg), dip (m: the knees' give after each heel strike, at
# dip_at of the cycle after it, dip_w wide), sway (m), yaw/roll (deg), lean (deg, + forward),
# and the arms
BASE = dict(duty=0.61, p_hs=15.0, p_to=-40.0, flat=0.18, rise=0.42, lift=0.11, track=1.0, toe_out=7.0, kmin=4.0,
            peel=0.0, arc=1.0, dip=0.006, dip_at=0.07, dip_w=0.09, sway=0.021, yaw=4.0, roll=3.0, tilt=0.0, lean=2.0, side_lean=0.0, counter=0.5,
            head=0.0, head_bob=0.0, foot_fwd=0.0, shrug=0.0, retract=0.0, fingers="relax",
            arm=dict(abd=6.0, amp=19.0, off=-3.0, elbow0=8.0, elbow1=18.0, lag=0.04, inward=0.015, wrist=12.0))
STYLES = {
    "Walk_Child": dict(belt=1.50, frames=24, duty=0.57, p_hs=12.0, p_to=-36.0, lift=0.14, track=0.95, toe_out=5.0,
                       dip=0.005, peel=0.55, sway=0.017, yaw=5.0, roll=3.0, lean=2.0, head_bob=2.5, counter=0.4,
                       skip=0.35, arm=dict(abd=12.0, amp=25.0, off=-3.0, elbow0=9.0, elbow1=20.0, lag=0.05,
                                           inward=0.0, wrist=10.0, uneven=0.12)),
    "Walk_Old": dict(belt=0.70, frames=38, duty=0.66, p_hs=5.0, p_to=-17.0, flat=0.16, rise=0.62, lift=0.055,
                     track=1.1, toe_out=11.0, kmin=10.0, dip=0.005, arc=0.75, sway=0.03, yaw=3.0, roll=2.0, tilt=6.0, lean=15.0,
                     head=6.0, foot_fwd=-0.035, counter=0.3, shrug=2.0,
                     arm=dict(abd=10.0, amp=10.0, off=0.0, elbow0=14.0, elbow1=10.0, lag=0.06, inward=0.01, wrist=14.0)),
    "Walk_Heavy": dict(belt=0.85, frames=35, duty=0.64, p_hs=13.0, p_to=-30.0, rise=0.5, flat=0.22, lift=0.09, track=1.45,
                       toe_out=12.0, dip=0.012, dip_at=0.11, dip_w=0.08, sway=0.045, yaw=3.0, roll=2.0, lean=-2.0,
                       counter=0.35, arm=dict(abd=17.0, amp=16.0, off=-2.0, elbow0=10.0, elbow1=16.0, lag=0.06,
                                              inward=-0.02, wrist=10.0)),
    "Walk_Hurry": dict(belt=1.45, frames=29, duty=0.59, p_hs=17.0, p_to=-40.0, rise=0.48, lift=0.125, track=0.9, toe_out=6.0,
                       dip=0.006, sway=0.015, yaw=6.0, roll=3.5, lean=7.0, head=-3.0, neck_fwd=7.0,
                       counter=0.55, fingers="relax",
                       arm=dict(abd=13.0, amp=25.0, off=-8.0, elbow0=44.0, elbow1=6.0, lag=0.03, inward=0.02, wrist=8.0)),
    "Walk_Pockets": dict(belt=0.85, frames=35, duty=0.62, p_hs=15.0, p_to=-38.0, lift=0.1, toe_out=8.0, dip=0.006,
                         sway=0.022, yaw=4.0, roll=3.0, lean=4.0, head=2.0, shrug=7.0, counter=0.45,
                         arm=dict(kind="pockets")),
    "Walk_Back": dict(belt=0.75, frames=39, duty=0.63, p_hs=15.0, p_to=-36.0, lift=0.1, toe_out=9.0, dip=0.005,
                      sway=0.022, yaw=3.5, roll=3.0, lean=-1.5, retract=7.0, counter=0.45,
                      arm=dict(kind="back")),
    # the same two walks on a heavy build: the hands on (in the pockets of / behind) standin_rig's heavy body's surface
    # (scaled to the rig, as talk_clips.heavy_surface), the elbows out round its wider hips and belly
    "Walk_Pockets_Heavy": dict(belt=0.85, frames=35, duty=0.62, p_hs=15.0, p_to=-38.0, lift=0.1, toe_out=8.0, dip=0.006,
                               sway=0.022, yaw=4.0, roll=3.0, lean=4.0, head=2.0, shrug=7.0, counter=0.45,
                               arm=dict(kind="pockets", build="heavy", pocket_x=1.2, elbow_out=1.6)),
    "Walk_Back_Heavy": dict(belt=0.75, frames=39, duty=0.63, p_hs=15.0, p_to=-36.0, lift=0.1, toe_out=9.0, dip=0.005,
                            sway=0.022, yaw=3.5, roll=3.0, lean=-1.5, retract=7.0, counter=0.45,
                            arm=dict(kind="back", build="heavy", elbow_out=1.5)),
    "Walk_Bag": dict(belt=0.90, frames=33, duty=0.62, p_hs=15.0, p_to=-38.0, lift=0.11, toe_out=7.0, dip=0.012,
                     sway=0.022, yaw=4.0, roll=3.0, lean=2.0, side_lean=3.0, counter=0.45,
                     arm=dict(abd=12.0, amp=19.0, off=-3.0, elbow0=8.0, elbow1=18.0, lag=0.04, inward=0.0, wrist=12.0,
                              bag="r")),
}
CURLS = {"relax": ({"index": 16.0, "middle": 21.0, "ring": 26.0, "pinky": 31.0}, 14.0),
         "fist": ({"index": 52.0, "middle": 60.0, "ring": 64.0, "pinky": 68.0}, 22.0),
         "grip": ({"index": 58.0, "middle": 62.0, "ring": 64.0, "pinky": 66.0}, 26.0),
         "pocket": ({"index": 8.0, "middle": 10.0, "ring": 12.0, "pinky": 14.0}, 6.0)}


def log(m):
    print("GAITS " + m, flush=True)


def style(name):
    s = dict(BASE)
    s.update(STYLES[name])
    a = dict(BASE["arm"])
    a.update(STYLES[name].get("arm", {}))
    s["arm"] = a
    s["T"] = s["frames"] / FPS
    return s


def herm1(pts, u):
    """A smooth 1-D curve through (u, y, dy/du or None: from the neighbours) points (u ascending)."""
    vel = []
    for i, p in enumerate(pts):
        if p[2] is not None:
            vel.append(p[2])
        else:
            a, b = pts[i - 1], pts[i + 1]
            vel.append((b[1] - a[1]) / (b[0] - a[0]))
    for i in range(len(pts) - 1):
        if pts[i][0] <= u <= pts[i + 1][0]:
            break
    h = pts[i + 1][0] - pts[i][0]
    t = (u - pts[i][0]) / h
    h00, h10, h01, h11 = 2 * t ** 3 - 3 * t ** 2 + 1, t ** 3 - 2 * t ** 2 + t, -2 * t ** 3 + 3 * t ** 2, t ** 3 - t ** 2
    return h00 * pts[i][1] + h10 * h * vel[i] + h01 * pts[i + 1][1] + h11 * h * vel[i + 1]


def pitched(r, pitch, toe):
    """A foot vector r (from the ankle, rest) pitched (deg, + toes up) about the foot's across axis, then turned out by
    toe (deg about Z, + toward the foot's own outside for the left foot: the caller signs it)."""
    a = math.radians(pitch)
    c, s = math.cos(a), math.sin(a)
    v = Vector((r.x, r.y * c + r.z * s, r.z * c - r.y * s))
    return Matrix.Rotation(math.radians(toe), 3, "Z") @ v


class Body:
    """Lengths, rest positions and body surfaces measured on the rig and its mesh."""

    def __init__(self, p, arm):
        p.reset()
        h = p.head
        self.pelvis = h("pelvis")
        self.hip = h("thigh_l")
        self.hip_x = self.hip.x
        self.hip_below_pelvis = self.pelvis.z - self.hip.z
        self.ankle = h("foot_l")
        self.thigh = (h("calf_l") - h("thigh_l")).length
        self.shin = (h("foot_l") - h("calf_l")).length
        self.upper = (h("lowerarm_l") - h("upperarm_l")).length
        self.fore = (h("hand_l") - h("lowerarm_l")).length
        self.hand_len = (h("middle_01_l") - h("hand_l")).length
        ball = h("ball_l")
        toe = arm.matrix_world @ p.pb["ball_l"].tail
        self.r_ball = ball - self.ankle                       # the left foot's, from the ankle
        self.r_toe = toe - self.ankle
        foot_len = Vector((0.0, self.r_ball.y, self.r_ball.z)).length
        self.r_heel = Vector((0.0, 0.3 * foot_len, -self.ankle.z))  # the heel's ground point, behind the ankle
        self.rest_mats = {b.name: (arm.matrix_world @ b.matrix).copy() for b in p.pb}
        # the side each elbow folds to, in its upper arm's frame (rest: forward), as audit_clips.py judges it
        p.rest_front = {s: (self.rest_mats["upperarm_" + s].to_3x3().inverted() @ Vector((0, -1, 0))).normalized()
                        for s in "lr"}
        # the body's surface (rest), for the hands that rest on it
        body = max((o for o in bpy.data.objects if o.type == "MESH" and o.parent == arm),
                   key=lambda o: len(o.data.vertices))
        dg = bpy.context.evaluated_depsgraph_get()
        ev = body.evaluated_get(dg)
        me = ev.to_mesh()
        mw = body.matrix_world
        self.bvh = BVHTree.FromPolygons([mw @ v.co for v in me.vertices], [tuple(pl.vertices) for pl in me.polygons])
        ev.to_mesh_clear()
        self.stature = h("head").z
        log("leg %.3f+%.3f, arm %.3f+%.3f, hips %.3f apart, ankle %.3f, foot %.3f" % (
            self.thigh, self.shin, self.upper, self.fore, 2 * self.hip_x, self.ankle.z, foot_len))

    def surface(self, origin, direction):
        """Where a ray from outside first meets the body (None: misses)."""
        hit = self.bvh.ray_cast(Vector(origin), Vector(direction).normalized(), 3.0)
        return hit[0]


# ------------------------------------------------------------------------------------------------- the feet

def stance(b, st, s):
    """The ankle (Vector, the left foot's frame: x from its track), its pitch and the toes' own world pitch at local
    phase s in [0, duty) (0: the heel strikes)."""
    D, V, T = st["duty"], st["belt"], st["T"]
    g = st["g0"] + V * T * s                                  # the ground point, moving back at the belt
    sig = s / D
    toe = st["toe_out"]
    if sig < st["flat"]:                                      # on the heel, the foot slapping down
        pitch = st["p_hs"] * (1.0 - poser.ease(sig / st["flat"]))
        heel = Vector((pitched(b.r_heel, 0.0, toe).x, g, 0.0))
        ankle = heel - pitched(b.r_heel, pitch, toe)
        return ankle, pitch, 0.0
    if sig < st["rise"]:
        pitch = 0.0
    else:
        pitch = st["p_to"] * ((sig - st["rise"]) / (1.0 - st["rise"])) ** 2
    flat_ball = pitched(b.r_ball, 0.0, toe) - pitched(b.r_heel, 0.0, toe)
    ball = Vector((pitched(b.r_heel, 0.0, toe).x + flat_ball.x, g + flat_ball.y, b.ankle.z + b.r_ball.z))
    ankle = ball - pitched(b.r_ball, pitch, toe)
    return ankle, pitch, max(0.0, -pitch)                     # the toes stay flat on the ground


def foot(b, st, s):
    """The left foot's ankle (x 0 = its track), pitch (deg) and the toes' world pitch at local phase s (0: heel strike)."""
    s %= 1.0
    D = st["duty"]
    if s < D:
        return stance(b, st, s)
    eps = 1e-3
    a0, p0, _ = stance(b, st, D - eps)
    a0b, p0b, _ = stance(b, st, D - 2 * eps)
    a1, p1, _ = stance(b, st, 0.0)
    a1b, p1b, _ = stance(b, st, eps)
    k = (1.0 - D)                                             # d(s)/d(u)
    v0, v1 = (a0 - a0b) / eps * k, (a1b - a1) / eps * k
    dp0, dp1 = (p0 - p0b) / eps * k, (p1b - p1) / eps * k
    u = (s - D) / (1.0 - D)
    zr, lift = b.ankle.z, st["lift"]
    x = herm1([(0.0, a0.x, v0.x), (0.5, a0.x * 0.5 + a1.x * 0.5 - 0.006, None), (1.0, a1.x, v1.x)], u)
    # the foot leaves going back with the ground (peel: for a moment longer, a quick step's toe peeling off without a
    # scuff), swings through, and
    # comes down reaching a little past the strike and drawn back onto it
    peel = [(0.1, a0.y + 0.1 * v0.y * st["peel"], None)] if st["peel"] else []
    y = herm1([(0.0, a0.y, v0.y)] + peel + [(0.55, 0.5 * (a0.y + a1.y), 1.4 * (a1.y - a0.y)),
               (0.87, a1.y - 0.012, 0.0), (1.0, a1.y, 0.6 * v1.y)], u)
    z = herm1([(0.0, a0.z, v0.z), (0.28, zr + lift, None), (0.6, zr + 0.5 * lift, None),
               (0.86, a1.z + 0.16 * lift, None), (1.0, a1.z, v1.z)], u)
    pitch = herm1([(0.0, p0, dp0), (0.45, 0.25 * st["p_hs"], None), (0.85, 0.9 * st["p_hs"], None), (1.0, p1, dp1)], u)
    # the toes bent flat at toe-off straighten in the first half of the swing (going on at the rate they were bending)
    toes = herm1([(0.0, -p0, -dp0), (0.6, 0.0, 0.0), (1.0, 0.0, 0.0)], u) if u < 0.6 else 0.0
    return Vector((x, y, z)), pitch, toes


def place_feet(b, st):
    """g0: where the ground point starts so that the flat foot's ankle is under the hip (+ style) at mid-stance."""
    st["g0"] = 0.0
    mid, _, _ = stance(b, st, st["duty"] * 0.5)
    want = b.hip.y + st["foot_fwd"]
    st["g0"] = want - mid.y


def foot_world(b, st, side, ph):
    """The ankle in the character's space, the foot's pitch and toes for a side at global phase ph."""
    sign = 1.0 if side == "l" else -1.0
    s = ph - STRIKE_L - (0.0 if side == "l" else 0.5)
    a, pitch, toes = foot(b, st, s)
    return Vector((sign * (b.hip_x * st["track"] + a.x), a.y, a.z)), pitch, toes


# ------------------------------------------------------------------------------------------------- the body

def pelvis(p, b, st, ph, z=None):
    """The pelvis at phase ph: z None: its solved height (pelvis_z), else that height."""
    D = st["duty"]
    mid_l = STRIKE_L + D * 0.5
    w = TAU * (ph - mid_l)
    if z is None:
        z = pelvis_z(st, ph)
    sway = st["sway"] * math.cos(TAU * (ph - mid_l - 0.03))   # + toward the left while the left foot stands
    p.place("pelvis", Vector((sway, b.pelvis.y, z)))
    yaw = st["yaw"] * math.cos(TAU * (ph - STRIKE_L - 0.02))  # the left hip forward as the left heel lands
    p.turn("pelvis", -yaw, Z)
    roll = st["roll"] * math.cos(TAU * (ph - mid_l))          # the free hip drops
    p.turn("pelvis", -roll, Y)
    p.turn("pelvis", st["tilt"] + 1.2 * math.cos(2 * w + 1.0), X)
    return yaw, roll


def wrap(x):
    return (x + 0.5) % 1.0 - 0.5


def pelvis_z(st, ph):
    """The solved height (a smooth arc over each standing leg) less the knees' give after each heel strike."""
    c = st["zcoef"]
    z = c[0] + sum(c[2 * k - 1] * math.cos(TAU * k * ph) + c[2 * k] * math.sin(TAU * k * ph) for k in range(1, NH + 1))
    for strike in (STRIKE_L, STRIKE_L + 0.5):
        z -= st["dip"] * math.exp(-(wrap(ph - strike - st["dip_at"]) / st["dip_w"]) ** 2)
    return z


def solve_height(p, b, st):
    """The pelvis's height over the cycle: at each moment as high as lets both legs keep the style's knee bend, smoothed
    (the arc over each standing leg: highest at mid-stance) and lowered by the most it then overshoots anywhere."""
    l1, l2 = b.thigh, b.shin
    k = math.radians(st["kmin"])
    dmax = math.sqrt(l1 * l1 + l2 * l2 + 2 * l1 * l2 * math.cos(k))
    z0 = b.pelvis.z
    n = st["frames"] * 4
    h = []
    for i in range(n):
        ph = i / n
        p.reset()
        pelvis(p, b, st, ph, z0)
        best = 1e9
        for s in "lr":
            hip = p.head("thigh_" + s)
            ank, _, _ = foot_world(b, st, s, ph)
            dxy = math.hypot(hip.x - ank.x, hip.y - ank.y)
            best = min(best, ank.z - hip.z + math.sqrt(max(dmax * dmax - dxy * dxy, 0.0)))
        h.append(z0 + best)
    p.reset()
    c = [sum(h) / n]
    for k in range(1, NH + 1):
        c.append(2.0 / n * sum(h[i] * math.cos(TAU * k * i / n) for i in range(n)))
        c.append(2.0 / n * sum(h[i] * math.sin(TAU * k * i / n) for i in range(n)))
    for i in range(1, 2 * NH + 1):                            # a flatter arc: the knees more bent over the stance
        c[i] *= st["arc"]
    st["zcoef"] = c
    st["dip"], dip = 0.0, st["dip"]
    over = max(pelvis_z(st, i / n) - h[i] for i in range(n))
    c[0] -= over + 0.002
    st["dip"] = dip
    zs = [pelvis_z(st, i / n) for i in range(n)]
    return min(zs), max(zs)


def legs(p, b, st, ph):
    for s, sign in (("l", 1.0), ("r", -1.0)):
        ank, pitch, toes = foot_world(b, st, s, ph)
        p.ik("thigh_" + s, "calf_" + s, "foot_" + s, ank, (sign * 0.1, -1.0, 0.1))
        toe = sign * st["toe_out"]
        rb = Vector((sign * b.r_ball.x, b.r_ball.y, b.r_ball.z))
        rt = Vector((sign * b.r_toe.x, b.r_toe.y, b.r_toe.z))
        p.aim("foot_" + s, "ball_" + s, pitched(rb, pitch, toe))
        _aim_tail(p, "ball_" + s, pitched(rt - rb, pitch + toes, toe))


def _aim_tail(p, name, direction):
    """Turns a bone so its head->tail points along direction (for an end bone with no child)."""
    bpy.context.view_layer.update()
    pb = p.pb[name]
    mw = p.arm.matrix_world
    d = ((mw @ pb.tail) - (mw @ pb.head)).normalized()
    q = d.rotation_difference(Vector(direction).normalized())
    axis, ang = q.to_axis_angle()
    if ang > 1e-5:
        p.turn(name, math.degrees(ang), axis)


def trunk(p, b, st, ph, yaw, roll):
    lean = st["lean"]
    for bone, w in (("spine_01", 0.3), ("spine_02", 0.35), ("spine_03", 0.35)):
        p.turn(bone, lean * w - (st["tilt"] * w), X)
        p.turn(bone, yaw * (1.0 + st["counter"]) * w, Z)      # the chest turns against the pelvis
        p.turn(bone, (roll * 0.8 + st["side_lean"]) * w, Y)   # level the shoulders over the dropped hip; lean
    if st["retract"]:                                         # chest open: the upper back a little back
        p.turn("spine_03", -2.5, X)
    for s, sign in (("l", 1.0), ("r", -1.0)):
        if st["shrug"]:
            p.turn("clavicle_" + s, -sign * st["shrug"], Y)
        if st["retract"]:
            p.turn("clavicle_" + s, sign * st["retract"], Z)
    if st["arm"].get("bag") == "r":                           # the bag's shoulder drops a little
        p.turn("clavicle_r", -5.0, Y)


def world_rot(p, name):
    bpy.context.view_layer.update()
    return (p.arm.matrix_world @ p.pb[name].matrix).to_quaternion()


def head(p, b, st, ph, yaw):
    """The head held on the gaze: its world turn from rest brought to (pitch, yaw) wanted, 60% in the neck."""
    w = TAU * (ph - STRIKE_L - st["duty"] * 0.5)
    pitch = st["head"] + st["head_bob"] * math.cos(2 * w + 0.5)
    if st.get("neck_fwd"):                                    # the head carried forward: the neck tips, the head looks up
        p.turn("neck_01", st["neck_fwd"], X)
    want = Quaternion(Z, math.radians(-0.25 * yaw)) @ Quaternion(X, math.radians(pitch))
    rest = b.rest_mats["head"].to_quaternion()
    for bone, share in (("neck_01", 0.0 if st.get("neck_fwd") else 0.6), ("head", 1.0)):
        if share <= 0.0:
            continue
        cur = world_rot(p, "head") @ rest.inverted()
        c = want @ cur.inverted()
        axis, ang = c.to_axis_angle()
        if ang > 1e-5:
            p.turn(bone, math.degrees(ang) * share, axis)


def m_of(p, name):
    bpy.context.view_layer.update()
    return p.arm.matrix_world @ p.pb[name].matrix


def carried(p, b, bone, rest_pt):
    """A point fixed to a bone (given in rest), where it is now."""
    return m_of(p, bone) @ (b.rest_mats[bone].inverted() @ rest_pt)


def arm_ik(p, s, sh, el, wr):
    """The arm to an elbow and wrist position (the elbow's side from the elbow we laid out), the upper arm then turned
    about its own length so the elbow folds the way it can (the forearm toward the arm's front, as at rest: the IK's
    shortest-way aim leaves the arm's twist anywhere, and reaching behind the back it bent the elbow backward)."""
    d = (wr - sh).normalized()
    pole = (el - sh) - d * (el - sh).dot(d)
    p.ik("upperarm_" + s, "lowerarm_" + s, "hand_" + s, wr, pole if pole.length > 1e-5 else Vector((0, 1, 0)))
    up = "upperarm_" + s
    e = p.head("lowerarm_" + s)
    ax = (e - p.head(up)).normalized()
    want = (wr - e) - ax * (wr - e).dot(ax)
    if want.length < 1e-3:                                    # straight: nothing to fold
        return
    front = m_of(p, up).to_3x3() @ (p.rest_front[s])
    front = front - ax * front.dot(ax)
    a = math.degrees(front.normalized().angle(want.normalized()))
    if front.cross(want).dot(ax) < 0:
        a = -a
    p.turn(up, a, ax)
    p.aim("lowerarm_" + s, "hand_" + s, wr - p.head("lowerarm_" + s))


def swing_arm(p, b, st, s, sign, ph):
    a = st["arm"]
    uneven = 1.0 + (a.get("uneven", 0.0) if s == "l" else 0.0)
    base = STRIKE_L + (0.0 if s == "r" else 0.5)              # the right arm forward as the left heel lands
    swing = a["off"] + a["amp"] * uneven * math.cos(TAU * (ph - base - a["lag"]))
    fwd = max(0.0, math.cos(TAU * (ph - base - a["lag"] - 0.06)))   # the forearm follows through a little later
    elbow = a["elbow0"] + a["elbow1"] * fwd
    p.turn("clavicle_" + s, -sign * 2.5 * (swing - a["off"]) / max(a["amp"], 1.0), Z)
    sh = p.head("upperarm_" + s)
    ab, sw, e = math.radians(a["abd"]), math.radians(swing), math.radians(swing + elbow)
    el = sh + Vector((sign * math.sin(ab), -math.sin(sw) * math.cos(ab), -math.cos(sw) * math.cos(ab))) * b.upper
    inward = a["inward"] * max(0.0, math.sin(sw)) / max(math.sin(math.radians(a["amp"] + a["off"])), 0.1)
    fd = Vector((sign * math.sin(ab) * 0.6 - sign * inward * 3.0, -math.sin(e), -math.cos(e))).normalized()
    wr = el + fd * b.fore
    arm_ik(p, s, sh, el, wr)
    fore = (p.head("hand_" + s) - p.head("lowerarm_" + s)).normalized()
    palm = Vector((-sign, 0.45, 0.0))                         # toward the thigh, turned a little back
    # the wrist bent a little toward the palm
    hd = (fore + palm.normalized() * math.tan(math.radians(a["wrist"]))).normalized()
    p.hand(s, hd, palm, 0.5)
    c, t = CURLS[st["fingers"]]
    p.curl(s, c, thumb=t)


def bag_arm(p, b, st, s, sign, ph):
    """The bag's arm: hanging near straight (elbow ~10 deg), the hand ~8 cm out from the thigh, swinging +-6 deg."""
    sh = p.head("upperarm_" + s)
    base = STRIKE_L + (0.0 if s == "r" else 0.5)
    swing = 1.0 + 6.0 * math.cos(TAU * (ph - base - 0.08))
    elbow = math.radians(10.0 + 1.5 * math.cos(TAU * (ph - base - 0.14)))
    reach = math.sqrt(b.upper ** 2 + b.fore ** 2 + 2 * b.upper * b.fore * math.cos(elbow))
    want_x = st["bag_x"] * sign
    sw = math.radians(swing)
    # the arm out from the body by as much as puts the hand where the bag hangs
    dz = -math.cos(sw)
    dx = (want_x - sh.x) / reach
    dx = max(-0.6, min(0.6, dx))
    d = Vector((dx, -math.sin(sw) * math.sqrt(max(1 - dx * dx, 0.0)), dz * math.sqrt(max(1 - dx * dx, 0.0))))
    wr = sh + d.normalized() * reach
    # the elbow bent the natural way: behind the shoulder-wrist line and a little out
    mid = sh + (wr - sh) * (b.upper / (b.upper + b.fore))
    el = mid + Vector((sign * 0.3, 1.0, 0.0)).normalized() * 0.01
    arm_ik(p, s, sh, el, wr)
    p.hand(s, Vector((0.0, -0.12, -1.0)), Vector((-sign * 0.5, 1.0, 0.0)), 0.5)   # palm in and back on the handle
    c, t = CURLS["grip"]
    p.curl(s, c, thumb=t)


def pockets(p, b, st, ph):
    for s, sign in (("l", 1.0), ("r", -1.0)):
        pk = st["pocket_" + s]
        # the pocket rides on the pelvis and partly on the thigh as it swings
        tgt = carried(p, b, "pelvis", pk) * 0.35 + carried(p, b, "thigh_" + s, pk) * 0.65
        sh = p.head("upperarm_" + s)
        wr = tgt
        d = (wr - sh)
        mid = sh + d * (b.upper / (b.upper + b.fore))
        el = mid + Vector((sign * 0.7 * st["arm"].get("elbow_out", 1.0), 1.0, 0.0)).normalized() * 0.1  # elbows a little out and back
        arm_ik(p, s, sh, el, wr)
        # the fingers down the front of the thigh as it swings, slanting in along the pocket's line, palm on it
        down = (p.head("calf_" + s) - p.head("thigh_" + s)).normalized()
        fd = down + Vector((-sign * 0.55, -0.12, 0.0))
        p.hand(s, fd, Vector((sign * 0.3, 1.0, 0.0)), 0.5)
        c, t = CURLS["pocket"]
        p.curl(s, c, thumb=t)


def back_hands(p, b, st, ph):
    """The right hand behind on the small of the back, the left holding its wrist."""
    rw = carried(p, b, "pelvis", st["back_r"])
    lw = carried(p, b, "pelvis", st["back_l"])
    for s, sign, wr in (("r", -1.0, rw), ("l", 1.0, lw)):
        sh = p.head("upperarm_" + s)
        d = wr - sh
        mid = sh + d * (b.upper / (b.upper + b.fore))
        el = mid + Vector((sign * 1.0, 0.35, 0.0)).normalized() * (0.16 * st["arm"].get("elbow_out", 1.0))
        arm_ik(p, s, sh, el, wr)
    pm = m_of(p, "pelvis").to_quaternion() @ b.rest_mats["pelvis"].to_quaternion().inverted()
    p.hand("r", pm @ Vector((0.75, 0.15, -0.65)), pm @ Vector((0.0, 1.0, 0.25)), 0.5)
    c, t = CURLS["relax"]
    p.curl("r", c, thumb=t)
    p.hand("l", pm @ Vector((-1.0, 0.1, -0.3)), pm @ Vector((0.0, -1.0, 0.2)), 0.5)
    c, t = CURLS["grip"]
    p.curl("l", c, thumb=t)


def heavy_bvh(b):
    """standin_rig's heavy body's surface scaled to the rig's pelvis height (talk_clips.heavy_surface), cached."""
    if getattr(b, "_heavy", None) is None:
        import talk_clips
        b._heavy = talk_clips.heavy_surface(b)
    return b._heavy


def measure_hands(b, st, name):
    """Where the hands that rest on the body go (rest coordinates), from the body's surface (st["arm"]["build"]
    "heavy": a heavy build's)."""
    surface = b.surface
    if st["arm"].get("build") == "heavy":
        bvh = heavy_bvh(b)

        def surface(origin, direction):
            return bvh.ray_cast(Vector(origin), Vector(direction).normalized(), 3.0)[0]
    if st["arm"].get("kind") == "pockets":
        for s, sign in (("l", 1.0), ("r", -1.0)):
            x = sign * b.hip_x * 1.5 * st["arm"].get("pocket_x", 1.0)
            z = b.pelvis.z - 0.01                             # the pocket's mouth, about the hip bone
            hit = surface((x, -1.0, z), (0, 1, 0))
            y = (hit.y if hit else b.hip.y - 0.12) - 0.062      # the palm's thickness out from the body
            st["pocket_" + s] = Vector((x, y, z))
            log("%s: %s pocket at (%.3f, %.3f, %.3f)" % (name, s, x, y, z))
    if st["arm"].get("kind") == "back":
        z = b.pelvis.z + 0.05
        hit = surface((0.0, 1.0, z), (0, -1, 0))
        yb = hit.y if hit else b.pelvis.y + 0.12
        st["back_r"] = Vector((-0.3 * b.hip_x, yb + 0.05, z))
        st["back_l"] = st["back_r"] + Vector((0.07, 0.035, 0.01))
        log("%s: small of the back at y %.3f z %.3f" % (name, yb, z))
    if st["arm"].get("bag"):
        # the thigh's outside where the hand hangs; the hand's middle ~8 cm out plus the hand's half thickness
        sh = b.rest_mats["upperarm_r"].translation
        z = sh.z - (b.upper + b.fore) - 0.6 * b.hand_len      # the hand's middle, hanging
        hit = b.surface((-1.0, b.hip.y, z), (1, 0, 0))
        xo = -(hit.x) if hit else b.hip_x + 0.08
        st["bag_x"] = xo + 0.08 + 0.03                        # the hand ~8 cm off the thigh (its middle a bit more)
        log("%s: thigh's outside %.3f at z %.3f, the bag hand at x %.3f" % (name, xo, z, st["bag_x"]))


def pose(p, b, st, ph):
    p.reset()
    yaw, roll = pelvis(p, b, st, ph)
    legs(p, b, st, ph)
    trunk(p, b, st, ph, yaw, roll)
    kind = st["arm"].get("kind")
    if kind == "pockets":
        pockets(p, b, st, ph)
    elif kind == "back":
        back_hands(p, b, st, ph)
    else:
        for s, sign in (("l", 1.0), ("r", -1.0)):
            if st["arm"].get("bag") == s:
                bag_arm(p, b, st, s, sign, ph)
            else:
                swing_arm(p, b, st, s, sign, ph)
    head(p, b, st, ph, yaw)


def prepare(p, b, name):
    st = style(name)
    place_feet(b, st)
    measure_hands(b, st, name)
    zlo, zhi = solve_height(p, b, st)
    # the swing's lowest toe over the floor
    low = 9.0                                                 # the swinging foot's lowest point over the floor
    for i in range(1, st["frames"] * 4):                      # (mid-swing: away from the toe-off and the strike)
        s = st["duty"] + (1 - st["duty"]) * (0.25 + 0.5 * i / (st["frames"] * 4))
        a, pitch, toes = foot(b, st, s)
        for r in (b.r_ball, b.r_toe, b.r_heel):
            low = min(low, (a + pitched(r, pitch, 0.0)).z)
    log("%s: %.2f m/s, %d frames (%.2f steps/s, %.2f m a step), pelvis %.3f..%.3f (rest %.3f), mid-swing foot clears %.1f cm" % (
        name, st["belt"], st["frames"], 2 * FPS / st["frames"], st["belt"] * st["T"] / 2, zlo, zhi, b.pelvis.z,
        100 * low))
    return st


# ------------------------------------------------------------------------------------------------- preview

def preview(arm, p, b, sts, out, loops=False):
    from PIL import Image, ImageDraw
    sc = bpy.context.scene
    if arm.animation_data:
        arm.animation_data.action = None
    sc.render.engine = "CYCLES"                              # headless: no GPU, no EGL
    sc.cycles.device = "CPU"
    sc.cycles.samples = 8
    sc.cycles.use_denoising = False
    k = float(os.environ.get("GAITS_PV_SCALE", "1"))          # bigger frames to look closely
    sc.render.resolution_x, sc.render.resolution_y = int(240 * k), int(340 * k)
    sc.view_settings.view_transform = "Standard"
    wo = bpy.data.worlds.new("pv_w")
    wo.use_nodes = True
    wo.node_tree.nodes["Background"].inputs[0].default_value = (0.62, 0.66, 0.7, 1)
    sc.world = wo
    sun = bpy.data.objects.new("pv_sun", bpy.data.lights.new("pv_sun", "SUN"))
    sun.data.energy = 3.5
    sun.rotation_euler = (math.radians(40), math.radians(15), math.radians(35))
    sc.collection.objects.link(sun)

    def flat(name, verts, color):
        me = bpy.data.meshes.new(name)
        me.from_pydata(verts, [], [(0, 1, 2, 3)])
        o = bpy.data.objects.new(name, me)
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = color
        me.materials.append(m)
        sc.collection.objects.link(o)
        return o
    flat("ground", [(-2, -2, 0), (2, -2, 0), (2, 2, 0), (-2, 2, 0)], (0.45, 0.42, 0.38, 1))
    stripes = []
    for k in range(-8, 9):                                    # a stripe every 0.25 m along the walk
        y = k * 0.25
        stripes.append(flat("stripe", [(-0.6, y - 0.004, 0.001), (0.6, y - 0.004, 0.001), (0.6, y + 0.004, 0.001),
                        (-0.6, y + 0.004, 0.001)], (0.25, 0.24, 0.22, 1)))
    clay = bpy.data.materials.new("clay")
    clay.use_nodes = True
    clay.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.8, 0.58, 0.47, 1)
    for o in bpy.data.objects:
        if o.type == "MESH" and o.parent == arm:
            o.data.materials.clear()
            o.data.materials.append(clay)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = 2.0
    sc.collection.objects.link(cam)
    sc.camera = cam
    marks = []
    for s in "lr":
        marks.append(flat("mark_" + s, [(-0.03, -0.05, 0.002), (0.03, -0.05, 0.002), (0.03, 0.05, 0.002),
                                        (-0.03, 0.05, 0.002)],
                          (0.1, 0.35, 0.95, 1) if s == "l" else (0.95, 0.25, 0.08, 1)))
    os.makedirs(out, exist_ok=True)
    views = (("side", (4.0, 0.0, 0.9), (0.0, 0.0, 0.9)), ("front", (1.2, -3.8, 1.2), (0.0, 0.0, 0.9)))
    side_rows = []
    W, H = sc.render.resolution_x, sc.render.resolution_y
    for name, st in sts.items():
        sheet = Image.new("RGB", (W * 8, H * 2 + 24), (40, 40, 44))
        dr = ImageDraw.Draw(sheet)
        for j in range(8):
            ph = j / 8
            pose(p, b, st, ph)
            for mo, s in zip(marks, "lr"):
                sl = (ph - STRIKE_L - (0.0 if s == "l" else 0.5)) % 1.0
                planted = sl < st["duty"]
                bl = p.head("ball_" + s)
                mo.location = (bl.x, bl.y, 0.0)
                mo.hide_render = not planted
            for vi, (vn, eye, tgt) in enumerate(views):
                cam.location = eye
                cam.rotation_euler = (Vector(tgt) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
                fp = os.path.join(out, "_%s_%s_%d.png" % (name, vn, j))
                sc.render.filepath = fp
                bpy.ops.render.render(write_still=True)
                sheet.paste(Image.open(fp).convert("RGB"), (j * W, 24 + vi * H))
                os.remove(fp)
            dr.text((j * W + W - 64, 6), "ph %.3f" % ph, fill=(230, 230, 230))
        dr.text((6, 6), "%s  %.2f m/s  %.2f steps/s" % (name, st["belt"], 2 * FPS / st["frames"]),
                fill=(255, 220, 120))
        fp = os.path.join(out, name + ".png")
        sheet.save(fp)
        side_rows.append((name, sheet.crop((0, 0, W * 8, 24 + H))))
        log("preview " + os.path.relpath(fp, ROOT) if fp.startswith(ROOT) else "preview " + fp)
    if len(side_rows) > 1:
        allp = Image.new("RGB", (W * 8, len(side_rows) * (24 + H)), (40, 40, 44))
        for i, (n, im) in enumerate(side_rows):
            allp.paste(im, (0, i * (24 + H)))
        allp.save(os.path.join(out, "gaits_side.png"))
    if loops:
        # every frame of three cycles from a three-quarter view, the ground's stripes going back at the belt (a planted
        # foot that slides shows against them): <out>/<Clip>.webp, looping at 30 fps
        cam.location = (2.6, -2.6, 1.3)
        cam.rotation_euler = (Vector((0.0, 0.0, 0.85)) - Vector(cam.location)).to_track_quat("-Z", "Y").to_euler()
        for mo in marks:
            mo.hide_render = True
        for name, st in sts.items():
            frames = []
            n = st["frames"]
            for i in range(n):
                pose(p, b, st, i / n)
                for k, so in enumerate(stripes):
                    so.location.y = ((st["belt"] * i / FPS) % 0.25)
                fp = os.path.join(out, "_loop_%s_%d.png" % (name, i))
                sc.render.filepath = fp
                bpy.ops.render.render(write_still=True)
                im = Image.open(fp).convert("RGB")
                ImageDraw.Draw(im).text((6, 6), "%s %.2f m/s" % (name, st["belt"]), fill=(40, 40, 40))
                frames.append(im)
                os.remove(fp)
            fp = os.path.join(out, name + ".webp")
            frames[0].save(fp, save_all=True, append_images=frames[1:], duration=int(1000 / FPS), loop=0, quality=80)
            log("loop " + fp)
    p.reset()


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = argv[argv.index("--only") + 1].split(",") if "--only" in argv else None
    out_dir = argv[argv.index("--preview") + 1] if "--preview" in argv else None
    # --loops (with --preview): also a looping webp of each walk
    if "--standin" in argv:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.context.scene.render.fps = FPS
        import standin_rig
        arm = standin_rig.build()
    else:
        arm = poser.load()
    p = Poser(arm)
    b = Body(p, arm)
    sts, acts = {}, []
    for name in STYLES:
        if only and name not in only:
            continue
        st = prepare(p, b, name)
        sts[name] = st
        frames = []
        for i in range(st["frames"] + 1):
            pose(p, b, st, i / st["frames"])
            frames.append(p.snapshot())
        acts.append(poser.bake(arm, p, name, frames, prefix=PREFIX))
        arm.animation_data.action = None
    p.reset()
    if out_dir:
        preview(arm, p, b, sts, out_dir if os.path.isabs(out_dir) else os.path.join(ROOT, out_dir), "--loops" in argv)
    if "--no-export" not in argv and acts:
        p.reset()
        poser.export(arm, acts, os.path.join(ROOT, "Saved", "ClipSources", "gaits.glb"))


if __name__ == "__main__":
    main()
