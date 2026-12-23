"""Topi, the dune land east of the town (docs/topi.md): what the Unreal side needs from the map.

  python3 tools/topi.py            -> unreal/Lyudmilovsk/Content/Topi/topi_edge.tbl

The sand of Topi lies over the last ~160 m of the map's landscape along its whole east (inland) edge
(X -1140..-1300) and goes on past it on its own ground (Source/.../Private/Topi/TopiModel.cpp). Where the two overlap
the model needs the map's own height (W.height) to bring the sand up from under it: this writes that strip as a
table. Rerun whenever tools/world_map.py changes the land east of X -1100 or the map's Y extent (--check fails if
the committed table is stale).

The dune's foot: where the sand comes up out of the landscape (tools/topi/topi_foot.txt, written by
`tools/topi/run.sh foot > tools/topi/topi_foot.txt` from the model itself; rerun it after any change to the great dune
or to topi_edge.tbl). drift(x, y) is how much blown sand reaches the landscape west of it; tools/terrain.py hands it
to the terrain generator (TerrainGen.cpp, "blown sand at the foot"), which lays the Sand layer by it.
"""
import math
import os
import struct
import sys

import world_map as W

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
OUT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "Topi", "topi_edge.tbl")
CELL = 6.0
X0, X1 = W.X_MIN - 66.0, W.X_MIN + 174.0
Y0, Y1 = W.Y_MIN - 60.0, W.Y_MAX + 60.0


FOOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "topi", "topi_foot.txt")
_foot = None


def foot_x(y):
    """Map X of the dune's foot at map Y (the first X, going east, where Topi's sand stands over the map's ground)."""
    global _foot
    if _foot is None:
        rows = [tuple(map(float, l.split())) for l in open(FOOT) if l.strip() and not l.startswith("#")]
        _foot = (rows[0][0], rows[1][0] - rows[0][0], [r[1] for r in rows])
    y0, step, xs = _foot
    f = min(max((y - y0) / step, 0.0), len(xs) - 1.000001)
    i = int(f)
    return xs[i] + (xs[i + 1] - xs[i]) * (f - i)


DRIFT_X = -1150.0       # no blown sand reaches east of the foot further than this (map X greater: toward the town)


def _wave(t, seed):
    """A smooth wander in -1..1 from a few incommensurate sines (cheap, deterministic)."""
    return (0.5 * math.sin(t * 1.0 + seed) + 0.3 * math.sin(t * 2.31 + seed * 1.7) + 0.2 * math.sin(t * 5.13 + seed * 2.9))


def drift(x, y):
    """Blown sand off Topi's dunes on the landscape, 0..1: 1 at and under the dune's foot, thinning toward the town
    (+X) over a band that wavers between ~10 and ~40 m: tongues lying along the wind (the axis across the edge), wide
    where a gap in the old dunes lets the sand through, narrow behind the heath's turf. TerrainGen adds the hollows,
    the lee and the grass roots."""
    if x > DRIFT_X:
        return 0.0
    d = x - foot_x(y)                                   # metres west of the foot, toward the town
    if d <= 0.0:
        return 1.0
    # the reach: broad swells along the edge (~160 m and ~60 m), tongues (~22 m) and a little ragged fringe that
    # depends on x too, so the band's inner line is never a copy of the foot's
    r = 0.5 + 0.5 * _wave(y / 26.0, 1.3)
    t = 0.5 + 0.5 * _wave(y / 9.5 + 0.04 * x, 4.1)
    reach = 14.0 + 30.0 * r + 16.0 * t * r + 3.0 * math.sin(x / 4.3 + y / 7.1)
    if d >= reach:
        return 0.0
    k = 1.0 - d / reach
    return k * (0.6 + 0.4 * k)                           # thinning fast at first, then a long thin tail into the grass


def table():
    nx = int(round((X1 - X0) / CELL)) + 1
    ny = int(round((Y1 - Y0) / CELL)) + 1
    z = []
    for j in range(ny):
        y = min(max(Y0 + j * CELL, W.Y_MIN), W.Y_MAX)       # past the map's edge: its last row
        for i in range(nx):
            x = min(max(X0 + i * CELL, W.X_MIN), W.X_MAX)
            z.append(W.height(x, y))
    return struct.pack("<4siiifff", b"TOPE", 2, nx, ny, X0, Y0, CELL) + struct.pack("<%df" % len(z), *z)


if __name__ == "__main__":
    data = table()
    if "--check" in sys.argv:
        old = open(OUT, "rb").read() if os.path.exists(OUT) else b""
        if old != data:
            sys.exit("topi_edge.tbl is stale: rerun python3 tools/topi.py")
        print("topi_edge.tbl is up to date")
    else:
        os.makedirs(os.path.dirname(OUT), exist_ok=True)
        open(OUT, "wb").write(data)
        print("wrote", OUT, len(data), "bytes")
