#!/usr/bin/env python3
"""The weekend fair's data against itself and against the code that reads it (docs/weekend_fair.md). Run from anywhere:
    python3 tools/funfairsim/check_fair_data.py        exit 1 on a problem (tools/funfairsim/run.sh data runs it)

Checked:
  the rides (Content/City/funfair.json): each a place of the town and a city thing whose act opens the ride ("open": "ride");
    every "open": "ride" act's thing has a ride; whole turns, a ramp within half the run; the cycle the same as the people's
    activity on that place (activities.json "cycle"), else the town's riders sit while the ride turns;
  the town's seats (town_places.json "seat"): on the ride's seats, never the hero's (seat 0, the boats' boat 0), each once,
    at the spot the game's ride puts that seat at rest (ALyudFunfair::SeatOf, ALyudFairRides::SeatTransform, worked out here
    the same way) within 2 cm, their height the ride's, the gate as their way on;
  the old fair's rides' numbers the engine hard-codes (the carousel's eight seats 3.2 m out and 1.18 m up);
  the shops: every good an item of LyudInventory.cpp, the ticket a ride asks for sold at the cash booth;
  the collections: every "collect" of an act, its game or a line a piece of its collection, every piece of wfair given by something,
    the rides' stamps (wfair_rides/<ride>, given by the code) the pieces of wfair_rides;
  the quest's targets, the developer teleports' places;
  the crew (townsfolk.json "wfair_job"): twelve, a job each, their place a city thing's plot with a staff slot of their role,
    Friday's setting up covering 17-20, Saturday's and Sunday's duty covering the open hours of StreetLifeModel.h;
  the activities: every "when" a condition of StreetLifeModel.h, their places' kinds in the town;
  the city things open on the days and hours the fair is open (Saturday 10-22, Sunday 10-21);
  the music: the loop and the bell made by tools/funfair_sounds.py and known to the soundscape.
"""
import json
import math
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
CONTENT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content")
SRC = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source", "Lyudmilovsk", "Private")

problems = []
oks = 0


def check(cond, what):
    global oks
    if cond:
        oks += 1
        print("  ok: " + what)
    else:
        problems.append(what)
        print("FAIL: " + what)


def load(*p):
    with open(os.path.join(*p), encoding="utf-8") as f:
        return json.load(f)


fair = load(CONTENT, "City", "funfair.json")
inter = load(CONTENT, "City", "interiors.json")
acts = {a["id"]: a for a in load(CONTENT, "PeopleData", "activities.json")["activities"]}
places = {p["id"]: p for p in load(CONTENT, "PeopleData", "town_places.json")["places"]}
folk = load(CONTENT, "PeopleData", "townsfolk.json")["people"]
xw = load(ROOT, "tools", "city", "content", "x_wfair.json")
things = {t["id"]: t for t in inter["things"]}
iacts = inter["acts"]

with open(os.path.join(SRC, "LyudInventory.cpp"), encoding="utf-8") as f:
    inv = f.read()
items = set(re.findall(r'\b(?:Drink|Good|FeedGood|Wear|Bait)\(TEXT\("(\w+)"\)', inv)) | set(re.findall(r'\.Id = TEXT\("(\w+)"\)', inv))
with open(os.path.join(SRC, "People", "StreetLifeModel.h"), encoding="utf-8") as f:
    street = f.read()
cond_names = set(re.findall(r'"(\w+)"', street[street.index("CondName"):street.index("CondIndex")]))


def rot(v, yaw):
    """FRotator(0, yaw, 0).RotateVector: Unreal's yaw about Z."""
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return (v[0] * c - v[1] * s, v[0] * s + v[1] * c, v[2])


def add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def rest_seat(r, n):
    """Where the game's ride puts seat n at rest (metres)."""
    at = tuple(r["at"])
    k = r["kind"]
    if k == "chain":
        # ALyudFunfair::SeatOf at rest: the hanging point Arm out at Top, the chain plumb
        psi = math.radians(r["yaw"] + 360.0 * (n % r["seats_n"]) / r["seats_n"])
        return add(at, (math.cos(psi) * r["arm"], math.sin(psi) * r["arm"], r["top"] - r["chain"]))
    if k == "boats":
        b = (n // 2) % r["boats"]
        sx = 1.0 if n % 2 else -1.0
        pivot = add(at, rot((0.0, (b - (r["boats"] - 1) * 0.5) * r["gap"], r["beam"]), r["yaw"]))
        return add(pivot, rot((sx * r["seat_off"], 0.0, -r["hang"]), r["yaw"]))
    if k == "carousel":
        # ALyudFairRides::SeatTransform: eight seats 3.2 m out, 1.18 m up (hard-coded there)
        a = math.radians(r["yaw"] + 45.0 * (n % 8))
        return add(at, (math.cos(a) * 3.2, math.sin(a) * 3.2, 1.18))
    if k == "wheel":
        # the gondola at the platform (straight down from the hub) and its two benches
        hub = add(at, (0.0, 0.0, r["hub"]))
        pivot = add(hub, (0.0, 0.0, -r["radius"]))
        sx = 1.0 if n & 2 else -1.0
        sy = 1.0 if n & 1 else -1.0
        return add(pivot, rot((sx * 0.4, sy * 0.25, -0.94), r["yaw"]))
    return None


def seat_count(r):
    k = r["kind"]
    if k == "chain":
        return len(r["seats"]) if isinstance(r.get("seats"), list) else r.get("seats", 0)
    if k == "boats":
        return r["boats"] * 2
    if k == "carousel":
        return 8
    if k == "wheel":
        return 4      # the platform's gondola: two benches of two
    return 0


def hero_seats(r):
    return {0, 1} if r["kind"] == "boats" else {0}


print("the weekend fair's data (docs/weekend_fair.md):")
check(fair.get("when") == "wfair_out" and fair.get("open") == "wfair_open" and fair.get("evening") == "wfair_eve",
      "funfair.json switches by wfair_out, wfair_open and wfair_eve")
check({fair["when"], fair["open"], fair["evening"]} <= cond_names, "... all conditions of StreetLifeModel.h")

ride_things = set()
ride_ids = []
for r in fair["rides"]:
    rid = r["id"]
    ride_ids.append(rid)
    r["seats_n"] = len(r["seats"]) if isinstance(r.get("seats"), list) else r.get("seats", 0)
    ride_things.add(r["thing"])
    pl = places.get(r["place"])
    th = things.get(r["thing"])
    check(pl is not None and th is not None, "%s: its place %s and its thing %s exist" % (rid, r["place"], r["thing"]))
    if pl is None or th is None:
        continue
    check(iacts.get(th["act"], {}).get("open") == "ride", "%s: its thing's act %s opens the ride" % (rid, th["act"]))
    check(r["when"] in cond_names, "%s: its condition %s is one of StreetLifeModel.h's" % (rid, r["when"]))
    run, stand, off = r["cycle"]
    if "turns" in r:
        check(run > 0 and stand > 0 and r["turns"] == int(r["turns"]) and r["turns"] >= 1 and 0 < r["ramp"] <= run / 2,
              "%s: a run of %g s, a stand of %g s, %g whole turns, a ramp of %g s" % (rid, run, stand, r["turns"], r["ramp"]))
    else:
        check(run > 0 and stand > 0 and r["kind"] == "boats", "%s: a run of %g s, a stand of %g s (the boats rock under an envelope)" % (rid, run, stand))
    # the people's activity on this place
    rows = [a for a in acts.values() if a.get("cycle") and any(pl["kind"] == k for k in a.get("places", []))]
    # (the town's riders, and a friend's seat beside the hero: wfair_with_*; all on the ride's own cycle)
    check(len(rows) >= 1 and all([float(x) for x in a["cycle"]] == [float(run), float(stand), float(off)] for a in rows),
          "%s: the people's activity %s turns with the same cycle %s" % (rid, rows[0]["id"] if rows else "-", r["cycle"]))
    if rows:
        check(rows[0].get("when") == r["when"], "%s: the people ride by the ride's condition (%s)" % (rid, rows[0].get("when")))
    seats = [s for s in pl["slots"] if s["kind"] == "ride_seat"]
    nums = [s.get("seat", -1) for s in seats]
    total = seat_count(r)
    check(len(nums) == len(set(nums)) and all(0 <= n < total for n in nums) and not (set(nums) & hero_seats(r)),
          "%s: the town's %d seats are seats of the ride (%d), each once, none the hero's" % (rid, len(nums), total))
    worst = 0.0
    for s in seats:
        want = rest_seat(r, s["seat"])
        worst = max(worst, math.dist(want, s["pos"]))
    check(worst < 0.02, "%s: the town sits down where the ride's seat is at rest (%.3f m at worst)" % (rid, worst))
    check(all(abs(s.get("height", -1) - r["seat_h"]) < 1e-6 for s in seats), "%s: the seats' height is the ride's (%g m)" % (rid, r["seat_h"]))
    check(all(math.dist(s.get("approach", (1e9, 0, 0)), r["gate"]) < 0.02 for s in seats), "%s: everyone gets on by the gate" % rid)
    if r.get("ticket"):
        sold = [k for k, sh in inter["shops"].items() if any(g["item"] == r["ticket"] for g in sh.get("goods", []))]
        check(r["ticket"] in items and sold, "%s: its ticket %s is an item, sold at %s" % (rid, r["ticket"], ", ".join(sold) or "nowhere"))
    else:
        check(r.get("price", 0) > 0, "%s: a fare of %s roubles" % (rid, r.get("price")))
for k, a in iacts.items():
    if a.get("open") == "ride":
        bad = [t for t, th in things.items() if th.get("act") == k and t not in ride_things]
        check(not bad, "the ride act %s opens a ride at each of its things (%s)" % (k, ", ".join(bad) or "all"))
car = next(r for r in fair["rides"] if r["kind"] == "carousel")
check(car.get("seats_n") == 8 and abs(car["seat_r"] - 3.2) < 1e-6 and abs(car["seat_z"] - 1.18) < 1e-6,
      "the carousel's numbers are the ones ALyudFairRides hard-codes (8 seats, 3.2 m, 1.18 m)")

# the shops and the things
wf_shops = {k: v for k, v in inter["shops"].items() if k.startswith("wfair_")}
check(len(wf_shops) == 6, "six shops of the fair (%d)" % len(wf_shops))
missing = sorted({g["item"] for sh in wf_shops.values() for g in sh["goods"]} - items)
check(not missing, "every good of the fair's shops is an item of LyudInventory.cpp (%s)" % (", ".join(missing) or "all"))
check(any(g["item"].startswith("candy_apple") for g in wf_shops.get("wfair_apple", {}).get("goods", [])), "candy apples are sold at the apple tent")
for tid, th in things.items():
    if not tid.startswith("P-WFAIR-"):
        continue
    if th.get("act") not in iacts:
        check(False, "%s: its act %s exists" % (tid, th.get("act")))
        continue
    shop = th.get("props", {}).get("shop")
    if shop:
        check(shop in inter["shops"] and inter["shops"][shop].get("role") == th["props"].get("role"),
              "%s: its shop %s is kept by its role %s" % (tid, shop, th["props"].get("role")))
    h, days = th.get("hours", [0, 24]), th.get("days", "mon-sun")
    if h != [0, 24]:
        check(days == "sat-sun" and h[0] <= 10 and h[1] >= 22, "%s: open while the fair is (%s %s)" % (tid, days, h))

# the collections
colls = inter["collections"]
given = {}
for k, a in iacts.items():
    for c in [a.get("collect"), a.get("game", {}).get("collect")] + [ln.get("collect") for ln in a.get("lines", []) if isinstance(ln, dict)]:
        if c and c.startswith("wfair"):
            given.setdefault(c, k)
bad = [c for c in given if c.split("/")[0] not in colls or c.split("/")[1] not in colls[c.split("/")[0]]["pieces"]]
check(not bad, "every collect of the fair's acts is a piece of its collection (%s)" % (", ".join(bad) or "all"))
nobody = [p for p in colls["wfair"]["pieces"] if "wfair/" + p not in given]
check(not nobody, "every piece of wfair is given by an act, a game or a line (%s)" % (", ".join(nobody) or "all"))
check(sorted(colls["wfair_rides"]["pieces"]) == sorted(ride_ids) and colls["wfair_rides"].get("by") == "code",
      "wfair_rides' pieces are the rides' stamps the code gives (%s)" % ", ".join(colls["wfair_rides"]["pieces"]))

# the quest and the developer's points
# (photographs: the fair's subjects of PhotoModel.cpp; asks: the topics' ids and their ".done" stages, tools/city/content/x_wfair.json)
PHOTO_FAIR = ("wfair_lights", "wfair_chain", "wfair_boats", "wfair_board")
ask_ids = {tp["id"] for rows in xw.get("topics", {}).values() for tp in rows}
for q in xw.get("quests", []):
    for st in q["stages"]:
        for o in st.get("objectives", []):
            ev, tg = o["event"], o["target"]
            ok = (ev == "do" and tg in iacts) or (ev == "have" and tg in items) or (ev == "photo" and tg in PHOTO_FAIR) or \
                 (ev == "ask" and tg in ask_ids) or \
                 (ev == "stamp" and tg.split("/")[0] in colls and tg.split("/")[1] in colls[tg.split("/")[0]]["pieces"])
            check(ok, "quest %s stage %s: %s %s exists" % (q["id"], st["id"], ev, tg))
    se = q.get("start_on", {})
    if se:
        check(se.get("target") in (ask_ids if se.get("event") == "ask" else iacts),
              "quest %s starts on %s %s, an act or a topic" % (q["id"], se.get("event"), se.get("target")))
tps = load(CONTENT, "Dev", "teleports", "wfair.json")["teleports"]
check(len(tps) >= 5 and all(t.get("group") == "wfair" for t in tps), "the developer's teleports of group wfair (%d)" % len(tps))

# the crew
crew = [p for p in folk if p.get("wfair_job")]
jobs = [p["wfair_job"] for p in crew]
check(len(crew) == 12 and len(set(jobs)) == 12, "twelve residents with a job each at the fair (%d, %d jobs)" % (len(crew), len(set(jobs))))
open_hours = {5: (10.0, 22.0), 6: (10.0, 21.0)}
for p in crew:
    d = [x for x in p.get("duties", []) if x.get("activity", "").startswith("wfair_")]
    setup = [x for x in d if x["activity"] == "wfair_set_up"]
    vend = [x for x in d if x["activity"] == "wfair_vend"]
    plc = places.get(d[0]["place"]) if d else None
    role = d[0].get("role") if d else None
    ok = plc is not None and any(s["kind"] == "staff" and s.get("tag") == role for s in plc["slots"]) and all(x["place"] == d[0]["place"] for x in d)
    ok = ok and len(setup) == 1 and setup[0]["days"] == [4] and setup[0]["hours"][0] <= 17 and setup[0]["hours"][1] >= 20
    for wd, (o, c) in open_hours.items():
        ok = ok and any(wd in x["days"] and x["hours"][0] <= o and x["hours"][1] >= c for x in vend)
    th = [t for t in things.values() if t["plot"] == (d[0]["place"] if d else "") and t.get("props", {}).get("role")]
    ok = ok and all(t["props"]["role"] == role for t in th)
    check(ok, "%s (%s at %s): a staff slot of the role, Friday 17-20 set-up, on duty Saturday 10-22 and Sunday 10-21" % (p["key"], p["wfair_job"], d[0]["place"] if d else "-"))

# the activities
kinds = {p["kind"] for p in places.values()}
for k, a in acts.items():
    if not (k.startswith("wfair_") or k.startswith("fair_ride_")):
        continue
    # (the crew's two activities have no condition: their duty runs by the clock, rain or shine)
    check((a.get("when") in cond_names or (a.get("when") is None and a.get("staff"))) and all(pk in kinds for pk in a.get("places", [])),
          "activity %s: its condition %s and its places %s exist" % (k, a.get("when"), a.get("places")))

# the music
with open(os.path.join(ROOT, "tools", "funfair_sounds.py"), encoding="utf-8") as f:
    snd = f.read()
with open(os.path.join(SRC, "Audio", "LyudSoundscape.cpp"), encoding="utf-8") as f:
    scape = f.read()
loop = fair["music"]["loop"]
check(loop in snd and "wfair_bell" in snd and '"%s"' % loop in scape.replace("TEXT(", "").replace(")", "") and "wfair_bell" in scape,
      "the music %s and the bell are made by funfair_sounds.py and known to the soundscape" % loop)

print("%d ok, %d problems" % (oks, len(problems)))
sys.exit(1 if problems else 0)
