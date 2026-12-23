"""The game's whole outdoor map, at real-world scale: one place for the shape of the land and where
things stand, read by the Unreal build (unreal/scripts/import_world.py) and the map render
(tools/render_world_map.py). Pure Python, no bpy or unreal.

Frame: metres, origin on the club's portal face at floor level (the spur), X to the left of
someone walking out of the club (west, the sea), Y straight out of the door (north), Z up.
Unreal: (X * 100, portal_face_y + Y * 100, Z * 100) cm; Blender: (X, face_y - Y, Z).

The place is the Sambian coast of the Baltic: a high upland under an old pine and spruce forest
ends at the sea in a steep clay and sand cliff over a narrow beach. The club is dug into the
upland's north slope; its door opens on a terrace at the club's floor level (the spur), where a
short path with an alley leads to the upper cable-car station on the spur's brow. Below lies the
valley with the town, 37 m lower and open to the sea; wooded hills close it in the north and inland.

The macro shape lives here (height, keep_flat); tools/terrain.py (the terrain thread) adds the
natural detail on top of it.
"""
import functools
import json
import math
import os
import random

SEA_Z = -43.0                 # sea level below the club floor (Unreal -4300 cm): the datum, high water of springs
# The tide only falls from SEA_Z (docs/tides.md; Sea/Tide.h LyudTide mirrors these): low water at neaps and springs.
TIDE_NEAP_LOW = -2.0
TIDE_SPRING_LOW = -4.5
BEACH_W = 25.0                # sand from the water line to the foot of the cliff
DOOR_X = -1.93                # the blast door's centre (layout exit_door.center)

# Map extents (the sky dome is 2800 m around the portal).
X_MIN, X_MAX = -1300.0, 1300.0
Y_MIN, Y_MAX = -900.0, 4200.0     # north of Y 2200 lies the North (tools/north.py, docs/north.md)
SHEET_Y_MAX = 2200.0              # the paper map (tools/ui_map.py, the M page) is the town's sheet: it ends here

# Water line X along the coast, (Y, X) control points: the shore runs north past the club and bends
# out to sea in the north, so the walk out of the door sees the coast run out to a cape ahead on the
# left; the beach right below the club shows from the brow, a few steps left of the path.
SHORE = [(-1400, 460), (-900, 330), (-400, 190), (0, 135), (400, 140), (1000, 175), (1600, 260),
         (2200, 480), (2800, 780), (3300, 905), (3800, 880), (4300, 790), (4900, 690)]


def _catmull(pts, y):
    for i in range(len(pts) - 1):
        if pts[i][0] <= y <= pts[i + 1][0] or i == len(pts) - 2:
            break
    p0 = pts[max(i - 1, 0)][1]
    p1, p2 = pts[i][1], pts[i + 1][1]
    p3 = pts[min(i + 2, len(pts) - 1)][1]
    t = (y - pts[i][0]) / (pts[i + 1][0] - pts[i][0])
    return 0.5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (-p0 + 3 * p1 - 3 * p2 + p3) * t ** 3)


def shore_x(y):
    """Water line X at Y."""
    x = _catmull(SHORE, y)
    return x + _north().shore_shift(y) if y > 1500.0 else x      # the North's coves, river mouth and lava cape


# The coast is a Sambian one: a forested upland ~60 m over the sea ends at the sea in a steep clay
# and sand cliff over a narrow beach. The club is dug into the upland's north slope; its door opens
# on a terrace (the spur) at the club's floor level, from which the cable car goes down into the
# valley with the town. Hills close the valley in the north. The club's corridor plays no part in
# any of it: it runs under the upland, which is high over it everywhere.

TOP_Z = 18.0                      # the upland, over the club's floor (61 m over the sea)
LOW_Z = SEA_Z + 6.0               # the valley floor with the town
NORTH_Z = 12.0                    # the hills beyond the town
CORRIDOR_END_Y = -470.0           # the club's corridor runs this far back under the upland (repeated chunks)
SPUR_C = (-25.0, 75.0)            # the terrace in front of the door: centre, half widths east and north
SPUR_RX, SPUR_RY = 75.0, 105.0
SPUR_FALL = 45.0                  # metres its east and north sides take down to the valley


def _smooth(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3 - 2 * t)


def escarpment_y(x):
    """Y of the middle of the upland's north slope: just behind the door, swinging north inland in
    broad lobes."""
    lobes = 35.0 * math.sin((x + 40.0) / 170.0) * min(1.0, max(-x - 80.0, 0.0) / 200.0)
    return -30.0 + 0.00045 * max(-x - 40.0, 0.0) ** 2 + lobes


def valley(x, y):
    """The valley floor: a few metres over the sea, rising a little inland; behind the town the old dune country
    (tools/east.py) stands on it."""
    h = LOW_Z + 0.006 * max(-x - 100.0, 0.0)
    if x < -700.0:                                   # the old dune country between the town and Topi (tools/east.py)
        return _east().lift(x, y, h)
    return h


def _east():
    import east
    return east


def spur(x, y):
    """0..1: the terrace in front of the door (open to the sea in the west; its east and north
    sides fall to the valley)."""
    return _south().spur(x, y)                       # its natural outline and flanks: tools/south.py


def north_hills(x, y):
    """0..1: the hills beyond the town, rising from Y ~1450."""
    return _smooth((y - 1450.0) / 260.0)


def upland(x, y):
    """0..1: on the upland south of its north slope (80 m wide, steepest in the middle)."""
    return 1.0 - _smooth((y - escarpment_y(x) + 40.0) / 80.0)


# The entrance: a forecourt cut into the hillside in front of the portal, held by two concrete wing
# walls that flare out from the portal's ends (world_mesh.portal draws them).
FORECOURT_LEN = 6.5               # metres out from the portal face
WING_SPLAY = math.tan(math.radians(29.0))


def forecourt_half(d):
    """Half width of the forecourt d metres out from the portal (inside of the wing walls); 0 past it."""
    if d < 0.0 or d > FORECOURT_LEN:
        return 0.0
    return 6.2 + d * WING_SPLAY


def raised(x, y):
    """Metres the land stands over the valley floor here (0 in the valley)."""
    return max(0.0, plateau(x, y) - valley(x, y))


def mound(x, d):
    """The hillside right round the portal (ported from the scene build): 6 m of earth over the door,
    flush with the portal top, falling away on both sides, cut by the forecourt."""
    if 0.0 < d <= FORECOURT_LEN and abs(x) <= forecourt_half(d) + 0.5:
        return 0.0                                   # the drop hides behind the wall (0.45 m thick)
    if d < -60.0 or abs(x) > 37.0:
        return 0.0
    m = 6.0 + min(max(-d, 0.0), 30.0) * 0.08
    if abs(x) <= 6.2:
        return m if d <= 0.0 else 0.0
    front = min((abs(x) - 6.2) * 1.1, 4.0)
    k = min(1.0, max(0.0, (abs(x) - 12.0) / 25.0))
    m *= 1 - k * k * (3 - 2 * k)
    t = min(1.0, max(0.0, (d - front) / 7.0))
    return m * (1 - t * t * (3 - 2 * t))


def forecourt_level(x, d):
    """0..1: how much of the forecourt's floor level (the club's floor, z 0) the ground must keep: 1
    between the wing walls, fading out over 4 m past their ends."""
    if d <= 0.0:
        return 0.0
    end = forecourt_half(FORECOURT_LEN) + 0.5
    if d <= FORECOURT_LEN and abs(x) <= forecourt_half(d) + 0.5:
        return 1.0
    return (1.0 - _smooth((d - FORECOURT_LEN) / 4.0)) * (1.0 - _smooth((abs(x) - end) / 3.0))


def plateau_south(x, y):
    """The land before the sea cuts it, without the North's own shapes: the valley, raised to the spur, the north
    hills (tools/north.py hills() gives them their height) and the upland."""
    low = valley(x, y)
    top = _north().hills(x, y) if y > 1450.0 else NORTH_Z
    z = max(low, low + (0.0 - low) * spur(x, y), low + (top - low) * north_hills(x, y))
    # the upland's north slope ends just past the door: its tail must not lift the forecourt over the
    # club's floor (it stood 0.7 m over the threshold and the player had to jump out)
    z = z + (TOP_Z - z) * upland(x, y) * (1.0 - forecourt_level(x, y)) if TOP_Z > z else z
    if abs(x) <= 37.0 and -60.0 <= y <= 12.0:        # the hillside right round the portal
        z = max(z, mound(x, y))
    return _south().shape(x, y, z)                   # the shoulder down to the town, the brook (tools/south.py)


def plateau(x, y):
    """The land before the sea cuts it."""
    z = plateau_south(x, y)
    if y > 1450.0:                                   # the North: the river's valley, volcano country (tools/north.py)
        z = _north().plateau(x, y, z)
    return z


def inland(x, y):
    """Metres inland from the water line (negative = under the sea)."""
    return shore_x(y) - x


BEACH_TOP = SEA_Z + 1.5


def cliff_width(top):
    """Horizontal width of the fall from the land's edge to the beach: a steep face (~53 degrees on
    average, under 60 at its steepest) where the land is high, a low dune bank where it is not."""
    return max(25.0, (top - BEACH_TOP) * 0.75)


def _edge_top(y):
    """The land's height just inside the coast at Y (sets how high and wide the cliff is)."""
    x = shore_x(y) - BEACH_W - 30.0
    return plateau(x, y)


def _city():
    import city_plan                                 # imports this module: load it lazily
    return city_plan


def _north():
    import north                                     # imports this module: load it lazily
    return north


def _river():
    import north_river
    return north_river


def _south():
    import south                                     # the Aton coast (docs/south.md); imports this module: load it lazily
    return south


def height(x, y):
    """Ground height at (X, Y): smooth (the natural detail is tools/terrain.py's); the town's terraces along the
    beach (city_plan); level under the Academgorodok."""
    z = _height(x, y)
    z = _city().height(x, y, z)                      # the town's terraces (tools/city_plan.py, docs/city_plan.md)
    k = academ_flat(x, y)
    return z + (academ_z() - z) * k if k > 0.0 else z


# The tidal flat: a broad gentle sand flat out from the high-water line that the ebb lays bare (~1:80 for
# FLAT_W metres, ~340 m of it dry at spring low water), then the old shelving bed down to 9 m and on to ~15 m (the drop-off). On it, low
# sand bars along the shore with runnels behind them, a few tidal channels winding out to sea that drain
# the flat, and shallow hollows that keep their water at low tide (ALyudSea finds them).
FLAT_W = 350.0
FLAT_SLOPE = 1.0 / 80.0
TIDE_CHANNELS = (-620.0, -180.0, 260.0, 720.0, 1180.0, 1700.0, 1897.0, 2012.0, 2092.0)    # map Y where the channels leave the beach
# (1897 is the river's: tools/north_river.py mouth(), less the channel's own first swing; the last two its delta's
# distributaries, north_river.DISTRIB)
# The Europa hatch's spot on the bed (another thread builds the hatch): 11 m under the datum (6.5 m at the lowest
# spring water), on plain sand ~110 m out from the spring-low waterline off the club's beach, between the railway's bank
# and the next channel north; the bed is kept plain round it (tools/terrain.py sea_keep, no reef or stones)
EUROPA_HATCH = (573.0, 100.0)
EUROPA_HATCH_CLEAR = 30.0
OPEN_BED = -14.8     # the bed's floor out at sea under the datum, m (docs/underwater.md; tools/railway.py's bed past the map)


def _hash01(i, j, k=0):
    h = (i * 73856093) ^ (j * 19349663) ^ (k * 83492791)
    h = (h ^ (h >> 13)) * 0x5bd1e995 & 0xffffffff
    return ((h ^ (h >> 15)) & 0xffffff) / float(0xffffff)


def tidal_flat(d, y):
    """Bed under the datum SEA_Z (metres, negative) at d metres out from the high-water line, map Y y."""
    # the profile: the flat, a soft knee, then the old 6% bed
    k = _smooth((d - FLAT_W + 40.0) / 80.0)
    base = -0.3 - d * FLAT_SLOPE - k * (d - FLAT_W + 40.0) * 0.06 * 0.5 - max(d - FLAT_W - 40.0, 0.0) * 0.03
    # past the old 9 m the bed keeps falling, ever more gently, toward the open Baltic's OPEN_BED (the drop-off
    # beyond the flat: 11 m under the datum ~30 m past the knee, ~14 m some 120 m on); the same slope where it starts
    if base < -9.3:
        deep = -9.3 - OPEN_BED
        base = -9.3 - deep * (1.0 - math.exp((base + 9.3) / deep))
    on = _smooth((d - 25.0) / 50.0) * (1.0 - _smooth((d - FLAT_W - 20.0) / 80.0))
    # bars: narrow crests and broad runnels, ~70 m apart, wavering along the shore
    w = d + 14.0 * math.sin(y / 95.0) + 7.0 * math.sin(y / 31.0 + 1.3)
    bar = (0.5 + 0.5 * math.cos(2.0 * math.pi * w / 70.0)) ** 3 * 0.42 - 0.12
    # channels: winding out to sea, deeper seaward
    ch = 0.0
    for n, cy in enumerate(TIDE_CHANNELS):
        yc = cy + 28.0 * math.sin(d / 55.0 + n * 1.7) + 0.08 * d
        width = 7.0 + d * 0.02
        ch = max(ch, math.exp(-((y - yc) / width) ** 2) * (0.25 + 0.75 * _smooth((d - 30.0) / 240.0)))
    # hollows: a shallow dish or none in each 110 m cell of the flat
    pool = 0.0
    ci, cj = int(math.floor(d / 110.0)), int(math.floor(y / 110.0))
    for i in (ci - 1, ci, ci + 1):
        for j in (cj - 1, cj, cj + 1):
            if _hash01(i, j) < 0.45:
                continue
            pd = (i + 0.2 + 0.6 * _hash01(i, j, 1)) * 110.0
            py = (j + 0.2 + 0.6 * _hash01(i, j, 2)) * 110.0
            r = 9.0 + 14.0 * _hash01(i, j, 3)
            q = ((d - pd) ** 2 + (y - py) ** 2 * 0.6) / (r * r)
            if q < 1.0:
                pool = max(pool, (1.0 - q) ** 2 * (0.25 + 0.3 * _hash01(i, j, 4)))
    return base + on * (bar - 1.1 * ch - pool)


def _height0(x, y):
    s = inland(x, y)
    if s <= 0.0:                                     # sea bed: the tidal flat, then shallow like the Baltic
        return SEA_Z + tidal_flat(-s, y)
    if s <= BEACH_W:
        return SEA_Z - 0.3 + (s / BEACH_W) * 1.8
    top = plateau(x, y)
    w = cliff_width(_edge_top(y))
    if s >= BEACH_W + w:
        return top
    t = (s - BEACH_W) / w
    f = 0.5 * t + 0.5 * t * t * (3 - 2 * t)          # talus at the foot, a rounded brow
    return BEACH_TOP + (top - BEACH_TOP) * f


def _height(x, y):
    z = _height0(x, y)
    if 1700.0 < y < 2150.0 and inland(x, y) > -40.0:     # the river breaks through the beach (tools/north_river.py)
        z = min(z, _river().outlet(x, y))
    return _south().outlet(x, y, z)                  # the brook breaks through the valley's beach (tools/south.py)


def cliff(x, y):
    """0..1: 1 on the sea cliff's face, from the top edge to the foot, where the land is high."""
    s = inland(x, y)
    top = _edge_top(y)
    w = cliff_width(top)
    on = 1.0 - _smooth(abs(s - BEACH_W - w / 2) - w / 2 + 2.0) if BEACH_W - 2 < s < BEACH_W + w + 2 else 0.0
    return on * _smooth((top - BEACH_TOP - 12.0) / 15.0)


def cliff_top(y):
    """X of the sea cliff's top edge at Y."""
    return shore_x(y) - BEACH_W - cliff_width(_edge_top(y))


def is_beach(x, y):
    s = inland(x, y)
    return s <= BEACH_W + 2.0


def normal(x, y, e=0.5):
    hx = (height(x + e, y) - height(x - e, y)) / (2 * e)
    hy = (height(x, y + e) - height(x, y - e)) / (2 * e)
    n = math.sqrt(hx * hx + hy * hy + 1)
    return (-hx / n, -hy / n, 1 / n)


def edge_x(y):
    """X where the land ends and starts falling to the beach (the cliff top)."""
    return cliff_top(y)


# --- the short path out of the club, lined with poplars and maples ---------------------------

PATH_LEN = 120.0


def path_points(step=3.0):
    """Centre line from the apron in front of the door: straight for 20 m, then bending gently
    right, to the upper cable-car station on the brow."""
    pts = []
    y = 3.0
    while y <= PATH_LEN + 0.01:
        b = max(y - 20.0, 0.0)
        pts.append((DOOR_X - 0.0012 * b * b, y))
        y += step
    return pts


def alley_trees():
    """(x, y, species, seed, age) along both sides of the path: poplars and maples taking turns,
    one pair every 13 m from 18 m out to 83 m, young (10..14 years) to keep the leaf count down."""
    out = []
    rnd = random.Random(7)
    pts = path_points(1.0)
    for i, y in enumerate(range(18, 84, 13)):
        cx, cy = min(pts, key=lambda p: abs(p[1] - y))
        for side in (-1, 1):
            sp = "PyramidalPoplar" if (i + (side > 0)) % 2 == 0 else "Maple"
            out.append((cx + side * (4.2 + rnd.uniform(-0.3, 0.3)), cy + rnd.uniform(-0.8, 0.8), sp,
                        100 + len(out), round(rnd.uniform(10.0, 14.0), 1)))
    return out


# --- the cable car (the transport thread's network: tools/transport.py, docs/transport.md) ------------------
# The metro of cable cars is authored in Content/Transport/network.json and resolved against the terrain by
# tools/transport.py into network_built.json; here only what the map needs from it: where the stations and pylons stand
# (kept flat, kept free of trees and houses). STATION_UP is Aton on the spur's brow (the club's station, where the
# path ends), STATION_DOWN the Akademgorodok's station on the town's south edge.

_TRANSPORT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "unreal", "Lyudmilovsk", "Content", "Transport")


@functools.lru_cache(maxsize=1)
def _network():
    with open(os.path.join(_TRANSPORT, "network.json")) as f:
        return json.load(f)


@functools.lru_cache(maxsize=1)
def _network_built():
    try:
        with open(os.path.join(_TRANSPORT, "network_built.json")) as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


def _station_at(sid):
    return tuple(next(s["at"] for s in _network()["stations"] if s["id"] == sid))


STATION_UP = _station_at("aton")
STATION_DOWN = _station_at("academ")
STATION_FLAT = 17.0               # metres kept flat round a station (its platform, stair and lift)


def cable_car():
    """The network as the map sees it: {'stations': [(x, y), ...], 'towers': [(x, y), ...] (every pylon),
    'lines': [[(x, y), ...] per line, its supports from the first stop to the last]}, and for the older readers
    'upper', 'lower' (STATION_UP, STATION_DOWN) and 'supports' [(x, y, rope z), ...] of the line between them.
    Pylons come from network_built.json (made by tools/transport.py); before it exists, none."""
    b = _network_built()
    stations = [tuple(s["at"]) for s in _network()["stations"]]
    out = {"stations": stations, "towers": [], "lines": [], "upper": STATION_UP, "lower": STATION_DOWN,
           "supports": [(STATION_UP[0], STATION_UP[1], 4.0), (STATION_DOWN[0], STATION_DOWN[1], -4.0)]}
    if not b:
        return out
    out["towers"] = [(p["x"], p["y"]) for ln in b["lines"] for p in ln["pylons"]]
    # the stations' towers and vestibules (docs/transport.md "Stations v2"): (x, y, podium radius, clear radius) in metres;
    # the podium's ground is kept flat, the vestibule's reach free of trees
    out["vestibules"] = []
    for s in b["stations"]:
        v = s.get("vestibule")
        if v:
            c = v.get("core", v["at"])
            out["vestibules"].append((c[0], c[1], v.get("podium_r", 7.0), v.get("clear_r", 13.0)))
    out["lines"] = [[(p[0], p[1]) for p in ln["supports"]] for ln in b["lines"]]
    for ln in b["lines"]:
        sup = [tuple(p) for p in ln["supports"]]
        ia = min(range(len(sup)), key=lambda i: math.hypot(sup[i][0] - STATION_UP[0], sup[i][1] - STATION_UP[1]))
        ib = min(range(len(sup)), key=lambda i: math.hypot(sup[i][0] - STATION_DOWN[0], sup[i][1] - STATION_DOWN[1]))
        if math.hypot(sup[ia][0] - STATION_UP[0], sup[ia][1] - STATION_UP[1]) < 15 and \
                math.hypot(sup[ib][0] - STATION_DOWN[0], sup[ib][1] - STATION_DOWN[1]) < 15:
            a, z = sorted((ia, ib))
            out["supports"] = sup[a:z + 1] if ia < ib else list(reversed(sup[a:z + 1]))
    return out


# --- the Academgorodok before the town (blender/academgorodok, docs/academgorodok) ----------------
# The ensemble of Laboratory No. 2 (Moscow, 1945-48) stands where the cable car brings you down: its
# square opens towards the lower station, its two gates lead on into the town. Its own frame (the
# Blender build's): x east, y north, origin at the middle house's centre; here its "east" (the
# square) faces the station.

ACADEM_SQUARE_END = 80.0          # the ensemble's x where its square meets the street
ACADEM_GAP = 26.0                 # from the street in front of the square to the lower station
ACADEM_YAW = math.radians(-8.0)   # turn of the ensemble's x axis from map -Y (south), with the town grid
ACADEM_RECT = (-60.0, 110.0, -115.0, 115.0)     # ensemble x0, x1, y0, y1 kept free of houses and level


def academ():
    """(X, Y, yaw) of the ensemble's origin; yaw turns its x axis (east) onto the map: x -> map
    (sin yaw, -cos yaw), its y axis (north) -> (-cos yaw, -sin yaw), both in map X (west), Y (north)."""
    sx, sy = STATION_DOWN
    ex, ey = math.sin(ACADEM_YAW), -math.cos(ACADEM_YAW)
    d = ACADEM_SQUARE_END + ACADEM_GAP
    return (sx - ex * d, sy - ey * d, ACADEM_YAW)


def academ_local(x, y):
    """Map (X, Y) -> the ensemble's (x east, y north)."""
    ox, oy, yaw = academ()
    dx, dy = x - ox, y - oy
    ex, ey = math.sin(yaw), -math.cos(yaw)
    nx, ny = -math.cos(yaw), -math.sin(yaw)
    return (dx * ex + dy * ey, dx * nx + dy * ny)


def academ_to_map(lx, ly):
    ox, oy, yaw = academ()
    return (ox + lx * math.sin(yaw) - ly * math.cos(yaw), oy - lx * math.cos(yaw) - ly * math.sin(yaw))


def academ_flat(x, y):
    """1 on the ensemble's ground (its rectangle), falling to 0 over 25 m."""
    lx, ly = academ_local(x, y)
    x0, x1, y0, y1 = ACADEM_RECT
    d = max(x0 - lx, lx - x1, y0 - ly, ly - y1)
    return _ramp(d, 0.0, 25.0)


def academ_tree_free(x, y):
    """True where forest trees must not stand: the ensemble's ground (its own garden is planted by
    import_academgorodok.py). The sight line to it is not cut here but drawn by the cover (academ_view_cover)."""
    return academ_flat(x, y) > 0.0


ACADEM_VIEW_FROM = (-147.0, 346.0)    # half way down the rope
# The sight line from the cable car's descent over the lower station to the middle house's front, so the ensemble
# shows as you arrive. It was cut by forests()' 40 m cells (square holes); now the cover opens it like a glade the
# wood never closed: no tree within ACADEM_VIEW_EDGE[0] -+ [1] m of the line (a lobed edge, its noise every [2] m),
# thickening to the wood's own over [3] m, untouched beyond ACADEM_VIEW_OUT; a lone tree here and there in the opening
# (ACADEM_VIEW_LONE: on a [0] m lattice, that share of its nodes where the wood would stand, none nearer the line than
# [2] m, a hump [3] m round). The opening is as wide as the trees it leaves out are as many as the old square holes
# left out (the cells cut whole tiles of the brook's alders, up to ~110 m from the line): wide and soft.
ACADEM_VIEW_EDGE = (62.0, 10.0, 55.0, 68.0)
ACADEM_VIEW_OUT = 140.0
ACADEM_VIEW_LONE = (16.0, 0.5, 16.0, 7.0)
# under the rope: no tree whose top could reach a cabin. Within CABIN_CLEAR[0] m of the line's middle (the tracks 4.5 m
# out, the cabin 1.24 m beyond, a crown's reach and a margin), easing over [1] m more, wherever the cabin's belly
# (rope - grip 4.006 - belly 0.3, Content/Transport/kit.json) is less than [2] m over the ground: the tallest tree of
# the woods there (the alders' aspens, 24 m x 1.08 ScaleSpread) and a margin.
CABIN_CLEAR = (14.0, 6.0, 31.0)


def _seg_dist(x, y, p, q):
    """(distance from (x, y) to segment p-q, t along it 0..1)."""
    dx, dy = q[0] - p[0], q[1] - p[1]
    t = max(0.0, min(1.0, ((x - p[0]) * dx + (y - p[1]) * dy) / (dx * dx + dy * dy)))
    return math.hypot(x - p[0] - dx * t, y - p[1] - dy * t), t


def _academ_view_line():
    return (ACADEM_VIEW_FROM, STATION_DOWN, academ_to_map(7.25, 1.5))


def academ_view_dist(x, y):
    """Distance (m) from (x, y) to the sight line (ACADEM_VIEW_FROM - the lower station - the middle house)."""
    a, s, n = _academ_view_line()
    return min(_seg_dist(x, y, a, s)[0], _seg_dist(x, y, s, n)[0])


def _vnoise(x, y, cell, k):
    """Smooth value noise 0..1."""
    fx, fy = x / cell, y / cell
    ix, iy = math.floor(fx), math.floor(fy)
    tx, ty = _smooth(fx - ix), _smooth(fy - iy)
    a = _hash01(ix, iy, k) + (_hash01(ix + 1, iy, k) - _hash01(ix, iy, k)) * tx
    b = _hash01(ix, iy + 1, k) + (_hash01(ix + 1, iy + 1, k) - _hash01(ix, iy + 1, k)) * tx
    return a + (b - a) * ty


@functools.lru_cache(maxsize=1)
def _rope_line():
    """[(x, y, cabin belly z), ...] every ~4 m along the line between Aton and the Akademgorodok (cable_car()'s
    supports, sagged as tools/transport.py _sagged does)."""
    sag = _network()["defaults"].get("sag", 0.012)
    sup = cable_car()["supports"]
    out = []
    for (ax, ay, az), (bx, by, bz) in zip(sup, sup[1:]):
        span = math.hypot(bx - ax, by - ay)
        n = max(1, int(span / 4.0))
        for i in range(0 if not out else 1, n + 1):
            t = i / n
            z = az + (bz - az) * t - 4.0 * t * (1.0 - t) * span * sag
            out.append((ax + (bx - ax) * t, ay + (by - ay) * t, z - 4.006 - 0.3))
    return out


def cabin_clear(x, y):
    """0..1: 0 where a tree could reach a passing cabin (CABIN_CLEAR), 1 where it cannot."""
    line = _rope_line()
    best = 1.0
    reach = CABIN_CLEAR[0] + CABIN_CLEAR[1]
    for (px, py, bz), (qx, qy, qz) in zip(line, line[1:]):
        if abs(x - px) > reach + 5.0 or abs(y - py) > reach + 5.0:
            continue
        d, t = _seg_dist(x, y, (px, py), (qx, qy))
        if d >= reach:
            continue
        belly = bz + (qz - bz) * t
        if belly - height(x, y) < CABIN_CLEAR[2]:
            best = min(best, _smooth((d - CABIN_CLEAR[0]) / CABIN_CLEAR[1]))
    return best


def academ_view_cover(x, y):
    """0..1: the share of the woods' trees the sight line to the Akademgorodok leaves standing (ACADEM_VIEW_*);
    exactly 1 farther than ACADEM_VIEW_OUT from it. world_map.forest_cover."""
    a, s, n = _academ_view_line()
    if not (min(a[0], s[0], n[0]) - ACADEM_VIEW_OUT < x < max(a[0], s[0], n[0]) + ACADEM_VIEW_OUT and
            min(a[1], s[1], n[1]) - ACADEM_VIEW_OUT < y < max(a[1], s[1], n[1]) + ACADEM_VIEW_OUT):
        return 1.0
    d = academ_view_dist(x, y)
    if d >= ACADEM_VIEW_OUT:
        return 1.0
    e0, lobe, cell, soft = ACADEM_VIEW_EDGE
    # the edge: big lobes and bays, a finer fray on them
    n1 = 0.7 * _vnoise(x, y, cell, 611) + 0.3 * _vnoise(x, y, cell * 0.4, 612)
    edge = e0 + lobe * (2.0 * n1 - 1.0)
    c = _smooth((d - edge) / soft)
    # a lone tree here and there in the opening, on nodes of the cover's own 8 m lattice (tools/forest_cover.py STEP, from
    # X_MIN, Y_MIN; every other one) so the game's bilinear mask keeps its hump
    lc, share, near, r = ACADEM_VIEW_LONE
    if c < 1.0 and d > near:
        i, j = math.floor((x - X_MIN) / lc), math.floor((y - Y_MIN) / lc)
        for ii in (i, i + 1):
            for jj in (j, j + 1):
                if _hash01(ii, jj, 613) < share:
                    lx, ly = X_MIN + ii * lc, Y_MIN + jj * lc
                    if academ_view_dist(lx, ly) > near and _forest_cover(lx, ly) > 0.3:
                        c = max(c, 1.0 - _smooth(math.hypot(x - lx, y - ly) / r))
    if c <= 0.0:
        return 0.0
    return c * cabin_clear(x, y)


# --- the diner by the lower station (blender/diner, docs/diner.md) ------------------------------
# A 1940 Sterling Streamliner lunch car (the Modern Diner, Pawtucket RI) across the street from the
# station, on the ensemble's grid: its own frame is the ensemble's turned by nothing, origin DINER_LOCAL
# (ensemble metres); x along the car (+x the rounded end, away from the square), its street front (-y)
# toward the station.
DINER_LOCAL = (124.0, 34.0)


def diner():
    """(X, Y, yaw) of the diner's origin on the map; yaw as academ()'s."""
    x, y = academ_to_map(*DINER_LOCAL)
    return (x, y, ACADEM_YAW)


def diner_to_map(dx, dy):
    """The diner's frame (metres) -> map (X, Y)."""
    return academ_to_map(DINER_LOCAL[0] + dx, DINER_LOCAL[1] + dy)


@functools.lru_cache(maxsize=1)
def academ_z():
    ox, oy, _ = academ()
    return round(_height(ox, oy), 2)


# --- the town in the lowland ------------------------------------------------------------------

TOWN_CENTER = (-330.0, 900.0)     # the square
TOWN_R = 560.0
TOWN_ROT = math.radians(8.0)      # street grid turned a little off north


def town():
    """The town's buildings, (x, y, yaw, w, d, floors, kind). None for now: the placeholder houses
    are gone (Dima, 2026-10-25) and only the Academgorodok stands in the valley; the town's ground
    stays level (keep_flat) for whatever replaces them."""
    return []


# Forests: AProceduralForest actors (the plants thread). Each actor bakes its own trees, so the map
# has a dozen big ones rather than many small. mix -> [(species, weight, young age, mature age)].
FOREST_MIX = {
    # an old, wild Baltic forest: tall pines and spruce over birch and rowan
    "old": [("ScotsPine", 0.45, 20, 80), ("NorwaySpruce", 0.3, 15, 70), ("SilverBirch", 0.15, 12, 45),
            ("Rowan", 0.1, 8, 25)],
    "dune": [("DunePine", 0.7, 10, 35), ("Juniper", 0.2, 10, 30), ("SeaBuckthorn", 0.1, 6, 12)],
    "wet": [("BlackAlder", 0.5, 10, 35), ("Aspen", 0.25, 10, 30), ("DownyBirch", 0.25, 10, 30)],
    "town": [("Maple", 0.25, 12, 40), ("Apple", 0.2, 10, 30), ("SilverBirch", 0.2, 10, 35),
             ("PyramidalPoplar", 0.15, 12, 35), ("Rowan", 0.2, 8, 25)],
}
FOREST_TILE = (260.0, 240.0)      # one AProceduralForest per tile (each actor bakes its own trees)
FOREST_SPACING = 5.0              # an old forest: a tree every ~5 m


def _tiles(x0, x1, y0, y1):
    nx = max(1, round((x1 - x0) / FOREST_TILE[0]))
    ny = max(1, round((y1 - y0) / FOREST_TILE[1]))
    hx, hy = (x1 - x0) / nx / 2, (y1 - y0) / ny / 2
    for i in range(nx):
        for j in range(ny):
            yield x0 + hx * (2 * i + 1), y0 + hy * (2 * j + 1), hx, hy


FOREST_CELL = 40.0                # carving grid for keeping trees out of places (metres)


def _tree_free(x, y):
    """True where no forest tree may stand (the Academgorodok's ground; the sight line to it is the cover's)."""
    free = globals().get("academ_tree_free")
    return bool(free and free(x, y)) or _city().tree_free(x, y) or (y > 1450.0 and _north().tree_free(x, y)) or \
        (y < 400.0 and _south().tree_free(x, y))


def _carve(x, y, hx, hy):
    """The tile as rectangles (x, y, hx, hy) without the cells where trees must not stand: the tile
    itself when nothing in it is kept free, else row runs of FOREST_CELL cells."""
    nx = max(1, int(round(2 * hx / FOREST_CELL)))
    ny = max(1, int(round(2 * hy / FOREST_CELL)))
    cw, ch = 2 * hx / nx, 2 * hy / ny
    x0, y0 = x - hx, y - hy

    def blocked(i, j):
        return any(_tree_free(x0 + (i + fu) * cw, y0 + (j + fv) * ch)
                   for fu in (0.0, 0.5, 1.0) for fv in (0.0, 0.5, 1.0))

    grid = [[blocked(i, j) for i in range(nx)] for j in range(ny)]
    if not any(any(r) for r in grid):
        return [(x, y, hx, hy)]
    rects = []
    for j, row in enumerate(grid):
        i = 0
        while i < nx:
            if row[i]:
                i += 1
                continue
            k = i
            while k < nx and not row[k]:
                k += 1
            rects.append((x0 + (i + k) * cw / 2, y0 + (j + 0.5) * ch, (k - i) * cw / 2, ch / 2))
            i = k
    return rects


def forest_cover(x, y):
    """0..1: the share of a forest tile's trees that stand at (x, y); 1 where the tiles' own rectangles are the wood.
    The woods with natural outlines are drawn here: the tiles there only say which wood grows where. The game reads
    it as Content/World/forest_cover.fcv (tools/forest_cover.py; AProceduralForest drops the trees it leaves out).
    The sight line from the cable car to the Akademgorodok opens the woods it crosses (academ_view_cover)."""
    c = _forest_cover(x, y)
    if c > 0.0:
        v = academ_view_cover(x, y)
        if v < 1.0:
            return c * v
    return c


def _forest_cover(x, y):
    if y < 400.0:                                    # the brook's alders, the old orchard (tools/south.py)
        c = _south().cover(x, y)
        if c is not None:
            return c
    east = _east()                                   # the east and south-east (tools/east.py)
    if east.claims(x, y):                            # (giving out short of the North's edge: north.south_edge)
        # (the old forest's and the dune pines' overlapping tiles are evened out in east.wood: east._tile_even)
        return east.wood(x, y) * _north().south_edge(x, y)
    return _north().cover(x, y) if y > 1450.0 else 1.0


EAST_OLD = (-1160.0, -700.0, 0.75)    # the dune country's tiles (forests): x from, x to, density; they overlap
EAST_DUNE = (X_MIN, -1040.0, 0.45)    # between X -1160 and -1040 (forest_cover thins the overlap)


def forests():
    """(x, y, half_x, half_y, mix, count, spacing, min_z, max_z, seed) in metres. The trees are traced
    onto the ground, skip steep ground, anything outside min_z..max_z and actors tagged NoTree, so the
    tiles can overlap the open ground around them."""
    out = []
    seed = [0]                                       # one per tile as laid out, however it is carved

    def add(x, y, hx, hy, mix, z0, z1, density=1.0, carve=True):
        # never in the sea or on the beach: the tile stops short of the beach on its seaward side, and
        # trees only stand above the beach's top
        land = min(shore_x(y - hy + k * hy / 4.0) for k in range(9)) - BEACH_W - 3.0
        if x + hx > land:
            x1 = land
            x0 = x - hx
            if x1 - x0 < 20.0:
                return
            x, hx = (x0 + x1) / 2, (x1 - x0) / 2
        z0 = max(z0, BEACH_TOP + 1.0)
        seed[0] += 1
        for cx, cy, chx, chy in (_carve(x, y, hx, hy) if carve else [(x, y, hx, hy)]):
            count = int(4 * chx * chy / FOREST_SPACING ** 2 * 0.8 * density)
            out.append((cx, cy, chx, chy, mix, count, FOREST_SPACING, z0, z1, seed[0]))

    # the upland: thick old forest from the cliff top inland, over the club and up its north slope
    for x, y, hx, hy in _tiles(X_MIN, cliff_top(-300) - 5, Y_MIN, -40.0):
        add(x, y, hx, hy, "old", TOP_Z - 14.0, 100.0)
    for x, y, hx, hy in _tiles(X_MIN, -560.0, -40.0, 400.0):     # its north slope swings north inland
        add(x, y, hx, hy, "old", LOW_Z + 8.0, 100.0)
    # the North (tools/north.py): from the town's edge the woods are drawn by a cover mask (forest_cover), not by
    # the tiles' rectangles: old forest on the ridge, galleries along the river, stone birch groves; then the shrubs
    # over the meadows
    N = _north()
    FOREST_MIX.update(N.FOREST_MIX)
    for x, y, hx, hy, mix, density, z0, z1 in N.forests(_tiles):
        # north of the woods the North's cover leaves out what _carve's 40 m cells did, with natural edges
        add(x, y, hx, hy, mix, z0, z1, density, carve=y - hy < N.WOODS_Y[1] - 1.0)
    # the old dune country behind the town (tools/east.py): the tiles only say where trees may stand and of what
    # kind; east.wood() thins them into woods on the ridges, heath in the slacks and a front with no straight line
    # in it. Old forest toward the town, dune pines and juniper toward Topi's sand, mixed where the two overlap.
    for x, y, hx, hy in _tiles(EAST_OLD[0], EAST_OLD[1], 400.0, _east().Y_NORTH):
        add(x, y, hx, hy, "old", LOW_Z + 4.0, 100.0, EAST_OLD[2])
    for x, y, hx, hy in _tiles(EAST_DUNE[0], EAST_DUNE[1], 400.0, _east().Y_NORTH):
        add(x, y, hx, hy, "dune", LOW_Z + 4.0, 100.0, EAST_DUNE[2])
    # the dune bank along the valley's beach
    # the town's street trees: an irregular row along each terrace, 12 m in front of its wall (docs/city_plan.md)
    for x, y, hx, hy, z0, z1 in _city().tree_strips():
        add(x, y, hx, hy, "town", z0, z1, 1.0)
    # (the valley's dune bank, wet copses and sparse town trees are gone: the town's terraces stand there now,
    # docs/city_plan.md; its parks and streets are planted by the town's own plants)
    # the Aton coast (tools/south.py): alders along the brook, the old orchard, the copse under the headland; last,
    # so the tiles before them keep their seeds
    # (the tiles of a row the sight line to the Akademgorodok crosses are one: the cover opens it, academ_view_cover;
    # the merged tile keeps the first one's seed, the others' seeds are skipped, so every tile after keeps its own)
    south = _view_merged(list(_south().forests(_tiles)))
    for t, _n in south:
        if t is None:
            seed[0] += 1
            continue
        x, y, hx, hy, mix, density, z0, z1 = t
        add(x, y, hx, hy, mix, z0, z1, density)
    return out


def _view_merged(tiles):
    """[(tile or None, n), ...] for forests(): the tiles (x, y, hx, hy, mix, density, z0, z1) that come within
    ACADEM_VIEW_OUT of the sight line to the Akademgorodok and stand side by side in a row (same y, height, kind and
    z range) become one tile, at the first one's place in the list (None at the others'), so the cover's opening and
    its edge run through one wood rather than stopping on a tile's border (and the row is fewer actors)."""
    def near(t):
        x, y, hx, hy = t[:4]
        k = 8
        return any(academ_view_dist(x - hx + 2 * hx * i / k, y - hy + 2 * hy * j / k) < ACADEM_VIEW_OUT
                   for i in range(k + 1) for j in range(k + 1))

    hit = [near(t) for t in tiles]
    out = [(t, 1) for t in tiles]
    done = set()
    for a, ta in enumerate(tiles):
        if not hit[a] or a in done:
            continue
        key = (ta[1], ta[3]) + tuple(ta[4:])
        run = [a]
        while True:                                  # grow the run east and west by tiles touching it edge to edge
            lo = min(tiles[k][0] - tiles[k][2] for k in run)
            hi = max(tiles[k][0] + tiles[k][2] for k in run)
            more = [b for b, tb in enumerate(tiles) if hit[b] and b not in run and b not in done and
                    (tb[1], tb[3]) + tuple(tb[4:]) == key and
                    (abs(tb[0] + tb[2] - lo) < 1e-6 or abs(tb[0] - tb[2] - hi) < 1e-6)]
            if not more:
                break
            run += more
        if len(run) < 2:
            continue
        run.sort()
        lo = min(tiles[k][0] - tiles[k][2] for k in run)
        hi = max(tiles[k][0] + tiles[k][2] for k in run)
        out[run[0]] = (((lo + hi) / 2, ta[1], (hi - lo) / 2) + tuple(ta[3:]), len(run))
        for k in run[1:]:
            out[k] = (None, 0)
        done.update(run)
    return out


# --- Baltic plants and grass near the club (the plants thread's AProceduralPlant / AProceduralGrass) ---

def coast_plants():
    """(x, y, species, seed, age) of the real trees and shrubs around the club: Scots pines on the
    hillside over the portal, dune pines and juniper on the spur toward the cliff, sea buckthorn on
    the beach at the cliff's foot, a rowan and an aspen past the alley, before the station. Few on
    purpose: every procedural tree is up to ~1.5M triangles up close; further off the forests take over."""
    rnd = random.Random(21)
    out = []

    def add(x, y, sp, age):
        out.append((x, y, sp, 300 + len(out), round(age * rnd.uniform(0.85, 1.15), 1)))

    for x, y in ((-12, -18), (14, -26), (-16, -48), (10, -60)):
        add(x + rnd.uniform(-2, 2), y + rnd.uniform(-3, 3), "ScotsPine", 45)
    for x, y in ((34, -30), (48, 8), (62, 40), (40, 70), (70, -5), (55, 110)):
        add(x, y, "DunePine", 30)
    for x, y in ((26, 20), (30, 55), (44, -12), (52, 85)):
        add(x, y, "Juniper", 25)
    for y in (-30, 40, 110):
        add(shore_x(y) - BEACH_W + 3 + rnd.uniform(-1, 1), y + rnd.uniform(-4, 4), "SeaBuckthorn", 12)
    end = path_points()[-1]
    add(end[0] - 7, end[1] - 14, "Rowan", 18)
    add(end[0] + 7, end[1] - 20, "Aspen", 25)
    return out + _south().plants()                   # the oak by the lookout, the poplars by the stele... (tools/south.py)


def grass_patches():
    """(x, y, half_x, half_y, species, seed, density, min_z, max_z) in metres, one habitat per patch
    (the terrain's masks decide where each species actually grows): meadow on the spur and the
    hillside over the door with a dense low Turf patch under each, dune grass on the beach under the
    cliff, reed and sedge on the wet valley floor below the cable car's lower station. 60 x 60 m
    patches (~20 000 tufts each), drawn only within 90 m of the camera."""
    out = []
    seed = 500
    for gx in range(-2, 2):                            # the spur and the hillside, -140..100 m across
        for gy in range(-1, 3):                        # -60..180 m along
            x, y = -50 + gx * 60.0, 30 + gy * 60.0
            # one sward over the whole headland the club's door opens on: every square the same species and seed (the
            # tufts' grid, hash and clump noise are the world's, so equal squares join without a line), not a
            # checkerboard of three grasses that went straw and green square by square along the alley in October;
            # red fescue (the coast's own short sward) at the old mix's mean tufts per m2 (9 x 0.78 ~ 9, 6, 6)
            out.append((x, y, 30.0, 30.0, "RedFescue", SPUR_SWARD_SEED, 0.78, LOW_Z - 1.0, 50.0))
            # dense low turf under the meadow grass, for the bird's-eye view from 1-3 m (one seed: no seams either)
            out.append((x, y, 30.0, 30.0, "Turf", 900 + SPUR_SWARD_SEED, 1.0, LOW_Z - 1.0, 50.0))
            seed += 1
    for y in range(-60, 181, 60):                      # the beach under the cliff
        x = shore_x(y) - BEACH_W * 0.5
        out.append((x, y, BEACH_W * 0.5, 30.0, "MarramGrass" if y % 120 else "SeaLymeGrass", seed, 0.8,
                    SEA_Z + 0.4, SEA_Z + 8.0))
        seed += 1
    # the wet valley floor between the spur and the lower station: the Academgorodok's lots round the station are levelled
    # (no water gathers there), its runnels and hollows start past their edge (terrain wetness ~0.3)
    for x, y, sp in ((-240, 195, "CommonReed"), (-180, 230, "SandSedge"), (-120, 215, "SandSedge")):
        out.append((x, y, 30.0, 30.0, sp, seed, 1.0, -100.0, LOW_Z + 2.0))
        seed += 1
    # the reedbed behind the beach where the valley opens to the sea: its runnels are the wettest ground on the map
    # (the reed grows in clumps along them); the starlings' and swallows' roost (docs/bird_life.md)
    x, y, hx, hy = REEDBED
    out.append((x, y, hx, hy, "CommonReed", 731, 2.5, -100.0, LOW_Z + 2.0))
    out += _north().grass_patches()                   # the North's meadows round its places and along its trail
    out += _south().grass_patches()                   # the Aton coast's trails and the brook's banks
    return out


SPUR_SWARD_SEED = 500                 # the headland's squares (grass_patches)
REEDBED = (25.0, 280.0, 60.0, 45.0)   # centre x, y and half sizes, metres


def forest_detail(mix):
    """Extra AProceduralForest properties for a mix's tiles ({} for the default), e.g. a shorter cull distance for the
    North's knee-high shrubs (tools/north.py FOREST_DETAIL)."""
    return dict(_north().FOREST_DETAIL.get(mix, {}))


def grass_patch_settings(species):
    """Extra AProceduralGrass properties for a patch of this species ({} for grass): the herb patches' density, habitat
    (a GrassHabitat name) and age (tools/north.py HERB_PATCH_SETTINGS)."""
    return dict(_north().HERB_PATCH_SETTINGS.get(species, {}))


def _ramp(d, r, soft):
    """1 within r, falling to 0 over soft metres."""
    return min(1.0, max(0.0, (r + soft - d) / soft))


PROMENADE_Y = (450.0, 1250.0)

# The old stair from the town's south end up the spur's north slope to the club's alley (city_plan L-CLUB-STAIR, drawn by
# tools/public_spaces.py): bottom and top (x, y). keep_flat holds the macro height exactly in a corridor along it (the
# zigzag keeps within ~3.3 m of this line), so no gully, knoll or erosion of the terrain build moves the ground under
# a step: the stair is laid on that ground (terrain.macro_z) and stays above it on every build.
CLUB_STAIR = ((20.0, 300.0), (10.0, 175.0))
CLUB_STAIR_KEEP = 5.0             # full within this of the line, fading over CLUB_STAIR_FADE
CLUB_STAIR_FADE = 4.0


def club_stair_dist(x, y):
    """Distance (m) from (x, y) to the club stair's line."""
    (x0, y0), (x1, y1) = CLUB_STAIR
    dx, dy = x1 - x0, y1 - y0
    t = min(1.0, max(0.0, ((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy)))
    return math.hypot(x - x0 - dx * t, y - y0 - dy * t)


def keep_flat(x, y):
    """0..1: how much of the exact macro height must stay (1 = no natural detail on top), for the
    things built on the ground: the apron and the slab path, the cable-car stations and towers, the
    promenade, the town's lots and streets."""
    k = 0.0
    if -2.0 < y < 6.0:
        k = max(k, _ramp(abs(x - DOOR_X), 5.0, 3.0))
    if 0.0 < y < PATH_LEN + 6:
        px = min(path_points(1.0), key=lambda p: abs(p[1] - y))[0]
        k = max(k, _ramp(abs(x - px), 1.8, 2.5))
    cc = cable_car()
    for sx, sy in cc["stations"]:
        k = max(k, _ramp(math.hypot(x - sx, y - sy), STATION_FLAT, 6.0))
    for tx, ty in cc["towers"]:
        k = max(k, _ramp(math.hypot(x - tx, y - ty), 4.0, 3.0))
    for vx, vy, vr, _ in cc.get("vestibules", []):
        k = max(k, _ramp(math.hypot(x - vx, y - vy), vr, 4.0))
    if PROMENADE_Y[0] - 10 < y < PROMENADE_Y[1] + 10:
        k = max(k, _ramp(abs(inland(x, y) - (BEACH_W - 5.0)), 5.0, 3.0))
    # the town: its terraces, walls and streets keep the exact macro height (docs/city_plan.md)
    C = _city()
    s = inland(x, y)
    if s > C.SEAWALL_S - 3.0:
        # the terraces and the upper terrace's built strip (its plots reach ~130 m past W5); the ridge beyond gets its
        # natural detail again
        s_top = C.wall_s(len(C.WALLS) - 1, y) + C.WALL_DEPTH + C.TOP_KEEP
        k = max(k, C.city_mask(y) * _ramp(max(0.0, s - s_top), 0.0, 60.0))
    k = max(k, academ_flat(x, y))
    if 160.0 < y < 315.0 and -10.0 < x < 40.0:
        k = max(k, _ramp(club_stair_dist(x, y), CLUB_STAIR_KEEP, CLUB_STAIR_FADE))
    if y > 1450.0:
        k = max(k, _north().keep_flat(x, y))
    elif y < 380.0:
        k = max(k, _south().keep_flat(x, y))
    return k


def starlings():
    """Where the starlings roost and murmurate at dusk: over their reedbed behind the beach (the bird life's
    murmuration keeps over the land and a coastal strip; the dev actor AStarlingMurmuration is put here too)."""
    return REEDBED[0], REEDBED[1]


def to_unreal(x, y, z, portal_face_y):
    """Map metres -> Unreal centimetres."""
    return (x * 100.0, portal_face_y + y * 100.0, z * 100.0)
