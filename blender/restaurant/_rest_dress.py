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


def build(ins, fur, plan, K):
    """K: building.py's measures (PLANTER_IN, COLUMN_R, CX_HALL, TABLE_Z, R_SQUARE, CLOAK)."""
    for name, bm, fn in (("planter_plants", ins, planter_plants), ("amber_relief", ins, amber_relief),
                         ("table_vases", fur, lambda b, K: table_vases(b, plan, K)), ("cloak_coats", fur, cloak_coats)):
        a = _tris(bm)
        fn(bm, K)
        STATS[name] = _tris(bm) - a
    for k, v in STATS.items():
        print("DRESS %-15s %5d tris" % (k, v), flush=True)
