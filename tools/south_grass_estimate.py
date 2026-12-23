#!/usr/bin/env python3
"""The Aton coast's meadow grass along its trails (tools/south.py sward_patches), before and after: tuft counts and
coverage of the trails' surroundings by distance ring, split by what the walker SEES from the trail, by numpy ports of
AProceduralGrass::Scatter's keep rules (the same ports as tools/north_grass_estimate.py), and coverage maps.

    python3 tools/south_grass_estimate.py [--layout old|r11|now] [out_dir]

Layouts: "old" the 60 m squares on a 60 m grid along every trail (before round 11), "r11" round 11's band patches (all at
SWARD_WIDTH, no sight widening), "now" south.sward_patches() as it stands. The headland's own squares
(world_map.grass_patches' RedFescue rows) are counted under all of them (they do not change). Cover: share of the ground in
a ring, on grass sites (slope under ~45 deg, above the reedbed's floor), where >= 30 % of the tufts grow. Seen: ground whose
grass tips (+0.3 m) a walker's eye (1.7 m) on the trail sees over the height field (world_map.height) from some point of the
trail within SEEN_REACH m. Tufts: species tufts per m2 x density x keep, over the whole of every patch (on site).
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import world_map as W      # noqa: E402
import south as S          # noqa: E402

DENSITY = {"RedFescue": 9.0, "MeadowGrass": 6.0, "WavyHairGrass": 6.0}   # GrassSpecies.cpp, tufts per m2
STEP = 1.0                 # m between samples
EYE = 1.7                  # m over the trail
TIP = 0.3                  # m: the grass's tips
SEEN_REACH = 60.0          # m: the trail points a cell is looked at from
RINGS = ((0.0, 2.0), (2.0, 15.0), (15.0, 30.0), (30.0, 45.0))
CACHE = "/tmp/south_grass_height_%d.npy"

from north_grass_estimate import smooth, keep_square, band_measure   # noqa: E402  (the same ports)


def keep_band(X, Y, spine, owned, blend):
    """AProceduralGrass::Scatter's band keep at world X, Y (cm) (tools/north_grass_estimate.py's)."""
    dist, arc, half = band_measure(X, Y, spine)
    noise = 0.5 + 0.3 * np.sin(X * 0.0021 + 0.9 * np.sin(Y * 0.0013)) + 0.2 * np.sin(Y * 0.0029 - X * 0.0011)
    edge_cm = np.maximum(half, 100.0) * (0.7 + 0.6 * noise)
    edge = 1.0 - smooth(0.45 * edge_cm, edge_cm, dist)
    track = smooth(100.0, 220.0, dist)
    span = 2.0 * max(blend, 100.0)
    own = np.clip((arc - (owned[0] - blend)) / span, 0.0, 1.0) * np.clip(((owned[1] + blend) - arc) / span, 0.0, 1.0)
    clump = 0.5 + 0.25 * np.sin(X * 0.0041) + 0.25 * np.sin(Y * 0.0033 + X * 0.0017)
    return np.clip(track * edge * own * (0.55 + 0.45 * clump), 0.0, 1.0)


def squares_old(seed0=1700):
    """The trails' meadow squares before round 11 (git e47bc4280^ south.grass_patches), (x, y, hx, hy, sp, seed, dens, z0, z1)."""
    out, seen = [], set()
    meadow = ("RedFescue", "MeadowGrass", "WavyHairGrass")
    for name in ("town", "belvedere", "sea", "hide", "spring"):
        for x, y in S.trails()[name][::6]:
            c = (round(x / 60.0) * 60.0, round(y / 60.0) * 60.0)
            if c in seen or (-140.0 < c[0] < 100.0 and -60.0 < c[1] < 180.0):
                continue
            seen.add(c)
            out.append((c[0], c[1], 30.0, 30.0, meadow[len(seen) % 3], seed0 + len(seen), 1.0, W.LOW_Z - 2.0, 50.0))
    return out


def headland():
    """The headland's own meadow squares (no Turf, no beach marram): unchanged by either layout."""
    return [r for r in W.grass_patches() if r[4] in DENSITY and len(r) < 10 and -140.0 <= r[0] - r[2] and r[0] + r[2] <= 101.0
            and -61.0 <= r[1] - r[3] and r[1] + r[3] <= 181.0]


def r11_rows():
    """Round 11's bands: every point at sward_width() (no sight widening)."""
    keep = S.sward_extra
    S.sward_extra = lambda name, line: [0.0] * len(line)
    try:
        return S.sward_patches()
    finally:
        S.sward_extra = keep


def height_grid(xs, ys):
    path = CACHE % (len(xs) * 100003 + len(ys) * 7 + int(xs[0] * 13 + ys[0] * 17) % 9973)
    if os.path.exists(path):
        return np.load(path)
    H = np.array([[W.height(x, y) for x in xs] for y in ys])
    np.save(path, H)
    return H


def main(argv):
    layout = "now"
    if "--layout" in argv:
        layout = argv[argv.index("--layout") + 1]
        argv = [a for a in argv if a not in ("--layout", layout)]
    out_dir = argv[0] if argv else None
    lines = [np.array(S.sward_line(n)) for n, _ in S.SWARD_LINES]
    allp = np.concatenate(lines)
    x0, x1 = allp[:, 0].min() - 140.0, allp[:, 0].max() + 140.0
    y0, y1 = allp[:, 1].min() - 140.0, allp[:, 1].max() + 140.0
    xs = np.arange(x0, x1, STEP) + STEP / 2
    ys = np.arange(y0, y1, STEP) + STEP / 2
    GX, GY = np.meshgrid(xs, ys)
    H = height_grid(xs, ys)
    gy, gx = np.gradient(H, STEP)
    nz = 1.0 / np.sqrt(1.0 + gx * gx + gy * gy)

    def h_at(px, py):
        fx, fy = (px - xs[0]) / STEP, (py - ys[0]) / STEP
        i = np.clip(np.floor(fx).astype(int), 0, len(xs) - 2)
        j = np.clip(np.floor(fy).astype(int), 0, len(ys) - 2)
        u, v = np.clip(fx - i, 0, 1), np.clip(fy - j, 0, 1)
        return (H[j, i] * (1 - u) * (1 - v) + H[j, i + 1] * u * (1 - v) + H[j + 1, i] * (1 - u) * v + H[j + 1, i + 1] * u * v)

    # distance to the swards' trails, and what is seen from them
    dist = np.full(GX.shape, np.inf)
    for line in lines:
        d, _, _ = band_measure(GX * 100.0, GY * 100.0, [(px * 100.0, py * 100.0, 0.0) for px, py in line])
        dist = np.minimum(dist, d / 100.0)
    zone = dist < 46.0
    seen = np.zeros(GX.shape, dtype=bool)
    tx, ty = GX[zone], GY[zone]
    tz = H[zone] + TIP
    vis = np.zeros(tx.shape, dtype=bool)
    for line in lines:
        for ex, ey in line:
            ez = h_at(np.array([ex]), np.array([ey]))[0] + EYE
            m = (~vis) & ((tx - ex) ** 2 + (ty - ey) ** 2 < SEEN_REACH ** 2)
            if not m.any():
                continue
            cx, cy, cz = tx[m], ty[m], tz[m]
            ok = np.ones(cx.shape, dtype=bool)
            for t in np.linspace(0.04, 0.96, 24):
                ok &= h_at(ex + (cx - ex) * t, ey + (cy - ey) * t) <= ez + (cz - ez) * t - 0.02
            idx = np.flatnonzero(m)[ok]
            vis[idx] = True
    seen[zone] = vis

    base_site = (nz >= 0.7)

    def accumulate(rows):
        keep = np.zeros(GX.shape)
        tufts_total = 0.0
        for r in rows:
            x, y, hx, hy, sp, seed, dens, z0, z1 = r[:9]
            band = r[9] if len(r) > 9 else None
            m = (np.abs(GX - x) <= hx) & (np.abs(GY - y) <= hy) & (H >= z0) & (H <= z1) & base_site
            if band:
                spine = [(x * 100.0 + a, y * 100.0 + b, w) for a, b, w in band["band_spine"]]
                k = keep_band(GX[m] * 100.0, GY[m] * 100.0, spine, band["band_owned"], band["band_blend"])
            else:
                k = keep_square(GX[m] * 100.0, GY[m] * 100.0, seed)
            keep[m] += k
            tufts_total += float((k * DENSITY[sp] * dens).sum()) * STEP * STEP
        return keep, tufts_total

    head = headland()
    layouts = {"old": squares_old, "r11": r11_rows, "now": S.sward_patches}
    show = ["old", "r11", "now"] if layout == "all" else [layout]
    reports = {}
    for name in show:
        rows = layouts[name]()
        keep, tufts = accumulate(rows)
        hkeep, htufts = accumulate(head)
        keep = keep + hkeep
        r = {"tufts": tufts, "patches": len(rows)}
        for a, b in RINGS:
            ring = (dist >= a) & (dist < b) & base_site
            for tag, sel in (("all", ring), ("seen", ring & seen), ("hidden", ring & ~seen)):
                r["%s_%d" % (tag, b)] = float((keep[sel] >= 0.3).mean()) if sel.any() else float("nan")
                r["n_%s_%d" % (tag, b)] = int(sel.sum())
        reports[name] = (r, keep)
    print("Aton coast meadow along the trails (town, lookout, hide, spring swards), estimated:")
    print("  %-5s %9s %7s | %-27s | %-27s | %-27s | %-27s" % ("", "tufts", "patches", "cover 0-2 m all/seen/hid",
                                                            "2-15 m", "15-30 m", "30-45 m"))
    for name in show:
        r = reports[name][0]
        cells = " | ".join("%7.0f%% %7.0f%% %7.0f%%  " % (100 * r["all_%d" % b], 100 * r["seen_%d" % b], 100 * r["hidden_%d" % b])
                           for a, b in RINGS)
        print("  %-5s %9.0f %7d | %s" % (name, r["tufts"], r["patches"], cells))
    r = reports[show[-1]][0]
    print("  (ring areas, m2: " + ", ".join("%d-%d: %d seen / %d hidden" % (a, b, r["n_seen_%d" % b], r["n_hidden_%d" % b])
                                            for a, b in RINGS) + "; tufts exclude the headland's own squares)")
    if out_dir:
        from PIL import Image, ImageDraw
        os.makedirs(out_dir, exist_ok=True)
        site_f = base_site.astype(float)
        for name in show:
            r, keep = reports[name]
            g = np.clip(keep, 0.0, 1.0)
            img = np.zeros(GX.shape + (3,), dtype=np.uint8)
            shade = (0.55 + 0.45 * site_f) * np.where(seen | ~zone, 1.0, 0.72)    # ground hidden from the trails darker
            img[..., 0] = (150 - 110 * g) * shade
            img[..., 1] = (130 + 60 * g) * shade
            img[..., 2] = (95 - 65 * g) * shade
            im = Image.fromarray(img[::-1])
            dr = ImageDraw.Draw(im)
            Hh = GX.shape[0]
            for line in lines:
                dr.line([((px - x0) / STEP, Hh - (py - y0) / STEP) for px, py in line], fill=(200, 60, 40), width=1)
            for ring_m in (15.0, 30.0):
                edge = (np.abs(dist - ring_m) < 0.5)[::-1]
                arr = np.array(im)
                arr[edge] = (230, 230, 230)
                im = Image.fromarray(arr)
                dr = ImageDraw.Draw(im)
            dr.text((8, 8), "%s: %.0fk tufts; 15-30 m off the trails grassed %.0f%% (seen %.0f%%, hidden %.0f%%)" % (
                name, r["tufts"] / 1000, 100 * r["all_30"], 100 * r["seen_30"], 100 * r["hidden_30"]), fill=(255, 255, 255))
            dr.text((8, 22), "darker: ground not seen from the trails; white lines 15 and 30 m off them", fill=(255, 255, 255))
            im = im.resize((im.width * 2, im.height * 2), Image.NEAREST)
            im.save(os.path.join(out_dir, "coastgrass_%s.png" % name))
        print("maps in", out_dir)
    return reports


if __name__ == "__main__":
    main(sys.argv[1:])
