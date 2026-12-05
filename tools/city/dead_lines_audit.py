#!/usr/bin/env python3
"""Dead lines: written content whose conditions can never all hold, so it is never shown (a report; always exits 0).

    python3 tools/city/dead_lines_audit.py            # the report
    python3 tools/city/dead_lines_audit.py --verbose  # also the lines that are only nearly dead (rare)

What it reads, and the rules it copies (keep them in step with the game's code):

* The weather: the real model (tools/weather/run.sh days, seed 750, ten years from 2026-09-01: Saved/Weather/days.csv) turned
  into the weather words of LyudCity::WeatherBits / TownBarks WeatherWords (rain > 0.2 mm/h and not snow, snow > 0.1 mm/h at
  snow share >= 0.5, fog > 0.45, cold < 2 C, warm > 22 C, clear, wet > 0.4, dry <= 0.1 mm/h). A (month, hour) has a word
  when the model ever gives it then; a line asking for snow in May can never hold.
* The calendar: the game starts 2026-10-20 (UGameCalendar::StartDate); four years of game days are walked, each with its
  date, weekday, days since the start (after/before/every) and the festivals on (FestivalCalendar.cpp StartsOn and At:
  a festival is on from its decor "from" hour of its first day to its "to" hour of its last; ActiveFestivals; a holiday
  today = IsFestivalToday, not the weekly market; the barks' festival = the top-priority one on, ActiveFestival()).
  Moon rules are Meeus as in FestivalCalendar.cpp; trigger festivals (first snow, after a storm) may be any day of their
  season.
* The town's things (Content/City/interiors.json, from tools/city/interiors.py; CityThingsModel.h FLine::Holds,
  IsShut, ActIndexNow): an act's lines are asked only while one of its things is open (hours, days, months; any_hour acts
  always), a closed act's only while its thing is shut; a topic's while a thing offering it is open; a text's pages
  while an act reading it runs. Flags are the cruise's (CruiseModel.h BuildFlagNames, Content/Cruise/cruise.json); a
  cruise flag but cruise_season/cruise_done means the cruise season's months.
* The barks (tools/barks/lines/*.txt; TownBarks.cpp MatchNow): hours, months, weekday, weather, festival, phase.
* The radio (tools/music/content.json; MusicModel.h): each weather advice and weather pool at the hours it is read.
* The paper (tools/paper/strings_src.py): festival stories for festivals that exist; season pools' months.
* Rumours (Content/PeopleData/rumours.json): a kind no rule makes is never going round (barks heard_of, staff lines).
* Duplicate keys in the source JSON (the later silently shadows the earlier) and in the barks' sources.

npc_dialogue.txt's conditions (have:/no:/done:/on:/flag:) are checked by tools/check_quest_talk.py; the bird book's
entries carry no conditions.
"""
import collections
import csv
import datetime
import glob
import json
import math
import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
CONTENT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content")
START = datetime.date(2026, 10, 20)
YEARS = 4
SLOTS = 48                      # half hours
WORDS = ["rain", "snow", "fog", "cold", "warm", "clear", "wet", "dry"]
BIT = {w: 1 << i for i, w in enumerate(WORDS)}
WD = ["mon", "tue", "wed", "thu", "fri", "sat", "sun"]
VERBOSE = "--verbose" in sys.argv


def load(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


# --- the weather ---------------------------------------------------------------------------------------------------

def weather_table():
    """(month, hour) -> set of weather bit sets the model gives then; plus (month, hour) -> radio facts."""
    path = os.path.join(ROOT, "Saved", "Weather", "days.csv")
    try:
        subprocess.run(["sh", os.path.join(ROOT, "tools", "weather", "run.sh"), "days", "2026", "9", "1", "3652"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True, cwd=ROOT)
    except (OSError, subprocess.CalledProcessError):
        if not os.path.exists(path):
            return None, None
    t0 = datetime.datetime(2026, 9, 1)
    bits = collections.defaultdict(set)
    radio = collections.defaultdict(set)
    with open(path) as f:
        for r in csv.DictReader(f):
            d = t0 + datetime.timedelta(hours=float(r["hours"]))
            c, rate, sf = float(r["cloud"]), float(r["rate"]), float(r["snowfrac"])
            fog, t, wet = float(r["fog"]), float(r["temp"]), float(r["wet"])
            b = 0
            b |= BIT["rain"] if rate > 0.2 and sf < 0.5 else 0
            b |= BIT["snow"] if rate > 0.1 and sf >= 0.5 else 0
            b |= BIT["fog"] if fog > 0.45 else 0
            b |= BIT["cold"] if t < 2 else 0
            b |= BIT["warm"] if t > 22 else 0
            b |= BIT["clear"] if c < 0.35 and rate < 0.05 and fog <= 0.45 else 0
            b |= BIT["wet"] if wet > 0.4 else 0
            b |= BIT["dry"] if rate <= 0.1 else 0
            bits[(d.month, d.hour)].add(b)
            # MusicModel.h: the advice and the weather pool
            th, wind = float(r["thunder"]), float(r["wind"])
            if th > 0.3:
                adv, pool = "storm", "storm"
            elif rate > 0.2 and sf >= 0.5:
                adv, pool = "snow", "snow"
            elif rate > 0.2:
                adv, pool = "rain", "rain"
            elif fog > 0.45:
                adv, pool = "fog", ""
            elif wind > 11:
                adv, pool = "wind", ""
            elif t < 2:
                adv, pool = "cold", ""
            elif t > 22:
                adv, pool = "warm", ""
            else:
                adv, pool = "clear", ""
            radio[(d.month, d.hour)].add((adv, pool))
    return bits, radio


# --- the festivals ---------------------------------------------------------------------------------------------------

def orthodox_easter(y):
    a, b, c = y % 4, y % 7, y % 19
    d = (19 * c + 15) % 30
    e = (2 * a + 4 * b - d + 34) % 7
    month = (d + e + 114) // 31
    day = (d + e + 114) % 31 + 1
    return datetime.date(y, month, day) + datetime.timedelta(days=y // 100 - y // 400 - 2)


def western_easter(y):
    a, b, c = y % 19, y // 100, y % 100
    d, e = b // 4, b % 4
    f = (b + 8) // 25
    g = (b - f + 1) // 3
    h = (19 * a + b - d - g + 15) % 30
    i, k = c // 4, c % 4
    l_ = (32 + 2 * e + 2 * i - h - k) % 7
    m = (a + 11 * h + 22 * l_) // 451
    return datetime.date(y, (h + l_ - 7 * m + 114) // 31, (h + l_ - 7 * m + 114) % 31 + 1)


def moon_jde(k, phase):
    kf = k + phase
    T = kf / 1236.85
    T2, T3, T4 = T * T, T * T * T, T * T * T * T
    rad = math.pi / 180
    jde = 2451550.09766 + 29.530588861 * kf + 0.00015437 * T2 - 0.000000150 * T3 + 0.00000000073 * T4
    E = 1.0 - 0.002516 * T - 0.0000074 * T2
    M = (2.5534 + 29.10535670 * kf - 0.0000014 * T2 - 0.00000011 * T3) * rad
    Mp = (201.5643 + 385.81693528 * kf + 0.0107582 * T2 + 0.00001238 * T3 - 0.000000058 * T4) * rad
    F = (160.7108 + 390.67050284 * kf - 0.0016118 * T2 - 0.00000227 * T3 + 0.000000011 * T4) * rad
    Om = (124.7746 - 1.56375588 * kf + 0.0020672 * T2 + 0.00000215 * T3) * rad
    full = phase > 0.25
    s = math.sin
    jde += ((-0.40614 if full else -0.40720) * s(Mp) + (0.17302 if full else 0.17241) * E * s(M)
            + (0.01614 if full else 0.01608) * s(2 * Mp) + (0.01043 if full else 0.01039) * s(2 * F)
            + (0.00734 if full else 0.00739) * E * s(Mp - M) - (0.00515 if full else 0.00514) * E * s(Mp + M)
            + (0.00209 if full else 0.00208) * E * E * s(2 * M) - 0.00111 * s(Mp - 2 * F) - 0.00057 * s(Mp + 2 * F)
            + 0.00056 * E * s(2 * Mp + M) - 0.00042 * s(3 * Mp) + 0.00042 * E * s(M + 2 * F)
            + 0.00038 * E * s(M - 2 * F) - 0.00024 * E * s(2 * Mp - M) - 0.00017 * s(Om))
    return jde


EPOCH = datetime.date(1970, 1, 1)


def moon_on_or_after(frm, phase, tz):
    day0 = (frm - EPOCH).days
    k = math.floor((day0 - 10962.0) / 29.530588861) - 1
    for _ in range(4):
        local = moon_jde(k, phase) - 2440587.5 + tz / 24.0
        day = math.floor(local)
        if day >= day0:
            return EPOCH + datetime.timedelta(days=day)
        k += 1
    return EPOCH + datetime.timedelta(days=day0 + 40)


def nth_weekday(y, m, n, wd):
    if n > 0:
        first = datetime.date(y, m, 1)
        day = 1 + (wd - first.weekday() + 7) % 7 + (n - 1) * 7
        try:
            return datetime.date(y, m, day)
        except ValueError:
            return None
    last = (datetime.date(y + (m == 12), m % 12 + 1, 1) - datetime.timedelta(days=1))
    return last - datetime.timedelta(days=(last.weekday() - wd + 7) % 7)


class Festivals:
    def __init__(self):
        data = load(os.path.join(CONTENT, "PeopleData", "festivals.json"))["festivals"]
        self.fests = data
        self.ids = [f["id"] for f in data]
        self.by_id = {f["id"]: f for f in data}

    def starts_on(self, f, date):
        w = f["when"]
        rule = w.get("rule")
        off = w.get("offset", 0)
        d = date - datetime.timedelta(days=off)
        if w.get("months") and date.month not in w["months"]:
            return False
        if rule == "date":
            return d.month == w["month"] and d.day == w["day"]
        if rule == "nth_weekday":
            return d.month == w["month"] and nth_weekday(d.year, w["month"], w.get("nth", 1), w["weekday"]) == d
        if rule == "weekday_on_after":
            frm = datetime.date(d.year, w["month"], w["day"])
            return frm + datetime.timedelta(days=(w["weekday"] - frm.weekday()) % 7) == d
        if rule in ("easter_orthodox", "easter_western"):
            fn = orthodox_easter if rule == "easter_orthodox" else western_easter
            return any(fn(y) + datetime.timedelta(days=off) == date for y in (date.year - 1, date.year, date.year + 1))
        if rule in ("new_moon", "full_moon"):
            for y in (d.year - 1, d.year):
                frm = datetime.date(y, w["month"], w["day"])
                moon = moon_on_or_after(frm, 0.5 if rule == "full_moon" else 0.0, w.get("tz", 0))
                if moon == d and (moon - frm).days < w.get("window", 30):
                    return True
            return False
        if rule == "weekly":
            return d.weekday() in w.get("weekdays", [])
        if rule == "trigger":
            # fired by the game: the first lying snow of a winter (October to April), the morning after a gale
            if w.get("trigger") == "first_snow":
                return date.month in (10, 11, 12, 1, 2, 3, 4)
            return True
        return False

    def active_slots(self, date):
        """slot -> list of festival ids on (priority order), slot -> holiday today (IsFestivalToday)."""
        on = [[] for _ in range(SLOTS)]
        holiday = [False] * SLOTS
        for f in self.fests:
            days = max(1, f.get("days", 1))
            dec = f.get("decor", {})
            dfrom, dto = dec.get("from", 8.0), dec.get("to", 24.0)
            end = (days - 1) * 24.0 + dto
            for back in range(-1, days + 1):
                start = date - datetime.timedelta(days=back)
                if not self.starts_on(f, start):
                    continue
                for s in range(SLOTS):
                    rel = back * 24.0 + s / 2.0
                    if dfrom <= rel < end and f["id"] not in on[s]:
                        on[s].append(f["id"])
                    if f["when"].get("rule") != "weekly" and (0 <= back < days or (0 <= rel < end)):
                        holiday[s] = True
        prio = {f["id"]: (-f.get("priority", 0), i) for i, f in enumerate(self.fests)}
        for s in range(SLOTS):
            on[s].sort(key=lambda i: prio[i])
        return on, holiday


# --- the calendar ----------------------------------------------------------------------------------------------------

class Day:
    __slots__ = ("since", "month", "md", "wd", "on", "holiday")


def calendar(fest):
    days = []
    for n in range(366 * YEARS):
        date = START + datetime.timedelta(days=n)
        d = Day()
        d.since, d.month, d.md, d.wd = n, date.month, date.month * 100 + date.day, date.weekday()
        d.on, d.holiday = fest.active_slots(date)
        days.append(d)
    return days


# --- a line's conditions ---------------------------------------------------------------------------------------------

def days_mask(text):
    """'mon-fri', 'sat,sun', 'fri-mon', 'tue-sun' -> 7-bit mask (as interiors.py / the model read it)."""
    if not text:
        return 0x7F
    mask = 0
    for part in str(text).split(","):
        part = part.strip()
        if "-" in part:
            a, b = part.split("-", 1)
            i, j = WD.index(a), WD.index(b)
            k = i
            while True:
                mask |= 1 << k
                if k == j:
                    break
                k = (k + 1) % 7
        elif part in WD:
            mask |= 1 << WD.index(part)
    return mask


def in_hours(h, o, c):
    if c - o >= 24 or (o <= 0 and c >= 24):
        return True
    o, c = (o + 48) % 24, (c + 48) % 24
    if o == c:
        return True
    return o <= h < c if o < c else (h >= o or h < c)


def md_of(text):
    m, d = text.split("-")
    return int(m) * 100 + int(d)


class Cond:
    """The time-like part of a line's conditions (what this audit can decide); the rest holds somewhere."""

    def __init__(self, line, flag_months=None):
        self.ok = True
        if not isinstance(line, dict):
            line = {}
        self.hours = line.get("h")
        self.days = days_mask(line.get("d"))
        dt = line.get("date")
        if isinstance(dt, str):
            dt = [dt, dt]
        self.date = (md_of(dt[0]), md_of(dt[1])) if dt else None
        self.after = line.get("after", 0) or 0
        self.before = line.get("before", 0) or 0
        ev = line.get("every")
        self.every = tuple(ev) if ev and ev[0] > 1 else None
        fe = line.get("festival")
        self.fest = None if fe is None else (fe if isinstance(fe, list) else [fe])
        w = line.get("weather")
        ws = [w] if isinstance(w, str) else (w or [])
        self.wyes = sum(BIT.get(x, 0) for x in ws if not x.startswith("!"))
        self.wno = sum(BIT.get(x[1:], 0) for x in ws if x.startswith("!"))
        self.wbad = [x for x in ws if x.lstrip("!") not in BIT]
        self.months = flag_months

    def day_ok(self, d):
        if self.months is not None and d.month not in self.months:
            return False
        if not (self.days >> d.wd) & 1:
            return False
        if self.date:
            a, b = self.date
            if not (a <= d.md <= b if a <= b else (d.md >= a or d.md <= b)):
                return False
        if self.after and d.since < self.after:
            return False
        if self.before and d.since >= self.before:
            return False
        if self.every and d.since % self.every[0] != self.every[1]:
            return False
        return True

    def slot_ok(self, d, s, wbits):
        h = s / 2.0
        if self.hours and not in_hours(h, self.hours[0], self.hours[1]):
            return False
        if self.fest is not None:
            f = self.fest
            if f == ["any"]:
                if not d.holiday[s]:
                    return False
            elif f == ["none"]:
                if d.holiday[s]:
                    return False
            elif not any(x in d.on[s] for x in f):
                return False
        if (self.wyes or self.wno) and wbits is not None:
            ok = False
            for b in wbits.get((d.month, int(h)), ()):
                if (not self.wyes or b & self.wyes) and not b & self.wno:
                    ok = True
                    break
            if not ok:
                return False
        return True


class Box:
    """When a line may be asked: months (None: all), weekdays mask, hours [open, close) or None."""

    def __init__(self, months=None, days=0x7F, hours=None):
        self.months, self.days, self.hours = months, days, hours

    def day_ok(self, d):
        return (self.months is None or d.month in self.months) and (self.days >> d.wd) & 1

    def slot_ok(self, s):
        return self.hours is None or in_hours(s / 2.0, self.hours[0], self.hours[1])


ALWAYS = [Box()]


def possible(cond, boxes, cal, wbits):
    """Some game day and half hour inside one of the boxes where the conditions hold."""
    if cond.wbad:
        return False
    for box in boxes:
        for d in cal:
            if not box.day_ok(d) or not cond.day_ok(d):
                continue
            for s in range(SLOTS):
                if box.slot_ok(s) and cond.slot_ok(d, s, wbits):
                    return True
    return False


def why(cond, boxes, cal, wbits):
    """A short reason for a dead line: the first condition that, dropped, lets it hold."""
    tries = [("weather", "wyes"), ("weather", "wno"), ("festival", "fest"), ("hours", "hours"), ("weekdays", "days"),
             ("date", "date"), ("after/before", "before"), ("every", "every"), ("season of its flag", "months")]
    if cond.wbad:
        return "weather word not in the game's list: %s" % ",".join(cond.wbad)
    for name, attr in tries:
        keep = getattr(cond, attr)
        if not keep:
            continue
        setattr(cond, attr, 0x7F if attr == "days" else (0 if attr in ("wyes", "wno", "before") else None))
        ok = possible(cond, boxes, cal, wbits)
        setattr(cond, attr, keep)
        if ok:
            return name
    return "several conditions together"


# --- the town's things ---------------------------------------------------------------------------------------------

def thing_boxes(t):
    """The open box of a thing and its closed boxes (IsShut)."""
    months = set(t["months"]) if t.get("months") else None
    days = days_mask(t.get("days")) if t.get("hours") else 0x7F
    hours = t.get("hours")
    has_hours = bool(hours) and not (hours[1] - hours[0] >= 24 or (hours[0] <= 0 and hours[1] >= 24))
    open_box = Box(months, days if has_hours else 0x7F, hours if has_hours else None)
    shut = []
    if t.get("broken"):
        shut = [Box()]
    else:
        if months is not None:
            shut.append(Box(set(range(1, 13)) - months))
        if has_hours:
            if days != 0x7F:
                shut.append(Box(months, 0x7F & ~days))
            shut.append(Box(months, days, [hours[1], hours[0]]))
    return open_box, shut


def line_items(lines):
    """Each line of a line list or a text's pages (alternatives flattened)."""
    for l in lines or []:
        if isinstance(l, list):
            for x in l:
                yield x
        else:
            yield l


def interiors_audit(cal, wbits, rumour_kinds, report):
    data = load(os.path.join(CONTENT, "City", "interiors.json"))
    acts, topics, texts = data["acts"], data["topics"], data["texts"]
    cruise = load(os.path.join(CONTENT, "Cruise", "cruise.json"))
    s_from, s_to = cruise["season"]["from"], cruise["season"]["to"]
    m0, m1 = int(s_from[:2]), int(s_to[:2])
    season = set(range(m0, m1 + 1)) if m0 <= m1 else set(range(m0, 13)) | set(range(1, m1 + 1))
    flags = {"cruise_season", "cruise_voyage", "cruise_boarding", "cruise_landing", "cruise_has_ticket", "cruise_can_board",
             "cruise_aboard", "cruise_day1", "cruise_day2", "cruise_day3", "cruise_underway", "cruise_circling",
             "cruise_anchor", "cruise_port", "cruise_class_hold", "cruise_class_std", "cruise_class_lux", "cruise_night",
             "cruise_done", "cruise_ashore_stop", "cruise_ashore_open"}
    flags |= {"cruise_ev_" + e["id"] for e in cruise.get("events", [])}
    flags |= {"cruise_at_" + i["id"] for i in cruise.get("islands", [])}

    def flag_months(line):
        if not isinstance(line, dict) or "flag" not in line:
            return None, []
        v = line["flag"]
        names = [v] if isinstance(v, str) else v
        bad = [n for n in names if n.lstrip("!") not in flags]
        # a flag of the cruise on board (not the season's, not "done", which stays) is only set in the cruise season
        inseason = any(n.startswith("cruise_") and n not in ("cruise_done", "cruise_has_ticket") and not n.startswith("!")
                       for n in names)
        return (season if inseason else None), bad

    # where each act runs
    boxes = collections.defaultdict(list)
    for t in data["things"]:
        open_box, shut = thing_boxes(t)
        a = t.get("act")
        if a in acts:
            boxes[a].append(Box() if acts[a].get("any_hour") else open_box)
        c = t.get("closed")
        if c:
            c = c if c in acts else "_closed:" + c
            if c in acts:
                boxes[c] += shut
        for tp in t.get("topics", []) or []:
            boxes["topic:" + tp].append(open_box)
        if a in acts:
            for tp in acts[a].get("topics", []) or []:
                boxes["topic:" + tp].append(Box() if acts[a].get("any_hour") else open_box)
            ac = acts[a].get("closed")
            if ac and not c:
                ac = ac if ac in acts else "_closed:" + ac
                if ac in acts:
                    boxes[ac] += shut
    # acts behind others (a stay's no_stay, a flag's no_flag, curfew acts) and acts the code opens: any time
    for k, a in acts.items():
        for ref in ("no_stay", "no_flag"):
            r = a.get(ref)
            if r in acts:
                boxes[r] += boxes.get(k, []) or ALWAYS
    for k, a in acts.items():
        rd = a.get("read")
        ids = (rd.get("texts", []) if isinstance(rd, dict) else [rd]) if rd else []
        for tid in ids:
            boxes["text:" + tid] += boxes.get(k, []) or ALWAYS

    dead = []
    checked = 0
    stamps = {(c, p) for c, v in data["collections"].items() for p in (v.get("pieces") or [])}

    def check(where, owner, line, ctx, extra=None):
        nonlocal checked
        checked += 1
        months, badflags = flag_months(line)
        key = line if isinstance(line, str) else line.get("k")
        if badflags:
            dead.append((where, owner, key, "flag nothing sets: %s" % ",".join(badflags)))
            return
        if isinstance(line, dict) and line.get("rumour"):
            r = line["rumour"].lstrip("!")
            if r != "any" and r not in rumour_kinds and not line["rumour"].startswith("!"):
                dead.append((where, owner, key, "rumour kind no rule makes: %s" % r))
                return
        if isinstance(line, dict) and line.get("have"):
            c, _, p = line["have"].partition("/")
            if c in data["collections"] and (c, p) not in stamps and data["collections"][c].get("pieces"):
                dead.append((where, owner, key, "stamp not in its collection: %s" % line["have"]))
                return
        merged = dict(line) if isinstance(line, dict) else {}
        if extra:
            for f in ("h", "d", "date", "after", "before", "every", "festival", "weather"):
                if f in extra and f not in merged:
                    merged[f] = extra[f]
        cond = Cond(merged, months)
        if not possible(cond, ctx or ALWAYS, cal, wbits):
            dead.append((where, owner, key, why(cond, ctx or ALWAYS, cal, wbits)))

    for k, a in acts.items():
        ctx = boxes.get(k)
        for l in a.get("lines", []):
            check("act", k, l, ctx)
    for tid, tp in topics.items():
        ctx = ALWAYS if tp.get("everywhere") else boxes.get("topic:" + tid)
        check("topic", tid, tp, ctx)
        for l in tp.get("lines", []):
            check("topic", tid, l, ctx, extra=tp)
    for tid, tx in texts.items():
        ctx = boxes.get("text:" + tid)
        for l in line_items(tx.get("pages")):
            check("text", tid, l, ctx)
    report["interiors"] = (checked, dead)


# --- the barks -------------------------------------------------------------------------------------------------------

def parse_ranges(text):
    out = []
    for tok in text.replace(",", " ").split():
        if "-" in tok[1:]:
            a, b = tok.split("-", 1) if not tok.startswith("-") else (tok, tok)
            out.append((float(a), float(b), False))
        else:
            out.append((float(tok), float(tok), True))
    return out


def ranges_has(rs, v, hours):
    for a, b, single in rs:
        if single:
            if (a <= v < a + 1) if hours else v == a:
                return True
        elif a <= b:
            if a <= v and (v < b if hours else v <= b):
                return True
        elif v >= a or (v < b if hours else v <= b):
            return True
    return False


def values(text):
    yes, no = [], []
    for v in text.replace(",", " ").replace("|", " ").split():
        (no if v.startswith("!") else yes).append(v.lstrip("!"))
    return yes, no


def match(yes, no, have):
    """TownBarks FValues::Match on a list (weather words) or a single value."""
    have = [h for h in (have if isinstance(have, list) else [have]) if h]
    for h in have:
        if h in no or "any" in no:
            return False
    if not yes:
        return True
    return any(h in yes or "any" in yes for h in have)


def barks_audit(cal, wbits, fest, rumour_kinds, report):
    sets, dups, seen = [], [], {}
    for path in sorted(glob.glob(os.path.join(ROOT, "tools", "barks", "lines", "*.txt"))):
        cur = None
        for n, raw in enumerate(open(path, encoding="utf-8"), 1):
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            m = re.match(r"^\[(.+)\]$", line)
            if m:
                cur = {"name": m.group(1), "file": os.path.basename(path), "keys": []}
                sets.append(cur)
                continue
            if cur is None:
                continue
            if line.startswith(("say ", "a ", "b ", "c ", "d ")) and "|" in line:
                key = line.split("|", 1)[0].split(None, 1)[1].strip()
                cur["keys"].append(key)
                if key in seen:
                    dups.append((key, seen[key], "%s:%d" % (os.path.basename(path), n)))
                seen[key] = "%s:%d" % (os.path.basename(path), n)
                continue
            if "=" in line:
                k, v = [x.strip() for x in line.split("=", 1)]
                cur[k] = v
    phases = {f["id"]: {p["id"]: p for p in f.get("program", [])} for f in fest.fests}
    triggers = {f["id"] for f in fest.fests if f["when"].get("rule") == "trigger"}
    # TownTalk.cpp adds the wind's words (WindWords) and the sky's show (UPeopleLifeSubsystem::GetSkyShow) to the weather
    extra = {"windy", "calm", "aurora", "rainbow", "fireworks", "sky_lanterns"}
    dead = []
    for s in sets:
        reason = None
        hours = parse_ranges(s["hours"]) if "hours" in s else None
        months = parse_ranges(s["months"]) if "months" in s else None
        wdy, wdn = values(s.get("weekday", ""))
        wy, wn = values(s.get("weather", ""))
        fy, fn = values(s.get("festival", ""))
        py, pn = values(s.get("phase", ""))
        hy, hn = values(s.get("heard_of", ""))
        bad = [w for w in wy + wn if (w not in BIT or w == "dry") and w not in extra]
        if bad:
            reason = "weather word the barks never have: %s" % ",".join(bad)
        badf = [f for f in fy if f != "any" and f not in fest.by_id]
        if badf:
            reason = "festival not in festivals.json: %s" % ",".join(badf)
        badh = [h for h in hy if h != "any" and h not in rumour_kinds]
        if badh:
            reason = "rumour kind no rule makes: %s" % ",".join(badh)
        if py and fy and "any" not in fy:
            known = set().union(*(phases.get(f, {}).keys() for f in fy)) | {"eve"}
            if not any(p in known for p in py):
                reason = "phase not in the festival's program: %s" % ",".join(py)
        if reason is None and (hours or months or wdy or wdn or wy or wn or fy or fn or py):
            ok = False
            for d in cal:
                if months and not ranges_has(months, d.month, False):
                    continue
                if (wdy or wdn) and not match(wdy, wdn, WD[d.wd]):
                    continue
                for sl in range(SLOTS):
                    h = sl / 2.0
                    if hours and not ranges_has(hours, h, True):
                        continue
                    # the top festival on (ActiveFestival); a trigger festival (first snow, amber morning) fires on few
                    # days, so it may be the top one but never stands in for the calendar's on every day
                    plain = [f for f in d.on[sl] if f not in triggers]
                    tops = ([plain[0]] if plain else [""]) + [f for f in d.on[sl] if f in triggers]
                    tops = [t for t in tops if not (fy or fn) or match(fy, fn, t)]
                    if py:
                        tops = [t for t in tops if t and any(p["id"] in py for p in fest.by_id[t].get("program", []))]
                    if not tops:
                        continue
                    if (wy or wn) and not any(w in extra for w in wy):
                        if not any(match(wy, wn, [w for w in WORDS if b & BIT[w] and w != "dry"])
                                   for b in wbits.get((d.month, int(h)), ())):
                            continue
                    ok = True
                    break
                if ok:
                    break
            if not ok:
                reason = "never: " + ", ".join("%s = %s" % (k, s[k]) for k in ("hours", "months", "weekday", "weather", "festival", "phase") if k in s)
        if reason:
            dead.append((s["file"], s["name"], len(s["keys"]), reason))
    report["barks"] = (len(sets), dead, dups)


# --- the radio, the paper, rumours, duplicate keys ----------------------------------------------------------------------

def radio_audit(radio, report):
    m = load(os.path.join(ROOT, "tools", "music", "content.json"))
    st = m["station"]
    weather_hours = [int(s["at"][:2]) for s in st["schedule"] if s["kind"] == "weather"]
    music_hours = set()
    sched = sorted(st["schedule"], key=lambda s: s["at"])
    for i, s in enumerate(sched):
        if s["kind"] == "music" and s.get("pool") not in ("electronic", "records"):
            h0 = int(s["at"][:2])
            h1 = int(sched[(i + 1) % len(sched)]["at"][:2])
            h = h0
            while h != h1:
                music_hours.add(h)
                h = (h + 1) % 24
    dead = []
    advices = ["rain", "snow", "fog", "cold", "warm", "clear", "wind", "storm"]
    for a in advices:
        if not any(x[0] == a for mo in range(1, 13) for h in weather_hours for x in radio.get((mo, h), ())):
            dead.append(("music.radio.weather.advice." + a, "never at the weather hours %s" % weather_hours))
    pools = collections.defaultdict(list)
    for tid, t in m["tracks"].items():
        for p in t.get("pools", []):
            pools[p].append(tid)
    for word, pool in st["weather_pools"].items():
        if not pools.get(pool):
            dead.append(("weather pool " + word, "no track in pool %s" % pool))
        elif not any(x[1] == word for mo in range(1, 13) for h in music_hours for x in radio.get((mo, h), ())):
            dead.append(("weather pool " + word, "that weather never comes in a music hour"))
    report["radio"] = (len(advices) + len(st["weather_pools"]), dead)


def paper_audit(fest, report):
    sys.path.insert(0, os.path.join(ROOT, "tools", "paper"))
    import strings_src as src
    dead = []
    n = 0
    for name in ("FEST", "FEST_SAIL"):
        for fid in getattr(src, name, {}):
            n += 1
            if fid not in fest.by_id and not fid.startswith("sail"):
                dead.append(("paper.fest.%s" % fid, "festival not in festivals.json"))
    for name in ("FRONTS", "TOWN", "ADS"):
        for i, row in enumerate(getattr(src, name, []), 1):
            n += 1
            mo = row[3] if len(row) > 3 else None
            if mo is not None and (not mo or any(not 1 <= x <= 12 for x in mo)):
                dead.append(("%s row %d" % (name, i), "months %s" % mo))
    report["paper"] = (n, dead)


def rumour_kinds_of():
    r = load(os.path.join(CONTENT, "PeopleData", "rumours.json"))
    made = {rule["kind"] for rule in r["rules"]}
    return made, [k for k in r["kinds"] if k not in made]


def dup_keys(report):
    files = sorted(glob.glob(os.path.join(ROOT, "tools", "city", "content", "*.json"))
                   + glob.glob(os.path.join(ROOT, "tools", "city", "content", "strings", "*.json"))
                   + [os.path.join(ROOT, "tools", "music", "content.json"), os.path.join(ROOT, "tools", "music", "strings.json"),
                      os.path.join(CONTENT, "PeopleData", "festivals.json"), os.path.join(CONTENT, "PeopleData", "rumours.json")])
    found = []

    def hook(path):
        def h(pairs):
            seen = set()
            for k, _v in pairs:
                if k in seen:
                    found.append((os.path.relpath(path, ROOT), k))
                seen.add(k)
            return dict(pairs)
        return h

    for p in files:
        if os.path.exists(p):
            with open(p, encoding="utf-8") as f:
                json.load(f, object_pairs_hook=hook(p))
    report["dups"] = (len(files), found)


# --- main ------------------------------------------------------------------------------------------------------------

def main():
    wbits, radio = weather_table()
    if wbits is None:
        print("dead_lines_audit: no weather model (clang++ and tools/weather), weather conditions not checked")
    fest = Festivals()
    cal = calendar(fest)
    made, unmade = rumour_kinds_of()
    report = {}
    interiors_audit(cal, wbits, made, report)
    barks_audit(cal, wbits or {}, fest, made, report)
    if radio:
        radio_audit(radio, report)
    paper_audit(fest, report)
    dup_keys(report)

    print("dead_lines_audit: content whose conditions can never all hold (start %s, %d game years, weather seed 750)" % (START, YEARS))
    if wbits:
        snow = sorted({m for (m, _h), bs in wbits.items() if any(b & BIT["snow"] for b in bs)})
        cold = sorted({m for (m, _h), bs in wbits.items() if any(b & BIT["cold"] for b in bs)})
        warm = sorted({m for (m, _h), bs in wbits.items() if any(b & BIT["warm"] for b in bs)})
        print("  weather model: snow falls in months %s, cold (< 2 C) in %s, warm (> 22 C) in %s" % (snow, cold, warm))
    n, dead = report["interiors"]
    print("\n== town things (interiors.json: act lines, topics, texts): %d lines checked, %d dead" % (n, len(dead)))
    for where, owner, key, r in sorted(dead):
        print("  %-5s %-34s %-48s %s" % (where, owner, key, r))
    n, dead, dups = report["barks"]
    print("\n== barks (tools/barks/lines): %d sets checked, %d dead, %d duplicate keys" % (n, len(dead), len(dups)))
    for f, name, k, r in dead:
        print("  %-26s [%s] (%d lines) %s" % (f, name, k, r))
    for key, a, b in dups:
        print("  duplicate key %s: %s and %s" % (key, a, b))
    if "radio" in report:
        n, dead = report["radio"]
        print("\n== radio (tools/music/content.json): %d weather words checked, %d dead" % (n, len(dead)))
        for k, r in dead:
            print("  %s: %s" % (k, r))
    n, dead = report["paper"]
    print("\n== paper (tools/paper/strings_src.py): %d entries checked, %d dead" % (n, len(dead)))
    for k, r in dead:
        print("  %s: %s" % (k, r))
    print("\n== rumours (rumours.json): %d kinds, %d that no rule makes%s" % (len(made) + len(unmade), len(unmade),
                                                                        (": " + ", ".join(unmade)) if unmade else ""))
    n, found = report["dups"]
    print("\n== duplicate JSON keys (the later shadows the earlier): %d files, %d keys" % (n, len(found)))
    for p, k in found:
        print("  %s: %s" % (p, k))
    print("\n(npc_dialogue.txt conditions: tools/check_quest_talk.py)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
