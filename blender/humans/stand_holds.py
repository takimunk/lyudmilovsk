"""Standing holds for the townsfolk: the arms folded across the chest, posed on the clips' body (Guy_a) with poser.py
like calm_idles.py and talk_clips.py, carried over to A_Human_<Clip> by retarget_clips.py (clips.json source "hold",
actions Hold_<Clip> in Saved/ClipSources/stand_holds.glb). They replace UAL's Idle_FoldArms_Loop (FoldArms), whose
hands, fitted to Guy_a's chest, end up off the arms with the fingers spread on a broad chest.

    Blender -b -P blender/humans/stand_holds.py -- [--standin] [--only Fold_Arms] [--preview DIR] [--loops] [--step 1]
                                                   [--bodies adult,child,slim,heavy,old] [--no-export]

    --standin   pose on standin_rig.py's body instead of Guy_a's glb (the cloud; check only, never import that bake)
    --only      clip names (the glb then holds only those: re-run without it before the bake)
    --preview   contact sheets DIR/<Clip>.png and with --loops DIR/<Clip>.webp, the bodies side by side
                (talk_clips.preview)
    --bodies    with --standin: the stand-in kinds shown (the clip posed once on the adult, played on each)
    --no-export skip Saved/ClipSources/stand_holds.glb
    --close T1,T2  big stills of the arms at those times (four views) into --close-dir (/tmp/hold), the kinds in
                --close-bodies (adult)

    Fold_Arms        12 s  the forearms crossed over the chest, the left one on top (higher, its elbow forward), the
                           right below it nearer the chest; each hand on the other upper arm above the elbow, the
                           fingers relaxed round it; a slow weight shift from leg to leg, breathing that lifts the
                           fold, the forearms drifting a few degrees, once the fold hitched up with the shoulders and
                           settled, the right fingers tapping twice; the head looking about a little. For adult, slim
                           and old bodies (a child's shorter arms put its hands into its own forearms: the game keeps
                           FoldArms off children)
    Fold_Arms_Heavy  12 s  the same person on a heavy build: posed against standin_rig's heavy body (scaled to the rig, as
                           talk_clips.heavy_surface): the elbows out and forward, the forearms crossed resting on the
                           upper belly's front, each hand on the other arm at the elbow of the broad arm

How the fold is made, each frame: the body (feet, pelvis, trunk, breath, head) as calm_idles.stand/trunk; both arms laid
out (the elbow from the shoulder and the forearm from the elbow as directions in the chest's frame, the IK exact); then
each hand bent at the wrist toward the other upper arm by the least bend that puts its palm's middle just off that
arm's skin (the arm's radius measured on the build's mesh; the arm's parts blended by a soft minimum so the contact
never jumps), its palm facing the arm and its fingers turned round it toward the arm's outside; then each finger curled
until it lies on the arm (a bisection on its curl), so the fingers are relaxed round it, never spread or into it. The
layouts were chosen by a small search on the stand-in (the crossed forearms' skins >= 0.4 cm apart, no forearm or
hand in the torso, the wrist bent <= ~50 deg). Every motion is a periodic function of the loop's time: seamless.
Lengths and surfaces are measured on the rig and the meshes (no stand-in numbers). Blender character space: faces -Y,
its left is +X, up +Z; metres. In place, 30 fps.
"""
import math
import os
import sys

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import poser  # noqa: E402
from poser import FPS, ROOT, Poser  # noqa: E402
import calm_idles as C  # noqa: E402
from calm_idles import wave, pkeys, Stance, stand, trunk, breathe, shoulders, head_to, chest_axes, arm_ik, KNEE  # noqa: E402

PREFIX = "Hold_"
UP = Vector((0, 0, 1))
FINGERS = ("index", "middle", "ring", "pinky")


def log(m):
    print("HOLD " + m, flush=True)


# ---------------------------------------------------------------------------------------------- builds

def _owned(mesh):
    gi = {g.index: g.name for g in mesh.vertex_groups}
    owned = {}
    for v in mesh.data.vertices:
        best, w = None, 0.0
        for g in v.groups:
            if g.weight > w:
                best, w = gi.get(g.group), g.weight
        if best:
            owned.setdefault(best, []).append(mesh.matrix_world @ v.co)
    return owned


def _pc(v, f):
    v = sorted(v)
    return v[min(len(v) - 1, int(len(v) * f))] if v else 0.0


class Build:
    """A body's arms and torso, for posing hands against: per arm bone a radius profile round its line (the 90th
    percentile of its own rest vertices' distance from the line, in 8 bins head..tail), the palm's half thickness, the
    torso's and thighs' solid proxies (audit_clips.Body's, via sit_idles.Proxy); sizes times k (another build scaled to
    the posing rig's pelvis height)."""

    BINS = 8

    def __init__(self, arm, mesh, k=1.0, name="own"):
        import audit_clips
        import sit_idles
        self.name, self.k = name, k
        owned = _owned(mesh)
        hd = {bn.name: arm.matrix_world @ bn.head_local for bn in arm.data.bones}
        self.rad = {}
        for s in "lr":
            for bone, child in (("upperarm_", "lowerarm_"), ("lowerarm_", "hand_")):
                a, c = hd[bone + s], hd[child + s]
                ax, ln = (c - a).normalized(), (c - a).length
                bins = [[] for _ in range(self.BINS)]
                for q in owned.get(bone + s, []):
                    t = (q - a).dot(ax)
                    if -0.01 <= t <= ln + 0.01:
                        i = min(self.BINS - 1, max(0, int(t / ln * self.BINS)))
                        bins[i].append(((q - a) - ax * t).length)
                prof = [_pc(b_, 0.9) * k if b_ else None for b_ in bins]
                for i in range(len(prof)):                   # empty bins: the nearest filled one
                    if prof[i] is None:
                        prof[i] = next(x for x in prof[i:] + prof[::-1] if x is not None)
                self.rad[bone + s] = prof
        hv = owned.get("hand_l", [])
        w0 = hd["hand_l"]
        self.palm_half = (_pc([abs(q.z - w0.z) for q in hv], 0.95) if hv else 0.016) * k
        self.proxy = sit_idles.Proxy(audit_clips.Body(mesh, arm).segs, k)
        log("%s build: upper arm r %.3f..%.3f, forearm r %.3f..%.3f, palm %.3f" % (
            name, self.rad["upperarm_l"][0], self.rad["upperarm_l"][-1], self.rad["lowerarm_l"][0],
            self.rad["lowerarm_l"][-1], self.palm_half))

    def radius(self, bone, u):
        prof = self.rad[bone]
        f = min(self.BINS - 1.0, max(0.0, u * self.BINS - 0.5))
        i = int(f)
        j = min(self.BINS - 1, i + 1)
        return prof[i] + (prof[j] - prof[i]) * (f - i)


def own_build(arm):
    mesh = max((o for o in bpy.data.objects if o.type == "MESH" and o.parent == arm), key=lambda o: len(o.data.vertices))
    return Build(arm, mesh, 1.0, "own")


def kind_build(b, kind):
    """standin_rig's `kind` body scaled to the posing rig's pelvis height, measured, then removed."""
    import standin_rig
    before = set(bpy.data.objects)
    arm = standin_rig.build(kind)
    bpy.context.view_layer.update()
    k = b.pelvis.z / standin_rig.J["pelvis"][2]
    mesh = max((o for o in bpy.data.objects if o.type == "MESH" and o.parent == arm), key=lambda o: len(o.data.vertices))
    out = Build(arm, mesh, k, kind)
    for o in set(bpy.data.objects) - before:
        bpy.data.objects.remove(o, do_unlink=True)
    return out


# ---------------------------------------------------------------------------------------------- geometry

def tail(p, name):
    bpy.context.view_layer.update()
    return p.arm.matrix_world @ p.pb[name].tail


def limb(p, s, bone):
    """(start, end) of an arm bone now: upperarm shoulder..elbow, lowerarm elbow..wrist."""
    child = {"upperarm": "lowerarm_", "lowerarm": "hand_"}[bone]
    return p.head(bone + "_" + s), p.head(child + s)


def to_limb(p, bd, s, q):
    """How far a point is outside side s's upper arm and forearm skin (m, - inside) on build bd, and which."""
    best, where = 9.0, None
    for bone in ("upperarm", "lowerarm"):
        a, c = limb(p, s, bone)
        ax, ln = (c - a).normalized(), (c - a).length
        u = min(1.0, max(0.0, (Vector(q) - a).dot(ax) / ln))         # a capsule: never skipped (no jumps)
        d = (Vector(q) - (a + ax * (ln * u))).length - bd.radius(bone + "_" + s, u)
        if d < best:
            best, where = d, bone
    return best, where


def finger_pts(p, s, f):
    return [p.head("%s_02_%s" % (f, s)), p.head("%s_03_%s" % (f, s)), tail(p, "%s_03_%s" % (f, s))]


def wrap_fingers(p, bd, s, o, lo, hi, gap, offs=None, thumb=12.0):
    """Curls each finger of hand s from lo deg until it first touches arm o (its joints and tip `gap` m off that arm's
    skin) or the torso, at most hi deg: the fingers lie round that arm. Walked up in 3 deg steps, then halved down
    (the first touch, so a finger never jumps round to the far side of the arm). offs: per finger deg taken off
    afterwards (a lift: tapping)."""
    fr = 0.0095 * (bd.palm_half / 0.016) if bd else 0.0095

    def ok(f):
        pts = finger_pts(p, s, f)
        d = min(to_limb(p, bd, o, q)[0] for q in pts)
        # nor into the torso (a thick arm resting on a belly: the fingers round its far side would go in)
        inside = bd is not None and any(bd.proxy.depth(p, q, fr, ("torso",))[0] > 0.0 for q in pts)
        return d > fr + gap and not inside

    a = {f: lo for f in FINGERS}
    b_ = {f: None for f in FINGERS}
    c = lo
    while c < hi and any(v is None for v in b_.values()):
        c = min(hi, c + 3.0)
        p.curl(s, {f: (c if b_[f] is None else a[f]) for f in FINGERS}, thumb=thumb)
        for f in FINGERS:
            if b_[f] is None:
                if ok(f):
                    a[f] = c
                else:
                    b_[f] = c
    for f in FINGERS:
        if b_[f] is None:
            b_[f] = a[f]
    for _ in range(4):
        mid = {f: 0.5 * (a[f] + b_[f]) for f in FINGERS}
        p.curl(s, mid, thumb=thumb)
        for f in FINGERS:
            if ok(f):
                a[f] = mid[f]
            else:
                b_[f] = mid[f]
    fin = {f: max(4.0, a[f] - (offs or {}).get(f, 0.0)) for f in FINGERS}      # a lift never bends one back
    p.curl(s, fin, thumb=thumb)
    return fin


def seg_gap(a0, a1, b0, b1):
    return C.seg_dist(a0, a1, b0, b1)


# ---------------------------------------------------------------------------------------------- the body

class Body(C.Body):
    def __init__(self, p):
        super().__init__(p)
        self.hand_len = (p.head("middle_01_l") - p.head("hand_l")).length
        self.rest_mats = {bn.name: (p.arm.matrix_world @ bn.matrix).copy() for bn in p.pb}


def m_of(p, name):
    bpy.context.view_layer.update()
    return p.arm.matrix_world @ p.pb[name].matrix


def chest_dir(p, b, d):
    return (m_of(p, "spine_03").to_3x3() @ b.rest_mats["spine_03"].to_3x3().inverted() @ Vector(d)).normalized()


# ---------------------------------------------------------------------------------------------- the hold

def elbow_pole(p, s, elbow, wr):
    """The IK pole that puts the elbow nearest `elbow` (world) for a wrist at wr."""
    sh = p.head("upperarm_" + s)
    d = (Vector(wr) - sh).normalized()
    v = Vector(elbow) - sh
    v = v - d * v.dot(d)
    return v.normalized() if v.length > 1e-5 else -UP


def lay_arm(p, b, s, el, fa):
    """The arm laid out: the elbow from the shoulder along el = (forward, out, down), the forearm from the elbow along
    fa = (across toward the other side, forward, up), both in the chest's frame (the IK then exact: the lengths are
    the rig's)."""
    sign = 1 if s == "l" else -1
    F = chest_dir(p, b, (0, -1, 0))
    L = chest_dir(p, b, (1, 0, 0))
    U = chest_dir(p, b, (0, 0, 1))
    E = elbow_at(p, b, s, el)
    fd = (-L * sign * fa[0] + F * fa[1] + U * fa[2]).normalized()
    W = E + fd * b.fore
    arm_ik(p, s, W, elbow_pole(p, s, E, W))
    return E, W


def hold_hand(p, b, bd, s, H, clear):
    """Hand s ON the other upper arm (both arms already laid): the hand bent at the wrist toward that arm till its
    palm's middle is `clear` m off the arm's skin (a bisection on the bend), the palm facing the arm, the fingers turned
    round it toward its outside by H["wrap"] (0 straight on, 1 round), H["tilt"] deg toward the arm's shoulder.
    Returns the miss (m: + the hand short of the arm) and the wrist's bend (deg)."""
    o = "r" if s == "l" else "l"
    so = 1 if o == "l" else -1
    L = chest_dir(p, b, (1, 0, 0))
    a, c = limb(p, o, "upperarm")
    W = p.head("hand_" + s)
    fd = (W - p.head("lowerarm_" + s)).normalized()
    h = b.hand_len * 0.5

    segs = [("upperarm", a, c, 1.0)]
    if H.get("on_fore", 0.0) > 0.0:                  # also the other forearm's first part (the elbow of a broad arm)
        fa_, fc_ = limb(p, o, "lowerarm")
        segs.append(("lowerarm", fa_, fc_, H["on_fore"]))

    def near(q):
        """The other arm's skin seen from q, blended smoothly over its parts (a soft minimum, so the hand never jumps
        from one to the other): (distance off the skin, outward normal, the arm's line's direction there)."""
        parts = []
        for bone, a_, c_, umax in segs:
            ax_ = (c_ - a_).normalized()
            u = min(umax, max(0.0, (q - a_).dot(ax_) / (c_ - a_).length))
            x = a_ + (c_ - a_) * u
            v = q - x
            n_ = (v - ax_ * v.dot(ax_)).normalized()
            parts.append(((q - x).length - bd.radius(bone + "_" + o, u), n_, ax_))
        dm = min(d for d, _, _ in parts)
        ws = [math.exp(-(d - dm) / 0.008) for d, _, _ in parts]
        sw = sum(ws)
        d = dm - 0.008 * math.log(sw)
        n = sum((n_ * w for (_, n_, _), w in zip(parts, ws)), Vector()).normalized()
        axv = sum((ax_ * w for (_, _, ax_), w in zip(parts, ws)), Vector()).normalized()
        return d, n, axv

    _, n0, _ = near(W)
    outv = L * so if H.get("wrap_to", "out") == "out" else chest_dir(p, b, (0, 0, 1))   # round toward the arm's outside / over its top
    k = H.get("wrap", 0.4)
    tl = math.radians(H.get("tilt", 0.0))

    def lay(al):
        """The hand bent `al` toward the arm: (fingers' way, palm's normal, palm's middle, the miss)."""
        v = (fd - n0 * al).normalized()
        m = W + v * h
        _, n, ax = near(m)
        wrap = outv - ax * outv.dot(ax) - n * outv.dot(n)
        wrap.normalize()
        fing = v - n * v.dot(n)
        fing = fing.normalized() * (1.0 - k) + wrap * k
        fing = fing - n * fing.dot(n)
        fing = (fing.normalized() * math.cos(tl) - ax * math.sin(tl)).normalized()
        m = W + fing * h
        d, _, _ = near(m)
        return fing, n, m, d - bd.palm_half - clear

    # the least bend that brings the palm onto the arm: walked up in small steps (the miss isn't monotonic in the
    # bend: a hand bent past the arm swings off it again), then halved down within the step
    lo_, hi_ = -0.3, None
    while lo_ < 4.0:
        if lay(lo_ + 0.05)[3] <= 0:
            hi_ = lo_ + 0.05
            break
        lo_ += 0.05
    if hi_ is None:
        hi_ = lo_
    for _ in range(10):
        al = 0.5 * (lo_ + hi_)
        if lay(al)[3] > 0:
            lo_ = al
        else:
            hi_ = al
    fing, n, m, miss = lay(lo_)
    p.hand(s, fing, -n, H.get("share", 0.5))
    if H.get("thumb_along"):
        # the thumb laid along the other arm toward its shoulder, on the palm side (not round its far side: on a heavy
        # build that side rests on the belly)
        _, _, axc = near(m)
        p.aim("thumb_01_" + s, "thumb_02_" + s, (-axc * 0.8 + fing * 0.35 - n * 0.12).normalized())
    bend = math.degrees(fd.angle(fing))
    return miss, bend


def elbow_at(p, b, s, d):
    """Where the elbow goes: the upper arm from the shoulder along d = (forward, out, down) in the chest's frame."""
    sign = 1 if s == "l" else -1
    F = chest_dir(p, b, (0, -1, 0))
    L = chest_dir(p, b, (1, 0, 0))
    U = chest_dir(p, b, (0, 0, 1))
    v = (F * d[0] + L * (sign * d[1]) - U * d[2]).normalized()
    return p.head("upperarm_" + s) + v * b.upper


# ---------------------------------------------------------------------------------------------- the clips

CLIPS = {}


def clip(name, T, build="own"):
    def deco(fn):
        CLIPS[name] = (fn, T, build)
        return fn
    return deco


def fold_body(p, b, t, T, st, w, hitch, look, lean=0.0):
    free_l = poser.ease((-w - 0.15) / 0.85)
    free_r = poser.ease((w - 0.15) / 0.85)
    stand(p, b, st, t, px=0.034 * w, py=-0.004 * lean, roll=-2.8 * w, yaw=1.8 * w, tilt=2.5,
          heel=(2.5 * free_l, 2.5 * free_r), knee=(KNEE + 2.5 * free_l, KNEE + 2.5 * free_r))
    trunk(p, pitch=0.5 + 2.0 * lean - 0.8 * hitch, roll=3.6 * w, yaw=-1.6 * w + 1.2 * wave(t, T, 1, 0.35))
    breathe(p, wave(t, T, 3, 0.2), 1.0)
    shoulders(p, up=1.0 + 3.5 * hitch, fwd=3.0)
    head_to(p, b, yaw=look + 1.2 * wave(t, T, 2, 0.15), pitch=2.5 + 1.2 * wave(t, T, 1, 0.6), roll=-0.9 * w, neck=0.45)


def curves(t, T):
    w = pkeys(t, T, [(0.0, 0.7), (3.0, 0.6), (5.2, -0.65), (8.6, -0.55), (10.8, 0.7)])
    hitch = pkeys(t, T, [(0.0, 0.0), (6.0, 0.0), (6.45, 1.0), (6.75, 0.85), (7.5, 0.0)])
    look = pkeys(t, T, [(0.0, 0.0), (1.4, 0.0), (2.3, 14.0), (3.6, 12.0), (4.4, 0.0), (8.8, 0.0), (9.6, -9.0),
                        (10.6, -8.0), (11.3, 0.0)])
    tap = pkeys(t, T, [(0.0, 0.0), (2.6, 0.0), (2.75, 1.0), (2.9, 0.0), (3.1, 1.0), (3.25, 0.0)])
    return w, hitch, look, tap


def fold(p, b, bd, t, T, Lh, Rh, clear=0.003):
    """Both arms laid out (Lh/Rh: el, fore as lay_arm), then each hand onto the other upper arm, the fingers wrapped
    round it; the right fingers lift for the tap. The fold lives a little: the forearms drift up and down by a few
    degrees out of step (whole cycles over the loop), and the hitch lifts them as it squares the shoulders."""
    w, hitch, look, tap = curves(t, T)
    lf = Lh["fore"]
    rf = Rh["fore"]
    lay_arm(p, b, "l", Lh["el"], (lf[0], lf[1], lf[2] + 0.03 * wave(t, T, 1, 0.1) + 0.04 * hitch))
    lay_arm(p, b, "r", Rh["el"], (rf[0], rf[1], rf[2] + 0.01 * wave(t, T, 2, 0.55) + 0.02 * hitch))
    res = {"l": hold_hand(p, b, bd, "l", Lh, clear), "r": hold_hand(p, b, bd, "r", Rh, clear)}
    wrap_fingers(p, bd, "l", "r", 6.0, 58.0, 0.003, thumb=Lh.get("thumb", 14.0))
    lift = {"index": 22.0 * tap, "middle": 16.0 * tap}
    wrap_fingers(p, bd, "r", "l", 6.0, 58.0, 0.003, offs=lift, thumb=Rh.get("thumb", 14.0))
    return res


@clip("Fold_Arms", 12.0, "own")
def fold_arms(p, b, t, T, bd):
    st = Stance(b, across=0.22, along=0.03, toe=11.0)
    w, hitch, look, tap = curves(t, T)
    fold_body(p, b, t, T, st, w, hitch, look)
    F, L = chest_axes(p)
    # the left forearm under, nearer the chest; its fingers round the right arm just over the elbow, from the front
    Lh = dict(el=(0.75, -0.3, 1.0), fore=(1.0, -0.1, 0.2), wrap=0.4, tilt=0.0, share=0.55, thumb=10.0)
    # the right forearm on top; its hand on the left upper arm above the elbow, the fingers round its outside
    Rh = dict(el=(0.5, -0.15, 1.0), fore=(1.0, 0.0, -0.1), wrap=0.4, tilt=0.0, share=0.55, thumb=12.0)
    fold(p, b, bd, t, T, Lh, Rh)


@clip("Fold_Arms_Heavy", 12.0, "heavy")
def fold_arms_heavy(p, b, t, T, bd):
    st = Stance(b, across=0.24, along=0.03, toe=12.0)
    w, hitch, look, tap = curves(t, T)
    fold_body(p, b, t, T, st, w, hitch, look, lean=-0.3)
    F, L = chest_axes(p)
    Lh = dict(el=(0.8, -0.15, 1.0), fore=(1.0, 0.2, 0.25), wrap=0.4, tilt=0.0, share=0.55, thumb=10.0, on_fore=0.4)
    Rh = dict(el=(1.0, 0.15, 1.0), fore=(1.0, 0.0, 0.15), wrap=0.4, tilt=0.0, share=0.55, thumb=12.0,
              on_fore=0.4, thumb_along=True)
    fold(p, b, bd, t, T, Lh, Rh)


# ---------------------------------------------------------------------------------------------- checks

def check(p, b, bd, checks):
    """Per frame: the forearms' and hands' depth in the torso proxies of each build checked (cm), the forearms' gap
    (cm, - into each other), each hand's palm middle off the other arm's skin (cm)."""
    m = C.measure(p, b)
    for nm, cb in checks.items():
        deep = 0.0
        for s in "lr":
            e, wr, mid = p.head("lowerarm_" + s), p.head("hand_" + s), p.head("middle_01_" + s)
            fr = cb.radius("lowerarm_" + s, 0.5)
            for f in (0.2, 0.4, 0.6, 0.8, 1.0):
                deep = max(deep, cb.proxy.depth(p, e.lerp(wr, f), fr * 0.9, ("torso",))[0])
            for q in (wr.lerp(mid, 0.5), mid, tail(p, "middle_03_" + s), tail(p, "index_03_" + s)):
                deep = max(deep, cb.proxy.depth(p, q, cb.palm_half, ("torso",))[0])
        m["torso_" + nm] = deep * 100
    el, wl = limb(p, "l", "lowerarm")
    er, wr_ = limb(p, "r", "lowerarm")
    m["fore_gap"] = (seg_gap(el, wl, er, wr_) - bd.radius("lowerarm_l", 0.6) - bd.radius("lowerarm_r", 0.6)) * 100
    for s, o in (("l", "r"), ("r", "l")):
        mid = (p.head("hand_" + s) + p.head("middle_01_" + s)) * 0.5
        m["palm_" + s] = (to_limb(p, bd, o, mid)[0] - bd.palm_half) * 100
    return m


# ---------------------------------------------------------------------------------------------- close-ups

def close_ups(p, b, bd, fn, T, times, out, name, kinds=("adult",)):
    """Big stills of the arms at given times (front, three-quarters left and right, from above), each kind side by side
    (the pose posed on the adult and put on each kind as local turns, the pelvis scaled): <out>/hold_<name>_<t>.png."""
    from PIL import Image
    import standin_rig
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 8
    sc.cycles.use_denoising = False
    sc.view_settings.view_transform = "Standard"
    if "hc_sun" not in bpy.data.objects:
        wo = bpy.data.worlds.new("hc_w")
        wo.use_nodes = True
        wo.node_tree.nodes["Background"].inputs[0].default_value = (0.62, 0.66, 0.7, 1)
        sc.world = wo
        sun = bpy.data.objects.new("hc_sun", bpy.data.lights.new("hc_sun", "SUN"))
        sun.data.energy = 3.5
        sun.rotation_euler = (math.radians(40), math.radians(15), math.radians(35))
        sc.collection.objects.link(sun)
        cam = bpy.data.objects.new("hc_cam", bpy.data.cameras.new("hc_cam"))
        cam.data.type = "ORTHO"
        sc.collection.objects.link(cam)
        sc.camera = cam
    cam = bpy.data.objects["hc_cam"]
    clay = bpy.data.materials.get("hc_clay")
    if clay is None:
        clay = bpy.data.materials.new("hc_clay")
        clay.use_nodes = True
        clay.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.8, 0.58, 0.48, 1.0)
    others = {}
    for k in kinds:
        if k != "adult":
            others[k] = standin_rig.build(k)
            others[k].location.x = 5.0 * (len(others))
    for o in bpy.data.objects:
        if o.type == "MESH":
            o.data.materials.clear()
            o.data.materials.append(clay)
    W = 300
    sc.render.resolution_x, sc.render.resolution_y = W, W
    for t in times:
        fn(p, b, t, T, bd)
        snap = p.snapshot()
        for k, a in others.items():
            for bn in a.pose.bones:
                tr, q = snap[bn.name]
                bn.rotation_mode = "QUATERNION"
                bn.rotation_quaternion = q
                if bn.name in ("root", "pelvis"):
                    bn.location = tr * standin_rig.pelvis_scale(k)
        bpy.context.view_layer.update()
        img = Image.new("RGB", (W * 4, W * len(kinds)), (40, 40, 44))
        for r, k in enumerate(kinds):
            a = p.arm if k == "adult" else others[k]
            hz = a.data.bones["spine_03"].head_local.z
            cam.data.ortho_scale = 0.62 * hz / 1.24
            x0 = a.location.x
            for c, (yaw, pitch) in enumerate(((0.0, 0.0), (-40.0, 10.0), (40.0, 10.0), (0.0, 60.0))):
                y, pt = math.radians(yaw), math.radians(pitch)
                tgt = Vector((x0, -0.08, hz - 0.06 * hz / 1.24))
                eye = tgt + Vector((3 * math.sin(y) * math.cos(pt), -3 * math.cos(y) * math.cos(pt), 3 * math.sin(pt)))
                cam.location = eye
                cam.rotation_euler = (tgt - eye).to_track_quat("-Z", "Y").to_euler()
                fp = os.path.join(out, "_hc.png")
                sc.render.filepath = fp
                bpy.ops.render.render(write_still=True)
                img.paste(Image.open(fp).convert("RGB"), (c * W, r * W))
                os.remove(fp)
        fp = os.path.join(out, "hold_%s_%.2f.png" % (name, t))
        img.save(fp)
        log("close-up " + fp)
    for a in others.values():
        for o in list(bpy.data.objects):
            if o.parent == a:
                bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.objects.remove(a, do_unlink=True)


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
    builds = {"own": own_build(arm)}
    acts, Ts = {}, {}
    for name, (fn, T, bname) in CLIPS.items():
        if only and name not in only:
            continue
        need = [bname] + (["old"] if bname == "own" else [])
        for k in need:
            if k not in builds:
                builds[k] = kind_build(b, k)
        bd = builds[bname]
        checks = {k: builds[k] for k in need}
        n = int(round(T * FPS))
        frames, ms = [], []
        for i in range(n + 1):
            fn(p, b, i / FPS, T, bd)
            frames.append(p.snapshot())
            ms.append(check(p, b, bd, checks))
        slide = max((ms[i]["ball"][s] - ms[0]["ball"][s]).length for i in range(n + 1) for s in "lr") * 100
        log("%s: %.1f s, %d frames; knee >= %.1f, elbow >= %.1f deg; balls moved %.2f cm; forearms' gap >= %.1f cm; "
            "palm off the arm l %.1f..%.1f r %.1f..%.1f cm; %s" % (
                name, T, n + 1, min(m["knee"] for m in ms), min(m["elbow"] for m in ms), slide,
                min(m["fore_gap"] for m in ms), min(m["palm_l"] for m in ms), max(m["palm_l"] for m in ms),
                min(m["palm_r"] for m in ms), max(m["palm_r"] for m in ms),
                ", ".join("into the %s torso <= %.1f cm" % (k, max(m["torso_" + k] for m in ms)) for k in checks)))
        if opt("--close"):
            os.makedirs(opt("--close-dir", "/tmp/hold"), exist_ok=True)
            close_ups(p, b, bd, fn, T, [float(x) for x in opt("--close").split(",")], opt("--close-dir", "/tmp/hold"),
                      name, opt("--close-bodies", "adult").split(","))
        acts[name] = poser.bake(arm, p, name, frames, prefix=PREFIX)
        Ts[name] = T
        arm.animation_data.action = None
    p.reset()
    if "--no-export" not in argv and acts:
        poser.export(arm, list(acts.values()), os.path.join(ROOT, "Saved", "ClipSources", "stand_holds.glb"))
    if out_dir:
        import talk_clips
        kinds = (opt("--bodies", "adult,child,slim,heavy,old") if "--standin" in argv else "adult").split(",")
        if arm.animation_data:
            for tr in list(arm.animation_data.nla_tracks):
                arm.animation_data.nla_tracks.remove(tr)
        talk_clips.preview(arm, acts, Ts, out_dir if os.path.isabs(out_dir) else os.path.join(ROOT, out_dir), kinds,
                           "--loops" in argv, int(opt("--step", "1")))


if __name__ == "__main__":
    main()
