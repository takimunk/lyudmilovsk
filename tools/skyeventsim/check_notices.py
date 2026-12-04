#!/usr/bin/env python3
"""The astronomy club's notices on the boards (tools/paper/strings_src.py SKY_NOTICES -> tools/city/content/x_notices.json)
against the sky model (docs/sky_events.md): every shower's notice hangs in the days before its maximum and comes down
with it, in each of the game's first three years; every shower worth ten meteors an hour has a notice; the notice of the
planets side by side hangs on nights they are, the closest one among them. Reads `skyeventsim year` (argv[1]: the binary)."""
import datetime
import json
import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
NOTICES = os.path.join(ROOT, "tools", "city", "content", "x_notices.json")
START = datetime.date(2026, 10, 20)     # UGameCalendar::StartDate
# the Perseids' notice is older than the model: the club's "astro"
OTHER = {"perseids": "city.note.club.astro"}


def in_window(day, lo, hi):
    md = day.strftime("%m-%d")
    return lo <= md <= hi if lo <= hi else (md >= lo or md <= hi)


def main():
    sim = sys.argv[1]
    entries = {}
    for text in json.load(open(NOTICES, encoding="utf-8"))["texts"].values():
        for page in text["pages"]:
            for e in page:
                if isinstance(e, dict):
                    entries.setdefault(e["k"], []).append(e)
    fails = checks = 0

    def check(ok, what):
        nonlocal fails, checks
        checks += 1
        if not ok:
            fails += 1
            print("FAIL " + what)

    best = {}
    for year in range(3):
        out = subprocess.run([sim, "year", str(START.year + year), str(START.month), str(START.day)], capture_output=True, text=True, check=True).stdout
        for sid, y, m, d, hh, rate in re.findall(r"^\s+(\w+)\s+(\d{4})-(\d\d)-(\d\d) (\d\d):\d\d\s+(\d+) an hour", out, re.M):
            peak = datetime.date(int(y), int(m), int(d))
            night = peak - datetime.timedelta(days=1) if int(hh) < 12 else peak      # the evening its night begins on
            best[sid] = max(best.get(sid, 0), int(rate))
            key = OTHER.get(sid, "city.note.club.sky_" + sid)
            if key not in entries:
                continue
            lo, hi = entries[key][0]["date"]
            check(in_window(night, lo, hi), "%s: its notice %s..%s is down on the night of the maximum, %s" % (sid, lo, hi, night))
            check(in_window(night - datetime.timedelta(days=2), lo, hi), "%s: its notice %s..%s is not up two days before %s" % (sid, lo, hi, night))
            check(not in_window(peak + datetime.timedelta(days=3), lo, hi), "%s: its notice %s..%s still hangs three days after %s" % (sid, lo, hi, peak))
        if year == 0:
            for a, b, y, m, d, f, t in re.findall(r"^\s+(\w+)\s+(\w+)\s+closest (\d{4})-(\d\d)-(\d\d) .*nights (\S+) \.\. (\S+)", out, re.M):
                key = "city.note.club.sky_%s_%s" % (a, b)
                check(key in entries, "%s and %s stand side by side in the first year: no notice %s" % (a, b, key))
                if key in entries:
                    e = entries[key][0]
                    closest = (datetime.date(int(y), int(m), int(d)) - START).days
                    first = (datetime.date.fromisoformat(f) - START).days
                    last = (datetime.date.fromisoformat(t) - START).days
                    check(e["after"] <= closest - 1 and closest < e["before"], "%s: the closest morning (day %d) and its eve are not in %d..%d" % (key, closest, e["after"], e["before"]))
                    check(first <= e["after"] and e["before"] - 1 <= last, "%s: hangs on days %d..%d, they are close on %d..%d" % (key, e["after"], e["before"] - 1, first, last))
    check(len(best) == 8, "eight showers in the year's table, got %d" % len(best))
    for sid, rate in sorted(best.items()):
        if rate >= 10:
            check(OTHER.get(sid, "city.note.club.sky_" + sid) in entries, "%s gives %d an hour and has no notice" % (sid, rate))
    for key in entries:
        m = re.match(r"city\.note\.club\.sky_([a-z_]+)$", key)
        if m and m.group(1) != "satellites" and "_" not in m.group(1).replace("eta_aquariids", "x"):
            check(m.group(1) in best, "%s: no such shower" % key)
    print("sky notices: %d checks, %d failed" % (checks, fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
