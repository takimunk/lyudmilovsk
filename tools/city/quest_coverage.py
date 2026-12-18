#!/usr/bin/env python3
"""Which town places and map places no quest sends the player to (a report, read-only, from the GENERATED data).

    python3 tools/city/quest_coverage.py            # the uncovered places, richest first
    python3 tools/city/quest_coverage.py --all      # every place, covered ones too, with what covers them
    python3 tools/city/quest_coverage.py --top 15   # only the first N uncovered

A place is a plot or promenade unit of Content/City/city_plan.json that has things in Content/City/interiors.json, or a
place of Content/UI/map.json. It is covered when a stage objective of Content/UI/quests.json (the start_on hooks do not
count: they send nobody anywhere) targets it:

* do/win <act target>: a thing of the place runs an act with that target (a target found at more than WIDE places, such as
  sitting or looking at a window, is "generic" and covers nothing: the quest does not send the player *there*; unless all
  those places are one building type, such as the six soda machines or the bus-stop kiosks: then the quest sends the
  player to one of that kind, and covers them all);
* visit <plot>;  reach/photo <map place>;  an objective's "place";
* talk <person> / bring <item>@<person>: the person works there (a townsfolk duty place, P-SANATORIUM-DINING -> P-SANATORIUM,
  S-FRONT-W1-U14 -> W1-U14); not their home: they are talked to wherever they are met.

"things" is the place's thing count, "acts" the distinct non-seat, non-closed act targets among them.
"""
import collections
import json
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "unreal", "Lyudmilovsk", "Content")
WIDE = 4


def load(*p):
    with open(os.path.join(ROOT, *p), encoding="utf-8") as f:
        return json.load(f)


def plot_of_duty(place, plot_ids):
    if not place:
        return None
    if place in plot_ids:
        return place
    m = re.match(r"^S-FRONT-(.+)$", place)
    if m and m.group(1) in plot_ids:
        return m.group(1)
    for pid in sorted(plot_ids, key=len, reverse=True):
        if place.startswith(pid + "-"):
            return pid
    return None


def main():
    args = sys.argv[1:]
    show_all = "--all" in args
    top = int(args[args.index("--top") + 1]) if "--top" in args else None

    inter = load("City", "interiors.json")
    plan = load("City", "city_plan.json")
    mp = load("UI", "map.json")
    quests = load("UI", "quests.json")["quests"]
    folk = load("PeopleData", "townsfolk.json")["people"]

    names, building = {}, {}
    for sec in ("plots", "promenade_units", "spots", "street_machines"):
        for p in plan.get(sec, []):
            names[p["id"]] = p.get("name_en") or p.get("kind", "")
            building[p["id"]] = p.get("building") or p.get("variant")
    acts = inter["acts"]
    things_of = collections.defaultdict(list)
    for t in inter["things"]:
        things_of[t["plot"]].append(t)
    plot_ids = set(things_of)

    # act target -> places with a thing that reports it as do
    target_places = collections.defaultdict(set)
    for pid, ts in things_of.items():
        for t in ts:
            a = acts.get(t["act"], {})
            if a.get("target") and a.get("target") != "closed":
                target_places[a["target"]].add(pid)
            ns = a.get("no_stay")
            if ns in acts and acts[ns].get("target") not in (None, "", "closed"):
                target_places[acts[ns]["target"]].add(pid)

    # person -> the places they work at
    person_places = collections.defaultdict(set)
    for p in folk:
        key = p.get("key", "").lower()
        for d in p.get("duties", []):
            pl = plot_of_duty(d.get("place"), plot_ids)
            if pl:
                person_places[key].add(pl)

    # a place with no radius is a label on the map (a land or the sea), not somewhere a quest could send the player
    map_ids = {p["id"] for p in mp["places"] if p.get("r", 0) > 0}
    covered = collections.defaultdict(list)    # place -> ["quest/stage: event target"]

    def cover(place, how):
        if how not in covered[place]:
            covered[place].append(how)

    for q in quests:
        for st in q["stages"]:
            for o in st["objectives"]:
                tgt = o.get("target", "")
                how = "%s/%s: %s %s" % (q["id"], st["id"], o["event"], tgt)
                if o.get("place"):
                    cover(o["place"], how)
                for ev in o["event"].split("|"):
                    if ev in ("do", "win"):
                        if tgt.endswith("*"):
                            hits = set().union(*[v for k, v in target_places.items() if k.startswith(tgt[:-1])] or [set()])
                        else:
                            hits = target_places.get(tgt, set())
                        one_kind = len({building.get(pl) for pl in hits}) == 1 and building.get(next(iter(hits))) if hits else False
                        if 0 < len(hits) <= WIDE or one_kind:
                            for pl in hits:
                                cover(pl, how)
                    elif ev == "visit":
                        cover(tgt, how)
                    elif ev in ("reach", "photo") and tgt in map_ids:
                        cover(tgt, how)
                    elif ev in ("talk", "bring"):
                        who = tgt.split("@")[-1].lower()
                        for pl in person_places.get(who, ()):
                            cover(pl, how)

    rows = []
    for pid, ts in things_of.items():
        acts_here = {acts[t["act"]]["target"] for t in ts
                     if t["act"] in acts and t["kind"] not in ("seat", "bed") and acts[t["act"]]["target"] not in ("closed", "")}
        rows.append((pid, len(ts), len(acts_here), names.get(pid, "")))
    for mid in sorted(map_ids):
        if mid not in things_of:
            rows.append((mid, 0, 0, "map place"))
    rows.sort(key=lambda r: (-r[1], -r[2], r[0]))

    unc = [r for r in rows if not covered.get(r[0])]
    print("quest_coverage: %d places (%d with things, %d map places), %d covered, %d uncovered" % (
        len(rows), len(things_of), len(map_ids), len(rows) - len(unc), len(unc)))
    print("\nUncovered (no quest stage sends the player there), by things:")
    for i, (pid, n, na, nm) in enumerate(unc[:top] if top else unc, 1):
        print("  %3d. %-16s things %3d  acts %3d  %s" % (i, pid, n, na, nm))
    if show_all:
        print("\nCovered:")
        for pid, n, na, nm in rows:
            if covered.get(pid):
                print("  %-16s things %3d  acts %3d  %s" % (pid, n, na, nm))
                for how in covered[pid][:6]:
                    print("        %s" % how)
                if len(covered[pid]) > 6:
                    print("        ... %d more" % (len(covered[pid]) - 6))


if __name__ == "__main__":
    main()
