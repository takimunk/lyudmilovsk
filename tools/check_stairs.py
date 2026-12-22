#!/usr/bin/env python3
"""Can the hero walk every public stair? An offline check, no engine (docs/testing.md; tools/run_all_suites.sh row
check_stairs).

  python3 tools/check_stairs.py [--terrain DIR] [-v]

The hero's limits come from CharacterStandard.h (tools/character_standard.py): the tallest riser he steps up
(PlayerMaxStepHeight) and the steepest floor he walks (PlayerWalkableFloorDeg). The ground is the built landscape
(terrain.ground_z on Saved/World/terrain_out.bin, or --terrain DIR with a terrain_out.bin) or, without one, the
landscape made from the macro shape alone (terrain.macro_z: the built ground wherever keep_flat holds it).

  club stair     the old stair from the town's south end up to the club (Content/City/public_spaces.json, kind
                 club_stair, laid by tools/public_spaces.py): every tread and landing over the ground under all of it,
                 no riser over the hero's step from the ground at its foot to its top, its corridor held by keep_flat
  cliff stair    the timber stair down the sea cliff (blender/export/south/manifest_walk.json, placed by tools/south.py):
                 flights' ramps walkable, risers under the step, the ground under every tread and landing
  stage          the square's stage (CityKit.cpp Stage, the promenade's bandstand): its front steps collide as drawn
                 and climb by risers under the step from the paving to the boards
  city stairs    city_plan.json's sea steps, wall stairs and grand stairs: mean pitch within the walkable angle
  teleports      Dev.Tp cliff_stair lands on the stair's walk at its head; city.p_pier outside the tower, on the pier

Exit 1 on a problem.
"""
import argparse
import json
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import character_standard as CS  # noqa: E402
import terrain as T  # noqa: E402
import world_map as W  # noqa: E402

ROOT = os.path.normpath(os.path.join(HERE, ".."))
CONTENT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content")
CITYKIT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source", "Lyudmilovsk", "Private", "City", "CityKit.cpp")
WALK_MANIFEST = os.path.join(ROOT, "blender", "export", "south", "manifest_walk.json")

STEP = CS.STD.get("PlayerMaxStepHeight", 45.0) / 100.0          # m (the engine's defaults if the header has none)
WALKABLE = CS.STD.get("PlayerWalkableFloorDeg", 44.765)          # degrees
TOUCH = 0.01                                           # ground this close under a tread's top counts as touching it

problems = []
notes = []


def bad(msg):
    problems.append(msg)


def load_json(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


# --- the ground ------------------------------------------------------------------------------------------------------
def pick_ground(terrain_dir):
    path = os.path.join(terrain_dir or T.default_dir(), "terrain_out.bin")
    if os.path.exists(path):
        T.load(os.path.dirname(path))
        notes.append("ground: the built landscape %s" % os.path.relpath(path, ROOT))
        return T.ground_z
    notes.append("ground: the landscape from the macro shape (no built terrain_out.bin here)")
    return T.macro_z


def under(ground, cx, cy, yaw_deg, length, width, n=5):
    """The highest ground under a rectangle (centre, yaw of its length, size) on an n x n lattice incl. the edges."""
    a = math.radians(yaw_deg)
    ux, uy = math.cos(a), math.sin(a)
    best = -1e9
    for i in range(n):
        p = (i / (n - 1) - 0.5) * length
        for j in range(n):
            q = (j / (n - 1) - 0.5) * width
            best = max(best, ground(cx + ux * p - uy * q, cy + uy * p + ux * q))
    return best


# --- the club stair --------------------------------------------------------------------------------------------------
def club_stair(ground):
    doc = load_json(os.path.join(CONTENT, "City", "public_spaces.json"))
    face = 7.9                                         # Unreal metres = map metres + the portal face's y (790 cm)
    plan = load_json(os.path.join(CONTENT, "City", "city_plan.json"))
    face = float(plan.get("portal_face_y", 790.0)) / 100.0
    boxes = [b for b in doc["boxes"] if b["kind"] == "club_stair"]
    if not boxes:
        bad("club stair: no club_stair boxes in public_spaces.json")
        return
    buried, unkept, tops = [], 0, []
    for i, b in enumerate(boxes):
        cx, cy, cz = b["c"]
        lx, ly, lz = b["size"]
        top = cz + lz / 2
        tops.append(top)
        g = under(ground, cx, cy - face, b["yaw"], lx - 0.02, ly)
        if g > top - TOUCH:
            buried.append((g - top, i, round(cx, 1), round(cy - face, 1), round(top, 2)))
        if T.protect(cx, cy - face) < 1.0:
            unkept += 1
    if buried:
        buried.sort(reverse=True)
        bad("club stair: the ground rises over %d of its %d treads and landings (first at step %d, worst %.2f m over "
            "the tread at map %s, top %.2f): the hero walks on the slope and sticks"
            % (len(buried), len(boxes), min(b[1] for b in buried) + 1, buried[0][0], buried[0][2:4], buried[0][4]))
    if unkept:
        bad("club stair: %d of its treads stand where keep_flat does not hold the ground (world_map.CLUB_STAIR): "
            "each terrain build moves the ground under them" % unkept)
    risers = [tops[i + 1] - tops[i] for i in range(len(tops) - 1)]
    worst = max(range(len(risers)), key=lambda i: abs(risers[i]))
    if abs(risers[worst]) > STEP:
        bad("club stair: a %.2f m riser between steps %d and %d (the hero steps %.2f m)" % (risers[worst], worst + 1, worst + 2, STEP))
    b0 = boxes[0]
    foot = ground(b0["c"][0], b0["c"][1] - face)
    if tops[0] - foot > STEP:
        bad("club stair: its first step is %.2f m over the ground at its foot" % (tops[0] - foot))
    lk = next((l for l in plan.get("links", []) if l["id"] == "L-CLUB-STAIR"), None)
    if lk and abs(tops[-1] - lk["top"][2]) > STEP:
        bad("club stair: its last step is %.2f m off the alley at its top" % (tops[-1] - lk["top"][2]))
    gap = min(t - under(ground, b["c"][0], b["c"][1] - face, b["yaw"], b["size"][0] - 0.02, b["size"][1])
              for t, b in zip(tops, boxes))
    notes.append("club stair: %d treads and landings, risers up to %.2f m, the closest the ground comes under a tread's "
                 "top %.2f m" % (len(boxes), max(risers), gap))


# --- the cliff stair on the Aton coast -------------------------------------------------------------------------------
def cliff_row():
    rows = load_json(WALK_MANIFEST)
    return next((r for r in rows["meshes"] if r.get("kind") == "cliff_stair"), None)


def cliff_frame():
    """map (x, y, z) of the stair's mesh origin: south.json's thing (yaw 0, its front -Y to the sea, +X)."""
    sj = load_json(os.path.join(CONTENT, "South", "south.json"))
    t = next(t for t in sj["things"] if t["kind"] == "cliff_stair")
    if abs(float(t.get("yaw", 0.0))) > 1e-6:
        bad("cliff stair: placed with yaw %s, this check knows yaw 0" % t.get("yaw"))
    return t["x"], t["y"], t.get("z", W.height(t["x"], t["y"]))


def to_map(frame, bx, by, bz):
    ox, oy, oz = frame
    return ox - by, oy - bx, oz + bz


def cliff_stair(ground):
    row = cliff_row()
    if not row:
        bad("cliff stair: no cliff_stair row in manifest_walk.json")
        return
    frame = cliff_frame()
    if row["riser"] > STEP:
        bad("cliff stair: %.2f m risers" % row["riser"])
    if row["flight_slope_deg"] > WALKABLE:
        bad("cliff stair: its flights' ramps are %.1f degrees (walkable %.1f)" % (row["flight_slope_deg"], WALKABLE))
    for cb in row["collision_boxes"]:
        if re.fullmatch(r"flight_\d+", cb["name"]) and abs(cb.get("rot_y_deg", 0.0)) > WALKABLE:
            bad("cliff stair: %s's ramp is %.1f degrees" % (cb["name"], cb["rot_y_deg"]))
    n, r, tr = row["risers_per_flight"], row["riser"], row["tread"]
    xe = (n - 1) * tr / 2
    hw = row["clear_width"] / 2
    worst, where, buried = -1e9, None, 0
    zs, fy = row["landing_z"], row["flight_y"]
    for i in range(1, row["flights"] + 1):
        dr = 1 if i % 2 else -1
        for k in range(n - 1):                         # the treads: k + 1 risers down from the flight's top landing
            bx = -dr * xe + dr * (k + 0.5) * tr
            top = zs[i - 1] - (k + 1) * r
            for q in (-1.0, -0.5, 0.0, 0.5, 1.0):
                for p in (-0.4, 0.0, 0.4):
                    x, y, z = to_map(frame, bx + dr * p * tr, fy[i - 1] + q * hw, top)
                    g = ground(x, y) - z
                    if i == row["flights"] and k >= n - 4:
                        continue                       # the last steps are sunk in the sand on purpose
                    if g > -TOUCH:
                        buried += 1
                    if g > worst:
                        worst, where = g, (i, k + 1, round(x, 1), round(y, 1))
    if buried:
        bad("cliff stair: the ground rises over its treads (worst %.2f m at flight %d, tread %d, map %s)" % (worst, *where))
    notes.append("cliff stair: %d flights of %d risers %.3f m, %.1f deg; the closest the ground comes under a tread %.2f m"
                 % (row["flights"], n, r, row["flight_slope_deg"], -worst))
    return row, frame


# --- the square's stage (the bandstand) ------------------------------------------------------------------------------
_NUM = re.compile(r"(\d+(?:\.\d*)?)f\b")


def _py(expr):
    return _NUM.sub(r"\1", expr).replace("FVector", "").strip()


def stage_boxes():
    """Runs CityKit.cpp's Stage(): its granite step blocks and its colliders, [(centre, half)] in metres, +X its front.
    Understands what the function is written with: const float locals, for loops over I, M.Box / M.Collide."""
    text = open(CITYKIT, encoding="utf-8").read()
    m = re.search(r"void Stage\(FMesh& M\)\s*\{", text)
    if not m:
        raise ValueError("no Stage(FMesh& M) in CityKit.cpp")
    i, depth = m.end(), 1
    while depth:
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
    body = text[m.end():i - 1]
    lines = [l.split("//")[0].strip() for l in body.splitlines()]
    steps, colliders = [], []
    loops = []                                         # (var, values, start line, brace depth)

    def run(lo, hi, env):
        k = lo
        while k < hi:
            l = lines[k]
            fm = re.match(r"for \(int32 (\w+) = (\d+); \1 < (\w+); \1\+\+\)\s*(\{?)$", l)
            if fm:
                var, a, b, brace = fm.groups()
                nb = int(b) if b.isdigit() else env.get(b)
                if not brace:
                    if k + 1 < hi and lines[k + 1] == "{":
                        k += 1
                    else:                              # a one-line loop (the shell's quads): not ours
                        k += 1
                        continue
                d, e = 1, k + 1
                while d and e < hi:
                    d += lines[e].count("{") - lines[e].count("}")
                    e += 1
                for v in range(int(a), int(nb) if nb is not None else int(a)):   # an unknown bound: not a step loop
                    run(k + 1, e - 1, dict(env, **{var: v}))
                k = e
                continue
            am = re.match(r"const (?:float|int32) (\w+) = (.+);$", l)
            if am and not re.search(r"[\[\]&]|FVector|FSkin|Paint|Concrete|Granite|FMath", am.group(2)):
                try:
                    env[am.group(1)] = eval(_py(am.group(2)), {}, dict(env))
                except (NameError, SyntaxError, TypeError, ZeroDivisionError):
                    pass
            bm = re.match(r"M\.(Box|Collide)\(FVector\(([^()]*)\), FVector\(([^()]*)\)(.*)\);$", l)
            if bm:
                kind, c, h, rest = bm.groups()
                cv = tuple(eval("(%s)" % _py(c), {}, dict(env)))
                hv = tuple(eval("(%s)" % _py(h), {}, dict(env)))
                if kind == "Collide":
                    colliders.append((cv, hv))
                elif "Granite" in rest:
                    steps.append((cv, hv))
            k += 1

    run(0, len(lines), {})
    return steps, colliders


def stage():
    try:
        steps, colliders = stage_boxes()
    except (ValueError, SyntaxError, NameError) as e:
        bad("stage: cannot read CityKit.cpp's Stage(): %s" % e)
        return
    if not steps:
        bad("stage: no step blocks found in CityKit.cpp's Stage()")
        return

    def top_at(boxes, x, y):
        return max([c[2] + h[2] for c, h in boxes if abs(x - c[0]) <= h[0] + 1e-6 and abs(y - c[1]) <= h[1] + 1e-6] + [0.0])

    for (c, h) in steps:
        t = c[2] + h[2]
        if abs(top_at(colliders, c[0], c[1]) - t) > 0.03:
            bad("stage: the step at x %.2f (top %.2f m) is drawn but does not collide there (collision top %.2f): "
                "the hero meets the platform's %.2f m wall" % (c[0], t, top_at(colliders, c[0], c[1]), top_at(colliders, 0.0, 0.0)))
            break
    # walk in from the paving in front, along the stage's axis, onto the boards
    x0 = max(c[0] + h[0] for c, h in steps) + 1.0
    deck = top_at(colliders, 0.0, 0.0)
    prev, worst = 0.0, 0.0
    x = x0
    while x > 0.0:
        z = top_at(colliders, x, 0.0)
        worst = max(worst, z - prev)
        prev = z
        x -= 0.02
    if worst > STEP:
        bad("stage: walking in onto the boards (%.2f m) the hero meets a %.2f m rise (he steps %.2f m)" % (deck, worst, STEP))
    notes.append("stage: %d steps, deck %.2f m, tallest rise on the way up %.2f m" % (len(steps), deck, worst))


# --- the town's stairs (city_plan.json) ------------------------------------------------------------------------------
def city_stairs():
    plan = load_json(os.path.join(CONTENT, "City", "city_plan.json"))
    worst = (0.0, "")
    for s in plan.get("stairs", []):
        (x0, y0, z0), (x1, y1, z1) = s["bottom"], s["top"]
        run = math.hypot(x1 - x0, y1 - y0)
        deg = math.degrees(math.atan2(abs(z1 - z0), max(run, 1e-6)))
        worst = max(worst, (deg, s["id"]))
        if deg > WALKABLE:
            bad("city stair %s: %.1f degrees from bottom to top (walkable %.1f)" % (s["id"], deg, WALKABLE))
    notes.append("city stairs: %d, steepest %.1f deg (%s)" % (len(plan.get("stairs", [])), worst[0], worst[1]))


# --- the developer teleports to the stairs and the pier ---------------------------------------------------------------
def teleports(cliff):
    tps = {}
    for name in ("south.json", "interiors.json"):
        for t in load_json(os.path.join(CONTENT, "Dev", "teleports", name))["teleports"]:
            tps[t["id"]] = t
    if cliff:
        row, frame = cliff
        walk = [to_map(frame, *p) for p in row["walk_path"]]
        t = tps.get("cliff_stair")
        if not t:
            bad("teleport cliff_stair: missing")
        else:
            d = min(math.hypot(t["x"] - x, t["y"] - y) for x, y, _ in walk)
            near = min(walk, key=lambda p: math.hypot(t["x"] - p[0], t["y"] - p[1]))
            first = next(k for k in range(1, len(walk)) if walk[k][2] < walk[0][2] - 0.05) - 1   # the first flight's top
            head = walk[first]
            if d > 0.6 or math.hypot(t["x"] - head[0], t["y"] - head[1]) > 2.0:
                bad("teleport cliff_stair: lands %.1f m from the stair's walk and %.1f m from the head of its first flight "
                    "(map %.1f, %.1f): put it on the steps' axis at the head" % (d, math.hypot(t["x"] - head[0], t["y"] - head[1]),
                                                                              head[0], head[1]))
            elif "z" in t and abs(t["z"] / 100.0 - near[2]) > 0.3:
                bad("teleport cliff_stair: its z %.2f m is not the landing's %.2f" % (t["z"] / 100.0, near[2]))
            else:
                down = (walk[first + 1][0] - head[0], walk[first + 1][1] - head[1])
                yaw = math.degrees(math.atan2(down[1], down[0]))
                if abs((t.get("yaw", 0.0) - yaw + 180.0) % 360.0 - 180.0) > 30.0:
                    bad("teleport cliff_stair: looks %.0f deg, the flight goes down at %.0f" % (t.get("yaw", 0.0), yaw))
    # the pier: outside the lighthouse tower's door (on the pier head's deck), not inside it
    plan = load_json(os.path.join(CONTENT, "City", "city_plan.json"))
    pl = next((p for p in plan["plots"] if p["id"] == "P-PIER"), None)
    t = tps.get("city.p_pier")
    if pl and t:
        ex = load_json(os.path.join(ROOT, "blender", "export", "city", pl["building"] + ".json"))
        door = next((e for e in ex.get("entrances", []) if e.get("kind") == "street"), None)
        a = math.radians(pl["yaw"])
        dx, dy = t["x"] - pl["front"][0], t["y"] - pl["front"][1]
        ly = -dx * math.cos(a) - dy * math.sin(a)       # building frame: y into the plot (tools/city/interiors.py)
        if door and ly > door["pos"][1] - 0.5:
            bad("teleport city.p_pier: lands %.1f m inside the tower's door (building y %.1f, the door at %.1f): put it "
                "outside on the pier" % (ly - door["pos"][1], ly, door["pos"][1]))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--terrain", help="a directory with terrain_out.bin (default: Saved/World of the project)")
    ap.add_argument("-v", action="store_true")
    a = ap.parse_args()
    ground = pick_ground(a.terrain)
    club_stair(ground)
    cliff = cliff_stair(ground)
    stage()
    city_stairs()
    teleports(cliff)
    print("hero: steps %.2f m, walks %.1f deg" % (STEP, WALKABLE))
    for n in notes:
        print(n)
    for p in problems:
        print("PROBLEM", p)
    print("check_stairs: %d problems" % len(problems))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
