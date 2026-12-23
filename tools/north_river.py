"""The river of the North (река): a braided gravel river like Kamchatka's (the Avacha above its mouth), in a wide open
valley between the town's woods and volcano country. It is born as seeps and springs at the foot of the Topi's dune on
the map's east edge, gathers into channels that part and join round gravel bars and alder islands, and reaches the sea
through a gap in the cliffs. Pure Python; tools/north.py hooks it into the land (apply), the masks (gravel), the woods
(island) and north.json (water, threads, bridges). docs/north.md.

Frame: map metres (X west, Y north). The river runs from east to west: s = metres along its middle line from the
east edge, v = metres off it (positive on the north side).
"""
import bisect
import functools
import math

import north_land as L

SEA_Z = -43.0
# the valley's middle line, east to west (X must grow all the way)
COURSE = [(-1330.0, 2050.0), (-1185.0, 2040.0), (-1010.0, 2085.0), (-800.0, 2030.0), (-590.0, 1985.0), (-360.0, 2040.0),
          (-110.0, 2030.0), (120.0, 1975.0), (300.0, 1945.0), (400.0, 1935.0), (520.0, 1930.0)]
SOURCE_X = -1185.0              # the seeps under the dune: no open water east of this
MOUTH_X = 330.0                 # about where the water line is
FLOOR = (-15.0, -22.5, -42.6)   # the valley floor at the east edge, at the source, at the mouth
HALF = [(0.0, 26.0), (0.18, 62.0), (0.45, 100.0), (0.75, 128.0), (1.0, 185.0)]   # the gravel plain's half width down the river
WATER = -0.3                    # the water sheet under the floor's datum: channels dip below it, bars stand over it
WATER_SHORE = 6.0               # the sheet keeps to the plain this many metres inland of the water line (the beach's slope)
BANK = (8.0, 2.2)               # the cut bank at the plain's edge: metres wide, metres high
TERRACE = (30.0, 60.0)          # the low terrace behind it (old flood plain): its width wanders between these
BLUFF = (0.4, 0.52)             # the south side's slope (the river undercuts it: 22..27 degrees)
SIDE = (0.2, 0.3)               # the north side's slope wanders between these (11..17 degrees)
# the channels: (how far across the plain it swings 0..1, long wave m, short wave m, phase, half width m, depth m)
THREADS = [
    (0.50, 330.0, 97.0, 0.3, 7.5, 1.35),       # the main stream
    (0.85, 250.0, 71.0, 2.1, 4.5, 0.95),       # the second one
]
BRAID = (190.0, 34.0, 4.2, 0.78)                # the braids: a bar's length and width m, a braid's half width m, depth m
BRIDGE_DEPTH = 0.45                             # water deeper than this over the crossing gets a footbridge (m)
BAR = (0.95, 9.0)                               # a bar's crest over the datum at its most, m; metres from a channel's
                                                # edge to the crest (convex backs: steep at the water, broad on top)
# the river's head under Topi's dune (map X ~-1225, docs/north.md "The river's head"): the dune's sand runs down onto
# the plain and its banks from the foot (tools/topi.py foot_x), the seeps' beds dark wet sand: (metres it reaches at
# least, more where it wanders, metres outside the plain's edge it covers the bank and terrace)
FOOT_SAND = (75.0, 55.0, 15.0)
# the delta (the last ~330 m: the plain sinks to the sea, its bars turn to sand, the water spreads into distributaries
# fanning out to the bay's shore): the reach where it starts and where it is whole
DELTA = (0.79, 0.95)
# the distributaries: (parent thread, reach where it leaves it, map Y where it meets the bay's shore, half width m
# there, depth m). Each leaves its parent's line slowly and swings out to the shore over the delta
DISTRIB = [
    (1, 0.80, 2092.0, 5.5, 0.95),               # the north one, along the delta's north side to the bay's far shore
    (1, 0.88, 2012.0, 4.5, 0.85),
    (0, 0.86, 1812.0, 4.0, 0.8),                # the south one, under the south headland
]


def _smooth(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3 - 2 * t)


@functools.lru_cache(maxsize=1)
def line():
    """The middle line sampled every ~8 m: lists xs, ys, ss (metres along)."""
    pts = COURSE
    xs, ys = [], []
    for i in range(len(pts) - 1):
        p0, p1, p2, p3 = pts[max(i - 1, 0)], pts[i], pts[i + 1], pts[min(i + 2, len(pts) - 1)]
        n = max(2, int(math.hypot(p2[0] - p1[0], p2[1] - p1[1]) / 8.0))
        for k in range(n):
            t = k / n
            f = lambda a, b, c, d: 0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (-a + 3 * b - 3 * c + d) * t ** 3)
            xs.append(f(p0[0], p1[0], p2[0], p3[0]))
            ys.append(f(p0[1], p1[1], p2[1], p3[1]))
    xs.append(pts[-1][0])
    ys.append(pts[-1][1])
    ss = [0.0]
    for k in range(1, len(xs)):
        ss.append(ss[-1] + math.hypot(xs[k] - xs[k - 1], ys[k] - ys[k - 1]))
    assert all(b > a for a, b in zip(xs, xs[1:])), "the river's course must run west all the way"
    return xs, ys, ss


@functools.lru_cache(maxsize=1)
def _cos():
    """Per point of the middle line: the cosine of its angle to the X axis (what turns metres along Y into metres
    across the valley)."""
    xs, ys, _ = line()
    out = []
    for i in range(len(xs)):
        a, b = max(0, i - 1), min(len(xs) - 1, i + 1)
        out.append((xs[b] - xs[a]) / math.hypot(xs[b] - xs[a], ys[b] - ys[a]))
    return out


def _seat(x):
    xs, _, _ = line()
    k = min(len(xs) - 2, max(0, bisect.bisect_right(xs, x) - 1))
    return k, min(1.0, max(0.0, (x - xs[k]) / (xs[k + 1] - xs[k])))


def locate(x, y):
    """(s, v) of a map point: metres along the middle line and off it (north positive). The line runs west all the
    way, so a point belongs to the line's point of the same X (never a jump, however far off the point lies)."""
    xs, ys, ss = line()
    cs = _cos()
    k, t = _seat(x)
    return ss[k] + (ss[k + 1] - ss[k]) * t, (y - ys[k] - (ys[k + 1] - ys[k]) * t) * (cs[k] + (cs[k + 1] - cs[k]) * t)


def at(s):
    """(x, y, nx, ny) on the middle line at s: the point, and the step on the map that is a metre of v (north)."""
    xs, ys, ss = line()
    cs = _cos()
    i = min(len(ss) - 2, max(0, bisect.bisect_right(ss, s) - 1))
    t = (s - ss[i]) / (ss[i + 1] - ss[i])
    return xs[i] + (xs[i + 1] - xs[i]) * t, ys[i] + (ys[i + 1] - ys[i]) * t, 0.0, 1.0 / (cs[i] + (cs[i + 1] - cs[i]) * t)


@functools.lru_cache(maxsize=1)
def _marks():
    xs, ys, ss = line()
    s_src = ss[bisect.bisect_left(xs, SOURCE_X)]
    s_mouth = ss[bisect.bisect_left(xs, MOUTH_X)]
    return s_src, s_mouth, ss[-1]


def reach(s):
    """0 at the source .. 1 at the mouth."""
    s_src, s_mouth, _ = _marks()
    return (s - s_src) / (s_mouth - s_src)


def floor(s):
    """The gravel plain's datum height at s."""
    s_src, s_mouth, _ = _marks()
    if s <= s_src:
        return FLOOR[0] + (FLOOR[1] - FLOOR[0]) * _smooth(s / s_src)
    t = min(1.0, (s - s_src) / (s_mouth - s_src))
    return FLOOR[1] + (FLOOR[2] - FLOOR[1]) * t


def half(s):
    """Half the gravel plain's width at s."""
    t = reach(s)
    if t <= 0.0:                                         # (the wander too: without it the plain's edge jumped
        h = 26.0 - 10.0 * min(1.0, -t * 8.0)             # ~2.6 m on a ruled line across the valley at the source)
    else:
        t = min(t, 1.0)
        for (t0, h0), (t1, h1) in zip(HALF, HALF[1:]):
            if t <= t1:
                h = h0 + (h1 - h0) * _smooth((t - t0) / (t1 - t0))
                break
    return h * (1.0 + 0.1 * math.sin(s / 140.0 + 1.0) + 0.05 * math.sin(s / 53.0))


def thread_v(k, s):
    """Where channel k runs at s (metres off the middle line)."""
    swing, l1, l2, ph, _, _ = THREADS[k]
    w = max(0.0, half(s) - THREADS[k][4] - 6.0)
    return w * swing * (0.68 * math.sin(s / l1 + ph) + 0.32 * math.sin(s / l2 + 2.3 * ph))


def delta(s):
    """0 above the delta .. 1 where it is whole (DELTA): the plain sinks to the sea, the bars turn to sand."""
    return _smooth((reach(s) - DELTA[0]) / (DELTA[1] - DELTA[0]))


def water_level(s):
    """The water sheet's height over the plain's datum at s (north.json river water: flat across): WATER, held a
    little over the sea's mean at the mouth (so the delta's low bars are awash)."""
    return max(WATER, SEA_Z + 0.25 - floor(s))


@functools.lru_cache(maxsize=1)
def _distrib_ends():
    """Per distributary: (s where it leaves its parent, s where it meets the shore, v there)."""
    import world_map as W                                # imports this module: only at call time
    s_src, s_mouth, _ = _marks()
    out = []
    for parent, r0, y_end, _, _ in DISTRIB:
        s_e, v_e = locate(W.shore_x(y_end) - 3.0, y_end)
        out.append((s_src + r0 * (s_mouth - s_src), s_e, v_e))
    return out


def distrib_v(k, s):
    """Where distributary k runs at s (metres off the middle line), and how far along its way it is (0..1); None
    above where it leaves its parent."""
    parent = DISTRIB[k][0]
    s0, s_e, v_e = _distrib_ends()[k]
    if s < s0:
        return None
    t = min(1.0, (s - s0) / (s_e - s0))
    vp = thread_v(parent, min(s, s_e))
    return vp + (v_e - vp) * _smooth(t ** 0.8) + 6.0 * math.sin(math.pi * t) * math.sin(s / 41.0 + 1.7 * k), t


def _cut(d, w, depth, bank):
    """A channel's bed under the bar's foot: flat across its middle, its banks over bank metres to its edge (d = w)."""
    return depth * (1.0 - _smooth((d - (w - bank)) / bank))


def _braid_n(s, v):
    return L.vnoise(s / BRAID[0], v / BRAID[1], 44) + 0.45 * L.vnoise(s / (0.45 * BRAID[0]) + 9.0, v / (0.45 * BRAID[1]), 45)


def _plain(s, v):
    """What the gravel plain is at (s, v): (relief over the datum, island 0..1, wet 0..1 (under the water sheet),
    water depth m over the bed (0 when dry), sand 0..1 (the bars' tails and the delta: fine stuff over the cobbles)).

    Channels (the threads, the braids, the delta's distributaries) have flat beds and steep banks; between them the
    bars rise from the water's edge on convex backs to a crest up to BAR[0] over the datum, higher and coarser at their
    heads (upstream), low and sandy at their tails; the broadest have stood dry long enough to be islands."""
    gather = _smooth((reach(s) + 0.02) / 0.1)            # at the source the channels are only starting
    dl = delta(s)
    h = half(s)
    wl = water_level(s)
    x, y, nx, ny = at(s)
    px, py = x + nx * v, y + ny * v
    cut, edge_d, dmin = 0.0, 1e9, 1e9
    for k, (_, _, _, _, w, depth) in enumerate(THREADS):
        d = abs(v - thread_v(k, s))
        dmin = min(dmin, d - w)
        edge_d = min(edge_d, d - w)
        # (at the source the bed comes up to the sheet: the water starts in a tongue out of the seeps, not on a line)
        cut = max(cut, _cut(d, w * 1.25, depth * (0.35 * _smooth(reach(s) / 0.035) + 0.65 * gather), 0.45 * w))
    for k, (_, _, _, w, depth) in enumerate(DISTRIB):
        dv = distrib_v(k, s)
        if dv is None:
            continue
        t = dv[1]
        wk = w * (0.4 + 0.6 * t)
        d = abs(v - dv[0])
        edge_d = min(edge_d, d - wk)
        cut = max(cut, _cut(d, wk, depth * (0.55 + 0.45 * t) * _smooth(t / 0.15), 0.5 * wk))
    # the braids: the lesser channels part and join round lens-shaped bars (the zero lines of a noise drawn out along
    # the flow), a few metres wide (measured in metres off the zero line: the noise's slope across), knee-deep
    n = _braid_n(s, v)
    slope = abs(_braid_n(s, v + 1.5) - _braid_n(s, v - 1.5)) / 3.0
    bd = abs(n) / math.sqrt(slope * slope + 0.025 * 0.025)     # never steeper than 1 m a metre, smooth over the bars' crests
    inside = _smooth((h - abs(v) - 4.0) / 14.0) * gather
    wander = 0.5 + 0.5 * L.vnoise(s / 120.0 + 3.1, v / 60.0, 46)
    wb = BRAID[2] * (0.55 + 0.9 * wander) * (1.0 + 0.7 * dl)
    if inside > 0.0:
        edge_d = min(edge_d, bd - wb)
        cut = max(cut, _cut(bd, wb, BRAID[3] * (0.7 + 0.3 * wander) * inside, 0.45 * wb))
    # the delta's runnels: a finer braid of shallow creeks through its low sand bars, the ebb's and the floods' ways
    if dl > 0.0:
        n2 = L.vnoise(s / 85.0 + 5.0, v / 15.0, 48)
        bd2 = abs(n2) / math.sqrt((abs(L.vnoise(s / 85.0 + 5.0, (v + 1.0) / 15.0, 48) - L.vnoise(s / 85.0 + 5.0, (v - 1.0) / 15.0, 48)) / 2.0) ** 2
                                  + 0.05 * 0.05)
        w2 = 1.2 + 1.6 * wander
        edge_d = min(edge_d, bd2 - w2 + 2.0 * (1.0 - dl))
        cut = max(cut, _cut(bd2, w2, 0.45 * dl * _smooth((h - abs(v) - 2.0) / 6.0) * gather, 0.6 * w2))
    # the bar between: from the water's edge up a convex back to its crest; heads (where the braids part: |n| grows
    # downstream) higher and coarse, tails (where they meet again) low and sandy
    lump = L.fbm(px, py, 34.0, 2, 41)
    trend = (abs(_braid_n(s + 12.0, v)) - abs(_braid_n(s - 12.0, v))) / 24.0 * BRAID[0]
    tail = _smooth(-trend / 1.2) * inside
    head = _smooth(trend / 1.2) * inside
    crest = BAR[0] * (0.62 + 0.38 * lump) * (1.0 + 0.2 * head - 0.45 * tail) * (1.0 - 0.62 * dl)
    up = min(1.0, max(0.0, edge_d) / (BAR[1] * (1.0 + 0.6 * tail)))
    # a cut step at the water's edge where the current swings in (a scarp up to ~0.35 m), a gentle slip elsewhere
    scarp = 0.35 * _smooth((L.vnoise(s / 70.0, v / 25.0, 47) - 0.05) / 0.4) * _smooth(max(0.0, edge_d) / 1.6) * (1.0 - dl)
    bar = 0.06 + crest * (1.0 - (1.0 - up) ** 2) + scarp * (1.0 - up) ** 0.5 + 0.12 * lump * up
    # the islands: the broadest bars have stood dry for years: a metre higher, grass and alder on them
    isle = _smooth((dmin - 8.0) / 8.0) * _smooth((edge_d - 4.0) / 6.0) * _smooth((L.fbm(px, py, 150.0, 2, 43) + 0.3) / 0.3) \
        * inside * (1.0 - dl)
    bar += 0.95 * isle
    relief = bar - cut
    depth = max(0.0, wl - relief)
    sand = max(0.85 * tail * (1.0 - head), 0.85 * dl, 0.45 * _smooth((-lump - 0.25) / 0.3) * up)
    return relief, isle, _smooth((wl - relief + 0.02) / 0.12), depth, min(1.0, sand) * (1.0 - isle)


def foot_sand(x, y):
    """0..1: Topi's sand on the river's head: 1 at the dune's foot (where Topi's own sand comes up out of the map's
    ground, the same colour: docs/topi.md Topi.FootBlend), thinning west down the plain over a lobed 75..130 m with
    sand patches among the first cobbles, so the plain does not meet the dune on a ruled line."""
    if x > SOURCE_X + 60.0:
        return 0.0
    import topi                                          # (lazily: topi imports world_map, which imports this)
    d = x - topi.foot_x(y)                               # metres west of the foot, toward the town
    if d <= 0.0:
        return 1.0
    # lobes across the plain, and tongues drawn out along the flow (~7 m across) down the beds and the bars' tails
    reach = FOOT_SAND[0] + FOOT_SAND[1] * (0.5 + 0.5 * L.fbm(x, y, 45.0, 2, 62)) + 28.0 * L.vnoise(x / 38.0, y / 7.0, 65)
    k = 1.0 - d / max(reach, 20.0)
    if k <= 0.0:
        return 0.0
    return _smooth(1.25 * k + 0.45 * L.fbm(x, y, 8.0, 2, 63) - 0.1)


@functools.lru_cache(maxsize=1)
def _band():
    """Per 16 m of X: (lowest, highest Y) a point may have and still be within ~80 m of the gravel plain."""
    xs, ys, ss = line()
    out = {}
    for x, y, s in zip(xs, ys, ss):
        k = int(math.floor(x / 16.0))
        r = half(s) * 1.3 + 90.0
        for q in (k - 1, k, k + 1):
            a, b = out.get(q, (1e9, -1e9))
            out[q] = (min(a, y - r), max(b, y + r))
    return out


def near(x, y):
    """A cheap test: False when (x, y) is surely more than ~60 m outside the gravel plain."""
    b = _band().get(int(math.floor(x / 16.0)))
    return b is not None and b[0] < y < b[1]


@functools.lru_cache(maxsize=8192)
def info(x, y):
    """What the river makes of a map point, or None far from it: dict s, v, e (metres outside the gravel plain, <= 0
    on it), floor, plain relief, island, wet."""
    if not (1600.0 < y < 2760.0):
        return None
    s, v = locate(x, y)
    h = half(s)
    e = abs(v) - h
    if e > 600.0:
        return None
    out = {"s": s, "v": v, "e": e, "half": h, "floor": floor(s), "relief": 0.0, "island": 0.0, "wet": 0.0,
           "above": 1.0, "sand": 0.0, "footbank": 0.0}
    fs = foot_sand(x, y) if e < FOOT_SAND[2] + 4.0 else 0.0
    if fs > 0.0:                                          # the dune's sand on the head's bank and terrace
        # on the banks a fan: widest at the foot, narrowing down the river, its edge in lobes
        w = 3.0 + FOOT_SAND[2] * fs * (0.3 + 0.7 * (0.5 + 0.5 * L.fbm(x, y, 22.0, 2, 66))) + 5.0 * L.fbm(x, y, 9.0, 2, 67)
        out["footbank"] = fs * _smooth((w - e) / 5.0 + 0.25 * L.fbm(x, y, 6.0, 2, 64)) if e > 3.0 else fs
        out["sand"] = 1.0
    if e < 4.0:
        r, isle, wet, _, sand = _plain(s, v)
        edge = _smooth((-e - 0.0) / 10.0)                 # the plain's rim: a strip of dry gravel under the bank
        out["relief"] = r * edge + (0.5 + 0.5 * (water_level(s) - WATER)) * (1.0 - edge)
        out["island"] = isle * edge
        out["wet"] = wet * edge
        out["above"] = out["relief"] - water_level(s)     # metres over the water sheet (< 0 under it)
        out["sand"] = max(sand * edge, fs)
        # the seeps come up out on the sand's tail (wet beds there), the last tens of metres under the dune are dry
        # (the tones only, not the height)
        out["above"] += 0.6 * _smooth((fs - 0.3) / 0.45)
    return out


def apply(x, y, land):
    """The land's height with the valley cut into it: the gravel plain with its channels and bars, the cut bank, the
    low terrace, the valley sides rising to the land as it was."""
    i = info(x, y)
    if i is None:
        return land
    z0 = i["floor"]
    e = i["e"]
    if e <= 0.0:
        cut = z0 + i["relief"]
    else:
        px, py = x, y
        t_w = TERRACE[0] + (TERRACE[1] - TERRACE[0]) * (0.5 + 0.5 * L.fbm(px, py, 260.0, 2, 51))
        k = SIDE[0] + (SIDE[1] - SIDE[0]) * (0.5 + 0.5 * L.fbm(px, py, 330.0, 2, 52))
        if i["v"] < 0.0:                                  # the south side is the undercut one: a steep bluff, the
            t_w *= 0.35                                   # terrace under it only a strip
            k = BLUFF[0] + (BLUFF[1] - BLUFF[0]) * (0.5 + 0.5 * L.fbm(px, py, 330.0, 2, 52))
        bank = BANK[1] * _smooth(e / BANK[0])
        up = max(0.0, e - BANK[0] - t_w)
        # the side eases off the terrace and steepens: a foot slope, then the hill
        cut = z0 + 0.5 + bank + 0.025 * min(e, BANK[0] + t_w) + k * up * _smooth(up / 40.0 + 0.35) + 0.0008 * up * up + 1.2 * L.fbm(px, py, 60.0, 2, 53) * _smooth(up / 30.0)
    if cut >= land + 12.0:
        return land
    # a smooth minimum: a rounded brow where the valley side meets the land
    r = 5.0
    return -r * math.log(math.exp(-(cut - land) / r) + 1.0) + land if cut - land > -60.0 else cut


def gravel(x, y):
    """0..1: bare river gravel (bars, channel beds, the strip under the bank); less on the islands."""
    if not near(x, y):
        return 0.0
    i = info(x, y)
    if i is None:
        return 0.0
    g = _smooth((3.0 - i["e"]) / 4.0) * (1.0 - 0.8 * i["island"]) if i["e"] <= 3.0 else 0.0
    return max(g, i["footbank"])


def protect(x, y):
    """0..1: where the built ground must keep this module's exact shape (the plain and its bank)."""
    if not near(x, y):
        return 0.0
    i = info(x, y)
    if i is None:
        return 0.0
    return _smooth((BANK[0] + 6.0 - i["e"]) / 6.0)


def wet(x, y):
    """0..1: under the river's water (the channels' beds)."""
    if not near(x, y):
        return 0.0
    i = info(x, y)
    return i["wet"] if i is not None else 0.0


def _channels(s):
    """The channels at s that may reach the sea: [(v, half width, depth)]: the two threads and the distributaries."""
    out = [(thread_v(k, s), w, depth) for k, (_, _, _, _, w, depth) in enumerate(THREADS)]
    for k, (_, _, _, w, depth) in enumerate(DISTRIB):
        dv = distrib_v(k, s)
        if dv is not None:
            out.append((dv[0], w * (0.4 + 0.6 * dv[1]), depth * (0.55 + 0.45 * dv[1])))
    return out


def outlet(x, y):
    """The channels' beds where they break through the beach's berm to the sea (world_map._height takes the lower
    of this and the beach): a height, 1e9 away from them."""
    if x < MOUTH_X - 90.0 or not (1700.0 < y < 2150.0):
        return 1e9
    import world_map as W                                # imports this module: only at call time
    s, v = locate(x, y)
    best = 1e9
    # where the delta meets the bay the beach's berm gives way: the beach slopes from the water line up to the
    # plain's own level (its bars run out onto the sand) instead of rising to the berm's top
    k = W.inland(x, y)
    if 0.0 < k < W.BEACH_W + 20.0:                       # the beach and the foot of the slope behind it
        i = info(x, y)
        f = _smooth(-i["e"] / 12.0) * delta(s) if i is not None else 0.0
        if f > 0.0:
            lo = W.SEA_Z - 0.3
            berm = lo + min(k, W.BEACH_W) / W.BEACH_W * 1.8
            flat = lo + (i["floor"] + i["relief"] - lo) * _smooth(k / W.BEACH_W)
            best = berm + (min(flat, berm) - berm) * f
    for vk, w0, depth in _channels(s):
        d = abs(v - vk)
        w = w0 + 2.0
        if d > 2.2 * w:
            continue
        best = min(best, floor(s) - depth * 0.8 + 2.2 * _smooth((d - 0.6 * w) / (1.6 * w)))
    return best


def mouth():
    """(x, y) where the main stream meets the water line."""
    _, s_mouth, _ = _marks()
    x, y, nx, ny = at(s_mouth)
    v = thread_v(0, s_mouth)
    return x + nx * v, y + ny * v


def _sheet_end():
    """s of the water sheet's last sample: the last on the 15 m grid whose whole cross-section of the plain is more
    than WATER_SHORE m inland (the sheet is flat at the river's level, over the sea's high water: past the shore it
    would float over the tidal flat when the tide is out)."""
    import world_map as W                                # imports this module: only at call time
    s_src, s_mouth, _ = _marks()
    s = s_src + 6.0
    while s < s_mouth + 45.0:
        x, y, nx, ny = at(s + 15.0)
        h = half(s + 15.0) + 1.0
        if any(W.inland(x + nx * v, y + ny * v) < WATER_SHORE for v in (-h, -0.5 * h, 0.0, 0.5 * h, h)):
            return s
        s += 15.0
    return s


def water():
    """The water sheet for the game: [x, y, z, half width] every ~15 m from the source to where the plain meets the
    sea (_sheet_end: one ribbon mesh, flat across; the ground's bars rise through it)."""
    s_src, _, _ = _marks()
    end = _sheet_end()
    out, s = [], s_src + 6.0
    while s <= end + 0.01:
        x, y, _, _ = at(s)
        out.append([round(x, 1), round(y, 1), round(floor(s) + water_level(s), 2), round(half(s) + 1.0, 1)])
        s += 15.0
    return out


def branches():
    """The water of the channels that run on past the sheet's end to the sea (the threads and the delta's
    distributaries), a ribbon each in water()'s form: [[x, y, z, half], ...] from 5 m before the sheet's end (where
    the sheet fades out over its last 5 m and each branch fades in over the same 5 m) to WATER_SHORE m short of the
    shore. A branch no longer than 20 m is left out."""
    import world_map as W                                # imports this module: only at call time
    end = _sheet_end()
    out = []
    lines = [(lambda s, k=k: (thread_v(k, s), THREADS[k][4])) for k in range(len(THREADS))]
    for k, (_, _, _, w, _) in enumerate(DISTRIB):
        lines.append(lambda s, k=k, w=w: (distrib_v(k, s)[0], w * (0.4 + 0.6 * distrib_v(k, s)[1])) if distrib_v(k, s) else None)
    def point(f, s):
        c = f(s)
        if c is None:
            return None
        x, y, nx, ny = at(s)
        px, py = x + nx * c[0], y + ny * c[0]
        return [round(px, 1), round(py, 1), round(floor(s) + water_level(s), 2), round(c[1] + 2.0, 1)]

    for f in lines:
        pts, last = [], None
        for s in [end - 5.0] + [end + 10.0 + 15.0 * i for i in range(30)]:
            p = point(f, s)
            if p is None or W.inland(p[0], p[1]) < WATER_SHORE:
                if last is not None and p is not None:            # the last stretch up to WATER_SHORE
                    a, b = last, s
                    for _ in range(12):
                        m = 0.5 * (a + b)
                        q = point(f, m)
                        a, b = (m, b) if q is not None and W.inland(q[0], q[1]) >= WATER_SHORE else (a, m)
                    if a - last > 2.0:
                        pts.append(point(f, a))
                break
            pts.append(p)
            last = s
        if len(pts) >= 2 and math.hypot(pts[-1][0] - pts[0][0], pts[-1][1] - pts[0][1]) > 12.0:
            out.append(pts)
    return out


def threads():
    """The channels' middle lines as polylines of [x, y] (for sound, foam, bridges): the two threads, then the
    delta's distributaries from where they leave their parent to the shore."""
    s_src, s_mouth, _ = _marks()
    out = []
    for k in range(len(THREADS)):
        pts, s = [], s_src + 30.0
        while s < s_mouth + 20.0:
            x, y, nx, ny = at(s)
            v = thread_v(k, s)
            pts.append([round(x + nx * v, 1), round(y + ny * v, 1)])
            s += 12.0
        out.append(pts)
    for k, (s0, s_e, _) in enumerate(_distrib_ends()):
        pts, s = [], s0
        while s < s_e + 6.0:
            x, y, nx, ny = at(s)
            v = distrib_v(k, s)[0]
            pts.append([round(x + nx * v, 1), round(y + ny * v, 1)])
            s += 12.0
        out.append(pts)
    return out


def crossing(x_at):
    """A straight way across the plain where the middle line passes X = x_at: (south end, north end, bridges), the
    ends on the terraces, bridges = [(x, y, yaw degrees of the way across, span metres, deck z)] one per channel."""
    xs, ys, ss = line()
    s = ss[bisect.bisect_left(xs, x_at)]
    x, y, nx, ny = at(s)
    h = half(s)
    ends = ((x, y - ny * (h + 14.0)), (x, y + ny * (h + 14.0)))
    out, v, start = [], -h, None
    while v <= h:
        wet = _plain(s, v)[3] > BRIDGE_DEPTH              # the knee-deep braids are waded
        if wet and start is None:
            start = v
        if (not wet or v + 0.5 > h) and start is not None:
            mid, span = (start + v) / 2, v - start
            out.append((x, y + ny * mid, 0.0, span * ny, floor(s) + 0.95))   # yaw 0: the deck (the mesh's X) along map Y
            start = None
        v += 0.5
    return ends[0], ends[1], out
