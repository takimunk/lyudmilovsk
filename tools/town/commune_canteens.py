#!/usr/bin/env python3
"""The commune houses' canteens (P-T2H2, P-T3H3; docs/kitchen.md): a cook on shift behind each counter.

The canteen counters sell without staff (the act buy_canteen@open: a residential plot has no staff hints in the city plan),
but the game offers a counter's talk only while somebody is on shift at its plot (FModel::TalkReady,
UPeopleLifeSubsystem::StaffOnShift), so the cook's topics (canteen.stove, canteen.taste, canteen.recipe_draniki,
canteen.recipes) and the quests own_supper and kitchen_recipes they start were out of reach. This gives each canteen a
workplace of the plot's id (made as a shell: the cook goes in by the canteen's own street door, the "hall" entrance of
the building's export; tools/town/town_rooms.py then makes it a walked room with the cook behind the counter, and this
script leaves such a room as it is) and two cooks from the town, an early and a late shift over the counter's hours
(Mon-Sat 8-19, the counter's in interiors.json).

Like tools/town/town_dances.py this adds to the generated town and is idempotent (town_life.py runs it at the end):
    python3 tools/town/commune_canteens.py            add or refresh
    python3 tools/town/commune_canteens.py --check    exit 1 when the files are not as this script makes them

Reads Content/City/interiors.json (the counters), Content/City/city_plan.json and blender/export/city/<type>__<plot>.json
(the canteen's door), Content/Garden/garden.json (the bed keepers are left to their beds). Writes:
  Content/PeopleData/town_places.json            PLACE_IDS (where they stand, a new one at the end)
  Content/PeopleData/activities.json             ACTIVITIES_ROWS (where they stand, a new one before the sailing school's)
  Content/PeopleData/townsfolk.json              the cooks: occupation cook, the duty, wake and bed fitted to it
  Content/Localization/town/strings_<lang>.json  the cooks' job (npc.<key>.role)
The cooks are townsfolk without work (homemaker or unemployed, 25-60, not the postman, not a bed keeper), the nearest to
the counter whose day suits the shift; once chosen they stay (found by their duty) while the town is the same.
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import town_activities as TA     # noqa: E402  (paths, load/dump)
import town_life as TL           # noqa: E402  (ROLES, role_key, fit_day)
sys.path.insert(0, os.path.join(HERE, "..", "sailing"))
import sailing_people as SAIL    # noqa: E402  (its activity rows stay the last)

ACT = "work_canteen"
ACTIVITIES_ROWS = [
    '{"id": "%s", "places": ["canteen"], "slots": ["staff"], "pose": "stand", "minutes": [60, 60], '
    '"meets": {"social": 0.35, "hunger": 0.2}, "free": 0, "staff": 1}' % ACT,
]
ACT_IDS = [ACT]
ROLE = "cook"
CANTEENS = ["P-T2H2", "P-T3H3"]
PLACE_IDS = list(CANTEENS)
COUNTER = "canteen_counter"         # the thing in interiors.json, <plot>/canteen_counter
DOOR = "hall"                       # the building's entrance into the canteen
DAYS = [0, 1, 2, 3, 4, 5]           # Mon-Sat
SHIFTS = [([8.0, 13.5], ("lark", "usual")), ([13.5, 19.0], ("usual", "owl"))]
JOBLESS = ("homemaker", "unemployed")
STATION_LIFE = os.path.join(TA.CONTENT, "Transport", "station_life.json")


def frame(plot, plan, things):
    """(origin, sin, cos) of the plot's building: local (x along the front, y into the plot) -> Unreal metres, found from
    the counter both the export and interiors.json have (town_activities.Frame's sums, for an export of the plot's own)."""
    p = next(q for q in plan["plots"] if q["id"] == plot)
    export = TA.load(TA.EXPORT % ("%s__%s" % (p["building"], plot.lower().replace("-", "_"))))
    a = math.radians(p["yaw"])
    s, c = math.sin(a), math.cos(a)
    loc = next(t["pos"] for t in export["things"] if t["id"] == COUNTER)
    w = things["%s/%s" % (plot, COUNTER)]["ue"]
    o = (w[0] / 100.0 - (loc[0] * s - loc[1] * c), w[1] / 100.0 - (-loc[0] * c - loc[1] * s), w[2] / 100.0 - loc[2])
    door = next(e for e in export["entrances"] if e["id"] == DOOR)
    return o, s, c, door, p["yaw"]


def place(plot, plan, things):
    o, s, c, door, yaw = frame(plot, plan, things)
    x, y = door["pos"][0], door["pos"][1] - 1.6      # the step in front of the door, on the street
    at = TA.r2([o[0] + x * s - y * c, o[1] - x * c - y * s, o[2] + door["pos"][2]])
    return TA.OD([("id", plot), ("kind", "canteen"), ("door", at), ("yaw", yaw), ("island", 0),
                  ("slots", [TA.OD([("kind", "staff"), ("tag", ROLE), ("capacity", 2)])]), ("roles", [ROLE]),
                  ("building", plot), ("shell", 1)])


def rides(path):
    """{key: the hours of the day the cable car's riders set out (Content/Transport/station_life.json)}."""
    if not os.path.exists(path):
        return {}
    return {r["key"]: [t["at"] for t in r.get("trips", [])] for r in TA.load(path).get("riders", [])}


def pick_cooks(people, places, things, garden):
    """{(plot, shift index): person}: those already at it, else the nearest fitting one (not one who rides the cable car
    within an hour of the shift: tools/station_life.py's trips are fixed hours)."""
    by_id = {p["id"]: p for p in places}
    keepers = {b.get("keeper") for b in garden["beds"]}
    trips = rides(STATION_LIFE)
    out, taken = {}, set()
    for p in people:
        for d in p.get("duties", []):
            if d.get("activity") == ACT:
                k = next((i for i, (h, _) in enumerate(SHIFTS) if d["hours"] == h), None)
                if d.get("place") in CANTEENS and k is not None and (d["place"], k) not in out:
                    out[(d["place"], k)] = p
                    taken.add(p["key"])
    for plot in CANTEENS:
        w = things["%s/%s" % (plot, COUNTER)]["ue"]
        for k, (hours, ctypes) in enumerate(SHIFTS):
            if (plot, k) in out:
                continue
            fit = []
            for p in people:
                home = by_id.get(p.get("home")) or {}
                at = home.get("door") or home.get("pos")
                if (p.get("occupation") in JOBLESS and not p.get("duties") and 25 <= p["age"] <= 60 and at
                        and p["chronotype"] in ctypes and p["key"] not in keepers and p["key"] not in taken
                        and not any(hours[0] - 1.0 <= h <= hours[1] + 1.0 for h in trips.get(p["key"], []))):
                    fit.append((round(math.hypot(at[0] - w[0] / 100.0, at[1] - w[1] / 100.0), 1), p["key"], p))
            if not fit:
                sys.exit("commune_canteens: nobody without work to cook at %s (shift %d)" % (plot, k))
            p = min(fit, key=lambda f: f[:2])[2]
            out[(plot, k)] = p
            taken.add(p["key"])
    return out


def build():
    out = {}
    plan = TA.load(TA.PLAN)
    things = {t["id"]: t for t in TA.load(TA.INTERIORS)["things"] if t["plot"] in CANTEENS}
    pd = TA.load(TA.PLACES)
    new = [place(plot, plan, things) for plot in CANTEENS]
    fresh = {p["id"]: p for p in new}
    had = [p["id"] for p in pd["places"]]
    # (a canteen tools/town/town_rooms.py has made a walked room of since stays one: it is ours while its door, roles and
    # kind are what we would give it; town_rooms.py rebuilds its slots from those)
    same = lambda a, b: all(a.get(k) == b.get(k) for k in ("kind", "door", "yaw", "island", "roles", "building"))   # noqa: E731
    pd["places"] = [p if p["id"] in fresh and not p.get("shell") and same(p, fresh[p["id"]]) else fresh.get(p["id"], p)
                    for p in pd["places"]] + [p for p in new if p["id"] not in had]
    out[TA.PLACES] = TA.dump(pd)

    fd = TA.load(TA.FOLK)
    cooks = pick_cooks(fd["people"], pd["places"], things, TA.load(TA.GARDEN))
    chosen = {p["key"] for p in cooks.values()}
    for p in fd["people"]:
        if p["key"] not in chosen and any(d.get("activity") == ACT for d in p.get("duties", [])):
            p["duties"] = [d for d in p["duties"] if d.get("activity") != ACT]
    for (plot, k), p in sorted(cooks.items(), key=lambda c: c[0]):
        p["occupation"] = ROLE
        p["duties"] = [d for d in p.get("duties", []) if d.get("activity") != ACT] + [
            TA.OD([("activity", ACT), ("place", plot), ("role", ROLE), ("hours", list(SHIFTS[k][0])), ("days", list(DAYS))])]
        TL.fit_day(p)
    out[TA.FOLK] = TA.dump(fd)
    for i, lang in enumerate(("ru", "en", "ja")):
        sd = TA.load(TA.STRINGS % lang)
        for p in cooks.values():
            sd["npc.%s.role" % p["key"]] = TL.ROLES[TL.role_key(ROLE, bool(p.get("female")))][i]
        out[TA.STRINGS % lang] = TA.dump(sd)

    # activities.json, one activity a line: each row stays where it stands, a new one after the last row
    lines = open(TA.ACTIVITIES, encoding="utf-8").read().split("\n")
    have = {a: next((i for i, l in enumerate(lines) if '"id": "%s"' % a in l), -1) for a in ACT_IDS}
    if all(i >= 0 for i in have.values()):
        for a, r in zip(ACT_IDS, ACTIVITIES_ROWS):
            comma = "," if lines[have[a]].rstrip().endswith(",") else ""
            lines[have[a]] = "    " + r + comma
    else:
        # before the sailing school's rows, which tools/sailing/sailing_people.py keeps at the very end
        lines = [l for l in lines if not any('"id": "%s"' % x in l for x in ACT_IDS)]
        rows = ["    " + r + "," for r in ACTIVITIES_ROWS]
        at = next((i for i, l in enumerate(lines) if any('"id": "%s"' % x in l for x in SAIL.ACT_IDS)), None)
        if at is None:
            end = max(i for i, l in enumerate(lines) if l.strip() == "]")
            at = max(i for i in range(end) if lines[i].strip()) + 1
            if not lines[at - 1].rstrip().endswith(","):
                lines[at - 1] = lines[at - 1].rstrip() + ","
            rows[-1] = rows[-1][:-1]
        lines[at:at] = rows
    out[TA.ACTIVITIES] = "\n".join(lines)
    json.loads(out[TA.ACTIVITIES])
    return out, cooks


def main():
    out, cooks = build()
    stale = [p for p, t in out.items() if open(p, encoding="utf-8").read() != t]
    if "--check" in sys.argv:
        for p in stale:
            print("commune_canteens: %s is not up to date (python3 tools/town/commune_canteens.py)" % os.path.relpath(p, TA.ROOT))
        sys.exit(1 if stale else 0)
    for p in stale:
        with open(p, "w", encoding="utf-8") as f:
            f.write(out[p])
        print("wrote", os.path.relpath(p, TA.ROOT))
    print("commune canteens: %s" % ", ".join("%s %s-%s %s" % (plot, *SHIFTS[k][0], p["key"]) for (plot, k), p in sorted(cooks.items(), key=lambda c: c[0])))


if __name__ == "__main__":
    main()
