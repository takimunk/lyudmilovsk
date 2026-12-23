#!/usr/bin/env python3
"""The player who ONLY feeds birds (tools/firstdays/README.md; docs/audits/first_days_birds_1222.md).

After the awakening (2026-10-20 16:00, the club computer, the owner) they buy feed with what money they have and spend three
days feeding (F palm, G throw) at the bird places and at a feeder of their own by the Academgorodok grocery, with the guide
(B) once they can buy it and the bird book (K).

Two passes. The driver (firstdays.py: the clock, the routes, the cable car, the quest engine, who sells what when) plays the
route: where the player stands when, which sellers they pass while open, which quest rewards come. Then the birds: the
game's own bird life (Private/Birds/BirdSim.cpp, built with tools/firstdays/birds_days.cpp) is run over the same three
days with the player stood at those places, crouching with the palm out when birds wait round, throwing a handful when none
come; it decides who notices the feed, who comes, whose trust grows, who eats from the palm, how much feed goes and so how
much money (the feed's purse is the bird pass's: bags bought until there are 15 handfuls, at most three a seller).

    python3 tools/firstdays/firstdays.py --player birds [--check]          the suite's row (~4 min: the bird life, 3 days; --check adds ~2 min: the first eat over 1000 seeds)
    python3 tools/firstdays/firstdays.py --player birds:SavesForFeeder     the player who keeps the start money for the feeder
    python3 tools/firstdays/birds.py [--check] [--feeder]                  the same, without the driver's hour table

The balance is NOT this file's: checks() asserts what the game does TODAY (Dima 2026-11-01: feed only makes birds notice and
come closer; the palm still needs trust built up; shy species keep off), so that a change to the feed's balance shows here
as a failed row. A failure means the balance moved: decide it on purpose, then move the number in LOCK, never the other way.
"""
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import firstdays as F  # noqa: E402

ROOT = F.ROOT
CONTENT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content")
SRC = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source", "Lyudmilovsk")
OUT = os.path.join(ROOT, "Saved", "FirstDays")
PORTAL = 7.9            # map metres -> Unreal metres: y + portal_face_y (docs/world_map.md)
DAY0 = F.START.replace(hour=0, minute=0)
DUSK = 17.25            # the birds go to roost round sunset (17:24-17:28 these days): the bird player goes home
SHY = {"SongThrush", "Fieldfare", "Waxwing", "WhiteWagtail", "GreyHeron", "Cormorant", "Sparrowhawk", "Peregrine", "MuteSwan"}

# today's balance, locked (module doc; docs/audits/first_days_birds_1222.md "Checks" has the run each came from)
LOCK = {
    "day1_species_come_min": 2,        # day 1: at least this many species come to the feed (club door, beach)
    "first_palm_s_max": 600,           # the first bird on the palm comes within this much palm time (s; a still, crouched player)
    "friends_max": 60,                 # three days give at most this many friends
    "handfuls_per_day_max": 45,        # feed used in a day at most (a handful a bird on the palm, one a throw)
    "shy_on_palm": 0,                  # shy species never eat from the palm in three days
}

# The first bird on the palm, over a FIXED set of the bird life's seeds (not one seed). Why: the palm time to the first eat
# is bimodal over seeds. When a trusting bird is already waiting at the club door, it eats after ~10-20 s of palm; else the
# first eat comes after ~40-50 s. Seeds 1-3000 (measured 2026-12-23):
# before PR #281 min 4 s, median 45 s, 21.9% under 20 s; after #281 min 4 s, median 44 s, 24.2% under 20 s. The old lock
# (first eat >= 20 s on the single seed 20261024) passed or failed on which mode that one seed landed in, not on the
# balance: on batch11 the seed lands in the fast mode and the row failed, though the distribution barely moved. The rule it guards (Dima): feeding must not get
# too easy, i.e. the palm still needs trust built up. So the lock is on the distribution: the median stays in the slow mode
# and the fast mode stays a minority. Seeds 1..FIRST_EAT_SEEDS (fixed, run in parallel, results in seed order: the same every
# run), each stopped at its first eat or after FIRST_EAT_CAP s of palm (enough: both limits sit under the cap), ~2 min on 4
# cores. On batch11: min 8, p10 14, median 44 s, 24.2% under 20 s (the same as over 1-3000; smaller sets swing 24.8-26%).
# The fraction's margin is thin on purpose: #281 already moved it 21.9 -> 24.2%, and the next step towards easy feeding
# should be a decision, not a drift. Feeding made easier, e.g. trust gained twice as fast (BirdSim.cpp's palm trust rate
# 0.05 -> 0.10, a local trial): median 24 s, 39.4% under 20 s, both limits fail.
FIRST_EAT_SEEDS = 1000                 # seeds 1..N, in order
FIRST_EAT_CAP = 60                     # a seed's run stops after this much palm with no eat (counts as >= 60 s: over the median)
FIRST_EAT_LOCK = {
    "median_s_min": 40,                # median palm time to the first eat, at least (s)
    "under_20s_frac_max": 0.25,        # fraction of seeds whose first eat comes under 20 s of palm, below this
}


def hour_of(dt):
    return (dt - DAY0).total_seconds() / 3600.0


def ue(xy, dx=0.0, dy=0.0):
    return xy[0] + dx, xy[1] + PORTAL + dy


def load(rel):
    with open(os.path.join(CONTENT, rel), encoding="utf-8") as f:
        return json.load(f)


def strings(lang="en"):
    """Every string table of a language, merged (key -> text)."""
    out = {}
    base = os.path.join(CONTENT, "Localization")
    paths = [os.path.join(base, "strings_%s.json" % lang)]
    for d in sorted(os.listdir(base)):
        p = os.path.join(base, d, "strings_%s.json" % lang)
        if os.path.isfile(p):
            paths.append(p)
    for p in paths:
        with open(p, encoding="utf-8") as f:
            j = json.load(f)
        out.update({k: v for k, v in j.get("strings", j).items() if isinstance(v, str)})
    return out


def feed_like():
    return load("BirdsData/feeds.json")["feeds"]["bird_feed"]


def bag_count(item, where_kind, person=None):
    """Handfuls a bag holds where it is sold (counters.json count; the booth's FeedCount)."""
    if where_kind == "counter":
        for c in load("PeopleData/counters.json")["counters"]:
            if c["person"] == person:
                for g in c["goods"]:
                    if g["item"] == item:
                        return int(g.get("count", 1))
    if where_kind == "booth":
        with open(os.path.join(SRC, "Public", "BoothOwner.h"), encoding="utf-8") as f:
            m = re.search(r"FeedCount = (\d+);", f.read())
        return int(m.group(1)) if m else 5
    return 5


def start_feed():
    with open(os.path.join(SRC, "Private", "LyudInventory.cpp"), encoding="utf-8") as f:
        m = re.search(r'CVarStartFeed\(TEXT\("lyud.StartFeed"\), (\d+)', f.read())
    return int(m.group(1)) if m else 0


class Player:
    """The bird player's route. Each act() does one step of the day's script."""
    name = "birds"
    saves_for_feeder = False

    def begin(self, g):
        self.segs = []          # (kind, t0, t1, (x, y) Unreal m, place)
        self.trades = []        # ("buy", t, price, handfuls, where) | ("pay", t, price, item) | ("earn", t, n, why)
        self.shut = []          # sellers found shut when the script wanted them
        self.steps = self.script()
        self.res = None
        self.money_seen = 0

    def script(self):
        """(day, step...) in order; a stay runs until its clock hour (none when the clock is already past it)."""
        s = []
        # day 1, Tuesday from 16:00: the computer, the owner (his window sells feed), the club door, the beach below
        s += [(1, "event", "leave_computer"), (1, "talk", "owner")]
        if not self.saves_for_feeder:
            s += [(1, "shop", "bird_feed", "booth")]
        s += [(1, "stay", "club_door", 17.0, "feed", (0.0, 4.0)), (1, "stay", "beach", DUSK, "feed", (0.0, 0.0)), (1, "sleep",)]
        # day 2, Wednesday: the door at 8, down to the Academgorodok: the grocery's feeder, the library's guide, the town, back
        if not self.saves_for_feeder:
            s += [(2, "shop", "bird_feed", "machine")]
        s += [(2, "stay", "club_door", 9.0, "feed", (0.0, 4.0)),
              (2, "go", "cable_upper"), (2, "go", "cable_lower"),          # down by the cable car, as the journal says
              (2, "shop", "feeder", "counter"), (2, "shop", "bird_feed", "counter"),
              (2, "stay", "@grocery", 11.5, "feeder", (8.0, 6.0)),
              (2, "shop", "bird_guide", "counter"),
              (2, "stay", "square", 13.5, "feed", (0.0, 0.0)), (2, "stay", "promenade", 14.5, "feed", (0.0, 0.0)),
              (2, "shop", "feeder", "counter"), (2, "shop", "bird_feed", "counter"),
              (2, "stay", "@grocery", DUSK - 0.4, "feeder", (8.0, 6.0)),
              (2, "go", "club_door"), (2, "shop", "bird_feed", "booth"), (2, "sleep",)]
        # day 3, Thursday: the door, the beach, the hide by the reeds, the feeder again, the guide if the money came, the door
        s += [(3, "stay", "club_door", 9.0, "feed", (0.0, 4.0)), (3, "stay", "beach", 9.75, "feed", (0.0, 0.0)),
              (3, "stay", "bird_hide", 11.0, "feed", (0.0, 0.0)),
              (3, "shop", "bird_feed", "counter"), (3, "stay", "@grocery", 14.0, "feeder", (8.0, 6.0)),
              (3, "shop", "bird_guide", "counter"), (3, "go", "club_door"), (3, "shop", "bird_feed", "booth"),
              (3, "stay", "club_door", DUSK, "feed", (0.0, 4.0)), (3, "sleep",)]
        return s

    def where(self, g, place):
        if place == "@grocery":
            ways = g.w.counter_ways("feeder", g.now)
            return ways[0].xy if ways else (g.w.places["academ"]["x"], g.w.places["academ"]["y"])
        pl = g.w.places[place]
        return pl["x"], pl["y"]

    def rewards(self, g):
        for dt, n, why in g.money[self.money_seen:]:
            if n > 0:
                self.trades.append(("earn", hour_of(dt), n, why.replace(" ", "_")))
        self.money_seen = len(g.money)

    def act(self, g):
        if not self.steps:
            g.sleep()
            return
        step = self.steps[0]
        if step[0] > g.day:
            g.sleep()           # the script's next day: the night
            return
        self.steps.pop(0)
        kind = step[1]
        if kind == "event":
            g.event(step[2], "", 1)
        elif kind == "talk":
            g.talk(step[2])
        elif kind == "sleep":
            g.sleep()
        elif kind == "go":
            g.go(self.where(g, step[2]), step[2])
        elif kind == "shop":
            item, how = step[2], step[3]
            ways = [w for w in g.item_ways(item, g.now) if w.kind == how]
            open_ways = sorted([w for w in ways if w.open_now], key=lambda w: F.dist(w.xy, g.xy))
            if not open_ways:
                self.shut.append("%s %s: %s" % (F.fmt_t(g.now), item, ways[0].why if ways else "nobody sells it"))
                return
            w = open_ways[0]
            g.go(w.xy, w.label)
            g.advance(2)
            t = hour_of(g.now)
            if item == "bird_feed":
                self.trades.append(("buy", t, w.price, getattr(w, "count", 0) or bag_count(item, w.kind, w.person), how))
            else:
                self.trades.append(("pay", t, w.price, item))
            g.say("bird player at %s: %s %d r (paid in the bird pass)" % (w.label, item, w.price))
        elif kind == "stay":
            place, until, stay, off = step[2], step[3], step[4], step[5]
            xy = self.where(g, place)
            g.go(xy, place)
            t0 = hour_of(g.now)
            end = g.now.replace(hour=int(until), minute=int(round((until % 1) * 60)) % 60)
            if end > g.now:
                g.advance((end - g.now).total_seconds() / 60.0)     # feeding is busy, not idle
                self.segs.append((stay, t0, hour_of(g.now), ue(xy, *off), place.strip("@")))
        self.rewards(g)

    # ------------------------------------------------------------------ the bird pass
    def plan_text(self, g):
        like = feed_like()
        lines = ["# written by tools/firstdays/birds.py (%s)" % self.name,
                 "start %.4f %d %d" % (hour_of(F.START), F.START_RUBLES, start_feed()), "like * %g" % like.get("default", 0.0)]
        lines += ["like %s %g" % kv for kv in sorted(like["like"].items())]
        last = hour_of(F.START)
        for kind, t0, t1, at, place in self.segs:
            if t0 > last:
                lines.append("seg %.4f %.4f away" % (last, t0))
            lines.append("seg %.4f %.4f %s %.1f %.1f %s" % (t0, t1, kind, at[0], at[1], place))
            last = t1
        lines.append("seg %.4f %.4f away" % (last, min(hour_of(g.end), 72.0)))
        for tr in self.trades:
            if tr[0] == "buy":
                lines.append("buy %.4f %d %d %s" % tr[1:])
            else:
                lines.append("%s %.4f %d %s" % tr)
        return "\n".join(lines) + "\n"

    def birds(self, g):
        if self.res is None:
            self.res = run_sim(self.plan_text(g), self.name)
            self.res["shut"] = self.shut
            self.res["discover"] = discoverability()
        return self.res

    def report(self, g, out):
        print(report(self.birds(g)), file=out)

    def check(self, g):
        bad = checks(self.birds(g))
        summary, more = first_eat_checks(first_eat_sweep(os.path.join(OUT, "birds_plan_%s.txt" % self.name)))
        print(summary)
        return bad + more


class SavesForFeeder(Player):
    """The same days, but the start money is kept for the grocery's feeder (80): no feed bought before it."""
    name = "birds_feeder"
    saves_for_feeder = True


def build():
    os.makedirs(OUT, exist_ok=True)
    exe = os.path.join(OUT, "birds_days")
    birds = os.path.join(SRC, "Private", "Birds")
    srcs = [os.path.join(HERE, "birds_days.cpp")] + [os.path.join(birds, n) for n in (
        "BirdSim.cpp", "BirdMurmur.cpp", "BirdEcology.cpp", "BirdBio.cpp", "BirdCorvid.cpp", "BirdNest.cpp", "BirdVoice.cpp", "BirdHabit.cpp")]
    deps = srcs + [os.path.join(birds, h) for h in os.listdir(birds) if h.endswith(".h")]
    if os.path.exists(exe) and all(os.path.getmtime(s) < os.path.getmtime(exe) for s in deps):
        return exe
    flags = os.environ.get("EXTRA_CXXFLAGS", "-Wall -Wshadow").split()
    subprocess.check_call(["clang++", "-std=c++17", "-O2"] + flags + ["-Wno-unused-function", "-o", exe] + srcs)
    return exe


def run_sim(text, name):
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, "birds_plan_%s.txt" % name)
    with open(path, "w") as f:
        f.write(text)
    world = os.path.join(CONTENT, "BirdsData", "bird_world.bin")
    if os.path.getsize(world) < 1000:
        raise SystemExit("birds: %s is an LFS pointer (git lfs pull --include=%s)" % (world, os.path.relpath(world, ROOT)))
    res = json.loads(subprocess.run([build(), path], cwd=ROOT, capture_output=True, text=True, check=True).stdout)
    res["player"] = name
    with open(os.path.join(OUT, "birds_%s.json" % name), "w") as f:
        json.dump(res, f, indent=1, ensure_ascii=False)
    return res


def first_eat_sweep(plan, seeds=range(1, FIRST_EAT_SEEDS + 1)):
    """Palm s to the first eat for each seed (birds_days --first-only), FIRST_EAT_CAP where none ate within it. Seed order."""
    import concurrent.futures as cf
    exe = build()

    def one(seed):
        out = subprocess.run([exe, "--seed", str(seed), "--first-only", "--palm-cap", str(FIRST_EAT_CAP), plan],
                             cwd=ROOT, capture_output=True, text=True, check=True).stdout.split()[0]
        return float(FIRST_EAT_CAP if out.endswith("+") or out == "-1" else out)   # -1: none ate in three days
    with cf.ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as ex:
        return list(ex.map(one, seeds))


def first_eat_checks(vals):
    """The first-eat lock over the seed set (FIRST_EAT_LOCK). Returns (summary line, problems)."""
    v = sorted(vals)
    n = len(v)
    med = v[n // 2]
    fast = sum(1 for x in v if x < 20) / n
    summary = "first eat over seeds 1..%d: min %g, p10 %g, median %g s, %d seeds >= %d s (cap); under 20 s %.1f%% (%d seeds)" % (
        n, v[0], v[n // 10], med, sum(1 for x in v if x >= FIRST_EAT_CAP), FIRST_EAT_CAP, 100 * fast, sum(1 for x in v if x < 20))
    bad = []
    if med < FIRST_EAT_LOCK["median_s_min"]:
        bad.append("first eat over seeds 1..%d: median %g s of palm (locked: at least %d)" % (n, med, FIRST_EAT_LOCK["median_s_min"]))
    if fast >= FIRST_EAT_LOCK["under_20s_frac_max"]:
        bad.append("first eat over seeds 1..%d: %.1f%% of seeds under 20 s of palm (locked: below %.0f%%)" % (
            n, 100 * fast, 100 * FIRST_EAT_LOCK["under_20s_frac_max"]))
    return summary, bad


def discoverability():
    """Does a bird-only player meet a word for each thing they need? Key lists (en; the same keys are in ru and ja)."""
    s = strings("en")

    def find(pred):
        return sorted(k for k, v in s.items() if pred(k, v))
    bird_ui = ("ui.tame", "ui.held", "ui.help", "item.bird_feed", "item.feeder", "item.bird_guide", "quest.birds", "ui.guide", "ui.birds")
    return {
        "feed_sold_where": find(lambda k, v: k.startswith(bird_ui) and re.search(r"feed", v, re.I) and re.search(r"sold|sells|vending|window|grocery", v, re.I)),
        "booth_named_for_feed": find(lambda k, v: k.startswith(bird_ui) and re.search(r"feed", v, re.I) and re.search(r"owner|window|booth", v, re.I)),
        "palm_F": find(lambda k, v: k.startswith(("ui.held", "item.bird_feed", "quest.birds")) and re.search(r"\bF\b", v)),
        "throw_G": find(lambda k, v: k.startswith(("ui.held", "ui.help.throw")) and re.search(r"\bG\b", v)),
        "guide_B": find(lambda k, v: k in ("ui.help.guide", "item.bird_guide.desc") and re.search(r"\bB\b", v)),
        "guide_sold_where": find(lambda k, v: k.startswith(bird_ui) and re.search(r"library|Olya", v)),
        "book_K": find(lambda k, v: k.startswith(("ui.help", "ui.birds")) and re.search(r"\bK\b", v)),
        "feeder_sold_where": find(lambda k, v: k.startswith(bird_ui) and re.search(r"feeder", v, re.I) and re.search(r"grocery|Tanya", v)),
    }


def checks(res):
    """The asserts that lock today's balance (LOCK, the module doc). Returns the problems."""
    days = {x["day"]: x for x in res["days"]}
    bad = []

    def want(ok, what):
        if not ok:
            bad.append(what)
    d1 = days[1]
    want(len(d1["came"]) >= LOCK["day1_species_come_min"], "day 1: %d species came to the feed (locked: at least %d)" % (len(d1["came"]), LOCK["day1_species_come_min"]))
    p = res["palm_s_to_first"]
    want(p >= 0, "no bird ever ate from the palm in three days")
    want(p < 0 or p <= LOCK["first_palm_s_max"], "the first bird needed %d s of palm (locked: at most %d)" % (p, LOCK["first_palm_s_max"]))
    want(res["friends"] <= LOCK["friends_max"], "%d friends in three days (locked: at most %d)" % (res["friends"], LOCK["friends_max"]))
    for x in res["days"]:
        want(x["used"] <= LOCK["handfuls_per_day_max"], "day %d: %d handfuls used (locked: at most %d)" % (x["day"], x["used"], LOCK["handfuls_per_day_max"]))
        want(x["feed_end"] >= 0 and x["money_end"] >= 0, "day %d: below zero" % x["day"])
        shy = sorted(set(x["tamed"]) & SHY)
        want(len(shy) <= LOCK["shy_on_palm"], "day %d: shy %s ate from the palm" % (x["day"], ", ".join(shy)))
    want(d1["bought"] > 0 or res["player"] != "birds", "day 1: the first bag of feed could not be bought")
    want(d1["refused"] == 0, "day 1: a purchase was refused (the start money)")
    for k, v in res["discover"].items():
        want(v, "no hint: %s" % k)
    return bad


def clock(t):
    h = t % 24
    return "%s %02d:%02d" % (F.DAYS[(F.START.weekday() + int(t // 24)) % 7].title(), int(h), int(round((h - int(h)) * 60)) % 60)


def report(res):
    L = ["-- the birds (%s; the game's bird life over the same days)" % res["player"]]
    for x in res["days"]:
        L.append("day %d: sun %s-%s, %d min at bird places" % (x["day"], clock(x["sunrise"])[4:], clock(x["sunset"])[4:], x["present_min"]))
        L.append("   feed: start %d, bought %d, used %d (palm %d, thrown %d, feeder %d), left %d" % (
            x["feed_start"], x["bought"], x["used"], x["palm"], x["thrown"], x["feeder"], x["feed_end"]))
        L.append("   money (feed, kit): start %d, spent %d, earned %d, end %d%s" % (
            x["money_start"], x["spent"], x["earned"], x["money_end"], ", %d purchase(s) refused" % x["refused"] if x["refused"] else ""))
        L.append("   came to the feed: " + (", ".join("%s %d (first %s)" % (k, v, clock(x["first_came"][k])[4:]) for k, v in sorted(x["came"].items(), key=lambda kv: -kv[1])) or "nobody"))
        if x.get("at_feeder") or x["feeder"]:
            L.append("   on the feeder's tray: " + (", ".join("%s %d" % kv for kv in sorted(x["at_feeder"].items(), key=lambda kv: -kv[1])) or "nobody"))
        L.append("   ate from the palm: " + (", ".join("%s %d" % kv for kv in sorted(x["tamed"].items())) or "none"))
        L.append("   trust, best in the day: " + ", ".join("%s %.2f" % kv for kv in sorted(x["trust_peak"].items(), key=lambda kv: -kv[1])))
        L.append("   trust at midnight: " + ", ".join("%s %.2f" % kv for kv in sorted(x["trust"].items(), key=lambda kv: -kv[1])))
        L.append("   birds within 40 m, mean: " + ", ".join("%s %.1f" % kv for kv in x["birds_near_mean"].items()))
        L.append("   bird book: by the hand %s; %d species near enough for the binoculars" % (", ".join(x["hand"]) or "-", len(x["seen"])))
        L.append("   no bird within 40 m for over an hour: " + ("; ".join(x["idle"]) or "never"))
        L.append("   no bird at the feed for over an hour: " + ("; ".join(x["no_feed_bird"]) or "never"))
        for line in x["log"]:
            if "eats from the palm" not in line:
                L.append("     " + line)
    L.append("first friends: " + ", ".join("%s %s" % (clock(f["t"]), f["species"]) for f in res["first_tame"]))
    L.append("friends %d, birds that came %d; palm out %d s in all, %d s before the first bird ate" % (res["friends"], res["met"], res["palm_s"], res["palm_s_to_first"]))
    for n in res.get("shut", []):
        L.append("shut: " + n)
    for k, v in res["discover"].items():
        L.append("hint %s: %s" % (k, ", ".join(v) or "NONE"))
    return "\n".join(L)


def main(argv):
    world = F.World()
    player = SavesForFeeder() if "--feeder" in argv else Player()
    g = F.Game(world, 3)
    g.player_name = player.name
    g.run(player)
    for dt, t in g.log:
        if "--log" in argv:
            print(F.fmt_t(dt), t)
    res = player.birds(g)
    print(report(res))
    if "--check" in argv:
        bad = player.check(g)
        for b in bad:
            print("FAIL " + b)
        print("first days (%s): %s" % (player.name, "all ok" if not bad else "%d problems" % len(bad)))
        return 1 if bad else 0
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
