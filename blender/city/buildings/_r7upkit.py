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


# ================================================================================================ leap pass (2026-12-22, round 3)
# Room finishes: painted / papered walls with a dado and a picture rail, plank and tiled floors. Everything goes straight into B.detail (no kit item: finishes are not furniture, the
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


def sconce(B, x, y, z=0.0, yaw=0.0, zc=1.8, shade="CT_PlasterYellow", solid=False):
    """[wall] A wall bracket lamp with a fabric bell shade (decor: light=False everywhere)."""
    p = kit._P(B, x, y, z, yaw, "sconce")
    p.kind = "wall"
    p.lathe(BRASS, 0, -0.01, [(0.05, zc - 0.06), (0.05, zc + 0.06)], 6, top=False)
    p.rod(BRASS, (0, -0.02, zc), (0, -0.16, zc + 0.1), 0.014, 4)
    p.lathe(shade, 0, -0.17, [(0.11, zc + 0.08), (0.08, zc + 0.2), (0.05, zc + 0.25)], 8, top=False)
    p.lathe("CT_Opal", 0, -0.17, [(0.1, zc + 0.085), (0.0, zc + 0.09)], 8, top=False)
    return p.done()


# ================================================================================================ round 6 (2026-12-22)
# Floors of boards or tiles, lamps retuned (never added). Wall bands default to 2 mm off the wall here (posters stand 4 mm off it: no z-fight).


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
