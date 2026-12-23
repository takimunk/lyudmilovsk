#!/usr/bin/env python3
"""The first three game days played by ONE WHO WANDERS (docs/audits/first_days_wander_1222.md, BRIEF Round 16).

After the club he ignores the journal and walks wherever looks interesting: along the paths, into open buildings, to
whoever is near, pressing E on whatever offers itself. The walk is driven over the game's own data, read fresh each run:

    Content/City/city_plan.json, Content/City/interiors.json   places, buildings, their things (E prompts), hours, lines
    Content/UI/map.json, Content/UI/quests.json                 map markers, the quests a walk starts (visit/reach/talk)
    Content/PeopleData/people.json, people_places.json          the story's people: who is where at which hour
    Content/Dialogue/npc_dialogue.txt, town_barks.txt           what they say; the townsfolk's lines and the talk answers
    Content/Localization/**/strings_en.json                     the words a pointer is looked for in (en; ru/ja mirror it)

What it reports, per game hour: where he is, what is open around him, who there is to talk to, idle stretches (more than
a game hour with nothing open and nobody to talk to), the E prompts that compete at each stop (within 3 m; and the ones
the game's own pick, CityThingsModel.h Score1, cannot tell apart when he aims at one), and DISCOVERABILITY: for every
activity of the first days, the things he met in three days that point at it (a board line, a bark or a talk answer, a
story person's line, a map marker, a quest he was given, a shop's shelf) and whether he walked into it himself.

    python3 tools/firstdays/wander.py            the walk and the report (markdown)
    python3 tools/firstdays/wander.py --check    the asserts only (exit 1 on a failure): every first-days activity is
                                                 pointed at by something met in three days; no stop crowds more than
                                                 CROWD_MAX prompts in one aim unless allow-listed (wander_allow.json)
    python3 tools/firstdays/wander.py --log      the walk stop by stop

The shared three-day driver (tools/firstdays/firstdays.py, branch interact-1222-r16p) can run this player through its
strategy hook: `strategy()` returns an object with `next_stop(state)`; when it is absent the walk below drives itself.
Stdlib only, deterministic (no randomness: the wanderer's "whatever looks interesting" is a fixed scoring).
"""
import collections
import glob
import json
import math
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
CONTENT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content")
HERE = os.path.dirname(os.path.abspath(__file__))
ALLOW = os.path.join(HERE, "wander_allow.json")

# ---------------------------------------------------------------------------------------------------------------- the clock
# UGameCalendar: the game starts 2026-10-20 16:00, a Tuesday; three days are Tue, Wed, Thu (the weekend fair is shut).
START_DAY = 1
DAYS = ("tue", "wed", "thu")
MONTH = 10
WEEKDAY_INDEX = {"mon": 0, "tue": 1, "wed": 2, "thu": 3, "fri": 4, "sat": 5, "sun": 6}
END_MIN = 3 * 24 * 60 - 16 * 60   # from day 1 16:00 to the end of day 3 (24:00)

WALK_MS = 1.35            # a wanderer's pace (m/s), with a detour factor on straight lines
DETOUR = 1.3
CABLE_MS = 5.0            # a cable cabin (m/s), with a wait at the station
CABLE_WAIT_MIN = 4.0
SLEEP_FROM, WAKE_AT = 23.5, 8.0   # he walks back to the club's room and sleeps
CROWD_RADIUS_CM = 300.0
CROWD_MAX = 4             # prompts the game's pick cannot tell apart in one aim (Score1 passes) before a stop is flagged
PICK_REACH_CM = 260.0     # LyudCityThingsImpl::Reach
USE_PER_VISIT = 14        # things a wanderer presses E on in one visit of a building


def T(minutes):
    """Absolute minutes from day 1 00:00 -> (day 1..3, hour float)."""
    return 1 + int(minutes // 1440), (minutes % 1440) / 60.0


def clock(minutes):
    d, h = T(minutes)
    return "d%d %02d:%02d" % (d, int(h), int(round((h - int(h)) * 60)) % 60)


def hour_in(h, span):
    """[from, to] hours, over midnight when from > to (the data's convention)."""
    a, b = span
    if a == b:
        return True
    return a <= h < b if a < b else (h >= a or h < b)


def days_ok(spec, day):
    if not spec or spec in ("mon-sun", "all"):
        return True
    wd = WEEKDAY_INDEX[DAYS[day - 1]]
    for part in spec.split(","):
        part = part.strip()
        if "-" in part:
            a, b = (WEEKDAY_INDEX[x] for x in part.split("-"))
            if (a <= wd <= b) if a <= b else (wd >= a or wd <= b):
                return True
        elif part in WEEKDAY_INDEX and WEEKDAY_INDEX[part] == wd:
            return True
    return False


# ---------------------------------------------------------------------------------------------------------------- the data
def load_json(*p):
    with open(os.path.join(CONTENT, *p), encoding="utf-8") as f:
        return json.load(f)


def load_strings(lang="en"):
    S = {}
    for f in sorted(glob.glob(os.path.join(CONTENT, "Localization", "**", "strings_%s.json" % lang), recursive=True)):
        with open(f, encoding="utf-8") as fh:
            d = json.load(fh)
        if isinstance(d, dict):
            for k, v in d.items():
                if isinstance(v, str):
                    S.setdefault(k, v)
    return S


def parse_sets(path):
    """town_barks.txt / npc_dialogue.txt style: [name] then key = value lines; repeated keys are kept in order."""
    sets, cur = [], None
    with open(path, encoding="utf-8") as f:
        for raw in f:
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            m = re.match(r"^\[(\w[\w.-]*)\]$", line)
            if m:
                cur = {"name": m.group(1), "kv": []}
                sets.append(cur)
                continue
            if cur is None or "=" not in line:
                continue
            k, v = line.split("=", 1)
            cur["kv"].append((k.strip(), v.strip()))
    return sets


def expand_keys(v):
    """'town.granny.1..8' and 'a | b | c' -> line keys (with 'line.')."""
    out = []
    for part in v.split("|"):
        part = part.strip()
        m = re.match(r"^(.*)\.(\d+)\.\.(\d+)$", part)
        if m:
            out += ["line.%s.%d" % (m.group(1), i) for i in range(int(m.group(2)), int(m.group(3)) + 1)]
        elif part:
            out.append("line." + part)
    return out


class World:
    def __init__(self):
        self.S = load_strings("en")
        self.plan = load_json("City", "city_plan.json")
        self.ints = load_json("City", "interiors.json")
        self.map = load_json("UI", "map.json")
        self.quests = load_json("UI", "quests.json")["quests"]
        self.people = load_json("PeopleData", "people.json")["people"]
        self.pplaces = {p["id"]: p for p in load_json("PeopleData", "people_places.json")["places"]}
        self.acts_people = {a["id"]: a for a in load_json("PeopleData", "activities.json")["activities"]}
        self.barks = parse_sets(os.path.join(CONTENT, "Dialogue", "town_barks.txt"))
        self.dialogue = {s["name"]: s["kv"] for s in parse_sets(os.path.join(CONTENT, "Dialogue", "npc_dialogue.txt"))}
        self._plots()
        self._pois()

    # every plot (a town building, a promenade unit, an extra place) with its things, its centre and its open hours
    def _plots(self):
        P = collections.OrderedDict()
        for t in self.ints["things"]:
            P.setdefault(t["plot"], []).append(t)
        names = {}
        for p in self.plan["plots"] + self.plan["promenade_units"]:
            names[p["id"]] = (p.get("name_en") or p["id"], p.get("kind", ""))
        self.plots = {}
        for pid, things in P.items():
            xs = [t["ue"][0] / 100.0 for t in things]
            ys = [t["ue"][1] / 100.0 for t in things]
            name, kind = names.get(pid, (pid, ""))
            self.plots[pid] = {"id": pid, "name": name, "kind": kind, "x": sum(xs) / len(xs), "y": sum(ys) / len(ys),
                               "things": things}

    def plot_open(self, pid, day, h):
        """Open when any of its things is in hours on that weekday (a closed thing's act is a 'closed' look)."""
        return any(hour_in(h, t["hours"]) and days_ok(t.get("days"), day) for t in self.plots[pid]["things"])

    def _pois(self):
        """What a wanderer can see from afar and walk to: buildings, map places, the town's spots, machines, stations."""
        pois = []
        skip_plots = ("P-SHIP", "P-FARLIGHT")            # out at sea: the cruise, not the first days on foot
        for pid, p in self.plots.items():
            if pid in skip_plots or pid == "P-HOME" or pid.startswith("P-WFAIR-") or pid.startswith("W2-") \
                    or pid.startswith("W3-") or pid.startswith("W4-") or pid.startswith("W5-"):
                continue                                    # the fair's stalls (weekends), private wall flats
            pois.append({"id": pid, "kind": "plot", "x": p["x"], "y": p["y"], "name": p["name"]})
        for p in self.plan["plots"]:
            # a building of the plan whose inside is its own system, not interiors things (the Amber restaurant, the
            # square): a wanderer walks in while its staff are on, so it is a stop with its hours
            if p["id"] not in self.plots and p["id"] not in skip_plots and p.get("staff"):
                pois.append({"id": p["id"], "kind": "plan", "x": p["map"][0], "y": p["map"][1], "name": p.get("name_en", p["id"]),
                             "staff": p["staff"]})
        for m in self.map["places"]:
            if m["kind"] in ("land", "water") or m["id"] in ("club",):
                continue
            pois.append({"id": "map:" + m["id"], "kind": "place", "x": m["x"], "y": m["y"], "r": m["r"],
                         "name": self.S.get("place.%s.name" % m["id"], m["id"])})
        for s in self.plan["spots"]:
            if s["kind"] == "bench":
                continue
            pois.append({"id": s["id"], "kind": "spot", "spot": s["kind"], "x": s["map"][0], "y": s["map"][1],
                         "name": s.get("name_en", s["id"])})
        for s in self.plan["street_machines"]:
            pois.append({"id": s["id"], "kind": "machine", "x": s["map"][0], "y": s["map"][1], "name": s.get("name_en")})
        for pp in ("academ_square", "gastronom", "diner", "cheese_tent", "corn_stall", "rail_beach", "lab2_gate",
                   "spur_lookout", "library"):
            q = self.pplaces[pp]
            pos = q.get("pos") or q.get("door")
            pois.append({"id": "pp:" + pp, "kind": "people_place", "x": pos[0], "y": pos[1], "name": pp})
        self.pois = pois
        self.stations = {"upper": (-15.0, 132.0), "lower": (-246.0, 528.0), "zenit": (-470.0, 905.0),
                         "amber": (95.0, 640.0)}

    def travel_min(self, a, b):
        walk = DETOUR * math.dist(a, b) / WALK_MS / 60.0
        best, via = walk, None
        for s1, p1 in self.stations.items():
            w1 = DETOUR * math.dist(a, p1) / WALK_MS / 60.0
            if w1 >= best:
                continue
            for s2, p2 in self.stations.items():
                if s1 == s2:
                    continue
                t = w1 + CABLE_WAIT_MIN + math.dist(p1, p2) / CABLE_MS / 60.0 + DETOUR * math.dist(p2, b) / WALK_MS / 60.0
                if t < best:
                    best, via = t, (s1, s2)
        return best, via


# ---------------------------------------------------------------------------------------------------------------- who is where
CLUB_POS = (-2.0, -100.0)
# who he stops for a word, in turn (roughly the town's mix: townsfolk.json): kids are shy until met twice
TALK_AGES = ("adult", "elder", "adult", "teen", "adult", "elder", "adult", "kid", "adult", "elder")
RAIL_HALT = (126.5, -29.1)
HOBBIES = ("fish_shore", "coffee", "read_library", "fair_visit", "play_piano", "stroll", "sea_air", "eat_out", "sit_bench",
           "night_walk", "play_club", "swim_look", "watch_sunrise")   # tools/townchat/content.py HOBBIES    # people_places rail_beach
DOOR_POS = (-1.9, 13.4)       # he leaves the club by its door (map place club_door)
DUTY_AT = {   # the story's people on a duty: the people_places spot (or map metres) where the hero can talk to them
    "work_booth": CLUB_POS, "play_club": CLUB_POS, "watch_door": (-1.9, 13.4),
    "work_lab": "lab2_gate", "yard_evening": "academ_square", "work_shop": "gastronom", "work_cheese": "cheese_tent",
    "work_corn": "corn_stall", "work_diner": "diner", "mend_nets": (118.4, 247.0), "birdwatch_yard": "academ_square",
    "sketch_yard": "academ_square", "feed_cats": "academ_square", "feed_cats_late": "academ_square",
    "work_library": "library", "lens_polish": (105.0, -426.0), "weather_obs_8": (105.0, -426.0),
    "weather_obs_14": (105.0, -426.0), "weather_obs_20": (105.0, -426.0), "lamp_watch": (105.0, -426.0),
}
CLUB_REGULARS = ("owner", "clerk", "streamer", "kid_boy", "kid_girl", "guy_a", "guy_b", "girl_a", "girl_b", "nao")


def person_at(w, p, day, h):
    """(x, y, activity) where a story person can be met now, or None (asleep, away, at home, out of reach)."""
    wake, bed = p.get("wake", 7), p.get("bed", 23)
    if not hour_in(h, (wake, bed)):
        return None
    wd = WEEKDAY_INDEX[DAYS[day - 1]]
    for du in p.get("duties", []):
        if du.get("days") is not None and wd not in du["days"]:
            continue
        if hour_in(h, du["hours"]):
            at = DUTY_AT.get(du["activity"])
            if at is None:
                return None                     # away (work_away, school, work_sea, the north): not met
            if isinstance(at, str):
                q = w.pplaces[at]
                at = tuple((q.get("pos") or q.get("door"))[:2])
            return at[0], at[1], du["activity"]
    if p["key"] in CLUB_REGULARS and hour_in(h, (15, 24)):
        return CLUB_POS[0], CLUB_POS[1], "play_club"   # the regulars come up to the club after work/school
    return None


# ---------------------------------------------------------------------------------------------------------------- barks
SKIP_BARK_KEYS = {"festival", "phase", "bond", "heard_of", "gather", "today", "met", "need", "has", "chrono"}
BARK_AT_KINDS = {   # what kind of place a stop is, in the barks' `at` / activities' `places` words
    "plot": lambda w, poi: {w.plots[poi["id"]]["kind"], "indoors"} | ({"shop_front"} if w.plots[poi["id"]]["kind"] in ("shop", "kiosk", "cafe") else set()),
    "spot": lambda w, poi: {poi["spot"], "outdoors"} | ({"town_square", "square"} if poi["spot"] in ("square", "fountain") else set()),
    "machine": lambda w, poi: {"promenade", "outdoors"},
    "plan": lambda w, poi: {"restaurant", "indoors"},
    "people_place": lambda w, poi: {"outdoors", "bench", "yard_bench", "square"} if "academ" in poi["id"] else {"outdoors"},
    "place": lambda w, poi: {"outdoors"} | ({"beach"} if "beach" in poi["id"] else set()) | ({"promenade"} if "promenade" in poi["id"] else set())
                            | ({"pier"} if "pier" in poi["id"] else set()),
}


def sun_of(h):
    return "night" if (h < 6.5 or h >= 18.5) else ("low" if (h < 8 or h >= 17.5) else "day")


def bark_eligible(w, kv, kinds, day, h, talk_event=None, age=None):
    """Can this set be said near the hero at a stop of these kinds now? (October, a dry autumn day, no festival). In a
    talk the speaker is one person: `age` (kid, teen, adult, elder) and a job condition must fit them."""
    d = collections.defaultdict(list)
    for k, v in kv:
        d[k].append(v)
    if any(k in SKIP_BARK_KEYS for k in d):
        return False
    if age is not None and "age" in d and age not in d["age"][0].split():
        return False
    if age is not None and "job" in d:
        return False                      # a job's answer: only that job's people (tc_work_*): not a pointer to count on
    if "on" in d:
        if talk_event is None or talk_event not in " ".join(d["on"]).split():
            return False
    elif talk_event is not None:
        return False
    if "months" in d:
        ok = False
        for rng in d["months"][0].split():
            a, b = (int(x) for x in (rng.split("-") if "-" in rng else (rng, rng)))
            ok = ok or ((a <= MONTH <= b) if a <= b else (MONTH >= a or MONTH <= b))
        if not ok:
            return False
    if "weekday" in d and DAYS[day - 1] not in d["weekday"][0].split():
        return False
    if "hours" in d:
        ok = False
        for rng in d["hours"][0].split():
            # a single number is that hour alone (6 = 6:00 to 6:59), as the game's FRanges reads it (TownBarks.h)
            a, b = (float(x) for x in (rng.split("-") if "-" in rng else (rng, float(rng) + 1)))
            ok = ok or hour_in(h, (a, b))
        if not ok:
            return False
    if "sun" in d:
        vals = d["sun"][0].split()
        s = sun_of(h)
        pos = [x for x in vals if not x.startswith("!")]
        if (pos and s not in pos) or ("!" + s) in vals:
            return False
    if "weather" in d:
        vals = d["weather"][0].split()
        if not any(x in ("clear", "!rain", "!snow", "!fog", "!warm", "!cold", "!wet", "calm", "windy") for x in vals):
            return False
    if talk_event is not None:
        return True
    places = set()
    if "at" in d:
        places = set(x for x in d["at"][0].split() if not x.startswith("!"))
    elif "doing" in d:
        for a in d["doing"][0].split():
            if a in ("work", "free"):
                continue
            act = w.acts_people.get(a)
            if act:
                if act.get("hours") and not hour_in(h, act["hours"]):
                    continue
                places |= set(act.get("places", []))
        if not places and not any(a in ("work", "free") for a in d["doing"][0].split()):
            return False
    if places and not (places & kinds) and "outdoors" not in places:
        return False
    if places == {"outdoors"} and "outdoors" not in kinds:
        return False
    return True


def weighted_pick(sets, n):
    """The game's pick among the sets that fit: weight x (1 + 0.5 x conditions) (docs/town_talk.md), here a fixed
    low-discrepancy walk over that weight instead of a random draw (the run stays deterministic)."""
    ws = []
    for st in sets:
        wt = 1.0
        conds = 0
        for k, v in st["kv"]:
            if k == "weight":
                wt = float(v)
            elif k not in ("say", "talk", "on", "to"):
                conds += 1
        ws.append(wt * (1 + 0.5 * conds))
    x = ((n * 0.7548776662 + 0.31) % 1.0) * sum(ws)   # not the topic walk's step: the two stay independent
    for st, wt in zip(sets, ws):
        if x < wt:
            return st
        x -= wt
    return sets[-1]


def bark_lines(kv):
    out = []
    for k, v in kv:
        if k in ("say", "talk"):
            out += expand_keys(v)
    return out


# ---------------------------------------------------------------------------------------------------------------- E prompts
KIND_LOOK = {"seat": 45, "bed": 50, "shelf": 130, "board": 150, "counter": 100, "machine": 110, "play": 80, "sport": 100,
             "craft": 90, "screen": 160, "take": 80, "door": 120}
SLACK = {"bed": 45, "counter": 45, "shelf": 45, "screen": 45, "sport": 45, "play": 45, "take": 18}


def crowding(things):
    """Per thing: how many others within 3 m on its floor, and how many the game's pick (Score1) also passes when the
    hero stands 1 m in front of it at eye height and aims straight at it. Returns (worst3m, worst_aim, thing_id, ids)."""
    P = [(t, (t["ue"][0], t["ue"][1], t["ue"][2])) for t in things]
    worst3, worst_aim, worst_id, worst_ids = 0, 0, "", []
    stolen = set()
    for t, a in P:
        floor = a[2] - KIND_LOOK.get(t["kind"], 100)
        near = [u for u, b in P if u is not t and math.hypot(a[0] - b[0], a[1] - b[1]) <= CROWD_RADIUS_CM
                and abs((b[2] - KIND_LOOK.get(u["kind"], 100)) - floor) < 150]
        worst3 = max(worst3, len(near))
        # stand 100 cm out along the thing's facing (yaw: a thing faces its user), the eye 165 cm over the floor
        yaw = math.radians(t.get("yaw", 0.0))
        eye = (a[0] + 100 * math.cos(yaw), a[1] + 100 * math.sin(yaw), floor + 165)
        D = (a[0] - eye[0], a[1] - eye[1], a[2] - eye[2])
        L = math.sqrt(sum(x * x for x in D)) or 1.0
        Dir = tuple(x / L for x in D)
        amb = []
        own = 0.35 * L / PICK_REACH_CM        # Score1 of the thing aimed at: no lateral offset
        for u, b in P:
            if u is t:
                continue
            V = (b[0] - eye[0], b[1] - eye[1], b[2] - eye[2])
            Len = math.sqrt(sum(x * x for x in V))
            if Len > PICK_REACH_CM or abs(V[2]) > 220:
                continue
            along = sum(V[i] * Dir[i] for i in range(3))
            if along <= 1.0 and Len > 30:
                continue
            lat = math.sqrt(sum((V[i] - along * Dir[i]) ** 2 for i in range(3)))
            allowed = SLACK.get(u["kind"], 30) + 0.22 * max(0.0, along)
            if lat <= allowed:
                amb.append(u["id"])
                if lat / allowed + 0.35 * Len / PICK_REACH_CM < own:
                    stolen.add(t["id"])        # aimed straight at, another thing wins the pick
        if len(amb) > worst_aim:
            worst_aim, worst_id, worst_ids = len(amb), t["id"], amb
    return worst3, worst_aim, worst_id, worst_ids, sorted(stolen)


# ---------------------------------------------------------------------------------------------------------------- activities
# The activities of the first days, where each lives (a plot, a map place, a people place) and the words (en) that point
# at it. A pointer is a line the wanderer met ELSEWHERE than the activity's own place; walking in is reported apart.
ACTIVITIES = [
    ("booth", "the owner's booth (T)", ["club"], r"\bowner'?s (booth|window)|\bthe booth\b"),
    ("gastronom", "Gastronom No. 7 (Academgorodok grocery)", ["pp:gastronom"], r"\bgastronom|\bgrocery no\.? ?7|\bthe grocery\b(?! (counter|section))"),
    ("market", "the market hall", ["P-MARKET", "map:market"], r"\bmarket\b"),
    ("store", "the department store", ["P-STORE"], r"department store|\bthe store\b|\bstore directory|\bunivermag"),
    ("kiosk", "the bus-stop kiosks (paper, postcards)", ["P-KIOSK1", "P-KIOSK2", "P-KIOSK3", "P-KIOSK4"], r"\bkiosk"),
    ("cafe", "the cafés (Seagull, Saucer)", ["W1-U01", "W1-U13", "P-CAFE"], r"\bcaf[eé]s?\b|\bcoffee\b"),
    ("restaurant", "the Amber restaurant", ["P-RESTAURANT"], r"\brestaurant|\bat the amber\b"),
    ("diner", "the diner (Academgorodok)", ["pp:diner"], r"\bdiner\b|\bcanteen"),
    ("cinema", "the cinema at the Rassvet (films, the newsreel)", ["P-CLUB2"], r"\bcinema|\bscreening|\bnewsreel|\bprojectionist|\bfilm (show|tonight|session)s?|\bthe pictures\b|\bmovies?\b|\bpicture house"),
    ("library", "the library (lending books)", ["P-LIBRARY", "pp:library"], r"\blibrar"),
    ("kites", "kites (toy shop, the store's sports counter; the beach)", ["P-WAVE", "P-UNITE", "P-STORE"], r"\bkites?\b"),
    ("fishing", "fishing (rods at the fish shops and the store; the shore, the pier)", ["W1-U02", "W1-U14", "P-STORE", "P-PIER"],
     r"\bfishing\b|\b(a|the|my|your|his) rod\b|\brods\b|\banglers?\b|\bbait\b|\bcast(ing)? a line|\bfishing line"),
    ("camera", "the film camera (photo studio)", ["W1-U08", "W1-U20", "W1-U32"], r"\bcamera\b|photo studio|\bfilm for\b|\bphotograph"),
    ("garden", "the allotment (commune house)", ["P-T2H2"], r"\ballotment|\bgarden bed|\bvegetable bed|\bseedlings?\b|\bdig a bed"),
    ("yard_games", "children's yard games (hide-and-seek, hopscotch)", ["S-PLAYGROUND", "pp:academ_square"], r"hide-and-seek|hopscotch|skipping rope|\bplay(ing)? tag\b|\bplay with us"),
    ("table_games", "chess / dominoes / table games with the regulars", ["P-CLUB3", "P-SANATORIUM"], r"\bchess\b|\bdominoes\b|\bcheckers\b|\bdraughts\b"),
    ("jobs", "small jobs (help wanted)", ["P-KIOSK1", "P-MARKET", "P-LIFEGUARD1", "P-CAFE"], r"help wanted|\bhelp with\b|\bpays?\b.*\broubles?\b|\bwork for\b|\bodd jobs?\b|\bhands wanted|\bneed a hand\b"),
    ("rounds", "the paper and post rounds", ["P-KIOSK1"], r"\bpaper round|\bpost round|\bpostman|\bround\b.*\bbicycle|\bdeliver(ing|s)? the (morning )?papers"),
    ("birds", "feeding birds (feed at the market, the store, the hardware shop)", ["P-MARKET", "P-STORE", "P-WAVE"], r"\bbird ?feed|\bfeed(ing)? the (birds|pigeons|sparrows|gulls|ducks)|\bseed for the birds|\bfeeder\b|\bcrumbs\b"),
    ("cable", "the cable car", ["map:cable_upper", "map:cable_lower"], r"cable car|\bcabin\b|\bcable\b"),
    ("train", "the sea railway (beach halt below the club)", ["pp:rail_beach"], r"\bsea railway|\bthe (little |old )?train\b|\bbeach halt|\bisland halt|\bby train\b|\btrain (to|runs|goes)"),
    ("beach_hire", "the beach hire (deckchair, parasol, boat)", ["W1-U03", "W1-U15", "W1-U27"], r"\bdeck ?chairs?\b|\bparasol|\bhire\b|\brent(al|als)?\b|\bboat for the day|\browing boat"),
    ("soda", "the soda-water machines", ["SM-SODA1", "SM-SODA5"], r"\bsoda\b|\bfizzy water|\bsparkling water"),
    ("post", "postcards and the postbox", ["P-KIOSK1"], r"\bpostcards?\b|\bpostbox|\bletters?\b"),
    ("paper", "the town paper", ["P-KIOSK1"], r"\bnewspaper|\bthe paper\b|\bpravda\b|\btoday's issue"),
    ("beach_play", "the beach (skipping stones, shells)", ["map:town_beach", "map:beach", "S-BEACH"], r"\bbeach\b|\bskip(ping)? stones|\bshells?\b"),
    ("pier", "the pier and lighthouse tower", ["P-PIER", "map:pier"], r"\bpier\b"),
    ("lighthouse", "the Mayak lighthouse (keeper)", ["map:mayak_lighthouse"], r"\blighthouse\b|\bmayak\b"),
    ("sanatorium", "the sanatorium (mineral water, procedures)", ["P-SANATORIUM"], r"\bsanatorium|\bmineral water|\bdruzhba"),
    ("dances", "the evening dances", ["P-CLUB2", "P-PROM-DANCE"], r"\bdances?\b|\bdancing\b|\bwaltz"),
    ("piano", "the pianos (the hero plays)", ["P-HALL", "P-SCHOOL", "P-SANATORIUM", "P-CLUB2"], r"\bpiano\b|\bgrand piano"),
    ("fair", "the weekend fair (Fri-Sun)", ["P-FAIR", "map:wfair"], r"\bfair\b|\bfairground|\bcarousel"),
    ("bikes", "the bicycles (one by the club door)", ["club"], r"\bbicycles?\b|\bbikes?\b"),
    ("sailing", "the yacht school", ["S-SAIL-SCHOOL"], r"\bsail(ing)?\b|\byacht"),
    ("bird_hide", "birdwatching (the hide, the ornithologist)", ["map:bird_hide"], r"\bbird ?hide\b|\bbinoculars|\bbirdwatch|\bornitholog"),
]
FIRST_DAYS = {a[0] for a in ACTIVITIES} - {"fair", "sailing"}   # the fair opens Friday; the yacht school is an outing


# ---------------------------------------------------------------------------------------------------------------- the walk
INTEREST = {"plot_open": 3.0, "plot_shut": 0.25, "place": 2.2, "spot": 1.4, "machine": 0.8, "people_place": 1.6}


class Wanderer:
    """The strategy: from where he stands, the most interesting thing not seen yet (open buildings first, then places,
    spots and people), divided by the minutes to get there. Re-visits an open building on a later day once."""

    def __init__(self, w):
        self.w = w
        self.seen = collections.Counter()

    def next_stop(self, pos, day, h):
        best, best_s = None, 0.0
        folk = [a for a in (person_at(self.w, p, day, h) for p in self.w.people) if a]
        for poi in self.w.pois:
            n = self.seen[(poi["id"], day)]
            if n:
                continue
            if poi["kind"] == "plan":
                is_open = any(hour_in(h, st[2]) and days_ok(st[3], day) for st in poi["staff"])
                if not is_open or self.seen[poi["id"]]:
                    continue
                base = INTEREST["plot_open"]
            elif poi["kind"] == "plot":
                is_open = self.w.plot_open(poi["id"], day, h)
                base = INTEREST["plot_open" if is_open else "plot_shut"]
                if self.seen[poi["id"]] and not is_open:
                    continue
                if self.seen[poi["id"]]:
                    base *= 0.35           # seen on an earlier day: less interesting
            else:
                base = INTEREST[poi["kind"]]
                if self.seen[poi["id"]]:
                    base *= 0.2
            if poi["id"].startswith("map:") and math.dist((poi["x"], poi["y"]), (2365.0, -60.0)) < 300:
                continue
            if any(math.dist((poi["x"], poi["y"]), a[:2]) < 40 for a in folk) and not self.seen[poi["id"]]:
                base += 1.5                # somebody is there: a wanderer goes to see who
            tmin, _ = self.w.travel_min(pos, (poi["x"], poi["y"]))
            s = base / (tmin + 6.0)
            if s > best_s:
                best, best_s = poi, s
        return best


def strategy():
    """The hook for tools/firstdays/firstdays.py: the wanderer as a strategy over its world."""
    return Wanderer(World())


def stay_minutes(w, poi, day, h, used):
    if poi["kind"] == "plot":
        if not w.plot_open(poi["id"], day, h):
            return 2.0
        return min(50.0, 4.0 + 2.5 * used)
    return {"place": 10.0, "spot": 12.0, "machine": 3.0, "people_place": 10.0, "plan": 30.0}[poi["kind"]]


def line_ok(L, day, h):
    """A thing's line: a key, or {"k", "h", "d", "once", ...}: is it shown now?"""
    if isinstance(L, str):
        return L
    if "h" in L and not hour_in(h, L["h"]):
        return None
    if "d" in L and not days_ok(L["d"], day):
        return None
    if "date" in L or "after" in L or "weather" in L and any(x in ("rain", "snow", "wet") for x in L["weather"]):
        return None
    return L.get("k")


def run(log=False):
    w = World()
    S = w.S
    me = Wanderer(w)
    pos = CLUB_POS
    t = 16 * 60.0
    stops = []        # dicts: t0, t1, poi, open_things, people, prompts
    met = []          # (t, source, where, key)
    quests_given = set()
    talked = collections.Counter()

    def meet(src, where, key, weight=1.0):
        """He met this line here now; weight < 1 when it is one of a set's lines the game picks among at random."""
        if key and key in S:
            met.append((t, src, where, key, weight))

    def talk(person_key, mesh_block):
        n = talked[person_key]
        talked[person_key] += 1
        kv = w.dialogue.get(mesh_block, [])
        firsts = [v for k, v in kv if k == "first"]
        agains = [v for k, v in kv if k == "again"]
        suns = [v for k, v in kv if k.startswith("sun.")]
        asides = [v for k, v in kv if k.startswith("aside.")]
        pick = firsts if n == 0 else ([agains[(n - 1) % len(agains)]] if agains else [])
        if n == 1:
            pick += asides
        if n == 2 and suns:
            pick += suns[:1]
        for v in pick:
            for k in v.split("|"):
                k = k.strip()
                meet("talk:" + mesh_block, mesh_block, "line." + k)
        for q in w.quests:
            so = q.get("start_on") or {}
            if so.get("event") == "talk" and so.get("target", "").lower() == mesh_block.lower() and q["id"] not in quests_given:
                give_quest(q, mesh_block)

    def give_quest(q, where):
        quests_given.add(q["id"])
        for k in ("title", "desc"):
            meet("quest:" + q["id"], where, "quest.%s.%s" % (q["id"], k))
        st = q["stages"][0]
        for o in st.get("objectives", []):
            meet("quest:" + q["id"], where, "quest.%s.%s.obj" % (q["id"], o["id"]))

    def quests_on(event, target, where):
        for q in w.quests:
            so = q.get("start_on") or {}
            if so.get("event") == event and so.get("target") == target and q["id"] not in quests_given:
                give_quest(q, where)

    # the club: the start (awakening: the owner, the regulars, the door, the cable car); auto quests
    for q in w.quests:
        if q.get("auto_start"):
            give_quest(q, "club")
    quests_on("leave_computer", None, "club")
    day, h = T(t)
    for p in w.people:
        at = person_at(w, p, day, h)
        if at and math.dist(at[:2], CLUB_POS) < 30:
            talk(p["key"], p["mesh"] if p["key"] in CLUB_REGULARS else p["key"].capitalize())
    for k in sorted(S):
        if k.startswith("frontdoor.board."):
            meet("board:club_door", "club_door", k)
    quests_on("reach", "club_door", "club_door")
    t += 25
    pos = DOOR_POS
    stops.append({"t0": 16 * 60.0, "t1": t, "id": "club", "name": "the club (start)", "x": CLUB_POS[0], "y": CLUB_POS[1],
                  "open": 1, "people": len(talked), "crowd3": 0, "crowd_aim": 0, "crowd_id": "", "crowd_ids": []})
    asleep_until = None
    while t < 16 * 60 + END_MIN:
        day, h = T(t)
        if hour_in(h, (SLEEP_FROM, WAKE_AT)):
            # go home, sleep till 8, the morning in the club: whoever is there
            tm, _ = w.travel_min(pos, CLUB_POS)
            stops.append({"t0": t, "t1": t + tm, "id": "walk_home", "name": "walking back to the club", "x": pos[0], "y": pos[1],
                          "open": 0, "people": 0, "crowd3": 0, "crowd_aim": 0, "crowd_id": "", "crowd_ids": [], "travel": True})
            t += tm
            day, h = T(t)
            wake = (day - 1) * 1440 + WAKE_AT * 60 + (1440 if h >= WAKE_AT else 0)
            stops.append({"t0": t, "t1": wake, "id": "sleep", "name": "asleep in his room", "x": CLUB_POS[0], "y": CLUB_POS[1],
                          "open": 0, "people": 0, "crowd3": 0, "crowd_aim": 0, "crowd_id": "", "crowd_ids": [], "sleep": True})
            t = wake
            pos = DOOR_POS
            if t >= 16 * 60 + END_MIN:
                break
            day, h = T(t)
            n0 = len(talked)
            for p in w.people:
                at = person_at(w, p, day, h)
                if at and math.dist(at[:2], CLUB_POS) < 120:
                    talk(p["key"], p["mesh"] if p["key"] in CLUB_REGULARS else p["key"].capitalize())
            continue
        forced = None
        if stops and stops[-1]["id"] == "map:cable_upper" and me.seen["map:cable_upper"] == 1:
            # a cabin comes in at the upper station: a wanderer gets in and rides down to the Academgorodok
            forced = next(x for x in w.pois if x["id"] == "map:cable_lower")
        poi = forced or me.next_stop(pos, day, h)
        if poi is None:
            t += 30
            continue
        tm, via = w.travel_min(pos, (poi["x"], poi["y"]))
        if forced:
            tm, via = CABLE_WAIT_MIN + math.dist(w.stations["upper"], w.stations["lower"]) / CABLE_MS / 60.0, ("upper", "lower")
        if tm > 1.0:
            stops.append({"t0": t, "t1": t + tm, "id": "walk", "name": "on the way to %s%s" % (poi["name"], " by cable car %s-%s" % via if via else ""),
                          "x": (pos[0] + poi["x"]) / 2, "y": (pos[1] + poi["y"]) / 2, "open": 0, "people": 0, "crowd3": 0,
                          "crowd_aim": 0, "crowd_id": "", "crowd_ids": [], "travel": True, "via": via})
            if via:
                meet("ride", "cable", "line.transport.ride.sea.1")
        t += tm
        pos = (poi["x"], poi["y"])
        day, h = T(t)
        me.seen[(poi["id"], day)] += 1
        me.seen[poi["id"]] += 1
        kinds = BARK_AT_KINDS[poi["kind"]](w, poi) if poi["kind"] in BARK_AT_KINDS else {"outdoors"}
        used, open_n, crowd = 0, 0, (0, 0, "", [], [])
        if poi["kind"] == "plot":
            pid = poi["id"]
            quests_on("visit", pid, pid)
            things = [x for x in w.plots[pid]["things"] if hour_in(h, x["hours"]) and days_ok(x.get("days"), day)]
            open_n = len(things)
            if things:
                crowd = crowding(things)
            # he presses E on what offers itself as he walks through: USE_PER_VISIT things spread over the building
            # (the data lists them room by room), the next ones on a later visit
            n = me.seen[pid] - 1
            step = max(1, len(things) // USE_PER_VISIT)
            for x in things[n % step::step][:USE_PER_VISIT]:
                a = w.ints["acts"][x["act"]]
                used += 1
                meet("prompt:%s" % x["kind"], pid, a.get("prompt"))
                lines = [line_ok(L, day, h) for L in a.get("lines", [])]
                lines = [k for k in lines if k]
                if lines:
                    meet("thing:%s" % x["kind"], pid, lines[n % len(lines)])
                for tid in (a.get("read") or {}).get("texts", [])[:1]:
                    tx = w.ints["texts"].get(tid) or {}
                    meet("read:" + tid, pid, tx.get("title"))
                    for page in tx.get("pages", [])[:4]:
                        for L in page:
                            k = line_ok(L, day, h)
                            if k:
                                meet("read:" + tid, pid, k)
                for top in (a.get("topics") or [])[:2]:
                    tp = w.ints["topics"].get(top) or {}
                    meet("ask:" + top, pid, tp.get("k"))
                    if tp.get("lines"):
                        meet("ask:" + top, pid, tp["lines"][0])
                if a.get("shop"):
                    sh = w.ints["shops"].get(a["shop"])
                    for g in (sh or {}).get("goods", []):
                        meet("shop:" + a["shop"], pid, "item.%s.name" % g["item"])
                if a.get("screen") or a.get("event") == "look":
                    pass
            if not things:
                for x in w.plots[pid]["things"][:1]:
                    c = x.get("closed", "")
                    meet("closed", pid, c.replace("_closed:", "").replace("*", "1") if c else "")
        # what is seen from here: the sea railway's train (every hour, day and night: docs/railway.md) from within
        # 150 m of the beach halt or the track's bank; it is a pointer only as a sight, said as "rail.stop.beach"
        if math.dist(pos, RAIL_HALT) < 150 and stay_minutes(w, poi, day, h, 0) >= 8:
            meet("sight:train", poi["id"], "rail.stop.beach")
        if poi["kind"] == "place":
            mid = poi["id"][4:]
            meet("map", mid, "place.%s.name" % mid)
            quests_on("reach", mid, mid)
        # people here: the story's people within 40 m, the townsfolk (by day in the town) for a talk
        near_people = []
        for p in w.people:
            at = person_at(w, p, day, h)
            if at and math.dist(at[:2], pos) < 40:
                near_people.append(p)
                talk(p["key"], p["mesh"] if p["key"] in CLUB_REGULARS else p["key"][0].upper() + p["key"][1:])
        in_town = 360 < pos[1] < 1500 and -1000 < pos[0] < 330
        townsfolk = in_town and hour_in(h, (7, 22))
        if townsfolk:
            # one talk with a townsperson at a stop where people are about (E on whoever is near); its topics in turn
            # a talk offers two to four topics, weighted (town_chat.json weights: "town" 0.8 of about 10 is among them in
            # about a third of the talks); a wanderer asks every one offered
            n = len(stops)
            topics = [["tc_hobby", "tc_day", "tc_work", "tc_weather"][n % 4]]
            if (n * 0.6180339887) % 1.0 < 0.35:
                topics.append("tc_town")
            age = TALK_AGES[(n * 7) % len(TALK_AGES)]
            for topic in topics:
                ev = topic if topic != "tc_hobby" else "tc_hobby_" + HOBBIES[n % len(HOBBIES)]
                cands = [s for s in w.barks if bark_eligible(w, s["kv"], kinds, day, h, talk_event=ev, age=age)]
                if cands:
                    s = weighted_pick(cands, n)
                    ls = bark_lines(s["kv"])
                    for k in ls:          # the line is picked at random among the set's: each is met by its share
                        meet("townchat:" + ev, poi["id"], k, 1.0 / len(ls))
        # the lines said aloud round him while he stays (a line every ~9 s from somebody near; heard: up to 3 per stop)
        if townsfolk or poi["kind"] in ("spot", "people_place") or near_people:
            cands = [s for s in w.barks if bark_eligible(w, s["kv"], kinds, day, h)]
            for i, s in enumerate(cands[:: max(1, len(cands) // 3)][:3]):
                ls = bark_lines(s["kv"])
                if ls:
                    meet("bark:" + s["name"], poi["id"], ls[(len(stops) + i) % len(ls)])
        stay = stay_minutes(w, poi, day, h, used)
        stops.append({"t0": t, "t1": t + stay, "id": poi["id"], "name": poi["name"], "x": pos[0], "y": pos[1],
                      "open": open_n, "people": len(near_people) + (1 if townsfolk else 0), "crowd3": crowd[0],
                      "crowd_aim": crowd[1], "crowd_id": crowd[2], "crowd_ids": crowd[3], "stolen": crowd[4], "kind": poi["kind"]})
        t += stay
        if log:
            print("%s  %-28s %-40s open %3d  people %d  crowd3 %2d aim %d" % (clock(stops[-1]["t0"]), poi["id"], poi["name"][:40],
                                                                             open_n, stops[-1]["people"], crowd[0], crowd[1]))
    return w, stops, met, quests_given


# ---------------------------------------------------------------------------------------------------------------- analysis
def per_hour(stops):
    rows = []
    for m in range(16 * 60, 16 * 60 + END_MIN, 60):
        inside = [s for s in stops if s["t0"] < m + 60 and s["t1"] > m]
        here = [s for s in inside if not s.get("travel") and not s.get("sleep")]
        where = ", ".join(dict.fromkeys(s["name"] for s in here))[:110] or (inside[0]["name"] if inside else "")
        rows.append({"t": m, "where": where, "open": sum(s["open"] for s in here), "people": sum(s["people"] for s in here),
                     "sleep": all(s.get("sleep") for s in inside) if inside else False,
                     "travel": sum(min(s["t1"], m + 60) - max(s["t0"], m) for s in inside if s.get("travel"))})
    return rows


def idle_stretches(rows):
    out, cur = [], []
    for r in rows:
        empty = not r["sleep"] and r["open"] == 0 and r["people"] == 0
        if empty:
            cur.append(r)
        else:
            if len(cur) > 1:
                out.append(cur)
            cur = []
    if len(cur) > 1:
        out.append(cur)
    return out


def discover(w, met, stops):
    visited = {s["id"] for s in stops} | {"club"}
    res = []
    for aid, name, homes, rx in ACTIVITIES:
        r = re.compile(rx, re.I)
        own = set(homes)
        ptr = [(t, src, where, k, wt) for (t, src, where, k, wt) in met
               if (where not in own and r.search(w.S.get(k, "")) and not src.startswith("sight:")) or src == "sight:" + aid]
        by_src = collections.Counter()
        for p in ptr:
            by_src[p[1].split(":")[0]] += p[4]
        by_src = {k: round(v, 1) for k, v in by_src.items()}
        walked = sorted(own & visited)
        first = min((p[0] for p in ptr), default=None)
        ex = max(ptr, key=lambda p: (p[4], -p[0])) if ptr else None
        res.append({"id": aid, "name": name, "pointers": round(sum(p[4] for p in ptr), 1), "by": by_src, "walked": walked,
                    "first": first, "example": ex})
    return res


def load_allow():
    if not os.path.exists(ALLOW):
        return {"crowd": {}, "discover": {}}
    with open(ALLOW, encoding="utf-8") as f:
        return json.load(f)


def checks(w, stops, met):
    allow = load_allow()
    fails = []
    disc = discover(w, met, stops)
    for d in disc:
        if d["id"] in FIRST_DAYS and d["pointers"] < 1.0 and "club" not in d["walked"] and d["id"] not in allow.get("discover", {}):
            fails.append("nothing met in three days points at %s (%s)" % (d["id"], d["name"]))
    seen = set()
    for s in stops:
        if s.get("crowd_aim", 0) > CROWD_MAX and s["id"] not in seen:
            seen.add(s["id"])
            if s["id"] not in allow.get("crowd", {}):
                fails.append("%s: %d prompts pass the pick when aiming at %s (%s)" % (s["id"], s["crowd_aim"], s["crowd_id"],
                                                                                     ", ".join(x.split("/")[-1] for x in s["crowd_ids"])))
    rows = per_hour(stops)
    for st in idle_stretches(rows):
        if len(st) > 2:
            fails.append("idle %s..%s: %d game hours with nothing open and nobody about" % (clock(st[0]["t"]), clock(st[-1]["t"] + 60), len(st)))
    stuck = [s for s in stops if not s.get("sleep") and s["t1"] - s["t0"] > 180]
    for s in stuck:
        fails.append("stuck: %s for %d min at %s" % (s["name"], s["t1"] - s["t0"], clock(s["t0"])))
    return fails, disc, rows


def report(w, stops, met, quests):
    fails, disc, rows = checks(w, stops, met)
    S = w.S
    print("# The wanderer's three days (tools/firstdays/wander.py)\n")
    print("Stops: %d, buildings walked into: %d, map places reached: %d, quests given on the way: %d, lines met: %d\n" % (
        len([s for s in stops if not s.get("travel") and not s.get("sleep")]),
        len({s["id"] for s in stops if s.get("kind") == "plot"}), len({s["id"] for s in stops if s.get("kind") == "place"}),
        len(quests), len(met)))
    print("## Per game hour\n\n| hour | where | open things | people | walking (min) |\n|---|---|---|---|---|")
    for r in rows:
        print("| %s | %s | %d | %d | %d |" % (clock(r["t"]), "asleep" if r["sleep"] else r["where"], r["open"], r["people"], r["travel"]))
    print("\n## Idle stretches (more than one game hour, nothing open, nobody about)\n")
    for st in idle_stretches(rows):
        print("- %s..%s (%d h): %s" % (clock(st[0]["t"]), clock(st[-1]["t"] + 60), len(st), "; ".join(dict.fromkeys(r["where"] for r in st))))
    print("\n## Prompt crowding (worst stop per building)\n\n| building | within 3 m | in one aim | aimed at | also passing the pick | stolen (aimed straight at, another wins) |\n|---|---|---|---|---|---|")
    best = {}
    for s in stops:
        if s.get("kind") == "plot" and s["crowd3"]:
            if s["id"] not in best or s["crowd_aim"] > best[s["id"]]["crowd_aim"]:
                best[s["id"]] = s
    for s in sorted(best.values(), key=lambda x: (-x["crowd_aim"], -x["crowd3"])):
        print("| %s %s | %d | %d | %s | %s | %s |" % (s["id"], s["name"], s["crowd3"], s["crowd_aim"], s["crowd_id"].split("/")[-1],
                                              ", ".join(x.split("/")[-1] for x in s["crowd_ids"]),
                                              ", ".join(x.split("/")[-1] for x in s.get("stolen", [])) or "-"))
    print("\n## Discoverability\n\n| activity | pointers met | by kind | first met | walked in | example |\n|---|---|---|---|---|---|")
    for d in disc:
        ex = d["example"]
        exs = "%s @%s: “%s”" % (ex[1], ex[2], S.get(ex[3], "")[:90].replace("|", "/")) if ex else "-"
        print("| %s | %.1f | %s | %s | %s | %s |" % (d["name"], d["pointers"], ", ".join("%s %g" % kv for kv in sorted(d["by"].items())),
                                                 clock(d["first"]) if d["first"] is not None else "-", ", ".join(d["walked"]) or "-", exs))
    print("\n## Checks\n")
    for f in fails:
        print("- FAIL " + f)
    if not fails:
        print("- ok: every first-days activity is pointed at; no stop over %d prompts in one aim (allow-list aside); no idle stretch over 2 h" % CROWD_MAX)
    return fails


def main():
    if "--log" in sys.argv:
        run(log=True)
        return 0
    if "--why" in sys.argv:
        aid = sys.argv[sys.argv.index("--why") + 1]
        w, stops, met, quests = run()
        act = next(a for a in ACTIVITIES if a[0] == aid)
        r = re.compile(act[3], re.I)
        for (t, src, where, k, wt) in met:
            if (where not in act[2] and r.search(w.S.get(k, "")) and not src.startswith("sight:")) or src == "sight:" + aid:
                print("%s %4.2f  %-28s %-14s %s  %s" % (clock(t), wt, src, where, k, w.S[k][:150]))
        return 0
    w, stops, met, quests = run()
    if "--check" in sys.argv:
        fails, disc, rows = checks(w, stops, met)
        n_ptr = sum(1 for d in disc if d["pointers"] >= 1.0)
        print("wander: %d stops, %d lines met, %d/%d activities pointed at" % (len(stops), len(met), n_ptr, len(disc)))
        for f in fails:
            print("FAIL " + f)
        if not fails:
            print("ok   the wanderer's three days")
        return 1 if fails else 0
    return 1 if report(w, stops, met, quests) else 0


if __name__ == "__main__":
    sys.exit(main())
