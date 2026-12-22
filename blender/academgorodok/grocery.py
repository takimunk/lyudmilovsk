"""The Academgorodok's grocery: «Гастроном № 7» moved out of Novikova 1 (whose ground floor is the library now) into a
one-storey pavilion of its own on the yard side, west of Novikova 1, by the drive from the south gate. Pure Python (no bpy).

The hall inside is gastronom.py's 1950s Gastronom as it was (counter-vitrinas, the cases on the back wall, the cashier's
booth, the scales, the pendants), unchanged: the pavilion is built round it in the same house frame (x along the
pavilion, north +; y across it, the street front at y = -7.25 outside / -6.75 inside, the back wall inside at y = 1.5;
ground floor z = 0.7), so its shell has the openings gastronom.py expects in its front wall: the entrance (x = 0), the
hall door (x = 4.35) and three shop windows. Ochre plaster, white trim and the plinth like the houses, a hipped grey
steel roof, an enamel sign over the entrance; both doors are real doors (ALyudDoor via layout.json), shut.

The shop sells over the counter while its assistant is at work (Content/PeopleData/counters.json, people_map.py's
"gastronom" place): bread, kefir and the bird feeds (docs/bird_taming.md "Feeds and the feeder").

  python3 grocery.py        prints the pavilion's frame, size and triangles
"""
import math

from common import PLINTH_H
import geom
from geom import Facade, Frame
import gastronom as G
import plan

# the pavilion's house frame in the ensemble: parallel to Novikova 1 (93 deg), its street front looking east into the
# yard about 31 m behind Novikova 1, its south end 4 m north of the drive from the south gate (plan.square_mesh)
FRAME = (-45.2, -30.0, 93.0)
X0, X1 = -2.95, 18.5           # outer faces: the vestibule's south wall + 0.5, the hall's north wall + 0.5
Y0, Y1 = G.YO, G.HALL[3] + 0.5  # the front (-7.25) and the back (2.0)
EAVES = 4.9                    # wall top over the ground (the hall's ceiling 4.2, a slab and an attic band)
PITCH = math.radians(20.0)
OVER = 0.55
SIGN = (0.0, 3.95, 1.6, 1.125)  # the enamel sign over the entrance: centre x, centre z, width, height
STEPS = 2


def footprint():
    """(centre x, centre y) in the ensemble, yaw deg, length, depth: for tools/animal_map.py ACADEM_HOUSES."""
    f = frame()
    c = f(((X0 + X1) / 2, (Y0 + Y1) / 2, 0.0))
    return (round(c[0], 2), round(c[1], 2)), FRAME[2], round(X1 - X0, 2), round(Y1 - Y0, 2)


def frame():
    return Frame(FRAME[0], FRAME[1], math.radians(FRAME[2]))


def _sign_quad(m, name, cx, cy, cz, w, h, n, off=0.006):
    """A picture quad (material AC_Sign_<name>: tools/make_academ_signs.py, AcademToggle.cpp) facing n."""
    nx, ny = n
    tx, ty = -ny, nx                    # along the face, to the viewer's right
    c = (cx + nx * off, cy + ny * off)
    pts = [(c[0] - tx * w / 2, c[1] - ty * w / 2, cz - h / 2), (c[0] + tx * w / 2, c[1] + ty * w / 2, cz - h / 2),
           (c[0] + tx * w / 2, c[1] + ty * w / 2, cz + h / 2), (c[0] - tx * w / 2, c[1] - ty * w / 2, cz + h / 2)]
    m.face("AC_Sign_" + name, pts, [(0, 0), (1, 0), (1, 1), (0, 1)])


ARCH_W = 0.22          # the architrave's band, 4 cm proud, with a 5 cm bead 7 cm proud round its outside


def _architrave(m, u0, u1, z0, z1, ears=True, key=False, low=False):
    """An eared architrave round the opening u0..u1 x z0..z1 (facade frame: y out of the wall); low: a head band of
    0.14 and no bead over it."""
    W, B = ARCH_W, 0.05
    if low:
        geom.box(m, "AC_Trim", u0 - W, u0, 0.0, 0.04, z0, z1)
        geom.box(m, "AC_Trim", u1, u1 + W, 0.0, 0.04, z0, z1)
        geom.box(m, "AC_Trim", u0 - W - B, u1 + W + B, 0.0, 0.04, z1, z1 + 0.14)
        for a, b in ((u0 - W - B, u0 - W), (u1 + W, u1 + W + B)):
            geom.box(m, "AC_Trim", a, b, 0.0, 0.07, z0, z1)
        return
    geom.box(m, "AC_Trim", u0 - W, u0, 0.0, 0.04, z0, z1)
    geom.box(m, "AC_Trim", u1, u1 + W, 0.0, 0.04, z0, z1)
    geom.box(m, "AC_Trim", u0 - W, u1 + W, 0.0, 0.04, z1, z1 + W)
    # the bead: up the jambs, round the ears, across the head
    e = 0.12 if ears else 0.0
    ez = z1 + W - 0.3 if ears else z1 + W
    for a, b in ((u0 - W - B, u0 - W), (u1 + W, u1 + W + B)):
        geom.box(m, "AC_Trim", a, b, 0.0, 0.07, z0, ez)
    if ears:
        for a, b in ((u0 - W - B - e, u0 - W), (u1 + W, u1 + W + B + e)):
            geom.box(m, "AC_Trim", a, b, 0.0, 0.07, ez - B, ez)                          # the ear's foot
        for a, b in ((u0 - W - B - e, u0 - W - e), (u1 + W + e, u1 + W + B + e)):
            geom.box(m, "AC_Trim", a, b, 0.0, 0.07, ez, z1 + W + B)                       # the ear's side
        geom.box(m, "AC_Trim", u0 - W - e, u0 - W, 0.0, 0.04, ez, z1 + W)               # the ear's field
        geom.box(m, "AC_Trim", u1 + W, u1 + W + e, 0.0, 0.04, ez, z1 + W)
    geom.box(m, "AC_Trim", u0 - W - B - e, u1 + W + B + e, 0.0, 0.07, z1 + W, z1 + W + B)
    if key:                                                                             # a keystone over the head
        uc = (u0 + u1) / 2
        geom.box(m, "AC_Trim", uc - 0.11, uc + 0.11, 0.0, 0.1, z1 - 0.06, z1 + W + B + 0.08)


def _sill(m, u0, u1, z0):
    """A white sill block under a window and its sheet-zinc drip."""
    geom.box(m, "AC_Trim", u0 - ARCH_W - 0.1, u1 + ARCH_W + 0.1, 0.0, 0.1, z0 - 0.16, z0 - 0.02)
    geom.box(m, "AC_Zinc", u0 - 0.04, u1 + 0.04, 0.0, 0.12, z0 - 0.02, z0)


def _hood(m, u0, u1, z):
    """A cornice hood on two consoles over a door, its top at z + 0.36."""
    a, b = u0 - ARCH_W - 0.2, u1 + ARCH_W + 0.2
    geom.box(m, "AC_Trim", a, b, 0.0, 0.26, z + 0.08, z + 0.2)
    geom.box(m, "AC_Trim", a - 0.04, b + 0.04, 0.0, 0.32, z + 0.2, z + 0.3)
    geom.box(m, "AC_Zinc", a - 0.06, b + 0.06, 0.0, 0.34, z + 0.3, z + 0.33)
    for c in (a + 0.12, b - 0.12):
        geom.box(m, "AC_Trim", c - 0.07, c + 0.07, 0.0, 0.22, z - 0.3, z + 0.08)          # the console
        geom.box(m, "AC_Trim", c - 0.07, c + 0.07, 0.0, 0.1, z - 0.5, z - 0.3)            # its tail


def _lesenes(m, length):
    """White lesenes at both ends of a facade, from the plinth to the cornice band."""
    for a, b in ((0.0, 0.45), (length - 0.45, length)):
        geom.box(m, "AC_Trim", a, b, 0.0, 0.04, PLINTH_H - 0.05, EAVES - 0.35)


def build():
    h = plan.House("Gastronom", frame())
    h.interiors = False
    # --- the street front (east, into the yard): walked from south to north at y = Y0 --------------------
    fac = Facade((X0, Y0), (X1, Y0))
    cu = lambda x: x - X0
    ops = []
    for cx, sill, w, ht in (G.ENTRANCE, G.HALL_DOOR):
        ops.append(plan.Opening(cu(cx), sill, w, ht, kind="door", unit="double", room=False, surround=None))
    for cx, sill, w, ht in G.SHOP_WINDOWS:
        ops.append(plan.Opening(cu(cx), sill, w, ht, unit="shop", surround=None, room=False))

    def front_details(m):
        # eared architraves round the openings as on the houses' ground floors (refs: academ_photo_shop), sills
        # under the shop windows, a hood on consoles over the hall door, lesenes at the corners, the cornice band
        for o in ops:
            u0, u1, z0, z1 = o.rect
            entrance = o.kind == "door" and abs(o.uc - cu(G.ENTRANCE[0])) < 0.01
            # the entrance's head stays low: the enamel sign hangs right over it
            _architrave(m, u0, u1, max(z0, PLINTH_H), z1, ears=not entrance, key=o.kind != "door", low=entrance)
            if o.kind != "door":
                _sill(m, u0, u1, z0)
        hu0, hu1, _, hz1 = [o for o in ops if o.kind == "door"][1].rect
        _hood(m, hu0, hu1, hz1 + ARCH_W)
        _lesenes(m, X1 - X0)
        geom.box(m, "AC_Trim", -0.1, X1 - X0 + 0.1, 0.0, 0.12, EAVES - 0.35, EAVES - 0.1)
        # the sign's white enamel plate on its iron frame (the picture is a quad in front of it)
        sx, sz, sw, sh = SIGN
        geom.box(m, "AC_IronWhite", cu(sx) - sw / 2 - 0.03, cu(sx) + sw / 2 + 0.03, 0.0, 0.03, sz - sh / 2 - 0.03, sz + sh / 2 + 0.03)
    plan.build_facade(h, fac, EAVES, ops, extra=front_details)
    for o in ops:
        if o.kind == "door":
            h.detail(fac, "steps", o.uc, 0.0, 0.0, w=o.w + 0.6, n=STEPS, rise=o.z0 / STEPS, tread=0.35)
    # --- the plain ends and the back ---------------------------------------------------------------------
    def band(length, blind):
        def extra(m):
            geom.box(m, "AC_Trim", -0.1, length + 0.1, 0.0, 0.12, EAVES - 0.35, EAVES - 0.1)
            _lesenes(m, length)
            # blind windows on the ends (the hall's and the vestibule's walls have no room for real ones): an eared
            # architrave round a shallow plastered panel, a sill, in the rhythm of the shop windows
            for uc in blind:
                w, z0, z1 = G.SHOP_WINDOWS[0][2] * 0.75, G.SHOP_WINDOWS[0][1], G.SHOP_WINDOWS[0][1] + G.SHOP_WINDOWS[0][3]
                geom.box(m, "AC_Wall", uc - w / 2, uc + w / 2, 0.0, 0.015, z0, z1)
                _architrave(m, uc - w / 2, uc + w / 2, z0, z1, ears=True, key=True)
                _sill(m, uc - w / 2, uc + w / 2, z0)
        return extra
    for p0, p1 in (((X1, Y0), (X1, Y1)), ((X1, Y1), (X0, Y1)), ((X0, Y1), (X0, Y0))):
        f = Facade(p0, p1)
        ends = p0[0] == p1[0]
        L = f.length
        plan.build_facade(h, f, EAVES, [], extra=band(L, (L * 0.3, L * 0.7) if ends else ()))
    # --- the roof, and a lid over the unbuilt space behind the vestibule (seen from nowhere, closes the box) --
    geom.hip_roof(h.mesh, "AC_Roof", "AC_Timber", "AC_Trim", X0, X1, Y0, Y1, EAVES, PITCH, OVER)
    h.mesh.face("AC_Trim", [(X0, Y1, EAVES), (X1, Y1, EAVES), (X1, Y0, EAVES), (X0, Y0, EAVES)])
    # --- the forecourt: asphalt in front of both doors and a strip south to the drive -------------------------
    ap = [(X0 - 7.0, Y0 - 3.4), (G.HALL_DOOR[0] + 2.0, Y0 - 3.4), (G.HALL_DOOR[0] + 2.0, Y0 - 0.02), (X0 - 7.0, Y0 - 0.02)]
    h.mesh.face("AC_Asphalt", [(x, y, 0.025) for x, y in ap])
    # --- the outside sign: «ГАСТРОНОМ» on white enamel over the entrance -----------------------------------
    sx, sz, sw, sh = SIGN
    _sign_quad(h.mesh, "grocery", sx, Y0 - 0.03, sz, sw, sh, (0.0, -1.0))
    # --- inside: the Gastronom's hall as gastronom.py builds it, its boards printed per language ------------
    h.inside.extend(G.build())
    for (key, lx, ly, lz, lw, lh), nrm in zip(G.LABELS, G.LABEL_NORMALS):
        if key.startswith("sign.gastronom."):
            _sign_quad(h.inside, "gastronom_" + key.split(".")[-1], lx, ly, lz, lw, lh, (nrm[0], nrm[1]))
    h.lights = list(G.LIGHTS)
    h.plants = []
    return h


if __name__ == "__main__":
    hh = build()
    print("frame", FRAME, "footprint", footprint())
    print("shell tris", hh.mesh.tri_count(), "inside tris", hh.inside.tri_count(), "details", len(hh.details),
          "doors", len(getattr(hh, "doors", [])), "lights", len(hh.lights))
    for d in hh.doors:
        print("door", [round(v, 2) for v in hh.frame(d["at"])], d["hole"], "open" if d["open"] else "shut")
