"""Private pieces of the round-10 pass over the twin-cylinder house's two living drums (P-T1H3: Valentina and Hamish
Tadesse, a painter and a fisherman fifty years married; P-T3H1: the Okonkwos, a potter who is away, a barber and their
eight-year-old whale boy). Until now the two drums were one room with different props; here each family's drum gets its
own paint on the drum, wall covering on the waist wall, floor, ceiling, textiles, light fixtures and wear.

Ideas copied from _homes6kit / _wallflatkit (boards, blobs, quilt, runner, picture light, paper lantern) so this branch
merges on its own; never import another private kit. Everything goes into B.detail with materials the building's detail
already carries (no new draw calls); kit pieces follow interior_kit's conventions (kit._P: (x, y) = middle of the
footprint on the floor z, yaw 0 faces -y). Only existing CT_* materials and atlas cells.

    import _r10drumkit as dr
    dr.drum_lining(B, facets, ST, UC, upper="CT_PlasterBlue", lower="CT_Wood", dado=0.9, depth=INNER + 0.003)
"""
import math
import random

import interior_kit as kit

STEEL, BRASS, WOOD, WOODL = "CT_Steel", "CT_Brass", "CT_Wood", "CT_WoodLight"
UP = (0.0, 0.0, 1.0)


# ------------------------------------------------------------------------------------------------ helpers
def _ft(m, mat, pts, want):
    """A face turned so that its normal points along `want` (any winding given); slivers are left out."""
    a = pts[0]
    ar, n = 0.0, [0.0, 0.0, 0.0]
    for k in range(1, len(pts) - 1):
        p_, q_ = pts[k], pts[k + 1]
        u_ = (p_[0] - a[0], p_[1] - a[1], p_[2] - a[2])
        v_ = (q_[0] - a[0], q_[1] - a[1], q_[2] - a[2])
        c = (u_[1] * v_[2] - u_[2] * v_[1], u_[2] * v_[0] - u_[0] * v_[2], u_[0] * v_[1] - u_[1] * v_[0])
        n = [n[0] + c[0], n[1] + c[1], n[2] + c[2]]
        ar += math.sqrt(c[0] ** 2 + c[1] ** 2 + c[2] ** 2) / 2
    if ar < 2e-5:
        return
    if n[0] * want[0] + n[1] * want[1] + n[2] * want[2] < 0:
        pts = pts[::-1]
    m.face(mat, list(pts))


def clip_convex(pts, poly):
    """Clip a 2D polygon by a convex CCW polygon (Sutherland-Hodgman)."""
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


def inside_convex(poly, x, y, margin=0.0):
    n = len(poly)
    for i in range(n):
        a, b = poly[i], poly[(i + 1) % n]
        L = math.hypot(b[0] - a[0], b[1] - a[1]) or 1.0
        if ((b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])) / L < margin:
            return False
    return True


# ------------------------------------------------------------------------------------------------ the drum's walls
def drum_lining(B, facets, z0, z1, upper, lower=None, dado=0.9, rail=None, skirt=WOOD, depth=0.353, hexes=None,
                frieze=None, prail=None):
    """Paint (or boarding) on the inside of the drum's facets, from z0 to z1, laid 3 mm in front of the shell's inner
    sheet and behind the hexagons' frame rings and panes (those sit 6-8 mm in front of it), so the hexagons stay in
    view without holes. facets: [(p0, p1)] outer outline edges (outside on the right, as the shell's _Wall); hexes:
    {facet index: [(u centre, z centre, half width, half height)]} where a projecting rail or picture rail breaks."""
    m = B.detail
    hexes = hexes or {}
    for i, (p0, p1) in enumerate(facets):
        L = math.hypot(p1[0] - p0[0], p1[1] - p0[1])
        d = ((p1[0] - p0[0]) / L, (p1[1] - p0[1]) / L)
        n = (d[1], -d[0])
        inn = (-n[0], -n[1], 0.0)
        W = lambda u, z, dep: (p0[0] + d[0] * u - n[0] * dep, p0[1] + d[1] * u - n[1] * dep, z)
        top = (prail if prail else z1 - z0)
        bands = []
        if lower:
            bands.append((lower, 0.0, dado))
            bands.append((upper, dado, top))
        else:
            bands.append((upper, 0.0, top))
        if prail and frieze:
            bands.append((frieze, prail, z1 - z0))
        for mat, ha, hb in bands:
            if hb - ha > 0.005:
                _ft(m, mat, [W(0, z0 + ha, depth), W(L, z0 + ha, depth), W(L, z0 + hb, depth), W(0, z0 + hb, depth)], inn)

        def strip(zb, h, t, mat):
            cuts = sorted((uc - hw, uc + hw) for uc, zc, hw, hh in hexes.get(i, ()) if zc - hh < zb + h and zc + hh > zb)
            segs, a = [], 0.0
            for c0, c1 in cuts:
                if c0 > a:
                    segs.append((a, c0))
                a = max(a, c1)
            if a < L:
                segs.append((a, L))
            for s0, s1 in segs:
                if s1 - s0 < 0.02:
                    continue
                _ft(m, mat, [W(s0, zb, depth + t), W(s1, zb, depth + t), W(s1, zb + h, depth + t), W(s0, zb + h, depth + t)], inn)
                _ft(m, mat, [W(s0, zb + h, depth), W(s1, zb + h, depth), W(s1, zb + h, depth + t), W(s0, zb + h, depth + t)], UP)
                _ft(m, mat, [W(s0, zb, depth), W(s1, zb, depth), W(s1, zb, depth + t), W(s0, zb, depth + t)], (0, 0, -1))
        if rail and lower:
            strip(z0 + dado - 0.02, 0.045, 0.02, rail)
        if prail:
            strip(z0 + prail - 0.015, 0.03, 0.016, rail or WOOD)
        if skirt:
            strip(z0, 0.11, 0.018, skirt)


def ceiling(m, poly, z, mat):
    """A painted ceiling (the polygon, convex, CCW) facing down at z."""
    pts = [(p[0], p[1], z) for p in poly]
    for k in range(1, len(pts) - 1):
        _ft(m, mat, [pts[0], pts[k], pts[k + 1]], (0, 0, -1))


def ceiling_ring(m, poly, z, w, mat):
    """A painted band `w` wide round the edge of a convex ceiling (a cornice band), 2 mm under it."""
    n = len(poly)
    cx = sum(p[0] for p in poly) / n
    cy = sum(p[1] for p in poly) / n
    for i in range(n):
        a, b = poly[i], poly[(i + 1) % n]
        sh = lambda p: (p[0] + (cx - p[0]) * w / max(0.01, math.hypot(cx - p[0], cy - p[1])),
                        p[1] + (cy - p[1]) * w / max(0.01, math.hypot(cx - p[0], cy - p[1])))
        a2, b2 = sh(a), sh(b)
        _ft(m, mat, [(a[0], a[1], z), (b[0], b[1], z), (b2[0], b2[1], z), (a2[0], a2[1], z)], (0, 0, -1))


# ------------------------------------------------------------------------------------------------ floors and wear
def boards(m, F, rect, z, w=0.16, mats=(WOOD, WOOD, WOODL), gap=0.006, along="u", seed=0, clip=None):
    """A plank floor over the axis rectangle (u0, v0, u1, v1) of F (h3.Fr), top at z; staggered butt joints; clip: a
    convex CCW polygon in world (x, y) the boards are cut to."""
    rnd = random.Random(seed)
    u0, v0, u1, v1 = rect
    a0, a1, b0, b1 = (u0, u1, v0, v1) if along == "u" else (v0, v1, u0, u1)
    P = (lambda a, b: F.p(a, b)) if along == "u" else (lambda a, b: F.p(b, a))
    b = b0
    while b < b1 - 1e-3:
        bb = min(b1, b + w)
        a = a0 - rnd.uniform(0.0, 1.6)
        while a < a1 - 1e-3:
            ae = a + rnd.uniform(1.6, 2.6)
            sa, sb = max(a, a0), min(ae, a1)
            if sb - sa > 0.02:
                mat = rnd.choice(mats)
                q = [P(sa + gap / 2, b + gap / 2), P(sb - gap / 2, b + gap / 2), P(sb - gap / 2, bb - gap / 2),
                     P(sa + gap / 2, bb - gap / 2)]
                if clip:
                    q = clip_convex(q, clip)
                if len(q) >= 3:
                    _ft(m, mat, [(t[0], t[1], z) for t in q], UP)
            a = ae
        b = bb


def blob(m, x, y, z, rx, ry, mat, n=9, seed=0, rot=0.0, rough=0.25):
    """An irregular oval patch on a floor (a worn spot, a stain, a drop of paint)."""
    rnd = random.Random(seed)
    pts = []
    for k in range(n):
        a = 2 * math.pi * k / n
        r = rnd.uniform(1.0 - rough, 1.0)
        cu, cv = rx * r * math.cos(a), ry * r * math.sin(a)
        ca, sa = math.cos(rot), math.sin(rot)
        pts.append((x + cu * ca - cv * sa, y + cu * sa + cv * ca, z))
    _ft(m, mat, pts, UP)


def worn_path(m, pts, z, w, mat, seed=0, step=0.32):
    """Worn patches along a polyline (the way people walk every day): overlapping soft ovals, thinning at the ends."""
    rnd = random.Random(seed)
    k = 0
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        L = math.hypot(bx - ax, by - ay)
        rot = math.atan2(by - ay, bx - ax)
        n = max(1, int(L / step))
        for i in range(n):
            t = (i + 0.5) / n
            x = ax + (bx - ax) * t + rnd.uniform(-0.05, 0.05)
            y = ay + (by - ay) * t + rnd.uniform(-0.05, 0.05)
            blob(m, x, y, z + 0.0005 * (k % 2), step * 0.75, w / 2 * rnd.uniform(0.7, 1.0), mat, n=8, seed=seed * 97 + k,
                 rot=rot)
            k += 1


def drips(m, pts, z, mats, seed=0, every=0.45, r=(0.018, 0.04)):
    """Drops of paint along a polyline (a wet canvas carried in a hurry)."""
    rnd = random.Random(seed)
    k = 0
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        L = math.hypot(bx - ax, by - ay)
        n = max(1, int(L / every))
        for i in range(n):
            t = (i + rnd.uniform(0.2, 0.8)) / n
            x = ax + (bx - ax) * t + rnd.uniform(-0.12, 0.12)
            y = ay + (by - ay) * t + rnd.uniform(-0.12, 0.12)
            rr = rnd.uniform(*r)
            blob(m, x, y, z, rr, rr * rnd.uniform(0.6, 1.0), mats[k % len(mats)], n=7, seed=seed + k, rough=0.35)
            k += 1


def footprints(m, pts, z, mat, seed=0, stride=0.42, size=0.2, gauge=0.09, fade=True):
    """Dusty footprints along a polyline (left, right...), small shoe soles of clay dust; fading toward the end."""
    rnd = random.Random(seed)
    k = 0
    tot = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
    s_all = 0.0
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        L = math.hypot(bx - ax, by - ay)
        ex, ey = (bx - ax) / L, (by - ay) / L
        rot = math.atan2(ey, ex)
        s = (stride / 2) if k == 0 else 0.0
        while s < L:
            if fade and rnd.random() < (s_all + s) / tot * 0.7:
                s += stride
                k += 1
                continue
            sd = gauge if k % 2 else -gauge
            x, y = ax + ex * s - ey * sd, ay + ey * s + ex * sd
            blob(m, x, y, z, size / 2, size * 0.2, mat, n=8, seed=seed * 13 + k, rot=rot + rnd.uniform(-0.15, 0.15),
                 rough=0.15)
            s += stride
            k += 1
        s_all += L


# ------------------------------------------------------------------------------------------------ textiles
def quilt(B, x, y, z=0.0, yaw=0.0, cell="rug_5", side="CT_PlasterBlue", fold="CT_TileWhite", tile=0.55, reach=None):
    """[hung] A bedspread laid over a kit.bed (double) placed at (x, y, z, yaw): an atlas pattern over the top in
    `tile` m repeats (patchwork), plain side drops and foot, a turned-down sheet band at the head."""
    W, Lg = 1.65, 2.1
    hw, hl = W / 2 + 0.045, Lg / 2
    y0 = -hl - 0.005
    y1 = hl * 0.35 - 0.19 if reach is None else reach
    zt = 0.522
    p = kit._P(B, x, y, z, yaw, "quilt")
    p.kind = "hung"
    n = max(1, round((y1 - y0) / tile))
    step = (y1 - y0) / n
    m_ = max(1, round(2 * hw / tile))
    for i in range(m_):
        for k in range(n):
            p.card_top(cell, -hw + 2 * hw * i / m_, -hw + 2 * hw * (i + 1) / m_, y0 + k * step, y0 + (k + 1) * step, zt,
                       turn=(i + k) % 4)
    for s in (-1, 1):
        xo = s * hw
        _ft(p.m, side, [(xo, y0, zt), (xo, y1, zt), (xo, y1, 0.28), (xo, y0, 0.28)], (s, 0.0, 0.0))
    _ft(p.m, side, [(-hw, y0, zt), (hw, y0, zt), (hw, y0, 0.28), (-hw, y0, 0.28)], (0.0, -1.0, 0.0))
    p.box(fold, -hw, hw, y1 - 0.004, y1 + 0.14, zt - 0.03, zt + 0.006, f="yYZ")
    return p.done(pin=(-hw, hw, y0, y1 + 0.14, 0.28, zt + 0.006))


def whale(B, x, y, z, yaw=0.0, L=0.9, mat="CT_PlasterGrey", eye="CT_ShipNavy", spout="CT_TileWhite"):
    """[hung] A whale clumsily sewn onto a bedspread (flat appliqué 3 mm over it): a body, a tail of two flukes, an eye,
    a spout of white stitches. Local x along the whale, nose at +x."""
    p = kit._P(B, x, y, z, yaw, "whale_appliqué")
    p.kind = "hung"
    body = []
    for k in range(14):
        a = 2 * math.pi * k / 14
        rx = L * 0.36
        ry = L * (0.17 if math.sin(a) > 0 else 0.13)
        body.append((rx * math.cos(a) + 0.08 * L, ry * math.sin(a), 0.0))
    _ft(p.m, mat, body, UP)
    t0 = -0.26 * L
    _ft(p.m, mat, [(t0 + 0.02, -0.03 * L, 0.0005), (t0 - 0.16 * L, 0.12 * L, 0.0005), (t0 - 0.1 * L, 0.0, 0.0005),
                   (t0 - 0.16 * L, -0.12 * L, 0.0005), (t0 + 0.02, 0.03 * L, 0.0005)][::1], UP)
    ex, ey = 0.3 * L, 0.03 * L
    _ft(p.m, eye, [(ex + 0.02 * math.cos(2 * math.pi * k / 6), ey + 0.02 * math.sin(2 * math.pi * k / 6), 0.001)
                   for k in range(6)], UP)
    for k, (dx, dy) in enumerate(((0.12, 0.24), (0.06, 0.3), (0.18, 0.3))):
        cx, cy = dx * L, dy * L
        _ft(p.m, spout, [(cx - 0.012, cy - 0.03, 0.001), (cx + 0.012, cy - 0.03, 0.001), (cx + 0.012, cy + 0.03, 0.001),
                         (cx - 0.012, cy + 0.03, 0.001)], UP)
    return p.done(pin=(-0.45 * L, 0.45 * L, -0.2 * L, 0.35 * L, 0.0, 0.002))


def runner(B, x, y, z=0.0, yaw=0.0, w=0.75, d=2.4, cell="rug_3", border="CT_PlasterRed", tile=None):
    """[flat] A long runner: an atlas pattern repeated along it, a plain border."""
    p = kit._P(B, x, y, z, yaw, "runner")
    p.kind = "flat"
    zz = 0.007
    p.box(border, -w / 2, w / 2, -d / 2, d / 2, 0.0, zz, f="xXyYZ")
    iw = w - 0.1
    t = tile or iw
    n = max(1, round((d - 0.1) / t))
    step = (d - 0.1) / n
    for k in range(n):
        p.card_top(cell, -iw / 2, iw / 2, -d / 2 + 0.05 + k * step, -d / 2 + 0.05 + (k + 1) * step, zz + 0.002)
    return p.done()


def drawings_line(B, x, y, z, yaw, w, zc, cells, string="CT_PlasterRed", peg="CT_WoodLight", seed=0):
    """[wall] A child's drawings pegged on a string along a wall (wall at local y 0, the room at -y): the string sags a
    little between two pins, each sheet hangs from two pegs, a touch crooked."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "drawings_line")
    p.kind = "wall"
    yy = -0.012
    sag = 0.05
    pts = [(-w / 2 + w * k / 8, yy, zc - sag * math.sin(math.pi * k / 8)) for k in range(9)]
    for a, b in zip(pts, pts[1:]):
        p.rod(string, a, b, 0.004, 3)
    for s in (-1, 1):
        p.box(BRASS, s * w / 2 - 0.01, s * w / 2 + 0.01, -0.012, 0.0, zc - 0.01, zc + 0.01, f="yxXzZ")
    n = len(cells)
    for k, cell in enumerate(cells):
        u = -w / 2 + w * (k + 0.5) / n
        sz = zc - sag * math.sin(math.pi * (k + 0.5) / n) - 0.012
        sw, sh = 0.26, 0.34
        tilt = rnd.uniform(-0.04, 0.04)
        bl = (u - sw / 2, yy - 0.004, sz - sh + tilt)
        br = (u + sw / 2, yy - 0.004, sz - sh - tilt)
        tr = (u + sw / 2, yy - 0.004, sz - tilt * 0.3)
        tl = (u - sw / 2, yy - 0.004, sz + tilt * 0.3)
        p.card(cell, bl, br, tr, tl)
        for dx in (-0.08, 0.08):
            p.box(peg, u + dx - 0.008, u + dx + 0.008, yy - 0.012, yy - 0.003, sz - 0.04, sz + 0.012, f="yxXzZ")
    return p.done()


# ------------------------------------------------------------------------------------------------ light fixtures
def picture_light(B, x, y, z=0.0, yaw=0.0, zc=2.2, w=0.5, light=False, lumens=240, colour="#FFC27A", radius=4.5):
    """[wall] A brass picture light over a painting: a wall plate, an arm, a trough shade with its lip glowing; with
    light=True the real lamp sits in front of the trough (B.lamp, fixture=False)."""
    p = kit._P(B, x, y, z, yaw, "picture_light")
    p.kind = "wall"
    p.box(BRASS, -0.035, 0.035, -0.015, 0.0, zc - 0.05, zc + 0.05, f="yxXzZ")
    p.rod(BRASS, (0, -0.01, zc), (0, -0.16, zc + 0.07), 0.012, 4)
    p.hexa(BRASS, [(-w / 2, -0.22, zc + 0.04), (w / 2, -0.22, zc + 0.04), (w / 2, -0.12, zc + 0.04), (-w / 2, -0.12, zc + 0.04)],
           [(-w / 2, -0.23, zc + 0.1), (w / 2, -0.23, zc + 0.1), (w / 2, -0.12, zc + 0.09), (-w / 2, -0.12, zc + 0.09)])
    p.box("CT_Opal", -w / 2 + 0.01, w / 2 - 0.01, -0.215, -0.125, zc + 0.035, zc + 0.04, f="z")
    out = p.done()
    if light:
        r = math.radians(yaw)
        lx, ly = x + 0.32 * math.sin(r), y - 0.32 * math.cos(r)
        B.lamp((round(lx, 3), round(ly, 3), z + zc), lumens=lumens, colour=colour, kind="public", radius=radius, fixture=False)
    return out


def paper_lantern(B, x, y, ceiling, drop=0.8, r=0.3, mat="CT_Paper", rib="CT_PlasterYellow", light=False, lumens=380,
                  colour="#FFE0B8", radius=6.0):
    """[ceiling] A big round paper lantern on a cord, two coloured ribs (the cheap cheerful lamp of a young family)."""
    p = kit._P(B, x, y, ceiling, 0.0, "paper_lantern")
    p.kind = "ceiling"
    zc = -drop
    p.rod(STEEL, (0, 0, -0.01), (0, 0, zc + r), 0.006, 3)
    prof = [(0.06, zc + r * 0.98), (r * 0.7, zc + r * 0.72), (r, zc + r * 0.15), (r, zc - r * 0.15), (r * 0.7, zc - r * 0.72),
            (0.06, zc - r * 0.98)]
    p.lathe(mat, 0, 0, prof, 14, top=False, a0=0.0)
    for zz in (zc + r * 0.42, zc - r * 0.42):
        rr = r * math.sqrt(max(0.0, 1 - ((zz - zc) / r) ** 2)) * 0.98 + 0.006
        p.lathe(rib, 0, 0, [(rr, zz - 0.012), (rr, zz + 0.012)], 14, top=False, a0=0.0)
    p.lathe("CT_Opal", 0, 0, [(0.0, zc - r * 0.98), (0.06, zc - r * 0.98)], 10, top=False)
    out = p.done(pin=(-r, r, -r, r, zc - r, 0.0))
    if light:
        B.lamp((x, y, ceiling - drop), lumens=lumens, colour=colour, kind="public", radius=radius, fixture=False)
    return out


def enamel_cone(B, x, y, ceiling, drop=0.85, r=0.27, mat="CT_PlasterYellow", rim="CT_ShipNavy", light=False, lumens=520,
                colour="#FFE4C0", radius=5.5):
    """[ceiling] A coloured enamel cone shade over the table (a kitchen lamp of the 1960s), dark rim, white inside."""
    p = kit._P(B, x, y, ceiling, 0.0, "enamel_cone")
    p.kind = "ceiling"
    zb = -drop
    p.rod(STEEL, (0, 0, -0.01), (0, 0, zb + 0.24), 0.008, 3)
    p.lathe(mat, 0, 0, [(r, zb), (r * 0.78, zb + 0.08), (r * 0.42, zb + 0.18), (0.05, zb + 0.24)], 12, top=True, a0=0.0)
    p.lathe(rim, 0, 0, [(r + 0.006, zb - 0.004), (r + 0.006, zb + 0.014)], 12, top=False, a0=0.0)
    p.lathe("CT_TileWhite", 0, 0, [(0.05, zb + 0.235), (r * 0.42 - 0.006, zb + 0.175), (r * 0.78 - 0.006, zb + 0.075),
                                   (r - 0.006, zb + 0.004)], 12, top=False, a0=0.0)
    p.lathe("CT_Opal", 0, 0, [(0.0, zb + 0.1), (0.05, zb + 0.13), (0.035, zb + 0.18), (0.0, zb + 0.19)], 6, top=False)
    out = p.done(pin=(-r, r, -r, r, zb - 0.004, 0.0))
    if light:
        B.lamp((x, y, ceiling - drop + 0.08), lumens=lumens, colour=colour, kind="public", radius=radius, fixture=False)
    return out


def ceiling_rose(B, x, y, ceiling, r=0.22, mat="CT_Paper"):
    p = kit._P(B, x, y, ceiling, 0.0, "ceiling_rose")
    p.kind = "ceiling"
    p.lathe(mat, 0, 0, [(r, -0.008), (r * 0.8, -0.022), (r * 0.45, -0.03), (0.0, -0.032)], 12, top=False, a0=0.0)
    return p.done(pin=(-r, r, -r, r, -0.032, 0.0))


# ------------------------------------------------------------------------------------------------ small things
def oilskin(B, x, y, z, yaw=0.0, mat="CT_PlasterYellow", w=0.5, hang=0.85):
    """[hung] An oilskin fishing jacket hanging from a peg (wall at local y 0): shoulders, a long stiff body, sleeves."""
    p = kit._P(B, x, y, z, yaw, "oilskin")
    p.kind = "wall"
    p.box(WOOD, -0.02, 0.02, -0.08, 0.0, -0.02, 0.02, f="yxXzZ")
    p.hexa(mat, [(-w / 2, -0.12, -hang), (w / 2, -0.12, -hang), (w / 2, -0.03, -hang), (-w / 2, -0.03, -hang)],
           [(-0.12, -0.1, -0.02), (0.12, -0.1, -0.02), (0.12, -0.04, -0.02), (-0.12, -0.04, -0.02)], f="all")
    for s in (-1, 1):
        p.rod(mat, (s * 0.16, -0.08, -0.1), (s * 0.24, -0.1, -hang * 0.8), 0.07, 4)
    p.box("CT_PlasterYellow" if mat != "CT_PlasterYellow" else "CT_Leather", -0.05, 0.05, -0.125, -0.115, -0.2, -0.04,
          f="y")
    return p.done()


def toy_whale(B, x, y, z, yaw=0.0, mat="CT_PlasterGrey", belly="CT_TileWhite", L=0.34):
    """[prop] A clay whale (Emiliano's, with its tail; local x along it): a lathed body lying on its side, two flukes."""
    p = kit._P(B, x, y, z, yaw, "toy_whale")
    p.kind = "prop"
    h = L * 0.22
    p.rod(mat, (-L * 0.35, 0, h), (L * 0.4, 0, h), h * 1.6, 6)
    p.box(belly, -L * 0.25, L * 0.35, -h * 0.55, h * 0.55, 0.002, h * 0.35, f="xXyYZ")
    for s in (-1, 1):
        p.hexa(mat, [(-L * 0.38, 0.0, h), (-L * 0.55, s * L * 0.18, h * 1.1), (-L * 0.5, s * L * 0.2, h * 1.1),
                     (-L * 0.38, s * 0.01, h)],
               [(-L * 0.38, 0.0, h + 0.012), (-L * 0.55, s * L * 0.18, h * 1.1 + 0.012),
                (-L * 0.5, s * L * 0.2, h * 1.1 + 0.012), (-L * 0.38, s * 0.01, h + 0.012)])
    return p.done(top=h * 1.8)


def satchel(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed", flap="CT_ShipNavy"):
    """[prop] A school satchel dropped on the floor, leaning: a box, a flap, two straps."""
    p = kit._P(B, x, y, z, yaw, "satchel")
    p.kind = "prop"
    p.box(mat, -0.17, 0.17, -0.06, 0.06, 0.0, 0.3, f="xXyYZ")
    p.box(flap, -0.172, 0.172, -0.068, 0.0, 0.14, 0.302, f="xXyZ")
    p.box(BRASS, -0.02, 0.02, -0.07, -0.066, 0.15, 0.18, f="y")
    for s in (-1, 1):
        p.box(flap, s * 0.1 - 0.02, s * 0.1 + 0.02, 0.06, 0.07, 0.04, 0.29, f="Y")
    return p.done(top=0.3)


def barber_kit(B, x, y, z, yaw=0.0):
    """[prop] Yasmin's things left out: a folded barber's cape, scissors and a comb on it, a hand mirror."""
    p = kit._P(B, x, y, z, yaw, "barber_kit")
    p.kind = "prop"
    p.box("CT_ShipNavy", -0.16, 0.16, -0.11, 0.11, 0.0, 0.03, f="xXyYZ")
    p.box("CT_ShipCream", -0.16, 0.16, -0.112, -0.105, 0.012, 0.018, f="y")
    for s in (-1, 1):
        p.rod("CT_Aluminium", (-0.02, s * 0.004, 0.034), (0.1, s * 0.02, 0.034), 0.006, 3)
        p.cyl("CT_Lacquer", -0.04, s * 0.02, 0.031, 0.036, 0.018, 6)
    p.box("CT_Lacquer", -0.12, 0.0, 0.05, 0.075, 0.03, 0.036, f="xXyYZ")
    p.cyl("CT_PlasterRed", 0.24, 0.0, 0.0, 0.012, 0.07, 10)
    p.cyl("CT_Glass", 0.24, 0.0, 0.012, 0.014, 0.06, 10)
    p.box("CT_PlasterRed", 0.3, 0.42, -0.012, 0.012, 0.0, 0.012, f="xXyYZ")
    return p.done(top=0.036)


# ------------------------------------------------------------------------------------------------ wear by repainting
def _seg_d(x, y, a, b):
    ex, ey = b[0] - a[0], b[1] - a[1]
    L2 = ex * ex + ey * ey or 1e-9
    t = max(0.0, min(1.0, ((x - a[0]) * ex + (y - a[1]) * ey) / L2))
    return math.hypot(x - a[0] - ex * t, y - a[1] - ey * t)


def _floor_faces(m, z):
    for k, f in enumerate(m.faces):
        V = [m.verts[i] for i in f[1]]
        if all(abs(v[2] - z) < 1e-4 for v in V):
            yield k, f, sum(v[0] for v in V) / len(V), sum(v[1] for v in V) / len(V)


def worn_staves(m, pts, z, w, old, new, seed=0):
    """A worn way across a parquet already laid at z: the staves whose middle lies within w/2 of the polyline lose their
    varnish (repainted `new`, more often near the middle of the way). No face added."""
    rnd = random.Random(seed)
    n = 0
    for k, f, cx, cy in list(_floor_faces(m, z)):
        if f[0] not in old:
            continue
        d = min(_seg_d(cx, cy, a, b) for a, b in zip(pts, pts[1:]))
        if d < w / 2 and rnd.random() < 0.95 - 0.8 * d / (w / 2):
            m.faces[k] = (new,) + tuple(f[1:])
            n += 1
    return n


def worn_boards(m, spots, z, old, new, seed=0):
    """Paint worn off painted floorboards where people stand: an oval patch (`new`) cut to each board under it at
    (x, y, r), 2 mm over the board, clipped to the board's own outline (so the wear follows the planks)."""
    rnd = random.Random(seed)
    for (x, y), r in spots:
        ring = [(x + r * rnd.uniform(0.8, 1.0) * math.cos(2 * math.pi * k / 10),
                 y + r * 0.75 * rnd.uniform(0.8, 1.0) * math.sin(2 * math.pi * k / 10)) for k in range(10)]
        for k, f, cx, cy in list(_floor_faces(m, z)):
            if f[0] != old or math.hypot(cx - x, cy - y) > r + 2.7:
                continue
            V = [m.verts[i] for i in f[1]]
            poly = [(v[0], v[1]) for v in V]
            ar = sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1] for i in range(len(poly)))
            if ar < 0:
                poly = poly[::-1]
            cl = clip_convex(ring, poly)
            if len(cl) >= 3:
                _ft(m, new, [(q[0], q[1], z + 0.0015) for q in cl], UP)
