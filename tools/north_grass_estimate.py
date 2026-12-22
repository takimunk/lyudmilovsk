#!/usr/bin/env python3
"""The North's meadow grass along its trail, before and after the sward bands (tools/north.py sward_patches): tuft counts
and coverage of the trail's surroundings, by numpy ports of AProceduralGrass::Scatter's keep rules, and coverage maps.

    python3 tools/north_grass_estimate.py [out_dir]

Before: the old layout (60 m squares round the hut, the camp and the spring and every 120 m along the gate..crater line,
species alternating, each with its seeded clump noise). After: the band patches. Counted per m2 as the species' density
x the keep chance x a site factor (north._grass_site on a 4 m grid: no snow, cinder, lava, steam or pads; the game's
terrain mask thins both further, the same way). The world noises run in map metres here (the game's are in Unreal cm
with the portal's Y offset: the same statistics, another phase). Prints the counts; writes PNG maps when out_dir is given.
"""
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import north as N          # noqa: E402

DENSITY = {"RedFescue": 9.0, "MeadowGrass": 6.0, "WavyHairGrass": 6.0}   # GrassSpecies.cpp, tufts per m2
FAR_EVERY = 4
STEP = 1.0                                                               # m between samples


def squares_before(seed0=1200):
    """The old north.grass_patches' meadow squares (before the bands), as (x, y, hx, hy, species, seed)."""
    out = []
    meadow = ("MeadowGrass", "RedFescue", "WavyHairGrass")
    spots = [N.HUT, N.CAMP, (N.CAMP[0] + 60.0, N.CAMP[1]), (N.CAMP[0], N.CAMP[1] + 60.0), (N.CAMP[0] - 60.0, N.CAMP[1]),
             (N.CAMP[0], N.CAMP[1] - 60.0), (N.SPRING[0] + 40.0, N.SPRING[1] - 50.0)]
    spots += N.trail_points(120.0)
    seen = []
    for x, y in spots:
        cx, cy = round(x / 60.0) * 60.0, round(y / 60.0) * 60.0
        if (cx, cy) in seen or N.tree_free(cx, cy) and N.sulfur(cx, cy) > 0.5:
            continue
        seen.append((cx, cy))
        out.append((cx, cy, 30.0, 30.0, meadow[len(seen) % 3], seed0 + len(seen)))
    return out


def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def keep_square(X, Y, seed):
    """AProceduralGrass's built-in clump keep (no DensityAt, no band), X, Y in cm."""
    clump = 0.5 + 0.25 * np.sin(X * 0.0041 + seed * 1.7) + 0.25 * np.sin(Y * 0.0033 + X * 0.0017 + seed * 0.7)
    return np.clip(0.55 + 0.45 * clump, 0.0, 1.0)


def band_measure(px, py, spine):
    """Distance (cm), arc (cm) and half width (cm) to the spine (world cm, (x, y, w)) for points px, py (cm)."""
    P = np.asarray(spine, dtype=float)
    arcs = np.concatenate([[0.0], np.cumsum(np.hypot(np.diff(P[:, 0]), np.diff(P[:, 1])))])
    best = np.full(px.shape, np.inf)
    arc = np.zeros(px.shape)
    half = np.zeros(px.shape)
    for i in range(len(P) - 1):
        ax, ay, aw = P[i]
        bx, by, bw = P[i + 1]
        dx, dy = bx - ax, by - ay
        l2 = dx * dx + dy * dy
        t = np.clip(((px - ax) * dx + (py - ay) * dy) / l2, 0.0, 1.0) if l2 > 1.0 else np.zeros(px.shape)
        d = np.hypot(px - ax - dx * t, py - ay - dy * t)
        m = d < best
        best = np.where(m, d, best)
        arc = np.where(m, arcs[i] + (arcs[i + 1] - arcs[i]) * t, arc)
        half = np.where(m, aw + (bw - aw) * t, half)
    return best, arc, half


def keep_band(X, Y, spine, owned, blend):
    """AProceduralGrass::Scatter's band keep at world X, Y (cm), and its Lush (the edge and track fade)."""
    dist, arc, half = band_measure(X, Y, spine)
    noise = 0.5 + 0.3 * np.sin(X * 0.0021 + 0.9 * np.sin(Y * 0.0013)) + 0.2 * np.sin(Y * 0.0029 - X * 0.0011)
    edge_cm = np.maximum(half, 100.0) * (0.7 + 0.6 * noise)
    edge = 1.0 - smooth(0.45 * edge_cm, edge_cm, dist)
    track = smooth(100.0, 220.0, dist)
    span = 2.0 * max(blend, 100.0)
    own = np.clip((arc - (owned[0] - blend)) / span, 0.0, 1.0) * np.clip(((owned[1] + blend) - arc) / span, 0.0, 1.0)
    clump = 0.5 + 0.25 * np.sin(X * 0.0041) + 0.25 * np.sin(Y * 0.0033 + X * 0.0017)
    return np.clip(track * edge * own * (0.55 + 0.45 * clump), 0.0, 1.0)


_SITE = {}


def site(xs, ys):
    """north._grass_site on a 4 m grid (1/0), for arrays of map metres."""
    out = np.empty(xs.shape)
    flat_x, flat_y, flat_o = xs.ravel(), ys.ravel(), out.ravel()
    for k in range(flat_x.size):
        key = (int(math.floor(flat_x[k] / 4.0)), int(math.floor(flat_y[k] / 4.0)))
        v = _SITE.get(key)
        if v is None:
            v = _SITE[key] = 1.0 if N._grass_site(key[0] * 4.0 + 2.0, key[1] * 4.0 + 2.0) else 0.0
        flat_o[k] = v
    return out


def main(out_dir=None):
    line = np.array(N.sward_line())
    x0, x1 = line[:, 0].min() - 130.0, line[:, 0].max() + 130.0
    y0, y1 = line[:, 1].min() - 130.0, line[:, 1].max() + 130.0
    xs = np.arange(x0, x1, STEP) + STEP / 2
    ys = np.arange(y0, y1, STEP) + STEP / 2
    GX, GY = np.meshgrid(xs, ys)
    before_keep = np.zeros(GX.shape)       # sum of keep chances (0..1 where one patch)
    before_tufts = np.zeros(GX.shape)      # tufts per m2 (density x keep)
    for x, y, hx, hy, sp, seed in squares_before():
        m = (np.abs(GX - x) <= hx) & (np.abs(GY - y) <= hy)
        k = keep_square(GX[m] * 100.0, GY[m] * 100.0, seed)
        before_keep[m] += k
        before_tufts[m] += k * DENSITY[sp]
    after_keep = np.zeros(GX.shape)
    after_tufts = np.zeros(GX.shape)
    after_rows = [r for r in N.sward_patches()]
    for x, y, hx, hy, sp, seed, dens, z0, z1, band in after_rows:
        m = (np.abs(GX - x) <= hx) & (np.abs(GY - y) <= hy)
        spine = [(x * 100.0 + a, y * 100.0 + b, w) for a, b, w in band["band_spine"]]
        k = keep_band(GX[m] * 100.0, GY[m] * 100.0, spine, band["band_owned"], band["band_blend"])
        after_keep[m] += k
        after_tufts[m] += k * DENSITY[sp] * dens
    # the trail's surroundings: within 30 m of its line, off the trodden track
    dist, _, _ = band_measure(GX * 100.0, GY * 100.0, [(px * 100.0, py * 100.0, 0.0) for px, py in line])
    dist /= 100.0
    sites = site(GX, GY)
    area = STEP * STEP
    report = {}
    for name, keep, tufts in (("before", before_keep, before_tufts), ("after", after_keep, after_tufts)):
        r = {"nominal": float(tufts.sum() * area), "site": float((tufts * sites).sum() * area)}
        if name == "before":
            # every square in full (some lie past the map's frame: round the fumaroles and the crater)
            r["nominal"], r["site"] = 0.0, 0.0
            for x, y, hx, hy, sp, seed in squares_before():
                SX, SY = np.meshgrid(np.arange(x - hx, x + hx, STEP) + STEP / 2, np.arange(y - hy, y + hy, STEP) + STEP / 2)
                k = keep_square(SX * 100.0, SY * 100.0, seed) * DENSITY[sp] * area
                r["nominal"] += float(k.sum())
                r["site"] += float((k * site(SX, SY)).sum())
        for band_m in (15.0, 30.0):
            near = (dist > 2.2) & (dist < band_m) & (sites > 0)
            r["cover%d" % band_m] = float((keep[near] >= 0.3).mean())
            r["mean%d" % band_m] = float(keep[near].mean())
            # the gate .. spring stretch alone (the old squares' trail_points began at the gate)
            near &= GY > N.GATE[1]
            r["gate%d" % band_m] = float((keep[near] >= 0.3).mean())
        r["far_ring"] = r["site"] / FAR_EVERY
        report[name] = r
    print("North meadow grass along the trail (Polar .. spring), estimated:")
    print("  %-7s %10s %10s %9s %9s %9s %9s %8s" % ("", "nominal", "on site", "far ring", "cover15", "cover30", "mean30", "actors"))
    for name, n_act in (("before", len(squares_before())), ("after", len(after_rows))):
        r = report[name]
        print("  %-7s %10.0f %10.0f %9.0f %8.0f%% %8.0f%% %9.2f %8d" % (name, r["nominal"], r["site"], r["far_ring"],
                                                                     100 * r["cover15"], 100 * r["cover30"], r["mean30"], n_act))
    print("  gate..spring only: before %.0f%% / %.0f%%, after %.0f%% / %.0f%% (cover15 / cover30)" % (
        100 * report["before"]["gate15"], 100 * report["before"]["gate30"], 100 * report["after"]["gate15"], 100 * report["after"]["gate30"]))
    print("  (cover: share of the ground 2.2..15 / 30 m off the trail's line, on grass sites, where >= 30 % of the tufts grow)")
    if out_dir:
        from PIL import Image, ImageDraw
        os.makedirs(out_dir, exist_ok=True)
        for name, keep in (("before", before_keep), ("after", after_keep)):
            g = np.clip(keep, 0.0, 1.0)
            img = np.zeros(GX.shape + (3,), dtype=np.uint8)
            img[..., 0] = (150 - 110 * g) * (0.55 + 0.45 * sites)
            img[..., 1] = (130 + 60 * g) * (0.55 + 0.45 * sites)
            img[..., 2] = (95 - 65 * g) * (0.55 + 0.45 * sites)
            im = Image.fromarray(img[::-1])          # north (+y) up
            dr = ImageDraw.Draw(im)
            H = GX.shape[0]
            pts = [((px - x0) / STEP, H - (py - y0) / STEP) for px, py in line]
            dr.line(pts, fill=(200, 60, 40), width=2)
            if name == "after":
                for x, y, hx, hy, *_ in after_rows:
                    dr.rectangle([(x - hx - x0) / STEP, H - (y + hy - y0) / STEP, (x + hx - x0) / STEP, H - (y - hy - y0) / STEP],
                                 outline=(70, 70, 160))
            else:
                for x, y, hx, hy, *_ in squares_before():
                    dr.rectangle([(x - hx - x0) / STEP, H - (y + hy - y0) / STEP, (x + hx - x0) / STEP, H - (y - hy - y0) / STEP],
                                 outline=(70, 70, 160))
            r = report[name]
            dr.text((8, 8), "%s: %.0fk tufts (on site), %.0f%% of 2..30 m off the trail grassed" % (name, r["site"] / 1000, 100 * r["cover30"]),
                    fill=(255, 255, 255))
            im.save(os.path.join(out_dir, "grass_%s.png" % name))
            # a close-up of the hut / camp stretch, 2 px a metre
            cx0, cy0, cx1, cy1 = -120.0, 2380.0, 300.0, 3200.0
            sub = im.crop(((cx0 - x0) / STEP, H - (cy1 - y0) / STEP, (cx1 - x0) / STEP, H - (cy0 - y0) / STEP))
            sub.resize((sub.width * 2, sub.height * 2), Image.NEAREST).save(os.path.join(out_dir, "grass_%s_hut_camp.png" % name))
        print("maps in", out_dir)
    return report


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else None)
