"""The North (Север): volcano country beyond the north hills, a long walk from the town. Pure Python, no bpy, unreal or
numpy; tools/world_map.py hooks it in (plateau, keep_flat, forests, grass) the way it does tools/city_plan.py, and
tools/terrain.py reads its masks (snow, scoria, lava, sulfur) for TerrainGen. docs/north.md.

The land (map metres, the docs/world_map.md frame: X west toward the sea, Y north, Z over the club's floor):

  Y 2200..2550  the tree line: the old forest of the north hills thins into stone birch park woodland and shrubs;
                the ranger's hut (сторожка) stands by the track at the reserve's gate
  Y 2550..3400  the meadows (луга): a broad rolling plateau of grass 35..45 m up, ending at the sea in a lava cliff;
                the campsite with its tents in a sheltered hollow of it
  Y ~3520       the Ridge (Гряда): a low east-west rise whose north slope keeps snowfields (снежники) all summer
  the gap       the Fumarole Valley cuts the Ridge: bare coloured clay, steam vents, mud pots, a hot spring
  Y ~3840       the Cone (Сопка): a young cinder cone 60 m high with a crater breached to the west, and the lava flow
                that left it for the sea
  Y 3950..      the foot of the big volcanoes: the land climbs out of the map; the volcanoes themselves are far
                backdrop meshes (far_volcanoes)

Everything a build needs comes out of build(): Content/North/north.json (places, fumaroles, tents, the hut, signs,
snowfields, far volcanoes) and Content/Dev/teleports/north.json (the dev panel's teleport points).
"""
import functools
import json
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import north_land as L  # noqa: E402
import north_river as R  # noqa: E402
import world_map as W  # noqa: E402  (world_map imports this module lazily)

HERE = os.path.dirname(os.path.abspath(__file__))
CONTENT = os.path.join(HERE, "..", "unreal", "Lyudmilovsk", "Content")
OUT = os.path.join(CONTENT, "North", "north.json")
OUT_TELEPORTS = os.path.join(CONTENT, "Dev", "teleports", "north.json")

Y0 = 2200.0                     # where volcano country's own ground (snow, cinder, lava) may begin
HILLS_Y = 1450.0                # the town's north edge: from here north the land is this module's
WOODS_Y = (1450.0, 2700.0)      # the woods between the town and the meadows are drawn by wood() (a cover mask)
BLEND = (2180.0, 2520.0)        # the north hills' own height gives way to the North's over this band
FOREST_END = 2330.0             # the old forest's tiles stop here; park woodland and shrubs beyond
MAX_Z = 215.0                   # the landscape holds +-256 m (LyudTerrain.cpp LandscapeZScale 100)

# --- places (map metres). The land is real (tools/north_land.py: Tolbachik's Northern Breakthrough cones at half
# size); these are spots chosen on it -----------------------------------------------------------------------------
GATE = (100.0, 2445.0)          # the barrier across the track, with the reserve's board: the brow over the river
HUT = (130.0, 2500.0)           # the ranger's hut (сторожка) on a level shelf of the brow, its door facing the track
CROSSING_X = -150.0             # where the trail crosses the river's plain (north_river.crossing)
POLAR = (-360.0, 1660.0)        # the cable car's Polar station on the ridge over the river: the trail starts there
HUT_YAW = 180.0                 # Unreal yaw of the hut's front (map -X, east: toward the track)
CAMP = (140.0, 3100.0)          # the campsite's fire ring: a level meadow under a low terrace, the cones behind it
CAMP_R = 24.0
OLD_CONE = (-385.0, 2720.0)     # the Old Cone (Старая сопка): the southernmost cone, grassed over, over the hut
OLD_CONE_TOP = (-370.0, 2780.0)
HIGH_CONE = (-490.0, 3125.0)    # the High Cone (Высокая сопка): the tallest, a closed crater 150 m across, snow in it
HIGH_RIM = (-455.0, 3212.0)     # where the path gains its rim
CONE = (-560.0, 3535.0)         # the Cone (Сопка): the live one. Its crater is a horseshoe open to the south-west;
CONE_RIM_R = 95.0               # steam comes out of its floor and all down the breach
CONE_BASE_R = 330.0
FUMAROLES_C = (-440.0, 3503.0)  # the Fumarole Valley: the trough that runs out of the Cone's breach to the meadow
FUMAROLES_R = (125.0, 34.0)     # its half sizes east-west, north-south
SPRING = (-296.0, 3502.0)       # the hot spring's pool at the valley's mouth
SPRING_R = 2.6                  # the pool's radius
SPRING_DEPTH = 1.05             # its bed under the ground round it (the water stands 0.15 m under the rim)
SMALL_CONE = (-650.0, 3900.0)   # the Small Cone (Малая сопка), the northernmost
LAVA_VENT = (-405.0, 3600.0)    # where the lava left the Cone's flank
LAVA_HEAD_X = -400.0            # the lava field: from here west to the sea,
LAVA_Y = (3440.0, 3830.0)       # between these
SNOW_MIN_Z = 62.0               # no summer snow below this
SNOW_SHARE = 0.11               # the share of the land above it that keeps snow
SNOW_HOLLOW = 1.2               # metres a snowfield's bed is dug in (the snow fills it)


_smooth = W._smooth


_ramp = W._ramp


def _seg_dist(x, y, pts):
    """(distance to the polyline, 0..1 along it)."""
    best, at, run, total = 1e9, 0.0, 0.0, 0.0
    lens = [math.hypot(q[0] - p[0], q[1] - p[1]) for p, q in zip(pts, pts[1:])]
    total = sum(lens) or 1.0
    for (p, q), ln in zip(zip(pts, pts[1:]), lens):
        dx, dy = q[0] - p[0], q[1] - p[1]
        t = min(1.0, max(0.0, ((x - p[0]) * dx + (y - p[1]) * dy) / (ln * ln or 1.0)))
        d = math.hypot(x - p[0] - dx * t, y - p[1] - dy * t)
        if d < best:
            best, at = d, (run + ln * t) / total
        run += ln
    return best, at


def _near(x, y, c, r, soft):
    return _ramp(math.hypot(x - c[0], y - c[1]), r, soft)


def lava(x, y):
    """0..1 on the lava field: blocky clinker. It is where the real one is: the levees and channels the flows of the
    Cone left on their way west to the sea are rough ground in the heights (north_land.rough), the ash plain smooth."""
    if not (LAVA_Y[0] - 60.0 < y < LAVA_Y[1] + 60.0 and x > LAVA_HEAD_X - 80.0):
        return 0.0
    k = _smooth((L.rough().at(x, y) - 1.8) / 1.2)
    if k <= 0.0:
        return 0.0
    k *= _smooth((y - LAVA_Y[0] + 60.0) / 90.0) * _smooth((LAVA_Y[1] + 60.0 - y) / 90.0) * _smooth((x - LAVA_HEAD_X + 80.0) / 120.0)
    k *= 1.0 - _smooth((L.relief().at(x, y) - 7.0) / 20.0)             # the cones are cinder, not lava
    return k * (1.0 - _near(x, y, SPRING, 45.0, 50.0)) * (1.0 - _near(x, y, FUMAROLES_C, 60.0, 80.0))


def snow(x, y):
    """0..1 on a summer snowfield (TerrainGen frays the edge and lays the firn): shaded hollows and north slopes of
    the cones, found on the real land (north_land.snow), never on hot ground."""
    if y < 2900.0:
        return 0.0
    k = L.snow(SNOW_MIN_Z, SNOW_SHARE).at(x, y)
    if k <= 0.0:
        return 0.0
    hot = max(_near(x, y, FUMAROLES_C, 150.0, 60.0), _near(x, y, CONE, 70.0, 40.0), lava(x, y))
    return _smooth(k * 1.6 - 0.25) * (1.0 - hot)


@functools.lru_cache(maxsize=1)
def snowfields():
    """The snowfields as patches for the game and the docs: {id, x, y, r (the radius of a circle of its area), area}.
    Largest first; ids are stable while the land and SNOW_* stay."""
    g = L.snow(SNOW_MIN_Z, SNOW_SHARE)
    nx, ny, st = g.nx, g.ny, g.step
    live = [False] * len(g.v)
    for j in range(ny):
        for i in range(nx):
            x, y = g.xy(i, j)
            live[j * nx + i] = g.v[j * nx + i] > 0.3 and snow(x, y) > 0.35
    out = []
    for k0 in range(len(live)):
        if not live[k0]:
            continue
        todo, cells = [k0], []
        live[k0] = False
        while todo:
            k = todo.pop()
            cells.append(k)
            for q in (k - 1, k + 1, k - nx, k + nx):
                if 0 <= q < len(live) and live[q]:
                    live[q] = False
                    todo.append(q)
        if len(cells) * st * st < 300.0:
            continue
        cx = sum(g.xy(k % nx, k // nx)[0] for k in cells) / len(cells)
        cy = sum(g.xy(k % nx, k // nx)[1] for k in cells) / len(cells)
        area = len(cells) * st * st
        out.append({"x": round(cx, 1), "y": round(cy, 1), "r": round(math.sqrt(area / math.pi), 1), "area": round(area)})
    out.sort(key=lambda f: -f["area"])
    for n, f in enumerate(out):
        f["id"] = "S%02d" % (n + 1)
    return out


def _raw(x, y):
    z = L.z(x, y)
    sn = L.snow(SNOW_MIN_Z, SNOW_SHARE).at(x, y) if y > 2900.0 else 0.0
    if sn > 0.0:
        z -= SNOW_HOLLOW * _smooth(sn * 1.6 - 0.25)
    return min(z, MAX_Z)


PADS = [(HUT, 10.0, 8.0), (CAMP, CAMP_R, 14.0), (SPRING, 6.5, 6.0)]     # level ground: centre, radius, fade


def hills(x, y):
    """The hills between the town and the river (world_map.plateau raises the valley to this from HILLS_Y): a broad
    rolling ridge, higher inland, a lower headland toward the sea."""
    z = 14.0 + 9.0 * L.fbm(x, y, 420.0, 3, 61) + 3.5 * L.fbm(x, y, 140.0, 2, 62)
    return z + 8.0 * _smooth((-x - 200.0) / 700.0) - 7.0 * _smooth((x - 50.0) / 250.0)


def _shape(x, y, natural):
    """The land without the pads: the hills, giving way to the real volcano land across BLEND, the river's valley cut
    into both."""
    z = natural
    if y > BLEND[0]:
        z = natural + (_raw(x, y) - natural) * _smooth((y - BLEND[0]) / (BLEND[1] - BLEND[0]))
    z = R.apply(x, y, z)
    return _ravines(x, y, z) if y > 2400.0 else z


# Ravines: stream gullies that notch the sea cliff and let one walk down to the beach: (Y at the beach, metres they
# reach inland, half width of the floor, how far the head lies north (+) or south of the mouth)
RAVINES = [(2655.0, 230.0, 5.0, 60.0), (3050.0, 300.0, 6.0, -40.0), (4010.0, 260.0, 5.0, 50.0)]
RAVINE_SIDE = 0.55


def ravine_line(k, t):
    """(x, y) on ravine k's floor line, t = 0 at the beach .. 1 at its head."""
    y0, ln, _, drift = RAVINES[k]
    x0 = W.shore_x(y0) - W.BEACH_W - 4.0
    return x0 - ln * t, y0 + drift * t * t + 14.0 * math.sin(4.2 * t + k) * t * (1.0 - t)


def _ravines(x, y, z):
    for k, (y0, ln, half, drift) in enumerate(RAVINES):
        if abs(y - y0 - drift * 0.5) > abs(drift) * 0.5 + 170.0:
            continue
        x0 = W.shore_x(y0) - W.BEACH_W - 4.0
        t = (x0 - x) / ln
        if t < -0.25 or t > 1.25:
            continue
        tc = min(1.0, max(0.0, t))
        _, cy = ravine_line(k, tc)
        # the floor climbs from the beach to the land at its head, steeper toward the head (a stream's long profile)
        floor = W.BEACH_TOP + 0.8 + (max(z, 8.0) - W.BEACH_TOP) * (0.35 * tc + 0.65 * tc * tc * tc)
        if t > 1.0:
            floor += (t - 1.0) * ln * 0.5
        cut = floor + RAVINE_SIDE * max(0.0, abs(y - cy) - half) * (1.0 + 0.3 * L.fbm(x, y, 40.0, 2, 91))
        if cut < z + 10.0:
            r = 3.0
            z = z - r * math.log1p(math.exp(-(cut - z) / r)) if cut - z > -40.0 else cut
    return z


@functools.lru_cache(maxsize=None)
def _pad_z(px, py):
    return _shape(px, py, W.plateau_south(px, py))


def plateau(x, y, natural):
    """world_map.plateau's hook: the land before the sea cuts it. natural = the map's own height there (the hills,
    hills()); the river cuts its valley, the North takes over across BLEND."""
    z = _shape(x, y, natural)
    for (px, py), r, soft in PADS:
        d = math.hypot(x - px, y - py)
        if d < r + soft:
            z += (_pad_z(px, py) - z) * _ramp(d, r, soft)
    d = math.hypot(x - SPRING[0], y - SPRING[1])
    if d < SPRING_R + 0.5:                               # the hot spring's basin: a ledge to sit on, deeper in the middle
        z -= SPRING_DEPTH * (0.62 * _ramp(d, SPRING_R - 0.9, 0.7) + 0.38 * _ramp(d, 0.5, 0.9))
    return z


def keep_flat(x, y):
    """0..1: where the exact macro height must stay (the hut's and the camp's ground, the spring's pool, the river's
    gravel plain with its channels and bars)."""
    k = R.protect(x, y)
    for (px, py), r, soft in PADS:
        k = max(k, _ramp(math.hypot(x - px, y - py), r * 0.7, soft))
    # the hot spring's pad stays exact out past its deck: its basin is a sink on a hillside, and where the pad was only
    # partly protected the generator's rain drops pooled into it and dug a moat 1..3 m deep round the pool; and out over
    # the bank the pad is cut into uphill (south): that bank's steep macro slope seeded TerrainGen's bluff, whose
    # gullies (up to 4 m, round every face within 25 m) ignore partial protection and gouged the pad's edge
    return max(k, _ramp(math.hypot(x - SPRING[0], y - SPRING[1]), 12.0, 9.0))


def shore_shift(y):
    """Metres the water line stands west of world_map.SHORE's smooth curve (world_map.shore_x adds it north of the
    town): the coast wanders in coves and points, gives way in a bay at the river's mouth between two headlands, and
    the Cone's lava stands out into the sea as a cape."""
    f = _smooth((y - 1500.0) / 150.0)
    if f <= 0.0:
        return 0.0
    d = 42.0 * L.fbm(y, 0.0, 330.0, 2, 81) + 15.0 * L.fbm(y, 7.0, 110.0, 2, 82)
    d += 40.0 * max(0.0, 1.0 - 2.6 * abs(L.fbm(y, 3.0, 210.0, 2, 83))) ** 2        # points: narrow, well out to sea
    d += -45.0 * math.exp(-((y - 1885.0) / 130.0) ** 2)
    d += 26.0 * math.exp(-((y - 1700.0) / 90.0) ** 2) + 32.0 * math.exp(-((y - 2240.0) / 110.0) ** 2)
    d += 60.0 * _smooth((y - LAVA_Y[0]) / 90.0) * _smooth((LAVA_Y[1] - y) / 90.0) * (0.75 + 0.25 * math.sin(y / 37.0))
    return f * d


def scoria(x, y):
    """0..1: loose volcanic cinder. Whatever stands high over the land around is a cone (north_land.relief); the young
    ones are bare, the Old Cone and the small eastern ones have grassed over, grass climbs the feet of the rest."""
    if y < 2700.0:
        return 0.0
    k = _smooth((L.relief().at(x, y) - 3.0) / 42.0)
    if k <= 0.0:
        return 0.0
    k *= 1.0 - _near(x, y, OLD_CONE, 330.0, 170.0)
    if x < -820.0:
        k *= 1.0 - 0.75 * _smooth((-820.0 - x) / 120.0)
    return k


@functools.lru_cache(maxsize=1)
def fumaroles():
    """The vents, mud pots and springs: dicts {id, kind, x, y, size}. kind: 'vent' (a hissing steam jet from a crusted
    hole), 'steam' (soft steaming ground), 'mudpot' (a pool of plopping grey mud), 'spring' (a hot pool).
    Deterministic; ids are stable (quests can name them)."""
    rnd = random.Random(1736)
    out = []

    def add(kind, x, y, size):
        out.append({"id": "F%02d" % (len(out) + 1), "kind": kind, "x": round(x, 1), "y": round(y, 1), "size": round(size, 2)})

    cx, cy = FUMAROLES_C
    rx, ry = FUMAROLES_R
    tries = 0
    kinds = ["vent"] * 8 + ["steam"] * 11 + ["mudpot"] * 5
    while kinds and tries < 6000:
        tries += 1
        u, v = rnd.uniform(-1, 1), rnd.uniform(-1, 1)
        if u * u + v * v > 1.0:
            continue
        x = cx + u * rx
        y = cy + v * ry + 14.0 * math.sin((x - cx) / 60.0)          # the trough winds a little
        if any(math.hypot(x - f["x"], y - f["y"]) < 12.0 for f in out):
            continue
        gx, gy = L.slope(x, y)
        kind = kinds[0]
        if kind == "mudpot" and math.hypot(gx, gy) > 0.16:           # mud pools only where the floor is nearly level
            continue
        kinds.pop(0)
        add(kind, x, y, {"vent": rnd.uniform(0.7, 1.6), "steam": rnd.uniform(0.8, 1.5), "mudpot": rnd.uniform(1.2, 3.2)}[kind])
    add("spring", SPRING[0], SPRING[1], 3.2)
    # the Cone's crater: vents on its floor and steaming ground under the back wall
    add("vent", CONE[0] + 8.0, CONE[1] - 4.0, 1.8)
    add("vent", CONE[0] - 14.0, CONE[1] + 12.0, 1.3)
    add("steam", CONE[0] - 30.0, CONE[1] - 12.0, 1.4)
    add("steam", CONE[0] + 2.0, CONE[1] + 30.0, 1.2)
    # one in the High Cone's crater, and one where the lava left the flank
    add("steam", HIGH_CONE[0] + 12.0, HIGH_CONE[1] + 8.0, 1.1)
    add("steam", LAVA_VENT[0] + 26.0, LAVA_VENT[1] - 6.0, 1.0)
    return out


def sulfur(x, y):
    """0..1: ground altered by the steam (pale clay, sulphur crusts): the Fumarole Valley's floor and a halo round
    every vent."""
    if not (3050.0 < y < 3750.0 and -700.0 < x < -220.0):
        return 0.0
    fx = (x - FUMAROLES_C[0]) / (FUMAROLES_R[0] * 1.2)
    fy = (y - FUMAROLES_C[1] - 14.0 * math.sin((x - FUMAROLES_C[0]) / 60.0)) / (FUMAROLES_R[1] * 1.3)
    k = 0.42 * _smooth(1.35 - (fx * fx + fy * fy))   # patchy on the valley floor (TerrainGen's noise), solid at the vents
    k = max(k, 0.42 * _near(x, y, CONE, 34.0, 26.0))  # and on the crater's floor
    for f in fumaroles():
        d = math.hypot(x - f["x"], y - f["y"])
        r = 4.0 + 3.5 * f["size"]
        if d < r + 9.0:
            k = max(k, _ramp(d, r, 9.0))
    return k


def tree_free(x, y):
    """True where nothing woody grows: the Cone, the lava, the steaming ground, snow, the camp's and the hut's pads."""
    if y < Y0:
        return any(math.hypot(x - px, y - py) < r + 4.0 for (px, py), r, _ in PADS)
    if scoria(x, y) > 0.3 or lava(x, y) > 0.8 or sulfur(x, y) > 0.2 or snow(x, y) > 0.0:
        return True
    return any(math.hypot(x - px, y - py) < r + 4.0 for (px, py), r, _ in PADS)


# --- vegetation ---------------------------------------------------------------------------------------------------

FOREST_MIX = {
    # Kamchatka's park woodland: stone birch with rowan, wide apart over tall grass
    "stonebirch": [("StoneBirch", 0.7, 15, 70), ("Rowan", 0.18, 8, 25), ("DwarfBirch", 0.12, 6, 18)],
    # the belt above it on the drier rises: Siberian dwarf pine (кедровый стланик) with dwarf birch and juniper
    "dwarfpine": [("SiberianDwarfPine", 0.6, 15, 60), ("DwarfBirch", 0.2, 6, 20), ("Juniper", 0.12, 10, 30),
                  ("Rowan", 0.08, 6, 14)],
    # the ridge between the town and the river: old forest of the town's upland's species and ages (world_map "old":
    # their baked trees are shared), pine-led on the dry rises and the sunny side, spruce-led on the shaded north falls
    # and in the hollows; little birch and rowan, so in late October the ridge stays dark green
    "ridge_pine": [("ScotsPine", 0.62, 20, 80), ("NorwaySpruce", 0.24, 15, 70), ("SilverBirch", 0.08, 12, 45),
                   ("Rowan", 0.06, 8, 25)],
    "ridge_spruce": [("NorwaySpruce", 0.62, 15, 70), ("ScotsPine", 0.2, 20, 80), ("SilverBirch", 0.1, 12, 45),
                     ("Rowan", 0.08, 8, 25)],
    # gullies, hollows and the Ridge's wet north slope: dwarf alder thickets (ольховник)
    "alder": [("DwarfAlder", 0.65, 8, 30), ("DwarfBirch", 0.2, 6, 20), ("Rowan", 0.15, 6, 14)],
    # the thin scatter over the upper meadows: a dwarf pine or birch here and there, a juniper
    "shrub": [("DwarfBirch", 0.4, 6, 20), ("SiberianDwarfPine", 0.3, 12, 45), ("Juniper", 0.2, 10, 30),
              ("DwarfAlder", 0.1, 8, 25)],
    # the river: shrub willow thickets with young chosenia on the islands and old bars; galleries of chosenia
    # (Sakhalin willow) with stone birch and alder on the terraces
    "riverbar": [("BarWillow", 0.75, 4, 15), ("SakhalinWillow", 0.15, 3, 8), ("DwarfAlder", 0.1, 6, 20)],
    "gallery": [("SakhalinWillow", 0.55, 10, 40), ("StoneBirch", 0.15, 15, 60), ("DwarfAlder", 0.15, 8, 30),
                ("BarWillow", 0.1, 5, 15), ("Rowan", 0.05, 6, 14)],
    # golden rhododendron carpets round the snowfields (knee-high, evergreen, pale yellow in June)
    "rhodo": [("GoldenRhododendron", 0.85, 8, 30), ("SiberianDwarfPine", 0.15, 10, 30)],
}
# the forests' draw distance by mix, cm (AProceduralForest.CullDistance; 500 m when not named): knee-high shrubs go
# sooner than trees (import_world sets it)
FOREST_DETAIL = {"riverbar": {"cull_distance": 35000.0}, "dwarfpine": {"cull_distance": 35000.0}, "alder": {"cull_distance": 35000.0},
                 "shrub": {"cull_distance": 30000.0}, "rhodo": {"cull_distance": 15000.0},
                 # woods of uneven age: each tree's size spreads +-21 % about its baked age's (AProceduralForest
                 # ScaleSpread; the default 0.16 elsewhere), so two baked ages read as many
                 "ridge_pine": {"scale_spread": 0.42}, "ridge_spruce": {"scale_spread": 0.42},
                 "stonebirch": {"scale_spread": 0.42}, "gallery": {"scale_spread": 0.36}}

BELT = (2700.0, 4190.0)         # the shrub belt: dense at its foot by the birches, thinning north over the lava plain
BELT_DENSITY = (0.17, 0.05)
BELT_CELL = (130.0, 120.0)      # cells it is sorted into (alder or dwarf pine), merged into runs along x


def _hollow(x, y, r=45.0):
    """The ground here over the ring r metres round it (negative in a hollow or a gully, positive on a rise)."""
    ring = sum(_raw(x + r * math.cos(k * math.pi / 4), y + r * math.sin(k * math.pi / 4)) for k in range(8)) / 8.0
    return _raw(x, y) - ring


def north_slope(x, y):
    """True on a slope that faces north and is not flat (snow lies late there and its meltwater keeps the ground wet)."""
    gx, gy = L.slope(x, y, 20.0)
    return gy < -0.07 and abs(gx) < 2.0 * -gy


def _wet_site(x, y):
    """Where alder grows rather than pine: the real land's gullies and hollows (the old lava channels, the troughs
    between the cones' feet) and the north-facing slopes."""
    return _hollow(x, y) < -0.8 or (north_slope(x, y) and _hollow(x, y) < 0.4)


def _runs(x0, x1, y0, y1, cell, kind):
    """Rectangles (x, y, hx, hy, kind) over x0..x1 x y0..y1: cells of about cell metres, each given kind(x, y, w, h)
    (None: left out), merged into runs of one kind along x."""
    nx, ny = max(1, round((x1 - x0) / cell[0])), max(1, round((y1 - y0) / cell[1]))
    cw, ch = (x1 - x0) / nx, (y1 - y0) / ny
    out = []
    for j in range(ny):
        cy = y0 + (j + 0.5) * ch
        row = [kind(x0 + (i + 0.5) * cw, cy, cw, ch) for i in range(nx)]
        i = 0
        while i < nx:
            k = i
            while k < nx and row[k] == row[i]:
                k += 1
            if row[i] is not None:
                out.append((x0 + (i + k) * cw / 2, cy, (k - i) * cw / 2, ch / 2, row[i]))
            i = k
    return out


def _majority(x, y, w, h, test):
    pts = [(x, y), (x - w / 3, y - h / 3), (x + w / 3, y - h / 3), (x - w / 3, y + h / 3), (x + w / 3, y + h / 3)]
    return sum(1 for px, py in pts if test(px, py)) >= 3


GLADES = [(POLAR, 34.0, 40.0), ((POLAR[0] - 10.0, POLAR[1] + 95.0), 45.0, 50.0)]   # open ground: centre, radius, fade
POLAR_BENCH = (POLAR[0] - 10.0, POLAR[1] + 112.0)  # the brow bench over the valley, facing north (things())
# its view: the bluff under it fell to the river in spruce 20..30 m tall, and from the seat the valley's floor and the
# river were hidden behind their crowns (backlog item 8). A vista is thinned down the fall in front of it: out to
# VISTA[0] m, VISTA[1] degrees either side of north (lobed), a few young trees left standing (VISTA[2] of the cover,
# over forests()' 0.08 vote, so its tile stays and the scatter has no square hole)
VISTA = (165.0, 24.0, 0.14)


@functools.lru_cache(maxsize=1)
def _crossing():
    return R.crossing(CROSSING_X)


@functools.lru_cache(maxsize=1)
def _glades():
    return GLADES + [(p, 14.0, 22.0) for p in _crossing()[:2]] + [((HUT[0], HUT[1] + 6.0), 14.0, 16.0), (GATE, 8.0, 14.0)]


RIDGE_SITE_STEP = 32.0          # the ridge's sites (dry pine or moist spruce) are judged on a lattice this fine


@functools.lru_cache(maxsize=None)
def _ridge_site_at(i, j):
    """True where the ridge is moist (spruce rather than pine): a slope facing north over 4 degrees (the valley's
    bluff, the ridge's north fall: shaded, the snow lies late) or a hollow 1 m under the ground 40 m round it."""
    x, y = i * RIDGE_SITE_STEP, j * RIDGE_SITE_STEP
    gy = (W.height(x, y + 24.0) - W.height(x, y - 24.0)) / 48.0
    ring = sum(W.height(x + 40.0 * math.cos(k * math.pi / 4), y + 40.0 * math.sin(k * math.pi / 4)) for k in range(8)) / 8.0
    return gy < -0.07 or W.height(x, y) - ring < -1.0


def _ridge_mix(x, y):
    i, j = int(round(x / RIDGE_SITE_STEP)), int(round(y / RIDGE_SITE_STEP))
    return "ridge_spruce" if _ridge_site_at(i, j) else "ridge_pine"


@functools.lru_cache(maxsize=65536)
def wood(x, y):
    """(mix, cover 0..1) of the woods between the town and the meadows (WOODS_Y): how much of a forest tile's trees
    stand here. No squares: old pine and spruce forest on the ridge between the town and the river, in broad masses
    with glades, frayed at its edges, pine on the dry rises and the sunny side, spruce on the shaded north falls and in
    the hollows (_ridge_mix); alder, aspen and birch galleries on the river's terraces and islands; stone birch in
    groves over grass on the sunny north side, open grass between them, thinning into the meadows. Cover is near 0 or
    1 (masses and groves, not a thin even scatter: a thinned cell also turns young in AProceduralForest). The game
    reads it as a mask (tools/forest_cover.py -> Content/World/forest_cover.fcv), world_map lays the tiles the mask
    thins."""
    if not (WOODS_Y[0] < y < WOODS_Y[1]):
        return ("", 1.0)
    i = R.info(x, y)
    north = y > 2040.0 if i is None else i["v"] > 0.0
    wave = L.fbm(x, y, 300.0, 3, 72)
    if north:
        mix = "stonebirch"
        was = _smooth((L.fbm(x, y, 210.0, 3, 73) + 0.04) / 0.26)          # the thin scatter's cover (galleries' rule)
        g = L.fbm(x, y, GROVE[0], 3, 73) + 0.35 * L.fbm(x, y, 420.0, 2, 77) + 0.08 * L.fbm(x, y, 18.0, 2, 78)
        c = _smooth((g - GROVE[1]) / 0.07)
        c *= 1.0 - 0.75 * _smooth((y - 2520.0) / 180.0)                  # groves get rarer toward the meadows
        c *= _smooth((WOODS_Y[1] - 50.0 - 30.0 * L.fbm(x, 13.0, 160.0, 3, 86) - y) / 40.0)   # and give out on a
        # wavering line before them, short of the tiles' end
    else:
        mix = _ridge_mix(x, y)
        edge = 1505.0 + 45.0 * L.fbm(x, 3.0, 260.0, 2, 74)               # the wood's wavering foot over the town
        was = _smooth((wave + 0.2) / 0.26) * _smooth((y - edge) / 60.0)
        c = _smooth((wave + 0.1 * L.fbm(x, y, 45.0, 2, 75) - MASS[0]) / 0.07) * _smooth((y - edge) / 40.0)
        c *= MASS[1] + (1.0 - MASS[1]) * _smooth((L.fbm(x, y, 38.0, 2, 76) + 0.15) / 0.3)    # clumps inside the mass
    if i is not None:
        e = i["e"]
        if e <= 0.0:
            mix, c = "riverbar", 0.9 * _smooth((i["island"] - 0.3) / 0.4)
        elif e < 100.0:
            g = _smooth(e / 9.0) * _smooth((L.fbm(x, y, 110.0, 2, 71) + 0.22) / 0.3) * (1.0 - _smooth((e - 55.0) / 45.0))
            if g > max(c, was):                                          # the galleries keep their old ground
                mix, c = "gallery", g
            else:
                c *= _smooth(e / 20.0)
    c *= 1.0 - _smooth((-1100.0 - x) / 100.0)                            # the Topi's dune: no trees by X -1200
    c *= _smooth((W.shore_x(y) - 70.0 - x) / 150.0)                      # open grass on the headlands over the sea
    lobe = 1.1 + 0.3 * L.fbm(x, y, 24.0, 2, 90)                          # glades with lobed edges, not circles
    for (gx, gy), r, soft in _glades():
        d = math.hypot(x - gx, y - gy)
        if d < (r + soft) * 1.45:
            c *= 1.0 - _ramp(d, r * lobe, soft)
    dx, dy = x - POLAR_BENCH[0], y - POLAR_BENCH[1]
    if 0.0 < dy < VISTA[0] + 40.0 and c > 0.0:
        ang = math.degrees(math.atan2(abs(dx), dy))
        k = (1.0 - _smooth((ang - VISTA[1] * (1.0 + 0.35 * L.fbm(x, y, 30.0, 2, 91))) / 8.0)) * \
            (1.0 - _smooth((math.hypot(dx, dy) - VISTA[0]) / 40.0))
        c *= 1.0 - (1.0 - VISTA[2]) * k
    return (mix, c)


def south_edge(x, y):
    """0..1: how much of the east's woods (tools/east.py, south of HILLS_Y) stands here. Their tiles end on the
    straight line Y 1450 where the North's begin, so their old forest gives out before it on a lobed, frayed edge
    15..100 m short of the line (open grass between it and the ridge's own wavering foot). world_map.forest_cover."""
    if y < HILLS_Y - 160.0 or x > -670.0:          # (the town's street trees east of X -670 are the town's)
        return 1.0
    line = HILLS_Y - 52.0 - 36.0 * L.fbm(x, 5.0, 150.0, 3, 87) - 12.0 * L.fbm(x, y, 30.0, 2, 88)
    return _smooth((line - y) / 35.0)


def cover(x, y):
    """world_map.forest_cover's hook: 0..1, the share of a forest tile's trees that stand at (x, y): the woods (wood())
    up to the meadows, the shrub belt's thickets (belt_cover) beyond; none on the trail (track_clear)."""
    c = belt_cover(x, y) if y >= WOODS_Y[1] else wood(x, y)[1]
    return c * track_clear(x, y) if c > 0.0 else 0.0


# no tree or shrub on the trail the player walks: the cover opens a lane along every track of the North (TRACKS, routed
# by tools/terrain.py, and the crossing), clear within TRACK_CLEAR[0] m of its middle (a little more or less by a
# noise, so the lane's edge is not ruled), full again TRACK_CLEAR[1] m further. Wide enough that the mask's 8 m cells
# (tools/forest_cover.py, read bilinear) never let a tree onto the track itself.
TRACK_CLEAR = (5.5, 5.0)
_TRACK_CELL = 32.0


@functools.lru_cache(maxsize=1)
def _track_segments():
    """{(i, j): [(ax, ay, bx, by), ...]}: the North's tracks' segments by the _TRACK_CELL cells they pass."""
    import terrain as T                              # (late: terrain imports world_map, which imports this module)
    an = T._anchors()
    lines = [T._route(an[a], an[b]) for a, b in TRACKS if a in an and b in an] + fixed_tracks()
    cells = {}
    for line in lines:
        for (ax, ay), (bx, by) in zip(line, line[1:]):
            if max(ay, by) < HILLS_Y - 30.0:
                continue
            for i in range(int(math.floor(min(ax, bx) / _TRACK_CELL)), int(math.floor(max(ax, bx) / _TRACK_CELL)) + 1):
                for j in range(int(math.floor(min(ay, by) / _TRACK_CELL)), int(math.floor(max(ay, by) / _TRACK_CELL)) + 1):
                    cells.setdefault((i, j), []).append((ax, ay, bx, by))
    return cells


def track_distance(x, y, far=_TRACK_CELL):
    """Metres to the nearest of the North's tracks (up to far)."""
    cells = _track_segments()
    i0, j0 = int(math.floor(x / _TRACK_CELL)), int(math.floor(y / _TRACK_CELL))
    best = far
    for i in (i0 - 1, i0, i0 + 1):
        for j in (j0 - 1, j0, j0 + 1):
            for ax, ay, bx, by in cells.get((i, j), ()):
                dx, dy = bx - ax, by - ay
                t = min(1.0, max(0.0, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy or 1.0)))
                best = min(best, math.hypot(x - ax - dx * t, y - ay - dy * t))
    return best


def track_clear(x, y):
    """0 on the trail, 1 away from it (TRACK_CLEAR)."""
    d = track_distance(x, y)
    if d >= sum(TRACK_CLEAR) + 3.0:
        return 1.0
    return _smooth((d - TRACK_CLEAR[0] - 2.5 * L.fbm(x, y, 20.0, 2, 89)) / TRACK_CLEAR[1])


def _meadow_line(x):
    """Where the shrub belt's foot begins to thicken: it wavers 25..120 m north of the woods' edge (WOODS_Y), the
    stone birch groves give out 20..80 m south of it, so neither ends on the tiles' straight line."""
    return WOODS_Y[1] + 75.0 + 70.0 * L.fbm(x, 11.0, 210.0, 3, 85)


# the shrub belt's thickets: dwarf pine and alder grow in patches with open meadow between, not as an even scatter in
# the belt's 130 x 120 m cells (BELT_CLUMP: the patches' scale m, the noise's threshold and softness, the share left
# between them). The belt's tiles are not carved into 40 m cells round the snow, cinder, lava and pads (the blocky holes
# and staircase edges of before): the cover leaves those out itself, with a frayed edge (FRAY m). Its mean over the
# belt is about 1 / BELT_K, the tiles' density is raised by BELT_K, so the belt stands no more shrubs than before
# (tools/north_sim/wood_look.py; docs/north.md "Forests").
BELT_CLUMP = (60.0, -0.06, 0.22, 0.1)
BELT_K = 2.0
FRAY = 22.0


def _belt_free(x, y):
    """0 where nothing woody grows (tree_free), its edge frayed by up to FRAY metres; 1 elsewhere."""
    jx = FRAY * (L.fbm(x, y, 45.0, 2, 81) + 0.35 * L.fbm(x, y, 11.0, 1, 83))
    jy = FRAY * (L.fbm(x, y, 45.0, 2, 82) + 0.35 * L.fbm(x, y, 11.0, 1, 84))
    return 0.0 if tree_free(x, y) or tree_free(x + jx, y + jy) else 1.0


def _rhodo_round(x, y):
    """The rhododendron's frames (forests(): squares round the snowfields) read as frayed rings: outside the ring in a
    frame's corners the cover falls to the belt's own share of the two tiles there, so the shrubs stand as thick as the
    belt round it."""
    k = 1.0
    for f in snowfields()[:14]:
        h = f["r"] + 30.0
        dx, dy = x - f["x"], y - f["y"]
        if abs(dx) < h and abs(dy) < h:
            ring = f["r"] + 30.0 * (0.55 + 0.6 * L.fbm(x, y, 30.0, 2, 84))
            if math.hypot(dx, dy) > ring:
                b = _belt_density(y)
                k *= b / (b + RHODO_DENSITY)
    return k


def belt_cover(x, y):
    """0..1 north of the woods (WOODS_Y): the shrub belt's thickets (BELT_CLUMP) over the free ground (_belt_free)."""
    if y > BELT[1] + 40.0:
        return 1.0
    n = L.fbm(x, y, BELT_CLUMP[0], 3, 79) + 0.3 * L.fbm(x, y, 340.0, 2, 80)
    n -= 0.5 * (1.0 - _smooth((y - _meadow_line(x)) / 70.0)) * (1.0 - _near(x, y, OLD_CONE, 220.0, 80.0))   # the
    # belt's foot: a wavering line, not Y 2700 (the Old Cone keeps its birches)
    c = BELT_CLUMP[3] + (1.0 - BELT_CLUMP[3]) * _smooth((n - BELT_CLUMP[1]) / BELT_CLUMP[2])
    if c <= 0.0:
        return 0.0
    c *= _belt_scale(y) * (1.3 if _wet_site(x, y) else 1.0)          # thinning north; thicker in the wet hollows
    return c * _belt_free(x, y) * _rhodo_round(x, y)


# the ridge's masses (MASS: the threshold of their wave, the thinnest a clump inside them gets) and the stone birch's
# groves (GROVE: their noise's scale m, its threshold): cover is near 0 or 1, and the densities are set so the
# woods stand no more trees than the thin even scatter before them (tools/north_sim/wood_look.py counts them)
MASS = (-0.13, 0.75)
GROVE = (95.0, 0.13)
WOOD_DENSITY = {"ridge_pine": 0.95, "ridge_spruce": 0.95, "gallery": 0.5, "riverbar": 1.6, "stonebirch": 0.7}


def forests(tiles):
    """Forest tiles of the North: (x, y, half x, half y, mix, density, min z, max z). tiles = world_map._tiles.
    From the town to the meadows the tiles only say which wood grows where (wood()): the cover mask shapes it. Above:
    the shrub belt: dwarf alder in the hollows and gullies, dwarf pine on the rises, thinning over the meadows; alder
    thickets on the Ridge's north slope; rhododendron round the snowfields. world_map carves out the snow, cinder,
    lava and steaming ground (tree_free)."""
    out = []
    x1 = W.cliff_top(2500.0) - 10.0

    def woods(x, y, w, h):
        votes = {}
        for u in (-0.4, 0.0, 0.4):
            for v in (-0.4, 0.0, 0.4):
                mix, c = wood(x + u * w, y + v * h)
                if c > 0.08:
                    votes[mix] = votes.get(mix, 0.0) + c
        return max(votes, key=votes.get) if votes else None

    for x, y, hx, hy, mix in _runs(W.X_MIN + 60.0, x1, WOODS_Y[0] + 20.0, WOODS_Y[1], (65.0, 62.5), woods):
        out.append((x, y, hx, hy, mix, WOOD_DENSITY[mix], -42.0, 200.0))

    def belt(x, y, w, h):
        if scoria(x, y) > 0.6 and scoria(x - w / 3, y) > 0.6 and scoria(x + w / 3, y) > 0.6:
            return None                                  # bare cinder: nothing to carve out of
        if _majority(x, y, w, h, _wet_site):
            return "alder"
        return "dwarfpine" if y < 3150.0 or scoria(x, y) > 0.05 else "shrub"

    # north of the woods the cover (belt_cover) makes the thickets and leaves the snow, cinder, lava and pads out:
    # every tile here is raised by BELT_K for it
    for x, y, hx, hy, mix in _runs(W.X_MIN, x1, BELT[0], BELT[1], BELT_CELL, belt):
        out.append((x, y, hx, hy, mix, BELT_K * 1.3 * BELT_DENSITY[0], -30.0, 200.0))
    # stone birches climb the Old Cone: it has been quiet long enough
    for x, y, hx, hy in tiles(OLD_CONE[0] - 300.0, OLD_CONE[0] + 300.0, BELT[0], OLD_CONE[1] + 240.0):
        out.append((x, y, hx, hy, "stonebirch", BELT_K * 0.05 / _belt_scale(y), 20.0, 200.0))
    # rhododendron round each snowfield: a frame round its outline (the snow itself and the frame's corners are left
    # out by the cover)
    for f in snowfields()[:14]:
        out.append((f["x"], f["y"], f["r"] + 30.0, f["r"] + 30.0, "rhodo", BELT_K * RHODO_DENSITY / _belt_scale(f["y"]),
                    15.0, 215.0))
    return out


RHODO_DENSITY = 0.4


def _belt_density(y):
    """The belt's shrubs per 5 m cell (x 0.8) at this y: thick at its foot by the birches, thinning north."""
    t = _smooth((y - BELT[0] - BELT_CELL[1] / 2) / (1100.0 - BELT_CELL[1]))
    return BELT_DENSITY[0] + (BELT_DENSITY[1] - BELT_DENSITY[0]) * t


def _belt_scale(y):
    """belt_cover's share of a belt tile's shrubs on dry ground at this y (the tiles all stand BELT_K x 1.3 x the
    belt's foot's density: no steps between the 130 x 120 m cells or between alder's and dwarf pine's)."""
    return _belt_density(y) / (1.3 * BELT_DENSITY[0])


def _grass_site(x, y):
    """Ground where meadow plants may stand (not snow, cinder, lava, steam or a pad)."""
    return not tree_free(x, y) and scoria(x, y) < 0.15


def _apron_site(x, y):
    """The Cone's ash apron where the cinder thins out: pioneers take hold there."""
    return lava(x, y) == 0.0 and snow(x, y) == 0.0 and sulfur(x, y) < 0.2 and scoria(x, y) < 0.45


HERB_PATCH_SETTINGS = {
    # AProceduralGrass herb patches (import_world sets these on the patch by its species): plants per m2 (times the
    # row's density), the terrain mask they follow, age in years
    "Fireweed": {"herb_density": 0.7, "herb_habitat": "Meadow", "herb_age": 4.0},
    "CottonGrass": {"herb_density": 3.0, "herb_habitat": "Wet", "herb_age": 4.0},
    "MountainAvens": {"herb_density": 2.0, "herb_habitat": "Meadow", "herb_age": 8.0},
    "Lingonberry": {"herb_density": 1.5, "herb_habitat": "Meadow", "herb_age": 6.0},
    "KamchatkaMeadowsweet": {"herb_density": 0.45, "herb_habitat": "Meadow", "herb_age": 4.0},
    "CowParsnip": {"herb_density": 0.5, "herb_habitat": "Meadow", "herb_age": 3.0},
    "RiverSedge": {"herb_density": 1.3, "herb_habitat": "Wet", "herb_age": 4.0},
}


def herb_patches(seed0=1400):
    """The meadow flowers as world_map.grass_patches rows (AProceduralGrass herb patches, drawn within 25..60 m of the
    camera): fireweed along the lava's edges, on the Cone's ash apron and round the camp; cotton grass in the wet
    hollows; mountain avens and lingonberry on the cinder's edge; reindeer lichen (a grass) near the Cone."""
    out = []
    seed = [seed0]

    def add(x, y, h, sp, density=1.0, z0=10.0, z1=110.0, need=_grass_site):
        if not need(x, y):
            return
        if any(abs(x - o[0]) < h and abs(y - o[1]) < h and o[4] == sp for o in out):
            return
        out.append((round(x, 1), round(y, 1), h, h, sp, seed[0], density, z0, z1))
        seed[0] += 1

    # fireweed: the lava flow's edges (it is the first to take burnt ground)
    n = 0
    for gy in range(3380, 3960, 45):
        for gx in range(int(LAVA_VENT[0]) + 40, int(W.cliff_top(gy)) - 60, -45):
            if n < 26 and lava(gx, gy) == 0.0 and max(lava(gx + 26, gy), lava(gx - 26, gy), lava(gx, gy + 26), lava(gx, gy - 26)) > 0.5:
                before = len(out)
                add(float(gx), float(gy), 20.0, "Fireweed")
                n += len(out) - before
    # the young cones' ash aprons: fireweed where the cinder gives out, mountain avens, lingonberry and lichen outside
    for c, count in ((CONE, 12), (HIGH_CONE, 12), (SMALL_CONE, 6)):
        for k in range(count):
            a = 2 * math.pi * k / count + 0.2
            r = 60.0
            while r < 520.0 and scoria(c[0] + r * math.cos(a), c[1] + r * math.sin(a)) > 0.3:
                r += 15.0
            if r >= 520.0:
                continue                                  # the next cone begins before this one's cinder ends
            add(c[0] + (r + 10.0) * math.cos(a), c[1] + (r + 10.0) * math.sin(a), 20.0, "Fireweed", z1=215.0, need=_apron_site)
            b = a + math.pi / count
            add(c[0] + (r + 4.0) * math.cos(b), c[1] + (r + 4.0) * math.sin(b), 15.0,
                "MountainAvens" if k % 2 else "Lingonberry", z1=215.0, need=_apron_site)
            if k % 3 == 0:
                add(c[0] + (r + 60.0) * math.cos(b), c[1] + (r + 60.0) * math.sin(b), 25.0, "ReindeerLichen", z1=215.0)
    # mountain avens on the gravel by the snowfields' lower edges
    for f in snowfields()[:10]:
        gx, gy = L.slope(f["x"], f["y"], 20.0)
        g = math.hypot(gx, gy) or 1.0
        add(f["x"] - gx / g * (f["r"] + 18.0), f["y"] - gy / g * (f["r"] + 18.0), 15.0, "MountainAvens", z1=215.0,
            need=lambda x, y: snow(x, y) == 0.0 and lava(x, y) == 0.0)
    # the river's terraces: the tall herbs (шеломайник: meadowsweet and cow parsnip over one's head) in the galleries'
    # gaps, where the trail comes off the footbridges and along the north bank; sedge on the channels' wet edges
    def bank(x, off):
        sr, _ = R.locate(x, 2000.0)
        bx, by, _, ny = R.at(sr)
        return bx, by + ny * (R.half(sr) + off)        # off metres outside the plain's north edge (inside when < 0)

    river_ok = lambda x, y: True
    for k, bx in enumerate(range(-520, 141, 60)):
        px, py = bank(float(bx), 30.0)
        add(px, py, 20.0, "KamchatkaMeadowsweet", z0=-42.0, need=river_ok)
        if k % 3 == 0:
            px, py = bank(float(bx) + 25.0, 62.0)
            add(px, py, 20.0, "CowParsnip", z0=-42.0, need=river_ok)
    for bx in (-240.0, -150.0, -60.0):
        for off in (-22.0, 24.0):
            px, py = bank(bx, off)
            add(px, py, 15.0, "RiverSedge", z0=-42.0, need=river_ok)
        px, py = bank(bx, -8.0)
        add(px, py, 15.0, "RiverSedge", z0=-42.0, need=river_ok)
    # round the camp: fireweed on the trodden edge
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        add(CAMP[0] + 52.0 * math.cos(a), CAMP[1] + 52.0 * math.sin(a), 20.0, "Fireweed")
    # cotton grass: the wettest hollows of the meadows (the terrain's wetness mask decides inside the patch)
    sites = []
    for gy in range(2640, 4140, 60):
        for gx in range(int(W.X_MIN) + 180, int(W.cliff_top(gy) - 40.0), 60):
            if _grass_site(gx, gy) and sulfur(gx, gy) == 0.0:
                h = _hollow(gx, gy, 35.0)
                if h < -1.2 and math.hypot(*L.slope(gx, gy, 20.0)) < 0.06:
                    sites.append((h, gx, gy))
    for h, gx, gy in sorted(sites)[:16]:
        add(float(gx), float(gy), 25.0, "CottonGrass")
    return out


# The sward along the trail (Polar -> footbridges -> gate -> hut -> camp -> spring): not 60 m squares every 120 m (a
# checkerboard of carpets and bare ground, ~44 % of the trail's surroundings) but one continuous verge with soft
# irregular edges, cut into SWARD_CHUNKS AProceduralGrass "band" patches. Each patch gets a piece of the trail's line
# (BandSpine: points with the sward's half width there) and the stretch of it it owns (BandOwned); C++ grows a tuft by
# the distance to the line (bare on the trodden track, full beside it, thinning out to a noise-wavered edge) and by its
# share of the stretch (neighbours cross-fade over 2 x SWARD_BLEND m, so their species blend, no seam). One world noise
# for every patch: neighbours line up. Same actor count as the squares, fewer tufts (tools/north_grass_estimate.py).
SWARD_CHUNKS = 14
SWARD_STEP = 5.0                 # m between the spine's points
SWARD_BLEND = 20.0               # m: half the cross-fade between neighbouring band patches
SWARD_WIDTH = 21.0               # m: the sward's half width in the open (the noise makes it 0.7..1.3 x this)
SWARD_WOODS = 10.0               # ... under the ridge's old forest (needles and moss there, a grassy verge only)
SWARD_PLAIN = 7.0                # ... across the river's gravel plain (the bars' grass; the water and bridges stay bare)
SWARD_DENSITY = 0.85             # x the species' tufts per m2 (a looser sward than the old carpets, over more ground)
SWARD_PLACES = ((HUT, 22.0, 45.0), (CAMP, 30.0, 55.0), (SPRING, 16.0, 40.0), (GATE, 8.0, 30.0))  # + m, within ~m


@functools.lru_cache(maxsize=1)
def sward_line():
    """The trail the sward follows, Polar station to the hot spring, as (x, y) every SWARD_STEP m (routed as
    tools/terrain.py routes the tracks, plus the straight crossing of the river's plain)."""
    import terrain as T                              # (late: terrain imports world_map, which imports this module)
    an = T._anchors()
    a, b, _ = _crossing()
    legs = [T._route(an["polar"], an["river_south"]), [a, b], T._route(an["river_north"], an["north_gate"]),
            T._route(an["north_gate"], an["north_meadow"]), T._route(an["north_meadow"], an["north_camp"]),
            T._route(an["north_camp"], an["north_spring"])]
    raw = []
    for leg in legs:
        for p in leg or ():
            if not raw or math.hypot(p[0] - raw[-1][0], p[1] - raw[-1][1]) > 1e-3:
                raw.append((float(p[0]), float(p[1])))
    out, carry = [raw[0]], 0.0
    for (ax, ay), (bx, by) in zip(raw, raw[1:]):
        seg = math.hypot(bx - ax, by - ay)
        t = SWARD_STEP - carry
        while t <= seg:
            out.append((ax + (bx - ax) * t / seg, ay + (by - ay) * t / seg))
            t += SWARD_STEP
        carry = seg - (t - SWARD_STEP)
    if math.hypot(raw[-1][0] - out[-1][0], raw[-1][1] - out[-1][1]) > 0.5:
        out.append(raw[-1])
    return out


def sward_width(x, y):
    """The sward's half width (m) beside the trail at this point of it: narrow under the old forest and across the river's
    gravel, wide in the open meadows, widest round the hut, the camp and the spring (where the hero stops and looks)."""
    a, b, _ = _crossing()
    if min(a[1], b[1]) - 4.0 < y < max(a[1], b[1]) + 4.0 and abs(x - a[0]) < 25.0:
        w = SWARD_PLAIN
    else:
        mix, c = wood(x, y)
        w = SWARD_WOODS if mix in ("old", "ridge_pine", "ridge_spruce") and c > 0.5 else SWARD_WIDTH
    for (px, py), extra, reach in SWARD_PLACES:
        d = math.hypot(x - px, y - py)
        w += extra * max(0.0, 1.0 - (d / reach) ** 2)
    return w


def sward_patches(seed0=1200):
    """The trail's sward as world_map.grass_patches rows with a tenth item, the band's settings for import_world:
    {"band_spine": [(x, y, half width) cm about the patch's centre], "band_owned": (from, to) cm of arc along the
    spine (beyond the trail's ends: no fade), "band_blend": cm, "trace_up"/"trace_down": cm}."""
    import terrain as T
    line = sward_line()
    s = [0.0]
    for (ax, ay), (bx, by) in zip(line, line[1:]):
        s.append(s[-1] + math.hypot(bx - ax, by - ay))
    width = [sward_width(x, y) for x, y in line]
    total = s[-1]
    meadow = ("MeadowGrass", "RedFescue", "WavyHairGrass")
    out = []
    for k in range(SWARD_CHUNKS):
        s0, s1 = total * k / SWARD_CHUNKS, total * (k + 1) / SWARD_CHUNKS
        wmax = max(w for w, sv in zip(width, s) if s0 - SWARD_BLEND - 60.0 <= sv <= s1 + SWARD_BLEND + 60.0)
        margin = SWARD_BLEND + 1.3 * wmax + 25.0
        idx = [i for i, sv in enumerate(s) if s0 - margin <= sv <= s1 + margin]
        # the rectangle: what the patch may own (its stretch and the cross-fades), out to the widest noisy edge
        own = [i for i in idx if s0 - SWARD_BLEND <= s[i] <= s1 + SWARD_BLEND]
        ext = [1.3 * width[i] + 3.0 for i in own]
        x0 = min(line[i][0] - e for i, e in zip(own, ext))
        x1 = max(line[i][0] + e for i, e in zip(own, ext))
        y0 = min(line[i][1] - e for i, e in zip(own, ext))
        y1 = max(line[i][1] + e for i, e in zip(own, ext))
        if k == 0 or k == SWARD_CHUNKS - 1:
            # the trail's ends: the sward ends by its width round the last point, no cross-fade
            for i in (0, len(line) - 1):
                if i in idx:
                    e = 1.3 * width[i] + 3.0
                    x0, x1 = min(x0, line[i][0] - e), max(x1, line[i][0] + e)
                    y0, y1 = min(y0, line[i][1] - e), max(y1, line[i][1] + e)
        cx, cy = round((x0 + x1) / 2, 1), round((y0 + y1) / 2, 1)
        hx, hy = round((x1 - x0) / 2 + 1.0, 1), round((y1 - y0) / 2 + 1.0, 1)
        zs = [T.ground_z(line[i][0] + dx, line[i][1] + dy) for i in own[::3]
              for dx, dy in ((0.0, 0.0), (width[i], 0.0), (-width[i], 0.0), (0.0, width[i]), (0.0, -width[i]))]
        zc = T.ground_z(cx, cy)
        z0, z1 = min(zs) - 12.0, max(zs) + 12.0
        base = s[idx[0]]
        band = {"band_spine": [(round((line[i][0] - cx) * 100.0), round((line[i][1] - cy) * 100.0), round(width[i] * 100.0))
                               for i in idx],
                "band_owned": (-1.0e7 if k == 0 else round((s0 - base) * 100.0), 1.0e7 if k == SWARD_CHUNKS - 1 else round((s1 - base) * 100.0)),
                "band_blend": SWARD_BLEND * 100.0,
                "trace_up": round(max(3000.0, (z1 - zc + 20.0) * 100.0)),
                "trace_down": round(max(6000.0, (zc - z0 + 20.0) * 100.0))}
        out.append((cx, cy, hx, hy, meadow[k % 3], seed0 + 1 + k, SWARD_DENSITY, round(z0, 1), round(z1, 1), band))
    return out


def grass_patches(seed0=1200):
    """Meadow grass along the trail where the hero walks and stops (the hut, the camp and the spring on it), as
    world_map.grass_patches rows (sward_patches); then the herb patches (herb_patches)."""
    return sward_patches(seed0) + herb_patches()


# --- the trail ----------------------------------------------------------------------------------------------------

# the dirt track's anchors (tools/terrain.py routes between them over the land)
ANCHORS = {
    "polar": (POLAR[0] + 14.0, POLAR[1] + 22.0),
    "river_south": None,            # the crossing's ends (filled in below)
    "river_north": None,
    "north_gate": GATE,
    "north_meadow": (40.0, 2760.0),
    "north_camp": (CAMP[0] - 30.0, CAMP[1] - 8.0),
    "north_spring": (SPRING[0] + 14.0, SPRING[1] - 12.0),
    "north_fumaroles": (FUMAROLES_C[0], FUMAROLES_C[1] + 6.0),
    "north_crater": (CONE[0] + 16.0, CONE[1] - 6.0),
    "north_saddle": (-455.0, 3345.0),
    "north_high_rim": HIGH_RIM,
    "north_lava": (-190.0, 3610.0),
    "north_beach": None,            # the camp's ravine, where it opens on the beach (filled in below)
}
TRACKS = [("town", "polar"), ("polar", "river_south"), ("river_north", "north_gate"), ("north_gate", "north_meadow"), ("north_meadow", "north_camp"),
          ("north_camp", "north_spring"), ("north_spring", "north_fumaroles"), ("north_fumaroles", "north_crater"),
          ("north_spring", "north_saddle"), ("north_saddle", "north_high_rim"), ("north_spring", "north_lava"),
          ("north_camp", "north_beach")]


ANCHORS["river_south"], ANCHORS["river_north"] = _crossing()[0], _crossing()[1]
ANCHORS["north_beach"] = ravine_line(1, 0.07)


def fixed_tracks():
    """Tracks that are not routed over the land: the straight way across the river's plain, bridge to bridge."""
    a, b, _ = _crossing()
    n = int(math.hypot(b[0] - a[0], b[1] - a[1]) / 6.0)
    return [[(a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n) for k in range(n + 1)]]


BRIDGES = [(11.0, 0), (16.0, 1), (26.0, 2)]     # log footbridges: the longest water each variant spans, m


def things():
    """Everything loose on the map: the footbridges, the river's and trail's dressing, the sea stacks, and a log to sit
    on where the ranger sits by the river (river_spots bank)."""
    out = _bridges() + _dressing() + _sea_stacks()
    for k, b in enumerate(river_spots().get("bank", [])):
        out.append({"id": "river_log_%d" % (k + 1), "kind": "log_bench", "x": b["x"], "y": b["y"],
                    "yaw": round(b["yaw"] % 360.0, 1), "variant": 0})
    return out


def _bridges():
    """Loose things the importer stands on the map (north.json things): {id, kind, x, y, yaw, variant, z (the mesh
    origin's map height, when it must not follow the ground)}. The log footbridges over the river's channels: the
    origin is the deck's middle at walking height."""
    out = []
    for n, (x, y, yaw, span, z) in enumerate(b for b in _crossing()[2] if b[3] >= 4.0):    # narrower: a stride
        variant = next((v for reach, v in BRIDGES if span <= reach), BRIDGES[-1][1])
        out.append({"id": "river_bridge_%d" % (n + 1), "kind": "log_bridge", "x": round(x, 2), "y": round(y, 2),
                    "yaw": round(yaw, 1), "variant": variant, "z": round(z, 2), "span": round(span, 1)})
    return out


def _trail_marks(step=170.0):
    """Points every step metres along the routed trail north of the river, 1.8 m to its side: [(x, y)]."""
    import terrain as T
    out = []
    for a, b in TRACKS:
        if a not in ANCHORS or b not in ANCHORS or a == "polar":
            continue
        r = T._route(ANCHORS[a], ANCHORS[b]) or []
        d, due = 0.0, step * 0.5
        for p, q in zip(r, r[1:]):
            seg = math.hypot(q[0] - p[0], q[1] - p[1])
            d += seg
            if d >= due and seg > 0.0:
                due += step
                side = 1.8 if len(out) % 2 else -1.8
                x, y = q[0] - (q[1] - p[1]) / seg * side, q[1] + (q[0] - p[0]) / seg * side
                if all(math.hypot(x - c[0], y - c[1]) > 40.0 for c in (HUT, CAMP, SPRING, GATE)) and sulfur(x, y) < 0.5:
                    out.append((x, y))
    return out


RIVER_DRESS = (44, 70)          # driftwood pieces, boulder groups on the river (each a mesh actor: the count stays)
DRESS_NEAR = 130.0              # half of them within this of the crossing's middle and the delta's spots


@functools.lru_cache(maxsize=1)
def _dress_centres():
    """Where people look at the river from: (x, y, r) the crossing's middle, the delta's north and south sides."""
    a, b, _ = _crossing()
    return [((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, DRESS_NEAR), (250.0, 2060.0, DRESS_NEAR), (260.0, 1860.0, DRESS_NEAR * 0.8)]


def _water_near(x, y, r):
    """True when the water's edge (the river's sheet) is within r metres of (x, y): looks round at 8 points."""
    for k in range(8):
        i = R.info(round(x + r * math.cos(k * math.pi / 4), 1), round(y + r * math.sin(k * math.pi / 4), 1))
        if i is not None and i["e"] <= 0.0 and i["above"] < 0.0:
            return True
    return False


def _drift_site(x, y, rnd):
    """(yaw, variant) for a piece of driftwood at (x, y), or None: on the river's plain a step over the water near
    its edge (not on an island's grass), or on the bay's beach over the high water's wrack line."""
    i = R.info(x, y)
    if i is None:
        return None
    k = W.inland(x, y)
    if i["e"] <= 0.0 and R.delta(i["s"]) > 0.5 and 8.0 < k < W.BEACH_W - 3.0:
        return rnd.uniform(0.0, 360.0), rnd.choice((0, 1, 2, 2))   # the wrack on the bay's beach
    if i["e"] > -5.0 or i["island"] > 0.3 or not (0.15 < i["above"] < 0.9) or k < W.BEACH_W:
        return None
    if not _water_near(x, y, 5.0):
        return None
    big = x > -500.0 and rnd.random() < 0.45
    # trunks lie along the flood (the river runs to +X), roots upstream, a few slewed across
    return (90.0 + rnd.gauss(0.0, 25.0), 0) if big else (rnd.uniform(0.0, 360.0), rnd.choice((1, 2, 2)))


def _boulder_site(x, y, rnd):
    """(yaw, variant) for a boulder group at (x, y), or None: in the shallows and on the channels' edges (a few
    centimetres under to half a metre over the water), most under the south bluff that sheds them."""
    i = R.info(x, y)
    if i is None or i["e"] > -2.0 or i["island"] > 0.3 or not (-0.25 < i["above"] < 0.5) or W.inland(x, y) < W.BEACH_W:
        return None
    south = i["v"] < 0.0 and i["e"] > -25.0
    if not south and rnd.random() > 0.45:
        return None
    return rnd.uniform(0.0, 360.0), 0 if south and rnd.random() < 0.5 else rnd.choice((1, 2, 2))


def _dressing():
    """The river's, the spring's and the trail's small things (blender/north/props_river.py). Yaw is the front's
    (the mesh's -Y) heading in map axes, as the camp's."""
    rnd = random.Random(1885)
    out = []

    def put(kind, x, y, yaw=0.0, variant=0):
        n = sum(1 for o in out if o["kind"] == kind) + 1
        out.append({"id": "%s_%d" % (kind, n), "kind": kind, "x": round(x, 2), "y": round(y, 2),
                    "yaw": round(yaw % 360.0, 1), "variant": variant})

    # driftwood and boulders: the same numbers as ever (RIVER_DRESS), put where they are seen and where a river
    # leaves them: the wood stranded along the bars' upper edges a step over the water, the big trunks lying with the
    # flow at the bars' heads, most of it in the lower river and the delta, a wrack of it on the bay's beach; the
    # boulders shed by the south bluff, in the shallows and on the edges of the channels, a few on the bars round the
    # crossing. Half of each is kept within DRESS_NEAR of the crossing and the mouth, where people stand
    for kind, total, site in (("driftwood", RIVER_DRESS[0], _drift_site), ("river_boulder", RIVER_DRESS[1], _boulder_site)):
        placed, tries = 0, 0
        while placed < total and tries < 40000:
            tries += 1
            near = placed < total // 2
            if near:
                cx, cy, r = rnd.choice(_dress_centres())
                a, d = rnd.uniform(0.0, 2.0 * math.pi), r * math.sqrt(rnd.random())
                x, y = round(cx + d * math.cos(a), 1), round(cy + d * math.sin(a), 1)
            else:
                x, y = round(rnd.uniform(R.SOURCE_X + 60.0, R.MOUTH_X + 80.0), 1), round(rnd.uniform(1700.0, 2300.0), 1)
            if abs(x - CROSSING_X) < 5.0 or any(math.hypot(x - b[0], y - b[1]) < 14.0 for b in _crossing()[2]):
                continue                                         # the way across stays clear
            if any(math.hypot(x - o["x"], y - o["y"]) < 7.0 for o in out if o["kind"] in ("driftwood", "river_boulder")):
                continue
            v = site(x, y, rnd)
            if v is None:
                continue
            put(kind, x, y, v[0], v[1])
            placed += 1
    # the water gauge in the main channel's edge, just below the longest footbridge, its board to the water
    spans = [b for b in _crossing()[2] if b[3] >= 4.0]
    if spans:
        bx, by, _, span, _ = max(spans, key=lambda b: b[3])
        put("gauge_post", bx + 5.5, by - span / 2.0 + 0.4, 90.0)
    # a rowboat keel up on the north bank's gravel above the mouth, out of the flood's way
    m = R.mouth()
    for dx in range(60, 260, 10):
        x = m[0] - dx
        s, _ = R.locate(x, 2000.0)
        px, py, _, ny = R.at(s)
        y = py + ny * (R.half(s) - 5.0)
        i = R.info(round(x, 1), round(y, 1))
        if i is not None and i["wet"] < 0.05:
            put("rowboat", x, y, 100.0)
            break
    # benches: on the Polar brow over the valley, by the hut looking down the river, on the beach trail's end
    put("brow_bench", POLAR_BENCH[0], POLAR_BENCH[1], 90.0)
    put("brow_bench", HUT[0] + 2.0, HUT[1] - 8.6, 255.0)
    put("brow_bench", GATE[0] - 7.0, GATE[1] - 6.0, 270.0)
    # the hot spring: one way in, the deck's own two steps (spring_deck); the split-log spring_steps stood inside the
    # deck's footprint with their railings crossing it, so they are left out. A bench with pegs for clothes
    a = math.radians(248.0)
    put("spring_bench", SPRING[0] + 4.4 * math.cos(a), SPRING[1] + 4.4 * math.sin(a), 68.0)
    # the trail's marks: a peeled post with a red ring in a cairn, every couple of hundred metres
    for x, y in _trail_marks():
        put("trail_marker", x, y, rnd.uniform(0.0, 360.0))
    return out


SEA_STACK_SEED = 1885
BAY_Y = (1780.0, 2000.0)        # the river mouth's bay: no stacks


@functools.lru_cache(maxsize=1)
def _capes():
    """The points of the coast north of Y 1500 (local maxima of the water line's X): [(y, shore_x, prominence m)], most prominent first;
    the river mouth's bay is skipped."""
    ys = [1500.0 + 2.0 * i for i in range(1326)]
    xs = [W.shore_x(y) for y in ys]
    out = []
    for i in range(30, len(ys) - 30):
        if xs[i] < max(xs[i - 30:i + 31]) or BAY_Y[0] <= ys[i] <= BAY_Y[1]:
            continue
        prom = xs[i] - min(xs[max(0, i - 60):i + 61])
        if prom >= 20.0:
            out.append((ys[i], xs[i], prom))
    return sorted(out, key=lambda c: -c[2])


def _sea_stacks():
    """Sea stacks (кекуры, blender/north/props_sea.py `sea_stack` v0 tall pillar, v1 pair, v2 arch, v3 skerries) standing in the sea off
    the points of the coast north of Y 1500: the tall ones off the biggest capes and the lava cape, skerries nearer the shore. Mesh origin =
    the water line (z the sea surface); v1..v3 are long along local X, so yaw lays them along the coast. Deterministic."""
    rnd = random.Random(SEA_STACK_SEED)
    beach = (W.shore_x(ravine_line(1, 0.0)[1]), ravine_line(1, 0.0)[1])      # where the camp's ravine opens on the beach
    capes = [c for c in _capes() if c[0] < 4150.0]
    lava = [c for c in capes if LAVA_Y[0] <= c[0] <= LAVA_Y[1]]
    tall = capes[:3] + [c for c in lava if c not in capes[:3]]
    tall += [c for c in capes if c not in tall][:max(0, 4 - len(tall))]
    rest = [c for c in capes if c not in tall]
    plan = [(c, 0, (40.0, 65.0)) for c in tall]
    for k, c in enumerate(rest):
        plan.append((c, (1, 2)[k % 2] if k < 4 else 3, (28.0, 48.0) if k < 4 else (22.0, 40.0)))
    for c in sorted(capes, key=lambda c: -c[1])[:4]:                          # a second, nearer skerry beside the biggest points
        plan.append(((c[0] + rnd.choice((-1, 1)) * rnd.uniform(38.0, 60.0), c[1], c[2]), 3, (16.0, 28.0)))
    out = []
    for cape, variant, (d0, d1) in plan:
        y = cape[0] + rnd.uniform(-10.0, 10.0)
        d = rnd.uniform(d0, d1)
        while True:                                                         # at least 12 m of water between the coast and the stack's edge
            x = W.shore_x(y) + d
            if x - 12.0 > max(W.shore_x(y + dy) for dy in (-8.0, 0.0, 8.0)) and \
                    all(math.hypot(x - o["x"], y - o["y"]) > 28.0 for o in out):
                break
            d += 4.0
        if math.hypot(x - beach[0], y - beach[1]) < 70.0:                    # keep the camp's beach clear
            continue
        yaw = rnd.uniform(0.0, 360.0) if variant == 0 else rnd.choice((0.0, 180.0)) + rnd.gauss(0.0, 18.0)
        out.append({"id": "sea_stack_%d" % (len(out) + 1), "kind": "sea_stack", "x": round(x, 1), "y": round(y, 1),
                    "yaw": round(yaw % 360.0, 1), "variant": variant, "z": W.SEA_Z})
    return out


def river():
    """The river for the game (north.json river): the water sheet's ribbon [x, y, z, half width], the channels' middle
    lines, the mouth, and the branches: a narrow ribbon each for the channels that run on past the sheet's end through
    the delta to the bay's shore (north_river.branches)."""
    m = R.mouth()
    return {"water": R.water(), "threads": R.threads(), "mouth": [round(m[0], 1), round(m[1], 1)], "branches": R.branches()}


def spring_seats():
    """Where one sits in the hot spring: on the pool's underwater ledge, back to the rim, facing the middle."""
    out = []
    for a in (200.0, 290.0, 20.0, 110.0):
        r = math.radians(a)
        out.append({"x": round(SPRING[0] + 1.75 * math.cos(r), 2), "y": round(SPRING[1] + 1.75 * math.sin(r), 2),
                    "yaw": round((a + 180.0) % 360.0, 1)})
    return out


def trail_points(step):
    """Points every step metres along the straight lines between the trail's anchors (a rough line for planting;
    the real track is terrain.tracks())."""
    names = ["north_gate", "north_meadow", "north_camp", "north_spring", "north_fumaroles", "north_crater"]
    pts = [ANCHORS[n] for n in names]
    out = []
    for p, q in zip(pts, pts[1:]):
        n = max(1, int(math.hypot(q[0] - p[0], q[1] - p[1]) / step))
        out += [(p[0] + (q[0] - p[0]) * k / n, p[1] + (q[1] - p[1]) * k / n) for k in range(n)]
    return out + [pts[-1]]


# --- things standing there --------------------------------------------------------------------------------------

def camp():
    """The campsite: tents round the fire ring, a table under a tarp, a log bench, the food pole, the board.
    Each {id, kind, x, y, yaw (Unreal degrees, the front), variant}."""
    rnd = random.Random(52)
    out = [{"id": "camp_fire", "kind": "fire_ring", "x": CAMP[0], "y": CAMP[1], "yaw": 0.0, "variant": 0}]
    tents = [(-13.0, 6.5, "dome", 0), (-8.0, -12.0, "dome", 1), (7.5, -14.5, "ridge", 0), (15.5, -3.0, "dome", 2),
             (12.0, 11.5, "tunnel", 0), (-2.0, 16.5, "ridge", 1)]
    for i, (dx, dy, kind, variant) in enumerate(tents):
        yaw = math.degrees(math.atan2(-dy, -dx)) + rnd.uniform(-18, 18)      # doors toward the fire
        dx, dy = dx * 0.66, dy * 0.66                                        # close round the fire, not strewn about
        out.append({"id": "camp_tent_%d" % (i + 1), "kind": "tent_" + kind, "x": CAMP[0] + dx, "y": CAMP[1] + dy,
                    "yaw": round(yaw, 1), "variant": variant})
    for i, a in enumerate((35.0, 150.0, 265.0)):
        out.append({"id": "camp_log_%d" % (i + 1), "kind": "log_bench", "x": CAMP[0] + 2.6 * math.cos(math.radians(a)),
                    "y": CAMP[1] + 2.6 * math.sin(math.radians(a)), "yaw": a + 180.0, "variant": i % 2})
    out += [
        {"id": "camp_table", "kind": "camp_table", "x": CAMP[0] + 6.5, "y": CAMP[1] + 4.5, "yaw": 30.0, "variant": 0},
        {"id": "camp_tarp", "kind": "tarp_shelter", "x": CAMP[0] + 6.5, "y": CAMP[1] + 4.5, "yaw": 30.0, "variant": 0},
        {"id": "camp_woodpile", "kind": "woodpile", "x": CAMP[0] - 4.5, "y": CAMP[1] - 4.0, "yaw": 70.0, "variant": 0},
        {"id": "camp_foodpole", "kind": "food_pole", "x": CAMP[0] - 14.0, "y": CAMP[1] - 8.0, "yaw": 0.0, "variant": 0},
        {"id": "camp_line", "kind": "clothes_line", "x": CAMP[0] + 13.5, "y": CAMP[1] + 2.0, "yaw": 100.0, "variant": 0},
        {"id": "camp_board", "kind": "board_camp", "x": CAMP[0] - 19.0, "y": CAMP[1] - 6.0, "yaw": 190.0, "variant": 0},
        {"id": "camp_toilet", "kind": "outhouse", "x": CAMP[0] + 21.0, "y": CAMP[1] + 17.0, "yaw": 215.0, "variant": 0},
    ]
    for o in out:
        o["x"], o["y"] = round(o["x"], 2), round(o["y"], 2)
    return out


def signs():
    """Boards and posts: {id, kind, x, y, yaw, text (a strings key)}."""
    fx, fy = ANCHORS["north_fumaroles"]
    return [
        {"id": "sign_gate", "kind": "board_reserve", "x": GATE[0] + 4.0, "y": GATE[1] + 1.5, "yaw": 250.0, "text": "north.sign.reserve"},
        {"id": "gate_barrier", "kind": "barrier", "x": GATE[0], "y": GATE[1], "yaw": 160.0, "text": ""},
        {"id": "sign_hot_s", "kind": "sign_hot_ground", "x": SPRING[0] - 26.0, "y": SPRING[1] + 9.0, "yaw": 0.0, "text": "north.sign.hot_ground"},
        {"id": "sign_hot_n", "kind": "sign_hot_ground", "x": CONE[0] + 62.0, "y": CONE[1] - 30.0, "yaw": 0.0, "text": "north.sign.hot_ground"},
        {"id": "sign_spring", "kind": "sign_post", "x": SPRING[0] + 6.5, "y": SPRING[1] - 5.0, "yaw": 200.0, "text": "north.sign.spring"},
        {"id": "sign_cone", "kind": "sign_post", "x": ANCHORS["north_saddle"][0] + 4.0, "y": ANCHORS["north_saddle"][1] + 3.0, "yaw": 300.0, "text": "north.sign.cone"},
        {"id": "sign_camp", "kind": "sign_post", "x": CAMP[0] - 24.0, "y": CAMP[1] - 10.0, "yaw": 180.0, "text": "north.sign.camp"},
    ]


def far_volcanoes():
    """The big volcanoes beyond the map (backdrop meshes, never walked on): {id, x, y, base z, height, radius (all
    metres), crater radius, snow line z, plume 0..1}."""
    return [
        {"id": "big", "x": -1500.0, "y": 9600.0, "base": 60.0, "height": 2850.0, "radius": 5200.0, "crater": 230.0,
         "snow": 1250.0, "plume": 0.0},
        {"id": "smoker", "x": -5200.0, "y": 7600.0, "base": 80.0, "height": 1950.0, "radius": 3600.0, "crater": 260.0,
         "snow": 1350.0, "plume": 1.0},
        {"id": "sea", "x": 3900.0, "y": 13500.0, "base": -43.0, "height": 1500.0, "radius": 3300.0, "crater": 140.0,
         "snow": 1150.0, "plume": 0.0},
    ]


def places():
    """Named places: {id, name (a strings key), x, y, yaw (where an arriving hero looks, Unreal degrees)}."""
    sf = snowfields()
    snow_at = (sf[0]["x"], sf[0]["y"] - sf[0]["r"] - 6.0) if sf else HIGH_CONE
    return [
        {"id": "north_river", "name": "place.north.river", "x": round(_crossing()[0][0], 1), "y": round(_crossing()[0][1] - 4.0, 1), "yaw": 90.0},
        {"id": "north_mouth", "name": "place.north.mouth", "x": round(R.mouth()[0] - 70.0, 1), "y": round(R.mouth()[1] + 40.0, 1), "yaw": 180.0},
        {"id": "north_beach", "name": "place.north.beach", "x": round(ravine_line(1, 0.02)[0], 1), "y": round(ravine_line(1, 0.02)[1], 1), "yaw": 0.0},
        {"id": "north_gate", "name": "place.north.gate", "x": GATE[0] + 3.0, "y": GATE[1] - 8.0, "yaw": 90.0},
        {"id": "north_hut", "name": "place.north.hut", "x": HUT[0] - 9.0, "y": HUT[1], "yaw": 0.0},
        {"id": "north_meadows", "name": "place.north.meadows", "x": 40.0, "y": 2760.0, "yaw": 100.0},
        {"id": "north_old_cone", "name": "place.north.old_cone", "x": OLD_CONE_TOP[0], "y": OLD_CONE_TOP[1], "yaw": 90.0},
        {"id": "north_camp", "name": "place.north.camp", "x": CAMP[0] - 6.0, "y": CAMP[1] - 5.0, "yaw": 45.0},
        {"id": "north_spring", "name": "place.north.spring", "x": SPRING[0] + 6.0, "y": SPRING[1] - 6.0, "yaw": 180.0},
        {"id": "north_fumaroles", "name": "place.north.fumaroles", "x": FUMAROLES_C[0] + 70.0, "y": FUMAROLES_C[1] + 4.0, "yaw": 180.0},
        {"id": "north_crater", "name": "place.north.crater", "x": CONE[0] + 22.0, "y": CONE[1] - 8.0, "yaw": 160.0},
        {"id": "north_lava", "name": "place.north.lava", "x": -190.0, "y": 3606.0, "yaw": 20.0},
        {"id": "north_snowfield", "name": "place.north.snowfield", "x": round(snow_at[0], 1), "y": round(snow_at[1], 1), "yaw": 90.0},
        {"id": "north_saddle", "name": "place.north.saddle", "x": -455.0, "y": 3345.0, "yaw": 0.0},
        {"id": "north_rim", "name": "place.north.rim", "x": HIGH_RIM[0], "y": HIGH_RIM[1], "yaw": 250.0},
    ]


def build():
    return {
        "frame": "map metres (docs/world_map.md): x west, y north; heights from the built ground (terrain.ground_z)",
        "places": places(),
        "hut": {"x": HUT[0], "y": HUT[1], "yaw": HUT_YAW},
        "camp": camp(),
        "signs": signs(),
        "fumaroles": fumaroles(),
        "spring": {"x": SPRING[0], "y": SPRING[1], "r": SPRING_R, "seats": spring_seats(),
                   "surface_z": round(_pad_z(*SPRING) - 0.15, 2)},
        "river": river(),
        "things": things(),
        "cones": [{"id": "cone", "x": CONE[0], "y": CONE[1]}, {"id": "high", "x": HIGH_CONE[0], "y": HIGH_CONE[1]},
                  {"id": "old", "x": OLD_CONE[0], "y": OLD_CONE[1]}, {"id": "small", "x": SMALL_CONE[0], "y": SMALL_CONE[1]}],
        "snowfields": snowfields(),
        "lava_vent": list(LAVA_VENT),
        "far_volcanoes": far_volcanoes(),
    }


def write():
    data = build()
    for path, obj in ((OUT, data),
                      (OUT_TELEPORTS, {"teleports": [{"id": p["id"], "group": "north", "name": "dev.tp." + p["id"],
                                                      "x": p["x"], "y": p["y"], "yaw": p["yaw"]} for p in data["places"]]})):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w") as f:
            json.dump(obj, f, indent=1, ensure_ascii=False)
            f.write("\n")
    return data




# --- people (the ranger and the campers: tools/people_map.py build_north -> people_places.json, docs/north.md "People")

HUT_FLOOR = 0.35                # the hut's floor over the ground at its pad (a log hut on a sill, a step up)


def people_spots():
    """Named spots for the North's people, map metres (x, y) with an Unreal yaw (the way a seated person faces, a
    standing one looks; a bed: head to foot). A proposal of where things stand until blender/export/north/manifest.json
    has the hut's furniture and the benches' seats (people_map.py prefers those when it finds them). Pure data.

    hut       door (the porch point outside it), inside (the way in), floor (m over the ground), slots: the bunk, the
              chair at the table (the radio), the stool by the stove, the stove spot
    porch     the bench against the hut's front wall (two seats)
    gate      four standing spots at the barrier, looking down the track and into the reserve
    weather   the weather post (a screen and a rain gauge) south of the hut
    fire      the log benches round the fire ring: two seats a log, facing the fire
    table     the camp table's benches: two seats a side, facing the table
    spring    the bench on the hot spring's deck, facing the pool
    patrol    the ranger's round in order: gate -> camp -> spring -> camp -> gate, every ~90 m along the trail's anchors
    walk      a walk about the meadows (the camp's hollow, the meadow's brow, the spring, the valley's mouth, the snow)
    field     where the geology students work: the fresh lava, the snowfields' feet, the valley's mouth
    All of it is offsets from the named places (HUT, GATE, CAMP, SPRING, FUMAROLES_C, CONE, ANCHORS), so it follows
    the land when they move.
    view      where the photographer waits for the light on the Cone
    tents     camp tent id -> {door (outside it), bed (inside), mat (a seat inside), yaw, kind}
    The river and the brow (river_spots() below):
    bridges   the ranger's morning round to the footbridges in order: down the track from the gate to the crossing's north
              end, the north footbridge's end, the bar by the main channel, and back up (out and back like patrol)
    bank      where the ranger sits at the river in the evening: a drift log on the bar by the north channel (log_bench)
    brow      the brow south of the hut: standing, looking over the valley to the crossing
    pool      the hot spring's seats in the water (spring_seats(): on the ledge, facing the middle)
    overlook  the campers' viewpoint over the river from the brow west of the gate, down the valley to the mouth
    """
    def turn(c, yaw, u, v):
        a = math.radians(yaw)
        return (c[0] + u * math.cos(a) - v * math.sin(a), c[1] + u * math.sin(a) + v * math.cos(a))

    def hut(u, v):
        return turn(HUT, HUT_YAW, u, v)

    def r(p):
        return [round(p[0], 2), round(p[1], 2)]

    def look_at(p, q):
        return round(math.degrees(math.atan2(q[1] - p[1], q[0] - p[0])), 1)

    # the hut, local u along its front (west), v to its left: the door in the front wall, the bunk along the back-left
    # wall, the table under the left window with the radio on it, the stove in the back-right corner
    hy = HUT_YAW
    hut_slots = [
        ("bed", "bunk", hut(-1.75, 0.65), hy - 90.0, 0.45, hut(-0.95, 0.65)),
        ("kitchen_seat", "table", hut(0.25, 0.75), hy + 90.0, 0.45, hut(0.25, 0.3)),
        ("armchair", "stool", hut(-0.55, -0.85), hy + 200.0, 0.42, hut(-0.1, -0.6)),
        ("stove", "stove", hut(-1.0, -0.55), hy - 150.0, 0.0, hut(-1.0, -0.55)),
    ]
    out = {
        "hut": {"door": r(hut(3.3, -0.6)), "inside": [r(hut(2.3, -0.6)), r(hut(1.4, -0.6)), r(hut(0.5, -0.2))],
                "floor": HUT_FLOOR,
                "slots": [{"kind": k, "tag": t, "x": r(p)[0], "y": r(p)[1], "yaw": round(y, 1), "height": h, "approach": r(a)}
                          for k, t, p, y, h, a in hut_slots]},
        "porch": [{"x": r(hut(2.95, v))[0], "y": r(hut(2.95, v))[1], "yaw": hy} for v in (0.55, 1.15)],
        "gate": [
            {"x": GATE[0] + 2.5, "y": GATE[1] - 2.0, "yaw": -90.0},      # on the track, looking down it to the town
            {"x": GATE[0] - 3.0, "y": GATE[1] - 1.0, "yaw": -60.0},
            {"x": GATE[0] + 5.5, "y": GATE[1] + 0.5, "yaw": -120.0},     # by the reserve's board
            {"x": GATE[0] + 1.0, "y": GATE[1] + 6.0, "yaw": 90.0},       # inside, looking up the track into the reserve
        ],
        "weather": [{"x": r(hut(-4.0, -10.0))[0], "y": r(hut(-4.0, -10.0))[1], "yaw": hy - 90.0}],
    }
    things = camp()
    fire = []
    for o in things:
        if o["kind"] == "log_bench":
            a = math.radians(o["yaw"] - 180.0)          # from the fire out to the log
            for s in (-0.45, 0.45):
                fire.append({"x": round(o["x"] - s * math.sin(a), 2), "y": round(o["y"] + s * math.cos(a), 2),
                             "yaw": round(o["yaw"], 1), "log": o["id"]})
    out["fire"] = fire
    t = next(o for o in things if o["kind"] == "camp_table")
    table = []
    for side in (-1.0, 1.0):
        for along in (-0.5, 0.5):
            p = turn((t["x"], t["y"]), t["yaw"], side * 0.75, along)
            table.append({"x": round(p[0], 2), "y": round(p[1], 2), "yaw": round(t["yaw"] + (180.0 if side > 0 else 0.0), 1)})
    out["table"] = table
    out["spring"] = [{"x": round(SPRING[0] + k, 2), "y": round(SPRING[1] - 4.3, 2), "yaw": 90.0} for k in (-0.55, 0.0, 0.55)]
    names = [n for n in ("north_gate", "north_meadow", "north_camp", "north_spring") if n in ANCHORS]
    pts = []
    for p, q in zip([ANCHORS[n] for n in names], [ANCHORS[n] for n in names[1:]]):
        n = max(1, int(round(math.hypot(q[0] - p[0], q[1] - p[1]) / 90.0)))
        pts += [(p[0] + (q[0] - p[0]) * k / n, p[1] + (q[1] - p[1]) * k / n) for k in range(n)]
    pts.append(ANCHORS["north_spring"])
    loop = pts + pts[-2::-1]
    out["patrol"] = [{"x": round(p[0], 2), "y": round(p[1], 2),
                      "yaw": look_at(p, loop[i + 1] if i + 1 < len(loop) else loop[i - 1])} for i, p in enumerate(loop)]
    def lerp(p, q, t):
        return (p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t)

    def spot(p, yaw=None, at=None):
        return {"x": round(p[0], 2), "y": round(p[1], 2), "yaw": look_at(p, at) if at else round(yaw, 1)}

    # the snowfields' south feet, largest first: the DEM land's snowfields() or the older hand-placed SNOWFIELDS
    feet = []
    try:
        if callable(globals().get("snowfields")):
            feet = [(f["x"], f["y"] - f["r"] - 8.0) for f in snowfields()[:3]]
        else:
            feet = [(f[0], f[1] - f[3] - 10.0) for f in sorted(globals().get("SNOWFIELDS", []), key=lambda f: -f[2] * f[3])[:3]]
    except Exception:       # the land's data (LFS) is missing: the students keep to the lava and the valley
        feet = []
    feet = [f for f in feet if math.hypot(f[0] - CAMP[0], f[1] - CAMP[1]) < 900.0]
    mouth = (FUMAROLES_C[0] + FUMAROLES_R[0] + 25.0, FUMAROLES_C[1] - FUMAROLES_R[1] - 20.0)    # beside the hot ground
    camp_a, spring_a = ANCHORS["north_camp"], ANCHORS["north_spring"]
    meadow = ANCHORS.get("north_meadow", lerp(GATE, CAMP, 0.5))
    out["walk"] = [
        spot((CAMP[0] - 40.0, CAMP[1] + 35.0), 120.0),
        spot((CAMP[0] + 55.0, CAMP[1] - 30.0), 0.0),                   # the meadow's brow over the sea
        spot((meadow[0] - 15.0, meadow[1]), 90.0),
        spot(lerp(camp_a, spring_a, 0.5), at=CONE),
        spot((SPRING[0] + 30.0, SPRING[1] - 25.0), 135.0),
        spot(mouth, at=FUMAROLES_C),
    ] + [spot(f, 90.0) for f in feet[:2]] + [spot(ANCHORS[n], at=CONE) for n in ("north_saddle",) if n in ANCHORS]
    # the geology students: the fresh lava (its anchor on the DEM land, else the hand-drawn flow's south edge), the
    # snowfields' feet, the valley's mouth
    if "north_lava" in ANCHORS:
        c = ANCHORS["north_lava"]
        lava_spots = [(c[0], c[1] - 12.0), (c[0] + 45.0, c[1] - 20.0), (c[0] - 40.0, c[1] - 8.0)]
    else:
        lava_spots = [(q[0], q[1] - 55.0) for q in globals().get("LAVA", [])[3:8:2]]
    out["field"] = ([spot(q, 90.0) for q in lava_spots] + [spot(f, 90.0) for f in feet]
                    + [spot((mouth[0] + 20.0, mouth[1] - 6.0), at=FUMAROLES_C)])
    views = [(CAMP[0] - 15.0, CAMP[1] + 30.0), (SPRING[0] + 25.0, SPRING[1] + 35.0), lerp(camp_a, spring_a, 0.3)]
    out["view"] = [spot(q, at=CONE) for q in views]
    tents = {}
    for o in things:
        if o["kind"].startswith("tent_"):
            c = (o["x"], o["y"])
            tents[o["id"]] = {"door": r(turn(c, o["yaw"], 1.6, 0.0)), "bed": r(turn(c, o["yaw"], -0.3, 0.0)),
                              "mat": r(turn(c, o["yaw"], 0.5, 0.0)), "yaw": o["yaw"], "kind": o["kind"]}
    out["tents"] = tents
    out.update(river_spots())
    return out


BRIDGE_DECK = {0: 16.0, 1: 21.0, 2: 31.0}      # log_bridge variants' deck lengths, m (docs/north.md "Footbridges")
RIVER_LOG = (9.0, 0.5)                          # the bank's drift log: m west of the trail, m north of the north bridge's end


def river_spots():
    """The people's spots by the river and on the brow (people_spots' bridges, bank, brow, pool, overlook): offsets from
    GATE, HUT, the crossing (_crossing()), the footbridges (things()), the mouth and spring_seats(), so they follow the land.
    Kept near the crossing: the furthest is the bar by the main channel, ~410 m south of the gate."""
    def look_at(p, q):
        return round(math.degrees(math.atan2(q[1] - p[1], q[0] - p[0])), 1)

    def spot(p, yaw=None, at=None):
        return {"x": round(p[0], 2), "y": round(p[1], 2), "yaw": look_at(p, at) if at else round(yaw, 1)}

    north_end = _crossing()[1]
    bridges = sorted(_bridges(), key=lambda b: -b["y"])                 # north first
    out = {}
    # the round: the gate, down the track's line every ~90 m, the crossing's north end, each bridge's north end (the
    # northernmost and the main channel's, the longest span), a pause at each; back the same way
    top = (GATE[0] - 3.0, GATE[1] - 9.0)
    n = max(1, int(round(math.hypot(north_end[0] - top[0], north_end[1] - top[1]) / 90.0)))
    pts = [(top[0] + (north_end[0] - top[0]) * k / n, top[1] + (north_end[1] - top[1]) * k / n) for k in range(n)]
    track = set(pts[1:])                                              # people_map snaps these onto the routed track
    pts.append((north_end[0], north_end[1] - 3.0))
    ends = []
    for b in [bridges[0], max(bridges, key=lambda b: b["span"])] if bridges else []:
        e = (b["x"] + 2.0, b["y"] + BRIDGE_DECK.get(b["variant"], 16.0) / 2.0 + 2.5)     # beside the ramp's toe, off the deck
        if e not in ends:
            ends.append(e)
            pts.append(e)
    loop = pts + pts[-2::-1]
    rnd = []
    for i, p in enumerate(loop):
        if p in ends:                                                 # at a bridge: looking along its deck
            rnd.append(spot(p, -90.0))
        else:
            rnd.append(spot(p, at=loop[i + 1] if i + 1 < len(loop) else loop[i - 1]))
        if p in track:
            rnd[-1]["track"] = 1
    out["bridges"] = rnd
    # the evening seat: a drift log on the bar north of the north channel's bridge, facing the water
    if bridges:
        e = (bridges[0]["x"] + RIVER_LOG[0], bridges[0]["y"] + BRIDGE_DECK.get(bridges[0]["variant"], 16.0) / 2.0 + RIVER_LOG[1])
        out["bank"] = [spot(e, -100.0)]
    else:
        out["bank"] = [spot((north_end[0] + RIVER_LOG[0], north_end[1] - 10.0), -90.0)]
    # the brow: where the shelf ends south of the hut, ~120 m from it, over the drop to the river
    cross = ((north_end[0] + _crossing()[0][0]) / 2.0, (north_end[1] + _crossing()[0][1]) / 2.0)
    out["brow"] = [spot((HUT[0] - 12.0, HUT[1] - 128.0), at=cross), spot((HUT[0] - 32.0, HUT[1] - 122.0), at=cross)]
    # in the hot spring: its seats, on the underwater ledge (spring_seats), facing the middle
    out["pool"] = [dict(s) for s in spring_seats()]
    # the overlook: the brow's edge west of the gate, down the river's valley to its mouth and the sea
    m = R.mouth()
    out["overlook"] = [spot((GATE[0] - 150.0, GATE[1] - 67.0), at=m), spot((GATE[0] - 162.0, GATE[1] - 69.0), at=m)]
    return out


if __name__ == "__main__":
    d = write()
    print("north: %d places, %d fumaroles, %d camp things, %d signs -> %s" %
          (len(d["places"]), len(d["fumaroles"]), len(d["camp"]), len(d["signs"]), os.path.normpath(OUT)))
