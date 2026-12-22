"""The harbour's layout on the pier (docs/city/harbour.md), shared by tools/public_spaces.py (the pier's lamp lights)
and blender/city/buildings/_harbour.py (the lamp standards, ladders, bollards, fenders, boats, the fishermen's gear).

The pier's frame: u = metres north of its axis (map +y), d = metres out to sea from the seawall's top (C.SEAWALL_S),
z = metres over T0 (the head's deck; the deck between is 1.5 cm higher). The deck itself is tools/city_mesh.py pier().
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
import city_plan as C  # noqa: E402
import world_map as W  # noqa: E402

PIER_Y, PIER_W, PIER_OUT, PIER_HEAD = 905.0, 12.0, -140.0, 26.0    # tools/city_mesh.py, tools/public_spaces.py
T0 = -39.5                       # the head's deck (city_plan.json terrace T0)
HW_LOCAL = W.SEA_Z - T0          # high water of springs under the deck (-3.5 m); the tide falls 4.5 m more
FENDER_OUT, FENDER_STEP = 0.28, 3.5

# (side, d): ladders down the deck's sides (south 22: the hired rowing boat's landing, fishing.json); each gets a
# bollard at d + 1.5, a cleat at d - 0.9, a life-buoy stand at d - 2.2, a coil at d + 2.35, tyres at d -+ 4
LADDERS = ((-1, 22.0), (1, 60.0), (-1, 118.0), (1, 132.0))
# boats out of the water on the deck (kind, u, d): between the benches and lamps, along the rail, the walk kept clear
BOATS_ON_DECK = (("upturned", 3.6, 47.0), ("cradle", -3.75, 89.0))
LAMP_FIRST, LAMP_STEP = 12.0, 28.0


def frame():
    x0, y0 = C.to_map(C.SEAWALL_S, PIER_Y)
    x1, y1 = C.to_map(PIER_OUT, PIER_Y)
    ln = math.hypot(x1 - x0, y1 - y0)
    nx, ny = (x1 - x0) / ln, (y1 - y0) / ln
    hc = ln + PIER_HEAD / 2 - 2.0
    return {"x0": x0, "y0": y0, "nx": nx, "ny": ny, "ux": -ny, "uy": nx, "ln": ln, "hc": hc,
            "head0": hc - PIER_HEAD / 2}


def lamp_points():
    """(u, d, z) of the pier's lamp standards: down the deck every 28 m on both sides, the head's four corners."""
    f = frame()
    out = []
    d = LAMP_FIRST
    while d < f["head0"] - 4.0:
        for side in (-1, 1):
            out.append((side * (PIER_W / 2 - 0.8), d, 0.015))
        d += LAMP_STEP
    h = PIER_HEAD / 2
    for cu, cd in ((-h + 1.5, f["hc"] - h + 1.5), (h - 1.5, f["hc"] - h + 1.5), (-h + 1.5, f["hc"] + h - 1.5),
                   (h - 1.5, f["hc"] + h - 1.5)):
        out.append((cu, cd, 0.0))
    return out
