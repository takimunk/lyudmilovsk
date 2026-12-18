#!/usr/bin/env python3
"""Can the hero get into every place, and does he ever have a reason to look for it? A report, from the data.

    python3 tools/city/place_reach_audit.py [-v]

Reads the GENERATED data (Content/City/interiors.json, city_plan.json, Content/UI/map.json, Content/UI/quests.json,
Content/Dev/teleports/*.json, every Content/Localization/**/strings_ru.json, Content/PeopleData) and the sources that
place things without an export (tools/city/extra_places.json, tools/south.py, tools/world_map.py). Sections:

1. doors: every place with things has a way in. A plan plot gets an ALyudDoor in each "street" entrance of its building
   export (unreal/scripts/import_city.py place: never locked, no hours); a promenade unit's doorway is open; a street
   machine, a yard, a stall or the extra places stand outdoors or are entered by code (the hero's room, the ship, the
   yacht school). Doors spawned from data with "locked": the yacht school's (Content/City/sailing_boathouse.json).
2. hours: a place whose things (other than seats, beds, doors: `any_hour`) are never open in a week, or need a staff
   role nobody has a shift of (quest_audit's loaders: plan staff and the people's duties);
3. targets: lift doors (`to`/`floors`) naming no thing, teleports and quest steps naming no place, dwelling doors
   W#-D### and plot ids P-* referenced by the content that the plan lacks;
4. staff: the plan's staff roles of a place nobody in the people's life ever has a duty of there (the place then shows
   its counters shut forever, docs/city_interiors.md "Staff");
5. named: the map's places the hero has to find (known: false) and the plan's named public plots that no string other
   than their own name and dev teleports ever mentions (no quest, notice, paper, rumour, line or trail name);
6. south: every place of tools/south.py can be found on foot: a 2 m grid of world_map.height round it, flooded from the
   designed trails, the routed tracks (tools/terrain.py), the stair's foot, the boardwalk and the beach over steps no
   steeper than the hero walks (44 degrees), comes within the place's "found" radius; a place walkable but off the ways
   needs a board, notice or journal line that names it (a quest objective alone does not tell the way).

Prints findings per section and a summary; always exits 0 (a report, not a gate).
"""
import collections
import glob
import json
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, ".."))
import interiors as I  # noqa: E402
import quest_audit as Q  # noqa: E402

VERBOSE = "-v" in sys.argv
CITY = os.path.join(I.CONTENT, "City")
LOC = os.path.join(I.CONTENT, "Localization")
WALK_DEG = 44.0          # UCharacterMovementComponent's default walkable floor angle (44.765)
NEAR_TRAIL = 40.0        # a south place further than this from every trail, track end and beach point is off the ways
# places entered without an ALyudDoor: by code, from another level, or standing outdoors
DOORLESS_KINDS = {"yard", "street", "soda", "stall", "vendor"}
# building types with no walls to pass (docs/city_buildings.md): a shelter, umbrellas, a canopy, a tower up a ladder
OPEN_TYPES = {"bus_stop_kiosk": "a bus shelter with a kiosk window", "shell_market": "hypar umbrellas on columns",
              "wave_canopy": "a canopy on columns", "lifeguard_tower": "a ladder and lift links up the tower"}
DOORLESS_OK = {
    "P-HOME": "the hero's room behind the club hall's wall (its own door in the club level, docs/hero_room.md)",
    "S-SAIL-SCHOOL": "the yacht school's boathouse, its doors placed by tools/sailing (sailing_boathouse.json)",
}
# words too common in names to tell a place by
GENERIC = {"станция", "старый", "старая", "старое", "дом", "дома", "улица", "площадь", "место", "людмиловск", "через",
           "набережной", "набережная", "над", "под", "у", "на", "к", "в"}

SECTIONS = collections.OrderedDict((k, []) for k in ("doors", "hours", "targets", "staff", "named", "south"))


def note(section, msg):
    SECTIONS[section].append(msg)


def load(p):
    with open(p, encoding="utf-8") as f:
        return json.load(f)


# ------------------------------------------------------------------ 1, 2: doors and hours

def link_targets(t):
    """The things a door thing's storey or launch link takes the hero to (its "floors", else a "to" with a slash)."""
    out = [f.get("to") for f in t.get("floors") or [] if isinstance(f, dict) and f.get("to")]
    to = str((t.get("props") or {}).get("to", ""))
    if not out and "/" in to:
        out.append(to)
    return out


def check_doors_hours(data, plan):
    things, acts = data["things"], data["acts"]
    I.load_content()
    places = {p["id"]: p for p in I.places(plan)}
    staff_of = {pid: {r[0] for r in p["staff"]} for pid, p in places.items()}
    on_shift = Q.shift_roles()
    by_plot = collections.defaultdict(list)
    linked = collections.defaultdict(set)  # plot -> the other plots whose links land in it (the ship's launch)
    for t in things:
        by_plot[t["plot"]].append(t)
        for to in link_targets(t):
            if to.split("/")[0] != t["plot"]:
                linked[to.split("/")[0]].add(t["plot"])
    for pid, ts in sorted(by_plot.items()):
        pl = places.get(pid)
        if pl is None:
            note("doors", "%s: %d things on a place that is in no plan, extra place or content place" % (pid, len(ts)))
            continue
        exp = pl.get("export") or {}
        street = [e for e in exp.get("entrances", []) if e.get("kind") in ("street", None)]
        if pl.get("unit") or pl.get("street") or pl["kind"] in DOORLESS_KINDS or pid in DOORLESS_OK or \
                pl["building"].split("__")[0] in OPEN_TYPES:
            pass
        elif not street and linked.get(pid):
            if VERBOSE:
                print("  doors %s: no street door, reached by a link from %s" % (pid, ", ".join(sorted(linked[pid]))))
        elif not street:
            note("doors", "%s (%s, %s): %d things, no street entrance in its export: import_city places no door" %
                 (pid, pl["kind"], pl["building"], len(ts)))
        # hours: the week of the things that keep hours, with their staff
        open_week, staffed_any, need = set(), False, collections.Counter()
        hourly = [t for t in ts if not acts[t["act"]].get("any_hour")]
        for t in hourly:
            a = acts[t["act"]]
            ns = a["needs_staff"]
            # a role the plan lists but no person ever works there: the thing is shut for good
            ok_staff = ns in ("", "*") or (ns in staff_of.get(pid, ()) and
                                           ns in on_shift.get(pid, set()) | on_shift.get(pid[2:].lower(), set()))
            if ns not in ("", "*"):
                need[ns] += 1
            w = Q.week(t, a)
            if not w and VERBOSE:
                note("hours", "%s: open no hour of the week (hours %s, days %s)" % (t["id"], t["hours"], t["days"]))
            if ok_staff:
                staffed_any = True
                open_week |= w
        if hourly and not open_week:
            why = "nobody on shift for %s" % ", ".join(sorted(need)) if need and not staffed_any else "hours/days never match"
            note("hours", "%s: none of its %d things with hours is ever open (%s)" % (pid, len(hourly), why))
        shifts = on_shift.get(pid, set()) | on_shift.get(pid[2:].lower(), set())
        idle = collections.Counter(acts[t["act"]]["needs_staff"] for t in hourly
                                   if acts[t["act"]]["needs_staff"] not in ("", "*") and acts[t["act"]]["needs_staff"] not in shifts)
        for role, n in sorted(idle.items()):
            where = "in the plan's staff" if role in staff_of.get(pid, ()) else "not even in the plan's staff"
            note("hours", "%s: %d things wait for a %s (%s) nobody ever has a shift of there" % (pid, n, role, where))
        bad_things = [t["id"] for t in hourly if not Q.week(t, acts[t["act"]])]
        if bad_things:
            note("hours", "%s: %d things open no hour of the week: %s" % (pid, len(bad_things), ", ".join(bad_things[:6])))
    # doors with a lock in the data
    sb = os.path.join(CITY, "sailing_boathouse.json")
    if os.path.exists(sb):
        for d in load(sb).get("doors", []):
            if d.get("locked") and d.get("outside"):
                note("doors", "the yacht school's door %s is locked in sailing_boathouse.json and nothing unlocks it" % d["name"])
    return places, staff_of, on_shift, by_plot


# ------------------------------------------------------------------ 3: targets

def check_targets(data, plan, places):
    things = data["things"]
    ids = {t["id"] for t in things}
    for t in things:
        if t["kind"] != "door":
            continue
        for to in link_targets(t):
            if to and "/" in to and to not in ids:
                note("targets", "%s: its lift names %s, which is no thing" % (t["id"], to))
    map_ids = {p["id"] for p in load(I.MAP)["places"]}
    plot_ids = set(places) | {p["id"] for p in plan["plots"]}
    # the people's own places (the weekend fair's lane P-WFAIR: a place of the town's life, no plot of the plan)
    plot_ids |= {p["id"] for p in load(os.path.join(I.CONTENT, "PeopleData", "town_places.json")).get("places", [])}
    dw = {d["id"] for d in plan["wall_dwellings"]}
    # teleports and quest objectives naming a plot or a thing
    for p in glob.glob(os.path.join(I.CONTENT, "Dev", "teleports", "*.json")):
        for tp in load(p).get("teleports", []):
            for k in ("plot", "place", "thing"):
                v = tp.get(k)
                if v and v.split("/")[0] not in plot_ids and v not in ids and v not in map_ids:
                    note("targets", "teleport %s (%s): %s %s does not exist" % (tp.get("id"), os.path.basename(p), k, v))
    # every W#-D### and P-* the generated content mentions
    for base, _, names in os.walk(I.CONTENT):
        for n in names:
            if not n.endswith(".json"):
                continue
            path = os.path.join(base, n)
            with open(path, encoding="utf-8", errors="replace") as f:
                s = f.read()
            for m in set(re.findall(r"\bW[0-9]-D[0-9]{3}\b", s)):
                if m not in dw:
                    note("targets", "%s names the dwelling door %s, which the plan lacks" % (os.path.relpath(path, I.CONTENT), m))
            for m in set(re.findall(r'"(P-[A-Z0-9]+)(?:/[^"]*)?"', s)):
                if m not in plot_ids:
                    note("targets", "%s names the plot %s, which the plan lacks" % (os.path.relpath(path, I.CONTENT), m))
    for q in load(I.QUESTS)["quests"]:
        for st in q.get("stages", []):
            for o in st.get("objectives", st.get("steps", [])):
                ev, tg = o.get("event"), o.get("target")
                if ev == "visit" and tg and tg not in plot_ids:
                    note("targets", "quest %s: visit %s, no such place" % (q["id"], tg))
                if ev == "reach" and tg and tg not in map_ids:
                    note("targets", "quest %s: reach %s, not on the map" % (q["id"], tg))


# ------------------------------------------------------------------ 4: staff

def check_staff(places, by_plot, on_shift, acts):
    for pid, pl in sorted(places.items()):
        if not pl["staff"]:
            continue
        roles = {r[0] for r in pl["staff"]}
        # a place run by its own code keys its duties by a short name (the restaurant: "restaurant", docs/restaurant.md)
        shifts = on_shift.get(pid, set()) | on_shift.get(pid[2:].lower(), set())
        missing = sorted(r for r in roles if r not in shifts)
        if not missing:
            continue
        uses = collections.Counter(acts[t["act"]]["needs_staff"] for t in by_plot.get(pid, []))
        hit = ["%s (%d things)" % (r, uses[r]) if uses[r] else r for r in missing]
        sev = "things wait for them" if any(uses[r] for r in missing) else "no thing needs them"
        note("staff", "%s %s: plan staff never on shift: %s; %s" % (pid, pl.get("name_en", ""), ", ".join(hit), sev))


# ------------------------------------------------------------------ 5: named

def all_strings():
    out = {}
    for p in glob.glob(os.path.join(LOC, "**", "strings_ru.json"), recursive=True):
        for k, v in load(p).items():
            if isinstance(v, str):
                out[k] = v
    return out


def stems(name):
    """Regex pieces that tell a place by: the quoted name if there is one («Янтарь»), else every uncommon word of 4+
    letters; each cut by its ending (2 letters) and allowed 0..3 letters of case ending; a hyphenated word keeps both
    halves, each declined (Дом-коммуна: «домом-коммуной», «дома-коммуны»)."""
    name = name.replace("ё", "е")
    q = re.findall(r"«([^»]+)»", name)
    if q:
        name = q[0]
    out = []
    for w in re.findall(r"[А-Яа-яA-Za-z]+(?:-[А-Яа-яA-Za-z]+)*", name):
        w = w.lower()
        if "-" in w:
            out.append(r"[а-яa-z]{0,3}-".join(re.escape(h[:max(3, len(h) - 2)]) for h in w.split("-")) + r"[а-яa-z]{0,3}")
        elif len(w) >= 4 and w not in GENERIC:
            out.append(re.escape(w[:max(4, len(w) - 2)]) + r"[а-яa-z]{0,3}")
    return out


def mentions(name, own_keys, strings):
    st = stems(name)
    if not st:
        return ["(no distinctive word)"]
    hits = []
    pat = [re.compile(r"(?<![а-яa-z])" + s + r"(?![а-яa-z])", re.I) for s in st]
    for k, v in strings.items():
        if k in own_keys or k.startswith("dev."):
            continue
        low = v.lower().replace("ё", "е")
        if all(p.search(low) for p in pat):
            hits.append(k)
    return hits


def key_owners(data):
    """{string key: the plots whose things show it} through the things' acts (and their closed acts), the topics and
    texts those name."""
    acts, topics, texts = data["acts"], data["topics"], data["texts"]
    key_re = re.compile(r'"(city\.[^"]+)"')
    blob_of = {}

    def blob(aid):
        if aid not in blob_of:
            b = json.dumps(acts.get(aid, {}), ensure_ascii=False)
            extra = [json.dumps(topics[w], ensure_ascii=False) for w in re.findall(r'"([\w.]+)"', b) if w in topics]
            extra += [json.dumps(texts[w], ensure_ascii=False) for w in re.findall(r'"([\w.:]+)"', b) if w in texts]
            blob_of[aid] = set(key_re.findall(b + "".join(extra)))
        return blob_of[aid]
    out = collections.defaultdict(set)
    for t in data["things"]:
        keys = set(key_re.findall(json.dumps(t, ensure_ascii=False))) | blob(t["act"])
        if t.get("closed"):
            keys |= blob(t["closed"])
        for k in keys:
            out[k].add(t["plot"])
    return out


def check_named(plan, data, strings):
    quests = load(I.QUESTS)["quests"]
    targets = set()
    for q in quests:
        for st in q.get("stages", []):
            for o in st.get("objectives", st.get("steps", [])):
                for k in ("target", "place"):
                    if o.get(k):
                        targets.add(o[k])
    for p in load(I.MAP)["places"]:
        if p.get("known") or not p.get("r"):
            continue
        key = "place.%s.name" % p["id"]
        name = strings.get(key)
        if not name:
            note("named", "map place %s has no name string (%s): the map shows no label" % (p["id"], key))
            continue
        if p["id"] in targets:
            continue
        hits = mentions(name, {key}, strings)
        if not hits:
            note("named", "map place %s «%s»: no quest step, notice, paper, line or trail name mentions it" % (p["id"], name))
        elif VERBOSE:
            print("  named %s: %s" % (p["id"], ", ".join(hits[:4])))
    # the plan's named plots; a line heard only inside the plot itself tells nobody where it is
    plot_things = collections.Counter(t["plot"] for t in data["things"])
    owner = key_owners(data)
    for p in plan["plots"]:
        if not p.get("name_ru") or p["id"] in targets:
            continue
        if not plot_things.get(p["id"]):
            continue
        own = {k for k, v in strings.items() if v == p["name_ru"]} | {k for k, o in owner.items() if o == {p["id"]}}
        hits = mentions(p["name_ru"], own, strings)
        if not hits:
            note("named", "plot %s «%s» (%d things): nothing names it but itself" % (p["id"], p["name_ru"], plot_things[p["id"]]))
        elif VERBOSE:
            print("  named %s: %s" % (p["id"], ", ".join(hits[:4])))


# ------------------------------------------------------------------ 6: south

def told_the_way(p, strings):
    """The strings that name an off-the-ways south place where a reader learns the way (a board's page, a notice, a
    journal entry): any but its own name, dev keys and a bare quest objective (which says where, not how)."""
    key = p["name"]
    name = strings.get(key)
    if not name:
        return []
    return [k for k in mentions(name, {key}, strings) if not k.endswith(".obj") and k != "(no distinctive word)"]


def check_south():
    try:
        import world_map as W
        import south as S
    except Exception as e:  # noqa: BLE001
        note("south", "tools/south.py could not be loaded (%s): skipped" % e)
        return
    nodes = []
    for pts in S.trails().values():
        nodes += [(x, y, "trail") for x, y in pts]
    nodes += [(x, y, "track:" + k) for k, (x, y) in S.ANCHORS.items()]
    try:
        import terrain as T   # the routed dirt tracks too (about 15 s: A* over the macro height)
        for pts in T.tracks():
            nodes += [(x, y, "track") for x, y in pts[::4]]
    except Exception as e:  # noqa: BLE001
        note("south", "tools/terrain.py tracks() failed (%s): routed tracks not counted" % e)
    (tx, ty), (fx, fy) = S.stair_line()
    nodes.append((fx, fy, "stair foot"))
    nodes += [(x, y, "boardwalk") for x, y in S.BOARDWALK]
    # the beach between the stair's foot and the brook's mouth: walked on the sand
    for y in range(int(ty) - 60, 300, 4):
        if W.is_beach(W.shore_x(y) - W.BEACH_W * 0.5, y):
            nodes.append((W.shore_x(y) - W.BEACH_W * 0.5, y, "beach"))

    def flood(p, r):
        """A 2 m grid round the place, flooded from the ways over steps no steeper than WALK_DEG: the nearest a walker
        gets to the place's middle (found within r), and how many metres of ways seeded it."""
        half, st = NEAR_TRAIL + r, 2.0
        n = int(2 * half / st) + 1
        x0, y0 = p["x"] - half, p["y"] - half
        h = [[W.height(x0 + i * st, y0 + j * st) for i in range(n)] for j in range(n)]
        seen = [[False] * n for _ in range(n)]
        queue = collections.deque()
        for nx, ny, _k in nodes:
            i, j = int(round((nx - x0) / st)), int(round((ny - y0) / st))
            if 0 <= i < n and 0 <= j < n and not seen[j][i]:
                seen[j][i] = True
                queue.append((i, j))
        if not queue:
            return None
        limit = math.tan(math.radians(WALK_DEG))
        best = 1e9
        while queue:
            i, j = queue.popleft()
            best = min(best, math.hypot(x0 + i * st - p["x"], y0 + j * st - p["y"]))
            for di, dj in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
                a, b = i + di, j + dj
                if 0 <= a < n and 0 <= b < n and not seen[b][a]:
                    if abs(h[b][a] - h[j][i]) <= limit * st * math.hypot(di, dj):
                        seen[b][a] = True
                        queue.append((a, b))
        return best

    strings = all_strings()
    for p in S.places():
        d = min(math.hypot(nx - p["x"], ny - p["y"]) for nx, ny, _k in nodes)
        best = flood(p, p["r"])
        if best is not None and best <= p["r"] and d > 30.0:
            told = told_the_way(p, strings)
            if not told:
                note("south", "%s: walkable, but %.0f m from every trail and track, and no board, sign or journal line "
                     "names it: found only by leaving the ways" % (p["id"], d))
            elif VERBOSE:
                print("  south %s: %.0f m off the ways, the way told by %s" % (p["id"], d, ", ".join(told[:4])))
        if best is None:
            note("south", "%s: %.0f m from the nearest trail, track or beach: off the ways" % (p["id"], d))
        elif best > p["r"]:
            note("south", "%s: a walker from the ways gets no nearer than %.0f m (found within %.0f m): the ground round it "
                 "is steeper than %.0f degrees" % (p["id"], best, p["r"], WALK_DEG))
        elif VERBOSE:
            print("  south %s: %.0f m off the ways, walked to %.0f m of its middle (found within %.0f)" % (p["id"], d, best, p["r"]))


def main():
    data = load(os.path.join(CITY, "interiors.json"))
    plan = load(I.PLAN)
    places, _staff_of, on_shift, by_plot = check_doors_hours(data, plan)
    check_targets(data, plan, places)
    check_staff(places, by_plot, on_shift, data["acts"])
    check_named(plan, data, all_strings())
    check_south()
    total = 0
    for sec, msgs in SECTIONS.items():
        print("== %s: %d" % (sec, len(msgs)))
        for m in msgs:
            print("  " + m)
        total += len(msgs)
    print("place_reach_audit: %s; %d findings" % (", ".join("%s %d" % (k, len(v)) for k, v in SECTIONS.items()), total))
    return 0


if __name__ == "__main__":
    sys.exit(main())
