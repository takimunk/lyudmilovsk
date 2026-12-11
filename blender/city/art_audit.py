"""The wall-art audit (city_backlog P5 "unique wall art per building"): no atlas picture hung twice in one room.

Called by build_city.py's lint for every built type (or variant); prints

    art: <n> pieces, <c> cells; room repeats <r>[: cell x2 (where) ...]; building repeats <b>[: cells]

What counts as wall art: the kit's picture, poster, banner, mosaic_panel and wall_map showing a picture cell (paintings,
posters, travel posters, children's drawings, charts, maps, cinema bills: ART_CELLS); signs, labels, menus, notices,
timetables, clocks, tiles and screens are information or pattern, not art, and may repeat.

Rooms: the modules do not declare rooms (only kit.Room, used by the hero's room, does: B.kit_rooms). Where a kit.Room
holds both pieces, that is the room. Otherwise two pieces are "in one room" when a visitor sees both at once: the same
storey (|dz| < 1.5 m), at most ROOM_D apart, and a clear line between their faces through the building's shell (B.m:
walls, partitions, floors). A repeat across a building (any two pieces of one cell, wherever they hang) is a softer note.

Dressing: pieces inside a B.dress set are compared with the room's permanent pieces and with their own set, never with
another set (sets such as the children's drawings of four weeks are exclusive by their phases).
"""
import math

ART = ("picture", "poster", "banner", "mosaic_panel", "wall_map")
ART_CELLS = ("painting_", "poster_", "travel_", "kids_", "paper_drawing", "chart_", "map_", "cinema_")
NOT_ART = ("chart_timetable_",)          # the bus and cable timetables are notices: the same one by each stop is right
ROOM_D = 16.0


def is_art(cell):
    return cell.startswith(ART_CELLS) and not cell.startswith(NOT_ART)


def art_items(B):
    """The pieces that hang an atlas picture (the product labels, spines and tiles some modules put on posters are not)."""
    return [it for it in getattr(B, "kit_items", []) if it["name"] in ART and it.get("cell") and is_art(it["cell"])
            and _span(it) >= MIN_W]


MIN_W = 0.2          # postcards on a spinner and other goods under 20 cm are merchandise: copies of one card are right


def _span(it):
    f = it["foot"]
    return max(math.dist(f[i], f[(i + 1) % len(f)]) for i in range(len(f)))


def _front(it, off=0.12):
    """A point just in front of the piece's face (the wall pieces face -y of their frame turned by yaw)."""
    a = math.radians(it["yaw"])
    fx, fy = math.sin(a), -math.cos(a)
    x, y, z = it["pos"]
    return (x + fx * off, y + fy * off, z)


def _tree(me):
    from mathutils.bvhtree import BVHTree
    tris = []
    for f in me.faces:
        idx = f[1]
        for j in range(1, len(idx) - 1):
            tris.append((idx[0], idx[j], idx[j + 1]))
    return BVHTree.FromPolygons([tuple(v) for v in me.verts], tris) if tris else None


def _room_of(B, it):
    import interior_kit as kit
    for k, R in enumerate(getattr(B, "kit_rooms", [])):
        if abs(it["pos"][2] - R.z - 1.5) < 1.6 and kit._inside(_front(it, 0.2)[:2], R.poly):
            return k
    return None


def _together(B, tree, a, b):
    """Seen together: one declared room, or one storey, near and with a clear line between them."""
    ra, rb = _room_of(B, a), _room_of(B, b)
    if ra is not None or rb is not None:
        return ra == rb
    pa, pb = _front(a), _front(b)
    if abs(pa[2] - pb[2]) > 1.5:
        return False
    d = math.dist(pa, pb)
    if d > ROOM_D:
        return False
    if d < 0.05 or tree is None:
        return True
    from mathutils import Vector
    o, e = Vector(pa), Vector(pb)
    hit = tree.ray_cast(o, (e - o).normalized(), d - 0.02)
    return hit[0] is None


def _where(it):
    return "%.1f,%.1f,%.1f" % tuple(it["pos"])


def audit(B):
    """Returns (lines, stats): stats = {pieces, cells, room: [(cell, a, b)], building: {cell: n}}."""
    items = art_items(B)
    tree = _tree(B.m) if items else None
    room = []
    for i in range(len(items)):
        for j in range(i + 1, len(items)):
            a, b = items[i], items[j]
            if a["cell"] != b["cell"]:
                continue
            if a.get("dress") and b.get("dress") and a["dress"] != b["dress"]:
                continue
            if _together(B, tree, a, b):
                room.append((a["cell"], a, b))
    perm = {}
    for it in items:
        perm.setdefault(it["cell"], []).append(it)
    building = {}
    for c, v in perm.items():               # the permanent pieces and the largest one set's (sets may exclude each other)
        sets = {}
        for it in v:
            if it.get("dress"):
                sets[it["dress"]] = sets.get(it["dress"], 0) + 1
        n = sum(1 for it in v if not it.get("dress")) + max(sets.values(), default=0)
        if n > 1:
            building[c] = n
    stats = {"pieces": len(items), "cells": len(perm), "room": room, "building": building}
    line = "art: %d pieces, %d cells; room repeats %d" % (len(items), len(perm), len(room))
    if room:
        line += ": " + "; ".join("%s (%s | %s)" % (c, _where(a), _where(b)) for c, a, b in room)
    line += "; building repeats %d" % len(building)
    if building:
        line += ": " + ", ".join("%s x%d" % (c, n) for c, n in sorted(building.items()))
    return [line], stats
