#!/usr/bin/env python3
"""Checks the interact run lists (Content/Dev/interact_run/*.json, docs/interact_run.md) without the engine: every item
names things that exist, so an hour of the Mac is not spent on a typo.

  - the list: "run", "items"; each item an id ([a-z0-9_]+, unique), a "pr" number, a "title", a timeout (its own or the
    list's defaults), known fields only;
  - "tp" a teleport point (Content/Dev/teleports/*.json, Content/UI/map.json places, Content/City/city_plan.json plots,
    spots and promenade units, the C++ FAutoTeleport points), "tp_at" [x, y, z|null, yaw];
  - "weekday" mon..sun, "time" HH:MM, "weather" a preset of lyud.Weather.Preset, "give"/"take"/item checks real items
    (LyudInventory.cpp and the fish, as tools/check_data.py reads them), "quest" a quest of Content/UI/quests.json with
    that stage;
  - "aim": one of thing (a thing id of Content/City/interiors.json), actor (a class name part of a UCLASS in Source/),
    at, look; side/door values;
  - "act"/"after" steps: a key name the driver can press, {"cmd": a console command or variable that exists (the game's
    or the engine's)}, {"wait": seconds}; "setup"/"prep" lines are console commands too;
  - "checks": a known kind with its fields; sound ids are imported pools (Content/Audio/**/S_<id>_NN), a sound alias
    (Content/City/sound_alias.json) or a sound asset name; stamps a set/piece of the interiors' collections; a state
    check's regex compiles.
Prints an estimate of the run's wall time (settle + steps + timeout per item, ~45 s per save, plus the start).

  tools/check_interact_run.py [list.json ...]     (default: every list)        exit 1 on a problem
"""
import glob
import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
CONTENT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content")
SRC = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source", "Lyudmilovsk")

ITEM_FIELDS = {"id", "pr", "title", "skip", "weekday", "time", "weather", "money", "give", "take", "quest", "setup", "tp",
               "tp_at", "settle", "aim", "prep", "act", "checks", "wait", "timeout", "save", "shot", "after", "note", "look"}
AIM_FIELDS = {"thing", "actor", "at", "look", "pitch", "z", "stand", "side", "door", "radius"}
CHECK_FIELDS = {"kind", "what", "owner", "id", "cmd", "match", "delta", "delta_min", "delta_max", "min", "max", "count", "stamp", "quest", "stage",
                "not", "phase", "saved", "note"}
KINDS = {"hand": set(), "sound": {"id"}, "state": {"cmd", "match"}, "money": set(), "item": {"id"}, "stamp": {"stamp"},
         "quest": {"quest", "stage"}, "prompt": set(), "thing": set(), "seated": set(), "bike": set()}
HAND_WHAT = {"touch", "override", "hold", "left", "reach", "any"}
WEEKDAYS = {"mon", "tue", "wed", "thu", "fri", "sat", "sun"}
SIDES = {"push", "swing", "front", "back"}
KEYS = set("ABCDEFGHIJKLMNOPQRSTUVWXYZ") | {"Zero", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine",
       "Escape", "Tab", "SpaceBar", "Enter", "BackSpace", "LeftShift", "LeftControl", "LeftAlt", "Up", "Down", "Left",
       "Right", "LeftMouseButton", "RightMouseButton", "MiddleMouseButton", "MouseScrollUp", "MouseScrollDown",
       "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12"}
# engine commands and variables a list may use (not the game's own)
ENGINE_CMDS = {"quit", "shot", "highresshot", "stat", "slomo", "pause", "show", "viewmode", "ce", "py"}
ENGINE_CVAR = re.compile(r"^(r|t|sg|a|au|fx|foliage|grass|p|s|ai|net|gc)\.[A-Za-z0-9_.]+$")

problems = []


def bad(where, msg):
    problems.append("%s: %s" % (where, msg))


def load(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def sources():
    out = []
    for f in glob.glob(os.path.join(SRC, "**", "*.*"), recursive=True):
        if f.endswith((".cpp", ".h")):
            with open(f, encoding="utf-8", errors="ignore") as h:
                out.append(h.read())
    return out


def gather():
    src = sources()
    allsrc = "\n".join(src)
    tps = set()
    for f in glob.glob(os.path.join(CONTENT, "Dev", "teleports", "*.json")):
        tps |= {t["id"] for t in load(f).get("teleports", [])}
    tps |= {p["id"] for p in load(os.path.join(CONTENT, "UI", "map.json")).get("places", [])}
    plan = load(os.path.join(CONTENT, "City", "city_plan.json"))
    for key in ("plots", "spots", "promenade_units"):
        tps |= {o["id"] for o in plan.get(key, []) if isinstance(o, dict) and "id" in o}
    tps |= set(re.findall(r'FAutoTeleport\s+\w+\(\s*TEXT\("([^"]+)"\)', allsrc))
    cmds = set(re.findall(r'(?:FAutoConsole\w+|TAutoConsoleVariable<[^>]+>)\s+\w+\s*\(\s*(?:TEXT\()?\s*"([^"]+)"', allsrc))
    cmds |= set(re.findall(r'RegisterConsole(?:Command|Variable)\w*\(\s*(?:TEXT\()?\s*"([^"]+)"', allsrc))
    cmds = {c.lower() for c in cmds}
    classes = set(re.findall(r"\bclass\s+(?:LYUDMILOVSK_API\s+)?[AU](\w+)\s*(?::|\{|final)", allsrc))
    interiors = load(os.path.join(CONTENT, "City", "interiors.json"))
    things = {t["id"] for t in interiors["things"] if "id" in t}
    stamps = set()
    for sid, c in interiors.get("collections", {}).items():
        stamps |= {"%s/%s" % (sid, p) for p in c.get("pieces", [])}
    quests = {}
    for q in load(os.path.join(CONTENT, "UI", "quests.json"))["quests"]:
        quests[q["id"]] = [s["id"] for s in q.get("stages", [])]
    inv = open(os.path.join(SRC, "Private", "LyudInventory.cpp"), encoding="utf-8").read()
    body = inv[inv.index("MakeDefs()"):inv.index("const TArray<FLyudItemDef>& ULyudInventory::AllDefs()")]
    items = set(re.findall(r'\b(?:Drink|Good|FeedGood|Wear|Bait)\(TEXT\("(\w+)"\)', body))
    items |= set(re.findall(r'\.Id = TEXT\("(\w+)"\)', body))
    items |= set(re.findall(r'TEXT\("(find_\w+)"\)', body))
    fm = open(os.path.join(SRC, "Private", "Fishing", "FishingModel.cpp"), encoding="utf-8").read()
    gfish = fm[fm.index("GFish[] = {"):]
    gfish = gfish[:gfish.index("};")]
    items |= {"fish_" + x.lower() for x in re.findall(r'\{\s*"(\w+)",', gfish)}
    sounds, assets = set(), set()
    for f in glob.glob(os.path.join(CONTENT, "Audio", "**", "S_*.uasset"), recursive=True):
        name = os.path.splitext(os.path.basename(f))[0]
        assets.add(name)
        m = re.match(r"S_(.+)_\d+$", name)
        if m:
            sounds.add(m.group(1))
    alias = load(os.path.join(CONTENT, "City", "sound_alias.json"))
    sounds |= {k for k in alias if not k.startswith("_")}
    weather = set()
    m = re.search(r'TEXT\("lyud\.Weather\.Preset"\),\s*TEXT\("Force a weather: ([^"]+)"\)', allsrc)
    if m:
        weather = {w.strip() for w in m.group(1).replace(";", ",").split(",") if w.strip()}
    return dict(tps=tps, cmds=cmds, classes=classes, things=things, stamps=stamps, quests=quests, items=items,
                sounds=sounds, assets=assets, weather=weather)


def check_cmd(where, line, K):
    words = line.replace("{actor}", "X").replace("{thing}", "X").split()
    if not words:
        bad(where, "an empty console line")
        return
    c = words[0].lower()
    if c in K["cmds"] or c in ENGINE_CMDS or ENGINE_CVAR.match(c):
        return
    bad(where, "console line %r: no command or variable %s in Source/ (or the engine's known ones)" % (line, words[0]))


def check_steps(where, steps, K):
    if not isinstance(steps, list):
        bad(where, "steps must be a list")
        return 0.0
    t = 0.0
    for n, s in enumerate(steps):
        w = "%s step %d" % (where, n + 1)
        if isinstance(s, str):
            s = {"key": s}
        if not isinstance(s, dict):
            bad(w, "a step is a key name or an object")
            continue
        if "key" in s:
            if s["key"] not in KEYS:
                bad(w, "unknown key %r (UE key names: E, Escape, LeftMouseButton, One...)" % s["key"])
            t += float(s.get("hold", 0.0)) + 0.05
            if s.get("via") not in (None, "slate", "pc"):
                bad(w, "via is slate or pc")
        elif "cmd" in s:
            check_cmd(w, s["cmd"], K)
        elif "wait" in s:
            if not isinstance(s["wait"], (int, float)) or s["wait"] < 0:
                bad(w, "wait is seconds")
            else:
                t += s["wait"]
        else:
            bad(w, "a step has key, cmd or wait")
    return t


def check_item(where, it, K, defaults):
    for f in it:
        if f not in ITEM_FIELDS:
            bad(where, "unknown field %r" % f)
    if not isinstance(it.get("pr"), int):
        bad(where, "pr: the PR number")
    if not it.get("title"):
        bad(where, "no title")
    if "timeout" not in it and "timeout" not in defaults:
        bad(where, "no timeout (its own or the list's defaults)")
    if it.get("skip"):
        return 0.0
    if "weekday" in it and it["weekday"] not in WEEKDAYS:
        bad(where, "weekday %r" % it["weekday"])
    if "time" in it and not re.match(r"^([01]\d|2[0-3]):[0-5]\d$", str(it["time"])):
        bad(where, "time %r is not HH:MM" % it["time"])
    if "weather" in it and K["weather"] and it["weather"] not in K["weather"]:
        bad(where, "weather %r is not a preset (%s)" % (it["weather"], ", ".join(sorted(K["weather"]))))
    for i in list(it.get("give", {})) + list(it.get("take", [])):
        if i not in K["items"]:
            bad(where, "item %r is not in LyudInventory.cpp" % i)
    if "quest" in it:
        q = it["quest"]
        if q.get("id") not in K["quests"]:
            bad(where, "quest %r not in quests.json" % q.get("id"))
        elif str(q.get("stage")) not in K["quests"][q["id"]] and not str(q.get("stage")).isdigit():
            bad(where, "quest %s has no stage %r" % (q["id"], q.get("stage")))
    for line in it.get("setup", []) + it.get("prep", []):
        check_cmd(where + " setup/prep", line, K)
    if "tp" in it and it["tp"] not in K["tps"]:
        bad(where, "teleport %r does not exist" % it["tp"])
    if "tp_at" in it:
        a = it["tp_at"]
        if not (isinstance(a, list) and 2 <= len(a) <= 4):
            bad(where, "tp_at is [x, y, z|null, yaw]")
    aim = it.get("aim")
    if aim is not None:
        for f in aim:
            if f not in AIM_FIELDS:
                bad(where, "aim: unknown field %r" % f)
        targets = [k for k in ("thing", "actor", "at", "look") if k in aim]
        if len(targets) > 1 or (not targets and "pitch" not in aim):
            bad(where, "aim: one of thing, actor, at, look (or only a pitch)")
        if "thing" in aim and aim["thing"] not in K["things"]:
            bad(where, "aim: no thing %r in interiors.json" % aim["thing"])
        if "actor" in aim and not any(aim["actor"] in c for c in K["classes"]):
            bad(where, "aim: no class with %r in its name in Source/" % aim["actor"])
        if "side" in aim and aim["side"] not in SIDES:
            bad(where, "aim: side %r" % aim["side"])
        if "door" in aim and aim["door"] not in ("shut", "open", "any"):
            bad(where, "aim: door %r" % aim["door"])
    t = check_steps(where + " act", it.get("act", []), K)
    t_after = check_steps(where + " after", it.get("after", []), K)
    checks = it.get("checks", [])
    if not checks and not it.get("look"):
        bad(where, "no checks (a picture-only item needs \"look\": what a person must see in it)")
    for n, c in enumerate(checks):
        w = "%s check %d" % (where, n + 1)
        kind = c.get("kind")
        if kind not in KINDS:
            bad(w, "unknown kind %r (%s)" % (kind, ", ".join(sorted(KINDS))))
            continue
        for f in c:
            if f not in CHECK_FIELDS:
                bad(w, "unknown field %r" % f)
        for f in KINDS[kind]:
            if f not in c:
                bad(w, "%s needs %s" % (kind, f))
        if kind == "hand" and c.get("what", "any") not in HAND_WHAT:
            bad(w, "hand what %r" % c.get("what"))
        if kind in ("hand", "prompt") and c.get("owner") and not any(c["owner"] in k for k in K["classes"]):
            bad(w, "owner %r is no part of a class name in Source/" % c["owner"])
        if kind == "sound":
            ids = c["id"] if isinstance(c.get("id"), list) else [c.get("id")]
            for s in ids:
                if s not in K["sounds"] and s not in K["assets"]:
                    bad(w, "sound %r: no imported S_%s_NN, no sound alias" % (s, s))
        if kind == "item" and c.get("id") not in K["items"]:
            bad(w, "item %r is not in LyudInventory.cpp" % c.get("id"))
        if kind in ("money", "item") and not any(k in c for k in ("delta", "delta_min", "delta_max", "min", "max", "count")):
            bad(w, "%s needs delta, min, max or count" % kind)
        if kind == "stamp" and c.get("stamp") not in K["stamps"]:
            bad(w, "stamp %r is not a set/piece of the interiors' collections" % c.get("stamp"))
        if kind == "quest":
            if c.get("quest") not in K["quests"]:
                bad(w, "quest %r not in quests.json" % c.get("quest"))
            elif c.get("stage") != "done" and c.get("stage") not in K["quests"][c["quest"]]:
                bad(w, "quest %s has no stage %r" % (c["quest"], c.get("stage")))
        if kind == "state":
            check_cmd(w, c.get("cmd", ""), K)
            try:
                re.compile(c.get("match", ""))
            except re.error as e:
                bad(w, "match does not compile: %s" % e)
        if kind == "bike" and c.get("what", "on") not in ("on", "leading"):
            bad(w, "bike what is on or leading")
        if c.get("phase") not in (None, "before", "act"):
            bad(w, "phase is before or act")
    timeout = float(it.get("timeout", defaults.get("timeout", 12)))
    settle = float(it.get("settle", defaults.get("settle", 2.5)))
    est = settle + 0.4 + 1.5 + max(t, timeout) + 0.5 + t_after + (45.0 if it.get("save") else 0.0)
    return est


def check_list(path, K):
    where = os.path.relpath(path, ROOT)
    try:
        data = load(path)
    except ValueError as e:
        bad(where, "does not parse: %s" % e)
        return
    if not data.get("run"):
        bad(where, "no run name")
    defaults = data.get("defaults", {})
    for line in data.get("setup", []):
        check_cmd(where + " setup", line, K)
    ids = set()
    total = 60.0  # the start: the town up, the warm-up
    for n, it in enumerate(data.get("items", [])):
        iid = it.get("id", "")
        w = "%s item %d %s" % (where, n + 1, iid)
        if not re.match(r"^[a-z0-9_]+$", iid):
            bad(w, "id must be [a-z0-9_]+")
        if iid in ids:
            bad(w, "duplicate id")
        ids.add(iid)
        total += check_item(w, it, K, defaults)
    n_items = len(data.get("items", []))
    print("%s: %d items, at most ~%.1f min (every item to its timeout)" % (where, n_items, total / 60.0))
    if total > 20 * 60:
        bad(where, "the run could take %.0f min: over 20 (aim under 15; split it or cut timeouts)" % (total / 60.0))


def main(argv):
    paths = argv[1:] or sorted(glob.glob(os.path.join(CONTENT, "Dev", "interact_run", "*.json")))
    K = gather()
    for p in paths:
        check_list(p, K)
    for p in problems:
        print("PROBLEM " + p)
    print("check_interact_run: %d lists, %d problems" % (len(paths), len(problems)))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
