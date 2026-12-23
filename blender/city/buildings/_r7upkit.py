"""Private pieces of the round-7 look pass over unite_block (the inner shopping street: every shop front in its own
trade's colours, floor zones, blade signs, light pools at the doors, wear at the counters and the post window) and
pilotis_curve_slab (Lev Markovich Okada's studio 1-01, the caretaker Toivo Asanov's room, the residents' common room):
each room told by who uses it through wall coverings, floors, textiles, light and wear. Copied from the round-6 kit
(_homes6kit: wall finishes, wallpaper from atlas cells, herringbone, boards, quarry tiles, stains, relamp, reline)
so this branch merges on its own; never import another private kit. Everything goes into B.detail with materials the
building's detail already carries (no new draw calls); kit pieces follow interior_kit's conventions (kit._P: (x, y) =
middle of the footprint on the floor z, yaw 0 faces -y). Only existing CT_* materials and atlas cells.

    import _r7upkit as r7
    r7.wall_finish(B.detail, r7.Fr(), a, b, z0, z1, lower="CT_PlasterBlue", upper="fabric_1", dado=0.9)
"""
import math
import random

import interior_kit as kit

STEEL, BRASS, WOOD, WOODL = "CT_Steel", "CT_Brass", "CT_Wood", "CT_WoodLight"



# ------------------------------------------------------------------------------------------------ helpers
def _ft(m, mat, pts, want):
    """A face turned so that its normal points along `want` (any winding given)."""
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    ar = 0.0
    for k in range(1, len(pts) - 1):            # a sliver left by a clip: no face (the lint calls it degenerate)
        p_, q_ = pts[k], pts[k + 1]
        u_ = (p_[0] - a[0], p_[1] - a[1], p_[2] - a[2])
        v_ = (q_[0] - a[0], q_[1] - a[1], q_[2] - a[2])
        ar += math.sqrt((u_[1] * v_[2] - u_[2] * v_[1]) ** 2 + (u_[2] * v_[0] - u_[0] * v_[2]) ** 2 + (u_[0] * v_[1] - u_[1] * v_[0]) ** 2) / 2
    if ar < 2e-5:
        return
    if n[0] * want[0] + n[1] * want[1] + n[2] * want[2] < 0:
        pts = pts[::-1]
    m.face(mat, list(pts))


def two_sided(m, mat, pts, gap=0.003):
    """A thin card seen from both sides: the face and its reverse 3 mm behind it (two coincident faces with opposite
    normals flicker and render black). m: a Mesh or a kit piece (anything with .face)."""
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    ln = math.sqrt(n[0] ** 2 + n[1] ** 2 + n[2] ** 2) or 1.0
    off = (n[0] / ln * gap, n[1] / ln * gap, n[2] / ln * gap)
    m.face(mat, list(pts))
    m.face(mat, [(q[0] - off[0], q[1] - off[1], q[2] - off[2]) for q in pts][::-1])


def clock_only(B, x, y, z=0.0, yaw=0.0, **kw):
    """kit.wall_clock as decor only: the kit gives every wall clock a readable thing (kit_clock_<n>); a clock added in a
    looks-only pass drops it, so no new thing comes with it."""
    n0 = len(B.things)
    r = kit.wall_clock(B, x, y, z, yaw, **kw)
    del B.things[n0:]
    return r


def no_things(fn, B, *a, **kw):
    """Call a kit piece that declares B.things by itself and drop them (a looks-only pass keeps the thing set)."""
    n0 = len(B.things)
    r = fn(B, *a, **kw)
    del B.things[n0:]
    return r


def skirting(m, pts, z, h=0.09, d=0.018, mat=WOOD, closed=False):
    """A wooden skirting board along the wall faces through floor points pts (the room on the LEFT of each segment,
    seen from above), from the floor z up h, standing d out of the wall. Straight into mesh m: 2 faces a segment
    (front and top), the ends open into the walls."""
    seq = list(pts) + ([pts[0]] if closed else [])
    for a, b in zip(seq, seq[1:]):
        L = math.dist(a, b)
        if L < 0.05:
            continue
        ex, ey = (b[0] - a[0]) / L, (b[1] - a[1]) / L
        nx, ny = -ey, ex
        P = lambda s, dd, zz: (a[0] + ex * s + nx * dd, a[1] + ey * s + ny * dd, zz)
        _ft(m, mat, [P(0, d, z), P(L, d, z), P(L, d, z + h), P(0, d, z + h)], (nx, ny, 0.0))
        _ft(m, mat, [P(0, 0.0, z + h), P(L, 0.0, z + h), P(L, d, z + h), P(0, d, z + h)], (0.0, 0.0, 1.0))


# ------------------------------------------------------------------------------------------------ door and hall


def throw(B, x, y, z, yaw=0.0, w=0.95, d=0.5, drop=0.22, mat="CT_PlasterRed", stripe="CT_PlasterYellow", solid=False):
    """[prop] A folded woollen blanket laid across the foot of a bed (or a sofa's arm): (x, y, z) = the middle of its
    top on the mattress, w across, d deep, falling `drop` over both sides along x. Two stripes."""
    p = kit._P(B, x, y, z, yaw, "throw")
    p.kind = "hung"                    # draped: its sides hang free beside the mattress
    t = 0.035
    hw, hd = w / 2, d / 2
    p.cushion(mat, -hw, hw, -hd, hd, -0.004, t, 0.008)
    for s in (-1, 1):
        x0, x1 = (hw + 0.004, hw + 0.03) if s > 0 else (-hw - 0.03, -hw - 0.004)
        p.box(mat, x0, x1, -hd, hd, -drop, t * 0.6, f=("XyYz" if s > 0 else "xyYz"))
    for v in (-hd * 0.55, hd * 0.45):
        p.box(stripe, -hw + 0.01, hw - 0.01, v, v + 0.05, t - 0.003, t + 0.003, f="Z")
    return p.done()


def cushion_pair(B, x, y, z, yaw=0.0, gap=0.9, mats=("CT_PlasterYellow", "CT_PlasterBlue"), solid=False):
    """[prop] Two square cushions leaning on a sofa's back at its two ends: (x, y, z) = the middle of the seat at the
    back edge, the cushions gap m apart, leaning toward -y."""
    p = kit._P(B, x, y, z, yaw, "cushions")
    p.kind = "prop"
    for k, s in enumerate((-1, 1)):
        u = s * gap / 2
        p.hexa(mats[k % len(mats)], [(u - 0.2, -0.13, 0.0), (u + 0.2, -0.13, 0.0), (u + 0.2, 0.0, 0.0), (u - 0.2, 0.0, 0.0)],
               [(u - 0.19, 0.0, 0.36), (u + 0.19, 0.0, 0.36), (u + 0.19, 0.1, 0.36), (u - 0.19, 0.1, 0.36)])
    return p.done()


def doily(B, x, y, z, yaw=0.0, r=0.17, solid=False):
    """[prop] A crocheted lace doily (white, scalloped edge) under a radio, a vase, a TV."""
    p = kit._P(B, x, y, z, yaw, "doily")
    p.kind = "prop"
    n = 16
    pts = []
    for k in range(n):
        a = 2 * math.pi * k / n
        rr = r * (1.0 if k % 2 == 0 else 0.86)
        pts.append((rr * math.cos(a), rr * math.sin(a), 0.003))
    p.face("CT_TileWhite", pts)
    p.face("CT_Paper", [(q[0] * 0.55, q[1] * 0.55, 0.0045) for q in pts[::2]])
    return p.done()


def photo_wall(B, x, y, z=0.0, yaw=0.0, zc=1.65, n=5, seed=0, w=0.9, solid=False):
    """[wall] A cluster of family photos on the wall (n frames, 0.12..0.3 m, wood, brass and black frames, sepia and
    grey prints with a figure: a head on shoulders), grouped round (x, zc) within w."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "photo_wall")
    p.kind = "wall"
    slots = [(-0.3, 0.12), (0.0, 0.18), (0.28, 0.1), (-0.18, -0.16), (0.14, -0.14), (0.38, -0.12), (-0.4, -0.1)]
    for k in range(min(n, len(slots))):
        su, sz = slots[k]
        u, zz = su * w / 0.9, zc + sz
        fw = rnd.choice((0.14, 0.18, 0.22, 0.26))
        fh = fw * rnd.choice((1.25, 0.8, 1.3))
        frame = rnd.choice((WOOD, "CT_Brass", "CT_ConcreteDark", WOOD))
        p.box(frame, u - fw / 2, u + fw / 2, -0.018, 0.0, zz - fh / 2, zz + fh / 2, f="xXyZz")
        m = 0.022
        p.box("CT_Paper", u - fw / 2 + m, u + fw / 2 - m, -0.021, -0.018, zz - fh / 2 + m, zz + fh / 2 - m, f="y")
        pr = rnd.choice(("CT_PlasterGrey", "CT_PlasterYellow", "CT_PlasterGrey", "CT_ShipCream"))
        m2 = m + 0.014
        p.box(pr, u - fw / 2 + m2, u + fw / 2 - m2, -0.024, -0.021, zz - fh / 2 + m2, zz + fh / 2 - m2, f="y")
        # a figure: shoulders and a head (one or two people)
        k2 = 2 if fw > 0.2 and rnd.random() < 0.6 else 1
        for j in range(k2):
            cu = u + (0 if k2 == 1 else (j - 0.5) * fw * 0.34)
            sw = (fw - 2 * m2) * (0.36 if k2 == 1 else 0.22)
            zb = zz - fh / 2 + m2
            p.face("CT_ConcreteDark", [(cu - sw, -0.0255, zb), (cu + sw, -0.0255, zb), (cu + sw * 0.6, -0.0255, zb + fh * 0.22),
                                       (cu - sw * 0.6, -0.0255, zb + fh * 0.22)])
            hr = sw * 0.45
            hz = zb + fh * 0.22 + hr * 1.1
            p.face("CT_ConcreteDark", [(cu + hr * math.cos(2 * math.pi * i / 6), -0.0255, hz + hr * 1.2 * math.sin(2 * math.pi * i / 6))
                                       for i in range(6)])
    return p.done()


def photo_card(B, x, y, z, yaw=0.0, cell=None, mat="CT_Wood", solid=False):
    """[prop] A small framed photo standing on a desk, a strut at the back (a grey print or an atlas cell)."""
    p = kit._P(B, x, y, z, yaw, "photo_card")
    p.kind = "prop"
    t = math.radians(12)
    hh = 0.17
    top = (0.0, hh * math.sin(t), hh * math.cos(t))
    p.hexa(mat, [(-0.07, -0.008, 0.0), (0.07, -0.008, 0.0), (0.07, 0.008, 0.0), (-0.07, 0.008, 0.0)],
           [(-0.07, top[1] - 0.008, top[2]), (0.07, top[1] - 0.008, top[2]), (0.07, top[1] + 0.008, top[2]),
            (-0.07, top[1] + 0.008, top[2])])
    q = [(-0.055, -0.0095, 0.015), (0.055, -0.0095, 0.015), (0.055, top[1] - 0.0095 - 0.003, top[2] - 0.015),
         (-0.055, top[1] - 0.0095 - 0.003, top[2] - 0.015)]
    if cell:
        p.card(cell, *q)
    else:
        p.face("CT_PlasterGrey", q)
    p.rod(mat, (0.0, 0.01, 0.12), (0.0, 0.07, 0.0), 0.01, 3)
    return p.done()


def pot_plant(B, x, y, z=0.0, yaw=0.0, pot="CT_PlasterRed", kind="tuft", seed=0, solid=False):
    """[prop] A small pot (0.14 m) on a sill or a shelf: kind tuft (a few blades) | cactus | flower | geranium."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "pot_plant")
    p.kind = "prop"
    p.lathe(pot, 0, 0, [(0.045, 0.0), (0.065, 0.11), (0.07, 0.12)], 6, top=False)
    p.lathe("CT_Wood", 0, 0, [(0.066, 0.105), (0.0, 0.108)], 6, top=False)
    if kind == "cactus":
        p.lathe("CT_PlasterGreen", 0, 0, [(0.04, 0.1), (0.045, 0.2), (0.03, 0.27), (0.0, 0.29)], 6, top=False)
        p.rod("CT_PlasterGreen", (0.03, 0, 0.18), (0.08, 0, 0.24), 0.03, 4)
    elif kind == "geranium":
        for k in range(5):
            a = 2 * math.pi * k / 5 + rnd.uniform(-0.3, 0.3)
            cx, cy = 0.07 * math.cos(a), 0.07 * math.sin(a)
            p.lathe("CT_Leaf", cx, cy, [(0.0, 0.14), (0.06, 0.17), (0.0, 0.19)], 5, top=False)
        for k in range(3):
            a = 2 * math.pi * k / 3 + 0.5
            cx, cy = 0.04 * math.cos(a), 0.04 * math.sin(a)
            p.rod("CT_Leaf", (cx * 0.3, cy * 0.3, 0.12), (cx, cy, 0.26), 0.008, 3)
            p.lathe("CT_PlasterRed", cx, cy, [(0.0, 0.24), (0.035, 0.26), (0.03, 0.29), (0.0, 0.3)], 5, top=False)
    else:
        for k in range(6):
            a = 2 * math.pi * k / 6 + rnd.uniform(-0.3, 0.3)
            h = rnd.uniform(0.18, 0.3)
            tip = (0.1 * math.cos(a), 0.1 * math.sin(a), 0.1 + h)
            base = [(0.02 * math.cos(a + 1.6), 0.02 * math.sin(a + 1.6), 0.1),
                    (0.02 * math.cos(a - 1.6), 0.02 * math.sin(a - 1.6), 0.1), tip]
            two_sided(p, "CT_Leaf", base)
        if kind == "flower":
            for k in range(3):
                a = 2 * math.pi * k / 3 + 0.4
                p.lathe(rnd.choice(("CT_PlasterRed", "CT_PlasterPink", "CT_PlasterYellow")), 0.05 * math.cos(a),
                        0.05 * math.sin(a), [(0.0, 0.3), (0.03, 0.32), (0.0, 0.34)], 4, top=False)
    return p.done(footprint=(-0.07, 0.07, -0.07, 0.07))


def cardigan(B, x, y, z, yaw=0.0, mat="CT_PlasterGreen", w=0.4, hang=0.32, solid=False):
    """[prop] A knitted cardigan hung over a chair back or a rail: (x, y, z) = the top edge of the back (z its
    height), the cloth falling `hang` m both sides, two sleeves dangling at the front."""
    p = kit._P(B, x, y, z, yaw, "cardigan")
    p.kind = "hung"
    t = 0.03
    p.box(mat, -w / 2, w / 2, -t - 0.02, -0.02, -hang, 0.01)
    p.box(mat, -w / 2, w / 2, 0.02, 0.02 + t, -hang * 0.8, 0.01)
    p.box(mat, -w / 2, w / 2, -0.02 - t, 0.02 + t, 0.0, 0.025, f="xXyYZ")
    for s in (-1, 1):
        p.rod(mat, (s * (w / 2 - 0.04), -0.05, -0.02), (s * (w / 2 - 0.02), -0.08, -hang - 0.12), 0.05, 4)
    return p.done()


def knitting(B, x, y, z, yaw=0.0, mat="CT_PlasterRed", solid=False):
    """[prop] A ball of wool with a half-knitted piece on two needles, left on a table or a seat."""
    p = kit._P(B, x, y, z, yaw, "knitting")
    p.kind = "prop"
    p.lathe(mat, 0.12, 0.0, [(0.0, 0.0), (0.05, 0.02), (0.05, 0.06), (0.0, 0.08)], 6, top=False)
    p.box(mat, -0.12, 0.05, -0.07, 0.05, 0.0, 0.015)
    p.rod("CT_Aluminium", (-0.15, -0.02, 0.012), (0.12, 0.03, 0.03), 0.006, 3)
    p.rod("CT_Aluminium", (-0.14, 0.04, 0.012), (0.1, -0.06, 0.025), 0.006, 3)
    return p.done()


def ceiling_airer(B, xs, y0, y1, z, ceiling, seed=0, maxh=0.9):
    """A laundry's ceiling airer: two steel crossbars along x (at y0 and y1) hung on rods from the ceiling, a washing line
    along y at every x of xs, washing pegged on them (laundry_line). Straight into B.detail (hung over people's heads:
    keep z - maxh over 1.9 m)."""
    m = B.detail
    x0, x1 = min(xs) - 0.12, max(xs) + 0.12
    for yy in (y0, y1):
        for (a, b) in (((x0, yy, z), (x1, yy, z)),):
            _rod_w(m, STEEL, a, b, 0.03)
        for xx in (x0 + 0.05, x1 - 0.05):
            _rod_w(m, STEEL, (xx, yy, z), (xx, yy, ceiling), 0.016)
    for k, xx in enumerate(xs):
        laundry_line(B, (xx, y0 + 0.04), (xx, y1 - 0.04), z - 0.01, items=7, seed=seed + k, maxh=maxh)


def _rod_w(m, mat, a, b, w):
    """A square bar of side w between world points a and b, into mesh m (4 sides, no caps)."""
    d = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    L = math.sqrt(d[0] ** 2 + d[1] ** 2 + d[2] ** 2) or 1.0
    t = (d[0] / L, d[1] / L, d[2] / L)
    up = (0.0, 0.0, 1.0) if abs(t[2]) < 0.9 else (1.0, 0.0, 0.0)
    u = (t[1] * up[2] - t[2] * up[1], t[2] * up[0] - t[0] * up[2], t[0] * up[1] - t[1] * up[0])
    lu = math.sqrt(sum(c * c for c in u)) or 1.0
    u = tuple(c / lu * w / 2 for c in u)
    v = (t[1] * u[2] - t[2] * u[1], t[2] * u[0] - t[0] * u[2], t[0] * u[1] - t[1] * u[0])
    corners = [(u[0] + v[0], u[1] + v[1], u[2] + v[2]), (-u[0] + v[0], -u[1] + v[1], -u[2] + v[2]),
               (-u[0] - v[0], -u[1] - v[1], -u[2] - v[2]), (u[0] - v[0], u[1] - v[1], u[2] - v[2])]
    for i in range(4):
        c0, c1 = corners[i], corners[(i + 1) % 4]
        m.face(mat, [(a[0] + c0[0], a[1] + c0[1], a[2] + c0[2]), (a[0] + c1[0], a[1] + c1[1], a[2] + c1[2]),
                     (b[0] + c1[0], b[1] + c1[1], b[2] + c1[2]), (b[0] + c0[0], b[1] + c0[1], b[2] + c0[2])])


# ================================================================================================ leap pass (2026-12-22, round 3)
# Room finishes for the open flats: painted / papered walls with a dado and a picture rail, herringbone parquet, a cream
# ceiling with a cove and a rose, a fabric «абажур» over the table, a cloth on it, a «сервант» with the good china, a china
# cabinet, a mending net on the wall. Everything goes straight into B.detail (no kit item: finishes are not furniture, the
# overlap audit must not see them) except the furniture pieces, which are kit pieces as usual. A room is addressed in a
# flat frame F (anything with .p(u, v) -> (x, y) and the unit vectors .eu, .ev of u and v in the building's plane; Fr()
# is the building's own frame). Walls are given by two floor points a -> b in that frame with the room on the LEFT.
class Fr:
    """A flat frame: origin o, u along eu, v along ev (both unit, eu x ev = +z)."""

    def __init__(self, o=(0.0, 0.0), eu=(1.0, 0.0), ev=(0.0, 1.0)):
        self.o, self.eu, self.ev = o, eu, ev

    def p(self, u, v):
        return (self.o[0] + u * self.eu[0] + v * self.ev[0], self.o[1] + u * self.eu[1] + v * self.ev[1])

    def yaw(self, fu_, fv_):
        dx = fu_ * self.eu[0] + fv_ * self.ev[0]
        dy = fu_ * self.eu[1] + fv_ * self.ev[1]
        return math.degrees(math.atan2(dx, -dy)) % 360.0


def _wall_axes(F, a, b):
    L = math.dist(a, b)
    e = ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
    n = (-e[1], e[0])
    wn = (n[0] * F.eu[0] + n[1] * F.ev[0], n[0] * F.eu[1] + n[1] * F.ev[1], 0.0)
    we = (e[0] * F.eu[0] + e[1] * F.ev[0], e[0] * F.eu[1] + e[1] * F.ev[1], 0.0)

    def P(s, d, z):
        x, y = F.p(a[0] + e[0] * s + n[0] * d, a[1] + e[1] * s + n[1] * d)
        return (x, y, z)
    return L, P, wn, we


def _free_rects(L, ha, hb, holes):
    """The parts of the band [0, L] x [ha, hb] outside the holes [(s0, s1, h0, h1)], as rectangles merged along s."""
    S = sorted({0.0, L} | {min(max(t, 0.0), L) for h in holes for t in h[:2]})
    H = sorted({ha, hb} | {min(max(t, ha), hb) for h in holes for t in h[2:]})
    out = []
    for h0, h1 in zip(H, H[1:]):
        if h1 - h0 < 1e-4:
            continue
        run = None
        for s0, s1 in zip(S, S[1:]):
            if s1 - s0 < 1e-4:
                continue
            sm, hm = (s0 + s1) / 2, (h0 + h1) / 2
            free = not any(h[0] < sm < h[1] and h[2] < hm < h[3] for h in holes)
            if free:
                run = (run[0], s1) if run else (s0, s1)
            elif run:
                out.append((run[0], run[1], h0, h1))
                run = None
        if run:
            out.append((run[0], run[1], h0, h1))
    return out


def _quad_uv(m, pts, uvs, want):
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    nn = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    if nn[0] * want[0] + nn[1] * want[1] + nn[2] * want[2] < 0:
        pts, uvs = pts[::-1], uvs[::-1]
    m.face(kit.ATLAS_SLOT, list(pts), list(uvs))


def wall_band(m, F, a, b, z0, ha, hb, fin, holes=(), off=0.002, tile=0.5):
    """Cover the wall a -> b (room on the left) from z0 + ha to z0 + hb, `off` in front of it, with paint (a CT_
    material) or a wallpaper (an atlas cell repeated every `tile` m, continuous across the wall), leaving the holes
    [(s0, s1, h0, h1)] (s along the wall from a, h over z0) open."""
    L, P, wn, we = _wall_axes(F, a, b)
    for s0, s1, h0, h1 in _free_rects(L, ha, hb, holes):
        if fin.startswith("CT_"):
            _ft(m, fin, [P(s0, off, z0 + h0), P(s1, off, z0 + h0), P(s1, off, z0 + h1), P(s0, off, z0 + h1)], wn)
            continue
        cu0, cv0, cu1, cv1 = kit._uvrect(fin)
        i0, i1 = int(math.floor(s0 / tile + 1e-6)), int(math.ceil(s1 / tile - 1e-6))
        j0, j1 = int(math.floor(h0 / tile + 1e-6)), int(math.ceil(h1 / tile - 1e-6))
        for i in range(i0, i1):
            sa, sb = max(s0, i * tile), min(s1, (i + 1) * tile)
            if sb - sa < 1e-4:
                continue
            for j in range(j0, j1):
                za, zb = max(h0, j * tile), min(h1, (j + 1) * tile)
                if zb - za < 1e-4:
                    continue
                # seen from the room, s grows to the viewer's LEFT: mirror u so the paper reads the right way round
                fa, fb = (sa - i * tile) / tile, (sb - i * tile) / tile
                ga, gb = (za - j * tile) / tile, (zb - j * tile) / tile
                U = lambda f: cu1 - (cu1 - cu0) * f
                V = lambda g: cv0 + (cv1 - cv0) * g
                _quad_uv(m, [P(sa, off, z0 + za), P(sb, off, z0 + za), P(sb, off, z0 + zb), P(sa, off, z0 + zb)],
                         [(U(fa), V(ga)), (U(fb), V(ga)), (U(fb), V(gb)), (U(fa), V(gb))], wn)


def wall_strip(m, F, a, b, z0, h, t, d, mat, holes=(), bottom=True, ends=True):
    """A moulding along the wall a -> b: from z0 + h up t, standing d out (front, top, bottom faces, end caps where it
    stops at a hole), broken by the holes."""
    L, P, wn, we = _wall_axes(F, a, b)
    for s0, s1, h0, h1 in _free_rects(L, h, h + t, holes):
        za, zb = z0 + h0, z0 + h1
        _ft(m, mat, [P(s0, d, za), P(s1, d, za), P(s1, d, zb), P(s0, d, zb)], wn)
        _ft(m, mat, [P(s0, 0.0, zb), P(s1, 0.0, zb), P(s1, d, zb), P(s0, d, zb)], (0.0, 0.0, 1.0))
        if bottom:
            _ft(m, mat, [P(s0, 0.0, za), P(s1, 0.0, za), P(s1, d, za), P(s0, d, za)], (0.0, 0.0, -1.0))
        if ends:
            for s, sg in ((s0, -1.0), (s1, 1.0)):
                if 1e-3 < s < L - 1e-3:
                    _ft(m, mat, [P(s, 0.0, za), P(s, d, za), P(s, d, zb), P(s, 0.0, zb)], (we[0] * sg, we[1] * sg, 0.0))


def wall_finish(m, F, a, b, z0, z1, holes=(), lower="CT_PlasterGreen", upper="CT_ShipCream", dado=0.9, rail=WOOD,
                prail=None, frieze="CT_Paper", skirt=WOOD, tile=0.5, frames=WOOD):
    """A whole wall dressed: paint (or wood) below the dado, paint or paper above it, a wooden dado rail, an optional
    picture rail at prail (m over z0) with the frieze above it, a skirting board, and a wooden architrave round every
    hole (doors: three sides; windows, h0 > 0.3: four, the bottom one a sill board)."""
    top = z1 - z0
    up_to = prail if prail else top
    if lower:
        wall_band(m, F, a, b, z0, 0.0, dado, lower, holes)
    if upper:
        wall_band(m, F, a, b, z0, dado, up_to, upper, holes, tile=tile)
    if prail and frieze:
        wall_band(m, F, a, b, z0, prail, top, frieze, holes)
    if rail:
        wall_strip(m, F, a, b, z0, dado - 0.02, 0.05, 0.022, rail, holes)
    if prail:
        wall_strip(m, F, a, b, z0, prail - 0.015, 0.03, 0.018, rail or WOOD, holes)
    if skirt:
        wall_strip(m, F, a, b, z0, 0.0, 0.1, 0.02, skirt, holes, bottom=False)
    if frames:
        L, P, wn, we = _wall_axes(F, a, b)
        for s0, s1, h0, h1 in holes:
            w, d = 0.07, 0.022
            sides = [(s0 - w, s0, max(h0 - (w if h0 > 0.3 else 0.0), 0.0), min(h1 + w, top)),
                     (s1, s1 + w, max(h0 - (w if h0 > 0.3 else 0.0), 0.0), min(h1 + w, top))]
            if h1 + w < top:
                sides.append((s0 - w, s1 + w, h1, h1 + w))
            for sa, sb, ha, hb in sides:
                sa, sb = max(sa, 0.0), min(sb, L)
                if sb - sa < 0.01:
                    continue
                _ft(m, frames, [P(sa, d, z0 + ha), P(sb, d, z0 + ha), P(sb, d, z0 + hb), P(sa, d, z0 + hb)], wn)
                _ft(m, frames, [P(sa, 0, z0 + hb), P(sb, 0, z0 + hb), P(sb, d, z0 + hb), P(sa, d, z0 + hb)], (0.0, 0.0, 1.0))
                for s, sg in ((sa, -1.0), (sb, 1.0)):
                    _ft(m, frames, [P(s, 0.0, z0 + ha), P(s, d, z0 + ha), P(s, d, z0 + hb), P(s, 0.0, z0 + hb)], (we[0] * sg, we[1] * sg, 0.0))
            if h0 > 0.3:             # a window: the sill board, 6 cm into the room, flush with the reveal's floor
                sa, sb = max(s0 - 0.1, 0.0), min(s1 + 0.1, L)
                _ft(m, frames, [P(sa, 0.0, z0 + h0), P(sb, 0.0, z0 + h0), P(sb, 0.07, z0 + h0), P(sa, 0.07, z0 + h0)], (0.0, 0.0, 1.0))
                _ft(m, frames, [P(sa, 0.07, z0 + h0 - 0.035), P(sb, 0.07, z0 + h0 - 0.035), P(sb, 0.07, z0 + h0), P(sa, 0.07, z0 + h0)], wn)
                _ft(m, frames, [P(sa, 0.0, z0 + h0 - 0.035), P(sb, 0.0, z0 + h0 - 0.035), P(sb, 0.07, z0 + h0 - 0.035), P(sa, 0.07, z0 + h0 - 0.035)],
                    (0.0, 0.0, -1.0))
                for s, sg in ((sa, -1.0), (sb, 1.0)):
                    _ft(m, frames, [P(s, 0.0, z0 + h0 - 0.035), P(s, 0.07, z0 + h0 - 0.035), P(s, 0.07, z0 + h0), P(s, 0.0, z0 + h0)],
                        (we[0] * sg, we[1] * sg, 0.0))


def room_walls(m, F, rect, z0, z1, holes=None, **kw):
    """wall_finish on the four walls of an axis rectangle (u0, v0, u1, v1) of frame F, room inside. holes: {side:
    [(s0, s1, h0, h1)]} with side in "S" (v0, s from u1 back to u0... no: s from u0), "E", "N", "W"; s is always
    measured from the wall's start: S runs u0 -> u1 at v0, E v0 -> v1 at u1, N u1 -> u0 at v1, W v1 -> v0 at u0.
    kw per side: pass skip="SEN.." to leave walls out."""
    u0, v0, u1, v1 = rect
    holes = holes or {}
    skip = kw.pop("skip", "")
    walls = {"S": ((u0, v0), (u1, v0)), "E": ((u1, v0), (u1, v1)), "N": ((u1, v1), (u0, v1)), "W": ((u0, v1), (u0, v0))}
    for side, (a, b) in walls.items():
        if side in skip:
            continue
        wall_finish(m, F, a, b, z0, z1, holes.get(side, ()), **kw)


def _clip_poly(poly, x0, x1, y0, y1):
    """Sutherland-Hodgman of a 2D polygon against an axis rectangle."""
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


def _clip_convex(pts, poly):
    """Clip a 2D polygon by a convex CCW polygon (Sutherland-Hodgman, half-plane by half-plane)."""
    out = list(pts)
    n = len(poly)
    for i in range(n):
        if not out:
            break
        a, b = poly[i], poly[(i + 1) % n]
        side = lambda p: (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])
        src, out = out, []
        for k in range(len(src)):
            p, q = src[k], src[(k + 1) % len(src)]
            sp, sq = side(p), side(q)
            if sp >= 0:
                out.append(p)
            if (sp >= 0) != (sq >= 0):
                t = sp / (sp - sq)
                out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
    return out


def herringbone(m, F, rect, z, bl=0.42, bw=0.084, gap=0.004, mats=(WOOD, WOOD, WOOD, WOODL), border=WOOD, bb=0.1, seed=0,
                along="v", clip=None):
    """A herringbone («ёлочка») parquet over the axis rectangle (u0, v0, u1, v1) of frame F at z: blocks bl x bw at 45
    degrees in rows along `along`, gaps showing the screed below, clipped to the rectangle less a border frieze bb wide
    of long boards. Top faces only (2 tris a block, more where clipped)."""
    rnd = random.Random(seed)
    u0, v0, u1, v1 = rect
    up = (0.0, 0.0, 1.0)

    def W(u, v):
        x, y = F.p(u, v)
        return (x, y, z)
    iu0, iv0, iu1, iv1 = u0 + bb, v0 + bb, u1 - bb, v1 - bb
    # local herringbone axes: rows run along `along`
    if along == "v":
        conv = lambda s, t: (t, s)         # s along v, t along u
        s_lo, s_hi, t_lo, t_hi = iv0, iv1, iu0, iu1
    else:
        conv = lambda s, t: (s, t)
        s_lo, s_hi, t_lo, t_hi = iu0, iu1, iv0, iv1
    r2 = math.sqrt(0.5)
    step = bw / r2                         # along the row, each block advances
    rowp = 2 * bl * r2                     # the width of one row (a V of two blocks)
    t = t_lo - rowp
    row = 0
    while t < t_hi + rowp:
        s = s_lo - bl - (row % 2) * step * 0.5
        k = 0
        while s < s_hi + bl:
            for side in (-1, 1):
                # a block leaning left (side -1) or right (+1) of the row's spine at t
                ds, dt = r2, side * r2               # its long axis
                ns, nt = -r2 * side, r2              # its short axis
                if side < 0:
                    o = (s + step * 0.5, t)
                else:
                    o = (s, t)
                g = gap / 2
                c = [(o[0] + ns * g, o[1] + nt * g), (o[0] + ds * (bl - g) + ns * g, o[1] + dt * (bl - g) + nt * g),
                     (o[0] + ds * (bl - g) + ns * (bw - g), o[1] + dt * (bl - g) + nt * (bw - g)),
                     (o[0] + ns * (bw - g), o[1] + nt * (bw - g))]
                cl = _clip_poly(c, s_lo, s_hi, t_lo, t_hi)
                if clip and len(cl) >= 3:
                    cl = [(q[1], q[0]) if along == "v" else q for q in
                          _clip_convex([(q[1], q[0]) if along == "v" else q for q in cl], clip)]
                if len(cl) >= 3:
                    mat = rnd.choice(mats)
                    pts = [W(*conv(p[0], p[1])) for p in cl]
                    _ft(m, mat, pts, up)
            s += step
            k += 1
        t += rowp
        row += 1
    # the border frieze: long boards round the field
    for (a0, a1, b0, b1) in ((u0, u1, v0, iv0), (u0, u1, iv1, v1), (u0, iu0, iv0, iv1), (iu1, u1, iv0, iv1)):
        if a1 - a0 > 1e-3 and b1 - b0 > 1e-3:
            _ft(m, border, [W(a0, b0), W(a1, b0), W(a1, b1), W(a0, b1)], up)


def floor_tiles(m, F, rect, z, cell="tile_2", tile=1.2):
    """A tiled / lino floor over the axis rectangle (u0, v0, u1, v1) of F at z: an atlas pattern cell every `tile` m."""
    u0, v0, u1, v1 = rect
    cu0, cv0, cu1, cv1 = kit._uvrect(cell)
    i = 0
    u = u0
    while u < u1 - 1e-4:
        ub = min(u1, u0 + (i + 1) * tile)
        j = 0
        v = v0
        while v < v1 - 1e-4:
            vb = min(v1, v0 + (j + 1) * tile)
            fa, fb = (u - u0 - i * tile) / tile, (ub - u0 - i * tile) / tile
            ga, gb = (v - v0 - j * tile) / tile, (vb - v0 - j * tile) / tile
            pts = [(*F.p(u, v), z), (*F.p(ub, v), z), (*F.p(ub, vb), z), (*F.p(u, vb), z)]
            uvs = [(cu0 + (cu1 - cu0) * fa, cv0 + (cv1 - cv0) * ga), (cu0 + (cu1 - cu0) * fb, cv0 + (cv1 - cv0) * ga),
                   (cu0 + (cu1 - cu0) * fb, cv0 + (cv1 - cv0) * gb), (cu0 + (cu1 - cu0) * fa, cv0 + (cv1 - cv0) * gb)]
            _quad_uv(m, pts, uvs, (0.0, 0.0, 1.0))
            v = vb
            j += 1
        u = ub
        i += 1


def ceiling_finish(m, F, rect, z, mat="CT_Paper", cove=0.12, cove_mat="CT_Paper", band=None):
    """A painted ceiling under the slab at z (4 mm lower) over the axis rectangle of F, a cove moulding round it (a
    sloped strip from the wall up to the ceiling) and optionally a coloured band (mat) 0.25 m in from the walls."""
    u0, v0, u1, v1 = rect
    down = (0.0, 0.0, -1.0)
    W = lambda u, v, zz: (*F.p(u, v), zz)
    zc = z - 0.004
    _ft(m, mat, [W(u0, v0, zc), W(u1, v0, zc), W(u1, v1, zc), W(u0, v1, zc)], down)
    if band:
        b0, b1 = 0.3, 0.36
        for (a0, a1, c0, c1) in ((u0 + b0, u1 - b0, v0 + b0, v0 + b1), (u0 + b0, u1 - b0, v1 - b1, v1 - b0),
                                 (u0 + b0, u0 + b1, v0 + b1, v1 - b1), (u1 - b1, u1 - b0, v0 + b1, v1 - b1)):
            _ft(m, band, [W(a0, c0, zc - 0.003), W(a1, c0, zc - 0.003), W(a1, c1, zc - 0.003), W(a0, c1, zc - 0.003)], down)
    if cove:
        c = cove
        e = 0.006
        sides = (((u0 + e, v0 + e), (u1 - e, v0 + e), (0, 1)), ((u1 - e, v0 + e), (u1 - e, v1 - e), (-1, 0)),
                 ((u1 - e, v1 - e), (u0 + e, v1 - e), (0, -1)), ((u0 + e, v1 - e), (u0 + e, v0 + e), (1, 0)))
        for (pa, pb, nn) in sides:
            d = (pb[0] - pa[0], pb[1] - pa[1])
            L = math.hypot(*d)
            dd = (d[0] / L, d[1] / L)
            qa = (pa[0] + nn[0] * c + dd[0] * c, pa[1] + nn[1] * c + dd[1] * c)
            qb = (pb[0] + nn[0] * c - dd[0] * c, pb[1] + nn[1] * c - dd[1] * c)
            wn = (nn[0] * F.eu[0] + nn[1] * F.ev[0], nn[0] * F.eu[1] + nn[1] * F.ev[1], -1.0)
            _ft(m, cove_mat, [W(pa[0], pa[1], zc - c), W(pb[0], pb[1], zc - c), W(qb[0], qb[1], zc - 0.002), W(qa[0], qa[1], zc - 0.002)], wn)


def ceiling_rose(B, x, y, ceiling, r=0.24, mat="CT_Paper"):
    """[ceiling] A moulded plaster rose round a lamp's hook: stepped rings and a bead."""
    p = kit._P(B, x, y, ceiling, 0.0, "ceiling_rose")
    p.kind = "ceiling"
    p.lathe(mat, 0, 0, [(r, -0.004), (r * 0.98, -0.014), (r * 0.8, -0.02), (r * 0.72, -0.032), (r * 0.45, -0.036),
                        (r * 0.3, -0.05), (0.0, -0.055)], 12, top=False)
    return p.done()


def abazhur(B, x, y, ceiling, drop=1.05, mat="CT_PlasterRed", fringe="CT_ShipCream", r=0.36, light=False, lumens=420,
            colour="#FFC48A", radius=5.0, kind="public", rose=True):
    """[ceiling] The fabric lampshade over a table («абажур»): a silk bell on a cord, its lining glowing (CT_Opal), a
    fringe round the hem, a plaster rose on the ceiling. light=True: a real lamp in the shade (B.lamp, the budget!)."""
    p = kit._P(B, x, y, ceiling, 0.0, "abazhur")
    p.kind = "ceiling"
    zb = -drop
    p.rod(STEEL, (0, 0, -0.03), (0, 0, zb + 0.4), 0.01, 3)
    prof = [(r * 0.33, zb + 0.4), (r * 0.42, zb + 0.36), (r * 0.62, zb + 0.27), (r * 0.86, zb + 0.15), (r, zb + 0.06), (r * 1.03, zb)]
    p.lathe(mat, 0, 0, prof, 12, top=True, a0=0.0)
    p.lathe("CT_Opal", 0, 0, [(q[0] - 0.008, q[1]) for q in prof[::-1]], 12, top=False, a0=0.0)
    p.lathe(fringe, 0, 0, [(r * 1.03 + 0.004, zb + 0.004), (r * 1.06, zb - 0.09)], 12, top=False, a0=0.0)
    p.lathe(fringe, 0, 0, [(r * 1.06 - 0.006, zb - 0.09), (r * 1.03 - 0.002, zb + 0.004)], 12, top=False, a0=0.0)
    p.lathe("CT_Opal", 0, 0, [(0.0, zb + 0.08), (0.05, zb + 0.12), (0.04, zb + 0.18), (0.0, zb + 0.2)], 6, top=False)
    out = p.done(pin=(-r, r, -r, r, zb - 0.09, 0.0))
    if rose:
        ceiling_rose(B, x, y, ceiling)
    if light:
        B.lamp((x, y, ceiling - drop + 0.12), lumens=lumens, colour=colour, kind=kind, radius=radius, fixture=False)
    return out


def tablecloth(B, x, y, z, yaw=0.0, w=0.9, d=0.9, drop=0.2, cell=None, mat="CT_TileWhite", lace=None, round_=False, solid=False):
    """[prop] A cloth over a table top at z: the top (an atlas pattern cell or a plain colour) and the sides hanging
    `drop` (a round table: a 12-sided skirt flaring a little). lace: a colour for a narrow hem band."""
    p = kit._P(B, x, y, z, yaw, "tablecloth")
    p.kind = "hung"
    t = 0.004
    if round_:
        n = 12
        rr = w / 2 + 0.01
        pts = [(rr * math.cos(2 * math.pi * k / n), rr * math.sin(2 * math.pi * k / n), t) for k in range(n)]
        if cell:
            cu0, cv0, cu1, cv1 = kit._uvrect(cell)
            cu, cv, ru, rv = (cu0 + cu1) / 2, (cv0 + cv1) / 2, (cu1 - cu0) / 2, (cv1 - cv0) / 2
            p.m.face(kit.ATLAS_SLOT, pts, [(cu + ru * q[0] / rr, cv + rv * q[1] / rr) for q in pts])
        else:
            p.face(mat, pts)
        p.lathe(mat, 0, 0, [(rr + drop * 0.25, t - drop), (rr, t)], n, top=False, a0=0.0)
        p.lathe(mat, 0, 0, [(rr - 0.004, t - 0.004), (rr + drop * 0.25 - 0.004, t - drop)], n, top=False, a0=0.0)
        if lace:
            p.lathe(lace, 0, 0, [(rr + drop * 0.25 + 0.003, t - drop), (rr + drop * 0.21 + 0.003, t - drop + 0.05)], n, top=False, a0=0.0)
        return p.done(top=t, footprint=(-rr, rr, -rr, rr))
    hw, hd = w / 2 + 0.01, d / 2 + 0.01
    if cell:
        p.card_top(cell, -hw, hw, -hd, hd, t)
    else:
        p.box(mat, -hw, hw, -hd, hd, 0.0, t, f="Z")
    for (a, b, nn) in (((-hw, -hd), (hw, -hd), (0, -1)), ((hw, -hd), (hw, hd), (1, 0)), ((hw, hd), (-hw, hd), (0, 1)),
                       ((-hw, hd), (-hw, -hd), (-1, 0))):
        fl = 0.03
        q = [(a[0], a[1], t), (b[0], b[1], t), (b[0] + nn[0] * fl, b[1] + nn[1] * fl, t - drop), (a[0] + nn[0] * fl, a[1] + nn[1] * fl, t - drop)]
        two_sided(p, mat, q[::-1] if nn in ((0, -1), (1, 0), (0, 1), (-1, 0)) else q)
        if lace:
            q2 = [(a[0] + nn[0] * (fl + 0.004), a[1] + nn[1] * (fl + 0.004), t - drop + 0.05),
                  (b[0] + nn[0] * (fl + 0.004), b[1] + nn[1] * (fl + 0.004), t - drop + 0.05),
                  (b[0] + nn[0] * (fl + 0.004), b[1] + nn[1] * (fl + 0.004), t - drop),
                  (a[0] + nn[0] * (fl + 0.004), a[1] + nn[1] * (fl + 0.004), t - drop)]
            _ft(p.m, lace, q2, (nn[0], nn[1], 0.0))
    return p.done(top=t, footprint=(-hw, hw, -hd, hd))


def _crockery(p, x0, x1, y, z, rnd, kinds=("plate", "plate", "cup", "jug", "plate", "cup", "bowl"), mats=("CT_TileWhite",
              "CT_TileWhite", "CT_PlasterBlue", "CT_ShipCream", "CT_PlasterRed")):
    """Good china along a shelf from x0 to x1 at depth y (the back of the shelf), on z: plates standing on edge against
    the back, cups, a jug, bowls."""
    x = x0 + 0.04
    while x < x1 - 0.1:
        k = rnd.choice(kinds)
        mat = rnd.choice(mats)
        if k == "plate":
            r = rnd.choice((0.1, 0.12, 0.13))
            if x + 2 * r > x1:
                break
            n = 10
            ring = [(x + r + r * math.cos(2 * math.pi * i / n), y - 0.03 - 0.01, z + r + r * math.sin(2 * math.pi * i / n)) for i in range(n)]
            _ft(p.m, mat, ring, (0, -1, 0.15))
            _ft(p.m, "CT_PlasterBlue" if mat == "CT_TileWhite" else "CT_Brass",
                [(q[0] * 0.0 + x + r + (q[0] - x - r) * 0.72, q[1] - 0.003, z + r + (q[2] - z - r) * 0.72) for q in ring], (0, -1, 0.15))
            x += 2 * r + 0.03
        elif k == "cup":
            p.lathe(mat, x + 0.05, y - 0.12, [(0.03, 0.0), (0.045, 0.07)], 6, top=False)
            p.lathe(mat, x + 0.05, y - 0.12, [(0.07, 0.0), (0.07, 0.006)], 6, top=True)
            x += 0.13
        elif k == "jug":
            p.lathe(mat, x + 0.07, y - 0.12, [(0.05, 0.0), (0.07, 0.07), (0.05, 0.16), (0.055, 0.2)], 8, top=False)
            x += 0.17
        else:
            p.lathe(mat, x + 0.08, y - 0.13, [(0.04, 0.0), (0.09, 0.06), (0.095, 0.07)], 8, top=False, bottom=True)
            x += 0.2


def sideboard(B, x, y, z=0.0, yaw=0.0, w=1.6, d=0.45, h=0.9, mat=WOOD, panel=WOODL, legs=True, seed=0, solid=True):
    """[wall] A sideboard («буфет», the lower half of a сервант): drawers over two-door cupboards, panels proud of the
    carcass, brass pulls, tapered legs. (x, y) = the middle of its back at the wall. Returns top for props."""
    p = kit._P(B, x, y, z, yaw, "sideboard")
    p.kind = "wall"
    zl = 0.14 if legs else 0.0
    p.bev(mat, -w / 2, w / 2, -d, 0.0, h - 0.03, h, 0.008)
    p.box(mat, -w / 2 + 0.01, w / 2 - 0.01, -d + 0.02, -0.01, zl, h - 0.03, f="xXyz")
    nd = 2 if w < 1.2 else 3
    cw = (w - 0.06) / nd
    for k in range(nd):
        a = -w / 2 + 0.03 + k * cw
        p.box(panel, a + 0.012, a + cw - 0.012, -d + 0.012, -d + 0.02, h - 0.2, h - 0.05, f="y")
        p.box(BRASS, a + cw / 2 - 0.05, a + cw / 2 + 0.05, -d + 0.003, -d + 0.012, h - 0.135, h - 0.115, f="yZ")
        p.box(panel, a + 0.012, a + cw - 0.012, -d + 0.012, -d + 0.02, zl + 0.03, h - 0.23, f="y")
        p.box(BRASS, a + (cw - 0.06 if k % 2 == 0 else 0.04), a + (cw - 0.04 if k % 2 == 0 else 0.06), -d + 0.003, -d + 0.012,
              zl + 0.3, zl + 0.42, f="yxX")
    if legs:
        for sx in (-w / 2 + 0.06, w / 2 - 0.06):
            for sy in (-d + 0.06, -0.06):
                p.rod(mat, (sx, sy, zl), (sx * 1.02, sy - 0.01, 0.0), 0.035, 4)
    p.core(-w / 2 + 0.03, w / 2 - 0.03, -d + 0.04, -0.03, zl + 0.05, h - 0.1)
    return p.done(solid=solid, top=h)


def china_cabinet(B, x, y, z=0.0, yaw=0.0, w=1.1, d=0.42, h=1.95, mat=WOOD, back="CT_ShipCream", seed=0, books=True, solid=True):
    """[wall] A сервант: a closed cupboard below (0.85), the glazed vitrine above with the good china on two shelves
    (the glass implied: open frame with glazing bars), a mirror-bright back (cream paint), a cornice; books on the
    lower vitrine shelf if `books`. (x, y) = the middle of its back at the wall."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "china_cabinet")
    p.kind = "wall"
    zl = 0.08
    p.box(mat, -w / 2, w / 2, -d, 0.0, 0.0, zl, f="xXyZ")
    p.box(mat, -w / 2 + 0.01, w / 2 - 0.01, -d + 0.01, 0.0, zl, 0.85, f="xXy")
    for s in (-1, 1):
        a0, a1 = (-w / 2 + 0.03, -0.012) if s < 0 else (0.012, w / 2 - 0.03)
        p.box(WOODL, a0, a1, -d + 0.003, -d + 0.01, zl + 0.04, 0.81, f="y")
        p.box(BRASS, (a1 - 0.06) if s < 0 else (a0 + 0.03), (a1 - 0.03) if s < 0 else (a0 + 0.06), -d - 0.006, -d + 0.003, 0.48, 0.6, f="yxX")
    p.bev(mat, -w / 2, w / 2, -d - 0.02, 0.0, 0.85, 0.88, 0.006)
    # the vitrine: sides, top, back, shelves
    dv = d - 0.06
    for s in (-1, 1):
        sx = s * (w / 2 - 0.015)
        p.box(mat, sx - 0.015, sx + 0.015, -dv, 0.0, 0.88, h - 0.07, f="xXy")
    p.box(back, -w / 2 + 0.03, w / 2 - 0.03, -0.012, -0.004, 0.88, h - 0.07, f="y")
    p.bev(mat, -w / 2 - 0.03, w / 2 + 0.03, -dv - 0.04, 0.0, h - 0.07, h, 0.02)
    shelves = (0.88, 1.24, 1.58)
    for zs in shelves[1:]:
        p.box("CT_Glass", -w / 2 + 0.03, w / 2 - 0.03, -dv + 0.01, -0.012, zs - 0.008, zs, f="yZz")
    # glazing bars: a frame and a cross bar per door
    fd = -dv - 0.005
    for sx in (-w / 2 + 0.03, -0.01, w / 2 - 0.05):
        p.box(mat, sx, sx + 0.02, fd - 0.02, fd, 0.88, h - 0.07, f="yxX")
    p.box(mat, -w / 2 + 0.03, w / 2 - 0.03, fd - 0.02, fd, h - 0.11, h - 0.07, f="yz")
    # the good china on the two upper shelves, books (or more china) below
    for k, zs in enumerate(shelves):
        if k == 0 and books:
            xb = -w / 2 + 0.06
            while xb < w / 2 - 0.1:
                bw = rnd.uniform(0.03, 0.05)
                bh = rnd.uniform(0.2, 0.28)
                p.box(rnd.choice(("CT_PlasterRed", "CT_ShipNavy", "CT_PlasterGreen", "CT_Leather", "CT_PlasterBlue")),
                      xb, xb + bw, -0.24, -0.02, zs, zs + bh, f="xXyZ")
                p.card_front("spine_%02d" % rnd.randrange(40), xb + 0.002, xb + bw - 0.002, zs + 0.01, zs + bh - 0.01, -0.2405)
                xb += bw + 0.003
        else:
            _crockery(p, -w / 2 + 0.04, w / 2 - 0.04, -0.012, zs + 0.002, rnd)
    p.core(-w / 2 + 0.04, w / 2 - 0.04, -d + 0.04, -0.03, 0.1, 0.8)
    return p.done(solid=solid, top=h)


def net_wall(B, x, y, z=0.0, yaw=0.0, w=1.5, h=1.1, zt=2.2, mat="CT_PlasterGreen", floats="CT_PlasterRed", cell=0.16, seed=0,
             solid=False):
    """[wall] A fishing net hung on the wall to be mended: from a wooden pole at zt, the mesh (a diamond grid of green
    nylon cord, `cell` m a mesh) sagging in two swags, cork floats on the head rope, the lead line at the bottom, a torn
    patch left open and the mending needle stuck in beside it."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "net_wall")
    p.kind = "wall"
    p.rod(WOOD, (-w / 2 - 0.12, -0.06, zt), (w / 2 + 0.12, -0.06, zt), 0.045, 5)
    for s in (-1, 1):
        p.rod(STEEL, (s * (w / 2 + 0.05), 0.0, zt), (s * (w / 2 + 0.05), -0.08, zt), 0.015, 3)
    sag = lambda u: 0.14 * abs(math.sin(math.pi * (u + w / 2) / w * 2))
    top = lambda u: zt - 0.04 - sag(u) * 0.3
    bot = lambda u: zt - h + sag(u)
    depth = lambda f: -0.035 - 0.03 * math.sin(math.pi * f)
    hole = (rnd.uniform(-0.2, 0.2), 0.55)           # (u, f): the torn patch
    c = 0.009
    # diagonals: points on a lattice (i, j) -> u = (i - j) * cell / 2, f along the drop; segments between lattice nodes
    nrow = max(2, int(h / (cell * 0.7)))
    ncol = int(w / cell)
    for j in range(nrow):
        f0, f1 = j / nrow, (j + 1) / nrow
        for i in range(-1, ncol + 1):
            for s in (-1, 1):
                ua = -w / 2 + (i + (0.5 if j % 2 else 0.0)) * cell
                ub = ua + s * cell * 0.5
                if not (-w / 2 <= ua <= w / 2 and -w / 2 <= ub <= w / 2):
                    continue
                if abs((ua + ub) / 2 - hole[0]) < 0.14 and abs((f0 + f1) / 2 - hole[1]) < 0.1:
                    continue
                A = (ua, depth(f0), top(ua) - (top(ua) - bot(ua)) * f0)
                Bp = (ub, depth(f1), top(ub) - (top(ub) - bot(ub)) * f1)
                _ft(p.m, mat, [(A[0] - c, A[1], A[2]), (A[0] + c, A[1], A[2]), (Bp[0] + c, Bp[1], Bp[2]), (Bp[0] - c, Bp[1], Bp[2])],
                    (0, -1, 0))
    m = 12
    for i in range(m):
        u0_, u1_ = -w / 2 + w * i / m, -w / 2 + w * (i + 1) / m
        p.rod("CT_ShipCream", (u0_, -0.035, top(u0_)), (u1_, -0.035, top(u1_)), 0.016, 3)
        p.rod("CT_ConcreteDark", (u0_, -0.035, bot(u0_)), (u1_, -0.035, bot(u1_)), 0.022, 3)
    for i in range(7):
        u = -w / 2 + 0.1 + (w - 0.2) * i / 6
        p.lathe(floats, u, -0.05, [(0.0, top(u) - 0.05), (0.04, top(u) - 0.04), (0.04, top(u) + 0.02), (0.0, top(u) + 0.03)], 6, top=False)
    hu, hz = hole[0], top(hole[0]) - (top(hole[0]) - bot(hole[0])) * hole[1]
    p.rod(WOODL, (hu + 0.12, -0.07, hz - 0.1), (hu + 0.2, -0.07, hz + 0.12), 0.022, 3)
    p.rod("CT_ShipCream", (hu + 0.16, -0.07, hz + 0.0), (hu + 0.05, -0.06, hz - 0.02), 0.006, 3)
    return p.done(pin=(-w / 2 - 0.12, w / 2 + 0.12, -0.09, 0.0, zt - h, zt + 0.03))


def wall_cupboard(B, x, y, z=0.0, yaw=0.0, w=1.2, d=0.32, z0=1.45, h=0.65, mat="CT_TileWhite", knob="CT_Aluminium", doors=None,
                  solid=False):
    """[wall] A hanging kitchen cupboard (z0 its bottom over z): enamel-white doors with pulls, a plate shelf under it
    with plates standing (doors=n doors, default one per 0.4 m)."""
    p = kit._P(B, x, y, z, yaw, "wall_cupboard")
    p.kind = "wall"
    p.box(mat, -w / 2, w / 2, -d, 0.0, z0, z0 + h, f="xXyzZ")
    n = doors or max(1, int(round(w / 0.4)))
    dw = w / n
    for k in range(n):
        a = -w / 2 + k * dw
        p.box(mat, a + 0.008, a + dw - 0.008, -d - 0.012, -d, z0 + 0.01, z0 + h - 0.01, f="yxXzZ")
        kx = a + (dw - 0.06 if k % 2 == 0 else 0.06)
        p.box(knob, kx - 0.008, kx + 0.008, -d - 0.03, -d - 0.012, z0 + 0.05, z0 + 0.16, f="yxXZ")
    p.box(WOOD, -w / 2, w / 2, -0.2, 0.0, z0 - 0.3, z0 - 0.28, f="yZz")
    for k in range(int((w - 0.1) / 0.06)):
        u = -w / 2 + 0.08 + k * 0.06
        if 0.25 < (u + w / 2) % 0.7 < 0.4:
            continue
        pts = [(u, -0.1 + 0.09 * math.cos(2 * math.pi * i / 8), z0 - 0.19 + 0.09 * math.sin(2 * math.pi * i / 8)) for i in range(8)]
        _ft(p.m, ("CT_TileWhite", "CT_PlasterBlue", "CT_TileWhite")[k % 3], pts, (1, 0, 0))
        _ft(p.m, ("CT_TileWhite", "CT_PlasterBlue", "CT_TileWhite")[k % 3], [(q[0] - 0.004, q[1], q[2]) for q in pts], (-1, 0, 0))
    return p.done(pin=(-w / 2, w / 2, -d - 0.03, 0.0, z0 - 0.3, z0 + h))


def runner(B, x, y, z=0.0, yaw=0.0, w=0.8, d=2.6, cell="fabric_2", border="CT_PlasterRed", solid=False):
    """[flat] A long hall runner: an atlas pattern repeated along it (square repeats w x w), a plain border."""
    p = kit._P(B, x, y, z, yaw, "runner")
    p.kind = "flat"
    zz = 0.008
    p.box(border, -w / 2, w / 2, -d / 2, d / 2, 0.0, zz, f="xXyYZ")
    iw = w - 0.1
    n = max(1, round((d - 0.1) / iw))
    step = (d - 0.1) / n
    for k in range(n):
        p.card_top(cell, -iw / 2, iw / 2, -d / 2 + 0.05 + k * step, -d / 2 + 0.05 + (k + 1) * step, zz + 0.002)
    return p.done()


def picture_light(B, x, y, z=0.0, yaw=0.0, zc=2.0, w=0.4, solid=False):
    """[wall] A brass picture light over a painting: a little arm and a trough shade, its opal lip glowing. Decor."""
    p = kit._P(B, x, y, z, yaw, "picture_light")
    p.kind = "wall"
    p.box(BRASS, -0.03, 0.03, -0.015, 0.0, zc - 0.04, zc + 0.04, f="yxXzZ")
    p.rod(BRASS, (0, -0.01, zc), (0, -0.14, zc + 0.06), 0.012, 4)
    p.hexa(BRASS, [(-w / 2, -0.2, zc + 0.03), (w / 2, -0.2, zc + 0.03), (w / 2, -0.1, zc + 0.03), (-w / 2, -0.1, zc + 0.03)],
           [(-w / 2, -0.21, zc + 0.09), (w / 2, -0.21, zc + 0.09), (w / 2, -0.1, zc + 0.08), (-w / 2, -0.1, zc + 0.08)])
    p.box("CT_Opal", -w / 2 + 0.01, w / 2 - 0.01, -0.195, -0.105, zc + 0.025, zc + 0.03, f="z")
    return p.done()


def sconce(B, x, y, z=0.0, yaw=0.0, zc=1.8, shade="CT_PlasterYellow", solid=False):
    """[wall] A wall bracket lamp with a fabric bell shade (decor: light=False everywhere)."""
    p = kit._P(B, x, y, z, yaw, "sconce")
    p.kind = "wall"
    p.lathe(BRASS, 0, -0.01, [(0.05, zc - 0.06), (0.05, zc + 0.06)], 6, top=False)
    p.rod(BRASS, (0, -0.02, zc), (0, -0.16, zc + 0.1), 0.014, 4)
    p.lathe(shade, 0, -0.17, [(0.11, zc + 0.08), (0.08, zc + 0.2), (0.05, zc + 0.25)], 8, top=False)
    p.lathe("CT_Opal", 0, -0.17, [(0.1, zc + 0.085), (0.0, zc + 0.09)], 8, top=False)
    return p.done()


def basket_floats(B, x, y, z=0.0, yaw=0.0, seed=0, solid=False):
    """[prop] A wicker basket of cork net floats and a ball of twine (a net-mender's floor basket)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "basket_floats")
    p.kind = "prop"
    p.lathe(WOODL, 0, 0, [(0.17, 0.0), (0.22, 0.24), (0.23, 0.26)], 8, top=False, bottom=True)
    p.lathe(WOOD, 0, 0, [(0.21, 0.22), (0.0, 0.225)], 8, top=False)
    for k in range(6):
        a = 2 * math.pi * k / 6 + rnd.uniform(-0.2, 0.2)
        cx, cy = 0.12 * math.cos(a), 0.12 * math.sin(a)
        p.lathe(rnd.choice(("CT_PlasterRed", "CT_PlasterYellow", "CT_Wood")), cx, cy,
                [(0.0, 0.2), (0.04, 0.22), (0.04, 0.27), (0.0, 0.29)], 6, top=False)
    p.lathe("CT_ShipCream", 0.02, -0.02, [(0.0, 0.22), (0.06, 0.25), (0.06, 0.3), (0.0, 0.33)], 6, top=False)
    return p.done(top=0.3)


# ------------------------------------------------------------------------------------------------ the seamstress's corner
def dress_form(B, x, y, z=0.0, yaw=0.0, cloth="CT_PlasterBlue", body="CT_ShipCream", solid=False):
    """A dressmaker's form on a tripod: the padded torso, a half-made dress pinned on it (bodice and a flared skirt
    to the knee, one side still open), a yellow tape measure round the neck. Faces -y."""
    p = kit._P(B, x, y, z, yaw, "dress_form")
    for k in range(3):
        a = math.pi / 2 + 2 * math.pi * k / 3
        p.rod(WOOD, (0.0, 0.0, 0.32), (0.26 * math.cos(a), 0.26 * math.sin(a), 0.0), 0.03, 4)
    p.rod(BRASS, (0.0, 0.0, 0.3), (0.0, 0.0, 0.75), 0.024, 6)
    p.lathe(body, 0, 0, [(0.0, 0.76), (0.13, 0.78), (0.17, 0.9), (0.14, 1.06), (0.16, 1.2), (0.17, 1.3), (0.12, 1.38), (0.05, 1.42)],
            8, top=True)
    p.lathe(WOOD, 0, 0, [(0.03, 1.42), (0.03, 1.5), (0.045, 1.52), (0.0, 1.53)], 6, top=False)
    p.lathe(cloth, 0, 0, [(0.33, 0.45), (0.26, 0.62), (0.19, 0.82), (0.15, 0.98), (0.172, 1.06), (0.178, 1.2), (0.18, 1.3),
                          (0.135, 1.37)], 10, top=False, a0=0.0)
    p.lathe(cloth, 0, 0, [(0.13, 1.37), (0.18, 1.3), (0.176, 1.2), (0.17, 1.06), (0.148, 0.98), (0.187, 0.82), (0.256, 0.62),
                          (0.326, 0.45)], 10, top=False, a0=0.0)
    p.rod("CT_PlasterYellow", (-0.06, -0.06, 1.4), (-0.11, -0.16, 1.05), 0.022, 3)
    p.rod("CT_PlasterYellow", (0.06, -0.06, 1.4), (0.1, -0.17, 0.95), 0.022, 3)
    return p.done(footprint=(-0.26, 0.26, -0.26, 0.26))


def spool_rack(B, x, y, z=0.0, yaw=0.0, zc=1.55, w=0.5, rows=4, seed=0, solid=False):
    """[wall] A wooden thread rack: rows of pegs with cotton reels of every colour, a pair of scissors on a nail."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "spool_rack")
    p.kind = "wall"
    hh = rows * 0.09 + 0.04
    p.bev(WOODL, -w / 2, w / 2, -0.02, 0.0, zc - hh / 2, zc + hh / 2, 0.005)
    cols = ("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterYellow", "CT_PlasterGreen", "CT_PlasterPink", "CT_Leather",
            "CT_TileWhite", "CT_ConcreteDark", "CT_Copper")
    n = int((w - 0.06) / 0.055)
    for r in range(rows):
        zz = zc - hh / 2 + 0.06 + r * 0.09
        for k in range(n):
            u = -w / 2 + 0.05 + k * 0.055
            p.cyl(rnd.choice(cols), u, -0.05, zz - 0.022, zz + 0.022, 0.019, 6)
            p.box(WOODL, u - 0.004, u + 0.004, -0.05, -0.02, zz + 0.022, zz + 0.03, f="yZz")
    p.rod(STEEL, (w / 2 + 0.06, -0.005, zc + 0.05), (w / 2 + 0.1, -0.005, zc - 0.12), 0.012, 3)
    p.rod(STEEL, (w / 2 + 0.06, -0.008, zc - 0.12), (w / 2 + 0.11, -0.008, zc + 0.05), 0.012, 3)
    return p.done()


def fabric_bolts(B, x, y, z=0.0, yaw=0.0, n=5, seed=0, solid=False):
    """[prop] Rolls of cloth standing on end in a wicker basket, leaning outward (cotton, chintz, wool)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "fabric_bolts")
    p.kind = "prop"
    p.lathe(WOODL, 0, 0, [(0.18, 0.0), (0.21, 0.32), (0.22, 0.34)], 8, top=False, bottom=True)
    cols = ("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterYellow", "CT_PlasterGreen", "CT_PlasterPink", "CT_Leather", "CT_ShipCream")
    for k in range(n):
        a = 2 * math.pi * k / n + rnd.uniform(-0.2, 0.2)
        bx, by = 0.09 * math.cos(a), 0.09 * math.sin(a)
        L = rnd.uniform(0.85, 1.15)
        tip = (bx + 0.18 * math.cos(a), by + 0.18 * math.sin(a), L)
        p.rod(cols[(k + seed) % len(cols)], (bx, by, 0.02), tip, rnd.uniform(0.07, 0.1), 6, caps=True)
    return p.done(footprint=(-0.22, 0.22, -0.22, 0.22))


def sewing_things(B, x, y, z, yaw=0.0, cloth="CT_PlasterPink", seed=0, solid=False):
    """[prop] What lies by a sewing machine: a length of cloth folded and running off the edge, a tomato pin cushion,
    the big scissors, a tape measure coiled, a cardboard pattern."""
    p = kit._P(B, x, y, z, yaw, "sewing_things")
    p.kind = "hung"
    p.box(cloth, -0.3, 0.1, -0.2, 0.15, 0.0, 0.02, f="xyYZ")
    p.hexa(cloth, [(0.1, -0.2, 0.0), (0.12, -0.2, 0.0), (0.12, 0.15, 0.0), (0.1, 0.15, 0.0)],
           [(0.1, -0.22, -0.32), (0.12, -0.22, -0.32), (0.12, 0.17, -0.34), (0.1, 0.17, -0.34)])
    p.lathe("CT_PlasterRed", -0.22, 0.25, [(0.0, 0.0), (0.045, 0.02), (0.04, 0.05), (0.0, 0.06)], 6, top=False)
    p.rod(STEEL, (-0.05, 0.22, 0.005), (0.12, 0.3, 0.005), 0.012, 3)
    p.rod(STEEL, (-0.05, 0.3, 0.005), (0.12, 0.22, 0.005), 0.012, 3)
    for s in (-1, 1):
        p.lathe("CT_ConcreteDark", -0.08, 0.26 + s * 0.035, [(0.02, 0.0), (0.025, 0.008), (0.0, 0.009)], 6, top=False)
    p.lathe("CT_PlasterYellow", 0.22, 0.25, [(0.05, 0.0), (0.05, 0.015), (0.0, 0.016)], 8, top=False)
    p.box("CT_Paper", -0.32, -0.08, -0.12, 0.12, 0.02, 0.024, f="Z")
    return p.done(footprint=(-0.32, 0.25, -0.22, 0.32))


def wall_hanging(B, x, y, z=0.0, yaw=0.0, cell="rug_1", w=1.3, h=1.8, zc=2.8, fringe="CT_PlasterYellow", solid=False):
    """[wall] A woven / embroidered wall hanging (a rug cell) on a wooden rod with tassels along the bottom."""
    p = kit._P(B, x, y, z, yaw, "wall_hanging")
    p.kind = "wall"
    z0, z1 = zc - h / 2, zc + h / 2
    p.rod(WOOD, (-w / 2 - 0.1, -0.05, z1 + 0.03), (w / 2 + 0.1, -0.05, z1 + 0.03), 0.04, 6)
    for s in (-1, 1):
        p.lathe(WOOD, s * (w / 2 + 0.12), -0.05, [(0.0, z1 - 0.01), (0.03, z1 + 0.03), (0.0, z1 + 0.07)], 5, top=False)
    p.card(cell, (-w / 2, -0.03, z0), (w / 2, -0.03, z0), (w / 2, -0.03, z1), (-w / 2, -0.03, z1))
    p.box("CT_PlasterRed", -w / 2, w / 2, -0.028, -0.01, z0, z1, f="xXZz")
    for k in range(9):
        u = -w / 2 + 0.06 + (w - 0.12) * k / 8
        _ft(p.m, fringe, [(u - 0.025, -0.032, z0), (u + 0.025, -0.032, z0), (u + 0.012, -0.032, z0 - 0.12), (u - 0.012, -0.032, z0 - 0.12)],
            (0, -1, 0))
    return p.done()


def soft_curtains(B, x, y, z=0.0, yaw=0.0, w=1.6, h=2.4, mat="CT_PlasterRed", open_=0.6, tie=0.42, pleat=0.15,
                  tie_mat="CT_Brass", rod_mat="CT_Brass", over=0.15, depth=1.0, solid=False):
    """[wall] Velvet drapes on a rod, held back (fix pass 2026-12-22: the kit's curtains read as folded card up close):
    each drape a soft wave of round pleats (`pleat` m each, four facets a pleat, deepening toward the hem), its inner
    edge sweeping in a curve from the rod to a brass tie-back at tie x h, falling below it to a hem that lifts toward
    the opening; finials on the rod. Two-sided (3 mm apart) so the street sees the lining. Wall at local y 0."""
    p = kit._P(B, x, y, z, yaw, "soft_curtains")
    p.kind = "wall"
    p.rod(rod_mat, (-w / 2 - over, -0.1, h), (w / 2 + over, -0.1, h), 0.03, 6)
    for s in (-1, 1):
        p.cyl(rod_mat, s * (w / 2 + over - 0.03), -0.1, h - 0.035, h + 0.035, 0.035, 6, bottom=True)
    dw = w * (1 - open_) / 2 + 0.12
    zt = h * tie
    seg = 4
    n = max(4, int(round(dw / pleat)))
    cols = n * seg
    # rows from the rod down: (z at the outer edge, z at the inner edge, share of the drape's width, pleat depth)
    rows = [(h - 0.04, h - 0.04, 1.0, 0.022 * depth),
            (zt + (h - zt) * 0.5, zt + (h - zt) * 0.5, 0.74, 0.036 * depth),
            (zt, zt, 0.36, 0.045 * depth),
            (zt * 0.45, zt * 0.5, 0.74, 0.05 * depth),
            (0.025, 0.025 + min(0.16, h * 0.04), 0.94, 0.055 * depth)]
    for s in (-1, 1):
        x_out = s * (w / 2 + min(0.12, over - 0.02))
        rr = []
        for zo, zi, share, amp in rows:
            row = []
            for k in range(cols + 1):
                t = k / cols
                xx = x_out - s * dw * share * t
                zz = zo + (zi - zo) * t * t
                yy = -0.1 - amp * (0.5 - 0.5 * math.cos(2 * math.pi * k / seg)) - 0.008 * t * depth
                row.append((xx, yy, zz))
            rr.append(row if s < 0 else row[::-1])        # every row by increasing x
        for up, lo in zip(rr, rr[1:]):
            for k in range(cols):
                q = [lo[k], lo[k + 1], up[k + 1], up[k]]
                p.face(mat, q)
                p.face(mat, [(a, b + 0.003, c) for a, b, c in q][::-1])
        # the tie-back: a brass band round the gathered drape, its hook on the wall
        tr = rr[2]
        xa, xb = min(v[0] for v in tr), max(v[0] for v in tr)
        p.box(tie_mat, xa - 0.02, xb + 0.02, -0.1 - rows[2][3] - 0.025, -0.085, zt - 0.03, zt + 0.03, f="xXyYZz")
        p.box(tie_mat, x_out - s * 0.03 - 0.02, x_out - s * 0.03 + 0.02, -0.085, 0.0, zt - 0.02, zt + 0.02, f="xXyZz")
    return p.done(solid=solid)


# ================================================================================================ round 6 (2026-12-22)
# The owner's own: a patterned bedspread instead of the house's green / pink blanket, floors of boards or lino, a worn
# path, a damp patch by the door, a work lamp's pool, wall paint changed without a single extra face (relining), lamps
# retuned (never added). Wall bands default to 2 mm off the wall here (posters stand 4 mm off it: no z-fight).
def quilt(B, x, y, z=0.0, yaw=0.0, size="single", cell="fabric_1", side="CT_PlasterBlue", fold="CT_TileWhite",
          reach=None, solid=False):
    """[prop] A bedspread laid over a kit.bed placed at (x, y, z, yaw) with the same size: an atlas pattern over the
    blanket's top (1 m repeats), plain `side` drops on both long sides and the foot, a turned-down band at the head.
    reach: how far toward the pillow it comes (local y, default to the kit's sheet fold)."""
    W = 0.95 if size == "single" else 1.65
    L = 2.05 if size == "single" else 2.1
    hw, hl = W / 2 + 0.045, L / 2
    y0 = -hl - 0.005
    y1 = hl * 0.35 - 0.19 if reach is None else reach
    zt = 0.522
    p = kit._P(B, x, y, z, yaw, "quilt")
    p.kind = "hung"
    n = max(1, round((y1 - y0) / 1.0))
    step = (y1 - y0) / n
    m_ = max(1, round(2 * hw / 1.0))
    for i in range(m_):
        for k in range(n):
            p.card_top(cell, -hw + 2 * hw * i / m_, -hw + 2 * hw * (i + 1) / m_, y0 + k * step, y0 + (k + 1) * step, zt)
    for s in (-1, 1):                                   # the long drops, the foot
        xo = s * hw
        _ft(p.m, side, [(xo, y0, zt), (xo, y1, zt), (xo, y1, 0.28), (xo, y0, 0.28)], (s, 0.0, 0.0))
    _ft(p.m, side, [(-hw, y0, zt), (hw, y0, zt), (hw, y0, 0.28), (-hw, y0, 0.28)], (0.0, -1.0, 0.0))
    p.box(fold, -hw, hw, y1 - 0.004, y1 + 0.14, zt - 0.03, zt + 0.006, f="yYZ")
    return p.done(pin=(-hw, hw, y0, y1 + 0.14, 0.28, zt + 0.006))


def boards(m, F, rect, z, w=0.14, mats=(WOOD, WOOD, WOODL), gap=0.006, along="u", seed=0, clip=None):
    """A plank floor over the axis rectangle (u0, v0, u1, v1) of F, its top at z: boards `w` wide running along u (or v),
    each of a material from `mats` (seeded), staggered butt joints every 1.6..2.6 m, gaps showing the floor below.
    clip: a convex polygon [(u, v)] of F (CCW) the boards are cut to (a room that is not a rectangle)."""
    rnd = random.Random(seed)
    u0, v0, u1, v1 = rect
    up = (0.0, 0.0, 1.0)
    W = (lambda a, b: (*F.p(a, b), z)) if along == "u" else (lambda a, b: (*F.p(b, a), z))
    a0, a1, b0, b1 = (u0, u1, v0, v1) if along == "u" else (v0, v1, u0, u1)
    b = b0
    while b < b1 - 1e-3:
        bb = min(b1, b + w)
        a = a0 - rnd.uniform(0.0, 1.6)
        while a < a1 - 1e-3:
            ae = a + rnd.uniform(1.6, 2.6)
            sa, sb = max(a, a0), min(ae, a1)
            if sb - sa > 0.02:
                mat = rnd.choice(mats)
                q = [(sa + gap / 2, b + gap / 2), (sb - gap / 2, b + gap / 2), (sb - gap / 2, bb - gap / 2), (sa + gap / 2, bb - gap / 2)]
                if clip:
                    q = [(t[0], t[1]) if along == "u" else (t[1], t[0]) for t in
                         _clip_convex([(t[0], t[1]) if along == "u" else (t[1], t[0]) for t in q], clip)]
                if len(q) >= 3:
                    _ft(m, mat, [W(*t) for t in q], up)
            a = ae
        b = bb


def patch(m, F, pts, z, mat="CT_Wet"):
    """A flat stain / worn patch on a floor: the polygon pts (frame F, CCW or not) at z, facing up."""
    _ft(m, mat, [(*F.p(u, v), z) for (u, v) in pts], (0.0, 0.0, 1.0))


def blob(m, F, u, v, z, ru, rv, mat="CT_Wet", n=10, seed=0, rot=0.0):
    """An irregular oval stain (a puddle of sea water by the door, a scuffed spot under a chair) at (u, v), z."""
    rnd = random.Random(seed)
    pts = []
    for k in range(n):
        a = 2 * math.pi * k / n
        r = rnd.uniform(0.75, 1.0)
        cu, cv = ru * r * math.cos(a), rv * r * math.sin(a)
        ca, sa = math.cos(rot), math.sin(rot)
        pts.append((u + cu * ca - cv * sa, v + cu * sa + cv * ca))
    patch(m, F, pts, z, mat)


def reline(B, mesh, box_, old, new):
    """Change the material of the existing faces of `mesh` whose every vertex lies in box_ (x0, x1, y0, y1, z0, z1) and
    whose material is `old`: repaint a room's lining without adding a face. Returns the number of faces changed."""
    x0, x1, y0, y1, z0, z1 = box_
    n = 0
    V = mesh.verts
    for k, f in enumerate(mesh.faces):
        if f[0] != old:
            continue
        if all(x0 <= V[i][0] <= x1 and y0 <= V[i][1] <= y1 and z0 <= V[i][2] <= z1 for i in f[1]):
            mesh.faces[k] = (new,) + tuple(f[1:])
            n += 1
    return n


def relamp(B, near, maxd=0.6, **kw):
    """Retune the B.lamp nearest to `near` (within maxd): lumens / colour / radius. Never adds or moves a lamp."""
    best = None
    for l in B.lamps:
        d = math.dist(l["pos"], near)
        if d <= maxd and (best is None or d < best[0]):
            best = (d, l)
    if best is None:
        raise ValueError("relamp: no lamp within %.2f m of %s" % (maxd, near))
    best[1].update(kw)
    return best[1]


def work_lamp(B, x, y, z, yaw=0.0, mat="CT_Steel", solid=False):
    """[prop] A hard angle-poise work lamp clamped at a table's back edge (decor, light=False): base, two arms, a cone
    shade looking down, its opal disc burning."""
    p = kit._P(B, x, y, z, yaw, "work_lamp")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.07, 0.0), (0.07, 0.03), (0.02, 0.04)], 8, top=True)
    p.rod(mat, (0, 0, 0.03), (0, -0.08, 0.42), 0.016, 4)
    p.rod(mat, (0, -0.08, 0.42), (0, -0.34, 0.5), 0.014, 4)
    p.lathe(mat, 0, -0.38, [(0.03, 0.52), (0.06, 0.47), (0.095, 0.39)], 8, top=True)
    p.lathe("CT_Opal", 0, -0.38, [(0.09, 0.392), (0.0, 0.395)], 8, top=False)
    return p.done(footprint=(-0.07, 0.07, -0.07, 0.07))


def bare_bulb(B, x, y, ceiling, drop=0.45, flex="CT_Steel"):
    """[ceiling] A bare bulb on a flex (decor; the room's real lamp stays where it is)."""
    p = kit._P(B, x, y, ceiling, 0.0, "bare_bulb")
    p.kind = "ceiling"
    p.rod(flex, (0, 0, -0.005), (0, 0, -drop + 0.08), 0.008, 3)
    p.lathe("CT_Brass", 0, 0, [(0.018, -drop + 0.08), (0.018, -drop + 0.05)], 6, top=False)
    p.lathe("CT_Opal", 0, 0, [(0.02, -drop + 0.05), (0.035, -drop + 0.0), (0.02, -drop - 0.03), (0.0, -drop - 0.035)], 8, top=False)
    return p.done()


def cable(m, pts, mat="CT_Rubber", w=0.012):
    """A cable along a polyline of world points (an aerial lead down the wall, a flex across the floor)."""
    for a, b in zip(pts, pts[1:]):
        _rod_w(m, mat, a, b, w)


def poly_ceiling(m, pts, z, mat="CT_Paper"):
    """A painted ceiling face under a slab at z (4 mm lower) over the world polygon pts [(x, y)], facing down."""
    _ft(m, mat, [(x, y, z - 0.004) for (x, y) in pts], (0.0, 0.0, -1.0))


def board_lines(m, F, a, b, z0, h0, h1, pitch=0.16, w=0.012, mat="CT_Steel", holes=(), off=0.0035):
    """Vertical seams over a boarded dado on the wall a -> b (room on the left): a thin strip every `pitch` m from h0 to
    h1 over z0, `off` in front of the wall, skipping the holes [(s0, s1, h0, h1)]."""
    L, P, wn, we = _wall_axes(F, a, b)
    s = pitch
    while s < L - 0.05:
        if not any(hs0 - 0.02 < s < hs1 + 0.02 and hh0 < h1 and hh1 > h0 for (hs0, hs1, hh0, hh1) in holes):
            _ft(m, mat, [P(s - w / 2, off, z0 + h0), P(s + w / 2, off, z0 + h0), P(s + w / 2, off, z0 + h1), P(s - w / 2, off, z0 + h1)], wn)
        s += pitch


def quarry_tiles(m, F, rect, z, size=0.3, gap=0.008, mats=("CT_PlasterRed", "CT_PlasterRed", "CT_PlasterPink"), seed=0):
    """Square quarry tiles (terracotta) over the axis rectangle of F at z, the joints showing the floor below."""
    rnd = random.Random(seed)
    u0, v0, u1, v1 = rect
    W = lambda a, b: (*F.p(a, b), z)
    u = u0
    while u < u1 - 1e-3:
        ub = min(u1, u + size)
        v = v0
        while v < v1 - 1e-3:
            vb = min(v1, v + size)
            _ft(m, rnd.choice(mats), [W(u + gap / 2, v + gap / 2), W(ub - gap / 2, v + gap / 2), W(ub - gap / 2, vb - gap / 2),
                                       W(u + gap / 2, vb - gap / 2)], (0.0, 0.0, 1.0))
            v = vb
        u = ub


# ================================================================================================ round 7 pieces
UP = (0.0, 0.0, 1.0)


def cull(mesh, box_, mat=None):
    """Drop the faces of `mesh` lying wholly inside box_ (x0, x1, y0, y1, z0, z1) (of material `mat` if given): take an
    old fixture away where its lamp moved. Returns the number of faces dropped."""
    x0, x1, y0, y1, z0, z1 = box_
    V = mesh.verts
    keep = [f for f in mesh.faces if not ((mat is None or f[0] == mat) and
            all(x0 <= V[i][0] <= x1 and y0 <= V[i][1] <= y1 and z0 <= V[i][2] <= z1 for i in f[1]))]
    n = len(mesh.faces) - len(keep)
    mesh.faces[:] = keep
    return n


def move_lamp(B, near, pos, maxd=0.6, **kw):
    """Move the B.lamp nearest to `near` (within maxd) to `pos` and retune it (lumens / colour / radius)."""
    l = relamp(B, near, maxd, **kw)
    l["pos"] = [round(v, 3) for v in pos]
    return l


def blot(m, mat, x, y, z, rx, ry, n=8, seed=0, rough=0.3, yaw=0.0):
    """A flat irregular patch in world coordinates (a paint drip, an oil stain, a scuffed spot) lying at z."""
    rnd = random.Random(seed)
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    pts = []
    for k in range(n):
        a = 2 * math.pi * k / n
        f = 1.0 + rnd.uniform(-rough, rough)
        u, v = rx * f * math.cos(a), ry * f * math.sin(a)
        pts.append((x + u * c - v * s, y + u * s + v * c, z))
    _ft(m, mat, pts, UP)


def worn_path(m, mat, pts, z, w=0.5, seed=0):
    """A walked path along world floor points pts: a strip w wide with ragged edges (the varnish, the lino, the paint
    walked off where people go every day)."""
    rnd = random.Random(seed)
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        L = math.hypot(bx - ax, by - ay)
        nx, ny = -(by - ay) / L, (bx - ax) / L
        n = max(1, int(L / 0.45))
        for k in range(n):
            t0, t1 = k / n, (k + 1) / n
            w0 = w / 2 * (0.7 + 0.3 * rnd.random())
            w1 = w / 2 * (0.7 + 0.3 * rnd.random())
            p0 = (ax + (bx - ax) * t0, ay + (by - ay) * t0)
            p1 = (ax + (bx - ax) * t1, ay + (by - ay) * t1)
            _ft(m, mat, [(p0[0] - nx * w0, p0[1] - ny * w0, z), (p1[0] - nx * w1, p1[1] - ny * w1, z),
                         (p1[0] + nx * w1, p1[1] + ny * w1, z), (p0[0] + nx * w0, p0[1] + ny * w0, z)], UP)


def clip_tiles(m, F, rect, z, cell="tile_7", tile=0.9, clip=None, mats=None, gap=0.0, seed=0):
    """A tiled floor over the axis rectangle of F at z: an atlas cell repeated every `tile` m (or, with mats, plain
    tiles of those CT_ materials, seeded, joints `gap`), cut to the convex polygon `clip` [(u, v)] (CCW) of F."""
    rnd = random.Random(seed)
    u0, v0, u1, v1 = rect
    if not mats:
        cu0, cv0, cu1, cv1 = kit._uvrect(cell)
    u = u0
    while u < u1 - 1e-4:
        ub = min(u1, u + tile)
        v = v0
        while v < v1 - 1e-4:
            vb = min(v1, v + tile)
            q = [(u + gap / 2, v + gap / 2), (ub - gap / 2, v + gap / 2), (ub - gap / 2, vb - gap / 2), (u + gap / 2, vb - gap / 2)]
            if clip:
                q = _clip_convex(q, clip)
            if len(q) >= 3:
                pts = [(*F.p(a, b), z) for a, b in q]
                if mats:
                    _ft(m, rnd.choice(mats), pts, UP)
                else:
                    uvs = [(cu0 + (cu1 - cu0) * (a - u) / tile, cv0 + (cv1 - cv0) * (b - v) / tile) for a, b in q]
                    _quad_uv(m, pts, uvs, UP)
            v = vb
        u = ub


def shade_pendant(B, x, y, ceiling, drop=0.8, mat="CT_PlasterGreen", r=0.24, inner="CT_TileWhite", solid=False):
    """[ceiling] An enamel shade on a flex (decor; its light is a moved B.lamp): a wide cone in `mat`, white inside,
    the opal bulb under it."""
    p = kit._P(B, x, y, ceiling, 0.0, "shade_pendant")
    p.kind = "ceiling"
    zb = -drop
    p.rod(STEEL, (0, 0, -0.004), (0, 0, zb + 0.16), 0.008, 3)
    p.lathe(STEEL, 0, 0, [(0.05, 0.0), (0.05, -0.012), (0.022, -0.022)], 8, top=False, bottom=True)
    p.lathe(mat, 0, 0, [(r, zb), (r * 0.98, zb + 0.012), (r * 0.55, zb + 0.1), (r * 0.25, zb + 0.15), (0.03, zb + 0.17)], 10, top=True)
    p.lathe(inner, 0, 0, [(0.03, zb + 0.16), (r * 0.25, zb + 0.14), (r * 0.55, zb + 0.09), (r * 0.96, zb + 0.004)], 10, top=False)
    p.lathe("CT_Opal", 0, 0, [(0.0, zb + 0.02), (0.04, zb + 0.04), (0.045, zb + 0.08), (0.02, zb + 0.11)], 8, top=False)
    return p.done(pin=(-r, r, -r, r, zb, 0.0))


def cage_lamp(B, x, y, ceiling, drop=0.35, solid=False):
    """[ceiling] A workshop bulkhead: a steel cap on a short rod, a glass bulb in a wire cage."""
    p = kit._P(B, x, y, ceiling, 0.0, "cage_lamp")
    p.kind = "ceiling"
    zb = -drop
    p.rod(STEEL, (0, 0, -0.004), (0, 0, zb + 0.2), 0.012, 4)
    p.lathe(STEEL, 0, 0, [(0.03, zb + 0.2), (0.09, zb + 0.17), (0.09, zb + 0.15)], 8, top=True, bottom=True)
    p.lathe("CT_Opal", 0, 0, [(0.06, zb + 0.15), (0.065, zb + 0.08), (0.04, zb + 0.02), (0.0, zb + 0.005)], 8, top=False)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        c, s = math.cos(a), math.sin(a)
        p.rod(STEEL, (0.085 * c, 0.085 * s, zb + 0.15), (0.075 * c, 0.075 * s, zb + 0.05), 0.006, 3)
        p.rod(STEEL, (0.075 * c, 0.075 * s, zb + 0.05), (0.0, 0.0, zb - 0.005), 0.006, 3)
    return p.done(pin=(-0.09, 0.09, -0.09, 0.09, zb, 0.0))


SKIES = (("CT_PlasterYellow", "CT_PlasterRed"), ("CT_PlasterPink", "CT_PlasterYellow"), ("CT_PlasterRed", "CT_PlasterYellow"),
         ("CT_ShipCream", "CT_PlasterPink"), ("CT_PlasterYellow", "CT_ShipCream"), ("CT_PlasterBlue", "CT_PlasterPink"),
         ("CT_PlasterPink", "CT_PlasterRed"))
SEAS = ("CT_PlasterBlue", "CT_PlasterBlue", "CT_PlasterGrey", "CT_PlasterGreen", "CT_ConcreteDark")
FRAMES = ("CT_Wood", "CT_Wood", "CT_Brass", "CT_Frame", "CT_FrameWhite", "CT_WoodLight")


def study(p, u, zc, w, h, rnd):
    """One small sunset study in piece p (wall at y = 0, front -y): a frame, the sky in two bands, the sun, the sea."""
    fr = rnd.choice(FRAMES)
    t = 0.022
    p.box(fr, u - w / 2, u + w / 2, -t, 0.0, zc - h / 2, zc + h / 2, f="xXyZz")
    b = 0.025 if fr != "CT_FrameWhite" else 0.04
    x0, x1, z0, z1 = u - w / 2 + b, u + w / 2 - b, zc - h / 2 + b, zc + h / 2 - b
    sky = rnd.choice(SKIES)
    hz = z0 + (z1 - z0) * rnd.uniform(0.3, 0.55)              # the horizon
    mid = hz + (z1 - hz) * rnd.uniform(0.35, 0.6)
    y = -t - 0.0015
    p.face(sky[0], [(x0, y, mid), (x1, y, mid), (x1, y, z1), (x0, y, z1)][::-1])
    p.face(sky[1], [(x0, y, hz), (x1, y, hz), (x1, y, mid), (x0, y, mid)][::-1])
    p.face(rnd.choice(SEAS), [(x0, y, z0), (x1, y, z0), (x1, y, hz), (x0, y, hz)][::-1])
    if rnd.random() < 0.8:                                    # the sun, low on the horizon (lower and brighter than the real one)
        r = (x1 - x0) * rnd.uniform(0.08, 0.14)
        cx = x0 + (x1 - x0) * rnd.uniform(0.3, 0.7)
        cz = hz + r * rnd.uniform(0.1, 0.9)
        sun = rnd.choice(("CT_PlasterYellow", "CT_TileWhite", "CT_PlasterRed"))
        if sun == sky[1]:
            sun = "CT_TileWhite"
        pts = [(cx + r * math.cos(2 * math.pi * k / 8), y - 0.0015, max(hz, cz + r * math.sin(2 * math.pi * k / 8))) for k in range(8)]
        p.face(sun, pts[::-1])


def salon_hang(B, x, y, z, yaw, span, rows, avoid=(), seed=0, wmin=0.2, wmax=0.36, gap=0.07, ztop=2.2):
    """[wall] Dozens of small sunset studies hung close together on the wall from (x, y) along its local x for `span` m
    (centred), in rows at the heights `rows` (over z), keeping clear of the rectangles `avoid` [(x0, x1, z0, z1)]
    (local x along the wall, z over z): the room looks out of a window every way at once."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "salon_hang")
    p.kind = "wall"
    n = 0
    for zr in rows:
        u = -span / 2 + rnd.uniform(0.0, 0.1)
        while u < span / 2 - wmin / 2:
            w = rnd.uniform(wmin, wmax)
            h = w * rnd.choice((0.75, 0.8, 1.25, 1.0))
            uc = u + w / 2
            zc = zr + rnd.uniform(-0.04, 0.04)
            if uc + w / 2 > span / 2:
                break
            if zc + h / 2 > ztop:
                h = 2 * (ztop - zc)
            if not any(a - gap < uc + w / 2 and uc - w / 2 < b + gap and c - gap < zc + h / 2 and zc - h / 2 < d + gap for a, b, c, d in avoid):
                study(p, uc, zc, w, h, rnd)
                n += 1
            u += w + gap * rnd.uniform(0.8, 1.4)
    return p.done()


def blade_sign(B, x, y, z, yaw, cell, w=0.9, zc=2.7, arm=0.12, bracket="CT_Steel", back="CT_PlasterRed"):
    """[wall] A sign standing out of the wall on a bracket, read from both ways along the street: a plate in `back`
    with the atlas cell on both faces (3 mm apart), the wall at local y = 0, the plate in the plane x = 0 out to -y."""
    p = kit._P(B, x, y, z, yaw, "blade_sign")
    p.kind = "wall"
    u0, v0, u1, v1 = kit._uvrect(cell)
    h = w * (v1 - v0) / max(1e-6, (u1 - u0))
    y0, y1 = -arm, -arm - w
    p.box(bracket, -0.02, 0.02, y1 - 0.02, 0.0, zc + h / 2 + 0.02, zc + h / 2 + 0.05, f="xXyYzZ")
    p.box(bracket, -0.03, 0.03, -0.02, 0.0, zc + h / 2 - 0.08, zc + h / 2 + 0.08, f="xXyZz")
    p.box(back, -0.012, 0.012, y1, y0, zc - h / 2, zc + h / 2, f="yYzZ")
    p.m.face(kit.ATLAS_SLOT, [(-0.0135, y0, zc - h / 2), (-0.0135, y1, zc - h / 2), (-0.0135, y1, zc + h / 2), (-0.0135, y0, zc + h / 2)],
             [(u0, v0), (u1, v0), (u1, v1), (u0, v1)])
    p.m.face(kit.ATLAS_SLOT, [(0.0135, y1, zc - h / 2), (0.0135, y0, zc - h / 2), (0.0135, y0, zc + h / 2), (0.0135, y1, zc + h / 2)],
             [(u0, v0), (u1, v0), (u1, v1), (u0, v1)])
    return p.done()


def bedspread(B, x, y, z, yaw, cell="fabric_2", w=1.0, y0=-1.0, y1=0.34, top=0.52, side="CT_PlasterGreen", drop=0.2, solid=False):
    """[prop] A patterned spread over a kit.bed (same x, y, yaw as the bed): the atlas cell on top from the bed's local
    y0 to y1 at `top`, plain sides hanging `drop`."""
    p = kit._P(B, x, y, z, yaw, "bedspread")
    p.kind = "hung"
    hw = w / 2
    p.card_top(cell, -hw, hw, y0, y1, top, turn=1)
    for s in (-1, 1):
        q = [(s * hw, y0, top), (s * hw, y1, top), (s * (hw + 0.02), y1, top - drop), (s * (hw + 0.02), y0, top - drop)]
        p.face(side, q if s > 0 else q[::-1])
    p.face(side, [(-hw, y0, top), (hw, y0, top), (hw + 0.02, y0 - 0.02, top - drop), (-hw - 0.02, y0 - 0.02, top - drop)][::-1])
    return p.done()
