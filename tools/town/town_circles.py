#!/usr/bin/env python3
"""The choir of the hall «Своды» gets a place the player can see (docs/circles.md): until now the circle `choir`
(tools/town/town_pursuits.py) met inside the hall's shell, where nobody is drawn. This adds the stage's two rows of
choir chairs as a place of its own, so on Wednesday evening the singers really sit there and the hero can come up
and sing with them (ULyudCircles).

Like tools/town/town_dances.py this adds to the town generator's output and is idempotent (tools/town/town_life.py runs
it before town_pursuits.py, which names the place; after tools/city/interiors.py moved the hall's things, run it again):
    python3 tools/town/town_circles.py            add or refresh
    python3 tools/town/town_circles.py --check    exit 1 when the file is not as this script makes it

What it writes:
  Content/PeopleData/town_places.json   the place P-HALL-CHOIR (kind choir_stand): ten of the twelve chairs behind the
                                        riser (the two by the riser are the hero's own seats, choir_chair_2 and _3);
                                        in by the main door, down the hall, up the stage's steps
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import town_activities as TA  # noqa: E402

OD = TA.OD
ROOT = TA.ROOT
PLACE_ID = "P-HALL-CHOIR"
KIND = "choir_stand"
SLOT = "choir_seat"

# the hall's frame (blender/city/buildings/shell_chapel_hall.py, metres; the stage is 1.0 up): the way town_activities.py
# takes the pianist to the stage, then west along its front edge to the end of the chairs' rows
XC, ZS = -3.75, 1.0
WAY = list(TA.HALL_WAY[:-1]) + [(-2.9, 19.9, ZS), (-3.4, 22.2, ZS)]
# kit.row(kit.chair, B, xc - 3.6, yy, xc - 0.2, yy, 6): six chairs a row, two rows; they face the hall (yaw 0)
ROWS_Y = (22.9, 23.6)
CHAIR_XS = [XC - 3.6 + i * 3.4 / 5 for i in range(6)]
HERO_CHAIRS = ((0, 2), (0, 3))
SEAT_H = 0.45
# the second row is reached round the east end of the first, between the rows
BETWEEN_Y = 23.25
EAST_X = XC + 0.35


def choir(plan, things, by_id):
    f = TA.Frame("P-HALL", plan, things)
    loc = {t["id"]: t["pos"] for t in f.export["things"]}
    for (r, i) in HERO_CHAIRS:
        t = loc.get("choir_chair_%d" % i)
        if not t or abs(t[0] - CHAIR_XS[i]) > 0.05 or abs(t[1] - ROWS_Y[r]) > 0.05:
            sys.exit("town_circles: the hall's choir chairs moved (choir_chair_%d): look at shell_chapel_hall.py's rows again" % i)
    slots = []
    for r, y in enumerate(ROWS_Y):
        for i, x in enumerate(CHAIR_XS):
            if (r, i) in HERO_CHAIRS:
                continue
            s = OD([("kind", SLOT), ("pos", f.world((x, y, ZS))), ("yaw", f.wyaw(0.0)), ("height", SEAT_H)])
            if r == 0:
                s["approach"] = f.world((x, y - 0.55, ZS))
            else:
                s["approach"] = f.world((x, BETWEEN_Y, ZS))
                s["path"] = [f.world((EAST_X, 22.3, ZS)), f.world((EAST_X, BETWEEN_Y, ZS))]
            slots.append(s)
    return TA.walked(PLACE_ID, KIND, by_id["P-HALL"], [f.world(p) for p in WAY], slots)


def build():
    plan = TA.load(TA.PLAN)
    things = {t["id"]: t for t in TA.load(TA.INTERIORS)["things"]}
    pd = TA.load(TA.PLACES)
    by_id = {p["id"]: p for p in pd["places"] if p["id"] != PLACE_ID}
    new = choir(plan, things, by_id)
    if any(p["id"] == PLACE_ID for p in pd["places"]):
        pd["places"] = [new if p["id"] == PLACE_ID else p for p in pd["places"]]
    else:
        # at the very end: the other add-ons keep theirs where they stand, so any of them may run last
        pd["places"].append(new)
    return {TA.PLACES: TA.dump(pd)}, new


def main():
    out, new = build()
    stale = [p for p, t in out.items() if open(p, encoding="utf-8").read() != t]
    if "--check" in sys.argv:
        for p in stale:
            print("town_circles: %s is not up to date (python3 tools/town/town_circles.py)" % os.path.relpath(p, ROOT))
        sys.exit(1 if stale else 0)
    for p in stale:
        with open(p, "w", encoding="utf-8") as fh:
            fh.write(out[p])
    print("town_circles: %s with %d seats%s" % (PLACE_ID, len(new["slots"]), "" if stale else " (up to date)"))


if __name__ == "__main__":
    main()
