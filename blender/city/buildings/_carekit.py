"""Small private pieces of the care interiors (round_sanatorium, clinic, school), on top of interior_kit's piece
builder (kit._P: (x, y) = middle of the footprint on the floor z, yaw 0 faces -y; [wall] pieces: (x, y) on the wall face,
the body standing out toward the facing; props take z = the top of the surface they stand on). Cheap on purpose (each
piece counts its triangles); none is solid unless it says so. Only existing CT_* materials and atlas cells.
A private copy of the culture pass's pieces (so the branches merge independently) plus the care pieces at the end.

    import _carekit as ck
    ck.coat_hooks(B, x, y, 0.0, yaw, w=1.2, n=4)

Walls and boards: honour_board, wall_newspaper, trophy_cabinet, sconce, wainscot / dado (painted dado band with a rail,
straight into a mesh), slat_panels, scoreboard, pennant_row, timetable (the school's lesson grid), kids_drawings (a row
of crayon drawings pinned up), health_board (a framed health bulletin), wall_calendar, coat_hooks (a hook board with
coats, scarves and a hat), wall_cabinet (a white first-aid cupboard on the wall), route_map (a framed walks map).
Floor: runner (a long worn carpet strip between two points, any direction), floor_rect / annulus / floor_medallion,
column_seat, news_rack, chair_stack, stanchions, ball_cart, medicine_balls, exhibition_screen, umbrella_bin, plant_tub
(a big wooden tub with a palm-like bush), satchel (a school bag leaning on a desk or a wall), kettle_table (a nurse's tea
corner: a small table, an electric kettle, cups, a sugar tin, a biscuit plate), nurse_post (a small desk with a lamp, a
journal and a phone), sports_bag, cone_stack, skipping_ropes (hung on a hook).
Hung: climbing_rope, gym_rings, pendant_saucer, sputnik, hanging_pot.
Props: thermos, mug, cardigan, broom, pot_plant, sheet_music, photo_card, knitting, spectacles, clock_only, no_things,
tea_towel, utensil_jar, bucket, kettle, pencil_cup, white_coat (a doctor's coat on a hook or a chair back).
"""
import math
import random

import interior_kit as kit

STEEL, BRASS, WOOD, WOODL = "CT_Steel", "CT_Brass", "CT_Wood", "CT_WoodLight"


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


def _ft(m, mat, pts, want):
    """A face turned so that its normal points along `want` (any winding given)."""
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    if n[0] * want[0] + n[1] * want[1] + n[2] * want[2] < 0:
        pts = list(pts)[::-1]
    m.face(mat, list(pts))


# ------------------------------------------------------------------------------------------------ flats
def annulus(m, mat, cx, cy, r0, r1, a0, a1, z, n=None):
    """A flat ring sector (degrees a0..a1, CCW) at height z facing up, straight into mesh m (no kit item)."""
    n = n or max(2, int(abs(a1 - a0) / 7.5))
    for i in range(n):
        t0 = math.radians(a0 + (a1 - a0) * i / n)
        t1 = math.radians(a0 + (a1 - a0) * (i + 1) / n)
        m.face(mat, [(cx + r0 * math.cos(t0), cy + r0 * math.sin(t0), z), (cx + r1 * math.cos(t0), cy + r1 * math.sin(t0), z),
                     (cx + r1 * math.cos(t1), cy + r1 * math.sin(t1), z), (cx + r0 * math.cos(t1), cy + r0 * math.sin(t1), z)])


def floor_rect(m, mat, x0, x1, y0, y1, z, border=None, bw=0.08):
    """A flat floor patch (linoleum / parquet zone) facing up, optionally framed by a border strip of another material
    (the strip is 2 mm higher so it never fights the patch)."""
    m.face(mat, [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)])
    if border:
        zb = z + 0.002
        for (a0, a1, b0, b1) in ((x0, x1, y0, y0 + bw), (x0, x1, y1 - bw, y1), (x0, x0 + bw, y0 + bw, y1 - bw),
                                 (x1 - bw, x1, y0 + bw, y1 - bw)):
            m.face(border, [(a0, b0, zb), (a1, b0, zb), (a1, b1, zb), (a0, b1, zb)])


def floor_medallion(m, cx, cy, z, r=1.4, mats=("CT_PlasterRed", "CT_TileWhite", "CT_ConcreteDark"), rays=16):
    """A terrazzo-style star set into the floor: a dark ring, a pale disc and a star of alternating red rays (flats
    stepped 2 mm apart so nothing fights). ~6 tris a ray."""
    ring_m, disc_m, dark = mats[2], mats[1], mats[0]
    annulus(m, ring_m, cx, cy, r - 0.12, r, 0, 360, z, n=rays * 2)
    annulus(m, disc_m, cx, cy, 0.0, r - 0.12, 0, 360, z, n=rays * 2)
    for k in range(rays):
        a = 2 * math.pi * k / rays
        b0, b1 = a - math.pi / rays, a + math.pi / rays
        rr = (r - 0.2) if k % 2 == 0 else (r - 0.2) * 0.6
        mat = dark if k % 2 == 0 else ring_m
        m.face(mat, [(cx, cy, z + 0.002), (cx + 0.18 * math.cos(b0), cy + 0.18 * math.sin(b0), z + 0.002),
                     (cx + rr * math.cos(a), cy + rr * math.sin(a), z + 0.002),
                     (cx + 0.18 * math.cos(b1), cy + 0.18 * math.sin(b1), z + 0.002)])
    annulus(m, "CT_Brass", cx, cy, 0.0, 0.16, 0, 360, z + 0.004, n=8)


def wainscot(m, a, b, z0, h=1.1, mat=WOOD, rail=WOODL, pitch=0.9, gaps=(), n_side=None, skirting="CT_ConcreteDark"):
    """Dado panelling on a wall face from floor point a to b (the room is on the LEFT of a->b seen from above, i.e.
    the panels face the left normal). Panels of ~pitch m with a raised frame strip between them, a top rail and a dark
    skirting; gaps = [(s0, s1)] metres along a->b left bare (doors, radiators). Straight into mesh m (no kit item):
    ~10 tris a panel."""
    L = math.dist(a, b)
    if L < 0.2:
        return
    ex, ey = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    nx, ny = -ey, ex                      # left normal: into the room

    def P(s, d, z):
        return (a[0] + ex * s + nx * d, a[1] + ey * s + ny * d, z)

    def slab(s0, s1, d0, d1, z_0, z_1, mt, top=True):
        n_ = (nx, ny, 0.0)
        _ft(m, mt, [P(s0, d1, z_0), P(s1, d1, z_0), P(s1, d1, z_1), P(s0, d1, z_1)], n_)
        _ft(m, mt, [P(s0, d0, z_0), P(s0, d1, z_0), P(s0, d1, z_1), P(s0, d0, z_1)], (-ex, -ey, 0.0))
        _ft(m, mt, [P(s1, d0, z_0), P(s1, d1, z_0), P(s1, d1, z_1), P(s1, d0, z_1)], (ex, ey, 0.0))
        if top:
            _ft(m, mt, [P(s0, d0, z_1), P(s1, d0, z_1), P(s1, d1, z_1), P(s0, d1, z_1)], (0.0, 0.0, 1.0))

    runs = []
    s = 0.0
    for g0, g1 in sorted(gaps):
        if g0 > s + 0.05:
            runs.append((s, min(g0, L)))
        s = max(s, g1)
    if s < L - 0.05:
        runs.append((s, L))
    for s0, s1 in runs:
        slab(s0, s1, 0.0, 0.012, z0, z0 + h, mat, top=False)                       # the panel field
        slab(s0, s1, 0.0, 0.035, z0 + h - 0.06, z0 + h, rail)                       # top rail
        slab(s0, s1, 0.0, 0.025, z0, z0 + 0.12, skirting)                           # skirting
        k = max(1, int(round((s1 - s0) / pitch)))
        for i in range(k + 1):
            u = s0 + (s1 - s0) * i / k
            u0, u1 = max(s0, u - 0.03), min(s1, u + 0.03)
            slab(u0, u1, 0.0, 0.024, z0 + 0.12, z0 + h - 0.06, rail, top=False)    # stiles



def slat_panels(m, a, b, z0, z1, mat=WOODL, pitch=0.14, w=0.06, d=0.05, back=WOOD):
    """Acoustic timber battens on a wall face from a to b (room on the left): a dark backing board and vertical
    slats every pitch m. Straight into mesh m: ~6 tris a slat."""
    L = math.dist(a, b)
    ex, ey = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    nx, ny = -ey, ex

    def P(s, dd, z):
        return (a[0] + ex * s + nx * dd, a[1] + ey * s + ny * dd, z)
    nn = (nx, ny, 0.0)
    _ft(m, back, [P(L, 0.006, z0), P(0, 0.006, z0), P(0, 0.006, z1), P(L, 0.006, z1)], nn)
    n = int(L / pitch)
    off = (L - (n - 1) * pitch) / 2
    for i in range(n):
        c = off + i * pitch
        s0, s1 = c - w / 2, c + w / 2
        _ft(m, mat, [P(s1, d, z0), P(s0, d, z0), P(s0, d, z1), P(s1, d, z1)], nn)
        _ft(m, mat, [P(s0, 0.006, z0), P(s0, d, z0), P(s0, d, z1), P(s0, 0.006, z1)], (-ex, -ey, 0.0))
        _ft(m, mat, [P(s1, d, z0), P(s1, 0.006, z0), P(s1, 0.006, z1), P(s1, d, z1)], (ex, ey, 0.0))


# ------------------------------------------------------------------------------------------------ wall pieces
def honour_board(B, x, y, z=0.0, yaw=0.0, w=1.8, h=1.3, zc=1.75, cols=5, rows=2, field="CT_PlasterRed",
                 title="paper_typed", seed=0, solid=False):
    """[wall] The club's honour board («Доска почёта»): a wooden frame on a red field, a brass title strip with a
    typed card, cols x rows small portrait photos with a white caption each, a brass star at the top."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "honour_board")
    p.kind = "wall"
    f = 0.06
    z0, z1 = zc - h / 2, zc + h / 2
    p.box(WOOD, -w / 2 - f, w / 2 + f, -0.05, 0.0, z0 - f, z1 + f, f="xXyZz")
    p.box(field, -w / 2, w / 2, -0.058, -0.05, z0, z1, f="y")
    p.box(BRASS, -w / 2 + 0.15, w / 2 - 0.15, -0.07, -0.058, z1 - 0.2, z1 - 0.05, f="yZz")
    p.label(title, 0.0, z1 - 0.125, -0.073, w - 0.5, 0.11)
    # the star: a five-pointed fan of triangles
    sc, sr = (0.0, z1 + f + 0.13), 0.12
    pts = []
    for k in range(10):
        a = math.pi / 2 + k * math.pi / 5
        r = sr if k % 2 == 0 else sr * 0.42
        pts.append((sc[0] + r * math.cos(a), -0.06, sc[1] + r * math.sin(a)))
    for k in range(10):
        _ft(p.m, "CT_SteelRed", [(sc[0], -0.064, sc[1]), pts[k], pts[(k + 1) % 10]], (0, -1, 0))
    gx = (w - 0.2) / cols
    gz = (h - 0.32) / rows
    for r in range(rows):
        for c in range(cols):
            cx = -w / 2 + 0.1 + gx * (c + 0.5)
            cz = z0 + 0.06 + gz * (r + 0.5)
            pw, ph = min(0.2, gx * 0.62), min(0.26, gz * 0.62)
            p.box("CT_Paper", cx - pw / 2, cx + pw / 2, -0.064, -0.058, cz - ph / 2 + 0.03, cz + ph / 2 + 0.03, f="y")
            tone = rnd.choice(("CT_ConcreteDark", "CT_PlasterGrey", "CT_Steel"))
            p.face(tone, [(cx - pw / 2 + 0.02, -0.0645, cz - ph / 2 + 0.05), (cx + pw / 2 - 0.02, -0.0645, cz - ph / 2 + 0.05),
                          (cx + pw / 2 - 0.02, -0.0645, cz + ph / 2 + 0.01), (cx - pw / 2 + 0.02, -0.0645, cz + ph / 2 + 0.01)])
            p.face("CT_TileWhite", [(cx - pw / 2, -0.059, cz - ph / 2 - 0.035), (cx + pw / 2, -0.059, cz - ph / 2 - 0.035),
                                    (cx + pw / 2, -0.059, cz - ph / 2 + 0.005), (cx - pw / 2, -0.059, cz - ph / 2 + 0.005)])
    return p.done()


def wall_newspaper(B, x, y, z=0.0, yaw=0.0, w=2.2, h=1.0, zc=1.6, seed=0, cells=("paper_typed", "news_0", "paper_letter", "notice_1"),
                   mast="CT_PlasterRed", solid=False):
    """[wall] A club wall newspaper («стенгазета»): a long sheet pinned to a hardboard, a red masthead, columns of
    typed pages and cuttings (information cells, which may repeat), a few photos pinned at an angle."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "wall_newspaper")
    p.kind = "wall"
    z0, z1 = zc - h / 2, zc + h / 2
    p.box(WOODL, -w / 2 - 0.03, w / 2 + 0.03, -0.02, 0.0, z0 - 0.03, z1 + 0.03, f="xXyZz")
    p.box("CT_Paper", -w / 2, w / 2, -0.026, -0.02, z0, z1, f="y")
    p.box(mast, -w / 2 + 0.05, w / 2 - 0.05, -0.03, -0.026, z1 - 0.2, z1 - 0.04, f="y")
    # masthead lettering: a row of white blocks (no words drawn)
    n = 9
    for k in range(n):
        u = -w * 0.32 + (w * 0.64) * k / (n - 1)
        p.face("CT_TileWhite", [(u - 0.035, -0.031, z1 - 0.165), (u + 0.035, -0.031, z1 - 0.165),
                                (u + 0.035, -0.031, z1 - 0.075), (u - 0.035, -0.031, z1 - 0.075)])
    nc = len(cells)
    cw = (w - 0.12) / nc
    for k, cn in enumerate(cells):
        cx = -w / 2 + 0.06 + cw * (k + 0.5)
        p.label(cn, cx, (z0 + z1 - 0.24) / 2, -0.031, cw - 0.06, h - 0.34)
    for k in range(3):
        cx = -w / 2 + 0.25 + (w - 0.5) * rnd.random()
        cz = z0 + 0.12 + 0.12 * rnd.random()
        t = math.radians(rnd.uniform(-8, 8))
        hw, hh = 0.08, 0.06
        q = [(-hw, -hh), (hw, -hh), (hw, hh), (-hw, hh)]
        q = [(cx + a * math.cos(t) - b * math.sin(t), -0.036 - 0.001 * k, cz + a * math.sin(t) + b * math.cos(t)) for a, b in q]
        p.face("CT_ConcreteDark", q)
    return p.done()


def trophy_cabinet(B, x, y, z=0.0, yaw=0.0, w=1.2, d=0.42, h=1.9, seed=0, solid=True):
    """[wall] A club trophy cabinet: a wooden carcass open at the front (no panes, the goods read), three shelves of
    brass cups of three shapes, a pennant hung on the back, a framed diploma on the top shelf. A collision core."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "trophy_cabinet")
    p.kind = "wall"
    t = 0.025
    p.box(WOOD, -w / 2, -w / 2 + t, -d, 0.0, 0.0, h, f="xXyZ")
    p.box(WOOD, w / 2 - t, w / 2, -d, 0.0, 0.0, h, f="xXyZ")
    p.bev(WOOD, -w / 2 - 0.02, w / 2 + 0.02, -d - 0.02, 0.0, h, h + 0.05, 0.01)
    p.box("CT_PlasterRed", -w / 2 + t, w / 2 - t, -0.012, -0.006, 0.1, h, f="y")        # red back
    p.box(WOOD, -w / 2 + t, w / 2 - t, -d, -0.006, 0.0, 0.1, f="yZ")                     # plinth
    shelves = [0.1, 0.62, 1.12, 1.55]
    for s in shelves[1:]:
        p.box(WOODL, -w / 2 + t, w / 2 - t, -d + 0.01, -0.012, s - 0.022, s, f="yZz")
    for si, s in enumerate(shelves[:3]):
        k = 3 if si < 2 else 2
        for i in range(k):
            u = -w / 2 + 0.12 + (w - 0.24) * (i + 0.5) / k + rnd.uniform(-0.03, 0.03)
            v = -d * 0.5 + rnd.uniform(-0.04, 0.04)
            hh = rnd.uniform(0.22, 0.36)
            kind = rnd.randint(0, 2)
            if kind == 0:     # the classic cup on a stem with two handles
                p.lathe("CT_Wood", u, v, [(0.06, s), (0.055, s + 0.05)], 6, top=True)
                p.lathe(BRASS, u, v, [(0.03, s + 0.05), (0.012, s + 0.1), (0.02, s + hh * 0.55), (0.07, s + hh * 0.8),
                                      (0.075, s + hh)], 6, top=True)
                for sg in (-1, 1):
                    p.tube(BRASS, [(u + sg * 0.07, v, s + hh * 0.9), (u + sg * 0.11, v, s + hh * 0.8),
                                   (u + sg * 0.07, v, s + hh * 0.6)], 0.012, 3)
            elif kind == 1:   # a figure on a column
                p.box("CT_Wood", u - 0.05, u + 0.05, v - 0.05, v + 0.05, s, s + 0.06)
                p.box(BRASS, u - 0.025, u + 0.025, v - 0.025, v + 0.025, s + 0.06, s + hh * 0.7)
                p.lathe(BRASS, u, v, [(0.0, s + hh * 0.7), (0.04, s + hh * 0.8), (0.0, s + hh)], 5, top=False)
            else:             # a plate on a stand
                p.cyl(BRASS, u, v + 0.06, s + 0.03, s + 0.035, 0.11, 10, top=True)
                pl = [(u + 0.11 * math.cos(2 * math.pi * j / 10), v + 0.08, s + 0.13 + 0.11 * math.sin(2 * math.pi * j / 10))
                      for j in range(10)]
                _ft(p.m, BRASS, pl, (0, -1, 0))
    # the pennant on the back of the top shelf, a diploma beside it
    tz = shelves[3] + 0.3
    _ft(p.m, "CT_SteelRed", [(-w / 4 - 0.14, -0.014, tz), (-w / 4 + 0.14, -0.014, tz), (-w / 4, -0.014, tz - 0.32)], (0, -1, 0))
    p.box(BRASS, -w / 4 - 0.16, -w / 4 + 0.16, -0.03, -0.014, tz, tz + 0.015)
    p.box(WOOD, w / 6 - 0.13, w / 6 + 0.13, -0.05, -0.03, shelves[3], shelves[3] + 0.3, f="xXyZ")
    p.label("paper_typed", w / 6, shelves[3] + 0.15, -0.052, 0.2, 0.24)
    p.core(-w / 2 + 0.05, w / 2 - 0.05, -d + 0.05, -0.03, 0.0, h - 0.1)
    return p.done(solid=solid, top=h + 0.05)


def sconce(B, x, y, z=0.0, yaw=0.0, zc=2.2, kind="tulip", mat=BRASS, shade="CT_Opal", light=False, lumens=260,
           colour="#FFD2A0", radius=4.0, solid=False):
    """[wall] A wall lamp: a brass plate, an arm, a shade (kind tulip: an opal bell up; globe; torch: a flat fan
    uplighter). light=True also calls B.lamp (keep it rare: the lamp budget)."""
    p = kit._P(B, x, y, z, yaw, "sconce")
    p.kind = "wall"
    p.box(mat, -0.05, 0.05, -0.02, 0.0, zc - 0.08, zc + 0.08, f="xXyZz")
    p.tube(mat, [(0, -0.02, zc), (0, -0.14, zc + 0.02), (0, -0.2, zc + 0.1)], 0.018, 4)
    if kind == "globe":
        p.lathe(shade, 0, -0.2, [(0.0, zc + 0.08), (0.08, zc + 0.12), (0.1, zc + 0.2), (0.08, zc + 0.28), (0.0, zc + 0.31)],
                8, top=False)
    elif kind == "torch":
        p.lathe(shade, 0, -0.2, [(0.03, zc + 0.08), (0.17, zc + 0.24)], 8, top=False, bottom=True)
        p.lathe(mat, 0, -0.2, [(0.17, zc + 0.24), (0.18, zc + 0.25)], 8, top=False)
    else:
        p.lathe(mat, 0, -0.2, [(0.0, zc + 0.08), (0.025, zc + 0.1)], 6, top=False)
        p.lathe(shade, 0, -0.2, [(0.025, zc + 0.1), (0.07, zc + 0.16), (0.1, zc + 0.26), (0.11, zc + 0.27)], 8, top=False)
    if light:
        pt = p.w(0, -0.22, zc + 0.2)
        B.lamp(pt, lumens=lumens, colour=colour, radius=radius, fixture=False)
    return p.done()


def scoreboard(B, x, y, z=0.0, yaw=0.0, zc=3.4, w=2.4, h=1.0, score=(3, 2), seed=0, solid=False):
    """[wall] A sports hall scoreboard: a black steel box, two digit fields of lamp segments (seven-segment digits in
    yellow), a red period lamp row and a clock dial in the middle."""
    p = kit._P(B, x, y, z, yaw, "scoreboard")
    p.kind = "wall"
    z0, z1 = zc - h / 2, zc + h / 2
    p.box("CT_ConcreteDark", -w / 2, w / 2, -0.12, 0.0, z0, z1, f="xXyZz")
    p.box(STEEL, -w / 2 - 0.02, w / 2 + 0.02, -0.13, -0.12, z1 - 0.06, z1 + 0.02, f="yZz")
    segs = {0: "abcdef", 1: "bc", 2: "abged", 3: "abgcd", 4: "fgbc", 5: "afgcd", 6: "afgcde", 7: "abc", 8: "abcdefg",
            9: "abcdfg"}

    def digit(cx, cz, n, s=0.11):
        L = {"a": (0, 1, 1, 1), "b": (1, 1, 1, 0), "c": (1, 0, 1, -1), "d": (0, -1, 1, -1), "e": (0, 0, 0, -1),
             "f": (0, 1, 0, 0), "g": (0, 0, 1, 0)}
        for sg in segs[n]:
            a0, b0, a1, b1 = L[sg]
            xa, za = cx + (a0 - 0.5) * s * 1.2, cz + b0 * s
            xb, zb = cx + (a1 - 0.5) * s * 1.2, cz + b1 * s
            t = 0.018
            if abs(za - zb) < 1e-6:
                q = [(xa, za - t), (xb, za - t), (xb, za + t), (xa, za + t)]
            else:
                q = [(xa - t, zb), (xa + t, zb), (xa + t, za), (xa - t, za)]
            _ft(p.m, "CT_PlasterYellow", [(q[0][0], -0.124, q[0][1]), (q[1][0], -0.124, q[1][1]), (q[2][0], -0.124, q[2][1]),
                                          (q[3][0], -0.124, q[3][1])], (0, -1, 0))
    for side, n in ((-1, score[0]), (1, score[1])):
        digit(side * w * 0.3, zc - 0.05, n)
        p.box("CT_TileWhite", side * w * 0.3 - 0.25, side * w * 0.3 + 0.25, -0.125, -0.12, z1 - 0.2, z1 - 0.12, f="y")
    for k in range(4):
        p.box("CT_PlasterRed" if k < 2 else "CT_SteelRed", -0.21 + 0.12 * k, -0.15 + 0.12 * k, -0.126, -0.12, z0 + 0.1, z0 + 0.16, f="y")
    ring = [(0.17 * math.cos(2 * math.pi * k / 12), -0.126, zc + 0.08 + 0.17 * math.sin(2 * math.pi * k / 12)) for k in range(12)]
    _ft(p.m, "CT_TileWhite", ring, (0, -1, 0))
    p.face("CT_ConcreteDark", [(0.0, -0.128, zc + 0.08), (0.012, -0.128, zc + 0.08), (0.012, -0.128, zc + 0.22), (0.0, -0.128, zc + 0.22)])
    p.face("CT_ConcreteDark", [(0.0, -0.128, zc + 0.075), (0.1, -0.128, zc + 0.075), (0.1, -0.128, zc + 0.088), (0.0, -0.128, zc + 0.088)])
    return p.done()


def pennant_row(B, x, y, z=0.0, yaw=0.0, zt=2.6, n=5, w=0.32, seed=0, solid=False):
    """[wall] A row of club pennants hung on a brass rod along the wall (each a red / blue / green felt triangle with a
    fringe of brass at the top and a white stripe)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "pennant_row")
    p.kind = "wall"
    L = n * (w + 0.08)
    p.rod(BRASS, (-L / 2, -0.04, zt), (L / 2, -0.04, zt), 0.014, 4, caps=True)
    mats = ("CT_PlasterRed", "CT_PlasterBlue", "CT_SteelRed", "CT_PlasterGreen", "CT_PlasterYellow")
    for k in range(n):
        u = -L / 2 + (w + 0.08) * (k + 0.5)
        hh = w * rnd.uniform(1.3, 1.6)
        mat = mats[(k + seed) % len(mats)]
        _ft(p.m, mat, [(u - w / 2, -0.03, zt - 0.01), (u + w / 2, -0.03, zt - 0.01), (u, -0.02, zt - hh)], (0, -1, 0))
        _ft(p.m, "CT_TileWhite", [(u - w * 0.38, -0.032, zt - hh * 0.28), (u + w * 0.38, -0.032, zt - hh * 0.28),
                                  (u + w * 0.33, -0.032, zt - hh * 0.36), (u - w * 0.33, -0.032, zt - hh * 0.36)], (0, -1, 0))
        p.box(BRASS, u - w / 2, u + w / 2, -0.034, -0.026, zt - 0.03, zt - 0.01, f="yZ")
    return p.done()


# ------------------------------------------------------------------------------------------------ floor pieces
def column_seat(B, x, y, z=0.0, rc=0.35, r=0.95, h=0.44, mat="CT_Leather", base="CT_Wood", segs=12, solid=False):
    """A round upholstered banquette built round a column of radius rc: a wooden plinth ring, a buttoned cushion
    ring, a back cushion against the column. kind "column" (the audit's walls test skips it)."""
    p = kit._P(B, x, y, z, 0.0, "column_seat")
    p.kind = "column"
    ri = rc + 0.03

    def ring(rr, zz):
        return [(rr * math.cos(2 * math.pi * k / segs + math.pi / segs), rr * math.sin(2 * math.pi * k / segs + math.pi / segs), zz)
                for k in range(segs)]

    def band(r0, r1, z0, z1, mt, top=True):
        a, b = ring(r1, z0), ring(r1, z1)
        for k in range(segs):
            j = (k + 1) % segs
            p.face(mt, [a[k], a[j], b[j], b[k]])
        if top:
            c, d = ring(r0, z1), ring(r1, z1)
            for k in range(segs):
                j = (k + 1) % segs
                _ft(p.m, mt, [c[k], c[j], d[j], d[k]], (0, 0, 1))
    band(ri, r - 0.06, 0.0, 0.12, base, top=False)
    p.loft(mat, [ring(r - 0.06, 0.12), ring(r, 0.2), ring(r, 0.36), ring(r - 0.04, h)], top=False)
    c, d = ring(ri, h), ring(r - 0.04, h)
    for k in range(segs):
        j = (k + 1) % segs
        _ft(p.m, mat, [c[k], d[k], d[j], c[j]], (0, 0, 1))
    p.loft(mat, [ring(ri + 0.14, h), ring(ri + 0.12, h + 0.3), ring(ri, h + 0.42)], top=False)
    return p.done(pin=(-r, r, -r, r, 0.0, h + 0.42))


def news_rack(B, x, y, z=0.0, yaw=0.0, n=4, w=1.0, cells=("news_0", "news_1"), solid=False):
    """A library's newspaper stand: two wooden uprights on feet and n newspapers each clamped on its wooden pole,
    hung over the rails in two tiers (the paper both sides: the front page toward -y, the back toward +y)."""
    p = kit._P(B, x, y, z, yaw, "news_rack")
    for s in (-1, 1):
        u = s * w / 2
        p.box(WOOD, u - 0.03, u + 0.03, -0.03, 0.03, 0.0, 1.55)
        p.box(WOOD, u - 0.04, u + 0.04, -0.25, 0.25, 0.0, 0.05)
    for tz in (1.5, 0.95):
        p.rod(WOOD, (-w / 2, 0.0, tz), (w / 2, 0.0, tz), 0.025, 4)
    per = max(1, n // 2)
    for k in range(n):
        tier = k // per
        tz = 1.5 if tier == 0 else 0.95
        i = k % per
        u = -w / 2 + 0.08 + (w - 0.16) * (i + 0.5) / per
        cn = cells[k % len(cells)]
        pw, ph = (w - 0.16) / per - 0.04, 0.5
        p.rod(WOODL, (u - pw / 2 - 0.03, -0.035, tz + 0.03), (u + pw / 2 + 0.03, -0.035, tz + 0.03), 0.022, 4)
        p.card(cn, (u - pw / 2, -0.05, tz + 0.02 - ph), (u + pw / 2, -0.05, tz + 0.02 - ph), (u + pw / 2, -0.05, tz + 0.02),
               (u - pw / 2, -0.05, tz + 0.02), rect=(0.0, 0.25, 1.0, 1.0))
        p.face("CT_Paper", [(u - pw / 2, -0.044, tz + 0.02 - ph), (u - pw / 2, -0.044, tz + 0.02), (u + pw / 2, -0.044, tz + 0.02),
                            (u + pw / 2, -0.044, tz + 0.02 - ph)])
    return p.done(footprint=(-w / 2 - 0.04, w / 2 + 0.04, -0.25, 0.25))


def chair_stack(B, x, y, z=0.0, yaw=0.0, n=5, mat="CT_PlasterBlue", solid=False):
    """Plywood chairs stacked n high (for the evening's extra rows): each a seat board and a back board on four tube
    legs, every one 9 cm over the last and 3 cm further back."""
    p = kit._P(B, x, y, z, yaw, "chair_stack")
    w, d = 0.42, 0.42
    for k in range(n):
        dz, dv = 0.09 * k, 0.03 * k
        sz = 0.45 + dz
        p.box(mat, -w / 2, w / 2, -d / 2 + dv, d / 2 + dv, sz - 0.02, sz)
        p.box(mat, -w / 2 + 0.02, w / 2 - 0.02, d / 2 + dv - 0.02, d / 2 + dv, sz + 0.18, sz + 0.4, f="xXyYZ")
        if k == 0:
            for su in (-1, 1):
                for sv in (-1, 1):
                    p.rod(STEEL, (su * (w / 2 - 0.03), sv * (d / 2 - 0.03), 0.0), (su * (w / 2 - 0.03), sv * (d / 2 - 0.03), sz - 0.02), 0.022, 3)
        for su in (-1, 1):
            p.rod(STEEL, (su * (w / 2 - 0.02), d / 2 + dv - 0.01, sz), (su * (w / 2 - 0.02), d / 2 + dv - 0.01, sz + 0.4), 0.02, 3)
    return p.done(footprint=(-w / 2, w / 2, -d / 2, d / 2 + 0.03 * n), top=0.45 + 0.09 * (n - 1))


def stanchions(B, pts, z=0.0, rope="CT_PlasterRed", sag=0.12, solid=False):
    """Brass posts on round feet at the world points pts with a red rope sagging between them (a queue line, a
    roped-off exhibit). One kit item per post."""
    out = []
    for (px, py) in pts:
        p = kit._P(B, px, py, z, 0.0, "stanchion")
        p.lathe(BRASS, 0, 0, [(0.15, 0.0), (0.15, 0.02), (0.03, 0.04)], 8, top=False)
        p.cyl(BRASS, 0, 0, 0.04, 0.92, 0.022, 6, top=False)
        p.lathe(BRASS, 0, 0, [(0.022, 0.92), (0.04, 0.95), (0.0, 0.99)], 6, top=False)
        out.append(p.done(footprint=(-0.15, 0.15, -0.15, 0.15)))
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        prev = None
        for k in range(7):
            t = k / 6
            q = (ax + (bx - ax) * t, ay + (by - ay) * t, z + 0.9 - sag * 4 * t * (1 - t))
            if prev:
                _rod_world(B.detail, rope, prev, q, 0.03)
            prev = q
    return out


def _rod_world(m, mat, a, b, w):
    p = kit._P.__new__(kit._P)
    from citykit import Mesh
    p.m = m
    kit._P.rod(p, mat, a, b, w, 4)


def ball_cart(B, x, y, z=0.0, yaw=0.0, n=9, seed=0, solid=False):
    """A steel ball cage on four castors with sports balls heaped in it (orange basketballs, white volleyballs)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "ball_cart")
    w, d, h = 0.9, 0.55, 0.95
    for su in (-1, 1):
        for sv in (-1, 1):
            p.rod(STEEL, (su * w / 2, sv * d / 2, 0.08), (su * w / 2, sv * d / 2, h), 0.025, 4)
            p.lathe("CT_Rubber", su * w / 2, sv * d / 2, [(0.04, 0.0), (0.04, 0.08)], 5, top=True)
    for zz in (0.12, h):
        p.tube(STEEL, [(-w / 2, -d / 2, zz), (w / 2, -d / 2, zz), (w / 2, d / 2, zz), (-w / 2, d / 2, zz), (-w / 2, -d / 2, zz)], 0.02, 3)
    for k in range(5):
        u = -w / 2 + w * (k + 0.5) / 5
        p.rod(STEEL, (u, -d / 2, 0.12), (u, -d / 2, h), 0.012, 3)
        p.rod(STEEL, (u, d / 2, 0.12), (u, d / 2, h), 0.012, 3)
    p.box(STEEL, -w / 2, w / 2, -d / 2, d / 2, 0.12, 0.13, f="Z")
    placed = []
    for k in range(n):
        r = 0.12
        for _ in range(20):
            u = rnd.uniform(-w / 2 + r, w / 2 - r)
            v = rnd.uniform(-d / 2 + r, d / 2 - r)
            zz = 0.13 + r + 0.2 * (k // 4)
            if all(math.dist((u, v, zz), q) > 2 * r - 0.02 for q in placed):
                break
        placed.append((u, v, zz))
        mat = "CT_PlasterRed" if k % 3 else "CT_TileWhite"
        if k % 4 == 3:
            mat = "CT_PlasterYellow"
        p.lathe(mat, u, v, [(0.0, zz - r), (r * 0.87, zz - r / 2), (r * 0.87, zz + r / 2), (0.0, zz + r)], 6, top=False)
    return p.done(footprint=(-w / 2 - 0.04, w / 2 + 0.04, -d / 2 - 0.04, d / 2 + 0.04))


def medicine_balls(B, x, y, z=0.0, yaw=0.0, n=3, seed=0, solid=False):
    """Leather medicine balls on the floor against the wall, one on top of two."""
    p = kit._P(B, x, y, z, yaw, "medicine_balls")
    r = 0.17
    pos = [(-0.18, 0.0, r), (0.18, 0.02, r), (0.0, 0.01, r * 2.6)][:n]
    for u, v, zz in pos:
        p.lathe("CT_Leather", u, v, [(0.0, zz - r), (r * 0.87, zz - r / 2), (r * 0.87, zz + r / 2), (0.0, zz + r)], 7, top=False)
    return p.done(footprint=(-0.36, 0.36, -0.18, 0.18))


def exhibition_screen(B, x, y, z=0.0, yaw=0.0, w=1.4, h=1.2, zb=0.7, mat="CT_PlasterBlue", photos=6, seed=0,
                      cells=None, solid=False):
    """A free-standing two-sided exhibition screen on steel T-feet: a painted hardboard panel with photo prints pinned
    in a grid on both faces (grey/sepia prints with white borders; cells=[atlas names] hangs those as prints on the
    front instead)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "exhibition_screen")
    for s in (-1, 1):
        u = s * (w / 2 - 0.05)
        p.box(STEEL, u - 0.02, u + 0.02, -0.02, 0.02, 0.0, zb + h)
        p.box(STEEL, u - 0.03, u + 0.03, -0.3, 0.3, 0.0, 0.03)
    p.box(mat, -w / 2, w / 2, -0.012, 0.012, zb, zb + h, f="xXyYZz")
    p.box(STEEL, -w / 2 - 0.01, w / 2 + 0.01, -0.016, 0.016, zb + h, zb + h + 0.03)
    cols = 3
    rows = max(1, photos // cols)
    for side in (-1, 1):
        for r in range(rows):
            for c in range(cols):
                cx = -w / 2 + w * (c + 0.5) / cols
                cz = zb + 0.15 + (h - 0.25) * (r + 0.5) / rows
                pw, ph = w / cols * 0.7, (h - 0.25) / rows * 0.72
                yy = side * 0.0125
                k = r * cols + c
                if cells and side < 0 and k < len(cells):
                    if side < 0:
                        p.label(cells[k], cx, cz, -0.016, pw, ph)
                    continue
                tone = rnd.choice(("CT_PlasterGrey", "CT_Concrete", "CT_Steel", "CT_Plaster", "CT_PlasterGrey"))
                q = [(cx - pw / 2, cz - ph / 2), (cx + pw / 2, cz - ph / 2), (cx + pw / 2, cz + ph / 2), (cx - pw / 2, cz + ph / 2)]
                qi = [(a + (0.02 if a < cx else -0.02), b + (0.02 if b < cz else -0.02)) for a, b in q]
                if side < 0:
                    _ft(p.m, "CT_Paper", [(a, -0.014, b) for a, b in q], (0, -1, 0))
                    _ft(p.m, tone, [(a, -0.0155, b) for a, b in qi], (0, -1, 0))
                else:
                    _ft(p.m, "CT_Paper", [(a, 0.014, b) for a, b in q], (0, 1, 0))
                    _ft(p.m, tone, [(a, 0.0155, b) for a, b in qi], (0, 1, 0))
    return p.done(footprint=(-w / 2, w / 2, -0.3, 0.3))


def umbrella_bin(B, x, y, z=0.0, yaw=0.0, n=3, seed=0, solid=False):
    """A tall enamel umbrella bin with a few folded umbrellas and a walking stick."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "umbrella_bin")
    p.lathe("CT_SteelRed", 0, 0, [(0.13, 0.0), (0.14, 0.5), (0.15, 0.52)], 8, top=False)
    p.lathe("CT_ConcreteDark", 0, 0, [(0.135, 0.45), (0.0, 0.455)], 8, top=False)
    for k in range(n):
        a = 2 * math.pi * k / n
        bx, by = 0.06 * math.cos(a), 0.06 * math.sin(a)
        tx, ty = bx * 2.5 + rnd.uniform(-0.03, 0.03), by * 2.5
        mat = rnd.choice(("CT_ConcreteDark", "CT_PlasterBlue", "CT_PlasterRed"))
        p.lathe(mat, bx, by, [(0.01, 0.1), (0.035, 0.5), (0.02, 0.75)], 5, top=False)
        p.tube(WOOD, [(bx * 1.2, by * 1.2, 0.75), (tx, ty, 0.93), (tx + 0.05, ty, 0.95), (tx + 0.07, ty, 0.9)], 0.02, 3)
    return p.done(footprint=(-0.15, 0.15, -0.15, 0.15))


# ------------------------------------------------------------------------------------------------ hung
def climbing_rope(B, x, y, top_z, z_floor=0.0, knots=4, solid=False):
    """[ceiling] A gym's climbing rope from a steel hook on the ceiling to a coil just over the floor, knots on it."""
    p = kit._P(B, x, y, z_floor, 0.0, "climbing_rope")
    p.kind = "ceiling"
    H = top_z - z_floor
    p.box(STEEL, -0.08, 0.08, -0.04, 0.04, H - 0.06, H)
    p.cyl("CT_PlasterYellow", 0, 0, 0.35, H - 0.06, 0.022, 5, top=False)
    for k in range(knots):
        zz = 0.6 + k * 0.5
        p.lathe("CT_PlasterYellow", 0, 0, [(0.022, zz - 0.04), (0.045, zz), (0.022, zz + 0.04)], 5, top=False)
    p.lathe("CT_PlasterYellow", 0.04, 0.0, [(0.06, 0.25), (0.08, 0.3), (0.05, 0.36)], 6, top=False, bottom=True)
    return p.done(pin=(-0.08, 0.08, -0.08, 0.08, 0.25, H))


def gym_rings(B, x, y, top_z, z_floor=0.0, ring_z=2.3, gap=0.5, solid=False):
    """[ceiling] Gymnastic rings: two straps from the ceiling, two wooden rings."""
    p = kit._P(B, x, y, z_floor, 0.0, "gym_rings")
    p.kind = "ceiling"
    H = top_z - z_floor
    for s in (-1, 1):
        u = s * gap / 2
        p.box("CT_Leather", u - 0.02, u + 0.02, -0.004, 0.004, ring_z + 0.18, H)
        pts = [(u + 0.09 * math.cos(2 * math.pi * k / 10), 0.0, ring_z + 0.09 * math.sin(2 * math.pi * k / 10)) for k in range(11)]
        p.tube(WOODL, pts, 0.028, 4)
        p.rod("CT_Leather", (u, 0.0, ring_z + 0.09), (u, 0.0, ring_z + 0.18), 0.03, 4)
    return p.done(pin=(-gap / 2 - 0.1, gap / 2 + 0.1, -0.03, 0.03, ring_z - 0.1, H))


def pendant_saucer(B, x, y, ceiling, drop=1.0, style="saucer", mat="CT_SteelWhite", light=False, lumens=700,
                   colour="#FFD2A0", radius=7.0):
    """[ceiling] A space-age pendant on a cord: style saucer (a flat lens with a raised dome and a brass rim, opal
    underneath), dome (an enamel half-sphere), cone (a tall enamel cone). light=True also calls B.lamp."""
    p = kit._P(B, x, y, ceiling, 0.0, "pendant")
    p.kind = "ceiling"
    p.rod(STEEL, (0, 0, 0.0), (0, 0, -drop + 0.12), 0.008, 3)
    p.lathe(STEEL, 0, 0, [(0.06, -0.005), (0.015, -0.035)], 6, top=False, bottom=True)
    zb = -drop
    if style == "saucer":
        p.lathe(BRASS, 0, 0, [(0.30, zb + 0.03), (0.33, zb + 0.05)], 8, top=False)
        p.lathe(mat, 0, 0, [(0.33, zb + 0.05), (0.2, zb + 0.11), (0.03, zb + 0.15)], 8, top=True)
        p.lathe("CT_Opal", 0, 0, [(0.30, zb + 0.03), (0.0, zb - 0.005)], 8, top=False)
        pin = (-0.33, 0.33, -0.33, 0.33, zb - 0.01, 0.0)
    elif style == "dome":
        p.lathe(mat, 0, 0, [(0.25, zb), (0.21, zb + 0.13), (0.02, zb + 0.21)], 8, top=True)
        p.lathe("CT_Opal", 0, 0, [(0.23, zb + 0.004), (0.0, zb + 0.03)], 8, top=False)
        pin = (-0.25, 0.25, -0.25, 0.25, zb, 0.0)
    else:
        p.lathe(mat, 0, 0, [(0.17, zb), (0.08, zb + 0.22), (0.02, zb + 0.32)], 8, top=True)
        p.lathe("CT_Opal", 0, 0, [(0.16, zb + 0.004), (0.0, zb + 0.02)], 8, top=False)
        pin = (-0.17, 0.17, -0.17, 0.17, zb, 0.0)
    if light:
        B.lamp((x, y, ceiling - drop - 0.05), lumens=lumens, colour=colour, radius=radius, fixture=False)
    return p.done(pin=pin)


def sputnik(B, x, y, ceiling, drop=1.4, arms=12, r=0.75, light=False, lumens=900, colour="#FFD8A8", radius=8.0, seed=3):
    """[ceiling] A 'sputnik' chandelier: a brass ball on a long stem, arms out in all directions, each ending in a small
    opal globe. light=True: one real lamp in the middle."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, ceiling, 0.0, "sputnik")
    p.kind = "ceiling"
    zc = -drop
    p.rod(BRASS, (0, 0, 0.0), (0, 0, zc + 0.08), 0.02, 4)
    p.lathe(BRASS, 0, 0, [(0.0, zc - 0.1), (0.07, zc - 0.07), (0.1, zc), (0.07, zc + 0.07), (0.0, zc + 0.1)], 6, top=False)
    gold = (math.sqrt(5) - 1) / 2
    for k in range(arms):
        t = (k + 0.5) / arms
        el = math.asin(1 - 2 * t) * 0.75
        az = 2 * math.pi * gold * k * 1.0 + rnd.uniform(-0.1, 0.1)
        rr = r * (0.75 + 0.25 * ((k * 7) % 3) / 2)
        tip = (rr * math.cos(el) * math.cos(az), rr * math.cos(el) * math.sin(az), zc + rr * math.sin(el))
        p.rod(BRASS, (0, 0, zc), tip, 0.012, 3)
        gx, gy, gz = tip
        p.lathe("CT_Opal", gx, gy, [(0.0, gz - 0.06), (0.055, gz - 0.02), (0.05, gz + 0.03), (0.0, gz + 0.06)],
                5, top=False)
    if light:
        B.lamp((x, y, ceiling + zc), lumens=lumens, colour=colour, radius=radius, fixture=False)
    return p.done()


def hanging_pot(B, x, y, ceiling, drop=1.1, pot="CT_PlasterRed", seed=0):
    """[ceiling] A plant in a pot hung on three cords (macramé-style), trailing leaves over the rim."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, ceiling, 0.0, "hanging_pot")
    p.kind = "ceiling"
    zb = -drop
    for k in range(3):
        a = 2 * math.pi * k / 3
        p.rod("CT_Paper", (0, 0, -0.02), (0.11 * math.cos(a), 0.11 * math.sin(a), zb + 0.18), 0.008, 3)
    p.lathe(pot, 0, 0, [(0.05, zb), (0.11, zb + 0.06), (0.12, zb + 0.18)], 6, top=False, bottom=True)
    p.lathe("CT_Wood", 0, 0, [(0.115, zb + 0.16), (0.0, zb + 0.165)], 6, top=False)
    for k in range(7):
        a = 2 * math.pi * k / 7 + rnd.uniform(-0.2, 0.2)
        ca, sa = math.cos(a), math.sin(a)
        L = rnd.uniform(0.22, 0.45)
        r0, r1 = 0.09, 0.2 + rnd.uniform(0, 0.05)
        z0 = zb + 0.17
        z1 = z0 - L if k % 2 else z0 + 0.12
        w = 0.05
        pts = [(r0 * ca - w * sa, r0 * sa + w * ca, z0), (r0 * ca + w * sa, r0 * sa - w * ca, z0), (r1 * ca, r1 * sa, z1)]
        two_sided(p, "CT_Leaf", pts)
    return p.done(pin=(-0.2, 0.2, -0.2, 0.2, zb - 0.45, 0.0))


# ------------------------------------------------------------------------------------------------ props
def pot_plant(B, x, y, z=0.0, yaw=0.0, pot="CT_PlasterRed", kind="tuft", seed=0, solid=False):
    """[prop] A small pot (0.14 m) on a sill or a shelf: kind tuft (a few blades) | cactus | flower."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "pot_plant")
    p.kind = "prop"
    p.lathe(pot, 0, 0, [(0.045, 0.0), (0.065, 0.11), (0.07, 0.12)], 6, top=False)
    p.lathe("CT_Wood", 0, 0, [(0.066, 0.105), (0.0, 0.108)], 6, top=False)
    if kind == "cactus":
        p.lathe("CT_PlasterGreen", 0, 0, [(0.04, 0.1), (0.045, 0.2), (0.03, 0.27), (0.0, 0.29)], 6, top=False)
        p.rod("CT_PlasterGreen", (0.03, 0, 0.18), (0.08, 0, 0.24), 0.03, 4)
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
                p.lathe(rnd.choice(("CT_PlasterRed", "CT_PlasterPink", "CT_PlasterYellow")), 0.05 * math.cos(a), 0.05 * math.sin(a),
                        [(0.0, 0.3), (0.03, 0.32), (0.0, 0.34)], 4, top=False)
    return p.done(footprint=(-0.07, 0.07, -0.07, 0.07))


def thermos(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed", solid=False):
    """[prop] A Soviet vacuum flask: painted body, aluminium shoulder and the cup screwed on as the lid."""
    p = kit._P(B, x, y, z, yaw, "thermos")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.045, 0.0), (0.05, 0.02), (0.05, 0.24)], 8, top=False)
    p.lathe("CT_Aluminium", 0, 0, [(0.05, 0.24), (0.035, 0.27), (0.04, 0.33), (0.0, 0.335)], 8, top=False)
    return p.done()


def mug(B, x, y, z=0.0, yaw=0.0, mat="CT_TileWhite", solid=False):
    """[prop] An enamel mug with a handle (cheaper than kit.cup with its saucer)."""
    p = kit._P(B, x, y, z, yaw, "mug")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.038, 0.0), (0.04, 0.09)], 6, top=False, bottom=False)
    p.lathe("CT_ConcreteDark", 0, 0, [(0.037, 0.075), (0.0, 0.076)], 6, top=False)
    p.tube(mat, [(0.04, 0, 0.07), (0.065, 0, 0.065), (0.065, 0, 0.025), (0.04, 0, 0.02)], 0.012, 3)
    return p.done()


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


def broom(B, x, y, z=0.0, yaw=0.0, solid=False):
    """A yard broom (birch twigs) leaning on a wall: (x, y) = its foot, the handle leaning back toward +y."""
    p = kit._P(B, x, y, z, yaw, "broom")
    p.kind = "prop"
    p.rod("CT_WoodLight", (0, -0.02, 0.25), (0, 0.22, 1.45), 0.03, 4)
    p.loft("CT_Wood", [kit._ring_rect(-0.13, 0.13, -0.08, 0.04, 0.0), kit._ring_rect(-0.05, 0.05, -0.04, 0.02, 0.3)],
           top=True)
    return p.done(footprint=(-0.13, 0.13, -0.08, 0.04))


def sheet_music(B, x, y, z, yaw=0.0, n=3, tilt=70.0, solid=False):
    """[prop] Sheet music open on a piano's music desk: n pages fanned, leaning back by `tilt` degrees from flat
    ((x, y, z) = the middle of the lower edge). The notes are typed-paper lines (paper_letter)."""
    p = kit._P(B, x, y, z, yaw, "sheet_music")
    p.kind = "prop"
    t = math.radians(tilt)
    h = 0.3
    for k in range(n):
        u0 = -0.32 + 0.21 * k + 0.02 * (k % 2)
        u1 = u0 + 0.22
        dy = h * math.cos(t)
        dz = h * math.sin(t)
        off = -0.004 * k
        p.card("paper_letter", (u0, off, 0.0), (u1, off, 0.0), (u1, off + dy, dz), (u0, off + dy, dz))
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


def knitting(B, x, y, z, yaw=0.0, mat="CT_PlasterRed", solid=False):
    """[prop] A ball of wool with a half-knitted piece on two needles, left on a table or a seat."""
    p = kit._P(B, x, y, z, yaw, "knitting")
    p.kind = "prop"
    p.lathe(mat, 0.12, 0.0, [(0.0, 0.0), (0.05, 0.02), (0.05, 0.06), (0.0, 0.08)], 6, top=False)
    p.box(mat, -0.12, 0.05, -0.07, 0.05, 0.0, 0.015)
    p.rod("CT_Aluminium", (-0.15, -0.02, 0.012), (0.12, 0.03, 0.03), 0.006, 3)
    p.rod("CT_Aluminium", (-0.14, 0.04, 0.012), (0.1, -0.06, 0.025), 0.006, 3)
    return p.done()


def spectacles(B, x, y, z, yaw=0.0, solid=False):
    """[prop] A pair of reading glasses folded on a desk (two rims and the bridge)."""
    p = kit._P(B, x, y, z, yaw, "spectacles")
    p.kind = "prop"
    for s in (-1, 1):
        pts = [(s * 0.035 + 0.025 * math.cos(2 * math.pi * k / 8), 0.02 * math.sin(2 * math.pi * k / 8), 0.008) for k in range(9)]
        p.tube("CT_ConcreteDark", pts, 0.006, 3)
    p.rod("CT_ConcreteDark", (-0.01, 0.0, 0.008), (0.01, 0.0, 0.008), 0.005, 3)
    p.rod("CT_ConcreteDark", (-0.06, 0.0, 0.006), (-0.01, 0.06, 0.006), 0.005, 3)
    p.rod("CT_ConcreteDark", (0.06, 0.0, 0.006), (0.01, 0.06, 0.006), 0.005, 3)
    return p.done()


def clock_only(B, x, y, z=0.0, yaw=0.0, **kw):
    """kit.wall_clock as decor only: the kit gives every wall clock a readable thing (kit_clock_<n>); a clock added in a
    looks-only pass drops it, so no new thing (and no data regeneration) comes with it."""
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


def vitrine(B, x, y, z=0.0, yaw=0.0, w=1.0, d=0.5, h=1.05, contents="cups", mat=WOOD, seed=0, solid=True):
    """A museum vitrine: a wooden cabinet to 0.8 m, an aluminium glass frame (no panes) over a baize bed, and what the
    club shows in it: contents cups (three brass cups and a medal box) | ship (a model steamer on its stand, with a
    lifebuoy-red funnel) | medals (rows of medals on ribbons on a tilted board). A collision core."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "vitrine")
    zb = 0.8
    p.bev(mat, -w / 2, w / 2, -d / 2, d / 2, 0.0, zb, 0.012)
    p.box("CT_Baize", -w / 2 + 0.03, w / 2 - 0.03, -d / 2 + 0.03, d / 2 - 0.03, zb, zb + 0.005, f="Z")
    for su in (-1, 1):
        for sv in (-1, 1):
            p.box("CT_Aluminium", su * (w / 2 - 0.012) - 0.012, su * (w / 2 - 0.012) + 0.012, sv * (d / 2 - 0.012) - 0.012,
                  sv * (d / 2 - 0.012) + 0.012, zb, h, f="xXyY")
    for sv in (-1, 1):
        p.box("CT_Aluminium", -w / 2, w / 2, sv * (d / 2 - 0.012) - 0.012, sv * (d / 2 - 0.012) + 0.012, h - 0.024, h)
    for su in (-1, 1):
        p.box("CT_Aluminium", su * (w / 2 - 0.012) - 0.012, su * (w / 2 - 0.012) + 0.012, -d / 2 + 0.024, d / 2 - 0.024, h - 0.024, h)
    s = zb + 0.005
    if contents == "ship":
        p.box(WOODL, -0.15, 0.15, -0.04, 0.04, s, s + 0.04)
        p.loft("CT_ConcreteDark", [kit._ring_rect(-0.36, 0.36, -0.07, 0.07, s + 0.04, 0.05),
                                   kit._ring_rect(-0.4, 0.4, -0.085, 0.085, s + 0.12, 0.07)], top=False)
        p.box("CT_PlasterRed", -0.4, 0.4, -0.085, 0.085, s + 0.12, s + 0.14, f="xXyYZ")
        p.box("CT_TileWhite", -0.2, 0.12, -0.06, 0.06, s + 0.14, s + 0.22)
        p.box("CT_TileWhite", -0.12, 0.05, -0.045, 0.045, s + 0.22, s + 0.27)
        p.cyl("CT_PlasterRed", 0.18, 0.0, s + 0.14, s + 0.3, 0.035, 6)
        p.box("CT_ConcreteDark", 0.145, 0.215, -0.035, 0.035, s + 0.3, s + 0.33)
        for u in (-0.3, 0.3):
            p.rod(STEEL, (u, 0.0, s + 0.14), (u, 0.0, s + 0.42), 0.008, 3)
    elif contents == "medals":
        p.slab("CT_PlasterBlue", (-w / 2 + 0.06, -d / 2 + 0.08, s), (w / 2 - 0.06, -d / 2 + 0.08, s),
               (w / 2 - 0.06, d / 2 - 0.06, s + 0.18), (-w / 2 + 0.06, d / 2 - 0.06, s + 0.18), 0.01)
        for r in range(2):
            for c in range(5):
                u = -w / 2 + 0.14 + (w - 0.28) * c / 4
                vv = -d / 2 + 0.16 + 0.17 * r
                zz = s + 0.04 + (vv + d / 2 - 0.08) / (d - 0.14) * 0.18
                rib = ("CT_PlasterRed", "CT_PlasterYellow", "CT_SteelRed")[(r + c) % 3]
                p.box(rib, u - 0.018, u + 0.018, vv - 0.04, vv + 0.01, zz + 0.012, zz + 0.016, f="Z")
                p.cyl(BRASS if (r + c) % 2 else "CT_Aluminium", u, vv - 0.06, zz + 0.012, zz + 0.022, 0.028, 6)
    else:
        for i in range(3):
            u = -w / 2 + w * (i + 0.5) / 3
            hh = (0.32, 0.42, 0.28)[i]
            p.lathe(WOOD, u, 0, [(0.06, s), (0.055, s + 0.05)], 6, top=True)
            p.lathe(BRASS, u, 0, [(0.03, s + 0.05), (0.012, s + 0.1), (0.02, s + hh * 0.55), (0.075, s + hh * 0.82),
                                  (0.08, s + hh)], 6, top=True)
            for sg in (-1, 1):
                p.tube(BRASS, [(u + sg * 0.075, 0, s + hh * 0.92), (u + sg * 0.12, 0, s + hh * 0.8),
                               (u + sg * 0.07, 0, s + hh * 0.6)], 0.012, 3)
        p.box("CT_Leather", w / 2 - 0.3, w / 2 - 0.1, -d / 2 + 0.06, -d / 2 + 0.18, s, s + 0.03)
        p.cyl(BRASS, w / 2 - 0.2, -d / 2 + 0.12, s + 0.03, s + 0.036, 0.035, 6)
    p.core(-w / 2 + 0.05, w / 2 - 0.05, -d / 2 + 0.05, d / 2 - 0.05, 0.0, zb - 0.05)
    return p.done(solid=solid, top=h)


def drape(B, x, y, ztop, zbot, yaw=0.0, w=0.8, mat="CT_PlasterRed", stripe="CT_TileWhite", solid=False):
    """[ceiling] A long two-sided cloth banner hung from a pole (a club's festive drape in a stair well): a coloured
    field with a white band, a pointed tail."""
    p = kit._P(B, x, y, 0.0, yaw, "drape")
    p.kind = "ceiling"
    p.rod(WOOD, (-w / 2 - 0.08, 0.0, ztop), (w / 2 + 0.08, 0.0, ztop), 0.03, 4, caps=True)
    p.rod(STEEL, (0.0, 0.0, ztop), (0.0, 0.0, ztop + 0.4), 0.008, 3)
    zt = ztop - 0.03
    zs = zbot + 0.35
    two_sided(p, mat, [(-w / 2, 0.0, zs), (w / 2, 0.0, zs), (w / 2, 0.0, zt), (-w / 2, 0.0, zt)], gap=0.004)
    two_sided(p, mat, [(-w / 2, 0.0, zs), (0.0, 0.0, zbot), (w / 2, 0.0, zs)][::-1], gap=0.004)
    zc = zt - (zt - zs) * 0.3
    two_sided(p, stripe, [(-w / 2, -0.006, zc - 0.08), (w / 2, -0.006, zc - 0.08), (w / 2, -0.006, zc + 0.08), (-w / 2, -0.006, zc + 0.08)],
              gap=0.016)
    return p.done()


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


def bunting(B, a, b, sag=0.35, n=18, seed=0, mats=("CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterBlue", "CT_PlasterGreen",
                                                  "CT_TileWhite")):
    """A string of triangular pennants from point a to point b (world), sagging in the middle. Straight into
    B.detail (or the open dress set); ~4 tris a pennant."""
    m = B.detail
    pts = []
    for k in range(n + 1):
        t = k / n
        pts.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t - sag * 4 * t * (1 - t)))
    dx, dy = b[0] - a[0], b[1] - a[1]
    L = math.hypot(dx, dy) or 1.0
    ux, uy = dx / L, dy / L
    for k in range(n):
        p0, p1 = pts[k], pts[k + 1]
        m.face("CT_Steel", [p0, p1, (p1[0], p1[1], p1[2] - 0.012), (p0[0], p0[1], p0[2] - 0.012)])
        mid = ((p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2, (p0[2] + p1[2]) / 2 - 0.26)
        q0 = (p0[0] + ux * 0.04, p0[1] + uy * 0.04, p0[2] - 0.01)
        q1 = (p1[0] - ux * 0.04, p1[1] - uy * 0.04, p1[2] - 0.01)
        mat = mats[(k + seed) % len(mats)]
        two_sided(m, mat, [q0, q1, mid], gap=0.004)


# ------------------------------------------------------------------------------------------------ kitchen
def pot_rail(B, x, y, z=0.0, yaw=0.0, zc=1.75, w=1.4, n=4, seed=0, solid=False):
    """[wall] A steel rail on two brackets with S-hooks and the kitchen's hanging things: saucepans and pans by their
    handles, a ladle, a colander (enamel colours by seed). (x, y) on the wall face, the rail 8 cm out."""
    p = kit._P(B, x, y, z, yaw, "pot_rail")
    p.kind = "wall"
    rnd = random.Random(seed * 7919 + int(x * 100) + int(y * 37))
    p.rod(STEEL, (-w / 2, -0.08, zc), (w / 2, -0.08, zc), 0.016, 4)
    for s in (-1, 1):
        p.box(STEEL, s * (w / 2 - 0.05) - 0.01, s * (w / 2 - 0.05) + 0.01, -0.09, 0.0, zc - 0.02, zc + 0.01, f="xXyZz")
    enamels = ("CT_PlasterRed", "CT_TileWhite", "CT_PlasterBlue", "CT_PlasterYellow", "CT_Aluminium")
    kinds = ["pan", "pot", "ladle", "colander", "pot", "pan"]
    rnd.shuffle(kinds)
    for k in range(n):
        u = -w / 2 + 0.18 + (w - 0.36) * k / max(1, n - 1)
        kind = kinds[k % len(kinds)]
        mat = enamels[rnd.randrange(len(enamels))]
        p.rod(STEEL, (u, -0.08, zc), (u, -0.08, zc - 0.07), 0.008, 3)          # the S-hook
        if kind == "ladle":
            p.rod("CT_Aluminium", (u, -0.08, zc - 0.07), (u, -0.08, zc - 0.42), 0.014, 3)
            p.lathe("CT_Aluminium", u, -0.11, [(0.0, zc - 0.52), (0.045, zc - 0.5), (0.05, zc - 0.44)], 6, top=False)
        elif kind == "pan":                   # frying pan hung by the handle: the disc stands vertical below
            p.rod(WOOD, (u, -0.08, zc - 0.07), (u, -0.08, zc - 0.3), 0.022, 4)
            r = 0.12 + 0.02 * rnd.random()
            zc_ = zc - 0.3 - r
            pts = [(u + r * math.cos(2 * math.pi * i / 10), -0.08, zc_ + r * math.sin(2 * math.pi * i / 10)) for i in range(10)]
            p.face("CT_ConcreteDark", pts)
            p.face("CT_ConcreteDark", [(q[0], q[1] - 0.003, q[2]) for q in pts][::-1])
        else:                                 # pot / colander hung by a loop: a short drum seen side-on
            r = 0.1 + 0.025 * rnd.random()
            h = 0.12 if kind == "pot" else 0.09
            z1 = zc - 0.09
            p.cyl(mat if kind == "pot" else "CT_TileWhite", u, -0.08 - r, z1 - h, z1, r, segs=8, top=False, bottom=True)
            p.rod(mat, (u, -0.08 - r, z1), (u, -0.08, zc - 0.07), 0.01, 3)
    return p.done()


def tea_towel(B, x, y, z, yaw=0.0, mat="CT_TileWhite", stripe="CT_PlasterRed", w=0.3, hang=0.36, solid=False):
    """[hung] A linen tea towel folded over an oven rail or a hook: (x, y, z) = the fold, the cloth falling `hang` m
    toward -z both sides, two red woven stripes near the hem."""
    p = kit._P(B, x, y, z, yaw, "tea_towel")
    p.kind = "hung"
    t = 0.006
    p.box(mat, -w / 2, w / 2, -t - 0.012, -0.012, -hang, 0.008, f="xXyYz")
    p.box(mat, -w / 2, w / 2, 0.012, 0.012 + t, -hang * 0.85, 0.008, f="xXyYz")
    p.box(mat, -w / 2, w / 2, -0.012 - t, 0.012 + t, 0.0, 0.012, f="Z")
    for zz in (-hang + 0.05, -hang + 0.09):
        p.box(stripe, -w / 2, w / 2, -t - 0.0135, -t - 0.012, zz, zz + 0.018, f="y")
    return p.done()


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


def utensil_jar(B, x, y, z, yaw=0.0, mat="CT_PlasterBlue", solid=False):
    """[prop] An enamel jar by the stove with wooden spoons and a whisk standing in it."""
    p = kit._P(B, x, y, z, yaw, "utensil_jar")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.05, 0.0), (0.055, 0.15)], 6, top=False, bottom=False)
    p.lathe("CT_ConcreteDark", 0, 0, [(0.05, 0.12), (0.0, 0.121)], 6, top=False)
    for k, (dx, dy, ln) in enumerate(((-0.02, 0.01, 0.32), (0.02, -0.01, 0.3), (0.0, 0.02, 0.27))):
        p.rod(WOODL if k < 2 else STEEL, (dx, dy, 0.1), (dx * 3, dy * 3, ln), 0.014, 3)
    return p.done()


def bucket(B, x, y, z=0.0, yaw=0.0, mat="CT_Aluminium", solid=False):
    """[prop] A galvanised pail with its wire handle."""
    p = kit._P(B, x, y, z, yaw, "bucket")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.12, 0.0), (0.15, 0.3)], 8, top=False, bottom=True)
    p.tube(STEEL, [(-0.15, 0, 0.29), (-0.1, 0, 0.42), (0.1, 0, 0.42), (0.15, 0, 0.29)], 0.008, 3)
    return p.done()


# ================================================================================================ care pieces (2026-12-22)
def runner(m, a, b, w=0.9, z=0.006, mat="CT_PlasterRed", border="CT_PlasterYellow", bw=0.07, worn="CT_PlasterPink",
           wear=0.5):
    """A long carpet runner lying on the floor from floor point a to b (any direction), w wide: a field, a border
    strip down both long edges (2 mm higher) and a paler worn lane in the middle where everyone walks (wear = its
    share of the width, 0: none). Straight into mesh m (no kit item): 6 tris."""
    L = math.dist(a, b)
    if L < 0.1:
        return
    ex, ey = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    nx, ny = -ey, ex

    def P(s, d, zz):
        return (a[0] + ex * s + nx * d, a[1] + ey * s + ny * d, zz)

    def strip(d0, d1, s0, s1, zz, mt):
        _ft(m, mt, [P(s0, d0, zz), P(s1, d0, zz), P(s1, d1, zz), P(s0, d1, zz)], (0, 0, 1))
    strip(-w / 2, w / 2, 0.0, L, z, mat)
    for sg in (-1, 1):
        d0, d1 = sorted((sg * (w / 2 - 0.03), sg * (w / 2 - 0.03 - bw)))
        strip(d0, d1, 0.03, L - 0.03, z + 0.002, border)
    if wear > 0 and worn:
        hw = w * wear / 2
        strip(-hw, hw, 0.25, L - 0.25, z + 0.002, worn)


def arc_runner(m, cx, cy, r, a0, a1, w=0.9, z=0.006, mat="CT_PlasterRed", border="CT_PlasterYellow", bw=0.07, n=None):
    """A runner following an arc (a round gallery): radius r about (cx, cy) from a0 to a1 degrees, a border strip on
    both edges. Straight into mesh m: ~3 quads a segment."""
    annulus(m, mat, cx, cy, r - w / 2, r + w / 2, a0, a1, z, n=n)
    annulus(m, border, cx, cy, r - w / 2 + 0.03, r - w / 2 + 0.03 + bw, a0 + 0.3, a1 - 0.3, z + 0.002, n=n)
    annulus(m, border, cx, cy, r + w / 2 - 0.03 - bw, r + w / 2 - 0.03, a0 + 0.3, a1 - 0.3, z + 0.002, n=n)


def dado(m, a, b, h=1.4, mat="CT_PlasterGreen", rail="CT_Wood", gaps=(), off=0.004, rail_d=0.025):
    """The polyclinic / school painted dado: a band of oil paint up to h on a wall face from floor point a to b (the
    room on the LEFT of a->b seen from above) with a slim wooden rail on its top edge; gaps = [(s0, s1)] metres along
    a->b left bare (doors). Straight into mesh m: 2 + 6 tris a run."""
    L = math.dist(a, b)
    if L < 0.1:
        return
    ex, ey = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    nx, ny = -ey, ex

    def P(s, d, zz):
        return (a[0] + ex * s + nx * d, a[1] + ey * s + ny * d, zz)
    runs, s = [], 0.0
    for g0, g1 in sorted(gaps):
        if g0 > s + 0.05:
            runs.append((s, min(g0, L)))
        s = max(s, g1)
    if s < L - 0.05:
        runs.append((s, L))
    nn = (nx, ny, 0.0)
    for s0, s1 in runs:
        _ft(m, mat, [P(s0, off, 0.0), P(s1, off, 0.0), P(s1, off, h), P(s0, off, h)], nn)
        _ft(m, rail, [P(s0, rail_d, h - 0.03), P(s1, rail_d, h - 0.03), P(s1, rail_d, h + 0.02), P(s0, rail_d, h + 0.02)], nn)
        _ft(m, rail, [P(s0, off, h + 0.02), P(s1, off, h + 0.02), P(s1, rail_d, h + 0.02), P(s0, rail_d, h + 0.02)], (0, 0, 1))
        _ft(m, rail, [P(s0, off, h - 0.03), P(s0, rail_d, h - 0.03), P(s0, rail_d, h + 0.02), P(s0, off, h + 0.02)], (-ex, -ey, 0))
        _ft(m, rail, [P(s1, off, h - 0.03), P(s1, rail_d, h - 0.03), P(s1, rail_d, h + 0.02), P(s1, off, h + 0.02)], (ex, ey, 0))


def timetable(B, x, y, z=0.0, yaw=0.0, zc=1.6, w=1.3, h=1.0, cols=6, rows=6, head="CT_PlasterRed", seed=0, solid=False):
    """[wall] The school's lesson timetable («Расписание уроков»): a varnished board, a red header strip with white
    blocks for the title, a grid of lesson cards in subject colours (cols days x rows lessons), a white day strip."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "timetable")
    p.kind = "wall"
    z0, z1 = zc - h / 2, zc + h / 2
    p.box(WOOD, -w / 2, w / 2, -0.025, 0.0, z0, z1, f="xXyZz")
    p.box(head, -w / 2 + 0.04, w / 2 - 0.04, -0.03, -0.025, z1 - 0.16, z1 - 0.04, f="y")
    for k in range(7):
        u = -w * 0.3 + w * 0.6 * k / 6
        p.face("CT_TileWhite", [(u - 0.03, -0.0315, z1 - 0.13), (u + 0.03, -0.0315, z1 - 0.13), (u + 0.03, -0.0315, z1 - 0.07),
                                (u - 0.03, -0.0315, z1 - 0.07)])
    p.box("CT_Paper", -w / 2 + 0.04, w / 2 - 0.04, -0.03, -0.025, z1 - 0.24, z1 - 0.18, f="y")
    subj = ("CT_PlasterBlue", "CT_PlasterYellow", "CT_PlasterGreen", "CT_PlasterPink", "CT_TileWhite", "CT_PlasterRed")
    gw = (w - 0.08) / cols
    gh = (h - 0.3) / rows
    for c in range(cols):
        for r in range(rows - (1 if c == cols - 1 else 0)):
            u0 = -w / 2 + 0.04 + gw * c + 0.012
            zt = z1 - 0.26 - gh * r - 0.01
            mt = subj[rnd.randrange(len(subj))]
            p.face(mt, [(u0, -0.031, zt - gh + 0.02), (u0 + gw - 0.024, -0.031, zt - gh + 0.02), (u0 + gw - 0.024, -0.031, zt),
                        (u0, -0.031, zt)])
    return p.done()


def kids_drawings(B, x, y, z=0.0, yaw=0.0, zc=1.5, n=4, gap=0.08, seed=0, tape="CT_PlasterYellow", solid=False):
    """[wall] Children's crayon drawings pinned up in a row (no atlas: drawn in flat colour): each a white sheet a
    little askew with a sun, a house with a red roof, a green strip of grass, sometimes a blue sea or a tree, a scrap of
    tape at the top corners. ~16 tris a sheet; (x, y) = the middle of the row on the wall."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "kids_drawings")
    p.kind = "wall"
    sw, sh = 0.3, 0.22
    L = n * sw + (n - 1) * gap
    for k in range(n):
        cx = -L / 2 + sw / 2 + k * (sw + gap)
        cz = zc + rnd.uniform(-0.04, 0.04)
        t = math.radians(rnd.uniform(-5, 5))

        def Q(a, b, yy, cx=cx, cz=cz, t=t):
            return (cx + a * math.cos(t) - b * math.sin(t), yy, cz + a * math.sin(t) + b * math.cos(t))

        def rect(a0, a1, b0, b1, yy, mt):
            _ft(p.m, mt, [Q(a0, b0, yy), Q(a1, b0, yy), Q(a1, b1, yy), Q(a0, b1, yy)], (0, -1, 0))
        rect(-sw / 2, sw / 2, -sh / 2, sh / 2, -0.004, "CT_Paper")
        rect(-sw / 2 + 0.01, sw / 2 - 0.01, -sh / 2 + 0.01, -sh / 2 + 0.05, -0.006,
             "CT_PlasterBlue" if (k + seed) % 3 == 1 else "CT_PlasterGreen")
        sx, sz = rnd.choice((-1, 1)) * 0.09, 0.055
        pts = [Q(sx + 0.035 * math.cos(2 * math.pi * j / 6), sz + 0.035 * math.sin(2 * math.pi * j / 6), -0.006) for j in range(6)]
        _ft(p.m, "CT_PlasterYellow", pts, (0, -1, 0))
        hx = -sx * 0.6
        if (k + seed) % 4 != 3:
            rect(hx - 0.045, hx + 0.045, -sh / 2 + 0.05, -0.005, -0.006, rnd.choice(("CT_PlasterPink", "CT_PlasterYellow", "CT_TileWhite")))
            _ft(p.m, "CT_PlasterRed", [Q(hx - 0.06, -0.005, -0.0065), Q(hx + 0.06, -0.005, -0.0065), Q(hx, 0.045, -0.0065)], (0, -1, 0))
        else:
            rect(hx - 0.008, hx + 0.008, -sh / 2 + 0.05, 0.02, -0.006, "CT_Wood")
            pts = [Q(hx + 0.04 * math.cos(2 * math.pi * j / 6), 0.04 + 0.04 * math.sin(2 * math.pi * j / 6), -0.0065) for j in range(6)]
            _ft(p.m, "CT_PlasterGreen", pts, (0, -1, 0))
        for sg in (-1, 1):
            rect(sg * sw / 2 - 0.025, sg * sw / 2 + 0.025, sh / 2 - 0.012, sh / 2 + 0.012, -0.007, tape)
    return p.done()


def kettle(B, x, y, z=0.0, yaw=0.0, mat="CT_SteelWhite", solid=False):
    """[prop] An enamel kettle with a black knob, a spout and a bent handle (the nurse's tea)."""
    p = kit._P(B, x, y, z, yaw, "kettle")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.08, 0.0), (0.095, 0.05), (0.085, 0.13), (0.045, 0.16)], 8, top=True)
    p.lathe("CT_ConcreteDark", 0, 0, [(0.02, 0.16), (0.015, 0.185), (0.0, 0.19)], 5, top=False)
    p.rod(mat, (0.07, 0.0, 0.05), (0.16, 0.0, 0.14), 0.025, 4)
    p.tube("CT_ConcreteDark", [(-0.05, 0.0, 0.15), (-0.03, 0.0, 0.24), (0.03, 0.0, 0.24), (0.05, 0.0, 0.15)], 0.016, 3)
    return p.done()


def sugar_tin(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed", solid=False):
    """[prop] A painted tin (sugar, tea) with a lid."""
    p = kit._P(B, x, y, z, yaw, "sugar_tin")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.05, 0.0), (0.05, 0.13)], 6, top=False)
    p.lathe("CT_Aluminium", 0, 0, [(0.053, 0.12), (0.053, 0.145), (0.0, 0.15)], 6, top=False)
    return p.done()


def white_coat(B, x, y, z=0.0, yaw=0.0, zc=1.75, mat="CT_TileWhite", hook=True, solid=False):
    """[wall] A doctor's white coat hung by its loop on a hook: (x, y) on the wall face, the coat 6 cm out, the hook
    at zc; shoulders, a flared hem at zc - 1.0, two sleeves hanging, a pocket and a stethoscope round the neck
    sometimes. ~50 tris."""
    p = kit._P(B, x, y, z, yaw, "white_coat")
    p.kind = "wall"
    if hook:
        p.box("CT_Brass", -0.015, 0.015, -0.05, 0.0, zc - 0.015, zc + 0.015)
    zs = zc - 0.08
    rings = [kit._ring_rect(-0.05, 0.05, -0.085, -0.035, zc - 0.02, 0.01),
             kit._ring_rect(-0.2, 0.2, -0.12, -0.02, zs - 0.06, 0.04),
             kit._ring_rect(-0.19, 0.19, -0.12, -0.02, zs - 0.45, 0.04),
             kit._ring_rect(-0.24, 0.24, -0.13, -0.015, zs - 0.95, 0.04)]
    p.loft(mat, rings, top=False, bottom=True)
    for s in (-1, 1):
        p.rod(mat, (s * 0.19, -0.07, zs - 0.08), (s * 0.23, -0.08, zs - 0.62), 0.075, 4)
    p.box("CT_Paper", 0.06, 0.16, -0.125, -0.12, zs - 0.5, zs - 0.38, f="y")
    p.box("CT_ConcreteDark", -0.004, 0.004, -0.123, -0.12, zs - 0.9, zs - 0.12, f="y")
    return p.done()


def satchels(B, pts, seed=0):
    """Pupils' satchels on the floor by desk legs / leaning on walls: pts = [(x, y, yaw)]; dress_kit's school_bag (a
    looks-only call: no things). Returns the kit items."""
    import dress_kit as dk
    out = []
    for k, (px, py, yw) in enumerate(pts):
        out.append(dk.school_bag(B, px, py, 0.0, yw, seed=seed + k))
    return out


def bed_lamp_stand(B, x, y, z, yaw=0.0, solid=False):
    """[prop] A low wooden stand (a book block) to lift a prop to a surface's height: x, y, z = where it stands,
    returns top. Not used for hover fixes: those go down to the surface."""
    p = kit._P(B, x, y, z, yaw, "stand_block")
    p.kind = "prop"
    p.box(WOOD, -0.1, 0.1, -0.08, 0.08, 0.0, 0.04)
    return p.done(top=0.04)


def skipping_ropes(B, x, y, z=0.0, yaw=0.0, zc=1.6, n=3, seed=0, solid=False):
    """[wall] Skipping ropes hung in loops on a wooden peg rail (wooden handles hanging below)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "skipping_ropes")
    p.kind = "wall"
    w = 0.22 * n + 0.1
    p.box(WOOD, -w / 2, w / 2, -0.03, 0.0, zc - 0.04, zc + 0.04, f="xXyZz")
    for k in range(n):
        u = -w / 2 + 0.16 + 0.22 * k
        p.rod(WOOD, (u, -0.03, zc), (u, -0.09, zc + 0.02), 0.02, 4)
        mt = ("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterYellow")[(k + seed) % 3]
        L = rnd.uniform(0.45, 0.6)
        p.tube(mt, [(u - 0.02, -0.07, zc + 0.01), (u - 0.06, -0.07, zc - L), (u + 0.06, -0.075, zc - L - 0.02),
                    (u + 0.02, -0.07, zc + 0.01)], 0.012, 3)
        for s in (-1, 1):
            p.cyl(WOODL, u + s * 0.06, -0.07, zc - L - 0.16, zc - L, 0.015, segs=4)
    return p.done()


def cone_stack(B, x, y, z=0.0, yaw=0.0, n=4, mat="CT_PlasterRed", solid=False):
    """Plastic training cones stacked n high in a corner of the gym."""
    p = kit._P(B, x, y, z, yaw, "cone_stack")
    p.box(mat, -0.13, 0.13, -0.13, 0.13, 0.0, 0.02, f="xXyYZ")
    for k in range(n):
        p.lathe(mat, 0, 0, [(0.1, 0.02 + 0.04 * k), (0.02, 0.3 + 0.04 * k)], 6, top=True)
    return p.done(footprint=(-0.13, 0.13, -0.13, 0.13))


def _coat_body(p, mat, xa, top, L, f=1.0):
    """A cheap coat hung from a hook at (xa, -0.06, top): a 6-sided body lofted through three rings (rounded
    shoulders, chest, a wider hem), two 4-sided sleeves. ~60 tris."""
    hem = top - L

    yo = -0.075                         # the coat's back clears the board (its face at y -0.025) and the wall

    def ring(z, w, d0, d1):
        return [(xa + w, yo + d1 * 0.5, z), (xa + w * 0.6, yo + d1, z), (xa - w * 0.6, yo + d1, z), (xa - w, yo + d1 * 0.5, z),
                (xa - w * 0.7, yo + d0, z), (xa + w * 0.7, yo + d0, z)]
    p.loft(mat, [ring(hem, 0.22 * f, -0.19 * f, 0.04), ring(top - 0.22, 0.19 * f, -0.15 * f, 0.03),
                 ring(top - 0.04, 0.13 * f, -0.1 * f, 0.0), ring(top + 0.02, 0.05, -0.08, -0.03)], top=True, bottom=True)
    for s in (-1, 1):
        p.rod(mat, (xa + s * 0.16 * f, yo - 0.06, top - 0.08), (xa + s * 0.2 * f, yo - 0.08, top - 0.6), 0.08 * f, 4)


def coat_board(B, x, y, z=0.0, yaw=0.0, w=1.0, coats=("CT_PlasterGrey", None, "CT_Leather"), zt=1.7, scarf=None,
               hat=None, seed=0, kid=False, solid=False):
    """[wall] A plank of coat hooks (a waiting room's or a classroom's): brass hooks every w / len(coats), a coat on
    each hook whose entry is a material (None: the hook stays empty), a scarf hung on the board (scarf = a material)
    and a cap on the last free hook (hat = a material); kid=True: pupils' coats (shorter, narrower). Cheaper than
    dress_kit.wall_hooks (~70 tris a coat)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "coat_board")
    p.kind = "wall"
    hw = w / 2
    p.bev(WOOD, -hw, hw, -0.025, 0.0, zt - 0.07, zt + 0.07, 0.008)
    n = len(coats)
    free = []
    for k, mt in enumerate(coats):
        u = -hw + w * (k + 0.5) / n
        p.rod(BRASS, (u, -0.025, zt - 0.02), (u, -0.08, zt + 0.0), 0.016, 4)
        if mt:
            if kid:                                   # a pupil's coat: shorter and narrower
                _coat_body(p, mt, u + rnd.uniform(-0.01, 0.01), zt - 0.04, rnd.uniform(0.55, 0.7), f=rnd.uniform(0.7, 0.8))
            else:
                _coat_body(p, mt, u + rnd.uniform(-0.01, 0.01), zt - 0.04, rnd.uniform(0.85, 1.05), f=rnd.uniform(0.92, 1.05))
        else:
            free.append(u)
    if scarf and free:
        u = free.pop(0)
        p.box(scarf, u - 0.05, u + 0.05, -0.07, -0.04, zt - 0.62, zt - 0.02)
        p.box(scarf, u - 0.04, u + 0.06, -0.1, -0.07, zt - 0.5, zt - 0.02)
    if hat and free:
        u = free.pop(0)
        p.lathe(hat, u, -0.1, [(0.0, zt - 0.06), (0.1, zt - 0.05), (0.1, zt + 0.06), (0.0, zt + 0.1)], 6, top=False)
    return p.done()


def dado_auto(B, m, a, b, h=1.4, mat="CT_PlasterGreen", rail="CT_Wood", gaps=(), off=0.004, pad=0.04):
    """dado() along a wall, its rail stopped where a wall piece of the kit (a poster, a board, a cabinet's back) or a
    window hole crosses the rail's height: gaps found from B.kit_items lying on the line a->b (within 0.12 m) plus the
    given ones; under a gap the paint band itself still runs."""
    L = math.dist(a, b)
    ex, ey = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    nx, ny = -ey, ex
    g = list(gaps)
    for it in getattr(B, "kit_items", []):
        if it["kind"] not in ("wall", "floor") or not (it["z0"] < h + 0.03 and it["z1"] > h - 0.04):
            continue
        ss, dd = [], []
        for (px, py) in it["foot"]:
            ss.append((px - a[0]) * ex + (py - a[1]) * ey)
            dd.append((px - a[0]) * nx + (py - a[1]) * ny)
        if min(dd) > 0.12 or max(dd) < -0.05 or max(ss) < 0 or min(ss) > L:
            continue
        g.append((min(ss) - pad, max(ss) + pad))
    # merge
    g.sort()
    merged = []
    for g0, g1 in g:
        if merged and g0 <= merged[-1][1]:
            merged[-1] = (merged[-1][0], max(merged[-1][1], g1))
        else:
            merged.append((g0, g1))
    # paint band: everywhere except explicit gaps; rail: also stops at the pieces
    dado(m, a, b, h=h, mat=mat, rail=rail, gaps=merged, off=off)
    expl = sorted(gaps)
    runs, s = [], 0.0
    for g0, g1 in expl:
        if g0 > s + 0.05:
            runs.append((s, min(g0, L)))
        s = max(s, g1)
    if s < L - 0.05:
        runs.append((s, L))
    for s0, s1 in runs:                              # the band where the rail stopped (pieces only)
        for g0, g1 in merged:
            if (g0, g1) in expl:
                continue
            c0, c1 = max(s0, g0), min(s1, g1)
            if c1 - c0 > 0.02:
                P0 = (a[0] + ex * c0, a[1] + ey * c0)
                P1 = (a[0] + ex * c1, a[1] + ey * c1)
                _ft(m, mat, [(P0[0] + nx * off, P0[1] + ny * off, 0.0), (P1[0] + nx * off, P1[1] + ny * off, 0.0),
                             (P1[0] + nx * off, P1[1] + ny * off, h), (P0[0] + nx * off, P0[1] + ny * off, h)], (nx, ny, 0.0))


def route_map(B, x, y, z=0.0, yaw=0.0, zc=1.6, w=1.0, h=0.7, seed=0, frame=WOOD, solid=False):
    """[wall] The sanatorium's map of the health walks («терренкур»): a framed board, green land, a blue sea along the
    bottom, the pale beach between, pine copses as dark dots, three walking routes as dashed lines in red, yellow and
    blue climbing from the building (a white square) to the look-out, with a stop dot at every 500 m and a white legend
    strip with the three colour keys. ~90 tris, flat colour (no atlas)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "route_map")
    p.kind = "wall"
    z0, z1 = zc - h / 2, zc + h / 2
    p.box(frame, -w / 2 - 0.04, w / 2 + 0.04, -0.03, 0.0, z0 - 0.04, z1 + 0.04, f="xXyZz")

    def fr(a0, a1, b0, b1, yy, mt):
        _ft(p.m, mt, [(a0, yy, b0), (a1, yy, b0), (a1, yy, b1), (a0, yy, b1)], (0, -1, 0))
    fr(-w / 2, w / 2, z0, z1, -0.031, "CT_PlasterGreen")
    fr(-w / 2, w / 2, z0, z0 + h * 0.2, -0.033, "CT_PlasterBlue")
    fr(-w / 2, w / 2, z0 + h * 0.2, z0 + h * 0.27, -0.033, "CT_PlasterYellow")
    fr(-w / 2 + 0.03, -w / 2 + 0.3, z1 - 0.12, z1 - 0.03, -0.034, "CT_TileWhite")          # legend
    for k, mt in enumerate(("CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterBlue")):
        fr(-w / 2 + 0.05 + 0.08 * k, -w / 2 + 0.1 + 0.08 * k, z1 - 0.09, z1 - 0.06, -0.035, mt)
    for k in range(9):                                                                     # pine copses
        cx, cz = rnd.uniform(-w / 2 + 0.08, w / 2 - 0.08), rnd.uniform(z0 + h * 0.35, z1 - 0.15)
        pts = [(cx + 0.025 * math.cos(2 * math.pi * j / 5), -0.034, cz + 0.025 * math.sin(2 * math.pi * j / 5)) for j in range(5)]
        _ft(p.m, "CT_Leaf", pts, (0, -1, 0))
    bx, bz = -w * 0.3, z0 + h * 0.33
    fr(bx - 0.03, bx + 0.03, bz - 0.03, bz + 0.03, -0.036, "CT_TileWhite")                  # the sanatorium
    for r, mt in enumerate(("CT_PlasterRed", "CT_PlasterYellow", "CT_SteelRed")):
        ex_, ez_ = w * (0.1 + 0.15 * r), z1 - 0.1 - 0.12 * r
        pts = [(bx, bz)]
        n = 6 + 2 * r
        for k in range(1, n + 1):
            t = k / n
            pts.append((bx + (ex_ - bx) * t + 0.04 * math.sin(t * 7 + r), bz + (ez_ - bz) * t + 0.03 * math.cos(t * 5 + r)))
        for k in range(len(pts) - 1):
            if k % 2:
                continue
            (ax_, az_), (cx_, cz_) = pts[k], pts[k + 1]
            dx, dz = cx_ - ax_, cz_ - az_
            L = math.hypot(dx, dz) or 1.0
            nx_, nz_ = -dz / L * 0.006, dx / L * 0.006
            _ft(p.m, mt, [(ax_ - nx_, -0.037, az_ - nz_), (cx_ - nx_, -0.037, cz_ - nz_), (cx_ + nx_, -0.037, cz_ + nz_),
                          (ax_ + nx_, -0.037, az_ + nz_)], (0, -1, 0))
        ex2, ez2 = pts[-1]
        fr(ex2 - 0.012, ex2 + 0.012, ez2 - 0.012, ez2 + 0.012, -0.038, mt)
    return p.done()


def glass_lid(B, x, y, z, yaw=0.0, w=0.9, d=0.45, solid=False):
    """[prop] A loose glass top laid on an open vitrine's frame (props stand on it): a 6 mm pane at z (the frame's top)."""
    p = kit._P(B, x, y, z, yaw, "glass_lid")
    p.kind = "flat"
    p.box("CT_Glass", -w / 2, w / 2, -d / 2, d / 2, 0.0, 0.006, f="xXyYZz")
    return p.done(top=0.006)


def towel_basket(B, x, y, z=0.0, yaw=0.0, mat="CT_WoodLight", solid=False):
    """A wicker laundry basket with rolled and folded towels heaped in it."""
    p = kit._P(B, x, y, z, yaw, "towel_basket")
    p.loft(mat, [kit._ring_rect(-0.22, 0.22, -0.16, 0.16, 0.0, 0.05), kit._ring_rect(-0.26, 0.26, -0.19, 0.19, 0.4, 0.06)],
           top=False, bottom=False)
    p.box(mat, -0.22, 0.22, -0.16, 0.16, 0.0, 0.01, f="Z")
    for k, (u, v, mt) in enumerate(((-0.1, -0.05, "CT_TileWhite"), (0.08, 0.04, "CT_PlasterBlue"), (0.0, -0.02, "CT_TileWhite"))):
        p.rod(mt, (u - 0.12, v, 0.38 + 0.03 * k), (u + 0.12, v + 0.02, 0.4 + 0.03 * k), 0.09, 6)
    return p.done(footprint=(-0.26, 0.26, -0.19, 0.19))


# ================================================================================================ leap pass (round 3)
# Trailer-level pieces for the sanatorium's salon and dining hall and the clinic's hall: curved parquet, atlas lino,
# ceiling bands and roses, the fabric lampshade, swagged pelmets, a sideboard, framed seaside photos, a standard lamp,
# toys. Some copied from the flats' leap kit (_homes2kit, another branch) so the branches merge independently.

def _quad_uv(m, pts, uvs, want):
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    nn = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    if nn[0] * want[0] + nn[1] * want[1] + nn[2] * want[2] < 0:
        pts, uvs = pts[::-1], uvs[::-1]
    m.face(kit.ATLAS_SLOT, list(pts), list(uvs))


def parquet_sector(m, cx, cy, r0, r1, a0, a1, z, plank=0.84, pw=0.14, mats=(WOOD, WOOD, WOODL, WOOD, WOODL),
                   border=WOOD, bw=0.16, seed=0):
    """A board parquet laid in rings round (cx, cy) over the ring sector r0..r1, a0..a1 (degrees): rings of planks pw
    wide, each ring's joints staggered, a random mix of the two woods; a frieze of long dark boards (bw) round it.
    Top faces only, 2 tris a plank (the planks of a ring are cut at the sector's ends)."""
    rnd = random.Random(seed)
    up = (0.0, 0.0, 1.0)

    def P(r, a, zz=z):
        t = math.radians(a)
        return (cx + r * math.cos(t), cy + r * math.sin(t), zz)
    ri0, ri1 = r0 + bw, r1 - bw
    r = ri0
    k = 0
    while r < ri1 - 1e-3:
        rb = min(ri1, r + pw)
        rm = (r + rb) / 2
        da = math.degrees(plank / rm)
        e0 = a0 + math.degrees(bw / rm)
        e1 = a1 - math.degrees(bw / rm)
        s = e0 - da * ((k * 0.37) % 1.0)
        while s < e1 - 1e-3:
            sa, sb = max(s, e0), min(s + da, e1)
            if sb - sa > 1e-3:
                _ft(m, rnd.choice(mats), [P(r, sa), P(rb, sa), P(rb, sb), P(r, sb)], up)
            s += da
        r = rb
        k += 1
    n = max(2, int(abs(a1 - a0) / 3.0))
    zb = z + 0.001
    for (q0, q1) in ((r0, ri0), (ri1, r1)):
        for i in range(n):
            t0 = a0 + (a1 - a0) * i / n
            t1 = a0 + (a1 - a0) * (i + 1) / n
            _ft(m, border, [P(q0, t0, zb), P(q1, t0, zb), P(q1, t1, zb), P(q0, t1, zb)], up)
    for (q0, q1, rr) in ((a0, a0 + math.degrees(bw / ((ri0 + ri1) / 2)), None), (a1 - math.degrees(bw / ((ri0 + ri1) / 2)), a1, None)):
        _ft(m, border, [P(ri0, q0, zb), P(ri1, q0, zb), P(ri1, q1, zb), P(ri0, q1, zb)], up)


def ring_band(m, cx, cy, r0, r1, a0, a1, z, mat, down=True, n=None):
    """A flat ring-sector band at z facing down (a painted ceiling band) or up."""
    n = n or max(2, int(abs(a1 - a0) / 4.0))
    want = (0.0, 0.0, -1.0 if down else 1.0)
    for i in range(n):
        t0 = math.radians(a0 + (a1 - a0) * i / n)
        t1 = math.radians(a0 + (a1 - a0) * (i + 1) / n)
        _ft(m, mat, [(cx + r0 * math.cos(t0), cy + r0 * math.sin(t0), z), (cx + r1 * math.cos(t0), cy + r1 * math.sin(t0), z),
                     (cx + r1 * math.cos(t1), cy + r1 * math.sin(t1), z), (cx + r0 * math.cos(t1), cy + r0 * math.sin(t1), z)], want)


def atlas_floor(m, x0, x1, y0, y1, z, cell="tile_7", tile=1.2):
    """A patterned linoleum over the axis rectangle at z: the atlas cell repeated every `tile` m (cut at the edges)."""
    cu0, cv0, cu1, cv1 = kit._uvrect(cell)
    x = x0
    while x < x1 - 1e-4:
        xb = min(x1, x + tile)
        y = y0
        while y < y1 - 1e-4:
            yb = min(y1, y + tile)
            fa, fb = 0.0, (xb - x) / tile
            ga, gb = 0.0, (yb - y) / tile
            pts = [(x, y, z), (xb, y, z), (xb, yb, z), (x, yb, z)]
            uvs = [(cu0 + (cu1 - cu0) * fa, cv0 + (cv1 - cv0) * ga), (cu0 + (cu1 - cu0) * fb, cv0 + (cv1 - cv0) * ga),
                   (cu0 + (cu1 - cu0) * fb, cv0 + (cv1 - cv0) * gb), (cu0 + (cu1 - cu0) * fa, cv0 + (cv1 - cv0) * gb)]
            _quad_uv(m, pts, uvs, (0.0, 0.0, 1.0))
            y = yb
        x = xb


def ceiling_rose(B, x, y, ceiling, r=0.24, mat="CT_Paper"):
    """[ceiling] A moulded plaster rose round a lamp's hook: stepped rings and a bead."""
    p = kit._P(B, x, y, ceiling, 0.0, "ceiling_rose")
    p.kind = "ceiling"
    p.lathe(mat, 0, 0, [(r, -0.004), (r * 0.98, -0.014), (r * 0.8, -0.02), (r * 0.72, -0.032), (r * 0.45, -0.036),
                        (r * 0.3, -0.05), (0.0, -0.055)], 12, top=False)
    return p.done()


def ceiling_medallion(B, x, y, ceiling, r=1.1, mat="CT_Paper", ring_mat="CT_PlasterYellow"):
    """[ceiling] A big moulded medallion over a salon's middle: a coloured ring band, a petal rosette of 12 leaves
    and a stepped boss (decor, ~120 tris)."""
    p = kit._P(B, x, y, ceiling, 0.0, "ceiling_medallion")
    p.kind = "ceiling"
    n = 24
    zz = -0.006
    for i in range(n):
        a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        _ft(p, ring_mat, [(r * math.cos(a0), r * math.sin(a0), zz), (r * 0.9 * math.cos(a0), r * 0.9 * math.sin(a0), zz),
                          (r * 0.9 * math.cos(a1), r * 0.9 * math.sin(a1), zz), (r * math.cos(a1), r * math.sin(a1), zz)], (0, 0, -1))
    for i in range(12):
        a = 2 * math.pi * i / 12
        ca, sa = math.cos(a), math.sin(a)
        rr0, rr1, wd = r * 0.32, r * 0.78, r * 0.13
        tip = (rr1 * ca, rr1 * sa, -0.01)
        base = (rr0 * ca, rr0 * sa, -0.03)
        mid1 = ((rr0 + rr1) / 2 * ca - wd * sa, (rr0 + rr1) / 2 * sa + wd * ca, -0.02)
        mid2 = ((rr0 + rr1) / 2 * ca + wd * sa, (rr0 + rr1) / 2 * sa - wd * ca, -0.02)
        _ft(p, mat, [base, mid1, tip, mid2], (0, 0, -1))
    p.lathe(mat, 0, 0, [(r * 0.36, -0.005), (r * 0.33, -0.03), (r * 0.22, -0.05), (r * 0.12, -0.075), (0.0, -0.08)], 12, top=False)
    return p.done()


def abazhur(B, x, y, ceiling, drop=1.05, mat="CT_PlasterRed", fringe="CT_PlasterYellow", r=0.36, light=False, lumens=420,
            colour="#FFC48A", radius=5.0, kind="public", rose=True, rose_mat="CT_Paper"):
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
        ceiling_rose(B, x, y, ceiling, mat=rose_mat)
    if light:
        B.lamp((x, y, ceiling - drop + 0.12), lumens=lumens, colour=colour, kind=kind, radius=radius, fixture=False)
    return out


def pelmet(B, x, y, z=0.0, yaw=0.0, w=3.2, zt=3.95, mat="CT_PlasterRed", trim="CT_PlasterYellow", swags=3, drop=0.38,
           solid=False):
    """[wall] A swagged pelmet over a window («ламбрекен»): a flat valance board and `swags` fabric festoons sagging
    under it, a fringe line along each swag's hem, tails falling at both ends. (x, y) on the wall, w across."""
    p = kit._P(B, x, y, z, yaw, "pelmet")
    p.kind = "wall"
    hw = w / 2
    p.box(mat, -hw - 0.05, hw + 0.05, -0.16, -0.12, zt - 0.16, zt, f="yYzZxX")
    sw = w / swags
    n = 6
    for s in range(swags):
        u0 = -hw + s * sw
        top = [(u0 + sw * i / n, -0.17, zt - 0.14) for i in range(n + 1)]
        bot = [(u0 + sw * i / n, -0.2 - 0.05 * math.sin(math.pi * i / n), zt - 0.14 - drop * math.sin(math.pi * i / n) ** 1.2 - 0.03)
               for i in range(n + 1)]
        hem = [(q[0], q[1] - 0.004, q[2] + 0.045) for q in bot]
        for i in range(n):
            _ft(p, mat, [top[i], top[i + 1], bot[i + 1], bot[i]], (0, -1, 0))
            _ft(p, trim, [hem[i], hem[i + 1], (bot[i + 1][0], bot[i + 1][1] - 0.004, bot[i + 1][2]),
                          (bot[i][0], bot[i][1] - 0.004, bot[i][2])], (0, -1, 0))
    for sgn in (-1, 1):
        u = sgn * (hw + 0.02)
        uu = u - sgn * 0.24
        _ft(p, mat, [(u, -0.175, zt - 0.14), (uu, -0.175, zt - 0.14), (uu + sgn * 0.08, -0.19, zt - 0.14 - drop * 1.9),
                     (u, -0.19, zt - 0.14 - drop * 2.3)], (0, -1, 0))
    return p.done()


def sideboard(B, x, y, z=0.0, yaw=0.0, w=1.6, d=0.45, h=0.9, mat=WOOD, panel=WOODL, legs=True, seed=0, solid=True):
    """[wall] A sideboard («буфет»): drawers over two-door cupboards, panels proud of the carcass, brass pulls,
    tapered legs. (x, y) = the middle of its back at the wall. Returns top for props."""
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


def photo_frames(B, x, y, z=0.0, yaw=0.0, zc=1.7, cells=("travel_0",), w=1.4, frame=WOOD, mat="CT_TileWhite", seed=0,
                 solid=False):
    """[wall] A hung gallery of framed seaside photos / posters (atlas cells, each once), salon style: a lower row and
    an upper row staggered within w, each in a frame with a pale mount."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "photo_frames")
    p.kind = "wall"
    n = len(cells)
    top = (n + 1) // 2
    for k, cn in enumerate(cells):
        row = 0 if k < top else 1
        cnt = top if row == 0 else n - top
        j = k if row == 0 else k - top
        u = -w / 2 + w * (j + 0.5) / cnt + (0.0 if row == 0 else rnd.uniform(-0.05, 0.05))
        u0_, v0_, u1_, v1_ = kit._uvrect(cn)
        asp = (v1_ - v0_) / max(1e-6, (u1_ - u0_))
        fw = min(w / cnt - 0.1, 0.42 if asp > 1.1 else 0.5)
        fh = fw * asp
        zz = zc + (fh / 2 + 0.06 if row == 0 else -fh / 2 - 0.06)
        f, mm = 0.03, 0.035
        p.box(frame, u - fw / 2 - f - mm, u + fw / 2 + f + mm, -0.022, 0.0, zz - fh / 2 - f - mm, zz + fh / 2 + f + mm, f="xXyzZ")
        p.box(mat, u - fw / 2 - mm, u + fw / 2 + mm, -0.025, -0.022, zz - fh / 2 - mm, zz + fh / 2 + mm, f="y")
        p.card_front(cn, u - fw / 2, u + fw / 2, zz - fh / 2, zz + fh / 2, -0.027)
    return p.done()


def standard_lamp(B, x, y, z=0.0, yaw=0.0, shade="CT_PlasterYellow", fringe="CT_PlasterRed", h=1.65, light=False,
                  lumens=380, colour="#FFC890", radius=4.5, solid=False):
    """A tall salon standard lamp («торшер»): a tripod foot, a brass stem, a wide pleated fabric shade with a fringe,
    a small round side tray halfway up. light=True: a real warm lamp in the shade (the budget!)."""
    p = kit._P(B, x, y, z, yaw, "standard_lamp")
    for k in range(3):
        a = 2 * math.pi * k / 3
        p.rod(WOOD, (0, 0, 0.32), (0.24 * math.cos(a), 0.24 * math.sin(a), 0.0), 0.022, 4)
    p.rod(BRASS, (0, 0, 0.3), (0, 0, h - 0.25), 0.024, 6)
    p.cyl(WOOD, 0, 0, 0.78, 0.8, 0.17, 10)
    n = 12
    prof_o = [(0.34, h - 0.34), (0.2, h + 0.02)]
    for i in range(n):
        a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        rr = 1.0 if i % 2 == 0 else 0.94
        q = [(prof_o[0][0] * math.cos(a0), prof_o[0][0] * math.sin(a0), prof_o[0][1]),
             (prof_o[0][0] * rr * math.cos(a1), prof_o[0][0] * rr * math.sin(a1), prof_o[0][1]),
             (prof_o[1][0] * rr * math.cos(a1), prof_o[1][0] * rr * math.sin(a1), prof_o[1][1]),
             (prof_o[1][0] * math.cos(a0), prof_o[1][0] * math.sin(a0), prof_o[1][1])]
        two_sided(p, shade, q[::-1])
    p.lathe("CT_Opal", 0, 0, [(0.31, h - 0.335), (0.0, h - 0.33)], 10, top=False)
    p.lathe(fringe, 0, 0, [(0.35, h - 0.34), (0.355, h - 0.42)], 12, top=False)
    out = p.done(solid=solid, top=h, footprint=(-0.25, 0.25, -0.25, 0.25))
    if light:
        B.lamp(p.w(0, 0, h - 0.2), lumens=lumens, colour=colour, kind="public", radius=radius, fixture=False)
    return out


def side_table(B, x, y, z=0.0, yaw=0.0, r=0.24, h=0.56, mat=WOOD, solid=False):
    """A small round wooden side table on a pedestal (between armchairs)."""
    p = kit._P(B, x, y, z, yaw, "side_table")
    p.cyl(mat, 0, 0, h - 0.03, h, r, 12)
    p.rod(mat, (0, 0, 0.04), (0, 0, h - 0.03), 0.035, 6)
    for k in range(3):
        a = 2 * math.pi * k / 3 + 0.5
        p.rod(mat, (0, 0, 0.08), (0.2 * math.cos(a), 0.2 * math.sin(a), 0.0), 0.022, 4)
    return p.done(top=h, footprint=(-r, r, -r, r))


def cushion_pair(B, x, y, z, yaw=0.0, gap=0.9, mats=("CT_PlasterYellow", "CT_PlasterBlue"), solid=False):
    """[prop] Two square cushions leaning on a sofa's back at its two ends."""
    p = kit._P(B, x, y, z, yaw, "cushions")
    p.kind = "prop"
    for k, s in enumerate((-1, 1)):
        u = s * gap / 2
        p.hexa(mats[k % len(mats)], [(u - 0.2, -0.13, 0.0), (u + 0.2, -0.13, 0.0), (u + 0.2, 0.0, 0.0), (u - 0.2, 0.0, 0.0)],
               [(u - 0.19, 0.0, 0.36), (u + 0.19, 0.0, 0.36), (u + 0.19, 0.1, 0.36), (u - 0.19, 0.1, 0.36)])
    return p.done()


def throw(B, x, y, z, yaw=0.0, w=0.6, d=0.45, drop=0.22, mat="CT_PlasterRed", stripe="CT_PlasterYellow", solid=False):
    """[prop] A folded woollen blanket over a chair's arm or a sofa's end, falling `drop` on both sides along x."""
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


def teddy(B, x, y, z=0.0, yaw=0.0, mat="CT_Wood", solid=False):
    """[prop] A sitting teddy bear (0.28 m)."""
    p = kit._P(B, x, y, z, yaw, "teddy")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.0, 0.0), (0.075, 0.03), (0.08, 0.1), (0.055, 0.16), (0.0, 0.17)], 6, top=False)
    p.lathe(mat, 0, -0.01, [(0.0, 0.16), (0.06, 0.19), (0.06, 0.24), (0.0, 0.28)], 6, top=False)
    p.lathe("CT_PlasterYellow", 0, -0.065, [(0.0, 0.195), (0.025, 0.205), (0.0, 0.225)], 4, top=False)
    for s in (-1, 1):
        p.lathe(mat, s * 0.045, -0.005, [(0.0, 0.25), (0.022, 0.265), (0.0, 0.29)], 4, top=False)
        p.rod(mat, (s * 0.045, -0.02, 0.03), (s * 0.055, -0.14, 0.03), 0.05, 4, caps=True)
        p.rod(mat, (s * 0.07, -0.01, 0.13), (s * 0.09, -0.07, 0.07), 0.04, 4, caps=True)
    return p.done(footprint=(-0.09, 0.09, -0.17, 0.08))


def ball(B, x, y, z=0.0, yaw=0.0, r=0.1, mats=("CT_PlasterRed", "CT_PlasterBlue"), solid=False):
    """[prop] A child's rubber ball, two-coloured halves."""
    p = kit._P(B, x, y, z, yaw, "ball")
    p.kind = "prop"
    p.lathe(mats[0], 0, 0, [(0.0, 0.0), (r * 0.7, r * 0.3), (r, r)], 8, top=False)
    p.lathe(mats[1], 0, 0, [(r, r), (r * 0.7, r * 1.7), (0.0, 2 * r)], 8, top=False)
    return p.done()


def toy_blocks(B, x, y, z=0.0, yaw=0.0, n=7, seed=0, solid=False):
    """[prop] Wooden building blocks: a little tower and a few scattered."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "toy_blocks")
    p.kind = "prop"
    cols = ("CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterBlue", "CT_PlasterGreen", "CT_WoodLight")
    s = 0.06
    for k in range(n):
        if k < 3:
            u, v, h = 0.0, 0.0, k * s
        else:
            u, v, h = rnd.uniform(-0.2, 0.2), rnd.uniform(-0.15, 0.15), 0.0
        a = math.radians(rnd.uniform(0, 40))
        ca, sa = math.cos(a), math.sin(a)
        ring = lambda hh: [(u + dx * ca - dy * sa, v + dx * sa + dy * ca, hh) for dx, dy in ((-s / 2, -s / 2), (s / 2, -s / 2), (s / 2, s / 2), (-s / 2, s / 2))]
        p.loft(cols[k % len(cols)], [ring(h), ring(h + s)], top=True)
    return p.done()


def rocking_horse(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed", solid=False):
    """A child's wooden rocking horse (0.8 m long) on two curved rockers, facing -y."""
    p = kit._P(B, x, y, z, yaw, "rocking_horse")
    for s in (-0.14, 0.14):
        pts = [(s, -0.4 + 0.8 * k / 8, 0.06 * ((k - 4) / 4.0) ** 2 + 0.01) for k in range(9)]
        p.tube(WOODL, pts, 0.03, 4)
        p.rod(WOODL, (s, -0.18, 0.02), (s * 0.5, -0.12, 0.36), 0.03, 4)
        p.rod(WOODL, (s, 0.2, 0.02), (s * 0.5, 0.14, 0.36), 0.03, 4)
    p.bev(mat, -0.08, 0.08, -0.2, 0.22, 0.34, 0.5, 0.02, 0.02)
    p.rod(mat, (0.0, -0.18, 0.46), (0.0, -0.3, 0.68), 0.08, 4)
    p.bev(mat, -0.05, 0.05, -0.42, -0.24, 0.64, 0.74, 0.015, 0.01)
    p.box("CT_ConcreteDark", -0.015, 0.015, -0.32, -0.12, 0.66, 0.78, f="xXyYZ")
    p.box("CT_PlasterYellow", -0.09, 0.09, -0.06, 0.08, 0.5, 0.52, f="xXyYZ")
    p.rod("CT_ConcreteDark", (0.0, 0.22, 0.47), (0.0, 0.32, 0.3), 0.035, 4)
    p.rod(BRASS, (-0.12, -0.26, 0.64), (0.12, -0.26, 0.64), 0.015, 4)
    return p.done()


def mobile(B, x, y, ceiling, drop=0.9, seed=0, mats=("CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterBlue", "CT_PlasterGreen")):
    """[ceiling] A child's hanging mobile: a cross of two wire arms on a string, little birds / stars dangling."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, ceiling, 0.0, "mobile")
    p.kind = "ceiling"
    zb = -drop
    p.rod(STEEL, (0, 0, 0.0), (0, 0, zb), 0.004, 3)
    for a in (0.0, 90.0):
        t = math.radians(a + rnd.uniform(-10, 10))
        p.rod(STEEL, (-0.3 * math.cos(t), -0.3 * math.sin(t), zb), (0.3 * math.cos(t), 0.3 * math.sin(t), zb), 0.004, 3)
        for k, s in enumerate((-1, 1)):
            ex, ey = s * 0.3 * math.cos(t), s * 0.3 * math.sin(t)
            hz = zb - rnd.uniform(0.12, 0.3)
            p.rod(STEEL, (ex, ey, zb), (ex, ey, hz + 0.05), 0.003, 3)
            mat = mats[(k + int(a / 90) * 2) % len(mats)]
            two_sided(p, mat, [(ex - 0.07, ey, hz), (ex + 0.07, ey, hz + 0.02), (ex + 0.02, ey, hz + 0.08)])
    return p.done(pin=(-0.35, 0.35, -0.35, 0.35, zb - 0.35, 0.0))


def table_topper(B, x, y, z, yaw=0.0, s=0.7, cell="fabric_4", solid=False):
    """[prop] A square checked cloth laid corner-wise over a white tablecloth (an atlas fabric cell), 2 mm proud."""
    p = kit._P(B, x, y, z, yaw, "table_topper")
    p.kind = "prop"
    h = s / 2
    p.card_top(cell, -h, h, -h, h, 0.002)
    return p.done(top=0.002)
