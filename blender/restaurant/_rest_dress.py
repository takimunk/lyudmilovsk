"""The restaurant's finishing layer (looks only, docs/restaurant.md): built into SM_Rest_Inside and SM_Rest_Furniture after
building.py's own pieces. It moves nothing they place and writes nothing into layout.json (tables, seats, places, the pass,
the walk graph stay as they are).

    * the central planter (flat soil until now): eight clumps of aspidistra, the cast-iron plant of every Soviet
      restaurant, its dark glossy leaves arching over the bench ring;
    * an amber relief on the chord wall over the pass and the bar: tile fins rising and falling like a sea swell under a
      bronze sun, the building's name made into a wall;
    * a bud vase (amber glass, a white flower) on every table, where no plate is ever set (the round tables' middle, the
      square ones' free side);
    * coats hanging on the cloakroom's rail.
Leaves are two faces 3 mm apart (seen from both sides); relief fins have no back faces against the wall.
"""
import math

from mathutils import Vector

from restaurant_common import M, U, bx, tube, lathe, oq

STATS = {}


def _tris(bm):
    return sum(len(f.verts) - 2 for f in bm.faces)


def _leaf(bm, base, ang, L, W, rise, droop, mi, gap=0.003):
    """A lanceolate leaf from base along the plan angle ang: up `rise`, out L, its tip dropping `droop`; 3 sections."""
    d = Vector((math.cos(ang), math.sin(ang), 0.0))
    s = Vector((-d.y, d.x, 0.0))
    pts = []
    for t in (0.0, 0.3, 0.7, 1.0):
        c = base + d * (L * t) + Vector((0, 0, rise * math.sin(t * math.pi * 0.6) - droop * t * t))
        w = W * (math.sin(t * math.pi) ** 0.8 if 0 < t < 1 else 0.0) + (0.006 if t == 0 else 0.0)
        pts.append((c, w))
    for k in range(3):
        (ca, wa), (cb, wb) = pts[k], pts[k + 1]
        for side, want in ((gap / 2, 1.0), (-gap / 2, -1.0)):
            off = Vector((0, 0, side))
            q = [ca - s * wa + off, ca + s * wa + off, cb + s * wb + off, cb - s * wb + off]
            n = (q[1] - q[0]).cross(q[2] - q[0])
            if n.length < 1e-9:
                n = (q[2] - q[0]).cross(q[3] - q[0])
            oq(bm, q, mi, tuple(n.normalized() * (1 if n.z * want >= 0 else -1)) if n.length > 1e-9 else (0, 0, want))


def planter_plants(bm, K):
    """Aspidistra clumps on the planter's soil (z 0.40, r 0.35..1.0 round the column)."""
    PLANTER_IN, COLUMN_R = K["PLANTER_IN"], K["COLUMN_R"]
    leaf = M("RS_Bottle")
    rm = (PLANTER_IN + COLUMN_R) / 2
    for k in range(8):
        a = math.radians(22.5 + 45 * k)
        base = Vector((rm * math.cos(a), rm * math.sin(a), 0.402))
        for j in range(6):
            la = a + math.radians(-80 + 32 * j + (7 if k % 2 else -5))
            L = 0.5 + 0.12 * ((j * 7 + k * 3) % 4) / 3
            _leaf(bm, base + Vector((0.02 * math.cos(la), 0.02 * math.sin(la), 0.0)), la, L, 0.055, 0.42 + 0.06 * (j % 3), 0.18, leaf)


def amber_relief(bm, K):
    """Tile fins on the chord wall's hall face (x = CX_HALL, facing +x), z 2.5 .. 3.45, y -4.9 .. 4.9: their tops a swell,
    a bronze rail under them, a bronze sun over the pass."""
    x0 = K["CX_HALL"]
    tile, tile2, bronze = M("RS_AmberTile"), M("RS_TerrazzoAmber"), M("RS_Bronze")
    n = 45
    for k in range(n):
        y = -4.84 + 9.68 * k / (n - 1)
        top = 3.08 + 0.3 * math.sin(y * 1.1) * math.cos(y * 0.21)
        if abs(y) < 0.62:
            top = min(top, 2.8)
        z0 = 2.5 + 0.04 * (k % 2)
        bx(bm, tile if k % 2 else tile2, x0, x0 + 0.05 + 0.025 * (k % 3 == 0), y - 0.07, y + 0.07, z0, top, faces="XyYzZ")
    bx(bm, bronze, x0, x0 + 0.07, -4.95, 4.95, 2.44, 2.47, faces="XyYzZ")
    # the sun: a bronze disc standing proud of the wall on its own edge band, rays as short fins round it
    zc, r, seg = 3.22, 0.3, 20
    ring_f = [Vector((x0 + 0.09, r * math.cos(2 * math.pi * i / seg), zc + r * math.sin(2 * math.pi * i / seg))) for i in range(seg)]
    ring_b = [Vector((x0, p.y, p.z)) for p in ring_f]
    oq(bm, ring_f, tile2, (1, 0, 0))
    for i in range(seg):
        j = (i + 1) % seg
        mid = (ring_f[i] + ring_f[j]) / 2
        oq(bm, [ring_b[i], ring_b[j], ring_f[j], ring_f[i]], bronze, (0, mid.y, mid.z - zc))
    for i in range(12):
        a = 2 * math.pi * (i + 0.5) / 12
        if math.sin(a) < -0.2:
            continue                                   # no rays down into the swell
        c, s_ = math.cos(a), math.sin(a)
        p0, p1 = (r + 0.06, r + 0.24)
        w = 0.022
        q = [(x0 + 0.04, c * p0 - s_ * w, zc + s_ * p0 + c * w), (x0 + 0.04, c * p1 - s_ * w * 0.4, zc + s_ * p1 + c * w * 0.4),
             (x0 + 0.04, c * p1 + s_ * w * 0.4, zc + s_ * p1 - c * w * 0.4), (x0 + 0.04, c * p0 + s_ * w, zc + s_ * p0 - c * w)]
        oq(bm, q, tile, (1, 0, 0))
        qc = sum((Vector(p) for p in q), Vector()) / 4
        for a_, b_ in ((0, 1), (1, 2), (2, 3), (3, 0)):
            pa, pb = Vector(q[a_]), Vector(q[b_])
            out = (pa + pb) / 2 - qc
            out.x = 0.0
            oq(bm, [Vector((x0, pa.y, pa.z)), Vector((x0, pb.y, pb.z)), pb, pa], tile, tuple(out))


def bud_vase(bm, x, y, z):
    """Amber glass bud vase with one white flower on a stem and a leaf."""
    amber, green, white = M("RS_BottleAmber"), M("RS_Bottle"), M("RS_Linen")
    lathe(bm, [(0.028, z + 0.001), (0.031, z + 0.04), (0.012, z + 0.13), (0.014, z + 0.15)], [amber], seg=6,
          c=(x, y, 0), cap0=False, cap1=True)
    top = Vector((x + 0.02, y + 0.01, z + 0.33))
    tube(bm, (x, y, z + 0.14), tuple(top), 0.003, green, seg=3, caps=False)
    _leaf(bm, Vector((x + 0.006, y, z + 0.2)), 0.6, 0.07, 0.012, 0.03, 0.02, green)
    lathe(bm, [(0.0, top.z - 0.012), (0.028, top.z + 0.008), (0.0, top.z + 0.02)], [white], seg=5,
          c=(top.x, top.y, 0), cap0=False, cap1=False)


def table_vases(bm, plan, K):
    TABLE_Z, R_SQUARE = K["TABLE_Z"], K["R_SQUARE"]
    for t in plan:
        c = t["c"]
        if t["shape"] == "round":
            p = c
        else:
            p = c + U(t["yaw"] + 180.0) * (R_SQUARE - 0.12)     # the free side (seats at yaw +90 / +270)
        bud_vase(bm, p.x, p.y, TABLE_Z)


def cloak_coats(bm, K):
    """Coats on hangers on the cloakroom's rail (y -9.05, z 1.72, x 1.6 .. 2.8), each hanging across the rail."""
    CLOAK = K["CLOAK"]
    mats = ["RS_Dark", "RS_Granite", "RS_Linen", "RS_Walnut", "RS_Dark"]
    y = -9.05
    xs = [CLOAK[0] + 0.22 + k * 0.24 for k in range(5)]
    for k, x in enumerate(xs):
        if k == 3:
            continue                                       # an empty hanger
        mi = M(mats[k])
        L = 0.78 if k % 2 == 0 else 0.62
        rings = []
        for z, hw, t in ((1.66, 0.11, 0.03), (1.6, 0.2, 0.05), (1.66 - L * 0.5, 0.19, 0.055), (1.66 - L, 0.22, 0.06)):
            rings.append([Vector((x - t, y - hw, z)), Vector((x + t, y - hw, z)), Vector((x + t, y + hw, z)), Vector((x - t, y + hw, z))])
        for a, b in zip(rings, rings[1:]):
            for i in range(4):
                j = (i + 1) % 4
                mid = (a[i] + a[j] + b[i] + b[j]) / 4
                oq(bm, [a[i], a[j], b[j], b[i]], mi, (mid.x - x, mid.y - y, 0.0))
        oq(bm, rings[-1], mi, (0, 0, -1))
        oq(bm, rings[0], mi, (0, 0, 1))
        tube(bm, (x, y, 1.66), (x, y, 1.75), 0.004, M("RS_Bronze"), seg=3, caps=False)
    # the empty hanger
    x = xs[3]
    tube(bm, (x, y - 0.2, 1.62), (x, y, 1.69), 0.006, M("RS_Walnut"), seg=3, caps=False)
    tube(bm, (x, y, 1.69), (x, y + 0.2, 1.62), 0.006, M("RS_Walnut"), seg=3, caps=False)
    tube(bm, (x, y, 1.69), (x, y, 1.75), 0.003, M("RS_Bronze"), seg=3, caps=False)


# ---- round 5 (2026-12-22): soft drapes, a walnut sill, a chord-wall wainscot, terrazzo borders ---------------------------
DRAPE_ANGLES = [7.5 + 15.0 * k for k in range(-10, 10) if 7.5 + 15.0 * k not in (-97.5, -82.5)]   # the mullions, not the door's


def drum_drapes(bm, K):
    """Amber drapes gathered at the drum's mullions (one at every segment joint but the door's), floor to the head band:
    a wave of round pleats deepening toward the hem, cinched by a bronze tie at 1.15 m and flaring below it; a bronze
    track round the drum under the head band. Two faces 3 mm apart (the promenade sees the backs through the glass)."""
    R_IN, HEAD_Z = K["R_IN"], K["HEAD_Z"]
    mat, bronze = M("RS_AmberTile"), M("RS_Bronze")
    rb = R_IN - 0.13                      # the drapes' back plane (the joint's vertex is at R_IN / cos 7.5 = 10.0)
    ztop = HEAD_Z - 0.06
    rows = [(ztop, 0.64, 0.02), (2.35, 0.56, 0.04), (1.15, 0.26, 0.05), (0.55, 0.46, 0.055), (0.015, 0.58, 0.06)]
    seg, npl = 4, 4
    cols = seg * npl
    for a in DRAPE_ANGLES:
        rad, tan = U(a), U(a + 90.0)
        inn = -rad
        grid = []
        for z, W, amp in rows:
            row = []
            for k in range(cols + 1):
                s = (k / cols - 0.5) * W
                d = amp * (0.5 - 0.5 * math.cos(2 * math.pi * k / seg))
                p = rad * rb + tan * s + inn * d
                row.append(Vector((p.x, p.y, z)))
            grid.append(row)
        for up, lo in zip(grid, grid[1:]):
            for k in range(cols):
                q = [lo[k], lo[k + 1], up[k + 1], up[k]]
                n = (q[1] - q[0]).cross(q[3] - q[0])
                if n.length < 1e-9:
                    continue
                n.normalize()
                if n.xy.dot(inn) < 0:
                    n = -n
                oq(bm, q, mat, tuple(n))
                back = Vector((rad.x, rad.y, 0.0)) * 0.003
                oq(bm, [v + back for v in q], mat, tuple(-n))
        # the tie: a bronze band across the cinched waist
        zt = rows[2][0]
        w = rows[2][1] / 2 + 0.015
        p0 = rad * (rb - rows[2][2] - 0.012) + tan * -w
        p1 = rad * (rb - rows[2][2] - 0.012) + tan * w
        tube(bm, (p0.x, p0.y, zt), (p1.x, p1.y, zt), 0.012, bronze, seg=4, caps=True)
    # the track: a slim bronze bar along each glazed segment under the head band
    for k in range(-10, 10):
        a0, a1 = 7.5 + 15.0 * k, 7.5 + 15.0 * (k + 1)
        if a1 > 150.0 or a0 < -150.0:
            continue
        r = rb - 0.03
        p0, p1 = U(a0) * (r / math.cos(math.radians(7.5))), U(a1) * (r / math.cos(math.radians(7.5)))
        tube(bm, (p0.x, p0.y, ztop + 0.025), (p1.x, p1.y, ztop + 0.025), 0.014, bronze, seg=4, caps=False)


def walnut_sill(bm, K):
    """A walnut board capping the concrete sill band inside every glazed segment (not the door's), 8 cm deep."""
    R_IN, SILL_Z = K["R_IN"], K["SILL_Z"]
    wal, dark = M("RS_Walnut"), M("RS_DarkWood")
    for c in [15.0 * k for k in range(-9, 10)]:
        if c == -90.0:
            continue
        rad, tan = U(c), U(c + 90.0)
        half = R_IN * math.tan(math.radians(7.5)) - 0.09
        pts = []
        for s, d in ((-half, 0.0), (half, 0.0), (half, 0.085), (-half, 0.085)):
            p = rad * (R_IN - d) + tan * s
            pts.append(p)
        top = [Vector((p.x, p.y, SILL_Z + 0.03)) for p in pts]
        bot = [Vector((p.x, p.y, SILL_Z - 0.005)) for p in pts]
        oq(bm, top, wal, (0, 0, 1))
        oq(bm, [bot[2], bot[3], top[3], top[2]], dark, tuple(-rad) + (0.0,))
        for i, j, sg in ((0, 3, -1), (1, 2, 1)):
            oq(bm, [bot[i], bot[j], top[j], top[i]], dark, tuple(tan * sg) + (0.0,))


def chord_wainscot(bm, K):
    """Walnut panelling to 1.05 m on the chord wall's free stretches (between the bar, the pass counter and the kitchen
    door), a dark capping rail over it."""
    x0 = K["CX_HALL"]
    BY, KD, DH = K["BY"], K["KDOOR_Y"], K["DOOR_HOLE"][0]
    spans = [(-BY + 0.25, K["BAR"][2] - 0.12), (-2.0, K["PASS_COUNTER"][2] - 0.04), (K["PASS_COUNTER"][3] + 0.04, KD - DH / 2 - 0.1),
             (KD + DH / 2 + 0.1, BY - 0.25)]
    wal, dark = M("RS_Walnut"), M("RS_DarkWood")
    for y0, y1 in spans:
        if y1 - y0 < 0.2:
            continue
        bx(bm, wal, x0, x0 + 0.02, y0, y1, 0.0, 1.0, faces="XyYZ")
        n = max(1, int(round((y1 - y0) / 0.6)))
        for k in range(n):
            a = y0 + (y1 - y0) * k / n + 0.06
            b = y0 + (y1 - y0) * (k + 1) / n - 0.06
            bx(bm, wal, x0 + 0.02, x0 + 0.036, a, b, 0.14, 0.86, faces="XyYzZ")         # a raised panel, 16 mm proud
        bx(bm, dark, x0, x0 + 0.045, y0 - 0.01, y1 + 0.01, 1.0, 1.05, faces="XyYZz")


def terrazzo_border(bm, K):
    """A dark terrazzo band along the glass (r 9.0 .. the wall), 13 mm proud, with a thin amber line on its inner edge: the
    floor's border."""
    hall_r = K["hall_r"]
    dark, amber = M("RS_TerrazzoDark"), M("RS_TerrazzoAmber")
    z = 0.013                             # a raised border (the lint's 12 mm: no faces on the floor's faces)
    for k in range(-20, 20):
        a0, a1 = 7.5 * k, 7.5 * (k + 1)
        if abs(a0) > 142.5 or abs(a1) > 142.5:
            continue
        def ring(r_of):
            return [Vector((U(a)[0] * r_of(a), U(a)[1] * r_of(a), z)) for a in (a0, a1)]
        outer = ring(lambda a: hall_r(a) - 0.002)
        b_in = ring(lambda a: 9.0 / math.cos(math.radians((a % 15.0) - 7.5)))
        l_in = ring(lambda a: 8.94 / math.cos(math.radians((a % 15.0) - 7.5)))
        oq(bm, [b_in[0], b_in[1], outer[1], outer[0]], dark, (0, 0, 1))
        oq(bm, [l_in[0], l_in[1], b_in[1], b_in[0]], amber, (0, 0, 1))
        oq(bm, [l_in[0] - Vector((0, 0, z)), l_in[1] - Vector((0, 0, z)), l_in[1], l_in[0]], amber,
           (-U((a0 + a1) / 2)[0], -U((a0 + a1) / 2)[1], 0.0))


def table_runners(bm, plan, K):
    """An amber runner over every cloth: across the round tables on the diagonal between the places (the vase on its
    middle), along the square tables' free axis. Flat, 8 mm over the cloth (no flicker against it)."""
    TABLE_Z, R_SQUARE = K["TABLE_Z"], K["R_SQUARE"]
    mat = M("RS_AmberTile")
    for t in plan:
        c = t["c"]
        if t["shape"] == "round":
            d, hl, hw = U(t["yaw"] + 45.0), 0.455, 0.13
        else:
            d, hl, hw = U(t["yaw"]), R_SQUARE - 0.02, 0.1
        n = Vector((-d.y, d.x))
        q = [c - d * hl - n * hw, c + d * hl - n * hw, c + d * hl + n * hw, c - d * hl + n * hw]
        oq(bm, [Vector((p.x, p.y, TABLE_Z + 0.008)) for p in q], mat, (0, 0, 1))


def column_fins(bm, K):
    """The central column clad from above the aspidistras to under the ceiling's ribs in amber tile fins (the relief's
    two ambers in turn, 24 round it), a bronze collar at both ends: the hall's centrepiece seen from the door."""
    R = K["COLUMN_R"]
    tile, tile2, bronze = M("RS_AmberTile"), M("RS_TerrazzoAmber"), M("RS_Bronze")
    z0, z1 = 0.95, 3.25
    n = 24
    for k in range(n):
        a0, a1 = 360.0 * (k + 0.12) / n, 360.0 * (k + 0.88) / n
        am = (a0 + a1) / 2
        d = 0.045 + (0.02 if k % 3 == 0 else 0.0)
        ri, ro = R - 0.002, R + d
        p = [U(a0) * ri, U(a1) * ri, U(a1) * ro, U(a0) * ro]
        mi = tile if k % 2 else tile2
        oq(bm, [Vector((p[3].x, p[3].y, z0)), Vector((p[2].x, p[2].y, z0)), Vector((p[2].x, p[2].y, z1)), Vector((p[3].x, p[3].y, z1))],
           mi, tuple(U(am)) + (0.0,))
        for (pa, pb, ang) in ((p[0], p[3], a0 - 90.0), (p[1], p[2], a1 + 90.0)):
            oq(bm, [Vector((pa.x, pa.y, z0)), Vector((pb.x, pb.y, z0)), Vector((pb.x, pb.y, z1)), Vector((pa.x, pa.y, z1))],
               mi, tuple(U(ang)) + (0.0,))
    for zc in (z0, z1):
        lathe(bm, [(R + 0.08, zc - 0.04), (R + 0.08, zc + 0.04)], [bronze], seg=24, cap0=True, cap1=True)


def build(ins, fur, plan, K):
    """K: building.py's measures (PLANTER_IN, COLUMN_R, CX_HALL, TABLE_Z, R_SQUARE, CLOAK)."""
    for name, bm, fn in (("planter_plants", ins, planter_plants), ("amber_relief", ins, amber_relief),
                         ("table_vases", fur, lambda b, K: table_vases(b, plan, K)), ("cloak_coats", fur, cloak_coats),
                         ("drum_drapes", ins, drum_drapes), ("walnut_sill", ins, walnut_sill), ("chord_wainscot", ins, chord_wainscot),
                         ("terrazzo_border", ins, terrazzo_border),
                         ("table_runners", ins, lambda b, K: table_runners(b, plan, K)), ("column_fins", ins, column_fins)):
        a = _tris(bm)
        fn(bm, K)
        STATS[name] = _tris(bm) - a
    for k, v in STATS.items():
        print("DRESS %-15s %5d tris" % (k, v), flush=True)
