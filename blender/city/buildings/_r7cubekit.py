"""Private surfaces and fixtures of the round-7 look pass over the open flats the last round skipped: the two deep cube
homes (cube_houses: the Duboviks on P-T2H1, the Berzins sisters on P-T1H1) and Rohan Hargreaves's flat 4-03 in the
bridge house (stacked_beam_tower). Each flat is told by its owner through wall coverings, floors, textiles, light and
wear. The cube rooms have no vertical walls: their finishes are built on the shell's own planes (plane_fill: any convex
polygon of a face, clipped to a height band, laid 2-4 mm in front of it, painted with a CT_ colour or papered with an
atlas cell repeated every `tile` m and continuous across the face). Floors, textiles and lamps are copied from the round
6 private kits (_wallflatkit.py, _homes6kit.py) so this branch merges on its own; never import another private kit.
Everything goes into B.detail (or a kit piece) with materials the building's detail already carries: no new draw calls.

    import _r7cubekit as ck
    ck.plane_fill(m, poly, n, "fabric_1", tile=0.55)      # n: the face's unit normal toward the room
"""
import math
import random

import interior_kit as kit

STEEL, BRASS, WOOD, WOODL = "CT_Steel", "CT_Brass", "CT_Wood", "CT_WoodLight"
UP = (0.0, 0.0, 1.0)


# ------------------------------------------------------------------------------------------------ vector helpers
def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _add(a, b, k=1.0):
    return (a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k)


def _dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _unit(a):
    ln = math.sqrt(_dot(a, a)) or 1.0
    return (a[0] / ln, a[1] / ln, a[2] / ln)


def _ft(m, mat, pts, want, uvs=None):
    """A face turned so that its normal points along `want` (any winding given); slivers are dropped."""
    if len(pts) < 3:
        return
    a = pts[0]
    ar = (0.0, 0.0, 0.0)
    for k in range(1, len(pts) - 1):
        ar = _add(ar, _cross(_sub(pts[k], a), _sub(pts[k + 1], a)))
    if math.sqrt(_dot(ar, ar)) / 2 < 2e-5:
        return
    if _dot(ar, want) < 0:
        pts = pts[::-1]
        uvs = uvs[::-1] if uvs else uvs
    if uvs:
        m.face(mat, list(pts), list(uvs))
    else:
        m.face(mat, list(pts))


def _area2(poly):
    return abs(sum(poly[i][0] * poly[i - 1][1] - poly[i - 1][0] * poly[i][1] for i in range(len(poly)))) / 2


def clip_half(poly, p0, nrm):
    """The part of a convex 3D polygon on the side of the plane through p0 that nrm points to."""
    out = []
    n = len(poly)
    for i in range(n):
        p, q = poly[i], poly[(i + 1) % n]
        dp, dq = _dot(_sub(p, p0), nrm), _dot(_sub(q, p0), nrm)
        if dp >= 0:
            out.append(p)
        if (dp >= 0) != (dq >= 0):
            t = dp / (dp - dq)
            out.append(_add(p, _sub(q, p), t))
    return out


def clip_z(poly, z0, z1):
    """A convex 3D polygon cut to the height band z0..z1."""
    poly = clip_half(poly, (0.0, 0.0, z0), (0.0, 0.0, 1.0))
    if len(poly) >= 3:
        poly = clip_half(poly, (0.0, 0.0, z1), (0.0, 0.0, -1.0))
    return poly if len(poly) >= 3 else []


def clip_rect2(poly, x0, x1, y0, y1):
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


def plane_axes(n):
    """In-plane axes of a face with unit normal n: ea horizontal (to the viewer's LEFT seen from the room), eb up the face
    (for a floor: -y)."""
    h = _cross(n, UP)
    ea = _unit(h) if _dot(h, h) > 1e-8 else (1.0, 0.0, 0.0)
    eb = _cross(ea, n)
    return ea, eb


# ------------------------------------------------------------------------------------------------ finishes on any plane
def plane_fill(m, poly, n, fin, tile=0.5, off=0.003, org=(0.0, 0.0, 0.0), z=None, scale=1.0):
    """Cover the convex polygon poly (3D points on one face, n its unit normal toward the room) `off` in front of the
    face with paint (a CT_ material: one face, UVs in metres along the face) or a wallpaper (an atlas cell every `tile`
    m, the pattern continuous over everything filled from the same org). z: (z0, z1) cuts the polygon to a band first."""
    if z is not None:
        poly = clip_z(poly, z[0], z[1])
    if len(poly) < 3:
        return
    ea, eb = plane_axes(n)
    c = _dot(_sub(poly[0], org), n) + off
    ab = [(_dot(_sub(p, org), ea), _dot(_sub(p, org), eb)) for p in poly]
    P = lambda a, b: _add(_add(_add(org, ea, a), eb, b), n, c)
    if fin.startswith("CT_"):
        _ft(m, fin, [P(a, b) for a, b in ab], n, [(-a * scale, b * scale) for a, b in ab])
        return
    cu0, cv0, cu1, cv1 = kit._uvrect(fin)
    a0, a1 = min(q[0] for q in ab), max(q[0] for q in ab)
    b0, b1 = min(q[1] for q in ab), max(q[1] for q in ab)
    for i in range(int(math.floor(a0 / tile)), int(math.ceil(a1 / tile))):
        for j in range(int(math.floor(b0 / tile)), int(math.ceil(b1 / tile))):
            q = clip_rect2(ab, i * tile, (i + 1) * tile, j * tile, (j + 1) * tile)
            if len(q) < 3 or _area2(q) < 2e-5:
                continue
            uvs = [(cu1 - (cu1 - cu0) * ((a - i * tile) / tile), cv0 + (cv1 - cv0) * ((b - j * tile) / tile)) for a, b in q]
            _ft(m, kit.ATLAS_SLOT, [P(a, b) for a, b in q], n, uvs)


def plane_rail(m, poly, n, z0, t, mat, d=0.014):
    """A moulding (dado or picture rail, skirting) across a face at the height z0..z0 + t: its front d in front of the
    face and the two lips back to it. poly: the face's convex polygon, n its normal toward the room."""
    q = clip_z(poly, z0, z0 + t)
    if len(q) < 3:
        return
    ea, eb = plane_axes(n)
    _ft(m, mat, [_add(p, n, d) for p in q], n, [(-_dot(p, ea), _dot(p, eb)) for p in q])
    for zz, sg in ((z0 + t, 1.0), (z0, -1.0)):
        e = [p for p in q if abs(p[2] - zz) < 1e-6]
        if len(e) >= 2:
            a, b = e[0], e[-1]
            if math.dist(a, b) > 0.02:
                _ft(m, mat, [_add(a, n, 0.002), _add(b, n, 0.002), _add(b, n, d), _add(a, n, d)], (eb[0] * sg, eb[1] * sg, eb[2] * sg))


def plane_boards(m, poly, n, mats, z0, z1, w=0.12, gap=0.006, off=0.004, seed=0):
    """Narrow boards laid across a face (horizontal, w wide measured up the face) from z0 to z1, each board a colour from
    mats: tongue-and-groove lining, a boathouse wall. The seams show the face behind them."""
    q = clip_z(poly, z0, z1)
    if len(q) < 3:
        return
    rnd = random.Random(seed)
    ea, eb = plane_axes(n)
    bs = [_dot(p, eb) for p in q]
    b, b1 = min(bs), max(bs)
    while b < b1 - 1e-3:
        e = min(b + w, b1)
        strip = clip_half(clip_half(q, _add((0, 0, 0), eb, b + gap / 2), eb), _add((0, 0, 0), eb, e - gap / 2), _sub((0, 0, 0), eb))
        if len(strip) >= 3:
            _ft(m, rnd.choice(mats), [_add(p, n, off) for p in strip], n, [(-_dot(p, ea), _dot(p, eb)) for p in strip])
        b = e


def star(m, c, n, r, mat, pts=5, inner=0.42, turn=0.0, off=0.004):
    """A flat star (a chalk star, a foil sticker) of radius r centred on c on a face with normal n."""
    ea, eb = plane_axes(n)
    ring = []
    for k in range(2 * pts):
        a = math.pi / 2 + turn + math.pi * k / pts
        rr = r if k % 2 == 0 else r * inner
        ring.append(_add(_add(_add(c, ea, rr * math.cos(a)), eb, rr * math.sin(a)), n, off))
    cc = _add(c, n, off)
    for k in range(len(ring)):
        _ft(m, mat, [cc, ring[k], ring[(k + 1) % len(ring)]], n)


def disc(m, c, n, r, mat, segs=10, off=0.004, squash=1.0):
    """A flat round patch on a face: a worn spot, a moon, a ring stain."""
    ea, eb = plane_axes(n)
    ring = [_add(_add(_add(c, ea, r * math.cos(2 * math.pi * k / segs)), eb, r * squash * math.sin(2 * math.pi * k / segs)), n, off)
            for k in range(segs)]
    _ft(m, mat, ring, n)


def card_on(m, cell, c, n, w, h, off=0.004, turn=0.0):
    """An atlas picture card (a child's drawing, a chart) w x h on a face, centred on c, upright along the face."""
    ea, eb = plane_axes(n)
    ct, st = math.cos(turn), math.sin(turn)
    ax = _add(_sub((0, 0, 0), ea), eb, 0.0)              # the viewer's right
    ax = (ax[0] * ct + eb[0] * st, ax[1] * ct + eb[1] * st, ax[2] * ct + eb[2] * st)
    bx = (eb[0] * ct + ea[0] * st, eb[1] * ct + ea[1] * st, eb[2] * ct + ea[2] * st)
    cu0, cv0, cu1, cv1 = kit._uvrect(cell)
    P = lambda a, b: _add(_add(_add(c, ax, a), bx, b), n, off)
    _ft(m, kit.ATLAS_SLOT, [P(-w / 2, -h / 2), P(w / 2, -h / 2), P(w / 2, h / 2), P(-w / 2, h / 2)], n,
        [(cu0, cv0), (cu1, cv0), (cu1, cv1), (cu0, cv1)])


def dress_band(m, faces, z0, z1, look, org, vcut=None):
    """One level's finish on the given faces: from z0 the dado (paint `lower` or board lining `boards`) up to z0 + dado,
    the rail, then the paint or paper `upper` up to z1; vcut=(v, sign): keep only the side v*sign > v0*sign."""
    dado = look.get("dado")
    for poly, n, side in faces:
        if vcut is not None:
            v0, sg = vcut
            poly = clip_half(poly, (0.0, v0, 0.0), (0.0, sg, 0.0))
            if len(poly) < 3:
                continue
        if dado:
            if look.get("boards"):
                plane_boards(m, poly, n, look["boards"], z0, min(z0 + dado, z1), w=0.11, seed=int(z0 * 10) + side)
                plane_fill(m, poly, n, "CT_ConcreteDark", off=0.002, z=(z0, min(z0 + dado, z1)))
            elif look.get("lower"):
                plane_fill(m, poly, n, look["lower"], off=0.003, z=(z0, min(z0 + dado, z1)), org=org)
        top0 = z0 + dado if dado else z0
        if look.get("upper") and z1 > top0:
            plane_fill(m, poly, n, look["upper"], tile=look.get("tile", 0.5), off=0.003, z=(top0, z1), org=org)
        if dado and look.get("rail") and z1 > z0 + dado:
            plane_rail(m, poly, n, z0 + dado - 0.02, 0.045, look["rail"], d=0.016)
        if look.get("skirt", True) and (dado or look.get("upper")):
            plane_rail(m, poly, n, z0, 0.08, look.get("rail") or "CT_Wood", d=0.012)



def wall_pieces(a, b, z0, z1, holes=()):
    """A vertical wall from floor point a to b (2D, the room on the LEFT seen from above), z0..z1, less the rectangular
    holes [(s0, s1, h0, h1)] (s along the wall from a, h over z0): its free rectangles as (poly, n, 0) for dress_band."""
    L = math.dist(a, b)
    e = ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
    n = (-e[1], e[0], 0.0)
    S = sorted({0.0, L} | {min(max(t, 0.0), L) for hh in holes for t in hh[:2]})
    out = []
    for s0, s1 in zip(S, S[1:]):
        if s1 - s0 < 1e-4:
            continue
        sm = (s0 + s1) / 2
        cuts = sorted((hh[2], hh[3]) for hh in holes if hh[0] < sm < hh[1])
        zs, zlo = [], 0.0
        for h0, h1 in cuts:
            if h0 > zlo + 1e-4:
                zs.append((zlo, h0))
            zlo = max(zlo, h1)
        if z1 - z0 > zlo + 1e-4:
            zs.append((zlo, z1 - z0))
        P = lambda s, z: (a[0] + e[0] * s, a[1] + e[1] * s, z)
        for ha, hb in zs:
            out.append(([P(s0, z0 + ha), P(s1, z0 + ha), P(s1, z0 + hb), P(s0, z0 + hb)], n, 0))
    return out


# ------------------------------------------------------------------------------------------------ floors (axis rectangles of a frame)
def boards(m, rect, z, mats, w=0.14, seg=(1.6, 2.6), seed=0, along="y", under="CT_ConcreteDark"):
    """Floor boards over the axis rectangle (x0, y0, x1, y1) at z: planks w wide running `along`, butt joints staggered,
    a colour per plank length from mats (repeat a material in mats to weight it)."""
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
    if under:
        _ft(m, under, [(x0, y0, z - 0.0015), (x1, y0, z - 0.0015), (x1, y1, z - 0.0015), (x0, y1, z - 0.0015)], UP)


def herringbone(m, rect, z, bl=0.5, bw=0.12, gap=0.005, mats=(WOOD, WOOD, WOODL), border=WOOD, bb=0.12, seed=0):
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
                q = clip_rect2([(p[1], p[0]) for p in c], iu0, iu1, iv0, iv1)
                if len(q) >= 3 and _area2(q) > 2e-5:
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
    plane_fill(m, [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)], UP, cell, tile=tile, off=0.0, org=(x0, y0, z))


def blob(m, mat, x, y, z, rx, ry, n=9, seed=0, rough=0.25, yaw=0.0):
    """A flat irregular patch (a worn spot, a stain, a puddle) lying at z."""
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
    p.kind = "hung"                    # draped over the bed: its sides hang free
    hw, hl = w / 2, l / 2
    p.card_top(cell, -hw, hw, -hl, hl, 0.0, turn=0 if l >= w else 1)
    for s in (-1, 1):
        p.face(side, [(s * hw, -hl, 0.0), (s * hw, hl, 0.0), (s * (hw + 0.02), hl, -drop), (s * (hw + 0.02), -hl, -drop)][::(1 if s > 0 else -1)])
    p.face(side, [(-hw, -hl, 0.0), (hw, -hl, 0.0), (hw + 0.02, -hl - 0.02, -drop), (-hw - 0.02, -hl - 0.02, -drop)][::-1])
    return p.done(top=0.0)


def wall_rug(B, x, y, z, yaw, zc=1.55, w=1.5, h=2.0, cell="rug_0", solid=False):
    """[wall] A carpet hung on the wall over a bed («ковёр на стене»): the atlas rug cell on a thin backing, w x h."""
    p = kit._P(B, x, y, z, yaw, "wall_rug")
    p.kind = "wall"
    p.box("CT_ConcreteDark", -w / 2, w / 2, -0.008, 0.0, zc - h / 2, zc + h / 2, f="xXzZ")
    p.card(cell, (w / 2, -0.009, zc - h / 2), (-w / 2, -0.009, zc - h / 2), (-w / 2, -0.009, zc + h / 2), (w / 2, -0.009, zc + h / 2))
    return p.done()


def lace_runner(B, x, y, z, yaw=0.0, w=0.9, d=0.3, mat="CT_Paper", solid=False):
    """[prop] A crocheted runner on a lid, a bench or a sill: a pale cloth with a scalloped hanging front."""
    p = kit._P(B, x, y, z, yaw, "lace_runner")
    p.kind = "hung"                    # laid over a cushion's edge, its scallops hanging
    p.box(mat, -w / 2, w / 2, -d / 2, d / 2, 0.0, 0.003, f="Z")
    n = 8
    for k in range(n):
        a = -w / 2 + w * k / n
        b = a + w / n
        p.face(mat, [(a, -d / 2 - 0.002, 0.003), (b, -d / 2 - 0.002, 0.003), ((a + b) / 2, -d / 2 - 0.004, -0.06)][::-1])
    return p.done()


def doily(B, x, y, z, yaw=0.0, r=0.17, solid=False):
    """[prop] A crocheted lace doily (white, scalloped edge) under a radio, a vase, a metronome."""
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


def scarf(B, x, y, z, yaw=0.0, mats=("CT_PlasterBlue", "CT_TileWhite"), w=0.2, l=1.2, stripes=8, solid=False):
    """[hung] A long knitted scarf hung over a hook or a peg (x, y, z = the hook): two tails in colour bands."""
    p = kit._P(B, x, y, z, yaw, "scarf")
    p.kind = "hung"
    for k, (dv, dl) in enumerate(((-0.03, 0.0), (0.02, 0.12))):
        L = l / 2 - dl
        for s in range(stripes):
            z0, z1 = -L * (s + 1) / stripes, -L * s / stripes
            p.box(mats[s % len(mats)], -w / 2 + k * 0.03, w / 2 + k * 0.03, dv - 0.008, dv + 0.008, z0, z1, f="yYxX")
    return p.done(footprint=(-w / 2, w / 2 + 0.03, -0.04, 0.04))


# ------------------------------------------------------------------------------------------------ hanging lamps (decor; the real light is the module's B.lamp)
def ceiling_rose(B, x, y, ceiling, r=0.22, mat="CT_Paper"):
    """[ceiling] A moulded plaster rose round a lamp's hook."""
    p = kit._P(B, x, y, ceiling, 0.0, "ceiling_rose")
    p.kind = "ceiling"
    p.lathe(mat, 0, 0, [(r, -0.004), (r * 0.98, -0.014), (r * 0.8, -0.02), (r * 0.72, -0.032), (r * 0.45, -0.036),
                        (r * 0.3, -0.05), (0.0, -0.055)], 10, top=False)
    return p.done()


def abazhur(B, x, y, ceiling, drop=1.0, mat="CT_PlasterRed", fringe="CT_PlasterYellow", r=0.36, rose=True, rose_mat="CT_Paper",
            hb=0.4, fr=0.09):
    """[ceiling] The fabric lampshade over a table («абажур»): a silk bell hb high on a cord, its lining glowing
    (CT_Opal), a fringe fr long round the hem, a plaster rose on the ceiling. drop: from the ceiling to the hem."""
    p = kit._P(B, x, y, ceiling, 0.0, "abazhur")
    p.kind = "ceiling"
    zb = -drop
    k = hb / 0.4
    p.rod(STEEL, (0, 0, -0.03), (0, 0, zb + hb), 0.01, 3)
    prof = [(r * 0.33, zb + 0.4 * k), (r * 0.42, zb + 0.36 * k), (r * 0.62, zb + 0.27 * k), (r * 0.86, zb + 0.15 * k),
            (r, zb + 0.06 * k), (r * 1.03, zb)]
    p.lathe(mat, 0, 0, prof, 12, top=True, a0=0.0)
    p.lathe("CT_Opal", 0, 0, [(q[0] - 0.008, q[1]) for q in prof[::-1]], 12, top=False, a0=0.0)
    p.lathe(fringe, 0, 0, [(r * 1.03 + 0.004, zb + 0.004), (r * 1.06, zb - fr)], 12, top=False, a0=0.0)
    p.lathe(fringe, 0, 0, [(r * 1.06 - 0.006, zb - fr), (r * 1.03 - 0.002, zb + 0.004)], 12, top=False, a0=0.0)
    p.lathe("CT_Opal", 0, 0, [(0.0, zb + 0.08 * k), (0.05, zb + 0.12 * k), (0.04, zb + 0.18 * k), (0.0, zb + 0.2 * k)], 6, top=False)
    out = p.done(pin=(-r, r, -r, r, zb - fr, 0.0))
    if rose:
        ceiling_rose(B, x, y, ceiling, mat=rose_mat)
    return out


def bare_bulb(B, x, y, ceiling, drop=0.7, flex=STEEL):
    """[ceiling] A bare bulb on a flex with a bakelite holder (a hard light, no shade)."""
    p = kit._P(B, x, y, ceiling, 0.0, "bare_bulb")
    p.kind = "ceiling"
    zb = -drop
    p.tube(flex, [(0, 0, -0.01), (0.01, 0.0, zb * 0.5), (0, 0, zb + 0.12)], 0.007, 3)
    p.cyl("CT_Lacquer", 0, 0, zb + 0.06, zb + 0.12, 0.018, 6)
    p.lathe("CT_Opal", 0, 0, [(0.012, zb + 0.06), (0.02, zb + 0.035), (0.035, zb), (0.03, zb - 0.03), (0.0, zb - 0.045)], 8, top=False)
    return p.done(pin=(-0.04, 0.04, -0.04, 0.04, zb - 0.045, 0.0))


def paper_lantern(B, x, y, ceiling, drop=0.8, r=0.24, mat="CT_Paper"):
    """[ceiling] A round paper lantern on a cord."""
    p = kit._P(B, x, y, ceiling, 0.0, "paper_lantern")
    p.kind = "ceiling"
    zc = -drop
    p.rod(STEEL, (0, 0, -0.01), (0, 0, zc + r), 0.006, 3)
    prof = [(0.05, zc + r * 0.98), (r * 0.7, zc + r * 0.72), (r, zc), (r * 0.7, zc - r * 0.72), (0.05, zc - r * 0.98)]
    p.lathe(mat, 0, 0, prof, 12, top=False, a0=0.0)
    p.lathe("CT_Opal", 0, 0, [(0.0, zc - r * 0.98), (0.05, zc - r * 0.98)], 12, top=False)
    return p.done(pin=(-r, r, -r, r, zc - r, 0.0))


def bulkhead(B, x, y, ceiling, drop=0.5, mat=BRASS):
    """[ceiling] A ship's caged bulkhead lamp hung on a short rod: a brass collar, an opal glass, four bars."""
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
    return p.done(pin=(-0.1, 0.1, -0.1, 0.1, zb - 0.03, 0.0))


def enamel_shade(B, x, y, ceiling, drop=0.6, mat="CT_PlasterGreen", r=0.2):
    """[ceiling] A workshop's enamel cone shade on a flex (green outside, white inside), the bulb showing under it."""
    p = kit._P(B, x, y, ceiling, 0.0, "enamel_shade")
    p.kind = "ceiling"
    zb = -drop
    p.rod(STEEL, (0, 0, -0.01), (0, 0, zb + 0.16), 0.007, 3)
    prof = [(0.03, zb + 0.16), (0.06, zb + 0.13), (r * 0.8, zb + 0.05), (r, zb)]
    p.lathe(mat, 0, 0, prof, 10, top=True)
    p.lathe("CT_TileWhite", 0, 0, [(q[0] - 0.006, q[1] - 0.004) for q in prof[::-1]], 10, top=False)
    p.lathe("CT_Opal", 0, 0, [(0.03, zb + 0.08), (0.035, zb + 0.04), (0.0, zb + 0.02)], 6, top=False)
    return p.done(pin=(-r, r, -r, r, zb, 0.0))


# ------------------------------------------------------------------------------------------------ life
def clock_only(B, x, y, z=0.0, yaw=0.0, **kw):
    """kit.wall_clock as decor only (the kit gives every wall clock a readable thing: a looks-only pass drops it)."""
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


def cane(B, x, y, z, yaw=0.0, lean=0.16, mat=WOOD, solid=False):
    """[prop] A walking stick leaning on a chair arm or a wall: a crook handle, a rubber ferrule (x, y = its foot)."""
    p = kit._P(B, x, y, z, yaw, "cane")
    p.kind = "prop"
    top = (0.0, lean, 0.86)
    p.rod(mat, (0.0, 0.0, 0.03), top, 0.022, 5)
    p.cyl("CT_Rubber", 0.0, 0.0, 0.0, 0.035, 0.015, 6)
    p.tube(mat, [top, (0.0, lean + 0.05, 0.92), (0.0, lean + 0.1, 0.9), (0.0, lean + 0.11, 0.84)], 0.022, 5)
    return p.done(footprint=(-0.03, 0.03, -0.03, lean + 0.12))


def oilskin(B, x, y, z, yaw=0.0, mat="CT_PlasterYellow", hang=0.95, solid=False):
    """[hung] A fisherman's oilskin coat hung by its loop on a peg (x, y, z = the peg): a long stiff body, sleeves, a
    hood falling behind."""
    p = kit._P(B, x, y, z, yaw, "oilskin")
    p.kind = "hung"
    p.loft(mat, [[(-0.06, -0.03, -0.03), (0.06, -0.03, -0.03), (0.06, 0.03, -0.03), (-0.06, 0.03, -0.03)],
                 [(-0.19, -0.07, -0.16), (0.19, -0.07, -0.16), (0.19, 0.05, -0.16), (-0.19, 0.05, -0.16)],
                 [(-0.17, -0.08, -0.5), (0.17, -0.08, -0.5), (0.17, 0.05, -0.5), (-0.17, 0.05, -0.5)],
                 [(-0.23, -0.1, -hang), (0.23, -0.1, -hang), (0.23, 0.05, -hang), (-0.23, 0.05, -hang)]], top=False, bottom=True)
    p.hexa(mat, [(-0.1, 0.02, -0.12), (0.1, 0.02, -0.12), (0.1, 0.09, -0.12), (-0.1, 0.09, -0.12)],
           [(-0.07, 0.03, -0.36), (0.07, 0.03, -0.36), (0.07, 0.08, -0.36), (-0.07, 0.08, -0.36)])          # the hood, behind
    for s in (-1, 1):
        p.rod(mat, (s * 0.18, -0.01, -0.18), (s * 0.2, -0.05, -0.66), 0.07, 4)
        p.box("CT_Rubber", s * 0.2 - 0.035, s * 0.2 + 0.035, -0.085, -0.015, -0.7, -0.66, f="xXyYz")      # the cuffs
    p.box("CT_Steel", -0.008, 0.008, -0.105, -0.1, -hang + 0.06, -0.18, f="y")
    for zz in (-0.3, -0.5, -0.7):
        p.box("CT_Steel", -0.03, 0.03, -0.106, -0.1, zz - 0.01, zz + 0.01, f="y")
    return p.done(footprint=(-0.24, 0.24, -0.11, 0.06))


def landing_net(B, x, y, z, yaw=0.0, solid=False):
    """[prop] A landing net leaning in a corner: a long handle, a hoop, the net drawn as a dark cone."""
    p = kit._P(B, x, y, z, yaw, "landing_net")
    p.kind = "prop"
    p.rod(WOODL, (0.0, 0.0, 0.0), (0.0, 0.14, 1.15), 0.025, 4)
    hoop = [(0.22 * math.cos(2 * math.pi * k / 10), 0.16 + 0.04 * math.sin(2 * math.pi * k / 10), 1.37 + 0.22 * math.sin(2 * math.pi * k / 10)) for k in range(11)]
    p.tube(STEEL, hoop, 0.012, 3)
    for k in range(10):
        a, b = hoop[k], hoop[k + 1]
        p.face("CT_ConcreteDark", [a, b, (0.0, 0.08, 1.3)])
        p.face("CT_ConcreteDark", [b, a, (0.0, 0.08, 1.3)])
    return p.done(footprint=(-0.05, 0.05, -0.03, 0.2))


def fish_board(B, x, y, z, yaw=0.0, zc=1.6, solid=False):
    """[wall] A carved fish on a little board (the pike, life size by Thibault's hands): a wooden plaque, the fish's body
    in two tones, a brass plate."""
    p = kit._P(B, x, y, z, yaw, "fish_board")
    p.kind = "wall"
    p.box(WOOD, -0.42, 0.42, -0.025, 0.0, zc - 0.13, zc + 0.13, f="xXyZz")
    body = [(-0.33, zc), (-0.2, zc + 0.07), (0.12, zc + 0.065), (0.26, zc + 0.02), (0.36, zc + 0.07), (0.36, zc - 0.07),
            (0.26, zc - 0.02), (0.12, zc - 0.06), (-0.2, zc - 0.06)]
    p.face("CT_PlasterGreen", [(a, -0.03, b) for a, b in body][::-1])
    p.face("CT_PlasterYellow", [(a, -0.032, b) for a, b in ((-0.2, zc - 0.06), (0.12, zc - 0.06), (0.12, zc - 0.02), (-0.2, zc - 0.02))][::-1])
    p.box("CT_Lacquer", -0.27, -0.25, -0.034, -0.03, zc + 0.01, zc + 0.03, f="y")
    p.box(BRASS, -0.1, 0.1, -0.03, -0.025, zc - 0.12, zc - 0.09, f="y")
    return p.done()


def lures(B, x, y, z, yaw=0.0, zc=1.5, w=0.5, seed=0, solid=False):
    """[wall] A row of fishing lures hung on a cork strip: silver spoons, a red-and-white float, a yellow spinner."""
    p = kit._P(B, x, y, z, yaw, "lures")
    p.kind = "wall"
    rnd = random.Random(seed)
    p.box("CT_WoodLight", -w / 2, w / 2, -0.012, 0.0, zc - 0.03, zc + 0.03, f="xXyZz")
    n = int(w / 0.07)
    for k in range(n):
        u = -w / 2 + 0.04 + k * (w - 0.08) / max(n - 1, 1)
        L = rnd.uniform(0.06, 0.12)
        p.rod(STEEL, (u, -0.014, zc - 0.03), (u, -0.014, zc - 0.03 - L * 0.4), 0.003, 3)
        mat = rnd.choice(("CT_Aluminium", "CT_Aluminium", "CT_PlasterYellow", "CT_SteelRed", BRASS))
        p.box(mat, u - 0.012, u + 0.012, -0.02, -0.012, zc - 0.03 - L, zc - 0.03 - L * 0.4, f="yYxX")
    return p.done()


def chalk_marks(m, pts, z, mat="CT_Paper", seed=0):
    """Chalk stars drawn on a floor at the points pts (x, y, r): flat five-point stars."""
    rnd = random.Random(seed)
    for (x, y, r) in pts:
        star(m, (x, y, z), UP, r, mat, turn=rnd.uniform(0, 1.2), off=0.0)


def tulip_chandelier(B, x, y, ceiling, drop=0.6, arms=3, mat=BRASS, glass="CT_Opal"):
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
    return p.done(pin=(-0.35, 0.35, -0.35, 0.35, zb - 0.03, 0.0))


def tea_glass(B, x, y, z, yaw=0.0, solid=False):
    """[prop] A glass of tea in a brass holder («подстаканник») with a spoon left in it."""
    p = kit._P(B, x, y, z, yaw, "tea_glass")
    p.kind = "prop"
    p.cyl(BRASS, 0, 0, 0.0, 0.07, 0.036, 8, r1=0.04)
    p.cyl("CT_Leather", 0, 0, 0.07, 0.1, 0.039, 8, top=True)
    p.tube(BRASS, [(0.04, 0, 0.02), (0.065, 0, 0.035), (0.065, 0, 0.07), (0.04, 0, 0.085)], 0.008, 3)
    p.rod(STEEL, (0.0, 0.01, 0.06), (0.012, -0.02, 0.16), 0.005, 3)
    return p.done()
