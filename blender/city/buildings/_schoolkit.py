"""Private pieces of the school and the polyclinic's round-4 look pass (2026-12-22): room finishes and the things that tell
who works there, on top of interior_kit's piece builder (kit._P: (x, y) = middle of the footprint on the floor z, yaw 0
faces -y; [wall] pieces: (x, y) on the wall face, the body standing out toward the facing; props take z = the top of the
surface they stand on). Copied ideas from the flats / culture leap kits (wall finishes, herringbone) so the branches
merge independently; _carekit is CALLED, never edited. Only existing CT_* materials and atlas cells.

    import _schoolkit as sk
    sk.finish(B.detail, (x0, y0), (x1, y1), holes=[(s0, s1, h0, h1)], lower="CT_PlasterGreen", upper="CT_Plaster")

Finishes (straight into a mesh, the room on the LEFT of a -> b seen from above; holes measured along a -> b):
  wall_band (paint up a wall, holes left open), wall_strip (a moulding: dado / picture rail / skirting), finish (a whole
  wall: lower paint, upper paint, frieze over a picture rail, rails), planks (a floor of long boards with staggered
  joints), herringbone (a «ёлочка» parquet with a border frieze; it leaves small gaps at the row seams, so the school
  uses planks), checker (a tiled floor or square parquet of two materials with a border), oilcloth (an atlas pattern on a table top with its
  edges hanging down: a kit prop).
Wall: portrait (a framed portrait of a scientist / writer built of flats: sepia ground, dark bust, an oval mount),
  diploma (a framed certificate with a red seal), chart_frame (an atlas chart in a slim wooden frame on a rail).
Floor: plant_stand (a stepped wooden flower stand, pot plants on its steps), plinth_bust (a white plaster bust on a
  wooden pedestal: a tall piece for a hall), waste_bin, enamel_stool, palm_tub (a big wooden tub with interior_kit's
  palm growing in it), photo_screen (a two-sided exhibition screen with prints and atlas pictures).
Props: desk_kit (exercise books, a pencil case, an inkwell and a pen on a pupil's desk), pointer, apples (a bowl of apples),
  bread_plate, salt_pot, kompot (a jug and glasses of stewed-fruit drink), papers (a stack of case cards).
"""
import math
import random

import interior_kit as kit
import _carekit as ck

WOOD, WOODL, BRASS = "CT_Wood", "CT_WoodLight", "CT_Brass"


def _ft(m, mat, pts, want):
    """A face turned so that its normal points along `want` (any winding given)."""
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    if n[0] * want[0] + n[1] * want[1] + n[2] * want[2] < 0:
        pts = list(pts)[::-1]
    m.face(mat, list(pts))


def _quad_uv(m, pts, uvs, want):
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    nn = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    if nn[0] * want[0] + nn[1] * want[1] + nn[2] * want[2] < 0:
        pts, uvs = pts[::-1], uvs[::-1]
    m.face(kit.ATLAS_SLOT, list(pts), list(uvs))


# ================================================================================================ wall finishes
def _axes(a, b):
    L = math.dist(a, b)
    e = ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
    n = (-e[1], e[0])

    def P(s, d, z):
        return (a[0] + e[0] * s + n[0] * d, a[1] + e[1] * s + n[1] * d, z)
    return L, P, (n[0], n[1], 0.0), (e[0], e[1], 0.0)


def _free_rects(L, ha, hb, holes):
    """The parts of the band [0, L] x [ha, hb] outside the holes [(s0, s1, h0, h1)], merged along s."""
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


def wall_band(m, a, b, ha, hb, fin, holes=(), off=0.005, tile=0.5, z0=0.0):
    """Cover the wall a -> b from z0 + ha to z0 + hb, `off` in front of it, with paint (a CT_ material) or an atlas
    pattern repeated every `tile` m, leaving the holes [(s0, s1, h0, h1)] open. 2 tris a free rectangle (paint)."""
    L, P, wn, we = _axes(a, b)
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
                fa, fb = (sa - i * tile) / tile, (sb - i * tile) / tile
                ga, gb = (za - j * tile) / tile, (zb - j * tile) / tile
                U = lambda f: cu1 - (cu1 - cu0) * f
                V = lambda g: cv0 + (cv1 - cv0) * g
                _quad_uv(m, [P(sa, off, z0 + za), P(sb, off, z0 + za), P(sb, off, z0 + zb), P(sa, off, z0 + zb)],
                         [(U(fa), V(ga)), (U(fb), V(ga)), (U(fb), V(gb)), (U(fa), V(gb))], wn)


def wall_strip(m, a, b, h, t, d, mat, holes=(), bottom=True, z0=0.0):
    """A moulding along the wall a -> b: from z0 + h up t, standing d out (front, top, bottom, end caps at holes)."""
    L, P, wn, we = _axes(a, b)
    for s0, s1, h0, h1 in _free_rects(L, h, h + t, holes):
        za, zb = z0 + h0, z0 + h1
        _ft(m, mat, [P(s0, d, za), P(s1, d, za), P(s1, d, zb), P(s0, d, zb)], wn)
        _ft(m, mat, [P(s0, 0.0, zb), P(s1, 0.0, zb), P(s1, d, zb), P(s0, d, zb)], (0.0, 0.0, 1.0))
        if bottom:
            _ft(m, mat, [P(s0, 0.0, za), P(s1, 0.0, za), P(s1, d, za), P(s0, d, za)], (0.0, 0.0, -1.0))
        for s, sg in ((s0, -1.0), (s1, 1.0)):
            if 1e-3 < s < L - 1e-3:
                _ft(m, mat, [P(s, 0.0, za), P(s, d, za), P(s, d, zb), P(s, 0.0, zb)], (we[0] * sg, we[1] * sg, 0.0))


def piece_holes(B, a, b, near=0.08, pad=0.01):
    """Holes [(s0, s1, h0, h1)] in a paint band on the wall a -> b for every wall piece of the kit hanging on it
    (posters, boards, drawings of the dress sets...): a flat poster lies closer to the wall than the paint would, so
    the paint leaves its place bare and the piece keeps showing."""
    L, P, wn, we = _axes(a, b)
    out = []
    for it in getattr(B, "kit_items", []):
        if it["kind"] != "wall" or it.get("dress"):        # a dress set's poster comes and goes: no bare patch
            continue
        ss, dd = [], []
        for (px, py) in it["foot"]:
            ss.append((px - a[0]) * we[0] + (py - a[1]) * we[1])
            dd.append((px - a[0]) * wn[0] + (py - a[1]) * wn[1])
        if min(dd) > near or max(dd) < -0.05 or max(ss) < 0 or min(ss) > L:
            continue
        out.append((min(ss) - pad, max(ss) + pad, it["z0"] - pad, it["z1"] + pad))
    return out


def finish(m, a, b, top, holes=(), lower=None, dado=1.3, upper="CT_Plaster", prail=None, frieze=None,
           rail=WOOD, skirt=None, off=0.0025, B=None):
    """A whole wall dressed: lower paint up to `dado` (None: keep what is there), upper paint from the dado (or 0 when no
    lower) to the picture rail `prail` (or the ceiling `top`), a frieze from prail to the top, a dado rail and a picture
    rail in `rail`, an optional skirting. Holes (doors, windows) stay open; with B, the paint also leaves the places of
    the wall pieces already hung there (piece_holes), so flat posters are never painted over; the paint lies 2.5 mm
    off the wall, under the 4 mm of a poster of the dress sets."""
    start = dado if lower is not None or dado else 0.0
    ph = list(holes) + (piece_holes(B, a, b) if B is not None else [])
    if lower:
        wall_band(m, a, b, 0.0, dado, lower, ph, off)
    if upper:
        wall_band(m, a, b, start, prail or top, upper, ph, off)
    if prail and frieze:
        wall_band(m, a, b, prail, top, frieze, ph, off)
    if rail and lower:
        wall_strip(m, a, b, dado - 0.03, 0.05, 0.025, rail, holes)
    if prail and rail:
        wall_strip(m, a, b, prail - 0.02, 0.035, 0.02, rail, holes)
    if skirt:
        wall_strip(m, a, b, 0.0, 0.1, 0.02, skirt, holes, bottom=False)


# ================================================================================================ floors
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


def herringbone(m, rect, z, bl=0.46, bw=0.115, gap=0.004, mats=(WOOD, WOOD, WOOD, WOODL), border=WOOD, bb=0.16,
                seed=0, along="y"):
    """A herringbone («ёлочка») parquet over the axis rectangle (x0, y0, x1, y1) at z: blocks bl x bw at 45 degrees in
    rows along `along`, clipped to the rectangle less a border frieze bb wide. Top faces only (2 tris a block)."""
    rnd = random.Random(seed)
    x0, y0, x1, y1 = rect
    up = (0.0, 0.0, 1.0)
    ix0, iy0, ix1, iy1 = x0 + bb, y0 + bb, x1 - bb, y1 - bb
    if along == "y":
        conv = lambda s, t: (t, s)
        s_lo, s_hi, t_lo, t_hi = iy0, iy1, ix0, ix1
    else:
        conv = lambda s, t: (s, t)
        s_lo, s_hi, t_lo, t_hi = ix0, ix1, iy0, iy1
    r2 = math.sqrt(0.5)
    step = bw / r2
    rowp = 2 * bl * r2
    t = t_lo - rowp
    while t < t_hi + rowp:
        s = s_lo - bl
        while s < s_hi + bl:
            for side in (-1, 1):
                ds, dt = r2, side * r2
                ns, nt = -r2 * side, r2
                o = (s + step * 0.5, t) if side < 0 else (s, t)
                g = gap / 2
                c = [(o[0] + ns * g, o[1] + nt * g), (o[0] + ds * (bl - g) + ns * g, o[1] + dt * (bl - g) + nt * g),
                     (o[0] + ds * (bl - g) + ns * (bw - g), o[1] + dt * (bl - g) + nt * (bw - g)),
                     (o[0] + ns * (bw - g), o[1] + nt * (bw - g))]
                cl = _clip_poly(c, s_lo, s_hi, t_lo, t_hi)
                if len(cl) >= 3:
                    pts = [conv(p[0], p[1]) for p in cl]
                    _ft(m, rnd.choice(mats), [(p[0], p[1], z) for p in pts], up)
            s += step
        t += rowp
    for (a0, a1, b0, b1) in ((x0, x1, y0, iy0), (x0, x1, iy1, y1), (x0, ix0, iy0, iy1), (ix1, x1, iy0, iy1)):
        if a1 - a0 > 1e-3 and b1 - b0 > 1e-3:
            _ft(m, border, [(a0, b0, z), (a1, b0, z), (a1, b1, z), (a0, b1, z)], up)
    # under the field, the screed that shows in the joints
    _ft(m, border, [(ix0, iy0, z - 0.002), (ix1, iy0, z - 0.002), (ix1, iy1, z - 0.002), (ix0, iy1, z - 0.002)], up)


def checker(m, x0, x1, y0, y1, z, s=0.5, mats=("CT_TileWhite", "CT_PlasterGrey"), border=None, bw=0.3, diag=False):
    """A tiled floor: squares s of two materials over the rectangle less a border bw wide (border None: no border).
    Squares of one colour in a row are merged into runs where they touch (diag=False: a plain checkerboard)."""
    up = (0.0, 0.0, 1.0)
    ix0, ix1, iy0, iy1 = (x0 + bw, x1 - bw, y0 + bw, y1 - bw) if border else (x0, x1, y0, y1)
    nx = int(math.ceil((ix1 - ix0) / s - 1e-6))
    ny = int(math.ceil((iy1 - iy0) / s - 1e-6))
    for j in range(ny):
        ya, yb = iy0 + j * s, min(iy1, iy0 + (j + 1) * s)
        for i in range(nx):
            xa, xb = ix0 + i * s, min(ix1, ix0 + (i + 1) * s)
            _ft(m, mats[(i + j) % 2], [(xa, ya, z), (xb, ya, z), (xb, yb, z), (xa, yb, z)], up)
    if border:
        for (a0, a1, b0, b1) in ((x0, x1, y0, iy0), (x0, x1, iy1, y1), (x0, ix0, iy0, iy1), (ix1, x1, iy0, iy1)):
            _ft(m, border, [(a0, b0, z), (a1, b0, z), (a1, b1, z), (a0, b1, z)], up)


def oilcloth(B, x, y, z, yaw=0.0, w=2.4, d=0.8, cell="fabric_4", drop=0.12, over=0.05, solid=False):
    """[prop] An oilcloth over a table top (x, y, z = the middle of the top, w along the piece's x): the pattern in
    squares d x d along the top (never stretched), its edges hanging `drop` down on all four sides."""
    p = kit._P(B, x, y, z, yaw, "oilcloth")
    p.kind = "prop"
    W, D = w / 2 + over, d / 2 + over
    zt = 0.004
    n = max(1, int(round(2 * W / (2 * D))))
    sw = 2 * W / n
    for i in range(n):
        p.card_top(cell, -W + i * sw, -W + (i + 1) * sw, -D, D, zt)
    # hanging edges: a strip of the same pattern (a thin slice of the cell, so nothing stretches much)
    fr = drop / (2 * D)
    for i in range(n):
        xa, xb = -W + i * sw, -W + (i + 1) * sw
        p.card_front(cell, xa, xb, zt - drop, zt, -D, rect=(0.0, 0.0, 1.0, fr))
        p.card_back(cell, xa, xb, zt - drop, zt, D, rect=(0.0, 1.0 - fr, 1.0, 1.0))
    fr2 = drop / (2 * D)
    p.card_side(cell, -D, D, zt - drop, zt, W, facing=1, rect=(0.0, 0.0, 1.0, fr2))
    p.card_side(cell, -D, D, zt - drop, zt, -W, facing=-1, rect=(0.0, 0.0, 1.0, fr2))
    return p.done(pin=(-W, W, -D, D, 0.0, zt))        # it lies on the top: the hem is not its base


# ================================================================================================ wall pieces
def portrait(B, x, y, z=0.0, yaw=0.0, zc=2.6, w=0.42, h=0.54, seed=0, frame=WOOD, solid=False):
    """[wall] A framed portrait of a great man of science or letters (no atlas cell: flats): a sepia ground, an oval-ish
    mount, a dark coat, a pale face, hair or a beard by seed. ~40 tris."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "portrait")
    p.kind = "wall"
    z0, z1 = zc - h / 2, zc + h / 2
    f = 0.035
    p.box(frame, -w / 2 - f, w / 2 + f, -0.03, 0.0, z0 - f, z1 + f, f="xXyZz")
    p.box("CT_PlasterYellow" if seed % 2 else "CT_Paper", -w / 2, w / 2, -0.034, -0.03, z0, z1, f="y")
    # the oval mount: an octagon of the ground's darker tone
    cz = zc + 0.01
    rx, rz = w * 0.38, h * 0.4
    pts = [(rx * math.cos(k * math.pi / 4 + math.pi / 8), -0.036, cz + rz * math.sin(k * math.pi / 4 + math.pi / 8)) for k in range(8)]
    ground = "CT_PlasterGrey" if seed % 3 else "CT_PlasterBlue"
    for k in range(8):
        _ft(p.m, ground, [(0.0, -0.036, cz), pts[k], pts[(k + 1) % 8]], (0, -1, 0))
    coat = rnd.choice(("CT_ConcreteDark", "CT_Rubber", "CT_Leather"))
    # shoulders: a trapezoid, the head a hexagon, hair / beard a darker cap / chin
    yb = -0.038
    sh = [(-rx * 0.95, yb, cz - rz * 0.92), (rx * 0.95, yb, cz - rz * 0.92), (rx * 0.55, yb, cz - rz * 0.2), (-rx * 0.55, yb, cz - rz * 0.2)]
    _ft(p.m, coat, sh, (0, -1, 0))
    _ft(p.m, "CT_TileWhite", [(-0.03, yb - 0.001, cz - rz * 0.62), (0.03, yb - 0.001, cz - rz * 0.62), (0.0, yb - 0.001, cz - rz * 0.25)], (0, -1, 0))
    hr, hz = rx * 0.36, cz + rz * 0.2
    head = [(hr * math.cos(k * math.pi / 3), yb - 0.002, hz + hr * 1.25 * math.sin(k * math.pi / 3)) for k in range(6)]
    for k in range(6):
        _ft(p.m, "CT_PlasterPink", [(0.0, yb - 0.002, hz), head[k], head[(k + 1) % 6]], (0, -1, 0))
    kind = seed % 4
    dark = "CT_ConcreteDark" if kind != 2 else "CT_PlasterGrey"
    yh = yb - 0.003
    if kind in (0, 2):        # a beard
        _ft(p.m, dark, [(-hr, yh, hz - 0.01), (hr, yh, hz - 0.01), (hr * 0.4, yh, hz - hr * 1.6), (-hr * 0.4, yh, hz - hr * 1.6)], (0, -1, 0))
    if kind in (1, 2, 3):     # hair on top
        _ft(p.m, dark, [(-hr * 1.05, yh, hz + hr * 0.6), (hr * 1.05, yh, hz + hr * 0.6), (hr * 0.7, yh, hz + hr * 1.3), (-hr * 0.7, yh, hz + hr * 1.3)], (0, -1, 0))
    if kind == 3:             # spectacles
        p.box("CT_Brass", -hr * 0.75, hr * 0.75, yh - 0.002, yh - 0.001, hz + 0.0, hz + 0.008, f="y")
    # a brass name plate under the picture
    p.box(BRASS, -0.08, 0.08, -0.04, -0.03, z0 - f - 0.005, z0 - f + 0.025, f="yZ")
    return p.done()


def diploma(B, x, y, z=0.0, yaw=0.0, zc=1.8, w=0.3, h=0.4, cell="paper_typed", frame="CT_Frame", seal=True, solid=False):
    """[wall] A framed certificate behind glass: a slim frame, the typed sheet (atlas cell, whole), a red wax seal."""
    p = kit._P(B, x, y, z, yaw, "diploma")
    p.kind = "wall"
    f = 0.025
    z0, z1 = zc - h / 2, zc + h / 2
    p.box(frame, -w / 2 - f, w / 2 + f, -0.022, 0.0, z0 - f, z1 + f, f="xXyZz")
    p.box("CT_Paper", -w / 2, w / 2, -0.025, -0.022, z0, z1, f="y")
    p.label(cell, 0.0, zc + 0.03, -0.026, w - 0.06, h - 0.12)
    if seal:
        p.box("CT_SteelRed", w / 2 - 0.09, w / 2 - 0.04, -0.028, -0.025, z0 + 0.03, z0 + 0.08, f="y")
    return p.done()


def chart_frame(B, x, y, z=0.0, yaw=0.0, cell="chart_periodic", zc=2.5, w=1.0, frame=WOOD, solid=False):
    """[wall] A school chart (an atlas cell, its own aspect) on a wooden roller rail top and bottom, hung on a cord."""
    p = kit._P(B, x, y, z, yaw, "chart_frame")
    p.kind = "wall"
    u0, v0, u1, v1 = kit._uvrect(cell)
    h = w * (v1 - v0) / max(1e-6, (u1 - u0))
    z0, z1 = zc - h / 2, zc + h / 2
    p.card_front(cell, -w / 2, w / 2, z0, z1, -0.012)
    p.box("CT_Paper", -w / 2, w / 2, -0.011, -0.004, z0, z1, f="xXZz")
    for zz in (z0 - 0.02, z1):
        p.box(frame, -w / 2 - 0.04, w / 2 + 0.04, -0.03, -0.0, zz, zz + 0.025, f="xXyZz")
    p.rod("CT_Rubber", (-w / 2 + 0.05, -0.012, z1 + 0.025), (0.0, -0.004, z1 + 0.2), 0.006, 3)
    p.rod("CT_Rubber", (w / 2 - 0.05, -0.012, z1 + 0.025), (0.0, -0.004, z1 + 0.2), 0.006, 3)
    return p.done()


# ================================================================================================ floor pieces
def plant_stand(B, x, y, z=0.0, yaw=0.0, w=0.9, steps=3, seed=0, solid=False):
    """[wall] A stepped wooden flower stand («этажерка для цветов») against a wall: steps rising to the back, a pot plant
    on each (the pots are _carekit pot plants). The nature corner of a classroom."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "plant_stand")
    p.kind = "floor"
    dstep = 0.18
    for k in range(steps):
        yb = -0.06 - dstep * (steps - 1 - k)
        zt = 0.35 + 0.3 * k
        p.box(WOODL, -w / 2, w / 2, yb - dstep, yb, zt - 0.025, zt)
        for sx in (-w / 2 + 0.02, w / 2 - 0.04):
            p.box(WOOD, sx, sx + 0.02, yb - dstep + 0.02, yb - dstep + 0.045, 0.0, zt - 0.025, f="xXyY")
    for sx in (-w / 2 + 0.02, w / 2 - 0.04):
        p.box(WOOD, sx, sx + 0.02, -0.05, -0.025, 0.0, 0.35 + 0.3 * (steps - 1), f="xXyY")
    r = p.done(footprint=(-w / 2, w / 2, -0.06 - dstep * steps, 0.0))
    a = math.radians(yaw)
    for k in range(steps):
        yb = -0.06 - dstep * (steps - 1 - k) - dstep / 2
        zt = 0.35 + 0.3 * k
        for j, lx in enumerate((-w / 4, w / 4) if k % 2 == 0 else (0.0,)):
            wx = x + lx * math.cos(a) - yb * math.sin(a)
            wy = y + lx * math.sin(a) + yb * math.cos(a)
            ck.pot_plant(B, wx, wy, z + zt, yaw, kind=rnd.choice(("tuft", "flower", "cactus", "tuft")),
                         pot=rnd.choice(("CT_PlasterRed", "CT_TileWhite", "CT_PlasterYellow", "CT_PlasterBlue")), seed=seed * 7 + k * 3 + j)
    return r


def plinth_bust(B, x, y, z=0.0, yaw=0.0, h=1.15, mat="CT_Paper", base=WOOD, solid=True):
    """A white plaster bust on a square wooden pedestal (a tall piece for a hall): ~60 tris."""
    p = kit._P(B, x, y, z, yaw, "plinth_bust")
    s = 0.2
    p.box(base, -s - 0.04, s + 0.04, -s - 0.04, s + 0.04, 0.0, 0.08, f="xXyYZ")
    p.box(base, -s, s, -s, s, 0.08, h - 0.06, f="xXyY")
    p.box(base, -s - 0.04, s + 0.04, -s - 0.04, s + 0.04, h - 0.06, h, f="xXyYZz")
    p.box("CT_Plaster", -s + 0.03, s - 0.03, -s - 0.002, -s, 0.25, h - 0.2, f="y")       # a panel on the front
    p.box(BRASS, -0.09, 0.09, -s - 0.006, -s - 0.002, h - 0.17, h - 0.12, f="y")
    # the bust (1.5 x life-size of a classroom cast): a stepped socle, shoulders with a collar, a neck, the head
    k = 1.5
    p.lathe(mat, 0, 0, [(0.09 * k, h), (0.07 * k, h + 0.05 * k), (0.08 * k, h + 0.07 * k)], 8, top=False)
    p.box(mat, -0.17 * k, 0.17 * k, -0.08 * k, 0.08 * k, h + 0.07 * k, h + 0.22 * k, f="xXyYZ")
    p.lathe(mat, 0, 0, [(0.05 * k, h + 0.22 * k), (0.045 * k, h + 0.3 * k)], 6, top=False)
    p.lathe(mat, 0, -0.01, [(0.07 * k, h + 0.3 * k), (0.09 * k, h + 0.36 * k), (0.085 * k, h + 0.44 * k), (0.05 * k, h + 0.5 * k),
                            (0.0, h + 0.51 * k)], 8)
    if solid:
        p.core(-s + 0.02, s - 0.02, -s + 0.02, s - 0.02, 0.1, h - 0.1)
    return p.done(solid=solid, top=h + 0.77, front=0.7)


def palm_tub(B, x, y, z=0.0, yaw=0.0, h=1.9, kind="palm", seed=0, solid=False):
    """A big wooden tub with two iron hoops and a tall house plant growing out of it (interior_kit's palm or ficus,
    its own pot sunk in the earth): a tall piece that breaks a long sightline."""
    p = kit._P(B, x, y, z, yaw, "palm_tub")
    p.kind = "flat"                  # the plant standing in it is the floor piece (the audits see one, not two)
    r = 0.32
    p.lathe(WOOD, 0, 0, [(r * 0.8, 0.0), (r, 0.5)], 8, top=False)
    for zz in (0.08, 0.42):
        k = 0.8 + 0.4 * zz / 0.5
        p.lathe("CT_Steel", 0, 0, [(r * k + 0.004, zz), (r * k + 0.008, zz + 0.04)], 8, top=False)
    p.cyl("CT_ConcreteDark", 0, 0, 0.0, 0.44, r * 0.96, 8, bottom=False)
    p.cyl("CT_ConcreteDark", 0, 0, 0.28, 0.3, r * 0.6, 6)            # the board the pot stands on, under the earth
    out = p.done(solid=solid, top=None, footprint=(-r, r, -r, r))
    kit.plant(B, x, y, z + 0.3, yaw, kind=kind, pot="CT_ConcreteDark", h=h - 0.3, seed=seed)
    return out


def waste_bin(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterGreen", solid=False):
    """A tin waste-paper basket, a crumpled sheet on top."""
    p = kit._P(B, x, y, z, yaw, "waste_bin")
    p.lathe(mat, 0, 0, [(0.1, 0.0), (0.13, 0.32)], 8, top=False)
    p.cyl("CT_ConcreteDark", 0, 0, 0.0, 0.25, 0.12, 6, bottom=False)
    p.box("CT_Paper", -0.04, 0.05, -0.03, 0.05, 0.25, 0.3)
    return p.done()


def enamel_stool(B, x, y, z=0.0, yaw=0.0, mat="CT_TileWhite", solid=False):
    """A doctor's round revolving stool: white enamel seat on a chrome screw and three feet."""
    p = kit._P(B, x, y, z, yaw, "enamel_stool")
    p.cyl(mat, 0, 0, 0.46, 0.5, 0.17, 8)
    p.cyl("CT_Steel", 0, 0, 0.12, 0.46, 0.02, 5, top=False)
    for k in range(3):
        a = k * 2 * math.pi / 3
        p.rod("CT_Steel", (0, 0, 0.14), (0.2 * math.cos(a), 0.2 * math.sin(a), 0.0), 0.02, 3)
    return p.done(top=0.5, seats=[(0.0, 0.0, 0.5, 0.0)])


# ================================================================================================ props
def desk_kit(B, x, y, z, yaw=0.0, seed=0, books=True, case=True, ink=True, solid=False):
    """[prop] A pupil's things on a desk: two exercise books (one open), a pencil case, an inkwell and a pen."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "desk_kit")
    p.kind = "prop"
    if books:
        c = rnd.choice(("CT_PlasterBlue", "CT_PlasterGreen", "CT_PlasterPink", "CT_PlasterYellow"))
        t = rnd.uniform(-0.15, 0.15)
        p.box(c, -0.08 + t * 0.1, 0.08 + t * 0.1, -0.1, 0.1, 0.0, 0.008, f="xXyYZ")
        p.box("CT_Paper", -0.16, 0.16, -0.11, 0.1, 0.008, 0.011, f="Z")                  # the open one on top
        p.box("CT_ConcreteDark", -0.002, 0.002, -0.11, 0.1, 0.011, 0.012, f="Z")
    if case:
        cc = rnd.choice(("CT_PlasterRed", "CT_Leather", "CT_PlasterBlue"))
        p.box(cc, 0.2, 0.4, -0.04, 0.02, 0.0, 0.03, f="xXyYZ")
    if ink:
        p.cyl("CT_Glass", -0.24, 0.05, 0.0, 0.05, 0.028, 6)
        p.cyl("CT_PlasterBlue", -0.24, 0.05, 0.0, 0.03, 0.02, 6)
        p.rod("CT_ConcreteDark", (-0.22, -0.04, 0.005), (-0.06, -0.08, 0.005), 0.008, 3)
    return p.done()


def apples(B, x, y, z, yaw=0.0, n=6, bowl="CT_TileWhite", seed=0, solid=False):
    """[prop] A shallow enamel bowl heaped with red and yellow apples."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "apples")
    p.kind = "prop"
    p.lathe(bowl, 0, 0, [(0.08, 0.0), (0.16, 0.06)], 8, top=False)
    p.cyl(bowl, 0, 0, 0.0, 0.012, 0.08, 8, top=True)
    for k in range(n):
        a = k * 2 * math.pi / max(1, n - 1)
        r = 0.0 if k == n - 1 else 0.08
        zz = 0.06 if k < n - 1 else 0.11
        mat = rnd.choice(("CT_PlasterRed", "CT_PlasterRed", "CT_PlasterYellow", "CT_Leaf"))
        p.lathe(mat, r * math.cos(a), r * math.sin(a), [(0.0, zz - 0.035), (0.04, zz), (0.0, zz + 0.04)], 5)
    return p.done()


def bread_plate(B, x, y, z, yaw=0.0, n=4, solid=False):
    """[prop] A plate of sliced black and white bread."""
    p = kit._P(B, x, y, z, yaw, "bread_plate")
    p.kind = "prop"
    p.cyl("CT_TileWhite", 0, 0, 0.0, 0.012, 0.12, 8)
    for k in range(n):
        mat = "CT_Leather" if k % 2 else "CT_PlasterYellow"
        ox = -0.07 + k * 0.045
        p.box(mat, ox, ox + 0.03, -0.06, 0.06, 0.012, 0.09, f="xXyYZ")
    return p.done()


def kompot(B, x, y, z, yaw=0.0, n=3, solid=False):
    """[prop] A glass jug of stewed-fruit kompot and glasses of it."""
    p = kit._P(B, x, y, z, yaw, "kompot")
    p.kind = "prop"
    p.lathe("CT_PlasterPink", 0, 0, [(0.055, 0.0), (0.06, 0.15)], 6, top=True)
    p.lathe("CT_Glass", 0, 0, [(0.06, 0.15), (0.05, 0.22), (0.058, 0.24)], 6, top=False)
    p.tube("CT_Glass", [(0.06, 0, 0.2), (0.1, 0, 0.18), (0.1, 0, 0.07), (0.06, 0, 0.05)], 0.012, 3)
    for k in range(n):
        gx, gy = 0.16 + 0.09 * k, -0.05 + 0.06 * (k % 2)
        p.cyl("CT_PlasterPink", gx, gy, 0.0, 0.07, 0.03, 6)
        p.lathe("CT_Glass", gx, gy, [(0.032, 0.07), (0.034, 0.1)], 6, top=False)
    return p.done()


def salt_pot(B, x, y, z, yaw=0.0, solid=False):
    """[prop] A salt cellar and a pepper pot."""
    p = kit._P(B, x, y, z, yaw, "salt_pot")
    p.kind = "prop"
    p.cyl("CT_Glass", -0.03, 0, 0.0, 0.07, 0.02, 6)
    p.cyl("CT_Aluminium", -0.03, 0, 0.07, 0.085, 0.02, 6)
    p.cyl("CT_Glass", 0.03, 0, 0.0, 0.07, 0.02, 6)
    p.cyl("CT_ConcreteDark", 0.03, 0, 0.07, 0.085, 0.02, 6)
    return p.done()


def papers(B, x, y, z, yaw=0.0, n=5, seed=0, solid=False):
    """[prop] A stack of patients' case cards (buff card, a few askew) and a fountain pen."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "papers")
    p.kind = "prop"
    for k in range(n):
        dx, dy = rnd.uniform(-0.02, 0.02), rnd.uniform(-0.02, 0.02)
        mat = "CT_PlasterYellow" if k % 2 == 0 else "CT_Paper"
        p.box(mat, -0.1 + dx, 0.1 + dx, -0.14 + dy, 0.14 + dy, k * 0.006, k * 0.006 + 0.006, f="xXyYZ")
    p.rod("CT_ConcreteDark", (0.13, -0.1, 0.005), (0.15, 0.06, 0.005), 0.01, 3)
    return p.done()


def photo_screen(B, x, y, z=0.0, yaw=0.0, w=1.4, h=1.2, zb=0.7, mat="CT_PlasterBlue", seed=0, front=(), back=(), solid=False):
    """A free-standing two-sided exhibition screen on steel T-feet (a copy of _carekit's, without its concrete-grey
    prints, so the school's material slots stay as they were): photo prints in a 3 x 2 grid on both faces, atlas cells
    `front` / `back` hung as pictures in the first places, the rest grey and sepia prints with white borders."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "exhibition_screen")
    for s in (-1, 1):
        u = s * (w / 2 - 0.05)
        p.box("CT_Steel", u - 0.02, u + 0.02, -0.02, 0.02, 0.0, zb + h)
        p.box("CT_Steel", u - 0.03, u + 0.03, -0.3, 0.3, 0.0, 0.03)
    p.box(mat, -w / 2, w / 2, -0.012, 0.012, zb, zb + h, f="xXyYZz")
    p.box("CT_Steel", -w / 2 - 0.01, w / 2 + 0.01, -0.016, 0.016, zb + h, zb + h + 0.03)
    cols, rows = 3, 2
    for side in (-1, 1):
        cells = front if side < 0 else back
        for r in range(rows):
            for c in range(cols):
                cx = -w / 2 + w * (c + 0.5) / cols
                cz = zb + 0.15 + (h - 0.25) * (r + 0.5) / rows
                pw, ph = w / cols * 0.7, (h - 0.25) / rows * 0.72
                k = r * cols + c
                if k < len(cells):
                    if side < 0:
                        p.label(cells[k], cx, cz, -0.016, pw, ph)
                    else:
                        p.card_back(cells[k], cx - pw / 2, cx + pw / 2, cz - ph / 2, cz + ph / 2, 0.016)
                    continue
                tone = rnd.choice(("CT_PlasterGrey", "CT_Steel", "CT_PlasterYellow", "CT_PlasterGrey"))
                q = [(cx - pw / 2, cz - ph / 2), (cx + pw / 2, cz - ph / 2), (cx + pw / 2, cz + ph / 2), (cx - pw / 2, cz + ph / 2)]
                qi = [(a + (0.02 if a < cx else -0.02), b + (0.02 if b < cz else -0.02)) for a, b in q]
                sg = -1 if side < 0 else 1
                _ft(p.m, "CT_Paper", [(a, sg * 0.014, b) for a, b in q], (0, sg, 0))
                _ft(p.m, tone, [(a, sg * 0.0155, b) for a, b in qi], (0, sg, 0))
    return p.done(footprint=(-w / 2, w / 2, -0.3, 0.3))


def planks(m, rect, z, w=0.16, lmin=1.2, lmax=2.6, gap=0.005, mats=(WOOD, WOOD, WOOD, WOODL), under="CT_ConcreteDark",
           along="x", seed=0):
    """A floor of long boards (a school's or an old doctor's room's plank floor) over the axis rectangle (x0, y0, x1,
    y1) at z: rows w wide running along `along`, each row cut into boards of random length lmin..lmax with staggered
    joints, `gap` joints showing the dark underlay 2 mm below. 2 tris a board."""
    rnd = random.Random(seed)
    x0, y0, x1, y1 = rect
    up = (0.0, 0.0, 1.0)
    _ft(m, under, [(x0, y0, z - 0.002), (x1, y0, z - 0.002), (x1, y1, z - 0.002), (x0, y1, z - 0.002)], up)
    a0, a1, b0, b1 = (x0, x1, y0, y1) if along == "x" else (y0, y1, x0, x1)
    P = (lambda a, b: (a, b, z)) if along == "x" else (lambda a, b: (b, a, z))
    g = gap / 2
    b = b0
    while b < b1 - 1e-3:
        bb = min(b1, b + w)
        a = a0 - rnd.uniform(0.0, lmax - lmin)
        while a < a1 - 1e-3:
            ae = a + rnd.uniform(lmin, lmax)
            s0, s1 = max(a, a0), min(ae, a1)
            if s1 - s0 > 0.02:
                _ft(m, rnd.choice(mats), [P(s0 + (g if s0 > a0 else 0), b + g), P(s1 - (g if s1 < a1 else 0), b + g),
                                          P(s1 - (g if s1 < a1 else 0), bb - g), P(s0 + (g if s0 > a0 else 0), bb - g)], up)
            a = ae
        b = bb


def pointer(B, x, y, z=0.0, yaw=0.0, L=1.1, lean=0.12, solid=False):
    """[prop] The teacher's wooden pointer leaning on the wall beside the board: (x, y) its foot, leaning `lean` m back
    toward the wall (+y of the piece) at the top."""
    p = kit._P(B, x, y, z, yaw, "pointer")
    p.kind = "prop"
    p.rod(WOODL, (0.0, 0.0, 0.0), (0.02, lean, L), 0.016, 4)
    p.rod("CT_PlasterRed", (0.0, 0.0, 0.0), (0.0, lean * 0.06, 0.06), 0.012, 4)
    return p.done()

