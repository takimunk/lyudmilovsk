"""The diner's lived-in layer (looks only, docs/diner.md): what the regulars and the three waitresses leave about. Built into
SM_Diner_Small (no collision, drawn from the room), after seating/counter/kitchen; it moves nothing those modules place and
adds nothing to layout.json, so every seat, serving place, staff spot and the coffee station stay where they were.

    * the booth tables: a ketchup or a mustard bottle at the window corner on one side, salt and pepper on the other, out of
      the jukebox's way and clear of the places where ALyudDiner serves a seated hero (layout "table" points);
    * the nose's two round tables: a sugar pourer with salt and pepper on the aisle side;
    * coats on two of the booth hooks (a dark jacket, a burgundy coat with a scarf);
    * a chrome-ringed wall clock on the back wall over the urns;
    * the kitchen's bare south wall: the order rail with tickets, a wall calendar, two aprons on hooks;
    * a rubber mat inside the street door.
Reuses counter.py's own condiment pieces (with the surface height set to the tables'), in fewer segments.
"""
import math

import diner_common as C
from diner_common import M, bx, rbox, tube
import counter
import seating
from plan import BOOTHS, BOOTH_Y, YI_F, YI_B, YB, NOSE_TABLES, XE, DOOR_X, DOOR_HOLE, YF, TH

STATS = {}


def _tris(bm):
    return sum(len(f.verts) - 2 for f in bm.faces)


def _on(z, fn, *a, **kw):
    """Run a counter.py piece that stands on counter.Z0 at the height z instead."""
    old = counter.Z0
    counter.Z0 = z
    try:
        fn(*a, **kw)
    finally:
        counter.Z0 = old


def booth_condiments(bm):
    z = seating.TABLE_Z - 0.001
    for xa, xb in BOOTHS:
        lo, hi = min(xa, xb), max(xa, xb)
        tx0, tx1 = lo + 0.62, hi - 0.62
        ty0 = YI_F + 0.006
        if (lo // 1.8) % 2:
            _on(z, counter.squeeze, bm, tx0 + 0.062, ty0 + 0.062, True, seg=6)
        else:
            _on(z, counter.squeeze, bm, tx0 + 0.062, ty0 + 0.062, False, seg=6)
        _on(z, counter.shaker, bm, tx1 - 0.05, ty0 + 0.06, True, seg=6)
        _on(z, counter.shaker, bm, tx1 - 0.05, ty0 + 0.125, False, seg=6)


def nose_condiments(bm):
    z = seating.TABLE_Z - 0.001
    for x, y in NOSE_TABLES:
        dx, dy = XE - x, -y
        L = math.hypot(dx, dy)
        ux, uy = dx / L, dy / L                       # toward the nose's middle: the aisle side, away from the bench
        cx, cy = x + ux * 0.2, y + uy * 0.2
        px, py = -uy, ux
        counter.sugar(bm, cx, cy, z=z, seg=8)
        _on(z, counter.shaker, bm, cx + px * 0.075 + ux * 0.02, cy + py * 0.075 + uy * 0.02, True, seg=6)
        _on(z, counter.shaker, bm, cx - px * 0.075 + ux * 0.02, cy - py * 0.075 + uy * 0.02, False, seg=6)


def coat(bm, x, y, top, mat, w=0.36, L=0.74, scarf=None):
    """A coat hung by its loop on a booth's coat hook (x, y: the partition's aisle end, the coat falling into +y of it)."""
    mi = M(mat)
    y0, y1 = y + 0.018, y + 0.097
    # the body: shoulders narrow, the hem a little wider and fuller
    rings = []
    for z, hw, d in ((top - 0.02, w * 0.28, 0.03), (top - 0.09, w * 0.5, 0.07), (top - L * 0.55, w * 0.48, 0.075), (top - L, w * 0.55, 0.08)):
        rings.append([(x - hw, y0, z), (x + hw, y0, z), (x + hw, y0 + d, z), (x - hw, y0 + d, z)])
    for a, b in zip(rings, rings[1:]):
        for i in range(4):
            j = (i + 1) % 4
            q = [a[i], a[j], b[j], b[i]]
            f = bm.faces.new([bm.verts.new(p) for p in q][::-1])
            f.material_index = mi
    f = bm.faces.new([bm.verts.new(p) for p in rings[0]][::-1])
    f.material_index = mi
    f = bm.faces.new([bm.verts.new(p) for p in rings[-1]])
    f.material_index = mi
    # the sleeves hanging in front, the collar
    for s in (-1, 1):
        tube(bm, (x + s * w * 0.42, y1 - 0.005, top - 0.1), (x + s * w * 0.36, y1 + 0.02, top - L * 0.62), 0.042, mi, seg=6)
    rbox(bm, mi, x - w * 0.3, x + w * 0.3, y0 + 0.014, y0 + 0.085, top - 0.05, top + 0.015, r=0.01, seg=1)
    if scarf:
        si = M(scarf)
        for s, ln in ((-1, 0.42), (1, 0.34)):
            bx(bm, si, x + s * 0.06 - 0.045, x + s * 0.06 + 0.045, y1 + 0.018, y1 + 0.03, top - 0.04 - ln, top - 0.02)


def wall_clock(bm, x, y, zc, r=0.17):
    """A diner clock on a wall facing -y at y: a chrome ring, a cream face with twelve dark marks, red hands (10 past 2)."""
    ch, face, dark, red = M("DN_Chrome"), M("DN_EnamelCream"), M("DN_Bakelite"), M("DN_EnamelRed")
    seg = 24
    # a ring of quads round the -y axis, drawn by hand (lathe() turns round z)
    def P(a, rr, d):
        return (x + rr * math.cos(a), y - d, zc + rr * math.sin(a))
    angs = [2 * math.pi * k / seg for k in range(seg)]
    for i in range(seg):
        a0, a1 = angs[i], angs[(i + 1) % seg]
        for (ra, da, rb_, db) in ((r, 0.004, r, 0.062), (r, 0.062, r - 0.016, 0.068), (r - 0.016, 0.068, r - 0.022, 0.022)):
            q = [P(a0, ra, da), P(a1, ra, da), P(a1, rb_, db), P(a0, rb_, db)]
            f = bm.faces.new([bm.verts.new(p) for p in q][::-1])
            f.material_index = ch
    f = bm.faces.new([bm.verts.new(P(a, r - 0.022, 0.022)) for a in angs][::-1])
    f.material_index = face
    for k in range(12):
        a = math.pi / 2 - 2 * math.pi * k / 12
        L0, L1 = (r - 0.06, r - 0.032) if k % 3 else (r - 0.075, r - 0.032)
        wv = 0.006 if k % 3 else 0.011
        c, s = math.cos(a), math.sin(a)
        q = [(x + c * L0 - s * wv, y - 0.036, zc + s * L0 + c * wv), (x + c * L1 - s * wv, y - 0.036, zc + s * L1 + c * wv),
             (x + c * L1 + s * wv, y - 0.036, zc + s * L1 - c * wv), (x + c * L0 + s * wv, y - 0.036, zc + s * L0 - c * wv)]
        f = bm.faces.new([bm.verts.new(p) for p in q])
        f.material_index = dark
        if f.normal.y > 0:
            f.normal_flip()
    for ang, ln, wv, d in ((math.pi / 2 - 2 * math.pi * (2 + 10 / 60) / 12, r * 0.5, 0.009, 0.036),
                           (math.pi / 2 - 2 * math.pi * 10 / 60, r * 0.75, 0.006, 0.05)):
        c, s = math.cos(ang), math.sin(ang)
        q = [(x - c * 0.02 - s * wv, y - d, zc - s * 0.02 + c * wv), (x + c * ln - s * wv * 0.4, y - d, zc + s * ln + c * wv * 0.4),
             (x + c * ln + s * wv * 0.4, y - d, zc + s * ln - c * wv * 0.4), (x - c * 0.02 + s * wv, y - d, zc - s * 0.02 - c * wv)]
        f = bm.faces.new([bm.verts.new(p) for p in q])
        f.material_index = red
        if f.normal.y > 0:
            f.normal_flip()
    rbox(bm, red, x - 0.01, x + 0.01, y - 0.058, y - 0.05, zc - 0.01, zc + 0.01, r=0.003, seg=1)


def kitchen_wall(bm):
    """The south wall of the kitchen (the car's back wall, y = YB, facing +y), between the door and the range."""
    y = YB + 0.004
    paper, ch, red, dark, white = M("DN_Paper"), M("DN_Chrome"), M("DN_EnamelRed"), M("DN_Bakelite"), M("DN_EnamelWhite")
    # the order rail: a chrome channel on two brackets, five tickets in it, one fallen askew
    x0, x1, z = -4.15, -3.4, 1.45
    rbox(bm, ch, x0, x1, y, y + 0.03, z - 0.012, z + 0.012, r=0.004, seg=1)
    for k, (dx, ln, tilt) in enumerate(((0.06, 0.2, 0.0), (0.2, 0.16, 0.0), (0.33, 0.22, 0.0), (0.47, 0.18, 0.0), (0.62, 0.19, 0.12))):
        xc = x0 + dx
        q = [(xc - 0.038, y + 0.034, z - ln), (xc + 0.038, y + 0.034 + tilt * 0.1, z - ln + tilt * 0.05),
             (xc + 0.038, y + 0.034, z + 0.004), (xc - 0.038, y + 0.034, z + 0.004)]
        f = bm.faces.new([bm.verts.new(p) for p in q])
        f.material_index = paper
        if f.normal.y < 0:
            f.normal_flip()
    # the wall calendar: a red head, a white sheet with the month's grid
    cx, cz = -4.62, 1.5
    bx(bm, red, cx - 0.15, cx + 0.15, y, y + 0.012, cz + 0.12, cz + 0.2, faces="YxXZz")
    bx(bm, paper, cx - 0.14, cx + 0.14, y, y + 0.006, cz - 0.24, cz + 0.12, faces="xXz")
    zs = [cz + 0.12, cz + 0.07]
    for r_ in range(5):
        zs += [cz + 0.06 - r_ * 0.055, cz + 0.058 - r_ * 0.055]
    zs.append(cz - 0.24)
    for k, (za, zb) in enumerate(zip(zs, zs[1:])):
        bx(bm, dark if k % 2 else paper, cx - 0.14, cx + 0.14, y, y + 0.006, zb, za, faces="Y")
    tube(bm, (cx, y, cz + 0.22), (cx, y + 0.02, cz + 0.22), 0.006, ch, seg=6)
    # two aprons on hooks by the door
    for k, (hx, mat) in enumerate(((-5.16, white), (-4.93, red))):
        tube(bm, (hx, y, 1.62), (hx, y + 0.05, 1.64), 0.007, ch, seg=6)
        rbox(bm, mat, hx - 0.11, hx + 0.11, y + 0.02, y + 0.034, 0.98, 1.5, r=0.004, seg=1)
        rbox(bm, mat, hx - 0.07, hx + 0.07, y + 0.021, y + 0.033, 1.5, 1.6, r=0.003, seg=1)
        bx(bm, mat, hx - 0.008, hx + 0.008, y + 0.04, y + 0.046, 1.6, 1.63, faces="YxXZ")


def door_mat(bm):
    """A rubber mat inside the street door."""
    rub = M("DN_Rubber")
    w = DOOR_HOLE[0] - 0.1
    y0 = YF + TH + 0.06
    rbox(bm, rub, DOOR_X - w / 2, DOOR_X + w / 2, y0, y0 + 0.6, 0.0005, 0.014, r=0.004, seg=1)


def build(parts):
    bm = parts["small"]
    C.ensure_uv(bm)
    for name, fn in (("booth_condiments", booth_condiments), ("nose_condiments", nose_condiments),
                     ("coats", lambda b: (coat(b, BOOTHS[0][0] + 0.047, BOOTH_Y - 0.004, 1.06, "DN_Bakelite"),
                                          coat(b, BOOTHS[3][0] + 0.047, BOOTH_Y - 0.004, 1.06, "DN_Berry", scarf="DN_EnamelCream"))),
                     ("clock", lambda b: wall_clock(b, -2.6, YI_B, 1.8)), ("kitchen_wall", kitchen_wall), ("door_mat", door_mat)):
        a = _tris(bm)
        fn(bm)
        STATS[name] = _tris(bm) - a
    for k, v in STATS.items():
        print("DRESS %-16s small %5d tris" % (k, v), flush=True)
    return {}
