#!/usr/bin/env python3
"""Shift cover: somebody on shift at every staffed place in all the hours the city plan says it is open.

town_life.shifts() splits a long day into an early and a late shift and gives each post two days off in turns, so the
holders' days off overlap: the barber W1-U09 (9-20, Tue-Sun) had nobody on Tuesday morning and on Wednesday and Thursday
after 14:30, a one-person place (the dumpling bar's waiter, the bookstall) was shut on Monday and Tuesday while its
counter, its talk and the quests at it claimed it open (tools/town/staff_cover_audit.py lists such gaps).
This post-pass fills them from the place's own staff, the same role:
  - a day one shift's holder works and the other shift's is off: the one at work does the whole day (a duty of its own
    for those days, at most 12 hours);
  - a shift nobody holds that day: its holder (of that place and role, the one with the fewest days) works that day too.
Their wake and bed are fitted again (town_life.fit_day). Idempotent (a town already covered is left as it is); run it
after town_life.py and before street_life.py (the shopkeepers' shutters follow the work duties):
    python3 tools/town/shift_cover.py            fill the gaps
    python3 tools/town/shift_cover.py --check    exit 1 when townsfolk.json is not as this script makes it
"""
import collections
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import staff_cover_audit as A    # noqa: E402  (claims, presence)
import town_activities as TA     # noqa: E402  (paths, load/dump)
import town_life as TL           # noqa: E402  (PLOT_ALIAS, fit_day)

MAX_DAY = 12.0                   # a whole day for one person at the most (the kiosks' 8-22 stay two shifts)


def covered(h, d, duty):
    """The duty holds hour h of weekday d (a night shift's small hours belong to the day it began)."""
    f, t = duty["hours"]
    days = A.duty_days(duty)
    if A.in_hours(f, t, h):
        start_day = d if (h % 24) >= (f % 24) or (f % 24) < (t % 24) else (d + 6) % 7
        return start_day in days
    return False


def fill(people):
    """Fill the plan's gaps in place; returns [(place, role, key, what)] done."""
    done = []
    staff_of = collections.defaultdict(list)       # (place, role) -> [(person, duty)]
    for p in people:
        for du in p.get("duties") or []:
            if du.get("place") and du.get("role"):
                staff_of[(du["place"], du["role"])].append((p, du))
    seen = set()
    for pid, role, days, h0, h1, src in A.claims():
        if src != "plan":
            continue
        place = TL.PLOT_ALIAS.get(pid, pid)
        key = (place, role, tuple(days), h0, h1)
        if key in seen or not staff_of.get((place, role)):
            continue
        seen.add(key)
        # the shifts: the distinct hours of the duties here in this role, inside the claimed day
        pieces = sorted({tuple(du["hours"]) for _, du in staff_of[(place, role)]}, key=lambda h: (h[0] - h0) % 24)
        for d in days:
            for piece in pieces:
                mid = (piece[0] + ((piece[1] - piece[0]) % 24 or 24) / 2.0) % 24
                if any(covered(mid, d, du) for _, du in staff_of[(place, role)]):
                    continue
                # someone here at work that day on a shift next to this one: the whole span
                span = None
                for p, du in staff_of[(place, role)]:
                    if not covered((du["hours"][0] + 0.01) % 24, d, du):
                        continue
                    a, b = du["hours"]
                    if abs((b - piece[0]) % 24) < 0.01:
                        span = (p, du, [a, piece[1]])
                    elif abs((piece[1] - a) % 24) < 0.01:
                        span = (p, du, [piece[0], b])
                    if span and ((span[2][1] - span[2][0]) % 24 or 24) <= MAX_DAY:
                        break
                    span = None
                if span:
                    p, du, hours = span
                    du["days"] = [x for x in A.duty_days(du) if x != d]
                    twin = next((x for x in p["duties"] if x.get("place") == place and x.get("role") == role
                                 and x["hours"] == hours and x is not du), None)
                    if twin:
                        twin["days"] = sorted(set(A.duty_days(twin)) | {d})
                    else:
                        new = TA.OD((k, v) for k, v in du.items())
                        new["hours"], new["days"] = hours, [d]
                        p["duties"].insert(p["duties"].index(du) + 1, new)
                        staff_of[(place, role)].append((p, new))
                    done.append((place, role, p["key"], "%s %s-%s" % (A.DAY_NAMES[d], hours[0], hours[1])))
                    continue
                # else the shift's own holder that day too
                own = [(p, du) for p, du in staff_of[(place, role)] if tuple(du["hours"]) == piece]
                p, du = min(own, key=lambda x: (len(A.duty_days(x[1])), x[0]["key"]))
                du["days"] = sorted(set(A.duty_days(du)) | {d})
                done.append((place, role, p["key"], "%s %s-%s" % (A.DAY_NAMES[d], piece[0], piece[1])))
    touched = {k for _, _, k, _ in done}
    for p in people:
        if p["key"] in touched:
            p["duties"] = [du for du in p["duties"] if du.get("days") != []]
            TL.fit_day(p)
    return done


def main():
    fd = TA.load(TA.FOLK)
    done = fill(fd["people"])
    text = TA.dump(fd)
    stale = open(TA.FOLK, encoding="utf-8").read() != text
    if "--check" in sys.argv:
        if stale:
            print("shift_cover: townsfolk.json is not up to date (python3 tools/town/shift_cover.py)")
        sys.exit(1 if stale else 0)
    if stale:
        with open(TA.FOLK, "w", encoding="utf-8") as f:
            f.write(text)
        print("wrote", os.path.relpath(TA.FOLK, TA.ROOT))
    for place, role, key, what in done:
        print("  %s %s: %s %s" % (place, role, key, what))
    print("shift cover: %d shifts added or extended" % len(done))


if __name__ == "__main__":
    main()
