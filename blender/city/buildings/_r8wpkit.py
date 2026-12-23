"""Private surfaces and pieces of the round-8 look pass ("wavepier") over the Wave arcade's records shop, bookshop and
fabrics/toys shop, and the pier lighthouse's keeper's room, working room and lamp gallery: each room told by who runs it
and who comes there, through wall finishes, floor zones, wear where people stand and sit, and the light of the trade
first, objects second.

Copied and adapted from _r7pubkit.py and _homes6kit.py (never import another private kit: the branch merges on its own).
Walls are POLYLINES of floor points (x, y) in the building frame with the room on the LEFT of the direction of travel
(a counter-clockwise polygon walks round its inside), dressed segment by segment with a continuous pattern. Finishes go
straight into B.detail (no kit item) with materials the building's detail already carries (no new draw calls); kit
pieces follow interior_kit's conventions (kit._P: (x, y) the middle of the footprint on the floor z, yaw 0 faces -y).
Only existing CT_* materials and atlas cells.

    import _r8wpkit as wk
    wk.wall(B.detail, pts, 0.0, lower="CT_PlasterGreen", dado=1.0, rail="CT_Wood", upper="CT_Paper", top=2.6)
    wk.planks_poly(B.detail, poly, 0.033, ("CT_Wood", "CT_WoodLight"), angle=90.0)      # boards clipped to a convex room
"""
import math
import random

import interior_kit as kit

STEEL, BRASS, WOOD, WOODL = "CT_Steel", "CT_Brass", "CT_Wood", "CT_WoodLight"
UP = (0.0, 0.0, 1.0)


# ------------------------------------------------------------------------------------------------ geometry helpers
def _ft(m, mat, pts, want, uvs=None):
    """A face turned so that its normal points along `want` (any winding given); slivers are dropped."""
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    ar = 0.0
    for k in range(1, len(pts) - 1):
        p_, q_ = pts[k], pts[k + 1]
        u_ = (p_[0] - a[0], p_[1] - a[1], p_[2] - a[2])
        v_ = (q_[0] - a[0], q_[1] - a[1], q_[2] - a[2])
        ar += math.sqrt((u_[1] * v_[2] - u_[2] * v_[1]) ** 2 + (u_[2] * v_[0] - u_[0] * v_[2]) ** 2
                        + (u_[0] * v_[1] - u_[1] * v_[0]) ** 2) / 2
    if ar < 2e-5:
        return
    if n[0] * want[0] + n[1] * want[1] + n[2] * want[2] < 0:
        pts = pts[::-1]
        uvs = uvs[::-1] if uvs else uvs
    if uvs:
        m.face(mat, list(pts), list(uvs))
    else:
        m.face(mat, list(pts))


def _area(poly):
    return abs(sum(poly[i][0] * poly[i - 1][1] - poly[i - 1][0] * poly[i][1] for i in range(len(poly)))) / 2


def clip_rect(poly, x0, x1, y0, y1):
    """Sutherland-Hodgman of a 2D polygon against an axis rectangle."""
    pts = list(poly)
    for k, lim, lo in ((0, x0, True), (0, x1, False), (1, y0, True), (1, y1, False)):
        if not pts:
            break
        src, pts = pts, []
        for i in range(len(src)):
            p, q = src[i], src[(i + 1) % len(src)]
            pi = p[k] >= lim if lo else p[k] <= lim
            qi = q[k] >= lim if lo else q[k] <= lim
            if pi:
                pts.append(p)
            if pi != qi:
                t = (lim - p[k]) / (q[k] - p[k])
                pts.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
    return pts


def free_rects(L, ha, hb, holes, s_off=0.0):
    """The parts of the band [0, L] x [ha, hb] outside the holes [(s0, s1, h0, h1)] (s counted from s_off), as
    rectangles merged along s (in the segment's own s, 0..L)."""
    hs = [(h[0] - s_off, h[1] - s_off, h[2], h[3]) for h in holes if h[1] - s_off > 0 and h[0] - s_off < L]
    S = sorted({0.0, L} | {min(max(t, 0.0), L) for h in hs for t in h[:2]})
    H = sorted({ha, hb} | {min(max(t, ha), hb) for h in hs for t in h[2:]})
    out = []
    for h0, h1 in zip(H, H[1:]):
        if h1 - h0 < 1e-4:
            continue
        run = None
        for s0, s1 in zip(S, S[1:]):
            if s1 - s0 < 1e-4:
                continue
            sm, hm = (s0 + s1) / 2, (h0 + h1) / 2
            if not any(h[0] < sm < h[1] and h[2] < hm < h[3] for h in hs):
                run = (run[0], s1) if run else (s0, s1)
            elif run:
                out.append((run[0], run[1], h0, h1))
                run = None
        if run:
            out.append((run[0], run[1], h0, h1))
    return out


def _segs(pts):
    """Segments of a wall polyline: (a, b, L, s_start, P(s, d, z), normal, tangent)."""
    out, s = [], 0.0
    for a, b in zip(pts, pts[1:]):
        L = math.dist(a, b)
        if L < 1e-4:
            continue
        e = ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
        n = (-e[1], e[0])

        def P(t, d, z, a=a, e=e, n=n):
            return (a[0] + e[0] * t + n[0] * d, a[1] + e[1] * t + n[1] * d, z)
        out.append((a, b, L, s, P, (n[0], n[1], 0.0), (e[0], e[1], 0.0)))
        s += L
    return out


def wall_length(pts):
    return sum(math.dist(a, b) for a, b in zip(pts, pts[1:]))


# ------------------------------------------------------------------------------------------------ walls
def band(m, pts, z0, ha, hb, fin, holes=(), off=0.004, tile=0.6):
    """Cover the wall polyline pts (room on the left) from z0 + ha to z0 + hb, `off` in front of it, with paint (a CT_
    material) or a paper (an atlas cell every `tile` m, continuous along the whole polyline); holes [(s0, s1, h0, h1)]
    in metres along the polyline stay open."""
    for a, b, L, s_at, P, wn, we in _segs(pts):
        for s0, s1, h0, h1 in free_rects(L, ha, hb, holes, s_at):
            rect = [(s0, h0), (s1, h0), (s1, h1), (s0, h1)]
            if fin.startswith("CT_"):
                _ft(m, fin, [P(s, off, z0 + h) for s, h in rect], wn)
                continue
            cu0, cv0, cu1, cv1 = kit._uvrect(fin)
            g0, g1 = s_at + s0, s_at + s1                   # global s
            for i in range(int(math.floor(g0 / tile + 1e-6)), int(math.ceil(g1 / tile - 1e-6))):
                for j in range(int(math.floor(h0 / tile + 1e-6)), int(math.ceil(h1 / tile - 1e-6))):
                    cell = clip_rect([(s_at + s, h) for s, h in rect], i * tile, (i + 1) * tile, j * tile, (j + 1) * tile)
                    if len(cell) < 3 or _area(cell) < 1e-5:
                        continue
                    uvs = [(cu1 - (cu1 - cu0) * (g - i * tile) / tile, cv0 + (cv1 - cv0) * (h - j * tile) / tile) for g, h in cell]
                    _ft(m, kit.ATLAS_SLOT, [P(g - s_at, off, z0 + h) for g, h in cell], wn, uvs)


def strip(m, pts, z0, h, t, d, mat, holes=(), bottom=True, ends=True, off=0.0):
    """A moulding (dado rail, skirting, a frieze edge) along the polyline: from z0 + h up t, standing d out of the wall
    (front, top and bottom faces, end caps where it stops at a hole or the polyline's end)."""
    segs = _segs(pts)
    for k, (a, b, L, s_at, P, wn, we) in enumerate(segs):
        for sa, sb, h0, h1 in free_rects(L, h, h + t, holes, s_at):
            za, zb = z0 + h0, z0 + h1
            _ft(m, mat, [P(sa, off + d, za), P(sb, off + d, za), P(sb, off + d, zb), P(sa, off + d, zb)], wn)
            _ft(m, mat, [P(sa, off, zb), P(sb, off, zb), P(sb, off + d, zb), P(sa, off + d, zb)], UP)
            if bottom:
                _ft(m, mat, [P(sa, off, za), P(sb, off, za), P(sb, off + d, za), P(sa, off + d, za)], (0.0, 0.0, -1.0))
            if ends:
                for s, sg, edge in ((sa, -1.0, k == 0), (sb, 1.0, k == len(segs) - 1)):
                    inner = 1e-3 < s < L - 1e-3
                    if inner or edge:
                        _ft(m, mat, [P(s, off, za), P(s, off + d, za), P(s, off + d, zb), P(s, off, zb)],
                            (we[0] * sg, we[1] * sg, 0.0))


def boarding(m, pts, z0, h, mats, w=0.12, holes=(), off=0.006, seed=0, h0=0.0):
    """Vertical tongue-and-groove boards from z0 + h0 up to z0 + h along the polyline, a dark line between the boards."""
    rnd = random.Random(seed)
    for a, b, L, s_at, P, wn, we in _segs(pts):
        for s0, s1, ha, hb in free_rects(L, h0, h, holes, s_at):
            s = s0
            while s < s1 - 0.01:
                e = min(s + w, s1)
                _ft(m, rnd.choice(mats), [P(s + 0.002, off, z0 + ha), P(e - 0.002, off, z0 + ha), P(e - 0.002, off, z0 + hb),
                                          P(s + 0.002, off, z0 + hb)], wn)
                s = e
            _ft(m, "CT_ConcreteDark", [P(s0, off - 0.003, z0 + ha), P(s1, off - 0.003, z0 + ha), P(s1, off - 0.003, z0 + hb),
                                       P(s0, off - 0.003, z0 + hb)], wn)


def tile_lines(m, pts, z0, h0, h1, size=0.15, w=0.006, mat="CT_PlasterGrey", holes=(), off=0.0062):
    """Grout lines over a tiled dado (a painted band from h0 to h1): horizontal joints every `size` and vertical ones
    every `size` along the polyline, 2 mm in front of the tiles."""
    for a, b, L, s_at, P, wn, we in _segs(pts):
        for s0, s1, ha, hb in free_rects(L, h0, h1, holes, s_at):
            hz = ha + size
            while hz < hb - 0.02:
                _ft(m, mat, [P(s0, off, z0 + hz - w / 2), P(s1, off, z0 + hz - w / 2), P(s1, off, z0 + hz + w / 2),
                             P(s0, off, z0 + hz + w / 2)], wn)
                hz += size
            g = math.ceil((s_at + s0) / size + 1e-6) * size
            while g < s_at + s1 - 0.02:
                s = g - s_at
                _ft(m, mat, [P(s - w / 2, off, z0 + ha), P(s + w / 2, off, z0 + ha), P(s + w / 2, off, z0 + hb),
                             P(s - w / 2, off, z0 + hb)], wn)
                g += size


def wall(m, pts, z0, lower=None, upper=None, dado=1.0, top=None, rail=None, skirt=None, holes=(), tile=0.6,
         board=None, seed=0, frieze=None, grout=None, off=0.002, rail_holes=()):
    """A wall dressed: `lower` (paint or paper) up to the dado, `upper` from the dado to `top`, a rail on the dado line,
    a skirting, board=(mats, w) boarding instead of the lower paint, frieze=(z_from, z_to, fin) a band higher up,
    grout=(size, mat) tile joints over the lower band; rail_holes: more holes for the rail, the grout and the frieze only
    (where posters and boards hang: the paint runs on behind them, the mouldings break round them)."""
    rh = list(holes) + list(rail_holes)
    if board:
        boarding(m, pts, z0, dado, board[0], w=board[1], holes=holes, seed=seed, off=off + 0.002)
    elif lower:
        band(m, pts, z0, 0.0, dado, lower, holes, off=off, tile=tile)
        if grout:
            tile_lines(m, pts, z0, 0.0, dado, size=grout[0], mat=grout[1], holes=rh, off=off + 0.0022)
    if upper and top:
        band(m, pts, z0, dado if (lower or board) else 0.0, top, upper, holes, off=off, tile=tile)
    if frieze:
        band(m, pts, z0, frieze[0], frieze[1], frieze[2], rh, off=off, tile=tile)
    if rail and (lower or board):
        strip(m, pts, z0, dado - 0.02, 0.05, 0.024 + (0.006 if board else 0.0), rail, rh, off=0.0)
    if skirt:
        strip(m, pts, z0, 0.0, 0.1, 0.02 + (0.008 if board else 0.0), skirt, rh, bottom=False, off=0.0)


# ------------------------------------------------------------------------------------------------ floors
def cells(m, P, rect, z, cell=None, mats=None, size=0.6, gap=0.0, seed=0, skip=None, under=None):
    """Tiles over the rectangle (u0, v0, u1, v1) of a floor frame P(u, v) -> (x, y) (a sheared frame follows a curved
    wall) at height z: an atlas cell per tile (lino, a patterned tile) or random CT_ mats (quarry tiles, a chequer
    when mats has two entries and seed < 0); gap leaves joints showing `under` (a face 1.5 mm below) or the floor.
    skip(u, v) -> True leaves a tile out (a counter's foot, a worn hole)."""
    rnd = random.Random(seed)
    u0, v0, u1, v1 = rect
    if cell:
        cu0, cv0, cu1, cv1 = kit._uvrect(cell)
    i = 0
    u = u0
    while u < u1 - 1e-4:
        ub = min(u1, u0 + (i + 1) * size)
        j = 0
        v = v0
        while v < v1 - 1e-4:
            vb = min(v1, v0 + (j + 1) * size)
            if not (skip and skip((u + ub) / 2, (v + vb) / 2)):
                g = gap / 2
                q = [(u + g, v + g), (ub - g, v + g), (ub - g, vb - g), (u + g, vb - g)]
                W = [(*P(a, b), z) for a, b in q]
                if cell:
                    fa, fb = (u - u0 - i * size) / size, (ub - u0 - i * size) / size
                    ga, gb = (v - v0 - j * size) / size, (vb - v0 - j * size) / size
                    U = lambda f: cu0 + (cu1 - cu0) * f
                    V = lambda f: cv0 + (cv1 - cv0) * f
                    _ft(m, kit.ATLAS_SLOT, W, UP, [(U(fa), V(ga)), (U(fb), V(ga)), (U(fb), V(gb)), (U(fa), V(gb))])
                else:
                    mat = mats[(i + j) % len(mats)] if seed < 0 else rnd.choice(mats)
                    _ft(m, mat, W, UP)
            v = vb
            j += 1
        u = ub
        i += 1
    if under and gap > 0:
        _ft(m, under, [(*P(u0, v0), z - 0.0015), (*P(u1, v0), z - 0.0015), (*P(u1, v1), z - 0.0015), (*P(u0, v1), z - 0.0015)], UP)


def border(m, P, rect, z, bw, mat):
    """A flat frame bw wide round the rectangle of the frame P at z (a tiled zone's edge, a lino's border)."""
    u0, v0, u1, v1 = rect
    for a0, a1, b0, b1 in ((u0, u1, v0, v0 + bw), (u0, u1, v1 - bw, v1), (u0, u0 + bw, v0 + bw, v1 - bw),
                           (u1 - bw, u1, v0 + bw, v1 - bw)):
        _ft(m, mat, [(*P(a0, b0), z), (*P(a1, b0), z), (*P(a1, b1), z), (*P(a0, b1), z)], UP)


def planks(m, P, rect, z, mats, w=0.14, seg=(1.4, 2.6), seed=0, along="v"):
    """Floor boards over the rectangle of the frame P at z, planks w wide running `along`, joints staggered, a dark
    layer under the seams."""
    rnd = random.Random(seed)
    u0, v0, u1, v1 = rect
    if along == "v":
        a0, a1, b0, b1 = u0, u1, v0, v1
        W = lambda a, b: (*P(a, b), z)
    else:
        a0, a1, b0, b1 = v0, v1, u0, u1
        W = lambda a, b: (*P(b, a), z)
    a = a0
    while a < a1 - 1e-3:
        e = min(a + w, a1)
        b = b0 - rnd.uniform(0.0, seg[0])
        while b < b1 - 1e-3:
            c = b + rnd.uniform(*seg)
            bb, cc = max(b, b0), min(c, b1)
            if cc - bb > 0.02:
                _ft(m, rnd.choice(mats), [W(a + 0.002, bb + 0.002), W(e - 0.002, bb + 0.002), W(e - 0.002, cc - 0.002),
                                          W(a + 0.002, cc - 0.002)], UP)
            b = c
        a = e
    _ft(m, "CT_ConcreteDark", [(*P(u0, v0), z - 0.0015), (*P(u1, v0), z - 0.0015), (*P(u1, v1), z - 0.0015),
                               (*P(u0, v1), z - 0.0015)], UP)


def blob(m, mat, x, y, z, rx, ry, n=9, seed=0, rough=0.25, yaw=0.0):
    """A flat irregular patch lying at z (a worn spot in front of a counter, a stain, flour on the tiles)."""
    rnd = random.Random(seed)
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    pts = []
    for k in range(n):
        a = 2 * math.pi * k / n
        f = 1.0 + rnd.uniform(-rough, rough)
        u, v = rx * f * math.cos(a), ry * f * math.sin(a)
        pts.append((x + u * c - v * s, y + u * s + v * c, z))
    _ft(m, mat, pts, UP)


def path(m, mat, pts, z, w=0.45, seed=0):
    """A worn path along floor points (a strip w wide, ragged edges): the polish walked off from the door to the counter."""
    rnd = random.Random(seed)
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        L = math.hypot(bx - ax, by - ay)
        if L < 1e-3:
            continue
        nx, ny = -(by - ay) / L, (bx - ax) / L
        n = max(1, int(L / 0.5))
        for k in range(n):
            t0, t1 = k / n, (k + 1) / n
            w0 = w / 2 * (0.75 + 0.25 * rnd.random())
            w1 = w / 2 * (0.75 + 0.25 * rnd.random())
            p0 = (ax + (bx - ax) * t0, ay + (by - ay) * t0)
            p1 = (ax + (bx - ax) * t1, ay + (by - ay) * t1)
            _ft(m, mat, [(p0[0] - nx * w0, p0[1] - ny * w0, z), (p1[0] - nx * w1, p1[1] - ny * w1, z),
                         (p1[0] + nx * w1, p1[1] + ny * w1, z), (p0[0] + nx * w0, p0[1] + ny * w0, z)], UP)


def ceiling(m, poly, z, mat):
    """A painted ceiling face 4 mm under the slab at z over the world polygon poly [(x, y)], facing down."""
    _ft(m, mat, [(x, y, z - 0.004) for (x, y) in poly], (0.0, 0.0, -1.0))


# ------------------------------------------------------------------------------------------------ light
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


def enamel_shade(B, x, y, ceiling_z, drop=0.9, mat="CT_PlasterGreen", r=0.26, glow="CT_Opal"):
    """[ceiling] A deep enamel factory shade on a flex (a canteen's, a laundry's): a coloured cone outside, white
    inside, an opal disc burning (decor, light=False; the room's real lamp stays where it was)."""
    p = kit._P(B, x, y, ceiling_z, 0.0, "enamel_shade")
    p.kind = "ceiling"
    p.rod(STEEL, (0, 0, -0.005), (0, 0, -drop + 0.16), 0.008, 3)
    p.lathe(STEEL, 0, 0, [(0.05, 0.0), (0.05, -0.012), (0.02, -0.022)], 6, top=False, bottom=True)
    zb = -drop
    p.lathe(mat, 0, 0, [(r, zb), (r * 0.97, zb + 0.02), (r * 0.62, zb + 0.12), (r * 0.25, zb + 0.18), (0.04, zb + 0.2)], 10,
            top=True)
    p.lathe("CT_SteelWhite", 0, 0, [(r * 0.94, zb + 0.004), (r * 0.6, zb + 0.11), (0.0, zb + 0.15)], 10, top=False)
    p.lathe(glow, 0, 0, [(0.07, zb + 0.06), (0.0, zb + 0.065)], 8, top=False)
    return p.done(pin=(-r, r, -r, r, -drop, 0.0))


def tube_light(B, x, y, ceiling_z, yaw=0.0, L=1.25, drop=0.25):
    """[ceiling] A bare fluorescent batten on two rods (the laundry's, the bank's back office): a white channel and the
    opal tube under it (decor)."""
    p = kit._P(B, x, y, ceiling_z, yaw, "tube_light")
    p.kind = "ceiling"
    for s in (-L / 2 + 0.12, L / 2 - 0.12):
        p.rod(STEEL, (s, 0, -0.005), (s, 0, -drop + 0.04), 0.006, 3)
    p.box("CT_SteelWhite", -L / 2, L / 2, -0.05, 0.05, -drop, -drop + 0.05)
    p.box("CT_Opal", -L / 2 + 0.04, L / 2 - 0.04, -0.025, 0.025, -drop - 0.03, -drop, f="xXyYz")
    return p.done(pin=(-L / 2, L / 2, -0.05, 0.05, -drop - 0.03, 0.0))


# ------------------------------------------------------------------------------------------------ life (props)
def mug(B, x, y, z=0.0, yaw=0.0, mat="CT_TileWhite", solid=False):
    """[prop] An enamel mug with a handle, tea in it."""
    p = kit._P(B, x, y, z, yaw, "mug")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.038, 0.0), (0.04, 0.09)], 6, top=False, bottom=False)
    p.lathe("CT_Wood", 0, 0, [(0.037, 0.075), (0.0, 0.076)], 6, top=False)
    p.tube(mat, [(0.04, 0, 0.07), (0.065, 0, 0.065), (0.065, 0, 0.025), (0.04, 0, 0.02)], 0.012, 3)
    return p.done()


def thermos(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed", solid=False):
    """[prop] A vacuum flask: painted body, aluminium shoulder and the cup screwed on as the lid."""
    p = kit._P(B, x, y, z, yaw, "thermos")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.045, 0.0), (0.05, 0.02), (0.05, 0.24)], 8, top=False)
    p.lathe("CT_Aluminium", 0, 0, [(0.05, 0.24), (0.035, 0.27), (0.04, 0.33), (0.0, 0.335)], 8, top=False)
    return p.done()


def cardigan(B, x, y, z, yaw=0.0, mat="CT_PlasterGreen", w=0.4, hang=0.32, solid=False):
    """[hung] A knitted cardigan over a chair back or a hook rail: (x, y, z) the top edge, two sleeves dangling."""
    p = kit._P(B, x, y, z, yaw, "cardigan")
    p.kind = "hung"
    t = 0.03
    p.box(mat, -w / 2, w / 2, -t - 0.02, -0.02, -hang, 0.01)
    p.box(mat, -w / 2, w / 2, 0.02, 0.02 + t, -hang * 0.8, 0.01)
    p.box(mat, -w / 2, w / 2, -0.02 - t, 0.02 + t, 0.0, 0.025, f="xXyYZ")
    for s in (-1, 1):
        p.rod(mat, (s * (w / 2 - 0.04), -0.05, -0.02), (s * (w / 2 - 0.02), -0.08, -hang - 0.12), 0.05, 4)
    return p.done()


def apron_hooks(B, x, y, z=0.0, yaw=0.0, zc=1.65, items=(("CT_TileWhite", 0.75), ("CT_PlasterRed", 0.6)), w=0.7,
                solid=False):
    """[wall] A board of hooks on the wall with work clothes hanging (aprons, a white coat, a cap): items =
    [(material, length)], the board's back on the wall (y local 0), hanging toward -y."""
    p = kit._P(B, x, y, z, yaw, "apron_hooks")
    p.kind = "wall"
    p.box(WOOD, -w / 2, w / 2, -0.025, 0.0, zc - 0.05, zc + 0.05)
    n = len(items)
    for k, (mat, ln) in enumerate(items):
        sx = -w / 2 + w * (k + 0.5) / n
        p.box(BRASS, sx - 0.01, sx + 0.01, -0.07, -0.025, zc - 0.01, zc + 0.01)
        p.box(mat, sx - 0.13, sx + 0.13, -0.075, -0.045, zc - ln, zc - 0.02)
        p.box(mat, sx - 0.15, sx + 0.15, -0.08, -0.04, zc - ln, zc - ln + 0.05)
        p.box(mat, sx - 0.06, sx + 0.06, -0.072, -0.05, zc - 0.03, zc + 0.03)
    return p.done(top=zc + 0.05)


def mop_bucket(B, x, y, z=0.0, yaw=0.0, solid=False):
    """[floor] A galvanised bucket with a mop leaning out of it (the cleaner's corner)."""
    p = kit._P(B, x, y, z, yaw, "mop_bucket")
    p.kind = "prop"
    p.lathe("CT_Aluminium", 0, 0, [(0.13, 0.0), (0.16, 0.3)], 10, top=False, bottom=True)
    p.lathe("CT_Steel", 0, 0, [(0.15, 0.22), (0.0, 0.225)], 10, top=False)
    p.rod("CT_WoodLight", (0.0, 0.0, 0.15), (0.05, 0.22, 1.35), 0.026, 4)
    p.loft("CT_PlasterGrey", [kit._ring_rect(-0.1, 0.1, -0.06, 0.06, 0.12), kit._ring_rect(-0.05, 0.05, -0.03, 0.03, 0.28)],
           top=True)
    return p.done(footprint=(-0.16, 0.16, -0.16, 0.16))


def tray_stack(B, x, y, z, yaw=0.0, n=6, mat="CT_PlasterBlue", solid=False):
    """[prop] Canteen trays in a stack (0.45 x 0.33)."""
    p = kit._P(B, x, y, z, yaw, "tray_stack")
    p.kind = "prop"
    for k in range(n):
        zz = k * 0.018
        p.box(mat if k % 3 else "CT_PlasterGrey", -0.225, 0.225, -0.165, 0.165, zz, zz + 0.014)
    return p.done(top=n * 0.018)


def bread_loaves(B, x, y, z, yaw=0.0, n=4, seed=0, solid=False):
    """[prop] A row of round loaves and batons on a tray (the bakery's window, the counter)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "loaves")
    p.kind = "prop"
    p.box("CT_WoodLight", -0.06 - 0.13 * n / 2, 0.06 + 0.13 * n / 2, -0.15, 0.15, 0.0, 0.015)
    for k in range(n):
        cx = -0.13 * (n - 1) / 2 + 0.13 * k
        if rnd.random() < 0.5:
            p.lathe("CT_PlasterYellow", cx, 0, [(0.06, 0.015), (0.065, 0.04), (0.045, 0.075), (0.0, 0.085)], 7, top=False)
        else:
            p.box("CT_PlasterYellow", cx - 0.05, cx + 0.05, -0.13, 0.13, 0.015, 0.065)
            p.box("CT_Wood", cx - 0.045, cx + 0.045, -0.12, 0.12, 0.065, 0.075, f="Z")
    return p.done(top=0.085)


def flour_sacks(B, x, y, z=0.0, yaw=0.0, n=3, seed=0, solid=False):
    """[floor] Flour sacks leaning in a heap (paper sacks, tied tops)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "flour_sacks")
    p.kind = "prop"
    for k in range(n):
        cx = -0.25 * (n - 1) / 2 + 0.25 * k + rnd.uniform(-0.03, 0.03)
        h = 0.55 + rnd.uniform(-0.06, 0.05)
        p.loft("CT_Paper", [kit._ring_rect(cx - 0.15, cx + 0.15, -0.11, 0.11, 0.0),
                            kit._ring_rect(cx - 0.16, cx + 0.16, -0.12, 0.12, h * 0.5),
                            kit._ring_rect(cx - 0.11, cx + 0.11, -0.07, 0.07, h)], top=True)
        p.box("CT_PlasterRed", cx - 0.1, cx + 0.1, -0.123, -0.118, h * 0.35, h * 0.55, f="y")
    return p.done(footprint=(-0.25 * n / 2 - 0.05, 0.25 * n / 2 + 0.05, -0.13, 0.13))


def coat_stand(B, x, y, z=0.0, yaw=0.0, coats=("CT_PlasterGrey", "CT_Leather"), hat="CT_ConcreteDark", solid=False):
    """[floor] A bentwood coat stand with a coat or two and a hat on it."""
    p = kit._P(B, x, y, z, yaw, "coat_stand")
    p.kind = "floor"
    p.cyl(WOOD, 0, 0, 0.0, 1.75, 0.022, 6)
    for k in range(3):
        a = 2 * math.pi * k / 3
        p.rod(WOOD, (0, 0, 0.28), (0.26 * math.cos(a), 0.26 * math.sin(a), 0.0), 0.022, 4)
        p.rod(WOOD, (0, 0, 1.6), (0.17 * math.cos(a + 1.0), 0.17 * math.sin(a + 1.0), 1.72), 0.018, 4)
    for k, mat in enumerate(coats):
        a = 2 * math.pi * k / 3 + 1.0
        cx, cy = 0.13 * math.cos(a), 0.13 * math.sin(a)
        p.loft(mat, [kit._ring_rect(cx - 0.2, cx + 0.2, cy - 0.1, cy + 0.1, 0.75), kit._ring_rect(cx - 0.17, cx + 0.17, cy - 0.08, cy + 0.08, 1.45),
                     kit._ring_rect(cx - 0.06, cx + 0.06, cy - 0.04, cy + 0.04, 1.62)], top=True, bottom=True)
    if hat:
        p.lathe(hat, 0, 0, [(0.16, 1.76), (0.15, 1.78), (0.1, 1.79), (0.09, 1.86), (0.0, 1.87)], 8, top=False, bottom=True)
    return p.done(footprint=(-0.27, 0.27, -0.27, 0.27))


def chalk_slate(B, x, y, z=0.0, yaw=0.0, zc=1.6, w=0.55, h=0.42, cell="price_1", frame=WOOD, solid=False):
    """[wall] A framed price slate from an atlas cell (the day's bread, the bank's rates)."""
    p = kit._P(B, x, y, z, yaw, "slate")
    p.kind = "wall"
    p.box(frame, -w / 2 - 0.03, w / 2 + 0.03, -0.02, 0.0, zc - h / 2 - 0.03, zc + h / 2 + 0.03)
    p.card_front(cell, -w / 2, w / 2, zc - h / 2, zc + h / 2, -0.022)
    return p.done(top=zc + h / 2 + 0.03)


def hung_holes(B, pts, maxd=0.15, pad=0.03, kinds=("wall",), skip=()):
    """Holes [(s0, s1, z0, z1)] along the wall polyline pts where wall pieces already hang on it (posters, boards,
    clocks): a rail or grout drawn later breaks round them instead of running across their faces."""
    out = []
    for it in getattr(B, "kit_items", []):
        if it["kind"] not in kinds or it["name"] in skip:
            continue
        cx = sum(p[0] for p in it["foot"]) / len(it["foot"])
        cy = sum(p[1] for p in it["foot"]) / len(it["foot"])
        for a, b, L, s_at, P, wn, we in _segs(pts):
            t = (cx - a[0]) * we[0] + (cy - a[1]) * we[1]
            d = (cx - a[0]) * wn[0] + (cy - a[1]) * wn[1]
            if -0.05 <= t <= L + 0.05 and -0.05 <= d <= maxd:
                ts = [(p[0] - a[0]) * we[0] + (p[1] - a[1]) * we[1] for p in it["foot"]]
                out.append((s_at + min(ts) - pad, s_at + max(ts) + pad, it["z0"] - pad, it["z1"] + pad))
                break
    return out


# ------------------------------------------------------------------------------------------------ round 8 additions
def clip_convex(pts, poly):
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


def planks_poly(m, poly, z, mats, w=0.14, seg=(1.4, 2.6), seed=0, angle=0.0, under="CT_ConcreteDark", skip=None):
    """Floor boards over a convex CCW polygon at z: planks w wide running along `angle` (degrees from +x), joints
    staggered, each board clipped to the polygon, a dark face 1.5 mm under the seams. skip(x, y) -> True leaves a board
    piece out (where a rug or a hatch lies)."""
    rnd = random.Random(seed)
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    cx = sum(p[0] for p in poly) / len(poly)
    cy = sum(p[1] for p in poly) / len(poly)
    loc = [((p[0] - cx) * c + (p[1] - cy) * s, -(p[0] - cx) * s + (p[1] - cy) * c) for p in poly]
    a0, a1 = min(p[0] for p in loc), max(p[0] for p in loc)
    b0, b1 = min(p[1] for p in loc), max(p[1] for p in loc)
    W = lambda a, b: (cx + a * c - b * s, cy + a * s + b * c)
    b = b0
    while b < b1 - 1e-3:
        e = min(b + w, b1)
        a = a0 - rnd.uniform(0.0, seg[0])
        while a < a1 - 1e-3:
            q = a + rnd.uniform(*seg)
            aa, qq = max(a, a0), min(q, a1)
            if qq - aa > 0.02:
                quad = [W(aa + 0.002, b + 0.002), W(qq - 0.002, b + 0.002), W(qq - 0.002, e - 0.002), W(aa + 0.002, e - 0.002)]
                piece = clip_convex(quad, poly)
                if len(piece) >= 3 and _area(piece) > 1e-4:
                    mx = sum(p[0] for p in piece) / len(piece)
                    my = sum(p[1] for p in piece) / len(piece)
                    if not (skip and skip(mx, my)):
                        _ft(m, rnd.choice(mats), [(x, y, z) for x, y in piece], UP)
            a = q
        b = e
    if under:
        _ft(m, under, [(x, y, z - 0.0015) for x, y in poly], UP)


def sector_poly(cx, cy, r0, r1, a0, a1, n=4):
    """An annular sector (degrees) as a polygon: the outer arc CCW, the inner arc back."""
    out = [(cx + r1 * math.cos(math.radians(a0 + (a1 - a0) * k / n)), cy + r1 * math.sin(math.radians(a0 + (a1 - a0) * k / n)))
           for k in range(n + 1)]
    out += [(cx + r0 * math.cos(math.radians(a1 - (a1 - a0) * k / n)), cy + r0 * math.sin(math.radians(a1 - (a1 - a0) * k / n)))
            for k in range(n + 1)]
    return out


def deck_ring(m, cx, cy, r0, r1, z, mats, n=48, rings=3, seed=0, gaps=()):
    """A round deck of boards laid in rings round the axis (the lamp gallery's teak over the concrete): `rings` rows of
    boards between r0 and r1, n boards a turn, joints staggered row by row; gaps [(a0, a1)] degrees stay bare."""
    rnd = random.Random(seed)
    dr = (r1 - r0) / rings
    for j in range(rings):
        ra, rb = r0 + j * dr + 0.004, r0 + (j + 1) * dr - 0.004
        off = rnd.uniform(0.0, 360.0 / n)
        for k in range(n):
            a0 = off + 360.0 * k / n + 0.12
            a1 = off + 360.0 * (k + 1) / n - 0.12
            am = ((a0 + a1) / 2) % 360.0
            if any((am - g0) % 360.0 < (g1 - g0) % 360.0 for g0, g1 in gaps):
                continue
            poly = sector_poly(cx, cy, ra, rb, a0, a1, n=2)
            _ft(m, rnd.choice(mats), [(x, y, z) for x, y in poly], UP)


def radial_beams(m, cx, cy, r0, r1, z, n=16, a0=0.0, w=0.1, h=0.12, mat="CT_Wood"):
    """Deckhead beams under a round ceiling at z: n beams from r0 to r1 like the spokes of a wheel (bottom and both
    sides, no top: they sit on the ceiling)."""
    for k in range(n):
        a = math.radians(a0 + 360.0 * k / n)
        e, nn = (math.cos(a), math.sin(a)), (-math.sin(a), math.cos(a))
        P = lambda r, s, zz: (cx + e[0] * r + nn[0] * s, cy + e[1] * r + nn[1] * s, zz)
        zb = z - h
        _ft(m, mat, [P(r0, -w / 2, zb), P(r1, -w / 2, zb), P(r1, w / 2, zb), P(r0, w / 2, zb)], (0.0, 0.0, -1.0))
        for sg in (-1, 1):
            _ft(m, mat, [P(r0, sg * w / 2, zb), P(r1, sg * w / 2, zb), P(r1, sg * w / 2, z), P(r0, sg * w / 2, z)],
                (nn[0] * sg, nn[1] * sg, 0.0))
        _ft(m, mat, [P(r0, -w / 2, zb), P(r0, w / 2, zb), P(r0, w / 2, z), P(r0, -w / 2, z)], (-e[0], -e[1], 0.0))


def ring_ceiling(m, cx, cy, r0, r1, z, mat, n=32):
    """A painted annulus 4 mm under a round ceiling slab at z, facing down."""
    for k in range(n):
        poly = sector_poly(cx, cy, r0, r1, 360.0 * k / n, 360.0 * (k + 1) / n, n=1)
        _ft(m, mat, [(x, y, z - 0.004) for x, y in poly], (0.0, 0.0, -1.0))


def bulkhead(B, x, y, ceiling_z, r=0.13, mat="CT_Brass", glow="CT_Opal", drop=0.0):
    """[ceiling] A ship's bulkhead light under the deckhead: a cast brass rim, an opal dome and four cage bars over it
    (decor: the room's real lamp stays where it is). drop > 0 hangs it on a short conduit."""
    p = kit._P(B, x, y, ceiling_z, 0.0, "bulkhead")
    p.kind = "ceiling"
    zt = -drop
    if drop > 0:
        p.rod(STEEL, (0, 0, -0.004), (0, 0, zt), 0.014, 4)
    p.lathe(mat, 0, 0, [(r + 0.03, zt - 0.004), (r + 0.03, zt - 0.03), (r, zt - 0.04)], 10, top=True, bottom=False)
    p.lathe(glow, 0, 0, [(r, zt - 0.035), (r * 0.85, zt - 0.09), (r * 0.45, zt - 0.13), (0.0, zt - 0.14)], 10, top=False)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        ca, sa = math.cos(a), math.sin(a)
        p.tube(mat, [(r * 1.04 * ca, r * 1.04 * sa, zt - 0.035), (r * 0.92 * ca, r * 0.92 * sa, zt - 0.1),
                     (r * 0.5 * ca, r * 0.5 * sa, zt - 0.15), (0.0, 0.0, zt - 0.158)], 0.008, 3)
    return p.done(pin=(-r - 0.03, r + 0.03, -r - 0.03, r + 0.03, zt - 0.16, 0.0))


def cone_pendant(B, x, y, ceiling_z, drop=0.7, r=0.2, mat="CT_PlasterRed", inner="CT_SteelWhite", glow="CT_Opal", flex="CT_Steel"):
    """[ceiling] A wide shallow enamel cone on a long flex (the record shop's: a coloured shade, white inside, the
    bulb glowing; decor, light=False)."""
    p = kit._P(B, x, y, ceiling_z, 0.0, "cone_pendant")
    p.kind = "ceiling"
    p.rod(flex, (0, 0, -0.005), (0, 0, -drop + 0.1), 0.006, 3)
    p.lathe(BRASS, 0, 0, [(0.04, 0.0), (0.04, -0.012), (0.015, -0.02)], 6, top=False, bottom=True)
    zb = -drop
    p.lathe(mat, 0, 0, [(r, zb), (r * 0.7, zb + 0.06), (0.05, zb + 0.13), (0.02, zb + 0.14)], 10, top=True)
    p.lathe(inner, 0, 0, [(r * 0.96, zb + 0.003), (r * 0.68, zb + 0.058), (0.0, zb + 0.11)], 10, top=False)
    p.lathe(glow, 0, 0, [(0.045, zb + 0.03), (0.05, zb + 0.06), (0.0, zb + 0.08)], 8, top=False)
    return p.done(pin=(-r, r, -r, r, zb, 0.0))


def neon_line(m, pts, z, w=0.022, d=0.03, mat="CT_Neon", off=0.008):
    """A neon tube run along a wall polyline (room on the left) at height z (decor: CT_Neon glows by itself): a square
    tube `off` in front of the wall on little standoffs."""
    for a, b, L, s_at, P, wn, we in _segs(pts):
        za, zb = z - w / 2, z + w / 2
        _ft(m, mat, [P(0.0, off + d, za), P(L, off + d, za), P(L, off + d, zb), P(0.0, off + d, zb)], wn)
        _ft(m, mat, [P(0.0, off, zb), P(L, off, zb), P(L, off + d, zb), P(0.0, off + d, zb)], UP)
        _ft(m, mat, [P(0.0, off, za), P(L, off, za), P(L, off + d, za), P(0.0, off + d, za)], (0.0, 0.0, -1.0))


def throw(B, x, y, z, yaw=0.0, w=0.95, d=0.5, drop=0.22, mat="CT_PlasterRed", stripe="CT_PlasterYellow", solid=False):
    """[hung] A folded woollen blanket across the foot of a bed or an armchair's seat: (x, y, z) the middle of its top,
    w across, d deep, falling `drop` over both sides along x, two stripes."""
    p = kit._P(B, x, y, z, yaw, "throw")
    p.kind = "hung"
    t = 0.035
    hw, hd = w / 2, d / 2
    p.cushion(mat, -hw, hw, -hd, hd, -0.004, t, 0.008)
    for s in (-1, 1):
        x0, x1 = (hw + 0.004, hw + 0.03) if s > 0 else (-hw - 0.03, -hw - 0.004)
        p.box(mat, x0, x1, -hd, hd, -drop, t * 0.6, f=("XyYz" if s > 0 else "xyYz"))
    for v in (-hd * 0.55, hd * 0.45):
        p.box(stripe, -hw + 0.01, hw - 0.01, v, v + 0.05, t - 0.003, t + 0.003, f="Z")
    return p.done()


def runner(B, x, y, z=0.0, yaw=0.0, w=0.8, d=2.6, cell="fabric_2", border="CT_PlasterRed", solid=False):
    """[flat] A long runner: an atlas pattern repeated along it (square repeats), a plain border."""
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


def quilt(B, x, y, z=0.0, yaw=0.0, size="single", cell="fabric_1", side="CT_PlasterBlue", fold="CT_TileWhite",
          reach=None, solid=False):
    """[hung] A bedspread over a kit.bed placed at (x, y, z, yaw) with the same size: an atlas pattern over the blanket's
    top, plain `side` drops on both long sides and the foot, a turned-down band at the head."""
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
    for s in (-1, 1):
        xo = s * hw
        _ft(p.m, side, [(xo, y0, zt), (xo, y1, zt), (xo, y1, 0.28), (xo, y0, 0.28)], (s, 0.0, 0.0))
    _ft(p.m, side, [(-hw, y0, zt), (hw, y0, zt), (hw, y0, 0.28), (-hw, y0, 0.28)], (0.0, -1.0, 0.0))
    p.box(fold, -hw, hw, y1 - 0.004, y1 + 0.14, zt - 0.03, zt + 0.006, f="yYZ")
    return p.done(pin=(-hw, hw, y0, y1 + 0.14, 0.28, zt + 0.006))


def wall_hanging(B, x, y, z=0.0, yaw=0.0, cell="rug_1", w=1.3, h=1.8, zc=2.8, fringe="CT_PlasterYellow", back="CT_PlasterRed",
                 solid=False):
    """[wall] A woven hanging (a rug cell) on a wooden rod with tassels along the bottom."""
    p = kit._P(B, x, y, z, yaw, "wall_hanging")
    p.kind = "wall"
    z0, z1 = zc - h / 2, zc + h / 2
    p.rod(WOOD, (-w / 2 - 0.1, -0.05, z1 + 0.03), (w / 2 + 0.1, -0.05, z1 + 0.03), 0.04, 6)
    p.card(cell, (-w / 2, -0.03, z0), (w / 2, -0.03, z0), (w / 2, -0.03, z1), (-w / 2, -0.03, z1))
    p.box(back, -w / 2, w / 2, -0.027, -0.01, z0, z1, f="xXZz")
    for k in range(9):
        u = -w / 2 + 0.06 + (w - 0.12) * k / 8
        _ft(p.m, fringe, [(u - 0.025, -0.032, z0), (u + 0.025, -0.032, z0), (u + 0.012, -0.032, z0 - 0.12), (u - 0.012, -0.032, z0 - 0.12)],
            (0, -1, 0))
    return p.done()


def work_lamp(B, x, y, z, yaw=0.0, mat="CT_Steel", solid=False):
    """[prop] A hard angle-poise work lamp at a table's back edge (decor, light=False): base, two arms, a cone shade
    looking down, its opal disc burning."""
    p = kit._P(B, x, y, z, yaw, "work_lamp")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.07, 0.0), (0.07, 0.03), (0.02, 0.04)], 8, top=True)
    p.rod(mat, (0, 0, 0.03), (0, -0.08, 0.42), 0.016, 4)
    p.rod(mat, (0, -0.08, 0.42), (0, -0.34, 0.5), 0.014, 4)
    p.lathe(mat, 0, -0.38, [(0.03, 0.52), (0.06, 0.47), (0.095, 0.39)], 8, top=True)
    p.lathe("CT_Opal", 0, -0.38, [(0.09, 0.392), (0.0, 0.395)], 8, top=False)
    return p.done(footprint=(-0.07, 0.07, -0.07, 0.07))


def clock_only(B, x, y, z=0.0, yaw=0.0, **kw):
    """kit.wall_clock as decor only (the kit adds a readable thing kit_clock_<n> with every clock: dropped)."""
    n0 = len(B.things)
    r = kit.wall_clock(B, x, y, z, yaw, **kw)
    del B.things[n0:]
    return r


def sleeve_row(B, x, y, z=0.0, yaw=0.0, zc=2.45, names=("sleeve_2", "sleeve_4", "sleeve_3", "sleeve_7"), size=0.31,
               gap=0.06, solid=False):
    """[wall] Record sleeves pinned up in a row on a narrow ledge high on the wall (the shop's own picks)."""
    p = kit._P(B, x, y, z, yaw, "sleeve_row")
    p.kind = "wall"
    n = len(names)
    W = n * size + (n - 1) * gap
    p.box(WOOD, -W / 2 - 0.04, W / 2 + 0.04, -0.06, 0.0, zc - size / 2 - 0.03, zc - size / 2 - 0.01)
    for k, nm in enumerate(names):
        u = -W / 2 + k * (size + gap)
        p.card_front(nm, u, u + size, zc - size / 2, zc + size / 2, -0.012 - 0.004 * (k % 2))
    return p.done(top=zc + size / 2)


def bolt_lean(B, x, y, z=0.0, yaw=0.0, cells=("fabric_0", "fabric_2", "fabric_5"), h=1.5, r=0.07, solid=False):
    """[floor] Fabric bolts stood on end leaning on the wall (a cardboard core in each, the cloth wound round it: atlas
    patterns on an 8-sided roll)."""
    p = kit._P(B, x, y, z, yaw, "bolt_lean")
    p.kind = "prop"
    n = len(cells)
    for k, cl in enumerate(cells):
        u = (k - (n - 1) / 2) * (2 * r + 0.02)
        lean = 0.12 + 0.04 * (k % 2)
        a, b = (u, -r - 0.02 - lean, 0.0), (u, -r - 0.02, h - 0.05 * k)
        cu0, cv0, cu1, cv1 = kit._uvrect(cl)
        segs = 8
        for j in range(segs):
            t0, t1 = 2 * math.pi * j / segs, 2 * math.pi * (j + 1) / segs
            q = []
            for (px, py, pz), tt in ((a, t0), (a, t1), (b, t1), (b, t0)):
                q.append((px + r * math.cos(tt), py + r * math.sin(tt), pz))
            uv = [(cu0 + (cu1 - cu0) * j / segs, cv0), (cu0 + (cu1 - cu0) * (j + 1) / segs, cv0),
                  (cu0 + (cu1 - cu0) * (j + 1) / segs, cv1), (cu0 + (cu1 - cu0) * j / segs, cv1)]
            mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
            tm = (t0 + t1) / 2
            _ft(p.m, kit.ATLAS_SLOT, q, (math.cos(tm), math.sin(tm), 0.0), uv)
        p.lathe("CT_Paper", b[0], b[1], [(r, b[2]), (0.025, b[2] + 0.002)], 8, top=False)
    return p.done(footprint=(-(n * (2 * r + 0.02)) / 2, (n * (2 * r + 0.02)) / 2, -2 * r - 0.2, 0.0))


def tape_measure(B, x, y, z, yaw=0.0, L=0.9, solid=False):
    """[prop] A dressmaker's tape left lying in loose loops on the counter (yellow, a brass end)."""
    p = kit._P(B, x, y, z, yaw, "tape")
    p.kind = "prop"
    pts = []
    for k in range(17):
        t = k / 16
        pts.append((L * (t - 0.5), 0.08 * math.sin(t * 7.0), 0.004))
    for a, b in zip(pts, pts[1:]):
        dx, dy = b[0] - a[0], b[1] - a[1]
        ln = math.hypot(dx, dy)
        nx, ny = -dy / ln * 0.008, dx / ln * 0.008
        _ft(p.m, "CT_PlasterYellow", [(a[0] - nx, a[1] - ny, a[2]), (b[0] - nx, b[1] - ny, b[2]), (b[0] + nx, b[1] + ny, b[2]),
                                      (a[0] + nx, a[1] + ny, a[2])], UP)
    p.box(BRASS, pts[-1][0], pts[-1][0] + 0.02, pts[-1][1] - 0.009, pts[-1][1] + 0.009, 0.0, 0.012)
    return p.done(top=0.012)


def balloon_bunch(B, x, y, ceiling_z, drop=0.9, seed=0, mats=("CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterBlue", "CT_PlasterGreen"),
                  solid=False):
    """[ceiling] A bunch of balloons tied to a hook in the ceiling on strings (the toy shop's)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, ceiling_z, 0.0, "balloons")
    p.kind = "ceiling"
    for k, mat in enumerate(mats):
        a = 2 * math.pi * k / len(mats) + rnd.uniform(-0.3, 0.3)
        bx, by = 0.16 * math.cos(a), 0.16 * math.sin(a)
        zc = -0.2 - 0.12 * (k % 2) - rnd.uniform(0.0, 0.08)
        p.rod("CT_Paper", (0, 0, -drop), (bx, by, zc - 0.14), 0.004, 3)
        p.lathe(mat, bx, by, [(0.0, zc - 0.15), (0.09, zc - 0.07), (0.12, zc + 0.02), (0.09, zc + 0.1), (0.0, zc + 0.13)], 8, top=False)
    p.rod("CT_Paper", (0, 0, -0.005), (0, 0, -0.02), 0.004, 3)
    return p.done(pin=(-0.3, 0.3, -0.3, 0.3, -drop, 0.0))


def post_lantern(B, x, y, z, r=0.1, cap="CT_Copper", glow="CT_Opal"):
    """[hung] A storm lantern on top of a lamp post (its top at z): a cast collar, an opal glass drum in four bars and
    a verdigris copper cap with a ring (decor: the post's real lamp burns inside it)."""
    p = kit._P(B, x, y, z, 0.0, "post_lantern")
    p.kind = "hung"
    p.lathe(STEEL, 0, 0, [(0.05, 0.0), (r + 0.02, 0.03), (r + 0.02, 0.05), (0.0, 0.055)], 8, top=False, bottom=True)
    p.lathe(glow, 0, 0, [(r * 0.9, 0.05), (r, 0.12), (r, 0.22), (r * 0.9, 0.27)], 8, top=False)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        p.rod(STEEL, (r * 1.04 * math.cos(a), r * 1.04 * math.sin(a), 0.05), (r * 1.04 * math.cos(a), r * 1.04 * math.sin(a), 0.27),
              0.008, 3)
    p.lathe(cap, 0, 0, [(r + 0.04, 0.27), (r + 0.045, 0.285), (r * 0.5, 0.36), (0.03, 0.39)], 8, top=True, bottom=True)
    p.lathe(STEEL, 0, 0, [(0.012, 0.39), (0.012, 0.43)], 4, top=True)
    return p.done(pin=(-r - 0.05, r + 0.05, -r - 0.05, r + 0.05, 0.0, 0.43))
