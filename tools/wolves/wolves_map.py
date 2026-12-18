"""The North's wolf pack on the map: its den, the rocks it howls from, and the ways between them.

    python3 tools/wolves/wolves_map.py [--check]   ->  unreal/Lyudmilovsk/Content/AnimalsData/wolves.json

The pack (docs/wolves.md) lives east of the trail, round the Old Cone (Старая сопка): it lies up by day in the stone
birch wood on the cone's quiet side and at night climbs to an open top to howl, the Old Cone's grassy summit first (it
stands over the meadow and the hut, so whoever is on the trail sees the pack against the sky, the rising moon behind it
in the east), then the High Cone's rim. Everything is worked out from tools/world_map.py (the land's macro height, the
North's wood cover), deterministic, no randomness. Rerun when the North's land changes.

Routes ([x, y, z] points) are A* over a 6 m grid, cost = length x (1 + k slope^2), steep ground (> ~37 deg) and open water forbidden, kept
away from the trail's anchors and the hut so the wolves don't walk through the campsite; then thinned to points ~20 m
apart. The game traces the real ground under each step (terrain detail is not in the macro height).
"""
import heapq
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.dirname(HERE))
import world_map as W   # noqa: E402
import north as N        # noqa: E402

OUT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "AnimalsData", "wolves.json")

CELL = 6.0
BOX = (-760.0, 120.0, 2380.0, 3420.0)       # x0, x1, y0, y1: the pack's range
MAX_SLOPE = 0.75
AVOID = [(N.HUT, 70.0), (N.GATE, 50.0), (N.CAMP, 90.0), (N.ANCHORS["north_meadow"], 45.0), (N.SPRING, 60.0)]

# the pack: alpha pair, two yearlings, two pups of the spring (half grown by winter). voice: which howl pool, pitch
PACK = [
    dict(id="vozhak", role="alpha_male", coat=0, size=1.04, voice="low", pitch=0.94),
    dict(id="volchitsa", role="alpha_female", coat=1, size=0.94, voice="high", pitch=1.0),
    dict(id="seryi", role="yearling", coat=0, size=0.97, voice="low", pitch=1.04),
    dict(id="temnaya", role="yearling", coat=2, size=0.91, voice="high", pitch=1.08),
    dict(id="volchonok", role="pup", coat=0, size=0.82, voice="high", pitch=1.18),
    dict(id="malyi", role="pup", coat=2, size=0.80, voice="yip", pitch=1.22),
]


def slope(x, y):
    d = 3.0
    return math.hypot(W.height(x + d, y) - W.height(x - d, y), W.height(x, y + d) - W.height(x, y - d)) / (2 * d)


def wet(x, y):
    try:
        import north_river as R
        return R.water(x, y) > 0.0
    except Exception:
        return False


def summit(c, r=60.0):
    """The top of the hill nearest c: hill-climb on the macro height, then the level top round it."""
    x, y = c
    step = 4.0
    for _ in range(200):
        best = (W.height(x, y), x, y)
        for dx in (-step, 0, step):
            for dy in (-step, 0, step):
                h = W.height(x + dx, y + dy)
                if h > best[0] + 1e-3:
                    best = (h, x + dx, y + dy)
        if best[1] == x and best[2] == y:
            if step < 0.6:
                break
            step *= 0.5
        x, y = best[1], best[2]
    return x, y, W.height(x, y)


def howl_spots(top, n=6):
    """Where each wolf of the pack stands on a top: on the summit's level ground within ~1.6 m of its height, 3-9 m from the
    top point and from each other (a loose cluster, not a line), as offsets the game turns toward the moon."""
    tx, ty, tz = top
    cand = []
    for r in (3.5, 5.0, 6.5, 8.0, 9.5):
        for k in range(24):
            a = 2 * math.pi * k / 24
            x, y = tx + r * math.cos(a), ty + r * math.sin(a)
            if tz - W.height(x, y) < 1.6 and slope(x, y) < 0.45:
                cand.append((r, a, x, y))
    spots = [(tx, ty)]
    for r, a, x, y in cand:
        if len(spots) >= n:
            break
        if all(math.hypot(x - sx, y - sy) > 3.2 for sx, sy in spots):
            spots.append((x, y))
    return [[round(x - tx, 2), round(y - ty, 2)] for x, y in spots]


def den_site():
    """A level, wooded spot on the Old Cone's far (east) side, out of sight of the trail: the best of a scan."""
    best = None
    ox, oy = N.OLD_CONE
    for ix in range(-30, 31):
        for iy in range(-30, 31):
            x, y = ox - 60 + ix * 5.0, oy + iy * 5.0
            if x > ox - 70:                     # east of the cone (map -X is east)
                continue
            cov = N.cover(x, y)
            mix = N.wood(x, y)[0]
            if not mix or cov < 0.35:
                continue
            s = slope(x, y)
            if s > 0.18 or wet(x, y):
                continue
            d = math.hypot(x - ox, y - oy)
            score = cov - s * 2 - abs(d - 160) / 200.0
            if best is None or score > best[0]:
                best = (score, x, y)
    if best is None:
        return (ox - 150.0, oy - 40.0)
    return best[1], best[2]


def route(a, b):
    x0, x1, y0, y1 = BOX
    nx, ny = int((x1 - x0) / CELL) + 1, int((y1 - y0) / CELL) + 1

    def cell(p):
        return (min(nx - 1, max(0, int(round((p[0] - x0) / CELL)))), min(ny - 1, max(0, int(round((p[1] - y0) / CELL)))))

    def pos(c):
        return (x0 + c[0] * CELL, y0 + c[1] * CELL)
    cache = {}

    def cost_at(c):
        v = cache.get(c)
        if v is None:
            x, y = pos(c)
            s = slope(x, y)
            if s > MAX_SLOPE or wet(x, y):
                v = None
            else:
                v = 1.0 + 6.0 * s * s
                for (ax, ay), r in AVOID:
                    d = math.hypot(x - ax, y - ay)
                    if d < r:
                        v += 8.0 * (1 - d / r)
            cache[c] = v if v is not None else -1
        return None if v == -1 else v
    s, g = cell(a), cell(b)
    openq = [(0.0, 0.0, s)]
    came = {s: None}
    best = {s: 0.0}
    while openq:
        _, d, c = heapq.heappop(openq)
        if c == g:
            break
        if d > best.get(c, 1e18) + 1e-9:
            continue
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                if not dx and not dy:
                    continue
                n = (c[0] + dx, c[1] + dy)
                if not (0 <= n[0] < nx and 0 <= n[1] < ny):
                    continue
                k = cost_at(n)
                if k is None and n != g:
                    continue
                nd = d + math.hypot(dx, dy) * CELL * (k or 1.0)
                if nd < best.get(n, 1e18):
                    best[n] = nd
                    came[n] = c
                    h = math.hypot(n[0] - g[0], n[1] - g[1]) * CELL
                    heapq.heappush(openq, (nd + h, nd, n))
    if g not in came:
        raise SystemExit("no way from %s to %s" % (a, b))
    path = []
    c = g
    while c is not None:
        path.append(pos(c))
        c = came[c]
    path.reverse()
    path[0], path[-1] = a, b
    # thin: keep a point every ~20 m and wherever the way bends
    out = [path[0]]
    for i in range(1, len(path) - 1):
        px, py = out[-1]
        x, y = path[i]
        nx_, ny_ = path[i + 1]
        bend = abs(math.atan2(ny_ - y, nx_ - x) - math.atan2(y - py, x - px)) > 0.5
        if math.hypot(x - px, y - py) > 20.0 or (bend and math.hypot(x - px, y - py) > 8.0):
            out.append((x, y))
    out.append(path[-1])
    # with the macro land's height (m): where the game starts its ground traces
    return [[round(x, 1), round(y, 1), round(W.height(x, y), 1)] for x, y in out]


def build():
    den = den_site()
    old = summit(N.OLD_CONE_TOP)
    high = summit(N.HIGH_RIM, 40.0)
    rocks = [
        dict(id="old_cone", x=round(old[0], 1), y=round(old[1], 1), z=round(old[2], 1),
             spots=howl_spots(old)),
        dict(id="high_rim", x=round(high[0], 1), y=round(high[1], 1), z=round(high[2], 1),
             spots=howl_spots(high)),
    ]
    routes = {
        "den-old_cone": route(den, (old[0], old[1])),
        "old_cone-high_rim": route((old[0], old[1]), (high[0], high[1])),
        "high_rim-den": route((high[0], high[1]), den),
    }
    length = {k: round(sum(math.hypot(v[i + 1][0] - v[i][0], v[i + 1][1] - v[i][1]) for i in range(len(v) - 1)), 1)
              for k, v in routes.items()}
    return {
        "about": "The North's wolf pack (docs/wolves.md). Map metres (docs/world_map.md frame). Made by tools/wolves/wolves_map.py: do not edit.",
        "den": {"x": round(den[0], 1), "y": round(den[1], 1), "z": round(W.height(*den), 1), "r": 9.0},
        "rocks": rocks,
        "routes": routes,
        "route_m": length,
        "pack": PACK,
    }


def main():
    data = build()
    text = json.dumps(data, indent=1, ensure_ascii=False) + "\n"
    if "--check" in sys.argv:
        old = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if old != text:
            raise SystemExit("wolves.json is stale: run python3 tools/wolves/wolves_map.py")
        print("wolves.json up to date")
        return
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    open(OUT, "w", encoding="utf-8").write(text)
    print("wrote", OUT, "den", data["den"], "rocks", [(r["id"], r["z"], len(r["spots"])) for r in data["rocks"]], "routes", data["route_m"])


if __name__ == "__main__":
    main()
