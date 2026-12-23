"""Roof clutter for the town's flat roofs (pure Python, no bpy): what a flythrough sees from above. Soviet flat roofs
are never bare: brick vent stacks with a concrete cap, aluminium mushroom vents, a steel hatch on its kerb, and the
TV masts with their crossbars. build_city.py calls dress_roofs(B, key) after a type's build(B); a module sets
ROOF_CLUTTER = False to keep its roofs bare (or a variant does, through VARIANTS).

Where: on B.m's faces of CT_Roof / CT_Gravel that look straight up and have at least 6 m2, 0.8 m in from their
edges, where nothing of the building (shell, detail or dressing) stands over the spot up to 4 m (a canopy, a parapet, a
pergola, a tank, a higher wing), and clear of the life sim's spots, the hero's things, lamps, roof doors and
skylights. Everything goes into B.detail (no collision; the hero can't climb onto most roofs and walks through a
vent where he can). Seeded by the type (and variant) and the face, so a rebuild puts every vent where it was.
Cost: about 30..90 triangles an item, 1 item per ~35 m2 of open roof, at most 14 a roof and 40 a building.
"""
import math
import random

from geom import auto_uv, box

ROOF_SLOTS = ("CT_Roof", "CT_Gravel")
EDGE = 0.8            # metres in from the roof's edge
KEEP_CLEAR = 2.0      # from spots, things, lamps, entrances, roof windows
OVER = 4.0            # nothing of the building may stand this high over a spot
MAX_ITEMS = 40        # a building's whole roofscape (the serpentine's 3500 m2 of roof would take 125)


def _area(poly):
    return 0.5 * sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1]
                     for i in range(len(poly)))


def _inside(p, poly):
    x, y = p
    c = False
    n = len(poly)
    for i in range(n):
        (ax, ay), (bx, by) = poly[i], poly[(i + 1) % n]
        if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / ((by - ay) or 1e-12) + ax:
            c = not c
    return c


def _edge_dist(p, poly):
    best = 1e9
    n = len(poly)
    for i in range(n):
        (ax, ay), (bx, by) = poly[i], poly[(i + 1) % n]
        dx, dy = bx - ax, by - ay
        L = dx * dx + dy * dy
        t = 0.0 if L < 1e-12 else max(0.0, min(1.0, ((p[0] - ax) * dx + (p[1] - ay) * dy) / L))
        best = min(best, math.hypot(p[0] - ax - t * dx, p[1] - ay - t * dy))
    return best


def _normal_z(pts):
    nx = ny = nz = 0.0
    for i in range(len(pts)):
        a, b = pts[i], pts[(i + 1) % len(pts)]
        nx += (a[1] - b[1]) * (a[2] + b[2])
        ny += (a[2] - b[2]) * (a[0] + b[0])
        nz += (a[0] - b[0]) * (a[1] + b[1])
    l = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
    return nz / l


def _boxes(mesh):
    out = []
    for _, idx, _ in mesh.faces:
        pts = [mesh.verts[i] for i in idx]
        xs, ys, zs = [p[0] for p in pts], [p[1] for p in pts], [p[2] for p in pts]
        out.append((min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)))
    return out


# ------------------------------------------------------------------------------------------------ items
def _cyl(m, mat, cx, cy, z0, z1, r, segs=8, top=True):
    ring = [(cx + r * math.cos(2 * math.pi * k / segs), cy + r * math.sin(2 * math.pi * k / segs)) for k in range(segs)]
    for k in range(segs):
        (ax, ay), (bx, by) = ring[k], ring[(k + 1) % segs]
        m.face(mat, [(ax, ay, z0), (bx, by, z0), (bx, by, z1), (ax, ay, z1)])
    if top:
        m.face(mat, [(x, y, z1) for x, y in ring])


def _cone(m, mat, cx, cy, z0, z1, r, segs=8):
    ring = [(cx + r * math.cos(2 * math.pi * k / segs), cy + r * math.sin(2 * math.pi * k / segs)) for k in range(segs)]
    for k in range(segs):
        (ax, ay), (bx, by) = ring[k], ring[(k + 1) % segs]
        m.face(mat, [(ax, ay, z0), (bx, by, z0), (cx, cy, z1)])
    m.face(mat, [(x, y, z0) for x, y in reversed(ring)])          # the underside of the hood


def _rot_box(m, mat, cx, cy, hx, hy, z0, z1, yaw, faces="xXyYZ"):
    """A box of half sizes hx, hy turned by yaw (radians) about its centre."""
    c, s = math.cos(yaw), math.sin(yaw)
    tmp = type(m)()
    box(tmp, mat, -hx, hx, -hy, hy, z0, z1, faces=faces)
    base = len(m.verts)
    m.verts.extend((cx + x * c - y * s, cy + x * s + y * c, z) for x, y, z in tmp.verts)
    for mt, idx, _ in tmp.faces:
        pts = [m.verts[base + i] for i in idx]
        m.faces.append((mt, [base + i for i in idx], auto_uv(pts)))


def vent_stack(m, rnd, x, y, z, yaw):
    w, d, h = rnd.uniform(0.32, 0.5), rnd.uniform(0.32, 0.7), rnd.uniform(0.55, 1.1)
    mat = rnd.choice(("CT_Brick", "CT_Brick", "CT_ConcreteDark", "CT_PlasterGrey"))
    _rot_box(m, mat, x, y, w / 2, d / 2, z, z + h, yaw)
    _rot_box(m, "CT_Concrete", x, y, w / 2 + 0.06, d / 2 + 0.06, z + h + 0.12, z + h + 0.2, yaw, faces="xXyYzZ")
    for sx in (-1, 1):                         # the cap's two little legs leave a slot for the air
        _rot_box(m, "CT_Concrete", x + sx * (w / 2 - 0.05) * math.cos(yaw), y + sx * (w / 2 - 0.05) * math.sin(yaw),
                 0.04, d / 2 - 0.02, z + h, z + h + 0.12, yaw, faces="xXyY")


def mushroom(m, rnd, x, y, z, yaw):
    r, h = rnd.uniform(0.11, 0.2), rnd.uniform(0.45, 0.8)
    _cyl(m, "CT_Aluminium", x, y, z, z + h, r, top=False)
    _cone(m, "CT_Aluminium", x, y, z + h + 0.05, z + h + 0.05 + r * 1.1, r * 2.0)
    _cyl(m, "CT_Steel", x, y, z + h, z + h + 0.05, r * 0.5, segs=6, top=False)


def hatch(m, rnd, x, y, z, yaw):
    _rot_box(m, "CT_ConcreteDark", x, y, 0.55, 0.55, z, z + 0.3, yaw)
    _rot_box(m, "CT_Steel", x, y, 0.5, 0.5, z + 0.3, z + 0.36, yaw)


def antenna(m, rnd, x, y, z, yaw):
    h = rnd.uniform(2.4, 3.6)
    _rot_box(m, "CT_Steel", x, y, 0.15, 0.15, z, z + 0.08, yaw)       # its foot plate
    _rot_box(m, "CT_Steel", x, y, 0.025, 0.025, z + 0.08, z + h, yaw)
    bars = rnd.choice((2, 3, 3, 4))
    for k in range(bars):
        zb = z + h - 0.12 - k * rnd.uniform(0.32, 0.42)
        L = 0.75 - 0.08 * k + rnd.uniform(-0.05, 0.05)
        _rot_box(m, "CT_Steel", x, y, L, 0.012, zb, zb + 0.024, yaw, faces="xXyYzZ")
        for t in (-0.8, -0.4, 0.0, 0.4, 0.8):          # the dipoles across the boom
            px, py = x + t * L * math.cos(yaw), y + t * L * math.sin(yaw)
            _rot_box(m, "CT_Steel", px, py, 0.008, 0.16 - 0.03 * abs(t), zb + 0.024, zb + 0.036, yaw)


ITEMS = ((vent_stack, 5), (mushroom, 4), (hatch, 1))
FOOT = {vent_stack: 0.6, mushroom: 0.45, hatch: 0.8, antenna: 0.9}      # clear radius round an item


def dress_roofs(B, key):
    """Adds roof clutter to B.detail; returns the number of items."""
    seed = sum(ord(ch) * (i + 1) for i, ch in enumerate(key))
    occ = _boxes(B.m) + _boxes(B.detail)
    for d in getattr(B, "dresses", []):             # swappable dressing sets (a roof garden, a summer pergola)
        occ += _boxes(d["mesh"])
    avoid = [tuple(s["pos"]) for s in B.spots] + [tuple(t["pos"]) for t in B.things] + \
            [tuple(l["pos"]) for l in B.lamps] + [tuple(e["pos"]) for e in B.entrances] + \
            [tuple(w["centre"]) for w in B.windows if abs(w["normal"][2]) > 0.5]
    placed = []
    n_items = 0
    roofs = []
    for fi, (mat, idx, _) in enumerate(B.m.faces):
        if mat not in ROOF_SLOTS:
            continue
        pts = [B.m.verts[i] for i in idx]
        if _normal_z(pts) < 0.97:
            continue
        z = sum(p[2] for p in pts) / len(pts)
        if z < 2.5:                                     # a terrace at street level is not a roof
            continue
        poly = [(p[0], p[1]) for p in pts]
        area = abs(_area(poly))
        if area >= 6.0:
            roofs.append((fi, z, poly, area))
    # the building's budget shared over its roofs by area (a long slab gets vents all along, not all on its first face)
    want_n = [max(1, min(14, int(a / 35))) for _, _, _, a in roofs]
    scale = min(1.0, MAX_ITEMS / float(sum(want_n) or 1))
    for (fi, z, poly, area), wn in zip(roofs, want_n):
        if n_items >= MAX_ITEMS:
            break
        rnd = random.Random(seed * 7919 + fi)
        xs, ys = [p[0] for p in poly], [p[1] for p in poly]
        want = [antenna] * (min(3, 1 + int(area // 250)) if area >= 60 else 0)
        pool = [f for f, w in ITEMS for _ in range(w)]
        k = wn * scale
        k = int(k) + (1 if rnd.random() < k - int(k) else 0)
        if scale < 1.0:
            want = want[:1] if rnd.random() < scale * 2 else []
        want += [rnd.choice(pool) for _ in range(k)]
        yaw0 = math.atan2(poly[1][1] - poly[0][1], poly[1][0] - poly[0][0])     # square to the roof's first edge
        for fn in want:
            if n_items >= MAX_ITEMS:
                break
            for _ in range(24):
                p = (rnd.uniform(min(xs), max(xs)), rnd.uniform(min(ys), max(ys)))
                r = FOOT[fn]
                if not _inside(p, poly) or _edge_dist(p, poly) < EDGE + r:
                    continue
                if any(math.hypot(p[0] - q[0], p[1] - q[1]) < r + qr + 0.4 for q, qr in placed):
                    continue
                if any(math.hypot(p[0] - a[0], p[1] - a[1]) < KEEP_CLEAR and -1.0 < a[2] - z < 3.5 for a in avoid):
                    continue
                if any(b[0] - r < p[0] < b[1] + r and b[2] - r < p[1] < b[3] + r and b[5] > z + 0.05 and b[4] < z + OVER
                       for b in occ):
                    continue
                fn(B.detail, rnd, p[0], p[1], z, yaw0 + (rnd.choice((0.0, math.pi / 2)) if fn is not antenna else rnd.uniform(0, math.pi)))
                placed.append((p, r))
                n_items += 1
                break
    return n_items
