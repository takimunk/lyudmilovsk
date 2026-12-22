"""A numeric copy of the hero's finger solve (unreal/.../Private/HandReach.cpp, HandReach::ApplyArm's Fold) on a model of
his right hand, in the palm's frame the game's holds use: X along the fingers (wrist to knuckles), Z out of the palm, Y = Z x X
(in Unreal's left-handed world that is the THUMB's side of the right hand), origin the palm's middle ON THE BONE LINE
(wrist + 0.6 of wrist..middle knuckle, as PalmOf and LyudAnimMath::RightPalmFromBones put it): the palm's skin is
HandReachPalmSkin = 1.7 cm further out along Z.

The hand model (SK_Hero's own bone positions are not in the repo: blender/hero needs zoomer.blend, local only) is a MakeHuman
adult male hand: wrist..middle knuckle 9 cm, the phalanges of a 19 cm hand, the solver's own one-bone ring and little fingers
(ring_01 / pinky_01 with their TipLength stubs, as the hero's skeleton has them) and the thumb's three bones. The fingers start
straight in the palm's plane (the animation's relaxed curl, ~10 degrees a joint, is left out: it only brings contacts earlier).
"""
import math
import numpy as np

PALM_SKIN = 1.7
# HandReachCloseFinger's contact: the first touching step halved three times (2026-12-22); False: the old T * 1.04
REFINE = [True]
FINGER_SKIN = 0.9
L = 9.0                       # wrist .. middle knuckle
WRIST = np.array([-0.6 * L, 0.0, 0.0])

# knuckle (bone line), bone lengths (joint to joint), the solver's MaxFold per joint, TipLength (HandReach.cpp Fingers())
FINGERS = {
    "index":  dict(root=(3.2, 2.2, 0.0), bones=[4.0, 2.4], fold=[75, 90, 60], tip=2.2),
    "middle": dict(root=(3.6, 0.0, 0.0), bones=[4.4, 2.7], fold=[75, 90, 60], tip=2.4),
    "ring":   dict(root=(3.3, -2.0, 0.0), bones=[], fold=[150], tip=5.0),
    "pinky":  dict(root=(2.6, -3.8, 0.0), bones=[], fold=[150], tip=4.2),
}
# the thumb: its root by the wrist on the thumb's side, a little out of the palm, pointing out and forward
THUMB = dict(root=(-3.4, 2.6, 0.6), dir=(0.62, 0.72, 0.31), bones=[3.6, 3.0], fold=[50, 40, 35], tip=2.4)


def norm(v):
    v = np.asarray(v, float)
    n = np.linalg.norm(v)
    return v / n if n > 1e-9 else v


def rot(axis, deg):
    a = norm(axis)
    t = math.radians(deg)
    K = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) + math.sin(t) * K + (1 - math.cos(t)) * K @ K


# ---- shapes (FReachPrim), palm frame
class Prim:
    def __init__(self, kind, center, radius=0.0, half=0.0, axis=(0, 0, 1), extent=(0, 0, 0), R=None):
        self.kind = kind
        self.c = np.asarray(center, float)
        self.r = radius
        self.h = half
        if R is None:
            z = norm(axis)
            x = norm(np.cross([0, 1, 0], z)) if abs(z[1]) < 0.95 else norm(np.cross(z, [1, 0, 0]))
            R = np.column_stack([x, np.cross(z, x), z])
        self.R = np.asarray(R, float)
        self.e = np.asarray(extent, float)

    def dist(self, p):
        l = self.R.T @ (np.asarray(p, float) - self.c)
        if self.kind == "sphere":
            return float(np.linalg.norm(l) - self.r)
        if self.kind == "capsule":
            return float(np.linalg.norm(l - np.array([0, 0, np.clip(l[2], -self.h, self.h)])) - self.r)
        q = np.abs(l) - self.e
        return float(np.linalg.norm(np.maximum(q, 0)) + min(q.max(), 0.0))


def sphere(c, r):
    return Prim("sphere", c, radius=r)


def capsule(c, axis, half, r):
    return Prim("capsule", c, radius=r, half=half, axis=axis)


def box(c, extent, R=None):
    return Prim("box", c, extent=extent, R=np.eye(3) if R is None else R)


def dist(shape, p):
    return min(pr.dist(p) for pr in shape) if shape else 1e9


# ---- the solve
def finger_points(joints, folds, axis, fold):
    """FingerPoints: each joint folded fold * its MaxFold about axis, carrying the ones after it."""
    pos = [np.array(j, float) for j in joints]
    for j in range(len(folds)):
        Q = rot(axis, folds[j] * fold)
        for k in range(j + 1, len(pos)):
            pos[k] = pos[j] + Q @ (pos[k] - pos[j])
    return pos


def chain(root, direction, bones, tip):
    d = norm(direction)
    pts = [np.array(root, float)]
    for b in bones:
        pts.append(pts[-1] + d * b)
    pts.append(pts[-1] + d * tip)
    return pts


def solve_finger(joints, folds, axis0, toward, closing, shape, has_shape=True):
    a = finger_points(joints, folds, axis0, 0.0)
    b = finger_points(joints, folds, axis0, 0.5)
    axis = axis0 if np.sum((b[-1] - toward) ** 2) < np.sum((a[-1] - toward) ** 2) else -np.asarray(axis0)
    contact = None
    if has_shape and shape:
        amount = 1.0
        start = []

        def touches(t):
            pts = finger_points(joints, folds, axis, t)
            n = 0
            for k in range(1, len(pts)):
                for s in (0.25, 0.5, 0.75, 1.0):
                    if dist(shape, pts[k - 1] + (pts[k] - pts[k - 1]) * s) <= FINGER_SKIN and not (n < len(start) and start[n]):
                        return True
                    n += 1
            return False
        T = 0.0
        while T <= 1.0:
            pts = finger_points(joints, folds, axis, T)
            touch = False
            n = 0
            for k in range(1, len(pts)):
                if touch:
                    break
                for s in (0.25, 0.5, 0.75, 1.0):
                    on = dist(shape, pts[k - 1] + (pts[k] - pts[k - 1]) * s) <= FINGER_SKIN
                    if T == 0.0:
                        start.append(on)
                    else:
                        touch |= on and not (n < len(start) and start[n])
                    n += 1
            if touch:
                if REFINE[0]:
                    lo, hi = T - 0.04, T
                    for _ in range(3):
                        mid = 0.5 * (lo + hi)
                        if touches(mid):
                            hi = mid
                        else:
                            lo = mid
                    amount = hi + 0.01
                    contact = hi
                else:
                    amount = T * 1.04
                    contact = T
                break
            T = np.float32(T + np.float32(0.04))
        amount = min(amount, closing)
    elif not has_shape:
        amount = 0.9 * closing
    else:
        amount = 0.55 * closing
    pts = finger_points(joints, folds, axis, amount)
    return pts, amount, contact


def hand(shape, curl, outer=-1.0, has_shape=None):
    """The whole hand closed on shape (palm frame). Returns per finger: points, fold, contact fold, skin gap."""
    if has_shape is None:
        has_shape = bool(shape)
    fd, pn = np.array([1.0, 0, 0]), np.array([0, 0, 1.0])
    curl_axis = np.cross(fd, pn)
    toward = pn * 6.0
    out = {}
    outer_c = outer if outer >= 0 else curl
    for i, (name, f) in enumerate(FINGERS.items()):
        joints = chain(f["root"], (1, 0, 0), f["bones"], f["tip"])[:-1] if f["bones"] else [np.array(f["root"], float)]
        # FingerPoints adds the tip one TipLength beyond the last joint along the last segment (FingerDir for one bone)
        last = joints[-1] - joints[-2] if len(joints) > 1 else fd
        joints = joints + [joints[-1] + norm(last) * f["tip"]]
        pts, amt, con = solve_finger(joints[:len(f["fold"])] + joints[len(f["fold"]):], f["fold"], curl_axis, toward,
                                     outer_c if i >= 2 else curl, shape, has_shape)
        out[name] = (pts, amt, con)
    t = THUMB
    tj = chain(t["root"], t["dir"], t["bones"], t["tip"])
    pts, amt, con = solve_finger(tj, t["fold"], pn, pn * 3.0 - fd * 2.0, curl, shape, has_shape)
    out["thumb"] = (pts, amt, con)
    return out


def skin_gap(shape, pts, samples=8):
    """The closest the finger's skin comes to the shape (bone line minus FingerSkin): < 0 inside, > 0 an air gap."""
    best = 1e9
    for k in range(1, len(pts)):
        for s in np.linspace(0, 1, samples):
            best = min(best, dist(shape, pts[k - 1] + (pts[k] - pts[k - 1]) * s) - FINGER_SKIN)
    return best


def palm_push(shape):
    """How far ApplyArm pushes the palm back off the shape (its skin inside it), cm; and the gap when it floats."""
    d = dist(shape, np.array([0, 0, PALM_SKIN]))
    return d


def report(name, shape, curl, outer=-1.0, visible=None, has_shape=None, note=""):
    """One hold: the hand solved on its shape, measured against what is seen (visible; default the shape itself)."""
    vis = visible if visible is not None else shape
    res = hand(shape, curl, outer, has_shape)
    d = palm_push(shape) if shape else None
    dv = palm_push(vis) if vis else None
    rows = {}
    for f, (pts, amt, con) in res.items():
        g = skin_gap(vis, pts) if vis else None
        rows[f] = dict(fold=round(float(amt), 2), contact=None if con is None else round(float(con), 2),
                       gap=None if g is None else round(g, 2))
    return dict(name=name, palm_shape=None if d is None else round(d, 2), palm_visible=None if dv is None else round(dv, 2),
                fingers=rows, note=note)


def verdict(r):
    """good / fingers through / floating / palm in it, from the numbers (thresholds: 0.35 cm in, 0.6 cm off)."""
    issues = []
    pv = r["palm_visible"]
    if pv is not None and pv < -0.35:
        issues.append("palm %.1f cm in" % -pv)
    if pv is not None and pv > 0.8:
        issues.append("palm %.1f cm off" % pv)
    through = [f for f, v in r["fingers"].items() if v["gap"] is not None and v["gap"] < -0.35]
    off = [f for f, v in r["fingers"].items() if v["gap"] is not None and v["gap"] > 0.6 and f != "thumb"]
    if through:
        issues.append("through: " + ",".join(through))
    if len(off) >= 3:
        issues.append("floating: " + ",".join(off))
    return "good" if not issues else "; ".join(issues)


def palm_sink(shape):
    """How deep a thing goes under the palm's skin (cm), measured as ULyudHandUse::HandUseSkinLift does (15 points of the
    skin, heel to knuckles): what is seen sunk into the palm."""
    worst = 0.0
    for x in (-2.5, -1.0, 0.0, 1.0, 2.0):
        for y in (-2.5, 0.0, 2.0):
            p = np.array([x, y, PALM_SKIN])
            down = 0.0
            while down < 3.0 and dist(shape, p - np.array([0, 0, down])) < 0.0:
                down += 0.1
            worst = max(worst, down)
    return worst


def moved(shape, offset):
    out = []
    for pr in shape:
        q = Prim(pr.kind, pr.c + np.asarray(offset, float), radius=pr.r, half=pr.h, R=pr.R, extent=pr.e)
        out.append(q)
    return out


def mirrored(shape):
    """A left hand's shape seen as a right hand's (the palm frame's Y flipped)."""
    M = np.diag([1.0, -1.0, 1.0])
    return [Prim(pr.kind, M @ pr.c, radius=pr.r, half=pr.h, R=M @ pr.R @ M, extent=pr.e) for pr in shape]


def in_palm(shape, pos, fingers, normal):
    """Prims given in some frame (a prop's) into the palm frame at pos (that frame), FLyudHeldProp::Square's axes."""
    n = norm(normal)
    f = norm(np.asarray(fingers, float) - n * np.dot(fingers, n))
    y = np.cross(n, f)
    R = np.column_stack([f, y, n])          # palm axes in the prop frame
    out = []
    for pr in shape:
        out.append(Prim(pr.kind, R.T @ (pr.c - np.asarray(pos, float)), radius=pr.r, half=pr.h, R=R.T @ pr.R, extent=pr.e))
    return out


def solve(name, shape, curl, visible=None, attached=False, outer=-1.0, fixed_fold=None, left=False, note=""):
    """A hold as the game runs it. shape: what the fingers close on (palm frame, as the hold gives it); visible: what is
    seen (default the shape). attached: the thing rides on the hand's bones (ULyudHandUse, the rod, the reel), so when
    ApplyArm pushes the palm back off the shape (its skin inside it) the thing goes back with the hand and the shape, in
    the hand's frame, ends that far further out than what is seen. fixed_fold: the left hand's old ApplyLeftFist (no shape:
    every finger folds that share whatever is held). left: a left hand (solved mirrored)."""
    if left:
        shape = mirrored(shape) if shape else shape
        visible = mirrored(visible) if visible else visible
    vis = visible if visible is not None else shape
    push = 0.0
    if shape:
        d = dist(shape, np.array([0, 0, PALM_SKIN]))
        push = max(0.0, -d)
    used = moved(shape, (0, 0, push)) if shape else shape
    if not attached and vis is shape:
        vis = used
    elif not attached and vis is not None:
        vis = moved(vis, (0, 0, push))
    if fixed_fold is not None:
        res = hand([], fixed_fold / 0.9, outer, has_shape=False)
    else:
        res = hand(used, curl, outer, bool(used))
    rows = {}
    for f, (pts, amt, con) in res.items():
        g = skin_gap(vis, pts) if vis else None
        rows[f] = dict(fold=round(float(amt), 2), contact=None if con is None else round(float(con), 2),
                       gap=None if g is None else round(g, 2))
    return dict(name=name, push=round(push, 2), sink=round(palm_sink(vis), 2) if vis else 0.0, fingers=rows, note=note)


def judge(r, through=-0.8, off=0.6):
    """good / fingers through / floating / palm in it. The solver's own step (0.04 of a fold, x1.04) squeezes ~0.5 cm in:
    'through' is past 0.8. The thumb model is rough (its root's place is a guess): it is shown, not judged."""
    issues = []
    if r["sink"] > 0.35:
        issues.append("palm %.1f cm in" % r["sink"])
    th = [f for f, v in r["fingers"].items() if f != "thumb" and v["gap"] is not None and v["gap"] < through]
    fl = [f for f, v in r["fingers"].items() if f != "thumb" and v["gap"] is not None and v["gap"] > off]
    if th:
        issues.append("through: " + ",".join(th))
    if len(fl) >= 3:
        issues.append("floating: " + ",".join(fl))
    return "good" if not issues else "; ".join(issues)
