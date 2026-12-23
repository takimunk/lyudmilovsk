#!/usr/bin/env python3
"""The harbour's dressing on the pier (blender/city/buildings/_harbour.py, docs/city/harbour.md) keeps out of the way.

Builds the lighthouse's harbour pieces in memory (citykit, no Blender needed) and checks, in map metres:

  lamps     every light of the pier in Content/City/public_spaces.json has a harbour lamp standard under it and no
            kit lamp prop (the standard is the building's, the light the public spaces' pool); no standard without one
  walk      on the deck nothing in the middle lane (|u| < LANE: people, the hero, the S-PIER-HEAD stroll path)
  seats     no piece within BODY of a seat or a standing slot of a spot on the pier or its head (benches, the rail,
            the sunrise point), nor on a stroll path point
  props     no piece on a kit bench, bin or railing post of the public spaces
  landing   the hired rowing boat's landing (Content/Fishing/fishing.json boat.landing) and the motor ship's stage
            (the head's seaward edge): nothing solid within CLEAR of the landing, nothing past the head's seaward rim
  teleports Dev.Tp points on the pier (Content/Dev/teleports/*.json) not on a piece

    python3 tools/city/check_harbour.py [-v]
Exit 1 on a problem.
"""
import glob
import json
import math
import os
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
for p in (os.path.join(ROOT, "blender", "city"), os.path.join(ROOT, "blender", "city", "buildings"),
          os.path.join(ROOT, "blender", "academgorodok"), os.path.join(ROOT, "tools"), os.path.join(ROOT, "tools", "city")):
    sys.path.insert(0, p)
CONTENT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content")

LANE = 2.0          # half-width of the deck's middle lane kept clear (m)
BODY = 0.55         # a sitter's or stander's room round a slot (m)
CLEAR = 0.9         # round the rowing boat's landing point


def poly_dist(pt, poly):
    """Distance from a point to a polygon (0 inside)."""
    x, y = pt
    inside = False
    n = len(poly)
    best = 1e9
    for i in range(n):
        ax, ay = poly[i]
        bx, by = poly[(i + 1) % n]
        if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / ((by - ay) or 1e-12) + ax:
            inside = not inside
        ex, ey = bx - ax, by - ay
        L2 = ex * ex + ey * ey or 1e-12
        t = max(0.0, min(1.0, ((x - ax) * ex + (y - ay) * ey) / L2))
        best = min(best, math.hypot(x - ax - ex * t, y - ay - ey * t))
    return 0.0 if inside else best


def main():
    verbose = "-v" in sys.argv
    import citykit
    import _harbour
    import harbour_layout as HL
    B = citykit.Building("hyperboloid_tower")
    _harbour.build(B)
    f = HL.frame()
    plan = json.load(open(os.path.join(CONTENT, "City", "city_plan.json")))
    plot = next(p for p in plan["plots"] if p["id"] == "P-PIER")
    ya = math.radians(plot["yaw"])
    fx, fy = plot["front"][0], plot["front"][1]

    def b2m(x, y):                       # building -> map (tools/city/interiors.py local_to_world)
        return (fx + x * math.sin(ya) - y * math.cos(ya), fy - x * math.cos(ya) - y * math.sin(ya))

    def m2pier(x, y):
        dx, dy = x - f["x0"], y - f["y0"]
        return (dx * f["ux"] + dy * f["uy"], dx * f["nx"] + dy * f["ny"])

    pieces = []
    linear = {"harbour_wale", "harbour_rings", "harbour_pile_weather", "harbour_deck_ropes", "harbour_ladder",
              "harbour_davit_boat", "harbour_head_tyres",
              "harbour_deck_marks"}      # on the edges, over the water, under the deck, or flat paint and stains on it
    for it in B.kit_items:
        if it["name"] in linear:
            continue
        pieces.append((it["name"], [b2m(*p) for p in it["foot"]], it["solid"] or it["name"] in (
            "harbour_lamp", "harbour_bollard", "harbour_lifebuoy", "harbour_upturned_boat", "harbour_cradle_boat",
            "harbour_davits")))
    bad = []
    ps = json.load(open(os.path.join(CONTENT, "City", "public_spaces.json")))
    face = ps["face_y"]
    head_r = HL.PIER_HEAD / 2

    def on_pier(x, y):
        u, d = m2pier(x, y)
        return (abs(u) < HL.PIER_W / 2 + 0.5 and -1.0 < d < f["head0"] + 0.5) or (abs(u) < head_r + 0.5 and f["head0"] - 0.5 < d < f["hc"] + head_r + 0.5)

    # lamps
    pts = [(f["x0"] + f["ux"] * u + f["nx"] * d, f["y0"] + f["uy"] * u + f["ny"] * d) for u, d, z in HL.lamp_points()]
    lights = [(l["at"][0], l["at"][1] - face) for l in ps["lights"] if on_pier(l["at"][0], l["at"][1] - face)]
    for lx, ly in lights:
        if not any(math.hypot(lx - x, ly - y) < 0.05 for x, y in pts):
            bad.append("lamps: a pier light at (%.1f, %.1f) has no harbour standard" % (lx, ly))
    for x, y in pts:
        if not any(math.hypot(lx - x, ly - y) < 0.05 for lx, ly in lights):
            bad.append("lamps: a harbour standard at (%.1f, %.1f) has no light" % (x, y))
    kit = [(p["kind"], p["at"][0], p["at"][1] - face) for p in ps["props"] if on_pier(p["at"][0], p["at"][1] - face)]
    for k, x, y in kit:
        if k in ("lamp", "lamp_park") and any(math.hypot(x - px, y - py) < 0.5 for px, py in pts):
            bad.append("lamps: a kit %s still stands at the harbour standard (%.1f, %.1f)" % (k, x, y))
    # walk lane, seats, props
    slots, paths = [], []
    for sp in ps["spots"]:
        for sl in sp.get("slots", []):
            x, y = sl["pos"][0], sl["pos"][1] - face
            if on_pier(x, y):
                slots.append((sp["id"], x, y))
        for q in sp.get("path", []):
            if on_pier(q[0], q[1] - face):
                paths.append((sp["id"], q[0], q[1] - face))
    for name, foot, solid in pieces:
        us = [m2pier(*p) for p in foot]
        if all(d < f["head0"] - 0.5 for _, d in us):
            if any(abs(u) < LANE for u, _ in us) or (min(u for u, _ in us) < 0 < max(u for u, _ in us)):
                bad.append("walk: %s in the deck's middle lane at %s" % (name, foot[0]))
        if max(d for _, d in us) > f["hc"] + head_r - 0.3:
            bad.append("landing: %s past the head's seaward rim" % name)
        for sid, x, y in slots:
            if poly_dist((x, y), foot) < BODY:
                bad.append("seats: %s within %.2f m of %s's slot (%.1f, %.1f)" % (name, BODY, sid, x, y))
        for sid, x, y in paths:
            if poly_dist((x, y), foot) < BODY:
                bad.append("seats: %s on %s's path (%.1f, %.1f)" % (name, sid, x, y))
        for k, x, y in kit:
            if k in ("bench_promenade", "bench_park", "bin", "railing_post", "lamp") and poly_dist((x, y), foot) < 0.5:
                bad.append("props: %s on a kit %s at (%.1f, %.1f)" % (name, k, x, y))
        if verbose:
            print("  %-24s u %.1f..%.1f d %.1f..%.1f" % (name, min(u for u, _ in us), max(u for u, _ in us),
                                                         min(d for _, d in us), max(d for _, d in us)))
    # the rowing boat's landing
    fish = json.load(open(os.path.join(CONTENT, "Fishing", "fishing.json")))["boat"]
    lx, ly = (fish["ue"][0] + fish["landing"][0]) / 100.0, (fish["ue"][1] + fish["landing"][1]) / 100.0 - face
    for name, foot, solid in pieces:
        if solid and poly_dist((lx, ly), foot) < CLEAR:
            bad.append("landing: %s within %.1f m of the rowing boat's landing (%.1f, %.1f)" % (name, CLEAR, lx, ly))
    # teleports
    n_tp = 0
    for path in glob.glob(os.path.join(CONTENT, "Dev", "teleports", "*.json")):
        doc = json.load(open(path))
        items = doc if isinstance(doc, list) else doc.get("teleports", doc.get("points", []))
        for t in items if isinstance(items, list) else []:
            if not isinstance(t, dict) or "x" not in t:
                continue
            x, y = t["x"], t["y"]                     # map metres (the file's about)
            if not on_pier(x, y):
                continue
            n_tp += 1
            for name, foot, solid in pieces:
                if poly_dist((x, y), foot) < 0.5:
                    bad.append("teleports: %s lands on %s" % (t.get("id"), name))
    for b in bad:
        print("PROBLEM", b)
    print("check_harbour: %d pieces, %d pier lights, %d slots, %d path points, %d teleports; %d problems" % (
        len(pieces), len(lights), len(slots), len(paths), n_tp, len(bad)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
