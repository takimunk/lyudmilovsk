#!/usr/bin/env python3
"""Benches and seats of the town buildings (blender/city/buildings/<type>.py): nobody sits on air, nobody sits in a door.

Builds every building type in memory (citykit, as blender/city/build_city.py does, without writing anything) and checks
each sitting point: a "seat" thing (its pos is the cushion) and a "bench" spot (its pos is on the floor, the cushion
SEAT_H over it).

  board   the seat surface under the point (an upward face SEAT_DZ round the cushion, within REACH across) must be in
          the shell (SM_<type>) when the bench's supports are: a bench whose legs went into the shell and its board into
          SM_<type>_Detail was drawn as two concrete legs with nobody's board between them in the game (school's
          courtyard, 2026-12), and the Detail mesh has no collision either. One piece, one mesh.
  air     no seat surface at all under the point. The points already known (tools/city/bench_seats_known.json, each with
          why) are listed, not failed; a new one fails.
  door    no sitting point (with a body's room round it, BODY) in a door's way: across the door's width plus SIDE each
          side, OUT metres out of it (the leaf's swing and the step in) and the leaf's width in. Entrances of every kind.

    python3 tools/city/check_bench_seats.py              every type (pip's bpy or Blender's python for the types that
                                                         need mathutils; without it those are SKIP)
    python3 tools/city/check_bench_seats.py school,unite_block
Exit 1 on a failure. Wired into tools/run_all_suites.sh (row check_bench_seats).
"""
import glob
import importlib
import json
import math
import os
import sys

try:                                            # mathutils for the types that ray-cast their wall hangings
    import bpy  # noqa: F401
except ImportError:
    pass

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "blender", "city"))
sys.path.insert(0, os.path.join(ROOT, "blender", "city", "buildings"))
KNOWN = os.path.join(ROOT, "tools", "city", "bench_seats_known.json")

SEAT_H = 0.45                  # a bench spot's cushion over its floor (m)
SEAT_DZ = (-0.15, 0.08)        # the seat surface's z round the cushion
REACH = 0.1                    # how far across the surface may end short of the point (slats, a cushion's edge)
BODY = 0.25                    # a sitter's room round the point
SIDE, OUT, LEAF_MAX = 0.3, 1.5, 1.2


def _normal_z(p):
    nx = ny = nz = 0.0
    for i in range(len(p)):
        a, b = p[i], p[(i + 1) % len(p)]
        nx += (a[1] - b[1]) * (a[2] + b[2])
        ny += (a[2] - b[2]) * (a[0] + b[0])
        nz += (a[0] - b[0]) * (a[1] + b[1])
    n = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
    return nz / n


def _polys(mesh):
    V = mesh.verts
    return [[V[i] for i in f[1]] for f in mesh.faces]


def _bbox(p):
    xs, ys, zs = [q[0] for q in p], [q[1] for q in p], [q[2] for q in p]
    return min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)


class _Index:
    """The up-facing faces and all faces of a mesh by their bounding boxes, on a 2 m grid."""

    def __init__(self, mesh):
        self.cells = {}
        for p in _polys(mesh):
            if len(p) < 3:
                continue
            b = _bbox(p)
            rec = (b, _normal_z(p))
            for gx in range(int(math.floor(b[0] / 2)), int(math.floor(b[1] / 2)) + 1):
                for gy in range(int(math.floor(b[2] / 2)), int(math.floor(b[3] / 2)) + 1):
                    self.cells.setdefault((gx, gy), []).append(rec)

    def near(self, x, y):
        return self.cells.get((int(math.floor(x / 2)), int(math.floor(y / 2))), [])

    def tops(self, x, y, h):
        return [b for b, nz in self.near(x, y) if nz > 0.9 and h + SEAT_DZ[0] <= b[5] <= h + SEAT_DZ[1]
                and b[0] - REACH <= x <= b[1] + REACH and b[2] - REACH <= y <= b[3] + REACH]

    def supports(self, top, floor):
        """Faces standing under a seat surface's box (a bench's legs, its rail) between the floor and the surface."""
        x0, x1, y0, y1, _, z1 = top
        return [b for b, nz in self.near((x0 + x1) / 2, (y0 + y1) / 2) if abs(nz) < 0.5
                and b[0] >= x0 - 0.02 and b[1] <= x1 + 0.02 and b[2] >= y0 - 0.02 and b[3] <= y1 + 0.02
                and b[4] <= floor + 0.05 and b[5] <= z1 + 0.01 and b[5] > floor + 0.1]


def sitting_points(B):
    out = []
    for s in B.spots:
        if s.get("kind") == "bench":
            x, y, z = s["pos"]
            out.append(("spot", s["id"], x, y, z + SEAT_H, z))
    for t in B._things_out():
        if t.get("kind") == "seat":
            x, y, z = t["pos"]
            out.append(("thing", t["id"], x, y, z, z - (t.get("height") or SEAT_H)))
    return out


def door_hits(B, x, y, floor):
    hits = []
    for e in B.entrances:
        if abs(floor - e["pos"][2]) > 0.6:
            continue
        a = math.radians(e["yaw"])
        ox, oy, rx, ry = math.sin(a), -math.cos(a), math.cos(a), math.sin(a)      # out of the door, to its right
        dx, dy = x - e["pos"][0], y - e["pos"][1]
        t, d = dx * rx + dy * ry, dx * ox + dy * oy
        w = e.get("width", 1.0)
        leaf = min(w / max(1, e.get("leaves", 1)), LEAF_MAX)
        if abs(t) <= w / 2 + SIDE + BODY and -(leaf + BODY) <= d <= OUT + BODY:
            hits.append("%s (%s): %.2f m across, %.2f m out" % (e["id"], e["kind"], t, d))
    return hits


def check_building(B):
    """[(rule, point id, text)] for one built building."""
    shell, detail = _Index(B.m), _Index(B.detail)
    out = []
    for kind, pid, x, y, h, floor in sitting_points(B):
        where = "%s %s at (%.2f, %.2f, %.2f)" % (kind, pid, x, y, h)
        ts, td = shell.tops(x, y, h), detail.tops(x, y, h)
        if not ts and not td:
            out.append(("air", "%s:%s" % (kind, pid), where + ": no seat surface under it"))
        elif not ts and any(shell.supports(t, floor) for t in td):
            out.append(("board", "%s:%s" % (kind, pid), where + ": its board is in the Detail mesh, its legs in the shell"))
        for hit in door_hits(B, x, y, floor):
            out.append(("door", "%s:%s" % (kind, pid), where + ": in the way of door " + hit))
    return out


def builds(types):
    import citykit
    for t in types:
        try:
            mod = importlib.import_module(t)
        except ImportError as ex:
            yield t, None, "SKIP (%s)" % ex
            continue
        variants = getattr(mod, "VARIANTS", {}) or {None: {}}
        for v, over in variants.items():
            mod = importlib.reload(mod)
            for k, val in over.items():
                setattr(mod, k, val)
            B = citykit.Building(t)
            try:
                mod.build(B)
            except ImportError as ex:
                yield t, None, "SKIP (%s)" % ex
                break
            yield (t if v is None else "%s/%s" % (t, v)), B, None


def main(argv):
    names = [a for a in argv if not a.startswith("-")]
    if names:
        types = [t for a in names for t in a.split(",") if t]
    else:
        types = sorted(os.path.basename(f)[:-3] for f in glob.glob(os.path.join(ROOT, "blender", "city", "buildings", "*.py"))
                       if not os.path.basename(f).startswith("_"))
    with open(KNOWN) as f:
        known = {k: v for k, v in json.load(f).items() if not k.startswith("_")}
    fails, listed, seen, skipped = [], [], set(), set()
    for tid, B, skip in builds(types):
        if B is None:
            print("%-28s %s" % (tid, skip))
            skipped.add(tid.split("/")[0])
            continue
        probs = check_building(B)
        for rule, pid, text in probs:
            key = "%s %s %s" % (tid, rule, pid)
            seen.add(key)
            if key in known:
                listed.append("%s %s: %s  [%s]" % (tid, rule, text, known[key]))
            else:
                fails.append("%s %s: %s" % (tid, rule.upper(), text))
        print("%-28s %d sitting points, %d problems" % (tid, len(sitting_points(B)), len(probs)))
    for s in listed:
        print("known  " + s)
    stale = sorted(k for k in known if k.split(" ")[0].split("/")[0] in types
                   and k.split(" ")[0].split("/")[0] not in skipped and k not in seen)
    for k in stale:
        print("gone   %s (fixed: take it off %s)" % (k, os.path.relpath(KNOWN, ROOT)))
    for s in fails:
        print("FAIL   " + s)
    print("check_bench_seats: %d failures, %d known, %d gone from the known list, %d types skipped (no bpy/mathutils: not checked)"
          % (len(fails), len(listed), len(stale), len(skipped)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
