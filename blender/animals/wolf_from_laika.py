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
LEG_Z, LEGS = 30.0, 1.15            # cm: below this height is leg, and how much longer it gets
MUZZLE_X, MUZZLE = 45.0, 1.20       # forward of the eyes
IRIS_R = 0.50                       # cm round the eye where the iris is looked for
CROWN_Z, EARS = 75.0, 0.84          # above the skull's crown: the ears


def ease(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def warp(P):
    """Laika's centimetres (x forward, z up, the feet at 0) -> the wolf's proportions, still at the laika's scale."""
    x, y, z = P[:, 0].copy(), P[:, 1].copy(), P[:, 2].copy()
    trunk = ease(32, 42, z) * (1 - ease(14, 24, x)) * ease(-34, -26, x)
    ruff = ease(44, 52, z) * (1 - ease(70, 76, z)) * ease(14, 24, x) * (1 - ease(38, 43, x))
    y *= (1 - 0.07 * trunk) * (1 + 0.09 * ruff)
    x = np.where(x > MUZZLE_X, MUZZLE_X + (x - MUZZLE_X) * MUZZLE, x)
    z = np.where(z > CROWN_Z, CROWN_Z + (z - CROWN_Z) * EARS, z)
    z = np.where(z < LEG_Z, z * LEGS, z + LEG_Z * (LEGS - 1))
    return np.stack([x, y, z], 1)


def amber_eyes(lines, P, eye, src, dst):
    """The laika's dark brown irises to a wolf's amber: the texels of the faces round each eye, by how brown they are
    (the pupil, the glint and the black lid rims stay)."""
    vt = np.array([[float(t) for t in l.split()[1:3]] for l in lines if l.startswith("vt ")])
    im = np.asarray(Image.open(src).convert("RGB")).astype(float) / 255.0
    n = im.shape[0]
    E = np.array([eye[0] * 100, eye[1] * 100])
    mask = np.zeros((n, n), bool)
    for l in lines:
        if not l.startswith("f "):
            continue
        c = [t.split("/") for t in l.split()[1:4]]
        p = P[[int(a[0]) - 1 for a in c]]
        if np.abs(p[:, 1]).min() < 1.0 or np.hypot(p[:, 0] - E[0], p[:, 2] - E[1]).min() > 3.0:
            continue
        uv = vt[[int(a[1]) - 1 for a in c]] * [n, -n] + [0, n]
        lo, hi = np.floor(uv.min(0)).astype(int), np.ceil(uv.max(0)).astype(int)
        gx, gy = np.meshgrid(np.arange(max(lo[0], 0), min(hi[0], n - 1) + 1), np.arange(max(lo[1], 0), min(hi[1], n - 1) + 1))
        T = np.array([uv[1] - uv[0], uv[2] - uv[0]]).T
        if abs(np.linalg.det(T)) < 1e-9:
            continue
        ab = np.einsum("ij,j...->i...", np.linalg.inv(T), np.stack([gx + 0.5 - uv[0, 0], gy + 0.5 - uv[0, 1]]))
        q = p[0] + ab[0][..., None] * (p[1] - p[0]) + ab[1][..., None] * (p[2] - p[0])
        ins = (ab[0] >= -0.02) & (ab[1] >= -0.02) & (ab.sum(0) <= 1.02)
        ins &= np.hypot(q[..., 0] - E[0], q[..., 2] - E[1]) < IRIS_R
        mask[gy[ins], gx[ins]] = True
    lum = im[..., 0] * 0.2126 + im[..., 1] * 0.7152 + im[..., 2] * 0.0722
    brown = np.clip((im[..., 0] - im[..., 2]) / np.maximum(im[..., 0], 1e-3) / 0.35, 0, 1)
    k = mask * brown * ease(0.05, 0.12, lum) * (1 - ease(0.42, 0.55, lum))
    amber = np.array([0.86, 0.58, 0.16]) * np.clip(lum * 2.6, 0, 0.85)[..., None]
    out = im * (1 - k[..., None]) + amber * k[..., None]
    Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8)).save(dst)
    ys, xs = np.nonzero(mask)
    print("WOLF iris texels", int((k > 0.3).sum()), "of", int(mask.sum()), "x", xs.min(), xs.max(), "y", ys.min(), ys.max())


def main():
    src = sys.argv[1]
    os.makedirs(OUT, exist_ok=True)
    lines = open(os.path.join(src, "SK_Laika.obj")).read().split("\n")
    vi = [i for i, l in enumerate(lines) if l.startswith("v ")]
    src_v = [lines[i] for i in vi]
    Q = warp(np.array([[float(t) for t in lines[i].split()[1:4]] for i in vi]))
    for i, p in zip(vi, Q):
        lines[i] = "v %.5f %.5f %.5f" % tuple(p)
    open(os.path.join(OUT, "SK_Wolf.obj"), "w").write("\n".join(lines))
    h = json.load(open(os.path.join(HERE, "gen", "Laika", "head.json")))
    amber_eyes(lines, np.array([[float(t) for t in l.split()[1:4]] for l in src_v]), h["eye"],
               os.path.join(src, "T_Laika_wolf.png"), os.path.join(OUT, "T_Wolf_grey.png"))
    shutil.copyfile(os.path.join(src, "T_Laika_Normal.png"), os.path.join(OUT, "T_Wolf_Normal.png"))
    # gen_fit.orient's own scale and shift (feet on the ground, the ears' tips at the breed's, centred between the paws)
    target = float(AN.BREEDS["Wolf"]["joints"]["ear_end"][2])
    z0 = Q[:, 2].min()
    s = target / (Q[:, 2].max() - z0)
    feet = Q[(Q[:, 2] - z0) * s < target * 0.06]
    x0 = (feet[:, 0].min() + feet[:, 0].max()) / 2

    def carry(p):
        q = warp(np.array([[p[0] * 100, 0.0, p[1] * 100]]))[0]
        return [round(float((q[0] - x0) * s), 4), round(float((q[2] - z0) * s), 4)]
    out = {"note": "the laika's hand-read eye and mouth line (gen/Laika/head.json) through wolf_from_laika.py's warp; "
                   "read it anew by hand if a generated model.glb takes the body's place",
           "eye": carry(h["eye"]), "mouth": [carry(p) for p in h["mouth"]]}
    json.dump(out, open(os.path.join(HERE, "gen", "Wolf", "head.json"), "w"), indent=1)
    print("WOLF back %.1f cm, ears %.1f cm, length %.1f cm" % (
        (np.quantile(Q[np.abs(Q[:, 0] - 10) < 5][:, 2], 0.98) - z0) * s * 100, target * 100, np.ptp(Q[:, 0]) * s * 100), out)


main()
