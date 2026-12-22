"""The wolf's body out of the laika's (2026-12-18): the laika is a hi3d model of a wolf-grey dog (gen/Laika/gen.json), so
its generated shape, coat and normal map, as exported back out of Unreal (gen/Laika/ue, unreal/scripts/
export_animal_source.py Laika), are warped to a wolf's proportions: longer legs, a longer muzzle, shorter ears, a
narrower chest, a heavier ruff. The UVs stay, so the laika's textures fit as they are. Nothing here is generated anew.

    python3 blender/animals/wolf_from_laika.py <gen/Laika/ue folder>
    Blender -b --python blender/animals/build_animal.py -- Wolf --gen

Writes gen/Wolf/ue/ (local, like every ue/ folder) and gen/Wolf/head.json (the laika's hand-read mouth line and eye,
carried through the same warp). A gen/Wolf/model.glb, when there is one, takes the place of all this.
"""
import json
import os
import shutil
import sys
import types

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.modules.setdefault("openvdb", types.ModuleType("openvdb"))     # only the sculpt needs it, not the joints
import anatomy as AN  # noqa: E402

OUT = os.path.join(HERE, "gen", "Wolf", "ue")
# 2026-12-22 (Dima: "the wolves in the trailer look bad"): v1 only stretched the legs (thin stilts), the muzzle (still
# a narrow laika's) and squashed the ears. v2, all in the laika's centimetres (x forward, z up, the feet at 0):
LEG_Z, LEGS = 30.0, 1.12            # below this height is leg, and how much longer it gets
LEG_THICK = 1.30                    # forearm and gaskin fuller (side view; across 0.6 of it), the paws bigger
HEAD_C, HEAD = (31.0, 0.0, 66.0), 1.10    # the whole head grows about the poll
MUZZLE_X, MUZZLE, MUZZLE_W = 43.0, 1.36, 1.22   # forward of the eyes: longer, broader, a little deeper
EAR_B, EARS = (37.0, 6.0, 75.0), (0.86, 0.86, 0.72)   # each ear about its base: smaller, lower, rounder
EAR_OUT = 1.3                       # cm further apart
RUFF = 1.20                         # the neck's mane across, the hackles up, the throat ruff down
TAIL_X0, TAIL_X1 = -31.0, -36.0    # the tail is rebuilt behind TAIL_X1, blended in up to TAIL_X0
TAIL_A = (42.0, 72.0)               # its angle under the horizontal at the root and at the tip (deg): it hangs
TAIL_LEN, TAIL_R = 26.0, (5.2, 6.6, 4.0)   # cm along it; its radius at the root, the middle and the tip: even, bushy


def ease(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def band(x, a, b, c, d):
    return ease(a, b, x) * (1 - ease(c, d, x))


def leg_centres(P):
    """Each leg's centre line (x, |y| by height) from the laika's own leg columns, for thickening them about it."""
    out = {}
    for name, sel in (("F", P[:, 0] > 8), ("H", (P[:, 0] < -8) & (P[:, 0] > -40))):
        q = P[sel & (np.abs(P[:, 1]) > 3.5) & (P[:, 2] < 27)]
        zs = np.arange(0, 27, 1.5)
        cx = np.array([np.median(q[np.abs(q[:, 2] - z) < 1.5][:, 0]) for z in zs])
        cy = np.array([np.median(np.abs(q[np.abs(q[:, 2] - z) < 1.5][:, 1])) for z in zs])
        k = np.polyfit(zs[6:], cx[6:], 1), np.polyfit(zs[6:], cy[6:], 1)   # carried on up past the belly
        out[name] = (zs, cx, cy, k)
    return out


LEGC = None
TAILW = None


def leg_at(name, z):
    zs, cx, cy, (kx, ky) = LEGC[name]
    return (np.where(z < zs[-1], np.interp(z, zs, cx), np.polyval(kx, z)),
            np.where(z < zs[-1], np.interp(z, zs, cy), np.polyval(ky, z)))


def warp(P):
    """Laika's centimetres -> the wolf's proportions, still at the laika's scale. Displacements are summed from the
    laika's own positions, so the regions blend and a single point (the mouth line, the eye) goes the same way."""
    x, y, z = P[:, 0], P[:, 1], P[:, 2]
    d = np.zeros_like(P)
    # the head about the poll
    head = ease(24, 32, x) * ease(50, 58, z)
    d += (P - np.array(HEAD_C)) * (HEAD - 1) * head[:, None]
    # the muzzle: longer, broader, deeper
    muz = ease(MUZZLE_X - 4, MUZZLE_X + 1, x) * ease(52, 56, z)
    d[:, 0] += np.maximum(x - MUZZLE_X, 0) * (MUZZLE - 1) * HEAD * ease(50, 56, z)
    d[:, 1] += y * (MUZZLE_W - 1) * muz * (1 - 0.35 * ease(48, 54, x))
    d[:, 2] += (z - 64.0) * 0.08 * muz
    # the ears, each about its base
    for sgn in (1, -1):
        b = np.array([EAR_B[0], EAR_B[1] * sgn, EAR_B[2]])
        ear = ease(EAR_B[2] - 2.0, EAR_B[2] + 2.5, z) * band(x, 27, 30, 44, 47) * ease(-0.5, 2.5, y * sgn)
        d += ((P - b) * (np.array(EARS) - 1) + np.array([0, EAR_OUT * sgn, -1.2])) * ear[:, None]
    # the neck's mane: fuller across, the hackles up, the throat ruff down and out
    ruff = band(x, 10, 17, 33, 39) * band(z, 40, 48, 72, 77)
    d[:, 1] += y * (RUFF - 1) * ruff
    d[:, 2] += 2.2 * ruff * ease(55, 66, z) - 2.0 * ruff * (1 - ease(48, 56, z))
    # the trunk: the chest narrower, the loin tucked up (the chest reads deep)
    trunk = ease(32, 42, z) * band(x, -34, -26, 14, 24)
    d[:, 1] -= y * 0.07 * trunk
    loin = band(x, -24, -16, -4, 4) * (1 - ease(36, 42, z)) * ease(26, 30, z) * (1 - ease(5, 9, np.abs(y)))
    d[:, 2] += 2.6 * loin
    # the legs: fuller forearms and gaskins, the slim wrist and hock, big paws, all about each leg's own centre
    for name, sel in (("F", ease(2, 8, x)), ("H", (1 - ease(-8, -2, x)) * ease(-42, -38, x))):
        cx, cy = leg_at(name, z)
        prof = np.interp(z, [0, 3, 6, 9, 13, 18, 26, 32, 38], [1.16, 1.14, 1.04, 1.04, 1.22, LEG_THICK, LEG_THICK, 1.12, 1.0])
        w = sel * ease(2.5, 4.5, np.abs(y)) * (1 - ease(34, 40, z)) * (1 - ease(6, 10, np.abs(x - cx)))
        f = (prof - 1) * w
        d[:, 0] += (x - cx) * f
        d[:, 1] += (np.abs(y) - cy) * np.sign(y) * f * 0.85
    Q = P + d
    q = Q[:, 2]
    Q[:, 2] = np.where(q < LEG_Z, q * LEGS, q + LEG_Z * (LEGS - 1))
    return Q


def rebuild_tail(P, sel):
    """The laika's tail (a thin stalk out behind ending in a big lumpy tuft, hi3d's) as a wolf's: hanging down, straight,
    evenly bushy. A bend, not a re-slicing: each tail vertex keeps its place along the tail's own (smoothed) centre line
    and its offset across it (in the side plane and sideways); the centre line is laid down anew, from the root's own
    slope easing to TAIL_A[1] under the horizontal, and the offsets are evened out to a smooth radius."""
    x, y, z = P[:, 0], P[:, 1], P[:, 2]
    # behind the rump and off the hind legs (their backs reach x -34 below z 27)
    T = sel & (x < TAIL_X0 + 1) & (np.abs(y) < 13) & (z > 12) & ((z > 30) | (x < -38)) & ((np.abs(y) < 7.5) | (x < -40))
    xs = np.arange(np.floor(x[T].min()), TAIL_X0 + 2, 1.0)
    cy, cz = [], []
    for xv in xs:
        q = T & (np.abs(x - xv) < 1.0)
        cy.append(np.mean(y[q]) if q.sum() >= 4 else np.nan)
        cz.append((z[q].min() + z[q].max()) / 2 if q.sum() >= 4 else np.nan)
    cy, cz = np.array(cy), np.array(cz)
    ok = ~np.isnan(cz)
    cy, cz = np.interp(xs, xs[ok], cy[ok]), np.interp(xs, xs[ok], cz[ok])
    k5 = np.ones(7) / 7
    cz = np.convolve(np.pad(cz, 3, mode="edge"), k5, "valid")
    cy = np.convolve(np.pad(cy, 3, mode="edge"), k5, "valid")
    # the old centre line, root first, by arc length
    C = np.stack([xs, cz], 1)[::-1]
    Cy = cy[::-1]
    seg = np.linalg.norm(np.diff(C, axis=0), axis=1)
    S = np.concatenate([[0], np.cumsum(seg)])
    Ltot = S[-1]
    tang = np.diff(C, axis=0) / seg[:, None]
    # each vertex: nearest segment in the side plane -> arc s, offset across (normal) in the plane
    best = np.full(len(P), 1e9)
    sv, on = np.zeros(len(P)), np.zeros(len(P))
    pxz = np.stack([x, z], 1)
    for i in range(len(seg)):
        d = pxz - C[i]
        t = np.clip(d @ tang[i] / seg[i], 0, 1)
        q = C[i] + t[:, None] * (C[i + 1] - C[i])
        dist = np.linalg.norm(pxz - q, axis=1)
        m = dist < best
        best = np.where(m, dist, best)
        sv = np.where(m, S[i] + t * seg[i], sv)
        nrm = np.array([-tang[i][1], tang[i][0]])
        on = np.where(m, (pxz - q) @ nrm, on)
    oy = y - np.interp(sv, S, Cy)
    # the old radius along it (median offset per span), smoothed
    sb = np.linspace(0, Ltot, 24)
    r0 = np.array([np.median(np.hypot(on, oy)[T & (np.abs(sv - v) < Ltot / 30)]) if (T & (np.abs(sv - v) < Ltot / 30)).sum() > 6
                   else np.nan for v in sb])
    okr = ~np.isnan(r0)
    r0 = np.convolve(np.pad(np.interp(sb, sb[okr], r0[okr]), 2, mode="edge"), np.ones(5) / 5, "valid")
    # the new centre line: same root, from the root's own slope down to TAIL_A[1]
    a_root = np.degrees(np.arctan2(-tang[:4, 1].mean(), -tang[:4, 0].mean()))
    L = TAIL_LEN
    ss = np.linspace(0, 1, 240)
    A = np.radians(a_root + (TAIL_A[1] - a_root) * ease(0.0, 0.7, ss))
    step = L / (len(ss) - 1)
    Nx = C[0, 0] - np.concatenate([[0], np.cumsum(np.cos(A[:-1]) * step)])
    Nz = C[0, 1] - np.concatenate([[0], np.cumsum(np.sin(A[:-1]) * step)])
    u = np.clip(sv / Ltot, 0, 1)
    a = np.interp(u, ss, A)
    tx, tz = -np.cos(a), -np.sin(a)                 # the new tangent (back and down)
    nx, nz = -tz, tx                                # its normal in the side plane (the old normal's side)
    tr = np.interp(u, [0, 0.5, 1], TAIL_R) * (1 - 0.7 * ease(0.88, 1.0, u))
    kk = np.clip(tr / np.maximum(np.interp(sv, sb, r0), 0.5), 0.6, 2.0)
    X = np.interp(u, ss, Nx) + on * kk * nx
    Z = np.interp(u, ss, Nz) + on * kk * nz
    Y = oy * kk
    w = (T * ease(TAIL_X0, TAIL_X1, x)).astype(float)
    Q = P.copy()
    Q[:, 0] = x + (X - x) * w
    Q[:, 1] = y + (Y - y) * w
    Q[:, 2] = z + (Z - z) * w
    print("WOLF tail: old %.1f cm long, root slope %.0f deg, radius %.1f-%.1f cm" % (Ltot, a_root, r0.min(), r0.max()))
    return Q, w


def smooth_tail(Q, P0, faces, it=6, w=None):
    """The laika's tail was lumpy (hi3d's tufts, then decimated): a few Laplacian passes over the tail's own vertices
    (or over the vertices weighted by w)."""
    n = len(Q)
    nb = [[] for _ in range(n)]
    for f in faces:
        for i in range(3):
            nb[f[i]].append(f[(i + 1) % 3])
            nb[f[(i + 1) % 3]].append(f[i])
    w = TAILW if w is None else w
    idx = np.nonzero(w > 0)[0]
    for _ in range(it):
        Q2 = Q.copy()
        for i in idx:
            if nb[i]:
                Q2[i] = Q[i] + (Q[nb[i]].mean(0) - Q[i]) * 0.5 * w[i]
        Q = Q2
    return Q


def lint(P0, Q, faces):
    """The warp's glitch check (texture stretch and folds; the UVs are the laika's, so a face's texel density goes with
    its area): faces stretched over 2x in area (or 1.6x in length) and faces turned over (a fold) are counted and the
    worst listed; the tail's rebuilt part is expected to stretch along it, the rest should not."""
    F = np.array(faces)
    a0 = np.cross(P0[F[:, 1]] - P0[F[:, 0]], P0[F[:, 2]] - P0[F[:, 0]])
    a1 = np.cross(Q[F[:, 1]] - Q[F[:, 0]], Q[F[:, 2]] - Q[F[:, 0]])
    n0, n1 = np.linalg.norm(a0, axis=1), np.linalg.norm(a1, axis=1)
    ok = n0 > 1e-6
    ratio = np.where(ok, n1 / np.maximum(n0, 1e-9), 1.0)
    edge = lambda P: np.max(np.stack([np.linalg.norm(P[F[:, i]] - P[F[:, (i + 1) % 3]], axis=1) for i in range(3)], 1), 1)
    lr = edge(Q) / np.maximum(edge(P0), 1e-9)
    tail = TAILW[F].max(1) > 0.5
    flip = ok & ((a0 * a1).sum(1) < 0) & ~tail

    def facing_wrong(P, n):
        """Tail faces whose normal points the other way from most (a fold or a tuck), by the side of the local axis."""
        cen = P[F[tail]].mean(1)
        tv = P[TAILW > 0.5]
        bad = []
        for c, nn in zip(cen, n[tail]):
            near = tv[np.linalg.norm(tv - c, axis=1) < 7]
            bad.append(len(near) >= 10 and nn @ (c - near.mean(0)) > 0)
        return int(np.sum(bad))
    out = {"faces": int(len(F)), "area_x2": int(((ratio > 2.0) & ~tail).sum()), "length_x1.6": int(((lr > 1.6) & ~tail).sum()),
           "tail_area_x2": int(((ratio > 2.0) & tail).sum()), "flipped_not_tail": int(flip.sum()),
           "tail_faces_turned_laika": facing_wrong(P0, a0), "tail_faces_turned_wolf": facing_wrong(Q, a1),
           "degenerate": int((n1 < 1e-6).sum() - (n0 < 1e-6).sum()), "area_p99": round(float(np.quantile(ratio, 0.99)), 2),
           "area_max_not_tail": round(float(ratio[~tail].max()), 2)}
    print("WOLF lint", out)
    return out


def main():
    global LEGC
    src = sys.argv[1]
    os.makedirs(OUT, exist_ok=True)
    lines = open(os.path.join(src, "SK_Laika.obj")).read().split("\n")
    vi = [i for i, l in enumerate(lines) if l.startswith("v ")]
    src_v = [lines[i] for i in vi]
    P0 = np.array([[float(t) for t in lines[i].split()[1:4]] for i in vi])
    faces, mat = [], None
    for l in lines:
        if l.startswith("usemtl"):
            mat = l.split()[1]
        elif l.startswith("f ") and mat == "Body":
            faces.append([int(t.split("/")[0]) - 1 for t in l.split()[1:4]])
    LEGC = leg_centres(P0[np.unique(np.array(faces))])
    global TAILW
    body = np.zeros(len(P0), bool)
    body[np.unique(np.array(faces))] = True
    Pt, TAILW = rebuild_tail(P0, body)
    Q = smooth_tail(warp(Pt), P0, faces, it=6)
    lint(P0, Q, faces)
    for i, p in zip(vi, Q):
        lines[i] = "v %.5f %.5f %.5f" % tuple(p)
    open(os.path.join(OUT, "SK_Wolf.obj"), "w").write("\n".join(lines))
    h = json.load(open(os.path.join(HERE, "gen", "Laika", "head.json")))
    tex = os.path.join(OUT, "T_Wolf_grey.png")
    shutil.copyfile(os.path.join(src, "T_Laika_wolf.png"), tex)
    import wolf_coat
    eyes = wolf_coat.find_eyes(os.path.join(src, "T_Laika_wolf.png"))
    if "--no-coat" not in sys.argv:
        wolf_coat.recolour(lines, P0, faces, tex, eyes_uv=eyes)
    # the laika's dark brown irises as a wolf's amber ones
    wolf_coat.paint_eyes(os.path.join(src, "T_Laika_wolf.png"), tex, eyes)
    shutil.copyfile(os.path.join(src, "T_Laika_Normal.png"), os.path.join(OUT, "T_Wolf_Normal.png"))
    # gen_fit.orient's own scale and shift (feet on the ground, the head's top at the breed's gen_top, centred between
    # the paws)
    Qb = Q[np.unique(np.array(faces))]
    target = float(AN.BREEDS["Wolf"].get("gen_top", AN.BREEDS["Wolf"]["joints"]["ear_end"][2]))
    z0 = Qb[:, 2].min()
    s = target / (Qb[:, 2].max() - z0)
    feet = Qb[(Qb[:, 2] - z0) * s < target * 0.06]
    x0 = (feet[:, 0].min() + feet[:, 0].max()) / 2

    def carry(p):
        q = warp(np.array([[p[0] * 100, 0.0, p[1] * 100]]))[0]
        return [round(float((q[0] - x0) * s), 4), round(float((q[2] - z0) * s), 4)]
    out = {"note": "the laika's hand-read eye and mouth line (gen/Laika/head.json) through wolf_from_laika.py's warp; "
                   "read it anew by hand if a generated model.glb takes the body's place",
           "eye": carry(h["eye"]), "mouth": [carry(p) for p in h["mouth"]]}
    json.dump(out, open(os.path.join(HERE, "gen", "Wolf", "head.json"), "w"), indent=1)
    back = Qb[np.abs(Qb[:, 0] - 10) < 5]
    print("WOLF back %.1f cm, top %.1f cm, length %.1f cm, nose-eye %.1f cm" % (
        (np.quantile(back[:, 2], 0.98) - z0) * s * 100, target * 100, np.ptp(Qb[:, 0]) * s * 100,
        (Qb[:, 0].max() - warp(np.array([[h["eye"][0] * 100, 0, h["eye"][1] * 100]]))[0, 0]) * s * 100), out)


main()
