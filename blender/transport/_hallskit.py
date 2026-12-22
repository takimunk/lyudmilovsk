"""Small private pieces of the cable-car stations' halls (blender/transport/halls.py, "a station that lives"), on top of
interior_kit's piece builder (kit._P: (x, y) = the middle of the footprint on the floor z, yaw 0 faces -y; [wall] pieces
take the point on the wall face; [prop] pieces take z = the top of the surface they stand on). Cheap on purpose (the
halls' whole dressing is ~6k triangles): every piece counts its triangles; none is solid (decor nobody needs to bump
into; the halls' people and the morning line go by halls.json, not by these).

    import _hallskit as hk
    hk.suitcase(B, x, y, 0.0, yaw, mat="CT_Leather")

Luggage: suitcase, holdall, hat_box, net_bag, luggage_pile (a family's things by the seats), porter_trolley.
The station: timetable_board (the cable timetable or the fares in a framed glazed case), station_clock (a two-faced
clock on a bracket), lost_found (a little open shelf of lost things with a tag), shoe_shine (a raised chair on a
platform, footrests, the shiner's stool and box), newspaper_bundle, flower_buckets (the flower seller's buckets and her
stool), umbrella_bin, coat_hook (a coat and a hat on a wall hook), door_mat (flat), globe_pendant (a cheap glass globe
on a cord, decor: no light).
Personal things: thermos, mug, glass_tea (a glass of tea in a holder), pot_plant, cardigan, knitting, stool, radio_small,
cake_dome (a cake under a glass cover), fruit_bowl, papers (a few loose sheets).
"""
import math
import random

import interior_kit as kit

STEEL, BRASS, WOOD, WOODL = "CT_Steel", "CT_Brass", "CT_Wood", "CT_WoodLight"


def two_sided(m, mat, pts, gap=0.003):
    """A thin card seen from both sides: the face and its reverse 3 mm behind (two coincident faces with opposite
    normals render black)."""
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    ln = math.sqrt(n[0] ** 2 + n[1] ** 2 + n[2] ** 2) or 1.0
    off = (n[0] / ln * gap, n[1] / ln * gap, n[2] / ln * gap)
    m.face(mat, list(pts))
    m.face(mat, [(q[0] - off[0], q[1] - off[1], q[2] - off[2]) for q in pts][::-1])


def _ring(cx, cy, r, z, segs, a0=0.0, rx=None):
    rx = r if rx is None else rx
    return [(cx + rx * math.cos(a0 + 2 * math.pi * k / segs), cy + r * math.sin(a0 + 2 * math.pi * k / segs), z)
            for k in range(segs)]


# ------------------------------------------------------------------------------------------------ luggage
def _case(p, mat, u, v, z, w, d, h, yaw_l=0.0, lying=False, trim=BRASS, strap="CT_Leather"):
    """A suitcase into piece p at local (u, v) on z, turned yaw_l degrees: upright (w along u, d deep, h tall, the
    handle on top) or lying flat (w x h on the floor, d tall, the handle at the -y side)."""
    c, s = math.cos(math.radians(yaw_l)), math.sin(math.radians(yaw_l))

    def T(q):
        return (u + q[0] * c - q[1] * s, v + q[0] * s + q[1] * c, z + q[2])
    if lying:
        X, Y, Z = w, h, d
    else:
        X, Y, Z = w, d, h
    b = min(0.025, Z * 0.2)
    rings = [kit._ring_rect(-X / 2, X / 2, -Y / 2, Y / 2, 0.0, b), kit._ring_rect(-X / 2, X / 2, -Y / 2, Y / 2, Z, b)]
    p.loft(mat, [[T(q) for q in r] for r in rings], top=True)
    # two straps round it (only their visible faces: the front, the back and over the top)
    for k in (-1, 1):
        x0, x1 = k * X * 0.28 - 0.02, k * X * 0.28 + 0.02
        p.face(strap, [T((x0, -Y / 2 - 0.004, 0.0)), T((x1, -Y / 2 - 0.004, 0.0)), T((x1, -Y / 2 - 0.004, Z + 0.004)),
                       T((x0, -Y / 2 - 0.004, Z + 0.004))])
        p.face(strap, [T((x0, -Y / 2 - 0.004, Z + 0.004)), T((x1, -Y / 2 - 0.004, Z + 0.004)), T((x1, Y / 2 + 0.004, Z + 0.004)),
                       T((x0, Y / 2 + 0.004, Z + 0.004))])
    if lying:
        p.rod(trim, T((-0.07, -Y / 2, Z * 0.5)), T((0.07, -Y / 2 - 0.035, Z * 0.5)), 0.018, 3)
    else:
        p.rod(trim, T((-0.07, 0.0, Z)), T((0.07, 0.0, Z + 0.035)), 0.018, 3)


def suitcase(B, x, y, z=0.0, yaw=0.0, w=0.62, d=0.22, h=0.44, mat="CT_Leather", lying=False, solid=False):
    """A suitcase with two straps and a brass handle: upright on its edge, or lying flat (lying=True)."""
    p = kit._P(B, x, y, z, yaw, "suitcase")
    _case(p, mat, 0.0, 0.0, 0.0, w, d, h, lying=lying)
    return p.done(top=d if lying else h)


def holdall(B, x, y, z=0.0, yaw=0.0, L=0.55, r=0.15, mat="CT_PlasterBlue", solid=False):
    """A soft travel bag (a barrel holdall) lying along u, its two carrying straps over the top."""
    p = kit._P(B, x, y, z, yaw, "holdall")
    rings = []
    for u, k in ((-L / 2, 0.8), (-L / 2 + 0.06, 1.0), (L / 2 - 0.06, 1.0), (L / 2, 0.8)):
        rings.append([(u, r * k * math.cos(2 * math.pi * j / 6 + math.pi / 6), r * 0.95 + r * k * math.sin(2 * math.pi * j / 6 + math.pi / 6))
                      for j in range(6)])
    p.loft(mat, [[(q[0], q[1], max(0.0, q[2])) for q in rr] for rr in rings], top=False)
    for u in (-L / 2, L / 2):
        cap = [(u, r * 0.8 * math.cos(2 * math.pi * j / 6 + math.pi / 6), r * 0.95 + r * 0.8 * math.sin(2 * math.pi * j / 6 + math.pi / 6))
               for j in range(6)]
        p.face(mat, cap if u > 0 else cap[::-1])
    for s in (-0.12, 0.12):
        p.tube("CT_Leather", [(s, -r * 0.7, r * 1.6), (s, -r * 0.3, r * 2.4), (s, r * 0.3, r * 2.4), (s, r * 0.7, r * 1.6)], 0.022, 3)
    return p.done(top=2 * r)


def hat_box(B, x, y, z=0.0, yaw=0.0, r=0.17, h=0.2, mat="CT_PlasterPink", band="CT_PlasterRed", solid=False):
    """A round hat box with a lid and a ribbon."""
    p = kit._P(B, x, y, z, yaw, "hat_box")
    p.lathe(mat, 0, 0, [(r, 0.0), (r, h - 0.05)], 8, top=False)
    p.lathe(band, 0, 0, [(r + 0.008, h - 0.055), (r + 0.008, h), (0.0, h + 0.004)], 8, top=False)
    p.box(band, -0.012, 0.012, -r - 0.01, r + 0.01, h - 0.002, h + 0.008, f="Z")
    return p.done(top=h)


def net_bag(B, x, y, z=0.0, yaw=0.0, fill="CT_PlasterYellow", solid=False):
    """[prop] A string bag (avoska) slumped on the floor or a seat: a few oranges or apples and a loaf in it."""
    p = kit._P(B, x, y, z, yaw, "net_bag")
    p.kind = "prop"
    for k, (u, v) in enumerate(((-0.06, 0.0), (0.05, 0.03), (0.0, -0.06), (0.03, 0.08))):
        rr = 0.045
        p.lathe(fill, u, v, [(0.0, 0.0), (rr, rr), (0.0, 2 * rr)], 5, top=False, a0=k * 0.7)
    p.loft("CT_Paper", [kit._ring_rect(-0.03, 0.17, -0.05, 0.05, 0.0, 0.03), kit._ring_rect(-0.02, 0.16, -0.04, 0.04, 0.08, 0.02)], top=True)
    p.tube("CT_ConcreteDark", [(-0.1, -0.02, 0.06), (-0.16, 0.0, 0.24), (-0.1, 0.02, 0.3), (-0.04, 0.0, 0.2)], 0.008, 3)
    return p.done(footprint=(-0.12, 0.18, -0.1, 0.12))


def luggage_pile(B, x, y, z=0.0, yaw=0.0, seed=0, mats=None, solid=False):
    """A waiting family's things on the floor against the wall (x, y = the middle of the pile at its back; it lies
    toward -y): a big suitcase upright, a smaller one lying, a holdall or a hat box on top, a string bag. ~0.95 x 0.5 m."""
    rnd = random.Random(seed)
    mats = mats or ["CT_Leather", "CT_PlasterGreen", "CT_PlasterBlue", "CT_PlasterRed", "CT_SteelRed", "CT_PlasterYellow"]
    rnd.shuffle(mats)
    p = kit._P(B, x, y, z, yaw, "luggage_pile")
    _case(p, mats[0], -0.22, -0.14, 0.0, 0.6, 0.22, 0.45, yaw_l=rnd.uniform(-6, 4))
    _case(p, mats[1], 0.22, -0.24, 0.0, 0.48, 0.16, 0.34, yaw_l=rnd.uniform(-12, 12), lying=True)
    top = 0.16
    if rnd.random() < 0.5:
        p.lathe(mats[2], 0.22, -0.24, [(0.13, top), (0.13, top + 0.12)], 8, top=False)
        p.lathe("CT_PlasterRed", 0.22, -0.24, [(0.138, top + 0.115), (0.138, top + 0.15), (0.0, top + 0.154)], 8, top=False)
    else:
        L, r = 0.42, 0.11
        rings = [[(0.22 + u, -0.24 + r * k * math.cos(2 * math.pi * j / 6 + math.pi / 6), top + r + r * k * math.sin(2 * math.pi * j / 6 + math.pi / 6))
                  for j in range(6)] for u, k in ((-L / 2, 0.75), (-L / 2 + 0.05, 1.0), (L / 2 - 0.05, 1.0), (L / 2, 0.75))]
        p.loft(mats[2], rings, top=True, bottom=True)
    return p.done(footprint=(-0.52, 0.47, -0.42, 0.0))


def porter_trolley(B, x, y, z=0.0, yaw=0.0, load=2, mats=("CT_Leather", "CT_PlasterGreen"), solid=False):
    """The porter's two-wheeled hand truck standing tipped back against the wall (handles up at +y), suitcases on its
    toe plate. (x, y) = the foot of the plate."""
    p = kit._P(B, x, y, z, yaw, "porter_trolley")
    lean = math.radians(12)
    def up(u, t):                                   # a point t up the frame, leaning back toward +y
        return (u, 0.06 + t * math.sin(lean), t * math.cos(lean))
    for s in (-0.2, 0.2):
        p.rod("CT_SteelRed", up(s, 0.02), up(s, 1.3), 0.028, 4)
    p.tube("CT_SteelRed", [up(-0.2, 1.3), up(-0.14, 1.36), up(0.14, 1.36), up(0.2, 1.3)], 0.028, 4)
    for t in (0.45, 0.9):
        p.rod("CT_SteelRed", up(-0.2, t), up(0.2, t), 0.02, 3)
    p.box(STEEL, -0.22, 0.22, -0.2, 0.07, 0.0, 0.015, f="xXyYZ")
    for s in (-1, 1):
        ring0 = [(s * 0.24, 0.12 + 0.11 * math.cos(2 * math.pi * k / 7), 0.11 + 0.11 * math.sin(2 * math.pi * k / 7)) for k in range(7)]
        ring1 = [(s * 0.3, q[1], q[2]) for q in ring0]
        p.loft("CT_Rubber", [ring0, ring1] if s > 0 else [ring1, ring0], top=True)
    p.rod(STEEL, (-0.3, 0.12, 0.11), (0.3, 0.12, 0.11), 0.025, 3)
    if load >= 1:
        _case(p, mats[0], 0.0, -0.06, 0.015, 0.56, 0.2, 0.42, yaw_l=-2)
    if load >= 2:
        _case(p, mats[1 % len(mats)], 0.02, -0.05, 0.015 + 0.42, 0.46, 0.18, 0.3, yaw_l=5)
    return p.done(footprint=(-0.3, 0.3, -0.2, 0.36))


# ------------------------------------------------------------------------------------------------ the station
def timetable_board(B, x, y, z=0.0, yaw=0.0, cell="chart_timetable_cable", w=0.8, h=0.62, zc=1.6, head="CT_PlasterBlue",
                    solid=False):
    """[wall] A framed board under glass with a coloured header strip: the cable car's timetable, the fares
    (cell price_*), a map (map_town)."""
    p = kit._P(B, x, y, z, yaw, "timetable_board")
    p.kind = "wall"
    def rect(hw, hh, yy, z0=0.0):
        return [(-hw, yy, zc - hh + z0), (hw, yy, zc - hh + z0), (hw, yy, zc + hh), (-hw, yy, zc + hh)]
    p.loft(WOOD, [rect(w / 2, h / 2, 0.0), rect(w / 2, h / 2, -0.035), rect(w / 2 - 0.035, h / 2 - 0.035, -0.035)], top=False)
    hh = 0.07
    p.face(head, [(-w / 2 + 0.035, -0.022, zc + h / 2 - 0.035 - hh), (w / 2 - 0.035, -0.022, zc + h / 2 - 0.035 - hh),
                  (w / 2 - 0.035, -0.022, zc + h / 2 - 0.035), (-w / 2 + 0.035, -0.022, zc + h / 2 - 0.035)])
    z0, z1 = zc - h / 2 + 0.035, zc + h / 2 - 0.035 - hh - 0.004
    p.card(cell, (-w / 2 + 0.035, -0.02, z0), (w / 2 - 0.035, -0.02, z0), (w / 2 - 0.035, -0.02, z1), (-w / 2 + 0.035, -0.02, z1))
    return p.done(pin=(-w / 2, w / 2, -0.035, 0.0, zc - h / 2, zc + h / 2), cell=cell)


def station_clock(B, x, y, z=0.0, yaw=0.0, zc=2.5, r=0.2, arm=0.42, face="clock_0", solid=False):
    """[wall] The station's two-faced clock on a bracket out of the wall (faces look both ways along the wall, so it
    reads from the concourse either side). (x, y) = the bracket's foot on the wall. No readable thing: decor."""
    p = kit._P(B, x, y, z, yaw, "station_clock")
    p.kind = "wall"
    p.box(STEEL, -0.06, 0.06, -0.02, 0.0, zc + r - 0.06, zc + r + 0.1, f="xXyZz")
    p.rod(STEEL, (0.0, -0.01, zc + r + 0.05), (0.0, -arm, zc + r + 0.05), 0.03, 4)
    p.rod(STEEL, (0.0, -0.01, zc + r - 0.04), (0.0, -arm * 0.55, zc + r + 0.05), 0.02, 3)
    cy = -arm
    n = 12
    ring = [(r * math.cos(2 * math.pi * k / n), cy, zc + r * math.sin(2 * math.pi * k / n)) for k in range(n)]
    # the case: a short drum along u (the faces look +u and -u)
    r0 = [(-0.05, q[1] + q[0], q[2]) for q in ring]
    r1 = [(0.05, q[1] + q[0], q[2]) for q in ring]
    p.loft("CT_Lacquer", [r0, r1], top=False)
    u0, v0, u1, v1 = kit._uvrect(face)
    cu, cv, ru, rv = (u0 + u1) / 2, (v0 + v1) / 2, (u1 - u0) / 2 * 0.985, (v1 - v0) / 2 * 0.985
    rd = r * 0.9
    for s in (-1, 1):
        angs = [2 * math.pi * k / n for k in range(n)]
        pts = [(s * 0.052, cy - s * rd * math.cos(a), zc + rd * math.sin(a)) for a in angs]
        uvs = [(cu + ru * math.cos(a), cv + rv * math.sin(a)) for a in angs]
        p.m.face(kit.ATLAS_SLOT, pts, uvs)
    return p.done(pin=(-0.06, 0.06, -arm - r, 0.0, zc - r, zc + r + 0.1))


def lost_found(B, x, y, z=0.0, yaw=0.0, w=0.9, h=1.5, d=0.32, seed=0, tag="label_07", solid=False):
    """[wall] The lost property: a small open wooden shelf against the wall with the found things (an umbrella, a hat,
    a pair of mittens, a teddy bear, a bag, a parcel) and a tag on top."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "lost_found")
    for s in (-1, 1):
        p.box(WOOD, s * w / 2 - 0.02, s * w / 2 + 0.02, -d, 0.0, 0.0, h, f="xXyZ")
    p.box(WOOD, -w / 2, w / 2, -0.012, 0.0, 0.05, h, f="y")
    shelves = (0.06, 0.55, 1.02)
    for zs in shelves:
        p.box(WOODL, -w / 2 + 0.02, w / 2 - 0.02, -d + 0.01, -0.012, zs, zs + 0.025, f="yZ")
    p.box(WOOD, -w / 2 - 0.02, w / 2 + 0.02, -d - 0.01, 0.0, h, h + 0.03, f="xXyZ")
    p.card(tag, (-0.2, -d - 0.012, h - 0.12), (0.2, -d - 0.012, h - 0.12), (0.2, -d - 0.012, h - 0.01), (-0.2, -d - 0.012, h - 0.01))
    zb, zm, zt = shelves[0] + 0.025, shelves[1] + 0.025, shelves[2] + 0.025
    # the bottom: a bag and a parcel
    p.loft("CT_PlasterBlue", [kit._ring_rect(-0.38, -0.08, -0.24, -0.06, zb, 0.03), kit._ring_rect(-0.36, -0.1, -0.22, -0.08, zb + 0.24, 0.02)], top=True)
    p.tube("CT_Leather", [(-0.32, -0.15, zb + 0.24), (-0.23, -0.15, zb + 0.36), (-0.14, -0.15, zb + 0.24)], 0.015, 3)
    p.box("CT_Paper", 0.02, 0.36, -0.27, -0.05, zb, zb + 0.16, f="xXyYZ")
    p.box("CT_ConcreteDark", 0.18, 0.2, -0.272, -0.048, zb + 0.16, zb + 0.164, f="Z")
    # the middle: a teddy bear, a pair of mittens
    p.lathe("CT_PlasterYellow", -0.22, -0.15, [(0.0, zm), (0.08, zm + 0.04), (0.07, zm + 0.13), (0.0, zm + 0.16)], 6, top=False)
    p.lathe("CT_PlasterYellow", -0.22, -0.16, [(0.0, zm + 0.15), (0.055, zm + 0.19), (0.0, zm + 0.25)], 6, top=False)
    for k, u in enumerate((0.08, 0.2)):
        p.box("CT_PlasterRed", u - 0.05, u + 0.05, -0.2 + 0.03 * k, -0.08 + 0.03 * k, zm, zm + 0.025, f="xXyYZ")
    # the top: a hat and an umbrella lying along it
    p.lathe("CT_ConcreteDark", 0.18, -0.15, [(0.13, zt), (0.08, zt + 0.02), (0.075, zt + 0.1), (0.0, zt + 0.11)], 6, top=False)
    p.rod(rnd.choice(("CT_PlasterRed", "CT_Lacquer", "CT_PlasterGreen")), (-0.38, -0.12, zt + 0.03), (-0.0, -0.18, zt + 0.04), 0.05, 5)
    p.tube(WOOD, [(-0.0, -0.18, zt + 0.04), (0.06, -0.19, zt + 0.045), (0.08, -0.15, zt + 0.06)], 0.018, 3)
    return p.done(top=h, pin=(-w / 2 - 0.02, w / 2 + 0.02, -d - 0.01, 0.0, 0.0, h + 0.03))


def shoe_shine(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed", seed=0, solid=False):
    """[wall] A shoe-shine stand against the wall: a wooden platform with a raised leather chair on it, two brass foot
    rests in front, the shiner's low stool, his box of brushes and tins. ~0.9 x 1.1 m, faces -y."""
    p = kit._P(B, x, y, z, yaw, "shoe_shine")
    ph = 0.36
    p.bev(WOOD, -0.42, 0.42, -0.62, 0.0, 0.0, ph, b=0.02)
    p.box(BRASS, -0.42, 0.42, -0.625, -0.62, 0.02, 0.05, f="y")
    # the chair on it
    p.cushion(mat, -0.27, 0.27, -0.5, -0.08, ph + 0.42, ph + 0.52)
    p.box(WOOD, -0.25, 0.25, -0.46, -0.12, ph, ph + 0.42, f="xXy")
    p.cushion(mat, -0.27, 0.27, -0.1, 0.0, ph + 0.52, ph + 1.08)
    for s in (-1, 1):
        p.box(WOOD, s * 0.3 - 0.03, s * 0.3 + 0.03, -0.48, -0.02, ph + 0.68, ph + 0.72, f="xXyYZ")
        p.rod(WOOD, (s * 0.3, -0.44, ph + 0.42), (s * 0.3, -0.44, ph + 0.68), 0.035, 4)
        # a foot rest: a post and a brass shoe form
        p.rod(BRASS, (s * 0.12, -0.75, ph * 0.0), (s * 0.12, -0.75, 0.3), 0.025, 4)
        p.box(BRASS, s * 0.12 - 0.045, s * 0.12 + 0.045, -0.86, -0.66, 0.3, 0.34, f="xXyYZ")
    # the shiner's stool and his box
    p.lathe(WOOD, 0.58, -0.62, [(0.13, 0.27), (0.14, 0.3), (0.0, 0.305)], 6, top=False)
    for k in range(3):
        a = 2 * math.pi * k / 3 + 0.4
        p.rod(WOOD, (0.58 + 0.05 * math.cos(a), -0.62 + 0.05 * math.sin(a), 0.27), (0.58 + 0.13 * math.cos(a), -0.62 + 0.13 * math.sin(a), 0.0), 0.025, 3)
    p.box(WOOD, -0.71, -0.45, -0.5, -0.3, 0.0, 0.18, f="xXyYZ")
    p.box(WOOD, -0.59, -0.57, -0.5, -0.3, 0.18, 0.28, f="xXyY")
    p.box("CT_ConcreteDark", -0.69, -0.61, -0.48, -0.35, 0.18, 0.22, f="xXyYZ")
    p.lathe("CT_PlasterRed", -0.5, -0.4, [(0.035, 0.18), (0.035, 0.2), (0.0, 0.2)], 6, top=False)
    return p.done(footprint=(-0.72, 0.72, -0.9, 0.0))


def newspaper_bundle(B, x, y, z=0.0, yaw=0.0, n=1, cell="news_0", solid=False):
    """[prop] A bundle of the day's newspapers tied with string (n stacked, the top one's front page up)."""
    p = kit._P(B, x, y, z, yaw, "newspaper_bundle")
    p.kind = "prop"
    w, d = 0.42, 0.3
    hz = 0.16
    for k in range(n):
        z0 = k * hz
        p.box("CT_Paper", -w / 2, w / 2, -d / 2, d / 2, z0, z0 + hz - 0.003, f="xXyY")
        p.box("CT_ConcreteDark", -0.008, 0.008, -d / 2 - 0.003, d / 2 + 0.003, z0, z0 + hz, f="yY")
    zt = n * hz - 0.003
    p.card(cell, (-w / 2, -d / 2, zt), (w / 2, -d / 2, zt), (w / 2, d / 2, zt), (-w / 2, d / 2, zt))
    p.box("CT_ConcreteDark", -0.008, 0.008, -d / 2, d / 2, zt + 0.002, zt + 0.006, f="Z")
    return p.done(top=zt)


def flower_buckets(B, x, y, z=0.0, yaw=0.0, n=3, seed=0, stool=True, solid=False):
    """The flower seller's zinc buckets on the floor (each a bunch: leaves and coloured heads) and her stool."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "flower_buckets")
    cols = ["CT_PlasterRed", "CT_PlasterPink", "CT_PlasterYellow", "CT_TileWhite", "CT_PlasterBlue"]
    for k in range(n):
        u = (k - (n - 1) / 2) * 0.32 - (0.15 if stool else 0.0)
        p.lathe("CT_Aluminium", u, 0, [(0.1, 0.0), (0.13, 0.28), (0.135, 0.29)], 6, top=False, bottom=False)
        p.lathe("CT_Leaf", u, 0, [(0.11, 0.26), (0.14, 0.42), (0.07, 0.5)], 5, top=False)
        col = cols[(k + seed) % len(cols)]
        for j in range(4):
            a = 2 * math.pi * j / 4 + rnd.uniform(-0.4, 0.4)
            rr = rnd.uniform(0.04, 0.09)
            p.lathe(col, u + rr * math.cos(a), rr * math.sin(a), [(0.0, 0.48), (0.045, 0.53), (0.0, 0.57)], 4,
                    top=False, a0=rnd.uniform(0, 1))
    if stool:
        u = (n / 2) * 0.32 + 0.12 - 0.15
        p.lathe(WOOD, u, 0.05, [(0.15, 0.42), (0.16, 0.45), (0.0, 0.455)], 6, top=False)
        for k in range(3):
            a = 2 * math.pi * k / 3 + 0.3
            p.rod(WOOD, (u + 0.06 * math.cos(a), 0.05 + 0.06 * math.sin(a), 0.42), (u + 0.15 * math.cos(a), 0.05 + 0.15 * math.sin(a), 0.0), 0.025, 3)
        return p.done(footprint=(-n * 0.16 - 0.15, (n / 2) * 0.32 + 0.15, -0.15, 0.2))
    return p.done(footprint=(-n * 0.16, n * 0.16, -0.15, 0.2))


def umbrella_bin(B, x, y, z=0.0, yaw=0.0, n=2, seed=0, solid=False):
    """A tall enamel umbrella bin with a couple of folded umbrellas and a walking stick."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "umbrella_bin")
    p.lathe("CT_SteelRed", 0, 0, [(0.12, 0.0), (0.13, 0.5), (0.14, 0.52)], 6, top=False)
    p.lathe("CT_ConcreteDark", 0, 0, [(0.125, 0.45), (0.0, 0.455)], 6, top=False)
    for k in range(n):
        a = 2 * math.pi * k / n + 0.5
        bx, by = 0.05 * math.cos(a), 0.05 * math.sin(a)
        tx, ty = bx * 2.2 + rnd.uniform(-0.02, 0.02), by * 2.2
        mat = ("CT_ConcreteDark", "CT_PlasterBlue", "CT_PlasterRed")[(k + seed) % 3]
        p.lathe(mat, bx, by, [(0.01, 0.1), (0.035, 0.5), (0.018, 0.74)], 5, top=False)
        p.tube(WOOD, [(bx * 1.2, by * 1.2, 0.74), (tx, ty, 0.9), (tx + 0.05, ty, 0.92), (tx + 0.07, ty, 0.87)], 0.02, 3)
    return p.done(footprint=(-0.14, 0.14, -0.14, 0.14))


def coat_hook(B, x, y, z=0.0, yaw=0.0, zc=1.75, coat="CT_PlasterGrey", hat=True, solid=False):
    """[wall] A brass hook rail with a coat hung on it (and a hat over it): the staff's things by their place."""
    p = kit._P(B, x, y, z, yaw, "coat_hook")
    p.kind = "wall"
    p.box(WOOD, -0.25, 0.25, -0.025, 0.0, zc - 0.04, zc + 0.04, f="xXyZz")
    for u in (-0.14, 0.14):
        p.rod(BRASS, (u, -0.025, zc), (u, -0.08, zc + 0.03), 0.015, 3)
    # the coat: shoulders, a falling body widening to the hem, a sleeve
    rings = [kit._ring_rect(-0.16, 0.0, -0.1, -0.03, zc - 0.02, 0.02),
             kit._ring_rect(-0.2, 0.04, -0.12, -0.025, zc - 0.25, 0.03),
             kit._ring_rect(-0.24, 0.06, -0.14, -0.02, zc - 0.95, 0.03)]
    p.loft(coat, rings, top=True, bottom=True)
    p.rod(coat, (-0.2, -0.12, zc - 0.12), (-0.23, -0.15, zc - 0.62), 0.07, 4)
    if hat:
        p.lathe("CT_ConcreteDark", 0.14, -0.09, [(0.11, zc - 0.02), (0.11, zc - 0.005), (0.07, zc), (0.065, zc + 0.08), (0.0, zc + 0.09)], 7, top=False)
    return p.done(pin=(-0.25, 0.25, -0.15, 0.0, zc - 0.95, zc + 0.09))


def door_mat(m, x, y, z, yaw_rad, w=1.4, d=0.9, mat="CT_Rubber", rim="CT_ConcreteDark"):
    """A flat rubber mat at a door, straight into mesh m (no kit item): (x, y) its middle, w along the door."""
    c, s = math.cos(yaw_rad), math.sin(yaw_rad)
    def P(u, v, zz):
        return (x + u * c - v * s, y + u * s + v * c, zz)
    m.face(rim, [P(-w / 2, -d / 2, z + 0.004), P(w / 2, -d / 2, z + 0.004), P(w / 2, d / 2, z + 0.004), P(-w / 2, d / 2, z + 0.004)])
    m.face(mat, [P(-w / 2 + 0.05, -d / 2 + 0.05, z + 0.008), P(w / 2 - 0.05, -d / 2 + 0.05, z + 0.008),
                 P(w / 2 - 0.05, d / 2 - 0.05, z + 0.008), P(-w / 2 + 0.05, d / 2 - 0.05, z + 0.008)])


def globe_pendant(B, x, y, ceiling, drop=0.8, r=0.09, mat="CT_Opal", solid=False):
    """[ceiling] A small glass globe on a cord (a cheap decor lamp: no light; the buffet's string of them)."""
    p = kit._P(B, x, y, ceiling, 0.0, "globe_pendant")
    p.kind = "ceiling"
    p.rod(STEEL, (0, 0, 0.0), (0, 0, -drop + r * 2 + 0.03), 0.008, 3)
    zb = -drop
    p.cyl(BRASS, 0, 0, zb + 2 * r - 0.01, zb + 2 * r + 0.03, 0.025, 4, top=False)
    p.lathe(mat, 0, 0, [(0.0, zb), (r * 0.8, zb + r * 0.45), (r * 0.8, zb + r * 1.5), (0.02, zb + 2 * r)], 5, top=False)
    return p.done(pin=(-r, r, -r, r, -drop, 0.0))


# ------------------------------------------------------------------------------------------------ personal things
def thermos(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed", solid=False):
    """[prop] A Soviet vacuum flask: painted body, aluminium shoulder and the cup as the lid."""
    p = kit._P(B, x, y, z, yaw, "thermos")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.045, 0.0), (0.05, 0.02), (0.05, 0.24)], 7, top=False)
    p.lathe("CT_Aluminium", 0, 0, [(0.05, 0.24), (0.035, 0.27), (0.04, 0.33), (0.0, 0.335)], 7, top=False)
    return p.done()


def mug(B, x, y, z=0.0, yaw=0.0, mat="CT_TileWhite", solid=False):
    """[prop] An enamel mug with a handle, tea in it."""
    p = kit._P(B, x, y, z, yaw, "mug")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.038, 0.0), (0.04, 0.09)], 6, top=False, bottom=False)
    p.lathe("CT_Leather", 0, 0, [(0.037, 0.075), (0.0, 0.076)], 6, top=False)
    p.tube(mat, [(0.04, 0, 0.07), (0.065, 0, 0.065), (0.065, 0, 0.025), (0.04, 0, 0.02)], 0.012, 3)
    return p.done()


def glass_tea(B, x, y, z=0.0, yaw=0.0, solid=False):
    """[prop] A glass of tea in a metal holder (podstakannik) on a saucer, a spoon in it."""
    p = kit._P(B, x, y, z, yaw, "glass_tea")
    p.kind = "prop"
    p.lathe("CT_TileWhite", 0, 0, [(0.07, 0.0), (0.075, 0.008), (0.0, 0.01)], 7, top=False)
    p.lathe("CT_Aluminium", 0, 0, [(0.035, 0.01), (0.04, 0.06)], 6, top=False)
    p.lathe("CT_Leather", 0, 0, [(0.038, 0.06), (0.039, 0.1), (0.0, 0.1)], 6, top=False)
    p.tube("CT_Aluminium", [(0.04, 0, 0.055), (0.065, 0, 0.05), (0.06, 0, 0.02), (0.035, 0, 0.018)], 0.01, 3)
    p.rod("CT_Aluminium", (0.0, 0.01, 0.06), (0.02, 0.03, 0.15), 0.006, 3)
    return p.done()


def pot_plant(B, x, y, z=0.0, yaw=0.0, pot="CT_PlasterRed", kind="flower", seed=0, solid=False):
    """[prop] A small pot on a sill, a desk or a shelf: kind tuft | flower (a geranium: three coloured heads)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "pot_plant")
    p.kind = "prop"
    p.lathe(pot, 0, 0, [(0.045, 0.0), (0.065, 0.11), (0.07, 0.12)], 6, top=False)
    p.lathe("CT_Wood", 0, 0, [(0.066, 0.105), (0.0, 0.108)], 6, top=False)
    for k in range(5):
        a = 2 * math.pi * k / 5 + rnd.uniform(-0.3, 0.3)
        h = rnd.uniform(0.12, 0.22)
        tip = (0.12 * math.cos(a), 0.12 * math.sin(a), 0.1 + h)
        base = [(0.02 * math.cos(a + 1.6), 0.02 * math.sin(a + 1.6), 0.1), (0.02 * math.cos(a - 1.6), 0.02 * math.sin(a - 1.6), 0.1), tip]
        two_sided(p, "CT_Leaf", base)
    if kind == "flower":
        col = rnd.choice(("CT_PlasterRed", "CT_PlasterPink", "CT_SteelRed"))
        for k in range(3):
            a = 2 * math.pi * k / 3 + 0.4
            p.lathe(col, 0.05 * math.cos(a), 0.05 * math.sin(a), [(0.0, 0.25), (0.04, 0.28), (0.0, 0.31)], 4, top=False)
    return p.done(footprint=(-0.07, 0.07, -0.07, 0.07))


def cardigan(B, x, y, z, yaw=0.0, mat="CT_PlasterGreen", w=0.36, hang=0.3, solid=False):
    """[prop] A knitted cardigan hung over a chair back or a stool: (x, y, z) = the top of what it hangs over."""
    p = kit._P(B, x, y, z, yaw, "cardigan")
    p.kind = "hung"
    t = 0.03
    p.box(mat, -w / 2, w / 2, -t - 0.02, -0.02, -hang, 0.01)
    p.box(mat, -w / 2, w / 2, 0.02, 0.02 + t, -hang * 0.8, 0.01)
    p.box(mat, -w / 2, w / 2, -0.02 - t, 0.02 + t, 0.0, 0.025, f="xXyYZ")
    for s in (-1, 1):
        p.rod(mat, (s * (w / 2 - 0.04), -0.05, -0.02), (s * (w / 2 - 0.02), -0.08, -hang - 0.1), 0.05, 4)
    return p.done()


def knitting(B, x, y, z, yaw=0.0, mat="CT_PlasterRed", solid=False):
    """[prop] A ball of wool and a half-knitted piece on two needles."""
    p = kit._P(B, x, y, z, yaw, "knitting")
    p.kind = "prop"
    p.lathe(mat, 0.12, 0.0, [(0.0, 0.0), (0.05, 0.02), (0.05, 0.06), (0.0, 0.08)], 6, top=False)
    p.box(mat, -0.12, 0.05, -0.07, 0.05, 0.0, 0.015)
    p.rod("CT_Aluminium", (-0.15, -0.02, 0.012), (0.12, 0.03, 0.03), 0.006, 3)
    p.rod("CT_Aluminium", (-0.14, 0.04, 0.012), (0.1, -0.06, 0.025), 0.006, 3)
    return p.done()


def stool(B, x, y, z=0.0, yaw=0.0, h=0.62, mat=WOODL, solid=False):
    """A tall wooden stool (the attendant's, behind or beside her desk): a round seat on three splayed legs, a ring."""
    p = kit._P(B, x, y, z, yaw, "stool")
    p.lathe(mat, 0, 0, [(0.16, h - 0.035), (0.17, h - 0.01), (0.0, h)], 7, top=False, bottom=True)
    for k in range(3):
        a = 2 * math.pi * k / 3 + 0.5
        p.rod(WOOD, (0.07 * math.cos(a), 0.07 * math.sin(a), h - 0.03), (0.18 * math.cos(a), 0.18 * math.sin(a), 0.0), 0.03, 3)
    return p.done(top=h, footprint=(-0.19, 0.19, -0.19, 0.19))


def radio_small(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterBlue", solid=False):
    """[prop] A small transistor radio (Selga) with its leather case strap and the aerial up."""
    p = kit._P(B, x, y, z, yaw, "radio_small")
    p.kind = "prop"
    p.bev(mat, -0.11, 0.11, -0.04, 0.04, 0.0, 0.15, b=0.012)
    p.box("CT_ConcreteWhite", -0.09, 0.0, -0.042, -0.04, 0.03, 0.12, f="y")
    p.box(BRASS, 0.02, 0.09, -0.042, -0.04, 0.09, 0.12, f="y")
    p.rod("CT_Aluminium", (0.08, 0.0, 0.15), (0.16, 0.02, 0.42), 0.006, 3)
    return p.done()


def cake_dome(B, x, y, z=0.0, yaw=0.0, solid=False):
    """[prop] A cake on a stand under a glass cover (the cover's rim and knob: glass reads as its brass rim)."""
    p = kit._P(B, x, y, z, yaw, "cake_dome")
    p.kind = "prop"
    p.lathe("CT_TileWhite", 0, 0, [(0.05, 0.0), (0.03, 0.06), (0.15, 0.07), (0.0, 0.08)], 7, top=False)
    p.lathe("CT_PlasterPink", 0, 0, [(0.11, 0.08), (0.11, 0.15)], 7, top=False)
    p.lathe("CT_TileWhite", 0, 0, [(0.112, 0.15), (0.0, 0.17)], 7, top=False)
    p.lathe(BRASS, 0, 0, [(0.155, 0.075), (0.155, 0.09)], 7, top=False)
    p.lathe(BRASS, 0, 0, [(0.0, 0.3), (0.02, 0.31), (0.0, 0.34)], 5, top=False)
    return p.done(top=0.34)


def fruit_bowl(B, x, y, z=0.0, yaw=0.0, fill=("CT_PlasterYellow", "CT_PlasterRed"), solid=False):
    """[prop] A shallow bowl of oranges and apples."""
    p = kit._P(B, x, y, z, yaw, "fruit_bowl")
    p.kind = "prop"
    p.lathe("CT_TileWhite", 0, 0, [(0.05, 0.0), (0.13, 0.05), (0.14, 0.06)], 7, top=False, bottom=True)
    for k, (u, v) in enumerate(((-0.05, -0.03), (0.05, -0.02), (0.0, 0.05), (0.0, -0.0))):
        zz = 0.03 if k < 3 else 0.08
        p.lathe(fill[k % len(fill)], u, v, [(0.0, zz), (0.04, zz + 0.035), (0.0, zz + 0.07)], 5, top=False, a0=k)
    return p.done()


def papers(B, x, y, z, yaw=0.0, n=3, seed=0, cells=("paper_typed", "paper_letter", "notice_0"), solid=False):
    """[prop] A few loose sheets on a desk, fanned (atlas paper cells), 2 mm apart."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "papers")
    p.kind = "prop"
    for k in range(n):
        a = math.radians(rnd.uniform(-14, 14))
        c, s = math.cos(a), math.sin(a)
        du, dv = rnd.uniform(-0.04, 0.04), rnd.uniform(-0.03, 0.03)
        zz = 0.002 * (k + 1)
        pts = [(du + u * c - v * s, dv + u * s + v * c, zz) for u, v in ((-0.105, -0.148), (0.105, -0.148), (0.105, 0.148), (-0.105, 0.148))]
        p.card(cells[k % len(cells)], *pts)
    return p.done()


# ------------------------------------------------------------------------------------------------ round 5: the floor
# and the walls of a hall a traveller remembers (terrazzo bays, a compass star, a mural with its picture light)
def atlas_quad(m, cell, pts, rect=None, turn=0):
    """One atlas cell (or a part of it: rect = (a0, b0, a1, b1) fractions) over the quad pts (CCW seen from its front),
    straight into mesh m. turn: quarter turns of the picture on the quad."""
    u0, v0, u1, v1 = kit._uvrect(cell)
    if rect:
        a0, b0, a1, b1 = rect
        u0, u1, v0, v1 = u0 + (u1 - u0) * a0, u0 + (u1 - u0) * a1, v0 + (v1 - v0) * b0, v0 + (v1 - v0) * b1
    uv = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
    k = turn % 4
    uv = uv[k:] + uv[:k]
    m.face(kit.ATLAS_SLOT, list(pts), uv)


def compass_star(m, x, y, z, r, rot=0.0, ring="CT_ConcreteDark", field="CT_Stone", light="CT_Brass", dark="CT_Lacquer",
                 short="CT_PlasterRed"):
    """A compass rose set in the floor (flat, faces up): a dark ring, a pale field, eight points (the four long ones in
    brass, lit and shaded halves; the four short ones coloured), a brass boss. ~60 triangles; three layers 1 mm apart."""
    n = 16
    for k in range(n):
        a0, a1 = rot + 2 * math.pi * k / n, rot + 2 * math.pi * (k + 1) / n
        c0, s0, c1, s1 = math.cos(a0), math.sin(a0), math.cos(a1), math.sin(a1)
        m.face(ring, [(x + c0 * r * 0.86, y + s0 * r * 0.86, z), (x + c0 * r, y + s0 * r, z), (x + c1 * r, y + s1 * r, z),
                      (x + c1 * r * 0.86, y + s1 * r * 0.86, z)])
        m.face(field, [(x, y, z), (x + c0 * r * 0.86, y + s0 * r * 0.86, z), (x + c1 * r * 0.86, y + s1 * r * 0.86, z)])
    # a thin brass line inside the ring
    for k in range(n):
        a0, a1 = rot + 2 * math.pi * k / n, rot + 2 * math.pi * (k + 1) / n
        c0, s0, c1, s1 = math.cos(a0), math.sin(a0), math.cos(a1), math.sin(a1)
        m.face(light, [(x + c0 * r * 0.8, y + s0 * r * 0.8, z + 0.001), (x + c0 * r * 0.83, y + s0 * r * 0.83, z + 0.001),
                       (x + c1 * r * 0.83, y + s1 * r * 0.83, z + 0.001), (x + c1 * r * 0.8, y + s1 * r * 0.8, z + 0.001)])
    zz = z + 0.002
    for k in range(8):
        a = rot + math.pi / 4 * k
        L = r * (0.95 if k % 2 == 0 else 0.55)
        wdt = r * (0.16 if k % 2 == 0 else 0.12)
        tip = (x + math.cos(a) * L, y + math.sin(a) * L, zz + (0.0 if k % 2 == 0 else -0.0005))
        lft = (x + math.cos(a + math.pi / 2) * wdt, y + math.sin(a + math.pi / 2) * wdt, tip[2])
        rgt = (x + math.cos(a - math.pi / 2) * wdt, y + math.sin(a - math.pi / 2) * wdt, tip[2])
        c = (x, y, tip[2])
        if k % 2 == 0:
            m.face(light, [c, rgt, tip])
            m.face(dark, [c, tip, lft])
        else:
            m.face(short, [c, rgt, tip])
            m.face(dark, [c, tip, lft])
    bz = zz + 0.001
    m.face(light, [(x + math.cos(rot + 2 * math.pi * k / 8) * r * 0.07, y + math.sin(rot + 2 * math.pi * k / 8) * r * 0.07, bz)
                   for k in range(8)])


def picture_light(B, x, y, z=0.0, yaw=0.0, w=1.2, zc=2.6, arm=0.32, solid=False):
    """[wall] A gallery picture light over a mural: two brass arms out of the wall and a long brass hood with an opal
    strip under it (decor: the hall's real lamp is a halls.json entry)."""
    p = kit._P(B, x, y, z, yaw, "picture_light")
    p.kind = "wall"
    for u in (-w * 0.35, w * 0.35):
        p.box(BRASS, u - 0.03, u + 0.03, -0.015, 0.0, zc - 0.05, zc + 0.05, f="xXyZz")
        p.rod(BRASS, (u, -0.01, zc), (u, -arm + 0.04, zc - 0.05), 0.012, 3)
    p.bev(BRASS, -w / 2, w / 2, -arm - 0.05, -arm + 0.05, zc - 0.09, zc - 0.03, b=0.01)
    p.face("CT_Opal", [(-w / 2 + 0.03, -arm + 0.035, zc - 0.092), (w / 2 - 0.03, -arm + 0.035, zc - 0.092),
                       (w / 2 - 0.03, -arm - 0.035, zc - 0.092), (-w / 2 + 0.03, -arm - 0.035, zc - 0.092)])
    return p.done(pin=(-w / 2, w / 2, -arm - 0.05, 0.0, zc - 0.1, zc + 0.05))


def bench_cushion(B, x, y, z, yaw=0.0, w=0.9, mat="CT_PlasterRed", solid=False):
    """[prop] A long knitted seat pad left on a bench or a row of seats (somebody's own, brought from home)."""
    p = kit._P(B, x, y, z, yaw, "bench_cushion")
    p.kind = "prop"
    p.bev(mat, -w / 2, w / 2, -0.17, 0.17, 0.0, 0.035, b=0.012)
    return p.done()


def sconce(B, x, y, z=0.0, yaw=0.0, zc=2.2, mat="CT_Opal", solid=False):
    """[wall] A wall sconce on a pilaster: a brass back plate and arm, an opal tulip shade (decor: glows, no light)."""
    p = kit._P(B, x, y, z, yaw, "sconce")
    p.kind = "wall"
    p.bev(BRASS, -0.045, 0.045, -0.018, 0.0, zc - 0.11, zc + 0.05, b=0.008)
    p.rod(BRASS, (0.0, -0.015, zc - 0.06), (0.0, -0.13, zc - 0.02), 0.012, 3)
    p.lathe(BRASS, 0.0, -0.15, [(0.025, zc - 0.03), (0.03, zc - 0.005)], 4, top=False)
    p.lathe(mat, 0.0, -0.15, [(0.02, zc - 0.01), (0.07, zc + 0.06), (0.085, zc + 0.14)], 6, top=False)
    return p.done(pin=(-0.09, 0.09, -0.24, 0.0, zc - 0.11, zc + 0.14))
