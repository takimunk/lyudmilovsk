"""Private surfaces and pieces of the round-8 public-rooms pass ("publicall"): the town's public rooms side by side read
as one room with different props (the same coral counter, the same white walls and one opal pendant), so the rooms that
looked most alike (the promenade's shops, the clubs' buffets, the bridgehouse lobby) are told by who runs them and who
comes there: wall finishes, floor zones, wear where people stand and sit, the trade's light first, objects second.

Copied and adapted from the round-7 / round-6 kits (_r7pubkit.py, _r7cubekit.py, _homes6kit.py, _wallflatkit.py,
_r7upkit.py) so the branch merges on its own (never import another private kit). Walls are POLYLINES of floor points
(x, y) in the building frame with the room on the LEFT of the direction of travel. Finishes go straight into B.detail
with materials the building's detail already carries (no new draw calls); kit pieces follow interior_kit's conventions
(kit._P: (x, y) the middle of the footprint on the floor z, yaw 0 faces -y). Only existing CT_* materials and atlas cells.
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
                ov = off + 0.0012                      # the upright joints a hair proud of the level ones: no fight
                _ft(m, mat, [P(s - w / 2, ov, z0 + ha), P(s + w / 2, ov, z0 + ha), P(s + w / 2, ov, z0 + hb),
                             P(s - w / 2, ov, z0 + hb)], wn)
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
def _area2(poly):
    return abs(sum(poly[i][0] * poly[i - 1][1] - poly[i - 1][0] * poly[i][1] for i in range(len(poly)))) / 2


def herringbone(m, rect, z, bl=0.5, bw=0.12, gap=0.005, mats=(WOOD, WOOD, WOODL), border=WOOD, bb=0.12, seed=0):
    """A herringbone parquet over the axis rectangle (x0, y0, x1, y1) at z: blocks bl x bw at 45 degrees, clipped to the
    rectangle less a border of boards bb wide; the seams show a dark under-layer 1.5 mm below."""
    rnd = random.Random(seed)
    u0, v0, u1, v1 = rect
    iu0, iv0, iu1, iv1 = u0 + bb, v0 + bb, u1 - bb, v1 - bb
    r2 = math.sqrt(0.5)
    step = bw / r2
    rowp = 2 * bl * r2
    t = iu0 - rowp
    row = 0
    while t < iu1 + rowp:
        s = iv0 - bl - (row % 2) * step * 0.5
        while s < iv1 + bl:
            for side in (-1, 1):
                ds, dt = r2, side * r2
                ns, nt = -r2 * side, r2
                o = (s + step * 0.5, t) if side < 0 else (s, t)
                g = gap / 2
                c = [(o[0] + ns * g, o[1] + nt * g), (o[0] + ds * (bl - g) + ns * g, o[1] + dt * (bl - g) + nt * g),
                     (o[0] + ds * (bl - g) + ns * (bw - g), o[1] + dt * (bl - g) + nt * (bw - g)),
                     (o[0] + ns * (bw - g), o[1] + nt * (bw - g))]
                q = clip_rect([(p[1], p[0]) for p in c], iu0, iu1, iv0, iv1)
                if len(q) >= 3 and _area2(q) > 2e-5:
                    _ft(m, rnd.choice(mats), [(p[0], p[1], z) for p in q], UP)
            s += step
        t += rowp
        row += 1
    for (a0, a1, b0, b1) in ((u0, u1, v0, iv0), (u0, u1, iv1, v1), (u0, iu0, iv0, iv1), (iu1, u1, iv0, iv1)):
        if a1 - a0 > 1e-3 and b1 - b0 > 1e-3:
            _ft(m, border, [(a0, b0, z), (a1, b0, z), (a1, b1, z), (a0, b1, z)], UP)
    _ft(m, "CT_ConcreteDark", [(iu0, iv0, z - 0.0015), (iu1, iv0, z - 0.0015), (iu1, iv1, z - 0.0015), (iu0, iv1, z - 0.0015)], UP)


def battens(m, x0, x1, y0, y1, ceiling, mat=WOOD, along="y", pitch=1.2, w=0.09, d=0.12, edge=0.3):
    """Ceiling beams (a boat shed's joists, a club's battens): boxes w wide hanging d under the ceiling at `ceiling`,
    running `along` over the rectangle, every `pitch` m (sides and bottom only: the top is in the slab)."""
    if along == "y":
        a, b = x0 + edge, x1 - edge
    else:
        a, b = y0 + edge, y1 - edge
    n = max(1, int(round((b - a) / pitch)))
    for k in range(n + 1):
        c = a + (b - a) * k / n
        zb, zt = ceiling - d, ceiling - 0.002
        if along == "y":
            q0, q1 = c - w / 2, c + w / 2
            _ft(m, mat, [(q0, y0, zb), (q1, y0, zb), (q1, y1, zb), (q0, y1, zb)], (0, 0, -1))
            _ft(m, mat, [(q0, y0, zb), (q0, y1, zb), (q0, y1, zt), (q0, y0, zt)], (-1, 0, 0))
            _ft(m, mat, [(q1, y0, zb), (q1, y1, zb), (q1, y1, zt), (q1, y0, zt)], (1, 0, 0))
        else:
            q0, q1 = c - w / 2, c + w / 2
            _ft(m, mat, [(x0, q0, zb), (x1, q0, zb), (x1, q1, zb), (x0, q1, zb)], (0, 0, -1))
            _ft(m, mat, [(x0, q0, zb), (x1, q0, zb), (x1, q0, zt), (x0, q0, zt)], (0, -1, 0))
            _ft(m, mat, [(x0, q1, zb), (x1, q1, zb), (x1, q1, zt), (x0, q1, zt)], (0, 1, 0))


def shade_pendant(B, x, y, ceiling, drop=0.8, mat="CT_PlasterGreen", r=0.24, inner="CT_TileWhite", solid=False):
    """[ceiling] An enamel shade on a flex (decor; the room's real light is a retuned B.lamp): a wide cone in `mat`,
    white inside, the opal bulb under it."""
    p = kit._P(B, x, y, ceiling, 0.0, "shade_pendant")
    p.kind = "ceiling"
    zb = -drop
    p.rod(STEEL, (0, 0, -0.004), (0, 0, zb + 0.16), 0.008, 3)
    p.lathe(STEEL, 0, 0, [(0.05, 0.0), (0.05, -0.012), (0.022, -0.022)], 8, top=False, bottom=True)
    p.lathe(mat, 0, 0, [(r, zb), (r * 0.98, zb + 0.012), (r * 0.55, zb + 0.1), (r * 0.25, zb + 0.15), (0.03, zb + 0.17)], 10, top=True)
    p.lathe(inner, 0, 0, [(0.03, zb + 0.16), (r * 0.25, zb + 0.14), (r * 0.55, zb + 0.09), (r * 0.96, zb + 0.004)], 10, top=False)
    p.lathe("CT_Opal", 0, 0, [(0.0, zb + 0.02), (0.04, zb + 0.04), (0.045, zb + 0.08), (0.02, zb + 0.11)], 8, top=False)
    return p.done(pin=(-r, r, -r, r, zb, 0.0))


def bare_bulb(B, x, y, ceiling, drop=0.7):
    """[ceiling] A bare bulb on a flex with a bakelite holder (a hard light, no shade; decor)."""
    p = kit._P(B, x, y, ceiling, 0.0, "bare_bulb")
    p.kind = "ceiling"
    zb = -drop
    p.tube(STEEL, [(0, 0, -0.01), (0.01, 0.0, zb * 0.5), (0, 0, zb + 0.12)], 0.007, 3)
    p.cyl("CT_Lacquer", 0, 0, zb + 0.06, zb + 0.12, 0.018, 6)
    p.lathe("CT_Opal", 0, 0, [(0.012, zb + 0.06), (0.02, zb + 0.035), (0.035, zb), (0.03, zb - 0.03), (0.0, zb - 0.045)], 8, top=False)
    return p.done(pin=(-0.04, 0.04, -0.04, 0.04, zb - 0.045, 0.0))


def soft_curtains(B, x, y, z=0.0, yaw=0.0, w=1.6, h=2.4, mat="CT_PlasterRed", open_=0.6, tie=0.42, pleat=0.15,
                  tie_mat="CT_Brass", rod_mat="CT_Brass", over=0.15, depth=1.0, solid=False):
    """[wall] Velvet drapes on a rod, held back: each drape a soft wave of round pleats, its inner edge sweeping from the
    rod to a tie-back at tie x h; two-sided (3 mm apart). Wall at local y 0."""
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
            rr.append(row if s < 0 else row[::-1])
        for up, lo in zip(rr, rr[1:]):
            for k in range(cols):
                q = [lo[k], lo[k + 1], up[k + 1], up[k]]
                p.face(mat, q)
                p.face(mat, [(a, b + 0.003, c) for a, b, c in q][::-1])
        tr = rr[2]
        xa, xb = min(v[0] for v in tr), max(v[0] for v in tr)
        p.box(tie_mat, xa - 0.02, xb + 0.02, -0.1 - rows[2][3] - 0.025, -0.085, zt - 0.03, zt + 0.03, f="xXyYZz")
        p.box(tie_mat, x_out - s * 0.03 - 0.02, x_out - s * 0.03 + 0.02, -0.085, 0.0, zt - 0.02, zt + 0.02, f="xXyZz")
    return p.done(solid=solid)


def reline(mesh, box_, old, new):
    """Swap the material `old` for `new` on the faces of mesh whose every vertex is inside box_ (x0, x1, y0, y1, z0, z1)
    (a counter's front repainted, a wall's paint changed) without adding a face. Returns the count."""
    x0, x1, y0, y1, z0, z1 = box_
    n = 0
    for i, (mat, idx, uv) in enumerate(mesh.faces):
        if mat != old:
            continue
        if all(x0 <= mesh.verts[j][0] <= x1 and y0 <= mesh.verts[j][1] <= y1 and z0 <= mesh.verts[j][2] <= z1 for j in idx):
            mesh.faces[i] = (new, idx, uv)
            n += 1
    return n


def ways_clear(B, pts_xy, z, ways, clear=0.22):
    """True when every floor point (x, y) at storey z keeps `clear` m off the stored townsfolk ways (segments
    [(x, y, z), ...] pairs): new floor pieces of a walked plot must not stand in anyone's path."""
    for (ax, ay, az), (bx, by, bz) in ways:
        if abs(az - z) > 1.0 and abs(bz - z) > 1.0:
            continue
        dx, dy = bx - ax, by - ay
        L2 = dx * dx + dy * dy
        for (px, py) in pts_xy:
            t = 0.0 if L2 < 1e-9 else max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / L2))
            if math.hypot(ax + dx * t - px, ay + dy * t - py) < clear:
                return False
    return True


def frame_battens(m, P, u0, u1, v0, v1, ceiling, mat=STEEL, pitch=1.5, w=0.12, d=0.18, edge=0.5):
    """Beams under a ceiling in a frame P(u, v) -> (x, y) (a rotated wing): each runs across v from v0 to v1, one every
    `pitch` m along u from u0 + edge to u1 - edge, w wide and hanging d (bottom and the two long sides)."""
    a, b = u0 + edge, u1 - edge
    n = max(1, int(round((b - a) / pitch)))
    zb, zt = ceiling - d, ceiling - 0.002
    for k in range(n + 1):
        c = a + (b - a) * k / n
        q0, q1 = c - w / 2, c + w / 2
        A, Bq, C, D = P(q0, v0), P(q1, v0), P(q1, v1), P(q0, v1)
        _ft(m, mat, [(*A, zb), (*Bq, zb), (*C, zb), (*D, zb)], (0, 0, -1))
        ex, ey = Bq[0] - A[0], Bq[1] - A[1]
        _ft(m, mat, [(*A, zb), (*D, zb), (*D, zt), (*A, zt)], (-ex, -ey, 0))
        _ft(m, mat, [(*Bq, zb), (*C, zb), (*C, zt), (*Bq, zt)], (ex, ey, 0))
