"""Builds the outdoor map's placeholder geometry (tools/world_map.py) as one .glb: the concrete-slab
path, the club's entrance and the beach promenade (the cable car is ULyudTransportSubsystem's, docs/transport.md; the trees are AProceduralForest
actors, the ground is the landscape from tools/terrain.py and unreal/scripts/import_terrain.py;
everything here stands on terrain.ground_z). Pure Python (no bpy, no numpy), so the Unreal build can
run it itself and the .glb never needs committing.

  python3 tools/world_mesh.py out.glb [textures_dir]

glTF is Y-up and right-handed; Interchange turns it into Unreal the same way as Blender's export:
map (X, Y, Z) m -> glTF (X, Z, Y) -> Unreal (X, Y, Z) cm. Positions are absolute map metres plus
the Unreal portal offset, so the imported actors sit at the origin.
"""
import array
import json
import math
import os
import random
import shutil
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import city_mesh  # noqa: E402
import terrain as T  # noqa: E402
import world_map as W  # noqa: E402

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))

# Materials: name -> (rgb, roughness, texture file or None, uv metres per tile)
MATERIALS = {
    "World_Grass": ((0.32, 0.42, 0.2), 0.95, "grass.jpg", 3.0),
    "World_Sand": ((0.52, 0.45, 0.33), 0.9, None, 1.0),
    "World_SlabConcrete": ((0.55, 0.54, 0.5), 0.9, "ceiling.jpg", 2.0),
    "World_Roof_Flat": ((0.25, 0.25, 0.26), 0.9, None, 1.0),
    "World_Steel": ((0.35, 0.36, 0.38), 0.5, None, 1.0),
}
MATERIALS.update(city_mesh.MATERIALS)      # the town's concrete, glass and doors


class Prim:
    """Triangles of one material, flat or smooth."""

    def __init__(self):
        self.pos, self.nrm, self.uv, self.idx = array.array("f"), array.array("f"), array.array("f"), array.array("I")

    def vert(self, p, n, uv):
        # map -> glTF axes
        self.pos.extend((p[0], p[2], p[1]))
        self.nrm.extend((n[0], n[2], n[1]))
        self.uv.extend(uv)
        return len(self.pos) // 3 - 1

    def tri(self, a, b, c):
        """Indices a, b, c; flipped if needed so the front faces along the vertex normals."""
        P = self.pos
        ax, ay, az = P[3 * a:3 * a + 3]
        bx, by, bz = P[3 * b:3 * b + 3]
        cx, cy, cz = P[3 * c:3 * c + 3]
        ux, uy, uz = bx - ax, by - ay, bz - az
        vx, vy, vz = cx - ax, cy - ay, cz - az
        nx, ny, nz = uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx
        N = self.nrm
        hx = N[3 * a] + N[3 * b] + N[3 * c]
        hy = N[3 * a + 1] + N[3 * b + 1] + N[3 * c + 1]
        hz = N[3 * a + 2] + N[3 * b + 2] + N[3 * c + 2]
        if nx * hx + ny * hy + nz * hz < 0:
            b, c = c, b
        self.idx.extend((a, b, c))

    def quad(self, ps, n, tile=1.0, anchor=False):
        """Flat quad, corners in order; UVs projected on the quad's plane. anchor: UVs from the plane's own axes in
        world space instead of from the first corner, so the quads a face is cut into (round openings) carry one
        continuous texture."""
        u_ax = [ps[1][i] - ps[0][i] for i in range(3)]
        lu = math.sqrt(sum(v * v for v in u_ax)) or 1.0
        u_ax = [v / lu for v in u_ax]
        v_ax = [n[1] * u_ax[2] - n[2] * u_ax[1], n[2] * u_ax[0] - n[0] * u_ax[2], n[0] * u_ax[1] - n[1] * u_ax[0]]
        ids = []
        o = (0.0, 0.0, 0.0) if anchor else ps[0]
        if anchor and abs(n[2]) > 0.999:          # level faces: plain map X/Y, the same on every neighbouring piece
            u_ax, v_ax = [1.0, 0.0, 0.0], [0.0, 1.0 if n[2] > 0 else -1.0, 0.0]
        for p in ps:
            d = [p[i] - o[i] for i in range(3)]
            ids.append(self.vert(p, n, (sum(d[i] * u_ax[i] for i in range(3)) / tile,
                                        sum(d[i] * v_ax[i] for i in range(3)) / tile)))
        self.tri(ids[0], ids[1], ids[2])
        self.tri(ids[0], ids[2], ids[3])

    def poly(self, ps, n, tile=1.0):
        """Flat convex polygon (fan)."""
        ids = [self.vert(p, n, (p[0] / tile, p[1] / tile + p[2] / tile)) for p in ps]
        for i in range(1, len(ids) - 1):
            self.tri(ids[0], ids[i], ids[i + 1])


class Mesh:
    def __init__(self, name):
        self.name = name
        self.prims = {}

    def p(self, mat):
        return self.prims.setdefault(mat, Prim())


def _norm(v):
    l = math.sqrt(sum(c * c for c in v)) or 1.0
    return tuple(c / l for c in v)


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def box(prim, c, size, yaw=0.0, tile=1.0, top=True, bottom=False):
    """Box centred at c (x, y, z bottom) of size (w, d, h), turned by yaw around Z."""
    w, d, h = size
    ca, sa = math.cos(yaw), math.sin(yaw)

    def P(u, v, z):
        return (c[0] + u * ca - v * sa, c[1] + u * sa + v * ca, c[2] + z)

    corners = [(-w / 2, -d / 2), (w / 2, -d / 2), (w / 2, d / 2), (-w / 2, d / 2)]
    for i in range(4):
        u0, v0 = corners[i]
        u1, v1 = corners[(i + 1) % 4]
        ps = [P(u0, v0, 0), P(u1, v1, 0), P(u1, v1, h), P(u0, v0, h)]
        e = (ps[1][0] - ps[0][0], ps[1][1] - ps[0][1], 0.0)
        n = _norm((e[1], -e[0], 0.0))
        mid = ((ps[0][0] + ps[1][0]) / 2 - c[0], (ps[0][1] + ps[1][1]) / 2 - c[1])
        if n[0] * mid[0] + n[1] * mid[1] < 0:
            n = (-n[0], -n[1], 0.0)
        prim.quad(ps, n, tile)
    if top:
        prim.quad([P(u, v, h) for u, v in corners], (0, 0, 1), tile)
    if bottom:
        prim.quad([P(u, v, 0) for u, v in corners], (0, 0, -1), tile)


def path(mesh):
    """Soviet concrete slabs, 2 x 3 m, laid along the path a little crooked."""
    rnd = random.Random(3)
    pts = W.path_points(0.5)
    s = 0.0
    seg = []
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        seg.append((x0, y0, x1, y1, math.hypot(x1 - x0, y1 - y0)))
    total = sum(sg[4] for sg in seg)
    pr = mesh.p("World_SlabConcrete")
    while s + 3.0 <= total:
        c = s + 1.5
        acc = 0.0
        for x0, y0, x1, y1, l in seg:
            if acc + l >= c:
                t = (c - acc) / l
                x, y = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
                yaw = math.atan2(y1 - y0, x1 - x0) - math.pi / 2
                break
            acc += l
        z = min(T.ground_z(x + dx, y + dy) for dx in (-1, 0, 1) for dy in (-1.5, 0, 1.5))
        box(pr, (x, y, z - 0.12), (2.0, 2.95, 0.2 + rnd.uniform(0, 0.04)), yaw + rnd.uniform(-0.03, 0.03), tile=2.0)
        s += 3.05


def promenade(mesh):
    """Concrete promenade along the beach in front of the town."""
    pr = mesh.p("World_SlabConcrete")
    y = W.PROMENADE_Y[0]
    while y < W.PROMENADE_Y[1]:
        x = W.shore_x(y + 5) - W.BEACH_W + 5.0
        z = T.ground_z(x, y + 5)
        box(pr, (x, y + 5, z - 0.6), (8.0, 10.2, 1.0), math.atan2(W.shore_x(y + 10) - W.shore_x(y), 10.0) * -1,
            tile=2.0)
        y += 10.0


# the club's doorway in the portal (blender/scripts/build_scene01_corridor.py build_outside: the blast door's frame
# opening dx0..dx1 x dh widened by 0.25 m each side for the leaf's swing; recomputed there from the character standard)
PORTAL_OPEN = (W.DOOR_X - 1.20, W.DOOR_X + 1.21, 2.53)   # x0, x1, top
PORTAL_TOP = 6.0                                          # the portal wall's top (the mound's crest over the door)


def _uv_quad(prim, ps, n, uvs):
    """A flat quad with given UVs (continuous texture across neighbouring quads)."""
    ids = [prim.vert(p, n, uv) for p, uv in zip(ps, uvs)]
    prim.tri(ids[0], ids[1], ids[2])
    prim.tri(ids[0], ids[2], ids[3])


def beam(prim, a, b, w, h, tile=1.0):
    """A square bar w x h from point a to point b (its h side kept as vertical as the bar allows)."""
    d = _norm(tuple(b[i] - a[i] for i in range(3)))
    side = _norm(_cross(d, (0.0, 0.0, 1.0))) if abs(d[2]) < 0.99 else (1.0, 0.0, 0.0)
    up = _cross(side, d)
    L = math.sqrt(sum((b[i] - a[i]) ** 2 for i in range(3)))
    corners = [(-w / 2, -h / 2), (w / 2, -h / 2), (w / 2, h / 2), (-w / 2, h / 2)]
    P = lambda o, cu, cv: tuple(o[i] + side[i] * cu + up[i] * cv for i in range(3))
    for k in range(4):
        (u0, v0), (u1, v1) = corners[k], corners[(k + 1) % 4]
        n = _norm(tuple(side[i] * (u0 + u1) + up[i] * (v0 + v1) for i in range(3)))
        _uv_quad(prim, [P(a, u0, v0), P(a, u1, v1), P(b, u1, v1), P(b, u0, v0)], n,
                 [(0, 0), (w / tile, 0), (w / tile, L / tile), (0, L / tile)])
    for o, sg in ((a, -1), (b, 1)):
        q = [P(o, cu, cv) for cu, cv in corners]
        _uv_quad(prim, q if sg > 0 else q[::-1], tuple(sg * c for c in d), [(0, 0), (w / tile, 0), (w / tile, h / tile), (0, h / tile)])


def _wing_wall(conc, steel, side, tile=2.0):
    """One wing wall in one cast piece: straight along the forecourt's splayed edge, its top falling with the earth it
    holds in a smooth line (no steps), its foot below the ground on both faces, a coping on top and weep holes low on
    the forecourt face. UVs in metres along the wall and up (one continuous texture, no stretching)."""
    n = 18
    L = W.FORECOURT_LEN + 0.6                       # a little past the forecourt's mouth, into the earth's slope
    t = 0.45
    ang = math.atan(W.WING_SPLAY)
    dx, dy = side * math.sin(ang), math.cos(ang)    # along the wall, out from the portal
    nx, ny = side * math.cos(ang), -math.sin(ang)   # across it, away from the forecourt
    seg = L / math.cos(ang)                         # the wall's own length
    x0 = side * (W.forecourt_half(0.0) + t / 2)
    st, tops, bots = [], [], []
    for i in range(n + 1):
        s = seg * i / n
        cx, cy = x0 + dx * s, dy * s
        st.append((s, cx, cy))
        tops.append(max(W.mound(cx + nx * 0.6, min(cy, W.FORECOURT_LEN)) + 0.25, 0.6))
        g = min(T.ground_z(cx + nx * (t / 2 + 0.3), cy + ny * (t / 2 + 0.3)), T.ground_z(cx - nx * (t / 2 + 0.3), cy - ny * (t / 2 + 0.3)), 0.0)
        bots.append(g - 0.45)
    # the top as one smooth line: never rising toward the mouth, softened, then eased down to 0.6 m at the mouth
    for i in range(1, n + 1):
        tops[i] = min(tops[i], tops[i - 1])
    tops = [tops[0]] + [(tops[i - 1] + 2 * tops[i] + tops[min(i + 1, n)]) / 4 for i in range(1, n + 1)]
    for i in range(n + 1):
        k = max(0.0, (st[i][0] - (seg - 1.6)) / 1.6)
        tops[i] = max(0.6, tops[i] + (0.6 - tops[i]) * k * k)
    for face, off in ((-1, -t / 2), (1, t / 2)):     # -1: the forecourt's face, 1: the earth's
        nrm = (nx * face, ny * face, 0.0)
        for i in range(n):
            (s0, ax, ay), (s1, bx, by) = st[i], st[i + 1]
            ps = [(ax + nx * off, ay + ny * off, bots[i]), (bx + nx * off, by + ny * off, bots[i + 1]),
                  (bx + nx * off, by + ny * off, tops[i + 1]), (ax + nx * off, ay + ny * off, tops[i])]
            uvs = [(s0 / tile, bots[i] / tile), (s1 / tile, bots[i + 1] / tile), (s1 / tile, tops[i + 1] / tile), (s0 / tile, tops[i] / tile)]
            _uv_quad(conc, ps, nrm, uvs)
    # the end at the mouth (the portal end is against the portal wall)
    s, cx, cy = st[-1]
    ps = [(cx - nx * t / 2, cy - ny * t / 2, bots[-1]), (cx + nx * t / 2, cy + ny * t / 2, bots[-1]),
          (cx + nx * t / 2, cy + ny * t / 2, tops[-1]), (cx - nx * t / 2, cy - ny * t / 2, tops[-1])]
    _uv_quad(conc, ps, (dx, dy, 0.0), [(0, bots[-1] / tile), (t / tile, bots[-1] / tile), (t / tile, tops[-1] / tile), (0, tops[-1] / tile)])
    # the coping: 0.6 wide, 0.12 thick, over the wall's line, its ends square
    cw, ch = 0.30, 0.12
    for i in range(n):
        (s0, ax, ay), (s1, bx, by) = st[i], st[i + 1]
        za, zb = tops[i], tops[i + 1]
        top = [(ax - nx * cw, ay - ny * cw, za + ch), (bx - nx * cw, by - ny * cw, zb + ch),
               (bx + nx * cw, by + ny * cw, zb + ch), (ax + nx * cw, ay + ny * cw, za + ch)]
        e = (bx - ax, by - ay, zb - za)
        nt = _norm(_cross(e, (nx, ny, 0.0)))
        if nt[2] < 0:
            nt = tuple(-c for c in nt)
        _uv_quad(conc, top, nt, [(s0 / tile, -cw / tile), (s1 / tile, -cw / tile), (s1 / tile, cw / tile), (s0 / tile, cw / tile)])
        for face in (-1, 1):
            o = cw * face
            ps = [(ax + nx * o, ay + ny * o, za - 0.02), (bx + nx * o, by + ny * o, zb - 0.02),
                  (bx + nx * o, by + ny * o, zb + ch), (ax + nx * o, ay + ny * o, za + ch)]
            _uv_quad(conc, ps, (nx * face, ny * face, 0.0), [(s0 / tile, 0), (s1 / tile, 0), (s1 / tile, ch / tile), (s0 / tile, ch / tile)])
            # its underside between the wall's face and the coping's edge
            ui = t / 2 * face
            ps = [(ax + nx * ui, ay + ny * ui, za - 0.02), (bx + nx * ui, by + ny * ui, zb - 0.02),
                  (bx + nx * o, by + ny * o, zb - 0.02), (ax + nx * o, ay + ny * o, za - 0.02)]
            _uv_quad(conc, ps, (0.0, 0.0, -1.0), [(s0 / tile, 0), (s1 / tile, 0), (s1 / tile, 0.08 / tile), (s0 / tile, 0.08 / tile)])
    s, cx, cy = st[-1]
    z = tops[-1]
    ps = [(cx - nx * cw, cy - ny * cw, z - 0.02), (cx + nx * cw, cy + ny * cw, z - 0.02),
          (cx + nx * cw, cy + ny * cw, z + ch), (cx - nx * cw, cy - ny * cw, z + ch)]
    _uv_quad(conc, ps, (dx, dy, 0.0), [(0, 0), (2 * cw / tile, 0), (2 * cw / tile, ch / tile), (0, ch / tile)])
    # weep holes: dark pipe ends flush in the forecourt's face every 1.6 m, 0.25 m over the floor
    s = 0.9
    while s < seg - 0.6:
        cx, cy = x0 + dx * s, dy * s
        fx, fy = cx - nx * (t / 2 + 0.004), cy - ny * (t / 2 + 0.004)
        r = 0.045
        ps = [(fx - dx * r, fy - dy * r, 0.25 - r), (fx + dx * r, fy + dy * r, 0.25 - r),
              (fx + dx * r, fy + dy * r, 0.25 + r), (fx - dx * r, fy - dy * r, 0.25 + r)]
        _uv_quad(steel, ps, (-nx, -ny, 0.0), [(0, 0), (1, 0), (1, 1), (0, 1)])
        s += 1.6


def portal(mesh):
    """Makes the club's entrance read as a bunker door in the hillside (the scene's concrete portal wall stays as it
    is; everything here stands on or in front of its face, y >= 0): two cast wing walls holding the mound, their tops
    falling with the earth under a coping; a coping along the portal's top; a projecting frame round the doorway; a
    cantilevered canopy with a deep fascia, hung on two steel ties; the cast lifts' joint lines across the face; a
    kerb along each side of the apron."""
    conc = mesh.p("World_SlabConcrete")
    steel = mesh.p("World_Steel")
    for side in (-1, 1):
        _wing_wall(conc, steel, side)
    hw = W.forecourt_half(0.0)
    # the portal's coping, a little proud of the face, from wing wall to wing wall
    box(conc, (0.0, -0.12, PORTAL_TOP - 0.06), (2 * hw + 0.9, 0.5, 0.2), 0.0, tile=2.0, bottom=True)
    # the doorway's frame: jambs and a head 0.32 wide, 0.14 proud
    x0, x1, top = PORTAL_OPEN
    fw, fd = 0.32, 0.14
    for xc in (x0 - fw / 2, x1 + fw / 2):
        box(conc, (xc, fd / 2, -0.05), (fw, fd, top + 0.05), 0.0, tile=2.0, top=False)     # the head sits on them
    box(conc, ((x0 + x1) / 2, fd / 2, top), (x1 - x0 + 2 * fw, fd, fw), 0.0, tile=2.0, bottom=True)
    # the lifts' joints: thin proud lines across the face at the pour heights, broken by the doorway's frame
    for z in (1.2, 3.6, 4.8):
        spans = [(-hw, hw)] if z > top + fw else [(-hw, x0 - fw), (x1 + fw, hw)]
        for a, b in spans:
            box(conc, ((a + b) / 2, 0.012, z - 0.02), (b - a, 0.024, 0.04), 0.0, tile=2.0, bottom=True)
    # the canopy: a slab cantilevered 1.9 m over the frame's head, a 0.34 m fascia round its free edges, a drip
    # groove's lip under the front, and two steel ties from its front corners up into the wall
    cx, cw_, cd, cz = W.DOOR_X, 3.9, 1.9, top + fw + 0.12
    # (no two faces share a plane: the slab stops inside the fascia, which would flicker)
    box(conc, (cx, (cd - 0.12) / 2, cz), (cw_ - 0.24, cd - 0.12, 0.16), 0.0, tile=2.0, bottom=True)
    box(conc, (cx, cd - 0.06, cz - 0.18), (cw_, 0.12, 0.42), 0.0, tile=2.0, bottom=True)
    for sx in (-1, 1):
        box(conc, (cx + sx * (cw_ / 2 - 0.06), (cd - 0.12) / 2, cz - 0.18), (0.12, cd - 0.12, 0.42), 0.0, tile=2.0, bottom=True)
    box(conc, (cx, cd - 0.15, cz - 0.24), (cw_ - 0.24, 0.04, 0.06), 0.0, tile=2.0, bottom=True)
    for sx in (-1, 1):
        a = (cx + sx * (cw_ / 2 - 0.35), cd - 0.25, cz + 0.2)
        b = (cx + sx * (cw_ / 2 - 0.35), 0.0, cz + 1.55)
        beam(steel, a, b, 0.05, 0.05)
        box(steel, (b[0], 0.03, b[2] - 0.12), (0.18, 0.06, 0.24), 0.0)       # the anchor plate in the wall
        box(steel, (a[0], a[1], cz + 0.16), (0.14, 0.14, 0.04), 0.0)         # the plate on the slab
    # kerbs along the apron's sides
    for side in (-1, 1):
        box(conc, (W.DOOR_X + side * 3.15, 1.55, -0.2), (0.25, 3.1, 0.32), 0.0, tile=2.0)


# --- glb writer --------------------------------------------------------------------------------

def write_glb(out, meshes, tex_dir):
    out_dir = os.path.dirname(os.path.abspath(out))
    gl = {"asset": {"version": "2.0", "generator": "lyudmilovsk world_mesh.py"}, "scene": 0,
          "scenes": [{"nodes": []}], "nodes": [], "meshes": [], "materials": [], "accessors": [],
          "bufferViews": [], "buffers": [], "images": [], "textures": [], "samplers": [{"wrapS": 10497, "wrapT": 10497}]}
    blob_ = bytearray()
    mat_ids = {}

    def material(name):
        if name in mat_ids:
            return mat_ids[name]
        rgb, rough, tex, _ = MATERIALS[name]
        m = {"name": name, "pbrMetallicRoughness": {"baseColorFactor": list(rgb) + [1.0], "metallicFactor": 0.0,
                                                    "roughnessFactor": rough}}
        src = None
        if tex and "/" in tex:                      # repo-relative (the town's textures)
            src = os.path.join(REPO, tex)
        elif tex and tex_dir:
            src = os.path.join(tex_dir, tex)
        if src and os.path.exists(src):
            uri = os.path.basename(src)
            shutil.copy(src, os.path.join(out_dir, uri))
            gl["images"].append({"uri": uri})
            gl["textures"].append({"source": len(gl["images"]) - 1, "sampler": 0})
            m["pbrMetallicRoughness"]["baseColorTexture"] = {"index": len(gl["textures"]) - 1}
            # the town's materials keep their tint over the photo (light and dark concrete from one texture); the older
            # world materials stay as they were (white factor)
            k = [min(1.0, c / 0.6) for c in rgb] if name.startswith("City_") else [1, 1, 1]
            m["pbrMetallicRoughness"]["baseColorFactor"] = k + [1]
        alpha = city_mesh.ALPHA.get(name)
        if alpha is not None:                       # glass one sees through (the promenade units' shop windows)
            m["pbrMetallicRoughness"]["baseColorFactor"][3] = alpha
            m["alphaMode"] = "BLEND"
        gl["materials"].append(m)
        mat_ids[name] = len(gl["materials"]) - 1
        return mat_ids[name]

    def view(data, target):
        while len(blob_) % 4:
            blob_.append(0)
        off = len(blob_)
        blob_.extend(data)
        gl["bufferViews"].append({"buffer": 0, "byteOffset": off, "byteLength": len(data), "target": target})
        return len(gl["bufferViews"]) - 1

    def accessor(arr, comp, typ, n, target, minmax=False):
        a = {"bufferView": view(arr.tobytes(), target), "componentType": comp, "count": n, "type": typ}
        if minmax:
            k = 3
            a["min"] = [min(arr[i::k]) for i in range(k)]
            a["max"] = [max(arr[i::k]) for i in range(k)]
        gl["accessors"].append(a)
        return len(gl["accessors"]) - 1

    tris = 0
    for mesh in meshes:
        prims = []
        for mname, p in mesh.prims.items():
            if not p.idx:
                continue
            n = len(p.pos) // 3
            prims.append({"attributes": {"POSITION": accessor(p.pos, 5126, "VEC3", n, 34962, True),
                                         "NORMAL": accessor(p.nrm, 5126, "VEC3", n, 34962),
                                         "TEXCOORD_0": accessor(p.uv, 5126, "VEC2", n, 34962)},
                          "indices": accessor(p.idx, 5125, "SCALAR", len(p.idx), 34963),
                          "material": material(mname)})
            tris += len(p.idx) // 3
        gl["meshes"].append({"name": mesh.name, "primitives": prims})
        gl["nodes"].append({"name": mesh.name, "mesh": len(gl["meshes"]) - 1})
        gl["scenes"][0]["nodes"].append(len(gl["nodes"]) - 1)
    for k in ("images", "textures"):
        if not gl[k]:
            del gl[k]
    gl["buffers"].append({"byteLength": len(blob_)})
    js = json.dumps(gl, separators=(",", ":")).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    while len(blob_) % 4:
        blob_.append(0)
    with open(out, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob_)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A) + js)
        f.write(struct.pack("<II", len(blob_), 0x004E4942) + bytes(blob_))
    return tris


def build(out, tex_dir=None):
    meshes = []
    # the cable car is the transport thread's: ULyudTransportSubsystem builds it at play from Content/Transport
    # the town (tools/city_mesh.py) replaced the old promenade strip: its seawall, terrace walls, stairs and pier
    for name, fn in (("World_Portal", portal), ("World_Path", path)):
        m = Mesh(name)
        fn(m)
        meshes.append(m)
    meshes.extend(city_mesh.build_chunked(Mesh))
    return write_glb(out, meshes, tex_dir)


if __name__ == "__main__":
    import time
    t0 = time.time()
    n = build(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)
    print("%s: %d triangles, %.1f s" % (sys.argv[1], n, time.time() - t0))
