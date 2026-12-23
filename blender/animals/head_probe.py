"""Proposes a generated dog's gen/<Breed>/head.json (its real lip line and eyes) from the body itself, for a breed that
has none (Maru, 2026-12-23: without one the mouth cut missed the lips, see build_animal.no_head_json).

    python3 blender/animals/head_probe.py Maru                    (pip bpy)
    Blender -b --python blender/animals/head_probe.py -- Maru     (Blender)
        [--src <SK_x.obj> --tex <T_x.png>]   another Unreal-style export (default gen/<Breed>/ue/, or model.glb)
        [--out <dir>]                        where the check renders go (default the source's folder)
        [--write]                            also save the proposal as gen/<Breed>/head.json (only after checking it)
        [--no-render]                        skip the check pictures

It loads the body exactly as build_animal.py --gen does (gen_fit: clean, orient, fit), so its numbers are in the frame
head.json is read in, then:
- the lip line: the muzzle cut in thin slices across x; on each side of each slice the outer width profile |y|(z) shows
  the lips as a groove (or a step in under the upper lip) and the texture as a dark line; the best height per slice,
  a robust straight line through them, the corner the backmost and the front the frontmost slice still on the line;
- the eyes: gen_fit.find_eyes (the dark painted eye in the texture) with the head bones moved onto the proposed lip
  line first (gen_fit.fit_head, as the build does), or failing that a wider search for the darkest blob on each side
  above the lips and behind the stop;
and writes gen/<Breed>/head.proposed.json plus head_probe_side.png and head_probe_front.png: red the lip line, small
red dots the per-slice finds, green rings the eyes. Look at them; nudge the numbers by hand where they are off.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bpy  # noqa: E402
import mathutils  # noqa: E402
import numpy as np  # noqa: E402

import anatomy as AN  # noqa: E402
import coats as CO  # noqa: E402
import gen_fit as GF  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
if not argv or argv[0].startswith("-"):
    raise SystemExit(__doc__)
BREED = argv[0]


def opt(name, default=None):
    for a in argv:
        if a.startswith(name + "="):
            return a.split("=", 1)[1]
    if name in argv and argv.index(name) + 1 < len(argv):
        return argv[argv.index(name) + 1]
    return default


B = AN.BREEDS[BREED]
GEN_DIR = os.path.join(ROOT, "blender", "animals", "gen", BREED)
UE = os.path.join(GEN_DIR, "ue")
SRC = opt("--src") or os.path.join(UE, "SK_%s.obj" % BREED)
TEX = opt("--tex") or os.path.join(UE, "T_%s_%s.png" % (BREED, CO.COATS[BREED][0]))
GLB = os.path.join(GEN_DIR, "model.glb")
OUT = opt("--out") or os.path.dirname(os.path.abspath(SRC))


def log(*a):
    print("HEADPROBE", BREED, *a, flush=True)


def load():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    if os.path.exists(GLB) and not opt("--src"):
        ob = GF.import_glb(GLB)
        log("body from", GLB)
    elif os.path.exists(SRC):
        if not os.path.exists(TEX):
            raise SystemExit("no texture %s (export_animal_source.py writes it next to the OBJ)" % TEX)
        ob = GF.import_ue(SRC, TEX)
        log("body from", SRC)
    else:
        raise SystemExit("no body for %s: run unreal/scripts/export_animal_source.py %s in Unreal first (writes %s)"
                         % (BREED, BREED, UE))
    # the same steps as build_animal.build_body_gen up to the head: the numbers land in head.json's frame
    GF.clean(ob)
    img = GF.base_color_image(ob)
    Q = GF.orient(ob, B)
    GF.fit(B, Q)
    return ob, img, Q


def surface_samples(ob, img, x_from, per_m2=2.5e6, size=1024):
    """Points spread over the skin in front of x_from (a 14k-triangle export has only a few vertices across the lips):
    positions, face normals and the texture's luminance under each (NaN without a texture)."""
    me = ob.data
    me.calc_loop_triangles()
    nt = len(me.loop_triangles)
    V = GF.verts(ob)
    tv = np.zeros(nt * 3, dtype=np.int64)
    me.loop_triangles.foreach_get("vertices", tv)
    tv = tv.reshape(-1, 3)
    tl = np.zeros(nt * 3, dtype=np.int64)
    me.loop_triangles.foreach_get("loops", tl)
    tl = tl.reshape(-1, 3)
    A, Bv, C = V[tv[:, 0]], V[tv[:, 1]], V[tv[:, 2]]
    keep = np.maximum(np.maximum(A[:, 0], Bv[:, 0]), C[:, 0]) > x_from
    A, Bv, C, tl = A[keep], Bv[keep], C[keep], tl[keep]
    cr = np.cross(Bv - A, C - A)
    area = np.linalg.norm(cr, axis=1) / 2
    Nf = cr / np.maximum(np.linalg.norm(cr, axis=1, keepdims=True), 1e-12)
    cnt = np.maximum(1, np.round(area * per_m2)).astype(int)
    fi = np.repeat(np.arange(len(A)), cnt)
    rng = np.random.default_rng(1)
    u, v = rng.random(len(fi)), rng.random(len(fi))
    flip = u + v > 1
    u, v = np.where(flip, 1 - u, u), np.where(flip, 1 - v, v)
    w0 = 1 - u - v
    P = A[fi] * w0[:, None] + Bv[fi] * u[:, None] + C[fi] * v[:, None]
    N = Nf[fi]
    lum = np.full(len(P), np.nan)
    if img is not None and me.uv_layers:
        uv = np.zeros(len(me.loops) * 2)
        me.uv_layers.active.data.foreach_get("uv", uv)
        uv = uv.reshape(-1, 2)
        UV = uv[tl[fi, 0]] * w0[:, None] + uv[tl[fi, 1]] * u[:, None] + uv[tl[fi, 2]] * v[:, None]
        im = img.copy()
        im.scale(size, size)
        px = np.array(im.pixels[:]).reshape(size, size, 4)[..., :3]
        bpy.data.images.remove(im)
        iy = np.clip((UV[:, 1] % 1.0) * (size - 1), 0, size - 1).astype(int)
        ix = np.clip((UV[:, 0] % 1.0) * (size - 1), 0, size - 1).astype(int)
        lum = px[iy, ix] @ np.array([0.2126, 0.7152, 0.0722])
    return P, N, lum


def lip_line(P, lum):
    """The lips along the muzzle's side profile: [(x, z, score, side)] per slice and side, and the fitted line."""
    J = B["joints"]
    Lh = float(np.linalg.norm(J["head_end"] - J["head"]))
    nose_x = float(P[:, 0].max())
    tip = P[(P[:, 0] > nose_x - 0.008) & (np.abs(P[:, 1]) < 0.025)]
    tip_z = float(tip[:, 2].mean())
    mz = float(B["muzzle"][2])
    zbin = max(0.0015, mz * 0.05)
    finds = []
    x = nose_x - max(0.006, Lh * 0.04)
    x_end = nose_x - Lh * 0.75
    step = max(0.002, Lh * 0.012)
    while x > x_end:
        sl = (np.abs(P[:, 0] - x) < step * 0.75) & (P[:, 2] < tip_z + mz * 0.6) & (P[:, 2] > tip_z - mz * 4.0)
        for side in (1, -1):
            S = sl & (P[:, 1] * side > mz * 0.15)
            if S.sum() < 12:
                continue
            z, y, lu = P[S, 2], P[S, 1] * side, lum[S]
            z0 = z.min()
            nb = int((z.max() - z0) / zbin) + 1
            if nb < 8:
                continue
            k = ((z - z0) / zbin).astype(int)
            ymax = np.full(nb, np.nan)
            dark = np.full(nb, np.nan)
            for b in range(nb):
                m = k == b
                if m.any():
                    ymax[b] = y[m].max()
                    outer = m & (y > ymax[b] - zbin * 2)
                    dark[b] = np.nanmin(lu[outer]) if np.isfinite(lu[outer]).any() else np.nan
            ok = np.isfinite(ymax)
            if ok.sum() < 6:
                continue
            idx = np.arange(nb)
            ymax = np.interp(idx, idx[ok], ymax[ok])
            w = max(2, int(round(mz * 0.35 / zbin)))
            groove = np.zeros(nb)
            stepin = np.zeros(nb)
            for b in range(w, nb - 1):
                above = ymax[b + 1:b + 1 + w].max()
                below = ymax[max(0, b - w):b].max()
                groove[b] = min(above, below) - ymax[b]
                stepin[b] = above - ymax[b]
            shape = np.maximum(groove, 0.5 * stepin) / max(mz * 0.12, 1e-4)
            if np.isfinite(dark).sum() > 3:
                d = np.where(np.isfinite(dark), dark, np.nanmedian(dark))
                darkness = np.clip((np.nanmedian(d) - d) / max(np.nanmedian(d), 0.05), 0, 1)
            else:
                darkness = np.zeros(nb)
            zc = z0 + (idx + 0.5) * zbin
            # the lips lie under the nose tip and above the chin's bottom
            allowed = (zc < tip_z - mz * 0.15) & (zc > z0 + mz * 0.35)
            score = np.where(allowed, np.clip(shape, 0, 2) + 1.2 * darkness, -1)
            b = int(np.argmax(score))
            if score[b] > 0.25:
                finds.append((float(x), float(zc[b]), float(score[b]), side))
        x -= step
    if len(finds) < 4:
        return finds, None, dict(nose_x=nose_x, tip_z=tip_z)
    F = np.array([(f[0], f[1], f[2]) for f in finds])
    wts = F[:, 2].copy()
    keep = np.ones(len(F), bool)
    for _ in range(6):
        A = np.stack([np.ones(keep.sum()), F[keep, 0]], 1)
        Wd = np.sqrt(wts[keep])
        a, bb = np.linalg.lstsq(A * Wd[:, None], F[keep, 1] * Wd, rcond=None)[0]
        res = np.abs(F[:, 1] - (a + bb * F[:, 0]))
        tol = max(mz * 0.18, 0.003)
        new = res < tol
        if new.sum() < 4 or (new == keep).all():
            break
        keep = new
    on = F[keep]
    # the line's ends: where slices still agree (both sides, or a strong one)
    xs = np.sort(on[:, 0])
    corner_x, front_x = float(xs[min(1, len(xs) - 1)]), float(xs[max(-2, -len(xs))])
    # (the cut stops short of the nose: the lips' groove runs on under it, the dogs' head.json fronts sit ~2.5 noses back)
    front_x = min(front_x, nose_x - float(B["nose"][0]) * 2.5)
    line = [[round(corner_x, 4), round(float(a + bb * corner_x), 4)], [round(front_x, 4), round(float(a + bb * front_x), 4)]]
    return finds, line, dict(nose_x=nose_x, tip_z=tip_z, slope=float(bb), on_line=int(keep.sum()), of=len(F))


def eyes_wide(P, N, lum, line):
    """The darkest blob on each side above the lips, between the back of the lip line and the skull: [(c, r, n)]."""
    J = B["joints"]
    Lh = float(np.linalg.norm(J["head_end"] - J["head"]))
    (cx, cz), _ = line
    region = ((P[:, 0] > cx - Lh * 0.45) & (P[:, 0] < cx + Lh * 0.25) & (P[:, 2] > cz + Lh * 0.08)
              & (P[:, 2] < cz + Lh * 0.6) & (N[:, 0] > -0.3) & np.isfinite(lum))
    out, contrast = [], []
    for side in (1, -1):
        S = region & (P[:, 1] * side > Lh * 0.05)
        if S.sum() < 50:
            return None, True
        thr = float(np.quantile(lum[S], 0.015))
        contrast.append(float(np.median(lum[S])) / max(thr, 1e-3))
        Pd = P[S & (lum <= thr * 1.25 + 0.01)]
        if len(Pd) < 8:
            return None, True
        c = np.median(Pd, 0)
        for _ in range(4):
            near = np.linalg.norm(Pd - c, axis=1) < Lh * 0.1
            c = Pd[near].mean(0)
        r = float(np.clip(np.quantile(np.linalg.norm(Pd[near] - c, axis=1), 0.9), Lh * 0.03, Lh * 0.1))
        around = np.linalg.norm(P - c, axis=1) < r
        n = N[around].mean(0)
        out.append((c, r, n / max(np.linalg.norm(n), 1e-6)))
    # a painted eye is several times darker than the face round it; under ~2.5x the blob is likely only shading or coat
    weak = min(contrast) <= 2.5
    log("eye blobs: %.1fx and %.1fx darker than the face round them%s" % (
        contrast[0], contrast[1], " (WEAK: likely not the eyes, read them by hand)" if weak else ""))
    return out, weak


def marker_material(name, color):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Emission Color"].default_value = (*color, 1)
    p.inputs["Emission Strength"].default_value = 2.0
    return m


def add(ob, mat):
    ob.data.materials.append(mat)
    return ob


def markers(P, line, finds, eyes, scale):
    red, pink, green = marker_material("ProbeLip", (1, 0.05, 0.02)), marker_material("ProbeFind", (1, 0.5, 0.6)), \
        marker_material("ProbeEye", (0.1, 1, 0.2))
    r = 0.0012 * scale
    for x, z, _s, side in finds:
        S = (np.abs(P[:, 0] - x) < 0.003 * scale) & (np.abs(P[:, 2] - z) < 0.003 * scale) & (P[:, 1] * side > 0)
        y = float(np.abs(P[S, 1]).max()) * side if S.any() else 0.0
        bpy.ops.mesh.primitive_uv_sphere_add(radius=r, location=(x, y + side * r, z), segments=8, ring_count=6)
        add(bpy.context.active_object, pink)
    if line:
        (x0, z0), (x1, z1) = line
        for side in (1, -1):
            pts = []
            for u in np.linspace(0, 1, 16):
                x, z = x0 + (x1 - x0) * u, z0 + (z1 - z0) * u
                S = (np.abs(P[:, 0] - x) < 0.003 * scale) & (np.abs(P[:, 2] - z) < 0.004 * scale) & (P[:, 1] * side > 0)
                y = float(np.abs(P[S, 1]).max()) * side if S.any() else side * float(B["muzzle"][1])
                pts.append((x, y + side * r * 1.5, z))
            cu = bpy.data.curves.new("ProbeLine", "CURVE")
            cu.dimensions = "3D"
            cu.bevel_depth = r * 0.8
            sp = cu.splines.new("POLY")
            sp.points.add(len(pts) - 1)
            for p_, q in zip(sp.points, pts):
                p_.co = (*q, 1)
            co = bpy.data.objects.new("ProbeLine", cu)
            bpy.context.scene.collection.objects.link(co)
            co.data.materials.append(red)
    for c, rr, n in eyes or []:
        bpy.ops.mesh.primitive_torus_add(major_radius=rr, minor_radius=r * 0.7, location=tuple(c + n * r))
        t = bpy.context.active_object
        t.rotation_euler = mathutils.Vector(n).to_track_quat("Z", "Y").to_euler()
        add(t, green)


def render(path, cam, tgt, lens=85, res=(900, 700)):
    sc = bpy.context.scene
    for e in ("BLENDER_EEVEE", "BLENDER_EEVEE_NEXT"):
        try:
            sc.render.engine = e
            break
        except TypeError:
            pass
    sc.render.resolution_x, sc.render.resolution_y = res
    w = sc.world or bpy.data.worlds.new("W")
    sc.world = w
    w.use_nodes = True
    bg = next(n for n in w.node_tree.nodes if n.type == "BACKGROUND")
    bg.inputs["Color"].default_value = (0.55, 0.6, 0.66, 1)
    bg.inputs["Strength"].default_value = 1.0
    cd = bpy.data.cameras.get("ProbeCam") or bpy.data.cameras.new("ProbeCam")
    cd.lens = lens
    cd.clip_start = 0.005
    co = bpy.data.objects.get("ProbeCam")
    if co is None:
        co = bpy.data.objects.new("ProbeCam", cd)
        sc.collection.objects.link(co)
    co.location = cam
    co.rotation_euler = (mathutils.Vector(tgt) - mathutils.Vector(cam)).to_track_quat("-Z", "Y").to_euler()
    sc.camera = co
    if not bpy.data.objects.get("ProbeSun"):
        sd = bpy.data.lights.new("ProbeSun", "SUN")
        sd.energy = 3.0
        sun = bpy.data.objects.new("ProbeSun", sd)
        sc.collection.objects.link(sun)
        sun.rotation_euler = mathutils.Vector((-0.6, 0.3, -0.7)).to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)
    log("render", path)


def main():
    ob, img, Q = load()
    J = B["joints"]
    Lh = float(np.linalg.norm(J["head_end"] - J["head"]))
    P, N, lum = surface_samples(ob, img, float(Q[:, 0].max()) - Lh * 1.6)
    log("%d skin samples on the head" % len(P))
    finds, line, info = lip_line(P, lum)
    log("lip finds %d" % len(finds), info)
    if line is None:
        raise SystemExit("no lip line found on %s's muzzle (%d slice finds): read it by hand off a side close-up" % (BREED, len(finds)))
    log("lip line (corner, front) x/z", line, "template was", np.round(np.array(B["_mouth"])[:, [0, 2]], 3).tolist()
        if B.get("_mouth") else None)
    spec = dict(mouth=line)
    head = GF.fit_head(B, Q, spec)
    log("head bones onto it", head)
    found = GF.find_eyes(ob, img, B) if img is not None else None
    how = "gen_fit.find_eyes"
    eyes = [(c, r, n) for c, r, n, _m in found] if found else None
    weak = False
    if not eyes:
        eyes, weak = eyes_wide(P, N, lum, line)
        how = "the darkest blob above the lips"
    if eyes:
        (cl, rl, nl), (cr, rr, nr) = sorted(eyes, key=lambda e: -e[0][1])     # left (+y) first
        eyes = [(cl, rl, nl), (cr, rr, nr)]
        log("eyes (%s): left %s r %.1f mm, right %s r %.1f mm" % (how, np.round(cl, 4), rl * 1000, np.round(cr, 4), rr * 1000))
    else:
        log("eyes not found: read them by hand")
    out = {"note": "PROPOSED by blender/animals/head_probe.py (the lips from the muzzle's side profile and texture, the "
                   "eyes from the dark painted eye): check head_probe_side.png / head_probe_front.png, then save as "
                   "head.json; frame as in gen/Laika/head.json (x forward, z up, metres)",
           "mouth": line}
    if eyes:
        out["eye"] = [round(float(eyes[0][0][0]), 4), round(float(eyes[0][0][2]), 4)]
        out["eyes"] = [[round(float(v), 4) for v in (*c, r, *n)] for c, r, n in eyes]
        out["note_eyes"] = "eyes: [x, y, z, r, nx, ny, nz] per eye, left first, from %s" % how
        if weak:
            out["eyes_weak"] = True
    else:
        out["eye"] = None
    out["probe"] = dict(info, finds=len(finds))
    dst = os.path.join(GEN_DIR, "head.proposed.json")
    json.dump(out, open(dst, "w"))
    log("wrote", dst)
    if "--write" in argv:
        # weak eyes stay out of head.json (the build then looks for them in the texture itself)
        drop = {"probe", "eyes_weak"} | ({"eye", "eyes", "note_eyes"} if weak else set())
        json.dump({k: v for k, v in out.items() if k not in drop and v is not None}, open(os.path.join(GEN_DIR, "head.json"), "w"))
        log("wrote", os.path.join(GEN_DIR, "head.json"))
    if "--no-render" in argv:
        return
    # the check pictures
    scale = float(B["joints"]["chest"][2]) / 0.45
    markers(P, line, finds, eyes, scale)
    (x0, z0), (x1, z1) = line
    tgt = ((x0 + x1) / 2, 0.0, (z0 + z1) / 2 + float(B["muzzle"][2]) * 0.8)
    d = float(np.linalg.norm(B["joints"]["head_end"] - B["joints"]["head"])) * 3.2
    os.makedirs(OUT, exist_ok=True)
    render(os.path.join(OUT, "head_probe_side.png"), (tgt[0], d, tgt[2]), tgt)
    render(os.path.join(OUT, "head_probe_front.png"), (tgt[0] + d * 0.8, d * 0.55, tgt[2] + d * 0.12), tgt)


main()
