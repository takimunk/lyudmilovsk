"""Standing conversation clips for the townsfolk, three to speak and three to listen, each a different person, posed on
the clips' body (Guy_a) with poser.py like calm_idles.py, carried over to A_Human_<Clip> by retarget_clips.py
(clips.json source "talk", actions Talk_<Clip> in Saved/ClipSources/talk_clips.glb).

    Blender -b -P blender/humans/talk_clips.py -- [--standin] [--only Talk_Calm,Listen_Hip] [--preview DIR] [--loops]
                                                  [--bodies adult,child,slim,heavy,old] [--step 1] [--no-export]

    --standin   pose on standin_rig.py's body instead of Guy_a's glb (the cloud; check only, never import that bake)
    --only      clip names (the glb then holds only those: re-run without it before the bake)
    --preview   contact sheets DIR/<Clip>.png (8 moments of the loop: the bodies side by side from three-quarters, then
                the posing body from the side) and with --loops DIR/<Clip>.webp (every frame of the loop, the bodies
                side by side, 30 fps; --step 2 renders every second frame at 15 fps for a quick look)
    --bodies    with --standin: the stand-in kinds shown (standin_rig.build(kind)): the clip is posed once on the adult
                and played on each as the game plays a shared clip (the bones' local turns, the pelvis' translation
                scaled by the kind's pelvis height)
    --no-export skip Saved/ClipSources/talk_clips.glb

Speaking (the game plays one while it's the person's turn, ANpcBody::Drive EPersonPose::Talk):
    Talk_Calm     10 s  a reserved person: small gestures from the waist, one hand at a time, the other hanging; a
                        pinch to make a point; the voice's stresses nod in the head and the chest
    Talk_Lively   10 s  a warm talker: both hands up, palms open and up to offer, a count on the fingers (one, two,
                        three), a shrug with the palms up, leaning in to the listener
    Talk_Explain  11 s  explaining the way: the left hand in the trouser pocket, the weight on the left leg; the right
                        hand shapes a thing, points off once (the head goes with it), chops out "here ... and there"
Listening:
    Listen_Clasp  10 s  the hands loosely clasped in front at the belt (the right over the left), small nods, the
                        weight going slowly from leg to leg, a thumb fidgeting
    Listen_Hip     9 s  the right fist's knuckles on the right hip, the weight on the right leg, the head tilted a
                        little, a nod now and then; the left arm hangs
    Listen_Chin   12 s  thinking: the right forearm across the waist holding the left elbow, the left hand's curled
                        fingers at the chin, rubbing it once, one slow nod

The game puts the head's look at the partner and the mouth on top (LyudBodyAnim.cpp: the head and chest turns, the
breathing): the clips keep the face ahead, the head moving only in small nods and tilts, the breathing shallow.
Every motion is a periodic function of the loop's time (calm_idles.pkeys, whole-cycle sines, wrapped accents), so the
loops are seamless in pose and velocity. Feet planted as calm_idles.stand (balls fixed, ankles ~21 cm across, soles
flat, knees >= 6 deg). Arms by IK with the elbow folding as a hinge (calm_idles.arm_ik); the wrist kept near the
forearm's line (flexed a little toward the palm, never bent back), the palm turned by the forearm and the wrist
together; the fingers' shape follows the gesture (an open palm, a pinch, a loose point, a loose fist). Hands that touch
the body (the hip, the pocket, the chin, each other) are pinned by a point of the hand to a point measured on the
body's surface and carried by its bone.
Lengths and surfaces are measured on the rig and its mesh (no stand-in numbers). Blender character space: faces -Y,
its left is +X, up +Z; metres. In place, 30 fps.
"""
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import poser  # noqa: E402
from poser import X, Y, Z, FPS, ROOT, Poser  # noqa: E402
import calm_idles as C  # noqa: E402
from calm_idles import wave, pkeys, Stance, stand, trunk, breathe, shoulders, head_to, chest_axes, arm_ik, KNEE  # noqa: E402

TAU = 2 * math.pi
PREFIX = "Talk_"
UP = Vector((0, 0, 1))

# finger shapes: curl deg at the first joint (index, middle, ring, pinky) and the thumb
SHAPES = {
    "relax": (18.0, 24.0, 28.0, 33.0, 14.0),
    "soft": (12.0, 17.0, 22.0, 28.0, 10.0),     # a talking hand at rest
    "open": (5.0, 8.0, 12.0, 17.0, 4.0),        # the palm offered
    "pinch": (40.0, 34.0, 44.0, 52.0, 18.0),    # thumb to index (the thumb aimed by pinch())
    "point": (3.0, 62.0, 72.0, 78.0, 24.0),     # a loose point with the index
    "fist": (56.0, 62.0, 66.0, 70.0, 24.0),     # a loose fist (the knuckles on the hip)
    "chin": (44.0, 66.0, 74.0, 80.0, 6.0),      # the fingers curled at the chin, the thumb along the jaw
    "cup": (34.0, 38.0, 42.0, 46.0, 16.0),      # holding the other's elbow / hand
}


def log(m):
    print("TALK " + m, flush=True)


# ---------------------------------------------------------------------------------------------- curves

def accents(t, T, times, w=0.11):
    """Short stresses (0..1 bumps) at given times, periodic over the loop."""
    v = 0.0
    for ti in times:
        d = (t - ti + T / 2) % T - T / 2
        v += math.exp(-0.5 * (d / w) ** 2)
    return v


def track(t, T, keys):
    """A pose dict interpolated through keys [(time, dict)] with pkeys per field (every dict has the same fields)."""
    out = {}
    for f in keys[0][1]:
        out[f] = pkeys(t, T, [(k, d[f]) for k, d in keys])
    return out


def P(base, **kw):
    d = dict(base)
    d.update(kw)
    return d


def G(f, o, u, palm=(0.0, -1.0, 0.0), flex=10.0, shape="soft", el=0.45, share=0.5):
    """An arm's pose: the wrist (f forward, o out to its own side, u up) from the shoulder in the chest's frame in arm
    lengths; the palm's way (forward, out, up); the wrist flexed `flex` deg toward the palm; a finger shape; the
    elbow's pole out-weight; the forearm's share of the palm's turn."""
    i, m, r, k, th = SHAPES[shape] if isinstance(shape, str) else shape
    return dict(f=f, o=o, u=u, pf=palm[0], po=palm[1], pu=palm[2], flex=flex, i=i, m=m, r=r, k=k, th=th, el=el,
                share=share)


REST = G(0.06, 0.14, -0.98, palm=(-0.3, -1.0, 0.0), flex=12.0, shape="relax", el=0.5)


# ---------------------------------------------------------------------------------------------- the body

class Body(C.Body):
    """calm_idles.Body plus the rest bones' world matrices and the body's surface (rest), for the hands that touch."""

    def __init__(self, p):
        super().__init__(p)
        self.A = self.upper + self.fore
        self.rest_mats = {b.name: (p.arm.matrix_world @ b.matrix).copy() for b in p.pb}
        mesh = max((o for o in bpy.data.objects if o.type == "MESH" and o.parent == p.arm),
                   key=lambda o: len(o.data.vertices))
        dg = bpy.context.evaluated_depsgraph_get()
        ev = mesh.evaluated_get(dg)
        me = ev.to_mesh()
        mw = mesh.matrix_world
        self.bvh = BVHTree.FromPolygons([mw @ v.co for v in me.vertices], [tuple(pl.vertices) for pl in me.polygons])
        ev.to_mesh_clear()
        self.hand_len = (p.head("middle_01_l") - p.head("hand_l")).length

    def hit(self, origin, direction):
        """(point, outward normal) where a ray from outside meets the rest body, or None."""
        loc, nor, _, _ = self.bvh.ray_cast(Vector(origin), Vector(direction).normalized(), 3.0)
        if loc is None:
            return None
        return loc, nor.normalized()


def m_of(p, name):
    bpy.context.view_layer.update()
    return p.arm.matrix_world @ p.pb[name].matrix


def carried(p, b, bone, rest_pt):
    """A point fixed to a bone (given in rest), where it is now."""
    return m_of(p, bone) @ (b.rest_mats[bone].inverted() @ Vector(rest_pt))


def carried_dir(p, b, bone, rest_dir):
    return (m_of(p, bone).to_3x3() @ b.rest_mats[bone].to_3x3().inverted() @ Vector(rest_dir)).normalized()


def tip(p, name):
    """A finger bone's tail (the fingertip for *_03)."""
    bpy.context.view_layer.update()
    return p.arm.matrix_world @ p.pb[name].tail


# ---------------------------------------------------------------------------------------------- arms

ARM_BONES = ("upperarm", "lowerarm", "hand") + tuple("%s_0%d" % (f, i) for f in ("index", "middle", "ring", "pinky", "thumb")
                                                     for i in (1, 2, 3))


def reset_arm(p, s):
    for n in ARM_BONES:
        b = p.pb[n + "_" + s]
        b.rotation_mode = "QUATERNION"
        b.matrix_basis = Matrix()
    bpy.context.view_layer.update()


def frame(p):
    """The chest's (forward, left, up) as calm_idles.chest_axes, horizontal."""
    F, L = chest_axes(p)
    return F, L, UP


def orient(p, s, palm, flex, share=0.5, dev=0.0):
    """The hand along the forearm, flexed `flex` deg toward the palm and deviated `dev` deg toward the thumb's side,
    its palm turned toward `palm` (the forearm takes `share` of the turn)."""
    fd = (p.head("hand_" + s) - p.head("lowerarm_" + s)).normalized()
    pw = Vector(palm)
    pn = pw - fd * pw.dot(fd)
    if pn.length < 1e-4:
        pn = UP - fd * fd.z
    pn.normalize()
    fl = math.radians(flex)
    fing = fd * math.cos(fl) + pn * math.sin(fl)
    pal = pn * math.cos(fl) - fd * math.sin(fl)
    if abs(dev) > 1e-3:
        sign = 1 if s == "l" else -1
        # the thumb's side of the hand: across the palm toward the thumb (left hand palm down: thumb toward -Y)
        th = pal.cross(fing) * (-sign)
        dv = math.radians(dev)
        fing = fing * math.cos(dv) + th.normalized() * math.sin(dv)
    p.hand(s, fing.normalized(), pal, share)


def fingers(p, s, g):
    p.curl(s, {"index": g["i"], "middle": g["m"], "ring": g["r"], "pinky": g["k"]}, thumb=g["th"])


def pinch(p, s, amount=1.0):
    """The thumb's tip to the index' last joint (a precision grip); `amount` 0..1 blends from the shape's thumb."""
    if amount <= 0.01:
        return
    th = p.head("thumb_01_" + s)
    tgt = p.head("index_03_" + s) * 0.7 + p.head("index_02_" + s) * 0.3
    cur = p.head("thumb_03_" + s) - th
    want = tgt - th
    d = cur.lerp(want.normalized() * cur.length, amount)
    p.aim("thumb_01_" + s, "thumb_03_" + s, d)


def gesture(p, b, s, g, F=None, L=None, wrist=None):
    """An arm to a G() pose in the chest's frame."""
    sign = 1 if s == "l" else -1
    if F is None:
        F, L, _ = frame(p)
    out = L * sign
    reset_arm(p, s)
    sh = p.head("upperarm_" + s)
    A = b.A
    if wrist is None:
        wrist = sh + F * (g["f"] * A) + out * (g["o"] * A) + UP * (g["u"] * A)
    pole = (-UP + out * g["el"] - F * 0.35).normalized()
    arm_ik(p, s, wrist, pole)
    palm = (F * g["pf"] + out * g["po"] + UP * g["pu"])
    if palm.length < 1e-4:
        palm = -out
    orient(p, s, palm.normalized(), g["flex"], g["share"])
    fingers(p, s, g)


def pin(p, s, feature, target, pose, iters=5, start=None):
    """Moves the wrist till a point of the hand (feature(): world) is at `target`: pose(wrist) poses the arm."""
    wrist = Vector(start) if start is not None else Vector(target)
    for _ in range(iters):
        pose(wrist)
        err = Vector(target) - feature()
        wrist = wrist + err
        if err.length < 0.002:
            break
    pose(wrist)
    return (Vector(target) - feature()).length


def arm_to(p, s, wrist, pole, palm, flex, shape, share=0.5, dev=0.0):
    reset_arm(p, s)
    arm_ik(p, s, wrist, pole)
    orient(p, s, palm, flex, share, dev)
    i, m, r, k, th = SHAPES[shape] if isinstance(shape, str) else shape
    p.curl(s, {"index": i, "middle": m, "ring": r, "pinky": k}, thumb=th)


# ---------------------------------------------------------------------------------------------- touch points (rest)

def heavy_surface(b):
    """A heavy build's surface for the _Heavy variants: standin_rig's heavy body, scaled to the posing rig's pelvis
    height, raycast instead of the rig's own (the clip still posed on the rig; the hands then touch a heavy body)."""
    import standin_rig
    before = set(bpy.data.objects)
    arm = standin_rig.build("heavy")
    k = b.pelvis.z / standin_rig.J["pelvis"][2]
    arm.scale = (k, k, k)
    bpy.context.view_layer.update()
    mesh = next(o for o in bpy.data.objects if o.type == "MESH" and o.parent == arm)
    dg = bpy.context.evaluated_depsgraph_get()
    ev = mesh.evaluated_get(dg)
    me = ev.to_mesh()
    mw = mesh.matrix_world
    bvh = BVHTree.FromPolygons([mw @ v.co for v in me.vertices], [tuple(pl.vertices) for pl in me.polygons])
    ev.to_mesh_clear()
    for o in set(bpy.data.objects) - before:
        bpy.data.objects.remove(o, do_unlink=True)
    return bvh


def touch_points(b, bvh=None):
    """Where the hands that touch the body go, measured on the rest body (or another surface): {name: (point, outward
    normal)}."""
    own = b.bvh
    if bvh is not None:
        b.bvh = bvh
    try:
        return _touch_points(b)
    finally:
        b.bvh = own


def _touch_points(b):
    t = {}
    pel = b.pelvis
    hip_x = abs(b.p.head("thigh_l").x)
    # the hip: the side of the body a little over the hip bone (the waist's top of the pelvis), slightly behind its
    # middle, where a fist's knuckles rest
    for s, sign in (("l", 1), ("r", -1)):
        z = pel.z + 0.045
        h = b.hit((sign * 1.0, pel.y + 0.01, z), (-sign, 0, 0))
        t["hip_" + s] = h if h else (Vector((sign * (hip_x + 0.07), pel.y, z)), Vector((sign, 0, 0)))
        # the front trouser pocket: on the front of the hip/thigh, out from the hip joint
        x = sign * hip_x * 1.45
        zp = pel.z - 0.055
        h = b.hit((x, -1.0, zp), (0, 1, 0))
        t["pocket_" + s] = h if h else (Vector((x, pel.y - 0.09, zp)), Vector((0, -1, 0)))
    # the belt's front (the clasped hands hover before it)
    h = b.hit((0.0, -1.0, pel.z + 0.02), (0, 1, 0))
    t["belt"] = h if h else (Vector((0, pel.y - 0.1, pel.z + 0.02)), Vector((0, -1, 0)))
    # the chin: the face's lowest front, found from in front at the height of the head's joint (the jaw's underside)
    hz = b.p.head("head").z
    h = b.hit((0.0, -1.0, hz + 0.012), (0, 1, 0))
    t["chin"] = h if h else (Vector((0, -0.09, hz)), Vector((0, -1, 0)))
    # the waist's front where a forearm crosses
    h = b.hit((0.0, -1.0, pel.z + 0.13), (0, 1, 0))
    t["waist"] = h if h else (Vector((0, pel.y - 0.1, pel.z + 0.13)), Vector((0, -1, 0)))
    for k, (pt, n) in list(t.items()):
        log("touch %-9s at (%.3f, %.3f, %.3f) normal (%.2f, %.2f, %.2f)" % (k, pt.x, pt.y, pt.z, n.x, n.y, n.z))
    return t


# ---------------------------------------------------------------------------------------------- shared bits

def speaker_head(p, b, t, T, acc, yaw=0.0, pitch=2.0, roll=0.0, k=1.0):
    """The head with the voice's stresses: a small dip on each accent, a slow drift."""
    head_to(p, b, yaw=yaw + 1.5 * wave(t, T, 1, 0.2), pitch=pitch + 3.2 * k * acc + 0.8 * wave(t, T, 2, 0.4),
            roll=roll + 1.0 * wave(t, T, 1, 0.65), neck=0.4)


def body_base(p, b, t, T, st, w, lean=0.0, acc=0.0, tilt=3.0, roll_k=1.0, py=0.0, knee_free=2.0, heel_free=2.0):
    """Pelvis, legs, trunk, breath and shoulders for a standing talker: w the weight (+1 left leg, -1 right)."""
    free_l = poser.ease((-w - 0.15) / 0.85)
    free_r = poser.ease((w - 0.15) / 0.85)
    stand(p, b, st, t, px=0.032 * w, py=py - 0.012 * lean, roll=-2.6 * w * roll_k, yaw=1.6 * w, tilt=tilt,
          heel=(heel_free * free_l, heel_free * free_r), knee=(KNEE + knee_free * free_l, KNEE + knee_free * free_r))
    trunk(p, pitch=1.5 + 4.0 * lean + 1.0 * acc, roll=3.4 * w * roll_k, yaw=-1.4 * w + 0.8 * wave(t, T, 1, 0.3))
    breathe(p, wave(t, T, 3, 0.15), 0.6)


# ---------------------------------------------------------------------------------------------- the clips

CLIPS = {}


def clip(name, T, touch=False):
    def deco(fn):
        CLIPS[name] = (fn, T, touch)
        return fn
    return deco


@clip("Talk_Calm", 10.0)
def talk_calm(p, b, t, T):
    st = Stance(b, across=0.21, along=-0.03, toe=10.0)
    W = [(0.0, 0.35), (3.5, 0.45), (5.6, -0.3), (8.4, -0.35)]
    w = pkeys(t, T, W)
    ACC = [1.95, 2.75, 3.45, 7.75, 8.45]                     # the stresses (the right hand beats on them)
    acc = accents(t, T, ACC)
    body_base(p, b, t, T, st, w, lean=0.1, acc=0.4 * acc)
    shoulders(p, up=0.4 * accents(t, T, [5.7], 0.25), fwd=2.0)
    speaker_head(p, b, t, T, acc, pitch=2.0, roll=-0.8 * w)
    F, L, _ = frame(p)
    # the right hand: up to the waist, beats, a palm turned up once, down; later a pinch to make a point
    rw = G(0.42, 0.12, -0.58, palm=(0.0, -0.8, 0.45), flex=12.0, shape="soft", el=0.5)
    ru = G(0.50, 0.17, -0.53, palm=(0.15, -0.25, 1.0), flex=6.0, shape="open", el=0.5, share=0.6)
    rp = G(0.47, 0.07, -0.49, palm=(0.0, -1.0, 0.25), flex=8.0, shape="pinch", el=0.45)
    R = [(0.0, REST), (1.05, REST), (1.7, rw), (3.0, P(rw, f=0.45)), (3.6, ru), (4.0, ru), (4.85, REST), (7.0, REST),
         (7.65, rp), (8.7, P(rp, f=0.49, o=0.09)), (9.4, REST)]
    g = track(t, T, R)
    dip = accents(t, T, ACC, 0.09) - 0.5 * accents(t + 0.16, T, ACC, 0.1)   # down on the stress, a lift before it
    g["u"] -= 0.035 * dip * min(1.0, abs(g["u"] - REST["u"]) * 4)
    gesture(p, b, "r", g, F, L)
    pinch(p, "r", poser.ease((t - 7.1) / 0.4) * poser.ease((9.3 - t) / 0.4))
    # the left hand: hangs; once a small level gesture (palm down: "now, wait") between the right's turns
    lw = G(0.40, 0.14, -0.62, palm=(0.1, -0.15, -1.0), flex=4.0, shape="soft", el=0.5)
    Lk = [(0.0, REST), (5.05, REST), (5.6, lw), (6.2, P(lw, f=0.42, o=0.18, u=-0.64)), (6.85, REST)]
    gesture(p, b, "l", track(t, T, Lk), F, L)


@clip("Talk_Lively", 10.0)
def talk_lively(p, b, t, T):
    st = Stance(b, across=0.22, along=0.05, toe=11.0)
    w = pkeys(t, T, [(0.0, -0.3), (2.6, -0.4), (4.6, 0.5), (7.0, 0.55), (8.8, -0.2)])
    lean = pkeys(t, T, [(0.0, 0.35), (1.8, 0.55), (2.8, 0.4), (4.9, 0.3), (5.9, 0.0), (6.6, 0.25), (7.5, 0.85),
                        (8.4, 0.8), (9.3, 0.4)])
    ACC = [1.25, 1.75, 2.3, 7.45, 7.95]
    acc = accents(t, T, ACC)
    shrug = pkeys(t, T, [(0.0, 0.0), (5.25, 0.0), (5.75, 1.0), (6.15, 1.0), (6.75, 0.0)])
    body_base(p, b, t, T, st, w, lean=lean, acc=0.6 * acc - 1.0 * shrug)
    shoulders(p, up=9.0 * shrug, fwd=2.0 + 1.5 * lean)
    speaker_head(p, b, t, T, acc + 0.0 * shrug, pitch=1.0 - 2.0 * shrug, roll=6.0 * shrug - 0.8 * w, k=1.2)
    F, L, _ = frame(p)
    # both hands up, palms open and up to offer; the left up for the count; both wide for the shrug; the right forward
    # and up ("you see?"); back to the ready pose
    rdy_r = G(0.44, 0.16, -0.55, palm=(0.0, -0.7, 0.6), flex=10.0, shape="soft", el=0.55)
    off_r = G(0.58, 0.30, -0.46, palm=(0.2, 0.1, 1.0), flex=4.0, shape="open", el=0.6, share=0.6)
    cnt_r = G(0.60, -0.06, -0.38, palm=(0.0, -0.6, -0.6), flex=6.0, shape="point", el=0.5)
    shr_r = G(0.42, 0.30, -0.42, palm=(0.1, 0.3, 1.0), flex=2.0, shape="open", el=0.4, share=0.6)
    you_r = G(0.70, 0.16, -0.36, palm=(0.35, -0.2, 1.0), flex=4.0, shape="open", el=0.5, share=0.6)
    rdy_l = G(0.42, 0.14, -0.58, palm=(0.0, -0.7, 0.6), flex=10.0, shape="soft", el=0.55)
    off_l = G(0.56, 0.28, -0.48, palm=(0.2, 0.1, 1.0), flex=4.0, shape="open", el=0.6, share=0.6)
    cnt_l = G(0.55, 0.02, -0.30, palm=(-0.75, -0.55, 0.15), flex=-2.0, shape="open", el=0.45, share=0.6)
    shr_l = G(0.42, 0.30, -0.42, palm=(0.1, 0.3, 1.0), flex=2.0, shape="open", el=0.4, share=0.6)
    R = [(0.0, rdy_r), (0.75, P(off_r, f=0.52, o=0.24)), (1.3, off_r), (2.35, P(off_r, o=0.34, f=0.6)), (2.9, rdy_r),
         (3.25, cnt_r), (4.7, cnt_r), (5.15, rdy_r), (5.75, shr_r), (6.15, shr_r), (6.75, rdy_r), (7.4, you_r),
         (8.1, P(you_r, f=0.66)), (8.8, rdy_r)]
    Lk = [(0.0, rdy_l), (0.8, P(off_l, f=0.50, o=0.22)), (1.35, off_l), (2.4, P(off_l, o=0.32, f=0.58)),
          (3.1, cnt_l), (4.75, cnt_l), (5.2, rdy_l), (5.8, shr_l), (6.2, shr_l), (6.85, rdy_l),
          (7.5, P(rdy_l, f=0.36, o=0.14, u=-0.66)), (8.6, P(rdy_l, f=0.38, o=0.14, u=-0.64)), (9.4, rdy_l)]
    gr, gl = track(t, T, R), track(t, T, Lk)
    beat = accents(t, T, ACC, 0.09) - 0.5 * accents(t + 0.16, T, ACC, 0.1)
    gr["u"] -= 0.03 * beat
    gl["u"] -= 0.02 * beat
    # the count: the left hand's fingers fold one by one as the right index touches each (index, middle, ring)
    cnt = poser.ease((t - 3.0) / 0.3) * poser.ease((4.95 - t) / 0.3)
    fold = [poser.ease((t - t0) / 0.3) * poser.ease((5.3 - t) / 0.7) for t0 in (3.55, 3.95, 4.35)]
    gl["i"] += 62.0 * fold[0]
    gl["m"] += 66.0 * fold[1]
    gl["r"] += 68.0 * fold[2]
    gl["k"] += 30.0 * fold[2]
    gesture(p, b, "l", gl, F, L)
    if cnt > 0.01:
        # which finger the right index goes to, a light tap down onto it (the tips are where they are now)
        k = pkeys(t, T, [(0.0, 0.0), (3.3, 0.0), (3.45, 0.0), (3.85, 1.0), (4.25, 2.0), (4.7, 2.0), (5.0, 0.0)])
        names = ("index", "middle", "ring")
        i0 = min(int(k), 1)
        u = k - i0
        tips = [tip(p, "%s_03_l" % n) for n in names]
        target = tips[i0].lerp(tips[i0 + 1], u)
        tap = 0.012 * (1 - abs(math.sin(math.pi * k)))       # on a finger: the tip pressed onto it
        target = target - L * 0.004 + UP * (0.012 - tap) - F * 0.006

        def pose_r(wr):
            gesture(p, b, "r", gr, F, L, wrist=wr)

        start = target - (tip(p, "index_03_r") - p.head("hand_r")) if t > 0 else None
        free = {}
        gesture(p, b, "r", gr, F, L)
        free["wr"] = p.head("hand_r")
        free["tip"] = tip(p, "index_03_r")
        goal = free["tip"].lerp(target, cnt)
        pin(p, "r", lambda: tip(p, "index_03_r"), goal, pose_r, start=free["wr"] + (goal - free["tip"]))
    else:
        gesture(p, b, "r", gr, F, L)


@clip("Talk_Explain", 11.0, touch=True)
def talk_explain(p, b, t, T):
    st = Stance(b, across=0.21, along=-0.05, toe=11.0)
    w = pkeys(t, T, [(0.0, 0.85), (4.0, 0.7), (6.0, 0.95), (9.5, 0.8)])      # on the left leg
    ACC = [1.5, 2.15, 5.55, 6.1, 7.55, 8.35]
    acc = accents(t, T, ACC)
    pt = pkeys(t, T, [(0.0, 0.0), (2.9, 0.0), (3.45, 1.0), (4.35, 1.0), (4.95, 0.0)])   # pointing off
    body_base(p, b, t, T, st, w, lean=0.05, acc=0.4 * acc, roll_k=1.1)
    trunk(p, yaw=-6.0 * pt)
    shoulders(p, up=0.0, fwd=1.5)
    speaker_head(p, b, t, T, acc, yaw=-22.0 * pt, pitch=2.0 - 2.0 * pt, roll=-1.5 * w)
    F, L, _ = frame(p)
    # the right hand explains
    rdy = G(0.44, 0.14, -0.57, palm=(0.0, -0.8, 0.5), flex=10.0, shape="soft", el=0.5)
    flat_a = G(0.55, 0.00, -0.50, palm=(0.05, 0.0, -1.0), flex=2.0, shape="open", el=0.45)
    flat_b = G(0.57, 0.24, -0.50, palm=(0.05, 0.0, -1.0), flex=2.0, shape="open", el=0.6)
    side = G(0.56, 0.22, -0.48, palm=(0.0, -1.0, 0.1), flex=4.0, shape="open", el=0.55)
    point = G(0.86, 0.40, -0.12, palm=(0.0, -0.45, -1.0), flex=2.0, shape="point", el=0.6)
    pin_ = G(0.48, 0.10, -0.50, palm=(0.0, -1.0, 0.3), flex=8.0, shape="pinch", el=0.5)
    chop_a = G(0.56, 0.02, -0.44, palm=(0.0, -1.0, 0.05), flex=2.0, shape="open", el=0.5)
    chop_b = G(0.58, 0.22, -0.44, palm=(0.0, -1.0, 0.05), flex=2.0, shape="open", el=0.6)
    R = [(0.0, rdy), (0.9, flat_a), (1.25, flat_a), (1.95, flat_b), (2.45, side), (2.8, P(side, f=0.6)),
         (3.45, point), (4.35, P(point, f=0.84)), (5.0, rdy), (5.35, pin_), (6.4, pin_), (6.95, chop_a),
         (7.6, P(chop_a, u=-0.52)), (7.95, chop_b), (8.4, P(chop_b, u=-0.52)), (9.0, P(chop_b, u=-0.47)),
         (9.9, rdy)]
    g = track(t, T, R)
    beat = accents(t, T, ACC, 0.09) - 0.5 * accents(t + 0.16, T, ACC, 0.1)
    g["u"] -= 0.03 * beat
    gesture(p, b, "r", g, F, L)
    pinch(p, "r", poser.ease((t - 5.1) / 0.35) * poser.ease((6.6 - t) / 0.35))
    pocket(p, b, "l")


def pocket(p, b, s):
    """The hand in the front trouser pocket: the palm's middle on the front of the hip/thigh, the fingers down and in
    along the pocket, the thumb out over its edge."""
    sign = 1 if s == "l" else -1
    pt, n = b.touch["pocket_" + s]
    tgt = carried(p, b, "pelvis", pt) * 0.4 + carried(p, b, "thigh_" + s, pt) * 0.6
    nn = (carried_dir(p, b, "pelvis", n) * 0.4 + carried_dir(p, b, "thigh_" + s, n) * 0.6).normalized()
    down = (p.head("calf_" + s) - p.head("thigh_" + s)).normalized()
    F, L, _ = frame(p)
    goal = tgt + nn * (0.044 if b.touch.get("heavy") else 0.036)                                    # the palm's middle over the cloth (hand half-thickness)

    def pose(wr):
        arm_to(p, s, wr, (L * sign * 0.8 + (-F) * 1.0 - UP * 0.2).normalized(), -nn, 14.0,
               (26.0, 32.0, 36.0, 40.0, 8.0), 0.5, dev=-8.0)
        fd = (p.head("middle_01_" + s) - p.head("hand_" + s)).normalized()
        want = (down - L * sign * 0.45).normalized()
        p.hand(s, (want - nn * want.dot(nn) + nn * 0.3).normalized(), -nn, 0.5)
        p.curl(s, {"index": 26.0, "middle": 32.0, "ring": 36.0, "pinky": 40.0}, thumb=8.0)

    def palm_mid():
        return (p.head("hand_" + s) + p.head("middle_01_" + s)) * 0.5

    pin(p, s, palm_mid, goal, pose, start=goal + UP * 0.06 + nn * 0.01)


@clip("Listen_Clasp", 10.0, touch=True)
def listen_clasp(p, b, t, T):
    st = Stance(b, across=0.21, along=0.02, toe=10.0)
    w = pkeys(t, T, [(0.0, 0.6), (2.4, 0.55), (5.0, -0.6), (7.4, -0.55)])
    nod = pkeys(t, T, [(0.0, 0.0), (1.7, 0.0), (1.95, 1.0), (2.2, 0.15), (2.45, 0.8), (2.8, 0.0), (6.6, 0.0),
                       (7.0, 1.0), (7.5, 0.0)])
    body_base(p, b, t, T, st, w, lean=0.0, acc=0.3 * nod, knee_free=3.0, heel_free=2.5)
    shoulders(p, up=-0.5, fwd=3.0)
    head_to(p, b, yaw=1.5 * wave(t, T, 1, 0.3), pitch=3.0 + 7.0 * nod + 0.8 * wave(t, T, 2, 0.1),
            roll=1.8 * wave(t, T, 1, 0.8) - 0.8 * w, neck=0.45)
    clasp(p, b, t, T)


def clasp(p, b, t, T):
    """The hands loosely clasped before the belt: the left hangs in, palm to the body, the right over it holding its
    fingers; the right thumb strokes the left's back now and then."""
    F, L, _ = frame(p)
    # before the belt, or (a heavy build: arms too short to clasp before the belly at the belt) resting on the
    # belly's front higher up
    key, gap, up, bone = ("waist", 0.075, -0.01, "spine_01") if b.touch.get("heavy") else ("belt", 0.10, 0.035, "pelvis")
    pt, n = b.touch[key]
    belt = carried(p, b, bone, pt)
    lw = belt + F * gap + L * 0.04 + UP * up + L * 0.004 * wave(t, T, 1, 0.3)
    fl = (-UP * 1.0 - L * 0.55 + F * 0.12).normalized()       # the left fingers down and across
    arm_to(p, "l", lw, (-UP * 0.5 + L * (1.6 if b.touch.get("heavy") else 0.9) - F * 0.8).normalized(), (-F + UP * 0.25).normalized(), 0.0,
           (22.0, 28.0, 32.0, 36.0, 10.0), 0.5)
    p.hand("l", fl, (-F * 1.0 + UP * 0.2).normalized(), 0.5)
    p.curl("l", {"index": 22.0, "middle": 28.0, "ring": 32.0, "pinky": 36.0}, thumb=10.0)
    # the right hand over the left's back, its fingers wrapped round the left's little-finger edge
    back = (p.head("hand_l") + p.head("middle_01_l")) * 0.5 + F * 0.032
    fr = (-UP * 0.55 + L * 1.0 + F * 0.05).normalized()
    thumb_rub = pkeys(t, T, [(0.0, 0.0), (3.2, 0.0), (3.6, 1.0), (4.0, 0.0), (4.4, 1.0), (4.8, 0.0)])

    def pose(wr):
        arm_to(p, "r", wr, (-UP * 0.5 - L * (1.6 if b.touch.get("heavy") else 0.9) - F * 0.8).normalized(), (-F + UP * 0.1).normalized(), 6.0, "cup", 0.5)
        p.hand("r", fr, (-F * 1.0 + UP * 0.1).normalized(), 0.5)
        p.curl("r", {"index": 40.0, "middle": 46.0, "ring": 50.0, "pinky": 54.0}, thumb=6.0 + 18.0 * thumb_rub)

    def palm_mid():
        return (p.head("hand_r") + p.head("middle_01_r")) * 0.5

    pin(p, "r", palm_mid, back, pose, start=back - fr * 0.05)


@clip("Listen_Hip", 9.0, touch=True)
def listen_hip(p, b, t, T):
    st = Stance(b, across=0.22, along=0.04, toe=12.0)
    w = pkeys(t, T, [(0.0, -0.9), (3.0, -0.8), (5.0, -0.95), (7.6, -0.75)])     # on the right leg
    nod = pkeys(t, T, [(0.0, 0.0), (3.2, 0.0), (3.5, 1.0), (3.95, 0.0), (7.0, 0.0), (7.25, 0.7), (7.55, 0.1),
                       (7.8, 0.6), (8.2, 0.0)])
    body_base(p, b, t, T, st, w, lean=-0.1, acc=0.3 * nod, roll_k=1.2, knee_free=3.5, heel_free=3.0)
    shoulders(p, up=0.0, fwd=0.5)
    tilt = 4.5 + 1.0 * wave(t, T, 1, 0.1)
    head_to(p, b, yaw=2.0 * wave(t, T, 1, 0.6), pitch=1.5 + 7.0 * nod, roll=tilt, neck=0.45)
    hip_hand(p, b, "r")
    F, L, _ = frame(p)
    g = P(REST, f=0.05 + 0.01 * wave(t, T, 1, 0.2), o=0.21 if b.touch.get("heavy") else 0.15, u=-0.93)
    gesture(p, b, "l", g, F, L)


def hip_hand(p, b, s):
    """A loose fist's knuckles on the hip: the forearm in from the elbow out at the side, the wrist straight, the palm
    down and back, the curled fingers' backs on the body."""
    sign = 1 if s == "l" else -1
    pt, n = b.touch["hip_" + s]
    tgt = carried(p, b, "pelvis", pt)
    nn = carried_dir(p, b, "pelvis", n)
    F, L, _ = frame(p)
    goal = tgt + nn * 0.013

    def pose(wr):
        arm_to(p, s, wr, (L * sign * 1.0 - F * 0.75 - UP * 0.15).normalized(), (-UP + -F * 0.55).normalized(),
               6.0, "fist", 0.5, dev=-6.0)

    def knuckle():
        # the middle knuckle's back (toward the body: the curled finger's back faces where the hand points)
        k = p.head("middle_01_" + s)
        d = (k - p.head("hand_" + s)).normalized()
        return k + d * 0.01

    pin(p, s, knuckle, goal, pose, start=goal + nn * 0.09)


@clip("Listen_Chin", 12.0, touch=True)
def listen_chin(p, b, t, T):
    st = Stance(b, across=0.21, along=-0.03, toe=10.0)
    w = pkeys(t, T, [(0.0, 0.5), (3.0, 0.4), (6.5, -0.45), (9.5, -0.5)])
    nod = pkeys(t, T, [(0.0, 0.0), (6.6, 0.0), (7.5, 1.0), (7.9, 1.0), (8.9, 0.0)])     # one slow nod
    rub = pkeys(t, T, [(0.0, 0.0), (2.4, 0.0), (2.7, 1.0), (3.0, 0.0), (3.3, 1.0), (3.6, 0.0)])
    body_base(p, b, t, T, st, w, lean=0.05, acc=0.5 * nod, knee_free=2.5)
    shoulders(p, up=1.5, fwd=3.0)
    head_to(p, b, yaw=-3.0 + 2.0 * wave(t, T, 1, 0.2), pitch=4.0 + 9.0 * nod + 1.0 * wave(t, T, 2, 0.7),
            roll=-2.5 + 1.0 * wave(t, T, 1, 0.5) - 0.6 * w, neck=0.5)
    F, L, _ = frame(p)
    # the left hand's curled fingers at the chin (carried by the head: they go with the nod a little)
    pt, n = b.touch["chin"]
    chin = carried(p, b, "head", pt)
    cn = carried_dir(p, b, "head", n)
    goal = chin + cn * 0.014 - UP * 0.016 + L * 0.008 + L * 0.004 * rub

    def pose_l(wr):
        arm_to(p, "l", wr, ((-UP * 0.6 + F * 1.0 + L * 0.1) if b.touch.get("heavy") else (-UP * 0.8 + F * 1.0 + L * 0.15)).normalized(), (-L * 0.85 + -F * 0.5).normalized(), 18.0,
               (44.0 + 8 * rub, 66.0, 74.0, 80.0, 6.0), 0.55, dev=8.0)

    def finger():
        # the index' middle joint (its back) under the chin
        return p.head("index_02_l") + UP * 0.008

    pin(p, "l", finger, goal, pose_l, start=goal - UP * 0.08 + F * 0.02)
    # the right forearm across the waist, the hand cupped under the left elbow
    el = p.head("lowerarm_l")
    under = el - UP * 0.042 + F * (0.03 if b.touch.get("heavy") else 0.004)

    def pose_r(wr):
        arm_to(p, "r", wr, (-UP * 0.6 - L * 1.0 + F * (1.0 if b.touch.get("heavy") else 0.3)).normalized(), (UP * 1.0 - L * 0.25 + F * 0.15).normalized(),
               10.0, (52.0, 58.0, 62.0, 66.0, 20.0), 0.55)

    def palm_mid():
        return (p.head("hand_r") + p.head("middle_01_r")) * 0.5

    pin(p, "r", palm_mid, under, pose_r, start=under - L * 0.06)


# ---------------------------------------------------------------------------------------------- checks

def measure(p, b):
    m = C.measure(p, b)
    return m


# ---------------------------------------------------------------------------------------------- preview

def set_action(arm, act):
    if not arm.animation_data:
        arm.animation_data_create()
    arm.animation_data.action = act
    if act is not None and hasattr(act, "slots") and len(act.slots):
        arm.animation_data.action_slot = act.slots[0]


def scaled_copy(act, k):
    import audit_clips
    a = act.copy()
    a.name = act.name + "_x%.2f" % k
    audit_clips.scale_pelvis({"a": a}, k)
    return a


def preview(arm, acts, Ts, out, kinds, loops=False, step=1):
    """Contact sheets and looping webps of each clip played on the stand-in kinds side by side (the adult posed)."""
    from PIL import Image, ImageDraw
    import standin_rig
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 6
    sc.cycles.use_denoising = False
    sc.view_settings.view_transform = "Standard"
    wo = bpy.data.worlds.new("pv_w")
    wo.use_nodes = True
    wo.node_tree.nodes["Background"].inputs[0].default_value = (0.62, 0.66, 0.7, 1)
    sc.world = wo
    sun = bpy.data.objects.new("pv_sun", bpy.data.lights.new("pv_sun", "SUN"))
    sun.data.energy = 3.5
    sun.rotation_euler = (math.radians(40), math.radians(15), math.radians(35))
    sc.collection.objects.link(sun)

    def mat(nm, col):
        m = bpy.data.materials.new(nm)
        m.use_nodes = True
        m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = col + (1.0,)
        return m
    gap = 0.85
    n = len(kinds)
    me = bpy.data.meshes.new("pv_floor")
    me.from_pydata([(-n * gap, -2, 0), (n * gap, -2, 0), (n * gap, 2, 0), (-n * gap, 2, 0)], [], [(0, 1, 2, 3)])
    me.materials.append(mat("pv_ground", (0.45, 0.42, 0.37)))
    sc.collection.objects.link(bpy.data.objects.new("pv_floor", me))
    clay = mat("pv_clay", (0.8, 0.58, 0.48))
    bodies = []
    for i, k in enumerate(kinds):
        if k == "adult":
            a = arm
        else:
            a = standin_rig.build(k)
        a.location.x = (i - (n - 1) / 2) * gap
        for o in bpy.data.objects:
            if o.type == "MESH" and o.parent == a:
                o.data.materials.clear()
                o.data.materials.append(clay)
        bodies.append((k, a, standin_rig.pelvis_scale(k)))
    cam = bpy.data.objects.new("pv_cam", bpy.data.cameras.new("pv_cam"))
    cam.data.type = "ORTHO"
    sc.collection.objects.link(cam)
    sc.camera = cam
    os.makedirs(out, exist_ok=True)

    def look(eye, tgt):
        cam.location = eye
        cam.rotation_euler = (Vector(tgt) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()

    W3, H3 = 130 * n, 330
    cw, ch = 170, 280

    def render(fp):
        sc.render.filepath = fp
        bpy.ops.render.render(write_still=True)
        im = Image.open(fp).convert("RGB")
        os.remove(fp)
        return im

    def only(a0):
        for k, a, ks in bodies:
            for o in bpy.data.objects:
                if o.type == "MESH" and o.parent == a:
                    o.hide_render = a is not a0

    close = os.environ.get("TALK_CLOSE")             # "t1,t2,..": also big close-ups of the upper bodies then
    for name, act in acts.items():
        T = Ts[name]
        nf = int(round(T * FPS))
        per = {}
        for k, a, ks in bodies:
            per[k] = act if (k == "adult" or abs(ks - 1.0) < 1e-4) else scaled_copy(act, ks)
            set_action(a, per[k])

        def at(fr):
            sc.frame_set(1 + fr)

        # the sheet: 8 moments across; a row per body from the front three-quarters (its left), then the posing body
        # from its right side
        rows = [k for k, a, ks in bodies] + ["side"]
        sheet = Image.new("RGB", (cw * 8, 20 + ch * len(rows)), (40, 40, 44))
        d = ImageDraw.Draw(sheet)
        sc.render.resolution_x, sc.render.resolution_y = cw, ch
        cam.data.ortho_scale = 2.0
        for j in range(8):
            fr = int(round(nf * j / 8))
            at(fr)
            for r, (k, a, ks) in enumerate(bodies):
                only(a)
                x0, hz = a.location.x, 0.95
                look((x0 - 2.0, -4.0, hz + 0.25), (x0, 0.0, hz))
                sheet.paste(render(os.path.join(out, "_c.png")), (j * cw, 20 + r * ch))
            k0, a0, ks0 = bodies[0]
            only(a0)
            look((a0.location.x - 4.0, -0.3, 0.95), (a0.location.x, 0.0, 0.95))
            sheet.paste(render(os.path.join(out, "_c.png")), (j * cw, 20 + len(bodies) * ch))
            d.text((j * cw + 6, 4), "%s t=%.2f s" % (name if j == 0 else "", fr / FPS), fill=(255, 220, 120))
        for r, k in enumerate(rows):
            d.text((4, 24 + r * ch), k, fill=(60, 60, 60))
        fp = os.path.join(out, name + ".png")
        sheet.save(fp)
        log("sheet " + fp)
        if close:
            tw_, th_ = 260, 300
            sc.render.resolution_x, sc.render.resolution_y = tw_, th_
            for tc in close.split(","):
                fr = int(round(float(tc) * FPS)) % nf
                at(fr)
                im = Image.new("RGB", (tw_ * len(bodies), th_ * 2), (40, 40, 44))
                for c, (k, a, ks) in enumerate(bodies):
                    only(a)
                    hd = a.data.bones["head"].head_local.z
                    x0, hz = a.location.x, 0.80 * hd
                    cam.data.ortho_scale = 0.68 * hd
                    for r, yaw in enumerate((0.0, -65.0)):
                        y = math.radians(yaw)
                        look((x0 + 3 * math.sin(y), -3 * math.cos(y), hz + 0.25), (x0, 0.0, hz))
                        im.paste(render(os.path.join(out, "_c.png")), (c * tw_, r * th_))
                im.save(os.path.join(out, "close_%s_%.2f.png" % (name, float(tc))))
            sc.render.resolution_x, sc.render.resolution_y = cw, ch
        for k, a, ks in bodies:
            for o in bpy.data.objects:
                if o.type == "MESH" and o.parent == a:
                    o.hide_render = False
        if loops:
            sc.render.resolution_x, sc.render.resolution_y = W3, H3
            cam.data.ortho_scale = n * gap + 0.2
            look((1.6, -6.0, 1.05), (0.0, 0.0, 0.8))
            frames = []
            for fr in range(0, nf, step):
                at(fr)
                fp = os.path.join(out, "_loop_%s_%d.png" % (name, fr))
                sc.render.filepath = fp
                bpy.ops.render.render(write_still=True)
                im = Image.open(fp).convert("RGB")
                ImageDraw.Draw(im).text((6, 6), "%s  %.2f s" % (name, fr / FPS), fill=(40, 40, 40))
                frames.append(im)
                os.remove(fp)
            fp = os.path.join(out, name + ".webp")
            frames[0].save(fp, save_all=True, append_images=frames[1:], duration=int(1000 * step / FPS), loop=0,
                           quality=75)
            log("loop " + fp)
        for k, a, ks in bodies:
            set_action(a, None)


# ---------------------------------------------------------------------------------------------- main

def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []

    def opt(k, d=None):
        return argv[argv.index(k) + 1] if k in argv else d
    only = opt("--only")
    only = only.split(",") if only else None
    out_dir = opt("--preview")
    if "--standin" in argv:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.context.scene.render.fps = FPS
        import standin_rig
        arm = standin_rig.build()
    else:
        arm = poser.load()
    p = Poser(arm)
    b = Body(p)
    own = touch_points(b)
    heavy = None
    jobs = []
    for name, (fn, T, touch) in CLIPS.items():
        jobs.append((name, fn, T, "own"))
        if touch:
            jobs.append((name + "_Heavy", fn, T, "heavy"))
    acts, Ts = {}, {}
    for name, fn, T, surf in jobs:
        if only and name not in only:
            continue
        if surf == "heavy" and heavy is None:
            log("the heavy build's surface:")
            heavy = touch_points(b, heavy_surface(b))
            heavy["heavy"] = True
        b.touch = heavy if surf == "heavy" else own
        n = int(round(T * FPS))
        frames, ms = [], []
        for i in range(n + 1):
            fn(p, b, i / FPS, T)
            frames.append(p.snapshot())
            ms.append(measure(p, b))
        slide = max((ms[i]["ball"][s] - ms[0]["ball"][s]).length for i in range(n + 1) for s in "lr") * 100
        log("%s: %.1f s, %d frames; knee >= %.1f deg, elbow >= %.1f deg, hands into each other %.1f cm (- apart), "
            "balls moved %.2f cm, lowest ankle %+.2f cm" % (
                name, T, n + 1, min(m["knee"] for m in ms), min(m["elbow"] for m in ms), max(m["hands"] for m in ms),
                slide, (min(m["ankle_z"] for m in ms) - b.ankle["l"].z) * 100))
        acts[name] = poser.bake(arm, p, name, frames, prefix=PREFIX)
        Ts[name] = T
        arm.animation_data.action = None
    p.reset()
    if "--no-export" not in argv and acts:
        poser.export(arm, list(acts.values()), os.path.join(ROOT, "Saved", "ClipSources", "talk_clips.glb"))
    if out_dir:
        kinds = (opt("--bodies", "adult,child,slim,heavy,old") if "--standin" in argv else "adult").split(",")
        if arm.animation_data:
            for tr in list(arm.animation_data.nla_tracks):
                arm.animation_data.nla_tracks.remove(tr)
        preview(arm, acts, Ts, out_dir if os.path.isabs(out_dir) else os.path.join(ROOT, out_dir), kinds,
                "--loops" in argv, int(opt("--step", "1")))


if __name__ == "__main__":
    main()
