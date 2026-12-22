"""The North's woods without Unreal: a map of north.wood() (which mix grows where, how thick) and the trees the game
would stand, estimated from the forest tiles (world_map.forests: count = KeepShare of a 5 m grid) thinned by the cover
mask (forest_cover) the way AProceduralForest thins them (a cell keeps its tree with probability cover). Prints the
expected instances per mix, in the woods (Y 1450..2700) and within 150 m of the trail (town -> Polar -> the crossing
-> the gate), so a change to the woods can be held to the same or fewer trees.

    python3 tools/north_sim/wood_look.py OUT.png           (ROOT=/other/checkout: another checkout's woods)
"""
import math
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.environ.get("ROOT") or os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools"))

import world_map as W  # noqa: E402
import north as N  # noqa: E402

STEP = 5.0                       # the forests' grid (world_map.FOREST_SPACING)
BOX = (-1330.0, 560.0, 1450.0, 2700.0)
COL = {"old": (0.12, 0.3, 0.14), "ridge_pine": (0.2, 0.36, 0.12), "ridge_spruce": (0.06, 0.22, 0.14),
       "gallery": (0.55, 0.62, 0.2), "riverbar": (0.75, 0.8, 0.3), "stonebirch": (0.85, 0.6, 0.3),
       "birchpark": (0.85, 0.6, 0.3), "dwarfpine": (0.2, 0.3, 0.25), "alder": (0.4, 0.5, 0.2),
       "shrub": (0.5, 0.45, 0.3), "rhodo": (0.6, 0.6, 0.2)}


def trail():
    import terrain as T
    pts = []
    for a, b in (("polar", "river_south"), ("river_north", "north_gate")):
        pts += T._route(N.ANCHORS[a], N.ANCHORS[b]) or [N.ANCHORS[a], N.ANCHORS[b]]
    pts += [p for t in N.fixed_tracks() for p in t]
    return np.array(pts)


def main(out):
    tiles = [t for t in W.forests() if BOX[2] - 100 < t[1] < BOX[3] + 100 and BOX[0] - 300 < t[0] < BOX[1] + 300]
    tr = trail()
    per_mix, near_mix, ages = {}, {}, {}
    young_share = {}
    for (x, y, hx, hy, mix, count, spacing, z0, z1, seed) in tiles:
        nx, ny = max(1, math.ceil(2 * hx / spacing)), max(1, math.ceil(2 * hy / spacing))
        keep = min(1.0, count / (nx * ny))
        xs = x - hx + (np.arange(nx) + 0.5) * spacing
        ys = y - hy + (np.arange(ny) + 0.5) * spacing
        tot = near = 0.0
        young = 0.0
        for py in ys:
            for px in xs:
                c = W.forest_cover(float(px), float(py))
                if c <= 0.0:
                    continue
                tot += c
                young += c * min(1.0, 0.3 + 0.5 * (1.0 - c))
                if np.min(np.hypot(tr[:, 0] - px, tr[:, 1] - py)) < 150.0:
                    near += c
        per_mix[mix] = per_mix.get(mix, 0.0) + tot * keep
        near_mix[mix] = near_mix.get(mix, 0.0) + near * keep
        young_share[mix] = young_share.get(mix, 0.0) + young * keep
    print("expected trees in the North's woods (Y %.0f..%.0f), by mix: total / within 150 m of the trail / young share" % BOX[2:])
    for m in sorted(per_mix, key=lambda k: -per_mix[k]):
        print("  %-13s %8.0f %8.0f   %.2f" % (m, per_mix[m], near_mix[m], young_share[m] / max(per_mix[m], 1e-9)))
    print("  %-13s %8.0f %8.0f" % ("ALL", sum(per_mix.values()), sum(near_mix.values())))
    # the map: mix colour by cover over the land's shading
    sx = int((BOX[1] - BOX[0]) / 4.0)
    sy = int((BOX[3] - BOX[2]) / 4.0)
    img = np.zeros((sy, sx, 3), np.float32)
    for j in range(sy):
        y = BOX[3] - j * 4.0
        for i in range(sx):
            x = BOX[1] - i * 4.0                     # west on the left, as northgen draws it
            mix, c = N.wood(x, y)
            base = np.array((0.55, 0.6, 0.45)) if W.inland(x, y) > W.BEACH_W else np.array((0.3, 0.45, 0.6))
            if N.R.info(x, y) is not None and N.R.info(x, y)["e"] <= 0.0:
                base = np.array((0.7, 0.68, 0.62))
            img[j, i] = base * (1 - c) + np.array(COL.get(mix, (1, 0, 1))) * c
    for p in tr:
        i, j = int((BOX[1] - p[0]) / 4.0), int((BOX[3] - p[1]) / 4.0)
        if 0 <= i < sx and 0 <= j < sy:
            img[j, i] = (0.9, 0.1, 0.1)
    Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8)).save(out)
    print(out)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    main(sys.argv[1])
