#!/usr/bin/env python3
"""Slots that put two people inside one another: the data's share of what tools/peoplesim/run.sh spacing sees. Every pair
of distinct slots of the people sim's drawn places on one floor whose people would stand or sit nearer than a body (0.45 m),
and every slot whose approach (where one stands before sitting down) is within 0.4 m of another slot's seat.

Reads the places files as the sim's loaders do (PeopleSim.cpp: FWorld::LoadPlaces, LoadTownPlaces, LoadSpots):
  people_places.json  flats' slots (a sofa's "spots": one slot per sitter; a bed's spots: one slot, its sides),
                      places' slots + "staff", the club's seats (not "reachable": 0, not the hero's seat 10), vending,
                      the booth's owner, the hall chair
  town_places.json, ship_places.json   places' slots; a "shell" place's are all at its door (not drawn: skipped), a
                      "back": 1 slot is out of sight (skipped), a slot with no "pos" is at the door (skipped)
  winter_spots.json, yard_spots.json, sailing_spots.json   spots' slots (pos is the seat, the floor under it is pos - height;
                      default height 0.45); an "indoor" spot is a shell (skipped); "season": "summer" spots are not loaded
(counters.json has no slots: its lines are town_places.json's.) A bench for two given as one point (kind bench, capacity 2,
height > 0) seats its two 0.36 m either side of it along the bench (FWorld::SpotOf): counted as those two points. One floor:
the bodies' bottoms (floor + seat or berth height) within 1 m, so a bunk over a bunk is apart.

Not drawn, so skipped: slots whose place kind and slot kind only hidden or away activities use (activities.json,
ship_activities.json, weather_pull.json: FWorld::SlotFits matches by kind), and the places of HIDDEN.
Never at once, so not counted: two slots of one "owner", a ride's seats ("seat" >= 0: placed by the ride), one post two
roles hold (staff, same point, other tags). Told but not counted: two points of rounds and walks (place kinds whose drawn
activities all wander: walked through) and the pairs of KNOWN (each with why and what would mend it).

  python3 tools/peoplesim/check_slot_spacing.py [--verbose] [--bar N] [--data DIR]   (DIR: another checkout's PeopleData)
Exits 1 when more than --bar (default 0) pairs and approaches are counted. Stdlib only; check_town_data.py runs it.
"""
import json
import math
import re
import os
import sys
from collections import defaultdict

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DATA = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "PeopleData")

CLOSE = 0.45        # two bodies' middles nearer than this stand in each other
APPROACH = 0.40     # an approach point this near another slot's seat walks into its sitter
FLOOR = 1.0         # same floor: |dz| under this, between the bodies' bottoms (the floor + the seat's or the bunk's height)

# places whose people are never drawn though their kind's activities could be: by id, with why
HIDDEN = {
    "S-SHIP-SHORE": "the ship's people while not aboard (stay_gone: hidden, away); cruise_board's guest_platform is S-PIER-CRUISE",
}


class Slot:
    __slots__ = ("file", "place", "kind", "pos", "approach", "seated", "owner", "ride", "idx", "pt", "pkind", "body", "tag", "way")

    def __init__(self, file, place, kind, pos, approach, seated, owner="", ride=False, idx=0):
        self.file, self.place, self.kind = file, place, kind
        self.pos, self.approach, self.seated = pos, approach, seated
        self.owner, self.ride, self.idx = owner, ride, idx
        self.pt = 0     # which of a two-seat bench's points
        self.pkind = ""
        self.body = pos[2]  # the body's bottom: the floor + the seat's height
        self.tag = ""
        self.way = False    # a point on a round or a walk (every activity there wanders): walked through


def load_activities():
    """(place kind, slot kind or None) -> the poses of the activities done there (activities.json, ship_activities.json,
    weather_pull.json's own): FWorld::SlotFits matches a place by its kind and a slot by its kind (no "slots": any)."""
    acts = []
    for name in ("activities.json", "ship_activities.json", "weather_pull.json"):
        p = os.path.join(DATA, name)
        if os.path.exists(p):
            j = json.load(open(p))
            acts += j.get("activities", []) if isinstance(j, dict) else j
    return acts


def drawn_kinds(acts):
    """The (place kind, slot kind) pairs where somebody is drawn, those where only hidden or away activities go, and the
    place kinds whose drawn activities all wander (a round, a walk: their slots are points on the way, walked through)."""
    shown, hidden, still = set(), set(), set()
    wander = set()
    for a in acts:
        vis = (a.get("pose") or "stand") != "hidden" and not a.get("away")
        for pk in a.get("places", []):
            pk = "flat" if pk == "home" else pk
            for sk in (a.get("slots") or [None]):
                (shown if vis else hidden).add((pk, sk))
            if vis:
                (wander if a.get("wander") else still).add(pk)
    return shown, hidden, wander - still


def is_drawn(sl, shown, hidden):
    for key in ((sl.pkind, sl.kind), (sl.pkind, None)):
        if key in shown:
            return True
    return not ((sl.pkind, sl.kind) in hidden or (sl.pkind, None) in hidden)


# pairs known and left, by (file, place, the other's place or None for the same, kinds "a+b" sorted or None, nearest at
# least): why, and what would mend it. Told, not counted (the bar is over the rest: anything new fails)
KNOWN = [
    ("people_places.json", r"(Novikova|Maksimova)\d", None, "kitchen_seat+kitchen_seat", 0.42,
     "the Academgorodok kitchens' chairs round a small table's corner, 0.44-0.45 m: the furniture's (blender/academgorodok "
     "furniture.py, then people_map.py on the Mac)"),
    ("town_places.json", r"S-STAGE", r"P-PROM-BAND", "staff+stand", 0.0,
     "the Sunday band plays on the stage's own spots (town_promenade.py BAND_SPOTS); the festival's performers are there "
     "only on a holiday's concert"),
    ("town_places.json", r"P-SANATORIUM-BENCHES", r"P-SANATORIUM-PUMP", "bench+cure_seat", 0.0,
     "one lobby bench, two places: the seeded town's bench place (town_life.py, made once) and the cure's seats on it "
     "(town_activities.py SAN_PUMP)"),
    ("town_places.json", r"W\d-D\d+$", None, None, 0.0,
     "an open wall flat with fewer seats in its home's export than its slots (wall_flats.py keeps the slots' number for the "
     "sim's indices): a seat more in blender/city/buildings/wall_flat.py (and its furniture) mends it"),
    ("ship_places.json", r"P-SHIP-DECK", None, "exercise+games", 0.0,
     "the morning's exercise and the afternoon's deck games on the export's own spots (blender/export/city/motor_ship.json)"),
    ("ship_places.json", r"P-SHIP-DECK", r"P-SHIP-ROUND", None, 0.0,
     "the watch's round passes the deck's spots (one walker; cruise_people.py)"),
    ("ship_places.json", r"P-SHIP-DECK", None, "rail+walk_spot", 0.0, "the export's rail and walk spots on the boat deck"),
    ("sailing_spots.json", r"S-SAIL-SCHOOL", None, "sail_bosun_park+staff", 0.0,
     "the bosun's own two duties at his place in the park (one person)"),
    ("sailing_spots.json", r"S-SAIL-SCHOOL", None, "sail_lawn+sail_trestle", 0.0,
     "the fitting-out's paint trestles (April, out of season: sailing.json timetable fitout) on the shore lesson's lawn spots "
     "(in season): never used at once"),
    ("town_places.json", r"S-KERB-26|S-BEACH-STONES", r"S-SAIL-", None, 0.0,
     "a town bench or stone by the sailing school's spectators' or pupils' spots (sailing_people.py)"),
    ("town_places.json", r"P-LIBRARY", r"P-LIBRARY-CLEAN", "chore+mop", 0.0,
     "the night cleaner's round (after closing, town_night.py) by a day chore's spot"),
    ("town_places.json", r"P-WFAIR", r"P-WFAIR-TEA", None, 0.0, "the fair's lane spots by the tea tent's line's end (weekend_fair.py)"),
]
KNOWN_APPROACHES = [
    ("town_places.json", r"P-HALL-CHOIR", "the choir's rows: a singer comes to an inner chair past the row's seats"),
    ("people_places.json", r"north_tent_\d", "a tent's bed and its sitting place are the one mat (people_map.py build_north)"),
]


def known(a, b, d):

    kinds = "+".join(sorted((a.kind, b.kind)))
    for f, pa, pb, k, at_least, _why in KNOWN:
        if a.file != f or (k and k != kinds) or d < at_least:
            continue
        for x, y in ((a, b), (b, a)):
            if re.match(pa, x.place) and (re.match(pb, y.place) if pb else y.place == x.place):
                return True
    return False


def known_approach(a):

    return any(a.file == f and re.match(p, a.place) for f, p, _w in KNOWN_APPROACHES)


def vec(v):
    return (float(v[0]), float(v[1]), float(v[2]) if len(v) > 2 else 0.0)


def bench_points(pos, yaw):
    a = math.radians(yaw)
    ax, ay = -math.sin(a) * 0.36, math.cos(a) * 0.36
    return [(pos[0] - ax, pos[1] - ay, pos[2]), (pos[0] + ax, pos[1] + ay, pos[2])]


def add(out, file, place, s, pos, approach, height, yaw, kind, owner="", place_kind="", indoor=False):
    """One slot as the sim makes it; a two-seat bench becomes its two sitters' points."""
    cap = max(1, int(s.get("capacity", 1) or 1))
    ride = int(s.get("seat", -1) if s.get("seat") is not None else -1) >= 0
    seated = height > 0.0
    if cap == 2 and kind == "bench" and height > 0.0:
        for k, p in enumerate(bench_points(pos, yaw)):
            sl = Slot(file, place, kind, p, None, True, owner, ride, len(out))
            sl.pt = k + 1
            sl.pkind = place_kind
            sl.body = p[2] + height
            out.append(sl)
        return
    if approach is not None and dist2(approach, pos) < 1e-4:
        approach = None
    sl = Slot(file, place, kind, pos, approach, seated, owner, ride, len(out))
    sl.tag = s.get("tag", "") or ""
    sl.pkind = place_kind
    sl.body = pos[2] + height
    out.append(sl)


def dist2(a, b):
    return (a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2


def load_people_places(path, out):
    f = os.path.basename(path)
    j = json.load(open(path))

    def slot(place_id, s, default_kind, indoor, place_kind):
        kind = s.get("kind") or default_kind
        pos = vec(s["pos"])
        height = float(s.get("height", 0.0) or 0.0)
        yaw = float(s.get("yaw", 0.0) or 0.0)
        app = vec(s["approach"]) if s.get("approach") is not None else None
        if app is None and not indoor and height > 0 and place_kind in ("bench", "fountain"):
            a = math.radians(yaw)
            app = (pos[0] + math.cos(a) * 0.3, pos[1] + math.sin(a) * 0.3, pos[2])
        spots = s.get("spots") or []
        if kind == "bed":
            add(out, f, place_id, s, pos, app, height, yaw, kind, place_kind=place_kind, indoor=indoor)
            return
        if len(spots) > 1:
            for sp in spots:
                p = vec(sp)
                a = None
                if app is not None and not indoor:
                    a = (p[0] + app[0] - pos[0], p[1] + app[1] - pos[1], p[2] + app[2] - pos[2])
                elif app is not None:
                    a = app
                one = dict(s)
                one["capacity"] = 1
                add(out, f, place_id, one, p, a, height, yaw, kind, place_kind=place_kind, indoor=indoor)
            return
        add(out, f, place_id, s, pos, app, height, yaw, kind, place_kind=place_kind, indoor=indoor)

    for fl in j.get("flats", []):
        for s in fl.get("slots", []):
            slot(fl["id"], s, "sofa", True, "flat")
    for p in j.get("places", []):
        indoor = bool(p.get("path"))
        for s in p.get("slots", []):
            slot(p["id"], s, "stand", indoor, p.get("kind", ""))
        if p.get("staff"):
            slot(p["id"], p["staff"], "staff", indoor, p.get("kind", ""))
    c = j.get("club")
    if c:
        for s in c.get("seats", []):
            if "reachable" in s and float(s["reachable"]) <= 0:
                continue
            if str(s.get("index")) == "10":
                continue
            slot("club", s, "club_seat", True, "club")
        for s in c.get("vending", []):
            slot("club", s, "vending", True, "club")
        if (c.get("booth") or {}).get("owner"):
            slot("club", c["booth"]["owner"], "booth", True, "club")
        if c.get("hall_chair"):
            slot("club", c["hall_chair"], "chair", True, "club")


def load_town_places(path, out, seen):
    f = os.path.basename(path)
    j = json.load(open(path))
    for p in j.get("places", []):
        pid = p.get("id", "")
        if not pid or pid in seen:
            continue
        seen.add(pid)
        if float(p.get("shell", 0) or 0) > 0:
            continue
        for s in p.get("slots", []):
            if float(s.get("back", 0) or 0) > 0:
                continue
            if s.get("pos") is None:
                continue        # at the door: walked to, not stood at for long
            kind = s.get("kind") or "stand"
            pos = vec(s["pos"])
            height = float(s.get("height", 0.0) or 0.0)
            yaw = float(s["yaw"]) if "yaw" in s else float(p.get("yaw", 0.0) or 0.0)
            app = vec(s["approach"]) if s.get("approach") is not None else None
            if app is None and height > 0 and p.get("kind") in ("bench", "fountain") and not p.get("path"):
                a = math.radians(yaw)
                app = (pos[0] + math.cos(a) * 0.3, pos[1] + math.sin(a) * 0.3, pos[2])
            add(out, f, pid, s, pos, app, height, yaw, kind, owner=s.get("owner", "") or "", place_kind=p.get("kind", ""))


def load_spots(path, out, seen):
    f = os.path.basename(path)
    j = json.load(open(path))
    for v in j.get("spots", []):
        pid = v.get("id", "")
        if not pid or pid in seen or v.get("season") == "summer":
            continue
        seen.add(pid)
        if float(v.get("indoor", 0) or 0) > 0:
            continue
        for s in v.get("slots", []):
            kind = s.get("kind") or "bench"
            height = float(s["height"]) if "height" in s else 0.45
            p = vec(s["pos"])
            pos = (p[0], p[1], p[2] - height)
            yaw = float(s["yaw"]) if "yaw" in s else float(v.get("yaw", 0.0) or 0.0)
            add(out, f, pid, s, pos, None, height, yaw, kind, place_kind=v.get("kind", ""))


def excluded(a, b):
    if a.owner and a.owner == b.owner:
        return True         # one keeper's (an allotment bed's, a cabin's)
    if a.ride or b.ride:
        return True         # carried by a ride, placed by it
    if a.kind == b.kind == "staff" and a.file == b.file and a.place == b.place and a.tag != b.tag and dist2(a.pos, b.pos) < 1e-4:
        return True         # one post two roles hold (the clerk's desk by day, the guard's by night: town_rooms.py shared_posts)
    return False


def scan(slots):
    grid = defaultdict(list)
    for s in slots:
        grid[(math.floor(s.pos[0]), math.floor(s.pos[1]))].append(s)
    pairs, approaches = [], []
    for s in slots:
        cx, cy = math.floor(s.pos[0]), math.floor(s.pos[1])
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for t in grid.get((cx + dx, cy + dy), ()):
                    if t.idx <= s.idx or abs(t.body - s.body) >= FLOOR:
                        continue
                    d = math.sqrt(dist2(s.pos, t.pos))
                    if d < CLOSE and not excluded(s, t):
                        pairs.append((d, s, t))
        if s.approach is not None:
            ax, ay = math.floor(s.approach[0]), math.floor(s.approach[1])
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    for t in grid.get((ax + dx, ay + dy), ()):
                        if t is s or not t.seated or abs(t.body - s.approach[2]) >= FLOOR or excluded(s, t):
                            continue
                        if t.file == s.file and t.place == s.place and t.pt and s.pt:
                            continue
                        d = math.sqrt(dist2(s.approach, t.pos))
                        if d < APPROACH:
                            approaches.append((d, s, t))
    return pairs, approaches


def label(s):
    return "%s %s" % (s.place, s.kind)


def main(argv):
    verbose = "--verbose" in argv
    global DATA
    bar = 0
    if "--bar" in argv:
        bar = int(argv[argv.index("--bar") + 1])
    if "--data" in argv:
        DATA = argv[argv.index("--data") + 1]
    slots = []
    pp = os.path.join(DATA, "people_places.json")
    if os.path.exists(pp):
        load_people_places(pp, slots)
    seen = set()
    for name in ("town_places.json",):
        p = os.path.join(DATA, name)
        if os.path.exists(p):
            load_town_places(p, slots, seen)
    for name in ("winter_spots.json", "yard_spots.json", "sailing_spots.json"):
        p = os.path.join(DATA, name)
        if os.path.exists(p):
            load_spots(p, slots, seen)
    p = os.path.join(DATA, "ship_places.json")
    if os.path.exists(p):
        load_town_places(p, slots, seen)
    shown, hidden, wander = drawn_kinds(load_activities())
    slots = [s for s in slots if is_drawn(s, shown, hidden) and s.place not in HIDDEN]
    for i, s in enumerate(slots):
        s.idx = i
        s.way = s.pkind in wander
    pairs, approaches = scan(slots)
    # two points of rounds and walks (the milk round's door and the post round's, a patrol's way out and back) are passed
    # through, not stood at together for long: told, not counted (the sim's own check, run.sh spacing, sees the walkers)
    ways = [p for p in pairs if p[1].way and p[2].way]
    pairs = [p for p in pairs if not (p[1].way and p[2].way)]
    told = [p for p in pairs if known(p[1], p[2], p[0])] + [("approach", a.place, b.place) for _d, a, b in approaches if known_approach(a)]
    pairs = [p for p in pairs if not known(p[1], p[2], p[0])]
    approaches = [x for x in approaches if not known_approach(x[1])]

    by = defaultdict(list)
    for d, a, b in pairs:
        key = (a.file, a.place if a.place == b.place else a.place + "|" + b.place,
               "+".join(sorted((a.kind, b.kind))))
        by[key].append((d, a, b))
    files = defaultdict(int)
    for (f, _, _), v in by.items():
        files[f] += len(v)
    print("slot spacing: %d slots, %d pairs nearer than %.2f m, %d approaches on a seat" % (
        len(slots), len(pairs), CLOSE, len(approaches)))
    for f in sorted(files):
        print("  %-20s %5d pairs" % (f, files[f]))
    kinds = defaultdict(int)
    for (f, _, k), v in by.items():
        kinds[(f, k)] += len(v)
    for (f, k), n in sorted(kinds.items(), key=lambda kv: -kv[1]):
        print("    %-20s %-32s %4d" % (f, k, n))
    for key in sorted(by, key=lambda k: -len(by[k]))[: None if verbose else 25]:
        v = by[key]
        d, a, b = min(v, key=lambda x: x[0])
        print("  %-20s %-40s %-28s %3d (nearest %.2f m: [%.2f, %.2f] [%.2f, %.2f])" % (
            key[0], key[1][:40], key[2], len(v), d, a.pos[0], a.pos[1], b.pos[0], b.pos[1]))
    if ways:
        wb = defaultdict(list)
        for d, a, b in ways:
            wb[(a.file, a.place if a.place == b.place else a.place + "|" + b.place)].append(d)
        print("points of rounds and walks on one another (walked through; not counted): %d" % len(ways))
        for key in sorted(wb, key=lambda k: -len(wb[k]))[: None if verbose else 8]:
            print("  %-20s %-40s %3d (nearest %.2f m)" % (key[0], key[1][:40], len(wb[key]), min(wb[key])))
    if approaches:
        ab = defaultdict(list)
        for d, a, b in approaches:
            ab[(a.file, a.place, a.kind + "->" + b.kind)].append(d)
        print("approaches on another slot's seat:")
        for key in sorted(ab, key=lambda k: -len(ab[k]))[: None if verbose else 25]:
            print("  %-20s %-40s %-28s %3d (nearest %.2f m)" % (key[0], key[1][:40], key[2], len(ab[key]), min(ab[key])))
    if told:
        kb = defaultdict(int)
        for t in told:
            kb[(t[1].file, t[1].place, t[2].place) if t[0] != "approach" else ("approach", t[1], t[2])] += 1
        print("known and left (KNOWN in this file, with why; not counted): %d" % len(told))
        for key in sorted(kb, key=lambda k: -kb[k])[: None if verbose else 12]:
            print("  %-20s %-30s %-30s %3d" % (key[0], key[1][:30], key[2][:30], kb[key]))
    bad = len(pairs) + len(approaches)
    print("slot spacing: %s (%d over a bar of %d)" % ("ok" if bad <= bar else "FAIL", bad, bar))
    return 0 if bad <= bar else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
