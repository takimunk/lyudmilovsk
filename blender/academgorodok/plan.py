"""The ensemble's plan and facades (pure Python): three houses, two gates, the square.

Sources: OpenStreetMap footprints (ways 27830839 Novikova 1, 27830823 Novikova 3, 27830844
Maksimova 8) and the photos in docs/academgorodok/refs (facade_notes.md has the reasoning behind
every number here; `(?)` there means a guess).

Ensemble frame (metres): x = east, y = north, z = up, origin at the centre of Novikova 1's
footprint at ground level. Each house has its own frame (u along its length, v across, z up,
Frame in geom.py). Everything a house is made of comes out as
  mesh:    geom.Mesh with walls, reveals, roofs, rooms behind the windows, slabs, steps
  details: [(name, kwargs, (x, y, z), yaw)] detail meshes from details.py placed in the house frame
"""
import math
import random

from common import FLOOR_H, PLINTH_H, SILL_H, WIN_H, WIN_W
import geom
from geom import Facade, Frame, Mesh, box

WALL_T = 0.5            # reveal depth (the real brick walls are ~0.64 m)
ROOM_D = 1.6            # depth of the lit room box behind each window
GROUND_SINK = 1.0       # walls go this far under the ground so slopes never show a gap

# --- frames from OSM (OSM local metres around 55.8005 N 37.4697 E, x east, y north) -------------
N1_OSM = (2.05, 5.08)
FRAMES = {
    # name: (centre x, centre y, yaw deg of the u axis, mirror u)
    "Novikova1": (0.0, 0.0, 93.0, False),
    "Novikova3": (-12.83 - N1_OSM[0], 76.14 - N1_OSM[1], -34.6, False),
    "Maksimova8": (-5.86 - N1_OSM[0], -68.74 - N1_OSM[1], -138.2, True),
}

# Novikova 1: 60.7 x 14.5 m, 4 floors; u = north, v+ = west (the yard), v- = east (the square)
N1_L, N1_D, N1_FLOORS = 60.7, 14.5, 4
# Side houses (mirror twins): 63.3 x 19.8 m, 3 floors; u+ = the gate end, v+ = the street,
# v- = the courtyard where the middle 35.5 m is set back 4.3 m between two end wings
S_L, S_D, S_FLOORS = 63.3, 19.8, 3
S_RECESS, S_RECESS_HALF = 4.3, 17.75

N1_PITCH = math.radians(22.0)
S_PITCH = math.radians(27.0)


def floor_z(k):
    """Floor level of storey k (0 = ground floor) over the ground."""
    return PLINTH_H + k * FLOOR_H


def eaves_z(floors):
    return floor_z(floors) + 0.35


class House:
    def __init__(self, name, frame):
        self.name = name
        self.frame = frame
        self.mesh = Mesh()
        self.inside = Mesh()         # what is only seen from close by or from within (a separate, near-only mesh)
        self.details = []
        self.rnd = random.Random(name)
        self.facades = []            # (Facade, [Opening], wall top) for interiors.py
        self.interiors = True        # walkable inside: interiors.py builds the stairs and flats
        self.stairs = []             # stair axes (house x)

    # facade-local helpers -----------------------------------------------------------------
    def detail(self, fac, name, u, y, z, at=None, **kw):
        if fac is None:
            self.details.append((name, kw, at, 0.0))
            return
        x, yy, zz = fac.to_building((u, y, z))
        self.details.append((name, kw, (x, yy, zz), fac.detail_yaw()))

    def add(self, fac, m):
        self.mesh.extend(fac.apply(m))


class Opening:
    def __init__(self, uc, z0, w, h, kind="window", unit="double", arch=False, surround="band",
                 room=True, frame_y=-0.12, fill=True):
        self.uc, self.z0, self.w, self.h = uc, z0, w, h
        self.fill = fill            # False: an open doorway (no leaves)
        self.kind, self.unit, self.arch, self.surround, self.room = kind, unit, arch, surround, room
        self.frame_y = frame_y

    @property
    def rect(self):
        return (self.uc - self.w / 2, self.uc + self.w / 2, self.z0, self.z0 + self.h)


def build_facade(house, fac, z_top, openings, extra=None, wall_mat="AC_Wall", plinth=True):
    """Wall with holes, reveals, the rooms behind, window/door units and their surrounds."""
    m = Mesh()
    holes = [o.rect for o in openings]
    geom.wall_with_holes(m, wall_mat, fac.length, -GROUND_SINK, z_top, holes)
    for o in openings:
        u0, u1, z0, z1 = o.rect
        geom.reveal(m, "AC_Wall", u0, u1, z0, z1, WALL_T, arch=o.arch)
        if o.arch:
            pass  # the hole is square; the unit and its surround fill the spandrels (see below)
        if o.room and o.kind == "window" and not house.interiors:
            _room(m, house.rnd, u0, u1, z0, z1, fac.length)
        if o.kind == "door":
            # a real door (ALyudDoor) instead of modelled leaves: shut, swinging out of the house
            import interiors
            x_, y_, _ = fac.to_building((o.uc, -WALL_T / 2, 0.0))
            door_h = o.h
            if o.arch:
                # ALyudDoor is rectangular: it fills the hole up to the springing, a fixed glazed
                # fanlight fills the half round above it
                r = o.w / 2
                door_h = o.h - r
                zs = z0 + door_h
                fan = [(o.uc + r * math.cos(math.pi * k / 12), zs + r * math.sin(math.pi * k / 12)) for k in range(13)]
                geom.extrude_profile(m, "AC_Glass", "AC_Frame", fan, 0.24, 0.25, lambda u, v, t: (u, -t, v))
                box(m, "AC_Frame", u0, u1, -0.28, -0.2, zs - 0.03, zs + 0.03)
                for a in (math.pi / 3, 2 * math.pi / 3):
                    for k in range(6):
                        rr = r * (k + 0.5) / 6
                        cx, cz = o.uc + rr * math.cos(a), zs + rr * math.sin(a)
                        box(m, "AC_Frame", cx - 0.02, cx + 0.02, -0.27, -0.21, cz - 0.04, cz + 0.04)
            locked = house.name == "Novikova1" and -10.4 < x_ < -2.5 and z0 < 1.0      # the shut-off rooms by the library
            interiors.add_door(house, (x_, y_, max(z0, 0.0)), fac.n, o.w, door_h, WALL_T, 2 if o.w >= 1.3 else 1,
                               not o.fill and not locked, locked, outside=True)
        elif o.fill:
            house.detail(fac, o.kind, o.uc, 0.0, z0, w=o.w, h=o.h, unit=o.unit)
        if o.surround:
            house.detail(fac, "surround", o.uc, 0.0, z0, w=o.w, h=o.h, style=o.surround)
        if o.arch:
            geom.arch_spandrels(m, wall_mat, u0, u1, z1)
            geom.reveal(m, "AC_Wall", u0, u1, z0, z1, WALL_T, arch=True)
    if plinth:
        # plinth band: projects 4 cm, from below ground to the ground-floor level
        segs = _split_by_doors(fac.length, [o for o in openings if o.z0 < PLINTH_H + 0.01])
        for a, b in segs:
            box(m, "AC_Plinth", a, b, 0.0, 0.04, -GROUND_SINK, PLINTH_H - 0.05)
    if extra:
        extra(m)
    house.add(fac, m)
    house.facades.append((fac, openings, z_top))


def _split_by_doors(length, doors):
    cuts = sorted((o.rect[0], o.rect[1]) for o in doors)
    segs, a = [], 0.0
    for c0, c1 in cuts:
        if c0 > a:
            segs.append((a, c0))
        a = max(a, c1)
    if a < length:
        segs.append((a, length))
    return segs


def _room(m, rnd, u0, u1, z0, z1, length):
    """A shallow lit room behind a window so it never reads as a black hole: side, top and bottom
    reveals continue into a box with a back wall; some windows get a curtain."""
    y0, y1 = WALL_T, WALL_T + ROOM_D
    pad = 0.6
    a, b = min(u0 - 0.02, max(u0 - pad, 0.6)), max(u1 + 0.02, min(u1 + pad, length - 0.6))
    c, d = z0 - SILL_H + 0.05, z1 + 0.4
    # (local frame: +y is outward; the room lies at -y)
    box(m, "AC_Room", a, b, -y1, -y0, c, d, faces="xXzZY")
    m.face("AC_Room", [(a, -y0, c), (b, -y0, c), (b, -y0, z0), (a, -y0, z0)])       # inner wall below sill
    if rnd.random() < 0.55:
        side = rnd.choice((-1, 1))
        cw = (u1 - u0) * rnd.uniform(0.25, 0.45)
        cu0, cu1 = (u0 - 0.1, u0 + cw) if side < 0 else (u1 - cw, u1 + 0.1)
        m.face("AC_Curtain", [(cu1, -y0 - 0.08, z0 - 0.3), (cu0, -y0 - 0.08, z0 - 0.3),
                              (cu0, -y0 - 0.08, z1 + 0.15), (cu1, -y0 - 0.08, z1 + 0.15)])
    if rnd.random() < 0.3:
        tu = rnd.uniform(u0, u1)          # a lamp shade or a cupboard silhouette deep in the room
        box(m, "AC_Furniture", tu - 0.4, tu + 0.4, -y1 + 0.02, -y1 + 0.45, c, c + rnd.uniform(1.2, 1.9))


def axes(start, end, n):
    """n evenly spaced window axes between start and end (centres)."""
    if n <= 0:
        return []
    s = (end - start) / n
    return [start + s * (i + 0.5) for i in range(n)]


def windows_on_axes(us, floors, unit="double", surrounds=None, skip=()):
    out = []
    for k in range(floors):
        for u in us:
            if (k, round(u, 2)) in skip:
                continue
            sur = (surrounds or {}).get(k, "band")
            out.append(Opening(u, floor_z(k) + SILL_H, WIN_W, WIN_H, unit=unit, surround=sur))
    return out


# ============================================================================================
# Novikova 1
# ============================================================================================

# Square facade, measured on commons_Marshal_Novikov_str._1_1_.jpg (the panorama) in units of the
# window step and scaled to the 60.7 m footprint: 4 windows between the bays, 2 beyond the side bays.
N1_BAYS = (-20.85, 0.0, 20.85)     # loggia bays on the square (east) facade, u of the bay axis
N1_BAY_W = 5.4
N1_WIN_STEP = 4.05
N1_BAY_GAP = 1.65                  # bay edge to the next window's axis
GASTRONOM_X = (-2.5, 18.2)         # the shop's ground floor (house x), gastronom.py
STAIR_WIN_Z = FLOOR_H / 2 + 0.8     # stair window sill over its storey's floor: 0.8 m over the half landing
SIDE_STAIRS = (-20.7, 0.0, 20.7)    # side houses: stair axes behind the street portals


def n1_window_xs():
    """Building x of the window axes on Novikova 1's square front (the doors take two on the ground floor)."""
    xs = []
    for b0, b1 in zip(N1_BAYS, N1_BAYS[1:]):
        s = b0 + N1_BAY_W / 2 + N1_BAY_GAP
        xs += [s + i * N1_WIN_STEP for i in range(4)]
    for side in (-1, 1):
        s = side * (N1_BAYS[2] + N1_BAY_W / 2 + N1_BAY_GAP)
        xs += [s + side * i * N1_WIN_STEP for i in range(2)]
    return sorted(xs)


def novikova1():
    h = House("Novikova1", Frame(*FRAMES["Novikova1"][:2], math.radians(FRAMES["Novikova1"][2])))
    L, D, F = N1_L, N1_D, N1_FLOORS
    x0, x1, y0, y1 = -L / 2, L / 2, -D / 2, D / 2
    ez = eaves_z(F)

    # --- east facade (the square): walked from south to north at v = -D/2 -------------------
    fac = Facade((x0, y0), (x1, y0))
    ops = []
    cu = lambda u: u - x0           # building u -> facade u
    for b in N1_BAYS:
        half = N1_BAY_W / 2
        # windows: 3 between the bays, 2 beyond the side bays (facade_notes.md: 3 (?4))
        ops += _n1_bay_openings(cu(b))
    win_us = sorted(cu(u) for u in n1_window_xs())
    for k in range(1, F):
        for u in win_us:
            ops.append(Opening(u, floor_z(k) + SILL_H, WIN_W, WIN_H))
    # ground floor: a double door next to each bay towards the middle, shop windows elsewhere
    door_us = {cu(N1_BAYS[1] - N1_BAY_W / 2 - N1_BAY_GAP), cu(N1_BAYS[1] + N1_BAY_W / 2 + N1_BAY_GAP)}
    for u in win_us:
        if any(abs(u - d) < 0.1 for d in door_us):
            ops.append(Opening(u, floor_z(0) - 0.15, 1.5, 2.65, kind="door", unit="double", room=False, surround=None))
        else:
            ops.append(Opening(u, floor_z(0) + 0.55, 2.0, 2.25, unit="shop", surround=None))
    # the Gastronom (gastronom.py) fills the ground floor from the central entrance to the north bay:
    # no room boxes behind its windows, the central entrance stands open
    for o in ops:
        bx = o.uc + x0
        if o.z0 < floor_z(1) and GASTRONOM_X[0] < bx < GASTRONOM_X[1]:
            o.room = False
            if o.kind == "door" and abs(bx) < 0.1:
                o.fill = False
    h.stairs = list(N1_BAYS)
    ground = [o for o in ops if o.z0 < floor_z(1) and (o.unit == "shop" or (o.kind == "door" and o.surround is None
                                                                            and o.w < 1.55))]
    lib_door = min((o.uc for o in ground if o.kind == "door"), key=lambda u: abs(u + x0 - 4.35))
    build_facade(h, fac, ez, ops, extra=lambda m: _n1_ground_details(m, ground, lib_door))
    for b in N1_BAYS:
        _n1_bay_details(h, fac, cu(b), ez)
    # the shop of old is a library now (Dima, 2026-10-25): library.py, the Gastronom as a fallback
    try:
        import library as shop
    except ImportError:
        import gastronom as shop
    h.inside.extend(shop.build())
    h.lights = list(shop.LIGHTS)
    h.plants = shop.procedural_plants() if hasattr(shop, "procedural_plants") else []
    import interiors
    for d in getattr(shop, "DOORS", []):
        interiors.add_door(h, d["at"], d["out"], d["w"], d["h"], d["wall"], d["leaves"], d["open"])
    # its boards: a picture per language on a quad over each label (AcademToggle.cpp, make_academ_signs.py)
    for (key, lx, ly, lz, lw, lh), nrm in zip(getattr(shop, "LABELS", []), getattr(shop, "LABEL_NORMALS", [])):
        if not key.startswith("sign.academ.library."):
            continue
        nx, ny = nrm[0], nrm[1]
        tx, ty = -ny, nx                        # along the board, to the viewer's right when facing it
        c = (lx + nx * 0.006, ly + ny * 0.006)
        pts = [(c[0] - tx * lw / 2, c[1] - ty * lw / 2, lz - lh / 2), (c[0] + tx * lw / 2, c[1] + ty * lw / 2, lz - lh / 2),
               (c[0] + tx * lw / 2, c[1] + ty * lw / 2, lz + lh / 2), (c[0] - tx * lw / 2, c[1] - ty * lw / 2, lz + lh / 2)]
        h.inside.face("AC_Sign_" + key.split(".")[-1], pts, [(0, 0), (1, 0), (1, 1), (0, 1)])
    for u in win_us:
        if not any(abs(u - d) < 0.1 for d in door_us):
            continue
        h.detail(fac, "steps", u, 0.0, 0.0, w=2.2, n=2, rise=(floor_z(0) - 0.15) / 2, tread=0.35)

    # --- north end (u = +L/2): walked from east to west ----------------------------------------
    _n1_end(h, Facade((x1, y0), (x1, y1)), ez)
    # --- west facade (yard): walked from north to south --------------------------------------
    fac = Facade((x1, y1), (x0, y1))
    ops = []
    entr = sorted(cu(-u) for u in N1_BAYS)         # the stairs sit behind the bays (?); walked north to south
    for e in entr:
        # at the ground: the lobby under the half landing is sunk to it (interiors._yard_pit)
        ops.append(Opening(e, 0.0, 1.4, 2.3, kind="door", unit="double", room=False, fill=False))
        for k in range(F - 1):                     # stair windows over the half landings
            ops.append(Opening(e, floor_z(k) + STAIR_WIN_Z, 1.9, 1.7, unit="triple"))
    wus = []
    for e0, e1 in zip([0.0] + entr, entr + [L]):
        a, b = (e0 + 2.0 if e0 else 1.4), (e1 - 2.0 if e1 < L else L - 1.4)
        n = max(1, round((b - a) / N1_WIN_STEP))
        wus += axes(a, b, n)
    for k in range(F):
        for u in wus:
            ops.append(Opening(u, floor_z(k) + SILL_H, WIN_W, WIN_H))
    build_facade(h, fac, ez, ops)
    for e in entr:
        h.detail(fac, "oculus", e, 0.0, ez - 1.25, d=0.75)
        _yard_porch(h, fac, e)
    for k in (1, 2, 3):                             # balconies on the yard side (?)
        for u in wus[1::3]:
            h.detail(fac, "balcony", u, 0.0, floor_z(k), length=2.6, depth=1.0, style="bars")
    # --- south end: walked from west to east ----------------------------------------------------
    _n1_end(h, Facade((x0, y1), (x0, y0)), ez)

    # --- roof with three gables over the square side -----------------------------------------------
    over = 0.95
    roof = Mesh()
    zr = geom.hip_roof(roof, "AC_Roof", "AC_Trim", "AC_Trim", x0, x1, y0, y1, ez, N1_PITCH, over)
    h.mesh.extend(roof)
    h.notches = [(b - N1_BAY_W / 2, b + N1_BAY_W / 2, y0 - over - 0.1, y0 + 0.02) for b in N1_BAYS]
    for b in N1_BAYS:
        _gable(h, b, y0, ez, N1_BAY_W, 3.0, back=D / 2)
    # modillions under the eaves, broken at the bays
    for side, (pa, pb) in enumerate((((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0)))):
        fac = Facade(pa, pb)
        for u in _rows(0.4, fac.length - 0.4, 0.62):
            bu = fac.to_building((u, 0, 0))
            if side == 0 and any(abs(bu[0] - b) < N1_BAY_W / 2 + 0.1 for b in N1_BAYS):
                continue
            h.detail(fac, "modillion", u, 0.0, ez, depth=over - 0.05)
    # chimneys: pairs either side of each gable and over the yard side
    for cx in (-24.0, -9.6, 9.6, 24.0):
        for cy in (-1.5, 2.5):
            z = geom.roof_z(cx, cy, x0, x1, y0, y1, ez, N1_PITCH, over)
            h.detail(None, "chimney", 0, 0, 0, at=(cx, cy, z - 0.3), h=2.2)
    # downpipes at the bay edges and the corners
    for b in N1_BAYS:
        for s in (-1, 1):
            h.detail(Facade((x0, y0), (x1, y0)), "downpipe", cu(b + s * (N1_BAY_W / 2 + 0.15)), 0.12, 0.0, h=ez)
    h.roof_top = zr
    return h


def _n1_bay_openings(bu):
    """Openings of one loggia bay (facade u of its axis): the portal door (open: the stair hall or
    the Gastronom behind it), two loggia doors, the Palladian window on the top floor."""
    ops = [Opening(bu, floor_z(0) - 0.15, 1.6, 2.6, kind="door", unit="double", room=False, surround=None, fill=False)]
    for k in (1, 2):
        ops.append(Opening(bu, floor_z(k) + 0.05, 2.4, 2.75, unit="french_door", surround=None))
    ops.append(Opening(bu, floor_z(3) + 0.05, 2.6, 2.95, unit="palladian", surround=None))
    return ops


def _globe(m, c, r, segs=10, rings=7):
    """An opal lamp globe (AC_LampGlobe), facade-local centre c."""
    def p(i, j):
        th, ph = 2 * math.pi * i / segs, math.pi * j / rings
        return (c[0] + r * math.sin(ph) * math.cos(th), c[1] + r * math.sin(ph) * math.sin(th), c[2] - r * math.cos(ph))
    for j in range(rings):
        for i in range(segs):
            q = [p(i, j), p(i + 1, j), p(i + 1, j + 1), p(i, j + 1)]
            if j == 0:
                q = [q[0], q[2], q[3]]
            elif j == rings - 1:
                q = [q[0], q[1], q[2]]
            m.face("AC_LampGlobe", q)


def _n1_ground_details(m, ground, sign_door_u):
    """The square facade's ground floor (Dima's photo docs/academgorodok/refs/dima/shop.jpg): wide white
    architraves round the doors and the big windows, a light well with a grate in front of each window,
    a globe lamp over each door, and the library's enamel sign beside its door (facade-local frame)."""
    for o in ground:
        u0, u1, z0, z1 = o.rect
        bw = 0.3
        box(m, "AC_Trim", u0 - bw, u0, 0.0, 0.05, max(z0 - (0.12 if o.kind != "door" else 0.0), PLINTH_H - 0.3), z1 + bw)
        box(m, "AC_Trim", u1, u1 + bw, 0.0, 0.05, max(z0 - (0.12 if o.kind != "door" else 0.0), PLINTH_H - 0.3), z1 + bw)
        box(m, "AC_Trim", u0 - bw, u1 + bw, 0.0, 0.05, z1, z1 + bw)
        if o.kind != "door":
            box(m, "AC_Trim", u0 - bw, u1 + bw, 0.0, 0.05, z0 - 0.12 - bw * 0.4, z0 - 0.12)
            box(m, "AC_FrameGreen", u0, u1, 0.0, 0.12, z0 - 0.04, z0)                  # green-painted sill
            # light well: a low concrete box with a grate, out from the wall
            box(m, "AC_Concrete", u0 - 0.25, u1 + 0.25, 0.0, 0.9, -0.2, 0.3, faces="xXyYZ")
            for i in range(int((u1 - u0 + 0.3) / 0.06)):
                gx = u0 - 0.15 + i * 0.06
                box(m, "AC_Iron", gx, gx + 0.012, 0.06, 0.84, 0.3, 0.32)
        else:
            # a globe lamp on a short bracket over the door's surround, left of its middle (shop.jpg)
            cu_, zg = u0 + 0.4, z1 + bw + 0.42
            box(m, "AC_Iron", cu_ - 0.05, cu_ + 0.05, 0.0, 0.03, zg - 0.12, zg + 0.04)
            box(m, "AC_Iron", cu_ - 0.015, cu_ + 0.015, 0.0, 0.2, zg - 0.03, zg)
            box(m, "AC_Iron", cu_ - 0.05, cu_ + 0.05, 0.15, 0.25, zg - 0.04, zg - 0.01)
            _globe(m, (cu_, 0.2, zg - 0.18), 0.14)
    for o in ground:
        if o.kind == "door" and abs(o.uc - sign_door_u) < 0.01:
            u1 = o.rect[1] + 0.3 + 0.35
            box(m, "AC_Trim", u1, u1 + 0.82, 0.0, 0.015, PLINTH_H + 1.55, PLINTH_H + 2.12)
            # the enamel board: its picture comes per language (sign.academ.library, AcademToggle.cpp)
            m.face("AC_Sign_library", [(u1 + 0.81, 0.02, PLINTH_H + 1.56), (u1 + 0.01, 0.02, PLINTH_H + 1.56),
                                      (u1 + 0.01, 0.02, PLINTH_H + 2.11), (u1 + 0.81, 0.02, PLINTH_H + 2.11)],
                   [(1, 0), (0, 0), (0, 1), (1, 1)])


def _n1_bay_details(h, fac, bu, ez):
    """The loggia stack in front of a bay: dark portal, four consoles, two loggias on columns with
    a solid parapet below and bars above, the top balcony; facade_notes.md section 2."""
    w = N1_BAY_W
    h.detail(fac, "portal_dark", bu, 0.0, floor_z(0) - 0.15, w=1.6, h=2.6)
    h.detail(fac, "steps", bu, 0.0, 0.0, w=2.6, n=2, rise=(floor_z(0) - 0.15) / 2, tread=0.35)
    for i in range(4):
        h.detail(fac, "console_big", bu - 1.95 + i * 1.3, 0.0, floor_z(1) - 0.25, h=1.2)
    depth = 1.0
    for k in (1, 2, 3):                                   # slabs at the loggia floors
        h.detail(fac, "slab", bu, 0.0, floor_z(k) - 0.25, w=w - 0.2, depth=depth + 0.1, t=0.25)
    for k in (1, 2):
        for s in (-1, 1):
            h.detail(fac, "pilaster", bu + s * (w / 2 - 0.35), depth - 0.25, floor_z(k), h=FLOOR_H - 0.25, w=0.5)
            h.detail(fac, "column", bu + s * 0.9, depth - 0.2, floor_z(k), h=FLOOR_H - 0.25, d=0.26)
    h.detail(fac, "parapet", bu, depth - 0.12, floor_z(1), length=w - 0.6, h=1.0)
    h.detail(fac, "railing", bu, depth - 0.12, floor_z(2), length=w - 0.6, h=1.0, style="bars")
    h.detail(fac, "railing", bu, depth - 0.12, floor_z(3), length=w - 0.6, h=1.0, style="bars")
    for s in (-1, 1):                                     # side returns of the loggias
        for k in (1, 2):
            h.detail(fac, "railing_side", bu + s * (w / 2 - 0.15), 0.0, floor_z(k), length=depth, h=1.0)
    # over the top floor's window a lunette under a white archivolt, and piers at the top balcony's
    # corners (docs/academgorodok/refs/dima/bay.jpg)
    lm = Mesh()
    r0, r1 = 0.95, 1.13
    zc = floor_z(3) + 0.05 + 2.95 - 0.25
    pts = []
    for k in range(13):
        a = math.pi * k / 12
        pts.append((bu + r1 * math.cos(a), zc + r1 * math.sin(a)))
    for k in range(12, -1, -1):
        a = math.pi * k / 12
        pts.append((bu + r0 * math.cos(a), zc + r0 * math.sin(a)))
    geom.extrude_profile(lm, "AC_Trim", "AC_Trim", pts, -0.06, 0.0, lambda u, v, t: (u, -t, v))
    for sgn in (-1, 1):
        box(lm, "AC_Trim", bu + sgn * (w / 2 - 0.3) - 0.14, bu + sgn * (w / 2 - 0.3) + 0.14, depth - 0.26, depth,
            floor_z(3), floor_z(3) + 1.12)
    h.add(fac, lm)
    h.detail(fac, "oculus", bu, 0.0, ez + 0.9, d=0.95)
    for s in (-1, 1):
        h.detail(fac, "swag", bu + s * 1.55, 0.0, ez + 0.75, length=1.3)


def _n1_end(h, fac, ez):
    """Short end (14.5 m): an arched side door at the square corner, a two-storey polygonal bay
    window at the yard corner with a balcony on top, 2-3 windows a floor and small vents."""
    L = fac.length
    ops = []
    # walked east -> west on the north end, west -> east on the south end: 'square' end differs
    square_first = fac.p0[1] < fac.p1[1]
    def at(t):            # t measured from the square corner
        return t if square_first else L - t
    ops.append(Opening(at(1.9), floor_z(0) - 0.15, 1.2, 2.7, kind="door", unit="arched", arch=True,
                       room=False, surround="arch"))
    for k in range(4):
        ops.append(Opening(at(5.2), floor_z(k) + SILL_H, 1.3, WIN_H))
    for k in (2, 3):
        ops.append(Opening(at(9.4), floor_z(k) + SILL_H, 1.3, WIN_H))
        ops.append(Opening(at(12.3), floor_z(k) + SILL_H, 1.3, WIN_H))
    for k in (0, 1):     # the bay window: wide glazed openings behind the polygonal bay
        ops.append(Opening(at(10.9), floor_z(k) + 0.8, 3.6, 2.1, unit="triple", surround=None))
    build_facade(h, fac, ez, ops)
    h.detail(fac, "bay_window", at(10.9), 0.0, PLINTH_H - 0.1, w=4.2, depth=1.1, h=2 * FLOOR_H + 0.4)
    h.detail(fac, "railing", at(10.9), 1.1, floor_z(2), length=4.0, h=1.0, style="bars")
    for k in range(1, 4):
        h.detail(fac, "vent", at(7.2), 0.0, floor_z(k) + 1.6, s=0.3)


def _gable(h, u, wall_v, ez, w, rise, back):
    """A gable rising from the wall plane over a bay (house frame: u along x, wall at v=wall_v,
    outside at -v): the triangle wall, a white raking cornice and its little roof running back
    into the main roof."""
    m = Mesh()
    a, b = u - w / 2, u + w / 2
    top = ez + rise
    # wall triangle (and the strip of wall up to the eaves line that the notch exposes)
    m.face("AC_Wall", [(b, wall_v, ez - 0.4), (a, wall_v, ez - 0.4), (a, wall_v, ez + 0.25), (u, wall_v, top), (b, wall_v, ez + 0.25)])
    over, t = 0.35, 0.22
    for s in (-1, 1):                      # raking cornice + roof slopes
        e = (u + s * (w / 2 + over), ez + 0.25 - over * rise / (w / 2))
        r = (u, top)
        y_front, y_back = wall_v - over, wall_v + back
        m.face("AC_Roof", [(e[0], y_front, e[1] + t), (e[0], y_back, e[1] + t), (r[0], y_back, r[1] + t), (r[0], y_front, r[1] + t)][::(1 if s < 0 else -1)])
        m.face("AC_Trim", [(e[0], y_front, e[1]), (r[0], y_front, r[1]), (r[0], y_front, r[1] + t), (e[0], y_front, e[1] + t)][::(-1 if s < 0 else 1)])
        m.face("AC_Trim", [(e[0], y_front, e[1]), (r[0], y_front, r[1]), (r[0], y_back, r[1]), (e[0], y_back, e[1])][::(1 if s < 0 else -1)])
    # (the faces above are listed clockwise: flip them to face out)
    m.faces = [(mt, list(reversed(i)), list(reversed(uv))) for mt, i, uv in m.faces]
    h.mesh.extend(m)


def _rows(a, b, step):
    n = max(1, int((b - a) / step))
    s = (b - a) / n
    return [a + s * (i + 0.5) for i in range(n)]


# ============================================================================================
# Side houses (Novikova 3; Maksimova 8 is its mirror twin)
# ============================================================================================

def side_house(name):
    cx, cy, yaw, mirror = FRAMES[name]
    h = House(name, Frame(cx, cy, math.radians(yaw), mirror=mirror))
    L, D, F = S_L, S_D, S_FLOORS
    x0, x1, y0, y1 = -L / 2, L / 2, -D / 2, D / 2
    r, rh = S_RECESS, S_RECESS_HALF
    ez = eaves_z(F)
    # footprint, counter-clockwise: courtyard side (y0) with the recess, gate end (x1), street (y1)
    poly = [(x0, y0), (-rh, y0), (-rh, y0 + r), (rh, y0 + r), (rh, y0), (x1, y0), (x1, y1), (x0, y1)]

    # --- street facade (y1), walked from the gate end (x1) to the far end (x0) -------------------
    fac = Facade((x1, y1), (x0, y1))
    Lf = fac.length
    ops, plan = [], []
    # From the gate corner: pier, 2 windows, portal, 5, portal (middle), 5, portal, 2, pier. The
    # 1946 street elevation (refs/interior/m24_2015_houses_06.jpg) and the 2025 photo show the
    # portals: an arched door in rustication, a balcony on consoles above it, a pedimented window
    # over that and a small gable on the roof; ground-floor windows with hoods on brackets.
    pier = 2.3
    seq = ["w", "w", "P", "w", "w", "w", "w", "w", "P", "w", "w", "w", "w", "w", "P", "w", "w"]
    widths = {"w": 3.35, "P": 4.2}
    total = sum(widths[s] for s in seq)
    scale = (Lf - 2 * pier) / total
    u = pier
    for s in seq:
        wdt = widths[s] * scale
        plan.append((s, u + wdt / 2))
        u += wdt
    hood = {0: "hood_ears", 1: "hood", 2: "band"}
    portal_us = [uc for s, uc in plan if s == "P"]
    for s, uc in plan:
        if s == "w":
            near = any(abs(uc - p) < 4.0 for p in portal_us)
            for k in range(F):
                sur = hood[k] if (k == 0 or near) else "band"
                ops.append(Opening(uc, floor_z(k) + SILL_H, 1.35, 1.85, surround=sur))
        else:
            ops.append(Opening(uc, floor_z(0) - 0.15, 1.3, 2.8, kind="door", unit="arched", arch=True,
                               room=False, surround=None, fill=False))
            ops.append(Opening(uc, floor_z(1) + 0.05, 1.3, 2.6, unit="french_door", surround="pediment"))
            ops.append(Opening(uc, floor_z(2) + SILL_H, 1.35, 1.85, surround="ears"))
    build_facade(h, fac, ez, ops)
    for s, uc in plan:
        if s == "P":
            h.detail(fac, "portal_side", uc, 0.0, floor_z(0) - 0.15, w=1.3, h=2.6)
            h.detail(fac, "steps", uc, 0.0, 0.0, w=2.2, n=2, rise=(floor_z(0) - 0.15) / 2, tread=0.35)
            for i in range(2):
                h.detail(fac, "console_big", uc - 1.15 + i * 2.3, 0.0, floor_z(1) - 0.25, h=1.2)
            h.detail(fac, "slab", uc, 0.0, floor_z(1) - 0.25, w=3.0, depth=0.9, t=0.25)
            h.detail(fac, "railing", uc, 0.85, floor_z(1), length=2.9, h=1.0, style="ornamental")
    # quoins and the 1947 cartouche at the gate-end corner of the street facade (u = 0 here)
    h.detail(fac, "quoin", 0.0, 0.0, PLINTH_H - 0.1, courses=11, course_h=0.5, corner=(x1, y1))
    h.detail(fac, "cartouche", 0.0, 0.0, PLINTH_H - 0.1 + 11 * 0.5, corner=(x1, y1))

    # --- gate end (x1), walked from the courtyard (y0) to the street (y1) --------------------------
    fac = Facade((x1, y0), (x1, y1))
    ops = []
    ends = [3.0, 7.6, 12.2, 16.6]
    for k in range(F):
        for i, u in enumerate(ends):
            ops.append(Opening(u, floor_z(k) + SILL_H, 1.35, 1.85, surround=hood[k] if k < 2 else "band"))
    build_facade(h, fac, ez, ops)
    h.gate_corner = fac.to_building((0.0, 0.0, 0.0))     # where the wicket block attaches

    # --- far end (x0), walked from the street (y1) to the courtyard (y0) ---------------------------
    fac = Facade((x0, y1), (x0, y0))
    ops = [Opening(3.0, floor_z(0) + 0.5, 1.8, 2.6, unit="arched", arch=True, surround="arch")]
    for k in (1, 2):
        ops.append(Opening(3.0, floor_z(k) + SILL_H, 1.35, 1.85))
    for u in (7.7, 12.4, 16.8):
        for k in range(F):
            ops.append(Opening(u, floor_z(k) + SILL_H, 1.35, 1.85))
    build_facade(h, fac, ez, ops)
    h.detail(fac, "bay_window", 7.7, 0.0, floor_z(1) - 0.3, w=3.4, depth=1.0, h=FLOOR_H + 0.3)
    h.detail(fac, "railing", 7.7, 1.0, floor_z(2), length=3.2, h=1.0, style="bars")

    # --- courtyard side (y0 with the recess), walked from the far end to the gate end ---------------
    seg = [((x0, y0), (-rh, y0)), ((-rh, y0), (-rh, y0 + r)), ((-rh, y0 + r), (rh, y0 + r)),
           ((rh, y0 + r), (rh, y0)), ((rh, y0), (x1, y0))]
    for i, (pa, pb) in enumerate(seg):
        fac = Facade(pa, pb)
        Lf = fac.length
        ops = []
        balc = []
        porch = None
        if i in (0, 4):                    # wing ends facing the courtyard; the axis next to the stair is its entrance
            us = axes(1.0, Lf - 1.0, 3)
            su = min(us, key=lambda u: min(abs(fac.to_building((u, 0, 0))[0] - sx) for sx in SIDE_STAIRS))
            ops += windows_on_axes([u for u in us if u != su], F)
            # the wing's stair stops 1.6 m past its flights (interiors.py): its yard door, and ordinary
            # windows above it (a store room behind them)
            ops += _stair_entrance(su, 1)
            porch = su
            ops += [o for o in windows_on_axes([su], F) if o.z0 > floor_z(1) - 0.5]
        elif i in (1, 3):                  # wing side faces: paired windows with a colonnette
            for k in range(F):
                ops.append(Opening(Lf / 2, floor_z(k) + SILL_H, 2.3, 1.85, unit="paired"))
        else:                              # the recess: the middle entrance, windows, two balconies
            ops += _stair_entrance(Lf / 2, F)
            porch = Lf / 2
            for a0, b0 in ((1.2, Lf / 2 - 1.8), (Lf / 2 + 1.8, Lf - 1.2)):
                us = axes(a0, b0, max(1, round((b0 - a0) / 3.6)))
                mid = us[len(us) // 2]
                balc.append(mid)
                ops += windows_on_axes([u for u in us if u != mid], F)
                ops.append(Opening(mid, floor_z(0) + SILL_H, WIN_W, WIN_H))
                for k in (1, 2):
                    ops.append(Opening(mid, floor_z(k) + 0.05, 1.3, 2.6, unit="french_door"))
        build_facade(h, fac, ez, ops)
        if porch is not None:
            _yard_porch(h, fac, porch)
        for mid in balc:
            for k in (1, 2):
                h.detail(fac, "balcony", mid, 0.0, floor_z(k), length=3.2, depth=1.2, style="ornamental", consoles=True)
    h.stairs = list(SIDE_STAIRS)

    # --- roof: the main hip over the full-depth part, the wings' own hips into it -------------------
    over = 1.1
    roof = Mesh()
    zr = geom.hip_roof(roof, "AC_Roof", "AC_Timber", "AC_Timber", x0, x1, y0 + r, y1, ez, S_PITCH, over)
    for wx0, wx1 in ((x0, -rh), (rh, x1)):
        geom.hip_roof(roof, "AC_Roof", "AC_Timber", "AC_Timber", wx0, wx1, y0, y0 + r + 4.0, ez, S_PITCH, over)
    h.mesh.extend(roof)
    h.notches = []
    # the gabled bay on the street side
    for s, uc in plan:
        if s == "P":
            bx = Facade((x1, y1), (x0, y1)).to_building((uc, 0, 0))[0]
            _gable_side(h, bx, y1, ez, 3.6, 1.7, 3.5)
            h.notches.append((bx - 1.8, bx + 1.8, y1 - 0.02, y1 + over + 0.1))
    # rafter tails all round
    for pa, pb in (((x0, y1 - 0.0), (x0, y0)),):
        pass
    outline = [(x0, y0), (-rh, y0), (-rh, y0 + r), (rh, y0 + r), (rh, y0), (x1, y0), (x1, y1), (x0, y1)]
    for pa, pb in zip(outline, outline[1:] + outline[:1]):
        fac = Facade(pa, pb)
        if fac.length < 5.0:
            continue                      # the short recess returns are under the wings' eaves
        for u in _rows(0.6, fac.length - 0.6, 1.1):
            bp = fac.to_building((u, 0, 0))
            if any(n[0] - 0.1 < bp[0] < n[1] + 0.1 and abs(bp[1] - y1) < 0.1 for n in h.notches):
                continue
            h.detail(fac, "rafter", u, 0.0, ez, length=over)
    for cx in (-22.0, -8.0, 8.0, 22.0):
        z = geom.roof_z(cx, 3.0, x0, x1, y0 + r, y1, ez, S_PITCH, over)
        h.detail(None, "chimney", 0, 0, 0, at=(cx, 3.0, z - 0.3), h=2.0)
    for u in (1.1, S_L - 0.6):          # beside the quoin (commons_Maksimova_str._8_1_.jpg)
        h.detail(Facade((x1, y1), (x0, y1)), "downpipe", u, 0.12, 0.0, h=ez)
    h.roof_top = zr
    return h


def _yard_porch(h, fac, u, w=1.4, top=2.3):
    """Dress a yard entrance (the open door w x top at the ground, centred at u on fac; its surround is the opening's
    own): a cast concrete canopy with a sheet-steel top on two iron brackets, and an opal globe on a short arm under it
    (a mesh only: the lights stay as they are). Facade frame: u along, y out of the wall, z up."""
    m = Mesh()
    # the canopy: 2.6 m wide, 1.15 m deep, its underside at 2.75
    a, b, d, z = u - 1.3, u + 1.3, 1.15, 2.75
    box(m, "AC_Concrete", a, b, 0.0, d, z, z + 0.12)
    box(m, "AC_Trim", a - 0.02, b + 0.02, d - 0.04, d + 0.02, z - 0.06, z + 0.14)          # its fascia
    box(m, "AC_RoofDark", a - 0.03, b + 0.03, 0.0, d + 0.05, z + 0.14, z + 0.16)
    to3d = lambda yy, zz, uu: (uu, yy, zz)                       # profile (y, z) made solid along u
    for c in (a + 0.25, b - 0.25):
        box(m, "AC_Iron", c - 0.015, c + 0.015, 0.0, d - 0.08, z - 0.06, z)                 # the bracket's top bar
        geom.extrude_profile(m, "AC_Iron", "AC_Iron", [(0.0, z - 0.75), (0.0, z - 0.68), (d - 0.12, z - 0.06), (d - 0.2, z - 0.06)],
                             c - 0.012, c + 0.012, to3d)                                       # its strut
        box(m, "AC_Iron", c - 0.06, c + 0.06, 0.0, 0.015, z - 0.82, z + 0.02)                  # the wall plate
    box(m, "AC_Iron", u - 0.02, u + 0.02, 0.0, 0.3, z - 0.1, z - 0.06)                        # the lamp's arm
    _globe(m, (u, 0.3, z - 0.26), 0.13, segs=12, rings=8)
    h.add(fac, m)


def _stair_entrance(u, F):
    """A yard entrance (open) with the stair's windows over the half landings above it."""
    ops = [Opening(u, 0.0, 1.4, 2.3, kind="door", unit="double", room=False, fill=False)]     # at the ground (interiors._yard_pit)
    for k in range(F - 1):
        ops.append(Opening(u, floor_z(k) + STAIR_WIN_Z, 1.7, 1.6, unit="triple"))
    return ops


def _gable_side(h, u, wall_v, ez, w, rise, back):
    """Gable over the street-side loggia bay of a side house (outside at +v here)."""
    m = Mesh()
    _gable(_Proxy(m), -u, -wall_v, ez, w, rise, back)
    # mirror v back: (x, y) -> (-x, -y) is a rotation, winding stays
    h.mesh.extend(m.transformed(lambda p: (-p[0], -p[1], p[2])))
    fac = Facade((u + w, wall_v), (u - w, wall_v))
    for sgn in (-1, 1):
        h.detail(fac, "swag", w + sgn * 0.75, 0.0, ez + 0.55, length=0.9)


class _Proxy:
    def __init__(self, m):
        self.mesh = m


# ============================================================================================
# Gates and the square
# ============================================================================================

# A gate (Dima's photos docs/academgorodok/refs/dima/arch1.jpg, arch2.jpg): on each side of the drive an
# ochre block against the house, with an arched passage for people under a white archivolt, a white band
# and cornice and a low hipped cap; from each block a scrolled wing (ochre, its S-curved edge white)
# steps down towards the drive; a concrete plinth under both.
GATE_BLOCK_W, GATE_BLOCK_D, GATE_BLOCK_H = 3.0, 1.1, 5.0
GATE_ARCH_W, GATE_ARCH_H = 1.5, 3.1
# the scrolled wing (refs/dima/arch2.jpg, arch1.jpg; QA 2026-10-25: as tall as the arch, broad): (out from
# the block, height over the plinth), clockwise from the top at the block. Its foot reaches 1.3 m out, the top
# volute sits at the arch's springing, a neck between them
GATE_WING = [(0.0, 2.62), (0.2, 2.68), (0.42, 2.6), (0.58, 2.42), (0.62, 2.2), (0.56, 1.98), (0.5, 1.8),
             (0.56, 1.55), (0.72, 1.36), (0.95, 1.2), (1.15, 1.08), (1.27, 0.88), (1.3, 0.62), (1.24, 0.36),
             (1.1, 0.14), (0.9, 0.02), (0.7, 0.0), (0.0, 0.0)]
GATE_WING_T = 0.4


def gates(houses):
    """The two gates. Returns ([], lines, mesh): the gates' geometry in the ensemble frame (no detail
    pieces any more) and each gate's line from the side house's corner to Novikova 1's."""
    n1 = houses["Novikova1"]
    m = Mesh()
    lines = []
    for name, n1_corner in (("Novikova3", (N1_L / 2, -N1_D / 2)), ("Maksimova8", (-N1_L / 2, -N1_D / 2))):
        s = houses[name]
        a = s.frame(s.gate_corner)
        b = n1.frame((n1_corner[0], n1_corner[1], 0.0))
        dx, dy = b[0] - a[0], b[1] - a[1]
        L = math.hypot(dx, dy)
        d = (dx / L, dy / L)
        nl = (-d[1], d[0])                      # left of the gate line: (u along it, y, z) is right-handed
        loc = Mesh()
        W = GATE_BLOCK_W
        _gate_block(loc, 0.0, W, +1)            # against the side house, its wing towards the drive
        _gate_block(loc, L - W, L, -1)          # against Novikova 1
        m.extend(loc.transformed(lambda p, a=a, d=d, nl=nl: (a[0] + d[0] * p[0] + nl[0] * p[1],
                                                             a[1] + d[1] * p[0] + nl[1] * p[1], p[2])))
        lines.append((a, b))
    return [], lines, m


def _gate_block(m, u0, u1, wing_dir):
    """One block of a gate in the gate's local frame (u along the line, y across it, z up), its wing
    on the side wing_dir (+1: towards +u)."""
    D, H = GATE_BLOCK_D, GATE_BLOCK_H
    y0, y1 = -D / 2, D / 2
    uc = (u0 + u1) / 2
    aw, ah = GATE_ARCH_W, GATE_ARCH_H
    r = aw / 2
    ua0, ua1, zs = uc - r, uc + r, ah - r
    pl = 0.4
    # the granite plinth under the block and its wing (split at the passage), the piers, the wall over
    # the arch, the spandrels and the soffit
    uf = u1 if wing_dir > 0 else u0
    uw = uf + wing_dir * (GATE_WING[12][0] + 0.06)
    box(m, "AC_Granite", min(u0 - 0.03, uw), ua0, y0 - 0.03, y1 + 0.03, -0.4, pl)
    box(m, "AC_Granite", ua1, max(u1 + 0.03, uw), y0 - 0.03, y1 + 0.03, -0.4, pl)
    box(m, "AC_Wall", u0, ua0, y0, y1, pl, ah, faces="xXyY")
    box(m, "AC_Wall", ua1, u1, y0, y1, pl, ah, faces="xXyY")
    box(m, "AC_Wall", u0, u1, y0, y1, ah, H - 0.2, faces="xXyY")
    seg = 14
    arc = [(uc + r * math.cos(math.pi * k / seg), zs + r * math.sin(math.pi * k / seg)) for k in range(seg + 1)]
    half = seg // 2
    right = [(ua1, zs), (ua1, ah)] + [(uc, ah)] + arc[half - 1:0:-1]
    left = [(uc, ah), (ua0, ah), (ua0, zs)] + arc[seg - 1:half:-1]
    to3d = lambda u, v, t: (u, -t, v)          # profile (u, z) solid across y
    for poly in (right, left):
        geom.extrude_profile(m, "AC_Wall", "AC_Wall", poly, -y1, -y0, to3d)
    # the archivolt (a white U round the passage) on both faces
    band = 0.18
    outer = [(uc + (r + band) * math.cos(math.pi * k / seg), zs + (r + band) * math.sin(math.pi * k / seg)) for k in range(seg + 1)]
    inner = [(uc + r * math.cos(math.pi * k / seg), zs + r * math.sin(math.pi * k / seg)) for k in range(seg + 1)]
    u_ring = [(ua1 + band, pl), (ua1 + band, zs)] + outer[1:-1] + [(ua0 - band, zs), (ua0 - band, pl), (ua0, pl), (ua0, zs)] + \
        inner[-2:0:-1] + [(ua1, zs), (ua1, pl)]
    for t0, t1 in ((-y0, -y0 + 0.035), (-y1 - 0.035, -y1)):
        geom.extrude_profile(m, "AC_Trim", "AC_Trim", u_ring, t0, t1, to3d)
    # a white band at 4 m under a dark flashing, the cornice and the dark sheet-steel cap
    box(m, "AC_Trim", u0 - 0.06, u1 + 0.06, y0 - 0.06, y1 + 0.06, 3.95, 4.12)
    box(m, "AC_RoofDark", u0 - 0.08, u1 + 0.08, y0 - 0.08, y1 + 0.08, 4.12, 4.15)
    box(m, "AC_Trim", u0 - 0.03, u1 + 0.03, y0 - 0.03, y1 + 0.03, 4.15, 4.2)
    box(m, "AC_Trim", u0 - 0.2, u1 + 0.2, y0 - 0.2, y1 + 0.2, H - 0.2, H)
    geom.hip_roof(m, "AC_RoofDark", "AC_RoofDark", "AC_RoofDark", u0, u1, y0, y1, H, math.radians(20), 0.25, fascia_h=0.06)
    # the scrolled wing (refs: academ_photo_arch1/2): ochre, its S-curved edge a smooth line, a raised white moulding
    # along the curve on both faces, the top volute all white with a raised spiral curling into its eye, the lower one
    # curling in from the foot the same way
    _gate_wing(m, uf, wing_dir, pl, to3d)


def _chaikin_open(pts, iters=3):
    """Corner-cutting of an open polyline, its two ends kept."""
    for _ in range(iters):
        out = [pts[0]]
        for (ax, ay), (bx, by) in zip(pts, pts[1:]):
            out.append((0.75 * ax + 0.25 * bx, 0.75 * ay + 0.25 * by))
            out.append((0.25 * ax + 0.75 * bx, 0.25 * ay + 0.75 * by))
        out.append(pts[-1])
        pts = out
    return pts


def _face_out(m, mat, pts, uvs, want):
    """A face wound so that it looks along want (x, y, z)."""
    a, b, c = pts[0], pts[1], pts[2]
    u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    if n[0] * want[0] + n[1] * want[1] + n[2] * want[2] < 0:
        pts, uvs = pts[::-1], uvs[::-1]
    m.face(mat, pts, uvs)


def _wing_curve():
    """The wing's free edge as a smooth line (wing coordinates: out from the block, height over the plinth)."""
    return _chaikin_open(GATE_WING[:-1], 2)


def _relief(m, mat, strip_out, strip_in, t, h, P, faces=(-1, 1), side_out=True):
    """A raised band between two polylines (wing coordinates) on the wing's faces: its top h proud of the face at
    +-t, its inner side, and its outer side when side_out. P(s, z, y) -> 3D. UVs in metres."""
    acc = 0.0
    for i in range(len(strip_out) - 1):
        o0, o1, i0, i1 = strip_out[i], strip_out[i + 1], strip_in[i], strip_in[i + 1]
        L = math.hypot(o1[0] - o0[0], o1[1] - o0[1])
        for f in faces:
            y0, y1 = f * t, f * (t + h)
            _face_out(m, mat, [P(*o0, y1), P(*o1, y1), P(*i1, y1), P(*i0, y1)],
                      [(acc, 0.0), (acc + L, 0.0), (acc + L, 0.2), (acc, 0.2)], _dir_y(P, f))
            for a, b, want_in in ((i0, i1, True), (o0, o1, False)) if side_out else ((i0, i1, True),):
                # the side's normal: across the strip, toward the inner line for the inner side
                mx, mz = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
                ox, oz = ((o0[0] + o1[0]) / 2, (o0[1] + o1[1]) / 2) if want_in else ((i0[0] + i1[0]) / 2, (i0[1] + i1[1]) / 2)
                d = (mx - ox, mz - oz)
                pa, pb = P(a[0], a[1], 0.0), P(a[0] + d[0], a[1] + d[1], 0.0)
                want = (pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2])
                _face_out(m, mat, [P(*a, y0), P(*b, y0), P(*b, y1), P(*a, y1)],
                          [(acc, 0.0), (acc + L, 0.0), (acc + L, h), (acc, h)], want)
        acc += L


def _dir_y(P, f):
    a, b = P(0.0, 0.0, 0.0), P(0.0, 0.0, f)
    return (b[0] - a[0], b[1] - a[1], b[2] - a[2])


def _spiral_strip(c, r0, r1, a0, turns, w, n, sense):
    """A flat ribbon curling from radius r0 (outside) to r1 (the eye): its outer and inner edges."""
    out, inn = [], []
    for k in range(n + 1):
        f = k / n
        a = a0 + sense * 2 * math.pi * turns * f
        r = r0 + (r1 - r0) * f
        ww = w * (1.0 - 0.45 * f)
        out.append((c[0] + r * math.cos(a), c[1] + r * math.sin(a)))
        inn.append((c[0] + (r - ww) * math.cos(a), c[1] + (r - ww) * math.sin(a)))
    return out, inn


def _boss(m, c, r, t, h, P):
    """The volute's eye: a round boss r across, h proud of both faces."""
    ring = [(c[0] + r * math.cos(2 * math.pi * k / 12), c[1] + r * math.sin(2 * math.pi * k / 12)) for k in range(13)]
    _relief(m, "AC_Trim", ring, [(c[0] + 0.4 * (x - c[0]), c[1] + 0.4 * (z - c[1])) for x, z in ring], t, h, P)
    for f in (-1, 1):
        cap = [P(x + 0.0, z, f * (t + h)) for x, z in [(c[0] + 0.4 * (x - c[0]), c[1] + 0.4 * (z - c[1])) for x, z in ring[:-1]]]
        _face_out(m, "AC_Trim", cap, [(p_[0], p_[2]) for p_ in cap], _dir_y(P, f))


def _gate_wing(m, uf, wing_dir, pl, to3d):
    t = GATE_WING_T / 2
    curve = _wing_curve()
    prof = [(uf + wing_dir * p[0], pl + p[1]) for p in curve + [GATE_WING[-1]]]
    geom.extrude_profile(m, "AC_Wall", "AC_Trim", prof, -t, t, to3d)
    P = lambda s_, z_, y_: (uf + wing_dir * s_, -y_, pl + z_)        # to3d(u, v, t) = (u, -t, v)

    def on_faces(poly):
        """A flat white patch [(out, height over the plinth)] just off both faces of the wing."""
        for f in (-1, 1):
            pts = [P(q[0], q[1], f * (t + 0.006)) for q in poly]
            _face_out(m, "AC_Trim", pts, [(q[0], q[1]) for q in poly], _dir_y(P, f))
    # the moulding: 0.17 m wide, 0.035 proud, its outer edge on the wing's edge (the edge itself is white)
    inner = []
    for i, (x, z) in enumerate(curve):
        a, b = curve[max(i - 1, 0)], curve[min(i + 1, len(curve) - 1)]
        dx, dz = b[0] - a[0], b[1] - a[1]
        ln = math.hypot(dx, dz) or 1.0
        inner.append((x + dz / ln * 0.17, z - dx / ln * 0.17))       # into the wing (the outline runs clockwise)
    _relief(m, "AC_Trim", curve, inner, t, 0.035, P)
    # the top volute: a white disc on the face, a raised spiral curling into a raised eye
    vc, vr = (0.32, 2.3), 0.27
    on_faces([(vc[0] + vr * math.cos(2 * math.pi * k / 24), vc[1] + vr * math.sin(2 * math.pi * k / 24)) for k in range(24)])
    o, i_ = _spiral_strip(vc, vr - 0.02, 0.07, math.radians(20), 1.4, 0.06, 30, -1)
    _relief(m, "AC_Trim", o, i_, t + 0.006, 0.03, P)
    _boss(m, vc, 0.065, t + 0.006, 0.04, P)
    # the lower volute: a white crescent curling in from the foot, a raised spiral on it
    lc, lr0, lr1 = (0.88, 0.6), 0.22, 0.38
    for k in range(20):
        a0, a1 = math.radians(-60 + 12 * k), math.radians(-60 + 12 * (k + 1))
        on_faces([(lc[0] + lr1 * math.cos(a0), lc[1] + lr1 * math.sin(a0)), (lc[0] + lr1 * math.cos(a1), lc[1] + lr1 * math.sin(a1)),
                  (lc[0] + lr0 * math.cos(a1), lc[1] + lr0 * math.sin(a1)), (lc[0] + lr0 * math.cos(a0), lc[1] + lr0 * math.sin(a0))])
    o, i_ = _spiral_strip(lc, lr0 + 0.02, 0.05, math.radians(180), 1.1, 0.05, 24, 1)
    _relief(m, "AC_Trim", o, i_, t + 0.006, 0.025, P)
    _boss(m, lc, 0.05, t + 0.006, 0.035, P)

SQUARE = {
    "fountain": (22.9 - N1_OSM[0], 6.6 - N1_OSM[1]),
    "bed_r": 5.7,
    "x_end": 80.0,          # the street
}
DRIVES_Y = (38.4, -38.9)    # the drives through the two gates into the yard (ensemble y of their axes, 4.4 m wide)


def square_mesh():
    """Paths and lawns of the square in front of Novikova 1 (ensemble frame)."""
    m = Mesh()
    fx, fy = SQUARE["fountain"]
    # asphalt apron along the front and a ring round the bed, the axis path to the street
    _flat(m, "AC_Asphalt", [(8.0, -40.0), (16.0, -40.0), (16.0, 40.0), (8.0, 40.0)], 0.02)
    _flat(m, "AC_Asphalt", [(fx, fy - 1.6), (SQUARE["x_end"], fy - 1.6), (SQUARE["x_end"], fy + 1.6), (fx, fy + 1.6)], 0.02)
    # the street along the square (to the lower station and on into the town)
    _flat(m, "AC_Asphalt", [(SQUARE["x_end"], -115.0), (SQUARE["x_end"] + 9.0, -115.0), (SQUARE["x_end"] + 9.0, 115.0), (SQUARE["x_end"], 115.0)], 0.03)
    # its kerbs, the zebra on the square's axis and the station's forecourt across it (the first thing you step onto)
    m.extend(street_edges())
    m.extend(forecourt())
    m.extend(square_lamps())
    # the garden: clipped privet along the paths (gaps where paths cross), loose spiraea along the
    # street, flowers round the fountain and along the facade (commons_Marshal_Novikov_str._1_1_.jpg,
    # _2_.jpg). All of it is AProceduralPlant (layout "plants"), the plants thread's species (Dima: every
    # plant goes through our plant system)
    del SQUARE_PLANTS[:]
    xe = SQUARE["x_end"]
    for side in (-1, 1):
        y_in = fy + side * 2.4
        _hedge_row("Privet", fx + SQUARE["bed_r"] + 2.6, xe - 1.2, y_in, y_in)
        y0, y1 = sorted((fy + side * 9.0, fy + side * 34.0))
        _hedge_row("Privet", 17.35, 17.35, y0, y1)                  # behind the apron
        _hedge_row("Spiraea", xe - 0.65, xe - 0.65, y0, y1, step=1.6)  # along the street
    rnd = random.Random(7)
    beds = ("DayLily", "Marigold", "Aster", "Cosmos")
    for i in range(36):                                 # inside the fountain's ring
        t = 2 * math.pi * (i + rnd.uniform(-0.2, 0.2)) / 36
        r = SQUARE["bed_r"] - rnd.uniform(0.7, 2.2)
        _plant(beds[i % 4], fx + r * math.cos(t), fy + r * math.sin(t), rnd)
    # under the ground-floor windows, kept 1.7 m clear of every door (Dima: the beds blocked the
    # stair entrances behind the bays)
    f1 = Frame(*FRAMES["Novikova1"][:2], math.radians(FRAMES["Novikova1"][2]))
    doors_x = (-N1_BAYS[2], -4.35, 0.0, 4.35, N1_BAYS[2])
    doors_y = [f1((bx, 0.0, 0.0))[1] for bx in doors_x]
    # and off the light wells in front of the shop windows (refs/dima/shop.jpg: no flowers there)
    wells_y = [f1((bx, 0.0, 0.0))[1] for bx in n1_window_xs() if all(abs(bx - d) > 0.1 for d in doors_x)]
    for y0, y1 in ((-29.5, -5.5), (5.5, 29.5)):
        n = int((y1 - y0) / 0.9)
        for k in range(n):
            yy = y0 + (k + 0.5) * (y1 - y0) / n
            if any(abs(yy - dy) < 1.7 for dy in doors_y) or any(abs(yy - wy) < 1.45 for wy in wells_y):
                continue
            _plant(rnd.choice(("Marigold", "Aster", "Aster", "DayLily")), 7.75 + rnd.uniform(-0.12, 0.12), yy, rnd)
    # drives through the gates into the yard
    for gy in DRIVES_Y:
        _flat(m, "AC_Asphalt", [(-35.0, gy - 2.2), (SQUARE["x_end"], gy - 2.2), (SQUARE["x_end"], gy + 2.2), (-35.0, gy + 2.2)], 0.025)
    ring = [(fx + (SQUARE["bed_r"] + 2.2) * math.cos(t), fy + (SQUARE["bed_r"] + 2.2) * math.sin(t))
            for t in [2 * math.pi * i / 48 for i in range(48)]]
    _flat(m, "AC_Asphalt", ring, 0.021)
    bed = [(fx + SQUARE["bed_r"] * math.cos(t), fy + SQUARE["bed_r"] * math.sin(t)) for t in [2 * math.pi * i / 48 for i in range(48)]]
    _flat(m, "AC_Soil", bed, 0.12)
    return m



# --- the walks that are cleared in winter (tools/animal_map.py: the walk grid's paved cells, which the winter's
# paths are cut from, docs/winter.md "Paths and shovelling") ----------------------------------------------------
# Before, the grid marked the square's whole south half paved and the apron, the ring's west half and the drives not:
# wide paving keeps its snow (LyudWinter.cpp: people clear walkways, not squares), so after a snowfall nothing on the
# square was cleared and the doorsteps' paths ran off across the lawns. These follow the asphalt the square is laid
# with, at the width a janitor clears: a 4.5 m strip along Novikova 1 (the apron is 8 m), the axis path, the ring
# round the fountain's bed, both drives into the yard, the zebra and the forecourt's cast-stone band to the station,
# the grocery's forecourt. Every strip is under ~8 m wide, so all of it is shovelled; the lawns, the beds, the
# street and the rest of the forecourt keep their snow and the berms go beside the walks.
WINTER_APRON_X = (9.5, 14.0)


def winter_walk(x, y):
    """True where (x, y) (ensemble frame) is on a walk that is cleared of snow."""
    fx, fy = SQUARE["fountain"]
    xe = SQUARE["x_end"]
    if WINTER_APRON_X[0] <= x <= WINTER_APRON_X[1] and abs(y) <= 40.0:
        return True                                                     # along Novikova 1's square front
    if N1_D / 2 <= x <= WINTER_APRON_X[0] and any(abs(y - dy) <= 1.2 for dy in _n1_square_doors_y()):
        return True                                                     # from each of its square doors to that strip
    r = math.hypot(x - fx, y - fy)
    if r < SQUARE["bed_r"] + 0.1:
        return False                                                    # the fountain's round bed
    if WINTER_APRON_X[0] <= x <= FORECOURT["x"][1] and abs(y - fy) <= 1.6:
        return True                                                     # the axis: apron, path, zebra, the forecourt's band
    if r <= SQUARE["bed_r"] + 2.2:
        return True                                                     # the ring round the fountain's bed
    if any(-35.0 <= x <= xe and abs(y - gy) <= 2.2 for gy in DRIVES_Y):
        return True                                                     # the drives through the gates
    return _grocery_apron(x, y)


_GROCERY_APRON = []
_N1_DOORS_Y = []


def _n1_square_doors_y():
    """Ensemble y of Novikova 1's doors onto the square (the portal and the stair entrances behind the bays, as the
    flowerbeds in square_mesh keep clear of them)."""
    if not _N1_DOORS_Y:
        f1 = Frame(*FRAMES["Novikova1"][:2], math.radians(FRAMES["Novikova1"][2]))
        _N1_DOORS_Y.extend(f1((bx, 0.0, 0.0))[1] for bx in (-N1_BAYS[2], -4.35, 0.0, 4.35, N1_BAYS[2]))
    return _N1_DOORS_Y


def _grocery_apron(x, y):
    if not _GROCERY_APRON:
        import grocery        # its forecourt (grocery.py "the forecourt"), in its own frame; imported late (it imports plan)
        import gastronom
        f = grocery.frame()
        _GROCERY_APRON.extend([f((u, v, 0.0))[:2] for u, v in ((grocery.X0 - 7.0, grocery.Y0 - 3.4), (gastronom.HALL_DOOR[0] + 2.0, grocery.Y0 - 3.4),
                                                                 (gastronom.HALL_DOOR[0] + 2.0, grocery.Y0), (grocery.X0 - 7.0, grocery.Y0))])
    p = _GROCERY_APRON
    inside = False
    for i in range(len(p)):
        (x0, y0), (x1, y1) = p[i], p[i - 1]
        if (y0 > y) != (y1 > y) and x < x0 + (y - y0) * (x1 - x0) / (y1 - y0):
            inside = not inside
    return inside

# --- the street in front of the square and the lower station's forecourt (round 11: the arrival) -------------
# Seen first from the station's door: before, a band of asphalt lying flat on the lawn with no edge, the axis path
# running on under the station. Now cast-stone kerbs along both sides of the street (dropped where the drives and the
# crossing meet it), a zebra on the square's axis, and across it a raised forecourt of precast concrete slabs with dark
# joints, a cast-stone frame and a cast-stone band leading the eye from the station over the zebra to the fountain, a row of
# cast concrete bollards along the kerb and two benches facing the square. All in the Square part's own slots
# (AC_Stone, AC_Concrete, AC_Asphalt, AC_IronWhite): no new material section, no light.
STREET_X = (80.0, 89.0)          # the street's two edges (ensemble x)
KERB_W, KERB_H = 0.18, 0.15      # cast-stone kerb: width, top over the ground
# the station's street door faces along the line (its axis, the bisector of the ropes in and out): here about 38 deg off
# the ensemble's -x towards +y, so it opens onto the forecourt's +y half, which is the larger (y: from the axis)
FORECOURT = {"x": (89.0 + 0.18, 103.0), "y": (-8.5, 13.0), "top": 0.15, "slab": 1.5, "joint": 0.02, "band": 1.5}


def _kerb_run(m, x0, x1, y0, y1, gaps, step=2.5):
    """Cast-stone kerb stones (2.5 m, 6 mm joints) along y from y0 to y1 between x0..x1; gaps [(ya, yb)] are dropped
    kerbs (a low stone flush with the asphalt plus 3 cm, for the drives, the crossing)."""
    y = y0
    while y < y1 - 0.01:
        yb = min(y1, y + step)
        mid = (y + yb) / 2
        low = any(a <= mid <= b for a, b in gaps)
        box(m, "AC_Stone", x0, x1, y + 0.003, yb - 0.003, 0.0, 0.06 if low else KERB_H, faces="xXyYZ")
        y = yb


def street_edges():
    m = Mesh()
    fx, fy = SQUARE["fountain"]
    xa, xb = STREET_X
    gaps = [(fy - 2.2, fy + 2.2)] + [(gy - 2.4, gy + 2.4) for gy in DRIVES_Y]
    # the square's side: stones laid so a joint falls on each gap's edges, the gaps' own stones dropped
    cuts = sorted([-115.0, 115.0] + [v for g in gaps for v in g])
    for a, b in zip(cuts[:-1], cuts[1:]):
        dropped = any(abs((a + b) / 2 - (g0 + g1) / 2) < 0.01 for g0, g1 in gaps)
        _kerb_run(m, xa - KERB_W, xa, a, b, gaps if dropped else [], step=(b - a) if dropped else 2.5)
    # the station's side: one run (the forecourt behind it stands at the kerb's height, a plain 12 cm step up)
    _kerb_run(m, xb, xb + KERB_W, -115.0, 115.0, [])
    # the zebra on the axis: bars along the street, 0.5 m wide every metre across it, worn paint left to the shader
    for k in range(8):
        x0 = xa + 0.75 + k * 1.0
        _flat(m, "AC_IronWhite", [(x0, fy - 2.0), (x0 + 0.5, fy - 2.0), (x0 + 0.5, fy + 2.0), (x0, fy + 2.0)], 0.036)
    # the street's centre line, dashed, away from the crossing
    cx = (xa + xb) / 2
    y = -113.0
    while y < 113.0:
        if not (fy - 4.0 < y < fy + 4.0 or any(abs(y - gy) < 4.0 for gy in DRIVES_Y)):
            _flat(m, "AC_IronWhite", [(cx - 0.06, y), (cx + 0.06, y), (cx + 0.06, y + 3.0), (cx - 0.06, y + 3.0)], 0.036)
        y += 6.0
    return m


def forecourt():
    """The lower station's forecourt (ensemble frame): from the street's kerb to under the station's podium."""
    m = Mesh()
    fx, fy = SQUARE["fountain"]
    F = FORECOURT
    x0, x1 = F["x"]
    y0, y1 = fy + F["y"][0], fy + F["y"][1]
    top, j = F["top"], F["joint"]
    # the bed: its sides cast stone (a kerb all round where it meets the lawn), its top the dark joints
    box(m, "AC_Stone", x0, x1, y0, y1, 0.0, top - 0.005, faces="XyY")
    _flat(m, "AC_Asphalt", [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], top - 0.005)
    band = F["band"]
    s = F["slab"]
    # cast stone (the kerbs' and the fountain's): a frame round the edge and the band on the axis to the zebra and the fountain
    # the frame's long stones
    for ya, yb in ((y0, y0 + 0.6), (y1 - 0.6, y1)):
        xx = x0
        while xx < x1 - 0.01:
            xe = min(x1, xx + 1.0)
            _flat(m, "AC_Stone", [(xx + j / 2, ya + j / 2), (xe - j / 2, ya + j / 2), (xe - j / 2, yb - j / 2), (xx + j / 2, yb - j / 2)], top)
            xx = xe
    # the axis band: 0.75 m stones across, 1.5 m along
    xx = x0
    while xx < x1 - 0.01:
        xe = min(x1, xx + 0.75)
        for ya, yb in ((fy - band / 2, fy), (fy, fy + band / 2)):
            _flat(m, "AC_Stone", [(xx + j / 2, ya + j / 2), (xe - j / 2, ya + j / 2), (xe - j / 2, yb - j / 2), (xx + j / 2, yb - j / 2)], top)
        xx = xe
    # the precast slabs between, staggered by half a slab every other row
    rnd = random.Random(1106)
    for ya, yb in ((y0 + 0.6, fy - band / 2), (fy + band / 2, y1 - 0.6)):
        row = 0
        xx = x0
        while xx < x1 - 0.01:
            xe = min(x1, xx + s)
            yy = ya - (s / 2 if row % 2 else 0.0)
            while yy < yb - 0.01:
                a, b = max(ya, yy), min(yb, yy + s)
                if b - a > 0.05:
                    dz = rnd.choice((0.0, 0.0, 0.0, -0.002, 0.002))       # the odd slab settled or proud by 2 mm
                    _flat(m, "AC_Concrete", [(xx + j / 2, a + j / 2), (xe - j / 2, a + j / 2), (xe - j / 2, b - j / 2), (xx + j / 2, b - j / 2)], top + dz)
                yy += s
            xx = xe
            row += 1
    # cast concrete bollards along the kerb, either side of the crossing (octagonal, a chamfered cap)
    for by in (fy - 7.0, fy - 5.0, fy - 3.0, fy + 3.0, fy + 5.0, fy + 7.0, fy + 9.0, fy + 11.0):
        _bollard(m, x0 + 0.45, by, top)
    return m


def _bollard(m, x, y, z, r=0.2, h=0.55, n=8):
    ring = lambda rr, zz: [(x + rr * math.cos(2 * math.pi * (k + 0.5) / n), y + rr * math.sin(2 * math.pi * (k + 0.5) / n), zz) for k in range(n)]
    lo, mid, cap = ring(r, z), ring(r, z + h - 0.08), ring(r * 0.62, z + h)
    for a, b in ((lo, mid), (mid, cap)):
        for k in range(n):
            k2 = (k + 1) % n
            m.face("AC_Concrete", [a[k], a[k2], b[k2], b[k]])
    m.face("AC_Concrete", cap)


# --- the square's lamps (round 13: the evening) ----------------------------------------------------------------------
# Before, nothing lit the ensemble's open ground after dusk: the nearest street lamp stood 154 m away, the yard porches'
# globes were dark glass, so the arrival at night was a black forecourt and a black square under the lit windows.
# Now the park lamps of the 1950s (a cast-iron post on a stepped plinth, a collar and a cup, one opal globe) frame the
# crossing on both kerbs, stand at the axis path's middle and round the fountain's ring. Mesh only, in the Square part
# (AC_Iron and AC_LampGlobe: the porches' material, already in the level); no light: at night every AC_LampGlobe of the
# ensemble glows (AcademToggle.cpp, lyud.Academ.GlobeGlow), the porches' too.
LAMP_GLOBE_R = 0.21
SQUARE_LAMPS = []     # square_lamps(): (x, y, z) of each globe's centre (ensemble frame), for the docs and the checks


def _lathe(m, mat, prof, x, y, z, n=12):
    """A smooth solid of revolution about the vertical through (x, y): prof [(r, dz)] from the bottom up, r > 0 except
    at a closed end. Smooth normals across each band (the profile's own corners stay sharp). UVs: metres round and up."""
    ring = [(math.cos(2 * math.pi * k / n), math.sin(2 * math.pi * k / n)) for k in range(n + 1)]
    for (r0, z0), (r1, z1) in zip(prof[:-1], prof[1:]):
        if r0 < 1e-6 and r1 < 1e-6:
            continue
        dr, dz = r1 - r0, z1 - z0
        ln = math.hypot(dr, dz) or 1.0
        nr, nz = dz / ln, -dr / ln                       # the band's outward normal in (r, z)
        s0, s1 = 0.0, ln
        for k in range(n):
            (c0, q0), (c1, q1) = ring[k], ring[k + 1]
            pts = [(x + r0 * c0, y + r0 * q0, z + z0), (x + r0 * c1, y + r0 * q1, z + z0),
                   (x + r1 * c1, y + r1 * q1, z + z1), (x + r1 * c0, y + r1 * q0, z + z1)]
            nrm = [(nr * c0, nr * q0, nz), (nr * c1, nr * q1, nz), (nr * c1, nr * q1, nz), (nr * c0, nr * q0, nz)]
            a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
            uvs = [(a0 * r0, s0), (a1 * r0, s0), (a1 * r1, s1), (a0 * r1, s1)]
            if r0 < 1e-6:                                # a cone's point at the bottom
                pts, nrm, uvs = pts[1:], nrm[1:], uvs[1:]
            elif r1 < 1e-6:                              # at the top
                pts, nrm, uvs = pts[:3], nrm[:3], uvs[:3]
            m.face(mat, pts, uvs=uvs, nrm=nrm)


def _sphere(m, mat, c, r, segs=16, rings=10):
    """A smooth sphere (the opal globe), UVs in metres."""
    def p(i, j):
        th, ph = 2 * math.pi * i / segs, math.pi * j / rings
        d = (math.sin(ph) * math.cos(th), math.sin(ph) * math.sin(th), -math.cos(ph))
        return (c[0] + r * d[0], c[1] + r * d[1], c[2] + r * d[2]), d, (th * r, ph * r)
    for j in range(rings):
        for i in range(segs):
            q = [p(i, j), p(i + 1, j), p(i + 1, j + 1), p(i, j + 1)]
            if j == 0:
                q = [q[0], q[2], q[3]]
            elif j == rings - 1:
                q = [q[0], q[1], q[2]]
            m.face(mat, [a[0] for a in q], uvs=[a[2] for a in q], nrm=[a[1] for a in q])


def _park_lamp(m, x, y, z=0.0):
    """A park lamp of the 1950s: 3.8 m, a stepped cast-iron plinth, a tapering post, a collar, a cup and an opal globe."""
    iron = [(0.0, 0.0), (0.16, 0.0), (0.16, 0.2), (0.13, 0.24), (0.13, 0.36), (0.085, 0.42),      # the plinth
            (0.07, 0.46), (0.05, 3.05),                                                            # the post
            (0.07, 3.08), (0.07, 3.15), (0.045, 3.19),                                             # the collar
            (0.05, 3.24), (0.1, 3.31), (0.095, 3.335), (0.0, 3.335)]                               # the cup
    _lathe(m, "AC_Iron", iron, x, y, z)
    gz = z + 3.335 + LAMP_GLOBE_R - 0.02
    _sphere(m, "AC_LampGlobe", (x, y, gz), LAMP_GLOBE_R)
    _lathe(m, "AC_Iron", [(0.0, -0.005), (0.035, -0.005), (0.035, 0.02), (0.012, 0.05), (0.008, 0.11), (0.0, 0.12)],
           x, y, gz + LAMP_GLOBE_R - 0.01, n=8)                                                    # the finial
    SQUARE_LAMPS.append((x, y, gz))


def square_lamps():
    """The square's park lamps (ensemble frame): a pair either side of the crossing (clear of the zebra) on each kerb, two at the axis path's
    middle and four round the fountain's ring (clear of the benches at 50/90/130 deg and of the hedges)."""
    del SQUARE_LAMPS[:]
    m = Mesh()
    fx, fy = SQUARE["fountain"]
    xe = SQUARE["x_end"]
    for side in (-1, 1):
        _park_lamp(m, xe - 0.75, fy + side * 2.6)                                  # the square's kerb, past the hedges' ends
        _park_lamp(m, FORECOURT["x"][0] + 1.1, fy + side * 2.4, FORECOURT["top"])   # the forecourt, just off the zebra
        _park_lamp(m, (fx + xe) / 2, fy + side * 1.85)                             # the axis path's middle
        for deg in (25, 155):                                                      # the ring, flanking the paths
            t = math.radians(deg)
            r = SQUARE["bed_r"] + 2.45
            _park_lamp(m, fx + r * math.cos(t), fy + side * r * math.sin(t))
    return m


def square_trees():
    """(x, y, species, seed, age) of the square's trees (ensemble frame). The physicists planted
    limes, spruces and birches; Norway maple stands in for the lime (no lime in the plant library)."""
    fx, fy = SQUARE["fountain"]
    out = []
    seed = 47
    for dx, dy, sp, age in ((-6.5, 11.5, "Maple", 55), (-6.5, -11.5, "Maple", 55),
                            (14.0, 21.0, "SilverBirch", 45), (14.0, -21.0, "SilverBirch", 45),
                            (34.0, 24.0, "NorwaySpruce", 60), (34.0, -24.0, "NorwaySpruce", 60),
                            (46.0, 14.0, "Maple", 50), (46.0, -14.0, "Maple", 50)):
        out.append((fx + dx, fy + dy, sp, seed, age))
        seed += 1
    return out


BENCHES = []          # benches(): {"at": seat centre (ensemble frame, seat height), "yaw": facing (deg, from +x), "seats"}


def _bench(m, x, y, face_deg, z=0.0):
    """A park bench of the 1950s (ensemble frame): cast-iron ends, green-painted slats, a slatted back;
    1.8 m long, seat 0.45 m high, facing face_deg."""
    loc = Mesh()
    L, d = 1.8, 0.45
    for ex in (-L / 2 + 0.15, L / 2 - 0.15):
        box(loc, "AC_Iron", ex - 0.03, ex + 0.03, -0.22, -0.16, 0.0, 0.43)          # front leg
        box(loc, "AC_Iron", ex - 0.03, ex + 0.03, 0.16, 0.22, 0.0, 0.85)            # back leg up into the back
        box(loc, "AC_Iron", ex - 0.03, ex + 0.03, -0.24, 0.22, 0.38, 0.43)          # seat rail
        box(loc, "AC_Iron", ex - 0.025, ex + 0.025, -0.2, 0.2, 0.08, 0.12)           # stretcher
    for k in range(4):                                                              # seat slats
        y0 = -d / 2 + k * 0.115
        box(loc, "AC_FrameGreen", -L / 2, L / 2, y0, y0 + 0.09, 0.43, 0.46)
    for k in range(3):                                                              # back slats
        z0 = 0.55 + k * 0.11
        box(loc, "AC_FrameGreen", -L / 2, L / 2, 0.2, 0.23, z0, z0 + 0.08)
    a = math.radians(face_deg) - math.pi / 2          # local -y is the front
    ca, sa = math.cos(a), math.sin(a)
    m.extend(loc.transformed(lambda p: (x + ca * p[0] - sa * p[1], y + sa * p[0] + ca * p[1], z + p[2])))
    BENCHES.append({"at": [x, y, z + 0.45], "yaw": face_deg, "seats": 3})


def benches(houses):
    """Benches round the fountain and by every yard entrance (NPC life thread: somewhere to sit).
    Returns their mesh (ensemble frame); BENCHES lists them for layout.json."""
    del BENCHES[:]
    m = Mesh()
    fx, fy = SQUARE["fountain"]
    r = SQUARE["bed_r"] + 1.7
    for deg in (50, 90, 130, 230, 270, 310):                    # on the ring path, facing the fountain
        t = math.radians(deg)
        _bench(m, fx + r * math.cos(t), fy + r * math.sin(t), deg + 180.0)
    for name, h in houses.items():
        for d in getattr(h, "doors", []):
            if not (d["at"][2] == 0.0 and abs(d["hole"][0] - 1.4) < 0.01):
                continue                                         # the yard doors only (at the ground)
            ox, oy = d["out"]
            ax, ay = -oy, ox                                     # along the wall
            p = h.frame((d["at"][0] + ox * 1.6 + ax * 2.6, d["at"][1] + oy * 1.6 + ay * 2.6, 0.0))
            q = h.frame((d["at"][0] + ox * 2.6 + ax * 2.6, d["at"][1] + oy * 2.6 + ay * 2.6, 0.0))
            _bench(m, p[0], p[1], math.degrees(math.atan2(q[1] - p[1], q[0] - p[0])))
    # two on the station's forecourt, backs to the station, looking over the street at the square and the house
    for side in (-1, 1):
        _bench(m, FORECOURT["x"][0] + 3.4, fy + side * 5.6, 180.0, z=FORECOURT["top"])
    return m


SQUARE_PLANTS = []    # square_mesh(): {"species", "at" (ensemble frame), "yaw" (deg, from +x), "seed", "age"}


def _plant(species, x, y, rnd, yaw=None, age=None):
    SQUARE_PLANTS.append({"species": species, "at": [x, y, 0.0],
                          "yaw": rnd.uniform(0, 360) if yaw is None else yaw,
                          "seed": 300 + len(SQUARE_PLANTS), "age": age if age is not None else rnd.uniform(3.0, 6.0)})


def _hedge_row(species, x0, x1, y0, y1, step=0.8):
    """A row of hedge plants from (x0, y0) to (x1, y1), each turned along the row (privet is clipped
    to a box 0.9 m along its X: planted 0.8 m apart they close into one wall)."""
    rnd = random.Random(int(abs(x0 * 7 + y0 * 13)))
    L = math.hypot(x1 - x0, y1 - y0)
    yaw = math.degrees(math.atan2(y1 - y0, x1 - x0))
    n = max(1, int(round(L / step)))
    for k in range(n):
        t = (k + 0.5) / n
        _plant(species, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, rnd, yaw=yaw + rnd.uniform(-2, 2),
               age=rnd.uniform(5.0, 7.0))


# Two plantings either side of the square's axis: the view from the lower station along the axis to the
# middle house and its fountain stays open (QA: arriving by cable car you must see the ensemble).
SQUARE_GARDEN = [
    {"centre": (48.0, 25.5), "half": (30.0, 13.0), "count": 16,
     "mix": [("Maple", 0.5, 30, 70), ("SilverBirch", 0.25, 25, 55), ("NorwaySpruce", 0.25, 30, 70)]},
    {"centre": (48.0, -22.5), "half": (30.0, 13.0), "count": 16,
     "mix": [("Maple", 0.5, 30, 70), ("SilverBirch", 0.25, 25, 55), ("NorwaySpruce", 0.25, 30, 70)]},
]


def _flat(m, mat, poly, z):
    m.face(mat, [(x, y, z) for x, y in poly])


def ensemble():
    houses = {"Novikova1": novikova1(), "Novikova3": side_house("Novikova3"), "Maksimova8": side_house("Maksimova8")}
    return houses


if __name__ == "__main__":
    hs = ensemble()
    for k, h in hs.items():
        print(k, "tris", h.mesh.tri_count(), "details", len(h.details))
    g, lines, gm = gates(hs)
    for a, b in lines:
        print("gate", [round(v, 1) for v in a], [round(v, 1) for v in b], round(math.dist(a[:2], b[:2]), 1))
