"""Workers' club / house of culture (a cinema + club rooms): constructivist, raw concrete with red accents. Original
design in the spirit of the Soviet workers' clubs of 1927-30 (Melnikov, the Vesnin brothers, Golosov, Ilya Golosov's
"Zuev" club): auditorium volumes thrust out of the upper storeys towards the street. Not a copy of any building.

Plot 35 x 30 m, max 18 m. Footprint x -17.5..17.5, y -3.5..30 (the cantilevers overhang the pavement by up to 3.5 m),
height 18.0 m.
Massing (z up, street at y < 3):
  ground foyer     x +-17.5, y 3..12.6, 5 m high, glazed front (4 big bays between concrete piers, the double door
                   "main" in the middle under a red canopy); ENTERABLE.
  cinema hall      x +-17.5, y 12.6..30, 10.5 m high, concrete box with ribs and a high band of windows; ENTERABLE: raked
                   floor (10 rows, rise 0.16 m, going 1.3 m) falling towards the screen on the foyer-side wall; two doors
                   from the foyer flank the screen; a side exit on the east wall (y 22).
  club storeys     z 5.6..: left block 13 m, tall centre block 18 m (projection tower), right block 12 m.
  three cantilevered auditorium volumes on the front (hollow shells, closed top and soffit):
      A (left)   plan trapezoid, z 6.0..12.4, slanted front, ribbon windows
      B (centre) wedge in profile: soffit and roof both rise towards the street, z 7..17.2 at the front, 6.5 m jut,
                 carries the signage: a red panel (CT_PlasterRed) and a CT_Neon band without text, red edge strips
      C (right)  parallelogram plan, z 6.4..10.8, slanted the other way, windows on the front and east side
Not residential: no flats. Windows are all kind "public" (lit by the building's hours): 3 or 4 per volume face, foyer glazing,
  hall clerestory.
Spots (life sim; yaw = direction the user of the spot faces, 0 = -y toward the street): "counter" (ticket counter in the
  foyer, customers face +y = 180), 4 "bench" in the foyer, 350 "seat" (5 blocks x 7 x 10 rows, yaw 0 faces the screen).
Entrances: "main" (street, double leaves, 3.2 m), "side" (east exit, kind "side", 2.2 m). The two foyer->hall doors are
  plain holes (2.0 x 2.5 m, no door actors), at x = +-13 in the wall y = 12.6.
Collision: steps of the raked floor are in the shell; seats and screen are detail (no collision).
Ideas for later: a stage and curtain, a stair inside the foyer to the club rooms (upper floors are empty shells),
  a projection booth window in the tower, film posters on the foyer wall (a texture slot), hanging lamps.
"""
import math

import furn_int3 as fu
import interior_kit as kit
import _homekit as hk
import _culturekit as ck
import dress_kit as dk
import night_kit as nk
from citykit import box, prism
from _cons_util import wall, win, hface, rect

INFO = {
    "name_ru": "Рабочий клуб (кинотеатр)", "name_en": "Workers' Club",
    "style": "constructivism", "use": "public",
    "inspired_by": "Soviet workers' clubs 1927-30 (Melnikov's clubs, Golosov's Zuev club: cantilevered auditorium "
                   "volumes, signage bands, raw concrete and red)",
}

X0, X1 = -17.5, 17.5
YF, YD, YB = 3.0, 12.6, 30.0     # front wall, foyer/hall divider, back wall
ZF = 5.0                          # foyer ceiling
HZ = 10.5                         # hall wall top
ZL, ZC, ZRt = 13.0, 18.0, 12.0    # left, centre, right block tops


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


def build(B):
    m, det = B.m, B.detail
    # ------------------------------------------------------------ floors, ceilings, roofs
    prism(m, "CT_ConcreteDark", rect(X0, X1, YF, YB), -0.4, 0.0, top=False, bottom=False)
    hface(m, "CT_Floor", rect(X0, X1, YF, YD), 0.0, True)
    hface(m, "CT_Paving", rect(X0 - 0.5, X1 + 0.5, -4.2, YF), 0.0, True)
    prism(m, "CT_Concrete", rect(X0, X1, YF, YD), ZF, 5.6, top=False, bottom=False)
    hface(m, "CT_Interior", rect(X0, X1, YF, YD), ZF, False)
    hface(m, "CT_Interior", rect(X0, X1, YD, YB), HZ, False)
    hr = rect(X0 - 0.15, X1 + 0.15, YD, YB + 0.15)
    prism(m, "CT_Concrete", hr, HZ, 11.1, top=False, bottom=False)
    hface(m, "CT_Roof", hr, 11.1, True)
    for (xa, xb, zt) in ((X0, -7.5, ZL), (-7.5, 7.5, ZC), (7.5, X1, ZRt)):
        hface(m, "CT_Roof", rect(xa, xb, YF, YD), zt, True)
    # ------------------------------------------------------------ front wall, ground (foyer glazing)
    p0, p1 = (X0, YF), (X1, YF)
    bays = [(0.7, 7.5), (8.2, 14.8), (20.2, 26.8), (27.5, 34.3)]
    holes = [(a, b, 0.4, 4.6) for a, b in bays] + [(15.9, 19.1, 0.0, 2.9), (15.9, 19.1, 3.2, 4.6)]
    wall(B, p0, p1, 0.0, ZF, "CT_Concrete", holes=holes, depth=0.4, mat_in="CT_Interior")
    for a, b in bays:
        win(B, p0, p1, a, b, 0.4, 4.6, kind="public", cols=4, rows=2, inset=0.2, frame=0.06)
    win(B, p0, p1, 15.9, 19.1, 3.2, 4.6, kind="public", cols=4, rows=1, inset=0.2, frame=0.06)
    # front wall, upper blocks
    wall(B, p0, (-7.5, YF), 5.0, ZL, "CT_Concrete", holes=[(8.5, 9.5, 7.0, 12.0)], depth=0.4)
    win(B, p0, (-7.5, YF), 8.5, 9.5, 7.0, 12.0, kind="public", rows=4, inset=0.2, frame=0.05)
    wall(B, (-7.5, YF), (7.5, YF), 5.0, ZC, "CT_Concrete", depth=0.4)
    wall(B, (7.5, YF), p1, 5.0, ZRt, "CT_Concrete", holes=[(0.5, 1.5, 7.0, 11.0)], depth=0.4)
    win(B, (7.5, YF), p1, 0.5, 1.5, 7.0, 11.0, kind="public", rows=4, inset=0.2, frame=0.05)
    # red fins beside the centre block, entrance canopy
    for xa, xb in ((-7.5, -6.0), (6.0, 7.5)):
        box(m, "CT_PlasterRed", xa, xb, YF - 1.0, YF, 5.6, ZC)
        box(det, "CT_Neon", (xa + xb) / 2 - 0.05, (xa + xb) / 2 + 0.05, YF - 1.08, YF - 1.0, 6.5, ZC - 1.0)
    box(m, "CT_SteelRed", -2.6, 2.6, -0.5, YF, 3.6, 3.8)
    for x in (-2.4, 2.4):
        box(det, "CT_SteelRed", x - 0.07, x + 0.07, -0.4, -0.26, 0.0, 3.6)
    B.entrance("main", (0.0, YF, 0.0), 0.0, width=3.2, height=2.9, kind="street", leaves=2)
    # ------------------------------------------------------------ side walls
    # west: club storeys + foyer side, hall
    wall(B, (X0, YD), (X0, YF), 0.0, ZL, "CT_Concrete", holes=[(1.5, 6.0, 0.8, 4.0), (1.0, 8.6, 7.0, 10.6)],
         depth=0.4, mat_in="CT_Interior")
    win(B, (X0, YD), (X0, YF), 1.5, 6.0, 0.8, 4.0, kind="public", cols=3, rows=1, inset=0.2)
    win(B, (X0, YD), (X0, YF), 1.0, 8.6, 7.0, 10.6, kind="public", cols=6, rows=1, inset=0.2)
    wins_side = [16.4, 20.5, 27.5]
    wall(B, (X0, YB), (X0, YD), 0.0, HZ, "CT_Concrete",
         holes=[(YB - y - 1.2, YB - y + 1.2, 8.0, 9.6) for y in wins_side], depth=0.4, mat_in="CT_Interior")
    for y in wins_side:
        win(B, (X0, YB), (X0, YD), YB - y - 1.2, YB - y + 1.2, 8.0, 9.6, kind="public", cols=2, rows=1, inset=0.2)
    # east
    wall(B, (X1, YF), (X1, YD), 0.0, ZRt, "CT_Concrete", holes=[(3.5, 7.5, 0.8, 4.0), (1.0, 8.6, 7.0, 10.6)],
         depth=0.4, mat_in="CT_Interior")
    win(B, (X1, YF), (X1, YD), 3.5, 7.5, 0.8, 4.0, kind="public", cols=3, rows=1, inset=0.2)
    win(B, (X1, YF), (X1, YD), 1.0, 8.6, 7.0, 10.6, kind="public", cols=6, rows=1, inset=0.2)
    yx = 22.0
    holes = [(yx - YD - 1.1, yx - YD + 1.1, 0.0, 2.6)] + [(y - YD - 1.2, y - YD + 1.2, 8.0, 9.6) for y in wins_side]
    wall(B, (X1, YD), (X1, YB), 0.0, HZ, "CT_Concrete", holes=holes, depth=0.4, mat_in="CT_Interior")
    for y in wins_side:
        win(B, (X1, YD), (X1, YB), y - YD - 1.2, y - YD + 1.2, 8.0, 9.6, kind="public", cols=2, rows=1, inset=0.2)
    B.entrance("side", (X1, yx, 0.96), 90.0, width=2.2, height=2.6, kind="side", leaves=1)
    box(m, "CT_PlasterRed", X1, X1 + 0.12, yx - 1.5, yx + 1.5, 2.8, 3.5)
    box(det, "CT_Neon", X1 + 0.12, X1 + 0.18, yx - 1.0, yx + 1.0, 3.0, 3.25)
    # back wall
    xs = [-13.2, -8.8, -4.4, 0.0, 4.4, 8.8, 13.2]
    wall(B, (X1, YB), (X0, YB), 0.0, HZ, "CT_Concrete", holes=[(X1 - x - 1.2, X1 - x + 1.2, 8.0, 9.6) for x in xs],
         depth=0.4, mat_in="CT_Interior")
    for x in xs:
        win(B, (X1, YB), (X0, YB), X1 - x - 1.2, X1 - x + 1.2, 8.0, 9.6, kind="public", cols=2, rows=1, inset=0.2)
    # ribs on the hall (back and sides)
    for i in range(8):
        x = -15.4 + 4.4 * i
        box(m, "CT_ConcreteDark", x - 0.4, x + 0.4, YB, YB + 0.45, 0.0, HZ)
    for y in (14.4, 18.4, 25.6, 29.4):
        box(m, "CT_ConcreteDark", X1, X1 + 0.45, y - 0.4, y + 0.4, 0.0, HZ)
        box(m, "CT_ConcreteDark", X0 - 0.45, X0, y - 0.4, y + 0.4, 0.0, HZ)
    # back walls of the upper blocks (seen above the hall roof)
    wall(B, (-7.5, YD), (X0, YD), 11.1, ZL, "CT_Concrete", depth=0.4)
    wall(B, (7.5, YD), (-7.5, YD), 11.1, ZC, "CT_Concrete", depth=0.4)
    wall(B, (X1, YD), (7.5, YD), 11.1, ZRt, "CT_Concrete", depth=0.4)
    wall(B, (-7.5, YF), (-7.5, YD), ZL, ZC, "CT_Concrete", depth=0.4)       # centre block west face above the left block
    wall(B, (7.5, YD), (7.5, YF), ZRt, ZC, "CT_Concrete", depth=0.4)         # east face above the right block
    # ------------------------------------------------------------ divider wall foyer / hall (doors flank the screen)
    wall(B, (X1, YD), (X0, YD), 0.0, HZ, "CT_Interior", holes=[(3.5, 5.5, 0.0, 2.5), (29.5, 31.5, 0.0, 2.5)],
         depth=0.4, mat_in="CT_Interior", back=True)
    # foyer -> hall doors (kind "inner"): pos on the foyer face of the divider, yaw 0 = the door faces -y (the foyer)
    B.entrance("hall_e", (13.0, YD - 0.4, 0.0), 0.0, width=2.0, height=2.5, kind="inner", leaves=1, to="hall")
    B.entrance("hall_w", (-13.0, YD - 0.4, 0.0), 0.0, width=2.0, height=2.5, kind="inner", leaves=1, to="hall")
    # ------------------------------------------------------------ the three cantilevered volumes
    _volume_a(B)
    _wedge_b(B)
    _volume_c(B)
    # ------------------------------------------------------------ interior: foyer
    _foyer(B)
    _hall_decor(B)
    _deepen(B)
    _polish(B)
    _leap(B)
    _floor_fix(B)
    # ------------------------------------------------------------ interior: hall
    y0 = 14.55
    rows, going, rise = 10, 1.3, 0.16
    hface(m, "CT_Floor", rect(-17.1, 17.1, YD, y0), 0.0, True)           # the flat floor in front of the first row
    for i in range(rows):
        ye = y0 + going * (i + 1) + (0.0 if i < rows - 1 else YB - 0.4 - y0 - going * rows)
        if 4 <= i <= 6:                                  # the side exit (east wall, y 22) opens onto a flat landing
            box(m, "CT_Floor", -17.1, 14.0, y0 + going * i, ye, 0.0, rise * (i + 1))
            if i == 6:
                box(m, "CT_Floor", 14.0, 17.1, y0 + going * 4, ye, 0.0, rise * 6)
        else:
            box(m, "CT_Floor", -17.1, 17.1, y0 + going * i, ye, 0.0, rise * (i + 1))
    centres = [-11.6, -5.8, 0.0, 5.8, 11.6]
    _hall_seats(B, centres, y0, rows, going, rise)
    # stage step, screen on the divider wall, folded curtains, valance
    box(m, "CT_WoodLight", -9.6, 9.6, YD, 13.7, 0.0, 0.4, faces="xXyYZ")
    kit.cinema_screen(B, 0.0, YD + 0.0, 0.0, 180.0, w=12.2, h=5.6, zb=2.7, picture="screen_film_0")
    for sgn in (-1, 1):
        a_, b_ = (7.8, 9.6) if sgn > 0 else (-9.6, -7.8)
        for k in range(6):
            fx0 = a_ + k * (b_ - a_) / 6
            box(det, "CT_SteelRed" if k % 2 else "CT_PlasterRed", fx0, fx0 + (b_ - a_) / 6, YD, YD + (0.5 if k % 2 else 0.28), 0.4, 9.0)
        box(det, "CT_Steel", sgn * 8.7 - 0.3, sgn * 8.7 + 0.3, 13.0, 13.5, 0.4, 1.2)                # speaker stack
    box(det, "CT_SteelRed", -9.6, 9.6, YD, YD + 0.6, 8.75, 9.4)
    box(det, "CT_Neon", -9.6, 9.6, YD + 0.6, YD + 0.64, 8.75, 8.85, faces="y")
    # projection window at the back (frame + dark recess; the wall itself is not cut)
    yb = YB - 0.4
    for (xa, xb, za, zb) in ((-0.8, 0.8, 6.2, 7.5),):
        box(det, "CT_Steel", xa, xb, yb - 0.45, yb, za, zb)
        box(det, "CT_Frame", xa + 0.12, xb - 0.12, yb - 0.47, yb - 0.45, za + 0.12, zb - 0.12, faces="y")
        box(det, "CT_Neon", xa + 0.55, xb - 0.55, yb - 0.49, yb - 0.47, za + 0.45, za + 0.75, faces="y")
    for xx in (-4.4, 4.4):
        box(det, "CT_Steel", xx - 0.3, xx + 0.3, yb - 0.3, yb, 6.2, 6.9)                          # speakers
    # light switches inside the hall: by each foyer door (on the hall face of the divider) and by the side exit
    _switch(B, 11.5, YD, 180.0, 1.3, "light_switch_hall_e", "hall")
    _switch(B, -11.5, YD, 180.0, 1.3, "light_switch_hall_w", "hall")
    _switch(B, X1 - 0.4, 23.7, 270.0, 2.65, "light_switch_hall_exit", "hall")
    # exit signs over the hall doors and the side exit
    for xx in (-13.0, 13.0):
        box(det, "CT_Neon", xx - 0.4, xx + 0.4, YD, YD + 0.06, 2.62, 2.85, faces="y")
    box(det, "CT_Neon", X1 - 0.06, X1, 21.6, 22.4, 2.7, 2.93, faces="x")
    # side exit: threshold block in the wall opening and outside steps along the wall
    zl = rise * 6
    box(m, "CT_Concrete", X1 - 0.4, X1, yx - 1.1, yx + 1.1, 0.0, zl, faces="yYZ")
    box(m, "CT_Concrete", X1, X1 + 1.0, yx - 1.1, yx + 1.1, 0.0, zl, faces="xXyYZ")
    for k in range(5):
        box(m, "CT_Concrete", X1, X1 + 1.0, yx + 1.1 + 0.3 * k, yx + 1.1 + 0.3 * (k + 1), 0.0, zl - 0.16 * (k + 1), faces="xXyYZ")
    det_pts = [(X1 + 0.97, yx - 1.1), (X1 + 0.97, yx + 1.1 + 1.5)]
    B.railing(det_pts, zl, h=0.95, mat="CT_Steel", post=1.2)
    B.footprint = [(X0, -3.5), (X1, -3.5), (X1, yx - 1.1), (X1 + 1.0, yx - 1.1), (X1 + 1.0, yx + 2.6), (X1, yx + 2.6),
                   (X1, YB + 0.45), (X0, YB + 0.45)]
    # lamps: the foyer's are pools over its places (_leap_lamps: 12 that were a flat grid + 2), hall 3 x 5, warm
    _leap_lamps(B)
    for lx in (-12.0, -6.0, 0.0, 6.0, 12.0):
        for ly in (16.5, 21.5, 26.5):
            B.lamp((lx, ly, HZ - 0.3), lumens=650, colour="#FFC890", radius=9.0)
    B.height = ZC
    B.note("350 seats; three cantilevered volumes; side exit east")


def _closed_top_bottom(B, poly, z0, z1):
    hface(B.m, "CT_Concrete", poly, z1, True)
    hface(B.m, "CT_ConcreteDark", poly, z0, False)


def _volume_a(B):
    z0, z1 = 6.0, 12.4
    P = [(-17.5, YF), (-9.5, YF), (-9.5, -1.0), (-17.5, -3.0)]          # clockwise: walls walked the other way
    _closed_top_bottom(B, P, z0, z1)
    wf0, wf1 = (-17.5, -3.0), (-9.5, -1.0)
    L = math.hypot(8.0, 2.0)
    holes = [(0.6, 2.9, 7.6, 11.2), (3.5, 4.5, 7.6, 11.2), (5.1, 7.4, 7.6, 11.2)]
    wall(B, wf0, wf1, z0, z1, "CT_Concrete", holes=holes, depth=0.4, mat_in="CT_Concrete")
    for a, b, *_ in holes:
        win(B, wf0, wf1, a, b, 7.6, 11.2, kind="public", cols=3 if b - a > 2 else 1, rows=2, inset=0.2, frame=0.05)
    # a red band under the roof edge
    wall(B, (-17.5, YF), (-17.5, -3.0), z0, z1, "CT_Concrete", holes=[(0.8, 5.2, 7.6, 11.2)], depth=0.4)
    win(B, (-17.5, YF), (-17.5, -3.0), 0.8, 5.2, 7.6, 11.2, kind="public", cols=4, rows=2, inset=0.2, frame=0.05)
    wall(B, (-9.5, -1.0), (-9.5, YF), z0, z1, "CT_Concrete", depth=0.4)
    # red band across the slanted front
    d = (8.0 / L, 2.0 / L)
    n = (d[1], -d[0])
    B.m.face("CT_PlasterRed", [(wf0[0] + n[0] * 0.05, wf0[1] + n[1] * 0.05, 11.5), (wf1[0] + n[0] * 0.05, wf1[1] + n[1] * 0.05, 11.5),
                                (wf1[0] + n[0] * 0.05, wf1[1] + n[1] * 0.05, 12.0), (wf0[0] + n[0] * 0.05, wf0[1] + n[1] * 0.05, 12.0)])


def _volume_c(B):
    z0, z1 = 6.4, 10.8
    P = [(9.5, YF), (17.5, YF), (17.5, -3.5), (9.5, -0.5)]
    _closed_top_bottom(B, P, z0, z1)
    wf0, wf1 = (9.5, -0.5), (17.5, -3.5)
    holes = [(0.5, 3.6, 7.8, 10.2), (4.4, 7.5, 7.8, 10.2)]
    wall(B, wf0, wf1, z0, z1, "CT_Concrete", holes=holes, depth=0.4)
    for a, b in ((0.5, 3.6), (4.4, 7.5)):
        win(B, wf0, wf1, a, b, 7.8, 10.2, kind="public", cols=3, rows=1, inset=0.2, frame=0.05)
    wall(B, (17.5, -3.5), (17.5, YF), z0, z1, "CT_Concrete", holes=[(1.5, 5.5, 7.8, 10.2)], depth=0.4)
    win(B, (17.5, -3.5), (17.5, YF), 1.5, 5.5, 7.8, 10.2, kind="public", cols=3, rows=1, inset=0.2, frame=0.05)
    wall(B, (9.5, YF), (9.5, -0.5), z0, z1, "CT_Concrete", depth=0.4)


def _wedge_b(B):
    m = B.m
    xa, xb = -6.0, 6.0
    yf = -3.5
    zb0, zb1 = 9.0, 17.2           # front bottom / top
    zk0, zk1 = 7.0, 16.0           # at the back (y = YF)
    # soffit (faces down) and roof (faces up), sloping towards the street
    m.face("CT_ConcreteDark", [(xa, YF, zk0), (xb, YF, zk0), (xb, yf, zb0), (xa, yf, zb0)][::-1])
    m.face("CT_Concrete", [(xa, YF, zk1), (xb, YF, zk1), (xb, yf, zb1), (xa, yf, zb1)][::-1])
    # side faces (x = xa faces -x; x = xb faces +x)
    m.face("CT_Concrete", [(xa, YF, zk0), (xa, yf, zb0), (xa, yf, zb1), (xa, YF, zk1)])
    m.face("CT_Concrete", [(xb, yf, zb0), (xb, YF, zk0), (xb, YF, zk1), (xb, yf, zb1)])
    # front wall: three window groups
    f0, f1 = (xa, yf), (xb, yf)
    holes = [(0.7, 2.3, 9.8, 13.0), (5.2, 6.8, 9.8, 13.0), (9.7, 11.3, 9.8, 13.0)]
    wall(B, f0, f1, zb0, zb1, "CT_Concrete", holes=holes, depth=0.4)
    for a, b, z0, z1 in holes:
        win(B, f0, f1, a, b, z0, z1, kind="public", cols=2, rows=3, inset=0.2, frame=0.05)
    # signage: red board + neon band, red edge strips
    box(m, "CT_PlasterRed", -5.4, 5.4, yf - 0.2, yf, 14.3, 16.7)
    box(B.detail, "CT_Neon", -5.4, 5.4, yf - 0.1, yf, 13.6, 14.0)
    for a, b in ((-6.0, -5.6), (5.6, 6.0)):
        box(m, "CT_PlasterRed", a, b, yf - 0.15, yf, zb0, zb1)


def _hall_seats(B, centres, y0, rows, going, rise):
    """Rows of folding cinema seats (kit.cinema_row, 7 seats a block); the 350 'seatN' spots sit on the seats. A few
    seat things (the hero sits and watches the film)."""
    n = 0
    for i in range(rows):
        top = rise * (i + 1)
        yc = y0 + going * i + going / 2
        for bi, cx in enumerate(centres):
            r = kit.cinema_row(B, cx, yc, top, 0.0, n=7, mat="CT_PlasterRed" if (i + bi) % 2 == 0 else "CT_SteelRed",
                               solid=False)
            for k in range(7):
                n += 1
                sx, sy, sz, syaw = r["seats"][k]
                B.spot("seat%d" % n, "seat", (sx, yc, top), 0.0)
            if i in (1, 4, 7) or (i == 9 and bi in (0, 2, 4)):
                B.thing("seat_r%d_b%d" % (i + 1, bi + 1), "screen", (cx, yc, top + 0.45), 0.0, what="cinema", height=0.45)
        for ax in (-8.7, -2.9, 2.9, 8.7):                 # aisle lights on the risers
            box(B.detail, "CT_Neon", ax - 0.14, ax + 0.14, y0 + going * i - 0.03, y0 + going * i, rise * i, rise * i + 0.07)


def _hall_decor(B):
    """The auditorium walls: framed film posters between the ribs, an extinguisher, plants at the stage."""
    xw, xe = X0 + 0.4, X1 - 0.4
    west = (("poster_cons_3", 15.8), ("poster_sun_1", 19.6), ("poster_health", 23.4), ("poster_cons_4", 27.2))
    for nm, y in west:
        kit.poster(B, xw, y, 0.0, 90.0, name=nm, w=1.15, zc=3.7)
    east = (("poster_birds_0", 16.2), ("poster_safety", 18.6), ("travel_2", 25.6), ("kids_0", 28.0))
    for nm, y in east:
        kit.poster(B, xe, y, 0.0, 270.0, name=nm, w=1.15, zc=3.7)
    kit.fire_extinguisher(B, xe, 24.4, 1.28, 270.0)
    kit.plant(B, -15.6, 13.6, 0.0, 0.0, kind="palm", pot="CT_PlasterRed", h=2.2)
    kit.plant(B, 15.6, 13.6, 0.0, 0.0, kind="palm", pot="CT_PlasterRed", h=2.2)
    B.thing("hall_board_w", "board", (xw, 21.6, 1.6), 90.0, topic="cinema")
    kit.notice_board(B, xw, 21.6, 0.0, 90.0, w=1.2, zc=1.6, seed=3)
    B.thing("hall_stage_step", "screen", (0.0, 13.2, 0.9), 180.0, what="cinema")


def _foyer(B):
    """Ground foyer 35 x 8.8 m (inner faces x +-17.1, y 3.4..12.2): ticket office, buffet, cloakroom along the divider
    wall, poster wall, hobby corners (chess + radio amateurs in the west, dance in the east), a lounge, benches."""
    det = B.detail
    yp = YD - 0.4                      # the foyer face of the divider wall
    yw = YF + 0.4                      # the inner face of the front wall
    # ---------------------------------------------------------------- ticket office (the booth shell stays)
    kit.shop_counter(B, -9.0, 11.0, 0.0, 0.0, w=5.7, d=0.6, h=1.05, top="CT_WoodLight", front="CT_PlasterBlue", till=False)
    kit.cash_register(B, -7.4, 11.0, 1.05, 0.0)
    kit.telephone(B, -10.6, 11.15, 1.05, 180.0)
    kit.books_stack(B, -9.0, 11.1, 1.05, 0.0, n=3, seed=2)
    kit.cup(B, -8.2, 11.2, 1.05, 0.0)
    kit.sign_plate(B, -9.0, 10.6, 0.0, 0.0, name="sign_till", w=3.0, zc=2.35)
    kit.chair(B, -10.2, 11.75, 0.0, 0.0, kind="school", mat="CT_PlasterRed")
    kit.filing_cabinet(B, -6.5, yp, 0.0, 0.0)
    kit.wall_clock(B, -11.2, yp, 0.0, 0.0, zc=2.4, face="clock_1")
    kit.table_lamp(B, -11.2, 11.2, 1.05, 0.0)
    B.spot("ticket_counter", "counter", (-9.0, 10.2, 0.0), 180.0)
    B.spot("ticket_work", "work", (-9.0, 11.75, 0.0), 0.0)
    B.thing("ticket_counter", "counter", (-9.0, 11.0, 1.05), 0.0, role="clerk", service="tickets")
    # ---------------------------------------------------------------- cloakroom
    kit.shop_counter(B, -15.8, 10.2, 0.0, 0.0, w=2.4, d=0.6, h=1.05, top="CT_WoodLight", front="CT_SteelRed", till=False)
    kit.coat_rack(B, -15.8, 11.75, 0.0, 0.0, w=2.4, coats=0, seed=5)   # coats come from the cloak_* dressing sets
    kit.coat_rack(B, -15.8, 11.2, 0.0, 180.0, w=2.4, coats=0, seed=6, solid=False)
    kit.sign_plate(B, -15.8, yp, 0.0, 0.0, name="sign_cloakroom", w=1.9, zc=2.7)
    kit.plates(B, -16.6, 10.2, 1.05, 0.0, n=2)
    kit.hat_stand(B, -14.55, 9.0, 0.0, 0.0)
    B.spot("coat_check", "counter", (-15.8, 9.3, 0.0), 180.0)
    B.spot("coat_work", "work", (-15.8, 10.95, 0.0), 0.0)
    B.thing("coat_check", "counter", (-15.8, 10.2, 1.05), 0.0, role="clerk", service="cloakroom")
    # ---------------------------------------------------------------- buffet
    # round 9: the club's own buffet, not the canteen's coral counter: a walnut body with dark buttoned-leather
    # panels between its battens, a pale "marble" top (the white glazed slot, polished) edged in brass
    bar = kit.bar_counter(B, 0.0, 10.4, 0.0, 0.0, w=8.6, d=0.65, h=1.05, taps=0, back=True, seed=4,
                          mat="CT_Wood", front="CT_Leather", top="CT_TileWhite")
    kit.samovar(B, -3.6, 10.35, 1.05, 0.0)
    for k in range(4):
        kit.cup(B, -2.6 + 0.3 * k, 10.2, 1.05, 0.0)
    kit.plates(B, -0.8, 10.3, 1.05, 0.0, n=3)
    kit.teapot(B, 0.5, 10.4, 1.05, 0.0)
    nk.lone_lamp(B, -1.25, 10.45, 1.05, 0.0, lumens=240)      # left on over the buffet when the club is shut
    kit.glass(B, 1.0, 10.2, 1.05, 0.0)
    kit.glass(B, 1.2, 10.3, 1.05, 0.0)
    kit.bottles(B, 2.2, 10.45, 1.05, 0.0, n=3, seed=1)
    kit.cash_register(B, 3.5, 10.45, 1.05, 0.0)
    kit.sign_plate(B, 0.0, yp, 0.0, 0.0, name="sign_buffet", w=2.6, zc=2.6)
    B.spot("buffet", "counter", (0.0, 9.5, 0.0), 180.0)
    B.spot("buffet_work", "work", (0.0, 11.2, 0.0), 0.0)
    B.thing("buffet", "counter", (0.0, 10.4, 1.05), 0.0, role="clerk", service="bar", shop="club_buffet")
    for k, (tx, ty) in enumerate(((-3.9, 7.2), (3.9, 7.2), (8.4, 7.2))):
        kit.table_round(B, tx, ty, 0.0, 0.0, r=0.38, h=1.0, mat="CT_WoodLight")
        B.spot("buffet_table_%d" % (k + 1), "table", (tx, ty, 0.0), 0.0)
        for j, (ox, oy, yw_) in enumerate(((0.0, -0.75, 180.0), (0.0, 0.75, 0.0))):
            B.spot("buffet_stand_%d_%d" % (k + 1, j + 1), "stand", (tx + ox, ty + oy, 0.0), yw_)
    # ---------------------------------------------------------------- poster wall (east of the buffet) and banners
    for k, nm in enumerate(("cinema_0", "cinema_1", "cinema_2", "cinema_3")):
        kit.poster(B, 6.55 + 1.35 * k, yp, 0.0, 0.0, name=nm, w=1.05, zc=1.95)
    box(det, "CT_Steel", 5.75, 11.05, yp - 0.02, yp, 0.95, 1.03)                       # poster-wall rail
    B.thing("poster_wall", "board", (8.4, yp - 0.02, 1.95), 0.0, topic="cinema")
    # (the three cloth banners that hung here gave way to the mosaic frieze, _leap)
    kit.sign_plate(B, -13.0, yp, 0.0, 0.0, name="sign_cinema", w=1.6, zc=2.85)
    kit.sign_plate(B, 13.0, yp, 0.0, 0.0, name="sign_quiet", w=1.6, zc=2.85)
    kit.wall_clock(B, 4.9, yp, 0.0, 0.0, zc=3.0, face="clock_2")
    kit.poster(B, -9.65, yw, 0.0, 180.0, name="travel_0", w=0.55, zc=1.7)
    kit.poster(B, 9.65, yw, 0.0, 180.0, name="travel_1", w=0.55, zc=1.7)
    kit.poster(B, -2.15, yw, 0.0, 180.0, name="poster_sun_2", w=0.5, zc=1.7)
    kit.poster(B, 2.15, yw, 0.0, 180.0, name="cinema_4", w=0.5, zc=1.7)
    # ---------------------------------------------------------------- front-wall benches (kept spots)
    for i, x in enumerate((-13.0, -5.0, 5.0, 13.0)):
        r = kit.bench(B, x, yw + 0.28, 0.0, 180.0, w=2.0, kind="park")
        B.spot("foyer_bench%d" % (i + 1), "bench", (x, yw + 0.4, 0.0), 180.0)
        B.thing("foyer_seat_%d" % (i + 1), "seat", (x, yw + 0.4, 0.45), 180.0, height=0.45)
    for x in (-6.0, 6.0):
        B.column_round(x, 8.0, 0.0, ZF, 0.35, mat="CT_Concrete", segs=14)
    # ---------------------------------------------------------------- west: chess corner and radio amateurs
    kit.rug(B, -14.0, 6.0, 0.0, 0.0, w=4.4, d=3.0, name="rug_3")
    kit.bookshelf(B, X0 + 0.4, 4.0, 0.0, 90.0, w=0.9, topic="old", seed=11)
    kit.bookshelf(B, X0 + 0.4, 5.0, 0.0, 90.0, w=0.9, topic="modern", seed=12)
    B.thing("shelf_chess", "shelf", (X0 + 0.6, 4.0, 1.3), 90.0, topic="chess")
    B.thing("shelf_radio", "shelf", (X0 + 0.6, 5.0, 1.3), 90.0, topic="engineering")
    kit.picture(B, X0 + 0.4, 6.05, 0.0, 90.0, name="chess_board", w=0.55, zc=1.6)
    for k, cx in enumerate((-15.2, -12.8)):
        kit.chess_table(B, cx, 6.2, 0.0, 0.0, seed=k)
        kit.chair(B, cx, 5.55, 0.0, 180.0, kind="wood")
        kit.chair(B, cx, 6.85, 0.0, 0.0, kind="wood")
        B.thing("chess_%d" % (k + 1), "play", (cx, 6.2, 0.72), 0.0, what="chess")
        B.spot("chess_seat_%d" % (k + 1), "seat", (cx, 5.55, 0.0), 180.0)
    kit.table(B, -8.45, 5.4, 0.0, 0.0, w=2.7, d=0.8, mat="CT_WoodLight")      # QA r8: 2.2 m left the lamp and the typewriter half in the air
    for k, rx in enumerate((-9.2, -8.55, -7.9)):
        kit.radio(B, rx, 5.45, 0.75, 0.0)
    kit.table_lamp(B, -9.6, 5.4, 0.75, 0.0)
    kit.typewriter(B, -7.4, 5.25, 0.75, 0.0)
    kit.chair(B, -9.0, 6.1, 0.0, 0.0, kind="school")
    kit.chair(B, -8.0, 6.1, 0.0, 0.0, kind="school")
    B.thing("radio_club_table", "craft", (-8.6, 5.4, 0.78), 180.0, what="workbench")
    B.thing("radio_seat", "seat", (-9.0, 6.1, 0.45), 0.0, height=0.45)
    # things to touch (docs/city_interiors.md "Things to open and pick up"): the radio amateurs' kettle and the note
    # they leave each other, the dance teacher's photo by the record player
    hk.table_kettle(B, "radio_kettle", -7.25, 5.68, 0.75, 180.0)
    hk.note_left(B, "radio_note", -8.25, 5.12, 0.75, yaw=180.0)
    kit.plant(B, -16.5, 8.7, 0.0, 0.0, kind="ficus", pot="CT_PlasterBlue", h=1.6)
    kit.plant(B, -10.5, 4.1, 0.0, 0.0, kind="fern", pot="CT_PlasterGreen", h=0.7)
    # ---------------------------------------------------------------- east: dance floor, piano, lounge
    box(det, "CT_WoodLight", 10.9, 16.9, 4.4, 8.6, 0.0, 0.02, faces="xXyYZ")
    box(det, "CT_ConcreteDark", 10.9, 16.9, 4.4, 4.46, 0.02, 0.025, faces="Z")           # inlaid border lines
    box(det, "CT_ConcreteDark", 10.9, 16.9, 8.54, 8.6, 0.02, 0.025, faces="Z")
    box(det, "CT_ConcreteDark", 10.9, 10.96, 4.4, 8.6, 0.02, 0.025, faces="Z")
    box(det, "CT_ConcreteDark", 16.84, 16.9, 4.4, 8.6, 0.02, 0.025, faces="Z")
    kit.table(B, 15.0, 3.75, 0.0, 0.0, w=0.8, d=0.5, h=0.65, mat="CT_WoodLight")
    kit.record_player(B, 15.0, 3.75, 0.65, 0.0)
    hk.photo_frame(B, "dance_photo", 15.0, 3.75, 180.0, top=0.65, side=0.3)
    kit.piano(B, X1 - 0.43, 4.2, 0.0, 270.0)
    kit.stool(B, 16.0, 4.2, 0.0, 90.0)
    kit.mirror(B, X1 - 0.4, 5.55, 0.0, 270.0, zc=1.5, w=0.8, h=1.7)
    B.thing("hall_piano", "play", (X1 - 0.8, 4.2, 1.0), 270.0, what="piano")
    B.thing("dance_floor", "sport", (13.8, 6.5, 0.0), 0.0, what="dance")
    B.thing("dance_mirror", "board", (X1 - 0.42, 5.55, 1.5), 270.0, topic="view")
    kit.sofa(B, X1 - 0.6, 9.6, 0.0, 270.0, seats=2, mat="CT_PlasterBlue")
    kit.coffee_table(B, 15.5, 9.6, 0.0, 90.0, w=0.9, d=0.5)
    kit.armchair(B, 15.1, 11.2, 0.0, 0.0, mat="CT_PlasterRed")
    kit.rug(B, 15.6, 10.2, 0.0, 0.0, w=2.6, d=2.8, name="rug_1")
    kit.magazine_rack(B, 16.3, yp, 0.0, 0.0, w=0.9)
    kit.newspaper(B, 15.5, 9.55, 0.42, 0.0)
    kit.cup(B, 15.4, 9.75, 0.42, 0.0)
    kit.notice_board(B, X1 - 0.4, 11.6, 0.0, 270.0, w=0.9, zc=1.6, seed=7)
    kit.plant(B, 13.9, 11.3, 0.0, 0.0, kind="monstera", pot="CT_PlasterYellow", h=1.5)
    B.thing("lounge_sofa", "seat", (X1 - 0.9, 9.6, 0.45), 270.0, height=0.45)
    B.thing("lounge_armchair", "seat", (15.1, 11.2, 0.45), 0.0, height=0.45)
    B.thing("magazines", "shelf", (16.3, yp - 0.15, 1.0), 0.0, topic="local")
    B.thing("foyer_board", "board", (X1 - 0.45, 11.6, 1.6), 270.0, topic="club")
    # seated café tables (west of the lane and east of the columns)
    # the west table and the buffet's tables are cleared after hours (dress "day_cafe" / "night_cafe", docs/city_night.md);
    # the dominoes table keeps its game and its chairs
    for k, (tx, ty) in enumerate(((-8.8, 8.7), (7.2, 5.0))):
        kit.table_round(B, tx, ty, 0.0, 0.0, r=0.45, h=0.75)
        if k == 1:                                       # the east table is for dominoes
            _dominoes(B, tx - 0.18, ty - 0.14, 0.75, 0.0)
            B.thing("cafe_dominoes", "play", (tx, ty, 0.78), 0.0, what="dominoes")
            cs = kit.around_table(B, tx, ty, 0.8, 0.8, 0.0, per_side=(1, 1, 1, 1), chair_fn=kit.chair, kind="wood")
        else:
            with B.dress("day_cafe", open=True):
                kit.cup(B, tx + 0.1, ty, 0.75, 0.0)
                kit.vase(B, tx - 0.1, ty + 0.1, 0.75, 0.0, seed=k)
                cs = kit.around_table(B, tx, ty, 0.8, 0.8, 0.0, per_side=(1, 1, 1, 1), chair_fn=kit.chair, kind="wood")
                for bx, by in ((-3.9, 7.2), (3.9, 7.2), (8.4, 7.2)):
                    kit.cup(B, bx + 0.12, by - 0.05, 1.0, 0.0)
                    kit.glass(B, bx - 0.12, by + 0.1, 1.0, 0.0)
            with B.dress("night_cafe", open=False):
                nk.chairs_up_round(B, tx, ty, 0.75, n=2, r=0.45, kind="wood", a0=0.0, seed=k)
                for yy, yw in ((-0.38, 180.0), (0.38, 0.0)):      # the other two pushed in under the table
                    kit.chair(B, tx, ty + yy, 0.0, yw, kind="wood")
        B.thing("cafe_seat_%d" % (k + 1), "seat", (cs[0]["seats"][0][0], cs[0]["seats"][0][1], 0.45), cs[0]["seats"][0][3],
                height=0.45)
    # (the cone pendants over the buffet and the corners: now the globes, green shades and mirror ball of _leap)


def _rod(m, x, y, z0, z1, r, mat, segs):
    prism(m, mat, [(x + r * math.cos(2 * math.pi * k / segs), y + r * math.sin(2 * math.pi * k / segs))
                   for k in range(segs)], z0, z1)


def _deepen(B):
    """Second pass: the chess ladder, the radio amateurs' corner, a door with a rehearsal behind it, the ticket stubs,
    the buffet menu, the lost-property stand, the old film tins on the stage step and the extra people's spots."""
    det = B.detail
    yp = YD - 0.4
    xw, xe = X0 + 0.4, X1 - 0.4
    # ---------------------------------------------------------------- chess ladder (chalk board, west wall)
    xb = xw + 0.65                      # a standing board (the wall here is a window)
    kit.blackboard(B, xb, 7.25, 0.0, 90.0, w=0.95, h=0.75, zb=0.9, writing="board_3")
    for yl in (6.74, 7.71):
        box(det, "CT_Wood", xb - 0.1, xb + 0.0, yl, yl + 0.05, 0.0, 1.75)
    box(det, "CT_Wood", xb - 0.1, xb + 0.0, 6.74, 7.76, 1.7, 1.75)
    B.thing("chess_ladder", "board", (xb + 0.06, 7.25, 1.28), 90.0, topic="chess")
    B.spot("chess_ladder_stand", "stand", (xb + 1.0, 7.25, 0.0), 270.0)
    for k, cx in enumerate((-15.2, -12.8)):                 # the second seat of each board
        B.spot("chess_seat_%db" % (k + 1), "seat", (cx, 6.85, 0.0), 0.0)
    # ---------------------------------------------------------------- radio amateurs: two sets on the table
    B.thing("radio_set_a", "craft", (-9.3, 5.45, 0.92), 180.0, what="radio")
    B.thing("radio_set_b", "craft", (-7.9, 5.45, 0.92), 180.0, what="radio_set")
    box(det, "CT_Steel", -8.32, -8.18, 5.62, 5.74, 0.75, 0.78)                  # a morse key on a bakelite base
    box(det, "CT_Rubber", -8.34, -8.16, 5.60, 5.76, 0.75, 0.765)
    box(det, "CT_Rubber", -8.95, -8.8, 5.62, 5.72, 0.75, 0.78)                  # headphones, one cup each
    box(det, "CT_Rubber", -8.77, -8.62, 5.62, 5.72, 0.75, 0.78)
    for k, rx in enumerate((-9.0, -8.0)):
        B.spot("radio_seat_%d" % (k + 1), "seat", (rx, 6.1, 0.0), 0.0)
    # ---------------------------------------------------------------- a door in the east wall with a rehearsal behind
    box(det, "CT_PlasterGreen", xe - 0.18, xe, 6.55, 8.35, 0.0, 2.55, faces="xyYZz")      # a plywood partition built in
    xd = xe - 0.18                                                                         # front of the window
    box(det, "CT_WoodLight", xd - 0.09, xd, 6.95, 7.95, 0.0, 2.1, faces="xyYZz")
    box(det, "CT_Wood", xd - 0.06, xd - 0.02, 7.03, 7.87, 0.06, 2.04, faces="xyYZz")
    box(det, "CT_Brass", xd - 0.09, xd - 0.04, 7.78, 7.84, 0.98, 1.02, faces="xyYZz")
    box(det, "CT_PlasterRed", xd - 0.12, xd, 7.25, 7.65, 2.18, 2.34, faces="xyYZz")  # the red "quiet" lamp over it
    box(det, "CT_Neon", xd - 0.125, xd - 0.12, 7.3, 7.6, 2.21, 2.31, faces="x")
    B.lamp((xd - 0.4, 7.45, 2.35), lumens=110, colour="#FF5A40", radius=2.4)
    B.thing("rehearsal_door", "board", (xd - 0.06, 7.45, 1.4), 270.0, topic="rehearsal")
    B.spot("rehearsal_listen", "stand", (xd - 0.8, 7.45, 0.0), 90.0)
    # ---------------------------------------------------------------- dance floor and piano: people's places
    for k, (dx, dy, dyaw) in enumerate(((12.3, 5.4, 90.0), (13.2, 5.4, 270.0), (14.8, 7.6, 90.0), (15.7, 7.6, 270.0))):
        B.spot("dance_stand_%d" % (k + 1), "stand", (dx, dy, 0.0), dyaw)
    B.spot("piano_stool", "seat", (16.0, 4.2, 0.0), 90.0)
    B.spot("lounge_seat_1", "seat", (X1 - 0.9, 9.3, 0.0), 270.0)
    B.spot("lounge_seat_2", "seat", (X1 - 0.9, 9.9, 0.0), 270.0)
    # ---------------------------------------------------------------- ticket stubs on the box-office counter
    box(det, "CT_WoodLight", -7.0, -6.6, 10.72, 10.88, 1.05, 1.07)
    box(det, "CT_WoodLight", -7.0, -6.6, 10.72, 10.74, 1.07, 1.11)
    box(det, "CT_WoodLight", -7.0, -6.6, 10.86, 10.88, 1.07, 1.11)
    for k, c in enumerate(("CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterBlue", "CT_PlasterRed", "CT_PlasterYellow")):
        box(det, c, -6.95 + 0.07 * k, -6.9 + 0.07 * k, 10.75, 10.84, 1.07, 1.1 + 0.005 * k)
    B.thing("ticket_stubs", "board", (-6.8, 10.8, 1.14), 0.0, topic="stubs")
    # ---------------------------------------------------------------- buffet menu board (divider wall)
    kit.menu_board(B, -5.1, yp, 0.0, 0.0, name="menu_1", w=0.8, zc=1.9)
    B.thing("buffet_menu", "board", (-5.1, yp - 0.04, 1.9), 0.0, topic="prices")
    # ---------------------------------------------------------------- lost property: an umbrella bucket by the hat stand
    _rod(det, -13.95, 9.05, 0.0, 0.34, 0.17, "CT_Steel", 12)
    for k, (ox, oy, hh) in enumerate(((-0.06, 0.0, 0.92), (0.04, 0.05, 0.84), (0.05, -0.05, 0.78))):
        _rod(det, -13.95 + ox, 9.05 + oy, 0.3, hh, 0.012, "CT_Wood", 6)
    B.thing("lost_property", "board", (-14.55, 9.0, 1.45), 0.0, topic="lost")
    # ---------------------------------------------------------------- the old film tins on the stage step, a seat in row 1
    for k, (tx, tw) in enumerate(((-2.4, 0.36), (-1.9, 0.3))):
        box(det, "CT_Steel", tx - tw / 2, tx + tw / 2, 13.0, 13.0 + tw, 0.4, 0.44)
        box(det, "CT_Brass", tx - 0.04, tx + 0.04, 13.0 + tw / 2 - 0.04, 13.0 + tw / 2 + 0.04, 0.44, 0.455)
    box(det, "CT_Paper", -2.2, -1.95, 13.5, 13.65, 0.4, 0.42)                    # the label, still unread
    B.thing("reel_seat", "screen", (0.0, 15.2, 0.16 + 0.45), 0.0, what="cinema", height=0.45)
    _third(B)
    _dress(B)
    import os
    if os.environ.get("KIT_CHECK"):
        print("KITCHECK", kit.check(B))


def _third(B):
    """Third layer: the cloakroom as a place, the ticket window, the projection booth seen from the hall, the buffet's
    little things, the hobby corners' walls."""
    det = B.detail
    yp = YD - 0.4
    # ---- cloakroom: a bell, number tags on the counter, a key board on the wall
    _rod(det, -14.95, 10.1, 1.05, 1.08, 0.06, "CT_Brass", 10)
    _rod(det, -14.95, 10.1, 1.08, 1.12, 0.045, "CT_Brass", 10)
    box(det, "CT_Brass", -14.97, -14.93, 10.08, 10.12, 1.12, 1.15)
    for k in range(6):
        box(det, "CT_Brass", -16.1 + 0.11 * k, -16.1 + 0.11 * k + 0.07, 10.0, 10.07, 1.05, 1.062)
    box(det, "CT_WoodLight", -14.05, -13.35, yp - 0.03, yp, 1.2, 1.95)
    for r in range(3):
        for c in range(5):
            x = -13.95 + 0.14 * c
            z = 1.32 + 0.22 * r
            box(det, "CT_Brass", x, x + 0.05, yp - 0.05, yp - 0.03, z, z + 0.05)
            box(det, "CT_Steel", x + 0.015, x + 0.035, yp - 0.07, yp - 0.05, z - 0.07, z - 0.04)
    # ---- ticket window: price card, seating plan of the hall (geometry), a roll of tickets
    kit.menu_board(B, -7.7, yp, 0.0, 0.0, name="price_1", w=0.55, zc=1.85)
    box(det, "CT_PlasterBlue", -10.75, -10.05, yp - 0.03, yp, 1.4, 1.95)
    box(det, "CT_WoodLight", -10.78, -10.02, yp - 0.04, yp - 0.03, 1.37, 1.98)
    box(det, "CT_Paper", -10.70, -10.10, yp - 0.045, yp - 0.03, 1.77, 1.80)           # the screen on the plan
    for bl in range(5):
        for row in range(6):
            x = -10.70 + 0.12 * bl
            z = 1.44 + 0.05 * row
            box(det, "CT_PlasterRed", x, x + 0.1, yp - 0.045, yp - 0.03, z, z + 0.035)
    _rod(det, -8.6, 10.85, 1.05, 1.1, 0.06, "CT_PlasterRed", 12)
    box(det, "CT_Paper", -8.56, -8.46, 10.8, 10.95, 1.05, 1.052)
    # ---- the projection booth: two portholes in the back wall, tins on a shelf, a red "film running" lamp
    yb = YB - 0.4
    for px in (-1.1, 1.1):
        box(det, "CT_Steel", px - 0.3, px + 0.3, yb - 0.1, yb, 5.1, 5.7, faces="xXyZzy")
        box(det, "CT_Rubber", px - 0.22, px + 0.22, yb - 0.115, yb - 0.1, 5.18, 5.62, faces="y")
        box(det, "CT_Neon", px - 0.04, px + 0.04, yb - 0.12, yb - 0.115, 5.36, 5.44, faces="y")
    box(det, "CT_PlasterRed", -0.15, 0.15, yb - 0.08, yb, 5.95, 6.1, faces="xXyZz")
    kit.wall_shelf(B, 3.6, yb, 0.0, 180.0, w=1.2, zt=5.0, props=False)
    for k in range(4):
        box(det, "CT_Steel", 3.1 + 0.28 * k, 3.1 + 0.28 * k + 0.24, yb - 0.3, yb - 0.06, 5.0, 5.05 + 0.05 * (k % 2))
        box(det, "CT_Brass", 3.2 + 0.28 * k, 3.2 + 0.28 * k + 0.04, yb - 0.2, yb - 0.16, 5.05, 5.07 + 0.05 * (k % 2))
    # ---- buffet: tumblers in holders, a honey cake under a wire cloche
    for k, hx in enumerate((-3.2, -3.0)):
        _rod(det, hx, 10.55, 1.05, 1.12, 0.035, "CT_Steel", 8)
        _rod(det, hx, 10.55, 1.07, 1.13, 0.028, "CT_Glass", 8)
    ck.cloche(B, 2.92, 10.4, 1.05, 0.0, cake="CT_PlasterYellow", icing="CT_Paper", r=0.15)   # the buns' wire cloche
    # ---- radio room: QSL-card stand with diplomas on its back
    xs_, ys_ = -8.6, 4.62
    box(det, "CT_Plaster", xs_ - 0.8, xs_ + 0.8, ys_ - 0.03, ys_ + 0.03, 0.85, 2.0)         # pale back: the diplomas read against it
    for lx in (-0.75, 0.75):
        box(det, "CT_Wood", xs_ + lx - 0.04, xs_ + lx + 0.04, ys_ - 0.12, ys_ + 0.12, 0.0, 0.85)
    kit.notice_board(B, xs_, ys_ + 0.03, 0.0, 180.0, w=1.5, zc=1.45, seed=21)
    cols = ("CT_PlasterRed", "CT_PlasterYellow", "CT_PlasterBlue", "CT_PlasterGreen", "CT_PlasterPink")
    for k in range(10):
        x = xs_ - 0.68 + 0.15 * k
        z = 1.2 + 0.28 * (k % 2)
        box(det, cols[k % 5], x, x + 0.11, ys_ + 0.07, ys_ + 0.075, z, z + 0.075)
    for k, nm in enumerate(("paper_letter", "paper_typed", "paper_drawing")):
        kit.picture(B, xs_ - 0.52 + 0.52 * k, ys_ - 0.03, 0.0, 0.0, name=nm, w=0.4, zc=1.5)
    # ---- dance shoes on a rack by the floor
    kit.shoe_rack(B, 11.58, YF + 0.4, 0.0, 180.0, w=0.8, rows=3)     # (2026-12-22: clear of the new curtains)


def _dress(B):
    """Lived-in dressing (docs/city_dress.md): the cloakroom's coats by the season, wet umbrellas at the doors on rain
    days, the buffet's leftovers after lunch and in the evenings, a book left in the lounge, flowers on holidays."""
    # ---- the cloakroom: both rails, exactly one of the three seasonal sets shows in every month
    with B.dress("cloak_winter", months=(12, 1, 2)):
        dk.coats_on_rail(B, -15.8, 11.75, 0.0, 0.0, w=2.4, share=0.6, season="winter", seed=5)
    with B.dress("cloak_winter_b", months=(12, 1, 2)):
        dk.coats_on_rail(B, -15.8, 11.2, 0.0, 180.0, w=2.4, share=0.5, season="winter", seed=6)
    with B.dress("cloak_autumn", months=(3, 4, 10, 11)):
        dk.coats_on_rail(B, -15.8, 11.75, 0.0, 0.0, w=2.4, share=0.5, season="autumn", seed=5)
    with B.dress("cloak_autumn_b", months=(3, 4, 10, 11)):
        dk.coats_on_rail(B, -15.8, 11.2, 0.0, 180.0, w=2.4, share=0.3, season="autumn", seed=6)
    with B.dress("cloak_summer", months=(5, 6, 7, 8, 9)):
        dk.coats_on_rail(B, -15.8, 11.75, 0.0, 0.0, w=2.4, share=0.12, season="summer", seed=5)
    # ---- the main door: wet mats, umbrellas drying, a stand, galoshes
    with B.dress("door_rain", weather=("rain", "wet")):
        dk.doormat_wet(B, -0.7, 4.05, 0.01, 0.0)          # over the red runner and the terrazzo (2026-12-22 floor), not in them
        dk.doormat_wet(B, 0.7, 4.05, 0.01, 0.0)
        dk.umbrella_open(B, -2.7, 5.0, 0.0, 30, seed=1)
        dk.umbrella_open(B, 2.6, 5.2, 0.0, 200, seed=2)
        dk.umbrella_stand(B, -1.9, 3.75, 0.0, 0, n=3, seed=3)
        dk.boots(B, 1.9, 3.8, 0.0, 5, kind="galoshes", seed=4)
    with B.dress("door_winter", months=(12, 1, 2), weather_not=("rain",)):
        dk.boots(B, -1.9, 3.8, 0.0, -5, kind="felt", seed=5)
        dk.boots(B, 1.9, 3.8, 0.0, 8, kind="felt", seed=6)
    # ---- the buffet and the round tables after lunch, and in the evenings of the cinema sessions
    with B.dress("buffet_lunch", hours=(13, 16), chance=0.75):
        dk.plate_crumbs(B, 4.0, 10.2, 1.05, 0.0, seed=7)
        dk.plate_crumbs(B, -8.8, 8.45, 0.75, 0.0, seed=8)
    with B.dress("buffet_evening", hours=(18, 23.5), weekdays=(4, 5, 6, 2)):
        kit.glass(B, 3.9, 7.2, 1.0, 0.0)
        kit.cup(B, 8.6, 7.3, 1.0, 0.0)
        kit.cup(B, 7.3, 4.8, 0.75, 0.0)
        dk.plate_crumbs(B, 6.9, 5.2, 0.75, 20.0, seed=9)
    with B.dress("club_evening", hours=(17, 23)):
        kit.cup(B, -8.2, 5.7, 0.75, 0.0)
        kit.cup(B, -15.2, 6.6, 0.72, 0.0)
        kit.cup(B, -12.8, 6.6, 0.72, 0.0)
    # a trace of a visit (docs/city_dress.md "Traces of a visit"): after a show the stubs and a sweet wrapper on the floor in
    # front of a few seats and on a seat, till the morning's cleaner (rows of _hall_seats: y0 14.55, going 1.3, rise 0.16)
    with B.dress("cinema_stubs", visit=("cinema_evening", "cinema_day"), at="-CINEMA", keep=12.0):
        for n, (row, cx, k, on_seat) in enumerate(((1, -5.8, 2, False), (2, 0.0, 4, True), (4, 5.8, 1, False),
                                                    (5, -11.6, 5, False), (7, 0.0, 0, False), (8, 11.6, 3, True))):
            yc = 14.55 + 1.3 * row + 0.65
            sx = cx - 1.925 + k * 0.55 + 0.275
            if on_seat:
                dk.ticket_stubs(B, sx, yc - 0.08, 0.16 * (row + 1) + 0.462, 15.0 * n, n=2, wrapper=False, seed=n)
            else:
                dk.ticket_stubs(B, sx, yc - 0.62, 0.16 * (row + 1), 25.0 * n, n=1 + n % 3, seed=n)
    with B.dress("lounge_book", hours=(10, 22), chance=0.6):
        dk.book_face_down(B, 15.55, 9.3, 0.42, 15.0, seed=10)
    # ---- the cleaner's morning before the doors open (7..10): the foyer between the buffet tables mopped (docs/city_night.md)
    with B.dress("night_cleaner", hours=(7, 10), open=False):
        nk.wet_floor(B, 0.0, 6.1, 0.014, 0.0, w=2.6, d=1.4, seed=11)     # over the star and the runner (floor cards up to 12 mm)
        nk.mop_bucket(B, 1.75, 5.55, 0.0, 30.0, seed=11)
    with B.dress("festive_flowers", festival="any"):
        kit.vase(B, -9.8, 10.95, 1.05, 0.0, seed=31)
        kit.vase(B, 1.65, 10.3, 1.05, 0.0, seed=32)


def _polish(B):
    """Looks pass (2026-12-22): the foyer as a culture house, not a waiting hall: a terrazzo star under a sputnik
    chandelier in the middle of the lobby, leather banquettes round both columns, the photo circle's exhibition on two
    screens either side of the door lane, the club's wall newspaper over the chess shelves and its honour board over the
    lounge; the staff's own things at the ticket window and the cloakroom; in the cinema hall timber acoustic battens
    and tulip sconces along both side walls, the evening's spare chairs stacked by the stage. No things, no spots."""
    det = B.detail
    yp = YD - 0.4
    # ---- the lobby's middle: a star set into the floor, the chandelier over it (the one new lamp: warm, low)
    ck.floor_medallion(det, 0.0, 7.9, 0.004, r=1.25)
    ck.sputnik(B, 0.0, 7.9, ZF, drop=1.5, arms=12, r=0.8, light=True, lumens=650, colour="#FFC27A", radius=7.0, seed=5)
    # ---- banquettes round the two columns
    for x in (-6.0, 6.0):
        ck.column_seat(B, x, 8.0, 0.0, rc=0.35, r=0.95, mat="CT_Leather" if x < 0 else "CT_PlasterRed")
    # ---- (the photo circle's two screens moved to the display corners, _leap)
    # ---- tall palms in tubs before the two middle piers of the glazed front
    for x in (-9.65, 9.65):
        kit.palm(B, x, YF + 0.75, 0.0, 0.0, h=2.9, fronds=9, pot="CT_ConcreteWhite", seed=int(x))
    # ---- walls: the wall newspaper over the chess shelves, the honour board over the lounge
    ck.wall_newspaper(B, X0 + 0.4, 5.0, 0.0, 90.0, w=2.4, h=1.0, zc=2.75, seed=2,
                      cells=("paper_typed", "news_1", "notice_0", "paper_letter"))
    ck.honour_board(B, 15.7, yp, 0.0, 0.0, w=2.2, h=1.15, zc=2.3, cols=6, rows=2, seed=7)   # under the frieze
    # round 10: the board is read (tools/city/content/x_p_club2.json club_honours; the look point at its lower row, 1.9 m)
    B.thing("foyer_honours", "board", (15.7, yp - 0.05, 1.9), 0.0, topic="honours")
    B.spot("foyer_honours_stand", "stand", (15.95, yp - 0.75, 0.0), 180.0)
    # ---- the ticket clerk's things: a cardigan on her chair, a flask and a mug, her photo
    ck.cardigan(B, -10.2, 11.95, 0.86, 0.0, mat="CT_PlasterGreen", w=0.38, hang=0.28)
    ck.thermos(B, -10.05, 11.3, 1.05, 0.0, mat="CT_PlasterRed")
    ck.mug(B, -9.75, 11.32, 1.05, 30.0)
    ck.photo_card(B, -11.6, 11.3, 1.05, 10.0)
    # ---- the cloakroom attendant's knitting, the buffet's broom behind the counter
    ck.knitting(B, -15.25, 10.28, 1.05, 15.0, mat="CT_PlasterPink")
    ck.broom(B, 4.65, 11.95, 0.0, 0.0)
    # ---- cinema hall: acoustic battens high on the side walls, tulip sconces between the posters
    ck.slat_panels(det, (X0 + 0.4, 29.4), (X0 + 0.4, 13.0), 4.8, 7.4, pitch=0.24)
    ck.slat_panels(det, (X1 - 0.4, 13.0), (X1 - 0.4, 29.4), 4.8, 7.4, pitch=0.24)
    for y in (17.7, 21.5, 25.3):
        ck.sconce(B, X0 + 0.4, y, 0.0, 90.0, zc=4.3, kind="tulip")
    for y in (17.4, 24.2, 26.8):
        ck.sconce(B, X1 - 0.4, y, 0.0, 270.0, zc=4.3, kind="tulip")
    # the evening's spare chairs stacked in the west aisle by the screen
    ck.chair_stack(B, -16.55, 15.3, 0.0, 90.0, n=6, mat="CT_PlasterRed")


def _leap_lamps(B):
    """The foyer's light as pools over its places instead of a flat grid (2026-12-22, round 3): the twelve ceiling lamps
    of the grid moved down to the buffet's globes, the bottle wall, the ticket window, the cloakroom, the chess shades,
    the radio set's table lamp, the two lounge groups' floor lamps, the dominoes, the dance floor, the poster wall and
    the lounge, plus two new (the second lounge group, the club's display). Warm, softer, the corners left darker. The
    fixtures are drawn by _leap (fixture=False here)."""
    for pos, lm, col, rad in (
            ((-1.6, 10.3, 3.0), 600, "#FFB46A", 5.0),      # the buffet's globes
            ((1.6, 10.3, 3.0), 600, "#FFB46A", 5.0),
            ((0.0, 11.5, 1.95), 320, "#FFC27A", 3.2),      # the lit bottle wall
            ((-9.0, 11.0, 3.0), 420, "#FFD2A0", 4.5),      # the ticket window
            ((-15.8, 10.9, 3.1), 360, "#FFD2A0", 4.0),     # the cloakroom
            ((-14.0, 6.2, 2.4), 520, "#FFE2B0", 4.8),      # the green shades over the chess
            ((-9.6, 5.4, 1.15), 240, "#FFD08A", 3.0),      # the radio amateurs' table lamp
            ((-10.3, 4.8, 1.5), 400, "#FFC890", 4.0),    # the west lounge's floor lamp
            ((-4.65, 6.4, 1.5), 320, "#FFC890", 3.5),      # the reading nook's floor lamp (new)
            ((7.2, 5.0, 2.75), 360, "#FFD8A8", 3.8),       # the dominoes table
            ((13.9, 6.5, 4.1), 650, "#FFC4B8", 6.0),       # the dance floor, round the mirror ball
            ((8.4, 11.6, 2.7), 480, "#FFE6C8", 4.2),       # tonight's posters under their spot bar
            ((16.65, 10.8, 1.5), 360, "#FFC890", 3.8),     # the lounge's floor lamp
            ((-12.7, 8.45, 2.7), 380, "#FFE0C0", 4.0)):    # the club's display, before its cups (new)
        B.lamp(pos, lumens=lm, colour=col, radius=rad, fixture=False)


def _leap(B):
    """Round 3 (2026-12-22): the town's grand evening foyer. Wood dado round the walls and a long constructivist mosaic
    frieze over the doors and the buffet (skyline, sun, sea, gear and film reel); red velvet curtains with pelmets
    framing the four big windows; the columns dressed (capitals, brass bands) and a beamed ceiling; a dark terrazzo
    border round the floor. Two lounge groups (armchairs, low table, rug, floor lamp, tall plant) round the window
    benches; the club's display island (trophy cabinets back to back between two vitrines) between the chess corner and
    the ticket window; the photo circle's screens now part the dance floor and the poster wall. The buffet as a warm
    island: a lit bottle wall in a wooden frame, a glow strip under the counter's lip, globes low over it, bar stools,
    cakes under cloches. A spot bar over tonight's posters and a sandwich board in the lane; green shades over the
    chess; a mirror ball over the dance floor. No things, no spots (all stay where they were)."""
    det = B.detail
    yp, yw = YD - 0.4, YF + 0.4
    xw, xe = X0 + 0.4, X1 - 0.4
    # ---------------------------------------------------------------- walls: dado, frieze
    ck.wainscot(det, (xe, yp), (xw, yp), 0.0, h=1.0, mat=ck.WOOD, rail=ck.WOODL, pitch=0.95,
                gaps=[(xe - 14.05, xe - 11.95), (xe + 11.95, xe + 14.05)])
    ck.wainscot(det, (xw, yp), (xw, 11.1), 0.0, h=1.0, mat=ck.WOOD, rail=ck.WOODL)                   # west, by the cloakroom
    ck.wainscot(det, (xw, 11.1), (xw, 6.6), 0.0, h=0.72, mat=ck.WOOD, rail=ck.WOODL)                 # under the window
    ck.wainscot(det, (xw, 6.6), (xw, yw), 0.0, h=1.0, mat=ck.WOOD, rail=ck.WOODL)
    ck.wainscot(det, (xe, yw), (xe, 6.5), 0.0, h=1.0, mat=ck.WOOD, rail=ck.WOODL)                    # east, by the piano
    ck.wainscot(det, (xe, 6.5), (xe, 10.5), 0.0, h=0.72, mat=ck.WOOD, rail=ck.WOODL)
    ck.wainscot(det, (xe, 10.5), (xe, yp), 0.0, h=1.0, mat=ck.WOOD, rail=ck.WOODL)
    ck.frieze(det, (xe, yp), (xw, yp), 3.3, 4.62, seed=27)
    # sconces flanking the two hall doors (decor)
    for x in (-14.35, -11.75, 11.65, 14.35):
        ck.sconce(B, x, yp, 0.0, 0.0, zc=2.45, kind="tulip")
    # ---------------------------------------------------------------- the windows: curtains on rods under pelmets
    for a, b in ((-16.8, -10.0), (-9.3, -2.7), (2.7, 9.3), (10.0, 16.8)):
        a_, b_ = (a, b) if b < 16.0 else (a, 16.3)             # the east drape stops short of the piano
        ck.soft_curtains(B, (a_ + b_) / 2, yw, 0.0, 180.0, w=b_ - a_, h=4.56, mat="CT_SteelRed", open_=0.64, tie=0.36, depth=0.6,
                         pleat=0.16)
        box(det, ck.WOOD, a - 0.3, b + 0.3, yw, yw + 0.2, 4.6, ZF - 0.01, faces="xXYz")
        box(det, "CT_Brass", a - 0.3, b + 0.3, yw + 0.2, yw + 0.212, 4.63, 4.65, faces="Yz")
    # ---------------------------------------------------------------- ceiling: beams over the columns, a rose round the chandelier
    for (x0, x1) in ((xw, -6.3), (6.3, xe)):
        box(det, "CT_Plaster", x0, x1, 7.8, 8.2, ZF - 0.32, ZF - 0.005, faces="yYzxX")
    for x in (-12.0, -6.0, 6.0, 12.0):
        box(det, "CT_Plaster", x - 0.2, x + 0.2, yw, yp, ZF - 0.32, ZF - 0.005, faces="xXz")
    for r0, r1, mat, dz in ((0.0, 1.15, "CT_Plaster", 0.008), (1.15, 1.22, "CT_Brass", 0.006), (0.25, 0.32, "CT_Brass", 0.012)):
        for i in range(24):
            t0, t1 = 2 * math.pi * i / 24, 2 * math.pi * (i + 1) / 24
            q = [(r0 * math.cos(t0), r0 * math.sin(t0)), (r1 * math.cos(t0), r1 * math.sin(t0)),
                 (r1 * math.cos(t1), r1 * math.sin(t1)), (r0 * math.cos(t1), r0 * math.sin(t1))]
            if r0 == 0.0:
                q = q[1:]
            det.face(mat, [(px, 7.9 + py, ZF - dz) for px, py in q][::-1])
    for x in (-6.0, 6.0):
        ck.column_dress(det, x, 8.0, 0.35, ZF, band_z=2.1)
    # ---------------------------------------------------------------- floor: a dark terrazzo border inset round the foyer
    zb = 0.003
    for (a0, a1, b0, b1) in ((xw + 0.45, xe - 0.45, yw + 0.45, yw + 0.63), (xw + 0.45, xe - 0.45, yp - 0.63, yp - 0.45),
                             (xw + 0.45, xw + 0.63, yw + 0.63, yp - 0.63), (xe - 0.63, xe - 0.45, yw + 0.63, yp - 0.63)):
        det.face("CT_ConcreteDark", [(a0, b0, zb), (a1, b0, zb), (a1, b1, zb), (a0, b1, zb)])
    # ---------------------------------------------------------------- seating where the townsfolk's ways leave room
    # (tools/town/rooms_ways.json: the foyer's middle is all ways from the door, so the groups sit off them)
    # the west lounge by the chess corner: two armchairs across a low table on a rug, a floor lamp, a tall plant
    kit.rug(B, -11.0, 5.6, 0.0, 90.0, w=1.9, d=2.3, name="rug_6")
    ct = kit.coffee_table(B, -11.1, 5.6, 0.0, 90.0, w=0.8, d=0.5, solid=False)
    kit.armchair(B, -11.85, 5.6, 0.0, 90.0, mat="CT_PlasterGreen", solid=False)
    kit.armchair(B, -10.4, 5.6, 0.0, 270.0, mat="CT_Leather", solid=False)
    kit.floor_lamp(B, -10.3, 4.8, 0.0, 0.0, shade="CT_Paper")
    kit.newspaper(B, -11.1, 5.45, ct["top"], 80.0, seed=4)
    ck.mug(B, -11.05, 5.85, ct["top"], 20.0)
    # a reading nook facing the window west of the door lane: an armchair, a floor lamp, a monstera
    kit.rug(B, -5.15, 5.75, 0.0, 0.0, w=1.3, d=1.9, name="rug_2")
    kit.armchair(B, -5.15, 5.55, 0.0, 0.0, mat="CT_PlasterYellow", solid=False)
    kit.floor_lamp(B, -4.65, 6.4, 0.0, 0.0, shade="CT_PlasterYellow")
    kit.plant(B, -5.6, 6.45, 0.0, 0.0, kind="monstera", pot="CT_PlasterRed", h=1.7)
    # the east lounge closed into a circle: an armchair across the coffee table from the sofa, a plant
    kit.armchair(B, 14.45, 9.75, 0.0, 90.0, mat="CT_PlasterYellow", solid=False)
    kit.plant(B, 13.45, 10.55, 0.0, 0.0, kind="ficus", pot="CT_PlasterBlue", h=1.9)
    # ---------------------------------------------------------------- the club's display: trophy cabinets back to back, a vitrine
    # (fix pass: the two tall trophy cabinets back to back stood like a black shelf's back before the ticket window
    # from the west end; now two low cup vitrines back to back in the same footprint, the window seen over them)
    ck.vitrine(B, -11.51, 8.45, 0.0, 270.0, w=1.2, d=0.42, contents="cups", seed=11)
    ck.vitrine(B, -11.09, 8.45, 0.0, 90.0, w=1.2, d=0.42, contents="medals", seed=12)
    ck.vitrine(B, -11.3, 9.62, 0.0, 270.0, w=0.95, d=0.55, contents="ship", seed=3)
    ck.exhibition_screen(B, 11.7, 10.0, 0.0, 0.0, w=1.4, mat="CT_PlasterBlue", seed=3)          # the photo circle's screen
    # round 10: the photo circle's prints are looked at (x_p_club2.json club_photo_screen; its -y face, the prints' middle)
    B.thing("photo_screen", "board", (11.7, 9.97, 1.3), 0.0, topic="photos")
    B.spot("photo_screen_stand", "stand", (11.7, 9.3, 0.0), 180.0)
    # ---------------------------------------------------------------- the buffet: a warm island
    bz0, bz1 = 1.0, 1.98
    yb = yp - 0.006
    # round 9: the bottle wall's back is a smoky mirror (aluminium) now, not a glowing opal sheet: the bottles and the
    # globes double in it, and the cornice's lit underside still washes it from above
    ck._ft(det, "CT_Aluminium", [(4.3, yb, bz0), (-4.3, yb, bz0), (-4.3, yb, bz1), (4.3, yb, bz1)], (0.0, -1.0, 0.0))   # mirrored back
    for xm_ in (-2.15, 0.0, 2.15):                                                                   # the mirror's brass glazing bars
        box(det, "CT_Brass", xm_ - 0.012, xm_ + 0.012, yb - 0.008, yb - 0.002, bz0, bz1)
    box(det, "CT_Brass", -4.33, 4.33, 10.4 - 0.392, 10.4 - 0.378, 1.044, 1.064, faces="yZz")        # brass nosing on the top's edge
    for x0, x1 in ((-4.5, -4.3), (4.3, 4.5)):
        box(det, ck.WOOD, x0, x1, yp - 0.5, yp, 0.9, bz1 + 0.05)
    box(det, ck.WOOD, -4.55, 4.55, yp - 0.55, yp, bz1 + 0.05, bz1 + 0.2)                           # cornice
    box(det, "CT_Opal", -4.3, 4.3, yp - 0.5, yp - 0.1, bz1 + 0.045, bz1 + 0.05, faces="z")          # its glowing underside
    box(det, "CT_Brass", -4.55, 4.55, yp - 0.565, yp - 0.55, bz1 + 0.17, bz1 + 0.19, faces="yZz")
    box(det, "CT_Opal", -4.2, 4.2, 10.4 - 0.38, 10.4 - 0.365, 1.0, 1.045, faces="yz")              # glow under the counter's lip
    for x in (-3.2, -1.6, 0.0, 1.6, 3.2):
        kit.pendant(B, x, 10.3, ZF, drop=2.0, kind="opal")
    for x in (-3.3, -2.45, -1.6, 1.6, 2.45):
        kit.bar_stool(B, x, 9.64, 0.0, 0.0, mat="CT_Leather")
    ck.cloche(B, -0.15, 10.22, 1.05, 0.0, cake="CT_PlasterPink", icing="CT_TileWhite")
    ck.cloche(B, 1.65, 10.22, 1.05, 0.0, cake="CT_Wood", icing="CT_Paper", r=0.13)
    # ---------------------------------------------------------------- tonight: the poster wall's spot bar, a board in the lane
    ck.spot_bar(B, 8.4, yp, 0.0, 0.0, w=4.6, zc=3.05, n=4)
    kit.sandwich_board(B, 5.0, 8.55, 0.0, 345.0, name="cinema_5")
    # ---------------------------------------------------------------- fixtures of the light pools (lamps: _leap_lamps)
    for x in (-10.6, -7.4):
        kit.pendant(B, x, 11.0, ZF, drop=1.9, kind="cone")
    kit.pendant(B, -15.8, 10.9, ZF, drop=1.8, kind="opal")
    for x in (-15.2, -12.8):
        kit.pendant(B, x, 6.2, ZF, drop=2.45, kind="green")
    kit.pendant(B, 7.2, 5.0, ZF, drop=2.2, kind="cone")
    ck.mirror_ball(B, 13.9, 6.5, ZF, drop=1.25, r=0.24)
    kit.floor_lamp(B, 16.65, 10.8, 0.0, 0.0, shade="CT_PlasterYellow")


def _floor_fix(B):
    """Review fix 2026-12-22: the foyer's floor was one flat brown sheet. Now a terrazzo field in the middle framed in
    red, with a dark square round the compass star; herringbone parquet («ёлочка») under the west lounge and chess
    corner and round the east dance floor; a red runner from the street door to the star and two worn runners before
    the hall doors. All flat floor cards a few millimetres high (the townsfolk's ways walk over them)."""
    det = B.detail
    yw, yp = YF + 0.4, YD - 0.4
    y0, y1 = yw + 0.65, yp - 0.65                 # inside the terrazzo border of _leap (4.05 .. 11.55)
    xm = 9.4
    sq = (-1.32, 1.32, 6.58, 9.22)                # the square round the compass star (0, 7.9)
    ck.terrazzo_field(det, (-xm, xm, y0, y1), 0.002, holes=(sq,), tile=1.05)
    det.face("CT_ConcreteDark", [(sq[0], sq[2], 0.002), (sq[1], sq[2], 0.002), (sq[1], sq[3], 0.002), (sq[0], sq[3], 0.002)])
    ck.flat_frame(det, "CT_Brass", sq, 0.0035, 0.04)
    ck.flat_frame(det, "CT_PlasterRed", (-xm, xm, y0, y1), 0.0035, 0.12)
    ck.flat_frame(det, "CT_ConcreteDark", (-xm + 0.12, xm - 0.12, y0 + 0.12, y1 - 0.12), 0.0035, 0.03)
    # herringbone: the west lounge and the chess corner; round the dance floor in the east
    F = ck.AxisFrame()
    ck.herringbone(det, F, (X0 + 0.85, y0, -xm, y1), 0.002, bl=0.6, bw=0.12, gap=0.005,
                   mats=(ck.WOOD, ck.WOOD, ck.WOODL), border=ck.WOODL, bb=0.12, seed=5)
    ck.herringbone(det, F, (xm, 8.6, X1 - 0.85, y1), 0.002, bl=0.6, bw=0.12, gap=0.005,
                   mats=(ck.WOOD, ck.WOOD, ck.WOODL), border=ck.WOODL, bb=0.12, seed=6)
    ck.herringbone(det, F, (xm, y0, 10.9, 8.6), 0.002, bl=0.6, bw=0.12, gap=0.005,
                   mats=(ck.WOOD, ck.WOOD, ck.WOODL), border=ck.WOODL, bb=0.12, seed=7)
    # runners: from the street door to the star, and worn ones before the two hall doors
    ck.runner(B, 0.0, (yw + 0.05 + sq[2]) / 2, 0.0, 0.0, w=1.5, d=sq[2] - yw - 0.1, cell="fabric_0", border="CT_SteelRed")
    ck.runner(B, -13.0, 10.55, 0.0, 0.0, w=1.1, d=2.0, cell="rug_2", border="CT_PlasterRed")
    ck.runner(B, 12.75, 10.55, 0.0, 0.0, w=1.0, d=2.0, cell="rug_2", border="CT_PlasterRed")


# ------------------------------------------------------------------------------------------------ round 9: light by time of day
# Only the lamps' lumens / colour / radius change (no lamp added, moved or removed; kinds unchanged): see _r9lightkit.
import _r9lightkit as _r9lk  # noqa: E402

R9_LIGHT = [
    # the foyer: the light over the compass star washed the frieze wall cream-white by day and by night alike; lower and
    # warmer, so the buffet's globes (now a touch warmer) and the bottle wall are the pool the eye goes to
    (0.0, 7.9, 3.5, 360, "#FFC27A", None, "foyer centre"),
    (-1.6, 10.3, 3.0, 640, "#FFB060", None, "buffet globe"),
    (1.6, 10.3, 3.0, 640, "#FFB060", None, "buffet globe"),
    # the mirrored back bar (round 9) has no glow of its own: the bottle-wall light a little up to light the shelves
    (0.0, 11.5, 1.95, 380, None, None, "bottle wall"),
]


_build_r8 = build


def build(B):
    _build_r8(B)
    _r9lk.retune(B, R9_LIGHT)
