#!/usr/bin/env python3
"""Event wiring: every game event something LISTENS for has somebody who SENDS it, with that exact kind and argument.

    python3 tools/check_event_wiring.py            # errors (exit 1) and warnings
    python3 tools/check_event_wiring.py --orphans  # also the events sent that nothing listens for (info)
    python3 tools/check_event_wiring.py --senders  # print every sender found (event, target spec, where)

Every ULyudQuests::Notify(ctx, Event, Target) goes to the quests, the diary's day (ULyudDayLog), the town's rumours
(ULyudTownRumours), the circles a guest is at (ULyudCircles) and the fair friend (ULyudFriends). A listener waiting for an
(event, target) that nothing sends never fires: a quest step that can never be done, a diary topic never written, a rumour
never going round (round 12: the yard games never called Notify; docs/audits/unconnected_j_1222.md).

The listeners (data the game reads):
* Content/UI/quests.json: every quest's start_on and every objective (alternatives "a|b" each; have/bring are not events:
  "have" counts the pocket, "bring" is a talk);
* Content/UI/daylog.json "rules" (tools/daylog/content.py RULES): event + target ("" any, "x*" prefix, "~x" contains);
* Content/PeopleData/rumours.json "rules" (tools/rumours/rumours.py): event + target ("*" any, "x*" prefix);
* Content/PeopleData/circle_guest.json: a circle's "deed" event/target and its occasion's "contest" event.

The senders:
* the C++ source: every Quests::Notify( call, with the event and target read from the call: TEXT("x") literals (a ternary of
  literals gives each), a literal prefix + anything (`TEXT("shower_") + Id`), Printf patterns (`t%d`), a local variable
  set from literals, a helper of the same file that returns literals (AnimalFriends QuestTarget). A Notify whose event or
  target is a parameter of its function makes that function a wrapper: its calls in the same file are read the same way
  (HeroEvent, ULyudKiteFlying::Event, ULyudWinterPlay::Event). The sailing school's `Ev.Quest.push_back("sail ...")`.
  The developer's console (LyudDev, the Quests console command) is no sender.
* the data the code sends from (ULyudCityThings): every act's event/target in Content/City/interiors.json (a game act wins
  its target too), every topic ("ask"), every text ("read"), every plot with things ("visit"), every collection's pieces
  ("stamp" set/piece, "stamp_set" and "collection" the set); the cruise's events (Content/Cruise/cruise.json, "cruise_event").
* a target the code takes from data (an item, a species, a place, a festival's phase) is checked against that data where a
  resolver below knows it; else the listener's word must at least appear somewhere in the source or the data (a warning).

Matching follows the game: quests compare targets ignoring case (FString ==, StartsWith), the diary and the rumours compare
std::strings exactly. ALLOW below lists what cannot be wired tonight, each with its reason; a listed entry that is wired
after all is reported so the list stays short.
"""
import collections
import glob
import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SRC = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source", "Lyudmilovsk")
CONTENT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content")

# (listener source, event, target) -> why it is allowed to wait for an event nobody sends
ALLOW = {
}
# events whose code senders pass on what the town's data holds (an act's target, a collection's piece, a plot, a topic):
# their target is checked against that data, not taken as "anything"
DATA_EVENTS = ("do", "win", "visit", "ask", "stamp", "stamp_set", "collection", "cruise_event", "look")
# senders that are not the game (a developer's or the console's)
NOT_SENDERS = ("Private/Dev/LyudDev.cpp",)   # and the Quests console command (a Notify of `Args[..]`)


def load(rel):
    with open(os.path.join(CONTENT, rel), encoding="utf-8") as f:
        return json.load(f)


# ---------------------------------------------------------------------------------------------------------- C++ parsing
def strip_comments(s):
    s = re.sub(r"/\*.*?\*/", lambda m: " " * len(m.group(0)), s, flags=re.S)
    return re.sub(r"//[^\n]*", lambda m: " " * len(m.group(0)), s)


def split_args(src, i):
    """src[i] is just after '('; returns (args, index after ')')."""
    depth, cur, args, j = 0, [], [], i
    in_str = False
    while j < len(src):
        c = src[j]
        if in_str:
            cur.append(c)
            if c == "\\":
                cur.append(src[j + 1])
                j += 1
            elif c == '"':
                in_str = False
        elif c == '"':
            in_str = True
            cur.append(c)
        elif c in "([{":
            depth += 1
            cur.append(c)
        elif c in ")]}":
            if depth == 0:
                args.append("".join(cur).strip())
                return args, j + 1
            depth -= 1
            cur.append(c)
        elif c == "," and depth == 0:
            args.append("".join(cur).strip())
            cur = []
        else:
            cur.append(c)
        j += 1
    return args, j


FUNC_RE = re.compile(r"\n[^\n;{}]*?\b(?:(\w+)::)?(\w+)\s*\(([^;{}]*?)\)\s*(?:const\s*)?\{")


def functions(src):
    """[(start, end, class, name, [param names])] of the function bodies at file level (by brace matching)."""
    out = []
    for m in FUNC_RE.finditer(src):
        name = m.group(2)
        if name in ("if", "for", "while", "switch", "catch", "return"):
            continue
        start = m.end() - 1
        depth, j = 0, start
        while j < len(src):
            if src[j] == "{":
                depth += 1
            elif src[j] == "}":
                depth -= 1
                if depth == 0:
                    break
            j += 1
        params = []
        for p in m.group(3).split(","):
            p = p.split("=")[0].strip()
            mm = re.search(r"(\w+)\s*$", p)
            if mm:
                params.append(mm.group(1))
        out.append((start, j, m.group(1), name, params))
    return out


LIT = re.compile(r'TEXT\("((?:[^"\\]|\\.)*)"\)')


def enclosing(funcs, pos):
    best = None
    for f in funcs:
        if f[0] <= pos <= f[1] and (best is None or f[0] > best[0]):
            best = f
    return best


def target_specs(expr, src, funcs, pos, depth=0):
    """What a target expression can be: [("lit", s) | ("pre", s) | ("re", pattern) | ("any", why)]."""
    e = expr.strip()
    while e.startswith("*(") and e.endswith(")"):
        e = e[2:-1].strip()
    if e in ("", "FString()", "TEXT(\"\")"):
        return [("lit", "")]
    # FString(TEXT("aton_")) + What, TEXT("shower_") + Id
    m = re.match(r'^(?:FString\()?TEXT\("([^"]*)"\)\)?\s*\+', e)
    if m:
        return [("pre", m.group(1))]
    m = re.match(r'^FString::Printf\(TEXT\("([^"]*)"\)', e)
    if m:
        pat = re.escape(m.group(1)).replace("%d", r"\d+").replace("%s", ".*").replace(r"\%d", r"\d+").replace(r"\%s", ".*")
        return [("re", pat)]
    if "+" not in e and LIT.search(e):
        # a literal or a ternary of literals: every literal of it (a non-literal arm is "any")
        return [("lit", s) for s in LIT.findall(e)]
    if depth < 2:
        # a local variable set from literals before the call
        if re.match(r"^\w+$", e):
            f = enclosing(funcs, pos)
            body = src[f[0]:pos] if f else src[max(0, pos - 3000):pos]
            ms = list(re.finditer(r"\b%s\s*=\s*([^;]+);" % re.escape(e), body))
            if ms:
                return target_specs(ms[-1].group(1), src, funcs, pos, depth + 1)
        # a helper of this file returning literals
        m = re.match(r"^(\w+)\(", e)
        if m:
            for f in funcs:
                if f[3] == m.group(1):
                    lits = re.findall(r'return\s+([^;]+);', src[f[0]:f[1]])
                    out = []
                    for r in lits:
                        out += [("lit", s) for s in LIT.findall(r)]
                    if out:
                        return out
    return [("any", e)]


def event_names(expr):
    return LIT.findall(expr)


def cpp_senders():
    """{event: [(spec, where)]} from the source tree, and a list of notes."""
    senders = collections.defaultdict(list)
    files = sorted(glob.glob(os.path.join(SRC, "**", "*.cpp"), recursive=True) +
                   glob.glob(os.path.join(SRC, "**", "*.h"), recursive=True))
    for path in files:
        rel = os.path.relpath(path, SRC)
        if rel in NOT_SENDERS:
            continue
        with open(path, encoding="utf-8", errors="replace") as fh:
            src = strip_comments(fh.read())
        if "Quests::Notify(" not in src and "Ev.Quest.push_back(" not in src and "NoteEvent(" not in src:
            continue
        funcs = functions(src)
        wrappers = []   # (name, event param index or None, fixed event, target param index or None)
        for m in re.finditer(r"Quests::Notify\(", src):
            args, _ = split_args(src, m.end())
            if len(args) < 2 or "Args[" in args[1]:
                continue
            line = src.count("\n", 0, m.start()) + 1
            where = "%s:%d" % (rel, line)
            f = enclosing(funcs, m.start())
            params = f[4] if f else []
            ev_expr = args[1]
            tg_expr = args[2] if len(args) > 2 else ""
            evs = event_names(ev_expr)
            ev_param = params.index(ev_expr) if ev_expr in params else None
            tg_param = params.index(tg_expr) if tg_expr in params else None
            if f and (ev_param is not None or (tg_param is not None and evs)):
                wrappers.append((f[3], ev_param, evs, tg_param, where))
                continue
            if not evs:
                senders["?"].append((("any", tg_expr), where + " (event %s)" % ev_expr, "all"))
                continue
            for ev in evs:
                for spec in target_specs(tg_expr, src, funcs, m.start()):
                    senders[ev].append((spec, where, "all"))
        for name, ev_param, evs, tg_param, wwhere in wrappers:
            calls = 0
            for m in re.finditer(r"(?<![\w:.>])%s\(" % re.escape(name), src):
                # skip the definition itself
                before = src[max(0, m.start() - 2):m.start()]
                if before.endswith("::"):
                    continue
                args, end = split_args(src, m.end())
                if end < len(src) and re.match(r"\s*(const\s*)?\{", src[end:end + 10]):
                    continue
                line = src.count("\n", 0, m.start()) + 1
                where = "%s:%d (via %s)" % (rel, line, name)
                ev_list = evs
                if ev_param is not None:
                    if ev_param >= len(args):
                        continue
                    ev_list = event_names(args[ev_param])
                tg = args[tg_param] if tg_param is not None and tg_param < len(args) else ""
                calls += 1
                for ev in ev_list:
                    for spec in target_specs(tg, src, funcs, m.start()):
                        senders[ev].append((spec, where, "all"))
            if not calls and ev_param is None:
                # called from other files only: its target is whatever they pass
                for ev in evs:
                    senders[ev].append((("any", "a parameter of " + name), wwhere, "all"))
        # the quests' own events (ULyudQuests::HandleEvent: only the quests hear them) and the diary's (ULyudDayLog::NoteEvent)
        for call, aud in (("HandleEvent(", "quest"), ("ULyudDayLog::NoteEvent(", "diary")):
            for m in re.finditer(r"(?<![\w:])" + re.escape(call), src):
                args, _ = split_args(src, m.end())
                off = 0 if call == "HandleEvent(" else 1
                if len(args) <= off or src[m.start() - 6:m.start()].endswith("void ") or "Event" == args[off]:
                    continue
                line = src.count("\n", 0, m.start()) + 1
                for ev in event_names(args[off]):
                    if ev == "settle":
                        continue
                    for spec in target_specs(args[off + 1] if len(args) > off + 1 else "", src, funcs, m.start()):
                        senders[ev].append((spec, "%s:%d" % (rel, line), aud))
        # the sailing school: Ev.Quest.push_back("sail <what>")
        for m in re.finditer(r'Ev\.Quest\.push_back\(\s*"sail ([^"]*)"\s*(\+)?', src):
            line = src.count("\n", 0, m.start()) + 1
            senders["sail"].append((("pre" if m.group(2) else "lit", m.group(1)), "%s:%d" % (rel, line), "all"))
    return senders


# -------------------------------------------------------------------------------------------------------------- data
def data_senders(senders):
    city = load("City/interiors.json")
    for aid, a in city["acts"].items():
        ev, tg = a.get("event", "do"), a.get("target", "")
        senders[ev].append((("lit", tg), "interiors act " + aid, "all"))
        if a.get("game"):
            senders["win"].append((("lit", tg), "interiors act %s (game)" % aid, "all"))
    for tid in city.get("topics", {}):
        senders["ask"].append((("lit", tid), "interiors topic", "all"))
    for tx in city.get("texts", {}):
        senders["read"].append((("lit", tx), "interiors text", "all"))
    for t in city.get("things", []):
        if t.get("plot"):
            senders["visit"].append((("lit", t["plot"]), "interiors thing plot", "all"))
    for cid, c in city.get("collections", {}).items():
        senders["stamp_set"].append((("lit", cid), "collection", "all"))
        senders["collection"].append((("lit", cid), "collection", "all"))
        for p in c.get("pieces") or []:
            senders["stamp"].append((("lit", "%s/%s" % (cid, p)), "collection %s" % cid, "all"))
        if not c.get("pieces"):
            senders["stamp"].append((("pre", cid + "/"), "collection %s (pieces given by code)" % cid, "all"))
    cruise = load("Cruise/cruise.json")
    for e in cruise.get("events", []):
        if isinstance(e, dict) and e.get("id"):
            senders["cruise_event"].append((("lit", e["id"]), "cruise.json event", "all"))


def domains():
    """The data a dynamic target is drawn from, per event: {event: set of values} (a value may be matched by prefix)."""
    d = {}
    places = {p["id"] for p in load("UI/map.json")["places"]}
    species = {s["id"] if isinstance(s, dict) else s for s in (load("BirdsData/species.json").get("species")
                                                               if isinstance(load("BirdsData/species.json"), dict) else load("BirdsData/species.json"))}
    fest = load("PeopleData/festivals.json")["festivals"]
    fid = {f["id"] for f in fest}
    visit = set(fid)
    watch = set()
    for f in fest:
        for p in f.get("program") or []:
            visit.add("%s.%s" % (f["id"], p["id"]))
            for s in p.get("show") or []:
                watch.add(s)
                watch.add("%s.%s" % (f["id"], s))
    d["reach"] = places
    d["animal_walk_reach"] = places
    for ev in ("bird_seen", "bird_tamed", "feeder_visit", "corvid_snatch", "corvid_gift"):
        d[ev] = species
    d["festival"] = fid
    d["festival_visit"] = visit
    d["festival_watch"] = watch
    with open(os.path.join(SRC, "Private", "Kitchen", "KitchenModel.cpp"), encoding="utf-8") as f:
        d["cook"] = set(re.findall(r'\{ "(\w+)", "dish_', f.read()))
    # a game won against a regular: "beat <their name key>" (CityThingsModel: E.Opponent = R->Name)
    regs = load("City/interiors.json").get("regulars") or {}
    d["beat"] = {r.get("name", "") for r in (regs.values() if isinstance(regs, dict) else regs)}
    listeners = load("UI/quest_scenes.json").get("listeners") or []
    d["bird_call"] = {"%s.%s" % (s, l["person"]) for l in listeners for s in species}
    return d


# -------------------------------------------------------------------------------------------------------------- listeners
def listeners():
    out = []   # (source, event, target, matching: "quest" | "exact")
    for q in load("UI/quests.json")["quests"]:
        so = q.get("start_on")
        if so:
            for ev in so.get("event", "").split("|"):
                out.append(("quest %s start" % q["id"], ev, so.get("target", ""), "quest"))
        for st in q.get("stages", []):
            for o in st.get("objectives", []):
                if o["event"] in ("have", "bring"):
                    continue
                for ev in o["event"].split("|"):
                    out.append(("quest %s.%s" % (q["id"], o["id"]), ev, o.get("target", ""), "quest"))
    for r in load("UI/daylog.json")["rules"]:
        out.append(("diary rule %s" % r["topic"], r["event"], r.get("target", ""), "diary"))
    for r in load("PeopleData/rumours.json")["rules"]:
        out.append(("rumour rule %s" % r["kind"], r["event"], r.get("target", ""), "exact"))
    for c in load("PeopleData/circle_guest.json")["circles"]:
        dd = c.get("deed")
        if dd:
            out.append(("circle %s deed" % c["id"], dd["event"], dd.get("target", ""), "exact"))
        occ = c.get("occasion") or {}
        if occ.get("contest"):
            out.append(("circle %s contest" % c["id"], occ["contest"], "", "exact"))
    return out


# ---------------------------------------------------------------------------------------------------------------- matching
def matches(pattern, spec, fold):
    kind, v = spec
    p = pattern
    if fold:
        p, v = p.lower(), v.lower()
    if p in ("", "*") or kind == "any":
        return True
    if p.startswith("~"):
        sub = p[1:]
        return sub in v or kind in ("pre", "re")
    if p.endswith("*"):
        pre = p[:-1]
        if kind == "lit":
            return v.startswith(pre)
        if kind == "pre":
            return v.startswith(pre) or pre.startswith(v)
        return True
    if kind == "lit":
        return p == v
    if kind == "pre":
        return p.startswith(v)
    if kind == "re":
        return re.fullmatch(v, p, re.I if fold else 0) is not None
    return False


_CORPUS = None


def corpus_has(word):
    global _CORPUS
    if _CORPUS is None:
        parts = []
        for pat in ("**/*.cpp", "**/*.h"):
            for p in glob.glob(os.path.join(SRC, pat), recursive=True):
                parts.append(open(p, encoding="utf-8", errors="replace").read())
        for p in glob.glob(os.path.join(CONTENT, "**", "*.json"), recursive=True):
            if "Localization" in p:
                continue
            parts.append(open(p, encoding="utf-8", errors="replace").read())
        _CORPUS = "\n".join(parts).lower()
    return word.lower() in _CORPUS


def main():
    show_orphans = "--orphans" in sys.argv
    senders = cpp_senders()
    data_senders(senders)
    if "--senders" in sys.argv:
        for ev in sorted(senders):
            for spec, where, aud in senders[ev]:
                print("%-20s %-4s %-30s %-5s %s" % (ev, spec[0], spec[1][:30], aud, where))
        return 0
    dom = domains()
    errors, warnings, allowed_hit = [], [], set()
    lst = listeners()
    for src_name, ev, tg, how in lst:
        fold = how == "quest"
        key = (src_name, ev, tg)
        # the quests hear Notify and their own HandleEvent; the diary Notify and NoteEvent; the rest Notify only
        sends = [(s, w) for s, w, aud in senders.get(ev, []) if (aud == "all" or aud == how)
                 and not (ev in DATA_EVENTS and s[0] == "any")]
        problem = None
        if not sends:
            problem = "event %s: nothing sends it" % ev
        else:
            concrete = [s for s, _ in sends if s[0] != "any"]
            if any(matches(tg, s, fold) for s in concrete):
                pass
            elif any(s[0] == "any" for s, _ in sends):
                # a target the code takes from data: the data must have it
                if ev in dom and tg not in ("", "*"):
                    vals = dom[ev]
                    ok = any(matches(tg, ("lit", v), fold) for v in vals)
                    if not ok:
                        problem = "event %s target %s: not one the code can send (from its data: %s, ...)" % (
                            ev, tg, ", ".join(sorted(vals)[:4]))
                elif tg not in ("", "*") and not tg.startswith("~") and not corpus_has(tg.rstrip("*")):
                    warnings.append("%s: %s %s: the target appears nowhere in the source or the data" % (src_name, ev, tg))
            else:
                problem = "event %s target %s: sent only as %s" % (
                    ev, tg or "(any)", ", ".join(sorted({"%s%s" % (s[1], "*" if s[0] == "pre" else "") for s, _ in sends}))[:200])
        if problem:
            if key in ALLOW:
                allowed_hit.add(key)
            else:
                errors.append("%s: %s" % (src_name, problem))
    for key in sorted(set(ALLOW) - allowed_hit):
        warnings.append("ALLOW entry %s is wired now (or gone): drop it from the list" % (key,))
    for w in warnings:
        print("warn  ", w)
    for e in errors:
        print("ERROR ", e)
    if show_orphans:
        heard = collections.defaultdict(list)
        for src_name, ev, tg, how in lst:
            heard[ev].append(tg)
        for ev in sorted(senders):
            if ev in heard or ev == "?":
                continue
            where = sorted({w.split(" ")[0] for _, w, _a in senders[ev]})
            print("info   sent, nobody listens: %s (%s)" % (ev, ", ".join(where[:3])))
    print("check_event_wiring: %d listeners, %d sent events: %d errors, %d warnings, %d allowed" % (
        len(lst), len(senders), len(errors), len(warnings), len(allowed_hit)))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
