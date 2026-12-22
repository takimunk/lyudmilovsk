"""Objective checks of the cat/dog/wolf clips (blender/animals/gaits.py), pure numpy, no Blender.

Forward kinematics of every clip of every breed (gaits.Rig.solve) sampled at 120 Hz, and the frames exactly as
build_animal.py bakes them (gaits.Library.sample at 30 fps), then per clip:

  slide    world-space speed of a planted paw (the clip's travel speed added back: locomotion clips are in place), mean
           and max over the planted samples, % of the clip's speed (cm/s for clips that stand still)
  seam     looping clips: the pose jump between the last baked frame and the first (cm, worst bone) and the velocity jump
           across the wrap (cm/frame), as the engine plays the sequence (its length = (frames - 1) / 30)
  ground   the lowest paw contact under the bind pose's contact height (cm: < 0 goes into the ground) and the float of
           the lowest paw over it in standing clips (cm)
  reach    IK misses: the paw not where the pose put it (the leg too short for the target), cm
  joints   elbow / carpus / stifle / hock bent the wrong way (deg past straight) and the range they work through
  life     how much the body moves: spine side bend and pitch, head bob and pitch, tail tip sway (std over the clip),
           and the lag of the tail tip behind its root (phase, deg) in the gaits

  python3 tools/animalsim/clip_check.py                 every breed, every clip, a table
  python3 tools/animalsim/clip_check.py Wolf Walk Trot  some
  python3 tools/animalsim/clip_check.py --check         exits 1 when a clip breaks the limits below (the committed check)
  python3 tools/animalsim/clip_check.py --gaits=<dir>   the same of another gaits.py (before / after)
"""
import math
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "blender", "animals"))
# --gaits=<dir>: another gaits.py (an older one, to compare)
for _a in sys.argv[1:]:
    if _a.startswith("--gaits="):
        sys.path.insert(0, _a.split("=", 1)[1])
# anatomy.py imports sdf.py, which imports openvdb: outside Blender take the one the bpy wheel carries
try:
    import openvdb  # noqa: F401
except ImportError:
    try:
        import bpy  # noqa: F401
        import glob
        for d in glob.glob(os.path.join(os.path.dirname(os.path.dirname(bpy.__file__)), "bpy", "*", "python", "lib",
                                        "python*", "site-packages")) + \
                glob.glob("/usr/local/lib/python3*/dist-packages/bpy/*/python/lib/python3*/site-packages"):
            sys.path.append(d)
    except ImportError:
        pass

import numpy as np  # noqa: E402

import anatomy as AN  # noqa: E402
import gaits as GA  # noqa: E402

BREEDS = ("Cat", "Laika", "Mutt", "Shepherd", "Maru", "Wolf")
LOCO = ("Walk", "Trot", "Run", "Stalk")
STANDING = ("Idle", "Watch", "Sniff", "Eat", "Bark", "HowlStand", "Hiss", "Crouch")
HZ = 60

# the committed check's limits
LIM = dict(slide_mean=3.0, slide_max=9.0, seam=0.05, vseam=1.5, sink=-0.6, float=0.6, reach=0.6, flip=8.0)


def world(rig, pose):
    D, Pp = rig.solve(pose)
    T = {n: Pp[n] + D[n] @ rig.dir0[n] for n in Pp}
    return D, Pp, T


def contact(rig, Pp, T, leg):
    s = "l" if leg[0] == "L" else "r"
    b = ("paw_" if leg[1] == "F" else "toe_") + s
    pts = np.array([Pp[b], T[b]])
    i = int(np.argmin(pts[:, 2]))
    return pts[i], b


def rest_contact_z(rig, leg):
    s = "l" if leg[0] == "L" else "r"
    b = ("paw_" if leg[1] == "F" else "toe_") + s
    return min(rig.head0[b][2], rig.tail0[b][2])


# (parent bone, child bone, the sign of the joint's flexion about the body's left axis, how far past straight it may go:
# a dog's carpus is ~20 deg past straight standing and up to ~55 deg under load at the trot, the others hardly)
JOINTS = {"elbow": ("upperarm", "forearm", -1.0, 5.0), "carpus": ("forearm", "hand", 1.0, 55.0),
          "stifle": ("thigh", "shin", 1.0, 5.0), "hock": ("shin", "foot", -1.0, 5.0)}


def bend(rig, D, a, b, side):
    """Signed angle (deg) from bone a's direction to bone b's about the body's side axis."""
    da = D[a + "_" + side] @ rig.dir0[a + "_" + side]
    db = D[b + "_" + side] @ rig.dir0[b + "_" + side]
    # (about the side axis of the leg's own girdle, the chest's or the pelvis': the root's misread a leg folded on
    # a body bent round in a ring, sleeping)
    y = D["chest" if a in ("upperarm", "forearm") else "pelvis"] @ np.array([0.0, 1.0, 0.0])
    da = da - y * (da @ y)
    db = db - y * (db @ y)
    c = np.cross(da, db) @ y
    return math.degrees(math.atan2(c, da @ db))


def yaw_pitch(R):
    f = R @ np.array([1.0, 0, 0])
    return math.degrees(math.atan2(f[1], f[0])), math.degrees(math.atan2(f[2], math.hypot(f[0], f[1])))


def check_clip(rig, lib, name):
    T, looped, fn = lib.clips[name]
    speed = lib.speeds.get(name, 0.0)
    if name == "Rub":
        speed = lib.speeds["Walk"] * 0.5
    H = rig.H
    n = max(int(round(T * HZ)), 2)
    ts = np.arange(n + 1) / HZ * (T / (n / HZ))
    frames = []
    for t in ts:
        p = fn(min(t, T if looped else T))
        D, Pp, Tl = world(rig, p)
        frames.append((p, D, Pp, Tl))
    out = dict(name=name, T=T, loop=looped, speed=speed)
    # ---- feet
    slide, sink, flt, reach = [], 0.0, 0.0, 0.0
    lowest = []
    for leg in GA.LEGS:
        z0 = rest_contact_z(rig, leg)
        cs = np.array([contact(rig, f[2], f[3], leg)[0] for f in frames])
        h = cs[:, 2] - z0
        sink = min(sink, float(h.min()))
        lowest.append(h)
        # each end of the toes on its own (the lowest of the two jumps from one to the other when the paw lies flat:
        # a toe's length in a sample, counted as a slide): planted, an end within 0.4% of the withers of the paw's
        # lowest in the clip (and near the ground), the slide the fastest planted end
        s_ = "l" if leg[0] == "L" else "r"
        tb = ("paw_" if leg[1] == "F" else "toe_") + s_
        dt = ts[1] - ts[0]
        hv = np.full(len(ts), -1.0)
        for ends in (np.array([f[2][tb] for f in frames]), np.array([f[3][tb] for f in frames])):
            he = ends[:, 2] - z0
            planted = (he < h.min() + 0.004 * H) & (he < 0.03 * H)
            # (not the samples next to a lifted one: the finite difference there straddles the lift)
            planted[1:-1] &= planted[:-2] & planted[2:]
            planted[0] = planted[-1] = False       # (one-sided differences there)
            v = np.gradient(ends, dt, axis=0)
            v[:, 0] += speed
            hv = np.where(planted, np.maximum(hv, np.hypot(v[:, 0], v[:, 1])), hv)
        if (hv >= 0).any():
            slide.extend(hv[hv >= 0].tolist())
        # IK reach: where the pose wanted the paw (foot targets) and where it is
        s = "l" if leg[0] == "L" else "r"
        jb = ("paw_" if leg[1] == "F" else "toe_") + s
        for p, D, Pp, Tl in frames[::4]:
            L = p["legs"][leg]
            if "foot" in L and "mode" not in L and "body" not in L and "fk" not in L and not L.get("hock"):
                tgt = np.asarray(L["foot"], float)
                if L.get("frame") == "body":
                    tgt = D["root"] @ tgt + Pp["root"]
                reach = max(reach, float(np.linalg.norm(Pp[jb] - tgt)))
    low = np.min(np.array(lowest), axis=0)
    flt = float(low.max())
    sl = np.array(slide) if slide else np.zeros(1)
    if speed > 0:
        out["slide_mean"] = float(sl.mean() / speed * 100)
        out["slide_max"] = float(np.percentile(sl, 98) / speed * 100)
    else:
        out["slide_mean"] = float(sl.mean() * 100)      # cm/s
        out["slide_max"] = float(np.percentile(sl, 98) * 100)
    out["sink"] = sink * 100
    out["float"] = flt * 100
    out["reach"] = reach * 100
    # ---- joints
    flips, ranges = {}, {}
    for j, (a, b, sg, ok) in JOINTS.items():
        vals = []
        for s in ("l", "r"):
            vals += [sg * bend(rig, f[1], a, b, s) for f in frames]
        vals = np.array(vals)
        flips[j] = float(max(0.0, -vals.min() - ok))
        ranges[j] = (float(vals.min()), float(vals.max()))
    out["flip"] = max(flips.values())
    out["flip_joint"] = max(flips, key=flips.get)
    out["ranges"] = ranges
    # ---- life: spine, neck, head, tail
    sp_side, sp_pitch, hz, hp, hy, tl, tr = [], [], [], [], [], [], []
    for p, D, Pp, Tl in frames:
        Rr = D["root"].T
        y1, p1 = yaw_pitch(Rr @ D["pelvis"])
        y2, p2 = yaw_pitch(Rr @ D["chest"])
        sp_side.append(y2 - y1)
        sp_pitch.append(p2 - p1)
        hz.append(Pp["head"][2])
        y3, p3 = yaw_pitch(D["head"])
        hp.append(p3)
        hy.append(y3)
        tl.append(Tl[rig.tails[-1]][1])
        tr.append(Tl[rig.tails[0]][1])
    std = lambda a: float(np.std(a))  # noqa: E731
    out["spine_side"] = std(sp_side)
    out["spine_pitch"] = std(sp_pitch)
    out["head_bob"] = std(hz) * 100
    out["head_pitch"] = std(hp)
    out["head_yaw"] = std(hy)
    out["tail_sway"] = std(tl) * 100
    out["muzzle"] = float(np.mean(hp))
    # tail lag: phase of the tip's sway behind the root's (first harmonic over the clip)
    if looped and std(tl) > 1e-4 and std(tr) > 1e-5:
        k = np.exp(-2j * np.pi * np.arange(len(tl)) / (len(tl) - 1))
        a1, a0 = np.sum((np.array(tl) - np.mean(tl)) * k), np.sum((np.array(tr) - np.mean(tr)) * k)
        out["tail_lag"] = float((math.degrees(np.angle(a0) - np.angle(a1)) + 360) % 360)
    else:
        out["tail_lag"] = float("nan")
    # ---- the baked seam (frames as build_animal bakes them)
    if looped:
        fr = lib.sample(name, 30)
        bones = [b for b in rig.head0 if b != "root"]
        P = np.array([[world(rig, p)[1][b] for b in bones] for p in fr])
        # the engine wraps at (frames - 1) / 30: the last baked frame must be the first again (seam, cm), and the
        # motion through the wrap as smooth as anywhere inside (vseam: the worst bone's acceleration over the wrap,
        # (P[-2], P[0], P[1]), against the 95th percentile of the same inside the clip)
        out["seam"] = float(np.max(np.linalg.norm(P[-1] - P[0], axis=1))) * 100
        acc = np.max(np.linalg.norm(P[2:-1] - 2 * P[1:-2] + P[:-3], axis=2), axis=1)
        wrap = float(np.max(np.linalg.norm(P[1] - 2 * P[0] + P[-2], axis=1)))
        # (a jolt under 0.3 mm per frame per frame is invisible however still the clip is otherwise)
        out["vseam"] = wrap / max(float(np.percentile(acc, 95)), 1e-4) if len(acc) and wrap > 3e-4 else 0.0
        out["frames"] = len(fr)
    else:
        out["seam"] = out["vseam"] = 0.0
        out["frames"] = len(lib.sample(name, 30))
    return out


def fails(o):
    bad = []
    if o["name"] in LOCO:
        if o["slide_mean"] > LIM["slide_mean"]:
            bad.append("slide %.1f%%" % o["slide_mean"])
        if o["slide_max"] > LIM["slide_max"]:
            bad.append("slide max %.1f%%" % o["slide_max"])
    if o["seam"] > LIM["seam"]:
        bad.append("seam %.2f cm" % o["seam"])
    if o["vseam"] > LIM["vseam"]:
        bad.append("a jolt over the wrap (x%.1f)" % o["vseam"])
    if o["sink"] < LIM["sink"]:
        bad.append("paw %.1f cm in the ground" % o["sink"])
    if o["name"] in STANDING + ("Walk", "Stalk") and o["float"] > LIM["float"] * (3 if o["name"] in ("Hiss",) else 1):
        bad.append("floats %.1f cm" % o["float"])
    if o["reach"] > LIM["reach"]:
        bad.append("IK miss %.1f cm" % o["reach"])
    if o["flip"] > LIM["flip"]:
        bad.append("%s bent the wrong way %.0f deg" % (o["flip_joint"], o["flip"]))
    return bad


def main(argv):
    check = "--check" in argv
    args = [a for a in argv if not a.startswith("--")]
    breeds = [a for a in args if a in AN.BREEDS] or list(BREEDS)
    clips = [a for a in args if a not in AN.BREEDS]
    nbad = 0
    hdr = "%-10s %5s %4s %6s | %6s %6s | %5s %5s | %5s %5s %5s | %5s | %5s %5s %5s %5s %5s %5s %4s" % (
        "clip", "sec", "frm", "m/s", "slide", "s.max", "seam", "vseam", "sink", "float", "reach", "flip",
        "sp.sd", "sp.pt", "h.bob", "h.pit", "t.sw", "t.lag", "muz")
    for b in breeds:
        B = AN.BREEDS[b]
        B["name"] = b
        rig = GA.Rig(B)
        lib = GA.Library(rig)
        print("\n== %s (withers %.0f cm)" % (b, rig.H * 100))
        print(hdr)
        for name in lib.clips:
            if clips and name not in clips:
                continue
            o = check_clip(rig, lib, name)
            bad = fails(o)
            nbad += bool(bad)
            print("%-10s %5.2f %4d %6.2f | %6.1f %6.1f | %5.2f %5.2f | %5.1f %5.1f %5.1f | %5.0f | %5.1f %5.1f %5.2f %5.1f %5.1f %5.0f %4.0f %s" % (
                name, o["T"], o["frames"], o["speed"], o["slide_mean"], o["slide_max"], o["seam"], o["vseam"], o["sink"],
                o["float"], o["reach"], o["flip"], o["spine_side"], o["spine_pitch"], o["head_bob"], o["head_pitch"],
                o["tail_sway"], o["tail_lag"], o["muzzle"], ("  <- " + "; ".join(bad)) if bad else ""))
    print("\nslide: %% of the clip's speed while planted (cm/s for still clips); seam: cm, vseam: the jolt over the wrap against the clip's own (1 = as smooth); sink, float, reach cm;"
          "\nflip: deg a joint bends past straight beyond its allowance; sp.sd / sp.pt: spine side bend / pitch std deg; h.bob cm, h.pit deg;"
          "\nt.sw: tail tip sway std cm; t.lag: tail tip phase behind its root, deg; muz: the skull's mean elevation, deg")
    if check:
        print("%d clips over the limits" % nbad)
        return 1 if nbad else 0
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
