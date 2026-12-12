"""The Santos home's own pieces (origami_row, plot P-T1H5, house 3): the front garden's swing, sandpit, the pile of
children's bikes and the chalk hopscotch; the loft's model railway and dolls' house; the height marks on the street
door's frame, the notes on the fridge, the brass name plates by the row's doors, the dinner pot.

Every piece is `fn(B, x, y, z=0.0, yaw=0.0, ...)` like interior_kit (front toward -y at yaw 0, local metres) and
returns the kit's dict (`done()`): pos, top, foot, seats... Nothing here calls B.lamp or B.thing: the building module
declares the things. Material requests: none (kit slots only).
"""
import math

import interior_kit as kit

_P = kit._P
STEEL, WOOD = "CT_Steel", "CT_Wood"
CRAYON = ["CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterGreen", "CT_PlasterYellow", "CT_PlasterPink"]


# ---------------------------------------------------------------------------------------------------------- garden
def swing(B, x, y, z=0.0, yaw=0.0, w=1.4, d=0.64, h=1.75, seat_z=0.38, mat="CT_SteelRed", solid=False):
    """A child's A-frame swing w x d x h: two splayed leg pairs, a round top bar, two chains and a wooden seat in the
    middle (it swings along y). seats: the seat, facing -y."""
    p = _P(B, x, y, z, yaw, "swing")
    for sx in (-w / 2, w / 2):
        for sy in (-d / 2, d / 2):
            p.rod(mat, (sx, sy, 0.0), (sx, 0.0, h), 0.05, 5)
        p.rod(mat, (sx, -d / 4, h * 0.45), (sx, d / 4, h * 0.45), 0.03, 4)
    p.rod(mat, (-w / 2 - 0.06, 0.0, h), (w / 2 + 0.06, 0.0, h), 0.06, 6, caps=True)
    for rx in (-0.19, 0.19):
        p.rod(STEEL, (rx, 0.0, h - 0.03), (rx, 0.0, seat_z + 0.035), 0.014, 3)
    p.bev(WOOD, -0.24, 0.24, -0.09, 0.09, seat_z, seat_z + 0.035, 0.008)
    return p.done(top=seat_z + 0.035, seats=[(0.0, 0.0, seat_z + 0.035, 0.0)], footprint=(-w / 2, w / 2, -d / 2, d / 2))


def sandpit(B, x, y, z=0.0, yaw=0.0, w=0.9, d=0.8, solid=False):
    """A sandpit w x d: a low board frame with corner seats, sand, a castle with two towers, a red bucket and a spade."""
    p = _P(B, x, y, z, yaw, "sandpit")
    t, hb = 0.04, 0.2
    p.box(WOOD, -w / 2, w / 2, -d / 2, -d / 2 + t, 0.0, hb, f="xXyYZ")
    p.box(WOOD, -w / 2, w / 2, d / 2 - t, d / 2, 0.0, hb, f="xXyYZ")
    p.box(WOOD, -w / 2, -w / 2 + t, -d / 2 + t, d / 2 - t, 0.0, hb, f="xXZ")
    p.box(WOOD, w / 2 - t, w / 2, -d / 2 + t, d / 2 - t, 0.0, hb, f="xXZ")
    for sx in (-1, 1):
        for sy in (-1, 1):
            c = [(sx * (w / 2 - 0.005), sy * (d / 2 - 0.005)), (sx * (w / 2 - 0.16), sy * (d / 2 - 0.005)),
                 (sx * (w / 2 - 0.005), sy * (d / 2 - 0.16))]
            c = c if sx * sy > 0 else c[::-1]
            p.face("CT_WoodLight", [(u, v, hb + 0.02) for u, v in c])
            p.face("CT_WoodLight", [(u, v, hb + 0.002) for u, v in c[::-1]])
    p.box("CT_PlasterYellow", -w / 2 + t, w / 2 - t, -d / 2 + t, d / 2 - t, 0.0, 0.14, f="Z")
    # the castle: a block and two towers, a heap beside it
    p.box("CT_PlasterYellow", -0.2, 0.0, 0.0, 0.14, 0.14, 0.2, f="xXyYZ")
    for tx in (-0.2, 0.0):
        p.cyl("CT_PlasterYellow", tx, 0.07, 0.14, 0.27, 0.045, 7)
    p.lathe("CT_PlasterYellow", 0.18, -0.15, [(0.13, 0.14), (0.07, 0.19), (0.0, 0.21)], 7)
    # the bucket and the spade
    p.lathe("CT_PlasterRed", 0.24, 0.17, [(0.045, 0.14), (0.065, 0.25)], 8, top=False)
    p.lathe("CT_PlasterRed", 0.24, 0.17, [(0.0, 0.142), (0.045, 0.142)], 8, top=False)
    p.rod("CT_PlasterBlue", (-0.05, -0.2, 0.15), (0.17, -0.27, 0.17), 0.018, 4, caps=True)
    p.slab("CT_PlasterBlue", (0.17, -0.31, 0.172), (0.27, -0.31, 0.15), (0.27, -0.22, 0.15), (0.17, -0.22, 0.172), 0.006)
    return p.done(top=hb)


def kids_bike(p, cx, cy, z0, ang, L=0.86, R=0.17, mat="CT_PlasterRed", stabilisers=False):
    """A child's bike lying flat on its side (wheels on the ground) into piece p: centre (cx, cy), along angle ang."""
    ca, sa = math.cos(ang), math.sin(ang)

    def P(u, v, h=0.0):
        return (cx + u * ca - v * sa, cy + u * sa + v * ca, z0 + h)
    for u in (-L / 2 + R, L / 2 - R):
        kit._torus(p, "CT_Rubber", P(u, 0.0, 0.025), R - 0.02, 0.022, "z", 12, 4)
        p.cyl(STEEL, P(u, 0, 0)[0], P(u, 0, 0)[1], z0 + 0.0, z0 + 0.05, 0.02, 5)
    ra, rb = -L / 2 + R, L / 2 - R
    for a, b in (((ra, 0.0), (-0.05, 0.0)), ((-0.05, 0.0), (0.12, 0.0)), ((ra, 0.0), (-0.08, 0.0)),
                 ((0.12, 0.0), (rb, 0.0)), ((-0.08, 0.0), (0.12, 0.0))):
        p.rod(mat, P(a[0], a[1], 0.05), P(b[0], b[1], 0.07), 0.028, 4)
    p.rod(mat, P(-0.05, 0.0, 0.05), P(-0.12, 0.0, 0.09), 0.025, 4)
    p.bev("CT_Leather", *_bbox([P(-0.19, -0.05), P(-0.07, 0.05)]), z0 + 0.08, z0 + 0.12, 0.01)
    p.rod(STEEL, P(0.14, -0.2, 0.05), P(0.14, 0.2, 0.13), 0.022, 5, caps=True)
    if stabilisers:
        for s in (-1, 1):
            p.rod(STEEL, P(ra, 0.0, 0.05), P(ra - 0.02, s * 0.14, 0.05), 0.012, 3)
            p.cyl("CT_Rubber", P(ra - 0.02, s * 0.14)[0], P(ra - 0.02, s * 0.14)[1], z0 + (0.03 if s < 0 else 0.07),
                  z0 + (0.05 if s < 0 else 0.09), 0.05, 7)


def _bbox(pts):
    xs, ys = [q[0] for q in pts], [q[1] for q in pts]
    return min(xs), max(xs), min(ys), max(ys)


def bike_pile(B, x, y, z=0.0, yaw=0.0, solid=False):
    """Two children's bikes dropped one on the other (the small one with stabilisers on top), about 0.55 x 0.8."""
    p = _P(B, x, y, z, yaw, "bike_pile")
    kids_bike(p, 0.0, 0.0, 0.0, math.radians(90), mat="CT_PlasterBlue")
    kids_bike(p, 0.03, -0.02, 0.06, math.radians(72), L=0.7, R=0.14, mat="CT_PlasterPink", stabilisers=True)
    return p.done(top=0.18)


def hopscotch(B, x, y, z=0.0, yaw=0.0, c=0.3, lw=0.025, mat="CT_ConcreteWhite", solid=False):
    """[flat] Chalk hopscotch on paving: rows 1, 2, 3-4, 5, 6-7, 8 along +y (one square or a pair of c x c), the
    lines lw wide, 4 mm over z. The squares' outlines are drawn once each (shared edges merged)."""
    p = _P(B, x, y, z, yaw, "hopscotch")
    p.kind = "flat"
    rows = [1, 1, 2, 1, 2, 1]
    segs = set()
    for r, n in enumerate(rows):
        y0, y1 = r * c, (r + 1) * c
        xs = [-c / 2, c / 2] if n == 1 else [-c, 0.0, c]
        for xa, xb in zip(xs, xs[1:]):
            segs |= {("h", round(xa, 3), round(xb, 3), round(y0, 3)), ("h", round(xa, 3), round(xb, 3), round(y1, 3)),
                     ("v", round(y0, 3), round(y1, 3), round(xa, 3)), ("v", round(y0, 3), round(y1, 3), round(xb, 3))}
    h = 0.004
    for kind, a, b, k in sorted(segs):
        if kind == "h":
            q = [(a - lw / 2, k - lw / 2), (b + lw / 2, k - lw / 2), (b + lw / 2, k + lw / 2), (a - lw / 2, k + lw / 2)]
        else:
            q = [(k - lw / 2, a + lw / 2), (k + lw / 2, a + lw / 2), (k + lw / 2, b - lw / 2), (k - lw / 2, b - lw / 2)]
        p.face(mat, [(u, v, h) for u, v in q])
    # the "sky" at the far end: a half ring of short strokes
    R = c * 0.75
    top = len(rows) * c
    for k in range(6):
        a0, a1 = math.pi * k / 6, math.pi * (k + 1) / 6
        pa = [(R * math.cos(a0), top + R * math.sin(a0)), (R * math.cos(a1), top + R * math.sin(a1))]
        dx, dy = pa[1][0] - pa[0][0], pa[1][1] - pa[0][1]
        n = math.hypot(dx, dy)
        ox, oy = -dy / n * lw / 2, dx / n * lw / 2
        p.face(mat, [(pa[0][0] - ox, pa[0][1] - oy, h), (pa[1][0] - ox, pa[1][1] - oy, h),
                     (pa[1][0] + ox, pa[1][1] + oy, h), (pa[0][0] + ox, pa[0][1] + oy, h)])
    # the stone (a flat pebble) in square 3
    p.cyl("CT_Stone", -c / 2, 2.5 * c, 0.0, 0.018, 0.035, 6)
    return p.done(footprint=(-c - lw, c + lw, -lw, top + R))


def chalk_sun(B, x, y, z=0.0, yaw=0.0, r=0.16, lw=0.022, mat="CT_PlasterYellow", solid=False):
    """[flat] A chalk sun on the paving: a ring of strokes and eight rays, 4 mm over z."""
    p = _P(B, x, y, z, yaw, "chalk_sun")
    p.kind = "flat"
    h = 0.004

    def stroke(a, b):
        dx, dy = b[0] - a[0], b[1] - a[1]
        n = math.hypot(dx, dy)
        ox, oy = -dy / n * lw / 2, dx / n * lw / 2
        p.face(mat, [(a[0] - ox, a[1] - oy, h), (b[0] - ox, b[1] - oy, h), (b[0] + ox, b[1] + oy, h),
                     (a[0] + ox, a[1] + oy, h)])
    for k in range(10):
        a0, a1 = 2 * math.pi * k / 10, 2 * math.pi * (k + 1) / 10
        stroke((r * math.cos(a0), r * math.sin(a0)), (r * math.cos(a1), r * math.sin(a1)))
    for k in range(8):
        a = 2 * math.pi * (k + 0.5) / 8
        stroke(((r + 0.04) * math.cos(a), (r + 0.04) * math.sin(a)), ((r + 0.13) * math.cos(a), (r + 0.13) * math.sin(a)))
    return p.done(footprint=(-r - 0.14, r + 0.14, -r - 0.14, r + 0.14))


# ---------------------------------------------------------------------------------------------------------- loft play
def model_railway(B, x, y, z=0.0, yaw=0.0, L=2.0, D=0.9, top=0.42, solid=True):
    """A model railway on a board L x D (along local x) over a closed low chest (its lids: the toy storage), top at
    `top`: green felt, an oval of track with sleepers, a steam engine and two wagons on the near straight, a station, a
    hill with a tunnel mouth, fir trees, the signal at the +x end of the near straight, the control box and the log book
    on the near (-y) edge. Solid (a collision core inside the chest)."""
    p = _P(B, x, y, z, yaw, "model_railway")
    i = 0.03
    p.box(WOOD, -L / 2 + i, L / 2 - i, -D / 2 + i, D / 2 - i, 0.0, 0.05, f="xXyY")             # the plinth
    p.box("CT_PlasterBlue", -L / 2 + i, L / 2 - i, -D / 2 + i, D / 2 - i, 0.05, top - 0.04, f="xXyY")
    for k in range(1, 3):                                                                       # two lids' seams
        u = -L / 2 + L * k / 3
        p.box(WOOD, u - 0.006, u + 0.006, -D / 2 + i - 0.004, -D / 2 + i, 0.07, top - 0.06, f="xXy")
    for k in range(3):
        u = -L / 2 + L * (k + 0.5) / 3
        p.box(WOOD, u - 0.05, u + 0.05, -D / 2 + i - 0.02, -D / 2 + i, top - 0.16, top - 0.13, f="xXyZz")
    p.bev("CT_WoodLight", -L / 2, L / 2, -D / 2, D / 2, top - 0.04, top - 0.004, 0.006, bottom=True)
    p.box("CT_Baize", -L / 2 + 0.02, L / 2 - 0.02, -D / 2 + 0.02, D / 2 - 0.02, top - 0.004, top, f="Z")
    p.core(-L / 2 + 0.05, L / 2 - 0.05, -D / 2 + 0.05, D / 2 - 0.05, 0.0, top - 0.06)            # inside the chest
    # the track: a stadium oval, centre line radius r, straights 2a long
    r, a = 0.27, 0.58
    path = []
    for k in range(13):
        t = -math.pi / 2 + math.pi * k / 12
        path.append((a + r * math.cos(t), r * math.sin(t)))
    for k in range(13):
        t = math.pi / 2 + math.pi * k / 12
        path.append((-a + r * math.cos(t), r * math.sin(t)))
    zt = top + 0.008
    n = len(path)
    for i in range(n):
        (ax, ay), (bx, by) = path[i], path[(i + 1) % n]
        dx, dy = bx - ax, by - ay
        ln = math.hypot(dx, dy)
        if ln < 1e-6:
            continue
        nx, ny = -dy / ln, dx / ln
        for s in (-0.017, 0.017):
            p.rod(STEEL, (ax + nx * s, ay + ny * s, zt + 0.006), (bx + nx * s, by + ny * s, zt + 0.006), 0.006, 4)
        m = max(1, int(ln / 0.065))
        for j in range(m):
            f = (j + 0.5) / m
            cx, cy = ax + dx * f, ay + dy * f
            p.rod(WOOD, (cx - nx * 0.03, cy - ny * 0.03, zt), (cx + nx * 0.03, cy + ny * 0.03, zt), 0.01, 4)
    # the train on the near straight (y = -r): engine heading +x, two wagons behind
    ty = -r
    zb = zt + 0.012
    p.box("CT_Lacquer", 0.05, 0.22, ty - 0.025, ty + 0.025, zb, zb + 0.02)
    p.rod("CT_Lacquer", (0.08, ty, zb + 0.045), (0.22, ty, zb + 0.045), 0.05, 6, caps=True)
    p.box("CT_Lacquer", 0.03, 0.09, ty - 0.028, ty + 0.028, zb + 0.02, zb + 0.1)
    p.box("CT_PlasterRed", 0.025, 0.095, ty - 0.032, ty + 0.032, zb + 0.1, zb + 0.108)
    p.cyl("CT_Lacquer", 0.19, ty, zb + 0.065, zb + 0.105, 0.012, 6)
    p.box("CT_PlasterRed", 0.22, 0.228, ty - 0.03, ty + 0.03, zb, zb + 0.025, f="xXyYZz")
    for k, col in enumerate(("CT_PlasterBlue", "CT_PlasterGreen")):
        x1 = 0.0 - k * 0.14
        p.box("CT_Lacquer", x1 - 0.12, x1 - 0.01, ty - 0.02, ty + 0.02, zb, zb + 0.012)
        p.box(col, x1 - 0.12, x1 - 0.01, ty - 0.027, ty + 0.027, zb + 0.012, zb + 0.06)
    # the station by the far straight, the hill with the tunnel over the -x bend, fir trees
    p.box("CT_Concrete", -0.25, 0.15, r + 0.035, r + 0.075, top, top + 0.025)
    p.box("CT_PlasterRed", -0.15, 0.05, r + 0.085, r + 0.155, top, top + 0.09)
    p.slab("CT_SteelRed", (-0.28, r + 0.03, top + 0.12), (0.18, r + 0.03, top + 0.12), (0.18, r + 0.165, top + 0.13),
           (-0.28, r + 0.165, top + 0.13), 0.01)
    for sx in (-0.26, 0.16):
        p.rod(STEEL, (sx, r + 0.045, top + 0.025), (sx, r + 0.045, top + 0.12), 0.01, 4)
    p.lathe("CT_Stone", -a - 0.12, 0.0, [(0.26, top), (0.2, top + 0.12), (0.1, top + 0.2), (0.0, top + 0.22)], 9, a0=0.3)
    p.box("CT_Lacquer", -a - 0.12 + 0.05, -a - 0.12 + 0.12, -0.27, -0.255, top + 0.001, top + 0.07, f="y")
    for k, (fx, fy) in enumerate(((0.35, 0.05), (0.48, -0.06), (0.62, 0.08), (-0.1, 0.02), (0.75, 0.38))):
        p.cyl(WOOD, fx, fy, top, top + 0.03, 0.008, 4)
        p.cyl("CT_Leaf", fx, fy, top + 0.03, top + 0.16 + 0.02 * (k % 2), 0.045, 6, r1=0.0)
    # the signal at the +x end of the near straight, the control box on the near edge
    p.rod(STEEL, (a + 0.05, -r - 0.07, top), (a + 0.05, -r - 0.07, top + 0.17), 0.01, 4)
    p.box("CT_PlasterRed", a + 0.05, a + 0.12, -r - 0.075, -r - 0.065, top + 0.14, top + 0.16)
    p.box("CT_PlasterGrey", -0.7, -0.52, -D / 2 + 0.04, -D / 2 + 0.16, top, top + 0.07)
    p.cyl("CT_Lacquer", -0.61, -D / 2 + 0.1, top + 0.07, top + 0.085, 0.022, 7)
    p.rod("CT_PlasterRed", (-0.56, -D / 2 + 0.07, top + 0.07), (-0.545, -D / 2 + 0.07, top + 0.12), 0.01, 4, caps=True)
    # the log book at the -x end of the near edge
    p.box("CT_PlasterBlue", -0.95, -0.77, -D / 2 + 0.04, -D / 2 + 0.17, top, top + 0.012)
    p.box("CT_Paper", -0.94, -0.78, -D / 2 + 0.05, -D / 2 + 0.16, top + 0.012, top + 0.014, f="Z")
    return p.done(solid=solid, top=top)


def dolls_house(B, x, y, z=0.0, yaw=0.0, w=0.62, d=0.32, base=0.3, solid=True):
    """An open-fronted dolls' house w x d (front -y) on a low closed chest (base high): two floors of two rooms, a
    gable roof, tiny furniture and five dolls of five heights. Solid (a collision core inside the chest)."""
    p = _P(B, x, y, z, yaw, "dolls_house")
    t = 0.015
    cw, cd = w / 2 + 0.06, d / 2 + 0.08
    p.box("CT_PlasterGreen", -cw, cw, -cd, cd, 0.0, base - 0.02, f="xXyY")
    p.bev(WOOD, -cw - 0.01, cw + 0.01, -cd - 0.01, cd + 0.01, base - 0.02, base, 0.004, bottom=True)
    p.box(WOOD, -0.06, 0.06, -cd - 0.015, -cd, base * 0.55, base * 0.55 + 0.025, f="xXyZz")
    p.core(-cw + 0.03, cw - 0.03, -cd + 0.03, cd - 0.03, 0.0, base - 0.04)
    z0 = base
    p.box(WOOD, -w / 2 - 0.02, w / 2 + 0.02, -d / 2 - 0.02, d / 2 + 0.02, z0, z0 + 0.05, f="xXyYZ")
    H = [z0 + 0.05, z0 + 0.31, z0 + 0.57]
    p.box("CT_PlasterYellow", -w / 2, -w / 2 + t, -d / 2, d / 2, H[0], H[2], f="xXyY")
    p.box("CT_PlasterYellow", w / 2 - t, w / 2, -d / 2, d / 2, H[0], H[2], f="xXyY")
    p.box("CT_PlasterYellow", -w / 2, w / 2, d / 2 - t, d / 2, H[0], H[2], f="yY")
    p.box("CT_PlasterPink", -w / 2 + t, w / 2 - t, d / 2 - t - 0.002, d / 2 - t, H[0], H[1], f="y")
    p.box("CT_PlasterBlue", -w / 2 + t, w / 2 - t, d / 2 - t - 0.002, d / 2 - t, H[1] + 0.012, H[2], f="y")
    p.box(WOOD, -w / 2 + t, w / 2 - t, -d / 2, d / 2 - t, H[1], H[1] + 0.012, f="yZz")
    p.box(WOOD, -w / 2 + t, w / 2 - t, -d / 2, d / 2 - t, H[2], H[2] + 0.012, f="yz")
    for (z0, z1) in ((H[0], H[1]), (H[1] + 0.012, H[2])):
        p.box("CT_PlasterYellow", -0.006, 0.006, -d / 2 + 0.02, d / 2 - t, z0, z1, f="xXy")
    # the roof: two slabs and the gable ends
    rz = H[2] + 0.012
    ridge = rz + 0.2
    p.slab("CT_SteelRed", (-w / 2 - 0.03, -d / 2 - 0.03, rz), (0.0, -d / 2 - 0.03, ridge), (0.0, d / 2 + 0.03, ridge),
           (-w / 2 - 0.03, d / 2 + 0.03, rz), 0.012)
    p.slab("CT_SteelRed", (0.0, -d / 2 - 0.03, ridge), (w / 2 + 0.03, -d / 2 - 0.03, rz), (w / 2 + 0.03, d / 2 + 0.03, rz),
           (0.0, d / 2 + 0.03, ridge), 0.012)
    for yy in (-d / 2 + 0.005, d / 2 - 0.005):
        tri = [(-w / 2 + 0.01, yy, rz), (w / 2 - 0.01, yy, rz), (0.0, yy, ridge - 0.012)]
        p.face("CT_PlasterYellow", tri if yy < 0 else tri[::-1])
    # tiny furniture: a table and a bed downstairs, a bunk upstairs
    p.box("CT_WoodLight", -0.22, -0.1, -0.02, 0.06, H[0] + 0.05, H[0] + 0.058)
    p.box("CT_WoodLight", -0.22, -0.1, -0.02, 0.06, H[0], H[0] + 0.05, f="xXyY")
    p.box("CT_PlasterRed", 0.06, 0.24, 0.0, 0.12, H[0], H[0] + 0.05)
    p.box("CT_PlasterBlue", 0.08, 0.24, 0.02, 0.12, H[1] + 0.012, H[1] + 0.05)
    p.box("CT_PlasterBlue", 0.08, 0.24, 0.02, 0.12, H[1] + 0.12, H[1] + 0.14)
    for sx in (0.08, 0.24):
        p.rod(WOOD, (sx, 0.02, H[1] + 0.012), (sx, 0.02, H[1] + 0.14), 0.008, 4)
    # five dolls (Dad, Mum, Lina, Timo and the baby), the baby in the cot upstairs
    for k, (dx, dy, hh, col, fl) in enumerate(((-0.25, -0.08, 0.1, "CT_PlasterBlue", 0), (-0.06, -0.08, 0.095, "CT_PlasterPink", 0),
                                               (-0.22, -0.06, 0.075, "CT_PlasterYellow", 1), (-0.12, -0.06, 0.065,
                                                                                             "CT_PlasterGreen", 1),
                                               (0.16, 0.07, 0.035, "CT_Paper", 1))):
        zf = H[0] if fl == 0 else H[1] + 0.012
        if k == 4:
            zf = H[1] + 0.05
        p.cyl(col, dx, dy, zf, zf + hh * 0.72, 0.012 + hh * 0.08, 6)
        p.lathe("CT_PlasterPink", dx, dy, [(0.0, zf + hh * 0.72), (hh * 0.14, zf + hh * 0.84), (0.0, zf + hh)], 6)
    return p.done(solid=solid, top=ridge)


# ---------------------------------------------------------------------------------------------------------- walls
def door_marks(B, x0, x1, y, z=0.0, top=2.4, mat="CT_FrameWhite", marks=(0.52, 0.66, 1.08, 1.16, 1.27, 1.34, 1.41)):
    """[wall] A painted architrave round a door hole x0..x1 (height `top`) on a wall face at y facing +y (inside), and
    pencil height marks on the right jamb (x1 side), each a short dark stroke at the given heights over z."""
    p = _P(B, (x0 + x1) / 2, y, z, 180.0, "door_marks")
    p.kind = "prop"                     # flat on the wall round the hole: never in the way (kit.check's door zone)
    hw = (x1 - x0) / 2
    a, t = 0.08, 0.018
    # local frame at yaw 180: local x runs toward -x world, the front (-y local) faces +y world
    p.box(mat, hw, hw + a, -t, 0.0, 0.0, top + a, f="xXyZ")
    p.box(mat, -hw - a, -hw, -t, 0.0, 0.0, top + a, f="xXyZ")
    p.box(mat, -hw, hw, -t, 0.0, top, top + a, f="yZz")
    for k, h in enumerate(marks):
        ln = 0.05 if k % 2 else 0.065
        p.box("CT_Lacquer", -hw - a + 0.008, -hw - a + 0.008 + ln, -t - 0.002, -t, h - 0.0025, h + 0.0025, f="y")
    return p.done()


def fridge_notes(B, x, y, z=0.0, yaw=0.0, seed=3):
    """[wall] Notes and magnets on a fridge door (the door's face at y, facing yaw): four paper slips at angles, a
    school timetable, round magnets holding them; drawings come from the dressing sets."""
    p = _P(B, x, y, z, yaw, "fridge_notes")
    p.kind = "wall"
    slips = [(-0.16, 1.47, 0.1, 0.07, 6), (0.12, 1.5, 0.08, 0.1, -8), (-0.13, 0.62, 0.12, 0.08, 4),
             (0.13, 0.68, 0.09, 0.07, -5), (0.0, 0.38, 0.2, 0.13, 0)]
    for k, (cx, cz, hw, hh, ang) in enumerate(slips):
        ca, sa = math.cos(math.radians(ang)), math.sin(math.radians(ang))
        q = [(cx + u * ca - v * sa, cz + u * sa + v * ca) for u, v in ((-hw, -hh), (hw, -hh), (hw, hh), (-hw, hh))]
        yy = -0.002 - 0.001 * k
        p.face("CT_Paper", [(u, yy, v) for u, v in q])
        mz = cz + hh * 0.8
        p.box(CRAYON[k % len(CRAYON)], cx - 0.012, cx + 0.012, yy - 0.01, yy, mz - 0.012, mz + 0.012, f="xXyzZ")
    return p.done()


def name_plate(B, x, y, z=0.0, yaw=0.0, zc=1.25, w=0.18, h=0.07, bell=True):
    """[wall] A brass name plate (a paper card behind its edge) on a wall face at (x, y) facing yaw, its middle zc over
    z, and a bell push over it."""
    p = _P(B, x, y, z, yaw, "name_plate")
    p.kind = "wall"
    p.box("CT_Brass", -w / 2, w / 2, -0.008, 0.0, zc - h / 2, zc + h / 2, f="xXyzZ")
    p.box("CT_Paper", -w / 2 + 0.015, w / 2 - 0.015, -0.0095, -0.008, zc - h / 2 + 0.012, zc + h / 2 - 0.012, f="y")
    if bell:
        p.box("CT_Brass", -0.03, 0.03, -0.01, 0.0, zc + h / 2 + 0.05, zc + h / 2 + 0.11, f="xXyzZ")
        p.box("CT_SteelWhite", -0.012, 0.012, -0.016, -0.01, zc + h / 2 + 0.068, zc + h / 2 + 0.092, f="xXyzZ")
    return p.done()


# ---------------------------------------------------------------------------------------------------------- table
def soup_pot(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed", solid=False):
    """[prop] An enamel soup pot with its lid and a ladle, on a cork mat."""
    p = _P(B, x, y, z, yaw, "soup_pot")
    p.kind = "prop"
    p.cyl("CT_WoodLight", 0, 0, 0.0, 0.006, 0.11, 10)
    p.lathe(mat, 0, 0, [(0.075, 0.006), (0.088, 0.02), (0.09, 0.13), (0.092, 0.135)], 10, top=False)
    p.lathe(mat, 0, 0, [(0.0, 0.0065), (0.075, 0.0065)], 10, top=False)
    p.lathe("CT_TileWhite", 0, 0, [(0.094, 0.133), (0.07, 0.15), (0.0, 0.156)], 10, top=False)
    p.cyl("CT_Lacquer", 0, 0, 0.156, 0.172, 0.014, 6)
    for s in (-1, 1):
        p.rod(mat, (s * 0.09, 0.0, 0.11), (s * 0.115, 0.0, 0.11), 0.018, 4, caps=True)
    return p.done(top=0.17)
