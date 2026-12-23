"""Cube houses: a row of tilted cube houses standing on hexagonal concrete pillar cores, with a covered pedestrian
street underneath and a bridge-like deck between the pillars. An original design in the spirit of the 1980s Dutch
tilted cube houses (Rotterdam / Helmond) - ours is different: every cube is a square prism tipped 45 deg on one
EDGE (its section is a diamond, the long axis runs into the plot), the row bends in a gentle arc, the cubes
alternate in colour and sit at slightly different heights, undersides in timber.

Parameters (module level, set before build()): COUNT cubes (default 7; 5 fits a 40 m plot, 7 a 60 m plot),
PITCH between pillars, ARC the sag of the row ends towards the hill.
Per cube (edge 5.4 m, section diagonal 7.64 m, 5.4 m long): one flat on 3 levels inside (not modelled), one door at
the foot of its hexagonal pillar (a deep niche, entrance "c<n>", kind flat_door). Faces: the street-facing diamond has
a square window and three triangular windows (top and the two side corners), the back diamond a square one, the two
upper slopes a square roof window each. Underneath: a concrete deck at z 3.0 (rise-free, 6.6 m wide) between the
pillars, railings, and a stair at each end going down to the street (rise 0.158, going 0.30). Headroom under a cube
edge >= 2.4 m. Max height ~13.6 m.
Enterable: nothing inside; the deck is a public walk. Spots: benches on the deck.
Ideas for later: lit lanterns under the cubes, kiosks in the pillars' niches, planters on the deck.
Material requests: none.
"""
import math
import random

from citykit import box, prism, offset_polyline, extrude_profile, Frame, Mesh, DOOR_W, DOOR_H
import geom
import furn_int3 as fu
import interior_kit as kit
import dress_kit as dk
import _homekit as hk
import _homes3kit as h3
import _r7cubekit as ck
from _surrounds import add_surrounds

INFO = {
    "name_ru": "Кубические дома", "name_en": "Cube Houses",
    "style": "experimental / postmodern", "use": "residential",
    "inspired_by": "Tilted cube houses of the Netherlands (1980s): cubes on hexagonal pillar cores over a pedestrian "
                   "street; ours are edge-down prisms in an arc with colour and height variation",
}

COUNT = 7
VARIANTS = {"P-T1H1": {"COUNT": 5, "WHO": "a", "DEEP2": 4, "STORY": "berzins"},   # the plan's two plots: 40 m and 60 m
            "P-T2H1": {"COUNT": 7, "WHO": "b", "DEEP": True, "DEEP2": None, "STORY": "dubovik"}}   # fronts; one cube (c2) is open in each: "a" two flatmates,
#                                                                 "b" the Dubovik family; on P-T1H1 the last cube (c5) too
DEEP2 = None                 # index of a second open cube built as a deep home (its things renamed by _i)
STORY = "dubovik"            # the deep home's household: "dubovik" (P-T2H1, c2) or "berzins" (P-T1H1, c5)
WHO = "a"
DEEP = False                 # the open cube as a home of three levels (a steep stair, the bedrooms, the nook under the ridge)
HOUSE = 1                    # index of the open cube (entrance c2, flat 0-02)
PITCH = 8.0
ARC = 1.6
E = 5.4                      # cube edge
H = E / math.sqrt(2)         # half diagonal
VC = 9.0                     # distance of the row axis from the street front line
DECK_Z = 3.0
DECK_HALF = 3.3              # half width of the deck
END_EXT = 3.95               # deck beyond the first / last pillar
COLOURS = ["CT_PlasterYellow", "CT_PlasterBlue", "CT_PlasterRed", "CT_PlasterPink", "CT_Plaster", "CT_PlasterBlue",
           "CT_PlasterYellow", "CT_PlasterRed"]
S2 = math.sqrt(0.5)


# ------------------------------------------------------------------------------------------------ helpers
def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _add(a, b, k=1.0):
    return (a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k)


def face_to(m, mat, pts, n=None, toward=None):
    """Add a face whose normal points along n (or towards the point `toward`)."""
    nn = _cross(_sub(pts[1], pts[0]), _sub(pts[2], pts[0]))
    if n is not None:
        flip = _dot(nn, n) < 0
    else:
        c = tuple(sum(p[i] for p in pts) / len(pts) for i in range(3))
        flip = _dot(nn, _sub(toward, c)) < 0
    m.face(mat, pts[::-1] if flip else pts)


def plane_wall(m, mat, O, e1, e2, n, w, h, holes, depth, reveal_mat=None):
    """A wall in the plane O + a*e1 + b*e2 (e1 x e2 = n outward), a 0..w, b 0..h, rectangular holes
    [(a0, a1, b0, b1)] lined by reveals `depth` deep (into -n)."""
    P = lambda a, b: (O[0] + e1[0] * a + e2[0] * b, O[1] + e1[1] * a + e2[1] * b, O[2] + e1[2] * a + e2[2] * b)
    us = sorted(set([0.0, w] + [x for hh in holes for x in hh[:2]]))
    zs = sorted(set([0.0, h] + [x for hh in holes for x in hh[2:]]))
    for i in range(len(us) - 1):
        for j in range(len(zs) - 1):
            cu, cz = (us[i] + us[i + 1]) / 2, (zs[j] + zs[j + 1]) / 2
            if any(hh[0] < cu < hh[1] and hh[2] < cz < hh[3] for hh in holes):
                continue
            face_to(m, mat, [P(us[i], zs[j]), P(us[i + 1], zs[j]), P(us[i + 1], zs[j + 1]), P(us[i], zs[j + 1])], n=n)
    for (a0, a1, b0, b1) in holes:
        ctr = _add(P((a0 + a1) / 2, (b0 + b1) / 2), n, -depth / 2)
        rm = reveal_mat or mat
        for (pa, pb) in (((a0, b0), (a1, b0)), ((a1, b0), (a1, b1)), ((a1, b1), (a0, b1)), ((a0, b1), (a0, b0))):
            A, Bp = P(*pa), P(*pb)
            face_to(m, rm, [A, Bp, _add(Bp, n, -depth), _add(A, n, -depth)], toward=ctr)


def poly_reveal(m, mat, pts, n, depth):
    """Reveal faces round a polygon (pts on the wall plane) into -n, facing the hole."""
    c = tuple(sum(p[i] for p in pts) / len(pts) for i in range(3))
    ctr = _add(c, n, -depth / 2)
    for k in range(len(pts)):
        A, Bp = pts[k], pts[(k + 1) % len(pts)]
        face_to(m, mat, [A, Bp, _add(Bp, n, -depth), _add(A, n, -depth)], toward=ctr)


def shrink(pts, f):
    c = tuple(sum(p[i] for p in pts) / len(pts) for i in range(3))
    return [tuple(c[i] + (p[i] - c[i]) * f for i in range(3)) for p in pts]


# ------------------------------------------------------------------------------------------------ one cube
def _cube(B, fr, idx, zb, colour, fid, deep=False):
    """The edge-down cube at the local frame fr (origin at the pillar axis, u along the row, v inland). deep: the lived-in
    cube of three levels (P-T2H1): its two slopes have a skylight over the bedroom's open front and a glass strip under
    the ridge over the nook (DEEP_SKY) instead of the one square roof window."""
    lm = Mesh()
    v0, v1 = -E / 2, E / 2
    zc = zb + H
    Bt, Rt, Tt, Lt = (0.0, zb), (H, zb + H), (0.0, zb + 2 * H), (-H, zb + H)

    def side(base, e2u, e2z, nu, nz, mat, holes=(), cards=False, vholes=None):
        e2 = (e2u, 0.0, e2z)
        n = (nu, 0.0, nz)
        e1 = _cross(e2, n)
        vv = v0 if e1[1] > 0 else v1
        O = (base[0], vv, base[1])
        if vholes is not None:               # holes given by their v range: a runs along e1 (+v or -v) from vv
            holes = [tuple(sorted(((va - vv) / e1[1], (vb - vv) / e1[1]))) + (b0, b1) for (va, vb, b0, b1) in vholes]
        plane_wall(lm, mat, O, e1, e2, n, E, E, list(holes), 0.32, "CT_Concrete")
        return O, e1, e2, n, list(holes)

    side(Bt, S2, S2, S2, -S2, "CT_Wood")                    # lower right
    side(Bt, -S2, S2, -S2, -S2, "CT_Wood")                  # lower left
    win_holes = [(1.7, 3.7, 1.7, 3.7)]
    slopes = []
    vh = DEEP_SKY if deep else None
    slopes.append(side(Rt, -S2, S2, S2, S2, "CT_ConcreteWhite", win_holes, vholes=vh))      # upper right
    slopes.append(side(Lt, S2, S2, -S2, S2, "CT_ConcreteWhite", win_holes, vholes=vh))      # upper left

    # the two diamond ends: a square opening (front: also three triangular ones)
    s = 1.2
    h = H
    tris = {
        "R": [(s, -s), (h, 0), (s, s)], "TR": [(s, s), (h, 0), (0, h)], "T": [(s, s), (0, h), (-s, s)],
        "TL": [(-s, s), (0, h), (-h, 0)], "L": [(-s, s), (-h, 0), (-s, -s)], "BL": [(-s, -s), (-h, 0), (0, -h)],
        "B": [(-s, -s), (0, -h), (s, -s)], "BR": [(s, -s), (0, -h), (h, 0)],
    }
    cards = []

    def Pend(vv, uz):
        return (uz[0], vv, zc + uz[1])

    for vv, n, front in ((v0, (0.0, -1.0, 0.0), True), (v1, (0.0, 1.0, 0.0), False)):
        window_tris = ("T", "L", "R") if front else ()
        for name, tri in tris.items():
            pts = [Pend(vv, p) for p in tri]
            if name in window_tris:
                inner = shrink(pts, 0.6)
                for k in range(3):
                    face_to(lm, colour, [pts[k], pts[(k + 1) % 3], inner[(k + 1) % 3], inner[k]], n=n)
                poly_reveal(lm, "CT_Concrete", inner, n, 0.32)
                cards.append(("tri", inner, n))
            else:
                face_to(lm, colour, pts, n=n)
        sq = [Pend(vv, p) for p in ((-s, -s), (s, -s), (s, s), (-s, s))]
        poly_reveal(lm, "CT_Concrete", sq, n, 0.32)
        cards.append(("sq", sq, n))
    B.m.extend(fr.apply(lm))

    # window cards (world coordinates) behind the openings
    inset = 0.2
    for kind, pts, n in cards:
        w = [fr(p) for p in pts]
        nw = _cross(_sub(w[1], w[0]), _sub(w[2], w[0]))
        # outward direction of the opening in world space (rotation only)
        o = fr((0.0, 0.0, 0.0))
        out = _sub(fr(n), o)
        if _dot(nw, out) < 0:
            w = w[::-1]
        if kind == "sq":
            # bottom-left, bottom-right, top-right, top-left seen from outside
            order = _square_order(w, out)
            B.window(order, flat=fid, inset=inset, cols=2, rows=1, frame=0.05)
        else:
            order = _tri_order(w, out)
            B.window(order, flat=fid, inset=inset, frame=0)
    # upper roof windows on the slopes
    for (O, e1, e2, n, holes) in slopes:
        P = lambda a, b: (O[0] + e1[0] * a + e2[0] * b, O[1] + e1[1] * a + e2[1] * b, O[2] + e1[2] * a + e2[2] * b)
        for (a0, a1, b0, b1) in holes:
            pts = [fr(P(a0, b0)), fr(P(a1, b0)), fr(P(a1, b1)), fr(P(a0, b1))]
            B.window(pts, flat=fid, inset=0.2, cols=2 if b1 - b0 > 1.0 else 3, rows=2 if b1 - b0 > 1.0 else 1, frame=0.05)


def _square_order(w, out):
    """Order 4 coplanar points of a square as bottom-left, bottom-right, top-right, top-left seen from outside
    (right = out x up for an observer looking against `out`)."""
    up = (0.0, 0.0, 1.0)
    right = _cross(up, out)                  # up x out: for out = -y (street) gives +x? checked below
    # for a viewer looking against `out`, their right is  up x out ... verify sign with a known case:
    # out = (0,-1,0): viewer looks +y, right is +x;  up x out = (0,0,1) x (0,-1,0) = (1,0,0) -> +x. ok
    cx = [sum(p[i] for p in w) / 4 for i in range(3)]
    def key(p):
        d = _sub(p, tuple(cx))
        return (_dot(d, up) > 0, _dot(d, right) > 0)
    bl = next(p for p in w if key(p) == (False, False))
    br = next(p for p in w if key(p) == (False, True))
    tr = next(p for p in w if key(p) == (True, True))
    tl = next(p for p in w if key(p) == (True, False))
    return [bl, br, tr, tl]


def _tri_order(w, out):
    """A triangle as a degenerate quad [A, B, C, C] wound counter-clockwise seen from outside."""
    nw = _cross(_sub(w[1], w[0]), _sub(w[2], w[0]))
    if _dot(nw, out) < 0:
        w = [w[0], w[2], w[1]]
    return [w[0], w[1], w[2], w[2]]


# ------------------------------------------------------------------------------------------------ pillar
def _pillar(B, fr, ztop, eid, lobby=False):
    """Hexagonal concrete core with a deep door niche on the street-facing face."""
    lm = Mesh()
    hx = [(-1.3, -1.5), (1.3, -1.5), (2.0, 0.0), (1.3, 1.5), (-1.3, 1.5), (-2.0, 0.0)]
    # front face (edge 0): wall with the door niche
    O = (-1.3, -1.5, 0.0)
    e1, e2, n = (1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (0.0, -1.0, 0.0)
    door = (0.75, 0.75 + DOOR_W, 0.0, DOOR_H)
    plane_wall(lm, "CT_ConcreteDark", O, e1, e2, n, 2.6, ztop, [door], 1.4, "CT_ConcreteDark")
    # back panel of the niche (the lobby wall; open in the cube with rooms: the doorway leads into the street room)
    if not lobby:
        face_to(lm, "CT_Interior", [(-1.3 + door[0], -1.5 + 1.4, 0.0), (-1.3 + door[1], -1.5 + 1.4, 0.0),
                                    (-1.3 + door[1], -1.5 + 1.4, door[3]), (-1.3 + door[0], -1.5 + 1.4, door[3])], n=n)
    face_to(lm, "CT_Floor", [(-1.3 + door[0], -1.5, 0.01), (-1.3 + door[1], -1.5, 0.01),
                             (-1.3 + door[1], -1.5 + 1.4, 0.01), (-1.3 + door[0], -1.5 + 1.4, 0.01)], n=(0, 0, 1))
    for k in range(1, 6):
        a, b = hx[k], hx[(k + 1) % 6]
        face_to(lm, "CT_ConcreteDark", [(a[0], a[1], 0.0), (b[0], b[1], 0.0), (b[0], b[1], ztop), (a[0], a[1], ztop)],
                n=(0.0, 0.0, 0.0) if False else (((a[0] + b[0]) / 2) * 1.0, ((a[1] + b[1]) / 2) * 1.0, 0.0))
    B.m.extend(fr.apply(lm))
    dm = Mesh()
    box(dm, "CT_Neon", -0.15 + 0.0 + (door[0] + door[1]) / 2 - 1.3 + 0.0, 0.15 + (door[0] + door[1]) / 2 - 1.3, -1.58, -1.5, 2.45, 2.6)
    B.detail.extend(fr.apply(dm))
    pos = fr((0.0, -1.5, 0.0))
    o = fr((0.0, 0.0, 0.0))
    out = _sub(fr((0.0, -1.0, 0.0)), o)
    B.entrance(eid, pos, math.degrees(math.atan2(out[0], -out[1])), DOOR_W, DOOR_H, "flat_door")


# ------------------------------------------------------------------------------------------------ interiors
def _bike(B, x, y, yaw=0.0, mat="CT_SteelRed", z=0.0):
    """A city bicycle leaning on a railing (local: length along y, front wheel toward -y)."""
    p = kit._P(B, x, y, z, yaw, "bicycle")
    p.kind = "prop"
    R = 0.33
    for yc in (-0.55, 0.55):
        ring_pts = [(0.0, yc + R * math.cos(2 * math.pi * k / 14), R + R * math.sin(2 * math.pi * k / 14)) for k in range(15)]
        p.tube("CT_Rubber", ring_pts, 0.04, 4)
    p.rod(mat, (0.0, 0.55, R), (0.0, 0.05, 0.62), 0.03, 4)
    p.rod(mat, (0.0, 0.05, 0.62), (0.0, -0.4, 0.66), 0.03, 4)
    p.rod(mat, (0.0, 0.55, R), (0.0, 0.0, 0.3), 0.03, 4)
    p.rod(mat, (0.0, 0.0, 0.3), (0.0, 0.05, 0.62), 0.03, 4)
    p.rod(mat, (0.0, -0.4, 0.66), (0.0, -0.55, R), 0.03, 4)
    p.rod(kit.STEEL, (0.0, -0.42, 0.62), (0.0, -0.42, 0.98), 0.025, 4)
    p.rod(kit.STEEL, (-0.28, -0.42, 0.99), (0.28, -0.42, 0.99), 0.025, 4)
    p.rod(kit.LAQ, (0.0, 0.1, 0.62), (0.0, 0.1, 0.92), 0.025, 4)
    p.box(kit.LAQ, -0.06, 0.06, 0.02, 0.24, 0.92, 0.96)
    return p.done()


def _niche(B, fr, yaw_deg, i, open_back=False):
    """The door niche of a pillar (1.1 m wide, 1.4 m deep, v -1.5 .. -0.1) as a house entrance: a doormat, letter boxes on
    the west side wall, a notice board on the back wall."""
    x, y, _ = fr((-0.55, -0.85, 0.0))
    fu.mailboxes(B, fu.Fr(x, y, 90.0 + yaw_deg, 0.0), 0.0, 0.95, cols=2, rows=3)
    if open_back:                           # the back wall is a doorway: the board moves to the east side wall
        x, y, _ = fr((0.55, -0.62, 0.0))
        kit.notice_board(B, x, y, 0.0, yaw_deg + 270.0, w=0.5, zc=1.5, seed=20 + i)
    else:
        x, y, _ = fr((0.0, -0.1, 0.0))
        kit.notice_board(B, x, y, 0.0, yaw_deg, w=0.5, zc=1.5, seed=20 + i)
    B.kit_items.pop()                       # a board on the dead-end wall of the niche does not block the door
    x, y, _ = fr((0.0, -0.85, 0.0))
    fu.doormat(B, fu.Fr(x, y, yaw_deg, 0.0), 0.0, 0.0, size=(0.8, 0.5))
    if open_back:
        B.thing("niche_board_c%d" % (i + 1), "board", fr((0.52, -0.62, 1.5)), yaw_deg + 270.0, topic="lost")
    else:
        B.thing("niche_board_c%d" % (i + 1), "board", fr((0.0, -0.13, 1.5)), yaw_deg, topic="lost")


def _deck(B, P, th, Lp, Rp, Q, t1):
    """Street furniture of the deck (z 3.0): park benches on the inland side, a chess table, boards on the pillars' back
    faces, plants, a bicycle on the railing, a coin telescope at the east end."""
    n = len(P)
    Z = DECK_Z
    for i in range(n - 1):
        mx, my = (P[i][0] + P[i + 1][0]) / 2, (P[i][1] + P[i + 1][1]) / 2
        a = (th[i] + th[i + 1]) / 2
        fr = Frame(mx, my, a)
        yw = math.degrees(a)
        W = lambda u, v, z=0.0: fr((u, v, z))
        if i % 2 == 1:                                           # a bench against the inland railing, facing the street
            x, y, _ = W(0.0, DECK_HALF - 0.45, Z)
            bn = kit.bench(B, x, y, Z, yw, w=1.8, kind="park")
            sx, sy, sz, syaw = bn["seats"][0]
            B.spot("deck_bench_%d" % i, "bench", (sx, sy, Z), syaw)
            B.thing("deck_bench_%d_seat" % i, "seat", (sx, sy, sz), syaw, height=round(sz - Z, 2))
            x, y, _ = W(2.0, DECK_HALF - 0.4, Z)
            kit.plant(B, x, y, Z, 0.0, kind="fern", pot="CT_PlasterYellow", h=0.8, seed=i)
        elif i == n // 2 - (1 if (n // 2) % 2 else 0):         # a chess corner on the inland side
            x, y, _ = W(0.0, 2.35, Z)
            kit.chess_table(B, x, y, Z, yw, seed=i, solid=False)
            for sgn in (-1, 1):
                x, y, _ = W(0.0, 2.35 + sgn * 0.62, Z)
                kit.stool(B, x, y, Z, yw + (0 if sgn < 0 else 180.0))
            B.thing("deck_chess", "play", W(0.0, 2.35, Z + 0.75), yw, what="chess")
            B.spot("deck_chess_seat", "seat", W(0.0, 2.35 - 0.62, Z), yw)
        else:                                                    # a planter pair and a bike
            x, y, _ = W(-1.6, DECK_HALF - 0.45, Z)
            kit.plant(B, x, y, Z, 0.0, kind=("ficus", "monstera", "palm")[i % 3], pot="CT_PlasterRed", h=1.2, seed=i)
            if i == 0:
                x, y, _ = W(0.8, DECK_HALF - 0.38, Z)
                _bike(B, x, y, yw + 90.0, mat="CT_PlasterBlue", z=Z)
        x, y, _ = W(2.4, -DECK_HALF + 0.58, Z)                   # a plant at the street rail (2026-12-22: its leaves were through it)
        kit.plant(B, x, y, Z, 0.0, kind=("fern", "ficus")[i % 2], pot="CT_PlasterBlue", h=0.9, seed=i + 7)
    # boards on the pillars' back faces (inland side), facing +v
    for i in range(n):
        fr = Frame(P[i][0], P[i][1], th[i])
        yw = math.degrees(th[i]) + 180.0
        x, y, _ = fr((0.0, 1.5, 0.0))
        topic = "club" if i % 2 == 0 else "timetable"
        if topic == "club":
            kit.notice_board(B, x, y, Z, yw, w=0.9, zc=1.5, seed=30 + i)
        else:
            kit.poster(B, x, y, Z, yw, name="chart_timetable_bus", w=0.8, zc=1.5)
        B.thing("pillar_board_%d" % (i + 1), "board", fr((0.0, 1.47, Z + 1.5)), yw, topic=topic)
    _deck_extras(B, P, th)
    _deck_touches(B, P, th)
    # a coin telescope at the east end, street side, looking over the sea
    fr = Frame(P[-1][0], P[-1][1], th[-1])
    x, y, _ = fr((-2.4, -DECK_HALF + 0.6, Z))
    kit.telescope(B, x, y, Z, math.degrees(th[-1]))
    B.thing("deck_telescope", "machine", fr((-2.4, -DECK_HALF + 0.6, Z + 1.2)), math.degrees(th[-1]), what="telescope")


def _postbox(B, x, y, z, yaw):
    """A blue steel post box on a short post: a slit, a brass plate with the collection times, a little roof."""
    p = kit._P(B, x, y, z, yaw, "postbox")
    p.box("CT_Steel", -0.05, 0.05, -0.05, 0.05, 0.0, 0.5, f="xXyYZ")
    p.box("CT_PlasterBlue", -0.24, 0.24, -0.17, 0.17, 0.5, 1.2, f="xXyYz")
    p.loft("CT_PlasterBlue", [[(-0.24, -0.17, 1.2), (0.24, -0.17, 1.2), (0.24, 0.17, 1.2), (-0.24, 0.17, 1.2)],
                              [(-0.2, -0.13, 1.28), (0.2, -0.13, 1.28), (0.2, 0.13, 1.28), (-0.2, 0.13, 1.28)]], top=True)
    p.box("CT_Concrete", -0.14, 0.14, -0.178, -0.17, 0.98, 1.02, f="y")
    p.box("CT_Brass", -0.1, 0.1, -0.178, -0.17, 0.72, 0.9, f="y")
    p.core(-0.24, 0.24, -0.17, 0.17, 0.5, 1.2)
    return p.done(solid=True, top=1.28)


def _deck_extras(B, P, th):
    """Round 2 of the deck: a post box and a notice stand (the day's notices), a bench with a view and planters on the street
    side. New ids: deck_postbox, deck_board, deck_view, deck_bench_s*, deck_planter."""
    n = len(P)
    Z = DECK_Z

    def seg(i):
        fr = Frame((P[i][0] + P[i + 1][0]) / 2, (P[i][1] + P[i + 1][1]) / 2, (th[i] + th[i + 1]) / 2)
        return fr, math.degrees((th[i] + th[i + 1]) / 2)
    fr, yw = seg(0)                                           # the post box near the west stair, street side
    x, y, _ = fr((-2.2, -DECK_HALF + 0.55, Z))
    _postbox(B, x, y, Z, yw)
    B.thing("deck_postbox", "board", fr((-2.2, -DECK_HALF + 0.55, Z + 1.0)), yw + 180.0, topic="post")
    fr, yw = seg(1)                                           # the notice stand across the deck's street edge
    x, y, _ = fr((-1.3, -DECK_HALF + 0.9, Z))
    kit.notice_stand(B, x, y, Z, yw + 90.0, w=1.1, h=0.8, front="notice", back="notice", seed=71)
    B.thing("deck_board", "board", fr((-1.3 + 0.1, -DECK_HALF + 0.9, Z + 1.45)), yw + 90.0, topic="deck_board")
    fr, yw = seg(2)                                           # a bench at the street rail, looking out over it
    x, y, _ = fr((1.2, -DECK_HALF + 0.45, Z))
    bn = kit.bench(B, x, y, Z, yw + 180.0, w=1.8, kind="park")
    sx, sy, sz, syaw = bn["seats"][0]
    B.spot("deck_bench_s2", "bench", (sx, sy, Z), syaw)
    B.thing("deck_bench_s2_seat", "seat", (sx, sy, sz), syaw, height=round(sz - Z, 2))
    B.thing("deck_view", "board", fr((1.2, -DECK_HALF + 0.12, Z + 1.3)), yw + 180.0, topic="view")
    fr, yw = seg(3)                                           # a planter trough on the street side
    x, y, _ = fr((-1.2, -DECK_HALF + 0.4, Z))
    kit.planter(B, x, y, Z, yw, w=1.6, seed=9)
    B.thing("deck_planter", "board", fr((-1.2, -DECK_HALF + 0.4, Z + 0.7)), yw + 180.0, topic="deck_planter")


def _deck_touches(B, P, th):
    """Round 3 of the deck (2026-12-12): every pillar's street face carries the house's letter boxes and a number plate,
    every other one a pot plant beside them; a bicycle rack with two bikes stands at the east end on the inland side.
    New ids: deck_mail_c<n> (what=mailbox), deck_bikes."""
    Z = DECK_Z
    n = len(P)
    for i in range(n):
        fr = Frame(P[i][0], P[i][1], th[i])
        yw = math.degrees(th[i])
        x, y, _ = fr((-0.55, -1.5, 0.0))
        hk.mailboxes(B, x, y, Z, yw, cols=2, rows=3, door=("CT_SteelRed", "CT_PlasterBlue", "CT_PlasterGreen")[i % 3])
        hk.mailbox_thing(B, "deck_mail_c%d" % (i + 1), x, y, yw, z=Z, rows=3)
        pl = kit._P(B, *fr((0.25, -1.5, 0.0))[:2], Z, yw, "house_plate")
        pl.kind = "wall"
        pl.box("CT_PlasterBlue", -0.14, 0.14, -0.02, 0.0, 1.55, 1.75, f="xXyZz")
        pl.box("CT_TileWhite", -0.11, 0.11, -0.025, -0.02, 1.58, 1.72, f="y")
        pl.done()
        if i % 2 == 0:
            x, y, _ = fr((1.15, -2.0, 0.0))                  # 2026-12-22: clear of the pillar
            kit.plant(B, x, y, Z, 0.0, kind=("ficus", "palm", "fern", "monstera")[(i // 2) % 4], pot="CT_PlasterRed", h=1.0,
                      seed=60 + i)
    # the bicycle rack at the east end, inland side: a steel hoop per bike, two bikes in it
    fr = Frame(P[-1][0], P[-1][1], th[-1])
    yw = math.degrees(th[-1])
    rk = kit._P(B, *fr((2.75, DECK_HALF - 0.85, 0.0))[:2], Z, yw, "bike_rack")
    rk.kind = "floor"
    for du in (-0.6, -0.3, 0.0, 0.3, 0.6):
        rk.tube(kit.STEEL, [(du, -0.25, 0.0), (du, -0.25, 0.55), (du, -0.15, 0.7), (du, 0.15, 0.7), (du, 0.25, 0.55),
                            (du, 0.25, 0.0)], 0.03, 6)
    rk.rod(kit.STEEL, (-0.65, 0.0, 0.08), (0.65, 0.0, 0.08), 0.03, 6, caps=True)
    rk.done()
    for k, du in enumerate((-0.45, 0.15)):
        x, y, _ = fr((2.75 + du, DECK_HALF - 1.0, 0.0))
        _bike(B, x, y, yw, mat=("CT_PlasterGreen", "CT_SteelRed")[k], z=Z)
    B.thing("deck_bikes", "board", fr((2.6, DECK_HALF - 1.6, Z + 0.9)), yw, topic="bikes")


# ------------------------------------------------------------------------------------------------ build
def build(B):
    rnd = random.Random(1983)
    m = B.m
    n = COUNT
    xs = [(i - (n - 1) / 2) * PITCH for i in range(n)]
    half = max(abs(xs[0]), 1.0) + END_EXT
    P = [(x, VC - ARC + ARC * (x / half) ** 2) for x in xs]            # pillar axis points
    # heading at every pillar (central differences)
    th = []
    for i in range(n):
        a, b = P[max(i - 1, 0)], P[min(i + 1, n - 1)]
        th.append(math.atan2(b[1] - a[1], b[0] - a[0]))
    top = 0.0
    for i in range(n):
        zb = 5.4 + 0.25 * ((i * 3) % 4)             # cube bottom edge heights vary a little
        fr = Frame(P[i][0], P[i][1], th[i])
        fid = "0-%02d" % (i + 1)
        B.flat(fid, storey=0, beds=2 + (i % 2), door=fr((0.0, -1.5 + 1.3, 0.0)), entrance="c%d" % (i + 1))
        opn = i in (HOUSE, DEEP2)
        _pillar(B, fr, zb + 1.9, "c%d" % (i + 1), lobby=opn)
        _niche(B, fr, math.degrees(th[i]), i, open_back=opn)
        _cube(B, fr, i, zb, COLOURS[i % len(COLOURS)], fid, deep=((DEEP and i == HOUSE) or i == DEEP2))
        if i == DEEP2:
            _deep_house(B, fr, th[i], zb)
        elif i == HOUSE:
            if DEEP:
                _deep_house(B, fr, th[i], zb)
            else:
                _open_house(B, fr, th[i], zb, WHO)
        top = max(top, zb + 2 * H)

    # ---------------------------------------------------------------- the deck (bridge) along the axis
    t0 = (math.cos(th[0]), math.sin(th[0]))
    t1 = (math.cos(th[-1]), math.sin(th[-1]))
    Q = [(P[0][0] - t0[0] * END_EXT, P[0][1] - t0[1] * END_EXT)] + P + [(P[-1][0] + t1[0] * END_EXT, P[-1][1] + t1[1] * END_EXT)]
    Lp = offset_polyline(Q, DECK_HALF)           # inland side
    Rp = offset_polyline(Q, -DECK_HALF)          # street side
    for i in range(len(Q) - 1):
        poly = [Rp[i], Rp[i + 1], Lp[i + 1], Lp[i]]
        prism(m, "CT_ConcreteDark", poly, DECK_Z - 0.45, DECK_Z, top=False, bottom=True)
        m.face("CT_Paving", [(x, y, DECK_Z) for x, y in poly])
    # railings: inland side all along; street side except the two stair openings; ends closed
    B.railing(Lp, DECK_Z, h=1.05)
    k_open = 3.4                                   # the stair opening runs this far from each end
    def cut(pts, d0, d1):
        """Sub-polyline of pts between arc distances d0 and d1."""
        out = []
        acc = 0.0
        for (a, b) in zip(pts, pts[1:]):
            L = math.dist(a, b)
            lo, hi = max(d0 - acc, 0.0), min(d1 - acc, L)
            if hi > lo:
                f = lambda t: (a[0] + (b[0] - a[0]) * t / L, a[1] + (b[1] - a[1]) * t / L)
                if not out:
                    out.append(f(lo))
                out.append(f(hi))
            acc += L
        return out
    total = sum(math.dist(a, b) for a, b in zip(Rp, Rp[1:]))
    seg = cut(Rp, k_open, total - k_open)
    if len(seg) >= 2:
        B.railing(seg, DECK_Z, h=1.05)
    B.railing([Rp[0], Lp[0]], DECK_Z, h=1.05)
    B.railing([Lp[-1], Rp[-1]], DECK_Z, h=1.05)

    # ---------------------------------------------------------------- stairs at both ends (down to the street)
    stair_pts = []
    for end, (qa, qb, tt) in enumerate(((Q[0], Q[1], t0), (Q[-1], Q[-2], t1))):
        sgn = 1 if end == 0 else -1
        # the flight starts on the street-side deck edge, 1.7 m from the deck end
        d = sgn * 1.7
        cx, cy = Q[0 if end == 0 else -1][0] + tt[0] * d, Q[0 if end == 0 else -1][1] + tt[1] * d
        th_e = math.atan2(tt[1], tt[0])
        fr = Frame(cx - (-math.sin(th_e)) * (-DECK_HALF) * -1 * 0.0 + math.sin(th_e) * DECK_HALF,
                   cy - math.cos(th_e) * DECK_HALF, th_e)
        _flight(B, fr)
        pos = fr((0.0, -5.4, 0.0))
        stair_pts.append(pos)
        o = fr((0.0, 0.0, 0.0))
        out = _sub(fr((0.0, -1.0, 0.0)), o)
        B.entrance("deck_stair_%s" % ("w" if end == 0 else "e"), pos, math.degrees(math.atan2(out[0], -out[1])), 2.6, 2.2, "street")

    # ---------------------------------------------------------------- the deck as a street: benches, chess, boards, plants
    _deck(B, P, th, Lp, Rp, Q, t1)

    # ---------------------------------------------------------------- footprint, height
    xs_all = [v[0] for v in m.verts] + [v[0] for v in B.detail.verts]
    ys_all = [v[1] for v in m.verts] + [v[1] for v in B.detail.verts]
    x0, x1, y0, y1 = min(xs_all), max(xs_all), min(ys_all), max(ys_all)
    B.footprint = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    B.height = top
    B.note("%d cube houses on hexagonal pillars, deck at z %.1f, max height %.1f m" % (n, DECK_Z, top))
    add_surrounds(B, kinds=("street", "flat_door"), seed=5)
    _r9_poles(B, [l["pos"] for l in B.lamps if l["kind"] == "public"])   # the open cubes' rooms


def _flight(B, fr):
    """A stair of 19 risers going down from the deck edge (local v = 0, z = 3.0) towards -v, 2.6 m wide."""
    nst = 19
    r = DECK_Z / nst
    g = 0.30
    pts = []      # (0, DECK_Z) would lie on the back edge's line (the deck's own edge is the top riser): a collinear point, a degenerate face
    for k in range(1, nst):
        pts.append((-g * (k - 1), DECK_Z - k * r))
        pts.append((-g * k, DECK_Z - k * r))
    pts.append((-g * (nst - 1), 0.0))
    pts.append((-g * (nst - 1), -0.2))
    pts.append((0.0, -0.2))
    clean = []
    for p in pts:
        if not clean or math.hypot(p[0] - clean[-1][0], p[1] - clean[-1][1]) > 1e-6:
            clean.append(p)
    lm = Mesh()
    # profile (a = v, b = z) extruded along u (v x z = u, right-handed)
    extrude_profile(lm, "CT_Concrete", "CT_Concrete", clean, -1.3, 1.3, lambda a, b, t: (t, a, b))
    B.m.extend(fr.apply(lm))
    # rails along both sides (posts + sloped rail), detail
    dm = Mesh()
    for sx in (-1.22, 1.22):
        for k in range(1, nst, 4):
            v = -g * (k - 1)
            z = DECK_Z - k * r
            box(dm, "CT_Steel", sx - 0.02, sx + 0.02, v - 0.02 - g, v + 0.02 - g, z, z + 1.05)
        za, zb = DECK_Z + 1.05 - r, 1.05
        va, vb = 0.0, -g * (nst - 1)
        for dx in (0.0,):
            dm.face("CT_Steel", [(sx - 0.02, va, za), (sx - 0.02, vb, zb), (sx + 0.02, vb, zb), (sx + 0.02, va, za)])
            dm.face("CT_Steel", [(sx + 0.02, va, za), (sx + 0.02, vb, zb), (sx - 0.02, vb, zb), (sx - 0.02, va, za)])
    B.detail.extend(fr.apply(dm))


# ================================================================================================ the open cube (c2)
# One cube is a home you can walk into: the street room in the pillar's foot (the niche's back wall is a doorway), a lift
# in its back wall, and over the pillar the cube's own two levels - the living level (floor 1.95 over the cube's lowest
# edge: a V-shaped room, 3.0 m of floor widening to 6.5 m at the ceiling, its walls leaning OUT) and the tip (floor 4.25:
# 5.9 m of floor under a tent roof whose walls lean IN, a skylight over the bed). The levels are joined by a lift whose
# doors sit on a wooden service core in the back of the cube (ids lift_g, lift_living, lift_tip).
# Local frame of the cube: u along the row, v inland (the cube's long axis), z over the cube's lowest edge (zb).
WALL = 0.32                          # the reveals' depth: the lining stands this far behind the outer skin
K = WALL * math.sqrt(2)              # the lining's diamond is smaller by this much (in z at the corners)
HI = H - K                           # half diagonal of the inner diamond
VE = E / 2 - WALL                    # the lining of the two ends stands at v = -VE and +VE
F1, F2, SLAB = 1.95, 4.25, 0.15      # floors of the living level and the tip, thickness of the slab between
CORE_U, CORE_V = 0.7, 1.5            # the service core: |u| < CORE_U, v > CORE_V (to the back wall)
LOBBY = (-1.15, 1.15, -0.1, 1.3, 2.6)    # the street room in the pillar: u0, u1, v0, v1, ceiling


_IN_DEEP = False


def _i(tid):
    """A thing / spot id of the deep home: the Duboviks' as written; the Berzins' (P-T1H1, beside the flatmates' cube,
    whose ids are cu_*) as cz_*."""
    if STORY == "dubovik" or not _IN_DEEP:
        return tid
    if tid.startswith("stair_"):
        return "cz_" + tid
    return "cz_" + tid[3:] if tid.startswith("cu_") else tid


def _half(zr):
    """Half width of the room at height zr over the cube's lowest edge (inside the lining)."""
    return min(zr - K, 2 * H - K - zr)


class _House:
    """Placing helpers in the cube's local frame (u, v, floor height F over the cube's lowest edge)."""

    def __init__(self, B, fr, th, zb):
        self.B, self.fr, self.zb = B, fr, zb
        self.a = math.degrees(th)
        self.ox, self.oy, _ = fr((0.0, 0.0, 0.0))

    def piece(self, F, name, kind="prop"):
        """A kit piece builder whose local frame IS the cube's: draw in (u, v, z over F)."""
        p = kit._P(self.B, self.ox, self.oy, self.zb + F, self.a, name)
        p.kind = kind
        return p

    def xy(self, u, v):
        x, y, _ = self.fr((u, v, 0.0))
        return x, y

    def w(self, u, v, z):
        x, y = self.xy(u, v)
        return (x, y, self.zb + z)

    def kp(self, fn, u, v, F, yaw=0.0, **kw):
        x, y = self.xy(u, v)
        return fn(self.B, x, y, self.zb + F, self.a + yaw, **kw)

    def thing(self, tid, kind, u, v, z, yaw=0.0, **props):
        if "to" in props:
            props["to"] = _i(props["to"])
        self.B.thing(_i(tid), kind, self.w(u, v, z), self.a + yaw, **props)

    def spot(self, sid, kind, u, v, F, yaw=0.0):
        self.B.spot(_i(sid), kind, self.w(u, v, F), self.a + yaw)

    def lamp(self, u, v, z, lumens=420, radius=6.0, colour="#FFD9A8", fixture=True):
        self.B.lamp(self.w(u, v, z), lumens=lumens, colour=colour, kind="public", radius=radius, fixture=fixture)


def _inner_shell(B, fr, zb):
    """The lining of the cube: four sloping walls (holes for the two skylights), the lining of both ends (holes for the
    windows), the two floors and the service core. Everything single-sided, facing in; the slabs' edges hide inside the skin."""
    lm = Mesh()
    zc = zb + H
    L = HI * math.sqrt(2)
    s_f1 = (F1 - K) / S2
    for sgn in (-1, 1):
        # lower wall (timber) from the living floor to the widest corner
        P = lambda s, v, sg=sgn: (sg * s * S2, v, zb + K + s * S2)
        for (sa, sb) in ((s_f1, L),):
            face_to(lm, "CT_WoodLight", [P(sa, -VE), P(sb, -VE), P(sb, VE), P(sa, VE)], n=(-sgn * S2, 0.0, S2))
        # upper wall (plaster) with the skylight hole s 1.38..3.38, v -1..1
        Q = lambda s, v, sg=sgn: (sg * (HI - s * S2), v, zc + s * S2)
        ss, vs = [0.0, 1.38, 3.38, L], [-VE, -1.0, 1.0, VE]
        for i in range(3):
            for j in range(3):
                if i == 1 and j == 1:
                    continue
                face_to(lm, "CT_Interior", [Q(ss[i], vs[j]), Q(ss[i + 1], vs[j]), Q(ss[i + 1], vs[j + 1]), Q(ss[i], vs[j + 1])],
                        n=(-sgn * S2, 0.0, -S2))
    # the two ends
    s = 1.2

    def tris(h):
        return {"R": [(s, -s), (h, 0), (s, s)], "TR": [(s, s), (h, 0), (0, h)], "T": [(s, s), (0, h), (-s, s)],
                "TL": [(-s, s), (0, h), (-h, 0)], "L": [(-s, s), (-h, 0), (-s, -s)], "BL": [(-s, -s), (-h, 0), (0, -h)],
                "B": [(-s, -s), (0, -h), (s, -s)], "BR": [(s, -s), (0, -h), (h, 0)]}
    tin, tout = tris(HI), tris(H)
    for front in (True, False):
        vv = -VE if front else VE
        n = (0.0, 1.0, 0.0) if front else (0.0, -1.0, 0.0)
        for name, tri in tin.items():
            pts = [(p[0], vv, zc + p[1]) for p in tri]
            if front and name in ("T", "L", "R"):
                hole = shrink([(p[0], vv, zc + p[1]) for p in tout[name]], 0.6)
                for k in range(3):
                    face_to(lm, "CT_Interior", [pts[k], pts[(k + 1) % 3], hole[(k + 1) % 3], hole[k]], n=n)
            else:
                face_to(lm, "CT_Interior", pts, n=n)
    # the service core: a wooden pentagon-section column in the back, from the living floor to the roof
    cu, vc = CORE_U, CORE_V
    zr = zb + 2 * H - K
    face_to(lm, "CT_WoodLight", [(-cu, vc, zb + F1), (cu, vc, zb + F1), (cu, vc, zr - cu), (0.0, vc, zr), (-cu, vc, zr - cu)],
            n=(0.0, -1.0, 0.0))
    for sg in (-1, 1):
        face_to(lm, "CT_WoodLight", [(sg * cu, vc, zb + F1), (sg * cu, VE, zb + F1), (sg * cu, VE, zr - cu), (sg * cu, vc, zr - cu)],
                n=(sg, 0.0, 0.0))
    B.m.extend(fr.apply(lm))
    # floors: the living floor (parquet) and the slab between (timber on both faces)
    h1 = _half(F1)
    poly = [fr((x, y, 0.0))[:2] for x, y in ((-h1, -VE), (h1, -VE), (h1, VE), (-h1, VE))]
    prism(B.m, "CT_Wood", poly, zb + F1 - 0.4, zb + F1, top=True, bottom=False, side_mat="CT_Concrete")
    h2 = _half(F2 - SLAB)
    poly = [fr((x, y, 0.0))[:2] for x, y in ((-h2, -VE), (h2, -VE), (h2, VE), (-h2, VE))]
    prism(B.m, "CT_WoodLight", poly, zb + F2 - SLAB, zb + F2, top=True, bottom=True, side_mat="CT_Concrete")


def _lobby_shell(B, fr, stair=False):
    """The street room inside the pillar's foot: walls, ceiling, floor, the doorway in the niche's back wall. stair: the
    right wall has the dark mouth where the steep stair of the deep cube turns into the pillar (PY_MOUTH)."""
    u0, u1, v0, v1, zc = LOBBY
    lm = Mesh()
    mat = "CT_Interior"
    face_to(lm, mat, [(u0, v0, 0.0), (u0, v1, 0.0), (u0, v1, zc), (u0, v0, zc)], n=(1.0, 0.0, 0.0))
    if stair:
        vm, zm = PY_MOUTH
        face_to(lm, mat, [(u1, v0, 0.0), (u1, vm, 0.0), (u1, vm, zc), (u1, v0, zc)], n=(-1.0, 0.0, 0.0))
        face_to(lm, mat, [(u1, vm, 0.0), (u1, v1, 0.0), (u1, v1, zm), (u1, vm, zm)], n=(-1.0, 0.0, 0.0))
    else:
        face_to(lm, mat, [(u1, v0, 0.0), (u1, v1, 0.0), (u1, v1, zc), (u1, v0, zc)], n=(-1.0, 0.0, 0.0))
    face_to(lm, mat, [(u0, v1, 0.0), (u1, v1, 0.0), (u1, v1, zc), (u0, v1, zc)], n=(0.0, -1.0, 0.0))
    dw = 0.55
    face_to(lm, mat, [(u0, v0, 0.0), (-dw, v0, 0.0), (-dw, v0, zc), (u0, v0, zc)], n=(0.0, 1.0, 0.0))
    face_to(lm, mat, [(dw, v0, 0.0), (u1, v0, 0.0), (u1, v0, zc), (dw, v0, zc)], n=(0.0, 1.0, 0.0))
    face_to(lm, mat, [(-dw, v0, DOOR_H), (dw, v0, DOOR_H), (dw, v0, zc), (-dw, v0, zc)], n=(0.0, 1.0, 0.0))
    face_to(lm, "CT_WoodLight", [(u0, v0, zc), (u1, v0, zc), (u1, v1, zc), (u0, v1, zc)], n=(0.0, 0.0, -1.0))
    face_to(lm, "CT_Floor", [(u0, v0, 0.01), (u1, v0, 0.01), (u1, v1, 0.01), (u0, v1, 0.01)], n=(0.0, 0.0, 1.0))
    B.m.extend(fr.apply(lm))


def _lift_door(B, fr, u, v, z):
    """A small lift door set in the wall plane v (facing -v): frame, two steel leaves, a call button and a lamp over it."""
    dm = Mesh()
    hw = 0.45
    box(dm, "CT_Steel", u - hw - 0.06, u + hw + 0.06, v - 0.05, v, z, z + 2.12)
    box(dm, "CT_SteelWhite", u - hw, u - 0.004, v - 0.075, v - 0.05, z, z + 2.05)
    box(dm, "CT_SteelWhite", u + 0.004, u + hw, v - 0.075, v - 0.05, z, z + 2.05)
    box(dm, "CT_Steel", u - 0.03, u + 0.03, v - 0.09, v - 0.075, z, z + 2.05)
    box(dm, "CT_ConcreteWhite", u + hw + 0.09, u + hw + 0.17, v - 0.03, v, z + 1.0, z + 1.2)
    box(dm, "CT_SteelRed", u + hw + 0.115, u + hw + 0.145, v - 0.045, v - 0.03, z + 1.07, z + 1.13)
    box(dm, "CT_Opal", u - 0.1, u + 0.1, v - 0.035, v, z + 2.2, z + 2.3)
    B.detail.extend(fr.apply(dm))


def _wedge(p, side, v0, v1, wl, uf, h, mat_front, mat_top, upper=False, core=True):
    """A built-in block against a sloping wall: its front face vertical at |u| = uf, its top at height h meeting the wall
    (a lower wall leans out: the wall is at wl + z, an upper one leans in: at wl - z). side -1 left, +1 right."""
    sg = side
    wall_top = wl - h if upper else wl + h
    X = lambda a, v, z: (sg * a, v, z)
    A0, B0, C0, D0 = (uf, 0.0), (wl, 0.0), (wall_top, h), (uf, h)
    face_to(p.m, mat_front, [X(uf, v0, 0.0), X(uf, v1, 0.0), X(uf, v1, h), X(uf, v0, h)], n=(-sg, 0.0, 0.0))
    face_to(p.m, mat_top, [X(uf, v0, h), X(uf, v1, h), X(wall_top, v1, h), X(wall_top, v0, h)], n=(0.0, 0.0, 1.0))
    for vv, nn in ((v0, (0.0, -1.0, 0.0)), (v1, (0.0, 1.0, 0.0))):
        face_to(p.m, mat_front, [X(a, vv, z) for (a, z) in (A0, B0, C0, D0)], n=nn)
    if core:
        hi = min(wl, wall_top) - 0.04
        p.core(min(sg * uf, sg * hi), max(sg * uf, sg * hi), v0 + 0.02, v1 - 0.02, 0.0, h - 0.01)
    return p


def _dominoes(p, u, v, z, yaw_u=0.0):
    """A game of dominoes in progress on a table top: a snake of tiles and a hand (cube-local frame of p)."""
    for k in range(7):
        x0 = u - 0.22 + k * 0.075
        p.box("CT_TileWhite", x0, x0 + 0.06, v - 0.03, v + 0.03, z, z + 0.012)
        p.box("CT_ConcreteDark", x0 + 0.028, x0 + 0.032, v - 0.03, v + 0.03, z + 0.012, z + 0.0125, f="Z")
    for k in range(3):
        p.box("CT_TileWhite", u - 0.12 + k * 0.07, u - 0.06 + k * 0.07, v + 0.17, v + 0.23, z, z + 0.012)


def _tray(p, u, v, z, w=0.36, d=0.24, sprouts=5, seed=0):
    """A seed tray: a box of soil with little green sprouts."""
    p.box("CT_WoodLight", u - w / 2, u + w / 2, v - d / 2, v + d / 2, z, z + 0.05, f="xXyYz")
    p.box("CT_ConcreteDark", u - w / 2 + 0.015, u + w / 2 - 0.015, v - d / 2 + 0.015, v + d / 2 - 0.015, z + 0.04, z + 0.052, f="Z")
    rnd = random.Random(seed)
    for k in range(sprouts):
        a = u - w / 2 + 0.05 + (w - 0.1) * (k + 0.5) / sprouts
        b = v + rnd.uniform(-d / 4, d / 4)
        hh = rnd.uniform(0.06, 0.13)
        p.rod("CT_Leaf", (a, b, z + 0.05), (a + rnd.uniform(-0.02, 0.02), b, z + 0.05 + hh), 0.012, 3)
        p.box("CT_Leaf", a - 0.03, a + 0.03, b - 0.012, b + 0.012, z + 0.05 + hh * 0.8, z + 0.05 + hh * 0.8 + 0.008, f="xXyYZ")


def _can(p, u, v, z):
    """A watering can: a tin body, a long spout, a handle."""
    p.cyl("CT_SteelWhite", u, v, z, z + 0.2, 0.09, 8, r1=0.08, top=False)
    p.rod("CT_SteelWhite", (u + 0.07, v, z + 0.06), (u + 0.26, v, z + 0.24), 0.025, 4)
    p.rod("CT_Steel", (u - 0.06, v, z + 0.2), (u - 0.12, v, z + 0.1), 0.012, 3)


def _tin(p, u, v, z, mat="CT_SteelRed"):
    p.cyl(mat, u, v, z, z + 0.09, 0.065, 8, top=True)
    p.cyl("CT_Brass", u, v, z + 0.09, z + 0.1, 0.067, 8, top=True)


def _frame(p, u, v, z, w=0.14, h=0.18, turn=0.0):
    """A small photo in a wooden frame standing on a shelf (faces -v; turn in degrees about z)."""
    c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
    for (a, b, d) in ((-w / 2, w / 2, 0.012),):
        pts = [(u + (x * c - y * s), v + (x * s + y * c)) for x, y in ((a, 0.0), (b, 0.0), (b, d), (a, d))]
        p.face("CT_Wood", [(pts[0][0], pts[0][1], z), (pts[1][0], pts[1][1], z), (pts[1][0], pts[1][1], z + h), (pts[0][0], pts[0][1], z + h)][::-1])
    p.box("CT_Wood", u - w / 2, u + w / 2, v, v + 0.012, z, z + h, f="xXyYZ")
    p.box("CT_TileWhite", u - w / 2 + 0.012, u + w / 2 - 0.012, v - 0.002, v, z + 0.012, z + h - 0.012, f="y")


def _open_house(B, fr, th, zb, who):
    """The open cube: street room, living level, tip (see the section comment above)."""
    _inner_shell(B, fr, zb)
    _lobby_shell(B, fr)
    _street_room(B, fr, th, who)
    _living(B, fr, th, zb, who)
    _tip(B, fr, th, zb, who)
    _homes3_open(B, fr, th, zb, who)
    _r7_open(B, fr, th, zb, who)


def _street_room(B, fr, th, who):
    A = who == "a"
    h = _House(B, fr, th, 0.0)
    u0, u1, v0, v1, zc = LOBBY
    _lift_door(B, fr, 0.0, v1, 0.0)
    h.thing("lift_g", "door", 0.0, v1 - 0.06, 1.1, 0.0, to="lift")
    # the light switch on the doorway wall, a slate and a clock on the back wall
    p = h.piece(0.0, "hall_switch", "wall")
    p.box("CT_ConcreteWhite", -0.89, -0.81, v0, v0 + 0.025, 1.2, 1.4)
    p.box("CT_Steel", -0.86, -0.84, v0 + 0.025, v0 + 0.035, 1.27, 1.33)
    p.done()
    h.thing("cu_hall_switch", "machine", -0.85, v0 + 0.03, 1.3, 180.0, what="switch", switch="room")
    h.kp(kit.wall_clock, -0.85, v1, 0.0, 0.0, zc=2.15, r=0.15, face="clock_1")
    h.thing("cu_hall_clock", "board", -0.85, v1 - 0.04, 2.15, 0.0, topic="clock")
    h.kp(kit.notice_board, 0.9, v1, 0.0, 0.0, w=0.42, zc=1.5, seed=61 if A else 62)
    h.thing("cu_hall_note", "board", 0.9, v1 - 0.04, 1.5, 0.0, topic="note")
    # the left wall: a shoe rack; the corner: a hat stand with the coats
    h.kp(kit.shoe_rack, u0, 0.35, 0.0, 90.0, w=0.8, rows=3, seed=5 if A else 6)
    h.thing("cu_hall_shoes", "board", u0 + 0.2, 0.35, 0.6, 90.0, topic="shoes")
    h.kp(kit.hat_stand, -0.82, 1.05, 0.0, 0.0)
    h.thing("cu_hall_hooks", "board", -0.82, 1.05, 1.3, 0.0, topic="hooks")
    # the right wall: a bench with the boots under it, a mirror over it, a fern in the corner
    h.kp(kit.bench, u1 - 0.27, 0.4, 0.0, 270.0, w=0.75, kind="park")      # 2026-12-22: its back was in the wall
    h.thing("cu_hall_bench", "seat", u1 - 0.22, 0.35, 0.45, 270.0, height=0.45)
    h.kp(kit.mirror, u1, 0.35, 0.0, 270.0, zc=1.5, w=0.5, h=0.9)
    h.thing("cu_hall_mirror", "board", u1 - 0.03, 0.35, 1.5, 270.0, topic="mirror")
    h.kp(h3.pot_plant, 0.9, 1.1, 0.0, 0.0, pot="CT_PlasterBlue" if A else "CT_PlasterYellow", kind="flower", seed=3)   # 2026-12-22: the fern was through the walls
    h.thing("cu_hall_plant", "board", 0.88, 1.12, 0.6, 0.0, topic="hall_plant")
    _rlo(h, who, "hall", 0.0, 0.45, 2.35, 240, 3.6, "#FFD9A8")
    h.spot("cu_hall", "stand", 0.0, 0.5, 0.0, 180.0)
    # the season (docs/city_dress.md): the coats on the hat stand by the months, felt boots under the bench in winter,
    # wellingtons under the bench and a trodden-wet floor on rain days (no room for an umbrella in a 2.3 x 1.4 m hall)
    for nm, months, n in (("winter", (11, 12, 1, 2, 3), 2), ("autumn", (4, 5, 9, 10), 2), ("summer", (6, 7, 8), 1)):
        with B.dress("hall_stand_" + nm, months=months):
            h.kp(dk.coats_on_stand, -0.82, 1.05, 0.0, 0.0, season=nm, n=n, seed=1 if A else 2)
    with B.dress("hall_winter", months=(12, 1, 2)):
        h.kp(dk.boots, u1 - 0.24, 0.35, 0.0, 270.0, kind="felt", seed=3)
    with B.dress("hall_rain", weather=("rain", "wet")):
        h.kp(dk.floor_wet, 0.0, 0.45, 0.0, 0.0, w=0.9, d=0.9, seed=4)
        h.kp(dk.boots, u1 - 0.24, 0.35, 0.0, 270.0, kind="rubber", seed=5)


def _living(B, fr, th, zb, who):
    A = who == "a"
    h = _House(B, fr, th, zb)
    F = F1
    wl = _half(F)
    fab = ("CT_PlasterBlue", "CT_PlasterRed", "CT_PlasterGreen") if A else ("CT_PlasterYellow", "CT_PlasterPink", "CT_PlasterGreen")
    _lift_door(B, fr, 0.0, CORE_V, zb + F)
    h.thing("lift_living", "door", 0.0, CORE_V - 0.06, F + 1.1, 0.0, to="lift")
    # --- the window bench across the front end: the long window just over it looks down at the deck
    p = h.piece(F, "window_bench", "floor")
    p.box("CT_Wood", -1.45, 1.45, -VE, -1.93, 0.0, 0.42)
    p.cushion(fab[0], -1.42, -0.04, -VE + 0.03, -1.96, 0.42, 0.52)
    p.cushion(fab[1], 0.04, 1.42, -VE + 0.03, -1.96, 0.42, 0.52)
    p.core(-1.4, 1.4, -VE + 0.02, -1.95, 0.0, 0.41)
    p.done(solid=True, top=0.52)
    # reach audit: the seat thing sits on the right cushion, clear of the low dominoes table in front of the bench middle
    h.thing("cu_liv_window_seat", "seat", 0.45, -2.15, F + 0.52, 0.0, height=0.52)
    h.thing("cu_liv_view_front", "board", 0.0, -VE + 0.03, F + 1.5, 180.0, topic="view")
    h.thing("cu_liv_view_back", "board", 1.05, VE - 0.03, F + 1.5, 0.0, topic="view")      # beside the core, past the kitchen's end
    # --- the left ledge: a sofa built into the leaning wall, bolsters against the slope
    p = h.piece(F, "sofa_wedge", "floor")
    _wedge(p, -1, -1.8, -0.2, wl, 1.0, 0.42, "CT_Wood", "CT_Wood")
    for k, (va, vb) in enumerate(((-1.78, -1.0), (-0.98, -0.2))):
        p.cushion(fab[0], -1.85, -1.03, va, vb, 0.42, 0.54)
        bot = [(-1.85, va, 0.54), (-1.62, va, 0.54), (-1.62, vb, 0.54), (-1.85, vb, 0.54)]
        top = [(-2.27, va, 0.96), (-2.04, va, 0.96), (-2.04, vb, 0.96), (-2.27, vb, 0.96)]
        p.hexa(fab[2] if k == 0 else fab[1], bot, top)
    p.done(solid=True, top=0.54)
    h.thing("cu_liv_sofa_a", "seat", -1.4, -1.4, F + 0.54, 90.0, height=0.54)
    h.thing("cu_liv_sofa_b", "seat", -1.4, -0.6, F + 0.54, 90.0, height=0.54)
    h.spot("cu_sofa", "seat", -0.9, -1.0, F, 90.0)
    # --- the right ledge: a low bookshelf with a deep top under the slope
    h.kp(kit.bookshelf, 1.45, -1.1, F, 270.0, w=1.3, h=0.85, levels=3, topic="local" if A else "kids", seed=44 if A else 45)
    p = h.piece(F, "ledge_wedge", "floor")
    _wedge(p, 1, -1.75, -0.45, wl, 1.45, 0.85, "CT_Wood", "CT_WoodLight", core=False)
    p.done()
    h.thing("cu_liv_shelf", "shelf", 1.3, -1.1, F + 0.55, 270.0, topic="local" if A else "kids")
    h.kp(kit.plant, 1.8, -0.7, F + 0.85, 0.0, kind="fern", pot="CT_PlasterYellow" if A else "CT_PlasterRed", h=0.4, seed=11)
    h.kp(kit.radio, 1.85, -1.4, F + 0.85, 270.0)
    h.thing("cu_liv_radio", "machine", 1.85, -1.4, F + 1.1, 270.0, what="radio")
    p = h.piece(F, "ledge_photos")
    for k, (uu, vv, tn) in enumerate(((1.62, -0.85, 6.0), (1.7, -1.7, -8.0), (2.0, -1.25, 3.0))):
        _frame(p, uu, vv, 0.85, w=0.14, h=0.19, turn=90 + tn)
    p.done()
    h.thing("cu_liv_photos", "board", 1.7, -0.95, F + 1.05, 270.0, topic="photos")
    # --- the kitchen along the right wall, its worktop reaching the slope
    ku = h.kp(kit.kitchen_unit, 1.48, 0.6, F, 270.0, modules="cupboard,sink,stove", wall_cupboards=False)
    p = h.piece(F, "worktop_wedge", "floor")
    _wedge(p, 1, -0.3, 1.5, wl, 1.48, 0.896, "CT_PlasterGrey", "CT_PlasterGrey", core=False)
    p.done()
    h.kp(kit.teapot, 1.9, 0.2, F + 0.9, 90.0)
    h.kp(kit.cup, 1.7, 0.45, F + 0.9, 0.0)
    h.kp(kit.plant, 2.0, 0.8, F + 0.9, 0.0, kind="cactus", pot="CT_PlasterRed", h=0.3, seed=21)
    h.kp(kit.plant, 1.9, 1.38, F + 0.9, 0.0, kind="fern", pot="CT_PlasterYellow", h=0.3, seed=22)
    h.thing("cu_liv_stove", "machine", 1.2, 0.0, F + 0.95, 270.0, what="stove")
    h.thing("cu_liv_sink", "machine", 1.2, 0.6, F + 0.95, 270.0, what="sink")
    # --- the left nook: the fridge with the household's notes; the middle of the left wall belongs to the household
    h.kp(kit.kitchen_unit, -1.48, 2.0, F, 90.0, modules="fridge")
    # the notes hang on the fridge's side that faces the room (its front faces the core, 0.16 m away)
    h.kp(kit.poster, -1.02, 1.705, F, 0.0, name="notice", w=0.14, zc=1.42, seed=1)
    h.kp(kit.poster, -1.27, 1.705, F, 0.0, name="notice", w=0.17, zc=1.25, seed=2)
    h.thing("cu_liv_fridge", "board", -1.15, 1.67, F + 1.3, 0.0, topic="fridge")
    if A:                                   # Gennady's arcade cabinet in the corner of the wall
        h.kp(kit.arcade, -1.05, 0.45, F, 90.0, mat="CT_PlasterBlue", seed=3)
        h.thing("cu_liv_play", "machine", -1.05, 0.45, F + 1.1, 90.0, what="arcade")
        h.kp(kit.bookshelf, -1.45, 1.15, F, 90.0, w=0.7, h=0.95, levels=3, topic="sea", seed=46)
        h.thing("cu_liv_games", "shelf", -1.3, 1.15, F + 0.6, 90.0, topic="games")
    else:                                   # Mette's corner: a toy bin and an easel
        h.kp(kit.toy_bin, -1.12, 0.2, F, 90.0, mat="CT_PlasterRed", seed=4)
        h.thing("cu_liv_play", "board", -1.12, 0.2, F + 0.4, 90.0, topic="toys")
        h.kp(kit.easel, -1.1, 0.95, F, 90.0, canvas="painting_sea_calm", seed=5)
        h.thing("cu_liv_easel", "craft", -1.1, 0.95, F + 1.0, 90.0, what="easel")
    # --- the middle: a rug and the low table with a game of dominoes
    h.kp(kit.rug, 0.0, -1.05, F, 0.0, w=1.7, d=1.8, name="rug_2" if A else "rug", seed=7 if A else 8)   # r7: a loud cheap zigzag
    h.kp(kit.coffee_table, 0.0, -1.05, F, 90.0, w=1.0, d=0.55)
    p = h.piece(F, "dominoes")
    _dominoes(p, 0.0, -1.05, 0.42)
    p.done()
    h.thing("cu_liv_table", "play", 0.0, -1.05, F + 0.47, 90.0, what="dominoes")
    # --- the right nook: a palm, the light switch on the core's side
    h.kp(kit.plant, 1.05, 2.1, F, 0.0, kind="monstera", pot="CT_PlasterBlue" if A else "CT_PlasterGreen", h=1.2, seed=13)
    p = h.piece(F, "living_switch", "wall")
    p.box("CT_ConcreteWhite", CORE_U, CORE_U + 0.025, 1.78, 1.86, 1.2, 1.4)
    p.box("CT_Steel", CORE_U + 0.025, CORE_U + 0.035, 1.8, 1.84, 1.27, 1.33)
    p.done()
    h.thing("cu_liv_switch", "machine", CORE_U + 0.03, 1.82, F + 1.3, 90.0, what="switch", switch="room")
    _rlo(h, who, "liv_a", 0.0, -1.0, F + 1.95, 420, 6.5, "#FFD9A8")
    _rlo(h, who, "liv_b", 0.2, 0.9, F + 1.95, 360, 5.5, "#FFE0B0")
    h.spot("cu_window", "view", 0.0, -1.8, F, 0.0)
    h.spot("cu_kitchen", "work", 0.55, 0.3, F, 90.0)
    h.spot("cu_table", "seat", 0.0, -0.45, F, 180.0)


def _tip(B, fr, th, zb, who):
    A = who == "a"
    h = _House(B, fr, th, zb)
    F = F2
    wl = _half(F)
    _lift_door(B, fr, 0.0, CORE_V, zb + F)
    h.thing("lift_tip", "door", 0.0, CORE_V - 0.06, F + 1.1, 0.0, to="lift")
    h.kp(kit.wall_clock, 0.0, CORE_V, F, 0.0, zc=2.52, r=0.14, face="clock_2")
    h.thing("cu_tip_clock", "board", 0.0, CORE_V - 0.04, F + 2.52, 0.0, topic="clock")
    p = h.piece(F, "tip_switch", "wall")
    p.box("CT_ConcreteWhite", -0.64, -0.56, CORE_V - 0.025, CORE_V, 1.2, 1.4)       # on the core's face (the garden bench
    p.box("CT_Steel", -0.61, -0.59, CORE_V - 0.035, CORE_V - 0.025, 1.27, 1.33)     # fills the floor beside it)
    p.done()
    h.thing("cu_tip_switch", "machine", -0.6, CORE_V - 0.03, F + 1.3, 0.0, what="switch", switch="room")
    # --- the bed under the right skylight, its head at the back wall
    h.kp(kit.bed, 1.4, 1.3, F, 0.0, size="single", blanket="CT_PlasterYellow" if A else "CT_PlasterPink")
    h.thing("cu_tip_bed", "bed", 1.4, 1.3, F + 0.5, 0.0, rest="private", height=0.5)
    h.thing("cu_tip_sky", "board", 1.68, 0.0, 5.5, 270.0, topic="view")
    h.thing("cu_tip_sky_l", "board", -1.68, 0.0, 5.5, 90.0, topic="view")
    h.thing("cu_tip_view_floor", "board", 0.0, -VE + 0.03, F + 0.4, 180.0, topic="view")
    # --- the greenhouse bench along the left wall, under the left skylight
    p = h.piece(F, "garden_wedge", "floor")
    _wedge(p, -1, -1.7, 1.9, wl, 1.25, 0.5, "CT_Wood", "CT_WoodLight", upper=True)
    p.done(solid=True, top=0.5)
    p = h.piece(F, "garden_things")
    for k, vv in enumerate((-1.5, -0.95, -0.4)):
        _tray(p, -1.6, vv, 0.5, w=0.3, d=0.4, sprouts=5, seed=k + (0 if A else 5))
    _can(p, -1.5, 0.05, 0.5)
    _tin(p, -1.4, 0.5, 0.5, "CT_SteelRed" if A else "CT_Brass")
    _tin(p, -1.72, 0.52, 0.5, "CT_Steel")
    p.done()
    h.kp(kit.books_stack, -1.55, 0.9, F + 0.5, 90.0, n=2, seed=9)
    kinds = (("ficus", "CT_PlasterRed", 0.55), ("monstera", "CT_PlasterBlue", 0.5), ("fern", "CT_PlasterYellow", 0.4),
             ("cactus", "CT_PlasterRed", 0.3), ("palm", "CT_PlasterGreen", 0.6))
    for k, vv in enumerate((1.3, 1.78)):
        kind, pot, hh = kinds[(k + (0 if A else 2)) % len(kinds)]
        h.kp(kit.plant, -1.5, vv, F + 0.5, 0.0, kind=kind, pot=pot, h=hh, seed=30 + k)
    h.thing("cu_tip_trays", "board", -1.6, -0.95, F + 0.65, 90.0, topic="seedlings")
    h.thing("cu_tip_garden", "shelf", -1.55, 0.9, F + 0.65, 90.0, topic="garden")
    h.thing("cu_tip_can", "machine", -1.5, 0.05, F + 0.6, 90.0, what="watering")
    h.thing("cu_tip_seeds", "take", -1.4, 0.5, F + 0.6, 90.0, item="seeds")
    # --- the front: cushions on the floor under the low window, a low shelf on the right
    h.kp(kit.bean_bag, 0.0, -1.7, F, 0.0, mat="CT_PlasterYellow" if A else "CT_PlasterGreen")
    h.thing("cu_tip_beanbag", "seat", 0.0, -1.7, F + 0.4, 0.0, height=0.4)
    for sg in (-1, 1):
        h.kp(kit.zabuton, sg * 0.85, -2.0, F, 0.0, mat="CT_PlasterRed" if A else "CT_PlasterBlue")
    h.thing("cu_tip_cushion_l", "seat", -0.85, -2.0, F + 0.07, 0.0, height=0.07)
    h.thing("cu_tip_cushion_r", "seat", 0.85, -2.0, F + 0.07, 0.0, height=0.07)
    p = h.piece(F, "tip_shelf", "floor")
    _wedge(p, 1, -2.2, -0.55, wl, 1.3, 0.55, "CT_Wood", "CT_WoodLight", upper=True)
    p.done(solid=True, top=0.55)
    h.kp(kit.books_stack, 1.55, -1.7, F + 0.55, 0.0, n=4, seed=15)
    h.kp(kit.books_stack, 1.7, -1.1, F + 0.55, 90.0, n=3, seed=16)
    if A:
        h.kp(kit.globe, 1.6, -0.8, F + 0.55, 0.0)
    else:
        h.kp(kit.vase, 1.6, -0.8, F + 0.55, 0.0, seed=2)
    h.thing("cu_tip_shelf", "shelf", 1.6, -1.4, F + 0.7, 270.0, topic="sun" if A else "kids")
    _rlo(h, who, "tip", 0.0, 0.0, F + 2.3, 380, 6.0, "#FFE4B8")
    h.spot("cu_tip_beanbag_spot", "seat", 0.0, -1.7, F, 0.0)
    h.spot("cu_tip_plants", "work", -0.85, 0.3, F, 270.0)


# ================================================================================================ the deep cube (P-T2H1)
# The Dubovik family's cube as a home of three levels (DEEP). The street room in the pillar's foot keeps its coats and
# shoes; a steep open stair climbs its back wall and turns into a dark mouth in the pillar (the stair goes on up the
# pillar: the door things stair_g / stair_living link it to the hatch in the living floor). Over the pillar:
#   living level (floor DF1 over the cube's lowest edge: 2.7 m of floor widening to 6.7 m, walls leaning OUT): the window
#     bench, the sofa built into the left slope, the kitchen along the right one, a steep open flight (FL_*) up to
#   the bedroom level (DF2: 6.5 m of floor under walls leaning IN): the parents' low bed and Mette's under the right slope,
#     Mette's greenhouse bench under the left skylight, the stairwell's balustrade, a ladder up to
#   the nook (DF3, a loft over the back half, LOFT_V..VE): a mattress under the glass strip of the ridge (DEEP_SKY), the
#     night books, Ananya's little telescope, Mette's tin chest, pots. Its 1.3 m of headroom is for lying and sitting: the
#     hero reaches its things from the bedroom floor below the loft's edge (reach_audit: up to 2.9 m over the floor).
DEEP_SKY = [(-2.0, -0.2, 1.7, 3.7), (0.5, 2.2, 4.1, 4.95)]     # (v0, v1, b0, b1) on both upper slopes (b along the slope)
DF1, DF2, DF3 = 1.8, 3.95, 5.92      # floors over the cube's lowest edge: living, bedrooms, nook
DSLAB, LSLAB = 0.15, 0.12            # the slab under the bedrooms, the loft's
LOFT_V = 0.4                         # the loft's front edge (it runs back to the end wall)
FL_U = (-1.32, -0.55)                # the living level's flight: across u, its foot (first riser) at v FL_V, climbing to -v
FL_V, FL_N, FL_G = 1.75, 10, 0.24
FL_R = (DF2 - DF1) / FL_N
HOLE = (-1.52, -0.36, FL_V - (FL_N - 1) * FL_G, FL_V + 0.25)  # the stairwell in the bedroom floor (u0, u1, v0, v1): wider than the
#                                                         flight, its rim and balustrade clear of the treads' headroom
PY_MOUTH = (0.7, 1.75)               # the street room's stair: band v 0.7 .. LOBBY v1, its mouth's sill in the right wall
PY_G, PY_R, PY_N = 0.24, 0.25, 7


def _slab_holed(m, mat_top, mat_bot, rim, Ut, Ub, v0, v1, hole, z0, z1):
    """A slab between the cube's leaning walls (top face half width Ut, bottom Ub: both meet the lining) from v0 to v1
    with a rectangular hole (u0, u1, hv0, hv1) lined by its rim faces."""
    hu0, hu1, hv0, hv1 = hole

    def quads(U, z, n):
        for (a0, a1, b0, b1) in ((-U, U, v0, hv0), (-U, U, hv1, v1), (-U, hu0, hv0, hv1), (hu1, U, hv0, hv1)):
            if a1 - a0 > 1e-3 and b1 - b0 > 1e-3:
                face_to(m, mat_top if n > 0 else mat_bot, [(a0, b0, z), (a1, b0, z), (a1, b1, z), (a0, b1, z)], n=(0.0, 0.0, n))
    quads(Ut, z1, 1.0)
    quads(Ub, z0, -1.0)
    ctr = ((hu0 + hu1) / 2, (hv0 + hv1) / 2, (z0 + z1) / 2)
    for (a, b) in (((hu0, hv0), (hu1, hv0)), ((hu1, hv0), (hu1, hv1)), ((hu1, hv1), (hu0, hv1)), ((hu0, hv1), (hu0, hv0))):
        face_to(m, rim, [(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)], toward=ctr)


def _tread(m, u0, u1, va, vb, z, t=0.05, ch=0.08):
    """An open stair tread across u0..u1 from va to vb, its top at z: the front and back edges chamfered (sloped faces:
    reach_audit counts only near-vertical faces as walls, and a square edge two treads up would read as one)."""
    prof = [(va, z), (vb, z), (vb - ch, z - t), (va + ch, z - t)]       # (v, z) round the section
    for k in range(4):
        (a, za), (b, zb_) = prof[k], prof[(k + 1) % 4]
        q = [(u0, a, za), (u1, a, za), (u1, b, zb_), (u0, b, zb_)]
        ctr = (0.5 * (u0 + u1), 0.5 * (va + vb), z - t / 2)
        face_to(m, "CT_Wood", q, toward=(ctr[0], (a + b) - ctr[1], (za + zb_) - ctr[2]))
    for uu, nx in ((u0, -1.0), (u1, 1.0)):
        face_to(m, "CT_Wood", [(uu, v, zz) for v, zz in prof], n=(nx, 0.0, 0.0))


def _deep_shell(B, fr, zb):
    """The lining of the deep cube: the four sloping walls (the upper ones with the skylight and the ridge glass), the
    two ends, the living floor, the bedroom slab with its stairwell and the loft; single-sided, facing in."""
    lm = Mesh()
    zc = zb + H
    L = HI * math.sqrt(2)
    s_f1 = (DF1 - K) / S2
    for sgn in (-1, 1):
        P = lambda s, v, sg=sgn: (sg * s * S2, v, zb + K + s * S2)
        face_to(lm, "CT_WoodLight", [P(s_f1, -VE), P(L, -VE), P(L, VE), P(s_f1, VE)], n=(-sgn * S2, 0.0, S2))
        Q = lambda s, v, sg=sgn: (sg * (HI - s * S2), v, zc + s * S2)
        ss = [0.0] + sorted(set(x for (_, _, b0, b1) in DEEP_SKY for x in (b0 - WALL, b1 - WALL))) + [L]
        vs = [-VE] + sorted(set(x for (v0, v1, _, _) in DEEP_SKY for x in (v0, v1))) + [VE]
        for i in range(len(ss) - 1):
            for j in range(len(vs) - 1):
                cs, cv = (ss[i] + ss[i + 1]) / 2, (vs[j] + vs[j + 1]) / 2
                if any(b0 - WALL < cs < b1 - WALL and v0 < cv < v1 for (v0, v1, b0, b1) in DEEP_SKY):
                    continue
                face_to(lm, "CT_Interior", [Q(ss[i], vs[j]), Q(ss[i + 1], vs[j]), Q(ss[i + 1], vs[j + 1]), Q(ss[i], vs[j + 1])],
                        n=(-sgn * S2, 0.0, -S2))
    s = 1.2

    def tris(h):
        return {"R": [(s, -s), (h, 0), (s, s)], "TR": [(s, s), (h, 0), (0, h)], "T": [(s, s), (0, h), (-s, s)],
                "TL": [(-s, s), (0, h), (-h, 0)], "L": [(-s, s), (-h, 0), (-s, -s)], "BL": [(-s, -s), (-h, 0), (0, -h)],
                "B": [(-s, -s), (0, -h), (s, -s)], "BR": [(s, -s), (0, -h), (h, 0)]}
    tin, tout = tris(HI), tris(H)
    for front in (True, False):
        vv = -VE if front else VE
        n = (0.0, 1.0, 0.0) if front else (0.0, -1.0, 0.0)
        for name, tri in tin.items():
            pts = [(p[0], vv, zc + p[1]) for p in tri]
            if front and name in ("T", "L", "R"):
                hole = shrink([(p[0], vv, zc + p[1]) for p in tout[name]], 0.6)
                for k in range(3):
                    face_to(lm, "CT_Interior", [pts[k], pts[(k + 1) % 3], hole[(k + 1) % 3], hole[k]], n=n)
            else:
                face_to(lm, "CT_Interior", pts, n=n)
    # the bedroom slab with the stairwell, the loft (the nook's floor; its underside is the bedroom's ceiling at the back)
    _slab_holed(lm, "CT_WoodLight", "CT_Interior", "CT_Wood", _half(DF2), _half(DF2 - DSLAB), -VE, VE, HOLE,
                zb + DF2 - DSLAB, zb + DF2)
    Ut, Ub = _half(DF3), _half(DF3 - LSLAB)
    za, zt = zb + DF3 - LSLAB, zb + DF3
    face_to(lm, "CT_Wood", [(-Ut, LOFT_V, zt), (Ut, LOFT_V, zt), (Ut, VE, zt), (-Ut, VE, zt)], n=(0.0, 0.0, 1.0))
    face_to(lm, "CT_WoodLight", [(-Ub, LOFT_V, za), (Ub, LOFT_V, za), (Ub, VE, za), (-Ub, VE, za)], n=(0.0, 0.0, -1.0))
    face_to(lm, "CT_Wood", [(-Ub, LOFT_V, za), (Ub, LOFT_V, za), (Ut, LOFT_V, zt), (-Ut, LOFT_V, zt)], n=(0.0, -1.0, 0.0))
    # the steep flight from the living level to the bedrooms: open timber treads (walked on: the shell)
    u0, u1 = FL_U
    for k in range(1, FL_N):
        zt_ = zb + DF1 + k * FL_R
        va, vb = FL_V - k * FL_G, FL_V - (k - 1) * FL_G
        _tread(lm, u0, u1, va, vb, zt_)
    # the balustrade round the stairwell on the bedroom floor (solid: nobody walks into the hole)
    hu0, hu1, hv0, hv1 = HOLE
    zf = zb + DF2
    box(lm, "CT_Wood", hu1, hu1 + 0.04, hv0, hv1 + 0.04, zf, zf + 0.92, faces="xXyYZ")
    box(lm, "CT_Wood", hu0, hu1, hv1, hv1 + 0.04, zf, zf + 0.92, faces="yYZ")
    box(lm, "CT_Wood", hu0 - 0.04, hu0, hv0, hv1 + 0.04, zf, zf + 0.92, faces="xXyYZ")
    B.m.extend(fr.apply(lm))
    # the living floor
    h1 = _half(DF1)
    poly = [fr((x, y, 0.0))[:2] for x, y in ((-h1, -VE), (h1, -VE), (h1, VE), (-h1, VE))]
    prism(B.m, "CT_Wood", poly, zb + DF1 - 0.4, zb + DF1, top=True, bottom=False, side_mat="CT_Concrete")
    # detail: the flight's stringers and handrail, the balustrade's cap
    dm = Mesh()
    zf1 = zb + DF1
    for uu in (u0 - 0.04, u1):
        a, b = (FL_V + 0.03, zf1 + FL_R - 0.25), (FL_V - (FL_N - 1) * FL_G, zf1 + (FL_N - 1) * FL_R - 0.25)
        pts = [(uu, a[0], a[1]), (uu, b[0], b[1]), (uu, b[0], b[1] + 0.25), (uu, a[0], a[1] + 0.25)]
        for side_, off in ((-1.0, 0.0), (1.0, 0.04)):
            face_to(dm, "CT_Wood", [(p[0] + off, p[1], p[2]) for p in pts], n=(side_, 0.0, 0.0))
    rail = [(u1 + 0.02, FL_V + 0.1, zf1 + 0.95), (u1 + 0.02, FL_V - (FL_N - 1) * FL_G, zf1 + (FL_N - 1) * FL_R + 0.95)]
    q = kit._P(B, 0.0, 0.0, 0.0, 0.0, "flight_rail")       # world-frame piece: rods take world points
    q.kind = "prop"
    w0, w1 = fr(rail[0]), fr(rail[1])
    q.rod(kit.STEEL, w0, w1, 0.035, 6, caps=True)
    q.rod(kit.STEEL, fr((u1 + 0.02, FL_V + 0.1, zf1)), w0, 0.035, 6)
    q.done()
    for (a0, a1, b0, b1) in ((hu1, hu1 + 0.04, hv0, hv1 + 0.04), (hu0, hu1, hv1, hv1 + 0.04), (hu0 - 0.04, hu0, hv0, hv1 + 0.04)):
        box(dm, "CT_WoodLight", a0 - 0.02, a1 + 0.02, b0 - 0.02, b1 + 0.02, zf + 0.92, zf + 0.96)
    B.detail.extend(fr.apply(dm))


def _deep_house(B, fr, th, zb):
    """The deep cube (see the section comment above)."""
    global _IN_DEEP
    _IN_DEEP = True
    _deep_shell(B, fr, zb)
    _lobby_shell(B, fr, stair=True)
    _deep_street(B, fr, th)
    _deep_living(B, fr, th, zb)
    _deep_bedroom(B, fr, th, zb)
    _deep_nook(B, fr, th, zb)
    _homes3_deep(B, fr, th, zb)
    _r7_deep(B, fr, th, zb)
    _IN_DEEP = False


def _deep_street(B, fr, th):
    """The street room with the steep stair up its back wall into the pillar."""
    h = _House(B, fr, th, 0.0)
    u0, u1, v0, v1, zc = LOBBY
    vm, zm = PY_MOUTH
    # the flight: open treads climbing +u along the back wall to the mouth, one more inside it, then the dark
    lm = Mesh()
    uf = u1 - PY_N * PY_G
    for k in range(1, PY_N + 2):
        a, b = uf + (k - 1) * PY_G, (uf + k * PY_G if k <= PY_N else 1.36)
        box(lm, "CT_Wood", a - (0.0 if k == 1 else 0.03), b, vm, v1, k * PY_R - 0.05, k * PY_R)
    # the dark pocket behind the mouth (the stair goes on up inside the pillar)
    face_to(lm, "CT_ConcreteDark", [(1.36, vm, zm), (1.36, v1, zm), (1.36, v1, zc), (1.36, vm, zc)], n=(-1.0, 0.0, 0.0))
    face_to(lm, "CT_ConcreteDark", [(u1, vm, zm), (1.36, vm, zm), (1.36, vm, zc), (u1, vm, zc)], n=(0.0, 1.0, 0.0))
    face_to(lm, "CT_ConcreteDark", [(u1, v1, zm), (1.36, v1, zm), (1.36, v1, zc), (u1, v1, zc)], n=(0.0, -1.0, 0.0))
    face_to(lm, "CT_ConcreteDark", [(u1, vm, zm), (u1, v1, zm), (1.36, v1, zm), (1.36, vm, zm)], n=(0.0, 0.0, 1.0))
    B.m.extend(fr.apply(lm))
    p = h.piece(0.0, "street_flight")                 # the stringer on the room side and a rope rail on the wall
    p.face("CT_Wood", [(uf, vm, 0.0), (u1, vm, PY_N * PY_R - 0.25), (u1, vm, PY_N * PY_R), (uf, vm, 0.25)][::-1])
    p.face("CT_Wood", [(uf, vm - 0.04, 0.0), (u1, vm - 0.04, PY_N * PY_R - 0.25), (u1, vm - 0.04, PY_N * PY_R), (uf, vm - 0.04, 0.25)])
    p.rod("CT_Leather", (uf, v1 - 0.06, 0.95), (u1, v1 - 0.06, PY_N * PY_R + 0.95), 0.03, 6, caps=True)
    p.done()
    h.thing("stair_g", "door", 0.1, 1.0, 1.1, 0.0, to="stair_living")
    # the switch on the doorway wall, the clock over the stair's foot, the slate over the shoes
    p = h.piece(0.0, "hall_switch", "wall")
    p.box("CT_ConcreteWhite", -0.89, -0.81, v0, v0 + 0.025, 1.2, 1.4)
    p.box("CT_Steel", -0.86, -0.84, v0 + 0.025, v0 + 0.035, 1.27, 1.33)
    p.done()
    h.thing("cu_hall_switch", "machine", -0.85, v0 + 0.03, 1.3, 180.0, what="switch", switch="room")
    h.kp(kit.wall_clock, -0.85, v1, 0.0, 0.0, zc=2.15, r=0.15, face="clock_1")
    h.thing("cu_hall_clock", "board", -0.85, v1 - 0.04, 2.15, 0.0, topic="clock")
    h.kp(kit.shoe_rack, u0, 0.35, 0.0, 90.0, w=0.8, rows=3, seed=6)
    h.thing("cu_hall_shoes", "board", u0 + 0.2, 0.35, 0.6, 90.0, topic="shoes")
    h.kp(kit.notice_board, u0, 0.35, 0.0, 90.0, w=0.42, zc=1.6, seed=62)
    h.thing("cu_hall_note", "board", u0 + 0.04, 0.35, 1.6, 90.0, topic="note")
    h.kp(kit.hat_stand, -0.9, 1.05, 0.0, 0.0)
    h.thing("cu_hall_hooks", "board", -0.9, 1.05, 1.3, 0.0, topic="hooks")
    h.kp(kit.bench, u1 - 0.27, 0.42, 0.0, 270.0, w=0.5, kind="park")      # 2026-12-22: its back was in the wall
    h.thing("cu_hall_bench", "seat", u1 - 0.22, 0.42, 0.45, 270.0, height=0.45)
    h.kp(kit.mirror, u1, 0.42, 0.0, 270.0, zc=1.5, w=0.45, h=0.8)
    h.thing("cu_hall_mirror", "board", u1 - 0.03, 0.42, 1.5, 270.0, topic="mirror")
    h.kp(h3.pot_plant, 0.92, 0.06, 0.0, 0.0, pot="CT_PlasterYellow", kind="geranium", seed=3)   # 2026-12-22: a pot by the door (the fern blocked it)
    h.thing("cu_hall_plant", "board", 0.92, 0.06, 0.6, 270.0, topic="hall_plant")
    p = h.piece(0.0, "under_stair")                  # Thibault's bucket and Mette's scooter under the high treads
    p.cyl("CT_SteelWhite", 0.55, 1.0, 0.0, 0.32, 0.16, 10, r1=0.18, top=False)
    p.cyl("CT_ConcreteDark", 0.55, 1.0, 0.25, 0.26, 0.165, 10)
    p.rod("CT_Steel", (0.39, 1.0, 0.3), (0.55, 1.0, 0.42), 0.008, 3)
    p.rod("CT_Steel", (0.55, 1.0, 0.42), (0.71, 1.0, 0.3), 0.008, 3)
    p.box("CT_PlasterRed", 0.82, 1.12, 0.92, 1.04, 0.06, 0.09)
    p.rod("CT_Steel", (0.84, 0.98, 0.09), (0.84, 0.98, 0.85), 0.02, 4)
    p.rod("CT_Rubber", (0.84, 0.86, 0.85), (0.84, 1.1, 0.85), 0.025, 4)
    for uu in (0.84, 1.1):
        p.cyl("CT_Rubber", uu, 0.98, 0.0, 0.06, 0.05, 8)
    p.done()
    _rl(h, "hall", -0.3, 0.35, 2.35, 240, 3.6, "#FFD9A8")
    h.spot("cu_hall", "stand", 0.0, 0.35, 0.0, 180.0)


def _cube_room(h, umax, v0=-VE, v1=VE):
    """A test (x, y) -> bool in the world: inside the cube's room |u| < umax, v0 < v < v1."""
    a = math.radians(h.a)
    c, s = math.cos(a), math.sin(a)

    def test(x, y, margin=0.0):
        dx, dy = x - h.ox, y - h.oy
        u, v = dx * c + dy * s, -dx * s + dy * c
        return abs(u) < umax - margin and v0 + margin < v < v1 - margin
    return test


def _deep_living(B, fr, th, zb):
    h = _House(B, fr, th, zb)
    F = DF1
    wl = _half(F)
    fab = ("CT_PlasterBlue", "CT_PlasterYellow", "CT_Leather") if STORY == "dubovik" else ("CT_ShipNavy", "CT_Paper", "CT_PlasterRed")
    # --- the window bench across the front end, Thibault's binoculars on it (the starlings come over the deck at dusk)
    p = h.piece(F, "window_bench", "floor")
    p.box("CT_Wood", -1.3, 1.3, -VE, -1.93, 0.0, 0.42)
    p.cushion(fab[0], -1.27, -0.04, -VE + 0.03, -1.96, 0.42, 0.52)
    p.cushion(fab[1], 0.04, 1.27, -VE + 0.03, -1.96, 0.42, 0.52)
    p.core(-1.25, 1.25, -VE + 0.02, -1.95, 0.0, 0.41)
    p.done(solid=True, top=0.52)
    h.thing("cu_liv_window_seat", "seat", 0.45, -2.15, F + 0.52, 0.0, height=0.52)
    if STORY == "berzins":                # Isla's old wooden metronome on the window bench
        p = h.piece(F, "metronome")
        p.hexa(kit.WOOD, [(-0.83, -2.2, 0.52), (-0.67, -2.2, 0.52), (-0.67, -2.06, 0.52), (-0.83, -2.06, 0.52)],
               [(-0.77, -2.15, 0.74), (-0.73, -2.15, 0.74), (-0.73, -2.11, 0.74), (-0.77, -2.11, 0.74)])
        p.rod(kit.STEEL, (-0.75, -2.215, 0.56), (-0.72, -2.215, 0.73), 0.006, 3)
        p.box(kit.BRASS, -0.735, -0.715, -2.225, -2.205, 0.66, 0.68)
        p.done()
        h.thing("cu_b_metronome", "board", -0.75, -2.12, F + 0.62, 180.0)
    else:
        p = h.piece(F, "binoculars")
        for du in (-0.04, 0.04):
            p.rod("CT_ConcreteDark", (-0.75 + du, -2.2, 0.565), (-0.75 + du, -2.06, 0.565), 0.034, 8, caps=True)
        p.box("CT_Steel", -0.77, -0.73, -2.16, -2.1, 0.55, 0.585)
        p.rod("CT_Leather", (-0.79, -2.12, 0.53), (-0.6, -2.0, 0.525), 0.01, 3)
        p.done()
        h.thing("cu_d_binoculars", "take", -0.75, -2.12, F + 0.6, 180.0)
    h.thing("cu_liv_view_front", "board", -0.75, -VE + 0.03, F + 1.4, 180.0, topic="view")
    h.thing("cu_liv_view_back", "board", -0.3, VE - 0.03, F + 1.5, 0.0, topic="view")
    hk.window_latch(B, _i("cu_d_window"), h.xy(0.0, -VE), z=zb + F, room=_cube_room(h, 1.2))
    # --- the left slope: a sofa built into it, bolsters against the slope
    p = h.piece(F, "sofa_wedge", "floor")
    _wedge(p, -1, -1.8, -0.42, wl, 1.0, 0.42, "CT_Wood", "CT_Wood")
    for k, (va, vb) in enumerate(((-1.78, -1.12), (-1.09, -0.44))):
        p.cushion(fab[0], -1.7, -1.03, va, vb, 0.42, 0.54)
        bot = [(-1.7, va, 0.54), (-1.47, va, 0.54), (-1.47, vb, 0.54), (-1.7, vb, 0.54)]
        top = [(-2.12, va, 0.96), (-1.89, va, 0.96), (-1.89, vb, 0.96), (-2.12, vb, 0.96)]
        p.hexa(fab[2] if k == 0 else fab[1], bot, top)
    p.done(solid=True, top=0.54)
    h.thing("cu_liv_sofa_a", "seat", -1.3, -1.4, F + 0.54, 90.0, height=0.54)
    h.thing("cu_liv_sofa_b", "seat", -1.3, -0.75, F + 0.54, 90.0, height=0.54)
    # --- the middle: a rug (the room is the family's floor: no table); the game of dominoes lies on the window bench
    h.kp(kit.rug, -0.1, -1.05, F, 0.0, w=1.4, d=1.5, name="rug_3" if STORY == "dubovik" else "rug_1", seed=8)   # r7: a rag rug / grandma's
    if STORY == "berzins":                # the choir's scores spread on the bench, a pencil across them
        p = h.piece(F, "scores")
        for k, (uu, vv, mat) in enumerate(((-0.3, -2.18, "CT_Paper"), (-0.05, -2.14, "CT_Paper"), (0.1, -2.2, "CT_PlasterBlue"))):
            p.box(mat, uu - 0.1, uu + 0.1, vv - 0.14, vv + 0.14, 0.52 + 0.004 * k, 0.526 + 0.004 * k)
        p.rod("CT_PlasterYellow", (-0.2, -2.25, 0.54), (-0.08, -2.1, 0.54), 0.005, 4)
        p.done()
        h.thing("cu_b_scores", "board", -0.15, -2.12, F + 0.58, 180.0)
    else:
        p = h.piece(F, "dominoes")
        p.box(kit.WOOD, -0.42, 0.08, -2.3, -2.0, 0.52, 0.535)
        _dominoes(p, -0.15, -2.22, 0.535)
        p.done()
        h.thing("cu_liv_table", "play", -0.15, -2.12, F + 0.58, 180.0, what="dominoes")
    # --- the right slope, front: a low bookshelf with a deep top: the radio, Ananya's record player, the photos
    h.kp(kit.bookshelf, 1.33, -1.1, F, 270.0, w=1.3, h=0.85, levels=3, topic="kids", seed=45)
    p = h.piece(F, "ledge_wedge", "floor")
    _wedge(p, 1, -1.75, -0.45, wl, 1.33, 0.85, "CT_Wood", "CT_WoodLight", core=False)
    p.done()
    h.thing("cu_liv_shelf", "shelf", 1.15, -1.1, F + 0.5, 270.0, topic="kids")
    h.kp(kit.radio, 1.6, -1.5, F + 0.85, 270.0)
    h.thing("cu_d_radio", "machine", 1.45, -1.5, F + 1.05, 270.0, what="radio")
    h.kp(kit.record_player, 1.6, -0.8, F + 0.85, 270.0)
    h.thing("cu_d_records", "machine", 1.45, -0.8, F + 1.0, 270.0, what="record_player")
    p = h.piece(F, "ledge_photos")
    for (uu, vv, tn) in ((1.95, -1.15, 4.0), (2.05, -0.62, -7.0)):
        _frame(p, uu, vv, 0.85, w=0.14, h=0.19, turn=90 + tn)
    p.done()
    h.thing("cu_liv_photos", "board", 1.7, -1.15, F + 1.05, 270.0, topic="photos")
    # --- the right slope, back: the kitchen (its worktop reaching the slope), the fridge at the back
    mods = "fridge,sink,stove,cupboard"
    kx, ky = h.xy(1.33, 0.95)
    kyaw = h.a + 270.0
    kit.kitchen_unit(B, kx, ky, zb + F, kyaw, modules=mods, wall_cupboards=False)
    p = h.piece(F, "worktop_wedge", "floor")
    wt = ("CT_WoodLight", "CT_Wood") if STORY == "dubovik" else ("CT_ShipNavy", "CT_TileWhite")    # r7: a scrubbed board / grandma's tiles
    _wedge(p, 1, -0.25, 1.55, wl, 1.33, 0.896, wt[0], wt[1], core=False)
    p.done()
    hk.kettle(B, _i("cu_d_kettle"), kx, ky, kyaw, zb + F, modules=mods)
    hk.cupboard_thing(B, _i("cu_d_cupboard"), kx, ky, kyaw, zb + F, modules=mods, k=3)
    hk.tap_thing(B, _i("cu_d_tap"), *hk._local(kx, ky, kyaw, -0.3, 0.0), kyaw, zb + F)
    hk.note_left(B, _i("cu_d_note"), *h.xy(1.25, 0.1), zb + F + 0.9, h.a + 270.0)
    h.kp(kit.cup, 1.75, 0.35, F + 0.9, 0.0)
    h.kp(kit.cup, 1.85, 0.5, F + 0.9, 30.0)
    h.kp(kit.plant, 2.0, 0.95, F + 0.9, 0.0, kind="cactus", pot="CT_PlasterRed", h=0.3, seed=21)
    h.kp(kit.plant, 1.9, 1.38, F + 0.9, 0.0, kind="fern", pot="CT_PlasterYellow", h=0.3, seed=22)
    h.kp(kit.poster, 0.71, 1.7, F, 270.0, name="paper_drawing", w=0.2, zc=1.35, seed=3)
    h.kp(kit.poster, 0.71, 2.0, F, 270.0, name="notice", w=0.15, zc=1.2, seed=2)
    h.thing("cu_liv_fridge", "board", 0.64, 1.85, F + 1.3, 270.0, topic="fridge")
    # --- the stairs: the hatch of the pillar's stair at the back, the flight up to the bedrooms on the left
    p = h.piece(F, "hatch")
    p.box("CT_Wood", -0.05, 0.55, 1.75, 2.3, 0.0, 0.015, f="xXyYZ")
    for vv in (1.93, 2.12):
        p.box("CT_ConcreteDark", -0.04, 0.54, vv - 0.004, vv + 0.004, 0.015, 0.017, f="Z")
    p.tube(kit.BRASS, [(0.2, 1.84, 0.018), (0.25, 1.81, 0.018), (0.3, 1.84, 0.018)], 0.012, 3)
    p.rod(kit.STEEL, (0.6, 1.78, 0.0), (0.6, 1.78, 0.95), 0.035, 6)
    p.rod(kit.STEEL, (0.6, 2.28, 0.0), (0.6, 2.28, 0.95), 0.035, 6)
    p.rod(kit.STEEL, (0.6, 1.78, 0.95), (0.6, 2.28, 0.95), 0.035, 6, caps=True)
    p.done()
    h.thing("stair_living", "door", 0.25, 2.25, F + 0.9, 0.0, to="stair_g")
    p = h.piece(F, "stair_post")
    p.box("CT_Wood", -0.58, -0.52, 2.17, 2.23, 0.0, 1.25)
    p.done()
    hk.switch(B, _i("cu_liv_switch"), *h.xy(-0.52, 2.2), h.a + 90.0, z=zb + F, zc=1.15)
    p = h.piece(F, "under_stair", "floor")              # a cupboard under the flight's high end: Thibault's tackle
    p.box("CT_WoodLight", -1.25, -0.65, -0.35, 0.2, 0.0, 1.2, f="xXyYZ")
    for (va, vb) in ((-0.32, -0.08), (-0.06, 0.17)):
        p.box("CT_Wood", -0.65, -0.638, va, vb, 0.06, 1.14, f="XyYZz")
        p.cyl(kit.BRASS, -0.63, vb - 0.04 if va < 0 else va + 0.04, 0.6, 0.62, 0.012, 5)
    p.core(-1.23, -0.67, -0.33, 0.18, 0.0, 1.18)
    p.done(solid=True, top=1.2)
    h.thing("cu_d_understair", "board", -0.55, -0.08, F + 0.7, 90.0, topic="understair")
    if STORY == "berzins":                # Isla's music stand mid-room (clear of the flight), a score on it
        p = h.piece(F, "music_stand")
        for k in range(3):
            a = 2 * math.pi * k / 3
            p.rod(kit.STEEL, (-0.2 + 0.18 * math.cos(a), 0.3 + 0.18 * math.sin(a), 0.0), (-0.2, 0.3, 0.35), 0.008, 3)
        p.rod(kit.STEEL, (-0.2, 0.3, 0.35), (-0.2, 0.3, 1.08), 0.01, 4)
        desk = [(-0.2 + 0.13 * c, 0.3 + dv, 1.05 + dz) for (c, dv, dz) in ((-1.9, 0.0, 0.0), (1.9, 0.0, 0.0),
                                                                             (1.9, 0.12, 0.3), (-1.9, 0.12, 0.3))]
        p.face("CT_ConcreteDark", desk)
        p.face("CT_ConcreteDark", desk[::-1])
        p.face("CT_Paper", [(x, y - 0.006, z + 0.01) for (x, y, z) in desk][::-1])
        p.done()
        h.thing("cu_b_stand", "board", -0.2, 0.25, F + 1.15, 0.0)
    else:
        p = h.piece(F, "rods")                              # rods leaning on the slope beside the flight
        for k, vv in enumerate((0.7, 0.95, 1.2)):
            # 2026-12-22: lying along the timber slope (it leans out: wall at u = -(1.35 + z)), feet on the floor's edge
            p.rod(kit.WOODL if k % 2 else "CT_Plaster", (-1.3, vv, 0.012), (-2.6, vv + 0.08, 1.26), 0.012, 4)
            p.cyl("CT_Leather", -1.42, vv + 0.01, 0.1, 0.32, 0.02, 6)
        p.done(footprint=(-1.42, -1.24, 0.65, 1.35))          # their feet on the floor; the rest lies on the slope
    _rl(h, "liv_a", 0.0, -1.0, F + 1.8, 420, 6.0, "#FFD9A8")
    _rl(h, "liv_b", 0.1, 1.0, F + 1.8, 360, 5.5, "#FFE0B0")
    h.spot("cu_window", "view", 0.0, -1.6, F, 0.0)
    h.spot("cu_kitchen", "work", 0.15, 0.65, F, 90.0)
    h.spot("cu_table", "seat", 0.0, -1.5, F, 180.0)
    h.spot("cu_sofa", "seat", -0.8, -1.0, F, 90.0)


def _low_bed(p, u0, u1, v0, v1, quilt, pillows=2, head=1):
    """A low platform bed fitted under a slope (no headboard): a timber frame 0.25 high, a mattress, the quilt folded
    back from the head end (head=1: at v1, -1: at v0) and the pillows."""
    p.box("CT_Wood", u0, u1, v0, v1, 0.0, 0.25)
    p.core(u0 + 0.02, u1 - 0.02, v0 + 0.02, v1 - 0.02, 0.0, 0.24)
    p.cushion("CT_Paper", u0 + 0.03, u1 - 0.03, v0 + 0.03, v1 - 0.03, 0.25, 0.4, 0.01)
    L = v1 - v0
    qa, qb = (v0 + 0.02, v1 - 0.5) if head > 0 else (v0 + 0.5, v1 - 0.02)
    p.cushion(quilt, u0 + 0.01, u1 - 0.01, qa, qb, 0.27, 0.45, 0.012)
    W = (u1 - u0 - 0.16) / pillows
    for k in range(pillows):
        a = u0 + 0.08 + k * W
        pv = (v1 - 0.42, v1 - 0.08) if head > 0 else (v0 + 0.08, v0 + 0.42)
        p.cushion("CT_TileWhite", a + 0.02, a + W - 0.02, pv[0], pv[1], 0.4, 0.52, 0.02)
    return L


def _deep_bedroom(B, fr, th, zb):
    h = _House(B, fr, th, zb)
    F = DF2
    wl = _half(F)
    # --- Mette's greenhouse bench along the left slope under the skylight: trays, the can, the snail's jar, her notebook
    p = h.piece(F, "garden_wedge", "floor")
    _wedge(p, -1, -2.2, -0.5, wl, 1.3, 0.5, "CT_Wood", "CT_WoodLight", upper=True)
    p.done(solid=True, top=0.5)
    if STORY == "berzins":                # Isla's little keyboard and Marketa's school things on the bench
        p = h.piece(F, "keyboard")
        p.box("CT_ConcreteDark", -1.9, -1.5, -2.05, -1.25, 0.5, 0.56)
        p.box("CT_TileWhite", -1.66, -1.52, -2.02, -1.28, 0.56, 0.57)
        for k in range(10):
            vv = -2.0 + k * 0.07
            if k % 7 not in (2, 6):
                p.box("CT_ConcreteDark", -1.6, -1.53, vv + 0.045, vv + 0.075, 0.57, 0.585)
        p.box("CT_Paper", -2.05, -1.85, -1.1, -0.85, 0.5, 0.52)          # Marketa's exercise book
        p.box("CT_PlasterBlue", -2.06, -1.84, -1.11, -0.84, 0.5, 0.505)
        p.cyl("CT_PlasterRed", -1.6, -0.75, 0.5, 0.6, 0.035, 8)            # a mug of pencils
        p.done()
        for k, (vv, kind, pot) in enumerate(((-2.1, "fern", "CT_PlasterYellow"), (-0.55, "cactus", "CT_PlasterRed"))):
            h.kp(kit.plant, -2.0, vv, F + 0.5, 0.0, kind=kind, pot=pot, h=0.35, seed=40 + k)
        h.thing("cu_b_keys", "board", -1.55, -1.65, F + 0.65, 90.0)
        h.thing("cu_b_homework", "board", -1.55, -0.95, F + 0.6, 90.0)
    else:
        p = h.piece(F, "garden_things")
        for k, vv in enumerate((-1.95, -1.52)):
            _tray(p, -1.75, vv, 0.5, w=0.32, d=0.38, sprouts=5, seed=k + 5)
        _can(p, -1.62, -1.02, 0.5)
        p.box(kit.WOOD, -1.78, -1.42, -0.88, -0.6, 0.5, 0.52)                  # the snail's jar: a glass box on a board
        p.box("CT_Glass", -1.76, -1.44, -0.86, -0.62, 0.52, 0.74, f="xXyYZ")
        p.box("CT_ConcreteDark", -1.755, -1.445, -0.855, -0.625, 0.52, 0.56, f="Z")
        p.box("CT_Leaf", -1.7, -1.62, -0.8, -0.72, 0.56, 0.58)
        p.cyl("CT_PlasterPink", -1.53, -0.7, 0.56, 0.6, 0.025, 6)
        p.box("CT_Paper", -2.05, -1.85, -1.3, -1.12, 0.5, 0.52)                  # Mette's notebook, open
        p.box("CT_PlasterGreen", -2.06, -1.84, -1.31, -1.11, 0.5, 0.505)
        p.done()
        for k, (vv, kind, pot) in enumerate(((-2.1, "fern", "CT_PlasterYellow"), (-0.55, "cactus", "CT_PlasterRed"))):
            h.kp(kit.plant, -2.0, vv, F + 0.5, 0.0, kind=kind, pot=pot, h=0.35, seed=40 + k)
        h.thing("cu_tip_trays", "board", -1.6, -1.75, F + 0.65, 90.0, topic="seedlings")
        h.thing("cu_tip_can", "machine", -1.5, -1.04, F + 0.6, 90.0, what="watering")
        h.thing("cu_tip_garden", "shelf", -1.6, -1.38, F + 0.6, 90.0, topic="garden")
        h.thing("cu_d_snail", "board", -1.45, -0.74, F + 0.65, 90.0, topic="snail")
    h.thing("cu_tip_sky_l", "board", -1.68, -1.1, F + 1.6, 90.0, topic="view")
    # --- the right slope: the parents' low bed at the back, Mette's at the front under the skylight, a bedside table between
    p = h.piece(F, "parents_bed", "floor")
    _low_bed(p, 0.6, 2.15, 0.3, 2.33, "CT_PlasterGreen" if STORY == "berzins" else "CT_PlasterPink", pillows=2, head=1)
    p.done(solid=True, top=0.45)
    h.thing("cu_tip_bed", "bed", 1.2, 1.2, F + 0.45, 270.0, rest="private", height=0.45)
    p = h.piece(F, "mette_bed", "floor")
    _low_bed(p, 1.0, 1.9, -2.3, -0.45, "CT_PlasterYellow", pillows=1, head=1)
    p.box(kit.WOODL, 0.97, 1.0, -2.3, -0.45, 0.25, 0.55, f="xXyYZ")         # a low guard board on the room side
    p.done(solid=True, top=0.45)
    h.thing("cu_b_marketa_bed" if STORY == "berzins" else "cu_d_mette_bed", "bed", 1.35, -1.3, F + 0.45, 270.0,
            rest="private", height=0.45)
    bx, by = h.xy(1.75, 0.0)
    kit.bedside_table(B, bx, by, zb + F, h.a + 270.0)
    hk.photo_frame(B, _i("cu_d_photo"), bx, by, h.a + 270.0, zb + F)
    h.thing("cu_tip_sky", "board", 1.68, -1.1, F + 1.6, 270.0, topic="view")
    # --- the toy bin under the front window, the light switch beside it
    h.kp(kit.toy_bin, 0.2, -2.05, F, 180.0, mat="CT_PlasterRed", seed=4)
    h.thing("cu_liv_play", "board", 0.2, -1.9, F + 0.4, 180.0, topic="toys")
    hk.switch(B, _i("cu_tip_switch"), *h.xy(-0.5, -VE), h.a + 180.0, z=zb + F, zc=1.3)
    h.thing("cu_tip_view_floor", "board", -0.25, -VE + 0.03, F + 0.5, 180.0, topic="view")
    # --- the ladder up to the nook
    p = h.piece(F, "nook_ladder")
    a, b = (-0.2, 0.0), (LOFT_V - 0.02, DF3 - DF2 + 0.9)
    for uu in (0.55, 0.9):
        p.rod(kit.WOODL, (uu, a[0], a[1]), (uu, b[0], b[1]), 0.045, 4)
    for k in range(1, 8):
        t = k / 8.0
        vv, zz = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
        p.rod(kit.WOODL, (0.55, vv, zz), (0.9, vv, zz), 0.03, 4)
    p.done()
    _rl(h, "bed", 0.2, -1.2, F + 2.4, 380, 6.0, "#FFE4B8")
    h.spot("cu_tip_plants", "work", -0.85, -1.3, F, 270.0)


def _deep_nook(B, fr, th, zb):
    h = _House(B, fr, th, zb)
    F = DF3
    wl = _half(F)
    p = h.piece(F, "nook_mattress", "floor")
    p.cushion("CT_PlasterBlue", -1.05, 0.78, 1.25, 2.33, 0.0, 0.14, 0.015)     # r7: clear of the monstera's pot
    p.cushion("CT_PlasterYellow", -0.95, 0.4, 1.3, 1.95, 0.14, 0.22, 0.015)
    for uu in (-0.6, 0.0, 0.5):
        p.cushion("CT_TileWhite", uu - 0.22, uu + 0.22, 1.95, 2.28, 0.14, 0.26, 0.03)
    p.done()
    # the low shelf under the left slope with the night books, the star guide and a lamp
    p = h.piece(F, "nook_shelf", "floor")
    _wedge(p, -1, 0.55, 1.2, wl, 0.7, 0.25, "CT_Wood", "CT_WoodLight", upper=True, core=False)
    p.done()
    h.kp(kit.books_stack, -0.8, 0.72, F + 0.25, 90.0, n=2, seed=17)
    h.kp(kit.books_stack, -0.78, 1.05, F + 0.25, 0.0, n=2, seed=18)
    h.thing("cu_tip_shelf", "shelf", -0.85, 0.75, F + 0.45, 0.0, topic="sun")
    if STORY == "berzins":                # Marketa's glockenspiel on the mattress's edge, her biscuit tin of badges
        p = h.piece(F, "nook_glock")
        p.box(kit.WOOD, -0.1, 0.4, 0.6, 0.9, 0.0, 0.05)
        cols = ("CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterGreen", "CT_PlasterBlue", "CT_PlasterPink", "CT_Plaster")
        for k, mat in enumerate(cols):
            uu = -0.07 + k * 0.08
            ln = 0.26 - k * 0.025
            p.box(mat, uu, uu + 0.06, 0.75 - ln / 2, 0.75 + ln / 2, 0.05, 0.065)
        p.rod(kit.WOODL, (0.15, 0.52, 0.03), (0.3, 0.6, 0.03), 0.006, 3)
        p.done()
        h.thing("cu_b_glock", "board", 0.15, 0.62, F + 0.3, 0.0)
        p = h.piece(F, "nook_chest")
        p.cyl("CT_PlasterBlue", -0.5, 0.62, 0.0, 0.1, 0.11, 10)
        p.cyl(kit.BRASS, -0.5, 0.62, 0.1, 0.12, 0.115, 10)
        p.done()
        h.thing("cu_b_tin", "board", -0.5, 0.62, F + 0.2, 0.0)
    else:
        # Ananya's little telescope on a short tripod, aimed up at the ridge glass
        p = h.piece(F, "nook_scope")
        for k in range(3):
            a = 2 * math.pi * k / 3 + math.pi / 2
            p.rod(kit.WOODL, (0.1 + 0.2 * math.cos(a), 1.0 + 0.2 * math.sin(a), 0.0), (0.1, 1.0, 0.5), 0.022, 3)
        p.cyl(kit.STEEL, 0.1, 1.0, 0.48, 0.54, 0.035, 6)
        p.rod("CT_SteelWhite", (0.1, 0.85, 0.47), (0.1, 1.3, 0.85), 0.055, 8, caps=True)        # under the ridge: 1.1 m of room
        p.rod(kit.BRASS, (0.1, 1.3, 0.85), (0.1, 1.34, 0.885), 0.07, 8, caps=True)
        p.done()
        h.thing("cu_d_scope", "machine", 0.35, 0.62, F + 0.3, 0.0, what="telescope")
        # Mette's biscuit-tin chest at the loft's edge
        p = h.piece(F, "nook_chest")
        p.cyl("CT_SteelRed", -0.2, 0.62, 0.0, 0.1, 0.11, 10)
        p.cyl(kit.BRASS, -0.2, 0.62, 0.1, 0.12, 0.115, 10)
        p.done()
        h.thing("cu_tip_seeds", "take", -0.2, 0.62, F + 0.2, 0.0, item="seeds")
    # the plant corner on the right: pots under the slope
    for k, (uu, vv, kind, pot, hh) in enumerate(((0.72, 0.62, "fern", "CT_PlasterGreen", 0.26),
                                                 (0.62, 1.05, "cactus", "CT_PlasterRed", 0.22),
                                                 (0.97, 1.5, "monstera", "CT_PlasterYellow", 0.24))):   # r7: beside the mattress
        h.kp(kit.plant, uu, vv, F, 0.0, kind=kind, pot=pot, h=hh, seed=50 + k)
    h.thing("cu_d_nook_plants", "board", 0.8, 0.62, F + 0.3, 0.0, topic="nook_plants")
    h.thing("cu_d_nook_sky", "board", 0.0, 1.6, F + 1.05, 0.0, topic="view")
    # the edge: a low rail with a gap for the ladder
    p = h.piece(F, "nook_rail")
    for (ua, ub) in ((-1.15, 0.5), (0.95, 1.15)):
        p.rod(kit.WOODL, (ua, LOFT_V + 0.03, 0.3), (ub, LOFT_V + 0.03, 0.3), 0.03, 4)
        for uu in (ua, ub):
            p.rod(kit.WOODL, (uu, LOFT_V + 0.03, 0.0), (uu, LOFT_V + 0.03, 0.3), 0.03, 4)
    p.done()
    _rl(h, "nook", 0.0, 1.7, F + 0.95, 160, 3.5, "#FFD0A0")


# ================================================================================================ homes2 look pass (2026-12-22)
# Small things that tell who lives in an open cube, in its own (u, v) frame: slippers in the street room, the kitchen in
# use, a throw on the bed and slippers beside it, the children's teddy. Looks only: no thing, spot or lamp added or moved.
def _homes3_open(B, fr, th, zb, who):
    A = who == "a"
    h = _House(B, fr, th, zb)
    h.kp(h3.slippers, -0.5, 0.2, 0.0, 70.0, mat="CT_PlasterGreen" if A else "CT_PlasterPink")
    h.kp(h3.kitchen_life, 1.48, 0.6, F1, 270.0, modules="cupboard,sink,stove", board=False,
         towel_mat="CT_PlasterRed" if A else "CT_PlasterBlue", seed=7 if A else 8)
    h.kp(h3.throw, 1.4, 0.55, F2 + 0.53, 0.0, w=1.04, d=0.42, mat="CT_PlasterBlue" if A else "CT_PlasterGreen",
         stripe="CT_ShipCream")
    h.kp(h3.slippers, 0.6, 0.75, F2, 90.0, mat="CT_Leather" if A else "CT_PlasterRed")


def _homes3_deep(B, fr, th, zb):
    h = _House(B, fr, th, zb)
    berz = STORY == "berzins"
    h.kp(h3.slippers, -0.5, 0.2, 0.0, 70.0, mat="CT_PlasterPink")
    h.kp(h3.shoe_pair, -0.55, 0.62, 0.0, 85.0, mat="CT_Leather")
    kx, ky = h.xy(1.33, 0.95)
    h3.kitchen_life(B, kx, ky, zb + DF1, h.a + 270.0, "fridge,sink,stove,cupboard", board=False,
                    towel_mat="CT_PlasterGreen" if berz else "CT_PlasterRed", seed=11 if berz else 12)
    # the parents' low bed: a throw across its foot (under the right slope), slippers on the room side
    h.kp(h3.throw, 1.35, 0.62, DF2 + 0.48, 0.0, w=1.4, d=0.4, mat="CT_ShipNavy" if berz else "CT_PlasterRed",
         stripe="CT_PlasterYellow")
    h.kp(h3.slippers, 0.35, 1.05, DF2, 270.0, mat="CT_Leather")
    h.kp(h3.slippers, 0.35, 1.55, DF2, 250.0, mat="CT_PlasterPink")
    # the child's bed: the teddy against the pillow, a ball on the floor
    h.kp(h3.teddy, 1.45, -0.8, DF2 + 0.45, 180.0, mat="CT_PlasterYellow" if berz else "CT_Wood")
    h.kp(h3.ball, 0.55, -1.55, DF2, 0.0, r=0.09)


# ================================================================================================ round 7: the owners' look (2026-12-23)
# The two deep homes stopped looking like one flat with different props: each household is told by its wall coverings,
# floors, textiles, light and wear (looks only: no thing, spot or lamp added or moved off its room, no new material).
# The rooms have no vertical walls, so every finish is built on the lining's own planes (_deep_faces: the same faces as
# _deep_shell draws, as convex polygons with their normals toward the room) cut into height bands per level and laid
# 3 mm in front of them (ck.plane_fill), with rails along the band edges (ck.plane_rail) and board linings across the
# slopes (ck.plane_boards).
#   The Duboviks (P-T2H1): Thibault fishes the lake before dawn, Ananya watches the sky at night, Mette (7) keeps a
#     greenhouse and a snail. A boathouse of a home: tongue-and-groove timber up the slopes under a faded lake green,
#     plank floors walked pale from the hatch to the window bench, a white-painted boarded ceiling, a brass bulkhead
#     lamp, a hard enamel light over the kitchen, Thibault's pike and lures on the back end; the street room in oilskin
#     yellow over boards, a rubber boot mat and Mette's chalk stars; the bedrooms papered in Mette's choice (blue planets
#     on white) over a timber wainscot, a lake-wave quilt and her yellow one; the nook under the ridge painted deep blue
#     with Ananya's foil constellations, lit red (an astronomer keeps her eyes dark).
#   The Berzins sisters (P-T1H1, c5): Isla (26) leads the choir in the Hall and brings up Marketa (11) in their late
#     grandmother's way. The choir's blue and white: a navy dado under cream-and-navy striped paper, grandma's herringbone
#     parquet and old medallion rug, lace on the window bench, a cream silk abazhur with a navy fringe; the hall in navy
#     and cream on a black-and-white chequered floor; the bedrooms papered in grandma's red sprig over a timber wainscot,
#     foil stars in a treble clef over Marketa's bed, a patchwork quilt; Marketa's nook in pink under a paper lantern.
R7 = {
    "dubovik": {
        "hall": dict(lower=None, boards=("CT_Wood", "CT_WoodLight", "CT_Wood"), dado=1.1, upper="CT_PlasterYellow",
                     rail="CT_WoodLight", floor="rubber"),
        "liv": dict(boards=("CT_Wood", "CT_WoodLight", "CT_Wood"), dado=1.25, upper="CT_PlasterGreen", rail="CT_WoodLight",
                    ceiling="boards", floor="planks"),
        "bed": dict(boards=("CT_WoodLight", "CT_WoodLight", "CT_Wood"), dado=0.7, upper="tile_0", tile=1.0, rail="CT_Wood"),
        "nook": dict(upper="CT_Tile"),
        "lamps": {"hall": dict(lumens=220, colour="#FFE2BC", fix="bulb"),
                  "liv_a": dict(lumens=320, colour="#FFC88C", radius=5.2, fix="bulkhead"),
                  "liv_b": dict(lumens=440, colour="#FFF2DE", radius=4.5, fix="enamel"),
                  "bed": dict(lumens=280, colour="#FFD6A4", radius=5.5, fix="lantern"),
                  "nook": dict(lumens=140, colour="#FF8A6A", radius=3.2, fix="bulb_red")},
    },
    "berzins": {
        "hall": dict(lower="CT_ShipNavy", dado=0.95, upper="CT_ShipCream", rail="CT_Wood", floor="tile_2"),
        "liv": dict(lower="CT_ShipNavy", dado=0.95, upper="fabric_1", tile=0.62, rail="CT_Wood", ceiling="CT_Paper",
                    floor="herring"),
        "bed": dict(boards=("CT_Wood", "CT_WoodLight", "CT_WoodLight"), dado=0.55, upper="fabric_3", tile=0.55, rail="CT_Wood"),
        "nook": dict(upper="CT_PlasterPink"),
        "lamps": {"hall": dict(lumens=220, colour="#FFD4A0", fix="abazhur_s"),
                  "liv_a": dict(lumens=430, colour="#FFC07A", radius=5.5, fix="abazhur"),
                  "liv_b": dict(lumens=240, colour="#FFDDB2", radius=4.5, fix="tulip"),
                  "bed": dict(lumens=270, colour="#FFCFA6", radius=5.5, fix="lantern"),
                  "nook": dict(lumens=150, colour="#FFC0A4", radius=3.5, fix="lantern_s")},
    },
}


def _rl(h, key, u, v, z, lumens, radius, colour):
    """A deep home's lamp: the same place as before, the household's own colour and strength, its own fixture."""
    if not _IN_DEEP or STORY not in R7:
        h.B.lamp(h.w(u, v, z), lumens=lumens, colour=colour, kind="public", radius=radius)
        return
    L = R7[STORY]["lamps"][key]
    h.B.lamp(h.w(u, v, z), lumens=L.get("lumens", lumens), colour=L.get("colour", colour), kind="public",
             radius=L.get("radius", radius), fixture=False)
    x, y = h.xy(u, v)
    fix = L["fix"]
    if key == "hall":
        ceil = LOBBY[4]
    elif key.startswith("liv"):
        ceil = h.zb + DF2 - DSLAB
    else:                                   # under the tent: hung from the slope over (u, v)
        ceil = h.zb + 2 * H - K - abs(u) - 0.01
    zz = h.zb + z if key != "hall" else z
    drop = max(ceil - zz - 0.08, 0.12)
    if fix in ("bulb", "bulb_red"):
        ck.bare_bulb(h.B, x, y, ceil, drop=drop + 0.04)
    elif fix == "bulkhead":
        ck.bulkhead(h.B, x, y, ceil, drop=drop + 0.06)
    elif fix == "enamel":
        ck.enamel_shade(h.B, x, y, ceil, drop=drop + 0.1, mat="CT_PlasterGreen", r=0.21)
    elif fix == "lantern":
        ck.paper_lantern(h.B, x, y, ceil, drop=drop, r=0.26, mat="CT_Paper")
    elif fix == "lantern_s":
        ck.paper_lantern(h.B, x, y, ceil, drop=drop, r=0.15, mat="CT_PlasterPink")
    elif fix == "abazhur":
        ck.abazhur(h.B, x, y, ceil, drop=0.24, mat="CT_ShipCream", fringe="CT_ShipNavy", r=0.3, hb=0.2, fr=0.05)  # a 2 m ceiling
    elif fix == "abazhur_s":
        ck.abazhur(h.B, x, y, ceil, drop=0.26, mat="CT_ShipCream", fringe="CT_ShipNavy", r=0.19, rose=False, hb=0.18, fr=0.04)
    elif fix == "tulip":
        ck.enamel_shade(h.B, x, y, ceil, drop=drop + 0.1, mat="CT_PlasterBlue", r=0.14)


def _deep_faces(zb):
    """The deep cube's lining as convex polygons with their unit normals toward the room (cube-local, z absolute):
    {"low": [...], "up": [...], "front": [...], "back": [...]}, each a list of (poly, n, side) with side -1 / +1 for the
    slopes (left / right) and 0 for the ends."""
    return _lining_faces(zb, DF1, [(v0, v1, b0 - WALL, b1 - WALL) for (v0, v1, b0, b1) in DEEP_SKY])


def _lining_faces(zb, f1, sky):
    """The lining of a lived-in cube (_inner_shell / _deep_shell) from the floor f1 up: sky = the upper slopes' holes
    [(v0, v1, s0, s1)] with s along the inner slope from its widest corner."""
    out = {"low": [], "up": [], "front": [], "back": []}
    zc = zb + H
    L = HI * math.sqrt(2)
    s_f1 = (f1 - K) / S2
    for sgn in (-1, 1):
        P = lambda s, v, sg=sgn: (sg * s * S2, v, zb + K + s * S2)
        out["low"].append(([P(s_f1, -VE), P(L, -VE), P(L, VE), P(s_f1, VE)], (-sgn * S2, 0.0, S2), sgn))
        Q = lambda s, v, sg=sgn: (sg * (HI - s * S2), v, zc + s * S2)
        ss = [0.0] + sorted(set(x for (_, _, b0, b1) in sky for x in (b0, b1))) + [L]
        vs = [-VE] + sorted(set(x for (v0, v1, _, _) in sky for x in (v0, v1))) + [VE]
        for i in range(len(ss) - 1):
            for j in range(len(vs) - 1):
                cs, cv = (ss[i] + ss[i + 1]) / 2, (vs[j] + vs[j + 1]) / 2
                if any(b0 < cs < b1 and v0 < cv < v1 for (v0, v1, b0, b1) in sky):
                    continue
                out["up"].append(([Q(ss[i], vs[j]), Q(ss[i + 1], vs[j]), Q(ss[i + 1], vs[j + 1]), Q(ss[i], vs[j + 1])],
                                  (-sgn * S2, 0.0, -S2), sgn))
    s = 1.2

    def tris(h):
        return {"R": [(s, -s), (h, 0), (s, s)], "TR": [(s, s), (h, 0), (0, h)], "T": [(s, s), (0, h), (-s, s)],
                "TL": [(-s, s), (0, h), (-h, 0)], "L": [(-s, s), (-h, 0), (-s, -s)], "BL": [(-s, -s), (-h, 0), (0, -h)],
                "B": [(-s, -s), (0, -h), (s, -s)], "BR": [(s, -s), (0, -h), (h, 0)]}
    tin, tout = tris(HI), tris(H)
    for front in (True, False):
        vv = -VE if front else VE
        n = (0.0, 1.0, 0.0) if front else (0.0, -1.0, 0.0)
        key = "front" if front else "back"
        for name, tri in tin.items():
            pts = [(p[0], vv, zc + p[1]) for p in tri]
            if front and name in ("T", "L", "R"):
                hole = shrink([(p[0], vv, zc + p[1]) for p in tout[name]], 0.6)
                for k in range(3):
                    out[key].append(([pts[k], pts[(k + 1) % 3], hole[(k + 1) % 3], hole[k]], n, 0))
            else:
                out[key].append((pts, n, 0))
    return out


def _r7_deep(B, fr, th, zb):
    """The household's own look over the deep cube (see the section comment)."""
    if STORY not in R7:
        return
    LK = R7[STORY]
    dub = STORY == "dubovik"
    h = _House(B, fr, th, zb)
    m = Mesh()
    F = _deep_faces(zb)
    org = (0.0, 0.0, zb)
    # ---- the living level: the lower slopes and both ends from the floor to the bedroom slab
    zl0, zl1 = zb + DF1, zb + DF2 - DSLAB - 0.004
    ck.dress_band(m, F["low"] + F["front"] + F["back"], zl0, zl1, LK["liv"], org)
    # its ceiling (the bedroom slab's underside, less the stairwell)
    Ub = _half(DF2 - DSLAB)
    hu0, hu1, hv0, hv1 = HOLE
    zcl = zb + DF2 - DSLAB - 0.003
    for (a0, a1, b0, b1) in ((-Ub, Ub, -VE, hv0), (-Ub, Ub, hv1, VE), (-Ub, hu0, hv0, hv1), (hu1, Ub, hv0, hv1)):
        if a1 - a0 < 1e-3 or b1 - b0 < 1e-3:
            continue
        cl = LK["liv"]["ceiling"]
        if cl == "boards":
            q = Mesh()
            ck.boards(q, (a0, b0, a1, b1), 0.0, ("CT_Plaster",), w=0.16, seed=3, along="x", under=None)
            for mat, idx, uv in q.faces:                  # turned to face down, under the slab
                pts = [q.verts[i] for i in idx]
                ck._ft(m, mat, [(p[0], p[1], zcl) for p in pts], (0.0, 0.0, -1.0), [(p[0], p[1]) for p in pts])
            ck._ft(m, "CT_ConcreteDark", [(a0, b0, zcl + 0.0015), (a1, b0, zcl + 0.0015), (a1, b1, zcl + 0.0015), (a0, b1, zcl + 0.0015)],
                   (0.0, 0.0, -1.0))
        else:
            ck._ft(m, cl, [(a0, b0, zcl), (a1, b0, zcl), (a1, b1, zcl), (a0, b1, zcl)], (0.0, 0.0, -1.0))
    # its floor
    h1 = _half(DF1)
    zf = zb + DF1 + 0.0025
    if LK["liv"]["floor"] == "herring":
        ck.herringbone(m, (-h1, -VE, h1, VE), zf, bl=0.42, bw=0.09, mats=("CT_Wood", "CT_Wood", "CT_WoodLight"), border="CT_Wood",
                       bb=0.1, seed=5)
        ck.path(m, "CT_WoodLight", [(0.15, 1.6), (0.0, 0.3), (-0.15, -0.9)], zf + 0.0012, w=0.5, seed=2)   # Isla's way to the stand
    else:
        ck.boards(m, (-h1, -VE, h1, VE), zf, ("CT_Wood", "CT_Wood", "CT_Wood", "CT_WoodLight"), w=0.15, seed=7, along="y")
        ck.path(m, "CT_WoodLight", [(0.25, 1.7), (0.15, 0.4), (0.0, -0.8), (0.0, -1.85)], zf + 0.0012, w=0.55, seed=4)
    # ---- the bedroom level: the upper slopes and the ends from the floor to the ridge (the nook's corner apart)
    zr = zb + 2 * H
    zb0 = zb + DF2
    zlf = zb + DF3 - LSLAB - 0.004
    up = F["up"]
    ck.dress_band(m, up + F["front"], zb0, zb + DF3, LK["bed"], org)
    ck.dress_band(m, F["back"], zb0, zlf, LK["bed"], org)
    ck.dress_band(m, up + F["front"], zb + DF3, zr, dict(upper=LK["bed"]["upper"], tile=LK["bed"].get("tile", 0.5), skirt=False), org,
                vcut=(LOFT_V, -1.0))
    # ---- the nook under the ridge: the slopes behind the loft's edge and the back end over the loft
    nk = dict(upper=LK["nook"]["upper"], skirt=False)
    ck.dress_band(m, up, zb + DF3, zr, nk, org, vcut=(LOFT_V, 1.0))
    ck.dress_band(m, F["back"], zb + DF3, zr, nk, org)
    # the bedroom floor: painted boards (the Duboviks), timber boards (the Berzins), less the stairwell
    Ut = _half(DF2)
    zf2 = zb + DF2 + 0.0025
    for k, (a0, a1, b0, b1) in enumerate(((-Ut, Ut, -VE, hv0), (-Ut, Ut, hv1, VE), (-Ut, hu0 - 0.04, hv0, hv1), (hu1 + 0.04, Ut, hv0, hv1))):
        if a1 - a0 > 1e-3 and b1 - b0 > 1e-3:
            ck.boards(m, (a0, b0, a1, b1), zf2, ("CT_WoodLight", "CT_WoodLight", "CT_Wood") if dub else ("CT_Wood", "CT_Wood", "CT_WoodLight"),
                      w=0.14, seed=11 + k, along="y")
    B.detail.extend(fr.apply(m))
    if dub:
        _r7_dubovik(B, fr, h, zb)
    else:
        _r7_berzins(B, fr, h, zb)


def _slope_pt(side, z, v, zb):
    """A point on an upper slope (side -1 left, +1 right) at height z (absolute) and v, with its normal into the room."""
    zc = zb + H
    s = (z - zc) / S2
    return (side * (HI - s * S2), v, z), (-side * S2, 0.0, -S2)


def _r7_lobby(B, fr, look, stair):
    """The street room's walls in the household's colours (the pillar's foot, LOBBY), the doorway and the stair's mouth
    left open."""
    u0, u1, v0, v1, zc = LOBBY
    m = Mesh()
    dw = 0.55
    walls = [([(u0, v0, 0.0), (u0, v1, 0.0), (u0, v1, zc), (u0, v0, zc)], (1.0, 0.0, 0.0)),
             ([(u0, v1, 0.0), (u1, v1, 0.0), (u1, v1, zc), (u0, v1, zc)], (0.0, -1.0, 0.0)),
             ([(u0, v0, 0.0), (-dw, v0, 0.0), (-dw, v0, zc), (u0, v0, zc)], (0.0, 1.0, 0.0)),
             ([(dw, v0, 0.0), (u1, v0, 0.0), (u1, v0, zc), (dw, v0, zc)], (0.0, 1.0, 0.0)),
             ([(-dw, v0, DOOR_H), (dw, v0, DOOR_H), (dw, v0, zc), (-dw, v0, zc)], (0.0, 1.0, 0.0))]
    if stair:
        vm, zm = PY_MOUTH
        walls += [([(u1, v0, 0.0), (u1, vm, 0.0), (u1, vm, zc), (u1, v0, zc)], (-1.0, 0.0, 0.0)),
                  ([(u1, vm, 0.0), (u1, v1, 0.0), (u1, v1, zm), (u1, vm, zm)], (-1.0, 0.0, 0.0))]
    else:
        walls.append(([(u1, v0, 0.0), (u1, v1, 0.0), (u1, v1, zc), (u1, v0, zc)], (-1.0, 0.0, 0.0)))
    ck.dress_band(m, [(p, n, 0) for p, n in walls], 0.0, zc - 0.002, look, (0.0, 0.0, 0.0))
    fl = look.get("floor")
    if fl and fl.startswith("tile"):
        ck.lino(m, (u0, v0, u1, v1), 0.0125, fl, tile=0.6)
    B.detail.extend(fr.apply(m))


def _r7_dubovik(B, fr, h, zb):
    """The Duboviks' wear and textiles: the street room's boot mat and chalk stars, the oilskin, Thibault's pike and
    lures, the lake-wave quilt, Mette's yellow quilt, the chalk sky over the beds, Ananya's star chart in the nook."""
    LK = R7["dubovik"]
    _r7_lobby(B, fr, LK["hall"], True)
    hz = _House(B, fr, math.radians(h.a), 0.0)
    m = Mesh()
    # the street room: a rubber boot mat by the bench, the floor walked grey, chalk stars toward the stair
    ck.blob(m, "CT_Rubber", 0.72, 0.42, 0.013, 0.36, 0.26, seed=3, rough=0.08)
    ck.chalk_marks(m, [(-0.35, 0.95, 0.06), (0.05, 1.12, 0.05), (0.32, 0.8, 0.045), (-0.6, 0.6, 0.04), (0.6, 1.15, 0.035)], 0.013, seed=2)
    # the living level: Thibault's pike on the back end beside the hatch, lures over the kitchen's end
    B.detail.extend(fr.apply(m))
    hz.kp(ck.oilskin, -0.84, 1.05, 1.68, 90.0, mat="CT_SteelRed", hang=0.92)         # Thibault's, on the stand's hook
    h.kp(ck.fish_board, -0.65, VE - 0.004, DF1, 0.0, zc=1.55)
    h.kp(ck.lures, 1.0, VE - 0.004, DF1, 0.0, zc=1.75, w=0.42, seed=5)
    # the bedrooms: the parents' quilt in lake waves, Mette's oilskin-yellow one; chalk stars and a moon on the slopes
    p0 = h.xy(1.375, 1.075)
    ck.spread(B, p0[0], p0[1], zb + DF2 + 0.465, h.a, 1.5, 1.45, "fabric_5", side="CT_PlasterBlue", drop=0.12)
    p1 = h.xy(1.45, -1.62)
    ck.spread(B, p1[0], p1[1], zb + DF2 + 0.465, h.a, 0.86, 1.25, "fabric_2", side="CT_PlasterYellow", drop=0.12)
    m = Mesh()
    # the nook: Ananya's constellations in aluminium foil on the deep blue, Orion over the mattress
    for (v, dz, r) in ((1.0, 0.47, 0.05), (1.2, 0.5, 0.04), (1.45, 0.45, 0.05), (1.15, 0.36, 0.03), (1.25, 0.34, 0.03),
                       (1.35, 0.32, 0.03), (0.95, 0.18, 0.045), (1.55, 0.16, 0.05), (1.8, 0.48, 0.035), (2.05, 0.4, 0.03)):
        for side in (-1, 1):
            c, n = _slope_pt(side, zb + DF3 + dz, v + (0.0 if side < 0 else 0.15), zb)
            ck.star(m, c, n, r, "CT_Aluminium", off=0.006)
    B.detail.extend(fr.apply(m))


def _r7_berzins(B, fr, h, zb):
    """The Berzins sisters' textiles and wear: lace on the window bench and under the metronome, grandma's patchwork on
    Marketa's bed and the foil treble clef over it, Isla's navy quilt, the choir scarf, Marketa's drawings in the nook."""
    LK = R7["berzins"]
    _r7_lobby(B, fr, LK["hall"], True)
    hz = _House(B, fr, math.radians(h.a), 0.0)
    hz.kp(ck.scarf, -0.9, 1.05 + 0.12, 1.62, 0.0, mats=("CT_ShipNavy", "CT_TileWhite"), l=1.1)
    # the living level: lace along the window bench's front, a doily under the metronome
    h.kp(ck.lace_runner, -0.65, -2.06, DF1 + 0.52 + 0.004, 0.0, w=1.1, d=0.16)
    h.kp(ck.doily, -0.75, -2.13, DF1 + 0.524, 0.0, r=0.12)
    # the bedrooms: Marketa's patchwork, Isla's navy quilt
    p0 = h.xy(1.375, 1.075)
    ck.spread(B, p0[0], p0[1], zb + DF2 + 0.465, h.a, 1.5, 1.45, "fabric_4", side="CT_ShipNavy", drop=0.12)
    p1 = h.xy(1.45, -1.62)
    ck.spread(B, p1[0], p1[1], zb + DF2 + 0.465, h.a, 0.86, 1.25, "rug_5", side="CT_PlasterRed", drop=0.12)
    m = Mesh()
    # foil stars in a treble clef on the right slope over Marketa's pillow (her head at the window end)
    clef = [(0.0, 0.0), (0.06, 0.07), (0.05, 0.16), (-0.03, 0.2), (-0.09, 0.12), (-0.05, 0.02), (0.04, -0.06), (0.1, -0.16),
            (0.08, -0.28), (0.0, -0.34), (-0.06, -0.3), (0.0, 0.3), (0.03, 0.42), (-0.02, 0.5), (-0.05, -0.42), (-0.1, -0.46)]
    for k, (dv, dz) in enumerate(clef):
        c, n = _slope_pt(1, zb + DF2 + 1.5 + dz * 1.4, 0.03 + dv, zb)     # beside the skylight, over the pillow
        ck.star(m, c, n, 0.03 if k % 3 else 0.04, "CT_Aluminium", off=0.006, turn=k * 0.4)
    B.detail.extend(fr.apply(m))
    # the nook: two of Marketa's drawings on the back end over the loft
    m = Mesh()
    ck.card_on(m, "kids_2", (-0.45, VE - 0.004, zb + DF3 + 0.62), (0.0, -1.0, 0.0), 0.3, 0.3, off=0.004, turn=0.05)
    ck.card_on(m, "kids_3", (0.4, VE - 0.004, zb + DF3 + 0.55), (0.0, -1.0, 0.0), 0.28, 0.28, off=0.004, turn=-0.08)
    B.detail.extend(fr.apply(m))


# ------------------------------------------------------------------------------------------------ round 7: the flatmates (P-T1H1 c2)
# Håkon Cohen (from Bergen, sand on his boots) and Gennady Lefebvre (a gardener: pine needles, a pepper greenhouse under
# the tip's skylights, an arcade cabinet), two young men sharing the lift cube beside the Berzins sisters. A young flat
# that is not a family home: cold grey-blue paint over a grey dado with a thin white rail, a cheap terrazzo lino and
# a loud zigzag rug, bare bulbs on flexes (one cold over the kitchen), the tip painted greenhouse green over pale boards
# with terracotta pots of «Baltic Flame» peppers along the bench. Looks only, the same lamps.
R7_OPEN = {
    "a": {
        "hall": dict(lower="CT_PlasterGrey", dado=1.0, upper="CT_PlasterBlue", rail="CT_SteelWhite"),
        "liv": dict(lower="CT_PlasterGrey", dado=0.9, upper="CT_PlasterBlue", rail="CT_SteelWhite"),
        "tip": dict(boards=("CT_WoodLight", "CT_WoodLight", "CT_Plaster"), dado=0.5, upper="CT_PlasterGreen", rail="CT_SteelWhite"),
        "lamps": {"hall": dict(lumens=230, colour="#FFF1E0"),
                  "liv_a": dict(lumens=380, colour="#FFE7C8", radius=5.5),     # r9: was 420 r6.5
                  "liv_b": dict(lumens=280, colour="#F2F4FF", radius=4.2),     # r9: was 380 r5.0 (white units blown out)
                  "tip": dict(lumens=360, colour="#FFE0B4", radius=6.0)},
    },
}


def _rlo(h, who, key, u, v, z, lumens, radius, colour):
    """The open cube's lamp: the flatmates' own colour and a bare bulb on its flex (the other household as before)."""
    L = R7_OPEN.get(who, {}).get("lamps", {}).get(key)
    if L is None:
        h.B.lamp(h.w(u, v, z), lumens=lumens, colour=colour, kind="public", radius=radius)
        return
    h.B.lamp(h.w(u, v, z), lumens=L.get("lumens", lumens), colour=L.get("colour", colour), kind="public",
             radius=L.get("radius", radius), fixture=False)
    x, y = h.xy(u, v)
    if key == "hall":
        ceil, zz = LOBBY[4], z
    elif key.startswith("liv"):
        ceil, zz = h.zb + F2 - SLAB, h.zb + z
    else:
        ceil, zz = h.zb + 2 * H - K - abs(u) - 0.01, h.zb + z
    ck.bare_bulb(h.B, x, y, ceil, drop=max(ceil - zz, 0.15))


def _r7_open(B, fr, th, zb, who):
    """The flatmates' look over the lift cube (see the section comment)."""
    LK = R7_OPEN.get(who)
    if LK is None:
        return
    h = _House(B, fr, th, zb)
    m = Mesh()
    F = _lining_faces(zb, F1, [(-1.0, 1.0, 1.38, 3.38)])
    org = (0.0, 0.0, zb)
    # the living level: up to the tip's slab (the core's wooden faces stay timber)
    ck.dress_band(m, F["low"] + F["up"] + F["front"] + F["back"], zb + F1, zb + F2 - SLAB - 0.004, LK["liv"], org)
    # its floor: a cheap terrazzo lino
    h1 = _half(F1)
    ck.lino(m, (-h1, -VE, h1, VE), zb + F1 + 0.0025, "tile_7", tile=0.8)
    # the tip
    ck.dress_band(m, F["up"] + F["front"] + F["back"], zb + F2, zb + 2 * H, LK["tip"], org)
    B.detail.extend(fr.apply(m))
    # the street room
    _r7_lobby(B, fr, LK["hall"], False)
    # Gennady's peppers: terracotta pots along the tip's greenhouse bench's back, one red pepper on the strongest
    p = h.piece(F2, "pepper_pots")
    for k, vv in enumerate((-1.25, -0.7, -0.12)):
        uu = -1.87
        p.cyl("CT_PlasterRed", uu, vv, 0.5, 0.62, 0.065, 8, r1=0.08)
        p.cyl("CT_ConcreteDark", uu, vv, 0.615, 0.62, 0.075, 8)
        p.rod("CT_Leaf", (uu, vv, 0.62), (uu, vv, 0.78), 0.012, 3)
        for a in range(3):
            ang = 2 * math.pi * a / 3 + k
            p.box("CT_Leaf", uu + 0.05 * math.cos(ang) - 0.03, uu + 0.05 * math.cos(ang) + 0.03,
                  vv + 0.05 * math.sin(ang) - 0.015, vv + 0.05 * math.sin(ang) + 0.015, 0.7 + 0.03 * a, 0.708 + 0.03 * a)
        if k == 0:
            p.cyl("CT_SteelRed", uu + 0.04, vv, 0.68, 0.74, 0.012, 5, r1=0.004)
    p.done()


def _r9_poles(B, homes, reach=7.0, radius=6.0):
    """Round 9: the street poles' lamps (_surrounds: 1100 lm, radius 10, dusk to dawn) within `reach` m of an open home's
    room shine through its wall all night (the game's lamps cast no shadow): their radius comes down to `radius` (the
    pavement under them keeps its pool). Lamp values only; no lamp added or moved."""
    for l in B.lamps:
        if l["kind"] == "lobby" and l["lumens"] == 1100 and l.get("radius") == 10 and \
                any(math.dist(l["pos"], h) < reach for h in homes):
            l["radius"] = radius
