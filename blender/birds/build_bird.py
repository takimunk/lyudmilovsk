"""One bird species, rigged and animated, from Content/BirdsData/species.json (size, wingspan, flight style) and
blender/birds/species_art.py (shape and plumage).

    Blender -b --python blender/birds/build_bird.py -- Rook [--hero] [--previews] [--all-views] [--head] [--lint]
        [--no-export] [--no-separate] [--stats]

--lint runs lint_bird.py on every mesh built (report in <Tag>_lint.json); every mesh is first passed through
lint_bird.separate (near-coplanar feather cards lifted apart) unless --no-separate.

Generalises Murmuration's hero starling (tools/blender/starling_hero.py): the starling is the template, every species is
that bird warped (torso, neck, head, beak), with its own wing and tail lengths and shapes, legs, and its own feather atlas
painted from a field-guide description of each feather tract. Built at template size, then scaled so beak tip to tail
tip is the species' length and the spread wings its wingspan.

Coordinates while building: Y up, +Z forward, +X the bird's left, metres (to_blender() -> Blender X forward, Z up).
Origin = between the feet when perched. Bind pose: body level, wings spread, legs down.

Output (blender/birds/export/<Id>/): <Id>.glb (skinned mesh + clips), <Id>_rig.json (eye positions, sizes),
previews/*.png. Clips: Idle Look Alert Hop Walk Peck Eat Preen Call Takeoff Flap Glide Bound Land Sleep, 30 fps, in place.
Flap is one wingbeat over exactly 1 s (play at WingbeatHz); Hop and Walk one stride over 1 s.
"""
import json
import math
import os
import random
import sys
import zlib

sys.path.insert(0, os.path.dirname(__file__))
import bpy  # noqa: E402
import mathutils  # noqa: E402
import numpy as np  # noqa: E402

import bird_common as C  # noqa: E402
import plumage as PL  # noqa: E402
import species_art as ART  # noqa: E402

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
SPECIES = argv[0] if argv else "Starling"
FLAGS = set(argv[1:])
FPS = 30
TABLE = {s["id"]: s for s in json.load(open(os.path.join(C.ROOT, "unreal", "Lyudmilovsk", "Content", "BirdsData", "species.json")))["species"]}
SP = TABLE[SPECIES]
A = ART.get(SPECIES)          # {"morph": {...}, "plumage": {...}}
M = dict(ART.MORPH_DEFAULTS, **A["morph"])
PLUM = A["plumage"]
rng = random.Random(zlib.crc32(SPECIES.encode()))   # stable across runs (hash() is salted)
OUTDIR = os.environ.get("BIRD_OUTDIR") or os.path.join(C.OUT, SPECIES)
# --hero: the body the player flies in: ~3-4x the feathers, a 4096 atlas, the same skeleton (SK_<Id>_Hero on SKEL_<Id>)
HERO = "--hero" in FLAGS
TAG = SPECIES + ("_Hero" if HERO else "")
if HERO:
    PL.CELL = {k: (w * 2, h * 2) for k, (w, h) in PL.CELL.items()}
os.makedirs(os.path.join(OUTDIR, "previews"), exist_ok=True)


# ====================================================================== small linear algebra
def V(*a):
    return np.array(a, dtype=float)


def nrm(v):
    v = np.asarray(v, float)
    return v / (np.linalg.norm(v) + 1e-12)


def rot_axis(axis, ang):
    axis = nrm(axis)
    x, y, z = axis
    c, s = math.cos(ang), math.sin(ang)
    C1 = 1 - c
    return np.array([[c + x * x * C1, x * y * C1 - z * s, x * z * C1 + y * s],
                     [y * x * C1 + z * s, c + y * y * C1, y * z * C1 - x * s],
                     [z * x * C1 - y * s, z * y * C1 + x * s, c + z * z * C1]])


def rx(a):
    return rot_axis((1, 0, 0), a)


def ry(a):
    return rot_axis((0, 1, 0), a)


def rz(a):
    return rot_axis((0, 0, 1), a)


def nose_up(deg):
    return rx(-math.radians(deg))


def frame_of(d, u):
    d = nrm(d)
    u = nrm(np.asarray(u, float) - d * np.dot(u, d))
    return np.column_stack([d, u, np.cross(d, u)])


def frame_map(d0, u0, d1, u1):
    return frame_of(d1, u1) @ frame_of(d0, u0).T


def rot_between(a, b):
    a, b = nrm(a), nrm(b)
    c = np.cross(a, b)
    s = np.linalg.norm(c)
    if s < 1e-9:
        return np.eye(3)
    return rot_axis(c, math.atan2(s, float(np.dot(a, b))))


def nlerp(a, b, t):
    return nrm(np.asarray(a) * (1 - t) + np.asarray(b) * t)


def smooth(a, b, x):
    t = min(1.0, max(0.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


# ====================================================================== the template warp (starling -> species)
CYB = 0.0505                      # body centre height of the template
H0 = V(0, 0.0605, 0.064)          # template head centre
EYE_T = V(0.0104, 0.0628, 0.0688)  # template eye (left)
BEAK_Z0 = 0.0795                  # template beak base
LEGLIFT = 0.0                     # set by setup_legs so the feet stand on y = 0


def head_centre():
    return V(0, CYB + (H0[1] - CYB) * M["body_h"] + M["neck_up"], 0.032 * M["body_len"] + (H0[2] - 0.032) * M["neck"])


def warp(p):
    p = np.asarray(p, float)
    x, y, z = p
    body = V(x * M["body_w"], CYB + (y - CYB) * M["body_h"], z * M["body_len"])
    head = head_centre() + (p - H0) * M["head"]
    t = smooth(0.024, 0.058, z)   # a long blend: a short neck must not crease
    out = body * (1 - t) + head * t
    out[1] += LEGLIFT
    return out


# ====================================================================== skeleton (species space; scaled by S at the end)
BONES = {}


def bone(name, head, tail, parent):
    BONES[name] = (V(*head), V(*tail), parent)


NECKS = ["neck", "neck2", "neck3"][:max(1, min(3, M["n_neck"]))]


def resample(arr, n):
    """A per-feather list (lengths, a profile) stretched to n feathers."""
    return list(np.interp(np.linspace(0, 1, n), np.linspace(0, 1, len(arr)), arr))


# feather counts by family (species_art morph): songbirds 9 visible primaries, crows, gulls, pigeons, swifts, raptors and
# the cormorant 10; true secondaries 6 in songbirds up to ~17 in gulls and the cormorant; tail feather pairs 5 (swift) to 7
TF_N = M["n_tail"]
WING = {}       # SHOULDER ELBOW WRIST HANDTIP, P_LEN S_LEN
P_N = M["n_prim"]
S_N = M["n_sec"]         # true secondaries; + 3 tertials + 3 humerals
S_TOTAL = S_N + 6
P_LEN_T = resample([0.056, 0.058, 0.061, 0.064, 0.067, 0.070, 0.073, 0.075, 0.072], P_N)
S_LEN_T = resample([0.054, 0.049], S_N) + [0.045, 0.041, 0.037, 0.034, 0.031, 0.027]
SHOULDER_T, ELBOW_T, WRIST_T, HANDTIP_T = V(0.016, 0.057, 0.020), V(0.050, 0.058, 0.012), V(0.098, 0.059, 0.020), V(0.130, 0.059, 0.012)


def p_root(i):
    t = i / (P_N - 1.0)
    W = WING
    return W["WRIST"] + (W["HANDTIP"] - W["WRIST"]) * (0.12 + 0.88 * t) + V(0, 0.0007 * (P_N - 1 - i) * W["k"], 0)


def p_dir(i):
    b = math.radians(M["prim_angle0"] - i * M["prim_fan"] / (P_N - 1))
    return V(math.cos(b), 0, -math.sin(b))


def s_root(i):
    W = WING
    if i > S_N + 2:
        t = (i - S_N - 2) / 3.6
        return W["ELBOW"] + V(0.004, 0, 0) * W["k"] + (W["SHOULDER"] + V(0.004, 0, 0) * W["k"] - W["ELBOW"]) * t + V(0, 0.0004 * i - 0.0008, 0) * W["k"]
    t = i / (S_N + 2.0)
    return W["WRIST"] + (W["ELBOW"] + V(0.004, 0, 0) * W["k"] - W["WRIST"]) * t + V(0, 0.0004 * i - 0.0008, 0) * W["k"]


def s_dir(i):
    b = math.radians(78 + i * 20 / (S_N + 2))
    return V(math.cos(b), 0, -math.sin(b))


def tail_len(k):
    sh = M["tail_shape"]
    u = k / (TF_N - 1.0)
    m = 1.0
    if sh == "fork":
        m = 1 + M["fork"] * u ** 1.6
    elif sh == "round":
        m = 1 - 0.22 * u ** 2
    elif sh == "wedge":
        m = 1 - M["fork"] * u ** 1.1
    elif sh == "notch":
        m = 1 + 0.07 * u
    if k == TF_N - 1:
        m += M["streamer"]
    return (0.064 - 0.0012 * k) * M["tail"] * m


def eye_point(sx):
    """The eye (species space): the template's, or on a scanned body the scan's own eye spot: just behind the bill
    base (u 0.92), on the side of the head a little above its centre, just inside the skin (the bird's own camera)."""
    if not (SCAN is not None and globals().get("SCAN_S")):
        return warp(EYE_T * V(sx, 1, 1))
    u = float(os.environ.get("BIRD_EYE_U", 0.92))
    th = math.radians(float(os.environ.get("BIRD_EYE_DEG", 18)))
    th = th if sx > 0 else math.pi - th
    C0, T0, N0 = _centre(u)
    r = _scan_rc(u, th)[0] * LT * 0.9
    p = C0 + V(1, 0, 0) * r * math.cos(th) + N0 * r * math.sin(th)
    p[1] += LEGLIFT
    return p


def build_skeleton(wk):
    """wk: wing scale factor (solved for the wingspan)."""
    BONES.clear()
    bone("root", (0, 0, 0), (0, 0.012, 0), None)
    bone("body", warp((0, 0.046, -0.018)), warp((0, 0.050, 0.028)), "root")
    # the neck: one bone, or a chain of 2-3 for long-necked birds (an S-curve needs more than one joint)
    a, b = V(0, 0.054, 0.034), V(0, 0.059, 0.052)
    parent = "body"
    for j, nm in enumerate(NECKS):
        bone(nm, warp(a + (b - a) * j / len(NECKS)), warp(a + (b - a) * (j + 1) / len(NECKS)), parent)
        parent = nm
    bone("head", warp((0, 0.059, 0.053)), warp((0, 0.062, 0.078)), parent)
    bone("jaw", warp((0, 0.0566, BEAK_Z0 - 0.002)), warp((0, 0.0560, BEAK_Z0 + 0.027 * M["beak_len"])), "head")
    # the eyes as bones: GetSocketLocation("eye_l") works on them (the bird's own camera)
    bone("eye_l", eye_point(1), eye_point(1) + V(0.004, 0, 0), "head")
    bone("eye_r", eye_point(-1), eye_point(-1) + V(-0.004, 0, 0), "head")
    bone("tail", warp((0, 0.050, -0.040)), warp((0, 0.050, -0.058)), "body")
    for k in range(TF_N):
        for side, sx in (("L", 1), ("R", -1)):
            a = math.radians((1.5 + 2.4 * k * 5.0 / (TF_N - 1)) * M["tail_fan"]) * sx
            h = warp((sx * (0.0015 + 0.0019 * k * 5.0 / (TF_N - 1)) * M["tail_width"], 0.0492 - 0.0003 * k, -0.043))
            d = V(math.sin(a), 0, -math.cos(a))
            bone(f"tf.{side}.{k + 1}", h, h + d * tail_len(k), "tail")
    W = WING
    W["k"] = wk
    W["SHOULDER"] = warp(SHOULDER_T)
    W["ELBOW"] = W["SHOULDER"] + (ELBOW_T - SHOULDER_T) * M["arm"] * wk
    W["WRIST"] = W["ELBOW"] + (WRIST_T - ELBOW_T) * M["arm"] * wk
    W["HANDTIP"] = W["WRIST"] + (HANDTIP_T - WRIST_T) * M["hand"] * wk
    prof = resample(M["prim_profile"], P_N)
    if M["p_outer"] != 1.0:    # the outermost primary (p10) of crows, pigeons and gulls: shorter than the next
        prof[-1] *= M["p_outer"]
    W["P_LEN"] = [P_LEN_T[i] * M["prim"] * wk * prof[i] for i in range(P_N)]
    W["S_LEN"] = [S_LEN_T[i] * M["sec"] * wk for i in range(S_TOTAL)]
    if SCAN_S and WPH and os.environ.get("BIRD_WING_FIT", "1") == "1":
        fit_wing_outline(W)
    for side, sx in (("L", 1), ("R", -1)):
        Mx = np.diag([sx, 1, 1])
        bone(f"humerus.{side}", Mx @ W["SHOULDER"], Mx @ W["ELBOW"], "body")
        bone(f"forearm.{side}", Mx @ W["ELBOW"], Mx @ W["WRIST"], f"humerus.{side}")
        bone(f"hand.{side}", Mx @ W["WRIST"], Mx @ W["HANDTIP"], f"forearm.{side}")
        bone(f"primaries.{side}", Mx @ (W["WRIST"] + V(0.004, 0, -0.001) * wk), Mx @ (W["WRIST"] + V(0.014, 0, -0.003) * wk), f"hand.{side}")
        for i in range(P_N):
            r = p_root(i)
            bone(f"p{i + 1}.{side}", Mx @ r, Mx @ (r + p_dir(i) * W["P_LEN"][i]), f"primaries.{side}")
        for i in range(S_TOTAL):
            r = s_root(i)
            bone(f"s{i + 1}.{side}", Mx @ r, Mx @ (r + s_dir(i) * W["S_LEN"][i]), f"forearm.{side}" if i < S_N + 3 else f"humerus.{side}")
    setup_legs()


LEG = {}


def setup_legs():
    global LEGLIFT
    for side, sx in (("L", 1), ("R", -1)):
        hip = warp((sx * 0.010, 0.043, -0.004))
        knee = warp((sx * 0.0125, 0.036, 0.006))
        ankle = knee + V(-0.0007 * sx, -0.010, -0.011) * M["shin"]
        foot = ankle + V(0.0002 * sx, -0.0244, 0.008) * M["tarsus"]
        LEG[side] = [hip, knee, ankle, foot]
    # stand on y = 0
    lift = -LEG["L"][3][1] + 0.0016
    if abs(lift) > 1e-7:
        LEGLIFT += lift
        for side in LEG:
            LEG[side] = [p + V(0, lift, 0) for p in LEG[side]]
        return "again"
    for side, sx in (("L", 1), ("R", -1)):
        hip, knee, ankle, foot = LEG[side]
        bone(f"thigh.{side}", hip, knee, "body")
        bone(f"shin.{side}", knee, ankle, f"thigh.{side}")
        bone(f"tarsus.{side}", ankle, foot, f"shin.{side}")
        bone(f"toes.{side}", foot, foot + V(0, -0.0004, 0.019 * M["toes"]), f"tarsus.{side}")
        hd = FEET[M["foot"]](sx)[3][0]
        bone(f"hallux.{side}", foot, foot + V(math.sin(hd), -0.04, math.cos(hd)) * 0.011 * M["toes"] * M["hallux"], f"tarsus.{side}")
    # the toes' outer halves (they curl round a branch): appended last so every older bone keeps its index
    for side, sx in (("L", 1), ("R", -1)):
        foot = LEG[side][3]
        toes = FEET[M["foot"]](sx)
        for nm, (ang, Lt, _), par in (("toetip", toes[0], "toes"), ("halluxtip", toes[3], "hallux")):
            a_, b_ = toe_point(foot, ang, Lt, TOE_JOINT), toe_point(foot, ang, Lt, 1.0)
            bone(f"{nm}.{side}", a_, b_, f"{par}.{side}")


TOE_JOINT = 0.5


def toe_point(foot, ang, Lt, t):
    """A point on a toe's centre line (Lt before the species' toe scale), t 0 at the foot .. 1 at the tip."""
    d = V(math.sin(ang), 0, math.cos(ang))
    return foot + d * Lt * M["toes"] * t + V(0, -0.0003 * t, 0)


def toe_w(bn, side, t):
    """Weights along a toe: its base bone, blended over ~20% of its length into the tip bone at the joint."""
    tip = "halluxtip" if bn == "hallux" else "toetip"
    k = smooth(TOE_JOINT - 0.1, TOE_JOINT + 0.1, t)
    w = {}
    if k < 0.999:
        w[f"{bn}.{side}"] = 1 - k
    if k > 0.001:
        w[f"{tip}.{side}"] = k
    return w


def order():
    out = []

    def add(n):
        if n in out:
            return
        p = BONES[n][2]
        if p:
            add(p)
        out.append(n)
    for n in BONES:
        add(n)
    return out


# ====================================================================== the plumage map
FALLBACK = {
    "forehead": "crown", "crown": "head", "supercilium": "crown", "eyestripe": "ear", "lore": "ear", "ear": "head",
    "malar": "ear", "nape": "head", "neckside": "nape", "head": "upper",
    "chin": "throat", "throat": "breast", "breast": "under", "breastside": "breast", "belly": "under", "vent": "belly",
    "flank": "belly", "mantle": "upper", "back": "mantle", "rump": "back", "uppertail": "rump", "scapular": "mantle",
    "undertail": "vent", "lcovert": "mantle", "mcovert": "lcovert", "gcovert": "mcovert", "pcovert": "gcovert",
    "alula": "pcovert", "underwing": "under", "axillary": "underwing", "tertial": "secondary", "secondary": "primary",
    "primary": "upper", "tail": "upper", "trousers": "flank", "crest": "crown",
    "uwmedian": "underwing", "uwmarginal": "underwing", "uwprimary": "underwing", "secondary_u": "secondary", "primary_u": "primary",
}


class Q:
    """Where a feather sits, for the plumage rules (template coordinates)."""

    def __init__(self, z, th, region):
        self.z, self.th = z, th
        self.s = math.sin(th)
        self.c = abs(math.cos(th))
        p = surf(z, th)
        self.x, self.y = p[0], p[1]
        self.dz = z - EYE_T[2]
        self.dy = p[1] - EYE_T[1]
        self.region = region
        self.head = z > 0.050


def region_at(z, th):
    s, c = math.sin(th), abs(math.cos(th))
    p = surf(z, th)
    if z > 0.050:
        dz, dy = z - EYE_T[2], p[1] - EYE_T[1]
        if s < -0.45:
            return "chin" if z > 0.071 else "throat"
        if s > 0.62:
            return "forehead" if z > 0.073 else ("crown" if z > 0.057 else "nape")
        if dz > 0.0025 and -0.0035 < dy < 0.0022:
            return "lore"
        if 0.0022 <= dy < 0.0050 and dz > -0.011:
            return "supercilium" if z < 0.074 else "forehead"
        if -0.0016 < dy < 0.0022 and dz <= 0.0025:
            return "eyestripe" if dz > -0.012 else "neckside"
        if -0.0085 < dy <= -0.0016 and dz > -0.012:
            return "ear" if dz < 0.0035 else "malar"
        if dy <= -0.0085:
            return "malar" if dz > -0.006 else "throat"
        if dy >= 0.0050:
            return "crown" if z > 0.057 else "nape"
        return "neckside" if s < 0.2 else "nape"
    if z > 0.036:
        if s > 0.35:
            return "nape"
        if s < -0.35:
            return "throat" if z > 0.044 else "breast"
        return "neckside"
    if s > 0.35:
        return "mantle" if z > 0.012 else ("back" if z > -0.018 else ("rump" if z > -0.040 else "uppertail"))
    if s < -0.35:
        return "breast" if z > 0.012 else ("belly" if z > -0.025 else "vent")
    return "breastside" if z > 0.010 else "flank"


def resolve(region):
    r = region
    while r is not None:
        if r in PLUM["regions"]:
            return PLUM["regions"][r]
        r = FALLBACK.get(r)
    raise KeyError(f"{SPECIES}: no style for region {region} (define 'upper' and 'under')")


def style_for(z, th, jitter=0.0006):
    zz = z + rng.uniform(-jitter, jitter)
    q = Q(zz, th + rng.uniform(-0.05, 0.05) * (jitter > 0), None)
    q.region = region_at(q.z, q.th)
    for pred, name in PLUM.get("rules", []):
        if pred(q):
            return name
    return resolve(q.region)


def tract(name, i=None):
    """Style of a wing / tail tract feather (a name, or a list indexed by i): the tract's own entry in "tracts" or
    "regions", else its fallback's."""
    tr, rg = PLUM.get("tracts", {}), PLUM["regions"]
    r = name
    v = None
    while r is not None and v is None:
        v = tr.get(r, rg.get(r))
        r = FALLBACK.get(r)
    if v is None:
        raise KeyError(f"{SPECIES}: no style for tract {name}")
    if isinstance(v, (list, tuple)):
        # a list describes the tract feather by feather (p1 -> outermost, tail centre -> outer): stretch it over the
        # species' own feather count
        n = {"primary": P_N, "secondary": S_N, "tail": TF_N}.get(name, len(v))
        j = int(round((i or 0) * (len(v) - 1) / max(n - 1, 1))) if n != len(v) else (i or 0)
        return v[min(j, len(v) - 1)]
    return v


# ====================================================================== atlas
ATL = PL.Atlas(4096 if HERO else 2048)
SHAPE = M.get("feather_shapes", {})


TONE = {"1": 0.95, "2": 1.045}   # cell variant -> brightness


def cell(kind, style, variant=0):
    if PLUM["styles"].get(style, {}).get("bare"):
        style = "__bare__" + style
    w, h = PL.CELL[kind if kind in PL.CELL else "contour"]
    key = f"{kind}:{style}:{variant}"
    if ATL.cells and key not in ATL.cells:   # packed already (a LOD built after LOD0): reuse another variant
        other = next((k for k in ATL.cells if k.startswith(f"{kind}:{style}:")), None)
        if other:
            return other
        raise KeyError(f"{SPECIES}: cell {key} not in the packed atlas")
    ATL.request(key, kind, style, w, h, zlib.crc32(key.encode()) % 100000, SHAPE.get(kind, {}))
    return key


def bare_cells():
    bw = (2048 if HERO else 1024) if SCAN_B else 256
    if SCAN_S:
        ATL.request("scan", "scan", None, 2048, 2048, 0, {})
        if SCAN_OVR.get("back_patch"):
            ATL.request("scanback", "scanback", None, 256, 256, 0, {})
    for k, (w, h) in {"body": (bw, bw), "beak": (128, 128), "legs": (128, 64), "eye": (256, 256) if HERO else (128, 128), "eyering": (32, 32)}.items():
        ATL.request(k, k, None, w, h, 0, {})


def paint_atlas(variant=""):
    if not variant:
        ATL.pack()
    n = ATL.size
    col = np.zeros((n, n, 3))
    alpha = np.zeros((n, n))
    height = np.zeros((n, n))
    rough = np.full((n, n), 0.55)
    irid = np.zeros((n, n))
    B = PLUM["bare"]
    for key, kind, style, w, h, seed, shape in ATL.requests:
        x0, y0, _, _ = ATL.cells[key]
        if kind == "scan":
            c, a, hh, r, ir = paint_scan_cell(w, h)
        elif kind == "scanback":
            c, a, hh, r, ir = paint_scan_back(w, h)
        elif kind == "body":
            c, a, hh, r, ir = paint_body(w, h)
        elif kind == "beak":
            c, a, hh, r, ir = paint_beak(w, h, B)
        elif kind == "legs":
            yy, xx = np.mgrid[0:h, 0:w]
            sc = 0.5 + 0.5 * np.sin(yy * 2 * math.pi / 8.0)
            c = PL.L(B["legs"]) * (0.82 + 0.18 * sc)[..., None]
            a, hh, r, ir = np.ones((h, w)), sc, np.full((h, w), 0.5), np.zeros((h, w))
        elif kind == "eye":
            c, hh = paint_eye(w, h, B)
            a, r, ir = np.ones((h, w)), np.full((h, w), 0.04), np.zeros((h, w))
        elif kind == "eyering":
            c = np.broadcast_to(PL.L(B.get("eyering", "#2a2522")), (h, w, 3)).copy()
            a, hh, r, ir = np.ones((h, w)), np.zeros((h, w)), np.full((h, w), 0.45), np.zeros((h, w))
        else:
            st = PLUM["styles"][style.replace("__bare__", "")]
            c, a, hh, r, ir = PL.paint_cell(kind, st, w, h, seed, shape)
            # variant cells a shade apart: neighbouring feathers never quite the same colour (a row of identical
            # cards reads as one flat block)
            c = c * TONE.get(key.rsplit(":", 1)[-1].lstrip("c"), 1.0)
            if key in WCARD:
                c = wing_photo_cell(key, w, h, c, a)
            if key in AO_KEYS:
                c = covert_shade(kind, c, a, w, h)
        col[y0:y0 + h, x0:x0 + w] = c
        alpha[y0:y0 + h, x0:x0 + w] = a
        height[y0:y0 + h, x0:x0 + w] = hh
        rough[y0:y0 + h, x0:x0 + w] = r
        irid[y0:y0 + h, x0:x0 + w] = ir
    # colour under transparent texels: the nearest opaque colour, so mips don't halo
    col = bleed(col, alpha)
    srgb = C.lin_to_srgb(col)
    rgba = np.concatenate([srgb, alpha[..., None]], axis=2).astype(np.float32)
    albedo = save_image(f"T_{TAG}_Albedo" + (f"_{variant}" if variant else ""), rgba, alpha=True)
    if variant:
        return albedo
    nmap = C.normal_from_height(height, 0.35)
    normal = save_image(f"T_{TAG}_Normal", np.concatenate([nmap, np.ones((n, n, 1))], axis=2).astype(np.float32), data=True)
    params = np.stack([rough, irid, alpha, np.ones((n, n))], axis=2).astype(np.float32)
    par = save_image(f"T_{TAG}_Params", params, data=True)
    return albedo, normal, par


def covert_shade(kind, c, a, w, h):
    """A covert's cell shaded the way it lies in its row: darker toward its base, where the row in front overlaps it (a
    soft occlusion band that brightens into the exposed tip), a touch darker along its sides (under the neighbours'
    shingled edges), and the hard pattern edges softened (fringes and tips read as a soft gradient, not a cut line), so
    rows grade into each other instead of each ending in a step. Long coverts (greater, primary coverts) are covered
    over more of their length than the short contour-shaped lesser and median ones."""
    yy, xx = np.mgrid[0:h, 0:w] + 0.5
    t = yy / h
    sx = np.abs(xx / w * 2 - 1)
    # (the band runs from under the overlap, where the row in front ends at about half way along, into the tip)
    lo, hi = (0.42, 0.93) if kind in ("gcovert", "pcovert", "underwing") else (0.36, 0.9)
    u = np.clip((t - lo) / (hi - lo), 0, 1)
    occ = 1.0 - 0.38 * (1.0 - u * u * (3 - 2 * u))
    occ *= 1.0 - 0.07 * np.clip((sx - 0.55) / 0.45, 0, 1)
    soft = c.copy()
    m = (a > 0.05)[..., None].astype(float)
    for _ in range(3):   # a small blur inside the feather (alpha-weighted: no outside colour bleeds in)
        acc = sum(np.roll(np.roll(soft * m, dy, 0), dx, 1) for dy in (-1, 0, 1) for dx in (-1, 0, 1))
        cnt = sum(np.roll(np.roll(m, dy, 0), dx, 1) for dy in (-1, 0, 1) for dx in (-1, 0, 1))
        soft = np.where(m > 0, acc / np.maximum(cnt, 1e-6), soft)
    # the pattern's contrast eased toward the feather's own median colour (each covert's pale fringe drawn at full
    # strength outlined every feather: rows of scales; a soft fringe lets the rows run into each other)
    inside = a > 0.5
    med = np.median(soft[inside], axis=0) if inside.any() else soft.reshape(-1, 3).mean(axis=0)
    calm = med + (0.4 * c + 0.6 * soft - med) * 0.55
    return np.clip(calm * occ[..., None], 0, 1)


def bleed(col, alpha, it=6):
    c = col * alpha[..., None]
    w = alpha.copy()
    for _ in range(it):
        cs = sum(np.roll(np.roll(c, dy, 0), dx, 1) for dy in (-2, 0, 2) for dx in (-2, 0, 2))
        ws = sum(np.roll(np.roll(w, dy, 0), dx, 1) for dy in (-2, 0, 2) for dx in (-2, 0, 2))
        fill = (w < 0.5) & (ws > 0)
        c = np.where(fill[..., None], cs / np.maximum(ws, 1e-6)[..., None], c)
        w = np.where(fill, 1.0, w)
    return np.where(alpha[..., None] > 0.5, col, np.where(w[..., None] > 0, c, col))


def save_image(name, rgba, alpha=False, data=False):
    h, w = rgba.shape[:2]
    im = bpy.data.images.new(name, w, h, alpha=True, float_buffer=False)
    if data:
        im.colorspace_settings.name = "Non-Color"
    im.pixels.foreach_set(rgba.ravel())
    path = os.path.join(OUTDIR, name + ".png")
    im.filepath_raw = path
    im.file_format = "PNG"
    im.save()
    im.source = "FILE"
    im.reload()
    if data:
        im.colorspace_settings.name = "Non-Color"
    im.pack()
    im.alpha_mode = "STRAIGHT" if alpha else "NONE"
    return im


NZ_BODY, NA_BODY = (66, 42) if HERO else (44, 28)


def body_zs():
    return [-0.056 + (0.0825 + 0.056) * (0.5 - 0.5 * math.cos(math.pi * i / NZ_BODY)) for i in range(NZ_BODY + 1)]


def paint_eye(w, h, B):
    """The eyeball seen along its axis (uv radius = sin of the angle from the axis): pupil, iris with radial fibres
    and rings, a dark limbal ring, then the dark rest of the ball under the lids."""
    yy, xx = np.mgrid[0:h, 0:w] + 0.5
    dx, dy = xx / w - 0.5, yy / h - 0.5
    rr = np.hypot(dx, dy) * 2
    ang = np.arctan2(dy, dx)
    R = np.random.default_rng(zlib.crc32(SPECIES.encode()) % 1000)
    iris = PL.L(B["iris"])
    P_R, I_R = 0.28 * B.get("pupil", 1.0), 0.60
    fib = np.zeros((h, w))
    for k, amp in ((23, 0.5), (41, 0.3), (67, 0.2)):
        fib += amp * np.sin(ang * k + R.uniform(0, 6) + 3 * rr)
    rings = 0.5 + 0.5 * np.sin((rr - P_R) / (I_R - P_R) * math.pi * 5)
    t = np.clip((rr - P_R) / (I_R - P_R), 0, 1)
    shade = 0.62 + 0.25 * t + 0.1 * fib * (1 - 0.5 * t) - 0.08 * rings
    c = iris * shade[..., None]
    c = c * (1 + 0.35 * np.exp(-((rr - (P_R + 0.05)) / 0.03) ** 2))[..., None]   # the collarette, a paler ring by the pupil
    lim = np.clip((rr - I_R + 0.05) / 0.08, 0, 1)                                    # limbal ring: the iris darkens to its edge
    c = c * (1 - 0.7 * lim)[..., None]
    c = np.where((rr > I_R + 0.06)[..., None], iris * 0.12 + PL.L("#1a1412") * 0.5, c)
    pup = np.clip((P_R - rr) / 0.02, 0, 1)
    c = c * (1 - pup)[..., None] + PL.L("#030303") * pup[..., None]
    hh = np.where(rr < I_R, 0.3 * fib * (rr > P_R), 0.0)
    return np.clip(c, 0, 1), hh


def paint_body(w, h):
    """The skin under the feathers, coloured by tract (seen between feathers and on far LODs)."""
    if SCAN_B:
        return paint_body_scan(w, h)
    zs = body_zs()
    c = np.zeros((h, w, 3))
    nz = C.tile_noise(max(w, h), 91, 1.2)[:h, :w]
    save = rng.getstate()
    for yi in range(h):
        z = zs[0] + (zs[-1] - zs[0]) * 0
        fz = yi / (h - 1) * NZ_BODY
        z = np.interp(fz, range(NZ_BODY + 1), zs)
        for xi in range(w):
            th = 2 * math.pi * (xi / (w - 1))
            st = PLUM["styles"][style_for(z, th, jitter=0.0)]
            c[yi, xi] = PL.L(st.get("skin", st["c"]))
            if SCAN is not None and not st.get("bare"):
                sn = style_for(z, th, jitter=0.0)
                c[yi, xi] = c[yi, xi] * float(np.clip(_lum(scan_colour(z, th)) / max(_lum(scan_means().get(sn, scan_colour(z, th))), 1e-4), 0.35, 2.2))
    rng.setstate(save)
    c = c * (1 + 0.08 * nz)[..., None]
    return np.clip(c, 0, 1), np.ones((h, w)), 0.3 * nz, np.full((h, w), 0.6), np.zeros((h, w))


def paint_beak(w, h, B):
    """u around the beak (0..0.5 upper mandible, 0.5..1 lower; 0.95.. the mouth), v base -> tip."""
    yy, xx = np.mgrid[0:h, 0:w] + 0.5
    u, v = xx / w, yy / h
    base, tip = PL.L(B["beak"]), PL.L(B.get("beak_tip", B["beak"]))
    lower = PL.L(B.get("lower", B["beak"]))
    lower_tip = PL.L(B.get("lower_tip", B.get("beak_tip", B.get("lower", B["beak"]))))
    k = np.clip((v - B.get("tip_from", 0.55)) / 0.35, 0, 1)[..., None]
    up = base * (1 - k) + tip * k
    lo = lower * (1 - k) + lower_tip * k
    c = np.where((u < 0.5)[..., None], up, lo)
    if B.get("gonys"):  # gull's red spot near the tip of the lower mandible
        m = (u > 0.62) & (u < 0.88) & (v > 0.66) & (v < 0.86)
        c = np.where(m[..., None], PL.L(B["gonys"]), c)
    if B.get("base_skin"):  # pale bare base (rook)
        m = v < B.get("base_skin_len", 0.25)
        c = np.where(m[..., None], PL.L(B["base_skin"]), c)
    if B.get("cere"):  # pigeons: white cere on top at the base
        m = (u < 0.5) & (u > 0.12) & (u < 0.38) & (v < 0.32)
        c = np.where(m[..., None], PL.L(B["cere"]), c)
    mouth = u > 0.93
    c = np.where(mouth[..., None], PL.L(B.get("mouth", "#c86a6a")), c)
    c = c * (0.94 + 0.06 * np.sin(v * 40))[..., None]
    r = np.where(mouth, 0.4, B.get("beak_rough", 0.52))   # horn is matte
    return np.clip(c, 0, 1), np.ones((h, w)), 0.2 * np.sin(v * 40), r, np.zeros((h, w))


# ====================================================================== mesh builder with skin weights
PLUMAGE, BARE, EYE, SKULL = range(4)


class SkinBuilder:
    """faces: (vertex ids, material, uvs, part, zt). part: one card / tube / shell (the lint's unit: faces of one part
    may touch, two parts must not z-fight); zt: template z of the feather's root for the hero's Skull slot (None: never)."""

    def __init__(self):
        self.verts, self.weights, self.faces = [], [], []
        self.w = {"body": 1.0}
        self.part = 0
        self.zt = None
        self.names = {}

    def new_part(self, name="?"):
        self.part += 1
        self.names[self.part] = name
        return self.part

    def v(self, p, w=None):
        self.verts.append(tuple(float(c) for c in p))
        self.weights.append(dict(w if w is not None else self.w))
        return len(self.verts) - 1

    def f(self, idx, uvs, mat):
        self.faces.append((tuple(idx), mat, uvs, self.part, self.zt))

    def mirror_from(self, start_v, start_f, rename):
        off = len(self.verts) - start_v
        for i in range(start_v, start_v + off):
            p = self.verts[i]
            self.verts.append((-p[0], p[1], p[2]))
            self.weights.append({rename(k): w for k, w in self.weights[i].items()})
        nf = len(self.faces)
        poff = self.part + 1
        top = self.part
        for j in range(start_f, nf):
            idx, m, uvs, part, zt = self.faces[j]
            self.faces.append((tuple(reversed([i + off for i in idx])), m, list(reversed(uvs)) if uvs else None, part + poff, zt))
            self.names[part + poff] = self.names.get(part, "?") + "_R"
            top = max(top, part + poff)
        self.part = top


def swap_side(name):
    return name.replace(".L", ".R") if name.endswith(".L") or ".L." in name else name


def uvp(item, du, dv):
    """A rect uv item nudged by (du, dv) cell units: faces that sample one colour still get a real (tiny) uv area, so
    tangents are defined (zero-area uvs break MikkTSpace tangents and the normal map)."""
    return ("r", item[1], item[2] + du, item[3] + dv)


def blend_w(z):
    def ramp(a, b):
        return min(1.0, max(0.0, (z - a) / (b - a)))
    w = {}
    t_tail = 1 - ramp(-0.050, -0.036)
    t_neck = ramp(0.026, 0.044)
    t_head = ramp(0.046, 0.058)
    wt = t_tail * 0.8
    wh = t_head
    wn = t_neck * (1 - t_head)
    wb = max(0.0, 1 - wt - wn - wh)
    for k, val in (("tail", wt), ("head", wh), ("body", wb)):
        if val > 1e-3:
            w[k] = val
    if wn > 1e-3:   # shared out along the neck chain by where along the neck the point is
        u = min(max((z - 0.034) / 0.018, 0.0), 0.9999) * len(NECKS) - 0.5
        for j, nm in enumerate(NECKS):
            share = max(0.0, 1.0 - abs(u - j)) if len(NECKS) > 1 else 1.0
            if j == 0 and u < 0:
                share = 1.0
            if j == len(NECKS) - 1 and u > j:
                share = 1.0
            if share > 1e-3:
                w[nm] = w.get(nm, 0.0) + wn * share
    return w


# ---------------------------------------------------------------- body surface (template space)
STATIONS = [  # z, half-width, half-height up, half-height down, centre y
    (-0.056, 0.006, 0.004, 0.004, 0.0525), (-0.050, 0.011, 0.0075, 0.008, 0.0525), (-0.040, 0.0162, 0.012, 0.0125, 0.0515),
    (-0.026, 0.0208, 0.0168, 0.0185, 0.0500), (-0.010, 0.0236, 0.0198, 0.0220, 0.0490), (0.006, 0.0242, 0.0208, 0.0230, 0.0495),
    (0.020, 0.0228, 0.0200, 0.0215, 0.0515), (0.032, 0.0192, 0.0180, 0.0180, 0.0545), (0.042, 0.0160, 0.0160, 0.0145, 0.0575),
    (0.052, 0.0150, 0.0150, 0.0128, 0.0595), (0.062, 0.0140, 0.0134, 0.0118, 0.0608), (0.070, 0.0118, 0.0108, 0.0098, 0.0602),
    (0.076, 0.0086, 0.0080, 0.0072, 0.0590), (0.0805, 0.0052, 0.0050, 0.0046, 0.0578), (0.0825, 0.0, 0.0, 0.0, 0.0575),
]


def station(z):
    zs = [s[0] for s in STATIONS]
    z = min(max(z, zs[0]), zs[-1])
    i = max(j for j in range(len(zs) - 1) if zs[j] <= z)
    i = min(i, len(zs) - 2)
    t = (z - zs[i]) / (zs[i + 1] - zs[i])
    P = [STATIONS[max(i - 1, 0)], STATIONS[i], STATIONS[i + 1], STATIONS[min(i + 2, len(STATIONS) - 1)]]
    out = []
    for k in range(1, 5):
        p0, p1, p2, p3 = (q[k] for q in P)
        out.append(0.5 * (2 * p1 + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (-p0 + 3 * p1 - 3 * p2 + p3) * t ** 3))
    return out


def surf(z, th):
    hw, hu, hd, cy = station(z)
    c, s = math.cos(th), math.sin(th)
    kh = smooth(0.044, 0.056, z)          # the species' throat / crown fullness, blended in over the neck
    kb = 1 - smooth(-0.03, -0.012, z)     # and the belly, over the rear body (no steps: a step stands feathers up)
    hd *= 1 + (M["throat"] - 1) * kh + (M["belly"] - 1) * kb + M["keel"] * math.exp(-((z - 0.008) / 0.024) ** 2)
    hu *= 1 + (M["crown_h"] - 1) * kh
    if M["neck_thin"]:   # a slender neck between body and head (swan, cormorant)
        kn = M["neck_thin"] * math.exp(-((z - 0.043) / 0.008) ** 2)
        hw, hu, hd = hw * (1 - kn), hu * (1 - kn), hd * (1 - kn)
    if M["rear_taper"]:   # a slim, tapering rear (swift, cormorant)
        kr = 1 - M["rear_taper"] * smooth(-0.012, -0.05, z)
        hw, hu, hd = hw * kr, hu * kr, hd * kr
    hh = hu if s > 0 else hd
    ex = 2.3
    x = hw * np.sign(c) * abs(c) ** (2 / ex)
    y = cy + hh * np.sign(s) * abs(s) ** (2 / ex)
    if s > 0:
        y -= 0.0012 * s * M["flat_crown"] * kh
    return V(x, y, z)


def surf_normal(z, th):
    e = 1e-4
    a = surf(z + e, th) - surf(z - e, th)
    b = surf(z, th + e) - surf(z, th - e)
    n = nrm(np.cross(b, a))
    hw, hu, hd, cy = station(z)
    if np.dot(n, surf(z, th) - V(0, cy, z)) < 0:
        n = -n
    return n


# ---------------------------------------------------------------- scanned body (--scan or BIRD_SCAN=1)
# The hi3d model of the species, turned into cross-sections by tools/birds/scan_prep.py (blender/birds/scans/<Id>/
# scan.npz: radius R(u, th) and colour COL(u, th) round a centreline, u = 0 at the body end .. 1 at the beak base, in
# units of that length). It replaces the template's superellipse body: surf() and station() return the scanned skin,
# mapped into template space through the inverse of warp() (affine in x, y at a fixed z), so the rig, cards, legs and
# clips keep working unchanged. The rear (where the tail plate starts) blends back to the template's taper, the head is
# shifted and scaled so the template's beak base and eye still sit on it, and the body texture and the contour feathers
# take the scan's colours.
SCAN = None
_SCAN_NPZ = os.path.join(C.ROOT, "blender", "birds", "scans", SPECIES, "scan.npz")
if ("--scan" in FLAGS or os.environ.get("BIRD_SCAN") == "1") and os.path.exists(_SCAN_NPZ):
    SCAN = dict(np.load(_SCAN_NPZ))
SCAN_B = SCAN is not None and os.environ.get("BIRD_SCAN_MODE", "A").upper() == "B"
SCAN_S = SCAN is not None and os.environ.get("BIRD_SCAN_MODE", "A").upper() == "S"
if SCAN_S:   # the scan mesh is the body (head, bill, eyes painted in its texture); its photo goes into a 2048 atlas cell
    ATL = PL.Atlas(4096)
    ATL.max_size = 4096
if SCAN_B:   # the scan is the body: finer rings (the scan's shape and texture), a bigger atlas for its photo texture
    NZ_BODY, NA_BODY = (128, 96) if HERO else (96, 64)
    ATL = PL.Atlas(4096)
SCAN_UH = np.linspace(SCAN["us"][0], SCAN["us"][-1], SCAN["COLH"].shape[0]) if SCAN is not None and "COLH" in SCAN else None
_surf_proc = surf
Z_END, Z_POLE = -0.056, 0.0825
if SCAN is not None and not SCAN_S and os.environ.get("BIRD_SCAN_FIT", "1") == "1":
    # proportions from the scan's mid-sagittal section (units of its body length): bill and tail lengths move part of
    # the way toward the scan (the field-guide tuning in species_art.py stays the anchor; the picture can exaggerate)
    _Ls = warp(V(0, CYB, BEAK_Z0))[2] - warp(V(0, CYB, Z_END))[2]
    _fit = []
    for key, scan_v, unit in (("beak_len", float(SCAN["beak_len"]), 0.027 * M["head"]),
                              ("tail", float(SCAN["tail_len"]), 0.064 * M["body_len"])):
        want = scan_v * _Ls / unit
        new_v = M[key] + 0.6 * (want - M[key])
        new_v = float(np.clip(new_v, M[key] * 0.78, M[key] * 1.28))
        _fit.append(f"{key} {M[key]:.2f}->{new_v:.2f} (scan {want:.2f})")
        M[key] = new_v
    print("SCAN", SPECIES, "fit:", ", ".join(_fit))
LT = BEAK_Z0 - Z_END          # template body length (body end .. beak base), the scan's unit
RHO = {}


def _srgb_to_lin(c):
    c = np.asarray(c, float)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def _scan_rc(u, th):
    """Scan radius (units of its body length), colour at u (0 body end .. 1 beak base), th (bilinear, th periodic)."""
    us, ths, R, COL = SCAN["us"], SCAN["ths"], SCAN["R"], SCAN["COL"]
    nt = len(ths)
    fu = float(np.clip(np.interp(u, us, np.arange(len(us))), 0, len(us) - 1.001))
    i, a = int(fu), fu - int(fu)
    ft = (th % (2 * math.pi)) / (2 * math.pi) * nt
    j, b = int(ft) % nt, ft - int(ft)
    j1 = (j + 1) % nt
    r = (R[i, j] * (1 - b) + R[i, j1] * b) * (1 - a) + (R[i + 1, j] * (1 - b) + R[i + 1, j1] * b) * a
    col = (COL[i, j] * (1 - b) + COL[i, j1] * b) * (1 - a) + (COL[i + 1, j] * (1 - b) + COL[i + 1, j1] * b) * a
    return r, col


def _u(z):
    return (z - Z_END) / LT


def _rho_table():
    """rho(z, th): how much fuller or slimmer the scan is than the template at each spot, after one global girth
    factor (hi3d's skin is the outside of the plumage, ours the skin under the cards). Clamped and smoothed: the scan
    corrects the template's shape (crown, nape, breast, belly, flanks) without ever replacing it."""
    if RHO:
        return RHO
    zs = np.linspace(Z_END, Z_POLE, 120)
    ths = np.linspace(0, 2 * math.pi, 96, endpoint=False)
    ratio = np.ones((len(zs), len(ths)))
    for i, z in enumerate(zs):
        cy = station(z)[3]
        for j, th in enumerate(ths):
            p = _surf_proc(z, th)
            rp = math.hypot(p[0], p[1] - cy) / LT
            rs = _scan_rc(min(max(_u(z), 0.0), 1.0), th)[0]
            ratio[i, j] = rs / max(rp, 1e-6)
    mid = (zs > -0.02) & (zs < 0.03)
    g = float(np.median(ratio[mid]))
    rho = np.clip(ratio / g, *((0.45, 2.2) if SCAN_B else (0.72, 1.38)))
    # fade to the template at the rear (tail plate) and at the front pole (inside the bill base)
    w = np.array([smooth(Z_END, -0.034, z) * (1 - smooth(0.0755, 0.0795, z)) for z in zs]) * float(os.environ.get("BIRD_SCAN_AMT", 1.0))
    rho = 1 + (rho - 1) * w[:, None]
    # smooth: 5 stations along, 5 angles round
    k = np.hanning(7)[1:-1]
    k /= k.sum()
    for _ in range(1 if SCAN_B else 2):
        rho = np.apply_along_axis(lambda r: np.convolve(np.r_[r[-2:], r, r[:2]], k, mode="valid"), 1, rho)
        rho = np.apply_along_axis(lambda r: np.convolve(np.pad(r, 2, mode="edge"), k, mode="valid"), 0, rho)
    RHO.update(zs=zs, ths=ths, rho=rho, g=g)
    print("SCAN", SPECIES, "girth factor %.3f  rho range %.2f..%.2f" % (g, rho.min(), rho.max()))
    return RHO


def _rho(z, th):
    t = _rho_table()
    zs, ths, rho = t["zs"], t["ths"], t["rho"]
    nt = len(ths)
    fz = float(np.clip(np.interp(z, zs, np.arange(len(zs))), 0, len(zs) - 1.001))
    i, a = int(fz), fz - int(fz)
    ft = (th % (2 * math.pi)) / (2 * math.pi) * nt
    j, b = int(ft) % nt, ft - int(ft)
    j1 = (j + 1) % nt
    return (rho[i, j] * (1 - b) + rho[i, j1] * b) * (1 - a) + (rho[i + 1, j] * (1 - b) + rho[i + 1, j1] * b) * a


if SCAN is not None and not SCAN_S:
    def surf(z, th):   # noqa: F811
        p = _surf_proc(z, th)
        cy = station(z)[3]
        k = _rho(z, th)
        return V(p[0] * k, cy + (p[1] - cy) * k, z)

if SCAN is not None:
    def scan_colour(z, th):
        """Linear RGB of the scan at a template-space body spot."""
        c = _scan_rc(float(np.clip(_u(z), SCAN["us"][0], SCAN["us"][-1])), th)[1]
        return _srgb_to_lin(c) if bool(SCAN.get("srgb", True)) else c


def paint_body_scan(w, h):
    """Variant B: the body cell is the scan's own photographic texture (COLH, u along x th), resampled onto the body
    rings' uv layout; bare skin (a rook's face) and the far end stay the species' palette."""
    zs = body_zs()
    rows = np.interp(np.arange(h) / (h - 1) * NZ_BODY, range(NZ_BODY + 1), zs)
    ths = np.arange(w) / (w - 1) * 2 * math.pi
    col = SCAN["COLH"].astype(float) / 255.0
    nu, nt = col.shape[:2]
    uu = np.clip(np.interp(_u(rows), SCAN_UH, np.arange(nu)), 0, nu - 1.001)
    tt = (ths % (2 * math.pi)) / (2 * math.pi) * nt
    i0, a = uu.astype(int), (uu - uu.astype(int))[:, None, None]
    j0, b = tt.astype(int) % nt, (tt - tt.astype(int))[None, :, None]
    j1 = (j0 + 1) % nt
    c = (col[i0][:, j0] * (1 - b) + col[i0][:, j1] * b) * (1 - a) + (col[i0 + 1][:, j0] * (1 - b) + col[i0 + 1][:, j1] * b) * a
    c = _srgb_to_lin(c) if bool(SCAN.get("srgb", True)) else c
    # palette (and bare) at a low resolution, upsampled: the rear fade and the bare patches
    lw, lh = 96, 96
    pal = np.zeros((lh, lw, 3))
    bare = np.zeros((lh, lw))
    save = rng.getstate()
    for yi in range(lh):
        z = float(np.interp(yi / (lh - 1) * NZ_BODY, range(NZ_BODY + 1), zs))
        for xi in range(lw):
            st = PLUM["styles"][style_for(z, 2 * math.pi * xi / (lw - 1), jitter=0.0)]
            pal[yi, xi] = PL.L(st.get("skin", st["c"]))
            bare[yi, xi] = 1.0 if st.get("bare") else 0.0
    rng.setstate(save)
    ys, xs = (np.arange(h) * lh // h), (np.arange(w) * lw // w)
    palh, bareh = pal[ys][:, xs], bare[ys][:, xs]
    keep = (1 - bareh) * np.array([smooth(Z_END, -0.040, z) for z in rows])[:, None]
    c = c * keep[..., None] + palh * (1 - keep[..., None])
    nz = C.tile_noise(max(w, h), 91, 1.2)[:h, :w]
    lum = 0.2126 * c[..., 0] + 0.7152 * c[..., 1] + 0.0722 * c[..., 2]
    def box(a, r):
        for ax in (0, 1):
            cs = np.cumsum(np.pad(a, [(r + 1, r) if k == ax else (0, 0) for k in (0, 1)], mode="wrap" if ax == 1 else "edge"), axis=ax)
            a = (np.take(cs, range(2 * r + 1, cs.shape[ax]), axis=ax) - np.take(cs, range(0, cs.shape[ax] - 2 * r - 1), axis=ax)) / (2 * r + 1)
        return a
    hgt = 4.0 * (lum - box(lum, 4)) + 0.1 * nz
    return np.clip(c, 0, 1), np.ones((h, w)), hgt, np.full((h, w), 0.6), np.zeros((h, w))


# ---------------------------------------------------------------- scan rig (BIRD_SCAN_MODE=S)
# warp() itself is replaced: the template's body axis is carried onto the scan's curved centreline (u = template z
# along the body), and each cross-section is scaled direction by direction so the template's skin lands exactly on the
# scan's skin (points outside the skin are moved, not scaled: wings, legs and the tail keep their template sizes).
# Bones, wing and tail cards, legs and clips then follow the scan's real body; the scan mesh itself is the body.
if SCAN_S:
    _warp_tpl = warp
    _cl = {k: SCAN[k] for k in ("cl_u", "cl_f", "cl_up", "cl_tf", "cl_tu")}
    _APU = float(SCAN["arc_per_u"])
    _RT = {}

    def _rt_table():
        if _RT:
            return _RT
        zs = np.linspace(Z_END, Z_POLE, 140)
        thg = np.linspace(0, 2 * math.pi, 96, endpoint=False)
        tab = np.zeros((len(zs), len(thg)))
        for i, z in enumerate(zs):
            cy = station(z)[3]
            pr = np.linspace(0, 2 * math.pi, 241)
            pts = np.array([_surf_proc(z, t) for t in pr])
            ang = np.arctan2(pts[:, 1] - cy, pts[:, 0]) % (2 * math.pi)
            rad = np.hypot(pts[:, 0], pts[:, 1] - cy)
            o = np.argsort(ang)
            ang, rad = ang[o], rad[o]
            tab[i] = np.interp(thg, np.r_[ang - 2 * math.pi, ang, ang + 2 * math.pi], np.r_[rad, rad, rad])
        _RT.update(zs=zs, thg=thg, tab=np.maximum(tab, 1e-5))
        return _RT

    def _bil(tab, xs, x, th):
        nt = tab.shape[1]
        fx = float(np.clip(np.interp(x, xs, np.arange(len(xs))), 0, len(xs) - 1.001))
        i, a = int(fx), fx - int(fx)
        ft = (th % (2 * math.pi)) / (2 * math.pi) * nt
        j, b = int(ft) % nt, ft - int(ft)
        j1 = (j + 1) % nt
        return (tab[i, j] * (1 - b) + tab[i, j1] * b) * (1 - a) + (tab[i + 1, j] * (1 - b) + tab[i + 1, j1] * b) * a

    def _centre(u):
        """Species-space centre, tangent and normal of the scan's centreline at u (extrapolated straight past its ends)."""
        cu = _cl["cl_u"]
        uc = min(max(u, cu[0]), cu[-1])
        f = float(np.interp(uc, cu, _cl["cl_f"]))
        up = float(np.interp(uc, cu, _cl["cl_up"]))
        tf = float(np.interp(uc, cu, _cl["cl_tf"]))
        tu = float(np.interp(uc, cu, _cl["cl_tu"]))
        n = math.hypot(tf, tu) or 1.0
        tf, tu = tf / n, tu / n
        ext = (u - uc) * _APU
        f, up = f + tf * ext, up + tu * ext
        return V(0, CYB + up * LT, Z_END + f * LT), V(0, tu, tf), V(0, tf, -tu)

    def warp(p):   # noqa: F811
        p = np.asarray(p, float)
        x, y, z = p
        u = (z - Z_END) / LT
        C0, T0, N0 = _centre(u)
        zc = min(max(z, Z_END), Z_POLE)
        cy = station(zc)[3]
        dx, dy = x, y - cy
        r = math.hypot(dx, dy)
        th = math.atan2(dy, dx) % (2 * math.pi)
        rt = _bil(_rt_table()["tab"], _RT["zs"], zc, th)
        rs = _scan_rc(min(max(u, SCAN["us"][0]), SCAN["us"][-1]), th)[0] * LT
        # the ratio fades out behind the body end and past the bill base (tail and bill keep template sizes)
        k = smooth(-0.02, 0.06, u) * (1 - smooth(1.0, 1.05, u))
        rs = rt + (rs - rt) * k
        r2 = r * rs / rt if r <= rt else rs + (r - rt)
        e = r2 / r if r > 1e-9 else 0.0
        out = C0 + V(1, 0, 0) * dx * e + N0 * dy * e
        out[1] += LEGLIFT
        return out

    # proportions taken whole from the scan: bill and tail lengths (template units -> the scan's body length)
    M["beak_len"] = float(np.clip(float(SCAN["beak_len"]) * LT / (0.027 * _APU), 0.4, 3.0))
    M["tail"] = float(np.clip(float(SCAN["tail_len"]) * LT / 0.064, 0.3, 3.5))
    # broader flight feathers: neighbours overlap so the spread wing reads as one surface (no comb between tips)
    M["prim_width"] *= float(os.environ.get("BIRD_SCAN_PW", 1.3))
    M["sec_width"] *= float(os.environ.get("BIRD_SCAN_SW", 1.35))
    print("SCAN", SPECIES, "rig from scan: beak_len %.2f tail %.2f" % (M["beak_len"], M["tail"]))
    _BODY = dict(np.load(os.path.join(C.ROOT, "blender", "birds", "scan_raw", SPECIES, "body.npz")))

    def build_scan_body(sb, lod=0):
        """The scan mesh as the body: species-space verts (same frame as warp), weights by where along the template
        body each vertex lies (blend_w), the lower mandible on the jaw, uvs into the atlas' scan cell (Bare: opaque)."""
        L_ = min(lod, 3)
        Vn, F, UV = _BODY[f"v{L_}"], _BODY[f"f{L_}"], _BODY[f"uv{L_}"]
        PV, PF, PUV = None, None, None
        if SCAN_OVR.get("back_patch"):
            Vn, F, UV, PV, PF, PUV = back_patch(Vn, F, UV, L_, SCAN_OVR["back_patch"])
        cu = _cl["cl_u"]
        P = np.stack([Vn[:, 2] * LT, CYB + Vn[:, 1] * LT + LEGLIFT, Z_END + Vn[:, 0] * LT], 1)
        # u of each vertex: nearest centreline point (in the sagittal plane)
        cf, cup = Z_END + _cl["cl_f"] * LT, CYB + _cl["cl_up"] * LT + LEGLIFT
        d2 = (P[:, None, 2] - cf[None]) ** 2 + (P[:, None, 1] - cup[None]) ** 2
        k = np.argmin(d2, 1)
        uu = cu[k]
        # past the centreline's front end (the bill): extrapolate u along it
        front = k == len(cu) - 1
        if front.any():
            tf, tu = _cl["cl_tf"][-1], _cl["cl_tu"][-1]
            ext = (P[front, 2] - cf[-1]) * tf + (P[front, 1] - cup[-1]) * tu
            uu[front] = cu[-1] + ext / (LT * _APU)
        below = (P[:, 1] - cup[k]) * _cl["cl_tf"][k] - (P[:, 2] - cf[k]) * _cl["cl_tu"][k] < 0
        sb.new_part("scanbody")
        ids = []
        for i in range(len(P)):
            zt = Z_END + uu[i] * LT
            w = blend_w(min(zt, Z_POLE))
            if uu[i] > 1.02 and below[i]:   # the lower mandible opens with the jaw
                w = {"jaw": 1.0}
            ids.append(sb.v(P[i], w))
        zt_v = Z_END + uu * LT
        for t, uvs in zip(F, UV):
            sb.zt = float(zt_v[list(t)].mean())   # (the hero's Skull slot: the head round the camera)
            sb.f(tuple(ids[j] for j in t), [ATL.uv_rect("scan", float(a), float(b)) for a, b in uvs], BARE)
        sb.zt = None
        if PV is not None:
            sb.new_part("scanback")
            Pp = np.stack([PV[:, 2] * LT, CYB + PV[:, 1] * LT + LEGLIFT, Z_END + PV[:, 0] * LT], 1)
            pu = _vert_u(PV)[0]
            pid = [sb.v(Pp[i], blend_w(min(Z_END + pu[i] * LT, Z_POLE))) for i in range(len(Pp))]
            for t, uvs in zip(PF, PUV):
                sb.f(tuple(pid[j] for j in t), [ATL.uv_rect("scanback", float(a), float(b)) for a, b in uvs], BARE)
        return len(F) + (len(PF) if PF is not None else 0)

    def _vert_u(Vn):
        """u along the scan's centreline, the up offset and theta (degrees, 90 = straight up, 0 = +s side) of scan-unit
        points (f, up, s), like scan_prep's sampling rays."""
        cf, cup, cu = _cl["cl_f"], _cl["cl_up"], _cl["cl_u"]
        k = np.argmin((Vn[:, None, 0] - cf[None]) ** 2 + (Vn[:, None, 1] - cup[None]) ** 2, 1)
        tf, tu = _cl["cl_tf"][k], _cl["cl_tu"][k]
        n = np.hypot(tf, tu) + 1e-9
        up = ((Vn[:, 0] - cf[k]) * -tu + (Vn[:, 1] - cup[k]) * tf) / n
        return cu[k], up, np.degrees(np.arctan2(up, Vn[:, 2])) % 360, k

    def _region_w(u, th, cfg, grow=0.0):
        u0, u1 = cfg.get("u", (0.2, 0.66))
        a0, a1 = cfg.get("deg", (22, 158))
        e, ea = cfg.get("soft", 0.06), cfg.get("soft_deg", 12)
        u0, u1, a0, a1 = u0 - grow * e, u1 + grow * e, a0 - grow * ea, a1 + grow * ea
        return (np.clip((u - u0) / e, 0, 1) * np.clip((u1 - u) / e, 0, 1) *
                np.clip((th - a0) / ea, 0, 1) * np.clip((a1 - th) / ea, 0, 1))

    def back_patch(Vn, F, UV, L_, cfg):
        """The back over the wing roots made anew (overrides.json "back_patch"): scan_prep cuts the raised wings off
        the scan and leaves the roots ragged (shelves, open holes, the old wings' undersides: a gull's pale block, a
        buzzard's hollow back). A smooth sheet spanned from the clean skin round the region (_back_r) covers it: scan
        faces wholly under it are dropped, the rest of the region's scan skin is pressed in under it, and the sheet's
        edge sinks under the scan skin so the two meet without a step. Its own cell (paint_scan_back) colours it."""
        from mathutils.bvhtree import BVHTree
        u, up, th, k = _vert_u(Vn)
        wv = _region_w(u, th, cfg)
        cf, cup, cu = _cl["cl_f"], _cl["cl_up"], _cl["cl_u"]
        lift, sink, gap = cfg.get("lift", 0.006), cfg.get("sink", 0.02), cfg.get("gap", 0.02)
        # the sheet: a (u, theta) grid over the grown region, then smoothed in 3D (the centreline's frames wobble
        # by +-15 degrees from station to station: rings laid in them fold)
        nU, nT = {0: (22, 20), 1: (14, 12), 2: (8, 7), 3: (8, 7)}[L_]
        (gu0, gu1), (gt0, gt1) = _back_grid(cfg)
        gu = np.linspace(gu0, gu1, nU)
        gt = np.linspace(gt0, gt1, nT)
        o = np.argsort(cu)
        PV, GW = [], []
        for uu_ in gu:
            f0 = float(np.interp(uu_, cu[o], cf[o]))
            u0_ = float(np.interp(uu_, cu[o], cup[o]))
            tf = float(np.interp(uu_, cu[o], _cl["cl_tf"][o]))
            tu = float(np.interp(uu_, cu[o], _cl["cl_tu"][o]))
            n = math.hypot(tf, tu) or 1.0
            nf, nu = -tu / n, tf / n
            for t in gt:
                w = float(_region_w(np.array([uu_]), np.array([t]), cfg)[0])
                rr = _back_r(uu_, t)
                rr *= 1 + lift * w - sink * (1 - w)
                st, ct = math.sin(math.radians(t)), math.cos(math.radians(t))
                PV.append((f0 + nf * rr * st, u0_ + nu * rr * st, rr * ct))
                GW.append(w)
        PV, GW = np.array(PV).reshape(nU, nT, 3), np.array(GW).reshape(nU, nT)
        lam = 0.5 * np.clip(GW * 2, 0, 1)[..., None]
        for _ in range(cfg.get("relax", 40)):
            avg = PV.copy()
            avg[1:-1, 1:-1] = 0.25 * (PV[:-2, 1:-1] + PV[2:, 1:-1] + PV[1:-1, :-2] + PV[1:-1, 2:])
            PV = PV + lam * (avg - PV)
        PV = PV.reshape(-1, 3)
        PF = []
        for i in range(nU - 1):
            for j in range(nT - 1):
                a_, b_, c_, d_ = i * nT + j, (i + 1) * nT + j, (i + 1) * nT + j + 1, i * nT + j + 1
                PF += [(a_, b_, c_), (a_, c_, d_)]
        PF = np.array(PF)
        # outward: a middle face's normal against its centre's radial direction
        p0, p1, p2 = PV[PF[len(PF) // 2]]
        nrm = np.cross(p1 - p0, p2 - p0)
        cc = (p0 + p1 + p2) / 3
        kc = _vert_u(cc[None])[3][0]
        if float(nrm @ np.array([cc[0] - float(cf[kc]), cc[1] - float(cup[kc]), cc[2]])) < 0:
            PF = PF[:, ::-1]
        # the region's scan skin pressed in under the sheet (nearest point on it, along its normal)
        bvh = BVHTree.FromPolygons([tuple(p) for p in PV], [tuple(int(x) for x in t) for t in PF])
        Vn = Vn.copy()
        npress = 0
        wp = _region_w(u, th, cfg, grow=cfg.get("press_grow", 0.35))   # up to under the sheet's sunk edge
        for i in np.nonzero(wp > 0)[0]:
            loc, nor, fi, dist = bvh.find_nearest(tuple(Vn[i]))
            if loc is None:
                continue
            q, nn = np.array(loc), np.array(nor)
            gabs = gap * float(np.hypot(up[i], Vn[i, 2]))
            if float((Vn[i] - q) @ nn) > -gabs:
                Vn[i] = Vn[i] + min(1.0, 3.0 * float(wp[i])) * ((q - nn * gabs) - Vn[i])
                npress += 1
        keep = ~(wv[F].min(1) > 0.97)
        F2, UV2 = F[keep], UV[keep]
        # uvs: the sheet's own cell (paint_scan_back), theta across, u up
        gT, gU = np.meshgrid((gt - gt0) / (gt1 - gt0), (gu - gu0) / (gu1 - gu0))
        puv = np.stack([gT.reshape(-1), gU.reshape(-1)], 1) * 0.98 + 0.01
        PUV = puv[PF]
        if L_ == 0:
            print("SCAN", SPECIES, "back patch: %d scan faces dropped, %d pressed in, sheet %d tris" %
                  (int((~keep).sum()), npress, len(PF)))
        return Vn, F2, UV2, PV, PF, PUV

    _BR = {}

    def _back_r(u, th_deg):
        """The scan's cleaned radius, smoothed (gaussian over a few rays round and along): the sheet's surface."""
        if not _BR:
            R = SCAN["R"].astype(float)
            sig = SCAN_OVR["back_patch"].get("smooth", 3.0)
            k = np.arange(-int(3 * sig), int(3 * sig) + 1)
            g = np.exp(-0.5 * (k / sig) ** 2)
            g /= g.sum()
            Rt = sum(gi * np.roll(R, ki, 1) for gi, ki in zip(g, k))              # round (periodic)
            Rp = np.pad(Rt, ((len(k) // 2, len(k) // 2), (0, 0)), mode="edge")
            Ru = sum(gi * Rp[i:i + len(R)] for i, gi in enumerate(g))             # along
            # inside the region: a membrane spanned from the clean skin round it (Laplace fill over u x theta), so
            # no lump, step or refit seam of the old wing roots survives under the sheet
            cfg = SCAN_OVR["back_patch"]
            UU, TT = np.meshgrid(SCAN["us"], np.degrees(SCAN["ths"]), indexing="ij")
            M = _region_w(UU.reshape(-1), TT.reshape(-1), cfg, grow=0.5).reshape(UU.shape) > 0
            Rm = Ru.copy()
            for _ in range(1500):
                nb = 0.25 * (np.roll(Rm, 1, 1) + np.roll(Rm, -1, 1) + np.vstack([Rm[:1], Rm[:-1]]) + np.vstack([Rm[1:], Rm[-1:]]))
                Rm[M] = nb[M]
            _BR["R"] = Rm
        us, nt = SCAN["us"], SCAN["R"].shape[1]
        R = _BR["R"]
        fu = float(np.clip(np.interp(u, us, np.arange(len(us))), 0, len(us) - 1.001))
        i, a = int(fu), fu - int(fu)
        ft = (math.radians(th_deg) % (2 * math.pi)) / (2 * math.pi) * nt
        j, b = int(ft) % nt, ft - int(ft)
        j1 = (j + 1) % nt
        return (R[i, j] * (1 - b) + R[i, j1] * b) * (1 - a) + (R[i + 1, j] * (1 - b) + R[i + 1, j1] * b) * a

    def _back_grid(cfg):
        g0, g1 = cfg.get("u", (0.2, 0.66))
        a0, a1 = cfg.get("deg", (22, 158))
        e, ea = cfg.get("soft", 0.06), cfg.get("soft_deg", 12)
        return (g0 - 0.5 * e, g1 + 0.5 * e), (a0 - 0.5 * ea, a1 + 0.5 * ea)

    def paint_scan_back(w, h):
        """The back sheet's cell: the scan's colour on its (u, theta) rays (scan.npz COLH), with the mantle colour
        (overrides "mantle") over the region where the rays hit the old wing roots, and a soft feather texture."""
        cfg = SCAN_OVR["back_patch"]
        (gu0, gu1), (gt0, gt1) = _back_grid(cfg)
        col = _srgb_to_lin(SCAN["COLH"].astype(float) / 255.0)
        nu, nt = col.shape[:2]
        uh = np.linspace(SCAN["us"][0], SCAN["us"][-1], nu)
        yy, xx = np.mgrid[0:h, 0:w] + 0.5
        U = gu0 + (yy / h - 0.01) / 0.98 * (gu1 - gu0)
        T = gt0 + (xx / w - 0.01) / 0.98 * (gt1 - gt0)
        fi = np.clip(np.interp(U, uh, np.arange(nu)), 0, nu - 1.001)
        ft = (np.radians(T) % (2 * math.pi)) / (2 * math.pi) * nt
        i0, a = fi.astype(int), (fi - fi.astype(int))[..., None]
        j0, b = ft.astype(int) % nt, (ft - ft.astype(int))[..., None]
        j1 = (j0 + 1) % nt
        c = (col[i0, j0] * (1 - b) + col[i0, j1] * b) * (1 - a) + (col[i0 + 1, j0] * (1 - b) + col[i0 + 1, j1] * b) * a
        m = SCAN_OVR.get("mantle")
        if m:
            wv = _region_w(U.reshape(-1), T.reshape(-1), cfg).reshape(h, w)
            lum = 0.2126 * c[..., 0] + 0.7152 * c[..., 1] + 0.0722 * c[..., 2]
            core = wv > 0.6
            tgt = _srgb_to_lin(np.array(m["colour"], float)) if m.get("colour") else np.median(c[core], 0)
            lm = float(np.median(lum[core])) + 1e-4
            new = tgt[None, None] * (1 + m.get("detail", 0.35) * (lum / lm - 1))[..., None]
            c = c + (m.get("blend", 0.9) * wv)[..., None] * (new - c)
        nz = C.tile_noise(max(w, h), 57, 3.0)[:h, :w]
        c = c * (1 + 0.06 * nz)[..., None]
        lum = 0.2126 * c[..., 0] + 0.7152 * c[..., 1] + 0.0722 * c[..., 2]
        return np.clip(c, 0, 1), np.ones((h, w)), 2.0 * lum, np.full((h, w), 0.55), np.zeros((h, w))

    def paint_scan_cell(w, h):
        im = bpy.data.images.load(os.path.join(C.ROOT, "blender", "birds", "scan_raw", SPECIES, "body_tex.png"))
        if im.size[0] != w or im.size[1] != h:
            im.scale(w, h)
        px = np.zeros(w * h * 4, np.float32)
        im.pixels.foreach_get(px)
        c = px.reshape(h, w, 4)[..., :3].astype(float)
        c = _srgb_to_lin(c)
        if SCAN_OVR.get("mantle"):
            c = repaint_mantle(c, w, h, SCAN_OVR["mantle"])
        lum = 0.2126 * c[..., 0] + 0.7152 * c[..., 1] + 0.0722 * c[..., 2]
        return np.clip(c, 0, 1), np.ones((h, w)), 2.0 * lum, np.full((h, w), 0.55), np.zeros((h, w))

    def repaint_mantle(c, w, h, cfg):
        """The back and the upper flanks over the wing roots (overrides.json "mantle"): where scan_prep cut the raised
        wings off, hi3d's texture there is the wings' own undersides and roots (a pale block between the roots on a
        gull, a grey streak above the folded wing). For a bird whose upperparts are one even colour, those texels go
        to the mantle's median colour, keeping cfg["detail"] of their own light and dark (feather texture)."""
        Vn, F, UV = _BODY["v0"], _BODY["f0"], _BODY["uv0"]
        cf, cup, cu = _cl["cl_f"], _cl["cl_up"], _cl["cl_u"]
        d2 = (Vn[:, None, 0] - cf[None]) ** 2 + (Vn[:, None, 1] - cup[None]) ** 2
        k = np.argmin(d2, 1)
        u = cu[k]
        tf, tu = _cl["cl_tf"][k], _cl["cl_tu"][k]
        n = np.hypot(tf, tu) + 1e-9
        up = ((Vn[:, 0] - cf[k]) * -tu + (Vn[:, 1] - cup[k]) * tf) / n
        th = np.degrees(np.arctan2(up, Vn[:, 2])) % 360
        u0, u1 = cfg.get("u", (0.2, 0.66))
        a0, a1 = cfg.get("deg", (22, 158))
        e = cfg.get("soft", 0.06)
        wv = (np.clip((u - u0) / e, 0, 1) * np.clip((u1 - u) / e, 0, 1) *
              np.clip((th - a0) / 12, 0, 1) * np.clip((a1 - th) / 12, 0, 1))
        m = np.zeros((h, w))
        for fi in np.nonzero(wv[F].max(1) > 0)[0]:
            t = UV[fi] * [w, h]
            x0, y0 = np.floor(t.min(0)).astype(int)
            x1, y1 = np.ceil(t.max(0)).astype(int)
            x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, w - 1), min(y1, h - 1)
            if x1 < x0 or y1 < y0:
                continue
            yy, xx = np.mgrid[y0:y1 + 1, x0:x1 + 1] + 0.5
            (ax, ay), (bx, by), (qx, qy) = t
            den = (by - qy) * (ax - qx) + (qx - bx) * (ay - qy)
            if abs(den) < 1e-12:
                continue
            l1 = ((by - qy) * (xx - qx) + (qx - bx) * (yy - qy)) / den
            l2 = ((qy - ay) * (xx - qx) + (ax - qx) * (yy - qy)) / den
            l3 = 1 - l1 - l2
            ins = (l1 >= -0.02) & (l2 >= -0.02) & (l3 >= -0.02)
            val = l1 * wv[F[fi, 0]] + l2 * wv[F[fi, 1]] + l3 * wv[F[fi, 2]]
            sub = m[y0:y1 + 1, x0:x1 + 1]
            sub[ins] = np.maximum(sub[ins], np.clip(val[ins], 0, 1))
        for _ in range(4):   # into the islands' padding, so mip levels show no old edge
            g = m.copy()
            for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                g = np.maximum(g, np.roll(m, (dy, dx), (0, 1)))
            m = g
        core = m > 0.6
        if core.sum() < 50:
            return c
        lum = 0.2126 * c[..., 0] + 0.7152 * c[..., 1] + 0.0722 * c[..., 2]
        tgt = np.array(cfg["colour"], float) if cfg.get("colour") else np.median(c[core], 0)
        if cfg.get("colour"):
            tgt = _srgb_to_lin(tgt)
        lm = float(np.median(lum[core])) + 1e-4
        det = cfg.get("detail", 0.35)
        new = tgt[None, None] * (1 + det * (lum / lm - 1))[..., None]
        k = cfg.get("blend", 0.9) * m[..., None]
        print("SCAN", SPECIES, "mantle repainted: %d texels, colour" % int(core.sum()), np.round(tgt, 3))
        return c + k * (new - c)


# ---------------------------------------------------------------- wing photo atlas (scan rig)
# tools/birds/scan_prep.py renders the scan's raised wing square-on from above and below (wing.npz: images over span
# xi and chord eta, with the leading and trailing edge per span column). Every wing card of the left wing gets its own
# atlas cell, painted from the place it covers in the spread wing: template planform -> (xi, chord fraction between
# the template's own edges) -> the same spot between the photographed wing's edges. Spread, the cards show the photo;
# folded they stack as before. The right wing is the mirror (same cells).
_OVR_PATH = os.path.join(C.ROOT, "blender", "birds", "scans", "overrides.json")
SCAN_OVR = json.load(open(_OVR_PATH)).get(SPECIES, {}) if os.path.exists(_OVR_PATH) else {}
WPH = {}
WCARD, WCOUNT, WPT = {}, {}, {}
if SCAN_S and os.path.exists(os.path.join(C.ROOT, "blender", "birds", "scan_raw", SPECIES, "wing.npz")) and os.environ.get("BIRD_WING_PHOTO", "1") == "1":
    WPH = dict(np.load(os.path.join(C.ROOT, "blender", "birds", "scan_raw", SPECIES, "wing.npz")))
    for _side in ("dorsal", "ventral"):   # fill outside the silhouette with the nearest wing colour
        _img = WPH[_side].astype(float) / 255.0
        _m = WPH[_side + "_mask"].copy()
        for _ in range(40):
            if _m.all():
                break
            acc = np.zeros_like(_img)
            cnt = np.zeros(_m.shape)
            for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                m2 = np.roll(_m, (dy, dx), (0, 1))
                acc += np.roll(_img, (dy, dx), (0, 1)) * m2[..., None]
                cnt += m2
            g = ~_m & (cnt > 0)
            _img[g] = acc[g] / cnt[g][:, None]
            _m |= g
        WPH[_side + "_f"] = _srgb_to_lin(_img)
    # colour-match the wing photo to the body beside the wing root (the scan's wings come out paler and greyer than
    # its body): per channel mean and spread of the wing's own pixels -> those of the back (dorsal) / the flank and
    # belly (ventral), 85 % of the way
    if "COLH" in SCAN:
        _body = _srgb_to_lin(SCAN["COLH"].astype(float) / 255.0)
        _uh = np.linspace(SCAN["us"][0], SCAN["us"][-1], _body.shape[0])
        _th = np.linspace(0, 2 * math.pi, _body.shape[1], endpoint=False)
        _rows = (_uh > 0.40) & (_uh < 0.80)
        for _side, (a0, a1) in (("dorsal", (math.radians(55), math.radians(125))), ("ventral", (math.radians(215), math.radians(325)))):
            ref = _body[_rows][:, (_th > a0) & (_th < a1)].reshape(-1, 3)
            m = WPH[_side + "_mask"]
            img = WPH[_side + "_f"]
            src = img[m]
            if len(src) < 100 or len(ref) < 100:
                continue
            ms, ss = src.mean(0), src.std(0) + 1e-4
            mr, sr = ref.mean(0), ref.std(0) + 1e-4
            k = float(os.environ.get("BIRD_WING_MATCH", SCAN_OVR.get("wing_match", {}).get(_side, 0.85)))
            WPH[_side + "_f"] = np.clip(img + k * (((img - ms) / ss * sr + mr) - img), 0, 1)
            print("SCAN", SPECIES, "wing photo", _side, "matched: mean", np.round(ms, 3), "->", np.round(mr, 3))
WING_BONES = ("p", "s", "humerus.L", "forearm.L", "hand.L")
# "photo": every wing card from the scan's photo; "art" (default): flight feathers keep their painted field-guide
# pattern (the photo mapping smears tip patterns: gull mirrors, magpie windows, finch bars), coverts from the photo
WING_PAINT = os.environ.get("BIRD_WING_PAINT", SCAN_OVR.get("wing_paint", "art"))


def fit_wing_outline(W):
    """Flight feather lengths from the photographed wing's outline: each primary and secondary runs from its root
    to the scan's trailing edge (the chord there, scaled by span), so the spread wing has the species' real shape
    (a gull's long pointed hand, a buzzard's broad fingered wing) and the photo lands on the right feathers."""
    sh = W["SHOULDER"]
    tips = [p_root(i) + p_dir(i) * W["P_LEN"][i] for i in range(P_N)]
    reach = max(float(t[0]) for t in tips) - float(sh[0])
    if reach <= 0:
        return
    arm = [sh, W["ELBOW"], W["WRIST"], W["HANDTIP"]]
    ax = np.array([(float(a[0]) - float(sh[0])) / reach for a in arm])
    ae = np.array([float(sh[2]) - float(a[2]) for a in arm])
    nx = len(WPH["lead"])
    xs = np.linspace(0, 1, nx)
    chord = np.maximum(WPH["trail"] - WPH["lead"], 0.0) * reach   # scan chord per span fraction, template units
    chord[xs < 0.13] = chord[np.searchsorted(xs, 0.13)]

    def target(xi):   # template trailing edge (eta, + toward the tail) at span fraction xi
        return float(np.interp(xi, ax, ae)) + float(np.interp(xi, xs, chord))

    def fit(root, d, L0, last):
        best = None
        for t in np.linspace(0.35 * L0, 2.2 * L0, 160):
            q = root + d * t
            xi = (float(q[0]) - float(sh[0])) / reach
            if xi > 1.0:
                best = t
                break
            if float(sh[2]) - float(q[2]) >= target(xi):
                best = t
                break
        if best is None:
            best = L0
        return float(np.clip(best, 0.7 * L0, (1.6 if last is not None and last != "s" else 1.35) * L0))
    P0, S0 = list(W["P_LEN"]), list(W["S_LEN"])
    W["P_LEN"] = [fit(p_root(i), p_dir(i), P0[i], i == P_N - 1) for i in range(P_N)]
    W["S_LEN"] = [fit(s_root(i), s_dir(i), S0[i], "s") if i < S_N else S0[i] for i in range(S_TOTAL)]
    if not WPT.get("_said"):
        print("SCAN", SPECIES, "wing outline: P", " ".join(f"{a / b:.2f}" for a, b in zip(W["P_LEN"], P0)),
              "| S", " ".join(f"{a / b:.2f}" for a, b in zip(W["S_LEN"][:S_N], S0[:S_N])))


def wing_photo_key(key, weights, root, d, side, Lc, Wc, flip):
    bone = next(iter(weights)) if weights else ""
    if not bone or not (bone.startswith(WING_BONES)) or not bone.endswith(".L"):
        return key
    kind = key.split(":")[0]
    if WING_PAINT == "art_all" or (WING_PAINT == "art" and kind in ("primary", "secondary", "tertial")):
        return key
    n = WCOUNT.get((kind, bone), 0)
    WCOUNT[(kind, bone)] = n + 1
    nk = f"{kind}:wph|{bone}|{n}:0"
    if ATL.cells and nk not in ATL.cells:   # a later LOD's extra card: the original painted cell
        return key
    if not ATL.cells:
        w, h = PL.CELL[kind if kind in PL.CELL else "contour"]
        st = key.split(":")[1]
        ATL.request(nk, kind, st, w, h, zlib.crc32(nk.encode()) % 100000, SHAPE.get(kind, {}))
        WCARD[nk] = (np.array(root, float), np.array(d, float), np.array(side, float), Lc, Wc, flip, kind == "underwing")
    return nk


def _wing_template_planform():
    if WPT:
        return WPT
    pts = []
    for root, d, side, Lc, Wc, flip, under in WCARD.values():
        for t in (0.0, 0.5, 1.0):
            for sg in (-1.0, 0.0, 1.0):
                pts.append(root + d * Lc * t + side * (-sg) * Wc * 0.5)
    pts = np.array(pts)
    sh = WING["SHOULDER"]
    span = max(float(pts[:, 0].max() - sh[0]), 1e-6)
    xi = (pts[:, 0] - sh[0]) / span
    eta = (sh[2] - pts[:, 2]) / span
    nb = 48
    lead, trail = np.full(nb, np.nan), np.full(nb, np.nan)
    b = np.clip((xi * nb).astype(int), 0, nb - 1)
    for i in range(nb):
        e = eta[b == i]
        if len(e):
            lead[i], trail[i] = e.min(), e.max()
    g = ~np.isnan(lead)
    xb = (np.arange(nb) + 0.5) / nb
    WPT.update(sh=sh, span=span, xb=xb, lead=np.interp(xb, xb[g], lead[g]), trail=np.interp(xb, xb[g], trail[g]))
    return WPT


def wing_photo_cell(key, w, h, c, a):
    root, d, side, Lc, Wc, flip, under = WCARD[key]
    T_ = _wing_template_planform()
    ss = (np.arange(w) + 0.5) / w * 2 - 1
    tt = (np.arange(h) + 0.5) / h
    sg = -ss if flip else ss
    P = root[None, None] + d[None, None] * Lc * tt[:, None, None] + side[None, None] * (-sg)[None, :, None] * Wc * 0.5
    xi = np.clip((P[..., 0] - T_["sh"][0]) / T_["span"], 0, 1)
    eta = (T_["sh"][2] - P[..., 2]) / T_["span"]
    lt, tr = np.interp(xi, T_["xb"], T_["lead"]), np.interp(xi, T_["xb"], T_["trail"])
    fr = np.clip((eta - lt) / np.maximum(tr - lt, 1e-6), 0, 1)
    img = WPH["ventral_f" if under else "dorsal_f"]
    ny, nx = img.shape[:2]
    xi = np.maximum(xi, 0.13)   # the photo's root columns are body scraps: the inner wing takes the wing's own base
    xs = np.linspace(0, 1, nx)
    ls, ts = np.interp(xi, xs, WPH["lead"]), np.interp(xi, xs, WPH["trail"])
    es = ls + fr * (ts - ls)
    px = np.clip((xi * (nx - 1)).astype(int), 0, nx - 1)
    py = np.clip(((es - WPH["e0"]) / (WPH["e1"] - WPH["e0"]) * (ny - 1)).astype(int), 0, ny - 1)
    photo = img[py, px]
    # calm: a card's photo pulled toward its own median (coverts most: a folded stack of busy cells reads as shards)
    kind = key.split(":")[0]
    if (a > 0.5).any():
        med = np.median(photo[a > 0.5], 0)
        keep = 0.7 if kind in ("primary", "secondary", "tertial") else 0.35
        photo = med + (photo - med) * keep
    # keep the painted feather's own light detail (rachis, vane edges) over the photo's colour
    lum = 0.2126 * c[..., 0] + 0.7152 * c[..., 1] + 0.0722 * c[..., 2]
    ref = float(np.median(lum[a > 0.5])) if (a > 0.5).any() else float(lum.mean())
    if kind in ("primary", "secondary", "tertial"):
        k = np.clip(lum / max(ref, 1e-4), 0.6, 1.5) ** 0.5
    else:
        # coverts: the painted edge's light only faintly (spread, each row's pale scalloped tip read as a row of blocks)
        k = np.clip(lum / max(ref, 1e-4), 0.75, 1.2) ** 0.2
    return np.clip(photo * k[..., None], 0, 1)


def render_raw_scan():
    """The hi3d scan as it came (decimated, wings raised), in the bird's frame, from the preview cameras: the quality
    bar for the comparison sheets (<Id>_raw_*.png)."""
    f = os.path.join(C.ROOT, "blender", "birds", "scan_raw", SPECIES, "full.npz")
    if not os.path.exists(f):
        return
    d = np.load(f)
    Vn, F, UV = d["v"], d["f"], d["uv"]
    P = np.stack([Vn[:, 2] * LT, CYB + Vn[:, 1] * LT + LEGLIFT, Z_END + Vn[:, 0] * LT], 1) * S
    me = bpy.data.meshes.new("rawscan")
    me.from_pydata([C.to_blender(tuple(p)) for p in P], [], F.tolist())
    ul = me.uv_layers.new(name="UVMap")
    ul.data.foreach_set("uv", UV.reshape(-1).astype(np.float32))
    for poly in me.polygons:
        poly.use_smooth = True
    im = bpy.data.images.load(os.path.join(C.ROOT, "blender", "birds", "scan_raw", SPECIES, "body_tex.png"))
    m = C.make_material("M_raw", (1, 1, 1), roughness=0.6, image=im)
    me.materials.append(m)
    ob = bpy.data.objects.new("rawscan", me)
    hidden = []
    for o in bpy.context.scene.objects:
        if o.type in ("MESH", "ARMATURE") and not o.hide_render:
            o.hide_render = True
            hidden.append(o)
    bpy.context.scene.collection.objects.link(ob)
    for name, cam, tgt, lens in (("side", (-0.30, 0.06, 0.012), (0, 0.05, 0.006), 50), ("34", (0.2, 0.11, 0.21), (0, 0.05, 0.005), 50),
                                 ("front", (0.0, 0.08, 0.32), (0, 0.05, 0.0), 50), ("back", (0.12, 0.16, -0.22), (0, 0.05, -0.01), 50),
                                 ("fly_top", (0.0, 0.55, -0.05), (0, 0.05, -0.01), 40), ("glide_below", (0.05, -0.32, 0.18), (0, 0.05, 0.0), 40)):
        render(f"{SPECIES}_raw_{name}", cam, tgt, lens=lens)
    ob.hide_render = True
    for o in hidden:
        o.hide_render = False


SCAN_FRINGE = set(os.environ.get("BIRD_SCAN_FRINGE", "flank,breastside,vent,nape,neckside,rump,uppertail,trousers").split(","))
SCAN_CARDS = os.environ.get("BIRD_SCAN_CARDS", "fringe")
SCAN_PAL = {}          # base style -> list of (lin colour, style name)
SCAN_PAL_FROZEN = [False]


SCAN_MEAN = {}


def _lum(c):
    return float(0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2])


def scan_means():
    """Mean scan colour of every plumage style over the body (a grid of spots; the build's rng is left untouched)."""
    if SCAN_MEAN or SCAN is None:
        return SCAN_MEAN
    save = rng.getstate()
    acc = {}
    for z in np.linspace(-0.05, 0.077, 48):
        for th in np.linspace(0, 2 * math.pi, 40, endpoint=False):
            acc.setdefault(style_for(z, th, jitter=0.0), []).append(scan_colour(z, th))
    rng.setstate(save)
    for k, v in acc.items():
        SCAN_MEAN[k] = np.mean(v, 0)
    return SCAN_MEAN


def scan_tint(base, z, th):
    """The style's own colour, modulated by how much lighter or darker (and, a little, how differently coloured) the
    scan is here than its mean over that style: the hand-tuned palette stays, the scan adds its local pattern."""
    st = PLUM["styles"][base]
    art = PL.L(st["c"])
    col = scan_colour(z, th)
    mean = scan_means().get(base)
    if mean is None:
        return art
    k = float(np.clip(_lum(col) / max(_lum(mean), 1e-4), 0.35, 2.2))
    kc = np.clip(col / np.maximum(mean, 1e-4), 0.35, 2.2)
    return np.clip(art * (0.75 * k + 0.25 * kc), 0, 1)


def scan_style(base, z, th):
    """The contour feather's style tinted by the scan: the nearest of up to 5 tints of the base style (made on the
    first LOD built, reused by the later ones), so body, cards and silhouette agree."""
    if SCAN is None or PLUM["styles"].get(base, {}).get("bare"):
        return base
    col = scan_tint(base, z, th)
    pal = SCAN_PAL.setdefault(base, [])
    if pal:
        d = [float(np.linalg.norm(np.sqrt(col) - np.sqrt(c))) for c, _ in pal]
        i = int(np.argmin(d))
        if d[i] < 0.05 or len(pal) >= 5 or SCAN_PAL_FROZEN[0]:
            return pal[i][1]
    name = f"{base}~{len(pal)}"
    PLUM["styles"][name] = dict(PLUM["styles"][base], c=np.clip(col, 0, 1))
    pal.append((col, name))
    return name


def build_body(sb, lod=0):
    """The skin: rings along the body, sampled the same way the body texture is painted (lod 3: a coarse one)."""
    zall = body_zs()
    step = 4 if lod >= 3 else 1
    idx = list(range(0, NZ_BODY + 1, step))
    if idx[-1] != NZ_BODY:
        idx.append(NZ_BODY)
    na = 10 if lod >= 3 else NA_BODY
    rings = []
    sb.new_part("body")
    for i in idx:
        z = zall[i]
        if i == NZ_BODY:   # the front pole (inside the bill's base): one vertex, a fan, no collapsed quads
            rings.append([sb.v(warp(surf(z, 0.0)), blend_w(z))] * (na + 1))
            continue
        rings.append([sb.v(warp(surf(z, 2 * math.pi * k / na)), blend_w(z)) for k in range(na + 1)])
    for r in range(len(idx) - 1):
        v0, v1 = idx[r] / NZ_BODY, idx[r + 1] / NZ_BODY
        sb.zt = zall[idx[r]]
        for k in range(na):
            uv = [ATL.uv_rect("body", k / na, v0), ATL.uv_rect("body", k / na, v1),
                  ATL.uv_rect("body", (k + 1) / na, v1), ATL.uv_rect("body", (k + 1) / na, v0)]
            if idx[r + 1] == NZ_BODY:
                sb.f((rings[r][k], rings[r + 1][k], rings[r][k + 1]), [uv[0], ATL.uv_rect("body", (k + 0.5) / na, v1), uv[3]], PLUMAGE)
                continue
            sb.f((rings[r][k], rings[r + 1][k], rings[r + 1][k + 1], rings[r][k + 1]), uv, PLUMAGE)
    sb.zt = None


def beak_section(t):
    """Beak half-width, upper height, lower depth, centre y, z at t (0 base .. 1 tip), template space."""
    Lb = 0.027 * M["beak_len"]
    z = BEAK_Z0 + t * Lb
    taper = max(0.0, 1 - t ** M["beak_round"]) ** M["beak_taper"]   # beak_round > 1: a fuller, convex bill
    hw = (0.0064 * taper + 0.0002) * M["beak_width"]
    hu = (0.0072 * taper + 0.0002) * M["beak_depth"] * 0.55
    hd = (0.0072 * taper + 0.0002) * M["beak_depth"] * 0.45
    cy = 0.0577 - 0.0016 * t - 0.0006 * t * t - M["beak_curve"] * t ** 2.2
    if M["beak_knob"] > 0:   # the mute swan's black knob on top of the bill at its base
        hu *= 1 + M["beak_knob"] * math.exp(-((t - 0.1) / 0.11) ** 2)
    if M["beak_gonys"] > 0:  # gulls: the lower mandible deepens to an angle near the tip
        hd *= 1 + M["beak_gonys"] * math.exp(-((t - 0.72) / 0.12) ** 2)
    return hw, hu, hd, cy, z


def build_beak_eyes(sb, lod=0):
    """Upper mandible on 'head', lower on 'jaw'; flat cutting edges meet at the gape line (mouth colour inside)."""
    n = 4 if lod >= 3 else 10
    nt = 4 if lod >= 3 else 16
    hook = M["beak_hook"]
    for half, (a0, a1), bonew, u0 in (("upper", (0.0, math.pi), {"head": 1.0}, 0.0), ("lower", (math.pi, 2 * math.pi), {"jaw": 1.0}, 0.5)):
        sb.new_part("beak_" + half)
        rings = []
        for i in range(nt + 1):
            t = i / nt
            hw, hu, hd, cy, z = beak_section(t)
            ring = []
            for k in range(n + 1):
                a = a0 + (a1 - a0) * k / n
                c, s = math.cos(a), math.sin(a)
                y = cy + (hu if s > 0 else hd) * s
                x = hw * c * (1 - 0.18 * max(s, 0))
                ring.append(sb.v(warp((x, y, z)), bonew))
            rings.append(ring)
        for i in range(nt):
            for k in range(n):
                uv = [ATL.uv_rect("beak", u0 + 0.45 * k / n, i / nt), ATL.uv_rect("beak", u0 + 0.45 * k / n, (i + 1) / nt),
                      ATL.uv_rect("beak", u0 + 0.45 * (k + 1) / n, (i + 1) / nt), ATL.uv_rect("beak", u0 + 0.45 * (k + 1) / n, i / nt)]
                q = (rings[i][k], rings[i + 1][k], rings[i + 1][k + 1], rings[i][k + 1])
                sb.f(q, uv, BARE)
        # the base closed (from the eye, looking down the bill, it is a solid bill, not a hollow shell)
        if lod < 3:
            hw, hu, hd, cy, z = beak_section(0.0)
            # bulging back a little (into the head): seen from the eye end-on it is a solid, convex end; dished in, the
            # mouth faces at the base would show in front of it
            cbase = sb.v(warp((0, cy + (0.4 * hu if half == "upper" else -0.4 * hd), z - 0.0012)), bonew)
            for k in range(n):
                a_, b_ = rings[0][k], rings[0][k + 1]
                uvb = [ATL.uv_rect("beak", u0 + 0.45 * k / n, 0.0), ATL.uv_rect("beak", u0 + 0.45 * (k + 0.5) / n, 0.03),
                       ATL.uv_rect("beak", u0 + 0.45 * (k + 1) / n, 0.0)]
                face_out(sb, (a_, cbase, b_), uvb, BARE, np.asarray(sb.verts[rings[-1][n // 2]]))
        # tip: the upper mandible may hook over the lower
        hw, hu, hd, cy, z = beak_section(1.0)
        if half == "upper":
            tip = sb.v(warp((0, cy - 0.0006 - hook * 0.004, z + 0.0007 + hook * 0.0015)), bonew)
        else:
            tip = sb.v(warp((0, cy - 0.0004, z - hook * 0.0008)), bonew)
        for k in range(n):
            sb.f((rings[-1][k], tip, rings[-1][k + 1]), [ATL.uv_rect("beak", u0 + 0.45 * k / n, 0.97), ATL.uv_rect("beak", u0 + 0.45 * (k + 0.5) / n, 1.0),
                                                         ATL.uv_rect("beak", u0 + 0.45 * (k + 1) / n, 0.97)], BARE)
        # the cutting edge face, mouth-coloured (seen when the beak opens): its own vertices a hair inside each half, so
        # the two halves' faces don't lie in one plane when the bill is shut
        sb.new_part("mouth_" + half)
        inner = []
        ntm = max(2, int(nt * 0.85))   # short of the tip, where the shells close on each other
        for i in range(ntm + 1):
            hw, hu, hd, cy, z = beak_section(max(i / nt, 0.06))   # starting inside the bill, behind its closed base
            dy = 0.25 * (hu if half == "upper" else -hd)
            k = 0.85
            inner.append((sb.v(warp((hw * k, cy + dy, z)), bonew), sb.v(warp((-hw * k, cy + dy, z)), bonew)))
        for i in range(ntm):
            q = (inner[i][0], inner[i + 1][0], inner[i + 1][1], inner[i][1])
            uv = [ATL.uv_rect("beak", 0.955, i / nt), ATL.uv_rect("beak", 0.955, (i + 1) / nt), ATL.uv_rect("beak", 0.995, (i + 1) / nt),
                  ATL.uv_rect("beak", 0.995, i / nt)]
            sb.f(q if half == "lower" else tuple(reversed(q)), uv if half == "lower" else list(reversed(uv)), BARE)
    for sx in (1, -1):
        build_eye(sb, sx, lod)
    sb.w = {"body": 1.0}


def face_out(sb, idx, uv, mat, centre):
    """A face wound so its normal points away from centre (species space)."""
    P = [np.asarray(sb.verts[i]) for i in idx]
    nrm_ = np.cross(P[1] - P[0], P[-1] - P[0]) if len(P) == 3 else np.cross(P[2] - P[0], P[3] - P[1])
    if np.dot(nrm_, sum(P) / len(P) - centre) < 0:
        idx, uv = tuple(reversed(idx)), list(reversed(uv))
    sb.f(tuple(idx), uv, mat)


EYE_LID = 0.78     # the lid's opening, angle from the eye's axis (rad, ~45 deg)


def body_point(q, out=0.0):
    """The body surface point under a template-space point q (on the ray from the body axis through q), pushed out."""
    hw, hu, hd, cy = station(q[2])
    hh = hu if q[1] > cy else hd
    th = math.atan2((q[1] - cy) / max(hh, 1e-6), q[0] / max(hw, 1e-6))
    for _ in range(3):   # the superellipse is not a circle: refine the angle once or twice
        p = surf(q[2], th)
        d = math.atan2(q[1] - cy, q[0]) - math.atan2(p[1] - cy, p[0])
        th += d * 0.8
    return surf(q[2], th) + surf_normal(q[2], th) * out, th


def build_eye(sb, sx, lod):
    """Eyeball: a sphere with a domed cornea over the iris (the glossy Eye material shows it), iris and pupil painted;
    a lid seat (Bare, the eye ring's colour) from the eyeball out to the skin, so no gap shows around the eye."""
    r = 0.0029 * M["eye"]
    ax = V(sx, 0, 0)
    # set into the head (the eye bone stays the socket): only the cornea's dome stands proud of the skin
    c = V(sx * EYE_T[0], EYE_T[1], EYE_T[2]) - ax * r * 0.35
    e1, e2 = V(0, 1, 0), V(0, 0, 1)
    nl, na = (2, 5) if lod >= 3 else ((11, 22) if HERO else (8, 16))

    def eye_pt(ph, be, k=1.0):
        dome = 0.11 * smooth(math.cos(0.75), 1.0, math.cos(ph))   # the cornea bulges over the iris
        d = ax * math.cos(ph) + (e1 * math.cos(be) + e2 * math.sin(be)) * math.sin(ph)
        return c + d * r * (1 + dome) * k

    def eye_uv(ph, be):
        rr = math.sin(ph)   # (the back half, inside the head, repeats the front: no squeezed uvs)
        return ATL.uv_rect("eye", 0.5 + 0.5 * rr * math.sin(be), 0.5 + 0.5 * rr * math.cos(be))
    sb.new_part("eyeball")
    # the front of the ball only (to 105 deg from its axis): the rest lies inside the head behind the lid seat, and an
    # open cap seen from inside is culled by the one-sided eye material, so it never blocks the first-person view
    PH_END = math.radians(105)
    phs = [PH_END * i / nl for i in range(nl + 1)]
    grid = []
    for i, ph in enumerate(phs):
        if i == 0:
            vi = sb.v(warp(eye_pt(ph, 0.0)), {"head": 1.0})
            grid.append([vi] * (na + 1))
            continue
        grid.append([sb.v(warp(eye_pt(ph, 2 * math.pi * k / na)), {"head": 1.0}) for k in range(na + 1)])

    cw = warp(c)

    def put(idx, uv, mat=EYE):
        face_out(sb, idx, uv, mat, cw)
    for i in range(nl):
        for k in range(na):
            b0, b1 = 2 * math.pi * k / na, 2 * math.pi * (k + 1) / na
            if i == 0:
                put((grid[0][k], grid[1][k + 1], grid[1][k]), [eye_uv(0, (b0 + b1) / 2), eye_uv(phs[1], b1), eye_uv(phs[1], b0)])
            else:
                put((grid[i][k], grid[i][k + 1], grid[i + 1][k + 1], grid[i + 1][k]),
                    [eye_uv(phs[i], b0), eye_uv(phs[i], b1), eye_uv(phs[i + 1], b1), eye_uv(phs[i + 1], b0)])
    if lod >= 3:
        return
    # the lid seat: loops from the eyeball's surface at the opening, over a soft rim, down onto the skin
    nb = 24 if HERO else 16
    ring_w = 1 + 0.35 * M["eyering_w"]
    loops = [(EYE_LID, 1.03), (EYE_LID + 0.12, 1.08 + 0.03 * M["eyering_w"]), (EYE_LID + 0.40, 1.10 * ring_w)]
    pts = []
    for ph, k in loops:
        pts.append([eye_pt(ph, 2 * math.pi * j / nb, k) for j in range(nb + 1)])
    skin = []
    for j in range(nb + 1):
        q = eye_pt(EYE_LID + 0.75, 2 * math.pi * j / nb, 1.3 * ring_w)
        p, _ = body_point(q, -0.0003)
        skin.append(p)
    pts.append(skin)
    vid = [[sb.v(warp(p), {"head": 1.0}) for p in row] for row in pts]
    for li in range(len(pts) - 1):
        sb.new_part("lid%d" % li)
        bare = li < 2
        if not bare:
            sb.zt = EYE_T[2]   # the skin round the eye: hidden with the skull in first person
        for j in range(nb):
            q = (vid[li][j], vid[li][j + 1], vid[li + 1][j + 1], vid[li + 1][j])
            if bare:
                v0, v1 = 0.45 + 0.05 * li, 0.5 + 0.05 * li   # one colour: a thin strip of the cell, about square texels
                uv = [ATL.uv_rect("eyering", j / nb, v0), ATL.uv_rect("eyering", (j + 1) / nb, v0),
                      ATL.uv_rect("eyering", (j + 1) / nb, v1), ATL.uv_rect("eyering", j / nb, v1)]
            else:
                th = [body_point(pts[li + a][jj])[1] for a, jj in ((0, j), (0, j + 1), (1, j + 1), (1, j))]
                zz = [pts[li + a][jj][2] for a, jj in ((0, j), (0, j + 1), (1, j + 1), (1, j))]
                uv = [body_uv_at(z_, t_) for z_, t_ in zip(zz, th)]
            put(q, uv, BARE if bare else PLUMAGE)
        sb.zt = None


def body_uv_at(z, th):
    """The body cell's texel for a spot on the body (template z, angle): tubes that should look like that plumage."""
    zs = body_zs()
    v = float(np.interp(z, zs, np.linspace(0, 1, len(zs))))
    return ATL.uv_rect("body", (th % (2 * math.pi)) / (2 * math.pi), v)


def tube(sb, pts, radii, weights, mat, n=8, uv_key=None, close=True, uv_const=None):
    """close: True (both ends), False, or (start, end): leave out a cap that sits inside another tube (it would lie
    on that tube's cap)."""
    c_start, c_end = (close, close) if isinstance(close, bool) else close
    sb.new_part("tube")
    rings = []
    for i, p in enumerate(pts):
        d = nrm(pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)])
        hint = V(0, 0, 1) if abs(d[2]) < 0.9 else V(0, 1, 0)
        s = nrm(np.cross(d, hint))
        u = nrm(np.cross(s, d))
        r = radii[i]
        r0, r1 = (r, r) if np.isscalar(r) else r
        rings.append([sb.v(p + s * r0 * math.cos(2 * math.pi * k / n) + u * r1 * math.sin(2 * math.pi * k / n), weights[i]) for k in range(n + 1)])
    for i in range(len(rings) - 1):
        for k in range(n):
            uv = None
            if uv_const is not None:   # one colour, but a small real uv patch (tangents)
                a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
                e = 0.012
                uv = [uvp(uv_const, e * math.cos(a0), e * i / len(rings)), uvp(uv_const, e * math.cos(a0), e * (i + 1) / len(rings)),
                      uvp(uv_const, e * math.cos(a1), e * (i + 1) / len(rings)), uvp(uv_const, e * math.cos(a1), e * i / len(rings))]
            elif uv_key:
                uv = [ATL.uv_rect(uv_key, k / n, i / len(rings)), ATL.uv_rect(uv_key, k / n, (i + 1) / len(rings)),
                      ATL.uv_rect(uv_key, (k + 1) / n, (i + 1) / len(rings)), ATL.uv_rect(uv_key, (k + 1) / n, i / len(rings))]
            sb.f((rings[i][k], rings[i + 1][k], rings[i + 1][k + 1], rings[i][k + 1]), uv, mat)
    if c_start or c_end:
        c0 = sb.v(pts[0], weights[0])
        c1 = sb.v(pts[-1], weights[-1])
        b0 = uv_const or ATL.uv_rect(uv_key or "legs", 0.5, 0.06)
        b1 = uv_const or ATL.uv_rect(uv_key or "legs", 0.5, 0.94)
        for k in range(n):
            a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
            e = 0.02
            if c_start:
                sb.f((c0, rings[0][k + 1], rings[0][k]), [b0, uvp(b0, e * math.cos(a1), e * math.sin(a1)), uvp(b0, e * math.cos(a0), e * math.sin(a0))], mat)
            if c_end:
                sb.f((c1, rings[-1][k], rings[-1][k + 1]), [b1, uvp(b1, e * math.cos(a0), e * math.sin(a0)), uvp(b1, e * math.cos(a1), e * math.sin(a1))], mat)


FEET = {   # (angle from forward, length, bone) per toe; the order is middle, inner, outer, then the fourth
    # most birds: three toes forward, the hallux back (anisodactyl)
    "aniso": lambda sx: [(0.0, 0.021, "toes"), (-sx * 0.42, 0.0155, "toes"), (sx * 0.45, 0.0165, "toes"), (math.pi, 0.0145 * M["hallux"], "hallux")],
    # swifts: four short toes that all reach forward, for clinging to walls (pamprodactyl)
    "pampro": lambda sx: [(sx * 0.12, 0.016, "toes"), (-sx * 0.25, 0.014, "toes"), (sx * 0.5, 0.0135, "toes"), (-sx * 0.62, 0.012, "hallux")],
    # cormorants: the hallux turned forward and inward, all four joined by webs (totipalmate)
    "toti": lambda sx: [(sx * 0.05, 0.021, "toes"), (-sx * 0.38, 0.018, "toes"), (sx * 0.45, 0.022, "toes"), (-sx * 0.95, 0.016, "hallux")],
}


def build_legs(sb, lod=0):
    lt = M["leg_thick"]
    for side, sx in (("L", 1), ("R", -1)):
        hip, knee, ankle, foot = LEG[side]
        tro = cell("contour", tract("trousers"), 0)
        if lod >= 3:   # far: a stick and three toes
            tube(sb, [knee, ankle, foot], [0.004 * lt, 0.0021 * lt, 0.0018 * lt], [{f"shin.{side}": 1}, {f"tarsus.{side}": 1}, {f"tarsus.{side}": 1}],
                 BARE, n=4, uv_key="legs", close=False)
            for ang in (0.0, -sx * 0.45, sx * 0.45):   # three front toes: base on toes, the outer half on toetip
                tp = [toe_point(foot, ang, 0.018, t) for t in (0.0, TOE_JOINT, 1.0)]
                tube(sb, tp, [0.0013 * lt, 0.00115 * lt, 0.001 * lt], [toe_w("toes", side, t) for t in (0.0, TOE_JOINT, 1.0)], BARE, n=3,
                     uv_key="legs", close=False)
            continue
        # waders (bare_shin): the feathers stop part way down the shin, the rest is bare skin like the tarsus
        bs = M["bare_shin"]
        fe = ankle + V(0, 0.002, 0) * M["shin"] if bs <= 0 else knee + (ankle - knee) * (1 - bs)
        tube(sb, [hip, knee, fe], [0.006, 0.0052 * lt, (0.0034 if bs <= 0 else 0.0028) * lt],
             [{f"thigh.{side}": 1}, {f"thigh.{side}": 0.5, f"shin.{side}": 0.5}, {f"shin.{side}": 1}], PLUMAGE, n=10,
             uv_const=body_uv_at(-0.012, -math.pi * 0.35))   # the flank's plumage
        if bs > 0:
            tube(sb, [knee + (ankle - knee) * (1 - bs - 0.08), ankle], [0.0024 * lt, 0.0021 * lt], [{f"shin.{side}": 1}] * 2, BARE, n=8,
                 uv_key="legs")
        # feather fringe over the knee so the "trousers" read as feathers
        for k in range(5):
            a = 2 * math.pi * k / 5
            r = knee + V(sx * 0.004 * math.cos(a), -0.001, 0.004 * math.sin(a))
            card(sb, r, nrm(ankle - knee + V(0, 0, 0)), nrm(V(sx * math.cos(a), 0, math.sin(a))), 0.010 * M["shin"] ** 0.5 * M["trousers"],
                 0.008 * M["trousers"] ** 0.5, tro, {f"shin.{side}": 1}, segs=2, lift=0.0006 * M["trousers"])
        pts = [ankle + (foot - ankle) * t for t in np.linspace(0, 1, 9)]
        rad = [(0.0021 - 0.0003 * t + 0.00018 * (i % 2)) * lt for i, t in enumerate(np.linspace(0, 1, 9))]
        tube(sb, pts, rad, [{f"tarsus.{side}": 1}] * 9, BARE, n=8, uv_key="legs", close=False)   # ends inside the trousers / toes
        toes = FEET[M["foot"]](sx)
        tips = []
        nts = 9 if lod == 0 else 6
        for (ang, Lt, bn) in toes:
            d = V(math.sin(ang), 0, math.cos(ang))
            ts = list(np.linspace(0, 1, nts))
            pts = [toe_point(foot, ang, Lt, t) for t in ts]
            pts[0] = foot + V(0, 0.0006, 0) + d * 0.0003   # the root inside the tarsus' end, thin: toes don't share their base shells
            # rounder, a little thicker, with the scutes' rings (a bend at the joint reads as a toe, not a bent straw)
            rad = [(0.00165 - 0.0006 * t) * lt * (1 + (0.07 * (1 - 2 * (j % 2)) if lod == 0 and 0 < j < nts - 1 else 0)) for j, t in enumerate(ts)]
            rad[0] *= 0.45
            rad[1] *= 0.8
            tube(sb, pts, rad, [toe_w(bn, side, t) for t in ts], BARE, n=7 if lod == 0 else 6, uv_key="legs", close=(False, True))
            tipp = pts[-1]
            tips.append(tipp)
            tipw = toe_w(bn, side, 1.0)
            # the claw starts inside the toe's tip (its base cap hidden, not lying on the toe's end cap)
            cl = [tipp - d * 0.0007, tipp + d * 0.0003, tipp + d * 0.0022 * M["claw"] + V(0, -0.0006, 0), tipp + d * 0.0038 * M["claw"] + V(0, -0.0016, 0)]
            tube(sb, cl, [0.0004 * lt, 0.0009 * lt, 0.0006 * lt, 0.00012], [tipw] * 4, BARE, n=5, uv_key="eyering", close=(False, True))
        if M["webbed"] or M["foot"] == "toti":  # webs between the front toes (the cormorant: all four), both faces
            pairs = ((3, 1), (1, 0), (0, 2)) if M["foot"] == "toti" else ((1, 0), (0, 2))
            for a_, b_ in pairs:
                for t0, t1 in ((0.0, 0.5), (0.5, 0.95)):
                    pa0, pa1 = foot + (tips[a_] - foot) * t0, foot + (tips[a_] - foot) * t1
                    pb0, pb1 = foot + (tips[b_] - foot) * t0, foot + (tips[b_] - foot) * t1
                    sb.new_part("web")
                    wa, wb = toes[a_][2], toes[b_][2]
                    q = [sb.v(p + V(0, -0.0002, 0), toe_w(bn_, side, tt)) for p, tt, bn_ in ((pa0, t0, wa), (pa1, t1, wa), (pb1, t1, wb), (pb0, t0, wb))]
                    uv = [ATL.uv_rect("legs", 0.3, t0), ATL.uv_rect("legs", 0.3, t1), ATL.uv_rect("legs", 0.7, t1), ATL.uv_rect("legs", 0.7, t0)]
                    if t0 == 0.0:   # at the foot both edges start in one point: a triangle
                        q, uv = q[:3], [ATL.uv_rect("legs", 0.5, 0.0)] + uv[1:3]
                    sb.f(tuple(q), uv, BARE)   # one face: the Bare material is two-sided
        sb.w = {"body": 1.0}


# ---------------------------------------------------------------- feather cards
THIN_Q = float(os.environ.get('BIRD_THIN_Q', 0.85))
SMALL = 1.0
SKIP = set(os.environ.get("BIRD_SKIP", "").split(","))   # debugging: leave out cards of these kinds


def card(sb, root, d, up, Lc, Wc, key, weights, segs=5, camber=0.0, flip=False, lift=0.0, tw=0.0, mat=PLUMAGE,
         vane=None, xcam=0.0, ridge=None, thick=0.0, shingle=0.0, cols=None, key_under=None, ao=False):
    """A feather card from root along d (up: its upper side). camber bends it along its length (t^2), lift raises it
    linearly, tw twists it. A flight feather (vane = its atlas kind) gets a real cross-section: cropped to its own vane
    outline (outer vane narrower), cambered across (xcam: the vane falls from the rachis to the edges, a fraction of the
    half-width), a raised rachis (ridge), and with thick > 0 a second, under layer (reversed) so edge-on it has a body.
    shingle: the outer edge (s < 0 side) raised by this much and the other lowered, so neighbours in a row overlap like
    tiles instead of lying in one plane.
    key_under: the under layer's own cell (a flight feather's underside, paler and patterned as a field guide shows it
    from below); it then spans the whole vane, not only its middle. ao: a covert (its cell gets the shade under the
    row that overlaps it)."""
    if key.split(":")[0] in SKIP:
        return
    sb.new_part(key.split(":")[0])
    d, up = nrm(d), nrm(up)
    side = nrm(np.cross(d, up))
    up = nrm(np.cross(side, d))
    if SCAN_S and WPH:
        key = wing_photo_key(key, weights, root, d, side, Lc, Wc, flip)
    if ao:
        AO_KEYS.add(key)
    if key_under == key:
        key_under = None
    kw = (Wc / 0.01) ** 0.5
    if cols is None:
        cols = (-1.0, 0.0, 1.0) if vane is None else (-1.0, -0.55, -0.12, 0.0, 0.12, 0.55, 1.0)
    rh = 0.00025 * kw if ridge is None else ridge
    shp = SHAPE.get(vane, {}) if vane else {}

    def extent(t):
        """the widest the outline gets between this row and its neighbours: the straight edges between rows then
        always enclose the painted feather (a round tip stays round, never cut to a point)"""
        if vane is None:
            return 1.0, 1.0
        ts = np.linspace(max(0.0, t - 1.0 / segs), min(1.0, t + 1.0 / segs), 7)
        o = max(PL.vane_extent(vane, x, shp)[0] for x in ts)
        i = max(PL.vane_extent(vane, x, shp)[1] for x in ts)
        return (i, o) if flip else (o, i)    # geometric -s side is the uv's outer vane unless the uv is flipped

    def pos(s, t, below=0.0):
        h = camber * t * t + lift * t + tw * s * t - shingle * s
        if vane is None:
            h += -0.0005 * abs(s) * min(1, t * 3) * kw
            if s == 0:
                h += rh
        else:
            h += -xcam * Wc * 0.5 * s * s * min(1.0, 0.25 + t * 3)
            if s == 0 and below == 0:
                h += rh * (1 - 0.75 * t)
        # the under layer closes in toward the root (where neighbours crowd and the coverts hide it)
        return root + d * Lc * t + side * (-s) * Wc * 0.5 + up * (h - below * (0.25 + 0.75 * smooth(0.0, 0.35, t)))

    def layer(cs, below, rev, ck=key):
        rows = []
        for i in range(segs + 1):
            t = i / segs
            lo, hi = extent(t)
            row = []
            for c in cs:
                s = c * lo if c < 0 else c * hi
                row.append((sb.v(pos(s, t, below), weights), s))
            rows.append(row)
        for i in range(segs):
            for j in range(len(cs) - 1):
                q = (rows[i][j], rows[i + 1][j], rows[i + 1][j + 1], rows[i][j + 1])
                tt = (i / segs, (i + 1) / segs, (i + 1) / segs, i / segs)
                uv = [ATL.uv(ck, sv, t_, flip) for (_, sv), t_ in zip(q, tt)]
                idx = tuple(v for v, _ in q)
                if rev:
                    sb.f(tuple(reversed(idx)), list(reversed(uv)), mat)
                else:
                    sb.f(idx, uv, mat)
    layer(cols, 0.0, False)
    if thick > 0:   # the under layer: the vane's middle (under a neighbour's overlapping edge there is one layer only)
        if key_under:   # (its own underside colours: the whole vane, or the upper side's edges show round it from below)
            layer((-1.0, 0.0, 1.0), thick, True, key_under)
        else:
            layer((-0.6, 0.0, 0.6), thick, True)


def warp_jac(p, e=1e-4):
    return np.column_stack([(warp(p + V(*d) * e) - warp(p - V(*d) * e)) / (2 * e) for d in ((1, 0, 0), (0, 1, 0), (0, 0, 1))])


def place_card(sb, s0, root, flow, nn, extra=0.0):
    """Carry a body feather built in template space onto the species: rigidly at its root (scaled), not vertex by
    vertex through the warp, which squashes or shears it where the neck is short or long (a squashed feather reads
    as a stretched texture). It keeps its own proportions at the local mean scale (build_contour spaces rings and
    cards by the local stretch instead), and each vertex keeps its template height over the skin, measured to the
    warped skin under it (a bending neck would otherwise sink cards into it or stand them off). extra: a lift off
    the skin in species units."""
    J = warp_jac(root)
    side = nrm(np.cross(flow, nn))
    jf, js = J @ flow, J @ side
    lf, ls = np.linalg.norm(jf), np.linalg.norm(js)
    g = math.sqrt(lf * ls)
    F = nrm(jf)
    N = nrm(np.linalg.inv(J).T @ nn)
    N = nrm(N - F * np.dot(N, F))
    Sd = np.cross(N, F)
    if np.dot(Sd, js) < 0:
        Sd = -Sd
    sf, ss = g, g
    w0 = warp(root)
    for vi in range(s0, len(sb.verts)):
        qt = np.asarray(sb.verts[vi])
        q = qt - root
        v = w0 + F * sf * np.dot(q, flow) + Sd * ss * np.dot(q, side)
        # its height over the skin as it was in template space (scaled), measured to the warped skin under it: the
        # rigid placement alone would let a card on a bending neck sink into the skin or stand off it
        sp, th_ = body_point(qt)
        ht = float(np.dot(qt - sp, surf_normal(sp[2], th_)))
        sw = warp(sp)
        v = v + N * (np.dot(sw - v, N) + ht * max(g, 0.85) + extra)   # (a squeezed spot keeps its layers apart)
        sb.verts[vi] = tuple(v)


def seg_dist(p, a, b):
    ab = b - a
    t = min(1.0, max(0.0, float(np.dot(p - a, ab) / (np.dot(ab, ab) + 1e-12))))
    return float(np.linalg.norm(p - (a + ab * t)))


def spacing(points, i):
    a = points[max(i - 1, 0)]
    b = points[min(i + 1, len(points) - 1)]
    return np.linalg.norm(b - a) / (2 if 0 < i < len(points) - 1 else 1)


FL_XCAM = 0.12      # flight feathers: the vane's fall from the rachis to the edge, a fraction of the half-width
FL_RIDGE = 0.0003   # their rachis ridge (template m, times the wing factor)


def feather_thick():
    """The gap between a flight feather's upper and lower layer, template m (about 0.4 mm on a starling, 0.6-0.9 mm on
    a gull or swan once scaled)."""
    return 0.0004 / max(S, 0.2) ** 0.6


def flight_args(lod):
    """card() keywords for a flight feather at this LOD: LOD0 two layers, cambered, a rachis ridge; LOD1-2 one cambered
    layer; LOD3 the plain card (thousands of flock birds)."""
    def f(kind, k):
        if lod >= 3:
            return dict(shingle=0.00025 * k)
        if lod == 0:
            return dict(vane=kind, xcam=FL_XCAM, ridge=FL_RIDGE * k, thick=feather_thick(), shingle=0.00025 * k)
        return dict(vane=kind, xcam=FL_XCAM, ridge=FL_RIDGE * k, cols=(-1.0, 0.0, 1.0), shingle=0.00025 * k)
    return f


def flight_under(lod, k):
    """How far below a flight feather's rachis line its underside reaches (the under layer)."""
    return (feather_thick() if lod == 0 else 0.0) + 0.0002 * k


class HField:
    """Plan-view height field of a wing's surface (template x/z -> the highest top laid so far)."""
    RES = 0.0005

    def __init__(self):
        self.h = {}

    def _pts(self, root, d, side, L, Wc, ts=None):
        nt = max(3, int(L / self.RES) + 1)
        ns = max(3, int(Wc / self.RES) + 1)
        ts = np.linspace(0, 1, nt) if ts is None else np.asarray(ts)
        ss = np.linspace(-1, 1, ns)
        T, Sg = np.meshgrid(ts, ss, indexing="ij")
        P = root[None, None, :] + d[None, None, :] * (L * T)[..., None] + side[None, None, :] * (Sg * Wc * 0.5)[..., None]
        return T, np.round(P[..., 0] / self.RES).astype(int), np.round(P[..., 2] / self.RES).astype(int)

    def stamp(self, root, d, side, L, Wc, hfun):
        T, ix, iz = self._pts(root, d, side, L, Wc)
        for t, a, b in zip(T.ravel(), ix.ravel(), iz.ravel()):
            v = hfun(t)
            if v > self.h.get((a, b), -1e9):
                self.h[(a, b)] = v

    def at(self, root, d, side, L, Wc, t, dt=0.06):
        T, ix, iz = self._pts(root, d, side, L, Wc, ts=np.linspace(max(0, t - dt), min(1, t + dt), 3))
        vals = [self.h.get((a, b), -1e9) for a, b in zip(ix.ravel(), iz.ravel())]
        return max(vals)


AO_KEYS = set()     # atlas cells of coverts (card(ao=True)): shaded under the overlapping row
SHINGLE = 0.0004   # coverts: the outer edge raised / inner edge lowered by this (times the wing factor)


def lay_card(sb, field, r, d, up, off, L, Wc, key, weights, ck, gap, lod, segs=2, vane=None, below=False, floor=(-1e9, -1e9)):
    """A covert on the height field `field`: root at r + off (x/z), a gap above everything under its footprint
    (below=True: under, the field holding depths). Returns its stamp (root, d, side, L, Wc, top(t)).
    It drapes: down from the root toward the row it covers (by at most ~14 deg, never rising), bowed over what lies
    under its middle (h = a + b t + c (t - t^2)), so its tip comes down onto that row instead of standing over it on
    a straight card: rows grade into each other instead of ending in a shadowed step (from above a stack of shelves
    read as flat blocks)."""
    sg = -1.0 if below else 1.0
    base = r + V(off[0], 0, off[2])
    side = nrm(np.cross(d, V(0, 1, 0)))
    ts = np.linspace(0, 1, 6)
    hs = np.array([field.at(base, d, side, L, Wc * 0.5, t) for t in ts]) + gap
    ok = hs > -1e8
    a0 = max(float(hs[0]) if ok[0] else -1e9, sg * r[1] + gap, floor[0])
    if ok.sum() >= 2:
        e = float(hs[ok][-1])
        b_ = float(np.clip(e - a0, -0.25 * L, 0.0))
    else:
        b_ = 0.0
    q = ts - ts * ts
    inner = ok & (q > 1e-6)
    c_ = float(np.clip(np.max((hs[inner] - (a0 + b_ * ts[inner])) / q[inner]), 0.0, 0.16 * L)) if inner.any() else 0.0
    # (where the bow alone can't clear it, the whole card rises)
    a_ = max(a0, float(np.max(hs[ok] - b_ * ts[ok] - c_ * q[ok])) if ok.any() else -1e9)
    root = V(base[0], sg * a_, base[2])
    dh = nrm(V(d[0], 0, d[2]))
    kw = dict(segs=segs, shingle=SHINGLE * ck, lift=b_ + c_, camber=-c_, ao=True)   # (h runs along up: a depth under the wing)
    if vane and lod < 3:
        kw.update(vane=vane, xcam=0.07, cols=(-1.0, -0.5, 0.0, 0.5, 1.0) if lod <= 1 else (-1.0, 0.0, 1.0))
    card(sb, root, dh, up, L, Wc, key, weights, **kw)
    ridge = 0.00025 * (Wc / 0.01) ** 0.5 + SHINGLE * ck   # its ridge and the shingle's raised edge
    return (base, d, side, L, Wc, lambda t, a_=a_, b_=b_, c_=c_: a_ + b_ * t + c_ * (t - t * t) + ridge), (a_, a_ + b_)  # floor: root only


def covert_var(row, i, n, taper=True):
    """Per-feather variation of a covert row (deterministic): length factor, slide along the feather (staggered tips:
    neighbours alternate), yaw (deg). The row shortens toward the body (tertial coverts are short), so no row ends in
    a square block."""
    h1 = math.sin(i * 12.9898 + row * 78.233) * 43758.5453 % 1.0 * 2 - 1
    h2 = math.sin(i * 39.3468 + row * 11.135) * 24634.6345 % 1.0 * 2 - 1
    h3 = math.sin(i * 91.7311 + row * 47.853) * 15731.7431 % 1.0 * 2 - 1
    end = smooth(n - 4.5, n - 0.5, i) if taper else 0.0
    # the slide: a little alternating (tips zigzag), a little at random, and a slow wave along the row (no row's edge a
    # straight line: the rows' spacing varies along the wing and they run into each other)
    slide = 0.035 * (1 if (i + row) % 2 else -1) + 0.05 * h3 + 0.06 * math.sin(0.8 * i + 1.7 * row)
    return 1.0 + 0.07 * h1 - 0.22 * end, slide, 3.0 * h2


def sec_var(i):
    """Per-feather variation of the inner secondaries and tertials (deterministic; none on the outer secondaries, which
    the coverts and the hand frame): length factor, twist (template units at the tip edge, x k; negative turns the outer
    edge down like the shingle), droop factor on the camber."""
    w = smooth(0.3 * S_N, 0.85 * S_N, i) if i < S_N + 3 else 0.0   # (not the humerals: hidden, and their wobble cost pops)
    h1 = math.sin(i * 12.9898 + 4.1) * 43758.5453 % 1.0 * 2 - 1
    h2 = math.sin(i * 39.3468 + 7.7) * 24634.6345 % 1.0 * 2 - 1
    # long arms (raptors, herons, gulls: 9+ secondaries): the outer ones too a little apart in length, so from below the
    # trailing edge is a row of separate rounded tips, not one ruled line
    wl = max(w, 0.55) if S_N >= 9 and i < S_N else w
    return 1.0 + 0.035 * wl * h1, -0.00045 * w * (1.0 + 0.45 * h2), 1.0 + 0.35 * w * h2


def build_wing(sb, lod=0):
    """Left wing (+X) in the bind (spread) pose; mirrored to the right."""
    W = WING
    k = W["k"]
    sv, sf = len(sb.verts), len(sb.faces)
    up = V(0, 1, 0)
    chain = [W["SHOULDER"] + V(-0.006, -0.001, 0), W["SHOULDER"], (W["SHOULDER"] + W["ELBOW"]) / 2, W["ELBOW"], (W["ELBOW"] + W["WRIST"]) / 2,
             W["WRIST"], (W["WRIST"] + W["HANDTIP"]) / 2, W["HANDTIP"]]
    wts = [{"body": 1}, {"humerus.L": 1}, {"humerus.L": 1}, {"humerus.L": 0.5, "forearm.L": 0.5}, {"forearm.L": 1},
           {"forearm.L": 0.5, "hand.L": 0.5}, {"hand.L": 1}, {"hand.L": 1}]
    kr = k ** 0.6
    rad = [(0.0055, 0.004), (0.0058, 0.0042), (0.006, 0.004), (0.0055, 0.0036), (0.005, 0.0033), (0.0045, 0.003), (0.0035, 0.0026), (0.0012, 0.0012)]
    chain = [c + V(0, -0.0012, 0) * kr for c in chain]
    tube(sb, chain, [(r[1] * kr * 0.62, r[0] * kr * 0.62) for r in rad], wts, PLUMAGE, n=4 if lod >= 3 else 10,
         uv_const=body_uv_at(0.015, math.pi * 0.3))   # the arm wears the shoulder's plumage
    fseg = 2 if lod >= 3 else (None if lod == 0 else 4)
    proots = [p_root(i) for i in range(P_N)]
    sroots = [s_root(i) for i in range(S_TOTAL)]
    pw = M["prim_width"]
    FL = flight_args(lod)
    for i in range(P_N):
        Lp = W["P_LEN"][i]
        wc = max(Lp * 96 / 576 * 1.05 * pw, spacing(proots, i) * 2.0)
        card(sb, proots[i], p_dir(i), up, Lp, wc, cell("primary", tract("primary", i)), {f"p{i + 1}.L": 1}, camber=-0.004 * k,
             segs=fseg or (8 if HERO else 5), key_under=cell("primary", tract("primary_u", i)), **FL("primary", k))
    s_len = []
    for i in range(S_TOTAL):
        kind = "tertial" if i >= S_N else "secondary"
        cw = max(W["S_LEN"][i] * (96 / 416 if kind == "tertial" else 96 / 480) * 1.08 * M["sec_width"], spacing(sroots, i) * 2.2)
        nm = tract(kind, i - S_N if kind == "tertial" else i)
        # the inner secondaries and tertials one by one, not one flat panel from below: each a little longer or shorter
        # (a trailing edge of separate tips), its outer edge turned down a different amount toward the tip (a louvre in
        # the shingle's own sense, so neighbours never cut into each other) and its own droop: every feather catches the
        # light a shade apart. Same cards, same triangles
        lf, tw_, dr = sec_var(i)
        s_len.append(W["S_LEN"][i] * lf)
        fa = FL(kind, k)
        sg_ = fseg or (8 if HERO else 5)
        if i >= S_N + 3:   # the humerals, hidden under the scapulars and tertials: plain cards (their triangles pay for the
            # middle row of underwing coverts)
            fa = dict(shingle=fa.get("shingle", 0.0), xcam=fa.get("xcam", 0.0), vane=fa.get("vane"), cols=(-1.0, 0.0, 1.0)) if lod < 3 else fa
            sg_ = min(sg_, 3)
        card(sb, sroots[i], s_dir(i), up, s_len[i], cw, cell(kind, nm), {f"s{i + 1}.L": 1}, camber=-0.002 * k * dr,
             segs=sg_, tw=tw_ * k, key_under=cell(kind, tract("secondary_u", i)) if kind == "secondary" else None, **fa)
    # the coverts: rows that shingle over the flight feathers like roof tiles. Every row is laid on a height field of
    # everything under it (plan x/z -> top height), a gap above, sloping from the arm down to its tip: the wing reads
    # as one smooth airfoil (not a stack of shelves), and no covert lies in the plane of a feather under it
    ck = k * M["sec"]
    under = flight_under(lod, k)
    top, bot = HField(), HField()
    sides = lambda d, u: nrm(np.cross(d, u))   # noqa: E731
    for i in range(P_N):
        Lp = W["P_LEN"][i]
        wc = max(Lp * 96 / 576 * 1.05 * pw, spacing(proots, i) * 2.0)
        r = proots[i]
        top.stamp(r, p_dir(i), sides(p_dir(i), up), Lp, wc * 0.8, lambda t, r=r: r[1] + FL_RIDGE * k)
        bot.stamp(r, p_dir(i), sides(p_dir(i), up), Lp, wc * 0.8, lambda t, r=r, wc=wc: -(r[1] - under - FL_XCAM * wc * 0.5))
    for i in range(S_TOTAL):
        cw = W["S_LEN"][i] * 0.23
        r = sroots[i]
        top.stamp(r, s_dir(i), sides(s_dir(i), up), s_len[i], cw * 0.8, lambda t, r=r: r[1] + FL_RIDGE * k)
        bot.stamp(r, s_dir(i), sides(s_dir(i), up), s_len[i], cw * 0.8, lambda t, r=r, cw=cw: -(r[1] - under - FL_XCAM * cw * 0.5))
    rows = []   # per row: [(root, d, off, L, Wc, key, weights, kw)]
    gk = [(sroots[i], s_dir(i), V(0, 0, 0.003) * ck, 0.026 * ck * M["covert"], max(0.026 * 128 / 384 * 1.25 * ck, spacing(sroots, i) * 2.0),
           cell("gcovert", tract("gcovert", i), (i * 2 + i // 3) % 3), {f"s{i + 1}.L": 1}, dict(segs=fseg or 3, vane="gcovert" if lod < 3 else None)) for i in range(S_TOTAL)]
    if lod < 3:
        gk += [(proots[i], p_dir(i), V(0, 0, 0.002) * k - p_dir(i) * 0.002 * k, 0.022 * k * M["covert"],
                max(0.022 * 128 / 320 * 1.2 * k, spacing(proots, i) * 2.0), cell("pcovert", tract("pcovert", i), i % 2), {f"p{i + 1}.L": 1},
                dict(segs=3, vane="pcovert")) for i in range(P_N)]
    rows.append(gk)
    if lod <= 1:
        # the median and lesser coverts: longer than the gaps between their rows (each row runs half way or more over the
        # next), so the inner wing is one shingled field, not stepped shelves; their cells "c<n>": shaded where the next
        # row lies over them (paint_atlas)
        rows.append([(sroots[i], s_dir(i), V(0, 0, 0.0062) * ck, 0.0185 * ck * M["covert"], max(0.0105 * ck, spacing(sroots, i) * 1.8),
                      cell("contour", tract("mcovert", i), f"c{(i * 2 + i // 3) % 3}"), {f"s{i + 1}.L": 1}, dict(segs=2)) for i in range(S_TOTAL)]
                    + [(proots[i], p_dir(i), V(0, 0, 0.004) * k - p_dir(i) * 0.003 * k, 0.0125 * k, max(0.008 * k, spacing(proots, i) * 1.6),
                        cell("contour", tract("lcovert"), f"c{i % 2}"), {f"p{i + 1}.L": 1}, dict(segs=2)) for i in range(P_N)])
        for row in range(2):
            rows.append([(sroots[i], s_dir(i), V(0.001 * row, 0, 0.0098 + 0.0032 * row) * ck, (0.0125 - 0.0022 * row) * ck,
                          max(0.0075 * ck, spacing(sroots, i) * 1.6), cell("contour", tract("lcovert", i), f"c{(i + 2 * row + i // 4) % 3}"), {f"s{i + 1}.L": 1},
                          dict(segs=2)) for i in range(S_TOTAL)])
    gap = 0.00045 * ck

    def lay_row(row, field, upv, below, rid=0):
        """A row's cards in tiling order (outer to inner: secondaries s1 -> body, primaries p10 -> p1; under the wing the
        other way), each root never lower than the one before: with the shingle's tilt the inner card always lies on
        its outer neighbour. Stamped once the whole row is down (a row's cards lie side by side, not stacked)."""
        groups = {}
        for item in row:
            name = next(iter(item[6]))
            groups.setdefault(name[0], []).append(item)
        stamps = []
        for g, items in groups.items():
            # each feather a little different: length, staggered tips, a slight yaw (identical cards in a row read as one
            # flat block from above)
            vitems = []
            for j, (rt, d, off, L, Wc, key, w, kw) in enumerate(items):
                lf, sl, yaw = covert_var(rid, j, len(items), taper=(g == "s"))
                d = ry(math.radians(yaw)) @ d
                vitems.append((rt, d, off + d * (sl * L), L * lf, Wc, key, w, kw))
            items = vitems
            if g == "p":
                items = items[::-1]
            if below and os.environ.get("BIRD_UW_REV"):
                items = items[::-1]
            fl = (-1e9, -1e9)
            for rt, d, off, L, Wc, key, w, kw in items:
                st_, fl = lay_card(sb, field, rt, d, upv, off, L, Wc, key, w, ck, gap, lod, below=below, floor=fl, **kw)
                stamps.append(st_)
        for args in stamps:
            field.stamp(*args)
    for ri, row in enumerate(rows):
        lay_row(row, top, up, False, rid=ri)
    if lod < 3:   # underwing coverts: the same, under the flight feathers (below their lower layer and drooping edges)
        uw = [(sroots[i], s_dir(i), V(0, 0, 0.001) * ck, 0.024 * ck, max(0.009 * ck, spacing(sroots, i) * 1.9), cell("underwing", tract("underwing", i)),
               {f"s{i + 1}.L": 1}) for i in range(S_TOTAL)]
        uw += [(proots[i], p_dir(i), V(0, 0, 0.001) * k, 0.02 * k, max(0.008 * k, spacing(proots, i) * 1.8), cell("underwing", tract("uwprimary")),
                {f"p{i + 1}.L": 1}) for i in range(P_N)]   # (the under primary coverts: a raptor's dark carpal patch)
        lay_row([u + (dict(segs=2),) for u in uw], bot, V(0, -1, 0), True, rid=7)
        if lod == 0:   # the median underwing coverts, a row between the greater and the marginal ones (one plank under the arm
            # before): from below the inner wing reads as rows of feathers grading into each other, patterned per species
            lay_row([(sroots[i], s_dir(i), V(0, 0, 0.0068) * ck, 0.0175 * ck, max(0.009 * ck, spacing(sroots, i) * 1.8),
                      cell("contour", tract("uwmedian", i), f"c{(i * 2 + i // 3) % 3}"), {f"s{i + 1}.L": 1}, dict(segs=2)) for i in range(S_N)],
                    bot, V(0, -1, 0), True, rid=9)
        if lod <= 1:   # marginal underwing coverts under the leading edge (the upper lesser coverts' shelf ahead of
            # the arm showed its bare underside from below: a plank along the leading edge), under the arm too
            for a, b_, ra in zip(chain[1:-2], chain[2:-1], rad[1:-2]):
                sd = b_ - a
                Ls = float(np.linalg.norm(sd))
                rr = ra[0] * kr * 0.62
                bot.stamp(a, nrm(sd), nrm(np.cross(nrm(sd), up)), Ls, rr * 2.2, lambda t, a=a, sd=sd, rr=rr: -((a + sd * t)[1] - rr * 1.15))
            lay_row([(sroots[i], s_dir(i), V(0, 0, 0.0135) * ck, 0.0145 * ck, max(0.0085 * ck, spacing(sroots, i) * 1.7),
                      cell("contour", tract("uwmarginal", i), f"c{(i * 2 + i // 3) % 3}"), {f"s{i + 1}.L": 1}, dict(segs=2)) for i in range(S_TOTAL)],
                    bot, V(0, -1, 0), True, rid=8)
    for j in range(3 if lod < 3 else 0):
        card(sb, W["WRIST"] + V(0.002 * j, 0.004 + 0.0009 * j, 0.004) * k, nrm(V(1, 0, 0.25 - 0.1 * j)), up, (0.016 - 0.002 * j) * k, 0.006 * k,
             cell("alula", tract("alula")), {"hand.L": 1}, segs=3, shingle=0.0003 * k)
    for row in range(2 if lod < 3 else 0):   # scapulars: two overlapping rows from the shoulder back over the folded wing's base
        for j in range(5):
            r = W["SHOULDER"] + V(-0.006 + 0.0035 * j + 0.002 * row, 0.0058 - 0.0008 * row, 0.006 - 0.007 * row) * M["body_w"]
            card(sb, r, nrm(V(0.04 * j - 0.06, -0.06 - 0.03 * row, -1)), V(0.35 + 0.1 * j, 1, 0), (0.018 - 0.002 * row) * M["body_len"] * M["fluff"],
                 0.0085 * M["body_w"], cell("contour", tract("scapular"), j % 2), {"body": 1.0}, camber=-0.0035, tw=0.0008 * (j - 2), segs=3)
    sb.mirror_from(sv, sf, swap_side)


def build_tail(sb, lod=0):
    for k in range(TF_N - 1, -1, -1):
        for side, sx in (("L", 1), ("R", -1)):
            h, t, _ = BONES[f"tf.{side}.{k + 1}"]
            d = t - h
            Lt = np.linalg.norm(d)
            wd = (0.064 - 0.0012 * k) * M["tail"] * 96 / 528 * 1.15 * M["tail_width"]
            if k == TF_N - 1 and M["streamer"] > 0:
                wd *= 0.8
            card(sb, h + V(0, 0.0007 * (TF_N - k) - (0.00035 if side == "R" else 0.0), 0), d, V(0, 1, 0), Lt, wd, cell("tail", tract("tail", k)), {f"tf.{side}.{k + 1}": 1},
                 camber=0.0015, segs=2 if lod >= 3 else ((6 if Lt > 0.07 else 5) if lod == 0 else 4), flip=(sx < 0),
                 **(dict(flight_args(lod)("tail", 1.0), xcam=0.08) if lod < 3 else flight_args(lod)("tail", 1.0)))
    if lod >= 3:
        return
    for k in range(6):
        for sx in ((1,) if k == 0 else (1, -1)):   # the central one once (two would lie in one place)
            # the central ones lowest (outermost under the tail, seen from below), each pair's right one a step under
            r = warp(V(sx * 0.003 * k, 0.0455 - 0.00018 * SMALL * (6 - k) - (0.0001 * SMALL if sx < 0 else 0.0), -0.040))
            card(sb, r, nrm(V(sx * 0.1 * k, 0.05, -1)), V(0, -1, 0), (0.026 - 0.002 * k) * M["tail"] ** 0.5 * M["body_len"], 0.012 * M["body_w"],
                 cell("contour", tract("undertail"), k % 2), {"tail": 1}, segs=3, shingle=0.0002 * sx)
    for k in range(5):  # uppertail coverts over the tail base
        for sx in ((1,) if k == 0 else (1, -1)):
            r = warp(V(sx * 0.0028 * k, 0.0555 + 0.00018 * SMALL * (5 - k) + (0.0001 * SMALL if sx < 0 else 0.0), -0.036))
            card(sb, r, nrm(V(sx * 0.08 * k, -0.08, -1)), V(0, 1, 0), (0.022 - 0.002 * k) * M["tail"] ** 0.5 * M["body_len"], 0.012 * M["body_w"],
                 cell("contour", resolve("uppertail"), k % 2), {"tail": 1}, segs=2, lift=0.0005, shingle=0.0002 * sx)


def build_contour(sb, lod=0):
    n = 0
    z = -0.052
    fl = M["fluff"] * (1.35 if lod == 1 else 1.0)
    ec = [V(sx * EYE_T[0], EYE_T[1], EYE_T[2]) for sx in (1, -1)]
    ring = -1
    er = 0.0029 * M["eye"]
    while z < 0.0775:
        Lc = 0.017 if z < -0.02 else (0.015 if z < 0.03 else (0.011 if z < 0.05 else 0.0072))
        if z > 0.068:
            Lc = 0.0058
        head = z > 0.044
        if head and lod == 0:   # head and neck: more, smaller feathers, so the head reads round and soft close up
            Lc *= 0.9 if HERO else 0.85
        Lc *= fl
        hw, hu, hd, cy = station(z)
        per = math.pi * (hw + (hu + hd) / 2)
        Wc = Lc * 0.8
        # the species' warp stretches some rings (a swan's neck) and squeezes others: keep the feathers isotropic there
        # (place_card scales them by the local mean) and space rings and cards by the local stretch instead
        Jr = warp_jac(surf(z, math.pi / 2))
        lz, lc = np.linalg.norm(Jr[:, 2]), np.linalg.norm(Jr[:, 0])
        gr = math.sqrt(lz * lc)
        kz, kc = min(max(lz / gr, 0.25), 4.0), min(max(lc / gr, 0.25), 4.0)
        kk = max(6, int(per * kc / (Wc * (0.3 if HERO else 0.45))))
        kk += kk % 2   # even: the alternating lift below closes round the ring without two equal neighbours
        phase = rng.uniform(0, 1)
        ring += 1
        for j in range(kk):
            th = 2 * math.pi * (j + phase + rng.uniform(-0.2, 0.2)) / kk
            zz = z + rng.uniform(-0.06, 0.06) * Lc / kz   # (less than half a ring step: rings never land on each other)
            p = surf(zz, th)
            if any(np.linalg.norm(p - e) < 0.0036 * M["eye"] for e in ec):   # keep the eye clear (up to its lid)
                continue
            if zz > 0.0785:
                continue
            # where the warp squeezes the skin more here than at the ring's top (a short neck's throat and face), the
            # ring's cards crowd: keep only the share the skin has room for, so no two lie in one plane
            e = 1e-4
            Jp = warp_jac(p)
            tz = (surf(zz + e, th) - surf(zz - e, th)) / (2 * e)
            tc = (surf(zz, th + e) - surf(zz, th - e)) / (2 * e)
            q = (np.linalg.norm(Jp @ nrm(tz)) * np.linalg.norm(Jp @ nrm(tc))) / (lz * lc)
            if q < THIN_Q and rng.random() > (q / THIN_Q) ** 1.5:
                continue
            stname = style_for(zz, th)
            st = PLUM["styles"][stname]
            if st.get("bare"):
                continue
            if (SCAN_B or SCAN_S) and SCAN_CARDS == "fringe" and region_at(zz, th) not in SCAN_FRINGE and not (zz < -0.030):
                continue   # variant B: the scan's photo texture is the plumage here; cards only where they shape the outline
            if SCAN is not None:   # the scan's colour a little behind the root, where the feather's visible tip lies
                stname = scan_style(stname, zz - 0.35 * Lc, th)
            nn = surf_normal(zz, th)
            back = surf(zz - 0.002, th) - surf(zz + 0.002, th)
            down = V(0, -1, 0) * (0.35 if abs(math.sin(th)) < 0.6 else 0.0)
            flow = nrm(back / (np.linalg.norm(back) + 1e-9) + down)
            flow = nrm(flow - nn * np.dot(flow, nn))
            Ls = Lc * rng.uniform(0.85, 1.15)
            # a feather in front of the eye must not lie over it: shorten it until its shaft clears the eyeball
            for _ in range(4):
                root = p - flow * Ls * 0.28 - nn * 0.0007
                if all(seg_dist(e, root, root + flow * Ls) > er * 1.05 for e in ec):
                    break
                Ls *= 0.75
            else:
                continue
            # bend it along its length with the body's own curvature, so on a small round head the tip lies on the
            # feathers behind instead of standing off as a flat chip
            # (measured from the root's own tangent: the card then keeps a steady rise above the surface from root to
            # tip, so the cards of the rings behind, which it overlaps, stay under it all along)
            root_s = body_point(p - flow * Ls * 0.28)[0]
            tip_l = root_s + flow * Ls
            dev = float(np.dot(body_point(tip_l)[0] - tip_l, nn))
            # only on the head and upper neck (small radius: there a flat card stands off as a chip); clamped, so a card
            # never bends into the skin
            bend = max(min(0.0, dev), -0.0009) if zz > 0.046 else 0.0
            w = blend_w(zz)
            key = cell("contour", stname, rng.randrange(2))
            s0 = len(sb.verts)
            sb.zt = zz
            sh = max(0.00025 * (Wc / 0.008), 0.00018) * SMALL   # tile the ring: each card's one edge over its neighbour's

            card(sb, root, flow, nn, Ls, Wc * rng.uniform(0.9, 1.1), key, w, segs=2, camber=bend,
                 lift=(0.0016 + 0.00035 * (j % 2) * SMALL + 0.00015 * rng.random()) * st.get("loft", 1.0), flip=rng.random() < 0.5, shingle=sh)
            if lod == 0 and zz < 0.070 and rng.random() < min(1.0, M["fluff_layer"] * (1.4 if HERO else 1.0)):
                # a plume over it: mostly loose barbs, lifted and turned a little, so the surface reads soft and
                # the silhouette fuzzy (the down and semiplumes showing between contour feathers)
                turn = rot_axis(nn, rng.uniform(-0.45, 0.45))
                card(sb, root + nn * 0.0010 + flow * Ls * 0.15, turn @ flow, nn, Ls * rng.uniform(0.65, 0.85), Wc * rng.uniform(0.85, 1.05),
                     cell("plume", stname, rng.randrange(2)), w, segs=2, camber=bend * 0.7,
                     lift=(0.0020 + 0.0003 * (j % 2) + 0.0003 * rng.random()) * st.get("loft", 1.0), flip=rng.random() < 0.5, shingle=sh)
            sb.zt = None
            # every other card of a ring a step up, and every other ring: real mm, after the warp (a squeezed neck
            # would squeeze a template-space step to nothing)
            place_card(sb, s0, root, flow, nn)
            n += 1
        # never closer than ~0.45 mm (real) ring to ring: the rise between rings (lift over a card) must keep the
        # rings' cards more than the lint's 0.1 mm apart, small birds' short cards included
        z += max(Lc * ((0.17 if HERO else (0.29 if head else 0.33)) if lod == 0 else 0.6) / kz, 0.00045 / (lz * S))
    # crest (waxwing): long lanceolate feathers from the crown, swept back and up
    if M["crest"] > 0:
        for j in range(9):
            zz = 0.060 + 0.0022 * j
            th = math.pi / 2 + rng.uniform(-0.5, 0.5)
            p = surf(zz, th)
            Ls = 0.022 * M["crest"] * (0.6 + 0.4 * j / 8)
            s0 = len(sb.verts)
            sb.zt = zz
            card(sb, p - V(0, 0.0005, 0), nrm(V(0, 0.55, -1)), V(0, 1, 0.2), Ls, 0.0075 * M["crest"] ** 0.5, cell("crest", resolve("crest")), {"head": 1.0}, segs=3,
                 camber=-0.002)
            sb.zt = None
            for vi in range(s0, len(sb.verts)):
                sb.verts[vi] = tuple(warp(sb.verts[vi]))
    # nasal bristles (crows): stiff feathers from the forehead and lores lying forward over the nostrils, a third of the
    # bill; each laid on the bill's own section (outward normal), lifted clear of it all along
    if M.get("bristles", 0.0) > 0 and lod <= 1:
        Lb = 0.027 * M["beak_len"]
        reach = 0.32 * M["bristles"]

        def bill_pt(t, a, out):
            hw, hu, hd, cy, z = beak_section(t)
            c_, s_ = math.cos(a), math.sin(a)
            p = V(hw * c_ * (1 - 0.18 * max(s_, 0)), cy + hu * s_, z)
            nn = nrm(V(c_ / max(hw, 1e-6), s_ / max(hu, 1e-6), 0.0))
            return p + nn * out, nn
        key = cell("crest", resolve("forehead"), 0)
        rows = [(-0.03, 0.0006, 11), (0.0, 0.0010, 10), (0.04, 0.0014, 9)]   # back to front, each a little higher
        for ri, (t0, out, na) in enumerate(rows):
            for j in range(na):
                a = math.radians(24 + 132 * (j + 0.5 * (ri % 2)) / (na - 1 + 0.5 * (ri % 2)))
                if a > math.radians(156):
                    continue
                root, nn = bill_pt(max(t0, 0.0), a, out)
                root[2] = BEAK_Z0 + t0 * Lb
                tip, _ = bill_pt(reach * (0.8 + 0.2 * math.sin(a)) * (1.0 - 0.12 * ri), a, out * 0.8)
                d = tip - root
                Ls = float(np.linalg.norm(d))
                s0 = len(sb.verts)
                card(sb, root, d, nn, Ls, 0.0042 * (1.0 - 0.1 * ri), key, {"head": 1.0}, segs=3, camber=-0.0003,
                     lift=0.0001, flip=j % 2 == 1)
                for vi in range(s0, len(sb.verts)):
                    sb.verts[vi] = tuple(warp(sb.verts[vi]))
    return n


# ====================================================================== assemble
S = 1.0   # global scale (species space -> metres)
EXT = 1.0


def solve_size():
    """Template-space length -> S for the species length; then the wing factor for its wingspan."""
    global S
    build_skeleton(1.0)
    while setup_legs() == "again":
        pass
    tip = warp((0, 0.056, BEAK_Z0 + 0.027 * M["beak_len"] + 0.0007))[2]
    tail = min(BONES[f"tf.L.{k + 1}"][1][2] for k in range(TF_N))
    S = SP["lengthCm"] / 100.0 / (tip - tail)
    global EXT
    EXT = (tip - tail) / 0.20   # template length relative to the starling's: preview cameras step back by it
    reach1 = max((p_root(i) + p_dir(i) * WING["P_LEN"][i])[0] for i in range(P_N)) - WING["SHOULDER"][0]
    half = SP["wingspanCm"] / 100.0 / 2 / S
    wk = (half - WING["SHOULDER"][0]) / reach1
    build_skeleton(wk)
    while setup_legs() == "again":
        pass
    global SMALL
    SMALL = max(1.0, 1.0 / max(S, 0.2) ** 0.7)   # small birds: the same separations in real mm need more template room
    span = 2 * max((p_root(i) + p_dir(i) * WING["P_LEN"][i])[0] for i in range(P_N)) * S
    print(f"SIZE {SPECIES}: S={S:.3f} wing k={wk:.3f} length {SP['lengthCm']} cm span {span * 100:.1f} cm (want {SP['wingspanCm']})")


def make_materials(albedo, normal, params):
    def tex(nt, im, loc):
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = im
        t.location = loc
        return t
    mats = []
    slots = [("Plumage", True, 0.55, 0.35), ("Bare", False, 0.35, 0.5), ("Eye", False, 0.03, 0.5)]
    if HERO:   # the head round the eyes, hidden in first person (same look as Plumage)
        slots.append(("Skull", True, 0.55, 0.35))
    for name, alpha, rough, spec in slots:
        m = bpy.data.materials.new(f"M_{SPECIES}_{name}")
        m.use_nodes = True
        nt = m.node_tree
        p = C.principled(m)
        ta = tex(nt, albedo, (-600, 300))
        nt.links.new(ta.outputs["Color"], p.inputs["Base Color"])
        tp = tex(nt, params, (-600, -200))
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(tp.outputs["Color"], sep.inputs["Color"])
        nt.links.new(sep.outputs[0], p.inputs["Roughness"])
        tn = tex(nt, normal, (-600, 0))
        nmn = nt.nodes.new("ShaderNodeNormalMap")
        nmn.inputs["Strength"].default_value = 0.8
        nt.links.new(tn.outputs["Color"], nmn.inputs["Color"])
        nt.links.new(nmn.outputs["Normal"], p.inputs["Normal"])
        if alpha:
            nt.links.new(ta.outputs["Alpha"], p.inputs["Alpha"])
            if hasattr(m, "surface_render_method"):
                m.surface_render_method = "DITHERED"
            if "Thin Film Thickness" in p.inputs:  # iridescence where the params' G says so
                mul = nt.nodes.new("ShaderNodeMath")
                mul.operation = "MULTIPLY"
                mul.inputs[1].default_value = 480.0
                nt.links.new(sep.outputs[1], mul.inputs[0])
                nt.links.new(mul.outputs[0], p.inputs["Thin Film Thickness"])
                p.inputs["Thin Film IOR"].default_value = 1.6
            if "Subsurface Weight" in p.inputs:
                p.inputs["Subsurface Weight"].default_value = 0.0
            if "Sheen Weight" in p.inputs:
                p.inputs["Sheen Weight"].default_value = 0.0
        if "Specular IOR Level" in p.inputs:
            p.inputs["Specular IOR Level"].default_value = spec
        if name == "Eye" and "Coat Weight" in p.inputs:
            p.inputs["Coat Weight"].default_value = 0.5
            p.inputs["Coat Roughness"].default_value = 0.04
        mats.append(m)
    return mats


def build_mesh(mats, lod=0):
    sb = SkinBuilder()
    WCOUNT.clear()
    if SCAN_S:
        build_scan_body(sb, lod)
    else:
        build_body(sb, lod)
        build_beak_eyes(sb, lod)
    build_legs(sb, lod)
    build_wing(sb, lod)
    build_tail(sb, lod)
    nc = build_contour(sb, lod) if lod <= 1 and not (SCAN_S and SCAN_CARDS == "none") else 0
    print("contour feathers", nc, "lod", lod)
    if "--stats" in FLAGS:
        from collections import Counter
        cnt = Counter()
        for f in sb.faces:
            cnt[sb.names.get(f[3], "?").replace("_R", "")] += len(f[0]) - 2
        print("STATS lod", lod, sorted(cnt.items(), key=lambda kv: -kv[1]))
    return sb


SKULL_ZT = float(os.environ.get("BIRD_SKULL_ZT", 0.047))   # template z: the head and the upper neck (the neck runs 0.034-0.052)


def skull_face(f, sb, E):
    """Hero: a Plumage face of the head round the camera (eye midpoint E, species space) goes to the Skull slot."""
    idx, mat, _, _, zt = f
    if SCAN_S and mat == BARE and zt is not None and sb.names.get(f[3]) == "scanbody":   # the scan's head (not its bill)
        return SKULL_ZT <= zt <= BEAK_Z0 + 0.35 * 0.027 * M["beak_len"]   # the face round the bill base too (eyes)
    return mat == PLUMAGE and zt is not None and zt >= SKULL_ZT


def bake_mesh(sb, mats, name, skull=False):
    me = bpy.data.meshes.new(name)
    me.from_pydata([C.to_blender(tuple(np.asarray(p) * S)) for p in sb.verts], [], [f[0] for f in sb.faces])
    uvl = me.uv_layers.new(name="UVMap")
    E = warp(EYE_T * V(0, 1, 1))
    nskull = 0
    for poly, f in zip(me.polygons, sb.faces):
        poly.material_index = f[1]
        if skull and skull_face(f, sb, E):
            poly.material_index = SKULL
            nskull += 1
        poly.use_smooth = True
        if f[2]:
            for li, uv in zip(poly.loop_indices, f[2]):
                uvl.data[li].uv = ATL.resolve(uv)
        else:
            for li in poly.loop_indices:
                uvl.data[li].uv = ATL.resolve(ATL.uv_rect("body", 0.5, 0.5))
    pa = me.attributes.new("lint_part", "INT", "FACE")   # removed before export
    pa.data.foreach_set("value", [f[3] for f in sb.faces])
    # each vertex's builder index: separate() may delete a crowded card's vertices, and the skin weights below are
    # looked up by it (by position in the mesh they slid onto the wrong bones: a tit's coverts flew off the folded wing)
    ov = me.attributes.new("orig_v", "INT", "POINT")
    ov.data.foreach_set("value", list(range(len(sb.verts))))
    if "--no-separate" not in FLAGS:
        import lint_bird
        tmp = bpy.data.objects.new(name + "_tmp", me)
        lint_bird.separate(tmp, sb.names)
        bpy.data.objects.remove(tmp)
    if me.validate(clean_customdata=False):
        print("WARNING validate changed", name)
    src = np.empty(len(me.vertices), int)
    me.attributes["orig_v"].data.foreach_get("value", src)
    me.attributes.remove(me.attributes["orig_v"])
    me.update()
    if skull:
        print("SKULL faces", nskull)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    for m in mats:
        me.materials.append(m)
    groups = {n: ob.vertex_groups.new(name=n) for n in BONES}
    for i, j in enumerate(src):
        w = sb.weights[j]
        tot = sum(w.values()) or 1.0
        for k, val in w.items():
            groups[k].add([i], val / tot, "REPLACE")
    return ob


def build_armature():
    ad = bpy.data.armatures.new(f"{SPECIES}Rig")
    arm = bpy.data.objects.new(f"{SPECIES}Rig", ad)
    bpy.context.scene.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    for name in order():
        h, t, parent = BONES[name]
        eb = ad.edit_bones.new(name)
        eb.head = C.to_blender(tuple(h * S))
        eb.tail = C.to_blender(tuple(t * S))
        eb.roll = 0.0
        if parent:
            eb.parent = ad.edit_bones[parent]
            eb.use_connect = False
    bpy.ops.object.mode_set(mode="OBJECT")
    for pb in arm.pose.bones:
        pb.rotation_mode = "QUATERNION"
    return arm


# ====================================================================== posing (same solver as the hero starling, plus jaw, head bob, leg IK)
TB = np.array([[0, 0, 1, 0], [1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 0, 1]], float)  # build coords -> blender
TB_INV = np.linalg.inv(TB)


def wing_targets(f):
    W = WING
    out = {}
    fold = {"humerus": (V(0.17, -0.25, -0.95), V(1, 0.1, 0)), "forearm": (V(-0.02, 0.10, 1.0), V(1, 0.0, 0)), "hand": (V(-0.02, 0.0, -1.0), V(1, 0.0, 0))}
    for b, (h0, h1) in (("humerus", (W["SHOULDER"], W["ELBOW"])), ("forearm", (W["ELBOW"], W["WRIST"])), ("hand", (W["WRIST"], W["HANDTIP"]))):
        d0 = nrm(h1 - h0)
        out[b] = (d0, V(0, 1, 0), nlerp(d0, fold[b][0], f), nlerp(V(0, 1, 0), fold[b][1], f))
    for i in range(P_N):
        d0 = p_dir(i)
        d1 = nrm(V(-0.055 - 0.003 * i, -0.09 - 0.004 * (P_N - 1 - i), -1))
        out[f"p{i + 1}"] = (d0, V(0, 1, 0), nlerp(d0, d1, f), nlerp(V(0, 1, 0), V(1, 0.12, 0), f))
    for i in range(S_TOTAL):
        d0 = s_dir(i)
        d1 = nrm(V(-0.05 + 0.002 * i, -0.16 + 0.01 * i, -1))
        out[f"s{i + 1}"] = (d0, V(0, 1, 0), nlerp(d0, d1, f), nlerp(V(0, 1, 0), V(1, 0.02 + 0.02 * i, 0), f))
    out["primaries"] = out["hand"]
    return out


def two_bone(K, F, a, b, pole):
    """Ankle position for thigh->knee K, foot F, shin length a, tarsus length b; bends toward pole."""
    d = F - K
    dl = np.linalg.norm(d)
    dl = min(dl, (a + b) * 0.999)
    dn = nrm(d)
    x = (a * a - b * b + dl * dl) / (2 * dl)
    hgt = math.sqrt(max(a * a - x * x, 0.0))
    pl = nrm(pole - dn * np.dot(pole, dn))
    return K + dn * x + pl * hgt


# ---------------------------------------------------------------- feathers kept out of the body
# A pose can swing a feather's card (with the coverts on its bone) into the body: the humerals and tertials into the
# flank on a downstroke or a wide glide, the outer secondaries into the breast under a wing lifted for preening, the
# tail into the rump. Every pose is checked against the body skin (bind space, carried rigidly by the body bone): a
# feather bone whose vertices sit deeper than they did in the perched pose turns about its root, away from the skin,
# just far enough (continuous in the pose, so clips stay smooth and loops closed).
BODY_COL = {}
_LEAF = __import__("re").compile(r"^(s\d+|p\d+|tf\.[LR])\.")


def body_collide_setup(sb):
    from mathutils.bvhtree import BVHTree
    body_parts = {k for k, v in sb.names.items() if v in ("body", "scanbody")}
    polys = [f[0] for f in sb.faces if f[3] in body_parts]
    if not polys:
        return
    # the skin's own vertices, skinned like the mesh (linear blend), so the neck-weighted breast under a head turned
    # back for sleeping or preening moves as it will in the engine
    used = sorted({i for f in polys for i in f})
    remap = {i: j for j, i in enumerate(used)}
    bp = np.array([sb.verts[i] for i in used])
    bones = sorted({k for i in used for k in sb.weights[i]})
    W = np.zeros((len(used), len(bones)))
    for j, i in enumerate(used):
        w = sb.weights[i]
        tot = sum(w.values()) or 1.0
        for k, x in w.items():
            W[j, bones.index(k)] = x / tot
    lp = [tuple(remap[i] for i in f) for f in polys]
    # the head and the neck may be among the feathers (preening, sleeping: the bill in the wing): a point whose
    # nearest skin is theirs is never pushed (the anim check skips them the same way)
    dom = [max(sb.weights[i], key=sb.weights[i].get) if sb.weights[i] else "" for i in used]
    headish = {k for k, f in enumerate(lp) if sum(dom[i].startswith(("neck", "head", "jaw")) for i in f) * 2 > len(f)}
    bvh = BVHTree.FromPolygons([mathutils.Vector(v) for v in bp], lp, all_triangles=False)
    top = BONES["body"][0] + V(0, 1.0, 0)
    hit = bvh.find_nearest(mathutils.Vector(top))
    sign = 1.0 if (mathutils.Vector(top) - hit[0]).dot(hit[1]) > 0 else -1.0   # outward normals
    part_of = {}
    for f in sb.faces:
        for i in f[0]:
            part_of[i] = f[3]
    by = {}
    for i, (p, w) in enumerate(zip(sb.verts, sb.weights)):
        if not w or part_of.get(i) in body_parts:
            continue
        b = max(w, key=w.get)
        if _LEAF.match(b + "."):
            by.setdefault(b, []).append(p)
    samples = {}
    for b, pts in by.items():
        pts = np.array(pts)
        k = max(1, len(pts) // int(os.environ.get("BB_COL_N", 160)))
        samples[b] = pts[::k]
    # the head (skin, bill, its feathers: what the head, jaw and eye bones carry) against the trunk's skin (not the
    # neck's or the head's own): a sleeping bird's head turned back lies on the shoulder, not in it
    trunk = [k for k, f in enumerate(lp) if sum(not dom[i].startswith(("neck", "head", "jaw", "eye")) for i in f) * 2 > len(f)]
    hpts = np.array([p for p, w in zip(sb.verts, sb.weights) if w and max(w, key=w.get).startswith(("head", "jaw", "eye"))])
    hw = [w for w in sb.weights if w and max(w, key=w.get).startswith(("head", "jaw", "eye"))]
    kd = max(1, len(hpts) // 450)
    # (preen_reaches: every kd-th point and the outermost 15%, the head feathers' tips that stick out furthest;
    # posed with their own blended weights)
    if len(hpts):
        dc = np.linalg.norm(hpts - hpts.mean(axis=0), axis=1)
        sel = sorted(set(range(0, len(hpts), kd)) | set(np.nonzero(dc >= np.percentile(dc, 85))[0].tolist()))
    else:
        sel = []
    BODY_COL["head_dense"] = hpts[sel] if len(hpts) else hpts
    BODY_COL["head_dense_w"] = [{b: x / (sum(hw[i].values()) or 1.0) for b, x in hw[i].items()} for i in sel]
    hpts = hpts[::max(1, len(hpts) // int(os.environ.get("BB_COL_N", 160)))] if len(hpts) else hpts
    hpolys = [f for f in lp if sum(dom[i].startswith(("head", "jaw", "eye")) for i in f) * 2 > len(f)]
    hc = bp[sorted({i for f in hpolys for i in f})].mean(axis=0) if hpolys else BONES["head"][0]
    hr = float(np.max(np.linalg.norm(bp[sorted({i for f in hpolys for i in f})] - hc, axis=1))) * 1.3 if hpolys else 0.0
    BODY_COL.update(bp=bp, bones=bones, W=W, polys=lp, sign=sign, samples=samples, tol=0.0004 / S, on=False, headish=headish,
                    trunk=trunk, head_pts=hpts, head_polys=hpolys, head_c=hc, head_r=hr)
    R, H, _, _ = solve_pose(PERCH)
    _skin(R, H)
    BODY_COL["allowed"] = {b: np.maximum(_depths(R, H, b, pts)[0], 0.0) for b, pts in samples.items()}
    BODY_COL["on"] = True


def _skin(R, H):
    """The body skin in this pose (linear blend skinning in template space) as a BVH."""
    from mathutils.bvhtree import BVHTree
    bp, W = BODY_COL["bp"], BODY_COL["W"]
    out = np.zeros_like(bp)
    for j, b in enumerate(BODY_COL["bones"]):
        w = W[:, j]
        if not w.any():
            continue
        bb = b if b in R else "body"
        out += w[:, None] * (H[bb] + (bp - BONES[bb][0]) @ R[bb].T)
    BODY_COL["bvh"] = BVHTree.FromPolygons([mathutils.Vector(v) for v in out], BODY_COL["polys"], all_triangles=False)
    BODY_COL["skin_now"] = out


_UP = mathutils.Vector((0, 1, 0))   # template up


def _odd(bvh, p, d):
    n, o = 0, p.copy()
    for _ in range(12):
        hit = bvh.ray_cast(o, d)
        if hit[0] is None:
            break
        n += 1
        o = hit[0] + d * 1e-6
    return n % 2 == 1


def _depths(R, H, b, pts):
    """Depth of the bone's sample points under the posed body skin (template units, + inside), the outward normals
    and the posed points."""
    bvh, sg = BODY_COL["bvh"], BODY_COL["sign"]
    posed = H[b] + (pts - BONES[b][0]) @ R[b].T
    dep = np.empty(len(pts))
    nor = np.zeros((len(pts), 3))
    for j, x in enumerate(posed):
        hit = bvh.find_nearest(mathutils.Vector(x))
        if hit[0] is None:
            dep[j] = -1.0
            continue
        n = np.array(hit[1]) * sg
        if BODY_COL.get("skip_head") and hit[2] in BODY_COL["headish"]:
            dep[j] = -hit[3]
            nor[j] = n
            continue
        out_n = np.dot(x - np.array(hit[0]), n) > 0
        if out_n and hit[3] > BODY_COL["tol"] * 4:   # clearly outside by the nearest face: no rays
            dep[j] = -hit[3]
            nor[j] = n
            continue
        xv = mathutils.Vector(x)
        # inside: an odd number of skin crossings straight up and straight down (the anim check's test; the nearest
        # face's normal misjudges points by a crease)
        ins = _odd(bvh, xv, _UP) and _odd(bvh, xv, -_UP)
        dep[j] = hit[3] if ins else -hit[3]
        nor[j] = n if np.dot(x - np.array(hit[0]), n) * (1 if not ins else -1) >= 0 else -n
    return dep, nor, posed


def _subtree(root):
    out = {root}
    grow = True
    while grow:
        grow = False
        for b, (_, _, par) in BONES.items():
            if par in out and b not in out:
                out.add(b)
                grow = True
    return out


def _bisect(apply, metric, hi, tol, steps=9):
    """The smallest amount in [0, hi] whose metric is <= tol (apply(amount) poses it); continuous in the pose, so a
    clip that runs into the body comes out of it smoothly instead of flicking between fixes."""
    if metric(apply(hi)) > tol:   # can't clear it within hi: all of hi (hi itself follows the need, so no jumps)
        return hi
    lo = 0.0
    for _ in range(steps):
        mid = 0.5 * (lo + hi)
        if metric(apply(mid)) <= tol:
            hi = mid
        else:
            lo = mid
    apply(hi)
    return hi


COLLIDE_CLIPS = ("Takeoff", "Flap", "Glide", "Bound", "Land", "Sleep")   # (Preen: the bill working through the wing
# made every fix a jolt of the wrist feathers; left as it was)


def _tail_out(R, H, D):
    samples, allowed_all, tol = BODY_COL["samples"], BODY_COL["allowed"], BODY_COL["tol"]
    tfs = [b for b in samples if b.startswith("tf.") and b in R]
    if not tfs:
        return
    cap = 0.03 * SP["lengthCm"] / 100 / S
    total = 0.0
    dirs = {b: nrm(R[b] @ (BONES[b][1] - BONES[b][0])) for b in tfs}
    for _ in range(3):   # (the skin is not square to the feathers: what one step leaves, the next takes)
        need = max(float(np.max(_depths(R, H, b, samples[b])[0] - allowed_all[b])) for b in tfs)
        step = min(max(0.0, need - tol * 0.5), cap - total)
        if step <= 0.0:
            break
        total += step
        for b in tfs:
            H[b] = H[b] + dirs[b] * step
    if total > 0.0:
        for b in tfs:
            D[b] = lambda p, Rw=R[b], head=H[b], h0=BONES[b][0]: head + Rw @ (np.asarray(p) - h0)
    BODY_COL.setdefault("tail_out", {})[BODY_COL.get("key", ("", -1))] = total


HEAD_OUT_CLIPS = {"Sleep": 0.025, "Preen": 0.004}   # clip: how deep the head may stay (x length; preening: a guard between the
# solved reaches, the bill may touch the skin)


def _head_out(R, H, D):
    """The head lifted off the trunk's skin it was turned back into (Sleep): moved as a whole (head, jaw, eyes) toward the skin from the pressed-in points by the deepest
    point's depth, found again up to five times; continuous in the
    pose (a max of depths, a weighted mean of normals), never more than 6% of the bird's length."""
    from mathutils.bvhtree import BVHTree
    pts = BODY_COL.get("head_pts")
    if pts is None or not len(pts) or not BODY_COL.get("trunk"):
        return
    out = BODY_COL["skin_now"]
    polys = [BODY_COL["polys"][k] for k in BODY_COL["trunk"]]
    bvh = BVHTree.FromPolygons([mathutils.Vector(v) for v in out], polys, all_triangles=False)
    hb = [b for b in ("head", "jaw", "eye_l", "eye_r") if b in R]
    h_skin = H["head"].copy()   # (where the head was when the skin was posed)
    # (asleep up to 20% of the length: the head out of the shoulder and then right up onto the folded wing it lies on;
    # at 10% a gull's face stayed 22 mm down among the coverts)
    sleeping = BODY_COL.get("key", ("", -1))[0] == "Sleep"
    cap = float(os.environ.get("BB_HEAD_CAP", 0.2 if sleeping else 0.1)) * SP["lengthCm"] / 100 / S
    # (asleep the face stays tucked in the scapulars, ~2.5% of the bird's length deep: lifted right out, the head lay
    # on the folded wing with the tertials through it; preening, the bill stays at the feathers' roots)
    allow = HEAD_OUT_CLIPS.get(BODY_COL.get("key", ("", -1))[0], 0.0) * SP["lengthCm"] / 100 / S
    total = 0.0
    tol = BODY_COL["tol"]
    for _ in range(5):
        posed = H["head"] + (pts - BONES["head"][0]) @ R["head"].T
        acc, deep = np.zeros(3), 0.0
        for x in posed:
            xv = mathutils.Vector(x)
            hit = bvh.find_nearest(xv)
            if hit[0] is None or hit[3] < 1e-7:
                continue
            if not (_odd(bvh, xv, _UP) and _odd(bvh, xv, -_UP)):
                continue
            acc += hit[3] * nrm(np.array(hit[0]) - x)   # (inside: out is toward the nearest skin)
            deep = max(deep, hit[3])
        step = min(max(0.0, deep - allow - tol * 0.5), cap - total)
        if step <= 0.0 or np.linalg.norm(acc) < 1e-12:
            break
        dirn = nrm(acc)
        total += step
        for b in hb:
            H[b] = H[b] + dirn * step
    # ... and onto the folded wing, not through it: lifted out of the shoulder the head lay where the wing lies on it,
    # the outer secondaries through the head. Up (the body's up) by as much as the deepest wing point under the head's
    # bottom needs to clear it (how far straight down from it the head's underside is)
    hpolys = BODY_COL.get("head_polys") if BODY_COL.get("key", ("", -1))[0] == "Sleep" else None   # (preening, the bill is meant to be in the wing)
    if hpolys:
        upv = R["body"] @ V(0, 1, 0)
        hverts = out.copy()
        rest_h, Rh = h_skin, R["head"]
        hbvh = None
        lift = 0.0
        for _ in range(int(os.environ.get("BB_HEAD_LIFTS", 4))):   # (found again: the wing under the head moves with it)
            ctr = H["head"] + (BODY_COL["head_c"] - BONES["head"][0]) @ Rh.T
            # the head skin where the head now is (moved rigidly with the head bone from its skinned place)
            hv = hverts + (H["head"] - rest_h)
            hbvh = BVHTree.FromPolygons([mathutils.Vector(v) for v in hv], hpolys, all_triangles=False)
            need = 0.0
            for b, pts in BODY_COL["samples"].items():
                if b not in R or not b.startswith(("s", "p")) or b.startswith("primaries"):
                    continue
                posed = H[b] + (pts - BONES[b][0]) @ R[b].T
                near = np.linalg.norm(posed - ctr, axis=1) < BODY_COL["head_r"]
                for x in posed[near]:
                    xv = mathutils.Vector(x)
                    dn = hbvh.ray_cast(xv, mathutils.Vector(-upv))
                    if dn[0] is None or np.dot(np.array(dn[1]) * BODY_COL["sign"], -upv) <= 0:
                        continue
                    upc = hbvh.ray_cast(xv, mathutils.Vector(upv))
                    if upc[0] is None or np.dot(np.array(upc[1]) * BODY_COL["sign"], upv) <= 0:
                        continue
                    need = max(need, dn[3])
            if os.environ.get("BB_HEAD_DEBUG"):
                print("HEADOUT", BODY_COL.get("key"), "total", round(total * S * 1000, 1), "need", round(need * S * 1000, 1), "r", round(BODY_COL["head_r"] * S * 1000, 1))
            step = min(max(0.0, need - tol * 0.5), cap - total)
            if step <= 0.0:
                break
            total += step
            lift += step
            for b in hb:
                H[b] = H[b] + upv * step
    if total > 0.0:
        for b in hb:
            D[b] = lambda p, Rw=R[b], head=H[b], h0=BONES[b][0]: head + Rw @ (np.asarray(p) - h0)
    BODY_COL.setdefault("head_out", {})[BODY_COL.get("key", ("", -1))] = total
    if os.environ.get("BB_HEAD_DEBUG") == BODY_COL.get("key", ("", -1))[0]:
        print("HEADOUT", BODY_COL.get("key"), "moved mm", round(total * S * 1000, 1))


def body_collide(R, H, D, P=None):
    """Two passes, each a single continuous amount along a direction that is itself a weighted mean (no jumps when
    another point becomes the deepest): 1) the whole wing shifted off the skin along the pressed-in points' normals
    (or the tail turned up about its base) for points near the feather roots; 2) each feather turned about its root,
    away from the skin, for what lies further out."""
    if not BODY_COL.get("on"):
        return
    clip_ = BODY_COL.get("key", ("", -1))[0]
    if not clip_:
        return
    BODY_COL["skip_head"] = clip_ == "Preen"   # the bill is meant to be in the wing
    BODY_COL["P"] = P or {}
    _skin(R, H)
    # the tail feathers slid out of the rump, in every clip: the body fluffed, crouched or pitched against the tail, the
    # legs tucked for flight, the tail closed out of its perched roof, all carried the rump skin back over the roots
    # (up to 17 mm in an eagle's or an albatross's flight). One amount for the whole fan along each feather's own way
    # back, the deepest point's excess over its depth at rest: a max of continuous depths, no search and no turning,
    # so no flicking from frame to frame (turning the tail about its base did flick)
    _tail_out(R, H, D)
    if clip_ in HEAD_OUT_CLIPS:
        _head_out(R, H, D)
        # asleep the wing keeps off the trunk alone: the head is laid on the wing by _head_out (pushed off the head too, or
        # skipped wherever the head's skin was nearest, the feathers under it flicked from frame to frame)
        from mathutils.bvhtree import BVHTree
        BODY_COL["bvh"] = BVHTree.FromPolygons([mathutils.Vector(v) for v in BODY_COL["skin_now"]],
                                               [BODY_COL["polys"][k] for k in BODY_COL["trunk"]], all_triangles=False)
    # where wings and tertials swing against the body (flight), and sleep, which presses a folded wing into it;
    # on the ground the fixes cost more in jolts (a breath or a step toggling them) than the few mm they save
    if clip_ not in COLLIDE_CLIPS:
        return
    tol = BODY_COL["tol"]
    samples, allowed_all = BODY_COL["samples"], BODY_COL["allowed"]
    if "groups" not in BODY_COL:
        BODY_COL["groups"] = []
        # (not the tail: its central feathers sit between the tail coverts in the rump, and every attempt to keep them
        # out flicked them from frame to frame; a few mm of tail root in the rump is hidden by the coverts)
        for root in ("humerus.L", "humerus.R"):
            sub = _subtree(root)
            BODY_COL["groups"].append((root, sub, [b for b in samples if b in sub]))
    blen = {b: np.linalg.norm(BONES[b][1] - BONES[b][0]) for b in samples}
    near = {b: np.linalg.norm(samples[b] - BONES[b][0], axis=1) <= 0.25 * blen[b] for b in samples}
    BODY_COL["h_rest"] = {r: H[r].copy() for r, _s, _l in BODY_COL["groups"]}
    for root, sub, leaves in BODY_COL["groups"] * 3:   # (three rounds: the direction is found again each time)
        if not leaves:
            continue
        got = [(b, *_depths(R, H, b, samples[b])) for b in leaves]
        acc, lev, wsum, m0 = np.zeros(3), np.zeros(3), 0.0, -1.0
        for b, dep, nor, posed in got:
            e = np.where(near[b], dep - allowed_all[b], -1.0)
            m0 = max(m0, float(e.max()))
            w_ = np.clip(e - tol * 0.5, 0.0, None)
            acc += (w_[:, None] * nor).sum(axis=0)
            lev += (w_[:, None] * (posed - H[root])).sum(axis=0)
            wsum += float(w_.sum())
        if m0 <= tol or wsum <= 0 or np.linalg.norm(acc) < 1e-12:
            continue
        dirn = nrm(acc)
        old = {x: (R[x].copy(), H[x].copy()) for x in sub}
        o = H[root].copy()
        if root == "tail":
            ax = np.cross(lev / wsum, dirn)
            if np.linalg.norm(ax) < 1e-9:
                continue

            def apply(a, ax=ax):
                Q = rot_axis(ax, a)
                for x in sub:
                    R[x] = Q @ old[x][0]
                    H[x] = o + Q @ (old[x][1] - o)
                return a
            hi = 0.5
        else:
            def apply(a):
                for x in sub:
                    R[x], H[x] = old[x][0], old[x][1] + dirn * a
                return a
            # (at most 4% of the bird's length in all: further off, a wing held away from the body reads worse than
            # a wrist sunk in the fluffed breast)
            hi = min(m0 * 3.0 + tol, max(0.0, 0.04 * SP["lengthCm"] / 100 / S - float(np.linalg.norm(H[root] - BODY_COL["h_rest"][root]))))

        # only what is near trouble now can be in trouble after a move this small
        cand = {}
        for b, dep, _n, _p in got:
            e = dep - allowed_all[b]
            keep = near[b] & (e > (-(hi + 4 * tol) if root != "tail" else -1e9))
            if keep.any():
                cand[b] = keep

        def metric(_):
            return max(float(np.max(_depths(R, H, bb, samples[bb][k])[0] - allowed_all[bb][k])) for bb, k in cand.items())
        _bisect(apply, metric, hi, tol)
        for x in sub:
            h0 = BONES[x][0]
            D[x] = lambda p, Rw=R[x], head=H[x], h0=h0: head + Rw @ (np.asarray(p) - h0)
    for b, pts in list(samples.items()) * 2:   # (twice: the axis found again)
        if b not in R or b.startswith("tf."):
            continue
        allowed = allowed_all[b]
        far = ~near[b]
        if not far.any():
            continue
        dep, nor, posed = _depths(R, H, b, pts)
        ex = np.where(far, dep - allowed, -1.0)
        if ex.max() <= tol:
            continue
        w_ = np.clip(ex - tol * 0.5, 0.0, None)[:, None]
        ax = (w_ * np.cross(posed - H[b], nor)).sum(axis=0)
        if np.linalg.norm(ax) < 1e-12:
            continue
        R0 = R[b].copy()
        # the most it may turn: what the deepest point needs, twice over (grows with the need: continuous)
        k = int(np.argmax(ex))
        hi = min(0.6, 2.0 * math.asin(min(1.0, (ex[k] + tol) / max(np.linalg.norm(posed[k] - H[b]), 1e-6))))

        def apply(a, ax=ax, R0=R0, b=b):
            R[b] = rot_axis(ax, a) @ R0
            return a

        def metric(_, b=b, pts=pts, far=far, allowed=allowed):
            return float(np.max(np.where(far, _depths(R, H, b, pts)[0] - allowed, -1.0)))
        _bisect(apply, metric, hi, tol)
        h0 = BONES[b][0]
        D[b] = lambda p, Rw=R[b], head=H[b], h0=h0: head + Rw @ (np.asarray(p) - h0)


SWAGGER = SPECIES in ("Rook", "HoodedCrow", "CarrionCrow", "Jackdaw", "Raven")   # walking corvids

# how far the outer primaries part when spread (slots): the emargination of the species' primaries; a heron's rounded
# hand is slotted without a deep notch
SLOT = max(M.get("feather_shapes", {}).get("primary", {}).get("emarg", 0.0), {"GreyHeron": 0.3}.get(SPECIES, 0.0))


def solve_pose(P):
    R, H, D = {}, {}, {}

    def deform(b, Rw, head=None):
        h0 = BONES[b][0]
        par = BONES[b][2]
        if head is None:
            head = D[par](h0) if par else h0
        R[b], H[b] = Rw, head
        D[b] = lambda p, Rw=Rw, head=head, h0=h0: head + Rw @ (np.asarray(p) - h0)

    deform("root", np.eye(3))
    Rb = nose_up(P.get("pitch", 0.0)) @ rz(math.radians(P.get("roll", 0.0))) @ ry(math.radians(P.get("bodyyaw", 0.0)))
    deform("body", Rb, head=BONES["body"][0] + V(0, P.get("lift", 0.0), P.get("fwd", 0.0)))
    yaw = math.radians(P.get("yaw", 0.0))
    # the neck's bend is shared along the chain; neck_s curls it into an S (back at the base, forward above)
    n = len(NECKS)
    curl = [0.0] if n == 1 else ([-1.0, 1.0] if n == 2 else [-1.0, 2.0, -1.0])
    Rn = Rb
    for j, nm in enumerate(NECKS):
        # (nyaw: the neck's own sideways bend, deg; by default 45% of the head's turn)
        Rn = Rn @ ry(math.radians(P["nyaw"]) / n if "nyaw" in P else yaw * 0.45 / n) @ nose_up(P.get("neck", 0.0) / n + P.get("neck_s", M["neck_s"]) * curl[j])
        deform(nm, Rn)
    hd = D[NECKS[-1]](BONES["head"][0]) + Rb @ V(0, P.get("headup", 0.0), P.get("headfwd", 0.0))
    deform("head", Rb @ ry(yaw) @ nose_up(P.get("head", 0.0)) @ rz(math.radians(P.get("tilt", 0.0))), head=hd)
    deform("jaw", R["head"] @ nose_up(-P.get("gape", 0.0)))
    deform("eye_l", R["head"])
    deform("eye_r", R["head"])
    Rt = Rb @ nose_up(P.get("tailpitch", 0.0)) @ ry(math.radians(P.get("tailyaw", 0.0)))
    deform("tail", Rt)
    spread = P.get("tailspread", 0.0)
    for k in range(TF_N):
        for side, sx in (("L", 1), ("R", -1)):
            roof = P.get("tailroof", 0.0) * max(0.0, 1.0 - spread)
            deform(f"tf.{side}.{k + 1}", Rt @ ry(-sx * math.radians(spread * (k + 0.5) * 3.2 * M["tail_fan"])) @ rz(-sx * math.radians(roof * (k + 0.5) * 6.5)))
    for side, sx in (("L", 1), ("R", -1)):
        f = P.get(f"fold{side}", P.get("fold", 1.0))
        el = math.radians(P.get(f"elev{side}", P.get("elev", 0.0)))
        sw = math.radians(P.get("sweep", 0.0))
        tw = math.radians(P.get("twist", 0.0))
        tg = wing_targets(f)
        G = rz(el) @ ry(sw) @ rx(tw)
        Ghand = rx(math.radians(P.get("handtwist", 0.0))) @ ry(math.radians(P.get("handsweep", 0.0))) @ rz(math.radians(P.get("handelev", 0.0)))
        Mx = np.diag([sx, 1, 1])
        for b in ["humerus", "forearm", "hand", "primaries"] + [f"p{i + 1}" for i in range(P_N)] + [f"s{i + 1}" for i in range(S_TOTAL)]:
            d0, u0, d1, u1 = tg[b]
            Rl = G @ frame_map(d0, u0, d1, u1)
            if (b.startswith("p") and b != "primaries") or b == "hand":
                Rl = G @ Ghand @ frame_map(d0, u0, d1, u1)
                if b.startswith("p") and P.get("fingers", 0.0):  # spread the primaries (soaring "fingers")
                    i = int(b[1:]) - 1
                    # slotted hands (emarginated outer primaries): the outer few part further, so their narrowed tips
                    # stand apart as separate fingers with sky between them
                    slot = SLOT * 7.0 * max(0, i - (P_N - 6))
                    Rl = Rl @ ry(math.radians(P["fingers"] * ((i - (P_N - 1) * 0.6) * 1.2 + slot) * (1 - f)))
            Rl = Mx @ Rl @ Mx
            deform(f"{b}.{side}", Rb @ Rl)
    perch = min(1.0, max(0.0, P.get("perch", 1.0)))
    tuck = P.get("tuck", 0.0)
    reach = math.radians(P.get("reach", 0.0))

    def rest_off(b, par):
        return BONES[b][0] - BONES[par][0]

    def legs_stand(side, Rth, knee):
        """Feet on the ground (IK): (rotation, head) per leg bone."""
        hip, k0, a0, f0 = LEG[side]
        a_len, b_len = np.linalg.norm(a0 - k0), np.linalg.norm(f0 - a0)
        step = P.get(f"step{side}", 0.0)        # foot forward (+) / back (-), template m
        raise_ = P.get(f"raise{side}", 0.0)     # foot lift
        foot = f0 + V(0, raise_, step) + V(0, 0, P.get("feetfwd", 0.0))
        ankle = two_bone(knee, foot, a_len, b_len, Rb @ V(0, -0.2, -1))
        foot = ankle + nrm(foot - ankle) * b_len   # out of reach (the body sprung up): the leg hangs straight toward it
        out = {f"shin.{side}": (rot_between(BONES[f"shin.{side}"][1] - BONES[f"shin.{side}"][0], ankle - knee), knee),
               f"tarsus.{side}": (rot_between(BONES[f"tarsus.{side}"][1] - BONES[f"tarsus.{side}"][0], foot - ankle), ankle)}
        curl = math.radians(P.get(f"curl{side}", 0.0))
        out[f"toes.{side}"] = (rx(curl) @ rx(math.radians(P.get("toepitch", 0.0))), foot)
        out[f"hallux.{side}"] = (rx(-curl * 0.5), foot)
        return out

    def legs_fly(side, Rth, knee):
        # songbirds fold the feet forward under the belly; long-legged birds (fly_trail) stretch them back past the tail
        trail = M["fly_trail"] * tuck
        Rsh = Rb @ nose_up(-30 * tuck * (1 - trail) - 80 * trail)
        ank = knee + Rsh @ rest_off(f"tarsus.{side}", f"shin.{side}")
        Rtar = Rb @ rx(math.radians(-66 * tuck * (1 - trail) + 92 * trail) + reach)
        ft = ank + Rtar @ rest_off(f"toes.{side}", f"tarsus.{side}")
        # raptors (fly_clench) close the feet into a fist under the tail coverts instead of a heron's straight toes
        clench = M.get("fly_clench", 0.0) * tuck
        curl = math.radians(P.get(f"curl{side}", 0.0))
        return {f"shin.{side}": (Rsh, knee), f"tarsus.{side}": (Rtar, ank),
                f"toes.{side}": (Rtar @ rx(math.radians(70 * tuck * (1 - trail) + 88 * trail + 75 * clench) + curl), ft),
                f"hallux.{side}": (Rtar @ rx(math.radians(-40 * tuck * (1 - trail) - 122 * trail + 30 * clench) - curl * 0.5), ft)}

    def qblend(Ra, Rb_, t):
        qa = mathutils.Matrix(Ra.tolist()).to_quaternion()
        qb = mathutils.Matrix(Rb_.tolist()).to_quaternion()
        return np.array(qa.slerp(qb, t).to_matrix())

    for side, sx in (("L", 1), ("R", -1)):
        deform(f"thigh.{side}", Rb @ nose_up(-25 * tuck))
        knee = H[f"thigh.{side}"] + R[f"thigh.{side}"] @ (BONES[f"shin.{side}"][0] - BONES[f"thigh.{side}"][0])
        # standing and flying legs blend (a hard switch at perch 0.5 was a one-frame pop in Hop, Takeoff and Land)
        st = legs_stand(side, None, knee) if perch > 0.0 else None
        fl = legs_fly(side, None, knee) if perch < 1.0 else None
        w = ease(perch)
        for bn in (f"shin.{side}", f"tarsus.{side}", f"toes.{side}", f"hallux.{side}"):
            if st is None:
                Rr, hh = fl[bn]
            elif fl is None:
                Rr, hh = st[bn]
            else:
                Rr, hh = qblend(fl[bn][0], st[bn][0], w), fl[bn][1] * (1 - w) + st[bn][1] * w
            deform(bn, Rr, head=hh)
        if st is not None and fl is not None:   # keep the toes on the blended tarsus' end
            th, tR = H[f"tarsus.{side}"], R[f"tarsus.{side}"]
            tip = th + tR @ (BONES[f"tarsus.{side}"][1] - BONES[f"tarsus.{side}"][0])
            for bn in (f"toes.{side}", f"hallux.{side}"):
                deform(bn, R[bn], head=tip)
    for side in ("L", "R"):
        deform(f"toetip.{side}", R[f"toes.{side}"])
        deform(f"halluxtip.{side}", R[f"hallux.{side}"])
    body_collide(R, H, D, P)   # (last: the skin under the feathers follows the legs too)
    return R, H, P.get("breath", 0.0), P.get("fluffup", 0.0)


def apply_pose(arm, P, frame, prev):
    R, H, breath, fluff = solve_pose(P)
    rest = {b.name: np.array(b.matrix_local) for b in arm.data.bones}
    Dm = {}
    for b in BONES:
        T = np.eye(4)
        T[:3, :3] = R[b]
        T[:3, 3] = (H[b] - R[b] @ BONES[b][0]) * S
        Dm[b] = TB @ T @ TB_INV
    for b in BONES:
        pb = arm.pose.bones[b]
        par = BONES[b][2]
        Dp = Dm[par] if par else np.eye(4)
        basis = np.linalg.inv(rest[b]) @ np.linalg.inv(Dp) @ Dm[b] @ rest[b]
        loc, q, sc = mathutils.Matrix(basis.tolist()).decompose()
        if b in prev and prev[b].dot(q) < 0:
            q.negate()
        prev[b] = q.copy()
        pb.location = loc
        pb.rotation_quaternion = q
        pb.keyframe_insert("location", frame=frame)
        pb.keyframe_insert("rotation_quaternion", frame=frame)
        if b == "body":
            s = 1 + fluff
            pb.scale = (s * (1 + breath * 0.3), s * (1 + breath * 0.6), s * (1 + breath))  # blender x = forward
            pb.keyframe_insert("scale", frame=frame)


def mixp(a, b, t):
    out = dict(a)
    for k in set(a) | set(b):
        va, vb = a.get(k, 0.0), b.get(k, 0.0)
        out[k] = va + (vb - va) * t
    return out


def ease(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3 - 2 * t)


PERCH = dict(lift=-M["perch_low"], tailroof=1.0, pitch=M["perch_pitch"], neck=M["perch_neck"], neck_s=M["neck_s"], head=M["perch_head"], fold=1.0, perch=1.0, tailpitch=M["perch_tail"], tailspread=0.0)
# (herons fly with the neck drawn back into an S: fly_neck / fly_neck_s / fly_head, legs trailing: fly_trail)
# long-necked birds that don't fold it (swan, cormorant) fly with the neck stretched straight out ahead
FLY_NECK_S = M["fly_neck_s"] if M["fly_neck_s"] is not None else (0.0 if M["neck"] >= 3.0 else M["neck_s"])
FLIGHT = dict(pitch=0, neck=M["fly_neck"], neck_s=FLY_NECK_S, head=M["fly_head"], fold=0.0, perch=0.0, tuck=1.0, tailpitch=0, tailspread=0.0)
FS = SP["flight"]
FLAP = {  # amplitude (deg), offset, upstroke fold, hand flick
    "Flapping": (52, -8, 0.38, -14), "Bounding": (62, -4, 0.55, -22), "Undulating": (54, -6, 0.42, -16),
    "Clapping": (64, 2, 0.30, -10), "Soaring": (40, -6, 0.32, -10), "Flicker": (34, -10, 0.18, -26),
}[FS]
TWO_PI = 2 * math.pi
SIZE = SP["lengthCm"]
# how fast the head jumps from one look to the next (s): a tit's saccade is a blink, a heron's a slow turn
SACCADE = 0.035 if SIZE < 20 else (0.06 if SIZE < 35 else (0.10 if SIZE < 65 else 0.16))
BREATH_HZ = 2.2 if SIZE < 20 else (1.4 if SIZE < 35 else (0.9 if SIZE < 65 else 0.55))


def wave(t, k, ph=0.0):
    """A loop-safe sine: k whole cycles over the clip."""
    return math.sin(TWO_PI * (k * t + ph))


def cycles(hz, seconds):
    """Whole cycles of a rate over a loop (at least one), so the loop closes."""
    return max(1, int(round(hz * seconds)))


def flap_pose(ph):
    """One wingbeat, phase 0 = wings at the top. Downstroke 0..0.5: the arm sweeps forward and down, the wing pronated
    (leading edge down), fully spread; upstroke 0.5..1: the wrist flexes, the hand sweeps back and the primaries part
    (they let the air through), the arm swings back: the tip draws a figure-eight seen from the side. The body rises on
    the downstroke and sinks on the upstroke (counter to the wings); the head is held steady against it."""
    amp, off, upf, flick = FLAP
    f = TWO_PI * ph
    c = math.cos(f)
    p = dict(FLIGHT)
    p["elev"] = amp * c + off
    p["sweep"] = -9 * math.sin(f) + 4 * math.sin(2 * f) + M["glide_sweep"] * 0.3
    p["twist"] = 12 * math.sin(f)
    up_t = 0.0 if ph < 0.5 else math.sin(math.pi * (ph - 0.5) / 0.5) ** 1.5
    p["fold"] = upf * up_t
    p["handtwist"] = flick * up_t
    p["handsweep"] = 22 * up_t * (upf / 0.4)
    p["handelev"] = -6 * math.sin(f)              # the hand lags the arm: bent up on the downstroke, down on the upstroke
    p["fingers"] = M["fingers"] + 1.6 * up_t
    bob = 0.0028
    p["lift"] = -bob * c
    p["pitch"] = FLIGHT["pitch"] + 2.0 * math.sin(f)
    p["headup"] = bob * 0.7 * c                   # the head stays level while the body bobs
    p["head"] = FLIGHT["head"] - 2.0 * math.sin(f)
    p["tailspread"] = 0.55 + 0.2 * c
    p["tailpitch"] = 3 * math.sin(f)
    return p


GLIDE_S = 2.0


def glide_pose(t):
    """Gliding is never still: the wings trim one against the other (the bird rolls a little), the hands flex, the tail
    twists and fans, the head looks about. Every term is whole cycles over the 2 s loop; t = 0 is the plain glide."""
    base = dict(FLIGHT, elev=M["glide_elev"], sweep=M["glide_sweep"], handsweep=M["glide_hand"], twist=-2,
                tailspread=0.9 if FS not in ("Flicker",) else 0.3, fingers=M["fingers"], handelev=M["glide_handelev"])
    g = dict(base)
    trim = 1.8 * wave(t, 1) + 0.9 * wave(t, 3, 0.15)
    g["elevL"] = base["elev"] + 1.5 * wave(t, 2) + trim
    g["elevR"] = base["elev"] + 1.5 * wave(t, 2) - trim
    g["roll"] = 2.5 * wave(t, 1)
    g["sweep"] = base["sweep"] + 1.5 * wave(t, 2, 0.3)
    g["handelev"] = base["handelev"] + 1.5 * wave(t, 3)
    g["twist"] = -2 + 1.0 * wave(t, 2, 0.6)
    g["tailyaw"] = 3.0 * wave(t, 1, 0.25)
    g["tailspread"] = base["tailspread"] * (1 + 0.12 * wave(t, 2, 0.5))
    g["tailpitch"] = 2.0 * wave(t, 3, 0.4)
    g["yaw"] = 8 * wave(t, 1, 0.1) * abs(wave(t, 1, 0.1))
    g["head"] = FLIGHT["head"] + 1.5 * wave(t, 2)
    g["pitch"] = FLIGHT["pitch"] + 1.0 * wave(t, 1, 0.5)
    # t = 0 must be the plain glide pose (Land starts there, Unreal reads its legs at 0)
    return g


def make_action(arm, name, keys):
    act = bpy.data.actions.new(f"{name}")
    act.use_fake_user = True
    arm.animation_data_create()
    arm.animation_data.action = act
    prev = {}
    for fr, P in keys:
        BODY_COL["key"] = (name, fr)
        apply_pose(arm, P, fr, prev)
        if os.environ.get("BB_FRAME_DEBUG") == f"{name}:{fr}":
            R_, H_, _, _ = solve_pose(P)
            print("FRAMEDBG", name, fr, "head", np.round(C.to_blender(tuple(H_["head"] * S)), 4), "jaw tip",
                  np.round(C.to_blender(tuple((H_["jaw"] + R_["jaw"] @ (BONES["jaw"][1] - BONES["jaw"][0])) * S)), 4),
                  {k: (round(v, 3) if isinstance(v, float) else v) for k, v in P.items()})
    BODY_COL["key"] = ("", -1)
    try:
        for layer in act.layers:
            for strip in layer.strips:
                for cb in strip.channelbags:
                    for fc in cb.fcurves:
                        for kp in fc.keyframe_points:
                            kp.interpolation = "LINEAR"
    except AttributeError:
        for fc in act.fcurves:
            for kp in fc.keyframe_points:
                kp.interpolation = "LINEAR"
    act.frame_range = (keys[0][0], keys[-1][0])
    act.use_frame_range = True
    return act


def clip(arm, name, seconds, fn, step=1):
    """fn(t 0..1, frame) -> pose; keys every `step` frames at 30 fps."""
    n = max(2, int(round(seconds * FPS)))
    if os.environ.get("BB_ONLY") and name not in os.environ["BB_ONLY"].split(",") + ["Idle"]:   # (debugging: a stub)
        return make_action(arm, name, [(0, fn(0.0)), (n, fn(0.0))])
    keys = [(i, fn(i / n)) for i in list(range(0, n, step)) + [n]]
    return make_action(arm, name, keys)


def keyed(track, t):
    """Piecewise-eased value from [(t, v), ...]."""
    for (t0, a0), (t1, a1) in zip(track, track[1:]):
        if t0 <= t <= t1:
            return a0 + (a1 - a0) * ease((t - t0) / max(1e-6, t1 - t0))
    return track[-1][1]


def saccades(holds, t, seconds, dur=None):
    """Hold-and-jump track: [(t_start, value), ...] (t_start 0..1 ascending, the first at 0); each new value is reached
    in `dur` seconds (default: the species' saccade) and held. Loops: the value before t's first jump is the last one."""
    dur = (dur or SACCADE) / seconds
    v = holds[-1][1]
    for i, (ts, val) in enumerate(holds):
        prev = holds[i - 1][1] if i else holds[-1][1]
        if t >= ts:
            v = prev + (val - prev) * ease((t - ts) / dur)
    return v


def breath(t, seconds, amt=0.02):
    return amt * wave(t, cycles(BREATH_HZ, seconds))


def _nelder_mead(f, x0, step, iters=160, tol=1e-7):
    """A small Nelder-Mead (no scipy in Blender's python): minimises f from x0 with initial steps `step`."""
    n = len(x0)
    pts = [np.array(x0, float)] + [np.array(x0, float) + np.eye(n)[i] * step[i] for i in range(n)]
    val = [f(p) for p in pts]
    for _ in range(iters):
        order = np.argsort(val)
        pts, val = [pts[i] for i in order], [val[i] for i in order]
        if abs(val[-1] - val[0]) < tol:
            break
        c = np.mean(pts[:-1], axis=0)
        xr = c + (c - pts[-1])
        fr = f(xr)
        if fr < val[0]:
            xe = c + 2.0 * (c - pts[-1])
            fe = f(xe)
            pts[-1], val[-1] = (xe, fe) if fe < fr else (xr, fr)
        elif fr < val[-2]:
            pts[-1], val[-1] = xr, fr
        else:
            xc = c + 0.5 * (pts[-1] - c)
            fc = f(xc)
            if fc < val[-1]:
                pts[-1], val[-1] = xc, fc
            else:
                for i in range(1, n + 1):
                    pts[i] = pts[0] + 0.5 * (pts[i] - pts[0])
                    val[i] = f(pts[i])
    i = int(np.argmin(val))
    return pts[i], val[i]


PREEN = {}   # reach name -> solved pose (and the numbers), filled by preen_reaches(); "_arcs": (a, b) -> swing height
PREEN_SEQ = ("breast", "coverts", "underwing", "back")


def preen_swing(pa, pb, perch_p, o, u, Lt):
    """Preen's swing from reach pa to pb at u (0..1): o = ("arc", up, fwd): straight with the head carried off the body
    by (up, fwd) x the length at the middle; ("via", up, 0): back up to the perched pose (raised by up) and down again."""
    kind, up, fwd = o
    if kind == "via":
        P = mixp(pa, perch_p, ease(u * 2.0)) if u < 0.5 else mixp(perch_p, pb, ease(u * 2.0 - 1.0))
        arc = math.sin(math.pi * u)
    else:
        P = mixp(pa, pb, ease(u))
        arc = math.sin(math.pi * u)
    P["headup"] = P.get("headup", 0.0) + up * Lt * arc
    P["headfwd"] = P.get("headfwd", 0.0) + fwd * Lt * arc
    return P


def preen_full(p):
    return dict(p, foldL=p.get("foldL", p.get("fold", 1.0)), foldR=p.get("foldR", p.get("fold", 1.0)))
PREEN_X = ("yaw", "nyaw", "neck", "head", "tilt", "headup", "headfwd")
PREEN_SIG = (60.0, 60.0, 60.0, 60.0, 60.0, 0.03, 0.03)   # (x the length for the last two: the neck drawn out a little)


def preen_reaches():
    """Preen's reaches, solved per species: for each, the body and wing set as a bird holds them for it (the wing drooped
    for its coverts, lifted for the flank under it, the plumage raised) and a target on the plumage; then the head's
    turn, the neck's own bend and pitch, the head's pitch and tilt are searched so the bill tip lies on the target while
    no point of the head (the bill excepted) is inside the trunk's skin or has the wing's feathers through it. The neck
    curves round to the feathers instead of the head being turned back into the shoulder (round 3: up to 66 mm in)."""
    from mathutils.bvhtree import BVHTree
    PREEN.clear()
    if not BODY_COL.get("on") or BODY_COL.get("head_pts") is None or not len(BODY_COL["head_pts"]):
        return PREEN
    Lt = SP["lengthCm"] / 100 / S   # the bird's length, template units
    hp = BODY_COL.get("head_dense", BODY_COL["head_pts"])
    trunk_polys = [BODY_COL["polys"][k] for k in BODY_COL["trunk"]]
    zb = float(BONES["jaw"][0][2])
    bill = hp[:, 2] > zb + 0.15 * (float(BONES["jaw"][1][2]) - zb)
    skull = hp[~bill]
    hw_ = BODY_COL.get("head_dense_w", [{"head": 1.0}] * len(hp))
    sbones = sorted({b for w in hw_ for b in w})
    HW = np.array([[w.get(b, 0.0) for b in sbones] for w in hw_])
    billp = hp[bill][::2]
    bill_w = HW[bill][::2]

    def pose_pts(R, H, pts, Wt):
        out = np.zeros_like(pts)
        for j, b in enumerate(sbones):
            wj = Wt[:, j]
            if not wj.any():
                continue
            bb = b if b in R else "body"
            out += wj[:, None] * (H[bb] + (pts - BONES[bb][0]) @ R[bb].T)
        return out
    skull_w = HW[~bill]
    sc_ = skull.mean(axis=0)
    r_head = 0.85 * float(np.percentile(np.linalg.norm(skull - sc_, axis=1), 40))   # (the skull, inside its feathers)
    jaw_tip = BONES["jaw"][1]
    ws = {b: p for b, p in BODY_COL["samples"].items() if b.endswith(".L") and b[0] in "ps"}
    # body and wing per reach (left side), and where on the plumage the bill goes (a direction from the body's centre
    # in the body's frame: x left, y up, z forward; or "wing": the folded wing's coverts)
    base = dict(PERCH, fluffup=0.035, tailyaw=8.0, tailspread=0.3)
    reaches = {
        "breast": (dict(base, roll=-2.0, pitch=PERCH["pitch"] - 4), V(0.45, -0.45, 0.75), dict(yaw=25.0, nyaw=10.0, neck=-30.0, head=-55.0, tilt=10.0)),
        "coverts": (dict(base, roll=-6.0, elevL=10.0, foldL=0.9), "wing", dict(yaw=120.0, nyaw=60.0, neck=-5.0, head=-20.0, tilt=25.0)),
        "underwing": (dict(base, roll=-7.0, elevL=34.0, foldL=0.72), V(1.0, -0.15, 0.15), dict(yaw=95.0, nyaw=45.0, neck=-28.0, head=-35.0, tilt=40.0)),
        "back": (dict(base, roll=-3.0, elevL=6.0, foldL=0.95), V(0.6, 1.0, -0.3), dict(yaw=160.0, nyaw=75.0, neck=5.0, head=-20.0, tilt=20.0)),
    }
    for name, (body, where, x0) in reaches.items():
        on = BODY_COL["on"]
        BODY_COL["on"] = False
        R0, H0, _, _ = solve_pose(dict(body, **x0))
        BODY_COL["on"] = on
        _skin(R0, H0)
        skin = BODY_COL["skin_now"]
        bvh = BVHTree.FromPolygons([mathutils.Vector(v) for v in skin], [BODY_COL["polys"][k] for k in BODY_COL["trunk"]], all_triangles=False)
        ctr = H0["body"] + R0["body"] @ (0.5 * (BONES["body"][1] - BONES["body"][0]))
        Rb_inv = R0["body"].T
        if isinstance(where, str):   # the folded wing's coverts: the outer, upper face of the folded wing over the forearm
            pts = []
            for b, p in ws.items():
                if b.startswith(("s", "p")):
                    pts.append(H0[b] + (p - BONES[b][0]) @ R0[b].T)
            pts = np.concatenate(pts)
            fa, fb = H0["forearm.L"], H0["hand.L"]
            u = np.clip(((pts - fa) @ (fb - fa)) / max(np.dot(fb - fa, fb - fa), 1e-12), -1, 2)
            side_up = R0["body"] @ nrm(V(1.0, 0.8, 0.0))
            sel = (u > -0.3) & (u < 1.3)
            pts = pts[sel] if sel.sum() > 8 else pts
            hgt = pts @ side_up
            cand = pts[hgt >= np.percentile(hgt, 60)] + side_up * 0.004 * Lt
        else:   # a patch of the trunk's skin round a direction from the body's centre (a 35 deg cone), lifted into the plumage
            used = sorted({k_ for f_ in (BODY_COL["polys"][k] for k in BODY_COL["trunk"]) for k_ in f_})
            sp = skin[used]
            dloc = (sp - ctr) @ Rb_inv.T
            dn = dloc / np.maximum(np.linalg.norm(dloc, axis=1)[:, None], 1e-9)
            sel = dn @ nrm(where) > math.cos(math.radians(35))
            if sel.sum() < 4:
                continue
            nn = []
            for q in sp[sel]:
                h_ = bvh.find_nearest(mathutils.Vector(q))
                n_ = np.array(h_[1]) * BODY_COL["sign"]
                nn.append(n_)
            cand = sp[sel] + np.array(nn) * 0.012 * Lt   # into the plumage, not the skin (a feather layer ~1% of the length)
        wpts = np.concatenate([H0[b] + (p - BONES[b][0]) @ R0[b].T for b, p in ws.items()]) if ws else np.zeros((0, 3))

        margin, bill_allow = 0.006 * Lt, -0.001 * Lt

        def pose_of(x, gape=0.0):
            return dict(body, gape=gape, **{k: float(v) for k, v in zip(PREEN_X, x)})

        def cost(x, detail=False):
            P = pose_of(x, gape=7.0)
            on = BODY_COL["on"]
            BODY_COL["on"] = False
            R, H, _, _ = solve_pose(P)
            BODY_COL["on"] = on
            # the trunk's skin in this pose (the shoulder's skin is partly the neck's: it turns with it)
            _skin(R, H)
            bvh = BVHTree.FromPolygons([mathutils.Vector(v) for v in BODY_COL["skin_now"]], trunk_polys, all_triangles=False)
            tip = H["jaw"] + R["jaw"] @ (jaw_tip - BONES["jaw"][0])
            sk = pose_pts(R, H, skull, skull_w)
            deep = 0.0
            pen = 0.0
            for q in sk:
                qv = mathutils.Vector(q)
                h = bvh.find_nearest(qv)
                if h[0] is None:
                    continue
                if _odd(bvh, qv, _UP) and _odd(bvh, qv, -_UP):   # inside the trunk's skin (ray parity, as the check)
                    e = h[3] + margin
                    deep = max(deep, h[3])
                else:   # outside: closer than ~0.6% of the length still costs (room for the nibbling)
                    e = max(0.0, margin - h[3])
                pen += e * e
            # the bill's tip may work in the plumage down to the skin, not into the body (with the bill open)
            for q in pose_pts(R, H, billp, bill_w):
                qv = mathutils.Vector(q)
                h = bvh.find_nearest(qv)
                if h[0] is not None and _odd(bvh, qv, _UP) and _odd(bvh, qv, -_UP) and h[3] > bill_allow:
                    pen += (h[3] - bill_allow + 0.001 * Lt) ** 2
                    deep = max(deep, 0.0)
            c_ = H["head"] + (sc_ - BONES["head"][0]) @ R["head"].T
            dw = np.linalg.norm(wpts - c_, axis=1) if len(wpts) else np.zeros(0)
            wp = float(np.sum(np.clip(r_head - dw, 0, None) ** 2))
            miss = float(np.min(np.linalg.norm(cand - tip, axis=1)))
            reg = sum(((a - x0.get(k, 0.0)) / (sg * (Lt if k.startswith("head") and k != "head" else 1.0))) ** 2 for a, k, sg in zip(x, PREEN_X, PREEN_SIG))
            f = (miss / (0.02 * Lt)) ** 2 + pen / (0.002 * Lt) ** 2 * 4.0 + wp / (0.002 * Lt) ** 2 + 0.05 * reg
            # (the neck can't wring: its own bend at most the head's turn, the head's tilt within 70 deg)
            f += max(0.0, abs(x[1]) - abs(x[0]) - 10.0) ** 2 * 0.01 + max(0.0, abs(x[4]) - 70.0) ** 2 * 0.01
            f += min(0.0, x[1] * math.copysign(1.0, x[0])) ** 2 * 0.01          # (the neck bends the way the head turns)
            if detail:
                return f, dict(miss_mm=round(miss * S * 1000, 1), skull_in_mm=round(deep * S * 1000, 1), wing_in_head=int(np.sum(dw < r_head)))
            return f
        best = None
        x_init = np.array([x0.get(k, 0.0) for k in PREEN_X], float)
        if os.environ.get("BB_PREEN_DEBUG"):
            print("PREENDBG", name, "init", cost(x_init, detail=True), "perch", cost(np.array([0.0, 0.0, PERCH["neck"], PERCH["head"], 0.0, 0.0, 0.0]), detail=True), "cand", len(cand), "Lt", round(Lt, 4), "r_head", round(r_head, 4), "nskull", len(skull))
        e_ = 0.01 * Lt
        # a coarse random search round the guess (the cost has many pockets: the head clear of the body one way or
        # another), then Nelder-Mead from the best few
        rng = np.random.default_rng(zlib.crc32((SPECIES + name).encode()))
        spread = np.array([45.0, 45.0, 35.0, 45.0, 35.0, 0.02 * Lt, 0.02 * Lt])
        trial = [x_init] + [x_init + rng.uniform(-1, 1, len(x_init)) * spread for _ in range(int(os.environ.get("BB_PREEN_N", 220)))]
        scored = sorted(((cost(x), k) for k, x in enumerate(trial)), key=lambda z: z[0])
        starts, seen = [], []
        for _f, k in scored:
            if all(np.linalg.norm((trial[k] - q)[:5]) > 25.0 for q in seen):
                starts.append(trial[k])
                seen.append(trial[k])
            if len(starts) >= 3:
                break
        for start in starts:
            xb, fb = _nelder_mead(cost, start, [15.0, 15.0, 12.0, 12.0, 12.0, e_, e_], iters=220)
            xb, fb = _nelder_mead(cost, xb, [5.0, 5.0, 4.0, 4.0, 4.0, e_ * 0.3, e_ * 0.3], iters=140)
            if best is None or fb < best[1]:
                best = (xb, fb)
        f, info = cost(best[0], detail=True)
        PREEN[name] = dict(pose=pose_of(best[0]), info=info, x=[round(float(v), 1) for v in best[0][:5]] + [round(float(v) / Lt, 3) for v in best[0][5:]])
        print("PREEN", SPECIES, name, PREEN[name]["x"], {k: (round(float(v), 2) if isinstance(v, (float, np.floating)) else v) for k, v in info.items()})
    # the swings between reaches: the head carried over in an arc off the body (up, up and forward, forward or up and
    # back), or lifted back to the perched pose on the way (a look round between two reaches), whichever keeps the
    # skull out of the trunk (and the bill out of it beyond the plumage) all the way with the least detour: the straight
    # blend of two reaches can pass through the shoulder
    def depth(P):
        on = BODY_COL["on"]
        BODY_COL["on"] = False
        R, H, _, _ = solve_pose(dict(P, gape=7.0))   # (the bill opens as it works)
        BODY_COL["on"] = on
        _skin(R, H)
        bvh = BVHTree.FromPolygons([mathutils.Vector(v) for v in BODY_COL["skin_now"]], trunk_polys, all_triangles=False)
        deep = 0.0
        for pts_, w_, allow in ((skull[::2], skull_w[::2], 0.0), (billp, bill_w, 0.0)):
            for q in pose_pts(R, H, pts_, w_):
                qv = mathutils.Vector(q)
                h = bvh.find_nearest(qv)
                if h[0] is not None and h[3] > allow and _odd(bvh, qv, _UP) and _odd(bvh, qv, -_UP):
                    deep = max(deep, h[3] - allow)
        return deep
    # a reach the species' neck can't make (the bill more than 12% of the length off its feathers: a sparrow's back) is
    # left out; its time goes to the others
    for n in list(PREEN_SEQ):
        if n in PREEN and PREEN[n]["info"]["miss_mm"] > 0.12 * SP["lengthCm"] * 10:
            print("PREEN", SPECIES, "reach", n, "left out: the bill", PREEN[n]["info"]["miss_mm"], "mm off")
            PREEN["_dropped"] = PREEN.get("_dropped", []) + [n]
            del PREEN[n]
    seq = ["perch"] + [n for n in PREEN_SEQ if n in PREEN] + ["perch"]
    arcs = {}
    perch_p = preen_full(dict(PERCH, nyaw=0.0, yaw=0.0, tilt=0.0))
    PREEN["_seq"] = seq[1:-1]
    if len(seq) >= 3:
        for a, b in zip(seq, seq[1:]):
            pa = perch_p if a == "perch" else preen_full(PREEN[a]["pose"])
            pb = perch_p if b == "perch" else preen_full(PREEN[b]["pose"])
            opts = [("arc", 0.0, 0.0)]
            for A in (0.015, 0.03, 0.05, 0.08):
                opts += [("arc", A, 0.0), ("arc", 0.7 * A, 0.7 * A), ("arc", 0.0, A), ("arc", 0.7 * A, -0.7 * A)]
            if "perch" not in (a, b):
                opts += [("via", 0.0, 0.0), ("via", 0.03, 0.0)]
            best_o = None
            for o in opts:
                worst = 0.0
                for u in (0.12, 0.25, 0.4, 0.5, 0.6, 0.75, 0.88):
                    P = preen_swing(pa, pb, perch_p, o, u, Lt)
                    worst = max(worst, depth(P))
                    if best_o is not None and worst >= best_o[1] - 1e-9:
                        break
                if best_o is None or worst < best_o[1] - 1e-9:
                    best_o = (o, worst)
                if worst <= 0.0005 * Lt:
                    break
            arcs[(a, b)] = best_o[0]
            print("PREEN", SPECIES, "swing", a, "->", b, best_o[0], "skull in", round(best_o[1] * S * 1000, 1), "mm")
    PREEN["_arcs"] = arcs
    BODY_COL["preen"] = PREEN
    if os.environ.get("BB_PREEN_DEBUG") == "exit":
        sys.exit(0)
    return PREEN


def build_actions(arm):
    acts = []
    small = SIZE < 22
    big = SIZE > 60

    # Idle: 4 s loop. Breathing at the species' rate, the head in saccades (one eye, then the other; a small bird's
    # jumps are quick and many, a big bird's few and slow), a tail flick, a wing settled into place, the weight shifting
    # from foot to foot. Frame 0 is the plain perched pose (Unreal folds the wings to it).
    if small:
        yaw = [(0, 0), (0.08, 28), (0.2, -12), (0.31, 34), (0.38, 10), (0.5, -30), (0.62, -8), (0.7, 22), (0.84, -20), (0.93, 0)]
        tilt = [(0, 0), (0.08, 14), (0.2, -6), (0.31, -12), (0.38, 6), (0.5, 12), (0.62, 0), (0.7, -10), (0.84, 8), (0.93, 0)]
    elif big:
        yaw = [(0, 0), (0.2, 22), (0.45, -16), (0.7, 0), (0.85, 8), (0.95, 0)]
        tilt = [(0, 0), (0.2, 6), (0.45, -5), (0.7, 0), (0.85, 0), (0.95, 0)]
    else:
        yaw = [(0, 0), (0.12, 30), (0.3, 8), (0.42, -26), (0.6, -36), (0.72, 0), (0.82, 18), (0.93, 0)]
        tilt = [(0, 0), (0.12, 12), (0.3, 0), (0.42, -10), (0.6, 14), (0.72, 0), (0.82, -6), (0.93, 0)]
    neck_t = [(0, 0), (0.3, 3), (0.62, -2), (0.93, 0)]

    def pumped(fn, seconds):
        """A wagtail pumps its tail whatever else it does: down-flicks at ~1.6 Hz, the body nodding a little against
        them (whole pumps over the clip, zero at both ends: loops close, one-shots start and end on their pose)."""
        if not M["tail_wag"]:
            return fn
        n = cycles(1.6, seconds)

        def f(t):
            p = fn(t)
            pump = max(0.0, math.sin(TWO_PI * n * t)) ** 1.5
            p["tailpitch"] = p.get("tailpitch", 0.0) + 15 * pump
            p["pitch"] = p.get("pitch", 0.0) - 1.5 * pump
            return p
        return f

    def idle(t):
        p = dict(PERCH)
        p["breath"] = breath(t, 4.0)
        p["yaw"] = saccades(yaw, t, 4.0)
        p["tilt"] = saccades(tilt, t, 4.0)
        p["neck"] = PERCH["neck"] + saccades(neck_t, t, 4.0)
        p["head"] = PERCH["head"] + 1.5 * wave(t, 2)
        flick = math.exp(-((t - 0.76) / 0.018) ** 2) * M["tail_flick"]
        p["tailpitch"] = PERCH["tailpitch"] + 16 * flick - 4 * math.exp(-((t - 0.73) / 0.02) ** 2) * M["tail_flick"]
        p["tailspread"] = 0.25 * flick
        if M["tail_wag"]:  # wagtail: the tail pumps all the time
            p["tailpitch"] = PERCH["tailpitch"] + 14 * max(0, math.sin(TWO_PI * t * 6))
        # the wing settled: lifted off the flank a hair and pressed back (the right one, the left later)
        sh = math.exp(-((t - 0.55) / 0.025) ** 2)
        sh2 = math.exp(-((t - 0.22) / 0.025) ** 2) * 0.6
        p["foldR"] = 1.0 - 0.06 * sh - 0.03 * flick
        p["foldL"] = 1.0 - 0.06 * sh2 - 0.03 * flick
        p["elevR"] = 3 * sh
        p["elevL"] = 3 * sh2
        # weight from foot to foot, slow
        p["roll"] = 1.5 * wave(t, 1, 0.25) - 1.5 * wave(0, 1, 0.25)
        p["lift"] = PERCH["lift"] - 0.0004 * (1 - math.cos(TWO_PI * t))
        p["fluffup"] = 0.006 * (1 - math.cos(TWO_PI * 2 * t))
        return p
    acts.append(clip(arm, "Idle", 4.0, idle))

    # Look: a quick string of saccades at something, one eye on it (head tilted), neck up a little, holding between
    look = [(0, 0), (0.06, 55), (0.24, 40), (0.36, -42), (0.5, -55), (0.62, 20), (0.78, 28), (0.88, 0)]
    look_tilt = [(0, 0), (0.06, 26), (0.24, 18), (0.36, -20), (0.5, -28), (0.62, 8), (0.78, 14), (0.88, 0)]

    def lookf(t):
        p = dict(PERCH)
        p["yaw"] = saccades(look, t, 3.0)
        p["tilt"] = saccades(look_tilt, t, 3.0)
        stretch = math.sin(math.pi * t) ** 0.5
        p["neck"] = PERCH["neck"] + 7 * stretch
        p["headup"] = 0.0015 * stretch
        p["breath"] = breath(t, 3.0)
        p["tailpitch"] = PERCH["tailpitch"] + 4 * math.exp(-((t - 0.36) / 0.03) ** 2)
        return p
    acts.append(clip(arm, "Look", 3.0, pumped(lookf, 3.0)))

    # Alert: tall, sleek, tail up, quick scanning jerks, fast shallow breath
    al_yaw = [(0, 0), (0.15, 22), (0.4, -18), (0.62, 12), (0.85, 0)]

    def alert(t):
        p = dict(PERCH, pitch=PERCH["pitch"] + 12, neck=PERCH["neck"] + 16, head=PERCH["head"] - 4, tailpitch=PERCH["tailpitch"] - 6,
                 fluffup=-0.04, headup=0.003)
        p["yaw"] = saccades(al_yaw, t, 1.5)
        p["tilt"] = 0.35 * p["yaw"]
        p["breath"] = 0.03 * wave(t, cycles(BREATH_HZ * 1.6, 1.5))
        p["tailpitch"] += 5 * math.exp(-((t - 0.4) / 0.03) ** 2) * M["tail_flick"]
        return p
    acts.append(clip(arm, "Alert", 1.5, pumped(alert, 1.5)))

    # Hop: one hop over 1 s, in place (Unreal moves the body). Crouch, spring (the feet push until the legs are straight),
    # in the air the feet drawn up a little and the wings flicked half open, land on bending legs, settle. Feet on the
    # ground stay where they are (IK all the way, no pose switch).
    HOP_H = 0.020

    def hop(t):
        p = dict(PERCH)
        crouch = keyed([(0, 0), (0.2, 1.0), (0.3, 0.0), (0.72, 0.0), (0.8, 0.9), (1.0, 0.0)], t)
        air = 0.0
        if 0.28 < t < 0.76:
            air = math.sin(math.pi * (t - 0.28) / 0.48)
        p["lift"] = PERCH["lift"] - 0.005 * crouch + HOP_H * air
        p["crouch"] = crouch
        p["pitch"] = PERCH["pitch"] - 10 * crouch + 4 * air
        draw = HOP_H * air * 0.75          # the feet follow the body up, a little drawn in
        for sd in "LR":
            p[f"raise{sd}"] = draw
            p[f"curl{sd}"] = 30 * air
        p["fold"] = 1.0 - 0.12 * air
        p["elev"] = 10 * air
        p["tailpitch"] = PERCH["tailpitch"] + 8 * crouch - 10 * air
        p["tailspread"] = 0.35 * air
        p["neck"] = PERCH["neck"] - 4 * crouch + 3 * air
        p["head"] = PERCH["head"] + 6 * crouch - 3 * air   # the head held level while the body tips
        return p
    acts.append(clip(arm, "Hop", 1.0, pumped(hop, 1.0)))

    # Walk: one stride over 1 s (Unreal plays it at speed / strideCm, so the body travels strideCm in it). Each foot is
    # on the ground 60% of the stride and moves back under the body at exactly the body's speed (no slide); it swings
    # forward lifted, toes curled. Head-bobbers (pigeons, wagtails) hold the head still in the world while the body walks
    # under it, then thrust it forward while the other foot swings.
    stride_t = SP.get("strideCm", 6) / 100.0 / S
    DUTY = 0.6

    def foot_track(u):
        if u < DUTY:
            return stride_t * DUTY * (0.5 - u / DUTY), 0.0, 0.0
        w = (u - DUTY) / (1 - DUTY)
        # the foot comes up first, then forward, and is set down before the stance begins
        return stride_t * DUTY * (-0.5 + smooth(0.12, 0.92, w)), 0.007 * math.sin(math.pi * w) ** 0.6, 40 * math.sin(math.pi * w)

    def walk(t):
        p = dict(PERCH)
        for side, ph in (("L", 0.0), ("R", 0.5)):
            st_, rs, cl = foot_track((t + ph) % 1.0)
            p[f"step{side}"], p[f"raise{side}"], p[f"curl{side}"] = st_, rs, cl
        # high over the planted foot (mid-stance at t = 0.3 and 0.8), the weight rolled onto it
        p["lift"] = PERCH["lift"] + 0.0012 * math.cos(TWO_PI * 2 * (t - 0.3))
        sw = 1.8 if SWAGGER else 1.0   # crows walk with a swagger: rolling from foot to foot, the shoulders shrugged
        p["roll"] = 3.5 * sw * math.cos(TWO_PI * (t - 0.3))
        p["bodyyaw"] = 2.0 * sw * math.cos(TWO_PI * (t - 0.3))
        if SWAGGER:
            for side, ph in (("L", 0.0), ("R", 0.5)):   # the wing on the stepping side lifts off the flank a little
                p[f"elev{side}"] = 2.5 + 2.0 * math.cos(TWO_PI * (t - 0.3 - ph))
                p[f"fold{side}"] = 0.97
            p["neck"] = PERCH["neck"] + 4
        if M["head_bob"]:
            hold = 0.62
            amp = stride_t * hold / 4 / max(0.5, math.cos(math.radians(PERCH["pitch"])))   # 2 amp over hold / 2 of the clip = the body's travel
            u = (t - 0.1) % 0.5 / 0.5      # one bob per step; the thrust starts as a foot lifts (t = 0.1, 0.6)
            if u < 1 - hold:
                fwd = amp * (-1 + 2 * ease(u / (1 - hold)))
                p["headup"] = 0.0008 * math.sin(math.pi * u / (1 - hold))
            else:   # held: going back against the body exactly as fast as the body goes forward
                fwd = amp * (1 - 2 * (u - (1 - hold)) / hold)
            p["headfwd"] = fwd
            p["yaw"] = -p["bodyyaw"]
        else:
            p["head"] = PERCH["head"] + 2 * math.cos(TWO_PI * 2 * (t - 0.3))
            p["yaw"] = -0.7 * p["bodyyaw"]
        p["tailpitch"] = PERCH["tailpitch"] + 3 * math.sin(4 * math.pi * t)
        p["tailyaw"] = -2.5 * math.cos(TWO_PI * (t - 0.3))
        return p
    # a long stride on short legs: the planted foot would be out of reach at the ends of its stance and slide; the body
    # walks that much lower instead
    def overreach(fn):
        worst = 0.0
        for i in range(21):
            P = fn(i / 20)
            R_, H_, _, _ = solve_pose(P)
            for sd in "LR":
                hip, k0, a0, f0 = LEG[sd]
                if P.get(f"raise{sd}", 0.0) > 1e-6:
                    continue
                foot = f0 + V(0, 0, P.get(f"step{sd}", 0.0))
                worst = max(worst, np.linalg.norm(foot - H_[f"shin.{sd}"]) - 0.995 * (np.linalg.norm(a0 - k0) + np.linalg.norm(f0 - a0)))
        return worst
    drop = 0.0
    for _ in range(4):
        ex = overreach(lambda t: dict(walk(t), lift=walk(t)["lift"] - drop))
        if ex <= 1e-6:
            break
        drop += ex * 1.1
    if drop:
        print("WALK", SPECIES, "body lowered %.1f mm for the stride" % (drop * S * 1000))
    acts.append(clip(arm, "Walk", 1.0, pumped(lambda t: dict(walk(t), lift=walk(t)["lift"] - drop), 1.0)))

    # Peck: 0.6 s, body tips, neck and head jab, the bill opens at the bottom, the tail rises to balance
    def peck(t):
        k = math.sin(math.pi * min(1, t / 0.75)) if t < 0.75 else 0.0
        jab = ease(t / 0.3) if t < 0.48 else 1 - ease((t - 0.48) / 0.32)
        return dict(PERCH, pitch=PERCH["pitch"] - M["peck_depth"] * k, neck=PERCH["neck"] - 30 * jab, head=PERCH["head"] - 25 * jab,
                    tailpitch=PERCH["tailpitch"] - 6 * k, crouch=0.4 * k, gape=8 * math.exp(-((t - 0.4) / 0.06) ** 2),
                    tailspread=0.15 * k)
    acts.append(clip(arm, "Peck", 0.6, pumped(peck, 0.6)))

    # Eat: peck, lift, three mandible works, a toss and swallow (2 s)
    def eat(t):
        if t < 0.3:
            return peck(t / 0.3 * 0.999)
        u = (t - 0.3) / 0.7
        up = ease(u * 3) * (1 - ease((u - 0.86) / 0.14))   # head raised to work the food, lowered again at the end
        p = dict(PERCH, head=PERCH["head"] + 10 * up, neck=PERCH["neck"] + 6 * up)
        p["gape"] = 14 * max(0.0, math.sin(TWO_PI * u * 3)) * (u < 0.75)
        p["head"] += 6 * math.exp(-((u - 0.8) / 0.04) ** 2)          # the toss
        p["headup"] = 0.002 * math.exp(-((u - 0.82) / 0.05) ** 2)
        p["breath"] = 0.02 * math.sin(math.pi * u) * math.sin(TWO_PI * u * 4)
        return p
    acts.append(clip(arm, "Eat", 2.0, pumped(eat, 2.0)))

    # Preen (4 s): the bill works through the plumage in four reaches, each solved for the species (preen_reaches): the
    # breast, the folded wing's coverts (the wing drooped a little), the flank under the lifted wing, the back; the neck
    # curves round to each, the head stays outside the body and off the wing (round 3 turned the head back 145 deg into
    # the shoulder: up to 66 mm in). Between them the head swings over; it nibbles while there (head pitch, a little
    # thrust, the bill opening); the plumage raised, the tail twisted toward the work; a shake at the end (body fluffed,
    # rolled side to side, wings quivering) and everything laid smooth again
    reach = preen_reaches()
    # (the timeline: 0.07 to swing to each reach, its hold, all of them inside 0..0.80; back and the shake to 1.0)
    rs = reach.get("_seq", [])
    PREEN_T = [(0.0, "perch")]
    if rs:
        hold = (0.80 - 0.07 * len(rs)) / len(rs)
        tt = 0.0
        for n in rs:
            tt += 0.07
            PREEN_T.append((round(tt, 4), n))
            tt += hold
            PREEN_T.append((round(tt, 4), n))
    PREEN_T += [(0.87, "perch"), (1.0, "perch")]
    full = preen_full
    perch_p = full(dict(PERCH, nyaw=0.0, yaw=0.0, tilt=0.0))

    def preen_new(t):
        a, b, u = PREEN_T[-1], PREEN_T[-1], 0.0
        for (t0, n0), (t1, n1) in zip(PREEN_T, PREEN_T[1:]):
            if t0 <= t <= t1:
                a, b, u = (t0, n0), (t1, n1), (t - t0) / max(t1 - t0, 1e-6)
                break
        pa = perch_p if a[1] == "perch" else full(reach[a[1]]["pose"])
        pb = perch_p if b[1] == "perch" else full(reach[b[1]]["pose"])
        if a[1] != b[1]:   # (the swing found for it: an arc off the body, or up by the perched pose)
            p = preen_swing(pa, pb, perch_p, reach.get("_arcs", {}).get((a[1], b[1]), ("arc", 0.0, 0.0)), u, SP["lengthCm"] / 100 / S)
        else:
            p = mixp(pa, pb, ease(u))
        wa, wb = float(a[1] != "perch"), float(b[1] != "perch")
        work = wa if a[1] == b[1] else wa * (1.0 - ease(u * 2.0)) + wb * ease(u * 2.0 - 1.0)   # (nibbling at each reach, not on the way)
        nib = math.sin(TWO_PI * t * 10)
        p["head"] += 2.5 * work * nib
        p["yaw"] += 2.0 * work * math.sin(TWO_PI * t * 3)
        p["headfwd"] = p.get("headfwd", 0.0) + 0.001 * work * max(0.0, nib)
        p["gape"] = 7 * work * max(0, math.sin(TWO_PI * t * 20))
        shake = math.sin(math.pi * min(1, max(0, (t - 0.86) / 0.09)))
        if shake > 0:
            p["fluffup"] = p.get("fluffup", 0.0) + 0.05 * shake
            p["roll"] = p.get("roll", 0.0) + 9 * shake * math.sin(TWO_PI * t * 24)
            p["yaw"] += 25 * shake * math.sin(TWO_PI * t * 24 + 1.0)
            p["nyaw"] = p.get("nyaw", 0.0) + 11 * shake * math.sin(TWO_PI * t * 24 + 1.0)
            p["foldL"] = p.get("foldL", 1.0) - 0.05 * shake
            p["foldR"] = p.get("foldR", 1.0) - 0.05 * shake
            p["tailyaw"] = p.get("tailyaw", 0.0) + 10 * shake * math.sin(TWO_PI * t * 24 + 2.0)
        return p

    # (no body skin to solve against: round 3's preen)
    def preen_old(t):
        e = ease(t / 0.22) * (1 - ease((t - 0.66) / 0.16))   # (round over 0.66 s, back over 0.5 s)
        nib = math.sin(TWO_PI * t * 7)
        p = dict(PERCH, yaw=145 * e, neck=PERCH["neck"] - 18 * e, head=PERCH["head"] - 25 * e + 5 * e * nib,
                 tilt=25 * e + 6 * e * math.sin(TWO_PI * t * 3), elevL=10 * e * (0.6 + 0.4 * math.sin(TWO_PI * t * 1.5)),
                 foldL=1 - 0.12 * e, fluffup=0.035 * e, tailyaw=8 * e, tailspread=0.3 * e, roll=-4 * e)
        p["headfwd"] = 0.002 * e * max(0.0, nib)
        p["gape"] = 7 * e * max(0, math.sin(TWO_PI * t * 14))
        shake = math.sin(math.pi * min(1, max(0, (t - 0.8) / 0.12)))
        if shake > 0:
            p["fluffup"] += 0.05 * shake
            p["roll"] += 9 * shake * math.sin(TWO_PI * t * 18)
            p["yaw"] += 25 * shake * math.sin(TWO_PI * t * 18 + 1.0)
            p["foldL"] = p.get("foldL", 1.0) - 0.05 * shake
            p["foldR"] = 1 - 0.05 * shake
            p["tailyaw"] = 10 * shake * math.sin(TWO_PI * t * 18 + 2.0)
        return p
    acts.append(clip(arm, "Preen", 4.0, preen_new) if len(reach.get("_seq", [])) >= 2 else clip(arm, "Preen", 3.0, preen_old))

    # Call: head up, bill open with each note, the body pumps, the tail jerks (1 s)
    def call(t):
        e = math.sin(math.pi * t)
        notes = max(0, math.sin(TWO_PI * t * 3))
        return dict(PERCH, head=PERCH["head"] + 18 * e, neck=PERCH["neck"] + 8 * e, gape=M["call_gape"] * notes * e,
                    tailpitch=PERCH["tailpitch"] - 8 * e + 5 * notes * e, breath=0.04 * math.sin(TWO_PI * t * 6) * e,
                    pitch=PERCH["pitch"] - 4 * notes * e, fluffup=0.015 * notes * e)
    acts.append(clip(arm, "Call", 1.0, call))

    # Takeoff: 0.5 s. Crouch (0-0.16), spring: the legs straighten and push while the wings sweep up fully open (to 0.36),
    # then the first powerful downstrokes, wings fully spread, tail fanned, legs tucking. A small bird fits two or three
    # beats, a crow one. Ends exactly on Flap's frame 0 (wings at the top).
    t_hz = min(SP["wingbeatHz"] * 0.9, 7.0)
    n_beats = max(1, int(0.3 * t_hz))   # whole beats only: at 30 fps a faster one is a flicker
    T_SPRING, T_OFF = 0.16, 0.36
    crouch_p = dict(PERCH, crouch=1.0, pitch=PERCH["pitch"] - 12, lift=PERCH["lift"] - 0.006, fold=0.92, elev=6,
                    tailpitch=PERCH["tailpitch"] + 6, neck=PERCH["neck"] - 6, head=PERCH["head"] + 8)
    f0 = flap_pose(0.0)
    up_p = dict(f0, elev=FLAP[0] + FLAP[1] + 14, sweep=-6, fold=0.0, pitch=26, tailspread=1.3, tailpitch=8, perch=1.0, tuck=0.0,
                lift=PERCH["lift"] + 0.016, neck=FLIGHT["neck"] + 6, head=FLIGHT["head"] - 12, fingers=M["fingers"] + 1.5)

    def takeoff(t):
        if t < T_SPRING:
            return mixp(PERCH, crouch_p, ease(t / T_SPRING))
        if t < T_OFF:
            u = ease((t - T_SPRING) / (T_OFF - T_SPRING))
            p = mixp(crouch_p, up_p, u)
            p["perch"] = 1.0
            p["crouch"] = 1.0 - u
            return p
        u = (t - T_OFF) / (1 - T_OFF)
        fp = flap_pose((n_beats * u) % 1.0 if u < 1 else 0.0)
        boost = 1.0 - ease(u)
        p = dict(fp)
        p["elev"] = fp["elev"] * (1 + 0.18 * boost) + 6 * boost
        p["fold"] = fp["fold"] * (1 - 0.6 * boost)         # the first strokes stay wide open
        # the climb holds its angle through the first strokes and levels late (dropping it with the legs read as a
        # nose-over between the launch and the flight)
        p["pitch"] = fp["pitch"] + 26 * (1.0 - smooth(0.4, 1.0, u))
        p["tailspread"] = fp["tailspread"] + 0.75 * boost
        p["tailpitch"] = fp["tailpitch"] + 8 * boost
        p["neck"] = fp["neck"] + 6 * boost
        p["head"] = fp["head"] - 12 * boost
        p["lift"] = fp["lift"] + (PERCH["lift"] + 0.016 - fp["lift"]) * boost
        lt = ease(min(1.0, u / 0.55))                       # off the ground, the legs fold up
        p["perch"] = 1.0 - lt
        p["tuck"] = lt
        p["reach"] = 25 * (1 - lt) * lt                      # trailing back as they leave
        if u == 0:
            p.update({k: up_p[k] for k in ("elev", "fold", "sweep")})
        return p
    acts.append(clip(arm, "Takeoff", 0.5, takeoff))

    acts.append(clip(arm, "Flap", 1.0, flap_pose))
    acts.append(clip(arm, "Glide", GLIDE_S, glide_pose, step=2))

    # Bound: the closed-wing dip of tits and finches: wings pressed tight, a slow pitch, the head level
    def bound(t):
        return dict(FLIGHT, fold=1.0, elev=0, pitch=-4 + 3 * wave(t, 1), head=FLIGHT["head"] + 3 - 3 * wave(t, 1), tailspread=0.0, tuck=1.0,
                    tailpitch=-2 * wave(t, 1))
    acts.append(clip(arm, "Bound", 1.0, bound, step=2))

    # Land: 0.7 s. Unreal drives it by distance: glide at 4 m (0) .. the full flare 1 m out (0.45) .. feet on the spot
    # (0.7) .. the settle. Flare: body pitched up, wings cupped forward braking (the hands down, primaries parted), tail
    # fanned and pressed down, legs swinging forward; two braking strokes; touch down on bending legs, the wings lifted,
    # then folded with a last shake; the tail closes.
    flare = dict(FLIGHT, pitch=38, elev=52, sweep=-12, twist=-6, handelev=-22, handsweep=-8, fingers=M["fingers"] + 1.6,
                 tailspread=2.0, tailpitch=4, tuck=0.0, reach=-55, perch=0.0, fold=0.05,
                 neck=FLIGHT["neck"] + 10, head=FLIGHT["head"] - 30, lift=0.004)
    touch = dict(PERCH, pitch=PERCH["pitch"] + 18, elev=40, fold=0.25, sweep=-4, tailspread=1.4, tailpitch=PERCH["tailpitch"] + 10,
                 crouch=1.0, lift=PERCH["lift"] - 0.006, feetfwd=0.004, neck=PERCH["neck"] + 4, head=PERCH["head"] - 14, perch=1.0,
                 fingers=M["fingers"] + 1.0)
    g0 = glide_pose(0)

    def land(t):
        if t < 0.45:
            u = ease(t / 0.45)
            p = mixp(g0, flare, u)
            p["perch"] = 0.0
            p["tuck"] = 1.0 - u
            # the body stays near level on the approach and stands up into the flare only over the last metres
            # (pitched up from 4 m out, it hung nearly upright for half the clip)
            pu = smooth(0.45, 1.0, t / 0.45)
            p["pitch"] = g0["pitch"] + (flare["pitch"] - g0["pitch"]) * pu
            return p
        if t < 0.7:
            u = (t - 0.45) / 0.25
            p = dict(flare)
            # backpedal: a stroke forward and down, the wings coming up fast after it
            st_ = math.sin(math.pi * min(1.0, u / 0.75)) ** 2
            p["elev"] = flare["elev"] - 50 * st_ * (1 - 0.3 * u)
            p["sweep"] = flare["sweep"] - 10 * st_
            p["fold"] = 0.12 * (1 - st_)
            p["pitch"] = flare["pitch"] + 4 * math.sin(math.pi * u)
            p["reach"] = flare["reach"] - 10 * math.sin(math.pi * u)
            # legs meet the ground: blend into the standing legs over the last 40%
            k = ease((u - 0.6) / 0.4)
            if k > 0:
                q = mixp(p, touch, k)
                q["perch"] = k
                q["tuck"] = 0.0
                return q
            return p
        u = (t - 0.7) / 0.3
        e = ease(u)
        p = mixp(touch, PERCH, e)
        p["perch"] = 1.0
        # wings held up a moment, then fold with a quiver; the body dips and rises on the legs
        hold = ease(min(1, u / 0.6))
        p["elev"] = touch["elev"] * (1 - hold) + 3 * math.sin(math.pi * min(1, u / 0.9)) * math.sin(TWO_PI * u * 4)
        p["fold"] = touch["fold"] + (1 - touch["fold"]) * hold
        p["crouch"] = 1.0 - ease(u / 0.8) if u < 0.8 else 0.0
        p["head"] = p["head"] + 6 * math.sin(math.pi * min(1, u / 0.5)) * (u < 0.5)
        return p
    acts.append(clip(arm, "Land", 0.7, land))

    # Sleep: head turned back into the scapulars, fluffed (4 s loop, slow deep breathing, a stir)
    # the bill laid back along the shoulder into the scapulars (head -16), not pointing down the flank (it was -30 below
    # the perched head: from above the bill stuck out beside the breast; at -6 an eagle's stood up off its back), the neck not drawn down into the shoulder (it was
    # -24: the head sank 30-60 mm into the scapulars, body_collide's _head_out then had to lift it out of the wing it lay
    # in); BB_SLEEP=head,neck,tilt to try others
    SL_HEAD, SL_NECK, SL_TILT = (float(x) for x in os.environ.get("BB_SLEEP", "-16,0,28").split(","))

    sl = dict(yaw=165, neck=PERCH["neck"] + SL_NECK, head=PERCH["head"] + SL_HEAD, tilt=SL_TILT)

    def sleep(t):
        return dict(PERCH, pitch=PERCH["pitch"] - 6, **dict(sl, head=sl["head"] + 1.5 * wave(t, 1)),
                    fluffup=0.05 + 0.006 * wave(t, cycles(BREATH_HZ * 0.6, 4.0)), breath=0.028 * wave(t, cycles(BREATH_HZ * 0.6, 4.0)),
                    lift=PERCH["lift"] - 0.004, crouch=1.0)
    acts.append(clip(arm, "Sleep", 4.0, sleep, step=2))
    return acts


# ====================================================================== previews
def render(name, cam, tgt, lens=50, res=(900, 700), bg=(0.55, 0.6, 0.7), raw=False):
    sc = bpy.context.scene
    C.set_engine(sc)
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.view_settings.view_transform = "AgX"
    w = sc.world or bpy.data.worlds.new("W")
    sc.world = w
    w.use_nodes = True
    b = next(n for n in w.node_tree.nodes if n.type == "BACKGROUND")
    b.inputs["Color"].default_value = (*bg, 1)
    b.inputs["Strength"].default_value = 0.9
    cd = bpy.data.cameras.get("PCam") or bpy.data.cameras.new("PCam")
    cd.lens = lens
    cd.clip_start = 0.002
    co = bpy.data.objects.get("PCam") or bpy.data.objects.new("PCam", cd)
    if co.name not in sc.collection.objects:
        sc.collection.objects.link(co)
    if not raw:
        cam = np.asarray(tgt) + (np.asarray(cam) - np.asarray(tgt)) * EXT
    co.location = C.to_blender(tuple(np.asarray(cam) * S))
    d = mathutils.Vector(C.to_blender(tuple(np.asarray(tgt) * S))) - co.location
    co.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    sc.camera = co
    if not bpy.data.objects.get("PSun"):
        sd = bpy.data.lights.new("PSun", "SUN")
        sd.energy = 3.5
        sd.color = (1.0, 0.92, 0.82)
        sun = bpy.data.objects.new("PSun", sd)
        sc.collection.objects.link(sun)
        sun.rotation_euler = mathutils.Vector(C.to_blender((-0.4, -0.75, -0.5))).to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = os.path.join(OUTDIR, "previews", name + ".png")
    bpy.ops.render.render(write_still=True)
    print("PREVIEW", sc.render.filepath)


def render_closeups(arm, Acts):
    """Grazing close-ups for artefacts: the spread wing edge-on, the tail from below, the head from above the bill."""
    L0 = SP["lengthCm"] / 100 / S
    P = glide_pose(0)
    R, H, _, _ = solve_pose(P)
    show(arm, Acts["Glide"], 0)
    half = SP["wingspanCm"] / 200 / S
    hand = H["hand.L"]
    mid = (H["forearm.L"] + hand) / 2
    # from ahead of the leading edge at the wing's own height: the whole span edge-on (thickness, camber, layers)
    render(f"{SPECIES}_wing_edge", tuple(mid + V(0.0, 0.012 * L0, 1.1 * half)), tuple(mid + V(0.0, 0, 0)), lens=50, raw=True)
    tl = H["tail"]
    render(f"{SPECIES}_tail_below", tuple(tl + V(0.25, -0.9, -0.5) * L0), tuple(tl + V(0, 0, -0.2) * L0), lens=50, raw=True)
    show(arm, Acts["Idle"], 0)
    R, H, _, _ = solve_pose(PERCH)
    hc = H["head"]
    render(f"{SPECIES}_head_close", tuple(hc + V(0.25, 0.35, 0.55) * L0), tuple(hc + V(0, 0, 0.06) * L0), lens=50, raw=True, res=(800, 700))


def render_fpv(ob, arm, Acts):
    """First person from the eye midpoint, the Skull slot hidden (one-sided eyeballs, as in Unreal's M_BirdEye):
    ahead (bill tip at the bottom), down 65 deg (breast and feet, joined through the neck), 70 deg to the side (the wing).
    Counts Plumage faces within 2 cm of the camera inside each view (they would block it)."""
    sc = bpy.context.scene
    hid = bpy.data.materials.new("FPV_hidden")
    hid.use_nodes = True
    pr = C.principled(hid)
    pr.inputs["Alpha"].default_value = 0.0
    if hasattr(hid, "surface_render_method"):
        hid.surface_render_method = "DITHERED"
    keep = ob.material_slots[SKULL].material
    if not os.environ.get("FPV_SHOW_SKULL"):
        ob.material_slots[SKULL].material = hid
    eye_m = ob.material_slots[EYE].material
    eye_m.use_backface_culling = True
    blocks = {}
    for name, clipn, frame, view in (("fpv_ahead", "Idle", 0, "ahead"), ("fpv_down", "Idle", 0, "down"), ("fpv_side", "Glide", 0, "side")):
        show(arm, Acts[clipn], frame)
        mw = arm.matrix_world
        pb = arm.pose.bones
        el, er = mw @ pb["eye_l"].head, mw @ pb["eye_r"].head
        cam = (el + er) / 2
        if view == "ahead":
            cam_idle = cam.copy()
        # the view is levelled (a game camera keeps the horizon): heading from the head bone, up = world up
        Fv = (mw @ pb["head"].tail - mw @ pb["head"].head)
        Fv.z = 0.0
        Fv.normalize()
        Uv = mathutils.Vector((0, 0, 1))
        Lv = Uv.cross(Fv).normalized()
        if view == "ahead":
            D, Up = Fv, Uv
        elif view == "down":
            a = math.radians(65)
            D, Up = Fv * math.cos(a) - Uv * math.sin(a), Fv * math.sin(a) + Uv * math.cos(a)
        else:
            a = math.radians(70)
            D, Up = Fv * math.cos(a) + Lv * math.sin(a), Uv
        cd = bpy.data.cameras.get("FCam") or bpy.data.cameras.new("FCam")
        cd.lens, cd.sensor_width, cd.clip_start, cd.clip_end = 11.0, 36.0, 0.001, 100.0
        co = bpy.data.objects.get("FCam") or bpy.data.objects.new("FCam", cd)
        if co.name not in sc.collection.objects:
            sc.collection.objects.link(co)
        Xc = Up.cross(-D).normalized()
        co.matrix_world = mathutils.Matrix(((Xc.x, Up.x, -D.x, cam.x), (Xc.y, Up.y, -D.y, cam.y), (Xc.z, Up.z, -D.z, cam.z), (0, 0, 0, 1)))
        sc.camera = co
        tipw = mw @ pb["jaw"].tail
        tv = (tipw - cam).normalized()
        print("FPV_DEBUG", name, "cam", tuple(round(x, 4) for x in cam), "D", tuple(round(x, 3) for x in D), "tip dir", tuple(round(x, 3) for x in tv),
              "right", round(tv.dot(Xc), 3), "up", round(tv.dot(Up), 3), "fwd", round(tv.dot(D), 3))
        sc.render.resolution_x, sc.render.resolution_y = 900, 700
        sc.render.filepath = os.path.join(OUTDIR, "previews", f"{SPECIES}_{name}.png")
        bpy.ops.render.render(write_still=True)
        print("PREVIEW", sc.render.filepath)
        # blockers: visible Plumage / Bare faces (not the bill or the eyes) within 2 cm, inside this view's cone
        dg = bpy.context.evaluated_depsgraph_get()
        ev = ob.evaluated_get(dg)
        me = ev.to_mesh()
        n = 0
        cone = math.cos(math.radians(52))
        for poly in me.polygons:
            if poly.material_index not in (PLUMAGE,):
                continue
            c = ev.matrix_world @ poly.center
            v = c - cam
            dist = v.length
            if dist < 0.02 and dist > 1e-6 and v.normalized().dot(D) > cone:
                n += 1
        ev.to_mesh_clear()
        blocks[name] = n
    # a cutaway from outside: what stays visible in first person, the camera at the red dot
    show(arm, Acts["Idle"], 0)
    mk = bpy.data.objects.new("FPVmark", None)
    sc.collection.objects.link(mk)
    dot = bpy.ops.mesh.primitive_uv_sphere_add(radius=0.0015 * S, location=cam_idle)
    dob = bpy.context.active_object
    dm = bpy.data.materials.new("dot")
    dm.use_nodes = True
    C.principled(dm).inputs["Base Color"].default_value = (1, 0, 0, 1)
    C.principled(dm).inputs["Emission Color"].default_value = (1, 0, 0, 1)
    C.principled(dm).inputs["Emission Strength"].default_value = 5.0
    dob.data.materials.append(dm)
    hc = warp(H0)
    ls_ = SP["lengthCm"] / 100 / S / 0.2
    render(f"{SPECIES}_fpv_cutaway", tuple(hc + V(0.17, 0.0, -0.03) * ls_), tuple(hc + V(0, -0.028, -0.022) * ls_), lens=50, raw=True)
    bpy.data.objects.remove(dob)
    bpy.data.objects.remove(mk)
    del dot
    ob.material_slots[SKULL].material = keep
    eye_m.use_backface_culling = False
    print("FPV_BLOCK", SPECIES, blocks)
    with open(os.path.join(OUTDIR, f"{TAG}_fpv.json"), "w") as fh:
        json.dump(blocks, fh)


def render_lod3(ob, arm, Acts, mats):
    """LOD3 (the far flock bird) at its real on-screen size, and a closer look, LOD0 hidden."""
    sb = build_mesh(None, 3)
    o = bake_mesh(sb, mats, f"LOD3_preview_{SPECIES}")
    o.parent = arm
    m = o.modifiers.new("Armature", "ARMATURE")
    m.object = arm
    ob.hide_render = True
    show(arm, Acts["Idle"], 0)
    render(f"{SPECIES}_lod3_small", (0.2, 0.11, 0.21), (0, 0.05, 0.005), lens=50, res=(160, 125))
    show(arm, Acts["Flap"], 9)
    render(f"{SPECIES}_lod3_fly", (0.0, 0.55, -0.05), (0, 0.05, -0.01), lens=40, res=(450, 350))
    ob.hide_render = False
    bpy.data.objects.remove(o)


def render_wing_blend(arm, Acts):
    show(arm, Acts["Idle"], 0)
    folded = {pb.name: pb.rotation_quaternion.copy() for pb in arm.pose.bones}
    locs = {pb.name: pb.location.copy() for pb in arm.pose.bones}
    act = arm.animation_data.action
    arm.animation_data.action = None
    wing = [pb for pb in arm.pose.bones if pb.name.endswith(".L") or pb.name.endswith(".R")]
    wing = [pb for pb in wing if pb.name.split(".")[0] in ("humerus", "forearm", "hand") or pb.name[0] in "ps" and pb.name[1:2].isdigit()]
    for pb in arm.pose.bones:
        pb.rotation_quaternion = folded[pb.name]
        pb.location = locs[pb.name]
    for t in (0.3, 0.5, 0.7):
        for pb in wing:
            pb.rotation_quaternion = folded[pb.name].slerp(mathutils.Quaternion(), t)
        bpy.context.view_layer.update()
        render(f"{SPECIES}_blend{int(t * 100):03d}_top", (0.0, 0.5, -0.05), (0, 0.05, -0.01), lens=40)
        render(f"{SPECIES}_blend{int(t * 100):03d}_front", (0.0, 0.10, 0.36), (0, 0.06, 0.0), lens=40)
    arm.animation_data.action = act


def show(arm, act, frame):
    arm.animation_data.action = act
    bpy.context.scene.frame_set(int(frame))


def main():
    C.reset()
    sc = bpy.context.scene
    sc.render.fps = FPS
    solve_size()
    bare_cells()
    sb = build_mesh(None, 0)
    SCAN_PAL_FROZEN[0] = True   # later LODs reuse the scan tints LOD0 made (the atlas is packed from LOD0's cells)
    albedo, normal, params = paint_atlas()
    # the same cells recoloured: an albedo per plumage variant (winter, female, female in winter)
    for suffix, parts in (("Winter", ["winter"]), ("Female", ["female"]), ("FemaleWinter", ["female", "winter"])):
        if not all(PLUM.get(p) for p in parts):
            continue
        base = (dict(PLUM["styles"]), dict(PLUM["bare"]))
        for p in parts:
            PLUM["styles"].update(PLUM[p].get("styles", {}))
            PLUM["bare"].update(PLUM[p].get("bare", {}))
        paint_atlas(variant=suffix)
        PLUM["styles"], PLUM["bare"] = base
    mats = make_materials(albedo, normal, params)
    ob = bake_mesh(sb, mats, f"SK_{SPECIES}", skull=HERO)
    arm = build_armature()
    ob.parent = arm
    mod = ob.modifiers.new("Armature", "ARMATURE")
    mod.object = arm
    ob.data.calc_loop_triangles()
    print("TRIS", len(ob.data.loop_triangles), "ATLAS", ATL.size, "FILL", round(sum(w * h for (_, _, w, h) in ATL.cells.values()) / ATL.size ** 2, 4))
    body_collide_setup(sb)
    R, H, _, _ = solve_pose(PERCH)
    tipz = min(H[f"p{i + 1}.L"][2] + (R[f"p{i + 1}.L"] @ (BONES[f"p{i + 1}.L"][1] - BONES[f"p{i + 1}.L"][0]))[2] for i in range(P_N))
    tailz = min(H[f"tf.L.{k + 1}"][2] + (R[f"tf.L.{k + 1}"] @ (BONES[f"tf.L.{k + 1}"][1] - BONES[f"tf.L.{k + 1}"][0]))[2] for k in range(TF_N))
    print(f"FOLD {SPECIES}: folded wingtip {tipz * S * 100:.1f} cm, tail tip {tailz * S * 100:.1f} cm (z, forward +)")
    acts = build_actions(arm)
    Acts = {a.name: a for a in acts}
    # rig facts for the importer (cm, Unreal axes: X forward, Y right, Z up)
    def ue(p):
        b = C.to_blender(tuple(np.asarray(p) * S))
        return [b[0] * 100, -b[1] * 100, b[2] * 100]
    rig = {"species": SPECIES, "scale": S, "eye_l": ue(eye_point(1)), "eye_r": ue(eye_point(-1)),
           "head": ue(BONES["head"][0]), "lengthCm": SP["lengthCm"], "wingspanCm": SP["wingspanCm"], "tris": len(ob.data.loop_triangles),
           "atlas": ATL.size, "clips": sorted(Acts), "gloss_hue": M.get("gloss_hue", 0.0)}
    json.dump(rig, open(os.path.join(OUTDIR, f"{TAG}_rig.json"), "w"), indent=1)
    LINT = {}
    if "--lint" in FLAGS:
        import lint_bird
        LINT["LOD0" if not HERO else "Hero"] = lint_bird.lint(ob, ATL, f"{TAG} {'Hero' if HERO else 'LOD0'}", sb.names)
    if FLAGS & {"--anim-check", "--anim-sheet", "--model-sheet", "--wing-sheet"}:   # tools/birds/bird_anim_check.py: clip numbers and sheets
        sys.path.insert(0, os.path.join(C.ROOT, "tools", "birds"))
        import bird_anim_check as BAC
        G = dict(SP=SP, SPECIES=SPECIES, M=M, S=S, OUTDIR=OUTDIR, names=sb.names, C=C, sb=sb)
        if "--anim-check" in FLAGS:
            BAC.check(G, arm, ob, Acts)
        if "--model-sheet" in FLAGS:
            BAC.model_sheet(G, arm, Acts)
        if "--anim-sheet" in FLAGS:
            BAC.anim_sheet(G, arm, Acts)
        if "--wing-sheet" in FLAGS:
            BAC.wing_sheet(G, arm, Acts)
    if "--debug-top" in FLAGS:
        show(arm, Acts["Idle"], 0)
        dg = bpy.context.evaluated_depsgraph_get()
        ev = ob.evaluated_get(dg).data
        from collections import Counter
        pts = sorted(((v.co.z, i) for i, v in enumerate(ev.vertices)), reverse=True)[:60]
        names = Counter()
        for z, i in pts:
            g = max(ob.data.vertices[i].groups, key=lambda g: g.weight)
            names[ob.vertex_groups[g.group].name] += 1
        print("TOP", [(round(z, 4)) for z, i in pts[:5]], names.most_common(6))
    if "--previews" in FLAGS:
        L0 = SP["lengthCm"] / 100 / S
        show(arm, Acts["Idle"], 0)
        render(f"{SPECIES}_side", (-0.30, 0.06, 0.012), (0, 0.05, 0.006), lens=50, res=(900, 700))
        if "--head" in FLAGS:
            hc = warp(H0)
            render(f"{SPECIES}_head", tuple(hc + V(-0.06, 0.03, 0.05)), tuple(hc), lens=50, res=(700, 700))
        render(f"{SPECIES}_34", (0.2, 0.11, 0.21), (0, 0.05, 0.005), lens=50)
        if "--all-views" in FLAGS:
            render(f"{SPECIES}_front", (0.0, 0.08, 0.32), (0, 0.05, 0.0), lens=50)
            render(f"{SPECIES}_back", (0.12, 0.16, -0.22), (0, 0.05, -0.01), lens=50)
        show(arm, Acts["Flap"], 9)
        render(f"{SPECIES}_fly_top", (0.0, 0.55, -0.05), (0, 0.05, -0.01), lens=40)
        show(arm, Acts["Glide"], 0)
        render(f"{SPECIES}_glide_below", (0.05, -0.32, 0.18), (0, 0.05, 0.0), lens=40)
        show(arm, Acts["Walk" if SP["gait"] == "Walk" else "Hop"], 10)
        render(f"{SPECIES}_gait", (-0.30, 0.06, 0.03), (0, 0.04, 0.0), lens=50)
        if SCAN_S and "--raw" in FLAGS:
            render_raw_scan()
        if "--blend" in FLAGS:   # Unreal's SetWingPose: per-bone blend from Idle frame 0 (folded) to the bind (spread)
            render_wing_blend(arm, Acts)
        render_closeups(arm, Acts)
        if HERO:
            render_fpv(ob, arm, Acts)
        else:
            render_lod3(ob, arm, Acts, mats)
        del L0
    if os.environ.get("BIRD_SAVE_BLEND"):
        bpy.ops.wm.save_as_mainfile(filepath=os.environ["BIRD_SAVE_BLEND"])
    if "--no-export" in FLAGS:
        return
    for o in list(bpy.data.objects):
        if o.name in ("PCam", "PSun"):
            bpy.data.objects.remove(o)
    arm.animation_data.action = None
    for pb in arm.pose.bones:
        pb.location = (0, 0, 0)
        pb.rotation_quaternion = (1, 0, 0, 0)
        pb.scale = (1, 1, 1)
    if HERO:   # one mesh, no LODs, no clips (it plays SKEL_<Id>'s) and no far poses
        if LINT:
            json.dump(LINT, open(os.path.join(OUTDIR, f"{TAG}_lint.json"), "w"), indent=1, default=str)
        if "lint_part" in ob.data.attributes:
            ob.data.attributes.remove(ob.data.attributes["lint_part"])
        ob.name = f"SK_{SPECIES}_Hero"
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        arm.select_set(True)
        bpy.context.view_layer.objects.active = arm
        path = os.path.join(OUTDIR, f"{SPECIES}_Hero.glb")
        kw = dict(filepath=path, export_format="GLB", use_selection=True, export_yup=True, export_apply=False, export_normals=True,
                  export_texcoords=True, export_materials="EXPORT", export_skins=True, export_animations=False, export_vertex_color="NONE",
                  export_def_bones=False, export_image_format="NONE")
        props = bpy.ops.export_scene.gltf.get_rna_type().properties
        bpy.ops.export_scene.gltf(**{k: v for k, v in kw.items() if k in props or k == "filepath"})
        print("EXPORTED", path, os.path.getsize(path), "bytes")
        return
    lods = build_lods(arm, mats, LINT)
    if LINT:
        json.dump({k: {kk: vv for kk, vv in v.items()} for k, v in LINT.items()}, open(os.path.join(OUTDIR, f"{TAG}_lint.json"), "w"), indent=1, default=str)
    for o in [ob] + list(lods.values()):
        if "lint_part" in o.data.attributes:
            o.data.attributes.remove(o.data.attributes["lint_part"])
    # one glb, the LODs named LODn_<mesh>: Interchange folds them into one skeletal mesh with LODs (a second
    # Interchange import in the same Unreal process comes back empty, so everything rides in this one)
    ob.name = f"LOD0_SK_{SPECIES}"
    bpy.ops.object.select_all(action="DESELECT")
    for o in [ob] + list(lods.values()):
        o.select_set(True)
    arm.select_set(True)
    bpy.context.view_layer.objects.active = arm
    path = os.path.join(OUTDIR, f"{SPECIES}.glb")
    kw = dict(filepath=path, export_format="GLB", use_selection=True, export_yup=True, export_apply=False, export_normals=True,
              export_texcoords=True, export_materials="EXPORT", export_skins=True, export_animations=True,
              export_animation_mode="ACTIONS", export_force_sampling=True, export_optimize_animation_size=False, export_vertex_color="NONE",
              export_def_bones=False, export_frame_step=1, export_anim_single_armature=True,
              export_image_format="NONE")
    props = bpy.ops.export_scene.gltf.get_rna_type().properties
    kw = {k: v for k, v in kw.items() if k in props or k == "filepath"}
    bpy.ops.export_scene.gltf(**kw)
    print("EXPORTED", path, os.path.getsize(path), "bytes")
    export_poses(arm, lods[3], Acts, kw)


POSES = {  # static meshes for instanced far birds: (clip, frame at 30 fps)
    "Perch": ("Idle", 0), "Peck": ("Peck", 9), "Hop": ("Hop", 15), "Walk": ("Walk", 8), "Glide": ("Glide", 0), "Sleep": ("Sleep", 0),
    "Flap0": ("Flap", 0), "Flap1": ("Flap", 8), "Flap2": ("Flap", 15), "Flap3": ("Flap", 23),
}


def build_lods(arm, mats, lint=None):
    """Lighter skinned meshes on the same rig: 1 fewer, larger body feathers; 2 no body feathers (the painted body and
    the flight feathers); 3 a coarse body and the flight feathers only."""
    lods = {}
    for lod in (1, 2, 3):
        sb = build_mesh(None, lod)
        o = bake_mesh(sb, mats, f"LOD{lod}_SK_{SPECIES}")
        if lint is not None and "--lint" in FLAGS:
            import lint_bird
            lint[f"LOD{lod}"] = lint_bird.lint(o, ATL, f"{TAG} LOD{lod}", sb.names)
        o.parent = arm
        m = o.modifiers.new("Armature", "ARMATURE")
        m.object = arm
        o.data.calc_loop_triangles()
        lods[lod] = o
        print("LOD", lod, len(o.data.loop_triangles), "tris")
    return lods


def export_poses(arm, far, Acts, kw):
    """<Id>_pose_<Pose>.glb: LOD3 frozen in each pose, unskinned (for instanced far birds)."""
    for name, (clip, frame) in POSES.items():
        show(arm, Acts[clip], frame)
        dg = bpy.context.evaluated_depsgraph_get()
        me = bpy.data.meshes.new_from_object(far.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
        st = bpy.data.objects.new(f"SM_{SPECIES}_{name}", me)
        bpy.context.scene.collection.objects.link(st)
        bpy.ops.object.select_all(action="DESELECT")
        st.select_set(True)
        bpy.context.view_layer.objects.active = st
        path = os.path.join(OUTDIR, f"{SPECIES}_pose_{name}.glb")
        bpy.ops.export_scene.gltf(**dict(kw, filepath=path, export_animations=False, export_skins=False))
        bpy.data.objects.remove(st)
    arm.animation_data.action = None
    print("POSES", len(POSES))


main()
