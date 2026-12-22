"""The terrain generator's real output for a window of the map, in a minute instead of the whole map's hour: writes
terrain_in.* for the window only (tools/terrain.py with its grid narrowed), runs northgen on it. For looking at the
North's river without Unreal (docs/north.md "A look without Unreal"; river_view.py draws eye-level views from it).

    python3 tools/north_sim/river_window.py OUT_DIR [x0 x1 y0 y1]     (map metres; default: the river from the
                                                                         crossing to the sea)
    ROOT=/other/checkout python3 .../river_window.py ...               (the land of another checkout: a baseline)

The window's edges see no ground beyond them (rain drops start and end inside), so trust it ~40 m in from its edges.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.environ.get("ROOT") or os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools"))

import terrain as T  # noqa: E402

WINDOW = (-420.0, 520.0, 1700.0, 2260.0)


def main(out, x0, x1, y0, y1):
    os.makedirs(out, exist_ok=True)
    T.GRID_X0, T.GRID_Y0 = int(x0), int(y0)
    T.GRID_NX, T.GRID_NY = int(x1 - x0) + 1, int(y1 - y0) + 1
    T.HOLE_Y = (0, 0)                                  # the portal and the railway's holes are far away
    T.railway_holes = lambda: []
    T.europa_holes = lambda: []
    T.write_inputs(out)
    exe = os.path.join(out, "northgen")
    src = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source", "Lyudmilovsk", "Private")
    subprocess.check_call(["clang++", "-std=c++17", "-O2", "-Wall", "-Wshadow", "-I" + os.path.join(src, "Terrain"), "-o", exe,
                           os.path.join(HERE, "northgen.cpp"), os.path.join(src, "Terrain", "TerrainGen.cpp")])
    subprocess.check_call([exe, out, out, str(y0)])


if __name__ == "__main__":
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    main(a[0], *(tuple(float(v) for v in a[1:5]) if len(a) >= 5 else WINDOW))
