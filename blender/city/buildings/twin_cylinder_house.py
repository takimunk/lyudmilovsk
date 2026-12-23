"""Twin-cylinder house: two interlocking white plaster drums (the 1920s Moscow avant-garde idea of a house made of
cylinders), 3 storeys, flat roof terrace. Original design in the spirit of Konstantin Melnikov's cylinder-house
experiments and the rationalist "social condenser" houses - not a copy of any building.

Plot 25 x 20 m, max 12 m: footprint ~15 x 17.5 m, height 11.95 m (roof terrace at 9.9 m + stair drum + pergola).

Massing (frame: x along the street, y inland):
  front drum  R 5.3 m  centre (2.0, 6.0)   - cut by a vertical loggia notch (4.8 m wide, 2.2 m deep behind the drum
                                             line) on the street side: 3-storey glazed front (concrete piers),
                                             street door at the bottom, curved balconies with red railings at
                                             floors 1 and 2, the roof slab bridges the notch like a canopy.
  back drum   R 5.5 m  centre (-2.2, 12.6) - the dense "honeycomb": elongated hexagonal windows in a staggered
                                             pattern all round, 6 rows (2 per storey). Hex openings are really cut
                                             into the wall with reveals; window cards sit behind them.
  Drums are 40-gon prisms; the walls exist only where a drum is outside the other one (true interlock, one
  shared floor). Roof: bitumen terrace with railing round the edge, timber deck + pergola over the front drum,
  a round stair head with a red cap on the back drum.
Flats (4): 0-01 ground flat in the back drum (3 beds); 0-02 small ground flat in the front drum (1 bed);
  1-01 maisonette (floors 1-2) in the front drum behind the big glazing (3 beds); 1-02 maisonette (floors 1-2) in the
  back drum (3 beds). One street entrance "main" in the loggia leading to a small lobby (stair window right of the door).
Not enterable (people walk to the door and vanish).
Ideas for later: interior lobby, hex shutters with night glow patterns, planters on the balconies, a shared roof
  garden with a sundial; CT_Plaster variant with a faint pink for the back drum.
Kit notes: windows are placed with B.window() and explicit CCW corners (hex holes are cut by this module itself).
"""
import math

import dress_kit as dk
import interior_kit as kit
from citykit import geom, prism, triangulate, DOOR_W
from _surrounds import add_surrounds
import _homekit as hk
import moving_parts as mp
import _homes3kit as h3
import _r10drumkit as dr

INFO = {
    "name_ru": "Дом из двух цилиндров", "name_en": "Twin-Cylinder House",
    "style": "constructivism", "use": "residential",
    "inspired_by": "Konstantin Melnikov's 1920s cylinder-house experiments in Moscow (hexagonal window honeycomb), "
                   "rationalist avant-garde of the 1920s",
}

C1, R1 = (2.0, 6.0), 5.3          # front drum
C2, R2 = (-2.2, 12.6), 5.5        # back drum
N = 40
DA = 2 * math.pi / N
ST = 3.3                          # storey height
ZW = 9.55                         # top of the walls; roof slab 9.55..9.9
ZR = 9.9
NW = 2.4                          # notch half width
YC = 2.9                          # notch back wall (chord wall) y
HA, HB, HC = 0.38, 0.13, 0.70     # hexagon: half width at the points, half width of top/bottom, half height
DEPTH = 0.22
INNER = 0.35
# ---- per-plot variant parameters
NS = 3                            # storeys (3 -> 11.95 m; 4 -> 15.25 m: the maisonettes get one more floor)
RAIL = "CT_SteelRed"              # balcony railings and door canopy
CAP = "CT_PlasterRed"             # stair-head cap
DRUM2 = "CT_Plaster"              # plaster of the back (honeycomb) drum
CEIL = 3.15                       # ceiling of the ground floor (hex windows end at 3.12)
ALT = "tank"                      # studio corner: "tank" (aquarium + workbench) | "wheel" (potter's wheel)
SEED = 1
VARIANTS = {
    "P-T1H3": {"NS": 4, "RAIL": "CT_Steel", "CAP": "CT_PlasterBlue", "DRUM2": "CT_PlasterYellow",
               "ALT": "tank", "SEED": 1},                                                             # 40 x 30, max 18 m
    "P-T3H1": {"RAIL": "CT_SteelWhite", "CAP": "CT_PlasterGreen", "DRUM2": "CT_PlasterPink",
               "ALT": "wheel", "SEED": 5},                                                            # 25 x 20, max 12 m
}


# ---- round 10 (2026-12-23): the two living drums told by their families (keyed by ALT: "tank" = the Tadesses in P-T1H3,
# "wheel" = the Okonkwos in P-T3H1). Valentina (79) paints fish and the sea and Hamish (77) fishes at dawn: fifty years of
# a sea-blue drum over a dark varnished dado, old ticking-stripe paper behind the sofa, worn dark parquet with a pale path
# from the stair to the kettle, a patchwork quilt, a brown leather sofa, a faded green silk абажур and a brass picture
# light on the rescued sun. The Okonkwos (Yasmin 37, a barber who comes home late; Mads 39, a potter away for two weeks;
# Emiliano 8, whales): a sunny ochre drum over a terracotta dado, terracotta rings round the hexagons, Mads's blue hexagon
# tiles behind the sofa under clay-pink paint, painted red floorboards worn to the wood, clay footprints, a whale on the bedspread, a mustard sofa, a yellow enamel lamp
# over the table and a big paper lantern, Emiliano's drawings pegged on a string.
LOOK = {
    "tank": dict(drum="CT_PlasterBlue", dado="CT_Wood", dado_h=0.9, rail="CT_WoodLight", skirt="CT_Wood",
                 ceil="CT_ShipCream", ceil_band=None, hex_ring="CT_Brass", hex_pane="CT_TileWhite",
                 waist_lower="CT_Wood", waist_upper="fabric_5", waist_dado=0.95, waist_rail="CT_WoodLight",
                 waist_frieze="CT_ShipCream", waist_prail=2.45, waist_tile=0.6,
                 sofa="CT_Leather", arm="CT_PlasterRed", chairs="CT_Wood", blanket="CT_ShipCream",
                 quilt=("rug_5", "CT_PlasterBlue", 0.55), rug=("rug_0", False, 2.3, 1.7), lampshade="CT_PlasterGreen",
                 pot="CT_PlasterRed", cloth_border="CT_PlasterBlue", towel="CT_PlasterBlue",
                 cushions=("CT_PlasterYellow", "CT_ShipNavy"),
                 dine=dict(lumens=400, colour="#FFB874", radius=4.3), sofa_lamp=dict(lumens=260, colour="#FFC27A", radius=3.6)),
    "wheel": dict(drum="CT_PlasterYellow", dado="CT_PlasterRed", dado_h=0.75, rail="CT_Wood", skirt="CT_Wood",
                  ceil="CT_Paper", ceil_band="CT_PlasterYellow", hex_ring="CT_PlasterRed", hex_pane="CT_TileWhite",
                  waist_lower="tile_8", waist_upper="CT_PlasterPink", waist_dado=1.15, waist_rail="CT_Wood",
                  waist_frieze=None, waist_prail=None, waist_tile=0.45,
                  sofa="CT_PlasterYellow", arm="CT_PlasterBlue", chairs="CT_PlasterRed", blanket="CT_ShipNavy",
                  quilt=("fabric_1", "CT_ShipNavy", 0.7), rug=("rug_round_1", True, 2.2, 2.2), lampshade="CT_PlasterRed",
                  pot="CT_PlasterYellow", cloth_border="CT_PlasterRed", towel="CT_PlasterYellow",
                  cushions=("CT_PlasterRed", "CT_ShipNavy"),
                  dine=dict(lumens=540, colour="#FFE4C0", radius=5.5), sofa_lamp=dict(lumens=360, colour="#FFE0B8", radius=5.0)),
}


def _pt(c, R, a):
    return (c[0] + R * math.cos(a), c[1] + R * math.sin(a))


def _ring_edges(notch):
    """Outline of the union of the two drums (CCW) as edges {p0, p1, tag, k, full}."""
    dx, dy = C2[0] - C1[0], C2[1] - C1[1]
    d = math.hypot(dx, dy)
    phi = math.atan2(dy, dx)
    al = math.acos((d * d + R1 * R1 - R2 * R2) / (2 * d * R1))
    be = math.acos((d * d + R2 * R2 - R1 * R1) / (2 * d * R2))
    edges = []

    def arc(c, R, a0, a1, tag, cut=None):
        bps = {a0, a1}
        if cut:
            bps.update(cut)
        k = math.ceil(a0 / DA + 1e-9)
        while k * DA < a1 - 1e-9:
            bps.add(k * DA)
            k += 1
        bl = sorted(bps)
        i = 0
        # drop breakpoints closer than 1.5 deg to a neighbour (not the mandatory ones)
        keep = [bl[0]]
        for a in bl[1:-1]:
            if a - keep[-1] > math.radians(1.5) and bl[-1] - a > math.radians(1.5):
                keep.append(a)
            elif cut and any(abs(a - cc) < 1e-9 for cc in cut):
                keep.append(a)
        keep.append(bl[-1])
        for a, b in zip(keep, keep[1:]):
            mid = (a + b) / 2
            if cut and cut[0] < mid < cut[1]:
                if abs(a - cut[0]) < 1e-9:
                    pa = _pt(c, R, cut[0])
                    pb = _pt(c, R, cut[1])
                    edges.append({"p0": pa, "p1": (pa[0], YC), "tag": "return", "k": 0, "full": False})
                    edges.append({"p0": (pa[0], YC), "p1": (pb[0], YC), "tag": "chord", "k": 0, "full": False})
                    edges.append({"p0": (pb[0], YC), "p1": pb, "tag": "return", "k": 0, "full": False})
                continue
            full = abs(a / DA - round(a / DA)) < 1e-6 and abs(b / DA - round(b / DA)) < 1e-6
            edges.append({"p0": _pt(c, R, a), "p1": _pt(c, R, b), "tag": tag, "k": int(math.floor(mid / DA)) % N,
                          "full": full})

    g = math.asin(NW / R1)
    cut = (1.5 * math.pi - g, 1.5 * math.pi + g) if notch else None
    arc(C1, R1, phi + al, phi - al + 2 * math.pi, "c1", cut)
    phi2 = phi + math.pi
    arc(C2, R2, phi2 + be, phi2 - be + 2 * math.pi, "c2")
    return edges


def _offset_ring(pts, d):
    """CCW ring moved outward by d (mitred)."""
    n = len(pts)
    out = []
    for i in range(n):
        a, b, c = pts[i - 1], pts[i], pts[(i + 1) % n]
        e1 = (b[0] - a[0], b[1] - a[1])
        e2 = (c[0] - b[0], c[1] - b[1])
        l1, l2 = math.hypot(*e1) or 1, math.hypot(*e2) or 1
        n1 = (e1[1] / l1, -e1[0] / l1)
        n2 = (e2[1] / l2, -e2[0] / l2)
        s = (n1[0] + n2[0], n1[1] + n2[1])
        ls = math.hypot(*s) or 1
        s = (s[0] / ls, s[1] / ls)
        cs = max(0.35, s[0] * n1[0] + s[1] * n1[1])
        out.append((b[0] + s[0] * d / cs, b[1] + s[1] * d / cs))
    return out


def _area(p):
    return sum(p[i][0] * p[(i + 1) % len(p)][1] - p[(i + 1) % len(p)][0] * p[i][1] for i in range(len(p))) / 2


def _flat(m, mat, poly, z, up=True):
    if _area(poly) < 0:
        poly = poly[::-1]
    for a, b, c in triangulate(poly):
        tri = [poly[a], poly[b], poly[c]]
        if not up:
            tri = tri[::-1]
        m.face(mat, [(x, y, z) for x, y in tri])


class _Wall:
    """A wall line p0 -> p1 (outside on the right): (u, z, depth inward) -> world."""

    def __init__(self, p0, p1):
        self.p0 = p0
        self.L = math.hypot(p1[0] - p0[0], p1[1] - p0[1])
        self.d = ((p1[0] - p0[0]) / self.L, (p1[1] - p0[1]) / self.L)
        self.n = (self.d[1], -self.d[0])

    def w(self, u, z, dep=0.0):
        return (self.p0[0] + self.d[0] * u - self.n[0] * dep, self.p0[1] + self.d[1] * u - self.n[1] * dep, z)


def _poly_uz(m, mat, W, poly):
    for a, b, c in triangulate(poly):
        m.face(mat, [W.w(*poly[a]), W.w(*poly[b]), W.w(*poly[c])])


def _hex(uc, zc, k=1.0):
    a, b, c = HA * k, HB * k, HC * k
    return [(uc - a, zc), (uc - b, zc - c), (uc + b, zc - c), (uc + a, zc), (uc + b, zc + c), (uc - b, zc + c)]


def _hex_sash(B, tid, wid, what="window"):
    """The room's hexagon of window `wid` (its white ring and opal pane on the wall's inner face) becomes the leaf that
    opens (moving_parts.py): a casement hinged on the hexagon's left point swinging in, or a vent tilting in on its flat
    bottom edge; an aluminium lever on the free side."""
    info = getattr(B, "hex_panes", {}).get(wid)
    if not info:
        return None
    W, uc, zc, dd = info["W"], info["uc"], info["zc"], info["dd"]
    a, c = HA * 1.12, HC * 1.12
    nin = (-W.n[0], -W.n[1])                                  # into the room
    yaw = hk.yaw_facing(*nin)
    if what == "vent":
        pv = W.w(uc, zc - c, dd)
    else:
        pv = W.w(uc - a, zc, dd)
    r = math.radians(yaw)
    cs, sn = math.cos(r), math.sin(r)

    def loc(p):
        dx, dy = p[0] - pv[0], p[1] - pv[1]
        return (dx * cs + dy * sn, -dx * sn + dy * cs, p[2] - pv[2])
    m = geom.Mesh()
    for mat, idx, uv in info["faces"]:
        pts = [loc(B.detail.verts[i]) for i in idx]
        m.face(mat, pts, list(uv))
        m.face(mat, list(reversed(pts)), list(reversed(uv)))     # seen from behind when it is open
    free = loc(W.w(uc + a, zc, dd))
    s = 1.0 if free[0] > 0 else -1.0
    if what == "vent":
        top = loc(W.w(uc, zc + c, dd))
        hx, hz = top[0], top[2] - 0.08
    else:
        hx, hz = free[0] - s * 0.16, free[2]
    lev = geom.Mesh()
    geom.box(lev, "CT_Aluminium", hx - 0.015, hx + 0.015, -0.03, -0.005, hz - 0.04, hz + 0.04, faces="xXyzZ")
    geom.box(lev, "CT_Aluminium", hx - 0.012, hx + 0.012, -0.06, -0.03, hz - 0.11, hz - 0.08, faces="xXyzZ")
    m.extend(lev)
    motion = {"tilt": mp.VENT_TILT} if what == "vent" else {"swing": -s * mp.CASEMENT_SWING}
    B.part_cuts.append((B.detail, list(info["faces"])))
    # behind the leaf the room's closed sheet gets the hexagon's hole and a reveal out to the wall's own (DEPTH..INNER)
    if info.get("sheet") is not None:
        B.part_cuts.append((B.m, [info["sheet"]]))
        L, z0, z1 = info["L"], info["z0"], info["z1"]
        zb, zt = zc - HC, zc + HC
        pieces = [[(0, z0), (L, z0), (L, zb), (0, zb)], [(0, zb), (uc - HB, zb), (uc - HA, zc), (uc - HB, zt), (0, zt)],
                  [(uc + HB, zb), (L, zb), (L, zt), (uc + HB, zt), (uc + HA, zc)], [(0, zt), (L, zt), (L, z1), (0, z1)]]
        for poly in pieces:
            if abs(poly[2][1] - poly[0][1]) < 1e-6 and len(poly) == 4:
                continue
            for i, j, k in triangulate(poly):
                B.m.face("CT_Interior", [W.w(*poly[k], INNER), W.w(*poly[j], INNER), W.w(*poly[i], INNER)])
        H = _hex(uc, zc)
        for i in range(6):
            p0, p1 = H[i], H[(i + 1) % 6]
            B.m.face("CT_Interior", [W.w(p0[0], p0[1], DEPTH), W.w(p1[0], p1[1], DEPTH), W.w(p1[0], p1[1], INNER),
                                     W.w(p0[0], p0[1], INNER)])
    return mp.add_part(B, tid, "sash", "hex_sash", m, (pv[0], pv[1], pv[2], yaw), (0.0, 0.0, 0.0), motion,
                       grip=(hx, -0.05, hz - 0.06))


def _panel(B, p0, p1, z0, z1, centres, mat="CT_Plaster", flat_of=None, kind="flat", glow=((-1.0, None),)):
    """A cylinder facet with hexagonal holes at the heights `centres` (centred in the facet) and cards behind. glow: the
    floors (z from, z to; None = the ground floor's ceiling) inside which a hexagon shines into a furnished room."""
    W = _Wall(p0, p1)
    L = W.L
    m = B.m
    uc = L / 2
    zs = sorted(centres)
    zcur = z0
    for zc in zs:
        zb, zt = zc - HC, zc + HC
        if zb > zcur + 1e-6:
            _poly_uz(m, mat, W, [(0, zcur), (L, zcur), (L, zb), (0, zb)])
        _poly_uz(m, mat, W, [(0, zb), (uc - HB, zb), (uc - HA, zc), (uc - HB, zt), (0, zt)])
        _poly_uz(m, mat, W, [(uc + HB, zb), (L, zb), (L, zt), (uc + HB, zt), (uc + HA, zc)])
        zcur = zt
        H = _hex(uc, zc)
        for i in range(6):
            a, b = H[i], H[(i + 1) % 6]
            m.face("CT_Plaster", [W.w(*a), W.w(*b), W.w(b[0], b[1], DEPTH), W.w(a[0], a[1], DEPTH)])
        # white frame ring in the hole, card behind
        Hi = _hex(uc, zc, 0.88)
        for i in range(6):
            a, b = H[i], H[(i + 1) % 6]
            a2, b2 = Hi[i], Hi[(i + 1) % 6]
            B.detail.face("CT_FrameWhite", [W.w(a[0], a[1], 0.17), W.w(b[0], b[1], 0.17),
                                            W.w(b2[0], b2[1], 0.17), W.w(a2[0], a2[1], 0.17)])
        if any(lo <= zc - HC and zc + HC <= (CEIL if hi is None else hi) for lo, hi in glow):
            # a furnished floor: the hexagon shines into the room (frame ring + opal pane)
            Ho, Hg = _hex(uc, zc, 1.12), _hex(uc, zc, 0.97)
            dd = INNER + 0.006
            recs = []
            ring, pane = "CT_FrameWhite", "CT_Paper"
            if zc > ST and mat == DRUM2:           # r10: the living drum's hexagons in the family's own ring and pane
                ring, pane = LOOK[ALT]["hex_ring"], LOOK[ALT]["hex_pane"]
            for i in range(6):
                a, b = Ho[i], Ho[(i + 1) % 6]
                a2, b2 = Hg[i], Hg[(i + 1) % 6]
                B.detail.face(ring, [W.w(b[0], b[1], dd), W.w(a[0], a[1], dd), W.w(a2[0], a2[1], dd),
                                                W.w(b2[0], b2[1], dd)])
                recs.append(B.detail.faces[-1])
            # r9 (light by the hour): a frosted paper pane, no longer the glowing opal: CT_Opal is emissive day and night
            # (Unreal Emissive 3), so thirty hexagons shone like daylight into the room at 3 h
            B.detail.face(pane, [W.w(p[0], p[1], dd + 0.002) for p in reversed(Hg)])
            recs.append(B.detail.faces[-1])
        card = [W.w(uc - HA, zc - HC), W.w(uc + HA, zc - HC), W.w(uc + HA, zc + HC), W.w(uc - HA, zc + HC)]
        fid = flat_of(zc) if flat_of else None
        wid = B.window(card, flat=fid, kind=kind, inset=0.20, frame=0)
        if any(lo <= zc - HC and zc + HC <= (CEIL if hi is None else hi) for lo, hi in glow):
            # the room's hexagon (ring + opal pane) is the leaf of a window that may open (_hex_sash)
            B.hex_panes = getattr(B, "hex_panes", {})
            B.hex_panes[wid] = {"faces": recs, "W": W, "uc": uc, "zc": zc, "dd": dd, "L": L, "z0": z0, "z1": z1}
    if z1 > zcur + 1e-6:
        _poly_uz(m, mat, W, [(0, zcur), (L, zcur), (L, z1), (0, z1)])
    # inner sheet (the shell is closed; nobody sees it)
    q = [W.w(L, z0, INNER), W.w(0, z0, INNER), W.w(0, z1, INNER), W.w(L, z1, INNER)]
    m.face("CT_Interior", q)
    for info in getattr(B, "hex_panes", {}).values():
        if info["W"] is W:
            info["sheet"] = m.faces[-1]          # a hexagon that opens cuts its hole in this sheet (_hex_sash)


def build(B):
    global ZW, ZR
    ZW = NS * ST - 0.35
    ZR = ZW + 0.35
    full = _ring_edges(False)
    cut = _ring_edges(True)
    outline_full = [e["p0"] for e in full]
    outline_cut = [e["p0"] for e in cut]

    # ---- plinth (also the loggia floor) and the roof slab
    plinth = _offset_ring(outline_full, 0.15)
    prism(B.m, "CT_ConcreteDark", plinth, -0.6, 0.0, top=False, bottom=False)
    _flat(B.m, "CT_Paving", plinth, 0.0, True)
    roof = _offset_ring(outline_full, 0.10)
    prism(B.m, "CT_Plaster", roof, ZW, ZR, top=False, bottom=False)
    _flat(B.m, "CT_Plaster", roof, ZW, False)
    _flat(B.m, "CT_Roof", roof, ZR, True)

    def flat_c2(zc):
        return "0-01" if zc < ST else "1-02"

    def flat_c1(zc):
        return "0-02" if zc < ST else "1-01"

    rows = []
    for s in range(NS):
        rows += [s * ST + 0.92, s * ST + 2.42]
    for e in cut:
        p0, p1 = e["p0"], e["p1"]
        if e["tag"] in ("c1", "c2"):
            cen = []
            if e["full"]:
                for r, zc in enumerate(rows):
                    if e["tag"] == "c2" and (e["k"] + r) % 2 == 0:
                        cen.append(zc)
                    elif e["tag"] == "c1" and e["k"] % 2 == 0 and r % 2 == 0:
                        cen.append(zc)
            fo = flat_c2 if e["tag"] == "c2" else flat_c1
            glow = ((-1.0, None), (ST, 2 * ST - 0.15)) if e["tag"] == "c2" else ((-1.0, None),)   # the living drum
            _panel(B, p0, p1, 0.0, ZW, cen, mat=DRUM2 if e["tag"] == "c2" else "CT_Plaster", flat_of=fo, glow=glow)
        elif e["tag"] == "chord":
            _chord(B, p0, p1)
        else:   # returns: plain, thick
            B.facade(p0, p1, 0.0, ZW, "CT_Plaster", holes=[], depth=0.35, back=True)

    # ---- string courses (thin projecting bands) at the floors
    for e in cut:
        if e["tag"] not in ("c1", "c2"):
            continue
        W = _Wall(e["p0"], e["p1"])
        for zb in [ST * i for i in range(1, NS)]:
            z0, z1, o = zb - 0.07, zb + 0.07, 0.05
            B.detail.face("CT_PlasterGrey", [W.w(0, z0, -o), W.w(W.L, z0, -o), W.w(W.L, z1, -o), W.w(0, z1, -o)])
            B.detail.face("CT_PlasterGrey", [W.w(0, z1, -o), W.w(W.L, z1, -o), W.w(W.L, z1, 0), W.w(0, z1, 0)])
            B.detail.face("CT_PlasterGrey", [W.w(0, z0, 0), W.w(W.L, z0, 0), W.w(W.L, z0, -o), W.w(0, z0, -o)])

    # ---- balconies with curved fronts in the loggia
    cx = C1[0]
    ya = C1[1] - math.sqrt(R1 * R1 - NW * NW)
    g = math.asin(NW / R1)
    arcpts = [_pt(C1, R1, 1.5 * math.pi + g - 2 * g * i / 8) for i in range(9)]       # right to left
    bal = [(cx - NW, YC), (cx + NW, YC)] + arcpts
    for zt in [ST * i for i in range(1, NS)]:
        prism(B.m, "CT_Plaster", bal if _area(bal) > 0 else bal[::-1], zt - 0.25, zt, top=False, bottom=False)
        _flat(B.m, "CT_Concrete", bal, zt, True)
        _flat(B.m, "CT_Plaster", bal, zt - 0.25, False)
        inner = [(x + (cx - x) * 0.0, y) for x, y in arcpts]
        rl = [(x, y - 0.0) for x, y in arcpts[::-1]]
        rl = [(cx + (x - cx) * 0.97, C1[1] + (y - C1[1]) * 0.97) for x, y in rl]
        B.railing([(cx - NW + 0.1, YC - 0.1)] + rl[:1] + rl[1:-1] + [(cx + NW - 0.1, rl[-1][1])][:0], zt, mat=RAIL)
        B.railing(rl, zt, mat=RAIL)

    # ---- door canopy (red) and loggia ceiling light strip
    prism(B.m, RAIL, [(cx - 1.2, YC - 1.0), (cx + 1.2, YC - 1.0), (cx + 1.2, YC), (cx - 1.2, YC)], 2.75, 2.9,
          top=True, bottom=True)
    B.entrance("main", (cx, YC, 0.0), 0.0, width=1.4, height=2.5, kind="street", leaves=1)

    # ---- roof terrace: railing, timber deck, pergola, stair head
    inner_roof = _offset_ring(outline_full, -0.12)
    B.railing(inner_roof + [inner_roof[0]], ZR, h=1.05, mat="CT_Steel", post=1.3)
    deck_c = (C1[0], C1[1] - 0.6)
    deck = [(deck_c[0] + 3.3 * math.cos(2 * math.pi * k / 24), deck_c[1] + 3.3 * math.sin(2 * math.pi * k / 24))
            for k in range(24)]
    prism(B.m, "CT_Wood", deck, ZR, ZR + 0.08, top=True, bottom=False)
    for px in (-2.4, 2.4):
        for py in (-1.8, 1.8):
            B.detail.face  # noqa
            from citykit import box
            box(B.detail, "CT_Steel", deck_c[0] + px - 0.06, deck_c[0] + px + 0.06, deck_c[1] + py - 0.06,
                deck_c[1] + py + 0.06, ZR + 0.08, ZR + 2.0)
    from citykit import box
    for py in (-1.8, 1.8):
        box(B.detail, "CT_Steel", deck_c[0] - 2.7, deck_c[0] + 2.7, deck_c[1] + py - 0.08, deck_c[1] + py + 0.08,
            ZR + 2.0, ZR + 2.16)
    for i in range(9):
        x = deck_c[0] - 2.5 + i * 0.625
        box(B.detail, "CT_Wood", x - 0.04, x + 0.04, deck_c[1] - 2.0, deck_c[1] + 2.0, ZR + 2.16, ZR + 2.22)
    # stair head: a round drum with a red cap on the back drum
    sc = (C2[0] - 1.2, C2[1] + 1.5)
    sr = 2.1
    drum = [(sc[0] + sr * math.cos(2 * math.pi * k / 20), sc[1] + sr * math.sin(2 * math.pi * k / 20)) for k in range(20)]
    prism(B.m, "CT_Plaster", drum, ZR, ZR + 1.8, top=False)
    cap = [(sc[0] + (sr + 0.25) * math.cos(2 * math.pi * k / 20), sc[1] + (sr + 0.25) * math.sin(2 * math.pi * k / 20))
           for k in range(20)]
    prism(B.m, CAP, cap, ZR + 1.8, ZR + 2.05, top=True, bottom=True)
    for k in (-2, 0, 2):    # three stair windows facing the street side
        a = -math.pi / 2 + k * 0.42
        p0 = (sc[0] + sr * math.cos(a - 0.15), sc[1] + sr * math.sin(a - 0.15))
        p1 = (sc[0] + sr * math.cos(a + 0.15), sc[1] + sr * math.sin(a + 0.15))
        # drum facet normal ~ radial; CCW from outside = from p1 side: use the chord direction (CCW around the drum)
        B.window([(p0[0], p0[1], ZR + 0.5), (p1[0], p1[1], ZR + 0.5), (p1[0], p1[1], ZR + 1.5), (p0[0], p0[1], ZR + 1.5)],
                 kind="stair", inset=0.05, frame=0.04)
    B.footprint = _offset_ring(outline_full, 0.15)
    B.height = ZR + 2.05
    _interior(B, outline_cut)
    B.note("hex honeycomb on the back drum; loggia with curved balconies on the front drum")
    add_surrounds(B, seed=2)


def _chord(B, p0, p1):
    L = p1[0] - p0[0]
    cx = C1[0]
    u = lambda x: x - p0[0]
    holes = []
    wins = []          # (u0, u1, z0, z1, flat, kind, cols, rows)
    # ground: door, flat window on the left, lobby window on the right
    dw = 0.7
    holes.append((u(cx) - dw, u(cx) + dw, 0.0, 2.5))
    wins.append((0.35, u(cx) - dw - 0.3, 0.9, 2.5, "0-02", "flat", 1, 1))
    wins.append((u(cx) + dw + 0.3, L - 0.35, 0.9, 2.5, None, "stair", 1, 1))
    pier = 0.3
    bw = (L - 4 * pier) / 3
    for si, (z0, z1) in enumerate([(i * ST, (i + 1) * ST - (0.4 if i == 1 else 0.5)) for i in range(1, NS)]):
        for b in range(3):
            a = pier + b * (bw + pier)
            wins.append((a, a + bw, z0, z1, "1-01", "flat", 2, 1))
    for w in wins:
        holes.append((w[0], w[1], w[2], w[3]))
    B.facade(p0, p1, 0.0, ZW, "CT_Plaster", holes=holes, depth=0.35, back=True)
    for u0, u1, z0, z1, fid, kind, cols, rows in wins:
        B.window([(p0[0] + u0, p0[1], z0), (p0[0] + u1, p0[1], z0), (p0[0] + u1, p0[1], z1), (p0[0] + u0, p0[1], z1)],
                 flat=fid, kind=kind, cols=cols, rows=rows, inset=0.18, frame=0.05)
    # flats
    B.flat("0-01", 0, beds=3, door=(cx - 1.0, YC + 1.5, 0.0), entrance="main")
    B.flat("0-02", 0, beds=1, door=(cx + 1.0, YC + 1.5, 0.0), entrance="main")
    B.flat("1-01", 1, beds=3, door=(cx, YC + 2.5, ST), entrance="main")
    B.flat("1-02", 1, beds=3, door=(cx - 2.0, YC + 3.5, ST), entrance="main")


# ================================================================================================ interiors
def _clip(poly, p, n):
    """Part of the polygon on the side of the line (point p, normal n) where (q - p).n >= 0."""
    out = []
    for i in range(len(poly)):
        a, b = poly[i], poly[(i + 1) % len(poly)]
        da = (a[0] - p[0]) * n[0] + (a[1] - p[1]) * n[1]
        db = (b[0] - p[0]) * n[0] + (b[1] - p[1]) * n[1]
        if da >= 0:
            out.append(a)
        if (da >= 0) != (db >= 0):
            t = da / (da - db)
            out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
    return out


# ---- the curved stair from the studio up to the living drum (2026-12-12): it climbs the studio's wall counter-clockwise
# (seen from above) inside a plastered parapet; from the seventh step on the parapet becomes a curved wall that rises
# through the ceiling's slot and ends as the upper floor's railing round the well. Angles are the studio frame's polar
# angles (degrees about C2, 0 along the waist chord to the east, 90 away from the lobby).
STAIR_A0 = -40.0          # the first riser
STAIR_DA = 3.36           # degrees per tread (0.27 m on the walking line at r 4.6, 0.24 at the inner edge)
STAIR_N = 18              # risers up to the upper floor (rise 3.3 / 18 = 0.183)
STAIR_RI = 3.95           # the parapet's inner face (radius about C2)
STAIR_PT = 0.08           # the parapet's thickness: treads from STAIR_RI + STAIR_PT to the wall
STAIR_HOLE = 6            # the slot in the ceiling begins over this tread (headroom 1.87 m there)
RAIL_H = 0.95             # the parapet's height over the upper floor


def _face_to(m, mat, pts, want):
    """A planar face whose normal points along `want` (x, y, z): the corners are reversed when they wind the other way."""
    n = [0.0, 0.0, 0.0]
    for i in range(len(pts)):
        a, b = pts[i], pts[(i + 1) % len(pts)]
        n[0] += (a[1] - b[1]) * (a[2] + b[2])
        n[1] += (a[2] - b[2]) * (a[0] + b[0])
        n[2] += (a[0] - b[0]) * (a[1] + b[1])
    if n[0] * want[0] + n[1] * want[1] + n[2] * want[2] < 0:
        pts = pts[::-1]
    m.face(mat, pts)


def _stair_angles():
    a = [STAIR_A0 + k * STAIR_DA for k in range(STAIR_N)]          # a[k]..a[k+1]: tread k (k = 0..N-2)
    return a, a[STAIR_HOLE], a[-1]


def _curved_stair(B, P, centre, ceil, floor_up):
    """The stair in the shell (collision): treads, risers, the parapet (a sloped plaster wall with a timber cap) and the
    end wall. P(phi, r) -> (x, y) in the building's plan."""
    m = B.m
    a, ah, ae = _stair_angles()
    rise = floor_up / STAIR_N
    ri, rt, ro = STAIR_RI, STAIR_RI + STAIR_PT, R2 - INNER + 0.01

    def tang(phi, r, s=1.0):                    # the plan direction of growing phi (s=-1: falling)
        p0, p1 = P(phi, r), P(phi + 0.5 * s, r)
        return (p1[0] - p0[0], p1[1] - p0[1], 0.0)

    def rad(phi, s=1.0):
        p0, p1 = P(phi, 1.0), P(phi, 2.0)
        return ((p1[0] - p0[0]) * s, (p1[1] - p0[1]) * s, 0.0)

    def V3(phi, r, z):
        x, y = P(phi, r)
        return (x, y, z)

    def slope(phi):                             # the parapet's top over the flight: 0.9 m over the nose line
        return rise * ((phi - STAIR_A0) / STAIR_DA + 1.0) + 0.9

    top_up = floor_up + RAIL_H
    for k in range(STAIR_N - 1):
        p0, p1 = a[k], a[k + 1]
        zt = (k + 1) * rise
        zb = k * rise
        # tread and riser
        _face_to(m, "CT_Wood", [V3(p0, rt, zt), V3(p1, rt, zt), V3(p1, ro, zt), V3(p0, ro, zt)], (0, 0, 1))
        _face_to(m, "CT_Plaster", [V3(p0, rt, zb), V3(p0, ro, zb), V3(p0, ro, zt), V3(p0, rt, zt)], tang(p0, rt, -1))
        # the parapet: inner face (to the room), outer face (to the treads), the cap
        hole = p0 >= ah - 1e-6
        if not hole:
            t0, t1 = slope(p0), slope(p1)
            _face_to(m, "CT_Plaster", [V3(p0, ri, 0.0), V3(p1, ri, 0.0), V3(p1, ri, t1), V3(p0, ri, t0)], rad(p0, -1))
            _face_to(m, "CT_Plaster", [V3(p0, rt, zt), V3(p1, rt, zt), V3(p1, rt, t1), V3(p0, rt, t0)], rad(p0, 1))
            _face_to(m, "CT_Wood", [V3(p0, ri, t0), V3(p1, ri, t1), V3(p1, rt, t1), V3(p0, rt, t0)], (0, 0, 1))
        else:
            # under the ceiling: inner face to the slab's underside, outer face to the slab's edge (the slab's own
            # notch faces close ceil..floor_up); over the upper floor: the railing's faces and cap
            _face_to(m, "CT_Plaster", [V3(p0, ri, 0.0), V3(p1, ri, 0.0), V3(p1, ri, ceil), V3(p0, ri, ceil)], rad(p0, -1))
            _face_to(m, "CT_Plaster", [V3(p0, rt, zt), V3(p1, rt, zt), V3(p1, rt, ceil), V3(p0, rt, ceil)], rad(p0, 1))
            _face_to(m, "CT_Plaster", [V3(p0, ri, floor_up), V3(p1, ri, floor_up), V3(p1, ri, top_up), V3(p0, ri, top_up)],
                     rad(p0, -1))
            _face_to(m, "CT_Plaster", [V3(p0, rt, floor_up), V3(p1, rt, floor_up), V3(p1, rt, top_up), V3(p0, rt, top_up)],
                     rad(p0, 1))
            _face_to(m, "CT_Wood", [V3(p0, ri, top_up), V3(p1, ri, top_up), V3(p1, rt, top_up), V3(p0, rt, top_up)], (0, 0, 1))
    # the parapet's start (a newel of plaster) and its step up into a wall at the slot
    _face_to(m, "CT_Plaster", [V3(a[0], ri, 0.0), V3(a[0], rt, 0.0), V3(a[0], rt, slope(a[0])), V3(a[0], ri, slope(a[0]))],
             tang(a[0], ri, -1))
    _face_to(m, "CT_Plaster", [V3(ah, ri, slope(ah)), V3(ah, rt, slope(ah)), V3(ah, rt, ceil), V3(ah, ri, ceil)],
             tang(ah, ri, -1))
    _face_to(m, "CT_Plaster", [V3(ah, ri, floor_up), V3(ah, rt, floor_up), V3(ah, rt, top_up), V3(ah, ri, top_up)],
             tang(ah, ri, -1))
    # the last riser up to the slab, the railing's end over the landing, the stair's end wall to the studio
    zl = (STAIR_N - 1) * rise
    _face_to(m, "CT_Plaster", [V3(ae, rt, zl), V3(ae, ro, zl), V3(ae, ro, ceil), V3(ae, rt, ceil)], tang(ae, rt, -1))
    _face_to(m, "CT_Plaster", [V3(ae, ri, floor_up), V3(ae, rt, floor_up), V3(ae, rt, top_up), V3(ae, ri, top_up)],
             tang(ae, ri, 1))
    _face_to(m, "CT_Plaster", [V3(ae, ri, 0.0), V3(ae, ro, 0.0), V3(ae, ro, ceil), V3(ae, ri, ceil)], tang(ae, ri, 1))
    # the railing across the well's low end on the upper floor (a short plaster wall from the parapet to the drum wall)
    dd = 1.3
    rl = [P(ah - dd, rt), P(ah, rt), P(ah, ro), P(ah - dd, ro)]
    if _area(rl) < 0:
        rl = rl[::-1]
    prism(m, "CT_Plaster", rl, floor_up, top_up, top=False, bottom=False)
    _face_to(B.detail, "CT_Wood", [V3(ah - dd, rt, top_up + 0.006), V3(ah, rt, top_up + 0.006), V3(ah, ro - 0.02, top_up + 0.006),
                                  V3(ah - dd, ro - 0.02, top_up + 0.006)], (0, 0, 1))


def _notched(poly, P, polar, phi0, phi1, rn, step):
    """The polygon `poly` (CCW, about the studio's centre on its outer part) with the sector phi0..phi1 beyond radius rn
    cut away (the stair's slot in the ceiling): the arc at rn follows the treads (`step` degrees)."""
    n = len(poly)

    def cross_at(phi):
        """(edge index, point) where the ray from the centre at phi leaves the polygon."""
        best = None
        cx, cy = P(phi, 0.0)
        dx, dy = P(phi, 1.0)
        dx, dy = dx - cx, dy - cy
        for i in range(n):
            (ax, ay), (bx, by) = poly[i], poly[(i + 1) % n]
            ex, ey = bx - ax, by - ay
            den = dx * ey - dy * ex
            if abs(den) < 1e-12:
                continue
            t = ((ax - cx) * ey - (ay - cy) * ex) / den
            s = ((ax - cx) * dy - (ay - cy) * dx) / den
            if t > 0 and -1e-9 <= s <= 1 + 1e-9 and (best is None or t > best[0]):
                best = (t, i, (cx + dx * t, cy + dy * t))
        return best[1], best[2]

    i0, pa = cross_at(phi0)
    i1, pb = cross_at(phi1)
    arc = []
    k = 0
    while phi0 + k * step < phi1 - 1e-6:
        arc.append(P(phi0 + k * step, rn))
        k += 1
    arc.append(P(phi1, rn))
    out = []
    i = (i1 + 1) % n
    while True:                                   # from the vertex after the slot's far edge round to the near edge
        out.append(poly[i])
        if i == i0:
            break
        i = (i + 1) % n
    return out + [pa] + arc + [pb]


def _sun_card(B, x, y, z, yaw, corners, cell, rect, kind="prop"):
    """An atlas card (a painted canvas) given by four local corners (bl, br, tr, tl seen from the front) of a piece at
    (x, y, z, yaw); rect crops the cell (fractions)."""
    p = kit._P(B, x, y, z, yaw, "canvas_card")
    p.kind = kind
    p.card(cell, *corners, rect=rect)
    return p.done()


# the week of Valentina's sun on the easel (P-T1H3): Monday the canvas is primed again, then the sea, a pale sun, the red one
SUN_WEEK = (("sea", (1, 2), "painting_sea_calm", (0.42, 0.0, 0.97, 0.55)),       # crops keep the canvas' aspect
            ("pale", (3, 4), "painting_sea_calm", (0.42, 0.0, 0.97, 1.0)),
            ("red", (5, 6), "poster_sun_1", (0.13, 0.15, 0.87, 0.84)))


def _easel_canvas(B, x, y, z, yaw, cell, rect, part=1.0):
    """A painted layer on the canvas of a kit.easel placed at (x, y, z, yaw): `part` of its height from the bottom."""
    a = math.radians(8)
    w, hh, z0, y0 = 0.5, 0.65 * part, 0.83, -0.2 - 0.006
    yt, zt = y0 + hh * math.sin(a), z0 + hh * math.cos(a)
    c = [(-w / 2 + 0.012, y0 + 0.016, z0 + 0.012), (w / 2 - 0.012, y0 + 0.016, z0 + 0.012),
         (w / 2 - 0.012, yt + 0.016, zt - 0.012), (-w / 2 + 0.012, yt + 0.016, zt - 0.012)]
    return _sun_card(B, x, y, z, yaw, c, cell, rect)


def _framed(B, x, y, z, yaw, cell, rect, w, h, zc):
    """[wall] A framed canvas on the wall (x, y the wall point, facing yaw), cropped from an atlas cell."""
    p = kit._P(B, x, y, z, yaw, "framed_canvas")
    p.kind = "wall"
    f = 0.04
    p.box("CT_Wood", -w / 2 - f, w / 2 + f, -0.035, 0.0, zc - h / 2 - f, zc - h / 2, f="xXyZz")
    p.box("CT_Wood", -w / 2 - f, w / 2 + f, -0.035, 0.0, zc + h / 2, zc + h / 2 + f, f="xXyZz")
    p.box("CT_Wood", -w / 2 - f, -w / 2, -0.035, 0.0, zc - h / 2, zc + h / 2, f="xXy")
    p.box("CT_Wood", w / 2, w / 2 + f, -0.035, 0.0, zc - h / 2, zc + h / 2, f="xXy")
    p.box("CT_Paper", -w / 2, w / 2, -0.02, 0.0, zc - h / 2, zc + h / 2, f="")
    p.card_front(cell, -w / 2, w / 2, zc - h / 2, zc + h / 2, -0.021, rect=rect)
    return p.done()


def _brush_jars(B, x, y, z, yaw, n=4, seed=0):
    """Brushes standing in jars of water and turps (a table top at z): glass jars, handles fanning out, a rag."""
    p = kit._P(B, x, y, z, yaw, "brush_jars")
    p.kind = "prop"
    rnd = __import__("random").Random(seed * 31 + 7)
    for k in range(n):
        u = -0.09 * (n - 1) / 2 + k * 0.09
        p.cyl("CT_Glass", u, 0.0, 0.0, 0.12, 0.035, 6)
        for j in range(3):
            ang = rnd.uniform(-0.35, 0.35)
            tip = (u + 0.17 * math.sin(ang), rnd.uniform(-0.04, 0.04), 0.27 + rnd.uniform(-0.03, 0.03))
            p.rod("CT_Wood" if j else "CT_PlasterRed", (u, 0.0, 0.03), tip, 0.006, 3)
    p.box("CT_PlasterYellow", 0.2, 0.34, -0.06, 0.06, 0.0, 0.015, f="xXyYZ")
    return p.done(top=0.12)


def _interior(B, outline_cut):
    """Ground floor: the loggia door leads into a round lobby (mailboxes, boards, concierge, a waiting corner, a pram
    and a bike); a plaster partition along the waist of the two drums has a doorway into the painter's studio that
    fills the back drum (easels, a day bed behind a screen, a kitchenette, a record player, a corner for a hobby).
    The hexagonal windows shine into both rooms. Ceiling 3.15, everything above stays closed."""
    f = lambda fn, x, y, yaw=0.0, z=0.0, **kw: fn(B, x, y, z, yaw, **kw)
    ring = _offset_ring(outline_cut, -(INNER + 0.01))
    inside = hk.poly_test(ring)
    H = hk.Home(B, lambda x, y: inside(x, y, 0.02))
    # ---- chord frame: M middle of the waist chord, U along it, V toward the studio (back drum)
    dx, dy = C2[0] - C1[0], C2[1] - C1[1]
    d = math.hypot(dx, dy)
    a = (d * d + R1 * R1 - R2 * R2) / (2 * d)
    h = math.sqrt(R1 * R1 - a * a)
    ex, ey = dx / d, dy / d
    M = (C1[0] + a * ex, C1[1] + a * ey)
    U = (-ey, ex)                                    # chord direction (west -> east means -U .. +U; sign below)
    if U[0] < 0:
        U = (-U[0], -U[1])
    V = (-U[1], U[0])
    if (C2[0] - M[0]) * V[0] + (C2[1] - M[1]) * V[1] < 0:
        V = (-V[0], -V[1])

    def S(u, v):
        return (M[0] + u * U[0] + v * V[0], M[1] + u * U[1] + v * V[1])

    def Y(fu, fv):                                   # kit yaw of a piece facing the local direction (fu, fv)
        return hk.yaw_facing(fu * U[0] + fv * V[0], fu * U[1] + fv * V[1])

    def Yphi(phi):
        return Y(math.cos(math.radians(phi)), math.sin(math.radians(phi)))

    def Yin(phi):                                    # a wall piece at polar angle phi faces the centre
        return Yphi(phi + 180.0)

    CS = S(0.0, math.hypot(C2[0] - M[0], C2[1] - M[1]))     # studio centre (= C2)
    cu, cv = 0.0, math.hypot(C2[0] - M[0], C2[1] - M[1])
    SR = R2 - INNER - 0.015

    def wall_s(phi, back=0.0):                       # (x, y, yaw) on the studio wall at polar angle phi (about C2)
        p = S(cu + (SR - back) * math.cos(math.radians(phi)), cv + (SR - back) * math.sin(math.radians(phi)))
        return p[0], p[1], Yin(phi)

    def free_s(phi, rr, face_phi):                   # a free piece at radius rr facing the polar direction face_phi
        p = S(cu + rr * math.cos(math.radians(phi)), cv + rr * math.sin(math.radians(phi)))
        return p[0], p[1], Yphi(face_phi)

    LR = R1 - INNER - 0.015

    def wall_l(theta, back=0.0):                     # on the lobby wall at angle theta about C1
        x = C1[0] + (LR - back) * math.cos(math.radians(theta))
        y = C1[1] + (LR - back) * math.sin(math.radians(theta))
        return x, y, hk.yaw_facing(-math.cos(math.radians(theta)), -math.sin(math.radians(theta)))

    # ---- floors, ceiling, partition ------------------------------------------------------------------------------
    lobby_poly = _clip(ring, M, (-V[0], -V[1]))
    studio_poly = _clip(ring, M, V)
    _flat(B.detail, "CT_Stone", lobby_poly, 0.004, True)
    _flat(B.detail, "CT_Floor", studio_poly, 0.004, True)
    big = _offset_ring(outline_cut, -0.2)
    # the ground floor's ceiling is the living drum's floor; the curved stair rises through a slot in it
    sa, sah, sae = _stair_angles()
    P = lambda phi, rr: S(cu + rr * math.cos(math.radians(phi)), cv + rr * math.sin(math.radians(phi)))
    slab = _notched(big, P, None, sah, sae, STAIR_RI + STAIR_PT, STAIR_DA)
    prism(B.m, "CT_Plaster", slab, CEIL, ST, top=True, bottom=False)
    _flat(B.m, "CT_Interior", slab, CEIL, False)
    L = 2 * h
    TP = 0.16
    dw = 0.55                                         # half width of the doorway

    def rect(u0, u1):
        pts = [S(u0, -TP / 2), S(u1, -TP / 2), S(u1, TP / 2), S(u0, TP / 2)]
        return pts
    prism(B.m, "CT_Plaster", rect(-L / 2 + 0.1, -dw), 0.0, CEIL, top=False, bottom=False)
    prism(B.m, "CT_Plaster", rect(dw, L / 2 - 0.1), 0.0, CEIL, top=False, bottom=False)
    prism(B.m, "CT_Plaster", rect(-dw, dw), 2.15, CEIL, top=False, bottom=False)
    for u in (-dw - 0.04, dw + 0.04):                 # door jambs
        prism(B.detail, "CT_FrameWhite", [S(u - 0.04, -TP / 2 - 0.02), S(u + 0.04, -TP / 2 - 0.02),
                                         S(u + 0.04, TP / 2 + 0.02), S(u - 0.04, TP / 2 + 0.02)], 0.0, 2.15,
              top=False, bottom=False)
    # skirting along the partition on both sides is skipped on purpose: plain plaster

    # ================================================================ LOBBY
    # waiting corner (west): sofa under the window pocket, coffee table, armchair, lamp, rug
    f(kit.rug, -0.45, 5.55, 90.0, w=1.9, d=2.5, name="rug_3")
    f(kit.rug, 2.0, 4.3, 0.0, w=1.3, d=0.9, name="rug_6")
    sofa = f(kit.sofa, -2.1, 5.7, 90.0, seats=2, mat="CT_PlasterGreen")
    ct = f(kit.coffee_table, -0.85, 5.55, 90.0, w=0.9, d=0.5)
    f(kit.newspaper, -0.85, 5.45, 0.0, z=0.42, cellname="news_1")
    f(kit.cup, -0.8, 5.7, 0.0, z=0.42)
    arm = f(kit.armchair, 0.0, 4.8, 180.0, mat="CT_PlasterRed")
    f(kit.floor_lamp, -2.15, 4.35, 0.0)
    f(kit.plant, -1.3, 3.95, 0.0, kind="monstera", pot="CT_PlasterBlue", h=1.0, seed=3)
    rt = f(kit.table, -2.25, 7.0, 90.0, w=0.5, d=0.4, h=0.7)
    f(kit.radio, -2.25, 7.0, 90.0, z=0.7)
    # concierge's corner by the door (east)
    dk = f(kit.office_desk, 4.5, 4.55, 0.0, w=1.3, d=0.65, typewriter_on=False, papers=True, phone=True, seed=2)
    cc = f(kit.chair, 4.5, 5.25, 0.0, kind="wood", mat="CT_PlasterYellow")
    f(kit.table_lamp, 4.0, 4.55, 0.0, z=0.75, shade="CT_PlasterGreen")
    f(kit.cup, 4.95, 4.45, 0.0, z=0.75)
    f(kit.hat_stand, 6.05, 4.1, 0.0)
    # east wall: mailboxes, the house boards, the clock, a bench
    x, y, yw = wall_l(-12)
    f(hk.mailboxes, x, y, yw, cols=5, rows=3)
    x, y, yw = wall_l(14)
    f(kit.notice_board, x, y, yw, w=1.0, zc=1.55, seed=21)
    f(kit.wall_clock, x, y, yw, zc=2.45, face="clock_1")
    x, y, yw = wall_l(34)
    bn = f(kit.bench, x - 0.35 * math.cos(math.radians(34)), y - 0.35 * math.sin(math.radians(34)), yw, w=1.2, kind="park")
    f(kit.picture, x, y, yw, name="painting_sea_night", w=0.8, zc=1.7)
    x, y, yw = wall_l(54)
    f(kit.notice_board, x, y, yw, w=0.9, zc=1.55, seed=22)
    f(kit.sign_plate, x, y, yw, name="sign_quiet", w=0.5, zc=2.3)
    x, y, yw = wall_l(72)
    sh = f(kit.bookshelf, x, y, yw, w=0.9, h=1.7, levels=4, topic="local", seed=9)
    f(kit.fire_extinguisher, *wall_l(-26)[:2], wall_l(-26)[2])
    # pram and bike by the door, plants
    pr = hk.pram(B, 6.0, 5.6, 100.0, mat="CT_PlasterRed")
    hk.bike(B, 6.45, 6.7, 0.0)
    f(kit.plant, 5.25, 3.65, 0.0, kind="ficus", pot="CT_PlasterYellow", h=1.3, seed=4)
    f(kit.plant, 1.49, 9.26, 0.0, kind="fern", pot="CT_PlasterRed", h=0.9, seed=6)      # 2026-12-22: off the partition
    # west pocket wall: pictures and a poster
    x, y, yw = wall_l(190, back=0.05)                  # 2026-12-22: clear of the curved wall (its thing stays)
    f(kit.picture, x, y, yw, name="painting_lighthouse", w=0.6, zc=1.75)
    x, y, yw = wall_l(205)
    f(kit.poster, x, y, yw, name="poster_cons_2", w=0.6, zc=1.6)
    x, y, yw = wall_l(168)
    f(kit.radiator, x, y, yw, w=1.0)
    # lights: two pendants (the building's only lobby lamps)
    kit.pendant(B, 1.6, 6.0, CEIL, drop=0.5, light=True, lumens=600, colour="#FFE2B8")
    kit.pendant(B, 4.0, 8.5, CEIL, drop=0.5, light=True, lumens=500, colour="#FFE2B8")

    B.spot("lobby_bench", "bench", bn["seats"][0][:2] + (0.0,), bn["seats"][0][3])
    B.spot("lobby_desk", "seat", cc["seats"][0][:2] + (0.0,), cc["seats"][0][3])
    H.seat("lobby_bench_seat", bn)
    H.seat("lobby_sofa_seat", sofa, 1)
    H.seat("lobby_armchair", arm)
    H.seat("lobby_desk_chair", cc)
    B.thing("lobby_board_lost", "board", wall_l(14)[:2] + (1.55,), wall_l(14)[2], topic="lost")
    B.thing("lobby_board_club", "board", wall_l(54)[:2] + (1.55,), wall_l(54)[2], topic="club")
    B.thing("lobby_picture_night_sea", "board", wall_l(34)[:2] + (1.7,), wall_l(34)[2], topic="painting")
    B.thing("lobby_picture_lighthouse", "board", wall_l(190)[:2] + (1.75,), wall_l(190)[2], topic="painting")
    B.thing("lobby_swap_shelf", "shelf", wall_l(72)[:2] + (1.3,), wall_l(72)[2], topic="local")
    B.thing("lobby_radio", "machine", (-2.25, 7.0, 0.95), 90.0, what="jukebox")
    B.thing("lobby_paper", "take", (-0.85, 5.6, 0.45), 0.0, item="daily_paper")

    # ================================================================ STUDIO
    # The studio fills the back drum: the light comes through the hexagons all round. 2026-12-12: a real workshop that
    # answers the touch (the sun on the easel that grows through the week, the brushes, the model's stool, the sink, the
    # light of the hexagons; in the potter's house the wheel to try, the kiln and its firing days, the clay shelves) and
    # a curved stair up the east wall to the living drum. Polar angles below: 0 east along the waist, 90 the far wall.
    # kitchenette on the far wall (the studio's sink and samovar), a tea table before it
    x, y, yw = wall_s(90, back=0.2)
    ku = f(kit.kitchen_unit, x, y, yw, modules="cupboard,sink,stove,fridge")
    f(kit.samovar, *S(cu - 0.9, cv + SR - 0.55)[:2], 0.0, z=0.9)
    tb = free_s(90, 2.6, 0)
    kt = f(kit.table, tb[0], tb[1], tb[2], w=0.9, d=0.7)
    cp = free_s(90, 3.35, 270)
    ch1 = f(kit.chair, cp[0], cp[1], cp[2], kind="wood", mat="CT_PlasterBlue")
    f(kit.teapot, tb[0], tb[1], 0.0, z=0.75)
    f(kit.cup, tb[0] + 0.2, tb[1] + 0.1, 0.0, z=0.75)
    # easels in the light of the hexagons, the model's stool and its rug
    e1 = free_s(150, 2.1, -60)
    ea = f(kit.easel, e1[0], e1[1], Yphi(-60), canvas="painting_dunes")
    e2 = free_s(205, 2.4, -20)
    eb = f(kit.easel, e2[0], e2[1], Yphi(-20), canvas="canvas_blank")
    st = free_s(130, 1.5, 0)
    stool = f(kit.stool, st[0], st[1], 0.0, h=0.5)
    # the brushes' table: jars of colour, brushes in water and turps
    bp = free_s(178, 3.35, -2)
    btab = f(kit.table, bp[0], bp[1], bp[2], w=0.8, d=0.5, h=0.72)
    f(kit.paint_jars, *free_s(178, 3.2, 0)[:2], bp[2], z=0.72, n=5, seed=3)
    bj = free_s(178, 3.52, 0)
    f(_brush_jars, bj[0], bj[1], bp[2] + 90.0, z=0.72, n=3, seed=SEED)
    # drafting table, the art shelf, the house's pictures
    dtp = free_s(203, 3.95, 23)
    dt = f(kit.drafting_table, dtp[0], dtp[1], Yphi(23))
    x, y, yw = wall_s(128)
    sh2 = f(kit.bookshelf, x, y, yw, w=1.0, h=1.9, levels=5, topic="art", seed=SEED + 3)
    # the pictures and the exhibitions' board hang on the waist wall: the drum is all hexagons (nothing over the glass)
    def wall_w(u):
        return S(u, TP / 2 + 0.002) + (Y(0.0, 1.0),)
    ex = f(kit.notice_board, *wall_w(-2.5), w=1.0, zc=1.6, seed=SEED + 30)
    f(kit.picture, *wall_w(-1.45), name="painting_portrait", w=0.7, zc=1.8)
    f(kit.picture, *wall_w(1.55), name="painting_pines", w=0.9, zc=1.7)
    f(kit.picture, *wall_w(2.65), name="painting_abstract", w=0.7, zc=1.8)
    # the day bed behind a screen (north-east), the record corner
    bx, by, byw = wall_s(60, back=1.15)
    bed = f(kit.bed, bx, by, byw, size="single", blanket="CT_PlasterYellow")
    sd = free_s(44, 3.25, 0)
    f(kit.screen_divider, sd[0], sd[1], Yphi(44 + 90))
    bt = free_s(72, 4.6, 252)
    f(kit.bedside_table, bt[0], bt[1], Yphi(252), lamp=True)
    rs = f(kit.table, *free_s(116, SR - 0.3, 296)[:2], Yphi(296), w=0.9, d=0.4, h=0.6)
    rp = f(kit.record_player, rs["pos"][0], rs["pos"][1], Yphi(296), z=0.6)
    arm2 = f(kit.armchair, *free_s(116, SR - 1.3, 296 + 180)[:2], Yphi(296 + 180), mat="CT_PlasterRed")
    f(kit.rug, *S(cu, cv)[:2], 0.0, z=0.006, w=2.6, d=2.6, name="rug_round_0", round=True)     # over the parquet
    f(kit.floor_lamp, *free_s(158, 4.3, 0)[:2], 0.0, shade="CT_PlasterYellow")
    f(kit.plant, *free_s(-31, 3.45, 0)[:2], 0.0, kind="ficus", pot="CT_PlasterRed", h=1.1, seed=8)
    f(kit.wall_clock, *wall_w(0.0), zc=2.62, face="clock_3")
    # the hobby corner by the stair's foot: the potter's wheel, or the aquarium; the potter's kiln and clay shelves, or
    # the painter's shelf of pigments
    if ALT == "wheel":
        w0 = free_s(-8, 3.0, 90)
        wh = f(kit.potters_wheel, w0[0], w0[1], Yphi(90))
        kp = free_s(27, 3.05, 207)
        kl = f(kit.kiln, kp[0], kp[1], Yphi(207))
    else:
        w0 = free_s(-8, 3.0, 90)
        wh = f(kit.aquarium, w0[0], w0[1], Yphi(90), w=1.0)
    x, y, yw = wall_s(33)
    cs = f(kit.shop_shelf, x, y, yw, w=1.0, h=1.8, d=0.4, levels=4, goods="jars", seed=SEED + 11)
    # leap pass: the middle globe's lamp became the абажур over the tea table (_studio_leap); the easels' light an
    # enamel cone, warmer; the day bed's globe a low warm glow (the drum's far side dusky in the evening)
    kit.pendant(B, *free_s(150, 2.6, 0)[:2], CEIL, drop=0.75, kind="cone", light=True, lumens=440, colour="#FFD9A8")
    kit.pendant(B, *free_s(35, 2.6, 0)[:2], CEIL, drop=0.6, light=True, lumens=260, colour="#FFC890")
    # ---- studio things
    H.seat("studio_armchair", arm2)
    H.seat("studio_kitchen_chair", ch1)
    H.seat("studio_stool", stool)
    B.thing("studio_daybed", "bed", bed["pos"][:2] + (0.5,), bed["yaw"], height=0.5, rest="private")
    B.thing("studio_easel_dunes", "craft", ea["pos"][:2] + (1.1,), ea["yaw"], what="easel")
    B.thing("studio_easel_blank", "craft", eb["pos"][:2] + (1.1,), eb["yaw"], what="easel")
    B.thing("studio_drafting_table", "craft", dt["pos"][:2] + (0.95,), dt["yaw"], what="easel")
    B.thing("studio_art_shelf", "shelf", sh2["pos"][:2] + (1.3,), sh2["yaw"], topic="art")
    B.thing("studio_board_exhibit", "board", ex["pos"][:2] + (1.6,), ex["yaw"], topic="exhibit")
    B.thing("studio_picture_portrait", "board", wall_w(-1.45)[:2] + (1.8,), wall_w(-1.45)[2], topic="painting")
    B.thing("studio_picture_pines", "board", wall_w(1.55)[:2] + (1.7,), wall_w(1.55)[2], topic="painting")
    B.thing("studio_picture_abstract", "board", wall_w(2.65)[:2] + (1.8,), wall_w(2.65)[2], topic="painting")
    B.thing("studio_record_player", "machine", rp["pos"][:2] + (0.65,), rp["yaw"], what="record_player")
    B.thing("studio_brushes", "craft", btab["pos"][:2] + (0.85,), btab["yaw"], what="brushes")
    if ALT == "wheel":
        B.thing("studio_potters_wheel", "craft", wh["pos"][:2] + (0.6,), wh["yaw"], what="potters_wheel")
        ws = hk._local(w0[0], w0[1], Yphi(90), 0.0, 0.55)          # the wheel's own stool, facing the wheel head
        B.thing("studio_wheel_try", "craft", (ws[0], ws[1], 0.45), Yphi(90), what="potters_wheel", height=0.45)
        B.thing("studio_kiln", "machine", kl["pos"][:2] + (1.0,), kl["yaw"], what="kiln")
        B.thing("studio_clay_shelf", "shelf", cs["pos"][:2] + (1.2,), cs["yaw"], topic="clay")
    else:
        B.thing("studio_aquarium", "screen", wh["pos"][:2] + (1.0,), wh["yaw"], what="aquarium")
        B.thing("studio_pigments", "shelf", cs["pos"][:2] + (1.2,), cs["yaw"], topic="pigments")
    hl = free_s(222, SR - 0.3, 42)
    B.thing("studio_hex_light", "board", (hl[0], hl[1], 1.0), hl[2], what="hexlight")
    B.spot("studio_easel", "work", ea["front"][:2] + (0.0,), (ea["yaw"] + 0.0) % 360)
    # ---- the curved stair (collision in the shell) and the living drum over the studio
    _curved_stair(B, P, (cu, cv), CEIL, ST)
    # the seventh step creaks (a thing on its tread, facing down the flight: looked at from the steps below)
    a7 = (sa[6] + sa[7]) / 2
    rm = (STAIR_RI + STAIR_PT + R2 - INNER) / 2
    s7, lo = P(a7, rm), P(a7 - 1.0, rm)
    B.thing("stair_step_7", "board", (s7[0], s7[1], 7 * ST / STAIR_N + 0.3), hk.yaw_facing(lo[0] - s7[0], lo[1] - s7[1]),
            what="step")
    _living_drum(B, f, H, S, Y, Yphi, wall_s, free_s, cu, cv, SR, L, TP, _clip(big, M, V), _clip(slab, M, V), inside)
    # ---- small things that answer a touch (backlog item 31): the mailboxes, a switch either side of the doorway, the
    # kitchenette's tap, a hexagon's vent that opens
    hk.mailbox_thing(B, "lobby_mailboxes", *wall_l(-12), rows=3)
    lx, ly = S(dw + 0.32, -TP / 2)
    hk.switch(B, "lobby_switch", lx, ly, Y(0.0, -1.0))
    sx, sy = S(-dw - 0.32, TP / 2)
    hk.switch(B, "studio_switch", sx, sy, Y(0.0, 1.0))
    kx, ky, kyw = wall_s(90, back=0.2)
    r = math.radians(kyw)
    hk.tap_thing(B, "studio_tap", kx - 0.3 * math.cos(r), ky - 0.3 * math.sin(r), kyw)
    wid = hk.window_latch(B, "studio_vent", free_s(150, SR, 0)[:2], what="vent", room=lambda x_, y_: inside(x_, y_, 0.02),
                          sash=False)
    _hex_sash(B, "studio_vent", wid, "vent")
    _homes3_studio(B, f, ea, bed, wall_w, free_s, Yphi, S, TP)
    _studio_leap(B, studio_poly, S, U, V, TP, dw, wall_w, free_s)
    _living_leap(B, studio_poly, S, U, V, TP, free_s)
    _dress(B, locals())
    H.check("twin")



def _living_drum(B, f, H, S, Y, Yphi, wall_s, free_s, cu, cv, SR, L, TP, up_poly, floor_poly, inside):
    """The living drum over the studio (2026-12-12; floor at ST, ceiling at 2 ST - 0.15), up the curved stair: the
    kitchen with its kettle, cupboard and tap, the dining table with the day's note, the double bed with a photo on the
    bedside table, the wardrobe, the sofa against the waist wall under a painting, an armchair by a hexagon with the
    radio. In P-T1H3 it is Valentina and Hamish Tadesse's flat 1-02 (his fishing rods, her Sunday sun over the sofa); in
    P-T3H1 the Okonkwos' rooms over their studio (Emiliano's shelf and drawings, a calm sea over the sofa)."""
    Z = ST
    UC = 2 * ST - 0.15
    # ---- shell: the waist wall on this floor, the ceiling; the floor is the studio ceiling's slab
    wall = [S(-L / 2 + 0.1, -TP / 2), S(L / 2 - 0.1, -TP / 2), S(L / 2 - 0.1, TP / 2), S(-L / 2 + 0.1, TP / 2)]
    prism(B.m, "CT_Plaster", wall if _area(wall) > 0 else wall[::-1], Z, UC, top=False, bottom=False)
    _flat(B.m, "CT_Interior", up_poly, UC, False)
    _flat(B.detail, "CT_Floor", floor_poly, Z + 0.004, True)

    def g(fn, x, y, yaw=0.0, **kw):
        return f(fn, x, y, yaw, z=Z, **kw)

    # ---- by the stair's head: the light switch, the wardrobe
    x, y, yw = wall_s(21)
    hk.switch(B, "living_switch", x, y, yw, z=Z)
    x, y, yw = wall_s(40)
    g(kit.wardrobe, x, y, yw, w=1.0)
    hk.wardrobe_thing(B, "living_wardrobe", x, y, yw, z=Z)
    # ---- the kitchen on the far wall: kettle on the hob, the cupboard, the sink's tap; the dining table
    mods = "cupboard,stove,sink,fridge"
    kx, ky, kyw = wall_s(90, back=0.2)
    g(kit.kitchen_unit, kx, ky, kyw, modules=mods)
    hk.kettle(B, "living_kettle", kx, ky, kyw, z=Z, modules=mods)
    hk.cupboard_thing(B, "living_cupboard", kx, ky, kyw, z=Z, modules=mods, k=0)
    tx, ty = hk._local(kx, ky, kyw, 0.3, 0.0)
    hk.tap_thing(B, "living_tap", tx, ty, kyw, z=Z)
    dx_, dy_, dyw = free_s(90, 2.45, 0)
    dt = g(kit.table, dx_, dy_, dyw, w=1.0, d=0.7)
    LK = LOOK[ALT]
    chs = kit.around_table(B, dx_, dy_, 1.0, 0.7, dyw, z=Z, per_side=(1, 1, 0, 0), kind="wood", mat=LK["chairs"])
    ttop = Z + 0.75
    if ALT == "wheel":     # r10: Yasmin's cardigan over a chair back (she comes home late and drops it there)
        c0 = chs[0]
        h3.cardigan(B, *hk._local(c0["pos"][0], c0["pos"][1], c0["yaw"], 0.0, 0.215), Z + 0.865, c0["yaw"],
                    mat="CT_PlasterGreen", w=0.36, hang=0.3)
    hk.note_left(B, "living_note", *hk._local(dx_, dy_, dyw, -0.3, 0.17), ttop)
    kit.teapot(B, *hk._local(dx_, dy_, dyw, 0.05, 0.2), ttop, 0.0)
    kit.cup(B, *hk._local(dx_, dy_, dyw, 0.4, 0.22), ttop, 0.0)
    kit.cup(B, *hk._local(dx_, dy_, dyw, -0.42, -0.25), ttop, 0.0)
    # ---- the bed (theirs: looked at, not lain on), bedside tables, the photo
    bx, by, byw = wall_s(145, back=1.25)
    bd = g(kit.bed, bx, by, byw, size="double", blanket=LK["blanket"])
    for phi, ph in ((126, False), (164, True)):
        x, y, yw = free_s(phi, SR - 0.32, phi + 180)
        g(kit.bedside_table, x, y, yw, lamp=True)
        if ph:
            hk.photo_frame(B, "living_photo", x, y, yw, z=Z)
    # ---- Hamish's fishing rods, or Emiliano's shelf
    x, y, yw = wall_s(181)
    if ALT == "tank":
        g(kit.rod_rack, x, y, yw, w=1.0, n=4)
        B.thing("living_rods", "board", (x, y, Z + 1.3), yw, what="rods")
    else:
        ksh = g(kit.bookshelf, x, y, yw, w=0.9, h=1.4, levels=3, topic="kids", seed=SEED + 21)
        B.thing("living_kids_shelf", "shelf", ksh["pos"][:2] + (Z + 1.0,), ksh["yaw"], topic="kids")
    # ---- an armchair by a hexagon, the radio on its table
    ax_, ay_, ayw = free_s(206, 3.85, 26)
    arm = g(kit.armchair, ax_, ay_, ayw, mat=LK["arm"])
    rx, ry, ryw = free_s(222, 4.45, 42)
    rt = g(kit.table, rx, ry, ryw, w=0.5, d=0.4, h=0.6)
    kit.radio(B, rx, ry, Z + 0.6, ryw)
    B.thing("living_radio", "machine", (rx, ry, Z + 0.8), ryw, what="radio")
    # ---- the sofa against the waist wall, the painting over it, a clock, the lamp, the rug, a plant
    sx_, sy_ = S(0.0, TP / 2 + 0.5)
    sofa = g(kit.sofa, sx_, sy_, Y(0.0, 1.0), seats=3, mat=LK["sofa"])
    ctx, cty = S(0.0, TP / 2 + 2.0)
    g(kit.coffee_table, ctx, cty, Y(0.0, 1.0), w=1.0, d=0.5)
    px, py = S(0.0, TP / 2 + 0.002)
    if ALT == "tank":
        _framed(B, px, py, Z, Y(0.0, 1.0), "poster_sun_1", SUN_WEEK[-1][3], 0.62, 0.8, 1.75)
    else:
        g(kit.picture, px, py, Y(0.0, 1.0), name="painting_sea_calm", w=1.0, zc=1.75)
    B.thing("living_picture", "board", (px, py, Z + 1.75), Y(0.0, 1.0), topic="painting")
    cx_, cy_ = S(2.3, TP / 2 + 0.002)
    g(kit.wall_clock, cx_, cy_, Y(0.0, 1.0), zc=2.2, face="clock_1")
    if ALT == "wheel":
        k1x, k1y = S(-2.2, TP / 2 + 0.002)
        g(kit.poster, k1x, k1y, Y(0.0, 1.0), name="kids_2", w=0.5, zc=1.5)
    g(kit.floor_lamp, *S(-1.55, TP / 2 + 0.35), 0.0, shade=LK["lampshade"])
    rn, rround, rw, rd = LK["rug"]
    f(kit.rug, *free_s(0, 0.6, 0)[:2], Y(0.0, 1.0), z=Z + 0.006, w=rw, d=rd, name=rn, round=rround)   # over the floor
    g(kit.plant, *free_s(-28, 3.45, 0)[:2], 0.0, kind="monstera", pot=LK["pot"], h=1.0, seed=12)
    # leap pass: the dining globe's lamp is the абажур over the table (_living_leap). r10: the sofa's globe is the
    # family's own second light: the Tadesses' brass picture light on the rescued sun, the Okonkwos' paper lantern
    if ALT == "tank":
        plx, ply = S(0.0, TP / 2 + 0.003)
        dr.picture_light(B, plx, ply, Z, Y(0.0, 1.0), zc=2.27, w=0.56, light=True, **LK["sofa_lamp"])
    else:
        lx_, ly_ = free_s(-90, 2.4, 0)[:2]
        dr.paper_lantern(B, lx_, ly_, UC, drop=0.75, r=0.32, light=True, **LK["sofa_lamp"])
    _homes3_living(B, g, S, Y, free_s, wall_s, Z, TP, bx, by, byw, dx_, dy_, dyw, ttop, sx_, sy_, rx, ry, ryw)
    # ---- dressing: breakfast for two on weekday mornings, supper's plates in the evening
    with B.dress("living_breakfast", weekdays=(0, 1, 2, 3, 4), hours=(7.0, 10.0)):
        dk.plate_crumbs(B, *hk._local(dx_, dy_, dyw, -0.18, -0.17), ttop, dyw, seed=5)
        dk.plate_crumbs(B, *hk._local(dx_, dy_, dyw, 0.22, -0.17), ttop, dyw + 180.0, seed=6)
    with B.dress("living_supper", hours=(18.5, 21.5)):
        kit.plates(B, *hk._local(dx_, dy_, dyw, 0.0, -0.15), ttop, dyw, n=2)
        kit.glass(B, *hk._local(dx_, dy_, dyw, 0.4, -0.05), ttop, 0.0)
    # ---- spots on this floor (a standing place by the table, one at the stair's head): the floor under the things here
    B.spot("living_table", "stand", free_s(90, 1.5, 0)[:2] + (Z,), Yphi(90))
    B.spot("living_stair_head", "stand", free_s(28, 4.3, 0)[:2] + (Z,), Yphi(208))
    # ---- things: seats, the bed, the picture, the window
    H.seat("living_sofa", sofa, 1)
    H.seat("living_armchair", arm)
    H.seat("living_chair", chs[1])
    B.thing("living_bed", "bed", bd["pos"][:2] + (Z + 0.5,), bd["yaw"], height=0.5, rest="private")
    wid = hk.window_latch(B, "living_window", free_s(214, SR, 0)[:2], z=Z, what="window",
                          room=lambda x_, y_: inside(x_, y_, 0.02), sash=False)
    _hex_sash(B, "living_window", wid, "window")

def _dress(B, L):
    """Swappable sets (docs/city_dress.md): the painter's breakfast, flowers and a book on the lobby coffee table, mittens
    on the lobby radiator, a wet day by the door, boots by the season. Positions come from _interior's own frame."""
    tb, wall_l = L["tb"], L["wall_l"]
    ttop, ctop = 0.75, 0.42                     # kit.table(h 0.75) in the studio; the coffee table in the lobby
    with B.dress("studio_breakfast", weekdays=(0, 1, 2, 3, 4), hours=(7.5, 10.0)):
        dk.plate_crumbs(B, tb[0] - 0.2, tb[1] - 0.12, ttop, 0.0, seed=1)
        kit.newspaper(B, tb[0] - 0.02, tb[1] + 0.26, ttop, 20.0, seed=3)
    with B.dress("studio_weekend", weekdays=(5, 6), hours=(9.0, 12.5)):
        dk.plate_crumbs(B, tb[0] - 0.2, tb[1] - 0.12, ttop, 90.0, seed=2)
        kit.glass(B, tb[0] + 0.15, tb[1] - 0.2, ttop, 0.0)
    if ALT == "tank":
        # Valentina's sun (P-T1H3): primed on Monday, the sea on Tuesday, a pale sun by Thursday, the red one at the
        # weekend; on Monday it is scraped down again (the easel's lines follow the same days: x_twin_cylinder.json)
        e2, yv = L["e2"], L["Yphi"](-20)
        for nm, days, cell, rect in SUN_WEEK:
            with B.dress("studio_sun_" + nm, weekdays=days):
                _easel_canvas(B, e2[0], e2[1], 0.0, yv, cell, rect, part=0.55 if nm == "sea" else 1.0)
    else:
        # the potter's kiln fires on Saturday (its schedule on the board and in its lines): the peephole glows
        kp = L["kp"]
        with B.dress("studio_kiln_firing", weekdays=(5,), hours=(10.0, 23.5)):
            p = kit._P(B, kp[0], kp[1], 0.0, L["Yphi"](207), "kiln_glow")
            p.kind = "wall"                     # the peephole's glow on the kiln's door, not a prop on a surface
            p.box("CT_Opal", -0.032, 0.032, -0.517, -0.513, 0.908, 0.962, f="y")
            p.done()
    per = 7 if ALT == "tank" else 9              # a different flower week in each variant's home
    for nm, (a, b) in (("fresh", (0, per - 3)), ("wilt", (per - 3, per - 1)), ("empty", (per - 1, per))):
        with B.dress("lobby_flowers_" + nm, phase=(per, a, b)):
            if nm == "wilt":
                dk.vase_wilted(B, -0.85, 5.88, ctop, 0.0, seed=4)
            else:
                kit.vase(B, -0.85, 5.88, ctop, 0.0, flowers=(nm == "fresh"), seed=4)
    with B.dress("lobby_book", chance=0.5):
        dk.book_face_down(B, -0.85, 5.2, ctop, 100.0, seed=2)
    x, y, yw = wall_l(168)                      # the radiator: top z 0.72, 0.08 out from the wall
    ry = math.radians(yw)
    with B.dress("lobby_mittens", season="cold_months"):
        dk.mitten_pair(B, x + 0.08 * math.sin(ry) - 0.33 * math.cos(ry), y - 0.08 * math.cos(ry) - 0.33 * math.sin(ry), 0.72, yw, seed=3)
    with B.dress("lobby_rain", weather=("rain", "wet")):
        dk.doormat_wet(B, 2.0, 3.55, 0.01, 0.0)
        dk.umbrella_open(B, 3.35, 3.95, 0.01, 30, seed=1)
        dk.umbrella_open(B, 0.7, 4.2, 0.01, 200, seed=2)
    # 2026-12-11: coats on the concierge's hat stand (kit.hat_stand at 6.05, 4.1) by the months
    for nm, months, n in (("winter", (11, 12, 1, 2, 3), 2), ("autumn", (4, 5, 9, 10), 1)):
        with B.dress("lobby_stand_" + nm, months=months):
            dk.coats_on_stand(B, 6.05, 4.1, 0.0, 0.0, season=nm, n=n, seed=8)
    for nm, months, kind in (("winter", (12, 1, 2), "felt"), ("mild", (3, 4, 5, 9, 10, 11), "rubber"),
                             ("summer", (6, 7, 8), "sandals")):
        with B.dress("lobby_boots_" + nm, months=months):
            dk.boots(B, 4.0, 3.85, 0.01, 15.0, kind=kind, seed=5)


# ================================================================================================ homes2 look pass (2026-12-22)
# Who lives here at a glance. The studio: a paint-spattered sheet under the easel, canvases leaning on the waist wall, a
# throw on the day bed, the potter's bin of clay by the wheel (P-T3H1). The living drum: a cloth on the dining table, a
# throw and two pairs of slippers at the bed, cushions on the sofa, a doily under the radio, the family's photos, the
# kitchen in use, Hamish's tackle box under his rods (P-T1H3). Looks only: no thing, spot or lamp added or moved.
def _homes3_studio(B, f, ea, bed, wall_w, free_s, Yphi, S, TP):
    h3.drop_cloth(B, ea["pos"][0], ea["pos"][1], 0.012, ea["yaw"], w=1.4, d=1.2, seed=SEED)
    cx, cy, cyw = wall_w(-1.95)
    vx, vy = S(-1.95, TP / 2 + 0.24)
    h3.canvases(B, vx, vy, 0.0, cyw, n=3, seed=SEED + 4)
    bx, by = hk._local(bed["pos"][0], bed["pos"][1], bed["yaw"], 0.0, -0.72)
    h3.throw(B, bx, by, 0.53, bed["yaw"], w=1.04, d=0.42, mat="CT_PlasterGreen", stripe="CT_PlasterYellow")
    x, y, _ = free_s(315, 2.45, 0)
    if ALT == "wheel":
        x2, y2, _ = free_s(-20, 3.95, 0)
        h3.clay_bin(B, x2, y2, 0.0, Yphi(160))
        # the drying table: the week's pots, bowls and jugs, two rows, unfired and glazed
        wt = kit.table(B, x, y, 0.0, Yphi(135), w=1.3, d=0.6, h=0.8)
        for k, dv in enumerate((-0.13, 0.14)):
            px, py = hk._local(x, y, Yphi(135), 0.0, dv)
            h3.pottery_row(B, px, py, wt["top"], Yphi(135), n=5, w=1.15, seed=SEED * 10 + k, glazed=0.3 + 0.3 * k)
    else:
        # the week's still life on a little table in the light of the hexagons
        st = kit.table(B, x, y, 0.0, Yphi(135), w=0.6, d=0.6, h=0.72)
        h3.still_life(B, x, y, st["top"], Yphi(135), cloth="CT_TileWhite", seed=SEED)


def _homes3_living(B, g, S, Y, free_s, wall_s, Z, TP, bx, by, byw, dx_, dy_, dyw, ttop, sx_, sy_, rx, ry, ryw):
    LK = LOOK[ALT]
    if ALT == "tank":       # Valentina's lace over a blue-bordered cloth
        h3.tablecloth(B, dx_, dy_, ttop, dyw, w=1.0, d=0.7, drop=0.18, mat="CT_TileWhite", border=LK["cloth_border"])
    else:                   # a flowered oilcloth that wipes clean of clay and felt-tip
        h3.cloth(B, dx_, dy_, ttop, dyw, w=1.0, d=0.7, drop=0.16, mat="CT_TileWhite", cell="fabric_3")
    # r10: the bedspread tells whose bed it is: the Tadesses' patchwork quilt, the Okonkwos' sea with Emiliano's whale
    qc, qs, qt = LK["quilt"]
    dr.quilt(B, bx, by, Z, byw, cell=qc, side=qs, fold="CT_TileWhite", tile=qt)
    if ALT == "tank":      # a crocheted blanket folded over the foot of the patchwork
        tx, ty = hk._local(bx, by, byw, 0.0, -0.78)
        h3.throw(B, tx, ty, Z + 0.535, byw, w=1.78, d=0.4, mat="CT_ShipCream", stripe="CT_PlasterRed")
    if ALT == "wheel":
        wx, wy = hk._local(bx, by, byw, 0.1, -0.35)
        dr.whale(B, wx, wy, Z + 0.525, byw + 90.0, L=0.95)
    for side, mat in ((1, "CT_Leather"), (-1, "CT_PlasterPink")):
        px, py = hk._local(bx, by, byw, side * 1.08, 0.15)
        h3.slippers(B, px, py, Z + 0.012, byw + side * 90.0, mat=mat)
    cx, cy = hk._local(sx_, sy_, Y(0.0, 1.0), 0.0, 0.21)
    h3.cushion_pair(B, cx, cy, Z + 0.45, Y(0.0, 1.0), gap=1.3, mats=LK["cushions"])
    h3.doily(B, rx, ry, Z + 0.6, ryw, r=0.17)
    px, py = S(1.6, TP / 2 + 0.002)
    h3.photo_wall(B, px, py, Z, Y(0.0, 1.0), zc=1.6, n=5, w=0.6, seed=SEED + 40)
    kx, ky, kyw = wall_s(90, back=0.2)
    h3.kitchen_life(B, kx, ky, Z, kyw, "cupboard,stove,sink,fridge", board=True, towel_mat=LK["towel"], seed=SEED)
    if ALT == "tank":
        x, y, yw = free_s(181, 4.6, 1)
        h3.fishing_tackle(B, x, y, Z, Y(-1.0, 0.0))


from _wallhang import hung  # noqa: E402  (QA r9: nothing hangs over the glass)
build = hung(build)


# ================================================================================================ leap pass (2026-12-22, round 3)
# The studio was a white drum on a grey floor under three even globes. Now: herringbone parquet over the whole drum (the
# round rug, the drop cloth over it), the waist wall dressed as a room wall (wood wainscot to a rail, cream paint above to
# a picture rail with a paper frieze, skirting, the doorway's architrave) so the pictures hang on something; the warm
# heart is the red silk абажур low over the tea table at the kitchenette (the old middle globe's lamp), the easels under
# a warm enamel cone, the day bed's corner a low glow; a sideboard by the west end of the waist wall with the week's
# work on it (glazed pots in the potter's house, pigment jars and brushes in the painter's).
def _studio_leap(B, studio_poly, S, U, V, TP, dw, wall_w, free_s):
    m = B.detail
    poly = studio_poly if _area(studio_poly) > 0 else studio_poly[::-1]
    xs, ys = [q[0] for q in poly], [q[1] for q in poly]
    F = h3.Fr()
    h3.herringbone(m, F, (min(xs), min(ys), max(xs), max(ys)), 0.008, bl=0.6, bw=0.12, gap=0.005, bb=0.0, seed=SEED,
                   along="u", clip=_convex(poly))
    # the waist wall, studio side: frame origin on its face, u along the wall, v into the studio
    o = S(0.0, TP / 2)
    FW = h3.Fr(o, U, V)
    ue = 3.15
    h3.wall_finish(m, FW, (-ue, 0.0), (ue, 0.0), 0.0, CEIL, holes=[(ue - dw - 0.08, ue + dw + 0.08, 0.0, 2.15)],
                   lower="CT_Wood", upper="CT_ShipCream", frieze="CT_Paper", dado=1.0, prail=2.45, rail="CT_WoodLight",
                   frames=None)                     # the doorway keeps its white jambs
    # the drum under its hexagons: a terracotta plinth to a wooden rail and a skirting along every facet (the stair's
    # sector and the waist chord left out)
    M = S(0.0, 0.0)
    for k in range(len(poly)):
        a, b = poly[k], poly[(k + 1) % len(poly)]
        if all(abs((q[0] - M[0]) * V[0] + (q[1] - M[1]) * V[1]) < 0.3 for q in (a, b)):
            continue
        mx, my = (a[0] + b[0]) / 2 - C2[0], (a[1] + b[1]) / 2 - C2[1]
        phi = math.degrees(math.atan2(mx * V[0] + my * V[1], mx * U[0] + my * U[1]))
        if STAIR_A0 - 6.0 < phi < STAIR_A0 + STAIR_N * STAIR_DA + 6.0:
            continue
        h3.wall_finish(m, F, a, b, 0.0, CEIL, lower="CT_PlasterRed", upper=None, frieze=None, dado=0.34, prail=None,
                       rail="CT_Wood", skirt="CT_Wood", frames=None)
    # ---- the warm heart: the абажур low over the tea table
    tx, ty, _ = free_s(90, 2.6, 0)
    h3.abazhur(B, tx, ty, CEIL, drop=1.15, r=0.4, mat="CT_PlasterRed", fringe="CT_PlasterYellow", light=True, lumens=480,
               colour="#FFC285", radius=6.0)
    h3.cloth(B, tx, ty, 0.75, free_s(90, 2.6, 0)[2], w=0.9, d=0.7, drop=0.18, mat="CT_TileWhite", cell="fabric_0")
    # ---- the sideboard at the west end of the waist wall, the week's work on it
    sx, sy = S(-2.8, TP / 2 + 0.004)
    yw = hk.yaw_facing(V[0], V[1])
    sb = h3.sideboard(B, sx, sy, 0.0, yw, w=0.7, d=0.42, h=0.84, mat="CT_Wood", panel="CT_WoodLight", seed=SEED + 2)
    t = sb["top"]
    cx, cy = S(-2.8, TP / 2 + 0.22)
    if ALT == "wheel":
        h3.pottery_row(B, cx, cy, t, yw, n=3, w=0.6, seed=SEED + 7, glazed=0.9)
    else:
        kit.paint_jars(B, *S(-2.95, TP / 2 + 0.2), t, yw, n=4, seed=SEED + 7)
        _brush_jars(B, *S(-2.55, TP / 2 + 0.25), t, yw, n=2, seed=SEED + 8)


def _convex(poly):
    """The convex hull (CCW) of a polygon's points (monotone chain)."""
    pts = sorted(set((round(p[0], 6), round(p[1], 6)) for p in poly))
    cr = lambda o, a, b: (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lo, hi = [], []
    for p in pts:
        while len(lo) >= 2 and cr(lo[-2], lo[-1], p) <= 0:
            lo.pop()
        lo.append(p)
    for p in reversed(pts):
        while len(hi) >= 2 and cr(hi[-2], hi[-1], p) <= 0:
            hi.pop()
        hi.append(p)
    return lo[:-1] + hi[:-1]


def _living_leap(B, studio_poly, S, U, V, TP, free_s):
    """The living drum over the studio: the leap pass laid the herringbone round the stair's well (three convex pieces of
    one pattern), the абажур over the dining table and a sideboard under the clock; round 10 gives each family its own
    drum (LOOK): paint on the drum's facets behind the hexagons, the waist wall's covering, the floor (the Tadesses' worn
    dark parquet, the Okonkwos' painted boards), a ceiling, the dining lamp's fixture, and the wear of their days."""
    m = B.detail
    LK = LOOK[ALT]
    Z, UC = ST, 2 * ST - 0.15
    hull = _convex(studio_poly if _area(studio_poly) > 0 else studio_poly[::-1])
    xs, ys = [q[0] for q in hull], [q[1] for q in hull]
    rect = (min(xs), min(ys), max(xs), max(ys))
    F = h3.Fr()
    _, ah, ae = _stair_angles()
    Dir = lambda phi, r: (C2[0] + r * (math.cos(math.radians(phi)) * U[0] + math.sin(math.radians(phi)) * V[0]),
                          C2[1] + r * (math.cos(math.radians(phi)) * U[1] + math.sin(math.radians(phi)) * V[1]))
    R = 30.0
    pieces = [[Dir(ae, R), Dir(ae + 90.0, R), Dir(ae + 180.0, R)],                       # ae .. ae + 180
              [C2, Dir(ae + 180.0, R), Dir((ae + 180.0 + ah + 360.0) / 2, R), Dir(ah + 360.0, R)],   # .. round to ah
              [C2] + [Dir(ah + (ae - ah) * k / 4, STAIR_RI - 0.02) for k in range(5)]]   # inside the well's parapet
    for k, pc in enumerate(pieces):
        cl = h3._clip_convex(hull, pc if _area(pc) > 0 else pc[::-1])
        if len(cl) < 3:
            continue
        cl = cl if _area(cl) > 0 else cl[::-1]
        if ALT == "tank":      # fifty-year-old parquet: small staves, three tones of old varnish and a darker one
            h3.herringbone(m, F, rect, Z + 0.008, bl=0.48, bw=0.096, gap=0.005, bb=0.0, seed=SEED + 50, along="u",
                           mats=("CT_Wood", "CT_Wood", "CT_Leather", "CT_WoodLight"), clip=cl)
        else:                  # painted floorboards (the brown-red of a rented flat), across the room
            Fb = h3.Fr((0.0, 0.0), U, V)
            us = [q[0] * U[0] + q[1] * U[1] for q in hull]
            vs = [q[0] * V[0] + q[1] * V[1] for q in hull]
            dr.boards(m, Fb, (min(us), min(vs), max(us), max(vs)), Z + 0.008, w=0.17,
                      mats=("CT_PlasterRed",), gap=0.007, along="v", seed=SEED + 50,
                      clip=cl)
    # ---- the drum's own paint, behind the hexagons (their frame rings and panes stay in front of it)
    facets, hexes = [], {}
    for e in _ring_edges(True):
        if e["tag"] != "c2":
            continue
        i = len(facets)
        facets.append((e["p0"], e["p1"]))
        if e["full"]:
            L_ = math.dist(e["p0"], e["p1"])
            for r_, zc in ((2, ST + 0.92), (3, ST + 2.42)):
                if (e["k"] + r_) % 2 == 0:
                    hexes.setdefault(i, []).append((L_ / 2, zc, HA * 1.18, HC * 1.18))
    dr.drum_lining(B, facets, Z, UC, upper=LK["drum"], lower=LK["dado"], dado=LK["dado_h"], rail=LK["rail"],
                   skirt=LK["skirt"], depth=INNER + 0.003, hexes=hexes)
    # ---- the ceiling (the shell's grey lining hidden): warm old cream, or white with a sunny band round the edge
    dr.ceiling(m, hull, UC - 0.004, LK["ceil"])
    if LK["ceil_band"]:
        dr.ceiling_ring(m, hull, UC - 0.006, 0.28, LK["ceil_band"])
    # ---- the waist wall behind the sofa
    FW = h3.Fr(S(0.0, TP / 2), U, V)
    h3.wall_finish(m, FW, (-3.15, 0.0), (3.15, 0.0), Z, UC, lower=LK["waist_lower"], upper=LK["waist_upper"],
                   frieze=LK["waist_frieze"], dado=LK["waist_dado"], prail=LK["waist_prail"], rail=LK["waist_rail"],
                   tile=LK["waist_tile"], frames=None)
    # ---- the dining lamp: the warm heart of the flat
    dx_, dy_, dyw = free_s(90, 2.45, 0)
    if ALT == "tank":      # Valentina's mother's абажур: faded green silk, a cream fringe, an amber glow, hung low
        h3.abazhur(B, dx_, dy_, UC, drop=0.95, r=0.42, mat="CT_PlasterGreen", fringe="CT_ShipCream", light=True,
                   **LK["dine"])
    else:                  # a yellow enamel cone ("Sunny", like the glaze), whiter light for homework and supper
        dr.enamel_cone(B, dx_, dy_, UC, drop=0.85, r=0.28, mat="CT_PlasterYellow", rim="CT_ShipNavy", light=True,
                       **LK["dine"])
    # ---- the sideboard under the clock
    sx, sy = S(2.2, TP / 2 + 0.004)
    yw = hk.yaw_facing(V[0], V[1])
    if ALT == "tank":      # the good china, lace, a lamp, a jug of flowers
        sb = h3.sideboard(B, sx, sy, Z, yw, w=1.0, d=0.42, h=0.84, mat="CT_Wood", panel="CT_WoodLight", seed=SEED + 9)
        t = sb["top"]
        h3.cloth(B, *S(2.2, TP / 2 + 0.22), t, yw, w=0.7, d=0.28, drop=0.05, mat="CT_TileWhite", lace="CT_Paper")
        kit.table_lamp(B, *S(1.88, TP / 2 + 0.22), t + 0.004, yw, shade="CT_PlasterGreen")
        kit.vase(B, *S(2.45, TP / 2 + 0.22), t + 0.004, 0.0, flowers=True, seed=SEED + 3)
    else:                  # a cheap painted one: Mads's glazed pots on it, Yasmin's cape and scissors left out
        sb = h3.sideboard(B, sx, sy, Z, yw, w=1.0, d=0.42, h=0.84, mat="CT_WoodLight", panel="CT_PlasterBlue",
                          seed=SEED + 9)
        t = sb["top"]
        h3.pottery_row(B, *S(2.42, TP / 2 + 0.22), t, yw, n=3, w=0.45, seed=SEED + 17, glazed=0.9)
        dr.barber_kit(B, *S(1.92, TP / 2 + 0.22), t, yw)
    _living_wear(B, LK, S, Y_of(U, V), free_s, TP, Z)


def Y_of(U, V):
    return lambda fu, fv: hk.yaw_facing(fu * U[0] + fv * V[0], fu * U[1] + fv * V[1])


def _living_wear(B, LK, S, Y, free_s, TP, Z):
    """Round 10: wear and the family's own things on the living floor (looks only: no thing, spot or lamp)."""
    m = B.detail
    head = free_s(28, 4.3, 0)[:2]            # the stair's head (a spot: kept clear, the wear runs past it)
    table = free_s(90, 1.5, 0)[:2]           # the standing place by the table (a spot)
    sink = free_s(90, 3.6, 0)[:2]            # before the kitchen's sink
    zf = Z + 0.0095
    if ALT == "tank":
        # fifty years of the same way, stair -> kettle -> table, the varnish worn pale; a faded runner over the middle
        dr.worn_staves(m, [free_s(34, 3.9, 0)[:2], free_s(62, 3.2, 0)[:2], sink, table], Z + 0.008, 0.55,
                       ("CT_Wood", "CT_Leather"), "CT_WoodLight", seed=3)
        dr.worn_staves(m, [free_s(200, 3.0, 0)[:2], free_s(212, 3.5, 0)[:2]], Z + 0.008, 0.6,
                       ("CT_Wood", "CT_Leather"), "CT_WoodLight", seed=7)     # before the armchair
        rx, ry = free_s(52, 3.3, 0)[:2]
        dr.runner(B, rx, ry, Z, _dir(free_s, 34, 3.9, 70, 2.75), w=0.7, d=1.5, cell="rug_3", border="CT_PlasterGreen")
        # the Sunday suns carried up wet: red and yellow drops from the stair's head to the wall behind the sofa
        dr.drips(m, [free_s(20, 3.7, 0)[:2], free_s(-20, 2.6, 0)[:2], S(0.6, TP / 2 + 1.25)], Z + 0.0125,
                 ("CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterRed"), seed=11)
        # Hamish's oilskin on a peg by the wardrobe, his and her slippers are at the bed already; canvases on edge
        x, y = S(-2.5, TP / 2 + 0.002)
        dr.oilskin(B, x, y, Z + 1.9, Y(0.0, 1.0), mat="CT_PlasterYellow")
        x, y, yw = free_s(60, R2 - INNER - 0.26, 240)
        h3.canvases(B, x, y, Z, yw, n=4, seed=SEED + 61)
    else:
        # the paint scuffed to the dark undercoat where they stand: before the sink, at the stair's head
        dr.worn_boards(m, [(sink, 0.3), (free_s(36, 3.95, 0)[:2], 0.24)], Z + 0.008, "CT_PlasterRed", "CT_Brick", seed=4)
        # clay on small shoes: footprints from the stair up to the kitchen, fading
        dr.footprints(m, [free_s(30, 3.9, 0)[:2], free_s(60, 3.0, 0)[:2], free_s(82, 2.9, 0)[:2]], Z + 0.0125,
                      "CT_PlasterGrey", seed=9, stride=0.36, size=0.19, gauge=0.08)
        # Emiliano's drawings pegged on a string over the dado, his clay whale and his satchel by the sofa
        dx_, dy_ = S(-2.2, TP / 2 + 0.002)
        dr.drawings_line(B, dx_, dy_, Z, Y(0.0, 1.0), 1.5, 2.25, ("kids_0", "kids_1", "kids_3"), seed=3)
        x, y = S(1.25, TP / 2 + 0.42)
        dr.satchel(B, x, y, Z, Y(0.0, 1.0) + 15.0)
        x, y = S(0.0, TP / 2 + 2.0)
        dr.toy_whale(B, x + 0.2, y, Z + 0.42, Y(1.0, 0.3), L=0.3)
        # the rug at the bed's side: the sea (where the whale lives)
        bx, by, byw = free_s(145, 2.45, 0)
        kit.rug(B, bx, by, Z + 0.006, _dir(free_s, 145, 2.45, 55, 2.45), w=0.8, d=1.4, name="rug_7")


def _dir(free_s, phi0, r0, phi1, r1):
    """Local (u, v)-ish facing: the plan direction from one polar point to another, as (fu, fv) for Y()."""
    a, b = free_s(phi0, r0, 0)[:2], free_s(phi1, r1, 0)[:2]
    return hk.yaw_facing(b[0] - a[0], b[1] - a[1])


