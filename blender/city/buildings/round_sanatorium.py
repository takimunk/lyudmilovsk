"""Round sanatorium («Санаторий «Корона»»): Soviet modernist resort ring, an original design.

In the spirit of the round sanatorium buildings of the 1980s Crimean / Black Sea coast: a ring (44 m outer
diameter at the balcony tips, 10 m deep) of 5 storeys of guest rooms, floating over a lower podium (R 18 m) on
cantilevers and slanting concrete struts. The ring is cut into 24 room bays; each bay's outer wall is a long
angled window face turned 40 degrees from the radial, so the outline is a sawtooth "crown"; the triangular notch in
front of every window face is that room's balcony (slab with railing), the short return wall of the neighbouring
bay closes it and is painted blue / yellow / pink in turn. Light concrete + white + colour.

Size 44 x 44 m (plot 60 x 60), height ~22 m. 5 storeys x 24 bays = 120 flats ("<storey>-<nn>", 1-2 beds), each with
a living-room window and a balcony-door window (240 flat windows) + corridor windows towards the courtyard.
Podium: solid blue-tile wall, except the ground hall in the 90 degree sector facing the street: ENTERABLE lobby
with the main entrance (under the first balcony tips), reception counter, benches, a dining area; floor
CT_Floor, walls CT_Interior, ceiling; big windows to the sea side and to the courtyard.
The hydrotherapy wing (_hydro_wing, backlog 49) continues the hall eastwards: three more bays of the same angular width
(-45 .. -6.43 deg): bay 7 the inhalation room, bay 8 the hydro room (mud bath behind a curtain, the Charcot shower and
the nurse's desk, the robe bench), bay 9 the massage room; white tile floors and wall bands, high privacy windows on the
street side, a 1.0 m doorway through the treatment room's east end wall (R 16.45..17.45, at -45 deg), doors in the
partitions, a solid east end wall; the podium's solid sector starts after it (-6.43 deg).
Courtyard (R 12 m): lawn, fountain basin (not reachable); its trees and the grounds outside are tools/public_spaces.py's.
Spots: counter (reception), bench x2, table x3 (dining), the wing's inhalation seats, robe bench, nurse and guest places.
Entrance "main" (2.4 m, double leaf).
Ideas for later: garden door from the hall, roof solarium, a sea-water pool in the courtyard.
Material requests: none.
"""
import math
import random

from citykit import box, prism, ring, Facade, Mesh, wall_with_holes, DOOR_W
import geom
from furn_int2 import Furn
import interior_kit
import _homekit as hk
import dress_kit as dk
import _carekit as ck

INFO = {
    "name_ru": "Санаторий «Корона»", "name_en": "Crown Sanatorium",
    "style": "soviet modernism", "use": "residential",
    "inspired_by": "1980s round resort buildings of the Crimean / Black Sea coast (ring sanatoria on stilts), "
                   "Soviet late-modernist concrete with painted accents; the sawtooth crown of angled balcony "
                   "bays and all proportions are our own",
}

CX, CY = 0.0, 26.0
R_IN, R_P, R_BODY, R_TIP = 12.0, 18.0, 18.6, 22.0
NB = 24
HB = 7.5                    # half bay angle, degrees
DELTA = 0.6                 # the tip leads the bay start by this angle
STH = 3.1                   # storey height
Z0 = 4.5                    # underside of the ring body (top of the podium)
NS = 5
ZT = Z0 + NS * STH          # roof level = 20.0


def pol(R, deg, cx=CX, cy=CY):
    a = math.radians(deg)
    return (cx + R * math.cos(a), cy + R * math.sin(a))


def _orient(pts, want):
    n = geom.cross(geom.sub(pts[1], pts[0]), geom.sub(pts[2], pts[0]))
    if n[0] * want[0] + n[1] * want[1] + n[2] * want[2] < 0:
        return pts[::-1]
    return pts


def hexa(m, mat, v):
    c = tuple(sum(p[i] for p in v) / 8 for i in range(3))
    for q in [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]:
        pts = [v[i] for i in q]
        fc = tuple(sum(p[i] for p in pts) / 4 for i in range(3))
        m.face(mat, _orient(pts, tuple(fc[i] - c[i] for i in range(3))))


def beam(m, mat, a, b, w, zlo, zhi):
    L = math.hypot(b[0] - a[0], b[1] - a[1])
    hx, hy = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    sx, sy = -hy, hx
    ringc = [(-w / 2, zlo), (w / 2, zlo), (w / 2, zhi), (-w / 2, zhi)]
    s0 = [(a[0] + sx * l, a[1] + sy * l, a[2] + vz) for l, vz in ringc]
    s1 = [(b[0] + sx * l, b[1] + sy * l, b[2] + vz) for l, vz in ringc]
    hexa(m, mat, [s0[0], s0[1], s1[1], s1[0], s0[3], s0[2], s1[2], s1[3]])


def inset_poly(poly, d):
    """CCW polygon moved inward by d (mitred)."""
    n = len(poly)
    lines = []
    for i in range(n):
        p, q = poly[i], poly[(i + 1) % n]
        L = math.hypot(q[0] - p[0], q[1] - p[1])
        ux, uy = (q[0] - p[0]) / L, (q[1] - p[1]) / L
        nx, ny = -uy, ux                       # left = inward for CCW
        lines.append(((p[0] + nx * d, p[1] + ny * d), (ux, uy)))
    out = []
    for i in range(n):
        (p1, d1), (p2, d2) = lines[i - 1], lines[i]
        den = d1[0] * d2[1] - d1[1] * d2[0]
        if abs(den) < 1e-9:
            out.append(p2)
            continue
        t = ((p2[0] - p1[0]) * d2[1] - (p2[1] - p1[1]) * d2[0]) / den
        out.append((p1[0] + d1[0] * t, p1[1] + d1[1] * t))
    return out


def tri_orient_up(pts2, z):
    area = sum(pts2[i][0] * pts2[(i + 1) % len(pts2)][1] - pts2[(i + 1) % len(pts2)][0] * pts2[i][1] for i in range(len(pts2)))
    p = pts2 if area > 0 else pts2[::-1]
    return [(x, y, z) for x, y in p]


JIG_XY = (3.55, 10.7)                  # the jigsaw table in the lobby
_ANCH = {}
CEIL = Z0 - 0.01                       # underside of the hall ceiling
PIERS = [-135.0 + 90.0 * i / 7 for i in range(8)]      # angles of the panel joints (solid piers between the windows)
PIERS_W = [-45.0 + 90.0 * i / 7 for i in range(4)]     # the hydrotherapy wing's joints: -45, -32.14, -19.29, -6.43
WING_END = PIERS_W[3]
DOOR_R0, DOOR_R1, DOOR_Z = 16.45, 17.45, 2.2           # the doorway through the radial wall at -45 deg (hall <-> wing)
R_LO, R_HI = 12.3, 17.7                # radial span of a partition (its ends hide inside the walls)


def _yout(th):
    """Kit yaw of a piece at polar angle th that faces the street wall (away from the courtyard centre)."""
    return (th + 90.0) % 360.0


def _yin(th):
    return (th - 90.0) % 360.0


def _ytan(th):
    """Facing along the arc toward growing angle (east)."""
    return (th + 180.0) % 360.0


def _tan(th):
    a = math.radians(th)
    return (-math.sin(a), math.cos(a))


def _at(R, th, s=0.0):
    x, y = pol(R, th)
    tx, ty = _tan(th)
    return (x + s * tx, y + s * ty)


def _dth(s, R):
    """Angle in degrees that spans s metres along the arc of radius R."""
    return math.degrees(s / R)


def _fy(dx, dy):
    return math.degrees(math.atan2(dx, -dy)) % 360.0


def _partition(B, th, gaps=(), t=0.14, lo="CT_TileWhite", hi="CT_Interior", low=1.5, lintel=2.2):
    """A radial partition wall at polar angle th across the hall (R_LO..R_HI), solid (B.m), with doorways
    gaps = [(R0, R1, head_z)]: lower band tile, upper plaster, a lintel over every gap, wooden door casing."""
    p0, p1 = pol(R_LO, th), pol(R_HI, th)
    L = math.dist(p0, p1)
    dx, dy = (p1[0] - p0[0]) / L, (p1[1] - p0[1]) / L
    nx, ny = -dy * t / 2, dx * t / 2

    def rect(a, b, e=0.0):
        ax, ay = p0[0] + dx * a, p0[1] + dy * a
        bx, by = p0[0] + dx * b, p0[1] + dy * b
        k = nx * (1 + e / (t / 2)) if e else nx
        kk = ny * (1 + e / (t / 2)) if e else ny
        return [(ax - k, ay - kk), (bx - k, by - kk), (bx + k, by + kk), (ax + k, ay + kk)]

    cuts = sorted((g[0] - R_LO, g[1] - R_LO, g[2]) for g in gaps)
    pos = 0.0
    segs = []
    for a, b, hz in cuts:
        segs.append((pos, a))
        pos = b
    segs.append((pos, L))
    for a, b in segs:
        if b - a < 0.02:
            continue
        poly = rect(a, b)
        prism(B.m, lo, poly, 0.0, low, top=False, bottom=False)
        prism(B.m, hi, poly, low, CEIL, top=False, bottom=False)
    for a, b, hz in cuts:
        poly = rect(a, b)
        prism(B.m, hi, poly, hz, CEIL, top=False, bottom=False)
        # soffit and casing
        B.m.face("CT_Frame", [(poly[0][0], poly[0][1], hz), (poly[1][0], poly[1][1], hz), (poly[2][0], poly[2][1], hz),
                              (poly[3][0], poly[3][1], hz)][::-1])
        for (u0, u1) in ((a - 0.05, a), (b, b + 0.05)):
            prism(B.detail, "CT_Frame", rect(u0, u1, 0.025), 0.0, hz + 0.05, top=True, bottom=False)
        prism(B.detail, "CT_Frame", rect(a - 0.05, b + 0.05, 0.025), hz, hz + 0.07, top=True, bottom=True)


def _floor_sector(B, mat, th0, th1, r0, r1, z=0.008, n=6):
    """A thin floor covering over an annular sector (detail, no collision)."""
    a = [(pol(r1, th0 + (th1 - th0) * i / n)) for i in range(n + 1)]
    b = [(pol(r0, th0 + (th1 - th0) * i / n)) for i in range(n + 1)][::-1]
    poly = a + b
    B.detail.face(mat, [(x, y, z) for x, y in poly])


def _edge_pt(q, e, u):
    """Point u metres along the e-th wall of the inset hall outline q; returns ((x, y), yaw of a piece facing the room)."""
    n = len(q)
    a, b = q[e], q[(e + 1) % n]
    L = math.dist(a, b)
    dx, dy = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    return (a[0] + dx * u, a[1] + dy * u), _fy(-dy, dx), L


def _thing(B, tid, kind, xy, z, yaw, **props):
    B.thing(tid, kind, (xy[0], xy[1], z), yaw, **props)


def _furnish_hall(B, hall, t):
    """The ground hall (annular sector R 12..18, angles -135..-45, ceiling 4.5), seven bays between the piers:
    bay 0 winter garden, bays 1-2 dining hall, bays 3-4 lobby (entrance in bay 3, reception in bay 4), bay 5 the
    mineral-water pump room, bay 6 the treatment room. Radial partitions stand on the piers."""
    q = inset_poly(hall, t)
    d = B.detail
    kit = interior_kit
    P = PIERS
    th_g0, th_g1 = P[0], P[1]
    th_d0, th_d1 = P[1], P[3]
    th_l0, th_l1 = P[3], P[5]
    th_p0, th_p1 = P[5], P[6]
    th_t0, th_t1 = P[6], P[7]

    # ------------------------------------------------------------------------------------------ partitions
    _partition(B, P[1], gaps=[(14.0, 16.2, 2.55)], lo="CT_Interior")                      # garden | dining: wide archway
    _partition(B, P[5], gaps=[(14.45, 15.55, 2.2)])                                       # lobby | pump room: a door
    _partition(B, P[6], gaps=[(13.0, 14.0, 2.2)], lo="CT_Tile")                           # pump room | treatment room

    # ------------------------------------------------------------------------------------------ floors
    _floor_sector(B, "CT_Stone", th_g0 + 0.5, th_g1 - 0.2, 12.45, 17.45)                  # garden paving
    _floor_sector(B, "CT_TileWhite", th_p0 + 0.7, th_p1 - 0.6, 12.45, 17.45)               # pump room tiles
    _floor_sector(B, "CT_TileWhite", th_t0 + 0.6, th_t1 - 0.9, 12.45, 17.45)               # treatment room tiles
    _floor_sector(B, "CT_Tile", th_p0 + 0.7, th_p1 - 0.6, 14.75, 15.25, z=0.012)           # blue runner strip

    # ============================================================================================ LOBBY
    thc = (th_l0 + th_l1) / 2
    # reception desk on the courtyard side of bay 4; the clerk stands behind it facing the street wall
    th_r = -77.0
    x, y = pol(14.0, th_r)
    r = desk = kit.reception_desk(B, x, y, yaw=_yout(th_r), w=2.4, front="CT_PlasterBlue")
    B.spot("reception", "counter", r["staff"][:2] + (0.0,), _yout(th_r))
    B.thing("reception", "counter", (x, y, 1.1), _yout(th_r), role="receptionist", service="reception",
            shop="sanatorium_kiosk")
    ax, ay = r["on"][0], r["on"][1]
    kit.telephone(B, ax + 0.0, ay + 0.05, r["top"], yaw=_yout(th_r) + 30)
    kit.cup(B, ax + 1.0 * math.cos(math.radians(th_r + 90)) * 0.0 + 0.25, ay + 0.15, r["top"], yaw=40)
    # a free newspaper and a postcard rack on the desk
    nx_, ny_ = _at(14.0, th_r, 0.55)
    kit.newspaper(B, nx_, ny_ - 0.0, 1.1, yaw=_yout(th_r) + 15, cellname=None, seed=3)
    B.thing("lobby_paper", "take", (nx_, ny_, 1.12), _yout(th_r), item="daily_paper")
    kit.table_lamp(B, *_at(14.0, th_r, 0.0), z=0.75, yaw=_yout(th_r))         # care: on the work top (it hung over it at the ledge's height)
    kit.chair(B, *_at(13.1, th_r, 0.0), yaw=_yout(th_r), kind="tube", mat="CT_PlasterRed")
    pt, yw, L = _edge_pt(q, 10, L_of(q, 10) / 2)
    kit.picture(B, pt[0], pt[1], yaw=yw, name="painting_sea_night", w=0.9, zc=4.12)
    # lounge corner on the courtyard side of bay 3: a sofa against the windows, a low table, two armchairs, a rug
    thl = -91.5
    kit.rug(B, *pol(13.7, thl), w=2.7, round=True, seed=2)
    s3 = kit.sofa(B, *pol(12.95, thl), yaw=_yout(thl), seats=2, mat="CT_PlasterBlue")
    B.spot("lounge_3", "seat", s3["seats"][0][:3], s3["seats"][0][3])
    B.thing("lobby_sofa", "seat", s3["seats"][0][:3], s3["seats"][0][3], height=0.45)
    if len(s3["seats"]) > 1:
        B.thing("lobby_sofa_b", "seat", s3["seats"][1][:3], s3["seats"][1][3], height=0.45)
    lx, ly = pol(14.0, thl)
    ct = kit.coffee_table(B, lx, ly, yaw=_yout(thl) + 90, w=0.9, d=0.5)
    kit.newspaper(B, lx - 0.1, ly, ct["top"], yaw=20, seed=5)
    kit.vase(B, lx + 0.15, ly + 0.05, ct["top"], seed=2)
    ths = (thl - _dth(1.2, 14.0), thl + _dth(1.2, 14.0))
    a1 = kit.armchair(B, *pol(14.0, ths[0]), yaw=_ytan(ths[0]), mat="CT_PlasterRed")
    a2 = kit.armchair(B, *pol(14.0, ths[1]), yaw=ths[1], mat="CT_PlasterYellow")
    B.spot("lounge_1", "seat", a1["seats"][0][:3], a1["seats"][0][3])
    B.spot("lounge_2", "seat", a2["seats"][0][:3], a2["seats"][0][3])
    B.thing("lobby_lounge_a", "seat", a1["seats"][0][:3], a1["seats"][0][3], height=0.44)
    B.thing("lobby_lounge_b", "seat", a2["seats"][0][:3], a2["seats"][0][3], height=0.44)
    # (the floor lamp at the sofa's west end became the leap pass's lit standard lamp, _leap)
    # film night: a pull-down screen on a tripod south of the sofa (off the entrance's straight line, the middle path
    # stays free), the film projector on a trolley beside the sofa's east end
    scx, scy = -0.7, 10.6
    scyaw = _fy(-0.35 - scx, 13.0 - scy)
    _film_screen(B, scx, scy, scyaw)
    B.thing("lounge_screen", "board", (scx, scy, 1.5), scyaw, topic="film")
    prx, pry = 1.2, 13.0
    pryaw = _fy(scx - prx, scy - pry)
    _proj_trolley(B, prx, pry, pryaw)
    pj = kit.projector(B, prx, pry, 0.805, pryaw)
    B.thing("lounge_projector", "machine", (prx, pry, 0.95), pryaw, what="projector")
    # benches either side of the entrance
    for sgn, sid, tid in ((-1, "bench_-4", "lobby_bench_w"), (1, "bench_4", "lobby_bench_e")):
        thb = -90.0 + sgn * _dth(2.9, 17.0)
        bx, by = pol(16.95, thb)
        bn = kit.bench(B, bx, by, yaw=_yin(thb), w=1.4, kind="park")
        B.spot(sid, "bench", bn["seats"][0][:3], _yin(thb))
        B.thing(tid, "seat", bn["seats"][0][:3], _yin(thb), height=0.45)
    # a jigsaw table by the cloakroom (the puzzle itself is dressing: dress_when in _dress)
    jt = kit.table(B, JIG_XY[0], JIG_XY[1], yaw=0.0, w=1.1, d=0.8)
    _ANCH["jig_top"] = jt["top"]
    kit.chair(B, JIG_XY[0], JIG_XY[1] + 0.8, yaw=0.0, kind="wood", mat="CT_PlasterRed")
    # east partition (lobby face, normal facing -theta): coat rack, a notice board and a health poster
    for (rr, cls) in ((16.5, "coat"),):
        cx_, cy_ = pol(rr, th_l1)
        tx, ty = _tan(th_l1)
        _ANCH["rack"] = (cx_ - 0.07 * tx - 0.32 * tx, cy_ - 0.07 * ty - 0.32 * ty, th_l1)       # coats by the months: _dress
        cr = kit.coat_rack(B, *_ANCH["rack"][:2], yaw=th_l1, w=1.7, coats=0)
        B.thing("cloakroom", "counter", (cr["pos"][0], cr["pos"][1], 1.2), th_l1, role="receptionist",
                service="cloakroom")
    nbx, nby = _at(13.2, th_l1, -0.075)
    kit.notice_board(B, nbx, nby, yaw=th_l1, w=1.0, zc=1.65, seed=4)
    B.thing("lobby_board", "board", (nbx, nby, 1.65), th_l1, topic="rules")
    px_, py_ = _at(14.0, th_l1, -0.075)
    kit.poster(B, px_ + 0 * 1, py_, yaw=th_l1, name="poster_health", w=0.5, zc=2.2)
    # sign above the entrance and pictures above the lobby windows
    pt, yw, L = _edge_pt(q, 3, 2.05)
    kit.sign_plate(B, pt[0], pt[1], yaw=yw, name="sign_quiet", w=1.1, zc=3.0)
    for e, nm in ((4, "painting_dunes"), (2, "painting_sea_calm")):
        pt, yw, L = _edge_pt(q, e, L_of(q, e) / 2)
        kit.picture(B, pt[0], pt[1], yaw=yw, name=nm, w=0.9, zc=4.12)
    B.thing("lobby_painting", "board", (pt[0], pt[1], 4.1), yw, topic="painting")
    for e in (2, 4):
        pt, yw, L = _edge_pt(q, e, L_of(q, e) / 2)
        kit.radiator(B, pt[0], pt[1], yaw=yw, w=1.3, h=0.42)
    # plants either side of the door
    kit.plant(B, *pol(16.8, -90.0 - _dth(4.35, 16.8)), kind="ficus", pot="CT_PlasterRed", h=1.7, seed=1)

    # ============================================================================================ DINING HALL
    centres = (-117.0, -108.7, -100.2)
    paints = ("CT_PlasterBlue", "CT_PlasterYellow", "CT_PlasterPink")
    for i, thd in enumerate(centres):
        x, y = pol(14.9, thd)
        tb = kit.restaurant_table(B, x, y, yaw=_yout(thd), w=0.95, d=0.95, places=4, seed=i)
        ch = kit.around_table(B, x, y, 0.95, 0.95, yaw=_yout(thd), per_side=(1, 1, 1, 1), kind="wood",
                              mat=paints[i], chair_fn=None)
        B.spot("dining_%d" % i, "table", ch[0]["seats"][0][:3], ch[0]["seats"][0][3])
        B.thing("dining_table_%d" % i, "seat", ch[0]["seats"][0][:3], ch[0]["seats"][0][3],
                height=0.45)
        for k_ in range(1, len(ch)):          # second pass: every chair of the table is a seat facing it
            st = ch[k_]["seats"][0]
            B.thing("dining_%d_%s" % (i, "bcd"[k_ - 1]), "seat", st[:3], st[3], height=0.45)
            B.spot("dining_%d_%s" % (i, "bcd"[k_ - 1]), "table", st[:3], st[3])
        ck.abazhur(B, x, y, CEIL, drop=2.25, mat=("CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterRed")[i], r=0.4,
                   light=(i != 2), lumens=(620 if i == 1 else 420), colour="#FFC28A", radius=(6.5 if i == 1 else 5.0))   # leap: silk shades, warm pools
    # serving pass-through: a buffet on the street wall next to the garden archway, menu board and cloth
    thb = -118.8
    bx, by = pol(17.0, thb)
    bf = kit.shop_counter(B, bx, by, yaw=_yin(thb), w=1.8, d=0.55, front="CT_PlasterYellow")
    kit.samovar(B, bx - 0.4 * math.cos(math.radians(thb + 90)), by, bf["top"], yaw=_yin(thb))
    kit.plates(B, *_at(17.0, thb, 0.35), z=bf["top"], yaw=thb, n=4)
    B.thing("dining_buffet", "counter", (bx, by, 1.05), _yin(thb), role="receptionist", service="bar")
    _ANCH["buffet"] = (thb, bf["top"])
    # partition between garden and dining (dining face, faces +theta): the menu and a still life
    wx, wy = _at(16.95, th_d0, 0.075)
    kit.menu_board(B, wx, wy, yaw=_ytan(th_d0), name="menu_0", w=0.62, zc=1.7)
    B.thing("dining_menu", "board", (wx, wy, 1.7), _ytan(th_d0), topic="prices")
    wx, wy = _at(13.1, th_d0, 0.075)
    kit.picture(B, wx, wy, yaw=_ytan(th_d0), name="painting_still_life", w=0.7, zc=1.75)
    for e, nm in ((1, "painting_lighthouse"), (2, "map_coast")):
        pt, yw, L = _edge_pt(q, e, L_of(q, e) / 2)
        (kit.picture if e == 1 else kit.poster)(B, pt[0], pt[1], yaw=yw, name=nm, w=0.9, zc=4.12)
    # curtains on the courtyard windows and radiators below
    for j, pn in enumerate((5, 4)):
        e = 8 + (6 - pn)
        pt, yw, L = _edge_pt(q, e, L_of(q, e) / 2)
        kit.curtains(B, pt[0], pt[1], yaw=yw, w=1.6, h=3.0, mat=("CT_PlasterRed", "CT_PlasterBlue")[j])
    for pn in (1, 2):
        pt, yw, L = _edge_pt(q, 8 + (6 - pn), L_of(q, 8 + (6 - pn)) / 2)
        kit.radiator(B, pt[0], pt[1], yaw=yw, w=1.3, h=0.42)
    # planters along the courtyard windows
    for thp in (-118.6, -112.8, -97.0):         # leap: -120.2 -> -118.6 (the sideboard), -98 -> -97 (the standard lamp)     # -104.6: the library trolley now stands there
        kit.plant(B, *pol(13.2, thp), kind=("fern", "ficus")[int(thp) % 2], pot="CT_TileWhite", h=1.1, seed=int(thp))
    # a dado of floor border
    _floor_sector(B, "CT_ConcreteDark", th_d0 + 0.4, th_d1 - 0.2, 12.45, 12.7, z=0.01)

    # ============================================================================================ WINTER GARDEN
    g = (th_g0 + th_g1) / 2
    # piano against the solid west end wall (radial wall, face 0.4 m off the radial line)
    t0 = _tan(th_g0)
    pxy = (pol(15.0, th_g0)[0] + t0[0] * 0.75, pol(15.0, th_g0)[1] + t0[1] * 0.75)
    pn = kit.piano(B, pxy[0], pxy[1], yaw=_ytan(th_g0))
    B.thing("piano", "play", (pxy[0], pxy[1], 1.0), _ytan(th_g0), what="piano")
    stx, sty = pxy[0] + t0[0] * 0.8, pxy[1] + t0[1] * 0.8
    kit.stool(B, stx, sty, yaw=th_g0, mat="CT_PlasterRed", h=0.5)
    B.spot("piano", "seat", (stx, sty, 0.0), th_g0)
    kit.rug(B, *_at(15.3, g, 0.2), w=2.0, d=2.6, yaw=_yout(g), seed=3)
    gb = kit.table_round(B, *_at(15.3, g, 0.2), r=0.35, h=0.5)
    kit.teapot(B, *_at(15.3, g, 0.2), z=gb["top"], yaw=10)
    kit.cup(B, *_at(15.3, g, 0.45), z=gb["top"])
    kit.cup(B, *_at(15.3, g, -0.05), z=gb["top"], yaw=90)
    c1 = kit.armchair(B, *_at(14.35, g, 0.25), yaw=_yout(g), mat="CT_PlasterGreen")      # faces the street wall
    c2 = kit.armchair(B, *_at(16.3, g, 0.15), yaw=_yin(g), mat="CT_PlasterGreen")       # faces the courtyard
    B.thing("garden_chair_a", "seat", c1["seats"][0][:3], c1["seats"][0][3], height=0.44)
    B.thing("garden_chair_b", "seat", c2["seats"][0][:3], c2["seats"][0][3], height=0.44)
    gbn = kit.bench(B, *_at(17.0, g, 0.6), yaw=_yin(g), w=1.5, kind="park")
    B.thing("garden_bench", "seat", gbn["seats"][0][:3], _yin(g), height=0.45)
    # the plants: palms in the corners, ficus and monstera, ferns on the sill, cacti by the arch
    plan = [("palm", 12.9, th_g0 + 4.0, 2.5, "CT_PlasterRed"), ("palm", 17.0, th_g0 + 3.4, 2.6, "CT_PlasterGreen"),
            ("palm", 17.1, th_g1 - 3.8, 2.4, "CT_PlasterYellow"), ("palm", 12.95, th_g1 - 4.8, 2.3, "CT_PlasterBlue"),   # QA: leaves went through the walls
            ("ficus", 13.4, th_g0 + 2.7, 2.0, "CT_TileWhite"), ("ficus", 16.3, th_g0 + 3.2, 1.9, "CT_PlasterRed"),
            ("monstera", 12.9, g + 0.2, 1.4, "CT_PlasterGreen"), ("monstera", 17.1, g - 0.4, 1.5, "CT_TileWhite"),
            ("fern", 13.0, g + 2.6, 0.9, "CT_PlasterYellow"), ("fern", 13.0, g - 2.6, 0.9, "CT_PlasterBlue"),
            ("fern", 17.2, g + 2.2, 0.9, "CT_PlasterRed"), ("cactus", 13.8, th_g1 - 1.1, 0.7, "CT_PlasterPink"),
            ("cactus", 16.3, th_g1 - 1.0, 0.7, "CT_PlasterYellow"), ("ficus", 12.9, g - 1.2, 1.7, "CT_PlasterPink"),
            ("fern", 15.2, g + 2.9, 0.9, "CT_TileWhite")]
    for k, (kind, R, th_, h, pot) in enumerate(plan):
        R = min(max(R, 13.45 if kind in ("palm", "ficus", "monstera") else 13.2), 16.45 if kind == "palm" else 16.7)   # care: leaves off the walls
        kit.plant(B, *pol(R, th_), kind=kind, pot=pot, h=h, seed=k)
    B.thing("garden_plants", "board", (*pol(15.0, g + 1.0), 1.4), _yout(g), topic="garden")
    for R, nm, w_, zc_ in ((15.0, "painting_pines", 0.8, 2.3), (13.0, "poster_sun_1", 0.55, 1.7)):
        ex, ey = pol(R, th_g0)
        fn = kit.picture if nm.startswith("painting") else kit.poster
        fn(B, ex + t0[0] * 0.4, ey + t0[1] * 0.4, yaw=_ytan(th_g0), name=nm, w=w_, zc=zc_)

    # ============================================================================================ PUMP ROOM
    pc = (th_p0 + th_p1) / 2 + 0.3
    px_, py_ = pol(15.45, pc)
    bc_ = kit.bar_counter(B, px_, py_, yaw=_yin(pc), w=2.3, d=0.6, taps=3, front="CT_PlasterBlue", top="CT_Steel")
    for k in range(5):
        kit.glass(B, *_at(15.45, pc, -0.9 + 0.45 * k), z=bc_["top"], yaw=0)
    kit.bottles(B, *_at(15.5, pc, 0.75), z=bc_["top"], n=3, seed=7)
    B.thing("pump_room", "machine", (px_, py_, 1.1), _yin(pc), what="pump_room")
    B.spot("pump_attendant", "work", (*_at(16.55, pc, 0.0), 0.0), _yin(pc))
    # drinkers' benches along the courtyard windows, a round table and the wall gear
    pb = kit.bench(B, *_at(12.95, pc, -0.2), yaw=_yout(pc), w=1.6, kind="park")
    B.thing("pump_bench", "seat", pb["seats"][0][:3], _yout(pc), height=0.45)
    tr = kit.table_round(B, *_at(14.2, pc, 0.75), r=0.4, h=0.78)
    _ANCH["pump"] = (pc, tr["top"])
    kit.cup(B, *_at(14.2, pc, 0.75), z=tr["top"])
    kit.teapot(B, *_at(14.25, pc, 0.62), z=tr["top"], yaw=20)
    for sg in (-1, 1):
        kit.stool(B, *_at(14.2, pc, 0.75 + sg * 0.62), mat="CT_PlasterBlue", h=0.45)
    kit.rug(B, *_at(14.7, pc, -0.3), w=1.0, d=2.8, yaw=_yin(pc) + 90, seed=6)
    # west partition (pump room face, faces +theta): the price list and schedule
    wx, wy = _at(13.85, th_p0, 0.075)
    kit.menu_board(B, wx, wy, yaw=_ytan(th_p0), name="price_0", w=0.5, zc=1.6)
    B.thing("pump_prices", "board", (wx, wy, 1.6), _ytan(th_p0), topic="prices")
    wx, wy = _at(16.4, th_p0, 0.075)
    kit.poster(B, wx, wy, yaw=_ytan(th_p0), name="chart_calendar", w=0.6, zc=1.7)
    B.thing("pump_schedule", "board", (wx, wy, 1.7), _ytan(th_p0), topic="timetable")
    # east partition (pump face, faces -theta): a tile mosaic panel, a clock
    wx, wy = _at(16.4, th_p1, -0.075)
    kit.mosaic_panel(B, wx, wy, yaw=th_p1, name="tile", w=1.1, h=1.1, zc=1.6, seed=3)
    wx, wy = _at(12.95, th_p1, -0.075)
    kit.poster(B, wx, wy, yaw=th_p1, name="poster_health", w=0.5, zc=1.8)
    wx, wy = _at(14.7, th_p1, -0.075)
    kit.wall_clock(B, wx, wy, yaw=th_p1, zc=2.5)
    for e, nm in ((5, "painting_sea_storm"), (6, "map_town")):
        pt, yw, L = _edge_pt(q, e, L_of(q, e) / 2)
        (kit.picture if e == 5 else kit.poster)(B, pt[0], pt[1], yaw=yw, name=nm, w=0.9, zc=4.12)
    kit.plant(B, *pol(17.15, pc + 0.4), kind="cactus", pot="CT_TileWhite", h=1.0, seed=11)      # QA: the palm leaves cut the back bar
    kit.plant(B, *pol(12.9, pc + 3.3), kind="fern", pot="CT_PlasterGreen", h=0.9, seed=12)
    kit.pendant(B, *pol(14.8, pc - 1.5), CEIL, drop=1.1, kind="opal", light=True, lumens=900, radius=7)

    # ============================================================================================ TREATMENT ROOM
    tc = (th_t0 + th_t1) / 2 - 0.2
    # couches lie along the radial direction, heads to the street wall, behind a folding screen
    for k, (s, who) in enumerate(((0.85, "a"), (-0.85, "b"))):
        cx_, cy_ = _at(15.2, tc, s)
        kit.medical_couch(B, cx_, cy_, yaw=tc)
        B.thing("couch_" + who, "bed", (cx_, cy_, 0.7), tc, height=0.7, rest="nap")
    kit.screen_divider(B, *_at(15.6, tc, 0.0), yaw=tc, mat="fabric_2")
    # the instrument table, scales, glass cabinet and a sink along the courtyard wall
    tb = kit.lab_bench(B, *_at(13.1, tc, 0.42), yaw=_yout(tc), w=1.4, d=0.6, seed=2)      # care: its east half was in the end wall
    sc = kit.scales(B, *_at(13.1, tc, -0.7), yaw=_yout(tc))
    B.thing("treat_scales", "machine", (sc["pos"][0], sc["pos"][1], 1.1), _yout(tc), what="scales")
    dc = kit.display_case(B, *_at(16.9, tc, -1.15), yaw=_yin(tc), w=0.9, d=0.45, goods="pharmacy", seed=3)
    B.thing("treat_cabinet", "shelf", (dc["pos"][0], dc["pos"][1], 1.0), _yin(tc), topic="medicine")
    # east end wall (solid, face 0.4 m off the radial line, room on the -theta side)
    t1 = _tan(th_t1)
    for R, nm, w_ in ((14.2, "chart_anatomy", 0.8), (16.1, "chart_eye", 0.55)):
        ex, ey = pol(R, th_t1)
        kit.poster(B, ex - t1[0] * 0.4, ey - t1[1] * 0.4, yaw=th_t1, name=nm, w=w_, zc=1.7)
    B.thing("treat_chart", "board", (*[v - 0.4 * tt for v, tt in zip(pol(14.2, th_t1), t1)], 1.7), th_t1, topic="health")
    wb = kit.wall_bars(B, *[v - 0.4 * tt for v, tt in zip(pol(15.5, th_t1), t1)], yaw=th_t1, w=0.9, h=2.4)
    B.thing("treat_wall_bars", "sport", (*[v - 0.4 * tt for v, tt in zip(pol(15.5, th_t1), t1)], 1.2), th_t1,
            what="wall_bars")
    # west face of the P6 partition (treatment side, faces +theta): eye chart and a mirror
    wx, wy = _at(15.8, th_t0, 0.075)
    kit.eye_chart(B, wx, wy, yaw=_ytan(th_t0), zc=1.6)
    wx, wy = _at(17.0, th_t0, 0.075)
    kit.mirror(B, wx, wy, yaw=_ytan(th_t0), zc=1.5, w=0.5, h=0.9)
    kit.pendant(B, *pol(15.2, tc), CEIL, drop=1.2, kind="cone", light=True, lumens=900, radius=7)
    # (the ficus that stood at the east end wall's street corner moved into the wing's massage room: the doorway is there)

    # ------------------------------------------------------------------------------------------ lobby/dining light
    kit.pendant(B, *pol(15.0, -92.0), CEIL, drop=1.2, kind="opal", light=True, lumens=900, radius=8)
    kit.pendant(B, *pol(15.0, -80.0), CEIL, drop=1.2, kind="opal", light=True, lumens=900, radius=8)
    kit.pendant(B, *pol(15.0, -110.0), CEIL, drop=1.2, kind="opal", light=True, lumens=900, radius=8)
    kit.pendant(B, *pol(15.0, -128.0), CEIL, drop=1.4, kind="opal", light=True, lumens=900, radius=8)
    for tl in (-100.2, -117.0):
        pass

    # ------------------------------------------------------------------------------------------ skirting, doormat
    f = Furn(B)
    nh = len(q)
    for i in range(nh):
        a, b = q[i], q[(i + 1) % nh]
        if i == 3:
            mx, my = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
            ux, uy = (b[0] - a[0]), (b[1] - a[1])
            L = math.hypot(ux, uy)
            ux, uy = ux / L, uy / L
            f.skirting([a, (mx - ux * 1.3, my - uy * 1.3)], h=0.13)
            f.skirting([(mx + ux * 1.3, my + uy * 1.3), b], h=0.13)
        else:
            f.skirting([a, b], h=0.13)
    box(d, "CT_PlasterGrey", -1.0, 1.0, 8.5, 9.5, 0.0, 0.014, faces="Z")
    _depth(B, q, desk, th_r, dc)
    _depth2(B, q, desk, th_r, dc)
    _depth3(B, q)
    msg = kit.check(B)
    for m_ in msg:
        print("KIT:", m_)


# ====================================================================================================== second pass
def _guest_book(B, x, y, z, yaw):
    """[prop] An open visitors' book with a pen, lying on the desk."""
    p = interior_kit._P(B, x, y, z, yaw, "guest_book")
    p.kind = "prop"
    p.box("CT_PlasterRed", -0.19, 0.19, -0.14, 0.14, 0.0, 0.022)
    p.box("CT_Paper", -0.175, -0.004, -0.125, 0.125, 0.022, 0.036)
    p.box("CT_Paper", 0.004, 0.175, -0.125, 0.125, 0.022, 0.034)
    p.rod("CT_Steel", (0.24, -0.06, 0.012), (0.3, 0.1, 0.012), 0.012, 6)
    return p.done(top=0.036)


def _trolley(B, x, y, yaw):
    """A three-shelf library trolley on four small wheels with a push handle; books on two shelves."""
    p = interior_kit._P(B, x, y, 0.0, yaw, "book_trolley")
    W, D = 0.8, 0.4
    for sx in (-W / 2 + 0.03, W / 2 - 0.03):
        for sy in (-D / 2 + 0.03, D / 2 - 0.03):
            p.rod("CT_Wood", (sx, sy, 0.07), (sx, sy, 0.86), 0.035, 4)
            p.cyl("CT_Rubber", sx, sy, 0.0, 0.07, 0.04, 6)
    for zz in (0.16, 0.48, 0.80):
        p.box("CT_WoodLight", -W / 2, W / 2, -D / 2, D / 2, zz, zz + 0.025)
    for zz in (0.185, 0.505):                           # low rails so the books do not slide off
        p.box("CT_Wood", -W / 2, W / 2, -D / 2, -D / 2 + 0.015, zz, zz + 0.07)
    p.rod("CT_Steel", (-W / 2 + 0.03, D / 2 - 0.03, 0.86), (-W / 2 + 0.03, D / 2 + 0.12, 0.95), 0.025, 6)
    p.rod("CT_Steel", (W / 2 - 0.03, D / 2 - 0.03, 0.86), (W / 2 - 0.03, D / 2 + 0.12, 0.95), 0.025, 6)
    p.rod("CT_Steel", (-W / 2 + 0.03, D / 2 + 0.12, 0.95), (W / 2 - 0.03, D / 2 + 0.12, 0.95), 0.03, 6)
    p.core(-W / 2 + 0.03, W / 2 - 0.03, -D / 2 + 0.03, D / 2 - 0.03, 0.482, 0.495)
    r = p.done(solid=True, top=0.825)
    for k, (zz, u) in enumerate(((0.185, -0.22), (0.185, 0.14), (0.505, -0.12), (0.505, 0.24))):
        wx, wy, _ = p.w(u, 0.0, 0.0)
        interior_kit.books_stack(B, wx, wy, zz + 0.0, yaw=yaw + 90 * (k % 2), n=3 + k % 2, seed=40 + k)
    return r


def _oxygen_unit(B, x, y, z, yaw):
    """[prop] A white oxygen cylinder with a brass valve, a rubber hose and a glass whisk jar, for the cocktail bar."""
    p = interior_kit._P(B, x, y, z, yaw, "oxygen_unit")
    p.kind = "prop"
    p.cyl("CT_SteelWhite", -0.25, 0.0, 0.0, 0.5, 0.075, 8, top=False)
    p.lathe("CT_SteelWhite", -0.25, 0.0, [(0.075, 0.5), (0.055, 0.56), (0.02, 0.6)], 8)
    p.cyl("CT_Brass", -0.25, 0.0, 0.6, 0.64, 0.025, 6)
    p.rod("CT_Rubber", (-0.25, 0.0, 0.62), (-0.1, -0.12, 0.42), 0.018, 5)
    p.rod("CT_Rubber", (-0.1, -0.12, 0.42), (0.1, -0.1, 0.2), 0.018, 5)
    p.cyl("CT_Glass", 0.1, -0.1, 0.0, 0.2, 0.065, 8, r1=0.075)
    p.cyl("CT_PlasterPink", 0.1, -0.1, 0.0, 0.1, 0.06, 8)
    p.cyl("CT_TileWhite", 0.1, -0.1, 0.1, 0.19, 0.063, 8)
    return p.done(top=0.64)


def _quartz_lamp(B, x, y, z, yaw):
    """[prop] A tabletop quartz lamp (a blue-white tube in a round reflector on a stand) and a pair of goggles."""
    p = interior_kit._P(B, x, y, z, yaw, "quartz_lamp")
    p.kind = "prop"
    p.cyl("CT_Steel", 0.0, 0.0, 0.0, 0.03, 0.12, 8)
    p.rod("CT_Steel", (0.0, 0.0, 0.03), (0.0, 0.0, 0.34), 0.03, 6)
    p.cyl("CT_SteelWhite", 0.0, -0.1, 0.30, 0.42, 0.2, 10, r1=0.13, top=False)
    p.cyl("CT_Glass", 0.0, -0.1, 0.32, 0.33, 0.12, 10)
    p.rod("CT_Neon", (-0.1, -0.2, 0.36), (0.1, -0.2, 0.36), 0.03, 6)
    p.box("CT_Rubber", 0.2, 0.3, -0.05, 0.02, 0.0, 0.012)
    p.cyl("CT_Glass", 0.225, -0.015, 0.012, 0.02, 0.025, 6)
    p.cyl("CT_Glass", 0.275, -0.015, 0.012, 0.02, 0.025, 6)
    return p.done(top=0.0)


def _depth(B, q, desk, th_r, dc):
    """The second, deeper pass: regime board, guest book, weekly menu, oxygen bar, chess corner, library trolley,
    plant labels, quartz lamp and check-up, the night radio of the paid couch, courtyard window, pump-room clock,
    the lobby's evening floor."""
    kit = interior_kit
    P = PIERS
    th_g1, th_p0, th_p1 = P[1], P[5], P[6]
    th_t0, th_t1 = P[6], P[7]
    tc = (th_t0 + th_t1) / 2 - 0.2
    pc = (th_p0 + th_p1) / 2 + 0.3

    # ---------------------------------------------------------------- lobby: the regime board by the door, the book
    pt, yw, L = _edge_pt(q, 3, L_of(q, 3) - 0.42)
    kit.notice_board(B, pt[0], pt[1], yaw=yw, w=0.55, zc=1.55, seed=8)
    B.thing("regime_board", "board", (pt[0], pt[1], 1.55), yw, topic="regime")
    pt, yw, L = _edge_pt(q, 3, 0.5)
    kit.wall_clock(B, pt[0], pt[1], yaw=yw, zc=2.55)
    gx, gy = _at(14.0, th_r, -0.78)
    _guest_book(B, gx, gy, desk["top"], yaw=_yout(th_r) - 12)
    B.thing("guest_book", "board", (gx, gy, desk["top"] + 0.1), _yout(th_r), topic="guestbook")
    # evening floor: a patch of parquet by the door, the gramophone's corner
    thd = -84.2
    kit.parquet(B, *pol(15.6, thd), yaw=_yout(thd), w=2.3, d=1.5)
    B.thing("lobby_dance", "machine", (*pol(15.6, thd), 0.6), _yout(thd), what="dance")
    B.spot("dance_floor", "stand", (*pol(15.6, thd), 0.0), _yout(thd))

    # ---------------------------------------------------------------- dining hall
    thm = -114.4
    mx, my = pol(16.85, thm)
    kit.sandwich_board(B, mx, my, yaw=_yin(thm), w=0.55, name="menu")
    B.thing("menu_week", "board", (mx, my, 0.75), _yin(thm), topic="menu")
    # the oxygen cocktail bar on the courtyard windows
    tho = -108.6
    ox, oy = pol(12.95, tho)
    ob = kit.bar_counter(B, *pol(13.05, tho), yaw=_yout(tho), w=1.0, d=0.5, taps=0, front="CT_PlasterPink", top="CT_Steel")   # care: off the window wall
    _oxygen_unit(B, *_at(12.95, tho, -0.3), z=ob["top"], yaw=_yout(tho))
    for k in range(3):
        kit.glass(B, *_at(13.1, tho, 0.15 + 0.17 * k), z=ob["top"], yaw=0)
    B.thing("oxygen_bar", "machine", (ox, oy, ob["top"] + 0.15), _yout(tho), what="oxygen_bar")
    B.spot("oxygen_bar", "stand", (*pol(13.75, tho), 0.0), _yin(tho))
    kit.pendant(B, *pol(13.1, tho), CEIL, drop=1.5, kind="cone", light=True, lumens=700, radius=5)
    # the holidaymakers' chess corner on the street wall
    thc = -110.2
    cx_, cy_ = pol(16.75, thc)
    kit.chess_table(B, cx_, cy_, yaw=_ytan(thc), seed=5)
    B.thing("chess_corner", "play", (cx_, cy_, 0.8), _ytan(thc), what="chess")
    for sg, nm, yy in ((-1, "chess_1", _ytan(thc)), (1, "chess_2", thc)):
        sx_, sy_ = _at(16.75, thc, sg * 0.66)
        kit.chair(B, sx_, sy_, yaw=yy, kind="wood", mat="CT_PlasterRed" if sg < 0 else "CT_PlasterBlue")
        B.spot(nm, "seat", (sx_, sy_, 0.45), yy)
    # the library trolley where the fourth dining plant used to stand (courtyard window)
    thr = -103.6
    tx_, ty_ = pol(12.9, thr)
    _trolley(B, tx_, ty_, _yout(thr))
    B.thing("book_trolley", "shelf", (tx_, ty_, 0.85), _yout(thr), topic="trolley")
    B.spot("trolley", "stand", (*pol(13.7, thr), 0.0), _yin(thr))

    # ---------------------------------------------------------------- winter garden: plant labels, a reading chair
    g = (PIERS[0] + PIERS[1]) / 2
    lx, ly = pol(13.55, g + 0.7)
    p = kit._P(B, lx, ly, 0.0, _yout(g), "plant_tag")
    p.kind = "prop"
    p.rod("CT_Wood", (0.0, 0.0, 0.0), (0.0, 0.0, 0.42), 0.02, 4)
    p.box("CT_Paper", -0.09, 0.09, -0.03, -0.012, 0.3, 0.42)
    p.done(top=0.42)
    B.thing("garden_labels", "board", (lx, ly, 0.5), _yout(g), topic="labels")

    # ---------------------------------------------------------------- pump room: the clock that stopped
    wx, wy = _at(14.7, th_p1, -0.075)
    B.thing("pump_clock", "board", (wx, wy, 2.5), th_p1, topic="clock")

    # ---------------------------------------------------------------- treatment room: check-up, quartz, the night corner
    bx_, by_ = _at(13.1, tc, 0.4)
    B.thing("treat_checkup", "machine", (bx_, by_, 1.0), _yout(tc), what="checkup")
    B.spot("doctor", "work", (*_at(14.1, tc, 0.9), 0.0), _yout(tc))
    qx, qy = _at(13.1, tc, 0.85)
    _quartz_lamp(B, qx, qy, 0.9, yaw=_yout(tc))
    B.thing("treat_quartz", "machine", (qx, qy, 1.15), _yout(tc), what="quartz")
    vx, vy = _at(12.55, tc, -0.05)
    B.thing("treat_window", "board", (vx, vy, 1.5), _yout(tc), topic="view")
    # the patient's stool in front of the check-up table and the quartz lamp (the hero sits for both)
    sx_, sy_ = bx_ + 0.3, by_ - 0.63
    kit.stool(B, sx_, sy_, 0.0, 205.0, h=0.42)
    B.thing("treat_stool", "seat", (sx_, sy_, 0.42), 205.0, height=0.42)
    # the paid couch is a guest bed: blanket, pillow, the bedside radio and a night lamp on the cabinet
    cbx, cby = _at(15.2, tc, -0.85)
    p = kit._P(B, cbx, cby, 0.7, tc, "couch_bedding")
    p.kind = "prop"
    p.cushion("CT_PlasterBlue", -0.86, -0.04, -0.28, 0.28, 0.0, 0.1, 0.02)
    p.cushion("CT_TileWhite", 0.26, 0.56, -0.2, 0.2, 0.0, 0.1, 0.02)
    p.box("CT_PlasterYellow", -0.12, -0.05, -0.285, 0.285, 0.0, 0.103, f="xXyYZ")
    p.done(top=0.8)
    rx, ry = _at(16.9, tc, -1.53)
    kit.radio(B, rx, ry, dc["top"], yaw=_yin(tc))
    B.thing("night_radio", "machine", (rx, ry, dc["top"] + 0.15), (_yin(tc) + 270.0) % 360.0, what="night_radio")   # QA: stand on the free floor beside the cabinet
    kit.table_lamp(B, *_at(16.9, tc, -0.9), z=dc["top"], yaw=0, light=True)
    hk.photo_frame(B, "guest_photo", *_at(16.9, tc, -1.29), _yin(tc), top=dc["top"], side=0.0)
    hk.note_left(B, "guest_note", *_at(14.6, tc, -0.85), 0.8, yaw=tc)


# ====================================================================================================== third pass
def _wall_switch(B, x, y, yaw, zc=1.3):
    """[wall] A white plate with a small steel toggle on a wall face (x, y on the wall)."""
    p = interior_kit._P(B, x, y, 0.0, yaw, "wall_switch")
    p.kind = "wall"
    p.box("CT_TileWhite", -0.04, 0.04, -0.014, 0.0, zc - 0.05, zc + 0.05)
    p.box("CT_Steel", -0.008, 0.008, -0.026, -0.014, zc - 0.014, zc + 0.014)
    return p.done()


def _slippers(B, x, y, z, yaw):
    """[prop] A pair of felt slippers side by side, toes toward the front."""
    p = interior_kit._P(B, x, y, z, yaw, "slippers")
    p.kind = "prop"
    for sx in (-0.07, 0.07):
        p.cushion("CT_PlasterRed", sx - 0.045, sx + 0.045, -0.13, 0.12, 0.0, 0.045, 0.012)
        p.box("CT_Rubber", sx - 0.043, sx + 0.043, -0.12, 0.11, -0.004, 0.006)
    return p.done(top=0.045)


def _carafe(B, x, y, z, yaw):
    """[prop] A water carafe with a glass upside down on its neck, and a folded card."""
    p = interior_kit._P(B, x, y, z, yaw, "carafe")
    p.kind = "prop"
    p.lathe("CT_Glass", 0.0, 0.0, [(0.045, 0.0), (0.05, 0.08), (0.022, 0.17), (0.02, 0.21)], 8, top=False)
    p.lathe("CT_Glass", 0.0, 0.0, [(0.03, 0.21), (0.036, 0.255)], 8, top=True)
    p.box("CT_Paper", 0.07, 0.15, -0.03, 0.03, 0.0, 0.004)
    return p.done(top=0.255)


def _dominoes(B, x, y, z, yaw):
    """[prop] A loose game of dominoes: a shuffled row of white tiles and a face-down pile."""
    p = interior_kit._P(B, x, y, z, yaw, "dominoes")
    p.kind = "prop"
    for k in range(5):
        u = -0.1 + 0.052 * k
        v = 0.0 + 0.012 * (k % 2)
        p.box("CT_TileWhite", u - 0.02, u + 0.02, v - 0.04, v + 0.04, 0.0, 0.01)
        p.box("CT_Rubber", u - 0.02, u + 0.02, v - 0.002, v + 0.002, 0.01, 0.0115)
    for k in range(3):
        p.box("CT_PlasterBlue", 0.1 - 0.01 * k, 0.14 - 0.01 * k, -0.2 + 0.07 * k, -0.12 + 0.07 * k, 0.0, 0.01)
    return p.done(top=0.012)


def _letter(B, x, y, z, yaw):
    """[prop] An envelope without a stamp and a folded sheet next to it."""
    p = interior_kit._P(B, x, y, z, yaw, "letter")
    p.kind = "prop"
    p.box("CT_Paper", -0.11, 0.11, -0.07, 0.07, 0.0, 0.004)
    p.box("CT_PlasterBlue", -0.1, -0.06, -0.06, -0.02, 0.004, 0.0055)
    p.box("CT_TileWhite", 0.0, 0.1, 0.09, 0.19, 0.0, 0.003)
    return p.done(top=0.006)


def _clipboard(B, x, y, z, yaw):
    """[prop] A treatment card on a wooden clipboard with a pencil on a string, lying on the bench."""
    p = interior_kit._P(B, x, y, z, yaw, "clipboard")
    p.kind = "prop"
    p.box("CT_Wood", -0.12, 0.12, -0.16, 0.16, 0.0, 0.012)
    p.box("CT_Paper", -0.105, 0.105, -0.14, 0.12, 0.012, 0.016)
    p.box("CT_Steel", -0.04, 0.04, 0.12, 0.15, 0.012, 0.02)
    p.rod("CT_Wood", (0.16, -0.1, 0.004), (0.16, 0.08, 0.004), 0.01, 4)
    return p.done(top=0.02)


def _brochures(B, x, y, z, yaw):
    """[prop] A small wooden tray with three standing leaflets, on the end of the reception desk."""
    p = interior_kit._P(B, x, y, z, yaw, "brochures")
    p.kind = "prop"
    p.box("CT_Wood", -0.2, 0.2, -0.1, 0.1, 0.0, 0.012)
    p.box("CT_Wood", -0.2, 0.2, 0.09, 0.1, 0.012, 0.06)
    for k, m in enumerate(("CT_PlasterBlue", "CT_PlasterYellow", "CT_Paper")):
        u = -0.12 + 0.12 * k
        p.box(m, u - 0.045, u + 0.045, 0.05 - 0.02 * k, 0.065 - 0.02 * k, 0.012, 0.2)
    return p.done(top=0.2)


def _bell(B, x, y, z, yaw):
    """[prop] A brass desk bell on a wooden base."""
    p = interior_kit._P(B, x, y, z, yaw, "desk_bell")
    p.kind = "prop"
    p.cyl("CT_Wood", 0.0, 0.0, 0.0, 0.012, 0.055, 8)
    p.lathe("CT_Brass", 0.0, 0.0, [(0.05, 0.012), (0.045, 0.03), (0.022, 0.05), (0.004, 0.056)], 8, top=True)
    p.cyl("CT_Brass", 0.0, 0.0, 0.056, 0.066, 0.008, 6)
    return p.done(top=0.066)


def _depth2(B, q, desk, th_r, dc):
    """The third pass: the guest corner at the paid couch (rug, slippers, carafe, a lamp with a switch), room switches
    and clocks, the games (checkers at the pump room, dominoes on the lounge table), the morning exercise on the
    parquet, the leaflet rack, the forgotten letter, the treatment card and the doctor's desk, the night bell, the
    garden window and a reading lamp."""
    kit = interior_kit
    P = PIERS
    th_d0, th_p0, th_p1 = P[1], P[5], P[6]
    th_g0, th_g1 = P[0], P[1]
    th_t0, th_t1 = P[6], P[7]
    tc = (th_t0 + th_t1) / 2 - 0.2
    pc = (th_p0 + th_p1) / 2 + 0.3
    g = (th_g0 + th_g1) / 2
    thl = -91.5
    thd = -84.2

    # ---------------------------------------------------------------- the guest corner behind the screen
    kit.rug(B, *_at(13.95, tc, -0.85), z=0.012, w=0.7, d=0.6, yaw=_yout(tc), seed=9)
    _slippers(B, *_at(13.9, tc, -0.93), z=0.012, yaw=_yout(tc) + 12)
    _carafe(B, *_at(16.9, tc, -1.16), z=dc["top"], yaw=_yin(tc))
    sx_, sy_ = _at(16.9, tc, -0.78)
    B.thing("couch_lamp", "machine", (sx_, sy_, dc["top"] + 0.22), _yin(tc), what="switch", switch=1.5)

    # ---------------------------------------------------------------- switches and clocks by the doors
    pt, yw, L = _edge_pt(q, 3, 0.5)
    _wall_switch(B, pt[0], pt[1], yw, 1.3)
    B.thing("lobby_switch", "machine", (pt[0], pt[1], 1.3), yw, what="switch", switch="room")
    wx, wy = _at(13.7, th_d0, 0.075)
    _wall_switch(B, wx, wy, _ytan(th_d0), 1.3)
    B.thing("dining_switch", "machine", (wx, wy, 1.3), _ytan(th_d0), what="switch", switch="room")
    wx, wy = _at(16.95, th_d0, 0.075)
    kit.wall_clock(B, wx, wy, yaw=_ytan(th_d0), zc=2.5)                         # kit_clock_3
    t0 = _tan(th_g0)
    ex, ey = pol(13.5, th_g0)
    _wall_switch(B, ex + t0[0] * 0.4, ey + t0[1] * 0.4, _ytan(th_g0), 1.3)
    B.thing("garden_switch", "machine", (ex + t0[0] * 0.4, ey + t0[1] * 0.4, 1.3), _ytan(th_g0), what="switch",
            switch="room")
    ex, ey = pol(13.95, th_g0)
    kit.wall_clock(B, ex + t0[0] * 0.4, ey + t0[1] * 0.4, yaw=_ytan(th_g0), zc=2.4)    # kit_clock_4
    t1 = _tan(th_t1)
    ex, ey = pol(14.8, th_t1)
    _wall_switch(B, ex - t1[0] * 0.4, ey - t1[1] * 0.4, th_t1, 1.3)
    B.thing("treat_switch", "machine", (ex - t1[0] * 0.4, ey - t1[1] * 0.4, 1.3), th_t1, what="switch", switch=4.8)
    ex, ey = pol(14.3, th_t1)
    kit.wall_clock(B, ex - t1[0] * 0.4, ey - t1[1] * 0.4, yaw=th_t1, zc=2.55)         # kit_clock_5

    # ---------------------------------------------------------------- winter garden: a window
    vx, vy = pol(12.6, g - 0.45)
    B.thing("garden_window", "board", (vx, vy, 1.5), _yout(g), topic="view")
    B.spot("garden_bench", "bench", (*_at(17.0, g, 0.6), 0.0), _yin(g))

    # ---------------------------------------------------------------- pump room: checkers on the round table
    tx_, ty_ = _at(14.2, pc, 0.75)
    kit.chess_set(B, *_at(14.2, pc, 0.75 + 0.08), z=0.78, yaw=pc + 25, board=0.34, seed=11)
    B.thing("pump_checkers", "play", (tx_, ty_, 0.82), _ytan(pc), what="checkers")
    for sg, sid, yy in ((-1, "pump_stool_w", _ytan(pc)), (1, "pump_stool_e", pc)):
        sx_, sy_ = _at(14.2, pc, 0.75 + sg * 0.62)
        B.thing(sid, "seat", (sx_, sy_, 0.45), yy, height=0.45)
        B.spot("checkers_%d" % (1 if sg < 0 else 2), "seat", (sx_, sy_, 0.45), yy)
    B.spot("pump_bench", "bench", (*_at(12.95, pc, -0.2), 0.0), _yout(pc))

    # ---------------------------------------------------------------- lobby: dominoes and a letter on the lounge table
    lx, ly = pol(14.0, thl)
    _dominoes(B, *pol(13.75, thl), z=0.42, yaw=_yout(thl) + 20)
    B.thing("lounge_dominoes", "play", (*pol(13.75, thl), 0.45), _yout(thl), what="dominoes")
    _letter(B, *pol(14.55, thl), z=0.42, yaw=_yout(thl) - 25)
    B.thing("lobby_letter", "board", (*pol(14.55, thl), 0.46), _yout(thl), topic="letter")

    # ---------------------------------------------------------------- lobby: the parquet's morning, the leaflet rack, the bell
    ex_, ey_ = _at(15.6, thd, 0.8)
    B.thing("lobby_exercise", "sport", (ex_, ey_, 0.6), _yout(thd), what="morning_exercise")
    B.spot("exercise_1", "stand", (*_at(15.6, thd, -0.3), 0.0), _yout(thd))
    B.spot("exercise_2", "stand", (*_at(15.6, thd, 0.4), 0.0), _yout(thd))
    B.spot("exercise_3", "stand", (*_at(16.2, thd, 0.1), 0.0), _yin(thd))
    bx, by = _at(14.0, th_r, 1.0)
    _brochures(B, bx, by, desk["top"], yaw=_yout(th_r))
    B.thing("brochure_rack", "take", (bx, by, desk["top"] + 0.12), _yout(th_r), item="postcard")
    B.spot("brochure", "stand", (*_at(15.0, th_r, 1.0), 0.0), _yin(th_r))
    bx, by = _at(14.0, th_r, -0.42)
    _bell(B, bx, by, desk["top"], yaw=_yout(th_r))
    B.thing("night_bell", "counter", (bx, by, desk["top"] + 0.08), _yout(th_r), role="receptionist",
            service="reception")

    # ---------------------------------------------------------------- treatment room: the card and the doctor's desk
    cx_, cy_ = _at(13.1, tc, 1.2)
    _clipboard(B, cx_, cy_, 0.9, yaw=_yout(tc) + 8)
    B.thing("treat_card", "board", (cx_, cy_, 0.96), _yout(tc), topic="card")
    # the doctor's check: a blood-pressure cuff and a spirometer on the front strip of the bench, beside the check-up
    _bp_cuff(B, *_at(13.3, tc, 0.49), z=0.9, yaw=_yout(tc))
    _spirometer(B, *_at(13.32, tc, 0.86), z=0.9, yaw=_yout(tc))
    dx_, dy_ = _at(13.1, tc, 1.58)
    B.thing("treat_desk", "counter", (dx_, dy_ - 0.4, 1.0), (_yout(tc) + 315.0) % 360.0, role="doctor", service="treatment")


# ====================================================================================================== fourth pass
def _birdcage(B, x, y, z, yaw):
    """[prop] A round brass cage hung on a chain from the hall ceiling (base at z), a yellow canary on the perch."""
    p = interior_kit._P(B, x, y, 0.0, yaw, "birdcage")
    p.kind = "prop"
    p.rod("CT_Steel", (0, 0, z + 0.5), (0, 0, CEIL), 0.008, 3)
    p.cyl("CT_Steel", 0, 0, z, z + 0.035, 0.18, 8, bottom=True)
    for k in range(8):
        a = math.radians(45 * k)
        p.rod("CT_Steel", (0.17 * math.cos(a), 0.17 * math.sin(a), z + 0.035),
              (0.17 * math.cos(a) * 0.35, 0.17 * math.sin(a) * 0.35, z + 0.48), 0.008, 3)
    p.cyl("CT_Steel", 0, 0, z + 0.46, z + 0.5, 0.07, 8, r1=0.012)
    p.rod("CT_Wood", (-0.16, 0, z + 0.2), (0.16, 0, z + 0.2), 0.012, 4)
    p.box("CT_PlasterYellow", -0.04, 0.05, -0.035, 0.035, z + 0.215, z + 0.27)
    p.box("CT_PlasterYellow", 0.03, 0.08, -0.03, 0.03, z + 0.25, z + 0.3)
    p.box("CT_PlasterRed", 0.08, 0.1, -0.008, 0.008, z + 0.265, z + 0.275)
    return p.done(top=z + 0.5)


def _watering_can(B, x, y, yaw):
    """[prop] A green enamel watering can on the floor with a long spout."""
    p = interior_kit._P(B, x, y, 0.0, yaw, "watering_can")
    p.kind = "prop"
    p.cyl("CT_PlasterGreen", 0, 0, 0.0, 0.2, 0.11, 8)
    p.rod("CT_PlasterGreen", (0.08, 0, 0.05), (0.3, 0, 0.26), 0.03, 5)
    p.rod("CT_Steel", (-0.09, 0, 0.2), (0.0, 0, 0.3), 0.012, 4)
    p.rod("CT_Steel", (0.0, 0, 0.3), (0.09, 0, 0.2), 0.012, 4)
    return p.done(top=0.2)


def _mug_rack(B, x, y, yaw):
    """[wall] A pine rack with two shelves of the regulars' porcelain spout-mugs, each with its own colour band."""
    p = interior_kit._P(B, x, y, 0.0, yaw, "mug_rack")
    p.kind = "wall"
    p.box("CT_WoodLight", -0.3, 0.3, -0.02, 0.0, 1.0, 1.55)
    for zz in (1.0, 1.28):
        p.box("CT_Wood", -0.3, 0.3, -0.2, 0.0, zz, zz + 0.025)
    bands = ("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterGreen", "CT_PlasterYellow", "CT_PlasterPink")
    for row, zz in enumerate((1.025, 1.305)):
        for k in range(3):
            u = -0.18 + 0.18 * k
            m = (k + row * 2) % 5
            p.cyl("CT_TileWhite", u, -0.1, zz, zz + 0.09, 0.04, 6)
            p.cyl(bands[m], u, -0.1, zz + 0.03, zz + 0.05, 0.042, 6, top=False)
            p.rod("CT_TileWhite", (u + 0.03, -0.1, zz + 0.07), (u + 0.075, -0.1, zz + 0.07), 0.012, 4)
    return p.done()


def _depth3(B, q):
    """The fourth pass: the winter garden's canary and watering rota, the pump room's mug rack and water analysis."""
    kit = interior_kit
    P = PIERS
    th_g0, th_g1, th_p0 = P[0], P[1], P[5]
    g = (th_g0 + th_g1) / 2
    # ---------------------------------------------------------------- winter garden: a canary, the watering rota
    cx_, cy_ = _at(15.3, g, -1.15)
    _birdcage(B, cx_, cy_, 1.75, 20.0)
    B.thing("garden_canary", "board", (cx_, cy_, 1.95), _yout(g), topic="canary")
    t1 = _tan(th_g1)
    ex, ey = pol(13.2, th_g1)
    kit.notice_board(B, ex - t1[0] * 0.075, ey - t1[1] * 0.075, yaw=th_g1, w=0.5, zc=1.6, seed=14)
    B.thing("garden_rota", "board", (ex - t1[0] * 0.075, ey - t1[1] * 0.075, 1.6), th_g1, topic="rota")
    wx, wy = _at(13.35, g, 0.95)
    _watering_can(B, wx, wy, _yout(g) + 40)
    B.thing("garden_can", "machine", (wx, wy, 0.2), _yout(g), what="watering")
    # ---------------------------------------------------------------- pump room: the mug rack, the analysis sheet
    t0 = _tan(th_p0)
    mx, my = pol(17.1, th_p0)
    _mug_rack(B, mx + t0[0] * 0.075, my + t0[1] * 0.075, _ytan(th_p0))
    B.thing("pump_mugs", "shelf", (mx + t0[0] * 0.075, my + t0[1] * 0.075, 1.2), _ytan(th_p0), topic="mugs")
    t1 = _tan(P[6])
    ex, ey = pol(15.4, P[6])
    kit.poster(B, ex - t1[0] * 0.075, ey - t1[1] * 0.075, yaw=P[6], name="paper_typed", w=0.34, zc=1.55)
    B.thing("pump_analysis", "board", (ex - t1[0] * 0.075, ey - t1[1] * 0.075, 1.55), (P[6] + 330.0) % 360.0, topic="analysis")


def L_of(q, e):
    return math.dist(q[e], q[(e + 1) % len(q)])


# ---------------------------------------------------------------- lived-in dressing (docs/city_dress.md)
def _free(B, x, y, r=0.25, z=0.0):
    """True when the circle (x, y, r) at height z touches no floor or wall piece of the kit (rugs and mats ignored)."""
    for it in getattr(B, "kit_items", []):
        if it["kind"] not in ("floor", "wall") or it["z1"] < z + 0.1 or it["z0"] > z + 1.0:
            continue
        f = it["foot"]
        inside = False
        for i in range(len(f)):
            a, b = f[i], f[(i + 1) % len(f)]
            if (a[1] > y) != (b[1] > y) and x < (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1]) + a[0]:
                inside = not inside
            dx, dy = b[0] - a[0], b[1] - a[1]
            t = max(0.0, min(1.0, ((x - a[0]) * dx + (y - a[1]) * dy) / (dx * dx + dy * dy or 1.0)))
            if math.hypot(x - a[0] - t * dx, y - a[1] - t * dy) < r:
                return False
        if inside:
            return False
    return True


def _items(B, name):
    """(cx, cy, z1, long-axis angle in degrees, short-axis unit vector pointing to the middle of the hall) of the kit pieces called name."""
    out = []
    for it in getattr(B, "kit_items", []):
        if it["name"] != name or it["z0"] > 0.1:
            continue
        f = it["foot"]
        cx = sum(p[0] for p in f) / len(f)
        cy = sum(p[1] for p in f) / len(f)
        best = max(range(len(f)), key=lambda i: math.dist(f[i], f[(i + 1) % len(f)]))
        a, b = f[best], f[(best + 1) % len(f)]
        phi = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
        th = math.atan2(cy - CY, cx - CX)
        mx, my = pol(15.0, math.degrees(th))
        nx, ny = -math.sin(math.radians(phi)), math.cos(math.radians(phi))
        if nx * (mx - cx) + ny * (my - cy) < 0:
            nx, ny = -nx, -ny
        out.append((cx, cy, it["z1"], phi, (nx, ny)))
    return sorted(out, key=lambda t: (round(t[0], 1), t[1]))


def _dress(B):
    """The jigsaw that grows over a 9-day round, flowers fresh / wilting / empty, winter boots on the radiators,
    summer things on the benches, wet umbrellas at the door on rain days."""
    jx, jy = JIG_XY
    jt = _ANCH["jig_top"]
    stages = 6
    for k in range(stages):
        with B.dress("jigsaw_%d" % k, phase=(9, k, k + 1)):
            dk.jigsaw(B, jx - 0.15, jy, jt, 180.0, stage=k, stages=stages, seed=7)
    with B.dress("jigsaw_done", phase=(9, stages, 9)):
        dk.jigsaw(B, jx - 0.15, jy, jt, 180.0, stage=stages, stages=stages, seed=7)
    with B.dress("book_table", hours=(9, 20), chance=0.5):
        dk.book_face_down(B, jx + 0.37, jy, jt, 90.0, seed=5)
    # traces of a visit (docs/city_dress.md "Traces of a visit"): the pensioners' glasses of tea at the ends of the lounge
    # table after their dominoes; the cure-takers' drinking glasses on the pump room's round table after the cure
    thl = -91.5
    with B.dress("lounge_tea", visit="dominoes", at="-LOUNGE", keep=2.0):
        dk.tea_in_holder(B, *pol(14.1, thl + _dth(0.38, 14.0)), 0.42, 0.0)
        dk.tea_in_holder(B, *pol(13.92, thl - _dth(0.4, 14.0)), 0.42, 140.0, lemon=False)
    if "pump" in _ANCH:
        pc, ptop = _ANCH["pump"]
        with B.dress("pump_glasses", visit="san_cure", at="-PUMP", keep=1.5):
            interior_kit.glass(B, *_at(14.0, pc, 0.92), z=ptop)
            interior_kit.glass(B, *_at(14.42, pc, 0.95), z=ptop)
            interior_kit.glass(B, *_at(14.08, pc, 0.55), z=ptop)
    # flowers on the dining buffet: fresh, wilting, an empty vase, over a 7-day round
    thb, bz = _ANCH["buffet"]
    vx, vy = _at(17.0, thb, 0.72)
    with B.dress("flowers_fresh", phase=(7, 0, 4)):
        interior_kit.vase(B, vx, vy, bz, 0.0, mat="CT_PlasterBlue", seed=3)
    with B.dress("flowers_wilted", phase=(7, 4, 6)):
        dk.vase_wilted(B, vx, vy, bz, 0.0, mat="CT_PlasterBlue", seed=3)
    with B.dress("flowers_empty", phase=(7, 6, 7)):
        interior_kit.vase(B, vx, vy, bz, 0.0, mat="CT_PlasterBlue", flowers=False, seed=3)
    # winter: felt boots on the floor by the radiators, mittens on top of them
    with B.dress("radiators_winter", season="cold_months"):
        for n, (cx, cy, z1, phi, (nx, ny)) in enumerate(_items(B, "radiator")):
            dk.mitten_pair(B, cx, cy, z1, phi + 180.0, seed=n)
            bx, by = cx + nx * 0.42, cy + ny * 0.42
            if _free(B, bx, by, 0.2):
                dk.boots(B, bx, by, 0.0, math.degrees(math.atan2(nx, -ny)), kind="felt", seed=n)
    # summer: a towel and a straw hat on the benches by the door, sandals under them
    with B.dress("summer_benches", season="summer"):
        for n, (cx, cy, z1, phi, (nx, ny)) in enumerate(_items(B, "bench")):
            if cy > 10.6 or n > 2:
                continue
            dk.towel_hat(B, cx, cy, 0.45, phi, seed=n)
            bx, by = cx + nx * 0.55 + 0.35 * math.cos(math.radians(phi)), cy + ny * 0.55 + 0.35 * math.sin(math.radians(phi))
            if _free(B, bx, by, 0.3):
                dk.boots(B, bx, by, 0.0, math.degrees(math.atan2(nx, -ny)), kind="sandals", seed=n)
    # the cloakroom rail by the months (2026-12-11): winter coats from November to March, raincoats in spring and
    # autumn, a bare rail in the summer (holidaymakers come in shirtsleeves)
    if "rack" in _ANCH:
        rx, ry, ryaw = _ANCH["rack"]
        for nm, months, share, sea in (("cold", (11, 12, 1, 2, 3), 0.6, "winter"), ("mild", (4, 5, 9, 10), 0.4, "autumn")):
            with B.dress("cloak_" + nm, months=months):
                dk.coats_on_rail(B, rx, ry, 0.0, ryaw, w=1.7, share=share, season=sea, seed=6)
    # rain: a mat, an umbrella stand and an open umbrella at the street door
    with B.dress("door_rain", weather=("rain", "wet")):
        dk.doormat_wet(B, 0.0, 9.0, 0.015, 0.0, w=1.0)
        dk.umbrella_stand(B, 1.65, 8.85, 0.0, 0.0, n=3, seed=2)
        for ux, uy in ((-1.7, 9.1), (-1.5, 9.5), (-1.9, 9.6), (1.7, 9.6)):
            if _free(B, ux, uy, 0.5):
                dk.umbrella_open(B, ux, uy, 0.0, 25.0, seed=3)
                break


# ====================================================================================================== hydrotherapy wing
def _skin_hole(q, e, th, r0, r1, z0, z1):
    """The hole (u0, u1, z0, z1) of the inner skin Facade(q[e + 1], q[e]) for a doorway at radii r0..r1 of the radial wall at th."""
    n = len(q)
    a, b = q[(e + 1) % n], q[e]
    L = math.dist(a, b)
    dx, dy = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    us = [(pol(r, th)[0] - a[0]) * dx + (pol(r, th)[1] - a[1]) * dy for r in (r0, r1)]
    return (max(0.0, min(us)), min(L, max(us)), z0, z1)


def _ccw(poly):
    area = sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1] for i in range(len(poly)))
    return poly if area > 0 else poly[::-1]


def _band(B, a, b, z0, z1, mat, gaps=(), off=0.004):
    """A strip of wall covering (tile band) on the room side of the skin edge a -> b (room on the left), gaps = [(u0, u1)]."""
    L = math.dist(a, b)
    dx, dy = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    nx, ny = -dy * off, dx * off
    pos, segs = 0.0, []
    for g0, g1 in sorted(gaps):
        segs.append((pos, g0))
        pos = g1
    segs.append((pos, L))
    for s0, s1 in segs:
        if s1 - s0 < 0.02:
            continue
        pa = (a[0] + dx * s0 + nx, a[1] + dy * s0 + ny)
        pb = (a[0] + dx * s1 + nx, a[1] + dy * s1 + ny)
        B.detail.face(mat, [(pb[0], pb[1], z0), (pa[0], pa[1], z0), (pa[0], pa[1], z1), (pb[0], pb[1], z1)])


def _door_casing(B, th, side, r0, r1, hz, t=0.4, w=0.05):
    """Wooden casing (CT_Frame, like _partition's doors) round a doorway of the radial wall at th on its skin, 0.4 m off
    the radial line toward side (-1: the -theta room, +1: the +theta room)."""
    tx, ty = _tan(th)
    ux, uy = math.cos(math.radians(th)), math.sin(math.radians(th))

    def rect(a, b):
        return _ccw([(CX + rr * ux + side * (t + off) * tx, CY + rr * uy + side * (t + off) * ty)
                     for rr, off in ((a, 0.0), (b, 0.0), (b, 0.025), (a, 0.025))])
    for (a, b) in ((r0 - w, r0), (r1, r1 + w)):
        prism(B.detail, "CT_Frame", rect(a, b), 0.0, hz + w, top=True, bottom=False)
    prism(B.detail, "CT_Frame", rect(r0 - w, r1 + w), hz, hz + 0.07, top=True, bottom=True)


def _dial_back(p, name, cx, zc, r, y, sides=12):
    """Like interior_kit._round_dial but on a face looking toward +y (the operator's side)."""
    u0, v0, u1, v1 = interior_kit._uvrect(name)
    cu, cv, ru, rv = (u0 + u1) / 2, (v0 + v1) / 2, (u1 - u0) / 2 * 0.985, (v1 - v0) / 2 * 0.985
    angs = [2 * math.pi * k / sides for k in range(sides)]
    p.m.face(interior_kit.ATLAS_SLOT, [(cx - r * math.cos(a), y, zc + r * math.sin(a)) for a in angs],
             [(cu + ru * math.cos(a), cv + rv * math.sin(a)) for a in angs])


def _inhaler(B, x, y, yaw):
    """[wall] A wall-mounted inhaler: a white enamel box with a dial, two knobs and a steam nozzle, a short hose to a
    rubber mask that hangs on a hook beside it. (x, y) on the wall, facing the room."""
    p = interior_kit._P(B, x, y, 0.0, yaw, "inhaler")
    p.kind = "wall"
    p.bev("CT_SteelWhite", -0.2, 0.2, -0.24, 0.0, 1.0, 1.5, 0.02, 0.03)
    p.box("CT_Aluminium", -0.205, 0.205, -0.245, -0.2, 1.0, 1.035, f="xXyZ")
    interior_kit._round_dial(p, "clock_0", -0.06, 1.33, 0.075, -0.2445, 12)
    interior_kit._knob(p, "CT_Aluminium", 0.11, 1.38, 0.025, -0.244, -0.27, 8)
    interior_kit._knob(p, "CT_Aluminium", 0.11, 1.26, 0.025, -0.244, -0.27, 8)
    p.rod("CT_Brass", (-0.1, -0.24, 1.1), (-0.1, -0.31, 1.1), 0.04, 6)
    p.rod("CT_Aluminium", (0.34, 0.0, 1.3), (0.34, -0.05, 1.3), 0.015, 4)                    # the hook
    p.rod("CT_Aluminium", (0.34, -0.05, 1.3), (0.34, -0.05, 1.25), 0.015, 4)
    p.cushion("CT_Rubber", 0.29, 0.39, -0.115, -0.045, 1.02, 1.16, 0.015)                    # the mask
    p.cushion("CT_Glass", 0.31, 0.37, -0.125, -0.115, 1.06, 1.12, 0.005)
    p.rod("CT_Rubber", (0.34, -0.05, 1.25), (0.34, -0.07, 1.16), 0.01, 4)                    # strap on the hook
    p.tube("CT_Rubber", [(-0.12, -0.12, 1.0), (-0.14, -0.17, 0.88), (0.02, -0.2, 0.82), (0.2, -0.17, 0.9), (0.32, -0.09, 1.03)],
           0.028, 5)
    return p.done()


def _card_box(B, x, y, z, yaw):
    """[prop] A wooden box of treatment cards with a pencil, on the nurse's table."""
    p = interior_kit._P(B, x, y, z, yaw, "card_box")
    p.kind = "prop"
    p.box("CT_Wood", -0.14, 0.14, -0.08, 0.08, 0.0, 0.09)
    for k in range(6):
        u = -0.1 + 0.04 * k
        p.box("CT_Paper", u - 0.014, u + 0.014, -0.07, 0.07, 0.09, 0.14 + 0.012 * (k % 3))
    p.rod("CT_Wood", (0.19, -0.05, 0.006), (0.19, 0.1, 0.006), 0.01, 4)
    return p.done(top=0.14)


def _mud_bath(B, x, y, yaw):
    """A tiled mud-bath plinth 1.9 x 0.7 x 0.7: white tiles with a blue skirt and lip, a brown oilcloth mattress and a
    folded sheet at the foot (x- end); the head is at x+. Solid."""
    p = interior_kit._P(B, x, y, 0.0, yaw, "mud_bath")
    p.box("CT_TileWhite", -0.95, 0.95, -0.35, 0.35, 0.0, 0.58)
    p.box("CT_Tile", -0.96, 0.96, -0.36, 0.36, 0.0, 0.1, f="xXyY")
    p.bev("CT_Tile", -0.97, 0.97, -0.37, 0.37, 0.58, 0.63, 0.01)
    p.cushion("CT_Leather", -0.9, 0.9, -0.31, 0.31, 0.63, 0.70, 0.015)
    p.cushion("CT_TileWhite", -0.86, -0.46, -0.27, 0.27, 0.69, 0.74, 0.01)
    p.cushion("CT_PlasterBlue", -0.84, -0.48, -0.25, 0.25, 0.735, 0.745, 0.005)
    p.core(-0.93, 0.93, -0.33, 0.33, 0.5, 0.6)
    return p.done(solid=True, top=0.7)


def _rail_curtain(B, x, y, yaw, length=1.9, drawn=1.0):
    """[prop] A curtain rail hung from the ceiling on two rods (z 2.4) along the local x axis, with a pleated curtain drawn
    over the first `drawn` metres, down to 0.3 m over the floor."""
    p = interior_kit._P(B, x, y, 0.0, yaw, "rail_curtain")
    p.kind = "ceiling"                  # hung from the ceiling: its hem 0.3 m over the floor on purpose
    zr = 2.4
    p.rod("CT_Aluminium", (0.0, 0.0, zr), (length, 0.0, zr), 0.03, 6)
    for u in (0.08, length - 0.08):
        p.rod("CT_Aluminium", (u, 0.0, zr), (u, 0.0, CEIL), 0.02, 4)
    segs = 10
    rows = [(zr - 0.06, 0.012), (1.3, 0.028), (0.3, 0.04)]
    rr = [[(drawn * k / segs, amp * math.sin(k * 2.2), zz) for k in range(segs + 1)] for zz, amp in rows]
    for r0, r1 in zip(rr, rr[1:]):
        for k in range(segs):
            q = [r1[k], r1[k + 1], r0[k + 1], r0[k]]
            p.face("CT_PlasterBlue", q)
            p.face("CT_PlasterBlue", [(a, b + 0.003, c) for a, b, c in q][::-1])
    for k in range(0, segs + 1, 2):                                                       # rings
        p.rod("CT_Aluminium", (drawn * k / segs, 0.0, zr), (drawn * k / segs, 0.0, zr - 0.07), 0.012, 4)
    return p.done()


def _charcot_bay(B, x, y, yaw):
    """The Charcot shower's tiled bay on the street wall: two 1.0 m tiled kerbs (solid, separate pieces) 1.1 m apart, a blue
    floor and a chrome handrail on the back wall (a horizontal bar and a vertical grab). (x, y) = the wall point in the
    middle; faces the room."""
    for sx in (-0.575, 0.575):
        p = interior_kit._P(B, x, y, 0.0, yaw, "charcot_kerb")
        p.box("CT_TileWhite", sx - 0.05, sx + 0.05, -1.3, -0.02, 0.0, 1.0)
        p.box("CT_Tile", sx - 0.055, sx + 0.055, -1.3, -0.02, 0.0, 0.08, f="xXyY")
        p.core(sx - 0.04, sx + 0.04, -1.29, -0.03, 0.05, 0.98)
        p.done(solid=True, top=1.0)
    p = interior_kit._P(B, x, y, 0.0, yaw, "charcot_floor")
    p.kind = "flat"
    p.box("CT_Tile", -0.52, 0.52, -1.3, -0.02, 0.0, 0.016, f="Z")
    p.done()
    p = interior_kit._P(B, x, y, 0.0, yaw, "charcot_rail")
    p.kind = "wall"
    p.rod("CT_Aluminium", (-0.42, -0.08, 1.1), (0.42, -0.08, 1.1), 0.035, 8)
    for sx in (-0.4, 0.4):
        p.rod("CT_Aluminium", (sx, -0.005, 1.1), (sx, -0.08, 1.1), 0.02, 6)
    p.rod("CT_Aluminium", (-0.44, -0.08, 0.85), (-0.44, -0.08, 1.7), 0.035, 8)
    for zz in (0.9, 1.65):
        p.rod("CT_Aluminium", (-0.44, -0.005, zz), (-0.44, -0.08, zz), 0.02, 6)
    p.done()


def _charcot_desk(B, x, y, yaw):
    """The nurse's control desk: a tiled lectern 0.9 x 0.5 x 1.0 (front -y faces the Charcot bay, the nurse stands at +y)
    with a gauge panel on top (two pressure gauges facing the nurse) and a hose with a brass nozzle lying on the top
    pointing at the bay. Solid."""
    p = interior_kit._P(B, x, y, 0.0, yaw, "charcot_desk")
    p.box("CT_TileWhite", -0.45, 0.45, -0.25, 0.25, 0.0, 0.95)
    p.box("CT_Tile", -0.455, 0.455, -0.255, 0.255, 0.0, 0.08, f="xXyY")
    p.bev("CT_Aluminium", -0.5, 0.5, -0.3, 0.3, 0.95, 1.0, 0.008)
    p.box("CT_SteelWhite", -0.4, 0.4, 0.12, 0.2, 1.0, 1.35)
    for gx in (-0.2, 0.2):
        interior_kit._knob(p, "CT_Aluminium", gx, 1.2, 0.085, 0.2, 0.222, 12)
        _dial_back(p, "clock_2" if gx < 0 else "clock_3", gx, 1.2, 0.072, 0.2245, 12)
    p.tube("CT_Rubber", [(0.45, 0.0, 0.8), (0.57, 0.0, 0.68), (0.62, -0.3, 0.62), (0.5, -0.5, 0.82), (0.32, -0.3, 1.02)],
           0.035, 6)
    p.rod("CT_Brass", (0.32, -0.28, 1.04), (0.32, -0.56, 1.04), 0.05, 8)
    p.rod("CT_Aluminium", (0.32, -0.56, 1.04), (0.32, -0.6, 1.04), 0.03, 6)
    p.core(-0.45, 0.45, -0.25, 0.25, 0.1, 0.94)
    return p.done(solid=True, top=1.0)


def _drain(B, x, y, yaw):
    """[flat] A steel floor drain grate 0.4 x 0.4 in a frame."""
    p = interior_kit._P(B, x, y, 0.0, yaw, "drain_grate")
    p.kind = "flat"
    p.box("CT_Rubber", -0.2, 0.2, -0.2, 0.2, 0.014, 0.018, f="Z")
    for k in range(5):
        v = -0.14 + 0.07 * k
        p.box("CT_Aluminium", -0.19, 0.19, v - 0.012, v + 0.012, 0.018, 0.026)
    for a, b, c, e in ((-0.21, 0.21, -0.21, -0.19), (-0.21, 0.21, 0.19, 0.21), (-0.21, -0.19, -0.19, 0.19), (0.19, 0.21, -0.19, 0.19)):
        p.box("CT_Steel", a, b, c, e, 0.014, 0.03)
    return p.done()


def _robe_hooks(B, x, y, yaw):
    """[wall] A board of five steel hooks at 1.55 m with two bathrobes (white, blue-striped) hanging from the end hooks.
    (x, y) on the wall, facing the room; 1.3 m wide."""
    p = interior_kit._P(B, x, y, 0.0, yaw, "robe_hooks")
    p.kind = "wall"
    p.box("CT_Wood", -0.65, 0.65, -0.03, 0.0, 1.5, 1.62, f="xXyZz")
    for k in range(5):
        u = -0.5 + 0.25 * k
        p.rod("CT_Steel", (u, -0.03, 1.57), (u, -0.1, 1.57), 0.016, 5)
        p.rod("CT_Steel", (u, -0.1, 1.57), (u, -0.1, 1.62), 0.016, 5)
    for u, belt in ((-0.5, "CT_PlasterBlue"), (0.25, "CT_PlasterBlue")):
        p.cushion("CT_TileWhite", u - 0.17, u + 0.17, -0.2, -0.12, 0.58, 1.52, 0.03)
        p.cushion("CT_TileWhite", u - 0.25, u - 0.17, -0.19, -0.13, 0.7, 1.46, 0.015)
        p.cushion("CT_TileWhite", u + 0.17, u + 0.25, -0.19, -0.13, 0.7, 1.46, 0.015)
        p.box(belt, u - 0.175, u + 0.175, -0.205, -0.115, 1.0, 1.05, f="xXyY")
        p.box(belt, u - 0.175, u + 0.175, -0.205, -0.115, 0.58, 0.62, f="xXyYz")
    return p.done()


def _massage_table(B, x, y, yaw):
    """A massage table 1.9 x 0.66: steel legs and stretchers, a blue padded top with a face hole at the head (x+) end
    and a rolled white towel at the foot (x-). Solid."""
    p = interior_kit._P(B, x, y, 0.0, yaw, "massage_table")
    for sx in (-0.8, 0.8):
        for sy in (-0.25, 0.25):
            p.rod("CT_Aluminium", (sx, sy, 0.0), (sx, sy, 0.64), 0.045, 4)
        p.box("CT_Aluminium", sx - 0.015, sx + 0.015, -0.25, 0.25, 0.12, 0.15)
    p.box("CT_Aluminium", -0.8, 0.8, -0.015, 0.015, 0.12, 0.15)
    p.box("CT_Aluminium", -0.9, 0.9, -0.3, 0.3, 0.6, 0.64)
    p.cushion("CT_PlasterBlue", -0.95, 0.6, -0.33, 0.33, 0.64, 0.75, 0.02)
    p.cushion("CT_PlasterBlue", 0.6, 0.82, -0.33, -0.1, 0.64, 0.75, 0.02)
    p.cushion("CT_PlasterBlue", 0.6, 0.82, 0.1, 0.33, 0.64, 0.75, 0.02)
    p.cushion("CT_PlasterBlue", 0.82, 0.95, -0.33, 0.33, 0.64, 0.75, 0.02)
    p.box("CT_Rubber", 0.6, 0.82, -0.1, 0.1, 0.62, 0.645, f="Z")
    p.rod("CT_TileWhite", (-0.8, -0.26, 0.805), (-0.8, 0.26, 0.805), 0.11, 8, caps=True)
    p.core(-0.93, 0.93, -0.3, 0.3, 0.64, 0.74)
    return p.done(solid=True, top=0.75, seats=[(0.0, 0.0, 0.75, 0.0)])


def _towels(B, x, y, z, yaw):
    """[prop] A stack of four folded towels (white, blue, white, yellow)."""
    p = interior_kit._P(B, x, y, z, yaw, "towels")
    p.kind = "prop"
    for k, m in enumerate(("CT_TileWhite", "CT_PlasterBlue", "CT_TileWhite", "CT_PlasterYellow")):
        p.cushion(m, -0.17, 0.17, -0.13, 0.13, 0.07 * k, 0.07 * k + 0.068, 0.008)
    return p.done(top=0.28)


def _bp_cuff(B, x, y, z, yaw):
    """[prop] A blood-pressure cuff (tonometer): a blue cloth cuff with a white velcro strip and a round gauge on it, a
    rubber hose to a black bulb standing on the table (0.37 m long)."""
    p = interior_kit._P(B, x, y, z, yaw, "bp_cuff")
    p.kind = "prop"
    p.cushion("CT_PlasterBlue", -0.12, 0.08, -0.05, 0.05, 0.0, 0.07, 0.012)
    p.box("CT_TileWhite", -0.1, 0.06, -0.045, 0.045, 0.07, 0.073, f="Z")
    p.cyl("CT_Aluminium", -0.02, 0.0, 0.073, 0.098, 0.035, 8)
    p.card_top("clock_1", -0.045, 0.005, -0.025, 0.025, 0.0985)
    p.tube("CT_Rubber", [(0.08, 0.0, 0.03), (0.13, 0.035, 0.012), (0.18, 0.0, 0.012), (0.21, -0.03, 0.02)], 0.014, 5)
    p.lathe("CT_Rubber", 0.22, -0.04, [(0.01, 0.0), (0.028, 0.015), (0.034, 0.04), (0.027, 0.065), (0.012, 0.085)], 8, top=True)
    return p.done(top=0.1)


def _spirometer(B, x, y, z, yaw):
    """[prop] A small white spirometer box with a dial on the front, a corrugated tube and a mouthpiece (0.37 m long)."""
    p = interior_kit._P(B, x, y, z, yaw, "spirometer")
    p.kind = "prop"
    p.bev("CT_SteelWhite", -0.11, 0.11, -0.06, 0.06, 0.0, 0.1, 0.01, 0.015)
    interior_kit._round_dial(p, "clock_1", -0.03, 0.055, 0.035, -0.0615, 10)
    interior_kit._knob(p, "CT_Rubber", 0.07, 0.055, 0.015, -0.061, -0.07, 6)
    p.tube("CT_Rubber", [(0.11, 0.0, 0.05), (0.16, -0.02, 0.025), (0.2, 0.02, 0.02), (0.22, 0.04, 0.03)], 0.025, 6)
    p.rod("CT_TileWhite", (0.22, 0.04, 0.03), (0.26, 0.055, 0.035), 0.035, 6)
    return p.done(top=0.1)


def _film_screen(B, x, y, yaw):
    """A pull-down film screen on a steel tripod: a white 1.5 x 1.05 sheet hanging from a case at 2.05 m, a weighted bar
    at 0.95 m; faces yaw. Thin solid mast."""
    p = interior_kit._P(B, x, y, 0.0, yaw, "film_screen")
    for sx, sy in ((-0.38, 0.28), (0.38, 0.28), (0.0, -0.42)):
        p.rod("CT_Steel", (0.0, 0.0, 0.9), (sx, sy, 0.0), 0.03, 5)
    p.rod("CT_Steel", (0.0, 0.0, 0.0), (0.0, 0.0, 2.0), 0.045, 6)
    p.box("CT_SteelWhite", -0.82, 0.82, -0.07, 0.07, 1.98, 2.1, f="xXyYZz")
    p.box("CT_Paper", -0.75, 0.75, -0.075, -0.07, 0.98, 1.98, f="y")
    p.box("CT_Aluminium", -0.77, 0.77, -0.085, -0.06, 0.93, 0.98, f="xXyYzZ")
    p.core(-0.04, 0.04, -0.04, 0.04, 0.0, 1.95)
    return p.done(solid=True, top=2.1, pin=(-0.82, 0.82, -0.42, 0.28, 0.0, 2.1))


def _proj_trolley(B, x, y, yaw):
    """A two-shelf steel film trolley 0.55 x 0.38 (wheels, a push bar) with film cans on the lower shelf; the projector
    stands on the top shelf at 0.8 m. Solid."""
    p = interior_kit._P(B, x, y, 0.0, yaw, "film_trolley")
    for sx in (-0.25, 0.25):
        for sy in (-0.16, 0.16):
            p.rod("CT_Steel", (sx, sy, 0.06), (sx, sy, 0.8), 0.03, 4)
            p.cyl("CT_Rubber", sx, sy, 0.0, 0.06, 0.035, 6)
    for zz in (0.22, 0.78):
        p.box("CT_Aluminium", -0.28, 0.28, -0.19, 0.19, zz, zz + 0.025)
    p.rod("CT_Steel", (-0.25, 0.16, 0.8), (-0.25, 0.26, 0.92), 0.025, 4)
    p.rod("CT_Steel", (0.25, 0.16, 0.8), (0.25, 0.26, 0.92), 0.025, 4)
    p.rod("CT_Steel", (-0.25, 0.26, 0.92), (0.25, 0.26, 0.92), 0.03, 4)
    for k, u in enumerate((-0.15, 0.0, 0.15)):
        p.cyl("CT_Aluminium", u, 0.0, 0.245, 0.305, 0.09, 8, top=True)
        p.cyl("CT_PlasterRed", u, 0.0, 0.245, 0.255, 0.092, 8, top=False)
    p.core(-0.26, 0.26, -0.17, 0.17, 0.76, 0.8)
    return p.done(solid=True, top=0.805)


def _wing_polys():
    outer = [pol(R_P, a) for a in PIERS_W]
    inner = [pol(R_IN, a) for a in PIERS_W][::-1]
    return outer, inner, outer + inner


def _hydro_wing(B):
    """The hydrotherapy wing (водолечебница): three bays of 90/7 degrees east of the hall (-45 .. -6.43 deg): bay 7 the
    inhalation room, bay 8 the hydro room, bay 9 the massage room. Its own annular-sector shell (facade walls with a
    solid east end, the floor slab, the ceiling, the inner skin), a doorway through the treatment room's east end wall,
    partitions with doors on the piers, white tile floors and tile bands."""
    kit = interior_kit
    m = B.m
    t = 0.4
    P = PIERS_W
    outer, inner, poly = _wing_polys()
    nh = len(poly)                         # 8: edges 0-2 street chords (bays 7-9), 3 east end, 4-6 courtyard chords (bays 9-7), 7 west end
    holes = {}
    for i in range(3):
        L = math.dist(outer[i], outer[i + 1])
        holes[i] = [(0.45, L - 0.45, 2.0, 3.7)]                    # high privacy windows
    for j in range(3):
        i = 4 + j
        L = math.dist(poly[i], poly[(i + 1) % nh])
        holes[i] = [(0.4, L - 0.4, 0.3, 3.8)]                      # like the hall's courtyard side
    holes[7] = [(DOOR_R0 - R_IN, DOOR_R1 - R_IN, 0.0, DOOR_Z)]    # the doorway toward the treatment room
    q = inset_poly(poly, t)
    for i in range(nh):
        p0, p1 = poly[i], poly[(i + 1) % nh]
        hl = holes.get(i, [])
        F = B.facade(p0, p1, 0.0, Z0, "CT_ConcreteWhite", holes=hl, depth=t, back=False)
        L = F.length
        if i != 7:
            for h in hl:
                B.facade_window(F, h[0], h[1], h[2], h[3], kind="public", cols=2 if i < 4 else 1, rows=1, inset=0.15)
        Fi = Facade(q[(i + 1) % nh], q[i])
        Li = Fi.length
        if i == 7:
            ih = [_skin_hole(q, 7, P[0], DOOR_R0, DOOR_R1, 0.0, DOOR_Z)]
        else:
            ih = [(max(0.0, Li - h[1] * Li / L), min(Li, Li - h[0] * Li / L), h[2], h[3]) for h in hl]
        mi = Mesh()
        wall_with_holes(mi, "CT_Interior", Li, 0.0, Z0, ih)
        m.extend(Fi.apply(mi))
    prism(m, "CT_Floor", poly, -0.3, 0.0, top=True, bottom=True, side_mat="CT_ConcreteDark")
    m.face("CT_Interior", [(x, y, CEIL) for x, y in q][::-1])
    # the doorway's casings (the treatment-room side and the wing side)
    _door_casing(B, P[0], -1, DOOR_R0, DOOR_R1, DOOR_Z)
    _door_casing(B, P[0], +1, DOOR_R0, DOOR_R1, DOOR_Z)
    # tile bands (1.5 m white, a blue border) on the street walls, the east end wall and the west wall (the door cut out)
    for e in (0, 1, 2, 3, 7):
        a, b = q[e], q[(e + 1) % nh]
        gaps = ()
        if e == 7:                                      # the doorway (casings 0.05 each side) is left bare
            L7 = math.dist(a, b)
            ux7, uy7 = (b[0] - a[0]) / L7, (b[1] - a[1]) / L7
            us = [(pol(r, P[0])[0] - a[0]) * ux7 + (pol(r, P[0])[1] - a[1]) * uy7 for r in (DOOR_R0, DOOR_R1)]
            gaps = [(min(us) - 0.06, max(us) + 0.06)]
        _band(B, a, b, 0.0, 1.5, "CT_TileWhite", gaps=gaps)
        _band(B, a, b, 1.5, 1.58, "CT_Tile", gaps=gaps, off=0.006)
    f = Furn(B)
    for e in (4, 5, 6):
        f.skirting([q[e], q[(e + 1) % nh]], h=0.13)
    # partitions on the piers (doors at the courtyard end), white tile below
    _partition(B, P[1], gaps=[(12.8, 13.8, 2.2)])
    _partition(B, P[2], gaps=[(12.8, 13.8, 2.2)])
    # floors: one white tile covering, a blue border on the courtyard side
    _floor_sector(B, "CT_TileWhite", P[0] + 1.3, P[3] - 1.3, 12.45, 17.45, n=12)
    _floor_sector(B, "CT_Tile", P[0] + 1.3, P[3] - 1.3, 12.45, 12.7, z=0.012, n=12)

    TM = [(P[i] + P[i + 1]) / 2 for i in range(3)]
    half = math.radians((P[1] - P[0]) / 2)
    RS = R_P * math.cos(half) - t                      # axial coordinate of the street wall's inner face (chord, 17.49)

    # ============================================================================================ BAY 7: INHALATION ROOM
    tm = TM[0]
    for k, s in enumerate((-0.45, 0.55, 1.55)):
        _inhaler(B, *_at(RS, tm, s), _yin(tm))
        ch = kit.chair(B, *_at(16.65, tm, s), yaw=_yout(tm), kind="tube", mat="CT_PlasterBlue")
        seat = ch["seats"][0]
        B.thing("inhale_%d" % (k + 1), "seat", seat[:3], seat[3], height=0.45)
        B.spot("inhale_%d" % (k + 1), "seat", seat[:3], seat[3])
    # the nurse's small table on the west wall (card box), her stool on its east side
    tb = kit.table(B, *_at(14.55, P[0], 0.4 + 0.05 + 0.25), yaw=P[0], w=0.8, d=0.5, h=0.75, kind="steel", mat="CT_SteelWhite")
    _card_box(B, *_at(14.55, P[0], 0.7), z=tb["top"], yaw=P[0] + 90)
    sx_, sy_ = _at(14.55, P[0], 1.4)
    kit.stool(B, sx_, sy_, 0.0, P[0], mat="CT_PlasterBlue", h=0.45)
    B.spot("inhale_nurse", "work", (sx_, sy_, 0.0), P[0])
    # west wall (faces +theta): a health poster; east partition (faces -theta): the big procedure clock
    kit.poster(B, *_at(15.5, P[0], 0.4), yaw=_ytan(P[0]), name="poster_health", w=0.6, zc=1.8)
    cx_, cy_ = _at(16.0, P[1], -0.075)
    kit.wall_clock(B, cx_, cy_, yaw=P[1], zc=2.6, r=0.24)
    B.things.pop()                       # its kit_clock_<n> (the wing is built first: it must not shift the hall's clock numbers)
    B.thing("inhale_clock", "board", (cx_, cy_, 2.6), P[1], topic="clock")
    kit.pendant(B, *_at(15.4, tm, 0.0), CEIL, drop=1.2, kind="opal", light=True, lumens=750, colour="#FFE6C8", radius=6.5)   # care: the room was dark

    # ============================================================================================ BAY 8: HYDRO ROOM
    tm = TM[1]
    th_w, th_e = P[1], P[2]
    # the mud bath on the west partition (couch along the radial, head to the street), a curtain on a ceiling rail
    mx, my = _at(15.45, th_w, 0.07 + 0.05 + 0.35)
    _mud_bath(B, mx, my, th_w)
    B.thing("hydro_mud", "bed", (mx, my, 0.7), th_w, height=0.7)
    _rail_curtain(B, *_at(14.5, th_w, 0.07 + 0.05 + 0.7 + 0.12), yaw=th_w, length=1.9, drawn=1.0)
    # the Charcot shower: the bay at the street wall, the guest stands in it facing the nurse's desk 2.6 m away
    sc = 0.35
    _charcot_bay(B, *_at(RS, tm, sc), _yin(tm))
    gx, gy = _at(16.9, tm, sc)
    B.thing("hydro_charcot", "machine", (gx, gy, 1.0), _yin(tm), what="charcot")
    B.spot("hydro_charcot", "stand", (gx, gy, 0.0), _yin(tm))
    _drain(B, *_at(16.9, tm, sc), yaw=tm)
    _charcot_desk(B, *_at(14.3, tm, sc), yaw=_yout(tm))
    nx_, ny_ = _at(13.55, tm, sc)
    B.spot("hydro_nurse", "work", (nx_, ny_, 0.0), _yout(tm))
    # the robe bench on the east partition (faces -theta), hooks above it, slippers under it
    bx, by = _at(15.75, th_e, -(0.07 + 0.2 + 0.03))
    bn = kit.bench(B, bx, by, yaw=th_e, w=1.3, kind="sauna")
    B.spot("hydro_robes", "seat", bn["seats"][0][:3], th_e)
    hx, hy = _at(15.75, th_e, -0.075)
    _robe_hooks(B, hx, hy, th_e)
    B.thing("hydro_robes", "board", (hx, hy, 1.5), th_e, topic="robes")
    for dr in (-0.3, 0.3):
        _slippers(B, *_at(15.75 + dr, th_e, -(0.07 + 0.2 + 0.03)), z=0.012, yaw=th_e)
    kit.pendant(B, *_at(15.4, tm, 0.35), CEIL, drop=1.2, kind="cone", light=True, lumens=900, radius=8)
    kit.poster(B, *_at(14.4, th_w, 0.075), yaw=_ytan(th_w), name="chart_anatomy", w=0.6, zc=1.9)

    # ============================================================================================ BAY 9: MASSAGE ROOM
    tm = TM[2]
    th_w, th_e = P[2], P[3]
    mt = _massage_table(B, *_at(15.45, tm, -0.15), yaw=tm)
    B.thing("massage_table", "bed", (mt["pos"][0], mt["pos"][1], 0.75), tm, height=0.75)
    sx_, sy_ = _at(15.0, tm, 0.7)
    kit.stool(B, sx_, sy_, 0.0, tm, mat="CT_PlasterBlue", h=0.5)
    B.spot("massage_masseur", "work", (sx_, sy_, 0.0), tm)
    # the shelf on the solid east end wall (faces -theta): towels, oils, the radio
    shx, shy = _at(15.2, th_e, -0.4)
    sh = kit.wall_shelf(B, shx, shy, yaw=th_e, w=1.5, zt=1.5, props=False)
    _towels(B, *_at(14.65, th_e, -0.4 - 0.11), z=1.5, yaw=th_e)
    kit.bottles(B, *_at(15.8, th_e, -0.4 - 0.11), z=1.5, yaw=th_e, n=3, seed=9)
    rx, ry = _at(15.2, th_e, -0.4 - 0.11)
    kit.radio(B, rx, ry, 1.5, yaw=th_e)
    bx_, by_ = _at(15.8, th_e, -0.4 - 0.11)
    B.thing("massage_shelf", "shelf", (bx_, by_, 1.55), th_e, topic="oils")
    B.thing("massage_radio", "machine", (rx, ry, 1.65), th_e, what="radio")
    kit.screen_divider(B, *_at(15.4, tm, -1.1), yaw=tm, mat="fabric_2")
    kit.plant(B, *_at(13.0, tm, 0.65), kind="ficus", pot="CT_TileWhite", h=1.4, seed=21)
    kit.pendant(B, *_at(15.4, tm, -0.15), CEIL, drop=1.2, kind="opal", light=True, lumens=800, radius=7)
    kit.poster(B, *_at(RS, tm, 0.9), yaw=_yin(tm), name="poster_sun_1", w=0.55, zc=1.9)


# ====================================================================================================== care pass
def _care(B):
    """Care pass (2026-12-22): the wing's procedure rooms dressed and lit (the inhalation room was dark and bare), a
    blue rubber runner along the courtyard side through the wing's doors, a waiting bench at the inhalation room's
    windows, the procedure timetable and the map of the health walks, a side table with mineral water between the
    inhalation chairs, a towel basket by the robe bench, a bathrobe and slippers in the massage room, posters of the
    coast; the treatment room's open vitrine got its glass top (the night radio, lamp, carafe and photo stood on air)."""
    kit = interior_kit
    P = PIERS_W
    TM = [(P[i] + P[i + 1]) / 2 for i in range(3)]
    # ---- the runner: from the inhalation room through both doors into the massage room (R 13.3, the doors' middle)
    ck.arc_runner(B.detail, CX, CY, 13.3, P[0] + _dth(1.3, 13.3), P[2] + _dth(1.3, 13.3), w=0.84, z=0.016,
                  mat="CT_Rubber", border="CT_PlasterBlue", bw=0.05, n=28)
    # ---- bay 7, the inhalation room
    tm = TM[0]
    bn = kit.bench(B, *pol(12.72, tm - _dth(0.05, 12.7)), yaw=_yout(tm), w=1.2, kind="park")
    kit.plant(B, *_at(13.3, P[0], 0.9), kind="fern", pot="CT_PlasterYellow", h=1.0, seed=41)
    kit.poster(B, *_at(13.75, P[0], 0.4), yaw=_ytan(P[0]), name="travel_4", w=0.42, zc=1.75)
    ck.timetable(B, *_at(14.85, P[1], -0.075), yaw=P[1], zc=1.55, w=1.0, h=0.78, cols=5, rows=6, head="CT_PlasterBlue",
                 seed=7)
    ck.route_map(B, *_at(16.25, P[1], -0.075), yaw=P[1], zc=1.5, w=0.78, h=0.56, seed=3)
    tx_, ty_ = _at(16.8, tm, 0.05)
    st = kit.table(B, tx_, ty_, yaw=_yin(tm), w=0.36, d=0.36, h=0.58, mat="CT_TileWhite", solid=False)
    _carafe(B, tx_ - 0.05, ty_, st["top"], _yin(tm))
    kit.glass(B, *_at(16.75, tm, 0.15), z=st["top"], yaw=0)
    # ---- bay 8, the hydro room: towels by the robe bench, a poster
    tm = TM[1]
    ck.towel_basket(B, *_at(14.75, P[2], -0.33), yaw=P[2])
    kit.poster(B, *_at(14.3, P[2], -0.075), yaw=P[2], name="travel_1", w=0.42, zc=1.7)
    # ---- bay 9, the massage room: a bathrobe on a hook, slippers by the table, a towel basket, a poster
    tm = TM[2]
    ck.white_coat(B, *_at(13.55, P[3], -0.4), yaw=P[3], zc=1.78, mat="CT_PlasterBlue")
    _slippers(B, *_at(14.55, tm, -0.5), z=0.012, yaw=_yin(tm))
    ck.towel_basket(B, *_at(14.0, P[3], -0.75), yaw=P[3], mat="CT_Wood")
    kit.poster(B, *_at(14.9, P[2], 0.075), yaw=_ytan(P[2]), name="travel_3", w=0.42, zc=1.75)
    # ---- the hall: wooden wainscot on both faces of the garden | dining partition (round the archway), sconces on it
    #      (decor, unlit) and on the lobby's tiled partition, plants hung from the winter garden's ceiling
    P1h = PIERS[1]
    ck.wainscot(B.detail, _at(12.42, P1h, 0.072), _at(17.55, P1h, 0.072), 0.0, h=1.05, gaps=[(1.5, 3.85)])
    ck.wainscot(B.detail, _at(17.55, P1h, -0.072), _at(12.42, P1h, -0.072), 0.0, h=1.05, gaps=[(1.3, 3.65)])
    for R in (13.55, 16.7):
        ck.sconce(B, *_at(R, P1h, 0.07), yaw=_ytan(P1h), zc=2.55, kind="tulip")
        ck.sconce(B, *_at(R, P1h, -0.07), yaw=P1h, zc=2.55, kind="tulip")
    for R in (13.4, 16.6):
        ck.sconce(B, *_at(R, PIERS[5], -0.07), yaw=PIERS[5], zc=2.6, kind="globe")
    g = (PIERS[0] + PIERS[1]) / 2
    for k, (R, da) in enumerate(((14.1, -2.6), (15.9, 1.9), (14.4, 3.4), (16.1, -3.3))):
        ck.hanging_pot(B, *pol(R, g + da), CEIL, drop=1.5 + 0.25 * (k % 2), pot=("CT_PlasterRed", "CT_TileWhite", "CT_PlasterYellow",
                                                                                   "CT_PlasterGreen")[k], seed=k)
    # ---- the treatment room's night corner: the glass top on the open vitrine
    th_t0, th_t1 = PIERS[6], PIERS[7]
    tc = (th_t0 + th_t1) / 2 - 0.2
    ck.glass_lid(B, *_at(16.9, tc, -1.15), z=1.0, yaw=_yin(tc), w=0.9, d=0.45)



def _leap(B, q):
    """Leap pass (2026-12-22, round 3): the lobby lounge becomes a warm resort salon and the dining hall a proper
    dining room. A board parquet laid in rings (dining hall, the lounge's courtyard half), a painted ceiling band and a
    moulded medallion over the lounge, silk lampshades over the dining tables (warm pools, the hall's opal globes turned
    down), swagged pelmets and full curtains on the salon's windows, a salon standard lamp lit by the sofa, cushions and
    a throw, palms in tubs, a gallery of seaside photographs over the archway and on the lobby wall, a sideboard with
    the good china under the still life, flowers on every table, the piano's corner (music open, a photo, a lamp)."""
    kit = interior_kit
    d = B.detail
    P = PIERS
    thl = -91.5
    # ---------------------------------------------------------------- floors: ring parquet in the dining hall and the lounge
    ck.parquet_sector(d, CX, CY, 12.47, 17.45, P[1] + 0.3, P[3], 0.004, seed=3)
    ck.parquet_sector(d, CX, CY, 12.47, 15.35, P[3], -86.2, 0.004, seed=4)
    # ---------------------------------------------------------------- ceiling: a warm band along both walls, roses, the medallion
    for (r0, r1) in ((12.75, 12.95), (17.0, 17.2)):
        ck.ring_band(d, CX, CY, r0, r1, P[1] + 0.4, -83.8, CEIL - 0.004, "CT_PlasterYellow")
    ck.ceiling_medallion(B, *pol(15.0, -92.0), CEIL, r=1.0)
    for th_ in (-110.0, -128.0, -80.0):
        ck.ceiling_rose(B, *pol(15.0, th_), CEIL, r=0.3)
    # ---------------------------------------------------------------- windows: full curtains and swagged pelmets
    pel = {1: ("CT_PlasterRed", 3.68), 2: ("CT_PlasterRed", 3.68), 4: ("CT_PlasterRed", 3.68),
           11: ("CT_PlasterYellow", 3.78), 12: ("CT_PlasterYellow", 3.78), 13: ("CT_PlasterYellow", 3.78)}
    for e, (mat, zt) in pel.items():
        pt, yw, L = _edge_pt(q, e, L_of(q, e) / 2)
        ck.pelmet(B, pt[0], pt[1], yaw=yw, w=L - 0.7, zt=zt + 0.16, mat=mat, trim="CT_PlasterYellow" if mat == "CT_PlasterRed" else "CT_PlasterRed",
                  swags=3, drop=0.34)
        if e in (1, 2, 11, 12, 13):                     # (not 4: the coat rack stands at its east end)
            kit.curtains(B, pt[0], pt[1], yaw=yw, w=L - 0.9, h=zt, mat="CT_PlasterPink" if e < 8 else "CT_TileWhite", open_=0.62)
    # ---------------------------------------------------------------- the lounge: lamp, cushions, a throw, palms, a side table
    sx, sy = pol(12.95, thl)
    ck.cushion_pair(B, *_at(13.05, thl, 0.0), z=0.44, yaw=_yout(thl), gap=0.95, mats=("CT_PlasterYellow", "CT_PlasterRed"))
    ck.standard_lamp(B, *pol(12.9, thl - _dth(1.75, 12.9)), yaw=0.0, shade="CT_PlasterYellow", fringe="CT_PlasterRed",
                     light=True, lumens=420, colour="#FFC080", radius=4.5)
    ths = (thl - _dth(1.2, 14.0), thl + _dth(1.2, 14.0))
    ck.throw(B, *_at(14.0, ths[1], 0.0), z=0.62, yaw=_yout(ths[1]) + 90, w=0.3, d=0.5, drop=0.18, mat="CT_PlasterBlue", stripe="CT_PlasterYellow")
    # ---------------------------------------------------------------- photographs of the seaside
    #   over the archway, dining face of the garden partition (faces +theta)
    wx, wy = _at(15.1, P[1], 0.075)
    ck.photo_frames(B, wx, wy, yaw=_ytan(P[1]), zc=3.35, w=2.3, cells=("travel_0", "tile_6", "screen_tv_sea", "travel_2", "poster_sun_2", "tile_9"),
                    seed=2)
    #   on the lobby's tiled partition between the board and the coat rack (faces -theta)
    wx, wy = _at(14.95, P[5], -0.075)
    ck.photo_frames(B, wx, wy, yaw=P[5], zc=1.75, w=1.1, cells=("poster_birds_1", "painting_portrait", "map_world"), seed=5, frame="CT_ConcreteDark")
    # ---------------------------------------------------------------- dining: the sideboard under the still life, flowers on the tables
    sbx, sby = _at(12.98, P[1], 0.075)
    sb = ck.sideboard(B, sbx, sby, yaw=_ytan(P[1]), w=1.0, d=0.42, h=0.86, seed=1)
    t_ = sb["top"]
    tx, ty = _tan(P[1])
    rx, ry = math.cos(math.radians(P[1])), math.sin(math.radians(P[1]))
    kit.table_lamp(B, sbx + tx * 0.2 - rx * 0.32, sby + ty * 0.2 - ry * 0.32, z=t_, yaw=_ytan(P[1]), shade="CT_PlasterRed")
    kit.vase(B, sbx + tx * 0.22 + rx * 0.3, sby + ty * 0.22 + ry * 0.3, z=t_, seed=8)
    kit.plates(B, sbx + tx * 0.22, sby + ty * 0.22, z=t_, yaw=P[1], n=5)
    for i, thd in enumerate((-117.0, -108.7, -100.2)):
        x, y = _at(14.9, thd, 0.18)
        kit.vase(B, x, y, z=0.75, seed=30 + i)
        ck.table_topper(B, *pol(14.9, thd), z=0.75, yaw=_yout(thd) + 45.0, s=0.72, cell=("fabric_4", "fabric_1", "fabric_4")[i])
    # ---------------------------------------------------------------- the piano corner in the winter garden
    th_g0 = P[0]
    t0 = _tan(th_g0)
    pxy = (pol(15.0, th_g0)[0] + t0[0] * 0.75, pol(15.0, th_g0)[1] + t0[1] * 0.75)
    rx, ry = math.cos(math.radians(th_g0)), math.sin(math.radians(th_g0))
    a_ = math.radians(_ytan(th_g0))
    bx_, by_ = -math.sin(a_) * -0.16, math.cos(a_) * -0.16          # the middle of the piano's top (local y -0.16)
    ux_, uy_ = math.cos(a_), math.sin(a_)                            # along the keyboard
    ck.photo_card(B, pxy[0] + bx_ - ux_ * 0.45, pxy[1] + by_ - uy_ * 0.45, 1.25, yaw=_ytan(th_g0) + 10)
    kit.vase(B, pxy[0] + bx_ + ux_ * 0.5, pxy[1] + by_ + uy_ * 0.5, z=1.25, seed=12)
    # ---------------------------------------------------------------- the wing's curved gallery of procedure rooms: blue
    #   pelmets over the courtyard windows (the runner walks under them), a pale blue ceiling band along the arc
    wo, wi, wpoly = _wing_polys()
    wq = inset_poly(wpoly, 0.4)
    for e in (4, 5, 6):
        pt, yw, L = _edge_pt(wq, e, L_of(wq, e) / 2)
        ck.pelmet(B, pt[0], pt[1], yaw=yw, w=L - 0.7, zt=3.94, mat="CT_PlasterBlue", trim="CT_TileWhite", swags=3, drop=0.3)
    for k in range(3):
        ck.ring_band(d, CX, CY, 12.75, 12.95, PIERS_W[k] + 0.6, PIERS_W[k + 1] - 0.6, CEIL - 0.004, "CT_PlasterBlue")
    # ---------------------------------------------------------------- light: the hall's opal globes turned down and warmer
    for lp in B.lamps:
        x, y, z = lp["pos"]
        th_ = math.degrees(math.atan2(y - CY, x - CX))
        R_ = math.hypot(x - CX, y - CY)
        if z > 3.0 and 14.5 < R_ < 15.5 and -130.0 < th_ < -88.0 and lp["lumens"] == 900:
            lp["lumens"], lp["colour"] = 520, "#FFD3A6"

def build(B):
    rnd = random.Random(1984)
    m = B.m
    cols = ["CT_PlasterBlue", "CT_PlasterYellow", "CT_PlasterRed", "CT_PlasterPink"]
    # ------------------------------------------------------------------ the ring body: 24 bays x 5 storeys
    bays = []
    for k in range(NB):
        th = -90.0 + 15.0 * k
        a = pol(R_BODY, th - HB)
        b = pol(R_TIP, th - HB + DELTA)
        c = pol(R_BODY, th + HB)
        ic, im, ia = pol(R_IN, th + HB), pol(R_IN, th), pol(R_IN, th - HB)
        bays.append(dict(th=th, a=a, b=b, c=c, ic=ic, im=im, ia=ia))
    for k, bay in enumerate(bays):
        a, b, c, ic, im, ia = (bay[x] for x in ("a", "b", "c", "ic", "im", "ia"))
        nxt = bays[(k + 1) % NB]
        poly = [a, b, c, ic, im, ia]
        m.face("CT_Roof", tri_orient_up(poly, ZT))
        m.face("CT_ConcreteDark", [(x, y, Z0) for x, y in tri_orient_up(poly, 0)[::-1]][::1] if False else
               [(x, y, Z0) for x, y, _ in tri_orient_up(poly, 0)][::-1])
        colr = cols[k % 4]
        wl = math.dist(bay["b"], bay["c"])
        for s in range(NS):
            z0, z1 = Z0 + s * STH, Z0 + (s + 1) * STH
            # the return wall a->b (painted) : closes the previous bay's balcony
            m.face(colr, [(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)])
            # the window face b->c
            hl = [(0.10 * wl, 0.60 * wl, z0 + 0.95, z0 + 2.45), (0.68 * wl, 0.86 * wl, z0 + 0.15, z0 + 2.5)]
            F = B.facade(b, c, z0, z1, "CT_Concrete", holes=hl, depth=0.3, back=False)
            fid = "%d-%02d" % (s + 1, k + 1)
            B.flat(fid, storey=s + 1, beds=rnd.choice((1, 2, 2)), door=(*pol(R_IN + 1.6, bay["th"]), z0 + 0.1), entrance="main")
            B.facade_window(F, *hl[0], flat=fid, cols=2, rows=1, inset=0.2)
            B.facade_window(F, *hl[1], flat=fid, cols=1, rows=1, inset=0.2)
            # inner (courtyard) arc: two chords with a corridor window
            for (p0, p1) in ((ic, im), (im, ia)):
                Lh = math.dist(p0, p1)
                F2 = B.facade(p0, p1, z0, z1, "CT_Concrete", holes=[(Lh / 2 - 0.4, Lh / 2 + 0.4, z0 + 1.0, z0 + 2.1)], depth=0.3, back=False)
                B.facade_window(F2, Lh / 2 - 0.4, Lh / 2 + 0.4, z0 + 1.0, z0 + 2.1, kind="stair", inset=0.15)
            # balcony: the triangle b, c, b' with its slab and railing
            tb = nxt["b"]
            zs = z0
            tri = [b, c, tb]
            area = sum(tri[i][0] * tri[(i + 1) % 3][1] - tri[(i + 1) % 3][0] * tri[i][1] for i in range(3))
            T = tri if area > 0 else tri[::-1]
            m.face("CT_Concrete", [(x, y, zs) for x, y in T])
            m.face("CT_ConcreteDark", [(x, y, zs - 0.25) for x, y in T[::-1]])
            # the outer edge b -> b' (facing out): CCW order of the triangle gives the outward direction
            for i in range(3):
                p, q = T[i], T[(i + 1) % 3]
                if (p, q) in ((b, tb), (tb, b)):
                    m.face("CT_Concrete", [(p[0], p[1], zs - 0.25), (q[0], q[1], zs - 0.25), (q[0], q[1], zs), (p[0], p[1], zs)])
            B.railing([b, tb], zs, h=1.05, mat="CT_SteelWhite", post=1.4)
        # roof crown: a low coloured parapet on the window face and the tip
        for (p, q, mat) in ((a, b, colr), (b, c, "CT_ConcreteWhite")):
            L = math.dist(p, q)
            ux, uy = (q[0] - p[0]) / L, (q[1] - p[1]) / L
            nx, ny = uy, -ux                       # outward
            d = 0.25
            quad = [(p[0], p[1]), (q[0], q[1]), (q[0] - nx * d, q[1] - ny * d), (p[0] - nx * d, p[1] - ny * d)]
            m.face(mat, [(p[0], p[1], ZT), (q[0], q[1], ZT), (q[0], q[1], ZT + 0.7), (p[0], p[1], ZT + 0.7)])
            m.face(mat, [(q[0] - nx * d, q[1] - ny * d, ZT), (p[0] - nx * d, p[1] - ny * d, ZT),
                         (p[0] - nx * d, p[1] - ny * d, ZT + 0.7), (q[0] - nx * d, q[1] - ny * d, ZT + 0.7)])
            m.face(mat, [(x, y, ZT + 0.7) for x, y in (quad[0], quad[1], quad[2], quad[3])][::-1] if False else
                   [(quad[0][0], quad[0][1], ZT + 0.7), (quad[1][0], quad[1][1], ZT + 0.7), (quad[2][0], quad[2][1], ZT + 0.7), (quad[3][0], quad[3][1], ZT + 0.7)])
    # ------------------------------------------------------------------ podium
    # solid sectors outside the hall (hall = angles -135 .. -45)
    def sector(t0, t1, nseg):
        angs = [t0 + (t1 - t0) * i / nseg for i in range(nseg + 1)]
        outer = [pol(R_P, t) for t in angs]
        inner = [pol(R_IN, t) for t in angs]
        for i in range(nseg):
            (ax, ay), (bx, by) = outer[i], outer[i + 1]
            m.face("CT_Tile", [(ax, ay, 0), (bx, by, 0), (bx, by, Z0), (ax, ay, Z0)])
            (ax, ay), (bx, by) = inner[i + 1], inner[i]
            m.face("CT_Concrete", [(ax, ay, 0), (bx, by, 0), (bx, by, Z0), (ax, ay, Z0)])
    sector(WING_END, 225.0, 31)                 # the solid podium starts after the hydrotherapy wing
    # ground hall, sector -135..-45
    ang = [-135.0 + 90.0 * i / 7 for i in range(8)]
    outer = [pol(R_P, t) for t in ang]
    inner = [pol(R_IN, t) for t in ang][::-1]
    hall = outer + inner                       # CCW
    nh = len(hall)
    t = 0.4
    holes = {}
    for i in range(7):
        L = math.dist(outer[i], outer[i + 1])
        holes[i] = [(1.1, 3.1, 0.0, 2.6)] if i == 3 else [(0.45, L - 0.45, 0.5, 3.7)]
    holes[7] = [(R_P - DOOR_R1, R_P - DOOR_R0, 0.0, DOOR_Z)]      # east end wall: the doorway into the wing (a radial wall)
    for j in range(7):
        i = 8 + j
        L = math.dist(hall[i], hall[(i + 1) % nh])
        holes[i] = [(0.4, L - 0.4, 0.3, 3.8)]
    q = inset_poly(hall, t)
    for i in range(nh):
        p0, p1 = hall[i], hall[(i + 1) % nh]
        hl = holes.get(i, [])
        F = B.facade(p0, p1, 0.0, Z0, "CT_ConcreteWhite", holes=hl, depth=t, back=False)
        L = F.length
        for hi, h in enumerate(hl):
            if i in (3, 7):
                continue
            B.facade_window(F, h[0], h[1], h[2], h[3], kind="public", cols=2 if i < 8 else 1, rows=1, inset=0.15)
        # inner skin
        Fi = Facade(q[(i + 1) % nh], q[i])
        Li = Fi.length
        ih = [(max(0.0, Li - h[1] * Li / L), min(Li, Li - h[0] * Li / L), h[2], h[3]) for h in hl]
        if i == 7:
            ih = [_skin_hole(q, 7, PIERS_W[0], DOOR_R0, DOOR_R1, 0.0, DOOR_Z)]
        mi = Mesh()
        wall_with_holes(mi, "CT_Interior", Li, 0.0, Z0, ih)
        m.extend(Fi.apply(mi))
    prism(m, "CT_Floor", hall, -0.3, 0.0, top=True, bottom=True, side_mat="CT_ConcreteDark")
    m.face("CT_Interior", [(x, y, Z0 - 0.01) for x, y in q][::-1])
    ex, ey = pol(R_P, -90.0)
    B.entrance("main", (ex, ey, 0.0), 0.0, width=2.4, height=2.6, leaves=2, kind="street")
    # the threshold: a stone step-flat 4 m wide from the grounds' forecourt slabs (tools/public_spaces.py
    # sanatorium_grounds, to y 6) to the door, 4 cm up like them
    box(m, "CT_Stone", ex - 2.0, ex + 2.0, ey - 2.15, ey - 0.08, 0.0, 0.04)
    _hydro_wing(B)                              # before the hall's furnishing: its kit.check covers the wing too
    _furnish_hall(B, hall, t)
    _care(B)
    _leap(B, q)
    _dress(B)
    # ------------------------------------------------------------------ struts under some balcony tips
    for k in range(0, NB, 3):
        th = bays[k]["th"] - HB + DELTA
        top = pol(R_TIP - 0.5, th)
        bot = pol(R_P + 0.7, th)
        beam(m, "CT_Concrete", (bot[0], bot[1], 0.0), (top[0], top[1], Z0 - 0.7), 0.9, -0.2, 0.2)
    # ------------------------------------------------------------------ the grounds: benches by the ring
    # two outside the procedures wing (bays 7-9) and two on the dining side, past the balcony tips, looking out over the
    # grounds between the birches of tools/public_spaces.py sanatorium_grounds (R 26.8 at -38/-24/-10 and -142/-156/-170)
    for k, th in enumerate((-31.0, -17.0, -149.0, -163.0)):
        bx, by = pol(24.6, th)
        bn = interior_kit.bench(B, bx, by, yaw=_yout(th), w=1.6, kind="park")
        B.spot("grounds_bench_%d" % (k + 1), "bench", (*bn["seats"][0][:2], 0.0), _yout(th))
    # ------------------------------------------------------------------ courtyard: lawn, fountain
    # (its nine trees, once a wooden post under a green octagon each, are procedural trees now: tools/public_spaces.py
    # sanatorium_grounds plants them on this lawn at R 7 round the fountain, with the grounds outside)
    prism(m, "CT_Grass", ring(CX, CY, R_IN - 0.05, 40), 0.0, 0.08, top=True, bottom=False)
    prism(m, "CT_Stone", ring(CX, CY, 3.2, 24), 0.08, 0.55, top=True)
    prism(m, "CT_TileWhite", ring(CX, CY, 2.7, 24), 0.55, 0.58, top=True)
    prism(m, "CT_Stone", ring(CX, CY, 0.45, 12), 0.58, 1.9, top=True)
    prism(m, "CT_Stone", ring(CX, CY, 1.1, 16), 1.9, 2.1, top=True)
    # ------------------------------------------------------------------ roof extras: stair cap, courtyard-side rail
    for k in range(0, NB, 4):
        x, y = pol(15.5, bays[k]["th"])
        box(m, "CT_ConcreteWhite", x - 1.2, x + 1.2, y - 1.2, y + 1.2, ZT, ZT + 2.2)
    B.footprint = ring(CX, CY, R_TIP, 48)
    B.height = ZT + 2.2
    B.note("120 flats (5 storeys x 24 bays); hall sector -135..-45 deg enterable + the hydrotherapy wing -45..-6.43 deg "
           "(inhalation room, hydro room, massage room; doorway from the treatment room); entrance at (0, 8)")


# ------------------------------------------------------------------------------------------------ round 9: light by time of day
# Only the lamps' lumens / colour / radius change (no lamp added, moved or removed; kinds unchanged): see _r9lightkit.
import _r9lightkit as _r9lk  # noqa: E402

R9_LIGHT = [
    # the hall round the reception: three 900 lm lights blew the white walls and curtains out, and the sanatorium is
    # open all night (they burn at 2 a.m. too): lower and a shade warmer
    (2.605, 11.228, 3.29, 420, "#FFD2A0", None, "reception"),
    (6.141, 12.534, 3.39, 480, "#FFD2A0", None, "hall"),
    (9.436, 14.083, 3.29, 520, "#FFD2A0", None, "hall"),
]


_build_r8 = build


def build(B):
    _build_r8(B)
    _r9lk.retune(B, R9_LIGHT)
