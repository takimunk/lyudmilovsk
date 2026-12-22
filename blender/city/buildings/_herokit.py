"""Small private pieces of the hero's own room (hero_room.py, docs/hero_room.md), on top of interior_kit's piece builder
(kit._P: (x, y) = middle of the footprint on the floor z, yaw 0 faces -y; props take z = the top of what they stand on;
wall pieces take the point on the wall face). The room's whole furnishing is ~3k triangles, so every piece here is
counted to the face: one-sided cards where only one side is ever seen, boxes with only their visible faces. None is
solid (nobody walks into them) and none carries a thing: the room's things and places stay where hero_room.py puts them.

    import _herokit as hk
    hk.glider(B, x, y, ceiling)

Pieces: dado (painted lower walls with a rail), lean_radiator, throw (a blanket folded over the foot of a bed),
open_book, glider (a balsa-and-paper model on a cord), record_crate, leaning_sleeve, mug, pinned (a card pinned to a
board), whelk, scallop, pebbles, feather_bottle, upright_books, sea_window (a frame, a sill and cafe curtains round a
map: the room's window to the sea), jacket (hung over a chair back), toy_ball, water_bowl, slippers, hook_rail (coat
hooks with a scarf and a bag).
"""
import math

import interior_kit as kit

WOODL, WOOD = "CT_WoodLight", "CT_Wood"


def _cell_rect(name, w, h):
    """The centred crop of a pattern cell with the aspect w : h (fractions of the cell, for kit._P.card's rect)."""
    u0, v0, u1, v1 = kit._uvrect(name)
    asp = (u1 - u0) / max(1e-6, v1 - v0)
    fa = w / max(1e-6, h)
    if fa < asp:
        k = fa / asp
        return ((1 - k) / 2, 0.0, (1 + k) / 2, 1.0)
    k = asp / fa
    return (0.0, (1 - k) / 2, 1.0, (1 + k) / 2)


# ------------------------------------------------------------------------------------------------------------ walls
def dado(B, runs, z1=1.05, mat="CT_PlasterBlue", rail=WOODL, off=0.003):
    """Painted lower walls (an oil-paint band, as in every Soviet corridor and kitchen) under a wooden rail.
    runs = [((ax, ay), (bx, by))]: wall-face segments with the room on their LEFT seen from above. Straight above the
    skirting (0.09); 6 tris a run."""
    p = kit._P(B, 0.0, 0.0, 0.0, 0.0, "dado")
    p.kind = "flat"
    for (ax, ay), (bx, by) in runs:
        L = math.dist((ax, ay), (bx, by))
        ex, ey = (bx - ax) / L, (by - ay) / L
        nx, ny = -ey, ex

        def P(s, d, z):
            return (ax + ex * s + nx * d, ay + ey * s + ny * d, z)
        p.face(mat, [P(0, off, 0.09), P(L, off, 0.09), P(L, off, z1 - 0.03), P(0, off, z1 - 0.03)])
        p.face(rail, [P(0, 0.018, z1 - 0.03), P(L, 0.018, z1 - 0.03), P(L, 0.018, z1), P(0, 0.018, z1)])
        p.face(rail, [P(0, 0.018, z1), P(L, 0.018, z1), P(L, 0.0, z1), P(0, 0.0, z1)])
    return p.done()


def lean_radiator(B, x, y, z=0.0, yaw=0.0, w=0.68, h=0.55, mat="CT_SteelWhite", solid=False):
    """[wall] A cast-iron radiator drawn cheaply (~90 tris against the kit's ~280): square columns with their front,
    sides and top, a top and a bottom header pipe, two short legs."""
    p = kit._P(B, x, y, z, yaw, "radiator")
    p.kind = "wall"
    n = max(3, int(w / 0.085))
    fw = w / n
    for k in range(n):
        a = -w / 2 + k * fw
        p.box(mat, a + 0.006, a + fw - 0.006, -0.115, -0.04, 0.12, 0.12 + h, f="yxXZ")
    p.box(mat, -w / 2, w / 2, -0.09, -0.07, 0.15, 0.12 + h - 0.03, f="y")
    for zz in (0.12 + h - 0.04, 0.16):
        p.rod(mat, (-w / 2 + 0.004, -0.078, zz), (w / 2 - 0.004, -0.078, zz), 0.03, 4)
    for sx in (-w / 2 + 0.06, w / 2 - 0.06):
        p.box(mat, sx - 0.015, sx + 0.015, -0.1, -0.06, 0.0, 0.12, f="yxX")
    return p.done(top=0.12 + h, pin=(-w / 2, w / 2, -0.12, -0.04, 0.0, 0.12 + h))


# ------------------------------------------------------------------------------------------------------------ the bed
def throw(B, x0, x1, y0, y1, z, drop=0.24, cell="fabric_1", edge="CT_ShipNavy", side=1, solid=False):
    """[prop] A knitted throw folded across the foot of a bed: a flat top (an atlas pattern) and the fall over the
    room's side (side=+1: over x1, -1: over x0), a little proud of the blanket. Building frame, no yaw."""
    p = kit._P(B, 0.0, 0.0, 0.0, 0.0, "throw")
    p.kind = "prop"
    W, D = x1 - x0, y1 - y0
    p.card(cell, (x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z), rect=_cell_rect(cell, W, D))
    xe = x1 if side > 0 else x0
    o = 0.03 * side
    if side > 0:
        q = [(xe, y0, z), (xe + o, y0 + 0.02, z - drop), (xe + o, y1 - 0.02, z - drop), (xe, y1, z)]
        q = [q[1], q[2], q[3], q[0]]
    else:
        q = [(xe + o, y1 - 0.02, z - drop), (xe + o, y0 + 0.02, z - drop), (xe, y0, z), (xe, y1, z)]
        q = [q[0], q[1], q[2], q[3]]
    p.card(cell, *q, rect=_cell_rect(cell, D, drop))
    # the fold's thick edge at the bed's foot end
    p.face(edge, [(x0, y0, z), (x0, y0, z - 0.03), (x1, y0, z - 0.03), (x1, y0, z)][::-1])
    return p.done(footprint=(x0, x1, y0, y1))


def open_book(B, x, y, z, yaw=0.0, cell="mag_5", w=0.15, h=0.21, solid=False):
    """[prop] A book left open face-down (a low tent of its cover)."""
    p = kit._P(B, x, y, z, yaw, "open_book")
    p.kind = "prop"
    t = 0.025
    p.card(cell, (-w, -h / 2, 0.004), (0.0, -h / 2, t), (0.0, h / 2, t), (-w, h / 2, 0.004), rect=(0.0, 0.0, 0.5, 1.0))
    p.card(cell, (0.0, -h / 2, t), (w, -h / 2, 0.004), (w, h / 2, 0.004), (0.0, h / 2, t), rect=(0.5, 0.0, 1.0, 1.0))
    p.face("CT_Paper", [(-w, -h / 2, 0.004), (w, -h / 2, 0.004), (0.0, -h / 2, t)])
    return p.done()


# ------------------------------------------------------------------------------------------------------------ hung
def glider(B, x, y, ceiling, drop=0.42, yaw=0.0, bank=8.0, solid=False):
    """[ceiling hung] A model glider of balsa and paper (span 0.84 m) on one cord, the nose toward -y, banked a little:
    paper wings with red tips (top and bottom 3 mm apart), a slim balsa fuselage, a tailplane and a fin."""
    p = kit._P(B, x, y, ceiling - drop, yaw, "glider")
    p.kind = "hung"
    tb = math.tan(math.radians(bank))

    def W(u, v, h=0.0):
        return (u, v, h + u * tb)
    p.rod(WOODL, W(0.0, -0.3, 0.0), W(0.0, 0.36, 0.015), 0.022, 4)
    p.rod("CT_SteelRed", W(0.0, -0.33, -0.004), W(0.0, -0.3, 0.0), 0.026, 4)
    for s in (-1, 1):
        root, tip, red = 0.0, 0.42 * s, 0.34 * s
        for dz, flip in ((0.012, False), (0.009, True)):
            for (ua, ub, mat) in ((root, red, "CT_Paper"), (red, tip, "CT_SteelRed")):
                da, db = 0.01 + abs(ua) * 0.08, 0.01 + abs(ub) * 0.08       # dihedral
                q = [W(ua, -0.12, dz + da), W(ub, -0.1, dz + db), W(ub, -0.02, dz + db), W(ua, -0.02, dz + da)]
                if (s < 0) != flip:
                    q = q[::-1]
                p.face(mat, q)
    for dz, flip in ((0.02, False), (0.017, True)):
        q = [W(-0.12, 0.3, dz), W(0.12, 0.3, dz), W(0.12, 0.36, dz), W(-0.12, 0.36, dz)]
        p.face("CT_Paper", q[::-1] if flip else q)
    for dx, flip in ((0.0015, False), (-0.0015, True)):
        q = [W(dx, 0.3, 0.02), W(dx, 0.37, 0.02), W(dx, 0.37, 0.12), W(dx, 0.33, 0.12)]
        p.face("CT_SteelRed", q if not flip else q[::-1])
    p.rod("CT_Paper", W(0.0, -0.05, 0.02), (0.0, -0.05, drop), 0.005, 3)
    return p.done()


# ------------------------------------------------------------------------------------------------------------ desk
def record_crate(B, x, y, z=0.0, yaw=0.0, cells=("sleeve_2", "sleeve_6", "sleeve_4"), w=0.36, d=0.3, solid=False):
    """[prop] A wooden crate of records, open at the front (a low lip): the front sleeve shows its picture, the ones
    behind it stand a little higher and lean back."""
    p = kit._P(B, x, y, z, yaw, "record_crate")
    p.kind = "prop"
    t = 0.014
    h = 0.24
    for s in (-1, 1):
        a, b = sorted((s * (w / 2 - t), s * w / 2))
        p.box(WOODL, a, b, -d / 2, d / 2, 0.0, h, f="xXyZ")
    p.box(WOODL, -w / 2 + t, w / 2 - t, d / 2 - t, d / 2, 0.0, h, f="yZ")
    p.box(WOODL, -w / 2 + t, w / 2 - t, -d / 2, -d / 2 + t, 0.0, 0.07, f="yYZ")
    p.face(WOODL, [(-w / 2 + t, -d / 2 + t, 0.012), (w / 2 - t, -d / 2 + t, 0.012), (w / 2 - t, d / 2 - t, 0.012),
                   (-w / 2 + t, d / 2 - t, 0.012)])
    sw = 0.31
    for k, c in enumerate(cells):
        y0 = -d / 2 + 0.05 + k * 0.07
        lean = 0.03 + k * 0.012
        x0 = -sw / 2 + (k - 1) * 0.008
        p.card(c, (x0, y0, 0.014), (x0 + sw, y0, 0.014), (x0 + sw, y0 + lean, 0.014 + sw), (x0, y0 + lean, 0.014 + sw))
    return p.done()


def leaning_sleeve(B, x, y, z, yaw=0.0, cell="sleeve_1", s=0.31, lean=0.07, solid=False):
    """[prop] A record sleeve standing on a desk, leaning back against the wall (y = the wall's face, yaw = the way it
    looks: 0 toward -y)."""
    p = kit._P(B, x, y, z, yaw, "sleeve")
    p.kind = "prop"
    p.card(cell, (-s / 2, -lean - 0.006, 0.0), (s / 2, -lean - 0.006, 0.0), (s / 2, -0.006, s - 0.008), (-s / 2, -0.006, s - 0.008))
    return p.done()


def mug(B, x, y, z=0.0, yaw=0.0, mat="CT_TileWhite", solid=False):
    """[prop] An enamel mug with a handle and tea in it."""
    p = kit._P(B, x, y, z, yaw, "mug")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.038, 0.0), (0.04, 0.09)], 6, top=False, bottom=False)
    p.lathe("CT_Leather", 0, 0, [(0.037, 0.072), (0.0, 0.073)], 6, top=False)
    p.tube(mat, [(0.04, 0, 0.07), (0.065, 0, 0.065), (0.065, 0, 0.025), (0.04, 0, 0.02)], 0.012, 3)
    return p.done()


def pinned(B, x, y, zc, yaw=0.0, cell="dial_radio", w=0.12, h=None, rot=0.0, off=0.004, pin="CT_SteelRed", solid=False):
    """[wall] A card pinned to a board (x, y = the board's face): its own atlas cell at the cell's aspect, turned rot
    degrees in its plane, a drawing pin at the top."""
    p = kit._P(B, x, y, 0.0, yaw, "pinned")
    p.kind = "wall"
    u0, v0, u1, v1 = kit._uvrect(cell)
    if h is None:
        h = w * (v1 - v0) / max(1e-6, u1 - u0)
    c, s = math.cos(math.radians(rot)), math.sin(math.radians(rot))

    def R(u, v):
        return (u * c - v * s, -off, zc + u * s + v * c)
    p.card(cell, R(-w / 2, -h / 2), R(w / 2, -h / 2), R(w / 2, h / 2), R(-w / 2, h / 2))
    if pin:
        px, _, pz = R(0.0, h / 2 - 0.012)
        p.box(pin, px - 0.006, px + 0.006, -off - 0.008, -off - 0.001, pz - 0.006, pz + 0.006, f="yxXZ")
    return p.done()


# ------------------------------------------------------------------------------------------------------------ finds
def whelk(B, x, y, z, yaw=0.0, mat="CT_PlasterPink", solid=False):
    """[prop] A whelk shell lying on its side (a twisted cone, 5 sides)."""
    p = kit._P(B, x, y, z, yaw, "whelk")
    p.kind = "prop"
    p.rod(mat, (-0.045, 0.0, 0.022), (-0.005, 0.0, 0.026), 0.04, 5)
    p.loft(mat, [[(-0.005, 0.02 * math.cos(a), 0.026 + 0.02 * math.sin(a)) for a in
                  [math.pi / 5 + k * 2 * math.pi / 5 for k in range(5)]],
                 [(0.05, 0.002 * math.cos(a), 0.03 + 0.002 * math.sin(a)) for a in
                  [math.pi / 5 + k * 2 * math.pi / 5 for k in range(5)]]], top=False)
    return p.done()


def scallop(B, x, y, z, yaw=0.0, mat="CT_PlasterYellow", r=0.055, solid=False):
    """[prop] A scallop shell, the hinge toward -y: a ribbed fan (ridges up and down), resting tilted on its hinge."""
    p = kit._P(B, x, y, z, yaw, "scallop")
    p.kind = "prop"
    n = 6
    hinge = (0.0, -r * 0.45, 0.004)
    pts = []
    for k in range(n + 1):
        a = math.radians(-60 + 120 * k / n)
        pts.append((r * math.sin(a), -r * 0.45 + r * math.cos(a), 0.014 + (0.006 if k % 2 else 0.0)))
    for a, b in zip(pts, pts[1:]):
        p.face(mat, [hinge, b, a])
    return p.done()


def pebbles(B, x, y, z, yaw=0.0, n=3, seed=0, solid=False):
    """[prop] A few sea pebbles (low faceted lumps, grey and white)."""
    p = kit._P(B, x, y, z, yaw, "pebbles")
    p.kind = "prop"
    rnd = kit._rng(seed, x, y, "pebbles")
    for k in range(n):
        cx, cy = (k - (n - 1) / 2) * 0.045 + rnd.uniform(-0.01, 0.01), rnd.uniform(-0.02, 0.02)
        r = rnd.uniform(0.016, 0.026)
        mat = ("CT_PlasterGrey", "CT_Stone", "CT_ConcreteDark")[k % 3]
        p.lathe(mat, cx, cy, [(r * 0.8, 0.0), (r, r * 0.4), (0.0, r * 0.75)], 5, top=False, a0=rnd.uniform(0, 1))
    return p.done()


def feather_bottle(B, x, y, z, yaw=0.0, mat="CT_Copper", solid=False):
    """[prop] A small green bottle from the beach with a gull's feather standing in it."""
    p = kit._P(B, x, y, z, yaw, "feather_bottle")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.03, 0.0), (0.032, 0.08), (0.012, 0.11), (0.011, 0.14)], 6, top=False)
    # the feather: a curved vane (two faces each side of the quill, 3 mm apart) and the quill
    q0, q1, q2 = (0.0, 0.0, 0.12), (0.012, 0.004, 0.24), (0.03, 0.01, 0.33)
    for dy, flip in ((0.0015, False), (-0.0015, True)):
        for a, b, wa, wb in ((q0, q1, 0.004, 0.018), (q1, q2, 0.018, 0.003)):
            f = [(a[0] - wa, a[1] + dy, a[2]), (b[0] - wb, b[1] + dy, b[2]), (b[0] + wb * 0.6, b[1] + dy, b[2] + 0.004),
                 (a[0] + wa * 0.6, a[1] + dy, a[2] + 0.002)]
            p.face("CT_Paper", f[::-1] if flip else f)
    return p.done()


def upright_books(B, x, y, z, yaw=0.0, spines=("spine_31", "spine_17", "spine_08"), d=0.17, lean=0.0, solid=False):
    """[prop] A few books standing upright, their spines toward -y (front, top and the outer sides only)."""
    p = kit._P(B, x, y, z, yaw, "books")
    p.kind = "prop"
    u = -0.0
    widths = (0.034, 0.026, 0.03, 0.028)
    tot = sum(widths[:len(spines)])
    u = -tot / 2
    for k, c in enumerate(spines):
        bw = widths[k]
        h = (0.21, 0.24, 0.19, 0.22)[k]
        p.card(c, (u, -d / 2, 0.0), (u + bw, -d / 2, 0.0), (u + bw, -d / 2, h), (u, -d / 2, h))
        p.box("CT_Paper", u, u + bw, -d / 2, d / 2, 0.0, h, f="Z")
        if k == 0:
            p.box(WOOD, u, u + bw, -d / 2, d / 2, 0.0, h, f="x")
        if k == len(spines) - 1:
            p.box(WOOD, u, u + bw, -d / 2, d / 2, 0.0, h, f="X")
        u += bw
    return p.done()


# ------------------------------------------------------------------------------------------------------------ the window to the sea
def sea_window(B, x, y, yaw, yc, zc, w, h, rod_z=1.97, sill="CT_WoodLight", frame="CT_FrameWhite", curtain="CT_PlasterBlue",
               tie="CT_TileWhite", solid=False):
    """[wall] The room has no window, so he made one: a painted frame round the map of the coast on the wall, a sill
    under it and two cafe curtains on a rod, drawn back and tied. (x, y) = the wall point under the map's middle,
    yaw = the way the wall faces; yc ignored (the frame's middle is at x along the wall), zc/w/h = the map's middle and
    size."""
    p = kit._P(B, x, y, 0.0, yaw, "sea_window")
    p.kind = "wall"
    fw, fd = 0.045, 0.03
    z0, z1, x0, x1 = zc - h / 2 - fw, zc + h / 2 + fw, -w / 2 - fw, w / 2 + fw
    for (a, b, c, d) in ((x0, x1, z1 - fw, z1), (x0, x0 + fw, z0, z1 - fw), (x1 - fw, x1, z0, z1 - fw)):
        p.box(frame, a, b, -fd, -0.004, c, d, f="yxXZz")
    p.box(frame, -w / 2, w / 2, -fd * 0.6, -0.004, zc - 0.008, zc + 0.008, f="yZz")          # the transom
    p.box(frame, -0.008, 0.008, -fd * 0.6, -0.004, z0 + fw, z1 - fw, f="yxX")              # the mullion
    # the sill: a board under the frame, standing out 13 cm
    p.bev(sill, x0 - 0.06, x1 + 0.06, -0.13, -0.002, z0 - 0.03, z0, 0.006)
    # the rod on two brackets, the curtains gathered at both sides
    hw = w / 2 + 0.24
    p.rod("CT_Brass", (-hw, -0.07, rod_z), (hw, -0.07, rod_z), 0.014, 4)
    for s in (-1, 1):
        p.rod("CT_Brass", (s * (hw - 0.05), -0.07, rod_z), (s * (hw - 0.05), -0.002, rod_z), 0.01, 3)
        xo, xi = s * (hw - 0.02), s * (w / 2 + fw - 0.02)        # outer and inner edge at the rod
        zt, zb, ztie = rod_z - 0.02, z0 + 0.08, z0 + 0.32
        # 3 folds: zigzag in depth along x, narrowing to the tie and opening again below
        n = 3
        for k in range(n):
            ta, tb = k / n, (k + 1) / n
            ya, yb = (-0.035 if k % 2 else -0.075), (-0.075 if k % 2 else -0.035)
            xa_t, xb_t = xo + (xi - xo) * ta, xo + (xi - xo) * tb
            xm = xo + (xi - xo) * 0.35
            xa_m, xb_m = xo + (xm - xo) * ta, xo + (xm - xo) * tb
            xa_b, xb_b = xo + (xi * 0.8 + xo * 0.2 - xo) * ta * 0.8, xo + (xi * 0.8 + xo * 0.2 - xo) * tb * 0.8
            top = [(xa_t, ya, zt), (xb_t, yb, zt)]
            mid = [(xa_m, ya * 0.7, ztie), (xb_m, yb * 0.7, ztie)]
            bot = [(xa_b, ya, zb), (xb_b, yb, zb)]
            for (A, Bq) in ((mid, top), (bot, mid)):
                q = [A[0], A[1], Bq[1], Bq[0]]
                if s < 0:
                    q = q[::-1]
                p.face(curtain, q)
        xt = xo + (xi - xo) * 0.35 * 0.5
        p.box(tie, xt - 0.11 * 0.5 - 0.02, xt + 0.11 * 0.5 + 0.02, -0.085, -0.02, ztie - 0.02, ztie + 0.02, f="yxXZ")
    return p.done()


# ------------------------------------------------------------------------------------------------------------ worn things
def jacket(B, x, y, z, yaw=0.0, mat="CT_ShipNavy", w=0.42, hang=0.34, solid=False):
    """[prop] A pea jacket hung over a chair back: (x, y, z) = the top of the back; the back falls behind (+y local),
    the fronts and the sleeves before it (-y)."""
    p = kit._P(B, x, y, z, yaw, "jacket")
    p.kind = "hung"
    t = 0.025
    p.box(mat, -w / 2, w / 2, -t - 0.022, -0.022, -hang, 0.0, f="yxXz")
    p.box(mat, -w / 2 + 0.02, w / 2 - 0.02, 0.022, 0.022 + t, -hang * 0.85, 0.0, f="YxXz")
    p.box(mat, -w / 2, w / 2, -0.022 - t, 0.022 + t, 0.0, 0.03, f="xXyYZ")
    for s in (-1, 1):
        p.rod(mat, (s * (w / 2 - 0.03), -0.06, -0.02), (s * (w / 2 - 0.01), -0.1, -hang - 0.1), 0.055, 4)
    return p.done()


def toy_ball(B, x, y, z, yaw=0.0, mat="CT_PlasterYellow", r=0.045, solid=False):
    """[prop] A knitted ball, Maru's (a six-sided lumpy sphere)."""
    p = kit._P(B, x, y, z, yaw, "toy_ball")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(r * 0.55, 0.0), (r, r * 0.7), (r * 0.85, r * 1.55), (0.0, 1.9 * r)], 6, top=False)
    p.rod("CT_PlasterRed", (0.0, -r * 0.9, r * 0.6), (0.05, -r * 1.6, 0.004), 0.006, 3)            # a loose end of wool
    return p.done()


def water_bowl(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed", r=0.09, solid=False):
    """[prop] Maru's enamel bowl with water."""
    p = kit._P(B, x, y, z, yaw, "water_bowl")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(r * 0.75, 0.0), (r, 0.05), (r * 0.9, 0.05)], 7, top=False)
    p.lathe("CT_Tile", 0, 0, [(r * 0.9, 0.04), (0.0, 0.04)], 7, top=False)
    return p.done()


def slippers(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed", sole="CT_PlasterGrey", solid=False):
    """[prop] A pair of felt slippers kicked off by the bed, toes toward -y, one a little turned."""
    p = kit._P(B, x, y, z, yaw, "slippers")
    p.kind = "prop"
    for s, turn, dy in ((-1, -9.0, 0.0), (1, 14.0, 0.04)):
        c, sn = math.cos(math.radians(turn)), math.sin(math.radians(turn))

        def R(u, v, h, s=s, c=c, sn=sn, dy=dy):
            return (s * 0.07 + u * c - v * sn, dy + u * sn + v * c, h)
        ring = lambda k, h: [R(a, b, h) for a, b in ((0.0, -0.13 * k), (0.045 * k, -0.08), (0.048 * k, 0.07),
                                                      (0.0, 0.13 * k), (-0.048 * k, 0.07), (-0.045 * k, -0.08))]
        p.loft(sole, [ring(1.0, 0.0), ring(1.0, 0.018)], top=False)
        p.loft(mat, [ring(1.0, 0.018), ring(0.85, 0.06)], top=False)
        # the opening: the top only behind the vamp (a felt lid over the toes, open heel)
        p.face(mat, ring(0.85, 0.06))
        p.face(sole, [R(0.03, 0.02, 0.062), R(0.032, 0.07, 0.062), R(0.0, 0.1, 0.062), R(-0.032, 0.07, 0.062), R(-0.03, 0.02, 0.062)])
    return p.done()


def hook_rail(B, x, y, yaw=0.0, w=0.62, zc=1.62, scarf=("CT_PlasterRed", "CT_TileWhite"), bag="CT_PlasterYellow", solid=False):
    """[wall] A board of three coat hooks by the door: a long knitted scarf on one, a canvas bag on another, the third
    free (x, y = the wall point under the middle)."""
    p = kit._P(B, x, y, 0.0, yaw, "hook_rail")
    p.kind = "wall"
    p.bev(WOODL, -w / 2, w / 2, -0.022, -0.003, zc - 0.045, zc + 0.045, 0.006)
    hx = (-w / 2 + 0.1, 0.0, w / 2 - 0.1)
    for u in hx:
        p.rod("CT_Brass", (u, -0.022, zc), (u, -0.07, zc + 0.03), 0.012, 3)
    # the scarf over the left hook: two falls of stripes (red with white bands), the ends a little apart
    u = hx[0]
    for k, (du, L) in enumerate(((-0.06, 0.62), (0.04, 0.48))):
        a = u + du
        p.face(scarf[0], [(a, -0.06 - k * 0.012, zc + 0.03 - L), (a + 0.1, -0.06 - k * 0.012, zc + 0.03 - L),
                          (u + 0.05 * (1 if k else -1) + 0.05, -0.075, zc + 0.03), (u + 0.05 * (1 if k else -1) - 0.05, -0.075, zc + 0.03)][::1])
        p.face(scarf[1], [(a, -0.064 - k * 0.012, zc - L + 0.09), (a + 0.1, -0.064 - k * 0.012, zc - L + 0.09),
                          (a + 0.1, -0.064 - k * 0.012, zc - L + 0.14), (a, -0.064 - k * 0.012, zc - L + 0.14)])
    # the bag on the right hook: a soft canvas tote and its strap
    u = hx[2]
    p.box(bag, u - 0.15, u + 0.15, -0.085, -0.03, zc - 0.5, zc - 0.17, f="yxXZ")
    p.face("CT_PlasterRed", [(u - 0.09, -0.0865, zc - 0.4), (u + 0.09, -0.0865, zc - 0.4), (u + 0.09, -0.0865, zc - 0.3),
                             (u - 0.09, -0.0865, zc - 0.3)])
    p.tube(bag, [(u - 0.1, -0.06, zc - 0.17), (u, -0.07, zc + 0.03), (u + 0.1, -0.06, zc - 0.17)], 0.02, 3)
    return p.done()


def plate_stack(B, x, y, z=0.0, yaw=0.0, n=2, mat="CT_TileWhite", r=0.11, solid=False):
    """[prop] n plates stacked (one lathe: foot, rim, the top plate's well)."""
    p = kit._P(B, x, y, z, yaw, "plates")
    p.kind = "prop"
    h = 0.016 * n
    p.lathe(mat, 0, 0, [(r * 0.55, 0.0), (r * 0.92, h - 0.01), (r, h), (r * 0.6, h - 0.006), (0.0, h - 0.006)], 8, top=False)
    return p.done()
