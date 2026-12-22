"""Small private pieces of the promenade's shop units and kiosks (promenade_unit, bus_stop_kiosk): the window dressing a
passer-by sees from the promenade, and the trade's own clutter. On top of interior_kit's piece builder (kit._P: (x, y) =
the middle of the footprint on the floor z, yaw 0 faces -y = the street; props take z = the top of the surface they
stand on). Cheap on purpose: 32 units stand along the seawall, every triangle counts 32 times; nothing here is solid.

    import _promkit as pk
    pk.valance(B, -4.0, 2.0, 0.46, cell="fabric_1")

Window: valance (a gathered pelmet across the shop window, an atlas fabric), riser (a two-step display plinth with a
fabric skirt), window_card (a card standing on the sill, its face to the street), card_line (postcards / photos pegged
on a string across the window), fish_string (dried vobla on a string), bublik_string, parasol (a striped beach umbrella).
Goods: cake_stand, loaf_basket, karavai, beer_mug, wig_head, model_boat, matryoshka, shell_heap, tag (a repair tag on a
string), slate (a chalk slate on a little easel), portrait_easel, dumpling_tray, sour_cream_jar.
Trade clutter: towel_stack, towel_rail (a towel over a rail or a chair back), apron (on a hook), cape (a barber's cape
over a chair back), hood_dryer (the salon's hair dryer on its stand), hair_clippings, mug_rail (mugs hung on hooks),
tablecloth (a cloth over a table), floor_tiles (an atlas tile floor over a part of the room's floor).
"""
import math

import interior_kit as kit

STEEL, ALU, BRASS, LAQ, WOOD, WOODL = "CT_Steel", "CT_Aluminium", "CT_Brass", "CT_Lacquer", "CT_Wood", "CT_WoodLight"


def two_sided(p, mat, pts, gap=0.003):
    """A thin card seen from both sides: the face and its reverse 3 mm behind it (two coincident faces with opposite
    normals render black)."""
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    ln = math.sqrt(n[0] ** 2 + n[1] ** 2 + n[2] ** 2) or 1.0
    off = (n[0] / ln * gap, n[1] / ln * gap, n[2] / ln * gap)
    p.face(mat, list(pts))
    p.face(mat, [(q[0] - off[0], q[1] - off[1], q[2] - off[2]) for q in pts][::-1])


def _sub(rect_w, k, n_across):
    a = (k % n_across) * rect_w
    return a, a + rect_w


# ------------------------------------------------------------------------------------------------ the window
def valance(B, x0, x1, y, ztop=2.66, drop=0.3, cell="fabric_1", pleat=0.3, scale=0.6, rod=BRASS):
    """[hung] A gathered pelmet across the top of a shop window: pleats zig-zagging 3 cm in and out, the fabric's
    pattern on both sides (one atlas cell = `scale` m of cloth, never stretched), a brass rod over it."""
    p = kit._P(B, (x0 + x1) / 2, y, 0.0, 0.0, "valance")
    p.kind = "hung"
    w = x1 - x0
    n = max(2, int(round(w / pleat)))
    pw = w / n
    fw, fh = pw / scale, min(1.0, drop / scale)
    across = max(1, int(1.0 / fw))
    z0 = ztop - drop
    for k in range(n):
        ua, ub = -w / 2 + k * pw, -w / 2 + (k + 1) * pw
        va, vb = (0.0, -0.035) if k % 2 == 0 else (-0.035, 0.0)
        a, b = _sub(fw, k, across)
        rect = (a, 1.0 - fh, b, 1.0)
        p.card(cell, (ua, va, z0), (ub, vb, z0), (ub, vb, ztop), (ua, va, ztop), rect=rect)            # to the street
        p.card(cell, (ub, vb + 0.003, z0), (ua, va + 0.003, z0), (ua, va + 0.003, ztop), (ub, vb + 0.003, ztop),
               rect=rect)                                                                             # into the room
    p.rod(rod, (-w / 2 - 0.06, -0.017, ztop + 0.012), (w / 2 + 0.06, -0.017, ztop + 0.012), 0.022, 4)
    return p.done()


def riser(B, x, y, z=0.0, yaw=0.0, w=1.6, d=0.5, h0=0.55, h1=0.78, mat="CT_WoodLight", skirt="fabric_5", scale=0.6):
    """A two-step window display plinth: the low step in front, the high one behind, a fabric skirt on the front.
    Returns tops: low (the front step's top, at local v -d/4) and high (v +d/4)."""
    p = kit._P(B, x, y, z, yaw, "riser")
    p.box(mat, -w / 2, w / 2, -d / 2, 0.0, 0.0, h0, f="xXyZ")
    p.box(mat, -w / 2, w / 2, 0.0, d / 2, 0.0, h1, f="xXyYZ")
    if skirt:
        k = min(1.0, (h0 - 0.03) / scale)
        fw = min(1.0, w / scale)
        n = max(1, int(math.ceil(w / scale)))
        for i in range(n):
            ua = -w / 2 + i * w / n
            ub = ua + w / n
            p.card(skirt, (ua, -d / 2 - 0.004, 0.02), (ub, -d / 2 - 0.004, 0.02), (ub, -d / 2 - 0.004, h0 - 0.01),
                   (ua, -d / 2 - 0.004, h0 - 0.01), rect=(0.0, 0.0, min(1.0, (w / n) / scale), k))
    out = p.done(top=h1)
    out["low"] = p.w(0.0, -d / 4, h0)
    out["high"] = p.w(0.0, d / 4, h1)
    out["frame"] = p
    return out


def window_card(B, x, y, z=0.0, yaw=0.0, cell="price_1", h=0.32, lean=12.0, back="CT_Paper"):
    """[prop] A card standing on the sill, leaning back on a little prop, its face (an atlas cell, own aspect) to yaw."""
    u0, v0, u1, v1 = kit._uvrect(cell)
    asp = (u1 - u0) / max(1e-6, v1 - v0)
    w = h * asp
    p = kit._P(B, x, y, z, yaw, "window_card")
    p.kind = "prop"
    t = math.tan(math.radians(lean)) * h
    p.card(cell, (-w / 2, 0.0, 0.0), (w / 2, 0.0, 0.0), (w / 2, t, h), (-w / 2, t, h))
    p.face(back, [(w / 2, 0.004, 0.0), (-w / 2, 0.004, 0.0), (-w / 2, t + 0.004, h), (w / 2, t + 0.004, h)])
    p.rod(WOOD, (0.0, 0.01, 0.0), (0.0, t * 0.6, h * 0.6), 0.012, 3)
    return p.done(footprint=(-w / 2, w / 2, -0.01, t + 0.01))


def card_line(B, x0, x1, y, z, cells, sag=0.06, h=0.14, back="CT_Paper", peg="CT_WoodLight"):
    """[hung] A string across the window with cards (postcards, photos) pegged on it facing the street (-y), the
    backs plain paper."""
    p = kit._P(B, (x0 + x1) / 2, y, 0.0, 0.0, "card_line")
    p.kind = "hung"
    w = x1 - x0
    zs = lambda u: z - sag * (1.0 - (2.0 * u / w) ** 2)
    pts = [(-w / 2 + w * t / 4, 0.0, zs(-w / 2 + w * t / 4)) for t in range(5)]
    p.tube(WOODL, pts, 0.006, 3)
    n = len(cells)
    for k, cn in enumerate(cells):
        u = -w / 2 + (k + 0.5) * w / n
        zt = zs(u) - 0.01
        a0, b0, a1, b1 = kit._uvrect(cn)
        asp = (a1 - a0) / max(1e-6, b1 - b0)
        cw = h * asp
        tilt = (k % 3 - 1) * 0.012
        p.card(cn, (u - cw / 2, -0.004, zt - h + tilt), (u + cw / 2, -0.004, zt - h - tilt), (u + cw / 2, -0.004, zt),
               (u - cw / 2, -0.004, zt))
        p.face(back, [(u + cw / 2, 0.0, zt - h - tilt), (u - cw / 2, 0.0, zt - h + tilt), (u - cw / 2, 0.0, zt),
                      (u + cw / 2, 0.0, zt)])
        p.box(peg, u - 0.006, u + 0.006, -0.012, 0.008, zt - 0.03, zt + 0.015, f="xXyYZ")
    return p.done()


def _flat_fish(p, mat, u, zt, L=0.24, wd=0.07, t=0.018, v=0.0):
    """A dried fish hanging head down from (u, v, zt): a flat six-sided body and a tail on top."""
    ring = lambda dv: [(u, v + dv, zt - 0.05), (u + wd / 2, v + dv, zt - 0.05 - L * 0.3), (u + wd * 0.4, v + dv, zt - 0.05 - L * 0.75),
                       (u, v + dv, zt - 0.05 - L), (u - wd * 0.4, v + dv, zt - 0.05 - L * 0.75), (u - wd / 2, v + dv, zt - 0.05 - L * 0.3)]
    a, b = ring(-t / 2), ring(t / 2)
    for i in range(6):
        j = (i + 1) % 6
        p.face(mat, [a[i], a[j], b[j], b[i]][::-1])
    p.face(mat, a)
    p.face(mat, b[::-1])
    p.face(mat, [(u, v, zt - 0.05), (u + 0.035, v, zt), (u - 0.035, v, zt)])
    p.face(mat, [(u, v - 0.002, zt - 0.05), (u - 0.035, v - 0.002, zt), (u + 0.035, v - 0.002, zt)])


def fish_string(B, x0, x1, y, z, n=7, sag=0.08, mats=("CT_WoodLight", "CT_Wood"), L=0.24):
    """[hung] Dried vobla tied by the tails along a string across a window."""
    p = kit._P(B, (x0 + x1) / 2, y, 0.0, 0.0, "fish_string")
    p.kind = "hung"
    w = x1 - x0
    zs = lambda u: z - sag * (1.0 - (2.0 * u / w) ** 2)
    p.tube(WOODL, [(-w / 2 + w * t / 4, 0.0, zs(-w / 2 + w * t / 4)) for t in range(5)], 0.006, 3)
    for k in range(n):
        u = -w / 2 + (k + 0.5) * w / n
        _flat_fish(p, mats[k % len(mats)], u, zs(u) - 0.01, L=L * (0.9 + 0.1 * (k % 3)))
    return p.done()


def bublik_string(B, x, y, ztop, n=6, r=0.075, mat="CT_WoodLight", yaw=0.0):
    """[hung] A bunch of bubliki threaded on a string hung from a nail: rings stacked in a long loop."""
    p = kit._P(B, x, y, 0.0, yaw, "bublik_string")
    p.kind = "hung"
    p.rod(WOODL, (0.0, 0.0, ztop), (-0.07, 0.0, ztop - 0.25), 0.006, 3)
    p.rod(WOODL, (0.0, 0.0, ztop), (0.07, 0.0, ztop - 0.25), 0.006, 3)
    for k in range(n):
        side = -1 if k < n / 2 else 1
        kk = k if k < n / 2 else n - 1 - k
        cx, cz = side * 0.075, ztop - 0.3 - kk * 0.07
        pts = [(cx + r * math.cos(math.pi / 4 + math.pi * i / 2), 0.012 * (k % 2), cz + r * 0.55 * math.sin(math.pi / 4 + math.pi * i / 2))
               for i in range(5)]
        p.tube(mat, pts, 0.04, 3)
    return p.done()


def parasol(B, x, y, z=0.0, yaw=0.0, r=0.95, h=2.05, mats=("CT_PlasterRed", "CT_TileWhite"), tilt=8.0, gores=8):
    """A striped beach umbrella planted in a weighted base, its canopy tilted a little toward yaw (the street)."""
    p = kit._P(B, x, y, z, yaw, "parasol")
    tt = math.radians(tilt)
    top = (0.0, -math.sin(tt) * h, math.cos(tt) * h)
    p.cyl("CT_Concrete", 0.0, 0.0, 0.0, 0.08, 0.2, 6)
    p.rod(WOODL, (0.0, 0.0, 0.08), top, 0.035, 4)
    ax = (0.0, -math.sin(tt), math.cos(tt))
    ux, uy = (1.0, 0.0, 0.0), (0.0, math.cos(tt), math.sin(tt))
    rim = []
    for k in range(gores):
        a = 2 * math.pi * k / gores
        c, s = math.cos(a) * r, math.sin(a) * r
        rim.append(tuple(top[i] + c * ux[i] + s * uy[i] - 0.3 * ax[i] for i in range(3)))
    apex = tuple(top[i] + 0.06 * ax[i] for i in range(3))
    for k in range(gores):
        a, b = rim[k], rim[(k + 1) % gores]
        two_sided(p, mats[k % len(mats)], [apex, a, b][::-1], gap=0.004)
    return p.done(footprint=(-0.2, 0.2, -0.2, 0.2))


# ------------------------------------------------------------------------------------------------ goods
def cake_stand(B, x, y, z=0.0, yaw=0.0, mats=("CT_PlasterPink", "CT_PlasterYellow", "CT_Paper")):
    """[prop] A two-tier glass cake stand with pastries: a round cake below, choux and eclairs on top."""
    p = kit._P(B, x, y, z, yaw, "cake_stand")
    p.kind = "prop"
    p.lathe("CT_TileWhite", 0, 0, [(0.07, 0.0), (0.03, 0.06), (0.17, 0.085)], 6)
    p.lathe(mats[0], 0, 0, [(0.12, 0.085), (0.12, 0.16), (0.0, 0.17)], 6)
    p.rod("CT_TileWhite", (0.0, 0.0, 0.17), (0.0, 0.0, 0.3), 0.02, 4)
    p.lathe("CT_TileWhite", 0, 0, [(0.11, 0.3), (0.0, 0.305)], 6)
    for k in range(4):
        a = 2 * math.pi * k / 4 + 0.4
        u, v = 0.06 * math.cos(a), 0.06 * math.sin(a)
        p.lathe(mats[1 + k % 2], u, v, [(0.03, 0.305), (0.026, 0.33), (0.0, 0.345)], 4)
    return p.done()


def loaf_basket(B, x, y, z=0.0, yaw=0.0, w=0.5, d=0.32, mats=("CT_WoodLight", "CT_Wood", "CT_PlasterYellow")):
    """[prop] A low wicker basket of bread: two batons, a rye brick and round loaves, a linen cloth over the rim."""
    p = kit._P(B, x, y, z, yaw, "loaf_basket")
    p.kind = "prop"
    p.loft(WOODL, [kit._ring_rect(-w / 2 + 0.03, w / 2 - 0.03, -d / 2 + 0.03, d / 2 - 0.03, 0.0, 0.03),
                   kit._ring_rect(-w / 2, w / 2, -d / 2, d / 2, 0.12, 0.05)], top=False, bottom=True)
    p.box("CT_Paper", -w / 2 - 0.01, -w / 2 + 0.12, -d / 2 - 0.01, d / 2 + 0.01, 0.12, 0.125, f="xXyYZ")
    p.bev(mats[0], -0.19, 0.17, -0.11, -0.03, 0.06, 0.15, 0.03)
    p.bev(mats[1], -0.15, 0.05, 0.0, 0.1, 0.05, 0.16, 0.02)
    p.lathe(mats[2], 0.14, 0.05, [(0.08, 0.05), (0.075, 0.12), (0.04, 0.16), (0.0, 0.17)], 6)
    return p.done()


def karavai(B, x, y, z=0.0, yaw=0.0, r=0.16):
    """[prop] A round festive loaf on an embroidered towel, a salt cellar on top."""
    p = kit._P(B, x, y, z, yaw, "karavai")
    p.kind = "prop"
    p.box("CT_Paper", -0.3, 0.3, -0.12, 0.12, 0.0, 0.005, f="xXyYZ")
    p.box("CT_PlasterRed", -0.3, 0.3, -0.12, -0.1, 0.0, 0.007, f="yZ")
    p.lathe("CT_WoodLight", 0, 0, [(r, 0.005), (r * 1.02, 0.05), (r * 0.8, 0.11), (r * 0.35, 0.14), (0.0, 0.145)], 8)
    p.lathe("CT_TileWhite", 0, 0, [(0.03, 0.14), (0.03, 0.17), (0.0, 0.172)], 5)
    return p.done()


def beer_mug(B, x, y, z=0.0, yaw=0.0, full=True):
    """[prop] A dimpled half-litre beer mug, foam on top (full) or empty."""
    p = kit._P(B, x, y, z, yaw, "beer_mug")
    p.kind = "prop"
    p.lathe("CT_Glass" if not full else "CT_PlasterYellow", 0, 0, [(0.04, 0.0), (0.045, 0.02), (0.045, 0.13)], 6,
            top=not full)
    if full:
        p.lathe("CT_Paper", 0, 0, [(0.046, 0.13), (0.045, 0.15), (0.0, 0.155)], 6)
    p.tube("CT_Glass", [(0.045, 0, 0.11), (0.085, 0, 0.1), (0.085, 0, 0.035), (0.045, 0, 0.03)], 0.014, 3)
    return p.done()


def wig_head(B, x, y, z=0.0, yaw=0.0, hair="CT_Leather"):
    """[prop] A barber's display head on a turned stand: a white face, a combed hair-do, a ribbon."""
    p = kit._P(B, x, y, z, yaw, "wig_head")
    p.kind = "prop"
    p.lathe(WOOD, 0, 0, [(0.07, 0.0), (0.02, 0.03), (0.02, 0.13), (0.045, 0.16)], 5)
    p.lathe("CT_TileWhite", 0, 0, [(0.045, 0.16), (0.08, 0.24), (0.075, 0.32), (0.0, 0.36)], 6)
    p.lathe(hair, 0, 0.012, [(0.09, 0.27), (0.095, 0.34), (0.0, 0.405)], 6)
    p.box(LAQ, -0.035, 0.035, -0.082, -0.076, 0.285, 0.295, f="y")
    p.box("CT_PlasterRed", -0.02, 0.02, -0.08, -0.074, 0.23, 0.24, f="y")
    return p.done()


def model_boat(B, x, y, z=0.0, yaw=0.0, hull="CT_PlasterBlue", sail="CT_Paper", L=0.36):
    """[prop] A painted model fishing boat on a wooden cradle: hull, deck house, a mast with a sail."""
    p = kit._P(B, x, y, z, yaw, "model_boat")
    p.kind = "prop"
    for u in (-L * 0.25, L * 0.25):
        p.box(WOOD, u - 0.015, u + 0.015, -0.05, 0.05, 0.0, 0.04, f="xXyYZ")
    p.hexa(hull, [(-L * 0.35, -0.025, 0.03), (L * 0.35, -0.025, 0.03), (L * 0.35, 0.025, 0.03), (-L * 0.35, 0.025, 0.03)],
           [(-L / 2, -0.06, 0.1), (L / 2, -0.03, 0.11), (L / 2, 0.03, 0.11), (-L / 2, 0.06, 0.1)])
    p.box("CT_TileWhite", -L * 0.15, L * 0.05, -0.03, 0.03, 0.1, 0.15, f="xXyYZ")
    p.rod(WOOD, (L * 0.15, 0.0, 0.1), (L * 0.15, 0.0, 0.36), 0.01, 3)
    p.face(sail, [(L * 0.16, 0.0, 0.13), (L * 0.42, 0.0, 0.13), (L * 0.16, 0.0, 0.34)])
    p.face(sail, [(L * 0.16, -0.003, 0.13), (L * 0.16, -0.003, 0.34), (L * 0.42, -0.003, 0.13)])
    return p.done()


def matryoshka(B, x, y, z=0.0, yaw=0.0, h=0.2, mat="CT_PlasterRed"):
    """[prop] A painted nesting doll: a red body, a white face, a yellow scarf band."""
    p = kit._P(B, x, y, z, yaw, "matryoshka")
    p.kind = "prop"
    r = h * 0.3
    p.lathe(mat, 0, 0, [(r * 0.8, 0.0), (r, h * 0.35), (r * 0.62, h * 0.62), (r * 0.66, h * 0.82), (0.0, h)], 5)
    p.box("CT_TileWhite", -r * 0.36, r * 0.36, -r * 0.7, -r * 0.6, h * 0.66, h * 0.84, f="yZ")
    p.box("CT_PlasterYellow", -r * 0.7, r * 0.7, -r * 0.92, -r * 0.86, h * 0.2, h * 0.32, f="y")
    return p.done()


def shell_heap(B, x, y, z=0.0, yaw=0.0, n=4):
    """[prop] Sea shells and a starfish laid out on a cloth."""
    p = kit._P(B, x, y, z, yaw, "shell_heap")
    p.kind = "prop"
    p.box("CT_PlasterBlue", -0.18, 0.18, -0.12, 0.12, 0.0, 0.004, f="xXyYZ")
    for k in range(n):
        u, v = -0.12 + 0.06 * k, 0.05 * math.sin(k * 2.1)
        mt = ("CT_PlasterPink", "CT_Paper", "CT_PlasterYellow")[k % 3]
        p.lathe(mt, u, v, [(0.03, 0.004), (0.025, 0.02), (0.0, 0.03)], 5)
    for k in range(5):
        a = 2 * math.pi * k / 5
        p.rod("CT_PlasterRed", (0.12, -0.06, 0.012), (0.12 + 0.05 * math.cos(a), -0.06 + 0.05 * math.sin(a), 0.008), 0.016, 3)
    return p.done()


def tag(p, u, v, z, mat="CT_Paper", s=0.05):
    """A repair tag hung on a string from a point (u, v, z) of a piece being built (local): a white card, a hole."""
    p.rod("CT_PlasterRed", (u, v, z), (u + 0.01, v - 0.02, z - 0.06), 0.004, 3)
    two_sided(p, mat, [(u - s / 2, v - 0.022, z - 0.06 - s * 1.4), (u + s / 2 + 0.02, v - 0.022, z - 0.06 - s * 1.4),
                       (u + s / 2 + 0.02, v - 0.022, z - 0.06), (u - s / 2, v - 0.022, z - 0.06)])


def tagged(B, fn, x, y, z, yaw, tag_at, *a, **kw):
    """Call a kit prop and hang a repair tag on it: tag_at (u, v, z) local to the prop's frame."""
    r = fn(B, x, y, z, yaw, *a, **kw)
    p = kit._P(B, x, y, z, yaw, "repair_tag")
    p.kind = "hung"
    tag(p, *tag_at)
    p.done()
    return r


def slate(B, x, y, z=0.0, yaw=0.0, w=0.42, h=0.32, writing="board_3"):
    """A chalk slate in a wooden frame on a little easel, its face (chalk writing: an atlas board cell) to yaw."""
    p = kit._P(B, x, y, z, yaw, "slate")
    lean = 0.12
    zb, zt = 0.32, 0.32 + h
    p.card(writing, (-w / 2, 0.0, zb), (w / 2, 0.0, zb), (w / 2, lean * (zt - zb), zt), (-w / 2, lean * (zt - zb), zt),
           rect=(0.05, 0.05, 0.95, 0.95))
    p.face(WOOD, [(w / 2, 0.012, zb), (-w / 2, 0.012, zb), (-w / 2, lean * (zt - zb) + 0.012, zt), (w / 2, lean * (zt - zb) + 0.012, zt)])
    p.box(WOOD, -w / 2 - 0.02, w / 2 + 0.02, -0.02, 0.012, zb - 0.025, zb, f="xXyYZz")
    for s in (-1, 1):
        p.rod(WOOD, (s * (w / 2 - 0.04), -0.08, 0.0), (s * (w / 2 - 0.04), 0.04, zt + 0.03), 0.022, 4)
    p.rod(WOOD, (0.0, 0.35, 0.0), (0.0, 0.05, zt - 0.02), 0.02, 4)
    return p.done(footprint=(-w / 2, w / 2, -0.1, 0.35))


def portrait_easel(B, x, y, z=0.0, yaw=0.0, cell="painting_portrait", h=0.62, mat=WOOD):
    """A studio easel with a big framed sample portrait, its face to yaw (the street)."""
    u0, v0, u1, v1 = kit._uvrect(cell)
    w = h * (u1 - u0) / max(1e-6, v1 - v0)
    p = kit._P(B, x, y, z, yaw, "portrait_easel")
    zb = 0.75
    lean = 0.1
    t = lambda zz: lean * (zz - zb)
    p.card(cell, (-w / 2, -0.01, zb), (w / 2, -0.01, zb), (w / 2, t(zb + h) - 0.01, zb + h), (-w / 2, t(zb + h) - 0.01, zb + h))
    p.hexa(BRASS, [(-w / 2 - 0.04, 0.0, zb - 0.04), (w / 2 + 0.04, 0.0, zb - 0.04), (w / 2 + 0.04, 0.02, zb - 0.04), (-w / 2 - 0.04, 0.02, zb - 0.04)],
           [(-w / 2 - 0.04, t(zb + h + 0.04), zb + h + 0.04), (w / 2 + 0.04, t(zb + h + 0.04), zb + h + 0.04),
            (w / 2 + 0.04, t(zb + h + 0.04) + 0.02, zb + h + 0.04), (-w / 2 - 0.04, t(zb + h + 0.04) + 0.02, zb + h + 0.04)], f="yYZzxX")
    for s in (-1, 1):
        p.rod(mat, (s * 0.25, -0.12, 0.0), (s * 0.04, 0.05, 1.6), 0.025, 4)
    p.rod(mat, (0.0, 0.45, 0.0), (0.0, 0.06, 1.5), 0.025, 4)
    p.box(mat, -0.3, 0.3, -0.06, 0.0, zb - 0.07, zb - 0.04, f="xXyYZz")
    return p.done(footprint=(-0.3, 0.3, -0.15, 0.45))


def dumpling_tray(B, x, y, z=0.0, yaw=0.0, w=0.44, d=0.3, rows=3, cols=6, mat="CT_Paper"):
    """[prop] A floured board of raw pelmeni in rows (or chebureki: pass bigger ones), a pinch of flour on the board."""
    p = kit._P(B, x, y, z, yaw, "dumpling_tray")
    p.kind = "prop"
    p.box(WOODL, -w / 2, w / 2, -d / 2, d / 2, 0.0, 0.02, f="xXyYZ")
    p.box("CT_Plaster", -w / 2 + 0.03, w / 2 - 0.1, -d / 2 + 0.03, d / 2 - 0.03, 0.02, 0.0215, f="Z")
    for i in range(rows):
        for j in range(cols):
            u = -w / 2 + 0.05 + j * (w - 0.1) / max(1, cols - 1)
            v = -d / 2 + 0.06 + i * (d - 0.12) / max(1, rows - 1)
            p.lathe(mat, u, v, [(0.022, 0.0215), (0.018, 0.035), (0.0, 0.04)], 4)
    return p.done()


def sour_cream_jar(B, x, y, z=0.0, yaw=0.0):
    """[prop] A glass jar of sour cream with a spoon in it."""
    p = kit._P(B, x, y, z, yaw, "sour_cream_jar")
    p.kind = "prop"
    p.lathe("CT_Paper", 0, 0, [(0.05, 0.0), (0.055, 0.02), (0.055, 0.12), (0.045, 0.14)], 6)
    p.rod(ALU, (0.0, 0.0, 0.08), (0.03, 0.02, 0.22), 0.01, 3)
    return p.done()


# ------------------------------------------------------------------------------------------------ the trade's clutter
def towel_stack(B, x, y, z=0.0, yaw=0.0, n=4, mats=("CT_TileWhite", "CT_PlasterBlue", "CT_TileWhite", "CT_Paper"), w=0.3, d=0.22):
    """[prop] Folded towels stacked on a shelf."""
    p = kit._P(B, x, y, z, yaw, "towel_stack")
    p.kind = "prop"
    for k in range(n):
        z0 = k * 0.045
        off = 0.008 * ((k * 3) % 3 - 1)
        p.bev(mats[k % len(mats)], -w / 2 + off, w / 2 + off, -d / 2, d / 2, z0, z0 + 0.044, 0.012)
    return p.done()


def towel_rail(B, x, y, z, yaw=0.0, w=0.32, hang=0.3, mat="CT_TileWhite", stripe="CT_PlasterBlue"):
    """[hung] A towel folded over a rail or a chair back: (x, y, z) = the top of the rail; both halves hang `hang`
    (the back half shorter), a coloured stripe near the hem."""
    p = kit._P(B, x, y, z, yaw, "towel_rail")
    p.kind = "hung"
    t = 0.012
    p.box(mat, -w / 2, w / 2, -0.03 - t, -0.03, -hang, 0.0, f="xXyY")
    p.box(mat, -w / 2, w / 2, 0.03, 0.03 + t, -hang * 0.75, 0.0, f="xXyY")
    p.box(mat, -w / 2, w / 2, -0.03 - t, 0.03 + t, 0.0, 0.018, f="xXyYZ")
    p.box(stripe, -w / 2 - 0.002, w / 2 + 0.002, -0.03 - t - 0.002, -0.03 - t, -hang + 0.04, -hang + 0.07, f="y")
    return p.done()


def apron(B, x, y, z=0.0, yaw=0.0, zc=1.75, mat="CT_TileWhite", w=0.5, L=0.85):
    """[wall] A work apron hung by its neck loop on a hook: the bib, the skirt flaring a little, the ties hanging."""
    p = kit._P(B, x, y, z, yaw, "apron")
    p.kind = "wall"
    p.rod(BRASS, (0.0, 0.0, zc), (0.0, -0.06, zc + 0.01), 0.018, 4)
    p.tube(mat, [(-0.1, -0.03, zc - 0.22), (-0.03, -0.05, zc - 0.02), (0.03, -0.05, zc - 0.02), (0.1, -0.03, zc - 0.22)], 0.015, 3)
    zb = zc - 0.22
    p.hexa(mat, [(-w / 2, -0.03, zb - L), (w / 2, -0.03, zb - L), (w / 2, -0.015, zb - L), (-w / 2, -0.015, zb - L)],
           [(-0.13, -0.03, zb), (0.13, -0.03, zb), (0.13, -0.015, zb), (-0.13, -0.015, zb)], f="yYxXz")
    for s in (-1, 1):
        p.rod(mat, (s * 0.2, -0.035, zb - 0.3), (s * 0.24, -0.045, zb - 0.75), 0.02, 3)
    p.box("CT_Plaster", -0.12, 0.12, -0.035, -0.031, zb - 0.45, zb - 0.3, f="y")
    return p.done()


def cape(B, x, y, z, yaw=0.0, mat="CT_PlasterBlue", w=0.5, hang=0.55):
    """[hung] A barber's cape thrown over a chair's headrest: (x, y, z) = the top of the headrest."""
    p = kit._P(B, x, y, z, yaw, "cape")
    p.kind = "hung"
    p.hexa(mat, [(-w / 2, -0.06, -hang), (w / 2, -0.06, -hang), (w / 2, -0.04, -hang), (-w / 2, -0.04, -hang)],
           [(-0.14, -0.04, 0.02), (0.14, -0.04, 0.02), (0.14, -0.02, 0.02), (-0.14, -0.02, 0.02)], f="yYxXz")
    p.hexa(mat, [(-w / 2 + 0.04, 0.12, -hang * 0.7), (w / 2 - 0.04, 0.12, -hang * 0.7), (w / 2 - 0.04, 0.14, -hang * 0.7),
                 (-w / 2 + 0.04, 0.14, -hang * 0.7)],
           [(-0.14, 0.1, 0.02), (0.14, 0.1, 0.02), (0.14, 0.12, 0.02), (-0.14, 0.12, 0.02)], f="yYxXz")
    p.box(mat, -0.14, 0.14, -0.04, 0.12, 0.02, 0.04, f="xXyYZ")
    return p.done()


def hood_dryer(B, x, y, z=0.0, yaw=0.0, mat="CT_SteelWhite", hood="CT_PlasterPink"):
    """A salon's standing hair dryer: a weighted foot on castors, a chrome column, an arm and the big hood tilted toward
    yaw (where the sitter's head is)."""
    p = kit._P(B, x, y, z, yaw, "hood_dryer")
    for k in range(5):
        a = 2 * math.pi * k / 5 + 0.3
        p.rod(ALU, (0.0, 0.0, 0.06), (0.26 * math.cos(a), 0.26 * math.sin(a), 0.02), 0.03, 3)
    p.cyl(ALU, 0.0, 0.0, 0.04, 1.25, 0.022, 5)
    p.rod(ALU, (0.0, 0.0, 1.2), (0.0, -0.18, 1.32), 0.03, 4)
    p.lathe(mat, 0.0, -0.28, [(0.0, 1.62), (0.15, 1.58), (0.2, 1.44), (0.19, 1.32)], 7, top=False)
    p.lathe(hood, 0.0, -0.28, [(0.19, 1.32), (0.0, 1.48)], 7, top=False)
    p.box(LAQ, -0.05, 0.05, -0.1, -0.05, 1.4, 1.48, f="xXyYZ")
    return p.done(footprint=(-0.27, 0.27, -0.27, 0.27))


def hair_clippings(B, x, y, z=0.0, r=0.3, mat="CT_Leather"):
    """[flat] Hair swept round a barber's chair: a few thin flat flecks on the floor."""
    p = kit._P(B, x, y, z, 0.0, "hair_clippings")
    p.kind = "flat"
    for k in range(6):
        a = k * 1.1
        cx, cy = r * 0.8 * math.cos(a), r * 0.7 * math.sin(a)
        s = 0.05 + 0.02 * (k % 3)
        p.face(mat, [(cx - s, cy - s * 0.4, 0.002), (cx + s * 0.6, cy - s * 0.7, 0.002), (cx + s, cy + s * 0.3, 0.002),
                     (cx - s * 0.3, cy + s * 0.6, 0.002)])
    return p.done()


def mug_rail(B, x, y, z=0.0, yaw=0.0, zc=2.05, w=1.2, n=5, mat="CT_TileWhite"):
    """[wall] A wooden rail with beer mugs hung upside down by their handles."""
    p = kit._P(B, x, y, z, yaw, "mug_rail")
    p.kind = "wall"
    p.box(WOOD, -w / 2, w / 2, -0.03, 0.0, zc - 0.04, zc + 0.04, f="xXyZz")
    for k in range(n):
        u = -w / 2 + (k + 0.5) * w / n
        p.lathe(mat, u, -0.11, [(0.042, zc - 0.21), (0.045, zc - 0.17), (0.04, zc - 0.06)], 6, top=False)
        p.lathe(mat, u, -0.11, [(0.0, zc - 0.21), (0.042, zc - 0.21)], 6, top=False)
        p.tube(mat, [(u, -0.03, zc + 0.02), (u, -0.07, zc - 0.03), (u, -0.07, zc - 0.08)], 0.014, 3)
    return p.done()


def tablecloth(B, x, y, z, w=0.9, d=0.9, cell="fabric_4", drop=0.18, scale=0.5, yaw=0.0):
    """[prop] A cloth laid over a table top at z: the top card and four short falls, the pattern unstretched (one
    atlas cell = `scale` m)."""
    p = kit._P(B, x, y, z, yaw, "tablecloth")
    p.kind = "hung"
    fw, fd, fh = min(1.0, w / scale), min(1.0, d / scale), min(1.0, drop / scale)
    t = 0.004
    p.card(cell, (-w / 2, -d / 2, t), (w / 2, -d / 2, t), (w / 2, d / 2, t), (-w / 2, d / 2, t), rect=(0.0, 0.0, fw, fd))
    for (a, b, rw) in (((-w / 2, -d / 2), (w / 2, -d / 2), fw), ((w / 2, -d / 2), (w / 2, d / 2), fd),
                       ((w / 2, d / 2), (-w / 2, d / 2), fw), ((-w / 2, d / 2), (-w / 2, -d / 2), fd)):
        ex, ey = (b[0] - a[0]), (b[1] - a[1])
        ln = math.hypot(ex, ey)
        nx, ny = ey / ln * 0.012, -ex / ln * 0.012
        p.card(cell, (a[0] + nx, a[1] + ny, t - drop), (b[0] + nx, b[1] + ny, t - drop), (b[0] + nx, b[1] + ny, t),
               (a[0] + nx, a[1] + ny, t), rect=(0.0, 0.0, rw, fh))
    return p.done(footprint=(-w / 2, w / 2, -d / 2, d / 2))


def floor_tiles(B, x0, x1, y0, y1, z, cell="tile_2", size=1.2, rows_first=True):
    """[flat] An atlas tile floor laid over a part of the room's floor (cards `size` m square, each one whole tile
    panel cell, 3 mm over the floor)."""
    p = kit._P(B, (x0 + x1) / 2, (y0 + y1) / 2, z, 0.0, "floor_tiles")
    p.kind = "flat"
    nx = max(1, int(round((x1 - x0) / size)))
    ny = max(1, int(round((y1 - y0) / size)))
    sx, sy = (x1 - x0) / nx, (y1 - y0) / ny
    for i in range(nx):
        for j in range(ny):
            a, b = -(x1 - x0) / 2 + i * sx, -(y1 - y0) / 2 + j * sy
            p.card_top(cell, a, a + sx, b, b + sy, 0.003, rect=(0.0, 0.0, min(1.0, sx / size), min(1.0, sy / size)))
    return p.done(footprint=(-(x1 - x0) / 2, (x1 - x0) / 2, -(y1 - y0) / 2, (y1 - y0) / 2))


def pot_plant(B, x, y, z=0.0, yaw=0.0, pot="CT_PlasterRed", kind="tuft", seed=0):
    """[prop] A small pot (0.14 m) on a sill or a shelf: kind tuft (a few blades) | cactus | flower."""
    import random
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
                p.lathe(("CT_PlasterRed", "CT_PlasterPink", "CT_PlasterYellow")[k], 0.05 * math.cos(a), 0.05 * math.sin(a),
                        [(0.0, 0.3), (0.03, 0.32), (0.0, 0.34)], 4, top=False)
    return p.done(footprint=(-0.07, 0.07, -0.07, 0.07))


def wall_rail(B, x, y, z=0.0, yaw=0.0, zc=1.4, w=0.6):
    """[wall] A short chrome towel rail on two brackets; returns the rail's top (for towel_rail)."""
    p = kit._P(B, x, y, z, yaw, "wall_rail")
    p.kind = "wall"
    for s in (-1, 1):
        p.rod(ALU, (s * (w / 2 - 0.03), 0.0, zc), (s * (w / 2 - 0.03), -0.07, zc), 0.016, 4)
    p.rod(ALU, (-w / 2, -0.07, zc), (w / 2, -0.07, zc), 0.02, 4)
    out = p.done()
    out["rail"] = p.w(0.0, -0.07, zc + 0.01)
    return out


def bublik_garland(B, x0, x1, y, z, n=9, r=0.07, sag=0.1, mats=("CT_WoodLight", "CT_PlasterYellow")):
    """[hung] Bubliki threaded on a string across a window, each ring hanging by the string, its hole to the street."""
    p = kit._P(B, (x0 + x1) / 2, y, 0.0, 0.0, "bublik_garland")
    p.kind = "hung"
    w = x1 - x0
    zs = lambda u: z - sag * (1.0 - (2.0 * u / w) ** 2)
    p.tube(WOODL, [(-w / 2 + w * t / 4, 0.0, zs(-w / 2 + w * t / 4)) for t in range(5)], 0.006, 3)
    for k in range(n):
        u = -w / 2 + (k + 0.5) * w / n
        zc = zs(u) - r * 0.9
        rr = r * (0.9 + 0.1 * (k % 2))
        pts = [(u + rr * math.sin(2 * math.pi * i / 6), 0.01 * (k % 2), zc + rr * math.cos(2 * math.pi * i / 6)) for i in range(7)]
        p.tube(mats[k % len(mats)], pts, 0.045, 3)
    return p.done()


def boots(B, x, y, z=0.0, yaw=0.0, mat="CT_Rubber"):
    """[prop] A pair of rubber boots standing by a wall."""
    p = kit._P(B, x, y, z, yaw, "boots")
    p.kind = "prop"
    for s in (-1, 1):
        u = s * 0.08
        p.box(mat, u - 0.05, u + 0.05, -0.06, 0.06, 0.0, 0.38, f="xXyYZ")
        p.box(mat, u - 0.045, u + 0.045, -0.17, -0.06, 0.0, 0.08, f="xXyZ")
    return p.done()


def bunting(B, a, b, sag=0.3, n=14, mats=("CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterBlue", "CT_TileWhite")):
    """[hung] A string of triangular flags between two points (a, b: (x, y, z)), sagging in the middle."""
    p = kit._P(B, 0.0, 0.0, 0.0, 0.0, "bunting")
    p.kind = "hung"
    pt = lambda t: (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t - sag * 4 * t * (1 - t))
    p.tube(WOODL, [pt(k / 6) for k in range(7)], 0.006, 3)
    for k in range(n):
        t0, t1 = (k + 0.15) / n, (k + 0.85) / n
        p0, p1 = pt(t0), pt(t1)
        m = pt((t0 + t1) / 2)
        two_sided(p, mats[k % len(mats)], [p0, (m[0], m[1], m[2] - 0.2), p1], gap=0.003)
    return p.done()


def thermos(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed"):
    """[prop] A Soviet vacuum flask: painted body, aluminium shoulder and the cup screwed on as the lid."""
    p = kit._P(B, x, y, z, yaw, "thermos")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.045, 0.0), (0.05, 0.02), (0.05, 0.24)], 6, top=False)
    p.lathe("CT_Aluminium", 0, 0, [(0.05, 0.24), (0.035, 0.27), (0.04, 0.33), (0.0, 0.335)], 6, top=False)
    return p.done()


def mug(B, x, y, z=0.0, yaw=0.0, mat="CT_TileWhite"):
    """[prop] An enamel mug with a handle."""
    p = kit._P(B, x, y, z, yaw, "mug")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.038, 0.0), (0.04, 0.09)], 6, top=False, bottom=False)
    p.lathe("CT_ConcreteDark", 0, 0, [(0.037, 0.075), (0.0, 0.076)], 6, top=False)
    p.tube(mat, [(0.04, 0, 0.07), (0.065, 0, 0.065), (0.065, 0, 0.025), (0.04, 0, 0.02)], 0.012, 3)
    return p.done()


def cardigan(B, x, y, z, yaw=0.0, mat="CT_PlasterGreen", w=0.4, hang=0.32):
    """[hung] A knitted cardigan hung over a chair back: (x, y, z) = the top edge of the back, the cloth falling `hang`
    m both sides, two sleeves dangling at the front."""
    p = kit._P(B, x, y, z, yaw, "cardigan")
    p.kind = "hung"
    t = 0.03
    p.box(mat, -w / 2, w / 2, -t - 0.02, -0.02, -hang, 0.01, f="xXyY")
    p.box(mat, -w / 2, w / 2, 0.02, 0.02 + t, -hang * 0.8, 0.01, f="xXyY")
    p.box(mat, -w / 2, w / 2, -0.02 - t, 0.02 + t, 0.0, 0.025, f="xXyYZ")
    for s in (-1, 1):
        p.rod(mat, (s * (w / 2 - 0.04), -0.05, -0.02), (s * (w / 2 - 0.02), -0.08, -hang - 0.12), 0.05, 4)
    return p.done()


def transistor(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed"):
    """[prop] A pocket transistor radio in a leather case, its aerial up."""
    p = kit._P(B, x, y, z, yaw, "transistor")
    p.kind = "prop"
    p.bev(mat, -0.1, 0.1, -0.035, 0.035, 0.0, 0.13, 0.01)
    p.card_front("grille", -0.085, 0.02, 0.02, 0.11, -0.037)
    p.box("CT_Paper", 0.035, 0.085, -0.038, -0.035, 0.07, 0.1, f="y")
    p.rod(ALU, (0.07, 0.0, 0.13), (0.1, 0.02, 0.42), 0.006, 3)
    return p.done()
