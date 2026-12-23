"""Unite Block ("Жилая единица"): a brutalist housing unit. An ORIGINAL design in the spirit of the early-1950s
French "unite d'habitation" (a village in a slab on pilotis, loggias with coloured side walls, a shopping street at
mid-height, a roof terrace with sculptural concrete forms); proportions, bay system, cores and roof are our own.

Plot 130 m x 22 m, height 55.6 m (stack top). Slab: 115.2 m long (32 bays of 3.6 m), body y 2..20 (18 m deep), raised
on 6 m high tapering board-marked pilotis (two rows of 7 piers, octagonal, narrow at the foot, flared at the head).
  * Storeys: 15 x 3.0 m above the 6 m pilotis zone, roof slab at z 51..51.5.
  * Front (sea/street side): every bay is a deep LOGGIA (2.4 m recess, y 2..4.4) two storeys high, with side panels in
    red / yellow / blue / green (CT_PlasterRed/Yellow/Blue, CT_Copper) and an occasional blue tile; a balcony
    gallery at the mid level of each duplex with steel railings. Window card per storey behind it.
  * Flats: 6 duplex layers (storeys 1-2, 3-4, 5-6, 9-10, 11-12, 13-14: one flat spans two storeys, windows on both,
    front and back) + one single-storey layer at storey 15, 28 flat-bays per layer = 196 flats.
  * Storeys 7-8 (z 24..30): the "shopping street", a recessed glazed band of kind "public" windows with a red
    steel balustrade along its whole length.
  * Two lift/stair cores (red-plaster and yellow-plaster fronts, narrow stair slits) run from the ground to the roof;
    below each a lobby (hollow, glazed front, street door, bench spot) stands under the slab.
  * Back: raw concrete with a window per storey per bay and horizontal ledges at the duplex levels.
  * Roof (z 51.5): parapet with railing, a stadium-shaped red running track with a lawn, a kindergarten box (yellow,
    windows, fenced yard), a tapered ventilation stack, stepped machine rooms over the cores and a concrete pergola.
Enterable: the two lobbies (and the open pilotis space), the shopping street with its shops and the house services behind
the barber's (laundry, post window), flat 5-12 (a duplex: double-height living room at a two-storey window, a gallery over
it), the roof terrace. Ideas for later: murals on the gables, actual brise-soleil tiles.
Loggia panels use CT_PlasterGreen for green.
"""
import math
import os
import random

import furn_int3 as fu
import geom
import interior_kit as kit
import dress_kit as dk
import _homekit as hk
import _homes2kit as h2
import _r7upkit as r7
from citykit import box, prism, band, ribbon_wall, DOOR_W, DOOR_H

INFO = {
    "name_ru": "Жилая единица (бруталистский дом на опорах)", "name_en": "Unite Block",
    "style": "brutalism", "use": "residential",
    "inspired_by": "early-1950s Marseille housing unit (Le Corbusier): pilotis, loggias with coloured sides, "
                   "shopping street at mid-height, roof terrace with sculpted forms; original proportions and bay system",
}

NB, BW = 32, 3.6
X0 = -NB * BW / 2                 # -57.6
Y_F, Y_L, Y_B = 2.0, 4.4, 20.0     # front of the loggia, the loggia back wall, back face
Z_P = 6.0                          # pilotis height
ST = 3.0
NST = 15
Z_ROOF = Z_P + ST * NST            # 51.0
ROOF_T = 0.5
CORES = [(8, 10, "lobby1", "CT_PlasterRed"), (22, 24, "lobby2", "CT_PlasterYellow")]
PIERS = [2, 6, 12, 16, 20, 26, 30]
PAIRS = [(1, 2), (3, 4), (5, 6), (7, 8), (9, 10), (11, 12), (13, 14), (15, 15)]
SHOP = (7, 8)
DUPLEX = (5, 13)                  # (first storey, bay) of flat 5-12, Priya's: its living room is double-height
COLORS = ["CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterBlue", "CT_PlasterGreen", "CT_PlasterRed", "CT_PlasterYellow",
          "CT_PlasterBlue", "CT_PlasterGreen", "CT_Tile"]


def xb(k):
    return X0 + BW * k


def zf(s):
    return Z_P + ST * (s - 1)


def core_of(i):
    for a, b, *_ in CORES:
        if a <= i < b:
            return True
    return False


def fwin(B, F, u0, u1, z0, z1, **kw):
    pts = [F.to_building((u, 0.0, z)) for u, z in ((u0, z0), (u1, z0), (u1, z1), (u0, z1))]
    kw.setdefault("inset", 0.2)
    return B.window(pts, **kw)


def octo(cx, cy, rx, ry, c):
    return [(cx + rx - c, cy - ry), (cx + rx, cy - ry + c), (cx + rx, cy + ry - c), (cx + rx - c, cy + ry),
            (cx - rx + c, cy + ry), (cx - rx, cy + ry - c), (cx - rx, cy - ry + c), (cx - rx + c, cy - ry)]


def loft(m, mat, pa, za, pb, zb, caps=True):
    n = len(pa)
    for i in range(n):
        j = (i + 1) % n
        m.face(mat, [(pa[i][0], pa[i][1], za), (pa[j][0], pa[j][1], za), (pb[j][0], pb[j][1], zb), (pb[i][0], pb[i][1], zb)])
    if caps:
        m.face(mat, [(x, y, za) for x, y in reversed(pa)])
        m.face(mat, [(x, y, zb) for x, y in pb])


def stadium(cx, cy, half, r, n=14, grow=0.0):
    r = r + grow
    pts = []
    for k in range(n + 1):
        a = -math.pi / 2 + math.pi * k / n
        pts.append((cx + half + r * math.cos(a), cy + r * math.sin(a)))
    for k in range(n + 1):
        a = math.pi / 2 + math.pi * k / n
        pts.append((cx - half + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def build(B):
    rnd = random.Random(1952)
    XE = -X0
    zr = Z_ROOF + ROOF_T
    ranges = [(X0, xb(8)), (xb(10), xb(22)), (xb(24), XE)]
    # ---------------------------------------------------------------- ground, belly, roof slab
    prism(B.m, "CT_Paving", [(X0 - 1, 0.0), (XE + 1, 0.0), (XE + 1, Y_B), (X0 - 1, Y_B)], -0.4, 0.0, top=True, bottom=True, side_mat="CT_ConcreteDark")
    outline = [(X0, Y_F), (XE, Y_F), (XE, Y_B), (X0, Y_B)]
    prism(B.m, "CT_ConcreteDark", outline, Z_P - 0.9, Z_P - 0.5, top=True, bottom=True, side_mat="CT_Concrete")
    prism(B.m, "CT_Roof", outline, Z_ROOF, zr, top=True, bottom=True, side_mat="CT_Concrete")

    # ---------------------------------------------------------------- pilotis
    for k in PIERS:
        for cy in (6.5, 16.5):
            cx = xb(k)
            foot = octo(cx, cy, 0.5, 1.1, 0.28)
            mid = octo(cx, cy, 0.95, 1.8, 0.45)
            head = octo(cx, cy, 1.15, 2.1, 0.55)
            loft(B.m, "CT_Concrete", foot, 0.0, mid, Z_P - 1.7, caps=False)
            B.m.face("CT_Concrete", [(x, y, 0.0) for x, y in reversed(foot)])
            loft(B.m, "CT_Concrete", mid, Z_P - 1.7, head, Z_P - 0.9, caps=False)
            B.m.face("CT_ConcreteDark", [(x, y, Z_P - 0.9) for x, y in reversed(head)])

    # ---------------------------------------------------------------- loggia frame: beams, panels, balconies
    layers = [(p, (zf(p[0]), zf(p[0]) + ST * (p[1] - p[0] + 1))) for p in PAIRS]
    for (a, b), (z0, z1) in layers:
        for xa, xz in ranges:
            box(B.m, "CT_Concrete", xa, xz, Y_F, Y_L + 0.2, z0 - 0.5, z0)
    for xa, xz in ranges:
        box(B.m, "CT_Concrete", xa, xz, Y_F, Y_L + 0.2, Z_ROOF - 0.5, Z_ROOF)
    prev = None
    flats = {}                          # (storey, bay) -> fid
    nflat = {}
    for (a, b), (z0, z1) in layers:
        shop = (a, b) == SHOP
        for i in range(NB):
            if core_of(i):
                continue
            xa, xz = xb(i), xb(i + 1)
            col = "CT_Plaster" if shop else rnd.choice(COLORS)
            while not shop and prev is not None and col == prev:
                col = rnd.choice(COLORS)
            prev = col
            h = z1 - z0
            box(B.m, col, xa, xa + 0.2, Y_F, Y_L, z0, z1)
            box(B.m, col, xz - 0.2, xz, Y_F, Y_L, z0, z1)
            # loggia back wall with its windows
            L = BW
            holes, wins = [], []
            if shop:
                for lvl in (a, b):
                    zz = zf(lvl)
                    holes.append((0.25, L - 0.25, zz + 0.4, zz + 2.6))
                    wins.append((0.25, L - 0.25, zz + 0.4, zz + 2.6, lvl))
            elif (a, i) == DUPLEX:
                # flat 5-12: the double-height living room's big window, one hole over both storeys, a card per storey
                zz = zf(a)
                holes.append((0.5, L - 0.5, zz + 0.5, zz + ST + 2.5))
                wins.append((0.5, L - 0.5, zz + 0.5, zz + ST, a))
                wins.append((0.5, L - 0.5, zz + ST, zz + ST + 2.5, b))
            else:
                for lvl in range(a, b + 1):
                    zz = zf(lvl)
                    holes.append((0.5, L - 0.5, zz + 0.5, zz + 2.5))
                    wins.append((0.5, L - 0.5, zz + 0.5, zz + 2.5, lvl))
            F = B.facade((xa, Y_L), (xz, Y_L), z0, z1, "CT_Concrete", holes=holes, depth=0.3)
            fid = None
            if not shop:
                nflat[a] = nflat.get(a, 0) + 1
                fid = "%d-%02d" % (a, nflat[a])
                for lvl in range(a, b + 1):
                    flats[(lvl, i)] = fid
            for u0, u1, w0, w1, lvl in wins:
                fwin(B, F, u0, u1, w0, w1, flat=fid, kind="public" if shop else "flat", cols=2, rows=1, frame=0.05)
            if not shop:
                # balcony slab and rails at the upper level of the duplex; rail at the lower level
                for lvl in range(a, b + 1):
                    zz = zf(lvl)
                    if lvl > a:
                        box(B.m, "CT_Concrete", xa + 0.2, xz - 0.2, Y_F, Y_F + 1.4, zz - 0.2, zz)
                    B.railing([(xa + 0.2, Y_F + 0.06), (xz - 0.2, Y_F + 0.06)], zz, h=1.05, post=1.6, bar=0.04)
    # shopping street balustrade (red) along the whole gallery
    zs = zf(SHOP[0])
    for xa, xz in ranges:
        B.railing([(xa + 0.2, Y_F + 0.06), (xz - 0.2, Y_F + 0.06)], zs, h=1.1, mat="CT_SteelRed", post=1.8)

    # ---------------------------------------------------------------- cores and lobbies
    for k, (a, b, lid, cmat) in enumerate(CORES):
        xa, xz = xb(a), xb(b)
        xm = (xa + xz) / 2
        box(B.m, "CT_Concrete", xa, xz, 9.0, Y_B, 0.0, Z_ROOF)                              # shaft mass down to the ground
        box(B.m, "CT_Concrete", xa, xz, Y_F, 9.0, 3.9, Z_ROOF, faces="xXZz")
        holes = [(BW - 0.35, BW + 0.35, zf(s) + 0.8, zf(s) + 2.3) for s in range(1, NST + 1)]
        F = B.facade((xa, Y_F), (xz, Y_F), Z_P - 0.5, Z_ROOF, cmat, holes=holes, depth=0.3)
        for s in range(1, NST + 1):
            fwin(B, F, BW - 0.35, BW + 0.35, zf(s) + 0.8, zf(s) + 2.3, kind="stair", frame=0.05)
        box(B.m, cmat, xa, xz, Y_F, Y_F + 0.01, 3.9, Z_P - 0.5, faces="y")
        # lobby: hollow, glazed front at y = 1.0
        LY = 1.0
        wlen = xz - xa
        holes = [(0.35, 1.35, 0.3, 3.1), (wlen / 2 - DOOR_W / 2 - 0.05, wlen / 2 + DOOR_W / 2 + 0.05, 0.0, 2.3),
                 (wlen / 2 - DOOR_W / 2 - 0.05, wlen / 2 + DOOR_W / 2 + 0.05, 2.5, 3.2),
                 (wlen - 1.35, wlen - 0.35, 0.3, 3.1)]
        F = B.facade((xa, LY), (xz, LY), 0.0, 3.9, "CT_Concrete", holes=holes, depth=0.3)
        for hh in (holes[0], holes[2], holes[3]):
            fwin(B, F, hh[0], hh[1], hh[2], hh[3], kind="stair", frame=0.05, inset=0.15)
        B.entrance(lid, (xm, LY, 0.0), 0.0, width=DOOR_W, height=DOOR_H, kind="street", leaves=2)
        box(B.m, "CT_Interior", xa, xa + 0.3, LY, 9.0, 0.0, 3.9)
        box(B.m, "CT_Interior", xz - 0.3, xz, LY, 9.0, 0.0, 3.9)
        box(B.m, "CT_Floor", xa + 0.3, xz - 0.3, LY + 0.3, 9.0, 0.0, 0.02, faces="Z")
        box(B.m, "CT_ConcreteDark", xa, xz, LY - 0.3, Y_F, 3.9, 4.2)                           # canopy
        B.spot(lid + "_bench", "bench", (xm, 8.45, 0.0), 0.0)
        # furnishing: letter boxes on the left wall (inner face x = xa + 0.3), a doormat inside the door, plants, lamps
        fu.mailboxes(B, fu.Fr(xa + 0.3, LY + 0.3, 90.0, 0.02), 4.0, 0.95, cols=6, rows=3)
        fu.doormat(B, fu.Fr(xm, LY + 0.3, 0.0, 0.02), 0.0, -0.5)
        _dress_lobby(B, k, lid, xa, xz)
        for ly_ in (3.2, 6.8):
            B.lamp((xm, ly_, 3.5), lumens=520, colour="#FFE0B0", kind="lobby", radius=6.0)
            box(B.detail, "CT_Steel", xm - 0.01, xm + 0.01, ly_ - 0.01, ly_ + 0.01, 3.58, 3.9, faces="xXyY")

    # ---------------------------------------------------------------- back wall, ends
    for i in range(NB):
        xa, xz = xb(i), xb(i + 1)
        core = core_of(i)
        holes, wins = [], []
        for s in range(1, NST + 1):
            z = zf(s)
            if core:
                if i == min(a for a, b, *_ in CORES if a <= i < b):
                    holes.append((BW - 0.35, BW + 0.35, z + 0.8, z + 2.3))
                    wins.append((BW - 0.35, BW + 0.35, z + 0.8, z + 2.3, None, "stair"))
            else:
                holes.append((1.0, 2.6, z + 0.9, z + 2.3))
                wins.append((1.0, 2.6, z + 0.9, z + 2.3, flats.get((s, i)), "flat" if (s, i) in flats else "public"))
        if core and holes:
            holes = [(1.8 - 0.35, 1.8 + 0.35, h[2], h[3]) for h in holes]
            wins = [(1.8 - 0.35, 1.8 + 0.35, w[2], w[3], None, "stair") for w in wins]
        F = B.facade((xz, Y_B), (xa, Y_B), Z_P - 0.5, Z_ROOF, "CT_Concrete", holes=holes, depth=0.3)
        for u0, u1, w0, w1, fid, kind in wins:
            fwin(B, F, u0, u1, w0, w1, flat=fid, kind=kind, frame=0.05, inset=0.15)
    for z in (zf(3), zf(5), zf(7), zf(9), zf(11), zf(13), zf(15)):
        box(B.m, "CT_ConcreteDark", X0, XE, Y_B, Y_B + 0.3, z - 0.35, z - 0.05)
    for k in range(2, NB - 1, 2):
        box(B.m, "CT_ConcreteDark", xb(k) - 0.2, xb(k) + 0.2, Y_B, Y_B + 0.55, Z_P - 0.5, Z_ROOF)
    for xe, left in ((X0, True), (XE, False)):
        p0, p1 = ((xe, Y_B), (xe, Y_L)) if left else ((xe, Y_L), (xe, Y_B))
        L = Y_B - Y_L
        holes = []
        for (a, b), (z0, z1) in layers:
            if (a, b) == SHOP:
                continue
            for lvl in range(a, b + 1):
                holes.append((L / 2 - 0.7, L / 2 + 0.7, zf(lvl) + 0.9, zf(lvl) + 2.3))
        F = B.facade(p0, p1, Z_P - 0.5, Z_ROOF, "CT_Concrete", holes=holes, depth=0.3)
        bay = 0 if left else NB - 1
        for (a, b), (z0, z1) in layers:
            if (a, b) == SHOP:
                continue
            for lvl in range(a, b + 1):
                fwin(B, F, L / 2 - 0.7, L / 2 + 0.7, zf(lvl) + 0.9, zf(lvl) + 2.3, flat=flats[(lvl, bay)], kind="flat", frame=0.05, inset=0.15)

    # ---------------------------------------------------------------- flats data
    for (a, b), (z0, z1) in layers:
        if (a, b) == SHOP:
            continue
        for i in range(NB):
            if core_of(i):
                continue
            best = None
            for ca, cb, cid, _ in CORES:
                for ce in (ca, cb):
                    d = abs(i + 0.5 - ce)
                    if best is None or d < best[0]:
                        best = (d, xb(ce), cid)
            B.flat(flats[(a, i)], storey=a, beds=3 if b > a and i % 3 else 2 if b > a else 1,
                   door=(best[1], 12.0, z0 + 0.1), entrance=best[2])

    # ---------------------------------------------------------------- roof
    for (x0_, x1_, y0_, y1_) in ((X0, XE, Y_F, Y_F + 0.3), (X0, XE, Y_B - 0.3, Y_B), (X0, X0 + 0.3, Y_F, Y_B), (XE - 0.3, XE, Y_F, Y_B)):
        box(B.m, "CT_Concrete", x0_, x1_, y0_, y1_, zr, zr + 0.55)
    edge = [(X0 + 0.15, Y_F + 0.15), (XE - 0.15, Y_F + 0.15), (XE - 0.15, Y_B - 0.15), (X0 + 0.15, Y_B - 0.15), (X0 + 0.15, Y_F + 0.15)]
    B.railing(edge, zr + 0.55, h=0.55, post=2.5)
    # running track
    cx, cy = 0.0, 11.0
    outer = stadium(cx, cy, 15.0, 6.5)
    inner = stadium(cx, cy, 15.0, 3.7)
    outer_c = outer + [outer[0]]
    inner_c = inner + [inner[0]]
    band(B.m, "CT_PlasterRed", outer_c, inner_c, zr + 0.06)
    B.m.face("CT_Grass", [(x, y, zr + 0.04) for x, y in inner])
    ribbon_wall(B.m, "CT_ConcreteWhite", outer_c, zr, zr + 0.3)
    ribbon_wall(B.m, "CT_ConcreteWhite", inner_c[::-1], zr, zr + 0.3)
    B.spot("track_start", "view", (cx - 15.0, cy - 5.2, zr), 0.0)
    # kindergarten box
    kx0, kx1, ky0, ky1, kz = -53.0, -44.0, 12.0, 19.0, 3.2
    holes = [(0.8, 2.6, zr + 0.8, zr + 2.5), (3.4, 5.6, zr + 0.8, zr + 2.5), (6.4, 8.2, zr + 0.8, zr + 2.5)]
    F = B.facade((kx0, ky0), (kx1, ky0), zr, zr + kz, "CT_PlasterYellow", holes=holes, depth=0.3)
    for u0, u1, w0, w1 in holes:
        fwin(B, F, u0, u1, w0, w1, kind="public", frame=0.05)
    box(B.m, "CT_PlasterYellow", kx0, kx0 + 0.3, ky0, ky1, zr, zr + kz)
    box(B.m, "CT_PlasterYellow", kx1 - 0.3, kx1, ky0, ky1, zr, zr + kz)
    box(B.m, "CT_PlasterYellow", kx0, kx1, ky1 - 0.3, ky1, zr, zr + kz)
    box(B.m, "CT_ConcreteWhite", kx0 - 0.5, kx1 + 0.5, ky0 - 0.6, ky1 + 0.3, zr + kz, zr + kz + 0.25)
    B.railing([(kx0 - 0.5, 4.0), (kx1 + 0.5, 4.0), (kx1 + 0.5, ky0 - 0.2), (kx0 - 0.5, ky0 - 0.2), (kx0 - 0.5, 4.0)], zr + 0.55 * 0, h=1.0, mat="CT_SteelRed", post=1.2)
    # sandpit / play forms
    box(B.m, "CT_Wood", kx0, kx0 + 3.0, 6.0, 9.0, zr, zr + 0.25)
    # ventilation stack (tapered, sculptural)
    sx, sy = 40.0, 11.0
    loft(B.m, "CT_Concrete", octo(sx, sy, 1.9, 1.9, 0.7), zr, octo(sx, sy, 1.1, 1.1, 0.4), zr + 3.4)
    box(B.m, "CT_ConcreteDark", sx - 1.5, sx + 1.5, sy - 1.5, sy + 1.5, zr + 3.4, zr + 3.65)
    # machine rooms over the cores (stepped)
    for a, b, lid, cm in CORES:
        mx = (xb(a) + xb(b)) / 2
        box(B.m, "CT_Concrete", mx - 3.4, mx + 3.4, 11.0, 19.0, zr, zr + 3.2)
        box(B.m, "CT_ConcreteDark", mx - 2.0, mx + 2.0, 12.0, 16.0, zr + 3.2, zr + 4.0)
        box(B.m, "CT_ConcreteDark", mx - 3.6, mx + 3.6, 10.8, 19.2, zr + 3.2, zr + 3.4)
    # pergola over a sitting area
    for px in (47.0, 50.5, 54.0):
        for py in (5.0, 15.0):
            box(B.m, "CT_Concrete", px - 0.2, px + 0.2, py - 0.2, py + 0.2, zr, zr + 3.0)
        box(B.m, "CT_Concrete", px - 0.2, px + 0.2, 4.8, 15.2, zr + 3.0, zr + 3.3)
    for py in (5.0, 15.0):
        box(B.m, "CT_Concrete", 46.8, 54.2, py - 0.2, py + 0.2, zr + 3.3, zr + 3.6)
    for k in range(5):
        px = 47.0 + k * 1.75
        for q in range(4):
            box(B.detail, "CT_Wood", px, px + 0.1, 5.5 + q * 3.0, 7.0 + q * 3.0, zr + 3.3, zr + 3.4) if False else None
    for bx in (48.5, 52.0):
        kit.bench(B, bx, 9.25, zr, 0.0, w=2.0, kind="park")
        B.thing("roof_bench_%d" % int(bx), "seat", (bx, 9.25, zr + 0.45), 0.0, height=0.45)
        B.spot("roof_bench_%d" % int(bx), "bench", (bx, 8.6, zr), 0.0)
    _dress_roof(B, zr)
    _dress_pilotis(B)
    B.spot("roof_view", "view", (30.0, Y_F + 1.0, zr + 0.55), 0.0)
    _street_shell(B)
    _flat_shell(B)
    _street(B)
    _flat(B)
    _roof2(B, zr)
    _lobby2(B)
    _services(B)
    _r7_street(B)
    _roof3(B, zr)

    B.footprint = [(X0, 1.0), (XE, 1.0), (XE, Y_B + 0.3), (X0, Y_B + 0.3)]
    B.height = zr + 4.0
    B.note("%d flats (duplex), 15 storeys on 6 m pilotis" % len({f for f in B.flats}))


# ------------------------------------------------------------------------------------------------ furnishing
def _wheel(m, mat, c, u, r, n=8, w=0.03):
    pts = [(c[0] + u[0] * r * math.cos(2 * math.pi * k / n), c[1] + u[1] * r * math.cos(2 * math.pi * k / n),
            c[2] + r * math.sin(2 * math.pi * k / n)) for k in range(n)]
    for k in range(n):
        fu.rod(m, mat, pts[k], pts[(k + 1) % n], w)


def _bike(B, x, y, dirv, mat="CT_PlasterRed", z=0.0):
    """A leaning city bicycle (detail) lying along the unit vector dirv."""
    u = dirv
    P3 = lambda s, h: (x + u[0] * s, y + u[1] * s, z + h)
    m = B.detail
    for s in (-0.55, 0.55):
        _wheel(m, "CT_Steel", P3(s, 0.33), u, 0.33)
    fu.rod(m, mat, P3(-0.55, 0.33), P3(-0.1, 0.55), 0.035)
    fu.rod(m, mat, P3(-0.1, 0.55), P3(0.4, 0.62), 0.035)
    fu.rod(m, mat, P3(0.4, 0.62), P3(0.55, 0.33), 0.035)
    fu.rod(m, mat, P3(-0.1, 0.55), P3(0.05, 0.3), 0.035)
    fu.rod(m, mat, P3(0.4, 0.62), P3(0.4, 0.95), 0.03)
    hb = P3(0.4, 0.95)
    fu.rod(m, "CT_Steel", (hb[0] - u[1] * 0.28, hb[1] + u[0] * 0.28, hb[2]), (hb[0] + u[1] * 0.28, hb[1] - u[0] * 0.28, hb[2]), 0.03)
    sd = P3(-0.17, 0.77)
    fu.rod(m, "CT_Leather", (sd[0] - u[0] * 0.12, sd[1] - u[1] * 0.12, sd[2]), (sd[0] + u[0] * 0.12, sd[1] + u[1] * 0.12, sd[2]), 0.07)
    fu.rod(m, mat, P3(-0.1, 0.55), P3(-0.17, 0.74), 0.03)


def _pram(B, x, y, front, mat="CT_PlasterBlue", z=0.0):
    f = front
    s_ = (-f[1], f[0])
    P3 = lambda s, t: (x + s_[0] * s + f[0] * t, y + s_[1] * s + f[1] * t)
    m = B.detail
    geom.prism(m, mat, [P3(du, dv) for du, dv in ((-0.27, -0.45), (0.27, -0.45), (0.27, 0.45), (-0.27, 0.45))], z + 0.38, z + 0.62, top=True, bottom=True)
    geom.prism(m, "CT_Paper", [P3(du, dv) for du, dv in ((-0.27, -0.45), (0.27, -0.45), (0.27, -0.05), (-0.27, -0.05))], z + 0.62, z + 0.86, top=True, bottom=False)
    for du, dv in ((-0.3, -0.35), (0.3, -0.35), (-0.3, 0.35), (0.3, 0.35)):
        c = P3(du, dv)
        _wheel(m, "CT_Steel", (c[0], c[1], z + 0.17), f, 0.17, n=8, w=0.03)
    for du in (-0.25, 0.25):
        a, b = P3(du, -0.45), P3(du, -0.75)
        fu.rod(m, "CT_Steel", (a[0], a[1], z + 0.6), (b[0], b[1], z + 1.0), 0.03)
    a, b = P3(-0.25, -0.75), P3(0.25, -0.75)
    fu.rod(m, "CT_Steel", (a[0], a[1], z + 1.0), (b[0], b[1], z + 1.0), 0.03)


def _planter(B, x, y, w=1.0, d=0.5, kind="fern", seed=0, z=0.0, pot="CT_PlasterGreen"):
    box(B.detail, "CT_Concrete", x - w / 2, x + w / 2, y - d / 2, y + d / 2, z, z + 0.5)
    kit.plant(B, x, y, z + 0.5, 0.0, kind=kind, pot=pot, h=0.9, seed=seed)


def _dress_lobby(B, k, lid, xa, xz):
    """One lobby design (6.6 x 7.7 m, 3.9 m high; door mid front, mailboxes on the left wall y 4.5..6.1) with
    differences per lobby: desk and board side, colours, extras (bike + pram / aquarium + chess table)."""
    r = random.Random(8100 + k * 17)
    xm = (xa + xz) / 2
    Z = 0.02
    xl, xr = xa + 0.3, xz - 0.3
    yb = 9.0
    sa = 1 if k == 1 else -1                     # side A (desk, notice board): +1 left wall, -1 right wall
    sb = -sa
    pal = ["CT_PlasterBlue", "CT_PlasterGreen", "CT_PlasterYellow", "CT_PlasterRed", "CT_PlasterPink"]
    r.shuffle(pal)
    pre = lid + "_"

    def ax(s, off):
        return xl + off if s > 0 else xr - off

    def fyw(s):
        return 90.0 if s > 0 else 270.0

    dirv = (0.0, 1.0)
    kit.rug(B, xm, 5.4, Z, 0.0, w=2.8, d=2.8, name="rug_round_%d" % k, round=True)
    # side A: notice board over a bench, desk with radio, plant
    kit.notice_board(B, ax(sa, 0.0), 3.0, Z, fyw(sa), w=1.0, zc=1.8, seed=11 + k)
    B.thing(pre + "notices", "board", (ax(sa, 0.05), 3.0, 1.8), fyw(sa), topic="lost" if k == 0 else "club")
    kit.bench(B, ax(sa, 0.25), 3.0, Z, fyw(sa), w=1.6, kind="park")
    B.thing(pre + "bench_a", "seat", (ax(sa, 0.25), 3.0, 0.47), fyw(sa), height=0.45)
    d = kit.office_desk(B, ax(sa, 0.95), 6.9, Z, fyw(sa), w=1.4, d=0.7, typewriter_on=False)
    kit.chair(B, ax(sa, 0.3), 6.9, Z, fyw(sa), kind="wood")
    kit.radio(B, ax(sa, 0.95), 6.6, d["top"], fyw(sa))
    kit.table_lamp(B, ax(sa, 0.95), 7.35, d["top"], 0.0)
    B.thing(pre + "concierge_desk", "counter", (ax(sa, 0.95), 6.9, 1.0), fyw(sa), role="concierge", service="reception")
    B.thing(pre + "radio", "machine", (ax(sa, 0.95), 6.6, d["top"] + 0.15), fyw(sa), what="jukebox")
    kit.plant(B, ax(sa, 0.4), 8.4, Z, 0.0, kind=("ficus", "ficus")[k % 2], pot=pal[0], h=1.5, seed=k)
    # QA: on the left wall (sa > 0) the letter boxes hang at y 4.5..6.1: hang the picture over the desk instead
    kit.picture(B, ax(sa, 0.0), 5.4 if sa < 0 else 7.0, Z, fyw(sa), name=("painting_sea_calm", "painting_dunes")[k % 2], w=0.9, zc=2.0)
    # side B: sofa corner with a coffee table, armchair, lamp, pictures
    kit.sofa(B, ax(sb, 0.45), 3.4, Z, fyw(sb), seats=2, mat=pal[1])
    B.thing(pre + "sofa", "seat", (ax(sb, 0.45), 3.4, 0.47), fyw(sb), height=0.45)
    ct = kit.coffee_table(B, ax(sb, 1.7), 3.4, Z, fyw(sb))
    kit.newspaper(B, ax(sb, 1.7), 3.4, ct["top"], 0.0, seed=k)
    kit.cup(B, ax(sb, 1.65), 3.6, ct["top"], 0.0)
    kit.picture(B, ax(sb, 0.0), 3.4, Z, fyw(sb), name=("painting_lighthouse", "painting_pines")[k % 2], w=1.0, zc=2.0)
    kit.armchair(B, ax(sb, 0.8), 5.6, Z, fyw(sb) + (30 if sb > 0 else -30), mat=pal[2])
    B.thing(pre + "armchair", "seat", (ax(sb, 0.8), 5.6, 0.47), fyw(sb), height=0.45)
    kit.floor_lamp(B, ax(sb, 0.4), 6.9, Z, 0.0)
    kit.poster(B, ax(sb, 0.0), 7.6, Z, fyw(sb), name=("poster_birds_0", "poster_cons_3")[k % 2], w=0.6, zc=1.8)
    # homes pass: a mat inside the door, the concierge's thermos and her key board
    h2.doormat(B, xm, 1.75, Z, 0.0, w=1.1, d=0.6)
    h2.thermos(B, ax(sa, 1.1), 7.0, d["top"], 0.0, mat=pal[3])
    h2.key_board(B, ax(sa, 0.0), 8.0, Z, fyw(sa), zc=1.6, n=3, seed=k + 3)
    # back wall: bench under a big mosaic and the clock
    kit.bench(B, xm, yb - 0.3, Z, 0.0, w=2.0, kind="park")
    B.thing(pre + "bench_back", "seat", (xm, yb - 0.3, 0.47), 0.0, height=0.45)
    kit.mosaic_panel(B, xm, yb, Z, 0.0, w=2.4, h=1.3, zc=2.5, seed=k)
    kit.wall_clock(B, xm, yb, Z, 0.0, zc=3.45, face="clock_%d" % (k + 1))
    kit.notice_board(B, xm - 2.2, yb, Z, 0.0, w=0.9, zc=1.7, seed=21 + k)
    B.thing(pre + "club_board", "board", (xm - 2.2, yb - 0.05, 1.7), 0.0, topic="club" if k == 0 else "lost")
    _lift_door(B, "lift_g_%d" % (k + 1), xm + 2.2, yb, Z, 0.0)
    # front: hat stand beside the door
    kit.hat_stand(B, xm + 1.7, 1.9, Z, 0.0)
    # extras
    if k == 0:
        _bike(B, ax(sb, 0.55), 8.1, dirv, mat=pal[4], z=Z)
        _pram(B, ax(sa, 0.55), 1.9, (0.0, 1.0), mat=pal[3], z=Z)
    else:
        kit.aquarium(B, ax(sb, 0.3), 8.1, Z, fyw(sb), w=1.0, seed=3)
        B.thing(pre + "aquarium", "screen", (ax(sb, 0.3), 8.1, 1.0), fyw(sb), what="aquarium")
    # the season (docs/city_dress.md): coats on the hat stand by the months, felt boots beside it in winter, a wet
    # floor inside the door and an umbrella drying open on rain days
    for nm, months, n in (("winter", (12, 1, 2), 2), ("autumn", (3, 4, 10, 11), 1)):
        with B.dress(pre + "stand_" + nm, months=months):
            dk.coats_on_stand(B, xm + 1.7, 1.9, Z, 0.0, season=nm, n=n, seed=k)
    with B.dress(pre + "stand_summer", months=(5, 6, 7, 8, 9), chance=0.4):
        dk.coats_on_stand(B, xm + 1.7, 1.9, Z, 0.0, season="summer", n=1, seed=k)
    with B.dress(pre + "winter", months=(12, 1, 2), weather_not=("rain",)):
        dk.boots(B, xm + 1.2, 1.7, Z, 0.0, kind="felt", seed=k)
        dk.boots(B, xm + 2.3, 1.75, Z, 10.0, kind="galoshes", seed=k + 1)
    with B.dress(pre + "rain", weather=("rain", "wet")):
        dk.floor_wet(B, xm, 2.0, Z, 0.0, w=1.2, d=1.1, seed=k)
        dk.umbrella_open(B, xm + 0.6 * sb, 4.2, Z, 30 + 150 * k, seed=k)     # the side away from the sofa


def _dress_pilotis(B):
    """The open ground under the slab (x -50..50, y 0..20, ceiling 5.1 m, piers at x = -50.4, -36, -14.4, 0, 14.4,
    36, 50.4, y 6.5 and 16.5): a games yard west and east, benches, planters, a bike rack."""
    Z = 0.0
    # west yard between piers 2 and 6: table tennis, chess, benches, planters
    kit.pingpong_table(B, -43.0, 12.0, Z, 0.0)
    B.thing("yard_pingpong_w", "play", (-43.0, 12.0, 0.77), 0.0, what="table_tennis")
    kit.chess_table(B, -46.0, 8.0, Z, 0.0, seed=1)
    for sgn in (-1, 1):
        kit.stool(B, -46.0 + sgn * 0.55, 8.0, Z, 90.0 + sgn * 90.0)
        B.thing("yard_chess_w_stool%d" % (sgn + 1), "seat", (-46.0 + sgn * 0.55, 8.0, 0.45), 180.0 - sgn * 90.0, height=0.45)
    B.thing("yard_chess_w", "play", (-46.0, 8.0, 0.73), 0.0, what="chess")
    for bx in (-46.0, -40.0):
        kit.bench(B, bx, 15.4, Z, 0.0, w=1.8, kind="park")
        B.thing("yard_bench_w_%d" % int(-bx), "seat", (bx, 15.4, 0.47), 0.0, height=0.45)
    # QA: no light in the yards at dusk: one lamp under the slab over each
    B.lamp((-43.0, 12.0, 4.95), lumens=1200, colour="#FFE0B0", kind="lobby", radius=9.0)
    B.lamp((43.0, 12.0, 4.95), lumens=1200, colour="#FFE0B0", kind="lobby", radius=9.0)
    _planter(B, -38.0, 8.2, seed=1)
    _planter(B, -49.0, 12.0, d=1.0, w=0.5, kind="ficus", seed=2)
    # east yard, mirrored with a second chess table instead of the second bench
    kit.pingpong_table(B, 43.0, 12.0, Z, 0.0)
    B.thing("yard_pingpong_e", "play", (43.0, 12.0, 0.77), 0.0, what="table_tennis")
    kit.chess_table(B, 46.0, 8.0, Z, 0.0, seed=2)
    for sgn in (-1, 1):
        kit.stool(B, 46.0 + sgn * 0.55, 8.0, Z, 90.0 + sgn * 90.0)
        B.thing("yard_chess_e_stool%d" % (sgn + 1), "seat", (46.0 + sgn * 0.55, 8.0, 0.45), 180.0 - sgn * 90.0, height=0.45)
    B.thing("yard_chess_e", "play", (46.0, 8.0, 0.73), 0.0, what="chess")
    kit.bench(B, 41.0, 15.4, Z, 0.0, w=1.8, kind="park")
    B.thing("yard_bench_e", "seat", (41.0, 15.4, 0.47), 0.0, height=0.45)
    _planter(B, 38.0, 8.2, seed=3)
    _planter(B, 49.0, 12.0, d=1.0, w=0.5, kind="ficus", seed=4)
    # a bike rack by each lobby (bikes lined up along y, leaning on a rail) and a bench in front of the pilotis row
    for cx, sgn in ((-18.0, 1), (18.0, -1)):
        box(B.detail, "CT_Steel", cx - 0.03, cx + 0.03, 10.5, 14.5, 0.5, 0.56)
        for j in range(2):
            _bike(B, cx + 0.45 * sgn, 11.4 + j * 1.2, (0.0, 1.0), mat=("CT_PlasterRed", "CT_PlasterBlue")[j], z=Z)


def _dress_roof(B, zr):
    """Roof terrace: chess under the pergola, planters, a telescope at the viewpoint, a notice board by the track."""
    kit.chess_table(B, 50.5, 12.2, zr, 0.0, seed=7)
    for sgn in (-1, 1):
        kit.stool(B, 50.5 + sgn * 0.55, 12.2, zr, 90.0 + sgn * 90.0)
        B.thing("roof_chess_stool%d" % (sgn + 1), "seat", (50.5 + sgn * 0.55, 12.2, zr + 0.45), 180.0 - sgn * 90.0, height=0.45)
    _lift_door(B, "lift_roof", (xb(22) + xb(24)) / 2, 11.0, zr, 0.0)
    B.thing("roof_chess", "play", (50.5, 12.2, zr + 0.73), 0.0, what="chess")
    for j, (x, y) in enumerate(((46.0, 6.5), (55.0, 14.0))):
        _planter(B, x, y, seed=20 + j, z=zr, kind=("fern", "ficus")[j % 2])
    kit.telescope(B, 30.5, 3.6, zr, 0.0)
    B.thing("roof_telescope", "machine", (30.5, 3.6, zr + 1.3), 0.0, what="telescope")


# ================================================================================================ round 2
# The shopping street (storeys 7-8, z 24..30) behind the glazed band of the middle segment (bays 10..21, x -21.6..21.6):
# a corridor 3.3 m deep and two storeys high (z 24..29.75) along the glass, shop units 3 m high behind it (the shops 6 m
# deep, the games room right back to the rear windows), and, in bay 13, the private stair of flat 5-12 (Priya Tulegenova)
# which goes DOWN from the street floor into the first level of her duplex (storeys 5-6, z 18..24). The street and the
# flat are reached by the storey teleports; the lobbies' stair slits do not lead up (the cores stay solid).
ZS = zf(7)                       # street floor 24.0
Z_SH = ZS + 3.0                  # shop ceilings (underside)
Z_CE = zf(9) - 0.25              # corridor ceiling (underside) 29.75
YC0 = Y_L + 0.3                  # inner face of the glazed band 4.7
YW = 8.0                         # shop fronts (face toward the corridor)
YE = Y_B - 0.3                   # inner face of the back wall 19.7
YU = 14.0                        # the shops' back walls
SX0, SX1 = xb(10), xb(22)
# id, first bay, end bay, wall colour, opening x0..x1 in the front wall, depth y
UNITS = [
    ("bake", 10, 12, "CT_PlasterYellow", (-20.4, -16.6), YU),
    ("fab", 12, 13, "CT_PlasterPink", (-13.7, -11.5), YU),
    ("tul", 13, 14, "CT_PlasterBlue", (-9.5, -8.5), YU),
    ("game", 14, 16, "CT_PlasterGreen", (-6.7, -0.5), YE),
    ("news", 16, 17, "CT_PlasterBlue", (0.6, 3.0), YU),
    ("groc", 17, 18, "CT_PlasterGreen", (4.2, 6.6), YU),
    ("toys", 18, 20, "CT_PlasterRed", (8.6, 13.0), YU),
    ("barb", 20, 22, "CT_PlasterGrey", (16.0, 20.0), YU),
]
UN = {u[0]: dict(id=u[0], x0=xb(u[1]), x1=xb(u[2]), mat=u[3], op=u[4], yend=u[5]) for u in UNITS}
HALL_HOLE = (-9.6, -8.4, 9.0, 13.6)         # flat 5-12's entry stair through the street floor
FX0, FX1 = xb(13) + 0.2, xb(14) - 0.2         # flat 5-12 between its party walls: -10.6 .. -7.4
FL1, FL2 = zf(5), zf(6)                       # its two levels, 18.0 and 21.0
INNER_HOLE = (FX0, FX0 + 1.0, 14.4, 18.7)     # the inner stair down to level 1, west wall
STEP_H, STEP_D = 3.0 / 16.0, 0.27
SV_X0 = xb(18)                                # the house services behind the toy shop and the barber: x 7.2 .. 21.6
SV_DOOR = (19.3, 20.3)                        # its door in the barber's back wall
VOID_Y = 7.6                                  # level 2 of flat 5-12 begins here: the gallery; in front, the double height


def _slab(B, x0, x1, y0, y1, zb, zt, hole=None, top="CT_Floor", body="CT_Concrete"):
    """A floor slab (collision) from zb to zt, top plate in `top`, with an optional rectangular hole (hx0, hx1, hy0, hy1)."""
    if hole:
        hx0, hx1, hy0, hy1 = hole
        rects = [(x0, hx0, y0, y1), (hx1, x1, y0, y1), (hx0, hx1, y0, hy0), (hx0, hx1, hy1, y1)]
    else:
        rects = [(x0, x1, y0, y1)]
    for a, b, c, d in rects:
        box(B.m, body, a, b, c, d, zb, zt - 0.01)
        box(B.m, top, a, b, c, d, zt - 0.01, zt, faces="Z")


def _wallx(B, mat, x0, x1, y0, y1, z0, z1, faces="all"):
    box(B.m, mat, x0, x1, y0, y1, z0, z1, faces=faces)


def _stairs(B, xa, xb_, y0, ztop, zfloor, n=16, dy=1.0, top="CT_WoodLight"):
    """A straight stair of n risers between ztop and zfloor along y (dy=+1: toward +y from y0), solid blocks (collision), wood treads.
    The tread k (1..n-1) is a block from the floor up to its surface; the last riser is the floor itself."""
    rise = (ztop - zfloor) / n
    for k in range(1, n):
        ya = y0 + dy * STEP_D * (k - 1)
        yb = y0 + dy * STEP_D * k
        lo, hi = min(ya, yb), max(ya, yb)
        zt = ztop - rise * k
        box(B.m, "CT_Concrete", xa, xb_, lo, hi, zfloor, zt - 0.02)
        box(B.m, top, xa, xb_, lo, hi, zt - 0.02, zt, faces="Zxy" if dy > 0 else "ZxY")
    return y0 + dy * STEP_D * (n - 1)


def _lift_door(B, tid, cx, cy, z, yaw):
    """A lift door in a wall: steel frame, two leaves, a call button; the wall is at (cx, cy) for yaw 0 (normal -y) and for yaw 90
    (normal +x, cy runs along the wall). Thing: kind door, to=lift (a caption for now)."""
    def bx(u0, u1, v0, v1, z0, z1, mat, faces="all"):
        if yaw == 0:
            box(B.detail, mat, cx + u0, cx + u1, cy - v1, cy - v0, z + z0, z + z1, faces=faces)
        else:
            box(B.detail, mat, cx + v0, cx + v1, cy + u0, cy + u1, z + z0, z + z1, faces=faces)
    bx(-0.55, 0.55, 0.0, 0.05, 0.0, 2.2, "CT_Steel")
    bx(-0.45, -0.005, 0.05, 0.075, 0.0, 2.1, "CT_SteelWhite")
    bx(0.005, 0.45, 0.05, 0.075, 0.0, 2.1, "CT_SteelWhite")
    bx(-0.04, 0.04, 0.075, 0.09, 0.0, 2.1, "CT_Steel")
    bx(0.62, 0.7, 0.0, 0.03, 1.0, 1.2, "CT_ConcreteWhite")
    bx(0.645, 0.675, 0.03, 0.045, 1.07, 1.13, "CT_Steel")
    px, py = (cx, cy - 0.04) if yaw == 0 else (cx + 0.04, cy)
    B.thing(tid, "door", (px, py, z + 1.1), yaw, to="lift")


def _street_shell(B):
    """Floor, corridor ceiling, shop fronts with openings, party walls, shop ceilings, the hall of flat 5-12."""
    # the street floor: one slab over the whole segment with the hole of flat 5-12's stair
    _slab(B, SX0, SX1, Y_L + 0.2, YE + 0.3, ZS - 0.3, ZS, hole=HALL_HOLE)
    # the corridor ceiling (two storeys high), plain
    _wallx(B, "CT_Interior", SX0, SX1, YC0, YW + 0.2, Z_CE, Z_CE + 0.25)
    for key in UN:
        u = UN[key]
        x0, x1, mat = u["x0"], u["x1"], u["mat"]
        o0, o1 = u["op"]
        zo = ZS + 2.55
        # front wall (face toward the corridor at y = YW), piers and a tall fascia over the opening
        _wallx(B, mat, x0, o0, YW, YW + 0.2, ZS, Z_CE)
        _wallx(B, mat, o1, x1, YW, YW + 0.2, ZS, Z_CE)
        _wallx(B, mat, o0, o1, YW, YW + 0.2, zo, Z_CE)
        # side walls inside, the back wall, the shop ceiling
        ye = u["yend"]
        _wallx(B, mat, x0, x0 + 0.1, YW + 0.2, ye, ZS, Z_SH, faces="xXyY")
        _wallx(B, mat, x1 - 0.1, x1, YW + 0.2, ye, ZS, Z_SH, faces="xXyY")
        if ye < YE and key == "barb":
            # the barber's back wall has a door to the house services behind: the laundry and the post window
            d0, d1 = SV_DOOR
            _wallx(B, mat, x0, d0, ye, ye + 0.2, ZS, Z_SH, faces="xXyY")
            _wallx(B, mat, d1, x1, ye, ye + 0.2, ZS, Z_SH, faces="xXyY")
            _wallx(B, mat, d0, d1, ye, ye + 0.2, ZS + 2.2, Z_SH, faces="yYz")
        elif ye < YE:
            _wallx(B, mat, x0, x1, ye, ye + 0.2, ZS, Z_SH, faces="xXyY")
        _wallx(B, "CT_Interior", x0, x1, YW + 0.2, ye, Z_SH, Z_SH + 0.2)
    # a threshold strip in every opening so the floor reads as a doorsill
    for key in UN:
        o0, o1 = UN[key]["op"]
        box(B.detail, "CT_ConcreteDark", o0, o1, YW - 0.04, YW + 0.2, ZS, ZS + 0.012, faces="Z")


def _flat_shell(B):
    """Flat 5-12 (bay 13): party walls, the two levels' floors, the stair down from the street hall, the inner stair to level 1."""
    for xa, xz in ((FX0 - 0.2, FX0), (FX1, FX1 + 0.2)):
        _wallx(B, "CT_Interior", xa, xz, Y_L + 0.3, YE, FL1 - 0.3, ZS - 0.3, faces="xXyY")
    _slab(B, FX0 - 0.2, FX1 + 0.2, Y_L + 0.3, YE, FL1 - 0.3, FL1, top="CT_Floor")
    # level 2 stops at the gallery's edge: in front of it the living room below is double-height, up to the big window
    _slab(B, FX0 - 0.2, FX1 + 0.2, VOID_Y, YE, FL2 - 0.3, FL2, hole=INNER_HOLE, top="CT_Floor")
    # the gallery's parapet: solid (collision), plastered, a wooden handrail on top
    _wallx(B, "CT_Interior", FX0, FX1, VOID_Y, VOID_Y + 0.12, FL2, FL2 + 0.95, faces="yYZ")
    box(B.detail, "CT_WoodLight", FX0, FX1, VOID_Y - 0.03, VOID_Y + 0.15, FL2 + 0.95, FL2 + 1.0, faces="yYZz")
    # the entry stair: from the hall's landing (z 24) down along +y to level 2's floor, in the middle of the hole
    _stairs(B, HALL_HOLE[0], HALL_HOLE[1], HALL_HOLE[2], ZS, FL2, dy=1.0)
    # the inner stair, west wall: from level 2 down toward +y to level 1
    _stairs(B, INNER_HOLE[0], INNER_HOLE[1], INNER_HOLE[2] - 0.0, FL2, FL1, dy=1.0)


def _stand(B, sid, kind, x, y, z, yaw):
    B.spot(sid, kind, (x, y, z), yaw)


def _fascia(B, key, sign, w=2.2, zc=3.75):
    """The shop's sign on the tall fascia over its opening."""
    u = UN[key]
    kit.sign_plate(B, (u["op"][0] + u["op"][1]) / 2, YW, ZS, 0.0, name=sign, w=w, zc=zc)


def _street(B):
    """The street itself: lamps, benches, boards, the clock, the phone, the photo booth, then each unit."""
    Z = ZS
    for x in (-18.5, -12.6, -3.6, 3.6, 11.4):                 # r7: a pool of light at the shop doors, dusk between
        kit.pendant(B, x, 7.05, Z_CE, drop=2.7, kind="cone", light=True, lumens=620, colour="#FFD69C", lamp_kind="public", radius=7.0)
    # benches under the glazed band (the sitter looks across the street at the shops), planters between them
    for k, bx in enumerate((-14.0, -1.5, 11.5)):
        kit.bench(B, bx, YC0 + 0.35, Z, 180.0, w=1.8, kind="park")
        B.thing("street_bench_%d" % (k + 1), "seat", (bx, YC0 + 0.35, Z + 0.47), 180.0, height=0.45)
        _stand(B, "street_bench_%d" % (k + 1), "bench", bx, YC0 + 1.0, Z, 180.0)
    kit.planter(B, 6.0, YC0 + 0.3, Z, 0.0, w=1.4, d=0.45, h=0.5, seed=40)
    # boards on the piers between shops: the running notices, and the hours
    kit.notice_board(B, -15.5, YW, Z, 0.0, w=1.0, zc=1.6, seed=51)
    B.thing("street_board", "board", (-15.5, YW - 0.05, Z + 1.6), 0.0, topic="local")
    kit.notice_board(B, -0.3, YW, Z, 0.0, w=0.9, zc=1.6, seed=52)
    B.thing("street_hours", "board", (-0.3, YW - 0.05, Z + 1.6), 0.0, topic="timetable")
    kit.wall_clock(B, 5.4, YW, Z, 0.0, zc=4.6, r=0.3, face="clock_2")
    # light switch on the pier between the news stand and the grocery
    x = 3.6
    box(B.detail, "CT_ConcreteWhite", x - 0.04, x + 0.04, YW - 0.015, YW, Z + 1.24, Z + 1.36, faces="yXxzZ")
    box(B.detail, "CT_Steel", x - 0.015, x + 0.015, YW - 0.025, YW - 0.015, Z + 1.28, Z + 1.32, faces="yXxzZ")
    B.thing("street_switch", "machine", (x, YW - 0.03, Z + 1.3), 0.0, what="switch", switch="hall")
    # the payphone on the west end wall, the photo booth at the east end
    _lift_door(B, "lift_street", SX0, 5.3, Z, 90.0)
    kit.wall_phone(B, SX0 + 0.0, 6.2, Z, 90.0, zc=1.45)
    B.thing("street_phone", "machine", (SX0 + 0.1, 6.2, Z + 1.45), 90.0, what="payphone")
    kit.photo_booth(B, 20.7, 6.7, Z, 180.0)
    B.thing("street_photo", "machine", (20.7, 6.7, Z + 1.2), 180.0, what="photo_booth")
    _stand(B, "street_photo_spot", "stand", 20.7, 7.9, Z, 0.0)
    for key, fn in (("bake", _u_bake), ("fab", _u_fab), ("tul", _u_hall), ("game", _u_game), ("news", _u_news),
                    ("groc", _u_groc), ("toys", _u_toys), ("barb", _u_barber)):
        fn(B, UN[key])
    if os.environ.get("UNITE_PREVIEW"):           # preview only: the game lights the shops through the walls (shadowless lamps)
        for key in UN:
            B.lamp(((UN[key]["x0"] + UN[key]["x1"]) / 2, 10.8, Z + 2.5), lumens=500, kind="public", radius=6.0, fixture=False)
        B.lamp((-9.0, 11.0, ZS + 2.0), lumens=400, kind="public", radius=4.0, fixture=False)
        B.lamp((-9.0, 12.0, FL2 + 2.0), lumens=500, kind="public", radius=5.0, fixture=False)
        B.lamp((-9.0, 7.0, FL2 + 2.0), lumens=500, kind="public", radius=5.0, fixture=False)
        B.lamp((-9.0, 7.0, FL1 + 2.0), lumens=500, kind="public", radius=5.0, fixture=False)
        B.lamp((-9.0, 15.0, FL1 + 2.0), lumens=500, kind="public", radius=5.0, fixture=False)
    _stand(B, "street_view_w", "view", -19.0, 6.6, Z, 180.0)
    _stand(B, "street_view_e", "view", 12.0, 6.6, Z, 180.0)


def _counter(B, tid, x, y, z, w, shop, front, role="seller", service="shop", top="CT_TileWhite", spots=None):
    c = kit.shop_counter(B, x, y, z, 0.0, w=w, front=front, top=top)
    B.thing(tid, "counter", (x, y, z + 1.1), 0.0, role=role, service=service, shop=shop)
    if spots:
        _stand(B, spots + "_staff", "work", x, y + 0.9, z, 0.0)
        _stand(B, spots + "_customer", "counter", x, y - 0.8, z, 180.0)
    return c


def _u_bake(B, u):
    Z = ZS
    _fascia(B, "bake", "sign_bread", 2.4)
    kit.awning(B, -18.5, YW, Z, 0.0, w=3.8, proj=0.7, zt=2.95, mat="CT_PlasterRed", mat2="CT_TileWhite")
    kit.sandwich_board(B, -16.2, 7.15, Z, 15.0, name="menu_0")
    _counter(B, "bake_counter", -17.8, 10.5, Z, 2.4, "bakery", "CT_WoodLight", spots="bake")   # r8: not one more coral counter
    kit.bread_rack(B, -20.95, 11.6, Z, 90.0)
    B.thing("bake_rack", "machine", (-20.95, 11.6, Z + 1.0), 90.0, what="bread_rack")
    kit.shop_shelf(B, -18.6, YU, Z, 0.0, w=1.6, goods="boxes", levels=3, seed=5)
    kit.sack(B, -20.8, 9.2, Z, 20.0)
    kit.sack(B, -20.4, 9.5, Z, 80.0)
    kit.pendant(B, -18.4, 9.6, Z_SH, drop=0.55, kind="cone", light=True, lumens=620, colour="#FFC47E", lamp_kind="public", radius=5.5)
    kit.menu_board(B, u["x1"] - 0.1, 11.4, Z, 270.0, name="price_0", w=0.8)
    kit.picture(B, u["x0"] + 0.1, 13.0, Z, 90.0, name="painting_still_life", w=0.7, zc=1.75)
    kit.rug(B, -18.3, 9.2, Z + 0.01, 0.0, w=2.6, d=0.8, name="rug_2", seed=3)
    _stand(B, "bake_browse", "stand", -20.1, 10.4, Z, 90.0)


def _u_fab(B, u):
    Z = ZS
    _fascia(B, "fab", "sign_fabric", 1.8)
    _counter(B, "fab_counter", -12.6, 9.55, Z, 1.8, "fabrics", "CT_PlasterPink", spots="fab")
    kit.shop_shelf(B, -14.3, 11.6, Z, 90.0, w=1.6, goods="fabric", seed=3)
    B.thing("fab_bolts", "shelf", (-14.15, 11.6, Z + 1.1), 90.0, topic="art")
    kit.bin_rack(B, -10.9, 11.5, Z, 270.0, cols=5, rows=7)
    B.thing("fab_buttons", "machine", (-11.0, 11.5, Z + 1.0), 270.0, what="button_drawers")
    kit.sewing_table(B, -12.6, 13.0, Z, 0.0)
    B.thing("fab_sewing", "craft", (-12.6, 13.0, Z + 0.95), 0.0, what="sewing_machine")
    kit.stool(B, -12.6, 13.75, Z, 180.0)
    B.thing("fab_sewing_stool", "seat", (-12.6, 13.75, Z + 0.45), 0.0, height=0.45)
    kit.mirror(B, -12.6, 14.0, Z, 0.0, zc=1.5, w=0.55, h=1.0)
    kit.poster(B, -14.3, 13.2, Z, 90.0, name="fabric_1", w=0.6, zc=1.7)
    kit.rug(B, -12.6, 10.8, Z + 0.01, 0.0, w=1.6, d=0.9, name="rug_6", seed=6)
    kit.pendant(B, -12.6, 10.3, Z_SH, drop=0.5, kind="cone", light=True, lumens=560, colour="#FFD8CC", lamp_kind="public", radius=5.0)


def _u_hall(B, u):
    """The private hall of flat 5-12: a door in the corridor, a hall with the stair hole and its rails."""
    Z = ZS
    kit.rug(B, -9.0, 7.35, Z + 0.01, 0.0, w=1.0, d=0.6, name="rug_2", seed=2)
    kit.plant(B, -10.2, 7.55, Z, 0.0, kind="fern", pot="CT_PlasterRed", h=0.9, seed=61)
    kit.poster(B, -8.1, YW, Z, 0.0, name="paper_typed", w=0.22, zc=1.55)
    B.thing("tul_door", "door", (-9.0, YW - 0.02, Z + 1.3), 0.0, to="flat")
    hx0, hx1, hy0, hy1 = HALL_HOLE
    for xr in (hx0 - 0.04, hx1 + 0.04):
        B.railing([(xr, hy0 + 0.35), (xr, hy1)], Z, h=0.95, post=1.4)
    B.railing([(hx0 - 0.04, hy1 + 0.04), (hx1 + 0.04, hy1 + 0.04)], Z, h=0.95, post=1.4)
    kit.picture(B, u["x0"] + 0.1, 10.8, Z, 90.0, name="painting_sea_calm", w=0.7, zc=1.65)
    kit.mirror(B, u["x1"] - 0.1, 11.3, Z, 270.0, zc=1.5, w=0.5, h=0.9)
    kit.hat_stand(B, -10.2, 13.6, Z, 0.0)
    B.thing("tul_hats", "machine", (-10.2, 13.6, Z + 1.2), 0.0, what="hat_stand")
    kit.pendant(B, -9.0, 10.5, Z_SH, drop=0.5, kind="opal", light=True, lumens=450, colour="#FFE0B0", lamp_kind="public", radius=4.5)


def _u_game(B, u):
    """The games room: table tennis, chess, checkers, dominoes, table football, a score board, spectators' bench."""
    Z = ZS
    _fascia(B, "game", "sign_quiet", 1.6)
    kit.pingpong_table(B, -3.6, 16.4, Z, 0.0)
    B.thing("game_pingpong", "play", (-3.6, 16.4, Z + 0.77), 0.0, what="table_tennis")
    _stand(B, "game_pingpong_a", "stand", -3.6, 15.1, Z, 180.0)
    _stand(B, "game_pingpong_b", "stand", -3.6, 17.7, Z, 0.0)
    for k, (tx, what) in enumerate(((-6.0, "chess"), (-4.4, "checkers"))):
        kit.chess_table(B, tx, 10.9, Z, 0.0, seed=k + 5)
        for sgn in (-1, 1):
            kit.stool(B, tx + sgn * 0.55, 10.9, Z, 90.0 + sgn * 90.0)
            B.thing("game_%s_stool%d" % (what, sgn + 1), "seat", (tx + sgn * 0.55, 10.9, Z + 0.45), 180.0 - sgn * 90.0, height=0.45)
        B.thing("game_" + what, "play", (tx, 10.9, Z + 0.73), 0.0, what=what)
        _stand(B, "game_%s_seat" % what, "table", tx - 0.55, 10.9, Z, 90.0)
    d = B.detail
    tb = kit.table(B, -2.8, 10.9, Z, 0.0, w=0.8, d=0.8)
    for ci, (cu, cv, dy) in enumerate(((0.0, -0.7, 0.0), (0.0, 0.7, 180.0), (-0.7, 0.0, 90.0))):
        kit.chair(B, -2.8 + cu, 10.9 + cv, Z, dy, kind="wood")
        B.thing("game_dominoes_chair%d" % ci, "seat", (-2.8 + cu, 10.9 + cv, Z + 0.45), dy, height=0.45)
    for k in range(7):
        ux, vx = -0.22 + k * 0.07, 0.04 * ((-1) ** k)
        box(d, "CT_ConcreteDark", -2.8 + ux - 0.03, -2.8 + ux + 0.03, 10.9 + vx - 0.055, 10.9 + vx + 0.055, tb["top"], tb["top"] + 0.014, faces="xXyYZ")
    B.thing("game_dominoes", "play", (-2.8, 10.9, tb["top"]), 0.0, what="dominoes")
    _stand(B, "game_dominoes_seat", "table", -3.5, 10.9, Z, 90.0)
    kit.table_football(B, -0.85, 13.6, Z, 90.0)
    B.thing("game_football", "play", (-0.85, 13.6, Z + 0.85), 0.0, what="table_football")
    kit.blackboard(B, u["x0"] + 0.1, 13.6, Z, 90.0, w=1.6, writing=None, seed=3)
    B.thing("game_scores", "board", (u["x0"] + 0.15, 13.6, Z + 1.5), 90.0, topic="rules")
    kit.notice_board(B, u["x0"] + 0.1, 16.8, Z, 90.0, w=0.9, zc=1.6, seed=57)
    B.thing("game_rules", "board", (u["x0"] + 0.15, 16.8, Z + 1.6), 90.0, topic="club")
    kit.bench(B, u["x1"] - 0.42, 18.2, Z, 270.0, w=1.5, kind="park")        # homes pass: its back was in the wall
    B.thing("game_bench", "seat", (u["x1"] - 0.3, 18.2, Z + 0.47), 270.0, height=0.45)
    _stand(B, "game_bench_spot", "bench", u["x1"] - 0.9, 18.2, Z, 270.0)
    kit.wall_shelf(B, -3.6, YE, Z, 0.0, w=1.3, zt=1.8)
    B.thing("game_trophies", "board", (-3.6, YE - 0.1, Z + 2.0), 0.0, topic="exhibit")
    kit.wall_clock(B, u["x1"] - 0.1, 12.5, Z, 270.0, zc=2.4, r=0.22, face="clock_3")
    kit.rug(B, -4.2, 11.9, Z + 0.01, 0.0, w=4.6, d=0.9, name="rug_3", seed=3)
    kit.pendant(B, -3.6, 12.6, Z_SH, drop=0.5, kind="cone")
    kit.pendant(B, -3.6, 15.0, Z_SH, drop=0.5, kind="cone", light=True, lumens=900, colour="#FFE8C0", lamp_kind="public", radius=9.0)


def _u_news(B, u):
    Z = ZS
    _fascia(B, "news", "sign_books", 1.8)
    _counter(B, "news_counter", 1.8, 9.55, Z, 1.9, "bookshop", "CT_PlasterBlue", spots="news")
    kit.newspaper(B, 1.2, 9.55, Z + 1.05, 20.0, seed=3)
    kit.magazine_rack(B, u["x0"] + 0.1, 11.4, Z, 90.0, w=1.0)
    B.thing("news_mags", "shelf", (u["x0"] + 0.3, 11.4, Z + 0.9), 90.0, topic="travel")
    kit.bookshelf(B, u["x1"] - 0.1, 11.6, Z, 270.0, w=1.2, topic="local", seed=4)
    B.thing("news_books", "shelf", (u["x1"] - 0.3, 11.6, Z + 1.0), 270.0, topic="local")
    kit.wall_map(B, 1.8, YU, Z, 0.0, w=1.3, zc=1.8, name="map_town")
    kit.poster(B, u["x0"] + 0.1, 13.0, Z, 90.0, name="poster_cons_1", w=0.6, zc=1.7)
    kit.rug(B, 1.8, 11.4, Z + 0.01, 0.0, w=1.4, d=1.4, name="rug_1", seed=1)
    B.thing("news_map", "board", (1.8, YU - 0.05, Z + 1.8), 0.0, topic="travel")
    kit.pendant(B, 1.8, 10.2, Z_SH, drop=0.5, kind="cone", light=True, lumens=560, colour="#FFEBD2", lamp_kind="public", radius=5.0)


def _u_groc(B, u):
    Z = ZS
    _fascia(B, "groc", "sign_milk", 1.8)
    kit.awning(B, 5.4, YW, Z, 0.0, w=2.8, proj=0.6, zt=2.95, mat="CT_PlasterGreen", mat2="CT_TileWhite")
    _counter(B, "groc_counter", 5.4, 9.55, Z, 1.9, "corner_grocery", "CT_PlasterGreen", spots="groc")
    kit.shop_shelf(B, u["x0"] + 0.1, 11.6, Z, 90.0, w=1.7, goods="boxes", levels=3, seed=7)
    kit.shop_shelf(B, u["x1"] - 0.1, 11.6, Z, 270.0, w=1.7, goods="boxes", levels=3, seed=8)
    kit.poster(B, 5.4, YU, Z, 0.0, name="poster_health", w=0.7, zc=1.9)
    kit.rug(B, 5.4, 11.6, Z + 0.01, 0.0, w=1.4, d=1.6, name="rug_7", seed=7)
    kit.crate(B, 4.3, 7.2, Z, 0.0, fill="CT_PlasterRed", seed=1)
    B.thing("groc_apples", "machine", (4.6, 7.2, Z + 0.4), 0.0, what="fruit_crates")
    kit.kitchen_scales(B, 4.7, 9.55, Z + 1.05, 0.0)
    kit.pendant(B, 5.4, 10.2, Z_SH, drop=0.5, kind="cone", light=True, lumens=600, colour="#F4FFE6", lamp_kind="public", radius=5.0)


def _u_toys(B, u):
    Z = ZS
    _fascia(B, "toys", "sign_toys", 2.2)
    kit.awning(B, 10.8, YW, Z, 0.0, w=4.6, proj=0.7, zt=2.95, mat="CT_PlasterYellow", mat2="CT_TileWhite")
    _counter(B, "toys_counter", 12.0, 10.4, Z, 2.0, "toy_shop", "CT_PlasterYellow", spots="toys")
    kit.display_case(B, 8.0, 10.5, Z, 90.0, w=1.3, goods="toys", seed=3)
    kit.toy_house(B, 8.5, 13.0, Z, 0.0)
    B.thing("toys_house", "machine", (8.5, 13.0, Z + 0.7), 0.0, what="toy_house")
    kit.toy_bin(B, 10.6, 13.2, Z, 0.0, seed=1)
    B.thing("toys_bins", "machine", (11.0, 13.2, Z + 0.4), 0.0, what="toy_bin")
    kit.poster(B, u["x1"] - 0.1, 12.2, Z, 270.0, name="kids_1", w=0.7, zc=1.8)
    kit.poster(B, 11.0, YU, Z, 0.0, name="kids_3", w=0.8, zc=1.8)
    kit.rug(B, 9.8, 12.0, Z + 0.01, 0.0, w=2.6, d=2.4, name="rug_round_0", round=True)
    kit.pendant(B, 10.8, 10.0, Z_SH, drop=0.55, kind="opal", light=True, lumens=620, colour="#FFD88A", lamp_kind="public", radius=5.5)


def _u_barber(B, u):
    Z = ZS
    _fascia(B, "barb", "sign_barber", 2.2)
    for k, cy in enumerate((10.7, 12.4)):
        kit.barber_chair(B, 16.2, cy, Z, 270.0)
        kit.mirror(B, u["x0"] + 0.1, cy, Z, 90.0, zc=1.5, w=0.8, h=1.1)
        B.thing("barber_chair_%d" % (k + 1), "machine", (16.2, cy, Z + 0.7), 270.0, what="haircut")
        _stand(B, "barber_chair_%d" % (k + 1), "seat", 16.2, cy, Z, 270.0)
    kit.wall_shelf(B, u["x0"] + 0.1, 11.55, Z, 90.0, w=1.2, zt=1.0)
    B.thing("barber_shelf", "board", (u["x0"] + 0.3, 11.55, Z + 1.15), 90.0, what="barber_shelf")
    kit.menu_board(B, 18.0, YU, Z, 0.0, name="sign_barber", w=1.0)
    kit.picture(B, 16.8, YU, Z, 0.0, name="painting_portrait", w=0.6, zc=1.7)
    kit.rug(B, 17.4, 11.6, Z + 0.01, 0.0, w=2.2, d=3.0, name="rug_3", seed=8)
    kit.reception_desk(B, 19.9, 9.6, Z, 0.0, w=1.4)
    B.thing("barber_desk", "counter", (19.9, 9.6, Z + 1.0), 0.0, role="barber", service="reception")
    _stand(B, "barber_desk_staff", "work", 19.9, 10.5, Z, 0.0)
    kit.bench(B, u["x1"] - 0.42, 12.2, Z, 270.0, w=1.5, kind="park")        # homes pass: its back was in the wall
    B.thing("barber_bench", "seat", (u["x1"] - 0.3, 12.2, Z + 0.47), 270.0, height=0.45)
    kit.magazine_rack(B, u["x1"] - 0.1, 13.4, Z, 270.0, w=0.8)
    B.thing("barber_mags", "shelf", (u["x1"] - 0.3, 13.4, Z + 0.9), 270.0, topic="art")
    kit.pendant(B, 18.0, 10.6, Z_SH, drop=0.55, kind="opal", light=True, lumens=650, colour="#EEF4FF", lamp_kind="public", radius=5.5)



def _flat(B):
    """Flat 5-12, the home of Priya Tulegenova (75, a pensioner, who likes her bench, the sunrise and the shops of the street
    she lives over), a true duplex of the house: you come down from the street hall to level 2 (z 21): the gallery at the
    front with her letter desk over the void, the stair hall, the kitchen at the back. Level 1 (z 18) is the double-height
    living room at the big window (two storeys of glass, the sea at dawn), then her sewing corner, the postcard shelf and the
    wardrobe, and at the back the bedroom with the reading chair by the back window; the inner stair joins them."""
    A, Zb = FL2, FL1
    xm = (FX0 + FX1) / 2
    # ---------------------------------------------------------------- level 1: the double-height living room
    h2.soft_curtains(B, xm, YC0, Zb, 180.0, w=2.6, h=5.5, mat="CT_PlasterYellow")
    kit.tv_set(B, FX0 + 0.3, 7.6, Zb, 90.0)
    B.thing("tul_tv", "screen", (FX0 + 0.3, 7.6, Zb + 0.85), 90.0, what="tv")
    kit.sofa(B, FX1 - 0.45, 7.5, Zb, 270.0, seats=2, mat="CT_PlasterRed")
    B.thing("tul_sofa", "seat", (FX1 - 0.45, 7.5, Zb + 0.47), 270.0, height=0.45)
    kit.armchair(B, -8.15, 5.6, Zb, 0.0, mat="CT_PlasterGreen")             # her chair faces the glass: the sea at dawn
    B.thing("tul_armchair", "seat", (-8.15, 5.6, Zb + 0.47), 0.0, height=0.45)
    ct = kit.coffee_table(B, -9.15, 7.5, Zb, 90.0)
    kit.teapot(B, -9.15, 7.3, ct["top"], 0.0)
    kit.cup(B, -9.1, 7.7, ct["top"], 0.0)
    kit.newspaper(B, -9.2, 7.85, ct["top"], 15.0, seed=5)
    kit.rug(B, -9.0, 7.0, Zb + 0.01, 0.0, w=1.7, d=2.4, name="rug_4", seed=4)
    kit.floor_lamp(B, FX0 + 0.3, 6.3, Zb, 0.0)
    kit.plant(B, FX0 + 0.55, 5.5, Zb, 0.0, kind="ficus", pot="CT_PlasterBlue", h=1.8, seed=12)     # homes pass: off the wall and the drapes
    kit.picture(B, FX1, 5.6, Zb, 270.0, name="painting_lighthouse", w=0.8, zc=3.3)      # high on the double-height wall
    kit.notice_board(B, FX0, 9.3, Zb, 90.0, w=0.8, zc=1.6, seed=62)
    for k, nm in enumerate(("travel_0", "travel_2", "travel_3", "travel_4")):
        kit.poster(B, FX0 + 0.04, 9.05 + 0.22 * (k % 2), Zb + 0.18 * (k // 2) - 0.1, 90.0, name=nm, w=0.2, zc=1.62)
    B.thing("tul_postcards", "board", (FX0 + 0.08, 9.3, Zb + 1.6), 90.0, topic="travel")
    B.thing("tul_window_low", "board", (xm, YC0 + 0.05, Zb + 1.5), 180.0, topic="view")
    # her good china in a glass cabinet by the sofa: opens (the cups from Alma-Ata)
    kit.display_case(B, FX1 - 0.3, 9.2, Zb, 270.0, w=0.9, d=0.45, goods="jars", seed=21)
    B.thing("tul_china", "board", (FX1 - 0.4, 9.2, Zb + 0.9), 270.0, what="cabinet")
    # ---------------------------------------------------------------- level 1: sewing corner, postcard album, wardrobe
    kit.picture(B, FX1, 15.55, Zb, 270.0, name="painting_sea_night", w=0.6, zc=1.5)      # leap: over her bed
    kit.sewing_table(B, -9.9, 11.3, Zb, 0.0)
    B.thing("tul_sewing", "craft", (-9.9, 11.3, Zb + 0.95), 180.0, what="sewing_machine")
    kit.stool(B, -9.9, 12.05, Zb, 180.0)
    B.thing("tul_sewing_stool", "seat", (-9.9, 12.05, Zb + 0.45), 0.0, height=0.45)
    kit.bookshelf(B, FX1, 11.9, Zb, 270.0, w=1.2, topic="travel", seed=6)
    B.thing("tul_album", "shelf", (FX1 - 0.3, 11.9, Zb + 1.0), 270.0, topic="travel")
    kit.wardrobe(B, FX0, 13.5, Zb, 90.0, w=1.0)
    B.thing("tul_wardrobe", "board", (FX0 + 0.3, 13.5, Zb + 1.2), 90.0, topic="store")
    kit.rug(B, -9.0, 12.0, Zb + 0.01, 0.0, w=1.4, d=1.8, name="rug_5", seed=5)
    # ---------------------------------------------------------------- level 1: the bedroom at the back, the reading chair
    kit.bed(B, FX1 - 0.55, 15.5, Zb, 0.0, size="single", blanket="CT_PlasterGreen")
    B.thing("tul_bed", "bed", (FX1 - 0.55, 15.5, Zb + 0.5), 0.0, rest="private", height=0.5)
    kit.bedside_table(B, FX1 - 0.3, 16.85, Zb, 0.0, lamp=True)
    hk.photo_frame(B, "tul_photo", FX1 - 0.3, 16.85, 0.0, z=Zb)
    kit.armchair(B, -8.3, 18.8, Zb, 180.0, mat="CT_PlasterYellow")
    B.thing("tul_nook", "seat", (-8.3, 18.8, Zb + 0.47), 180.0, height=0.45)
    kit.floor_lamp(B, FX1 - 0.3, 17.6, Zb, 0.0, light=True)
    kit.books_stack(B, -8.3, 18.0, Zb, 0.0, n=3, seed=2)
    h2.soft_curtains(B, -9.0, YE, Zb + 0.6, 0.0, w=1.6, h=1.85, mat="CT_PlasterBlue")
    # ---------------------------------------------------------------- level 2: the gallery over the living room
    tb = kit.table(B, -9.3, 7.95, A, 0.0, w=1.0, d=0.5)
    kit.table_lamp(B, -9.65, 7.9, tb["top"], 0.0)
    kit.newspaper(B, -9.15, 7.95, tb["top"], 80.0, seed=8)
    kit.chair(B, -9.3, 8.55, A, 0.0, kind="wood")
    B.thing("tul_desk", "board", (-9.3, 7.95, A + 0.8), 180.0, what="desk")
    B.thing("tul_window", "board", (-7.95, 7.75, A + 1.1), 180.0, topic="view")
    kit.plant(B, FX0 + 0.48, 8.1, A, 0.0, kind="fern", pot="CT_PlasterBlue", h=0.8, seed=11)
    # the stair hall of level 2: pictures on the lanes' walls
    kit.picture(B, FX0, 10.6, A, 90.0, name="painting_dunes", w=0.6, zc=1.7)
    kit.picture(B, FX1, 11.2, A, 270.0, name="painting_pines", w=0.6, zc=1.7)
    B.thing("tul_photos", "board", (FX1 - 0.06, 11.2, A + 1.7), 270.0, topic="local")
    # ---------------------------------------------------------------- level 2: kitchen
    kit.kitchen_unit(B, FX1 - 0.3, 16.6, A, 270.0, modules="cupboard,sink,stove,fridge", wall_cupboards=False)
    hk.cupboard_thing(B, "tul_cupboard", FX1 - 0.3, 16.6, 270.0, z=A, modules="cupboard,sink,stove,fridge", k=0)
    B.thing("tul_sink", "machine", (FX1 - 0.3, 16.8, A + 1.0), 270.0, what="sink")
    B.thing("tul_stove", "machine", (FX1 - 0.3, 16.2, A + 1.0), 270.0, what="stove")
    # reach audit: a smaller table at the edge of the floor (x -9.6, the void over the bedroom beyond) leaves 0.75 m free
    # to the kitchen unit (was 0.34 m: the back of the kitchen, the sink and the radio could not be reached)
    tb = kit.table(B, -9.3, 16.8, A, 0.0, w=0.6, d=0.7)
    kit.samovar(B, -9.3, 16.8, tb["top"], 0.0)
    hk.note_left(B, "tul_note", -9.45, 17.07, tb["top"])
    B.thing("tul_samovar", "machine", (-9.3, 16.8, A + 1.05), 0.0, what="samovar")
    # the corner of the table where a parcel for Priya is put down (quest un_parcel)
    box(B.detail, "CT_PlasterRed", -9.2, -9.02, 16.48, 16.62, tb["top"], tb["top"] + 0.006, faces="Z")
    B.thing("tul_parcel", "board", (-9.1, 16.55, A + 0.8), 0.0, what="parcel")
    kit.chair(B, -9.3, 16.05, A, 180.0, kind="wood")
    B.thing("tul_kitchen_seat", "seat", (-9.3, 16.05, A + 0.45), 180.0, height=0.45)
    kit.chair(B, -9.3, 17.55, A, 0.0, kind="wood")
    bt = kit.bedside_table(B, -8.0, 19.3, A, 0.0, lamp=False)
    kit.radio(B, -8.0, 19.3, bt["top"] or 0.55 + A, 0.0)
    B.thing("tul_radio", "machine", (-8.0, 19.3, A + 0.7), 0.0, what="radio")
    kit.wall_clock(B, FX1, 14.8, A, 270.0, zc=2.0, r=0.17, face="clock_0")
    kit.plant(B, FX0 + 0.35, 19.3, A, 0.0, kind="ficus", pot="CT_PlasterRed", h=1.2, seed=13)
    # lamps: a long-drop pendant in the double height, the stair hall and the kitchen on level 2, the sewing corner and the
    # bedroom on level 1 (and the reading lamp)
    FP = dict(light=True, lumens=300, colour="#FFD9A8", lamp_kind="public", radius=4.0)
    # (leap pass: the living room's, the kitchen's, the sewing corner's and the bedroom's lights are hung by _tul_leap
    # where the light is wanted; the stair hall keeps its globe, a little dimmer)
    kit.pendant(B, -7.9, 11.3, ZS - 0.3, drop=0.3, kind="opal", **dict(FP, lumens=240, colour="#FFD2A0"))
    _tul_homes(B, A, Zb, ct)
    _tul_leap(B, A, Zb)
    # ---------------------------------------------------------------- townsfolk: Priya's places
    B.spot("tul_sofa_spot", "bench", (FX1 - 0.9, 7.5, Zb), 270.0)
    B.spot("tul_window_spot", "view", (-9.0, 5.5, Zb), 180.0)
    B.spot("tul_table_spot", "table", (-9.0, 15.95, A), 180.0)
    B.spot("tul_sewing_spot", "table", (-9.9, 12.05, Zb), 0.0)
    B.spot("tul_nook_spot", "bench", (-8.3, 18.2, Zb), 180.0)
    B.spot("tul_desk_spot", "table", (-9.3, 8.55, A), 0.0)


def _tul_homes(B, A, Zb, ct):
    """Homes pass (2026-12-22): Priya's flat lived in. Cushions and her cardigan on the chair that faces the sunrise,
    the family over the sofa, a doily under the teapot, the throw and slippers by the bed, a basket of cloth by the
    sewing table; on level 2 a pan on the hob, the towel on the oven, the bread board, her calendar."""
    h2.cushion_pair(B, FX1 - 0.23, 7.5, Zb + 0.45, 270.0, gap=0.9, mats=("CT_PlasterYellow", "CT_PlasterGreen"))
    h2.cardigan(B, -8.15, 5.95, Zb + 0.8, 0.0, mat="CT_PlasterPink", w=0.42)
    h2.photo_wall(B, FX1, 7.5, Zb, 270.0, zc=1.55, n=6, w=0.95, seed=55)
    h2.doily(B, -9.15, 7.3, ct["top"], 0.0, r=0.15)
    h2.slippers(B, -8.15, 6.45, Zb, 160.0, mat="CT_PlasterRed")
    h2.throw(B, FX1 - 0.55, 14.85, Zb + 0.53, 0.0, w=1.04, d=0.42, mat="CT_PlasterBlue", stripe="CT_PlasterYellow")
    h2.slippers(B, FX1 - 1.25, 15.0, Zb, 270.0, mat="CT_PlasterPink")
    h2.laundry_basket(B, -10.25, 10.85, Zb, 0.0, seed=4)
    h2.kitchen_life(B, FX1 - 0.3, 16.6, A, 270.0, "cupboard,sink,stove,fridge", towel_mat="CT_PlasterYellow", seed=8)
    h2.wall_calendar(B, FX1, 18.35, A, 270.0, zc=1.6)


# ================================================================================================ leap pass (2026-12-22, round 3)
# Priya's duplex was a white tube. Now: the lower floor papered in a sunrise of little orange stars over a blue dado,
# cream above the picture rail up the double height, herringbone parquet, the ceiling cream; the long room broken into
# its three places by what stands in it: the living room under a big абажур hung down the double height, her sewing corner
# behind a folding screen (the dress on the form, bolts of cloth, the reel rack, the cutting work on the table under its
# own work lamp), the bedroom with the bedside lamp's pool; upstairs the kitchen tiled to 1.5 m with a terrazzo floor, a
# cloth and the cone low over the table, the gallery desk's lamp over the void, a tasselled hanging high on the wall.
def _tul_leap(B, A, Zb):
    m = B.detail
    F = h2.Fr()
    ZC1, ZC2 = FL2 - 0.3, ZS - 0.3                       # level 1's ceiling (under level 2), level 2's (and the double height)
    IH = INNER_HOLE
    # ---- level 1 walls: the front sliver either side of the big window, the long walls, the back wall with its window
    paper = dict(lower="CT_PlasterBlue", upper="tile_5", frieze="CT_ShipCream", dado=0.9, prail=2.45, rail="CT_Wood", tile=0.36)
    h2.wall_finish(m, F, (FX0, YC0), (FX1, YC0), Zb, ZC2, [(0.3, FX1 - FX0 - 0.3, 0.5, 5.5)], **paper)
    h2.wall_finish(m, F, (FX1, YC0), (FX1, VOID_Y), Zb, ZC2, **paper)
    h2.wall_finish(m, F, (FX1, VOID_Y), (FX1, YE), Zb, ZC1, **paper)
    h2.wall_finish(m, F, (FX1, YE), (FX0, YE), Zb, ZC1, [(FX1 - (-8.2), FX1 - (-9.8), 0.9, 2.3)], **paper)
    h2.wall_finish(m, F, (FX0, YE), (FX0, IH[3]), Zb, ZC1, **paper)
    # over the inner stair: plain cream from the treads up into the well (no rails to cross the steps)
    h2.wall_band(m, F, (FX0, IH[3]), (FX0, IH[2]), Zb, 0.0, FL2 - Zb, "CT_ShipCream")
    h2.wall_finish(m, F, (FX0, IH[2]), (FX0, VOID_Y), Zb, ZC1, **paper)
    h2.wall_finish(m, F, (FX0, VOID_Y), (FX0, YC0), Zb, ZC2, **paper)
    # ---- level 2: the hall and gallery papered pink over wood panelling, the kitchen tiled
    hallp = dict(lower="CT_Wood", upper="CT_PlasterPink", frieze=None, dado=1.0, prail=None, rail="CT_Wood")
    kitp = dict(lower="CT_TileWhite", upper="CT_PlasterYellow", frieze=None, dado=1.5, prail=None, rail="CT_PlasterBlue")
    YK = 14.2
    h2.wall_finish(m, F, (FX1, VOID_Y), (FX1, YK), A, ZC2, **hallp)
    h2.wall_finish(m, F, (FX1, YK), (FX1, YE), A, ZC2, **kitp)
    h2.wall_finish(m, F, (FX1, YE), (FX0, YE), A, ZC2, [(FX1 - (-8.2), FX1 - (-9.8), 0.9, 2.3)], **kitp)
    h2.wall_finish(m, F, (FX0, YE), (FX0, YK), A, ZC2, **dict(kitp, rail=None, skirt=None))
    h2.wall_finish(m, F, (FX0, YK), (FX0, VOID_Y), A, ZC2, **hallp)
    # ---- floors: parquet below, the hall's parquet and the kitchen's terrazzo above (round the two stair holes)
    h2.herringbone(m, F, (FX0, YC0, FX1, YE), Zb + 0.003, seed=12, along="v")
    HH = HALL_HOLE
    h2.herringbone(m, F, (FX0, VOID_Y, FX1, HH[2]), A + 0.003, seed=13, along="u", bb=0.0)
    h2.herringbone(m, F, (FX0, HH[2], HH[0], YK), A + 0.003, seed=14, along="v", bb=0.0)
    h2.herringbone(m, F, (HH[1], HH[2], FX1, YK), A + 0.003, seed=15, along="v", bb=0.0)
    h2.floor_tiles(m, F, (IH[1], YK, FX1, YE), A + 0.003, cell="tile_7", tile=1.0)
    h2.floor_tiles(m, F, (FX0, YK, IH[1], IH[2]), A + 0.003, cell="tile_7", tile=1.0)
    h2.floor_tiles(m, F, (FX0, IH[3], IH[1], YE), A + 0.003, cell="tile_7", tile=1.0)
    # ---- ceilings: level 1 under the slab (round the well), the double height and level 2 under the street floor
    h2.ceiling_finish(m, F, (IH[1], VOID_Y, FX1, YE), ZC1, cove=0.0)
    h2.ceiling_finish(m, F, (FX0, VOID_Y, IH[1], IH[2]), ZC1, cove=0.0)
    h2.ceiling_finish(m, F, (FX0, IH[3], IH[1], YE), ZC1, cove=0.0)
    h2.ceiling_finish(m, F, (FX0, YC0, FX1, HH[2]), ZC2, cove=0.0)
    h2.ceiling_finish(m, F, (FX0, HH[3], FX1, YE), ZC2, cove=0.0)
    h2.ceiling_finish(m, F, (FX0, HH[2], HH[0], HH[3]), ZC2, cove=0.0)
    h2.ceiling_finish(m, F, (HH[1], HH[2], FX1, HH[3]), ZC2, cove=0.0)
    # ---- the inner stair dressed: its open side panelled cream under a wooden string board, a handrail on balusters
    # down the open side and round the well upstairs (looks only: the stair's blocks and the floor's edge stay as they were)
    xs = IH[1] + 0.004
    n, rise = 16, (FL2 - FL1) / 16
    for k in range(1, n):
        ya, yb = IH[2] + STEP_D * (k - 1), IH[2] + STEP_D * k
        zt = FL2 - rise * k
        h2._ft(m, "CT_ShipCream", [(xs, ya, Zb), (xs, yb, Zb), (xs, yb, zt), (xs, ya, zt)], (1.0, 0.0, 0.0))
    ye = IH[2] + STEP_D * (n - 1)
    zt0, zt1 = FL2 - rise, Zb
    h2._ft(m, "CT_Wood", [(xs + 0.004, IH[2], zt0 - 0.2), (xs + 0.004, ye, zt1 - 0.2 + 0.2), (xs + 0.004, ye, zt1 + 0.08 + 0.2 * 0),
                          (xs + 0.004, IH[2], zt0 + 0.08)], (1.0, 0.0, 0.0))
    xr = IH[1] + 0.03
    h2._rod_w(m, "CT_Wood", (xr, IH[2] + 0.15, FL2 + 0.9), (xr, ye - 0.1, Zb + 0.9 + rise * 1.5), 0.05)
    for k in range(1, n - 1, 3):
        yy = IH[2] + STEP_D * (k - 0.5)
        zt = FL2 - rise * k
        h2._rod_w(m, "CT_Wood", (xr, yy, zt), (xr, yy, zt + 0.9 + rise * 0.5), 0.03)
    for (a, b_) in (((xr, IH[2] + 0.15, FL2), (xr, IH[3] - 0.03, FL2)), ((xr, IH[3] - 0.03, FL2), (FX0 + 0.03, IH[3] - 0.03, FL2))):
        h2._rod_w(m, "CT_Wood", (a[0], a[1], A + 0.95), (b_[0], b_[1], A + 0.95), 0.05)
        L = math.dist(a[:2], b_[:2])
        for j in range(int(L / 0.6) + 1):
            f = j / max(1, int(L / 0.6))
            q = (a[0] + (b_[0] - a[0]) * f, a[1] + (b_[1] - a[1]) * f)
            h2._rod_w(m, "CT_Wood", (q[0], q[1], A + 0.003), (q[0], q[1], A + 0.95), 0.03)
    # ---- the living room: the big абажур down the double height over the rug (the room's light), the standard lamp by
    # the TV (a low second pool), a tasselled hanging high on the west wall, the sun's tea glass on the sill
    h2.abazhur(B, -9.0, 6.9, ZC2, drop=3.25, r=0.5, mat="CT_PlasterYellow", fringe="CT_PlasterRed", light=True, lumens=330,
               colour="#FFBC78", radius=5.0)   # r9: was 520 #FFC27F r7.0 (the evening's walls and ceiling one glare)
    B.lamp((FX0 + 0.3, 6.3, Zb + 1.42), lumens=170, colour="#FFC890", kind="public", radius=3.2, fixture=False)   # r9: was 200 #FFCF9A r3.4
    h2.wall_hanging(B, FX0, 6.2, Zb, 90.0, cell="rug_1", w=1.3, h=1.7, zc=3.6)
    h2.picture_light(B, FX1, 5.6, Zb, 270.0, zc=3.85, w=0.5)
    # ---- the sewing corner: a folding screen toward the living room, the work lamp low over the machine, the form with
    # the blue dress, bolts of cloth, the reel rack and the pattern on the wall, a clothes rail of finished work
    kit.screen_divider(B, -9.85, 10.4, Zb, 0.0, mat="fabric_5")
    kit.pendant(B, -9.9, 11.3, ZC1, drop=0.85, kind="cone")
    h2.ceiling_rose(B, -9.9, 11.3, ZC1, r=0.14)
    B.lamp((-9.9, 11.3, ZC1 - 0.8), lumens=240, colour="#FFE0B5", kind="public", radius=3.6, fixture=False)   # r9: was 300 r4.2
    h2.sewing_things(B, -9.62, 11.3, Zb + 0.75, 0.0, cloth="CT_PlasterPink")
    h2.dress_form(B, -8.95, 12.55, Zb, 200.0, cloth="CT_PlasterGreen")
    h2.fabric_bolts(B, -10.3, 12.45, Zb, 0.0, seed=3)
    h2.spool_rack(B, FX0, 11.3, Zb, 90.0, zc=1.55, w=0.55, rows=4, seed=7)
    kit.poster(B, FX0, 12.1, Zb, 90.0, name="paper_typed", w=0.34, zc=1.6)
    kit.clothes_rail(B, FX1 - 0.3, 13.45, Zb, 270.0, w=1.3, seed=8)
    # ---- the bedroom: the bedside lamp is its light; a rug by the bed
    B.lamp((FX1 - 0.3, 16.85, Zb + 0.9), lumens=210, colour="#FFC890", kind="public", radius=4.2, fixture=False)
    kit.rug(B, -8.95, 15.4, Zb + 0.004, 90.0, w=1.6, d=0.8, name="rug_6", seed=6)
    # ---- level 2: the gallery desk's lamp over the void, the kitchen's cone over the table with an oilcloth, a cupboard
    B.lamp((-9.65, 7.9, A + 1.1), lumens=160, colour="#FFD09A", kind="public", radius=3.2, fixture=False)
    h2.tablecloth(B, -9.3, 16.8, A + 0.75, 0.0, w=0.6, d=0.7, drop=0.14, cell="fabric_4", mat="CT_PlasterPink")
    kit.pendant(B, -9.3, 16.8, ZC2, drop=0.95, kind="cone")
    h2.ceiling_rose(B, -9.3, 16.8, ZC2, r=0.15)
    B.lamp((-9.3, 16.8, ZC2 - 0.9), lumens=320, colour="#FFD9A8", kind="public", radius=4.5, fixture=False)   # r9: was 380 r5.0
    h2.wall_cupboard(B, FX1, 16.6, A, 270.0, w=1.6, z0=1.55, h=0.6)
    h2.soft_curtains(B, -9.0, YE, A + 0.6, 0.0, w=1.6, h=1.85, mat="CT_PlasterRed")
    h2.pot_plant(B, -8.7, YE + 0.15, A + 0.9, 0.0, pot="CT_PlasterRed", kind="geranium", seed=81)
    h2.pot_plant(B, -9.35, YE + 0.15, A + 0.9, 0.0, pot="CT_TileWhite", kind="cactus", seed=82)


def _circle(cx, cy, r, n=16):
    return [(cx + r * math.cos(2 * math.pi * k / n), cy + r * math.sin(2 * math.pi * k / n)) for k in range(n)]


def _roof2(B, zr):
    """Round 2 on the roof terrace: a paddling pool with deck chairs, the running track's start with a lap board, a badminton
    court with a net, the kindergarten's sandbox and playhouse, a bird feeder by the pergola, a panorama at the parapet."""
    d = B.detail
    # ---- paddling pool (no collision: the children wade in), a low white rim, blue water, a towel on the edge
    pc = (-38.5, 8.5)
    ring = _circle(pc[0], pc[1], 2.1) + [_circle(pc[0], pc[1], 2.1)[0]]
    inner = _circle(pc[0], pc[1], 1.8) + [_circle(pc[0], pc[1], 1.8)[0]]
    ribbon_wall(d, "CT_ConcreteWhite", ring, zr, zr + 0.34)
    ribbon_wall(d, "CT_ConcreteWhite", inner[::-1], zr + 0.0, zr + 0.34)
    band(d, "CT_ConcreteWhite", ring, inner, zr + 0.34)
    d.face("CT_PlasterBlue", [(x, y, zr + 0.26) for x, y in _circle(pc[0], pc[1], 1.8)][::-1][::-1])
    box(d, "CT_PlasterRed", pc[0] + 1.5, pc[0] + 2.2, pc[1] - 0.2, pc[1] + 0.3, zr + 0.34, zr + 0.37, faces="Zx")
    B.thing("roof_pool", "machine", (pc[0], pc[1], zr + 0.4), 0.0, what="paddling_pool")
    B.spot("roof_pool_edge", "view", (pc[0], pc[1] + 2.6, zr), 0.0)
    for k, dx in enumerate((-2.6, -0.4, 1.8)):
        kit.deck_chair(B, pc[0] + dx, 12.2, zr, 0.0, mat=("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterYellow")[k])
        B.thing("roof_deck_%d" % (k + 1), "seat", (pc[0] + dx, 12.4, zr + 0.4), 0.0, height=0.37)
        B.spot("roof_deck_%d" % (k + 1), "bench", (pc[0] + dx, 12.4, zr), 0.0)
    # ---- the running track: a start line, a lap board in the infield
    box(d, "CT_ConcreteWhite", -15.08, -14.92, 4.5, 7.3, zr + 0.06, zr + 0.065, faces="Z")
    box(d, "CT_ConcreteWhite", 14.92, 15.08, 4.5, 7.3, zr + 0.06, zr + 0.065, faces="Z")
    B.thing("roof_track", "sport", (-15.0, 5.9, zr + 0.9), 90.0, what="track")
    kit.notice_stand(B, -14.0, 8.4, zr, 0.0, w=1.2, front="chart_calendar", back="notice", seed=2)
    B.thing("roof_laps", "board", (-14.0, 8.4, zr + 1.5), 0.0, topic="local")
    B.spot("roof_track_stand", "stand", (-13.5, 5.9, zr), 90.0)
    # ---- a badminton court with a net across its middle
    cx, cy = 33.3, 8.2
    kit.court_lines(B, cx, cy, zr + 0.06, 90.0, kind="badminton", w=5.2, d=9.4)
    for yy in (cy - 2.7, cy + 2.7):
        fu.rod(d, "CT_Steel", (cx, yy, zr + 0.06), (cx, yy, zr + 1.55), 0.025)
    for k in range(5):
        zz = zr + 0.80 + k * 0.15
        fu.rod(d, "CT_ConcreteWhite", (cx, cy - 2.7, zz), (cx, cy + 2.7, zz), 0.008)
    fu.rod(d, "CT_ConcreteWhite", (cx, cy - 2.7, zr + 1.55), (cx, cy + 2.7, zr + 1.55), 0.02)
    B.thing("roof_badminton", "play", (cx, cy, zr + 1.0), 90.0, what="badminton")
    B.spot("roof_badminton_a", "stand", (cx - 2.2, cy, zr), 90.0)
    B.spot("roof_badminton_b", "stand", (cx + 2.2, cy, zr), 270.0)
    # ---- the kindergarten's sandbox (the wooden frame is the shell's), sand, a bucket, a castle, the playhouse
    sx0, sx1, sy0, sy1 = -53.0, -50.0, 6.0, 9.0
    box(d, "CT_PlasterYellow", sx0 + 0.1, sx1 - 0.1, sy0 + 0.1, sy1 - 0.1, zr + 0.26, zr + 0.28, faces="Z")
    for k, (w_, h_) in enumerate(((0.7, 0.12), (0.5, 0.2), (0.3, 0.28))):
        box(d, "CT_PlasterYellow", -51.9 - w_ / 2, -51.9 + w_ / 2, 7.2 - w_ / 2, 7.2 + w_ / 2, zr + 0.28 + [0, 0.12, 0.32][k], zr + 0.28 + [0.12, 0.32, 0.60][k], faces="xXyYZ")
    box(d, "CT_PlasterRed", -51.0, -50.8, 8.0, 8.2, zr + 0.28, zr + 0.41, faces="xXyYZ")
    fu.rod(d, "CT_Steel", (-51.4, 8.3, zr + 0.29), (-51.2, 8.6, zr + 0.55), 0.015)
    B.thing("roof_sandbox", "craft", (-51.5, 7.5, zr + 0.5), 0.0, what="sandbox")
    B.spot("roof_sandbox_spot", "stand", (-49.7, 7.5, zr), 90.0)
    kit.toy_house(B, -47.0, 9.0, zr, 0.0)
    B.thing("roof_playhouse", "machine", (-47.0, 9.0, zr + 0.7), 0.0, what="toy_house")
    kit.bench(B, -48.5, 5.0, zr, 180.0, w=1.6, kind="park")
    B.thing("roof_kg_bench", "seat", (-48.5, 5.0, zr + 0.47), 180.0, height=0.45)
    B.spot("roof_kg_bench", "bench", (-48.5, 5.6, zr), 180.0)
    # ---- a bird feeder by the pergola, the panorama at the parapet
    kit.bird_feeder(B, 55.5, 8.0, zr, 0.0, kind="post")
    B.thing("roof_feeder", "machine", (55.5, 8.0, zr + 1.4), 0.0, what="bird_feeder")
    B.thing("roof_panorama", "board", (26.0, 3.0, zr + 1.2), 0.0, topic="view")
    B.spot("roof_panorama_spot", "view", (26.0, 3.8, zr), 0.0)


def _lobby2(B):
    """Round 2 in both lobbies: the letter boxes and the light switch get their things, the hat stand its rain, lobby 1's bicycle
    and pram, lobby 2's watering can."""
    Z = 0.02
    for k, (a, b, lid, cmat) in enumerate(CORES):
        xa, xz = xb(a), xb(b)
        xm = (xa + xz) / 2
        pre = lid + "_"
        sa = 1 if k == 1 else -1
        sb = -sa
        xl, xr = xa + 0.3, xz - 0.3
        ax = lambda s, off: xl + off if s > 0 else xr - off
        # the letter boxes on the left wall (y 4.6..6.0)
        B.thing(pre + "mail", "board", (xl + 0.12, 5.3, 1.3), 90.0, topic="mail")
        # a light switch on the front wall between the window and the door
        sx = xa + 2.2
        box(B.detail, "CT_ConcreteWhite", sx - 0.04, sx + 0.04, 1.3, 1.315, 1.24, 1.36, faces="YXxzZ")
        box(B.detail, "CT_Steel", sx - 0.015, sx + 0.015, 1.315, 1.325, 1.28, 1.32, faces="YXxzZ")
        B.thing(pre + "switch", "machine", (sx, 1.33, 1.3), 180.0, what="switch", switch="hall")
        # the hat stand by the door
        B.thing(pre + "hats", "machine", (xm + 1.7, 1.9, 1.2), 180.0, what="hat_stand")
        if k == 0:
            B.thing(pre + "bike", "machine", (ax(sb, 0.55), 8.1, 0.65), 90.0, what="bike_rack")
            B.thing(pre + "pram", "machine", (ax(sa, 0.55), 1.9, 0.7), 0.0, what="pram")
        else:
            kit.planter(B, xm - 1.6, 1.75, Z, 0.0, w=1.2, d=0.45, h=0.5, seed=77)
            B.thing(pre + "plants", "machine", (xm - 1.6, 1.75, 0.75), 180.0, what="watering_can")



def _services(B):
    """Round 3: the house services behind the toy shop and the barber (x 7.2 .. 21.6, y 14.2 .. 19.7, the street's storey),
    through a door at the back of the barber's: a self-service laundry (six machines under the back windows, a folding
    table, a drying rail, a bench, the laundry's notices, a clock) and the post window (a counter with a grille, parcels on
    the shelf behind, the house's P.O. boxes on the core's wall, a desk for the forms)."""
    Z = ZS
    d = B.detail
    x0, x1, y0 = SV_X0, SX1, YU + 0.2
    # shell: the west wall (the dead space behind the news stand and the grocery stays shut), the ceiling; a door frame
    _wallx(B, "CT_Interior", x0, x0 + 0.2, y0, YE, ZS, Z_SH, faces="Xy")
    _wallx(B, "CT_Interior", x0 + 0.2, x1, y0, YE, Z_SH, Z_SH + 0.2, faces="z")
    d0, d1 = SV_DOOR
    for xx in (d0, d1 - 0.06):
        box(d, "CT_WoodLight", xx, xx + 0.06, YU - 0.03, y0 + 0.03, Z, Z + 2.2, faces="xXyY")
    box(d, "CT_WoodLight", d0, d1, YU - 0.03, y0 + 0.03, Z + 2.2, Z + 2.26, faces="yYz")
    kit.rug(B, (d0 + d1) / 2, y0 + 0.5, Z + 0.01, 0.0, w=1.0, d=0.6, name="rug_2", seed=31)
    # ---- the laundry: machines along the back wall under the windows (the sills are at 0.9 m)
    for k, mx in enumerate((8.1, 8.75, 9.4, 11.9, 12.55, 13.2)):
        kit.washing_machine(B, mx, YE - 0.31, Z, 0.0, kind="top" if k in (2, 5) else "front")
    B.thing("laundry_wash", "machine", (8.75, YE - 0.65, Z + 0.9), 0.0, what="washer")
    B.thing("laundry_wash_2", "machine", (12.55, YE - 0.65, Z + 0.9), 0.0, what="washer")
    kit.crate(B, 10.6, YE - 0.3, Z, 0.0, w=0.5, d=0.38, h=0.3, fill="CT_FrameWhite", seed=44)
    kit.crate(B, 10.6, YE - 0.3, Z + 0.3, 8.0, w=0.5, d=0.38, h=0.28, fill="CT_PlasterBlue", seed=45)
    # the folding table with a stack of sheets and a basket
    tb = kit.table(B, 9.4, 15.6, Z, 0.0, w=1.4, d=0.7)
    for k in range(4):
        box(d, "CT_TileWhite", 9.0 - 0.22, 9.0 + 0.22, 15.45 - 0.16, 15.45 + 0.16, tb["top"] + 0.035 * k, tb["top"] + 0.035 * k + 0.03, faces="xXyYZ")
    kit.crate(B, 9.85, 15.65, tb["top"], 12.0, w=0.45, d=0.34, h=0.22, fill="CT_FrameWhite", seed=46)
    B.thing("laundry_fold", "craft", (9.4, 15.6, tb["top"]), 0.0, what="fold")
    B.spot("laundry_fold_spot", "stand", (9.4, 14.85, Z), 180.0)
    # the drying rail of shirts and sheets
    kit.clothes_rail(B, 12.4, 16.4, Z, 0.0, w=1.6, seed=7)
    B.thing("laundry_rail", "board", (12.4, 16.15, Z + 1.3), 0.0, what="drying_rail")
    # the bench on the west wall, the laundry's notices over it, a clock on the shops' back wall
    kit.bench(B, x0 + 0.5, 17.0, Z, 90.0, w=1.6, kind="park")
    B.thing("laundry_bench", "seat", (x0 + 0.5, 17.0, Z + 0.47), 90.0, height=0.45)
    B.spot("laundry_bench_spot", "bench", (x0 + 1.1, 17.0, Z), 90.0)
    kit.notice_board(B, x0 + 0.2, 15.2, Z, 90.0, w=0.9, zc=1.6, seed=71)
    B.thing("laundry_board", "board", (x0 + 0.25, 15.2, Z + 1.6), 90.0, topic="local")
    kit.wall_clock(B, 11.2, y0, Z, 180.0, zc=2.3, r=0.2, face="clock_1")
    kit.plant(B, 14.3, y0 + 0.35, Z, 0.0, kind="fern", pot="CT_PlasterGreen", h=0.9, seed=72)
    kit.poster(B, 13.4, y0, Z, 180.0, name="poster_health", w=0.5, zc=1.7)
    kit.pendant(B, 11.0, 16.8, Z_SH, drop=0.5, kind="opal", light=True, lumens=600, colour="#F2F6FF", lamp_kind="public", radius=7.0)
    # ---- the post window: a counter with a grille, the clerk's side toward the back wall
    pc = kit.teller_grille(B, 18.6, 17.55, Z, 0.0, w=1.6, d=0.7)
    B.thing("post_window", "counter", (18.6, 17.55, Z + 1.1), 0.0, role="seller", service="shop", shop="un_post")
    _stand(B, "post_staff", "work", 18.6, 18.45, Z, 0.0)
    _stand(B, "post_customer", "counter", 18.6, 16.7, Z, 180.0)
    kit.kitchen_scales(B, 19.15, 17.5, Z + 1.05, 0.0)
    kit.cardboard_box(B, 19.25, 17.65, Z + 1.05 + 0.11, 0.0, w=0.3, d=0.22, h=0.16, seed=3)
    # parcels on a shelf between the back windows (x 17.0 .. 19.0), boxes on the floor beside it
    kit.wall_shelf(B, 18.0, YE, Z, 0.0, w=1.4, zt=1.6, props=False)
    kit.wall_shelf(B, 18.05, YE, Z, 0.0, w=1.0, zt=1.12, props=False)     # homes pass: the lower parcels stood on air
    for k, (bx_, bz_) in enumerate(((17.6, 1.62), (18.05, 1.62), (18.45, 1.62), (17.8, 1.12), (18.3, 1.12))):
        kit.cardboard_box(B, bx_, YE - 0.17, Z + bz_, 0.0, w=0.34, d=0.24, h=0.2 + 0.04 * (k % 2), seed=10 + k)
    B.thing("post_parcels", "board", (18.0, YE - 0.3, Z + 1.4), 0.0, what="parcels")
    for k, (bx_, by_) in enumerate(((20.9, 18.9), (21.1, 18.4))):
        kit.cardboard_box(B, bx_, by_, Z, 20.0 * k, w=0.38, d=0.3, h=0.26, seed=20 + k)
    # the house's post office boxes on the core's wall, a desk for the forms
    kit.mailboxes(B, x1, 15.9, Z, 270.0, cols=6, rows=5, zc=1.45, seed=9)
    B.thing("post_boxes", "board", (x1 - 0.15, 15.9, Z + 1.4), 270.0, topic="mail")
    kit.high_table(B, 16.1, 15.4, Z, 0.0)
    kit.newspaper(B, 16.1, 15.4, Z + 1.08, 30.0, seed=12)
    fu.rod(d, "CT_Steel", (16.25, 15.35, Z + 1.09), (16.42, 15.5, Z + 1.1), 0.008)
    B.thing("post_forms", "board", (16.1, 15.4, Z + 1.1), 0.0, what="forms")
    kit.pendant(B, 18.6, 16.6, Z_SH, drop=0.6, kind="cone", light=True, lumens=560, colour="#FFD9A0", lamp_kind="public", radius=5.0)
    return pc


# ================================================================================================ round 7 (2026-12-23): a street
# The inner street read as a bare corridor. Now each shop front is dressed in its trade: the bakery in white tiles with
# a red band and terracotta inside, the haberdashery papered in flowers, the games room in boards, the news stand in
# blue-dotted enamel, the grocer in green tiles, the toy shop in red-and-white stripes on a floor of suns, the barber in
# black-and-white with his pole; every trade's floor runs out a metre over the doorstep into the street (floor zones),
# the street between them terrazzo with a dark joint every bay; blade signs stand out of the piers to be read along the
# street; the lamps hang low over the doors (pools) with each shop's own light behind, two decor lamps at every door;
# the floor is worn pale where people stand at the counters and the post window, a rubber mat and a scuffed kick strip
# at the window, a worn path from the barber's back door to it.
TRADES = {
    #       pier cladding, its height, band     shop floor (mats or atlas cell, tile)         worn          blade sign, plate
    "bake": ("CT_TileWhite", 1.45, "CT_PlasterRed", (("CT_PlasterRed", "CT_PlasterRed", "CT_PlasterRed"), 0.3), None, "sign_bread", "CT_PlasterRed", "CT_PlasterRed"),
    "fab": ("fabric_3", 2.5, "CT_FrameWhite", ("boards", ("CT_WoodLight", "CT_WoodLight", "CT_Wood")), "CT_Wood", "sign_fabric", "CT_PlasterPink", "CT_PlasterPink"),
    "game": ("boards", 1.3, "CT_PlasterYellow", ("boards", ("CT_Wood", "CT_Wood", "CT_WoodLight")), "CT_WoodLight", "sign_quiet", "CT_PlasterGreen", "CT_PlasterGreen"),
    "news": ("tile_0", 1.25, "CT_PlasterBlue", (("CT_PlasterBlue", "CT_TileWhite"), 0.4), None, "sign_books", "CT_PlasterBlue", "CT_PlasterBlue"),
    "groc": ("tile_4", 1.5, "CT_TileWhite", (("CT_TileWhite", "CT_PlasterGreen"), 0.3), None, "sign_milk", "CT_PlasterBlue", "CT_PlasterGreen"),
    "toys": ("tile_3", 1.0, "CT_PlasterYellow", ("tile_5", 0.6), None, "sign_toys", "CT_PlasterYellow", "CT_PlasterYellow"),
    "barb": ("tile_2", 1.1, "CT_PlasterRed", ("tile_2", 1.2), None, "sign_barber", "CT_PlasterBlue", "CT_PlasterRed"),
}
COUNTERS = {"bake": (-17.8, 10.5, 2.4), "fab": (-12.6, 9.55, 1.8), "news": (1.8, 9.55, 1.9), "groc": (5.4, 9.55, 1.9),
            "toys": (12.0, 10.4, 2.0), "barb": (19.9, 9.6, 1.4)}


def _floor(m, mat_spec, x0, x1, y0, y1, z, seed=0):
    F = r7.Fr()
    kind = mat_spec[0]
    if kind == "boards":
        r7.boards(m, F, (x0, y0, x1, y1), z, w=0.14, mats=mat_spec[1], along="v", seed=seed)
    elif isinstance(kind, tuple):
        mats, size = kind, mat_spec[1]
        # a checker (two materials) or a seeded mix (three)
        if len(mats) == 2:
            u = x0
            i = 0
            while u < x1 - 1e-4:
                ub = min(x1, u + size)
                v, j = y0, 0
                while v < y1 - 1e-4:
                    vb = min(y1, v + size)
                    r7._ft(m, mats[(i + j) % 2], [(u, v, z), (ub, v, z), (ub, vb, z), (u, vb, z)], (0.0, 0.0, 1.0))
                    v, j = vb, j + 1
                u, i = ub, i + 1
        else:
            r7.quarry_tiles(m, F, (x0, y0, x1, y1), z, size=size, mats=mats, seed=seed)
    else:
        r7.clip_tiles(m, F, (x0, y0, x1, y1), z, cell=kind, tile=mat_spec[1])


def _clad(m, key, spec, x0, x1, z0):
    """The trade's finish on the front piers x0..x1 (the corridor face y = YW, facing -y) up to its height, a band over it."""
    fin, h, band = spec[0], spec[1], spec[2]
    a, b = (x1, YW), (x0, YW)                  # the room (the corridor) on the left of a -> b
    F = r7.Fr()
    if fin == "boards":
        r7.wall_band(m, F, a, b, z0, 0.0, h, "CT_Wood", off=0.003)
        r7.board_lines(m, F, a, b, z0, 0.0, h, pitch=0.12, w=0.012, mat="CT_WoodLight", off=0.0045)
    else:
        r7.wall_band(m, F, a, b, z0, 0.0, h, fin, off=0.003, tile=0.45 if fin.startswith("tile") else 0.5)
    r7.wall_strip(m, F, a, b, z0, h, 0.09, 0.025, band)
    r7.wall_strip(m, F, a, b, z0, 0.0, 0.12, 0.02, "CT_ConcreteDark", bottom=False)


def _barber_pole(m, x, y, z0, h=0.8, r=0.065):
    mats = ("CT_PlasterRed", "CT_TileWhite", "CT_PlasterBlue", "CT_TileWhite")
    n = 10
    for k in range(n):
        za, zb = z0 + h * k / n, z0 + h * (k + 1) / n
        ring = [(x + r * math.cos(2 * math.pi * i / 8), y + r * math.sin(2 * math.pi * i / 8)) for i in range(8)]
        for i in range(8):
            (ax, ay), (bx, by) = ring[i], ring[(i + 1) % 8]
            mat = mats[(k + i // 2) % 4]                     # the colours step round as they climb: a spiral
            r7._ft(m, mat, [(ax, ay, za), (bx, by, za), (bx, by, zb), (ax, ay, zb)], ((ax + bx) / 2 - x, (ay + by) / 2 - y, 0.0))
    for zc, dz in ((z0 - 0.06, 0.06), (z0 + h, 0.06)):
        box(m, "CT_Brass", x - r - 0.01, x + r + 0.01, y - r - 0.01, y + r + 0.01, zc, zc + dz)
    box(m, "CT_Brass", x - 0.015, x + 0.015, y, YW, z0 + h * 0.5 - 0.015, z0 + h * 0.5 + 0.015, faces="yzZxX")


def _r7_street(B):
    m = B.detail
    Z = ZS
    zf_ = Z + 0.003                        # finishes over the street slab (rugs lie at +0.01 .. +0.016)
    # ---- the street: terrazzo between the doorsteps, a dark joint at every bay
    r7.clip_tiles(m, r7.Fr(), (SX0 + 0.3, YC0 + 0.02, SX1 - 0.3, 6.95), zf_, cell="tile_7", tile=1.15)
    for k in range(11, 22):
        box(m, "CT_ConcreteDark", xb(k) - 0.03, xb(k) + 0.03, YC0 + 0.02, 6.95, zf_, zf_ + 0.002, faces="Z")
    box(m, "CT_ConcreteDark", SX0 + 0.3, SX1 - 0.3, 6.95, 7.0, zf_, zf_ + 0.002, faces="Z")
    # the street's ceiling: a board-marked beam over every bay line, so the two-storey corridor has a rhythm overhead
    for k in range(11, 22):
        box(m, "CT_ConcreteWhite", xb(k) - 0.14, xb(k) + 0.14, YC0, YW, Z_CE - 0.38, Z_CE - 0.004, faces="xXz")
    for key, u in UN.items():
        if key == "tul":
            continue
        spec = TRADES[key]
        x0, x1 = u["x0"], u["x1"]
        o0, o1 = u["op"]
        ye = u["yend"]
        # the shop's floor, running out over the doorstep into the street
        _floor(m, spec[3], x0 + 0.1, x1 - 0.1, YW + 0.2, ye, zf_, seed=len(key))
        _floor(m, spec[3], o0 - 0.35, o1 + 0.35, 7.0, YW - 0.04, zf_, seed=len(key) + 1)
        # worn where they stand at the counter, and over the doorstep
        if key in COUNTERS:
            cx, cy, w = COUNTERS[key]
            if spec[4]:
                r7.blot(m, spec[4], cx, cy - 0.7, zf_ + 0.002, w * 0.26, 0.2, n=10, seed=len(key) * 3)
            # toes have scuffed the counter's foot black where the customers stand
            fy = cy - (0.375 if key == "barb" else 0.35) - 0.004
            box(m, "CT_Rubber", cx - w * 0.42, cx + w * 0.42, fy - 0.002, fy, Z, Z + 0.13, faces="y")
        # inside: the same finish round the shop to its height (the games room's back wall has the windows: left bare)
        F = r7.Fr()
        inner = [((x0 + 0.1, ye), (x0 + 0.1, YW + 0.2), ()), ((x1 - 0.1, YW + 0.2), (x1 - 0.1, ye), ())]
        if ye < YE:
            holes = [(x1 - 0.1 - SV_DOOR[1], x1 - 0.1 - SV_DOOR[0], 0.0, 2.2)] if key == "barb" else []
            inner.append(((x1 - 0.1, ye), (x0 + 0.1, ye), holes))
        for wa, wb, holes in inner:
            fin, h, band = spec[0], spec[1], spec[2]
            if fin == "boards":
                r7.wall_band(m, F, wa, wb, Z, 0.0, h, "CT_Wood", holes, off=0.003)
                r7.board_lines(m, F, wa, wb, Z, 0.0, h, pitch=0.12, w=0.012, mat="CT_WoodLight", holes=holes, off=0.0045)
            else:
                r7.wall_band(m, F, wa, wb, Z, 0.0, min(h, 1.5), fin, holes, off=0.003, tile=0.45 if fin.startswith("tile") else 0.5)
            r7.wall_strip(m, F, wa, wb, Z, min(h, 1.5), 0.06, 0.02, band, holes)
            r7.wall_strip(m, F, wa, wb, Z, 0.0, 0.1, 0.02, "CT_ConcreteDark", holes, bottom=False)
        # the piers in the trade's finish, pilasters at the party lines
        _clad(m, key, spec, x0 + 0.08, o0, Z)
        _clad(m, key, spec, o1, x1 - 0.08, Z)
        for xx in (x0, x1):
            box(m, "CT_ConcreteWhite", xx - 0.08, xx + 0.08, YW - 0.035, YW, Z, Z_CE, faces="yxX")
        # a blade sign out of the pier beside the door, two decor lamps at the door in the trade's shade
        sx = o1 + 0.32 if x1 - o1 > 0.6 else o0 - 0.32
        r7.blade_sign(B, sx, YW - 0.035, Z, 0.0, spec[5], w=0.95, zc=3.35, back=spec[6])
        for xx in (o0 - 0.22, o1 + 0.22):
            if x0 + 0.15 < xx < x1 - 0.15 and min(abs(xx - bx_) for bx_ in (-15.5, -0.3)) > 0.65:
                r7.sconce(B, xx, YW - 0.035, Z, 0.0, zc=2.25, shade=spec[7])
    _barber_pole(m, UN["barb"]["op"][0] - 0.3, YW - 0.16, Z + 1.55)
    # ---- the house services: the laundry in white and blue tiles, the post room in boards walked pale to the window
    _floor(m, (("CT_TileWhite", "CT_PlasterBlue"), 0.3), SV_X0 + 0.2, 15.0, YU + 0.2, YE, zf_)
    r7.boards(m, r7.Fr(), (15.0, YU + 0.2, SX1, YE), zf_, w=0.14, mats=("CT_Wood", "CT_Wood", "CT_WoodLight"), along="u", seed=9)
    r7.worn_path(m, "CT_WoodLight", [((SV_DOOR[0] + SV_DOOR[1]) / 2, YU + 0.45), (19.2, 15.6), (18.6, 16.55)], zf_ + 0.002, w=0.7, seed=3)
    r7.blot(m, "CT_WoodLight", 16.1, 14.85, zf_ + 0.002, 0.45, 0.3, n=9, seed=11)            # at the forms desk
    # the walls: the laundry white-tiled to 1.5 m with a blue line, the post room post-office green to 1.2 m
    F = r7.Fr()
    yb_ = YU + 0.2
    for (xa, xz, fin, h, band) in ((SV_X0 + 0.2, 15.0, "CT_TileWhite", 1.5, "CT_PlasterBlue"), (15.0, SX1, "CT_PlasterGreen", 1.2, "CT_Wood")):
        holes = [(SV_DOOR[0] - xa, SV_DOOR[1] - xa, 0.0, 2.2)] if xa <= SV_DOOR[0] < xz else []
        r7.wall_band(m, F, (xa, yb_), (xz, yb_), Z, 0.0, h, fin, holes, off=0.003)         # the shops' back walls (face +y)
        r7.wall_strip(m, F, (xa, yb_), (xz, yb_), Z, h, 0.05, 0.02, band, holes)
        hb = min(h, 0.86)                                                                    # under the back windows' sills
        r7.wall_band(m, F, (xz, YE), (xa, YE), Z, 0.0, hb, fin, off=0.003)
        r7.wall_strip(m, F, (xz, YE), (xa, YE), Z, hb, 0.04, 0.02, band)
    wx = SV_X0 + 0.2
    r7.wall_band(m, F, (wx, YE), (wx, yb_), Z, 0.0, 1.5, "CT_TileWhite", off=0.003)
    r7.wall_strip(m, F, (wx, YE), (wx, yb_), Z, 1.5, 0.05, 0.02, "CT_PlasterBlue")
    box(m, "CT_Rubber", 18.6 - 0.5, 18.6 + 0.5, 16.55, 17.15, zf_, zf_ + 0.008, faces="ZxXyY")  # the mat at the window
    box(m, "CT_ConcreteDark", 18.6 - 0.8, 18.6 + 0.8, 17.193, 17.197, Z, Z + 0.14, faces="y")   # toes on the counter's front
    # ---- life in the street: a bicycle at the glass, bread crates by the bakery, the papers by the news stand
    _bike(B, -8.0, YC0 + 0.28, (1.0, 0.0), mat="CT_PlasterBlue", z=Z)
    for k in range(3):
        kit.crate(B, -20.95, 7.45, Z + 0.3 * k, 6.0 * k, w=0.55, d=0.38, h=0.3, fill="CT_PlasterYellow", seed=80 + k)
    for k in range(2):
        kit.cardboard_box(B, 0.25 + 0.05 * k, 7.55, Z + 0.22 * k, 12.0 * k, w=0.42, d=0.3, h=0.22, seed=90 + k)
    kit.plant(B, -5.0, YC0 + 0.3, Z, 0.0, kind="ficus", pot="CT_PlasterRed", h=1.6, seed=91)
    kit.plant(B, 16.5, YC0 + 0.3, Z, 0.0, kind="fern", pot="CT_PlasterYellow", h=1.1, seed=92)


def _parasol(B, x, y, z, r=1.1, h=2.2, mats=("CT_PlasterRed", "CT_TileWhite")):
    """A beach parasol: a pole and an eight-panel cone in alternating colours (both faces)."""
    d = B.detail
    fu.rod(d, "CT_FrameWhite", (x, y, z), (x, y, z + h + 0.25), 0.04)
    n = 8
    top = (x, y, z + h + 0.25)
    for k in range(n):
        a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        p0 = (x + r * math.cos(a0), y + r * math.sin(a0), z + h - 0.1)
        p1 = (x + r * math.cos(a1), y + r * math.sin(a1), z + h - 0.1)
        m_ = mats[k % 2]
        d.face(m_, [p0, p1, top])
        d.face(m_, [(p1[0], p1[1], p1[2] - 0.004), (p0[0], p0[1], p0[2] - 0.004), (top[0], top[1], top[2] - 0.004)])


def _lounger(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterBlue", mat2="CT_FrameWhite"):
    """A long sun lounger of timber and canvas (as the ribbon corner block's): feet toward -y, the back rises toward +y."""
    p = kit._P(B, x, y, z, yaw, "lounger")
    for s_ in (-0.3, 0.3):
        p.rod(kit.WOOD, (s_, -0.95, 0.15), (s_, 0.15, 0.3), 0.04, 4)
        p.rod(kit.WOOD, (s_, 0.15, 0.3), (s_, 0.95, 0.72), 0.04, 4)
        p.rod(kit.WOOD, (s_, -0.8, 0.0), (s_, -0.8, 0.2), 0.04, 4)
        p.rod(kit.WOOD, (s_, 0.3, 0.0), (s_, 0.3, 0.33), 0.04, 4)
    for k in range(4):
        y0 = -0.95 + k * 0.275
        z0 = 0.16 + (y0 + 0.95) * (0.14 / 1.1)
        z1 = 0.16 + (y0 + 0.275 + 0.95) * (0.14 / 1.1)
        m_ = mat if k % 2 == 0 else mat2
        bot = [(-0.28, y0, z0 + 0.012), (0.28, y0, z0 + 0.012), (0.28, y0 + 0.275, z1 + 0.012), (-0.28, y0 + 0.275, z1 + 0.012)]
        p.hexa(m_, bot, [(a, b, c + 0.012) for (a, b, c) in bot])
    for k in range(3):
        y0 = 0.15 + k * 0.267
        z0 = 0.31 + (y0 - 0.15) * (0.41 / 0.8)
        z1 = 0.31 + (y0 + 0.267 - 0.15) * (0.41 / 0.8)
        m_ = mat if k % 2 == 0 else mat2
        bot = [(-0.28, y0, z0 + 0.012), (0.28, y0, z0 + 0.012), (0.28, y0 + 0.267, z1 + 0.012), (-0.28, y0 + 0.267, z1 + 0.012)]
        p.hexa(m_, bot, [(a, b, c + 0.012) for (a, b, c) in bot])
    p.box("CT_FrameWhite", -0.2, 0.2, 0.62, 0.9, 0.62, 0.69)
    return p.done()


def _roof3(B, zr):
    """Round 3 on the roof: a timber sun deck with three loungers and a parasol by the paddling pool, a clock on the west
    machine room for the runners, a second sculpted vent (an hourglass air intake) by the big stack, and things for both."""
    d = B.detail
    # ---- the sun deck: a low timber platform (collision) facing the sea side
    dx0, dx1, dy0, dy1 = -35.6, -29.4, 4.0, 8.6
    box(B.m, "CT_Wood", dx0, dx1, dy0, dy1, zr, zr + 0.1, faces="xXyYZ")
    for k in range(1, 12):
        yy = dy0 + k * (dy1 - dy0) / 12
        box(d, "CT_WoodLight", dx0 + 0.02, dx1 - 0.02, yy - 0.008, yy + 0.008, zr + 0.1, zr + 0.104, faces="Z")
    zd = zr + 0.1
    for k, lx in enumerate((-34.4, -32.5, -30.6)):
        _lounger(B, lx, 6.5, zd, 0.0, mat=("CT_PlasterBlue", "CT_PlasterYellow", "CT_PlasterRed")[k])
        B.thing("roof_lounger_%d" % (k + 1), "bed", (lx, 6.5, zd + 0.35), 0.0, height=0.35)
        B.spot("roof_lounger_%d" % (k + 1), "bench", (lx, 6.3, zd), 0.0)
    _parasol(B, -33.45, 7.9, zd)
    _parasol(B, -31.55, 7.9, zd, mats=("CT_PlasterBlue", "CT_TileWhite"))
    # ---- a clock for the runners on the west machine room's face toward the track's bend
    kit.wall_clock(B, -21.8, 12.0, zr, 90.0, zc=2.6, r=0.32, face="clock_2")
    # ---- the sculpted vents: the big stack gets its thing; an hourglass intake beside it
    hx, hy = 43.4, 16.8
    loft(B.m, "CT_Concrete", octo(hx, hy, 1.0, 1.0, 0.38), zr, octo(hx, hy, 0.45, 0.45, 0.17), zr + 1.3, caps=False)
    loft(B.m, "CT_Concrete", octo(hx, hy, 0.45, 0.45, 0.17), zr + 1.3, octo(hx, hy, 1.05, 1.05, 0.4), zr + 2.7, caps=False)
    B.m.face("CT_ConcreteDark", [(x, y, zr + 2.7) for x, y in octo(hx, hy, 1.05, 1.05, 0.4)])
    for k in range(5):
        zz = zr + 2.0 + k * 0.12
        rr = 0.45 + (zz - zr - 1.3) / 1.4 * 0.6 + 0.01        # the cone's front face at this height: a slat just outside it
        box(d, "CT_Steel", hx - 0.3, hx + 0.3, hy - rr - 0.03, hy - rr, zz, zz + 0.05, faces="yZ")
    B.thing("roof_intake", "machine", (hx, hy - 1.15, zr + 1.3), 0.0, what="air_intake")
    B.thing("roof_stack", "machine", (40.0, 8.9, zr + 1.5), 0.0, what="vent_stack")
    B.spot("roof_stack_spot", "view", (40.0, 7.9, zr), 180.0)


from _wallhang import hung  # noqa: E402  (QA r9: nothing hangs over the glass)
build = hung(build)


# ------------------------------------------------------------------------------------------------ round 9: light by time of day
# Only the lamps' lumens / colour / radius change (no lamp added, moved or removed; kinds unchanged): see _r9lightkit.
import _r9lightkit as _r9lk  # noqa: E402

R9_LIGHT = [
    # the street in the sky's shops: the bakery and the news-stand are 3 m rooms lit like halls (two 560-620 lm lights
    # each + the street's lamp at their door); lower, the street's lamps down a little too
    (-18.4, 9.6, 26.45, 380, None, None, "bakery"),
    (1.8, 10.2, 26.5, 340, None, None, "news"),
    (5.4, 10.2, 26.5, 320, "#FFF2DC", None, "news"),
] + [(x, 7.05, 27.05, 460, None, None, "street") for x in (-18.5, -12.6, -3.6, 3.6, 11.4)]


_build_r8 = build


def build(B):
    _build_r8(B)
    _r9lk.retune(B, R9_LIGHT)
