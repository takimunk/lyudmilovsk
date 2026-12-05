#!/usr/bin/env python3
"""Staff cover: does somebody work at every staffed place in the hours it claims to be open? (a report; exits 0)

The claims:
  - the city plan's staff hints, Content/City/city_plan.json: plots' and promenade units' "staff" [[role, count, [from,
    to], days]] (a unit's by its name as tools/town/town_life.py UNIT_STAFF_BY_NAME has it), and tools/city/extra_places.json;
  - the city interiors' rules with hours (tools/city/content/*.json "<plot or building type>/<thing>": {"act", "hours",
    "days"}) whose act needs a role on shift ("needs_staff", also through "like").
The cover: the residents' duties (Content/PeopleData/people.json and townsfolk.json, made by tools/town/*.py) at the place
in the role, walked as PeopleSim's FWorld::DutyNow walks them: asleep first (their nominal wake and bed: the day's jitter
is left out), then the first duty of the list whose hours (set off 0.3 h early) hold now and whose days hold the day the
duty began (a night shift's small hours belong to the evening before). A duty at a "when" activity counts as if the
condition were on. Colds, public holidays, the sailing members' programmes and the walk there are left out: confirm the
worst gaps with `tools/townchatsim/run.sh where <key,...>` or a peoplesim day.

    python3 tools/town/staff_cover_audit.py              gaps per place, role and weekday
    python3 tools/town/staff_cover_audit.py --all        also the places with no gap
    python3 tools/town/staff_cover_audit.py --place W1-U09   one place, with who works there when
"""
import argparse
import collections
import glob
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
CONTENT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content")
sys.path.insert(0, HERE)
import town_life as TL      # noqa: E402  (UNIT_STAFF_BY_NAME, UNIT_STAFF, days_mask)

STEP = 5                    # minutes
DAY_NAMES = ["mon", "tue", "wed", "thu", "fri", "sat", "sun"]
N = 24 * 60 // STEP


def load(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def hm(i):
    m = i * STEP
    return "%02d:%02d" % (m // 60, m % 60)


def span_steps(h0, h1):
    """The steps of the hours h0..h1 of a day (over midnight when h1 <= h0: the steps past midnight are the next day's,
    returned as steps >= N)."""
    a = int(round((h0 % 24) * 60 / STEP))
    length = int(round((((h1 - h0) % 24) or 24) * 60 / STEP))
    return range(a, a + length)


def in_hours(a, b, h):
    """PeopleSim's InHours: h in a..b, over midnight when b < a."""
    a, b, h = a % 24, b % 24, h % 24
    return a <= h < b if a <= b else (h >= a or h < b)


def claims():
    """[(place, role, days list, h0, h1, source)]"""
    plan = load(os.path.join(CONTENT, "City", "city_plan.json"))
    out = []
    by_building = collections.defaultdict(list)
    for p in plan["plots"]:
        by_building[p.get("building")].append(p["id"])
        for role, _count, hours, days in p.get("staff") or []:
            out.append((p["id"], role, TL.days_mask(days), hours[0], hours[1], "plan"))
    for u in plan.get("promenade_units", []):
        staff = TL.UNIT_STAFF_BY_NAME.get(u.get("name_ru")) or u.get("staff") or TL.UNIT_STAFF.get(u["kind"], [])
        for role, _count, hours, days in staff:
            out.append((u["id"], role, TL.days_mask(days), hours[0], hours[1], "plan"))
    extra = load(os.path.join(ROOT, "tools", "city", "extra_places.json"))
    for p in extra.get("places", []):
        if isinstance(p, dict):
            for role, _count, hours, days in p.get("staff") or []:
                out.append((p["id"], role, TL.days_mask(days), hours[0], hours[1], "extra_places"))
    # the interiors' rules with hours and an act that needs staff
    acts, rules = {}, []
    for f in sorted(glob.glob(os.path.join(ROOT, "tools", "city", "content", "*.json"))):
        d = load(f)
        for k, a in (d.get("acts") or {}).items():
            if isinstance(a, dict):
                acts[k] = a
        for k, r in (d.get("rules") or {}).items():
            if isinstance(r, dict) and "hours" in r and r.get("act"):
                rules.append((os.path.basename(f), k, r))

    def needs(aid, depth=0):
        a = acts.get(aid)
        if not a or depth > 6:
            return None
        # interiors.py merges `like` key by key, so an act's own "needs_staff" wins even when it is "" (no staff: the
        # game reads the merged string, CityThingsModel.h ReadAct, and an empty one asks nobody on shift)
        if "needs_staff" in a:
            return a["needs_staff"] or None
        return needs(a["like"], depth + 1) if a.get("like") else None

    units_by_variant = collections.defaultdict(list)
    for u in plan.get("promenade_units", []):
        units_by_variant[u.get("variant")].append(u["id"])
    for fname, key, r in rules:
        role = needs(r["act"])
        if not role:
            continue
        owner = key.split("/")[0]
        places = [owner] if owner.startswith(("P-", "W", "S-")) else by_building.get(owner, [])
        days = r.get("days")
        if isinstance(days, str) and "," in days:
            days = [TL.DAYS[x] for x in days.split(",")]
        days = TL.days_mask(days) if days else list(range(7))
        for pid in places:
            out.append((pid, role, days, r["hours"][0], r["hours"][1], "%s %s (%s)" % (fname, key, r["act"])))
    return out


def people():
    out = []
    for rel in (("PeopleData", "people.json"), ("PeopleData", "townsfolk.json")):
        for p in load(os.path.join(CONTENT, *rel)).get("people", []):
            out.append(p)
    return out


def duty_days(d):
    return set(d["days"]) if d.get("days") is not None else set(range(7))


def presence(p):
    """{(place, role): [set of steps of the week at it]} by DutyNow's order (the week's step i = day * N + step)."""
    duties = p.get("duties") or []
    work = [d for d in duties if d.get("place") and d.get("role")]
    if not work:
        return {}
    out = collections.defaultdict(set)
    wake, bed = p.get("wake"), p.get("bed")
    for day in range(7):
        for i in range(N):
            h = i * STEP / 60.0
            if wake is not None and bed is not None and in_hours(bed, wake, h):
                continue
            for d in duties:
                if d.get("stay_day") is not None:
                    continue
                f, t = d["hours"][0], d["hours"][1]
                early = f - 0.3
                if not in_hours(early, t, h):
                    continue
                dd = day
                ew, tw = early % 24, t % 24
                if t - early < 24 and ew > tw:
                    if h < tw and early >= 0:
                        dd = (day + 6) % 7
                    elif h >= ew and early < 0:
                        dd = (day + 1) % 7
                if dd in duty_days(d):
                    # the 0.3 h before the duty is the walk there, not the post
                    if d.get("place") and d.get("role") and in_hours(f, t, h):
                        out[(d["place"], d["role"])].add(day * N + i)
                    break
    return out


def runs(steps):
    """Sorted steps -> [(first, last)] of consecutive runs."""
    out = []
    for s in sorted(steps):
        if out and s == out[-1][1] + 1:
            out[-1][1] = s
        else:
            out.append([s, s])
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--place")
    ap.add_argument("--min", type=int, default=15, help="leave out gaps shorter than this many minutes (default 15)")
    args = ap.parse_args()

    folk = people()
    cover = collections.defaultdict(set)          # (place, role) -> week steps with somebody there
    who = collections.defaultdict(list)           # (place, role) -> [(key, duty)]
    for p in folk:
        for k, s in presence(p).items():
            cover[k] |= s
        for d in p.get("duties") or []:
            if d.get("place") and d.get("role"):
                who[(d["place"], d["role"])].append((p["key"], d))

    rows = []
    total = collections.Counter()
    for pid, role, days, h0, h1, src in claims():
        if args.place and pid != args.place:
            continue
        pid = TL.PLOT_ALIAS.get(pid, pid)       # the restaurant's staff work at "restaurant"
        gaps = []
        for day in days:
            want = {(day * N + i) % (7 * N) for i in span_steps(h0, h1)}
            miss = want - cover[(pid, role)]
            for a, b in runs(miss):
                if (b - a + 1) * STEP >= args.min:
                    gaps.append((day, a, b))
        rows.append((pid, role, days, h0, h1, src, gaps))
        total["claims"] += 1
        if gaps:
            total["with gaps"] += 1
            total["gap hours"] += sum((b - a + 1) * STEP for _, a, b in gaps) / 60.0

    def fmt_days(days):
        return ",".join(DAY_NAMES[d] for d in days)

    nobody = [r for r in rows if not who[(r[0], r[1])]]
    print("Staff cover: %d claims of hours at staffed places, %d with gaps (%.1f h a week), %d with nobody at all"
          % (total["claims"], total["with gaps"], total["gap hours"], len(nobody)))
    rows.sort(key=lambda r: -sum(b - a + 1 for _, a, b in r[6]))
    for pid, role, days, h0, h1, src, gaps in rows:
        if not gaps and not args.all and not args.place:
            continue
        hours = sum((b - a + 1) * STEP for _, a, b in gaps) / 60.0
        print("\n%s %s %s-%s %s [%s]: %s" % (pid, role, h0, h1, fmt_days(days), src,
                                             "%.1f h uncovered" % hours if gaps else "covered"))
        if not who[(pid, role)]:
            print("  nobody has a duty here in this role")
        by_day = collections.defaultdict(list)
        for day, a, b in gaps:
            by_day[a // N].append("%s-%s" % (hm(a % N), hm((b + 1) % N)))
        for day in sorted(by_day):
            print("  %s: %s" % (DAY_NAMES[day], ", ".join(by_day[day])))
        if args.place or gaps:
            for key, d in who[(pid, role)]:
                print("    %s %s-%s %s" % (key, d["hours"][0], d["hours"][1], fmt_days(sorted(duty_days(d)))))
    return 0


if __name__ == "__main__":
    sys.exit(main())
