"""Curved slab on V-pilotis: a gently curved four-storey residential slab lifted on V-shaped concrete legs, in the spirit
of the 1950s Rio modernists (Reidy's curved housing blocks, Niemeyer's pilotis, Rio brise-soleil, cobogo stair
towers, azulejo panels). Our own massing and details, not a copy of any building.

Plot 60 x 20 m, max 18 m. The plan is an arc concave toward the street: the front line is a circle of radius R = 108 m
about a centre on the street side, so the slab ends come towards the street and the middle sits back (a forecourt).
  * 6 structural bays of 8.6 m along the arc. Five bays carry flats (2 facets each), bay 3 is the stair core.
  * Ground floor (3.4 m): V-shaped legs along the front, round columns at the back; free and open, with a glazed
    lobby under the core (blue azulejo walls and piers with a white-tile pattern, double street door, rear door),
    two glazed rooms (bays 1 and 5: common room and caretaker, public windows) and an open forecourt with benches.
  * 4 storeys of 2.8 m, 5 gallery-access flats a storey = 20 flats ("1-01".."4-05"). Front: deep concrete brise-soleil
    (a vertical fin every 2.15 m, plus a horizontal egg-crate of blades on the sun side, bays 4-5, east); coloured
    spandrels behind. Back: a gallery (access balcony) at every storey with a solid parapet and the flat doors.
  * The core is a hollow stair tower: tiled walls behind a cobogo screen (real holes as geometry, 0.6 m blocks)
    standing 0.36 m in front of the stair windows, a U stair of 24 steps a storey (rise <= 0.142) up to the roof,
    a stair head with cobogo walls over the roof.
  * Roof terrace under a curved concrete canopy (a thin double-curved shell on slender columns) over bays 4-5,
    timber deck, parapet all round.
Entrances: "front" (lobby, double leaves, street), "rear" (lobby, gallery side), "room1_back", "room5_back" (service).
Material requests: none (CT_Tile, CT_TileWhite, CT_Cobogo, CT_Louvre cover it).
"""
import math
import random

import dress_kit as dk
import furn_int3 as fu
import _homekit as hk
import _homes2kit as h2
import _r7upkit as r7
import interior_kit as kit
import geom
from citykit import box, prism, DOOR_W, DOOR_H
from geom import Facade
from _cons_util import wall, win, hface
from _sheet import thick_sheet
from _surrounds import add_surrounds
from _cobogo_house_blocks import cobogo_screen

INFO = {
    "name_ru": "Изогнутый дом на V-опорах", "name_en": "Curved Slab on V-Pilotis",
    "style": "brazilian modernism", "use": "residential",
    "inspired_by": "1950s Rio modernism: Reidy's curved housing blocks, Niemeyer's V pilotis, brise-soleil, "
                   "cobogo stair tower, azulejo lobby panel; massing and details are our own",
}

R = 108.0                # front radius (centre on the street side)
YMID = 5.4               # y of the front wall at x = 0
BAY = 8.6                # arc length of a bay
NBAY = 6
CORE = 3                 # bay of the stair core
BODY = 8.6               # depth of the flats
GAL = 1.6                # gallery depth
PIL = 3.4                # ground floor height (floor 1 level)
ST = 2.8                 # storey height
NST = 4
WALL = 0.3
SL = 0.22                # slab thickness
FIN_D = 0.85
SUN = (4, 5)             # bays with the egg-crate
YC = YMID - R
RB = R + BODY
RG = R + BODY + GAL
ZS = [PIL + ST * j for j in range(NST + 1)]      # floor levels 0..3 and the roof (ZS[4])
ZR = ZS[-1]
STEPS = 12               # steps per flight (two flights a storey)


def P(r, th):
    return (r * math.sin(th), YC + r * math.cos(th))


def TH(k):
    return (k - NBAY / 2.0) * BAY / R


def yaw_of(n):
    return math.degrees(math.atan2(n[0], -n[1]))


def hexa8(m, mat, c, faces):
    F = {"x": (0, 2, 6, 4), "X": (1, 3, 7, 5), "y": (0, 1, 5, 4), "Y": (2, 3, 7, 6), "z": (0, 1, 3, 2), "Z": (4, 5, 7, 6)}
    cx = [sum(p[i] for p in c) / 8.0 for i in range(3)]
    for k in faces:
        q = [c[i] for i in F[k]]
        n = geom.cross(geom.sub(q[1], q[0]), geom.sub(q[2], q[0]))
        fc = [sum(p[i] for p in q) / 4.0 for i in range(3)]
        if sum(n[i] * (fc[i] - cx[i]) for i in range(3)) < 0:
            q = q[::-1]
        m.face(mat, q)


def lbox(m, mat, F, u0, u1, y0, y1, z0, z1, faces="xXyYzZ"):
    c = [F.to_building((u1 if i & 1 else u0, y1 if i & 2 else y0, z1 if i & 4 else z0)) for i in range(8)]
    hexa8(m, mat, c, faces)


def pr(m, mat, pts, z0, z1, top=False, bottom=False, side_mat=None):
    """prism over a 2D polygon of either winding (made CCW)."""
    a = sum(pts[i][0] * pts[(i + 1) % len(pts)][1] - pts[(i + 1) % len(pts)][0] * pts[i][1] for i in range(len(pts)))
    if a < 0:
        pts = pts[::-1]
    prism(m, mat, pts, z0, z1, top=top, bottom=bottom, side_mat=side_mat)


def wall_line(m, mat, A, B, off, z0, z1, side_mat=None):
    """A thin wall on the line A-B, thickened by the 2D vector off."""
    pr(m, mat, [A, B, (B[0] + off[0], B[1] + off[1]), (A[0] + off[0], A[1] + off[1])], z0, z1, side_mat=side_mat)


def tang(th):
    return (math.cos(th), -math.sin(th))


def radial(th):
    return (math.sin(th), math.cos(th))


def tile_pattern(det, F, u0, u1, z0, z1, cell=0.4):
    """White tiles in a checker on a blue tiled wall (3 cm proud, one quad each)."""
    nu, nz = int((u1 - u0) / cell), int((z1 - z0) / cell)
    for i in range(nu):
        for j in range(nz):
            if (i + j) % 2 == 0:
                lbox(det, "CT_TileWhite", F, u0 + i * cell + 0.04, u0 + (i + 1) * cell - 0.04, 0.0, 0.03,
                     z0 + j * cell + 0.04, z0 + (j + 1) * cell - 0.04, faces="Y")


def build(B):
    rnd = random.Random(1956)
    m, det = B.m, B.detail
    th = [TH(k) for k in range(NBAY + 1)]
    segs = []                                    # (bay, k, a, b)
    for b in range(NBAY):
        if b == CORE:
            segs.append((b, 0, th[b], th[b + 1]))
        else:
            mid = (th[b] + th[b + 1]) / 2
            segs += [(b, 0, th[b], mid), (b, 1, mid, th[b + 1])]

    def flat_id(b, j):
        return "%d-%02d" % (j + 1, b + 1 if b < CORE else b)

    # ---------------------------------------------------------------- the core's local frame
    f0, f1 = P(R, th[CORE]), P(R, th[CORE + 1])
    Fc = Facade(f0, f1)
    LC = Fc.length
    bl, br = P(RB, th[CORE]), P(RB, th[CORE + 1])

    def loc(p):
        d = (p[0] - f0[0], p[1] - f0[1])
        return (d[0] * Fc.d[0] + d[1] * Fc.d[1], -(d[0] * Fc.n[0] + d[1] * Fc.n[1]))
    ubl, VB = loc(bl)
    ubr, _ = loc(br)

    def uleft(v):
        return ubl * v / VB

    def uright(v):
        return LC + (ubr - LC) * v / VB

    def W(u, v, z=0.0):
        return Fc.to_building((u, -v, z))

    def W2(u, v):
        return W(u, v)[:2]

    # ---------------------------------------------------------------- slabs
    WELL = (0.8, 4.0, 2.1, 7.1)                 # u0, u1, v0, v1 of the stair well in the core
    for j in range(NST + 1):
        z = ZS[j]
        top_mat = "CT_Roof" if j == NST else "CT_Floor"
        for (b, k, a, c) in segs:
            if b == CORE:
                pieces = [
                    [(uleft(WELL[3]), WELL[3]), (uright(WELL[3]), WELL[3]), (ubr, VB), (ubl, VB)],
                    [(0, 0), (LC, 0), (uright(WELL[2]), WELL[2]), (uleft(WELL[2]), WELL[2])],
                    [(uleft(WELL[2]), WELL[2]), (WELL[0], WELL[2]), (WELL[0], WELL[3]), (uleft(WELL[3]), WELL[3])],
                    [(WELL[1], WELL[2]), (uright(WELL[2]), WELL[2]), (uright(WELL[3]), WELL[3]), (WELL[1], WELL[3])],
                ]
                for pc in pieces:
                    pts = [W2(*q) for q in pc]
                    pr(m, "CT_ConcreteDark", pts, z - SL, z, top=False, bottom=True, side_mat="CT_ConcreteWhite")
                    hface(m, top_mat if j == NST else "CT_Floor", pts, z, True)
                gp = [P(RB, a), P(RB, c), P(RG, c), P(RG, a)]
                pr(m, "CT_ConcreteDark", gp, z - SL, z, top=False, bottom=True, side_mat="CT_ConcreteWhite")
                hface(m, "CT_Roof" if j == NST else "CT_Paving", gp, z, True)
            else:
                bp = [P(R, a), P(R, c), P(RB, c), P(RB, a)]
                gp = [P(RB, a), P(RB, c), P(RG, c), P(RG, a)]
                pr(m, "CT_ConcreteDark", [P(R, a), P(R, c), P(RG, c), P(RG, a)], z - SL, z, top=False, bottom=True,
                   side_mat="CT_ConcreteWhite")
                hface(m, top_mat, bp, z, True)
                hface(m, "CT_Roof" if j == NST else "CT_Paving", gp, z, True)

    # ---------------------------------------------------------------- facades of the storeys
    for (b, k, a, c) in segs:
        p0, p1 = P(R, a), P(R, c)
        q0, q1 = P(RB, c), P(RB, a)             # back wall runs from the right end to the left end
        L = math.dist(p0, p1)
        Lb = math.dist(q0, q1)
        Fb = Facade(q0, q1)
        for j in range(NST):
            z0, z1 = ZS[j], ZS[j + 1] - SL
            if b != CORE:
                fid = flat_id(b, j)
                mat = ("CT_ConcreteWhite", "CT_PlasterBlue", "CT_ConcreteWhite", "CT_PlasterYellow", "CT_ConcreteWhite",
                       "CT_PlasterPink")[(b * 3 + j * 2 + k) % 6] if (b + j) % 2 else "CT_ConcreteWhite"
                hole = (0.6, L - 0.6, z0 + 0.8, z0 + 2.05)
                wall(B, p0, p1, z0, z1, mat, holes=[hole], depth=WALL, mat_in="CT_Interior")
                win(B, p0, p1, hole[0], hole[1], hole[2], hole[3], flat=fid, cols=3, rows=1, inset=0.2)
                if k == 0:
                    du0 = Lb - 1.9
                    holes = [(du0, du0 + DOOR_W, z0, z0 + DOOR_H)]
                    wall(B, q0, q1, z0, z1, "CT_ConcreteWhite", holes=holes, depth=WALL, mat_in="CT_Interior")
                    lbox(det, "CT_Door", Fb, du0, du0 + DOOR_W, -0.12, -0.07, z0, z0 + DOOR_H, faces="Y")
                    B.flat(fid, storey=j + 1, beds=1 + (b + j) % 3,
                           door=Fb.to_building((du0 + DOOR_W / 2, 0.6, z0)), entrance="front")
                    _neighbour_door(B, Fb, du0, z0, fid)
                else:
                    holes = [(1.4, 2.7, z0 + 1.0, z0 + 2.0)]
                    wall(B, q0, q1, z0, z1, "CT_ConcreteWhite", holes=holes, depth=WALL, mat_in="CT_Interior")
                    win(B, q0, q1, 1.4, 2.7, z0 + 1.0, z0 + 2.0, flat=fid, cols=2, rows=1, inset=0.2)
            else:
                holes = [(1.2, 3.6, z0 + 0.5, z0 + 2.2), (5.0, L - 1.2, z0 + 0.5, z0 + 2.2)]
                wall(B, p0, p1, z0, z1, "CT_Tile", holes=holes, depth=WALL, mat_in="CT_Interior")
                for h in holes:
                    win(B, p0, p1, h[0], h[1], h[2], h[3], kind="stair", cols=1, rows=2, inset=0.2)
                mid = Lb / 2
                holes = [(mid - DOOR_W / 2, mid + DOOR_W / 2, z0, z0 + DOOR_H), (0.7, 1.7, z0 + 0.7, z0 + 2.0),
                         (Lb - 1.7, Lb - 0.7, z0 + 0.7, z0 + 2.0)]
                wall(B, q0, q1, z0, z1, "CT_Tile", holes=holes, depth=WALL, mat_in="CT_Interior")
                for h in holes[1:]:
                    win(B, q0, q1, h[0], h[1], h[2], h[3], kind="stair", cols=1, rows=2, inset=0.2)
                lbox(det, "CT_Door", Fb, mid - DOOR_W / 2, mid + DOOR_W / 2, -0.12, -0.07, z0, z0 + DOOR_H, faces="Y")
                # a white band at the floor line on the gallery side
                lbox(det, "CT_TileWhite", Fb, 0.0, Lb, 0.0, 0.03, z0 + 2.1, z0 + 2.45, faces="Y")

    # ---------------------------------------------------------------- party walls and end walls (storeys 1-4)
    for kk in range(NBAY + 1):
        t = th[kk]
        A, Bk = P(R + WALL, t), P(RB - WALL, t)
        tg = tang(t)
        if kk in (0, NBAY):
            sgn = 1 if kk == 0 else -1
            # end wall over the whole depth including the gallery, from the soffit to the parapet top
            A, Bk = P(R, t), P(RG, t)
            wall_line(m, "CT_ConcreteWhite", A, Bk, (tg[0] * 0.3 * sgn, tg[1] * 0.3 * sgn), PIL - SL, ZR + 0.9)
            # azulejo mural panels on the end wall's outside
            F = Facade(P(RG, t), P(R, t)) if kk == 0 else Facade(P(R, t), P(RG, t))
            Lw = F.length
            for q in range(4):
                h0 = PIL + 1.0 + q * 3.1
                lbox(det, "CT_Tile" if q % 2 == 0 else "CT_TileWhite", F, Lw * 0.22, Lw * 0.78, 0.0, 0.03, h0, h0 + 2.2, faces="Y")
        else:
            off = (tg[0] * 0.2, tg[1] * 0.2)
            wall_line(m, "CT_ConcreteWhite", A, Bk, off, PIL, ZR - SL)

    # ---------------------------------------------------------------- gallery parapets, roof parapets
    for (b, k, a, c) in segs:
        for j in range(NST):
            z = ZS[j]
            ga, gb = P(RG, c), P(RG, a)         # outside right when walking from the right end to the left
            B.facade(ga, gb, z, z + 1.0, "CT_ConcreteWhite", depth=0.14, back=True)
            tl = (-(gb[1] - ga[1]), gb[0] - ga[0])
            Ln = math.hypot(*tl)
            tl = (tl[0] / Ln * 0.14, tl[1] / Ln * 0.14)
            hface(m, "CT_ConcreteWhite", [ga, gb, (gb[0] + tl[0], gb[1] + tl[1]), (ga[0] + tl[0], ga[1] + tl[1])], z + 1.0, True)
        # roof parapet, street and gallery edges
        for (pa, pb) in ((P(R, a), P(R, c)), (P(RG, c), P(RG, a))):
            B.facade(pa, pb, ZR, ZR + 0.9, "CT_ConcreteWhite", depth=0.25, back=True)
            tl = (-(pb[1] - pa[1]), pb[0] - pa[0])
            Ln = math.hypot(*tl)
            tl = (tl[0] / Ln * 0.25, tl[1] / Ln * 0.25)
            hface(m, "CT_ConcreteWhite", [pa, pb, (pb[0] + tl[0], pb[1] + tl[1]), (pa[0] + tl[0], pa[1] + tl[1])], ZR + 0.9, True)

    # ---------------------------------------------------------------- brise-soleil
    fin_z0, fin_z1 = PIL - SL, ZR + 1.1
    for si, (b, k, a, c) in enumerate(segs):
        if b == CORE:
            continue
        p0, p1 = P(R, a), P(R, c)
        L = math.dist(p0, p1)
        F = Facade(p0, p1)
        pos = [0.0, L / 2]
        if si == len(segs) - 1 or segs[si + 1][0] == CORE:
            pos.append(L)
        for u in pos:
            uu = min(max(u, 0.06), L - 0.06)
            lbox(det, "CT_Louvre", F, uu - 0.06, uu + 0.06, 0.0, FIN_D, fin_z0, fin_z1, faces="xXYZ")
        if b in SUN:
            for j in range(NST + 1):
                for dz in ((-0.2, -0.06), (1.3, 1.44)):
                    zb = ZS[j] + dz[0]
                    if j == NST and dz[0] > 0:
                        continue
                    lbox(det, "CT_Louvre", F, 0.06, L - 0.06, 0.0, FIN_D, zb, ZS[j] + dz[1], faces="YzZ")

    # ---------------------------------------------------------------- core: cobogo screen, posts
    nblk = cobogo_screen(det, Fc, 0.4, LC - 0.4, PIL, ZR, y_front=0.5, thick=0.14, block=0.6)
    for (u0, u1) in ((0.15, 0.37), (LC - 0.37, LC - 0.15)):
        lbox(det, "CT_ConcreteWhite", Fc, u0, u1, 0.0, 0.52, PIL - SL, ZR + 0.9, faces="xXYZ")

    # stairs inside the core: two flights of 12 steps a storey with a half landing
    for j in range(NST + 1):
        za = 0.0 if j == 0 else ZS[j - 1]
        zb = ZS[j]
        # storeys 0..4: from the level below to this floor
        rise = (zb - za) / (2 * STEPS)
        solid = (j == 0)
        for i in range(STEPS):                                  # flight 1 along -v
            v1, v0 = 7.1 - i * 0.3, 7.1 - (i + 1) * 0.3
            ztop = za + rise * (i + 1)
            lbox(m, "CT_ConcreteWhite", Fc, 0.9, 2.2, -v1, -v0, 0.0 if solid else ztop - 0.2, ztop, faces="xXyYZ" + ("" if solid else "z"))
        zl = za + rise * STEPS
        lbox(m, "CT_ConcreteWhite", Fc, 0.9, 3.9, -3.5, -2.2, 0.0 if solid else zl - 0.2, zl, faces="xXyYZ" + ("" if solid else "z"))
        for i in range(STEPS):                                  # flight 2 along +v
            v0, v1 = 3.5 + i * 0.3, 3.5 + (i + 1) * 0.3
            ztop = za + rise * (STEPS + i + 1)
            lbox(m, "CT_ConcreteWhite", Fc, 2.6, 3.9, -v1, -v0, 0.0 if solid else ztop - 0.2, ztop, faces="xXyYZ" + ("" if solid else "z"))
        # stair lamp on the half landing
        B.lamp(W(2.4, 2.9, zl + 2.3), lumens=420, colour="#FFE0B0", kind="stair", radius=5.0)

    # ---------------------------------------------------------------- stair head on the roof
    hv0, hv1, hu0, hu1 = 0.5, 8.3, 0.4, LC - 0.4
    HH = 1.9
    ZH = ZR + HH
    hfl, hfr, hbr, hbl = W2(hu0, hv0), W2(hu1, hv0), W2(hu1, hv1), W2(hu0, hv1)
    FH = Facade(hfl, hfr)
    cobogo_screen(m, FH, 0.0, FH.length, ZR + 0.45, ZH, y_front=0.0, thick=0.14, block=0.6)   # roof edge: solid
    wall_line(m, "CT_TileWhite", hfl, hfr, (-FH.n[0] * 0.2, -FH.n[1] * 0.2), ZR, ZR + 0.45)
    FBk = Facade(hbr, hbl)
    cobogo_screen(m, FBk, 0.0, FBk.length, ZR + 0.45, ZH, y_front=0.0, thick=0.14, block=0.6)
    wall_line(m, "CT_TileWhite", hbr, hbl, (-FBk.n[0] * 0.2, -FBk.n[1] * 0.2), ZR, ZR + 0.45)
    wall(B, hbl, hfl, ZR, ZH, "CT_Tile", depth=0.2, mat_in="CT_TileWhite")
    wall(B, hfr, hbr, ZR, ZH, "CT_Tile", holes=[(0.9, 0.9 + DOOR_W, 0.0, DOOR_H)], depth=0.2, mat_in="CT_TileWhite")
    cap = [W2(hu0 - 0.3, hv0 - 0.3), W2(hu1 + 0.3, hv0 - 0.3), W2(hu1 + 0.3, hv1 + 0.3), W2(hu0 - 0.3, hv1 + 0.3)]
    pr(m, "CT_ConcreteWhite", cap, ZH, ZH + 0.18, top=True, bottom=True)
    B.lamp(W(3.0, 5.0, ZR + 1.6), lumens=300, colour="#FFE0B0", kind="stair", radius=4.5)

    # ---------------------------------------------------------------- ground floor: paving, lobby, rooms
    hface(m, "CT_Paving", [P(R, th[0]), P(R, th[NBAY])] + [P(RG, th[NBAY]), P(RG, th[0])], 0.0, True)
    # lobby (core bay)
    mid = LC / 2
    holes = [(mid - 1.1, mid + 1.1, 0.0, DOOR_H), (1.6, 3.0, 0.3, 2.7), (5.6, 7.0, 0.3, 2.7)]
    wall(B, f0, f1, 0.0, PIL - SL, "CT_Tile", holes=holes, depth=WALL, mat_in="CT_Tile")
    for h in holes[1:]:
        win(B, f0, f1, h[0], h[1], h[2], h[3], kind="stair", cols=2, rows=1, inset=0.2)   # lobby glass: dusk to dawn
    tile_pattern(det, Fc, 0.35, 1.45, 0.4, 2.8)
    tile_pattern(det, Fc, LC - 1.45, LC - 0.35, 0.4, 2.8)
    tile_pattern(det, Fc, 1.6, 3.0, 2.9, PIL - SL - 0.05, cell=0.35)
    tile_pattern(det, Fc, 5.6, 7.0, 2.9, PIL - SL - 0.05, cell=0.35)
    B.entrance("front", Fc.to_building((mid, 0.0, 0.0)), yaw_of(Fc.n), 2.2, DOOR_H, "street", leaves=2)
    lbox(det, "CT_ConcreteWhite", Fc, mid - 1.7, mid + 1.7, 0.0, 1.5, 2.72, 2.88, faces="YzZxX")
    FbC = Facade(br, bl)
    Lb = FbC.length
    holes = [(Lb / 2 - DOOR_W / 2, Lb / 2 + DOOR_W / 2, 0.0, DOOR_H), (1.0, 2.6, 0.3, 2.7), (Lb - 2.6, Lb - 1.0, 0.3, 2.7)]
    wall(B, br, bl, 0.0, PIL - SL, "CT_Tile", holes=holes, depth=WALL, mat_in="CT_Tile")
    for h in holes[1:]:
        win(B, br, bl, h[0], h[1], h[2], h[3], kind="stair", cols=2, rows=1, inset=0.2)
    B.entrance("rear", FbC.to_building((Lb / 2, 0.0, 0.0)), yaw_of(FbC.n), DOOR_W, DOOR_H, "street")
    for kk in (CORE, CORE + 1):                                  # lobby side walls, tiled both sides
        t = th[kk]
        tg = tang(t)
        sgn = 1 if kk == CORE else -1
        wall_line(m, "CT_Tile", P(R + WALL, t), P(RB - WALL, t), (tg[0] * 0.2 * sgn, tg[1] * 0.2 * sgn), 0.0, PIL - SL)
    hface(m, "CT_Floor", [W2(0, 0), W2(LC, 0), W2(ubr, VB), W2(ubl, VB)], 0.01, True)
    # lobby furniture: letter boxes on the west wall, mat, bench, plant, lamps
    fu.mailboxes(B, fu.Fr(W(0.5, 5.2)[0], W(0.5, 5.2)[1], 90, 0.01), 0.0, 0.95, cols=5, rows=3)
    # their thing (backlog item 31: a peek through the slots, docs/city_interiors.md "Small things that answer a touch")
    B.thing("lobby_mailboxes", "board", (W(0.5, 5.2)[0] + 0.15, W(0.5, 5.2)[1], 1.46), 90.0, what="mailbox")
    fu.doormat(B, fu.Fr(W(mid, 0.9)[0], W(mid, 0.9)[1], 0, 0.01), 0.0, 0.0)
    bx, by, _ = W(LC - 0.6, 3.0)
    B.spot("lobby_bench", "bench", (bx, by, 0.0), yaw_of(Fc.n) + 270)
    B.spot("lobby_view", "view", W(mid, 1.8), yaw_of(Fc.n))
    for (u, v) in ((mid, 1.6), (mid, 5.5)):
        B.lamp(W(u, v, PIL - 0.55), lumens=520, colour="#FFE0B0", kind="lobby", radius=6.0)

    # two glazed rooms
    for rb_, name in ((1, "common"), (5, "caretaker")):
        a0, a1 = th[rb_], th[rb_ + 1]
        mida = (a0 + a1) / 2
        for (aa, cc, kk2) in ((a0, mida, 0), (mida, a1, 1)):
            p0, p1 = P(R, aa), P(R, cc)
            L = math.dist(p0, p1)
            hole = (0.6, L - 0.6, 0.35, 2.75)
            wall(B, p0, p1, 0.0, PIL - SL, "CT_Tile" if rb_ == 5 else "CT_PlasterBlue", holes=[hole], depth=WALL, mat_in="CT_Interior")
            win(B, p0, p1, hole[0], hole[1], hole[2], hole[3], kind="public", cols=3, rows=1, inset=0.2)
            q0, q1 = P(RB, cc), P(RB, aa)
            Lq = math.dist(q0, q1)
            if kk2 == 0:
                holes = [(Lq - 1.9, Lq - 1.9 + DOOR_W, 0.0, DOOR_H)]
            else:
                holes = [(1.0, 2.8, 0.7, 2.4)]
            wall(B, q0, q1, 0.0, PIL - SL, "CT_ConcreteWhite", holes=holes, depth=WALL, mat_in="CT_Interior")
            if kk2 == 0:
                Fq = Facade(q0, q1)
                B.entrance("room%d_back" % rb_, Fq.to_building((Lq - 1.9 + DOOR_W / 2, 0.0, 0.0)), yaw_of(Fq.n), DOOR_W, DOOR_H, "service")
            else:
                win(B, q0, q1, 1.0, 2.8, 0.7, 2.4, kind="public", cols=2, rows=1, inset=0.2)
            hface(m, "CT_Floor", [P(R, aa), P(R, cc), P(RB, cc), P(RB, aa)], 0.01, True)
        for kk in (rb_, rb_ + 1):
            t = th[kk]
            tg = tang(t)
            sgn = 1 if kk == rb_ else -1
            wall_line(m, "CT_ConcreteWhite", P(R + WALL, t), P(RB - WALL, t), (tg[0] * 0.2 * sgn, tg[1] * 0.2 * sgn), 0.0, PIL - SL)
        if rb_ == 5:
            t = th[NBAY]
            tg = tang(t)
            wall_line(m, "CT_ConcreteWhite", P(R, t), P(RB, t), (-tg[0] * 0.3, -tg[1] * 0.3), 0.0, PIL - SL)
        cx, cy = P((R + RB) / 2, mida)
        for dd in (-2.2, 2.2):
            tg = tang(mida)
            B.lamp((cx + tg[0] * dd, cy + tg[1] * dd, PIL - 0.5), lumens=600, colour="#FFE8C0", kind="public", radius=6.5)
        cx, cy = P((R + RB) / 2, mida)
        if rb_ == 1:
            B.spot("common_table", "table", (cx, cy, 0.0), 0)
        else:
            B.spot("caretaker_desk", "work", (cx, cy, 0.0), 0)

    # ---------------------------------------------------------------- V pilotis, back columns
    for kk in range(NBAY + 1):
        t = th[kk]
        tg, rd = tang(t), radial(t)

        def pt(rr, tt, z):
            x, y = P(R + rr, t)
            return (x + tg[0] * tt, y + tg[1] * tt, z)
        for sg in (-1, 1):
            foot = [pt(0.95 + dr, tt, 0.0) for dr, tt in ((-0.26, -0.14), (-0.26, 0.14), (0.26, 0.14), (0.26, -0.14))]
            topq = [pt(0.95 + dr, sg * 1.2 + tt, PIL - SL) for dr, tt in ((-0.26, -0.17), (-0.26, 0.17), (0.26, 0.17), (0.26, -0.17))]
            fu.hexa(m, "CT_ConcreteWhite", foot, topq, faces="")
        x, y = P(RB - 0.7, t)
        B.column_round(x, y, 0.0, PIL - SL, 0.25, mat="CT_ConcreteWhite", segs=10)
        # slender posts carrying the gallery edge
        x, y = P(RG - 0.25, t)
        if kk not in (0, NBAY):
            B.column_round(x, y, 0.0, PIL - SL, 0.1, mat="CT_ConcreteWhite", segs=8)

    # ---------------------------------------------------------------- roof: canopy, deck
    ta, tb = th[SUN[0]], th[SUN[1] + 1]

    def canopy(u, v):
        t = ta + (tb - ta) * u
        r = R + 0.6 + v * (RB - R - 1.2)
        x, y = P(r, t)
        return (x, y, 17.0 + 0.55 * math.sin(math.pi * v) + 0.3 * math.sin(math.pi * u) ** 2)
    thick_sheet(det, canopy, 18, 8, lambda u, v: 0.2, "CT_ConcreteWhite", "CT_ConcreteWhite", "CT_ConcreteWhite")
    for u in (0.05, 0.35, 0.65, 0.95):
        for v in (0.0, 1.0):
            x, y, z = canopy(u, v)
            B.column_round(x, y, ZR, z - 0.18, 0.09, mat="CT_ConcreteWhite", segs=8, m=det)
    for b in SUN:
        for (aa, cc) in ((th[b], (th[b] + th[b + 1]) / 2), ((th[b] + th[b + 1]) / 2, th[b + 1])):
            hface(m, "CT_Wood", [P(R + 0.8, aa), P(R + 0.8, cc), P(RB - 0.6, cc), P(RB - 0.6, aa)], ZR + 0.03, True)
    # roof planters and a bench under the canopy
    for (u, v) in ((0.2, 0.8), (0.8, 0.8)):
        t = ta + (tb - ta) * u
        x, y = P(R + 0.7 + v * 6.2, t)
        box(det, "CT_Concrete", x - 1.0, x + 1.0, y - 0.35, y + 0.35, ZR, ZR + 0.5)
        box(det, "CT_Grass", x - 0.9, x + 0.9, y - 0.25, y + 0.25, ZR + 0.5, ZR + 0.62)

    # ---------------------------------------------------------------- forecourt benches
    for kk in (0, 2, 4):
        t = (th[kk] + th[kk + 1]) / 2
        x, y = P(R - 0.4, t)
        kit.bench(B, x, y, 0.0, yaw_of(radial(t)) + 180, w=1.8, kind="park")
        B.spot("forecourt_bench_%d" % kk, "bench", (x, y, 0.0), yaw_of(radial(t)) + 180)

    _furnish(B, th, Fc, W, LC, VB, f0)
    B.footprint = [P(R, t) for t in th] + [P(RG, t) for t in reversed(th)]
    B.height = 17.9
    add_surrounds(B, seed=4, kinds=("street",))
    B.note("%d flats, %d cobogo blocks on the core front" % (len(B.flats), nblk))


# ====================================================================== furnishing (residential interiors)
class Fr:
    """A local frame on the arc: origin P(r0, t), u along the tangent, v along the radial (into the plot)."""

    def __init__(self, t, r0=R, org=None, eu=None, ev=None):
        self.o = org or P(r0, t)
        self.eu = eu or tang(t)
        self.ev = ev or radial(t)

    def p(self, u, v):
        return (self.o[0] + u * self.eu[0] + v * self.ev[0], self.o[1] + u * self.eu[1] + v * self.ev[1])

    def yaw(self, fu, fv):
        dx = fu * self.eu[0] + fv * self.ev[0]
        dy = fu * self.eu[1] + fv * self.ev[1]
        return math.degrees(math.atan2(dx, -dy)) % 360.0

    def poly(self, u, v, w, d):
        """Footprint rectangle centred at (u, v), w along u, d along v."""
        return [self.p(u + a * w / 2, v + b * d / 2) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]


def _wheel(m, mat, c, u, r, n=10, w=0.03):
    pts = [(c[0] + u[0] * r * math.cos(2 * math.pi * k / n), c[1] + u[1] * r * math.cos(2 * math.pi * k / n),
            c[2] + r * math.sin(2 * math.pi * k / n)) for k in range(n)]
    for k in range(n):
        fu.rod(m, mat, pts[k], pts[(k + 1) % n], w)


def _bike(B, x, y, yaw, mat="CT_PlasterRed"):
    """A leaning city bicycle (detail only) lying along the direction `yaw` (kit yaw: local x axis)."""
    a = math.radians(yaw)
    u = (math.cos(a), math.sin(a))
    P3 = lambda s, z: (x + u[0] * s, y + u[1] * s, z)
    m = B.detail
    for s in (-0.55, 0.55):
        _wheel(m, "CT_Steel", P3(s, 0.33), u, 0.33)
    fu.rod(m, mat, P3(-0.55, 0.33), P3(-0.1, 0.55), 0.035)
    fu.rod(m, mat, P3(-0.1, 0.55), P3(0.4, 0.62), 0.035)
    fu.rod(m, mat, P3(0.4, 0.62), P3(0.55, 0.33), 0.035)
    fu.rod(m, mat, P3(-0.1, 0.55), P3(0.05, 0.3), 0.035)
    fu.rod(m, mat, P3(0.4, 0.62), P3(0.4, 0.95), 0.03)
    hb = P3(0.4, 0.95)
    fu.rod(m, "CT_Steel", (hb[0] - u[1] * 0.28, hb[1] + u[0] * 0.28, 0.95), (hb[0] + u[1] * 0.28, hb[1] - u[0] * 0.28, 0.95), 0.03)
    sd = P3(-0.17, 0.77)
    fu.rod(m, "CT_Leather", (sd[0] - u[0] * 0.12, sd[1] - u[1] * 0.12, 0.77), (sd[0] + u[0] * 0.12, sd[1] + u[1] * 0.12, 0.77), 0.07)
    fu.rod(m, mat, P3(-0.1, 0.55), P3(-0.17, 0.74), 0.03)


def _pram(B, x, y, yaw, mat="CT_PlasterBlue"):
    """A pram (detail): front toward the kit yaw direction."""
    a = math.radians(yaw)
    f = (math.sin(a), -math.cos(a))
    s_ = (math.cos(a), math.sin(a))
    P3 = lambda s, t, z: (x + s_[0] * s + f[0] * t, y + s_[1] * s + f[1] * t, z)
    m = B.detail
    pr(m, mat, [P3(du, dv, 0)[:2] for du, dv in ((-0.27, -0.45), (0.27, -0.45), (0.27, 0.45), (-0.27, 0.45))], 0.38, 0.62, top=True, bottom=True)
    pr(m, "CT_Paper", [P3(du, dv, 0)[:2] for du, dv in ((-0.27, -0.45), (0.27, -0.45), (0.27, -0.05), (-0.27, -0.05))], 0.62, 0.86, top=True, bottom=False)
    for du, dv in ((-0.3, -0.35), (0.3, -0.35), (-0.3, 0.35), (0.3, 0.35)):
        _wheel(m, "CT_Steel", P3(du, dv, 0.17), f, 0.17, n=8, w=0.03)
    fu.rod(m, "CT_Steel", P3(-0.25, -0.45, 0.6), P3(-0.25, -0.75, 1.0), 0.03)
    fu.rod(m, "CT_Steel", P3(0.25, -0.45, 0.6), P3(0.25, -0.75, 1.0), 0.03)
    fu.rod(m, "CT_Steel", P3(-0.25, -0.75, 1.0), P3(0.25, -0.75, 1.0), 0.03)


def _planter(B, fr, u, v, w=1.0, d=0.5, kind="fern", seed=0, z=0.0):
    pr(B.detail, "CT_Concrete", fr.poly(u, v, w, d), z, z + 0.5, top=True, bottom=False)
    x, y = fr.p(u, v)
    kit.plant(B, x, y, z + 0.5, 0.0, kind=kind, pot="CT_PlasterGreen", h=0.9, seed=seed)


def _furnish(B, th, Fc, W, LC, VB, f0):
    Z = 0.01
    # ------------------------------------------------------------ core lobby
    org = W(0, 0)
    eu = tuple(a - b for a, b in zip(W(1, 0)[:2], org[:2]))
    ev = tuple(a - b for a, b in zip(W(0, 1)[:2], org[:2]))
    C = Fr(0, org=org[:2], eu=eu, ev=ev)               # chord frame: u 0..LC, v 0.3..VB-0.3
    Lw, Rw = Fr(th[CORE]), Fr(th[CORE + 1])           # side walls: inner faces at u = +0.2 / -0.2
    mid = LC / 2
    yb = VB - 0.3
    # the first flight of the stair stands in the west half (u 0.9..3.9, v 2.2..7.1): the free lane is u 3.9..LC
    x, y = C.p(4.75, 4.3)
    kit.rug(B, x, y, Z, C.yaw(0, -1), w=1.2, d=6.4, name="rug_4")
    # left wall, front strip: house notice board over a bench; mailboxes (existing) behind the stair; plant
    x, y = Lw.p(0.2, 1.3)
    kit.notice_board(B, x, y, Z, Lw.yaw(1, 0), w=1.0, zc=1.75, seed=7)
    B.thing("house_notices", "board", (*Lw.p(0.25, 1.3), 1.75), Lw.yaw(1, 0), topic="lost")
    x, y = Lw.p(0.5, 1.76)
    kit.bench(B, x, y, Z, Lw.yaw(1, 0), w=1.0, kind="park")       # 2026-12-22: shorter, clear of the V leg
    B.thing("lobby_bench_west", "seat", (x, y, 0.45 + Z), Lw.yaw(1, 0), height=0.45)
    x, y = Lw.p(0.2, 7.4)
    kit.picture(B, x, y, Z, Lw.yaw(1, 0), name="painting_sea_calm", w=0.6, zc=1.8)
    x, y = Lw.p(0.6, 7.9)
    kit.plant(B, x, y, Z, 0.0, kind="ficus", pot="CT_PlasterYellow", h=1.5, seed=2)
    B.thing("lobby_ficus", "board", (*Lw.p(0.95, 7.6), 1.0), Lw.yaw(1, -1), what="plant")
    # right wall: club board over a bench, pram, bike, concierge desk, plants, pictures
    x, y = Rw.p(-0.2, 3.0)
    kit.notice_board(B, x, y, Z, Rw.yaw(-1, 0), w=1.0, zc=1.75, seed=9)
    B.thing("club_notices", "board", (*Rw.p(-0.25, 3.0), 1.75), Rw.yaw(-1, 0), topic="club")
    x, y = Rw.p(-0.45, 3.0)
    kit.bench(B, x, y, Z, Rw.yaw(-1, 0), w=1.15, kind="park")          # clear of the tiled pier
    B.thing("lobby_bench_east", "seat", (*Rw.p(-0.45, 3.0), 0.45 + Z), Rw.yaw(-1, 0), height=0.45)
    _azulejo(B, Rw, 3.95, Z)                                # round 3: six tiled pictures where a poster and a picture hung
    B.thing("lobby_azulejo", "board", (*Rw.p(-0.3, 4.45), 1.65), Rw.yaw(-1, 0), what="azulejo")
    x, y = Rw.p(-0.6, 1.3)
    _pram(B, x, y, Rw.yaw(0, 1))
    bx_, by_ = Rw.p(-0.55, 5.0)
    _bike(B, bx_, by_, math.degrees(math.atan2(Rw.ev[1], Rw.ev[0])))
    x, y = Rw.p(-1.0, 6.9)
    d = kit.office_desk(B, x, y, Z, Rw.yaw(-1, 0), w=1.4, d=0.7)
    x2, y2 = Rw.p(-0.45, 6.9)
    kit.chair(B, x2, y2, Z, Rw.yaw(-1, 0), kind="wood")
    xl, yl = Rw.p(-1.0, 7.4)
    kit.table_lamp(B, xl, yl, d["top"] + Z, 0.0)
    B.thing("concierge_desk", "counter", (*Rw.p(-1.0, 6.9), 1.0), Rw.yaw(-1, 0), role="concierge", service="reception")
    hk.switch(B, "lobby_switch", *Lw.p(0.2, 0.55), Lw.yaw(1, 0), z=Z)
    B.spot("concierge_chair", "seat", (*Rw.p(-0.45, 6.9), Z), Rw.yaw(-1, 0))
    h2.pot_plant(B, *Rw.p(-1.0, 6.45), d["top"] + Z, 0.0, pot="CT_PlasterRed", kind="flower", seed=4)   # the fern was in the wall
    with B.dress("lobby_rain", weather=("rain", "wet")):
        dk.doormat_wet(B, *C.p(mid, 0.8), Z, C.yaw(0, -1))
        dk.umbrella_open(B, *C.p(mid - 1.5, 1.15), Z, 40, seed=1)      # clear of the cross wall (dress audit)
        dk.umbrella_stand(B, *C.p(mid - 2.0, 0.6), Z, 0, n=3, seed=2)
    with B.dress("lobby_paper", weekdays=(0, 1, 2, 3, 4), hours=(8.0, 18.0), chance=0.5):
        kit.newspaper(B, x2, y2, 0.46, Rw.yaw(-1, 0), seed=6)
    # back wall: pictures either side of the rear door, clock, radio shelf
    for k, (nm, w_) in enumerate((("painting_dunes", 0.9), ("painting_pines", 0.9))):
        x, y = C.p(mid + (-1.25 if k == 0 else 1.25), yb)
        kit.picture(B, x, y, Z, C.yaw(0, -1), name=nm, w=w_, zc=1.7)
    x, y = C.p(mid, yb)
    kit.wall_clock(B, x, y, Z, C.yaw(0, -1), zc=2.7, face="clock_1")
    # front wall: hat stand beside the door, mirror
    x, y = C.p(mid + 2.0, 0.7)
    kit.hat_stand(B, x, y, Z, 0.0)
    # 2026-12-11: the season at the door (docs/city_dress.md): coats on the hat stand by the months, a sledge on the
    # front wall and felt boots by the stand in winter
    for nm, months, n in (("winter", (12, 1, 2), 2), ("autumn", (3, 4, 10, 11), 1)):
        with B.dress("stand_" + nm, months=months):
            dk.coats_on_stand(B, x, y, Z, 0.0, season=nm, n=n, seed=7)
    with B.dress("lobby_winter", months=(12, 1, 2), weather_not=("rain",)):
        dk.sledge(B, *C.p(mid - 2.8, 0.3), Z, C.yaw(0, 1))
        dk.boots(B, *C.p(mid + 1.4, 0.55), Z, C.yaw(0, 1), kind="felt", seed=8)
    x, y = C.p(0.75, 0.3)

    # ------------------------------------------------------------ the open bays under the slab (pilotis garden)
    def bay_fr(b):
        return Fr((th[b] + th[b + 1]) / 2)

    # bay 0: chess and a bench
    G = bay_fr(0)
    x, y = G.p(-1.4, 4.2)
    kit.chess_table(B, x, y, Z, G.yaw(0, -1), seed=3)
    for sgn in (-1, 1):
        sx, sy = G.p(-1.4 + sgn * 0.55, 4.2)
        kit.stool(B, sx, sy, Z, G.yaw(-sgn, 0))
        B.thing("garden_chess_west_stool%d" % (sgn + 1), "seat", (sx, sy, 0.45 + Z), G.yaw(-sgn, 0), height=0.45)
    B.thing("garden_chess_west", "play", (x, y, 0.72 + Z), G.yaw(0, -1), what="chess")
    x, y = G.p(1.8, 7.3)
    kit.bench(B, x, y, Z, G.yaw(0, -1), w=1.8, kind="park")
    B.thing("garden_bench_west", "seat", (x, y, 0.45 + Z), G.yaw(0, -1), height=0.45)
    _planter(B, G, -3.0, 7.4, seed=1, z=Z)
    _planter(B, G, 3.1, 2.2, kind="ficus", seed=2, z=Z)
    # bay 2: table tennis, two benches, planters
    G = bay_fr(2)
    x, y = G.p(0.0, 4.4)
    kit.pingpong_table(B, x, y, Z, G.yaw(0, -1))
    B.thing("garden_pingpong", "play", (x, y, 0.76 + Z), G.yaw(0, -1), what="table_tennis")
    for k, u in enumerate((-2.2, 2.2)):
        x, y = G.p(u, 7.6)
        kit.bench(B, x, y, Z, G.yaw(0, -1), w=1.6, kind="park")
        B.thing("garden_bench_mid_%d" % (k + 1), "seat", (x, y, 0.45 + Z), G.yaw(0, -1), height=0.45)
    _planter(B, G, -3.2, 1.6, seed=3, z=Z)
    _planter(B, G, 3.2, 1.6, kind="ficus", seed=4, z=Z)
    x, y = G.p(-3.6, 6.3)
    _pram(B, x, y, G.yaw(1, 0), mat="CT_PlasterGreen")
    B.thing("garden_pram", "board", (*G.p(-3.0, 6.3), 0.8), G.yaw(1, 0), what="pram")
    # bay 4: second chess table, bicycles, planters
    G = bay_fr(4)
    x, y = G.p(0.8, 4.0)
    kit.chess_table(B, x, y, Z, G.yaw(0, -1), seed=5)
    for sgn in (-1, 1):
        sx, sy = G.p(0.8 + sgn * 0.55, 4.0)
        kit.stool(B, sx, sy, Z, G.yaw(-sgn, 0))
        B.thing("garden_chess_east_stool%d" % (sgn + 1), "seat", (sx, sy, 0.45 + Z), G.yaw(-sgn, 0), height=0.45)
    B.thing("garden_chess_east", "play", (x, y, 0.72 + Z), G.yaw(0, -1), what="chess")
    for k in range(3):
        bx_, by_ = G.p(-3.1 + 0.0, 2.0 + 1.0 * k)
        _bike(B, bx_, by_, math.degrees(math.atan2(G.eu[1], G.eu[0])) + (0 if k % 2 else 180), mat=("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterYellow")[k])
    B.thing("garden_bikes", "board", (*G.p(-2.0, 3.0), 0.8), G.yaw(-1, 0), what="bikes")
    x, y = G.p(1.8, 7.5)
    kit.bench(B, x, y, Z, G.yaw(0, -1), w=1.8, kind="park")
    B.thing("garden_bench_east", "seat", (x, y, 0.45 + Z), G.yaw(0, -1), height=0.45)
    _planter(B, G, -2.2, 7.5, seed=5, z=Z)
    _planter(B, G, 3.1, 1.8, kind="ficus", seed=6, z=Z)

    # ------------------------------------------------------------ common room (bay 1)
    _common_room(B, th, Z)
    _caretaker_room(B, th, Z)
    _flat(B, th)
    _flat_studio(B, th)
    _lev_leap(B, th)
    _r7_rooms(B, th)


def _common_room(B, th, Z):
    b = 1
    M = Fr((th[b] + th[b + 1]) / 2)
    Lw, Rw = Fr(th[b]), Fr(th[b + 1])
    yb = BODY - 0.3
    st = M.yaw(0, -1)
    # left party wall: two shelves and the club board
    x, y = Lw.p(0.2, 2.3)
    kit.bookshelf(B, x, y, Z, Lw.yaw(1, 0), w=1.2, h=2.0, topic="local", seed=21)
    B.thing("common_books_local", "shelf", (*Lw.p(0.3, 2.3), 1.3), Lw.yaw(1, 0), topic="local")
    x, y = Lw.p(0.2, 3.7)
    kit.bookshelf(B, x, y, Z, Lw.yaw(1, 0), w=1.2, h=2.0, topic="chess", seed=22)
    B.thing("common_books_chess", "shelf", (*Lw.p(0.3, 3.7), 1.3), Lw.yaw(1, 0), topic="chess")
    x, y = Lw.p(0.2, 5.5)
    kit.notice_board(B, x, y, Z, Lw.yaw(1, 0), w=1.2, zc=1.7, seed=12)
    B.thing("common_notices", "board", (*Lw.p(0.25, 5.5), 1.7), Lw.yaw(1, 0), topic="club")
    # table with four chairs on a round rug
    x, y = M.p(-0.7, 4.2)
    kit.rug(B, x, y, Z, 0.0, w=2.9, d=2.9, name="rug_6")      # r7: a modern rug of the house's time
    kit.table_round(B, x, y, Z, 0.0, r=0.6, h=0.75)
    kit.teapot(B, x, y, 0.75 + Z, 0.0)
    kit.cup(B, x + 0.25, y + 0.1, 0.75 + Z, 0.0)
    for k in range(4):
        a = math.radians(90 * k + 45)
        cx, cy = x + 1.2 * math.cos(a), y + 1.2 * math.sin(a)
        kit.chair(B, cx, cy, Z, math.degrees(math.atan2(x - cx, -(y - cy))), kind="wood")
    with B.dress("common_cups", weekdays=(0, 1, 2, 3, 4, 5, 6), hours=(9.5, 12.0), chance=0.7):
        kit.cup(B, x - 0.3, y - 0.2, 0.75 + Z, 40.0)
        kit.cup(B, x - 0.1, y + 0.35, 0.75 + Z, 200.0)
        dk.plate_crumbs(B, x + 0.2, y - 0.3, 0.75 + Z, 0.0, seed=3)
    B.thing("common_table_seats", "seat", (x - 0.7, y - 0.7, 0.45 + Z), 45.0, height=0.45)
    B.thing("common_table_cards", "play", (x, y, 0.75 + Z), 0.0, what="chess")
    # right side: sofa and coffee table, TV, armchair
    x, y = Rw.p(-0.6, 5.6)
    kit.sofa(B, x, y, Z, Rw.yaw(-1, 0), seats=3, mat="CT_Leather")      # r7: the house's tan leather
    B.thing("common_sofa", "seat", (x, y, 0.45 + Z), Rw.yaw(-1, 0), height=0.45)
    x, y = Rw.p(-1.9, 5.6)
    ct = kit.coffee_table(B, x, y, Z, Rw.yaw(-1, 0))
    kit.newspaper(B, x, y, ct["top"] + Z, 0.0, seed=2)
    x, y = Rw.p(-0.4, 3.2)
    tx, ty = x - 0.12 * Rw.eu[0], y - 0.12 * Rw.eu[1]                    # off the wall (the thing stays where it was)
    tv = kit.table(B, tx, ty, Z, Rw.yaw(-1, 0), w=1.0, d=0.5, h=0.5)
    h2.doily(B, tx, ty, tv["top"] + Z, 0.0, r=0.2)
    kit.tv_set(B, tx, ty, tv["top"] + Z + 0.004, Rw.yaw(-1, 0))
    B.thing("common_tv", "screen", (x, y, 0.9 + Z), Rw.yaw(-1, 0), what="tv")
    hk.switch(B, "common_switch", *Lw.p(0.2, 0.8), Lw.yaw(1, 0), z=Z)
    x, y = Rw.p(-0.7, 2.0)
    x, y = x - 0.25 * Rw.eu[0], y - 0.25 * Rw.eu[1]          # the seat goes with the armchair
    kit.armchair(B, x, y, Z, Rw.yaw(-1, 1), mat="CT_PlasterRed")
    B.thing("common_armchair", "seat", (x, y, 0.45 + Z), Rw.yaw(-1, 1), height=0.45)
    x, y = Rw.p(-0.5, 4.4)
    # back wall: sideboard with a record player under a picture, clock, door side coat rack
    x, y = M.p(-0.7, yb - 0.25)
    sb = kit.table(B, x, y, Z, st, w=1.2, d=0.45, h=0.75)
    kit.record_player(B, x - 0.2, y, sb["top"] + Z, st)
    kit.vase(B, x + 0.35, y, sb["top"] + Z, 0.0, seed=2)
    B.thing("common_record_player", "machine", (x - 0.2, y, sb["top"] + Z + 0.1), st, what="record_player")
    x, y = M.p(-0.7, yb - 0.02)
    kit.picture(B, x, y, Z, st, name="painting_sea_night", w=0.9, zc=1.75)
    x, y = M.p(-0.7, yb - 0.02)              # over the picture, not on the window
    kit.wall_clock(B, x, y, Z, st, zc=2.6, face="clock_3")
    x, y = M.p(-1.6, 7.7)
    kit.hat_stand(B, x, y, Z, 0.0)
    # plants in the corners (the front is glass)
    x, y = Rw.p(-1.7, 0.8)                                  # clear of the V leg
    kit.plant(B, x, y, Z, 0.0, kind="fern", pot="CT_PlasterBlue", h=1.0, seed=7)
    x, y = Rw.p(-0.85, 7.4)
    kit.plant(B, x, y, Z, 0.0, kind="ficus", pot="CT_PlasterRed", h=1.5, seed=8)
    x, y = Lw.p(1.0, 1.6)
    kit.plant(B, x, y, Z, 0.0, kind="fern", pot="CT_PlasterYellow", h=1.0, seed=9)


def _caretaker_room(B, th, Z):
    b = 5
    M = Fr((th[b] + th[b + 1]) / 2)
    Lw, Rw = Fr(th[b]), Fr(th[b + 1])
    yb = BODY - 0.3
    st = M.yaw(0, -1)
    # desk with the caretaker behind it (facing the visitor, toward the street), visitor chair
    x, y = M.p(0.4, 4.3)
    kit.rug(B, x, y, Z, st, w=2.0, d=2.6, name="rug_3")      # r7: a striped rag rug under the desk, not a kilim
    d = kit.office_desk(B, x, y, Z, st, w=1.4, d=0.7)
    cx, cy = M.p(0.4, 5.1)
    kit.chair(B, cx, cy, Z, st, kind="wood")
    vx, vy = M.p(0.4, 3.3)
    kit.chair(B, vx, vy, Z, M.yaw(0, 1), kind="tube", mat="CT_PlasterRed")
    for sp in B.spots:
        if sp["id"] == "caretaker_desk":
            sp["pos"] = [round(cx, 3), round(cy, 3), Z]
            sp["yaw"] = st
    B.thing("caretaker_desk_counter", "counter", (x, y, 1.0), st, role="caretaker", service="reception")
    lx, ly = M.p(-0.05, 4.45)                                    # the repair book, open on the visitor's side
    kit.books_stack(B, lx, ly, d["top"] + Z, st + 15.0, n=1, seed=12)
    B.thing("caretaker_logbook", "board", (*M.p(-0.05, 3.95), d["top"] + 0.1), st, what="logbook")
    B.thing("caretaker_visitor_chair", "seat", (vx, vy, 0.45 + Z), M.yaw(0, 1), height=0.45)
    # left wall: kitchenette, radio shelf, picture
    x, y = Lw.p(0.2, 2.9)
    kit.kitchen_unit(B, x, y, Z, Lw.yaw(1, 0), modules="cupboard,stove,sink", wall_cupboards=False)
    r_ = math.radians(Lw.yaw(1, 0))
    hk.tap_thing(B, "caretaker_tap", x + 0.6 * math.cos(r_), y + 0.6 * math.sin(r_), Lw.yaw(1, 0), z=Z)
    hk.switch(B, "caretaker_switch", *Lw.p(0.2, 1.0), Lw.yaw(1, 0), z=Z)
    hk.kettle(B, "caretaker_kettle", x, y, Lw.yaw(1, 0), z=Z, modules="cupboard,stove,sink")
    kit.samovar(B, *Lw.p(0.4, 2.3), 0.9 + Z, 0.0)
    kit.teapot(B, *Lw.p(0.4, 3.4), 0.9 + Z, 0.0)
    x, y = Lw.p(0.2, 5.0)
    ws = kit.wall_shelf(B, x, y, Z, Lw.yaw(1, 0), w=0.9, zt=1.3, props=False)
    kit.radio(B, *Lw.p(0.3, 5.0), 1.3 + Z, Lw.yaw(1, 0))
    B.thing("caretaker_radio", "machine", (*Lw.p(0.3, 5.0), 1.45), Lw.yaw(1, 0), what="jukebox")
    x, y = Lw.p(0.2, 6.3)
    kit.picture(B, x, y, Z, Lw.yaw(1, 0), name="painting_portrait", w=0.5, zc=1.7)
    x, y = Lw.p(0.2, 7.3)                                       # round 3: the bench vice under the tool wall
    _tool_wall(B, x, y, Z, Lw.yaw(1, 0))
    B.thing("caretaker_tools", "board", (*Lw.p(0.6, 7.0), 1.5), Lw.yaw(1, 0), what="tools")
    B.thing("caretaker_vice", "craft", (*Lw.p(0.75, 7.75), 0.95), Lw.yaw(1, 0), what="vice")
    x, y = M.p(-1.9, 7.8)
    _mop_bucket(B, x, y, Z)
    B.thing("caretaker_mop", "board", (x, y, 0.5), st, what="mop")
    x, y = Lw.p(0.2, 4.0)
    kit.picture(B, x, y, Z, Lw.yaw(1, 0), name="painting_sea_storm", w=0.7, zc=2.0)
    # right wall: cot, wardrobe, key and rules board, shelf
    x, y = Rw.p(-0.55, 6.9)
    bx_, by_ = Rw.p(-0.82, 6.72)
    kit.bed(B, bx_, by_, Z, st, size="single", blanket="CT_PlasterGrey")   # off the wall (its thing with it)
    B.thing("caretaker_cot", "bed", (bx_, by_, 0.5 + Z), st, rest="private", height=0.5)
    x, y = Rw.p(-0.5, 2.5)
    kit.wardrobe(B, x, y, Z, Rw.yaw(-1, 0), w=1.0)
    x, y = Rw.p(-0.2, 6.9)
    kit.picture(B, x, y, Z, Rw.yaw(-1, 0), name="painting_sea_night", w=0.8, zc=1.9)
    x, y = Rw.p(-0.2, 5.3)
    kit.poster(B, x, y, Z, Rw.yaw(-1, 0), name="poster_sun_1", w=0.5, zc=1.6)
    x, y = Rw.p(-0.2, 4.2)
    kit.notice_board(B, x, y, Z, Rw.yaw(-1, 0), w=1.0, zc=1.7, seed=4)
    B.thing("caretaker_rules", "board", (*Rw.p(-0.25, 4.2), 1.7), Rw.yaw(-1, 0), topic="rules")
    x, y = Rw.p(-0.2, 5.3)
    # door side
    x, y = M.p(-1.0, yb - 0.2)
    kit.shoe_rack(B, x, y, Z, st, w=0.8)
    x, y = M.p(0.6, 7.7)
    kit.hat_stand(B, x, y, Z, 0.0)
    x, y = M.p(-0.1, yb - 0.005)             # between the door and the window, not on the glass
    kit.wall_clock(B, x, y, Z, st, zc=2.5, face="clock_2")
    x, y = M.p(-1.6, 1.0)
    kit.plant(B, x, y, Z, 0.0, kind="cactus", pot="CT_PlasterYellow", h=0.8, seed=3)
    x, y = Rw.p(-1.75, 0.8)                                 # clear of the V leg
    kit.plant(B, x, y, Z, 0.0, kind="ficus", pot="CT_PlasterBlue", h=1.4, seed=5)
    x, y = Rw.p(-0.2, 1.5)
    _key_board(B, x, y, Z, Rw.yaw(-1, 0))
    B.thing("caretaker_keys", "board", (*Rw.p(-0.25, 1.5), 1.6), Rw.yaw(-1, 0), what="keys")


def _flat(B, th):
    """Flat 1-01 (storey 1, bay 0, door on the gallery at the left end of the back wall): the home of Lev Markovich,
    a retired painter. Studio living: easel and paint by the window, pictures everywhere, books on art and poetry,
    a record player, a kitchenette on the back wall, a narrow bed."""
    Z = ZS[0] + 0.005
    M = Fr((th[0] + th[1]) / 2)
    Lw, Rw = Fr(th[0]), Fr(th[1])
    yb = BODY - 0.3
    st, into = M.yaw(0, -1), M.yaw(0, 1)
    # (leap pass: the room's light is the абажур over the round table, hung by _lev_leap)
    # window corner: easel, paint table, stool, plants
    x, y = M.p(-2.2, 1.9)
    for nm, days, cv in (("mon", (0,), "canvas_blank"), ("tue", (1, 2), "painting_sea_calm"),
                         ("thu", (3, 4, 5), "painting_sea_storm"), ("sun", (6,), "painting_sea_night")):
        with B.dress("okada_canvas_" + nm, weekdays=days):
            kit.easel(B, x, y, Z, into, canvas=cv, seed=3)
    B.thing("flat_easel", "craft", (x, y, ZS[0] + 1.2), into, what="easel")
    x, y = M.p(-0.9, 1.4)
    pt = kit.table(B, x, y, Z, into, w=0.8, d=0.5, h=0.75)
    kit.paint_jars(B, x - 0.1, y, pt["top"], 0.0)
    B.thing("flat_paints", "board", (*M.p(-0.9, 1.75), pt["top"] + 0.1), into, what="paints")
    B.thing("flat_view", "board", (*M.p(0.9, 0.55), ZS[0] + 1.5), into, what="view")
    kit.cup(B, x + 0.25, y, pt["top"], 0.0)
    x, y = M.p(-2.2, 1.0)
    kit.stool(B, x, y, Z, 0.0)
    x, y = M.p(-3.5, 1.35)
    kit.plant(B, x, y, Z, 0.0, kind="fern", pot="CT_PlasterYellow", h=1.0, seed=31)
    x, y = M.p(3.8, 1.3)
    kit.plant(B, x, y, Z, 0.0, kind="ficus", pot="CT_PlasterRed", h=1.4, seed=32)  # 2026-12-22: clear of the drapes
    x, y = M.p(0.0, 0.3)
    kit.picture(B, x, y, Z, into, name="painting_sea_storm", w=0.5, zc=1.5)
    # sitting by the window: armchair, lamp, round rug
    x, y = M.p(1.6, 2.7)
    kit.rug(B, x, y, Z, 0.0, w=2.2, d=2.8, name="rug_1")      # r7: a worn kilim, not the town's rainbow
    x, y = M.p(2.4, 1.7)
    kit.armchair(B, x, y, Z, st, mat="CT_PlasterYellow")
    B.thing("flat_armchair", "seat", (x, y, ZS[0] + 0.45), st, height=0.45)
    x, y = M.p(3.3, 2.6)
    kit.floor_lamp(B, x, y, Z, 0.0, light=True)          # 2026-12-22: his reading corner lit (one more lamp)
    # right wall: sofa under a big picture, coffee table, sideboard with the record player
    x, y = Rw.p(-0.5, 4.8)
    kit.sofa(B, x, y, Z, Rw.yaw(-1, 0), seats=3, mat="CT_PlasterBlue")       # r7: faded ultramarine, his flattest tube
    B.thing("flat_sofa", "seat", (x, y, ZS[0] + 0.45), Rw.yaw(-1, 0), height=0.45)
    x, y = Rw.p(-0.2, 4.8)
    kit.picture(B, x, y, Z, Rw.yaw(-1, 0), name="painting_abstract", w=1.2, zc=1.8)
    B.thing("flat_paintings", "board", (*Rw.p(-0.25, 4.8), ZS[0] + 1.8), Rw.yaw(-1, 0), topic="painting")
    x, y = Rw.p(-1.8, 4.8)
    ct = kit.coffee_table(B, x, y, Z, Rw.yaw(-1, 0))
    ct_pos = (x + (Rw.eu[0]) * -0.3, y + Rw.eu[1] * -0.3)           # a free corner of the coffee table
    kit.books_stack(B, x, y, ct["top"], 0.0, n=3, seed=4)
    x, y = Rw.p(-0.3, 7.0)
    sb = kit.table(B, x, y, Z, Rw.yaw(-1, 0), w=1.2, d=0.45, h=0.75)
    kit.record_player(B, x, y - 0.2, sb["top"], Rw.yaw(-1, 0))
    kit.vase(B, x, y + 0.35, sb["top"], 0.0, seed=7)
    B.thing("flat_record_player", "machine", (x, y - 0.2, sb["top"] + 0.1), Rw.yaw(-1, 0), what="record_player")
    x, y = Rw.p(-0.2, 7.0)
    kit.picture(B, x, y, Z, Rw.yaw(-1, 0), name="painting_portrait", w=0.5, zc=1.8)
    # left wall: shelves, wardrobe, shoes, hat stand by the door
    for k, (v, tp) in enumerate(((2.4, "art"), (3.8, "poetry"))):
        x, y = Lw.p(0.3, v)
        kit.bookshelf(B, x, y, Z, Lw.yaw(1, 0), w=1.3, h=2.0, topic=tp, seed=41 + k)
        B.thing("flat_books_%s" % tp, "shelf", (*Lw.p(0.4, v), ZS[0] + 1.3), Lw.yaw(1, 0), topic=tp)
    x, y = Lw.p(0.3, 5.0)
    kit.wardrobe(B, x, y, Z, Lw.yaw(1, 0), w=1.0)
    hk.wardrobe_thing(B, "flat_wardrobe", x, y, Lw.yaw(1, 0), z=Z)
    x, y = Lw.p(0.3, 6.1)
    kit.shoe_rack(B, x, y, Z, Lw.yaw(1, 0), w=0.6)
    x, y = Lw.p(0.55, 7.05)
    kit.hat_stand(B, x, y, Z, 0.0)
    dk.coats_on_stand(B, x, y, Z, 0.0, season="autumn", n=1, seed=33)
    # bed with a bedside table under pictures, kitchenette and a table for two on the back wall side
    x, y = M.p(-0.5, 7.15)
    kit.bed(B, x, y, Z, st, size="single", blanket="CT_PlasterYellow")
    B.thing("flat_bed", "bed", (x, y, ZS[0] + 0.5), st, rest="private", height=0.5)
    x, y = M.p(-1.4, 7.85)
    kit.bedside_table(B, x, y, Z, st, lamp=True)
    hk.photo_frame(B, "flat_photo", x, y, st, z=Z)
    x, y = M.p(-0.5, yb - 0.015)
    kit.picture(B, x, y, Z, st, name="painting_dunes", w=0.8, zc=1.85)
    x, y = M.p(-1.7, yb - 0.04)             # the back wall is a chord: 2 cm per metre off the centre (else the canvas sinks in)
    kit.picture(B, x, y, Z, st, name="painting_pines", w=0.6, zc=1.8)
    x, y = M.p(2.4, 8.0)
    kit.kitchen_unit(B, x, y, Z, st, modules="cupboard,stove,sink,fridge", wall_cupboards=False)
    hk.cupboard_thing(B, "flat_cupboard", x, y, st, z=Z, modules="cupboard,stove,sink,fridge", k=0)
    hk.kettle(B, "flat_kettle", x, y, st, z=Z, modules="cupboard,stove,sink,fridge")
    r_ = math.radians(st)
    hk.tap_thing(B, "flat_tap", x + 0.3 * math.cos(r_), y + 0.3 * math.sin(r_), st, z=Z)
    hk.switch(B, "flat_switch", *Lw.p(0.2, 6.4), Lw.yaw(1, 0), z=Z)
    hk.window_latch(B, "flat_window", M.p(-2.2, 0.0), z=ZS[0], reach=3.0)
    kit.samovar(B, *M.p(1.5, 8.0), ZS[0] + 0.9, 0.0)
    kit.teapot(B, *M.p(2.6, 8.0), ZS[0] + 0.9, 0.0)
    x, y = M.p(0.9, 6.0)
    tb = kit.table_round(B, x, y, Z, 0.0, r=0.45, h=0.75)
    kit.plates(B, x, y, tb["top"], 0.0, n=2)
    hk.note_left(B, "flat_note", x + 0.22, y + 0.2, tb["top"])
    for sgn, fy_ in ((-1, into), (1, st)):
        cx, cy = M.p(0.9, 6.0 + sgn * 0.75)
        kit.chair(B, cx, cy, Z, fy_, kind="wood")
    B.thing("flat_dining_seat", "seat", (*M.p(0.9, 5.25), ZS[0] + 0.45), into, height=0.45)
    x, y = M.p(3.7, yb - 0.08)
    kit.wall_clock(B, x, y, Z, st, zc=2.1, face="clock_2")
    # ---- lived-in sets (docs/city_dress.md): Okada's mornings, his flowers, a book on the sofa, boots by the door
    with B.dress("okada_breakfast", weekdays=(0, 1, 2, 3, 4), hours=(8.0, 11.0)):
        dk.plate_crumbs(B, *M.p(0.9 - 0.2, 6.0 + 0.1), tb["top"], 0.0, seed=1)
        kit.cup(B, *M.p(0.9 + 0.22, 6.0 - 0.05), tb["top"], 0.0)
        kit.newspaper(B, *ct_pos, ct["top"], 0.0, seed=5)
    with B.dress("okada_weekend", weekdays=(5, 6), hours=(9.5, 13.0)):
        dk.plate_crumbs(B, *M.p(0.9 - 0.2, 6.0 + 0.1), tb["top"], 90.0, seed=2)
        kit.teapot(B, *M.p(0.9 + 0.2, 6.0 - 0.05), tb["top"], 0.0)
        kit.glass(B, *M.p(0.9 + 0.05, 6.0 - 0.28), tb["top"], 0.0)
    for nm, (a, b) in (("fresh", (0, 4)), ("wilt", (4, 6)), ("empty", (6, 7))):
        vx, vy = Rw.p(-1.8, 5.1)
        with B.dress("okada_flowers_" + nm, phase=(7, a, b)):
            if nm == "wilt":
                dk.vase_wilted(B, vx, vy, ct["top"], 0.0, seed=8)
            else:
                kit.vase(B, vx, vy, ct["top"], 0.0, flowers=(nm == "fresh"), seed=8)
    with B.dress("okada_book", chance=0.5):
        dk.book_face_down(B, *Rw.p(-0.55, 4.35), Z + 0.45, Rw.yaw(-1, 0) + 90.0, seed=2)
    for nm, months, kind in (("winter", (12, 1, 2), "felt"), ("mild", (3, 4, 5, 9, 10, 11), "rubber"),
                             ("summer", (6, 7, 8), "sandals")):
        with B.dress("okada_boots_" + nm, months=months):
            dk.boots(B, *Lw.p(1.3, 6.15), Z, Lw.yaw(1, 0), kind=kind, seed=6)


def _flat_studio(B, th):
    """2026-12-22 homes pass: flat 1-01 reads as a painter's home at a glance: drapes at the two street windows and
    geraniums on the sills, a paint-spattered sheet under the easel and a taboret of brushes, a still life set up on a
    little table, canvases leaning on the wall between the windows, more pictures (no atlas picture twice in the room),
    his family over the shoe rack, a throw and slippers at the bed, a rug beside it, a pan and a towel at the stove."""
    Z = ZS[0] + 0.005
    M = Fr((th[0] + th[1]) / 2)
    Lw, Rw = Fr(th[0]), Fr(th[1])
    yb = BODY - 0.3
    st, into = M.yaw(0, -1), M.yaw(0, 1)
    # ---- the street windows: drapes, geraniums on the sills
    for k, u in enumerate((-2.15, 2.15)):
        h2.soft_curtains(B, *M.p(u, 0.3), Z, into, w=3.1, h=2.35, mat=("CT_PlasterRed", "CT_PlasterYellow")[k], open_=0.62)
        for j, du in enumerate((-0.9, 0.95)):
            h2.pot_plant(B, *M.p(u + du, 0.17), ZS[0] + 0.805, 0.0, pot=("CT_PlasterRed", "CT_TileWhite")[(j + k) % 2],
                         kind=("geranium", "tuft", "cactus", "geranium")[2 * k + j], seed=5 + 2 * k + j)
    # ---- the easel corner: a dust sheet, a taboret of brushes
    h2.drop_cloth(B, *M.p(-2.2, 1.75), Z, into, w=1.5, d=1.3, seed=4)
    tx, ty = M.p(-3.05, 2.35)
    tb = kit.stool(B, tx, ty, Z, into)
    h2.jars_brushes(B, tx, ty, Z + 0.45, into, seed=2)
    # ---- the still life on a little table, its picture on the wall beside the window
    sx, sy = M.p(-1.05, 3.45)
    sl = kit.table(B, sx, sy, Z, into, w=0.6, d=0.6, h=0.72)
    h2.still_life(B, sx, sy, sl["top"], into, cloth="CT_TileWhite", seed=6)
    # round 11: the still life is looked at, and its apple nudged (tools/city/content/x_touch_r11.json r11_t4_still_life)
    B.thing("flat_still_life", "board", (sx, sy, sl["top"] + 0.12), into, topic="still_life")
    kit.picture(B, *Lw.p(0.3, 1.05), Z, Lw.yaw(1, 0), name="painting_still_life", w=0.55, zc=1.75)
    h2.canvases(B, *M.p(0.0, 0.32), Z, into, n=4, seed=8)
    kit.picture(B, *Rw.p(-0.2, 2.9), Z, Rw.yaw(-1, 0), name="painting_lighthouse", w=0.5, zc=1.75)
    h2.photo_wall(B, *Lw.p(0.3, 6.1), Z, Lw.yaw(1, 0), zc=1.8, n=5, w=0.75, seed=23)
    h2.cushion_pair(B, *Rw.p(-0.3, 4.8), Z + 0.45, Rw.yaw(-1, 0), gap=1.35, mats=("CT_PlasterYellow", "CT_PlasterRed"))
    # ---- the bed: a throw at its foot, a rug beside it with his slippers
    h2.throw(B, *M.p(-0.5, 6.5), Z + 0.53, st, w=1.04, d=0.42, mat="CT_PlasterBlue", stripe="CT_PlasterYellow")
    kit.rug(B, *M.p(-1.35, 6.75), Z, st, w=0.75, d=1.3, name="rug_2")
    h2.slippers(B, *M.p(-1.3, 6.6), Z + 0.008, M.yaw(-1, 0), mat="CT_PlasterRed")
    # ---- the kitchen in use, a calendar by the bed
    h2.kitchen_life(B, *M.p(2.4, 8.0), Z, st, "cupboard,stove,sink,fridge", board=False, towel_mat="CT_PlasterGreen", seed=8)
    h2.wall_calendar(B, *M.p(0.65, yb - 0.03), Z, st, zc=1.6, head="CT_PlasterBlue")


# ====================================================================== round 3 (2026-12-12): the house answers the touch
# Shut doors of real neighbours on the gallery (PeopleData/townsfolk.json homes P-T4H1/<flat>): a brass name plate beside
# the door leaf and the thing door_<flat> before it (act in x_p_t4h1.json: the plate, then the sound of the hour).
NAMED = ("1-02", "1-03", "2-05", "3-02", "4-01")


def _neighbour_door(B, Fb, du0, z0, fid):
    if fid not in NAMED:
        return
    u0 = du0 + DOOR_W + 0.1
    lbox(B.detail, "CT_Brass", Fb, u0, u0 + 0.2, 0.0, 0.012, z0 + 1.45, z0 + 1.57, faces="YxXzZ")
    a = Fb.to_building((du0 + DOOR_W / 2, 0.0, 0.0))
    b = Fb.to_building((du0 + DOOR_W / 2, 1.0, 0.0))
    yaw = math.degrees(math.atan2(b[0] - a[0], -(b[1] - a[1]))) % 360.0
    x, y, _ = Fb.to_building((du0 + DOOR_W / 2, 0.12, 0.0))
    B.thing("door_%s" % fid.replace("-", "_"), "door", (x, y, z0 + 1.35), yaw, to="flat")


def _key_board(B, x, y, z, yaw):
    """A plywood key board with three rows of hooks and the flats' keys on brass tags."""
    p = kit._P(B, x, y, z, yaw, "key_board")
    p.kind = "wall"
    p.box("CT_Wood", -0.32, 0.32, -0.02, 0.0, 1.38, 1.84, f="xXyzZ")
    rnd = random.Random(1212)
    for r in range(3):
        zr = 1.74 - r * 0.14
        for c in range(7):
            xc = -0.27 + c * 0.09
            p.rod("CT_Steel", (xc, -0.02, zr), (xc, -0.05, zr + 0.01), 0.006, 3)
            if rnd.random() < 0.8:
                p.box("CT_Brass", xc - 0.012, xc + 0.012, -0.052, -0.046, zr - 0.075, zr - 0.01, f="xXyYzZ")
    return p.done()


def _tool_wall(B, x, y, z, yaw):
    """A workbench with a bench vice under a pegboard of tools (hammer, saw, spanners, a coil of wire)."""
    p = kit._P(B, x, y, z, yaw, "tool_wall")
    p.kind = "furniture"
    p.box("CT_Wood", -0.6, 0.6, -0.6, 0.0, 0.84, 0.9, f="xXyYzZ")                  # bench top
    for sx in (-0.55, 0.55):
        for sy in (-0.55, -0.05):
            p.box("CT_Wood", sx - 0.03, sx + 0.03, sy - 0.03, sy + 0.03, 0.0, 0.84, f="xXyY")
    p.box("CT_Wood", -0.58, 0.58, -0.55, -0.05, 0.18, 0.21, f="xXyYzZ")            # shelf under it
    p.box("CT_Steel", 0.32, 0.5, -0.62, -0.5, 0.9, 1.0, f="xXyYzZ")                # the vice: fixed jaw
    p.box("CT_Steel", 0.32, 0.5, -0.72, -0.65, 0.9, 1.0, f="xXyYzZ")               # moving jaw
    p.rod("CT_Steel", (0.41, -0.62, 0.95), (0.41, -0.86, 0.95), 0.016, 4, caps=True)
    p.rod("CT_Steel", (0.34, -0.86, 0.95), (0.48, -0.86, 0.95), 0.01, 3, caps=True)
    p.box("CT_Wood", -0.6, 0.6, -0.015, 0.0, 1.15, 1.95, f="xXyzZ")                # pegboard
    p.rod("CT_Wood", (-0.45, -0.04, 1.75), (-0.45, -0.04, 1.45), 0.025, 4, caps=True)  # hammer
    p.box("CT_Steel", -0.5, -0.4, -0.06, -0.02, 1.73, 1.79, f="xXyYzZ")
    p.slab("CT_Steel", (-0.3, -0.02, 1.35), (0.0, -0.02, 1.4), (0.0, -0.02, 1.52), (-0.3, -0.02, 1.48), 0.004)  # saw blade
    p.rod("CT_Wood", (0.0, -0.03, 1.4), (0.08, -0.03, 1.52), 0.03, 4, caps=True)
    for k in range(4):                                                               # spanners
        xs = 0.15 + k * 0.07
        p.rod("CT_Steel", (xs, -0.025, 1.82), (xs, -0.025, 1.6 - k * 0.03), 0.012, 3, caps=True)
    p.cyl("CT_SteelRed", 0.48, -0.05, 1.3, 1.36, 0.09, 8)                            # coil of wire
    kit.tools(B, *_loc(x, y, yaw, -0.25, -0.3), z + 0.9, yaw)
    return p.done()


def _loc(x, y, yaw, lx, ly):
    a = math.radians(yaw)
    return (x + lx * math.cos(a) - ly * math.sin(a), y + lx * math.sin(a) + ly * math.cos(a))


def _mop_bucket(B, x, y, z):
    p = kit._P(B, x, y, z, 0.0, "mop_bucket")
    p.kind = "prop"
    p.lathe("CT_SteelWhite", 0, 0, [(0.13, 0.0), (0.16, 0.3)], 10, top=False)
    p.cyl("CT_ConcreteDark", 0, 0, 0.2, 0.22, 0.145, 10)
    p.rod("CT_Steel", (-0.16, 0.0, 0.3), (0.0, 0.0, 0.42), 0.006, 3)
    p.rod("CT_Steel", (0.0, 0.0, 0.42), (0.16, 0.0, 0.3), 0.006, 3)
    p.rod("CT_Wood", (0.02, 0.03, 0.12), (0.12, 0.25, 1.3), 0.03, 5, caps=True)       # the mop leaning on the wall
    p.cyl("CT_Paper", 0.02, 0.03, 0.05, 0.2, 0.06, 6)
    return p.done()


def _azulejo(B, fr, v0, Z):
    """The lobby's azulejo panel: six blue-and-white pictures in a white tile frame on the east wall (its thing reads them)."""
    for i in range(3):
        for j in range(2):
            x, y = fr.p(-0.2, v0 + 0.5 * i)
            kit.mosaic_panel(B, x, y, Z, fr.yaw(-1, 0), name="tile_%d" % (i * 2 + j), w=0.44, h=0.44, zc=1.42 + 0.5 * j)


# ================================================================================================ leap pass (2026-12-22, round 3)
# Lev Markovich's studio was "a wide, dim room": bare walls, a grey floor, one ceiling box. Now the walls are a painter's
# cream over a deep green dado with a picture rail (his pictures hang from it), the floor herringbone parquet clipped to
# the room's slightly fanned plan, the ceiling cream; the light is where he lives: an абажур low over the round table (the
# room's lamp, evenings), a work lamp over the still life and the easel, the bedside lamp's pool; a folding screen hides
# the bed from the room, a rug gathers the sofa, the coffee table and the record player into a corner to sit in.
def _lev_leap(B, th):
    m = B.detail
    mid = (th[0] + th[1]) / 2
    segs = [(0, 0, th[0], mid), (0, 1, mid, th[1])]          # flat 1-01 is bay 0: two front and two back chords
    F = h2.Fr()
    z0, z1 = ZS[0], ZS[1] - SL
    Z = z0 + 0.005
    M = Fr((th[0] + th[1]) / 2)
    Rw = Fr(th[1])
    st, into = M.yaw(0, -1), M.yaw(0, 1)
    sc = dict(lower="CT_Wood", upper="fabric_3", frieze="CT_ShipCream", dado=1.05, prail=2.25, rail="CT_Wood", tile=0.55)   # r7: Asya's paper

    def off(a, b, d):
        """The chord a -> b moved d to its left (into the room)."""
        L = math.dist(a, b)
        n = (-(b[1] - a[1]) / L, (b[0] - a[0]) / L)
        return (a[0] + n[0] * d, a[1] + n[1] * d), (b[0] + n[0] * d, b[1] + n[1] * d)
    corners_f, corners_b = [], []
    for (b, k, a, c) in segs:
        if b != 0:
            continue
        p0, p1 = P(R, a), P(R, c)
        fa, fb = off(p0, p1, WALL)
        L = math.dist(p0, p1)
        h2.wall_finish(m, F, fa, fb, z0, z1, [(0.6, L - 0.6, 0.8, 2.05)], **sc)
        q0, q1 = P(RB, c), P(RB, a)
        ba, bb_ = off(q0, q1, WALL)
        Lb = math.dist(q0, q1)
        holes = [(Lb - 1.9, Lb - 1.9 + DOOR_W, 0.0, DOOR_H)] if k == 0 else [(1.4, 2.7, 1.0, 2.0)]
        h2.wall_finish(m, F, ba, bb_, z0, z1, holes, **sc)
        corners_f += [fa, fb]
        corners_b += [bb_, ba]
    t0, t1 = th[0], th[1]
    tg0 = tang(t0)
    la = (P(RB - WALL, t0)[0] + tg0[0] * 0.3, P(RB - WALL, t0)[1] + tg0[1] * 0.3)
    lb = (P(R + WALL, t0)[0] + tg0[0] * 0.3, P(R + WALL, t0)[1] + tg0[1] * 0.3)
    h2.wall_finish(m, F, la, lb, z0, z1, **sc)
    h2.wall_finish(m, F, P(R + WALL, t1), P(RB - WALL, t1), z0, z1, **sc)
    # floor and ceiling over the room's polygon (front chords left to right, back chords right to left)
    loc = lambda p: ((p[0] - M.o[0]) * M.eu[0] + (p[1] - M.o[1]) * M.eu[1], (p[0] - M.o[0]) * M.ev[0] + (p[1] - M.o[1]) * M.ev[1])
    poly = [lb, corners_f[1], P(R + WALL, t1), P(RB - WALL, t1), corners_b[1], la]
    lp = [loc(q) for q in poly]
    if sum(lp[i][0] * lp[(i + 1) % len(lp)][1] - lp[(i + 1) % len(lp)][0] * lp[i][1] for i in range(len(lp))) < 0:
        lp = lp[::-1]
    us, vs = [q[0] for q in lp], [q[1] for q in lp]
    MF = h2.Fr(M.o, M.eu, M.ev)
    h2.herringbone(m, MF, (min(us), min(vs), max(us), max(vs)), z0 + 0.003, seed=21, along="v", bb=0.0, clip=lp)
    wp = [(*q, z1 - 0.004) for q in poly]
    h2._ft(m, "CT_Paper", wp, (0.0, 0.0, -1.0))
    # ---- light: the абажур over the round table (the room's lamp, on from dusk), the work lamp over the still life,
    # the bedside lamp
    tx, ty = M.p(0.9, 6.0)
    h2.abazhur(B, tx, ty, z1, drop=1.0, r=0.38, mat="CT_PlasterRed", fringe="CT_PlasterYellow", light=True, lumens=720,
               colour="#FFB066", radius=5.5, kind="public")      # r7: the room's one warm heart; the corners stay dusky
    # r9: "public" (the house's hours, 8..21), so the room is lit on a dark morning and dark at 3 h; was lobby 950 r7.5
    h2.tablecloth(B, tx, ty, z0 + 0.755, 0.0, w=0.9, d=0.9, drop=0.3, cell="fabric_3", mat="CT_ShipCream", round_=True,
                  lace="CT_TileWhite")
    wx, wy = M.p(-1.6, 2.7)
    kit.pendant(B, wx, wy, z1, drop=0.8, kind="cone")
    h2.ceiling_rose(B, wx, wy, z1, r=0.14)
    B.lamp((wx, wy, z1 - 0.75), lumens=360, colour="#EEF0FF", kind="lobby", radius=3.6, fixture=False)   # r7: a cold north light on the work
    # r9: the one light left on at night (dusk to dawn): he paints the night sea; was 420 #F2F2FF r4.0
    B.lamp((*M.p(-1.4, 7.85), Z + 0.9), lumens=140, colour="#FFA860", kind="public", radius=3.0, fixture=False)   # r9: was lobby
    # ---- the bed behind a folding screen; the sitting corner on a rug
    kit.screen_divider(B, *M.p(-0.75, 5.65), Z, into, mat="fabric_5")
    kit.rug(B, *Rw.p(-1.25, 4.8), Z + 0.004, Rw.yaw(-1, 0), w=2.4, d=2.0, name="rug_3", seed=3)
    h2.picture_light(B, *Rw.p(-0.2, 4.8), Z, Rw.yaw(-1, 0), zc=2.35, w=0.6)


# ================================================================================================ round 7 (2026-12-23): owners
# Three rooms that must never be confused on a sheet:
#  * Lev Markovich Okada, 1-01 (an old painter, a widower, eyes going; paints the same window a thousand times, sunsets
#    over sunsets): Asya's faded flower paper over a dark panelled dado, a salon hang of small sunset studies so close
#    the paper hardly shows, a checked spread spotted with paint, paint drips round the easel, a pale path walked into
#    the parquet from the door to the easel; one warm abazhur over the table, a cold north light on the work, dusk in
#    the corners.
#  * Toivo Asanov, the caretaker (Finnish, practical, mops the lobby every hour in the rain, tools on chalk outlines):
#    a service room in oil paint, blue to 1.5 m with a dark line, cream above; red quarry tiles worn pale from the back
#    door to the desk and the bench, an oil stain under the vice; a caged workshop lamp hard over the bench and a
#    green enamel shade over the repair book, the rest dim; a grey army blanket, a striped rag rug, the cleaning rota.
#  * The residents' common room (the house of 1957: azulejos, chess, tea): blue hex tiles to 1.2 m, mustard above,
#    a terrazzo floor; a big red shade low over the tea table, the TV corner dim; a tan leather sofa.
def _bay_geom(b, z0, side_off):
    """Inner wall lines of bay b at floor z0: walls [(a, b, holes, kind)], the floor polygon (world), the bay frame M.
    side_off = (left, right) inner-face offsets of the side walls from their radial lines (into the room)."""
    a0, a1 = TH(b), TH(b + 1)
    mid = (a0 + a1) / 2
    ground = z0 < 0.5
    walls = []

    def off(a, b_, d):
        L = math.dist(a, b_)
        n = (-(b_[1] - a[1]) / L, (b_[0] - a[0]) / L)
        return (a[0] + n[0] * d, a[1] + n[1] * d), (b_[0] + n[0] * d, b_[1] + n[1] * d)
    for k, (a, c) in enumerate(((a0, mid), (mid, a1))):
        p0, p1 = P(R, a), P(R, c)
        L = math.dist(p0, p1)
        fa, fb = off(p0, p1, WALL)
        walls.append((fa, fb, [(0.6, L - 0.6, 0.35, 2.75)] if ground else [(0.6, L - 0.6, 0.8, 2.05)], "front"))
        q0, q1 = P(RB, c), P(RB, a)
        Lq = math.dist(q0, q1)
        ba, bb = off(q0, q1, WALL)
        if k == 0:
            holes = [(Lq - 1.9, Lq - 1.9 + DOOR_W, 0.0, DOOR_H)]
        else:
            holes = [(1.0, 2.8, 0.7, 2.4)] if ground else [(1.4, 2.7, 1.0, 2.0)]
        walls.append((ba, bb, holes, "back"))
    tl, tr = tang(a0), tang(a1)
    L0, L1 = side_off
    la = (P(RB - WALL, a0)[0] + tl[0] * L0, P(RB - WALL, a0)[1] + tl[1] * L0)
    lb = (P(R + WALL, a0)[0] + tl[0] * L0, P(R + WALL, a0)[1] + tl[1] * L0)
    ra = (P(R + WALL, a1)[0] - tr[0] * L1, P(R + WALL, a1)[1] - tr[1] * L1)
    rb = (P(RB - WALL, a1)[0] - tr[0] * L1, P(RB - WALL, a1)[1] - tr[1] * L1)
    walls.append((la, lb, [], "left"))
    walls.append((ra, rb, [], "right"))
    poly = [lb, P(R + WALL, mid), ra, rb, P(RB - WALL, mid), la]
    return walls, poly, Fr(mid)


def _local_clip(M, poly, shrink=0.0):
    loc = lambda q: ((q[0] - M.o[0]) * M.eu[0] + (q[1] - M.o[1]) * M.eu[1], (q[0] - M.o[0]) * M.ev[0] + (q[1] - M.o[1]) * M.ev[1])
    lp = [loc(q) for q in poly]
    if sum(lp[i][0] * lp[(i + 1) % len(lp)][1] - lp[(i + 1) % len(lp)][0] * lp[i][1] for i in range(len(lp))) < 0:
        lp = lp[::-1]
    return lp


def _r7_rooms(B, th):
    m = B.detail
    F0 = r7.Fr()
    # ------------------------------------------------------------ Lev Markovich Okada, 1-01
    z0 = ZS[0]
    Z = z0 + 0.005
    M = Fr((th[0] + th[1]) / 2)
    Rw, Lw = Fr(th[1]), Fr(th[0])
    st = M.yaw(0, -1)
    # the salon hang on the party wall round the big picture, the lighthouse and the portrait (wall face at u = 0)
    vc = 4.5

    def lv(v0, v1, z_0, z_1):
        return (-(v1 - vc), -(v0 - vc), z_0, z_1)
    avoid = [lv(2.55, 3.25, 1.3, 2.2), lv(4.05, 5.55, 0.0, 2.6), lv(6.65, 7.35, 1.35, 2.3), lv(6.3, 7.7, 0.0, 1.15),
             lv(3.6, 6.0, 0.0, 0.98)]
    r7.salon_hang(B, *Rw.p(-0.007, vc), Z, Rw.yaw(-1, 0), 7.2, (1.18, 1.56, 1.96), avoid=avoid, seed=1113, wmin=0.26, wmax=0.42, gap=0.05)
    # over the bookcases and the photo wall on the end wall: a second, sparser row under the picture rail
    r7.salon_hang(B, *Lw.p(0.307, 3.9), Z, Lw.yaw(1, 0), 3.4, (2.11,), seed=1114, wmin=0.16, wmax=0.22, gap=0.09)
    # the bed: a checked spread spotted with paint (he falls asleep in his work shirt)
    bx, by = M.p(-0.5, 7.15)
    r7.bedspread(B, bx, by, Z, st, cell="fabric_2", w=1.0, y0=-1.0, y1=0.34, top=0.525, side="CT_PlasterGreen")
    rnd = random.Random(1001)
    for k in range(5):
        lx, ly = rnd.uniform(-0.35, 0.35), rnd.uniform(-0.9, 0.2)
        a = math.radians(st)
        wx_, wy_ = bx + lx * math.cos(a) - ly * math.sin(a), by + lx * math.sin(a) + ly * math.cos(a)
        r7.blot(m, ("CT_PlasterYellow", "CT_PlasterBlue", "CT_PlasterRed")[k % 3], wx_, wy_, Z + 0.5285, 0.035, 0.025, n=7, seed=k)
    # paint on the floor round the easel and the still life; the path walked pale from the door to the easel
    zf_ = z0 + 0.0055
    for k, (u, v, r) in enumerate(((-1.25, 1.0, 0.06), (-3.35, 2.75, 0.05), (-1.9, 2.75, 0.04), (-0.65, 2.15, 0.035),
                                   (-1.55, 3.0, 0.03), (-3.4, 1.2, 0.045), (-0.9, 0.95, 0.03), (-2.55, 3.05, 0.03))):
        r7.blot(m, ("CT_PlasterYellow", "CT_PlasterYellow", "CT_PlasterBlue", "CT_PlasterRed", "CT_TileWhite")[k % 5],
                *M.p(u, v), zf_, r, r * 0.7, n=7, seed=20 + k, yaw=30 * k)
    r7.worn_path(m, "CT_WoodLight", [M.p(-3.0, 7.75), M.p(-2.6, 6.2), M.p(-2.45, 4.4), M.p(-2.35, 2.6)], zf_, w=0.55, seed=4)
    # his reading lamp by the armchair: low and amber (it was a plain public 350)
    r7.relamp(B, (*M.p(3.3, 2.6), Z + 1.4), maxd=0.3, lumens=240, colour="#FFC27A", radius=3.4)

    # ------------------------------------------------------------ Toivo Asanov, the caretaker's room (bay 5)
    walls, poly, M = _bay_geom(5, 0.0, (0.2, 0.3))
    Lw, Rw = Fr(th[5]), Fr(th[6])
    st = M.yaw(0, -1)
    zc = PIL - SL
    for a, b, holes, kind in walls:
        r7.wall_finish(m, F0, a, b, 0.0, zc, holes, lower="CT_PlasterBlue", upper="CT_ShipCream", dado=1.5,
                       rail="CT_ConcreteDark", skirt="CT_ConcreteDark", frames="CT_Wood")
    lp = _local_clip(M, poly)
    us, vs = [q[0] for q in lp], [q[1] for q in lp]
    MF = r7.Fr(M.o, M.eu, M.ev)
    r7.clip_tiles(m, MF, (min(us), min(vs), max(us), max(vs)), 0.0125, tile=0.3, gap=0.008, clip=lp,
                  mats=("CT_PlasterRed",), seed=5)
    zw = 0.0145
    # the glaze walked off the tiles in scuffs from the back door to the desk and to the bench
    rnd = random.Random(77)
    for k, (u, v) in enumerate(((-2.85, 7.9), (-2.6, 7.35), (-2.3, 6.85), (-2.0, 6.35), (-1.75, 5.8), (-1.5, 5.25),
                                (-1.25, 4.7), (-2.45, 6.65), (-2.8, 6.8))):
        r7.blot(m, "CT_Concrete", *M.p(u + rnd.uniform(-0.08, 0.08), v), zw + 0.0002 * k, rnd.uniform(0.1, 0.2),
                rnd.uniform(0.07, 0.14), n=8, seed=60 + k, yaw=rnd.uniform(0, 180))
    for k, (dv, r) in enumerate(((7.72, 0.16), (7.55, 0.09), (7.95, 0.07))):
        r7.blot(m, "CT_ConcreteDark", *Lw.p(0.75 + 0.12 * k, dv), zw + 0.001, r, r * 0.7, n=8, seed=40 + k)
    # light: the two ceiling boxes go; a caged lamp hard over the bench, a green enamel shade over the repair book
    for dd in (-2.2, 2.2):
        cx, cy = M.p(dd, BODY / 2)
        r7.cull(m, (cx - 0.2, cx + 0.2, cy - 0.2, cy + 0.2, PIL - 0.6, PIL - 0.4), mat="CT_Opal")
    bx, by = Lw.p(1.0, 7.2)
    r7.cage_lamp(B, bx, by, zc, drop=0.42)
    r7.move_lamp(B, (*M.p(-2.2, BODY / 2), PIL - 0.5), (bx, by, zc - 0.42), maxd=0.3, lumens=620, colour="#EEF2FF", radius=4.2)
    dx_, dy_ = M.p(0.4, 4.3)
    r7.shade_pendant(B, dx_, dy_, zc, drop=1.0, mat="CT_PlasterGreen", r=0.22)
    r7.move_lamp(B, (*M.p(2.2, BODY / 2), PIL - 0.5), (dx_, dy_, zc - 0.96), maxd=0.3, lumens=380, colour="#FFCF8A", radius=4.8)
    # the rota over the mop, a rag runner by the cot
    kit.poster(B, *M.p(-1.9, BODY - WALL - 0.01), 0.01, st, name="paper_typed", w=0.32, zc=1.55)
    kit.rug(B, *Rw.p(-1.62, 6.75), 0.013, Rw.yaw(-1, 0), w=0.7, d=1.6, name="rug_7", seed=5)

    # ------------------------------------------------------------ the residents' common room (bay 1)
    walls, poly, M = _bay_geom(1, 0.0, (0.2, 0.2))
    for a, b, holes, kind in walls:
        r7.wall_finish(m, F0, a, b, 0.0, zc, holes, lower="tile_8", upper="CT_PlasterYellow", dado=1.2, tile=0.4,
                       rail="CT_TileWhite", skirt="CT_ConcreteDark", frames="CT_TileWhite")
    lp = _local_clip(M, poly)
    us, vs = [q[0] for q in lp], [q[1] for q in lp]
    MF = r7.Fr(M.o, M.eu, M.ev)
    r7.clip_tiles(m, MF, (min(us), min(vs), max(us), max(vs)), 0.0125, cell="tile_7", tile=1.1, clip=lp)
    Lw, Rw = Fr(th[1]), Fr(th[2])
    tx, ty = M.p(-0.7, 4.2)
    for dd in (-2.2, 2.2):
        cx, cy = M.p(dd, BODY / 2)
        r7.cull(m, (cx - 0.2, cx + 0.2, cy - 0.2, cy + 0.2, PIL - 0.6, PIL - 0.4), mat="CT_Opal")
    r7.shade_pendant(B, tx, ty, zc, drop=1.25, mat="CT_PlasterRed", r=0.42)
    r7.move_lamp(B, (*M.p(-2.2, BODY / 2), PIL - 0.5), (tx, ty, zc - 1.2), maxd=0.3, lumens=760, colour="#FFB873", radius=6.0)
    sx, sy = Rw.p(-1.5, 5.0)
    kit.pendant(B, sx, sy, zc, drop=0.6, kind="opal")
    r7.move_lamp(B, (*M.p(2.2, BODY / 2), PIL - 0.5), (sx, sy, zc - 0.62), maxd=0.3, lumens=300, colour="#FFD8A8", radius=4.5)


from _wallhang import hung  # noqa: E402  (QA r9: nothing hangs over the glass)
build = hung(build)
