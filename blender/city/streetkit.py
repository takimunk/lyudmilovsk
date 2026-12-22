"""Round, bent and lofted shapes for the town's street furniture (pure Python, no bpy: test with python3).

The door surrounds (buildings/_surrounds.py) were boxes: a bench of three slabs, a grey box for a bin, a green box for
a shrub. These helpers build the real shapes into a geom.Mesh (metre UVs, one material per face) from a placement
function `f(x, y, z) -> world (x, y, z)` (any rotation or mirror: every face is turned to face away from its shape's
own axis, so a mirrored frame cannot turn a part inside out):

    loft(m, mat, f, rings, ...)     closed rings of equal count joined by quads (the base of everything below)
    lathe(m, mat, f, x, y, prof)    a profile [(r, z)] turned round a vertical axis (urns, bases, shades)
    tube(m, mat, f, pts, r)         a round bar along a polyline (frames, hoops, bent arms), mitred at the joints
    bar(m, mat, f, a, b, w, h, rr)  a rounded-rectangle bar between two points (slats)
    blob(m, mat, f, c, radii, seed) a lumpy clipped shrub
UVs: along the surface in metres both ways (u round the ring, v along the shape), so the build's UV lint passes on the
textured slots (concrete, timber).
"""
import math
import random

TAU = 2 * math.pi


def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def _mul(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def _dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _len(a):
    return math.sqrt(_dot(a, a))


def _norm(a):
    l = _len(a) or 1.0
    return (a[0] / l, a[1] / l, a[2] / l)


def _centre(pts):
    n = float(len(pts))
    return (sum(p[0] for p in pts) / n, sum(p[1] for p in pts) / n, sum(p[2] for p in pts) / n)


def _emit(m, mat, pts, uvs, hint):
    """One face, turned so its normal agrees with `hint` (a direction); coincident corners dropped."""
    keep_p, keep_u = [], []
    for p, uv in zip(pts, uvs):
        if keep_p and _len(_sub(p, keep_p[-1])) < 1e-6:
            continue
        keep_p.append(p)
        keep_u.append(uv)
    if len(keep_p) > 3 and _len(_sub(keep_p[0], keep_p[-1])) < 1e-6:
        keep_p.pop()
        keep_u.pop()
    if len(keep_p) < 3:
        return
    n = (0.0, 0.0, 0.0)
    for k in range(1, len(keep_p) - 1):
        n = _add(n, _cross(_sub(keep_p[k], keep_p[0]), _sub(keep_p[k + 1], keep_p[0])))
    if _len(n) < 1e-9:
        return
    if _dot(n, hint) < 0:
        keep_p.reverse()
        keep_u.reverse()
    m.face(mat, keep_p, keep_u)


def _cap_uv(pts):
    """Planar metre UVs for a cap from its own plane."""
    c = _centre(pts)
    n = (0.0, 0.0, 0.0)
    for k in range(1, len(pts) - 1):
        n = _add(n, _cross(_sub(pts[k], pts[0]), _sub(pts[k + 1], pts[0])))
    n = _norm(n)
    ref = (0.0, 0.0, 1.0) if abs(n[2]) < 0.9 else (1.0, 0.0, 0.0)
    u = _norm(_cross(ref, n))
    v = _cross(n, u)
    return [(_dot(_sub(p, c), u), _dot(_sub(p, c), v)) for p in pts]


def loft(m, mat, f, rings, cap0=True, cap1=True, closed=True, axis_hint=None):
    """rings: lists of local points (same count each). Quads between neighbouring rings; caps on the first and last
    ring. Faces look away from the line through the rings' centres (or from axis_hint(i, k) -> outward direction)."""
    W = [[f(*p) for p in r] for r in rings]
    cs = [_centre(r) for r in W]
    n = len(W[0])
    # v: distance along the shape (mean of the corners' steps), u: distance round each ring
    vs = [0.0]
    for i in range(1, len(W)):
        vs.append(vs[-1] + sum(_len(_sub(W[i][k], W[i - 1][k])) for k in range(n)) / n)
    us = []
    for r in W:
        acc = [0.0]
        for k in range(1, n + (1 if closed else 0)):
            acc.append(acc[-1] + _len(_sub(r[k % n], r[k - 1])))
        us.append(acc)
    seg = n if closed else n - 1
    for i in range(len(W) - 1):
        a, b = W[i], W[i + 1]
        ax = _sub(cs[i + 1], cs[i])
        for k in range(seg):
            k1 = (k + 1) % n
            q = [a[k], a[k1], b[k1], b[k]]
            mid = _centre(q)
            if axis_hint is not None:
                hint = axis_hint(i, k, mid)
            else:
                c = _centre([cs[i], cs[i + 1]])
                d = _sub(mid, c)
                if _len(ax) > 1e-6:                       # away from the axis, not along it
                    t = _norm(ax)
                    d = _sub(d, _mul(t, _dot(d, t)))
                hint = d
            um = (us[i][k] + us[i + 1][k]) / 2
            um1 = (us[i][k + 1] + us[i + 1][k + 1]) / 2
            _emit(m, mat, q, [(um, vs[i]), (um1, vs[i]), (um1, vs[i + 1]), (um, vs[i + 1])], hint)
    if closed:
        for idx, other, on in ((0, 1, cap0), (len(W) - 1, len(W) - 2, cap1)):
            r = W[idx]
            if not on or _len(_sub(r[0], r[n // 2])) < 1e-6:
                continue
            _emit(m, mat, list(r), _cap_uv(r), _sub(cs[idx], cs[other]) if len(W) > 1 else (0, 0, 1))


def circle(cx, cy, z, r, segs, a0=0.0):
    return [(cx + r * math.cos(a0 + TAU * k / segs), cy + r * math.sin(a0 + TAU * k / segs), z) for k in range(segs)]


def lathe(m, mat, f, x, y, prof, segs=12, cap0=False, cap1=True, mats=None):
    """prof: [(r, z)] bottom to top. mats: optional per-band material list (len(prof) - 1)."""
    rings = [circle(x, y, z, r, segs) for r, z in prof]
    if mats is None:
        loft(m, mat, f, rings, cap0=cap0, cap1=cap1, axis_hint=_lathe_hint(f, x, y, prof))
        return
    for i in range(len(prof) - 1):
        loft(m, mats[i], f, rings[i:i + 2], cap0=cap0 and i == 0, cap1=cap1 and i == len(prof) - 2,
             axis_hint=_lathe_hint(f, x, y, prof[i:i + 2]))


def _lathe_hint(f, x, y, prof):
    """A lathe's faces look out from its axis; a band that turns inward (r falls going up, like a bowl's inside) faces
    the axis: the profile's own normal (dz, -dr) says which."""
    def hint(i, k, mid):
        (r0, z0), (r1, z1) = prof[i], prof[i + 1]
        dr, dz = r1 - r0, z1 - z0
        axis_pt = f(x, y, (z0 + z1) / 2)
        top = f(x, y, (z0 + z1) / 2 + 1.0)
        up = _norm(_sub(top, axis_pt))
        radial = _sub(mid, axis_pt)
        radial = _norm(_sub(radial, _mul(up, _dot(radial, up))))
        return _add(_mul(radial, dz), _mul(up, -dr))
    return hint


def _frames(pts):
    """Per point of a polyline: (tangent, side, up) with the joints mitred (the bisector of the two pieces)."""
    out = []
    ref = (0.0, 0.0, 1.0)
    for i, p in enumerate(pts):
        if i == 0:
            t = _norm(_sub(pts[1], p))
        elif i == len(pts) - 1:
            t = _norm(_sub(p, pts[i - 1]))
        else:
            t = _norm(_add(_norm(_sub(p, pts[i - 1])), _norm(_sub(pts[i + 1], p))))
        if abs(_dot(t, ref)) > 0.95:
            ref = (1.0, 0.0, 0.0) if abs(t[0]) < 0.9 else (0.0, 1.0, 0.0)
        side = _norm(_cross(t, ref))
        up = _cross(side, t)
        ref = up                                          # keep the twist small along the bar
        scale = 1.0
        if 0 < i < len(pts) - 1:
            a = _norm(_sub(p, pts[i - 1]))
            scale = 1.0 / max(0.35, _dot(a, t))           # the mitre widens the joint so the bar keeps its thickness
        out.append((t, side, up, scale))
    return out


def tube(m, mat, f, pts, r, segs=8, caps=True, r1=None):
    """A round bar through local points pts (r tapers to r1 at the end)."""
    fr = _frames(pts)
    rings = []
    for i, (p, (t, s, u, sc)) in enumerate(zip(pts, fr)):
        rr = r if r1 is None else r + (r1 - r) * i / max(1, len(pts) - 1)
        rings.append([_add(p, _add(_mul(s, rr * sc * math.cos(TAU * k / segs)), _mul(u, rr * math.sin(TAU * k / segs))))
                      for k in range(segs)])
    # faces look away from the polyline itself (a bent bar's axis is not straight)
    WP = [f(*p) for p in pts]

    def hint(i, k, mid):
        a, b = WP[i], WP[i + 1]
        d = _norm(_sub(b, a))
        v = _sub(mid, a)
        return _sub(v, _mul(d, _dot(v, d)))
    loft(m, mat, f, rings, cap0=caps, cap1=caps, axis_hint=hint)


def arc(c, r, a0, a1, n, plane=("x", "z")):
    """Points on a circle in a vertical plane: c centre (local), angles in radians, plane axes ('x'|'y', 'z')."""
    out = []
    for k in range(n + 1):
        a = a0 + (a1 - a0) * k / n
        du, dz = r * math.cos(a), r * math.sin(a)
        if plane[0] == "x":
            out.append((c[0] + du, c[1], c[2] + dz))
        else:
            out.append((c[0], c[1] + du, c[2] + dz))
    return out


def rrect(w, h, rr, n=2):
    """A rounded rectangle w x h (corner radius rr, n steps a corner) as 2D points, CCW."""
    rr = min(rr, w / 2 - 1e-4, h / 2 - 1e-4)
    out = []
    for cx, cy, a0 in ((w / 2 - rr, h / 2 - rr, 0.0), (-w / 2 + rr, h / 2 - rr, math.pi / 2),
                       (-w / 2 + rr, -h / 2 + rr, math.pi), (w / 2 - rr, -h / 2 + rr, 1.5 * math.pi)):
        for k in range(n + 1):
            a = a0 + (math.pi / 2) * k / n
            out.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    return out


def bar(m, mat, f, a, b, w, h, rr=0.008, up=(0.0, 0.0, 1.0), n=1):
    """A rounded-rectangle bar from local a to local b: w across (side), h along `up` as far as the bar allows."""
    t = _norm(_sub(b, a))
    side = _cross(t, up)
    if _len(side) < 1e-6:
        side = _cross(t, (1.0, 0.0, 0.0))
    side = _norm(side)
    u = _cross(side, t)
    prof = rrect(w, h, rr, n)
    rings = [[_add(p, _add(_mul(side, x), _mul(u, y))) for x, y in prof] for p in (a, b)]
    loft(m, mat, f, rings)


def blob(m, mat, f, c, radii, seed=0, rows=6, segs=10, lump=0.12, flat_bottom=True):
    """A clipped shrub or a tuft: a squashed sphere with soft lumps (two octaves), the bottom cut flat."""
    rnd = random.Random(seed)
    ph = [rnd.uniform(0, TAU) for _ in range(6)]

    def bump(th, ph_):
        return 1.0 + lump * (0.6 * math.sin(3 * th + ph[0]) * math.sin(2 * ph_ + ph[1]) +
                             0.4 * math.sin(5 * th + ph[2]) * math.cos(4 * ph_ + ph[3]) +
                             0.25 * math.sin(7 * th + ph[4] + 3 * ph_))
    lo = -0.15 if flat_bottom else -math.pi / 2
    rings = []
    for i in range(rows + 1):
        ph_ = lo + (math.pi / 2 - lo) * i / rows
        ring = []
        for k in range(segs):
            th = TAU * k / segs
            b = bump(th, ph_) if i < rows else 1.0
            ring.append((c[0] + radii[0] * b * math.cos(ph_) * math.cos(th),
                         c[1] + radii[1] * b * math.cos(ph_) * math.sin(th),
                         c[2] + radii[2] * b * math.sin(ph_) - (radii[2] * math.sin(lo) if flat_bottom else 0.0)))
        rings.append(ring)
    centre = f(c[0], c[1], c[2] + radii[2] * 0.2)
    loft(m, mat, f, rings, cap0=flat_bottom, cap1=False, axis_hint=lambda i, k, mid: _sub(mid, centre))


def disc(m, mat, f, x, y, z, r, segs=12, up=True):
    """A flat round disc facing up (or down)."""
    pts = [f(*p) for p in circle(x, y, z, r, segs)]
    a, b = f(x, y, z), f(x, y, z + 1.0)
    d = _sub(b, a)
    _emit(m, mat, pts, _cap_uv(pts), d if up else _mul(d, -1.0))
