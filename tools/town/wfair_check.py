#!/usr/bin/env python3
"""The weekend fair as data, checked like a tester would (docs/weekend_fair.md): no engine, seconds.

    python3 tools/town/wfair_check.py            # the report: one 'ok <check>' / 'FAIL <check>' line each, problems under it
    python3 tools/town/wfair_check.py --check    # the same, exit 1 on a failure (tools/funfairsim/run.sh runs it)

It plays the fair's week (Friday's set-up, Saturday, Sunday, Monday) by the street's own rules, read from
Private/People/StreetLifeModel.h (WfairComes/WfairUp/WfairGone, WfairHours) and the plots each condition shows
(LyudStreetLife.cpp PlotWhen), against what the content promises:

  timeline   the fair's hours in the C++ are the documented ones (the paper, the radio and the doc say them); change both
  crew       the twelve's duties: Friday's set-up over wfair_setup, a shift over every open hour on Saturday and Sunday, nothing
             Monday to Thursday; every staffed plot has its role in the crew
  things     every act of x_wfair.json on a thing that exists; a staffed act's thing open (rules hours/days) whenever the fair is
             open, and somebody of its role on duty at that plot whenever the thing can be used
  lines      every act line with a day or an hour can be said while its thing is there; a line that gives a stamp only while
             what it says is so (the lights: while the fair is open)
  quest      wfair_weekend: what starts it is a thing there; each stage's event is one the game sends (an item the fair sells,
             a stamp an act or ALyudFunfair gives, an act); rewards exist; each dev block lands on a teleport, on a day and hour
             the stage's things are open, with the item the stage's act needs and the weather the stamp's line needs
  stamps     every piece of the collections wfair and wfair_rides can be got (an act's collect, a line's, a game's; a ride's id)
  goods      every good and prize is an item (LyudInventory.cpp) with an icon (localization/assets.json, the ru picture); no
             two goods of one shop with one name; prizes worth at most 4 plays
  words      every key the fair's content names in ru, en and ja, three different texts
  teleports  developer mode's fair points (wfair.json, interiors.json's P-WFAIR-*, P-RIDE-WHEEL, city.pt.wf_*, the quest's):
             on the paving (public_spaces.json boxes; a given z within -0.2..+0.6 m of it), clear of the fair's props and
             rides, and the ones made for a thing in front of it facing it
  paper      the numbers the paper prints (the ticket's price, the hoopla's rings and points) are the shop's and the game's
"""

import glob
import json
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
GAME = os.path.join(ROOT, "unreal", "Lyudmilovsk")
CONTENT = os.path.join(GAME, "Content")
SRC = os.path.join(GAME, "Source", "Lyudmilovsk")
LANGS = ("ru", "en", "ja")
DAYS = ("mon", "tue", "wed", "thu", "fri", "sat", "sun")
STEP = 0.25     # hours: the week is walked in quarters

# the fair's week as the doc, the paper and the radio say it (weekday 0 = Monday): change docs/weekend_fair.md with it
DOC_TIMELINE = {"setup": {4: (17.0, 20.0)}, "out": {4: (17.0, 24.0), 5: (0.0, 24.0), 6: (0.0, 22.5)},
                "open": {5: (10.0, 22.0), 6: (10.0, 21.0)}}


def load(*p):
    with open(os.path.join(*p), encoding="utf-8") as f:
        return json.load(f)


def read(*p):
    with open(os.path.join(*p), encoding="utf-8") as f:
        return f.read()


class Report:
    def __init__(self):
        self.failed = 0

    def check(self, name, problems):
        if problems:
            self.failed += 1
            print("FAIL %s" % name)
            for p in problems:
                print("     " + p)
        else:
            print("ok   %s" % name)


def days_of(spec):
    """'sat-sun', 'mon-fri', 'sat,sun', 'fri' -> {weekday numbers}."""
    out = set()
    for part in str(spec).split(","):
        a, _, b = part.partition("-")
        i, j = DAYS.index(a), DAYS.index(b or a)
        k = i
        while True:
            out.add(k)
            if k == j:
                break
            k = (k + 1) % 7
    return out


def in_hours(h, w):
    a, b = w
    return a <= h < b if a <= b else (h >= a or h < b)


def quarters():
    for d in range(7):
        for q in range(int(24 / STEP)):
            yield d, q * STEP


# --- the street's rules from the C++ ---------------------------------------------------------------------------------

def street_rules():
    h = read(SRC, "Private", "People", "StreetLifeModel.h")
    m = re.search(r"WfairComes = ([\d.]+)f, WfairUp = ([\d.]+)f, WfairGone = ([\d.]+)f", h)
    hrs = re.findall(r"Weekday == (\d) && InHours\(H, ([\d.]+)f, ([\d.]+)f\)", h[h.index("inline bool WfairHours"):][:300])
    if not m or len(hrs) != 2:
        sys.exit("wfair_check: StreetLifeModel.h's WfairComes/WfairHours are not as this check reads them: update it")
    comes, up, gone = (float(x) for x in m.groups())
    hours = {int(d): (float(a), float(b)) for d, a, b in hrs}
    cpp = read(SRC, "Private", "People", "LyudStreetLife.cpp")
    gate = {pid: cond for pid, cond in re.findall(r'\{ TEXT\("(P-WFAIR[A-Z-]*)"\), LyudStreet::(\w+) \}', cpp)}

    def conds(d, hr):
        c = set()
        if d == 4 and comes <= hr < up:
            c.add("setup")
        if (d == 4 and hr >= comes) or d == 5 or (d == 6 and hr < gone):
            c.add("out")
        if d in hours and in_hours(hr, hours[d]):
            c.add("open")
        return c
    return conds, gate


def present(gate, plot, c):
    """Is the plot's thing there under the conditions c (a fair day, no shower)?"""
    g = gate.get(plot)
    return g is None or (g == "WfairOpen" and "open" in c) or (g == "WfairOut" and "out" in c)


def main():
    rep = Report()
    conds, gate = street_rules()
    x = load(ROOT, "tools", "city", "content", "x_wfair.json")
    inter = load(CONTENT, "City", "interiors.json")
    things = {t["id"]: t for t in inter["things"]}
    acts = inter["acts"]
    ff = load(CONTENT, "City", "funfair.json")
    pub = load(CONTENT, "City", "public_spaces.json")
    extra = {p["id"]: p for p in load(ROOT, "tools", "city", "extra_places.json")["places"] if p["id"].startswith(("P-WFAIR", "P-RIDE"))}
    folk = load(CONTENT, "PeopleData", "townsfolk.json")["people"]
    crew = [p for p in folk if p.get("wfair_job")]
    fair_things = {tid: t for tid, t in things.items() if tid.split("/")[0] in extra}

    # --- timeline
    probs = []
    for name, want in DOC_TIMELINE.items():
        for d in range(7):
            for _, hr in ((d, q * STEP) for q in range(int(24 / STEP))):
                on = name in conds(d, hr)
                should = d in want and in_hours(hr, want[d])
                if on != should:
                    probs.append("%s on %s %05.2f: the C++ says %s, the doc %s" % (name, DAYS[d], hr, on, should))
                    break
    for pid in extra:
        if pid.startswith("P-WFAIR-") and pid not in gate and pid != "P-WFAIR-LOOK":
            probs.append("%s: no PlotWhen row in LyudStreetLife.cpp (its things would stand all week)" % pid)
    rep.check("timeline: Friday's set-up 17-20, standing Fri 17 to Sun 22:30, open Sat 10-22 and Sun 10-21, Monday nothing", probs)

    # --- crew
    probs = []
    jobs_at = {}
    for p in crew:
        du = [d for d in p.get("duties", []) if d.get("activity", "").startswith("wfair_")]
        for d in du:
            jobs_at.setdefault((d["place"], d["role"]), []).append((p["key"], d))
            if any(day < 4 for day in d["days"]):
                probs.append("%s: %s on %s (the fair is not there Monday to Thursday)" % (p["key"], d["activity"], [DAYS[k] for k in d["days"]]))
        for d_, hr in quarters():
            c = conds(d_, hr)
            need = "wfair_set_up" if "setup" in c else "wfair_vend" if "open" in c else None
            if need and not any(d["activity"] == need and d_ in d["days"] and in_hours(hr, d["hours"]) for d in du):
                probs.append("%s (%s): off duty on %s at %05.2f while the fair needs %s" % (p["key"], p["wfair_job"], DAYS[d_], hr, need))
                break
    for pid, pl in extra.items():
        for role, _n, _h, _d in pl.get("staff") or []:
            if (pid, role) not in jobs_at:
                probs.append("%s: its %s is nobody of the crew" % (pid, role))
    rep.check("crew: %d people, Friday's set-up and every open hour covered, no weekday duty" % len(crew), probs)

    # --- things: every rule's act exists; a staffed thing open and staffed whenever the fair is open
    probs = []
    for key, r in x["rules"].items():
        plot = key.split("/")[0]
        hits = [t for tid, t in things.items() if re.fullmatch(key.replace("*", ".*"), tid)]
        if not hits:
            probs.append("rule %s: no such thing" % key)
            continue
        for t in hits:
            a = acts.get(t.get("act"))
            if not a:
                probs.append("%s: act %s does not exist" % (t["id"], t.get("act")))
                continue
            role = a.get("needs_staff")
            for d, hr in quarters():
                c = conds(d, hr)
                there = present(gate, plot, c)
                usable = there and d in days_of(t["days"]) and in_hours(hr, t["hours"])
                if role and there and "open" in c and not usable:
                    probs.append("%s: closed on %s at %05.2f while the fair is open" % (t["id"], DAYS[d], hr))
                    break
                if role and usable and "open" in c and not any(d in du["days"] and in_hours(hr, du["hours"]) for _k, du in jobs_at.get((plot, role), [])):
                    probs.append("%s: open on %s at %05.2f with no %s on duty" % (t["id"], DAYS[d], hr, role))
                    break
    for tid, t in fair_things.items():
        if t.get("act") not in acts:
            probs.append("%s: no act" % tid)
    rep.check("things: %d of the fair's things, open and staffed whenever the fair is" % len(fair_things), probs)

    # --- lines
    probs = []
    src_acts = x["acts"]
    for tid, t in fair_things.items():
        aid = t.get("act")
        if aid not in src_acts:
            continue
        plot = tid.split("/")[0]
        for ln in src_acts[aid].get("lines") or []:
            if not isinstance(ln, dict) or not ("d" in ln or "h" in ln):
                continue
            ds = days_of(ln["d"]) if "d" in ln else set(range(7))
            hw = ln.get("h", [0, 24])
            when = [(d, hr) for d, hr in quarters() if d in ds and in_hours(hr, hw) and d in days_of(t["days"]) and in_hours(hr, t["hours"])
                    and present(gate, plot, conds(d, hr))]
            if not when:
                probs.append("%s %s (%s %s): never said, the thing is not there then" % (tid, ln["k"], ln.get("d", "any day"), hw))
            if ln.get("collect") == "wfair/lights":
                bad = [(d, hr) for d, hr in when if "open" not in conds(d, hr)]
                if bad:
                    probs.append("%s %s gives wfair/lights on %s at %05.2f, when the fair is shut and its bulbs are off"
                                 % (tid, ln["k"], DAYS[bad[0][0]], bad[0][1]))
    rep.check("lines: every dated line can be said, the lights' stamp only while they can be lit", probs)

    # --- stamps: what gives each piece
    gives = {}
    for tid, t in fair_things.items():
        a = src_acts.get(t.get("act")) or {}
        for s in [a.get("collect"), (a.get("game") or {}).get("collect")] + [ln.get("collect") for ln in a.get("lines") or [] if isinstance(ln, dict)]:
            if s:
                gives.setdefault(s, []).append(tid)
    for r in ff["rides"]:
        if r.get("thing") in things:
            gives.setdefault("wfair_rides/" + r["id"], []).append(r["thing"])
    funfair_cpp = read(SRC, "Private", "City", "LyudFunfair.cpp")
    probs = []
    if 'GiveStamp(TEXT("wfair_rides/") + R.Id)' not in funfair_cpp:
        probs.append("LyudFunfair.cpp no longer gives wfair_rides/<ride> after a go")
    for cid, cd in x["collections"].items():
        for piece in cd["pieces"]:
            if cid + "/" + piece not in gives:
                probs.append("%s/%s: nothing gives it" % (cid, piece))
    rep.check("stamps: every piece of %s can be got" % ", ".join(x["collections"]), probs)

    # --- goods
    inv = read(SRC, "Private", "LyudInventory.cpp")
    assets = load(ROOT, "localization", "assets.json")["assets"]
    words = {}
    for lang in LANGS:
        w = {}
        for f in glob.glob(os.path.join(CONTENT, "Localization", "**", "strings_%s.json" % lang), recursive=True):
            w.update(load(f))
        words[lang] = w
    price = {}
    for f in glob.glob(os.path.join(ROOT, "tools", "city", "content", "*.json")):
        for s in (load(f).get("shops") or {}).values():
            for g in s.get("goods", []):
                price.setdefault(g["item"], []).append(g["price"])

    def item_problems(it, where):
        out = []
        if '"%s"' % it not in inv:
            out.append("%s: %s is no item of LyudInventory.cpp" % (where, it))
        if "icon_" + it not in assets:
            out.append("%s: %s has no icon asset icon_%s (game-items: every item gets an icon)" % (where, it, it))
        elif not os.path.exists(os.path.join(ROOT, "textures", "localized", "ru", "icon_%s.jpg" % it)):
            out.append("%s: %s's icon picture textures/localized/ru/icon_%s.jpg is missing" % (where, it, it))
        return out
    probs = []
    for sid, s in x["shops"].items():
        names = {}
        for g in s["goods"]:
            probs += item_problems(g["item"], "shop " + sid)
            if g["price"] <= 0 or g["count"] <= 0:
                probs.append("shop %s: %s for %s, %s of them" % (sid, g["item"], g["price"], g["count"]))
            n = words["ru"].get("item.%s.name" % g["item"])
            if n in names:
                probs.append("shop %s: %s and %s are both «%s»" % (sid, names[n], g["item"], n))
            names[n] = g["item"]
    for aid, a in src_acts.items():
        game = a.get("game") or {}
        worth = 0
        for it, n in game.get("prize") or []:
            probs += item_problems(it, "act %s's prize" % aid)
            worth += min(price.get(it, [0])) * n
        if game.get("prize") and a.get("price") and worth > 4 * a["price"]:
            probs.append("act %s: a win pays %d ₽ of goods for a %d ₽ play (at most 4 plays' worth)" % (aid, worth, a["price"]))
    for rid, rw in x.get("rewards", {}).items():
        probs += item_problems(rw["item"], "collection %s's reward" % rid)
    rep.check("goods: %d shops, the games' prizes" % len(x["shops"]), probs)

    # --- the quest
    probs = []
    tps = {}
    for f in glob.glob(os.path.join(CONTENT, "Dev", "teleports", "*.json")):
        for tp in load(f)["teleports"]:
            tps[tp["id"]] = tp
    sold = {g["item"]: sid for sid, s in x["shops"].items() for g in s["goods"]}
    shop_thing = {t["props"].get("shop"): tid for tid, t in fair_things.items() if t["props"].get("shop")}
    act_things = {}
    for tid, t in fair_things.items():
        act_things.setdefault(t.get("act"), []).append(tid)
    prized = {it for a in src_acts.values() for it, _n in (a.get("game") or {}).get("prize") or []}
    for q in x["quests"]:
        so = q.get("start_on") or {}
        if so.get("event") == "do" and so.get("target") not in act_things:
            probs.append("%s: starts on do %s, an act on no thing of the fair" % (q["id"], so.get("target")))
        for st in q["stages"]:
            where = "%s.%s" % (q["id"], st["id"])
            need_things = []
            for o in st["objectives"]:
                ev, tgt = o["event"], o.get("target", "")
                if ev in ("have", "get"):
                    if tgt in sold:
                        need_things.append(shop_thing.get(sold[tgt]))
                    elif tgt not in prized:
                        probs.append("%s: %s %s, which the fair neither sells nor gives" % (where, ev, tgt))
                elif ev == "stamp":
                    if tgt not in gives:
                        probs.append("%s: stamp %s, which nothing gives" % (where, tgt))
                    else:
                        need_things += gives[tgt]
                elif ev == "photo":
                    # a developed frame of one of the fair's sights (ALyudFunfair::PhotoSights, ULyudPhoto's tags)
                    if tgt not in ("wfair_lights", "wfair_chain", "wfair_boats", "wfair_board"):
                        probs.append("%s: photo %s, which no sight of the fair tags" % (where, tgt))
                elif ev == "ask":
                    # a topic asked of the fair's people (the quests' talk: tools/check_quest_talk.py checks who answers)
                    topic_words = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "city", "content", "strings", "x_wfair.json"), encoding="utf-8").read()
                    if tgt not in topic_words:
                        probs.append("%s: ask %s, a topic with no words in strings/x_wfair.json" % (where, tgt))
                elif ev == "do":
                    if tgt not in act_things:
                        probs.append("%s: do %s, an act on no thing" % (where, tgt))
                    need_things += act_things.get(tgt, [])
                else:
                    probs.append("%s: event %s is not one this check knows for the fair" % (where, ev))
            for it in (st.get("reward") or {}).get("items") or {}:
                probs += item_problems(it, where + "'s reward")
            dev = st.get("dev")
            if not dev:
                probs.append("%s: no dev block" % where)
                continue
            if dev.get("tp") not in tps:
                probs.append("%s: dev tp %s is no teleport point" % (where, dev.get("tp")))
            ex = dev.get("exec", [])
            wd = next((e.split()[1] for e in ex if e.startswith("lyud.City.Weekday ")), None)
            hh, mm = (int(v) for v in dev.get("time", "12:00").split(":"))
            hr = hh + mm / 60.0
            if wd is None:
                probs.append("%s: dev sets no weekday (lyud.City.Weekday)" % where)
                continue
            d = DAYS.index(wd[:3])
            c = conds(d, hr)
            for e in ex:
                m = re.match(r"lyud\.Street\.Force (\w+) 1", e)
                if m and m.group(1).replace("wfair_", "") in ("out", "open") and m.group(1).replace("wfair_", "") not in c:
                    probs.append("%s: dev forces %s on %s at %s, when the street would not have it" % (where, m.group(1), wd, dev.get("time")))
            for tid in filter(None, need_things):
                t = things[tid]
                a = acts.get(t.get("act")) or {}
                if not (d in days_of(t["days"]) and in_hours(hr, t["hours"])):
                    probs.append("%s: dev lands on %s %s, %s is shut then" % (where, wd, dev.get("time"), tid))
                if a.get("needs_staff") and not any(d in du["days"] and in_hours(hr, du["hours"]) for _k, du in jobs_at.get((tid.split("/")[0], a["needs_staff"]), [])):
                    probs.append("%s: dev lands on %s %s, nobody at %s" % (where, wd, dev.get("time"), tid))
                if a.get("needs_item") and (dev.get("give") or {}).get(a["needs_item"], 0) < 1:
                    probs.append("%s: %s needs a %s, which the dev block does not give" % (where, tid, a["needs_item"]))
                stamp_lines = [ln for ln in (src_acts.get(t.get("act")) or {}).get("lines") or []
                               if isinstance(ln, dict) and ln.get("collect") and ln["collect"] in [o.get("target") for o in st["objectives"]]]
                now = [ln for ln in stamp_lines if d in days_of(ln.get("d", "mon-sun")) and in_hours(hr, ln.get("h", [0, 24]))]
                if stamp_lines and not now:
                    probs.append("%s: dev lands on %s %s, when no line of %s gives the stamp" % (where, wd, dev.get("time"), tid))
                if any("!rain" in str(ln.get("weather", "")) for ln in now) and not any(e.startswith("lyud.Weather.Preset") for e in ex):
                    probs.append("%s: the stamp's line wants no rain; the dev block leaves the weather to chance" % where)
            for it in dev.get("give") or {}:
                if '"%s"' % it not in inv:
                    probs.append("%s: dev gives %s, no item" % (where, it))
    rep.check("quest: %s, every stage reachable, its dev block playable" % ", ".join(q["id"] for q in x["quests"]), probs)

    # --- words
    probs = []
    keys = set()

    def walk(o):
        if isinstance(o, dict):
            for k, v in o.items():
                if k in ("prompt", "title", "keys", "win", "lose", "draw", "k", "name") and isinstance(v, str):
                    keys.add(v)
                walk(v)
        elif isinstance(o, list):
            for v in o:
                walk(v)
    walk({k: v for k, v in x.items() if k not in ("quests", "dev_points")})
    for cid, cd in x["collections"].items():
        keys |= {"city.coll.%s.%s" % (cid, p) for p in cd["pieces"]}
    for q in x["quests"]:
        keys |= {"quest.%s.%s" % (q["id"], s) for s in ("title", "desc", "done")}
        for st in q["stages"]:
            keys.add("quest.%s.%s.log" % (q["id"], st["id"]))
            keys |= {"quest.%s.%s.obj" % (q["id"], o["id"]) for o in st["objectives"]}
    keys |= {"dev.tp." + i for i, tp in tps.items() if i.startswith(("wfair.", "city.pt.wf_", "city.p_wfair", "city.q.wfair"))}
    keys |= {"item.%s.name" % g["item"] for s in x["shops"].values() for g in s["goods"]}
    for k in sorted(keys):
        ks = [k]
        if k.endswith(".*") or k not in words["en"]:
            pre = k[:-1] if k.endswith(".*") else k + "."
            ks = [w for w in words["en"] if w.startswith(pre) and w[len(pre):].isdigit()]
            if not ks:
                if k in words["en"]:
                    ks = [k]
                else:
                    probs.append("%s: no strings" % k)
                    continue
        for kk in ks:
            v = [words[lang].get(kk) for lang in LANGS]
            if not all(v):
                probs.append("%s: missing in %s" % (kk, ", ".join(lang for lang, s in zip(LANGS, v) if not s)))
            elif len(set(v)) < 3:
                probs.append("%s: the same text in two languages (%s)" % (kk, v))
    rep.check("words: %d keys of the fair in ru, en and ja" % len(keys), probs)

    # --- teleports
    face = pub.get("face_y", 7.9)
    boxes = pub["boxes"]

    def ground(wx, wy):
        tops = []
        for b in boxes:
            c, a = b["c"], math.radians(b.get("yaw", 0.0))
            dx, dy = wx - c[0], wy - c[1]
            u, v = dx * math.cos(a) + dy * math.sin(a), -dx * math.sin(a) + dy * math.cos(a)
            if abs(u) <= b["size"][0] / 2 and abs(v) <= b["size"][1] / 2:
                tops.append(c[2] + b["size"][2] / 2)
        return max(tops) if tops else None
    # the props' halves (along their yaw, across; CityKitFair.cpp), the rides' reach
    half = {"tent": (1.5, 1.7), "cash_booth": (0.95, 0.85), "cans_booth": (1.3, 1.62), "rings_booth": (1.3, 1.62), "luck_booth": (0.5, 0.9),
            "organ": (0.45, 0.75), "bench_table": (0.8, 1.0), "pole": (0.1, 0.1), "poster": (0.3, 0.5), "ride_hut": (0.6, 0.6)}
    reach = {"chain": 6.6, "boats": 4.6, "carousel": 4.5}

    def clear(wx, wy):
        worst = (99.0, "")
        for p in ff["props"]:
            if p["kind"] not in half:
                continue
            a = math.radians(p["yaw"])
            dx, dy = wx - p["at"][0], wy - p["at"][1]
            u, v = abs(dx * math.cos(a) + dy * math.sin(a)) - half[p["kind"]][0], abs(-dx * math.sin(a) + dy * math.cos(a)) - half[p["kind"]][1]
            dist = math.hypot(max(u, 0), max(v, 0)) if max(u, v) > 0 else max(u, v)
            worst = min(worst, (dist, p["kind"]))
        for r in ff["rides"]:
            if r["kind"] == "wheel":
                a = math.radians(r["yaw"])
                dx, dy = wx - r["at"][0], wy - r["at"][1]
                u, v = abs(dx * math.cos(a) + dy * math.sin(a)) - r["radius"], abs(-dx * math.sin(a) + dy * math.cos(a)) - 1.5
                dist = math.hypot(max(u, 0), max(v, 0)) if max(u, v) > 0 else max(u, v)
            else:
                dist = math.hypot(wx - r["at"][0], wy - r["at"][1]) - reach[r["kind"]]
            worst = min(worst, (dist, "the " + r["id"]))
        return worst
    ride_at = {r["id"]: r["at"] for r in ff["rides"]}
    # wfair.json's points: what each looks at
    looks = {"wfair.apples": "P-WFAIR-APPLE/apple_counter", "wfair.cash": "P-WFAIR-CASH/cash_window", "wfair.rings": "P-WFAIR-RINGS/rings_counter",
             "wfair.table": "P-WFAIR-TABLE/table_town", "wfair.chain": ride_at["chain"], "wfair.boats": ride_at["boats"],
             "wfair.organ": "P-WFAIR-ORGAN/organ_box", "wfair.wheel": ride_at["wheel"], "wfair.carousel": ride_at["carousel"]}
    for pid, pt in x["dev_points"].items():
        looks["city.pt." + pid] = pt["thing"]
    for pid, pl in extra.items():
        looks["city." + pid.lower().replace("-", "_")] = pid + "/" + pl["export"]["things"][0]["id"]
    for q in x["quests"]:
        for st in q["stages"]:
            if (st.get("dev") or {}).get("tp") in looks:
                looks.setdefault("city.q.%s" % q["id"], None)
    probs = []
    mine = [i for i in tps if i.startswith(("wfair.", "city.pt.wf_", "city.p_wfair", "city.p_ride_wheel", "city.q.wfair"))]
    for i in sorted(mine):
        tp = tps[i]
        wx, wy = tp["x"], tp["y"] + face
        g = ground(wx, wy)
        if g is None:
            probs.append("%s: no paving under %.1f, %.1f" % (i, tp["x"], tp["y"]))
            continue
        if "z" in tp and not (-20.0 <= tp["z"] - g * 100 <= 60.0):
            probs.append("%s: z %.0f cm, the paving at %.0f" % (i, tp["z"], g * 100))
        dist, what = clear(wx, wy)
        if dist < 0.3:
            probs.append("%s: %.2f m from %s" % (i, dist, what))
        target = looks.get(i)
        if isinstance(target, str):
            target = things[target]["ue"][0] / 100.0, things[target]["ue"][1] / 100.0
        if target:
            d = math.hypot(target[0] - wx, target[1] - wy)
            off = (math.degrees(math.atan2(target[1] - wy, target[0] - wx)) - tp["yaw"] + 180.0) % 360.0 - 180.0
            if abs(off) > (50.0 if i.startswith("wfair.") else 25.0):
                probs.append("%s: looks %.0f degrees away from what it is for" % (i, off))
            if not 0.7 <= d <= 9.0:
                probs.append("%s: %.1f m from what it is for" % (i, d))
    rep.check("teleports: %d of the fair's points on the paving, clear, facing their thing" % len(mine), probs)

    # --- the paper's numbers
    probs = []
    paper = {}
    for lang in LANGS:
        paper[lang] = load(CONTENT, "Localization", "paper", "strings_%s.json" % lang)
    ticket = next(g["price"] for g in x["shops"]["wfair_tickets"]["goods"] if g["item"] == "fair_ticket")
    rings = src_acts["wf_rings"]["game"]
    en_num = {1: "one", 2: "two", 3: "three", 4: "four", 5: "five", 6: "six", 7: "seven", 8: "eight"}
    # (the paper prints money in its own style, "4 руб." / "4 roubles" / "4ルーブル": f98107d7, then 0e4e2bd2 spelt the
    # English out in the paper's prose as its other articles do; the price is what is checked)
    facts = [("paper.wfair.fri.3", "en", ("A ride ticket is %d roubles" % ticket, "A ride ticket is %d rub." % ticket)),
             ("paper.wfair.fri.3", "ru", ("%d руб." % ticket, "%d ₽" % ticket)),
             ("paper.wfair.fri.3", "ja", ("%dルーブル" % ticket,)),
             ("paper.wfair.fri.1", "en", ("%s rings, %s points" % (en_num.get(rings["rounds"]), en_num.get(rings["need"])),))]
    for k, lang, wants in facts:
        if not any(w in (paper[lang].get(k) or "") for w in wants):
            probs.append("%s (%s) does not say «%s»" % (k, lang, wants[0]))
    rep.check("paper: the ticket's price and the hoopla's rings as the shop and the game have them", probs)

    print("wfair_check: %s" % ("all ok" if not rep.failed else "%d failed" % rep.failed))
    if "--check" in sys.argv and rep.failed:
        sys.exit(1)


if __name__ == "__main__":
    main()
