"""Private pieces of the Saucer café's 'leap' pass (saucer_pavilion only), 2026-12-22: floor zones (terrazzo with brass
lines, a parquet ring, a runner), tablecloths, banquettes along the glass, drapes and a pelmet, ceiling ribs and a
coloured band, the bar's glowing front and canopy, a panelled dado. Everything goes straight into a mesh (B.detail or a
dress mesh: no kit item, no collision) and uses only materials the building's detail already had (CT_Wood,
CT_WoodLight, CT_Brass, CT_Opal, CT_Plaster*, CT_TileWhite, CT_Leather, CT_Atlas: no new draw call).

Conventions: angles in degrees CCW about the saucer's axis (cx, cy); faces are ordered by face_out() so that their normal
points the way asked (no hand-ordered corners); FOOT collects the footprints of every new standing piece so that a check
can keep them 0.22 m off the townsfolk's stored ways (tools/town/rooms_ways.json).

    import _cafekit as ck
    ck.terrazzo(B.detail, CX, CY, 2.84, 7.22, 0, 360, z)
"""
import math

import interior_kit as kit

FOOT = []          # (name, [(x, y), ...]) of the standing pieces made here (the way-clearance check reads it)


def _pt(cx, cy, r, a, z):
    t = math.radians(a)
    return (cx + r * math.cos(t), cy + r * math.sin(t), z)


def face_out(m, mat, pts, out, uvs=None):
    """A face whose normal points along `out` (a vector): the corners are reversed when they wind the other way."""
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    if n[0] * out[0] + n[1] * out[1] + n[2] * out[2] < 0:
        pts = pts[::-1]
        uvs = uvs[::-1] if uvs else None
    m.face(mat, list(pts), list(uvs) if uvs else None)


def arc_poly(cx, cy, r0, r1, a0, a1, n):
    """The CCW outline (2D) of a ring sector."""
    o = [_pt(cx, cy, r1, a0 + (a1 - a0) * i / n, 0)[:2] for i in range(n + 1)]
    i_ = [_pt(cx, cy, r0, a1 - (a1 - a0) * i / n, 0)[:2] for i in range(n + 1)]
    return o + i_


def arc_box(m, mat, cx, cy, r0, r1, a0, a1, z0, z1, n=None, top=None, bottom=False, inner=True, outer=True, ends=True):
    """A closed curved block (ring sector between radii r0 < r1, angles a0 < a1, heights z0..z1). top: the top's material
    (None = mat, False = no top)."""
    n = n or max(1, int(math.ceil(abs(a1 - a0) / 6.0)))
    for i in range(n):
        t0, t1 = a0 + (a1 - a0) * i / n, a0 + (a1 - a0) * (i + 1) / n
        tm = math.radians((t0 + t1) / 2)
        rad = (math.cos(tm), math.sin(tm), 0.0)
        if outer:
            face_out(m, mat, [_pt(cx, cy, r1, t0, z0), _pt(cx, cy, r1, t1, z0), _pt(cx, cy, r1, t1, z1), _pt(cx, cy, r1, t0, z1)], rad)
        if inner:
            face_out(m, mat, [_pt(cx, cy, r0, t0, z0), _pt(cx, cy, r0, t1, z0), _pt(cx, cy, r0, t1, z1), _pt(cx, cy, r0, t0, z1)],
                     (-rad[0], -rad[1], 0.0))
        quad = lambda z: [_pt(cx, cy, r0, t0, z), _pt(cx, cy, r1, t0, z), _pt(cx, cy, r1, t1, z), _pt(cx, cy, r0, t1, z)]
        if top is not False:
            face_out(m, top or mat, quad(z1), (0, 0, 1))
        if bottom:
            face_out(m, mat, quad(z0), (0, 0, -1))
    if ends:
        for t, s in ((a0, -1.0), (a1, 1.0)):
            tr = math.radians(t)
            tan = (-math.sin(tr) * s, math.cos(tr) * s, 0.0)
            face_out(m, mat, [_pt(cx, cy, r0, t, z0), _pt(cx, cy, r1, t, z0), _pt(cx, cy, r1, t, z1), _pt(cx, cy, r0, t, z1)], tan)


def flat_ring(m, mat, cx, cy, r0, r1, a0, a1, z, n=None, uv_cell=None):
    """A flat ring sector facing up; uv_cell: an atlas pattern cell mapped whole onto every quad (terrazzo, fabric)."""
    n = n or max(1, int(math.ceil(abs(a1 - a0) / 7.5)))
    uv = None
    if uv_cell:
        u0, v0, u1, v1 = kit._uvrect(uv_cell)
        uv = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
    for i in range(n):
        t0, t1 = a0 + (a1 - a0) * i / n, a0 + (a1 - a0) * (i + 1) / n
        face_out(m, mat, [_pt(cx, cy, r0, t0, z), _pt(cx, cy, r1, t0, z), _pt(cx, cy, r1, t1, z), _pt(cx, cy, r0, t1, z)],
                 (0, 0, 1), uv)


# ------------------------------------------------------------------------------------------------ floors
def terrazzo(m, cx, cy, r0, r1, a0, a1, z, rows=3, cell="tile_7"):
    """A terrazzo zone: atlas terrazzo quads about a metre each (the cell whole on every quad)."""
    for k in range(rows):
        ra = r0 + (r1 - r0) * k / rows
        rb = r0 + (r1 - r0) * (k + 1) / rows
        n = max(4, int(round(math.radians(a1 - a0) * (ra + rb) / 2 / 1.0)))
        flat_ring(m, "CT_Atlas", cx, cy, ra, rb, a0, a1, z, n=n, uv_cell=cell)


def brass_lines(m, cx, cy, rings, r0, r1, spokes, z, w=0.025, a_skip=None):
    """Brass inlay: thin rings at radii `rings` and radial lines at angles `spokes` from r0 to r1."""
    for r in rings:
        flat_ring(m, "CT_Brass", cx, cy, r - w / 2, r + w / 2, 0.0, 360.0, z, n=48)
    for a in spokes:
        if a_skip and a_skip[0] < a % 360 < a_skip[1]:
            continue
        t = math.radians(a)
        rad, tan = (math.cos(t), math.sin(t)), (-math.sin(t), math.cos(t))
        pts = [(cx + rad[0] * r + tan[0] * s * w / 2, cy + rad[1] * r + tan[1] * s * w / 2, z)
               for r, s in ((r0, -1), (r1, -1), (r1, 1), (r0, 1))]
        face_out(m, "CT_Brass", pts, (0, 0, 1))


def parquet(m, cx, cy, r0, r1, a0, a1, z, rows=4, n=72, mat="CT_WoodLight"):
    """A parquet look over a wooden ring: every other block (a checker of rows x n) in a second wood."""
    for k in range(rows):
        ra = r0 + (r1 - r0) * k / rows
        rb = r0 + (r1 - r0) * (k + 1) / rows
        for i in range(n):
            if (i + k) % 2:
                continue
            t0, t1 = a0 + (a1 - a0) * i / n, a0 + (a1 - a0) * (i + 1) / n
            face_out(m, mat, [_pt(cx, cy, ra, t0, z), _pt(cx, cy, rb, t0, z), _pt(cx, cy, rb, t1, z), _pt(cx, cy, ra, t1, z)],
                     (0, 0, 1))


def runner_arc(m, cx, cy, r0, r1, a0, a1, z, mat="CT_PlasterRed", edge="CT_PlasterYellow", ew=0.06):
    """A carpet runner laid round an arc, with a border stripe each side (2 mm higher)."""
    flat_ring(m, mat, cx, cy, r0, r1, a0, a1, z)
    flat_ring(m, edge, cx, cy, r0 + 0.04, r0 + 0.04 + ew, a0, a1, z + 0.002)
    flat_ring(m, edge, cx, cy, r1 - 0.04 - ew, r1 - 0.04, a0, a1, z + 0.002)


def runner_radial(m, cx, cy, a, r0, r1, w, z, mat="CT_PlasterRed", edge="CT_PlasterYellow", ew=0.06):
    t = math.radians(a)
    rad, tan = (math.cos(t), math.sin(t)), (-math.sin(t), math.cos(t))

    def q(ra, rb, u0, u1, zz, mt):
        pts = [(cx + rad[0] * r + tan[0] * u, cy + rad[1] * r + tan[1] * u, zz) for r, u in ((ra, u0), (rb, u0), (rb, u1), (ra, u1))]
        face_out(m, mt, pts, (0, 0, 1))
    q(r0, r1, -w / 2, w / 2, z, mat)
    q(r0, r1 - 0.04, -w / 2 + 0.04, -w / 2 + 0.04 + ew, z + 0.002, edge)
    q(r0, r1 - 0.04, w / 2 - 0.04 - ew, w / 2 - 0.04, z + 0.002, edge)
    q(r1 - 0.04 - ew, r1 - 0.04, -w / 2 + 0.04, w / 2 - 0.04, z + 0.002, edge)


# ------------------------------------------------------------------------------------------------ tables
def tablecloth(m, x, y, top, r=0.6, drop=0.2, n=14, cell="fabric_4", mat="CT_TileWhite", sq=0.36, rot=0.0):
    """A round white cloth over a round table (a disc 2 mm over the top and a skirt that falls `drop`, flaring a little),
    with a square of patterned cloth laid diagonally on it."""
    z = top + 0.002
    ring_ = [(x + r * math.cos(2 * math.pi * k / n + 0.2), y + r * math.sin(2 * math.pi * k / n + 0.2)) for k in range(n)]
    face_out(m, mat, [(px, py, z) for px, py in ring_], (0, 0, 1))
    rb = r + 0.035
    for k in range(n):
        a0, a1 = 2 * math.pi * k / n + 0.2, 2 * math.pi * (k + 1) / n + 0.2
        am = (a0 + a1) / 2
        face_out(m, mat, [(x + r * math.cos(a0), y + r * math.sin(a0), z), (x + r * math.cos(a1), y + r * math.sin(a1), z),
                          (x + rb * math.cos(a1), y + rb * math.sin(a1), z - drop),
                          (x + rb * math.cos(a0), y + rb * math.sin(a0), z - drop)], (math.cos(am), math.sin(am), 0.0))
    if cell:
        u0, v0, u1, v1 = kit._uvrect(cell)
        t = math.radians(45.0 + rot)
        c_, s_ = math.cos(t), math.sin(t)
        pts = [(x + c_ * px - s_ * py, y + s_ * px + c_ * py, z + 0.002) for px, py in ((-sq, -sq), (sq, -sq), (sq, sq), (-sq, sq))]
        face_out(m, "CT_Atlas", pts, (0, 0, 1), [(u0, v0), (u1, v0), (u1, v1), (u0, v1)])


def bud_vase(m, x, y, z, bloom="CT_PlasterRed", seed=0):
    """[prop] A slim glass-white bud vase with one stem and a flower head and two leaves (about 40 tris)."""
    n = 6
    for k in range(n):
        a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        am = (a0 + a1) / 2
        for (za, ra), (zb, rb) in (((0.0, 0.03), (0.07, 0.035)), ((0.07, 0.035), (0.15, 0.012))):
            face_out(m, "CT_TileWhite", [(x + ra * math.cos(a0), y + ra * math.sin(a0), z + za), (x + ra * math.cos(a1), y + ra * math.sin(a1), z + za),
                                         (x + rb * math.cos(a1), y + rb * math.sin(a1), z + zb), (x + rb * math.cos(a0), y + rb * math.sin(a0), z + zb)],
                     (math.cos(am), math.sin(am), 0.0))
    lean = 0.03 * (1 if seed % 2 else -1)
    hx, hy, hz = x + lean, y, z + 0.33
    face_out(m, "CT_Leaf", [(x - 0.004, y, z + 0.14), (x + 0.004, y, z + 0.14), (hx + 0.004, hy, hz), (hx - 0.004, hy, hz)], (0, -1, 0))
    face_out(m, "CT_Leaf", [(x - 0.004, y, z + 0.14), (x + 0.004, y, z + 0.14), (hx + 0.004, hy, hz), (hx - 0.004, hy, hz)], (0, 1, 0))
    for s in (-1, 1):
        face_out(m, "CT_Leaf", [(x, y, z + 0.17), (x + s * 0.07, y + 0.01, z + 0.24), (x + s * 0.02, y, z + 0.22)], (0, -1, 0))
        face_out(m, "CT_Leaf", [(x, y, z + 0.17), (x + s * 0.07, y + 0.01, z + 0.24), (x + s * 0.02, y, z + 0.22)], (0, 1, 0))
    for k in range(5):                      # the head: five petals round a yellow eye
        a = 2 * math.pi * k / 5
        face_out(m, bloom, [(hx, hy, hz + 0.01), (hx + 0.04 * math.cos(a - 0.5), hy + 0.04 * math.sin(a - 0.5), hz + 0.025),
                            (hx + 0.04 * math.cos(a + 0.5), hy + 0.04 * math.sin(a + 0.5), hz + 0.025)], (0, 0, 1))
    face_out(m, "CT_PlasterYellow", [(hx - 0.012, hy - 0.012, hz + 0.03), (hx + 0.012, hy - 0.012, hz + 0.03),
                                     (hx + 0.012, hy + 0.012, hz + 0.03), (hx - 0.012, hy + 0.012, hz + 0.03)], (0, 0, 1))


# ------------------------------------------------------------------------------------------------ the window ring
def banquette(m, cx, cy, a0, a1, z, r_front=9.62, r_back=10.18, seat_mat="CT_PlasterRed", name="banquette"):
    """An upholstered bench curving along the glass between angles a0..a1: a wooden plinth, a seat cushion with a piped
    front, a buttoned back (vertical seams), a wooden rail on top. Registers its footprint in FOOT."""
    n = max(2, int(math.ceil((a1 - a0) / 4.0)))
    arc_box(m, "CT_Wood", cx, cy, r_front + 0.05, r_back - 0.03, a0 + 0.3, a1 - 0.3, z, z + 0.1, n=n, top=False, outer=False)
    arc_box(m, seat_mat, cx, cy, r_front, r_back - 0.17, a0, a1, z + 0.1, z + 0.44, n=n, outer=False)
    arc_box(m, "CT_Leather", cx, cy, r_front - 0.012, r_front, a0, a1, z + 0.38, z + 0.41, n=n, top=False, outer=False, ends=False)
    arc_box(m, seat_mat, cx, cy, r_back - 0.17, r_back, a0, a1, z + 0.1, z + 0.97, n=n, outer=False, top=False)
    arc_box(m, "CT_Wood", cx, cy, r_back - 0.19, r_back + 0.01, a0 - 0.2, a1 + 0.2, z + 0.97, z + 1.01, n=n, outer=False)
    L = math.radians(a1 - a0) * r_back
    k = max(1, int(L / 0.45))
    for i in range(1, k):                   # the seams of the buttoned back
        a = a0 + (a1 - a0) * i / k
        t = math.radians(a)
        rad, tan = (math.cos(t), math.sin(t)), (-math.sin(t), math.cos(t))
        rr = r_back - 0.172
        pts = [(cx + rad[0] * rr + tan[0] * u, cy + rad[1] * rr + tan[1] * u, zz) for u, zz in ((-0.008, z + 0.47), (0.008, z + 0.47),
                                                                                              (0.008, z + 0.93), (-0.008, z + 0.93))]
        face_out(m, "CT_Leather", pts, (-rad[0], -rad[1], 0))
    FOOT.append((name, arc_poly(cx, cy, r_front, r_back, a0, a1, n)))


def drape(m, cx, cy, r, a_m, side, z_top, z_bot, w=0.62, z_tie=None, cell="fabric_3", folds=6, depth=0.035):
    """[wall] A pleated curtain hanging by the glass at radius r, gathered at the mullion angle a_m and spreading to one
    side (side +1: toward larger angles), tied back at z_tie: wide at the top, narrow at the tie, flaring below.
    Two-sided (a front facing the room, a back 4 mm behind facing the glass)."""
    z_tie = z_tie if z_tie is not None else z_bot + 0.45 * (z_top - z_bot)
    u0, v0, u1, v1 = kit._uvrect(cell)
    rows = ((z_bot, 0.55), (z_tie, 0.3), (z_tie + 0.25, 0.45), (z_top, 1.0))
    grid = []
    for zz, wf in rows:
        row = []
        for f in range(folds + 1):
            s = w * wf * f / folds                       # metres along the arc from the mullion
            a = a_m + side * math.degrees(s / r)
            rr = r - (depth if f % 2 else 0.0) * (0.4 + 0.6 * wf)
            row.append(_pt(cx, cy, rr, a, zz))
        grid.append(row)
    for j in range(len(rows) - 1):
        for f in range(folds):
            pts = [grid[j][f], grid[j][f + 1], grid[j + 1][f + 1], grid[j + 1][f]]
            uv = [(u0 + (u1 - u0) * f / folds, v0 + (v1 - v0) * (rows[j][0] - z_bot) / (z_top - z_bot)),
                  (u0 + (u1 - u0) * (f + 1) / folds, v0 + (v1 - v0) * (rows[j][0] - z_bot) / (z_top - z_bot)),
                  (u0 + (u1 - u0) * (f + 1) / folds, v0 + (v1 - v0) * (rows[j + 1][0] - z_bot) / (z_top - z_bot)),
                  (u0 + (u1 - u0) * f / folds, v0 + (v1 - v0) * (rows[j + 1][0] - z_bot) / (z_top - z_bot))]
            mx = sum(p[0] for p in pts) / 4 - cx
            my = sum(p[1] for p in pts) / 4 - cy
            ln = math.hypot(mx, my) or 1.0
            inw = (-mx / ln, -my / ln, 0.0)
            face_out(m, "CT_Atlas", pts, inw, uv)
            back = [(p[0] - inw[0] * 0.004, p[1] - inw[1] * 0.004, p[2]) for p in pts]
            face_out(m, "CT_Atlas", back, (-inw[0], -inw[1], 0.0), uv)
    # the tie-back: a brass band round the gathered waist
    t0, t1 = a_m, a_m + side * math.degrees(w * 0.3 / r)
    lo, hi = min(t0, t1), max(t0, t1)
    arc_box(m, "CT_Brass", cx, cy, r - depth - 0.012, r + 0.004, lo, hi, z_tie - 0.03, z_tie + 0.03, n=2)


# ------------------------------------------------------------------------------------------------ ceiling
def ceiling_band(m, mat, cx, cy, r0, r1, ceil_z, off=0.008, n=48):
    """A painted band on a sloping ceiling (faces turned down, `off` under the ceiling surface ceil_z(r))."""
    for k in range(n):
        a0, a1 = 360.0 * k / n, 360.0 * (k + 1) / n
        pts = [_pt(cx, cy, r0, a0, ceil_z(r0) - off), _pt(cx, cy, r0, a1, ceil_z(r0) - off),
               _pt(cx, cy, r1, a1, ceil_z(r1) - off), _pt(cx, cy, r1, a0, ceil_z(r1) - off)]
        face_out(m, mat, pts, (0, 0, -1))


def ceiling_rib(m, mat, cx, cy, a, r0, r1, ceil_z, w=0.11, d=0.09):
    """A radial beam under a sloping ceiling from r0 to r1: bottom and two sides (the ends die into rings)."""
    t = math.radians(a)
    rad, tan = (math.cos(t), math.sin(t)), (-math.sin(t), math.cos(t))

    def p(r, u, dz):
        return (cx + rad[0] * r + tan[0] * u, cy + rad[1] * r + tan[1] * u, ceil_z(r) + dz)
    hw = w / 2
    face_out(m, mat, [p(r0, -hw, -d), p(r1, -hw, -d), p(r1, hw, -d), p(r0, hw, -d)], (0, 0, -1))
    for s in (-1, 1):
        face_out(m, mat, [p(r0, s * hw, -d), p(r1, s * hw, -d), p(r1, s * hw, 0.01), p(r0, s * hw, 0.01)], (tan[0] * s, tan[1] * s, 0))


# ------------------------------------------------------------------------------------------------ walls
def wall_panel(m, mat, p0, p1, z0, z1, normal):
    """A flat vertical panel (a painted or panelled stretch of a wall) from p0 to p1 (2D), facing `normal`."""
    face_out(m, mat, [(p0[0], p0[1], z0), (p1[0], p1[1], z0), (p1[0], p1[1], z1), (p0[0], p0[1], z1)], (normal[0], normal[1], 0.0))


def dado(m, p0, p1, z, normal, h=0.95, mat="CT_Wood", upper="CT_PlasterGreen", top=2.9, rail="CT_Brass", strips=0.5):
    """Wood panelling to dado height with vertical joints, a brass rail, a painted wall above, on a straight wall face
    p0-p1 (2D points ON the face): the panels stand 2 mm proud of the face."""
    nx, ny = normal
    off = 0.002
    a = (p0[0] + nx * off, p0[1] + ny * off)
    b = (p1[0] + nx * off, p1[1] + ny * off)
    wall_panel(m, mat, a, b, z, z + h, normal)
    if upper:
        wall_panel(m, upper, a, b, z + h + 0.03, z + top, normal)
    L = math.hypot(b[0] - a[0], b[1] - a[1])
    ux, uy = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    k = max(1, int(L / strips))
    for i in range(1, k):                    # panel joints: thin dark strips
        cxx, cyy = a[0] + ux * L * i / k + nx * 0.002, a[1] + uy * L * i / k + ny * 0.002
        wall_panel(m, "CT_Leather", (cxx - ux * 0.008, cyy - uy * 0.008), (cxx + ux * 0.008, cyy + uy * 0.008), z + 0.1, z + h - 0.06,
                   normal)
    # the rail: a small box along the top of the panelling
    r0 = (a[0], a[1])
    r1 = (b[0], b[1])
    o = (nx * 0.025, ny * 0.025)
    for (q0, q1, nn) in (((r0[0] + o[0], r0[1] + o[1]), (r1[0] + o[0], r1[1] + o[1]), normal),):
        wall_panel(m, rail, q0, q1, z + h, z + h + 0.03, nn)
    face_out(m, rail, [(r0[0], r0[1], z + h + 0.03), (r1[0], r1[1], z + h + 0.03), (r1[0] + o[0], r1[1] + o[1], z + h + 0.03),
                       (r0[0] + o[0], r0[1] + o[1], z + h + 0.03)], (0, 0, 1))
