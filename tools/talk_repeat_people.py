#!/usr/bin/env python3
"""How soon the residents repeat themselves to the hero: a simulated week of his life (docs/audits/residents_talk_1222_people.md).

Engine-free, read-only. It reads the built tables the game reads and applies the selection rules of the C++ that picks
the lines, as far as a week's walk needs them:

* barks events and greetings (Content/Dialogue/town_barks.txt, LyudBarks::FBook::PickLine): every set whose conditions
  hold is a candidate, weighted weight x (1 + 0.5 x conditions); a set is drawn, then a line of it not among the last 64
  said; greetings and event lines repeat rather than say nothing. Between two meetings the town says far more than 64
  lines (one every ~9 s), so the memory is cleared between meetings and kept within one.
* the named residents' talks (Content/Dialogue/npc_dialogue.txt, UNpcDialogueSubsystem::StartTalk): first, then each
  later talk the next 'again', round and round; every third later talk a sun.<state> line if they have one for now.
  Quest talk is left out (the plain talk is what a player hears between quests).
* the staff talk at city counters (tools/city/content/talk.json, interiors.py's FModel::TopicsNow): every line of a topic
  that holds now is said; a topic asked again the next visit says what holds then.
* the tea at the ten hosts' (tools/friends/content.py): one welcome, three answers and one goodbye per host, every tea.

The week: Monday to Sunday at the end of October (month 10), a sky per day (rain, fog, cold, clear, wet, windy, calm),
the weekend market on Saturday and Sunday by day, Halloween on Thursday evening. The hero buys at three counters a day
(the bakery each morning, the kiosk each noon, one more in the evening), six neighbours greet him once a day, two friends
sit with him on a bench on alternate days (three lines each sit), each named resident is talked to once or twice a day.
Bonds rise through the week (new -> seen -> known; none -> friendly -> friend), as docs/friends.md's sums give.

  python3 tools/talk_repeat_people.py            # the report (markdown) on stdout
  python3 tools/talk_repeat_people.py --seeds 40 # more runs averaged (default 20)
  python3 tools/talk_repeat_people.py --ref 8646f3ad   # the numbers as a commit had them (this pass's before)
"""
import argparse
import json
import os
import random
import re
import statistics
import subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CONTENT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content")
BARKS = os.path.join(CONTENT, "Dialogue", "town_barks.txt")
NPC = os.path.join(CONTENT, "Dialogue", "npc_dialogue.txt")
TALK = os.path.join(ROOT, "tools", "city", "content", "talk.json")

WHO_KEYS = {"job", "age", "sex", "doing", "at", "pose", "gather", "chrono", "today", "manner", "met", "bond",
            "heard_of", "temper", "has", "need", "near"}
NOW_KEYS = {"hours", "months", "weekday", "sun", "weather", "festival", "phase"}
# conditions a meeting in this simulation can never satisfy are left as they are: such a set is not a candidate
SKIP = {"weight", "say", "talk", "to", "on", "job2", "age2", "sex2", "doing2"}

REF = None  # --ref: read the tables as a git commit has them (the numbers before a change)


def open_text(path):
    if REF is None:
        return open(path, encoding="utf-8")
    import io
    rel = os.path.relpath(path, ROOT)
    return io.StringIO(subprocess.run(["git", "-C", ROOT, "show", "%s:%s" % (REF, rel)], capture_output=True, text=True,
                                      check=True).stdout)


def list_dir(path):
    if REF is None:
        return sorted(os.listdir(path))
    rel = os.path.relpath(path, ROOT)
    out = subprocess.run(["git", "-C", ROOT, "ls-tree", "--name-only", "%s:%s" % (REF, rel)], capture_output=True,
                         text=True, check=True).stdout
    return sorted(out.split())


# --- the barks book ----------------------------------------------------------------------------------------------------


def read_book(path=BARKS):
    sets, cur = [], None
    for raw in open_text(path):
        line = raw.split("#", 1)[0].rstrip()
        if not line.strip():
            continue
        m = re.match(r"\[(.+)\]$", line.strip())
        if m:
            cur = {"name": m.group(1), "cond": {}, "lines": [], "weight": 1.0, "to": None, "on": None, "talk": False}
            sets.append(cur)
            continue
        if cur is None or "=" not in line:
            continue
        k, v = [x.strip() for x in line.split("=", 1)]
        if k == "say":
            m = re.match(r"(.+)\.(\d+)\.\.(\d+)$", v)
            if m:
                cur["lines"] += ["%s.%d" % (m.group(1), i) for i in range(int(m.group(2)), int(m.group(3)) + 1)]
            else:
                cur["lines"].append(v)
        elif k == "talk":
            cur["talk"] = True
        elif k == "weight":
            cur["weight"] = float(v)
        elif k == "to":
            cur["to"] = v
        elif k == "on":
            cur["on"] = v
        else:
            cur["cond"][k] = v.split()
    return sets


def hour_in(spec, h):
    for part in spec:
        a, b = (float(x) for x in part.split("-"))
        if (a <= h < b) if a < b else (h >= a or h < b):
            return True
    return False


def month_in(spec, m):
    for part in spec:
        a, b = (int(x) for x in part.split("-")) if "-" in part else (int(part), int(part))
        if (a <= m <= b) if a <= b else (m >= a or m <= b):
            return True
    return False


def alt_match(vals, have):
    """One condition's values: alternatives; !x means not x. `have` is a set of what the speaker or the moment is."""
    yes = [v for v in vals if not v.startswith("!")]
    no = [v[1:] for v in vals if v.startswith("!")]
    if any(n in have for n in no):
        return False
    return not yes or any(y in have for y in yes)


def age_group(a):
    return "kid" if a < 12 else "teen" if a < 18 else "adult" if a < 60 else "elder"


def matches(s, who, now):
    for k, vals in s["cond"].items():
        if k in SKIP:
            continue
        if k == "age":
            grp = age_group(who["age"])
            years = [v for v in vals if re.match(r"^\d+-\d+$", v)]
            groups = [v for v in vals if not re.match(r"^\d+-\d+$", v)]
            if any(g == "!" + grp for g in groups):
                return False
            yes = [g for g in groups if not g.startswith("!")]
            if (yes or years) and grp not in yes and not any(int(y.split("-")[0]) <= who["age"] <= int(y.split("-")[1]) for y in years):
                return False
        elif k == "hours":
            if not hour_in(vals, now["hour"]):
                return False
        elif k == "months":
            if not month_in(vals, now["month"]):
                return False
        elif k in ("weekday", "sun", "weather", "festival", "phase"):
            have = set(now.get(k, []))
            if k == "festival" and have:
                have.add("any")
            if not alt_match(vals, have):
                return False
        elif k == "near":
            if not who.get("near"):
                return False
        else:
            key = {"heard_of": "heard"}.get(k, k)
            if not alt_match(vals, set(who.get(key, []))):
                return False
    return True


def chance(s):
    # TownBarks.cpp: every key but on and weight counts (to = hero too); at = outdoors / indoors alone does not
    n = sum(1 for k, v in s["cond"].items() if k not in SKIP and not (k == "at" and set(v) <= {"outdoors", "indoors"}))
    n += 1 if s["to"] else 0
    return s["weight"] * (1 + 0.5 * n)


def generic(s):
    """A set that says the same to anybody at any hour: no condition but its event (or age alone for greetings)."""
    return not any(k for k in s["cond"] if k not in SKIP and k not in ("age", "months", "near"))


class Picker:
    def __init__(self, sets, rng):
        self.sets, self.rng, self.recent = sets, rng, []

    def forget(self):
        self.recent = []

    def pick(self, kind, who, now, on=None):
        if kind == "greet":
            cand = [s for s in self.sets if s["to"] == "hero" and not s["on"] and s["lines"] and matches(s, who, now)]
        else:
            cand = [s for s in self.sets if s["on"] == on and s["lines"] and matches(s, who, now)]
        fallback = None
        while cand:
            tot = sum(chance(s) for s in cand)
            r = self.rng.random() * tot
            at = len(cand) - 1
            for i, s in enumerate(cand):
                r -= chance(s)
                if r <= 0:
                    at = i
                    break
            s = cand.pop(at)
            fresh = [l for l in s["lines"] if l not in self.recent]
            if not fresh:
                fallback = fallback or s
                continue
            key = self.rng.choice(fresh)
            self.recent = (self.recent + [key])[-64:]
            return key, s
        if fallback:
            key = self.rng.choice(fallback["lines"])
            return key, fallback
        return None, None


# --- the week ----------------------------------------------------------------------------------------------------------

# a sky per day of the week (Monday first); every day's hours get the same sky, enough for a week's mix
SKIES = [["clear", "calm"], ["rain", "wet", "windy"], ["fog", "wet", "calm"], ["clear", "cold"], ["windy", "wet"],
         ["clear"], ["rain", "wet"]]
CLOUDY = [False, True, True, False, True, False, True]
WEEKDAYS = ["mon", "tue", "wed", "thu", "fri", "sat", "sun"]


def sun_state(day, h):
    # the end of October at 55 N: sunrise ~8:10, sunset ~17:10
    if 7.4 <= h < 9.0 or 16.4 <= h < 18.0:
        return "low"
    if 9.0 <= h < 16.4:
        return "cloudy" if CLOUDY[day] else "day"
    return "night"


def now_at(day, h):
    fest = []
    if WEEKDAYS[day] in ("sat", "sun") and 9 <= h < 17:
        fest = ["weekend_market"]
    if WEEKDAYS[day] == "thu" and 17 <= h < 23:
        fest = ["halloween"]
    return {"hour": h, "month": 10, "weekday": [WEEKDAYS[day]], "sun": [sun_state(day, h)], "weather": SKIES[day],
            "festival": fest, "phase": []}


def met_on(day):
    return "new" if day == 0 else "seen" if day < 5 else "known"


# the counters he buys at: the job the server has, the place kind, the hour of the visit and the days
COUNTERS = [
    ("bakery (baker)", {"job": ["baker", "seller"], "at": ["shop", "indoors"], "age": 44, "sex": ["female"]}, 8.5, range(7)),
    ("kiosk (seller)", {"job": ["seller"], "at": ["kiosk", "outdoors"], "age": 52, "sex": ["female"]}, 13.0, range(7)),
    ("fish shop (fishmonger)", {"job": ["fishmonger"], "at": ["shop", "indoors"], "age": 38, "sex": ["male"]}, 18.5, [0, 2, 4, 6]),
    ("cafe (barista)", {"job": ["barista"], "at": ["cafe", "indoors"], "age": 24, "sex": ["female"]}, 18.5, [1, 3, 5]),
]

NEIGHBOURS = [
    ("neighbour, adult man", {"age": 41, "sex": ["male"], "job": ["programmer"]}, 9.0),
    ("neighbour, adult woman", {"age": 35, "sex": ["female"], "job": ["teacher"]}, 15.5),
    ("neighbour, granny", {"age": 72, "sex": ["female"], "job": ["pensioner"]}, 10.5),
    ("neighbour, grandad", {"age": 69, "sex": ["male"], "job": ["pensioner"]}, 19.0),
    ("neighbour, kid", {"age": 9, "sex": ["male"], "job": ["pupil"]}, 16.0),
    ("neighbour, teen", {"age": 15, "sex": ["female"], "job": ["pupil"]}, 20.5),
]

FRIENDS = [
    ("friend, pensioner (bench)", {"age": 70, "sex": ["female"], "job": ["pensioner"]}, 11.0, [0, 2, 4, 6]),
    ("friend, fisherman (bench)", {"age": 46, "sex": ["male"], "job": ["fisherman"]}, 17.5, [1, 3, 5]),
]


def bond_on(day, fast):
    # a friend made in a week (docs/friends.md): friendly from the third day, a friend from the fifth
    if not fast:
        return []
    return [] if day < 2 else ["friendly"] if day < 4 else ["friend"]


def run_barks(sets, seed):
    rng = random.Random(seed)
    pk = Picker(sets, rng)
    out = {}

    def meet(name, kind, who, day, h, on=None, n=1):
        got = []
        for _ in range(n):
            key, s = pk.pick(kind, who, now_at(day, h), on)
            got.append((key, s))
            rec = out.setdefault(name, {"said": [], "generic": 0, "none": 0})
            if key is None:
                rec["none"] += 1
                continue
            rec["said"].append((day * 1440 + int(h * 60), key))
            rec["generic"] += 1 if generic(s) else 0
        pk.forget()
        return got

    for day in range(7):
        for name, who, h, days in COUNTERS:
            if day not in days:
                continue
            w = dict(who, doing=["work"], met=[met_on(day)], bond=bond_on(day, name.startswith("bakery")))
            meet(name + ": hello", "event", w, day, h, "counter_hello")
            meet(name + ": give", "event", w, day, h + 0.05, "counter_give")
        for name, who, h in NEIGHBOURS:
            w = dict(who, doing=["walk"], at=["outdoors", "street"], met=[met_on(day)], bond=bond_on(day, "granny" in name))
            meet(name + ": greeting", "greet", w, day, h)
        for name, who, h, days in FRIENDS:
            w = dict(who, doing=["sit_bench"], at=["bench", "outdoors"], met=["known"], bond=["friend"], near=True)
            meet(name + ": wave", "event", w, day, h - 0.3, "friend_wave")
            meet(name + ": greeting", "greet", w, day, h - 0.2)
            if day in days:
                meet(name + ": bench talk", "event", w, day, h, "friend_bench", n=3)
    return out


def repeat_stats(said):
    """First repeat: the number of meetings (lines) before a line comes back, and the game minutes."""
    seen = {}
    for i, (t, key) in enumerate(said):
        if key in seen:
            j, t0 = seen[key]
            return i, t - said[0][0]
        seen[key] = (i, t)
    return None, None


# --- the named residents' talks ---------------------------------------------------------------------------------------


def read_npc(path=NPC):
    out, cur = {}, None
    for raw in open_text(path):
        line = raw.strip()
        m = re.match(r"\[(.+)\]$", line)
        if m:
            cur = m.group(1)
            out[cur] = {"first": [], "again": [], "sun": {}}
            continue
        if not cur or line.startswith("#") or "=" not in line:
            continue
        k, v = [x.strip() for x in line.split("=", 1)]
        keys = [x.strip() for x in v.split("|")]
        if k == "first":
            out[cur]["first"].append(keys)
        elif k == "again":
            out[cur]["again"].append(keys)
        elif k.startswith("sun."):
            out[cur]["sun"][k[4:]] = keys
    return out


def run_npc(npc, seed):
    """Each named resident talked to once or twice a day, at a time of day he would meet them."""
    rng = random.Random(seed)
    res = {}
    for who, d in npc.items():
        if not d["again"]:
            continue
        held, sun_said, talks = 0, 0, []
        first = True
        for day in range(7):
            for h in sorted(rng.uniform(9, 21) for _ in range(rng.choice([1, 2]))):
                if first:
                    first = False
                    continue
                st = sun_state(day, h)
                if held % 3 == 2 and st in d["sun"]:
                    ex = d["sun"][st]
                    sun_said += 1
                else:
                    ex = d["again"][max(0, held - sun_said) % len(d["again"])]
                held += 1
                talks.append((day * 1440 + int(h * 60), tuple(ex)))
        n, mins = repeat_stats(talks)
        res[who] = {"again": len(d["again"]), "sun": sorted(d["sun"]), "talks": len(talks),
                    "repeat_at": n, "repeat_min": mins,
                    "distinct": len(set(t for _, t in talks))}
    return res


# --- the staff talk and the tea ---------------------------------------------------------------------------------------


def staff_talk():
    """Every content file's topics (talk.json and the x_*.json that add to an act); a topic set counts once."""
    files = [os.path.join(os.path.dirname(TALK), f) for f in list_dir(os.path.dirname(TALK)) if f.endswith(".json")]
    sets, acts = {}, {}
    for f in files:
        d = json.load(open_text(f))
        sets.update({k: v for k, v in d.get("topic_sets", {}).items() if not k.startswith("_")})
        for act, topics in d.get("topics", {}).items():
            if not act.startswith("_") and isinstance(topics, list):
                acts.setdefault(act, []).extend(topics)
        for act, body in (d.get("acts", {}) or {}).items():
            if isinstance(body, dict) and isinstance(body.get("topics"), list):
                acts.setdefault(act, []).extend(body["topics"])
    trades, done = {}, set()
    for act, topics in acts.items():
        flat = []
        for t in topics:
            if isinstance(t, str):
                if t in done:
                    continue
                done.add(t)
                flat += sets.get(t[1:], [])
            elif isinstance(t, dict):
                flat.append(t)
        for t in flat:
            if t["id"] in done:
                continue
            done.add(t["id"])
            trade = t["id"].split(".")[0]
            rec = trades.setdefault(trade, {"topics": set(), "lines": 0, "cond": 0, "conds": set()})
            rec["topics"].add(t["id"])
            for l in t.get("lines", []):
                rec["lines"] += 1
                if isinstance(l, dict):
                    c = [k for k in l if k not in ("k", "once")]
                    if c:
                        rec["cond"] += 1
                        rec["conds"].update(c)
    return trades


def tea_lines():
    path = os.path.join(ROOT, "tools", "friends", "content.py")
    keys = re.findall(r'T\("(friends\.tea\.[a-z]+\.(?:welcome|a\d|bye))"', open_text(path).read())
    hosts = {}
    for k in keys:
        hosts.setdefault(k.split(".")[2], []).append(k)
    return hosts


# --- the report -------------------------------------------------------------------------------------------------------

USED_CONDS = ("job", "age", "sex", "doing", "at", "met", "bond", "temper", "today", "hours", "months", "weekday", "sun",
              "weather", "festival", "manner", "has", "need")


def families(sets):
    fam = {
        "greetings (to = hero)": [s for s in sets if s["to"] == "hero" and not s["on"]],
        "counter_hello": [s for s in sets if s["on"] == "counter_hello"],
        "counter_give": [s for s in sets if s["on"] == "counter_give"],
        "queue_next / queue_join": [s for s in sets if s["on"] in ("queue_next", "queue_join")],
        "friend_wave": [s for s in sets if s["on"] == "friend_wave"],
        "friend_bench": [s for s in sets if s["on"] == "friend_bench"],
        "friend_card / friend_gift / friend_outing": [s for s in sets if s["on"] in ("friend_card", "friend_gift", "friend_outing")],
    }
    return fam


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--seeds", type=int, default=20)
    ap.add_argument("--ref", help="read the tables as this git commit has them")
    a = ap.parse_args()
    global REF
    REF = a.ref
    sets = read_book()
    p = print

    p("## Barks the hero meets in a week (mean over %d runs)\n" % a.seeds)
    runs = [run_barks(sets, s) for s in range(a.seeds)]
    p("| who / moment | lines heard | distinct | repeated | first repeat at meeting (none = heard + 1) | (game hours) | generic share |")
    p("| --- | ---: | ---: | ---: | ---: | ---: | ---: |")
    allrep, allgen, alln, alldist = [], 0, 0, 0
    for name in runs[0]:
        heard = statistics.mean(len(r[name]["said"]) for r in runs)
        dist = statistics.mean(len(set(k for _, k in r[name]["said"])) for r in runs)
        reps = [repeat_stats(r[name]["said"]) for r in runs]
        n = [x[0] if x[0] is not None else len(r[name]["said"]) + 1 for x, r in zip(reps, runs)]
        m = [x[1] for x in reps if x[1] is not None]
        gen = sum(r[name]["generic"] for r in runs) / max(1, sum(len(r[name]["said"]) for r in runs))
        allgen += sum(r[name]["generic"] for r in runs)
        alln += sum(len(r[name]["said"]) for r in runs)
        alldist += sum(len(set(k for _, k in r[name]["said"])) for r in runs)
        allrep += n
        p("| %s | %.1f | %.1f | %.0f%% | %.1f | %s | %.0f%% |" % (name, heard, dist, 100 * (heard - dist) / max(1, heard),
          statistics.mean(n), "%.0f" % (statistics.mean(m) / 60) if m else "-", gen * 100))
    p("\nAll barks: %.0f%% of the lines heard in the week are repeats; the first repeat comes at meeting %.1f on average; "
      "%.0f%% of what is heard comes from generic sets.\n" % (100 * (alln - alldist) / max(1, alln), statistics.mean(allrep),
                                                              100 * allgen / max(1, alln)))

    p("### Sets and lines by moment, bond levels and conditions\n")
    p("| moment | sets | lines | generic lines | bond levels with no set of their own | conditions used |")
    p("| --- | ---: | ---: | ---: | --- | --- |")
    for fam, ss in families(sets).items():
        lines = sum(len(s["lines"]) for s in ss)
        gl = sum(len(s["lines"]) for s in ss if generic(s))
        bonds = set()
        for s in ss:
            bonds.update(s["cond"].get("bond", []))
        if any("met" in s["cond"] for s in ss):
            bonds.add("known")
        miss = [b for b in ("friendly", "friend", "close") if b not in bonds]
        used = sorted({k for s in ss for k in s["cond"] if k in USED_CONDS})
        p("| %s | %d | %d | %d | %s | %s |" % (fam, len(ss), lines, gl, ", ".join(miss) or "-", ", ".join(used)))
    every = set(USED_CONDS)
    used_all = {k for ss in families(sets).values() for s in ss for k in s["cond"]}
    p("\nConditions the formats support that none of these moments uses: %s.\n" % ", ".join(sorted(every - used_all)))

    p("## Named residents' plain talk (npc_dialogue.txt, quests left out; %d runs)\n" % a.seeds)
    npc = read_npc()
    nr = [run_npc(npc, s) for s in range(a.seeds)]
    p("| resident | again | sun states | talks in the week | distinct | first repeat at later talk (none = talks + 1) | (game hours) |")
    p("| --- | ---: | --- | ---: | ---: | ---: | ---: |")
    rep_all = []
    for who in nr[0]:
        r0 = nr[0][who]
        talks = statistics.mean(r[who]["talks"] for r in nr)
        dist = statistics.mean(r[who]["distinct"] for r in nr)
        n = [r[who]["repeat_at"] if r[who]["repeat_at"] is not None else r[who]["talks"] + 1 for r in nr]
        m = [r[who]["repeat_min"] for r in nr if r[who]["repeat_min"] is not None]
        rep_all += n
        p("| %s | %d | %s | %.1f | %.1f | %s | %s |" % (who, r0["again"], ",".join(r0["sun"]) or "-", talks, dist,
          "%.1f" % statistics.mean(n), "%.0f" % (statistics.mean(m) / 60) if m else "-"))
    p("\nNamed residents: first repeat at talk %.1f on average; %d of %d have all four sun states.\n"
      % (statistics.mean(rep_all), sum(1 for w in nr[0] if len(nr[0][w]["sun"]) == 4), len(nr[0])))

    p("## Staff talk at the city's counters (talk.json)\n")
    p("| trade | topics | answer lines | lines with a condition | conditions |")
    p("| --- | ---: | ---: | ---: | --- |")
    tt = staff_talk()
    tl = tc = 0
    for trade, r in sorted(tt.items()):
        tl += r["lines"]
        tc += r["cond"]
        p("| %s | %d | %d | %d | %s |" % (trade, len(r["topics"]), r["lines"], r["cond"], ", ".join(sorted(r["conds"])) or "-"))
    p("\nStaff talk: %d trades, %d answer lines, %.0f%% of them depend on the moment (hour, day, weather, festival, what he did).\n"
      % (len(tt), tl, 100 * tc / max(1, tl)))

    p("## Tea at the hosts' (friends/content.py)\n")
    hosts = tea_lines()
    p("%d hosts, %s lines each (welcome, three answers, goodbye): the same every tea, one a week, no variant by the moment "
      "(the tea page reads fixed keys: LyudFriends.cpp `friends.tea.<host>.welcome|a1..a3|bye`)." %
      (len(hosts), "/".join(sorted({str(len(v)) for v in hosts.values()}))))


if __name__ == "__main__":
    main()
