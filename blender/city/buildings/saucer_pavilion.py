"""Saucer cafe: a round concrete saucer (22 m, lens-shaped edge) lifted 3.3 m on a ring of ten slanted legs; the rim
is a continuous band of glazing, the café hall is inside. An ORIGINAL design in the spirit of 1970s Kyiv's
"flying saucer" pavilion (not a copy): here the saucer is lifted on splayed legs, a glass tunnel + a glazed
spiral-stair core in the middle lead up through the closed underside into the hall.

Plot 26 x 26 m, 10 m high. Saucer centre (0, 13). Z: ground 0, saucer underside 3.3-4.0, hall floor 4.3, glass band
4.3-7.35, domed roof 7.35-9.7, lantern 9.95.
Enterable:
  * street entrance "main" (double door, 1.8 m) into a 3.3 m wide glazed entrance pavilion (ground level), which
    opens into the glass stair core (r 2.3): a spiral stair of 26 steps (rise 0.165, going 0.3 at mid radius)
    climbing 4.3 m round a concrete column and exiting onto the hall floor;
  * the café hall (r 10.5, floor CT_Floor, walls = the glass band, ceiling CT_Interior): 12 round tables with 2-3
    seats each, a curved bar counter with stools (spots "counter" for the customers' side, 2 "work" baristas behind
    it), a kitchen corner behind a partition (1 "work" cook), pendant lamps, glass railing-free stair well with a
    steel railing.
Spots: 11 tables ("table" + "seat"), bar "counter", 5 stools ("seat"), 3 "work", 2 "view" + ice-cream/lounge/telescope.
Furnished with interior_kit: tables+chairs, lounge, jukebox, ice-cream counter, telescope, 28 things.
Leap pass (2026-12-22, _leap() with the private pieces of _cafekit.py): terrazzo with brass lines inside, a parquet ring
under the window tables, a red runner from the stair to the bar, cloths and flowers on the tables, banquettes and drapes
along the glass, a blue ceiling band with wooden ribs, the bar as the warm heart (glowing front, canopy, one warm lamp),
one low pendant (a light pool) over every table instead of the even ring of lights.
Ideas for later: an outdoor terrace ring on the plaza, awnings, a kiosk window, neon sign on the lantern.
Kit wishes: a revolve helper (done here: revolve()), curved glazing cards (a card per facet is used).
"""
import math
import os
import random

from citykit import box, prism, ring, ribbon_wall, Mesh
from _furn1 import rbox, cyl, blob, goods_row
import furn_int3 as fu
import interior_kit as kit
import dress_kit as dk
import night_kit as nk
import _shopkit as sk
import _cafekit as ck

INFO = {
    "name_ru": "Кафе «Летающая тарелка»", "name_en": "Saucer Café",
    "style": "late-Soviet experimental modernism", "use": "public",
    "inspired_by": "1970s Kyiv 'flying saucer' pavilion and Soviet space-age café architecture; "
                   "here a lens-shaped saucer on splayed legs with a spiral glazed core",
}

CX, CY = 0.0, 13.0
R_GLASS = 10.5
Z_FLOOR = 4.3
Z_CEIL = 7.35
N = 48
CORE_R = 2.3
_TBL = []        # the round tables of the hall (centre, chair angle, seats): where the dressing goes
_ANCH = {}


def P(r, a_deg, z=0.0):
    a = math.radians(a_deg)
    return (CX + r * math.cos(a), CY + r * math.sin(a), z)


def _switch(B, x, y, yaw, z, tid, scope="room"):
    """A wall light switch: a small white plate with a rocker at height z on the wall at (x, y), facing yaw."""
    fr = fu.Fr(x, y, yaw)
    fu.lbox(B.detail, "CT_SteelWhite", fr, -0.04, 0.04, 0.0, 0.012, z - 0.06, z + 0.06)
    fu.lbox(B.detail, "CT_Steel", fr, -0.012, 0.012, 0.012, 0.02, z - 0.025, z + 0.03)
    B.thing(tid, "machine", fr.p(0.0, 0.03, z), yaw, what="switch", switch=scope)


def _checkers(B, x, y, z, yaw=0.0):
    """[prop] A draughts board (0.34 m, green with white squares) with a few men mid-game, lying on a table top at z."""
    fr = fu.Fr(x, y, yaw)
    s = 0.04
    fu.lbox(B.detail, "CT_PlasterGreen", fr, -4 * s - 0.01, 4 * s + 0.01, -4 * s - 0.01, 4 * s + 0.01, z, z + 0.012)
    for i in range(8):
        for j in range(8):
            if (i + j) % 2 == 0:
                fu.lbox(B.detail, "CT_SteelWhite", fr, -4 * s + i * s, -3 * s + i * s, -4 * s + j * s, -3 * s + j * s, z + 0.012, z + 0.014)
    for k, (i, j, red) in enumerate(((1, 1, 1), (3, 1, 1), (2, 2, 1), (5, 3, 1), (4, 4, 0), (6, 6, 0), (1, 5, 0), (3, 5, 0))):
        px, py = fr.p(-4 * s + (i + 0.5) * s, -4 * s + (j + 0.5) * s)[:2]
        fu.cyl(B.detail, "CT_PlasterRed" if red else "CT_Steel", px, py, z + 0.014, z + 0.03, 0.016, segs=8, top=True)


def _dominoes(B, x, y, z, yaw=0.0):
    """[prop] A short snake of dominoes laid out on a table top at z (white tiles with a dark centre line, 0.04 x 0.08)."""
    fr = fu.Fr(x, y, yaw)
    for u, w, rot in ((-0.16, 0.0, 0), (-0.08, 0.0, 0), (0.0, 0.0, 0), (0.06, 0.05, 90), (0.1, 0.12, 0), (0.1, 0.2, 0), (0.05, 0.27, 90)):
        f = fu.Fr(*fr.p(u, w)[:2], yaw + rot)
        fu.lbox(B.detail, "CT_SteelWhite", f, -0.02, 0.02, -0.04, 0.04, z, z + 0.01)
        fu.lbox(B.detail, "CT_Steel", f, -0.019, 0.019, -0.002, 0.002, z + 0.0095, z + 0.0105)


def yaw_to(a, b):
    """yaw (deg; 0 faces -y, 90 faces +x) of someone at a looking at b."""
    return math.degrees(math.atan2(b[0] - a[0], -(b[1] - a[1])))


def _ceil_z(r):
    """Height of the hall's ceiling (the underside of the dome) at radius r."""
    if r <= 5.0:
        return 9.2 - (9.2 - 8.85) * r / 5.0
    return 8.85 - (8.85 - Z_CEIL) * (r - 5.0) / (R_GLASS - 5.0)


def revolve(m, prof, mats, n=N):
    """Revolve the closed profile [(r, z)] (counter-clockwise in the r-z plane, r to the right) about the vertical
    axis through (CX, CY). mats[i] is the material of the edge prof[i] -> prof[i+1]."""
    k = len(prof)
    for i in range(k):
        (r0, z0), (r1, z1) = prof[i], prof[(i + 1) % k]
        if r0 < 1e-6 and r1 < 1e-6:
            continue
        for s in range(n):
            a0, a1 = 360.0 * s / n, 360.0 * (s + 1) / n
            pts = [P(r0, a0, z0), P(r0, a1, z0), P(r1, a1, z1), P(r1, a0, z1)]
            if r0 < 1e-6:
                pts = [pts[0], pts[2], pts[3]]
            elif r1 < 1e-6:
                pts = [pts[0], pts[1], pts[2]]
            m.face(mats[i], pts)


def convex_solid(m, mat, pts8):
    """pts8: 8 points of a (possibly sheared) box: bottom 4 (CCW from above) then top 4 above them. Faces out."""
    b, t = pts8[:4], pts8[4:]
    c = tuple(sum(p[i] for p in pts8) / 8 for i in range(3))

    def out(pts):
        a, bb, cc = pts[0], pts[1], pts[2]
        u = (bb[0] - a[0], bb[1] - a[1], bb[2] - a[2])
        v = (cc[0] - a[0], cc[1] - a[1], cc[2] - a[2])
        n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        fc = tuple(sum(p[i] for p in pts) / len(pts) for i in range(3))
        if sum(n[i] * (fc[i] - c[i]) for i in range(3)) < 0:
            pts = pts[::-1]
        m.face(mat, pts)
    out(list(b))
    out(list(t))
    for i in range(4):
        out([b[i], b[(i + 1) % 4], t[(i + 1) % 4], t[i]])


def arc_pts(r, a0, a1, n):
    return [P(r, a0 + (a1 - a0) * i / n, 0)[:2] for i in range(n + 1)]


def arc_band(m, mat, r0, r1, a0, a1, z0, z1, n=None, top_mat=None):
    """A curved wall/counter between radii r0<r1 and angles a0<a1 (deg), z0..z1, closed."""
    n = n or max(2, int(abs(a1 - a0) / 6))
    outer = arc_pts(r1, a0, a1, n)
    inner = arc_pts(r0, a1, a0, n)
    poly = outer + inner                       # CCW
    prism(m, top_mat or mat, poly, z0, z1, top=True, bottom=False, side_mat=mat)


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


def _tp(ti, j, r, off=0.0):
    """A point on table ti at radius r, at the gap between two chairs (j-th gap), off degrees along."""
    t = _TBL[ti]
    ang = math.radians(t["a"] + 360.0 * (j + 0.5) / t["ns"] + off)
    return t["c"][0] + r * math.cos(ang), t["c"][1] + r * math.sin(ang), t["top"], math.degrees(ang)


def _dress(B, zf):
    """Today's paper, what the breakfast and lunch crowds left, wet umbrellas, coats, a towel, flowers on holidays."""
    open_ = dict(hours=(7, 21), open=True)     # open=True: not on the tables while the chairs are up (city_night)
    for sid, tabs in (("paper_a", (0, 3, 6)), ("paper_b", (1, 4, 9)), ("paper_c", (7, 10))):
        with B.dress(sid, chance=0.7, **open_):
            for ti in tabs:
                x, y, z, a = _tp(ti, 1, 0.17)
                kit.newspaper(B, x, y, z, a * 1.7 % 360, seed=ti + 40)
    for sid, hrs, ch, tabs in (("after_breakfast_a", (9.5, 11), 0.8, (0, 4, 7, 9)),
                               ("after_breakfast_b", (9.5, 11), 0.6, (1, 3, 5, 10)),
                               ("after_lunch_a", (14, 16), 0.75, (2, 6, 8)),
                               ("after_lunch_b", (14, 16), 0.6, (0, 5, 9, 10))):
        with B.dress(sid, hours=hrs, chance=ch):
            for ti in tabs:
                x, y, z, a = _tp(ti, 0, 0.27)
                dk.plate_crumbs(B, x, y, z, a + 90.0, seed=ti)
                x2, y2, z2, a2 = _tp(ti, 0, 0.27, 32.0)
                kit.cup(B, x2, y2, z2, a2)
    with B.dress("book_left", hours=(10, 20), chance=0.5):
        x, y, z, a = _tp(7, 0, 0.22)
        dk.book_face_down(B, x, y, z, a + 20.0, seed=3)
    # a trace of a visit (docs/city_dress.md "Traces of a visit"): somebody's coffee hour left on table 2 for a while after
    # they went, their glass of tea, the paper they read, their reading glasses forgotten
    jg = 2 if _TBL[2]["ns"] > 2 else 1
    with B.dress("coffee_left", visit=("coffee", "eat_out"), keep=1.5, open=True):
        x, y, z, a = _tp(2, jg, 0.36, 35.0)
        dk.tea_in_holder(B, x, y, z, a)
        x, y, z, a = _tp(2, jg, 0.1)
        kit.newspaper(B, x, y, z, a + 70.0, seed=61)
        x, y, z, a = _tp(2, jg, 0.34, -30.0)
        dk.spectacles(B, x, y, z, a + 20.0)
    with B.dress("holiday_flowers", festival="any", open=True):     # off the tables when the chairs go up (city_night)
        for ti in (0, 3, 6, 9):
            kit.vase(B, _TBL[ti]["c"][0], _TBL[ti]["c"][1], _TBL[ti]["top"], 0.0, seed=ti + 50)
    # rain: a wet mat, a stand and an open umbrella in the glass tunnel, a stand by the coat rail upstairs
    with B.dress("door_rain", weather=("rain", "wet")):
        dk.doormat_wet(B, 0.0, 2.0, 0.03, 0.0, w=1.0)
        dk.umbrella_stand(B, 1.3, 2.3, 0.03, 0.0, n=3, seed=1)
        dk.umbrella_open(B, -0.75, 3.55, 0.03, 30.0, seed=2)     # clear of the vestibule glass (dress audit)
        if "rack" in _ANCH:
            rx, ry, rz, ryaw, rw = _ANCH["rack"]
            ux, uy = rx + 0.9 * math.cos(math.radians(ryaw)), ry + 0.9 * math.sin(math.radians(ryaw))
            if _free(B, ux, uy, 0.3, zf):
                dk.umbrella_stand(B, ux, uy, zf, 0.0, n=2, seed=5)
    if "rack" in _ANCH:
        rx, ry, rz, ryaw, rw = _ANCH["rack"]
        with B.dress("coats_cold", season="cold_months"):
            dk.coats_on_rail(B, rx, ry, rz, ryaw, w=rw, share=0.85, season="winter", seed=2)
    # the cleaner's hour before the doors open (7..8): the floor between the tables half mopped, the bucket by it
    with B.dress("night_cleaner", hours=(7, 10), open=False):
        best = None
        for r_ in (6.6, 7.0, 6.2, 7.4):
            for a_ in range(0, 360, 6):
                if 40 <= a_ <= 140:
                    continue                    # behind the bar: the guests' side is what gets mopped first
                x, y, _ = P(r_, a_)
                gap = min(math.hypot(x - t["c"][0], y - t["c"][1]) for t in _TBL)
                if gap > 1.25 and _free(B, x, y, 0.9, zf) and (best is None or gap > best[0]):
                    best = (gap, x, y, a_)
        if best:
            _, x, y, a_ = best
            nk.wet_floor(B, x, y, zf + 0.014, a_ + 90.0, w=1.8, d=1.2, seed=4)    # over the wooden ring band
            bx, by, _ = P(math.hypot(x - CX, y - CY) + 0.2, a_ + 7.0)
            nk.mop_bucket(B, bx, by, zf, a_ + 20.0, seed=4)
    # the guests' things while the café is open (interiors pass 2026-12-22): a cardigan over a chair back, shopping from
    # the Univermag at a chair's foot, a granny's trolley bag parked by the lounge
    with B.dress("guests_things", hours=(10, 20), open=True):
        for ti, si, mat in ((1, 0, "CT_PlasterPink"), (5, 1, "CT_PlasterBlue"), (9, 0, "CT_PlasterYellow")):
            seats = _TBL[ti]["seats"]
            if not seats:
                continue
            sx, sy, sz, syw = seats[min(si, len(seats) - 1)]
            a = math.radians(syw)
            sk.cardigan(B, sx - math.sin(a) * 0.21, sy + math.cos(a) * 0.21, zf + 0.86, syw, mat=mat, w=0.34, hang=0.3)
        for ti, si in ((3, 1), (7, 0)):
            seats = _TBL[ti]["seats"]
            sx, sy, sz, syw = seats[min(si, len(seats) - 1)]
            a = math.radians(syw + 90.0)
            sk.paper_bag(B, sx + math.sin(a) * 0.38, sy - math.cos(a) * 0.38, zf, syw + 20.0, fill="CT_Leaf" if ti % 2 else None,
                         seed=ti)
        tq = P(7.15, 240.0, zf)
        sk.shopping_trolley(B, tq[0], tq[1], zf, 250.0, mat="CT_PlasterRed")
    with B.dress("towel_summer", season="summer", weather=("warm", "clear")):
        for ti, si in ((3, 0), (8, 1)):
            sx, sy, sz, syaw = _TBL[ti]["seats"][min(si, len(_TBL[ti]["seats"]) - 1)]
            dk.towel_hat(B, sx, sy, sz + 0.45 if sz < zf + 0.2 else sz, syaw, seed=ti)


def build(B):
    rnd = random.Random(1974)
    m, d = B.m, B.detail

    # -------------------------------------------------------------- the saucer shell
    lower = [(CORE_R, 3.3), (6.0, 3.35), (9.6, 3.6), (11.0, 4.0), (11.2, 4.15), (R_GLASS, Z_FLOOR), (CORE_R, Z_FLOOR)]
    lmat = ["CT_ConcreteDark", "CT_ConcreteDark", "CT_ConcreteDark", "CT_ConcreteDark", "CT_ConcreteWhite",
            "CT_Floor", "CT_Interior"]
    revolve(m, lower, lmat)
    upper = [(0.0, 9.2), (5.0, 8.85), (R_GLASS, Z_CEIL), (11.3, Z_CEIL), (11.3, 7.65), (9.0, 8.5), (5.0, 9.3), (0.0, 9.7)]
    umat = ["CT_Interior", "CT_Interior", "CT_ConcreteDark", "CT_ConcreteWhite", "CT_ConcreteWhite",
            "CT_ConcreteWhite", "CT_ConcreteWhite", "CT_ConcreteWhite"]
    revolve(m, upper, umat)
    # lantern on the crown
    lp = [(0.0, 9.7), (0.9, 9.7), (0.9, 9.95), (0.0, 9.95)]
    revolve(m, [(0.0, 9.7), (0.9, 9.7), (0.9, 9.95), (0.0, 9.95)], ["CT_Steel", "CT_Steel", "CT_Steel", "CT_Steel"], n=12)
    # neon band on the roof fascia
    rp = ring(CX, CY, 11.33, N)
    ribbon_wall(d, "CT_Neon", rp + [rp[0]], 7.40, 7.58)

    # glass band: a card per facet
    for s in range(N):
        a0, a1 = 360.0 * s / N, 360.0 * (s + 1) / N
        p0, p1 = P(R_GLASS, a0), P(R_GLASS, a1)
        B.window([(p0[0], p0[1], Z_FLOOR), (p1[0], p1[1], Z_FLOOR), (p1[0], p1[1], Z_CEIL), (p0[0], p0[1], Z_CEIL)],
                 kind="public", inset=0.06, rows=2, frame=0.05)

    # legs: ten splayed posts
    for i in range(10):
        a = 36.0 * i + 18
        ur = (math.cos(math.radians(a)), math.sin(math.radians(a)))
        ut = (-ur[1], ur[0])
        hw, hr = 0.45, 0.28
        c0 = (CX + 7.0 * ur[0], CY + 7.0 * ur[1])
        c1 = (CX + 9.0 * ur[0], CY + 9.0 * ur[1])
        pts = []
        for (cc, z, sc) in ((c0, 0.0, 1.0), (c1, 3.75, 0.8)):
            for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                pts.append((cc[0] + ut[0] * hw * sx * sc + ur[0] * hr * sy * sc,
                            cc[1] + ut[1] * hw * sx * sc + ur[1] * hr * sy * sc, z))
        convex_solid(m, "CT_Concrete", pts)
        box(m, "CT_ConcreteDark", c0[0] - 0.7, c0[0] + 0.7, c0[1] - 0.7, c0[1] + 0.7, 0.0, 0.0) if False else None
        pad = [(c0[0] + ut[0] * 0.8 * sx + ur[0] * 0.55 * sy, c0[1] + ut[1] * 0.8 * sx + ur[1] * 0.55 * sy)
               for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        prism(m, "CT_ConcreteDark", pad, 0.0, 0.25, top=True)

    # plaza disc
    prism(m, "CT_Paving", ring(CX, CY, 12.4, 48), 0.0, 0.06, top=True)

    # -------------------------------------------------------------- the glazed core with the spiral stair
    nf = 24
    for s in range(nf):
        a0, a1 = 360.0 * s / nf, 360.0 * (s + 1) / nf
        if 225 - 1e-6 <= a0 and a1 <= 315 + 1e-6:
            continue                                   # the opening to the entrance tunnel
        p0, p1 = P(CORE_R, a0), P(CORE_R, a1)
        B.window([(p0[0], p0[1], 0.06), (p1[0], p1[1], 0.06), (p1[0], p1[1], 3.3), (p0[0], p0[1], 3.3)],
                 kind="public", inset=0.0, rows=3, frame=0.05)
    prism(m, "CT_Concrete", ring(CX, CY, 0.5, 12), 0.0, Z_FLOOR, top=False, bottom=False)
    nst = 26
    rs = Z_FLOOR / nst
    dang = 360.0 / nst
    a_start = 290.0
    for i in range(nst):
        a0 = a_start + i * dang
        a1 = a0 + dang + 0.9
        poly = [P(0.45, a0)[:2], P(2.27, a0)[:2]] + [P(2.27, a0 + (a1 - a0) * j / 2)[:2] for j in range(1, 3)] + \
               [P(0.45, a1)[:2]]
        zt = (i + 1) * rs
        prism(m, "CT_Concrete", poly, zt - 0.2, zt, top=True, bottom=True)
    # stairwell railing round the hole, open where the stair exits (angles 250..290)
    rp = [P(CORE_R - 0.06, 290 + (320.0) * i / 24)[:2] for i in range(25)]
    B.railing(rp, Z_FLOOR, h=1.0, mat="CT_Steel", post=1.5)
    # core bottom threshold ring
    prism(m, "CT_ConcreteDark", ring(CX, CY, CORE_R + 0.25, 24), 0.0, 0.12, top=True)

    # -------------------------------------------------------------- entrance tunnel
    hx = CORE_R * math.sin(math.radians(45))             # half width where the tunnel meets the core
    yj = CY - CORE_R * math.cos(math.radians(45))
    y0 = 1.2
    xl, xr = -hx, hx
    # side walls (glass in a concrete frame), front wall with the door
    side_len = yj - y0
    for p0, p1, L, holes in (
            ((xl, y0), (xr, y0), 2 * hx, [(0.9, 2 * hx - 0.9, 0.0, 2.35)] if False else
             [((2 * hx - 1.8) / 2, (2 * hx + 1.8) / 2, 0.0, 2.3), (0.15, (2 * hx - 1.8) / 2 - 0.12, 0.3, 2.6),
              ((2 * hx + 1.8) / 2 + 0.12, 2 * hx - 0.15, 0.3, 2.6)]),
            ((xr, y0), (xr, yj), side_len, [(0.5, 3.1, 0.3, 2.65), (3.5, 6.1, 0.3, 2.65), (6.5, side_len - 0.4, 0.3, 2.65)]),
            ((xl, yj), (xl, y0), side_len, [(0.4, side_len - 6.5, 0.3, 2.65), (side_len - 6.1, side_len - 3.5, 0.3, 2.65),
                                            (side_len - 3.1, side_len - 0.5, 0.3, 2.65)])):
        F = B.facade(p0, p1, 0.0, 2.9, "CT_ConcreteWhite", holes=holes, depth=0.22, back=True)
        for h in holes:
            if h[2] > 0.1:
                B.facade_window(F, h[0], h[1], h[2], h[3], kind="public", cols=max(1, int((h[1] - h[0]) / 1.3)), rows=1,
                                inset=0.10)
    # transom over the door
    prism(m, "CT_Concrete", [(xl - 0.3, y0 - 0.5), (xr + 0.3, y0 - 0.5), (xr + 0.3, yj), (xl - 0.3, yj)], 2.9, 3.15,
          top=True, bottom=True)
    m.face("CT_Floor", [(xl, y0, 0.03), (xr, y0, 0.03), (xr, yj, 0.03), (xl, yj, 0.03)])
    B.entrance("main", (0.0, y0, 0.0), 0.0, width=1.8, height=2.3, kind="street", leaves=2)
    _switch(B, xr - 0.22, y0 + 3.3, 270.0, 1.2, "light_switch_lobby", "room")      # on the pier between the tunnel's windows

    # -------------------------------------------------------------- the hall: bar, kitchen, tables
    zf = Z_FLOOR
    # bar counter (curved), with a wooden top
    arc_band(m, "CT_Concrete", 5.8, 6.6, 50, 130, zf, zf + 1.05, top_mat="CT_WoodLight")
    # back bar / shelf units along the kitchen partition
    arc_band(m, "CT_Interior", 7.9, 8.2, 52, 86, zf, zf + 2.9)
    arc_band(m, "CT_Interior", 7.9, 8.2, 94, 128, zf, zf + 2.9)
    # kitchen side walls (radial)
    for a in (52, 128):
        ca, sa = math.cos(math.radians(a)), math.sin(math.radians(a))
        n_ = (-sa, ca)
        pa = (CX + 8.2 * ca, CY + 8.2 * sa)
        pb = (CX + (R_GLASS - 0.05) * ca, CY + (R_GLASS - 0.05) * sa)
        t = 0.08
        poly = [(pa[0] - n_[0] * t, pa[1] - n_[1] * t), (pb[0] - n_[0] * t, pb[1] - n_[1] * t),
                (pb[0] + n_[0] * t, pb[1] + n_[1] * t), (pa[0] + n_[0] * t, pa[1] + n_[1] * t)]
        area = sum(poly[i][0] * poly[(i + 1) % 4][1] - poly[(i + 1) % 4][0] * poly[i][1] for i in range(4))
        if area < 0:
            poly = poly[::-1]
        prism(m, "CT_Interior", poly, zf, zf + 2.9, top=True)
    # (the kitchen's furniture is built from kit pieces in _bar_and_kitchen)

    _hall(B, rnd, zf)
    cu = P(5.15, 90, zf)
    B.spot("bar", "counter", (cu[0], cu[1], zf), yaw_to(cu, (CX, CY + 6.2)))
    for nm, a_ in (("barista_1", 72), ("barista_2", 108)):
        wp = P(7.25, a_, zf)
        B.spot(nm, "work", (wp[0], wp[1], zf), yaw_to(wp, (CX, CY)))
    kp = P(9.0, 90, zf)
    B.spot("cook", "work", (kp[0], kp[1], zf), 0.0)
    for a_ in (205, 335):
        vp = P(9.7, a_, zf)
        B.spot("view_%d" % a_, "view", (vp[0], vp[1], zf), yaw_to(vp, (CX, CY)) + 180)
    _bar_and_kitchen(B, rnd, zf)
    # pendant lamps (leap pass): one low pendant over every table, each a small warm pool of light (the old even ring of
    # ten pendants between the tables and six cones by the glass went: the glass ring now stays darker than the tables);
    # the two kitchen lights of the old glass ring stay
    for ti, t in enumerate(_TBL):
        cx_, cy_ = t["c"][0], t["c"][1]
        rr_ = math.hypot(cx_ - CX, cy_ - CY)
        ceil_ = _ceil_z(rr_)
        low = zf + (1.95 if rr_ > 6 else 2.05)
        if ti % 3 == 1:
            sk.pendant_saucer(B, cx_, cy_, ceil_, drop=ceil_ - low, style="dome",
                              mat=("CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterBlue")[(ti // 3) % 3])
        else:
            sk.pendant_saucer(B, cx_, cy_, ceil_, drop=ceil_ - low, style="saucer" if ti % 3 == 0 else "cone",
                              mat=("CT_SteelWhite", "CT_PlasterGreen")[ti % 2])
        B.lamp((cx_, cy_, low - 0.08), lumens=520, colour="#FFC080" if ti % 3 == 1 else "#FFCC94", radius=3.4, fixture=False)
    for a_ in (60, 120):
        lp_ = P(9.4, a_)
        B.lamp((lp_[0], lp_[1], 7.05), lumens=500, colour="#FFD2A0", radius=6.5, fixture=True)
    for a_ in (75, 105):
        lp_ = P(9.2, a_)
        B.lamp((lp_[0], lp_[1], 7.25 - 0.0), lumens=600, colour="#FFF0DC", radius=5.0)
    for yy in (4.0, 10.0):                        # QA: the second lobby lamp moved 2 m on, so that the stair core is lit
        B.lamp((0.0, yy, 2.85), lumens=450, colour="#FFD2A0", kind="lobby", radius=5.0)

    _polish(B, zf)

    B.footprint = ring(CX, CY, 11.3, N)
    B.footprint = B.footprint[:35] + [(-1.8, 1.2), (1.8, 1.2)] + B.footprint[38:]
    B.height = 10.0
    B.note("saucer hall at z %.1f; entrance tunnel -> glazed spiral core; closed underside" % Z_FLOOR)
    if os.environ.get("KIT_CHECK"):
        print("KITCHECK", kit.check(B))


def _bar_and_kitchen(B, rnd, zf):
    m, d = B.m, B.detail
    top = zf + 1.05
    # back bar: shelves on the café-side face of the partition (r 7.85) that read as a bar and not as a library: a mirror
    # strip behind, tins and jars below, glasses in the middle, bottles of different heights with necks above
    for _ in range(180):                          # (the old row of plain cylinders drew these 180 numbers from rnd)
        rnd.uniform(0.2, 0.3)
    br = random.Random(77)
    bottle_mats = ("CT_PlasterGreen", "CT_Door", "CT_PlasterBlue", "CT_PlasterGreen", "CT_SteelRed", "CT_Door")
    cap_mats = ("CT_Brass", "CT_PlasterRed", "CT_TileWhite", "CT_Brass", "CT_Aluminium")
    tin_mats = ("CT_PlasterYellow", "CT_SteelRed", "CT_PlasterBlue", "CT_Aluminium", "CT_PlasterGreen")

    def at(a_, off, r=7.7):
        q = P(r, a_ + off / 7.7 * 57.3, 0.0)
        return q[0], q[1]

    def bottle(x, y, z, kind, mat, cap):
        bh, r, nh = {"wine": (0.17, 0.034, 0.10), "squat": (0.12, 0.04, 0.06), "tall": (0.22, 0.028, 0.08)}[kind]
        cyl(d, mat, x, y, z, z + bh, r, 5, top=False)
        cyl(d, mat, x, y, z + bh, z + bh + 0.035, r, 5, r1=0.013, top=False)
        cyl(d, cap if kind == "squat" else mat, x, y, z + bh + 0.035, z + bh + 0.035 + nh, 0.013, 4)
        if kind != "tall":
            cyl(d, cap, x, y, z + bh + 0.035 + nh, z + bh + 0.035 + nh + 0.018, 0.016, 4)

    for a0, a1 in ((54, 85), (95, 126)):
        am, aw = (a0 + a1) / 2, (a1 - a0) / 2
        # the mirror strip (anodised aluminium) in a thin brass frame, behind the bottles
        arc_band(m, "CT_Aluminium", 7.86, 7.9, am - aw, am + aw, zf + 1.5, zf + 2.55)
        arc_band(d, "CT_Brass", 7.84, 7.9, am - aw, am + aw, zf + 2.55, zf + 2.58)
        for lv, zl in enumerate((1.45, 1.85, 2.25)):
            for k in range(0, 10):
                a_ = a0 + (a1 - a0) * (k + 0.5) / 10
                p = P(7.7, a_, zf)
                rbox(d, "CT_WoodLight", p[0], p[1], zf + zl, zf + zl + 0.03, 0.2, 0.13, math.radians(a_ + 90))
                z0 = zf + zl + 0.03
                if lv == 0:                       # tins and jars
                    x, y = at(a_, -0.1)
                    if (k + a0) % 2:
                        cyl(d, "CT_TileWhite", x, y, z0, z0 + 0.13, 0.05, 6)
                        cyl(d, "CT_Brass", x, y, z0 + 0.13, z0 + 0.15, 0.052, 6)
                    else:
                        cyl(d, tin_mats[k % 5], x, y, z0, z0 + 0.09, 0.062, 6)
                        cyl(d, tin_mats[(k + 2) % 5], x, y, z0 + 0.09, z0 + 0.16, 0.052, 6)
                    x, y = at(a_, 0.1)
                    if k % 3 == 0:
                        cyl(d, "CT_PlasterPink", x, y, z0, z0 + 0.1, 0.045, 6)       # a jar of jam
                        cyl(d, "CT_PlasterRed", x, y, z0 + 0.1, z0 + 0.115, 0.047, 6)
                    else:
                        cyl(d, tin_mats[(k + 1) % 5], x, y, z0, z0 + 0.08, 0.06, 6)
                elif lv == 1:                     # a bottle and a pair of glasses
                    x, y = at(a_, -0.13)
                    bottle(x, y, z0, ("wine", "squat")[k % 2], bottle_mats[(k + 1) % 6], cap_mats[k % 5])
                    for j in ((0,) if k % 2 else (0, 1)):
                        x, y = at(a_, 0.03 + 0.1 * j)
                        if k % 2:
                            cyl(d, "CT_TileWhite", x, y, z0, z0 + 0.1, 0.028, 5, r1=0.04, top=False)       # tumbler
                        else:
                            cyl(d, "CT_TileWhite", x, y, z0, z0 + 0.05, 0.007, 4, r1=0.007, top=False)      # stem
                            cyl(d, "CT_TileWhite", x, y, z0 + 0.05, z0 + 0.1, 0.012, 5, r1=0.036, top=False)
                else:                             # bottles, two heights
                    for j, off in enumerate((-0.09, 0.1)):
                        x, y = at(a_, off)
                        bottle(x, y, z0, br.choice(("wine", "tall", "tall", "squat")), bottle_mats[(k + j * 2 + a0) % 6],
                               cap_mats[(k + j) % 5])
    # a menu card on the closed wall above the serving hatch
    mp = P(7.9, 90, zf)
    kit.menu_board(B, mp[0], mp[1], zf, yaw_to(mp, (CX, CY)), name="menu_1", w=0.5, zc=2.58)
    # counter equipment
    em = P(6.2, 101, top)                         # beside the serving hatch (r 7.95, angle 90), not in front of it
    rbox(m, "CT_Steel", em[0], em[1], top, top + 0.42, 0.38, 0.22, 0.0)
    rbox(d, "CT_Aluminium", em[0], em[1] - 0.2, top + 0.30, top + 0.4, 0.34, 0.03, 0.0)
    for dx in (-0.2, 0.2):
        cyl(d, "CT_Frame", em[0] + dx, em[1] - 0.2, top, top + 0.02, 0.06, 6)
        cyl(d, "CT_TileWhite", em[0] + dx, em[1] - 0.2, top + 0.02, top + 0.08, 0.04, 6)
    # cake vitrine (white base, shelves with cakes, steel frame; no glass: open display)
    v = P(6.2, 70, top)
    ang = math.radians(70 + 90)
    rbox(m, "CT_TileWhite", v[0], v[1], top, top + 0.22, 0.55, 0.26, ang)
    for k, zz in enumerate((0.22, 0.44)):
        rbox(d, "CT_Steel", v[0], v[1], top + zz, top + zz + 0.02, 0.55, 0.26, ang)
        for j in range(5):
            c = P(6.2, 70, top)
            ox, oy = math.cos(ang) * (-0.42 + 0.21 * j), math.sin(ang) * (-0.42 + 0.21 * j)
            cyl(d, ("CT_PlasterPink", "CT_WoodLight", "CT_Plaster", "CT_PlasterRed", "CT_PlasterYellow")[(j + k) % 5],
                c[0] + ox, c[1] + oy, top + zz + 0.02, top + zz + 0.11, 0.075, 7)
    for sx in (-1, 1):
        for sy in (-1, 1):
            rbox(d, "CT_Steel", v[0] + math.cos(ang) * 0.54 * sx - math.sin(ang) * 0.25 * sy,
                 v[1] + math.sin(ang) * 0.54 * sx + math.cos(ang) * 0.25 * sy, top, top + 0.62, 0.012, 0.012, 0.0)
    rbox(d, "CT_Steel", v[0], v[1], top + 0.62, top + 0.65, 0.57, 0.28, ang)
    # till + cups + a few plates on the counter
    tl = P(6.2, 112, top)
    rbox(d, "CT_Steel", tl[0], tl[1], top, top + 0.14, 0.2, 0.17, math.radians(112 + 90))
    rbox(d, "CT_Frame", tl[0], tl[1] + 0.05, top + 0.14, top + 0.34, 0.1, 0.02, math.radians(112 + 90))
    for a_ in (78, 84, 87, 120, 124):
        c = P(6.2, a_, top)
        cyl(d, "CT_TileWhite", c[0], c[1], top, top + 0.07, 0.04, 6)
    # kitchen, from kit pieces: two runs along the partition's kitchen face (fridge/sink on one side of the hatch, hob
    # under a hood on the other), a steel prep table in the middle, pots and a bin rack
    zk = zf
    RK = 8.17

    def run(a_deg, modules, cupboards):
        c = P(RK, a_deg, zk)
        return kit.kitchen_unit(B, c[0], c[1], zk, a_deg + 90.0, modules=modules, mat="CT_SteelWhite", top="CT_Aluminium",
                                wall_cupboards=cupboards)
    run(112, "fridge,cupboard,sink,cupboard", True)
    run(69, "fridge,cupboard,stove,cupboard", False)
    # the extractor hood over the stove (module 3 of the right run, 0.3 m from its centre) and a steel splash-back
    ua = math.radians(69)
    ux, uy = math.cos(ua), math.sin(ua)             # outward (away from the partition)
    tx, ty = -uy, ux                                # along the run
    hc = (CX + (RK + 0.2) * ux + 0.3 * tx, CY + (RK + 0.2) * uy + 0.3 * ty)
    ang_ = ua + math.pi / 2
    rbox(d, "CT_Steel", hc[0], hc[1], zk + 1.75, zk + 1.95, 0.32, 0.22, ang_)
    rbox(d, "CT_Steel", hc[0] - 0.07 * ux, hc[1] - 0.07 * uy, zk + 1.95, zk + 2.9, 0.13, 0.1, ang_)
    rbox(d, "CT_Steel", CX + (RK + 0.04) * ux + 0.3 * tx, CY + (RK + 0.04) * uy + 0.3 * ty, zk + 0.9, zk + 1.75, 0.3, 0.012, ang_)
    pt_ = kit.table(B, CX, CY + 9.6, zk, 0.0, w=1.6, d=0.8, h=0.9, mat="CT_Steel", kind="steel")
    kit.teapot(B, CX - 0.5, CY + 9.6, pt_["top"], 30.0)
    kit.tray_stack(B, CX - 0.15, CY + 9.6, pt_["top"], 0.0)
    kit.kitchen_scales(B, CX + 0.45, CY + 9.6, pt_["top"], 200.0)
    kit.plates(B, CX + 0.05, CY + 9.55, pt_["top"], 0.0, n=4)
    kit.cardboard_box(B, *P(10.0, 58, zk)[:2], zk, 58 - 90.0)
    kit.crate(B, *P(10.0, 100, zk)[:2], zk, 10.0)


def _wall_pt(a_w, r, side):
    """A point on the café face of a radial kitchen wall (angle a_w, wall half thickness 0.08) and the yaw facing out."""
    ar = math.radians(a_w)
    tx, ty = -math.sin(ar), math.cos(ar)
    sgn = 1.0 if side > 0 else -1.0
    nx, ny = tx * sgn, ty * sgn
    c = P(r, a_w)
    return (c[0] + nx * 0.085, c[1] + ny * 0.085), math.degrees(math.atan2(nx, -ny)) % 360.0


def _seat_thing(B, tid, r, h=None):
    x, y, z, yw = r["seats"][0]
    B.thing(tid, "seat", (x, y, z), yw, height=h or r.get("height", 0.45))


def _hall(B, rnd, zf):
    """Tables with chairs, bar stools, lounge, jukebox, ice-cream counter, telescope, decor, plants."""
    d = B.detail
    del _TBL[:]
    # ------------------------------------------------------------------ tables and chairs
    layout = [(8.4, a) for a in (-32, 4, 38, 160, 178, 214, 250)] + [(4.8, a) for a in (150, 195, 345, 20)]
    cols = ["CT_SteelRed", "CT_PlasterBlue", "CT_PlasterYellow", "CT_PlasterGreen"]
    day = []        # what stands at the tables in the open hours (dress "day_tables"); after hours the chairs go up
    for ti, (r_, a_) in enumerate(layout):
        c = P(r_, a_, zf)
        t = kit.table_round(B, c[0], c[1], zf, 0.0, r=0.5, mat="CT_WoodLight" if ti % 2 else "CT_TileWhite")
        # leap pass: every table under a white cloth with a coloured square laid on it (the striped round rugs went)
        ck.tablecloth(d, c[0], c[1], t["top"], cell=("fabric_4", "fabric_0", "fabric_2")[ti % 3], rot=17.0 * ti)
        t = dict(t, top=t["top"] + 0.004)
        B.spot("table_%d" % (ti + 1), "table", (c[0], c[1], zf), 0.0)
        ns = 3 if ti % 3 else 2
        a_chair = rnd.uniform(0, 360)
        _TBL.append(dict(c=c, a=a_chair, ns=ns, top=t["top"], seats=[]))
        chairs = []
        for si in range(ns):
            ac = a_chair + 360.0 * si / ns
            sp = (c[0] + 0.85 * math.cos(math.radians(ac)), c[1] + 0.85 * math.sin(math.radians(ac)))
            yw = yaw_to(sp, c)
            chairs.append((sp, yw, ac, cols[(ti + si) % 4]))
            B.spot("seat_%d_%d" % (ti + 1, si + 1), "seat", (sp[0], sp[1], zf), yw)
        day.append((ti, c, t["top"], ns, a_chair, chairs, rnd.uniform(0, 360) if ti % 3 == 2 else 0.0))   # the paper: the draw as before
    # the bar stools: the middle three go up on the bar after hours, the end two stay on the floor
    stools = []
    for si, a_ in enumerate((62, 76, 90, 104, 118)):
        sp = P(5.3, a_, zf)
        yw = yaw_to(sp, (CX, CY + 6.2))
        B.spot("stool_%d" % (si + 1), "seat", (sp[0], sp[1], zf), yw)
        if si in (1, 2, 3):
            stools.append((si, sp, yw))
        else:
            _seat_thing(B, "stool_%d" % (si + 1), kit.bar_stool(B, sp[0], sp[1], zf, yw), 0.75)
    firsts, ups = [], []
    with B.dress("day_tables", open=True):
        for ti, c, top, ns, a_chair, chairs, pa in day:
            first = None
            for si, (sp, yw, ac, mt) in enumerate(chairs):
                ch = kit.chair(B, sp[0], sp[1], zf, yw, kind="tube", mat=mt)
                first = first or ch
                _TBL[ti]["seats"].append(ch["seats"][0])
                ox, oy = c[0] + 0.28 * math.cos(math.radians(ac)), c[1] + 0.28 * math.sin(math.radians(ac))
                if (ti + si) % 3 == 0:
                    kit.glass(B, ox, oy, top)
                else:
                    kit.cup(B, ox, oy, top, math.degrees(math.radians(ac)) )
            if ti % 3 == 1:
                kit.vase(B, c[0], c[1], top, seed=ti)
            elif ti % 3 == 2:
                kit.newspaper(B, c[0] + 0.05, c[1] + 0.05, top, pa, seed=ti)
            firsts.append(first)
        for si, sp, yw in stools:
            ups.append((si, kit.bar_stool(B, sp[0], sp[1], zf, yw)))
    for ti, first in enumerate(firsts):
        _seat_thing(B, "table_seat_%d" % (ti + 1), first)
    for si, s_ in ups:
        _seat_thing(B, "stool_%d" % (si + 1), s_, 0.75)
    # closed (before 8 and after 22): the chairs up on the tables, legs in the air, three stools up on the bar
    # (docs/city_night.md)
    with B.dress("night_tables", open=False):
        for ti, c, top, ns, a_chair, chairs, pa in day:
            nk.chairs_up_round(B, c[0], c[1], top, n=ns, r=0.5, kind="tube", mats=[ch[3] for ch in chairs], a0=a_chair, seed=ti)
        for k, a_ in enumerate((71, 92, 113)):
            q = P(6.2, a_, zf + 1.05)
            nk.stool_up(B, q[0], q[1], zf + 1.05, a_ + 90.0 + 7.0 * k, kind="bar")

    bar_top = zf + 1.05
    bp = P(6.2, 90, bar_top)
    B.thing("bar", "counter", (bp[0], bp[1], bar_top), 0.0, role="barista", service="bar", shop="cafe_tarelka")
    for a_, kind_ in ((66, "g"), (98, "g"), (106, "c"), (124, "c")):
        q = P(6.2, a_, bar_top)
        (kit.glass if kind_ == "g" else kit.cup)(B, q[0], q[1], bar_top, 0.0)
    kit.plates(B, *P(6.2, 80, bar_top)[:2], bar_top, 0.0, n=3)
    kit.bottles(B, *P(6.55, 100, bar_top)[:2], bar_top, 0.0, n=3, seed=2)
    nl = P(6.25, 85, bar_top)
    nk.lone_lamp(B, nl[0], nl[1], bar_top, yaw_to(nl, (CX, CY)), lumens=260)     # left on when the café is shut

    # ------------------------------------------------------------------ ice-cream counter (west of the entrance)
    a_i = 300
    ic = P(8.6, a_i, zf)
    yw_i = yaw_to(ic, (CX, CY))
    cnt = kit.shop_counter(B, ic[0], ic[1], zf, yw_i, w=2.2, d=0.7, mat="CT_TileWhite", top="CT_TileWhite",
                           front="CT_PlasterPink", till=True)
    # chest freezer behind the counter, sloping lids
    ar = math.radians(a_i)
    ux, uy = math.cos(ar), math.sin(ar)             # outward (behind the counter)
    tx, ty = -uy, ux
    fz = P(9.45, a_i, zf)
    box(d, "CT_SteelWhite", fz[0] - 0.9 * abs(tx) - 0.3 * abs(ux), fz[0] + 0.9 * abs(tx) + 0.3 * abs(ux),
        fz[1] - 0.9 * abs(ty) - 0.3 * abs(uy), fz[1] + 0.9 * abs(ty) + 0.3 * abs(uy), zf, zf + 0.9)
    for k in range(6):                                     # ice-cream tubs on the counter, lids off, scoops in
        u = -0.95 + 0.38 * k
        tx_, ty_ = ic[0] + (-math.sin(math.radians(yw_i)) * 0) + math.cos(math.radians(yw_i)) * u, \
            ic[1] + math.sin(math.radians(yw_i)) * u
        ox_, oy_ = -math.sin(math.radians(yw_i)) * -0.12, math.cos(math.radians(yw_i)) * -0.12
        tub = ("CT_PlasterPink", "CT_TileWhite", "CT_PlasterYellow", "CT_WoodLight", "CT_PlasterGreen", "CT_PlasterRed")[k]
        cyl(d, "CT_Steel", tx_ + ox_, ty_ + oy_, zf + 1.05, zf + 1.17, 0.13, 8, bottom=False)
        cyl(d, tub, tx_ + ox_, ty_ + oy_, zf + 1.17, zf + 1.225, 0.115, 8)
    kit.sign_plate(B, ic[0], ic[1], zf, yw_i, name="sign_milk", w=1.1, zc=2.75, hang=True)
    on = P(8.5, a_i + 4, zf + 1.05)
    kit.cup(B, on[0], on[1], zf + 1.05, 0.0)
    ip = P(8.6, a_i, zf + 1.05)
    B.thing("ice_cream", "counter", (ip[0], ip[1], zf + 1.05), yw_i, role="barista", service="bar", shop="cafe_tarelka")
    cu = P(7.7, a_i, zf)
    B.spot("counter_ice", "counter", (cu[0], cu[1], zf), yw_i + 180.0)
    wp = P(9.15, a_i - 6, zf)
    B.spot("work_ice", "work", (wp[0], wp[1], zf), yw_i)

    # ------------------------------------------------------------------ lounge by the stair: sofa, armchairs, low table
    lc = P(5.7, 225, zf)
    kit.rug(B, lc[0], lc[1], zf, yaw_to(lc, (CX, CY)), w=2.4, d=3.0, name="rug_3", seed=5)
    cof = kit.coffee_table(B, lc[0], lc[1], zf, yaw_to(lc, (CX, CY)))
    kit.newspaper(B, lc[0], lc[1], cof["top"], 20, seed=1)
    kit.cup(B, lc[0] + 0.2, lc[1] + 0.1, cof["top"], 0.0)
    dq = fu.Fr(lc[0], lc[1], yaw_to(lc, (CX, CY))).p(0.27, -0.12)
    _dominoes(B, dq[0], dq[1], cof["top"], yaw_to(lc, (CX, CY)))
    B.thing("lounge_dominoes", "play", (dq[0], dq[1], cof["top"] + 0.03), 0.0, what="dominoes")
    sf_c = P(6.9, 225, zf)
    sofa = kit.sofa(B, sf_c[0], sf_c[1], zf, yaw_to(sf_c, (CX, CY)), seats=3, mat="CT_PlasterBlue")
    _seat_thing(B, "lounge_sofa", sofa, 0.45)
    B.spot("lounge_sofa", "seat", (sf_c[0], sf_c[1], zf), yaw_to(sf_c, (CX, CY)))
    for k, (ra, aa) in enumerate(((5.2, 247), (4.3, 225))):
        ap = P(ra, aa, zf)
        yw = yaw_to(ap, lc)
        arm = kit.armchair(B, ap[0], ap[1], zf, yw, mat=("CT_PlasterGreen", "CT_PlasterYellow")[k])
        _seat_thing(B, "lounge_armchair_%d" % (k + 1), arm, 0.42)
    kit.floor_lamp(B, *P(7.7, 245, zf)[:2], zf, 0.0)
    kit.plant(B, *P(8.0, 266, zf)[:2], zf, 0.0, kind="palm", h=1.7)

    # ------------------------------------------------------------------ kitchen walls: jukebox, menu, rack
    pt, yw = _wall_pt(128, 8.95, 1)
    jb = kit.jukebox(B, pt[0] + math.sin(math.radians(yw)) * 0.31, pt[1] - math.cos(math.radians(yw)) * 0.31, zf, yw)
    B.thing("jukebox", "machine", (jb["pos"][0], jb["pos"][1], zf + 1.1), yw, what="jukebox")
    pt2, yw2 = _wall_pt(128, 9.95, 1)
    kit.picture(B, pt2[0], pt2[1], zf, yw2, name="painting_sea_calm", w=0.9, zc=1.65)
    B.thing("sea_painting", "board", (pt2[0], pt2[1], zf + 1.65), yw2, topic="painting")
    ptc, ywc = _wall_pt(128, 8.95, 1)
    kit.wall_clock(B, ptc[0], ptc[1], zf, ywc, zc=2.5, face="clock_1")
    pt3, yw3 = _wall_pt(52, 9.85, -1)
    kit.menu_board(B, pt3[0], pt3[1], zf, yw3, name="menu_0", w=0.8, zc=1.7)
    B.thing("menu_board", "board", (pt3[0], pt3[1], zf + 1.7), yw3, topic="prices")
    pt4, yw4 = _wall_pt(52, 8.85, -1)
    rk = kit.magazine_rack(B, pt4[0], pt4[1], zf, yw4, w=0.9)
    B.thing("magazine_rack", "shelf", (rk["pos"][0], rk["pos"][1], zf + 1.1), yw4, topic="travel")
    pt5, yw5 = _wall_pt(52, 9.4, -1)
    kit.poster(B, pt5[0], pt5[1], zf, yw5, name="poster_sun_1", w=0.55, zc=2.35)

    # ------------------------------------------------------------------ the window: telescope, benches, plants
    tp = P(9.7, 21, zf)
    yw_t = math.degrees(math.atan2(math.cos(math.radians(21)), -math.sin(math.radians(21)))) % 360.0
    ts = kit.telescope(B, tp[0], tp[1], zf, yw_t)
    B.thing("telescope", "machine", (tp[0], tp[1], zf + 1.25), yw_t, what="telescope")
    B.spot("telescope_view", "view", (tp[0], tp[1], zf), yw_t)
    for k, (a_, h_, kind_) in enumerate(((-14, 1.6, "palm"), (142, 1.3, "monstera"), (196, 1.4, "ficus"),
                                         (232, 1.5, "palm"), (286, 1.5, "ficus"), (336, 1.2, "monstera"))):
        c = P(9.95, a_, zf)
        kit.plant(B, c[0], c[1], zf, 0.0, kind=kind_, pot=("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterYellow")[k % 3], h=h_)
    B.thing("view_west", "board", (P(10.1, 195, zf + 1.6)), 195 + 90, topic="view")
    B.thing("view_east", "board", (P(10.1, 332, zf + 1.6)), (332 + 90 + 180) % 360, topic="view")
    _extras(B, zf)


def _parrot(d, x, y, z, yw):
    """Kesha: a green parrot (about 250 tris) on a perch at height z, facing yaw yw (0 = -y, 90 = +x)."""
    a = math.radians(yw)
    f = (math.sin(a), -math.cos(a))             # forward
    r = (math.cos(a), math.sin(a))              # to the right

    def at(u, v, h):                            # u forward, v right, h up from the perch
        return x + f[0] * u + r[0] * v, y + f[1] * u + r[1] * v, z + h
    ang = a - math.pi / 2 + math.pi / 2         # rbox local x runs along the bird's right
    for sv in (-0.025, 0.025):                  # feet
        q = at(0.0, sv, 0.0)
        rbox(d, "CT_Steel", q[0], q[1], z, z + 0.03, 0.008, 0.012, a)
    q = at(0.0, 0.0, 0.14)
    blob(d, "CT_PlasterGreen", q[0], q[1], q[2], 0.062, segs=7, sq=1.45)           # body
    q = at(0.03, 0.0, 0.10)
    blob(d, "CT_PlasterYellow", q[0], q[1], q[2], 0.04, segs=6, sq=1.0)            # belly
    q = at(0.045, 0.0, 0.255)
    blob(d, "CT_PlasterGreen", q[0], q[1], q[2], 0.04, segs=7)                     # head
    for sv in (-0.028, 0.028):
        q = at(0.065, sv, 0.27)
        blob(d, "CT_Frame", q[0], q[1], q[2], 0.009, segs=4)                       # eyes
    q = at(0.085, 0.0, 0.245)
    blob(d, "CT_SteelRed", q[0], q[1], q[2], 0.02, segs=5, sq=1.2)                 # beak
    for sv in (-0.05, 0.05):                                                     # wings folded on the sides
        q = at(-0.01, sv, 0.145)
        rbox(d, "CT_PlasterBlue", q[0], q[1], z + 0.07, z + 0.22, 0.05, 0.012, a + math.pi / 2)
    q = at(-0.08, 0.0, -0.02)
    rbox(d, "CT_PlasterGreen", q[0], q[1], z - 0.12, z + 0.1, 0.02, 0.01, a + math.pi / 2)   # tail hangs below the perch
    q = at(-0.08, 0.0, -0.12)
    rbox(d, "CT_SteelRed", q[0], q[1], z - 0.2, z - 0.1, 0.02, 0.01, a + math.pi / 2)


def _extras(B, zf):
    """Second pass: the regulars' chess table, the window ledge for the sunset, the guest book, Kesha's perch,
    the record crate by the jukebox, the cake vitrine and espresso machine as things, a free paper in the lounge."""
    d, m = B.detail, B.m
    top = zf + 1.05
    # ------------------------------------------------------------------ the regulars' chess table (between stair and ice cream)
    cc = P(6.6, 316, zf)
    ct = kit.chess_table(B, cc[0], cc[1], zf, 0.0, seed=7)
    cs = []
    for k, (dy, yw) in enumerate(((-0.62, 180.0), (0.62, 0.0))):
        ch = kit.chair(B, cc[0], cc[1] + dy, zf, yw, kind="tube", mat=("CT_PlasterBlue", "CT_SteelRed")[k])
        cs.append((cc[0], cc[1] + dy, yw))
        B.spot("chess_seat_%s" % "ab"[k], "seat", (cc[0], cc[1] + dy, zf), yw)
        B.thing("chess_chair_%s" % "ab"[k], "seat", (cc[0], cc[1] + dy, zf + 0.45), yw, height=0.45)
    B.thing("regulars_chess", "play", (cc[0], cc[1], zf + 0.72), 0.0, what="chess")
    side = kit.coffee_table(B, cc[0] + 0.95, cc[1] + 0.0, zf, 90.0, w=0.4, d=0.4, h=0.5)
    kit.cup(B, cc[0] + 0.95, cc[1] - 0.05, side["top"], 0.0)
    kit.floor_lamp(B, *P(5.6, 331, zf)[:2], zf, 0.0, light=True)

    # ------------------------------------------------------------------ window ledge with two stools (sunset seat)
    a_l, r_l = 272.0, 10.0
    lc_ = P(r_l, a_l, zf)
    ang = math.radians(a_l + 90.0)
    rbox(d, "CT_WoodLight", lc_[0], lc_[1], zf + 0.82, zf + 0.86, 0.95, 0.23, ang)
    rbox(d, "CT_Steel", lc_[0], lc_[1], zf + 0.78, zf + 0.82, 0.93, 0.03, ang)
    for sx in (-0.88, 0.88):
        q = (lc_[0] + math.cos(ang) * sx, lc_[1] + math.sin(ang) * sx)
        rbox(d, "CT_Steel", q[0], q[1], zf, zf + 0.82, 0.025, 0.025, ang)
    for k, da in enumerate((-3.6, 3.6)):
        sp = P(9.35, a_l + da, zf)
        yw = yaw_to(sp, P(11.0, a_l + da))
        s_ = kit.bar_stool(B, sp[0], sp[1], zf, yw, mat=("CT_PlasterYellow", "CT_PlasterBlue")[k], h=0.68)
        B.spot("ledge_%d" % (k + 1), "seat", (sp[0], sp[1], zf), yw)
        B.thing("ledge_stool_%d" % (k + 1), "seat", (sp[0], sp[1], zf + 0.68), yw, height=0.68)
    lt = P(r_l, a_l + 4.8, zf + 0.86)           # on the ledge (it is 1.9 m long: +-5.4 deg), not past its end
    kit.table_lamp(B, lt[0], lt[1], zf + 0.86, 0.0, shade="CT_PlasterYellow", light=True)
    for da, kd in ((-3.0, "c"), (2.0, "g"), (3.2, "c")):
        q = P(r_l - 0.05, a_l + da, zf + 0.86)
        (kit.cup if kd == "c" else kit.glass)(B, q[0], q[1], zf + 0.86, 0.0)
    kit.vase(B, *P(r_l + 0.02, a_l - 4.8, zf + 0.86)[:2], zf + 0.86, 0.0, seed=4)
    yw_o = yaw_to(P(9.0, a_l), P(11.0, a_l))
    B.thing("window_ledge", "board", (lc_[0], lc_[1], zf + 1.3), yw_o, topic="view")

    # ------------------------------------------------------------------ guest book on a high table by the stair
    gb = P(3.75, 312, zf)
    ht = kit.high_table(B, gb[0], gb[1], zf, 0.0)
    kit.newspaper(B, gb[0], gb[1], ht["top"], 15, cellname="paper_letter")
    kit.books_stack(B, gb[0] + 0.09, gb[1] - 0.03, ht["top"], 20, n=2, seed=5)
    cyl(d, "CT_Frame", gb[0] - 0.2, gb[1] + 0.12, ht["top"], ht["top"] + 0.1, 0.022, 6)
    B.thing("guest_pen", "board", (gb[0] - 0.2, gb[1] + 0.12, ht["top"] + 0.08), 0.0, topic="guestpen")
    B.spot("guest_book", "stand", (gb[0], gb[1] - 0.6, zf), 0.0)
    B.thing("guest_book", "board", (gb[0] + 0.1, gb[1] - 0.05, ht["top"] + 0.05), 0.0, topic="guestbook")

    # ------------------------------------------------------------------ Kesha's perch at the end of the bar
    kp = P(6.15, 127, top)
    cyl(d, "CT_Steel", kp[0], kp[1], top, top + 0.025, 0.12, 8)
    cyl(d, "CT_Brass", kp[0], kp[1], top + 0.025, top + 0.36, 0.012, 5)
    rbox(d, "CT_WoodLight", kp[0], kp[1], top + 0.35, top + 0.375, 0.17, 0.014, math.radians(127 + 90))
    _parrot(d, kp[0], kp[1], top + 0.375, yaw_to(kp, (CX, CY)))
    sd = P(6.2, 121.0, top)
    cyl(d, "CT_TileWhite", sd[0], sd[1], top, top + 0.025, 0.07, 8)
    cyl(d, "CT_Frame", sd[0], sd[1], top + 0.025, top + 0.04, 0.045, 6)
    B.thing("kesha_dish", "machine", (sd[0], sd[1], top + 0.1), 0.0, what="kesha_feed")
    B.thing("kesha_perch", "board", (kp[0], kp[1], top + 0.5), (127 + 90) % 360, topic="kesha")
    # Kesha's phrase book: the barista's notebook lying on the bar between the syrups and the seed dish
    nb = P(6.0, 115.0, top)
    kit.books_stack(B, nb[0], nb[1], top, (127 + 90) % 360, n=1, seed=11)
    B.thing("kesha_notebook", "board", (nb[0], nb[1], top + 0.06), (127 + 90) % 360, topic="kesha_book")

    # ------------------------------------------------------------------ the record crate under the sea painting, by the jukebox
    pr, ywr = _wall_pt(128, 9.95, 1)
    rk = kit.magazine_rack(B, pr[0], pr[1], zf, ywr, w=0.9)
    B.thing("record_crate", "shelf", (rk["pos"][0], rk["pos"][1], zf + 0.9), ywr, topic="music")

    # ------------------------------------------------------------------ the bar: cakes and espresso as things; a free paper
    B.thing("cake_vitrine", "board", P(6.2, 70, top + 0.3), 0.0, topic="cakes")
    B.thing("espresso", "machine", P(6.2, 101, top + 0.3), 0.0, what="espresso")
    lc2 = P(5.7, 225, zf)
    B.thing("lounge_paper", "take", (lc2[0] + 0.1, lc2[1] - 0.1, zf + 0.5), 20, item="daily_paper")

    _third_layer(B, zf)
    _dress(B, zf)


def _third_layer(B, zf):
    """Back bar, table settings, coat stand, cones at the ice-cream counter, the serving hatch to the kitchen."""
    d = B.detail
    top = zf + 1.05
    rnd = random.Random(31)
    # ---- the bar: a grinder, a row of syrup bottles with a tall glass stand
    g = P(6.3, 80.0, top)
    rbox(d, "CT_Steel", g[0], g[1], top, top + 0.05, 0.1, 0.1, 0.0)
    rbox(d, "CT_SteelRed", g[0], g[1], top + 0.05, top + 0.42, 0.075, 0.08, 0.0)
    cyl(d, "CT_Aluminium", g[0], g[1], top + 0.42, top + 0.62, 0.11, 8, r1=0.04)
    cyl(d, "CT_Frame", g[0], g[1] - 0.12, top + 0.15, top + 0.17, 0.02, 5)
    for k in range(5):
        q = P(6.45, 104 + 3.2 * k, top)
        mat = ("CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterGreen", "CT_PlasterBlue", "CT_PlasterPink")[k]
        cyl(d, mat, q[0], q[1], top, top + 0.2, 0.034, 6, r1=0.03)
        cyl(d, "CT_Steel", q[0], q[1], top + 0.2, top + 0.24, 0.012, 5)
    for k in range(4):
        q = P(6.0, 62 + 2.2 * k, top)
        cyl(d, "CT_TileWhite", q[0], q[1], top, top + 0.1, 0.035, 6, r1=0.04, top=False)
    # ---- table settings that differ
    layout = [(8.4, a) for a in (-32, 4, 38, 160, 178, 214, 250)] + [(4.8, a) for a in (150, 195, 345, 20)]
    for ti, (r_, a_) in enumerate(layout):
        c = P(r_, a_, zf)
        tz = zf + 0.754                  # on the cloth
        ox, oy = c[0] + 0.17, c[1] - 0.14
        k = ti % 5
        if k == 0:        # sugar bowl with a lid and a spoon
            cyl(d, "CT_TileWhite", ox, oy, tz, tz + 0.06, 0.055, 7, r1=0.045)
            cyl(d, "CT_Brass", ox, oy, tz + 0.06, tz + 0.085, 0.02, 5)
        elif k == 1:      # napkin holder
            rbox(d, "CT_Steel", ox, oy, tz, tz + 0.1, 0.05, 0.015, math.radians(rnd.uniform(0, 90)))
            rbox(d, "CT_TileWhite", ox, oy, tz + 0.1, tz + 0.115, 0.045, 0.012, math.radians(rnd.uniform(0, 90)))
        elif k == 2:      # a forgotten book
            kit.books_stack(B, ox, oy, tz, rnd.uniform(0, 90), n=1, seed=ti)
        elif k == 3:      # a forgotten glove
            rbox(d, "CT_Leather", ox, oy, tz, tz + 0.012, 0.045, 0.035, 0.5)
            for j in range(4):
                rbox(d, "CT_Leather", ox + 0.045 + 0.0, oy + (j - 1.5) * 0.017, tz, tz + 0.01, 0.035, 0.007, 0.2 + 0.1 * j)
        else:             # salt and pepper
            cyl(d, "CT_TileWhite", ox, oy, tz, tz + 0.07, 0.02, 6)
            cyl(d, "CT_Frame", ox + 0.05, oy, tz, tz + 0.07, 0.02, 6)
    # ---- coat stand at the stair exit
    hp = P(3.1, 246, zf)
    kit.hat_stand(B, hp[0], hp[1], zf, 0.0)
    # a cloakroom rail on posts by the stair exit: empty in warm months (the coats are dressing)
    for r_, a_ in ((5.2, 285), (5.4, 295), (5.0, 262), (5.6, 270), (4.8, 300)):
        rp_ = P(r_, a_, zf)
        if _free(B, rp_[0], rp_[1], 0.8, zf):
            kit.coat_rack(B, rp_[0], rp_[1], zf, yaw_to(rp_, (CX, CY)), w=1.2, coats=0)
            _ANCH["rack"] = (rp_[0], rp_[1], zf, yaw_to(rp_, (CX, CY)), 1.2)
            break
    # ---- ice-cream counter: cones in stands behind the tubs, a stack of cups
    a_i = 300
    ic = P(8.6, a_i, zf)
    ywi = math.radians(yaw_to(ic, (CX, CY)))
    fx, fy = math.sin(ywi), -math.cos(ywi)
    tx, ty = math.cos(ywi), math.sin(ywi)
    for u in (-0.55, 0.55):
        cx_, cy_ = ic[0] + tx * u - fx * 0.22, ic[1] + ty * u - fy * 0.22
        cyl(d, "CT_Steel", cx_, cy_, top, top + 0.03, 0.1, 8)
        for j in range(5):
            ang_ = 2 * math.pi * j / 5
            qx, qy = cx_ + 0.045 * math.cos(ang_), cy_ + 0.045 * math.sin(ang_)
            cyl(d, "CT_WoodLight", qx, qy, top + 0.03, top + 0.26, 0.012, 5, r1=0.035)
    for j in range(5):
        cyl(d, "CT_TileWhite", ic[0] + tx * 0.0 - fx * 0.2, ic[1] + ty * 0.0 - fy * 0.2, top + 0.02 * j, top + 0.02 * j + 0.04, 0.04, 6, r1=0.05, top=False)
    # ---- the serving hatch to the kitchen (the gap in the back-bar partition): a pass shelf, plates, a bell
    h = P(7.95, 90, zf)
    rbox(d, "CT_Steel", h[0], h[1], zf + 1.02, zf + 1.06, 0.55, 0.2, 0.0)
    for dx in (-0.55, 0.55):
        rbox(d, "CT_Steel", h[0] + dx, h[1], zf, zf + 1.02, 0.02, 0.02, 0.0)
    kit.plates(B, h[0] - 0.25, h[1], zf + 1.06, 0.0, n=3)
    cyl(d, "CT_Brass", h[0] + 0.3, h[1] - 0.05, zf + 1.06, zf + 1.09, 0.045, 7, r1=0.01)
    cyl(d, "CT_Brass", h[0] + 0.3, h[1] - 0.05, zf + 1.09, zf + 1.1, 0.01, 4)
    arc_band(B.m, "CT_Interior", 7.9, 8.2, 86, 94, zf + 2.25, zf + 2.9)       # closed above the hatch
    for a_ in (85.6, 94.4):                                  # a red frame round the gap so that the hatch reads from the hall
        fp_ = P(8.05, a_)
        rbox(d, "CT_PlasterRed", fp_[0], fp_[1], zf, zf + 2.15, 0.035, 0.17, math.radians(a_ + 90))
    rbox(d, "CT_PlasterRed", h[0], h[1] + 0.08, zf + 2.15, zf + 2.25, 0.6, 0.17, 0.0)
    rbox(d, "CT_PlasterRed", h[0], h[1] - 0.1, zf + 0.98, zf + 1.02, 0.6, 0.12, 0.0)
    # (no light of its own: the bar's glow, 1200 lm a metre off, lights the hatch; plot_perf's 24 lamps in reach)
    ang_k = math.radians(83)                                  # the kitchen's light switch, on the kitchen face by the gap
    kp_ = P(8.22, 83, zf)
    _switch(B, kp_[0], kp_[1], math.degrees(math.atan2(math.cos(ang_k), -math.sin(ang_k))), zf + 1.2, "light_switch_kitchen", "room")
    B.thing("kitchen_hatch", "counter", (h[0] + 0.1, h[1], zf + 1.15), 0.0, role="cook", service="talk")
    hs = P(7.3, 90, zf)
    B.spot("hatch", "stand", (hs[0], hs[1], zf), yaw_to(hs, (CX, CY + 9.0)))



def _polish(B, zf):
    """Interiors pass 2026-12-22: a warm wooden ring under the window tables (the hall was a sea of beige), a darker
    terrazzo walk round the stair well, a radiator sill under the glass with pots and odds on it, the
    sputnik over the well (one real lamp: the well was the darkest place), the barista's own corner behind the bar."""
    d = B.detail
    # ---- floors: a wooden band r 7.25..10.4 (the window ring of tables), a brass strip at its edge; a dark walk round
    # the stair well. Flats a few mm over the slab (the mop's wet strokes are lifted over them, see _dress)
    sk.annulus(d, "CT_Wood", CX, CY, 7.28, R_GLASS - 0.02, 130.0, 410.0, zf + 0.003, n=40)
    sk.annulus(d, "CT_Brass", CX, CY, 7.22, 7.28, 130.0, 410.0, zf + 0.003, n=40)
    sk.annulus(d, "CT_ConcreteDark", CX, CY, CORE_R + 0.04, CORE_R + 0.5, 0.0, 360.0, zf + 0.003, n=32)
    # ---- the sill: a radiator casing all round under the glass (steel front, a wooden top to put things on), open
    # only at the kitchen
    sill_z = zf + 0.42
    arc_band(d, "CT_SteelWhite", R_GLASS - 0.3, R_GLASS - 0.07, 130.0, 410.0, zf, sill_z, n=40, top_mat="CT_WoodLight")
    rs = R_GLASS - 0.19
    things = ((6, "pot", "CT_PlasterRed", "tuft"), (34, "books", None, None), (150, "pot", "CT_PlasterYellow", "cactus"),
              (168, "pot", "CT_PlasterBlue", "flower"), (184, "paper", None, None), (214, "pot", "CT_TileWhite", "tuft"),
              (248, "pot", "CT_PlasterGreen", "cactus"), (302, "mug", None, None), (318, "pot", "CT_PlasterRed", "flower"),
              (352, "pot", "CT_PlasterYellow", "cactus"))
    for k, (a_, what, mat, kind) in enumerate(things):
        q = P(rs, a_)
        if what == "pot":
            sk.pot_plant(B, q[0], q[1], sill_z, a_ * 1.3, pot=mat, kind=kind, seed=k)
        elif what == "books":
            kit.books_stack(B, q[0], q[1], sill_z, a_ + 90.0, n=3, seed=40 + k)
        elif what == "paper":
            kit.newspaper(B, q[0], q[1], sill_z, a_ + 75.0, seed=70)
        else:
            sk.mug(B, q[0], q[1], sill_z, a_, mat="CT_PlasterRed")
    # ---- a brass ring on the ceiling where the dome changes slope (r 5), and a thin one round the light ring: the bare
    # ceiling gets a line to read its shape by (faces turned down, following the slope, 6 mm under it)
    for (r0, r1) in ((4.86, 5.14), (8.62, 8.7)):
        for k in range(40):
            a0, a1 = math.radians(9.0 * k), math.radians(9.0 * (k + 1))
            pts = []
            for (rr, aa) in ((r0, a0), (r0, a1), (r1, a1), (r1, a0)):
                pts.append((CX + rr * math.cos(aa), CY + rr * math.sin(aa), _ceil_z(rr) - 0.006))
            d.face("CT_Brass", pts)             # (r0 -> r0 -> r1 -> r1 along +angle: clockwise from above = faces down)
    # ---- the sputnik over the stair well: the hall's showpiece, seen from the stair as one comes up
    sk.sputnik(B, CX, CY, _ceil_z(0.0), drop=1.6, arms=12, r=0.8, light=True, lumens=650, colour="#FFD0A0", radius=7.0)
    # ---- the barista's corner behind the bar, by the end of the back bar: a stool with her cardigan, a thermos of her
    # own tea, a mug, a broom against the partition
    st = P(7.3, 124.0, zf)
    s_ = kit.stool(B, st[0], st[1], zf, 210.0, h=0.62)
    sk.cardigan(B, st[0], st[1], zf + 0.64, 214.0, mat="CT_PlasterGreen", w=0.34, hang=0.3)
    th = P(7.62, 121.0, zf)
    sk.thermos(B, th[0], th[1], zf, 30.0, mat="CT_PlasterBlue")
    mg = P(6.35, 126.5, zf + 1.05)
    sk.mug(B, mg[0], mg[1], zf + 1.05, 200.0, mat="CT_PlasterYellow")
    br = P(7.75, 56.0, zf)
    sk.broom(B, br[0], br[1], zf, yaw_to(br, P(8.2, 56.0)) + 180.0)
    _leap(B, zf)


# the free arcs of the window ring (no plant, no seat, no stored way within 0.3 m: found by a search over kit pieces,
# spots, things and tools/town/rooms_ways.json, then fixed here so that the ways never chase the furniture)
_BANQ = ((144.5, 168.5), (219.0, 226.0), (238.0, 246.5), (253.0, 261.0), (317.0, 326.0), (351.5, 358.5), (364.0, 377.0),
         (385.0, 396.5))
_SILL_THINGS = (6, 34, 150, 168, 184, 214, 248, 302, 318, 352)


def _leap(B, zf):
    """Leap pass 2026-12-22 (the trailer standard): floor zones (terrazzo with brass lines inside, a parquet ring under
    the window tables, a red runner from the stair round the well to the bar), cloths and flowers on the tables, red
    banquettes in the free arcs of the glass with drapes framing the windows behind them and hanging plants over them, a
    wooden pelmet ring, a blue band and wooden ribs on the ceiling (the ring by the glass reads darker), the bar as the
    warm heart (a fluted wooden front over a glowing strip, a brass foot rail, a wooden canopy with a glowing edge and
    one warm lamp), panelling on the bar's back wall and the kitchen walls."""
    d = B.detail
    # ---- floors
    ck.terrazzo(d, CX, CY, CORE_R + 0.54, 7.22, 0.0, 360.0, zf + 0.003, rows=4)
    ck.terrazzo(d, CX, CY, 7.22, 7.88, 50.0, 130.0, zf + 0.003, rows=1)
    ck.brass_lines(d, CX, CY, (4.0, 6.1), CORE_R + 0.54, 7.22, [15.0 + 30.0 * k for k in range(12)], zf + 0.005,
                   a_skip=(40.0, 140.0))
    ck.parquet(d, CX, CY, 7.3, R_GLASS - 0.3, 130.0, 410.0, zf + 0.005, rows=4, n=84)
    ck.runner_arc(d, CX, CY, 3.0, 3.6, 272.0, 450.0, zf + 0.007)
    ck.runner_radial(d, CX, CY, 90.0, 3.58, 5.0, 0.6, zf + 0.007)
    # ---- the tables: a bud vase with a flower on each while the café is open (off when the chairs go up)
    with B.dress("table_flowers", open=True):
        for ti, t in enumerate(_TBL):
            if ti % 3 == 1:
                continue                         # these already have the day's vase (dress day_tables)
            ang = math.radians(t["a"] + 360.0 * 0.5 / t["ns"] + 180.0 / t["ns"] * 0.0)
            ck.bud_vase(B.detail, t["c"][0] + 0.13 * math.cos(ang + 1.3), t["c"][1] + 0.13 * math.sin(ang + 1.3), t["top"],
                        bloom=("CT_PlasterRed", "CT_PlasterPink", "CT_PlasterYellow")[ti % 3], seed=ti)
    # ---- the window ring: banquettes, drapes framing the glass behind them, a plant hung over the long ones
    for k, (a0, a1) in enumerate(_BANQ):
        ck.banquette(d, CX, CY, a0, a1, zf, seat_mat=("CT_PlasterRed", "CT_PlasterRed", "CT_PlasterGreen")[k % 3],
                     name="banquette_%d" % k)
        L = math.radians(a1 - a0) * 9.9
        if L > 2.0:
            hp_ = P(9.75, (a0 + a1) / 2)
            sk.hanging_pot(B, hp_[0], hp_[1], _ceil_z(9.75), drop=1.45, pot=("CT_PlasterYellow", "CT_TileWhite")[k % 2], seed=k)
    # drapes: a tied-back pair framing every other two-facet window of the ring (not where a pot stands on the sill)
    for k in range(9):
        mA = 142.5 + 30.0 * k
        for m_, side in ((mA, 1), (mA + 15.0, -1)):
            if any(abs(((m_ + side * 1.2) - s_ + 180.0) % 360.0 - 180.0) < 2.6 for s_ in _SILL_THINGS):
                continue
            ck.drape(d, CX, CY, 10.3, m_, side, 7.1, zf + 0.45, w=1.05, z_tie=zf + 1.2, folds=8)
    ck.arc_box(d, "CT_Wood", CX, CY, 10.12, 10.24, 132.0, 408.0, 7.12, 7.42, n=46, top=False, bottom=True, outer=False)
    ck.arc_box(d, "CT_Brass", CX, CY, 10.105, 10.12, 132.0, 408.0, 7.12, 7.14, n=46, top=False, outer=False, ends=False)
    # ---- the ceiling: a deep blue band over the window ring, wooden ribs from the dome's ring to the glass
    ck.ceiling_band(d, "CT_PlasterBlue", CX, CY, 8.72, R_GLASS - 0.02, _ceil_z)
    ck.ceiling_band(d, "CT_PlasterBlue", CX, CY, 4.1, 4.84, _ceil_z)
    ck.ceiling_band(d, "CT_Brass", CX, CY, 0.62, 0.78, _ceil_z, n=24)          # a brass ceiling rose round the sputnik's stem
    ck.ceiling_band(d, "CT_PlasterBlue", CX, CY, 0.78, 1.25, _ceil_z, n=24)
    for k in range(24):
        ck.ceiling_rib(d, "CT_Wood", CX, CY, 7.5 + 15.0 * k, 5.14, R_GLASS - 0.05, _ceil_z)
    # ---- the bar: the warm heart
    ck.arc_box(d, "CT_Wood", CX, CY, 5.775, 5.8, 50.0, 130.0, zf + 0.1, zf + 0.93, n=20, top=False, outer=False, ends=False)
    for k in range(31):                          # the flutes
        a_ = 51.25 + 2.5 * k
        ck.arc_box(d, "CT_WoodLight", CX, CY, 5.752, 5.775, a_ - 0.32, a_ + 0.32, zf + 0.12, zf + 0.91, n=1, top=False,
                   outer=False)
    ck.arc_box(d, "CT_Opal", CX, CY, 5.77, 5.8, 50.0, 130.0, zf + 0.93, zf + 1.0, n=20, top=False, outer=False, ends=False)
    ck.arc_box(d, "CT_WoodLight", CX, CY, 5.66, 5.8, 49.6, 130.4, zf + 1.0, zf + 1.056, n=20, bottom=True, outer=False)
    ck.arc_box(d, "CT_Brass", CX, CY, 5.775, 5.8, 50.0, 130.0, zf, zf + 0.1, n=20, top=False, outer=False, ends=False)
    ck.arc_box(d, "CT_Brass", CX, CY, 5.6, 5.635, 53.0, 127.0, zf + 0.19, zf + 0.225, n=18, bottom=True)
    for a_ in (53.5, 68.0, 82.5, 97.5, 112.0, 126.5):
        ck.arc_box(d, "CT_Brass", CX, CY, 5.635, 5.775, a_ - 0.25, a_ + 0.25, zf + 0.192, zf + 0.222, n=1, bottom=True)
    ck.FOOT.append(("bar_foot_rail", ck.arc_poly(CX, CY, 5.6, 5.8, 53.0, 127.0, 12)))
    ck.arc_box(d, "CT_Wood", CX, CY, 5.7, 7.86, 48.0, 132.0, zf + 2.72, zf + 2.84, n=21, bottom=True)
    ck.arc_box(d, "CT_Opal", CX, CY, 5.685, 5.7, 48.0, 132.0, zf + 2.74, zf + 2.82, n=21, top=False, outer=False, ends=False)
    ck.arc_box(d, "CT_Brass", CX, CY, 5.68, 5.7, 48.0, 132.0, zf + 2.82, zf + 2.845, n=21, outer=False)
    for a_ in (58.0, 74.0, 90.0, 106.0, 122.0):
        q = P(6.25, a_)
        ck.face_out(d, "CT_Opal", [(q[0] + 0.09 * math.cos(2 * math.pi * j / 6), q[1] + 0.09 * math.sin(2 * math.pi * j / 6),
                                    zf + 2.714) for j in range(6)], (0, 0, -1))
    # two tall palms off the two ends of the bar (clear of the ways behind it): tall pieces that break the sightline
    for r_, a_, h_ in ((6.8, 20.0, 2.1), (6.6, 150.0, 1.9)):
        q = P(r_, a_)
        kit.plant(B, q[0], q[1], zf, a_, kind="palm", pot="CT_TileWhite", h=h_, seed=int(a_))
        ck.FOOT.append(("palm_%d" % a_, [(q[0] + 0.32 * math.cos(2 * math.pi * j / 8), q[1] + 0.32 * math.sin(2 * math.pi * j / 8))
                                         for j in range(8)]))
    # the cake vitrine glows: an opal light shelf under each of its two trays
    v = P(6.2, 70.0)
    va = math.radians(70.0 + 90.0)
    for zz in (0.215, 0.435):
        ck.face_out(d, "CT_Opal", [(v[0] + math.cos(va) * sx * 0.53 - math.sin(va) * sy * 0.24,
                                    v[1] + math.sin(va) * sx * 0.53 + math.cos(va) * sy * 0.24, zf + 1.05 + zz)
                                   for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))], (0, 0, -1))
    bl_ = P(6.5, 90.0)
    B.lamp((bl_[0], bl_[1], zf + 2.6), lumens=1200, colour="#FFB070", radius=5.5, fixture=False)
    # ---- life on the banquettes: a cushion here, a paper there, somebody's string bag
    for k, (a0, a1) in enumerate(_BANQ):
        am = (a0 + a1) / 2
        if k % 2 == 0:
            ck.arc_box(d, ("CT_PlasterYellow", "CT_PlasterBlue", "CT_PlasterGreen", "CT_PlasterPink")[k // 2 % 4], CX, CY, 9.74, 9.86,
                       a0 + 1.0, a0 + 3.0, zf + 0.44, zf + 0.75, n=1)
        if k in (1, 4, 6):
            q = P(9.75, am + 1.5)
            kit.newspaper(B, q[0], q[1], zf + 0.44, am + 75.0, seed=90 + k)
        if k == 3:
            q = P(9.78, a1 - 2.0)
            sk.paper_bag(B, q[0], q[1], zf + 0.44, am, fill="CT_Leaf", seed=k)
    # ---- walls: wooden panelling under the back bar's shelves, a dado and green paint on the kitchen walls' café faces
    for a0, a1 in ((52.0, 85.4), (94.6, 128.0)):
        # (inside the partition's own facets: its chords sag 14 mm, so the panels stand 30 mm off its arc)
        ck.arc_box(d, "CT_Wood", CX, CY, 7.865, 7.87, a0, a1, zf, zf + 1.4, n=8, top=False, outer=False, ends=False)
        ck.arc_box(d, "CT_Brass", CX, CY, 7.85, 7.875, a0, a1, zf + 1.4, zf + 1.43, n=8, outer=False, ends=False)
    for a_w, side in ((52.0, -1), (128.0, 1)):
        ar = math.radians(a_w)
        tx, ty = -math.sin(ar), math.cos(ar)
        nrm = (tx * side, ty * side)
        p0 = P(8.25, a_w)
        p1 = P(R_GLASS - 0.1, a_w)
        q0 = (p0[0] + nrm[0] * 0.08, p0[1] + nrm[1] * 0.08)
        q1 = (p1[0] + nrm[0] * 0.08, p1[1] + nrm[1] * 0.08)
        ck.dado(d, q0, q1, zf, nrm, h=0.95, upper="CT_PlasterGreen", top=2.88)


# ------------------------------------------------------------------------------------------------ round 9: light by time of day
# Only the lamps' lumens / colour / radius change (no lamp added, moved or removed; kinds unchanged): see _r9lightkit.
import _r9lightkit as _r9lk  # noqa: E402

R9_LIGHT = [
    # the bar wall's two cool-white wash lights glared on the white ceiling band at every hour: warm and lower
    (2.381, 21.887, 7.25, 300, "#FFD8A8", None, "bar wash"),
    (-2.381, 21.887, 7.25, 300, "#FFD8A8", None, "bar wash"),
    # the centre light over the hall lit the ceiling disc into one white sheet: half of it, the bar keeps its 1200 lm
    (0.0, 13.0, 7.6, 300, "#FFC890", None, "hall centre"),
    # the bar's amber light sat right under the ceiling and burnt a white disc into it: a little lower in lumens
    (0.0, 19.5, 6.9, 1000, None, None, "bar"),
] + [
    # the ring of eleven 520 lm downlights made the floor one even field: each table now a softer pool, darker between
    (x, y, z, 340, None, None, "table downlight") for x, y, z in (
        (7.124, 8.549, 6.17), (8.38, 13.586, 6.17), (6.619, 18.172, 6.17), (-7.893, 15.873, 6.17), (-8.395, 13.293, 6.17),
        (-6.964, 8.303, 6.17), (-2.873, 5.107, 6.17), (-4.157, 15.4, 6.27), (-4.636, 11.758, 6.27), (4.636, 11.758, 6.27),
        (4.511, 14.642, 6.27))
]


_build_r8 = build


def build(B):
    _build_r8(B)
    _r9lk.retune(B, R9_LIGHT)
