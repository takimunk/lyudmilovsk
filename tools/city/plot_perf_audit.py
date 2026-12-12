#!/usr/bin/env python3
"""Perf audit per plot (docs/city_backlog.md P5): what every place of the town costs, from the building exports.

For every place the game builds (tools/city/interiors.py places(): the plan's plots, the promenade units, the street
machines, the extra places, the content's places) and its export (blender/export/city/<type>[__<plot>].json):

  tris        shell / detail / windows as exported, the dressing sets' worst case (the most triangles of sets that can
              show at once: every month, weekday, hour breakpoint, weather of tools/citydress/year_scan.py, holiday or
              not, open or shut, and the best day of every phase cycle; chance and visit sets counted as shown), and the
              heaviest single set
  lamps       B.lamp count, duplicates (two lamps within 10 cm), and the lamps lit at once in the engine's reach of the
              worst point a hero stands at: ALyudCityBuilding's lamp pool lights the lit lamps nearest the camera within
              LampReach = 4500 cm (unreal/.../Private/World/LyudCityBuilding.cpp, `constexpr float LampReach = 4500.f`),
              at most lyud.City.LampBudget = 24 of them (the same file, CVarCityLampBudget). Lit at once: public lamps in
              open hours, lobby and stair ones dusk to dawn, "closed" ones out of hours (docs/city_buildings.md), so the
              worst is max(public + lobby + stair, closed + lobby + stair) over every building in reach. A hero stands at
              the place's things (Content/City/interiors.json "ue"), spots and entrances.
  things      things on the plot in the game (interiors.json), stacked things (same kind within 5 cm), spots, the room tone

Budgets (how each was chosen):
  hard (exit 1 with --check):
    - tris of a place > 200 k: twice the heaviest place built today (the motor ship, ~105 k), so only a real blow-up
      (a subdivided mesh, a dense array left at full count) trips it; nothing in docs/benchmark.md fixes a number
      (Metal reports no triangle counts in this engine build, docs/benchmark.md), so the guard is relative to the town;
    - one dressing set > 5 k tris: docs/city_dress.md asks "a few hundred triangles" a set (each is its own mesh);
      5 k is ten times that, a set gone wrong. Not for a day / night swap (a set whose only condition is open=True or
      open=False, docs/city_night.md): that is the room's furniture moved into a set so the chairs can go up at night,
      shown instead of its twin, never on top of it (soft flag only);
    - more lamps lit at once within 15 m of a standing point on the same floor (|dz| < 4 m) than the pool has lights
      (24): the hero's own room would have lamps that never get a light (lamps on other floors also compete for the
      pool, nearest first in 3D, but behind a ceiling a dark one is not seen: they count in the soft reach column);
    - duplicate lamps (two within 10 cm): one wasted pool light and a doubled glow.
  soft (flagged in the table, not failing):
    - tris, things: above the Tukey fence (Q3 + 1.5 IQR) of the places of the same family (plots / promenade units);
    - a variant whose detail is more than 1.6x its siblings' median (same building type, other plots);
    - a dressing set > 1500 tris (5x "a few hundred"); worst-case dressing > 10 k tris;
    - lamps lit in reach (45 m) > 24: the farthest lamps go dark in turn as the hero walks (expected in the dense
      blocks, but worth knowing where);
    - things stacked at one point (same kind within 5 cm).

    python3 tools/city/plot_perf_audit.py            # writes docs/audits/plot_perf.md and prints the flags
    python3 tools/city/plot_perf_audit.py --check    # the same, exit 1 when a place is over a hard budget
    python3 tools/city/plot_perf_audit.py --stdout   # print the table instead of writing it
"""
import collections
import glob
import itertools
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import interiors as I  # noqa: E402

ROOT = I.ROOT
sys.path.insert(0, os.path.join(ROOT, "blender", "city"))
sys.path.insert(0, os.path.join(ROOT, "tools", "citydress"))
import citykit  # noqa: E402
import year_scan  # noqa: E402  (the weathers and the open hours the year scan uses)

OUT = os.path.join(ROOT, "docs", "audits", "plot_perf.md")
INTERIORS = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "City", "interiors.json")

LAMP_REACH_M = 45.0       # LyudCityBuilding.cpp: constexpr float LampReach = 4500.f (cm)
LAMP_BUDGET = 24          # LyudCityBuilding.cpp: CVarCityLampBudget default (lyud.City.LampBudget)
ROOM_M = 15.0             # "the hero's own room": the hard lamp check's radius (horizontal) ..
ROOM_DZ_M = 2.0           # .. on the hero's own floor (a lamp hangs up to ~2 m over the hero's feet + this)
HARD_TRIS = 200000
HARD_SET = 5000
SOFT_SET = 1500
SOFT_DRESS = 10000
SIBLING_RATIO = 1.6
DUP_LAMP_M = 0.10
STACK_M = 0.05


# ------------------------------------------------------------------------------------------------------- dressing

def dress_worst(data, plot):
    """(worst tris of sets shown together, the set ids of that worst case, heaviest single set (id, tris))."""
    sets = data.get("dress") or []
    if not sets:
        return 0, [], ("", 0)
    btype = (data.get("type") or "").split("__")[0]
    oh = year_scan.HOURS.get(btype, (8, 21))
    # chance and visits are treated as shown (the worst case); everything else as the game decides it
    whens = []
    for d in sets:
        w = {k: v for k, v in d["when"].items() if k not in ("chance", "visit", "at", "keep", "who")}
        whens.append(w)
    hours = {0.25, 12.0, 23.75}
    for w in whens:
        if "hours" in w:
            a, b = w["hours"]
            hours.update({a + 0.01, (a + b) / 2.0 if b > a else a + 0.5, b - 0.01 if b > a else b + 0.01})
    for h in oh:
        hours.update({h - 0.01, h + 0.01})
    hours = sorted(x % 24.0 for x in hours)
    phased = [i for i, w in enumerate(whens) if "phase" in w]
    period = 1
    for i in phased:
        period = period * whens[i]["phase"][0] // math.gcd(period, whens[i]["phase"][0])
    period = min(period, 2520)
    best, best_ids = 0, []
    cache = {}
    fest_opts = [(set(), False), ({"new_year"}, True)]
    for month in range(1, 13):
        for wd in range(7):
            for hour in hours:
                for wx in year_scan.WEATHERS:
                    for fests, today in fest_opts:
                        now = {"since": 0, "day": 0, "hour": hour, "weekday": wd, "month": month, "weather": wx,
                               "festivals": fests, "festival_today": today, "visit_ago": {},
                               "open": citykit.dress_in_hours(hour, oh[0], oh[1])}
                        base, ids, ph_ok = 0, [], []
                        for i, w in enumerate(whens):
                            ww = {k: v for k, v in w.items() if k != "phase"}
                            if citykit.dress_visible(ww, plot, sets[i]["id"], now):
                                if "phase" in w:
                                    ph_ok.append(i)
                                else:
                                    base += sets[i]["tris"]
                                    ids.append(sets[i]["id"])
                        key = tuple(ph_ok)
                        if key not in cache:
                            pb, pids = 0, []
                            for day in range(period):
                                s, si = 0, []
                                for i in ph_ok:
                                    per, a, b = whens[i]["phase"]
                                    if a <= day % per < b:
                                        s += sets[i]["tris"]
                                        si.append(sets[i]["id"])
                                if s > pb:
                                    pb, pids = s, si
                            cache[key] = (pb, pids)
                        pb, pids = cache[key]
                        if base + pb > best:
                            best, best_ids = base + pb, ids + pids
    heavy = max(sets, key=lambda d: d["tris"])
    return best, best_ids, (heavy["id"], heavy["tris"], set(heavy["when"]) == {"open"})


# ------------------------------------------------------------------------------------------------------- lamps

def lamp_states(lamps):
    """Indices of the lamps lit at once in the two night states: open hours (public + lobby + stair), shut (closed + ..)."""
    opened = [i for i, l in enumerate(lamps) if l.get("kind") != "closed"]
    shut = [i for i, l in enumerate(lamps) if l.get("kind") in ("closed", "lobby", "stair")]
    return opened, shut


def dup_lamps(lamps):
    out = 0
    for a, b in itertools.combinations(lamps, 2):
        if math.dist(a["pos"], b["pos"]) < DUP_LAMP_M:
            out += 1
    return out


# ------------------------------------------------------------------------------------------------------- the audit

def tukey(values):
    v = sorted(values)
    if len(v) < 4:
        return float("inf")
    q1 = v[len(v) // 4]
    q3 = v[(3 * len(v)) // 4]
    return q3 + 1.5 * (q3 - q1)


def audit():
    I.load_content()
    plan = I.load(I.PLAN)
    places = I.places(plan)
    inter = json.load(open(INTERIORS, encoding="utf-8"))
    things_by = collections.defaultdict(list)
    for t in inter["things"]:
        things_by[t["plot"]].append(t)
    tones = inter.get("plot_tones", {})

    # every lamp of the town in world metres, with its place and its two night states
    world_lamps = []     # (place id, (x, y, z), opened?, shut?)
    rows = []
    for p in places:
        e = p["export"] or {}
        lamps = e.get("lamps") or []
        opened, shut = lamp_states(lamps)
        for i, l in enumerate(lamps):
            world_lamps.append((p["id"], I.local_to_world(p["front"], p["yaw"], l["pos"]), i in opened, i in shut))
        tr = e.get("tris")
        if isinstance(tr, int):
            tr = {"detail": tr}
        tr = tr or {}
        dw, dw_ids, heavy = dress_worst(e, p["id"]) if e.get("dress") else (0, [], ("", 0, False))
        things = things_by.get(p["id"], [])
        stacked = 0
        by_kind = collections.defaultdict(list)
        for t in things:
            by_kind[t["kind"]].append(t["ue"])
        for k, pts in by_kind.items():
            for a, b in itertools.combinations(pts, 2):
                if math.dist(a, b) < STACK_M * 100:
                    stacked += 1
        # where a hero stands: the things (world cm -> m), the spots and entrances (local)
        stand = [[c / 100.0 for c in t["ue"]] for t in things]
        for s in (e.get("spots") or []) + (e.get("entrances") or []):
            if "pos" in s:
                stand.append(I.local_to_world(p["front"], p["yaw"], (list(s["pos"]) + [0.0])[:3]))
        if not stand:
            stand = [list(p["front"])]
        rows.append({"id": p["id"], "type": os.path.basename(p.get("export_name", "")) or p["building"], "building": p["building"],
                     "family": "unit" if p.get("unit") else ("street" if p.get("street") else ("extra" if p.get("extra") else "plot")),
                     "variant": p.get("variant", ""), "shell": tr.get("shell", 0) or 0, "detail": tr.get("detail", 0) or 0,
                     "windows": tr.get("windows", 0) or 0, "dress_all": tr.get("dress", 0) or 0, "dress_worst": dw,
                     "dress_ids": dw_ids, "dress_sets": len(e.get("dress") or []), "heavy_set": heavy[:2], "heavy_swap": heavy[2], "lamps": len(lamps),
                     "dup_lamps": dup_lamps(lamps), "things": len(things), "stacked": stacked, "spots": len(e.get("spots") or []),
                     "tone": tones.get(p["id"], ""), "stand": stand, "has_export": bool(e.get("tris"))})
    # lamps lit at once within reach of each place's worst standing point (any building), and within the room radius
    pos = [l[1] for l in world_lamps]
    for r in rows:
        worst, worst_room = 0, 0
        for sp in r["stand"]:
            near = [i for i, q in enumerate(pos) if math.dist(sp, q) < LAMP_REACH_M]
            room = [i for i in near if math.dist(sp[:2], pos[i][:2]) < ROOM_M and abs(sp[2] - pos[i][2]) < ROOM_DZ_M + 2.0]
            for idx, keep in ((near, "reach"), (room, "room")):
                n = max(sum(1 for i in idx if world_lamps[i][2]), sum(1 for i in idx if world_lamps[i][3]))
                if keep == "reach":
                    worst = max(worst, n)
                else:
                    worst_room = max(worst_room, n)
        r["reach"], r["reach_room"] = worst, worst_room
        r["total"] = r["shell"] + r["detail"] + r["windows"] + r["dress_worst"]
        del r["stand"]
    # the soft fences, per family; siblings: same building type on other places
    fences = {}
    for fam in ("plot", "unit"):
        fr = [r for r in rows if r["family"] == fam and r["has_export"]]
        fences[fam] = {"total": tukey([r["total"] for r in fr]), "things": tukey([r["things"] for r in fr])}
    sib = collections.defaultdict(list)
    for r in rows:
        if r["has_export"]:
            sib[r["building"]].append(r)
    for r in rows:
        r["hard"], r["soft"] = [], []
        if r["total"] > HARD_TRIS:
            r["hard"].append("tris %d > %d" % (r["total"], HARD_TRIS))
        if r["heavy_set"][1] > HARD_SET and not r["heavy_swap"]:
            r["hard"].append("dress set %s %d tris > %d" % (r["heavy_set"][0], r["heavy_set"][1], HARD_SET))
        elif r["heavy_set"][1] > SOFT_SET:
            r["soft"].append("dress set %s %d tris > %d%s" % (r["heavy_set"][0], r["heavy_set"][1], SOFT_SET,
                                                             " (a day/night swap)" if r["heavy_swap"] else ""))
        if r["reach_room"] > LAMP_BUDGET:
            r["hard"].append("%d lamps lit within %d m > the pool's %d" % (r["reach_room"], ROOM_M, LAMP_BUDGET))
        if r["dup_lamps"]:
            r["hard"].append("%d duplicate lamp(s)" % r["dup_lamps"])
        f = fences.get(r["family"])
        if f and r["has_export"]:
            if r["total"] > f["total"]:
                r["soft"].append("tris above the %ss' fence %d" % (r["family"], f["total"]))
            if r["things"] > f["things"]:
                r["soft"].append("things above the %ss' fence %d" % (r["family"], f["things"]))
        others = [o["detail"] for o in sib[r["building"]] if o["id"] != r["id"] and o["variant"] == r["variant"]] \
            if r["family"] != "unit" else []
        if len(others) >= 1 and r["detail"] > SIBLING_RATIO * sorted(others)[len(others) // 2]:
            r["soft"].append("detail %.1fx its siblings'" % (r["detail"] / sorted(others)[len(others) // 2]))
        if r["dress_worst"] > SOFT_DRESS:
            r["soft"].append("dressing worst case %d > %d" % (r["dress_worst"], SOFT_DRESS))
        if r["reach"] > LAMP_BUDGET:
            r["soft"].append("%d lamps lit in reach > %d" % (r["reach"], LAMP_BUDGET))
        if r["stacked"]:
            r["soft"].append("%d stacked thing pair(s)" % r["stacked"])
    # exports no place uses (the stations' halls, the wall dwellings' block, variants not on the plan)
    used = set()
    for p in places:
        if p["export"] and p["export"].get("type"):
            used.add(p["building"])
    unplaced = []
    for f in sorted(glob.glob(os.path.join(I.EXPORTS, "*.json"))):
        name = os.path.basename(f)[:-5]
        if name.split("__")[0] in used:
            continue
        d = json.load(open(f, encoding="utf-8"))
        t = d.get("tris")
        tot = t if isinstance(t, int) else sum(v or 0 for v in (t or {}).values())
        unplaced.append((name, tot, len(d.get("lamps") or [])))
    return rows, fences, unplaced


def table(rows, fences, unplaced):
    out = ["# Perf audit per plot", "",
           "Generated by `python3 tools/city/plot_perf_audit.py` (do not edit by hand; `--check` exits 1 over a hard budget).",
           "What each column is and how the budgets were chosen: the tool's docstring. Lamp reach %g m and pool %d lights:"
           % (LAMP_REACH_M, LAMP_BUDGET),
           "`LampReach` and `lyud.City.LampBudget` in `Private/World/LyudCityBuilding.cpp`. Fences (Q3 + 1.5 IQR): plots' tris %d,"
           " things %d; units' tris %d, things %d." % (fences["plot"]["total"], fences["plot"]["things"], fences["unit"]["total"],
                                                      fences["unit"]["things"]), "",
           "| place | type | shell | detail | windows | dress worst (sets) | heaviest set | total | lamps (dup) | lit in 45 m / room |"
           " things (stacked) | spots | tone | flags |",
           "|---|---|---:|---:|---:|---:|---|---:|---:|---:|---:|---:|---|---|"]
    order = sorted(rows, key=lambda r: (-len(r["hard"]), -r["total"]))
    for r in order:
        flags = ["**HARD** " + h for h in r["hard"]] + r["soft"]
        out.append("| %s | %s | %d | %d | %d | %d (%d) | %s | %d | %d%s | %d / %d | %d%s | %d | %s | %s |" % (
            r["id"], r["building"] + (":" + r["variant"] if r["variant"] else ""), r["shell"], r["detail"], r["windows"],
            r["dress_worst"], r["dress_sets"], ("%s %d" % r["heavy_set"]) if r["heavy_set"][1] else "", r["total"], r["lamps"],
            " (%d)" % r["dup_lamps"] if r["dup_lamps"] else "", r["reach"], r["reach_room"], r["things"],
            " (%d)" % r["stacked"] if r["stacked"] else "", r["spots"], r["tone"], "; ".join(flags)))
    tot = sum(r["total"] for r in rows)
    out += ["", "Totals: %d places, %d tris at the worst dressing, %d lamps, %d things." % (
        len(rows), tot, sum(r["lamps"] for r in rows), sum(r["things"] for r in rows)), "",
        "Exports on no place (the stations' halls, the wall dwellings' block, kit pieces): " +
        ", ".join("`%s` %d tris%s" % (n, t, (", %d lamps" % l) if l else "") for n, t, l in unplaced), ""]
    return "\n".join(out)


def main():
    rows, fences, unplaced = audit()
    text = table(rows, fences, unplaced)
    if "--stdout" in sys.argv:
        print(text)
    else:
        os.makedirs(os.path.dirname(OUT), exist_ok=True)
        with open(OUT, "w", encoding="utf-8") as f:
            f.write(text)
    hard = [r for r in rows if r["hard"]]
    soft = [r for r in rows if r["soft"]]
    for r in hard:
        print("HARD %s: %s" % (r["id"], "; ".join(r["hard"])))
    print("plot perf audit: %d places, %d over a hard budget, %d flagged soft%s" % (
        len(rows), len(hard), len(soft), "" if "--stdout" in sys.argv else " (docs/audits/plot_perf.md)"))
    return 1 if ("--check" in sys.argv and hard) else 0


if __name__ == "__main__":
    sys.exit(main())
