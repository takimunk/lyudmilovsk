"""Department store (Univermag): a Soviet-modernist department store on the main square. An ORIGINAL design in the
spirit of 1960s-70s Soviet "Univermag" / "Detsky Mir" buildings (glazed ground floor behind an arcade of piers,
decorative mosaic-and-grille upper floor, giant roof sign), not a copy of one.

Plot 45 x 30 m, 14 m high. Three levels: ground shop hall (z 0-4.6), first-floor shop hall (z 4.9-9.4), roof
(z 9.7) with a 3.4 m red sign board carrying abstract neon "letters" (7-segment style glyphs, no text).
Front (y = 0): an arcade 1.4 m deep with ten slender piers carrying the upper storey; behind it the glass wall of
the ground floor (display windows, double doors: entrances "main" at x 0, "west" x -9, "east" x +9, each with a
red canopy). The upper storey is a blue mosaic wall (CT_Tile) in 15 modules of 3 m between white pilasters: odd modules
carry a window behind a concrete grille of fins, even modules a decorative tile panel (white frame, red diamond).
Enterable: both shop halls (hollow, CT_Floor / CT_Interior, 12 round columns, wall shelves, 4 sales counters per floor
("counter" for the customer side + "work" for the seller behind it), 2 cashier desks near the doors, showcase
"stand" islands, a U-shaped stair in the back (rise 0.163, going 0.3) with a slab opening and railings.
Spots: 8 sales counters + 8 sellers, 2 cashiers (counter + work), 5 stands, benches for the queue. No flats
(3 storeys of shop): the brief's "2 shop storeys + flats" was not used.
Leap pass (2026-12-22, _leap and _storekit.py): departments as zones with their own floors, tall shelving full to the
window sills, gondola aisles, hung department boards, vitrines, a festive pyramid on the main door's axis, a perfume
island, a fashion podium, the furniture showroom as a room; the counters' lights hang low in their enamel domes.
Round 4 (_r4): the first floor brought up to the ground floor's level: floors per department, the sports corner as a
department (skis, sledges, balls, rackets, a bicycle, a tent, a table-tennis table), the café a cosy corner.
Ideas for later: escalator, a flats storey above the back half, rooftop terrace.
Kit wishes: B.facade with a different material for the inner face (done here with wall()).
"""
import contextlib
import math
import random

from citykit import box, prism, ring, Mesh, Facade, wall_with_holes, reveal
from _furn1 import rbox, cyl, blob, mannequin
import furn_int3 as fu
import interior_kit as kit
import dress_kit as dk
import night_kit as nk
import _shopkit as sk
from _r9lightkit import retune
import _storekit as st

INFO = {
    "name_ru": "Универмаг", "name_en": "Department Store",
    "style": "Soviet modernism", "use": "public",
    "inspired_by": "Soviet Univermag buildings of the 1960s-70s (arcade + glazed ground floor, mosaic/grille upper floor, "
                   "roof sign)",
}

HW, D = 22.5, 30.0                     # half width, depth
T = 0.40                               # wall thickness
Z_SLAB0, Z_SLAB1 = 4.6, 4.9            # first-floor slab
Z_ROOF0, Z_ROOF1 = 9.4, 9.7            # roof slab
ARC = 1.4                              # arcade depth
GLASS_WALL = 0.30


def wall(B, p0, p1, z0, z1, mat, inner_mat, holes, depth=T, reveal_mat=None):
    """Like B.facade but the inner face has its own material. Returns the Facade."""
    F = Facade(p0, p1)
    m = Mesh()
    wall_with_holes(m, mat, F.length, z0, z1, list(holes))
    for (u0, u1, h0, h1) in holes:
        reveal(m, reveal_mat or mat, u0, u1, h0, h1, depth)
    inner = Mesh()
    wall_with_holes(inner, inner_mat, F.length, z0, z1, list(holes))
    inner.verts = [(u, -depth, z) for (u, _, z) in inner.verts]
    inner.faces = [(mt, list(reversed(i)), list(reversed(uv))) for mt, i, uv in inner.faces]
    m.extend(inner)
    B.m.extend(F.apply(m))
    return F


def yaw_to(a, b):
    return math.degrees(math.atan2(b[0] - a[0], -(b[1] - a[1])))


def sheared_bar(m, mat, x0, x1, ya, za, yb, zb, t):
    s = (zb - za) / (yb - ya)
    tmp = Mesh()
    box(tmp, mat, x0, x1, ya, yb, 0.0, t)
    tmp.verts = [(x, y, z + za + s * (y - ya)) for x, y, z in tmp.verts]
    m.extend(tmp)


SEG = {  # 7-segment: top, upper-left, upper-right, mid, lower-left, lower-right, bottom
    0: "abcdef", 1: "bc", 2: "abdeg", 3: "abcdg", 4: "bcfg", 5: "acdfg", 6: "acdefg", 7: "abc", 8: "abcdefg", 9: "abcdfg"}


def glyph(d, x, zc, digit, y):
    """A neon 7-segment glyph (width 1.0, height 2.0) facing -y at plane y."""
    w, h, t = 1.0, 2.0, 0.2
    z0 = zc - h / 2
    segs = {
        "a": (x - w / 2, x + w / 2, z0 + h - t, z0 + h), "g": (x - w / 2, x + w / 2, z0 + h / 2 - t / 2, z0 + h / 2 + t / 2),
        "d": (x - w / 2, x + w / 2, z0, z0 + t),
        "f": (x - w / 2, x - w / 2 + t, z0 + h / 2, z0 + h), "b": (x + w / 2 - t, x + w / 2, z0 + h / 2, z0 + h),
        "e": (x - w / 2, x - w / 2 + t, z0, z0 + h / 2), "c": (x + w / 2 - t, x + w / 2, z0, z0 + h / 2),
    }
    for k in SEG[digit]:
        a, b, c, e = segs[k]
        box(d, "CT_Neon", a, b, y - 0.07, y, c, e, faces="y")
        box(d, "CT_Neon", a, b, y - 0.07, y, c, e, faces="xXzZ")


# Round 10 (light by the hour), the ground floor: (x, y, z, lumens, colour, radius, why) for _r9lightkit.retune. The
# hall was lit flat (650 lm aisle strips with an 8 m reach overlapping everywhere) and the entrance star blown out; now
# the aisles are quieter so the counters' domes and the gifts read as pools, and the star sits in their spill.
R10_LAMPS = [
    (0.0, 8.4, 4.15, 1050, "#FFBE74", 4.8, "the gifts' pyramid: 1500 lm r 6 blew out the star 3 m in front; the pool kept on the pyramid"),
    (-5.5, 7.5, 4.3, 440, "#FFE2C4", 6.0, "aisle strip by the door"),
    (5.5, 7.5, 4.3, 440, "#FFE2C4", 6.0, "aisle strip by the door"),
    (-5.5, 13.0, 4.3, 400, "#FFE2C4", 6.0, "aisle strip"),
    (5.5, 13.0, 4.3, 400, "#FFE2C4", 6.0, "aisle strip"),
    (-5.5, 23.0, 4.3, 400, "#FFE2C4", 6.0, "aisle strip"),
    (5.5, 23.0, 4.3, 400, "#FFE2C4", 6.0, "aisle strip"),
    (-13.0, 7.5, 4.3, 1300, "#FFC48A", 7.0, "front department (shoes / perfume side)"),
    (13.0, 7.5, 4.3, 1300, "#FFC48A", 7.0, "front department"),
]


def build(B):
    rnd = random.Random(1969)
    m, d = B.m, B.detail
    xi = HW - T                                           # inner x extent 22.1

    # ------------------------------------------------------------ slabs
    hole = (-1.8, 1.8, 21.0, 27.3)
    for (x0, x1, y0, y1) in ((-xi, hole[0], T, D - T), (hole[1], xi, T, D - T),
                             (hole[0], hole[1], T, hole[2]), (hole[0], hole[1], hole[3], D - T)):
        box(m, "CT_Interior", x0, x1, y0, y1, Z_SLAB0, Z_SLAB1, faces="xXyYz")
        box(m, "CT_Floor", x0, x1, y0, y1, Z_SLAB0, Z_SLAB1, faces="Z")
    # roof slab
    box(m, "CT_Interior", -xi, xi, T, D - T, Z_ROOF0, Z_ROOF1, faces="z")
    box(m, "CT_Roof", -xi, xi, T, D - T, Z_ROOF0, Z_ROOF1, faces="Z")
    # ground floor
    m.face("CT_Floor", [(-xi, ARC + GLASS_WALL, 0.03), (xi, ARC + GLASS_WALL, 0.03), (xi, D - T, 0.03), (-xi, D - T, 0.03)])
    m.face("CT_Paving", [(-xi, 0.0, 0.03), (xi, 0.0, 0.03), (xi, ARC, 0.03), (-xi, ARC, 0.03)])

    # ------------------------------------------------------------ ground floor front: arcade + glass wall
    piers = [s * (2.25 + 4.5 * j) for j in range(5) for s in (-1, 1)]
    for px in piers:
        box(m, "CT_ConcreteWhite", px - 0.35, px + 0.35, 0.0, ARC, 0.0, Z_SLAB0)
    xs = -xi
    gh = []                                              # holes in glass wall: (x0, x1, z0, z1, door)
    bays = sorted(piers)
    edges = [-xi] + [v for p in bays for v in (p - 0.4, p + 0.4)] + [xi]
    bay_ranges = [(edges[2 * i] + (0.05 if i == 0 else 0), edges[2 * i + 1]) for i in range(len(bays) + 1)]
    doors = {"west": -9.0, "main": 0.0, "east": 9.0}
    for (a, b) in bay_ranges:
        a += 0.05
        b -= 0.05
        dc = [c for c in doors.values() if a < c < b]
        if dc:
            c = dc[0]
            gh.append((c - 1.2, c + 1.2, 0.0, 2.45, "door"))
            gh.append((c - 1.2, c + 1.2, 2.6, 4.25, "glass"))
            if c - 1.2 - a > 0.3:
                gh.append((a, c - 1.25, 0.5, 4.25, "glass"))
                gh.append((c + 1.25, b, 0.5, 4.25, "glass"))
        else:
            n = max(1, int(round((b - a) / 3.7)))
            for i in range(n):
                gh.append((a + (b - a) * i / n + (0.05 if i else 0), a + (b - a) * (i + 1) / n - (0.05 if i < n - 1 else 0),
                           0.5, 4.25, "glass"))
    holes = [(x0 - xs, x1 - xs, z0, z1) for x0, x1, z0, z1, k in gh]
    F = wall(B, (-xi, ARC), (xi, ARC), 0.0, Z_SLAB0, "CT_ConcreteWhite", "CT_Interior", holes, depth=GLASS_WALL)
    for x0, x1, z0, z1, k in gh:
        if k == "glass":
            B.facade_window(F, x0 - xs, x1 - xs, z0, z1, kind="public", cols=max(1, int((x1 - x0) / 1.25)), rows=1, inset=0.12)
    for name, c in doors.items():
        B.entrance(name, (c, ARC, 0.0), 0.0, width=2.4, height=2.45, kind="street", leaves=2)
        # red canopy over the door on two slim posts
        w = 3.2 if name == "main" else 2.7
        box(m, "CT_PlasterRed", c - w, c + w, -1.0, ARC - 0.02, 3.3, 3.55)
        for sx in (-1, 1):
            B.column_round(c + sx * (w - 0.25), -0.75, 0.0, 3.3, 0.07, mat="CT_Steel", segs=8, m=m)

    # ------------------------------------------------------------ upper front: mosaic modules + grille
    mods = 15
    mw = 2 * HW / mods
    hu = []
    wins = []
    for i in range(mods):
        if i % 2 == 0:
            u0 = i * mw + 0.45
            u1 = (i + 1) * mw - 0.45
            hu.append((u0, u1, 5.6, 9.05))
            wins.append((u0, u1))
    F = wall(B, (-HW, 0.0), (HW, 0.0), Z_SLAB0, Z_ROOF1, "CT_Tile", "CT_Interior", hu, depth=T, reveal_mat="CT_ConcreteWhite")
    for u0, u1 in wins:
        B.facade_window(F, u0, u1, 5.6, 9.05, kind="public", cols=3, rows=1, inset=0.15)
    for i in range(mods + 1):
        x = -HW + i * mw
        box(d, "CT_ConcreteWhite", x - 0.16, x + 0.16, -0.38, 0.0, Z_SLAB0, Z_ROOF1 + 0.5)
    for i in range(mods):
        xm = -HW + i * mw
        if i % 2 == 0:
            # grille of fins in front of the window
            for j in range(7):
                fx = xm + 0.55 + j * ((mw - 1.1) / 6)
                box(d, "CT_Louvre", fx - 0.06, fx + 0.06, -0.36, -0.02, 5.4, 9.25)
            box(d, "CT_Louvre", xm + 0.45, xm + mw - 0.45, -0.36, -0.02, 5.4, 5.55)
            box(d, "CT_Louvre", xm + 0.45, xm + mw - 0.45, -0.36, -0.02, 9.1, 9.25)
        else:
            cx_ = xm + mw / 2
            zc = 7.2
            d.face("CT_TileWhite", [(cx_ - 1.1, -0.03, zc - 1.9), (cx_ + 1.1, -0.03, zc - 1.9), (cx_ + 1.1, -0.03, zc + 1.9), (cx_ - 1.1, -0.03, zc + 1.9)])
            d.face("CT_Tile", [(cx_ - 0.9, -0.05, zc - 1.7), (cx_ + 0.9, -0.05, zc - 1.7), (cx_ + 0.9, -0.05, zc + 1.7), (cx_ - 0.9, -0.05, zc + 1.7)])
            d.face("CT_PlasterRed", [(cx_, -0.07, zc - 1.5), (cx_ + 0.8, -0.07, zc), (cx_, -0.07, zc + 1.5), (cx_ - 0.8, -0.07, zc)])
            d.face("CT_TileWhite", [(cx_, -0.09, zc - 0.6), (cx_ + 0.35, -0.09, zc), (cx_, -0.09, zc + 0.6), (cx_ - 0.35, -0.09, zc)])
    # frieze under the sign: a white band over the upper storey
    box(m, "CT_ConcreteWhite", -HW - 0.2, HW + 0.2, -0.45, T, Z_ROOF1, Z_ROOF1 + 0.6)

    # ------------------------------------------------------------ sides and back
    side_w = [(2.0 + 4.6 * i, 4.2 + 4.6 * i) for i in range(6)]
    for p0, p1, nm in (((HW, 0.0), (HW, D), "E"), ((-HW, D), (-HW, 0.0), "W")):
        holes = []
        for a, b in side_w:
            holes.append((a, b, 6.2, 8.6))
            holes.append((a, b, 2.8, 4.2))
        F = wall(B, p0, p1, 0.0, Z_ROOF1, "CT_ConcreteWhite", "CT_Interior", holes)
        for a, b in side_w:
            B.facade_window(F, a, b, 6.2, 8.6, kind="public", cols=2, inset=0.15)
            B.facade_window(F, a, b, 2.8, 4.2, kind="public", cols=2, inset=0.15)
        # tile band
        for i in range(0, 1):
            pass
    holes = [(a + 18, b + 18, 6.2, 8.6) for a, b in side_w[:2]] + [(a - 0.5, b - 0.5, 6.2, 8.6) for a, b in side_w[:2]]
    holes = [(2.0 + 9.0 * i, 4.4 + 9.0 * i, 6.2, 8.6) for i in range(5)]
    F = wall(B, (HW, D), (-HW, D), 0.0, Z_ROOF1, "CT_ConcreteWhite", "CT_Interior", holes)
    for h in holes:
        B.facade_window(F, h[0], h[1], h[2], h[3], kind="public", cols=2, inset=0.15)
    # parapets
    box(m, "CT_ConcreteWhite", -HW, HW, D - T, D, Z_ROOF1, Z_ROOF1 + 0.6)
    box(m, "CT_ConcreteWhite", HW - T, HW, T, D - T, Z_ROOF1, Z_ROOF1 + 0.6)
    box(m, "CT_ConcreteWhite", -HW, -HW + T, T, D - T, Z_ROOF1, Z_ROOF1 + 0.6)

    # ------------------------------------------------------------ roof sign
    sx0, sx1 = -14.0, 14.0
    zb0, zb1 = 10.4, 13.8
    yf = 1.2
    box(m, "CT_PlasterRed", sx0, sx1, yf, yf + 0.35, zb0, zb1)
    box(m, "CT_ConcreteWhite", sx0 - 0.15, sx1 + 0.15, yf - 0.05, yf + 0.4, zb1, zb1 + 0.0 + 0.02, faces="Z") if False else None
    # frame lines on the board face
    box(d, "CT_SteelWhite", sx0 + 0.3, sx1 - 0.3, yf - 0.05, yf, zb1 - 0.35, zb1 - 0.25, faces="y")
    box(d, "CT_SteelWhite", sx0 + 0.3, sx1 - 0.3, yf - 0.05, yf, zb0 + 0.25, zb0 + 0.35, faces="y")
    digits = [rnd.randrange(10) for _ in range(16)]
    for i, dg in enumerate(digits):
        glyph(d, sx0 + 1.4 + i * 1.65, (zb0 + zb1) / 2, dg, yf)
    # posts and back braces
    for px in (-13.0, -8.0, -3.0, 3.0, 8.0, 13.0):
        box(m, "CT_Steel", px - 0.12, px + 0.12, yf + 0.05, yf + 0.3, Z_ROOF1, zb0 + 0.1)
    for px in (-13.0, -6.0, 0.0, 6.0, 13.0):
        sheared_bar(d, "CT_Steel", px - 0.05, px + 0.05, 5.0, Z_ROOF1, yf + 0.38, zb0 + 2.2, 0.1)

    # ------------------------------------------------------------ interior: columns, shelves, counters
    for cxx in (-16.0, -8.0, 0.0, 8.0, 16.0):
        for cyy in (10.0, 20.0):
            if cxx == 0.0 and cyy == 20.0:
                continue
            B.column_round(cxx, cyy, 0.03, Z_SLAB0, 0.3, segs=10, m=m)
            B.column_round(cxx, cyy, Z_SLAB1, Z_ROOF0, 0.3, segs=10, m=m)
    # stair: two flights side by side, solid, with a landing at the back
    n = 15
    r_ = (Z_SLAB1 - 0.03) / 30.0
    g = 0.30
    ya = hole[2]
    for i in range(n):                                   # flight A up along +y at x -1.8..-0.1
        box(m, "CT_Concrete", -1.8, -0.1, ya + i * g, ya + (i + 1) * g, 0.03, 0.03 + r_ * (i + 1))
    yl = ya + n * g
    box(m, "CT_Concrete", -1.8, 1.8, yl, hole[3] - 0.01, 0.03, 0.03 + r_ * n)
    for i in range(n):                                   # flight B back along -y at x 0.1..1.8
        yb1 = yl - i * g
        box(m, "CT_Concrete", 0.1, 1.8, yb1 - g, yb1, 0.03, 0.03 + r_ * (n + i + 1))
    box(m, "CT_ConcreteWhite", -0.1, 0.1, ya, yl, 0.03, Z_SLAB1 + 0.9)   # stops at the landing: the way from flight A to B
    # railings round the opening upstairs
    B.railing([(0.1, hole[2] + 0.05), (-1.75, hole[2] + 0.05), (-1.75, hole[3] - 0.05), (1.75, hole[3] - 0.05),
               (1.75, hole[2] + 0.4)], Z_SLAB1, h=1.0, post=1.5)

    _ground(B, rnd)
    _first(B, rnd)
    _extras(B, rnd)
    _third(B, rnd)
    _stair_rails(B, n, g, r_, ya, yl, hole)
    _polish(B)
    _leap(B)
    _floors_fix(B)
    _r4(B)
    # lamps: 4 x 3 per floor (one per 9.5 x 8.5 m), 0.3 m under each ceiling (none under the stair opening)
    for zc in (Z_SLAB0, Z_ROOF0):
        # the outer two columns of lights hang over the departments' counters (pools of warm light over the goods,
        # the aisles between a little dimmer: the hall used to be lit flat); the middle ones a touch whiter
        for lx in (-13.0, -5.5, 5.5, 13.0):
            for ly in (7.5, 13.0, 23.0):
                mid = abs(lx) < 10
                # leap: the aisle lights are dimmer and a touch cooler, the department lights warmer with a shorter
                # reach, so the goods sit in pools of light and the aisles between them stay quieter
                if not mid and ly > 10.0:
                    # leap: the counters' lights came down into the enamel domes over the tills (2.7 m): a warm pool
                    # on each counter and the goods behind it, the floor round it darker
                    z0 = zc - Z_SLAB0 + 0.03 if zc < 5 else Z_SLAB1
                    cx_ = -10.6 if lx < 0 else 13.4
                    B.lamp((cx_, ly - 0.35, z0 + 2.68), lumens=1700, colour="#FFC27A", radius=7.0, fixture=False)
                    continue
                if zc > 5 and (lx, ly) == (13.0, 7.5):
                    # r4: the café's light came down from the strip light into a warm pool over its tables (the
                    # fixture: a big saucer pendant, _r4); the corners of the café stay darker
                    B.lamp((15.2, 5.7, Z_SLAB1 + 2.55), lumens=1250, colour="#FFB46E", radius=6.5, fixture=False)
                    continue
                B.lamp((lx, ly, zc - 0.3), lumens=650 if mid else 1600, colour="#FFE8D2" if mid else "#FFC88E",
                       radius=8.0 if mid else 8.5, fixture=False)
                sk.strip_light(B, lx, ly, zc, 90.0 if mid else 0.0, L=1.5)     # a fluorescent fitting (was an opal box)

    _dress(B)
    retune(B, R10_LAMPS)
    B.footprint = [(-HW, -1.0), (HW, -1.0), (HW, D), (-HW, D)]
    B.height = 14.0
    B.note("2 shop halls + roof sign; stair hole at x -1.8..1.8, y 21..27.3; entrances main/west/east")
    import os
    if os.environ.get("KIT_CHECK"):
        print("KITCHECK", kit.check(B))


WARM = ["CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterBlue", "CT_PlasterGreen", "CT_PlasterPink", "CT_Plaster"]
FRONTS = ["CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterGreen", "CT_PlasterYellow"]
BACK_SIGN = {"store_grocery": "sign_milk", "store_haberdashery": "sign_fabric", "store_books": "sign_books",
             "store_sports": "sign_gym", "store_garden": "sign_greens", "store_souvenirs": "sign_souvenirs"}
WALL_GAPS = (5.4, 10.0, 14.6, 19.2, 23.8, 28.3)          # y of the wall between the side windows


# ------------------------------------------------------------------------------------------------ helpers
def _switch(B, x, y, yaw, z, tid, scope="room"):
    """A wall light switch: a small white plate with a rocker at height z on the wall at (x, y), facing yaw."""
    fr = fu.Fr(x, y, yaw)
    fu.lbox(B.detail, "CT_SteelWhite", fr, -0.04, 0.04, 0.0, 0.012, z - 0.06, z + 0.06)
    fu.lbox(B.detail, "CT_Steel", fr, -0.012, 0.012, 0.012, 0.02, z - 0.025, z + 0.03)
    B.thing(tid, "machine", fr.p(0.0, 0.03, z), yaw, what="switch", switch=scope)


def _checkers(B, x, y, z, yaw=0.0):
    """[prop] A draughts board (0.34 m, green with white squares) with a few men mid-game, lying on a table top at z."""
    fr = fu.Fr(x, y, yaw)
    s = 0.04
    fu.lbox(B.detail, "CT_PlasterGreen", fr, -4 * s - 0.01, 4 * s + 0.01, -4 * s - 0.01, 4 * s + 0.01, z, z + 0.012)
    for i in range(8):
        for j in range(8):
            if (i + j) % 2 == 0:
                fu.lbox(B.detail, "CT_SteelWhite", fr, -4 * s + i * s, -3 * s + i * s, -4 * s + j * s, -3 * s + j * s, z + 0.012, z + 0.014)
    for k, (i, j, red) in enumerate(((1, 1, 1), (3, 1, 1), (2, 2, 1), (5, 3, 1), (4, 4, 0), (6, 6, 0), (1, 5, 0), (3, 5, 0))):
        px, py = fr.p(-4 * s + (i + 0.5) * s, -4 * s + (j + 0.5) * s)[:2]
        fu.cyl(B.detail, "CT_PlasterRed" if red else "CT_Steel", px, py, z + 0.014, z + 0.03, 0.016, segs=8, top=True)


def _dominoes(B, x, y, z, yaw=0.0):
    """[prop] A short snake of dominoes laid out on a table top at z (white tiles with a dark centre line, 0.04 x 0.08)."""
    fr = fu.Fr(x, y, yaw)
    for u, w, rot in ((-0.16, 0.0, 0), (-0.08, 0.0, 0), (0.0, 0.0, 0), (0.06, 0.05, 90), (0.1, 0.12, 0), (0.1, 0.2, 0), (0.05, 0.27, 90)):
        f = fu.Fr(*fr.p(u, w)[:2], yaw + rot)
        fu.lbox(B.detail, "CT_SteelWhite", f, -0.02, 0.02, -0.04, 0.04, z, z + 0.01)
        fu.lbox(B.detail, "CT_Steel", f, -0.019, 0.019, -0.002, 0.002, z + 0.0095, z + 0.0105)


def _thing(B, tid, kind, pos, yaw, **props):
    B.thing(tid, kind, tuple(round(v, 3) for v in pos), yaw, **props)


def _seat(B, tid, r, **kw):
    """One seat thing at the first seat of a kit piece (or its middle when it has none)."""
    if r["seats"]:
        x, y, z, yaw = r["seats"][0]
        if len(r["seats"]) > 1:
            x = sum(s[0] for s in r["seats"]) / len(r["seats"])
            y = sum(s[1] for s in r["seats"]) / len(r["seats"])
        _thing(B, tid, "seat", (x, y, z), yaw, height=round(r.get("height", 0.45), 2), **kw)


def _back(B, x0, x1, y, z0, h, mat="CT_Wood", trim=None, sign=None, prices=False):
    """The closed back of a free-standing shelf unit (the kit's shelves are open behind): walnut panelling with light
    battens, a dark skirting and a cornice in the department's colour (it used to be one plain white slab that read as
    an unfinished partition); optionally the department's sign and two price lists on it, facing the aisle behind."""
    d = B.detail
    box(d, mat, x0, x1, y, y + 0.03, z0, z0 + h)
    n = max(2, int(round((x1 - x0) / 0.8)))
    for i in range(1, n):
        xx = x0 + (x1 - x0) * i / n
        box(d, "CT_WoodLight", xx - 0.012, xx + 0.012, y + 0.03, y + 0.042, z0 + 0.12, z0 + h - 0.14, faces="xXY")
    box(d, "CT_ConcreteDark", x0 - 0.005, x1 + 0.005, y + 0.03, y + 0.05, z0, z0 + 0.12, faces="xXYZ")
    if trim:
        box(d, trim, x0 - 0.02, x1 + 0.02, y - 0.02, y + 0.07, z0 + h - 0.14, z0 + h, faces="xXyYZz")
    xm = (x0 + x1) / 2
    if sign:
        kit.sign_plate(B, xm, y + 0.042, z0, 180.0, name=sign, w=1.2, zc=1.62)
    if prices:
        for k, dx in enumerate((-1.45, 1.45)):
            kit.menu_board(B, xm + dx, y + 0.042, z0, 180.0, name="price_%d" % k, w=0.5, zc=1.45, seed=int(xm * 7) + k)


def _counter(B, tag, k, cx, cy, zf, shelves, shop, props, front, tid=None):
    """A 5 m sales counter with its goods, the seller's back shelving and the spots / thing of the old layout."""
    c = kit.shop_counter(B, cx, cy, zf, 0.0, w=5.0, d=0.8, mat=kit.WOODL, top="CT_TileWhite", front=front)
    top = zf + 1.05
    for (fn, dx, dy, yaw, kw) in props:
        fn(B, cx + dx, cy + dy, top, yaw, **kw)
    for i, (g, lv) in enumerate(shelves):
        kit.shop_shelf(B, cx - 1.6 + 1.6 * i, cy + 2.05, zf, 0.0, w=1.6, h=2.0, levels=lv, goods=g, seed=k * 5 + i)
    _back(B, cx - 2.4, cx + 2.4, cy + 2.05, zf, 2.1, trim=front, sign=BACK_SIGN.get(shop), prices=True)
    B.spot("%s_counter_%d" % (tag, k), "counter", (cx, cy - 1.0, zf), 180.0)
    B.spot("%s_seller_%d" % (tag, k), "work", (cx, cy + 0.9, zf), 0.0)
    _thing(B, tid or "%s_counter_%d" % (tag, k), "counter", (cx, cy, top), 0.0, service="shop", shop=shop)
    return c


def _desk(B, tag, k, cx, cy, zf, front):
    """A cashier desk: till, scales, a little goods; spots and a counter thing (ids of the old layout)."""
    kit.shop_counter(B, cx, cy, zf, 0.0, w=1.8, d=0.7, mat=kit.WOODL, top="CT_TileWhite", front=front)
    top = zf + 1.05
    kit.kitchen_scales(B, cx - 0.55, cy - 0.05, top, 0.0)
    kit.newspaper(B, cx - 0.1, cy - 0.1, top, 20.0, seed=k)
    sk.mug(B, cx + 0.2, cy + 0.15, top, 0.0)
    pass


def _directory(B, x, y, zf, yaw, cellname, tid, topic, w=1.3):
    """A free-standing two-post information board (floor plan / lost-and-found), facing yaw, readable both sides."""
    d = B.detail
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    at = lambda u, v: (x + u * c - v * s, y + u * s + v * c)
    for sx in (-w / 2 + 0.05, w / 2 - 0.05):
        px, py = at(sx, 0.0)
        box(d, "CT_Steel", px - 0.025, px + 0.025, py - 0.025, py + 0.025, zf, zf + 2.0, faces="xXyYZ")
    kit.notice_board(B, *at(0.0, -0.05), zf, yaw, w=w, zc=1.45, seed=int(x * 3))
    kit.notice_board(B, *at(0.0, 0.05), zf, yaw + 180, w=w, zc=1.45, seed=int(x * 3) + 1)
    px, py = at(0.0, 0.0)
    box(d, "CT_Steel", px - w / 2 - 0.05, px + w / 2 + 0.05, py - 0.04, py + 0.04, zf + 1.95, zf + 2.05) if abs(c) > 0.7 else \
        box(d, "CT_Steel", px - 0.04, px + 0.04, py - w / 2 - 0.05, py + w / 2 + 0.05, zf + 1.95, zf + 2.05)
    _thing(B, tid, "board", (x, y, zf + 1.45), yaw, topic=topic)


def _rod_rack(B, x, y, zf, yaw, n=6, seed=0):
    """A wall rack of fishing rods and a few reels on the shelf under it (local: front toward -y)."""
    rnd = random.Random(seed)
    m = Mesh()
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    at = lambda u, v, z: (x + u * c - v * s, y + u * s + v * c, z)
    w = n * 0.16 + 0.2
    # back board and two rails
    for z in (0.6, 1.6):
        pts = [at(-w / 2, -0.05, zf + z), at(w / 2, -0.05, zf + z), at(w / 2, -0.12, zf + z), at(-w / 2, -0.12, zf + z)]
        for a, b in zip(pts, pts[1:] + pts[:1]):
            pass
    d = B.detail
    for z in (0.55, 1.65):
        a, b = at(-w / 2, -0.06, zf + z), at(w / 2, -0.06, zf + z)
        box(d, kit.WOOD, min(a[0], b[0]) - (0.03 if abs(s) > 0.7 else 0), max(a[0], b[0]) + (0.03 if abs(s) > 0.7 else 0),
            min(a[1], b[1]) - (0.03 if abs(c) > 0.7 else 0), max(a[1], b[1]) + (0.03 if abs(c) > 0.7 else 0), a[2] - 0.03, a[2] + 0.03)
    for k in range(n):
        u = -w / 2 + 0.18 + k * 0.16
        a = at(u, -0.07, zf + 0.55)
        b = at(u + rnd.uniform(-0.04, 0.04), -0.07, zf + 2.25 + rnd.uniform(-0.15, 0.1))
        mat = ("CT_PlasterYellow", "CT_WoodLight", "CT_PlasterGreen", "CT_Steel", "CT_PlasterRed", "CT_Wood")[k % 6]
        m.face(mat, [(a[0] - 0.006, a[1] - 0.006, a[2]), (a[0] + 0.006, a[1] + 0.006, a[2]), (b[0] + 0.004, b[1] + 0.004, b[2]),
                     (b[0] - 0.004, b[1] - 0.004, b[2])])
        m.face(mat, [(a[0] + 0.006, a[1] - 0.006, a[2]), (a[0] - 0.006, a[1] + 0.006, a[2]), (b[0] - 0.004, b[1] + 0.004, b[2]),
                     (b[0] + 0.004, b[1] - 0.004, b[2])])
        m.face(mat, [(a[0] - 0.006, a[1] - 0.006, a[2]), (b[0] - 0.004, b[1] - 0.004, b[2]), (b[0] + 0.004, b[1] + 0.004, b[2]),
                     (a[0] + 0.006, a[1] + 0.006, a[2])])
    d.extend(m)


def _feeder(B, x, y, z, seed=0):
    """A bird feeder house (garden department): a little wooden box with a roof, hung or on a post."""
    d = B.detail
    r = random.Random(seed)
    mat = r.choice(("CT_WoodLight", "CT_PlasterGreen", "CT_PlasterRed", "CT_Wood"))
    box(d, mat, x - 0.11, x + 0.11, y - 0.09, y + 0.09, z, z + 0.16)
    box(d, "CT_ConcreteDark", x - 0.04, x + 0.04, y - 0.092, y - 0.09, z + 0.05, z + 0.12, faces="y")
    prism(d, "CT_PlasterRed", [(x - 0.15, y - 0.12), (x + 0.15, y - 0.12), (x + 0.15, y + 0.12), (x - 0.15, y + 0.12)],
          z + 0.16, z + 0.2, top=True)
    box(d, "CT_Steel", x - 0.005, x + 0.005, y - 0.005, y + 0.005, z + 0.2, z + 0.5, faces="xXyY")


# ------------------------------------------------------------------------------------------------ ground floor
def _ground(B, rnd):
    zf = 0.03
    m, d = B.m, B.detail
    # ---- red runner from the main door to the stair (kept)
    box(d, "CT_PlasterRed", -1.1, 1.1, 1.8, 3.4, zf, zf + 0.012, faces="Z")       # (leap: the medallion sits between)
    box(d, "CT_PlasterRed", -1.1, 1.1, 7.0, 20.5, zf, zf + 0.012, faces="Z")
    # ---- window mannequins behind the glass (kept)
    for i, x in enumerate((-17.0, -13.5, -4.5, 4.5, 13.5, 17.0)):
        mannequin(d, x, 2.6, zf, ["CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterGreen", "CT_PlasterPink", "CT_PlasterYellow",
                                  "CT_SteelRed"][i])

    # ---- the four sales counters of the old layout: grocery, sweets, haberdashery and fabrics, drinks
    _counter(B, "g", 1, -12.0, 12.5, zf, [("groceries", 4), ("boxes", 3), ("groceries", 3)], "store_grocery",
             [(kit.kitchen_scales, -1.9, 0.0, 0.0, {}), (sk.produce_crate, -1.1, 0.0, 0.0, {"fill": "CT_PlasterYellow", "seed": 1}),
              (sk.produce_crate, -0.5, 0.0, 6.0, {"fill": "CT_PlasterGreen", "seed": 2}), (kit.bottles, 0.55, 0.05, 0.0, {"n": 3, "seed": 3}),
              (kit.newspaper, 2.0, -0.1, 10.0, {"seed": 3})], "CT_PlasterGreen")
    _counter(B, "g", 2, -12.0, 22.5, zf, [("jars", 3), ("boxes", 3), ("boxes", 3)], "store_sweets",
             [(kit.plates, -1.8, 0.0, 0.0, {"n": 3}), (kit.cardboard_box, 0.5, -0.05, 15.0, {"seed": 5}),
              (kit.cardboard_box, 0.95, 0.1, -10.0, {"seed": 6}), (kit.teapot, 2.0, 0.05, 0.0, {})], "CT_PlasterPink")
    _counter(B, "g", 3, 12.0, 12.5, zf, [("fabric", 2), ("fabric", 2), ("boxes", 3)], "store_haberdashery",
             [(kit.books_stack, -1.8, 0.0, 0.0, {"seed": 7}), (kit.cardboard_box, -1.0, 0.0, 5.0, {"seed": 8}),
              (kit.cardboard_box, -0.5, -0.05, -8.0, {"seed": 9}), (kit.newspaper, 2.0, -0.1, -15.0, {"seed": 4})], "CT_PlasterBlue")
    _counter(B, "g", 4, 12.0, 22.5, zf, [("bottles", 3), ("boxes", 3), ("boxes", 3)], "store_drinks",
             [(kit.bottles, -1.9, 0.0, 0.0, {"n": 4, "seed": 11}), (kit.glass, -1.0, 0.0, 0.0, {}), (kit.glass, -0.85, 0.12, 0.0, {}),
              (kit.crate, 0.4, 0.0, 0.0, {"fill": "CT_PlasterBlue", "seed": 12}), (kit.bottles, 1.0, 0.0, 0.0, {"n": 3, "seed": 13})],
             "CT_PlasterYellow")

    # ---- cashier desks by the doors (spots of the old layout) + bag stands, signs
    for k, cx in enumerate((-4.6, 4.6)):
        cy = 6.0
        kit.shop_counter(B, cx, cy, zf, 0.0, w=1.8, d=0.7, mat=kit.WOODL, top="CT_TileWhite", front=FRONTS[k])
        top = zf + 1.05
        kit.kitchen_scales(B, cx - 0.55, cy - 0.05, top, 0.0)
        kit.newspaper(B, cx - 0.1, cy - 0.12, top, 20.0 - 40 * k, seed=k)
        sk.mug(B, cx + 0.15, cy + 0.15, top, 0.0, mat="CT_PlasterBlue")
        kit.sack(B, cx - 1.25, cy + 0.2, zf, 0.0)
        B.spot("cashier_%d" % (k + 1), "counter", (cx, cy - 0.9, zf), 180.0)
        B.spot("cashier_work_%d" % (k + 1), "work", (cx, cy + 0.8, zf), 0.0)
        _thing(B, "cashier_%d" % (k + 1), "counter", (cx, cy, top), 0.0, service="cashier", role="cashier")
        kit.sign_plate(B, cx, cy, zf, 0.0, name="sign_till", w=0.9, zc=3.75, hang=True)

    # ---- queue benches at the windows
    for k, cx in enumerate((-15.0, 15.0)):
        r = kit.bench(B, cx, 4.0, zf, 0.0, w=1.8, kind="park")
        B.spot("queue_bench_%d" % (k + 1), "bench", (cx, 4.0, zf), 0.0)
        _seat(B, "g_queue_bench_%d" % (k + 1), r)

    # ---- west front: SHOES (racks along the wall, two back-to-back islands, a counter, try-on stools, a mirror)
    for i in range(5):
        kit.shoe_rack(B, -22.1, 3.5 + i * 1.15, zf, 90.0, w=1.05, rows=3, seed=i)
    for iy in (5.2, 8.2):
        kit.shoe_rack(B, -18.4, iy, zf, 90.0, w=1.05, rows=3, seed=iy)
        kit.shoe_rack(B, -18.4, iy, zf, 270.0, w=1.05, rows=3, seed=iy + 1)
    kit.mirror(B, -22.1, 9.45, zf, 90.0, zc=1.2, w=0.7, h=1.3)
    kit.shop_counter(B, -14.6, 6.7, zf, 90.0, w=1.8, d=0.7, mat=kit.WOODL, top="CT_TileWhite", front="CT_PlasterRed")
    kit.newspaper(B, -14.6, 6.4, zf + 1.05, 90.0, seed=11)
    kit.cardboard_box(B, -14.6, 7.1, zf + 1.05, 90.0, w=0.4, d=0.3, h=0.2, seed=12)
    B.spot("g_shoes_counter", "counter", (-13.7, 6.7, zf), 270.0)
    B.spot("g_shoes_seller", "work", (-15.5, 6.7, zf), 90.0)
    _thing(B, "g_shoes_counter", "counter", (-14.6, 6.7, zf + 1.05), 90.0, service="cashier", role="cashier")
    for j, (sx, sy) in enumerate(((-20.2, 4.6), (-20.2, 6.6), (-20.2, 8.2))):
        r = kit.stool(B, sx, sy, zf, 180.0, h=0.4)
        kit.cardboard_box(B, sx + 0.45, sy + 0.2, zf, 25.0 * j, w=0.34, d=0.22, h=0.12, seed=j)
        _seat(B, "g_shoe_stool_%d" % (j + 1), r)

    # ---- west wall: the grocery wall (7 bays), a sign over it, posters in the gaps between the windows
    # (leap: the grocery wall's seven bays are tall shelving full to the window sills, _leap)
    # the stock corner behind the sweets counter
    for k in range(3):
        kit.shop_shelf(B, -20.6 + k * 1.65, 29.6, zf, 0.0, w=1.6, h=2.1, levels=4, goods=("boxes", "hardware", "toys")[k], seed=k)
    # the stock corner's crates: the emptied ones stacked to go back (cheap slatted stacks), one full crate of greens
    for i, (cx, cy, yw, n_) in enumerate(((-21.3, 27.0, 0, 3), (-19.6, 27.6, 20, 2), (-20.4, 26.2, -10, 4))):
        sk.crate_stack(B, cx, cy, zf, yw, n=n_, seed=i)
    sk.produce_crate(B, -17.6, 27.4, zf, 35, w=0.55, d=0.38, h=0.28, fill="CT_Leaf", seed=3)
    for i, (sx, sy) in enumerate(((-16.4, 27.9), (-16.0, 27.1), (-15.3, 28.0))):
        kit.sack(B, sx, sy, zf, 30.0 * i)
    kit.cardboard_box(B, -18.0, 26.4, zf, 12.0, w=0.6, d=0.45, h=0.4, seed=3)

    # ---- east front: HOUSEHOLD (hardware bays, a kitchen row, tables of crockery)
    r = kit.kitchen_unit(B, 18.0, 10.2, zf, 0.0, modules="cupboard,stove,sink,fridge")
    _back(B, 16.8, 19.2, 10.2, zf, 2.18, trim="CT_PlasterYellow")               # the display run stands free: close its back like the shelves
    kit.samovar(B, 17.1, 9.88, zf + 0.9, 0.0)           # on the cupboard (QA r8: it stood inside the fridge)
    kit.kitchen_scales(B, 18.9, 9.9, zf + 1.7, 180.0)  # on top of the fridge, not sunk in the stove hob
    kit.teapot(B, 17.9, 10.1, zf + 0.9, 0.0)
    tb = kit.table(B, 17.4, 6.4, zf, 0.0, w=1.6, d=0.9, h=0.8)
    kit.plates(B, 16.9, 6.4, tb["top"], 0.0, n=5)
    kit.teapot(B, 17.7, 6.3, tb["top"], 20.0)
    kit.cup(B, 18.0, 6.7, tb["top"], 0.0)
    kit.glass(B, 17.4, 6.8, tb["top"], 0.0)
    tb2 = kit.table(B, 17.4, 8.6, zf, 0.0, w=1.6, d=0.9, h=0.8)
    kit.samovar(B, 16.9, 8.6, tb2["top"], 0.0)
    kit.vase(B, 17.7, 8.5, tb2["top"], 0.0, seed=21)
    kit.plates(B, 18.0, 8.8, tb2["top"], 0.0, n=3)

    # ---- east wall: fabrics (bays), toys corner
    sw = kit.sewing_table(B, 19.4, 14.8, zf, 270.0)
    _thing(B, "g_sewing_machine", "craft", (19.4, 14.8, zf + 0.8), 270.0, what="sewing_machine")
    st = kit.stool(B, 18.5, 14.8, zf, 90.0, h=0.45)
    _seat(B, "g_sewing_stool", st)
    kit.rug(B, 18.8, 24.0, zf, 0.0, w=3.2, d=3.2, round=True, name="rug_round")
    for i in range(12):
        a = rnd.uniform(0, 6.28)
        r_ = rnd.uniform(0.2, 1.4)
        rbox(d, rnd.choice(WARM[:5]), 18.8 + r_ * math.cos(a), 24.0 + r_ * math.sin(a), zf + 0.01, zf + 0.01 + rnd.uniform(0.1, 0.25),
             0.1, 0.1, a)
    for bx, by, c in ((17.9, 24.8, "CT_WoodLight"), (19.4, 23.2, "CT_Door"), (18.6, 24.3, "CT_PlasterPink")):
        blob(d, c, bx, by, zf + 0.36, 0.22, 7)
        blob(d, c, bx, by, zf + 0.7, 0.14, 6)
    rbox(m, "CT_PlasterYellow", 20.5, 27.0, zf, zf + 1.1, 0.7, 0.7)                                    # toy house
    prism(d, "CT_PlasterRed", [(19.65, 26.15), (21.35, 26.15), (21.35, 27.85), (19.65, 27.85)], zf + 1.1, zf + 1.3, top=True)
    box(d, "CT_Door", 20.2, 20.8, 26.28, 26.3, zf, zf + 0.75, faces="y")
    kt = kit.table(B, 16.6, 26.0, zf, 0.0, w=0.9, d=0.6, h=0.5)
    for sx, sy, yw in ((16.0, 26.7, 180), (17.2, 26.7, 180), (16.6, 25.3, 0)):
        kit.stool(B, sx, sy, zf, yw, h=0.3)
    kit.cardboard_box(B, 16.6, 26.0, kt["top"], 0.0, w=0.3, d=0.3, h=0.2, seed=2)
    kit.globe(B, 16.9, 25.9, kt["top"], 0.0)
    _thing(B, "g_toy_house", "board", (20.5, 25.9, zf + 1.0), 0.0, topic="kids")

    # ---- back wall east: haberdashery and notions shelving, a clock, a painting
    for k in range(3):
        kit.shop_shelf(B, 11.2 + k * 1.65, 29.6, zf, 0.0, w=1.6, h=2.1, levels=4, goods=("boxes", "toys", "hardware")[k], seed=k + 20)

    # ---- islands of the old spots (stand_1, stand_2) and the floor plan board (stand_3)
    for k, (cx, cy) in enumerate(((-5.0, 15.5), (5.0, 15.5))):
        t = kit.table(B, cx, cy, zf, 0.0, w=2.4, d=1.2, h=0.9, mat=kit.WOODL)
        top = t["top"]
        if k == 0:
            kit.plates(B, cx - 0.8, cy - 0.2, top, 0.0, n=6)
            kit.teapot(B, cx - 0.1, cy - 0.2, top, 10.0)
            kit.teapot(B, cx + 0.3, cy - 0.1, top, -20.0, mat="CT_PlasterBlue")
            kit.samovar(B, cx + 0.9, cy - 0.1, top, 0.0)
            kit.cup(B, cx - 0.5, cy + 0.25, top, 0.0)
            kit.cup(B, cx - 0.2, cy + 0.3, top, 20.0)
            kit.vase(B, cx + 0.3, cy + 0.3, top, 0.0, seed=14)
            kit.glass(B, cx + 0.7, cy + 0.3, top, 0.0)
        else:
            kit.cardboard_box(B, cx - 0.8, cy - 0.2, top, 5.0, w=0.4, d=0.3, h=0.25, seed=15)
            kit.cardboard_box(B, cx - 0.3, cy - 0.15, top, -8.0, w=0.4, d=0.3, h=0.2, seed=16)
            kit.vase(B, cx + 0.3, cy - 0.2, top, 0.0, seed=17)
            kit.books_stack(B, cx - 0.7, cy + 0.3, top, 0.0, n=5, seed=19)
            kit.table_lamp(B, cx + 0.2, cy + 0.3, top, 0.0)
        B.spot("g_stand_%d" % (k + 1), "stand", (cx, cy - 1.0, zf), 180.0)
        _thing(B, "g_island_%d" % (k + 1), "board", (cx, cy, top), 0.0, topic="catalogue")
    _directory(B, -3.4, 8.8, zf, 0.0, None, "g_stand_3", "store")
    B.spot("g_stand_3", "stand", (-3.4, 7.6, zf), 180.0)

    # ---- the cloakroom (back wall, east of the stair)
    kit.shop_counter(B, 6.4, 26.4, zf, 0.0, w=3.4, d=0.7, mat=kit.WOODL, top="CT_TileWhite", front="CT_PlasterGreen", till=False)
    kit.coat_rack(B, 5.0, 28.8, zf, 0.0, w=2.2, coats=0, seed=3)   # coats come from the cloak_* dressing sets
    kit.coat_rack(B, 7.9, 28.8, zf, 0.0, w=2.2, coats=0, seed=4)
    sk.mug(B, 7.2, 26.35, zf + 1.05, 0.0, mat="CT_PlasterYellow")
    kit.newspaper(B, 5.4, 26.4, zf + 1.05, 8.0, seed=5)
    kit.sign_plate(B, 6.4, 26.4, zf, 0.0, name="sign_cloakroom", w=1.4, zc=3.7, hang=True)
    B.spot("g_cloak_counter", "counter", (6.4, 25.5, zf), 180.0)
    B.spot("g_cloak_work", "work", (6.4, 27.2, zf), 0.0)
    _thing(B, "g_cloakroom", "counter", (6.4, 26.4, zf + 1.05), 0.0, service="cloakroom", role="cloakroom")

    # ---- machines near the doors: payphone, medical scales
    kit.scales(B, -10.8, 3.1, zf, 0.0)
    _thing(B, "g_scales", "machine", (-10.8, 3.1, zf + 1.0), 0.0, what="scales")

    # ---- plants, clocks, posters, paintings, fire extinguishers
    kit.plant(B, -6.6, 3.1, zf, 0.0, kind="palm", pot="CT_PlasterRed", h=1.5)
    kit.plant(B, 6.6, 3.1, zf, 0.0, kind="ficus", pot="CT_PlasterBlue", h=1.4)
    kit.plant(B, -2.35, 25.4, zf, 0.0, kind="monstera", pot="CT_PlasterGreen", h=1.2)      # (leap: vitrines on the wall)
    kit.plant(B, 2.35, 25.4, zf, 0.0, kind="fern", pot="CT_PlasterYellow", h=1.0)
    kit.wall_clock(B, 0.0, 29.6, zf, 0.0, zc=3.3, r=0.3)
    kit.fire_extinguisher(B, -22.1, 11.0, zf, 90.0)
    kit.fire_extinguisher(B, 22.1, 16.2, zf, 270.0)
    wl = ["poster_sun_1", "travel_0", "poster_cons_0", "poster_health", "travel_1", "poster_cons_1"]
    el = ["poster_sun_2", "travel_2", "poster_cons_2", "poster_safety", "travel_3", "poster_cons_3"]
    for y, a, b in zip(WALL_GAPS, wl, el):
        kit.poster(B, -22.1, y, zf, 90.0, name=a, w=0.85, zc=3.35)
        kit.poster(B, 22.1, y, zf, 270.0, name=b, w=0.85, zc=3.35)
    for x, nme in ((-9.6, "painting_sea_calm"), (-3.3, "painting_lighthouse"), (3.3, "painting_dunes"), (9.6, "painting_pines")):
        kit.picture(B, x, 29.6, zf, 0.0, name=nme, w=1.2, zc=3.2)
    # the lost-and-found wall board is on the first floor; a price list by the groceries
    _thing(B, "g_prices", "board", (-22.0, 14.8, zf + 1.6), 90.0, topic="prices")
    # hanging department signs
    kit.sign_plate(B, -12.0, 17.0, zf, 0.0, name="sign_greens", w=1.7, zc=3.7, hang=True)
    # QA dressing: the middle of both side halls was bare floor
    # (leap: the grocery's self-service gondolas stand here now)
    kit.display_case(B, 16.4, 18.4, zf, 0.0, w=1.2, goods="toys", seed=33)
    kit.display_case(B, 18.0, 18.4, zf, 0.0, w=1.2, goods="boxes", seed=34)
    kit.plant(B, 20.6, 19.4, zf, 0.0, kind="ficus", pot="CT_PlasterYellow", h=1.3)
    kit.plant(B, -20.6, 19.4, zf, 0.0, kind="fern", pot="CT_PlasterRed", h=1.0)


# ------------------------------------------------------------------------------------------------ first floor
def _first(B, rnd):
    zf = Z_SLAB1
    m, d = B.m, B.detail
    # ---- window mannequins (fashion, front windows) kept
    for i, x in enumerate((-15.0, -9.0, -3.0, 3.0, 9.0, 15.0)):
        pass
    _first_counters(B, zf)
    _first_west(B, zf, rnd)
    _first_east(B, zf, rnd)
    _first_mid(B, zf, rnd)


def _first_counters(B, zf):
    _counter(B, "f1", 1, -12.0, 12.5, zf, [("boxes", 3), ("boxes", 3), ("hardware", 3)], "store_books",
             [(kit.typewriter, -1.9, 0.0, 0.0, {}), (kit.books_stack, -1.2, 0.0, 0.0, {"n": 5, "seed": 31}),
              (kit.paint_jars, -0.4, 0.0, 0.0, {"n": 4, "seed": 32}), (kit.newspaper, 0.5, -0.1, 12.0, {"seed": 5}),
              (kit.newspaper, 0.9, 0.05, -20.0, {"seed": 6}), (kit.globe, 2.1, 0.0, 0.0, {})], "CT_PlasterBlue")
    _counter(B, "f1", 2, -12.0, 22.5, zf, [("hardware", 3), ("boxes", 3), ("hardware", 3)], "store_sports",
             [(kit.tools, -1.9, 0.0, 0.0, {}), (kit.cardboard_box, -1.0, 0.0, 10.0, {"seed": 33}),
              (kit.cardboard_box, -0.55, 0.0, -10.0, {"seed": 34}), (kit.books_stack, 0.6, 0.0, 0.0, {"n": 3, "seed": 35}),
              (kit.glass, 2.0, 0.1, 0.0, {})], "CT_PlasterRed")
    _counter(B, "f1", 3, 12.0, 12.5, zf, [("boxes", 3), ("jars", 3), ("boxes", 3)], "store_garden",
             [(kit.sack, -1.9, 0.0, 0.0, {}), (kit.sack, -1.45, 0.1, 30.0, {}), (sk.produce_crate, -0.7, 0.0, 0.0, {"fill": "CT_Leaf", "seed": 36}),
              (kit.cardboard_box, 0.4, -0.05, 5.0, {"seed": 37}), (kit.kitchen_scales, 0.9, 0.0, 0.0, {})], "CT_PlasterGreen")
    _counter(B, "f1", 4, 12.0, 22.5, zf, [("boxes", 3), ("toys", 4), ("boxes", 3)], "store_souvenirs",
             [(kit.globe, -1.9, 0.0, 0.0, {}), (kit.vase, -1.2, 0.0, 0.0, {"seed": 39}), (kit.plates, 0.5, 0.0, 0.0, {"n": 3}), (kit.cup, 1.0, 0.0, 0.0, {}), (kit.telephone, 2.1, 0.0, 15.0, {})],
             "CT_PlasterYellow")


def _first_west(B, zf, rnd):
    d = B.detail
    # ---- records and radios (west front): record bays along the wall, listening corner, TV row
    for i, g in enumerate(("records", "records", "records", "boxes")):
        kit.shop_shelf(B, -22.1, 3.6 + i * 1.7, zf, 90.0, w=1.6, h=1.15, levels=3, goods=g, seed=50 + i)
    t = kit.table(B, -18.9, 4.7, zf, 90.0, w=1.8, d=0.8, h=0.8)
    rp = kit.record_player(B, -18.9, 4.2, t["top"], 90.0)
    kit.radio(B, -18.9, 5.1, t["top"], 90.0)
    _thing(B, "f1_record_player", "machine", (-18.9, 4.2, t["top"] + 0.1), 90.0, what="record_player")
    for j, yy in enumerate((3.9, 5.5)):
        r = kit.stool(B, -17.7, yy, zf, 90.0, h=0.45)
        if j == 0:
            _seat(B, "f1_listen_stool_1", r)
    # radios on a long table + TVs
    t2 = kit.table(B, -18.9, 8.0, zf, 90.0, w=2.4, d=0.8, h=0.8)
    for j in range(4):
        kit.radio(B, -18.9, 7.1 + j * 0.6, t2["top"], 90.0)
    _thing(B, "f1_radio_table", "board", (-18.9, 8.0, t2["top"]), 90.0, topic="catalogue")
    for j, yy in enumerate((9.3, 10.3)):
        tv = kit.tv_set(B, -15.2, yy, zf, 90.0, screen=("screen_tv_news", "screen_tv_sea")[j])
        _thing(B, "f1_tv_%d" % (j + 1), "screen", (-15.2, yy, zf + 0.75), 90.0, what="tv")
    kit.jukebox(B, -21.5, 10.2, zf, 90.0)
    _thing(B, "f1_jukebox", "machine", (-21.5, 10.2, zf + 1.2), 90.0, what="jukebox")
    # ---- clothes (west middle): rails in two columns, a wardrobe, a fitting mirror, a screen
    for k in range(5):          # (leap: the store's own cheaper rails, same places)
        st.garment_rail(B, -20.4, 12.2 + k * 1.75, zf, 90.0, w=1.55, n=11, seed=k)
    for k in range(3):
        st.garment_rail(B, -18.3, 12.2 + k * 1.75, zf, 90.0, w=1.55, n=11, seed=k + 10)
    kit.screen_divider(B, -20.4, 21.0, zf, 90.0)
    kit.mirror(B, -22.1, 19.8, zf, 90.0, zc=1.3, w=0.7, h=1.4)
    # ---- sports and fishing (west back)
    for k in range(3):
        kit.wall_bars(B, -22.1, 24.0 + k * 1.0, zf, 90.0, w=0.9, h=2.4)
    kit.mats(B, -20.2, 26.4, zf, 90.0, w=1.0, d=1.8, n=2)
    _rod_rack(B, -22.1, 28.2, zf, 90.0, n=6, seed=3)
    kit.exercise_bike(B, -18.0, 27.6, zf, 90.0)
    _thing(B, "f1_exercise_bike", "sport", (-18.0, 27.6, zf + 0.9), 90.0, what="exercise_bike")
    _thing(B, "f1_wall_bars", "sport", (-22.0, 24.9, zf + 1.3), 90.0, what="wall_bars")
    kit.barbell_rack(B, -16.4, 28.0, zf, 0.0)
    _thing(B, "f1_barbell", "sport", (-16.4, 28.0, zf + 1.0), 0.0, what="barbell")
    kit.sign_plate(B, -22.1, 23.8, zf, 90.0, name="sign_gym", w=1.2, zc=2.95)
    # ---- the books corner on the back wall: topic bookcases, magazine racks, a reading table
    for k, tp in enumerate(("sea", "birds", "science")):
        kit.bookshelf(B, -13.6 + k * 1.7, 29.6, zf, 0.0, w=1.6, h=2.1, levels=5, topic=tp, seed=k + 3)
        _thing(B, "f1_books_%s" % tp, "shelf", (-13.6 + k * 1.7, 29.3, zf + 1.3), 0.0, topic=tp)
    for k, x in enumerate((-8.4, -7.4)):
        kit.magazine_rack(B, x, 29.6, zf, 0.0, w=0.9, seed=k)
    _thing(B, "f1_magazines", "shelf", (-7.9, 29.3, zf + 1.1), 0.0, topic="local")
    rt = kit.reading_table(B, -10.6, 26.9, zf, 0.0, w=2.2, d=0.9, lamps=2)
    for j, (dx, dy, yw) in enumerate(((-0.55, -0.7, 180.0), (0.55, -0.7, 180.0), (-0.55, 0.7, 0.0), (0.55, 0.7, 0.0))):      # the sitter faces the table
        r = kit.chair(B, -10.6 + dx, 26.9 + dy, zf, yw, kind="wood")
    _thing(B, "f1_reading_seats", "seat", (-10.6, 26.2, zf + 0.45), 180.0, height=0.45)


def _first_east(B, zf, rnd):
    d = B.detail
    # ---- the café corner (east front, by the street windows)
    cc = kit.shop_counter(B, 21.2, 5.4, zf, 270.0, w=2.2, d=0.7, mat=kit.WOODL, top="CT_TileWhite", front="CT_PlasterRed", till=True)
    kit.samovar(B, 21.2, 4.7, zf + 1.05, 270.0)
    kit.cup(B, 21.2, 5.4, zf + 1.05, 0.0)
    kit.cup(B, 21.2, 5.8, zf + 1.05, 0.0)
    kit.plates(B, 21.2, 6.2, zf + 1.05, 0.0, n=3)
    kit.teapot(B, 21.2, 4.5, zf + 1.05, 0.0)
    kit.menu_board(B, 22.1, 5.4, zf, 270.0, name="menu_0", w=1.0, zc=2.3)
    kit.menu_board(B, 20.86, 4.5, zf, 270.0, name="menu_0", w=0.5, zc=0.62)           # a placard on the counter front, read from the customer side
    B.spot("f1_cafe_counter", "counter", (20.3, 5.4, zf), 90.0)
    B.spot("f1_cafe_work", "work", (22.0, 5.4, zf), 270.0)
    _thing(B, "f1_cafe_counter", "counter", (21.2, 5.4, zf + 1.05), 270.0, service="bar")
    kit.sign_plate(B, 21.2, 5.4, zf, 270.0, name="sign_buffet", w=1.5, zc=3.6, hang=True)
    # the café's chairs go up on its tables when the store is shut (dress day_cafe / night_cafe, docs/city_night.md);
    # the draughts table keeps its game and its chairs
    day_g, night_g = nk.Gather(B), nk.Gather(B)
    # (r4: a sixth table by the front window, decor without seat things)
    for k, (tx, ty) in enumerate(((16.5, 3.4), (16.5, 6.4), (13.3, 4.9), (13.3, 8.2), (19.0, 8.6), (19.0, 3.0))):
        t = kit.table_round(B, tx, ty, zf, 0.0, r=0.4, h=0.74)
        mat = ("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterYellow")[k % 3]
        if k == 3:                                       # a game of draughts instead of the crockery
            _checkers(B, tx, ty, t["top"], 0.0)
            _thing(B, "f1_cafe_checkers", "play", (tx, ty, t["top"] + 0.03), 0.0, what="checkers")
        else:
            with day_g:
                kit.cup(B, tx - 0.1, ty, t["top"], 0.0)
                kit.plates(B, tx + 0.12, ty + 0.05, t["top"], 0.0, n=1)
            with night_g:
                nk.chairs_up_round(B, tx, ty, t["top"], n=2, r=0.4, kind="tube", mats=[mat], a0=0.0, seed=k)
        rs = []
        with day_g if k != 3 else contextlib.nullcontext():
            for a in (90.0, 270.0):
                ox = 0.62 if a == 270.0 else -0.62
                rs.append(kit.chair(B, tx + ox, ty, zf, a, kind="tube", mat=mat))
        if k < 5:
            _seat(B, "f1_cafe_seat_%d" % (2 * k + 1), rs[0])
            _seat(B, "f1_cafe_seat_%d" % (2 * k + 2), rs[1])
    day_g.dress("day_cafe", open=True)
    night_g.dress("night_cafe", open=False)
    nk.lone_lamp(B, 21.35, 5.75, zf + 1.05, 270.0, lumens=240)      # left on over the café counter when the store is shut
    kit.plant(B, 11.6, 3.0, zf, 0.0, kind="palm", pot="CT_PlasterYellow", h=1.6)
    # ---- garden and bird feed (east middle): wall bays, feeders, plants, sacks
    for i, g in enumerate(("boxes", "jars", "boxes")):
        kit.shop_shelf(B, 22.1, 11.4 + i * 1.65, zf, 270.0, w=1.6, h=1.15, levels=3, goods=g, seed=60 + i)
    ft = kit.table(B, 18.0, 15.2, zf, 0.0, w=2.6, d=0.6, h=0.75)           # the feeders stand on a display table
    for i in range(5):
        _feeder(B, 17.0 + i * 0.5, 15.2, ft["top"], seed=i)
    kit.plant(B, 20.6, 15.6, zf, 0.0, kind="fern", pot="CT_PlasterGreen", h=1.0)
    kit.plant(B, 21.0, 17.2, zf, 0.0, kind="cactus", pot="CT_PlasterRed", h=0.7)
    kit.sack(B, 18.3, 16.4, zf, 15.0)
    kit.sack(B, 18.8, 16.8, zf, 80.0)
    sk.produce_crate(B, 19.5, 16.7, zf, 0.0, fill="CT_Leaf", seed=3)
    kit.poster(B, 22.1, 14.6, zf, 270.0, name="poster_birds_0", w=0.9, zc=2.9)
    kit.poster(B, 22.1, 19.2, zf, 270.0, name="poster_birds_1", w=0.9, zc=2.9)
    _thing(B, "f1_birds_board", "board", (22.0, 14.6, zf + 2.0), 270.0, topic="birds")
    kit.sign_plate(B, 22.1, 10.4, zf, 270.0, name="sign_greens", w=1.1, zc=3.0)
    # ---- furniture department + souvenirs (east back): sofas, armchairs, wardrobe, lamps
    for i, (nm, kw) in enumerate((("wardrobe", {"w": 1.1}), ("wardrobe", {"w": 1.1}))):
        kit.wardrobe(B, 22.1 - 0.0, 28.0 - i * 1.3, zf, 270.0, **kw)
    sf = kit.sofa(B, 18.6, 27.4, zf, 0.0, seats=3, mat="CT_PlasterBlue")
    _seat(B, "f1_sofa_1", sf)
    af = kit.armchair(B, 15.4, 27.9, zf, 0.0, mat="CT_PlasterRed")
    _seat(B, "f1_armchair_1", af)
    ct = kit.coffee_table(B, 18.4, 25.4 + 0.0, zf, 0.0)
    kit.books_stack(B, 18.3, 25.4, ct["top"], 0.0, n=3, seed=41)
    kit.floor_lamp(B, 20.6, 28.8, zf, 0.0)
    kit.rug(B, 17.8, 26.3, zf, 0.0, w=3.0, d=2.4, name="rug")
    kit.plant(B, 21.35, 25.3, zf, 0.0, kind="ficus", pot="CT_PlasterGreen", h=1.5)      # (leap: the showroom's partition)
    kit.picture(B, 17.0, 29.6, zf, 0.0, name="painting_abstract", w=1.2, zc=1.9)
    dc = kit.display_case(B, 16.2, 19.2, zf, 0.0, w=1.2, goods="toys", seed=3)
    kit.display_case(B, 17.8, 19.2, zf, 0.0, w=1.2, goods="boxes", seed=4)
    _thing(B, "f1_souvenir_case", "board", (17.0, 19.2, zf + 1.0), 0.0, topic="local")
    kit.wall_clock(B, 22.1, 23.8, zf, 270.0, zc=2.6)


def _first_mid(B, zf, rnd):
    d = B.detail
    # ---- cashier desk by the stair (kept spots), tills near the front
    cx_, cy_ = -6.0, 24.0
    kit.shop_counter(B, cx_, cy_, zf, 0.0, w=2.0, d=0.7, mat=kit.WOODL, top="CT_TileWhite", front="CT_PlasterRed")
    kit.kitchen_scales(B, cx_ - 0.6, cy_ - 0.05, zf + 1.05, 0.0)
    sk.mug(B, cx_ + 0.1, cy_ + 0.15, zf + 1.05, 0.0)
    kit.newspaper(B, cx_ - 0.2, cy_ - 0.12, zf + 1.05, 10.0, seed=9)
    B.spot("f1_cashier", "counter", (cx_, cy_ - 0.9, zf), 180.0)
    B.spot("f1_cashier_work", "work", (cx_, cy_ + 0.8, zf), 0.0)
    _thing(B, "f1_cashier", "counter", (cx_, cy_, zf + 1.05), 0.0, service="cashier", role="cashier")
    kit.sign_plate(B, cx_, cy_, zf, 0.0, name="sign_till", w=0.9, zc=3.65, hang=True)
    # ---- benches at the front windows (kept spots)
    for x in (-15.0, 15.0):
        side = "w" if x < 0 else "e"
        if x > 0:
            continue
        r = kit.bench(B, x, 4.2, zf, 0.0, w=1.8, kind="park")
    # (east front is the café: its bench spot moves to the café window)
    B.spot("f1_bench_w", "bench", (-15.0, 4.2, zf), 0.0)
    B.spot("f1_bench_e", "bench", (13.2, 2.4, zf), 0.0)
    kit.bench(B, 13.2, 2.4, zf, 0.0, w=1.8, kind="park")
    _thing(B, "f1_bench_e", "seat", (13.2, 2.4, zf + 0.45), 0.0, height=0.45)
    # ---- islands (stand_1, stand_2) and the lost-and-found board (stand_3)
    for k, (cx, cy) in enumerate(((-5.0, 15.5), (5.0, 15.5))):
        t = kit.table(B, cx, cy, zf, 0.0, w=2.4, d=1.2, h=0.9, mat=kit.WOODL)
        top = t["top"]
        if k == 0:
            for j in range(3):
                kit.radio(B, cx - 0.8 + j * 0.7, cy - 0.2, top, 0.0)
            kit.record_player(B, cx + 0.85, cy - 0.1, top, 0.0)
            kit.telephone(B, cx - 0.5, cy + 0.3, top, 15.0)
            kit.typewriter(B, cx + 0.3, cy + 0.3, top, 0.0)
        else:
            kit.books_stack(B, cx - 0.8, cy - 0.2, top, 0.0, n=6, seed=42)
            kit.paint_jars(B, cx - 0.1, cy - 0.2, top, 0.0, n=5, seed=43)
            kit.typewriter(B, cx + 0.6, cy - 0.15, top, 0.0)
            kit.globe(B, cx + 0.9, cy + 0.25, top, 0.0)
            kit.cardboard_box(B, cx - 0.4, cy + 0.3, top, 0.0, w=0.5, d=0.3, h=0.2, seed=44)
        B.spot("f1_stand_%d" % (k + 1), "stand", (cx, cy - 1.0, zf), 180.0)
        _thing(B, "f1_island_%d" % (k + 1), "board", (cx, cy, top), 0.0, topic="catalogue")
    _directory(B, 3.4, 8.8, zf, 0.0, None, "f1_stand_3", "lost")
    B.spot("f1_stand_3", "stand", (3.4, 7.6, zf), 180.0)
    # ---- photo booth by the stair, wall clock, pictures, signs
    for i, x in enumerate((-15.0, -9.0, -3.0, 3.0, 9.0)):
        mannequin(d, x, 1.1, zf, ["CT_PlasterRed", "CT_PlasterGreen", "CT_PlasterBlue", "CT_PlasterPink", "CT_PlasterYellow"][i])
    kit.photo_booth(B, 6.2, 28.5, zf, 0.0)
    _thing(B, "f1_photo_booth", "machine", (6.2, 28.5, zf + 1.1), 0.0, what="photo_booth")
    kit.wall_clock(B, 0.0, 29.6, zf, 0.0, zc=3.2, r=0.3)
    kit.picture(B, -9.6, 29.6, zf, 0.0, name="painting_sea_night", w=1.2, zc=3.0)
    kit.plant(B, -5.2, 28.95, zf, 0.0, kind="palm", pot="CT_PlasterRed", h=1.5)          # (leap: a vitrine at -3.3)
    kit.fire_extinguisher(B, 22.1, 9.2, zf, 270.0)
    kit.sign_plate(B, -12.0, 17.0, zf, 0.0, name="sign_books", w=1.6, zc=3.65, hang=True)
    for nme, y, zc_ in (("sleeve_0", 5.4, 2.4), ("travel_0", 10.0, 3.0),
                        ("poster_health", 19.2, 3.0), ("travel_1", 28.3, 3.0)):
        if nme.startswith("sleeve"):
            kit.picture(B, -22.1, y, zf, 90.0, name="sleeve_0", w=0.7, zc=zc_)
        else:
            kit.poster(B, -22.1, y, zf, 90.0, name=nme, w=0.85, zc=zc_)


# ------------------------------------------------------------------------------------------------ second pass
# Things to look at, try on, listen to and ask about (the store sells no clothes, toys or records: those departments are
# for the hero's eyes and ears). Ids and spots below are new; nothing above moved.
def _umbrella(d, x, y, z, mat):
    """A closed umbrella handle up in a stand: a thin shaft, the furled canopy widening upward, a crook."""
    cyl(d, "CT_Steel", x, y, z, z + 0.8, 0.008, 4)
    cyl(d, mat, x, y, z + 0.08, z + 0.58, 0.012, 6, r1=0.048)
    box(d, "CT_Wood", x - 0.035, x + 0.035, y - 0.012, y + 0.012, z + 0.78, z + 0.82, faces="xXyYZ")


def _dress(B):
    """Lived-in dressing (docs/city_dress.md): the cloakroom's coats by the season, wet mats and umbrellas at the doors
    on rain days, felt boots in winter, the cafe after lunch, flowers on the cafe tables (fresh, then wilting), a satchel
    on the window bench after school, flowers on the counters on holidays."""
    zg, zf = 0.03, Z_SLAB1
    # the cleaner's morning before the doors open at 9: the café floor upstairs mopped between the tables
    with B.dress("night_cleaner", hours=(7, 10), open=False):
        nk.wet_floor(B, 14.9, 6.4, zf + 0.008, 90.0, w=1.6, d=1.1, seed=14)     # over the café's tiles (r4)
        nk.mop_bucket(B, 14.75, 7.55, zf, 60.0, seed=14)
    with B.dress("cloak_winter", months=(12, 1, 2)):
        dk.coats_on_rail(B, 5.0, 28.8, zg, 0.0, w=2.2, share=0.75, season="winter", seed=3)
    with B.dress("cloak_winter_b", months=(12, 1, 2)):
        dk.coats_on_rail(B, 7.9, 28.8, zg, 0.0, w=2.2, share=0.55, season="winter", seed=4)
    with B.dress("cloak_autumn", months=(3, 4, 10, 11)):
        dk.coats_on_rail(B, 5.0, 28.8, zg, 0.0, w=2.2, share=0.5, season="autumn", seed=3)
    with B.dress("cloak_autumn_b", months=(3, 4, 10, 11)):
        dk.coats_on_rail(B, 7.9, 28.8, zg, 0.0, w=2.2, share=0.3, season="autumn", seed=4)
    with B.dress("cloak_summer", months=(5, 6, 7, 8, 9)):
        dk.coats_on_rail(B, 5.0, 28.8, zg, 0.0, w=2.2, share=0.12, season="summer", seed=3)
        dk.coats_on_rail(B, 7.9, 28.8, zg, 0.0, w=2.2, share=0.12, season="summer", seed=4)
    with B.dress("doors_rain", weather=("rain", "wet")):
        dk.doormat_wet(B, -0.6, 2.2, zg + 0.014, 0.0)
        dk.doormat_wet(B, 0.6, 2.2, zg + 0.014, 0.0)
        dk.umbrella_open(B, -2.3, 3.3, zg, 30, seed=1)
        dk.umbrella_open(B, 2.5, 3.5, zg, 200, seed=2)
        dk.umbrella_stand(B, 1.9, 2.0, zg, 0, n=4, seed=4)
    with B.dress("doors_rain_east", weather=("rain", "wet")):
        dk.doormat_wet(B, 9.0, 2.2, zg + 0.002, 0.0, w=1.2)
        dk.umbrella_open(B, 11.3, 3.4, zg, 110, seed=3)
        dk.umbrella_stand(B, 10.6, 2.0, zg, 0, n=3, seed=5)
    with B.dress("doors_winter", months=(12, 1, 2), weather_not=("rain",)):
        dk.boots(B, -1.7, 2.1, zg, -4, kind="felt", seed=6)
        dk.boots(B, 8.0, 2.1, zg, 6, kind="felt", seed=7)
        dk.boots(B, 10.0, 2.1, zg, 0, kind="galoshes", seed=8)
    cafe = ((16.5, 3.4), (16.5, 6.4), (13.3, 4.9), (19.0, 8.6))
    with B.dress("cafe_lunch", hours=(13, 16), chance=0.75):
        for k, (tx, ty) in enumerate(cafe):
            dk.plate_crumbs(B, tx + 0.15, ty - 0.2, zf + 0.74, 20.0 * k, seed=k + 1)
    with B.dress("cafe_flowers", phase=(7, 0, 5), open=True):        # off the tables when the chairs go up (city_night)
        kit.vase(B, 16.5, 3.65, zf + 0.74, 0.0, seed=51)
        kit.vase(B, 13.3, 5.15, zf + 0.74, 0.0, seed=52)
    with B.dress("cafe_wilted", phase=(7, 5, 7), open=True):
        dk.vase_wilted(B, 16.5, 3.65, zf + 0.74, 0.0, seed=51)
        dk.vase_wilted(B, 13.3, 5.15, zf + 0.74, 0.0, seed=52)
    with B.dress("bench_satchel", weekdays=(0, 1, 2, 3, 4), hours=(15, 19), chance=0.6):
        dk.school_bag(B, 12.7, 2.4, zf + 0.45, 0.0, seed=3)
    with B.dress("festive_flowers", festival="any"):
        kit.vase(B, 6.4, 26.45, zg + 1.05, 0.0, seed=61)
        kit.vase(B, -5.35, 24.1, zf + 1.05, 0.0, seed=62)


def _extras(B, rnd):
    d, m = B.detail, B.m
    zg, zf = 0.03, Z_SLAB1

    # ================================================================ ground floor
    # ---- the shop window dresser's corner: a stepladder, a crate of coats, a bare dummy waiting its turn
    lx, ly = -9.0, 2.35
    for sx in (-0.26, 0.26):
        box(d, "CT_WoodLight", lx + sx - 0.02, lx + sx + 0.02, ly - 0.3, ly - 0.26, zg, zg + 1.3)
        box(d, "CT_WoodLight", lx + sx - 0.02, lx + sx + 0.02, ly + 0.26, ly + 0.3, zg, zg + 1.3)
    for k, z_ in enumerate((0.35, 0.7, 1.05)):
        box(d, "CT_Wood", lx - 0.26, lx + 0.26, ly - 0.34, ly - 0.06, zg + z_, zg + z_ + 0.03)
    box(d, "CT_Wood", lx - 0.3, lx + 0.3, ly - 0.3, ly + 0.3, zg + 1.3, zg + 1.33)
    rbox(d, "CT_WoodLight", -7.7, 2.5, zg, zg + 0.32, 0.3, 0.2, 12.0)
    for k, c in enumerate(("CT_PlasterBlue", "CT_PlasterRed", "CT_PlasterGreen")):       # folded coats in the crate
        rbox(d, c, -7.85 + k * 0.15, 2.5, zg + 0.32, zg + 0.40, 0.07, 0.16, 12.0)
    mannequin(d, -10.0, 2.7, zg, "CT_PlasterGrey", ang=200.0)
    B.spot("g_window_dresser", "work", (lx, 2.95, zg), 0.0)
    B.spot("g_window_watch", "stand", (lx + 0.2, 4.6, zg), 0.0)
    _thing(B, "g_window_display", "board", (lx, 2.45, zg + 1.25), 180.0, topic="window")

    # ---- the delivery day at the grocery: a chalk board on the queue line, crates and a pallet by the wall
    cx_, cy_ = -8.3, 10.7
    for sx in (-0.5, 0.5):
        box(d, "CT_Steel", cx_ + sx - 0.02, cx_ + sx + 0.02, cy_ + 0.0, cy_ + 0.04, zg, zg + 1.75, faces="xXyYZ")
    kit.blackboard(B, cx_, cy_, zg, 0.0, w=0.8, h=0.75, zb=0.85, seed=5)
    _thing(B, "g_chalk_board", "board", (cx_, cy_ - 0.05, zg + 1.2), 0.0, topic="queue")
    box(d, "CT_Wood", -8.35, -6.85, 12.5, 13.4, zg, zg + 0.14)
    for k, (px, pz, c) in enumerate(((-7.9, 0.14, "CT_WoodLight"), (-7.3, 0.14, "CT_WoodLight"),
                                     (-7.9, 0.40, "CT_WoodLight"), (-7.3, 0.40, "CT_WoodLight"), (-7.6, 0.66, "CT_WoodLight"))):
        rbox(d, c, px, 12.95, zg + pz, zg + pz + 0.26, 0.27, 0.19, 0.0)
        box(d, "CT_PlasterGrey", px - 0.2, px + 0.2, 12.755, 12.76, zg + pz + 0.06, zg + pz + 0.2, faces="y")
    kit.bottles(B, -7.6, 13.0, zg + 0.92, 0.0, n=3, seed=9)
    _thing(B, "g_delivery_pile", "board", (-7.6, 12.95, zg + 0.8), 180.0, topic="delivery")
    for k in range(3):
        B.spot("g_delivery_queue_%d" % (k + 1), "stand", (-12.0, 10.0 - k * 1.0, zg), 180.0)

    # ---- the cloakroom: an umbrella stand (the yellow one with the duck handle comes and goes) and the coat hooks to read
    ux, uy = 9.3, 26.2
    cyl(d, "CT_PlasterGrey", ux, uy, zg, zg + 0.5, 0.15, 8, r1=0.13)
    for k, (dx, dy, c) in enumerate(((-0.05, -0.04, "CT_PlasterGrey"), (0.05, 0.03, "CT_Steel"), (-0.02, 0.06, "CT_PlasterBlue"),
                                     (0.04, -0.06, "CT_PlasterYellow"))):
        _umbrella(d, ux + dx, uy + dy, zg + 0.35, c)
    _thing(B, "g_umbrella_stand", "board", (ux, uy, zg + 0.9), 0.0, topic="umbrellas")
    _thing(B, "g_cloak_hooks", "board", (5.0, 28.6, zg + 1.3), 0.0, topic="cloak")
    B.spot("g_cloak_wait", "stand", (6.4, 24.6, zg), 180.0)

    # ---- the tannoy over the back wall of the ground hall
    _tannoy(B, -6.4, 29.6, zg + 2.45, "g_tannoy")

    # ---- shoes: the low slanted mirror by the try-on stools
    _thing(B, "g_shoe_mirror", "board", (-22.0, 9.45, zg + 0.9), 90.0, topic="mirror")

    # ---- toys: a clockwork railway on a low table, to watch and wind (nothing to buy)
    tx, ty = 15.8, 24.0
    t = kit.table(B, tx, ty, zg, 90.0, w=1.5, d=1.0, h=0.5, solid=True)
    tt = t["top"]
    for k in range(20):
        a = k / 20.0 * 2 * math.pi
        px, py = tx + 0.35 * math.cos(a), ty + 0.6 * math.sin(a)
        rbox(d, "CT_Steel", px, py, tt, tt + 0.012, 0.045, 0.015, math.degrees(a) + 90.0)
    for k, (c, off) in enumerate((("CT_PlasterRed", 0.0), ("CT_PlasterBlue", 0.30), ("CT_PlasterBlue", 0.5))):
        a = 0.6 + off
        px, py = tx + 0.35 * math.cos(a), ty + 0.6 * math.sin(a)
        rbox(d, c, px, py, tt + 0.012, tt + (0.07 if k else 0.09), 0.035 if k else 0.04, 0.07 if k else 0.09, math.degrees(a) + 90.0)
    rbox(d, "CT_PlasterYellow", tx, ty, tt, tt + 0.07, 0.1, 0.1, 0.0)
    _thing(B, "g_toy_train", "machine", (tx, ty, tt + 0.1), 270.0, what="toy_train")
    B.spot("g_toy_look", "stand", (tx - 0.9, ty, zg), 270.0)

    # ================================================================ first floor
    # ---- a fitting cubicle (curtain, mirror, a stool, a hook) in the clothes department
    fx, fy = -16.74, 17.5
    box(m, "CT_WoodLight", fx - 0.03, fx + 0.01, fy - 0.7, fy + 0.7, zf, zf + 2.0)
    for sy in (-0.7, 0.7):
        box(m, "CT_WoodLight", fx - 0.03, fx + 1.4, fy + sy - 0.02, fy + sy + 0.02, zf, zf + 2.0)
    kit.mirror(B, fx + 0.01, fy, zf, 90.0, zc=1.25, w=0.55, h=1.35)
    kit.curtains(B, fx + 1.4, fy, zf, 90.0, w=1.2, h=2.05, mat="CT_PlasterRed", open_=0.55)
    kit.stool(B, fx + 0.6, fy, zf, 270.0, h=0.45)
    box(d, "CT_Steel", fx + 0.01, fx + 0.06, fy - 0.55, fy - 0.35, zf + 1.78, zf + 1.8)
    for k in range(3):
        cyl(d, "CT_PlasterGreen", fx + 0.05, fy - 0.45 + k * 0.05, zf + 1.4, zf + 1.78, 0.02, 4)
    B.lamp((fx + 0.6, fy, zf + 1.95), lumens=400, colour="#FFD2A0", radius=2.4)
    _thing(B, "f1_fitting_room", "craft", (fx + 0.7, fy, zf + 1.1), 90.0, what="fitting_room")
    _thing(B, "f1_fitting_mirror", "board", (fx + 0.02, fy, zf + 1.25), 90.0, topic="mirror")
    _switch(B, fx + 1.0, fy + 0.68, 0.0, zf + 1.2, "light_switch_fitting", 3)
    B.spot("f1_fitting_wait", "stand", (fx + 2.3, fy - 0.3, zf), 270.0)
    _thing(B, "f1_clothes_rail", "board", (-20.4, 14.1, zf + 1.1), 90.0, topic="clothes")

    # ---- the listening booth: three panels, a roof, a player on a shelf, a stool; a hanging sign
    bx, by = -17.95, 7.1
    for sy in (-1.0, 1.0):
        box(m, "CT_PlasterBlue", bx, bx + 1.5, by + sy - 0.03, by + sy + 0.03, zf, zf + 2.0)
    box(m, "CT_PlasterBlue", bx - 0.02, bx + 0.02, by - 1.0, by + 1.0, zf, zf + 2.0)
    box(d, "CT_WoodLight", bx, bx + 1.55, by - 1.03, by + 1.03, zf + 2.0, zf + 2.05)
    sh = kit.table(B, bx + 0.3, by, zf, 90.0, w=1.2, d=0.45, h=0.72, solid=False)
    kit.record_player(B, bx + 0.3, by - 0.2, sh["top"], 90.0)
    kit.books_stack(B, bx + 0.3, by + 0.4, sh["top"], 0.0, n=4, seed=51)
    kit.poster(B, bx + 0.02, by + 0.6, zf, 90.0, name="sleeve_2", w=0.45, zc=1.5)
    kit.poster(B, bx + 0.02, by - 0.6, zf, 90.0, name="sleeve_5", w=0.45, zc=1.5)
    st = kit.stool(B, bx + 1.0, by, zf, 270.0, h=0.45)
    _thing(B, "f1_booth_player", "machine", (bx + 0.3, by - 0.2, sh["top"] + 0.1), 90.0, what="record_booth")
    _seat(B, "f1_booth_stool", st)
    B.lamp((bx + 0.75, by, zf + 1.9), lumens=450, colour="#FFC890", radius=2.6)
    B.spot("f1_booth_listener", "seat", (bx + 1.0, by, zf), 270.0)

    # ---- the lost-and-found desk: a counter, the shelves behind it, an umbrella stand, a microphone for announcements
    dx, dy = 8.6, 9.6
    # the desk runs 8.33..9.88 (it used to stand through the column at (8, 10)); the ids and spots stay where they were
    kit.shop_counter(B, dx + 0.5, dy, zf, 0.0, w=1.55, d=0.7, mat=kit.WOODL, top="CT_TileWhite", front="CT_PlasterBlue", till=False)
    kit.shop_shelf(B, dx, 11.55, zf, 0.0, w=2.0, h=2.0, levels=4, goods="boxes", seed=77)
    _back(B, dx - 1.0, dx + 1.0, 11.56, zf, 2.0, trim="CT_PlasterBlue")
    box(d, "CT_Wood", dx - 0.1, dx + 0.4, dy - 0.15, dy + 0.05, zf + 1.05, zf + 1.17)           # a violin case, lost
    for k, (gx, gy) in enumerate(((dx + 0.55, dy - 0.05), (dx + 0.7, dy + 0.1))):
        blob(d, ("CT_PlasterRed", "CT_PlasterGrey")[k], gx, gy, zf + 1.09, 0.06, 5)
    sk.mug(B, dx + 0.88, dy - 0.12, zf + 1.05, 0.0, mat="CT_PlasterRed")
    kit.table_lamp(B, dx + 1.1, dy + 0.12, zf + 1.05, 0.0, light=True)
    ux2, uy2 = 10.2, 9.7
    cyl(d, "CT_PlasterGrey", ux2, uy2, zf, zf + 0.5, 0.15, 8, r1=0.13)
    for dxu, dyu, c in ((-0.05, -0.04, "CT_PlasterBlue"), (0.05, 0.03, "CT_PlasterYellow"), (0.0, 0.07, "CT_Steel")):
        _umbrella(d, ux2 + dxu, uy2 + dyu, zf + 0.35, c)
    mic_x = dx - 0.2
    cyl(d, "CT_Steel", mic_x, dy + 0.15, zf + 1.05, zf + 1.3, 0.012, 4)
    cyl(d, "CT_PlasterGrey", mic_x, dy + 0.15, zf + 1.3, zf + 1.36, 0.035, 6)
    B.spot("f1_lost_desk", "counter", (dx, dy - 0.9, zf), 180.0)
    B.spot("f1_lost_work", "work", (dx, dy + 0.8, zf), 0.0)
    _thing(B, "f1_lost_desk", "counter", (dx + 0.4, dy, zf + 1.05), 0.0, service="lost", role="cashier")
    _thing(B, "f1_lost_mic", "machine", (mic_x, dy + 0.15, zf + 1.3), 0.0, what="announce_mic")
    _thing(B, "f1_lost_shelf", "shelf", (dx, 11.3, zf + 1.1), 0.0, topic="lost_things")
    _thing(B, "f1_lost_umbrellas", "board", (ux2, uy2, zf + 0.8), 0.0, topic="umbrellas")

    # ---- the tannoy of the upper hall, the café's menu, the stationery island's typewriter, the radios
    _tannoy(B, 9.4, 29.6, zf + 2.45, "f1_tannoy")
    _thing(B, "f1_cafe_menu", "board", (20.86, 4.5, zf + 0.62), 270.0, topic="cafe_menu")
    _thing(B, "f1_typewriter", "craft", (5.6, 15.35, zf + 1.05), 0.0, what="typewriter")
    _thing(B, "f1_island_radio", "machine", (-5.8, 15.3, zf + 1.1), 0.0, what="radio")


def _tannoy(B, x, y, z, tid):
    """A horn loudspeaker on a short steel column bracketed to the wall (y = wall face): a driver can, a flared horn
    built of four shrinking frames, a bracket, a cable down the wall."""
    d = B.detail
    box(d, "CT_Steel", x - 0.03, x + 0.03, y - 0.34, y, z - 0.03, z + 0.03)                       # arm out of the wall
    box(d, "CT_Steel", x - 0.05, x + 0.05, y - 0.34, y - 0.30, z - 0.35, z + 0.2)                 # the column
    box(d, "CT_PlasterGrey", x - 0.09, x + 0.09, y - 0.46, y - 0.34, z - 0.09, z + 0.09)          # driver can
    for k, (r, y0) in enumerate(((0.12, 0.46), (0.17, 0.56), (0.23, 0.66), (0.30, 0.76))):
        box(d, "CT_PlasterGrey" if k % 2 else "CT_Steel", x - r, x + r, y - y0 - 0.10, y - y0, z - r, z + r, faces="xXZz")
    box(d, "CT_ConcreteDark", x - 0.27, x + 0.27, y - 0.861, y - 0.86, z - 0.27, z + 0.27, faces="y")
    box(d, "CT_Steel", x + 0.06, x + 0.07, y - 0.02, y - 0.012, zg_floor(z) , z - 0.05)
    _thing(B, tid, "machine", (x, y - 0.6, z), 0.0, what="tannoy")


def zg_floor(z):
    return 0.03 if z < 4.0 else Z_SLAB1


def _hooks(B, x0, x1, y, zf):
    """Numbered plates over the cloakroom racks (atlas labels) and a few dangling tags."""
    n = 6
    for k in range(n):
        xx = x0 + (x1 - x0) * k / (n - 1)
        kit.poster(B, xx, y, zf, 0.0, name="label_%02d" % (10 + k * 3), w=0.16, zc=2.15)
    for k in range(4):
        xx = x0 + 0.25 + k * (x1 - x0 - 0.5) / 3.0
        box(B.detail, "CT_TileWhite", xx - 0.03, xx + 0.03, y - 0.36, y - 0.35, zf + 1.55, zf + 1.62, faces="y")


def _abacus(d, x, y, z, yaw=0.0):
    """A wooden abacus, six wires, a few beads pushed over (z = the desk top)."""
    box(d, "CT_Wood", x - 0.17, x + 0.17, y - 0.07, y + 0.07, z, z + 0.015)
    box(d, "CT_Wood", x - 0.17, x - 0.155, y - 0.07, y + 0.07, z, z + 0.2)
    box(d, "CT_Wood", x + 0.155, x + 0.17, y - 0.07, y + 0.07, z, z + 0.2)
    box(d, "CT_Wood", x - 0.17, x + 0.17, y - 0.07, y + 0.07, z + 0.2, z + 0.215)
    for k in range(5):
        zz = z + 0.03 + k * 0.034
        box(d, "CT_Steel", x - 0.155, x + 0.155, y - 0.003, y + 0.003, zz + 0.012, zz + 0.016)
        for j in range(3):
            bx = x - 0.13 + (0.0 if k % 2 else 0.18) + j * 0.034
            box(d, ("CT_PlasterRed", "CT_PlasterYellow")[k % 2], bx, bx + 0.028, y - 0.012, y + 0.012, zz, zz + 0.026)


def _third(B, rnd):
    """Third layer: price cards, hanging signs, tills that look used, benches by the stair, the staff door and notices."""
    d = B.detail
    zg, zf = 0.03, Z_SLAB1
    # price cards on the sales counters (customer edge) and small hanging signs per department
    for (cx, cy, z0) in ((-12.0, 12.5, zg), (-12.0, 22.5, zg), (12.0, 12.5, zg), (12.0, 22.5, zg),
                         (-12.0, 12.5, zf), (-12.0, 22.5, zf), (12.0, 12.5, zf), (12.0, 22.5, zf)):
        for k, dx in enumerate((-1.2, 1.4)):
            kit.menu_board(B, cx + dx, cy - 0.22, z0 + 1.05, 0.0, name="price_%d" % ((k + int(cy)) % 2), w=0.26, zc=0.1, seed=int(cx + cy) + k)
    kit.sign_plate(B, -12.0, 12.5, zg, 0.0, name="sign_bread", w=1.3, zc=3.55, hang=True)
    kit.sign_plate(B, 15.8, 24.0, zg, 0.0, name="sign_toys", w=1.1, zc=3.2, hang=True)
    kit.sign_plate(B, -17.95 + 0.75, 7.1, zf, 0.0, name="sign_quiet", w=0.7, zc=2.45, hang=True)
    # tills that look used: abacus, a paper roll on a spike, a queue lane
    for k, cx in enumerate((-4.6, 4.6)):
        _abacus(d, cx + 0.55, 5.85, zg + 1.08)
        cyl(d, "CT_Steel", cx + 0.1, 6.25, zg + 1.08, zg + 1.22, 0.004, 3)
        cyl(d, "CT_TileWhite", cx + 0.1, 6.25, zg + 1.08, zg + 1.14, 0.04, 6)
        st.queue_posts(B, [(cx - 0.75, 4.35), (cx - 0.75, 3.65), (cx - 0.75, 2.95), None, (cx + 0.75, 2.95), (cx + 0.75, 3.65),
                           (cx + 0.75, 4.35)], zg)
    _abacus(d, -5.5, 23.9, zf + 1.08)
    cyl(d, "CT_Steel", -6.4, 24.2, zf + 1.08, zf + 1.22, 0.004, 3)
    cyl(d, "CT_TileWhite", -6.4, 24.2, zf + 1.08, zf + 1.14, 0.04, 6)
    st.queue_posts(B, [(-6.75, 22.3), (-6.75, 21.6), (-6.75, 20.9), None, (-5.25, 20.9), (-5.25, 21.6), (-5.25, 22.3)], zf)
    # a bench by each foot of the stair, both halls
    for tid, x, yw, z0 in (("g_stair_bench_w", -3.3, 90.0, zg), ("g_stair_bench_e", 3.3, 270.0, zg),
                           ("f1_stair_bench_w", -3.3, 90.0, zf), ("f1_stair_bench_e", 3.3, 270.0, zf)):
        r = kit.bench(B, x, 22.6, z0, yw, w=1.6, kind="park")
        _seat(B, tid, r)
        B.spot(tid, "bench", (x, 22.6, z0), yw)
    # the staff door in the back wall, its notice board, hooks on the cloak racks
    box(d, "CT_Door", -8.0, -7.0, 29.57, 29.6, zg, zg + 2.05, faces="y")
    box(d, "CT_Steel", -8.04, -6.96, 29.55, 29.6, zg + 2.05, zg + 2.09)
    kit.sign_plate(B, -7.5, 29.6, zg, 0.0, name="sign_quiet", w=0.5, zc=2.35)
    _thing(B, "g_staff_door", "door", (-7.5, 29.5, zg + 1.0), 0.0, to="staff")
    _switch(B, -8.55, 29.6, 0.0, zg + 1.2, "light_switch_staff", "room")
    kit.notice_board(B, -5.7, 29.6, zg, 0.0, w=0.8, zc=1.45, seed=91)
    _thing(B, "g_staff_board", "board", (-5.7, 29.5, zg + 1.45), 0.0, topic="staff")
    _hooks(B, 4.3, 8.6, 29.6, zg)


def _stair_rails(B, n, g, r_, ya, yl, hole):
    d = B.detail
    z0 = 0.03
    for x, rise_up_toward in ((-1.8, "+"), (1.8, "-")):
        xa, xb = (x - 0.03, x + 0.03) if x < 0 else (x - 0.03, x + 0.03)
        if x < 0:      # flight A rises with y
            sheared_bar(d, "CT_Steel", xa, xb, ya, z0 + 0.95, yl, z0 + r_ * n + 0.95, 0.04)
        else:          # flight B rises as y falls
            sheared_bar(d, "CT_Steel", xa, xb, ya, z0 + r_ * 2 * n + 0.95, yl, z0 + r_ * n + 0.95, 0.04)
        for k in range(0, n + 1, 3):
            yy = ya + k * g
            zz = (z0 + r_ * k) if x < 0 else (z0 + r_ * (2 * n - k))
            box(d, "CT_Steel", x - 0.015, x + 0.015, min(yy, yl) - 0.015, min(yy, yl) + 0.015, zz, zz + 0.95)


def _polish(B):
    """Interiors pass 2026-12-22 (what the hall lacked at eye height): departments as islands of parquet with a dark
    border instead of one pale floor, an enamel lamp over each counter, the hanging signs every department lacked, a
    group of dressed dummies on a podium at the main door, stepped promotion stands at the aisle ends, wire baskets by
    the doors, paper bags at the tills, a box being unpacked at the grocery wall, the floor staff's corner by the staff
    door (her chair and cardigan, a thermos, the calendar, a broom)."""
    d = B.detail
    zg, zf = 0.03, Z_SLAB1
    # ---- floor zones (flat, 3 mm over the floor; the café's wet-floor strokes are lifted over them in _dress)
    for z0 in (zg, zf):
        for cx in (-12.0, 12.0):
            for cy in (12.5, 22.5):
                sk.floor_rect(d, "CT_WoodLight", cx - 3.0, cx + 3.0, cy - 1.75, cy + 2.6, z0 + 0.003, border="CT_Wood", bw=0.1)
    sk.floor_rect(d, "CT_WoodLight", -22.05, -16.6, 2.9, 10.1, zg + 0.003, border="CT_Wood", bw=0.1)     # shoes
    sk.floor_rect(d, "CT_WoodLight", 15.9, 22.05, 2.9, 11.0, zg + 0.003, border="CT_Wood", bw=0.1)      # household
    sk.floor_rect(d, "CT_WoodLight", -22.05, -16.6, 2.9, 11.0, zf + 0.003, border="CT_Wood", bw=0.1)     # records
    # (the café's floor: black-and-white tiles, _r4)
    # ---- an enamel dome over each sales counter's till end (decor: the hall's real lights are the grid above), the department
    # colours; and the hanging signs the departments lacked
    cols = {(-12.0, 12.5): "CT_PlasterGreen", (-12.0, 22.5): "CT_PlasterPink", (12.0, 12.5): "CT_PlasterBlue",
            (12.0, 22.5): "CT_PlasterYellow"}
    cols1 = {(-12.0, 12.5): "CT_PlasterBlue", (-12.0, 22.5): "CT_PlasterRed", (12.0, 12.5): "CT_PlasterGreen",
             (12.0, 22.5): "CT_PlasterYellow"}
    for z0, ceil_, cm in ((zg, Z_SLAB0, cols), (zf, Z_ROOF0, cols1)):
        for (cx, cy), mat in cm.items():
            sk.pendant_saucer(B, cx + 1.4, cy + 0.15, ceil_, drop=ceil_ - (z0 + 2.75), style="dome", mat=mat)
    for (x, y, z0, nm) in ((12.0, 12.5, zg, "sign_fabric"), (-12.0, 22.5, zf, "sign_gym"), (12.0, 12.5, zf, "sign_greens"),
                           (12.0, 22.5, zf, "sign_souvenirs")):
        kit.sign_plate(B, x, y, z0, 0.0, name=nm, w=1.3, zc=3.55, hang=True)
    # ---- a rhythm of hanging signs either side of the main aisle, pointing the way to the departments
    for (x, y, z0, nm) in ((-2.6, 13.0, zg, "sign_milk"), (2.6, 13.0, zg, "sign_fabric"), (-2.6, 18.5, zg, "sign_bread"),
                           (2.6, 18.5, zg, "sign_toys"), (-2.6, 13.0, zf, "sign_books"), (2.6, 13.0, zf, "sign_greens"),
                           (-2.6, 18.5, zf, "sign_gym"), (2.6, 18.5, zf, "sign_souvenirs")):
        kit.sign_plate(B, x, y, z0, 0.0, name=nm, w=1.0, zc=3.35, hang=True)
    # ---- dressed dummies on a podium by the main door: this season's coat, a frock, a suit and hat
    px, py = -7.4, 6.4
    sk.podium(B, px, py, zg, 0.0, r=0.95, h=0.16)
    for k, (dx, dy, yw, outfit, mat, mat2, hat) in enumerate(((-0.45, 0.25, -15.0, "coat", "CT_PlasterYellow", "CT_Leather", None),
                                                              (0.1, -0.3, 5.0, "dress", "CT_PlasterRed", None, None),
                                                              (0.5, 0.3, 25.0, "suit", "CT_PlasterBlue", "CT_PlasterGrey", "CT_Wood"))):
        sk.mannequin(B, px + dx, py + dy, zg + 0.16, yw, outfit=outfit, mat=mat, mat2=mat2 or "CT_PlasterGrey", hat=hat,
                     pose=(-0.6, 0.0, 0.5)[k])
    sk.price_tag(B, px + 0.55, py - 0.75, zg + 0.16, 0.0, cell="label_12", h=0.2, w=0.14)
    # ---- stepped promotion stands at aisle ends (tea and tins downstairs, stationery up)
    sk.display_steps(B, 5.6, 9.3, zg, 0.0, w=1.5, d=0.9, trim="CT_PlasterGreen",
                     goods=["CT_PlasterGreen", "CT_PlasterYellow", "CT_SteelRed", "CT_TileWhite"], seed=1)
    sk.price_tag(B, 5.0, 8.85, zg + 0.35, 0.0, cell="label_03")
    sk.display_steps(B, -6.3, 19.2, zg, 90.0, w=1.5, d=0.9, trim="CT_PlasterRed",
                     goods=["CT_PlasterRed", "CT_TileWhite", "CT_PlasterPink", "CT_PlasterBlue"], seed=2)
    sk.display_steps(B, -5.4, 9.3, zf, 0.0, w=1.5, d=0.9, trim="CT_PlasterBlue",
                     goods=["CT_PlasterBlue", "CT_Paper", "CT_PlasterYellow", "CT_PlasterRed"], seed=3)
    sk.price_tag(B, -4.8, 8.85, zf + 0.35, 0.0, cell="label_21")
    # ---- round displays built round the columns on the main aisle (the view in from the main door was the bare
    # column), the hall's clock on the first one, facing the door
    for (cx, cy, z0, gd, sd) in ((-8.0, 20.0, zg, ["CT_PlasterPink", "CT_PlasterBlue", "CT_TileWhite", "CT_PlasterYellow"], 6),
                                 (0.0, 10.0, zf, ["CT_PlasterBlue", "CT_Paper", "CT_PlasterRed", "CT_TileWhite"], 7),
                                 (8.0, 20.0, zf, ["CT_PlasterGreen", "CT_PlasterYellow", "CT_Wood", "CT_PlasterRed"], 8)):
        sk.column_display(B, cx, cy, z0, rc=0.3, r=0.85, goods=gd, seed=sd)
    sk.clock_only(B, 0.0, 9.7, zg, 0.0, zc=3.88, r=0.26, face="clock_2")
    # ---- wire baskets by the doors, paper bags folded by the tills
    sk.basket_stack(B, 3.4, 2.35, zg, 10.0, n=5)
    sk.basket_stack(B, 7.2, 2.6, zg, -8.0, n=4)
    sk.basket_stack(B, -5.9, 22.6, zf, 0.0, n=3)
    for cx in (-4.6, 4.6):
        sk.paper_bag(B, cx + 1.15, 6.25, zg, 15.0, seed=1)
        sk.paper_bag(B, cx + 1.25, 5.85, zg, -20.0, fill="CT_Leaf", seed=2)
    # ---- the grocery wall: a carton being unpacked onto the shelves, another waiting
    sk.open_box(B, -21.25, 16.55, zg, 90.0, goods=("CT_PlasterRed", "CT_TileWhite", "CT_PlasterYellow"), seed=4)
    kit.cardboard_box(B, -21.3, 17.15, zg, 85.0, seed=41)
    # ---- the floor staff's corner by the staff door: her chair with the cardigan, a stool with a thermos and mug, the
    # calendar, a broom against the wall
    ch = kit.chair(B, -6.3, 28.85, zg, 160.0, kind="wood")
    sx, sy, sz, syw = ch["seats"][0]
    a = math.radians(syw)
    sk.cardigan(B, sx - math.sin(a) * 0.2, sy + math.cos(a) * 0.2, zg + 0.86, syw, mat="CT_PlasterRed", w=0.36, hang=0.3)
    st = kit.stool(B, -5.55, 28.95, zg, 0.0, h=0.45)
    sk.thermos(B, -5.6, 28.92, zg + 0.45, 20.0, mat="CT_PlasterGreen")
    sk.mug(B, -5.45, 29.02, zg + 0.45, 120.0)
    kit.poster(B, -4.55, 29.6, zg, 0.0, name="chart_calendar", w=0.4, zc=1.5)
    sk.broom(B, -8.75, 29.45, zg, 0.0)


# ------------------------------------------------------------------------------------------------ leap pass
# Interiors "leap" 2026-12-22: the store as a real Univermag of departments instead of a pale hall with everything at
# waist height. Structure (ceiling beams on the column lines, flared column heads, a skirting and a red band round the
# walls), floors per department (terrazzo main aisles, a brass-and-red star at the main door, a checker floor in the
# grocery's self-service, a dotted floor in the toys, dark parquet in fabrics and fashion, a showroom parquet), tall
# shelving full of goods to the window sills, free-standing gondolas making aisles, big hung department boards, lit
# vitrines facing into the hall, a festive pyramid round the column the main door looks at, a perfume island, a
# crockery pyramid, bolt racks, a fashion podium with five dressed dummies, the furniture showroom as a room (wallpaper,
# a partition with a carpet on it, a glass cabinet, a pendant over the coffee table), a rug rack, the toys corner's
# horse and bear, brass-topped queue posts. Nothing that carries a thing or a spot moved.
def _beams(B, z_ceil, hole=None):
    """Down-stand beams on the column lines (y 10, y 20 across; x 0, +-8, +-16 along) and flared column heads."""
    d = B.detail
    xi = HW - T
    for yb in (10.0, 20.0):
        box(d, "CT_ConcreteWhite", -xi, xi, yb - 0.25, yb + 0.25, z_ceil - 0.4, z_ceil, faces="yYz")
    for xb in (-16.0, -8.0, 0.0, 8.0, 16.0):
        spans = [(ARC + GLASS_WALL if z_ceil < 5 else T, D - T)]
        if hole and xb == 0.0:
            spans = [(spans[0][0], hole[2] - 0.05)]
        for (y0, y1) in spans:
            for (a, b) in ((y0, 9.75), (10.25, 19.75), (20.25, y1)):
                if b - a > 0.1:
                    box(d, "CT_ConcreteWhite", xb - 0.22, xb + 0.22, a, b, z_ceil - 0.34, z_ceil, faces="xXz")
    for cxx in (-16.0, -8.0, 0.0, 8.0, 16.0):
        for cyy in (10.0, 20.0):
            if cxx == 0.0 and cyy == 20.0:
                continue
            cyl(d, "CT_ConcreteWhite", cxx, cyy, z_ceil - 0.75, z_ceil - 0.4, 0.31, 10, r1=0.42)
    # the coffers over the four counters painted warm: from the aisles the departments read as pools of light
    for sx in (-1, 1):
        for (y0, y1) in ((10.25, 19.75), (20.25, D - T)):
            x0, x1 = sorted((sx * 8.22, sx * 15.78))
            zc_ = z_ceil - 0.003
            d.face("CT_PlasterYellow", [(x0, y0, zc_), (x0, y1, zc_), (x1, y1, zc_), (x1, y0, zc_)])
    # a coloured coffer over the toys (ground) / over the café (upper floor), and over the fashion podium upstairs
    zc_ = z_ceil - 0.003
    cells = ((16.22, HW - T, 20.25, D - T, "CT_PlasterBlue"),) if z_ceil < 5 else \
        ((16.22, HW - T, T, 9.75, "CT_PlasterPink"), (-15.78, -8.22, T, 9.75, "CT_PlasterPink"))
    for (x0, x1, y0, y1, mat) in cells:
        d.face(mat, [(x0, y0, zc_), (x0, y1, zc_), (x1, y1, zc_), (x1, y0, zc_)])


def _walls(B, zf, h_band=None, dado=None, h_dado=1.15, walls=(0, 1, 2)):
    """A dark skirting round the hall's walls, a painted dado (mat dado, up to h_dado, a walnut rail on it) on the walls
    listed (0 west, 1 east, 2 back) and, on the ground floor, a red band under the clerestory windows."""
    d = B.detail
    xi = HW - T
    yb = D - T
    y0 = ARC + GLASS_WALL if zf < 1 else T
    sides = (((-xi + 0.004, yb), (-xi + 0.004, y0)), ((xi - 0.004, y0), (xi - 0.004, yb)), ((xi, yb - 0.004), (-xi, yb - 0.004)))
    for k, (p0, p1) in enumerate(sides):
        d.face("CT_ConcreteDark", [(p0[0], p0[1], zf), (p1[0], p1[1], zf), (p1[0], p1[1], zf + 0.12), (p0[0], p0[1], zf + 0.12)])
        if dado and k in walls:
            q0 = (p0[0] + (0.002 if k == 0 else -0.002 if k == 1 else 0.0), p0[1] - (0.002 if k == 2 else 0.0))
            q1 = (p1[0] + (0.002 if k == 0 else -0.002 if k == 1 else 0.0), p1[1] - (0.002 if k == 2 else 0.0))
            d.face(dado, [(q0[0], q0[1], zf + 0.12), (q1[0], q1[1], zf + 0.12), (q1[0], q1[1], zf + h_dado), (q0[0], q0[1], zf + h_dado)])
            nx, ny = ((0.03, 0.0), (-0.03, 0.0), (0.0, -0.03))[k]
            r0 = (q0[0] + nx, q0[1] + ny)
            r1 = (q1[0] + nx, q1[1] + ny)
            d.face("CT_Wood", [(r0[0], r0[1], zf + h_dado - 0.03), (r1[0], r1[1], zf + h_dado - 0.03), (r1[0], r1[1], zf + h_dado + 0.03),
                               (r0[0], r0[1], zf + h_dado + 0.03)])
            d.face("CT_Wood", [(r0[0], r0[1], zf + h_dado + 0.03), (r1[0], r1[1], zf + h_dado + 0.03), (q1[0], q1[1], zf + h_dado + 0.03),
                               (q0[0], q0[1], zf + h_dado + 0.03)])
        if h_band:
            d.face("CT_PlasterRed", [(p0[0], p0[1], zf + h_band), (p1[0], p1[1], zf + h_band), (p1[0], p1[1], zf + h_band + 0.12),
                                     (p0[0], p0[1], zf + h_band + 0.12)])


def _drapes(B, x, y, ceil, z_low, cells, w=0.9, yaw=0.0, gap=1.3):
    """[ceiling] Long fabric drapes hung from a rod under the ceiling (atlas fabric_*, both faces), side by side."""
    p = kit._P(B, x, y, 0.0, yaw, "drapes")
    p.kind = "ceiling"
    n = len(cells)
    L = (n - 1) * gap
    p.rod("CT_Brass", (-L / 2 - w / 2 - 0.1, 0.0, ceil - 0.25), (L / 2 + w / 2 + 0.1, 0.0, ceil - 0.25), 0.025, 4)
    for s in (-L / 2 - w / 2, L / 2 + w / 2):
        p.rod("CT_Steel", (s, 0.0, ceil - 0.25), (s, 0.0, ceil), 0.008, 3)
    for i, c in enumerate(cells):
        u = -L / 2 + i * gap
        u0, v0, u1, v1 = kit._uvrect(c)
        rect = (0.0, 0.0, 1.0, min(1.0, (ceil - 0.27 - z_low) / w * (u1 - u0) / max(1e-6, v1 - v0)))
        p.card_front(c, u - w / 2, u + w / 2, z_low, ceil - 0.27, -0.004, rect=rect)
        p.card_back(c, u - w / 2, u + w / 2, z_low, ceil - 0.27, 0.004, rect=rect)
        p.box("CT_Brass", u - w / 2, u + w / 2, -0.01, 0.01, z_low - 0.04, z_low, f="xXyYz")
    return p.done()


def _wallpaper(B, x0, x1, y, z0, z1, cell, tile=0.6, skip=None, yaw=0.0):
    """Wallpaper strips (an atlas pattern cell per tile) on a wall facing yaw 0 (-y) at the plane y, or yaw 90 (+x) at
    the plane x = y (then x0..x1 run along the wall in y)."""
    p = kit._P(B, 0.0, 0.0, 0.0, 0.0, "wallpaper")
    p.kind = "wall"
    nx = max(1, int(round((x1 - x0) / tile)))
    nz = max(1, int(round((z1 - z0) / tile)))
    sx, sz = (x1 - x0) / nx, (z1 - z0) / nz
    for i in range(nx):
        for j in range(nz):
            a, b = x0 + i * sx, x0 + (i + 1) * sx
            c, e = z0 + j * sz, z0 + (j + 1) * sz
            if skip and skip((a + b) / 2, (c + e) / 2):
                continue
            if yaw == 0.0:
                p.card(cell, (a, y, c), (b, y, c), (b, y, e), (a, y, e))
            else:                                   # facing +x: seen from there the lower y is on the left
                p.card(cell, (y, a, c), (y, b, c), (y, b, e), (y, a, e))
    return p.done()


def _glass_cabinet(B, x, y, z, yaw, w=1.6, seed=0):
    """[wall] A 1960s glass-fronted sideboard: a walnut body with two doors and legs, a glazed cabinet on it with two
    glass shelves of crystal and a few books, a vase on top."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "glass_cabinet")
    p.kind = "wall"
    a, b = -w / 2, w / 2
    for u in (a + 0.06, b - 0.06):
        for v in (-0.38, -0.06):
            p.cyl("CT_Wood", u, v, 0.0, 0.18, 0.018, 4, r1=0.025, top=False)
    p.box("CT_Wood", a, b, -0.44, -0.01, 0.18, 0.9, f="xXyZz")
    for k in range(2):
        u0, u1 = a + 0.03 + k * (w / 2 - 0.015), a + (k + 1) * (w / 2 - 0.015)
        p.box("CT_WoodLight", u0, u1, -0.447, -0.44, 0.22, 0.86, f="y")
        p.box("CT_Brass", (u1 - 0.06) if k == 0 else (u0 + 0.03), (u1 - 0.03) if k == 0 else (u0 + 0.06), -0.46, -0.447, 0.5, 0.58, f="yZ")
    p.box("CT_Wood", a + 0.04, b - 0.04, -0.36, -0.01, 0.9, 1.95, f="xXZ")
    p.face("CT_PlasterRed", [(a + 0.06, -0.02, 0.9), (b - 0.06, -0.02, 0.9), (b - 0.06, -0.02, 1.93), (a + 0.06, -0.02, 1.93)])
    for zz in (1.25, 1.6):
        p.box("CT_Glass", a + 0.06, b - 0.06, -0.33, -0.02, zz, zz + 0.008, f="yZ")
    for zz in (0.9, 1.258, 1.608):
        u = a + 0.12
        while u < b - 0.12:
            r = rnd.choice((0.03, 0.035, 0.045))
            hh = rnd.uniform(0.1, 0.22)
            p.lathe("CT_Glass", u, -0.17, [(r, zz), (r * 0.6, zz + hh * 0.4), (r * 1.1, zz + hh)], 6, top=True)
            u += 2 * r + rnd.uniform(0.04, 0.09)
    p.face("CT_Glass", [(a + 0.04, -0.365, 0.92), (b - 0.04, -0.365, 0.92), (b - 0.04, -0.365, 1.93), (a + 0.04, -0.365, 1.93)])
    p.box("CT_WoodLight", -0.01, 0.01, -0.37, -0.36, 0.92, 1.93, f="y")
    kit.vase(B, *p.w(b - 0.35, -0.2)[:2], z + 1.95, 0.0, seed=seed + 3)
    return p.done(top=1.95, footprint=(a, b, -0.45, 0.0))


def _leap(B):
    d, m = B.detail, B.m
    zg, zf = 0.03, Z_SLAB1
    hole = (-1.8, 1.8, 21.0, 27.3)
    # ================================================================ structure: beams, column heads, skirting, band
    _beams(B, Z_SLAB0, hole)
    _beams(B, Z_ROOF0)
    _walls(B, zg, h_band=2.6, dado="CT_PlasterGreen", h_dado=1.4, walls=(2,))
    _walls(B, zf, dado="CT_PlasterBlue", h_dado=1.15)
    # mosaics on the stair's flanks (sea and sun), seen from the cloakroom and from the grocery
    kit.mosaic_panel(B, 1.8, 22.35, zg, 90.0, name="tile_6", w=2.0, h=2.0, zc=1.3)
    kit.mosaic_panel(B, 1.8, 24.37, zg, 90.0, name="tile_9", w=2.0, h=2.0, zc=1.3)
    kit.mosaic_panel(B, -1.8, 26.4, zg, 270.0, name="tile_5", w=1.6, h=1.6, zc=1.25)

    # ================================================================ ground floor
    # ---- floors: a terrazzo main aisle with a dark border, the star at the main door, the departments' own floors
    st.tiled_floor(B, -3.2, 3.2, 1.75, 20.75, zg + 0.002, cell="tile_7", tile=1.0, border="CT_ConcreteDark", bw=0.18)
    # round 10: the star's disc in grey terrazzo (was white glazed tile: glossy, it blew out under the gifts' lamp and
    # the morning sun through the glass front)
    st.medallion(d, 0.0, 5.2, zg + 0.005, r=1.55, disc_mat="CT_PlasterGrey")
    st.tiled_floor(B, -22.05, -15.1, 15.4, 23.4, zg + 0.002, cell="tile_2", tile=1.0, border="CT_ConcreteDark", bw=0.12)
    st.tiled_floor(B, 15.1, 22.05, 17.0, 29.55, zg + 0.002, cell="tile_1", tile=0.8, border="CT_PlasterBlue", bw=0.12,
                   skip=lambda x, y: (x - 18.8) ** 2 + (y - 24.0) ** 2 < 1.4 ** 2)
    sk.floor_rect(d, "CT_Wood", 15.1, 22.05, 11.2, 16.9, zg + 0.003, border="CT_WoodLight", bw=0.1)            # fabrics
    sk.floor_rect(d, "CT_TileWhite", 6.6, 10.6, 4.45, 7.95, zg + 0.003, border="CT_Brass", bw=0.05)          # perfume

    # ---- the first view from the main door: a festive pyramid of gifts wrapped round the column it looks at, a red star
    # on its crown under the clock, bunting across the main aisle between the columns, a warm light over it
    st.festive_pyramid(B, 0.0, 10.0, zg, rc=0.3, r=0.85, h=2.6, seed=7)
    B.lamp((0.0, 8.4, Z_SLAB0 - 0.45), lumens=1500, colour="#FFC27A", radius=6.0, fixture=False)
    sk.ceiling_dome(B, 0.0, 8.4, Z_SLAB0 - 0.4, r=0.16)
    for yb, sd in ((10.0, 1), (20.0, 2)):
        for xa, xb in ((-7.7, -0.35), (0.35, 7.7)):
            sk.bunting(B, (xa, yb, Z_SLAB0 - 0.45), (xb, yb, Z_SLAB0 - 0.45), sag=0.45, n=16, seed=sd + int(xa))

    # ---- grocery: the west wall full to the sills, two self-service gondolas making aisles, a big board over them
    st.wall_run(B, -22.1, 16.95, zg, 90.0, n=7, w=1.65, h=2.42, levels=6,
                kinds=["packs", "tins", "jars", "packs", "bottles", "packs", "tins"], back="CT_PlasterGreen",
                cornice="CT_PlasterGreen", signs=[(1, "sign_milk"), (5, "sign_bread")], seed=11)
    st.gondola(B, -18.9, 17.6, zg, 90.0, L=3.9, h=1.6, kinds=["packs", "tins", "jars"], cap="CT_PlasterGreen", seed=12)
    st.gondola(B, -16.0, 17.6, zg, 90.0, L=3.9, h=1.6, kinds=["bottles", "packs", "tins"], cap="CT_PlasterGreen", seed=13)
    st.dept_board(B, -17.45, 17.6, Z_SLAB0 - 0.4, zc=3.15, w=2.6, cell="sign_milk", mat="CT_PlasterGreen", yaw=90.0)
    sk.basket_stack(B, -17.45, 15.75, zg, 0.0, n=6)
    # restocking in the aisle: the porter's cart with two crates left at the gondola's end, a carton opened on the floor,
    # a shopper's basket put down half full
    sk.hand_cart(B, -20.35, 15.1, zg, 200.0, load="crates", seed=5)
    sk.open_box(B, -19.0, 20.0, zg, 80.0, goods=("CT_PlasterYellow", "CT_TileWhite", "CT_PlasterRed"), seed=7)
    sk.basket_stack(B, -17.3, 20.2, zg, 35.0, n=1, mat="CT_PlasterBlue")
    sk.open_box(B, -17.3, 20.2, zg + 0.06, 35.0, w=0.3, d=0.2, h=0.14, goods=("CT_PlasterGreen", "CT_Paper"), seed=8)
    # the sweets' back wall: shelving to 3.3 m with a library ladder on a brass rail
    st.wall_run(B, -12.0, 29.6, zg, 0.0, n=3, w=1.65, h=3.3, levels=8, kinds=["jars", "packs", "boxes"], back="CT_PlasterPink",
                cornice="CT_PlasterPink", seed=14, labels_from=2, labels_to=5)
    st.ladder(B, -11.2, 29.6, zg, 0.0, h=3.25, rail=4.9)

    # ---- household (east front): enamel, crockery and boxes to the sills, the crockery pyramid, a perfume island
    st.wall_run(B, 22.1, 5.25, zg, 270.0, n=3, w=1.65, h=2.42, levels=5, kinds=["enamel", "crockery", "boxes"],
                back="CT_PlasterYellow", cornice="CT_PlasterYellow", seed=15, labels_from=9)
    st.crockery_pyramid(B, 13.4, 6.6, zg, r=1.0, seed=16)
    cx_, cy_ = 8.6, 6.2
    st.glass_counter(B, cx_, cy_ - 1.05, zg, 0.0, w=2.4, bed="CT_PlasterRed", goods="perfume", seed=17)
    st.glass_counter(B, cx_ + 1.35, cy_, zg, 90.0, w=1.45, bed="CT_PlasterBlue", goods="haberdashery", seed=18)
    st.glass_counter(B, cx_ - 1.35, cy_, zg, 270.0, w=1.45, bed="CT_PlasterBlue", goods="haberdashery", seed=19)
    st.glass_counter(B, cx_, cy_ + 1.05, zg, 180.0, w=1.6, bed="CT_PlasterRed", goods="perfume", seed=20)
    kit.mirror(B, cx_ - 0.6, cy_ - 1.05 + 0.2, zg + 0.98, 0.0, zc=0.25, w=0.3, h=0.36)
    sk.sputnik(B, cx_, cy_, Z_SLAB0, drop=1.25, arms=14, r=0.7, light=False, seed=5)
    st.queue_posts(B, [(cx_ - 1.6, 4.55), (cx_ - 0.6, 4.25)], zg)

    # ---- fabrics (east middle): bolts to the sills on the wall, two racks of standing bolts
    st.wall_run(B, 22.1, 13.25, zg, 270.0, n=3, w=1.65, h=2.42, levels=6, kinds=["bolts", "linen", "bolts"], back="CT_PlasterBlue",
                cornice="CT_PlasterBlue", signs=[(1, "sign_fabric")], seed=21, labels_from=9)
    st.bolt_rack(B, 20.0, 12.6, zg, 270.0, w=2.0, n=10, seed=22)
    st.bolt_rack(B, 16.6, 14.0, zg, 0.0, w=1.8, n=9, seed=23)

    # ---- toys (east back): toy shelving to the sills, a rocking horse, a big bear, a plane over the rug, drawings
    st.wall_run(B, 22.1, 19.05, zg, 270.0, n=3, w=1.65, h=2.42, levels=6, kinds=["toys"], back="CT_PlasterYellow",
                cornice="CT_PlasterRed", signs=[(1, "sign_toys")], seed=24, labels_from=9)
    st.rocking_horse(B, 19.9, 21.9, zg, 235.0, mat="CT_PlasterRed")
    st.teddy(B, 21.5, 24.3, zg + 0.005, 250.0, s=1.35)
    st.teddy(B, 16.9, 22.6, zg, 200.0, s=0.8, mat="CT_PlasterPink")
    kit.model_plane(B, 18.8, 24.0, zg, 30.0, top_z=Z_SLAB0 - 0.4)
    kit.toy_bin(B, 17.4, 21.6, zg, 15.0, seed=3)
    for k, (xx, cellname) in enumerate(((15.9, "kids_0"), (17.3, "kids_2"), (18.7, "kids_3"))):
        kit.poster(B, xx, 29.6, zg, 0.0, name=cellname, w=0.9, zc=2.25)

    # ---- shoes: a gondola of shoe boxes closing the department toward the door, a try-on mirror on its end
    st.gondola(B, -10.4, 7.0, zg, 90.0, L=3.0, h=1.7, levels=5, kinds=["boxes"], cap="CT_PlasterRed", seed=35,
               end_cells=("price_0", "price_1"))
    # ---- notions between the haberdashery and the islands: a low gondola of threads, buttons and boxes
    st.gondola(B, 8.0, 16.7, zg, 0.0, L=3.2, h=1.35, levels=3, kinds=["boxes", "linen", "packs"], cap="CT_PlasterBlue", seed=36)

    # ---- the fabric cutting table in the middle of the east hall: bolts lying, a length unrolled, a metre rule, scissors
    t = kit.table(B, 12.2, 17.3, zg, 0.0, w=2.4, d=1.0, h=0.85, mat=kit.WOODL)
    pc = kit._P(B, 12.2, 17.3, t["top"], 0.0, "cutting_goods")
    pc.kind = "prop"
    rr = random.Random(37)
    for k, u in enumerate((-0.95, -0.62)):
        for j in range(3 - k):
            pc.box("CT_Paper", u - 0.13, u + 0.13, -0.42, 0.42, j * 0.055, j * 0.055 + 0.05, f="xXyYZ")
            pc.card(("fabric_%d" % rr.randrange(6)), (u - 0.13, -0.421, j * 0.055), (u + 0.13, -0.421, j * 0.055),
                    (u + 0.13, -0.421, j * 0.055 + 0.05), (u - 0.13, -0.421, j * 0.055 + 0.05))
    pc.card_top("fabric_1", -0.35, 1.05, -0.38, 0.38, 0.004, rect=(0.0, 0.0, 1.0, 0.55))
    pc.box("CT_WoodLight", -0.3, 0.98, 0.4, 0.44, 0.0, 0.012, f="xXyYZ")                   # the metre rule
    pc.box("CT_Steel", 0.55, 0.72, -0.2, -0.185, 0.006, 0.012, f="yZ")
    pc.box("CT_Steel", 0.56, 0.72, -0.17, -0.155, 0.006, 0.012, f="yZ")
    pc.box("CT_PlasterRed", 0.48, 0.56, -0.21, -0.15, 0.006, 0.014, f="xXyYZ")
    pc.done()
    kit.stool(B, 12.2, 18.3, zg, 180.0, h=0.55)
    sk.mug(B, 13.25, 17.6, t["top"], 30.0, mat="CT_PlasterBlue")
    # ---- the bread rack at the grocery's gondolas, an advertising column on the east side of the main aisle
    kit.bread_rack(B, -13.6, 18.2, zg, 90.0)
    sk.ad_column(B, 4.4, 11.7, zg, rc=0.0, r=0.42, h=2.4, cells=("cinema_2", "poster_cons_4", "cinema_3", "travel_4"))

    # ---- vitrines in the back wall either side of the stair (lit, facing into the hall)
    st.vitrine(B, -3.3, 29.6, zg, 0.0, w=1.4, h=1.45, backdrop="fabric_3", frame="CT_PlasterRed", goods="crockery", seed=25)
    st.vitrine(B, 3.3, 29.6, zg, 0.0, w=1.4, h=1.45, backdrop="tile_0", frame="CT_PlasterBlue", goods="toys", seed=26)

    # ================================================================ first floor
    st.tiled_floor(B, -3.2, 3.2, 1.75, 20.9, zf + 0.002, cell="tile_7", tile=1.0, border="CT_ConcreteDark", bw=0.18)
    # ---- fashion (front middle, the hall's empty floor): dark parquet, a stepped podium with five dressed dummies
    # turned to the stair, a red fashion wall behind them, round and straight rails, drapes of this season's prints
    sk.floor_rect(d, "CT_Wood", -13.6, -3.6, 1.8, 10.6, zf + 0.003, border="CT_WoodLight", bw=0.12)
    px, py = -8.2, 6.4
    st.podium_round(B, px, py, zf, r=1.6, steps=2, mat="CT_PlasterGrey", top_mat="CT_PlasterRed")
    outfits = (("coat", "CT_PlasterYellow", "CT_Leather", None, -0.6), ("dress", "CT_PlasterBlue", None, None, 0.3),
               ("suit", "CT_PlasterGrey", "CT_ConcreteDark", "CT_Wood", 0.0), ("dress", "CT_PlasterRed", None, None, -0.4),
               ("coat", "CT_PlasterGreen", "CT_PlasterGrey", "CT_PlasterRed", 0.5))
    for k, (outfit, mat, mat2, hat, pose) in enumerate(outfits):
        a = math.radians(200 + k * 36)
        rr = 0.85 if k % 2 == 0 else 0.5
        sk.mannequin(B, px + rr * math.cos(a), py + rr * math.sin(a), zf + 0.3, 146.0 + (k - 2) * 14.0, outfit=outfit, mat=mat,
                     mat2=mat2 or "CT_PlasterGrey", hat=hat, pose=pose)
    box(d, "CT_PlasterRed", px - 1.9, px + 1.9, 3.95, 4.08, zf, zf + 2.9)
    box(d, "CT_Brass", px - 1.95, px + 1.95, 3.93, 4.1, zf + 2.9, zf + 2.95)
    p = kit._P(B, px, 4.09, zf, 180.0, "fashion_wall")
    p.kind = "wall"
    p.card_front("fabric_5", -1.7, 1.7, 0.25, 2.75, -0.002, rect=(0.0, 0.0, 1.0, 0.75))
    p.card_back("fabric_1", -1.7, 1.7, 0.25, 2.75, 0.144, rect=(0.0, 0.0, 1.0, 0.75))     # the side the windows see
    p.done()
    m_core = kit._P(B, px, 4.015, zf, 0.0, "fashion_wall_core")
    m_core.core(-1.85, 1.85, -0.04, 0.04, 0.2, 1.8)
    m_core.done(solid=True)
    for (gx, gy, rnd_, w_) in ((-11.8, 8.9, True, 1.1), (-4.6, 7.3, True, 1.1)):
        st.garment_rail(B, gx, gy, zf, 0.0, w=w_, n=12, round_=rnd_, seed=int(gx * 3))
    for k, gx in enumerate((-12.3, -4.2)):
        st.garment_rail(B, gx, 4.6, zf, 90.0, w=1.6, n=13, seed=40 + k)
    _drapes(B, px, 8.9, Z_ROOF0, zf + 2.55, ["fabric_0", "fabric_3", "fabric_1", "fabric_4"], w=0.85, gap=1.25)
    st.queue_posts(B, [(px - 1.0, 8.6), (px + 1.0, 8.6)], zf)          # the podium is to look at, not to climb
    # ---- novelties by the stair's way to the front: a low platform with a washing machine, a fridge, a television on a
    # stand, a bicycle, a radio, under a hung board
    nx_, ny_ = -1.95, 6.3
    sk.floor_rect(d, "CT_PlasterGrey", nx_ - 1.6, nx_ + 1.6, ny_ - 1.15, ny_ + 1.15, zf + 0.004, border="CT_Brass", bw=0.04)
    box(d, "CT_Wood", nx_ - 1.5, nx_ + 1.5, ny_ - 1.05, ny_ + 1.05, zf, zf + 0.14, faces="xXyYZ")
    pcore = kit._P(B, nx_, ny_, zf, 0.0, "novelty_core")
    pcore.core(-1.45, 1.45, -1.0, 1.0, 0.02, 0.12)
    pcore.done(solid=True)
    zt_ = zf + 0.14
    kit.washing_machine(B, nx_ - 1.0, ny_ - 0.5, zt_, 15.0, kind="front")
    kit.kitchen_unit(B, nx_ - 0.9, ny_ + 0.62, zt_, 25.0, modules="fridge")
    kit.tv_set(B, nx_ + 0.15, ny_ - 0.3, zt_, 0.0, screen="screen_tv_test")
    kit.bicycle(B, nx_ + 1.05, ny_ + 0.05, zt_, 0.0, kind="stand", mat="CT_PlasterBlue")
    sk.price_tag(B, nx_ - 0.4, ny_ - 0.95, zt_, 0.0, cell="label_33", h=0.2, w=0.14)

    # ---- the café: an enamel shade over each table (decor; the café is lit by the hall's lights)
    for k, (tx, ty) in enumerate(((16.5, 3.4), (16.5, 6.4), (13.3, 4.9), (13.3, 8.2), (19.0, 8.6))):
        sk.pendant_saucer(B, tx, ty, Z_ROOF0, drop=2.45, style="cone" if k % 2 else "dome",       # (r4: low over the cloths)
                          mat=("CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterBlue")[k % 3])

    # ---- rugs (east front): a pile of folded rugs on the floor, the top one showing, rolled ones in a crate by it
    pr = kit._P(B, 6.6, 6.8, zf, 84.0, "rug_pile")
    rr = random.Random(41)
    for j in range(7):
        ox, oy = rr.uniform(-0.04, 0.04), rr.uniform(-0.04, 0.04)
        pr.box(("CT_PlasterRed", "CT_PlasterGreen", "CT_PlasterBlue", "CT_Leather", "CT_PlasterYellow")[j % 5],
               -0.7 + ox, 0.7 + ox, -1.0 + oy, 1.0 + oy, j * 0.055, j * 0.055 + 0.05, f="xXyYZ" if j == 6 else "xXyY")
    pr.card_top("rug_4", -0.7 + ox, 0.7 + ox, -1.0 + oy, 1.0 + oy, 6 * 0.055 + 0.0505)
    pr.done()
    st.rugs_rolled(B, 9.5, 6.3, zf, 35.0, n=4, seed=42)
    # ---- a second clothes floor between the rails and the fitting room: two round rails
    for k, (gx, gy) in enumerate(((-13.3, 19.5), (-10.9, 19.7))):
        st.garment_rail(B, gx, gy, zf, 0.0, w=1.1, n=12, round_=True, seed=50 + k)
    # ---- musical instruments by the photo booth: an upright piano for sale, its price on it
    kit.piano(B, 4.3, 27.2, zf, 0.0)
    sk.price_tag(B, 4.6, 26.95, zf + 1.25, 0.0, cell="label_44", h=0.16, w=0.12)

    # ---- clothes: the pier between two west windows full of folded knitwear
    st.wall_run(B, -22.1, 14.6, zf, 90.0, n=1, w=2.2, h=2.6, levels=6, kinds=["linen"], back="CT_PlasterPink",
                cornice="CT_PlasterPink", seed=27, labels_from=9)
    # ---- books: archive boxes in cupboards over the topic bookcases, a stationery gondola by the till
    st.wall_run(B, -11.9, 29.6, zf + 2.14, 0.0, n=3, w=1.7, h=0.95, levels=2, kinds=["boxes", "linen", "boxes"], back="CT_Wood",
                cornice="CT_PlasterBlue", seed=28, labels_from=9, solid=False)
    st.gondola(B, -6.8, 27.6, zf, 0.0, L=2.8, h=1.45, levels=4, kinds=["packs", "boxes", "linen"], cap="CT_PlasterBlue", seed=29)
    st.vitrine(B, -3.3, 29.6, zf, 0.0, w=1.4, h=1.4, backdrop="fabric_2", frame="CT_PlasterGreen", goods="linen", seed=30)
    st.vitrine(B, 3.9, 29.6, zf, 0.0, w=1.3, h=1.4, backdrop="tile_8", frame="CT_PlasterYellow", goods="bottles", seed=31)

    # ---- the furniture showroom as a room: parquet, a partition with wallpaper and a carpet on it, wallpaper on the back
    # wall, a glass cabinet, a pendant over the coffee table (a real lamp), a rug rack and rolled rugs at its door
    sk.floor_rect(d, "CT_WoodLight", 14.15, 22.05, 24.6, 29.55, zf + 0.002, border="CT_Wood", bw=0.1)
    px0 = 14.0
    box(d, "CT_PlasterYellow", px0 - 0.07, px0 + 0.07, 24.6, 29.6, zf, zf + 2.75, faces="xXyZ")
    box(d, "CT_Wood", px0 - 0.09, px0 + 0.09, 24.58, 29.6, zf + 2.75, zf + 2.82, faces="xXyZz")
    pc = kit._P(B, px0, 27.1, zf, 90.0, "partition_core")
    pc.core(-2.45, 2.45, -0.05, 0.05, 0.1, 2.0)
    pc.done(solid=True)
    _wallpaper(B, 24.65, 29.55, px0 + 0.075, zf + 0.9, zf + 2.7, "fabric_3", tile=0.62, yaw=90.0)
    box(d, "CT_Wood", px0 + 0.07, px0 + 0.1, 24.65, 29.55, zf + 0.84, zf + 0.92, faces="XzZ")
    box(d, "CT_Wood", px0 + 0.07, px0 + 0.09, 24.65, 29.55, zf, zf + 0.84, faces="X")
    kit.poster(B, px0 + 0.1, 27.1, zf, 90.0, name="rug_0", w=1.25, zc=1.85)                 # the carpet on the wall
    kit.picture(B, px0 - 0.07, 27.0, zf, 270.0, name="painting_still_life", w=0.9, zc=1.6)
    _wallpaper(B, 14.2, 22.0, D - T - 0.006, zf + 0.9, zf + 2.7, "fabric_3", tile=0.62,
               skip=lambda x, z: 18.0 < x < 20.6 and z > zf + 1.25)
    box(d, "CT_Wood", 14.15, 22.05, D - T - 0.04, D - T, zf + 0.84, zf + 0.92, faces="yZz")
    box(d, "CT_Wood", 14.15, 22.05, D - T - 0.02, D - T, zf, zf + 0.84, faces="y")
    _glass_cabinet(B, 15.2, D - T, zf, 0.0, w=1.6, seed=33)
    kit.newspaper(B, 18.6, 25.25, zf + 0.42, 25.0, seed=12)          # left on the coffee table by someone trying the sofa
    sk.pendant_saucer(B, 18.1, 26.2, Z_ROOF0, drop=1.75, style="cone", mat="CT_PlasterRed", light=True, lumens=850,
                      colour="#FFB872", radius=5.5)
    st.rug_rack(B, 18.2, 22.35, zf, 90.0, cells=("rug_2", "rug_3", "rug_5", "rug_7"), w=1.3, h=1.95, gap=0.36)
    st.rugs_rolled(B, 21.25, 22.2, zf, 90.0, n=5, seed=34)
    st.dept_board(B, 17.0, 23.9, Z_ROOF0, zc=Z_ROOF0 - 1.25, w=2.4, cell="sign_souvenirs", mat="CT_PlasterYellow")


def _floors_fix(B):
    """Review fix 2026-12-22: the ground floor beyond the entrance star was still one flat brown sheet. Now every
    department stands on its own floor: a terrazzo lobby band along the glass front and a terrazzo cross aisle between
    the counters (the main aisle's tile and dark border), chequered panel parquet («щитовой паркет») under the shoes and
    the household goods, long boards in the back halls round the stair. All flat floor cards a few millimetres high
    (people walk over them); nothing stands up, no thing or spot touched."""
    d = B.detail
    z = 0.03 + 0.0025
    aisle = (-3.2, 3.2, 1.75, 20.75)
    # terrazzo: the lobby band inside the glass front, the cross aisle between the front and back counters
    for r in ((-16.5, -3.2, 1.8, 3.7), (3.2, 15.8, 1.8, 3.7), (-15.0, -3.2, 15.35, 18.6), (3.2, 15.0, 15.35, 18.6)):
        st.terrazzo_band(B, r, z, holes=(aisle,), tile=1.1)
    # panel parquet: the shoes and the west front (dark squares on light), the household and perfume side (light on dark)
    st.panel_parquet(d, (-22.0, -3.2, 3.7, 15.35), z, sq=1.2,
                     holes=((-22.1, -16.55, 2.85, 10.15), (-15.05, -8.95, 10.7, 15.15), (-8.4, -6.8, 12.45, 13.45)))
    st.panel_parquet(d, (3.2, 15.05, 3.7, 15.35), z, sq=1.2, a="CT_WoodLight", b="CT_Wood", border="CT_Wood",
                     holes=((6.55, 10.65, 4.4, 8.0), (8.95, 15.1, 10.7, 15.15)))
    # long boards in the back halls round the stair (sweets and grocery's back, notions and toys' approach)
    st.plank_floor(d, (-22.0, -1.9, 18.6, 29.45), z, pitch=0.55, along="y",
                   holes=(aisle, (-22.1, -15.0, 15.3, 23.45), (-15.05, -8.95, 20.7, 25.15)))
    st.plank_floor(d, (1.9, 15.0, 18.6, 29.45), z, pitch=0.55, along="y",
                   holes=(aisle, (8.95, 15.05, 20.7, 25.15)))


# ------------------------------------------------------------------------------------------------ round 4: first floor
# Round 4 (2026-12-22): the first floor brought up to the ground floor. Every department on its own floor (a terrazzo
# cross aisle with striped runners, panel parquet under the rugs and the clothes, a garden-centre tile under the bird
# department, boards in the back halls, a gym floor with a red line under the sports), the sports corner as a real
# department (skis in a wall rack, sledges, balls in string nets and in a wire bin, a pegboard of rackets on a
# partition, a touring bicycle on a podium, a tent pitched with a sleeping bag in it, a white-tiled band round its
# walls, bunting, its own green enamel lamp), the café as a cosy corner (black-and-white tiles, gingham cloths, the
# enamel shades down low over the tables, a big warm saucer lamp, a cake counter with tortes and a torte under a dome,
# half-curtains on brass rods, wood panelling with star-paper above it, a hat stand). Nothing that carries a thing or
# a spot moved; every new standing piece keeps 0.22 m off the stored townsfolk ways.
def _r4(B):
    d = B.detail
    zf = Z_SLAB1
    z = zf + 0.0025
    xi = HW - T
    aisle = (-3.2, 3.2, 1.75, 20.9)
    # ================================================================ floors (flat cards, people walk over them)
    for r in ((-15.05, -3.2, 15.35, 18.6), (3.2, 15.05, 15.35, 18.6)):
        st.terrazzo_band(B, r, z, holes=(aisle,), tile=1.1)
    st.runner(B, -14.55, -3.65, 16.45, 17.45, z + 0.004, cell="rug_3", along="x")
    st.runner(B, 3.65, 14.55, 16.45, 17.45, z + 0.004, cell="rug_3", along="x")
    st.runner(B, -0.55, 0.55, 10.95, 20.75, z + 0.004, cell="rug_2", along="y")       # from the stair to the clock
    st.terrazzo_band(B, (-16.55, -13.65, 1.8, 11.0), z, tile=1.1)                       # between records and fashion
    st.terrazzo_band(B, (-22.05, 11.9, 0.45, 1.78), z, holes=(aisle,), tile=1.1)          # the window band
    st.panel_parquet(d, (-15.05, -3.2, 10.6, 15.35), z, sq=1.2, holes=((-15.1, -8.95, 10.7, 15.15),))
    st.panel_parquet(d, (3.2, 15.05, 10.6, 15.35), z, sq=1.2, a="CT_WoodLight", b="CT_Wood", border="CT_Wood",
                     holes=((8.95, 15.1, 10.7, 15.15),))
    st.panel_parquet(d, (3.2, 11.85, 1.8, 10.6), z, sq=1.2, a="CT_WoodLight", b="CT_Wood", border="CT_Wood")    # rugs
    st.panel_parquet(d, (-22.05, -15.1, 11.05, 20.75), z, sq=1.2)                         # clothes
    st.plank_floor(d, (-22.05, -15.1, 20.8, 29.55), z, pitch=0.5, along="x", mat="CT_WoodLight", seam="CT_Wood",
                   border="CT_PlasterRed", bw=0.08)                                         # the sports' gym floor
    st.plank_floor(d, (-15.05, -1.9, 18.6, 29.55), z, pitch=0.55, along="y",
                   holes=(aisle, (-15.1, -8.95, 20.7, 25.15)))
    st.plank_floor(d, (1.9, 22.05, 18.6, 29.55), z, pitch=0.55, along="y",
                   holes=(aisle, (8.95, 15.05, 20.7, 25.15), (14.1, 22.1, 24.55, 29.6), (15.05, 22.1, 10.0, 20.6)))
    st.tiled_floor(B, 15.1, 22.05, 10.05, 20.55, z, cell="tile_4", tile=1.2, border="CT_PlasterGreen", bw=0.1)   # garden
    st.tiled_floor(B, 11.95, 22.05, 1.95, 10.0, z, cell="tile_2", tile=1.0, border="CT_Wood", bw=0.1)            # café

    # ================================================================ sports (west back)
    # walls: a white-tiled band over the blue dado with a red line on top (a gym's walls), round the corner
    yb = D - T
    west_gaps = [((a_ - 20.75) / (yb - 20.75), (b_ - 20.75) / (yb - 20.75)) for a_, b_ in ((21.2, 23.4), (25.8, 28.0))]
    st.wall_band(B, (-xi, 20.75), (-xi, yb), zf + 1.18, zf + 1.8, "CT_TileWhite", off=0.006, gaps=west_gaps)
    st.wall_band(B, (-xi, 20.75), (-xi, yb), zf + 1.8, zf + 1.86, "CT_PlasterRed", off=0.008, gaps=west_gaps)
    back_gaps = [((-17.9 + xi) / (xi - 14.45), (-15.5 + xi) / (xi - 14.45))]
    st.wall_band(B, (-xi, yb), (-14.45, yb), zf + 1.18, zf + 1.8, "CT_TileWhite", off=0.006, gaps=back_gaps)
    st.wall_band(B, (-xi, yb), (-14.45, yb), zf + 1.8, zf + 1.86, "CT_PlasterRed", off=0.008, gaps=back_gaps)
    # skis in their wall rack, sledges under the back window
    st.ski_rack(B, -19.7, yb, zf, 0.0, n=6, seed=4)
    st.sledge(B, -16.95, 29.05, zf, 92.0, mat="CT_PlasterRed", back=False, rope=True)
    st.sledge(B, -16.9, 29.07, zf + 0.225, 86.0, mat="CT_PlasterBlue", back=True, rope=False)
    # a partition closing the department toward the books: rackets on its sports side, balls in nets on the other
    px0 = -15.0
    box(d, "CT_PlasterBlue", px0 - 0.06, px0 + 0.06, 25.6, 28.6, zf, zf + 2.3, faces="xXyY")
    box(d, "CT_Wood", px0 - 0.08, px0 + 0.08, 25.58, 28.62, zf + 2.3, zf + 2.36, faces="xXyYZ")
    box(d, "CT_ConcreteDark", px0 - 0.07, px0 + 0.07, 25.59, 28.61, zf, zf + 0.1, faces="xXyY")
    pc = kit._P(B, px0, 27.1, zf, 90.0, "sports_partition")
    pc.core(-1.45, 1.45, -0.05, 0.05, 0.1, 2.0)
    pc.done(solid=True)
    st.racket_board(B, px0 - 0.06, 27.1, zf, 270.0, w=1.7, h=1.15, zb=0.95, n=5, seed=6)
    st.ball_nets(B, px0 + 0.06, 27.1, zf, 90.0, n=4, zt=2.05, seed=2)
    st.ball_bin(B, -16.3, 26.55, zf, 0.0, n=6, seed=3)
    # a touring bicycle on a low podium, the tent pitched beside it with a sleeping bag inside, a rucksack at its door
    st.podium_round(B, -16.45, 24.4, zf, r=0.8, steps=1, mat="CT_PlasterGrey", top_mat="CT_PlasterRed")
    kit.bicycle(B, -16.45, 24.4, zf + 0.15, 300.0, kind="stand", mat="CT_SteelRed")
    sk.price_tag(B, -16.0, 23.75, zf + 0.15, 330.0, cell="label_44", h=0.18, w=0.13)
    st.tent(B, -19.3, 24.0, zf, 90.0, w=1.5, L=2.1, h=1.15, mat="CT_PlasterGreen", inner="CT_PlasterYellow")
    st.rucksack(B, -17.95, 24.5, zf, 115.0, mat="CT_Leather")
    # a table-tennis table set up in the front of the department, the bats and a ball left on it
    st.pingpong_table(B, -17.6, 21.95, zf, 0.0)
    sk.price_tag(B, -18.05, 23.55, zf, 90.0, cell="label_33", h=0.2, w=0.14)
    # round 9: the three show pieces answer (tools/city/content/x_p_store.json): a rally at the table, the bell and the
    # grips of the bicycle, a lie-down in the tent on its sleeping bag; shoppers stop at them (visit spots)
    _thing(B, "f1_pingpong", "play", (-17.6, 21.95, zf + 0.82), 0.0, what="table_tennis")
    B.spot("f1_pingpong_a", "stand", (-19.35, 21.95, zf), 90.0)
    B.spot("f1_pingpong_b", "stand", (-15.85, 21.95, zf), 270.0)
    _thing(B, "f1_show_bike", "machine", (-16.45, 24.4, zf + 1.0), 300.0, what="bicycle")
    B.spot("f1_bike_look", "stand", (-15.6, 23.45, zf), 225.0)
    _thing(B, "f1_tent", "bed", (-19.235, 24.285, zf + 0.1), 90.0, height=0.1)
    B.spot("f1_tent_look", "stand", (-17.45, 23.75, zf), 270.0)
    # its own light: a green enamel shade over the tent and the bicycle (real), a second one dark over the skis
    sk.pendant_saucer(B, -18.0, 25.4, Z_ROOF0, drop=1.75, style="dome", mat="CT_PlasterGreen", light=True, lumens=900,
                      colour="#FFE4BE", radius=6.0)
    sk.pendant_saucer(B, -19.7, 28.3, Z_ROOF0, drop=1.75, style="dome", mat="CT_PlasterGreen")
    sk.bunting(B, (-21.9, 21.2, Z_ROOF0 - 0.5), (-15.2, 29.4, Z_ROOF0 - 0.5), sag=0.6, n=18, seed=9)

    # ================================================================ the café (east front)
    # gingham cloths on the tables (the draughts table a green check), the cloth under the cups and the board
    for k, (tx, ty) in enumerate(((16.5, 3.4), (16.5, 6.4), (13.3, 4.9), (13.3, 8.2), (19.0, 8.6), (19.0, 3.0))):
        st.table_cloth(B, tx, ty, zf + 0.74, 45.0 + 10.0 * k, r=0.4, drop=0.17, s=0.52,
                       cell="fabric_2" if k == 3 else "fabric_4")
    kit.plant(B, 21.45, 1.05, zf, 0.0, kind="ficus", pot="CT_PlasterRed", h=1.7)      # in the café's window corner
    sk.pendant_saucer(B, 19.0, 3.0, Z_ROOF0, drop=2.45, style="cone", mat="CT_PlasterGreen")
    # the café's own warm pool: a big saucer pendant between the tables (its lamp: the build's lamp grid)
    sk.pendant_saucer(B, 15.2, 5.7, Z_ROOF0, drop=Z_ROOF0 - (zf + 2.6), style="saucer", mat="CT_PlasterYellow")
    # the cake counter extends the counter's line toward the window, a lamp over it
    st.cake_counter(B, 21.2, 7.95, zf, 270.0, w=1.5, d=0.6, h=0.95, seed=5)
    # round 10: the torte of the day by the slice (tools/city/content/x_p_store.json ps_cakes: the seller cuts it, a
    # stamp a torte); the look point is over the front row of tortes, the dome at its south end (21.12, 7.37), the one
    # being cut at the north (21.12, 8.53); shoppers stop before it, the seller cuts behind it ("cafe" chore)
    _thing(B, "f1_cakes", "machine", (20.95, 7.95, zf + 1.05), 270.0, what="cakes")
    B.spot("f1_cakes_look", "stand", (20.3, 7.95, zf), 90.0)
    B.spot("f1_cakes_work", "work", (21.95, 7.95, zf), 270.0)
    sk.pendant_saucer(B, 20.55, 7.4, Z_ROOF0, drop=Z_ROOF0 - (zf + 2.35), style="dome", mat="CT_PlasterRed", light=True,
                      lumens=650, colour="#FFC27A", radius=4.0)
    # walls: wood panelling to the rail, star paper over it, a picture rail (front piers and the east wall)
    for (p0, p1) in (((13.95, T), (11.95, T)), ((19.95, T), (16.05, T))):
        st.wall_band(B, p0, p1, zf + 0.12, zf + 1.15, "CT_Wood", off=0.008)
        st.wall_band(B, p0, p1, zf + 1.12, zf + 1.18, "CT_Wood", off=0.03)
        st.wall_cards(B, p0, p1, zf + 1.18, zf + 3.3, "tile_5", tile=0.55)
        st.wall_band(B, p0, p1, zf + 3.3, zf + 3.36, "CT_Wood", off=0.02)
    st.wall_band(B, (xi, 0.4), (xi, 10.0), zf + 0.12, zf + 1.15, "CT_Wood", off=0.008)
    for (y0, y1) in ((0.4, 2.0), (4.2, 6.6), (8.8, 10.0)):
        st.wall_cards(B, (xi, y0), (xi, y1), zf + 1.18, zf + 3.3, "tile_5", tile=0.55)
        st.wall_band(B, (xi, y0), (xi, y1), zf + 3.3, zf + 3.36, "CT_Wood", off=0.02)
    # half-curtains on brass rods across the lower panes (front windows sill 0.7 m, east windows 1.3 m)
    for xc in (15.0, 21.0):
        st.cafe_curtain(B, xc, T, zf, 180.0, w=2.1, z0=0.72, z1=1.55, cell="fabric_4", folds=6)
    for yc in (3.1, 7.7):
        st.cafe_curtain(B, xi, yc, zf, 270.0, w=2.2, z0=1.32, z1=2.05, cell="fabric_4", folds=6)
