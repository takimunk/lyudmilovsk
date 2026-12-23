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
    for sx, sy in ((-0.2, -0.2), (0.2, -0.2), (0.2, 0.2), (-0.2, 0.2)):
        p.cyl(STEEL, sx, sy, 0.04, 0.07, 0.025, segs=4)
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
            weather(piles, u, s, 0.35 + 0.012, P.bed(u, s) - 2.0)
        s += 7.0
    for du in (-1, 1):
        for ds in (-1, 1):
            u, d = du * (HH - 1.5), hc + ds * (HH - 1.5)
            weather(piles, u, d, 0.5 + 0.012, P.bed(u, d) - 2.0)
    piles.done()


def weather(p, cu, cd, h, zb, light=False):
    """Bands round a square pile of half-side h centred (cu, cd): weed, algae, the black lichen at high water (a
    ragged top). light: the timber fender piles, two bands and one step a face."""
    hw = HL.HW_LOCAL
    bands = ((WEED, hw - 3.2, hw - 1.6, 0.0), (ALGAE, hw - 1.6, hw - 0.45, 0.07), (WET, hw - 0.45, hw + 0.12, 0.1))
    if light:
        bands = ((ALGAE, hw - 2.4, hw - 0.4, 0.0), (WET, hw - 0.4, hw + 0.1, 0.0))
    seed = int(abs(cu * 13.1 + cd * 7.7)) % 97
    for mat, z0, z1, jag in bands:
        z0 = max(z0, zb)
        if z1 <= z0 + 0.05:
            continue
        hh = h + (0.004 if mat == WET else 0.0)
        corners = [(cu - hh, cd - hh), (cu + hh, cd - hh), (cu + hh, cd + hh), (cu - hh, cd + hh)]
        for i in range(4):
            a, b = corners[i], corners[(i + 1) % 4]
            # the face's top in 3 steps (a ragged line, not a ruler's)
            pts = [a, b] if light else [a, ((a[0] * 2 + b[0]) / 3, (a[1] * 2 + b[1]) / 3), ((a[0] + b[0] * 2) / 3, (a[1] + b[1] * 2) / 3), b]
            tops = [z1 - jag * (((seed + i * 5 + j * 3) % 7) / 6.0) for j in range(4)]
            out = (("pt", cu, cd, (z0 + z1) / 2))
            for j in range(len(pts) - 1):
                q = [(*pts[j], z0), (*pts[j + 1], z0), (*pts[j + 1], tops[j + 1]), (*pts[j], tops[j])]
                oface(p, mat, q, out)
        # barnacle crust: a pale ring at the foot of the algae
        if mat == ALGAE and not light:
            for i in range(4):
                a, b = corners[i], corners[(i + 1) % 4]
                q = [(*a, z1 - 0.13), (*b, z1 - 0.13), (*b, z1 - 0.07), (*a, z1 - 0.07)]
                q = [(cu + (x - cu) * (h + 0.008) / h, cd + (y - cd) * (h + 0.008) / h, z) for x, y, z in q]
                oface(p, "CT_Stone", q, ("pt", cu, cd, z1 - 0.1))


# ---------------------------------------------------------------------------------------------------------- boats
def hull(p, L, Bm, D, T, paint, trim="CT_TileWhite", bottom="CT_SteelRed", wheel=False, seats=True):
    """A small round-bilge boat built in p's frame with T(x, y, z) -> point: length L along y (bow +y), beam Bm,
    depth D amidships, keel at z 0. Clinker-like paint bands, a varnished inside, gunwale, thwarts, a transom."""
    NS, NF = 14, 8

    def half(t):
        if t > 0.42:
            return Bm / 2 * max(0.0, 1 - ((t - 0.42) / 0.58) ** 2) ** 0.55
        return Bm / 2 * (0.58 + 0.42 * (1 - ((0.42 - t) / 0.42) ** 2) ** 0.7)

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
    hull(p, L, Bm, D, T, "CT_ShipNavy", trim="CT_TileWhite", bottom="CT_SteelRed", wheel=True)
    p.cyl("CT_Aluminium", 1.25, -1.0, 0.0, 0.2, 0.09, segs=8)
    p.rod(WOOD, (1.25, -1.0, 0.21), (1.33, -0.85, 0.24), w=0.025, sides=4)
    return shell(p)


# ---------------------------------------------------------------------------------------------------------- gear
def fish_box(p, x, y, z, yaw=0.0, full=True, mat=WOODL):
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
    """A heap of green net, its float line of orange floats lying over it."""
    rings = []
    for k, (rr, hh) in enumerate(((r, 0.0), (r * 0.95, 0.12), (r * 0.78, 0.26), (r * 0.5, 0.36), (r * 0.12, 0.4))):
        ring = []
        for i in range(10):
            a = 2 * math.pi * i / 10
            wob = 1 + 0.12 * math.sin(3 * a + k) + 0.06 * math.cos(5 * a)
            ring.append((x + rr * wob * math.cos(a) * 1.25, y + rr * wob * math.sin(a), z + hh))
        rings.append(ring)
    p.loft("CT_Baize", rings, top=True)
    for i in range(7):
        a = 2 * math.pi * i / 7 + 0.3
        rr = r * (0.55 + 0.3 * (i % 2))
        cx, cy = x + rr * math.cos(a) * 1.25, y + rr * math.sin(a)
        hz = 0.36 * (1 - (rr / r) ** 2) + 0.06
        p.lathe("CT_PlasterRed" if i % 3 else "CT_PlasterYellow", cx, cy,
                [(0.0, z + hz), (0.06, z + hz + 0.02), (0.075, z + hz + 0.07), (0.06, z + hz + 0.12), (0.0, z + hz + 0.14)],
                segs=6, top=False)


def crate(p, x, y, z, s=0.5, yaw=0.0, mat=WOOD):
    a = math.radians(yaw)
    for k in range(3):
        h0 = z + k * s / 3
        pts = [(-s / 2, -s / 2), (s / 2, -s / 2), (s / 2, s / 2), (-s / 2, s / 2)]
        R = [(x + u * math.cos(a) - v * math.sin(a), y + u * math.sin(a) + v * math.cos(a)) for u, v in pts]
        ins = 0.0 if k % 2 == 0 else 0.012
        Ri = [(x + (u * (1 - ins * 4)) * math.cos(a) - (v * (1 - ins * 4)) * math.sin(a),
               y + (u * (1 - ins * 4)) * math.sin(a) + (v * (1 - ins * 4)) * math.cos(a)) for u, v in pts]
        for i in range(4):
            q = [(*Ri[i], h0), (*Ri[(i + 1) % 4], h0), (*Ri[(i + 1) % 4], h0 + s / 3), (*Ri[i], h0 + s / 3)]
            oface(p, mat, q, ("pt", x, y, h0 + s / 6))
    oface(p, mat, [(*R[i], z + s) for i in range(4)], (0, 0, 1))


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
    """On the head's rim (u ~ side*10.5): fish boxes stacked and one full, crates, a net heap, a coil, a pot."""
    p = P.piece(B, 0.0, 0.0, 0.0, "harbour_fish_gear")
    u = side * 10.6
    fish_box(p, u, d_lo + 0.5, 0.0, 0.0, full=False)
    fish_box(p, u, d_lo + 0.5, 0.18, 3.0, full=False, mat="CT_PlasterBlue")
    fish_box(p, u, d_lo + 0.5, 0.36, -2.0, full=True)
    fish_box(p, u - side * 0.75, d_lo + 0.6, 0.0, 85.0, full=True, mat="CT_PlasterBlue")
    crate(p, u + side * 0.55, d_lo + 1.55, 0.0, 0.5, 8.0)
    crate(p, u + side * 0.55, d_lo + 1.55, 0.5, 0.42, -6.0, mat=WOODL)
    net_heap(p, u - side * 0.3, d_lo + 2.7, 0.0, r=0.62)
    coil(p, u + side * 0.7, d_lo + 2.95, 0.0, R=0.32, turns=5)
    lobster_pot(p, u - side * 0.9, d_lo + 1.7, 0.0)
    return p.done(footprint=None)


def net_over_rail(B, P, side, d0, d1):
    """A net hung over the head's railing to dry: a sagging sheet down both sides of the top rail, floats on its edge."""
    p = P.piece(B, 0.0, 0.0, 0.0, "harbour_net_rail", kind="detail")
    ur = side * (HL.PIER_HEAD / 2 - 0.1)
    n = 6
    for k in range(n):
        da, db = d0 + (d1 - d0) * k / n, d0 + (d1 - d0) * (k + 1) / n
        sag = lambda t: 0.12 * math.sin(math.pi * t)
        ta, tb = k / n, (k + 1) / n
        for s_, depth in ((1, 0.55), (-1, 0.8)):
            q = [(ur, da, 1.07), (ur, db, 1.07), (ur + s_ * side * 0.06, db, 1.07 - depth + sag(tb)),
                 (ur + s_ * side * 0.06, da, 1.07 - depth + sag(ta))]
            oface(p, "CT_Baize", q, (s_ * side, 0.0, 0.0))
            oface(p, "CT_Baize", q, (-s_ * side, 0.0, 0.0))
    for k in range(5):
        dd = d0 + 0.3 + (d1 - d0 - 0.6) * k / 4
        p.lathe("CT_PlasterRed" if k % 2 else "CT_PlasterYellow", ur - side * 0.08, dd,
                [(0.0, 0.2), (0.05, 0.22), (0.06, 0.28), (0.05, 0.34), (0.0, 0.36)], segs=6, top=False)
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
    return p.done()


# ---------------------------------------------------------------------------------------------------------- build
def build(B):
    P = Pier()
    f = P.f
    hc, HH, W2 = f["hc"], HL.PIER_HEAD / 2, HL.PIER_W / 2
    edges(B, P)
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
