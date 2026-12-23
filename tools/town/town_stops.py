"""Reasons to stop on Sun Square (docs/audits/people-alive/varied.md "Round 2"): a resident who plays the guitar on the
square on their own day of the week, with the passers-by stopping to listen (the pursuits' onlookers: the busker "draws"),
and the poster by the stage (the hero's «Афиша у эстрады», P-PROM-BOARD in tools/city/extra_places.json, written by
tools/town/town_promenade.py) read by whoever goes by. No new geometry: the square's own spots, the poster that stands
there already.

Like the other add-ons this changes the town generator's output and is idempotent (tools/town/town_life.py --addons runs it
last of all, so its rows stay the last of activities.json):
    python3 tools/town/town_stops.py            add or refresh
    python3 tools/town/town_stops.py --check    exit 1 when the files are not as this script makes them

What it writes:
  Content/PeopleData/town_places.json   S-SQUARE-BOARD (kind notice_board): up to three spots in front of the poster, facing it, clear of
                                        the square's other spots
  Content/PeopleData/activities.json    ROWS, after all the others' (each where it stands once it is there)
The guitar's manner (its prop in the hands) is town_pursuits.py's row, which lists "busk" too.
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import town_activities as TA  # noqa: E402
import town_promenade as TP  # noqa: E402

OD = TA.OD
ROOT = TA.ROOT

BOARD_ID = "S-SQUARE-BOARD"
# (the poster faces -y: its front entrance is 1.2 m that way; readers about 1.3 m out, turned to it)
BOARD_OUT = 1.3
BOARD_SPOTS = (0, 1, 2)

ROWS = [
    # a resident with a guitar on the square: a fixed handful of the sociable (regulars), each on one weekday of their own
    # (own_day_only), in the dry daytime, longer on weekend evenings; whoever passes may stop to listen (draws)
    '{"id": "busk", "places": ["square"], "slots": ["stand"], "pose": "stand", "minutes": [40, 80], "hours": [11, 19.5], "weekend_hours": [11, 21], '
    '"ages": [16, 70], "daylight": 1, "temp": [9, 40], "meets": {"fun": 0.9, "social": 0.7}, "base": 0.4, "trait": "social", "regulars": 0.012, '
    '"own_day": 1.5, "own_day_only": 1, "draws": 1.4}',
    # the poster by the stage: what's on (the dances, the band's Sunday, the evening walk), a minute or two on the way past
    '{"id": "read_notice", "places": ["notice_board"], "slots": ["stand"], "pose": "look", "minutes": [1, 4], "hours": [8, 21.5], "ages": [10, 200], '
    '"daylight": 1, "meets": {"mind": 0.35, "social": 0.25, "fun": 0.2}, "base": 0.05, "trait": "studious", "company": 0.3}',
]
IDS = [json.loads(r)["id"] for r in ROWS]


CLEAR = 0.8           # from any other spot on the square's paving (the crowd's rows stand right up to the poster)


def board_place(places):
    """Three spots 0.7 to 1.6 m in front of the poster, each CLEAR of the square's other spots (S-SQUARE-AUDIENCE's rows
    reach the poster) and of each other, turned to it; the nearest to the poster's middle first."""
    x, y = TP.POSTER[0], TP.POSTER[1]
    z = TP.SQUARE_Z
    taken = TP.taken_on_square([p for p in places if p["id"] != BOARD_ID])
    cands = []
    for i in range(-15, 16):
        for j in range(7, 17):
            cx, cy = x + 0.1 * i, y - 0.1 * j
            if TP.clear_of(cx, cy, taken, CLEAR):
                cands.append((abs(0.1 * i) + 0.3 * abs(0.1 * j - BOARD_OUT), round(cx, 2), round(cy, 2)))
    picked = []
    for _, cx, cy in sorted(cands):
        if TP.clear_of(cx, cy, picked, CLEAR):
            picked.append((cx, cy))
        if len(picked) == len(BOARD_SPOTS):
            break
    if len(picked) < 2:
        sys.exit("town_stops: only %d spots fit in front of the poster" % len(picked))
    slots = [OD([("kind", "stand"), ("yaw", round(math.degrees(math.atan2(y - cy, x - cx)), 1)), ("height", 0.0), ("pos", [cx, cy, z]), ("capacity", 1)])
             for cx, cy in picked]
    return OD([("id", BOARD_ID), ("kind", "notice_board"), ("pos", [x, round(y - BOARD_OUT, 2), z]), ("yaw", 90.0), ("island", 0), ("slots", slots)])


def put_rows(text):
    lines = text.split("\n")
    have = {a: next((i for i, l in enumerate(lines) if l.lstrip().startswith('{"id": "%s"' % a)), -1) for a in IDS}
    if all(i >= 0 for i in have.values()):
        for a, r in zip(IDS, ROWS):
            comma = "," if lines[have[a]].rstrip().endswith(",") else ""
            lines[have[a]] = "    " + r + comma
    else:
        lines = [l for l in lines if not any(l.lstrip().startswith('{"id": "%s"' % x) for x in IDS)]
        start = next(n for n, l in enumerate(lines) if l.startswith('  "activities": ['))
        end = next(n for n in range(start, len(lines)) if lines[n].startswith("  ]"))
        last = end - 1
        if not lines[last].rstrip().endswith(","):
            lines[last] = lines[last].rstrip() + ","
        lines[end:end] = ["    " + r + ("," if k + 1 < len(ROWS) else "") for k, r in enumerate(ROWS)]
    out = "\n".join(lines)
    json.loads(out)
    return out


def build():
    out = {}
    pd = TA.load(TA.PLACES)
    fresh = board_place(pd["places"])
    if any(p["id"] == BOARD_ID for p in pd["places"]):
        pd["places"] = [fresh if p["id"] == BOARD_ID else p for p in pd["places"]]
    else:
        pd["places"].append(fresh)
    out[TA.PLACES] = TA.dump(pd)
    out[TA.ACTIVITIES] = put_rows(open(TA.ACTIVITIES, encoding="utf-8").read())
    return out


def main():
    out = build()
    stale = [p for p, t in out.items() if open(p, encoding="utf-8").read() != t]
    if "--check" in sys.argv:
        for p in stale:
            print("town_stops: %s is not up to date (python3 tools/town/town_stops.py)" % os.path.relpath(p, ROOT))
        sys.exit(1 if stale else 0)
    for p in stale:
        with open(p, "w", encoding="utf-8") as f:
            f.write(out[p])
        print("wrote", os.path.relpath(p, ROOT))
    print("town_stops: %s, rows %s" % (BOARD_ID, ", ".join(IDS)))


if __name__ == "__main__":
    main()
