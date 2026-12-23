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


# ================================================================================================ leap pass (2026-12-22, round 5)
# The room taken to trailer level: wallpaper over the blue dado, a cornice, a herringbone floor, a patchwork quilt and
# pillows on the bed, soft drapes and a pelmet at the sea window, an orange silk «абажур» over the rug, a wall of his
# things over the open shelves, small life on the desk and the bedside table. Finishes go straight into B.detail (not
# kit pieces: the overlap audit must not see them); the rest are kit pieces. Only the room's own 26 detail materials
# and atlas cells (no new draw call). Helpers copied from _homes2kit (never imported: branches merge independently).
import random  # noqa: E402

BRASS, STEEL = "CT_Brass", "CT_Steel"


def _ft(m, mat, pts, want):
    """A face turned so that its normal points along `want` (any winding given)."""
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    if n[0] * want[0] + n[1] * want[1] + n[2] * want[2] < 0:
        pts = pts[::-1]
    m.face(mat, list(pts))


def _quad_uv(m, pts, uvs, want):
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    nn = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    if nn[0] * want[0] + nn[1] * want[1] + nn[2] * want[2] < 0:
        pts, uvs = pts[::-1], uvs[::-1]
    m.face(kit.ATLAS_SLOT, list(pts), list(uvs))


def wallpaper(B, runs, z0=1.05, z1=2.02, cell="fabric_3", tile=0.42, off=0.002):
    """Papered upper walls: an atlas pattern repeated every `tile` m, continuous along each run, between the dado rail
    (z0) and the picture rail (z1), `off` in front of the wall (under the posters' 4 mm). runs as for dado (room on the
    LEFT of a -> b). ~2 tris a tile."""
    m = B.detail
    cu0, cv0, cu1, cv1 = kit._uvrect(cell)
    for (ax, ay), (bx, by) in runs:
        L = math.dist((ax, ay), (bx, by))
        ex, ey = (bx - ax) / L, (by - ay) / L
        nx, ny = -ey, ex

        def P(s, z):
            return (ax + ex * s + nx * off, ay + ey * s + ny * off, z)
        i = 0
        while i * tile < L - 1e-4:
            sa, sb = i * tile, min(L, (i + 1) * tile)
            j = 0
            while z0 + j * tile < z1 - 1e-4:
                za, zb = z0 + j * tile, min(z1, z0 + (j + 1) * tile)
                fa, fb = 0.0, (sb - sa) / tile
                ga, gb = 0.0, (zb - za) / tile
                U = lambda f: cu1 - (cu1 - cu0) * f          # s grows to the viewer's left: mirror u
                V = lambda g: cv0 + (cv1 - cv0) * g
                _quad_uv(m, [P(sa, za), P(sb, za), P(sb, zb), P(sa, zb)],
                         [(U(fa), V(ga)), (U(fb), V(ga)), (U(fb), V(gb)), (U(fa), V(gb))], (nx, ny, 0.0))
                j += 1
            i += 1


def cornice(B, runs, ceiling, h=0.09, d=0.07, mat="CT_Paper", rect=None, ceil_mat=None):
    """A plain cove under the ceiling: a sloped strip from the wall (ceiling - h) to the ceiling (d out), per run;
    rect=(x0, y0, x1, y1): also the ceiling painted (4 mm under the slab), in ceil_mat (default: the cove's mat)."""
    m = B.detail
    if rect:
        x0, y0, x1, y1 = rect
        zc = ceiling - 0.004
        _ft(m, ceil_mat or mat, [(x0, y0, zc), (x1, y0, zc), (x1, y1, zc), (x0, y1, zc)], (0.0, 0.0, -1.0))
    for (ax, ay), (bx, by) in runs:
        L = math.dist((ax, ay), (bx, by))
        ex, ey = (bx - ax) / L, (by - ay) / L
        nx, ny = -ey, ex
        q = [(ax + nx * 0.001, ay + ny * 0.001, ceiling - h), (bx + nx * 0.001, by + ny * 0.001, ceiling - h),
             (bx + nx * d, by + ny * d, ceiling - 0.002), (ax + nx * d, ay + ny * d, ceiling - 0.002)]
        _ft(m, mat, q, (nx, ny, -1.0))


def _clip_poly(poly, x0, x1, y0, y1):
    def clip(pts, inside, cut):
        out = []
        for i in range(len(pts)):
            p, q = pts[i], pts[(i + 1) % len(pts)]
            pi, qi = inside(p), inside(q)
            if pi:
                out.append(p)
            if pi != qi:
                out.append(cut(p, q))
        return out
    pts = list(poly)
    for k, lim in ((0, x0), (0, x1), (1, y0), (1, y1)):
        if not pts:
            break
        lo = lim in (x0, y0)
        inside = (lambda p, k=k, lim=lim, lo=lo: p[k] >= lim if lo else p[k] <= lim)

        def cut(p, q, k=k, lim=lim):
            t = (lim - p[k]) / (q[k] - p[k])
            return (p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t)
        pts = clip(pts, inside, cut)
    return pts


def herringbone(B, rect, z=0.003, bl=0.46, bw=0.092, gap=0.004, mats=(WOOD, WOOD, WOODL, WOOD), border=WOOD, bb=0.12,
                seed=0, hidden=()):
    """A herringbone («ёлочка») parquet over the axis rectangle (x0, y0, x1, y1) at z: blocks bl x bw at 45 degrees in
    rows along y, the screed showing in the gaps, a border frieze of long boards bb wide. Blocks wholly inside one of
    the `hidden` rectangles (under a rug, a bed) are left out. Top faces only."""
    m = B.detail
    rnd = random.Random(seed)
    x0, y0, x1, y1 = rect
    up = (0.0, 0.0, 1.0)
    ix0, iy0, ix1, iy1 = x0 + bb, y0 + bb, x1 - bb, y1 - bb
    r2 = math.sqrt(0.5)
    step = bw / r2
    rowp = 2 * bl * r2
    t = ix0 - rowp
    row = 0
    while t < ix1 + rowp:
        s = iy0 - bl - (row % 2) * step * 0.5
        while s < iy1 + bl:
            for side in (-1, 1):
                ds, dt = r2, side * r2
                ns, nt = -r2 * side, r2
                o = (s + step * 0.5, t) if side < 0 else (s, t)
                g = gap / 2
                c = [(o[0] + ns * g, o[1] + nt * g), (o[0] + ds * (bl - g) + ns * g, o[1] + dt * (bl - g) + nt * g),
                     (o[0] + ds * (bl - g) + ns * (bw - g), o[1] + dt * (bl - g) + nt * (bw - g)),
                     (o[0] + ns * (bw - g), o[1] + nt * (bw - g))]
                c = [(q[1], q[0]) for q in c]                  # (s along y, t along x) -> (x, y)
                cl = _clip_poly(c, ix0, ix1, iy0, iy1)
                if len(cl) < 3:
                    continue
                if any(all(h[0] <= q[0] <= h[2] and h[1] <= q[1] <= h[3] for q in cl) for h in hidden):
                    continue
                mat = rnd.choice(mats)
                _ft(m, mat, [(q[0], q[1], z) for q in cl], up)
            s += step
        t += rowp
        row += 1
    # the border: long boards round the field, mitred plainly (four strips)
    for (a0, a1, b0, b1) in ((x0, x1, y0, iy0), (x0, x1, iy1, y1), (x0, ix0, iy0, iy1), (ix1, x1, iy0, iy1)):
        _ft(m, border, [(a0, b0, z), (a1, b0, z), (a1, b1, z), (a0, b1, z)], up)
    # a darker inner fillet between the border and the field
    for (a0, a1, b0, b1) in ((ix0, ix1, iy0 - 0.012, iy0), (ix0, ix1, iy1, iy1 + 0.012), (ix0 - 0.012, ix0, iy0, iy1),
                             (ix1, ix1 + 0.012, iy0, iy1)):
        _ft(m, "CT_Lacquer", [(a0, b0, z + 0.0005), (a1, b0, z + 0.0005), (a1, b1, z + 0.0005), (a0, b1, z + 0.0005)], up)


# ------------------------------------------------------------------------------------------------ the bed made cosy
def quilt(B, x0, x1, y0, y1, z, cell="rug_5", drop=0.26, side=1, puff=0.02, tiles=2, edge="CT_PlasterRed", solid=False):
    """[prop] A patchwork quilt over a made bed (building frame, no yaw): a softly domed top in three strips across x
    (the pattern `tiles` times along y), its fall over the room's side (side=+1: over x1) in four loose folds, a turned
    edge at the head end. Sits on the blanket (z = the blanket's top)."""
    p = kit._P(B, 0.0, 0.0, 0.0, 0.0, "quilt")
    p.kind = "hung"
    xs = (x0, x0 + (x1 - x0) * 0.22, x0 + (x1 - x0) * 0.78, x1)
    zs = (z, z + puff, z + puff, z)
    W, D = x1 - x0, y1 - y0
    for k in range(tiles):
        ya, yb = y0 + D * k / tiles, y0 + D * (k + 1) / tiles
        for i in range(3):
            fa, fb = (xs[i] - x0) / W, (xs[i + 1] - x0) / W
            p.card(cell, (xs[i], ya, zs[i]), (xs[i + 1], ya, zs[i + 1]), (xs[i + 1], yb, zs[i + 1]), (xs[i], yb, zs[i]),
                   rect=(fa, 0.0, fb, 1.0))
    xe = x1 if side > 0 else x0
    nf = 4
    for k in range(nf):
        ya, yb = y0 + D * k / nf, y0 + D * (k + 1) / nf
        oa = 0.03 + (0.02 if k % 2 else 0.0)
        ob = 0.03 + (0.0 if k % 2 else 0.02)
        za, zb_ = z - drop - (0.015 if k % 2 else 0.0), z - drop - (0.0 if k % 2 else 0.015)
        q = [(xe, ya, z), (xe, yb, z), (xe + side * ob, yb, zb_), (xe + side * oa, ya, za)]
        p.card(cell, q[3], q[2], q[1], q[0], rect=(0.0, 0.0, 1.0, 0.25)) if side > 0 else \
            p.card(cell, q[2], q[3], q[0], q[1], rect=(0.0, 0.0, 1.0, 0.25))
        _ft(p.m, edge, [(xe + side * 0.002, ya, z - 0.002), (xe + side * 0.002, yb, z - 0.002),
                        (xe + side * (ob - 0.002), yb, zb_ + 0.002), (xe + side * (oa - 0.002), ya, za + 0.002)], (-side, 0, 0))
    # the quilt's red binding at the head end
    p.box(edge, x0, x1, y1 - 0.025, y1, z, z + puff + 0.004, f="yYZ")
    return p.done(footprint=(x0, x1, y0, y1))


def pillows(B, x, y, z, yaw=0.0, w=0.62, mat="CT_TileWhite", cushion="CT_PlasterRed", cell="fabric_3", solid=False):
    """[prop] Pillows propped against a headboard ((x, y) = the middle of the headboard's face, z = the mattress top;
    the bed runs toward -y local): a big square pillow standing up, a smaller embroidered cushion leaning in front."""
    p = kit._P(B, x, y, z, yaw, "pillows")
    p.kind = "prop"
    # the big pillow: a soft square standing on its edge, its middle swelling (a lathe-free loft of rounded rings)
    rings = []
    for zz, sw, sd in ((0.0, 0.42, 0.25), (0.06, 0.92, 0.7), (0.2, 1.0, 1.0), (0.32, 1.0, 1.0), (0.44, 0.9, 0.65), (0.48, 0.5, 0.3)):
        hw, hd, cy = w / 2 * sw, 0.075 * sd, -0.105
        ring = []
        for k in range(10):
            t = 2 * math.pi * k / 10
            ring.append((hw * math.copysign(abs(math.cos(t)) ** 0.45, math.cos(t)),
                         cy + hd * math.copysign(abs(math.sin(t)) ** 0.8, math.sin(t)), zz))
        rings.append(ring)
    p.loft(mat, rings, top=True)
    # the cushion: a soft square leaning back, its face a pattern cell
    cw = 0.36
    kit._soft(p, cushion, -0.14 - cw / 2, -0.14 + cw / 2, -0.3, -0.18, 0.0, 0.34, puff=0.025, c=0.06, k=2, crown=0.5)
    p.card(cell, (-0.14 - cw / 2 + 0.05, -0.304, 0.05), (-0.14 + cw / 2 - 0.05, -0.304, 0.05),
           (-0.14 + cw / 2 - 0.05, -0.304, 0.3), (-0.14 - cw / 2 + 0.05, -0.304, 0.3))
    return p.done()


# ------------------------------------------------------------------------------------------------ the window's drapes
def drapes(B, x, y, yaw, w, z_rod, z_hem, mat="CT_PlasterRed", open_=0.55, tie=0.5, pleat=0.12, over=0.22,
           tie_mat="CT_Brass", rod_mat="CT_Brass", pelmet=WOOD, depth=1.0, frame=None, solid=False):
    """[wall] Soft drapes on a rod (after _homes2kit.soft_curtains, which hangs them to the floor): each drape a wave of
    round pleats (four facets a pleat, deeper toward the hem), its inner edge sweeping from the rod to a tie-back at
    `tie` of the drop and opening again to a hem at z_hem; finials on the rod; a wooden pelmet board over it.
    Two-sided (3 mm apart). (x, y) = the wall point under the window's middle, yaw = the way the wall faces.
    frame=(zc, fw, fh): also the window's frame, bars and sill round a picture fw x fh centred at zc (one piece)."""
    p = kit._P(B, x, y, 0.0, yaw, "sea_window")
    p.kind = "wall"
    if frame:
        window_frame(B, x, y, yaw, *frame, p=p)
    h = z_rod
    p.rod(rod_mat, (-w / 2 - over, -0.1, h), (w / 2 + over, -0.1, h), 0.022, 6)
    for s in (-1, 1):
        p.cyl(rod_mat, s * (w / 2 + over + 0.01), -0.1, h - 0.028, h + 0.028, 0.028, 6, bottom=True)
        p.rod(rod_mat, (s * (w / 2 + over - 0.06), -0.1, h), (s * (w / 2 + over - 0.06), -0.004, h + 0.02), 0.012, 3)
    if pelmet:
        p.box(pelmet, -w / 2 - over - 0.05, w / 2 + over + 0.05, -0.16, -0.004, h + 0.04, h + 0.16, f="yxXZz")
    drop = h - z_hem
    dw = w * (1 - open_) / 2 + 0.12
    zt = z_hem + drop * tie
    seg = 4
    n = max(3, int(round(dw / pleat)))
    cols = n * seg
    rows = [(h - 0.03, h - 0.03, 1.0, 0.02 * depth),
            (zt + (h - zt) * 0.5, zt + (h - zt) * 0.5, 0.74, 0.032 * depth),
            (zt, zt, 0.38, 0.04 * depth),
            (z_hem + (zt - z_hem) * 0.45, z_hem + (zt - z_hem) * 0.5, 0.7, 0.045 * depth),
            (z_hem, z_hem + min(0.1, drop * 0.06), 0.86, 0.05 * depth)]
    for s in (-1, 1):
        x_out = s * (w / 2 + over - 0.02)
        rr = []
        for zo, zi, share, amp in rows:
            row = []
            for k in range(cols + 1):
                t = k / cols
                xx = x_out - s * dw * share * t
                zz = zo + (zi - zo) * t * t
                yy = -0.1 - amp * (0.5 - 0.5 * math.cos(2 * math.pi * k / seg)) - 0.008 * t * depth
                row.append((xx, yy, zz))
            rr.append(row if s < 0 else row[::-1])
        for upr, lo in zip(rr, rr[1:]):
            for k in range(cols):
                q = [lo[k], lo[k + 1], upr[k + 1], upr[k]]
                p.face(mat, q)
                p.face(mat, [(a, b + 0.003, c) for a, b, c in q][::-1])
        tr = rr[2]
        xa, xb = min(v[0] for v in tr), max(v[0] for v in tr)
        p.box(tie_mat, xa - 0.015, xb + 0.015, -0.1 - rows[2][3] - 0.02, -0.088, zt - 0.022, zt + 0.022, f="xXyYZz")
        p.box(tie_mat, x_out - 0.02, x_out + 0.02, -0.088, -0.002, zt - 0.015, zt + 0.015, f="xXyZz")
    return p.done(solid=solid)


def window_frame(B, x, y, yaw, zc, w, h, sill=WOODL, frame="CT_FrameWhite", p=None):
    """[wall] The painted frame, glazing bars and sill round the map (sea_window without its cafe curtains); into the
    piece p when given."""
    own = p is None
    if own:
        p = kit._P(B, x, y, 0.0, yaw, "sea_window")
        p.kind = "wall"
    fw, fd = 0.05, 0.035
    z0, z1, x0, x1 = zc - h / 2 - fw, zc + h / 2 + fw, -w / 2 - fw, w / 2 + fw
    for (a, b, c, d) in ((x0, x1, z1 - fw, z1), (x0, x0 + fw, z0, z1 - fw), (x1 - fw, x1, z0, z1 - fw)):
        p.box(frame, a, b, -fd, -0.004, c, d, f="yxXZz")
    p.box(frame, -w / 2, w / 2, -fd * 0.6, -0.004, zc - 0.008, zc + 0.008, f="yZz")
    p.box(frame, -0.008, 0.008, -fd * 0.6, -0.004, z0 + fw, z1 - fw, f="yxX")
    p.bev(sill, x0 - 0.07, x1 + 0.07, -0.14, -0.002, z0 - 0.035, z0, 0.006)
    p.box(sill, x0 - 0.03, x1 + 0.03, -0.03, -0.002, z0 - 0.09, z0 - 0.035, f="yxXz")         # the apron under it
    return p.done() if own else None


# ------------------------------------------------------------------------------------------------ light
def abazhur(B, x, y, ceiling, drop=0.62, mat="CT_PlasterRed", fringe="CT_PlasterYellow", r=0.34, light=True, lumens=320,
            colour="#FFB877", radius=5.0, kind="public", lining="CT_Opal", bulb="CT_Opal"):
    """[ceiling] The silk lampshade over the middle of the room («абажур»): a bell on a cord, its lining glowing
    (CT_Opal), a fringe round the hem, a plaster rose on the ceiling. light=True: its real lamp (B.lamp).
    lining / bulb: CT_Opal glows always (Emissive 3 in Unreal, switched or not); a plain material instead is lit only
    by the lamp inside the bell, so a lamp on a switch (the hero's room) reads as off when it is off."""
    p = kit._P(B, x, y, ceiling, 0.0, "abazhur")
    p.kind = "ceiling"
    zb = -drop
    p.rod(STEEL, (0, 0, -0.03), (0, 0, zb + 0.34), 0.01, 3)
    prof = [(r * 0.3, zb + 0.34), (r * 0.42, zb + 0.31), (r * 0.62, zb + 0.23), (r * 0.86, zb + 0.13), (r, zb + 0.05),
            (r * 1.03, zb)]
    p.lathe(mat, 0, 0, prof, 12, top=True, a0=0.0)
    p.lathe(lining, 0, 0, [(q[0] - 0.008, q[1]) for q in prof[::-1]], 12, top=False, a0=0.0)
    p.lathe(fringe, 0, 0, [(r * 1.03 + 0.004, zb + 0.004), (r * 1.05, zb - 0.055)], 12, top=False, a0=0.0)
    p.lathe(fringe, 0, 0, [(r * 1.05 - 0.006, zb - 0.055), (r * 1.03 - 0.002, zb + 0.004)], 12, top=False, a0=0.0)
    p.lathe(bulb, 0, 0, [(0.0, zb + 0.07), (0.05, zb + 0.11), (0.04, zb + 0.17), (0.0, zb + 0.19)], 6, top=False)
    out = p.done(pin=(-r, r, -r, r, zb - 0.08, 0.0))
    q = kit._P(B, x, y, ceiling, 0.0, "ceiling_rose")
    q.kind = "ceiling"
    rr = 0.2
    q.lathe("CT_Paper", 0, 0, [(rr, -0.004), (rr * 0.98, -0.014), (rr * 0.8, -0.02), (rr * 0.72, -0.03), (rr * 0.45, -0.034),
                               (rr * 0.3, -0.046), (0.0, -0.05)], 12, top=False)
    q.done()
    if light:
        B.lamp((x, y, ceiling - drop + 0.12), lumens=lumens, colour=colour, kind=kind, radius=radius, fixture=False)
    return out


# ------------------------------------------------------------------------------------------------ the wall of his things
def upper_shelves(B, x, y, yaw, w=1.3, d=0.26, z0=1.26, tops=(1.7, 2.06), seed=3, solid=False):
    """[wall] The open shelves carried up the wall: two uprights from the unit's top (z0) to the last board and two
    boards (tops), the lower one full of his books and records, the top one with a fibre suitcase, a tin box and a
    rolled chart. (x, y) = the wall point under the middle; yaw as the unit's (the front looks into the room)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, 0.0, yaw, "upper_shelves")
    p.kind = "wall"
    t = 0.025
    top = tops[-1]
    for s in (-1, 1):
        a, b = sorted((s * (w / 2 - t), s * w / 2))
        p.box(WOOD, a, b, -d, 0.0, z0, top, f="xXyZ")
    p.box(WOODL, -w / 2 + t, w / 2 - t, -0.012, -0.002, tops[0], top, f="y")
    for z in tops:
        p.bev(WOOD, -w / 2 - (0.02 if z == top else 0.0), w / 2 + (0.02 if z == top else 0.0), -d - 0.01, 0.0, z - t, z, 0.005,
              bottom=True)
    # the books: a long run of spines from the left, a gap with records leaning, a few lying flat
    zs = tops[0]
    u = -w / 2 + t + 0.01
    end = 0.12
    k = 0
    cols = ("CT_PlasterRed", "CT_ShipNavy", "CT_PlasterGreen", "CT_Leather", "CT_PlasterBlue", "CT_PlasterYellow", WOOD)
    while u < end:
        bw = rnd.uniform(0.024, 0.045)
        bh = rnd.uniform(0.19, 0.27)
        dd = rnd.uniform(0.15, 0.2)
        p.box(rnd.choice(cols), u, u + bw, -dd - 0.02, -0.02, zs, zs + bh, f="xXyZ")
        p.card_front("spine_%02d" % rnd.randrange(40), u + 0.002, u + bw - 0.002, zs + 0.008, zs + bh - 0.008, -dd - 0.0205)
        u += bw + 0.002
        k += 1
    # a bookend (a brass anchor plate) and three records leaning right
    p.box(BRASS, u + 0.004, u + 0.012, -0.17, -0.03, zs, zs + 0.16, f="xXyZ")
    sx = u + 0.03
    for j, c in enumerate(("sleeve_3", "sleeve_5", "sleeve_7")):
        a = sx + j * 0.025
        p.card(c, (a, -0.05 - 0.31, zs), (a, -0.05, zs), (a + 0.09, -0.05, zs + 0.29), (a + 0.09, -0.05 - 0.31, zs + 0.29))
    # books lying flat at the right end, a little brass ship's bell on them
    xb = w / 2 - t - 0.2
    zz = zs
    for j in range(3):
        bh = rnd.uniform(0.03, 0.045)
        p.box(rnd.choice(cols), xb - 0.01 * j, xb + 0.17 - 0.01 * j, -0.21, -0.03, zz, zz + bh, f="xXyZ")
        zz += bh
    p.lathe(BRASS, xb + 0.08, -0.12, [(0.045, zz), (0.04, zz + 0.03), (0.028, zz + 0.07), (0.012, zz + 0.085), (0.0, zz + 0.09)],
            8, top=False)
    # the top board: a fibre suitcase, a tin box, a rolled chart
    zt = top
    p.bev("CT_PlasterBlue", -w / 2 + 0.06, -w / 2 + 0.6, -0.24, -0.03, zt, zt + 0.17, 0.012)
    p.box(BRASS, -w / 2 + 0.2, -w / 2 + 0.24, -0.245, -0.24, zt + 0.12, zt + 0.15, f="y")
    p.box(BRASS, -w / 2 + 0.42, -w / 2 + 0.46, -0.245, -0.24, zt + 0.12, zt + 0.15, f="y")
    p.box(WOODL, -w / 2 + 0.06, -w / 2 + 0.6, -0.245, -0.24, zt + 0.07, zt + 0.085, f="y")
    p.bev("CT_SteelRed", -0.02, 0.2, -0.2, -0.05, zt, zt + 0.1, 0.008)
    p.rod("CT_Paper", (0.28, -0.13, zt + 0.035), (0.58, -0.1, zt + 0.035), 0.07, 6, caps=True)
    return p.done(pin=(-w / 2 - 0.02, w / 2 + 0.02, -d - 0.01, 0.0, z0, top + 0.2))


# ------------------------------------------------------------------------------------------------ small life
def guitar(B, x, y, yaw=0.0, lean=14.0, solid=False):
    """[wall] An acoustic guitar standing on the floor, leaning back against the wall (x, y = the wall point it leans
    on, yaw = the way the wall faces): a figure-eight body (spruce top, dark sides and back), the sound hole, the bridge,
    the neck and the head. ~150 tris."""
    p = kit._P(B, x, y, 0.0, yaw, "guitar")
    p.kind = "wall"
    L = 1.0
    ca, sa = math.cos(math.radians(lean)), math.sin(math.radians(lean))
    foot = -(L * sa + 0.06)                  # the bottom stands this far out from the wall

    def A(u, t, n=0.0):
        """u across, t along the guitar from its bottom (0..L), n out of its top face."""
        return (u, foot + t * sa - n * ca, t * ca + n * sa + 0.01)
    prof = [(0.0, 0.1), (0.03, 0.155), (0.1, 0.18), (0.18, 0.165), (0.26, 0.115), (0.3, 0.11), (0.36, 0.135),
            (0.42, 0.13), (0.47, 0.09), (0.5, 0.05)]
    th = 0.09
    for (ta, wa), (tb, wb) in zip(prof, prof[1:]):
        p.face("CT_WoodLight", [A(-wa, ta, 0.0), A(wa, ta, 0.0), A(wb, tb, 0.0), A(-wb, tb, 0.0)][::-1])
        p.face(WOOD, [A(-wa, ta, -th), A(-wb, tb, -th), A(wb, tb, -th), A(wa, ta, -th)][::-1])
        for sg in (-1, 1):
            q = [A(sg * wa, ta, 0.0), A(sg * wa, ta, -th), A(sg * wb, tb, -th), A(sg * wb, tb, 0.0)]
            p.face(WOOD, q if sg < 0 else q[::-1])
    p.face(WOOD, [A(-0.1, 0.0, 0.0), A(-0.1, 0.0, -th), A(0.1, 0.0, -th), A(0.1, 0.0, 0.0)])
    # the sound hole with its ring, the bridge
    hole = [A(0.055 * math.cos(2 * math.pi * k / 8), 0.32 + 0.055 * math.sin(2 * math.pi * k / 8), 0.003) for k in range(8)]
    p.face("CT_ConcreteDark", hole[::-1])
    p.face(WOOD, [A(-0.07, 0.1, 0.004), A(0.07, 0.1, 0.004), A(0.07, 0.125, 0.004), A(-0.07, 0.125, 0.004)][::-1])
    # the neck, the head with its pegs
    p.rod(WOOD, A(0.0, 0.48, -0.02), A(0.0, 0.88, -0.02), 0.05, 4)
    p.face("CT_Lacquer", [A(-0.025, 0.48, 0.006), A(0.025, 0.48, 0.006), A(0.022, 0.88, 0.006), A(-0.022, 0.88, 0.006)][::-1])
    p.rod("CT_Lacquer", A(0.0, 0.88, -0.02), A(0.0, 1.0, -0.025), 0.07, 4)
    for t in (0.91, 0.95):
        p.rod(BRASS, A(-0.05, t, -0.02), A(0.05, t, -0.02), 0.012, 3)
    # strings: three pale lines (six read as three at any distance)
    for u in (-0.012, 0.0, 0.012):
        p.face("CT_Aluminium", [A(u - 0.0015, 0.115, 0.01), A(u + 0.0015, 0.115, 0.01), A(u + 0.0015, 0.88, 0.01),
                                A(u - 0.0015, 0.88, 0.01)][::-1])
    return p.done(footprint=(-0.18, 0.18, foot - 0.1, 0.0))


def alarm_clock(B, x, y, z, yaw=0.0, mat="CT_SteelRed", solid=False):
    """[prop] A twin-bell wind-up alarm clock (face toward -y)."""
    p = kit._P(B, x, y, z, yaw, "alarm_clock")
    p.kind = "prop"
    for s in (-1, 1):
        p.rod(STEEL, (s * 0.03, 0.0, 0.0), (s * 0.02, 0.0, 0.02), 0.008, 3)
    p.rod(mat, (0.0, 0.0, 0.065), (0.0, 0.03, 0.065), 0.1, 8, caps=True)
    p.card("clock_1", (-0.038, -0.002, 0.027), (0.038, -0.002, 0.027), (0.038, -0.002, 0.103), (-0.038, -0.002, 0.103))
    for s in (-1, 1):
        p.lathe(BRASS, s * 0.03, 0.015, [(0.022, 0.11), (0.018, 0.125), (0.0, 0.13)], 6, top=False)
    return p.done()


def water_glass(B, x, y, z, yaw=0.0, solid=False):
    p = kit._P(B, x, y, z, yaw, "glass")
    p.kind = "prop"
    p.lathe("CT_Aluminium", 0, 0, [(0.028, 0.0), (0.033, 0.11)], 6, top=False)
    p.lathe("CT_Tile", 0, 0, [(0.031, 0.08), (0.0, 0.08)], 6, top=False)
    return p.done()


def desk_things(B, x, y, z, yaw=0.0, solid=False):
    """[prop] What lies on his desk: an exercise book open with a letter half-written on it, a pencil, a jar of pens and
    brushes (at local (0.24, 0.08))."""
    p = kit._P(B, x, y, z, yaw, "desk_things")
    p.kind = "prop"
    p.box("CT_PlasterBlue", -0.17, 0.17, -0.12, 0.12, 0.0, 0.006, f="xXyYZ")
    p.card("paper_letter", (-0.15, -0.105, 0.0075), (-0.005, -0.105, 0.0075), (-0.005, 0.105, 0.0075), (-0.15, 0.105, 0.0075))
    p.card("paper_typed", (0.005, -0.105, 0.0075), (0.15, -0.105, 0.0075), (0.15, 0.105, 0.0075), (0.005, 0.105, 0.0075))
    p.rod("CT_PlasterYellow", (0.02, -0.1, 0.012), (0.15, 0.0, 0.012), 0.008, 6)
    p.lathe("CT_Lacquer", 0.24, 0.08, [(0.035, 0.0), (0.035, 0.1)], 6, top=False, bottom=False)
    for k, (dx, dy, mat) in enumerate(((-0.01, 0.0, "CT_SteelRed"), (0.012, 0.008, "CT_ShipNavy"), (0.0, -0.012, "CT_PlasterYellow"))):
        p.rod(mat, (0.24 + dx * 0.5, 0.08 + dy * 0.5, 0.02), (0.24 + dx * 3, 0.08 + dy * 3, 0.17), 0.008, 3)
    return p.done()


def veg_crate(B, x, y, z=0.0, yaw=0.0, seed=2, solid=False):
    """[prop] A slatted crate of potatoes and onions under the cooking table (0.4 x 0.3 x 0.2)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "veg_crate")
    p.kind = "prop"
    w, d, h = 0.4, 0.3, 0.2
    for s in (-1, 1):
        a, b = sorted((s * (w / 2 - 0.014), s * w / 2))
        p.box(WOODL, a, b, -d / 2, d / 2, 0.0, h, f="xXZ")
    for zz in (0.02, 0.11):
        for yy, f in ((-d / 2, "yZz"), (d / 2 - 0.012, "YZz")):
            p.box(WOODL, -w / 2 + 0.014, w / 2 - 0.014, yy, yy + 0.012, zz, zz + 0.07, f=f)
    for k in range(9):
        cx, cy = rnd.uniform(-0.15, 0.15), rnd.uniform(-0.1, 0.1)
        r = rnd.uniform(0.03, 0.04)
        mat = ("CT_PlasterYellow", "CT_Leather", "CT_PlasterYellow")[k % 3]
        zb = h - 0.05 + rnd.uniform(-0.01, 0.01)
        p.lathe(mat, cx, cy, [(r * 0.6, zb), (r, zb + r * 0.6), (r * 0.5, zb + r * 1.3), (0.0, zb + r * 1.5)], 5, top=False,
                a0=rnd.uniform(0, 1))
    return p.done()
