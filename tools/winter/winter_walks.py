#!/usr/bin/env python3
"""The town's walkways people clear in winter (docs/winter.md "Paths and shovelling"), drawn from the town plan and the
public spaces: Content/City/winter_walks.json, read by ULyudWinterSubsystem with the walk grid's paved cells.

The walk grid (tools/animal_map.py) still has the old flat town's street grid, so on the terraces the only cleared ways
were the doorsteps' stubs: the promenade, Sun Square, the lanes and the axis lay under one even snow, nobody pushed a
shovel there. Here, as strips (segments with a width, Unreal metres):
  - the promenade: a way down the broad walk by the sea and one along the arcade, linked at every stair and sea step;
  - Sun Square: a ring round the fountain and the cross (from the W1 flight, to the stage, to both tree rows): the
    granite sun shows through where it is swept, the rest of the square keeps its snow;
  - the axis: across T1..T4 from grand stair to grand stair, between the axis's lamps (tools/public_spaces.py axis);
  - the lanes: the footway of precast flags along the flats' doors on W2..W5 (tools/street_kit.py);
  - the park's paths and avenue (its 'path' boxes in public_spaces.json).
The game cuts them into the same 12 m patches the shovellers claim; roofs (kiosks, the stations) stay out by the cover.

  python3 tools/winter/winter_walks.py           write
  python3 tools/winter/winter_walks.py --check   fail if the file is not what it would write
  python3 tools/winter/winter_walks.py --png p   a plan drawing
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.normpath(os.path.join(HERE, ".."))
sys.path.insert(0, TOOLS)
import city_plan as C  # noqa: E402
import public_spaces as PS  # noqa: E402
import world_map as W  # noqa: E402

OUT = os.path.join(PS.CONTENT, "City", "winter_walks.json")

PROM_SEA_S, PROM_SEA_W = 36.0, 3.0        # the broad walk's swept way (its slabs run s 25..44)
PROM_IN_S, PROM_IN_W = 58.0, 2.6          # the inner walk's, along the arcade (s 47..70)
RING_R, RING_W = 11.0, 3.0                # round the fountain, outside its rim (9 m + the 0.45 m seat)
CROSS_W = 3.0
AXIS_W = 4.0
FOOT_W = 2.2                              # the lanes' footway (C.FOOTWAY_W 2 m, its edging stone)
STEP = 8.0                                # metres a segment along the coast's bend


def r2(v):
    return round(float(v), 2)


class Walks:
    def __init__(self, face_y):
        self.fy = face_y
        self.segs = []

    def seg(self, a, b, w):
        """a, b map metres (x, y)."""
        if math.hypot(b[0] - a[0], b[1] - a[1]) < 0.05:
            return
        self.segs.append([r2(a[0]), r2(a[1] + self.fy), r2(b[0]), r2(b[1] + self.fy), r2(w)])

    def along(self, s, y0, y1, w):
        """A way at s metres inland from y0 to y1, following the coast's bend."""
        n = max(1, int(math.ceil((y1 - y0) / STEP)))
        pts = [PS.at(s, y0 + (y1 - y0) * k / n) for k in range(n + 1)]
        for a, b in zip(pts, pts[1:]):
            self.seg(a, b, w)

    def across(self, s0, s1, y, w):
        n = max(1, int(math.ceil(abs(s1 - s0) / STEP)))
        pts = [PS.at(s0 + (s1 - s0) * k / n, y) for k in range(n + 1)]
        for a, b in zip(pts, pts[1:]):
            self.seg(a, b, w)


def promenade(Wk, P):
    y0, y1 = C.CITY_Y0, C.CITY_Y1
    Wk.along(PROM_SEA_S, y0, y1, PROM_SEA_W)
    Wk.along(PROM_IN_S, y0, y1, PROM_IN_W)
    links = [b["mid"][1] for b in P.bays.get("W1", []) if b["kind"] in ("stair", "grand")]
    links += [b["mid"][1] for b in P.bays.get("SEA", []) if b["kind"] == "sea_steps"]
    for y in sorted(links):
        Wk.across(C.SEAWALL_S + 0.5, C.wall_s(0, y) - 0.5, y, CROSS_W)


def square(Wk, P):
    y0, y1, s0, s1 = P.plot_rect("P-SQUARE")
    fx, fy, _ = P.spots["S-FOUNTAIN"]["map"]
    fs = W.inland(fx, fy)
    n = 32
    ring = [(fx + math.cos(2 * math.pi * k / n) * RING_R, fy + math.sin(2 * math.pi * k / n) * RING_R) for k in range(n + 1)]
    for a, b in zip(ring, ring[1:]):
        Wk.seg(a, b, RING_W)
    w1 = P.d_stairs.get("ST-AXIS-W1")
    top = W.inland(*w1["top"][:2]) if w1 else s0
    Wk.across(top, fs - RING_R, PS.AXIS_Y, CROSS_W)           # from the W1 flight to the ring
    Wk.across(fs + RING_R, s1 - 4.0, PS.AXIS_Y, CROSS_W)      # to the stage
    for ye in (fy - RING_R, fy + RING_R):                      # to the tree rows on both long sides
        end = y0 + 6.0 if ye < fy else y1 - 6.0
        n = max(1, int(math.ceil(abs(end - ye) / STEP)))
        pts = [PS.at(fs, ye + (end - ye) * k / n) for k in range(n + 1)]
        for a, b in zip(pts, pts[1:]):
            Wk.seg(a, b, CROSS_W)


def axis(Wk, P):
    st = {k: (W.inland(*v["bottom"][:2]), W.inland(*v["top"][:2])) for k, v in P.d_stairs.items() if k.startswith("ST-AXIS-")}
    sq = P.plot_rect("P-SQUARE")
    runs = [(sq[3] - 4.0, st["ST-AXIS-W2"][0]), (st["ST-AXIS-W2"][1], st["ST-AXIS-W3"][0]),
            (st["ST-AXIS-W3"][1], st["ST-AXIS-W4"][0]), (st["ST-AXIS-W4"][1], st["ST-AXIS-W5"][0])]
    for a, b in runs:
        Wk.across(a, b, PS.AXIS_Y, AXIS_W)


def lanes(Wk, P):
    for wall in ("W2", "W3", "W4", "W5"):
        for b in P.bays.get(wall, []):
            if b["kind"] not in ("dwelling", "blank"):
                continue
            (ax, ay), (bx, by) = b["p0"], b["p1"]
            ex, ey = bx - ax, by - ay
            el = math.hypot(ex, ey) or 1.0
            nx, ny = ey / el, -ex / el
            if nx < 0:                                         # seaward (the sea is +x)
                nx, ny = -nx, -ny
            o = FOOT_W / 2
            Wk.seg((ax + nx * o, ay + ny * o), (bx + nx * o, by + ny * o), FOOT_W)


def park(Wk, doc):
    fy = doc["face_y"]
    for bx in doc["boxes"]:
        if bx["kind"] != "path":
            continue
        (cx, cy, _), yaw, (ln, wd, _) = bx["c"], math.radians(bx["yaw"]), bx["size"]
        h = max(0.0, (ln - wd * 0.6) / 2)
        dx, dy = math.cos(yaw) * h, math.sin(yaw) * h
        Wk.seg((cx - dx, cy - fy - dy), (cx + dx, cy - fy + dy), wd)


def build():
    P = PS.Plan()
    with open(PS.OUT, encoding="utf-8") as f:
        doc = json.load(f)
    Wk = Walks(P.face_y)
    promenade(Wk, P)
    square(Wk, P)
    axis(Wk, P)
    lanes(Wk, P)
    park(Wk, doc)
    return {"_doc": "Built by tools/winter/winter_walks.py (docs/winter.md 'Paths and shovelling'); do not edit by hand. "
                    "walks: [x0, y0, x1, y1, width], Unreal metres: the strips people clear in the town in winter, "
                    "added to the walk grid's paved cells.",
            "version": 1, "walks": Wk.segs}


def text_of(doc):
    head = json.dumps({k: v for k, v in doc.items() if k != "walks"}, ensure_ascii=False)[:-1]
    rows = ",\n".join("  " + json.dumps(s) for s in doc["walks"])
    return head + ', "walks": [\n' + rows + "\n]}\n"


def png(doc, path):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    fig, ax = plt.subplots(figsize=(12, 16))
    for x0, y0, x1, y1, w in doc["walks"]:
        ax.plot([x0, x1], [y0, y1], color="#2a6fdb", lw=max(0.6, w * 0.5), solid_capstyle="butt")
    ax.set_aspect("equal")
    plt.savefig(path, dpi=110)


def main():
    doc = build()
    text = text_of(doc)
    if "--png" in sys.argv:
        png(doc, sys.argv[sys.argv.index("--png") + 1])
    if "--check" in sys.argv:
        try:
            with open(OUT, encoding="utf-8") as f:
                old = f.read()
        except OSError:
            old = ""
        if old != text:
            print("winter_walks: %s is stale (run tools/winter/winter_walks.py)" % OUT)
            return 1
        print("winter_walks: up to date (%d strips)" % len(doc["walks"]))
        return 0
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(text)
    print("winter_walks: %d strips, %.0f m -> %s" % (len(doc["walks"]), sum(math.hypot(s[2] - s[0], s[3] - s[1]) for s in doc["walks"]), OUT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
