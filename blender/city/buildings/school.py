"""School: a low two-storey modernist school round a courtyard.

Original design in the spirit of mid-century European / Soviet standard-plan schools (Hans Scharoun's
Darmstadt school, Alvar Aalto's low halls, Soviet "series" schools with ribbon windows).
Layout (plot 70 x 60 m, building 60 x 50 m, front yard 6 m): a south wing along the street (entrance block in yellow
plaster with a deep covered entrance, a clock face on a bell block), west and east classroom wings, a north wing
with end classrooms and in the middle the ASSEMBLY HALL / GYM (brick, 16 x 28 m, saw-tooth roof with north glazing,
10.8 m high). Everything else is 2 storeys of 3.5 m, ribbon windows (concrete-white piers every 3.75 m), slab edges
standing 0.5 m proud as roofs. The courtyard (40 x 24 m) has benches, planters and a hall rear door.
Enterable (ground floor of the south wing): entrance hall (door 2.4 m, sidelights, benches), one classroom
(16 pupil "seat" spots + teacher "work" spot, desks, board) and a staff room ("table" spot with a table and chairs), with
floors, CT_Interior walls, ceilings and door gaps (1.2 x 2.2 m) in the partitions. Upper floors and the other wings
are solid (windows only show dark / lit glass). Courtyard: 6 "bench" spots. Window kind "public" everywhere.
Entrances: "main" at the street (2 leaves), "court" from the hall onto the courtyard.
Workarounds: the saw-tooth glazing cards stand 3 cm proud of the solid roof teeth (inset -0.03) because there is no hole.
Ideas for later: a bell, a sports field behind the hall, a staircase to the upper floor, murals on the hall wall.
Requests: none.
"""
import math

from citykit import box, prism, ring, DOOR_H  # noqa: F401
import geom
from furn_int2 import Furn
import interior_kit as kit
import dress_kit as dk
import _carekit as ck

INFO = {
    "name_ru": "Школа", "name_en": "School",
    "style": "modernism", "use": "public",
    "inspired_by": "mid-century courtyard schools: Scharoun, Aalto, Soviet ribbon-window standard schools",
}

H1, H2 = 3.4, 7.0          # ground clear height, wall top
SLAB = 0.2
GRID = 3.75


def _bays(length, nom=GRID, pier=0.6, skip=()):
    n = max(1, round(length / nom))
    w = length / n
    out = []
    for i in range(n):
        if i in skip:
            continue
        out.append((i * w + pier / 2, (i + 1) * w - pier / 2))
    return out


def _yz(m, mat, side_mat, poly, x0, x1):
    geom.extrude_profile(m, mat, side_mat, poly, x0, x1, lambda u, v, t: (t, u, v))


def _spandrels(B, F, L, step, mat):
    """Coloured panels (5 cm proud) between the storeys' windows, one per bay, on facade F."""
    n = max(1, round(L / step))
    w = L / n
    wm = geom.Mesh()
    for i in range(n):
        box(wm, mat, i * w + 0.3, (i + 1) * w - 0.3, 0.0, 0.05, 3.05, 4.4)
    B.m.extend(F.apply(wm))


def _ribbon(B, p0, p1, mat, ground=True, skip_ground=(), extra=(), step=GRID, kind="public", acc=None, doors=()):
    """Facade p0->p1 with ground and upper ribbon bays; returns F."""
    L = math.hypot(p1[0] - p0[0], p1[1] - p0[1])
    n = max(1, round(L / step))
    w = L / n
    holes = []
    for i in range(n):
        u0, u1 = i * w + 0.3, (i + 1) * w - 0.3
        if ground and i not in skip_ground:
            holes.append((u0, u1, 0.9, 3.0))
        holes.append((u0, u1, 4.5, 6.6))
    holes += list(extra)
    wins = list(holes)
    holes = holes + list(doors)
    F = B.facade(p0, p1, 0.0, H2, mat, holes=holes, depth=0.3, reveal_mat="CT_ConcreteWhite", back=False)
    for h in wins:
        B.facade_window(F, h[0], h[1], h[2], h[3], kind=kind, cols=2, inset=0.12)
    if acc:
        _spandrels(B, F, L, step, acc)
    return F


def _roof(m, x0, x1, y0, y1, z=H2):
    box(m, "CT_ConcreteWhite", x0 - 0.5, x1 + 0.5, y0 - 0.5, y1 + 0.5, z, z + 0.3)


def _desk(d, x, y):
    """A pupil's desk (top towards +y of the chair) and chair, in B.detail."""
    box(d, "CT_Wood", x - 0.55, x + 0.55, y + 0.25, y + 0.75, 0.72, 0.76)
    for dx in (-0.5, 0.5):
        box(d, "CT_Steel", x + dx - 0.02, x + dx + 0.02, y + 0.28, y + 0.72, 0.0, 0.72)
    box(d, "CT_Wood", x - 0.22, x + 0.22, y - 0.22, y + 0.2, 0.44, 0.47)
    box(d, "CT_Steel", x - 0.22, x + 0.22, y - 0.22, y - 0.19, 0.47, 0.85)
    for dx in (-0.2, 0.2):
        box(d, "CT_Steel", x + dx - 0.015, x + dx + 0.015, y - 0.2, y + 0.18, 0.0, 0.44)


def _coat_rail(f, x, y, yaw, n, seed=0):
    """A wardrobe rail with hooks and coats hanging on the wall at (x, y) facing yaw (coats stick out of the wall)."""
    cols = ("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterGreen", "CT_PlasterYellow", "CT_Steel", "CT_PlasterPink", "CT_Frame")

    def g(m):
        L = n * 0.32
        box(m, "CT_Wood", -L / 2, L / 2, -0.04, 0.0, 1.45, 1.55)
        for i in range(n):
            u = -L / 2 + 0.16 + i * 0.32
            if (i * 5 + seed) % 7 == 3:
                continue                                      # an empty hook
            h = 0.75 + 0.1 * ((i + seed) % 3)
            box(m, cols[(i * 3 + seed) % len(cols)], u - 0.12, u + 0.12, -0.17, -0.05, 1.5 - h, 1.5)
            box(m, "CT_Frame", u - 0.04, u + 0.04, -0.19, -0.14, 1.42, 1.5)       # a hood/collar
    f.put(g, x, y, yaw)


def _globe(f, x, y, z):
    def g(m):
        box(m, "CT_Wood", -0.09, 0.09, -0.09, 0.09, 0.0, 0.03)
        prism(m, "CT_Steel", ring(0, 0, 0.012, 4), 0.0, 0.1, top=False, bottom=False)
        for r, a, b in ((0.1, 0.1, 0.16), (0.16, 0.16, 0.22), (0.17, 0.22, 0.28), (0.12, 0.28, 0.33), (0.07, 0.33, 0.36)):
            prism(m, "CT_Tile" if r > 0.1 else "CT_PlasterBlue", ring(0, 0, r, 8), a, b, top=(r < 0.1), bottom=False)
    f.put(g, x, y, 0.0)


def _kettle(B, x, y, z):
    d = B.detail
    prism(d, "CT_Aluminium", ring(x, y, 0.09, 8), z, z + 0.2, top=True, bottom=False)
    box(d, "CT_SteelRed", x + 0.09, x + 0.13, y - 0.02, y + 0.02, z + 0.03, z + 0.18)


def _furnish(B, IY0, IY1):
    """Round 2: the hall (wardrobe hooks, notice boards, trophy cabinet, benches), classroom and staff room dressing."""
    f = Furn(B)
    d = B.detail
    C = "#FFF0DC"
    # ------------------------------------------------------------ entrance hall  x -7.35..7.35, y 6.3..15.7
    cm = ("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterGreen", "CT_PlasterYellow", "CT_Steel", "CT_PlasterPink", "CT_Frame")
    for i, y in enumerate((7.9, 10.3)):                       # on the west partition, coats face +x (care: lofted coats)
        ck.coat_board(B, -7.35, y, 0.0, 90.0, w=1.92, zt=1.5, kid=True, seed=i * 2,
                      coats=[None if (k * 5 + i * 2) % 7 == 3 else cm[(k * 3 + i * 2) % len(cm)] for k in range(6)],
                      scarf="CT_PlasterRed" if i else None)
    for i, y in enumerate((7.0, 9.15, 11.3)):
        f.bench(-6.85, y + 0.0, yaw=90.0, w=1.6)
        B.spot("hall_wardrobe_bench_%d" % i, "bench", (-6.85, y, 0.0), 90.0)
    ck.trophy_cabinet(B, 7.35, 8.4, 0.0, 270.0, w=1.6, d=0.45, h=1.9, seed=5)        # care: cups, a pennant, a diploma
    ck.timetable(B, 7.35, 6.98, 0.0, 270.0, zc=1.75, w=0.9, h=1.15, cols=6, rows=7, seed=11)   # «Расписание уроков»
    for i, (cx, mat) in enumerate(((-5.5, "CT_PlasterBlue"), (5.5, "CT_PlasterRed"))):
        kit.mosaic_panel(B, cx, 15.7, 0.0, 0.0, name=("tile_6", "tile_9")[i], w=1.7, h=1.1, zc=1.9)   # care: mosaic murals
        f.panel(cx + (1.3 if cx > 0 else -1.3) * 0.0, 15.7, 2.8, 0.7, 0.45, 0.0, mat="CT_PlasterYellow", frame=None)
    # (round 4: the hall's rug gave way to a tiled floor and a runner, _r4)
    kit.plant(B, -4.4, 6.7, 0.0, 0.0, kind="fern", pot="CT_PlasterRed", h=1.0, seed=1)       # r4: kit plants, not boxes
    kit.plant(B, 4.4, 7.0, 0.0, 0.0, kind="monstera", pot="CT_PlasterRed", h=1.3, seed=2)
    kit.plant(B, -6.7, 14.7, 0.0, 0.0, kind="fern", pot="CT_TileWhite", h=1.0, seed=3)
    f.border(-7.35, 7.35, 6.3, 15.7, w=0.35, mat="CT_ConcreteDark")
    # doormat before the street door
    box(d, "CT_PlasterGrey", -1.0, 1.0, 6.3, 7.1, 0.0, 0.014, faces="Z")
    f.skirting([(-7.35, 6.3), (-1.2, 6.3)], h=0.12)
    f.skirting([(1.2, 6.3), (7.35, 6.3)], h=0.12)
    f.skirting([(7.35, 6.3), (7.35, 12.4)], h=0.12)
    f.skirting([(7.35, 13.6), (7.35, 15.7)], h=0.12)
    f.skirting([(7.35, 15.7), (1.2, 15.7)], h=0.12)
    f.skirting([(-1.2, 15.7), (-7.35, 15.7)], h=0.12)
    f.skirting([(-7.35, 15.7), (-7.35, 13.6)], h=0.12)
    f.skirting([(-7.35, 12.4), (-7.35, 6.3)], h=0.12)
    for x in (-4.0, 0.0, 4.0):                 # round 4: opal globes on stems (the same six lamps, a little lower)
        for y in (8.8, 13.2):
            kit.pendant(B, x, y, H1, drop=0.62, kind="opal", light=True, lumens=560, colour="#FFE0B8", radius=7.0)
    # ------------------------------------------------------------ classroom  x -18.6..-7.65, y 6.3..14.3
    f.border(-18.6, -7.65, 6.3, 14.3, w=0.3, mat="CT_ConcreteDark")
    for x in (-15.5, -11.5):                   # round 4: opal globes on stems (the same four lamps, a little lower)
        for y in (8.4, 12.0):
            kit.pendant(B, x, y, H1, drop=0.7, kind="opal", light=True, lumens=720, colour="#FFE6C6", radius=7.0)
    # ------------------------------------------------------------ staff room  x 7.65..14.85, y 6.3..14.3
    f.border(7.65, 14.85, 6.3, 14.3, w=0.3, mat="CT_ConcreteDark")
    for x, y in ((9.6, 8.6), (13.0, 8.6), (11.2, 12.2)):
        B.lamp((x, y, 3.1), lumens=800, colour=C, kind="public", radius=7)


# ---------------------------------------------------------------- hollow rooms in the wings and the gym
def _skin_x(B, x, ya, yb, holes, up, mat="CT_Interior", z1=H1):
    """Interior skin on the wall plane x between y = ya..yb; the room is on +x when up (heading +y), else on -x.
    holes: [(ylo, yhi, h0, h1)] in building y."""
    hs = []
    for lo, hi, h0, h1 in holes:
        lo, hi = max(lo, ya), min(hi, yb)
        if hi - lo < 0.25:
            continue
        hs.append((lo - ya, hi - ya, h0, h1) if up else (yb - hi, yb - lo, h0, h1))
    p0, p1 = ((x, ya), (x, yb)) if up else ((x, yb), (x, ya))
    B.facade(p0, p1, 0.0, z1, mat, holes=hs, depth=0.02, reveal_mat=mat, back=False)


def _skin_y(B, y, xa, xb, holes, right, mat="CT_Brick", z1=H1):
    """Interior skin on the wall plane y between x = xa..xb; the room is on +y when `right` is False (heading -x)."""
    hs = []
    for lo, hi, h0, h1 in holes:
        lo, hi = max(lo, xa), min(hi, xb)
        if hi - lo < 0.25:
            continue
        hs.append((xb - hi, xb - lo, h0, h1) if not right else (lo - xa, hi - xa, h0, h1))
    p0, p1 = ((xb, y), (xa, y)) if not right else ((xa, y), (xb, y))
    B.facade(p0, p1, 0.0, z1, mat, holes=hs, depth=0.02, reveal_mat=mat, back=False)


def _ribbon_bays_y(y_from, y_to, step, ground_skip=()):
    """Ground window bays [(ylo, yhi)] of a ribbon facade running between two y values (any direction)."""
    L = abs(y_to - y_from)
    n = max(1, round(L / step))
    w = L / n
    s = 1 if y_to > y_from else -1
    out = []
    for i in range(n):
        a, b = y_from + s * (i * w + 0.3), y_from + s * ((i + 1) * w - 0.3)
        out.append((min(a, b), max(a, b)))
    return out


def _wing_rooms(B, sgn, doors):
    """Hollow the ground floor of a side wing between y 15.7 and 40: skins, floor, ceiling. doors: [door centre y].
    Returns (x0, x1) of the interior."""
    m = B.m
    x0, x1 = (-29.7, -20.3) if sgn < 0 else (20.3, 29.7)
    Y0, Y1 = 15.7, 40.0
    box(m, "CT_Plaster", x0, x1, Y0, Y1, H1 + SLAB, H2)
    box(m, "CT_Interior", x0, x1, Y0, Y1, H1, H1 + SLAB, faces="all")
    box(m, "CT_Floor", x0, x1, Y0, Y1, 0.0, 0.02, faces="Z")
    box(m, "CT_Interior", x0, x1, Y0, Y0 + 0.06, 0.0, H1)
    box(m, "CT_Interior", x0, x1, Y1 - 0.06, Y1, 0.0, H1)
    win = [(lo, hi, 0.9, 3.0) for lo, hi in _ribbon_bays_y(50.0 if sgn < 0 else 6.0, 6.0 if sgn < 0 else 50.0, 3.7)]
    cy = [(lo, hi, 0.9, 3.0) for lo, hi in _ribbon_bays_y(Y0 + 0.3 if False else 16.0, 40.0, GRID)]
    cy = [h for h in cy if not any(abs((h[0] + h[1]) / 2 - d) < 2.0 for d in doors)]
    cy += [(d - 1.0, d + 1.0, 0.0, 2.4) for d in doors]
    if sgn < 0:
        _skin_x(B, x0, Y0, Y1, win, True)          # outer wall, room on +x
        _skin_x(B, x1, Y0, Y1, cy, False)          # courtyard wall, room on -x
    else:
        _skin_x(B, x1, Y0, Y1, win, False)
        _skin_x(B, x0, Y0, Y1, cy, True)
    return x0, x1


def _th(B, tid, kind, r, yaw, h=None, **props):
    """Declare a thing at the middle of a kit result r (or a point)."""
    pos = r["pos"] if isinstance(r, dict) else r
    if h is not None:
        pos = (pos[0], pos[1], h)
    B.thing(tid, kind, pos, yaw, **props)


def _seat_thing(B, tid, r, i=0):
    s = r["seats"][i]
    B.thing(tid, "seat", (s[0], s[1], s[2]), s[3], height=round(s[2], 2))


def _classroom(B, IY1):
    K = kit
    for r, y in enumerate((7.6, 8.9, 10.2, 11.5)):
        for cc, cx in enumerate((-16.0, -13.1, -10.2)):
            K.school_desk(B, cx, y, 0.0, 180.0, seed=r * 3 + cc)
            for j, s in enumerate((-0.28, 0.28)):
                K.chair(B, cx + s, y - 0.55, 0.0, 180.0, kind="school")
                B.spot("seat_%d_%d" % (r, 2 * cc + j), "seat", (cx + s, y - 0.55, 0.0), 180.0)
            if cc != 1:
                B.thing("seat_%d_%d" % (r, 2 * cc), "craft", (cx, y, 0.76), 180.0, what="school_desk")
    K.blackboard(B, -13.3, IY1, 0.0, 0.0, w=3.6, h=1.15, zb=0.9)
    td = K.teacher_desk(B, -13.3, 12.9, 0.0, 0.0)
    K.globe(B, -12.8, 12.9, td["top"], 0.0)
    B.spot("teacher", "work", (-13.3, 13.7, 0.0), 0.0)
    B.thing("teacher", "craft", (-13.3, IY1 - 0.1, 1.5), 0.0, what="blackboard")
    for x in (-15.6, -11.0):
        K.picture(B, x, IY1, 0.0, 0.0, name="painting_portrait", w=0.4, zc=2.65) if x < -13 else K.picture(B, x, IY1, 0.0, 0.0, name="painting_abstract", w=0.5, zc=2.65)
    K.wall_map(B, -18.6, 11.4, 0.0, 90.0, w=1.2, h=0.9, zc=1.65, name="map_coast")
    K.wall_map(B, -18.6, 12.8, 0.0, 90.0, w=1.0, h=0.5, zc=1.65, name="map_world")
    for i in range(2):
        K.bookshelf(B, -18.6, 8.2 + i * 1.0, 0.0, 90.0, w=1.0, h=1.9, levels=4, topic="encyclopaedia", seed=70 + i)
    B.thing("class_shelf", "shelf", (-18.4, 8.7, 1.2), 90.0, topic="science")
    K.wall_clock(B, -7.65, 10.0, 0.0, 270.0, zc=2.6, r=0.2)
    K.poster(B, -7.65, 8.4, 0.0, 270.0, name="poster_health", w=0.7, zc=1.6)
    for x in (-16.9, -13.1, -9.4):
        K.radiator(B, x, 6.32, 0.0, 180.0, w=1.2)
    K.plant(B, -18.15, 13.95, 0.0, 0.0, kind="ficus", pot="CT_PlasterGreen", h=1.1)     # r4: beside the aquarium
    K.plant(B, -8.3, 6.9, 0.0, 0.0, kind="fern", pot="CT_PlasterYellow", h=0.8)


def _staff_room(B):
    K = kit
    K.rug(B, 11.2, 10.4, 0.0, 0.0, w=3.4, d=2.6, name="rug_3")
    K.table(B, 11.2, 10.4, 0.0, 0.0, w=2.8, d=1.1)
    chs = K.around_table(B, 11.2, 10.4, 2.8, 1.1, 0.0, per_side=(3, 3, 0, 0), kind="wood", mat="CT_PlasterBlue")
    for j, (px, cmat) in enumerate(((10.4, "CT_PlasterYellow"), (11.3, "CT_PlasterBlue"), (12.0, "CT_PlasterRed"))):
        K.cup(B, px, 10.3 + 0.12 * (j % 2), 0.75, 0.0, mat=cmat)
    K.teapot(B, 11.8, 10.55, 0.75, 0.0)
    K.newspaper(B, 10.5, 10.6, 0.75, 15.0, seed=3)
    B.spot("staff_table", "table", (11.2, 9.15, 0.0), 0.0)
    _seat_thing(B, "staff_seat_1", chs[0])
    ku = K.kitchen_unit(B, 12.6, 13.95, 0.0, 0.0, modules="fridge,cupboard,sink,stove,cupboard")
    K.samovar(B, 13.9, 14.0, 0.9, 0.0)
    K.cup(B, 12.0, 13.9, 0.9, 0.0)
    K.sofa(B, 14.4, 7.9, 0.0, 270.0, seats=2, mat="CT_PlasterBlue", solid=False)
    K.coffee_table(B, 13.3, 7.9, 0.0, 90.0, w=0.9, d=0.5)
    K.floor_lamp(B, 14.4, 6.8, 0.0, 0.0)
    B.thing("staff_sofa", "seat", (14.45, 7.9, 0.45), 270.0, height=0.45)
    for i in range(2):
        K.bookshelf(B, 7.65, 8.4 + i * 1.0, 0.0, 90.0, w=1.0, h=1.9, levels=4, topic="library", seed=80 + i)
    B.thing("staff_shelf", "shelf", (7.85, 8.9, 1.2), 90.0, topic="local")
    K.notice_board(B, 7.65, 10.6, 0.0, 90.0, w=0.8, zc=1.6)
    B.thing("staff_board", "board", (7.7, 10.6, 1.6), 90.0, topic="timetable")
    K.filing_cabinet(B, 14.8, 12.3, 0.0, 270.0, drawers=4)
    K.plant(B, 8.4, 6.9, 0.0, 0.0, kind="ficus", pot="CT_PlasterRed", h=1.2)
    K.wall_clock(B, 14.85, 10.4, 0.0, 270.0, zc=2.5, r=0.18)


def _hall_things(B):
    K = kit
    ck.wall_newspaper(B, 7.35, 10.9, 0.0, 270.0, w=1.5, h=0.85, zc=1.6, seed=4, cells=("news_0", "paper_typed", "notice_1"))
    B.thing("wall_newspaper", "board", (7.3, 10.9, 1.55), 270.0, topic="wallpaper")
    B.thing("hall_timetable", "board", (7.3, 7.0, 1.7), 270.0, topic="timetable")
    B.thing("trophy_case", "board", (6.9, 8.4, 1.3), 270.0, topic="exhibit")
    B.thing("hall_mural_a", "board", (-5.5, 15.65, 1.9), 180.0, topic="painting")
    B.thing("hall_mural_b", "board", (5.5, 15.65, 1.9), 180.0, topic="painting")
    B.thing("hall_wardrobe_bench", "seat", (-6.85, 9.15, 0.45), 90.0, height=0.45)
    B.thing("hall_back_bench_1", "seat", (-5.5, 14.8, 0.45), 180.0, height=0.45)
    B.thing("hall_back_bench_2", "seat", (5.5, 14.8, 0.45), 180.0, height=0.45)


def _bio_room(B, x0, x1):
    K = kit
    Y0, Y1 = 15.76, 27.85
    box(B.m, "CT_Interior", x0, x1, Y1, Y1 + 0.3, 0.0, H1)                      # partition to the music room
    K.blackboard(B, -25.0, 15.76, 0.0, 180.0, w=3.6, h=1.15, zb=0.9, writing="board_0")
    td = K.teacher_desk(B, -25.0, 17.1, 0.0, 180.0)
    B.spot("bio_teacher", "work", (-25.0, 16.3, 0.0), 180.0)
    B.thing("bio_blackboard", "craft", (-24.5, 15.9, 1.5), 180.0, what="blackboard")
    sk = K.skeleton(B, -28.9, 16.5, 0.0, 180.0)
    B.thing("bio_skeleton", "board", (-28.9, 16.5, 1.3), 180.0, topic="exhibit")
    K.poster(B, -27.6, 15.76, 0.0, 180.0, name="chart_anatomy", w=0.9, zc=1.6)
    B.thing("bio_chart", "board", (-27.6, 15.9, 1.6), 180.0, topic="health")
    K.poster(B, -22.6, 15.76, 0.0, 180.0, name="chart_birds", w=0.6, zc=1.6)
    aq = K.aquarium(B, -21.2, 16.2, 0.0, 180.0, w=1.0)
    B.thing("bio_aquarium", "screen", (-21.2, 16.2, 1.0), 180.0, what="aquarium")
    for j, cx in enumerate((-27.3, -23.1)):
        for i, y in enumerate((19.2, 21.8, 24.4)):
            lb = K.lab_bench(B, cx, y, 0.0, 180.0, w=2.0, seed=j * 3 + i)
            for s in (-0.5, 0.5):
                st = K.stool(B, cx + s, y + 0.75, 0.0, 0.0)
                if i == 0 and j == 0 and s < 0:
                    _seat_thing(B, "bio_seat_1", st)
            if i == 0:
                B.thing("bio_bench_%d" % j, "craft", (cx, y, 0.9), 180.0, what="workbench")
    for i in range(2):
        K.shop_shelf(B, -28.6 + i * 1.9, Y1, 0.0, 0.0, w=1.8, goods="jars", seed=i)
    K.display_case(B, -24.6, Y1 - 0.35, 0.0, 0.0, w=1.2, d=0.6, goods="bottles")
    B.thing("bio_shelf", "shelf", (-28.0, Y1 - 0.2, 1.2), 0.0, topic="medicine")
    K.plant(B, -22.0, 27.3, 0.0, 0.0, kind="ficus", pot="CT_PlasterGreen", h=1.1)
    K.plant(B, -20.9, 27.2, 0.0, 0.0, kind="fern", pot="CT_PlasterYellow", h=0.8)
    K.wall_clock(B, -22.0, 15.76, 0.0, 180.0, zc=2.7, r=0.2)
    K.pendant(B, -25.0, 19.0, H1, drop=0.5, kind="cone")
    B.lamp((-25.0, 19.0, 3.0), lumens=1400, colour="#FFF0DC", kind="public", radius=11.0, fixture=False)


def _music_room(B, x0, x1):
    K = kit
    Y0, Y1 = 28.15, 39.94
    pn = K.piano(B, -26.0, Y1 - 0.34, 0.0, 0.0)
    st = K.stool(B, pn["seat"][0], pn["seat"][1], 0.0, 180.0)
    B.thing("music_piano", "play", (-26.0, Y1 - 0.34, 1.0), 0.0, what="piano")
    _seat_thing(B, "music_stool", st)
    K.blackboard(B, -22.8, Y1, 0.0, 0.0, w=2.2, h=1.15, zb=0.9, writing="chart_calendar")
    B.spot("music_teacher", "work", (-23.0, 38.6, 0.0), 0.0)
    cs = []
    for r_, y in enumerate((31.6, 32.9, 34.2)):
        for c_, x in enumerate((-28.0, -26.9, -25.8, -24.7, -23.6)):
            cs.append(K.chair(B, x, y, 0.0, 180.0, kind="school"))
    _seat_thing(B, "music_chair_1", cs[7])
    _seat_thing(B, "music_chair_2", cs[2])
    for i in range(2):
        K.bookshelf(B, -29.2 + i * 1.0, Y0, 0.0, 180.0, w=1.0, h=1.9, levels=4, topic="modern", seed=90 + i)
    B.thing("music_shelf", "shelf", (-28.7, Y0 + 0.2, 1.2), 180.0, topic="music")
    for i, nm in enumerate(("sleeve_0", "sleeve_2", "sleeve_5")):
        K.poster(B, -26.8 + i * 0.75, Y0, 0.0, 180.0, name=nm, w=0.5, zc=1.7)
    t = K.table(B, -22.2, Y0 + 0.4, 0.0, 180.0, w=1.0, d=0.5)
    K.record_player(B, -22.4, Y0 + 0.4, 0.75, 180.0)
    K.radio(B, -21.9, Y0 + 0.4, 0.75, 180.0)
    B.thing("music_player", "machine", (-22.4, Y0 + 0.4, 0.85), 180.0, what="record_player")
    K.plant(B, -29.0, 38.9, 0.0, 0.0, kind="palm", pot="CT_PlasterRed", h=1.0)
    K.wall_clock(B, -26.0, Y1, 0.0, 0.0, zc=2.7, r=0.2)
    K.pendant(B, -25.0, 34.0, H1, drop=0.5, kind="cone")
    B.lamp((-25.0, 34.0, 3.0), lumens=900, colour="#FFF0DC", kind="public", radius=9.0, fixture=False)


def _canteen(B, x0, x1):
    K = kit
    Y0, Y1 = 15.76, 39.94
    n = 0
    for ci, cx in enumerate((22.9, 26.7)):
        for y in (17.8, 20.8, 29.0, 32.0):
            K.table(B, cx, y, 0.0, 90.0, w=2.4, d=0.8, kind="steel")
            K.plates(B, cx, y - 0.4, 0.75, 0.0, n=2)
            K.plates(B, cx, y + 0.4, 0.75, 0.0, n=2)
            b1 = K.bench(B, cx - 0.65, y, 0.0, 90.0, w=2.4, kind="gym")
            b2 = K.bench(B, cx + 0.65, y, 0.0, 270.0, w=2.4, kind="gym")
            if n < 4:
                B.thing("canteen_seat_%d" % (n + 1), "seat", (cx - 0.65, y, 0.45), 90.0, height=0.45)
            n += 1
            B.spot("canteen_bench_%d" % n, "bench", (cx - 0.65, y, 0.0), 90.0)
    cn = K.serving_line(B, 25.0, 36.4, 0.0, 0.0, w=4.4)
    ct = K.table(B, 28.4, 36.4, 0.0, 0.0, w=0.8, d=0.6, kind="steel")           # the cashier's table at the end of the line
    K.cash_register(B, 28.4, 36.4, ct["top"], 0.0)
    B.thing("canteen_counter", "counter", (25.0, 36.2, 1.0), 0.0, shop="school_canteen", role="teacher")
    K.sign_plate(B, 25.0, 36.2, 0.0, 0.0, name="sign_canteen", w=1.6, zc=2.9, hang=True)
    K.kitchen_unit(B, 24.0, Y1 - 0.34, 0.0, 0.0, modules="fridge,cupboard,sink,stove,cupboard")
    K.samovar(B, 23.45, Y1 - 0.4, 0.0 + 0.9, 0.0)            # care: it stood inside the fridge
    K.menu_board(B, 27.6, Y1, 0.0, 0.0, name="menu_0", w=0.9, zc=2.0)
    K.menu_board(B, 28.7, Y1, 0.0, 0.0, name="menu_1", w=0.8, zc=2.0)
    B.thing("canteen_menu", "board", (27.6, Y1 - 0.05, 2.0), 0.0, topic="prices")
    K.mosaic_panel(B, 24.0, Y0, 0.0, 180.0, name="tile_3", w=2.0, h=1.2, zc=1.7)       # QA: was over a window
    K.wall_clock(B, 29.7, 28.0, 0.0, 270.0, zc=2.6, r=0.2)
    K.plant(B, 21.0, 38.9, 0.0, 0.0, kind="ficus", pot="CT_PlasterYellow", h=1.2)
    K.plant(B, 29.0, 17.0, 0.0, 0.0, kind="palm", pot="CT_PlasterBlue", h=1.0)
    for y in (20.0, 31.0):
        K.pendant(B, 24.8, y, H1, drop=0.5, kind="cone")
    B.lamp((24.8, 20.0, 3.0), lumens=1000, colour="#FFF0DC", kind="public", radius=10.0, fixture=False)
    B.lamp((24.8, 31.0, 3.0), lumens=1000, colour="#FFF0DC", kind="public", radius=10.0, fixture=False)


def _gym(B):
    K = kit
    X0, X1, Y0, Y1 = -13.7, 13.7, 40.3, 55.7
    box(B.m, "CT_Floor", X0, X1, Y0, Y1, 0.0, 0.02, faces="Z")
    lines = "CT_TileWhite"
    for (a, b, c, d_) in ((-11.0, 11.0, 42.5, 42.6), (-11.0, 11.0, 53.4, 53.5), (-11.0, -10.9, 42.5, 53.5),
                          (10.9, 11.0, 42.5, 53.5), (-0.05, 0.05, 42.5, 53.5)):
        box(B.detail, lines, a, b, c, d_, 0.02, 0.025, faces="Z")
    for (a, b, c, d_) in ((-11.0, -8.0, 45.0, 45.08), (-11.0, -8.0, 50.9, 50.98), (-8.08, -8.0, 45.0, 51.0),
                          (8.0, 11.0, 45.0, 45.08), (8.0, 11.0, 50.9, 50.98), (8.0, 8.08, 45.0, 51.0)):
        box(B.detail, lines, a, b, c, d_, 0.02, 0.025, faces="Z")
    K.basketball_hoop(B, X0, 48.0, 0.0, 90.0)
    K.basketball_hoop(B, X1, 48.0, 0.0, 270.0)
    B.thing("gym_hoop_w", "sport", (X0 + 0.5, 48.0, 3.0), 90.0, what="basketball")
    B.thing("gym_hoop_e", "sport", (X1 - 0.5, 48.0, 3.0), 270.0, what="basketball")
    B.thing("gym_court", "sport", (0.0, 47.0, 0.3), 180.0, what="track")
    st = K.stage(B, 0.0, Y1 - 1.0, 0.0, 0.0, w=6.0, d=2.0, h=0.5)
    B.thing("gym_stage", "screen", (0.0, Y1 - 1.2, 1.0), 0.0, what="stage")
    for i, x in enumerate((-9.2, -8.2, -7.2, 7.2, 8.2, 9.2)):
        K.wall_bars(B, x, Y1, 0.0, 0.0, w=0.9)
    B.thing("gym_wall_bars_w", "sport", (-8.2, Y1 - 0.1, 1.3), 0.0, what="wall_bars")
    B.thing("gym_wall_bars_e", "sport", (8.2, Y1 - 0.1, 1.3), 0.0, what="wall_bars")
    K.wall_clock(B, 0.0, Y1, 0.0, 0.0, zc=5.2, r=0.45)
    for x in (-6.0, 6.0):
        K.vaulting_horse(B, x, 44.0, 0.0, 0.0)
        K.mats(B, x, 45.6, 0.0, 0.0, w=2.0, d=1.2, n=2, mat="CT_PlasterBlue")
    K.mats(B, X0 + 1.0, 53.2, 0.0, 90.0, w=1.2, d=2.0, n=3, mat="CT_PlasterRed")
    for x in (-4.2, 4.2):
        b = K.bench(B, x, Y0 + 0.4, 0.0, 180.0, w=2.2, kind="gym")
    B.thing("gym_bench_w", "seat", (-4.2, Y0 + 0.4, 0.45), 180.0, height=0.45)
    B.thing("gym_bench_e", "seat", (4.2, Y0 + 0.4, 0.45), 180.0, height=0.45)
    K.lockers(B, 9.6, Y0, 0.0, 180.0, n=4, mat="CT_PlasterBlue")
    K.barbell_rack(B, 12.2, 51.5, 0.0, 270.0)
    B.thing("gym_barbell", "sport", (12.2, 51.5, 1.0), 270.0, what="barbell")
    K.exercise_bike(B, -12.2, 41.8, 0.0, 90.0)
    K.exercise_bike(B, -12.2, 43.0, 0.0, 90.0)
    B.thing("gym_bike", "sport", (-12.2, 42.4, 0.9), 90.0, what="exercise_bike")
    K.fire_extinguisher(B, 13.7, 40.8, 0.0, 270.0)            # r4: clear of the lockers
    # round 3: the two lamps used to sit at 7.4 m under the roof (a dark floor); four hanging cage lamps now (_depth2)


# ---------------------------------------------------------------- second pass: depth (props, new things, spots)
def _bell_piece(m):
    for r, a, b in ((0.055, 0.0, 0.022), (0.047, 0.022, 0.05), (0.034, 0.05, 0.074), (0.02, 0.074, 0.09)):
        prism(m, "CT_Brass", ring(0, 0, r, 10), a, b, top=(r < 0.03), bottom=False)
    prism(m, "CT_Wood", ring(0, 0, 0.011, 6), 0.09, 0.17, top=True, bottom=False)


def _microscope_piece(m):
    box(m, "CT_Frame", -0.07, 0.07, -0.09, 0.09, 0.0, 0.02)
    box(m, "CT_Steel", -0.012, 0.012, 0.05, 0.075, 0.02, 0.29)
    box(m, "CT_Steel", -0.012, 0.012, -0.005, 0.075, 0.26, 0.29)
    prism(m, "CT_Frame", ring(0, -0.005, 0.021, 8), 0.14, 0.3, top=True, bottom=False)
    prism(m, "CT_Steel", ring(0, -0.005, 0.012, 6), 0.3, 0.35, top=True, bottom=False)
    prism(m, "CT_Steel", ring(0, -0.005, 0.01, 6), 0.1, 0.14, top=False, bottom=True)
    box(m, "CT_Steel", -0.05, 0.05, -0.06, 0.04, 0.085, 0.095)
    prism(m, "CT_Glass", ring(0, -0.005, 0.026, 8), 0.04, 0.05, top=True, bottom=False)


def _metronome_piece(m):
    box(m, "CT_Wood", -0.055, 0.055, -0.045, 0.045, 0.0, 0.04)
    box(m, "CT_Wood", -0.044, 0.044, -0.035, 0.035, 0.04, 0.1)
    box(m, "CT_Wood", -0.031, 0.031, -0.024, 0.024, 0.1, 0.18)
    box(m, "CT_Steel", -0.004, 0.004, -0.03, -0.026, 0.06, 0.24)
    box(m, "CT_Brass", -0.012, 0.012, -0.034, -0.026, 0.15, 0.17)


def _scoreboard_piece(m):
    box(m, "CT_Frame", -0.95, 0.95, -0.09, 0.0, 0.0, 0.85)
    box(m, "CT_PlasterGreen", -0.9, 0.9, -0.1, -0.09, 0.05, 0.8)
    for cx in (-0.6, -0.28, 0.28, 0.6):
        for (a, b, c, e) in ((-0.07, -0.04, 0.22, 0.58), (0.04, 0.07, 0.22, 0.58), (-0.07, 0.07, 0.55, 0.58),
                             (-0.07, 0.07, 0.38, 0.41), (-0.07, 0.07, 0.22, 0.25)):
            box(m, "CT_TileWhite", cx + a, cx + b, -0.11, -0.1, c, e)
    box(m, "CT_PlasterYellow", -0.03, 0.03, -0.11, -0.1, 0.52, 0.56)
    box(m, "CT_PlasterYellow", -0.03, 0.03, -0.11, -0.1, 0.3, 0.34)
    box(m, "CT_Steel", -0.5, 0.5, -0.11, -0.095, 0.06, 0.1)


def _duffel_piece(m):
    box(m, "CT_PlasterBlue", -0.3, 0.3, -0.13, 0.13, 0.0, 0.25)
    box(m, "CT_PlasterBlue", -0.26, 0.26, -0.11, 0.11, 0.25, 0.29)
    box(m, "CT_Leather", -0.3, 0.3, -0.135, -0.125, 0.12, 0.17)
    box(m, "CT_Leather", -0.31, -0.28, -0.14, 0.14, 0.0, 0.26)
    box(m, "CT_Leather", 0.28, 0.31, -0.14, 0.14, 0.0, 0.26)
    box(m, "CT_Leather", -0.14, 0.14, -0.04, 0.04, 0.29, 0.31)
    box(m, "CT_TileWhite", -0.12, 0.12, -0.145, -0.135, 0.19, 0.23)
    box(m, "CT_PlasterRed", 0.18, 0.28, 0.05, 0.12, 0.25, 0.3)           # the sole of a sneaker sticks out


def _trolley_piece(m):
    for z in (0.22, 0.78):
        box(m, "CT_Steel", -0.4, 0.4, -0.25, 0.25, z, z + 0.025)
        box(m, "CT_Steel", -0.4, 0.4, -0.25, -0.235, z + 0.025, z + 0.06)
    for sx in (-0.37, 0.37):
        for sy in (-0.22, 0.22):
            box(m, "CT_Steel", sx - 0.012, sx + 0.012, sy - 0.012, sy + 0.012, 0.05, 0.8)
            prism(m, "CT_Rubber", ring(sx, sy, 0.04, 8), 0.0, 0.05, top=True, bottom=False)
    box(m, "CT_Steel", -0.37, 0.37, 0.24, 0.26, 0.98, 1.0)
    box(m, "CT_Steel", -0.38, -0.36, 0.22, 0.26, 0.8, 1.0)
    box(m, "CT_Steel", 0.36, 0.38, 0.22, 0.26, 0.8, 1.0)


def _herbarium_piece(m, k=0):
    leaf = ("CT_PlasterGreen", "CT_PlasterYellow", "CT_Leaf", "CT_PlasterRed")[k % 4]
    box(m, "CT_Wood", -0.2, 0.2, -0.03, 0.0, 2.44, 2.96)
    box(m, "CT_Paper", -0.17, 0.17, -0.034, -0.03, 2.47, 2.93)
    box(m, leaf, -0.006, 0.006, -0.038, -0.034, 2.5, 2.88)
    for i in range(3):
        box(m, leaf, 0.0, 0.1 - 0.02 * i, -0.038, -0.034, 2.6 + i * 0.1, 2.625 + i * 0.1)
        box(m, leaf, -0.1 + 0.02 * i, 0.0, -0.038, -0.034, 2.65 + i * 0.1, 2.675 + i * 0.1)


def _stand_piece(m):
    box(m, "CT_Steel", -0.22, 0.22, -0.02, 0.02, 0.0, 0.02)
    box(m, "CT_Steel", -0.02, 0.02, -0.22, 0.22, 0.0, 0.02)
    box(m, "CT_Steel", -0.01, 0.01, -0.01, 0.01, 0.02, 1.05)
    box(m, "CT_Steel", -0.24, 0.24, -0.05, -0.02, 1.0, 1.04)
    box(m, "CT_Steel", -0.24, 0.24, 0.0, 0.015, 1.0, 1.3)
    box(m, "CT_Paper", -0.2, 0.2, -0.004, 0.0, 1.03, 1.27)


def _bag_piece(m, mat="CT_PlasterRed"):
    box(m, mat, -0.14, 0.14, -0.05, 0.05, 0.0, 0.22)
    box(m, "CT_Leather", -0.15, 0.15, -0.056, -0.04, 0.12, 0.24)
    box(m, "CT_Leather", -0.1, -0.08, -0.06, 0.06, 0.2, 0.22)


def _depth(B):
    """Second pass: the canteen line, the duty desk and the bell, the lost box, the microscope, herbarium, scoreboard and
    the lost bag; new things (rules and acts in tools/city/content/x_p_school.json) and spots for the townsfolk."""
    K = kit
    f = Furn(B)
    # ---------------------------------------------------------------- canteen
    tt = K.table(B, 21.5, 36.2, 0.0, 0.0, w=0.8, d=0.5, kind="steel")           # trays and the tea urn before the line
    K.tray_stack(B, 21.25, 36.2, tt["top"], 0.0, n=6, mat="CT_PlasterRed")
    K.samovar(B, 21.8, 36.2, tt["top"], 0.0)
    B.thing("canteen_tea", "take", (21.8, 36.2, 1.2), 0.0, item="tea")
    f.put(_trolley_piece, 29.2, 23.0, 270.0)
    K.plates(B, 29.2, 22.8, 0.82, 0.0, n=5)
    K.plates(B, 29.2, 23.2, 0.82, 0.0, n=3, mat="CT_PlasterBlue")
    K.plates(B, 29.2, 23.0, 0.27, 0.0, n=6)
    B.thing("canteen_return", "machine", (29.1, 23.0, 0.95), 270.0, what="trolley")
    K.blackboard(B, 27.6, 15.76, 0.0, 180.0, w=1.4, h=0.8, zb=1.0, writing="board_3")
    B.thing("canteen_dayboard", "board", (27.6, 15.9, 1.4), 180.0, topic="menu_day")
    K.poster(B, 21.8, 15.76, 0.0, 180.0, name="poster_health", w=0.6, zc=1.7)
    K.fire_extinguisher(B, 29.6, 16.6, 0.0, 270.0)
    K.pendant(B, 25.0, 35.2, H1, drop=0.5, kind="cone")
    B.lamp((25.0, 35.2, 3.0), lumens=900, colour="#FFE8C8", kind="public", radius=8.0, fixture=False)
    B.spot("canteen_duty", "work", (25.0, 37.6, 0.0), 0.0)
    B.spot("canteen_queue_0", "stand", (23.6, 35.2, 0.0), 180.0)
    B.spot("canteen_queue_1", "stand", (25.4, 35.2, 0.0), 180.0)
    B.spot("canteen_tea_stand", "stand", (21.8, 35.4, 0.0), 180.0)
    B.spot("canteen_return_stand", "stand", (28.4, 23.0, 0.0), 270.0)
    # ---------------------------------------------------------------- entrance hall: duty desk, bell, lost box, concert poster
    dk = K.table(B, 2.9, 7.5, 0.0, 0.0, w=1.0, d=0.5)
    K.chair(B, 2.9, 8.2, 0.0, 0.0, kind="school")
    f.z0 = dk["top"]
    f.put(_bell_piece, 2.55, 7.5, 0.0)
    f.z0 = 0.0
    K.books_stack(B, 3.15, 7.52, dk["top"], 8.0, n=2)
    K.table_lamp(B, 3.4, 7.42, dk["top"], 0.0, light=True)
    B.thing("hall_handbell", "machine", (2.55, 7.5, dk["top"] + 0.1), 0.0, what="handbell")
    B.thing("hall_duty_desk", "board", (3.15, 7.5, dk["top"] + 0.1), 0.0, topic="duty")
    B.spot("hall_duty", "work", (2.9, 8.2, 0.0), 0.0)
    K.shoe_rack(B, -3.0, 15.7, 0.0, 0.0, w=1.0, rows=3, seed=4)
    K.crate(B, -3.0, 15.45, 1.1, 0.0, w=0.5, d=0.3, h=0.25, fill="CT_PlasterBlue", seed=6)
    B.thing("hall_lost_box", "board", (-3.0, 15.4, 0.9), 0.0, topic="lostbox")
    B.spot("hall_lost_stand", "stand", (-3.0, 14.4, 0.0), 180.0)
    K.poster(B, 7.35, 14.5, 0.0, 270.0, name="kids_1", w=0.8, zc=1.6)
    B.thing("hall_concert_poster", "board", (7.3, 14.5, 1.6), 270.0, topic="concert")
    B.thing("hall_coats", "board", (-7.3, 9.1, 1.2), 90.0, topic="coats")
    # ---------------------------------------------------------------- classroom: timetable, globe, satchels
    K.notice_board(B, -18.6, 7.1, 0.0, 90.0, w=0.8, zc=1.55, seed=2)
    B.thing("class_timetable", "board", (-18.5, 7.1, 1.55), 90.0, topic="lessons")
    B.thing("class_globe", "machine", (-12.8, 12.9, 1.15), 0.0, what="globe")
    for i, (bx, by, bm) in enumerate(((-14.55, 7.15, "CT_PlasterRed"), (-11.65, 8.6, "CT_PlasterBlue"), (-17.2, 10.0, "CT_PlasterGreen"),
                                      (-9.0, 11.4, "CT_Leather"), (-14.5, 11.1, "CT_PlasterYellow"))):
        f.put(lambda m, mat=bm: _bag_piece(m, mat), bx, by, 90.0 * (i % 3))
    # ---------------------------------------------------------------- biology room: microscope, herbarium, second lamp
    f.z0 = 0.91
    f.put(_microscope_piece, -24.3, 17.15, 180.0)
    f.z0 = 0.0
    B.thing("bio_microscope", "machine", (-24.3, 17.15, 1.15), 180.0, what="microscope")
    for k, hx in enumerate((-28.2, -27.2, -26.2, -25.2)):
        f.put(lambda m, kk=k: _herbarium_piece(m, kk), hx, 27.85, 0.0)
    B.thing("bio_herbarium", "board", (-26.7, 27.78, 2.7), 0.0, topic="herbarium")
    K.pendant(B, -25.0, 24.6, H1, drop=0.5, kind="cone")
    B.lamp((-25.0, 24.6, 3.0), lumens=1400, colour="#FFF0DC", kind="public", radius=11.0, fixture=False)
    B.spot("bio_scope_stand", "stand", (-24.3, 18.2, 0.0), 0.0)
    # ---------------------------------------------------------------- music room: stands, metronome, lamp
    f.z0 = 1.25
    f.put(_metronome_piece, -26.55, 39.7, 0.0)
    f.z0 = 0.0
    K.table_lamp(B, -25.5, 39.45, 1.25, 0.0, light=True)        # care: on the piano's top (it hung behind it)
    B.thing("music_metronome", "machine", (-26.55, 39.7, 1.4), 0.0, what="metronome")
    for x in (-27.4, -25.8, -24.2):
        f.put(_stand_piece, x, 35.0, 180.0)
    B.thing("music_blackboard", "craft", (-22.8, 39.85, 1.5), 0.0, what="blackboard")
    B.spot("music_stand_spot", "stand", (-26.55, 38.6, 0.0), 0.0)
    # ---------------------------------------------------------------- gym: scoreboard, the lost bag
    f.z0 = 3.6
    f.put(_scoreboard_piece, -13.7, 44.5, 90.0)
    f.z0 = 0.0
    B.thing("gym_scoreboard", "machine", (-13.5, 44.5, 4.0), 90.0, what="scoreboard")
    f.put(_duffel_piece, -13.0, 55.2, 20.0)
    B.thing("gym_bag", "craft", (-13.0, 55.2, 0.2), 20.0, what="bag")
    B.spot("gym_whistle", "work", (0.0, 41.6, 0.0), 180.0)
    B.spot("gym_bag_stand", "stand", (-12.2, 53.9, 0.0), 270.0)


# ---------------------------------------------------------------- third pass: rooms with a mood of their own, games, switches
def _switch_piece(m):
    box(m, "CT_TileWhite", -0.04, 0.04, -0.016, 0.0, -0.06, 0.06)
    box(m, "CT_Frame", -0.012, 0.012, -0.022, -0.016, -0.02, 0.02)


def _hamster_cage(m):
    box(m, "CT_PlasterBlue", -0.27, 0.27, -0.19, 0.19, 0.0, 0.05)
    box(m, "CT_Paper", -0.25, 0.25, -0.17, 0.17, 0.05, 0.07)
    for i in range(7):
        u = -0.25 + i * 0.0833
        box(m, "CT_Steel", u - 0.004, u + 0.004, -0.19, -0.185, 0.05, 0.34)
        box(m, "CT_Steel", u - 0.004, u + 0.004, 0.185, 0.19, 0.05, 0.34)
    for i in range(4):
        v = -0.15 + i * 0.1
        box(m, "CT_Steel", -0.27, -0.265, v - 0.004, v + 0.004, 0.05, 0.34)
        box(m, "CT_Steel", 0.265, 0.27, v - 0.004, v + 0.004, 0.05, 0.34)
    box(m, "CT_Steel", -0.27, 0.27, -0.195, -0.185, 0.33, 0.35)
    box(m, "CT_Steel", -0.27, 0.27, 0.185, 0.195, 0.33, 0.35)
    box(m, "CT_Steel", -0.27, -0.26, -0.19, 0.19, 0.33, 0.35)
    box(m, "CT_Steel", 0.26, 0.27, -0.19, 0.19, 0.33, 0.35)
    box(m, "CT_Wood", -0.23, -0.05, 0.02, 0.16, 0.07, 0.2)                    # the little house
    box(m, "CT_Frame", -0.17, -0.11, 0.015, 0.025, 0.07, 0.15)
    prism(m, "CT_PlasterRed", ring(0.14, 0.0, 0.1, 10), 0.09, 0.1, top=True, bottom=False)       # the wheel (lying: a disc)
    box(m, "CT_Steel", 0.135, 0.145, -0.1, 0.1, 0.05, 0.19)
    prism(m, "CT_Wood", ring(0.0, -0.1, 0.035, 6), 0.07, 0.09, top=True, bottom=False)           # the food bowl


def _pendulum_stand(m):
    box(m, "CT_Steel", -0.2, 0.2, -0.15, 0.15, 0.0, 0.04)
    box(m, "CT_Steel", -0.018, 0.018, 0.1, 0.14, 0.04, 1.5)
    box(m, "CT_Steel", -0.018, 0.018, -0.3, 0.14, 1.46, 1.5)
    box(m, "CT_Frame", -0.003, 0.003, -0.302, -0.296, 0.62, 1.46)
    prism(m, "CT_Brass", ring(0.0, -0.299, 0.055, 8), 0.5, 0.62, top=True, bottom=True)


def _glass_flask(m, x, y, r=0.05, h=0.14, mat="CT_Glass"):
    prism(m, mat, ring(x, y, r, 8), 0.0, h * 0.35, top=False, bottom=True)
    prism(m, mat, ring(x, y, r * 0.55, 8), h * 0.35, h * 0.75, top=False, bottom=False)
    prism(m, mat, ring(x, y, r * 0.3, 8), h * 0.75, h, top=True, bottom=False)


def _test_tube_rack(m):
    box(m, "CT_Wood", -0.17, 0.17, -0.05, 0.05, 0.1, 0.12)
    box(m, "CT_Wood", -0.17, 0.17, -0.05, 0.05, 0.0, 0.02)
    for sx in (-0.16, 0.16):
        box(m, "CT_Wood", sx - 0.01, sx + 0.01, -0.05, 0.05, 0.0, 0.12)
    for i in range(6):
        u = -0.125 + i * 0.05
        prism(m, "CT_Glass", ring(u, 0.0, 0.012, 6), 0.02, 0.2, top=True, bottom=False)
        prism(m, ("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterGreen")[i % 3], ring(u, 0.0, 0.0105, 6), 0.03, 0.03 + 0.03 * (i % 3 + 1), top=True, bottom=False)
    _glass_flask(m, 0.28, 0.02, 0.055, 0.17)
    _glass_flask(m, -0.3, -0.02, 0.045, 0.14)


def _watering_can(m):
    prism(m, "CT_PlasterGreen", ring(0, 0, 0.075, 8), 0.0, 0.17, top=False, bottom=True)
    box(m, "CT_PlasterGreen", 0.06, 0.2, -0.012, 0.012, 0.06, 0.07)
    box(m, "CT_PlasterGreen", 0.18, 0.2, -0.02, 0.02, 0.1, 0.16)
    box(m, "CT_PlasterGreen", -0.085, -0.075, -0.012, 0.012, 0.03, 0.2)
    box(m, "CT_PlasterGreen", -0.085, 0.0, -0.012, 0.012, 0.19, 0.2)


def _glock_piece(m):
    box(m, "CT_Wood", -0.2, 0.2, -0.1, -0.08, 0.0, 0.06)
    box(m, "CT_Wood", -0.2, 0.2, 0.08, 0.1, 0.0, 0.06)
    for i in range(8):
        u = -0.17 + i * 0.049
        ln = 0.17 - i * 0.012
        box(m, "CT_Brass" if i % 2 == 0 else "CT_Steel", u - 0.02, u + 0.02, -ln / 2, ln / 2, 0.06, 0.07)
    box(m, "CT_Steel", 0.22, 0.24, -0.12, -0.1, 0.0, 0.01)
    box(m, "CT_Wood", 0.2, 0.34, -0.012, 0.012, 0.0, 0.012)
    prism(m, "CT_PlasterRed", ring(0.34, 0.0, 0.016, 6), 0.0, 0.032, top=True, bottom=False)


def _recorder_rack(m):
    box(m, "CT_Wood", -0.4, 0.4, -0.03, 0.0, 1.25, 1.4)
    for i in range(5):
        u = -0.3 + i * 0.15
        box(m, "CT_Steel", u - 0.01, u + 0.01, -0.06, -0.03, 1.31, 1.34)
        prism(m, "CT_Wood" if i % 2 else "CT_Frame", ring(u, -0.05, 0.011, 6), 0.7 + (i % 2) * 0.04, 1.32, top=True, bottom=False)
        box(m, "CT_TileWhite", u - 0.012, u + 0.012, -0.062, -0.038, 0.72, 0.78)
    box(m, "CT_Wood", -0.4, 0.4, -0.05, -0.02, 0.66, 0.69)


def _ball_cart(m):
    for sx in (-0.3, 0.3):
        for sy in (-0.2, 0.2):
            box(m, "CT_Steel", sx - 0.015, sx + 0.015, sy - 0.015, sy + 0.015, 0.06, 0.8)
            prism(m, "CT_Rubber", ring(sx, sy, 0.04, 8), 0.0, 0.06, top=True, bottom=False)
    box(m, "CT_Steel", -0.32, 0.32, -0.22, 0.22, 0.4, 0.43)
    box(m, "CT_Steel", -0.32, 0.32, -0.22, -0.2, 0.43, 0.58)
    box(m, "CT_Steel", -0.32, 0.32, 0.2, 0.22, 0.43, 0.58)
    box(m, "CT_Steel", -0.32, -0.3, -0.22, 0.22, 0.43, 0.58)
    box(m, "CT_Steel", 0.3, 0.32, -0.22, 0.22, 0.43, 0.58)
    for i, (bx, by, mat) in enumerate(((-0.17, -0.08, "CT_PlasterRed"), (0.05, 0.08, "CT_PlasterYellow"), (0.2, -0.07, "CT_PlasterRed"),
                                      (-0.08, 0.1, "CT_TileWhite"), (0.14, 0.12, "CT_PlasterBlue"))):
        for r_, a, b in ((0.07, 0.43, 0.5), (0.115, 0.5, 0.58), (0.125, 0.58, 0.67), (0.11, 0.67, 0.75), (0.07, 0.75, 0.8)):
            prism(m, mat, ring(bx, by, r_ * 0.95, 8), a, b, top=(r_ < 0.08 and a > 0.7), bottom=False)


def _abacus_piece(m):
    box(m, "CT_Wood", -0.17, 0.17, -0.05, 0.05, 0.0, 0.015)
    box(m, "CT_Wood", -0.17, -0.155, -0.05, 0.05, 0.0, 0.26)
    box(m, "CT_Wood", 0.155, 0.17, -0.05, 0.05, 0.0, 0.26)
    box(m, "CT_Wood", -0.17, 0.17, -0.05, 0.05, 0.245, 0.26)
    for k in range(4):
        z = 0.05 + 0.05 * k
        box(m, "CT_Steel", -0.155, 0.155, -0.004, 0.004, z - 0.002, z + 0.002)
        for j in range(4):
            u = -0.13 + j * 0.03 + (0.1 if j > 1 and k % 2 else 0)
            box(m, "CT_PlasterRed" if (k + j) % 2 else "CT_Wood", u - 0.012, u + 0.012, -0.012, 0.012, z - 0.012, z + 0.012)


def _ink_piece(m):
    prism(m, "CT_Glass", ring(0, 0, 0.035, 8), 0.0, 0.05, top=True, bottom=True)
    prism(m, "CT_Frame", ring(0, 0, 0.012, 6), 0.05, 0.06, top=True, bottom=False)
    box(m, "CT_Wood", 0.06, 0.2, -0.004, 0.004, 0.0, 0.01)


def _depth2(B):
    """Third pass: a lit gym (four hanging cage lamps), a switch per room, games (checkers in the hall, chess club, table
    tennis), the nature corner (hamster, plants to water), lab glassware, the pendulum, the school museum shelf, the
    cloakroom counter, the watchman's desk, staff talk, the after-school clubs. Rules and acts: x_p_school.json."""
    K = kit
    f = Furn(B)

    def sw(tid, x, y, yaw, metres):
        f.z0 = 1.24
        f.put(_switch_piece, x, y, yaw)
        f.z0 = 0.0
        B.thing(tid, "machine", (x, y, 1.3), yaw, what="switch", switch=str(metres))

    # ---------------------------------------------------------------- gym: light first
    for (lx, ly) in ((-5.5, 44.5), (5.5, 44.5), (-5.5, 51.0), (5.5, 51.0)):
        K.pendant(B, lx, ly, 8.6, drop=3.6, kind="cone", light=True, lumens=2400, colour="#FFF0DC", radius=14.0)
    sw("gym_switch", 1.9, 40.34, 180.0, 12)
    K.sign_plate(B, 0.0, 40.3, 0.0, 180.0, name="sign_gym", w=1.3, zc=2.85)
    # table tennis in the corner by the east wall bars
    K.pingpong_table(B, 6.0, 51.6, 0.0, 0.0)
    B.thing("gym_pingpong", "play", (6.0, 51.6, 0.82), 0.0, what="table_tennis")
    B.spot("gym_pingpong_a", "stand", (6.0, 50.5, 0.0), 0.0)
    B.spot("gym_pingpong_b", "stand", (6.0, 52.7, 0.0), 180.0)
    # the ball cart by the west mats
    f.put(_ball_cart, -12.2, 46.4, 90.0)
    B.thing("gym_balls", "machine", (-12.2, 46.4, 0.9), 90.0, what="ball_cart")
    B.spot("gym_balls_stand", "stand", (-11.4, 46.4, 0.0), 270.0)
    # honours board and banners
    K.notice_board(B, 13.7, 44.0, 0.0, 270.0, w=1.5, h=0.9, zc=1.7, seed=7)
    B.thing("gym_honours", "board", (13.6, 44.0, 1.7), 270.0, topic="honours")
    K.banner(B, -13.7, 51.0, 0.0, 90.0, name="poster_sun_1", w=1.5, zc=2.4)
    K.banner(B, 13.7, 53.8, 0.0, 270.0, name="poster_sun_2", w=1.5, zc=2.5)

    # ---------------------------------------------------------------- hall: clock, switch, checkers, clubs stand, cloakroom, watch
    K.wall_clock(B, 0.0, 15.7, 0.0, 0.0, zc=3.0, r=0.25)
    B.thing("hall_clock", "board", (0.0, 15.65, 3.0), 0.0, topic="clock")
    sw("hall_switch", 2.3, 15.66, 0.0, 9.6)
    K.chess_table(B, -4.4, 11.6, 0.0, 0.0, seed=4)
    K.chair(B, -4.4, 12.3, 0.0, 0.0, kind="school")
    K.chair(B, -4.4, 10.9, 0.0, 180.0, kind="school")
    B.thing("hall_checkers", "play", (-4.4, 11.6, 0.8), 0.0, what="checkers")
    B.spot("hall_chess_a", "seat", (-4.4, 12.3, 0.0), 0.0)
    B.spot("hall_chess_b", "seat", (-4.4, 10.9, 0.0), 180.0)
    K.notice_stand(B, 5.0, 11.0, 0.0, 270.0, w=1.2, h=0.85, front="notice", back="kids", seed=3)
    B.thing("hall_clubs", "board", (5.0, 11.0, 1.5), 270.0, topic="clubs")
    cl = K.table(B, -5.2, 13.3, 0.0, 90.0, w=1.2, d=0.5, h=0.95)
    K.sign_plate(B, -5.2, 13.3, 0.0, 90.0, name="sign_cloakroom", w=0.9, zc=2.5, hang=True)
    B.thing("hall_cloak", "counter", (-5.2, 13.3, 1.0), 90.0, service="cloakroom", role="janitor")
    B.spot("hall_cloak_work", "work", (-5.9, 13.3, 0.0), 270.0)
    B.thing("hall_duty_talk", "counter", (2.85, 7.9, 1.05), 0.0, service="duty", role="teacher")
    B.thing("hall_watch", "counter", (3.4, 7.9, 1.05), 0.0, service="watch")
    B.thing("hall_watch_we", "counter", (3.4, 8.35, 1.05), 0.0, service="watch")
    B.spot("hall_watch_spot", "work", (2.9, 8.5, 0.0), 0.0)

    # ---------------------------------------------------------------- classroom (geography and physics)
    sw("class_switch", -18.55, 10.2, 90.0, 8)
    f.put(_pendulum_stand, -16.8, 13.5, 0.0)
    B.thing("class_pendulum", "machine", (-16.8, 13.2, 1.0), 0.0, what="pendulum")
    B.spot("class_pendulum_stand", "stand", (-16.8, 12.5, 0.0), 180.0)
    B.thing("class_desk_drawers", "craft", (-13.85, 12.95, 0.8), 0.0, what="drawers")
    B.thing("class_teacher_talk", "counter", (-13.3, 12.55, 1.0), 0.0, service="teacher", role="teacher")
    ws = K.wall_shelf(B, -7.65, 11.4, 0.0, 270.0, w=1.0, zt=1.3, props=False)
    f.z0 = 1.3
    f.put(_abacus_piece, -7.9, 11.1, 270.0)
    f.put(_bell_piece, -7.9, 11.45, 270.0)
    f.put(_ink_piece, -7.9, 11.75, 270.0)
    f.z0 = 0.0
    B.thing("class_museum", "shelf", (-7.75, 11.4, 1.35), 270.0, topic="museum")
    K.chess_table(B, -8.75, 10.8, 0.0, 90.0, seed=9)
    K.chair(B, -8.75, 10.1, 0.0, 180.0, kind="school")
    K.chair(B, -8.75, 11.5, 0.0, 0.0, kind="school")
    B.thing("class_chess_club", "play", (-8.75, 10.8, 0.8), 90.0, what="chess")
    B.spot("class_chess_a", "seat", (-8.75, 10.1, 0.0), 180.0)
    B.spot("class_chess_b", "seat", (-8.75, 11.5, 0.0), 0.0)

    # ---------------------------------------------------------------- staff room
    sw("staff_switch", 14.8, 9.3, 270.0, 6)
    K.chess_set(B, 12.55, 10.4, 0.75, 0.0, seed=2)
    B.thing("staff_chess", "play", (12.55, 10.4, 0.8), 0.0, what="chess")
    B.spot("staff_chess_a", "seat", (12.5, 9.5, 0.0), 180.0)

    # ---------------------------------------------------------------- biology: nature corner, glassware, periodic table
    sw("bio_switch", -20.35, 20.4, 270.0, 8.5)
    tb = K.table(B, -29.35, 18.3, 0.0, 90.0, w=0.9, d=0.55)
    f.z0 = tb["top"]
    f.put(_hamster_cage, -29.35, 18.3, 90.0)
    f.z0 = 0.0
    B.thing("bio_hamster", "machine", (-29.35, 18.3, 1.0), 90.0, what="hamster")
    B.spot("bio_hamster_stand", "stand", (-28.6, 18.3, 0.0), 270.0)
    tp = K.table(B, -29.35, 22.3, 0.0, 90.0, w=2.2, d=0.5)
    for i, (py, kd, pot) in enumerate(((21.65, "cactus", "CT_PlasterYellow"), (22.3, "fern", "CT_PlasterGreen"), (22.95, "ficus", "CT_PlasterRed"))):
        K.plant(B, -29.35, py, tp["top"], 0.0, kind=kd, pot=pot, h=0.5)
    f.z0 = tp["top"]
    f.put(_watering_can, -29.3, 23.15, 90.0)
    f.z0 = 0.0
    B.thing("bio_plants", "craft", (-29.35, 22.2, 1.05), 90.0, what="watering")
    B.spot("bio_plants_stand", "stand", (-28.6, 22.2, 0.0), 270.0)
    f.z0 = 0.9
    f.put(_test_tube_rack, -27.3, 24.4, 180.0)
    f.z0 = 0.0
    B.thing("bio_chem", "craft", (-27.3, 24.4, 1.0), 180.0, what="glassware")
    K.poster(B, -23.2, 27.85, 0.0, 0.0, name="chart_periodic", w=0.9, zc=1.85)
    B.thing("bio_periodic", "board", (-23.2, 27.8, 1.85), 0.0, topic="periodic")
    B.lamp((-28.0, 21.0, 3.0), lumens=1100, colour="#FFF0DC", kind="public", radius=7.5, fixture=True)

    # ---------------------------------------------------------------- music: choir, glockenspiel, recorders, a second lamp
    sw("music_switch", -20.35, 31.9, 270.0, 6.5)
    gt = K.table(B, -28.9, 36.5, 0.0, 90.0, w=0.9, d=0.5)
    f.z0 = gt["top"]
    f.put(_glock_piece, -28.9, 36.5, 90.0)
    f.z0 = 0.0
    B.thing("music_glock", "machine", (-28.9, 36.5, 0.9), 90.0, what="glockenspiel")
    B.spot("music_glock_stand", "stand", (-28.2, 36.5, 0.0), 270.0)
    f.put(_recorder_rack, -29.7, 33.0, 90.0)
    B.thing("music_choir", "play", (-25.0, 36.4, 0.9), 0.0, what="choir_hall")
    B.spot("music_choir_a", "stand", (-26.0, 36.9, 0.0), 0.0)
    B.spot("music_choir_b", "stand", (-24.0, 36.9, 0.0), 0.0)
    B.lamp((-25.0, 30.0, 3.0), lumens=1000, colour="#FFE8C8", kind="public", radius=8.0, fixture=True)

    # ---------------------------------------------------------------- canteen: switch, apples
    sw("canteen_switch", 20.35, 24.2, 90.0, 12.5)
    at = K.table(B, 29.3, 33.6, 0.0, 270.0, w=0.8, d=0.5, kind="steel")
    K.crate(B, 29.3, 33.6, at["top"], 0.0, w=0.5, d=0.34, h=0.2, fill="CT_PlasterRed", seed=11)
    B.thing("canteen_apples", "take", (29.3, 33.6, 1.0), 270.0, item="apple")
    B.spot("canteen_apples_stand", "stand", (28.5, 33.6, 0.0), 90.0)
    B.spot("canteen_kitchen_work", "work", (23.2, 38.6, 0.0), 0.0)


# ---------------------------------------------------------------- fourth pass: the yard, the staff room, the gym walls, the canteen walls
def _hopscotch_piece(m):
    rows = ((0.0,), (0.0,), (-0.31, 0.31), (0.0,), (-0.31, 0.31), (0.0,), (-0.31, 0.31))
    for r, xs in enumerate(rows):
        for u in xs:
            box(m, "CT_TileWhite" if (r + (u > 0)) % 2 else "CT_PlasterBlue", u - 0.27, u + 0.27, r * 0.6 - 0.27, r * 0.6 + 0.27, 0.0, 0.012)
    box(m, "CT_PlasterYellow", -0.45, 0.45, 7 * 0.6 - 0.27, 7 * 0.6 + 0.3, 0.0, 0.012)


def _bike_rack_piece(m):
    for y in (-0.42, 0.42):
        box(m, "CT_Steel", -1.35, 1.35, y - 0.025, y + 0.025, 0.1, 0.14)
        for x in (-1.3, -0.4, 0.4, 1.3):
            box(m, "CT_Steel", x - 0.025, x + 0.025, y - 0.025, y + 0.025, 0.0, 0.14)
    for x in (-0.4, 0.4):
        box(m, "CT_Steel", x - 0.02, x + 0.02, -0.42, 0.42, 0.1, 0.13)


def _weather_post_piece(m):
    box(m, "CT_Steel", -0.03, 0.03, -0.03, 0.03, 0.0, 2.3)
    box(m, "CT_Wood", -0.17, 0.17, -0.09, -0.03, 1.45, 2.05)
    box(m, "CT_TileWhite", -0.15, 0.15, -0.095, -0.09, 1.5, 2.0)
    box(m, "CT_Steel", -0.012, 0.012, -0.1, -0.095, 1.58, 1.95)
    box(m, "CT_PlasterRed", -0.008, 0.008, -0.103, -0.1, 1.58, 1.82)
    for k in range(6):
        box(m, "CT_Frame", 0.02, 0.06 + 0.02 * (k % 2), -0.1, -0.097, 1.6 + 0.06 * k, 1.612 + 0.06 * k)
    box(m, "CT_Steel", -0.35, 0.35, -0.01, 0.01, 2.3, 2.32)
    box(m, "CT_PlasterRed", 0.28, 0.45, -0.02, 0.02, 2.29, 2.33)
    box(m, "CT_Steel", -0.45, -0.28, -0.07, 0.07, 2.28, 2.34)


def _springboard_piece(m):
    for k in range(3):
        box(m, "CT_Wood", -0.4, 0.4, -0.3 + 0.2 * k, -0.1 + 0.2 * k, 0.0, 0.07 + 0.06 * k)
    box(m, "CT_PlasterRed", -0.4, 0.4, 0.3, 0.38, 0.0, 0.26)


def _depth4(B):
    """Fourth pass: the yard (hopscotch, bike rack, weather post, bird feeder, garden board), the staff room (journal, duty
    rota, pigeonholes), the gym (lockers with notes, vaulting horse, records board), the canteen (drawings, dish board)."""
    K = kit
    f = Furn(B)
    # ---------------------------------------------------------------- yard
    f.put(_hopscotch_piece, -3.0, 21.0, 0.0)
    B.thing("yard_hopscotch", "sport", (-3.0, 22.2, 0.02), 0.0, what="hopscotch")
    B.spot("yard_hop_stand", "stand", (-3.0, 20.2, 0.0), 180.0)
    f.put(_bike_rack_piece, 14.5, 19.0, 0.0)
    for bx, bm in ((13.7, "CT_SteelRed"), (14.5, "CT_PlasterBlue"), (15.3, "CT_PlasterGreen")):
        K.bicycle(B, bx, 19.0, 0.0, 0.0, kind="stand", mat=bm)
    B.thing("yard_bikes", "machine", (14.5, 19.0, 0.9), 0.0, what="bike_rack")
    B.spot("yard_bikes_stand", "stand", (14.5, 17.4, 0.0), 180.0)
    f.put(_weather_post_piece, -15.5, 20.0, 0.0)
    B.thing("yard_weather", "board", (-15.5, 19.9, 1.75), 0.0, topic="weather")
    B.spot("yard_weather_stand", "stand", (-15.5, 18.6, 0.0), 180.0)
    K.bird_feeder(B, 9.5, 33.5, 0.0, 0.0, kind="post")
    B.thing("yard_feeder", "machine", (9.5, 33.5, 1.5), 0.0, what="bird_feeder")
    B.spot("yard_feeder_stand", "stand", (9.5, 32.2, 0.0), 180.0)
    K.notice_stand(B, 9.4, 25.2, 0.0, 0.0, w=1.2, front="notice_1", back="kids_2")
    B.thing("yard_garden_board", "board", (9.4, 25.0, 1.4), 0.0, topic="garden")
    B.spot("yard_garden_stand", "stand", (9.4, 23.6, 0.0), 180.0)
    # ---------------------------------------------------------------- staff room: journal, duty rota, pigeonholes
    K.books_stack(B, 11.1, 10.72, 0.75, 340.0, n=2, seed=5)
    B.thing("staff_journal", "board", (11.1, 10.72, 0.85), 0.0, topic="journal")
    B.spot("staff_journal_stand", "stand", (11.1, 11.6, 0.0), 0.0)
    K.notice_board(B, 8.7, 14.3, 0.0, 0.0, w=0.8, zc=1.6, seed=9)
    B.thing("staff_rota", "board", (8.7, 14.25, 1.6), 0.0, topic="rota")
    K.mailboxes(B, 10.4, 14.3, 0.0, 0.0, cols=4, rows=3, zc=1.3, seed=3)
    B.thing("staff_pigeonholes", "board", (10.4, 14.2, 1.3), 0.0, topic="pigeonholes")
    B.spot("staff_rota_stand", "stand", (9.6, 13.2, 0.0), 180.0)
    # ---------------------------------------------------------------- gym: lockers with notes, vaulting horse, records
    K.lockers(B, 13.7, 41.9, 0.0, 270.0, n=4, mat="CT_PlasterGreen")
    B.thing("gym_lockers", "board", (13.2, 41.9, 1.2), 270.0, topic="lockers")
    B.spot("gym_lockers_stand", "stand", (12.2, 41.9, 0.0), 90.0)
    K.vaulting_horse(B, -3.5, 52.5, 0.0, 0.0)
    f.put(_springboard_piece, -3.5, 51.3, 0.0)
    B.thing("gym_vault", "sport", (-3.5, 52.5, 1.1), 0.0, what="vault")
    B.spot("gym_vault_run", "stand", (-3.5, 49.8, 0.0), 180.0)
    K.notice_board(B, -13.7, 49.3, 0.0, 90.0, w=1.2, zc=1.7, seed=11)
    B.thing("gym_records", "board", (-13.6, 49.3, 1.7), 90.0, topic="records")
    B.spot("gym_records_stand", "stand", (-12.4, 49.3, 0.0), 270.0)
    # ---------------------------------------------------------------- canteen: pupils' drawings, dish board
    for k, (xx, nm) in enumerate(((25.4, "paper_drawing"), (25.85, "kids_3"), (26.3, "kids_0"))):
        K.picture(B, xx, 15.76, 0.0, 180.0, name=nm, w=0.34, zc=1.5, seed=20 + k)
    B.thing("canteen_drawings", "board", (25.85, 15.9, 1.5), 180.0, topic="drawings")
    B.spot("canteen_drawings_stand", "stand", (25.85, 17.0, 0.0), 0.0)
    K.menu_board(B, 29.4, 39.94, 0.0, 0.0, name="price_1", w=0.5, zc=1.9)
    B.thing("canteen_dishes", "board", (29.4, 39.85, 1.9), 0.0, topic="dishes")
    B.spot("canteen_dishes_stand", "stand", (29.2, 38.6, 0.0), 180.0)


# ---------------------------------------------------------------- care pass (2026-12-22)
def _care(B):
    """Care pass: the school's look. A painted dado round the hall, the classroom and the canteen (a blue tiled one there),
    gym gear (climbing ropes and rings over the mats, medicine balls, cones, skipping ropes, pennants), pupils' coats on
    a board in the classroom, plants on the sills of the classroom and the canteen, the canteen's calendar."""
    d = B.detail
    BL, RAIL = "CT_PlasterBlue", "CT_Wood"
    # ---- the entrance hall (west partition with the coat boards, back wall with the mosaics, east partition)
    ck.dado_auto(B, d, (-7.35, 15.7), (-7.35, 6.3), h=1.3, mat=BL, rail=RAIL, gaps=[(2.05, 3.35)])
    ck.dado_auto(B, d, (7.35, 15.7), (-7.35, 15.7), h=1.3, mat=BL, rail=RAIL, gaps=[(6.1, 8.6)])
    ck.dado_auto(B, d, (7.35, 6.3), (7.35, 15.7), h=1.3, mat=BL, rail=RAIL, gaps=[(6.05, 7.35)])
    # ---- the classroom: west and east walls, the board wall (the door on the east wall at y 12.4..13.6)
    GR = "CT_PlasterGreen"                       # round 4: the classroom's oil-paint dado is green and higher
    ck.dado_auto(B, d, (-18.6, 14.3), (-18.6, 6.3), h=1.25, mat=GR, rail=RAIL)
    ck.dado_auto(B, d, (-7.65, 6.3), (-7.65, 14.3), h=1.25, mat=GR, rail=RAIL, gaps=[(6.05, 7.35)])
    ck.dado_auto(B, d, (-7.65, 14.3), (-18.6, 14.3), h=1.25, mat=GR, rail=RAIL)
    # pupils' coats by the door, plants on the sills (the ribbon's ground bays: sill 0.9, the inner face y 6.3)
    ck.coat_board(B, -7.65, 7.55, 0.0, 270.0, w=1.2, zt=1.55, kid=True, seed=7,
                  coats=("CT_PlasterRed", "CT_PlasterGreen", None, "CT_PlasterBlue"), hat="CT_PlasterYellow")
    for k, x in enumerate((-17.4, -14.6, -12.2, -9.6)):
        ck.pot_plant(B, x, 6.22, 0.9, 0.0, kind=("flower", "tuft", "cactus", "flower")[k],
                     pot=("CT_PlasterRed", "CT_TileWhite", "CT_PlasterYellow", "CT_PlasterBlue")[k], seed=30 + k)
    # ---- the canteen: a blue tiled dado (under the sills on the long walls, 1.5 m on the end walls)
    T, TW = "CT_Tile", "CT_TileWhite"
    ck.dado(d, (20.35, 15.76), (20.35, 39.94), h=0.84, mat=T, rail=TW, gaps=[(25.0 - 15.76, 27.0 - 15.76)], off=0.024)
    ck.dado(d, (29.7, 39.94), (29.7, 15.76), h=0.84, mat=T, rail=TW, off=0.004)
    ck.dado_auto(B, d, (20.36, 15.76), (29.69, 15.76), h=1.5, mat=T, rail=TW, gaps=[], off=0.004)
    for k, y in enumerate((18.7, 22.45, 30.0, 33.7)):
        ck.pot_plant(B, 29.78, y, 0.9, 0.0, kind=("flower", "tuft", "flower", "cactus")[k],
                     pot=("CT_PlasterYellow", "CT_PlasterRed", "CT_TileWhite", "CT_PlasterGreen")[k], seed=40 + k)
    ck.wall_calendar(B, 20.35, 37.0, 0.0, 90.0, zc=1.6, head="CT_PlasterYellow", cell="paper_typed")
    # ---- the gym: ropes and rings over the west mats, medicine balls, cones, skipping ropes, pennants
    for k, y in enumerate((52.6, 53.5)):
        ck.climbing_rope(B, -12.55, y, 8.6, knots=4 + k)
    ck.gym_rings(B, -11.4, 50.9, 8.6, ring_z=2.2, gap=0.5)
    ck.medicine_balls(B, 13.3, 47.3, 0.0, 270.0)
    ck.cone_stack(B, 11.35, 40.75, 0.0, 0.0, n=5)
    ck.cone_stack(B, 11.75, 40.8, 0.0, 0.0, n=3, mat="CT_PlasterYellow")
    ck.skipping_ropes(B, -7.0, 40.3, 0.0, 180.0, zc=1.6, n=4, seed=2)
    ck.pennant_row(B, 7.0, 40.3, 0.0, 180.0, zt=3.1, n=6, seed=1)
    ck.pennant_row(B, -13.7, 45.6, 0.0, 90.0, zt=3.3, n=4, seed=3)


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


def _dress(B, IY1):
    """Children's drawings that change weekly, satchels, wet-weather things at the door, winter coats and mittens."""
    # --- the drawings: four sets, a week each, round and round (north wall beside the board, west wall between shelf and map)
    # (-16.95: zc 1.52, its tall drawing clear of the blue dado band, 1.1 m, on the same plane: 2026-12-22)
    slots = [(-17.9, IY1, 0.0, 1.50), (-16.95, IY1, 0.0, 1.52), (-16.0, IY1, 0.0, 1.55),
             (-10.85, IY1, 0.0, 1.45), (-9.9, IY1, 0.0, 1.55), (-8.95, IY1, 0.0, 1.42),
             (-18.6, 10.0, 90.0, 1.45), (-7.65, 9.3, 270.0, 1.5)]
    # the atlas holds five children's drawings (kids_0..3, paper_drawing): five go up each week, never one twice in the
    # room (art_audit), on five of the eight places, so the wall looks different every week (docs/city_dress.md)
    pool = ["kids_0", "kids_1", "kids_2", "kids_3", "paper_drawing"]
    for k in range(4):
        with B.dress("drawings_%d" % k, phase=(28, 7 * k, 7 * k + 7)):
            for j in range(5):
                x, y, yaw, zc = slots[(3 * k + j * 8 // 5) % 8]
                kit.poster(B, x, y, 0.0, yaw, name=pool[(j + 2 * k) % 5], w=0.68, zc=zc, seed=k * 10 + j)
    # --- satchels by the desks on school days (not in the summer holidays), two sets of rows
    school = dict(weekdays=(0, 1, 2, 3, 4), hours=(8, 14.5), months=(9, 10, 11, 12, 1, 2, 3, 4, 5))
    ys = (7.6, 8.9, 10.2, 11.5)
    cxs = (-16.0, -13.1, -10.2)
    with B.dress("bags_a", **school):
        for r in (0, 2):
            for c, cx in enumerate(cxs):
                dk.school_bag(B, cx + 0.70, ys[r] - 0.45, 0.0, 70 * (r + c) % 360, seed=r * 3 + c)
        dk.school_bag(B, -6.85, 7.3, 0.45, 90.0, seed=21)
        dk.school_bag(B, -6.85, 11.0, 0.45, 80.0, seed=22)
    with B.dress("bags_b", chance=0.75, **school):
        for r in (1, 3):
            for c, cx in enumerate(cxs):
                dk.school_bag(B, cx + 0.70, ys[r] - 0.45, 0.0, (40 + 55 * (r + c)) % 360, seed=30 + r * 3 + c)
    # --- traces of a visit (docs/city_dress.md "Traces of a visit"): the class register and a glass of tea on the teacher's
    #     desk (-13.3, 12.9, top 0.91) after a teacher's day; exercise books left on three desks after the pupils' day
    with B.dress("teacher_left", visit="work_office", who=("teacher",), keep=3.0):
        dk.class_register(B, -13.82, 12.82, 0.91, 8.0)
        dk.tea_in_holder(B, -13.45, 13.1, 0.91, 200.0, lemon=False)
    with B.dress("pupils_books", visit="school_town", keep=2.5, months=(9, 10, 11, 12, 1, 2, 3, 4, 5)):
        for r, c, s in ((0, 0, -0.28), (1, 2, 0.28), (3, 1, -0.28)):
            dk.exercise_books(B, cxs[c] + s + (0.15 if s < 0 else 0.0), ys[r] - 0.02, 0.76, 180.0, seed=r * 3 + c)
    # --- rain: a wet mat, galoshes and an umbrella stand by the street door, an umbrella left open to dry
    with B.dress("door_rain", weather=("rain", "wet")):
        dk.doormat_wet(B, 0.0, 7.55, 0.0, 0.0)
        dk.boots(B, -1.75, 6.6, 0.0, 8.0, kind="galoshes", seed=1)
        dk.boots(B, 1.8, 6.6, 0.0, -10.0, kind="rubber", seed=2)
        dk.umbrella_stand(B, 2.3, 6.65, 0.0, 0.0, n=3, seed=3)
        if _free(B, -2.5, 8.5, 0.55):
            dk.umbrella_open(B, -2.5, 8.5, 0.0, 40.0, seed=4)
    # --- cold months: coats on a board of hooks in the hall (the long rails on the west wall already carry some)
    with B.dress("hall_coats_cold", season="cold_months", weekdays=(0, 1, 2, 3, 4), hours=(7.5, 15)):
        dk.wall_hooks(B, -7.35, 11.72, 0.0, 90.0, w=0.8, coats=0.8, season="winter", seed=3)
    # --- winter: mittens left on the classroom radiators
    with B.dress("mittens_radiators", season="cold_months", chance=0.7):
        for it in getattr(B, "kit_items", []):
            if it["name"] == "radiator" and -19 < it["foot"][0][0] < -7 and it["z0"] < 0.1:
                cx = sum(p[0] for p in it["foot"]) / len(it["foot"])
                cy = sum(p[1] for p in it["foot"]) / len(it["foot"])
                if abs(cx + 13.1) < 0.1 or abs(cx + 9.4) < 0.1:
                    dk.mitten_pair(B, cx + (0.1 if cx > -12 else -0.1), cy, it["z1"], 180.0, seed=int(-cx))


# ---------------------------------------------------------------- round 4 (2026-12-22): trailer-level classroom, hall, canteen
# Round 10 (light by the hour): (x, y, z, lumens, colour, radius, why) for _r9lightkit.retune. Nothing added or moved.
R10_LAMPS = [
    # the entrance hall: six even 560 lm globes 0.6 m under the ceiling lit it flat and the ceiling hot. Now the middle
    # pair is the warm pool on the runner and the photo screen, the four side globes are quieter: darker corners
    (0.0, 8.8, 2.78, 540, "#FFD6A4", 6.0, "hall, middle globe by the street door"),
    (0.0, 13.2, 2.78, 540, "#FFD6A4", 6.0, "hall, middle globe by the court door"),
    (-4.0, 8.8, 2.78, 260, "#FFE0B8", 4.2, "hall, side globe"),
    (-4.0, 13.2, 2.78, 260, "#FFE0B8", 4.2, "hall, side globe"),
    (4.0, 8.8, 2.78, 260, "#FFE0B8", 4.2, "hall, side globe"),
    (4.0, 13.2, 2.78, 260, "#FFE0B8", 4.2, "hall, side globe"),
    # the gym: four 2400 lm cones with a 14 m reach lit the whole floor one grey; now warmer, stronger pools over the
    # court with a shorter reach, the wall bars and the stage end left dimmer (the floor is maple now, _r10)
    (-5.5, 44.5, 5.0, 3000, "#FFE4BC", 10.0, "gym cone"),
    (5.5, 44.5, 5.0, 3000, "#FFE4BC", 10.0, "gym cone"),
    (-5.5, 51.0, 5.0, 3000, "#FFE4BC", 10.0, "gym cone"),
    (5.5, 51.0, 5.0, 3000, "#FFE4BC", 10.0, "gym cone"),
]


def _r10(B):
    """Round 10 (light by the hour): the gym gets a sports floor of light boards in a darker frame (it was the grey
    CT_Floor slab: the warm cones had nothing to warm), laid 2.5 mm over the slab and under the court's painted lines;
    the lamps of the hall and the gym retuned (R10_LAMPS). Flat pieces only: nothing stands in a way."""
    from _r9lightkit import retune
    d = B.detail
    X0, X1, Y0, Y1, z, bw = -13.7, 13.7, 40.3, 55.7, 0.0225, 0.45
    box(d, "CT_WoodLight", X0 + bw, X1 - bw, Y0 + bw, Y1 - bw, z, z, faces="Z")
    for (a, b, c, e) in ((X0, X1, Y0, Y0 + bw), (X0, X1, Y1 - bw, Y1), (X0, X0 + bw, Y0 + bw, Y1 - bw),
                         (X1 - bw, X1, Y0 + bw, Y1 - bw)):
        box(d, "CT_Wood", a, b, c, e, z, z, faces="Z")
    # the hall's ceiling: the globes hang 0.6 m under it and the light-grey ceiling glared in a white band over the
    # whole hall; a grey distemper over the hall only, 3 mm under the slab (the roses 5 mm under it stay in front)
    box(d, "CT_PlasterGrey", -7.35, 7.35, 6.3, 15.7, H1 - 0.003, H1 - 0.003, faces="z")
    retune(B, R10_LAMPS)


def _r4(B):
    """Round 4 look pass: one classroom, the entrance hall and the canteen to trailer level (pieces in _schoolkit).
    Classroom: a floor of long boards, a green oil-paint dado under cream walls and an ochre frieze over a picture rail,
    ochre curtains with green pelmets on the three windows, a row of portraits of great men over the board, the periodic
    table and a bird chart hung on rails, the nature corner (an aquarium, a stepped flower stand), the teacher's desk with
    flowers and a green lamp lit warm, the pupils' things on the desks, softer warmer ceiling light.
    Hall: a square parquet (light and dark squares) with a red runner from the street door to the court
    door, ochre walls over the blue dado with a white frieze, two honour boards, a bust on a pedestal and a fan palm in
    the east half, a two-sided photo screen in the west half (breaking the long view), bunting under the ceiling, plaster
    roses round the ceiling lights, warmer light. Canteen: red and white floor tiles in a dark frame, green curtains, cream walls over the
    blue tiles with an ochre frieze, oilcloth on every table with bread, salt and kompot, a fruit table between two palms in
    the middle, three enamel pendants and a warm lamp over the serving line, warmer hall light."""
    import _schoolkit as sk
    d = B.detail
    Z = 0.024                                    # finishes lie just over the floor slab (its top is 0.02)
    # ============================================================ classroom  x -18.6..-7.65, y 6.3..14.3
    sk.planks(d, (-18.6, 6.3, -7.65, 14.3), Z, w=0.17, mats=("CT_Wood",) * 5 + ("CT_WoodLight",), seed=4)   # boards
    win = [(0.15, 3.3, 0.9, 3.0), (3.9, 7.05, 0.9, 3.0), (7.65, 10.8, 0.9, 3.0)]
    sk.finish(d, (-18.6, 6.3), (-7.65, 6.3), H1, holes=win, lower="CT_PlasterGreen", dado=0.86, upper="CT_Plaster",
              prail=2.95, frieze="CT_PlasterYellow", B=B)
    for a, b, holes in (((-18.6, 14.3), (-18.6, 6.3), ()), ((-7.65, 14.3), (-18.6, 14.3), ()),
                        ((-7.65, 6.3), (-7.65, 14.3), ((6.1, 7.3, 0.0, 2.3),))):
        sk.finish(d, a, b, H1, holes=holes, lower=None, dado=1.28, upper="CT_Plaster", prail=2.95, frieze="CT_PlasterYellow", B=B)
    for k, (x0, x1) in enumerate(((-18.45, -15.3), (-14.7, -11.55), (-10.95, -7.8))):
        cx = (x0 + x1) / 2
        kit.curtains(B, cx, 6.3, 0.0, 180.0, w=x1 - x0 + 0.24, h=3.05, mat="CT_PlasterYellow", open_=0.62)
        ck.pelmet(B, cx, 6.3, 0.0, 180.0, w=x1 - x0 + 0.24, zt=3.22, mat="CT_PlasterGreen", trim="CT_PlasterYellow", swags=3, drop=0.22)
    for k, x in enumerate((-14.55, -13.75, -12.95, -12.15)):           # portraits over the board
        sk.portrait(B, x, IY1_R4, 0.0, 0.0, zc=2.62, seed=k)
    sk.chart_frame(B, -17.05, IY1_R4, 0.0, 0.0, cell="chart_periodic", zc=2.42, w=0.95)
    sk.chart_frame(B, -9.9, IY1_R4, 0.0, 0.0, cell="chart_birds", zc=2.45, w=0.85)
    # the class corner («классный уголок») over the museum shelf: the duty rota, a typed notice, a letter, a cutting
    ck.wall_newspaper(B, -7.65, 11.6, 0.0, 270.0, w=1.3, h=0.72, zc=2.17, seed=6, cells=("news_1", "notice_0", "paper_letter"))
    # nature corner: the aquarium under the world map, a stepped flower stand at the window end of the west wall
    kit.aquarium(B, -18.6 + 0.21, 13.1, 0.0, 90.0, w=0.9, seed=3)
    sk.plant_stand(B, -17.95, 6.3, 0.0, 180.0, w=0.74, steps=3, seed=5)        # before the west window
    # round 9: the corner answers (tools/city/content/x_p_school.json): the fish fed, the stand watered; the pupils look
    # at the fish, the teacher waters the stand (tools/town/town_rooms.py chores)
    B.thing("class_aquarium", "machine", (-18.35, 13.1, 1.05), 90.0, what="aquarium")
    B.spot("class_aquarium_stand", "stand", (-17.6, 13.1, 0.0), 270.0)
    B.thing("class_plants", "craft", (-17.95, 6.55, 0.9), 180.0, what="watering")
    B.spot("class_plants_stand", "stand", (-17.95, 7.2, 0.0), 0.0)
    # the teacher's desk: flowers, the green lamp lit warm
    kit.vase(B, -13.08, 13.14, 0.91, 0.0, mat="CT_TileWhite", seed=6)
    kit.lamp_green(B, -13.82, 13.16, 0.91, 200.0)
    B.lamp((-13.8, 13.0, 1.3), lumens=320, colour="#FFC27A", kind="public", radius=4.0, fixture=False)
    # round 9: its pull switch (1 m: only this lamp, not the ceiling's) and the exercise books under it; the teacher marks
    # them at the desk between lessons (the "rota" chore)
    B.thing("class_lamp", "machine", (-13.82, 13.16, 1.15), 0.0, what="switch", switch="1")
    B.spot("class_desk_marking", "stand", (-14.2, 13.7, 0.0), 0.0)
    # the pupils' things on the desks (the visit trace puts its own books on three others)
    for r, c, s in ((0, 1, 0.28), (1, 0, -0.28), (2, 1, -0.28), (2, 2, 0.28), (3, 0, 0.28), (1, 1, 0.28), (3, 2, -0.28)):
        cx, y = (-16.0, -13.1, -10.2)[c], (7.6, 8.9, 10.2, 11.5)[r]
        sk.desk_kit(B, cx + s, y - 0.04, 0.76, 180.0 + (r * 7 - c * 5), seed=r * 3 + c, ink=(r + c) % 2 == 0)
    for r, c in ((0, 2), (1, 0), (2, 0), (3, 2)):                          # satchels left against a desk's side all year
        cx, y = (-16.0, -13.1, -10.2)[c], (7.6, 8.9, 10.2, 11.5)[r]
        dk.school_bag(B, cx - 0.66, y - 0.1, 0.0, 95.0 + 20 * r, seed=50 + r)
    sk.waste_bin(B, -8.15, 13.95, 0.0, 0.0)
    sk.pointer(B, -11.3, 14.1, 0.0, 0.0, L=1.05, lean=0.15)
    # ============================================================ entrance hall  x -7.35..7.35, y 6.3..15.7
    sk.checker(d, -7.0, 7.0, 6.65, 15.35, Z, s=0.7, mats=("CT_Wood", "CT_WoodLight"))          # square parquet
    ck.runner(d, (0.0, 7.15), (0.0, 15.3), w=1.6, z=Z + 0.004, mat="CT_PlasterRed", border="CT_PlasterYellow", wear=0.4)
    Y = "CT_PlasterYellow"
    sk.finish(d, (-7.35, 15.7), (-7.35, 6.3), H1, holes=((2.1, 3.3, 0.0, 2.3),), lower=None, dado=1.33, upper=Y,
              prail=2.95, frieze="CT_Plaster", B=B)
    sk.finish(d, (7.35, 15.7), (-7.35, 15.7), H1, holes=((6.15, 8.55, 0.0, 2.4),), lower=None, dado=1.33, upper=Y,
              prail=2.95, frieze="CT_Plaster", B=B)
    sk.finish(d, (7.35, 6.3), (7.35, 15.7), H1, holes=((6.1, 7.3, 0.0, 2.3),), lower=None, dado=1.33, upper=Y,
              prail=2.95, frieze="CT_Plaster", B=B)
    sk.finish(d, (-7.35, 6.3), (7.35, 6.3), H1, holes=((0.35, 5.45, 0.3, 3.0), (6.15, 8.55, 0.0, 2.4), (9.25, 14.35, 0.3, 3.0)),
              lower="CT_PlasterBlue", dado=0.28, upper=Y, prail=2.95, frieze="CT_Plaster", rail=ck.WOOD, B=B)
    for cx_ in (-4.45, 4.45):                                         # red curtains framing the two street sidelights
        kit.curtains(B, cx_, 6.3, 0.0, 180.0, w=5.3, h=3.05, mat="CT_PlasterRed", open_=0.7)
        ck.pelmet(B, cx_, 6.3, 0.0, 180.0, w=5.3, zt=3.22, mat="CT_PlasterRed", trim="CT_PlasterYellow", swags=4, drop=0.2)
    ck.honour_board(B, 7.35, 14.65, 0.0, 270.0, w=1.6, h=1.2, zc=1.95, cols=5, rows=2, seed=2)
    ck.honour_board(B, -7.35, 14.65, 0.0, 90.0, w=1.6, h=1.2, zc=1.95, cols=4, rows=2, field="CT_PlasterBlue", seed=5)
    sk.plinth_bust(B, 2.85, 11.0, 0.0, 300.0)
    sk.palm_tub(B, 1.6, 11.95, 0.0, 0.0, h=2.1, seed=2)
    sk.photo_screen(B, -1.6, 10.6, 0.0, 90.0, w=1.5, h=1.15, zb=0.65, mat="CT_PlasterGreen", seed=8,
                    front=("travel_1", "poster_cons_3"), back=("travel_4",))
    # round 10: the hall's pieces answer (tools/city/content/x_p_school.json): the honour boards read (the look point at
    # the lower row of portraits, in reach), the bust's nose rubbed for luck (the point at the nose: plinth 1.15 m, the
    # head 1.6..1.9, facing yaw 300), the photo screen's prints looked at (its +x face); pupils stop at the bust and the
    # screen, the director goes round the boards (tools/town/town_rooms.py chores)
    B.thing("hall_honours_e", "board", (7.3, 15.0, 1.85), 270.0, topic="honours")        # (the old concert poster at 14.5)
    B.spot("hall_honours_e_stand", "stand", (6.55, 15.0, 0.0), 90.0)
    B.thing("hall_honours_w", "board", (-7.3, 14.65, 1.75), 90.0, topic="honours")
    B.spot("hall_honours_w_stand", "stand", (-6.55, 14.65, 0.0), 270.0)
    B.thing("hall_bust", "machine", (2.73, 10.93, 1.75), 300.0, what="bust")
    B.spot("hall_bust_stand", "stand", (2.33, 10.7, 0.0), 120.0)
    B.thing("hall_photos", "board", (-1.56, 10.6, 1.22), 90.0, topic="photos")
    B.spot("hall_photos_stand", "stand", (-0.85, 10.6, 0.0), 270.0)
    ck.bunting(B, (-7.3, 9.6, 3.25), (7.3, 9.6, 3.25), sag=0.4, n=22, seed=3)
    for x in (-4.0, 0.0, 4.0):                                       # plaster roses over the hall's globes
        for y in (8.8, 13.2):
            ck.ceiling_rose(B, x, y, H1 - 0.005, r=0.4, mat="CT_Paper")
    for x in (-15.5, -11.5):
        for y in (8.4, 12.0):
            ck.ceiling_rose(B, x, y, H1 - 0.005, r=0.26, mat="CT_Paper")
    for lp in B.lamps:
        x, y, z = lp["pos"]
        if 20.3 < x < 29.7 and 15.7 < y < 40.0:
            lp["lumens"], lp["colour"] = 850, "#FFE2C0"
    # ============================================================ canteen  x 20.3..29.7, y 15.76..39.94
    sk.checker(d, 20.3, 29.7, 15.76, 39.94, Z, s=0.4, mats=("CT_TileWhite", "CT_PlasterRed"), border="CT_ConcreteDark", bw=0.22)
    P = "CT_Plaster"
    win_e = [(lo - 15.76, hi - 15.76, 0.9, 3.0) for lo, hi in _ribbon_bays_y(6.0, 50.0, 3.7) if hi > 15.76 and lo < 39.94]
    cyb = [(lo, hi) for lo, hi in _ribbon_bays_y(16.0, 40.0, GRID) if abs((lo + hi) / 2 - 26.0) >= 2.0]
    win_w = [(39.94 - hi, 39.94 - lo, 0.9, 3.0) for lo, hi in cyb] + [(39.94 - 27.0, 39.94 - 25.0, 0.0, 2.4)]
    sk.finish(d, (29.7, 15.76), (29.7, 39.94), H1, holes=win_e, lower=None, dado=0.87, upper=P, prail=2.95, frieze="CT_PlasterYellow", B=B)
    sk.finish(d, (20.3, 39.94), (20.3, 15.76), H1, holes=win_w, lower=None, dado=0.87, upper=P, prail=2.95, frieze="CT_PlasterYellow",
              off=0.026, B=B)
    sk.finish(d, (20.3, 15.76), (29.7, 15.76), H1, lower=None, dado=1.53, upper=P, prail=2.95, frieze="CT_PlasterYellow", B=B)
    sk.finish(d, (29.7, 39.94), (20.3, 39.94), H1, lower="CT_Tile", dado=1.5, upper=P, prail=2.95, frieze="CT_PlasterYellow",
              rail="CT_TileWhite", B=B)
    for (lo, hi, _h0, _h1) in win_e:                                  # green curtains on the windows of both long walls
        if lo < 0.2 or hi > 39.94 - 15.76 - 0.2:
            continue                                                  # a bay cut by an end wall
        kit.curtains(B, 29.7, 15.76 + (lo + hi) / 2, 0.0, 270.0, w=hi - lo + 0.24, h=3.05, mat="CT_PlasterGreen", open_=0.66)
    for (lo, hi, h0, _h1) in win_w:
        if h0 > 0.5:
            kit.curtains(B, 20.3, 39.94 - (lo + hi) / 2, 0.0, 90.0, w=hi - lo + 0.24, h=3.05, mat="CT_PlasterGreen", open_=0.66)
    for ci, cx in enumerate((22.9, 26.7)):
        for k, y in enumerate((17.8, 20.8, 29.0, 32.0)):
            sk.oilcloth(B, cx, y, 0.75, 90.0, w=2.4, d=0.8, cell=("fabric_4", "fabric_2")[(ci + k) % 2])
            sk.bread_plate(B, cx - 0.1, y + 0.02, 0.754, 90.0 * k)
            sk.salt_pot(B, cx + 0.22, y - 0.1, 0.754, 0.0)
            if (ci + k) % 2 == 0:
                sk.kompot(B, cx + 0.05, y + 0.85, 0.754, 90.0)
    t = kit.table(B, 25.0, 24.9, 0.0, 0.0, w=1.1, d=1.1, kind="wood", solid=True)
    sk.oilcloth(B, 25.0, 24.9, t["top"], 0.0, w=1.1, d=1.1, cell="fabric_3")
    sk.apples(B, 24.85, 24.8, t["top"] + 0.004, 0.0, n=7, seed=2)
    sk.kompot(B, 25.15, 25.1, t["top"] + 0.004, 200.0, n=2)
    # round 10: a glass of kompot poured from the jug at lunch (x_p_school.json school_kompot); pupils drink theirs at the
    # table's north side by the jug (the "tea" chore)
    B.thing("canteen_kompot", "take", (25.15, 25.1, t["top"] + 0.12), 0.0, item="diner_kompot")
    B.spot("canteen_kompot_stand", "stand", (25.15, 25.85, 0.0), 0.0)
    for x in (22.5, 27.6):
        sk.palm_tub(B, x, 24.9, 0.0, 30.0 * (x > 25), seed=int(x))
    kit.picture(B, 27.4, 15.76, 0.0, 180.0, name="painting_still_life", w=0.9, zc=2.05)      # over the tiles, by the palm
    for x in (23.4, 25.0, 26.6):
        kit.pendant(B, x, 36.4, H1, drop=0.75, kind="cone")
    B.lamp((25.0, 36.3, 2.45), lumens=620, colour="#FFC58A", kind="public", radius=5.5, fixture=False)


IY1_R4 = 14.3


def build(B):
    m, d = B.m, B.detail
    # ================================================================== south wing (street)
    SY0, SY1 = 6.0, 16.0
    # ---- facades: left (white) incl. classroom, hall (yellow), right (white) incl. staff room
    FL = _ribbon(B, (-30, SY0), (-7.5, SY0), "CT_Plaster", acc="CT_PlasterBlue")
    FR = _ribbon(B, (7.5, SY0), (30, SY0), "CT_Plaster", acc="CT_PlasterBlue")
    hx = [(-7.0, -1.9, 0.3, 3.0), (1.9, 7.0, 0.3, 3.0)]
    hu = [(a + 7.5, b + 7.5, c, e) for a, b, c, e in hx]
    door = (-1.2 + 7.5, 1.2 + 7.5, 0.0, 2.4)
    up = [(i * 3.75 + 0.3 + 0.0, (i + 1) * 3.75 - 0.3, 4.5, 6.6) for i in range(4)]
    holes = hu + [door] + up
    FH = B.facade((-7.5, SY0), (7.5, SY0), 0.0, H2, "CT_PlasterYellow", holes=holes, depth=0.3,
                  reveal_mat="CT_ConcreteWhite", back=False)
    for h in hu + up:
        B.facade_window(FH, h[0], h[1], h[2], h[3], kind="public", cols=3 if h[1] - h[0] > 3 else 2, inset=0.12)
    B.entrance("main", (0.0, SY0, 0.0), 0.0, width=2.4, height=2.4, kind="street", leaves=2)
    # ---- covered entrance: canopy, columns, fascia, bell block with clock
    box(m, "CT_ConcreteWhite", -9.0, 9.0, 0.4, SY0, 3.9, 4.2)
    box(m, "CT_PlasterRed", -9.0, 9.0, 0.4, 0.5, 3.6, 4.5, faces="all")
    for cx in (-8.2, -4.8, 4.8, 8.2):
        B.column_round(cx, 1.4, 0.0, 3.9, 0.2, segs=14)
    box(m, "CT_ConcreteWhite", -3.0, 3.0, SY0 - 0.1, SY0 + 2.6, H2, 9.6)
    box(m, "CT_PlasterRed", -3.0, 3.0, SY0 - 0.1, SY0 + 2.6, 9.6, 9.8)
    cy, cz, cr = SY0 - 0.14, 8.3, 0.9
    segs = 28
    for k in range(segs):
        a0, a1 = 2 * math.pi * k / segs, 2 * math.pi * (k + 1) / segs
        d.face("CT_TileWhite", [(cr * math.cos(a0), cy, cz + cr * math.sin(a0)), (cr * math.cos(a1), cy, cz + cr * math.sin(a1)),
                                (0, cy, cz)][::-1][::-1])
        d.face("CT_Steel", [(cr * math.cos(a0), cy + 0.01, cz + cr * math.sin(a0)),
                            (cr * math.cos(a1), cy + 0.01, cz + cr * math.sin(a1)),
                            ((cr + 0.1) * math.cos(a1), cy + 0.01, cz + (cr + 0.1) * math.sin(a1)),
                            ((cr + 0.1) * math.cos(a0), cy + 0.01, cz + (cr + 0.1) * math.sin(a0))][::-1][::-1])
    box(d, "CT_Steel", -0.04, 0.04, cy - 0.03, cy, cz, cz + 0.65)
    box(d, "CT_Steel", 0.0, 0.55, cy - 0.03, cy, cz - 0.04, cz + 0.04)
    # ---- mass of the south wing, rooms hollow on the ground floor
    # rooms: classroom x -18.6..-7.65, staff 7.65..14.85, hall -7.35..7.35; ground clear 3.4
    IY0, IY1 = SY0 + 0.3, 14.3
    solid = [(-29.7, -18.9), (14.85 + 0.3, 29.7)]
    for x0, x1 in solid:
        box(m, "CT_Plaster", x0, x1, SY0 + 0.3, SY1 - 0.3, 0.0, H2)
    # walls around the classroom (west wall) and staff room (east wall), partitions at -7.5 and 7.5
    box(m, "CT_Interior", -18.9, -18.6, IY0, 15.7, 0.0, H1)
    box(m, "CT_Interior", 14.85, 15.15, IY0, 15.7, 0.0, H1)
    box(m, "CT_Interior", -18.9, -7.35, IY1, IY1 + 0.3, 0.0, H1)            # classroom back wall (board)
    box(m, "CT_Interior", 7.35, 15.15, IY1, IY1 + 0.3, 0.0, H1)             # staff back wall
    box(m, "CT_Plaster", -18.9, -7.35, IY1 + 0.3, 15.7, 0.0, H1)             # filler behind
    box(m, "CT_Plaster", 7.35, 15.15, IY1 + 0.3, 15.7, 0.0, H1)
    for sx in (-1, 1):                                                       # partitions with door gaps
        xa, xb = (7.35, 7.65) if sx > 0 else (-7.65, -7.35)
        gap0, gap1 = 12.4, 13.6
        box(m, "CT_Interior", xa, xb, IY0, gap0, 0.0, H1)
        box(m, "CT_Interior", xa, xb, gap1, 15.7, 0.0, H1)
        box(m, "CT_Interior", xa, xb, gap0, gap1, 2.3, H1)
    # hall side walls (inside the partitions are shared) and back wall pieces handled by the facade below
    # ceilings (interior) and everything above
    box(m, "CT_Interior", -18.9, 15.15, IY0, 15.7, H1, H1 + SLAB, faces="all")
    box(m, "CT_Plaster", -18.9, 15.15, IY0, 15.7, H1 + SLAB, H2)
    # floors
    box(m, "CT_Floor", -18.6, 14.85, IY0, 15.7, 0.0, 0.02, faces="Z")
    # interior skins of the room fronts (CT_Interior), holes = ground bays
    def skin(xa, xb, bays_x):
        holes = []
        for (a, b) in bays_x:
            if a > xa and b < xb:
                holes.append((xb - b, xb - a, 0.9, 3.0))
        B.facade((xb, IY0), (xa, IY0), 0.0, H1, "CT_Interior", holes=holes, depth=0.02, reveal_mat="CT_Interior", back=False)
    gl = [(-30 + i * 3.75 + 0.3, -30 + (i + 1) * 3.75 - 0.3) for i in range(6)]
    skin(-18.6, -7.65, gl)
    gr = [(7.5 + i * 3.75 + 0.3, 7.5 + (i + 1) * 3.75 - 0.3) for i in range(6)]
    skin(7.65, 14.85, gr)
    # hall interior skins: front (sidelights + door) and back (door to the courtyard), CT_Interior
    B.facade((7.35, IY0), (-7.35, IY0), 0.0, H1, "CT_Interior",
             holes=[(0.35, 5.45, 0.3, 3.0), (9.25, 14.35, 0.3, 3.0), (6.15, 8.55, 0.0, 2.4)],
             depth=0.02, reveal_mat="CT_Interior", back=False)
    B.facade((-7.35, 15.7), (7.35, 15.7), 0.0, H1, "CT_Interior", holes=[(6.15, 8.55, 0.0, 2.4)],
             depth=0.02, reveal_mat="CT_Interior", back=False)
    # south wing back (courtyard side): bays, door in the middle
    # ground bays of the back side exclude the door zone [-3.75, 3.75] (u from x=20: u = 20 - x)
    holes = []
    n = round(40 / GRID)
    w = 40 / n
    for i in range(n):
        x0, x1 = 20 - (i + 1) * w, 20 - i * w          # bay in x
        u0, u1 = i * w + 0.3, (i + 1) * w - 0.3
        if abs((x0 + x1) / 2) > 2.9:
            holes.append((u0, u1, 0.9, 3.0))
        holes.append((u0, u1, 4.5, 6.6))
    holes.append((20 - 1.2, 20 + 1.2, 0.0, 2.4))
    FB = B.facade((20, SY1), (-20, SY1), 0.0, H2, "CT_Plaster", holes=holes, depth=0.3, reveal_mat="CT_ConcreteWhite", back=False)
    for h in holes:
        if h[3] - h[2] < 2.3:
            B.facade_window(FB, h[0], h[1], h[2], h[3], kind="public", cols=2, inset=0.12)
    _spandrels(B, FB, 40.0, GRID, "CT_PlasterYellow")
    B.entrance("court", (0.0, SY1, 0.0), 180.0, width=2.4, height=2.4, kind="street", leaves=2)
    # hall rear wall pieces inside: the hall interior is y 6.3..15.7, its end is the back facade (inner face hidden)
    # ---- hall benches
    for x in (-5.5, 5.5):
        box(d, "CT_Wood", x - 1.0, x + 1.0, 14.6, 15.05, 0.42, 0.47)
        for u in (x - 0.9, x + 0.8):
            box(d, "CT_Steel", u, u + 0.1, 14.65, 15.0, 0.0, 0.42)
        B.spot("hall_bench_%d" % (x > 0), "bench", (x, 14.8, 0.0), 180.0)
    _furnish(B, IY0, IY1)
    _classroom(B, IY1)
    _staff_room(B)
    _hall_things(B)
    _dress(B, IY1)
    _roof(m, -30, 30, SY0, SY1)
    # ================================================================== west and east wings
    for sgn in (-1, 1):
        xo, xi = 30 * sgn, 20 * sgn
        mx0, mx1 = sorted((xo - sgn * 0.3, xi + sgn * 0.3))
        box(m, "CT_Plaster", mx0, mx1, 40.0, 49.7, 0.0, H2)
        mat = "CT_Plaster"
        door_y = [22.0, 34.0] if sgn < 0 else [26.0]
        x0, x1 = _wing_rooms(B, sgn, door_y)                  # ground floor hollow: biology + music (W), canteen (E)
        du = [(y - 16.0) if sgn < 0 else (40.0 - y) for y in door_y]
        dskip = tuple(int(u // 4) for u in du)
        dh = [(u - 1.0, u + 1.0, 0.0, 2.4) for u in du]
        if sgn < 0:
            _ribbon(B, (xo, 50.0), (xo, SY0), mat, step=3.7, acc="CT_PlasterBlue")          # outer, faces -x
            _ribbon(B, (xi, SY1), (xi, 40.0), mat, acc="CT_PlasterYellow", skip_ground=dskip, doors=dh)   # courtyard side
            B.entrance("bio", (xi, 22.0, 0.0), 90.0, width=2.0, height=2.4, kind="street", leaves=1)
            B.entrance("music", (xi, 34.0, 0.0), 90.0, width=2.0, height=2.4, kind="street", leaves=1)
            _bio_room(B, x0, x1)
            _music_room(B, x0, x1)
        else:
            _ribbon(B, (xo, SY0), (xo, 50.0), mat, step=3.7, acc="CT_PlasterBlue")
            _ribbon(B, (xi, 40.0), (xi, SY1), mat, acc="CT_PlasterYellow", skip_ground=dskip, doors=dh)
            B.entrance("canteen", (xi, 26.0, 0.0), 270.0, width=2.0, height=2.4, kind="street", leaves=1)
            _canteen(B, x0, x1)
        _roof(m, min(xo, xi), max(xo, xi), SY1 - 0.3, 49.7)
    # ================================================================== north wing and hall
    for sgn in (-1, 1):
        x0, x1 = sorted((14.0 * sgn, 30.0 * sgn))
        box(m, "CT_Plaster", x0 + (0.3 if sgn < 0 else 0), x1 - (0.3 if sgn > 0 else 0), 40.3, 49.7, 0.0, H2)
        # back (north) facade faces +y
        if sgn < 0:
            _ribbon(B, (-14.0, 50.0), (-30.0, 50.0), "CT_PlasterGrey", step=3.7)
        else:
            _ribbon(B, (30.0, 50.0), (14.0, 50.0), "CT_PlasterGrey", step=3.7)
    # courtyard side of the north wing end bays (x 14..20 / -20..-14), faces -y
    _ribbon(B, (-20.0, 40.0), (-14.0, 40.0), "CT_Plaster", step=3.0)
    _ribbon(B, (14.0, 40.0), (20.0, 40.0), "CT_Plaster", step=3.0)
    _roof(m, -30, -14, 40.0, 49.7)
    _roof(m, 14, 30, 40.0, 49.7)
    # hall block 28 x 16, walls to 8.7, saw-tooth roof to 10.8
    HZ = 8.7
    box(m, "CT_Brick", -14.0, -13.7, 40.3, 50.0, 0.0, HZ)                   # gym side walls shared with the wings
    box(m, "CT_Brick", 13.7, 14.0, 40.3, 50.0, 0.0, HZ)
    hh = []
    n = 7
    w = 28 / n
    for i in range(n):
        hh.append((i * w + 0.5, (i + 1) * w - 0.5, 4.5, 7.5))
    # courtyard front (faces -y), from x -14 to 14; a tall door-less glazed foyer strip + high windows
    FHf = B.facade((-14.0, 40.0), (14.0, 40.0), 0.0, HZ, "CT_Brick", holes=hh + [(12.8, 15.2, 0.0, 2.4)], depth=0.3, reveal_mat="CT_ConcreteWhite", back=False)
    for h in hh:
        B.facade_window(FHf, *h, kind="public", cols=3, inset=0.12)
    B.entrance("gym", (0.0, 40.0, 0.0), 0.0, width=2.4, height=2.4, kind="street", leaves=2)
    # hall sides y 50..56 and back y=56
    F = B.facade((-14.0, 56.0), (-14.0, 50.0), 0.0, HZ, "CT_Brick", holes=[(1.0, 2.8, 4.5, 7.5), (3.6, 5.4, 4.5, 7.5)], depth=0.3, reveal_mat="CT_ConcreteWhite", back=False)
    for h in [(1.0, 2.8, 4.5, 7.5), (3.6, 5.4, 4.5, 7.5)]:
        B.facade_window(F, *h, kind="public", cols=2, inset=0.12)
    F = B.facade((14.0, 50.0), (14.0, 56.0), 0.0, HZ, "CT_Brick", holes=[(0.6, 2.4, 4.5, 7.5), (3.2, 5.0, 4.5, 7.5)], depth=0.3, reveal_mat="CT_ConcreteWhite", back=False)
    for h in [(0.6, 2.4, 4.5, 7.5), (3.2, 5.0, 4.5, 7.5)]:
        B.facade_window(F, *h, kind="public", cols=2, inset=0.12)
    bk = [(i * 4.0 + 0.5, (i + 1) * 4.0 - 0.5, 4.5, 7.5) for i in range(7)]
    F = B.facade((14.0, 56.0), (-14.0, 56.0), 0.0, HZ, "CT_Brick", holes=bk, depth=0.3, reveal_mat="CT_ConcreteWhite", back=False)
    for h in bk:
        B.facade_window(F, *h, kind="public", cols=2, inset=0.12)
    # gym interior skins (brick), then the furniture
    _skin_y(B, 40.3, -13.7, 13.7, [(-14 + i * 4 + 0.5, -14 + (i + 1) * 4 - 0.5, 4.5, 7.5) for i in range(7)] + [(-1.2, 1.2, 0.0, 2.4)], False, z1=HZ)
    _skin_y(B, 55.7, -13.7, 13.7, [(14 - (i + 1) * 4 + 0.5, 14 - i * 4 - 0.5, 4.5, 7.5) for i in range(7)], True, z1=HZ)
    _skin_x(B, -13.7, 40.3, 55.7, [(56 - 5.4, 56 - 3.6, 4.5, 7.5), (56 - 2.8, 56 - 1.0, 4.5, 7.5)], True, mat="CT_Brick", z1=HZ)
    _skin_x(B, 13.7, 40.3, 55.7, [(50 + 0.6, 50 + 2.4, 4.5, 7.5), (50 + 3.2, 50 + 5.0, 4.5, 7.5)], False, mat="CT_Brick", z1=HZ)
    _gym(B)
    _depth(B)
    _depth2(B)
    _depth4(B)
    _care(B)
    _r4(B)
    _r10(B)
    # saw-tooth roof: 4 teeth along y (each 4 m), ramps rise to +y, vertical faces glazed facing +y
    # build CCW polygon: bottom left->right (y 40->56), then back along the top from y=56 to 40
    top = [(56.0, HZ)]
    for k in range(3, -1, -1):
        ya = 40.0 + 4 * k
        top.append((ya + 4.0, 10.8))
        top.append((ya, HZ))
    poly = [(40.0, HZ - 0.3), (56.0, HZ - 0.3)] + top
    # remove duplicate points (consecutive equal)
    clean = []
    for p in poly:
        if not clean or abs(p[0] - clean[-1][0]) > 1e-6 or abs(p[1] - clean[-1][1]) > 1e-6:
            clean.append(p)
    if abs(clean[-1][0] - clean[0][0]) < 1e-6 and abs(clean[-1][1] - clean[0][1]) < 1e-6:
        clean.pop()
    _yz(m, "CT_ConcreteWhite", "CT_ConcreteWhite", clean, -14.0, 14.0)
    for k in range(4):
        ya = 40.0 + 4 * k + 4.0
        for (a, b) in ((-13.4, -4.5), (-4.2, 4.2), (4.5, 13.4)):
            B.window([(b, ya, 9.0), (a, ya, 9.0), (a, ya, 10.6), (b, ya, 10.6)], kind="public", cols=3, inset=-0.03, frame=0.05)
    # courtyard: benches along the wings and planters. The west wing's two sit between its doors (bio at y 22, music at
    # y 34: in front of them they blocked both), the east wing's clear of the canteen door (y 26). The board goes into
    # the shell with its legs (one piece, one mesh, as the hall's benches: in Detail it was not drawn in the game, two
    # concrete legs with the pupils sitting on air between them; tools/city/check_bench_seats.py)
    for i, (x, y, yaw) in enumerate(((-19.2, 26.6, 90.0), (-19.2, 29.4, 90.0), (19.2, 22.0, 270.0), (19.2, 34.0, 270.0),
                                      (-6.0, 40.0 - 0.9, 0.0), (6.0, 40.0 - 0.9, 0.0))):
        if abs(yaw) in (90.0, 270.0):
            box(m, "CT_Wood", x - 0.2, x + 0.25, y - 1.0, y + 1.0, 0.42, 0.47)
            box(m, "CT_Concrete", x - 0.2, x + 0.25, y - 0.9, y - 0.7, 0.0, 0.42)
            box(m, "CT_Concrete", x - 0.2, x + 0.25, y + 0.7, y + 0.9, 0.0, 0.42)
        else:
            box(m, "CT_Wood", x - 1.0, x + 1.0, y - 0.25, y + 0.2, 0.42, 0.47)
            box(m, "CT_Concrete", x - 0.9, x - 0.7, y - 0.2, y + 0.15, 0.0, 0.42)
            box(m, "CT_Concrete", x + 0.7, x + 0.9, y - 0.2, y + 0.15, 0.0, 0.42)
        B.spot("court_bench_%d" % i, "bench", (x, y, 0.0), yaw)
    for x in (-12.0, 12.0):
        box(m, "CT_ConcreteWhite", x - 3.0, x + 3.0, 26.0, 27.2, 0.0, 0.6)
        box(m, "CT_Grass", x - 2.85, x + 2.85, 26.15, 27.05, 0.55, 0.62, faces="Z")
    B.footprint = [(-30.5, 0.4), (30.5, 0.4), (30.5, 55.8), (-30.5, 55.8)]
    B.height = 10.8
