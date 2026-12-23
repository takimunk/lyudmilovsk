"""Private pieces of the department store's "leap" pass (department_store only), on top of interior_kit's piece builder
(kit._P: (x, y) = the middle of the footprint on the floor z, yaw 0 faces -y; [wall] pieces: (x, y) = the point on the
wall face at the middle of the back). Every piece is cheap on purpose: goods are packed as runs of one product (one box
for the run, the product's labels as atlas cards on its facings), never one mesh per tin. Only existing CT_* slots and
atlas cells; nothing here adds a material the store's detail mesh does not already carry.

    import _storekit as st
    st.wall_run(B, -22.1, 17.6, 0.03, 90.0, n=7, kinds=["packs", "tins", ...], back="CT_PlasterGreen")

Pieces:
  wall_run        [wall] n bays of tall shelving full to the top (goods kinds below), coloured backs, a cornice in the
                  department's colour with the department's sign card on it; one collision board (solid=True)
  gondola         free-standing double-sided shelf with goods on both faces, end panels with a price card, a header
                  strip; solid
  glass_counter   perfume / haberdashery counter: wooden plinth, brass-framed glass case, velvet bed, a glass shelf,
                  bottles, ribbon reels, button cards; solid
  bolt_rack       slanted rack of fabric bolts standing up, the fabric (atlas fabric_*) shown on each bolt; solid
  crockery_pyramid  round three-tier stand with plate stacks, cups and teapots climbing to a top piece
  festive_pyramid   tiers of gift boxes and tins wrapped round a column, a brass crown and a red star (kind column)
  dept_board      [ceiling] a big department board hung on two rods: a coloured box with the sign card on both faces
  vitrine         [wall] a lit glass display window built out of the wall, facing into the hall
  queue_posts     chrome posts with brass tops and a red velvet rope sagging between them
  garment_rail    a cheap rail of hanging garments (straight or round)
  rug_rack        a frame of rugs hung over rails (atlas rug_* both faces)
  rocking_horse, teddy, ladder (a library ladder on a rail), podium_round (stepped round podium)
  medallion       [flat] a round floor inlay (brass rings, a red star)
  tiled_floor     [flat] a field of atlas pattern tiles (terrazzo tile_7, checker tile_2...) with an optional border
  panel_parquet, plank_floor, terrazzo_band  [flat] floor zones (rects_minus cuts holes for zones already laid)
Round 4 (the first floor's sports and café):
  ski_rack        [wall] pairs of skis standing in a wall rack, poles between them
  sledge          a child's sledge (steel runners, two-colour slats, back rail, rope)
  ball_nets       [wall] balls hanging in string bags from a peg rail;  ball_bin  a wire bin of balls;  ball (helper)
  racket_board    [wall] a pegboard of tennis and badminton rackets, shuttlecocks and a tin of balls
  tent            a ridge tent pitched for show (door open on a sleeping bag), guy lines;  rucksack
  pingpong_table  a table-tennis table with its net, bats and a ball
  table_cloth     [flat] a round white cloth over a round table with a gingham napkin on it
  cafe_curtain    [wall] a gathered half-curtain on a brass rod across the lower panes
  cake_counter    a glass counter of tortes and pastries, a torte under a glass dome on top (cake_stand)
  runner          [flat] a carpet runner of an atlas rug cell;  wall_cards / wall_band: wallpaper / bands on any wall
"""
import math
import random

import interior_kit as kit

STEEL, BRASS, WOOD, WOODL = "CT_Steel", "CT_Brass", "CT_Wood", "CT_WoodLight"
FOOD = ["label_%02d" % i for i in list(range(0, 15)) + list(range(21, 45)) + list(range(51, 60))]
HOUSE = ["label_%02d" % i for i in list(range(15, 21)) + list(range(45, 51))]
BRIGHT = ["CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterBlue", "CT_PlasterGreen", "CT_PlasterPink", "CT_TileWhite"]
PALETTES = {
    "packs": BRIGHT + ["CT_Paper", "CT_SteelRed"],
    "tins": ["CT_Steel", "CT_SteelRed", "CT_PlasterYellow", "CT_PlasterBlue", "CT_Aluminium"],
    "bottles": ["CT_Glass", "CT_PlasterGreen", "CT_TileWhite", "CT_Lacquer", "CT_Copper"],
    "linen": ["CT_TileWhite", "CT_PlasterBlue", "CT_PlasterPink", "CT_PlasterYellow", "CT_PlasterGreen", "CT_PlasterGrey",
              "CT_PlasterRed"],
    "bolts": ["fabric_0", "fabric_1", "fabric_2", "fabric_3", "fabric_4", "fabric_5"],
    "crockery": ["CT_TileWhite", "CT_PlasterBlue", "CT_PlasterRed", "CT_PlasterYellow", "CT_Tile"],
    "toys": BRIGHT + ["CT_WoodLight", "CT_Lacquer"],
    "boxes": ["CT_Paper", "CT_WoodLight", "CT_PlasterGrey", "CT_TileWhite", "CT_PlasterYellow"],
    "enamel": ["CT_TileWhite", "CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterGreen", "CT_PlasterYellow", "CT_Aluminium"],
    "perfume": ["CT_PlasterPink", "CT_Opal", "CT_Lacquer", "CT_Glass", "CT_PlasterBlue", "CT_TileWhite"],
}


# ------------------------------------------------------------------------------------------------ goods on a shelf
class _Side:
    """Draw goods on one face of a shelf: front toward -y (flip=False) or toward +y (flip=True, mirrored in y)."""

    def __init__(self, p, flip=False):
        self.p, self.flip = p, flip

    def box(self, mat, x0, x1, y0, y1, z0, z1, f="xXyZ"):
        if self.flip:
            y0, y1 = -y1, -y0
            f = "".join({"y": "Y", "Y": "y"}.get(c, c) for c in f)
        self.p.box(mat, x0, x1, y0, y1, z0, z1, f=f)

    def card(self, name, x0, x1, z0, z1, y, cover=False):
        """An atlas card on the front plane y (local front = -y), read from the front."""
        u0, v0, u1, v1 = kit._uvrect(name)
        rect = None
        if cover:
            asp = (u1 - u0) / max(1e-6, v1 - v0)
            fa = (x1 - x0) / max(1e-6, z1 - z0)
            if fa < asp:
                k = fa / asp
                rect = ((1 - k) / 2, 0.0, (1 + k) / 2, 1.0)
            else:
                k = asp / fa
                rect = (0.0, (1 - k) / 2, 1.0, (1 + k) / 2)
        if self.flip:
            self.p.card(name, (x1, -y, z0), (x0, -y, z0), (x0, -y, z1), (x1, -y, z1), rect)
        else:
            self.p.card(name, (x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1), rect)


def _fill(side, rnd, kind, x0, x1, yf, d, z, hc, labels=True, pal=None):
    """Goods packed along a shelf from x0 to x1: front line yf (local, front toward -y), depth d, standing on z, clear
    height hc. kind: packs | tins | bottles | jars | linen | bolts | crockery | toys | boxes | enamel | perfume."""
    pal = pal or PALETTES.get(kind, BRIGHT)
    x = x0 + 0.01
    while x < x1 - 0.06:
        if kind == "packs":
            fw = rnd.choice((0.07, 0.09, 0.11, 0.13))
            k = rnd.randint(2, 5)
            w = min(fw * k, x1 - 0.01 - x)
            h = hc * rnd.uniform(0.55, 0.88)
            mat = rnd.choice(pal)
            side.box(mat, x, x + w, yf + 0.01, yf + d * 0.9, z, z + h, f="xyZ")
            if labels and h > 0.12:
                cell = rnd.choice(FOOD if rnd.random() < 0.8 else HOUSE)
                n = max(1, int(round(w / fw)))
                for i in range(min(n, 3)):
                    a = x + i * w / n + 0.006
                    b = x + (i + 1) * w / n - 0.006
                    lh = (b - a) * 0.75
                    side.card(cell, a, b, z + h * 0.55 - lh / 2, z + h * 0.55 + lh / 2, yf + 0.006)
            x += w + rnd.choice((0.01, 0.015, 0.03))
        elif kind in ("tins", "jars"):
            k = rnd.randint(3, 6)
            cw = 0.09 if kind == "tins" else 0.1
            w = min(cw * k, x1 - 0.01 - x)
            th = 0.09 if kind == "tins" else 0.15
            tiers = max(1, min(3 if kind == "tins" else 2, int(hc * 0.9 / th)))
            mat = rnd.choice(pal) if kind == "tins" else rnd.choice(("CT_Glass", "CT_Opal", "CT_TileWhite"))
            cell = rnd.choice(FOOD)
            for t in range(tiers):
                inset = 0.02 * t
                zz = z + t * th
                side.box(mat, x + inset, x + w - inset, yf + 0.02, yf + d * 0.85, zz, zz + th - 0.006)
                if kind == "jars":
                    side.box(rnd.choice(("CT_PlasterRed", "CT_Brass", "CT_PlasterYellow")), x + inset + 0.005,
                             x + w - inset - 0.005, yf + 0.025, yf + d * 0.85 - 0.005, zz + th - 0.035, zz + th - 0.006, f="yZ")
                if labels and t == 0:
                    n = max(1, int(round((w - 2 * inset) / cw)))
                    for i in range(min(n, 4)):
                        a = x + inset + i * (w - 2 * inset) / n + 0.008
                        b = a + (w - 2 * inset) / n - 0.016
                        lh = min(th * 0.7, (b - a) * 0.75)
                        side.card(cell, a, b, zz + th * 0.45 - lh / 2, zz + th * 0.45 + lh / 2, yf + 0.016)
            x += w + 0.02
        elif kind == "bottles":
            k = rnd.randint(3, 6)
            w = min(0.075 * k, x1 - 0.01 - x)
            h = min(hc * 0.92, rnd.uniform(0.26, 0.34))
            mat = rnd.choice(pal)
            side.box(mat, x, x + w, yf + 0.03, yf + d * 0.8, z, z + h * 0.7)
            for i in range(k):
                a = x + i * w / k + w / k * 0.32
                b = x + (i + 1) * w / k - w / k * 0.32
                side.box(mat, a, b, yf + 0.06, yf + 0.09, z + h * 0.7, z + h, f="xXyZ")
            if labels:
                cell = rnd.choice(("label_21", "label_22", "label_23", "label_24", "label_51", "label_52", "label_53",
                                   "label_54"))
                for i in range(min(k, 4)):
                    a = x + i * w / k + 0.008
                    b = x + (i + 1) * w / k - 0.008
                    lh = (b - a) * 0.75
                    side.card(cell, a, b, z + h * 0.3 - lh / 2, z + h * 0.3 + lh / 2, yf + 0.026)
            x += w + 0.025
        elif kind == "linen":
            w = min(rnd.uniform(0.28, 0.4), x1 - 0.01 - x)
            n = max(2, int(hc * rnd.uniform(0.6, 0.9) / 0.055))
            c1, c2 = rnd.sample(pal, 2)
            for i in range(n):
                j = 0.006 * ((i * 7) % 3 - 1)
                side.box(c1 if i % 3 else c2, x + j, x + w + j, yf + 0.02, yf + d * 0.85, z + i * 0.055, z + (i + 1) * 0.055 - 0.004,
                         f="yZ" if i < n - 1 else "xXyZ")
            x += w + 0.04
        elif kind == "bolts":
            w = min(rnd.uniform(0.24, 0.3), x1 - 0.01 - x)
            n = max(2, int(hc * rnd.uniform(0.7, 0.92) / 0.06))
            side.box("CT_Paper", x + 0.004, x + w - 0.004, yf + 0.03, yf + d * 0.95, z, z + n * 0.06 - 0.004, f="xXZ")
            for i in range(n):
                cell = pal[rnd.randrange(len(pal))]
                side.card(cell, x, x + w, z + i * 0.06, z + (i + 1) * 0.06 - 0.006, yf + 0.03, cover=True)
            x += w + 0.03
        elif kind == "crockery":
            # plates standing up on display, a stack of bowls between
            r = rnd.choice((0.09, 0.11, 0.13))
            if x + 2 * r > x1 - 0.01:
                break
            mat = rnd.choice(pal)
            cx, cz = x + r, z + r + 0.01
            pts = [(cx + r * math.cos(a), cz + r * math.sin(a)) for a in [2 * math.pi * i / 8 + math.pi / 8 for i in range(8)]]
            yb = yf + d * 0.6
            if side.flip:
                side.p.face("CT_TileWhite", [(u, -yb, v) for u, v in reversed(pts)])
            else:
                side.p.face("CT_TileWhite", [(u, yb, v) for u, v in pts])
            ri = r * 0.62
            pts = [(cx + ri * math.cos(a), cz + ri * math.sin(a)) for a in [2 * math.pi * i / 6 for i in range(6)]]
            yb2 = yb - 0.006
            if side.flip:
                side.p.face(mat, [(u, -yb2, v) for u, v in reversed(pts)])
            else:
                side.p.face(mat, [(u, yb2, v) for u, v in pts])
            side.box("CT_Wood", cx - r * 0.7, cx + r * 0.7, yb, yb + 0.02, z, z + 0.02, f="yZ")     # the plate stand
            x += 2 * r + 0.02
            if x < x1 - 0.2 and rnd.random() < 0.6:                                              # cups on a stack
                m2 = rnd.choice(pal)
                c0, c1 = yf + 0.01, yf + min(0.16, d - 0.01)
                side.box(m2, x, x + 0.16, c0, c1, z, z + 0.06)
                side.box(m2, x + 0.02, x + 0.14, c0 + 0.02, c1 - 0.02, z + 0.06, z + 0.12)
                x += 0.2
        elif kind == "toys":
            t = rnd.random()
            mat = rnd.choice(pal)
            if t < 0.4:                                    # a boxed toy with a window
                w = min(rnd.uniform(0.2, 0.34), x1 - 0.01 - x)
                h = hc * rnd.uniform(0.6, 0.9)
                side.box(mat, x, x + w, yf + 0.02, yf + d * 0.8, z, z + h)
                side.box("CT_TileWhite", x + w * 0.18, x + w * 0.82, yf + 0.015, yf + 0.02, z + h * 0.3, z + h * 0.8, f="y")
                x += w + 0.03
            elif t < 0.65:                                 # a ball
                r = min(hc * 0.4, rnd.uniform(0.07, 0.11))
                cx, cy = x + r, yf + d * 0.45
                for (a, b) in ((0, 1), (1, 2), (2, 3), (3, 0)):
                    pa = (cx + r * math.cos(a * math.pi / 2), cy + r * math.sin(a * math.pi / 2))
                    pb = (cx + r * math.cos(b * math.pi / 2), cy + r * math.sin(b * math.pi / 2))
                    for zt, zb in ((z + 2 * r, z + r), (z, z + r)):
                        q = [(pa[0], pa[1], zb), (pb[0], pb[1], zb), (cx, cy, zt)]
                        if zt < zb:
                            q = q[::-1]
                        if side.flip:
                            q = [(u, -v, w_) for u, v, w_ in q][::-1]
                        side.p.face(mat if (a % 2) else rnd.choice(pal), q)
                x += 2 * r + 0.03
            elif t < 0.85:                                 # a stacking pyramid of rings
                for i in range(4):
                    rr = 0.06 - i * 0.012
                    side.box(BRIGHT[(i + int(x * 10)) % 5], x + 0.07 - rr, x + 0.07 + rr, yf + d * 0.45 - rr, yf + d * 0.45 + rr,
                             z + i * 0.035, z + (i + 1) * 0.035 - 0.004, f="xXyYZ")
                x += 0.17
            else:                                          # a little bear sitting
                bx = x + 0.08
                b0 = yf + min(0.08, max(0.0, d - 0.1))
                side.box("CT_WoodLight", bx - 0.06, bx + 0.06, b0, b0 + 0.1, z, z + 0.12, f="xXyYZ")
                side.box("CT_WoodLight", bx - 0.045, bx + 0.045, b0 + 0.01, b0 + 0.09, z + 0.12, z + 0.2, f="xXyYZ")
                side.box("CT_Wood", bx - 0.05, bx - 0.03, b0 + 0.04, b0 + 0.06, z + 0.19, z + 0.215, f="yZ")
                side.box("CT_Wood", bx + 0.03, bx + 0.05, b0 + 0.04, b0 + 0.06, z + 0.19, z + 0.215, f="yZ")
                x += 0.18
        elif kind in ("boxes", "enamel", "perfume"):
            if kind == "enamel":                           # enamel pots: squat boxes with a lid and a knob
                w = min(rnd.choice((0.18, 0.22, 0.26)), x1 - 0.01 - x)
                h = min(hc * 0.8, w * rnd.uniform(0.7, 1.0))
                mat = rnd.choice(pal)
                dp = min(w, d - 0.06)
                side.box(mat, x, x + w, yf + 0.04, yf + 0.04 + dp, z, z + h)
                side.box(mat, x - 0.008, x + w + 0.008, yf + 0.032, yf + 0.048 + dp, z + h, z + h + 0.015, f="xXyZ")
                side.box("CT_Steel", x + w / 2 - 0.015, x + w / 2 + 0.015, yf + 0.03 + dp / 2, yf + 0.06 + dp / 2, z + h + 0.015,
                         z + h + 0.04, f="yZ")
                x += w + 0.04
            elif kind == "perfume":
                w = 0.05
                h = rnd.uniform(0.07, 0.12)
                side.box(rnd.choice(pal), x, x + w, yf + 0.05, yf + 0.09, z, z + h, f="xXyZ")
                side.box(BRASS, x + 0.014, x + w - 0.014, yf + 0.058, yf + 0.082, z + h, z + h + 0.025, f="xXyZ")
                x += w + rnd.uniform(0.02, 0.06)
            else:
                w = min(rnd.uniform(0.25, 0.5), x1 - 0.01 - x)
                h = hc * rnd.uniform(0.5, 0.85)
                side.box(rnd.choice(pal), x, x + w, yf + 0.02, yf + d * 0.9, z, z + h, f="xyZ")
                if rnd.random() < 0.5 and h > 0.15:
                    side.card(rnd.choice(HOUSE + FOOD[:6]), x + w * 0.3, x + w * 0.7, z + h * 0.45 - w * 0.15,
                              z + h * 0.45 + w * 0.15, yf + 0.015)
                x += w + 0.02
        else:
            break


# ------------------------------------------------------------------------------------------------ shelving
def wall_run(B, x, y, z=0.0, yaw=0.0, n=3, w=1.6, h=2.7, d=0.45, levels=6, kinds=("packs",), back="CT_WoodLight",
             cornice="CT_PlasterRed", post=WOOD, signs=(), seed=0, labels_from=2, labels_to=3, solid=True):
    """[wall] n bays of shelving full to the top (local: from -n*w/2 to n*w/2 along the wall, back on y = 0).
    kinds: one goods kind per bay (cycled); back: the bays' back panel; cornice: the department colour; signs:
    [(bay index, sign cell)] put on the cornice. Labels are shown on the levels labels_from..labels_to (eye height)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "wall_run")
    p.kind = "wall"
    W = n * w
    X0 = -W / 2
    lv = [0.12 + (h - 0.12 - 0.05) * i / levels for i in range(levels)]
    for i in range(n):
        a, b = X0 + i * w, X0 + (i + 1) * w
        p.face(back, [(a, -0.008, 0.1), (b, -0.008, 0.1), (b, -0.008, h), (a, -0.008, h)])
        p.box("CT_ConcreteDark", a, b, -d, -d + 0.02, 0.0, 0.11, f="yZ")
        kind = kinds[i % len(kinds)]
        for j, zs in enumerate(lv):
            zt = zs + 0.022
            p.box(WOODL, a + 0.02, b - 0.02, -d, -0.008, zs, zt, f="yZz" if zs > 1.5 else "yZ")
            p.box("CT_TileWhite", a + 0.02, b - 0.02, -d - 0.004, -d, zs - 0.012, zt, f="y")       # the price strip
            hc = (lv[j + 1] if j + 1 < levels else h) - zt - 0.03
            _fill(_Side(p), rnd, kind, a + 0.02, b - 0.02, -d + 0.02, d - 0.04, zt, hc,
                  labels=labels_from <= j <= labels_to)
    for i in range(n + 1):
        u = X0 + i * w
        p.box(post, u - 0.02, u + 0.02, -d - 0.01, -0.008, 0.0, h, f="xXyZ")
    p.box(cornice, X0 - 0.03, X0 + W + 0.03, -d - 0.05, -0.008, h, h + 0.3, f="xXyZz")
    p.box(BRASS, X0 - 0.03, X0 + W + 0.03, -d - 0.056, -d - 0.05, h + 0.015, h + 0.035, f="yZz")
    for (i, cellname) in signs:
        cx = X0 + (i + 0.5) * w
        sw = min(w * 1.6, 1.1)
        p.card_front(cellname, cx - sw / 2, cx + sw / 2, h + 0.045, h + 0.045 + sw / 4, -d - 0.052)
    zc_ = lv[min(2, levels - 1)]
    p.core(X0 + 0.04, X0 + W - 0.04, -d + 0.03, -0.03, zc_ + 0.004, zc_ + 0.018)
    return p.done(solid=solid, top=h + 0.3, front=0.7)


def gondola(B, x, y, z=0.0, yaw=0.0, L=3.0, h=1.55, d=0.42, levels=4, kinds=("packs",), cap="CT_PlasterRed",
            panel=WOODL, end_cells=None, seed=0, solid=True):
    """A free-standing double-sided shelf (length L along local x): goods on both faces, end panels with a price card,
    a header strip in the department colour. kinds: one goods kind per section (3 sections a side)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "gondola")
    a, b = -L / 2, L / 2
    p.box("CT_ConcreteDark", a, b, -d, d, 0.0, 0.11, f="yY")
    p.box(panel, a, b, -0.02, 0.02, 0.11, h, f="yY")
    for s in (a - 0.035, b):
        p.box(WOOD, s, s + 0.035, -d - 0.01, d + 0.01, 0.0, h + 0.02, f="xXyYZ")
    p.box(cap, a - 0.04, b + 0.04, -0.06, 0.06, h + 0.02, h + 0.2, f="xXyYZz")
    lv = [0.11 + (h - 0.16) * i / levels for i in range(levels)]
    nsec = 3
    for flip in (False, True):
        side = _Side(p, flip)
        for j, zs in enumerate(lv):
            zt = zs + 0.02
            side.box(WOODL, a, b, -d, -0.02, zs, zt, f="yZ")
            side.box("CT_TileWhite", a, b, -d - 0.004, -d, zs - 0.012, zt, f="y")
            hc = (lv[j + 1] if j + 1 < levels else h + 0.1) - zt - 0.03
            for k in range(nsec):
                kind = kinds[(k + (2 if flip else 0)) % len(kinds)]
                _fill(side, rnd, kind, a + (b - a) * k / nsec + 0.01, a + (b - a) * (k + 1) / nsec - 0.01, -d + 0.02, d - 0.06, zt, hc,
                      labels=(j == 2))
    for s, sgn in ((a - 0.036, -1), (b + 0.036, 1)):
        cellname = end_cells[0 if sgn < 0 else 1] if end_cells else rnd.choice(FOOD)
        p.card_side(cellname, -0.16, 0.16, h - 0.45, h - 0.21, s, facing=sgn)
    p.core(a + 0.05, b - 0.05, -d + 0.05, d - 0.05, lv[1] + 0.004, lv[1] + 0.016)
    return p.done(solid=solid, top=h + 0.2, front=0.7)


# ------------------------------------------------------------------------------------------------ counters
def glass_counter(B, x, y, z=0.0, yaw=0.0, w=1.8, d=0.65, h=0.98, bed="CT_PlasterRed", goods="perfume", seed=0, solid=True):
    """Perfume / haberdashery counter: a wooden plinth, a brass-framed glass case on it (customer side -y), a velvet bed
    with goods, a glass shelf, the top glass plate."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "glass_counter")
    a, b = -w / 2, w / 2
    zb = 0.36
    p.box(WOOD, a, b, -d / 2, d / 2, 0.06, zb, f="xXyY")
    p.box("CT_ConcreteDark", a + 0.04, b - 0.04, -d / 2 + 0.04, d / 2 - 0.04, 0.0, 0.06, f="xXyY")
    p.box(bed, a + 0.02, b - 0.02, -d / 2 + 0.02, d / 2 - 0.02, zb - 0.01, zb, f="Z")
    for u in (a, b - 0.025):
        for v in (-d / 2, d / 2 - 0.025):
            p.box(BRASS, u, u + 0.025, v, v + 0.025, zb, h, f="xXyY")
    for v in (-d / 2, d / 2 - 0.025):
        p.box(BRASS, a, b, v, v + 0.025, h - 0.025, h, f="yYZ")
        p.box(BRASS, a, b, v, v + 0.025, zb, zb + 0.025, f="yYZ")
    gl = "CT_Glass"
    p.face(gl, [(a + 0.025, -d / 2 + 0.01, zb + 0.025), (b - 0.025, -d / 2 + 0.01, zb + 0.025), (b - 0.025, -d / 2 + 0.01, h - 0.025),
                (a + 0.025, -d / 2 + 0.01, h - 0.025)])
    p.face(gl, [(a + 0.01, -d / 2, h - 0.004), (b - 0.01, -d / 2, h - 0.004), (b - 0.01, d / 2, h - 0.004), (a + 0.01, d / 2, h - 0.004)])
    for s in (a + 0.012, b - 0.012):
        q = [(s, -d / 2 + 0.025, zb + 0.025), (s, d / 2 - 0.025, zb + 0.025), (s, d / 2 - 0.025, h - 0.025), (s, -d / 2 + 0.025, h - 0.025)]
        p.face(gl, q if s > 0 else q[::-1])
    zs = zb + 0.3
    p.face(gl, [(a + 0.03, -d / 2 + 0.05, zs), (b - 0.03, -d / 2 + 0.05, zs), (b - 0.03, d / 2 - 0.05, zs), (a + 0.03, d / 2 - 0.05, zs)])
    side = _Side(p)
    if goods == "perfume":
        _fill(side, rnd, "perfume", a + 0.06, b - 0.06, -d / 2 + 0.02, d - 0.1, zb, 0.25)
        _fill(side, rnd, "perfume", a + 0.06, b - 0.06, -d / 2 + 0.12, d - 0.2, zs, 0.25)
    else:                                          # haberdashery: ribbon reels, button cards, thread spools
        u = a + 0.08
        while u < b - 0.12:
            r = rnd.choice((0.04, 0.05, 0.06))
            p.cyl(rnd.choice(BRIGHT), u + r, -0.05, zb, zb + 0.04, r, 6)
            p.box("CT_TileWhite", u, u + 0.1, 0.06, 0.14, zb, zb + 0.004, f="Z")
            for k in range(3):
                p.box(rnd.choice(BRIGHT[:5]), u + 0.015 + k * 0.03, u + 0.035 + k * 0.03, 0.09, 0.11, zb + 0.004, zb + 0.009, f="Z")
            u += 2 * r + 0.06
        u = a + 0.1
        while u < b - 0.1:
            p.cyl(rnd.choice(BRIGHT + ["CT_Steel"]), u, 0.0, zs, zs + 0.06, 0.018, 5)
            u += 0.05
    p.core(a + 0.05, b - 0.05, -d / 2 + 0.05, d / 2 - 0.05, 0.2, 0.3)
    return p.done(solid=solid, top=h, front=0.6)


def bolt_rack(B, x, y, z=0.0, yaw=0.0, w=2.0, n=10, seed=0, solid=True):
    """A slanted rack of fabric bolts standing up (local front -y): the boards lean back against a rail, each shows its
    fabric (atlas fabric_* on the front, plain colour on the edge)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "bolt_rack")
    a, b = -w / 2, w / 2
    p.box(WOOD, a, b, -0.35, 0.25, 0.0, 0.12, f="xXyYZ")
    for s in (a, b - 0.04):
        p.box(WOOD, s, s + 0.04, 0.12, 0.2, 0.0, 1.45, f="xXyYZ")
    p.box(STEEL, a, b, 0.14, 0.18, 1.3, 1.34, f="yZz")
    p.box(WOOD, a + 0.04, b - 0.04, -0.33, -0.3, 0.12, 0.2, f="yZ")
    step = (w - 0.12) / n
    cols = ("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterYellow", "CT_PlasterGreen", "CT_TileWhite", "CT_PlasterPink")
    for i in range(n):
        u0 = a + 0.06 + i * step + 0.01
        u1 = u0 + step - 0.02
        top = rnd.uniform(1.18, 1.36)
        ya, yb = -0.27, 0.1                       # bottom (front) and top (back) of the lean
        t = 0.05
        cellname = "fabric_%d" % rnd.randrange(6)
        p.card_tilt(cellname, u0, u1, ya, 0.12, yb, 0.12 + top, rect=(0.0, 0.0, 1.0, min(1.0, top / 0.6)))
        # edges (the folded cloth's thickness) and the back
        for (s0, s1) in ((u0, u0), (u1, u1)):
            q = [(s0, ya, 0.12), (s0, ya + t, 0.12), (s0, yb + t, 0.12 + top), (s0, yb, 0.12 + top)]
            p.face(cols[i % len(cols)], q if s0 == u1 else q[::-1])
        p.face(cols[(i + 2) % len(cols)], [(u0, yb, 0.12 + top), (u1, yb, 0.12 + top), (u1, yb + t, 0.12 + top), (u0, yb + t, 0.12 + top)])
    p.core(a + 0.05, b - 0.05, -0.3, 0.2, 0.04, 0.1)
    return p.done(solid=solid, top=1.4, front=0.6)


def crockery_pyramid(B, x, y, z=0.0, r=1.0, seed=0, solid=True):
    """A round three-tier stand with the crockery climbing to the top: plate stacks, cups, teapots, a samovar-ish urn."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, 0.0, "crockery_pyramid")
    tiers = [(r, 0.0, 0.42), (r * 0.7, 0.42, 0.78), (r * 0.42, 0.78, 1.12)]
    for k, (rr, z0, z1) in enumerate(tiers):
        p.cyl(WOOD if k % 2 == 0 else "CT_PlasterRed", 0, 0, z0, z1 - 0.03, rr - 0.04, 12, top=False)
        p.cyl(WOODL, 0, 0, z1 - 0.03, z1, rr, 12, top=True)
    pal = PALETTES["crockery"]
    for k, (rr, z0, z1) in enumerate(tiers):
        inner = tiers[k + 1][0] if k + 1 < len(tiers) else 0.0
        rm = (rr + inner) / 2 if k + 1 < len(tiers) else rr * 0.55
        n = max(3, int(2 * math.pi * rm / 0.32))
        for i in range(n):
            a = 2 * math.pi * (i + 0.5 * k) / n
            cx, cy = rm * math.cos(a), rm * math.sin(a)
            mat = pal[(i + k) % len(pal)]
            t = (i + k) % 3
            if t == 0:                                   # a stack of plates
                hgt = rnd.choice((0.06, 0.09, 0.12))
                p.cyl("CT_TileWhite", cx, cy, z1, z1 + hgt, 0.11, 8, r1=0.12)
                p.cyl(mat, cx, cy, z1 + hgt, z1 + hgt + 0.004, 0.07, 6, top=True)
            elif t == 1:                                 # a teapot
                p.lathe(mat, cx, cy, [(0.06, z1), (0.085, z1 + 0.06), (0.07, z1 + 0.12), (0.03, z1 + 0.14), (0.0, z1 + 0.16)], 6, top=False)
                p.rod(mat, (cx + 0.07, cy, z1 + 0.06), (cx + 0.13, cy, z1 + 0.13), 0.02, 3)
            else:                                        # a pyramid of cups
                for j, (dx, dz) in enumerate(((-0.05, 0.0), (0.05, 0.0), (0.0, 0.07))):
                    p.cyl(mat, cx + dx, cy, z1 + dz, z1 + dz + 0.065, 0.032, 6, r1=0.04, top=True)
    zt = tiers[-1][2]
    p.lathe("CT_Copper", 0, 0, [(0.12, zt), (0.15, zt + 0.12), (0.12, zt + 0.3), (0.06, zt + 0.36), (0.09, zt + 0.42),
                                (0.0, zt + 0.46)], 8, top=False)
    p.core(-r * 0.68, r * 0.68, -r * 0.68, r * 0.68, 0.2, 0.36)
    return p.done(solid=solid, top=zt + 0.46)


def festive_pyramid(B, x, y, z=0.0, rc=0.3, r=0.85, h=2.7, seed=0, ceiling=None):
    """Tiers of gift boxes and tins wrapped round a column (kind column): six shrinking rings up to h, a red band with
    brass laurels at the top, a red star on a brass ring above it, a garland spiralling round it."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, 0.0, "festive_pyramid")
    p.kind = "column"
    n_t = 6
    for k in range(n_t):
        rr = r - (r - rc - 0.16) * k / (n_t - 1)
        z0 = h * k / n_t
        z1 = h * (k + 1) / n_t
        p.cyl("CT_PlasterRed" if k % 2 == 0 else "CT_TileWhite", 0, 0, z0, z0 + 0.06, rr, 16, top=True)
        p.cyl(BRASS, 0, 0, z0 + 0.06, z0 + 0.075, rr + 0.005, 16, top=False)
        n = max(5, int(2 * math.pi * (rr - 0.1) / 0.24))
        for i in range(n):
            a = 2 * math.pi * (i + 0.5 * (k % 2)) / n
            cx, cy = (rr - 0.1) * math.cos(a), (rr - 0.1) * math.sin(a)
            bw = rnd.uniform(0.14, 0.2)
            bh = min(z1 - z0 - 0.08, rnd.uniform(0.18, 0.34))
            mat = BRIGHT[(i + k) % 5]
            ca, sa = math.cos(a), math.sin(a)
            # a gift box turned to face out, a ribbon cross on its top and front
            corners = [(cx + ca * u - sa * v, cy + sa * u + ca * v) for u, v in ((-bw / 2, -bw / 2), (bw / 2, -bw / 2), (bw / 2, bw / 2),
                                                                                 (-bw / 2, bw / 2))]
            zz = z0 + 0.06
            for j in range(4):
                (ax, ay), (bx, by) = corners[j], corners[(j + 1) % 4]
                p.face(mat, [(ax, ay, zz), (bx, by, zz), (bx, by, zz + bh), (ax, ay, zz + bh)])
            p.face(mat, [(q[0], q[1], zz + bh) for q in corners])
            rib = "CT_Brass" if mat != "CT_PlasterYellow" else "CT_PlasterRed"
            ux, uy = ca * (bw / 2 + 0.003), sa * (bw / 2 + 0.003)
            tx, ty = -sa * 0.015, ca * 0.015
            p.face(rib, [(cx + ux - tx, cy + uy - ty, zz), (cx + ux + tx, cy + uy + ty, zz), (cx + ux + tx, cy + uy + ty, zz + bh + 0.003),
                         (cx + ux - tx, cy + uy - ty, zz + bh + 0.003)])
            ex, ey = ca * bw / 2, sa * bw / 2
            p.face(rib, [(cx - ex - tx, cy - ey - ty, zz + bh + 0.003), (cx + ex - tx, cy + ey - ty, zz + bh + 0.003),
                         (cx + ex + tx, cy + ey + ty, zz + bh + 0.003), (cx - ex + tx, cy - ey + ty, zz + bh + 0.003)])
            p.lathe(rib, cx, cy, [(0.035, zz + bh + 0.003), (0.0, zz + bh + 0.04)], 4, top=False)
        # the tier's riser: a sleeve round the column (the column hides inside)
        p.cyl("CT_PlasterRed" if k % 2 else "CT_PlasterGreen", 0, 0, z0 + 0.075, z1, rc + 0.04, 12, top=False)
    # crown: a red band with brass laurel leaves, then a brass ring and the star facing the door (-y) and the back
    zc = h
    p.cyl("CT_PlasterRed", 0, 0, zc, zc + 0.3, rc + 0.12, 16, top=True)
    p.cyl(BRASS, 0, 0, zc - 0.02, zc + 0.02, rc + 0.15, 16, top=True)
    p.cyl(BRASS, 0, 0, zc + 0.28, zc + 0.32, rc + 0.15, 16, top=True)
    for i in range(16):
        a = 2 * math.pi * i / 16
        cx, cy = (rc + 0.125) * math.cos(a), (rc + 0.125) * math.sin(a)
        p.lathe("CT_PlasterGreen", cx, cy, [(0.0, zc + 0.05), (0.035, zc + 0.15), (0.0, zc + 0.25)], 4, top=False)
    for (yy, sgn) in ((-(rc + 0.16), -1), (rc + 0.16, 1)):
        zs = zc + 0.62
        R, r_ = 0.28, 0.12
        pts = []
        for i in range(10):
            rr = R if i % 2 == 0 else r_
            a = math.pi / 2 + i * math.pi / 5
            pts.append((rr * math.cos(a), zs + rr * math.sin(a)))
        for i in range(5):
            for (mat, k_, dy) in ((BRASS, 1.18, 0.004), ("CT_PlasterRed", 1.0, 0.0)):
                q = [(0.0, zs)] + [pts[(2 * i + j) % 10] for j in (-1, 0, 1)]
                q = [(u * k_, yy - sgn * dy, (v - zs) * k_ + zs) for u, v in q]
                p.face(mat, q if sgn < 0 else q[::-1])
        p.box(BRASS, -0.02, 0.02, yy - 0.01 * sgn - 0.01, yy - 0.01 * sgn + 0.01, zc + 0.32, zs - 0.28, f="xXyY")
    # a garland of coloured lamps spiralling up the tiers
    prev = None
    for i in range(37):
        t = i / 36.0
        a = t * 2 * math.pi * 2.25
        rr = r + 0.03 - (r - rc - 0.12) * t
        pt = (rr * math.cos(a), rr * math.sin(a), 0.4 + t * (h - 0.5))
        if prev:
            p.rod("CT_ConcreteDark", prev, pt, 0.008, 3)
        if i % 2 == 0:
            p.lathe(BRIGHT[i // 2 % 5], pt[0], pt[1], [(0.0, pt[2] - 0.04), (0.025, pt[2] - 0.015), (0.0, pt[2] + 0.01)], 4, top=False)
        prev = pt
    return p.done(footprint=(-r, r, -r, r))


# ------------------------------------------------------------------------------------------------ signs, vitrines
def dept_board(B, x, y, ceiling, zc=3.2, w=2.4, cell="sign_toys", mat="CT_PlasterRed", yaw=0.0, trim=BRASS):
    """[ceiling] A big department board hung on two rods from the ceiling: a coloured box, the sign card on both faces
    (the card keeps its own aspect, a coloured margin round it), a brass edge."""
    p = kit._P(B, x, y, 0.0, yaw, "dept_board")
    p.kind = "ceiling"
    u0, v0, u1, v1 = kit._uvrect(cell)
    asp = (u1 - u0) / max(1e-6, v1 - v0)
    cw = w - 0.2
    ch = cw / asp
    hh = ch + 0.16
    z0, z1 = zc - hh / 2, zc + hh / 2
    p.box(mat, -w / 2, w / 2, -0.06, 0.06, z0, z1, f="xXyYzZ")
    p.box(trim, -w / 2 - 0.01, w / 2 + 0.01, -0.07, 0.07, z1, z1 + 0.025, f="xXyYZz")
    p.box(trim, -w / 2 - 0.01, w / 2 + 0.01, -0.07, 0.07, z0 - 0.025, z0, f="xXyYZz")
    p.card_front(cell, -cw / 2, cw / 2, zc - ch / 2, zc + ch / 2, -0.064)
    p.card_back(cell, -cw / 2, cw / 2, zc - ch / 2, zc + ch / 2, 0.064)
    for s in (-w / 2 + 0.2, w / 2 - 0.2):
        p.rod(STEEL, (s, 0.0, z1 + 0.025), (s, 0.0, ceiling), 0.01, 3)
    return p.done(cell=cell)


def vitrine(B, x, y, z=0.0, yaw=0.0, w=1.6, h=1.5, zb=0.7, d=0.4, backdrop="fabric_3", frame="CT_PlasterRed",
            goods="crockery", seed=0):
    """[wall] A lit display window built out from the wall and facing into the hall: a deep frame in the department
    colour, a backdrop (atlas pattern), two display steps with goods, a glass front, an opal light strip in the head."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "vitrine")
    p.kind = "wall"
    a, b = -w / 2, w / 2
    z0, z1 = zb, zb + h
    t = 0.08
    p.box(frame, a - t, b + t, -d, -0.005, z0 - t, z0, f="xXyZz")
    p.box(frame, a - t, b + t, -d, -0.005, z1, z1 + 0.22, f="xXyZz")
    for s in (a - t, b):
        p.box(frame, s, s + t, -d, -0.005, z0, z1, f="xXy")
    p.box(WOOD, a - t - 0.02, b + t + 0.02, -0.25, -0.005, 0.0, z0 - t, f="xXyZ")          # the cabinet under it
    p.box("CT_ConcreteDark", a - t, b + t, -0.26, -0.24, 0.0, 0.1, f="y")
    p.card_front(backdrop, a, b, z0, z1, -0.01, rect=(0.0, 0.0, 1.0, min(1.0, h / max(0.1, w))))
    p.face(frame, [(a, -0.01, z0), (a, -d + 0.01, z0), (a, -d + 0.01, z1), (a, -0.01, z1)][::-1])
    p.face(frame, [(b, -d + 0.01, z0), (b, -0.01, z0), (b, -0.01, z1), (b, -d + 0.01, z1)][::-1])
    p.box("CT_PlasterGrey", a, b, -d + 0.01, -0.01, z0, z0 + 0.004, f="Z")
    p.box(WOODL, a + 0.05, b - 0.05, -0.2, -0.02, z0, z0 + 0.22, f="yZ")
    p.box(WOODL, a + 0.15, b - 0.15, -0.12, -0.02, z0 + 0.22, z0 + 0.42, f="yZ")
    side = _Side(p)
    _fill(side, rnd, goods, a + 0.05, b - 0.05, -d + 0.03, 0.15, z0 + 0.004, 0.3, labels=True)
    _fill(side, rnd, goods, a + 0.07, b - 0.07, -0.2, 0.16, z0 + 0.22, 0.28, labels=True)
    _fill(side, rnd, goods, a + 0.17, b - 0.17, -0.12, 0.1, z0 + 0.42, 0.3, labels=True)
    p.box("CT_Opal", a + 0.02, b - 0.02, -d + 0.06, -0.06, z1 - 0.03, z1, f="z")
    p.face("CT_Glass", [(a, -d + 0.005, z0), (b, -d + 0.005, z0), (b, -d + 0.005, z1), (a, -d + 0.005, z1)])
    return p.done(top=z1 + 0.22, front=0.7)


# ------------------------------------------------------------------------------------------------ queue, rails, rugs
def queue_posts(B, pts, z=0.0, rope="CT_PlasterRed", h=0.92):
    """Chrome posts on round bases with brass knobs at the points pts [(x, y)], a velvet rope sagging between
    consecutive posts (None in pts breaks the rope)."""
    p = kit._P(B, 0.0, 0.0, z, 0.0, "queue_posts")
    prev = None
    for q in pts:
        if q is None:
            prev = None
            continue
        x, y = q
        p.cyl(STEEL, x, y, 0.0, 0.025, 0.14, 8, r1=0.12)
        p.cyl(STEEL, x, y, 0.025, h, 0.022, 5, top=False)
        p.lathe(BRASS, x, y, [(0.022, h), (0.04, h + 0.03), (0.0, h + 0.07)], 6, top=False)
        if prev:
            (x0, y0), (x1, y1) = prev, q
            pts3 = []
            for k in range(5):
                t = k / 4
                pts3.append((x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, h - 0.04 - 0.16 * 4 * t * (1 - t)))
            p.tube(rope, pts3, 0.03, 3)
        prev = q
    return p.done()


def garment_rail(B, x, y, z=0.0, yaw=0.0, w=1.5, n=12, round_=False, palette=None, seed=0):
    """A rail of garments on hangers, cheap: a chrome T-rail (or a round rail on a column), each garment one flat box.
    round_: a round rack (w = its diameter)."""
    rnd = random.Random(seed)
    pal = palette or ["CT_PlasterBlue", "CT_PlasterRed", "CT_PlasterGreen", "CT_PlasterGrey", "CT_PlasterYellow", "CT_PlasterPink",
                      "CT_Leather", "CT_TileWhite"]
    p = kit._P(B, x, y, z, yaw, "garment_rail")
    H = 1.45
    if round_:
        r = w / 2
        p.cyl(STEEL, 0, 0, 0.0, 0.03, 0.25, 8)
        p.cyl(STEEL, 0, 0, 0.03, H, 0.02, 4, top=False)
        segs = 12
        ring = [(r * math.cos(2 * math.pi * k / segs), r * math.sin(2 * math.pi * k / segs), H) for k in range(segs + 1)]
        p.tube(STEEL, ring, 0.02, 3)
        for k in range(4):
            a = math.pi / 4 + k * math.pi / 2
            p.rod(STEEL, (0, 0, H - 0.05), (r * math.cos(a), r * math.sin(a), H), 0.015, 3)
        for k in range(n):
            a = 2 * math.pi * k / n + rnd.uniform(-0.05, 0.05)
            cx, cy = r * math.cos(a), r * math.sin(a)
            gw, gl = rnd.uniform(0.38, 0.46), rnd.uniform(0.6, 0.95)
            ux, uy = -math.sin(a), math.cos(a)                      # tangent: the garment hangs facing out
            hx, hy = math.cos(a) * gw / 2, math.sin(a) * gw / 2
            t = 0.03
            mat = rnd.choice(pal)
            z1, z0 = H - 0.06, H - 0.06 - gl
            corners = [(cx - hx - ux * t, cy - hy - uy * t), (cx + hx - ux * t, cy + hy - uy * t), (cx + hx + ux * t, cy + hy + uy * t),
                       (cx - hx + ux * t, cy - hy + uy * t)]
            for j in range(4):
                (ax, ay), (bx, by) = corners[j], corners[(j + 1) % 4]
                p.face(mat, [(ax, ay, z0), (bx, by, z0), (bx, by, z1), (ax, ay, z1)])
            p.face(mat, [(q[0], q[1], z1) for q in corners])
        return p.done(footprint=(-r - 0.25, r + 0.25, -r - 0.25, r + 0.25))
    a, b = -w / 2, w / 2
    for s in (a, b):
        p.box(STEEL, s - 0.02, s + 0.02, -0.25, 0.25, 0.0, 0.03, f="xXyYZ")
        p.cyl(STEEL, s, 0, 0.03, H + 0.05, 0.015, 4, top=False)
    p.rod(STEEL, (a, 0, H), (b, 0, H), 0.022, 4)
    for k in range(n):
        u = a + 0.08 + (w - 0.16) * (k + 0.5) / n
        gw, gl = rnd.uniform(0.4, 0.48), rnd.uniform(0.6, 1.0)
        mat = rnd.choice(pal)
        th = (w - 0.16) / n * 0.7
        p.box(mat, u - th / 2, u + th / 2, -gw / 2, gw / 2, H - 0.06 - gl, H - 0.06, f="xXyYZz")
        p.rod(STEEL, (u, 0, H - 0.06), (u, 0, H + 0.03), 0.006, 3)
    return p.done(footprint=(a - 0.03, b + 0.03, -0.27, 0.27))


def rug_rack(B, x, y, z=0.0, yaw=0.0, cells=("rug_2", "rug_3", "rug_5", "rug_7"), w=1.3, h=1.9, gap=0.35, solid=True):
    """Rugs hung over a row of rails (the rugs face -y and +y): a steel frame, each rug a card both sides."""
    p = kit._P(B, x, y, z, yaw, "rug_rack")
    n = len(cells)
    L = n * gap
    for s in (-w / 2 - 0.08, w / 2 + 0.08):
        p.box(STEEL, s - 0.02, s + 0.02, -L / 2 - 0.05, L / 2 + 0.05, 0.0, 0.025, f="xXyYZ")
        p.box(BRASS, s - 0.015, s + 0.015, -0.015, 0.015, 0.025, h + 0.15, f="xXyYZ")
        p.rod(BRASS, (s, -L / 2, h + 0.1), (s, L / 2, h + 0.1), 0.02, 3)
    for i, c in enumerate(cells):
        v = -L / 2 + gap * (i + 0.5)
        p.rod(BRASS, (-w / 2 - 0.08, v, h + 0.1), (w / 2 + 0.08, v, h + 0.1), 0.015, 3)
        z0 = h + 0.08 - 1.7
        p.card_front(c, -w / 2, w / 2, max(0.12, z0), h + 0.08, v - 0.006)
        p.card_back(c, -w / 2, w / 2, max(0.12, z0), h + 0.08, v + 0.006)
        p.box("CT_PlasterRed", -w / 2, w / 2, v - 0.005, v + 0.005, h + 0.08, h + 0.12, f="yYZ")
    p.core(-w / 2, w / 2, -L / 2 + 0.05, L / 2 - 0.05, 0.6, 0.7)
    return p.done(solid=solid, top=h + 0.15, footprint=(-w / 2 - 0.1, w / 2 + 0.1, -L / 2 - 0.05, L / 2 + 0.05))


def rugs_rolled(B, x, y, z=0.0, yaw=0.0, n=5, seed=0):
    """Rolled rugs standing on end in a low crate (rolls of red, green, blue with their pattern edge showing)."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "rugs_rolled")
    p.box(WOOD, -0.45, 0.45, -0.3, 0.3, 0.0, 0.3, f="xXyYZ")
    for i in range(n):
        u = -0.32 + (0.64 * i / max(1, n - 1))
        v = rnd.uniform(-0.12, 0.12)
        hh = rnd.uniform(1.4, 1.8)
        mat = ("CT_PlasterRed", "CT_PlasterGreen", "CT_PlasterBlue", "CT_Leather", "CT_PlasterYellow")[i % 5]
        p.cyl(mat, u, v, 0.3, hh, 0.09, 6)
        p.cyl("CT_TileWhite", u, v, hh, hh + 0.004, 0.05, 6)
    return p.done(footprint=(-0.45, 0.45, -0.3, 0.3))


# ------------------------------------------------------------------------------------------------ toys
def rocking_horse(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed"):
    """A wooden rocking horse on curved rockers (~180 tris)."""
    p = kit._P(B, x, y, z, yaw, "rocking_horse")
    for s in (-0.17, 0.17):
        prev = None
        for k in range(7):
            t = -1 + 2 * k / 6
            pt = (s, t * 0.5, 0.03 + 0.09 * t * t)
            if prev:
                p.rod(WOOD, prev, pt, 0.04, 4)
            prev = pt
    for (u, v) in ((-0.12, -0.28), (0.12, -0.28), (-0.12, 0.28), (0.12, 0.28)):
        p.rod(WOODL, (u * 1.3, v, 0.06), (u * 0.7, v * 0.8, 0.42), 0.04, 4)
    p.box(mat, -0.11, 0.11, -0.32, 0.32, 0.4, 0.6, f="xXyYZz")
    p.slab(mat, (-0.07, -0.3, 0.55), (0.07, -0.3, 0.55), (0.07, -0.45, 0.85), (-0.07, -0.45, 0.85), 0.12)
    p.box(mat, -0.07, 0.07, -0.68, -0.4, 0.76, 0.9, f="xXyYZz")
    p.box("CT_PlasterYellow", -0.02, 0.02, -0.5, -0.28, 0.82, 0.95, f="xXZ")          # the mane
    p.box("CT_PlasterYellow", -0.03, 0.03, 0.3, 0.36, 0.3, 0.55, f="xXyYZ")            # the tail
    p.box("CT_Leather", -0.12, 0.12, -0.1, 0.12, 0.6, 0.63, f="xXyYZ")                # the saddle
    p.rod(STEEL, (-0.12, -0.45, 0.8), (0.12, -0.45, 0.8), 0.015, 3)
    return p.done(footprint=(-0.2, 0.2, -0.6, 0.5))


def teddy(B, x, y, z=0.0, yaw=0.0, s=1.0, mat="CT_WoodLight"):
    """A big plush bear sitting (scale s: 1 = 0.55 m tall), ~120 tris."""
    p = kit._P(B, x, y, z, yaw, "teddy")
    L = lambda pr: [(r * s, h * s) for r, h in pr]
    p.lathe(mat, 0, 0, L([(0.12, 0.0), (0.17, 0.1), (0.15, 0.25), (0.09, 0.33)]), 8, top=True)
    p.lathe(mat, 0, -0.01 * s, L([(0.0, 0.31), (0.11, 0.36), (0.11, 0.45), (0.0, 0.52)]), 8, top=False)
    p.lathe("CT_Paper", 0, -0.11 * s, L([(0.0, 0.4), (0.045, 0.42), (0.0, 0.46)]), 5, top=False)
    for sx in (-1, 1):
        p.cyl(mat, sx * 0.08 * s, -0.01 * s, 0.5 * s, 0.53 * s, 0.035 * s, 5)
        p.rod(mat, (sx * 0.13 * s, 0, 0.27 * s), (sx * 0.2 * s, -0.08 * s, 0.14 * s), 0.07 * s, 4)
        p.rod(mat, (sx * 0.08 * s, -0.05 * s, 0.06 * s), (sx * 0.1 * s, -0.22 * s, 0.05 * s), 0.08 * s, 4)
    p.box("CT_PlasterRed", -0.07 * s, 0.07 * s, -0.11 * s, -0.08 * s, 0.31 * s, 0.34 * s, f="yZ")      # a bow
    p.box("CT_ConcreteDark", -0.05 * s, -0.03 * s, -0.101 * s, -0.1 * s, 0.46 * s, 0.48 * s, f="y")
    p.box("CT_ConcreteDark", 0.03 * s, 0.05 * s, -0.101 * s, -0.1 * s, 0.46 * s, 0.48 * s, f="y")
    return p.done(footprint=(-0.2 * s, 0.2 * s, -0.25 * s, 0.2 * s))


def ladder(B, x, y, z=0.0, yaw=0.0, h=3.2, rail=None):
    """[wall] A library ladder leaning on a brass rail (the rail along the shelving, w = rail)."""
    p = kit._P(B, x, y, z, yaw, "ladder")
    p.kind = "wall"
    foot, top = -0.85, -0.5
    for s in (-0.22, 0.22):
        p.rod(WOOD, (s, foot, 0.0), (s, top, h), 0.045, 4)
    for k in range(1, int(h / 0.3)):
        t = k * 0.3 / h
        v = foot + (top - foot) * t
        p.rod(WOODL, (-0.22, v, k * 0.3), (0.22, v, k * 0.3), 0.03, 3)
    if rail:
        p.rod(BRASS, (-rail / 2, -0.47, h - 0.02), (rail / 2, -0.47, h - 0.02), 0.025, 4)
    return p.done(footprint=(-0.25, 0.25, -0.9, -0.45))


def podium_round(B, x, y, z=0.0, r=1.4, steps=2, mat="CT_PlasterGrey", rim=BRASS, top_mat=None, solid=True):
    """A stepped round podium (each step 0.15 high, 0.4 narrower), brass nosings."""
    p = kit._P(B, x, y, z, 0.0, "podium_round")
    for k in range(steps):
        rr = r - 0.4 * k
        z0, z1 = 0.15 * k, 0.15 * (k + 1)
        p.cyl(mat, 0, 0, z0, z1 - 0.012, rr, 20, top=False)
        p.cyl(rim, 0, 0, z1 - 0.012, z1, rr + 0.008, 20, top=False)
        p.face(top_mat or mat, [(rr * math.cos(2 * math.pi * i / 20), rr * math.sin(2 * math.pi * i / 20), z1 + 0.001)
                                for i in range(20)])
    p.core(-r * 0.6, r * 0.6, -r * 0.6, r * 0.6, 0.02, 0.1)
    return p.done(solid=solid, top=0.15 * steps)


# ------------------------------------------------------------------------------------------------ floors
def medallion(m, cx, cy, z, r=1.4, disc_mat="CT_TileWhite"):
    """[flat] A round floor inlay straight into mesh m: brass ring, red ring, a terrazzo disc (pale), a red five-point
    star with a brass ring round it. Rings lie 2 mm apart in height so nothing fights."""
    def ring(mat, r0, r1, zz, n=32):
        for i in range(n):
            a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
            m.face(mat, [(cx + r0 * math.cos(a0), cy + r0 * math.sin(a0), zz), (cx + r1 * math.cos(a0), cy + r1 * math.sin(a0), zz),
                         (cx + r1 * math.cos(a1), cy + r1 * math.sin(a1), zz), (cx + r0 * math.cos(a1), cy + r0 * math.sin(a1), zz)])
    def disc(mat, rr, zz, n=24):
        m.face(mat, [(cx + rr * math.cos(2 * math.pi * i / n), cy + rr * math.sin(2 * math.pi * i / n), zz) for i in range(n)])
    disc(disc_mat, r, z)
    ring("CT_ConcreteDark", r - 0.12, r, z + 0.002)
    ring(BRASS, r - 0.16, r - 0.12, z + 0.002)
    ring("CT_PlasterRed", r * 0.55, r * 0.55 + 0.1, z + 0.002, 24)
    ring(BRASS, r * 0.55 - 0.03, r * 0.55, z + 0.002, 24)
    R, r_ = r * 0.5, r * 0.2
    pts = []
    for i in range(10):
        rr = R if i % 2 == 0 else r_
        a = math.pi / 2 + i * math.pi / 5
        pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a), z + 0.003))
    # the star as five kites round its middle (a concave polygon is not one face)
    for i in range(5):
        q = [(cx, cy, z + 0.003), pts[(2 * i - 1) % 10], pts[2 * i], pts[2 * i + 1]]
        m.face("CT_PlasterRed", q)
    for k in range(8):                                   # brass rays between the rings
        a = 2 * math.pi * (k + 0.5) / 8
        u, v = math.cos(a), math.sin(a)
        tx, ty = -v * 0.025, u * 0.025
        r0, r1 = r * 0.55 + 0.13, r - 0.2
        m.face(BRASS, [(cx + u * r0 - tx, cy + v * r0 - ty, z + 0.002), (cx + u * r1 - tx, cy + v * r1 - ty, z + 0.002),
                       (cx + u * r1 + tx, cy + v * r1 + ty, z + 0.002), (cx + u * r0 + tx, cy + v * r0 + ty, z + 0.002)])


def tiled_floor(B, x0, x1, y0, y1, z, cell="tile_7", tile=1.0, border=None, bw=0.15, skip=None):
    """[flat] A field of atlas pattern tiles (each tile one card, the cell cropped square), optional border strip of a
    flat material 2 mm higher. skip(x, y) -> True leaves a tile out (under a rug, a stair)."""
    p = kit._P(B, 0.0, 0.0, z, 0.0, "tiled_floor")
    p.kind = "flat"
    nx = max(1, int(round((x1 - x0) / tile)))
    ny = max(1, int(round((y1 - y0) / tile)))
    sx, sy = (x1 - x0) / nx, (y1 - y0) / ny
    u0, v0, u1, v1 = kit._uvrect(cell)
    asp = (u1 - u0) / max(1e-6, v1 - v0)
    fa = sx / sy
    rect = ((1 - fa / asp) / 2, 0.0, (1 + fa / asp) / 2, 1.0) if fa < asp else (0.0, (1 - asp / fa) / 2, 1.0, (1 + asp / fa) / 2)
    for i in range(nx):
        for j in range(ny):
            a, b = x0 + i * sx, x0 + (i + 1) * sx
            c, d = y0 + j * sy, y0 + (j + 1) * sy
            if skip and skip((a + b) / 2, (c + d) / 2):
                continue
            p.card_top(cell, a, b, c, d, 0.0, rect=rect)
    if border:
        zb = 0.002
        for (a0, a1, b0, b1) in ((x0, x1, y0, y0 + bw), (x0, x1, y1 - bw, y1), (x0, x0 + bw, y0 + bw, y1 - bw), (x1 - bw, x1, y0 + bw, y1 - bw)):
            p.face(border, [(a0, b0, zb), (a1, b0, zb), (a1, b1, zb), (a0, b1, zb)])
    return p.done()


# ------------------------------------------------------------------------------------------------ floor zones (fix pass)
def rects_minus(rect, holes):
    """The axis rectangle (x0, x1, y0, y1) less the hole rectangles, as a list of rectangles."""
    out = [rect]
    for hx0, hx1, hy0, hy1 in holes:
        nxt = []
        for x0, x1, y0, y1 in out:
            if hx1 <= x0 or hx0 >= x1 or hy1 <= y0 or hy0 >= y1:
                nxt.append((x0, x1, y0, y1))
                continue
            cx0, cx1, cy0, cy1 = max(x0, hx0), min(x1, hx1), max(y0, hy0), min(y1, hy1)
            for r in ((x0, cx0, y0, y1), (cx1, x1, y0, y1), (cx0, cx1, y0, cy0), (cx0, cx1, cy1, y1)):
                if r[1] - r[0] > 1e-3 and r[3] - r[2] > 1e-3:
                    nxt.append(r)
        out = nxt
    return out


def _flat(m, mat, x0, x1, y0, y1, z):
    m.face(mat, [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)])


def _frame(m, mat, rect, z, bw, holes=()):
    x0, x1, y0, y1 = rect
    for r in ((x0, x1, y0, y0 + bw), (x0, x1, y1 - bw, y1), (x0, x0 + bw, y0 + bw, y1 - bw), (x1 - bw, x1, y0 + bw, y1 - bw)):
        for q in rects_minus(r, holes):
            _flat(m, mat, *q, z)


def panel_parquet(m, rect, z, holes=(), sq=1.2, a="CT_Wood", b="CT_WoodLight", border="CT_WoodLight", bw=0.14, inlay="CT_ConcreteDark"):
    """[flat] Soviet panel parquet («щитовой паркет»): squares of two woods in a chequer, a light border frieze with a
    thin dark inlay line inside it. One field face, one face per light square, the border: cheap (2 tris a square)."""
    x0, x1, y0, y1 = rect
    for q in rects_minus((x0 + bw, x1 - bw, y0 + bw, y1 - bw), holes):
        _flat(m, a, *q, z)
    ix0, iy0 = x0 + bw + 0.03, y0 + bw + 0.03
    nx, ny = max(1, round((x1 - x0 - 2 * bw - 0.06) / sq)), max(1, round((y1 - y0 - 2 * bw - 0.06) / sq))
    sx, sy = (x1 - x0 - 2 * bw - 0.06) / nx, (y1 - y0 - 2 * bw - 0.06) / ny
    for i in range(nx):
        for j in range(ny):
            if (i + j) % 2:
                continue
            for q in rects_minus((ix0 + i * sx + 0.008, ix0 + (i + 1) * sx - 0.008, iy0 + j * sy + 0.008, iy0 + (j + 1) * sy - 0.008), holes):
                _flat(m, b, *q, z + 0.0015)
    _frame(m, border, rect, z + 0.0015, bw, holes)
    if inlay:
        _frame(m, inlay, (x0 + bw, x1 - bw, y0 + bw, y1 - bw), z + 0.0015, 0.025, holes)


def plank_floor(m, rect, z, holes=(), pitch=0.6, along="y", mat="CT_Wood", seam="CT_ConcreteDark", border="CT_WoodLight", bw=0.12):
    """[flat] A boarded floor: one field, dark seams every `pitch` along the boards, a border of light wood."""
    x0, x1, y0, y1 = rect
    for q in rects_minus((x0 + bw, x1 - bw, y0 + bw, y1 - bw), holes):
        _flat(m, mat, *q, z)
    if along == "y":
        u = x0 + bw + pitch
        while u < x1 - bw - 0.05:
            for q in rects_minus((u - 0.006, u + 0.006, y0 + bw, y1 - bw), holes):
                _flat(m, seam, *q, z + 0.0015)
            u += pitch
    else:
        v = y0 + bw + pitch
        while v < y1 - bw - 0.05:
            for q in rects_minus((x0 + bw, x1 - bw, v - 0.006, v + 0.006), holes):
                _flat(m, seam, *q, z + 0.0015)
            v += pitch
    _frame(m, border, rect, z + 0.0015, bw, holes)


def terrazzo_band(B, rect, z, holes=(), cell="tile_7", tile=1.6, border="CT_ConcreteDark", bw=0.14):
    """[flat] A terrazzo band (atlas cell tiles, square repeats about `tile` m) with a dark border strip."""
    x0, x1, y0, y1 = rect
    for q in rects_minus((x0 + bw, x1 - bw, y0 + bw, y1 - bw), holes):
        tiled_floor(B, q[0], q[1], q[2], q[3], z, cell=cell, tile=tile)
    _frame(B.detail, border, rect, z + 0.002, bw, holes)


# ------------------------------------------------------------------------------------------------ round 4: the first floor
# The sports department as a real department and the café as a cosy corner (2026-12-22, round 4). All cheap: a ball is
# a 6-sided lathe (36 tris), a ski a sheared slab, a racket a flat ring with a string face, cloths and curtains atlas
# cards; nothing adds a material slot.
def ball(p, mat, x, y, zc, r, segs=6, band=None):
    """A low-poly ball into piece p (local), centre (x, y, zc); band: a second material round the equator."""
    k = 0.72
    if band:
        p.lathe(mat, x, y, [(0.0, zc - r), (r * k, zc - r * k), (r, zc - r * 0.18)], segs, top=False)
        p.lathe(band, x, y, [(r, zc - r * 0.18), (r, zc + r * 0.18)], segs, top=False)
        p.lathe(mat, x, y, [(r, zc + r * 0.18), (r * k, zc + r * k), (0.0, zc + r)], segs, top=False)
    else:
        p.lathe(mat, x, y, [(0.0, zc - r), (r * k, zc - r * k), (r, zc), (r * k, zc + r * k), (0.0, zc + r)], segs, top=False)


SKI_MATS = ["CT_PlasterRed", "CT_PlasterBlue", "CT_WoodLight", "CT_PlasterYellow", "CT_Wood", "CT_PlasterGreen"]


def ski_rack(B, x, y, z=0.0, yaw=0.0, n=6, h=1.95, seed=0, solid=False):
    """[wall] Pairs of wooden skis standing in a wall rack (two rails, a slot board at the foot), the tips curled up
    and out, leather bindings, aluminium poles with their rings between the pairs; a price card on the foot board.
    Width n * 0.42 m. (~70 tris a pair.)"""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "ski_rack")
    p.kind = "wall"
    W = n * 0.42
    a = -W / 2
    for zr, dv in ((0.28, 0.32), (1.45, 0.12)):                       # the foot board stands out, the top rail is close
        p.box(WOOD, a - 0.05, -a + 0.05, -dv, -dv + 0.05 if zr > 1 else -0.02, zr - (0.06 if zr > 1 else 0.28), zr, f="xXyZ")
    for u in (a - 0.03, -a + 0.03):
        p.box(WOOD, u - 0.025, u + 0.025, -0.34, -0.005, 0.0, 0.3, f="xXy")
    p.card_front("price_0", -0.2, 0.2, 0.06, 0.24, -0.325)
    for i in range(n):
        u = a + 0.21 + i * 0.42
        mat = SKI_MATS[(i + seed) % len(SKI_MATS)]
        hh = h - rnd.uniform(0.0, 0.25)
        for s in (-0.045, 0.045):
            u0, u1 = u + s - 0.035, u + s + 0.035
            vb, vt = -0.27, -0.09                                     # foot out in the slot, top leaning on the rail
            zt = hh - 0.16
            bot = [(u0, vb, 0.02), (u1, vb, 0.02), (u1, vb + 0.02, 0.02), (u0, vb + 0.02, 0.02)]
            top = [(u0, vt, zt), (u1, vt, zt), (u1, vt + 0.02, zt), (u0, vt + 0.02, zt)]
            p.hexa(mat, bot, top, f="Z")
            tip = [(u0 + 0.008, vt - 0.07, hh), (u1 - 0.008, vt - 0.07, hh), (u1 - 0.008, vt - 0.05, hh), (u0 + 0.008, vt - 0.05, hh)]
            p.hexa(mat, top, tip, f="Z")
            zb_ = 0.78 + rnd.uniform(-0.02, 0.02)                     # the binding: a leather strap round the ski
            t = zb_ / zt
            vv = vb + (vt - vb) * t
            p.box("CT_Leather", u0 - 0.006, u1 + 0.006, vv - 0.012, vv + 0.03, zb_, zb_ + 0.07, f="xXy")
        if i < n - 1:                                                 # a pair of poles between the pairs of skis
            for s in (-0.03, 0.03):
                pu = u + 0.21 + s
                p.rod("CT_Aluminium", (pu, -0.3, 0.02), (pu, -0.1, 1.32), 0.016, 3)
                p.cyl("CT_Leather", pu, -0.27, 0.12, 0.14, 0.06, 5, top=True)
            p.box("CT_Leather", u + 0.16, u + 0.26, -0.12, -0.08, 1.3, 1.42, f="xXy")
    p.core(a, -a, -0.32, -0.02, 0.1, 1.2)
    return p.done(solid=solid, footprint=(a - 0.05, -a + 0.05, -0.35, 0.0))


def sledge(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterRed", back=True, rope=True):
    """A child's sledge («санки»): two flat steel runners curled up at the front (-y), four posts, a seat of slats
    in two colours, a bent back rail, a rope on the front. 0.4 x 0.85 x 0.3 m (~150 tris)."""
    p = kit._P(B, x, y, z, yaw, "sledge")
    for s in (-0.17, 0.17):
        pts = [(s, 0.42, 0.012), (s, -0.3, 0.012), (s, -0.4, 0.05), (s, -0.42, 0.12), (s, -0.36, 0.2)]
        for a_, b_ in zip(pts, pts[1:]):
            p.rod("CT_Steel", a_, b_, 0.022, 4)
        for v in (-0.24, 0.26):
            p.rod("CT_Steel", (s, v, 0.02), (s * 0.9, v, 0.2), 0.02, 4)
    for k in range(5):
        v = -0.3 + k * 0.14
        p.box(mat if k % 2 == 0 else "CT_PlasterYellow", -0.2, 0.2, v, v + 0.11, 0.2, 0.225, f="xXyYZ")
    if back:
        for s in (-0.16, 0.16):
            p.rod("CT_Steel", (s, 0.33, 0.22), (s, 0.4, 0.42), 0.016, 3)
        p.rod("CT_Steel", (-0.16, 0.4, 0.42), (0.16, 0.4, 0.42), 0.016, 3)
        p.box(mat, -0.16, 0.16, 0.37, 0.39, 0.31, 0.38, f="yYZ")
    if rope:
        p.tube("CT_PlasterGrey", [(-0.17, -0.36, 0.2), (-0.05, -0.55, 0.012), (0.2, -0.62, 0.012), (0.35, -0.45, 0.012)], 0.012, 3)
    return p.done(footprint=(-0.22, 0.22, -0.45, 0.44))


def ball_nets(B, x, y, z=0.0, yaw=0.0, n=4, zt=2.15, seed=0, mats=None):
    """[wall] A rail of pegs with balls hanging in string bags («авоська» nets): each a cord from the peg, three
    strands round the ball, the ball. Width n * 0.42 m (~90 tris a bag)."""
    rnd = random.Random(seed)
    mats = mats or [("CT_PlasterRed", "CT_TileWhite"), ("CT_TileWhite", None), ("CT_Leather", None),
                    ("CT_PlasterBlue", "CT_PlasterYellow"), ("CT_PlasterYellow", None), ("CT_PlasterGreen", "CT_TileWhite")]
    p = kit._P(B, x, y, z, yaw, "ball_nets")
    p.kind = "wall"
    W = n * 0.42
    p.box(WOOD, -W / 2, W / 2, -0.05, -0.002, zt - 0.05, zt + 0.05, f="xXyZz")
    for i in range(n):
        u = -W / 2 + 0.21 + i * 0.42
        p.rod(WOODL, (u, -0.05, zt), (u, -0.11, zt + 0.02), 0.02, 4)
        r = rnd.choice((0.11, 0.12, 0.13))
        drop = rnd.uniform(0.28, 0.4)
        zc = zt - drop - r
        vc = -0.035 - r
        knot = (u, -0.1, zt - drop + 0.06)
        p.rod("CT_PlasterGrey", (u, -0.1, zt + 0.01), knot, 0.008, 3)
        mt, band = mats[(i + seed) % len(mats)]
        ball(p, mt, u, vc, zc, r, 6, band)
        for k in range(3):                                            # the net's strands over the front of the ball
            a = math.radians(-150 + k * 60)
            mid = (u + math.cos(a) * r * 1.03, vc + math.sin(a) * r * 1.03, zc + 0.02)
            bot = (u, vc, zc - r - 0.008)
            p.rod("CT_PlasterGrey", knot, mid, 0.007, 3)
            p.rod("CT_PlasterGrey", mid, bot, 0.007, 3)
    return p.done(footprint=(-W / 2, W / 2, -0.33, 0.0))


def ball_bin(B, x, y, z=0.0, yaw=0.0, r=0.32, h=0.6, n=6, seed=0, solid=False):
    """A round wire bin full of balls (the top layer piled over the rim): steel slats, two hoops, the balls."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "ball_bin")
    p.cyl("CT_Steel", 0, 0, 0.0, 0.03, r * 0.95, 8, r1=r, top=False)
    for k in range(8):
        a = 2 * math.pi * (k + 0.5) / 8
        p.rod("CT_Steel", (r * math.cos(a), r * math.sin(a), 0.02), (r * 1.05 * math.cos(a), r * 1.05 * math.sin(a), h), 0.014, 3)
    for zz in (0.3, h):
        p.lathe("CT_SteelRed", 0, 0, [(r * 1.04 + 0.005, zz - 0.02), (r * 1.04 + 0.005, zz)], 8, top=False)
    p.cyl("CT_PlasterGrey", 0, 0, 0.02, h - 0.1, r * 0.98, 8, top=True)              # the balls under the top layer
    pal = ["CT_PlasterRed", "CT_PlasterBlue", "CT_TileWhite", "CT_Leather", "CT_PlasterYellow", "CT_PlasterGreen"]
    for k in range(n):
        a = 2 * math.pi * k / max(1, n - 1)
        rr = 0.0 if k == 0 else r * 0.55
        br = rnd.uniform(0.1, 0.12)
        ball(p, pal[(k + seed) % len(pal)], rr * math.cos(a), rr * math.sin(a), h - 0.06 + br * (0.9 if k == 0 else 0.5), br, 6)
    return p.done(solid=solid, footprint=(-r, r, -r, r))


def racket_board(B, x, y, z=0.0, yaw=0.0, w=1.6, h=1.1, zb=1.0, n=5, seed=0):
    """[wall] A pegboard of rackets: tennis rackets (an oval wooden head with its strings, the throat, a leather
    grip) and badminton ones (smaller, steel), a tube of shuttlecocks and a tin of balls on a little shelf."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "racket_board")
    p.kind = "wall"
    a, b = -w / 2, w / 2
    p.box("CT_WoodLight", a, b, -0.02, -0.002, zb, zb + h, f="xXyZz")
    for zz in (zb, zb + h - 0.04):
        p.box(WOOD, a - 0.02, b + 0.02, -0.035, -0.002, zz - 0.0, zz + 0.04, f="xXyZz")
    p.box(WOOD, a + 0.1, b - 0.1, -0.17, -0.02, zb + 0.12, zb + 0.14, f="xXyZz")             # the little shelf
    for k in range(4):
        p.cyl("CT_TileWhite", a + 0.2 + k * 0.08, -0.09, zb + 0.14, zb + 0.19, 0.032, 6)
        p.cyl("CT_PlasterYellow", a + 0.2 + k * 0.08, -0.09, zb + 0.19, zb + 0.23, 0.032, 6, r1=0.012)
    p.cyl("CT_PlasterRed", b - 0.3, -0.09, zb + 0.14, zb + 0.34, 0.04, 6)                  # a tin of tennis balls
    p.cyl("CT_TileWhite", b - 0.2, -0.09, zb + 0.14, zb + 0.34, 0.04, 6)
    for i in range(n):
        u = a + (i + 0.5) * w / n
        tennis = (i % 3) != 2
        R = (0.13, 0.16) if tennis else (0.09, 0.11)
        zc = zb + h - 0.08 - R[1] + rnd.uniform(-0.03, 0.02)
        frame = rnd.choice(("CT_Wood", "CT_WoodLight", "CT_PlasterRed")) if tennis else rnd.choice(("CT_Steel", "CT_PlasterBlue"))
        segs = 10
        yf = -0.04
        rim_o = [(u + R[0] * math.cos(2 * math.pi * k / segs), yf, zc + R[1] * math.sin(2 * math.pi * k / segs)) for k in range(segs)]
        tw = 0.022
        rim_i = [(u + (R[0] - tw) * math.cos(2 * math.pi * k / segs), yf, zc + (R[1] - tw) * math.sin(2 * math.pi * k / segs)) for k in range(segs)]
        for k in range(segs):
            j = (k + 1) % segs
            p.face(frame, [rim_o[k], rim_i[k], rim_i[j], rim_o[j]])
        p.face("CT_Paper", [(q[0], yf + 0.004, q[2]) for q in rim_i])                       # the strings
        L = 0.3 if tennis else 0.26
        p.rod(frame, (u - 0.03, yf + 0.006, zc - R[1] + 0.01), (u, yf + 0.006, zc - R[1] - 0.1), 0.016, 3)
        p.rod(frame, (u + 0.03, yf + 0.006, zc - R[1] + 0.01), (u, yf + 0.006, zc - R[1] - 0.1), 0.016, 3)
        p.box("CT_Leather" if tennis else "CT_TileWhite", u - 0.017, u + 0.017, yf - 0.006, yf + 0.03, zc - R[1] - L + 0.02,
              zc - R[1] - 0.09, f="xXyz")
        p.rod(STEEL, (u, -0.002, zc + R[1] + 0.03), (u, -0.05, zc + R[1] + 0.02), 0.01, 3)        # the peg
    return p.done(footprint=(a, b, -0.18, 0.0))


def tent(B, x, y, z=0.0, yaw=0.0, w=1.5, L=2.1, h=1.15, mat="CT_PlasterGreen", inner="CT_PlasterYellow", seed=0, solid=True):
    """A ridge tent pitched for show: two slopes (outside mat, the inside lighter), the back gable, the front door
    with one flap closed and the other tied back, a groundsheet, poles, guy lines to pegs, a sleeping bag inside. The
    door faces -y. ~140 tris."""
    p = kit._P(B, x, y, z, yaw, "tent")
    a, b = -w / 2, w / 2
    f0, f1 = -L / 2, L / 2
    e = 0.004
    p.face("CT_PlasterGrey", [(a - 0.05, f0 - 0.05, 0.004), (b + 0.05, f0 - 0.05, 0.004), (b + 0.05, f1 + 0.05, 0.004), (a - 0.05, f1 + 0.05, 0.004)])
    for s in (-1, 1):                                                 # slopes: outside then inside
        bx = s * w / 2
        out = [(bx, f0, 0.01), (0.0, f0, h), (0.0, f1, h), (bx, f1, 0.01)]
        if s > 0:
            out = out[::-1]
        p.face(mat, out)
        p.face(inner, [(q[0] - s * e, q[1], q[2] - e) for q in out[::-1]])
    p.face(mat, [(b, f1, 0.01), (0.0, f1, h), (a, f1, 0.01)][::-1])                 # back gable outside (+y)
    p.face(inner, [(b, f1 - e, 0.01), (0.0, f1 - e, h), (a, f1 - e, 0.01)])
    # front: the left flap closed (a triangle from the ridge to the middle), the right one tied back in a roll
    p.face(mat, [(a, f0, 0.01), (0.0, f0, 0.01), (0.0, f0, h)])
    p.face(inner, [(0.0, f0 + e, h), (0.0, f0 + e, 0.01), (a, f0 + e, 0.01)])
    p.rod(mat, (b * 0.8, f0 - 0.02, 0.1), (b * 0.12, f0 - 0.02, h * 0.86), 0.07, 4)
    p.face("CT_PlasterGrey", [(a + 0.06, f0 + 0.02, 0.006), (b - 0.06, f0 + 0.02, 0.006), (b - 0.06, f1 - 0.02, 0.006), (a + 0.06, f1 - 0.02, 0.006)])
    for v in (f0 - 0.03, f1 + 0.03):                                  # poles and guy lines to pegs
        p.rod("CT_Aluminium", (0.0, v, 0.0), (0.0, v, h + 0.08), 0.022, 4)
        vv = v + (-0.5 if v < 0 else 0.5)
        p.rod("CT_PlasterGrey", (0.0, v, h + 0.05), (0.0, vv, 0.0), 0.007, 3)
        p.box("CT_Wood", -0.015, 0.015, vv - 0.015, vv + 0.015, 0.0, 0.08, f="xXyYZ")
    for s in (-1, 1):
        for v in (f0 + 0.3, f1 - 0.3):
            p.rod("CT_PlasterGrey", (s * w / 4, v, h / 2), (s * (w / 2 + 0.4), v, 0.0), 0.006, 3)
    p.cushion("CT_PlasterBlue", 0.0, b - 0.18, f0 + 0.12, f1 - 0.25, 0.006, 0.1, 0.02)      # the sleeping bag
    p.box("CT_PlasterRed", 0.03, b - 0.22, f1 - 0.45, f1 - 0.25, 0.1, 0.16, f="xXyYZ")       # its pillow
    p.core(-w * 0.3, -0.02, f0 + 0.1, f1 - 0.1, 0.03, 0.4)              # behind the closed flap, out of sight
    p.core(0.03, b - 0.22, f0 + 0.15, f1 - 0.3, 0.01, 0.08)              # under the sleeping bag
    return p.done(solid=solid, footprint=(a - 0.05, b + 0.05, f0 - 0.1, f1 + 0.1))


def rucksack(B, x, y, z=0.0, yaw=0.0, mat="CT_PlasterGreen", seed=0):
    """A canvas rucksack standing up, flap over the top, a side pocket, a rolled mat strapped on top (~60 tris)."""
    p = kit._P(B, x, y, z, yaw, "rucksack")
    p.cushion(mat, -0.17, 0.17, -0.1, 0.12, 0.0, 0.5, 0.02)
    p.box(mat, -0.16, 0.16, -0.13, 0.08, 0.42, 0.52, f="xXyZ")
    p.box("CT_Leather", -0.1, -0.06, -0.135, -0.12, 0.2, 0.45, f="yZ")
    p.box("CT_Leather", 0.06, 0.1, -0.135, -0.12, 0.2, 0.45, f="yZ")
    p.box(mat, -0.12, 0.12, -0.16, -0.1, 0.06, 0.25, f="xXyZ")
    p.rod("CT_PlasterRed", (-0.22, 0.01, 0.6), (0.22, 0.01, 0.6), 0.13, 6)
    return p.done(footprint=(-0.2, 0.2, -0.16, 0.12))


def table_cloth(B, x, y, z, yaw=45.0, r=0.42, drop=0.16, cell="fabric_4", s=0.5, mat="CT_TileWhite"):
    """[flat] A round white cloth laid over a round table top at z, falling in a flared skirt, with a square napkin of a
    fabric cell laid diamond-wise on top (~32 tris)."""
    p = kit._P(B, x, y, z, yaw, "table_cloth")
    p.kind = "flat"                                   # it hangs over the table's edge: not a prop standing on something
    p.lathe(mat, 0, 0, [(r + 0.07, -drop), (r + 0.025, -drop * 0.35), (r + 0.004, 0.0), (r * 0.9, 0.004)], 12, top=True,
            a0=0.0)
    h = s / 2
    p.card_top(cell, -h, h, -h, h, 0.008)
    return p.done(footprint=(-0.3, 0.3, -0.3, 0.3))


def cafe_curtain(B, x, y, z=0.0, yaw=0.0, w=2.0, z0=0.75, z1=1.55, cell="fabric_4", rod=BRASS, folds=6):
    """[wall] A café half-curtain on a brass rod across the lower half of a window: gathered (a zigzag of cards, so it
    reads as folds), a frill strip on top. (x, y) = the middle of the window on the inner wall face."""
    p = kit._P(B, x, y, z, yaw, "cafe_curtain")
    p.kind = "wall"
    p.rod(rod, (-w / 2 - 0.05, -0.07, z1 + 0.02), (w / 2 + 0.05, -0.07, z1 + 0.02), 0.018, 4)
    for s in (-1, 1):
        p.rod(rod, (s * (w / 2 + 0.03), -0.005, z1 + 0.02), (s * (w / 2 + 0.03), -0.07, z1 + 0.02), 0.014, 3)
    k = folds * 2
    T = max(z1 - z0, 0.45)                                            # one repeat of the cell is T m square
    cw = w / k / T
    for i in range(k):
        xa, xb = -w / 2 + w * i / k, -w / 2 + w * (i + 1) / k
        ya, yb = (-0.05, -0.09) if i % 2 == 0 else (-0.09, -0.05)
        ua = (i * cw) % 1.0
        ua = min(ua, 1.0 - cw)
        p.card(cell, (xa, ya, z0), (xb, yb, z0), (xb, yb, z1), (xa, ya, z1), rect=(ua, 0.0, ua + cw, (z1 - z0) / T))
    return p.done(footprint=(-w / 2, w / 2, -0.1, 0.0))


def cake_stand(B, x, y, z, yaw=0.0, mat="CT_PlasterPink", glass=True):
    """[prop] A torte on a footed glass stand under a glass dome (on a counter top at z)."""
    p = kit._P(B, x, y, z, yaw, "cake_stand")
    p.kind = "prop"
    p.lathe("CT_Glass", 0, 0, [(0.07, 0.0), (0.03, 0.02), (0.025, 0.09), (0.15, 0.1)], 8, top=True)
    p.cyl("CT_Wood", 0, 0, 0.1, 0.15, 0.12, 8)
    p.cyl(mat, 0, 0, 0.15, 0.18, 0.12, 8, r1=0.115)
    for k in range(6):
        a = 2 * math.pi * k / 6
        p.box("CT_PlasterRed", 0.08 * math.cos(a) - 0.01, 0.08 * math.cos(a) + 0.01, 0.08 * math.sin(a) - 0.01,
              0.08 * math.sin(a) + 0.01, 0.18, 0.2, f="xXyYZ")
    if glass:
        p.lathe("CT_Glass", 0, 0, [(0.15, 0.1), (0.15, 0.24), (0.1, 0.31), (0.0, 0.33)], 8, top=False)
        p.lathe(BRASS, 0, 0, [(0.02, 0.33), (0.015, 0.36)], 5, top=True)
    return p.done()


def _cake(p, rnd, u, v, z, r=None):
    r = r or rnd.choice((0.09, 0.1, 0.11))
    base = rnd.choice(("CT_Wood", "CT_WoodLight", "CT_PlasterYellow"))
    top = rnd.choice(("CT_TileWhite", "CT_PlasterPink", "CT_Wood", "CT_PlasterYellow"))
    p.cyl(base, u, v, z, z + 0.05, r, 8, top=False)
    p.cyl(top, u, v, z + 0.05, z + 0.075, r, 8, r1=r * 0.95)
    p.box("CT_PlasterRed", u - 0.012, u + 0.012, v - r * 0.55 - 0.012, v - r * 0.55 + 0.012, z + 0.075, z + 0.095, f="xXyYZ")


def cake_counter(B, x, y, z=0.0, yaw=0.0, w=1.5, d=0.62, h=0.95, seed=0, solid=True):
    """The café's cake counter (customer side -y): a light wooden counter with a pink front panel and a white top,
    tortes along the front of the top, a two-tier open étagère behind them (tortes below, pastries above), a price
    card on the front, a torte under a glass dome at one end and one being cut on a stand at the other."""
    rnd = random.Random(seed)
    p = kit._P(B, x, y, z, yaw, "cake_counter")
    a, b = -w / 2, w / 2
    p.box(WOODL, a, b, -d / 2, d / 2, 0.06, h - 0.04, f="xXyY")
    p.box("CT_ConcreteDark", a + 0.03, b - 0.03, -d / 2 + 0.03, d / 2 - 0.03, 0.0, 0.06, f="xXyY")
    p.face("CT_PlasterPink", [(a + 0.06, -d / 2 - 0.004, 0.14), (b - 0.06, -d / 2 - 0.004, 0.14), (b - 0.06, -d / 2 - 0.004, h - 0.12),
                              (a + 0.06, -d / 2 - 0.004, h - 0.12)])
    p.bev("CT_TileWhite", a - 0.03, b + 0.03, -d / 2 - 0.03, d / 2 + 0.01, h - 0.04, h, b=0.01)
    p.card_front("price_1", -0.22, 0.22, h - 0.3, h - 0.16, -d / 2 - 0.008)
    n = max(2, int((w - 0.5) / 0.3))
    for i in range(n):                                                # tortes along the front of the top
        u = a + 0.45 + i * (w - 0.9) / max(1, n - 1)
        _cake(p, rnd, u, -d / 2 + 0.17, h)
    for k, (zt, dv, ww) in enumerate(((h + 0.26, 0.24, w - 0.5), (h + 0.48, 0.18, w - 0.8))):     # the étagère
        v0, v1 = d / 2 - 0.06 - dv, d / 2 - 0.06
        p.box("CT_Glass", -ww / 2, ww / 2, v0, v1, zt - 0.012, zt, f="xXyYZz")
        p.box(BRASS, -ww / 2, ww / 2, v0 - 0.006, v0, zt - 0.02, zt, f="yZ")
        for u in (-ww / 2 + 0.02, ww / 2 - 0.02):
            p.rod(BRASS, (u, (v0 + v1) / 2, h if k == 0 else h + 0.26), (u, (v0 + v1) / 2, zt - 0.012), 0.016, 4)
        if k == 0:
            for i in range(3):
                _cake(p, rnd, -ww / 2 + 0.14 + i * (ww - 0.28) / 2, (v0 + v1) / 2, zt, r=0.085)
        else:
            u = -ww / 2 + 0.05
            while u < ww / 2 - 0.1:                                   # pastries: eclairs and «картошка» in a row
                p.box(rnd.choice(("CT_Wood", "CT_PlasterYellow", "CT_PlasterPink", "CT_TileWhite")), u, u + 0.08,
                      v0 + 0.04, v1 - 0.04, zt, zt + 0.035, f="xXyYZ")
                u += 0.11
    p.core(a + 0.05, b - 0.05, -d / 2 + 0.05, d / 2 - 0.05, 0.1, h - 0.06)
    r = p.done(solid=solid, top=h, front=0.6)
    cake_stand(B, *_w(B, x, y, yaw, b - 0.17, -0.08), z + h, yaw, mat="CT_PlasterPink")
    cake_stand(B, *_w(B, x, y, yaw, a + 0.17, -0.08), z + h, yaw, mat="CT_TileWhite", glass=False)    # the one being cut
    return r


def _w(B, x, y, yaw, u, v):
    a = math.radians(yaw)
    return (x + u * math.cos(a) - v * math.sin(a), y + u * math.sin(a) + v * math.cos(a))


def runner(B, x0, x1, y0, y1, z, cell="rug_3", along="x", tile=None):
    """[flat] A carpet runner («дорожка»): the cell repeated along its length (square repeats, the stripes along the
    runner), a dark edge line each side."""
    p = kit._P(B, 0.0, 0.0, z, 0.0, "runner")
    p.kind = "flat"
    if along == "x":
        wd = y1 - y0
        t = tile or wd
        n = max(1, int(round((x1 - x0) / t)))
        sx = (x1 - x0) / n
        for i in range(n):
            p.card_top(cell, x0 + i * sx, x0 + (i + 1) * sx, y0, y1, 0.0)
    else:
        wd = x1 - x0
        t = tile or wd
        n = max(1, int(round((y1 - y0) / t)))
        sy = (y1 - y0) / n
        for i in range(n):
            p.card_top(cell, x0, x1, y0 + i * sy, y0 + (i + 1) * sy, 0.0, turn=1)
    return p.done()


def wall_cards(B, p0, p1, z0, z1, cell, tile=0.6, skip=None, off=0.006, name="wallpaper"):
    """[wall] Wallpaper on any straight wall: an atlas cell per tile from world point p0 to p1 (seen from the room,
    p0 on the left), `off` m in front of the wall face. skip(t, z) -> True leaves a tile out (t = 0..1 along the wall,
    z over the floor): windows, doors, things on the wall."""
    p = kit._P(B, 0.0, 0.0, 0.0, 0.0, name)
    p.kind = "flat"
    dx, dy = p1[0] - p0[0], p1[1] - p0[1]
    L = math.hypot(dx, dy)
    ux, uy = dx / L, dy / L
    nx, ny = uy, -ux                                       # the wall's normal into the room (p0 left, p1 right)
    q0 = (p0[0] + nx * off, p0[1] + ny * off)
    n = max(1, int(round(L / tile)))
    m = max(1, int(round((z1 - z0) / tile)))
    st_, sz = L / n, (z1 - z0) / m
    for i in range(n):
        for j in range(m):
            a, b = i * st_, (i + 1) * st_
            c, e = z0 + j * sz, z0 + (j + 1) * sz
            if skip and skip((a + b) / 2 / L, (c + e) / 2):
                continue
            A = (q0[0] + ux * a, q0[1] + uy * a)
            Bp = (q0[0] + ux * b, q0[1] + uy * b)
            p.card(cell, (A[0], A[1], c), (Bp[0], Bp[1], c), (Bp[0], Bp[1], e), (A[0], A[1], e))
    return p.done()


def wall_band(B, p0, p1, z0, z1, mat, off=0.006, gaps=()):
    """[flat] A flat band of a material on a wall from p0 to p1 (room seen with p0 left), z0..z1 over the floor's
    z (absolute), `off` m out from the face; gaps: (t0, t1) fractions along the wall left out (windows)."""
    m = B.detail
    dx, dy = p1[0] - p0[0], p1[1] - p0[1]
    L = math.hypot(dx, dy)
    ux, uy = dx / L, dy / L
    nx, ny = uy, -ux
    spans, t = [], 0.0
    for g0, g1 in sorted(gaps):
        if g0 > t:
            spans.append((t, g0))
        t = max(t, g1)
    if t < 1.0:
        spans.append((t, 1.0))
    for t0, t1 in spans:
        A = (p0[0] + dx * t0 + nx * off, p0[1] + dy * t0 + ny * off)
        Bp = (p0[0] + dx * t1 + nx * off, p0[1] + dy * t1 + ny * off)
        m.face(mat, [(A[0], A[1], z0), (Bp[0], Bp[1], z0), (Bp[0], Bp[1], z1), (A[0], A[1], z1)])


def pingpong_table(B, x, y, z=0.0, yaw=0.0, L=2.74, W=1.525, h=0.76, top="CT_PlasterGreen", seed=0, solid=True):
    """A table-tennis table for show: the green top with its white lines, the net on two clamps, folding legs, two bats
    and a ball left on it (~130 tris). Long side along x."""
    p = kit._P(B, x, y, z, yaw, "pingpong_table")
    a, b = -L / 2, L / 2
    p.box(top, a, b, -W / 2, W / 2, h - 0.03, h, f="xXyYZ")
    zt = h + 0.002
    for (x0, x1, y0, y1) in ((a, b, -W / 2, -W / 2 + 0.02), (a, b, W / 2 - 0.02, W / 2), (a, a + 0.02, -W / 2, W / 2),
                             (b - 0.02, b, -W / 2, W / 2), (a, b, -0.0015, 0.0015)):
        p.face("CT_TileWhite", [(x0, y0, zt), (x1, y0, zt), (x1, y1, zt), (x0, y1, zt)])
    for u in (a + 0.25, b - 0.25):
        for v in (-W / 2 + 0.15, W / 2 - 0.15):
            p.box("CT_Steel", u - 0.02, u + 0.02, v - 0.02, v + 0.02, 0.0, h - 0.03, f="xXyY")
        p.box("CT_Steel", u - 0.015, u + 0.015, -W / 2 + 0.15, W / 2 - 0.15, 0.12, 0.15, f="xXyYZ")
    p.box("CT_PlasterGrey", -0.004, 0.004, -W / 2 - 0.15, W / 2 + 0.15, h, h + 0.15, f="xX")
    p.box("CT_TileWhite", -0.006, 0.006, -W / 2 - 0.15, W / 2 + 0.15, h + 0.14, h + 0.155, f="xXZ")
    for v in (-W / 2 - 0.15, W / 2 + 0.15):
        p.box("CT_Steel", -0.015, 0.015, v - 0.015, v + 0.015, h - 0.05, h + 0.16, f="xXyYZ")
    for (u, v, ang, mat) in ((a + 0.55, -0.25, 30.0, "CT_PlasterRed"), (b - 0.7, 0.3, 200.0, "CT_PlasterRed")):
        c, s_ = math.cos(math.radians(ang)), math.sin(math.radians(ang))
        p.cyl(mat, u, v, h + 0.003, h + 0.013, 0.075, 6)
        p.box("CT_Wood", u + c * 0.07 - 0.02, u + c * 0.07 + 0.02 + c * 0.06, v + s_ * 0.07 - 0.015, v + s_ * 0.07 + 0.015,
              h + 0.003, h + 0.02, f="xXyYZ")
    ball(p, "CT_TileWhite", 0.4, 0.1, h + 0.022, 0.02, 4)
    p.core(a + 0.3, b - 0.3, -W / 2 + 0.2, W / 2 - 0.2, h - 0.026, h - 0.006)        # inside the top
    return p.done(solid=solid, top=h, footprint=(a, b, -W / 2 - 0.15, W / 2 + 0.15))
