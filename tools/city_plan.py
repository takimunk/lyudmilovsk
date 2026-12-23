"""The town of Lyudmilovsk: its urban plan (docs/city_plan.md). Pure Python, no bpy or unreal.

The town runs along the beach and climbs inland in big concrete terraces (Japanese hillside style): a
promenade over the beach, the lower town on the Academgorodok's level, then four terraces ~7 m apart, each
held by a retaining wall with flats built into it (windows that light up at night) and stairs along its face.

Everything here is in tools/world_map.py's frame (metres; X west = toward the sea, Y north, Z up). The plan is
laid out in the "terrace frame" (s, y): s = metres inland from the high-water line at that Y (world_map.inland),
y = map Y. A wall is a line s = wall_s(y); the terraces are the bands between walls.

  python3 tools/city_plan.py            # writes unreal/Lyudmilovsk/Content/City/city_plan.json
  python3 tools/city_plan.py --plot plan.png

Other threads read city_plan.json (plots for the buildings, spots for the life and the holidays, stairs and
wall dwellings for walking and lit windows). Ids are stable: change a plot's place freely, never reuse an id.
"""
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import world_map as W  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "unreal", "Lyudmilovsk", "Content", "City", "city_plan.json")

# --- the terraces ------------------------------------------------------------------------------------------

# The town's extent along the coast; the terraces fade into the land around them over CITY_FADE metres past it.
CITY_Y0, CITY_Y1 = 380.0, 1450.0
CITY_FADE = 45.0

# (id, name ru, name en, ground z). T1 is the Academgorodok's level (world_map.academ_z, -36.16): it stands on it.
TERRACES = [
    ("T0", "Набережная", "Embankment", -39.5),
    ("T1", "Нижний город", "Lower town", -36.2),
    ("T2", "Вторая терраса", "Second terrace", -29.0),
    ("T3", "Третья терраса", "Third terrace", -22.0),
    ("T4", "Четвёртая терраса", "Fourth terrace", -15.0),
    ("T5", "Верхняя терраса", "Upper terrace", -8.0),
]
# The upper terrace runs on inland, level, until the land's own ridge rises over it (a smooth max, HILL_SOFT metres).
HILL_SOFT = 1.5
# The town's hook on the ground stops this far inland of W5's face (past it, the natural land).
INLAND_END = 700.0
# world_map.keep_flat keeps the exact height this far past W5's block (the upper terrace's plots), then fades in 60 m
TOP_KEEP = 300.0

# The walls: W1 holds the lower town over the promenade, W2..W5 the terraces. (y, s) control points; between
# y 700 and 820 the walls swing seaward round the Academgorodok (its ground is T1, up to s ~540), so north of it
# the terraces come closer to the sea. The promenade's seawall to the beach is at s = SEAWALL_S.
SEAWALL_S = W.BEACH_W                 # 25: the beach's top
WALLS = [
    ("W1", [(300, 70.0), (1500, 70.0)]),
    ("W2", [(300, 560.0), (700, 560.0), (820, 330.0), (1500, 330.0)]),
    ("W3", [(300, 710.0), (700, 710.0), (820, 480.0), (1500, 480.0)]),
    ("W4", [(300, 860.0), (700, 860.0), (820, 680.0), (1500, 680.0)]),
    ("W5", [(300, 1010.0), (700, 1010.0), (820, 830.0), (1500, 830.0)]),
]
RAMP_START = 1.1     # the ramp starts this far behind the face: the landscape's 1 m cells that touch the face stay
                     # level with the lower terrace (none of them lifts the ground in front of the wall or under its lane)
WALL_RAMP = 6.0      # the landscape climbs from the lower terrace to the upper over this many metres behind the
                     # wall's face; the wall block (WALL_DEPTH deep) hides it
WALL_DEPTH = 8.0
# W1 (3.3 m) holds the promenade's shop units: a room 6 m deep behind each unit's face (blender/city/buildings/
# promenade_unit.py). Its landscape stays level with the promenade under the rooms and steps up to T1 just behind them
# (the 1 m landscape grid, tilted up to ~8 deg to the face, needs ~1.2 m either side), and its block is deeper so the
# step stays hidden under the block's top (docs/city_plan.md "Promenade units").
W1_RAMP_START = 7.9
W1_RAMP = 0.4
W1_DEPTH = 9.5


# Open wall flats (docs/wall_flats.md): ten of the 520 flats in W2..W5 have their rooms built behind the face
# (blender/city/buildings/wall_flat.py, one variant per home; the resident is the townsperson who lives at that door in
# Content/PeopleData/townsfolk.json). Dwelling id -> variant. All on the walls' straight runs (south of Y 700, north of
# 820): on the bend a wall's s runs askew of its bays, and the pocket below is cut in the bay's own frame.
WALL_FLATS = {
    "W2-D025": "clocks", "W2-D090": "bosun", "W2-D100": "doctor",
    "W3-D016": "toys", "W3-D074": "photo", "W3-D103": "fisher",
    "W4-D034": "writer", "W4-D066": "piano",
    "W5-D013": "coder", "W5-D068": "keeper",
}
# The pocket under an open flat: the landscape stays at the lower terrace for FLAT_RAMP_START behind the face and steps
# up to the upper one over FLAT_RAMP (like W1's units; the block stays WALL_DEPTH deep, so the step ends 1.2 m before
# its back and the room's back wall stands 1.2 m before the step: the landscape's 1 m cells). Sideways it reaches
# FLAT_POCKET_HALF from the bay's middle (1.05 m into the neighbours' blocks) and fades out over FLAT_POCKET_FADE.
FLAT_RAMP_START = 6.4
FLAT_RAMP = 0.4
FLAT_POCKET_HALF = 4.8
FLAT_POCKET_FADE = 0.4
_POCKETS = None


def flat_pockets():
    """[(mid x, mid y, along x, along y, lower z, upper z)] of the open wall flats' bays (the inland normal is
    (-along y, along x))."""
    global _POCKETS
    if _POCKETS is None:
        _POCKETS = []                                  # wall_bays never asks for the ground: no way back in here
        out = []
        for i in range(1, len(WALLS)):
            for b in wall_bays(i):
                if _bay_flat(i, b):
                    ax, ay = b["p1"][0] - b["p0"][0], b["p1"][1] - b["p0"][1]
                    l = math.hypot(ax, ay) or 1.0
                    out.append((b["mid"][0], b["mid"][1], ax / l, ay / l, b["lower"], b["upper"]))
        _POCKETS = out
    return _POCKETS


def _bay_flat(i, b):
    """The open flat's variant of bay b of wall i (the dwellings are numbered along the wall: wall_dwellings)."""
    if b["kind"] != "dwelling":
        return None
    if "dwelling" not in b:
        n = 0
        for q in wall_bays(i):
            if q["kind"] == "dwelling":
                n += 1
                q["dwelling"] = "%s-D%03d" % (q["wall"], n)
    return WALL_FLATS.get(b["dwelling"])


def wall_depth(i):
    """Depth of wall i's concrete block behind its face (0 = W1)."""
    return W1_DEPTH if i == 0 else WALL_DEPTH


def _lin(pts, y):
    """Piecewise linear with smoothstep corners (walls are straight runs with gentle bends)."""
    if y <= pts[0][0]:
        return pts[0][1]
    for (y0, s0), (y1, s1) in zip(pts, pts[1:]):
        if y <= y1:
            t = (y - y0) / (y1 - y0)
            t = t * t * (3 - 2 * t)
            return s0 + (s1 - s0) * t
    return pts[-1][1]


def wall_s(i, y):
    """s of wall i's face (0 = W1) at map Y."""
    return _lin(WALLS[i][1], y)


def city_mask(y):
    """1 inside the town's Y extent, fading to 0 over CITY_FADE past it."""
    d = max(CITY_Y0 - y, y - CITY_Y1, 0.0)
    t = min(1.0, d / CITY_FADE)
    return 1.0 - t * t * (3 - 2 * t)


def terrace_at(x, y):
    """Index into TERRACES of the terrace under (x, y) (ignoring the fade at the town's ends); -1 = beach/sea."""
    s = W.inland(x, y)
    if s < SEAWALL_S:
        return -1
    k = 0
    for i in range(len(WALLS)):
        if s >= wall_s(i, y):
            k = i + 1
    return k


def terrace_z(x, y):
    """The town's ground at (x, y) before the fade: the terraces with their ramps behind each wall, None on the
    beach and the sea."""
    s = W.inland(x, y)
    if s < SEAWALL_S:
        return None
    z = TERRACES[0][3]
    if s < SEAWALL_S + 1.5:                         # the seawall's top edge
        z = TERRACES[0][3]
    for i in range(len(WALLS)):
        ws = wall_s(i, y)
        t = (s - ws - (W1_RAMP_START if i == 0 else RAMP_START)) / (W1_RAMP if i == 0 else WALL_RAMP)
        if t <= 0.0:
            break
        t = min(1.0, t)
        z = TERRACES[i][3] + (TERRACES[i + 1][3] - TERRACES[i][3]) * t
    for mx, my, ax, ay, lower, upper in flat_pockets():
        dy = y - my
        if dy > 9.0 or dy < -9.0:
            continue
        dx = x - mx
        v = -dx * ay + dy * ax                         # metres behind the face
        if v <= 0.0 or v >= FLAT_RAMP_START + FLAT_RAMP:
            continue
        f = (FLAT_POCKET_HALF + FLAT_POCKET_FADE - abs(dx * ax + dy * ay)) / FLAT_POCKET_FADE
        if f <= 0.0:
            continue
        zp = lower + (upper - lower) * max(0.0, (v - FLAT_RAMP_START) / FLAT_RAMP)
        if zp < z:
            z += (zp - z) * min(1.0, f)
    return z


def height(x, y, natural):
    """The ground with the town: the terraces inside the town (blended into the natural land past its ends and
    never under the land's own hills), the natural macro shape elsewhere. natural = world_map's own height there."""
    m = city_mask(y)
    if m <= 0.0:
        return natural
    s = W.inland(x, y)
    if s < SEAWALL_S - 0.5:
        return natural
    z = terrace_z(x, y)
    if z is None:
        return natural
    s5 = wall_s(len(WALLS) - 1, y) + WALL_DEPTH
    if s > s5:
        # behind W5: the land's own ridge and hills rise over the upper terrace, smoothly (no step anywhere), and far
        # inland the town lets go of the ground altogether
        k = HILL_SOFT
        hi, lo = max(z, natural), min(z, natural)
        z = hi + k * math.log1p(math.exp((lo - hi) / k))
        z = natural + (z - natural) * (1.0 - _smoothstep((s - s5 - INLAND_END + 150.0) / 150.0))
    return natural + (z - natural) * m


_smoothstep = W._smooth


TREE_FRONT = 12.0      # the street trees stand this far in front of a wall's face
TREE_CHUNK = 60.0


def tree_strips():
    """Forest strips (x, y, half x, half y, min z, max z) for the street trees: one along the lower terrace in front of
    W2..W5 and one on top of W5, in 60 m pieces, leaving out the Cascade's bend (the walls run diagonally there)."""
    out = []
    for i in range(1, len(WALLS) + 1):
        y = CITY_Y0 + 15.0
        while y + TREE_CHUNK <= CITY_Y1 - 10.0:
            yc = y + TREE_CHUNK / 2
            y += TREE_CHUNK
            if 680.0 < yc < 840.0:
                continue
            if i < len(WALLS):
                sc = wall_s(i, yc) - TREE_FRONT
                z = TERRACES[i][3]
            else:
                sc = wall_s(len(WALLS) - 1, yc) + WALL_DEPTH + 15.0
                z = TERRACES[-1][3]
            x, _ = to_map(sc, yc)
            out.append((x, yc, 3.0, TREE_CHUNK / 2, z - 1.0, z + 1.5))
    return out


def tree_free(x, y):
    """True where the town's street trees must not stand: plots, grand stairs, the square."""
    if city_mask(y) <= 0.0:
        return False
    s = W.inland(x, y)
    for p in plots():
        if abs(p["s"] - s) < p["d"] / 2 + 5.0 and abs(p["y_along"] - y) < p["w"] / 2 + 5.0:
            return True
    # the grand stairs' lanes only on the terraces (not across the forests inland)
    if wall_s(1, y) - 15.0 < s < wall_s(len(WALLS) - 1, y) + WALL_DEPTH + 25.0:
        for gy in GRAND_Y:
            if abs(y - gy) < 12.0:
                return True
    return False


def to_map(s, y):
    return (W.shore_x(y) - s, y)


def seaward_yaw(y):
    """Unreal yaw (degrees) of a front facing the sea at Y: map +X is yaw 0, +Y is 90 (map X, Y are Unreal's)."""
    e = 1.0
    dx = (W.shore_x(y + e) - W.shore_x(y - e)) / (2 * e)     # along the coast: (dx, 1)
    # seaward normal of the along vector (dx, 1): (1, -dx)
    return round(math.degrees(math.atan2(-dx, 1.0)), 1)


def wall_yaw(i, y):
    """Yaw of wall i's face (facing seaward / down the terraces) at Y, following its bends."""
    e = 2.0
    x0, y0 = to_map(wall_s(i, y - e), y - e)
    x1, y1 = to_map(wall_s(i, y + e), y + e)
    ax, ay = x1 - x0, y1 - y0                       # along the wall, northward
    return round(math.degrees(math.atan2(-ax, ay)), 1)   # (ay, -ax): the normal on the sea side


# --- plots, spots, stairs ----------------------------------------------------------------------------------

# Building types (the buildings thread's catalog, blender/city/): key -> (ru, en, reference it is after).
BUILDING_TYPES = {
    "serpentine_slab": ("Змеевик", "Serpentine slab", "Brazilian modernism: a long curved slab on pilotis with brise-soleil following the contour (after Reidy's Pedregulho, Rio, 1947)"),
    "wave_tower": ("Волна", "Wave tower", "Brazilian modernism: a tall slab with wavy horizontal brise-soleil (after Niemeyer's Copan, São Paulo, 1966)"),
    "capsule_tower": ("Капсульная башня", "Capsule tower", "Japanese metabolism: capsule flats plugged onto two cores (after Kurokawa's Nakagin, Tokyo, 1972)"),
    "twin_cylinder_house": ("Дом-цилиндр", "Twin-cylinder house", "Constructivism: two interlocking cylinders with hexagonal windows (after Melnikov's house, Moscow, 1929)"),
    "commune_slab": ("Дом-коммуна", "Commune slab", "Constructivism: a slab on pilotis with ribbon windows and a roof garden (after Narkomfin, Moscow, 1930)"),
    "stacked_beam_tower": ("Дом-мост", "Stacked-beam tower", "Brutalism: crossed horizontal bars on cores over the slope (after Tbilisi's Ministry of Highways, 1975)"),
    "workers_club": ("Дом культуры", "Workers' club", "Constructivism: cantilevered halls over the street (after Melnikov's Rusakov Club, Moscow, 1928)"),
    "shell_market": ("Рынок-зонтики", "Shell market hall", "Hyperbolic-paraboloid concrete umbrellas (after Candela's market halls, Mexico)"),
    "culture_block": ("Спорт и культура", "Culture block", "Concrete towers with irregular window holes and sky bridges (after Bo Bardi's SESC Pompéia, São Paulo, 1982)"),
    "terrace_riser_housing": ("Ступенчатый дом", "Stepped riser housing", "Japanese hillside housing stepping up a terrace riser (after Rokko Housing, Kobe, Ando, 1983)"),
    "amber_pavilion": ("Янтарь", "Amber pavilion", "The restaurant thread's round glass pavilion under a concrete disc roof"),
    "hyperboloid_tower": ("Башня-гиперболоид", "Hyperboloid tower", "A steel lattice hyperboloid, the pier's lighthouse and water tank (after Shukhov's towers, 1896-1922)"),
    "wave_canopy": ("Марки́за", "Wave canopy", "A long free-form concrete canopy on thin columns over the fair (after Niemeyer's Marquise, Ibirapuera, 1954)"),
    "cube_houses": ("Кубические дома", "Cube houses", "Cubes tilted 45 degrees on hexagonal pylons, a row over a footpath (after Blom's Kubuswoningen, Rotterdam, 1984)"),
    "round_sanatorium": ("Санаторий-кольцо", "Round sanatorium", "A ring of cantilevered concrete cells round a courtyard (after Druzhba sanatorium, Yalta, 1985)"),
    "unite_block": ("Жилая единица", "Unité block", "A long brutalist slab on pilotis with a street of shops halfway up and a roof terrace (after Le Corbusier's Unité, Marseille, 1952)"),
    "stacked_boxes": ("Дом-кубики", "Stacked boxes", "Prefab boxes stacked in a terraced heap with roof gardens (after Safdie's Habitat 67, Montreal, 1967)"),
    "saucer_pavilion": ("Тарелка", "Saucer pavilion", "A round concrete saucer on a ring of legs (after Kyiv's Lybid 'flying saucer', 1971)"),
    "bus_stop_kiosk": ("Остановка-скульптура", "Sculptural kiosk", "Small concrete shelters and kiosks in wild shapes (after Soviet bus stops, 1960s-80s)"),
    "lifeguard_tower": ("Спасательная вышка", "Lifeguard tower", "A tall concrete lifeguard tower with a cabin on top"),
    "tidal_pool": ("Приливные бассейны", "Tidal pools", "Concrete sea pools set in the beach that fill at high water (after Siza's Leça pools, 1966)"),
    "department_store": ("Универмаг", "Department store", "Glazed shop floors under a mosaic upper facade and a roof sign (Soviet univermag)"),
    "school": ("Школа", "School", "A low modernist school with a courtyard and sports ground"),
    "clinic": ("Поликлиника", "Clinic", "A small two-storey modernist clinic"),
    "cobogo_house": ("Дом с кобогó", "Cobogó house", "Brazilian modernism: a low block behind a screen of cobogó breeze blocks (after Lucio Costa's Parque Guinle, Rio, 1948-54)"),
    "capsule_cluster": ("Капсульный куст", "Capsule cluster", "Japanese metabolism: capsule flats plugged onto three short cores (after Kurokawa's Nakagin and Takara Beautilion, 1970-72)"),
    "origami_row": ("Дома-оригами", "Origami row", "Terrace houses under folded concrete roof plates (after the folded-plate modernism of the 1950s-60s)"),
    "pilotis_curve_slab": ("Изогнутый дом на ножках", "Curved pilotis slab", "Brazilian modernism: a curved slab on V-shaped pilotis with brise-soleil (after Niemeyer's Interbau block, Berlin, 1957, and his Rio housing)"),
    "ribbon_corner_block": ("Угловой дом", "Ribbon corner block", "Constructivism: ribbon windows wrapping a corner and a glazed stair drum (after the 1920s-30s workers' housing of Moscow and Leningrad)"),
    "cog_club": ("Клуб-шестерня", "Cog club", "Constructivism: a workers' club with a glazed drum and cantilevered halls in a gear-like plan (after Golosov's Zuev Club, Moscow, 1928, and Melnikov's clubs)"),
    "capsule_library": ("Библиотека-капсула", "Capsule library", "Japanese metabolism: reading-room capsules plugged round a concrete core (after Kurokawa's capsules and Kikutake's Miyakonojo Civic Hall, 1966)"),
    "shell_chapel_hall": ("Дом собраний под сводами", "Shell vault hall", "Brazilian modernism: a community hall under a row of thin concrete vaults (after Niemeyer's São Francisco de Assis, Pampulha, 1943)"),
    "far_light": ("Маяк на скале", "Rock lighthouse", "A bare granite skerry far out at sea with a banded lighthouse tower, the keeper's hut and a jetty: the Far Light, where the cruise lands; the whole island is one building of the pipeline"),
    "motor_ship": ("Теплоход", "Motor ship", "A 62 m coastal passenger motor ship of the 1960s (after the Soviet project 543 «Алупка» type): the cruise ship «Полдень», built as a furnished building standing at the cruise stage far out at sea"),
    "plain_block": ("Дом", "Plain block", "An ordinary 4-5 storey house (filler; the buildings thread may swap it for any type)"),
}


# Staff hints for the life thread: kind -> [(role, count, hours, days)].
STAFF = {
    "restaurant": [("cook", 2, [11, 23], "mon-sun"), ("waiter", 3, [11, 23], "mon-sun"), ("manager", 1, [10, 22], "tue-sun")],
    "cafe": [("barista", 2, [8, 21], "mon-sun"), ("cook", 1, [9, 18], "mon-sat")],
    "market": [("seller", 8, [7, 18], "mon-sun"), ("butcher", 1, [7, 15], "tue-sun"), ("fishmonger", 2, [6, 14], "mon-sat")],
    "shop": [("seller", 4, [9, 20], "mon-sat"), ("cashier", 2, [9, 20], "mon-sun")],
    "kiosk": [("seller", 1, [8, 22], "mon-sun")],
    "school": [("teacher", 8, [8, 15], "mon-fri"), ("director", 1, [8, 16], "mon-fri"), ("janitor", 1, [6, 18], "mon-sat")],
    "clinic": [("doctor", 3, [8, 17], "mon-fri"), ("nurse", 3, [8, 20], "mon-sat")],
    "club": [("projectionist", 1, [15, 23], "mon-sun"), ("dance_teacher", 1, [17, 21], "tue-sat"), ("clerk", 1, [12, 21], "mon-sun")],
    "culture": [("coach", 3, [7, 21], "mon-sat"), ("lifeguard", 2, [7, 21], "mon-sun"), ("cashier", 1, [7, 21], "mon-sun")],
    "hotel": [("receptionist", 2, [0, 24], "mon-sun"), ("doctor", 1, [9, 17], "mon-fri"), ("cleaner", 3, [8, 16], "mon-sat")],
    "office": [("clerk", 12, [9, 18], "mon-fri"), ("guard", 1, [18, 9], "mon-sun")],
    "lifeguard": [("lifeguard", 1, [10, 19], "mon-sun")],
    "fair": [("carousel_operator", 2, [12, 22], "fri-sun"), ("vendor", 6, [11, 22], "fri-sun")],
    "pier": [("lighthouse_keeper", 1, [18, 7], "mon-sun")],
    "library": [("librarian", 2, [10, 20], "tue-sun"), ("cleaner", 1, [7, 10], "mon-sat")],
    "hall": [("caretaker", 1, [9, 22], "mon-sun"), ("choir_leader", 1, [17, 21], "wed-sun")],
    "workshop": [("master", 1, [10, 19], "mon-sat")],
}


SHIP_STAGE_X, SHIP_STAGE_Y = 26000.0, 4000.0      # the cruise stage (map metres): where the motor ship's plot P-SHIP stands
FARLIGHT_OFFSET = (-24.0, 331.0)                   # the Far Light rock (plot P-FARLIGHT) from the stage: metres along map X, Y


def _plot(pid, kind, building, terrace, s, y, w, d, ru, en, yaw=None, height_max=None, notes=""):
    x, yy = to_map(s, y)
    z = TERRACES[terrace][3] if terrace >= 0 else W.BEACH_TOP
    yw = seaward_yaw(y) if yaw is None else yaw
    fx, fy = math.cos(math.radians(yw)), math.sin(math.radians(yw))
    return {"id": pid, "kind": kind, "staff": STAFF.get(kind),
            "front": [round(x + fx * d / 2, 2), round(yy + fy * d / 2, 2), round(z, 2)], "building": building, "terrace": TERRACES[terrace][0] if terrace >= 0 else "B",
            "s": s, "y_along": y, "map": [round(x, 2), round(yy, 2), round(z, 2)],
            "w": w, "d": d, "yaw": yw,
            "height_max": height_max, "name_ru": ru, "name_en": en, "notes": notes}


_PLOTS = None


def plots():
    global _PLOTS
    if _PLOTS is None:
        _PLOTS = _plots()
    return _PLOTS


def _plots():
    """The plots: where each building stands. w is along the terrace (the frontage), d inland; yaw is the way the
    front faces (seaward unless said); map is the plot's centre at ground level."""
    P = []
    a = P.append
    # T0, the embankment: the pier, the kiosks, the beach's buildings
    a(_plot("P-PIER", "pier", "hyperboloid_tower", 0, -151.0, 905.0, 14, 14, "Пирс и маяк", "Pier and lighthouse",
            height_max=36, notes="the pier runs from the promenade (s 25) out to s -140 (12 m wide deck, ~1.5 m over the "
                                 "high water); the tower stands on its head; on the town's main axis Y 905"))
    # the motor ship «Полдень» at the cruise stage: 26 km out at sea, map (SHIP_STAGE_X, SHIP_STAGE_Y) = the middle of the
    # ship (ship frame x 31, y 0: blender/city/buildings/_shipframe.py). Terrace "B" (z -41.5): the building's z 0; the
    # ship's waterline is the building's z -1.5 = the sea's high-water datum -43.0. Yaw 90: the front (the starboard
    # side) faces map +Y, the bow points along map +X, so ship (x, y, z) -> map (SHIP_STAGE_X - 31 + x, SHIP_STAGE_Y + y,
    # -43.0 + z) with no rotation. Reached only by the launch link P-PIER/launch_gate <-> P-SHIP/gangway (docs/ship.md).
    # The shoreline does not exist at that Y (W.shore_x extrapolates): s is simply chosen so that to_map gives the stage.
    a(_plot("P-SHIP", "ship", "motor_ship", -1, W.shore_x(SHIP_STAGE_Y) - SHIP_STAGE_X, SHIP_STAGE_Y, 62, 10,
            "Теплоход «Полдень»", "Motor ship Polden", yaw=90.0, height_max=21,
            notes="the cruise stage far out at sea (sea datum); no street: boarded by the launch from the pier head"))
    # the Far Light: the real rock the cruise lands on (blender/city/buildings/far_light.py). Its map point is the island's
    # chart point as the seascape shows it while the ship lies at the landing stop: FARLIGHT_OFFSET from the stage ship's
    # midship point (= tools/ship/cruise.py ASHORE["offset_m"]; tools/cruisesim checks the route against it, cruise.py
    # --check the two numbers). Yaw 90 like the ship: the island's own frame is the chart's, not turned.
    fx, fy = SHIP_STAGE_X + FARLIGHT_OFFSET[0], SHIP_STAGE_Y + FARLIGHT_OFFSET[1]
    a(_plot("P-FARLIGHT", "ship", "far_light", -1, W.shore_x(fy) - fx, fy, 222, 144,
            "Маяк Дальний", "The Far Light", yaw=90.0, height_max=37,
            notes="a rock 331 m off the cruise stage's starboard beam; kind ship: no town life, no street; reached by the "
                  "launch link P-SHIP/launch_ashore <-> P-FARLIGHT/jetty_gate while the ship lies there (docs/ship.md)"))
    for k, y in enumerate((470, 640, 800, 1020, 1180, 1330)):
        a(_plot("P-KIOSK%d" % (k + 1), "kiosk", "bus_stop_kiosk", 0, 50.0, float(y), 6, 5, "Киоск %d" % (k + 1),
                "Kiosk %d" % (k + 1), height_max=5, notes="ice cream, newspapers, sodas, rent of loungers"))
    a(_plot("P-LIFEGUARD1", "lifeguard", "lifeguard_tower", -1, 10.0, 860.0, 4, 4, "Спасательная вышка", "Lifeguard tower",
            height_max=9))
    a(_plot("P-LIFEGUARD2", "lifeguard", "lifeguard_tower", -1, 10.0, 1160.0, 4, 4, "Спасательная вышка 2", "Lifeguard tower 2",
            height_max=9))
    a(_plot("P-TIDALPOOL", "pool", "tidal_pool", -1, -15.0, 1270.0, 70, 40, "Морские бассейны", "Tidal pools",
            notes="in the beach and the flat, s -35..5; the pools fill at high water (docs/tides.md)"))
    # T1, the lower town
    a(_plot("P-SQUARE", "square", None, 1, 150.0, 905.0, 130, 110, "Площадь Солнца", "Sun Square",
            notes="the main square on the town's axis; the fountain in its middle, a stage on its east side "
                  "(holidays), benches round it; open, no building"))
    a(_plot("P-RESTAURANT", "restaurant", "amber_pavilion", 1, 105.0, 770.0, 40, 40, "Ресторан «Янтарь»",
            "Amber restaurant", height_max=10, notes="the restaurant thread's own building (a round glass pavilion under "
                                                    "a concrete disc roof, branch wt/restaurant), looking over the promenade"))
    a(_plot("P-CAFE", "cafe", "saucer_pavilion", 1, 110.0, 1040.0, 26, 26, "Кафе «Тарелка»", "Saucer café", height_max=10))
    a(_plot("P-MARKET", "market", "shell_market", 1, 250.0, 860.0, 50, 40, "Рынок", "Market hall", height_max=10,
            notes="grocery, fish and fruit stalls under the umbrellas; the town's shop"))
    a(_plot("P-STORE", "shop", "department_store", 1, 250.0, 960.0, 45, 30, "Универмаг", "Department store", height_max=14,
            notes="glazed shop floors, a mosaic facade, a roof sign"))
    a(_plot("P-FAIR", "fair", "wave_canopy", 1, 140.0, 1210.0, 150, 70, "Ярмарка", "Fairground", height_max=8,
            notes="stalls, a carousel and a small Ferris wheel under and round the wavy canopy; holidays"))
    a(_plot("P-PARK", "park", None, 1, 255.0, 1220.0, 256, 120, "Приморский парк", "Seaside park",
            notes="lawns, the pond, alleys, a playground, benches; trees by the plant system; open"))
    a(_plot("P-CLUB2", "club", "workers_club", 1, 260.0, 1060.0, 35, 36, "Дом культуры «Рассвет»", "Rassvet culture house",
            height_max=18, notes="cinema hall, dance hall, a hobby room; the cinema of the town"))
    for k, (s, y) in enumerate(((120.0, 450.0), (220.0, 450.0), (125.0, 560.0), (130.0, 680.0), (230.0, 1380.0))):
        a(_plot("P-T1H%d" % (k + 1), "residential", ("cube_houses", "cobogo_house", "twin_cylinder_house", "capsule_cluster",
                                                     "origami_row")[k], 1, s, y, 40, 30, "Дом T1-%d" % (k + 1),
                "House T1-%d" % (k + 1), height_max=18))
    # T2
    a(_plot("P-SERPENTINE", "residential", "serpentine_slab", 2, 455.0, 1000.0, 260, 16, "Дом-змеевик", "Serpentine house",
            height_max=26, notes="follows the contour in front of W3 (its curve along the wall); the street runs under it "
                                 "on pilotis; a wall stair goes through its middle"))
    a(_plot("P-SCHOOL", "school", "school", 2, 395.0, 1300.0, 70, 60, "Школа № 1", "School No. 1", height_max=12))
    a(_plot("P-CLINIC", "clinic", "clinic", 2, 380.0, 860.0, 40, 30, "Поликлиника", "Clinic", height_max=10))
    a(_plot("P-T2H1", "residential", "cube_houses", 2, 400.0, 1150.0, 60, 25, "Кубические дома", "Cube houses", height_max=14))
    a(_plot("P-T2H2", "residential", "commune_slab", 2, 640.0, 520.0, 70, 14, "Дом-коммуна", "Commune house", height_max=20,
            notes="south part of T2, behind the Academgorodok"))
    a(_plot("P-CLUB3", "club", "cog_club", 2, 375.0, 1222.0, 40, 40, "Клуб «Шестерня»", "Cog workers' club",
            height_max=18, notes="the upper town's club between the cube houses and the school: hobby circles, a small "
                                 "hall for meetings and dances"))
    # T3
    a(_plot("P-WAVE", "residential", "wave_tower", 3, 570.0, 1100.0, 80, 22, "Дом «Волна»", "Wave house", height_max=60,
            notes="the town's landmark seen from the sea"))
    a(_plot("P-T3H1", "residential", "twin_cylinder_house", 3, 560.0, 1300.0, 25, 20, "Дом-цилиндр", "Cylinder house",
            height_max=12))
    a(_plot("P-T3H2", "residential", "stacked_boxes", 3, 640.0, 1240.0, 60, 40, "Дом-кубики", "Stacked boxes",
            notes="heaps up against W4", height_max=28))
    a(_plot("P-T3SPORT", "culture", "culture_block", 3, 560.0, 860.0, 60, 50, "Спорткомплекс", "Sports and culture centre",
            height_max=40, notes="pool, gym, a sky bridge to the zenit station"))
    a(_plot("P-T3H3", "residential", "commune_slab", 3, 790.0, 520.0, 70, 14, "Дом-коммуна 2", "Commune house 2",
            height_max=20))
    a(_plot("P-LIBRARY", "library", "capsule_library", 3, 600.0, 990.0, 30, 30, "Библиотека", "Capsule library",
            height_max=20, notes="the town library and reading room, a short walk north of the zenit station"))
    # T4
    a(_plot("P-CAPSULE", "residential", "capsule_tower", 4, 740.0, 1180.0, 20, 20, "Капсульная башня", "Capsule tower",
            height_max=50))
    a(_plot("P-UNITE", "residential", "unite_block", 4, 760.0, 980.0, 130, 22, "Жилая единица", "Unité block", height_max=56,
            notes="shops street half way up, a roof terrace with a running track"))
    a(_plot("P-T4H1", "residential", "pilotis_curve_slab", 4, 930.0, 560.0, 60, 20, "Дом T4-1", "House T4-1", height_max=18))
    a(_plot("P-T4H2", "residential", "ribbon_corner_block", 4, 750.0, 1380.0, 50, 20, "Дом T4-2", "House T4-2", height_max=18))
    a(_plot("P-HALL", "hall", "shell_chapel_hall", 4, 760.0, 1290.0, 40, 30, "Дом собраний «Своды»", "Vaults community hall",
            height_max=14, notes="weddings, the choir, concerts and the residents' meetings; open to the sea view"))
    # T5
    a(_plot("P-SANATORIUM", "hotel", "round_sanatorium", 5, 930.0, 1250.0, 60, 60, "Санаторий «Дружба»", "Druzhba sanatorium",
            height_max=30, notes="a hotel and sanatorium with the sea view over the whole town"))
    a(_plot("P-BRIDGEHOUSE", "office", "stacked_beam_tower", 5, 900.0, 950.0, 40, 40, "Дом-мост", "Bridge house",
            height_max=40, notes="offices; its top bar reaches out over W5 toward the sea"))
    a(_plot("P-T5H1", "residential", "capsule_tower", 5, 1080.0, 560.0, 20, 20, "Капсульная башня 2", "Capsule tower 2",
            height_max=50))
    # set-pieces of stepped housing against walls
    a(_plot("P-RISER1", "residential", "terrace_riser_housing", 1, 335.0, 1100.0, 40, 18, "Ступенчатый дом", "Stepped house",
            notes="in front of W2, climbing it to T2's edge (the plot straddles the wall: s 330..350)"))
    a(_plot("P-RISER2", "residential", "terrace_riser_housing", 3, 685.0, 1010.0, 40, 18, "Ступенчатый дом 2", "Stepped house 2",
            notes="straddles W4"))
    return P


def spots():
    """Places where people gather, sit or watch: the life and the holidays use them by id."""
    S = []

    def a(sid, kind, s, y, terrace, ru, en, seats=0, yaw=None, notes=""):
        x, yy = to_map(s, y)
        z = TERRACES[terrace][3] if terrace >= 0 else W.BEACH_TOP - 0.5
        S.append({"id": sid, "kind": kind, "terrace": TERRACES[terrace][0] if terrace >= 0 else "B",
                  "map": [round(x, 2), round(yy, 2), round(z, 2)], "yaw": seaward_yaw(y) if yaw is None else yaw,
                  "seats": seats, "name_ru": ru, "name_en": en, "notes": notes})

    a("S-FOUNTAIN", "fountain", 150.0, 905.0, 1, "Фонтан «Солнце»", "Sun fountain", seats=24,
      notes="a round basin 18 m across; its rim is a bench")
    a("S-STAGE", "stage", 205.0, 905.0, 1, "Сцена на площади", "Square stage", yaw=0.0,
      notes="faces the square and the sea; holidays: concerts, the New Year tree")
    a("S-SQUARE", "square", 150.0, 905.0, 1, "Площадь Солнца", "Sun Square", seats=40)
    a("S-PIER-HEAD", "pier", -145.0, 905.0, 0, "Конец пирса", "Pier head", seats=6,
      notes="fishing, sunsets; fireworks are let off here on holidays")
    a("S-PROMENADE", "promenade", 45.0, 905.0, 0, "Променад", "Promenade",
      notes="the walk along T0, Y 380..1450; benches every 40 m (S-BENCH-P*)")
    for k, y in enumerate(range(420, 1441, 40)):
        a("S-BENCH-P%02d" % (k + 1), "bench", 62.0, float(y), 0, "Скамейка на набережной", "Promenade bench", seats=3,
          notes="backs to W1, facing the sea")
    a("S-BEACH", "beach", 8.0, 1000.0, -1, "Пляж", "Beach", seats=60, notes="loungers and towels Y 600..1400")
    a("S-BONFIRE", "bonfire", 5.0, 1120.0, -1, "Кострище", "Bonfire place", seats=20, notes="Ivan Kupala, summer nights")
    a("S-FAIR", "fair", 140.0, 1210.0, 1, "Ярмарка", "Fair", seats=30)
    a("S-PARK", "park", 255.0, 1220.0, 1, "Приморский парк", "Seaside park", seats=30)
    a("S-POND", "pond", 270.0, 1260.0, 1, "Пруд в парке", "Park pond", seats=10, notes="ducks; skating in winter")
    a("S-PLAYGROUND", "playground", 230.0, 1150.0, 1, "Детская площадка", "Playground", seats=8)
    for k, (s, y, t) in enumerate(((175.0, 870.0, 1), (175.0, 940.0, 1), (240.0, 1290.0, 1), (300.0, 1180.0, 1),
                                   (420.0, 1000.0, 2), (420.0, 1220.0, 2), (600.0, 960.0, 3), (720.0, 1050.0, 4),
                                   (200.0, 620.0, 1), (500.0, 500.0, 1))):
        a("S-BENCH-%02d" % (k + 1), "bench", s, y, t, "Скамейка", "Bench", seats=3,
          notes="the grannies' benches: by entrances, the square and the park")
    a("S-SUNRISE", "sunrise_point", 1060.0, 1100.0, 5, "Смотровая «Рассвет»", "Dawn lookout", seats=8, yaw=180.0,
      notes="the top terrace's east edge: dawn over the forest; also the whole town and the sea behind")
    a("S-SUNSET", "sunset_point", 870.0, 1100.0, 5, "Смотровая над городом", "Town lookout", seats=10,
      notes="the edge of W5: sunsets over the sea across the whole town")
    a("S-CASCADE", "fountain", 445.0, 760.0, 1, "Каскад", "Cascade", seats=12,
      notes="water steps down the bent walls W2-W5 beside the grand stair (ST-GRAND)")
    return S


# --- the walls as bays -------------------------------------------------------------------------------------
# Every wall is cut into bays along its face (by arc length, so the bends get the same rhythm): a bay is a flat
# built into the wall, a stair, a set-piece plot, or blank concrete. tools/city_mesh.py draws the bays; the lists
# below (stairs, wall_dwellings, promenade_units) are made from them.

BAY = {"SEA": 10.0, "W1": 10.0}       # bay length along the face, metres
DWELLING_W = 7.5                       # W2..W5: a flat per 7.5 m bay, two storeys
STAIR_EVERY = 110.0                    # metres of face between wall stairs
STAIR_BAYS = 2                         # a wall stair takes two bays (15 m: one straight flight of 40 steps + landings)
GRAND_Y = (905.0, 760.0)               # the grand stairs: the main axis and the Cascade (W2..W5)
GRAND_W = {905.0: 8.0, 760.0: 10.0}
# The Cascade: a stepped water channel along the north cheek of the grand stair at Y 760 (W2..W5), the same pitch as
# the stair; the public spaces put the water in it. CASCADE_W wide inside, between 0.4 m cheeks.
CASCADE_Y = 760.0
CASCADE_W = 3.5
CASCADE_BED = 0.12      # the channel's step tops lie this far under the stair's
SEA_STEPS_EVERY = 80.0
# Openings in a dwelling bay, (kind, u along the bay from its middle, sill z, width, height), u toward the bay's end
DWELLING_OPENINGS = [("door", -2.0, 0.0, 1.1, 2.2), ("window", 1.6, 0.9, 1.6, 1.4),
                     ("window", -1.9, 4.4, 1.6, 1.4), ("window", 1.6, 4.4, 1.6, 1.4)]
UNIT_OPENINGS = [("door", -3.4, 0.0, 1.2, 2.3), ("shopfront", 1.0, 0.45, 6.0, 2.2)]


def _wall_line(i):
    """Dense polyline of wall i's face (or the seawall for i = -1): [(x, y, arc)], across the town and its fades."""
    pts = []
    y = CITY_Y0 - CITY_FADE
    arc = 0.0
    while y <= CITY_Y1 + CITY_FADE + 1e-6:
        sw = SEAWALL_S if i < 0 else wall_s(i, y)
        x, yy = to_map(sw, y)
        if pts:
            arc += math.hypot(x - pts[-1][0], yy - pts[-1][1])
        pts.append((x, yy, arc))
        y += 0.5
    return pts


def _at_arc(pts, a):
    lo, hi = 0, len(pts) - 1
    while hi - lo > 1:
        m = (lo + hi) // 2
        if pts[m][2] < a:
            lo = m
        else:
            hi = m
    p0, p1 = pts[lo], pts[hi]
    t = (a - p0[2]) / max(p1[2] - p0[2], 1e-9)
    return (p0[0] + (p1[0] - p0[0]) * t, p0[1] + (p1[1] - p0[1]) * t)


def wall_id(i):
    return "SEA" if i < 0 else WALLS[i][0]


def _faces_and_levels(i):
    lower = W.BEACH_TOP if i < 0 else TERRACES[i][3]
    upper = TERRACES[0][3] if i < 0 else TERRACES[i + 1][3]
    return lower, upper


_BAYS = {}


def wall_bays(i):
    """Bays of wall i (0 = W1 .. 4 = W5; -1 = the seawall): dicts with id, wall, kind (dwelling | unit | stair |
    grand | sea_steps | plot | blank), p0, p1 (map X, Y of the bay's ends on the face, south to north), mid, yaw (the face
    looks this way, seaward), mask (the town's fade: the wall's height is (upper - lower) * mask), lower, upper z."""
    if i in _BAYS:
        return _BAYS[i]
    wid = wall_id(i)
    pts = _wall_line(i)
    L = pts[-1][2]
    bay = BAY.get(wid, DWELLING_W)
    lower, upper = _faces_and_levels(i)
    n = int(L // bay)
    off = (L - n * bay) / 2
    out = []
    for k in range(n):
        a0, a1 = off + k * bay, off + (k + 1) * bay
        p0, p1 = _at_arc(pts, a0), _at_arc(pts, a1)
        mid = ((p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2)
        ax, ay = p1[0] - p0[0], p1[1] - p0[1]
        yaw = round(math.degrees(math.atan2(-ax, ay)), 1)
        out.append({"id": "%s-B%03d" % (wid, k + 1), "wall": wid, "kind": "blank", "arc": round((a0 + a1) / 2, 2),
                    "p0": [round(p0[0], 3), round(p0[1], 3)], "p1": [round(p1[0], 3), round(p1[1], 3)],
                    "mid": [round(mid[0], 3), round(mid[1], 3)], "yaw": yaw, "mask": round(city_mask(mid[1]), 4),
                    "lower": lower, "upper": upper})
    full = [b for b in out if b["mask"] >= 0.999]
    if full:
        a_first = full[0]["arc"]
    if i < 0:                                           # the seawall: steps down to the sand
        for b in full:
            if (b["arc"] - a_first) % SEA_STEPS_EVERY < bay * 0.99:
                b["kind"] = "sea_steps"
        _BAYS[i] = out
        return out
    if i == 0:                                          # W1: shop units, a stair every STAIR_EVERY
        for k, b in enumerate(full):
            # the grand stair wins over a wall stair: a flight along the face would cut into the 20 m grand flight
            # (its stair number is left unused: stairs() numbers W1's stairs by their slot, ids stay stable)
            if abs(b["mid"][1] - 905.0) < 30.0:
                b["kind"] = "grand"                     # the square opens onto the promenade
            elif (b["arc"] - a_first + 3 * bay) % STAIR_EVERY < bay * 0.99:
                b["kind"] = "stair"
            elif k % 3 == 1:
                b["kind"] = "unit"
        _BAYS[i] = out
        return out
    # W2..W5: grand stairs, then plots (a building set against the wall wins over a wall stair), wall stairs, flats
    for gy in GRAND_Y:
        c = min(full, key=lambda b: abs(b["mid"][1] - gy))
        for b in full:
            extra = CASCADE_W + 0.8 if gy == CASCADE_Y else 0.0
            if -(GRAND_W[gy] / 2 + DWELLING_W / 2) < b["arc"] - c["arc"] < GRAND_W[gy] / 2 + extra + DWELLING_W / 2:
                b["kind"] = "grand"
                b["grand_y"] = gy
    pl = plots()
    for b in full:
        if b["kind"] != "blank":
            continue
        for p in pl:
            # the plot's footprint near the face: in the terrace frame, plots are boxes in (s, y)
            ws = W.inland(b["mid"][0], b["mid"][1])
            if abs(p["s"] - ws) < p["d"] / 2 + 4.0 and abs(p["y_along"] - b["mid"][1]) < p["w"] / 2 + 3.0:
                b["kind"] = "plot"
                b["plot"] = p["id"]
                break
    phase = (i * 37.0) % STAIR_EVERY
    k = 0
    while k < len(full):
        b = full[k]
        if (b["arc"] - a_first - phase) % STAIR_EVERY < bay * 0.99 and k + 1 < len(full) and \
                full[k]["kind"] == "blank" and full[k + 1]["kind"] == "blank":
            full[k]["kind"] = full[k + 1]["kind"] = "stair"
            full[k]["stair_part"], full[k + 1]["stair_part"] = 0, 1
            k += STAIR_BAYS
            continue
        k += 1
    for b in full:
        if b["kind"] == "blank":
            b["kind"] = "dwelling"
    _BAYS[i] = out
    return out


def _bay_point(b, u, s_off, z):
    """A point on bay b: u metres from its middle toward p1, s_off metres in front of the face (seaward), at z."""
    ax, ay = b["p1"][0] - b["p0"][0], b["p1"][1] - b["p0"][1]
    l = math.hypot(ax, ay) or 1.0
    ax, ay = ax / l, ay / l
    nx, ny = ay, -ax                                   # seaward normal (the face looks this way)
    return [round(b["mid"][0] + ax * u + nx * s_off, 3), round(b["mid"][1] + ay * u + ny * s_off, 3), round(z, 3)]


def stairs():
    """Stairs from one level up to the next: id, wall, kind, bottom (on the lower level) and top (on the upper)
    points, map metres. Seawall steps go down to the sand; wall stairs run along a wall's face (one straight flight,
    2.2 m wide, over two bays, rising northward); grand stairs go straight up, perpendicular to the wall, in front
    of it."""
    out = []
    for i in range(-1, len(WALLS)):
        bays = wall_bays(i)
        n = 0
        seen = set()
        first_arc = next((b["arc"] for b in bays if b["mask"] >= 0.999), 0.0)
        for k, b in enumerate(bays):
            lower, upper = b["lower"], b["upper"]
            if b["kind"] == "sea_steps":
                n += 1
                out.append({"id": "ST-SEA-%02d" % n, "wall": b["wall"], "kind": "sea_steps", "width": 3.0, "bay": b["id"],
                            "bottom": _bay_point(b, 0.0, 4.2, lower), "top": _bay_point(b, 0.0, -1.0, upper)})
            elif b["kind"] == "stair" and b.get("stair_part", 0) == 0 and i >= 1:
                b2 = bays[k + 1]
                n += 1
                out.append({"id": "ST-%s-%02d" % (b["wall"], n), "wall": b["wall"], "kind": "wall_stair", "width": 2.2,
                            "bays": [b["id"], b2["id"]],
                            "bottom": _bay_point(b, -DWELLING_W / 2 + 0.6, 1.1, lower),
                            "top": _bay_point(b2, DWELLING_W / 2 - 0.6, -1.0, upper)})
            elif b["kind"] == "stair" and i == 0:
                # numbered by its slot in the STAIR_EVERY rhythm (wall_bays: a slot inside the grand stair has none)
                n = int((b["arc"] - first_arc + 3 * BAY["W1"]) // STAIR_EVERY)
                out.append({"id": "ST-W1-%02d" % n, "wall": "W1", "kind": "wall_stair", "width": 2.2, "bays": [b["id"]],
                            "bottom": _bay_point(b, -4.0, 1.1, lower), "top": _bay_point(b, 4.0, -1.0, upper)})
            elif b["kind"] == "grand" and i >= 0:
                gy = b.get("grand_y", 905.0)
                if (gy, b["wall"]) in seen:
                    continue
                seen.add((gy, b["wall"]))
                grp = [c for c in bays if c["kind"] == "grand" and c.get("grand_y", 905.0) == gy]
                # the flight's middle as city_mesh builds it (between the two middle bays of an even group)
                mid, _, c = _grand_centre(grp)
                c = dict(c, mid=[mid[0], mid[1]])
                run = (upper - lower) / 0.175 * 0.30
                gid = "ST-AXIS-%s" % b["wall"] if gy == 905.0 else "ST-CASCADE-%s" % b["wall"]
                out.append({"id": gid, "wall": b["wall"], "kind": "grand_stair", "width": GRAND_W.get(gy, 8.0) if i else 20.0,
                            "bays": [g["id"] for g in grp],
                            "bottom": _bay_point(c, 0.0, run + 0.5, lower), "top": _bay_point(c, 0.0, -1.0, upper)})
    return out


def _grand_centre(grp):
    """(map X, Y) on the face and the arc of a grand stair's middle (the group of its bays)."""
    c = grp[len(grp) // 2]
    if len(grp) % 2 == 0:
        c0 = grp[len(grp) // 2 - 1]
        return ((c0["mid"][0] + c["mid"][0]) / 2, (c0["mid"][1] + c["mid"][1]) / 2), (c0["arc"] + c["arc"]) / 2, c
    return (c["mid"][0], c["mid"][1]), c["arc"], c


def cascade():
    """The Cascade's channel per wall W2..W5: wall, bottom (the channel's foot centre on the lower terrace) and top
    (its head at the wall's face) map points, lower/upper z, width, steps and the step pitch (rise, tread)."""
    out = []
    for i in range(1, len(WALLS)):
        grp = [b for b in wall_bays(i) if b["kind"] == "grand" and b.get("grand_y") == CASCADE_Y and b["mask"] >= 0.999]
        if not grp:
            continue
        mid, _, c = _grand_centre(grp)
        ax, ay = c["p1"][0] - c["p0"][0], c["p1"][1] - c["p0"][1]
        l = math.hypot(ax, ay)
        ax, ay = ax / l, ay / l
        nx, ny = ay, -ax
        u = GRAND_W[CASCADE_Y] / 2 + 0.4 + CASCADE_W / 2
        lower, upper = c["lower"], c["upper"]
        n = max(1, int(round((upper - lower) / 0.175)))
        run = n * 0.30
        out.append({"id": "CASCADE-%s" % c["wall"], "wall": c["wall"], "width": CASCADE_W, "steps": n,
                    "rise": round((upper - lower) / n, 4), "tread": 0.30, "bed_below_stair": CASCADE_BED,
                    "bottom": [round(mid[0] + ax * u + nx * run, 3), round(mid[1] + ay * u + ny * run, 3), lower],
                    "top": [round(mid[0] + ax * u, 3), round(mid[1] + ay * u, 3), round(upper - CASCADE_BED, 3)],
                    "along": [round(ax, 4), round(ay, 4)], "seaward": [round(nx, 4), round(ny, 4)]})
    return out


LANE_W = 7.0          # the lane along the foot of W2..W5: asphalt from the face out to 7 m, a kerb on its outer edge
FOOTWAY_W = 2.0       # the footway of precast flags along the wall's face (tools/city_mesh.py lane_detail), edging included
FOOTWAY_TOP = 0.075   # its flags' top over the bay's lower level (the asphalt's is 0.05)
LAMP_EVERY = 4        # a street lamp every fourth bay (~30 m) on the lane's outer edge
LAMP_H = 5.4


def lamps():
    """Street lamps along the lanes at the foot of W2..W5: id, pole foot and lamp head (map), yaw (the arm reaches
    toward the wall)."""
    out = []
    for i in range(1, len(WALLS)):
        n = 0
        for k, b in enumerate(wall_bays(i)):
            if b["mask"] < 0.999 or b["kind"] in ("grand", "plot") or k % LAMP_EVERY:
                continue
            n += 1
            out.append({"id": "LAMP-%s-%02d" % (b["wall"], n), "wall": b["wall"], "bay": b["id"], "foot": _bay_point(b, 0.0, LANE_W + 0.5, b["lower"]),
                        "head": _bay_point(b, 0.0, LANE_W - 0.7, b["lower"] + LAMP_H), "yaw": b["yaw"]})
    return out


def wall_dwellings():
    """The flats built into the terrace walls W2..W5 (W1 holds shops and cafés facing the promenade): id, wall,
    bay, door (map, on the lower terrace in front of the face), windows [{id, map centre}], yaw of the face."""
    out = []
    for i in range(1, len(WALLS)):
        n = 0
        for b in wall_bays(i):
            if b["kind"] != "dwelling":
                continue
            n += 1
            did = "%s-D%03d" % (b["wall"], n)
            b["dwelling"] = did
            wins = []
            door = None
            for kind, u, sill, ww, wh in DWELLING_OPENINGS:
                if kind == "door":
                    door = _bay_point(b, u, 0.6, b["lower"])
                else:
                    # the glass sits in its reveal (tools/city_mesh.py REVEAL 0.28 m)
                    wins.append({"id": "%s-w%d" % (did, len(wins) + 1), "map": _bay_point(b, u, -0.27, b["lower"] + sill + wh / 2),
                                 "size": [ww, wh], "storey": 0 if sill < 2.0 else 1})
            out.append({"id": did, "wall": b["wall"], "bay": b["id"], "terrace": TERRACES[i][0], "door": door,
                        "yaw": b["yaw"], "windows": wins, "beds": 2})
            if did in WALL_FLATS:
                # an open flat: its rooms' origin (the bay's middle on the face, the lane's level) and its variant
                out[-1]["front"] = _bay_point(b, 0.0, 0.0, b["lower"])
                out[-1]["variant"] = WALL_FLATS[did]
    return out


# A unit's trade by its name: the room's dressing (blender/city/buildings/promenade_unit.py VARIANTS, built as
# promenade_unit__<variant>) and who works there. The staff are the town life's (tools/town/town_life.py
# UNIT_STAFF_BY_NAME, which it prefers over these: keep the two equal), so the interiors' counters wait for the people
# who really stand behind them; a name not listed keeps the plan's hints by kind (STAFF).
UNIT_VARIANTS = {
    "Кафе «Чайка»": "cafe", "Рыбная лавка": "fish", "Прокат": "rental", "Мастерская": "workshop",
    "Пельменная": "dumplings", "Сувениры": "souvenirs", "Булочная": "bakery", "Фотоателье": "photo",
    "Парикмахерская": "barber", "Книжный развал": "books", "Пивной бар": "beer", "Чебуречная": "pasty",
}
UNIT_STAFF_BY_NAME = {
    "Прокат": [["renter", 1, [9, 20], "mon-sun"]],
    "Мастерская": [["repairman", 1, [9, 18], "mon-sat"]],
    "Фотоателье": [["photographer", 1, [10, 19], "tue-sat"]],
    "Парикмахерская": [["barber", 2, [9, 20], "tue-sun"]],
    "Книжный развал": [["bookseller", 1, [10, 19], "mon-sun"]],
    "Рыбная лавка": [["fishmonger", 2, [7, 15], "mon-sat"]],
    "Сувениры": [["seller", 1, [10, 20], "mon-sun"]],
    "Чебуречная": [["cook", 1, [10, 21], "mon-sun"], ["seller", 1, [10, 21], "mon-sun"]],
    "Пивной бар": [["bartender", 2, [14, 24], "mon-sun"]],
    "Булочная": [["baker", 1, [5, 13], "mon-sat"], ["seller", 1, [7, 19], "mon-sun"]],
    "Пельменная": [["cook", 1, [10, 21], "mon-sun"], ["waiter", 1, [11, 21], "mon-sun"]],
}


def shops_in_seawall():
    """Units in W1 (the promenade's back wall, 3.3 m): small shops and cafés opening onto the promenade. Each is a room
    behind its face (front = the bay's middle on the face at the promenade's level: the room's origin, its front
    looking `yaw`), dressed as its `variant`; `door` stays the point 0.6 m in front of the doorway."""
    out = []
    kinds = ["cafe", "shop", "kiosk", "workshop", "cafe", "shop"]
    names = [("Кафе «Чайка»", "Seagull café"), ("Рыбная лавка", "Fish shop"), ("Прокат", "Rentals"),
             ("Мастерская", "Repair shop"), ("Пельменная", "Dumpling bar"), ("Сувениры", "Souvenirs"),
             ("Булочная", "Bakery"), ("Фотоателье", "Photo studio"), ("Парикмахерская", "Barber"),
             ("Книжный развал", "Book stall"), ("Пивной бар", "Beer bar"), ("Чебуречная", "Pasty bar")]
    n = 0
    for b in wall_bays(0):
        if b["kind"] != "unit":
            continue
        k = n % len(names)
        n += 1
        _, su, ssill, sw, sh = UNIT_OPENINGS[1]
        out.append({"id": "W1-U%02d" % n, "bay": b["id"], "kind": kinds[k % len(kinds)], "name_ru": names[k][0],
                    "name_en": names[k][1], "door": _bay_point(b, UNIT_OPENINGS[0][1], 0.6, b["lower"]),
                    "windows": [{"id": "W1-U%02d-w1" % n, "map": _bay_point(b, su, -0.27, b["lower"] + ssill + sh / 2),
                                 "size": [sw, sh], "storey": 0}],
                    "yaw": b["yaw"], "w": BAY["W1"],
                    "staff": UNIT_STAFF_BY_NAME.get(names[k][0]) or STAFF.get(kinds[k % len(kinds)]),
                    "front": _bay_point(b, 0.0, 0.0, b["lower"]), "variant": UNIT_VARIANTS[names[k][0]]})
    return out


def links():
    """How the town connects to the rest of the map."""
    return [
        {"id": "L-CABLE-ACADEM", "kind": "cable_car", "to": "the club (Aton station on the spur)", "map": list(W.STATION_DOWN),
         "notes": "existing; the Academgorodok's station on T1"},
        {"id": "L-CABLE-ZENIT", "kind": "cable_car", "map": [-470.0, 905.0], "notes": "existing station 'zenit', on T3"},
        {"id": "L-CABLE-AMBER", "kind": "cable_car", "map": [95.0, 640.0], "notes": "existing station 'amber', on the embankment T0"},
        {"id": "L-CLUB-STAIR", "kind": "stair", "notes": "the old stair from the town's south end up the spur's north slope "
                                                          "to the club's alley (36 m); the public-spaces thread draws it",
         "bottom": [W.CLUB_STAIR[0][0], W.CLUB_STAIR[0][1], TERRACES[1][3]], "top": [W.CLUB_STAIR[1][0], W.CLUB_STAIR[1][1], 0.0]},
        {"id": "L-BEACH-RAIL", "kind": "path", "notes": "the beach south to the railway's beach halt (docs/railway.md)",
         "map": [W.shore_x(380.0) - 10.0, 380.0, W.BEACH_TOP]},
    ]


# Street machines (docs/soda_machines.md): small things of the street that are buildings of their own type (a mesh, things,
# dressing: blender/city/buildings/<building>.py) but no plot: they stand where people pass, on the paving between the
# plan's furniture (tools/public_spaces.py leaves them be: each spot was chosen 4+ m from its benches, lamps and trees).
# (id, building, where: ("s", s, y) on the terrace frame or ("m", x, y) map metres, yaw: "sea" | "land" | degrees the front
#  faces, paving over the terrace ground (m), ru, en, what it stands by). Ids are stable; never reuse one.
STREET_MACHINES = [
    ("SM-SODA1", "soda_machine", ("s", 45.5, 960.0), "sea", 0.04, "Автомат газводы на набережной", "Soda machine on the promenade",
     "the promenade's tree line between two plane trees, by the pier"),
    ("SM-SODA2", "soda_machine", ("s", 48.5, 1025.8), "sea", 0.04, "Автомат газводы у остановки 4", "Soda machine at bus stop 4",
     "beside kiosk 4 (P-KIOSK4), front to the sea like the stop"),
    ("SM-SODA3", "soda_machine", ("s", 33.5, 865.0), "sea", 0.04, "Автомат газводы у спуска на пляж", "Soda machine at the beach steps",
     "at the head of the sea steps ST-SEA-07, by lifeguard tower 1"),
    ("SM-SODA4", "soda_machine", ("s", 38.0, 652.0), "sea", 0.04, "Автомат газводы у станции «Янтарь»", "Soda machine at Amber station",
     "on the forecourt of the cable car's «amber» station and kiosk 2"),
    ("SM-SODA5", "soda_machine", ("m", 16.34, 927.5), -90.0, 0.04, "Автомат газводы на площади Солнца", "Soda machine on Sun Square",
     "north of the fountain, outside the ring of benches, front to the fountain"),
    ("SM-SODA6", "soda_machine", ("m", -66.4, 1106.0), 180.0, 0.0, "Автомат газводы в парке", "Soda machine in the park",
     "by the park's avenue at its south end, front to the avenue"),
]
STREET_MACHINE_DEPTH = 0.38       # the machine's middle behind its front point (soda_machine.MACHINE_Y)


def street_machines():
    """The street machines: map = the machine's middle on the ground, front = its building origin (the paving in front of
    it, where a building's front point is), yaw = the way its front faces (Unreal degrees)."""
    out = []
    for mid, building, where, yaw, pave, ru, en, notes in STREET_MACHINES:
        x, y = to_map(where[1], where[2]) if where[0] == "s" else (where[1], where[2])
        t = terrace_at(x, y)
        z = (TERRACES[t][3] if t >= 0 else W.BEACH_TOP) + pave
        yw = seaward_yaw(y) if yaw == "sea" else (seaward_yaw(y) + 180.0 if yaw == "land" else float(yaw))
        fx, fy = math.cos(math.radians(yw)), math.sin(math.radians(yw))
        out.append({"id": mid, "kind": "soda", "building": building, "terrace": TERRACES[t][0] if t >= 0 else "B",
                    "map": [round(x, 2), round(y, 2), round(z, 2)],
                    "front": [round(x + fx * STREET_MACHINE_DEPTH, 2), round(y + fy * STREET_MACHINE_DEPTH, 2), round(z, 2)],
                    "yaw": round(yw, 1), "name_ru": ru, "name_en": en, "notes": notes})
    return out


def ue(p, face_y):
    return [round(p[0] * 100.0, 1), round(face_y + p[1] * 100.0, 1), round(p[2] * 100.0, 1)]


def build():
    face_y = None
    try:
        with open(os.path.join(HERE, "..", "blender", "export", "scene01_layout.json")) as f:
            face_y = json.load(f)["outside"]["portal_face_y"]
    except (OSError, KeyError, ValueError):
        pass
    data = {
        "about": "Lyudmilovsk's urban plan (tools/city_plan.py, docs/city_plan.md). map = world_map metres "
                 "(X west/sea, Y north, Z up); ue = Unreal cm (needs the portal face Y: portal_face_y). yaw = Unreal "
                 "degrees the front faces (0 = +X, the sea).",
        "portal_face_y": face_y,
        "city_y": [CITY_Y0, CITY_Y1],
        "terraces": [{"id": t[0], "name_ru": t[1], "name_en": t[2], "z": t[3]} for t in TERRACES],
        "walls": [{"id": wid, "below": TERRACES[i][0], "above": TERRACES[i + 1][0],
                   "height": round(TERRACES[i + 1][3] - TERRACES[i][3], 2), "depth": wall_depth(i),
                   "line": [[round(c, 2) for c in to_map(wall_s(i, y), y)] for y in range(int(CITY_Y0) - 40, int(CITY_Y1) + 41, 10)]}
                  for i, (wid, _) in enumerate(WALLS)],
        "building_types": {k: {"name_ru": v[0], "name_en": v[1], "after": v[2]} for k, v in BUILDING_TYPES.items()},
        "plots": plots(),
        "spots": spots(),
        "stairs": stairs(),
        "wall_dwellings": wall_dwellings(),
        "cascade": cascade(),
        "lamps": lamps(),
        "wall_bays": {wall_id(i): wall_bays(i) for i in range(-1, len(WALLS))},
        "promenade_units": shops_in_seawall(),
        "links": links(),
        "street_machines": street_machines(),
    }
    if face_y is not None:
        for group in ("plots", "spots", "links"):
            for p in data[group]:
                if "map" in p and len(p["map"]) == 3:
                    p["ue"] = ue(p["map"], face_y)
        for d in data["wall_dwellings"]:
            d["door_ue"] = ue(d["door"], face_y)
            if "front" in d:
                d["front_ue"] = ue(d["front"], face_y)
            for w in d["windows"]:
                w["ue"] = ue(w["map"], face_y)
        for lp in data["lamps"]:
            lp["foot_ue"], lp["head_ue"] = ue(lp["foot"], face_y), ue(lp["head"], face_y)
        for d in data["promenade_units"]:
            d["door_ue"] = ue(d["door"], face_y)
            d["front_ue"] = ue(d["front"], face_y)
            for w in d["windows"]:
                w["ue"] = ue(w["map"], face_y)
        for s in data["stairs"]:
            s["bottom_ue"], s["top_ue"] = ue(s["bottom"], face_y), ue(s["top"], face_y)
        for m in data["street_machines"]:
            m["ue"], m["front_ue"] = ue(m["map"], face_y), ue(m["front"], face_y)
    return data


def plot_png(out, data):
    from PIL import Image, ImageDraw
    PX = 1.0
    x0, x1, y0, y1 = -1150.0, 330.0, 280.0, 1560.0
    w, h = int((x1 - x0) / PX), int((y1 - y0) / PX)
    img = Image.new("RGB", (w, h))
    pix = img.load()

    def px(x, y):
        return (x1 - x) / PX, (y1 - y) / PX
    for j in range(h):
        y = y1 - (j + 0.5) * PX
        for i in range(w):
            x = x1 - (i + 0.5) * PX
            z = W.height(x, y)
            if W.inland(x, y) < 0:
                pix[i, j] = (60, 100, 140)
            elif W.is_beach(x, y):
                pix[i, j] = (225, 210, 165)
            else:
                t = max(0.0, min(1.0, (z + 40.0) / 40.0))
                pix[i, j] = (int(110 + 120 * t), int(140 + 90 * t), int(100 + 80 * t))
    d = ImageDraw.Draw(img)
    for wall in data["walls"]:
        d.line([px(x, y) for x, y in wall["line"]], fill=(70, 70, 70), width=3)
    for p in data["plots"]:
        cx, cy, _ = p["map"]
        a = math.radians(p["yaw"])
        fx, fy = math.cos(a), math.sin(a)          # front (seaward-ish)
        ax, ay = -fy, fx                           # along
        hw, hd = p["w"] / 2, p["d"] / 2
        pts = [(cx + ax * u + fx * v, cy + ay * u + fy * v) for u, v in ((-hw, -hd), (hw, -hd), (hw, hd), (-hw, hd))]
        col = {"residential": (200, 120, 90), "square": (240, 230, 200), "park": (90, 170, 90), "fair": (230, 180, 60)}
        d.polygon([px(*q) for q in pts], outline=(30, 30, 30), fill=col.get(p["kind"], (170, 140, 200)))
        d.text(px(cx, cy), p["id"][2:], fill=(0, 0, 0))
    ax0, ax1, ay0, ay1 = W.ACADEM_RECT
    d.polygon([px(*W.academ_to_map(u, v)) for u, v in ((ax0, ay0), (ax1, ay0), (ax1, ay1), (ax0, ay1))],
              outline=(30, 30, 30), fill=(215, 190, 150))
    d.text(px(*W.academ_to_map(0, 0)), "ACADEMGORODOK", fill=(0, 0, 0))
    d.line([px(*to_map(SEAWALL_S, 905.0)), px(*to_map(-140.0, 905.0))], fill=(120, 90, 60), width=12)
    for s in data["stairs"]:
        d.line([px(*s["bottom"][:2]), px(*s["top"][:2])], fill=(255, 255, 255), width=2)
    for dw in data["wall_dwellings"]:
        for wnd in dw["windows"]:
            q = px(*wnd["map"][:2])
            d.point(q, fill=(255, 230, 120))
    for s in data["spots"]:
        q = px(*s["map"][:2])
        d.ellipse([q[0] - 3, q[1] - 3, q[0] + 3, q[1] + 3], fill=(40, 90, 230))
    img.save(out)


def main(argv):
    data = build()
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w") as f:
        json.dump(data, f, ensure_ascii=False, indent=1)
    print("wrote %s: %d plots, %d spots, %d stairs, %d wall dwellings (%d windows), %d promenade units" % (
        os.path.normpath(OUT), len(data["plots"]), len(data["spots"]), len(data["stairs"]), len(data["wall_dwellings"]),
        sum(len(d["windows"]) for d in data["wall_dwellings"]), len(data["promenade_units"])))
    if "--plot" in argv:
        plot_png(argv[argv.index("--plot") + 1], data)


if __name__ == "__main__":
    main(sys.argv[1:])
