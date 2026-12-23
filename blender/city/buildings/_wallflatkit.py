"""Private surfaces and fixtures of the open wall flats' look pass (wall_flat.py): wall finishes (paint, wallpaper from
atlas cells, boarding, dado and rails), floors (boards, herringbone parquet, lino from atlas cells, worn paths and stains),
textiles laid as atlas cards (bedspreads, throws, a rug hung on the wall) and a few hanging lamps. Everything goes into
B.detail in the building's own frame (x along the face, y into the wall, z up); only existing CT_* materials and atlas
cells. Some helpers are copied from the homes passes' private kits (_homes3kit.py) so the branches merge independently.

    import _wallflatkit as wk
    wk.wall_band(B.detail, (x0, y0), (x1, y1), z0, 0.0, 0.9, "CT_PlasterGreen")     # the room on the LEFT of a -> b
"""
import math
import random

import interior_kit as kit

STEEL, BRASS, WOOD, WOODL = "CT_Steel", "CT_Brass", "CT_Wood", "CT_WoodLight"
UP = (0.0, 0.0, 1.0)


# ------------------------------------------------------------------------------------------------ geometry helpers
def _ft(m, mat, pts, want, uvs=None):
    """A face turned so that its normal points along `want` (any winding given)."""
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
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


def free_rects(L, ha, hb, holes):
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
            if not any(h[0] < sm < h[1] and h[2] < hm < h[3] for h in holes):
                run = (run[0], s1) if run else (s0, s1)
            elif run:
                out.append((run[0], run[1], h0, h1))
                run = None
        if run:
            out.append((run[0], run[1], h0, h1))
    return out


def _axes(a, b):
    L = math.dist(a, b)
    e = ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
    n = (-e[1], e[0])                                    # the room's side (left of a -> b)

    def P(s, d, z):
        return (a[0] + e[0] * s + n[0] * d, a[1] + e[1] * s + n[1] * d, z)
    return L, P, (n[0], n[1], 0.0), (e[0], e[1], 0.0)


# ------------------------------------------------------------------------------------------------ walls
def wall_band(m, a, b, z0, ha, hb, fin, holes=(), off=0.004, tile=0.6, top=None):
    """Cover the wall a -> b (room on the left) from z0 + ha to z0 + hb, `off` in front of it, with paint (a CT_
    material) or a wallpaper (an atlas cell repeated every `tile` m, continuous along the wall), leaving the holes
    [(s0, s1, h0, h1)] open. top: (s0, h0, s1, h1), a sloping upper edge (h over z0 along s) that clips the band."""
    L, P, wn, we = _axes(a, b)
    for s0, s1, h0, h1 in free_rects(L, ha, hb, holes):
        rect = [(s0, h0), (s1, h0), (s1, h1), (s0, h1)]
        if top:
            ta, tb_ = top[:2], top[2:]
            # keep the part under the line through ta, tb_ (a half-plane clip)
            src, rect = rect, []
            side = lambda p: (tb_[0] - ta[0]) * (p[1] - ta[1]) - (tb_[1] - ta[1]) * (p[0] - ta[0])
            sg = -1.0 if tb_[0] > ta[0] else 1.0
            for i in range(len(src)):
                p, q = src[i], src[(i + 1) % len(src)]
                sp, sq = side(p) * sg, side(q) * sg
                if sp >= 0:
                    rect.append(p)
                if (sp >= 0) != (sq >= 0):
                    t = sp / (sp - sq)
                    rect.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
            if len(rect) < 3 or _area(rect) < 1e-4:
                continue
        if fin.startswith("CT_"):
            _ft(m, fin, [P(s, off, z0 + h) for s, h in rect], wn)
            continue
        cu0, cv0, cu1, cv1 = kit._uvrect(fin)
        xs = [p[0] for p in rect]
        hs = [p[1] for p in rect]
        for i in range(int(math.floor(min(xs) / tile + 1e-6)), int(math.ceil(max(xs) / tile - 1e-6))):
            for j in range(int(math.floor(min(hs) / tile + 1e-6)), int(math.ceil(max(hs) / tile - 1e-6))):
                cell = clip_rect(rect, i * tile, (i + 1) * tile, j * tile, (j + 1) * tile)
                if len(cell) < 3 or _area(cell) < 1e-5:
                    continue
                # seen from the room s grows to the viewer's LEFT: mirror u so the paper reads the right way round
                uvs = [(cu1 - (cu1 - cu0) * (s - i * tile) / tile, cv0 + (cv1 - cv0) * (h - j * tile) / tile) for s, h in cell]
                _ft(m, kit.ATLAS_SLOT, [P(s, off, z0 + h) for s, h in cell], wn, uvs)


def wall_strip(m, a, b, z0, h, t, d, mat, holes=(), bottom=True, ends=True, s0=None, s1=None):
    """A moulding along the wall a -> b: from z0 + h up t, standing d out (front, top, bottom faces, end caps where it
    stops at a hole), broken by the holes."""
    L, P, wn, we = _axes(a, b)
    for sa, sb, h0, h1 in free_rects(L, h, h + t, holes):
        za, zb = z0 + h0, z0 + h1
        _ft(m, mat, [P(sa, d, za), P(sb, d, za), P(sb, d, zb), P(sa, d, zb)], wn)
        _ft(m, mat, [P(sa, 0.0, zb), P(sb, 0.0, zb), P(sb, d, zb), P(sa, d, zb)], UP)
        if bottom:
            _ft(m, mat, [P(sa, 0.0, za), P(sb, 0.0, za), P(sb, d, za), P(sa, d, za)], (0.0, 0.0, -1.0))
        if ends:
            for s, sg in ((sa, -1.0), (sb, 1.0)):
                if 1e-3 < s < L - 1e-3:
                    _ft(m, mat, [P(s, 0.0, za), P(s, d, za), P(s, d, zb), P(s, 0.0, zb)], (we[0] * sg, we[1] * sg, 0.0))


def boarding(m, a, b, z0, h, mats, w=0.12, holes=(), off=0.006, seed=0):
    """Vertical tongue-and-groove boards from z0 up h on the wall a -> b (a sailor's cabin, a fisherman's hut), a thin
    shadow line between boards (each board 4 mm narrower than its pitch), the colours from mats in a random run."""
    rnd = random.Random(seed)
    L, P, wn, we = _axes(a, b)
    for s0, s1, h0, h1 in free_rects(L, 0.0, h, holes):
        s = s0
        while s < s1 - 0.01:
            e = min(s + w, s1)
            mat = rnd.choice(mats)
            _ft(m, mat, [P(s + 0.002, off, z0 + h0), P(e - 0.002, off, z0 + h0), P(e - 0.002, off, z0 + h1),
                         P(s + 0.002, off, z0 + h1)], wn)
            s = e
        # the shadow behind the boards (seen in the gaps)
        _ft(m, "CT_ConcreteDark", [P(s0, off - 0.003, z0 + h0), P(s1, off - 0.003, z0 + h0), P(s1, off - 0.003, z0 + h1),
                                   P(s0, off - 0.003, z0 + h1)], wn)


def wall(m, a, b, z0, z1, lower=None, upper=None, dado=0.95, rail=None, holes=(), tile=0.6, top=None, board=None, seed=0,
         prail=None, frieze=None):
    """A wall dressed: lower (paint or paper) up to the dado, upper above it (paper or paint), a rail on the dado line;
    board=(mats, w): boarding instead of the lower paint; prail: a picture rail (m over z0) with the frieze above it."""
    H = z1 - z0
    if board:
        boarding(m, a, b, z0, dado, board[0], w=board[1], holes=holes, seed=seed)
    elif lower:
        wall_band(m, a, b, z0, 0.0, dado, lower, holes, tile=tile, top=top)
    up_to = prail if prail else H
    if upper:
        wall_band(m, a, b, z0, dado if (lower or board) else 0.0, up_to, upper, holes, tile=tile, top=top)
    if prail and frieze:
        wall_band(m, a, b, z0, prail, H, frieze, holes, top=top)
    if rail and (lower or board):
        wall_strip(m, a, b, z0, dado - 0.02, 0.045, 0.02 + (0.006 if board else 0.0), rail, holes)
    if prail:
        wall_strip(m, a, b, z0, prail - 0.015, 0.03, 0.018, rail or WOOD, holes, bottom=False)


# ------------------------------------------------------------------------------------------------ floors
def boards(m, rect, z, mats, w=0.14, seg=(1.6, 2.6), seed=0, along="y"):
    """Floor boards over the axis rectangle (x0, y0, x1, y1) at z: planks w wide running `along`, butt joints staggered,
    a colour per plank length from mats (a worn, uneven floor: repeat a material in mats to weight it)."""
    rnd = random.Random(seed)
    x0, y0, x1, y1 = rect
    if along == "y":
        a0, a1, b0, b1 = x0, x1, y0, y1
        W = lambda a, b: (a, b, z)
    else:
        a0, a1, b0, b1 = y0, y1, x0, x1
        W = lambda a, b: (b, a, z)
    a = a0
    while a < a1 - 1e-3:
        e = min(a + w, a1)
        b = b0 - rnd.uniform(0.0, seg[0])
        while b < b1 - 1e-3:
            c = b + rnd.uniform(*seg)
            bb, cc = max(b, b0), min(c, b1)
            if cc - bb > 1e-3:
                _ft(m, rnd.choice(mats), [W(a + 0.002, bb + 0.002), W(e - 0.002, bb + 0.002), W(e - 0.002, cc - 0.002),
                                          W(a + 0.002, cc - 0.002)], UP)
            b = c
        a = e
    _ft(m, "CT_ConcreteDark", [(x0, y0, z - 0.0015), (x1, y0, z - 0.0015), (x1, y1, z - 0.0015), (x0, y1, z - 0.0015)], UP)


def herringbone(m, rect, z, bl=0.6, bw=0.15, gap=0.005, mats=(WOOD, WOOD, WOODL), border=WOOD, bb=0.12, seed=0):
    """A herringbone parquet («ёлочка») over the axis rectangle at z: blocks bl x bw at 45 degrees in rows along y,
    clipped to the rectangle less a border of long boards bb wide; the seams show a dark under-layer."""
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
                if len(q) >= 3 and _area(q) > 2e-5:
                    _ft(m, rnd.choice(mats), [(p[0], p[1], z) for p in q], UP)
            s += step
        t += rowp
        row += 1
    for (a0, a1, b0, b1) in ((u0, u1, v0, iv0), (u0, u1, iv1, v1), (u0, iu0, iv0, iv1), (iu1, u1, iv0, iv1)):
        if a1 - a0 > 1e-3 and b1 - b0 > 1e-3:
            _ft(m, border, [(a0, b0, z), (a1, b0, z), (a1, b1, z), (a0, b1, z)], UP)
    _ft(m, "CT_ConcreteDark", [(iu0, iv0, z - 0.0015), (iu1, iv0, z - 0.0015), (iu1, iv1, z - 0.0015), (iu0, iv1, z - 0.0015)], UP)


def lino(m, rect, z, cell, tile=0.9):
    """A lino / tiled floor over the axis rectangle at z: the atlas pattern cell every `tile` m."""
    x0, y0, x1, y1 = rect
    cu0, cv0, cu1, cv1 = kit._uvrect(cell)
    i, x = 0, x0
    while x < x1 - 1e-4:
        xb = min(x1, x0 + (i + 1) * tile)
        j, y = 0, y0
        while y < y1 - 1e-4:
            yb = min(y1, y0 + (j + 1) * tile)
            fa, fb = (x - x0 - i * tile) / tile, (xb - x0 - i * tile) / tile
            ga, gb = (y - y0 - j * tile) / tile, (yb - y0 - j * tile) / tile
            U = lambda f: cu0 + (cu1 - cu0) * f
            V = lambda g: cv0 + (cv1 - cv0) * g
            _ft(m, kit.ATLAS_SLOT, [(x, y, z), (xb, y, z), (xb, yb, z), (x, yb, z)],
                UP, [(U(fa), V(ga)), (U(fb), V(ga)), (U(fb), V(gb)), (U(fa), V(gb))])
            y = yb
            j += 1
        x = xb
        i += 1


def blob(m, mat, x, y, z, rx, ry, n=9, seed=0, rough=0.25, yaw=0.0):
    """A flat irregular patch (a worn spot, a stain, salt dried on the boards) lying at z."""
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
    """A worn path along floor points pts (a strip w wide, its edges a little ragged): the varnish walked off."""
    rnd = random.Random(seed)
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        L = math.hypot(bx - ax, by - ay)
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


# ------------------------------------------------------------------------------------------------ textiles
def spread(B, x, y, z, yaw, w, l, cell, side="CT_PlasterRed", drop=0.22, solid=False):
    """[prop] A patterned bedspread (an atlas cell) laid over a bed whose top is at z, centred at (x, y), its length l
    along the bed's own y: the top card and three hanging sides in a plain colour (the head end stays open)."""
    p = kit._P(B, x, y, z, yaw, "bedspread")
    p.kind = "prop"
    hw, hl = w / 2, l / 2
    p.card_top(cell, -hw, hw, -hl, hl, 0.0, turn=0 if l >= w else 1)
    for s in (-1, 1):
        p.face(side, [(s * hw, -hl, 0.0), (s * hw, hl, 0.0), (s * (hw + 0.02), hl, -drop), (s * (hw + 0.02), -hl, -drop)][::(1 if s > 0 else -1)])
    p.face(side, [(-hw, -hl, 0.0), (hw, -hl, 0.0), (hw + 0.02, -hl - 0.02, -drop), (-hw - 0.02, -hl - 0.02, -drop)][::-1])
    return p.done(top=0.0)


def throw_card(B, x, y, z, yaw, w, d, cell, fold=0.25, solid=False):
    """[prop] A patterned blanket thrown over a sofa's back: a card lying on the seat back's top (z) d deep, hanging down
    `fold` behind it and in front of it (atlas cell), its front edge toward -y."""
    p = kit._P(B, x, y, z, yaw, "throw")
    p.kind = "hung"
    hw = w / 2
    p.card(cell, (-hw, -d / 2, -fold), (hw, -d / 2, -fold), (hw, -d / 2 + 0.01, 0.0), (-hw, -d / 2 + 0.01, 0.0))
    p.card_top(cell, -hw, hw, -d / 2 + 0.01, d / 2, 0.0)
    return p.done()


def wall_rug(B, x, y, z, yaw, zc=1.55, w=1.5, h=2.0, cell="rug_0", solid=False):
    """[wall] A carpet hung on the wall over a bed («ковёр на стене»): the atlas rug cell on a thin backing, w x h."""
    p = kit._P(B, x, y, z, yaw, "wall_rug")
    p.kind = "wall"
    p.box("CT_ConcreteDark", -w / 2, w / 2, -0.008, 0.0, zc - h / 2, zc + h / 2, f="xXzZ")
    p.card(cell, (w / 2, -0.009, zc - h / 2), (-w / 2, -0.009, zc - h / 2), (-w / 2, -0.009, zc + h / 2), (w / 2, -0.009, zc + h / 2))
    return p.done()


def lace_runner(B, x, y, z, yaw=0.0, w=0.9, d=0.3, solid=False):
    """[prop] A crocheted runner on a lid or a sill: a pale cloth with a scalloped hanging front."""
    p = kit._P(B, x, y, z, yaw, "lace_runner")
    p.kind = "prop"
    p.box("CT_Paper", -w / 2, w / 2, -d / 2, d / 2, 0.0, 0.003, f="Z")
    n = 8
    for k in range(n):
        a = -w / 2 + w * k / n
        b = a + w / n
        p.face("CT_Paper", [(a, -d / 2 - 0.002, 0.003), (b, -d / 2 - 0.002, 0.003), ((a + b) / 2, -d / 2 - 0.004, -0.06)][::-1])
    return p.done()


# ------------------------------------------------------------------------------------------------ hanging lamps
def ceiling_rose(B, x, y, ceiling, r=0.22, mat="CT_Paper"):
    """[ceiling] A moulded plaster rose round a lamp's hook."""
    p = kit._P(B, x, y, ceiling, 0.0, "ceiling_rose")
    p.kind = "ceiling"
    p.lathe(mat, 0, 0, [(r, -0.004), (r * 0.98, -0.014), (r * 0.8, -0.02), (r * 0.72, -0.032), (r * 0.45, -0.036),
                        (r * 0.3, -0.05), (0.0, -0.055)], 10, top=False)
    return p.done()


def _lamp(B, x, y, ceiling, drop, light, lumens, colour, radius, dz=0.1):
    if light:
        B.lamp((x, y, ceiling - drop + dz), lumens=lumens, colour=colour, kind="public", radius=radius, fixture=False)


def abazhur(B, x, y, ceiling, drop=1.0, mat="CT_PlasterRed", fringe="CT_PlasterYellow", r=0.36, light=False, lumens=700,
            colour="#FFC48A", radius=6.0, rose=True):
    """[ceiling] The fabric lampshade over a table («абажур»): a silk bell on a cord, its lining glowing (CT_Opal), a
    fringe round the hem, a plaster rose on the ceiling."""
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
    _lamp(B, x, y, ceiling, drop, light, lumens, colour, radius, dz=0.12)
    return out


def bare_bulb(B, x, y, ceiling, drop=0.7, light=False, lumens=700, colour="#FFE2B8", radius=6.0):
    """[ceiling] A bare bulb on a flex with a bakelite holder (a hard light, no shade)."""
    p = kit._P(B, x, y, ceiling, 0.0, "bare_bulb")
    p.kind = "ceiling"
    zb = -drop
    p.tube(STEEL, [(0, 0, -0.01), (0.01, 0.0, zb * 0.5), (0, 0, zb + 0.12)], 0.007, 3)
    p.cyl("CT_Lacquer", 0, 0, zb + 0.06, zb + 0.12, 0.018, 6)
    p.lathe("CT_Opal", 0, 0, [(0.012, zb + 0.06), (0.02, zb + 0.035), (0.035, zb), (0.03, zb - 0.03), (0.0, zb - 0.045)], 8, top=False)
    out = p.done(pin=(-0.04, 0.04, -0.04, 0.04, zb - 0.045, 0.0))
    _lamp(B, x, y, ceiling, drop, light, lumens, colour, radius, dz=0.0)
    return out


def paper_lantern(B, x, y, ceiling, drop=0.8, r=0.24, mat="CT_Paper", light=False, lumens=700, colour="#FFD6A0", radius=6.0):
    """[ceiling] A round paper lantern on a cord (ribbed: two rings of a darker paper)."""
    p = kit._P(B, x, y, ceiling, 0.0, "paper_lantern")
    p.kind = "ceiling"
    zc = -drop
    p.rod(STEEL, (0, 0, -0.01), (0, 0, zc + r), 0.006, 3)
    prof = [(0.05, zc + r * 0.98), (r * 0.7, zc + r * 0.72), (r, zc), (r * 0.7, zc - r * 0.72), (0.05, zc - r * 0.98)]
    p.lathe(mat, 0, 0, prof, 12, top=False, a0=0.0)
    p.lathe("CT_Opal", 0, 0, [(0.0, zc - r * 0.98), (0.05, zc - r * 0.98)], 12, top=False)
    out = p.done(pin=(-r, r, -r, r, zc - r, 0.0))
    _lamp(B, x, y, ceiling, drop, light, lumens, colour, radius, dz=0.0)
    return out


def bulkhead(B, x, y, ceiling, drop=0.5, light=False, lumens=700, colour="#FFD9A8", radius=6.0, mat=BRASS):
    """[ceiling] A ship's caged bulkhead lamp hung on a short chain-like rod: a brass collar, an opal glass, four bars."""
    p = kit._P(B, x, y, ceiling, 0.0, "bulkhead")
    p.kind = "ceiling"
    zb = -drop
    p.rod(mat, (0, 0, -0.01), (0, 0, zb + 0.2), 0.012, 4)
    p.cyl(mat, 0, 0, zb + 0.14, zb + 0.2, 0.1, 10, bottom=True)
    p.lathe("CT_Opal", 0, 0, [(0.085, zb + 0.14), (0.09, zb + 0.06), (0.06, zb + 0.0), (0.0, zb - 0.01)], 10, top=False)
    for k in range(4):
        a = math.pi / 2 * k + 0.4
        c, s = math.cos(a), math.sin(a)
        p.tube(mat, [(0.095 * c, 0.095 * s, zb + 0.14), (0.1 * c, 0.1 * s, zb + 0.06), (0.06 * c, 0.06 * s, zb - 0.02),
                     (0.0, 0.0, zb - 0.03)], 0.006, 3)
    out = p.done(pin=(-0.1, 0.1, -0.1, 0.1, zb - 0.03, 0.0))
    _lamp(B, x, y, ceiling, drop, light, lumens, colour, radius, dz=0.05)
    return out


def tulip_chandelier(B, x, y, ceiling, drop=0.75, arms=3, mat=BRASS, glass="CT_Opal", light=False, lumens=700,
                     colour="#FFD9A8", radius=6.0):
    """[ceiling] A small 1960s brass chandelier: a stem, `arms` curved arms, an opal tulip glass on each."""
    p = kit._P(B, x, y, ceiling, 0.0, "tulip_chandelier")
    p.kind = "ceiling"
    zb = -drop
    p.rod(mat, (0, 0, -0.01), (0, 0, zb), 0.012, 4)
    p.cyl(mat, 0, 0, -0.03, 0.0, 0.07, 8, bottom=True)
    for k in range(arms):
        a = 2 * math.pi * k / arms + 0.3
        c, s = math.cos(a), math.sin(a)
        p.tube(mat, [(0, 0, zb + 0.05), (0.15 * c, 0.15 * s, zb - 0.02), (0.27 * c, 0.27 * s, zb + 0.06)], 0.01, 3)
        p.lathe(glass, 0.27 * c, 0.27 * s, [(0.02, zb + 0.06), (0.06, zb + 0.1), (0.075, zb + 0.17), (0.07, zb + 0.18)], 8,
                top=False)
    out = p.done(pin=(-0.35, 0.35, -0.35, 0.35, zb - 0.03, 0.0))
    _lamp(B, x, y, ceiling, drop, light, lumens, colour, radius, dz=0.1)
    return out


def work_lamp(B, x, y, z, yaw=0.0, mat="CT_SteelWhite", light=False, lumens=500, colour="#F4F6FF", radius=3.0):
    """[prop] A jeweller's bench lamp: a heavy foot, a two-part arm, a deep enamel cone low over the work (the head
    reaches 0.35 m toward -y of the foot); light=True: a hard small real light at the cone."""
    p = kit._P(B, x, y, z, yaw, "work_lamp")
    p.kind = "prop"
    p.cyl("CT_Steel", 0, 0, 0.0, 0.03, 0.08, 8)
    p.rod("CT_Steel", (0, 0, 0.03), (0.0, 0.08, 0.42), 0.014, 4)
    p.rod("CT_Steel", (0.0, 0.08, 0.42), (0.0, -0.3, 0.36), 0.012, 4)
    p.lathe(mat, 0.0, -0.33, [(0.03, 0.4), (0.06, 0.36), (0.1, 0.27), (0.11, 0.25)], 8, top=False)
    p.lathe("CT_Opal", 0.0, -0.33, [(0.1, 0.26), (0.0, 0.28)], 8, top=False)
    out = p.done()
    if light:
        fx, fy = p.w(0.0, -0.33, 0.27)[:2]
        B.lamp((fx, fy, z + 0.24), lumens=lumens, colour=colour, kind="public", radius=radius, fixture=False)
    return out


# ------------------------------------------------------------------------------------------------ life (copied from _homes3kit.py)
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


def slippers(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed", sole="CT_ConcreteDark", splay=12.0, solid=False):
    """[prop] A pair of house slippers side by side, toes toward -y (left a little splayed)."""
    p = kit._P(B, x, y, z, yaw, "slippers")
    p.kind = "prop"
    for s in (-1, 1):
        a = math.radians(-s * splay * 0.5)
        ca, sa = math.cos(a), math.sin(a)
        R = lambda u, v, h: (s * 0.07 + u * ca - v * sa, u * sa + v * ca, h)
        sole_r = [R(-0.045, -0.13, 0.0), R(0.045, -0.13, 0.0), R(0.05, 0.12, 0.0), R(-0.05, 0.12, 0.0)]
        top_r = [R(-0.045, -0.13, 0.018), R(0.045, -0.13, 0.018), R(0.05, 0.12, 0.018), R(-0.05, 0.12, 0.018)]
        p.loft(sole, [sole_r, top_r], top=True)
        # the upper: a soft hump over the front half
        up0 = [R(-0.046, -0.13, 0.018), R(0.046, -0.13, 0.018), R(0.05, 0.03, 0.018), R(-0.05, 0.03, 0.018)]
        up1 = [R(-0.035, -0.11, 0.055), R(0.035, -0.11, 0.055), R(0.04, 0.02, 0.06), R(-0.04, 0.02, 0.06)]
        p.loft(mat, [up0, up1], top=True)
    return p.done(footprint=(-0.13, 0.13, -0.14, 0.13))


def dish_towel(B, x, y, z, yaw=0.0, w=0.3, hang=0.38, mat="CT_TileWhite", stripe="CT_PlasterRed", solid=False):
    """[prop] A striped tea towel folded over a rail (an oven's handle, a chair's back): (x, y, z) = the fold on top,
    the cloth hanging `hang` m on the front (-y) and less behind."""
    p = kit._P(B, x, y, z, yaw, "dish_towel")
    p.kind = "hung"
    t = 0.006
    p.box(mat, -w / 2, w / 2, -0.016 - t, -0.016, -hang, 0.0, f="xXyYz")
    p.box(mat, -w / 2, w / 2, 0.016, 0.016 + t, -hang * 0.45, 0.0, f="xXyYz")
    p.box(mat, -w / 2, w / 2, -0.016 - t, 0.016 + t, 0.0, 0.008, f="xXyYZ")
    for zz in (-hang + 0.05, -hang + 0.09):
        p.box(stripe, -w / 2 - 0.002, w / 2 + 0.002, -0.016 - t - 0.002, -0.016 - t + 0.001, zz, zz + 0.02, f="y")
    return p.done()


def jar_row(B, x, y, z=0.0, yaw=0.0, n=4, seed=0, solid=False):
    """[prop] A row of preserve jars (gherkins, jam, apricots): glass-green bodies with coloured contents and tin /
    cloth-tied lids, along x (0.11 m a jar)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "jar_row")
    p.kind = "prop"
    fills = ("CT_PlasterRed", "CT_PlasterGreen", "CT_PlasterYellow", "CT_PlasterPink", "CT_Copper", "CT_Leaf")
    for k in range(n):
        u = (k - (n - 1) / 2) * 0.11
        h = rnd.choice((0.13, 0.16, 0.2))
        r = 0.045 if h < 0.18 else 0.055
        p.lathe(rnd.choice(fills), u, 0, [(r * 0.9, 0.0), (r, 0.015), (r, h * 0.8), (r * 0.75, h * 0.9)], 6, top=False)
        if rnd.random() < 0.5:
            p.cyl(rnd.choice(("CT_Aluminium", "CT_Brass")), u, 0, h * 0.9, h, r * 0.78, 6)
        else:
            p.lathe(rnd.choice(("CT_Paper", "CT_TileWhite", "CT_PlasterRed")), u, 0,
                    [(r * 0.75, h * 0.88), (r * 0.95, h * 0.93), (r * 0.5, h), (0.0, h + 0.004)], 6, top=False)
    return p.done()


def mug(B, x, y, z=0.0, yaw=0.0, mat="CT_TileWhite", solid=False):
    """[prop] An enamel mug with a handle, tea in it."""
    p = kit._P(B, x, y, z, yaw, "mug")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.038, 0.0), (0.04, 0.09)], 6, top=False, bottom=False)
    p.lathe("CT_Wood", 0, 0, [(0.037, 0.075), (0.0, 0.076)], 6, top=False)
    p.tube(mat, [(0.04, 0, 0.07), (0.065, 0, 0.065), (0.065, 0, 0.025), (0.04, 0, 0.02)], 0.012, 3)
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
        pr = rnd.choice(("CT_PlasterGrey", "CT_PlasterYellow", "CT_PlasterGrey", "CT_Paper"))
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


def pot_plant(B, x, y, z=0.0, yaw=0.0, pot="CT_PlasterRed", kind="tuft", seed=0, solid=False, leaf="CT_Leaf"):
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
            p.lathe(leaf, cx, cy, [(0.0, 0.14), (0.06, 0.17), (0.0, 0.19)], 5, top=False)
        for k in range(3):
            a = 2 * math.pi * k / 3 + 0.5
            cx, cy = 0.04 * math.cos(a), 0.04 * math.sin(a)
            p.rod(leaf, (cx * 0.3, cy * 0.3, 0.12), (cx, cy, 0.26), 0.008, 3)
            p.lathe("CT_PlasterRed", cx, cy, [(0.0, 0.24), (0.035, 0.26), (0.03, 0.29), (0.0, 0.3)], 5, top=False)
    else:
        for k in range(6):
            a = 2 * math.pi * k / 6 + rnd.uniform(-0.3, 0.3)
            h = rnd.uniform(0.18, 0.3)
            tip = (0.1 * math.cos(a), 0.1 * math.sin(a), 0.1 + h)
            base = [(0.02 * math.cos(a + 1.6), 0.02 * math.sin(a + 1.6), 0.1),
                    (0.02 * math.cos(a - 1.6), 0.02 * math.sin(a - 1.6), 0.1), tip]
            two_sided(p, leaf, base)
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


def book_open(B, x, y, z, yaw=0.0, cover="CT_PlasterBlue", solid=False):
    """[prop] A book lying open, face up (two pages in a shallow V on the cover)."""
    p = kit._P(B, x, y, z, yaw, "book_open")
    p.kind = "prop"
    p.box(cover, -0.16, 0.16, -0.11, 0.11, 0.0, 0.006, f="xXyYZ")
    for s in (-1, 1):
        p.face("CT_Paper", [(0.0, -0.1, 0.012), (s * 0.15, -0.1, 0.024), (s * 0.15, 0.1, 0.024), (0.0, 0.1, 0.012)][::(1 if s > 0 else -1)])
    p.card_top("paper_letter", 0.02, 0.14, -0.08, 0.08, 0.026)
    return p.done()


def stacked_paper(B, x, y, z=0.0, yaw=0.0, n=6, cover=("CT_PlasterBlue", "CT_PlasterGreen", "CT_Paper"), seed=0, solid=False):
    """[prop] A pile of exercise books / folders, each a little askew (a teacher's marking, a clerk's papers)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "paper_pile")
    p.kind = "prop"
    zz = 0.0
    for k in range(n):
        a = math.radians(rnd.uniform(-8, 8))
        ca, sa = math.cos(a), math.sin(a)
        R = lambda u, v, h: (u * ca - v * sa + rnd.uniform(-0.004, 0.004), u * sa + v * ca, h)
        bot = [R(-0.1, -0.14, zz), R(0.1, -0.14, zz), R(0.1, 0.14, zz), R(-0.1, 0.14, zz)]
        top = [(q[0], q[1], zz + 0.009) for q in bot]
        p.loft(cover[k % len(cover)], [bot, top], top=True)
        zz += 0.01
    p.card_top("paper_letter", -0.07, 0.07, -0.1, 0.1, zz + 0.002)
    return p.done(top=zz)


def ship_model(B, x, y, z, yaw=0.0, solid=False):
    """[prop] A sailor's model ship (a three-masted barque, 0.55 m) on a wooden stand: dark hull with a red bottom, a
    white stripe, cream sails, rigging lines."""
    p = kit._P(B, x, y, z, yaw, "ship_model")
    p.kind = "prop"
    p.box(WOOD, -0.2, 0.2, -0.05, 0.05, 0.0, 0.025)
    for s in (-0.12, 0.12):
        p.box(WOOD, s - 0.012, s + 0.012, -0.02, 0.02, 0.025, 0.07)
    L, B_, H = 0.27, 0.055, 0.07
    z0 = 0.06
    ring = lambda w, zz, cut: [(-L * cut, 0.0, zz), (-L * 0.6, -w, zz), (L * 0.7, -w, zz), (L, 0.0, zz), (L * 0.7, w, zz), (-L * 0.6, w, zz)]
    p.loft("CT_PlasterRed", [ring(B_ * 0.4, z0, 0.8), ring(B_ * 0.85, z0 + H * 0.45, 0.92)], top=False, bottom=True)
    p.loft("CT_Lacquer", [ring(B_ * 0.85, z0 + H * 0.45, 0.92), ring(B_, z0 + H, 1.0)], top=True)
    p.box("CT_TileWhite", -L * 0.55, L * 0.65, -B_ * 0.95, B_ * 0.95, z0 + H * 0.62, z0 + H * 0.7, f="yY")
    p.rod(WOOD, (L, 0.0, z0 + H), (L + 0.12, 0.0, z0 + H + 0.06), 0.008, 3)
    for k, (u, h) in enumerate(((-0.16, 0.3), (0.0, 0.36), (0.15, 0.3))):
        p.rod(WOOD, (u, 0.0, z0 + H), (u, 0.0, z0 + H + h), 0.01, 4)
        for j, (zb, wd) in enumerate(((0.06, 0.11), (0.15, 0.09), (0.23, 0.065))):
            if zb + 0.07 > h:
                continue
            zs = z0 + H + zb
            two_sided(p, "CT_Paper", [(u - 0.006, -wd, zs), (u - 0.006, wd, zs), (u + 0.006, wd * 0.85, zs + 0.075),
                                          (u + 0.006, -wd * 0.85, zs + 0.075)])
    p.rod("CT_Paper", (-0.16, 0.0, z0 + H + 0.3), (0.0, 0.0, z0 + H + 0.36), 0.003, 3)
    p.rod("CT_Paper", (0.0, 0.0, z0 + H + 0.36), (0.15, 0.0, z0 + H + 0.3), 0.003, 3)
    p.rod("CT_Paper", (0.15, 0.0, z0 + H + 0.3), (L + 0.12, 0.0, z0 + H + 0.06), 0.003, 3)
    return p.done(footprint=(-0.2, 0.2, -0.06, 0.06))


def canvases(B, x, y, z=0.0, yaw=0.0, n=4, seed=0, solid=False):
    """Stretched canvases leaning against a wall, the front one showing its primed face (CT_Paper), the others their
    wooden stretchers; (x, y) = the foot of the stack at the wall, leaning back toward +y."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "canvases")
    p.kind = "prop"
    for k in range(n):
        w = rnd.uniform(0.45, 0.8)
        h = rnd.uniform(0.5, 0.85)
        u = rnd.uniform(-0.1, 0.1)
        v0 = -0.18 + 0.04 * k
        t = 0.2
        bl, br = (u - w / 2, v0, 0.0), (u + w / 2, v0, 0.0)
        tl, tr = (u - w / 2, v0 + t, h), (u + w / 2, v0 + t, h)
        mat = "CT_Paper" if k == n - 1 or rnd.random() < 0.3 else WOODL
        _ft(p.m, mat, [bl, br, tr, tl], (0, -1, 0.3))
        _ft(p.m, WOOD, [(bl[0], bl[1] + 0.02, 0.0), (tl[0], tl[1] + 0.02, h), (tr[0], tr[1] + 0.02, h), (br[0], br[1] + 0.02, 0.0)],
            (0, 1, -0.3))
    return p.done(footprint=(-0.45, 0.45, -0.2, 0.05))


def wall_calendar(B, x, y, z=0.0, yaw=0.0, zc=1.6, cell="paper_typed", head="CT_PlasterRed", solid=False):
    """[wall] A tear-off wall calendar on a card backing: a printed picture panel (head colour), the thick block of days
    (a paper cell) clipped below, a nail at the top."""
    p = kit._P(B, x, y, z, yaw, "wall_calendar")
    p.kind = "wall"
    p.box("CT_PlasterGrey", -0.16, 0.16, -0.004, 0.0, zc - 0.28, zc + 0.2, f="xXyZz")
    p.box(head, -0.14, 0.14, -0.006, -0.004, zc - 0.02, zc + 0.18, f="y")
    p.box("CT_TileWhite", -0.08, 0.08, -0.03, -0.004, zc - 0.26, zc - 0.06, f="xXZz")
    p.card(cell, (-0.08, -0.031, zc - 0.26), (0.08, -0.031, zc - 0.26), (0.08, -0.031, zc - 0.06), (-0.08, -0.031, zc - 0.06))
    p.cyl(STEEL, 0.0, -0.01, zc + 0.19, zc + 0.21, 0.008, segs=4, top=False)
    return p.done()


def bucket(B, x, y, z=0.0, yaw=0.0, mat="CT_Aluminium", solid=False):
    """[prop] A galvanised pail with its wire handle."""
    p = kit._P(B, x, y, z, yaw, "bucket")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.12, 0.0), (0.15, 0.3)], 8, top=False, bottom=True)
    p.tube(STEEL, [(-0.15, 0, 0.29), (-0.1, 0, 0.42), (0.1, 0, 0.42), (0.15, 0, 0.29)], 0.008, 3)
    return p.done()


def herb_bunches(B, a, b, z, n=5, seed=0, mats=("CT_Leaf", "CT_PlasterGreen", "CT_PlasterYellow", "CT_Leaf", "CT_Wood")):
    """Bunches of herbs drying head down on a string from world point a to b at height z (a botanist's kitchen, a
    gardener's porch): a little steel cord, n bunches (a tied stem bundle and a drooping cone of leaves, some gone
    straw-yellow). Hung over heads: no kit item is blocked (kind "hung")."""
    rnd = random.Random(seed)
    L = math.dist(a[:2], b[:2])
    ex, ey = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    yaw = math.degrees(math.atan2(ey, ex))           # local x along a -> b
    mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
    p = kit._P(B, mid[0], mid[1], z, yaw, "herb_line")
    p.kind = "hung"
    p.rod(STEEL, (-L / 2, 0.0, 0.0), (L / 2, 0.0, 0.0), 0.006, 3)
    for k in range(n):
        u = -L / 2 + L * (k + 0.5) / n + rnd.uniform(-0.04, 0.04)
        h = rnd.uniform(0.2, 0.3)
        r = rnd.uniform(0.045, 0.07)
        mt = mats[(k + seed) % len(mats)]
        p.rod(WOODL, (u, 0.0, 0.0), (u, 0.0, -0.08), 0.018, 3)                       # stems
        p.box("CT_Paper", u - 0.014, u + 0.014, -0.014, 0.014, -0.06, -0.04, f="xXyY")  # the twine
        for j in range(3):                                                              # three sprigs splayed
            a = 2 * math.pi * j / 3 + rnd.uniform(-0.4, 0.4)
            du, dv = 0.03 * math.cos(a), 0.03 * math.sin(a)
            hh = h * rnd.uniform(0.75, 1.0)
            p.lathe(mt if j else rnd.choice(mats), u + du * 0.5, dv * 0.5,
                    [(0.008, -0.07), (r * 0.6, -0.07 - hh * 0.4), (r * 0.45, -0.07 - hh * 0.85), (0.0, -0.07 - hh)], 4,
                    top=True)
    return p.done()


def shoe_pair(B, x, y, z=0.0, yaw=0.0, mat="CT_Leather", splay=10.0, solid=False):
    """[prop] A pair of street shoes (low lace-ups) side by side, toes toward -y."""
    p = kit._P(B, x, y, z, yaw, "shoe_pair")
    p.kind = "prop"
    for s in (-1, 1):
        a = math.radians(-s * splay * 0.5)
        ca, sa = math.cos(a), math.sin(a)
        R = lambda u, v, h: (s * 0.075 + u * ca - v * sa, u * sa + v * ca, h)
        sole = [R(-0.045, -0.14, 0.0), R(0.045, -0.14, 0.0), R(0.045, 0.13, 0.0), R(-0.045, 0.13, 0.0)]
        p.loft("CT_ConcreteDark", [sole, [(q[0], q[1], 0.02) for q in sole]], top=False)
        b0 = [R(-0.045, -0.14, 0.02), R(0.045, -0.14, 0.02), R(0.045, 0.13, 0.02), R(-0.045, 0.13, 0.02)]
        b1 = [R(-0.03, -0.1, 0.07), R(0.03, -0.1, 0.07), R(0.04, 0.12, 0.1), R(-0.04, 0.12, 0.1)]
        p.loft(mat, [b0, b1], top=True)
    return p.done(footprint=(-0.13, 0.13, -0.15, 0.14))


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
        p.rod("CT_Paper", (u0_, -0.035, top(u0_)), (u1_, -0.035, top(u1_)), 0.016, 3)
        p.rod("CT_ConcreteDark", (u0_, -0.035, bot(u0_)), (u1_, -0.035, bot(u1_)), 0.022, 3)
    for i in range(7):
        u = -w / 2 + 0.1 + (w - 0.2) * i / 6
        p.lathe(floats, u, -0.05, [(0.0, top(u) - 0.05), (0.04, top(u) - 0.04), (0.04, top(u) + 0.02), (0.0, top(u) + 0.03)], 6, top=False)
    hu, hz = hole[0], top(hole[0]) - (top(hole[0]) - bot(hole[0])) * hole[1]
    p.rod(WOODL, (hu + 0.12, -0.07, hz - 0.1), (hu + 0.2, -0.07, hz + 0.12), 0.022, 3)
    p.rod("CT_Paper", (hu + 0.16, -0.07, hz + 0.0), (hu + 0.05, -0.06, hz - 0.02), 0.006, 3)
    return p.done(pin=(-w / 2 - 0.12, w / 2 + 0.12, -0.09, 0.0, zt - h, zt + 0.03))
