"""Where the North's river plain meets Topi's sand (the river's head, map X ~-1225, Y ~2000..2090): the landscape of a
river_window.py run with Topi's own ground (tools/topi/run.sh grid, the model itself) laid over it wherever the sand
stands higher, as the game draws the two. Prints, row by row, what the landscape is just short of the dune's foot (the
seam the eye sees: the landscape's layers against Topi's sand, whose colour at its foot is the landscape's Sand,
docs/topi.md Topi.FootBlend) and draws a top-down crop and eye-level views up the river's head.

    python3 tools/north_sim/river_window.py OUT -1300 -1020 1880 2220
    python3 tools/north_sim/topi_seam.py OUT PREFIX          (needs tools/topi/run.sh built once: Saved/Topi/topitest)
"""
import os
import subprocess
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.environ.get("ROOT") or os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "tools"))

import river_view as V  # noqa: E402

SAND = np.array([0.78, 0.72, 0.58], np.float32)         # northgen's Sand colour = Topi's at its foot (FootBlend)
QUARTZ = np.array([0.80, 0.78, 0.72], np.float32)       # Topi's own paler, greyer sand ~100 m past the foot
VIEWS = [
    ("head_up", -1150.0, 2046.0, 180.0, 1.7, 2.0),       # on the plain 75 m short of the dune, looking up the valley
    ("head_near", -1200.0, 2030.0, 175.0, 1.7, 0.0),     # 25 m from the foot
    ("bank_n", -1180.0, 2088.0, 205.0, 1.7, 0.0),        # on the north terrace looking across the head
]
BAND = (1990.0, 2100.0)                                  # the rows the river's plain and its banks cross


def topi_grid(x0, y0, nx, ny):
    exe = os.path.join(ROOT, "Saved", "Topi", "topitest")
    z = np.full((ny, nx), -1e9, np.float32)
    size = 160
    for by in range(0, ny, size):
        for bx in range(0, nx, size):
            out = subprocess.check_output([exe, "grid", str(x0 + bx), str(y0 + by), str(size), "1"], cwd=ROOT, text=True)
            for line in out.split("\n"):
                p = line.split()
                if len(p) < 3:
                    continue
                i, j = int(round(float(p[0]) - x0)), int(round(float(p[1]) - y0))
                if 0 <= i < nx and 0 <= j < ny:
                    z[j, i] = float(p[2])
    return z


def main():
    d, prefix = sys.argv[1], sys.argv[2]
    meta, h, alb = V.load(d)
    nx, ny, x0, y0 = meta["nx"], meta["ny"], meta["x0"], meta["y0"]
    east = min(nx, int(-1150 - x0) + 1)                   # Topi is never over the map west of -1150 (topi.DRIFT_X)
    tz = np.full((ny, nx), -1e9, np.float32)
    tz[:, :east] = topi_grid(x0, y0, east, ny)
    over = tz > h
    # the sand turns from the foot's colour to Topi's own over ~100 m (map X falls into Topi)
    foot = np.full(ny, np.nan)
    for j in range(ny):
        k = np.nonzero(over[j, :east])[0]
        if len(k):
            foot[j] = x0 + k.max()
    xs = x0 + np.arange(nx)[None, :]
    t = np.clip((np.nan_to_num(foot, nan=-1e9)[:, None] - xs) / 100.0, 0.0, 1.0)[..., None]
    topi_col = SAND * (1 - t) + QUARTZ * t
    hc = np.where(over, tz, h)
    ac = np.where(over[..., None], topi_col, alb)
    # the seam: the landscape 1..6 m short of the foot in each row (the cells the eye sees meet the sand)
    bad, rows = 0, 0
    print("   y   foot x   landscape 1..6 m short of the foot (r g b)  sand-like")
    for j in range(ny):
        y = y0 + j
        if not (BAND[0] <= y <= BAND[1]) or np.isnan(foot[j]):
            continue
        i = int(foot[j] - x0)
        c = alb[j, i + 1:i + 7].mean(axis=0)
        ok = np.abs(c - SAND).max() < 0.1
        rows += 1
        bad += not ok
        if y % 5 == 0:
            print("%5d %8.1f   %.2f %.2f %.2f   %s" % (y, foot[j], c[0], c[1], c[2], "yes" if ok else "NO"))
    print("seam rows Y %.0f..%.0f: %d of %d rows meet the sand in another colour" % (BAND[0], BAND[1], bad, rows))
    wz = V.water_grid(meta, ny, nx)
    top, col, wet = V.surface(hc, wz, V.shade(hc, ac))
    os.makedirs(os.path.dirname(os.path.abspath(prefix)), exist_ok=True)
    crop = col[int(BAND[0] - 60 - y0):int(BAND[1] + 60 - y0), :int(-1080 - x0)]
    Image.fromarray((np.clip(crop[::-1, ::-1], 0, 1) * 255).astype(np.uint8)).resize((crop.shape[1] * 3, crop.shape[0] * 3),
                                                                                       Image.NEAREST).save(prefix + "_map.png")
    print(prefix + "_map.png")
    for name, x, y, hd, eye, pitch in VIEWS:
        img = V.render(meta, top, col, wet, x, y, hd, eye, pitch)
        Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8)).save("%s_%s.png" % (prefix, name))
        print("%s_%s.png" % (prefix, name))


if __name__ == "__main__":
    main()
