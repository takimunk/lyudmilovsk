#!/usr/bin/env python3
"""The open wall flats (docs/wall_flats.md): the ten wall dwellings with a built home are walked places, not shells.

A wall dwelling of the town is a shell: whoever is at home is behind the door and is not drawn. Ten dwellings of the plan
have a "variant" (tools/city_plan.py WALL_FLATS): the hero walks into them (blender/city/buildings/wall_flat.py), so the
people who live there must be seen at home: in the bed, on the sofa, at the kitchen table, at the desk. This rewrites these
ten places of town_places.json in place: no "shell", a way in ("path": inside the door, past the hall's stub of wall) and
every slot at a spot of the home's export (pos, yaw, height, approach, its own way on: up the stair for the upper floor).
The number, order and kinds of the slots stay (the simulation's slot indices do not move); the double bed's slot for two
becomes two beds for one each (two sleepers each on their own half), and a seat the home does not have stands in for the
nearest of its kind that nobody else has (the sofa's other end for an armchair, the sofa for a third at the kitchen table:
FALLBACK), and only when the home has no spot left over the first of its kind.

Like the other post-steps this is idempotent (town_life.py --addons runs it):
    python3 tools/town/wall_flats.py            rewrite the ten places
    python3 tools/town/wall_flats.py --check    exit 1 when town_places.json is not as this script makes it

Reads Content/City/city_plan.json (wall_dwellings with a variant: front_ue, yaw) and blender/export/city/
wall_flat__<variant>.json (spots, the street entrance). Writes Content/PeopleData/town_places.json (those ten places only).
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
CONTENT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content")
PLAN = os.path.join(CONTENT, "City", "city_plan.json")
PLACES = os.path.join(CONTENT, "PeopleData", "town_places.json")
EXPORT = os.path.join(ROOT, "blender", "export", "city", "wall_flat__%s.json")

# the stair's way for a slot of the upper floor (spot ids of the export), then the slot's own "<spot>__via<n>"
STAIR = ("way_stair_foot", "way_stair_top", "way_up")
UPPER_Z = 2.0            # a spot above this (metres over the home's origin) is on the upper floor
HEIGHTS = {"bed": 0.5, "sofa": 0.42, "armchair": 0.42, "desk_seat": 0.45, "kitchen_seat": 0.45}
# a slot kind -> the spots that serve it, in order; past the end: FALLBACK's spots, then the kind's first spot again
SPOTS = {"bed": ("bed_1", "bed_2"), "sofa": ("sofa",), "armchair": ("armchair",), "desk_seat": ("desk",),
         "kitchen_seat": ("kitchen_1", "kitchen_2", "kitchen_3")}
FALLBACK = {"bed": ("sofa_2", "sofa"), "armchair": ("sofa_2", "sofa", "desk"), "desk_seat": ("armchair", "sofa_2"),
            "kitchen_seat": ("kitchen_3", "sofa_2", "armchair", "sofa")}


def load(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def local_to_world(front, yaw, local):
    """town_life.local_to_world: a building's local point (x along the front, y into it, z up) -> Unreal metres."""
    a = math.radians(yaw)
    x, y, z = local
    return [round(front[0] + x * math.sin(a) - y * math.cos(a), 2), round(front[1] - x * math.cos(a) - y * math.sin(a), 2),
            round(front[2] + z, 2)]


def walked(place, d, room):
    """The place of the dwelling d as a walked home built from the export `room`."""
    front = [d["front_ue"][0] / 100.0, d["front_ue"][1] / 100.0, d["front_ue"][2] / 100.0]
    yaw = d["yaw"]
    spots = {s["id"]: s for s in room["spots"]}

    def world(sid):
        return local_to_world(front, yaw, spots[sid]["pos"])

    ent = next(e for e in room["entrances"] if e.get("kind") == "street")
    inside = local_to_world(front, yaw, [ent["pos"][0], ent["pos"][1] + 1.0, spots["way_in"]["pos"][2]])
    out = {k: v for k, v in place.items() if k != "shell"}
    out["path"] = [inside, world("way_in")]
    # each slot its own spot of its kind first; then whoever is left over the home's spots nobody has (FALLBACK, in order);
    # only when the home has no spot left does a slot share one (the first of its kind): two on one spot sat in one body
    # (check_slot_spacing.py)
    taken = {}
    pick = [None] * len(place["slots"])
    for i, sl in enumerate(place["slots"]):
        own = [s for s in SPOTS[sl["kind"]] if s in spots]
        n = taken.get(sl["kind"], 0)
        taken[sl["kind"]] = n + 1
        if n < len(own):
            pick[i] = own[n]
    for i, sl in enumerate(place["slots"]):
        if pick[i] is None:
            free = [s for s in FALLBACK.get(sl["kind"], ()) if s in spots and s not in pick]
            pick[i] = free[0] if free else next(s for s in SPOTS[sl["kind"]] + FALLBACK.get(sl["kind"], ()) if s in spots)
    slots = []
    for sl, sid in zip(place["slots"], pick):
        kind = sl["kind"]
        sp = spots[sid]
        way = [world(v) for v in STAIR] if sp["pos"][2] > UPPER_Z else []
        k = 1
        while "%s__via%d" % (sid, k) in spots:
            way.append(world("%s__via%d" % (sid, k)))
            k += 1
        ns = {"kind": kind}
        if sl.get("tag"):
            ns["tag"] = sl["tag"]
        ns.update({"pos": world(sid), "yaw": round((yaw - sp.get("yaw", 0.0)) % 360, 1), "height": HEIGHTS[kind],
                   "approach": way[-1], "path": way[:-1]})
        slots.append(ns)
    out["slots"] = slots
    return out


def build(pd):
    plan = load(PLAN)
    by_id = {p["id"]: i for i, p in enumerate(pd["places"])}
    n = 0
    for d in plan.get("wall_dwellings", []):
        if not d.get("variant") or not d.get("front_ue"):
            continue
        path = EXPORT % d["variant"]
        if not os.path.exists(path) or d["id"] not in by_id:
            sys.exit("wall_flats: %s: no export %s or no place in town_places.json" % (d["id"], os.path.basename(path)))
        i = by_id[d["id"]]
        pd["places"][i] = walked(pd["places"][i], d, load(path))
        n += 1
    return n


def main():
    pd = load(PLACES)
    n = build(pd)
    text = json.dumps(pd, ensure_ascii=False, indent=1) + "\n"
    with open(PLACES, encoding="utf-8") as f:
        same = f.read() == text
    if "--check" in sys.argv:
        if not same:
            sys.exit("wall_flats: town_places.json is not as this script makes it (run tools/town/wall_flats.py)")
        print("wall_flats: %d open flats, ok" % n)
        return
    if not same:
        with open(PLACES, "w", encoding="utf-8") as f:
            f.write(text)
    print("wall_flats: %d open flats %s" % (n, "same" if same else "written"))


if __name__ == "__main__":
    main()
