"""Calm standing idles for the townsfolk: four slow, small loops (and two _Heavy variants) posed on the clips' body
(Guy_a) with poser.py, carried over to A_Human_Idle_* by retarget_clips.py (clips.json source "calm"). Background
people: nothing big, nothing quick.

    Blender -b -P blender/humans/calm_idles.py -- [--only Idle_Shift,Idle_Look] [--preview DIR] [--standin] [--no-export]

    --only      clip names (the glb then holds only those: re-run without it before the bake)
    --preview   contact strips DIR/<Clip>.png (8 moments of the loop, front over side) and DIR/calm_idles.png (all)
    --standin   pose on standin_rig.py's body instead of Guy_a's glb (the cloud; check only, never import that bake)
    --no-export skip Saved/ClipSources/calm.glb

    Idle_Shift  11 s  standing easy: the weight goes over onto one leg and later back, the free hip drops and its knee
                      bends (the heel peels a little), the shoulders tilt against the hips and settle after each shift,
                      the hands hang loose and trail the move; breathing
    Idle_Look   12 s  looking round: left (a glance up), ahead, right, a look back over the right shoulder, ahead; the
                      head leads and the chest follows a part of the way a beat later, the weight goes toward the side
                      looked to; the feet stay planted
    Idle_Cold    9 s  cold: shoulders up, elbows in, rubbing the palms together in front of the chest, the hands come up
                      to the mouth and a breath is blown into them once, back to rubbing; a small bounce on the knees
                      with the heels lifting
    Idle_Back   10 s  an older man waiting: the hands behind the back (the right holds the left wrist at the small of
                      the back), the chest open, a slow weight shift, once a slight rise onto the toes
    Idle_Cold_Heavy, Idle_Back_Heavy  the two for heavy builds: the rubbing hands as far out again as a heavy chest's
                      front stands out of the posing body's, the elbows out; the hands on a heavy back, the elbows wide
                      (build_dz: rays onto standin_rig's heavy body scaled to the rig and onto the rig's own mesh)

Every motion is a periodic function of the loop's time (sines with whole cycles per loop, or pkeys: a smooth periodic
curve through keys), so the last frame is the first frame's pose with the same velocity. The feet are planted: each
ball of the foot fixed on the floor, the foot turned out ~10 deg with its sole flat (rest pitch) unless the heel lifts
(the foot turning about the ball). The pelvis height comes from the legs: each leg's knee keeps at least KNEE deg of
bend (a smooth minimum over the two legs), so a knee never locks and the planted foot never floats or sinks.
Lengths are measured on the rig (no stand-in numbers), as run_clip.Body does.
Blender character space: faces -Y, its left is +X, up +Z; metres. In place, 30 fps.
"""
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import poser  # noqa: E402
from poser import X, Y, Z, FPS, ROOT, Poser  # noqa: E402

TAU = 2 * math.pi
KNEE = 6.0                    # deg: the least bend a standing knee keeps
RELAX = {"index": 18.0, "middle": 24.0, "ring": 28.0, "pinky": 33.0}


def log(m):
    print("CALM " + m, flush=True)


# ---------------------------------------------------------------------------------------------- curves

def wave(t, T, k, ph=0.0):
    """sin with k whole cycles over the loop (periodic)."""
    return math.sin(TAU * (k * t / T + ph))


def pkeys(t, T, keys):
    """A smooth periodic curve through (time, value) keys over a loop of T s: flat at holds and turning points (a pause
    stays a pause, no overshoot), a limited Catmull-Rom slope elsewhere; continuous in value and slope, also at the
    loop's seam."""
    n = len(keys)
    t %= T

    def key(i):
        q, r = divmod(i, n)
        return keys[r][0] + q * T, keys[r][1]

    def slope(i):
        (t0, v0), (t1, v1), (t2, v2) = key(i - 1), key(i), key(i + 1)
        d0, d1 = (v1 - v0) / (t1 - t0), (v2 - v1) / (t2 - t1)
        if d0 * d1 <= 0.0:
            return 0.0
        m = (v2 - v0) / (t2 - t0)
        return math.copysign(min(abs(m), 3.0 * min(abs(d0), abs(d1))), m)

    i = -1
    for j in range(n):
        if keys[j][0] <= t:
            i = j
    (ta, va), (tb, vb) = key(i), key(i + 1)
    h = tb - ta
    u = (t - ta) / h
    h00, h10, h01, h11 = 2 * u ** 3 - 3 * u ** 2 + 1, u ** 3 - 2 * u ** 2 + u, -2 * u ** 3 + 3 * u ** 2, u ** 3 - u ** 2
    return h00 * va + h10 * h * slope(i) + h01 * vb + h11 * h * slope(i + 1)


def softmin(a, b, k=0.004):
    m = min(a, b)
    return m - k * math.log(math.exp(-(a - m) / k) + math.exp(-(b - m) / k))


def rot(deg, axis):
    return Matrix.Rotation(math.radians(deg), 3, Vector(axis))


# ---------------------------------------------------------------------------------------------- the body

class Body:
    """Lengths, rest joints and rest bone orientations measured on the rig."""

    def __init__(self, p):
        p.reset()
        self.p = p
        bones = p.arm.data.bones
        self.rest_q = {b.name: b.matrix_local.to_quaternion() for b in bones}
        self.ankle = {s: p.head("foot_" + s) for s in "lr"}
        self.ball = {s: p.head("ball_" + s) for s in "lr"}
        self.thigh = (p.head("calf_l") - p.head("thigh_l")).length
        self.shin = (p.head("foot_l") - p.head("calf_l")).length
        self.upper = (p.head("lowerarm_l") - p.head("upperarm_l")).length
        self.fore = (p.head("hand_l") - p.head("lowerarm_l")).length
        self.pelvis = p.head("pelvis")
        self.toe0 = {}
        for s, sign in (("l", 1), ("r", -1)):
            d = self.ball[s] - self.ankle[s]
            self.toe0[s] = math.degrees(math.atan2(sign * d.x, -d.y))
        log("leg %.3f+%.3f, arm %.3f+%.3f, pelvis %.3f, ankle %.3f, rest toe-out %.1f deg" % (
            self.thigh, self.shin, self.upper, self.fore, self.pelvis.z, self.ankle["l"].z, self.toe0["l"]))

    def reach(self, knee):
        """Hip-to-ankle distance with the knee bent `knee` deg from straight."""
        a, b = self.thigh, self.shin
        return math.sqrt(a * a + b * b + 2 * a * b * math.cos(math.radians(knee)))


class Stance:
    """Where the feet stand: ankles `across` m apart, the left `along` m ahead of the right (negative: behind), each
    foot turned out `toe` deg. The ball of each foot is the fixed point."""

    def __init__(self, b, across=0.21, along=0.03, toe=10.0):
        self.toe = toe
        self.ball = {}
        for s, sign in (("l", 1), ("r", -1)):
            ankle = Vector((sign * across / 2, b.ankle[s].y - sign * along / 2, b.ankle[s].z))
            self.ball[s] = ankle + self.yaw(b, s) @ (b.ball[s] - b.ankle[s])

    def yaw(self, b, s):
        sign = 1 if s == "l" else -1
        return rot(sign * (self.toe - b.toe0[s]), Z)


def foot_pose(b, st, s, heel):
    """(ankle, foot rotation, ball rotation) for a planted foot with the heel lifted `heel` deg about the ball."""
    R = st.yaw(b, s)
    Rh = rot(heel, R @ X)
    ankle = st.ball[s] + Rh @ R @ (b.ankle[s] - b.ball[s])
    return ankle, (Rh @ R).to_quaternion(), R.to_quaternion()


def set_rot(p, name, q):
    """A bone's armature-space orientation (its joint stays where it is)."""
    pb = p.pb[name]
    h = p.head(name)
    pb.matrix = Matrix.Translation(h) @ q.to_matrix().to_4x4()
    bpy.context.view_layer.update()


def stand(p, b, st, t, px=0.0, py=0.0, roll=0.0, yaw=0.0, tilt=3.0, heel=(0.0, 0.0), knee=(KNEE, KNEE), dz=0.0):
    """The pelvis and legs: the pelvis at (px, py) from its rest, rolled (deg about Y: + drops the left hip), yawed
    (+ turns to the left), tilted forward `tilt` deg, as high as the legs allow with each knee bent at least knee[s];
    dz lowers it further (a bob). The feet planted per the stance."""
    p.reset()
    p.turn("pelvis", tilt, X)
    p.turn("pelvis", roll, Y)
    p.turn("pelvis", yaw, Z)
    feet = {s: foot_pose(b, st, s, heel[i]) for i, s in enumerate("lr")}
    pel = p.head("pelvis")
    hs = []
    for i, s in enumerate("lr"):
        off = p.head("thigh_" + s) - pel
        ankle = feet[s][0]
        d = b.reach(knee[i])
        dx, dy = b.pelvis.x + px + off.x - ankle.x, b.pelvis.y + py + off.y - ankle.y
        hs.append(ankle.z - off.z + math.sqrt(max(d * d - dx * dx - dy * dy, 0.0)))
    z = softmin(hs[0], hs[1]) - dz
    p.place("pelvis", Vector((b.pelvis.x + px, b.pelvis.y + py, z)))
    for s, sign in (("l", 1), ("r", -1)):
        ankle, qf, qb = feet[s]
        R = st.yaw(b, s)
        pole = R @ Vector((0.0, -1.0, 0.0)) + Vector((sign * 0.05, 0.0, 0.1))
        p.ik("thigh_" + s, "calf_" + s, "foot_" + s, ankle, pole)
        set_rot(p, "foot_" + s, qf @ b.rest_q["foot_" + s])
        set_rot(p, "ball_" + s, qb @ b.rest_q["ball_" + s])


def trunk(p, pitch=0.0, roll=0.0, yaw=0.0, w=(0.3, 0.35, 0.35)):
    """Bend the spine (deg about world axes, spread over spine_01..03): pitch + forward, roll + drops the left
    shoulder, yaw + turns to the left."""
    for bone, k in zip(("spine_01", "spine_02", "spine_03"), w):
        p.turn(bone, pitch * k, X)
        p.turn(bone, roll * k, Y)
        p.turn(bone, yaw * k, Z)


def breathe(p, br, k=1.0):
    """Breathing (br -1..1, + in): the chest lifts and opens, the shoulders rise a hair."""
    p.turn("spine_02", -0.6 * br * k, X)
    p.turn("spine_03", -0.8 * br * k, X)
    for s, sign in (("l", 1), ("r", -1)):
        p.turn("clavicle_" + s, -sign * 0.8 * br * k, Y)


def shoulders(p, up=0.0, fwd=0.0):
    """Clavicles: up (deg, + raises the shoulders), fwd (+ rounds them forward, - pulls them back)."""
    for s, sign in (("l", 1), ("r", -1)):
        p.turn("clavicle_" + s, -sign * up, Y)
        p.turn("clavicle_" + s, -sign * fwd, Z)


def head_to(p, b, yaw=0.0, pitch=0.0, roll=0.0, neck=0.4):
    """The head to a world orientation: yaw + left, pitch + down, roll + toward the left shoulder; `neck` of the turn
    in the neck, the rest in the head."""
    want = (rot(yaw, Z) @ rot(pitch, X) @ rot(-roll, Y)).to_quaternion() @ b.rest_q["head"]
    for bone, share in (("neck_01", neck), ("head", 1.0)):
        cur = (p.arm.matrix_world @ p.pb["head"].matrix).to_quaternion()
        d = want @ cur.inverted()
        axis, ang = d.to_axis_angle()
        if ang > math.pi:
            ang -= 2 * math.pi
        if abs(ang) > 1e-6:
            p.turn(bone, math.degrees(ang) * share, axis)


def chest_axes(p):
    """The chest's forward (horizontal) and left, from spine_03."""
    m = (p.arm.matrix_world @ p.pb["spine_03"].matrix).to_3x3() @ p.arm.data.bones["spine_03"].matrix_local.to_3x3().inverted()
    f = m @ Vector((0, -1, 0))
    f.z = 0
    f.normalize()
    return f, Vector((-f.y, f.x, 0.0))


def arm_ik(p, s, wrist, pole):
    """Two-bone IK for an arm, then the upper arm rolled about its own line so the elbow folds as a hinge: the forearm
    in the plane of the upper arm's front (its rest -Y, the T-pose's fold), never twisted against it in the elbow."""
    u, lo, h = "upperarm_" + s, "lowerarm_" + s, "hand_" + s
    p.ik(u, lo, h, wrist, pole)
    sh, el = p.head(u), p.head(lo)
    ud = (el - sh).normalized()
    n = Vector(wrist) - el
    n = n - ud * n.dot(ud)
    R = p.pb[u].matrix.to_3x3() @ p.arm.data.bones[u].matrix_local.to_3x3().inverted()
    f = R @ Vector((0, -1, 0))
    f = f - ud * f.dot(ud)
    if n.length > 1e-4 and f.length > 1e-4:
        a = math.degrees(f.angle(n))
        if f.cross(n).dot(ud) < 0:
            a = -a
        p.turn(u, a, ud)
        p.aim(lo, h, Vector(wrist) - p.head(lo))


def hang(p, b, s, fwd=0.0, out=7.0, elbow=13.0, swing=0.0, curl=0.0, twist=18.0, flex=12.0):
    """An arm hanging loose from the shoulder: the upper arm `fwd` deg forward and `out` deg out from straight down, the
    elbow bent `elbow` deg (forward), the arm swung `swing` deg toward the body's left (trailing a move), the palm toward the thigh turned
    `twist` deg toward the back, the wrist flexed `flex` deg, the fingers relaxed (+curl deg)."""
    sign = 1 if s == "l" else -1
    out += sign * swing
    F, L = chest_axes(p)
    sh = p.head("upperarm_" + s)
    down = Vector((0, 0, -1))
    ud = (down * math.cos(math.radians(fwd)) + F * math.sin(math.radians(fwd))).normalized()
    ud = (ud * math.cos(math.radians(out)) + L * (sign * math.sin(math.radians(out)))).normalized()
    fp = (F - ud * F.dot(ud)).normalized()
    e = math.radians(elbow)
    fd = (ud * math.cos(e) + fp * math.sin(e) - L * (sign * 0.04)).normalized()
    wrist = sh + ud * b.upper + fd * b.fore
    arm_ik(p, s, wrist, -F + L * (sign * 0.5))
    fd = (wrist - p.head("lowerarm_" + s)).normalized()
    tw = math.radians(twist)
    palm = -L * (sign * math.cos(tw)) - F * math.sin(tw)
    palm = (palm - fd * palm.dot(fd)).normalized()
    fing = (fd * math.cos(math.radians(flex)) + palm * math.sin(math.radians(flex))).normalized()
    p.hand(s, fing, palm, 0.5)
    p.curl(s, {k: v + curl for k, v in RELAX.items()}, thumb=14.0 + 0.3 * curl)


def reach_arm(p, s, wrist, fing, palm, pole, share=0.5):
    arm_ik(p, s, wrist, pole)
    p.hand(s, Vector(fing).normalized(), Vector(palm).normalized(), share)


# ---------------------------------------------------------------------------------------------- the clips

CLIPS = {}


def clip(name, T, heavy=False):
    """heavy: also a <name>_Heavy variant, posed for a heavy build's surface (b.dz: how much further out its front and
    back are than the posing body's, measured; zero for the plain clip)."""
    def deco(fn):
        CLIPS[name] = (fn, T, False)
        if heavy:
            CLIPS[name + "_Heavy"] = (fn, T, True)
        return fn
    return deco


NO_DZ = {"front": 0.0, "front_hi": 0.0, "back": 0.0, "side": 0.0}


def build_dz(p, b, kind="heavy"):
    """How much further out a build's (standin_rig `kind`, scaled to the rig's pelvis height, as
    talk_clips.heavy_surface) chest front (at the rubbing hands' height and at the armpits'), lower back (at the clasped
    hands') and waist side are than the posing body's own: rays onto both rest meshes."""
    import talk_clips
    from mathutils.bvhtree import BVHTree
    p.reset()                                         # the rest body (not the last clip's pose)
    if p.arm.animation_data:
        p.arm.animation_data.action = None
    own_mesh = max((o for o in bpy.data.objects if o.type == "MESH" and o.parent == p.arm), key=lambda o: len(o.data.vertices))
    dg = bpy.context.evaluated_depsgraph_get()
    ev = own_mesh.evaluated_get(dg)
    me = ev.to_mesh()
    own = BVHTree.FromPolygons([own_mesh.matrix_world @ v.co for v in me.vertices], [tuple(pl.vertices) for pl in me.polygons])
    ev.to_mesh_clear()
    other = talk_clips.heavy_surface(b) if kind == "heavy" else None
    z_rub = p.head("spine_03").z - 0.03
    z_hi = p.head("spine_03").z + 0.08
    z_back = p.head("spine_01").z + 0.02
    z_side = p.head("spine_01").z + 0.02

    def hit(bvh, o, d):
        loc = bvh.ray_cast(Vector(o), Vector(d), 3.0)[0]
        return loc

    out = {}
    for key, o, d, ax, sg in (("front", (0, -1.0, z_rub), (0, 1, 0), 1, -1), ("front_hi", (0, -1.0, z_hi), (0, 1, 0), 1, -1),
                              ("back", (0.03, 1.0, z_back), (0, -1, 0), 1, 1), ("side", (1.0, 0.0, z_side), (-1, 0, 0), 0, 1)):
        a, c = hit(own, o, d), hit(other, o, d)
        out[key] = (c[ax] - a[ax]) * sg if (a is not None and c is not None) else 0.0
    log("the %s build is out further than the posing body by: front %.3f, front (armpits) %.3f, back %.3f, side %.3f m"
        % (kind, out["front"], out["front_hi"], out["back"], out["side"]))
    return out


@clip("Idle_Shift", 11.0)
def idle_shift(p, b, t, T):
    st = Stance(b, across=0.21, along=-0.04, toe=10.0)       # the right foot a little ahead
    # the weight: +1 over the left leg, -1 over the right; holds drift a little
    W = [(0.0, 1.0), (2.7, 0.9), (4.7, -1.0), (7.5, -0.88), (9.5, 1.0)]
    w = pkeys(t, T, W)
    wl = pkeys(t - 0.35, T, W)                                 # the hands trail the move
    free_l = poser.ease((-w - 0.2) / 0.8)
    free_r = poser.ease((w - 0.2) / 0.8)
    # the shift starts in the pelvis: the hips slide ~4 cm over the standing foot and only then the free hip drops a
    # little and that knee softens (a big roll and heel lift read as a knee raised sideways)
    w_knee = pkeys(t - 0.3, T, W)
    free_l = poser.ease((-w_knee - 0.2) / 0.8)
    free_r = poser.ease((w_knee - 0.2) / 0.8)
    stand(p, b, st, t, px=0.038 * w, py=0.004 * wave(t, T, 1, 0.2), roll=-2.8 * w_knee, yaw=2.0 * w, tilt=3.0,
          heel=(3.0 * free_l, 3.0 * free_r), knee=(KNEE + 2.0 * free_l, KNEE + 2.0 * free_r))
    br = wave(t, T, 3, 0.1)
    trunk(p, pitch=1.5 + 0.4 * wave(t, T, 1), roll=4.0 * w, yaw=-2.0 * w + 1.0 * wave(t, T, 1, 0.6))
    breathe(p, br)
    settle = pkeys(t, T, [(0.0, 0.0), (3.9, 0.0), (4.6, 2.2), (5.9, -0.4), (7.0, 0.0), (8.8, 0.0), (9.6, 1.8), (10.6, -0.3)])
    shoulders(p, up=settle, fwd=1.5)
    head_to(p, b, yaw=2.5 * wave(t, T, 1, 0.3) + 1.0 * wave(t, T, 2, 0.1), pitch=2.0 + 1.2 * wave(t, T, 1, 0.75),
            roll=-0.8 * w)
    lag = 4.0 * (wl - w)
    fid = pkeys(t, T, [(0.0, 0.0), (6.0, 0.0), (6.6, 14.0), (7.6, 4.0), (8.3, 0.0)])     # the right fingers fidget once
    hang(p, b, "l", fwd=0.5 + 1.5 * wave(t, T, 1, 0.4), out=7.5 + 1.0 * w, elbow=12.0, swing=lag)
    hang(p, b, "r", fwd=2.0 + 1.5 * wave(t, T, 1, 0.9), out=7.5 - 1.0 * w, elbow=15.0, swing=lag, curl=fid)


@clip("Idle_Look", 12.0)
def idle_look(p, b, t, T):
    st = Stance(b, across=0.21, along=0.05, toe=11.0)        # the left foot a little ahead
    YAW = [(0.0, 0.0), (1.2, 0.0), (2.5, 38.0), (4.2, 35.0), (5.4, 2.0), (6.4, 0.0), (7.6, -40.0), (8.4, -42.0),
           (9.2, -66.0), (10.0, -64.0), (11.1, -3.0)]
    PITCH = [(0.0, 2.0), (2.5, 0.0), (3.3, -9.0), (4.2, -4.0), (5.4, 2.0), (7.6, 1.0), (9.2, -10.0), (10.0, -7.0),
             (11.1, 2.0)]
    hy, hp = pkeys(t, T, YAW), pkeys(t, T, PITCH)
    ty = 0.36 * pkeys(t - 0.3, T, YAW)                         # the chest follows a part of the way, a beat later
    w = 0.7 * math.tanh(pkeys(t - 0.6, T, YAW) / 30.0)         # the weight toward the side looked to
    stand(p, b, st, t, px=0.026 * w, roll=-3.0 * w, yaw=0.15 * ty + 1.5 * w, tilt=3.0, heel=(0.0, 0.0))
    trunk(p, pitch=1.5, roll=3.6 * w, yaw=0.85 * ty - 1.5 * w, w=(0.25, 0.35, 0.4))
    breathe(p, wave(t, T, 3, 0.3))
    shoulders(p, up=0.0, fwd=1.5)
    head_to(p, b, yaw=hy, pitch=hp, roll=0.05 * hy, neck=0.45)
    lag = 0.12 * (pkeys(t - 0.6, T, YAW) - pkeys(t - 0.3, T, YAW))    # the hands trail the chest's turn
    hang(p, b, "l", fwd=1.0, out=7.5 + 1.0 * w, elbow=13.0, swing=lag)
    hang(p, b, "r", fwd=1.5, out=7.5 - 1.0 * w, elbow=14.0, swing=lag)


@clip("Idle_Cold", 9.0, heavy=True)
def idle_cold(p, b, t, T):
    st = Stance(b, across=0.20, along=0.02, toe=8.0)
    e = pkeys(t, T, [(0.0, 0.0), (2.9, 0.0), (3.8, 1.0), (5.6, 1.0), (6.5, 0.0)])            # 1: hands at the mouth
    blow = pkeys(t, T, [(0.0, 0.0), (3.9, 0.0), (4.4, 1.0), (4.6, 1.0), (5.4, -1.0), (5.9, 0.0)])  # + in, - out
    bounce = 0.5 + 0.5 * wave(t, T, 14)                       # 1: up on the balls
    amp = 1.0 - 0.75 * e
    heel = 5.0 * bounce * amp
    knee = KNEE + 2.0 + 7.0 * (1.0 - bounce) * amp
    stand(p, b, st, t, px=0.010 * wave(t, T, 2, 0.1), roll=-1.2 * wave(t, T, 2, 0.1), tilt=4.0,
          heel=(heel, heel), knee=(knee, knee))
    trunk(p, pitch=5.0 + 2.0 * e - 1.5 * blow, roll=1.0 * wave(t, T, 2, 0.1))
    breathe(p, wave(t, T, 4, 0.2) * (1.0 - e), 0.8)
    shoulders(p, up=16.0 + 3.0 * blow + 0.8 * wave(t, T, 14, 0.2) * amp, fwd=5.0)
    head_to(p, b, yaw=1.5 * wave(t, T, 1, 0.2), pitch=4.0 + 9.0 * e + 2.0 * max(0.0, -blow), neck=0.5)
    # the hands: palms together, rubbing in front of the chest / cupped at the mouth
    F, L = chest_axes(p)
    up = Vector((0, 0, 1))
    chest = p.head("spine_03")
    face = (p.arm.matrix_world @ p.pb["head"].matrix).to_3x3() @ b.rest_q["head"].to_matrix().inverted() @ Vector((0, -1, 0))
    dz = getattr(b, "dz", NO_DZ)
    hv = 1.0 if dz["front"] > 0.01 else 0.0                   # _Heavy: before a heavy build's chest, elbows out
    c_rub = chest + F * (0.23 + dz["front"]) - up * 0.03
    c_blow = p.head("head") + face * (0.19 + 0.6 * dz["front_hi"]) - up * (0.01 + 0.02 * hv)
    centre = c_rub.lerp(c_blow, e)
    f_rub = (F * 0.6 + up * 0.8).normalized()
    f_blow = (up * 1.0 - face * 0.15).normalized()
    fing = f_rub.lerp(f_blow, e).normalized()
    rub = 0.024 * wave(t, T, 18) * amp
    side = 0.006 * wave(t, T, 18, 0.25) * amp
    for s, sign in (("l", 1), ("r", -1)):
        palm = (-L * sign + (F * -0.25) * e).normalized()
        across = fing.cross(palm).normalized()
        gap = 0.026 + 0.017 * e
        wrist = centre - fing * 0.065 + L * (sign * gap) + fing * (sign * rub) + across * (sign * side)
        pole = (L * (sign * (0.45 - 0.1 * e + 0.5 * hv)) + F * (0.1 - 0.2 * e + 0.25 * hv) - up * 1.0).normalized()
        reach_arm(p, s, wrist, fing, palm, pole)
        th = fing * 0.6 - F * 0.8 + up * 0.1                  # the thumbs up along the index, not across the palms
        p.aim("thumb_01_" + s, "thumb_02_" + s, th - palm * (palm.dot(th) - 0.02))
        p.curl(s, {"index": 10.0 + 3 * e, "middle": 11.0 + 4 * e, "ring": 11.0 + 3 * e, "pinky": 12.0},
               thumb=4.0 + 10 * e)


@clip("Idle_Back", 10.0, heavy=True)
def idle_back(p, b, t, T):
    st = Stance(b, across=0.22, along=0.0, toe=12.0)
    w = pkeys(t, T, [(0.0, 0.8), (2.2, 0.75), (4.2, -0.8), (5.9, -0.75), (6.9, 0.0), (8.6, 0.0)])
    rise = pkeys(t, T, [(0.0, 0.0), (6.9, 0.0), (7.5, 1.0), (8.0, 1.0), (8.7, 0.0)])
    heel = 11.0 * rise
    stand(p, b, st, t, px=0.026 * w, py=-0.012 * rise, roll=-3.0 * w, yaw=1.5 * w, tilt=1.5,
          heel=(heel, heel), knee=(KNEE + 1.0, KNEE + 1.0))
    trunk(p, pitch=-2.5 - 1.0 * rise, roll=3.6 * w, yaw=-1.5 * w + 1.5 * wave(t, T, 1, 0.3))
    breathe(p, wave(t, T, 3, 0.6), 1.1)
    shoulders(p, up=-1.0, fwd=-6.0)
    head_to(p, b, yaw=5.0 * wave(t, T, 1, 0.1) + 1.5 * wave(t, T, 2, 0.6), pitch=0.5 + 1.5 * wave(t, T, 1, 0.55) - 2.0 * rise,
            roll=-0.6 * w)
    # the hands at the small of the back: the left hangs (its back against the body), the right holds its wrist
    F, L = chest_axes(p)
    up = Vector((0, 0, 1))
    sp = p.head("spine_01")
    pel = (p.arm.matrix_world @ p.pb["pelvis"].matrix).to_3x3() @ b.rest_q["pelvis"].to_matrix().inverted()
    back = (pel @ Vector((0, 1, 0)))
    back.z = 0
    back.normalize()
    dz = getattr(b, "dz", NO_DZ)
    hv = 1.0 if dz["back"] > 0.005 or dz["side"] > 0.01 else 0.0     # _Heavy: on a heavy build's back, elbows wide
    lw = sp + back * (0.165 + dz["back"]) + L * 0.03 + up * (0.02 + 0.03 * hv)
    fl = (-up * 1.0 - L * 0.3 - back * 0.1).normalized()
    reach_arm(p, "l", lw, fl, back, (L * (0.9 + 0.6 * hv) + back * 0.8 - up * 0.1).normalized())
    p.curl("l", {"index": 12.0, "middle": 16.0, "ring": 20.0, "pinky": 24.0}, thumb=24.0)
    fr = (L * 1.0 - up * 0.3).normalized()
    grip = p.head("hand_l") + back * 0.03 - (p.head("hand_l") - p.head("lowerarm_l")).normalized() * 0.04
    rw = grip - fr * 0.055 - back * 0.0
    reach_arm(p, "r", rw, fr, -back, (-L * (0.9 + 0.6 * hv) + back * 0.8 - up * 0.1).normalized())
    p.curl("r", {"index": 48.0, "middle": 52.0, "ring": 55.0, "pinky": 58.0}, thumb=8.0)


# ---------------------------------------------------------------------------------------------- checks

def seg_dist(a, b, c, d):
    """Shortest distance between segments ab and cd."""
    u, v, w = b - a, d - c, a - c
    A, B, C, D, E = u.dot(u), u.dot(v), v.dot(v), u.dot(w), v.dot(w)
    den = A * C - B * B
    s = 0.0 if den < 1e-12 else min(max((B * E - C * D) / den, 0.0), 1.0)
    t = (B * s + E) / C if C > 1e-12 else 0.0
    if t < 0.0:
        t, s = 0.0, min(max(-D / A, 0.0), 1.0)
    elif t > 1.0:
        t, s = 1.0, min(max((B - D) / A, 0.0), 1.0)
    return ((a + u * s) - (c + v * t)).length


def hand_segs(p, s):
    """The hand's palm and finger segments with a radius (the stand-in's): [(a, b, r, name)]."""
    out = [(p.head("hand_" + s), p.head("middle_01_" + s), 0.016, "hand")]
    for f in ("index", "middle", "ring", "pinky", "thumb"):
        for i in (1, 2):
            out.append((p.head("%s_0%d_%s" % (f, i, s)), p.head("%s_0%d_%s" % (f, i + 1, s)), 0.009, "%s_0%d" % (f, i)))
    return out


def measure(p, b):
    """Per frame: the knees' and elbows' bend (deg) and how deep the hands are in each other (cm, finger capsules)."""
    def bend(u, l, e):
        a, k, w = p.head(u), p.head(l), p.head(e)
        return math.degrees((k - a).angle(w - k))
    m = {"knee": min(bend("thigh_" + s, "calf_" + s, "foot_" + s) for s in "lr"),
         "elbow": min(bend("upperarm_" + s, "lowerarm_" + s, "hand_" + s) for s in "lr")}
    pen = -1.0
    worst = ""
    for a0, a1, ra, na in hand_segs(p, "l"):
        for c0, c1, rc, nc in hand_segs(p, "r"):
            d = ra + rc - seg_dist(a0, a1, c0, c1)
            if d > pen:
                pen, worst = d, na + "/" + nc
    m["hands"] = pen * 100.0
    if os.environ.get("CALM_DEBUG") and pen > 0.012:
        log("hands %.3f %s" % (pen, worst))
    m["ball"] = {s: p.head("ball_" + s).copy() for s in "lr"}
    m["ankle_z"] = min(p.head("foot_" + s).z for s in "lr")
    return m


# ---------------------------------------------------------------------------------------------- preview

def preview(p, b, arm, name, fn, T, out_dir):
    """8 moments of the loop, front (a little from the left) over side: <out_dir>/<name>.png."""
    from PIL import Image
    sc = bpy.context.scene
    arm.animation_data.action = None
    if "pv_cam" not in bpy.data.objects:
        sc.render.engine = "CYCLES"                       # headless: no GPU, no EGL (sail_preview.py's way)
        sc.cycles.device = "CPU"
        sc.cycles.samples = 8
        sc.cycles.use_denoising = False
        sc.render.resolution_x, sc.render.resolution_y = 220, 330
        sc.view_settings.view_transform = "Standard"
        wo = bpy.data.worlds.new("pv_w")
        wo.use_nodes = True
        wo.node_tree.nodes["Background"].inputs[0].default_value = (0.62, 0.66, 0.7, 1)
        sc.world = wo
        sun = bpy.data.objects.new("pv_sun", bpy.data.lights.new("pv_sun", "SUN"))
        sun.data.energy = 3.5
        sun.rotation_euler = (math.radians(40), math.radians(15), math.radians(35))
        sc.collection.objects.link(sun)
        cam = bpy.data.objects.new("pv_cam", bpy.data.cameras.new("pv_cam"))
        cam.data.type = "ORTHO"
        cam.data.ortho_scale = 2.0
        sc.collection.objects.link(cam)
        sc.camera = cam

        def mat(nm, col):
            m = bpy.data.materials.new(nm)
            m.use_nodes = True
            m.node_tree.nodes["Principled BSDF"].inputs[0].default_value = col + (1.0,)
            return m
        me = bpy.data.meshes.new("pv_floor")
        me.from_pydata([(-1.2, -1.2, 0), (1.2, -1.2, 0), (1.2, 1.2, 0), (-1.2, 1.2, 0)], [], [(0, 1, 2, 3)])
        me.materials.append(mat("pv_ground", (0.45, 0.42, 0.37)))
        sc.collection.objects.link(bpy.data.objects.new("pv_floor", me))
        clay = mat("pv_clay", (0.8, 0.58, 0.48))
        for o in bpy.data.objects:
            if o.type == "MESH" and o.parent == arm:
                o.data.materials.clear()
                o.data.materials.append(clay)
    cam = bpy.data.objects["pv_cam"]
    tiles = {}
    for j in range(8):
        fn(p, b, T * j / 8, T)
        for view, yaw in (("front", 25.0), ("side", 90.0)):
            y = math.radians(yaw)
            cam.location = (4 * math.sin(y), -4 * math.cos(y), 0.95)
            cam.rotation_euler = (math.radians(90), 0, y)
            f = os.path.join(out_dir, "_%s_%s_%d.png" % (name, view, j))
            sc.render.filepath = f
            bpy.ops.render.render(write_still=True)
            tiles[(view, j)] = f
    W, H = sc.render.resolution_x, sc.render.resolution_y
    img = Image.new("RGB", (W * 8, H * 2 + 24), (40, 40, 44))
    from PIL import ImageDraw
    d = ImageDraw.Draw(img)
    for (view, j), f in tiles.items():
        img.paste(Image.open(f).convert("RGB"), (W * j, 24 + (0 if view == "front" else H)))
        os.remove(f)
        if view == "front":
            d.text((W * j + 6, 6), "%s  t=%.2f s" % (name if j == 0 else "", T * j / 8), fill=(230, 230, 230))
    path = os.path.join(out_dir, name + ".png")
    img.save(path)
    log("preview " + path)
    return path


# ---------------------------------------------------------------------------------------------- main

def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = argv[argv.index("--only") + 1].split(",") if "--only" in argv else None
    out_dir = argv[argv.index("--preview") + 1] if "--preview" in argv else None
    if "--standin" in argv:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.context.scene.render.fps = FPS
        import standin_rig
        arm = standin_rig.build()
    else:
        arm = poser.load()
    p = Poser(arm)
    b = Body(p)
    acts, sheets = [], []
    heavy_dz = None
    for name, (fn, T, heavy) in CLIPS.items():
        if only and name not in only:
            continue
        if heavy and heavy_dz is None:
            heavy_dz = build_dz(p, b, "heavy")
        b.dz = heavy_dz if heavy else NO_DZ
        n = int(round(T * FPS))
        frames, ms = [], []
        for i in range(n + 1):
            fn(p, b, i / FPS, T)
            frames.append(p.snapshot())
            ms.append(measure(p, b))
        slide = max((ms[i][("ball")][s] - ms[0]["ball"][s]).length for i in range(n + 1) for s in "lr") * 100
        log("%s: %.1f s, %d frames; knee >= %.1f deg, elbow >= %.1f deg, hands into each other %.1f cm (- apart), balls moved "
            "%.2f cm, lowest ankle %+.2f cm" % (
                name, T, n + 1, min(m["knee"] for m in ms), min(m["elbow"] for m in ms), max(m["hands"] for m in ms),
                slide, (min(m["ankle_z"] for m in ms) - b.ankle["l"].z) * 100))
        acts.append(poser.bake(arm, p, name, frames, prefix="Calm_"))
        arm.animation_data.action = None              # or the baked action plays over the next clip's posing
        if out_dir:
            os.makedirs(out_dir, exist_ok=True)
            sheets.append(preview(p, b, arm, name, fn, T, out_dir))
    if out_dir and len(sheets) > 1:
        from PIL import Image
        ims = [Image.open(f) for f in sheets]
        sheet = Image.new("RGB", (max(i.width for i in ims), sum(i.height for i in ims)), (40, 40, 44))
        y = 0
        for i in ims:
            sheet.paste(i, (0, y))
            y += i.height
        sheet.save(os.path.join(out_dir, "calm_idles.png"))
    if "--no-export" not in argv and acts:
        p.reset()
        poser.export(arm, acts, os.path.join(ROOT, "Saved", "ClipSources", "calm.glb"))


if __name__ == "__main__":
    main()
