"""Street furniture round the doors of a building: add_surrounds(B, ...) is called at the END of build().

For every street entrance (B.entrances of kind "street"/"shop" standing at ground level) it lays out, in the frame of
the door (t = along the wall to the viewer's right, d = out of the wall):
  * a paving apron (CT_Paving, 3 cm proud) in front of the door, edged with a dark concrete kerb, a cast-stone sill
    across the doorway and a steel foot grate set flush in the apron past the leaf's sweep,
  * a house number plate (navy enamel, a white rim, the number in white strokes) on the wall beside the door,
  * a yard bench (cast-iron side frames, timber seat and back slats; a "bench" spot is added), a bike rack of four
    bent-tube hoops on a sleeper, a cast-concrete tulip urn for litter,
  * a lamp post (tapered concrete or steel pole on its base, a steel swan neck, a dished shade over an opal bowl that
    glows: CT_Opal) with a real B.lamp(kind "lobby", radius 10),
  * two concrete flower vases with a clipped shrub, a pair of clipped hedges (rounded, lumpy, ends rounded off).
The round shapes come from streetkit.py (lathes, bent tubes, lofts, metre UVs).
Each item tries several lateral positions and is skipped if it would leave `bounds`, overlap an earlier item, or
touch a vertical face of the building already in B.m / B.detail (posts, walls, railings, steps): nothing blocks the
door or the building's own details. Solid things people walk around get a cheap core in B.m (its collision is exact):
the poles, a six-sided core in each vase, an octagonal one in each hedge; everything seen goes into B.detail.

Parameters: bounds = (x0, x1, y0, y1) the area the furniture may occupy (default: the footprint's x range, y from
0.3 m to the footprint's far edge); kinds = entrance kinds that get a surround; entrances = list of entrance ids to
restrict to; max_z = highest door level that gets a surround (0.2 = street level only); seed = layout variation (which side gets what); gap = lateral distance of the first side items from the
door centre (3.6 m clears a 4 m canopy); max_lamps; hedges / bikes / benches flags.
Material requests: none.
"""
import math
import random

from citykit import box
import streetkit as K

STEEL, WOOD = "CT_Steel", "CT_Wood"


class _Frame:
    """Door frame: local (t, d) -> world (x, y); yaw snapped to a multiple of 90 deg so boxes stay axis-aligned."""

    def __init__(self, ent):
        self.yaw = (round(ent["yaw"] / 90.0) * 90) % 360
        a = math.radians(self.yaw)
        self.o = (round(math.sin(a)), -round(math.cos(a)))      # outward
        self.r = (round(math.cos(a)), round(math.sin(a)))       # to the viewer's right
        self.p = (ent["pos"][0], ent["pos"][1])
        self.z = ent["pos"][2]

    def local(self, t, d, z):
        """(t, d, z) in the door's frame -> the building's (x, y, z)."""
        x, y = self.xy(t, d)
        return (x, y, self.z + z)

    def xy(self, t, d):
        return (self.p[0] + self.r[0] * t + self.o[0] * d, self.p[1] + self.r[1] * t + self.o[1] * d)

    def rect(self, t0, t1, d0, d1):
        (xa, ya), (xb, yb) = self.xy(t0, d0), self.xy(t1, d1)
        return (min(xa, xb), max(xa, xb), min(ya, yb), max(ya, yb))

    def box(self, mesh, mat, t0, t1, d0, d1, z0, z1, faces="all"):
        x0, x1, y0, y1 = self.rect(t0, t1, d0, d1)
        box(mesh, mat, x0, x1, y0, y1, self.z + z0, self.z + z1, faces=faces)


def _overlap(a, b, m=0.0):
    return a[0] < b[1] + m and b[0] < a[1] + m and a[2] < b[3] + m and b[2] < a[3] + m


def _obstacles(B):
    """xy bounding boxes of the building's vertical faces that reach the pedestrian zone (z < 1.6 and > 0.12)."""
    out = set()
    for mesh in (B.m, B.detail):
        V = mesh.verts
        for _, idx, _ in mesh.faces:
            zs = [V[i][2] for i in idx]
            if max(zs) - min(zs) < 0.05 or min(zs) > 1.6 or max(zs) < 0.12:
                continue
            xs = [V[i][0] for i in idx]
            ys = [V[i][1] for i in idx]
            out.add((round(min(xs), 2), round(max(xs), 2), round(min(ys), 2), round(max(ys), 2)))
    return list(out)


def add_surrounds(B, bounds=None, kinds=("street", "shop"), entrances=None, seed=1, gap=3.6, max_lamps=3,
                  hedges=True, bikes=True, benches=True, max_z=0.2):
    rnd = random.Random(seed)
    if bounds is None:
        fx = [p[0] for p in B.footprint] or [-10, 10]
        fy = [p[1] for p in B.footprint] or [3, 12]
        bounds = (min(fx), max(fx), 0.3, max(fy))
    obst = _obstacles(B)
    occ = []                                   # rectangles taken by furniture
    lamps = [0]
    ents = [e for e in B.entrances if e["kind"] in kinds and e["pos"][2] < max_z and (entrances is None or e["id"] in entrances)]

    def free(r, solid=True):
        if r[0] < bounds[0] or r[1] > bounds[1] or r[2] < bounds[2] or r[3] > bounds[3]:
            return False
        if any(_overlap(r, o, 0.15) for o in occ):
            return False
        return not any(_overlap(r, o, 0.12) for o in obst)

    # every door's own way in is kept clear first, so one door's bench or vase never lands in front of the next door
    # (a shop door beside the house door had a bench across it)
    for e in B.entrances:
        if e["pos"][2] < max_z + 0.5:
            fe = _Frame(e)
            hw = max(e.get("width", 1.1), 1.1) / 2 + 0.35
            occ.append(fe.rect(-hw, hw, 0.0, 2.2))
    for ei, e in enumerate(ents):
        fr = _Frame(e)
        sides = [1, -1] if rnd.random() < 0.5 else [-1, 1]
        w = max(e.get("width", 1.1), 1.1)

        def place(w_t, d0, d1, centres, draw):
            for c in centres:
                r = fr.rect(c - w_t / 2, c + w_t / 2, d0, d1)
                if free(r):
                    occ.append(r)
                    draw(c)
                    return c
            return None

        F = fr.local                                  # (t, d, z) -> world, for the round shapes of streetkit
        # ---- apron: paving in front of the door, clipped to the bounds, edged with a cast-stone kerb; a cast-stone
        # sill across the doorway and a steel foot grate set flush in the paving where the leaf has swept past
        r = fr.rect(-1.6, 1.6, 0.0, 2.6)
        r = (max(r[0], bounds[0]), min(r[1], bounds[1]), max(r[2], bounds[2]), min(r[3], bounds[3]))
        if r[1] - r[0] > 1.0 and r[3] - r[2] > 0.6:
            box(B.m, "CT_Paving", r[0], r[1], r[2], r[3], fr.z, fr.z + 0.03, faces="Z")
            box(B.detail, "CT_ConcreteDark", r[0], r[1], r[2], r[3], fr.z, fr.z + 0.03, faces="xXyY")
            for kt0, kt1, kd0, kd1 in ((-1.6, 1.6, 2.5, 2.6), (-1.6, -1.5, 0.0, 2.5), (1.5, 1.6, 0.0, 2.5)):
                k = fr.rect(kt0, kt1, kd0, kd1)
                k = (max(k[0], r[0]), min(k[1], r[1]), max(k[2], r[2]), min(k[3], r[3]))
                if k[1] - k[0] > 0.05 and k[3] - k[2] > 0.05:
                    box(B.detail, "CT_ConcreteDark", k[0], k[1], k[2], k[3], fr.z, fr.z + 0.045)
            sw = w / 2 + 0.12
            fr.box(B.detail, "CT_Stone", -sw, sw, 0.0, 0.3, 0.0, 0.034)
            gw = min(w / 2, 0.55)
            fr.box(B.detail, "CT_ConcreteDark", -gw - 0.03, gw + 0.03, 1.12, 1.82, 0.0, 0.031)
            for i in range(9):
                gd = 1.16 + i * 0.075
                fr.box(B.detail, STEEL, -gw, gw, gd, gd + 0.022, 0.0, 0.036)
            for gt in (-gw, 0.0, gw - 0.02):
                fr.box(B.detail, STEEL, gt, gt + 0.02, 1.15, 1.79, 0.0, 0.034)
        # ---- house number plate on the wall beside the door: a navy enamel plate, a white rim and the number
        for s in sides:
            t = s * (w / 2 + 0.45)
            px, py = fr.xy(t, 0.01)
            if any(o[0] - 0.05 <= px <= o[1] + 0.05 and o[2] - 0.05 <= py <= o[3] + 0.05 for o in obst):
                number_plate(B, fr, t, _house_number(B, e, ei))
                break
        # ---- bench, bin, bike rack, lamp, planters, hedges on the two sides
        if benches:
            def bench(c):
                yard_bench(B.detail, F, c)
                x, y = fr.xy(c, 0.75)
                B.spot("sbench_%s_%d" % (e["id"], len(B.spots)), "bench", (x, y, fr.z), fr.yaw)
            place(1.8, 0.4, 1.0, [s * g for g in (gap, gap + 1.6, gap + 3.2) for s in sides], bench)

        def lamp(c):
            concrete = (ei + int(c)) % 2 == 1
            door_lamp(B, F, c, concrete)
            hx, hy = fr.xy(c, 1.35)
            # aim: out of the wall and steeply down, ~54 degrees under the horizon (the game's spot light for it lights the street and
            # the door under it, not the rooms behind the wall: tools/city/lamp_data.py POLE_DOWN)
            ox, oy = fr.o
            B.lamp((hx, hy, fr.z + 4.3), lumens=1100, colour="#FFD9A8", kind="lobby", radius=10, fixture=False,
                   aim=(ox, oy, -1.38))
            lamps[0] += 1
        if lamps[0] < max_lamps:
            place(0.5, 0.6, 1.2, [s * g for g in (gap, gap + 1.0, gap + 2.0, gap + 3.0) for s in reversed(sides)], lamp)

        def binf(c):
            urn(B.detail, F, c, 0.5)
        place(0.5, 0.25, 0.75, [s * g for g in (2.6, 3.0, gap + 0.9, gap + 2.5) for s in sides], binf)

        if bikes:
            def rack(c):
                bike_rack(B.detail, F, fr, c)
            place(2.4, 0.3, 1.2, [s * g for g in (gap + 2.6, gap + 4.3, gap + 6.0, gap + 8.0) for s in reversed(sides)], rack)

        def planter(c):
            vase(B, F, c, 0.75, seed=seed * 131 + ei * 17 + int(c * 10))
        for g in (gap - 1.5 if gap > 3 else gap + 1.0, gap + 5.5):
            place(0.8, 0.35, 1.15, [s * g for s in sides] + [s * (g + 1.2) for s in sides], planter)

        if hedges:
            def hedge(c):
                clipped_hedge(B.detail, B.m, F, c, 0.75, 3.2, 0.6, 0.65, seed=seed * 71 + ei * 13 + int(c * 10))
            for g in (gap + 4.5, gap + 8.5):
                place(3.2, 0.45, 1.05, [s * (g + 1.6) for s in sides], hedge)


# ------------------------------------------------------------------------------------------------ the furniture
# Each piece is drawn in the door's frame through F(t, d, z) (t along the wall to the right, d out of it, z up from the
# threshold), centred at t = c on the same footprint the layout above reserved for it.

def yard_bench(m, F, c):
    """The yard bench: two cast-iron side frames (a curved front leg, the rear leg running on up as the back stay, a
    seat rail and an armrest on its post) carrying five timber seat slats and three back slats on the stay's slope."""
    for side in (-0.78, 0.78):
        t = c + side
        K.tube(m, STEEL, F, [(t, 0.93, 0.0), (t, 0.915, 0.18), (t, 0.89, 0.40)], 0.021, 6)
        K.tube(m, STEEL, F, [(t, 0.50, 0.0), (t, 0.535, 0.2), (t, 0.55, 0.41), (t, 0.515, 0.62), (t, 0.465, 0.88)], 0.021, 6)
        K.tube(m, STEEL, F, [(t, 0.53, 0.405), (t, 0.93, 0.405)], 0.017, 6)
        K.tube(m, STEEL, F, [(t, 0.535, 0.64), (t, 0.80, 0.655), (t, 0.875, 0.625)], 0.018, 6)
        K.tube(m, STEEL, F, [(t, 0.85, 0.41), (t, 0.855, 0.63)], 0.014, 6)
        for fd in (0.50, 0.93):                                     # cast feet
            K.lathe(m, STEEL, F, t, fd, [(0.035, 0.0), (0.028, 0.018), (0.02, 0.03)], 8)
    for i in range(5):
        d = 0.565 + i * 0.087
        K.bar(m, WOOD, F, (c - 0.95, d, 0.438), (c + 0.95, d, 0.438), 0.074, 0.028, 0.008)
    a, b = (0.548, 0.47), (0.468, 0.87)                             # the back stay's line in (d, z)
    ln = math.hypot(b[0] - a[0], b[1] - a[1])
    up = (0.0, (b[0] - a[0]) / ln, (b[1] - a[1]) / ln)
    for fr_ in (0.3, 0.58, 0.86):
        d = a[0] + (b[0] - a[0]) * fr_ - 0.03
        z = a[1] + (b[1] - a[1]) * fr_
        K.bar(m, WOOD, F, (c - 0.95, d, z), (c + 0.95, d, z), 0.026, 0.088, 0.008, up=up)


def door_lamp(B, F, c, concrete):
    """The lamp by the door: a tapered concrete pole on a plinth ring, or a steel one on a cast base; a steel swan
    neck reaching out over the street (d 0.9 -> 1.35) to a dished shade with an opal bowl under it (the glow)."""
    if concrete:
        rings = []
        for z, r in ((0.0, 0.125), (0.32, 0.12), (4.25, 0.07)):
            rings.append([(c + r * math.cos(math.pi / 4 * k + math.pi / 8), 0.9 + r * math.sin(math.pi / 4 * k + math.pi / 8), z)
                          for k in range(8)])
        K.loft(B.m, "CT_Concrete", F, rings, cap0=False, cap1=True)
        K.lathe(B.m, "CT_ConcreteDark", F, c, 0.9, [(0.2, 0.0), (0.2, 0.16), (0.15, 0.22), (0.12, 0.24)], 12)
        K.lathe(B.detail, STEEL, F, c, 0.9, [(0.082, 4.0), (0.082, 4.18), (0.06, 4.22)], 10)
    else:
        K.lathe(B.m, STEEL, F, c, 0.9, [(0.2, 0.0), (0.2, 0.1), (0.16, 0.14), (0.13, 0.42), (0.09, 0.52), (0.07, 0.58)], 12)
        K.tube(B.m, STEEL, F, [(c, 0.9, 0.55), (c, 0.9, 4.22)], 0.068, 10, r1=0.048)
        for z in (1.2, 2.6):
            K.lathe(B.detail, STEEL, F, c, 0.9, [(0.07, z), (0.074, z + 0.03), (0.066, z + 0.06)], 10)
    neck = [(c, 0.9, 4.0)] + [(c, 1.35 - 0.45 * math.cos(a), 4.2 + 0.45 * math.sin(a))
                             for a in [math.pi / 2 * k / 6 for k in range(7)]]
    K.tube(B.detail, STEEL, F, neck, 0.032, 8)
    K.lathe(B.detail, STEEL, F, c, 1.35, [(0.265, 4.47), (0.262, 4.51), (0.2, 4.58), (0.1, 4.64), (0.045, 4.68), (0.03, 4.71)], 16)
    K.lathe(B.detail, STEEL, F, c, 1.35, [(0.04, 4.63), (0.16, 4.57), (0.25, 4.475)], 16, cap1=False)
    K.lathe(B.detail, "CT_OpalOut", F, c, 1.35, [(0.0, 4.4), (0.11, 4.415), (0.19, 4.45), (0.215, 4.48)], 16, cap1=False)


def urn(m, F, c, d):
    """The Soviet street urn: a cast-concrete tulip on a short stem, its mouth dark inside."""
    K.lathe(m, "CT_Concrete", F, c, d, [(0.17, 0.0), (0.17, 0.06), (0.105, 0.12), (0.09, 0.3), (0.19, 0.42),
                                         (0.245, 0.6), (0.255, 0.7), (0.25, 0.73), (0.215, 0.73), (0.2, 0.6)], 14, cap1=False)
    K.disc(m, "CT_ConcreteDark", F, c, d, 0.6, 0.2, 14)


def bike_rack(m, F, fr, c):
    """Four bent-tube hoops on a low concrete sleeper."""
    for i in range(4):
        t = c - 0.9 + i * 0.6
        pts = [(t, 0.45, 0.02), (t, 0.45, 0.5)] + K.arc((t, 0.75, 0.5), 0.3, math.pi, 0.0, 8, plane=("y", "z"))[1:-1] + \
              [(t, 1.05, 0.5), (t, 1.05, 0.02)]
        K.tube(m, STEEL, F, pts, 0.022, 8)
    fr.box(m, "CT_ConcreteDark", c - 1.1, c + 1.1, 0.33, 1.17, 0.0, 0.025)
    fr.box(m, "CT_ConcreteDark", c - 1.08, c + 1.08, 0.35, 1.15, 0.025, 0.035)


def vase(B, F, c, d, seed=0):
    """The yard's concrete flower vase: a foot, a waisted stem, a flared bowl with a rolled rim, dark earth and a
    clipped shrub over it."""
    K.lathe(B.detail, "CT_Concrete", F, c, d, [(0.24, 0.0), (0.24, 0.07), (0.17, 0.11), (0.13, 0.2), (0.15, 0.27), (0.3, 0.4),
                                              (0.385, 0.52), (0.4, 0.58), (0.395, 0.62), (0.36, 0.625), (0.345, 0.56)], 14, cap1=False)
    K.disc(B.detail, "CT_ConcreteDark", F, c, d, 0.56, 0.35, 14)
    # what people bump into: a coarse six-sided core inside the vase (the shell's collision is exact: keep it cheap)
    K.lathe(B.m, "CT_Concrete", F, c, d, [(0.19, 0.0), (0.19, 0.06), (0.11, 0.13), (0.11, 0.24), (0.25, 0.4), (0.31, 0.54)], 6)
    rnd = random.Random(seed)
    K.blob(B.detail, "CT_Shrub", F, (c, d, 0.55), (0.3 + rnd.uniform(-0.03, 0.03), 0.3, 0.3 + rnd.uniform(0, 0.08)),
           seed=seed, rows=8, segs=14, lump=0.2)


def clipped_hedge(m, solid, F, c, d, length, depth, height, seed=0):
    """A clipped hedge: a rounded section (flat top, soft shoulders) swelling and dipping a little along its run,
    its ends rounded off."""
    rnd = random.Random(seed)
    prof = K.rrect(depth, height, 0.16, 3)                  # (d, z) round (0, 0)
    ph = [rnd.uniform(0, 2 * math.pi) for _ in range(4)]
    n = max(4, int(length / 0.15))
    rings = []
    for i in range(n + 1):
        u = i / n
        t = c - length / 2 + length * u
        end = min(u, 1 - u) * length                        # metres from the nearer end
        shrink = 1.0 - 0.18 * max(0.0, 1 - end / 0.25) ** 2
        ring = []
        for k, (pd, pz) in enumerate(prof):
            z = pz + height / 2
            lump = 0.03 * math.sin(9.0 * t + ph[0] + 1.7 * k) + 0.018 * math.sin(23.0 * t + ph[1] + 2.9 * k) + \
                rnd.uniform(-0.012, 0.012)
            grow = shrink + (lump / max(depth, 0.1) if z > 0.08 else 0.0)
            ring.append((t, d + pd * grow, max(0.0, z * (shrink if z > 0.08 else 1.0) + (lump * 0.5 if z > height * 0.6 else 0.0))))
        rings.append(ring)
    K.loft(m, "CT_Shrub", F, rings, cap0=True, cap1=True)
    # what people bump into: an octagonal core a few centimetres inside the clipped surface
    core = [(dd * (depth / 2 - 0.06), z) for dd, z in ((-1, 0.0), (1, 0.0), (1, height - 0.22), (0.55, height - 0.1),
                                                        (-0.55, height - 0.1), (-1, height - 0.22))]
    rings = [[(t, d + pd, pz) for pd, pz in core] for t in (c - length / 2 + 0.08, c + length / 2 - 0.08)]
    K.loft(solid, "CT_Shrub", F, rings)


# the seven segments of a digit: (x0, z0, x1, z1) in a 1 x 2 cell, a..g
_SEG = {"a": (0, 2, 1, 2), "b": (1, 1, 1, 2), "c": (1, 0, 1, 1), "d": (0, 0, 1, 0), "e": (0, 0, 0, 1), "f": (0, 1, 0, 2),
        "g": (0, 1, 1, 1)}
_DIGITS = {"0": "abcdef", "1": "bc", "2": "abged", "3": "abgcd", "4": "fgbc", "5": "afgcd", "6": "afgedc", "7": "abc",
           "8": "abcdefg", "9": "abcdfg"}


def _house_number(B, e, ei):
    h = 0
    for ch in "%s/%s" % (B.type, e["id"]):
        h = (h * 131 + ord(ch)) % 1000003
    return 1 + (h + ei) % 47


def number_plate(B, fr, t, number):
    """The house number plate: a navy enamel plate with a white rim and the number in white strokes (digits are the
    same in every language, so no words go into a texture)."""
    W_, H_ = 0.36, 0.24
    z0 = 1.64
    fr.box(B.detail, "CT_ShipNavy", t - W_ / 2, t + W_ / 2, 0.0, 0.022, z0, z0 + H_)
    rim = 0.014
    for a in ((t - W_ / 2 + 0.012, t + W_ / 2 - 0.012, z0 + 0.012, z0 + 0.012 + rim),
              (t - W_ / 2 + 0.012, t + W_ / 2 - 0.012, z0 + H_ - 0.012 - rim, z0 + H_ - 0.012),
              (t - W_ / 2 + 0.012, t - W_ / 2 + 0.012 + rim, z0 + 0.012, z0 + H_ - 0.012),
              (t + W_ / 2 - 0.012 - rim, t + W_ / 2 - 0.012, z0 + 0.012, z0 + H_ - 0.012)):
        fr.box(B.detail, "CT_FrameWhite", a[0], a[1], 0.022, 0.026, a[2], a[3])
    s = str(number)
    cw, ch, st, gap = 0.055, 0.06, 0.016, 0.03            # a digit is cw wide and 2 * ch tall
    total = len(s) * cw + (len(s) - 1) * gap
    # t runs to the right of someone facing the wall, so the digits read left to right with t
    for i, chr_ in enumerate(s):
        x0 = t - total / 2 + i * (cw + gap)
        for sg in _DIGITS[chr_]:
            a0, b0, a1, b1 = _SEG[sg]
            u0, u1 = x0 + a0 * cw - st / 2, x0 + a1 * cw + st / 2
            v0, v1 = z0 + H_ / 2 - ch + b0 * ch - st / 2, z0 + H_ / 2 - ch + b1 * ch + st / 2
            fr.box(B.detail, "CT_FrameWhite", u0, u1, 0.022, 0.027, v0, v1)
