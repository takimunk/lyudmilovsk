"""Pure-Python mesh accumulation for the Academgorodok build (no bpy here, so it can be tested
with plain python3).

A Mesh collects triangles/quads per material slot with metre-scale UVs. Facades are built in a
facade frame (u along the wall, y out of the wall, z up) and mapped into the building frame by a
Frame. bpy turns a Mesh into an object in build_academgorodok.py.
"""
import math


class Mesh:
    def __init__(self):
        self.verts = []          # (x, y, z)
        self.uvs = []            # per face-corner, parallel to the corners in self.faces
        self.faces = []          # (material, [vertex indices], [uv per corner])
        self.nrm = {}            # vertex index -> unit normal, for corners that are shaded smooth (absent: flat face)

    def face(self, mat, pts, uvs=None, nrm=None):
        """pts: 3+ points, counter-clockwise seen from the side the face points to.
        nrm: optional normal per corner (a rounded thing shaded smooth: fruit, cheese); the build writes them as the
        mesh's custom normals. Every face has its own corners, so a face with nrm never changes its neighbours."""
        if uvs is None:
            uvs = auto_uv(pts)
        base = len(self.verts)
        self.verts.extend(pts)
        self.faces.append((mat, list(range(base, base + len(pts))), list(uvs)))
        if nrm is not None:
            for k, n in enumerate(nrm):
                self.nrm[base + k] = n

    def extend(self, other):
        base = len(self.verts)
        self.verts.extend(other.verts)
        for mat, idx, uv in other.faces:
            self.faces.append((mat, [i + base for i in idx], uv))
        for i, n in getattr(other, "nrm", {}).items():
            self.nrm[i + base] = n

    def transformed(self, fn):
        m = Mesh()
        m.verts = [fn(p) for p in self.verts]
        m.faces = [(mat, list(i), list(uv)) for mat, i, uv in self.faces]
        return m

    def tri_count(self):
        return sum(len(i) - 2 for _, i, _ in self.faces)


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def norm(a):
    l = math.sqrt(a[0] ** 2 + a[1] ** 2 + a[2] ** 2) or 1.0
    return (a[0] / l, a[1] / l, a[2] / l)


def auto_uv(pts):
    """Box projection in metres by the face normal (1 UV unit = 1 m)."""
    n = norm(cross(sub(pts[1], pts[0]), sub(pts[2], pts[0])))
    ax = max(range(3), key=lambda i: abs(n[i]))
    if ax == 2:
        return [(p[0], p[1]) for p in pts]
    if ax == 0:
        return [(p[1] * (1 if n[0] > 0 else -1), p[2]) for p in pts]
    return [(p[0] * (-1 if n[1] > 0 else 1), p[2]) for p in pts]


def box(m, mat, x0, x1, y0, y1, z0, z1, faces="all"):
    """Axis-aligned box; faces: 'all' or a string of letters among xXyYzZ to keep (x = -x side)."""
    P = lambda x, y, z: (x, y, z)
    sides = {
        "x": [P(x0, y1, z0), P(x0, y0, z0), P(x0, y0, z1), P(x0, y1, z1)],
        "X": [P(x1, y0, z0), P(x1, y1, z0), P(x1, y1, z1), P(x1, y0, z1)],
        "y": [P(x0, y0, z0), P(x1, y0, z0), P(x1, y0, z1), P(x0, y0, z1)],
        "Y": [P(x1, y1, z0), P(x0, y1, z0), P(x0, y1, z1), P(x1, y1, z1)],
        "z": [P(x0, y1, z0), P(x1, y1, z0), P(x1, y0, z0), P(x0, y0, z0)],
        "Z": [P(x0, y0, z1), P(x1, y0, z1), P(x1, y1, z1), P(x0, y1, z1)],
    }
    for k, pts in sides.items():
        if faces == "all" or k in faces:
            m.face(mat, pts)


def prism(m, mat, poly, z0, z1, top=True, bottom=False, side_mat=None):
    """Vertical prism over a CCW polygon [(x, y)]."""
    n = len(poly)
    for i in range(n):
        (ax, ay), (bx, by) = poly[i], poly[(i + 1) % n]
        m.face(side_mat or mat, [(ax, ay, z0), (bx, by, z0), (bx, by, z1), (ax, ay, z1)])
    if top:
        m.face(mat, [(x, y, z1) for x, y in poly])
    if bottom:
        m.face(mat, [(x, y, z0) for x, y in reversed(poly)])


class Frame:
    """2D placement + yaw (+ optional mirror of the local u axis): local (u, v, z) -> parent (x, y, z)."""

    def __init__(self, ox, oy, yaw, oz=0.0, mirror=False):
        self.ox, self.oy, self.oz, self.yaw, self.mirror = ox, oy, oz, yaw, mirror
        self.c, self.s = math.cos(yaw), math.sin(yaw)

    def __call__(self, p):
        u, v, z = p
        if self.mirror:
            u = -u
        return (self.ox + u * self.c - v * self.s, self.oy + u * self.s + v * self.c, self.oz + z)

    def apply(self, mesh):
        out = mesh.transformed(self)
        if self.mirror:                      # a mirror flips the winding
            out.faces = [(mat, list(reversed(i)), list(reversed(uv))) for mat, i, uv in out.faces]
        return out


class Facade:
    """A straight wall from p0 to p1 (building frame, 2D) whose outside is to the right of p0->p1
    when the footprint is walked counter-clockwise. Local frame: u from 0 at p0 along the wall,
    y out of the wall, z up."""

    def __init__(self, p0, p1):
        self.p0, self.p1 = p0, p1
        dx, dy = p1[0] - p0[0], p1[1] - p0[1]
        self.length = math.hypot(dx, dy)
        self.d = (dx / self.length, dy / self.length)
        self.n = (self.d[1], -self.d[0])                    # outward
        self.yaw = math.atan2(self.d[1], self.d[0])

    def to_building(self, p):
        u, y, z = p
        return (self.p0[0] + self.d[0] * u + self.n[0] * y, self.p0[1] + self.d[1] * u + self.n[1] * y, z)

    def apply(self, mesh):
        """Facade-local meshes are wound as if (u, y, z) were right-handed; seen from outside, u runs
        to the viewer's right, so the frame is a reflection and the winding is flipped here."""
        out = mesh.transformed(self.to_building)
        out.faces = [(mat, list(reversed(i)), list(reversed(uv))) for mat, i, uv in out.faces]
        return out

    def detail_yaw(self):
        """Yaw for a detail object modelled with +y out of the wall (x then runs along -u)."""
        return math.atan2(self.n[1], self.n[0]) - math.pi / 2


def wall_with_holes(m, mat, length, z0, z1, holes, uv_off=0.0):
    """Wall plane y=0 over u 0..length, z z0..z1 with rectangular holes [(u0, u1, h0, h1)].
    Faces point to +y (outside)."""
    us = sorted(set([0.0, length] + [h[0] for h in holes] + [h[1] for h in holes]))
    zs = sorted(set([z0, z1] + [h[2] for h in holes] + [h[3] for h in holes]))
    us = [u for u in us if 0.0 <= u <= length]
    zs = [z for z in zs if z0 <= z <= z1]
    for i in range(len(us) - 1):
        for j in range(len(zs) - 1):
            cu, cz = (us[i] + us[i + 1]) / 2, (zs[j] + zs[j + 1]) / 2
            if any(h[0] < cu < h[1] and h[2] < cz < h[3] for h in holes):
                continue
            a, b, c, d = us[i], us[i + 1], zs[j], zs[j + 1]
            # outward normal +y: counter-clockwise seen from +y means u decreasing to the right
            m.face(mat, [(b, 0, c), (a, 0, c), (a, 0, d), (b, 0, d)],
                   [(uv_off + length - b, c), (uv_off + length - a, c), (uv_off + length - a, d), (uv_off + length - b, d)])


def reveal(m, mat, u0, u1, z0, z1, depth, arch=False, segs=12):
    """Opening liner from the wall plane (y=0) into the wall (y=-depth). arch: the top is a
    semicircle springing at z1 - (u1-u0)/2."""
    D = -depth
    m0 = len(m.faces)
    if not arch:
        m.face(mat, [(u0, 0, z0), (u1, 0, z0), (u1, D, z0), (u0, D, z0)])          # sill (up)
        m.face(mat, [(u1, 0, z1), (u0, 0, z1), (u0, D, z1), (u1, D, z1)])          # head (down)
        m.face(mat, [(u0, 0, z1), (u0, 0, z0), (u0, D, z0), (u0, D, z1)])          # left jamb (+u)
        m.face(mat, [(u1, 0, z0), (u1, 0, z1), (u1, D, z1), (u1, D, z0)])          # right jamb (-u)
        _flip_from(m, m0)
        return
    r = (u1 - u0) / 2
    zs = z1 - r
    cu = (u0 + u1) / 2
    m.face(mat, [(u0, 0, z0), (u1, 0, z0), (u1, D, z0), (u0, D, z0)])
    m.face(mat, [(u0, 0, zs), (u0, 0, z0), (u0, D, z0), (u0, D, zs)])
    m.face(mat, [(u1, 0, z0), (u1, 0, zs), (u1, D, zs), (u1, D, z0)])
    pts = [(cu + r * math.cos(math.pi * k / segs), zs + r * math.sin(math.pi * k / segs)) for k in range(segs + 1)]
    for (a, az), (b, bz) in zip(pts, pts[1:]):
        m.face(mat, [(a, 0, az), (b, 0, bz), (b, D, bz), (a, D, az)])
    _flip_from(m, m0)


def _flip_from(m, start):
    """The liners above are listed the wrong way round (they would face into the wall): flip them."""
    m.faces[start:] = [(mt, list(reversed(i)), list(reversed(uv))) for mt, i, uv in m.faces[start:]]


def arch_spandrels(m, mat, u0, u1, z1, segs=12):
    """Fills the wall between a semicircular arch and the square top of its hole (plane y=0)."""
    r = (u1 - u0) / 2
    zs = z1 - r
    cu = (u0 + u1) / 2
    pts = [(cu + r * math.cos(math.pi * k / segs), zs + r * math.sin(math.pi * k / segs)) for k in range(segs + 1)]
    half = segs // 2
    m0 = len(m.faces)
    right = pts[:half + 1]            # from (u1, zs) up to the crown
    left = pts[half:]                 # from the crown to (u0, zs)
    for (a, az), (b, bz) in zip(right, right[1:]):
        m.face(mat, [(u1, 0, z1), (b, 0, bz), (a, 0, az)])
    for (a, az), (b, bz) in zip(left, left[1:]):
        m.face(mat, [(u0, 0, z1), (b, 0, bz), (a, 0, az)])
    _flip_from(m, m0)


def hip_roof(m, mat, soffit_mat, fascia_mat, x0, x1, y0, y1, z, pitch, over, fascia_h=0.25, gable_x=None):
    """Hipped roof over the rectangle [x0,x1]x[y0,y1] (wall lines) with eaves at z, pitch radians,
    overhang `over`. Returns the ridge height. gable_x: None, or a set of 'x'/'X' ends that get a
    gable (vertical end) instead of a hip."""
    gable_x = gable_x or set()
    X0, X1, Y0, Y1 = x0 - over, x1 + over, y0 - over, y1 + over
    ze = z + fascia_h
    hw = (Y1 - Y0) / 2
    t = math.tan(pitch)
    zr = ze + hw * t
    ym = (Y0 + Y1) / 2
    rx0 = X0 if "x" in gable_x else min(X0 + hw, (X0 + X1) / 2)
    rx1 = X1 if "X" in gable_x else max(X1 - hw, (X0 + X1) / 2)
    m.face(mat, [(X0, Y0, ze), (X1, Y0, ze), (rx1, ym, zr), (rx0, ym, zr)])          # -y slope
    m.face(mat, [(X1, Y1, ze), (X0, Y1, ze), (rx0, ym, zr), (rx1, ym, zr)])          # +y slope
    if "X" in gable_x:
        m.face(fascia_mat, [(X1, Y0, ze), (X1, Y1, ze), (X1, ym, zr)])
    else:
        m.face(mat, [(X1, Y0, ze), (X1, Y1, ze), (rx1, ym, zr)])
    if "x" in gable_x:
        m.face(fascia_mat, [(X0, Y1, ze), (X0, Y0, ze), (X0, ym, zr)])
    else:
        m.face(mat, [(X0, Y1, ze), (X0, Y0, ze), (rx0, ym, zr)])
    # fascia band and the flat soffit under the overhang
    box(m, fascia_mat, X0, X1, Y0, Y1, z, ze, faces="xXyY")
    m.face(soffit_mat, [(X0, Y1, z), (X1, Y1, z), (X1, Y0, z), (X0, Y0, z)])
    return zr


def roof_z(x, y, x0, x1, y0, y1, z, pitch, over, fascia_h=0.25):
    """Height of a hip roof surface (as built by hip_roof) over (x, y); for placing chimneys."""
    X0, X1, Y0, Y1 = x0 - over, x1 + over, y0 - over, y1 + over
    d = min(x - X0, X1 - x, y - Y0, Y1 - y)
    return z + fascia_h + max(0.0, d) * math.tan(pitch)


def triangulate(poly):
    """Ear clipping of a simple 2D polygon [(x, y)] (either winding) -> triangles as index triples,
    counter-clockwise."""
    n = len(poly)
    area = sum(poly[i][0] * poly[(i + 1) % n][1] - poly[(i + 1) % n][0] * poly[i][1] for i in range(n))
    idx = list(range(n)) if area > 0 else list(range(n))[::-1]
    tris = []

    def inside(p, a, b, c):
        def s(p1, p2, p3):
            return (p1[0] - p3[0]) * (p2[1] - p3[1]) - (p2[0] - p3[0]) * (p1[1] - p3[1])
        d1, d2, d3 = s(p, a, b), s(p, b, c), s(p, c, a)
        return not ((d1 < 0 or d2 < 0 or d3 < 0) and (d1 > 0 or d2 > 0 or d3 > 0))

    guard = 0
    while len(idx) > 3 and guard < 10000:
        guard += 1
        for k in range(len(idx)):
            i0, i1, i2 = idx[k - 1], idx[k], idx[(k + 1) % len(idx)]
            a, b, c = poly[i0], poly[i1], poly[i2]
            if (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) <= 1e-12:
                continue                      # reflex
            if any(inside(poly[j], a, b, c) for j in idx if j not in (i0, i1, i2)):
                continue
            tris.append((i0, i1, i2))
            idx.pop(k)
            break
    if len(idx) == 3:
        tris.append(tuple(idx))
    return tris


def extrude_profile(m, mat, side_mat, poly, t0, t1, to3d):
    """A flat shape poly [(u, v)] given in a plane, made solid between depths t0 < t1: faces at t0
    (facing -t) and t1 (facing +t) and the sides. to3d(u, v, t) -> (x, y, z) must be a rotation
    (right-handed: u x v = t)."""
    tris = triangulate(poly)
    for a, b, c in tris:
        pa, pb, pc = poly[a], poly[b], poly[c]
        m.face(mat, [to3d(*pa, t1), to3d(*pb, t1), to3d(*pc, t1)], [pa, pb, pc])
        m.face(mat, [to3d(*pa, t0), to3d(*pc, t0), to3d(*pb, t0)], [pa, pc, pb])
    n = len(poly)
    area = sum(poly[i][0] * poly[(i + 1) % n][1] - poly[(i + 1) % n][0] * poly[i][1] for i in range(n))
    order = list(range(n)) if area > 0 else list(range(n))[::-1]
    for k in range(n):
        p, q = poly[order[k]], poly[order[(k + 1) % n]]
        L = math.hypot(q[0] - p[0], q[1] - p[1])
        m.face(side_mat, [to3d(*p, t0), to3d(*q, t0), to3d(*q, t1), to3d(*p, t1)],
               [(0, t0), (L, t0), (L, t1), (0, t1)])


def coplanar_offsets(polys, gap=0.003, tol=0.002, min_overlap=2e-4, cell=0.5):
    """Dima's rule against z-fighting: of faces lying in one plane (within tol), facing the same way and
    overlapping, the smaller goes over the larger, at least gap metres along their normal over every face
    it overlaps (a mirror off its wardrobe door, a rug's border off its field, a room's ceiling off the
    house's). polys: [[(x, y, z), ...]] counter-clockwise seen from the front. Returns {face: offset}."""
    from collections import defaultdict
    info = []
    buckets = defaultdict(list)
    for fi, pts in enumerate(polys):
        nx = ny = nz = 0.0
        for a, b in zip(pts, pts[1:] + pts[:1]):
            nx += (a[1] - b[1]) * (a[2] + b[2])
            ny += (a[2] - b[2]) * (a[0] + b[0])
            nz += (a[0] - b[0]) * (a[1] + b[1])
        ln = math.sqrt(nx * nx + ny * ny + nz * nz)
        if ln < 1e-9:
            info.append(None)
            continue
        n = (nx / ln, ny / ln, nz / ln)
        d = n[0] * pts[0][0] + n[1] * pts[0][1] + n[2] * pts[0][2]
        info.append((n, d, ln / 2))
        buckets[(round(n[0] * 40), round(n[1] * 40), round(n[2] * 40), round(d / tol))].append(fi)
    out = {}
    done = set()
    for key in sorted(buckets):
        if key in done:
            continue
        # a run of neighbouring plane buckets is one group
        group, k = [], key[3]
        while key[:3] + (k,) in buckets and key[:3] + (k,) not in done:
            group += buckets[key[:3] + (k,)]
            done.add(key[:3] + (k,))
            k += 1
        if len(group) < 2:
            continue
        n = info[group[0]][0]
        a_ = (1.0, 0.0, 0.0) if abs(n[0]) < 0.9 else (0.0, 1.0, 0.0)
        u = norm(cross(n, a_))
        v = cross(n, u)
        poly = {}
        grid = defaultdict(list)
        for fi in group:
            q = [(p[0] * u[0] + p[1] * u[1] + p[2] * u[2], p[0] * v[0] + p[1] * v[1] + p[2] * v[2]) for p in polys[fi]]
            if _area(q) < 0:
                q = q[::-1]
            poly[fi] = q
            xs, ys = [p[0] for p in q], [p[1] for p in q]
            for gx in range(int(math.floor(min(xs) / cell)), int(math.floor(max(xs) / cell)) + 1):
                for gy in range(int(math.floor(min(ys) / cell)), int(math.floor(max(ys) / cell)) + 1):
                    grid[(gx, gy)].append(fi)
        dnew = {}
        # back to front (a finish already set off its wall stays in front), the larger first in one plane
        for fi in sorted(group, key=lambda f: (round(info[f][1] / 1e-4), -info[f][2])):
            near = set()
            q = poly[fi]
            xs, ys = [p[0] for p in q], [p[1] for p in q]
            for gx in range(int(math.floor(min(xs) / cell)), int(math.floor(max(xs) / cell)) + 1):
                for gy in range(int(math.floor(min(ys) / cell)), int(math.floor(max(ys) / cell)) + 1):
                    near.update(grid[(gx, gy)])
            d = info[fi][1]
            want = d
            for fj in near:
                if fj == fi or fj not in dnew:
                    continue
                if info[fj][0][0] * n[0] + info[fj][0][1] * n[1] + info[fj][0][2] * n[2] < 0.999:
                    continue
                if dnew[fj] + gap <= d + 1e-5:
                    continue
                ov = _clip_poly(q, poly[fj])
                if len(ov) >= 3 and abs(_area(ov)) > min_overlap:
                    want = max(want, dnew[fj] + gap)
            dnew[fi] = want
            if want > d + 1e-5:
                out[fi] = want - d
    return out


def separate_coplanar(m, gap=0.003, passes=8):
    """coplanar_offsets on a Mesh (its faces own their vertices, so a face moves alone), repeated while a
    lifted face lands on another. Returns the number of faces moved."""
    total = 0
    for _ in range(passes):
        n = _separate_once(m, gap)
        total += n
        if not n:
            break
    return total


def _separate_once(m, gap):
    off = coplanar_offsets([[m.verts[i] for i in idx] for _, idx, _ in m.faces], gap)
    for fi, o in off.items():
        pts = [m.verts[i] for i in m.faces[fi][1]]
        nx = ny = nz = 0.0
        for a, b in zip(pts, pts[1:] + pts[:1]):
            nx += (a[1] - b[1]) * (a[2] + b[2])
            ny += (a[2] - b[2]) * (a[0] + b[0])
            nz += (a[0] - b[0]) * (a[1] + b[1])
        ln = math.sqrt(nx * nx + ny * ny + nz * nz)
        for i in m.faces[fi][1]:
            p = m.verts[i]
            m.verts[i] = (p[0] + nx / ln * o, p[1] + ny / ln * o, p[2] + nz / ln * o)
    return len(off)


def _area(poly):
    return sum(poly[i - 1][0] * poly[i][1] - poly[i][0] * poly[i - 1][1] for i in range(len(poly))) / 2.0


def _clip_poly(subject, clipper):
    """Sutherland-Hodgman with a convex clipper; both counter-clockwise."""
    out = subject
    for i in range(len(clipper)):
        a, b = clipper[i - 1], clipper[i]
        inp, out = out, []
        if not inp:
            break
        side = lambda p: (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])
        for j in range(len(inp)):
            p, q = inp[j - 1], inp[j]
            sp, sq = side(p), side(q)
            if sq >= -1e-12:
                if sp < -1e-12:
                    t = sp / (sp - sq)
                    out.append((p[0] + t * (q[0] - p[0]), p[1] + t * (q[1] - p[1])))
                out.append(q)
            elif sp >= -1e-12:
                t = sp / (sp - sq)
                out.append((p[0] + t * (q[0] - p[0]), p[1] + t * (q[1] - p[1])))
    return out
