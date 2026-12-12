#!/usr/bin/env python3
"""Never happens: town life and world events that are written down but can never come about in play (a report; exits 0).

    python3 tools/town/never_happens_audit.py            # the report
    python3 tools/town/never_happens_audit.py --verbose  # also the notes (a place kind or slot missing beside others that work)

What it reads, and the rules it copies (keep them in step with the game's code):

* Activities: Content/PeopleData/activities.json and ship_activities.json, as FWorld::LoadActivities reads them, against
  the places the life loads (people_places.json places and flats, town_places.json, ship_places.json, winter_spots,
  yard_spots, sailing_spots; the "club" place, "snow" stretches and "home"), and the people (people.json, townsfolk.json,
  ship_people.json, sailing_members.json). The rules are FWorld::Score and SlotFits (PeopleSim.cpp):
  - free 0: only by a duty (a person's duties, a start activity, sailing_members' role map) or by name from the C++
    (FindActivity("...") and the like);
  - a place kind of its own must exist with a slot of one of its slot kinds (a place without slots has one "stand");
    gatherings (gather 1) are at the festivals' venues, staff activities at their duty's place;
  - ages: somebody of that age who could choose it; regulars: the fixed handful of IsRegular (the same hash here);
  - members: the group of sailing_members.json; plan 1: one of FWorld's PlanIds; today: a TodayNames bit;
  - when: a condition something in the C++ sets (FWorld::SetCondition callers, LyudStreet::CondName);
  - days, hours, weekend_hours, sunrise, sunset, daylight: a weekday and an hour when it can start; the sun as the
    weather model's year gives it (sun times from tools/weather days.csv's daylight are not written: the window is taken
    from the life's own rules, Sunrise 4.5..9.2 h, Sunset 15.9..22.4 h over the year at the town's latitude);
  - temp, wind (outdoors): some hour of the weather model's ten years (tools/weather/run.sh days: Saved/Weather/days.csv)
    in those degrees and m/s within its hours.
* Manners: Content/PeopleData/manners.json as FManners::Fits reads it (PeopleManners.cpp): its activities must exist and
  have a pose it goes with (the activity's pose; walk on a wander, round or loop; walk on the way for "going"), its place
  kinds must exist, a sun_up 0 manner cannot ride on a daylight-only activity, hours and temperatures must meet the
  activity's, and every EManner but None needs a row or a React call from the C++.
* Festivals: Content/PeopleData/festivals.json with the calendar of tools/city/dead_lines_audit.py (the same rules as
  FestivalCalendar.cpp): every festival must start in the four game years from 2026-10-20, a trigger festival needs a
  Fire("<trigger>") in the C++; every program phase's venue must be a place kind (or id) the life has, its mode a gathering
  activity, its day within the festival's days.
* Street events: the conditions of LyudStreet::CondName that no activity, manner or thing asks for, and activities whose
  condition nothing sets.
* Animals: values of the enums in Private/Animals/AnimalSim.h (EAct, EGoal, EEvent, EPet, ECatDo, EMoment, EFriend) that
  no .cpp of Private/Animals or the game's animal code ever assigns, returns or emits (only compared or named).
* Station halls: the moods of StationLife.cpp HallBark and CabinBark against the weather model (the wind stop over
  FStationLife::WindStop, the worry over WindWarn, fog under 1.5 km) and the lines in the localization.
"""
import collections
import csv
import datetime
import glob
import json
import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PROJ = os.path.join(ROOT, "unreal", "Lyudmilovsk")
CONTENT = os.path.join(PROJ, "Content")
DATA = os.path.join(CONTENT, "PeopleData")
SRC = os.path.join(PROJ, "Source", "Lyudmilovsk")
VERBOSE = "--verbose" in sys.argv

sys.path.insert(0, os.path.join(ROOT, "tools", "city"))
import dead_lines_audit as dla  # noqa: E402  (the festival calendar)


def load(name):
    with open(os.path.join(DATA, name), encoding="utf-8") as f:
        return json.load(f)


def cpp_text(*globs):
    out = {}
    for g in globs:
        for p in glob.glob(os.path.join(SRC, g), recursive=True):
            with open(p, encoding="utf-8", errors="replace") as f:
                out[p] = f.read()
    return out


ALL_CPP = cpp_text("**/*.cpp", "**/*.h")
ALL_CPP_TEXT = "\n".join(ALL_CPP.values())


def strip_comments(t):
    t = re.sub(r"/\*.*?\*/", "", t, flags=re.S)
    return re.sub(r"//[^\n]*", "", t)


CODE_TEXT = strip_comments(ALL_CPP_TEXT)


def in_hours(h, a, b):
    """FWorld InHours: [a, b), over midnight when b < a; a == b never (but 0..24 always)."""
    if b - a >= 24:
        return True
    a, b = a % 24, b % 24 if b != 24 else 24
    if a == b:
        return False
    return a <= h < b if a < b else (h >= a or h < b)


# --- the weather -----------------------------------------------------------------------------------------------------

def weather():
    path = os.path.join(ROOT, "Saved", "Weather", "days.csv")
    if not os.path.exists(path):
        try:
            subprocess.run(["sh", os.path.join(ROOT, "tools", "weather", "run.sh"), "days", "2026", "9", "1", "3652"],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True, cwd=ROOT)
        except (OSError, subprocess.CalledProcessError):
            return None
    t0 = datetime.datetime(2026, 9, 1)
    rows = []
    with open(path) as f:
        for r in csv.DictReader(f):
            d = t0 + datetime.timedelta(hours=float(r["hours"]))
            rows.append((d.month, d.hour, float(r["temp"]), float(r["wind"]), float(r["vis"])))
    return rows


# --- the places and the people -------------------------------------------------------------------------------------

def places():
    """kind -> set of slot kinds, id -> kind, (also the place ids)."""
    kinds = collections.defaultdict(set)
    ids = {}
    open_kinds = collections.defaultdict(set)     # the same without the shells (a gathering spreads over those only)
    id_slots = {}
    id_tags = {}

    def add(p, slots_key="slots"):
        k = p.get("kind", "")
        sl = p.get(slots_key) or []
        ss = {s.get("kind", "bench") for s in sl} if sl else {"stand"}
        if isinstance(p.get("staff"), dict):
            ss.add(p["staff"].get("kind", "staff_seat"))     # people_places.json: the place's staff seat
        kinds[k] |= ss
        ids[p["id"]] = k
        id_slots[p["id"]] = ss
        id_tags[p["id"]] = {(x.get("kind", "bench"), x.get("tag", "")) for x in sl} or {("stand", "")}
        if isinstance(p.get("staff"), dict):
            id_tags[p["id"]].add((p["staff"].get("kind", "staff_seat"), p["staff"].get("tag", "")))
        if not p.get("shell"):
            open_kinds[k] |= ss

    pp = load("people_places.json")
    for p in pp.get("places", []):
        add(p)
    for fl in pp.get("flats", []):
        kinds["flat"] |= {s.get("kind", "") for s in fl.get("slots", [])}
        ids[fl["id"]] = "flat"
    for name in ("town_places.json", "ship_places.json"):
        for p in load(name).get("places", []):
            add(p)
    for name in ("winter_spots.json", "yard_spots.json", "sailing_spots.json"):
        for p in load(name).get("spots", []):
            if p.get("season") == "summer":
                continue
            add(p)
    # the club (FWorld::LoadPlaces "club"): its seats, the vending machines, the owner's booth, the hall's chair
    club = pp.get("club") or {}
    for key, slot in (("seats", "club_seat"), ("vending", "vending"), ("booth", "booth"), ("hall_chair", "chair")):
        if club.get(key):
            kinds["club"].add(slot)
    if club:
        ids["club"] = "club"
    kinds["snow"] |= {"shovel"}
    PLACE_SLOTS["open"] = open_kinds
    PLACE_SLOTS["id"] = id_slots
    PLACE_SLOTS["tags"] = id_tags
    PLACE_IDS.clear()
    PLACE_IDS.update(ids)
    return kinds, ids


PLACE_SLOTS = {}
PLACE_IDS = {}      # place id -> its kind (a manner's "at" may name either)


def people():
    out = []
    for name in ("people.json", "townsfolk.json", "ship_people.json"):
        for p in load(name).get("people", []):
            p = dict(p)
            p["_src"] = name
            out.append(p)
    return out


def regular(key, act_id, regulars, trait_v):
    """FWorld::IsRegular's hash."""
    h = 2166136261
    for ch in key.encode("utf-8") + act_id.encode("utf-8"):
        h = ((h ^ ch) * 16777619) & 0xFFFFFFFF
    h ^= h >> 13
    h = (h * 0x5bd1e995) & 0xFFFFFFFF
    h ^= h >> 15
    u = (h & 0xFFFFFF) / 16777216.0
    return u < regulars * 2.0 * trait_v


# --- the report ------------------------------------------------------------------------------------------------------

class Report:
    def __init__(self):
        self.never = collections.defaultdict(list)
        self.notes = collections.defaultdict(list)

    def no(self, kind, what, why):
        self.never[kind].append((what, why))

    def note(self, kind, what, why):
        self.notes[kind].append((what, why))


def conditions_set():
    names = set(re.findall(r"SetCondition\(\s*TEXT\(\"([a-z_0-9]+)\"\)", CODE_TEXT))
    m = re.search(r"Names\[NumConds\]\s*=\s*\{([^}]*)\}", ALL_CPP_TEXT)
    street = re.findall(r"\"([a-z_]+)\"", m.group(1)) if m else []
    names |= set(street)
    # the cruise season (LyudCruise SeasonName) and the sailing's "sail_*" from FSailCond
    for m in re.finditer(r"SeasonName\s*(?:=|\()\s*(?:TEXT\()?\"([a-z_]+)\"", CODE_TEXT):
        names.add(m.group(1))
    return names, street


def cpp_activity_names():
    return set(re.findall(r"FindActivity\(\"([a-z_0-9]+)\"\)", CODE_TEXT)) | set(
        re.findall(r"PlanIds\[\]\s*=\s*\{([^}]*)\}", CODE_TEXT) and re.findall(
            r"\"([a-z_0-9]+)\"", re.search(r"PlanIds\[\]\s*=\s*\{([^}]*)\}", CODE_TEXT).group(1)))


def audit_activities(rep, kinds, ids, folk, wx, conds):
    acts = load("activities.json")["activities"]
    ship = load("ship_activities.json")["activities"]
    allacts = [(a, "activities.json") for a in acts] + [(a, "ship_activities.json") for a in ship]
    seen = collections.Counter(a["id"] for a, _ in allacts)
    for i, n in seen.items():
        if n > 1:
            rep.no("activity", i, "id written %d times: FindActivity finds the first, the others are never used" % n)
    plan_ids = set(re.findall(r"\"([a-z_0-9]+)\"", re.search(r"PlanIds\[\]\s*=\s*\{([^}]*)\}", CODE_TEXT).group(1)))
    named = set(re.findall(r"FindActivity\(\"([a-z_0-9]+)\"\)", CODE_TEXT)) | plan_ids
    today_names = re.findall(r"\"([a-z]+)\"", re.search(r"TodayNames\[NumTodayBits\]\s*=\s*\{([^}]*)\}", CODE_TEXT).group(1))
    members = load("sailing_members.json")
    groups = collections.Counter()
    by_duty = collections.defaultdict(list)
    for m in members.get("members", []):
        for g in m.get("groups") or []:
            groups[g[0] if isinstance(g, list) else g] += 1
    for role, mp in members.get("roles", {}).items():
        for a, b in mp.items():
            by_duty[a].append("role " + role)
            if b:
                by_duty[b].append("role " + role)
    for p in folk:
        for d in p.get("duties", []):
            by_duty[d.get("activity", "")].append(p["key"])
        st = (p.get("start") or {}).get("activity")
        if st:
            by_duty[st].append(p["key"] + " start")
    # the sailing school's program (Content/City/sailing.json): the groups' activities of the hour (SetGroupActivity)
    try:
        with open(os.path.join(CONTENT, "City", "sailing.json"), encoding="utf-8") as f:
            for sid in set(re.findall(r'"([a-z_0-9]+)"', f.read())):
                by_duty[sid].append("sailing.json")
    except OSError:
        pass
    gathers = set()
    for f in load("festivals.json")["festivals"]:
        for ph in f.get("program", []):
            gathers.add(ph.get("mode", "mingle"))
    wx_by = collections.defaultdict(list)
    if wx:
        for mo, h, t, w, _v in wx:
            wx_by[h].append((t, w))
    for a, src in allacts:
        aid = a["id"]
        free = a.get("free", 1) > 0
        staff = a.get("staff", 0) > 0
        gather = a.get("gather", 0) > 0
        users = by_duty.get(aid, [])
        if not free and not users and aid not in named:
            rep.no("activity", aid, "free 0 and no duty, role or C++ name picks it (%s)" % src)
            continue
        if staff and not users:
            rep.no("activity", aid, "a staff activity nobody has as a duty")
        # places and slots
        if not gather and not staff:
            pk = [k for k in a["places"] if k != "home"]
            have = [k for k in pk if k in kinds]
            missing = [k for k in pk if k not in kinds]
            home = "home" in a["places"]
            slots = set(a.get("slots") or [])
            ok_kinds = [k for k in have if not slots or (kinds[k] & slots)]
            home_ok = home and (not slots or (kinds["flat"] & slots))
            if not ok_kinds and not home_ok and not a.get("visit"):
                why = "no place of kinds %s" % pk if not have else "no slot %s at its places %s (they have %s)" % (
                    sorted(slots), have, sorted(set().union(*[kinds[k] for k in have])))
                rep.no("activity", aid, why)
                continue
            if missing and (ok_kinds or home_ok):
                rep.note("activity", aid, "place kinds that do not exist: %s" % missing)
            bad_slot_kinds = [k for k in have if slots and not (kinds[k] & slots)]
            if bad_slot_kinds and (ok_kinds or home_ok):
                rep.note("activity", aid, "places without any of its slots %s: %s" % (sorted(slots), bad_slot_kinds))
        if staff:
            dead = []
            for p in folk:
                for d in p.get("duties", []):
                    if d.get("activity") != aid:
                        continue
                    pl = d.get("place")
                    if not pl or pl not in ids:
                        dead.append("%s: place %s does not exist" % (p["key"], pl))
                        continue
                    slots = set(a.get("slots") or [])
                    role = d.get("role", "")
                    tags = PLACE_SLOTS["tags"].get(pl, set())
                    if not any((not slots or k in slots) and (not t or t == role) for k, t in tags):
                        dead.append("%s: no slot %s for role %s at %s" % (p["key"], sorted(slots), role or "-", pl))
            for x in dead:
                rep.no("duty", aid, x)
        if gather:
            mode = a.get("mode", "mingle")
            if mode not in gathers:
                rep.no("activity", aid, "a gathering of mode %s that no festival program has" % mode)
        # conditions
        w = a.get("when")
        if w and w not in conds:
            rep.no("activity", aid, "when %s: nothing in the C++ sets that condition" % w)
        if a.get("plan") and aid not in plan_ids:
            rep.no("activity", aid, "plan 1 but not one of FWorld's PlanIds %s" % sorted(plan_ids))
        for t in a.get("today", []):
            if t not in today_names:
                rep.no("activity", aid, "today %s is not a TodayNames bit" % t)
        for t in a.get("today_more", {}):
            if t not in today_names:
                rep.note("activity", aid, "today_more %s is not a TodayNames bit" % t)
        mg = a.get("members")
        if mg and not groups.get(mg):
            rep.no("activity", aid, "members %s: no such group in sailing_members.json" % mg)
        days = a.get("days")
        if days is not None and not days:
            rep.no("activity", aid, "days is empty")
        # who could: ages, regulars
        lo, hi = (a.get("ages") or [0, 200])[:2]
        if free and not mg:
            cand = [p for p in folk if lo <= p.get("age", 30) <= hi]
            if a.get("afloat") or src == "ship_activities.json":
                pass
            elif not cand:
                rep.no("activity", aid, "nobody aged %d..%d" % (lo, hi))
            elif a.get("regulars", 0) > 0:
                tr = a.get("trait", "")
                n = 0
                for p in cand:
                    if (p.get("likes") or {}).get(aid, 0) > 0:
                        n += 1
                        continue
                    tv = (p.get("temper") or {}).get(tr, 0.5) if tr else 0.5
                    if regular(p["key"], aid, a["regulars"], tv):
                        n += 1
                if n == 0:
                    rep.no("activity", aid, "regulars %.2f: nobody of %d aged %d..%d is one" % (a["regulars"], len(cand), lo, hi))
        # hours
        hrs = a.get("hours") or [0, 24]
        a0, a1 = float(hrs[0]), float(hrs[1])
        hours = [h / 4.0 for h in range(96) if in_hours(h / 4.0, a0, a1)]
        wk = a.get("weekend_hours")
        if wk:
            hours = sorted(set(hours) | {h / 4.0 for h in range(96) if in_hours(h / 4.0, float(wk[0]), float(wk[1]))})
        if not hours:
            rep.no("activity", aid, "hours %s hold no hour" % hrs)
            continue
        if a.get("sunset") and not any(15.9 - 0.45 < h < 22.4 + 0.2 for h in hours):
            rep.no("activity", aid, "sunset 1 but hours %s never meet a sunset (15:54..22:24)" % hrs)
        if a.get("sunrise") and not any(4.5 - 0.6 < h < 9.2 + 0.3 for h in hours):
            rep.no("activity", aid, "sunrise 1 but hours %s never meet a sunrise (4:30..9:12)" % hrs)
        if a.get("daylight") and not any(4.5 <= h <= 22.4 for h in hours):
            rep.no("activity", aid, "daylight 1 but hours %s are all night" % hrs)
        if wx and ("temp" in a or "wind" in a):
            tl, th = (a.get("temp") or [-99, 99])[:2]
            wl, wh = (a.get("wind") or [-1, 99])[:2]
            hh = {int(h) for h in hours}
            if not any(tl <= t <= th and wl <= wv <= wh for h in hh for t, wv in wx_by[h]):
                rep.no("activity", aid, "the weather model never gives temp %s / wind %s at its hours %s" % (
                    a.get("temp"), a.get("wind"), hrs))
    return allacts


def audit_manners(rep, acts, kinds, folk):
    data = load("manners.json")["manners"]
    by_id = {a["id"]: a for a, _ in acts}
    names = re.findall(r"\"([a-z_]+)\"", re.search(r"MannerNames\[NumManners\]\s*=\s*\{([^}]*)\}", ALL_CPP_TEXT).group(1))
    props = re.findall(r"\"([a-z_]+)\"", re.search(r"PropNames\[\(int\)EProp::Num\]\s*=\s*\{([^}]*)\}", ALL_CPP_TEXT).group(1))
    habits = re.findall(r"\"([a-z_]+)\"", re.search(r"HabitNames\[\]\s*=\s*\{([^}]*)\}", ALL_CPP_TEXT).group(1))
    today_names = re.findall(r"\"([a-z]+)\"", re.search(r"TodayNames\[NumTodayBits\]\s*=\s*\{([^}]*)\}", CODE_TEXT).group(1))
    poses_all = re.findall(r"\"([a-z]+)\"", re.search(r"PoseNames\[\]\s*=\s*\{([^}]*)\}", CODE_TEXT).group(1))
    rows_of = collections.Counter()
    react_cpp = set(re.findall(r"React\([^;]*?EManner::(\w+)", CODE_TEXT))
    for i, m in enumerate(data):
        mid = m["id"]
        tag = "%s (row %d)" % (mid, i)
        rows_of[mid] += 1
        if mid not in names:
            rep.no("manner", tag, "not an EManner name")
            continue
        if m.get("prop") and m["prop"] not in props:
            rep.no("manner", tag, "prop %s is not an EProp" % m["prop"])
        if m.get("habit") and m["habit"] not in habits:
            rep.no("manner", tag, "habit %s is not an EHabit" % m["habit"])
        if m.get("today") and m["today"] not in today_names:
            rep.no("manner", tag, "today %s is not a TodayNames bit" % m["today"])
        if m.get("react"):
            continue
        mposes = set(m.get("poses") or [])
        bad_poses = mposes - set(poses_all)
        if bad_poses:
            rep.note("manner", tag, "poses not in EPose: %s" % sorted(bad_poses))
        lo, hi = (m.get("ages") or [0, 200])[:2]
        if not any(lo <= p.get("age", 30) <= hi for p in folk):
            rep.no("manner", tag, "nobody aged %d..%d" % (lo, hi))
        for key in ("doing", "after", "going"):
            ids_ = [d for d in m.get(key, []) if not d.startswith("!")]
            missing = [d for d in ids_ if d not in by_id]
            for d in [d.lstrip("!") for d in m.get(key, []) if d.startswith("!")]:
                if d not in by_id:
                    rep.note("manner", tag, "%s !%s: no such activity" % (key, d))
            if ids_ and len(missing) == len(ids_):
                rep.no("manner", tag, "%s %s: none of them is an activity" % (key, missing))
            elif missing:
                rep.note("manner", tag, "%s: no such activity %s" % (key, missing))
        pos = [d for d in m.get("doing", []) if not d.startswith("!") and d in by_id]
        if pos:
            fits = []
            for d in pos:
                a = by_id[d]
                ap = {a.get("pose", "stand")}
                if a.get("wander") or a.get("round") or a.get("loop"):
                    ap.add("walk")
                if a.get("wander"):
                    ap.add("look")      # a wander's pause at each of its spots (FWorld::Step: EPose::Look)
                if a.get("talk"):
                    ap.add("talk")
                if not (ap & mposes):
                    continue
                if m.get("sun_up") == 0 and a.get("daylight"):
                    continue
                if "hours" in m and "hours" in a:
                    mh = [h / 4.0 for h in range(96) if in_hours(h / 4.0, *map(float, m["hours"]))]
                    if not any(in_hours(h, *map(float, a["hours"])) for h in mh):
                        continue
                if "temp_above" in m and "temp" in a and a["temp"][1] <= m["temp_above"]:
                    continue
                if "temp_below" in m and "temp" in a and a["temp"][0] >= m["temp_below"]:
                    continue
                if m.get("at"):
                    # (at: place kinds or place ids, FManners::Fits)
                    if not any(k in m["at"] or any(PLACE_IDS.get(x) == k for x in m["at"]) for k in a["places"]):
                        continue
                fits.append(d)
            if not fits:
                rep.no("manner", tag, "none of its activities %s can be under it (poses %s, %s)" % (
                    pos, sorted(mposes), ", ".join("%s: pose %s%s" % (d, by_id[d].get("pose"), " wander" if by_id[d].get("wander") else "") for d in pos)))
            elif len(fits) < len(pos):
                rep.note("manner", tag, "never under %s" % [d for d in pos if d not in fits])
        if m.get("going"):
            if "walk" not in mposes:
                rep.no("manner", tag, "going but walk is not among its poses")
        if m.get("at"):
            have = [k for k in m["at"] if k in kinds or k in PLACE_IDS]
            if not have:
                rep.no("manner", tag, "at %s: no place of those kinds" % m["at"])
            elif len(have) < len(m["at"]) and VERBOSE:
                rep.note("manner", tag, "at: kinds that do not exist %s" % [k for k in m["at"] if k not in kinds])
    for n in names[1:]:
        if not rows_of[n] and "".join(w.capitalize() for w in n.split("_")) not in react_cpp:
            rep.no("manner", n, "an EManner with no row in manners.json and no React from the C++")


def audit_festivals(rep, kinds, ids, acts):
    fest = dla.Festivals()
    start = dla.START
    starts = collections.defaultdict(list)
    for n in range(366 * dla.YEARS):
        d = start + datetime.timedelta(days=n)
        for f in fest.fests:
            if f["when"].get("rule") == "trigger":
                continue
            if fest.starts_on(f, d):
                starts[f["id"]].append(d)
    fired = set(re.findall(r"Fire\(TEXT\(\"([a-z_]+)\"\)\)", CODE_TEXT))
    gather_modes = {a.get("mode", "mingle") for a, _ in acts if a.get("gather")}
    gather_slots = {a.get("mode", "mingle"): set(a.get("slots") or []) for a, _ in acts if a.get("gather")}
    for f in fest.fests:
        fid = f["id"]
        w = f["when"]
        if w.get("rule") == "trigger":
            if w.get("trigger") not in fired:
                rep.no("festival", fid, "trigger %s: nothing calls Fire(\"%s\")" % (w.get("trigger"), w.get("trigger")))
        elif not starts[fid]:
            rep.no("festival", fid, "never starts in %d years from %s (when %s)" % (dla.YEARS, start, w))
        elif VERBOSE:
            rep.note("festival", fid, "%d times, first %s" % (len(starts[fid]), starts[fid][0]))
        days = max(1, f.get("days", 1))
        for ph in f.get("program", []):
            v = ph.get("venue", "")
            if v not in kinds and v not in ids:
                rep.no("festival", "%s.%s" % (fid, ph.get("id")), "venue %s is no place kind or id of the life: nobody gathers" % v)
            gs = gather_slots.get(ph.get("mode", "mingle"))
            there = PLACE_SLOTS["id"].get(v) if v in ids else PLACE_SLOTS["open"].get(v)
            if gs and there is not None and not (gs & there):
                rep.no("festival", "%s.%s" % (fid, ph.get("id")), "mode %s wants a slot %s, the venue %s has only %s: nobody takes part" % (
                    ph.get("mode"), sorted(gs), v, sorted(there)))
            if ph.get("mode", "mingle") not in gather_modes:
                rep.no("festival", "%s.%s" % (fid, ph.get("id")), "mode %s has no gathering activity" % ph.get("mode"))
            dd = ph.get("day", -1)
            if dd >= days:
                rep.no("festival", "%s.%s" % (fid, ph.get("id")), "day %d of a festival of %d day(s)" % (dd, days))
            hh = ph.get("hours", [0, 24])
            if hh[1] <= hh[0]:
                rep.no("festival", "%s.%s" % (fid, ph.get("id")), "hours %s hold no time" % hh)
    return starts


def audit_street(rep, acts, conds_street):
    asked = set()
    for a, _ in acts:
        if a.get("when"):
            asked.add(a["when"])
    for m in load("manners.json")["manners"]:
        pass
    things = ALL_CPP_TEXT
    for c in conds_street:
        if c in asked:
            continue
        # the things-only conditions (washing on the lines, the leaf piles, whitewashed trunks) are asked for by the street's
        # actors: their name used anywhere besides the names table
        uses = len(re.findall(r"\b%s\b" % re.escape(c), CODE_TEXT))
        camel = "".join(w.capitalize() for w in c.split("_"))
        if uses <= 2 and not re.search(r"LyudStreet::%s\b|ECond::%s\b|\b%s\b" % (camel, camel, camel), CODE_TEXT.replace("enum ECond", "")):
            rep.no("street", c, "a street condition that nothing asks for")
        elif VERBOSE:
            rep.note("street", c, "no activity; used by the things (%d mentions)" % uses)


def audit_animals(rep):
    hdr = ALL_CPP.get(os.path.join(SRC, "Private", "Animals", "AnimalSim.h"), "")
    code = strip_comments("\n".join(t for p, t in ALL_CPP.items() if "Animal" in p or "Pets" in p or "LyudPets" in p))
    for en in ("EAct", "EGoal", "EEvent", "EPet", "ECatDo", "EMoment", "EFriend"):
        m = re.search(r"enum class %s\b[^{]*\{(.*?)\};" % en, hdr, re.S)
        if not m:
            continue
        body = strip_comments(m.group(1))
        vals = [v.strip().split("=")[0].strip() for v in body.split(",")]
        vals = [v for v in vals if v and v not in ("Num", "None")]
        for v in vals:
            refs = re.findall(r"(\S*)\s*%s::%s\b" % (en, v), code)
            # set, returned or emitted: anything but a comparison or a case label
            live = [r for r in refs if not r.endswith("==") and not r.endswith("!=") and r != "case"]
            if not live:
                rep.no("animal", "%s::%s" % (en, v), "never assigned, returned or emitted (%d comparisons only)" % len(refs))


def audit_halls(rep, wx):
    loc = ""
    for p in glob.glob(os.path.join(CONTENT, "Localization", "**", "*.json"), recursive=True):
        if "_en" in os.path.basename(p) or "en." in os.path.basename(p) or True:
            with open(p, encoding="utf-8", errors="replace") as f:
                loc += f.read()
    src = ALL_CPP.get(os.path.join(SRC, "Private", "Transport", "StationLife.cpp"), "")
    hb = re.search(r"const char\* HallBark\([^)]*\)\s*\{(.*?)\n\t\}", src, re.S)
    cb = re.search(r"const char\* CabinBark\([^)]*\)\s*\{(.*?)\n\t\}", src, re.S)
    for kind, m in (("wait", hb), ("ride", cb)):
        if not m:
            continue
        for mood in set(re.findall(r"\"([a-z]+)\"", m.group(1))):
            if "line.transport.%s.%s." % (kind, mood) not in loc:
                rep.no("station", "%s.%s" % (kind, mood), "the mood has no lines line.transport.%s.%s.N" % (kind, mood))
    h = ALL_CPP.get(os.path.join(SRC, "Private", "Transport", "StationLife.h"), "")
    ws = float(re.search(r"WindStop\s*=\s*([\d.]+)f", h).group(1))
    ww = float(re.search(r"WindWarn\s*=\s*([\d.]+)f", h).group(1))
    if wx:
        # the line's wind is WindSpeed * (1 + 0.35 gustiness) (LyudTransport.cpp): the model's mean wind is the low bound
        stop = sum(1 for r in wx if r[3] * 1.35 >= ws)
        warn = sum(1 for r in wx if r[3] * 1.35 >= ww)
        fog = sum(1 for r in wx if r[4] < 1500)
        if not stop:
            rep.no("station", "wait.stopped", "the wind over the line never reaches %.0f m/s in ten model years" % ws)
        if not warn:
            rep.no("station", "wait.wind", "the wind never reaches %.0f m/s" % ww)
        if not fog:
            rep.no("station", "ride.fog", "visibility never under 1.5 km")
        rep.note("station", "moods", "ten model years: %d hours at the wind stop (at most), %d at the worry, %d in fog" % (stop, warn, fog))


def main():
    rep = Report()
    kinds, ids = places()
    folk = people()
    wx = weather()
    conds, street = conditions_set()
    acts = audit_activities(rep, kinds, ids, folk, wx, conds)
    audit_manners(rep, acts, kinds, folk)
    audit_festivals(rep, kinds, ids, acts)
    audit_street(rep, acts, street)
    audit_animals(rep)
    audit_halls(rep, wx)
    total = 0
    for kind in ("activity", "duty", "manner", "festival", "street", "animal", "station"):
        items = rep.never.get(kind, [])
        total += len(items)
        print("== %s: %d never happen" % (kind, len(items)))
        for what, why in items:
            print("  NEVER %-34s %s" % (what, why))
        notes = rep.notes.get(kind, [])
        if notes and (VERBOSE or kind in ("activity", "station")):
            for what, why in notes:
                print("  note  %-34s %s" % (what, why))
    print("never_happens_audit: %d activities, %d manners, %d festivals; %d never happen, %d notes" % (
        len(acts), len(load("manners.json")["manners"]), len(load("festivals.json")["festivals"]), total,
        sum(len(v) for v in rep.notes.values())))
    return 0


if __name__ == "__main__":
    sys.exit(main())
