"""Offline look at the town's weathering shaders, no engine: a numpy port of unreal/scripts/make_city_materials.py's
SURFACE (M_City_Surface: walls, roofs, the terrace concrete) and COLOR (M_CityProp: the public spaces' paving), drawn
on flat patches lit by one sun from the texture's normal map. Before = the old look (M_Academ_Master / the old
M_CityProp), after = now. Keep the constants in step with the HLSL when either changes.

    python3 tools/city/surface_preview.py OUT_DIR      # needs textures/academ (git lfs pull --include textures/academ/*)
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
TEX = os.path.join(REPO, "textures", "academ")


def lin(h):
    h = h.lstrip("#")
    c = np.array([int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)])
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


# ------------------------------------------------------------------------------------------------ noise (as the HLSL)
def H(p):
    q = np.stack([p[..., 0], p[..., 1], p[..., 0]], -1) * 0.1031
    q = q - np.floor(q)
    d = (q * (q[..., [1, 2, 0]] + 33.33)).sum(-1, keepdims=True)
    q = q + d
    v = (q[..., 0] + q[..., 1]) * q[..., 2]
    return v - np.floor(v)


def N(p):
    i = np.floor(p)
    f = p - i
    f = f * f * (3 - 2 * f)
    a = H(i)
    b = H(i + [1, 0])
    c = H(i + [0, 1])
    d = H(i + [1, 1])
    return (a + (b - a) * f[..., 0]) + ((c + (d - c) * f[..., 0]) - (a + (b - a) * f[..., 0])) * f[..., 1]


def F(p):
    return N(p) * 0.5 + N(p * 2.03 + 17.0) * 0.3 + N(p * 4.01 + 31.0) * 0.2


# ------------------------------------------------------------------------------------------------ textures
_cache = {}


def tex(name, px_per_m, tile_m, kind="D"):
    """The texture resampled to px_per_m (a stand-in for the mip the GPU would pick), as float arrays."""
    key = (name, kind, round(px_per_m * tile_m))
    if key not in _cache:
        im = Image.open(os.path.join(TEX, "%s.jpg" % name if kind == "G" else "%s_%s.jpg" % (name, kind)))
        n = max(8, int(round(px_per_m * tile_m)))
        im = im.convert("RGB").resize((n, n), Image.LANCZOS) if n < im.size[0] else im.convert("RGB")
        a = np.asarray(im).astype(np.float32) / 255.0
        _cache[key] = a if kind in ("N", "R", "G") else lin_arr(a)
    return _cache[key]


def lin_arr(a):
    return np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)


def sample(a, uv):
    """uv in texture tiles (wraps), nearest of the pre-resampled texture."""
    h, w = a.shape[:2]
    x = (np.floor((uv[..., 0] % 1.0) * w)).astype(int) % w
    y = (np.floor((1.0 - uv[..., 1] % 1.0) * h)).astype(int) % h
    return a[y, x]


# ------------------------------------------------------------------------------------------------ M_City_Surface
GRIME_MULT = np.array([0.055, 0.05, 0.042]) / 0.25


def surface(D, Tint, G, GA, WP, AP, VN, UV, Wx, after=True, D2=None):
    """Returns (linear colour, roughness offset). WP, AP in cm (arrays [..., 3] / [3]), VN [3]."""
    r = np.zeros(D.shape[:-1])
    w = WP * 0.01
    up = VN[2]
    wall = 1.0 - abs(up)
    top = smooth(0.6, 0.9, up)
    under = smooth(0.5, 0.9, -up)
    along = np.stack([w[..., 0] + w[..., 1], w[..., 2]], -1)
    plane = along * (1 - top) + w[..., :2] * top
    if after and D2 is not None:
        k = (smooth(0.35, 0.65, N(plane * 0.3 + 7.7)) * min(max(Wx[3], 0), 1))[..., None]
        D = D + (D2 - D) * k
    c = D * Tint
    c = c + (c * GRIME_MULT - c) * np.clip(G * wall * GA, 0, 1)[..., None]
    if not after:
        return c, r
    m1 = F(plane * np.stack([np.full_like(top, 0.18), 0.07 + 0.11 * top], -1) + 2.0)
    m2 = N(plane * 0.045 + 5.3)
    c = c * (1.0 + ((m1 - 0.5) * 0.22 + (m2 - 0.5) * 0.10) * Wx[3])[..., None]
    r = r + (m1 - 0.5) * 0.10 * Wx[3]
    hc = np.floor(np.array(AP[:2]) * 0.01) + 0.5
    hb, hw = H(hc), H(hc + 13.7)
    warm = np.array([0.975, 1.0, 1.035]) + (np.array([1.035, 1.0, 0.955]) - np.array([0.975, 1.0, 1.035])) * hw
    c = c * (1.0 + (hb - 0.5) * 0.10 * Wx[3]) * (1 + (warm - 1) * Wx[3])
    if Wx[2] > 0.001:
        g = UV / Wx[2]
        f = g - np.floor(g)
        d = np.minimum(f, 1 - f) * Wx[2]
        j = 1.0 - smooth(0.0025, 0.0055, np.minimum(d[..., 0], d[..., 1]))
        c = c * (1.0 + (H(np.floor(g) + 3.1) - 0.5) * 0.14)[..., None]
        c = c + (np.array([0.30, 0.29, 0.27]) - c) * (j * 0.85)[..., None]
        r = r + j * 0.55
    h = (WP[..., 2] - AP[2]) * 0.01
    s_ = w[..., 0] + w[..., 1]
    rag = N(np.stack([s_ * 2.3, np.full_like(s_, 0.5)], -1)) * 0.25 + N(np.stack([s_ * 9.0, np.full_like(s_, 4.5)], -1)) * 0.08
    band = (1.0 - smooth(0.22 + rag, 0.32 + rag, h)) * smooth(-0.6, -0.4, h) * wall * Wx[0]
    c = c + (c * np.array([0.64, 0.64, 0.59]) - c) * (band * 0.75)[..., None]
    damp = (1.0 - smooth(0.6, 1.3 + rag, h)) * smooth(-0.6, -0.4, h) * wall * Wx[0]
    c = c * (1.0 - 0.06 * damp)[..., None]
    r = r + band * 0.06
    t = top * Wx[1]
    pn = F(w[..., :2] * 0.33 + 11.0)
    patch = smooth(0.615, 0.63, pn)
    fresh = smooth(0.48, 0.52, N(w[..., :2] * 0.06 + 61.0))
    pc = np.array([0.55, 0.55, 0.56]) + (np.array([1.12, 1.11, 1.08]) - np.array([0.55, 0.55, 0.56])) * fresh[..., None]
    c = c + (c * pc - c) * (patch * t)[..., None]
    r = r + patch * t * (-0.18 + 0.14 * fresh)
    st = F(w[..., :2] * 0.7 + 3.0)
    ring = smooth(0.50, 0.56, st) * (1.0 - smooth(0.58, 0.66, st))
    c = c * (1.0 - 0.14 * ring * t)[..., None]
    clus = smooth(0.62, 0.86, N(w[..., :2] * 0.22 + 40.0))
    dots = smooth(0.74, 0.80, N(w[..., :2] * 7.0 + 2.0))
    lh = H(np.floor(w[..., :2] * 7.0 + 2.0))[..., None]
    lichen = np.array([0.22, 0.23, 0.13]) + (np.array([0.07, 0.09, 0.035]) - np.array([0.22, 0.23, 0.13])) * lh
    lk = clus * dots * top * np.clip((Wx[1] - 0.7) * 4.0, 0, 1)
    c = c + (lichen - c) * (lk * 0.5)[..., None]
    r = r + lk * 0.08
    c = c * (1.0 - 0.16 * under)
    return np.maximum(c, 0), r


def shade(c, nrm_ts, light=0.85, amb=0.35):
    """Lambert from a tangent-space normal sample (sun from the upper left, raking), plus a flat ambient."""
    n = nrm_ts * 2 - 1
    L = np.array([-0.55, 0.45, 0.70])
    L = L / np.linalg.norm(L)
    nd = np.clip((n * L).sum(-1), 0, 1)
    return c * (amb + light * nd)[..., None] * 1.25


def patch(name, tint_hex, tile_m, size_m, px_per_m, origin, axes, VN, AP, Wx, GA, Tiling_uv_m=True, extra=None):
    """A flat patch: size_m (u, v) metres from origin (cm) along axes (unit vectors, map metres -> cm)."""
    wpx, hpx = int(size_m[0] * px_per_m), int(size_m[1] * px_per_m)
    u = (np.arange(wpx) + 0.5) / px_per_m
    v = (np.arange(hpx)[::-1] + 0.5) / px_per_m
    U, V = np.meshgrid(u, v)
    WP = np.array(origin)[None, None, :] + (U[..., None] * np.array(axes[0]) + V[..., None] * np.array(axes[1])) * 100.0
    UV = np.stack([U, V], -1)
    tm = tile_m
    D = sample(tex(name, px_per_m, tm, "D"), UV / tm)
    uvt = UV / tm
    D2 = sample(tex(name, px_per_m, tm, "D"), np.stack([uvt[..., 1] * 0.73 + 0.37, uvt[..., 0] * 0.73 + 0.11], -1))
    Nn = sample(tex(name, px_per_m, tm, "N"), UV / tm)
    info_target = {"concrete": "#9A9690", "plaster_white": "#F1EEE4", "asphalt": "#4A4A48"}[name]
    Tint = lin(tint_hex) / np.maximum(lin(info_target), 1e-4)
    gU = (WP[..., 0] + WP[..., 1]) / 400.0
    gV = -WP[..., 2] / 400.0
    G = sample(tex("academ_grime_mask", px_per_m, 4.0, "G"), np.stack([gU, gV], -1))[..., 0]
    out = []
    for after in (False, True):
        c, _ = surface(D, Tint, G, GA, WP, AP, VN, UV, Wx, after, D2)
        out.append(shade(c, Nn if VN[2] < 0.5 else Nn))
    return out


def label(im, text):
    d = ImageDraw.Draw(im)
    d.rectangle([0, 0, 8 + 7 * len(text), 18], fill=(0, 0, 0))
    d.text((4, 3), text, fill=(255, 255, 255))
    return im


def pair(imgs, names, path, scale=1):
    ims = [label(Image.fromarray((to_srgb(np.clip(a, 0, 1)) * 255).astype(np.uint8)), n) for a, n in zip(imgs, names)]
    if scale != 1:
        ims = [i.resize((i.size[0] * scale, i.size[1] * scale), Image.NEAREST) for i in ims]
    w = sum(i.size[0] for i in ims) + 8 * (len(ims) - 1)
    h = max(i.size[1] for i in ims)
    sheet = Image.new("RGB", (w, h), (255, 255, 255))
    x = 0
    for i in ims:
        sheet.paste(i, (x, 0))
        x += i.size[0] + 8
    sheet.save(path)
    print(path)


def main(out):
    os.makedirs(out, exist_ok=True)
    X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)
    wall_n = np.array([0.0, -1.0, 0.0])
    up_n = np.array([0.0, 0.0, 1.0])
    # three plaster houses side by side (each its own actor), 14 x 12 m of wall each, from the street
    rows = []
    for i, (hexc, ax) in enumerate((("#EDE8DC", 1203.0), ("#D9A79A", 4711.0), ("#E3DFD6", 8822.0))):
        name = "plaster_white" if i < 2 else "concrete"
        ga = 0.15 if i < 2 else 0.35
        tile = 2.0
        b, a = patch(name, hexc, tile, (14, 12), 40, (ax * 100, 50000, 300), (X, Z), wall_n, (ax * 100, 50000, 300),
                     (1.0, 0.3, 0.0, 1.0), ga)
        rows.append((b, a))
    pair([np.concatenate([r[0] for r in rows], 1), np.concatenate([r[1] for r in rows], 1)],
         ["walls before (3 houses)", "walls after"], os.path.join(out, "surface_walls.png"))
    # a bitumen roof from above, 36 x 36 m
    b, a = patch("asphalt", "#3B3B3A", 2.0, (36, 36), 20, (100000, 30000, 2400), (X, Y), up_n, (100000, 30000, 300),
                 (1.0, 1.0, 0.0, 1.0), 0.15)
    pair([b, a], ["roof from above, before", "after"], os.path.join(out, "surface_roof.png"))
    # a concrete terrace top / roof deck from above (lichen too), 24 x 24 m
    b, a = patch("concrete", "#A39E95", 2.0, (24, 24), 25, (52000, 81000, 900), (X, Y), up_n, (0, 79000, 0),
                 (0.0, 0.9, 0.0, 1.0), 0.3)
    pair([b, a], ["terrace concrete from above, before", "after"], os.path.join(out, "surface_terrace_top.png"))
    # a terrace retaining wall (world concrete, no base band), 40 x 7 m
    b, a = patch("concrete", "#9E9A90", 2.0, (40, 7), 25, (20000, 60000, 400), (X, Z), wall_n, (0, 79000, 0),
                 (0.0, 0.9, 0.0, 1.0), 0.3)
    pair([b, a], ["terrace wall, before", "after"], os.path.join(out, "surface_terrace_wall.png"))
    # azulejo tiles at the foot of a pilotis block, 3 x 2 m, close
    b, a = patch("plaster_white", "#3E6D8E", 1.0, (3, 2), 200, (5000, 7000, 0), (X, Z), wall_n, (5000, 7000, 0),
                 (1.0, 0.1, 0.15, 0.6), 0.15)
    b = shade(np.broadcast_to(lin("#3E6D8E"), a.shape).copy() / 1.25, np.full(a.shape, 0.5) + [0, 0, 0.5])
    pair([b, a], ["blue tile, before (a flat colour)", "after"], os.path.join(out, "surface_tiles.png"))
    import paving_preview
    paving_preview.main(out)


if __name__ == "__main__":
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    main(sys.argv[1] if len(sys.argv) > 1 else "/tmp/surface_preview")
