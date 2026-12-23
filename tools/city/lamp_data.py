#!/usr/bin/env python3
"""What unreal/scripts/import_city.py works out about a town building's lamps beyond the export's own fields
(docs/city_night.md "The homes' lamps by the hour", "Opal glass", "Street poles"). Plain Python: the importer calls these
at import, and this script shows or checks what it will do (no Unreal, no Blender):
    python3 tools/city/lamp_data.py            the homes' lamps and their hours, the street poles' aims
    python3 tools/city/lamp_data.py --check    exit 1 when an arc, a lamp's flat or a pole's aim is wrong

1. A home's room lamps keep their people's day (ALyudCityBuilding LampFrom / LampTo; lamp_hours, unit_hours).
A town building's lamps of kind "public" burn in its open hours (import_city.py HOURS, 8..21 when the type has none);
a home has no open hours, so its rooms went dark at 21:00 under an owl who reads until one and lit up at 8 for a lark
who has been up since six. Here a home's room lamp gets the hours its household is awake instead: from the first of
them to get up to the last to go to bed (Content/PeopleData/townsfolk.json "wake" / "bed", tools/town/town_life.py),
as one arc of the clock (the longest stretch when all of them sleep is the dark one).
Which flat a lamp lights: the export (blender/export/city/<type>.json) gives no lamp a flat, so the lamp goes to the
flat whose window is nearest on its storey (lamp 0.6 m under to 3.2 m over the window's centre), when that window is
within NEAR m, the next flat's is GAP m farther (no guess between two flats) and no public room's window is nearer.
Anything else (a hall, a shop, a stair, a flat nobody lives in) keeps the building's hours. The open wall flats
(city_plan "wall_dwellings" with a variant, one home a unit) take their household's arc as the unit's hours.

2. A street pole's aim (LampAims; pole_aim): the export's "aim" (blender/city/buildings/_surrounds.py, from round 10),
else for a pole of the older exports (kind "lobby", 1100 lm, radius 10: the surrounds' and ribbon_corner_block's posts)
out of the door it stands by (its head 1.35 m out and 4.3 m over the door's sill, _surrounds' layout), else out of the
building's front (-y), 54 degrees down. The game gives it a spot light, not a point light: no light behind the wall.

3. The opal glass's slots (OpalSlots / OpalKinds; opal_kind): CT_OpalOpen follows the open-hours lamps (kind 0, and a
home's lamps by their own hours), CT_OpalClosed the shut room's night lamp (kind 2), CT_Opal (the stair and hall
fixtures, the shades and lanterns of the kits, and every fixture of an export made before round 10) any lamp of the
building but the street poles.
"""
import collections
import json
import math
import os
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
TOWNSFOLK = os.path.join(REPO, "unreal", "Lyudmilovsk", "Content", "PeopleData", "townsfolk.json")
PLAN = os.path.join(REPO, "unreal", "Lyudmilovsk", "Content", "City", "city_plan.json")
EXPORT = os.path.join(REPO, "blender", "export", "city")

NEAR = 4.0          # m: a room lamp is at most this far (across) from its flat's nearest window
GAP = 0.5           # m: and the next flat's window at least this much farther
STOREY = (-0.6, 3.2)   # m: the lamp's height over the window's centre on the same storey
STEP = 100          # bins an hour (0.01 h)


def residents(path=TOWNSFOLK):
    """{"<plot>/<flat>" or "<wall dwelling>": [person, ...]} from townsfolk.json."""
    with open(path) as f:
        people = json.load(f)["people"]
    out = collections.defaultdict(list)
    for p in people:
        if p.get("home"):
            out[p["home"]].append(p)
    return out


def awake_arc(people):
    """The hours a household is awake as one arc (from, to): to may pass 24 (1.03 = 25.03); (0, 24) when someone is
    always up; None with nobody (or nobody with both hours). The arc leaves out the longest stretch when all sleep."""
    n = 24 * STEP
    up = [False] * n
    any_one = False
    for p in people:
        w, b = p.get("wake"), p.get("bed")
        if w is None or b is None:
            continue
        a, z = int(round(float(w) * STEP)) % n, int(round(float(b) * STEP)) % n
        if a == z:
            continue
        any_one = True
        k = a
        while k != z:
            up[k] = True
            k = (k + 1) % n
    if not any_one:
        return None
    if all(up):
        return (0.0, 24.0)
    # the longest run of sleep, round the clock: the arc starts where it ends and ends where it starts
    best_len, best_start = 0, 0
    start = next(i for i in range(n) if up[i])          # walk from a waking bin, so no run is cut at the seam
    run, run_start = 0, None
    for j in range(1, n + 1):
        i = (start + j) % n
        if not up[i]:
            if run == 0:
                run_start = i
            run += 1
            if run > best_len:
                best_len, best_start = run, run_start
        else:
            run = 0
    frm = ((best_start + best_len) % n) / STEP
    to = best_start / STEP
    if to <= frm:
        to += 24.0
    return (round(frm, 2), round(to, 2))


def lamp_flats(data):
    """Per lamp of the export json: the flat ("3-02") whose room it lights, or None (see the module's doc)."""
    flat_wins = [w for w in data.get("windows", []) if w.get("flat")]
    pub_wins = [w for w in data.get("windows", []) if w.get("kind") == "public"]
    out = []
    for l in data.get("lamps", []):
        if l.get("kind") != "public":
            out.append(None)
            continue
        x, y, z = l["pos"]
        best = {}
        best3 = {}
        for w in flat_wins:
            cx, cy, cz = w["centre"]
            if not (STOREY[0] < z - cz < STOREY[1]):
                continue
            d = math.hypot(cx - x, cy - y)
            f = w["flat"]
            if f not in best or d < best[f]:
                best[f] = d
                best3[f] = math.dist(w["centre"], l["pos"])
        ranked = sorted(best.items(), key=lambda kv: kv[1])
        if not ranked or ranked[0][1] > NEAR or (len(ranked) > 1 and ranked[1][1] - ranked[0][1] < GAP):
            out.append(None)
            continue
        f = ranked[0][0]
        if any(math.dist(w["centre"], l["pos"]) < best3[f] for w in pub_wins):
            out.append(None)                              # a public room's window is nearer: the lamp is the room's
            continue
        out.append(f)
    return out


# Workrooms: a flat nobody sleeps in that somebody works in, with the hours they work there (from, to; to may pass 24).
# Its room lamps keep those hours, as a home's keep its household's. P-T1H3/0-01 is Valentina Tadesse's studio
# (twin_cylinder_house.py, under the Tadesses' living drum 1-02 up the curved stair): she paints there in the evening, from
# when the hexagons go dark till she climbs up to bed (she is up 8.36..23.5, townsfolk.json): lit 17:00..23:00, dark at night.
WORKROOMS = {
    "P-T1H3/0-01": ("t_tadesse_valentina", (17.0, 23.0)),
}


def lamp_hours(plot_id, data, res):
    """Per lamp: its own hours (from, to) when it lights a flat somebody lives in (or works in: WORKROOMS), else None
    (the building's hours)."""
    out = []
    for f in lamp_flats(data):
        fid = "%s/%s" % (plot_id, f) if f else None
        people = res.get(fid) if f else None
        if people:
            out.append(awake_arc(people))
        elif fid in WORKROOMS:
            out.append(WORKROOMS[fid][1])
        else:
            out.append(None)
    return out


def unit_hours(unit_id, res):
    """An open wall flat's (one household's) hours, or None with nobody living there."""
    people = res.get(unit_id)
    return awake_arc(people) if people else None


POLE = {"kind": "lobby", "lumens": 1100, "radius": 10}     # the street posts' lamp before exports carried "aim"
POLE_DOWN = 1.38                                           # the aim's fall a metre out: ~54 degrees under the horizon
# (with LampSpotInner 65 / LampSpotOuter 70 the cone's back edge meets the wall 2.3 m up, over the door's head, so the door
# under the pole is lit as by the old point light while the rooms above and behind stay dark; round 10 had 0.75 / 55: the
# door fell in the cone's dark rim)
OPAL_KINDS = (("CT_OpalOpen", 0), ("CT_OpalClosed", 2), ("CT_Opal", 3))   # longest names first


def pole_aim(lamp, entrances):
    """The way a street pole's head shines, in the building's frame (Blender axes: x, y, z), or None for a room lamp."""
    if lamp.get("aim"):
        return tuple(float(v) for v in lamp["aim"])
    if any(lamp.get(k) != v for k, v in POLE.items()):
        return None
    x, y, z = lamp["pos"]
    best = None
    for e in entrances:
        a = math.radians((round(e.get("yaw", 0.0) / 90.0) * 90) % 360)
        o = (round(math.sin(a)), -round(math.cos(a)))      # out of the wall (_surrounds._Frame)
        r = (round(math.cos(a)), round(math.sin(a)))
        dx, dy, dz = x - e["pos"][0], y - e["pos"][1], z - e["pos"][2]
        out, side = dx * o[0] + dy * o[1], dx * r[0] + dy * r[1]
        if abs(out - 1.35) < 0.1 and abs(dz - 4.3) < 0.1 and abs(side) < 12.0:
            if best is None or abs(side) < best[0]:
                best = (abs(side), o)
    o = best[1] if best else (0, -1)
    return (float(o[0]), float(o[1]), -POLE_DOWN)


def opal_kind(slot_name):
    """The lamp kind an opal material slot follows (ALyudCityBuilding::OpalKinds), or None for any other slot."""
    # (CT_OpalOut, the street-door bowls and harbour lanterns on M_City_NightGlow, glows by the night itself, not by a
    # building's lamps: a MID of it would drop that material's day dimming and go dark with the rooms)
    if slot_name.startswith("CT_OpalOut"):
        return None
    for name, kind in OPAL_KINDS:
        if slot_name.startswith(name):
            return kind
    return None


def _plot_types():
    """(plot id, export type, export json path) of each plot with a building, as import_city.place() picks them."""
    with open(PLAN) as f:
        plan = json.load(f)
    for p in plan["plots"]:
        t = p.get("building")
        if not t:
            continue
        tv = "%s__%s" % (t, p["id"].lower().replace("-", "_"))
        if os.path.exists(os.path.join(EXPORT, tv + ".json")):
            t = tv
        path = os.path.join(EXPORT, t + ".json")
        if os.path.exists(path):
            yield p["id"], t, path
    for u in plan.get("wall_dwellings", []):
        if u.get("variant"):
            yield u["id"], "wall_flat__" + u["variant"], None


def main(argv):
    check = "--check" in argv
    res = residents()
    staffed = _staffed_types()
    bad = []
    # the arcs themselves
    for people, want in (([{"wake": 9.76, "bed": 1.03}], (9.76, 25.03)), ([{"wake": 6.0, "bed": 22.0}], (6.0, 22.0)),
                         ([{"wake": 8.01, "bed": 23.89}, {"wake": 23.38, "bed": 14.88}], (0.0, 24.0)),
                         ([{"wake": 5.0, "bed": 9.0}, {"wake": 18.0, "bed": 23.0}], (18.0, 33.0)),
                         ([{"wake": 22.0, "bed": 6.0}], (22.0, 30.0)), ([], None)):
        got = awake_arc(people)
        if got != want:
            bad.append("awake_arc(%s) = %s, not %s" % (people, got, want))
    n_lamps = n_homes = 0
    for pid, t, path in _plot_types():
        if path is None:
            arc = unit_hours(pid, res)
            if arc:
                print("%-14s %-28s the unit %05.2f..%05.2f" % (pid, t, arc[0], arc[1]))
            continue
        if t.split("__")[0] in staffed:
            continue
        with open(path) as f:
            data = json.load(f)
        hours = lamp_hours(pid, data, res)
        flats = lamp_flats(data)
        mine = [(i, flats[i], h) for i, h in enumerate(hours) if h]
        if not mine:
            continue
        n_homes += 1
        n_lamps += len(mine)
        by = collections.defaultdict(list)
        for i, f, h in mine:
            by[(f, h)].append(i)
        print("%-14s %-28s %s" % (pid, t, "; ".join("%s %05.2f..%05.2f lamps %s" % (f, h[0], h[1], ",".join(map(str, ls)))
                                                     for (f, h), ls in sorted(by.items()))))
        for i, f, h in mine:
            for p in res["%s/%s" % (pid, f)]:
                for at in (p["wake"] + 0.02, (p["bed"] - 0.02) % 24):
                    hh = at % 24
                    on = (h[1] - h[0] >= 24) or (h[0] <= hh < h[1]) or (h[0] <= hh + 24 < h[1])
                    if not on:
                        bad.append("%s lamp %d (%s): %s is up at %.2f but the lamp is off" % (pid, i, f, p["key"], hh))
    print("%d lamps in %d homes keep their people's hours" % (n_lamps, n_homes))
    n_poles = 0
    for f in sorted(os.listdir(EXPORT)):
        if not f.endswith(".json"):
            continue
        with open(os.path.join(EXPORT, f)) as fh:
            data = json.load(fh)
        aims = [pole_aim(l, data.get("entrances", [])) for l in data.get("lamps", [])]
        got = [(i, a) for i, a in enumerate(aims) if a]
        n_poles += len(got)
        if got:
            print("%-34s poles %s" % (f[:-5], ", ".join("%d (%+.0f %+.0f)" % (i, a[0], a[1]) for i, a in got)))
        for i, a in got:
            if abs(math.hypot(a[0], a[1]) - 1.0) > 1e-6 or a[2] >= 0:
                bad.append("%s lamp %d: aim %s is not out and down" % (f, i, a))
    print("%d street poles aimed" % n_poles)
    for name, want in (("CT_Opal", 3), ("CT_Opal.001", 3), ("CT_OpalOpen", 0), ("CT_OpalClosed.002", 2), ("CT_Neon", None)):
        if opal_kind(name) != want:
            bad.append("opal_kind(%s) = %s, not %s" % (name, opal_kind(name), want))
    # a workroom is nobody's home, its worker lives (and is up through its hours), and it has lamps of its own
    by_key = {p["key"]: (h, p) for h, ps in res.items() for p in ps}
    for fid, (who, (a, z)) in WORKROOMS.items():
        if res.get(fid):
            bad.append("workroom %s is %s's home too" % (fid, ",".join(p["key"] for p in res[fid])))
        if who not in by_key:
            bad.append("workroom %s: no such person %s" % (fid, who))
            continue
        p = by_key[who][1]
        arc = awake_arc([p])
        for at in (a + 0.01, z - 0.01):
            hh = at % 24
            if not (arc[0] <= hh < arc[1] or arc[0] <= hh + 24 < arc[1]):
                bad.append("workroom %s: %s is asleep at %.2f, in its hours" % (fid, who, hh))
        plot, flat = fid.split("/")
        paths = [path for pid, _t, path in _plot_types() if pid == plot and path]
        if paths:
            with open(paths[0]) as fh:
                if flat not in lamp_flats(json.load(fh)):
                    bad.append("workroom %s has no lamps of its own" % fid)
    colette = [p for p in res.get("P-SERPENTINE/1-17", []) if p["key"] == "t_bauer_colette"]
    if colette:
        with open(os.path.join(EXPORT, "serpentine_slab.json")) as f:
            hs = [h for h in lamp_hours("P-SERPENTINE", json.load(f), res) if h]
        if not any(h[1] >= 25.0 for h in hs):
            bad.append("Colette Bauer's lamps (P-SERPENTINE/1-17) do not burn past midnight: %s" % hs)
    for b in bad:
        print("FAIL " + b)
    if check and bad:
        return 1
    return 0


def _staffed_types():
    """The building types with open hours of their own (import_city.HOURS: staff come and go): their lamps keep them."""
    src = open(os.path.join(REPO, "unreal", "scripts", "import_city.py")).read()
    i = src.index("\nHOURS = {")
    j = src.index("}", i)
    import ast
    return set(ast.literal_eval(src[i + len("\nHOURS = "):j + 1]))


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
