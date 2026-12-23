"""Small private pieces of the culture interiors (workers_club, cog_club, capsule_library, culture_block,
shell_chapel_hall), on top of interior_kit's piece builder (kit._P: (x, y) = middle of the footprint on the floor z,
yaw 0 faces -y; [wall] pieces: (x, y) on the wall face, the body standing out toward the facing; props take z = the top
of the surface they stand on). Cheap on purpose (each piece counts its triangles); none is solid unless it says so.
Only existing CT_* materials and atlas cells; the information cells (paper_*, news_*, notice_*, label_*, board_*,
mag_*) may repeat, the picture cells (painting_*, poster_*...) are left to the modules (art audit).

    import _culturekit as ck
    ck.honour_board(B, x, y, 0.0, yaw, w=1.6, zc=1.7)

Walls and boards: honour_board (the club's «Доска почёта»: framed portraits on red), wall_newspaper (the
«стенгазета»: a long sheet of typed columns, photos, a red masthead), trophy_cabinet (cups, pennants, a diploma),
sconce (a wall lamp, decor unless light=True), wainscot (dado panelling along a wall, straight into a mesh),
slat_panels (acoustic timber battens), scoreboard (a gym's black board with lamp digits), pennant_row.
Floor: column_seat (a round banquette built round a column, kind "column"), news_rack (newspapers on wooden poles),
chair_stack, stanchions (brass posts with a red rope), ball_cart, medicine_balls, exhibition_screen (a free-standing
photo screen on feet), floor_medallion / floor_rect / annulus (flats into a mesh), umbrella_bin.
Hung: climbing_rope, gym_rings, pendant_saucer, sputnik, hanging_pot.
Props: thermos, mug, cardigan, broom, pot_plant, sheet_music, photo_card, knitting, spectacles, clock_only.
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


# ------------------------------------------------------------------------------------------------ round 3 ("leap")
def _wall_frame(a, b):
    """(P, normal, L) for a wall from floor point a to b, the room on the LEFT: P(s, d, z) -> world point s metres along,
    d metres out of the wall face, at height z."""
    L = math.dist(a, b)
    ex, ey = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    nx, ny = -ey, ex

    def P(s, d, z):
        return (a[0] + ex * s + nx * d, a[1] + ey * s + ny * d, z)
    return P, (nx, ny, 0.0), L


def _wq(m, P, n, mat, pts, d):
    """A flat polygon on the wall plane (pts in (s, z)) d metres out of the face, facing the room."""
    _ft(m, mat, [P(s, d, z) for s, z in pts], n)


def _wdisc(m, P, n, mat, sc, zc, r0, r1, d, segs=16, a0=0.0, a1=360.0):
    """A disc (r0 = 0) or a ring sector on the wall plane, quads facing the room."""
    for i in range(segs):
        t0 = math.radians(a0 + (a1 - a0) * i / segs)
        t1 = math.radians(a0 + (a1 - a0) * (i + 1) / segs)
        if r0 <= 0.0:
            _wq(m, P, n, mat, [(sc, zc), (sc + r1 * math.cos(t0), zc + r1 * math.sin(t0)),
                               (sc + r1 * math.cos(t1), zc + r1 * math.sin(t1))], d)
        else:
            _wq(m, P, n, mat, [(sc + r0 * math.cos(t0), zc + r0 * math.sin(t0)), (sc + r1 * math.cos(t0), zc + r1 * math.sin(t0)),
                               (sc + r1 * math.cos(t1), zc + r1 * math.sin(t1)), (sc + r0 * math.cos(t1), zc + r0 * math.sin(t1))], d)


def _wstar(m, P, n, mat, sc, zc, r, d, pts=5, rot=90.0):
    ri = r * 0.42
    for k in range(pts):
        a = math.radians(rot + 360.0 * k / pts)
        b0 = math.radians(rot + 360.0 * (k - 0.5) / pts)
        b1 = math.radians(rot + 360.0 * (k + 0.5) / pts)
        _wq(m, P, n, mat, [(sc, zc), (sc + ri * math.cos(b0), zc + ri * math.sin(b0)), (sc + r * math.cos(a), zc + r * math.sin(a)),
                           (sc + ri * math.cos(b1), zc + ri * math.sin(b1))], d)


def frieze(m, a, b, z0, z1, seed=0, gaps=(), field="CT_PlasterYellow", frame="CT_ConcreteDark"):
    """A constructivist mosaic band (the club's mural) on a wall face from floor point a to b (room on the left), from
    height z0 to z1: an ochre field framed by dark bands and a brass line, and along it a sequence of flat motifs in the
    club's colours - the town as a skyline of blocks, a red sun with white rays, the sea as zig-zag waves, a gear and a
    film reel (the factory and the cinema), diagonal red bands and stars. All flat layers 4 mm apart (never coplanar),
    straight into mesh m. gaps = [(s0, s1)] left bare. About 60 tris a metre."""
    rnd = random.Random(seed)
    P, n, L = _wall_frame(a, b)
    H = z1 - z0
    zc = (z0 + z1) / 2
    d0, d1, d2, d3 = 0.004, 0.008, 0.012, 0.016
    runs, s = [], 0.0
    for g0, g1 in sorted(gaps):
        if g0 > s + 0.3:
            runs.append((s, g0))
        s = max(s, g1)
    if s < L - 0.3:
        runs.append((s, L))
    for r0, r1 in runs:
        _wq(m, P, n, field, [(r0, z0), (r1, z0), (r1, z1), (r0, z1)], d0)
        for zz0, zz1 in ((z0, z0 + 0.07), (z1 - 0.07, z1)):
            _wq(m, P, n, frame, [(r0, zz0), (r1, zz0), (r1, zz1), (r0, zz1)], d1)
        for zz in (z0 + 0.1, z1 - 0.115):
            _wq(m, P, n, "CT_Brass", [(r0, zz), (r1, zz), (r1, zz + 0.015), (r0, zz + 0.015)], d1)
        for ss in (r0, r1):                                            # dark end stiles
            _wq(m, P, n, frame, [(max(r0, ss - 0.05), z0), (min(r1, ss + 0.05), z0), (min(r1, ss + 0.05), z1),
                                 (max(r0, ss - 0.05), z1)], d2)
        zb, zt = z0 + 0.14, z1 - 0.14                                  # the motifs live between the brass lines
        hh = zt - zb
        s = r0 + 0.25
        kinds = ["skyline", "sun", "waves", "gear", "bands"]
        k = rnd.randint(0, len(kinds) - 1)
        while s < r1 - 0.6:
            kind = kinds[k % len(kinds)]
            k += 1
            if kind == "skyline":
                wdt = min(3.2, r1 - 0.25 - s)
                u = s
                while u < s + wdt - 0.15:
                    bw = rnd.uniform(0.22, 0.48)
                    bh = hh * rnd.uniform(0.35, 0.95)
                    mt = rnd.choice(("CT_PlasterGrey", "CT_TileWhite", "CT_PlasterBlue", "CT_PlasterPink"))
                    ue = min(u + bw, s + wdt)
                    _wq(m, P, n, mt, [(u, zb), (ue, zb), (ue, zb + bh), (u, zb + bh)], d1)
                    for wz in range(int(bh / 0.12)):                  # lit window strips
                        z_ = zb + 0.06 + wz * 0.12
                        if z_ + 0.04 < zb + bh - 0.04 and rnd.random() < 0.7:
                            _wq(m, P, n, "CT_PlasterYellow" if mt != "CT_PlasterYellow" else "CT_TileWhite",
                                [(u + 0.05, z_), (ue - 0.05, z_), (ue - 0.05, z_ + 0.04), (u + 0.05, z_ + 0.04)], d2)
                    u = ue + rnd.uniform(0.02, 0.08)
                s += wdt + 0.3
            elif kind == "sun":
                if s + 1.4 > r1:
                    s += 0.5
                    continue
                sc, rr = s + 0.7, hh * 0.3
                for j in range(12):                                     # rays
                    a_ = 2 * math.pi * j / 12
                    ro = hh * (0.5 if j % 2 == 0 else 0.4)
                    _wq(m, P, n, "CT_TileWhite", [(sc + rr * 0.9 * math.cos(a_ - 0.12), zc + rr * 0.9 * math.sin(a_ - 0.12)),
                                                  (sc + ro * math.cos(a_), zc + min(ro * math.sin(a_), hh / 2)),
                                                  (sc + rr * 0.9 * math.cos(a_ + 0.12), zc + rr * 0.9 * math.sin(a_ + 0.12))], d1)
                _wdisc(m, P, n, "CT_PlasterRed", sc, zc, 0.0, rr, d2, segs=16)
                _wdisc(m, P, n, "CT_SteelRed", sc, zc, rr * 0.55, rr * 0.7, d3, segs=16)
                s += 1.6
            elif kind == "waves":
                wdt = min(2.6, r1 - 0.25 - s)
                for j, (mt, zz) in enumerate((("CT_PlasterBlue", zb + hh * 0.22), ("CT_TileWhite", zb + hh * 0.5),
                                              ("CT_PlasterBlue", zb + hh * 0.78))):
                    per, amp, th = 0.42, 0.09, 0.07
                    nseg = max(2, int(wdt / (per / 2)))
                    pts = [(s + wdt * i / nseg, zz + (amp if (i + j) % 2 else -amp)) for i in range(nseg + 1)]
                    for p0, p1 in zip(pts, pts[1:]):
                        _wq(m, P, n, mt, [(p0[0], p0[1] - th / 2), (p1[0], p1[1] - th / 2), (p1[0], p1[1] + th / 2),
                                          (p0[0], p0[1] + th / 2)], d1)
                s += wdt + 0.3
            elif kind == "gear":
                if s + 2.0 > r1:
                    s += 0.5
                    continue
                gc, gr = s + 0.5, hh * 0.32
                _wdisc(m, P, n, "CT_ConcreteDark", gc, zc, gr * 0.55, gr, d1, segs=14)
                for j in range(10):
                    a_ = 2 * math.pi * j / 10
                    ca, sa = math.cos(a_), math.sin(a_)
                    t_ = 0.05
                    q = [(gc + ca * gr * 0.95 - sa * t_, zc + sa * gr * 0.95 + ca * t_), (gc + ca * gr * 1.28 - sa * t_, zc + sa * gr * 1.28 + ca * t_),
                         (gc + ca * gr * 1.28 + sa * t_, zc + sa * gr * 1.28 - ca * t_), (gc + ca * gr * 0.95 + sa * t_, zc + sa * gr * 0.95 - ca * t_)]
                    _wq(m, P, n, "CT_ConcreteDark", q, d1)
                _wdisc(m, P, n, "CT_Brass", gc, zc, 0.0, gr * 0.25, d2, segs=8)
                rc, rr = s + 1.45, hh * 0.36                             # the film reel, its strip running off
                _wdisc(m, P, n, "CT_Steel", rc, zc, 0.0, rr, d1, segs=16)
                for j in range(5):
                    a_ = 2 * math.pi * j / 5 + 0.3
                    _wdisc(m, P, n, "CT_PlasterYellow", rc + rr * 0.58 * math.cos(a_), zc + rr * 0.58 * math.sin(a_), 0.0,
                           rr * 0.22, d2, segs=8)
                _wdisc(m, P, n, "CT_TileWhite", rc, zc, 0.0, rr * 0.12, d2, segs=6)
                _wq(m, P, n, "CT_Steel", [(rc, zc - rr), (min(r1 - 0.1, rc + 0.6), zb + 0.02), (min(r1 - 0.1, rc + 0.6), zb + 0.12),
                                          (rc + 0.1, zc - rr + 0.06)], d1)
                s += 2.2
            else:                                                        # diagonal bands and a star
                if s + 1.8 > r1:
                    s += 0.5
                    continue
                for j, mt in enumerate(("CT_SteelRed", "CT_ConcreteDark", "CT_TileWhite")):
                    u0 = s + 0.15 + 0.32 * j
                    _wq(m, P, n, mt, [(u0, zb), (u0 + 0.16, zb), (u0 + 0.16 + hh * 0.7, zt), (u0 + hh * 0.7, zt)], d1)
                _wstar(m, P, n, "CT_PlasterRed", s + 1.45, zc, hh * 0.38, d2)
                s += 1.9


def cloche(B, x, y, z, yaw=0.0, cake="CT_PlasterPink", icing="CT_TileWhite", r=0.14, solid=False):
    """[prop] A cake on a footed brass stand under a wire cloche (brass ribs and a knob: the cake reads through it)."""
    p = kit._P(B, x, y, z, yaw, "cloche")
    p.kind = "prop"
    p.lathe(BRASS, 0, 0, [(0.05, 0.0), (0.03, 0.01), (0.015, 0.06), (r + 0.02, 0.07), (r + 0.02, 0.078)], 8, top=True)
    p.cyl(cake, 0, 0, 0.078, 0.078 + 0.07, r * 0.8, 10, top=False)
    p.cyl(icing, 0, 0, 0.078 + 0.07, 0.078 + 0.085, r * 0.82, 10, top=True)
    for k in range(4):                                         # cherries / rosettes
        a = math.pi / 2 * k + 0.4
        p.cyl("CT_PlasterRed", r * 0.5 * math.cos(a), r * 0.5 * math.sin(a), 0.163, 0.18, 0.012, 4)
    zt = 0.078
    for k in range(6):
        a = 2 * math.pi * k / 6
        ca, sa = math.cos(a), math.sin(a)
        p.tube(BRASS, [(ca * (r + 0.01), sa * (r + 0.01), zt), (ca * (r + 0.005), sa * (r + 0.005), zt + 0.12),
                       (ca * r * 0.6, sa * r * 0.6, zt + 0.21), (0.0, 0.0, zt + 0.24)], 0.004, 3)
    p.lathe(BRASS, 0, 0, [(0.0, zt + 0.24), (0.018, zt + 0.25), (0.0, zt + 0.275)], 6, top=False)
    return p.done()


def mirror_ball(B, x, y, ceiling, drop=1.2, r=0.22):
    """[ceiling] A dance-floor mirror ball: a faceted aluminium sphere on a chain."""
    p = kit._P(B, x, y, ceiling, 0.0, "mirror_ball")
    p.kind = "ceiling"
    p.rod(STEEL, (0, 0, 0.0), (0, 0, -drop + r), 0.01, 3)
    zc = -drop
    prof = [(r * math.sin(math.pi * k / 6), zc - r * math.cos(math.pi * k / 6)) for k in range(7)]
    prof[0] = (0.0, prof[0][1])
    prof[-1] = (0.0, prof[-1][1])
    p.lathe("CT_Aluminium", 0, 0, prof, 12, top=False)
    return p.done(pin=(-r, r, -r, r, zc - r, 0.0))


def spot_bar(B, x, y, z=0.0, yaw=0.0, w=4.0, zc=3.0, n=4, solid=False):
    """[wall] A gallery lighting rail on two brackets with n spot cans tilted down at the wall (decor: the light is the
    module's lamp)."""
    p = kit._P(B, x, y, z, yaw, "spot_bar")
    p.kind = "wall"
    for s in (-1, 1):
        p.box(STEEL, s * (w / 2 - 0.15) - 0.015, s * (w / 2 - 0.15) + 0.015, -0.5, 0.0, zc - 0.015, zc + 0.015)
    p.rod(STEEL, (-w / 2, -0.5, zc), (w / 2, -0.5, zc), 0.025, 4)
    for k in range(n):
        u = -w / 2 + w * (k + 0.5) / n
        p.box(STEEL, u - 0.012, u + 0.012, -0.51, -0.49, zc - 0.1, zc)
        # a can from (u, -0.5, zc - 0.1) tilted toward the wall: axis down and back
        p.rod(STEEL, (u, -0.52, zc - 0.08), (u, -0.38, zc - 0.26), 0.11, 6, caps=True)
        p.rod("CT_Opal", (u, -0.375, zc - 0.265), (u, -0.37, zc - 0.272), 0.09, 6, caps=True)
    return p.done()


def column_dress(m, x, y, rc, z_top, segs=14, band_z=2.15, cap="CT_Plaster", band="CT_Brass"):
    """A plain round column dressed: a moulded capital collar under the ceiling (two steps) and a brass band at hand
    height. Straight into mesh m (rings face out, the collar's undersides face down)."""
    def ring(z0, z1, r, mat):
        for i in range(segs):
            a0, a1 = 2 * math.pi * i / segs, 2 * math.pi * (i + 1) / segs
            m.face(mat, [(x + r * math.cos(a0), y + r * math.sin(a0), z0), (x + r * math.cos(a1), y + r * math.sin(a1), z0),
                         (x + r * math.cos(a1), y + r * math.sin(a1), z1), (x + r * math.cos(a0), y + r * math.sin(a0), z1)])

    def under(z, r0, r1, mat):
        for i in range(segs):
            a0, a1 = 2 * math.pi * i / segs, 2 * math.pi * (i + 1) / segs
            _ft(m, mat, [(x + r0 * math.cos(a0), y + r0 * math.sin(a0), z), (x + r1 * math.cos(a0), y + r1 * math.sin(a0), z),
                         (x + r1 * math.cos(a1), y + r1 * math.sin(a1), z), (x + r0 * math.cos(a1), y + r0 * math.sin(a1), z)],
                (0.0, 0.0, -1.0))
    ring(z_top - 0.3, z_top, rc + 0.16, cap)
    under(z_top - 0.3, rc + 0.07, rc + 0.16, cap)
    ring(z_top - 0.42, z_top - 0.3, rc + 0.07, cap)
    under(z_top - 0.42, rc, rc + 0.07, cap)
    ring(band_z, band_z + 0.06, rc + 0.012, band)


def rolling_ladder(B, x, y, z=0.0, yaw=0.0, h=2.3, lean=0.45, mat=WOOD, solid=False):
    """A library ladder leaning on a tall bookcase: (x, y) = the foot's middle on the floor, yaw = the way it faces (its
    top rests against the shelf lean metres behind, toward +y local); brass hooks on a rail at the top."""
    p = kit._P(B, x, y, z, yaw, "ladder")
    for s in (-1, 1):
        p.rod(mat, (s * 0.22, 0.0, 0.0), (s * 0.2, lean, h), 0.045, 4, caps=True)
    k = int(h / 0.3)
    for i in range(1, k + 1):
        t = i / (k + 0.4)
        p.rod(WOODL, (-0.21, lean * t, h * t), (0.21, lean * t, h * t), 0.03, 4)
    for s in (-1, 1):
        p.tube(BRASS, [(s * 0.2, lean, h), (s * 0.2, lean + 0.06, h + 0.06), (s * 0.2, lean + 0.1, h + 0.02)], 0.012, 3)
    return p.done(footprint=(-0.25, 0.25, 0.0, 0.25))


def ceiling_battens(m, x0, x1, y0, y1, z, pitch=0.3, w=0.08, d=0.06, mat=WOODL, back=WOOD, along="y"):
    """A timber batten ceiling hung under the slab at z (top): a dark backing field facing down and battens every pitch m
    running along `along`. Straight into mesh m, no kit item: ~8 tris a batten."""
    m.face(back, [(x0, y0, z), (x0, y1, z), (x1, y1, z), (x1, y0, z)])
    if along == "y":
        n = int((x1 - x0) / pitch)
        for i in range(n):
            u = x0 + (x1 - x0) * (i + 0.5) / n
            a0, a1 = u - w / 2, u + w / 2
            m.face(mat, [(a0, y0, z - d), (a0, y1, z - d), (a1, y1, z - d), (a1, y0, z - d)])
            m.face(mat, [(a0, y0, z - d), (a0, y0, z - 0.004), (a0, y1, z - 0.004), (a0, y1, z - d)])
            m.face(mat, [(a1, y0, z - d), (a1, y1, z - d), (a1, y1, z - 0.004), (a1, y0, z - 0.004)])
    else:
        n = int((y1 - y0) / pitch)
        for i in range(n):
            v = y0 + (y1 - y0) * (i + 0.5) / n
            b0, b1 = v - w / 2, v + w / 2
            m.face(mat, [(x0, b0, z - d), (x0, b1, z - d), (x1, b1, z - d), (x1, b0, z - d)])
            m.face(mat, [(x0, b0, z - d), (x1, b0, z - d), (x1, b0, z - 0.004), (x0, b0, z - 0.004)])
            m.face(mat, [(x0, b1, z - d), (x0, b1, z - 0.004), (x1, b1, z - 0.004), (x1, b1, z - d)])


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


# ------------------------------------------------------------------------------------------------ floors (fix pass, copied from _homes2kit)
class AxisFrame:
    """The identity frame for herringbone(): u = x, v = y."""
    @staticmethod
    def p(u, v):
        return (u, v)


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



def rects_minus(rect, holes):
    """The axis rectangle (x0, x1, y0, y1) less the hole rectangles, as a list of rectangles."""
    out = [rect]
    for hx0, hx1, hy0, hy1 in holes:
        nxt = []
        for x0, x1, y0, y1 in out:
            if hx1 <= x0 or hx0 >= x1 or hy1 <= y0 or hy0 >= y1:
                nxt.append((x0, x1, y0, y1))
                continue
            cx0, cx1, cy0, cy1 = max(x0, hx0), min(x1, hx1), max(y0, hy0), min(y1, hy1)
            for r in ((x0, cx0, y0, y1), (cx1, x1, y0, y1), (cx0, cx1, y0, cy0), (cx0, cx1, cy1, y1)):
                if r[1] - r[0] > 1e-3 and r[3] - r[2] > 1e-3:
                    nxt.append(r)
        out = nxt
    return out


def flat_frame(m, mat, rect, z, bw, holes=()):
    """[flat] A border strip bw wide round the axis rectangle, less the holes."""
    x0, x1, y0, y1 = rect
    for r in ((x0, x1, y0, y0 + bw), (x0, x1, y1 - bw, y1), (x0, x0 + bw, y0 + bw, y1 - bw), (x1 - bw, x1, y0 + bw, y1 - bw)):
        for a0, a1, b0, b1 in rects_minus(r, holes):
            m.face(mat, [(a0, b0, z), (a1, b0, z), (a1, b1, z), (a0, b1, z)])


def terrazzo_field(m, rect, z, holes=(), cell="tile_7", tile=1.1, skip=None):
    """[flat] Terrazzo of atlas cell tiles (square repeats ~tile m, the cell cropped square), less the holes; skip(x, y)
    leaves a tile out."""
    u0, v0, u1, v1 = kit._uvrect(cell)
    for x0, x1, y0, y1 in rects_minus(rect, holes):
        nx, ny = max(1, int(round((x1 - x0) / tile))), max(1, int(round((y1 - y0) / tile)))
        sx, sy = (x1 - x0) / nx, (y1 - y0) / ny
        asp, fa = (u1 - u0) / max(1e-6, v1 - v0), sx / sy
        ua, va, ub, vb = ((1 - fa / asp) / 2, 0.0, (1 + fa / asp) / 2, 1.0) if fa < asp else (0.0, (1 - asp / fa) / 2, 1.0, (1 + asp / fa) / 2)
        uvs = [(u0 + (u1 - u0) * ua, v0 + (v1 - v0) * va), (u0 + (u1 - u0) * ub, v0 + (v1 - v0) * va),
               (u0 + (u1 - u0) * ub, v0 + (v1 - v0) * vb), (u0 + (u1 - u0) * ua, v0 + (v1 - v0) * vb)]
        for i in range(nx):
            for j in range(ny):
                a, b, c, d = x0 + i * sx, x0 + (i + 1) * sx, y0 + j * sy, y0 + (j + 1) * sy
                if skip and skip((a + b) / 2, (c + d) / 2):
                    continue
                m.face("CT_Atlas", [(a, c, z), (b, c, z), (b, d, z), (a, d, z)], uvs)


# ------------------------------------------------------------------------------------------------ the grand evening room (r4)
def pelmet(B, x, y, z=0.0, yaw=0.0, w=9.8, zt=5.0, h=0.55, swags=7, dip=0.32, mat="CT_PlasterRed", fringe="CT_Brass",
           tassel="CT_PlasterYellow", solid=False):
    """[ceiling] A theatre pelmet (valance) across a proscenium: a straight velvet head board from zt - h to zt, under it a
    row of swags (each a soft festoon whose hem dips `dip` m between two hanging points and bellies out toward the
    audience), a brass fringe line along every hem and a tassel at every point where two swags meet. Seen from the front
    and from below (no back). Local y 0 = the hanging line, the body toward -y. ~30 tris a swag."""
    p = kit._P(B, x, y, z, yaw, "pelmet")
    p.kind = "ceiling"                     # hung high across the opening: the drapes under it are the wall piece
    zb = zt - h
    p.box(mat, -w / 2, w / 2, -0.08, 0.0, zb, zt, f="xXyz")                 # head board: front, ends, underside
    p.box(fringe, -w / 2, w / 2, -0.095, -0.08, zb, zb + 0.035, f="xXyz")     # brass bottom rail
    p.box(fringe, -w / 2, w / 2, -0.095, -0.08, zt - 0.06, zt - 0.035, f="xXyz")
    seg = 8
    sw = w / swags
    for i in range(swags):
        x0 = -w / 2 + i * sw
        top, hem, rim = [], [], []
        for k in range(seg + 1):
            t = k / seg
            xx = x0 + sw * t
            bell = math.sin(math.pi * t)
            top.append((xx, -0.09, zb + 0.02))
            hem.append((xx, -0.1 - 0.07 * bell, zb - dip * bell - 0.03))
            rim.append((xx, -0.1 - 0.075 * bell, zb - dip * bell - 0.065))
        for k in range(seg):
            _ft(p, mat, [top[k], top[k + 1], hem[k + 1], hem[k]], (0.0, -1.0, 0.0))
            _ft(p, fringe, [hem[k], hem[k + 1], rim[k + 1], rim[k]], (0.0, -1.0, 0.0))
            # the swag's underside back to the board (seen from the stalls below)
            _ft(p, mat, [(hem[k][0], -0.08, hem[k][2] + 0.01), (hem[k + 1][0], -0.08, hem[k + 1][2] + 0.01),
                         hem[k + 1], hem[k]], (0.0, 0.0, -1.0))
        if 0 < i:
            p.cyl(fringe, x0, -0.12, zb - 0.06, zb + 0.02, 0.025, 5, top=False)
            p.cyl(tassel, x0, -0.12, zb - 0.32, zb - 0.06, 0.035, 5, r1=0.012, top=False, bottom=True)
    return p.done(solid=solid)


def footlights(B, x, y, z=0.0, yaw=0.0, w=6.0, n=9, solid=False):
    """[prop] The stage's footlight strip along its lip: a low black-steel trough whose hood faces the audience and
    opens toward the stage (local +y), opal lamps glowing in it (decor: the module's lamp does the light)."""
    p = kit._P(B, x, y, z, yaw, "footlights")
    p.kind = "prop"                        # a low fitting on the stage's lip (the drapes' rod spans over it)
    p.box("CT_Steel", -w / 2, w / 2, -0.06, 0.06, 0.0, 0.025, f="xXyYZ")
    p.slab("CT_Steel", (-w / 2, -0.06, 0.025), (w / 2, -0.06, 0.025), (w / 2, -0.02, 0.11), (-w / 2, -0.02, 0.11), 0.012)
    for k in range(n):
        u = -w / 2 + w * (k + 0.5) / n
        p.lathe("CT_Opal", u, 0.01, [(0.0, 0.025), (0.035, 0.04), (0.03, 0.075), (0.0, 0.085)], 6, top=False)
    return p.done(solid=solid)


def crest(B, x, y, z=0.0, yaw=0.0, zc=7.4, r=0.85, s=1.0, solid=False):
    """[wall] The town's coat of arms over a stage: a heater shield (red field, brass rim) charged with a white vault
    arch over blue waves and a yellow star, set in a brass laurel wreath tied with a blue ribbon. All flat layers 5 mm
    apart on the wall face (local y 0, facing -y). ~140 tris."""
    p = kit._P(B, x, y, z, yaw, "crest")
    p.kind = "wall"
    Y = lambda k: -0.004 - 0.006 * k                               # layer depth

    def q(mat, pts, k):                                            # (u, v) drawn at scale s round (0, zc)
        _ft(p, mat, [(u * s, Y(k), zc + (v - zc) * s) for u, v in pts], (0.0, -1.0, 0.0))

    def shield(sc_, k, mat):
        """A heater shield: straight sides for the upper half, then curving in to the point."""
        top = zc + 0.62 * sc_
        rhs = []
        for i in range(9):
            t = i / 8
            u = 0.55 * sc_ if t <= 0.45 else 0.55 * sc_ * math.sqrt(max(0.0, 1 - ((t - 0.45) / 0.55) ** 2))
            rhs.append((u, top - 1.24 * sc_ * t))
        poly = rhs + [(-u, v) for u, v in reversed(rhs[:-1])]
        cx_, cz_ = 0.0, zc - 0.1 * sc_
        for a, b in zip(poly, poly[1:] + poly[:1]):
            q(mat, [(cx_, cz_), a, b], k)
    # a blue roundel ringed in brass behind it all, so the arms read against the white wall from the back rows
    for i in range(20):
        a0, a1 = 2 * math.pi * i / 20, 2 * math.pi * (i + 1) / 20
        q("CT_PlasterBlue", [(0.0, zc), (r * 1.12 * math.cos(a0), zc + r * 1.12 * math.sin(a0)),
                             (r * 1.12 * math.cos(a1), zc + r * 1.12 * math.sin(a1))], 0)
        q("CT_Brass", [(r * 1.12 * math.cos(a0), zc + r * 1.12 * math.sin(a0)), (r * 1.2 * math.cos(a0), zc + r * 1.2 * math.sin(a0)),
                       (r * 1.2 * math.cos(a1), zc + r * 1.2 * math.sin(a1)), (r * 1.12 * math.cos(a1), zc + r * 1.12 * math.sin(a1))], 0)
    # the wreath: two arcs of brass leaves round the shield
    for sg in (-1, 1):
        for i in range(9):
            a = math.radians(-100 + i * 21)
            rx, rz = sg * (r * 0.92) * math.cos(a), zc - 0.05 + r * 0.95 * math.sin(a)
            ta = a + math.pi / 2
            lx, lz = sg * 0.2 * math.cos(ta + 0.5), 0.2 * math.sin(ta + 0.5)
            q("CT_PlasterYellow", [(rx - 0.04, rz), (rx + lx * 0.5 + 0.03, rz + lz * 0.5), (rx + lx, rz + lz), (rx + lx * 0.5 - 0.03, rz + lz * 0.5)], 1)
    shield(1.0, 2, "CT_Brass")
    shield(0.9, 3, "CT_PlasterRed")
    # the charges: waves, the vault, the star
    for j in range(3):
        zz = zc - 0.42 + j * 0.09
        for i in range(6):
            u0, u1 = -0.42 + i * 0.14, -0.42 + (i + 1) * 0.14
            q("CT_PlasterBlue", [(u0, zz), (u1, zz), ((u0 + u1) / 2 + 0.03, zz + 0.05)], 4)
    arch = [(0.34 * math.cos(math.pi * i / 10), zc - 0.15 + 0.5 * math.sin(math.pi * i / 10)) for i in range(11)]
    inner = [(0.24 * math.cos(math.pi * i / 10), zc - 0.15 + 0.38 * math.sin(math.pi * i / 10)) for i in range(11)]
    for i in range(10):
        q("CT_TileWhite", [inner[i], arch[i], arch[i + 1], inner[i + 1]], 4)
    sc, sz, rs = 0.0, zc + 0.13, 0.11
    for k in range(5):
        a = math.radians(90 + 72 * k)
        b0, b1 = math.radians(90 + 72 * k - 36), math.radians(90 + 72 * k + 36)
        q("CT_PlasterYellow", [(sc, sz), (sc + 0.42 * rs * math.cos(b0), sz + 0.42 * rs * math.sin(b0)),
                               (sc + rs * math.cos(a), sz + rs * math.sin(a)), (sc + 0.42 * rs * math.cos(b1), sz + 0.42 * rs * math.sin(b1))], 4)
    # the ribbon under the point
    zr = zc - r * 0.98
    q("CT_PlasterBlue", [(-0.62, zr - 0.05), (0.62, zr - 0.05), (0.66, zr + 0.06), (-0.66, zr + 0.06)], 2)
    for sg in (-1, 1):
        q("CT_PlasterBlue", [(sg * 0.62, zr - 0.05), (sg * 0.86, zr - 0.1), (sg * 0.78, zr), (sg * 0.86, zr + 0.1), (sg * 0.66, zr + 0.06)], 1)
    return p.done(solid=solid)


def wall_banner(B, x, y, z=0.0, yaw=0.0, ztop=9.0, w=0.9, h=2.6, mat="CT_PlasterRed", trim="CT_PlasterYellow",
                pole="CT_Brass", star=True, cords=None, solid=False):
    """[wall] A long hanging banner on a brass pole with finials: a cloth falling to a swallowtail, a yellow border
    stripe down both edges and a star near the top. Hung 6 cm off the wall (local y 0), two-sided (3 mm). cords=Z: hung
    free instead, on two cords from the pole up to height Z (a vault), kind ceiling."""
    p = kit._P(B, x, y, z, yaw, "wall_banner")
    p.kind = "wall" if cords is None else "ceiling"
    yy = -0.06
    if cords is not None:                  # hung free from a vault: two cords from the pole's ends up to height cords
        for s in (-1, 1):
            p.rod(STEEL, (s * w / 2, yy, ztop), (s * w * 0.2, yy, cords), 0.008, 3)
    p.rod(pole, (-w / 2 - 0.08, yy, ztop), (w / 2 + 0.08, yy, ztop), 0.025, 5)
    for s in (-1, 1):
        p.cyl(pole, s * (w / 2 + 0.1), yy, ztop - 0.04, ztop + 0.04, 0.04, 6, top=True, bottom=True)
        p.rod(pole, (s * w * 0.3, yy, ztop), (0.0, -0.005, ztop + 0.25), 0.01, 3)
    zb, zn = ztop - h, ztop - h + 0.35
    body = [(-w / 2, zb), (0.0, zn), (w / 2, zb), (w / 2, ztop - 0.03), (-w / 2, ztop - 0.03)]
    two_sided(p, mat, [(u, yy, v) for u, v in [(-w / 2, ztop - 0.03), (-w / 2, zb), (0.0, zn)]][::-1])
    two_sided(p, mat, [(u, yy, v) for u, v in [(-w / 2, ztop - 0.03), (0.0, zn), (w / 2, ztop - 0.03)]][::-1])
    two_sided(p, mat, [(u, yy, v) for u, v in [(w / 2, ztop - 0.03), (0.0, zn), (w / 2, zb)]][::-1])
    for s in (-1, 1):
        u0, u1 = s * (w / 2 - 0.14), s * (w / 2 - 0.08)
        _ft(p, trim, [(u0, yy - 0.004, zb + 0.18), (u1, yy - 0.004, zb + 0.1), (u1, yy - 0.004, ztop - 0.12), (u0, yy - 0.004, ztop - 0.12)],
            (0.0, -1.0, 0.0))
    if star:
        sz, rs = ztop - 0.55, w * 0.28
        for k in range(5):
            a = math.radians(90 + 72 * k)
            b0, b1 = math.radians(90 + 72 * k - 36), math.radians(90 + 72 * k + 36)
            _ft(p, trim, [(0.0, yy - 0.004, sz), (0.42 * rs * math.cos(b0), yy - 0.004, sz + 0.42 * rs * math.sin(b0)),
                          (rs * math.cos(a), yy - 0.004, sz + rs * math.sin(a)),
                          (0.42 * rs * math.cos(b1), yy - 0.004, sz + 0.42 * rs * math.sin(b1))], (0.0, -1.0, 0.0))
    return p.done(solid=solid)


def poster_column(B, x, y, z=0.0, yaw=0.0, cells=("cinema_0", "cinema_1", "cinema_2", "cinema_3"), r=0.42, h=2.3,
                  mat="CT_PlasterGreen", solid=True):
    """[floor] An advertising column («тумба» with the evening's bills): an octagonal drum on a dark plinth, a
    projecting cornice and a domed cap with a finial; bills pasted round it (one atlas cell per pair of facets, every
    second pair left as painted drum with a notice strip)."""
    p = kit._P(B, x, y, z, yaw, "poster_column")
    p.kind = "floor"
    n = 8
    p.cyl("CT_ConcreteDark", 0, 0, 0.0, 0.22, r + 0.06, n, top=True)
    p.cyl(mat, 0, 0, 0.22, h, r, n, top=False, a0=math.pi / n)
    p.cyl(mat, 0, 0, h, h + 0.08, r + 0.08, n, top=False, bottom=True, a0=math.pi / n)
    p.lathe(mat, 0, 0, [(r + 0.08, h + 0.08), (r * 0.9, h + 0.22), (r * 0.55, h + 0.36), (0.08, h + 0.44)], n, top=True,
            a0=math.pi / n)
    p.lathe("CT_Brass", 0, 0, [(0.07, h + 0.44), (0.05, h + 0.56), (0.0, h + 0.6)], 6, top=False)
    p.cyl("CT_Brass", 0, 0, h - 0.04, h, r + 0.012, n, top=False, a0=math.pi / n)
    ro = r * math.cos(math.pi / n) + 0.004                       # facet distance
    fw = 2 * r * math.sin(math.pi / n) * 0.96
    for k in range(n):
        a = 2 * math.pi * k / n
        ca, sa = math.cos(a), math.sin(a)
        cxk, cyk = ro * ca, ro * sa
        tx, ty = -sa, ca                                            # along the facet, CCW seen from above

        def P(u, v):
            return (cxk + tx * u, cyk + ty * v * 0 + ty * u, v) if False else (cxk + tx * u, cyk + ty * u, v)
        if k % 2 == 0:
            cn = cells[(k // 2) % len(cells)]
            # one bill over two facets: this facet shows the left half, the next the right half
            for half in (0, 1):
                kk = k + half
                b = 2 * math.pi * kk / n
                cb, sb = math.cos(b), math.sin(b)
                ox, oy, ux, uy = ro * cb, ro * sb, -sb, cb
                z0, z1 = 0.55, 1.95
                p.card(cn, (ox - ux * fw / 2, oy - uy * fw / 2, z0), (ox + ux * fw / 2, oy + uy * fw / 2, z0),
                       (ox + ux * fw / 2, oy + uy * fw / 2, z1), (ox - ux * fw / 2, oy - uy * fw / 2, z1),
                       rect=(0.5 * half, 0.0, 0.5 * half + 0.5, 1.0))
        p.card("notice_%d" % (k % 3), (cxk - tx * fw / 2, cyk - ty * fw / 2, 2.0), (cxk + tx * fw / 2, cyk + ty * fw / 2, 2.0),
               (cxk + tx * fw / 2, cyk + ty * fw / 2, 2.2), (cxk - tx * fw / 2, cyk - ty * fw / 2, 2.2), rect=(0.0, 0.6, 1.0, 0.8))
    p.core(-r * 0.7, r * 0.7, -r * 0.7, r * 0.7, 0.0, h)
    return p.done(solid=solid, footprint=(-r - 0.06, r + 0.06, -r - 0.06, r + 0.06))


def tablecloth(B, x, y, z, r=0.5, drop=0.28, mat="CT_TileWhite", hem="CT_PlasterRed", segs=12, solid=False):
    """[prop] A round tablecloth laid over a round table top at z: a disc 3 mm over the top and a skirt falling `drop`
    with soft folds (alternate rim points pushed out) and a coloured hem band."""
    p = kit._P(B, x, y, z, 0.0, "tablecloth")
    p.kind = "prop"
    zt = 0.004
    top = [(r * math.cos(2 * math.pi * k / segs), r * math.sin(2 * math.pi * k / segs), zt) for k in range(segs)]
    for k in range(segs):
        _ft(p, mat, [(0.0, 0.0, zt), top[k], top[(k + 1) % segs]], (0.0, 0.0, 1.0))
    ring_ = []
    for k in range(segs * 2):
        a = 2 * math.pi * k / (segs * 2)
        rr = r + 0.008 + (0.014 if k % 2 else 0.0)
        ring_.append((rr * math.cos(a), rr * math.sin(a)))
    def at(k, zz):
        return (ring_[k % len(ring_)][0], ring_[k % len(ring_)][1], zz)
    for k in range(segs):
        a0 = 2 * math.pi * k / segs
        a1 = 2 * math.pi * (k + 1) / segs
        t0 = top[k]
        t1 = top[(k + 1) % segs]
        for j in (0, 1):
            ka, kb = 2 * k + j, 2 * k + j + 1
            ta = t0 if j == 0 else ((t0[0] + t1[0]) / 2 * 1.0, (t0[1] + t1[1]) / 2, zt)
            tb = ((t0[0] + t1[0]) / 2, (t0[1] + t1[1]) / 2, zt) if j == 0 else t1
            _ft(p, mat, [ta, tb, at(kb, -drop + 0.05), at(ka, -drop + 0.05)], (math.cos((a0 + a1) / 2), math.sin((a0 + a1) / 2), 0.0))
            _ft(p, hem, [at(ka, -drop + 0.05), at(kb, -drop + 0.05), at(kb, -drop), at(ka, -drop)],
                (math.cos((a0 + a1) / 2), math.sin((a0 + a1) / 2), 0.0))
    return p.done(solid=solid, pin=(-r - 0.025, r + 0.025, -r - 0.025, r + 0.025, 0.0, 0.01))


def plank_floor(m, rect, z, w=0.16, mats=(WOOD, WOODL, WOOD), lengths=(2.6, 3.4, 4.1), holes=(), seed=0):
    """[flat] A board floor over the axis rectangle (x0, x1, y0, y1): boards w wide running along y, laid in
    staggered lengths of the given materials, each 4 mm narrower than its pitch (the dark screed shows as the joint).
    Top faces only: 2 tris a board."""
    rnd = random.Random(seed)
    x0, x1, y0, y1 = rect
    n = max(1, int(round((x1 - x0) / w)))
    pw = (x1 - x0) / n
    for i in range(n):
        a0, a1 = x0 + i * pw + 0.002, x0 + (i + 1) * pw - 0.002
        yy = y0 - rnd.uniform(0.0, lengths[0])
        while yy < y1:
            L = rnd.choice(lengths)
            b0, b1 = max(y0, yy + 0.003), min(y1, yy + L - 0.003)
            if b1 - b0 > 0.05:
                for r_ in rects_minus((a0, a1, b0, b1), holes):
                    m.face(rnd.choice(mats), [(r_[0], r_[2], z), (r_[1], r_[2], z), (r_[1], r_[3], z), (r_[0], r_[3], z)])
            yy += L


def parquet_herringbone(m, rect, z, bl=0.48, bw=0.096, gap=0.004, mats=(WOOD, WOOD, WOODL), border=WOOD, bb=0.16, seed=0):
    """[flat] A true herringbone parquet (r4; herringbone() above lets neighbouring blocks overlap, which the export then
    lifts apart): blocks bl x bw (bl a whole multiple of bw) laid as staircases - a block along, the next across, each
    one bw further - the staircases repeating every (bl, -bl), the whole turned 45 degrees so the zig-zag spine runs
    along y; clipped to the axis rectangle (x0, x1, y0, y1) less a border frieze bb wide of long boards. No two blocks
    share any area (the gap shows the screed). Top faces only, ~2 tris a block."""
    rnd = random.Random(seed)
    x0, x1, y0, y1 = rect
    ix0, ix1, iy0, iy1 = x0 + bb, x1 - bb, y0 + bb, y1 - bb
    r2 = math.sqrt(0.5)
    cx, cy = (ix0 + ix1) / 2, (iy0 + iy1) / 2
    R = math.hypot(ix1 - ix0, iy1 - iy0) / 2 + bl

    def world(u, v):                       # pattern frame -> floor: turn +45 degrees about the field's middle
        return (cx + (u - v) * r2, cy + (u + v) * r2)
    g = gap / 2
    n_strip = int(2 * R / (bl * math.sqrt(2))) + 2
    n_step = int(2 * R / bw) + 2
    for k in range(-n_strip, n_strip + 1):
        ox, oy = k * bl, -k * bl
        for i in range(-n_step, n_step + 1):
            bx, by = ox + i * bw, oy + i * bw
            for (a0, a1, b0, b1) in ((bx, bx + bl, by, by + bw), (bx, bx + bw, by + bw, by + bw + bl)):
                mu, mv = (a0 + a1) / 2, (b0 + b1) / 2
                if abs(mu - mv) * r2 > R or abs(mu + mv) * r2 > R:
                    continue
                quad = [world(a0 + g, b0 + g), world(a1 - g, b0 + g), world(a1 - g, b1 - g), world(a0 + g, b1 - g)]
                cl = _clip_poly(quad, ix0, ix1, iy0, iy1)
                if len(cl) >= 3:
                    _ft(m, rnd.choice(mats), [(p[0], p[1], z) for p in cl], (0.0, 0.0, 1.0))
    for (a0, a1, b0, b1) in ((x0, x1, y0, iy0), (x0, x1, iy1, y1), (x0, ix0, iy0, iy1), (ix1, x1, iy0, iy1)):
        if a1 - a0 > 1e-3 and b1 - b0 > 1e-3:
            _ft(m, border, [(a0, b0, z), (a1, b0, z), (a1, b1, z), (a0, b1, z)], (0.0, 0.0, 1.0))
