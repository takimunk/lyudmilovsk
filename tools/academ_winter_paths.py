"""Which of the Academgorodok's walks are cleared of snow in winter: an offline copy of the winter's path mask
(Private/Winter/LyudWinter.cpp, the worker after the shelter: the walk grid's paved cells read at 1 m, the cores of
paving wider than ~8 m keep their snow with whatever touches them within 6 m, two 3x3 majority passes, then a 1.6 m
path from every doorstep to the nearest cleared walk within 150 m and to the next doorstep within 70 m), drawn over
the ensemble (ensemble frame, 0.25 m a pixel) and measured against the walks the square is laid with
(blender/academgorodok/plan.py winter_walk).

  python3 tools/academ_winter_paths.py --grid DIR [--png OUT.png] [--check]

DIR holds animal_world.bin and animal_places.json (tools/animal_map.py --out DIR). --check fails unless 85% of the walks
are cleared and under 6% of the rest (the 2 m grid's steps, the doorsteps' paths) of the square is. Needs numpy, scipy, Pillow.
"""
import argparse
import json
import math
import os
import struct
import sys

import numpy as np
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "blender", "academgorodok"))
import world_map as W  # noqa: E402
import plan as P  # noqa: E402


def load(d):
    with open(os.path.join(d, "animal_world.bin"), "rb") as f:
        b = f.read()
    nx, ny = struct.unpack_from("<ii", b, 4)
    x0, y0, cell = struct.unpack_from("<fff", b, 12)
    at = 24 + nx * ny * 2
    kinds = np.frombuffer(b, dtype=np.uint8, count=nx * ny, offset=at).reshape(ny, nx)
    with open(os.path.join(d, "animal_places.json")) as f:
        doors = [(p[1], p[2]) for p in json.load(f)["places"] if p[0] == 0]
    return kinds, x0, y0, cell, doors


def up(a):
    """2 m grid -> 1 m, bilinear (the cells' centres stay on the even samples)."""
    ny, nx = a.shape
    f = np.zeros((2 * ny - 1, 2 * nx - 1), dtype=np.float32)
    f[::2, ::2] = a
    f[1::2, ::2] = (a[:-1] + a[1:]) / 2
    f[::2, 1::2] = (a[:, :-1] + a[:, 1:]) / 2
    f[1::2, 1::2] = (a[:-1, :-1] + a[1:, :-1] + a[:-1, 1:] + a[1:, 1:]) / 4
    return f


def winter_mask(kinds, x0, y0, cell, doors):
    paved = up(((kinds & 7) == 2).astype(np.float32))
    open_ = up(((kinds & 7) != 0).astype(np.float32)) >= 0.5
    mask = (paved >= 0.5) & open_
    core = ndimage.distance_transform_edt(mask) ** 2 > 16.0
    if core.any():
        mask &= ~(ndimage.distance_transform_edt(~core) ** 2 < 36.0)
    for _ in range(2):
        n = ndimage.uniform_filter(mask.astype(np.float32), size=3, mode="constant") * 9.0
        t = ndimage.uniform_filter(np.ones_like(n), size=3, mode="constant") * 9.0
        mask = (n * 2.0 > t + 1e-3) & open_
    fc = cell / 2.0
    kept = np.argwhere(mask[::2, ::2]) * 2
    kept_xy = np.stack([x0 + kept[:, 1] * fc, y0 + kept[:, 0] * fc], axis=1) if len(kept) else np.zeros((0, 2))

    def line(a, b):
        ln = math.dist(a, b)
        for k in range(int(ln / 0.5) + 1):
            t = k * 0.5 / ln if ln > 0 else 0.0
            px, py = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
            i, j = int(round((px - x0) / fc)), int(round((py - y0) / fc))
            for dj in (-1, 0, 1):
                for di in (-1, 0, 1):
                    if 0 <= j + dj < mask.shape[0] and 0 <= i + di < mask.shape[1] and open_[j + dj, i + di]:
                        mask[j + dj, i + di] = True
    for d in doors:
        if len(kept_xy):
            dd = ((kept_xy - d) ** 2).sum(axis=1)
            k = int(dd.argmin())
            if dd[k] < 150.0 ** 2:
                line(d, kept_xy[k])
        best, nxt = 70.0 ** 2, None
        for e in doors:
            de = (e[0] - d[0]) ** 2 + (e[1] - d[1]) ** 2
            if 1e-4 < de < best:
                best, nxt = de, e
        if nxt:
            line(d, nxt)
    return mask, open_, fc


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--grid", required=True)
    ap.add_argument("--png")
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    kinds, x0, y0, cell, doors = load(a.grid)
    mask, open_, fc = winter_mask(kinds, x0, y0, cell, doors)
    with open(os.path.join(a.grid, "animal_places.json")) as f:
        face = json.load(f)["face_y_cm"] / 100.0
    rx0, rx1, ry0, ry1 = W.ACADEM_RECT
    s = 0.25
    w, h = int((rx1 - rx0) / s), int((ry1 - ry0) / s)
    img = np.zeros((h, w, 3), dtype=np.uint8)
    n_walk = n_walk_c = n_rest = n_rest_c = 0
    for r in range(h):
        ly = ry1 - (r + 0.5) * s
        for c in range(w):
            lx = rx0 + (c + 0.5) * s
            mx, my = W.academ_to_map(lx, ly)
            i, j = int(round((mx - x0) / fc)), int(round((my + face - y0) / fc))
            if not (0 <= j < mask.shape[0] and 0 <= i < mask.shape[1]):
                continue
            walk = P.winter_walk(lx, ly)
            if not open_[j, i]:
                img[r, c] = (60, 50, 45)                    # a house
                continue
            cleared = mask[j, i]
            img[r, c] = (95, 95, 98) if cleared else (236, 240, 246)
            if walk and not cleared:
                img[r, c] = (250, 200, 200)                 # a walk left under snow
            elif walk and cleared:
                img[r, c] = (70, 72, 78)
            if c % 2 == 0 and r % 2 == 0:
                if walk:
                    n_walk += 1
                    n_walk_c += int(cleared)
                elif r % 4 == 0 and c % 4 == 0:
                    n_rest += 1
                    n_rest_c += int(cleared)
    fw = n_walk_c / max(n_walk, 1)
    fr = n_rest_c / max(n_rest, 1)
    print("academ winter paths: walks cleared %.1f%% (%d samples), the rest cleared %.1f%%" % (100 * fw, n_walk, 100 * fr))
    if a.png:
        from PIL import Image, ImageDraw
        os.makedirs(os.path.dirname(os.path.abspath(a.png)), exist_ok=True)
        im = Image.fromarray(img)
        dr = ImageDraw.Draw(im)
        P.square_mesh()               # fills SQUARE_PLANTS and SQUARE_LAMPS

        def px(x, y):
            return ((x - rx0) / s, (ry1 - y) / s)
        for pl in P.SQUARE_PLANTS:
            if pl["species"] in ("Privet", "Spiraea"):
                cx, cy = px(*pl["at"][:2])
                dr.rectangle((cx - 1.6, cy - 1.6, cx + 1.6, cy + 1.6), fill=(60, 110, 60))      # a hedge (snow on top)
        for x, y, _z in P.SQUARE_LAMPS:
            cx, cy = px(x, y)
            dr.ellipse((cx - 3, cy - 3, cx + 3, cy + 3), fill=(255, 196, 80))                # a park lamp
        fx, fy = P.SQUARE["fountain"]
        cx, cy = px(fx, fy)
        dr.ellipse((cx - 5, cy - 5, cx + 5, cy + 5), outline=(150, 160, 175), width=2)        # the fountain's basin
        im.save(a.png)
        print("->", a.png)
    if a.check and (fw < 0.85 or fr > 0.06):
        print("FAIL: walks %.2f < 0.85 or the rest %.2f > 0.06" % (fw, fr))
        sys.exit(1)


if __name__ == "__main__":
    main()
