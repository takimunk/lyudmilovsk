"""Private pieces of the homes2 look pass (stacked_boxes, ribbon_corner_block, twin_cylinder_house, cube_houses,
capsule_tower, capsule_cluster, origami_row, terrace_riser_housing), on top of interior_kit's piece builder (kit._P:
(x, y) = the middle of the footprint on the floor z, yaw 0 faces -y; [wall] pieces: (x, y) on the wall face, the body
standing out toward the facing; props take z = the top of the surface they stand on). Cheap on purpose (every piece
counts its triangles); none is solid. Only existing CT_* materials and atlas cells. _homekit.py (shared) is used, never
changed. Many pieces are copied from the first homes pass's private kit (so the branches merge independently).

    import _homes3kit as h3
    h3.slippers(B, x, y, z, yaw)

Things a home tells its people by:
  door and hall:  slippers, doormat, key_board (a little key rack with keys); coats: dress_kit.wall_hooks
  kitchen:        saucepan, frying_pan, bread_board, dish_towel, jar_row, fruit_bowl, mug, thermos, utensil_jar,
                  pot_rail, kitchen_life (a kitchen_unit in use), tablecloth
  rooms:          throw, cushion_pair, doily, photo_wall, photo_card, pot_plant, cardigan, knitting, spectacles,
                  book_open, stacked_paper, wall_calendar, wardrobe_top
  trade, hobby:   ship_model, star_chart, jars_brushes, canvases, drop_cloth, still_life, herb_bunches (drying herbs on a
                  string), seed_cabinet (little labelled drawers), garden_tools (spade, rake, gloves), pottery_row
                  (unfired pots on a board), clay_bin, fishing_tackle
  children:       teddy, ball, toy_blocks, rocking_horse
  stairs, lobby:  laundry_line, ironing_board, laundry_basket, bucket, ceiling_airer, shoe_pair
  walls:          skirting, clock_only, no_things, ceiling_dome
"""
import math
import random

import interior_kit as kit

STEEL, BRASS, WOOD, WOODL = "CT_Steel", "CT_Brass", "CT_Wood", "CT_WoodLight"


# ------------------------------------------------------------------------------------------------ helpers
def _ft(m, mat, pts, want):
    """A face turned so that its normal points along `want` (any winding given)."""
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    if n[0] * want[0] + n[1] * want[1] + n[2] * want[2] < 0:
        pts = pts[::-1]
    m.face(mat, list(pts))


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


def clock_only(B, x, y, z=0.0, yaw=0.0, **kw):
    """kit.wall_clock as decor only: the kit gives every wall clock a readable thing (kit_clock_<n>); a clock added in a
    looks-only pass drops it, so no new thing comes with it."""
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


def skirting(m, pts, z, h=0.09, d=0.018, mat=WOOD, closed=False):
    """A wooden skirting board along the wall faces through floor points pts (the room on the LEFT of each segment,
    seen from above), from the floor z up h, standing d out of the wall. Straight into mesh m: 2 faces a segment
    (front and top), the ends open into the walls."""
    seq = list(pts) + ([pts[0]] if closed else [])
    for a, b in zip(seq, seq[1:]):
        L = math.dist(a, b)
        if L < 0.05:
            continue
        ex, ey = (b[0] - a[0]) / L, (b[1] - a[1]) / L
        nx, ny = -ey, ex
        P = lambda s, dd, zz: (a[0] + ex * s + nx * dd, a[1] + ey * s + ny * dd, zz)
        _ft(m, mat, [P(0, d, z), P(L, d, z), P(L, d, z + h), P(0, d, z + h)], (nx, ny, 0.0))
        _ft(m, mat, [P(0, 0.0, z + h), P(L, 0.0, z + h), P(L, d, z + h), P(0, d, z + h)], (0.0, 0.0, 1.0))


# ------------------------------------------------------------------------------------------------ door and hall
def slippers(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed", sole="CT_ConcreteDark", splay=12.0, solid=False):
    """[prop] A pair of house slippers side by side, toes toward -y (left a little splayed)."""
    p = kit._P(B, x, y, z, yaw, "slippers")
    p.kind = "prop"
    for s in (-1, 1):
        a = math.radians(-s * splay * 0.5)
        ca, sa = math.cos(a), math.sin(a)
        R = lambda u, v, h: (s * 0.07 + u * ca - v * sa, u * sa + v * ca, h)
        sole_r = [R(-0.045, -0.13, 0.0), R(0.045, -0.13, 0.0), R(0.05, 0.12, 0.0), R(-0.05, 0.12, 0.0)]
        top_r = [R(-0.045, -0.13, 0.018), R(0.045, -0.13, 0.018), R(0.05, 0.12, 0.018), R(-0.05, 0.12, 0.018)]
        p.loft(sole, [sole_r, top_r], top=True)
        # the upper: a soft hump over the front half
        up0 = [R(-0.046, -0.13, 0.018), R(0.046, -0.13, 0.018), R(0.05, 0.03, 0.018), R(-0.05, 0.03, 0.018)]
        up1 = [R(-0.035, -0.11, 0.055), R(0.035, -0.11, 0.055), R(0.04, 0.02, 0.06), R(-0.04, 0.02, 0.06)]
        p.loft(mat, [up0, up1], top=True)
    return p.done(footprint=(-0.13, 0.13, -0.14, 0.13))


def doormat(B, x, y, z=0.0, yaw=0.0, w=0.8, d=0.5, mat="CT_Wood", border="CT_Rubber", solid=False):
    """[flat] A bristle doormat 12 mm thick with a dark rubber border."""
    p = kit._P(B, x, y, z, yaw, "doormat")
    p.kind = "flat"
    p.box(border, -w / 2, w / 2, -d / 2, d / 2, 0.0, 0.01, f="xXyYZ")
    p.box(mat, -w / 2 + 0.04, w / 2 - 0.04, -d / 2 + 0.04, d / 2 - 0.04, 0.01, 0.014, f="xXyYZ")
    return p.done()


def key_board(B, x, y, z=0.0, yaw=0.0, zc=1.5, n=3, seed=0, solid=False):
    """[wall] A little wooden key board by the door: a shaped plank with brass hooks and n bunches of keys."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "key_board")
    p.kind = "wall"
    p.bev(WOODL, -0.17, 0.17, -0.018, 0.0, zc - 0.06, zc + 0.06, 0.006)
    for k in range(n):
        u = -0.11 + 0.22 * k / max(1, n - 1)
        p.rod(BRASS, (u, -0.018, zc - 0.03), (u, -0.045, zc - 0.02), 0.008, 3)
        L = rnd.uniform(0.05, 0.08)
        p.box(rnd.choice((BRASS, "CT_Aluminium", STEEL)), u - 0.008, u + 0.008, -0.05, -0.044, zc - 0.03 - L, zc - 0.03)
        p.lathe(rnd.choice(("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterYellow")), u, -0.047,
                [(0.0, zc - 0.05 - L), (0.015, zc - 0.045 - L), (0.0, zc - 0.035 - L)], 4, top=False)
    return p.done()


# ------------------------------------------------------------------------------------------------ kitchen
def saucepan(B, x, y, z=0.0, yaw=0.0, r=0.1, h=0.12, mat="CT_PlasterRed", lid=True, solid=False):
    """[prop] An enamel saucepan with two ear handles and a lid with a knob (on a hob, a shelf)."""
    p = kit._P(B, x, y, z, yaw, "saucepan")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(r * 0.95, 0.0), (r, 0.01), (r, h)], 8, top=False, bottom=False)
    if lid:
        p.lathe(mat, 0, 0, [(r + 0.006, h), (r * 0.6, h + 0.02), (0.012, h + 0.03)], 8, top=True)
        p.cyl("CT_ConcreteDark", 0, 0, h + 0.028, h + 0.045, 0.014, 4)
    else:
        p.lathe("CT_ConcreteDark", 0, 0, [(r - 0.004, h - 0.03), (0.0, h - 0.029)], 8, top=False)
    for s in (-1, 1):
        p.box(mat, s * r - 0.012, s * r + 0.012 + s * 0.02, -0.018, 0.018, h - 0.035, h - 0.02)
    return p.done()


def frying_pan(B, x, y, z=0.0, yaw=0.0, r=0.12, solid=False):
    """[prop] A black cast-iron frying pan, its handle toward +x."""
    p = kit._P(B, x, y, z, yaw, "frying_pan")
    p.kind = "prop"
    p.lathe("CT_ConcreteDark", 0, 0, [(r * 0.85, 0.0), (r, 0.045)], 8, top=False, bottom=True)
    p.lathe("CT_Steel", 0, 0, [(r * 0.84, 0.006), (0.0, 0.007)], 8, top=False)
    p.rod("CT_ConcreteDark", (r, 0.0, 0.04), (r + 0.17, 0.0, 0.06), 0.022, 4, caps=True)
    return p.done()


def bread_board(B, x, y, z=0.0, yaw=0.0, solid=False):
    """[prop] A wooden bread board with a cut loaf of rye (dark crust, a pale cut face), two slices and a knife."""
    p = kit._P(B, x, y, z, yaw, "bread_board")
    p.kind = "prop"
    p.bev(WOODL, -0.19, 0.19, -0.12, 0.12, 0.0, 0.018, 0.005, 0.02)
    p.rod(WOODL, (0.19, 0.0, 0.009), (0.25, 0.0, 0.009), 0.03, 4, caps=True)
    p.bev("CT_Wood", -0.15, 0.04, -0.06, 0.06, 0.018, 0.1, 0.03, 0.02)        # the loaf
    p.box("CT_PlasterYellow", 0.04, 0.042, -0.055, 0.055, 0.022, 0.095, f="X")  # its cut face
    for k in range(2):
        u = 0.07 + 0.035 * k
        p.hexa("CT_PlasterYellow", [(u, -0.05, 0.018), (u + 0.012, -0.05, 0.018), (u + 0.012, 0.05, 0.018), (u, 0.05, 0.018)],
               [(u + 0.02, -0.05, 0.09), (u + 0.032, -0.05, 0.09), (u + 0.032, 0.05, 0.09), (u + 0.02, 0.05, 0.09)])
    p.box("CT_Steel", -0.12, 0.06, 0.075, 0.095, 0.018, 0.022)
    p.box("CT_Wood", 0.06, 0.15, 0.072, 0.098, 0.018, 0.03)
    return p.done()


def dish_towel(B, x, y, z, yaw=0.0, w=0.3, hang=0.38, mat="CT_TileWhite", stripe="CT_PlasterRed", solid=False):
    """[prop] A striped tea towel folded over a rail (an oven's handle, a chair's back): (x, y, z) = the fold on top,
    the cloth hanging `hang` m on the front (-y) and less behind."""
    p = kit._P(B, x, y, z, yaw, "dish_towel")
    p.kind = "hung"
    t = 0.006
    p.box(mat, -w / 2, w / 2, -0.016 - t, -0.016, -hang, 0.0, f="xXyYz")
    p.box(mat, -w / 2, w / 2, 0.016, 0.016 + t, -hang * 0.45, 0.0, f="xXyYz")
    p.box(mat, -w / 2, w / 2, -0.016 - t, 0.016 + t, 0.0, 0.008, f="xXyYZ")
    for zz in (-hang + 0.05, -hang + 0.09):
        p.box(stripe, -w / 2 - 0.002, w / 2 + 0.002, -0.016 - t - 0.002, -0.016 - t + 0.001, zz, zz + 0.02, f="y")
    return p.done()


def jar_row(B, x, y, z=0.0, yaw=0.0, n=4, seed=0, solid=False):
    """[prop] A row of preserve jars (gherkins, jam, apricots): glass-green bodies with coloured contents and tin /
    cloth-tied lids, along x (0.11 m a jar)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "jar_row")
    p.kind = "prop"
    fills = ("CT_PlasterRed", "CT_PlasterGreen", "CT_PlasterYellow", "CT_PlasterPink", "CT_Copper", "CT_Leaf")
    for k in range(n):
        u = (k - (n - 1) / 2) * 0.11
        h = rnd.choice((0.13, 0.16, 0.2))
        r = 0.045 if h < 0.18 else 0.055
        p.lathe(rnd.choice(fills), u, 0, [(r * 0.9, 0.0), (r, 0.015), (r, h * 0.8), (r * 0.75, h * 0.9)], 6, top=False)
        if rnd.random() < 0.5:
            p.cyl(rnd.choice(("CT_Aluminium", "CT_Brass")), u, 0, h * 0.9, h, r * 0.78, 6)
        else:
            p.lathe(rnd.choice(("CT_Paper", "CT_TileWhite", "CT_PlasterRed")), u, 0,
                    [(r * 0.75, h * 0.88), (r * 0.95, h * 0.93), (r * 0.5, h), (0.0, h + 0.004)], 6, top=False)
    return p.done()


def fruit_bowl(B, x, y, z=0.0, yaw=0.0, n=5, seed=0, solid=False):
    """[prop] An enamel bowl of apples (red and green), one lying beside it."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "fruit_bowl")
    p.kind = "prop"
    p.lathe("CT_TileWhite", 0, 0, [(0.06, 0.0), (0.13, 0.05), (0.15, 0.08)], 8, top=False, bottom=True)
    for k in range(n):
        a = 2 * math.pi * k / n + rnd.uniform(-0.2, 0.2)
        rr = 0.06 if k else 0.0
        cx, cy = rr * math.cos(a), rr * math.sin(a)
        zc = 0.08 if k else 0.11
        mt = rnd.choice(("CT_PlasterRed", "CT_PlasterRed", "CT_PlasterGreen", "CT_PlasterYellow"))
        p.lathe(mt, cx, cy, [(0.0, zc - 0.035), (0.035, zc - 0.015), (0.033, zc + 0.02), (0.0, zc + 0.03)], 5, top=False)
    p.lathe("CT_PlasterRed", 0.2, -0.04, [(0.0, 0.0), (0.035, 0.02), (0.033, 0.055), (0.0, 0.065)], 5, top=False)
    return p.done()


def mug(B, x, y, z=0.0, yaw=0.0, mat="CT_TileWhite", solid=False):
    """[prop] An enamel mug with a handle, tea in it."""
    p = kit._P(B, x, y, z, yaw, "mug")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.038, 0.0), (0.04, 0.09)], 6, top=False, bottom=False)
    p.lathe("CT_Wood", 0, 0, [(0.037, 0.075), (0.0, 0.076)], 6, top=False)
    p.tube(mat, [(0.04, 0, 0.07), (0.065, 0, 0.065), (0.065, 0, 0.025), (0.04, 0, 0.02)], 0.012, 3)
    return p.done()


def thermos(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed", solid=False):
    """[prop] A Soviet vacuum flask: painted body, aluminium shoulder and the cup screwed on as the lid."""
    p = kit._P(B, x, y, z, yaw, "thermos")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.045, 0.0), (0.05, 0.02), (0.05, 0.24)], 8, top=False)
    p.lathe("CT_Aluminium", 0, 0, [(0.05, 0.24), (0.035, 0.27), (0.04, 0.33), (0.0, 0.335)], 8, top=False)
    return p.done()


# ------------------------------------------------------------------------------------------------ rooms
def throw(B, x, y, z, yaw=0.0, w=0.95, d=0.5, drop=0.22, mat="CT_PlasterRed", stripe="CT_PlasterYellow", solid=False):
    """[prop] A folded woollen blanket laid across the foot of a bed (or a sofa's arm): (x, y, z) = the middle of its
    top on the mattress, w across, d deep, falling `drop` over both sides along x. Two stripes."""
    p = kit._P(B, x, y, z, yaw, "throw")
    p.kind = "hung"                    # draped: its sides hang free beside the mattress
    t = 0.035
    hw, hd = w / 2, d / 2
    p.cushion(mat, -hw, hw, -hd, hd, -0.004, t, 0.008)
    for s in (-1, 1):
        x0, x1 = (hw + 0.004, hw + 0.03) if s > 0 else (-hw - 0.03, -hw - 0.004)
        p.box(mat, x0, x1, -hd, hd, -drop, t * 0.6, f=("XyYz" if s > 0 else "xyYz"))
    for v in (-hd * 0.55, hd * 0.45):
        p.box(stripe, -hw + 0.01, hw - 0.01, v, v + 0.05, t - 0.003, t + 0.003, f="Z")
    return p.done()


def cushion_pair(B, x, y, z, yaw=0.0, gap=0.9, mats=("CT_PlasterYellow", "CT_PlasterBlue"), solid=False):
    """[prop] Two square cushions leaning on a sofa's back at its two ends: (x, y, z) = the middle of the seat at the
    back edge, the cushions gap m apart, leaning toward -y."""
    p = kit._P(B, x, y, z, yaw, "cushions")
    p.kind = "prop"
    for k, s in enumerate((-1, 1)):
        u = s * gap / 2
        p.hexa(mats[k % len(mats)], [(u - 0.2, -0.13, 0.0), (u + 0.2, -0.13, 0.0), (u + 0.2, 0.0, 0.0), (u - 0.2, 0.0, 0.0)],
               [(u - 0.19, 0.0, 0.36), (u + 0.19, 0.0, 0.36), (u + 0.19, 0.1, 0.36), (u - 0.19, 0.1, 0.36)])
    return p.done()


def doily(B, x, y, z, yaw=0.0, r=0.17, solid=False):
    """[prop] A crocheted lace doily (white, scalloped edge) under a radio, a vase, a TV."""
    p = kit._P(B, x, y, z, yaw, "doily")
    p.kind = "prop"
    n = 16
    pts = []
    for k in range(n):
        a = 2 * math.pi * k / n
        rr = r * (1.0 if k % 2 == 0 else 0.86)
        pts.append((rr * math.cos(a), rr * math.sin(a), 0.003))
    p.face("CT_TileWhite", pts)
    p.face("CT_Paper", [(q[0] * 0.55, q[1] * 0.55, 0.0045) for q in pts[::2]])
    return p.done()


def photo_wall(B, x, y, z=0.0, yaw=0.0, zc=1.65, n=5, seed=0, w=0.9, solid=False):
    """[wall] A cluster of family photos on the wall (n frames, 0.12..0.3 m, wood, brass and black frames, sepia and
    grey prints with a figure: a head on shoulders), grouped round (x, zc) within w."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "photo_wall")
    p.kind = "wall"
    slots = [(-0.3, 0.12), (0.0, 0.18), (0.28, 0.1), (-0.18, -0.16), (0.14, -0.14), (0.38, -0.12), (-0.4, -0.1)]
    for k in range(min(n, len(slots))):
        su, sz = slots[k]
        u, zz = su * w / 0.9, zc + sz
        fw = rnd.choice((0.14, 0.18, 0.22, 0.26))
        fh = fw * rnd.choice((1.25, 0.8, 1.3))
        frame = rnd.choice((WOOD, "CT_Brass", "CT_ConcreteDark", WOOD))
        p.box(frame, u - fw / 2, u + fw / 2, -0.018, 0.0, zz - fh / 2, zz + fh / 2, f="xXyZz")
        m = 0.022
        p.box("CT_Paper", u - fw / 2 + m, u + fw / 2 - m, -0.021, -0.018, zz - fh / 2 + m, zz + fh / 2 - m, f="y")
        pr = rnd.choice(("CT_PlasterGrey", "CT_PlasterYellow", "CT_PlasterGrey", "CT_ShipCream"))
        m2 = m + 0.014
        p.box(pr, u - fw / 2 + m2, u + fw / 2 - m2, -0.024, -0.021, zz - fh / 2 + m2, zz + fh / 2 - m2, f="y")
        # a figure: shoulders and a head (one or two people)
        k2 = 2 if fw > 0.2 and rnd.random() < 0.6 else 1
        for j in range(k2):
            cu = u + (0 if k2 == 1 else (j - 0.5) * fw * 0.34)
            sw = (fw - 2 * m2) * (0.36 if k2 == 1 else 0.22)
            zb = zz - fh / 2 + m2
            p.face("CT_ConcreteDark", [(cu - sw, -0.0255, zb), (cu + sw, -0.0255, zb), (cu + sw * 0.6, -0.0255, zb + fh * 0.22),
                                       (cu - sw * 0.6, -0.0255, zb + fh * 0.22)])
            hr = sw * 0.45
            hz = zb + fh * 0.22 + hr * 1.1
            p.face("CT_ConcreteDark", [(cu + hr * math.cos(2 * math.pi * i / 6), -0.0255, hz + hr * 1.2 * math.sin(2 * math.pi * i / 6))
                                       for i in range(6)])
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


def pot_plant(B, x, y, z=0.0, yaw=0.0, pot="CT_PlasterRed", kind="tuft", seed=0, solid=False):
    """[prop] A small pot (0.14 m) on a sill or a shelf: kind tuft (a few blades) | cactus | flower | geranium."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "pot_plant")
    p.kind = "prop"
    p.lathe(pot, 0, 0, [(0.045, 0.0), (0.065, 0.11), (0.07, 0.12)], 6, top=False)
    p.lathe("CT_Wood", 0, 0, [(0.066, 0.105), (0.0, 0.108)], 6, top=False)
    if kind == "cactus":
        p.lathe("CT_PlasterGreen", 0, 0, [(0.04, 0.1), (0.045, 0.2), (0.03, 0.27), (0.0, 0.29)], 6, top=False)
        p.rod("CT_PlasterGreen", (0.03, 0, 0.18), (0.08, 0, 0.24), 0.03, 4)
    elif kind == "geranium":
        for k in range(5):
            a = 2 * math.pi * k / 5 + rnd.uniform(-0.3, 0.3)
            cx, cy = 0.07 * math.cos(a), 0.07 * math.sin(a)
            p.lathe("CT_Leaf", cx, cy, [(0.0, 0.14), (0.06, 0.17), (0.0, 0.19)], 5, top=False)
        for k in range(3):
            a = 2 * math.pi * k / 3 + 0.5
            cx, cy = 0.04 * math.cos(a), 0.04 * math.sin(a)
            p.rod("CT_Leaf", (cx * 0.3, cy * 0.3, 0.12), (cx, cy, 0.26), 0.008, 3)
            p.lathe("CT_PlasterRed", cx, cy, [(0.0, 0.24), (0.035, 0.26), (0.03, 0.29), (0.0, 0.3)], 5, top=False)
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
                p.lathe(rnd.choice(("CT_PlasterRed", "CT_PlasterPink", "CT_PlasterYellow")), 0.05 * math.cos(a),
                        0.05 * math.sin(a), [(0.0, 0.3), (0.03, 0.32), (0.0, 0.34)], 4, top=False)
    return p.done(footprint=(-0.07, 0.07, -0.07, 0.07))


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
    return p.done()


def book_open(B, x, y, z, yaw=0.0, cover="CT_PlasterBlue", solid=False):
    """[prop] A book lying open, face up (two pages in a shallow V on the cover)."""
    p = kit._P(B, x, y, z, yaw, "book_open")
    p.kind = "prop"
    p.box(cover, -0.16, 0.16, -0.11, 0.11, 0.0, 0.006, f="xXyYZ")
    for s in (-1, 1):
        p.face("CT_Paper", [(0.0, -0.1, 0.012), (s * 0.15, -0.1, 0.024), (s * 0.15, 0.1, 0.024), (0.0, 0.1, 0.012)][::(1 if s > 0 else -1)])
    p.card_top("paper_letter", 0.02, 0.14, -0.08, 0.08, 0.026)
    return p.done()


def stacked_paper(B, x, y, z=0.0, yaw=0.0, n=6, cover=("CT_PlasterBlue", "CT_PlasterGreen", "CT_Paper"), seed=0, solid=False):
    """[prop] A pile of exercise books / folders, each a little askew (a teacher's marking, a clerk's papers)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "paper_pile")
    p.kind = "prop"
    zz = 0.0
    for k in range(n):
        a = math.radians(rnd.uniform(-8, 8))
        ca, sa = math.cos(a), math.sin(a)
        R = lambda u, v, h: (u * ca - v * sa + rnd.uniform(-0.004, 0.004), u * sa + v * ca, h)
        bot = [R(-0.1, -0.14, zz), R(0.1, -0.14, zz), R(0.1, 0.14, zz), R(-0.1, 0.14, zz)]
        top = [(q[0], q[1], zz + 0.009) for q in bot]
        p.loft(cover[k % len(cover)], [bot, top], top=True)
        zz += 0.01
    p.card_top("paper_letter", -0.07, 0.07, -0.1, 0.1, zz + 0.002)
    return p.done(top=zz)


# ------------------------------------------------------------------------------------------------ trade, hobby
def ship_model(B, x, y, z, yaw=0.0, solid=False):
    """[prop] A sailor's model ship (a three-masted barque, 0.55 m) on a wooden stand: dark hull with a red bottom, a
    white stripe, cream sails, rigging lines."""
    p = kit._P(B, x, y, z, yaw, "ship_model")
    p.kind = "prop"
    p.box(WOOD, -0.2, 0.2, -0.05, 0.05, 0.0, 0.025)
    for s in (-0.12, 0.12):
        p.box(WOOD, s - 0.012, s + 0.012, -0.02, 0.02, 0.025, 0.07)
    L, B_, H = 0.27, 0.055, 0.07
    z0 = 0.06
    ring = lambda w, zz, cut: [(-L * cut, 0.0, zz), (-L * 0.6, -w, zz), (L * 0.7, -w, zz), (L, 0.0, zz), (L * 0.7, w, zz), (-L * 0.6, w, zz)]
    p.loft("CT_PlasterRed", [ring(B_ * 0.4, z0, 0.8), ring(B_ * 0.85, z0 + H * 0.45, 0.92)], top=False, bottom=True)
    p.loft("CT_ShipNavy", [ring(B_ * 0.85, z0 + H * 0.45, 0.92), ring(B_, z0 + H, 1.0)], top=True)
    p.box("CT_TileWhite", -L * 0.55, L * 0.65, -B_ * 0.95, B_ * 0.95, z0 + H * 0.62, z0 + H * 0.7, f="yY")
    p.rod(WOOD, (L, 0.0, z0 + H), (L + 0.12, 0.0, z0 + H + 0.06), 0.008, 3)
    for k, (u, h) in enumerate(((-0.16, 0.3), (0.0, 0.36), (0.15, 0.3))):
        p.rod(WOOD, (u, 0.0, z0 + H), (u, 0.0, z0 + H + h), 0.01, 4)
        for j, (zb, wd) in enumerate(((0.06, 0.11), (0.15, 0.09), (0.23, 0.065))):
            if zb + 0.07 > h:
                continue
            zs = z0 + H + zb
            two_sided(p, "CT_ShipCream", [(u - 0.006, -wd, zs), (u - 0.006, wd, zs), (u + 0.006, wd * 0.85, zs + 0.075),
                                          (u + 0.006, -wd * 0.85, zs + 0.075)])
    p.rod("CT_Paper", (-0.16, 0.0, z0 + H + 0.3), (0.0, 0.0, z0 + H + 0.36), 0.003, 3)
    p.rod("CT_Paper", (0.0, 0.0, z0 + H + 0.36), (0.15, 0.0, z0 + H + 0.3), 0.003, 3)
    p.rod("CT_Paper", (0.15, 0.0, z0 + H + 0.3), (L + 0.12, 0.0, z0 + H + 0.06), 0.003, 3)
    return p.done(footprint=(-0.2, 0.2, -0.06, 0.06))


def star_chart(B, x, y, z=0.0, yaw=0.0, zc=1.6, r=0.32, solid=False):
    """[wall] An astronomer's round star chart (a planisphere) in a square frame: dark blue sky, a pale ring of months,
    little star dots."""
    rnd = random.Random(7)
    p = kit._P(B, x, y, z, yaw, "star_chart")
    p.kind = "wall"
    p.box(WOOD, -r - 0.04, r + 0.04, -0.02, 0.0, zc - r - 0.04, zc + r + 0.04, f="xXyZz")
    p.box("CT_Paper", -r - 0.02, r + 0.02, -0.022, -0.02, zc - r - 0.02, zc + r + 0.02, f="y")
    n = 16
    ring = lambda rr, yy: [(rr * math.cos(2 * math.pi * k / n), yy, zc + rr * math.sin(2 * math.pi * k / n)) for k in range(n)]
    p.face("CT_PlasterYellow", ring(r, -0.024))
    p.face("CT_ShipNavy", ring(r * 0.86, -0.026))
    for k in range(14):
        a = rnd.uniform(0, 2 * math.pi)
        rr = r * 0.8 * math.sqrt(rnd.random())
        cu, cz = rr * math.cos(a), zc + rr * math.sin(a)
        s = rnd.choice((0.006, 0.009, 0.013))
        p.face("CT_TileWhite", [(cu, -0.028, cz - s), (cu + s, -0.028, cz), (cu, -0.028, cz + s), (cu - s, -0.028, cz)])
    for k in range(12):
        a = 2 * math.pi * k / 12
        p.box("CT_ConcreteDark", r * 0.9 * math.cos(a) - 0.003, r * 0.9 * math.cos(a) + 0.003, -0.027, -0.025,
              zc + r * 0.9 * math.sin(a) - 0.012, zc + r * 0.9 * math.sin(a) + 0.012, f="y")
    return p.done()


def jars_brushes(B, x, y, z=0.0, yaw=0.0, seed=0, solid=False):
    """[prop] A painter's two jars of brushes and a stained rag, a tube or two."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "jars_brushes")
    p.kind = "prop"
    for k, u in enumerate((-0.06, 0.06)):
        p.lathe("CT_Glass" if k == 0 else "CT_Aluminium", u, 0, [(0.04, 0.0), (0.042, 0.13)], 6, top=False, bottom=False)
        p.lathe(rnd.choice(("CT_PlasterBlue", "CT_Copper")), u, 0, [(0.038, 0.002), (0.0, 0.05)], 6, top=False)
        for j in range(4):
            a = 2 * math.pi * j / 4 + rnd.uniform(-0.3, 0.3)
            tip = (u + 0.05 * math.cos(a), 0.05 * math.sin(a), 0.27 + rnd.uniform(-0.03, 0.03))
            p.rod(rnd.choice((WOOD, WOODL, "CT_PlasterRed")), (u, 0.0, 0.01), tip, 0.008, 3)
    p.box("CT_Paper", -0.02, 0.14, 0.05, 0.13, 0.0, 0.012)
    p.box("CT_PlasterBlue", 0.0, 0.06, 0.07, 0.1, 0.012, 0.014, f="Z")
    p.box("CT_PlasterRed", 0.07, 0.11, 0.06, 0.12, 0.012, 0.014, f="Z")
    p.rod("CT_Aluminium", (-0.16, 0.06, 0.01), (-0.08, 0.04, 0.01), 0.02, 4, caps=True)
    return p.done()


# ------------------------------------------------------------------------------------------------ children
def teddy(B, x, y, z=0.0, yaw=0.0, mat="CT_Wood", solid=False):
    """[prop] A sitting teddy bear (0.28 m): body, head, ears, legs forward."""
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


# ------------------------------------------------------------------------------------------------ laundry
def laundry_line(B, a, b, z, items=6, seed=0, maxh=1.0, mats=("CT_TileWhite", "CT_PlasterBlue", "CT_TileWhite", "CT_PlasterPink",
                                                       "CT_PlasterYellow", "CT_TileWhite")):
    """A washing line from world point a to b at height z (two hooks), sagging a little, with `items` things pegged
    on it: sheets, shirts, towels, socks (two-sided cards). Straight into B.detail, no kit item (hung, never in the
    way: keep z over 1.9 m)."""
    rnd = random.Random(seed)
    m = B.detail
    L = math.dist(a, b)
    ex, ey = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    nx, ny = -ey, ex
    sag = min(0.12, L * 0.02)
    zl = lambda s: z - sag * 4 * (s / L) * (1 - s / L)
    n = 10
    for k in range(n):
        s0, s1 = L * k / n, L * (k + 1) / n
        p0 = (a[0] + ex * s0, a[1] + ey * s0, zl(s0))
        p1 = (a[0] + ex * s1, a[1] + ey * s1, zl(s1))
        m.face("CT_Paper", [(p0[0] + nx * 0.004, p0[1] + ny * 0.004, p0[2]), (p1[0] + nx * 0.004, p1[1] + ny * 0.004, p1[2]),
                            (p1[0] - nx * 0.004, p1[1] - ny * 0.004, p1[2] + 0.006), (p0[0] - nx * 0.004, p0[1] - ny * 0.004, p0[2] + 0.006)])
    s = 0.25
    k = 0
    while s < L - 0.3 and k < items:
        kind = rnd.choice(("sheet", "shirt", "towel", "towel", "socks")) if k else "sheet"
        w = {"sheet": 1.0, "shirt": 0.5, "towel": 0.45, "socks": 0.25}[kind]
        h = min(maxh, {"sheet": 1.0, "shirt": 0.62, "towel": 0.6, "socks": 0.26}[kind])
        if s + w > L - 0.15:
            w = L - 0.15 - s
            if w < 0.2:
                break
        mat = mats[k % len(mats)]
        za, zb = zl(s), zl(s + w)
        sw = rnd.uniform(-0.03, 0.03)
        pa = (a[0] + ex * s, a[1] + ey * s)
        pb = (a[0] + ex * (s + w), a[1] + ey * (s + w))
        if kind == "socks":
            for j in range(2):
                u0 = s + j * 0.13
                q0 = (a[0] + ex * u0, a[1] + ey * u0)
                q1 = (a[0] + ex * (u0 + 0.08), a[1] + ey * (u0 + 0.08))
                zz = zl(u0)
                two_sided(m, mat, [(q0[0], q0[1], zz - h), (q1[0], q1[1], zz - h), (q1[0], q1[1], zz), (q0[0], q0[1], zz)])
        elif kind == "shirt":
            cx, cy = (pa[0] + pb[0]) / 2, (pa[1] + pb[1]) / 2
            zz = (za + zb) / 2
            two_sided(m, mat, [(pa[0] + ex * 0.08, pa[1] + ey * 0.08, zz - h), (pb[0] - ex * 0.08, pb[1] - ey * 0.08, zz - h),
                               (pb[0] + nx * sw, pb[1] + ny * sw, zb), (pa[0] + nx * sw, pa[1] + ny * sw, za)])
            for sgn, pp in ((-1, pa), (1, pb)):
                two_sided(m, mat, [(pp[0], pp[1], za - 0.02), (pp[0] + sgn * ex * 0.14, pp[1] + sgn * ey * 0.14, za - 0.25),
                                   (pp[0] + sgn * ex * 0.08, pp[1] + sgn * ey * 0.08, za - 0.32)])
            m.face("CT_ConcreteDark", [(cx - ex * 0.05 - nx * 0.004, cy - ey * 0.05 - ny * 0.004, zz - 0.02),
                                       (cx + ex * 0.05 - nx * 0.004, cy + ey * 0.05 - ny * 0.004, zz - 0.02),
                                       (cx - nx * 0.004, cy - ny * 0.004, zz - 0.09)])
        else:
            two_sided(m, mat, [(pa[0] + nx * sw, pa[1] + ny * sw, za - h), (pb[0] + nx * sw, pb[1] + ny * sw, zb - h * rnd.uniform(0.95, 1.05)),
                               (pb[0], pb[1], zb), (pa[0], pa[1], za)])
            if kind == "towel":
                two_sided(m, "CT_PlasterRed" if mat == "CT_TileWhite" else "CT_TileWhite",
                          [(pa[0] + nx * (sw - 0.004), pa[1] + ny * (sw - 0.004), za - h + 0.06),
                           (pb[0] + nx * (sw - 0.004), pb[1] + ny * (sw - 0.004), zb - h + 0.06),
                           (pb[0] + nx * (sw - 0.004), pb[1] + ny * (sw - 0.004), zb - h + 0.1),
                           (pa[0] + nx * (sw - 0.004), pa[1] + ny * (sw - 0.004), za - h + 0.1)])
        for t in (0.03, w - 0.03):           # pegs
            q = (a[0] + ex * (s + t), a[1] + ey * (s + t))
            zz = zl(s + t)
            m.face("CT_WoodLight", [(q[0] - ex * 0.006 + nx * 0.008, q[1] - ey * 0.006 + ny * 0.008, zz - 0.05),
                                    (q[0] + ex * 0.006 + nx * 0.008, q[1] + ey * 0.006 + ny * 0.008, zz - 0.05),
                                    (q[0] + ex * 0.006 + nx * 0.008, q[1] + ey * 0.006 + ny * 0.008, zz + 0.03),
                                    (q[0] - ex * 0.006 + nx * 0.008, q[1] - ey * 0.006 + ny * 0.008, zz + 0.03)])
        s += w + rnd.uniform(0.06, 0.18)
        k += 1


def ironing_board(B, x, y, z=0.0, yaw=0.0, solid=False):
    """An ironing board (1.2 m, pointed toward +x) on crossed legs with an iron standing on its heel rest and a shirt
    half folded on it."""
    p = kit._P(B, x, y, z, yaw, "ironing_board")
    h = 0.85
    out = [(-0.6, -0.18), (0.35, -0.18), (0.6, 0.0), (0.35, 0.18), (-0.6, 0.18)]
    p.loft("CT_PlasterBlue", [[(u, v, h - 0.025) for u, v in out], [(u, v, h) for u, v in out]], top=True, bottom=True)
    for s in (-1, 1):
        p.rod(STEEL, (-0.35, s * 0.15, 0.0), (0.2, s * 0.12, h - 0.03), 0.02, 4)
        p.rod(STEEL, (0.25, s * 0.15, 0.0), (-0.3, s * 0.12, h - 0.03), 0.02, 4)
    p.box("CT_Aluminium", -0.6, -0.45, -0.12, 0.12, h, h + 0.008)
    p.hexa("CT_Steel", [(-0.58, -0.06, h + 0.008), (-0.47, -0.06, h + 0.008), (-0.47, 0.06, h + 0.008), (-0.58, 0.06, h + 0.008)],
           [(-0.58, -0.05, h + 0.2), (-0.52, -0.05, h + 0.2), (-0.52, 0.05, h + 0.2), (-0.58, 0.05, h + 0.2)])
    p.rod("CT_ConcreteDark", (-0.56, 0.0, h + 0.2), (-0.56, 0.0, h + 0.28), 0.025, 4)
    p.box("CT_TileWhite", -0.25, 0.15, -0.14, 0.14, h, h + 0.025, f="xXyYZ")
    return p.done(footprint=(-0.6, 0.6, -0.2, 0.2))


def laundry_basket(B, x, y, z=0.0, yaw=0.0, mat="CT_WoodLight", seed=0, solid=False):
    """A wicker laundry basket with a heap of washing (white and coloured) in it."""
    p = kit._P(B, x, y, z, yaw, "laundry_basket")
    p.loft(mat, [kit._ring_rect(-0.25, 0.25, -0.17, 0.17, 0.0, 0.05), kit._ring_rect(-0.29, 0.29, -0.2, 0.2, 0.32, 0.06)],
           top=False, bottom=False)
    p.box(mat, -0.25, 0.25, -0.17, 0.17, 0.01, 0.012, f="Z")
    p.cushion("CT_TileWhite", -0.26, 0.2, -0.17, 0.17, 0.2, 0.38, 0.04)
    p.cushion("CT_PlasterBlue", -0.05, 0.27, -0.16, 0.08, 0.26, 0.4, 0.04)
    for s in (-1, 1):
        p.box(mat, s * 0.29 - 0.01, s * 0.29 + 0.01, -0.06, 0.06, 0.26, 0.3, f="xXyYZ")
    return p.done()


# ------------------------------------------------------------------------------------------------ composites
def _loc(x, y, yaw, lx, ly):
    r = math.radians(yaw)
    return x + lx * math.cos(r) - ly * math.sin(r), y + lx * math.sin(r) + ly * math.cos(r)


def kitchen_life(B, x, y, z, yaw, modules, pan=True, towel=True, board=True, free=None, towel_mat="CT_PlasterRed", seed=0):
    """A kitchen in use, on a kit.kitchen_unit(B, x, y, z, yaw, modules): a saucepan on the back burner, a striped tea
    towel over the oven's handle, a bread board (or a frying pan) on the first free cupboard top. free: the module
    indexes whose top may take things (default: every cupboard). Returns the world (x, y) of what it put down."""
    mods = modules.split(",") if isinstance(modules, str) else list(modules)
    n = len(mods)
    lx = lambda k: -0.3 * n + 0.6 * k + 0.3
    out = {}
    rnd = random.Random(seed)
    if "stove" in mods:
        k = mods.index("stove")
        if pan:
            px, py = _loc(x, y, yaw, lx(k) + 0.13, -0.2)
            saucepan(B, px, py, z + 0.914, yaw, mat=rnd.choice(("CT_PlasterRed", "CT_PlasterBlue", "CT_TileWhite")))
            out["pan"] = (px, py)
        if towel:
            px, py = _loc(x, y, yaw, lx(k) + 0.04, -0.593)
            dish_towel(B, px, py, z + 0.68, yaw, w=0.22, hang=0.32, stripe=towel_mat)
    tops = [k for k, m in enumerate(mods) if m == "cupboard"] if free is None else list(free)
    if board and tops:
        k = tops[0]
        px, py = _loc(x, y, yaw, lx(k), -0.3)
        bread_board(B, px, py, z + 0.9, yaw + rnd.uniform(-8, 8))
        out["board"] = (px, py)
    return out


def arm_lamp(B, x, y, z, yaw=0.0, mat="CT_PlasterGreen", solid=False):
    """[prop] A draughtsman's clamp lamp: a clamp on a board's edge at (x, y, z), a two-part arm rising back and over,
    a cone shade looking down toward -y. Decor (no light)."""
    p = kit._P(B, x, y, z, yaw, "arm_lamp")
    p.kind = "hung"
    p.box(STEEL, -0.025, 0.025, -0.02, 0.03, -0.06, 0.02)
    p.rod(STEEL, (0.0, 0.0, 0.02), (0.0, 0.12, 0.42), 0.016, 4)
    p.rod(STEEL, (0.0, 0.12, 0.42), (0.0, -0.22, 0.58), 0.016, 4)
    p.lathe(mat, 0.0, -0.3, [(0.03, 0.6), (0.06, 0.55), (0.1, 0.44)], 8, top=True, bottom=False)
    p.lathe("CT_Opal", 0.0, -0.3, [(0.09, 0.445), (0.0, 0.47)], 8, top=False)
    return p.done()


def wardrobe_top(B, x, y, z, yaw=0.0, w=0.9, seed=0, solid=False):
    """[prop] What lives on top of a wardrobe: a leather suitcase, a hat box, rolled drawings or rolled maps lying on
    it (x, y, z = the middle of its top)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "wardrobe_top")
    p.kind = "prop"
    p.bev("CT_Leather", -w / 2 + 0.04, -w / 2 + 0.5, -0.2, 0.2, 0.0, 0.16, 0.012, 0.02)
    p.box("CT_Brass", -w / 2 + 0.24, -w / 2 + 0.3, -0.21, -0.2, 0.1, 0.13, f="yxXZ")
    p.box(WOODL, -w / 2 + 0.04, -w / 2 + 0.5, -0.205, 0.205, 0.07, 0.085, f="xXyY")
    for k in range(4):
        v = -0.15 + 0.1 * k
        u0 = w / 2 - 0.62 + rnd.uniform(0, 0.08)
        p.rod("CT_Paper", (u0, v, 0.035 + 0.06 * (k % 2)), (u0 + 0.6, v, 0.035 + 0.06 * (k % 2)), 0.07, 6)
    return p.done()


def door_leaf(B, x, y, z=0.0, yaw=0.0, w=0.9, h=2.05, mat="CT_Door", number=None, plate="label_00", mat_floor=True,
              solid=False):
    """[wall] A closed flat door set on a corridor wall: a frame, the leaf (CT_Door), a brass knob and a letter-plate
    number (an atlas label) and, mat_floor, a doormat before it."""
    p = kit._P(B, x, y, z, yaw, "door_leaf")
    p.kind = "wall"
    p.box(WOOD, -w / 2 - 0.06, w / 2 + 0.06, -0.03, 0.0, 0.0, h + 0.06, f="y")
    p.box(WOOD, -w / 2 - 0.06, -w / 2, -0.03, 0.0, 0.0, h + 0.06, f="xXZ")
    p.box(WOOD, w / 2, w / 2 + 0.06, -0.03, 0.0, 0.0, h + 0.06, f="xXZ")
    p.box(WOOD, -w / 2, w / 2, -0.03, 0.0, h, h + 0.06, f="zZ")
    p.box(mat, -w / 2, w / 2, -0.018, -0.003, 0.0, h, f="y")
    p.lathe(BRASS, w / 2 - 0.1, -0.03, [(0.0, 0.98), (0.025, 1.0), (0.022, 1.04), (0.0, 1.06)], 6, top=False)
    p.box(BRASS, -0.06, 0.06, -0.022, -0.018, 1.55, 1.63, f="y")
    if number:
        p.label(number, 0.0, 1.59, -0.0225, 0.1, 0.06)
    if mat_floor:
        p.box("CT_Rubber", -0.32, 0.32, -0.45, -0.05, 0.0, 0.01, f="xXyYZ")
        p.box("CT_Wood", -0.29, 0.29, -0.42, -0.08, 0.01, 0.014, f="Z")
    return p.done()


def ceiling_dome(B, x, y, ceiling, r=0.18, mat=BRASS):
    """[ceiling] A small opal dome on a ring, flush on the ceiling (the visible fixture of a ceiling B.lamp)."""
    p = kit._P(B, x, y, ceiling, 0.0, "ceiling_dome")
    p.kind = "ceiling"
    p.lathe(mat, 0, 0, [(r + 0.03, 0.0), (r + 0.03, -0.025), (r, -0.03)], 8, top=False)
    p.lathe("CT_Opal", 0, 0, [(r, -0.03), (r * 0.8, -0.1), (r * 0.4, -0.15), (0.0, -0.16)], 8, top=False)
    return p.done()


# ------------------------------------------------------------------------------------------------ studio, kitchen walls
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


def drop_cloth(B, x, y, z=0.0, yaw=0.0, w=1.6, d=1.2, seed=0, solid=False):
    """[flat] A painter's dust sheet on the floor under the easel, rumpled at one edge, spattered with paint."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "drop_cloth")
    p.kind = "flat"
    zz = 0.008
    p.face("CT_Paper", [(-w / 2, -d / 2, zz), (w / 2, -d / 2, zz), (w / 2, d / 2, zz), (-w / 2, d / 2, zz)])
    p.face("CT_Paper", [(w / 2, -d / 2, zz), (w / 2 + 0.06, -d / 2, 0.05), (w / 2 + 0.08, d / 2, 0.045), (w / 2, d / 2, zz)])
    for k in range(11):
        cx, cy = rnd.uniform(-w / 2 + 0.1, w / 2 - 0.1), rnd.uniform(-d / 2 + 0.1, d / 2 - 0.1)
        r = rnd.uniform(0.02, 0.07)
        mt = rnd.choice(("CT_PlasterBlue", "CT_PlasterRed", "CT_PlasterYellow", "CT_ShipNavy", "CT_PlasterGreen"))
        p.face(mt, [(cx + r * math.cos(2 * math.pi * i / 5 + k), cy + r * 0.8 * math.sin(2 * math.pi * i / 5 + k), zz + 0.002)
                    for i in range(5)])
    return p.done()


def still_life(B, x, y, z, yaw=0.0, cloth="CT_TileWhite", seed=0, solid=False):
    """[prop] A painter's still life set up on a table top (x, y, z = the middle of the top): a cloth thrown over the
    table in folds, a jug, a bowl of apples, a bottle, a lemon."""
    p = kit._P(B, x, y, z, yaw, "still_life")
    p.kind = "hung"
    p.cushion(cloth, -0.34, 0.34, -0.34, 0.34, 0.0, 0.012, 0.004)
    p.box(cloth, -0.36, 0.36, -0.36, -0.345, -0.3, 0.008, f="yxXz")
    p.box(cloth, 0.345, 0.36, -0.2, 0.3, -0.4, 0.008, f="XyYz")
    p.done()
    fruit_bowl(B, *_loc(x, y, yaw, 0.06, -0.05), z + 0.012, yaw, n=4, seed=seed)
    q = kit._P(B, *_loc(x, y, yaw, -0.18, 0.16), z + 0.012, yaw, "jug")
    q.kind = "prop"
    q.lathe("CT_PlasterBlue", 0, 0, [(0.05, 0.0), (0.075, 0.08), (0.06, 0.18), (0.045, 0.22), (0.055, 0.25)], 8, top=False, bottom=True)
    q.tube("CT_PlasterBlue", [(0.055, 0, 0.2), (0.11, 0, 0.17), (0.1, 0, 0.08), (0.07, 0, 0.06)], 0.018, 3)
    q.lathe("CT_Glass", 0.17, 0.12, [(0.035, 0.0), (0.037, 0.18), (0.012, 0.26), (0.012, 0.3)], 6, top=True)
    q.lathe("CT_PlasterYellow", -0.02, -0.2, [(0.0, 0.0), (0.03, 0.02), (0.0, 0.05)], 5, top=False)
    return q.done()


def ceiling_airer(B, xs, y0, y1, z, ceiling, seed=0, maxh=0.9):
    """A laundry's ceiling airer: two steel crossbars along x (at y0 and y1) hung on rods from the ceiling, a washing line
    along y at every x of xs, washing pegged on them (laundry_line). Straight into B.detail (hung over people's heads:
    keep z - maxh over 1.9 m)."""
    m = B.detail
    x0, x1 = min(xs) - 0.12, max(xs) + 0.12
    for yy in (y0, y1):
        for (a, b) in (((x0, yy, z), (x1, yy, z)),):
            _rod_w(m, STEEL, a, b, 0.03)
        for xx in (x0 + 0.05, x1 - 0.05):
            _rod_w(m, STEEL, (xx, yy, z), (xx, yy, ceiling), 0.016)
    for k, xx in enumerate(xs):
        laundry_line(B, (xx, y0 + 0.04), (xx, y1 - 0.04), z - 0.01, items=7, seed=seed + k, maxh=maxh)


def _rod_w(m, mat, a, b, w):
    """A square bar of side w between world points a and b, into mesh m (4 sides, no caps)."""
    d = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    L = math.sqrt(d[0] ** 2 + d[1] ** 2 + d[2] ** 2) or 1.0
    t = (d[0] / L, d[1] / L, d[2] / L)
    up = (0.0, 0.0, 1.0) if abs(t[2]) < 0.9 else (1.0, 0.0, 0.0)
    u = (t[1] * up[2] - t[2] * up[1], t[2] * up[0] - t[0] * up[2], t[0] * up[1] - t[1] * up[0])
    lu = math.sqrt(sum(c * c for c in u)) or 1.0
    u = tuple(c / lu * w / 2 for c in u)
    v = (t[1] * u[2] - t[2] * u[1], t[2] * u[0] - t[0] * u[2], t[0] * u[1] - t[1] * u[0])
    corners = [(u[0] + v[0], u[1] + v[1], u[2] + v[2]), (-u[0] + v[0], -u[1] + v[1], -u[2] + v[2]),
               (-u[0] - v[0], -u[1] - v[1], -u[2] - v[2]), (u[0] - v[0], u[1] - v[1], u[2] - v[2])]
    for i in range(4):
        c0, c1 = corners[i], corners[(i + 1) % 4]
        m.face(mat, [(a[0] + c0[0], a[1] + c0[1], a[2] + c0[2]), (a[0] + c1[0], a[1] + c1[1], a[2] + c1[2]),
                     (b[0] + c1[0], b[1] + c1[1], b[2] + c1[2]), (b[0] + c0[0], b[1] + c0[1], b[2] + c0[2])])


# ================================================================================================ homes2 pass's own pieces
def herb_bunches(B, a, b, z, n=5, seed=0, mats=("CT_Leaf", "CT_PlasterGreen", "CT_PlasterYellow", "CT_Leaf", "CT_Wood")):
    """Bunches of herbs drying head down on a string from world point a to b at height z (a botanist's kitchen, a
    gardener's porch): a little steel cord, n bunches (a tied stem bundle and a drooping cone of leaves, some gone
    straw-yellow). Hung over heads: no kit item is blocked (kind "hung")."""
    rnd = random.Random(seed)
    L = math.dist(a[:2], b[:2])
    ex, ey = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    yaw = math.degrees(math.atan2(ey, ex))           # local x along a -> b
    mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
    p = kit._P(B, mid[0], mid[1], z, yaw, "herb_line")
    p.kind = "hung"
    p.rod(STEEL, (-L / 2, 0.0, 0.0), (L / 2, 0.0, 0.0), 0.006, 3)
    for k in range(n):
        u = -L / 2 + L * (k + 0.5) / n + rnd.uniform(-0.04, 0.04)
        h = rnd.uniform(0.2, 0.3)
        r = rnd.uniform(0.045, 0.07)
        mt = mats[(k + seed) % len(mats)]
        p.rod(WOODL, (u, 0.0, 0.0), (u, 0.0, -0.08), 0.018, 3)                       # stems
        p.box("CT_Paper", u - 0.014, u + 0.014, -0.014, 0.014, -0.06, -0.04, f="xXyY")  # the twine
        for j in range(3):                                                              # three sprigs splayed
            a = 2 * math.pi * j / 3 + rnd.uniform(-0.4, 0.4)
            du, dv = 0.03 * math.cos(a), 0.03 * math.sin(a)
            hh = h * rnd.uniform(0.75, 1.0)
            p.lathe(mt if j else rnd.choice(mats), u + du * 0.5, dv * 0.5,
                    [(0.008, -0.07), (r * 0.6, -0.07 - hh * 0.4), (r * 0.45, -0.07 - hh * 0.85), (0.0, -0.07 - hh)], 4,
                    top=True)
    return p.done()


def seed_cabinet(B, x, y, z=0.0, yaw=0.0, cols=4, rows=3, label0=0, solid=False):
    """[prop] A little wooden cabinet of seed drawers (0.46 x 0.28 x 0.32): drawer fronts with brass pulls and a typed
    label each (atlas label_<label0..>: every drawer a different one), the bottom-right drawer pulled out with packets."""
    p = kit._P(B, x, y, z, yaw, "seed_cabinet")
    p.kind = "prop"
    W, D, H = 0.46, 0.28, 0.32
    p.bev(WOOD, -W / 2, W / 2, -D / 2, D / 2, 0.0, H, 0.006)
    cw, ch = (W - 0.03) / cols, (H - 0.03) / rows
    for c in range(cols):
        for r in range(rows):
            u0 = -W / 2 + 0.015 + c * cw + 0.006
            u1 = u0 + cw - 0.012
            z0 = 0.015 + r * ch + 0.006
            z1 = z0 + ch - 0.012
            pull = (c == cols - 1 and r == 0)
            y0 = -D / 2 - (0.12 if pull else 0.0)
            p.box(WOODL, u0, u1, y0 - 0.008, y0, z0, z1, f="yxXZz")
            n = label0 + c * rows + r
            p.label("label_%02d" % (n % 60), (u0 + u1) / 2, z1 - 0.022, y0 - 0.0085, cw - 0.03, 0.022)
            p.box(BRASS, (u0 + u1) / 2 - 0.012, (u0 + u1) / 2 + 0.012, y0 - 0.016, y0 - 0.008, z0 + 0.018, z0 + 0.03,
                  f="yxXZz")
            if pull:                    # the open drawer's sides and the packets standing in it
                for uu in (u0, u1 - 0.006):
                    p.box(WOODL, uu, uu + 0.006, y0, -D / 2 + 0.02, z0, z1 - 0.01, f="xXZ")
                for j, mt in enumerate(("CT_PlasterYellow", "CT_Paper", "CT_PlasterRed")):
                    yy = y0 + 0.025 + j * 0.03
                    p.box(mt, u0 + 0.01, u1 - 0.01, yy, yy + 0.006, z0 + 0.004, z1 + 0.012, f="yYZ")
    return p.done(top=H)


def garden_tools(B, x, y, z=0.0, yaw=0.0, solid=False):
    """[prop] A gardener's corner against a wall (the wall at +y): a spade and a rake leaning on it, a trowel and a pair
    of canvas gloves on an upturned pail, a pair of rubber galoshes."""
    p = kit._P(B, x, y, z, yaw, "garden_tools")
    p.kind = "prop"
    # spade: handle to the wall, blade on the floor
    p.rod(WOODL, (-0.25, -0.2, 0.03), (-0.3, -0.03, 1.15), 0.035, 4)
    p.rod(WOODL, (-0.36, -0.03, 1.15), (-0.24, -0.03, 1.15), 0.03, 4)
    p.hexa(STEEL, [(-0.33, -0.25, 0.0), (-0.17, -0.25, 0.0), (-0.17, -0.22, 0.0), (-0.33, -0.22, 0.0)],
           [(-0.33, -0.21, 0.27), (-0.17, -0.21, 0.27), (-0.17, -0.18, 0.27), (-0.33, -0.18, 0.27)])
    # rake: teeth up against the wall
    p.rod(WOODL, (0.05, -0.22, 0.0), (0.08, -0.03, 1.4), 0.03, 4)
    p.box(STEEL, -0.08, 0.24, -0.05, -0.02, 1.34, 1.37, f="xXyYZz")
    for k in range(7):
        u = -0.07 + 0.05 * k
        p.box(STEEL, u, u + 0.008, -0.09, -0.05, 1.355, 1.362, f="xXyYZz")
    # pail upside down, gloves and a trowel on it
    p.lathe("CT_Aluminium", 0.33, -0.18, [(0.15, 0.0), (0.12, 0.27), (0.0, 0.272)], 8, top=False)
    p.cushion("CT_ShipCream", 0.24, 0.36, -0.26, -0.14, 0.272, 0.3, 0.01)
    p.cushion("CT_ShipCream", 0.3, 0.42, -0.22, -0.1, 0.285, 0.31, 0.01)
    p.rod(WOOD, (0.3, -0.06, 0.28), (0.42, -0.12, 0.28), 0.025, 4)
    p.box(STEEL, 0.2, 0.3, -0.07, -0.01, 0.274, 0.28, f="xXyYZ")
    # galoshes
    for s in (-1, 1):
        u = 0.2 + s * 0.06
        p.bev("CT_Rubber", u - 0.045, u + 0.045, -0.48, -0.22, 0.0, 0.07, 0.015)
        p.bev("CT_Rubber", u - 0.04, u + 0.04, -0.3, -0.22, 0.07, 0.15, 0.01)
    return p.done(footprint=(-0.38, 0.48, -0.5, 0.0))


def pottery_row(B, x, y, z=0.0, yaw=0.0, n=5, w=0.9, seed=0, glazed=0.4, solid=False):
    """[prop] A potter's row of pots along a board (x, y, z = the middle of the board's top): grey unfired bowls, jugs,
    cups and a vase, a few glazed (blue, green, cream)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "pottery_row")
    p.kind = "prop"
    glazes = ("CT_PlasterBlue", "CT_PlasterGreen", "CT_ShipCream", "CT_Copper")
    for k in range(n):
        u = -w / 2 + w * (k + 0.5) / n + rnd.uniform(-0.02, 0.02)
        kind = rnd.choice(("bowl", "jug", "cup", "vase", "bowl"))
        mt = rnd.choice(glazes) if rnd.random() < glazed else rnd.choice(("CT_PlasterGrey", "CT_Concrete", "CT_PlasterGrey"))
        s = rnd.uniform(0.85, 1.15)
        if kind == "bowl":
            prof = [(0.04 * s, 0.0), (0.09 * s, 0.05 * s), (0.1 * s, 0.07 * s), (0.08 * s, 0.065 * s), (0.0, 0.012)]
        elif kind == "jug":
            prof = [(0.05 * s, 0.0), (0.07 * s, 0.07 * s), (0.045 * s, 0.17 * s), (0.055 * s, 0.21 * s), (0.0, 0.2 * s)]
        elif kind == "cup":
            prof = [(0.035, 0.0), (0.045, 0.08), (0.038, 0.078), (0.0, 0.012)]
        else:
            prof = [(0.04 * s, 0.0), (0.08 * s, 0.1 * s), (0.05 * s, 0.22 * s), (0.035 * s, 0.27 * s), (0.045 * s, 0.3 * s),
                    (0.0, 0.28 * s)]
        p.lathe(mt, u, rnd.uniform(-0.03, 0.03), prof, 7, top=False)
    return p.done()


def clay_bin(B, x, y, z=0.0, yaw=0.0, solid=False):
    """[prop] A galvanised bin of wet clay under a damp cloth, a wire cutter on its rim, a lump of clay wrapped in
    plastic beside it."""
    p = kit._P(B, x, y, z, yaw, "clay_bin")
    p.kind = "prop"
    p.lathe("CT_Aluminium", 0, 0, [(0.2, 0.0), (0.22, 0.5)], 8, top=False, bottom=False)
    p.lathe("CT_PlasterGrey", 0, 0, [(0.215, 0.42), (0.12, 0.47), (0.0, 0.48)], 8, top=False)
    p.cushion("CT_ShipCream", -0.17, 0.12, -0.12, 0.15, 0.47, 0.5, 0.012)
    p.rod(STEEL, (0.12, -0.21, 0.5), (0.2, 0.1, 0.5), 0.004, 3)
    for s in (-1, 1):
        p.rod(WOOD, (0.12 + 0.0, -0.21, 0.5), (0.12, -0.21, 0.42), 0.018, 4) if s < 0 else \
            p.rod(WOOD, (0.2, 0.1, 0.5), (0.2, 0.1, 0.42), 0.018, 4)
    p.bev("CT_Glass", 0.28, 0.5, -0.12, 0.1, 0.0, 0.16, 0.04)
    p.bev("CT_PlasterGrey", 0.29, 0.49, -0.11, 0.09, 0.0, 0.15, 0.04)
    return p.done(footprint=(-0.22, 0.5, -0.22, 0.22))


def tablecloth(B, x, y, z, yaw=0.0, w=1.0, d=0.8, drop=0.22, mat="CT_TileWhite", border=None, round_r=None, solid=False):
    """[prop] A cloth over a table top (x, y, z = the middle of the top): the top 3 mm over it, the sides hanging `drop`
    (a round table: round_r, 12 sides). border: a coloured hem band near the bottom edge."""
    p = kit._P(B, x, y, z, yaw, "tablecloth")
    p.kind = "hung"
    t = 0.003
    if round_r:
        r = round_r + 0.012
        n = 12
        ring = lambda rr, zz: [(rr * math.cos(2 * math.pi * k / n), rr * math.sin(2 * math.pi * k / n), zz) for k in range(n)]
        n = 16
        wave = lambda rr, zz, amp: [((rr + (amp if k % 2 else 0.0)) * math.cos(2 * math.pi * k / n),
                                     (rr + (amp if k % 2 else 0.0)) * math.sin(2 * math.pi * k / n), zz) for k in range(n)]
        p.face(mat, ring(r, t))
        p.loft(mat, [wave(r + 0.02, t - drop, 0.035), wave(r + 0.004, t - drop * 0.4, 0.012), ring(r, t)], top=False)
        if border:
            p.loft(border, [wave(r + 0.023, t - drop + 0.02, 0.035), wave(r + 0.02, t - drop + 0.06, 0.03)], top=False)
    else:
        hw, hd = w / 2 + 0.012, d / 2 + 0.012
        p.box(mat, -hw, hw, -hd, hd, t, t + 0.002, f="Z")
        p.loft(mat, [kit._ring_rect(-hw - 0.02, hw + 0.02, -hd - 0.02, hd + 0.02, t - drop, 0.0),
                     kit._ring_rect(-hw, hw, -hd, hd, t + 0.002, 0.0)], top=False)
        if border:
            p.loft(border, [kit._ring_rect(-hw - 0.022, hw + 0.022, -hd - 0.022, hd + 0.022, t - drop + 0.02, 0.0),
                            kit._ring_rect(-hw - 0.019, hw + 0.019, -hd - 0.019, hd + 0.019, t - drop + 0.06, 0.0)],
                   top=False)
    return p.done(top=t + 0.002)


def shoe_pair(B, x, y, z=0.0, yaw=0.0, mat="CT_Leather", splay=10.0, solid=False):
    """[prop] A pair of street shoes (low lace-ups) side by side, toes toward -y."""
    p = kit._P(B, x, y, z, yaw, "shoe_pair")
    p.kind = "prop"
    for s in (-1, 1):
        a = math.radians(-s * splay * 0.5)
        ca, sa = math.cos(a), math.sin(a)
        R = lambda u, v, h: (s * 0.075 + u * ca - v * sa, u * sa + v * ca, h)
        sole = [R(-0.045, -0.14, 0.0), R(0.045, -0.14, 0.0), R(0.045, 0.13, 0.0), R(-0.045, 0.13, 0.0)]
        p.loft("CT_ConcreteDark", [sole, [(q[0], q[1], 0.02) for q in sole]], top=False)
        b0 = [R(-0.045, -0.14, 0.02), R(0.045, -0.14, 0.02), R(0.045, 0.13, 0.02), R(-0.045, 0.13, 0.02)]
        b1 = [R(-0.03, -0.1, 0.07), R(0.03, -0.1, 0.07), R(0.04, 0.12, 0.1), R(-0.04, 0.12, 0.1)]
        p.loft(mat, [b0, b1], top=True)
    return p.done(footprint=(-0.13, 0.13, -0.15, 0.14))


def fishing_tackle(B, x, y, z=0.0, yaw=0.0, solid=False):
    """[prop] A fisherman's things by the door: a wooden tackle box with a lid, a rolled keep-net, a pair of waders
    folded over."""
    p = kit._P(B, x, y, z, yaw, "fishing_tackle")
    p.kind = "prop"
    p.bev(WOOD, -0.22, 0.12, -0.12, 0.12, 0.0, 0.2, 0.008)
    p.hexa(WOODL, [(-0.22, -0.12, 0.2), (0.12, -0.12, 0.2), (0.12, 0.12, 0.2), (-0.22, 0.12, 0.2)],
           [(-0.21, -0.1, 0.23), (0.11, -0.1, 0.23), (0.11, 0.1, 0.23), (-0.21, 0.1, 0.23)])
    p.rod(BRASS, (-0.1, 0.0, 0.23), (0.0, 0.0, 0.23), 0.012, 3)
    p.lathe("CT_ConcreteDark", 0.28, 0.0, [(0.12, 0.0), (0.12, 0.35), (0.0, 0.36)], 8, top=False)
    for k in range(3):
        p.cyl(BRASS, 0.28, 0.0, 0.05 + 0.12 * k, 0.065 + 0.12 * k, 0.125, 8, top=False)
    p.cushion("CT_PlasterGreen", -0.3, 0.42, 0.14, 0.34, 0.0, 0.1, 0.03)
    return p.done(footprint=(-0.3, 0.42, -0.13, 0.34))


# ================================================================================================ leap pass (2026-12-22, round 3)
# Room finishes for the open flats: painted / papered walls with a dado and a picture rail, herringbone parquet, a cream
# ceiling with a cove and a rose, a fabric «абажур» over the table, a cloth on it, a «сервант» with the good china, a china
# cabinet, a mending net on the wall. Everything goes straight into B.detail (no kit item: finishes are not furniture, the
# overlap audit must not see them) except the furniture pieces, which are kit pieces as usual. A room is addressed in a
# flat frame F (anything with .p(u, v) -> (x, y) and the unit vectors .eu, .ev of u and v in the building's plane; Fr()
# is the building's own frame). Walls are given by two floor points a -> b in that frame with the room on the LEFT.
class Fr:
    """A flat frame: origin o, u along eu, v along ev (both unit, eu x ev = +z)."""

    def __init__(self, o=(0.0, 0.0), eu=(1.0, 0.0), ev=(0.0, 1.0)):
        self.o, self.eu, self.ev = o, eu, ev

    def p(self, u, v):
        return (self.o[0] + u * self.eu[0] + v * self.ev[0], self.o[1] + u * self.eu[1] + v * self.ev[1])

    def yaw(self, fu_, fv_):
        dx = fu_ * self.eu[0] + fv_ * self.ev[0]
        dy = fu_ * self.eu[1] + fv_ * self.ev[1]
        return math.degrees(math.atan2(dx, -dy)) % 360.0


def _wall_axes(F, a, b):
    L = math.dist(a, b)
    e = ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
    n = (-e[1], e[0])
    wn = (n[0] * F.eu[0] + n[1] * F.ev[0], n[0] * F.eu[1] + n[1] * F.ev[1], 0.0)
    we = (e[0] * F.eu[0] + e[1] * F.ev[0], e[0] * F.eu[1] + e[1] * F.ev[1], 0.0)

    def P(s, d, z):
        x, y = F.p(a[0] + e[0] * s + n[0] * d, a[1] + e[1] * s + n[1] * d)
        return (x, y, z)
    return L, P, wn, we


def _free_rects(L, ha, hb, holes):
    """The parts of the band [0, L] x [ha, hb] outside the holes [(s0, s1, h0, h1)], as rectangles merged along s."""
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


def _quad_uv(m, pts, uvs, want):
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    nn = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    if nn[0] * want[0] + nn[1] * want[1] + nn[2] * want[2] < 0:
        pts, uvs = pts[::-1], uvs[::-1]
    m.face(kit.ATLAS_SLOT, list(pts), list(uvs))


def wall_band(m, F, a, b, z0, ha, hb, fin, holes=(), off=0.004, tile=0.5):
    """Cover the wall a -> b (room on the left) from z0 + ha to z0 + hb, `off` in front of it, with paint (a CT_
    material) or a wallpaper (an atlas cell repeated every `tile` m, continuous across the wall), leaving the holes
    [(s0, s1, h0, h1)] (s along the wall from a, h over z0) open."""
    L, P, wn, we = _wall_axes(F, a, b)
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
                # seen from the room, s grows to the viewer's LEFT: mirror u so the paper reads the right way round
                fa, fb = (sa - i * tile) / tile, (sb - i * tile) / tile
                ga, gb = (za - j * tile) / tile, (zb - j * tile) / tile
                U = lambda f: cu1 - (cu1 - cu0) * f
                V = lambda g: cv0 + (cv1 - cv0) * g
                _quad_uv(m, [P(sa, off, z0 + za), P(sb, off, z0 + za), P(sb, off, z0 + zb), P(sa, off, z0 + zb)],
                         [(U(fa), V(ga)), (U(fb), V(ga)), (U(fb), V(gb)), (U(fa), V(gb))], wn)


def wall_strip(m, F, a, b, z0, h, t, d, mat, holes=(), bottom=True, ends=True):
    """A moulding along the wall a -> b: from z0 + h up t, standing d out (front, top, bottom faces, end caps where it
    stops at a hole), broken by the holes."""
    L, P, wn, we = _wall_axes(F, a, b)
    for s0, s1, h0, h1 in _free_rects(L, h, h + t, holes):
        za, zb = z0 + h0, z0 + h1
        _ft(m, mat, [P(s0, d, za), P(s1, d, za), P(s1, d, zb), P(s0, d, zb)], wn)
        _ft(m, mat, [P(s0, 0.0, zb), P(s1, 0.0, zb), P(s1, d, zb), P(s0, d, zb)], (0.0, 0.0, 1.0))
        if bottom:
            _ft(m, mat, [P(s0, 0.0, za), P(s1, 0.0, za), P(s1, d, za), P(s0, d, za)], (0.0, 0.0, -1.0))
        if ends:
            for s, sg in ((s0, -1.0), (s1, 1.0)):
                if 1e-3 < s < L - 1e-3:
                    _ft(m, mat, [P(s, 0.0, za), P(s, d, za), P(s, d, zb), P(s, 0.0, zb)], (we[0] * sg, we[1] * sg, 0.0))


def wall_finish(m, F, a, b, z0, z1, holes=(), lower="CT_PlasterGreen", upper="CT_ShipCream", dado=0.9, rail=WOOD,
                prail=None, frieze="CT_Paper", skirt=WOOD, tile=0.5, frames=WOOD):
    """A whole wall dressed: paint (or wood) below the dado, paint or paper above it, a wooden dado rail, an optional
    picture rail at prail (m over z0) with the frieze above it, a skirting board, and a wooden architrave round every
    hole (doors: three sides; windows, h0 > 0.3: four, the bottom one a sill board)."""
    top = z1 - z0
    up_to = prail if prail else top
    if lower:
        wall_band(m, F, a, b, z0, 0.0, dado, lower, holes)
    if upper:
        wall_band(m, F, a, b, z0, dado, up_to, upper, holes, tile=tile)
    if prail and frieze:
        wall_band(m, F, a, b, z0, prail, top, frieze, holes)
    if rail:
        wall_strip(m, F, a, b, z0, dado - 0.02, 0.05, 0.022, rail, holes)
    if prail:
        wall_strip(m, F, a, b, z0, prail - 0.015, 0.03, 0.018, rail or WOOD, holes)
    if skirt:
        wall_strip(m, F, a, b, z0, 0.0, 0.1, 0.02, skirt, holes, bottom=False)
    if frames:
        L, P, wn, we = _wall_axes(F, a, b)
        for s0, s1, h0, h1 in holes:
            w, d = 0.07, 0.022
            sides = [(s0 - w, s0, max(h0 - (w if h0 > 0.3 else 0.0), 0.0), min(h1 + w, top)),
                     (s1, s1 + w, max(h0 - (w if h0 > 0.3 else 0.0), 0.0), min(h1 + w, top))]
            if h1 + w < top:
                sides.append((s0 - w, s1 + w, h1, h1 + w))
            for sa, sb, ha, hb in sides:
                sa, sb = max(sa, 0.0), min(sb, L)
                if sb - sa < 0.01:
                    continue
                _ft(m, frames, [P(sa, d, z0 + ha), P(sb, d, z0 + ha), P(sb, d, z0 + hb), P(sa, d, z0 + hb)], wn)
                _ft(m, frames, [P(sa, 0, z0 + hb), P(sb, 0, z0 + hb), P(sb, d, z0 + hb), P(sa, d, z0 + hb)], (0.0, 0.0, 1.0))
                for s, sg in ((sa, -1.0), (sb, 1.0)):
                    _ft(m, frames, [P(s, 0.0, z0 + ha), P(s, d, z0 + ha), P(s, d, z0 + hb), P(s, 0.0, z0 + hb)], (we[0] * sg, we[1] * sg, 0.0))
            if h0 > 0.3:             # a window: the sill board, 6 cm into the room, flush with the reveal's floor
                sa, sb = max(s0 - 0.1, 0.0), min(s1 + 0.1, L)
                _ft(m, frames, [P(sa, 0.0, z0 + h0), P(sb, 0.0, z0 + h0), P(sb, 0.07, z0 + h0), P(sa, 0.07, z0 + h0)], (0.0, 0.0, 1.0))
                _ft(m, frames, [P(sa, 0.07, z0 + h0 - 0.035), P(sb, 0.07, z0 + h0 - 0.035), P(sb, 0.07, z0 + h0), P(sa, 0.07, z0 + h0)], wn)
                _ft(m, frames, [P(sa, 0.0, z0 + h0 - 0.035), P(sb, 0.0, z0 + h0 - 0.035), P(sb, 0.07, z0 + h0 - 0.035), P(sa, 0.07, z0 + h0 - 0.035)],
                    (0.0, 0.0, -1.0))
                for s, sg in ((sa, -1.0), (sb, 1.0)):
                    _ft(m, frames, [P(s, 0.0, z0 + h0 - 0.035), P(s, 0.07, z0 + h0 - 0.035), P(s, 0.07, z0 + h0), P(s, 0.0, z0 + h0)],
                        (we[0] * sg, we[1] * sg, 0.0))


def room_walls(m, F, rect, z0, z1, holes=None, **kw):
    """wall_finish on the four walls of an axis rectangle (u0, v0, u1, v1) of frame F, room inside. holes: {side:
    [(s0, s1, h0, h1)]} with side in "S" (v0, s from u1 back to u0... no: s from u0), "E", "N", "W"; s is always
    measured from the wall's start: S runs u0 -> u1 at v0, E v0 -> v1 at u1, N u1 -> u0 at v1, W v1 -> v0 at u0.
    kw per side: pass skip="SEN.." to leave walls out."""
    u0, v0, u1, v1 = rect
    holes = holes or {}
    skip = kw.pop("skip", "")
    walls = {"S": ((u0, v0), (u1, v0)), "E": ((u1, v0), (u1, v1)), "N": ((u1, v1), (u0, v1)), "W": ((u0, v1), (u0, v0))}
    for side, (a, b) in walls.items():
        if side in skip:
            continue
        wall_finish(m, F, a, b, z0, z1, holes.get(side, ()), **kw)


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
                if len(cl) >= 3 and abs(sum(cl[i][0] * cl[i - 1][1] - cl[i - 1][0] * cl[i][1] for i in range(len(cl)))) > 2e-5:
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


def floor_tiles(m, F, rect, z, cell="tile_2", tile=1.2):
    """A tiled / lino floor over the axis rectangle (u0, v0, u1, v1) of F at z: an atlas pattern cell every `tile` m."""
    u0, v0, u1, v1 = rect
    cu0, cv0, cu1, cv1 = kit._uvrect(cell)
    i = 0
    u = u0
    while u < u1 - 1e-4:
        ub = min(u1, u0 + (i + 1) * tile)
        j = 0
        v = v0
        while v < v1 - 1e-4:
            vb = min(v1, v0 + (j + 1) * tile)
            fa, fb = (u - u0 - i * tile) / tile, (ub - u0 - i * tile) / tile
            ga, gb = (v - v0 - j * tile) / tile, (vb - v0 - j * tile) / tile
            pts = [(*F.p(u, v), z), (*F.p(ub, v), z), (*F.p(ub, vb), z), (*F.p(u, vb), z)]
            uvs = [(cu0 + (cu1 - cu0) * fa, cv0 + (cv1 - cv0) * ga), (cu0 + (cu1 - cu0) * fb, cv0 + (cv1 - cv0) * ga),
                   (cu0 + (cu1 - cu0) * fb, cv0 + (cv1 - cv0) * gb), (cu0 + (cu1 - cu0) * fa, cv0 + (cv1 - cv0) * gb)]
            _quad_uv(m, pts, uvs, (0.0, 0.0, 1.0))
            v = vb
            j += 1
        u = ub
        i += 1


def ceiling_finish(m, F, rect, z, mat="CT_Paper", cove=0.12, cove_mat="CT_Paper", band=None):
    """A painted ceiling under the slab at z (4 mm lower) over the axis rectangle of F, a cove moulding round it (a
    sloped strip from the wall up to the ceiling) and optionally a coloured band (mat) 0.25 m in from the walls."""
    u0, v0, u1, v1 = rect
    down = (0.0, 0.0, -1.0)
    W = lambda u, v, zz: (*F.p(u, v), zz)
    zc = z - 0.004
    _ft(m, mat, [W(u0, v0, zc), W(u1, v0, zc), W(u1, v1, zc), W(u0, v1, zc)], down)
    if band:
        b0, b1 = 0.3, 0.36
        for (a0, a1, c0, c1) in ((u0 + b0, u1 - b0, v0 + b0, v0 + b1), (u0 + b0, u1 - b0, v1 - b1, v1 - b0),
                                 (u0 + b0, u0 + b1, v0 + b1, v1 - b1), (u1 - b1, u1 - b0, v0 + b1, v1 - b1)):
            _ft(m, band, [W(a0, c0, zc - 0.003), W(a1, c0, zc - 0.003), W(a1, c1, zc - 0.003), W(a0, c1, zc - 0.003)], down)
    if cove:
        c = cove
        e = 0.006
        sides = (((u0 + e, v0 + e), (u1 - e, v0 + e), (0, 1)), ((u1 - e, v0 + e), (u1 - e, v1 - e), (-1, 0)),
                 ((u1 - e, v1 - e), (u0 + e, v1 - e), (0, -1)), ((u0 + e, v1 - e), (u0 + e, v0 + e), (1, 0)))
        for (pa, pb, nn) in sides:
            d = (pb[0] - pa[0], pb[1] - pa[1])
            L = math.hypot(*d)
            dd = (d[0] / L, d[1] / L)
            qa = (pa[0] + nn[0] * c + dd[0] * c, pa[1] + nn[1] * c + dd[1] * c)
            qb = (pb[0] + nn[0] * c - dd[0] * c, pb[1] + nn[1] * c - dd[1] * c)
            wn = (nn[0] * F.eu[0] + nn[1] * F.ev[0], nn[0] * F.eu[1] + nn[1] * F.ev[1], -1.0)
            _ft(m, cove_mat, [W(pa[0], pa[1], zc - c), W(pb[0], pb[1], zc - c), W(qb[0], qb[1], zc - 0.002), W(qa[0], qa[1], zc - 0.002)], wn)


def ceiling_rose(B, x, y, ceiling, r=0.24, mat="CT_Paper"):
    """[ceiling] A moulded plaster rose round a lamp's hook: stepped rings and a bead."""
    p = kit._P(B, x, y, ceiling, 0.0, "ceiling_rose")
    p.kind = "ceiling"
    p.lathe(mat, 0, 0, [(r, -0.004), (r * 0.98, -0.014), (r * 0.8, -0.02), (r * 0.72, -0.032), (r * 0.45, -0.036),
                        (r * 0.3, -0.05), (0.0, -0.055)], 12, top=False)
    return p.done()


def abazhur(B, x, y, ceiling, drop=1.05, mat="CT_PlasterRed", fringe="CT_ShipCream", r=0.36, light=False, lumens=420,
            colour="#FFC48A", radius=5.0, kind="public", rose=True):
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
        ceiling_rose(B, x, y, ceiling)
    if light:
        B.lamp((x, y, ceiling - drop + 0.12), lumens=lumens, colour=colour, kind=kind, radius=radius, fixture=False)
    return out


def cloth(B, x, y, z, yaw=0.0, w=0.9, d=0.9, drop=0.2, cell=None, mat="CT_TileWhite", lace=None, round_=False, solid=False):
    """[prop] A cloth over a table top at z: the top (an atlas pattern cell or a plain colour) and the sides hanging
    `drop` (a round table: a 12-sided skirt flaring a little). lace: a colour for a narrow hem band."""
    p = kit._P(B, x, y, z, yaw, "tablecloth")
    p.kind = "hung"
    t = 0.004
    if round_:
        n = 12
        rr = w / 2 + 0.01
        pts = [(rr * math.cos(2 * math.pi * k / n), rr * math.sin(2 * math.pi * k / n), t) for k in range(n)]
        if cell:
            cu0, cv0, cu1, cv1 = kit._uvrect(cell)
            cu, cv, ru, rv = (cu0 + cu1) / 2, (cv0 + cv1) / 2, (cu1 - cu0) / 2, (cv1 - cv0) / 2
            p.m.face(kit.ATLAS_SLOT, pts, [(cu + ru * q[0] / rr, cv + rv * q[1] / rr) for q in pts])
        else:
            p.face(mat, pts)
        p.lathe(mat, 0, 0, [(rr + drop * 0.25, t - drop), (rr, t)], n, top=False, a0=0.0)
        p.lathe(mat, 0, 0, [(rr - 0.004, t - 0.004), (rr + drop * 0.25 - 0.004, t - drop)], n, top=False, a0=0.0)
        if lace:
            p.lathe(lace, 0, 0, [(rr + drop * 0.25 + 0.003, t - drop), (rr + drop * 0.21 + 0.003, t - drop + 0.05)], n, top=False, a0=0.0)
        return p.done(top=t, footprint=(-rr, rr, -rr, rr))
    hw, hd = w / 2 + 0.01, d / 2 + 0.01
    if cell:
        p.card_top(cell, -hw, hw, -hd, hd, t)
    else:
        p.box(mat, -hw, hw, -hd, hd, 0.0, t, f="Z")
    for (a, b, nn) in (((-hw, -hd), (hw, -hd), (0, -1)), ((hw, -hd), (hw, hd), (1, 0)), ((hw, hd), (-hw, hd), (0, 1)),
                       ((-hw, hd), (-hw, -hd), (-1, 0))):
        fl = 0.03
        q = [(a[0], a[1], t), (b[0], b[1], t), (b[0] + nn[0] * fl, b[1] + nn[1] * fl, t - drop), (a[0] + nn[0] * fl, a[1] + nn[1] * fl, t - drop)]
        two_sided(p, mat, q[::-1] if nn in ((0, -1), (1, 0), (0, 1), (-1, 0)) else q)
        if lace:
            q2 = [(a[0] + nn[0] * (fl + 0.004), a[1] + nn[1] * (fl + 0.004), t - drop + 0.05),
                  (b[0] + nn[0] * (fl + 0.004), b[1] + nn[1] * (fl + 0.004), t - drop + 0.05),
                  (b[0] + nn[0] * (fl + 0.004), b[1] + nn[1] * (fl + 0.004), t - drop),
                  (a[0] + nn[0] * (fl + 0.004), a[1] + nn[1] * (fl + 0.004), t - drop)]
            _ft(p.m, lace, q2, (nn[0], nn[1], 0.0))
    return p.done(top=t, footprint=(-hw, hw, -hd, hd))


def _crockery(p, x0, x1, y, z, rnd, kinds=("plate", "plate", "cup", "jug", "plate", "cup", "bowl"), mats=("CT_TileWhite",
              "CT_TileWhite", "CT_PlasterBlue", "CT_ShipCream", "CT_PlasterRed")):
    """Good china along a shelf from x0 to x1 at depth y (the back of the shelf), on z: plates standing on edge against
    the back, cups, a jug, bowls."""
    x = x0 + 0.04
    while x < x1 - 0.1:
        k = rnd.choice(kinds)
        mat = rnd.choice(mats)
        if k == "plate":
            r = rnd.choice((0.1, 0.12, 0.13))
            if x + 2 * r > x1:
                break
            n = 10
            ring = [(x + r + r * math.cos(2 * math.pi * i / n), y - 0.03 - 0.01, z + r + r * math.sin(2 * math.pi * i / n)) for i in range(n)]
            _ft(p.m, mat, ring, (0, -1, 0.15))
            _ft(p.m, "CT_PlasterBlue" if mat == "CT_TileWhite" else "CT_Brass",
                [(q[0] * 0.0 + x + r + (q[0] - x - r) * 0.72, q[1] - 0.003, z + r + (q[2] - z - r) * 0.72) for q in ring], (0, -1, 0.15))
            x += 2 * r + 0.03
        elif k == "cup":
            p.lathe(mat, x + 0.05, y - 0.12, [(0.03, 0.0), (0.045, 0.07)], 6, top=False)
            p.lathe(mat, x + 0.05, y - 0.12, [(0.07, 0.0), (0.07, 0.006)], 6, top=True)
            x += 0.13
        elif k == "jug":
            p.lathe(mat, x + 0.07, y - 0.12, [(0.05, 0.0), (0.07, 0.07), (0.05, 0.16), (0.055, 0.2)], 8, top=False)
            x += 0.17
        else:
            p.lathe(mat, x + 0.08, y - 0.13, [(0.04, 0.0), (0.09, 0.06), (0.095, 0.07)], 8, top=False, bottom=True)
            x += 0.2


def sideboard(B, x, y, z=0.0, yaw=0.0, w=1.6, d=0.45, h=0.9, mat=WOOD, panel=WOODL, legs=True, seed=0, solid=True):
    """[wall] A sideboard («буфет», the lower half of a сервант): drawers over two-door cupboards, panels proud of the
    carcass, brass pulls, tapered legs. (x, y) = the middle of its back at the wall. Returns top for props."""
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


def china_cabinet(B, x, y, z=0.0, yaw=0.0, w=1.1, d=0.42, h=1.95, mat=WOOD, back="CT_ShipCream", seed=0, books=True, solid=True):
    """[wall] A сервант: a closed cupboard below (0.85), the glazed vitrine above with the good china on two shelves
    (the glass implied: open frame with glazing bars), a mirror-bright back (cream paint), a cornice; books on the
    lower vitrine shelf if `books`. (x, y) = the middle of its back at the wall."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "china_cabinet")
    p.kind = "wall"
    zl = 0.08
    p.box(mat, -w / 2, w / 2, -d, 0.0, 0.0, zl, f="xXyZ")
    p.box(mat, -w / 2 + 0.01, w / 2 - 0.01, -d + 0.01, 0.0, zl, 0.85, f="xXy")
    for s in (-1, 1):
        a0, a1 = (-w / 2 + 0.03, -0.012) if s < 0 else (0.012, w / 2 - 0.03)
        p.box(WOODL, a0, a1, -d + 0.003, -d + 0.01, zl + 0.04, 0.81, f="y")
        p.box(BRASS, (a1 - 0.06) if s < 0 else (a0 + 0.03), (a1 - 0.03) if s < 0 else (a0 + 0.06), -d - 0.006, -d + 0.003, 0.48, 0.6, f="yxX")
    p.bev(mat, -w / 2, w / 2, -d - 0.02, 0.0, 0.85, 0.88, 0.006)
    # the vitrine: sides, top, back, shelves
    dv = d - 0.06
    for s in (-1, 1):
        sx = s * (w / 2 - 0.015)
        p.box(mat, sx - 0.015, sx + 0.015, -dv, 0.0, 0.88, h - 0.07, f="xXy")
    p.box(back, -w / 2 + 0.03, w / 2 - 0.03, -0.012, -0.004, 0.88, h - 0.07, f="y")
    p.bev(mat, -w / 2 - 0.03, w / 2 + 0.03, -dv - 0.04, 0.0, h - 0.07, h, 0.02)
    shelves = (0.88, 1.24, 1.58)
    for zs in shelves[1:]:
        p.box("CT_Glass", -w / 2 + 0.03, w / 2 - 0.03, -dv + 0.01, -0.012, zs - 0.008, zs, f="yZz")
    # glazing bars: a frame and a cross bar per door
    fd = -dv - 0.005
    for sx in (-w / 2 + 0.03, -0.01, w / 2 - 0.05):
        p.box(mat, sx, sx + 0.02, fd - 0.02, fd, 0.88, h - 0.07, f="yxX")
    p.box(mat, -w / 2 + 0.03, w / 2 - 0.03, fd - 0.02, fd, h - 0.11, h - 0.07, f="yz")
    # the good china on the two upper shelves, books (or more china) below
    for k, zs in enumerate(shelves):
        if k == 0 and books:
            xb = -w / 2 + 0.06
            while xb < w / 2 - 0.1:
                bw = rnd.uniform(0.03, 0.05)
                bh = rnd.uniform(0.2, 0.28)
                p.box(rnd.choice(("CT_PlasterRed", "CT_Lacquer", "CT_PlasterGreen", "CT_Leather", "CT_PlasterBlue")),
                      xb, xb + bw, -0.24, -0.02, zs, zs + bh, f="xXyZ")
                p.card_front("spine_%02d" % rnd.randrange(40), xb + 0.002, xb + bw - 0.002, zs + 0.01, zs + bh - 0.01, -0.2405)
                xb += bw + 0.003
        else:
            _crockery(p, -w / 2 + 0.04, w / 2 - 0.04, -0.012, zs + 0.002, rnd)
    p.core(-w / 2 + 0.04, w / 2 - 0.04, -d + 0.04, -0.03, 0.1, 0.8)
    return p.done(solid=solid, top=h)


def net_wall(B, x, y, z=0.0, yaw=0.0, w=1.5, h=1.1, zt=2.2, mat="CT_PlasterGreen", floats="CT_PlasterRed", cell=0.16, seed=0,
             solid=False):
    """[wall] A fishing net hung on the wall to be mended: from a wooden pole at zt, the mesh (a diamond grid of green
    nylon cord, `cell` m a mesh) sagging in two swags, cork floats on the head rope, the lead line at the bottom, a torn
    patch left open and the mending needle stuck in beside it."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "net_wall")
    p.kind = "wall"
    p.rod(WOOD, (-w / 2 - 0.12, -0.06, zt), (w / 2 + 0.12, -0.06, zt), 0.045, 5)
    for s in (-1, 1):
        p.rod(STEEL, (s * (w / 2 + 0.05), 0.0, zt), (s * (w / 2 + 0.05), -0.08, zt), 0.015, 3)
    sag = lambda u: 0.14 * abs(math.sin(math.pi * (u + w / 2) / w * 2))
    top = lambda u: zt - 0.04 - sag(u) * 0.3
    bot = lambda u: zt - h + sag(u)
    depth = lambda f: -0.035 - 0.03 * math.sin(math.pi * f)
    hole = (rnd.uniform(-0.2, 0.2), 0.55)           # (u, f): the torn patch
    c = 0.009
    # diagonals: points on a lattice (i, j) -> u = (i - j) * cell / 2, f along the drop; segments between lattice nodes
    nrow = max(2, int(h / (cell * 0.7)))
    ncol = int(w / cell)
    for j in range(nrow):
        f0, f1 = j / nrow, (j + 1) / nrow
        for i in range(-1, ncol + 1):
            for s in (-1, 1):
                ua = -w / 2 + (i + (0.5 if j % 2 else 0.0)) * cell
                ub = ua + s * cell * 0.5
                if not (-w / 2 <= ua <= w / 2 and -w / 2 <= ub <= w / 2):
                    continue
                if abs((ua + ub) / 2 - hole[0]) < 0.14 and abs((f0 + f1) / 2 - hole[1]) < 0.1:
                    continue
                A = (ua, depth(f0), top(ua) - (top(ua) - bot(ua)) * f0)
                Bp = (ub, depth(f1), top(ub) - (top(ub) - bot(ub)) * f1)
                _ft(p.m, mat, [(A[0] - c, A[1], A[2]), (A[0] + c, A[1], A[2]), (Bp[0] + c, Bp[1], Bp[2]), (Bp[0] - c, Bp[1], Bp[2])],
                    (0, -1, 0))
    m = 12
    for i in range(m):
        u0_, u1_ = -w / 2 + w * i / m, -w / 2 + w * (i + 1) / m
        p.rod("CT_ShipCream", (u0_, -0.035, top(u0_)), (u1_, -0.035, top(u1_)), 0.016, 3)
        p.rod("CT_ConcreteDark", (u0_, -0.035, bot(u0_)), (u1_, -0.035, bot(u1_)), 0.022, 3)
    for i in range(7):
        u = -w / 2 + 0.1 + (w - 0.2) * i / 6
        p.lathe(floats, u, -0.05, [(0.0, top(u) - 0.05), (0.04, top(u) - 0.04), (0.04, top(u) + 0.02), (0.0, top(u) + 0.03)], 6, top=False)
    hu, hz = hole[0], top(hole[0]) - (top(hole[0]) - bot(hole[0])) * hole[1]
    p.rod(WOODL, (hu + 0.12, -0.07, hz - 0.1), (hu + 0.2, -0.07, hz + 0.12), 0.022, 3)
    p.rod("CT_ShipCream", (hu + 0.16, -0.07, hz + 0.0), (hu + 0.05, -0.06, hz - 0.02), 0.006, 3)
    return p.done(pin=(-w / 2 - 0.12, w / 2 + 0.12, -0.09, 0.0, zt - h, zt + 0.03))


def wall_cupboard(B, x, y, z=0.0, yaw=0.0, w=1.2, d=0.32, z0=1.45, h=0.65, mat="CT_TileWhite", knob="CT_Aluminium", doors=None,
                  solid=False):
    """[wall] A hanging kitchen cupboard (z0 its bottom over z): enamel-white doors with pulls, a plate shelf under it
    with plates standing (doors=n doors, default one per 0.4 m)."""
    p = kit._P(B, x, y, z, yaw, "wall_cupboard")
    p.kind = "wall"
    p.box(mat, -w / 2, w / 2, -d, 0.0, z0, z0 + h, f="xXyzZ")
    n = doors or max(1, int(round(w / 0.4)))
    dw = w / n
    for k in range(n):
        a = -w / 2 + k * dw
        p.box(mat, a + 0.008, a + dw - 0.008, -d - 0.012, -d, z0 + 0.01, z0 + h - 0.01, f="yxXzZ")
        kx = a + (dw - 0.06 if k % 2 == 0 else 0.06)
        p.box(knob, kx - 0.008, kx + 0.008, -d - 0.03, -d - 0.012, z0 + 0.05, z0 + 0.16, f="yxXZ")
    p.box(WOOD, -w / 2, w / 2, -0.2, 0.0, z0 - 0.3, z0 - 0.28, f="yZz")
    for k in range(int((w - 0.1) / 0.06)):
        u = -w / 2 + 0.08 + k * 0.06
        if 0.25 < (u + w / 2) % 0.7 < 0.4:
            continue
        pts = [(u, -0.1 + 0.09 * math.cos(2 * math.pi * i / 8), z0 - 0.19 + 0.09 * math.sin(2 * math.pi * i / 8)) for i in range(8)]
        _ft(p.m, ("CT_TileWhite", "CT_PlasterBlue", "CT_TileWhite")[k % 3], pts, (1, 0, 0))
        _ft(p.m, ("CT_TileWhite", "CT_PlasterBlue", "CT_TileWhite")[k % 3], [(q[0] - 0.004, q[1], q[2]) for q in pts], (-1, 0, 0))
    return p.done(pin=(-w / 2, w / 2, -d - 0.03, 0.0, z0 - 0.3, z0 + h))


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


def picture_light(B, x, y, z=0.0, yaw=0.0, zc=2.0, w=0.4, solid=False):
    """[wall] A brass picture light over a painting: a little arm and a trough shade, its opal lip glowing. Decor."""
    p = kit._P(B, x, y, z, yaw, "picture_light")
    p.kind = "wall"
    p.box(BRASS, -0.03, 0.03, -0.015, 0.0, zc - 0.04, zc + 0.04, f="yxXzZ")
    p.rod(BRASS, (0, -0.01, zc), (0, -0.14, zc + 0.06), 0.012, 4)
    p.hexa(BRASS, [(-w / 2, -0.2, zc + 0.03), (w / 2, -0.2, zc + 0.03), (w / 2, -0.1, zc + 0.03), (-w / 2, -0.1, zc + 0.03)],
           [(-w / 2, -0.21, zc + 0.09), (w / 2, -0.21, zc + 0.09), (w / 2, -0.1, zc + 0.08), (-w / 2, -0.1, zc + 0.08)])
    p.box("CT_Opal", -w / 2 + 0.01, w / 2 - 0.01, -0.195, -0.105, zc + 0.025, zc + 0.03, f="z")
    return p.done()


def sconce(B, x, y, z=0.0, yaw=0.0, zc=1.8, shade="CT_PlasterYellow", solid=False):
    """[wall] A wall bracket lamp with a fabric bell shade (decor: light=False everywhere)."""
    p = kit._P(B, x, y, z, yaw, "sconce")
    p.kind = "wall"
    p.lathe(BRASS, 0, -0.01, [(0.05, zc - 0.06), (0.05, zc + 0.06)], 6, top=False)
    p.rod(BRASS, (0, -0.02, zc), (0, -0.16, zc + 0.1), 0.014, 4)
    p.lathe(shade, 0, -0.17, [(0.11, zc + 0.08), (0.08, zc + 0.2), (0.05, zc + 0.25)], 8, top=False)
    p.lathe("CT_Opal", 0, -0.17, [(0.1, zc + 0.085), (0.0, zc + 0.09)], 8, top=False)
    return p.done()


def basket_floats(B, x, y, z=0.0, yaw=0.0, seed=0, solid=False):
    """[prop] A wicker basket of cork net floats and a ball of twine (a net-mender's floor basket)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "basket_floats")
    p.kind = "prop"
    p.lathe(WOODL, 0, 0, [(0.17, 0.0), (0.22, 0.24), (0.23, 0.26)], 8, top=False, bottom=True)
    p.lathe(WOOD, 0, 0, [(0.21, 0.22), (0.0, 0.225)], 8, top=False)
    for k in range(6):
        a = 2 * math.pi * k / 6 + rnd.uniform(-0.2, 0.2)
        cx, cy = 0.12 * math.cos(a), 0.12 * math.sin(a)
        p.lathe(rnd.choice(("CT_PlasterRed", "CT_PlasterYellow", "CT_Wood")), cx, cy,
                [(0.0, 0.2), (0.04, 0.22), (0.04, 0.27), (0.0, 0.29)], 6, top=False)
    p.lathe("CT_ShipCream", 0.02, -0.02, [(0.0, 0.22), (0.06, 0.25), (0.06, 0.3), (0.0, 0.33)], 6, top=False)
    return p.done(top=0.3)


# ------------------------------------------------------------------------------------------------ the seamstress's corner
def dress_form(B, x, y, z=0.0, yaw=0.0, cloth="CT_PlasterBlue", body="CT_ShipCream", solid=False):
    """A dressmaker's form on a tripod: the padded torso, a half-made dress pinned on it (bodice and a flared skirt
    to the knee, one side still open), a yellow tape measure round the neck. Faces -y."""
    p = kit._P(B, x, y, z, yaw, "dress_form")
    for k in range(3):
        a = math.pi / 2 + 2 * math.pi * k / 3
        p.rod(WOOD, (0.0, 0.0, 0.32), (0.26 * math.cos(a), 0.26 * math.sin(a), 0.0), 0.03, 4)
    p.rod(BRASS, (0.0, 0.0, 0.3), (0.0, 0.0, 0.75), 0.024, 6)
    p.lathe(body, 0, 0, [(0.0, 0.76), (0.13, 0.78), (0.17, 0.9), (0.14, 1.06), (0.16, 1.2), (0.17, 1.3), (0.12, 1.38), (0.05, 1.42)],
            8, top=True)
    p.lathe(WOOD, 0, 0, [(0.03, 1.42), (0.03, 1.5), (0.045, 1.52), (0.0, 1.53)], 6, top=False)
    p.lathe(cloth, 0, 0, [(0.33, 0.45), (0.26, 0.62), (0.19, 0.82), (0.15, 0.98), (0.172, 1.06), (0.178, 1.2), (0.18, 1.3),
                          (0.135, 1.37)], 10, top=False, a0=0.0)
    p.lathe(cloth, 0, 0, [(0.13, 1.37), (0.18, 1.3), (0.176, 1.2), (0.17, 1.06), (0.148, 0.98), (0.187, 0.82), (0.256, 0.62),
                          (0.326, 0.45)], 10, top=False, a0=0.0)
    p.rod("CT_PlasterYellow", (-0.06, -0.06, 1.4), (-0.11, -0.16, 1.05), 0.022, 3)
    p.rod("CT_PlasterYellow", (0.06, -0.06, 1.4), (0.1, -0.17, 0.95), 0.022, 3)
    return p.done(footprint=(-0.26, 0.26, -0.26, 0.26))


def spool_rack(B, x, y, z=0.0, yaw=0.0, zc=1.55, w=0.5, rows=4, seed=0, solid=False):
    """[wall] A wooden thread rack: rows of pegs with cotton reels of every colour, a pair of scissors on a nail."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "spool_rack")
    p.kind = "wall"
    hh = rows * 0.09 + 0.04
    p.bev(WOODL, -w / 2, w / 2, -0.02, 0.0, zc - hh / 2, zc + hh / 2, 0.005)
    cols = ("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterYellow", "CT_PlasterGreen", "CT_PlasterPink", "CT_Leather",
            "CT_TileWhite", "CT_ConcreteDark", "CT_Copper")
    n = int((w - 0.06) / 0.055)
    for r in range(rows):
        zz = zc - hh / 2 + 0.06 + r * 0.09
        for k in range(n):
            u = -w / 2 + 0.05 + k * 0.055
            p.cyl(rnd.choice(cols), u, -0.05, zz - 0.022, zz + 0.022, 0.019, 6)
            p.box(WOODL, u - 0.004, u + 0.004, -0.05, -0.02, zz + 0.022, zz + 0.03, f="yZz")
    p.rod(STEEL, (w / 2 + 0.06, -0.005, zc + 0.05), (w / 2 + 0.1, -0.005, zc - 0.12), 0.012, 3)
    p.rod(STEEL, (w / 2 + 0.06, -0.008, zc - 0.12), (w / 2 + 0.11, -0.008, zc + 0.05), 0.012, 3)
    return p.done()


def fabric_bolts(B, x, y, z=0.0, yaw=0.0, n=5, seed=0, solid=False):
    """[prop] Rolls of cloth standing on end in a wicker basket, leaning outward (cotton, chintz, wool)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "fabric_bolts")
    p.kind = "prop"
    p.lathe(WOODL, 0, 0, [(0.18, 0.0), (0.21, 0.32), (0.22, 0.34)], 8, top=False, bottom=True)
    cols = ("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterYellow", "CT_PlasterGreen", "CT_PlasterPink", "CT_Leather", "CT_ShipCream")
    for k in range(n):
        a = 2 * math.pi * k / n + rnd.uniform(-0.2, 0.2)
        bx, by = 0.09 * math.cos(a), 0.09 * math.sin(a)
        L = rnd.uniform(0.85, 1.15)
        tip = (bx + 0.18 * math.cos(a), by + 0.18 * math.sin(a), L)
        p.rod(cols[(k + seed) % len(cols)], (bx, by, 0.02), tip, rnd.uniform(0.07, 0.1), 6, caps=True)
    return p.done(footprint=(-0.22, 0.22, -0.22, 0.22))


def sewing_things(B, x, y, z, yaw=0.0, cloth="CT_PlasterPink", seed=0, solid=False):
    """[prop] What lies by a sewing machine: a length of cloth folded and running off the edge, a tomato pin cushion,
    the big scissors, a tape measure coiled, a cardboard pattern."""
    p = kit._P(B, x, y, z, yaw, "sewing_things")
    p.kind = "hung"
    p.box(cloth, -0.3, 0.1, -0.2, 0.15, 0.0, 0.02, f="xyYZ")
    p.hexa(cloth, [(0.1, -0.2, 0.0), (0.12, -0.2, 0.0), (0.12, 0.15, 0.0), (0.1, 0.15, 0.0)],
           [(0.1, -0.22, -0.32), (0.12, -0.22, -0.32), (0.12, 0.17, -0.34), (0.1, 0.17, -0.34)])
    p.lathe("CT_PlasterRed", -0.22, 0.25, [(0.0, 0.0), (0.045, 0.02), (0.04, 0.05), (0.0, 0.06)], 6, top=False)
    p.rod(STEEL, (-0.05, 0.22, 0.005), (0.12, 0.3, 0.005), 0.012, 3)
    p.rod(STEEL, (-0.05, 0.3, 0.005), (0.12, 0.22, 0.005), 0.012, 3)
    for s in (-1, 1):
        p.lathe("CT_ConcreteDark", -0.08, 0.26 + s * 0.035, [(0.02, 0.0), (0.025, 0.008), (0.0, 0.009)], 6, top=False)
    p.lathe("CT_PlasterYellow", 0.22, 0.25, [(0.05, 0.0), (0.05, 0.015), (0.0, 0.016)], 8, top=False)
    p.box("CT_Paper", -0.32, -0.08, -0.12, 0.12, 0.02, 0.024, f="Z")
    return p.done(footprint=(-0.32, 0.25, -0.22, 0.32))


def wall_hanging(B, x, y, z=0.0, yaw=0.0, cell="rug_1", w=1.3, h=1.8, zc=2.8, fringe="CT_PlasterYellow", solid=False):
    """[wall] A woven / embroidered wall hanging (a rug cell) on a wooden rod with tassels along the bottom."""
    p = kit._P(B, x, y, z, yaw, "wall_hanging")
    p.kind = "wall"
    z0, z1 = zc - h / 2, zc + h / 2
    p.rod(WOOD, (-w / 2 - 0.1, -0.05, z1 + 0.03), (w / 2 + 0.1, -0.05, z1 + 0.03), 0.04, 6)
    for s in (-1, 1):
        p.lathe(WOOD, s * (w / 2 + 0.12), -0.05, [(0.0, z1 - 0.01), (0.03, z1 + 0.03), (0.0, z1 + 0.07)], 5, top=False)
    p.card(cell, (-w / 2, -0.03, z0), (w / 2, -0.03, z0), (w / 2, -0.03, z1), (-w / 2, -0.03, z1))
    p.box("CT_PlasterRed", -w / 2, w / 2, -0.028, -0.01, z0, z1, f="xXZz")
    for k in range(9):
        u = -w / 2 + 0.06 + (w - 0.12) * k / 8
        _ft(p.m, fringe, [(u - 0.025, -0.032, z0), (u + 0.025, -0.032, z0), (u + 0.012, -0.032, z0 - 0.12), (u - 0.012, -0.032, z0 - 0.12)],
            (0, -1, 0))
    return p.done()
