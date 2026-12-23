"""The harbour's dressing along the pier (docs/city/harbour.md): built with the lighthouse (hyperboloid_tower.py, plot
P-PIER) so it shares the town kit's CT_* materials and needs no new mesh pipeline. Static, no lights of its own (the
pier lamps' lights stay the public spaces' pool, tools/public_spaces.py; these are only their standards), no ticks.

  - the deck's edges: timber fender piles every 3.5 m and a timber rubbing strake (wale) along both sides and round
    the head's three sides (not the seaward edge: the motor ship's landing stage), iron mooring rings on the wale,
    tyre fenders on ropes where boats lie (the rowing boat's landing on the south side, the davits on the north);
  - the concrete piles and the timber ones weathered at the waterline: a wet tide mark under the high water of
    springs, a green algae band under it, dark weed lower down (the tide falls 4.5 m: tides.md);
  - steel ladders down to the water with grab hoops over the railing, a bollard and a cleat at each, a life-buoy
    stand, rope coils;
  - the harbour lamp standards (cast post, glazed lantern) at the public spaces' pier lamp points;
  - boats at rest. The tide makes a static boat afloat impossible (it would hang in the air at low water), so they are
    out of the water: a rowing boat hoisted in davits on the head's north side, one upturned on trestles on the
    deck, a small fishing boat chocked on a cradle for painting;
  - the fishermen's corner on the head (its north-seaward rim, clear of the rail slots): fish boxes, crates, a net
    heap with floats, a rope coil, a lobster pot; a smaller stack at the south-seaward corner.

Everything is placed in the pier's own frame (u = metres north of its axis, d = metres out from the seawall's top, z
over the head's deck = T0) from the same plan the deck is built from (tools/city_mesh.py pier(), city_plan.py);
the layout constants the public spaces also read are in tools/city/harbour_layout.py.
"""
import json
import math
import os
import sys

import interior_kit
import geom

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tools", "city"))
import harbour_layout as HL  # noqa: E402

WOOD, WOODL, STEEL, RUBBER = "CT_Wood", "CT_WoodLight", "CT_Steel", "CT_Rubber"
OLDWOOD = "CT_Door"                 # dark weathered timber: the fender piles and the wale
ROPE, TAR = "CT_Paper", "CT_Leather"
WET, ALGAE, WEED = "CT_Rubber", "CT_Shrub", "CT_Baize"    # the black lichen at high water, green algae, weed


class Pier:
    """The pier's frame in the building's: P(u, d, z) -> building point, yaw(deg in the pier frame) -> kit yaw."""

    def __init__(self):
        with open(os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "City", "city_plan.json")) as f:
            plan = json.load(f)
        plot = next(p for p in plan["plots"] if p["id"] == "P-PIER")
        self.front = plot["front"]
        a = math.radians(plot["yaw"])
        self.s, self.c = math.sin(a), math.cos(a)
        fr = HL.frame()
        self.f = fr
        # map -> building (tools/city/interiors.py local_to_world inverted: the matrix is its own inverse)
        ox, oy = self.m2b(fr["x0"], fr["y0"])
        self.O = (ox, oy)
        ex, ey = self.m2b(fr["x0"] + fr["nx"], fr["y0"] + fr["ny"])
        self.D = (ex - ox, ey - oy)                       # seaward
        ex, ey = self.m2b(fr["x0"] + fr["ux"], fr["y0"] + fr["uy"])
        self.U = (ex - ox, ey - oy)                       # north
        self.yaw0 = math.degrees(math.atan2(self.U[1], self.U[0]))   # a piece's local +x = north, +y = seaward

    def m2b(self, x, y):
        dx, dy = x - self.front[0], y - self.front[1]
        return (dx * self.s - dy * self.c, -dx * self.c - dy * self.s)

    def xy(self, u, d):
        return (self.O[0] + self.U[0] * u + self.D[0] * d, self.O[1] + self.U[1] * u + self.D[1] * d)

    def piece(self, B, u, d, z, name, yaw=0.0, kind="floor"):
        """A kit piece at (u, d, z); its local +x north and +y seaward turned by yaw (deg, counter-clockwise)."""
        x, y = self.xy(u, d)
        p = interior_kit._P(B, x, y, z, self.yaw0 + yaw, name)
        p.kind = kind
        return p

    def bed(self, u, d):
        """The sea bed under (u, d), building z."""
        import world_map as W
        x = self.f["x0"] + self.f["ux"] * u + self.f["nx"] * d
        y = self.f["y0"] + self.f["uy"] * u + self.f["ny"] * d
        return W.height(x, y) - HL.T0


def shell(p):
    """Finish a piece into the building's shell (B.m: it collides, by its own shape) instead of the detail mesh: the
    kit's solid cores are visible steel prisms, which a slender post or a boat cannot hide."""
    keep = p.B.detail
    p.B.detail = p.B.m
    try:
        return p.done()
    finally:
        p.B.detail = keep


def collider(B, P, u, d, z0, z1, r, mat=STEEL, segs=6):
    """A low prism in the shell (collision) hidden inside a slender visible piece drawn in the detail mesh."""
    poly = []
    for k in range(segs):
        a = 2 * math.pi * (k + 0.5) / segs
        poly.append(P.xy(u + r * math.cos(a), d + r * math.sin(a)))
    if sum(poly[i][0] * poly[(i + 1) % segs][1] - poly[(i + 1) % segs][0] * poly[i][1] for i in range(segs)) < 0:
        poly = poly[::-1]
    geom.prism(B.m, mat, poly, z0, z1, top=True, bottom=False)


# ---------------------------------------------------------------------------------------------------------- shapes
def _add(a, b):
    return tuple(a[i] + b[i] for i in range(3))


def oface(p, mat, q, out):
    """A face whose normal goes along out (or away from the point out when out is a 4-tuple ('pt', x, y, z))."""
    n = geom.cross(geom.sub(q[1], q[0]), geom.sub(q[2], q[0]))
    if len(out) == 4:
        mid = tuple(sum(v[i] for v in q) / len(q) for i in range(3))
        out = geom.sub(mid, out[1:])
    if sum(n[i] * out[i] for i in range(3)) < 0:
        q = q[::-1]
    if len(q) == 4:
        # a twisted quad (a hull's bilge) goes as two triangles: each its own plane, its own planar UVs
        nn = geom.norm(n) if any(abs(c) > 1e-12 for c in n) else (0.0, 0.0, 1.0)
        off = abs(sum(nn[i] * (q[3][i] - q[0][i]) for i in range(3)))
        if off > 0.003:
            p.face(mat, [q[0], q[1], q[2]])
            p.face(mat, [q[0], q[2], q[3]])
            return
    p.face(mat, q)


def torus(p, mat, c, ax, R, r, n=14, m=6, mats=None, arc=1.0):
    """A ring of tube radius r round the axis ax (a unit vector) through c; mats(k) picks a segment's material."""
    ref = (0.0, 0.0, 1.0) if abs(ax[2]) < 0.9 else (1.0, 0.0, 0.0)
    e1 = geom.norm(geom.cross(ax, ref))
    e2 = geom.cross(ax, e1)
    N = n if arc >= 1.0 else max(2, int(n * arc))

    def pt(i, j):
        a = 2 * math.pi * arc * i / (n if arc >= 1.0 else N)
        b = 2 * math.pi * j / m
        rad = tuple(e1[k] * math.cos(a) + e2[k] * math.sin(a) for k in range(3))
        cr = tuple(c[k] + rad[k] * R for k in range(3))
        return tuple(cr[k] + rad[k] * r * math.cos(b) + ax[k] * r * math.sin(b) for k in range(3)), cr

    for i in range(N):
        mt = mats(i) if mats else mat
        for j in range(m):
            a0, c0 = pt(i, j)
            a1, c1 = pt(i + 1, j)
            b1, _ = pt(i + 1, j + 1)
            b0, _ = pt(i, j + 1)
            cc = tuple((c0[k] + c1[k]) / 2 for k in range(3))
            oface(p, mt, [a0, a1, b1, b0], ("pt",) + cc)


def _h(*v):
    """A repeatable 0..1 from numbers (no random module: the build stays the same build to build)."""
    s = 0.0
    for k, x in enumerate(v):
        s += x * (12.9898 + 7.233 * k)
    return math.sin(s) * 43758.5453 % 1.0


def blob(p, mat, cu, cd, z, rx, ry, seed=0.0, rot=0.0, n=10, rag=0.3):
    """A flat ragged patch lying on z, up (a stain, a damp patch, a puddle): a fan from its middle, so a ragged
    (star-shaped) outline still triangulates cleanly."""
    c, s = math.cos(rot), math.sin(rot)
    ring = []
    for k in range(n):
        a = 2 * math.pi * k / n
        r = 1 + rag * math.sin(3 * a + seed * 2.3) + rag * 0.5 * math.cos(5 * a + seed * 1.7)
        x, y = rx * r * math.cos(a), ry * r * math.sin(a)
        ring.append((cu + x * c - y * s, cd + x * s + y * c, z))
    for k in range(n):
        oface(p, mat, [(cu, cd, z), ring[k], ring[(k + 1) % n]], (0.0, 0.0, 1.0))


def coil(p, x, y, z, R=0.3, turns=4, r=0.022, mat=ROPE):
    """A rope coil lying flat: rings stacked and slightly inset, one tail."""
    for k in range(turns):
        torus(p, mat, (x, y, z + r + k * r * 1.6), (0.0, 0.0, 1.0), R - k * 0.012, r, n=12, m=4)
    p.rod(mat, (x + R, y, z + r), (x + R + 0.35, y - 0.25, z + r), w=r * 2, sides=5)


def bollard(B, P, u, d, z=0.0, eye=0.0):
    """A cast-iron mooring bollard: a waisted post with a fat cap, bolted on a plate. eye: a mooring line's eye
    dropped over it (the line's lead, deg in the pier frame), its slack laid along the deck to a coil."""
    p = P.piece(B, u, d, z, "harbour_bollard")
    if eye:
        torus(p, TAR, (0.0, 0.0, 0.27), (0.0, 0.0, 1.0), 0.17, 0.024, n=10, m=4)
        a = math.radians(eye)
        p.tube(TAR, [(0.17 * math.cos(a), 0.17 * math.sin(a), 0.27), (0.45 * math.cos(a), 0.45 * math.sin(a), 0.05),
                     (0.8 * math.cos(a), 0.8 * math.sin(a), 0.025)], w=0.045, sides=5)
    p.box(STEEL, -0.26, 0.26, -0.26, 0.26, 0.0, 0.04, f="xXyYZ")
    p.lathe(STEEL, 0.0, 0.0, [(0.2, 0.04), (0.17, 0.12), (0.14, 0.38), (0.15, 0.44), (0.22, 0.5), (0.22, 0.56),
                              (0.17, 0.6), (0.0, 0.62)], segs=10, top=False)
    # wear: the waist polished bright by the lines, rust bleeding at the foot and down the plate's bolts
    p.lathe("CT_Aluminium", 0.0, 0.0, [(0.152, 0.2), (0.146, 0.27), (0.142, 0.35)], segs=10, top=False)
    p.lathe(TAR, 0.0, 0.0, [(0.205, 0.039), (0.192, 0.075), (0.176, 0.11)], segs=10, top=False)
    p.lathe("CT_Aluminium", 0.0, 0.0, [(0.226, 0.5), (0.226, 0.53)], segs=10, top=False)
    for sx, sy in ((-0.2, -0.2), (0.2, -0.2), (0.2, 0.2), (-0.2, 0.2)):
        p.cyl(STEEL, sx, sy, 0.04, 0.07, 0.025, segs=4)
        p.cyl(TAR, sx, sy, 0.04, 0.043, 0.042, segs=5)
    collider(B, P, u, d, z, z + 0.58, 0.13)
    return p.done()


def cleat(B, P, u, d, z=0.0, yaw=0.0):
    """A deck cleat (horned), a short rope tail hitched round it."""
    p = P.piece(B, u, d, z, "harbour_cleat", yaw)
    p.box(STEEL, -0.06, 0.06, -0.14, 0.14, 0.0, 0.03)
    p.cyl(STEEL, 0.0, -0.08, 0.03, 0.12, 0.035, segs=6)
    p.cyl(STEEL, 0.0, 0.08, 0.03, 0.12, 0.035, segs=6)
    p.rod(STEEL, (0.0, -0.24, 0.14), (0.0, 0.24, 0.14), w=0.06, sides=6, caps=True)
    torus(p, ROPE, (0.0, 0.0, 0.1), (0.0, 1.0, 0.0), 0.07, 0.018, n=10, m=5)
    return p.done()


def life_buoy_stand(B, P, u, d, z=0.0, yaw=0.0):
    """A white post with a red cabinet roof and a red-and-white ring hung on it, a coiled heaving line."""
    p = P.piece(B, u, d, z, "harbour_lifebuoy", yaw)
    p.box("CT_ConcreteDark", -0.14, 0.14, -0.14, 0.14, 0.0, 0.12)
    p.box("CT_SteelWhite", -0.05, 0.05, -0.05, 0.05, 0.12, 1.62)
    p.box("CT_SteelRed", -0.32, 0.32, -0.12, 0.06, 1.62, 1.68)
    p.box("CT_SteelRed", -0.04, 0.04, -0.12, -0.05, 1.2, 1.62, f="xXyYz")
    torus(p, "CT_PlasterRed", (0.0, -0.17, 1.12), (0.0, 1.0, 0.0), 0.29, 0.075, n=16, m=5,
          mats=lambda k: "CT_PlasterRed" if (k // 2) % 2 == 0 else "CT_TileWhite")
    torus(p, ROPE, (0.0, -0.17, 1.12), (0.0, 1.0, 0.0), 0.3, 0.012, n=8, m=3)
    collider(B, P, u, d, z + 0.12, z + 1.6, 0.045, mat="CT_SteelWhite", segs=4)
    return p.done()


def lamp(B, P, u, d, z=0.0):
    """A harbour lamp standard: a fluted cast post on a stepped foot, a ladder bar, a four-pane lantern with a
    domed hood. The lantern's glass (CT_Opal) is centred on the public spaces' light point, 4.7 m over the foot."""
    p = P.piece(B, u, d, z, "harbour_lamp")
    p.lathe("CT_ConcreteDark", 0.0, 0.0, [(0.3, 0.0), (0.3, 0.18), (0.24, 0.2), (0.24, 0.3), (0.0, 0.31)], segs=8)
    p.lathe(STEEL, 0.0, 0.0, [(0.17, 0.3), (0.17, 0.42), (0.12, 0.5), (0.13, 0.9), (0.09, 1.0), (0.075, 1.05),
                              (0.06, 3.9), (0.08, 3.95), (0.08, 4.05), (0.1, 4.12), (0.0, 4.14)], segs=8, top=False)
    p.rod(STEEL, (-0.32, 0.0, 3.62), (0.32, 0.0, 3.62), w=0.035, sides=6, caps=True)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        p.rod(STEEL, (0.15 * math.cos(a), 0.15 * math.sin(a), 4.12), (0.2 * math.cos(a), 0.2 * math.sin(a), 5.0),
              w=0.025, sides=4)
    p.lathe("CT_OpalOut", 0.0, 0.0, [(0.0, 4.2), (0.13, 4.2), (0.18, 4.9), (0.0, 4.9)], segs=4, top=False, a0=0.0)
    p.lathe(STEEL, 0.0, 0.0, [(0.27, 4.98), (0.28, 5.02), (0.2, 5.12), (0.08, 5.22), (0.03, 5.32), (0.0, 5.36)], segs=8,
            top=False, bottom=True, a0=0.0)
    collider(B, P, u, d, z + 0.3, z + 3.0, 0.05)
    return p.done()


def ladder(B, P, side, d, z_bed):
    """A steel ladder on the deck's side face, from the bed up past the kerb, grab hoops over the railing."""
    u0 = side * (HL.PIER_W / 2 + HL.FENDER_OUT + 0.06)    # the stiles stand off the fenders
    p = P.piece(B, 0.0, d, 0.0, "harbour_ladder", kind="detail")
    for o in (-0.24, 0.24):
        p.rod(STEEL, (u0, d * 0 + o, z_bed), (u0, o, 1.1), w=0.06, sides=6)
        # the hoop: up past the railing's top, over, down onto the kerb
        p.tube(STEEL, [(u0, o, 1.1), (u0 - side * 0.12, o, 1.3), (u0 - side * 0.35, o, 1.36),
                       (side * (HL.PIER_W / 2 - 0.15) + side * 0.05, o, 1.25), (side * (HL.PIER_W / 2 - 0.15), o, 0.2)],
               w=0.05, sides=6)
        for zz in (-0.3, -1.3, -2.3):
            p.rod(STEEL, (u0, o, zz), (side * (HL.PIER_W / 2 + 0.02), o, zz), w=0.04, sides=4)
    zz = 0.0
    while zz > z_bed + 0.1:
        p.rod(STEEL, (u0, -0.24, zz), (u0, 0.24, zz), w=0.035, sides=6)
        zz -= 0.3
    # weed and the tide's dark on the lower rungs' stiles (a sleeve)
    for o in (-0.24, 0.24):
        zt = min(HL.HW_LOCAL - 0.3, 0.0)
        if z_bed < zt:
            p.rod(ALGAE, (u0, o, z_bed), (u0, o, zt), w=0.068, sides=6)
    return p.done()


def tyre(p, u, d, z, side, rope_top=-0.05):
    """A lorry tyre hung flat against the fenders on a rope from the deck edge."""
    uu = side * (HL.PIER_W / 2 + HL.FENDER_OUT + 0.17)
    torus(p, RUBBER, (uu, d, z), (side * 1.0, 0.0, 0.0), 0.36, 0.13, n=12, m=5)
    p.rod(ROPE, (side * (HL.PIER_W / 2 + HL.FENDER_OUT), d, rope_top), (uu, d, z + 0.47), w=0.03, sides=4)


# ---------------------------------------------------------------------------------------------------------- the edge
def edges(B, P):
    """Fender piles, wale, rings and the weathering of the piles."""
    f = P.f
    W2, HH, head0, hc = HL.PIER_W / 2, HL.PIER_HEAD / 2, f["head0"], f["hc"]
    runs = []        # (u along which the face lies or None, (u0, d0), (u1, d1), outward unit (du, dd))
    for side in (-1, 1):
        runs.append(((side * W2, 1.0), (side * W2, head0), (side, 0)))
        runs.append(((side * W2, head0), (side * HH, head0), (0, -1)))
        runs.append(((side * HH, head0), (side * HH, hc + HH), (side, 0)))
    wale = P.piece(B, 0.0, 0.0, 0.0, "harbour_wale", kind="detail")
    rings = P.piece(B, 0.0, 0.0, 0.0, "harbour_rings", kind="detail")
    for (a, b, (ou, od)) in runs:
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        tu, td = (b[0] - a[0]) / L, (b[1] - a[1]) / L
        n = max(1, int(L / HL.FENDER_STEP))
        T = HL.FENDER_OUT

        def at(s, off):
            return (a[0] + tu * s + ou * off, a[1] + td * s + od * off)

        for k in range(n + 1):
            s = min(L - 0.15, max(0.15, k * L / n))
            cu, cd = at(s, T / 2)
            zb = P.bed(cu, cd) - 0.3
            # the fender pile (timber, 0.24 square) from the bed to just under the deck's top
            h = T / 2
            wale.box(OLDWOOD, cu - h, cu + h, cd - h, cd + h, zb, -0.06, f="xXyYZ")
            weather(wale, cu, cd, h + 0.01, zb, light=True)
            # a galvanised cap on the pile's head (seen over the rail), and the through-bolt holding it to the wale:
            # a square washer and nut on the wale's face, a rust run under it
            wale.box(STEEL, cu - h - 0.012, cu + h + 0.012, cd - h - 0.012, cd + h + 0.012, -0.06, -0.035, f="xXyYZ")
            bu, bd = at(s, T + 0.2)
            e = 0.045
            u0, u1 = sorted((bu, bu + ou * 0.018)) if ou else (bu - e, bu + e)
            d0, d1 = sorted((bd, bd + od * 0.018)) if od else (bd - e, bd + e)
            wale.box(STEEL, u0, u1, d0, d1, -0.33, -0.24, f="xXyYZz")
            ru, rd = bu + ou * 0.004, bd + od * 0.004
            tu_, td_ = (0.0, 1.0) if ou else (1.0, 0.0)
            oface(wale, TAR, [(ru - tu_ * 0.03, rd - td_ * 0.03, -0.33), (ru + tu_ * 0.03, rd + td_ * 0.03, -0.33),
                              (ru + tu_ * 0.008, rd + td_ * 0.008, -0.41), (ru - tu_ * 0.008, rd - td_ * 0.008, -0.41)],
                  (ou, od, 0.0))
        # the wale: a strake along the piles' outside at the top
        p0, p1 = at(0.0, T), at(L, T)
        p2, p3 = at(L, T + 0.2), at(0.0, T + 0.2)
        for z0, z1 in ((-0.42, -0.14),):
            for q, o in (([(*p0, z0), (*p1, z0), (*p1, z1), (*p0, z1)], (-ou, -od, 0)),
                         ([(*p3, z0), (*p2, z0), (*p2, z1), (*p3, z1)], (ou, od, 0)),
                         ([(*p0, z1), (*p1, z1), (*p2, z1), (*p3, z1)], (0, 0, 1)),
                         ([(*p0, z0), (*p1, z0), (*p2, z0), (*p3, z0)], (0, 0, -1))):
                oface(wale, OLDWOOD, q, o)
        # iron mooring rings on the wale, between the piles, every ~10 m
        k = 1
        while k * 10.0 < L - 2.0:
            s = k * 10.0 + HL.FENDER_STEP / 2
            cu, cd = at(s, T + 0.22)
            rings.box(STEEL, cu - 0.05 if ou == 0 else cu - 0.02, cu + 0.05 if ou == 0 else cu + 0.02,
                      cd - 0.05 if od == 0 else cd - 0.02, cd + 0.05 if od == 0 else cd + 0.02, -0.33, -0.23)
            torus(rings, STEEL, (cu + ou * 0.02, cd + od * 0.02, -0.46), (tu, td, 0.0), 0.12, 0.018, n=8, m=3)
            k += 1
    wale.done()
    rings.done()
    # the concrete piles (city_mesh.py pier()): 0.7 square at u = +-(W/2 - 1.2) every 7 m from d 8; the head's 1 m
    piles = P.piece(B, 0.0, 0.0, 0.0, "harbour_pile_weather", kind="detail")
    s = 8.0
    while s < f["ln"]:
        for side in (-1, 1):
            u = side * (W2 - 1.2)
            weather(piles, u, s, 0.35 + 0.012, P.bed(u, s) - 2.0, rust=1 + int(_h(u, s) * 2.4))
        s += 7.0
    for du in (-1, 1):
        for ds in (-1, 1):
            u, d = du * (HH - 1.5), hc + ds * (HH - 1.5)
            weather(piles, u, d, 0.5 + 0.012, P.bed(u, d) - 2.0, rust=2)
    piles.done()


def weather(p, cu, cd, h, zb, light=False, rust=0):
    """Bands round a square pile of half-side h centred (cu, cd): weed, algae, the black lichen at high water. Each
    band's top is ragged (a tide's line, not a ruler's) and each lower band stands a few mm proud of the one over it
    and runs up under it, so every visible edge between two bands is a ragged top. A pale barnacle crust follows the
    algae's top. light: the timber fender piles, two bands, three steps a face. rust: streaks bled from the deck's
    reinforcement down that many of the pile's faces, from its head under the deck."""
    hw = HL.HW_LOCAL
    # (material, bottom, top, jag of the top, how far proud of the pile)
    bands = ((WET, hw - 0.75, hw + 0.14, 0.09, 0.003), (ALGAE, hw - 1.95, hw - 0.42, 0.17, 0.007),
             (WEED, hw - 3.2, hw - 1.55, 0.24, 0.011))
    if light:
        bands = ((WET, hw - 0.7, hw + 0.1, 0.1, 0.003), (ALGAE, hw - 2.4, hw - 0.38, 0.16, 0.007))
    seed = (cu * 13.1 + cd * 7.7) % 97
    ns = 3 if light else 6
    for mat, z0, z1, jag, off in bands:
        z0 = max(z0, zb)
        if z1 <= z0 + 0.05:
            continue
        hh = h + off
        corners = [(cu - hh, cd - hh), (cu + hh, cd - hh), (cu + hh, cd + hh), (cu - hh, cd + hh)]
        out = ("pt", cu, cd, (z0 + z1) / 2)
        for i in range(4):
            a, b = corners[i], corners[(i + 1) % 4]
            pts = [(a[0] + (b[0] - a[0]) * j / ns, a[1] + (b[1] - a[1]) * j / ns) for j in range(ns + 1)]
            # the corners' heights come from their place, so the band closes round the pile without a step
            tops = [z1 - jag * _h(seed, off, round(x - cu, 2), round(y - cd, 2)) for x, y in pts]
            for j in range(ns):
                oface(p, mat, [(*pts[j], z0), (*pts[j + 1], z0), (*pts[j + 1], tops[j + 1]), (*pts[j], tops[j])], out)
            if mat == ALGAE and not light:
                # barnacle crust: a pale lace just under the algae's ragged top, 2 mm proud of it
                pb = [(cu + (x - cu) * (hh + 0.002) / hh, cd + (y - cd) * (hh + 0.002) / hh) for x, y in pts]
                for j in range(ns):
                    if _h(seed, i, j, 4.4) < 0.45:
                        continue                 # broken: crust in patches, not a painted line
                    t0, t1 = tops[j] - 0.07, tops[j + 1] - 0.07
                    oface(p, "CT_Stone", [(*pb[j], t0 - 0.035), (*pb[j + 1], t1 - 0.035), (*pb[j + 1], t1), (*pb[j], t0)],
                          ("pt", cu, cd, t0))
    # rust bled from the deck's steel down the pile's head: a tapering brown streak or two on a face
    zt = -0.55
    faces = (((cu - h, cd - h), (cu + h, cd - h), (0, -1)), ((cu + h, cd - h), (cu + h, cd + h), (1, 0)),
             ((cu + h, cd + h), (cu - h, cd + h), (0, 1)), ((cu - h, cd + h), (cu - h, cd - h), (-1, 0)))
    for k in range(rust):
        fi = int(_h(seed, k, 3.1) * 4) % 4
        (ax, ay), (bx, by), (ox, oy) = faces[fi]
        t = 0.2 + 0.6 * _h(seed, k, 5.7)
        L = 0.5 + 1.6 * _h(seed, k, 9.3)
        w = 0.018 + 0.03 * _h(seed, k, 1.9)
        cx, cy = ax + (bx - ax) * t - ox * 0.008, ay + (by - ay) * t - oy * 0.008      # h is 1.2 cm off the pile
        tx, ty = (bx - ax) / (2 * h), (by - ay) / (2 * h)
        pts = [(cx - tx * w, cy - ty * w, zt), (cx + tx * w, cy + ty * w, zt),
               (cx + tx * w * 0.5, cy + ty * w * 0.5, zt - L * 0.6), (cx + tx * 0.006, cy + ty * 0.006, zt - L),
               (cx - tx * 0.006, cy - ty * 0.006, zt - L), (cx - tx * w * 0.6, cy - ty * w * 0.6, zt - L * 0.55)]
        oface(p, TAR, [pts[0], pts[5], pts[2], pts[1]], (ox, oy, 0.0))
        oface(p, TAR, [pts[5], pts[4], pts[3], pts[2]], (ox, oy, 0.0))


# ---------------------------------------------------------------------------------------------------------- the deck
GRATE_D0, GRATE_STEP = 15.0, 14.0        # the deck's drain gratings by the kerb, sides alternating


def deck_marks(B, P):
    """What years of use leave on the deck (all flat, a few mm over it, no collision): the precast slabs' tarred
    joints over every bent, the grime at the kerb's foot, drain gratings with their damp, hazard paint on the kerb at
    each ladder, rust under the bollards, gull droppings under the lanterns, a puddle where the fish boxes drain,
    antifouling drips under the boat on the cradle."""
    f = P.f
    W2, HH, head0, hc = HL.PIER_W / 2, HL.PIER_HEAD / 2, f["head0"], f["hc"]
    zd = 0.015                                         # the deck between (the head is 0)
    p = P.piece(B, 0.0, 0.0, 0.0, "harbour_deck_marks", kind="detail")
    ui = W2 - 0.3                                      # the kerb's inner face
    # the joints over the bents (the piles every 7 m from d 8), and where the deck meets the head
    d = 8.0
    while d < head0 - 1.0:
        oface(p, RUBBER, [(-ui, d - 0.018, zd + 0.003), (ui, d - 0.018, zd + 0.003), (ui, d + 0.018, zd + 0.003),
                          (-ui, d + 0.018, zd + 0.003)], (0.0, 0.0, 1.0))
        d += 7.0
    oface(p, RUBBER, [(-W2, head0 + 0.01, 0.003), (W2, head0 + 0.01, 0.003), (W2, head0 + 0.05, 0.003),
                      (-W2, head0 + 0.05, 0.003)], (0.0, 0.0, 1.0))
    # grime along the kerb's foot: a ragged damp band where the rain runs off and the dust lies
    for side in (-1, 1):
        d, step = 0.6, 0.9
        while d < head0 - 0.5:
            w0 = 0.14 + 0.36 * _h(side, d)
            w1 = 0.14 + 0.36 * _h(side, d + step)
            q = [(side * ui, d, zd + 0.002), (side * ui, d + step, zd + 0.002), (side * (ui - w1), d + step, zd + 0.002),
                 (side * (ui - w0), d, zd + 0.002)]
            oface(p, "CT_ConcreteDark", q, (0.0, 0.0, 1.0))
            d += step
    # drain gratings at the kerb, each in its own damp stain
    k, d = 0, GRATE_D0
    while d < head0 - 3.0:
        side = -1 if k % 2 == 0 else 1
        gu = side * (ui - 0.2)
        blob(p, "CT_ConcreteDark", gu - side * 0.15, d, zd + 0.003, 0.55, 0.85, seed=d, rag=0.25)
        oface(p, STEEL, [(gu - 0.16, d - 0.32, zd + 0.005), (gu + 0.16, d - 0.32, zd + 0.005),
                         (gu + 0.16, d + 0.32, zd + 0.005), (gu - 0.16, d + 0.32, zd + 0.005)], (0.0, 0.0, 1.0))
        for j in range(6):
            dd = d - 0.25 + j * 0.1
            oface(p, RUBBER, [(gu - 0.12, dd - 0.022, zd + 0.007), (gu + 0.12, dd - 0.022, zd + 0.007),
                              (gu + 0.12, dd + 0.022, zd + 0.007), (gu - 0.12, dd + 0.022, zd + 0.007)], (0.0, 0.0, 1.0))
        k += 1
        d += GRATE_STEP
    # hazard paint on the kerb at the ladders: yellow and black bands over its top and down its inner face
    for side, d in HL.LADDERS:
        for j in range(8):
            d0, d1 = d - 1.2 + j * 0.3, d - 0.9 + j * 0.3
            mat = "CT_PlasterYellow" if j % 2 == 0 else "CT_Lacquer"
            oface(p, mat, [(side * ui, d0, 0.203), (side * W2, d0, 0.203), (side * W2, d1, 0.203), (side * ui, d1, 0.203)],
                  (0.0, 0.0, 1.0))
            uf = side * (ui - 0.003)
            oface(p, mat, [(uf, d0, zd), (uf, d1, zd), (uf, d1, 0.2), (uf, d0, 0.2)], (-side, 0.0, 0.0))
    # rust bled from the bollards' plates, run toward the edge
    pts = [(side * (W2 - 0.75), d + 1.5, zd, side) for side, d in HL.LADDERS]
    pts += [(side * (HH - 0.7), hc + 3.0, 0.0, side) for side in (-1, 1)]
    for u, d, z, side in pts:
        blob(p, TAR, u + side * 0.12, d, z + 0.003, 0.42, 0.33, seed=u + d, rag=0.22)
    # under the lanterns: a dark foot ring and the gulls' droppings (they sit on the hoods)
    for (u, d, z) in HL.lamp_points():
        blob(p, "CT_ConcreteDark", u, d, z + 0.003, 0.5, 0.5, seed=d, rag=0.2)
        for j in range(6):
            a = 2 * math.pi * _h(u, d, j)
            r = 0.4 + 0.8 * _h(d, j, u)
            blob(p, "CT_TileWhite", u + r * math.cos(a), d + r * math.sin(a), z + 0.005, 0.025 + 0.04 * _h(j, u),
                 0.02 + 0.035 * _h(j, d), seed=j + d, n=7, rag=0.35)
    # the fishermen's corner drains its ice onto the head: a puddle in a damp stain (CT_Glass: dark, mirror-like)
    for (u, d, rx, ry) in ((10.4, hc + 7.6, 1.3, 1.0), (-10.7, hc + 8.6, 0.8, 0.7)):
        blob(p, "CT_ConcreteDark", u, d, 0.003, rx * 1.05, ry * 1.1, seed=d, rag=0.38, n=14)
        blob(p, "CT_Glass", u - 0.3, d - 0.25, 0.006, rx * 0.42, ry * 0.38, seed=d + 1.0, rag=0.22, n=16)
        blob(p, "CT_Glass", u + rx * 0.7, d - ry * 0.9, 0.006, rx * 0.2, ry * 0.16, seed=d + 2.0, rag=0.3, n=8)
    # antifouling drips under the boat on the cradle, the damp the upturned one keeps
    for kind, u, d in HL.BOATS_ON_DECK:
        if kind == "cradle":
            for j in range(9):
                blob(p, "CT_SteelRed", u + 0.9 * (_h(j, 1.0) - 0.5), d + 4.4 * (_h(j, 2.0) - 0.5), zd + 0.004,
                     0.03 + 0.05 * _h(j, 3.0), 0.03 + 0.04 * _h(j, 4.0), seed=j, n=7)
            blob(p, "CT_ConcreteDark", u + 1.1, d - 1.0, zd + 0.003, 0.35, 0.3, seed=7.0)
        else:
            blob(p, "CT_ConcreteDark", u, d, zd + 0.003, 0.65, 1.6, seed=3.0, rag=0.2)   # the damp it shelters
    p.done()


# ---------------------------------------------------------------------------------------------------------- boats
def hull(p, L, Bm, D, T, paint, trim="CT_TileWhite", bottom="CT_SteelRed", wheel=False, seats=True, stern=0.58):
    """A small round-bilge boat built in p's frame with T(x, y, z) -> point: length L along y (bow +y), beam Bm,
    depth D amidships, keel at z 0. Clinker-like paint bands, a varnished inside, gunwale, thwarts, a transom."""
    NS, NF = 14, 8

    def half(t):
        if t > 0.42:
            return Bm / 2 * max(0.0, 1 - ((t - 0.42) / 0.58) ** 2) ** 0.55
        return Bm / 2 * (stern + (1 - stern) * (1 - ((0.42 - t) / 0.42) ** 2) ** 0.7)

    def sheer(t):
        return D + 0.13 * (2 * t - 1) ** 2 + 0.12 * t * t - 0.03

    def keel(t):
        return 0.05 * (1 - t / 0.25) if t < 0.25 else (0.22 * ((t - 0.75) / 0.25) ** 2 if t > 0.75 else 0.0)

    def sec(t, side, f, inset=0.0):
        b = max(half(t) - inset, 0.0)
        zk, zg = keel(t) + inset, sheer(t)
        x = b * math.sin(f * math.pi / 2) ** 0.8
        z = zk + (zg - zk) * (1 - math.cos(f * math.pi / 2))
        return T(side * x, (t - 0.5) * L, z)

    def axis(t, inside=False):
        return ("pt",) + T(0.0, (t - 0.5) * L, sheer(t) * (0.55 if not inside else 1.6))

    ts = [k / NS for k in range(NS + 1)]
    fs = [k / NF for k in range(NF + 1)]
    for i in range(NS):
        t0, t1 = ts[i], ts[i + 1]
        for side in (-1, 1):
            for j in range(NF):
                f0, f1 = fs[j], fs[j + 1]
                mat = bottom if j < 3 else (trim if j == NF - 1 else paint)
                q = [sec(t0, side, f0), sec(t1, side, f0), sec(t1, side, f1), sec(t0, side, f1)]
                if math.dist(q[1], q[2]) < 1e-5:
                    q = [q[0], q[1], q[3]]
                oface(p, mat, q, axis((t0 + t1) / 2))
                qi = [sec(t0, side, f0, 0.025), sec(t1, side, f0, 0.025), sec(t1, side, f1, 0.025), sec(t0, side, f1, 0.025)]
                if math.dist(qi[1], qi[2]) < 1e-5:
                    qi = [qi[0], qi[1], qi[3]]
                mid = tuple(sum(v[k] for v in qi) / len(qi) for k in range(3))
                cen = T(0.0, ((t0 + t1) / 2 - 0.5) * L, sheer((t0 + t1) / 2) * 1.1)
                oface(p, WOODL, qi, geom.sub(cen, mid))
            # the gunwale's cap
            q = [sec(t0, side, 1.0), sec(t1, side, 1.0), sec(t1, side, 1.0, 0.025), sec(t0, side, 1.0, 0.025)]
            q = [_add(v, geom.sub(T(0, 0, 0.012), T(0, 0, 0))) for v in q]
            oface(p, WOOD, q, geom.sub(T(0, 0, 1), T(0, 0, 0)))
    # the transom (outside and in)
    ring = [sec(0.0, -1, f) for f in reversed(fs)] + [sec(0.0, 1, f) for f in fs[1:]]
    oface(p, paint, ring, geom.sub(T(0, -1, 0), T(0, 0, 0)))
    ring = [sec(0.0, -1, f, 0.025) for f in reversed(fs)] + [sec(0.0, 1, f, 0.025) for f in fs[1:]]
    ring = [_add(v, geom.sub(T(0, 0.03, 0), T(0, 0, 0))) for v in ring]
    oface(p, WOODL, ring, geom.sub(T(0, 1, 0), T(0, 0, 0)))
    # clinker lands (a lapped strake's edge every few bands) and the rubbing strake under the sheer, both sides
    for side in (-1, 1):
        def lap(f, w, mat, out=0.008):
            pts = []
            for t in ts[:-1] + [0.985]:
                q = sec(t, side, f)
                c = T(0.0, (t - 0.5) * L, sheer(t) * 0.55)
                v = geom.norm(geom.sub(q, c))
                pts.append(tuple(q[k] + v[k] * out for k in range(3)))
            p.tube(mat, pts, w=w, sides=3)
        for f in (0.5, 0.64, 0.78):
            lap(f, 0.02, paint)
        lap(0.93, 0.05, WOOD, out=0.02)
        # rowlocks on the gunwale at the oarsman's thwart
        if seats and not wheel:
            q = sec(0.4, side, 1.0)
            up = geom.sub(T(0, 0, 1), T(0, 0, 0))
            p.rod(STEEL, q, tuple(q[k] + up[k] * 0.09 for k in range(3)), w=0.02, sides=4)
    # the stem post rising over the bow
    p.tube(WOOD, [T(0.0, L / 2 - 0.05, keel(1.0)), T(0.0, L / 2 + 0.02, sheer(1.0) * 0.6), T(0.0, L / 2 + 0.03, sheer(1.0) + 0.07)],
           w=0.07, sides=4)
    # the keel and stem: a strip under the centreline
    pts = [T(0.0, (t - 0.5) * L, keel(t) - 0.035) for t in ts[:-1]] + [T(0.0, L / 2 + 0.03, sheer(1.0) + 0.04)]
    p.tube(WOOD, pts, w=0.06, sides=4)
    if seats:
        for t in ((0.12, 0.34, 0.62) if not wheel else (0.12,)):
            b = half(t) - 0.03
            z = sheer(t) - 0.2
            q = [T(-b, (t - 0.5) * L - 0.12, z), T(b, (t - 0.5) * L - 0.12, z), T(b, (t - 0.5) * L + 0.12, z),
                 T(-b, (t - 0.5) * L + 0.12, z)]
            oface(p, WOOD, q, geom.sub(T(0, 0, 1), T(0, 0, 0)))
            oface(p, WOOD, q, geom.sub(T(0, 0, -1), T(0, 0, 0)))
    if wheel:
        # a little wheelhouse amidships-aft with windows, a mast forward of it
        y0, y1, b = -0.05 * L, 0.18 * L, half(0.5) - 0.12
        z0, z1 = sheer(0.45) - 0.3, sheer(0.45) + 0.95
        box_t(p, "CT_ShipCream", T, -b, b, y0, y1, z0, z1)
        q = [T(-0.3, y0 - 0.005, z0 + 0.3), T(0.3, y0 - 0.005, z0 + 0.3), T(0.3, y0 - 0.005, z1 - 0.1), T(-0.3, y0 - 0.005, z1 - 0.1)]
        oface(p, "CT_Door", q, geom.sub(T(0, -1, 0), T(0, 0, 0)))
        box_t(p, "CT_PlasterBlue", T, -b - 0.04, b + 0.04, y0 - 0.04, y1 + 0.04, z1, z1 + 0.06)
        for side in (-1, 1):
            q = [T(side * (b + 0.005), y0 + 0.12, z1 - 0.45), T(side * (b + 0.005), y1 - 0.12, z1 - 0.45),
                 T(side * (b + 0.005), y1 - 0.12, z1 - 0.12), T(side * (b + 0.005), y0 + 0.12, z1 - 0.12)]
            oface(p, "CT_Glass", q, geom.sub(T(side, 0, 0), T(0, 0, 0)))
        q = [T(-b + 0.1, y1 + 0.005, z1 - 0.45), T(b - 0.1, y1 + 0.005, z1 - 0.45), T(b - 0.1, y1 + 0.005, z1 - 0.12),
             T(-b + 0.1, y1 + 0.005, z1 - 0.12)]
        oface(p, "CT_Glass", q, geom.sub(T(0, 1, 0), T(0, 0, 0)))
        p.rod(WOOD, T(0, 0.3 * L, sheer(0.8) - 0.3), T(0, 0.3 * L, sheer(0.8) + 2.2), w=0.08, sides=6)
        p.rod(WOOD, T(0, 0.3 * L, sheer(0.8) + 1.6), T(0, -0.05 * L, z1 + 0.1), w=0.04, sides=4)
        # the deck forward and the engine-box aft
        box_t(p, WOOD, T, -half(0.7) + 0.05, half(0.7) - 0.05, 0.18 * L, 0.38 * L, sheer(0.8) - 0.12, sheer(0.8) - 0.06)
        box_t(p, "CT_PlasterGreen", T, -0.3, 0.3, -0.3 * L, -0.12 * L, 0.2, 0.55)
        # the rudder hung on the narrow transom (pintles on a steel strap), its tiller over the stern
        box_t(p, WOOD, T, -0.025, 0.025, -0.5 * L - 0.3, -0.5 * L - 0.05, 0.04, 0.46)
        p.rod(STEEL, T(0.0, -0.5 * L - 0.05, 0.1), T(0.0, -0.5 * L - 0.05, sheer(0.0) + 0.06), w=0.035, sides=6)
        p.rod(WOOD, T(0.0, -0.5 * L - 0.05, sheer(0.0) + 0.06), T(0.0, -0.5 * L + 0.6, sheer(0.0) + 0.16), w=0.04, sides=4)


def box_t(p, mat, T, x0, x1, y0, y1, z0, z1):
    c = T((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)
    P_ = lambda x, y, z: T(x, y, z)
    for q in ([P_(x0, y0, z1), P_(x1, y0, z1), P_(x1, y1, z1), P_(x0, y1, z1)],
              [P_(x0, y0, z0), P_(x1, y0, z0), P_(x1, y0, z1), P_(x0, y0, z1)],
              [P_(x0, y1, z0), P_(x1, y1, z0), P_(x1, y1, z1), P_(x0, y1, z1)],
              [P_(x0, y0, z0), P_(x0, y1, z0), P_(x0, y1, z1), P_(x0, y0, z1)],
              [P_(x1, y0, z0), P_(x1, y1, z0), P_(x1, y1, z1), P_(x1, y0, z1)]):
        oface(p, mat, q, ("pt",) + c)


def oars(p, T, L, z):
    for side in (-1, 1):
        p.rod(WOODL, T(side * 0.2, -0.3 * L, z), T(side * 0.25, 0.32 * L, z + 0.03), w=0.045, sides=6)
        a, b = T(side * 0.25, 0.32 * L, z + 0.03), T(side * 0.27, 0.32 * L + 0.5, z + 0.04)
        p.rod("CT_SteelWhite", a, b, w=0.12, sides=4)


def davit_boat(B, P, side, d0, d1):
    """Two steel davits on the head's rim with a rowing boat hoisted in them, outside the railing over the water,
    its falls and blocks; a cover-strap over the middle."""
    HH = HL.PIER_HEAD / 2
    ub = side * (HH - 0.45)
    reach = 1.85
    p = P.piece(B, 0.0, 0.0, 0.0, "harbour_davits", kind="detail")
    for d in (d0, d1):
        p.box(STEEL, ub - 0.2, ub + 0.2, d - 0.2, d + 0.2, 0.0, 0.05)
        pts = [(ub, d, 0.05), (ub, d, 1.6)]
        for k in range(1, 7):
            a = k / 6 * math.pi / 2
            pts.append((ub + side * reach * (1 - math.cos(a)) * 0.95 / 0.95, d, 1.6 + 0.75 * math.sin(a)))
        p.tube(STEEL, pts, w=0.1, sides=8)
        tip = pts[-1]
        p.box(STEEL, tip[0] - 0.06, tip[0] + 0.06, d - 0.05, d + 0.05, tip[2] - 0.25, tip[2] - 0.08)
        p.rod(ROPE, (tip[0], d, tip[2] - 0.25), (tip[0], d, -0.05), w=0.025, sides=4)
        p.box(WOOD, tip[0] - 0.07, tip[0] + 0.07, d - 0.05, d + 0.05, -0.12, 0.05)
        # the fall's tail down to a cleat at the davit's foot
        p.rod(ROPE, (tip[0], d, -0.05), (ub - side * 0.1, d + 0.25, 0.9), w=0.022, sides=4)
    shell(p)
    q = P.piece(B, 0.0, 0.0, 0.0, "harbour_davit_boat", kind="detail")
    uc = ub + side * reach
    L = abs(d1 - d0) + 1.0
    dc = (d0 + d1) / 2
    zk = -0.85

    def T(x, y, z):
        return (uc + x, dc + y, zk + z)
    hull(q, L, 1.4, 0.55, T, "CT_PlasterBlue")
    oars(q, T, L, 0.62)
    q.done()


def upturned_boat(B, P, u, d, yaw=0.0):
    """A rowing boat upturned on two trestles for the winter, a tarred strake showing."""
    p = P.piece(B, u, d, 0.0, "harbour_upturned_boat", yaw)
    L, Bm, D, zt = 3.8, 1.36, 0.52, 0.62
    for y in (-1.0, 1.0):
        for x in (-0.55, 0.55):
            p.rod(WOOD, (x, y - 0.25, 0.0), (x * 0.6, y, zt), w=0.06, sides=4)
            p.rod(WOOD, (x, y + 0.25, 0.0), (x * 0.6, y, zt), w=0.06, sides=4)
        p.box(WOOD, -0.6, 0.6, y - 0.05, y + 0.05, zt, zt + 0.08)

    def T(x, yv, z):
        return (-x, yv, zt + 0.08 + D + 0.25 - z)   # turned over about the long axis
    hull(p, L, Bm, D, T, "CT_PlasterGreen", trim="CT_TileWhite", bottom="CT_Leather", seats=True)
    return shell(p)


def cradle_boat(B, P, u, d, yaw=0.0):
    """A small fishing boat on a timber cradle, hauled out for painting: chocks, props, a paint tin and a brush."""
    p = P.piece(B, u, d, 0.0, "harbour_cradle_boat", yaw)
    L, Bm, D, zc = 5.2, 1.85, 0.75, 0.42
    for y in (-1.5, 0.0, 1.5):
        p.box(WOOD, -0.7, 0.7, y - 0.12, y + 0.12, 0.0, 0.14)
        p.box(WOOD, -0.12, 0.12, y - 0.12, y + 0.12, 0.14, zc)
        for side in (-1, 1):
            p.rod(WOOD, (side * 0.62, y, 0.14), (side * 0.75, y, zc + 0.45), w=0.08, sides=4)

    def T(x, y, z):
        return (x, y, zc + z)
    hull(p, L, Bm, D, T, "CT_ShipNavy", trim="CT_TileWhite", bottom="CT_SteelRed", wheel=True, stern=0.34)
    p.cyl("CT_Aluminium", 1.25, -1.0, 0.0, 0.2, 0.09, segs=8)
    p.rod(WOOD, (1.25, -1.0, 0.21), (1.33, -0.85, 0.24), w=0.025, sides=4)
    return shell(p)


# ---------------------------------------------------------------------------------------------------------- gear
def _fish_box(p, x, y, z, yaw=0.0, full=True, mat=WOODL):
    a = math.radians(yaw)

    def R(u, v, h):
        return (x + u * math.cos(a) - v * math.sin(a), y + u * math.sin(a) + v * math.cos(a), z + h)
    w, l, h = 0.3, 0.42, 0.18
    corners = [(-w, -l), (w, -l), (w, l), (-w, l)]
    for i in range(4):
        (u0, v0), (u1, v1) = corners[i], corners[(i + 1) % 4]
        oface(p, mat, [R(u0, v0, 0), R(u1, v1, 0), R(u1, v1, h), R(u0, v0, h)], ("pt",) + R(0, 0, h / 2))
        ku = 0.92
        oface(p, mat, [R(u0 * ku, v0 * 0.95, 0.02), R(u1 * ku, v1 * 0.95, 0.02), R(u1 * ku, v1 * 0.95, h),
                       R(u0 * ku, v0 * 0.95, h)], geom.sub(R(u0 + u1, v0 + v1, h / 2), R(0, 0, h / 2)))
        oface(p, mat, [R(u0, v0, h), R(u1, v1, h), R(u1 * ku, v1 * 0.95, h), R(u0 * ku, v0 * 0.95, h)], (0, 0, 1))
    oface(p, mat, [R(-w, -l, 0.02), R(w, -l, 0.02), R(w, l, 0.02), R(-w, l, 0.02)], (0, 0, 1))
    oface(p, mat, [R(-w, -l, 0.0), R(w, -l, 0.0), R(w, l, 0.0), R(-w, l, 0.0)], (0, 0, -1))
    if full:
        # silver fish laid head to tail on a bed of ice
        oface(p, "CT_TileWhite", [R(-w * 0.9, -l * 0.92, h - 0.05), R(w * 0.9, -l * 0.92, h - 0.05),
                                  R(w * 0.9, l * 0.92, h - 0.05), R(-w * 0.9, l * 0.92, h - 0.05)], (0, 0, 1))
        for k in range(5):
            u = -w * 0.7 + k * w * 0.35
            sgn = 1 if k % 2 else -1
            p.rod("CT_Aluminium", R(u, -l * 0.75 * sgn, h - 0.03), R(u, l * 0.75 * sgn, h - 0.03), w=0.055, sides=5)


def net_heap(p, x, y, z, r=0.75):
    """A heap of green net in folds (a lumpy, lobed loft), its float line of orange and yellow floats lying over
    it on a rope, a loop of the line trailing onto the deck."""
    NR = 16
    prof = ((1.0, 0.0), (1.02, 0.05), (0.93, 0.14), (0.8, 0.23), (0.62, 0.31), (0.38, 0.37), (0.12, 0.4))

    def rad(a, k):
        return (1 + 0.13 * math.sin(3 * a + 0.7 * k) + 0.07 * math.cos(5 * a - k) + 0.05 * math.sin(8 * a + 2.1 * k))

    rings = []
    for k, (rr, hh) in enumerate(prof):
        ring = []
        for i in range(NR):
            a = 2 * math.pi * i / NR
            w = rad(a, k)
            ring.append((x + r * rr * w * math.cos(a) * 1.25, y + r * rr * w * math.sin(a),
                         z + hh * (1 + 0.18 * math.sin(2 * a + 1.3)) + 0.015 * (i % 2)))
        rings.append(ring)
    p.loft("CT_Baize", rings, top=True)
    # the float line: a rope spiralling over the heap, the floats threaded on it
    line = []
    for i in range(13):
        t = i / 12
        a = 0.3 + t * 2 * math.pi * 1.1
        rr = r * (0.88 - 0.55 * t)
        k = min(len(prof) - 1, int((1 - rr / r) * 6))
        hz = z + prof[k][1] * (1 + 0.18 * math.sin(2 * a + 1.3)) + 0.04 + 0.4 * (1 - (rr / r) ** 2) * 0.3
        line.append((x + rr * rad(a, k) * math.cos(a) * 1.25, y + rr * rad(a, k) * math.sin(a), hz))
    line.insert(0, (line[0][0] + 0.5, line[0][1] - 0.25, z + 0.02))
    p.tube(ROPE, line, w=0.02, sides=4)
    for i in range(2, len(line), 2):
        cx, cy, hz = line[i]
        p.lathe("CT_PlasterRed" if i % 4 else "CT_PlasterYellow", cx, cy,
                [(0.0, hz - 0.05), (0.05, hz - 0.035), (0.07, hz), (0.05, hz + 0.035), (0.0, hz + 0.05)],
                segs=6, top=False)


def _rbox(p, mat, R, u0, u1, v0, v1, z0, z1, faces="xXyYZz"):
    """A box in a turned local frame R(u, v, h) -> point; faces as geom.box (x/X = -u/+u, y/Y = -v/+v, z/Z)."""
    c = R((u0 + u1) / 2, (v0 + v1) / 2, (z0 + z1) / 2)
    q = {"x": [R(u0, v0, z0), R(u0, v1, z0), R(u0, v1, z1), R(u0, v0, z1)],
         "X": [R(u1, v0, z0), R(u1, v1, z0), R(u1, v1, z1), R(u1, v0, z1)],
         "y": [R(u0, v0, z0), R(u1, v0, z0), R(u1, v0, z1), R(u0, v0, z1)],
         "Y": [R(u0, v1, z0), R(u1, v1, z0), R(u1, v1, z1), R(u0, v1, z1)],
         "z": [R(u0, v0, z0), R(u1, v0, z0), R(u1, v1, z0), R(u0, v1, z0)],
         "Z": [R(u0, v0, z1), R(u1, v0, z1), R(u1, v1, z1), R(u0, v1, z1)]}
    for k in faces:
        oface(p, mat, q[k], ("pt",) + c)


def _frame_at(x, y, z, yaw):
    a = math.radians(yaw)
    return lambda u, v, h: (x + u * math.cos(a) - v * math.sin(a), y + u * math.sin(a) + v * math.cos(a), z + h)


def crate(p, x, y, z, s=0.5, yaw=0.0, mat=WOOD):
    """A slatted timber crate: four corner posts, three boards a side with gaps that show its dark inside, a lid of
    three boards on two battens."""
    R = _frame_at(x, y, z, yaw)
    h = s / 2
    t = 0.018                                   # board thickness
    # the dark inside, read through the gaps
    _rbox(p, OLDWOOD, R, -h + t, h - t, -h + t, h - t, 0.01, s - 0.02, faces="xXyY")
    _rbox(p, mat, R, -h + t, h - t, -h + t, h - t, 0.0, 0.012, faces="Z")
    for cu in (-1, 1):
        for cv in (-1, 1):
            _rbox(p, mat, R, cu * h - (0.045 if cu > 0 else 0.0), cu * h + (0.045 if cu < 0 else 0.0),
                  cv * h - (0.045 if cv > 0 else 0.0), cv * h + (0.045 if cv < 0 else 0.0), 0.0, s - 0.02,
                  faces="xXyYZ")
    gap = 0.022
    bh = (s - 0.02 - 2 * gap) / 3
    for k in range(3):
        z0 = k * (bh + gap)
        z1 = z0 + bh
        _rbox(p, mat, R, -h + 0.04, h - 0.04, -h - 0.004, -h + t - 0.004, z0, z1, faces="yYZz")
        _rbox(p, mat, R, -h + 0.04, h - 0.04, h - t + 0.004, h + 0.004, z0, z1, faces="yYZz")
        _rbox(p, mat, R, -h - 0.004, -h + t - 0.004, -h + 0.04, h - 0.04, z0, z1, faces="xXZz")
        _rbox(p, mat, R, h - t + 0.004, h + 0.004, -h + 0.04, h - 0.04, z0, z1, faces="xXZz")
    lw = (s - 2 * 0.012) / 3
    for k in range(3):
        v0 = -h + k * (lw + 0.012)
        _rbox(p, mat, R, -h, h, v0, v0 + lw, s - 0.02, s, faces="xXyYZ")


def pallet(p, x, y, z, yaw=0.0, mat=WOOD):
    """A 1.2 x 0.8 m timber pallet: three runners on nine blocks, five deck boards; returns its top z."""
    R = _frame_at(x, y, z, yaw)
    for bu in (-0.55, 0.0, 0.55):
        _rbox(p, mat, R, bu - 0.05, bu + 0.05, -0.4, 0.4, 0.0, 0.022, faces="xXyYZ")
        for bv in (-0.35, 0.0, 0.35):
            _rbox(p, OLDWOOD, R, bu - 0.05, bu + 0.05, bv - 0.05, bv + 0.05, 0.022, 0.1, faces="xXyY")
    for k in range(5):
        v = -0.34 + k * 0.17
        _rbox(p, mat, R, -0.6, 0.6, v - 0.05, v + 0.05, 0.1, 0.122, faces="xXyYZ")
    return z + 0.122


def drum(p, x, y, z, mat="CT_SteelRed"):
    """A 200 l steel drum: two rolling hoops, the top's rim and bung, rust at the chime."""
    r = 0.29
    p.lathe(mat, x, y, [(r - 0.01, z), (r, z + 0.02), (r, z + 0.3), (r + 0.012, z + 0.31), (r + 0.012, z + 0.33),
                        (r, z + 0.34), (r, z + 0.55), (r + 0.012, z + 0.56), (r + 0.012, z + 0.58), (r, z + 0.59),
                        (r, z + 0.86), (r - 0.012, z + 0.88)], segs=12, top=False)
    p.lathe(mat, x, y, [(r - 0.012, z + 0.88), (r - 0.02, z + 0.865), (0.0, z + 0.865)], segs=12, top=False)
    p.lathe(TAR, x, y, [(r + 0.003, z + 0.0), (r + 0.003, z + 0.07)], segs=12, top=False)
    p.cyl(STEEL, x + 0.15, y + 0.08, z + 0.865, z + 0.885, 0.035, segs=6)
    p.cyl(STEEL, x - 0.17, y - 0.05, z + 0.865, z + 0.878, 0.022, segs=6)


def fish_box(p, x, y, z, yaw=0.0, full=True, mat=WOODL):
    """A fish box (timber or the blue plastic kind): walls with hand-holes at the ends, ice and fish if full."""
    _fish_box(p, x, y, z, yaw, full, mat)
    R = _frame_at(x, y, z, yaw)
    for v in (-0.421, 0.421):
        oface(p, RUBBER, [R(-0.1, v, 0.1), R(0.1, v, 0.1), R(0.1, v, 0.145), R(-0.1, v, 0.145)], geom.sub(R(0, v, 0), R(0, 0, 0)))


def lobster_pot(p, x, y, z):
    p.box(WOOD, x - 0.3, x + 0.3, y - 0.22, y + 0.22, z, z + 0.04)
    for k in range(4):
        yy = y - 0.21 + k * 0.14
        pts = [(x - 0.3, yy, z + 0.04)] + [(x - 0.3 * math.cos(a), yy, z + 0.04 + 0.3 * math.sin(a))
                                           for a in (math.pi * j / 6 for j in range(1, 7))]
        p.tube(WOOD, pts, w=0.025, sides=4)
    for xx in (-0.3, -0.15, 0.0, 0.15, 0.3):
        hz = 0.3 * math.sqrt(max(0.0, 1 - (xx / 0.3) ** 2))
        p.rod("CT_Baize", (x + xx, y - 0.21, z + 0.04 + hz), (x + xx, y + 0.21, z + 0.04 + hz), w=0.012, sides=3)


def fishermen_corner(B, P, side, d_lo):
    """On the head's rim (u ~ side*10.5): fish boxes stacked and one full, crates on a pallet, a net heap, a coil, a
    pot, a drum of diesel by the rail."""
    p = P.piece(B, 0.0, 0.0, 0.0, "harbour_fish_gear")
    u = side * 10.6
    fish_box(p, u, d_lo + 0.5, 0.0, 0.0, full=False)
    fish_box(p, u, d_lo + 0.5, 0.18, 3.0, full=False, mat="CT_PlasterBlue")
    fish_box(p, u, d_lo + 0.5, 0.36, -2.0, full=True)
    fish_box(p, u - side * 0.75, d_lo + 0.6, 0.0, 85.0, full=True, mat="CT_PlasterBlue")
    zt = pallet(p, u + side * 0.45, d_lo + 1.65, 0.0, yaw=90.0 + 4.0 * side)
    crate(p, u + side * 0.45, d_lo + 1.35, zt, 0.5, 8.0)
    crate(p, u + side * 0.48, d_lo + 1.93, zt, 0.44, -5.0, mat=WOODL)
    crate(p, u + side * 0.42, d_lo + 1.4, zt + 0.5, 0.42, -12.0, mat=WOODL)
    net_heap(p, u - side * 0.45, d_lo + 2.95, 0.0, r=0.62)
    coil(p, u + side * 0.75, d_lo + 3.05, 0.0, R=0.32, turns=5)
    lobster_pot(p, u - side * 1.05, d_lo + 1.65, 0.0)
    out = p.done(footprint=None)
    q = P.piece(B, 0.0, 0.0, 0.0, "harbour_drum")        # its own piece: its own footprint by the rail
    drum(q, u + side * 1.55, d_lo + 4.0, 0.0, mat="CT_PlasterGreen")
    q.done()
    return out


def net_over_rail(B, P, side, d0, d1):
    """A net hung over the head's railing to dry: bunched into a fat roll along the top rail, its meshes hanging open
    down both sides in a sagging lattice of threads (one sees the sea through it), the float line along its foot on
    the outside, the lead line inside; a tear patched with a bunch."""
    p = P.piece(B, 0.0, 0.0, 0.0, "harbour_net_rail", kind="detail")
    ur = side * (HL.PIER_HEAD / 2 - 0.1)
    zt = 1.07
    n = 8
    # the roll on the rail: lumpy, thicker in the middle
    roll = []
    for k in range(n + 1):
        t = k / n
        roll.append((ur + side * 0.01 * math.sin(7 * t), d0 + (d1 - d0) * t, zt + 0.03 + 0.015 * math.sin(5 * t + 1)))
    for k in range(n):
        w = 0.09 + 0.05 * math.sin(math.pi * (k + 0.5) / n)
        p.rod("CT_Baize", roll[k], roll[k + 1], w=w, sides=6)
    mesh = 0.11
    for s_, depth in ((1, 0.62), (-1, 0.85)):
        off = s_ * side * 0.05
        nv = max(2, int((d1 - d0) / mesh))
        nh = max(2, int(depth / mesh))

        def pt(i, j):
            t = i / nv
            dd = d0 + 0.05 + (d1 - d0 - 0.1) * t
            hang = depth * (0.82 + 0.18 * math.sin(math.pi * t)) * (0.9 + 0.1 * math.sin(11 * t + s_))
            fz = j / nh
            return (ur + off * (0.6 + fz) + s_ * side * 0.03 * math.sin(3 * t + fz * 2), dd + 0.015 * math.sin(fz * 6 + t * 9),
                    zt - hang * fz)

        for i in range(0, nv + 1):
            p.tube("CT_Baize", [pt(i, j) for j in range(nh + 1)], w=0.009, sides=3)
        for j in range(1, nh + 1):
            p.tube("CT_Baize", [pt(i, j) for i in range(nv + 1)], w=0.009 if j < nh else 0.022, sides=3)
        foot = [pt(i, nh) for i in range(nv + 1)]
        if s_ == 1:
            for k in range(5):
                x, y, z = foot[int(round(k * nv / 4))]
                p.lathe("CT_PlasterRed" if k % 2 else "CT_PlasterYellow", x, y,
                        [(0.0, z - 0.06), (0.05, z - 0.045), (0.06, z), (0.05, z + 0.045), (0.0, z + 0.06)], segs=6, top=False)
        else:
            for k in range(0, nv + 1, 3):
                x, y, z = foot[k]
                p.cyl(STEEL, x, y, z - 0.03, z + 0.01, 0.018, segs=4)
    # a bunched patch where a tear was cobbled
    x, y, z = ur + side * 0.07, d0 + (d1 - d0) * 0.62, zt - 0.35
    p.rod("CT_Baize", (x, y - 0.12, z + 0.06), (x, y + 0.1, z - 0.05), w=0.05, sides=5)
    return p.done()


def rods(B, P, side, d):
    """Three fishing rods leant on the head's railing, a bait bucket and a folding stool: the anglers' place."""
    p = P.piece(B, 0.0, 0.0, 0.0, "harbour_rods", kind="detail")
    ur = side * (HL.PIER_HEAD / 2 - 0.1)
    for k, dd in enumerate((d - 0.5, d, d + 0.6)):
        foot = (ur - side * 0.45, dd + 0.1 * k, 0.0)
        tip = (ur + side * 1.4, dd - 0.3 + 0.2 * k, 2.9 + 0.2 * k)
        p.rod("CT_Lacquer", foot, tip, w=0.025, sides=5)
        reel = tuple(foot[i] + (tip[i] - foot[i]) * 0.12 for i in range(3))
        p.cyl("CT_Aluminium", reel[0], reel[1], reel[2] - 0.05, reel[2] + 0.02, 0.04, segs=6)
    p.cyl("CT_Steel", ur - side * 1.0, d + 1.2, 0.0, 0.26, 0.12, segs=8, r1=0.14, top=False, bottom=True)
    p.cyl("CT_Baize", ur - side * 1.0, d + 1.2, 0.2, 0.22, 0.13, segs=8)
    for a in (0.0, 1.0):
        p.rod(STEEL, (ur - side * 1.25, d - 0.2 + a * 0.35, 0.0), (ur - side * 0.95, d + 0.15 - a * 0.35, 0.42), w=0.02, sides=4)
    p.box("CT_Baize", ur - side * 1.25 - 0.17, ur - side * 1.25 + 0.17, d - 0.17, d + 0.17, 0.42, 0.44)
    return p.done()


def small_stack(B, P, side, d_lo):
    p = P.piece(B, 0.0, 0.0, 0.0, "harbour_fish_boxes")
    u = side * 10.8
    fish_box(p, u, d_lo, 0.0, 2.0, full=False, mat="CT_PlasterBlue")
    fish_box(p, u, d_lo, 0.18, -3.0, full=False)
    crate(p, u - side * 0.75, d_lo + 0.2, 0.0, 0.48, 12.0)
    coil(p, u, d_lo + 1.1, 0.0, R=0.28, turns=4, mat=TAR)
    drum(p, u + side * 0.55, d_lo + 2.0, 0.0)
    return p.done()


# ---------------------------------------------------------------------------------------------------------- build
def build(B):
    P = Pier()
    f = P.f
    hc, HH, W2 = f["hc"], HL.PIER_HEAD / 2, HL.PIER_W / 2
    edges(B, P)
    deck_marks(B, P)
    # lamp standards where the public spaces put the pier's lamp lights
    for (u, d, z) in HL.lamp_points():
        lamp(B, P, u, d, z)
    # ladders with their bollard, cleat, life-buoy and a coil
    deco = P.piece(B, 0.0, 0.0, 0.0, "harbour_deck_ropes", kind="detail")
    for side, d in HL.LADDERS:
        ladder(B, P, side, d, P.bed(side * (W2 + 0.5), d) - 0.2)
        bollard(B, P, side * (W2 - 0.75), d + 1.5, eye=120.0 if side > 0 else 60.0)
        cleat(B, P, side * (W2 - 0.55), d - 0.9)
        life_buoy_stand(B, P, side * (W2 - 0.6), d - 2.2, yaw=90.0 * side)
        coil(deco, side * (W2 - 1.25), d + 2.35, 0.015, R=0.3, turns=4, mat=ROPE if side > 0 else TAR)
        for k, dd in enumerate((d - 4.0, d + 4.0)):
            tyre(deco, 0.0 * side, dd, -1.6 - 0.4 * k, side)
    deco.done()
    # the head: bollards between its benches, a life-buoy at each seaward corner
    for side in (-1, 1):
        bollard(B, P, side * (HH - 0.7), hc + 3.0)
        life_buoy_stand(B, P, side * (HH - 0.6), hc + 8.6, yaw=90.0 * side)
    # the boats
    davit_boat(B, P, 1, hc - 4.6, hc - 1.4)
    fend = P.piece(B, 0.0, 0.0, 0.0, "harbour_head_tyres")
    for dd in (hc - 7.5, hc + 1.5):
        uu = HH + HL.FENDER_OUT + 0.17
        torus(fend, RUBBER, (uu, dd, -1.4), (1.0, 0.0, 0.0), 0.36, 0.13, n=14, m=6)
        fend.rod(ROPE, (HH + HL.FENDER_OUT, dd, -0.05), (uu, dd, -0.93), w=0.03, sides=4)
    fend.done()
    for kind, u, d in HL.BOATS_ON_DECK:
        (upturned_boat if kind == "upturned" else cradle_boat)(B, P, u, d)
    # the fishermen's corner and a smaller stack opposite
    fishermen_corner(B, P, 1, hc + 7.2)
    small_stack(B, P, -1, hc + 8.4)
    net_over_rail(B, P, 1, hc + 7.6, hc + 10.4)
    rods(B, P, -1, hc - 3.0)
