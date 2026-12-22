"""Small private pieces of the food-and-shops interiors (saucer_pavilion, department_store, shell_market), on top of
interior_kit's piece builder (kit._P: same conventions: (x, y) = middle of the footprint on the floor z, yaw 0 faces -y;
props take z = the top of the surface they stand on). Cheap on purpose: every piece counts its triangles; none is
solid (decor, nobody needs a collision core for them) unless it says so.

    import _shopkit as sk
    sk.thermos(B, x, y, top, yaw)

Pieces: pendant_saucer, ceiling_dome, sputnik, hanging_pot, pot_plant (small sill pot), thermos, mug, cardigan
(draped over a chair back / stool), paper_bag, basket_stack, price_tag, display_steps, podium, hand_cart, shopping_trolley
(the granny's tartan bag on wheels), melon_pen, flower_buckets, folding_table, broom, pallet, crate_stack.
Flats (no kit item, straight into a mesh): annulus, floor_rect.
"""
import math
import random

import interior_kit as kit

STEEL, BRASS = "CT_Steel", "CT_Brass"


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


def _ring(r, z, segs, a0=0.0):
    return [(r * math.cos(a0 + 2 * math.pi * k / segs), r * math.sin(a0 + 2 * math.pi * k / segs), z) for k in range(segs)]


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


# ------------------------------------------------------------------------------------------------ lights (decor)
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


def ceiling_dome(B, x, y, ceiling, r=0.2, mat=BRASS):
    """[ceiling] A small opal dome on a brass ring flush on the ceiling (the fixture of a ceiling B.lamp)."""
    p = kit._P(B, x, y, ceiling, 0.0, "ceiling_dome")
    p.kind = "ceiling"
    p.lathe(mat, 0, 0, [(r + 0.03, 0.0), (r + 0.03, -0.025), (r, -0.03)], 8, top=False)
    p.lathe("CT_Opal", 0, 0, [(r, -0.03), (r * 0.8, -0.1), (r * 0.4, -0.15), (0.0, -0.16)], 8, top=False)
    return p.done()


def sputnik(B, x, y, ceiling, drop=1.4, arms=12, r=0.75, light=True, lumens=900, colour="#FFD8A8", radius=8.0, seed=3):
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
        el = math.asin(1 - 2 * t) * 0.75                   # spread round a sphere, flattened a little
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
    for k in range(7):                          # leaves and trailing fronds: little bent cards
        a = 2 * math.pi * k / 7 + rnd.uniform(-0.2, 0.2)
        ca, sa = math.cos(a), math.sin(a)
        L = rnd.uniform(0.22, 0.45)
        r0, r1 = 0.09, 0.2 + rnd.uniform(0, 0.05)
        z0 = zb + 0.17
        z1 = z0 - L if k % 2 else z0 + 0.12
        w = 0.05
        pts = [(r0 * ca - w * sa, r0 * sa + w * ca, z0), (r0 * ca + w * sa, r0 * sa - w * ca, z0),
               (r1 * ca, r1 * sa, z1)]
        two_sided(p, "CT_Leaf", pts)
    return p.done(pin=(-0.2, 0.2, -0.2, 0.2, zb - 0.45, 0.0))


# ------------------------------------------------------------------------------------------------ small props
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
    p.box(mat, -w / 2, w / 2, -t - 0.02, -0.02, -hang, 0.01)          # front fall
    p.box(mat, -w / 2, w / 2, 0.02, 0.02 + t, -hang * 0.8, 0.01)      # back fall
    p.box(mat, -w / 2, w / 2, -0.02 - t, 0.02 + t, 0.0, 0.025, f="xXyYZ")
    for s in (-1, 1):
        p.rod(mat, (s * (w / 2 - 0.04), -0.05, -0.02), (s * (w / 2 - 0.02), -0.08, -hang - 0.12), 0.05, 4)
    return p.done()


def paper_bag(B, x, y, z=0.0, yaw=0.0, h=0.28, w=0.24, d=0.14, mat="CT_Paper", fill=None, seed=0, solid=False):
    """[prop] A brown paper shop bag, the top rolled open, something showing (fill: a material, e.g. a loaf, greens)."""
    p = kit._P(B, x, y, z, yaw, "paper_bag")
    p.kind = "prop"
    p.box(mat, -w / 2, w / 2, -d / 2, d / 2, 0.0, h, f="xXyY")
    p.box(mat, -w / 2 - 0.004, w / 2 + 0.004, -d / 2 - 0.004, d / 2 + 0.004, h - 0.04, h, f="xXyY")
    if fill:
        p.box(fill, -w / 2 + 0.03, w / 2 - 0.05, -d / 2 + 0.02, d / 2 - 0.02, h - 0.05, h + 0.06, f="xXyYZ")
    else:
        p.box(mat, -w / 2 + 0.01, w / 2 - 0.01, -d / 2 + 0.01, d / 2 - 0.01, h - 0.06, h - 0.059, f="Z")
    return p.done()


def basket_stack(B, x, y, z=0.0, yaw=0.0, n=4, mat="CT_PlasterRed", solid=False):
    """A stack of wire shop baskets (red handles) on the floor by a till / the door: n nested baskets."""
    p = kit._P(B, x, y, z, yaw, "basket_stack")
    w, d, h = 0.44, 0.32, 0.22
    for k in range(n):
        z0 = k * 0.045
        p.loft(STEEL, [kit._ring_rect(-w / 2 + 0.03, w / 2 - 0.03, -d / 2 + 0.03, d / 2 - 0.03, z0),
                       kit._ring_rect(-w / 2, w / 2, -d / 2, d / 2, z0 + h)], top=False)
    zt = (n - 1) * 0.045 + h
    for s in (-1, 1):
        p.tube(mat, [(s * 0.1, -d / 2, zt), (s * 0.1, -d / 2 + 0.02, zt + 0.12), (s * 0.1, d / 2 - 0.02, zt + 0.12),
                     (s * 0.1, d / 2, zt)], 0.018, 3)
    return p.done()


def price_tag(B, x, y, z=0.0, yaw=0.0, cell="label_00", h=0.16, w=0.1, solid=False):
    """[prop] A price card on a wire stick stuck into the goods: an atlas label on a white card."""
    p = kit._P(B, x, y, z, yaw, "price_tag")
    p.kind = "prop"
    p.rod(STEEL, (0, 0, 0.0), (0, 0, h), 0.005, 3)
    p.box("CT_TileWhite", -w / 2, w / 2, -0.002, 0.0, h - 0.01, h + w * 0.6, f="yYxXZz")
    u0, v0, u1, v1 = kit._uvrect(cell)
    asp = (u1 - u0) / max(1e-6, v1 - v0)
    lw = w - 0.012
    lh = min(w * 0.6 - 0.012, lw / asp)
    zc = h - 0.01 + w * 0.3
    p.card_front(cell, -lw / 2, lw / 2, zc - lh / 2, zc + lh / 2, -0.003)
    return p.done()


def display_steps(B, x, y, z=0.0, yaw=0.0, w=1.4, d=0.9, mat="CT_WoodLight", trim="CT_PlasterRed", goods=None, seed=0,
                  solid=True):
    """A stepped promotion stand (three tiers rising to the back), goods in coloured boxes and tins on each tier, a price
    card on the front. goods: list of materials for the packets."""
    rnd = random.Random(seed)
    goods = goods or ["CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterBlue", "CT_TileWhite"]
    p = kit._P(B, x, y, z, yaw, "display_steps")
    tiers = ((-d / 2, -d / 6, 0.35), (-d / 6, d / 6, 0.6), (d / 6, d / 2, 0.85))
    for (v0, v1, h) in tiers:
        p.box(mat, -w / 2, w / 2, v0, v1, 0.0, h, f="xXyYZ")
        p.box(trim, -w / 2 - 0.005, w / 2 + 0.005, v0 - 0.005, v0, h - 0.06, h - 0.01, f="y")
        n = max(3, int(w / 0.19))
        for k in range(n):
            u = -w / 2 + (k + 0.5) * w / n
            m_ = goods[(k + int(h * 10)) % len(goods)]
            if (k + int(h * 10)) % 3 == 0:          # a tin
                p.cyl(m_, u, (v0 + v1) / 2, h, h + 0.14, 0.055, 6)
            else:                                   # a packet standing on end
                bw, bh = rnd.uniform(0.12, 0.16), rnd.uniform(0.18, 0.27)
                p.box(m_, u - bw / 2, u + bw / 2, (v0 + v1) / 2 - 0.05, (v0 + v1) / 2 + 0.05, h, h + bh, f="xXyYZ")
    p.core(-w / 2 + 0.05, w / 2 - 0.05, -d / 2 + 0.05, d / 2 - 0.05, 0.05, 0.3)
    return p.done(solid=solid, top=0.85)


def podium(B, x, y, z=0.0, yaw=0.0, r=0.9, h=0.15, mat="CT_PlasterGrey", rim="CT_Brass", solid=False):
    """A low round display podium (for mannequins)."""
    p = kit._P(B, x, y, z, yaw, "podium")
    p.cyl(mat, 0, 0, 0.0, h, r, 12, a0=0.0)
    p.cyl(rim, 0, 0, h - 0.03, h - 0.005, r + 0.006, 12, top=False, a0=0.0)
    return p.done(top=h)


def broom(B, x, y, z=0.0, yaw=0.0, solid=False):
    """A yard broom (birch twigs) leaning on a wall: (x, y) = its foot, the handle leaning back toward +y."""
    p = kit._P(B, x, y, z, yaw, "broom")
    p.kind = "prop"
    p.rod("CT_WoodLight", (0, -0.02, 0.25), (0, 0.22, 1.45), 0.03, 4)
    p.loft("CT_Wood", [kit._ring_rect(-0.13, 0.13, -0.08, 0.04, 0.0), kit._ring_rect(-0.05, 0.05, -0.04, 0.02, 0.3)],
           top=True)
    return p.done(footprint=(-0.13, 0.13, -0.08, 0.04))


def pallet(B, x, y, z=0.0, yaw=0.0, w=1.2, d=0.8, solid=False):
    """A wooden pallet: three runners and a deck."""
    p = kit._P(B, x, y, z, yaw, "pallet")
    for u in (-w / 2 + 0.05, 0.0, w / 2 - 0.05):
        p.box("CT_Wood", u - 0.05, u + 0.05, -d / 2, d / 2, 0.0, 0.1, f="xXyY")
    p.box("CT_WoodLight", -w / 2, w / 2, -d / 2, d / 2, 0.1, 0.13, f="xXyYZ")
    return p.done(top=0.13)


def crate_stack(B, x, y, z=0.0, yaw=0.0, n=3, w=0.55, d=0.38, h=0.28, mat="CT_WoodLight", seed=0, lid=False, solid=False):
    """Empty slatted crates stacked n high, each turned a little: cheap (open boxes with two slat gaps drawn as dark
    strips). lid=True: the top one is upturned (closed top at n * h - 0.01: a seat, a table for a radio). Returns top."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "crate_stack")
    for k in range(n):
        z0 = k * h
        da = math.radians(rnd.uniform(-6, 6))
        c, s = math.cos(da), math.sin(da)
        ox, oy = rnd.uniform(-0.03, 0.03), rnd.uniform(-0.03, 0.03)

        def r(u, v, zz):
            return (ox + u * c - v * s, oy + u * s + v * c, zz)
        bot = [r(-w / 2, -d / 2, z0), r(w / 2, -d / 2, z0), r(w / 2, d / 2, z0), r(-w / 2, d / 2, z0)]
        top = [(q[0], q[1], z0 + h - 0.01) for q in bot]
        p.hexa(mat, bot, top, f="xyXY")
        for zz in (0.09, 0.18):
            a, b = r(-w / 2 - 0.002, -d / 2 - 0.002, z0 + zz), r(w / 2 + 0.002, -d / 2 - 0.002, z0 + zz)
            p.face("CT_Wood", [a, b, (b[0], b[1], b[2] + 0.025), (a[0], a[1], a[2] + 0.025)])
        if k == n - 1:
            p.face("CT_Wood", [(q[0], q[1], z0 + (h - 0.01 if lid else 0.03)) for q in bot])
    p.kind = "floor"
    return p.done(top=n * h - 0.01 if lid else None)


def hand_cart(B, x, y, z=0.0, yaw=0.0, load="sacks", mats=None, seed=0, solid=False):
    """A two-wheeled porter's cart (the market's 'telezhka'): a flat steel bed, two handles toward +y, two spoked
    wheels; load sacks (potato sacks) | crates (two crates of produce) | cans (milk cans)."""
    rnd = random.Random(seed)
    mats = mats or ["CT_PlasterRed", "CT_PlasterGreen", "CT_PlasterYellow"]
    p = kit._P(B, x, y, z, yaw, "hand_cart")
    zb = 0.38
    p.box(STEEL, -0.35, 0.35, -0.45, 0.45, zb, zb + 0.04, f="xXyYZz")
    for s in (-1, 1):
        p.rod(STEEL, (s * 0.33, -0.45, zb + 0.02), (s * 0.33, 0.95, zb + 0.32), 0.03, 4)       # the shafts
        p.loft("CT_Rubber", [[(s * 0.4, -0.05 + 0.36 * math.cos(2 * math.pi * k / 10), 0.36 + 0.36 * math.sin(2 * math.pi * k / 10))
                              for k in range(10)],
                             [(s * 0.46, -0.05 + 0.36 * math.cos(2 * math.pi * k / 10), 0.36 + 0.36 * math.sin(2 * math.pi * k / 10))
                              for k in range(10)]], top=False)
        p.rod(STEEL, (s * 0.35, -0.05, 0.36), (s * 0.43, -0.05, 0.36), 0.04, 4)                # hub
    p.rod(STEEL, (-0.33, -0.45, zb + 0.02), (-0.33, -0.55, 0.0), 0.03, 4)                       # the foot
    p.rod(STEEL, (0.33, -0.45, zb + 0.02), (0.33, -0.55, 0.0), 0.03, 4)
    z0 = zb + 0.04
    if load == "crates":
        for k, v in enumerate((-0.2, 0.22)):
            p.box("CT_WoodLight", -0.3, 0.3, v - 0.2, v + 0.2, z0, z0 + 0.24, f="xXyY")
            p.box(mats[k % len(mats)], -0.28, 0.28, v - 0.18, v + 0.18, z0 + 0.04, z0 + 0.2, f="Z")
            for j in range(5):
                cx_, cy_ = rnd.uniform(-0.2, 0.2), v + rnd.uniform(-0.12, 0.12)
                p.lathe(mats[k % len(mats)], cx_, cy_, [(0.0, z0 + 0.17), (0.045, z0 + 0.21), (0.0, z0 + 0.25)], 5, top=False)
    elif load == "cans":
        for k, (u, v) in enumerate(((-0.17, -0.2), (0.17, -0.2), (0.0, 0.22))):
            p.lathe(STEEL, u, v, [(0.12, z0), (0.13, z0 + 0.42), (0.08, z0 + 0.5), (0.07, z0 + 0.56)], 8, top=False)
            p.lathe("CT_PlasterBlue", u, v, [(0.085, z0 + 0.56), (0.085, z0 + 0.6), (0.0, z0 + 0.61)], 8, top=False)
    else:
        for k, (u, v, a) in enumerate(((0.0, -0.18, 8), (0.0, 0.22, -6), (0.02, 0.02, 80))):
            zz = z0 + (0.0 if k < 2 else 0.24)
            ca, sa = math.cos(math.radians(a)), math.sin(math.radians(a))
            rings = []
            for (hw, hd, hz) in ((0.26, 0.16, 0.0), (0.3, 0.19, 0.08), (0.28, 0.17, 0.2), (0.18, 0.1, 0.26)):
                rings.append([(u + px * ca - py * sa, v + px * sa + py * ca, zz + hz)
                              for (px, py, _) in kit._ring_rect(-hw, hw, -hd, hd, 0.0, min(hw, hd) * 0.5)])
            p.loft(("CT_WoodLight", "CT_PlasterGrey", "CT_Paper")[k], rings, top=True)
    return p.done(footprint=(-0.48, 0.48, -0.6, 0.95))


def shopping_trolley(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed", solid=False):
    """The granny's shopping bag on wheels: a tall cloth bag (mat) on a tube frame with a handle and two small wheels,
    leaning back toward +y."""
    p = kit._P(B, x, y, z, yaw, "shopping_trolley")
    lean = 0.18
    p.loft(mat, [kit._ring_rect(-0.16, 0.16, -0.1, 0.1, 0.08, 0.04),
                 [(q[0], q[1] + lean * 0.5, q[2]) for q in kit._ring_rect(-0.17, 0.17, -0.11, 0.11, 0.4, 0.05)],
                 [(q[0], q[1] + lean * 0.75, q[2]) for q in kit._ring_rect(-0.15, 0.15, -0.09, 0.09, 0.62, 0.04)]],
           top=True)
    for s in (-1, 1):
        p.rod(STEEL, (s * 0.15, 0.12, 0.08), (s * 0.15, 0.12 + lean, 0.95), 0.016, 3)
        p.loft("CT_Rubber", [[(s * 0.17, 0.1 + 0.08 * math.cos(2 * math.pi * k / 6), 0.08 + 0.08 * math.sin(2 * math.pi * k / 6))
                              for k in range(6)],
                             [(s * 0.21, 0.1 + 0.08 * math.cos(2 * math.pi * k / 6), 0.08 + 0.08 * math.sin(2 * math.pi * k / 6))
                              for k in range(6)]], top=False)
    p.rod(STEEL, (-0.15, 0.12 + lean, 0.95), (0.15, 0.12 + lean, 0.95), 0.025, 4)
    return p.done(footprint=(-0.21, 0.21, -0.12, 0.32))


def folding_table(B, x, y, z=0.0, yaw=0.0, w=0.9, d=0.55, h=0.72, top="CT_WoodLight", cloth=None, solid=False):
    """A light folding table (a street seller's): crossed steel legs, a thin top, optionally an oilcloth over it.
    Returns top."""
    p = kit._P(B, x, y, z, yaw, "folding_table")
    for s in (-1, 1):
        u = s * (w / 2 - 0.08)
        p.rod(STEEL, (u, -d / 2 + 0.05, 0.0), (u, d / 2 - 0.05, h - 0.03), 0.022, 4)
        p.rod(STEEL, (u, d / 2 - 0.05, 0.0), (u, -d / 2 + 0.05, h - 0.03), 0.022, 4)
    p.box(top, -w / 2, w / 2, -d / 2, d / 2, h - 0.03, h, f="xXyYZz")
    if cloth:
        p.box(cloth, -w / 2 - 0.01, w / 2 + 0.01, -d / 2 - 0.01, d / 2 + 0.01, h - 0.12, h + 0.004, f="xXyYZ")
    return p.done(top=h + (0.004 if cloth else 0.0))


def melon_pen(B, x, y, z=0.0, yaw=0.0, w=2.2, d=1.4, seed=0, solid=True):
    """The summer watermelon cage: a steel mesh pen over a plank bin (boards to 0.35 m, a straw bed on top), heaped with
    striped melons (dark and light green), two on the floor before it. solid: a core hidden inside the plank bin."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "melon_pen")
    zb = 0.35
    p.box("CT_Wood", -w / 2, w / 2, -d / 2, d / 2, 0.0, zb, f="xXyY")
    for zz in (0.11, 0.23):
        p.box("CT_WoodLight", -w / 2 - 0.004, w / 2 + 0.004, -d / 2 - 0.004, d / 2 + 0.004, zz, zz + 0.012, f="xXyY")
    p.box("CT_WoodLight", -w / 2 + 0.005, w / 2 - 0.005, -d / 2 + 0.005, d / 2 - 0.005, zb - 0.01, zb, f="Z")
    hh = 1.05
    for u in (-w / 2, -w / 6, w / 6, w / 2):
        for v in (-d / 2, d / 2):
            p.box(STEEL, u - 0.02, u + 0.02, v - 0.02, v + 0.02, 0.0, hh, f="xXyY")
    for zz in (zb + 0.02, hh - 0.03):
        for (a, b) in (((-w / 2, -d / 2), (w / 2, -d / 2)), ((-w / 2, d / 2), (w / 2, d / 2)),
                       ((-w / 2, -d / 2), (-w / 2, d / 2)), ((w / 2, -d / 2), (w / 2, d / 2))):
            p.rod(STEEL, (a[0], a[1], zz), (b[0], b[1], zz), 0.02, 3)
    for k in range(9):                                       # the mesh: thin vertical wires on the long sides
        u = -w / 2 + (k + 1) * w / 10
        for v in (-d / 2, d / 2):
            p.rod(STEEL, (u, v, zb), (u, v, hh - 0.03), 0.008, 3)

    def melon(cx, cy, cz, r):
        mat = "CT_PlasterGreen" if rnd.random() < 0.55 else "CT_Leaf"
        prof = [(0.0, cz - r * 0.85), (r * 0.9, cz - r * 0.35), (r * 0.9, cz + r * 0.35), (0.0, cz + r * 0.85)]
        p.lathe(mat, cx, cy, prof, 6, top=False, a0=rnd.uniform(0, 1))
    for layer, (zz, n) in enumerate(((zb, 8), (zb + 0.2, 5), (zb + 0.38, 2))):
        for k in range(n):
            r = rnd.uniform(0.13, 0.17)
            cx = -w / 2 + 0.25 + layer * 0.2 + (w - 0.5 - layer * 0.4) * (k + rnd.uniform(0.2, 0.8)) / n
            cy = rnd.uniform(-d / 2 + 0.25 + layer * 0.1, d / 2 - 0.25 - layer * 0.1)
            melon(cx, cy, zz + r * 0.8, r)
    for (u, v) in ((-0.6, -d / 2 - 0.25), (0.15, -d / 2 - 0.3)):
        melon(u, v, 0.14, 0.16)
    p.core(-w / 2 + 0.03, w / 2 - 0.03, -d / 2 + 0.03, d / 2 - 0.03, 0.05, zb - 0.03)
    return p.done(solid=solid, top=zb, footprint=(-w / 2, w / 2, -d / 2, d / 2))


def flower_buckets(B, x, y, z=0.0, yaw=0.0, n=4, seed=0, solid=False):
    """A flower seller's row of zinc buckets on the floor, each with a bunch (stems, heads in a colour)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "flower_buckets")
    cols = ["CT_PlasterRed", "CT_PlasterPink", "CT_PlasterYellow", "CT_TileWhite", "CT_PlasterBlue"]
    for k in range(n):
        u = (k - (n - 1) / 2) * 0.34
        p.lathe("CT_Aluminium", u, 0, [(0.1, 0.0), (0.14, 0.3), (0.145, 0.31)], 7, top=False, bottom=True)
        p.lathe("CT_Leaf", u, 0, [(0.12, 0.28), (0.15, 0.45), (0.09, 0.55)], 6, top=False)
        col = cols[(k + seed) % len(cols)]
        for j in range(6):
            a = 2 * math.pi * j / 6 + rnd.uniform(-0.3, 0.3)
            rr = rnd.uniform(0.04, 0.1)
            p.lathe(col, u + rr * math.cos(a), rr * math.sin(a), [(0.0, 0.53), (0.045, 0.58), (0.0, 0.62)], 4,
                    top=False, a0=rnd.uniform(0, 1))
    return p.done(footprint=(-n * 0.17, n * 0.17, -0.15, 0.15))


def mannequin(B, x, y, z=0.0, yaw=0.0, outfit="dress", mat="CT_PlasterRed", mat2="CT_PlasterGrey", skin="CT_TileWhite",
              hat=None, pose=0.0, solid=False):
    """A shop-window dummy dressed: outfit dress (a flared frock) | suit (jacket over trousers) | coat (a long coat with a
    belt); a smooth white head and hands, a round steel base. pose: arm swing (-1..1). ~170 tris."""
    p = kit._P(B, x, y, z, yaw, "mannequin")
    p.cyl(STEEL, 0, 0, 0.0, 0.025, 0.2, 8, a0=0.0)
    p.cyl(STEEL, 0, 0.0, 0.025, 0.55, 0.012, 3)
    if outfit == "dress":
        p.lathe(mat, 0, 0, [(0.26, 0.42), (0.19, 0.8), (0.12, 1.02), (0.15, 1.2), (0.17, 1.33), (0.07, 1.42)], 8, top=True,
                bottom=True)
        for s in (-1, 1):
            p.lathe(skin, s * 0.07, 0, [(0.035, 0.03), (0.04, 0.42)], 4, top=False)
    else:
        for s in (-1, 1):                          # trouser legs / coat-tails under the coat
            p.lathe(mat2, s * 0.08, 0, [(0.05, 0.03), (0.065, 0.55), (0.085, 0.82)], 5, top=False)
        L = 0.62 if outfit == "suit" else 0.28
        p.lathe(mat, 0, 0, [(0.2 if outfit == "coat" else 0.16, L), (0.15, 1.02), (0.16, 1.2), (0.18, 1.33), (0.07, 1.44)],
                8, top=True, bottom=True)
        if outfit == "coat":
            p.lathe(mat2, 0, 0, [(0.153, 0.98), (0.153, 1.03)], 8, top=False)            # the belt
    p.lathe(skin, 0, 0, [(0.04, 1.42), (0.04, 1.5)], 5, top=False)
    p.lathe(skin, 0, 0, [(0.0, 1.5), (0.06, 1.53), (0.075, 1.6), (0.065, 1.67), (0.0, 1.7)], 6, top=False)
    if hat:
        p.lathe(hat, 0, 0, [(0.13, 1.64), (0.13, 1.655), (0.075, 1.66), (0.07, 1.73), (0.0, 1.74)], 6, top=False)
    for s in (-1, 1):                              # arms in the sleeves, a white hand each
        sw = 0.12 * pose * s
        a, b = (s * 0.19, 0.0, 1.3), (s * 0.22, -sw, 0.86)
        p.rod(mat, a, b, 0.07, 4)
        p.rod(skin, b, (b[0], b[1] - 0.01, b[2] - 0.1), 0.04, 4)
    return p.done(footprint=(-0.2, 0.2, -0.2, 0.2))


def open_box(B, x, y, z=0.0, yaw=0.0, w=0.4, d=0.3, h=0.26, goods=("CT_PlasterRed", "CT_TileWhite"), seed=0,
             solid=False):
    """[prop] A carton being unpacked: open top with the four flaps folded out, packets showing inside, one taken out
    lying beside it."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "open_box")
    p.kind = "prop"
    p.box("CT_PlasterYellow", -w / 2, w / 2, -d / 2, d / 2, 0.0, h, f="xXyYz")
    p.box("CT_PlasterYellow", -w / 2 + 0.005, w / 2 - 0.005, -d / 2 + 0.005, d / 2 - 0.005, 0.005, h - 0.002, f="xXyY")
    for (bl, br, ou) in ((((-w / 2, -d / 2), (w / 2, -d / 2)), None, (0, -1)), (((w / 2, d / 2), (-w / 2, d / 2)), None, (0, 1)),
                         (((w / 2, -d / 2), (w / 2, d / 2)), None, (1, 0)), (((-w / 2, d / 2), (-w / 2, -d / 2)), None, (-1, 0))):
        (a, b) = bl
        L = 0.12
        p.face("CT_PlasterYellow", [(a[0], a[1], h), (b[0], b[1], h), (b[0] + ou[0] * L, b[1] + ou[1] * L, h + 0.06),
                                    (a[0] + ou[0] * L, a[1] + ou[1] * L, h + 0.06)])
        p.face("CT_PlasterYellow", [(a[0] + ou[0] * L, a[1] + ou[1] * L, h + 0.06), (b[0] + ou[0] * L, b[1] + ou[1] * L, h + 0.06),
                                    (b[0], b[1], h), (a[0], a[1], h)])
    for k in range(3):
        u = -w / 2 + 0.07 + k * (w - 0.14) / 2
        p.box(goods[k % len(goods)], u - 0.05, u + 0.05, -0.08, 0.08, h - 0.12, h + 0.04, f="xXyYZ")
    g = goods[0]
    p.box(g, w / 2 + 0.06, w / 2 + 0.22, -0.05, 0.05, 0.0, 0.1, f="xXyYZ")
    return p.done(footprint=(-w / 2, w / 2 + 0.22, -d / 2, d / 2))


def column_display(B, x, y, z=0.0, rc=0.3, r=0.85, goods=None, seed=0, solid=False):
    """A round two-tier display built round a column (radius rc): a plinth ring, a lower ring shelf and an upper one,
    packets and tins standing round both. The column passes through the middle (nothing is drawn inside rc)."""
    rnd = random.Random(seed)
    goods = goods or ["CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterBlue", "CT_TileWhite"]
    p = kit._P(B, x, y, z, 0.0, "column_display")
    p.kind = "column"           # built round a column on purpose: not a free floor piece for the wall / overlap audits
    segs = 12

    def ring_band(r0, r1, z0, z1, mat, top_mat):
        outer = _ring(r1, 0.0, segs)
        for k in range(segs):
            a, b = outer[k], outer[(k + 1) % segs]
            p.face(mat, [(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)])
            ia, ib = (a[0] * r0 / r1, a[1] * r0 / r1), (b[0] * r0 / r1, b[1] * r0 / r1)
            p.face(top_mat, [(a[0], a[1], z1), (b[0], b[1], z1), (ib[0], ib[1], z1), (ia[0], ia[1], z1)])
    ring_band(rc + 0.01, r, 0.0, 0.1, "CT_ConcreteDark", "CT_WoodLight")
    ring_band(rc + 0.01, r - 0.02, 0.1, 0.55, "CT_WoodLight", "CT_WoodLight")
    ring_band(rc + 0.01, r - 0.3, 0.55, 1.0, "CT_Wood", "CT_WoodLight")
    for (rr, zz, n) in ((r - 0.17, 0.55, 10), (r - 0.4, 1.0, 7)):
        for k in range(n):
            a = 2 * math.pi * (k + 0.5) / n + rnd.uniform(-0.08, 0.08)
            cx, cy = rr * math.cos(a), rr * math.sin(a)
            m_ = goods[(k + n) % len(goods)]
            if k % 3 == 0:
                p.lathe(m_, cx, cy, [(0.045, zz), (0.045, zz + 0.12)], 6, top=True)
            else:
                bw, bh = rnd.uniform(0.08, 0.12), rnd.uniform(0.13, 0.2)
                ca, sa = math.cos(a + math.pi / 2), math.sin(a + math.pi / 2)
                bot = [(cx + ca * u - sa * v, cy + sa * u + ca * v, zz) for u, v in ((-bw / 2, -0.03), (bw / 2, -0.03), (bw / 2, 0.03),
                                                                                    (-bw / 2, 0.03))]
                p.hexa(m_, bot, [(q[0], q[1], zz + bh) for q in bot], f="xyXYZ")
    return p.done(top=1.0)


def produce_crate(B, x, y, z=0.0, yaw=0.0, w=0.55, d=0.38, h=0.26, fill="CT_PlasterRed", seed=0, solid=False):
    """A slatted crate heaped with produce (a lumpy mound and a few loose ones on top): ~60 tris, a quarter of
    kit.crate, for the piles on a market floor."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "produce_crate")
    p.box("CT_WoodLight", -w / 2, w / 2, -d / 2, d / 2, 0.0, h, f="xXyY")
    for zz in (0.08, 0.17):
        p.box("CT_Wood", -w / 2 - 0.003, w / 2 + 0.003, -d / 2 - 0.003, d / 2 + 0.003, zz, zz + 0.022, f="xXyY")
    rings = [kit._ring_rect(-w / 2 + 0.01, w / 2 - 0.01, -d / 2 + 0.01, d / 2 - 0.01, h - 0.04, 0.03),
             kit._ring_rect(-w / 2 + 0.07, w / 2 - 0.07, -d / 2 + 0.06, d / 2 - 0.06, h + 0.05, 0.05)]
    p.loft(fill, rings, top=True)
    for k in range(3):
        u, v = rnd.uniform(-w / 2 + 0.12, w / 2 - 0.12), rnd.uniform(-d / 2 + 0.1, d / 2 - 0.1)
        p.lathe(fill, u, v, [(0.0, h + 0.03), (0.045, h + 0.07), (0.0, h + 0.11)], 5, top=False, a0=rnd.uniform(0, 1))
    return p.done(top=h + 0.05)


def ad_column(B, x, y, z=0.0, rc=0.3, r=0.45, h=2.5, cells=("cinema_0", "poster_cons_0", "cinema_1", "poster_sun_1"),
              mat="CT_PlasterGreen", solid=False):
    """An advertising drum built round a column (the town's 'tumba'): an octagonal casing r with a cornice and a
    little cap, four bills round it (each atlas cell over two facets at its own aspect). rc: the column inside."""
    p = kit._P(B, x, y, z, 0.0, "ad_column")
    p.kind = "column"           # built round a column on purpose (see column_display)
    segs = 8
    a0 = math.pi / 8
    ring = [(r * math.cos(a0 + 2 * math.pi * k / segs), r * math.sin(a0 + 2 * math.pi * k / segs)) for k in range(segs)]
    for k in range(segs):
        a, b = ring[k], ring[(k + 1) % segs]
        p.face(mat, [(a[0], a[1], 0.0), (b[0], b[1], 0.0), (b[0], b[1], h), (a[0], a[1], h)])
    p.lathe("CT_ConcreteDark", 0, 0, [(r + 0.005, 0.0), (r + 0.005, 0.18)], segs, top=False, a0=a0)
    p.lathe(mat, 0, 0, [(r + 0.06, h), (r + 0.06, h + 0.1), (rc + 0.02, h + 0.16)], segs, top=False, a0=a0)
    fw = 2 * r * math.sin(math.pi / segs)                  # facet width
    for j, cname in enumerate(cells[:4]):
        u0, v0, u1, v1 = kit._uvrect(cname)
        asp = (u1 - u0) / max(1e-6, v1 - v0)
        ph = min(1.15, 2 * fw / asp)
        z0 = 1.05
        for half in range(2):
            k = 2 * j + half
            a, b = ring[k], ring[(k + 1) % segs]
            p.card(cname, (a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z0 + ph), (a[0], a[1], z0 + ph),
                   rect=(half / 2.0, 0.0, (half + 1) / 2.0, 1.0))
    return p.done(footprint=(-r, r, -r, r))


def clock_only(B, x, y, z=0.0, yaw=0.0, **kw):
    """kit.wall_clock as decor only: the kit gives every wall clock a readable thing (kit_clock_<n>); a clock added in a
    looks-only pass drops it, so no new thing (and no data regeneration) comes with it."""
    n0 = len(B.things)
    r = kit.wall_clock(B, x, y, z, yaw, **kw)
    del B.things[n0:]
    return r


def puddle(m, x, y, z, r=0.4, seed=0, mat="CT_Wet"):
    """A wet patch on the floor (melt water under the ice, a spilt bucket): an irregular flat 10-gon 2 mm over z,
    straight into mesh m (no kit item)."""
    rnd = random.Random(seed)
    pts = []
    for k in range(10):
        a = 2 * math.pi * k / 10
        rr = r * rnd.uniform(0.6, 1.1)
        pts.append((x + rr * math.cos(a) * 1.3, y + rr * math.sin(a), z + 0.002))
    m.face(mat, pts)


def strip_light(B, x, y, ceiling, yaw=0.0, L=1.3, w=0.24):
    """[ceiling] A surface-mounted fluorescent fitting: a white steel tray with an opal diffuser (the fixture of a
    ceiling B.lamp in a shop hall; the light itself is the caller's B.lamp(fixture=False))."""
    p = kit._P(B, x, y, ceiling, yaw, "strip_light")
    p.kind = "ceiling"
    p.box("CT_SteelWhite", -L / 2, L / 2, -w / 2, w / 2, -0.07, -0.002, f="xXyYz")
    p.box("CT_Opal", -L / 2 + 0.03, L / 2 - 0.03, -w / 2 + 0.03, w / 2 - 0.03, -0.075, -0.07, f="z")
    return p.done()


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
