"""The wolf's brush, made anew (2026-12-22, round 2): the laika's tail under wolf_from_laika.py's bend was still hi3d's
crumpled tube with flaps of skin (its fur tufts), so the fur shells grown on it stood out as two flat lobes and a ragged
fringe. Here the laika's tail faces are cut away past the root, the openings closed, and a clean tube is laid along the
bent tail's centre line (in from under the rump's skin, out to a closed tip), with its own strip of coat painted into an
empty part of the texture: grizzled grey over the top, pale under, a black tip.

Used by wolf_from_laika.py (python3, numpy + PIL), all in the laika's source frame (cm, x forward, z up, Unreal's y).
In that frame the source's faces wind with their normals inward (Unreal's handedness), and so do the ones made here.
"""
import numpy as np
from PIL import Image

RINGS, SIDES = 30, 14                 # the tube: rings along it, vertices round each ring
R_PROFILE = ((0.0, 2.6), (0.12, 2.8), (0.5, 3.6), (0.78, 3.3), (0.93, 2.2), (1.0, 0.4))   # cm by place along it
EMBED = 5.0                           # cm of the tube under the rump's skin (no seam to close at the root)
STRIP = (96, 640)                     # texels: the tube's own coat strip (across, along) on the 2048 texture


def ease(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def cut(faces, faces_uv, kill):
    """Drops the faces with kill[face] and closes each opening the cut made with a fan to a new middle vertex.
    Returns (faces, faces_uv, new vertex positions as indices' means (list of vertex index lists), new uv as uv index
    lists): the caller appends the middles."""
    keep = [i for i in range(len(faces)) if not kill[i]]
    gone = set(v for i in range(len(faces)) if kill[i] for v in faces[i])
    F = [faces[i] for i in keep]
    FT = [faces_uv[i] for i in keep]
    # boundary edges (one face) of the kept mesh, through the cut's vertices only
    count = {}
    owner = {}
    for fi, f in enumerate(F):
        for k in range(3):
            a, b = f[k], f[(k + 1) % 3]
            key = (min(a, b), max(a, b))
            count[key] = count.get(key, 0) + 1
            owner[key] = (fi, k, a, b)
    nxt = {}
    uv_at = {}
    for key, c in count.items():
        if c != 1:
            continue
        fi, k, a, b = owner[key]
        if a not in gone or b not in gone:
            continue
        # walk the opening against the face's own direction (the fan then winds like its neighbours)
        nxt[b] = a
        uv_at[b] = FT[fi][(k + 1) % 3]
        uv_at.setdefault(a, FT[fi][k])
    loops = []
    seen = set()
    for s in list(nxt):
        if s in seen:
            continue
        loop, v = [], s
        while v in nxt and v not in seen:
            seen.add(v)
            loop.append(v)
            v = nxt[v]
        if len(loop) >= 3 and v == s:
            loops.append(loop)
    return F, FT, loops, uv_at


def centre_line(root, root_y, a_root, ss, Nx, Nz, length):
    """The tube's axis: EMBED cm in under the rump along the root's own slope, then the bent tail's centre line."""
    t0 = np.array([-np.cos(np.radians(a_root)), -np.sin(np.radians(a_root))])     # back and down
    u = np.linspace(0, 1, RINGS)
    total = EMBED + length
    pts = []
    for ui in u:
        d = ui * total - EMBED
        if d < 0:
            p = np.array(root) + t0 * d
        else:
            k = d / length
            p = np.array([np.interp(k, ss, Nx), np.interp(k, ss, Nz)])
        pts.append([p[0], root_y, p[1]])
    pts = np.array(pts)
    along = np.clip((u * total - EMBED) / length, 0, 1)
    return pts, along


def tube(pts, along, scale_r=1.0):
    """Rings round the axis; the last ring shrinks to the tip and is closed by a fan. Returns (V, faces local,
    (u, v) per vertex in the strip (u across the ring 0..1, v along 0..1), the ring seam doubled in uv)."""
    n = len(pts)
    T = np.gradient(pts, axis=0)
    T /= np.linalg.norm(T, axis=1, keepdims=True)
    side = np.array([0.0, 1.0, 0.0])
    V, UV = [], []
    rp = np.array(R_PROFILE)
    for i in range(n):
        up = np.cross(side, T[i])                  # the tail's top (back and up on a hanging tail)
        up /= np.linalg.norm(up)
        sd = np.cross(up, T[i])
        r = np.interp(along[i], rp[:, 0], rp[:, 1]) * scale_r
        for j in range(SIDES + 1):                 # the seam's column twice (its own uv)
            a = 2 * np.pi * j / SIDES
            V.append(pts[i] + r * (np.cos(a) * up + np.sin(a) * sd))
            UV.append((j / SIDES, i / (n - 1)))
    V.append(pts[-1] + T[-1] * 0.6)
    UV.append((0.5, 1.0))
    tip = len(V) - 1
    F = []
    W = SIDES + 1
    for i in range(n - 1):
        for j in range(SIDES):
            a, b, c, d = i * W + j, i * W + j + 1, (i + 1) * W + j + 1, (i + 1) * W + j
            F += [(a, b, c), (a, c, d)]
    for j in range(SIDES):
        F.append(((n - 1) * W + j, (n - 1) * W + j + 1, tip))
    V = np.array(V)
    # wind inward like the source (Unreal's frame): flip if the first faces point out
    f = F[0]
    nrm = np.cross(V[f[1]] - V[f[0]], V[f[2]] - V[f[0]])
    if nrm @ (V[f[0]] - pts[0]) > 0:
        F = [(a, c, b) for a, b, c in F]
    # the seam column is welded in space but not in uv: the ring's last vertex sits on its first
    return V, F, np.array(UV)


def free_rect(cov, w, h, step=8):
    """A w x h texel rectangle (plus a margin) with nothing of the UV layout in it, searched on a coarse grid."""
    n = cov.shape[0]
    m = 6
    occ = np.pad(cov, m, constant_values=True)
    cs = np.pad(occ.cumsum(0).cumsum(1), ((1, 0), (1, 0)))
    best = None
    for y in range(0, n - h - 2 * m, step):
        for x in range(0, n - w - 2 * m, step):
            y0, x0 = y, x
            s = cs[y0 + h + 2 * m, x0 + w + 2 * m] - cs[y0, x0 + w + 2 * m] - cs[y0 + h + 2 * m, x0] + cs[y0, x0]
            if s == 0:
                return x + m, y + m           # top-left texel of the strip (image rows from the top)
    return best


def paint(tex_path, rect, sample_top, sample_under, seed=11):
    """The strip: along it (rows), across it (columns = round the tube, 0 and 1 at the top). Grizzled grey from the
    saddle's own texels over the top, the pale underside's under it, a black tip; noise in long streaks along it."""
    im = np.asarray(Image.open(tex_path).convert("RGB")).astype(np.float32) / 255.0
    x0, y0 = rect
    w, h = STRIP
    rng = np.random.default_rng(seed)
    v = np.linspace(0, 1, h)[:, None]          # along: 0 at the root
    u = np.linspace(0, 1, w)[None, :]          # round: 0/1 the top, 0.5 the underside
    under = ease(0.30, 0.50, 0.5 - np.abs(u - 0.5) * 1.0)
    top = np.array(sample_top, np.float32)
    pale = np.array(sample_under, np.float32)
    col = top[None, None] * (1 - under[..., None]) + pale[None, None] * under[..., None]
    col = np.broadcast_to(col, (h, w, 3)).copy()
    # a dark line down the top of the tail near the root (the violet gland's dark spot) and the black tip
    gland = ease(0.08, 0.16, v) * (1 - ease(0.22, 0.32, v)) * (1 - ease(0.05, 0.15, np.minimum(u, 1 - u)))
    tip = ease(0.80, 0.93, v)
    dark = np.array([0.055, 0.05, 0.045], np.float32)
    col = col * (1 - gland[..., None] * 0.6) + dark * gland[..., None] * 0.6
    col = col * (1 - tip[..., None]) + dark * tip[..., None]
    # hair: streaks along it, grizzled (light tips) over the top
    streak = rng.normal(0, 1, (h // 8 + 2, w))
    streak = np.repeat(streak, 8, axis=0)[:h]
    k = np.ones(9) / 9
    streak = np.apply_along_axis(lambda c: np.convolve(c, k, "same"), 0, streak)
    grizzle = (rng.random((h, w)) < 0.12) * (1 - under) * (1 - tip)
    col = col * (1 + 0.10 * streak[..., None]) + grizzle[..., None] * 0.10
    col = np.clip(col, 0, 1)
    # into the image, with a few texels' bleed round it
    m = 4
    pad = np.pad(col, ((m, m), (m, m), (0, 0)), mode="edge")
    im[y0 - m:y0 + h + m, x0 - m:x0 + w + m] = pad
    Image.fromarray((im * 255).round().astype(np.uint8)).save(tex_path)


def strip_uv(UV, rect, n):
    """The tube's (u, v) to the texture's (OBJ vt: from the bottom) inside the strip (half a texel in from its edge)."""
    x0, y0 = rect
    w, h = STRIP
    px = x0 + 0.5 + UV[:, 0] * (w - 1)
    py = y0 + 0.5 + UV[:, 1] * (h - 1)
    return np.stack([px / n, 1 - py / n], 1)
