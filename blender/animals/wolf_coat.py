"""The wolf's coat out of the laika's generated one (2026-12-22): the laika is a wolf-grey sable dog with a husky's
face (a snow-white mask, white brows, dark lines round the eyes) that made the trailer's wolves read as dogs. Each texel's
place on the laika's body (rasterised from the source's faces and UVs) says where it is; by that:

- the face's mask softened to a wolf's: the whites to a pale buff, the dark husky lines lifted to grey, the cheeks and
  the muzzle's sides kept pale (a wolf has them), the nose, lips and eyes untouched;
- a dark saddle over the back and the shoulders, grizzled (the hair tips), fading down the flanks;
- the whole coat a little less warm and more grizzled grey; the ruff and the cheeks' hair silvered;
- the throat and the chest, the belly and the inside of the legs a pale cream, the backs of the forelegs tawny.

Used by wolf_from_laika.py (python3, numpy + PIL); the UVs are the laika's, unchanged.
"""
import numpy as np
from PIL import Image


def ease(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def band(x, a, b, c, d):
    return ease(a, b, x) * (1 - ease(c, d, x))


def texel_positions(lines, P, faces_uv, n):
    """(n x n x 3) laika position per texel and a coverage mask, from the Body faces' UVs."""
    vt = np.array([[float(t) for t in l.split()[1:3]] for l in lines if l.startswith("vt ")])
    pos = np.zeros((n, n, 3))
    cov = np.zeros((n, n), bool)
    for fv, ft in faces_uv:
        p = P[fv]
        uv = vt[ft] * [n, -n] + [0, n]
        lo, hi = np.floor(uv.min(0)).astype(int), np.ceil(uv.max(0)).astype(int)
        x0, x1, y0, y1 = max(lo[0], 0), min(hi[0], n - 1), max(lo[1], 0), min(hi[1], n - 1)
        if x1 < x0 or y1 < y0:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1), np.arange(y0, y1 + 1))
        T = np.array([uv[1] - uv[0], uv[2] - uv[0]]).T
        if abs(np.linalg.det(T)) < 1e-12:
            continue
        ab = np.einsum("ij,j...->i...", np.linalg.inv(T), np.stack([gx + 0.5 - uv[0, 0], gy + 0.5 - uv[0, 1]]))
        ins = (ab[0] >= -0.01) & (ab[1] >= -0.01) & (ab.sum(0) <= 1.01)
        q = p[0] + ab[0][..., None] * (p[1] - p[0]) + ab[1][..., None] * (p[2] - p[0])
        pos[gy[ins], gx[ins]] = q[ins]
        cov[gy[ins], gx[ins]] = True
    return pos, cov


def dilate(pos, cov, k=6):
    """Spread the positions a few texels past the islands' edges (the texture's own bleed takes the colour there)."""
    pos, cov = pos.copy(), cov.copy()
    for _ in range(k):
        acc = np.zeros_like(pos)
        cnt = np.zeros(cov.shape)
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            c = np.roll(cov, (dy, dx), (0, 1))
            acc += np.roll(pos, (dy, dx), (0, 1)) * c[..., None]
            cnt += c
        new = (~cov) & (cnt > 0)
        pos[new] = acc[new] / cnt[new][:, None]
        cov |= new
    return pos, cov


def blur(a, k):
    pad = np.pad(a, k, mode="edge")
    cs = pad.cumsum(0).cumsum(1)
    cs = np.pad(cs, ((1, 0), (1, 0)))
    n0, n1 = a.shape[:2]
    return (cs[2 * k + 1:2 * k + 1 + n0, 2 * k + 1:2 * k + 1 + n1] - cs[:n0, 2 * k + 1:2 * k + 1 + n1]
            - cs[2 * k + 1:2 * k + 1 + n0, :n1] + cs[:n0, :n1]) / (2 * k + 1) ** 2


PUPIL_R, IRIS_R, EYE_R = 4.6, 11.0, 26.0    # texels: the laika's eyes on its 2048 coat


def find_eyes(path, hand=((1895, 995), (1882, 1156))):
    """The two pupils' centres (texel x, y) on the laika's coat: read by hand off the coat (the darkest spot of a
    box picks the dark rim round the iris instead), then each settled on the darkest texel within 3 of it."""
    im = np.asarray(Image.open(path).convert("RGB")).astype(float) / 255.0
    b = blur(im @ np.array([0.2126, 0.7152, 0.0722]), 1)
    out = []
    for hx, hy in hand:
        sub = b[hy - 3:hy + 4, hx - 3:hx + 4]
        i = np.unravel_index(np.argmin(sub), sub.shape)
        out.append((int(hx - 3 + i[1]), int(hy - 3 + i[0])))
    return out


def paint_eyes(src, path, centres):
    """Clean amber irises round the laika's pupils: a warm gold near the pupil, deeper amber outward, a dark limbal
    ring; the laika's own radial detail and glints kept, the pupil and the dark rim round the iris as they were."""
    sim = np.asarray(Image.open(src).convert("RGB")).astype(float) / 255.0
    im = np.asarray(Image.open(path).convert("RGB")).astype(float) / 255.0
    n = im.shape[0]
    yy, xx = np.mgrid[0:n, 0:n]
    lum = sim @ np.array([0.2126, 0.7152, 0.0722])
    for cx, cy in centres:
        y0, y1, x0, x1 = cy - 24, cy + 25, cx - 24, cx + 25
        r = np.hypot(xx[y0:y1, x0:x1] - cx, yy[y0:y1, x0:x1] - cy)
        L = lum[y0:y1, x0:x1]
        det = np.clip(L / max(float(np.median(L[(r > PUPIL_R) & (r < IRIS_R)])), 1e-3), 0.6, 1.5)[..., None]
        t = np.clip((r - PUPIL_R) / (IRIS_R - PUPIL_R), 0, 1)[..., None]
        inner, mid, outer = np.array([0.80, 0.60, 0.24]), np.array([0.68, 0.42, 0.12]), np.array([0.30, 0.17, 0.05])
        col = np.where(t < 0.5, inner + (mid - inner) * (t / 0.5), mid + (outer - mid) * ((t - 0.5) / 0.5) ** 1.5)
        col = col * (0.8 + 0.25 * (det - 1) + 0.2)
        k = ease(PUPIL_R - 0.8, PUPIL_R + 0.8, r) * (1 - ease(IRIS_R - 0.6, IRIS_R + 0.6, r))
        k = k * (1 - ease(0.32, 0.45, L))           # the glints stay
        patch = im[y0:y1, x0:x1]
        im[y0:y1, x0:x1] = patch * (1 - k[..., None]) + np.clip(col, 0, 1) * k[..., None]
    Image.fromarray((np.clip(im, 0, 1) * 255 + 0.5).astype(np.uint8)).save(path)
    print("WOLF irises", centres)


def recolour(lines, P, faces, path, eye=(44.2, 69.8), eyes_uv=()):
    """Repaints the wolf's coat texture at `path` in place. P: the laika's vertex positions (cm), faces: the Body's
    triangles (vertex indices); the UV indices are read again from the OBJ lines."""
    faces_uv, mat = [], None
    for l in lines:
        if l.startswith("usemtl"):
            mat = l.split()[1]
        elif l.startswith("f ") and mat == "Body":
            c = [t.split("/") for t in l.split()[1:4]]
            faces_uv.append(([int(a[0]) - 1 for a in c], [int(a[1]) - 1 for a in c]))
    im = np.asarray(Image.open(path).convert("RGB")).astype(float) / 255.0
    n = im.shape[0]
    pos, cov = texel_positions(lines, P, faces_uv, n)
    pos, cov = dilate(pos, cov)
    x, y, z = pos[..., 0], np.abs(pos[..., 1]), pos[..., 2]
    lin = np.where(im <= 0.04045, im / 12.92, ((im + 0.055) / 1.055) ** 2.4)
    lum = lin @ np.array([0.2126, 0.7152, 0.0722])
    # the back's top line by x (from the body's vertices), for the saddle
    Pb = P[np.unique(np.array([f for f, _ in faces_uv]))]
    xs = np.arange(-60, 56, 2.0)
    top = np.array([Pb[np.abs(Pb[:, 0] - v) < 2][:, 2].max() if (np.abs(Pb[:, 0] - v) < 2).any() else 0 for v in xs])
    top_k = np.convolve(np.pad(top, 3, mode="edge"), np.ones(7) / 7, "valid")
    ztop = np.interp(x, xs, top_k)
    head = ease(26, 33, x) * ease(52, 58, z)
    eye_d = np.hypot(x - eye[0], z - eye[1])
    eye_3 = np.sqrt((x - eye[0]) ** 2 + (z - eye[1]) ** 2 + (y - 5.3) ** 2)
    keep = np.maximum(ease(1.9, 1.2, eye_3), ease(49.5, 51.5, x))   # the eyes, the nose
    yy, xx = np.mgrid[0:n, 0:n]
    for cx, cy in eyes_uv:                          # the eyes as they are on the coat, with their dark rims
        keep = np.maximum(keep, ease(EYE_R + 3, EYE_R - 1, np.hypot(xx - cx, yy - cy)))
    lips = head * ease(62.0, 60.5, z) * ease(42, 46, x) * (lum < 0.08)
    keep = np.clip(np.maximum(keep, lips), 0, 1)
    out = lin.copy()
    grey = lum[..., None] * np.array([1.0, 0.96, 0.89])
    # 1 the coat less warm, more grizzled: toward a buff-grey of the same brightness
    out = out + (grey - out) * 0.28
    # 2 the face's husky mask to a wolf's: whites -> pale buff (strongest on the brows), dark lines lifted
    upper = head * ease(55.0, 62.0, z)
    brows = head * band(x, 35, 38, 45, 48) * ease(68.0, 70.5, z) * ease(1.5, 2.4, eye_d)
    white = ease(0.20, 0.42, lum)
    detail = np.clip(lum / np.maximum(blur(lum, 6), 1e-3), 0.7, 1.3)[..., None]
    k_white = np.clip(upper * white * 0.7, 0, 0.85) * (1 - keep)
    out = out + (np.array([0.21, 0.185, 0.145]) * detail - out) * k_white[..., None]
    k_brow = np.clip(brows * white * 0.85, 0, 0.85) * (1 - keep)
    out = out + (np.array([0.165, 0.145, 0.115]) * detail - out) * k_brow[..., None]
    dark = ease(0.12, 0.03, lum) * upper * band(x, 33, 36, 47, 49) * (1 - keep)
    out = out + (np.array([0.16, 0.14, 0.115]) * detail - out) * (dark * 0.7)[..., None]
    # the cheeks silvered (a wolf's pale cheek ruff), the muzzle's top tawny-grey
    cheeks = head * band(x, 30, 34, 42, 46) * band(z, 55, 58, 62, 65) * ease(6, 9, y)
    out = out + (np.array([0.40, 0.38, 0.34]) * detail - out) * (cheeks * 0.3 * (1 - keep))[..., None]
    muz_top = head * ease(45, 47, x) * ease(64.5, 66.5, z) * (1 - keep)
    out = out + (np.array([0.36, 0.28, 0.19]) * (0.6 + lum[..., None]) - out) * (muz_top * 0.4)[..., None]
    # 3 the saddle: dark, grizzled, over the back from the withers to the rump, fading down the flanks
    sad = band(x, -40, -30, 14, 24) * ease(ztop - 13, ztop - 3, z) * (1 - head)
    tips = 0.65 + 0.7 * ease(0.08, 0.3, lum / np.maximum(blur(lum, 4), 1e-3) - 0.75)
    out = out * (1 - sad * 0.45)[..., None] * (1 - sad * 0.2 + sad * 0.2 * tips)[..., None]
    # 4 the pale underside: throat, chest, belly, the legs' insides
    under = (1 - ease(0.3, 0.55, (z - 30) / 25)) * band(x, -30, -22, 18, 26) * (1 - ease(4, 9, y))
    out = out + (np.array([0.70, 0.66, 0.58]) * (0.75 + 0.35 * lum[..., None]) - out) * (under * 0.3)[..., None]
    out = np.where(cov[..., None], out * (1 - keep[..., None]) + lin * keep[..., None], lin)
    srgb = np.where(out <= 0.0031308, out * 12.92, 1.055 * np.clip(out, 0, None) ** (1 / 2.4) - 0.055)
    Image.fromarray((np.clip(srgb, 0, 1) * 255 + 0.5).astype(np.uint8)).save(path)
    print("WOLF coat repainted", int(cov.sum()), "texels")
