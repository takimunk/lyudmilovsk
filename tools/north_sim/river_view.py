"""Eye-level and top-down looks at the North's river without Unreal, from a river_window.py run: the generator's real
heights (terrain_out.bin) and layers (north_albedo.ppm, northgen's sim colours), the water sheet of north_river.water()
laid over them as the game lays it (flat across each sample), the river's driftwood and boulders as dots on the map.
A voxel-space render (columns marched front to back), lit by a low sun, hazed with distance: crude, but it shows what
reads at 1.7 m: the bars' relief, the water between them, the tones.

    python3 tools/north_sim/river_view.py WINDOW_DIR OUT_PREFIX [x y heading_deg [eye_m [pitch_deg]]] ...
        heading in map degrees: 0 = +X (west, toward the sea), 90 = +Y (north), 180 = east, 270 = south
    with no views: the standard ones (the crossing's south bank looking north, the mouth looking west, ...)
    ROOT=/other/checkout ...   the water and the things of another checkout
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.environ.get("ROOT") or os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools"))

import north_river as R  # noqa: E402

VIEWS = [
    ("crossing_s", -149.0, 1996.0, 90.0, 1.7, -4.0),      # the backlog's frame b: the south bank by the footbridges
    ("crossing_bar", -110.0, 2040.0, 20.0, 1.7, -3.0),    # out on the bars, looking downstream
    ("mid_up", -300.0, 2000.0, 160.0, 1.7, -3.0),         # the middle river looking upstream
    ("mouth_w", 247.0, 2121.0, 0.0, 1.7, -3.0),           # the backlog's frame c: the river mouth looking west
    ("mouth_sw", 200.0, 2080.0, 330.0, 1.7, -4.0),        # the delta from its north bank
    ("mouth_high", 120.0, 2160.0, 330.0, 14.0, -10.0),    # from the north terrace over the delta
]
W_IMG, H_IMG, FOV = 1280, 560, 70.0
SKY_TOP, SKY_LOW = np.array([0.36, 0.5, 0.7]), np.array([0.72, 0.8, 0.88])
SUN = np.array([0.55, -0.45, 0.70])                        # map axes: from the south-west, ~45 degrees up


def load(d):
    meta = json.load(open(os.path.join(d, "terrain_in.json")))
    nx, ny, x0, y0 = meta["nx"], meta["ny"], meta["x0"], meta["y0"]
    h = np.fromfile(os.path.join(d, "terrain_out.bin"), dtype="<f4").reshape(ny, nx)
    img = Image.open(os.path.join(d, "north_albedo.ppm"))
    a = np.asarray(img, dtype=np.float32) / 255.0             # rows north first, columns west first (northgen's look)
    rows = a.shape[0]
    alb = np.zeros((ny, nx, 3), np.float32)
    alb[ny - 1 - rows:ny - 1, 1:nx - 1] = a[::-1, ::-1]       # back to [y, x] with x growing in map X
    return meta, h, alb


def water_grid(meta, ny, nx):
    """The water sheet's height per cell (NaN where there is none): the ribbon's quads filled flat."""
    x0, y0 = meta["x0"], meta["y0"]
    img = Image.new("F", (nx, ny), float("nan"))
    dr = ImageDraw.Draw(img)
    ribbons = [R.water()] + (R.branches() if hasattr(R, "branches") else [])
    for a, b in [q for w in ribbons for q in zip(w, w[1:])]:
        dx, dy = b[0] - a[0], b[1] - a[1]
        L = math.hypot(dx, dy) or 1.0
        px, py = -dy / L, dx / L
        quad = [(a[0] + px * a[3] - x0, a[1] + py * a[3] - y0), (b[0] + px * b[3] - x0, b[1] + py * b[3] - y0),
                (b[0] - px * b[3] - x0, b[1] - py * b[3] - y0), (a[0] - px * a[3] - x0, a[1] - py * a[3] - y0)]
        dr.polygon(quad, fill=1.0)
    cover = np.asarray(img, dtype=np.float32) == 1.0
    # the sheet's height runs smoothly downstream (the game's is linear between samples): by the river's own rule,
    # per column (a point belongs to the middle line's point of its own X)
    zc = np.array([R.floor(R.locate(x0 + i, 2000.0)[0]) + R.water_level(R.locate(x0 + i, 2000.0)[0])
                   if hasattr(R, "water_level") else R.floor(R.locate(x0 + i, 2000.0)[0]) + R.WATER for i in range(nx)], np.float32)
    zc = np.maximum(zc, R.SEA_Z + 0.25)
    return np.where(cover, zc[None, :], np.nan).astype(np.float32)


def shade(h, alb):
    gy, gx = np.gradient(h)
    n = np.stack([-gx, -gy, np.ones_like(h)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    s = SUN / np.linalg.norm(SUN)
    lam = np.clip(n @ s, 0.0, 1.0)
    return alb * (0.38 + 0.85 * lam)[..., None]


def surface(h, wz, col):
    """The visible surface: ground, or water over it (sky-ish, the bed seen darkly through the shallows)."""
    depth = np.where(np.isnan(wz), 0.0, wz - h)
    wet = depth > 0.0
    top = np.where(wet, wz, h)
    a = np.clip(depth / 0.35, 0.0, 1.0)[..., None]
    water = 0.55 * col * np.array([0.7, 0.8, 0.82]) * (1 - a) + a * np.array([0.38, 0.5, 0.58])
    c = np.where(wet[..., None], water, col)
    # a darker line where water meets gravel
    edge = (depth > -0.06) & (depth < 0.02) & ~np.isnan(wz)      # (not everywhere past the sheet's ends)
    c = np.where(edge[..., None], c * 0.72, c)
    return top, c, wet


def render(meta, top, col, wet, x, y, heading, eye, pitch):
    nx, ny, x0, y0 = meta["nx"], meta["ny"], meta["x0"], meta["y0"]
    gi, gj = int(round(x - x0)), int(round(y - y0))
    cz = float(top[gj, gi]) + eye
    f = (W_IMG / 2) / math.tan(math.radians(FOV / 2))
    horizon = H_IMG / 2 + math.tan(math.radians(pitch)) * f
    # map X is west and Y north (a mirrored frame): a turn to the screen's right is toward +angle
    angs = math.radians(heading) + np.arctan((np.arange(W_IMG) - W_IMG / 2 + 0.5) / f)
    ca, sa = np.cos(angs), np.sin(angs)
    corr = np.cos(angs - math.radians(heading))
    out = np.zeros((H_IMG, W_IMG, 3), np.float32)
    rows = np.arange(H_IMG)[:, None]
    t = np.clip((rows - 0) / max(horizon, 1.0), 0.0, 1.0)
    out[:] = (SKY_TOP * (1 - t) + SKY_LOW * t)[:, None, :] if horizon > 0 else SKY_LOW
    ybuf = np.full(W_IMG, H_IMG, np.int32)
    for d in np.geomspace(0.6, 1400.0, 1700):
        px, py = x + ca * d, y + sa * d
        i = np.clip(np.round(px - x0).astype(np.int64), 0, nx - 1)
        j = np.clip(np.round(py - y0).astype(np.int64), 0, ny - 1)
        inside = (px >= x0) & (px < x0 + nx - 1) & (py >= y0) & (py < y0 + ny - 1)
        hz = top[j, i]
        row = np.floor(horizon + (cz - hz) / (d * corr) * f).astype(np.int32)
        row = np.where(inside, np.clip(row, 0, H_IMG), H_IMG)
        draw = row < ybuf
        if not draw.any():
            continue
        c = col[j, i]
        fog = 1.0 - math.exp(-d / 2600.0)
        c = c * (1 - fog) + SKY_LOW * fog
        m = (rows >= row[None, :]) & (rows < ybuf[None, :])
        out = np.where(m[..., None], c[None, :, :], out)
        ybuf = np.minimum(ybuf, row)
    return out


def topdown(meta, top, col, things):
    img = Image.fromarray((np.clip(col[::-1, ::-1], 0, 1) * 255).astype(np.uint8))
    dr = ImageDraw.Draw(img)
    nx, ny, x0, y0 = meta["nx"], meta["ny"], meta["x0"], meta["y0"]
    for t in things:
        u, v = nx - 1 - (t["x"] - x0), ny - 1 - (t["y"] - y0)
        c = {"driftwood": (235, 225, 200), "river_boulder": (60, 60, 60)}.get(t["kind"], (220, 40, 40))
        r = 3 if t["kind"] == "driftwood" else 2
        dr.ellipse([u - r, v - r, u + r, v + r], fill=c)
    return img


def main():
    a = sys.argv[1:]
    if len(a) < 2:
        sys.exit(__doc__)
    d, prefix = a[0], a[1]
    meta, h, alb = load(d)
    wz = water_grid(meta, meta["ny"], meta["nx"])
    lit = shade(h, alb)
    top, col, wet = surface(h, wz, lit)
    views = VIEWS
    if len(a) > 2:
        v = [float(s) for s in a[2:]]
        views = [("view", v[0], v[1], v[2], v[3] if len(v) > 3 else 1.7, v[4] if len(v) > 4 else -3.0)]
    try:
        import north as N
        things = [t for t in N.things() if t["kind"] in ("driftwood", "river_boulder", "rowboat", "log_bridge", "gauge_post")]
    except Exception as e:  # noqa: BLE001
        print("no things:", e)
        things = []
    os.makedirs(os.path.dirname(os.path.abspath(prefix)), exist_ok=True)
    topdown(meta, top, col, things).save(prefix + "_map.png")
    print(prefix + "_map.png")
    for name, x, y, hd, eye, pitch in views:
        if not (meta["x0"] < x < meta["x0"] + meta["nx"] - 1 and meta["y0"] < y < meta["y0"] + meta["ny"] - 1):
            continue
        img = render(meta, top, col, wet, x, y, hd, eye, pitch)
        p = "%s_%s.png" % (prefix, name)
        Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8)).save(p)
        print(p)
    # the water's share of the plain in view of the standard spots, a number to compare
    plain = np.zeros_like(h, bool)
    print("water cells %d (%.1f%% of the window)" % (int(wet.sum()), 100.0 * wet.mean()))


if __name__ == "__main__":
    main()
