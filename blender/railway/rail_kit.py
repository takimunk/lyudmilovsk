"""The sea railway's kit (docs/railway.md): clean game meshes made here from primitives, no generated models (the
project's rule for things you walk into: a real wall thickness, boolean-cut openings, own collision).

  /Applications/Blender.app/Contents/MacOS/Blender -b -P blender/railway/rail_kit.py [-- --preview out_dir]

  -> design/railway/game/rail_kit.glb            every piece, one mesh object each (SM_RL_*)
  -> unreal/Lyudmilovsk/Content/Railway/kit.json  sockets the game reads: seats, doors, lamps, the pantograph's head

The car: a two-car local of a Showa-era Japanese line, 16 m cars, cream over deep green with an orange belt, a flat
cab front with two round headlamps low, red tail lamps over them and a lit destination box under the roof; two
doorways a side (clear 1.20 x 2.15 m, the character standard's 1.08 x 2.10 at least), long moquette benches along the
walls, ceiling fans, a luggage rack, fluorescent lamps. Frame: Blender metres, X along the car (+X its cab end), Y left,
Z up from the rail head (the game puts it on the rails). UE gets (x, -y, z) * 100.

Other pieces: the level crossing's post (crossbuck, two red lamps, the bell), its barrier (box and striped arm), the
halt's shelter and nameboard, the catenary mast, a sleeper, a gangway bellows, a bogie, the pantograph, and the island
(its ground sampled from tools/railway.py's island_height, the same function the line and the people read).
"""
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
OUT_GLB = os.path.join(REPO, "design", "railway", "game", "rail_kit.glb")
OUT_JSON = os.path.join(REPO, "unreal", "Lyudmilovsk", "Content", "Railway", "kit.json")
sys.path.insert(0, os.path.join(REPO, "tools"))

# --- the car's measures (metres) --------------------------------------------------------------------------------
L = 16.0              # body length
HALF_W = 1.40         # body half width at the sill
SILL_Z = 1.00         # bottom of the body side over the rail head
FLOOR_Z = 1.15        # floor top (ULyudRailwaySubsystem::FloorOverRail)
EAVE_Z = 3.40
ROOF_Z = 3.95
SKIN = 0.06           # wall thickness
DOOR_X = (-4.55, 4.55)
DOOR_W = 1.20         # clear
DOOR_TOP = FLOOR_Z + 2.15
WIN_Z = (2.02, 2.92)
WINDOWS = [-3.2, -1.95, -0.65, 0.65, 1.95, 3.2, -6.35, 6.35]   # centres along X, each 1.05 wide
WIN_W = 1.05
SEAT_TOP = FLOOR_Z + 0.42
END_WIN_Y, END_WIN_W, END_WIN_Z = 0.92, 0.50, (2.05, 2.78)      # the two small windows in the gangway end
SEAT_D = 0.52

PALETTE = {
    # name: (base colour sRGB 0..1, roughness, metallic, emission strength)
    "RL_cream": ((0.93, 0.88, 0.74), 0.45, 0.0, 0.0),
    "RL_green": ((0.11, 0.31, 0.22), 0.4, 0.0, 0.0),
    "RL_orange": ((0.90, 0.45, 0.12), 0.4, 0.0, 0.0),
    "RL_roof": ((0.36, 0.37, 0.38), 0.7, 0.0, 0.0),
    "RL_under": ((0.10, 0.10, 0.11), 0.8, 0.0, 0.0),
    "RL_black": ((0.03, 0.03, 0.03), 0.6, 0.0, 0.0),
    "RL_chrome": ((0.80, 0.80, 0.82), 0.25, 1.0, 0.0),
    "RL_wall_in": ((0.74, 0.80, 0.72), 0.6, 0.0, 0.0),
    "RL_ceiling": ((0.92, 0.91, 0.86), 0.7, 0.0, 0.0),
    "RL_floor": ((0.36, 0.23, 0.14), 0.7, 0.0, 0.0),
    "RL_seat": ((0.42, 0.07, 0.10), 0.95, 0.0, 0.0),
    "RL_glass": ((0.55, 0.65, 0.66), 0.05, 0.0, 0.0),
    "RL_lamp": ((1.00, 0.80, 0.52), 0.5, 0.0, 4.0),
    "RL_head": ((1.00, 0.96, 0.86), 0.3, 0.0, 6.0),
    "RL_tail": ((1.00, 0.08, 0.04), 0.3, 0.0, 3.0),
    "RL_sign": ((0.96, 0.95, 0.88), 0.5, 0.0, 2.0),
    "RL_yellow": ((0.95, 0.75, 0.05), 0.5, 0.0, 0.0),
    "RL_red": ((0.72, 0.06, 0.04), 0.35, 0.0, 0.0),
    "RL_xlamp": ((0.30, 0.02, 0.02), 0.2, 0.0, 0.0),
    "RL_xglow": ((1.00, 0.05, 0.02), 0.3, 0.0, 8.0),
    "RL_wood": ((0.45, 0.30, 0.18), 0.8, 0.0, 0.0),
    "RL_wood_dark": ((0.22, 0.14, 0.09), 0.85, 0.0, 0.0),
    "RL_tin": ((0.55, 0.20, 0.13), 0.6, 0.2, 0.0),
    "RL_white": ((0.94, 0.94, 0.92), 0.5, 0.0, 0.0),
    "RL_concrete": ((0.62, 0.61, 0.58), 0.9, 0.0, 0.0),
    "RL_steel": ((0.45, 0.46, 0.47), 0.5, 0.8, 0.0),
    "RL_insulator": ((0.55, 0.30, 0.20), 0.2, 0.0, 0.0),
    "RL_sand": ((0.78, 0.70, 0.52), 0.9, 0.0, 0.0),
    "RL_wetsand": ((0.50, 0.44, 0.33), 0.5, 0.0, 0.0),
    "RL_grass": ((0.33, 0.40, 0.18), 0.9, 0.0, 0.0),
    "RL_rock": ((0.42, 0.40, 0.37), 0.85, 0.0, 0.0),
    # the inside's textured surfaces (tools/railway_textures.py grid_b; the game: M_TR_Surface "tx_<name>", metre UVs)
    "tx_moquette": ((0.45, 0.07, 0.10), 0.95, 0.0, 0.0),
    "tx_decora": ((0.66, 0.82, 0.72), 0.4, 0.0, 0.0),
    "tx_floorwood": ((0.40, 0.25, 0.14), 0.6, 0.0, 0.0),
    "tx_grille": ((0.78, 0.76, 0.70), 0.6, 0.0, 0.0),
    "tx_ceiling": ((0.92, 0.91, 0.86), 0.7, 0.0, 0.0),
    "tx_blind": ((0.86, 0.78, 0.60), 0.9, 0.0, 0.0),
    "tx_varnish": ((0.55, 0.30, 0.15), 0.3, 0.0, 0.0),
    "tx_studs": ((0.25, 0.25, 0.25), 0.7, 0.0, 0.0),
    # all the printed matter in one atlas (tools/train_ads.py; the game: the player's language's atlas)
    "ad_atlas": ((1.0, 1.0, 1.0), 0.55, 0.0, 0.0),
}
TEX_DIR = os.path.join(REPO, "design", "railway", "textures")
ATLAS_JSON = os.path.join(REPO, "design", "railway", "ads", "atlas.json")
ATLAS_IMG = os.path.join(REPO, "textures", "localized", "en", "train_atlas.jpg")
with open(ATLAS_JSON) as _f:
    _atlas = json.load(_f)
ATLAS_SIZE = _atlas["size"][0]
PRINTS = _atlas["prints"]


def srgb_to_lin(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def material(name):
    m = bpy.data.materials.get(name)
    if m:
        return m
    col, rough, metal, emit = PALETTE[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes.get("Principled BSDF")
    lin = [srgb_to_lin(c) for c in col]
    b.inputs["Base Color"].default_value = (*lin, 1.0)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if emit > 0:
        b.inputs["Emission Color"].default_value = (*lin, 1.0)
        b.inputs["Emission Strength"].default_value = emit
    img = None
    if name.startswith("tx_"):
        img = os.path.join(TEX_DIR, "T_RL_%s_C.png" % name[3:])
    elif name == "ad_atlas":
        img = ATLAS_IMG
    if img and os.path.exists(img):
        nt = m.node_tree
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(img, check_existing=True)
        if name.startswith("tx_"):
            with open(os.path.join(TEX_DIR, "textures.json")) as f:
                tile = json.load(f)["textures"][name[3:]]["tile_m"]
            mp = nt.nodes.new("ShaderNodeMapping")
            mp.inputs["Scale"].default_value = (1 / tile, 1 / tile, 1)
            co = nt.nodes.new("ShaderNodeTexCoord")
            nt.links.new(co.outputs["UV"], mp.inputs["Vector"])
            nt.links.new(mp.outputs["Vector"], t.inputs["Vector"])
        nt.links.new(t.outputs["Color"], b.inputs["Base Color"])
    if name == "RL_glass":
        b.inputs["Alpha"].default_value = 0.35
        m.blend_method = "BLEND" if hasattr(m, "blend_method") else None
    return m


# --- a small mesh builder: faces per material into one bmesh ------------------------------------------------------
def metre_uv(pts):
    """Planar UVs in metres, projected along the face's main axis (the game's textures tile by the metre)."""
    n = Vector((0, 0, 0))
    for i in range(len(pts)):
        a, b = pts[i], pts[(i + 1) % len(pts)]
        n += Vector(((a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y)))
    ax = max(range(3), key=lambda k: abs(n[k]))
    if ax == 2:
        return [(p.x, p.y) for p in pts]
    if ax == 1:
        return [(p.x, p.z) for p in pts]
    return [(p.y, p.z) for p in pts]


def metre_uvs(o):
    """The same for a finished object (the body after its booleans)."""
    me = o.data
    uv = me.uv_layers.new(name="UVMap") if not me.uv_layers else me.uv_layers[0]
    for p in me.polygons:
        pts = [me.vertices[me.loops[i].vertex_index].co.copy() for i in p.loop_indices]
        for i, t in zip(p.loop_indices, metre_uv(pts)):
            uv.data[i].uv = t


class Builder:
    def __init__(self):
        self.bm = bmesh.new()
        self.uv = self.bm.loops.layers.uv.new("UVMap")
        self.mats = []

    def mi(self, mat):
        if mat not in self.mats:
            self.mats.append(mat)
        return self.mats.index(mat)

    def face(self, pts, mat, uv=None):
        vs = [self.bm.verts.new(Vector(p)) for p in pts]
        f = self.bm.faces.new(vs)
        f.material_index = self.mi(mat)
        for lp, t in zip(f.loops, uv or metre_uv([v.co for v in vs])):
            lp[self.uv].uv = t
        return f

    def card(self, rect, c, r, u, w, h, d, edge="RL_chrome", back=None):
        """A print: a thin closed box (w x h, d deep) whose front (facing r x u) shows the atlas rectangle rect
        (pixels from the top left); back: another print on the back face (a hanging poster), else edge material."""
        c, r, u = Vector(c), Vector(r).normalized(), Vector(u).normalized()
        n = r.cross(u)
        def P(i, j, k):
            return c + r * (i * w / 2) + u * (j * h / 2) + n * (k * d / 2)
        def uvq(rc):
            S = ATLAS_SIZE
            u0, u1 = rc[0] / S, rc[2] / S
            vb, vt = 1 - rc[3] / S, 1 - rc[1] / S
            return [(u0, vb), (u1, vb), (u1, vt), (u0, vt)]
        self.face([P(-1, -1, 1), P(1, -1, 1), P(1, 1, 1), P(-1, 1, 1)], "ad_atlas", uvq(rect))
        if back:
            # seen from behind its right is -r: the same corners, the picture mirrored back
            self.face([P(1, -1, -1), P(-1, -1, -1), P(-1, 1, -1), P(1, 1, -1)], "ad_atlas", uvq(back))
        else:
            self.face([P(1, -1, -1), P(-1, -1, -1), P(-1, 1, -1), P(1, 1, -1)], edge)
        self.face([P(-1, -1, -1), P(1, -1, -1), P(1, -1, 1), P(-1, -1, 1)], edge)
        self.face([P(1, 1, -1), P(-1, 1, -1), P(-1, 1, 1), P(1, 1, 1)], edge)
        self.face([P(-1, 1, -1), P(-1, -1, -1), P(-1, -1, 1), P(-1, 1, 1)], edge)
        self.face([P(1, -1, -1), P(1, 1, -1), P(1, 1, 1), P(1, -1, 1)], edge)

    def box(self, mat, c, s, rot_z=0.0, mats=None):
        """Box at centre c, full size s; mats: optional dict face->mat ('top','bottom','x+','x-','y+','y-')."""
        cx, cy, cz = c
        hx, hy, hz = s[0] / 2, s[1] / 2, s[2] / 2
        R = Matrix.Rotation(rot_z, 3, "Z")
        def P(x, y, z):
            v = R @ Vector((x, y, z))
            return (cx + v.x, cy + v.y, cz + v.z)
        mats = mats or {}
        q = [
            ("bottom", [P(-hx, -hy, -hz), P(-hx, hy, -hz), P(hx, hy, -hz), P(hx, -hy, -hz)]),
            ("top", [P(-hx, -hy, hz), P(hx, -hy, hz), P(hx, hy, hz), P(-hx, hy, hz)]),
            ("y-", [P(-hx, -hy, -hz), P(hx, -hy, -hz), P(hx, -hy, hz), P(-hx, -hy, hz)]),
            ("y+", [P(hx, hy, -hz), P(-hx, hy, -hz), P(-hx, hy, hz), P(hx, hy, hz)]),
            ("x-", [P(-hx, hy, -hz), P(-hx, -hy, -hz), P(-hx, -hy, hz), P(-hx, hy, hz)]),
            ("x+", [P(hx, -hy, -hz), P(hx, hy, -hz), P(hx, hy, hz), P(hx, -hy, hz)]),
        ]
        for k, pts in q:
            if mats.get(k) != "_skip":
                self.face(pts, mats.get(k, mat))

    def cyl(self, mat, a, b, r, n=12, caps=True, r2=None, cap_mat=None):
        """A cylinder (or cone with r2) from point a to b."""
        a, b = Vector(a), Vector(b)
        ax = (b - a)
        ln = ax.length
        if ln < 1e-6:
            return
        z = ax / ln
        x = z.orthogonal().normalized()
        y = z.cross(x)
        r2 = r if r2 is None else r2
        ra, rb = [], []
        for i in range(n):
            t = 2 * math.pi * i / n
            d = x * math.cos(t) + y * math.sin(t)
            ra.append(a + d * r)
            rb.append(b + d * r2)
        for i in range(n):
            j = (i + 1) % n
            self.face([ra[i], ra[j], rb[j], rb[i]], mat)
        if caps:
            self.face(list(reversed(ra)), cap_mat or mat)
            self.face(rb, cap_mat or mat)

    def obox(self, mat, c, ux, uy, uz, s):
        """A box at centre c along the orthonormal axes ux, uy, uz, full size s (a tilted fitting, a leaning bag)."""
        c, ux, uy, uz = Vector(c), Vector(ux).normalized(), Vector(uy).normalized(), Vector(uz).normalized()
        def P(i, j, k):
            return c + ux * (i * s[0] / 2) + uy * (j * s[1] / 2) + uz * (k * s[2] / 2)
        for f in ([P(-1, -1, -1), P(-1, 1, -1), P(1, 1, -1), P(1, -1, -1)], [P(-1, -1, 1), P(1, -1, 1), P(1, 1, 1), P(-1, 1, 1)],
                  [P(-1, -1, -1), P(1, -1, -1), P(1, -1, 1), P(-1, -1, 1)], [P(1, 1, -1), P(-1, 1, -1), P(-1, 1, 1), P(1, 1, 1)],
                  [P(-1, 1, -1), P(-1, -1, -1), P(-1, -1, 1), P(-1, 1, 1)], [P(1, -1, -1), P(1, 1, -1), P(1, 1, 1), P(1, -1, 1)]):
            self.face(f, mat)

    def sphere(self, mat, c, r, n=8, m=5, squash=1.0):
        """A low UV sphere (fruit, a knot), squash scales its height."""
        c = Vector(c)
        rings = []
        for j in range(1, m):
            a = math.pi * j / m
            rings.append([c + Vector((r * math.sin(a) * math.cos(2 * math.pi * i / n), r * math.sin(a) * math.sin(2 * math.pi * i / n),
                                      r * squash * math.cos(a))) for i in range(n)])
        top, bot = c + Vector((0, 0, r * squash)), c - Vector((0, 0, r * squash))
        for i in range(n):
            k = (i + 1) % n
            self.face([top, rings[0][i], rings[0][k]], mat)
            self.face([bot, rings[-1][k], rings[-1][i]], mat)
            for j in range(len(rings) - 1):
                self.face([rings[j][i], rings[j + 1][i], rings[j + 1][k], rings[j][k]], mat)

    def disc(self, mat, c, normal, r, n=16):
        c, nz = Vector(c), Vector(normal).normalized()
        x = nz.orthogonal().normalized()
        y = nz.cross(x)
        self.face([c + (x * math.cos(2 * math.pi * i / n) + y * math.sin(2 * math.pi * i / n)) * r for i in range(n)], mat)

    def torus_ring(self, mat, c, normal, r, t, n=16, m=6):
        c, nz = Vector(c), Vector(normal).normalized()
        x = nz.orthogonal().normalized()
        y = nz.cross(x)
        rings = []
        for i in range(n):
            a = 2 * math.pi * i / n
            d = x * math.cos(a) + y * math.sin(a)
            ring = []
            for k in range(m):
                b = 2 * math.pi * k / m
                ring.append(c + d * (r + t * math.cos(b)) + nz * t * math.sin(b))
            rings.append(ring)
        for i in range(n):
            for k in range(m):
                i2, k2 = (i + 1) % n, (k + 1) % m
                self.face([rings[i][k], rings[i2][k], rings[i2][k2], rings[i][k2]], mat)

    def to_object(self, name):
        me = bpy.data.meshes.new(name)
        bmesh.ops.remove_doubles(self.bm, verts=self.bm.verts, dist=1e-5)
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        self.bm.to_mesh(me)
        self.bm.free()
        for m in self.mats:
            me.materials.append(material(m))
        o = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(o)
        for p in me.polygons:
            p.use_smooth = False
        return o


def apply_mods(o):
    bpy.context.view_layer.objects.active = o
    for m in list(o.modifiers):
        bpy.ops.object.modifier_apply(modifier=m.name)


def boolean_cut(o, cutters):
    """Exact boolean difference of the union of cutters from o; the cutters are removed."""
    for c in cutters:
        m = o.modifiers.new("cut", "BOOLEAN")
        m.operation = "DIFFERENCE"
        m.solver = "EXACT"
        m.object = c
        c.hide_render = True
        apply_mods(o)
    for c in cutters:
        bpy.data.objects.remove(c, do_unlink=True)


def rounded_rect(cx, cz, w, h, r, n=4):
    """A rounded rectangle in (x, z), counterclockwise."""
    pts = []
    for (ox, oz, a0) in ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90), (-w / 2 + r, -h / 2 + r, 180), (w / 2 - r, -h / 2 + r, 270)):
        for i in range(n + 1):
            a = math.radians(a0 + 90 * i / n)
            pts.append((cx + ox + r * math.cos(a), cz + oz + r * math.sin(a)))
    return pts


def cutter_y(name, poly_xz, y0, y1):
    """A prism along Y from y0 to y1 over a polygon in (x, z)."""
    b = Builder()
    n = len(poly_xz)
    a = [(x, y0, z) for x, z in poly_xz]
    c = [(x, y1, z) for x, z in poly_xz]
    for i in range(n):
        j = (i + 1) % n
        b.face([a[i], a[j], c[j], c[i]], "RL_black")
    b.face(list(reversed(a)), "RL_black")
    b.face(c, "RL_black")
    return b.to_object(name)


def cutter_x(name, poly_yz, x0, x1):
    b = Builder()
    n = len(poly_yz)
    a = [(x0, y, z) for y, z in poly_yz]
    c = [(x1, y, z) for y, z in poly_yz]
    for i in range(n):
        j = (i + 1) % n
        b.face([a[i], a[j], c[j], c[i]], "RL_black")
    b.face(list(reversed(a)), "RL_black")
    b.face(c, "RL_black")
    return b.to_object(name)


# --- the car body ----------------------------------------------------------------------------------------------
def body_profile(n_roof=10):
    """Half of the cross-section's outside, from the sill up over the roof's crown: (y, z)."""
    pts = [(HALF_W - 0.02, SILL_Z), (HALF_W, SILL_Z + 0.25), (HALF_W, 2.0), (HALF_W - 0.03, EAVE_Z - 0.15)]
    # the eave turns into a low roof arc
    for i in range(n_roof + 1):
        t = i / n_roof
        a = math.radians(0 + 90 * t)
        y = (HALF_W - 0.03) * math.cos(a) ** 0.9 if t < 1 else 0.0
        z = EAVE_Z - 0.15 + (ROOF_Z - EAVE_Z + 0.15) * math.sin(a) ** 0.7
        pts.append((max(y, 0.0), z))
    return pts


def car_body():
    half = body_profile()
    # the full ring: right side (y-) up, over the roof, left side (y+) down, closed along the floor
    ring = [(-y, z) for (y, z) in half] + [(y, z) for (y, z) in reversed(half[:-1])]
    # make it counterclockwise seen from +X
    b = Builder()
    n = len(ring)
    xs = [-L / 2, L / 2]
    rings = []
    for x in xs:
        rings.append([(x, y, z) for (y, z) in ring])
    for i in range(n):
        j = (i + 1) % n
        b.face([rings[0][i], rings[0][j], rings[1][j], rings[1][i]], "RL_green")
    # ends: the cab front (+X) and the gangway end (-X), flat
    b.face(rings[1], "RL_green")
    b.face(list(reversed(rings[0])), "RL_green")
    o = b.to_object("SM_RL_Car")
    o.data.materials.append(material("tx_decora"))
    sol = o.modifiers.new("skin", "SOLIDIFY")
    sol.thickness = SKIN
    sol.offset = -1.0
    sol.use_rim = True
    sol.material_offset = 1          # the inner shell: the interior's paint
    sol.material_offset_rim = 0
    apply_mods(o)
    # the paint: split the outside at the belt's edges, then paint by height (green below, the orange belt, cream
    # above, the roof grey, the underside dark); inside, the ceiling lighter than the walls
    for m in ("RL_cream", "RL_orange", "RL_roof", "RL_under", "tx_ceiling"):
        o.data.materials.append(material(m))
    names = [m.name for m in o.data.materials]
    bm = bmesh.new()
    bm.from_mesh(o.data)
    for zc in (1.80, 1.88):
        geom = bm.verts[:] + bm.edges[:] + bm.faces[:]
        bmesh.ops.bisect_plane(bm, geom=geom, plane_co=(0, 0, zc), plane_no=(0, 0, 1))
    for f in bm.faces:
        c = f.calc_center_median()
        nz = f.normal.z
        if f.material_index == names.index("tx_decora"):
            if c.z > EAVE_Z - 0.2:
                f.material_index = names.index("tx_ceiling")
            continue
        if nz < -0.5:
            f.material_index = names.index("RL_under")
        elif c.z > EAVE_Z - 0.1 and nz > 0.3:
            f.material_index = names.index("RL_roof")
        elif c.z > 1.88:
            f.material_index = names.index("RL_cream")
        elif c.z > 1.80:
            f.material_index = names.index("RL_orange")
        else:
            f.material_index = names.index("RL_green")
    bm.to_mesh(o.data)
    bm.free()

    cutters = []
    # doorways on both sides
    for dx in DOOR_X:
        poly = [(dx - DOOR_W / 2, FLOOR_Z - 0.01), (dx + DOOR_W / 2, FLOOR_Z - 0.01), (dx + DOOR_W / 2, DOOR_TOP), (dx - DOOR_W / 2, DOOR_TOP)]
        cutters.append(cutter_y("cut_door", poly, -HALF_W - 0.3, HALF_W + 0.3))
    for wx in WINDOWS:
        cutters.append(cutter_y("cut_win", rounded_rect(wx, (WIN_Z[0] + WIN_Z[1]) / 2, WIN_W, WIN_Z[1] - WIN_Z[0], 0.09), -HALF_W - 0.3, HALF_W + 0.3))
    # the cab's front windows and the gangway door
    for wy in (-0.62, 0.62):
        poly = [(y, z) for (y, z) in [(wy - 0.42, 2.05), (wy + 0.42, 2.05), (wy + 0.42, 2.95), (wy - 0.42, 2.95)]]
        cutters.append(cutter_x("cut_front", poly, L / 2 - 0.3, L / 2 + 0.3))
    cutters.append(cutter_x("cut_gang", [(-0.45, FLOOR_Z - 0.01), (0.45, FLOOR_Z - 0.01), (0.45, FLOOR_Z + 2.0), (-0.45, FLOOR_Z + 2.0)],
                            -L / 2 - 0.3, -L / 2 + 0.3))
    for e in (-1, 1):
        poly = rounded_rect(e * END_WIN_Y, (END_WIN_Z[0] + END_WIN_Z[1]) / 2, END_WIN_W, END_WIN_Z[1] - END_WIN_Z[0], 0.06)
        cutters.append(cutter_x("cut_endwin", poly, -L / 2 - 0.3, -L / 2 + 0.3))
    boolean_cut(o, cutters)
    metre_uvs(o)
    return o


def car_details():
    """Glass, the front's lamps and trim, the rubber seals, the floor, the underframe: separate pieces."""
    glass = Builder()
    for side in (-1, 1):
        y = side * (HALF_W - SKIN / 2)
        for wx in WINDOWS:
            pts = rounded_rect(wx, (WIN_Z[0] + WIN_Z[1]) / 2, WIN_W - 0.02, WIN_Z[1] - WIN_Z[0] - 0.02, 0.08)
            f = [(x, y, z) for x, z in pts]
            glass.face(f if side < 0 else list(reversed(f)), "RL_glass")
    for wy in (-0.62, 0.62):
        x = L / 2 - SKIN / 2
        glass.face([(x, wy - 0.41, 2.06), (x, wy + 0.41, 2.06), (x, wy + 0.41, 2.94), (x, wy - 0.41, 2.94)], "RL_glass")
    for e in (-1, 1):
        x = -L / 2 + SKIN / 2
        pts = rounded_rect(e * END_WIN_Y, (END_WIN_Z[0] + END_WIN_Z[1]) / 2, END_WIN_W - 0.02, END_WIN_Z[1] - END_WIN_Z[0] - 0.02, 0.05)
        glass.face([(x, y, z) for y, z in reversed(pts)], "RL_glass")
    g = glass.to_object("SM_RL_CarGlass")

    t = Builder()
    xf = L / 2 + 0.005
    # two round headlamps low on the front, chrome rims; red tail lamps over them; the destination box under the roof
    for yy in (-0.95, 0.95):
        t.cyl("RL_chrome", (xf - 0.02, yy, 1.55), (xf + 0.10, yy, 1.55), 0.17, n=20, caps=False)
        t.disc("RL_head", (xf + 0.09, yy, 1.55), (1, 0, 0), 0.15, n=20)
        t.cyl("RL_chrome", (xf - 0.02, yy, 1.86), (xf + 0.06, yy, 1.86), 0.075, n=14, caps=False)
        t.disc("RL_tail", (xf + 0.055, yy, 1.86), (1, 0, 0), 0.065, n=14)
    t.box("RL_black", (xf + 0.02, 0, 3.22), (0.06, 0.95, 0.24))
    t.box("RL_sign", (xf + 0.054, 0, 3.22), (0.002, 0.85, 0.17))
    # the orange belt across the front and its chrome edge, the window divider
    t.box("RL_chrome", (xf + 0.006, 0, 1.92), (0.012, 2.6, 0.02))
    # wipers, grab rails, a horn, the coupler
    for wy in (-0.62, 0.62):
        t.cyl("RL_black", (xf + 0.03, wy + 0.25, 2.1), (xf + 0.03, wy - 0.15, 2.65), 0.012, n=6)
    for yy in (-1.25, 1.25):
        t.cyl("RL_chrome", (xf + 0.06, yy, 1.6), (xf + 0.06, yy, 2.4), 0.018, n=8)
    t.box("RL_black", (xf + 0.25, 0, 0.88), (0.5, 0.3, 0.25))
    t.box("RL_under", (xf - 0.25, 0, 0.75), (0.5, 2.6, 0.35))
    # the side: rubber surrounds and the window's sash bars, door frames (chrome), the side destination plate
    for side in (-1, 1):
        y = side * (HALF_W + 0.004)
        for wx in WINDOWS:
            t.box("RL_cream", (wx, y, (WIN_Z[0] + WIN_Z[1]) / 2 + 0.02), (0.035, 0.01, WIN_Z[1] - WIN_Z[0] - 0.05))     # a sash bar
            t.box("RL_chrome", (wx, y, WIN_Z[0] - 0.02), (WIN_W + 0.04, 0.012, 0.03))
        for dx in DOOR_X:
            for e in (-1, 1):
                t.box("RL_chrome", (dx + e * (DOOR_W / 2 + 0.02), y, (FLOOR_Z + DOOR_TOP) / 2 - 0.002), (0.03, 0.012, DOOR_TOP - FLOOR_Z - 0.004))
            t.box("RL_chrome", (dx, y, DOOR_TOP + 0.02), (DOOR_W + 0.07, 0.012, 0.03))
            # the step under the door
            t.box("RL_under", (dx, side * (HALF_W - 0.1), SILL_Z - 0.08), (DOOR_W + 0.1, 0.25, 0.04))
        # rain gutter along the eave
        t.box("RL_roof", (0, side * (HALF_W - 0.01), EAVE_Z - 0.12), (L - 0.1, 0.05, 0.04))
    # the roof: running boards and the ventilators (Showa lantern vents)
    for vx in (-5.5, -2.8, 0.0, 2.8, 5.5):
        t.box("RL_roof", (vx, 0, ROOF_Z + 0.08), (0.8, 0.55, 0.16))
        t.box("RL_roof", (vx, 0, ROOF_Z + 0.17), (0.9, 0.62, 0.03))
    tr = t.to_object("SM_RL_CarTrim")

    # the underframe: skirt boxes between the bogies, the air tanks
    u = Builder()
    u.box("RL_under", (0, 0, 0.745), (8.6, 2.2, 0.49))
    for yy in (-0.7, 0.7):
        u.cyl("RL_under", (-3.5, yy, 0.62), (3.5, yy, 0.62), 0.2, n=12)
    u.box("RL_under", (0, 0, SILL_Z - 0.04), (L - 0.4, 2.6, 0.08))
    un = u.to_object("SM_RL_Underframe")
    return [g, tr, un]


def wall_y(z):
    """The inner face of the side wall at height z (the body's profile less its skin)."""
    pts = body_profile()
    for (y0, z0), (y1, z1) in zip(pts, pts[1:]):
        if z0 <= z <= z1 and z1 > z0:
            return y0 + (y1 - y0) * (z - z0) / (z1 - z0) - SKIN
    return HALF_W - SKIN


def ceiling_at(y):
    """The ceiling's inner surface over |y| (the roof's arc less its skin): (z, slope dz/d|y|, always <= 0)."""
    pts = [p for p in body_profile() if p[1] >= EAVE_Z - 0.15]
    ay = abs(y)
    for (y0, z0), (y1, z1) in zip(pts, pts[1:]):
        if y1 <= ay <= y0 and y0 > y1:
            k = (z1 - z0) / (y1 - y0)            # z rises as |y| falls
            z = z0 + (ay - y0) * k
            return z - SKIN * math.sqrt(1 + k * k), k
    return ROOF_Z - SKIN, 0.0


def extrude_x(b, mat, prof, x0, x1, cap=None):
    """A closed prism along X from a (y, z) outline (counterclockwise seen from +X)."""
    n = len(prof)
    A = [(x0, y, z) for (y, z) in prof]
    B = [(x1, y, z) for (y, z) in prof]
    for i in range(n):
        j = (i + 1) % n
        b.face([A[i], A[j], B[j], B[i]], mat)
    b.face(list(reversed(A)), cap or mat)
    b.face(B, cap or mat)


def arc(cy, cz, r, a0, a1, k=4):
    return [(cy + r * math.cos(math.radians(a0 + (a1 - a0) * i / k)), cz + r * math.sin(math.radians(a0 + (a1 - a0) * i / k)))
            for i in range(k + 1)]


def rack_items(b, racks):
    """Luggage on the racks (rods at z 3.05, 0.04..0.34 m off the wall): a leather suitcase, a furoshiki bundle, a
    string bag of oranges, an umbrella, a hat box, a folded newspaper, a canvas rucksack, a rod case, a parcel tied with
    string. Placed by hand, a few per car; nothing on the seats (people sit there) and nothing over the aisle."""
    zr = 3.058
    yw = wall_y(3.05)

    def at(side, rack, u, v):
        x0, x1 = racks[rack]
        return x0 + u, side * (yw - v)

    def suitcase(side, rack, u, w=0.58, d=0.30, h=0.17, rot=0.04):
        x, y = at(side, rack, u, 0.04 + d / 2)
        b.box("RL_wood_dark", (x, y, zr + h / 2), (w, d, h), rot_z=rot)
        for e in (-1, 1):
            # two straps round it, chrome clasps on the aisle side, the handle
            b.box("RL_black", (x + e * w * 0.3, y, zr + h / 2), (0.035, d + 0.006, h + 0.006), rot_z=rot)
            b.box("RL_chrome", (x + e * w * 0.18, y - side * (d / 2 + 0.004), zr + h * 0.72), (0.03, 0.008, 0.025), rot_z=rot)
        b.cyl("RL_black", (x - 0.07, y - side * (d / 2 + 0.03), zr + h * 0.6), (x + 0.07, y - side * (d / 2 + 0.03), zr + h * 0.6), 0.012, n=6)

    def bundle(side, rack, u):
        x, y = at(side, rack, u, 0.19)
        b.sphere("RL_green", (x, y, zr + 0.075), 0.15, n=10, m=5, squash=0.5)
        b.sphere("RL_green", (x, y, zr + 0.16), 0.035, n=6, m=4)
        for e in (-1, 1):
            b.cyl("RL_green", (x, y, zr + 0.16), (x + e * 0.08, y + 0.02 * e, zr + 0.20), 0.02, n=6, r2=0.004)

    def oranges(side, rack, u):
        x, y = at(side, rack, u, 0.18)
        for (dx, dy, dz) in ((-0.05, -0.04, 0), (0.05, -0.04, 0), (0.0, 0.05, 0), (-0.05, 0.05, 0.0), (0.06, 0.04, 0.0), (0.0, 0.0, 0.07), (-0.03, 0.03, 0.07)):
            b.sphere("RL_orange", (x + dx, y + dy, zr + 0.042 + dz), 0.042, n=8, m=5)
        for zz in (0.03, 0.08):
            b.torus_ring("RL_white", (x, y, zr + zz), (0, 0, 1), 0.105, 0.0025, n=14, m=3)
        b.torus_ring("RL_white", (x, y, zr + 0.13), (1, 0, 0), 0.07, 0.003, n=12, m=3)

    def umbrella(side, rack, u):
        x, y = at(side, rack, u, 0.10)
        b.cyl("RL_black", (x, y, zr + 0.03), (x + 0.75, y, zr + 0.02), 0.03, n=8, r2=0.008)
        b.cyl("RL_chrome", (x + 0.75, y, zr + 0.02), (x + 0.82, y, zr + 0.02), 0.005, n=5)
        b.cyl("tx_varnish", (x, y, zr + 0.03), (x - 0.16, y, zr + 0.03), 0.012, n=6)
        b.cyl("tx_varnish", (x - 0.16, y, zr + 0.03), (x - 0.21, y - side * 0.03, zr + 0.06), 0.012, n=6)

    def hatbox(side, rack, u):
        x, y = at(side, rack, u, 0.19)
        b.cyl("tx_blind", (x, y, zr), (x, y, zr + 0.13), 0.14, n=18)
        b.cyl("RL_wood_dark", (x, y, zr + 0.105), (x, y, zr + 0.14), 0.145, n=18)

    def newspaper(side, rack, u):
        x, y = at(side, rack, u, 0.2)
        b.box("RL_white", (x, y, zr + 0.006), (0.30, 0.21, 0.012), rot_z=0.25)
        b.box("RL_white", (x + 0.02, y + 0.01, zr + 0.016), (0.29, 0.20, 0.006), rot_z=0.18)

    def rucksack(side, rack, u):
        x, y = at(side, rack, u, 0.18)
        b.sphere("tx_blind", (x, y, zr + 0.13), 0.15, n=10, m=6, squash=0.85)
        b.box("tx_blind", (x, y - side * 0.12, zr + 0.17), (0.22, 0.04, 0.16))
        for e in (-1, 1):
            b.box("RL_wood_dark", (x + e * 0.07, y - side * 0.145, zr + 0.16), (0.03, 0.012, 0.2))

    def rodcase(side, rack, u, ln=1.4):
        x, y = at(side, rack, u, 0.28)
        b.cyl("RL_green", (x, y, zr + 0.035), (x + ln, y, zr + 0.035), 0.035, n=10)
        b.cyl("RL_black", (x - 0.03, y, zr + 0.035), (x + 0.04, y, zr + 0.035), 0.038, n=10)

    def parcel(side, rack, u):
        x, y = at(side, rack, u, 0.17)
        b.box("tx_blind", (x, y, zr + 0.07), (0.34, 0.24, 0.14), rot_z=-0.1)
        b.box("RL_white", (x, y, zr + 0.07), (0.008, 0.25, 0.146), rot_z=-0.1)
        b.box("RL_white", (x, y, zr + 0.07), (0.35, 0.008, 0.146), rot_z=-0.1)

    # racks: 0 the gangway end, 1 between the doors, 2 by the cab
    suitcase(-1, 1, 1.0)
    bundle(-1, 1, 2.35)
    newspaper(-1, 1, 5.6)
    oranges(1, 1, 1.5)
    umbrella(1, 1, 3.1)
    hatbox(1, 1, 6.1)
    suitcase(1, 1, 4.6, w=0.5, d=0.27, h=0.15, rot=-0.05)
    rucksack(-1, 0, 1.0)
    rodcase(1, 0, 0.25)
    parcel(1, 2, 0.5)


# the hanging posters' places (x) and which ads they carry on their two faces; the framed cards over the windows
HANG = [(-6.0, "beach", "aton"), (-2.0, "cable", "starlings"), (2.0, "lectures", "festival"), (6.0, "kiosk", "sprats")]
FRAME_ORDER = ["bakery", "amber", "radio", "bath", "beach", "cable", "aton", "kiosk", "starlings", "lectures", "sprats", "festival"]


def car_interior():
    """A Showa local's inside (docs/railway.md "The inside"): oiled plank floor with studded rubber at the doors, wine
    moquette benches (a cushion a seat, seams, armrests) over louvred heater grilles, varnished end screens and window
    sills, the sashes' meeting rails, roller blinds, a luggage rack of chrome rods on brackets with luggage, straps on
    hung rails, fluorescent fittings, caged ceiling fans, vents and loudspeakers, the door engines' covers, call boxes,
    coat hooks, hanging posters over the aisle, framed cards over the racks, the cab's windowed partition, the gangway
    end's windows and parked door, the line's map, the car's plates and the notices. Every print is a thin box a few
    mm off its surface (never coplanar with it: blender/railway/kit_lint.py checks). The seats' sockets, the doors and
    the lamps' sockets are where the game expects them (kit.json unchanged by the dressing)."""
    b = Builder()
    yin = HALF_W - SKIN
    # the floor: planks along the car, studded rubber across each doorway (pieces side by side, never overlapping)
    cuts = sorted([-L / 2 + SKIN] + [dx + e * 0.62 for dx in DOOR_X for e in (-1, 1)] + [L / 2 - SKIN])
    for x0, x1 in zip(cuts, cuts[1:]):
        door = any(abs((x0 + x1) / 2 - dx) < 0.1 for dx in DOOR_X)
        mat = "tx_studs" if door else "tx_floorwood"
        # the top as a grid (~0.45 x 0.3 m): the baked shade (bake_ao) needs vertices to darken under the benches and
        # along the walls; the sides and the bottom a plain box less its top
        b.box(mat, ((x0 + x1) / 2, 0, FLOOR_Z - 0.05), (x1 - x0, 2 * yin, 0.1), mats={"top": "_skip"})
        nx, ny = max(1, round((x1 - x0) / 0.45)), 9
        for i in range(nx):
            for j in range(ny):
                xa, xb = x0 + (x1 - x0) * i / nx, x0 + (x1 - x0) * (i + 1) / nx
                ya, yb = -yin + 2 * yin * j / ny, -yin + 2 * yin * (j + 1) / ny
                b.face([(xa, ya, FLOOR_Z), (xb, ya, FLOOR_Z), (xb, yb, FLOOR_Z), (xa, yb, FLOOR_Z)], mat)
    for dx in DOOR_X:
        for side in (-1, 1):
            # an aluminium sill plate in the doorway, its top 6 mm proud of the floor
            b.box("RL_chrome", (dx, side * (HALF_W - 0.06), FLOOR_Z - 0.004), (DOOR_W - 0.006, 0.14, 0.02))
    seats = []
    runs = [(-DOOR_X[1] + DOOR_W / 2 + 0.15, DOOR_X[1] - DOOR_W / 2 - 0.15), (DOOR_X[1] + DOOR_W / 2 + 0.15, L / 2 - 1.55),
            (-L / 2 + 0.25, DOOR_X[0] - DOOR_W / 2 - 0.15)]
    wy = wall_y(SEAT_TOP)
    for (x0, x1) in runs:
        for side in (-1, 1):
            s_ = side
            yf = wy - SEAT_D            # the cushion's front (in |y|)
            # the cushion: a slab with a rounded front edge, the pile on top and front
            prof = [(wy - 0.07, SEAT_TOP - 0.15), (yf + 0.02, SEAT_TOP - 0.15)] + arc(yf + 0.06, SEAT_TOP - 0.06, 0.06, 270, 180, 3)[1:] \
                + arc(yf + 0.07, SEAT_TOP - 0.07, 0.07, 180, 90, 4)[1:] + [(wy - 0.07, SEAT_TOP)]
            # one cushion a seat, 6 mm seams between them (the moquette's stitched divisions; the seats' sockets below
            # keep the same places)
            k = int((x1 - x0) / 0.46)
            seg = (x1 - x0) / k
            for i in range(k):
                xa = x0 + i * seg + (0.003 if i else 0.0)
                xb = x0 + (i + 1) * seg - (0.003 if i < k - 1 else 0.0)
                extrude_x(b, "tx_moquette", [(s_ * y, z) for (y, z) in (prof if s_ < 0 else reversed(prof))], xa, xb)
            # the backrest, leaning back 9 degrees, its top rolled
            t = math.radians(9)
            bz0, bz1 = SEAT_TOP + 0.03, SEAT_TOP + 0.50
            yb0 = wy - 0.12
            back = [(yb0, bz0), (wy - 0.015, bz0), (wy - 0.015 - (bz1 - bz0) * 0.02, bz1 - 0.03)] \
                + arc(yb0 + (bz1 - bz0) * math.tan(t) + 0.035, bz1 - 0.035, 0.035, 60, 180, 3) \
                + [(yb0 + 0.02, bz0 + 0.05)]
            # the back in panels of two or three seats (the upholsterer's pieces), seams between them
            nbk = max(1, round(k / 2.5))
            bx0, bx1 = x0 + 0.025, x1 - 0.025
            for i in range(nbk):
                xa = bx0 + (bx1 - bx0) * i / nbk + (0.003 if i else 0.0)
                xb = bx0 + (bx1 - bx0) * (i + 1) / nbk - (0.003 if i < nbk - 1 else 0.0)
                extrude_x(b, "tx_moquette", [(s_ * y, z) for (y, z) in (back if s_ < 0 else reversed(back))], xa, xb)
            # the heater grille under it (louvred steel), a little back from the cushion's front
            b.box("tx_grille", ((x0 + x1) / 2, s_ * (yf + 0.06), (FLOOR_Z + SEAT_TOP - 0.15) / 2), (x1 - x0 - 0.04, 0.025, SEAT_TOP - 0.15 - FLOOR_Z - 0.004))
            b.box("RL_under", ((x0 + x1) / 2, s_ * ((yf + 0.075 + wy) / 2), FLOOR_Z + 0.006), (x1 - x0 - 0.04, wy - yf - 0.09, 0.01))
            # the end screens: varnished boards with a bent chrome rail
            for xe, e in ((x0, -1), (x1, 1)):
                b.box("tx_varnish", (xe + e * 0.017, s_ * (wy - 0.30), FLOOR_Z + 0.50), (0.025, 0.56, 0.96))
                yr = s_ * (wy - 0.66)
                b.cyl("RL_chrome", (xe + e * 0.04, yr, FLOOR_Z - 0.02), (xe + e * 0.04, yr, FLOOR_Z + 0.95), 0.016, n=8)
                b.cyl("RL_chrome", (xe + e * 0.04, yr, FLOOR_Z + 0.95), (xe + e * 0.04, s_ * (wy - 0.026), FLOOR_Z + 0.95), 0.016, n=8)
                b.cyl("RL_chrome", (xe + e * 0.04, yr, FLOOR_Z + 0.95), (xe + e * 0.04, yr, EAVE_Z - 0.2), 0.016, n=8)
                # a rounded cap on the board, and a padded armrest on its seat side (moquette over a roll)
                b.box("tx_varnish", (xe + e * 0.017, s_ * (wy - 0.30), FLOOR_Z + 0.989), (0.042, 0.585, 0.018))
                b.cyl("tx_moquette", (xe - e * 0.031, s_ * (wy - 0.13), SEAT_TOP + 0.21), (xe - e * 0.031, s_ * (wy - 0.52), SEAT_TOP + 0.21), 0.035, n=10)
                b.disc("tx_varnish", (xe - e * 0.031, s_ * (wy - 0.5235), SEAT_TOP + 0.21), (0, -s_, 0), 0.03, n=10)
            for i in range(k):
                sx = x0 + (i + 0.5) * (x1 - x0) / k
                seats.append({"x": round(sx, 3), "y": round(s_ * yf, 3), "z": FLOOR_Z, "face_y": -s_})
    # the windows from inside: varnished sills and frames, roller blinds (some pulled part way)
    for side in (-1, 1):
        for i, wx in enumerate(WINDOWS):
            ys = wall_y(WIN_Z[0])
            b.box("tx_varnish", (wx, side * (ys - 0.03), WIN_Z[0] - 0.03), (WIN_W + 0.13, 0.08, 0.03))
            for e in (-1, 1):
                b.box("tx_varnish", (wx + e * (WIN_W / 2 + 0.035), side * (wall_y(2.5) - 0.006), (WIN_Z[0] + WIN_Z[1]) / 2), (0.05, 0.022, WIN_Z[1] - WIN_Z[0] + 0.02))
            b.box("tx_varnish", (wx, side * (wall_y(WIN_Z[1]) - 0.008), WIN_Z[1] + 0.03), (WIN_W + 0.12, 0.026, 0.06))
            # the blind's roll under the top frame, and the blind itself down to a varnished pull bar
            yr = side * (wall_y(WIN_Z[1]) - 0.045)
            b.cyl("tx_blind", (wx - WIN_W / 2 + 0.03, yr, WIN_Z[1] - 0.03), (wx + WIN_W / 2 - 0.03, yr, WIN_Z[1] - 0.03), 0.024, n=10)
            drop = [0.0, 0.35, 0.0, 0.6, 0.15, 0.0, 0.5, 0.0][(i + (3 if side > 0 else 0)) % 8]
            if drop > 0:
                zt, zb = WIN_Z[1] - 0.05, WIN_Z[1] - 0.05 - drop * (WIN_Z[1] - WIN_Z[0] - 0.08)
                yb = side * (wall_y(WIN_Z[1]) + 0.012)
                b.box("tx_blind", (wx, yb, (zt + zb) / 2), (WIN_W - 0.08, 0.004, zt - zb))
                b.cyl("tx_varnish", (wx - WIN_W / 2 + 0.05, yb, zb), (wx + WIN_W / 2 - 0.05, yb, zb), 0.012, n=8)
            # the two-part sash: the lower sash's meeting rail (it lifts) and its two chrome latches
            zm = WIN_Z[0] + 0.40
            ym = wall_y(zm) - 0.015
            b.box("tx_varnish", (wx, side * ym, zm), (WIN_W + 0.01, 0.018, 0.032))
            for e in (-1, 1):
                b.box("RL_chrome", (wx + e * 0.30, side * ym, zm + 0.022), (0.045, 0.022, 0.012))
                b.cyl("RL_chrome", (wx + e * 0.30, side * (ym - 0.004), zm + 0.028), (wx + e * 0.30, side * (ym - 0.004), zm + 0.05), 0.006, n=6)
    # the luggage rack: chrome rods on brackets, over the benches only
    racks = [(-L / 2 + 0.35, DOOR_X[0] - 0.72), (DOOR_X[0] + 0.72, DOOR_X[1] - 0.72), (DOOR_X[1] + 0.72, L / 2 - 1.6)]
    for side in (-1, 1):
        for (x0, x1) in racks:
            zr = 3.05
            yw = wall_y(zr)
            for k in range(6):
                yy = side * (yw - 0.04 - k * 0.055)
                b.cyl("RL_chrome", (x0, yy, zr), (x1, yy, zr), 0.007, n=6)
            b.cyl("RL_chrome", (x0, side * (yw - 0.34), zr + 0.03), (x1, side * (yw - 0.34), zr + 0.03), 0.013, n=8)
            nb = max(2, int((x1 - x0) / 1.1) + 1)
            for k in range(nb):
                bx = x0 + 0.05 + k * (x1 - x0 - 0.1) / (nb - 1)
                b.box("RL_chrome", (bx, side * (yw - 0.17), zr - 0.012), (0.02, 0.36, 0.014))
                b.cyl("RL_chrome", (bx, side * (yw - 0.005), zr - 0.22), (bx, side * (yw - 0.33), zr - 0.01), 0.008, n=6)
    # straps on two rails along the aisle: the rails hang from the ceiling on chrome hangers; each strap a white band
    # wrapped round the rail, a chrome clip, a ring (the rings in line with the car, as in the Japanese cars)
    zrail = EAVE_Z - 0.05
    for side in (-1, 1):
        b.cyl("RL_chrome", (-L / 2 + 1.0, side * 0.55, zrail), (L / 2 - 1.6, side * 0.55, zrail), 0.014, n=8)
        zt = ceiling_at(0.55)[0]
        for hx in (-L / 2 + 1.05, -L / 2 + 2.6, -2.4, 0.0, 2.4, L / 2 - 3.3, L / 2 - 1.65):
            b.cyl("RL_chrome", (hx, side * 0.55, zrail + 0.012), (hx, side * 0.55, zt - 0.005), 0.009, n=6)
            b.cyl("RL_chrome", (hx, side * 0.55, zt - 0.012), (hx, side * 0.55, zt + 0.01), 0.03, n=10)
        for i in range(24):
            rx = -L / 2 + 1.3 + i * 0.55
            if any(abs(rx - dx) < 0.3 for dx in DOOR_X):
                continue
            yy = side * 0.55
            b.torus_ring("RL_white", (rx, yy, zrail), (1, 0, 0), 0.0185, 0.0028, n=8, m=3)
            zb = zrail - 0.014 - 0.20
            b.box("RL_white", (rx, yy, zrail - 0.014 - 0.10), (0.03, 0.005, 0.20))
            b.box("RL_chrome", (rx, yy, zb + 0.008), (0.036, 0.012, 0.024))
            b.torus_ring("RL_white", (rx, yy, zb - 0.045), (0, 1, 0), 0.055, 0.009, n=16, m=4)
    # lamps: two rows of fluorescent fittings (a white housing on the ceiling's curve, an opal prismatic diffuser
    # (RL_lamp: the game's warm glow), chrome end caps); the sockets stay where the globes were
    lamps = []
    zc = ROOF_Z - SKIN
    for i in range(6):
        lx = -L / 2 + 1.6 + i * 2.5
        for yy in (-0.62, 0.62):
            s_ = 1 if yy > 0 else -1
            zf, kf = ceiling_at(yy)
            th = math.atan(-kf)
            uy = Vector((0, s_ * math.cos(th), -math.sin(th)))      # across the fitting, outward and a little down
            uz = Vector((0, s_ * math.sin(th), math.cos(th)))        # the ceiling's normal (up, outward)
            c = Vector((lx, yy, zf)) - uz * 0.012
            b.obox("RL_white", c - uz * 0.022, (1, 0, 0), uy, uz, (1.26, 0.18, 0.044))
            prof = []
            for (v, w) in ((-0.074, -0.044), (0.074, -0.044), (0.062, -0.084), (0.03, -0.094), (-0.03, -0.094), (-0.062, -0.084)):
                q = c + uy * v + uz * w
                prof.append((q.y, q.z))
            extrude_x(b, "RL_lamp", prof, lx - 0.59, lx + 0.59)
            for e in (-1, 1):
                b.obox("RL_chrome", c - uz * 0.066 + Vector((e * 0.605, 0, 0)), (1, 0, 0), uy, uz, (0.03, 0.17, 0.056))
            lamps.append([round(lx, 3), yy, ROOF_Z - 0.3])
    # the fans: a motor, three blades and a round cage of rings
    for fx in (-4.0, 0.0, 4.0):
        b.cyl("RL_white", (fx, 0, zc - 0.03), (fx, 0, zc - 0.16), 0.03, n=8)
        b.cyl("RL_white", (fx, 0, zc - 0.16), (fx, 0, zc - 0.26), 0.075, n=12)
        for k in range(3):
            a = 2 * math.pi * k / 3
            b.box("tx_ceiling", (fx + 0.15 * math.cos(a), 0.15 * math.sin(a), zc - 0.24), (0.24, 0.07, 0.008), rot_z=a)
        for rz, rr in ((zc - 0.20, 0.27), (zc - 0.27, 0.27), (zc - 0.31, 0.15)):
            b.torus_ring("RL_chrome", (fx, 0, rz), (0, 0, 1), rr, 0.005, n=20, m=4)
        for k in range(8):
            a = 2 * math.pi * k / 8
            b.cyl("RL_chrome", (fx + 0.27 * math.cos(a), 0.27 * math.sin(a), zc - 0.20), (fx + 0.27 * math.cos(a), 0.27 * math.sin(a), zc - 0.27), 0.004, n=4)
            b.cyl("RL_chrome", (fx + 0.27 * math.cos(a), 0.27 * math.sin(a), zc - 0.27), (fx + 0.15 * math.cos(a), 0.15 * math.sin(a), zc - 0.31), 0.004, n=4)
    # stanchions by the doors
    for dx in DOOR_X:
        for e in (-1, 1):
            for side in (-1, 1):
                b.cyl("RL_chrome", (dx + e * 0.75, side * (yin - 0.45), FLOOR_Z - 0.02), (dx + e * 0.75, side * (yin - 0.45), EAVE_Z - 0.2), 0.016, n=8)
    # the cab: a partition up to the ceiling's curve with a window either side of its doorway (the passengers watch the
    # line ahead through them), the driver's desk with the controller, the brake valve and two gauges, his seat
    xp = L / 2 - 1.45
    zw0, zw1 = FLOOR_Z + 0.95, FLOOR_Z + 1.75
    def top_band(y0, y1, z0, xc, t, mat="tx_decora"):
        """A slab across the car from z0 up to just under the ceiling's curve, over y0..y1."""
        ys = [y0 + (y1 - y0) * i / 6 for i in range(7)]
        prof = [(y0, z0), (y1, z0)] + [(y, ceiling_at(y)[0] - 0.004) for y in reversed(ys)]
        extrude_x(b, mat, prof, xc - t / 2, xc + t / 2)
    for (ya, yb, wa, wb) in ((-1.33, -0.35, -1.18, -0.52), (0.45, 1.33, 0.60, 1.18)):
        b.box("tx_decora", (xp, (ya + yb) / 2, (FLOOR_Z - 0.01 + zw0) / 2), (0.04, yb - ya, zw0 - FLOOR_Z + 0.01))
        b.box("tx_decora", (xp, (ya + wa) / 2, (zw0 + zw1) / 2), (0.04, wa - ya, zw1 - zw0))
        b.box("tx_decora", (xp, (wb + yb) / 2, (zw0 + zw1) / 2), (0.04, yb - wb, zw1 - zw0))
        top_band(ya, yb, zw1, xp, 0.04)
        b.box("RL_glass", (xp, (wa + wb) / 2, (zw0 + zw1) / 2), (0.006, wb - wa, zw1 - zw0))
        # an aluminium frame round the window on the passengers' side, a varnished sill
        xf = xp - 0.026
        b.box("RL_chrome", (xf, wa - 0.012, (zw0 + zw1 + 0.024) / 2), (0.012, 0.024, zw1 - zw0 + 0.024))
        b.box("RL_chrome", (xf, wb + 0.012, (zw0 + zw1 + 0.024) / 2), (0.012, 0.024, zw1 - zw0 + 0.024))
        b.box("RL_chrome", (xf, (wa + wb) / 2, zw1 + 0.012), (0.012, wb - wa, 0.024))
        b.box("tx_varnish", (xp - 0.03, (wa + wb) / 2, zw0 - 0.016), (0.02, wb - wa + 0.05, 0.024))
    top_band(-0.35, 0.45, FLOOR_Z + 2.10, xp, 0.04)
    b.box("tx_varnish", (xp - 0.025, 0.05, FLOOR_Z + 2.08), (0.01, 0.82, 0.03))
    for yy in (-0.365, 0.465):
        b.box("tx_varnish", (xp - 0.025, yy, FLOOR_Z + 1.03), (0.01, 0.03, 2.08))
    b.box("RL_green", (L / 2 - 0.45, -0.6, FLOOR_Z + 0.495), (0.6, 1.1, 1.01))
    b.box("RL_black", (L / 2 - 0.4, -0.6, FLOOR_Z + 1.02), (0.45, 1.0, 0.06))
    b.box("tx_moquette", (L / 2 - 1.05, -0.6, FLOOR_Z + 0.5), (0.45, 0.45, 0.1))
    b.box("tx_moquette", (L / 2 - 1.24, -0.6, FLOOR_Z + 0.78), (0.07, 0.42, 0.45))
    b.cyl("RL_chrome", (L / 2 - 1.05, -0.6, FLOOR_Z - 0.02), (L / 2 - 1.05, -0.6, FLOOR_Z + 0.45), 0.03, n=8)
    # the master controller (a drum with its handle), the brake valve, the gauges on a black panel under the glass
    b.cyl("RL_black", (L / 2 - 0.55, -0.95, FLOOR_Z + 1.05), (L / 2 - 0.55, -0.95, FLOOR_Z + 1.20), 0.09, n=14)
    b.cyl("RL_chrome", (L / 2 - 0.55, -0.95, FLOOR_Z + 1.20), (L / 2 - 0.68, -0.85, FLOOR_Z + 1.23), 0.012, n=6)
    b.cyl("RL_black", (L / 2 - 0.68, -0.85, FLOOR_Z + 1.20), (L / 2 - 0.68, -0.85, FLOOR_Z + 1.29), 0.018, n=8)
    b.cyl("RL_chrome", (L / 2 - 0.55, -0.30, FLOOR_Z + 1.05), (L / 2 - 0.55, -0.30, FLOOR_Z + 1.16), 0.06, n=12)
    b.cyl("RL_black", (L / 2 - 0.55, -0.30, FLOOR_Z + 1.16), (L / 2 - 0.72, -0.30, FLOOR_Z + 1.19), 0.012, n=6)
    b.box("RL_black", (L / 2 - 0.2, -0.6, FLOOR_Z + 1.16), (0.05, 0.7, 0.22))
    for gy in (-0.78, -0.6, -0.42):
        b.cyl("RL_chrome", (L / 2 - 0.226, gy, FLOOR_Z + 1.17), (L / 2 - 0.245, gy, FLOOR_Z + 1.17), 0.058, n=14, caps=False)
        b.disc("RL_white", (L / 2 - 0.235, gy, FLOOR_Z + 1.17), (-1, 0, 0), 0.05, n=14)
        b.box("RL_black", (L / 2 - 0.2385, gy + 0.012, FLOOR_Z + 1.178), (0.002, 0.03, 0.004))
    # the conductor's hook by the cab's door (his clipboard, the guard's flag), a fire extinguisher on its bracket
    b.box("RL_chrome", (xp - 0.024, 0.53, FLOOR_Z + 1.88), (0.008, 0.03, 0.05))
    b.cyl("RL_chrome", (xp - 0.028, 0.53, FLOOR_Z + 1.87), (xp - 0.08, 0.53, FLOOR_Z + 1.87), 0.006, n=6)
    b.cyl("RL_chrome", (xp - 0.08, 0.53, FLOOR_Z + 1.87), (xp - 0.085, 0.53, FLOOR_Z + 1.91), 0.006, n=6)
    xe_, ye_ = xp - 0.02 - 0.072, -0.56
    b.cyl("RL_red", (xe_, ye_, FLOOR_Z + 0.06), (xe_, ye_, FLOOR_Z + 0.50), 0.065, n=14)
    b.cyl("RL_red", (xe_, ye_, FLOOR_Z + 0.50), (xe_, ye_, FLOOR_Z + 0.55), 0.065, n=14, r2=0.03)
    b.cyl("RL_black", (xe_, ye_, FLOOR_Z + 0.55), (xe_, ye_, FLOOR_Z + 0.60), 0.022, n=8)
    b.cyl("RL_black", (xe_ - 0.01, ye_ + 0.03, FLOOR_Z + 0.59), (xe_ - 0.04, ye_ + 0.07, FLOOR_Z + 0.25), 0.009, n=6)
    b.box("RL_chrome", (xe_ - 0.02, ye_, FLOOR_Z + 0.62), (0.03, 0.02, 0.05))
    for zz in (0.18, 0.42):
        b.torus_ring("RL_chrome", (xe_, ye_, FLOOR_Z + zz), (0, 0, 1), 0.068, 0.004, n=14, m=3)
    b.box("RL_chrome", (xp - 0.025, ye_, FLOOR_Z + 0.30), (0.012, 0.05, 0.30))

    # --- the gangway end: the doorway's varnished frame, two small end windows, the sliding gangway door parked open
    xw = -L / 2 + SKIN
    for e in (-1, 1):
        b.box("tx_varnish", (xw + 0.01, e * 0.475, FLOOR_Z + 1.0), (0.02, 0.05, 2.0))
    b.box("tx_varnish", (xw + 0.01, 0.0, FLOOR_Z + 2.0175), (0.02, 1.02, 0.035))
    for e in (1,):
        yc = e * END_WIN_Y
        b.box("tx_varnish", (xw + 0.025, yc, END_WIN_Z[0] - 0.015), (0.05, END_WIN_W + 0.10, 0.03))
        b.box("tx_varnish", (xw + 0.009, yc, END_WIN_Z[1] + 0.02), (0.018, END_WIN_W + 0.10, 0.04))
        for f in (-1, 1):
            b.box("tx_varnish", (xw + 0.009, yc + f * (END_WIN_W / 2 + 0.025), (END_WIN_Z[0] + END_WIN_Z[1]) / 2), (0.018, 0.05, END_WIN_Z[1] - END_WIN_Z[0]))
    # the leaf (varnished wood, a window over the end window behind it, a chrome pull), 8 mm off the wall
    xl, t = xw + 0.008 + 0.016, 0.032
    ya, yb = -1.32, -0.52
    wa, wb = -END_WIN_Y - END_WIN_W / 2, -END_WIN_Y + END_WIN_W / 2
    zl0, zl1 = FLOOR_Z + 0.006, FLOOR_Z + 2.03
    b.box("tx_varnish", (xl, (ya + yb) / 2, (zl0 + END_WIN_Z[0]) / 2), (t, yb - ya, END_WIN_Z[0] - zl0))
    b.box("tx_varnish", (xl, (ya + yb) / 2, (END_WIN_Z[1] + zl1) / 2), (t, yb - ya, zl1 - END_WIN_Z[1]))
    b.box("tx_varnish", (xl, (ya + wa) / 2, (END_WIN_Z[0] + END_WIN_Z[1]) / 2), (t, wa - ya, END_WIN_Z[1] - END_WIN_Z[0]))
    b.box("tx_varnish", (xl, (wb + yb) / 2, (END_WIN_Z[0] + END_WIN_Z[1]) / 2), (t, yb - wb, END_WIN_Z[1] - END_WIN_Z[0]))
    b.box("RL_glass", (xl, (wa + wb) / 2, (END_WIN_Z[0] + END_WIN_Z[1]) / 2), (0.006, wb - wa, END_WIN_Z[1] - END_WIN_Z[0]))
    b.box("RL_black", (xl, yb - 0.004, (zl0 + zl1) / 2), (t + 0.006, 0.016, zl1 - zl0 - 0.01))
    b.cyl("RL_chrome", (xl + 0.016, yb - 0.07, FLOOR_Z + 0.85), (xl + 0.05, yb - 0.07, FLOOR_Z + 0.85), 0.008, n=6)
    b.cyl("RL_chrome", (xl + 0.016, yb - 0.07, FLOOR_Z + 1.25), (xl + 0.05, yb - 0.07, FLOOR_Z + 1.25), 0.008, n=6)
    b.cyl("RL_chrome", (xl + 0.05, yb - 0.07, FLOOR_Z + 0.84), (xl + 0.05, yb - 0.07, FLOOR_Z + 1.26), 0.011, n=8)

    # --- the ceiling: vents along the crown (white frames over louvred grilles), two loudspeakers
    for vx in (-5.5, -2.8, 2.8, 5.5):
        b.box("RL_white", (vx, 0, zc - 0.009), (0.56, 0.36, 0.014))
        b.box("tx_grille", (vx, 0, zc - 0.018), (0.48, 0.28, 0.008))
    for sx in (-1.15, 1.15):
        b.cyl("RL_white", (sx, 0, zc - 0.003), (sx, 0, zc - 0.03), 0.12, n=16, r2=0.11)
        b.disc("tx_grille", (sx, 0, zc - 0.034), (0, 0, -1), 0.095, n=16)

    # --- the doorways from inside: the door engine's cover over each, aluminium angle round the opening
    for dx in DOOR_X:
        for side in (-1, 1):
            zh = DOOR_TOP + 0.075
            b.box("tx_decora", (dx, side * (wall_y(zh) - 0.05), zh), (DOOR_W + 0.26, 0.10, 0.13))
            b.box("RL_chrome", (dx, side * (wall_y(zh) - 0.1035), zh - 0.035), (DOOR_W + 0.20, 0.003, 0.012))
            for e in (-1, 1):
                for (za, zb) in ((FLOOR_Z, 2.0), (2.0, DOOR_TOP)):
                    ya_, yb_ = wall_y(za + 0.001) - 0.006, wall_y(zb - 0.001) - 0.006
                    ax = Vector((0, side * (yb_ - ya_), zb - za)).normalized()
                    nrm = ax.cross(Vector((1, 0, 0)))
                    b.obox("RL_chrome", (dx + e * (DOOR_W / 2 + 0.018), side * (ya_ + yb_) / 2, (za + zb) / 2), (1, 0, 0), nrm, ax,
                           (0.036, 0.012, (Vector((0, yb_ - ya_, zb - za))).length))
            # the emergency call box under its sticker (a red pull)
            ex = dx + (0.85 if dx > 0 else -0.85)
            ye = wall_y(2.27) - 0.026
            b.box("RL_white", (ex, side * ye, 2.27), (0.12, 0.05, 0.10))
            b.box("RL_red", (ex, side * (ye - 0.03), 2.26), (0.06, 0.012, 0.035))
    # coat hooks on the piers between the windows
    for side in (-1, 1):
        for hx in (-2.575, -1.3, 0.0, 1.3, 2.575):
            yh = wall_y(2.70)
            b.box("RL_chrome", (hx, side * (yh - 0.004), 2.70), (0.03, 0.008, 0.05))
            b.cyl("RL_chrome", (hx, side * (yh - 0.008), 2.69), (hx, side * (yh - 0.06), 2.69), 0.005, n=6)
            b.cyl("RL_chrome", (hx, side * (yh - 0.06), 2.69), (hx, side * (yh - 0.064), 2.72), 0.005, n=6)

    # --- what people left on the racks (a few, not everywhere)
    rack_items(b, racks)

    # --- print ----------------------------------------------------------------------------------------------
    P = PRINTS
    X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)
    # hanging posters over the aisle, two ads back to back, a chrome clip bar top and bottom, two wires up
    for hx, a1, a2 in HANG:
        w, h = 0.52, 0.52 * 720 / 1008
        zt = zc - 0.24
        b.card(P["hang_" + a1], (hx, 0, zt - h / 2), (0, -1, 0), Z, w, h, 0.004, back=P["hang_" + a2])
        for zz in (zt + 0.006, zt - h - 0.006):
            b.box("RL_chrome", (hx, 0, zz), (0.014, w + 0.02, 0.014))
        for yy in (-0.2, 0.2):
            b.cyl("RL_chrome", (hx, yy, zt + 0.012), (hx, yy, zc + 0.01), 0.0025, n=4)
    # framed cards over the racks, along both walls, one over each window
    k = 0
    for side in (-1, 1):
        for wx in WINDOWS:
            name = FRAME_ORDER[k % len(FRAME_ORDER)]
            k += 1
            w, h = 0.50, 0.50 * 362 / 1008
            zm = 3.075 + h / 2 + 0.02
            yw = wall_y(zm)
            # the frame stands 8 mm off the wall (the wall leans a little: never touching it), the card 3 mm proud
            b.box("RL_chrome", (wx, side * (yw - 0.008 - 0.006), zm), (w + 0.03, 0.012, h + 0.03))
            b.card(P["frame_" + name], (wx, side * (yw - 0.0225), zm), (side, 0, 0), Z, w, h, 0.003)
    # the line's map over the gangway door and over the cab's door; the plates and notices on the end wall
    xe = -L / 2 + SKIN
    b.box("RL_chrome", (xe + 0.012, 0, 3.32), (0.008, 0.95, 0.25))
    b.card(P["route"], (xe + 0.0185, 0, 3.32), (0, 1, 0), Z, 0.92, 0.92 * 256 / 1008, 0.003)
    b.box("RL_chrome", (xp - 0.032, 0, 3.40), (0.008, 0.95, 0.25))
    b.card(P["route"], (xp - 0.0385, 0, 3.40), (0, -1, 0), Z, 0.92, 0.92 * 256 / 1008, 0.003)
    b.card(P["plate_number"], (xe + 0.012, 0.66, 2.95), (0, 1, 0), Z, 0.34, 0.34 * 160 / 512, 0.006, edge="RL_green")
    b.card(P["plate_maker"], (xe + 0.012, 1.05, 2.95), (0, 1, 0), Z, 0.30, 0.30 * 160 / 512, 0.006, edge="RL_wood")
    b.card(P["sticker_no_smoking"], (xe + 0.004, 0.66, 1.80), (0, 1, 0), Z, 0.20, 0.20, 0.0015, edge="RL_white")
    b.card(P["sticker_no_smoking"], (xp - 0.0215, 0.89, 3.06), (0, -1, 0), Z, 0.20, 0.20, 0.0015, edge="RL_white")
    for dx in DOOR_X:
        for side in (-1, 1):
            ex = dx + (0.85 if dx > 0 else -0.85)
            b.card(P["sticker_emergency"], (ex, side * (wall_y(2.45) - 0.006), 2.45), (side, 0, 0), Z, 0.26, 0.13, 0.0015, edge="RL_white")
    # priority seats: the gangway end's benches, a sticker low on the end windows' glass and over the bench
    for side in (-1, 1):
        yg = side * (HALF_W - SKIN / 2 - 0.004)
        b.card(P["sticker_priority"], (-6.35, yg, 2.14), (side, 0, 0), Z, 0.40, 0.40 * 256 / 1008, 0.0015, edge="RL_white")
    o = b.to_object("SM_RL_CarInterior")
    return o, seats, lamps


def door_leaf():
    """One sliding leaf (half the doorway: two leaves part in the middle), its outside in the body's paint."""
    b = Builder()
    w, h = DOOR_W / 2 + 0.02, DOOR_TOP - FLOOR_Z + 0.03      # shut, the two meet edge to edge (game: LeafX 0.31)
    # the leaf: frame along X (its width), Z up; the outside +Y
    b.box("RL_cream", (0, 0, h / 2), (w, 0.04, h), mats={"y-": "tx_decora"})
    # the paint bands, 0.5 mm proud of the outside, short of the ends (and of the rubber)
    b.box("RL_green", (-0.012, 0.0225, 0.35), (w - 0.028, 0.004, 0.7))
    b.box("RL_orange", (-0.012, 0.0225, 0.73), (w - 0.028, 0.004, 0.06))
    # its window and the rubber of the meeting edge, both standing proud of the leaf on both faces
    b.box("RL_glass", (0, 0.0, 1.5), (w - 0.18, 0.047, 0.85))
    b.box("RL_black", (w / 2 - 0.012, 0, h / 2), (0.02, 0.044, h - 0.01))
    # inside (y-): the fingers sticker by the meeting edge, "don't lean" on the glass
    b.card(PRINTS["sticker_fingers"], (w / 2 - 0.14, -0.0215, 0.92), (1, 0, 0), (0, 0, 1), 0.15, 0.15, 0.002, edge="RL_white")
    b.card(PRINTS["sticker_lean"], (0, -0.0265, 1.17), (1, 0, 0), (0, 0, 1), 0.40, 0.40 * 160 / 1008, 0.0015, edge="RL_white")
    return b.to_object("SM_RL_DoorLeaf")


def gangway():
    b = Builder()
    for i in range(7):
        b.box("RL_black", (0, 0, FLOOR_Z + 1.0), (0.11, 1.15 + (0.06 if i % 2 else 0), 2.15 + (0.06 if i % 2 else 0)))
        b.bm.verts.ensure_lookup_table()
        for v in b.bm.verts[-8:]:
            v.co.x += -0.42 + i * 0.14
    b.box("RL_floor", (0, 0, FLOOR_Z - 0.03), (1.0, 0.9, 0.06))
    return b.to_object("SM_RL_Gangway")


def bogie():
    b = Builder()
    # the frame and the bolster, two wheelsets, springs, brake shoes
    for yy in (-0.84, 0.84):
        b.box("RL_under", (0, yy, 0.55), (2.6, 0.16, 0.24))
        for xx in (-1.05, 1.05):
            b.cyl("RL_under", (xx, yy, 0.43), (xx, yy * 1.06, 0.43), 0.25, n=16)
            b.cyl("RL_black", (xx, yy * 1.06, 0.43), (xx, yy * 1.10, 0.43), 0.12, n=10)
            b.cyl("RL_steel", (xx - 0.2, yy, 0.62), (xx - 0.2, yy, 0.82), 0.07, n=8)
    for xx in (-1.05, 1.05):
        b.cyl("RL_steel", (xx, -0.72, 0.43), (xx, 0.72, 0.43), 0.43, n=24, caps=True)    # the wheels' rims as one drum
        b.cyl("RL_under", (xx, -0.95, 0.43), (xx, 0.95, 0.43), 0.08, n=10)
    b.box("RL_under", (0, 0, 0.68), (0.5, 2.0, 0.2))
    return b.to_object("SM_RL_Bogie")


def pantograph():
    """A diamond pantograph on its frame; origin on the roof, head 1.35 m up (the wire at 5.3 m over the rail)."""
    b = Builder()
    b.box("RL_roof", (0, 0, 0.06), (1.3, 1.4, 0.06))
    for yy in (-0.55, 0.55):
        b.cyl("RL_insulator", (0, yy, 0.0), (0, yy, 0.12), 0.06, n=10)
    up = 1.35
    for yy in (-0.45, 0.45):
        b.cyl("RL_steel", (-0.6, yy, 0.12), (0, yy, up / 2 + 0.06), 0.025, n=6)
        b.cyl("RL_steel", (0.6, yy, 0.12), (0, yy, up / 2 + 0.06), 0.025, n=6)
        b.cyl("RL_steel", (0, yy, up / 2 + 0.06), (-0.45, yy, up - 0.06), 0.02, n=6)
        b.cyl("RL_steel", (0, yy, up / 2 + 0.06), (0.45, yy, up - 0.06), 0.02, n=6)
    b.cyl("RL_steel", (-0.45, -0.5, up - 0.06), (-0.45, 0.5, up - 0.06), 0.02, n=6)
    b.cyl("RL_steel", (0.45, -0.5, up - 0.06), (0.45, 0.5, up - 0.06), 0.02, n=6)
    b.box("RL_steel", (0, 0, up - 0.02), (0.06, 1.9, 0.04))
    b.box("RL_steel", (0.12, 0, up - 0.02), (0.06, 1.9, 0.04))
    return b.to_object("SM_RL_Pantograph")


# --- the crossing, the halt, the line ------------------------------------------------------------------------------
def crossing_post():
    """The crossing's warning post: striped pole, the yellow crossbuck, a black board with two red lamps under hoods,
    the bell on top; faces +X (the road). Origin at the ground."""
    b = Builder()
    # the pole, black and yellow bands near the ground
    for i in range(8):
        z0 = i * 0.25
        b.cyl("RL_yellow" if i % 2 == 0 else "RL_black", (0, 0, z0), (0, 0, z0 + 0.25), 0.07, n=12, caps=False)
    b.cyl("RL_white", (0, 0, 2.0), (0, 0, 4.0), 0.065, n=12)
    b.box("RL_concrete", (0, 0, -0.1), (0.5, 0.5, 0.3))
    # the crossbuck (an X of two yellow boards with black edges)
    for a in (math.radians(35), math.radians(-35)):
        R = Matrix.Rotation(a, 3, "X")
        for (mat, s, dx) in (("RL_black", (0.03, 1.32, 0.24), 0.0), ("RL_yellow", (0.035, 1.25, 0.17), 0.006)):
            hx, hy, hz = s[0] / 2, s[1] / 2, s[2] / 2
            cs = [Vector((x, y, z)) for x in (-hx, hx) for y in (-hy, hy) for z in (-hz, hz)]
            pts = [R @ c + Vector((0.09 + dx, 0, 3.55)) for c in cs]
            idx = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
            for f in idx:
                b.face([pts[k] for k in f], mat)
    # the board with two lamps (one lamp each way: front +X and back -X)
    b.box("RL_black", (0, 0, 2.95), (0.04, 1.05, 0.45))
    lamps = []
    for yy in (-0.33, 0.33):
        for fx in (1, -1):
            b.cyl("RL_black", (fx * 0.02, yy, 2.95), (fx * 0.2, yy, 3.02), 0.15, n=16, caps=False)     # the hood
            b.disc("RL_xlamp", (fx * 0.035, yy, 2.95), (fx, 0, 0), 0.13, n=18)
            lamps.append([round(fx * 0.04, 3), yy, 2.95, fx])
        b.cyl("RL_black", (0, yy, 2.95), (0, yy * 0.2, 2.95), 0.02, n=6)
    # the direction arrows' box and the bell (a small dome)
    b.box("RL_black", (0, 0, 2.55), (0.06, 0.55, 0.2))
    b.cyl("RL_black", (0, 0, 4.0), (0, 0, 4.12), 0.16, n=14, r2=0.06)
    o = b.to_object("SM_RL_XingPost")
    # the lamps' glowing faces (the game blinks them): a mesh of their own
    g = Builder()
    for (x, y, z, fx) in lamps:
        g.disc("RL_xglow", (x + fx * 0.004, y, z), (fx, 0, 0), 0.125, n=18)
    gl = g.to_object("SM_RL_XingGlow")
    return [o, gl], lamps


def crossing_gate():
    """The barrier's mechanism box (origin on the ground) and its arm (origin on the hinge, the arm along +Y, black and
    yellow stripes, a red reflector)."""
    b = Builder()
    b.box("RL_yellow", (0, 0, 0.55), (0.35, 0.35, 1.1))
    b.box("RL_black", (0, 0, 1.12), (0.4, 0.4, 0.05))
    b.box("RL_concrete", (0, 0, -0.1), (0.6, 0.6, 0.3))
    b.cyl("RL_black", (0, 0, 0.85), (0.25, 0, 0.85), 0.08, n=12)
    box = b.to_object("SM_RL_XingGateBox")
    a = Builder()
    n = 10
    ln = 4.6
    for i in range(n):
        y0 = 0.25 + i * (ln / n)
        a.box("RL_yellow" if i % 2 == 0 else "RL_black", (0, y0 + ln / n / 2, 0), (0.06, ln / n, 0.09))
    a.box("RL_black", (0, 0.05, 0), (0.12, 0.5, 0.18))   # the counterweight's side
    a.box("RL_under", (0, -0.25, 0), (0.116, 0.3, 0.25))
    a.cyl("RL_tail", (0.035, ln - 0.3, 0), (0.05, ln - 0.3, 0), 0.04, n=10)
    arm = a.to_object("SM_RL_XingArm")
    return [box, arm]


def shelter():
    """The halt's little wooden shelter (machiaishitsu of a Showa country halt): four posts with knee braces under a
    corrugated tin roof that leans back to a gutter and a downpipe, the back and the sides clad in lapped weatherboard
    (shitamiita) held by battens, a small window in each side, a slatted bench on brackets with a backrest rail, a
    framed timetable board on the back wall. Origin on the deck, open toward +Y (the track), 3.2 m long (X), 1.5 m
    deep; the roof overhangs the open front by 0.4 m. One shelter's own materials: wood, dark wood, tin, white."""
    b = Builder()
    w, d = 3.2, 1.5
    hf, hb = 2.52, 2.20                 # the plates' tops at the front and the back
    px = w / 2 - 0.06
    yf, yb = -0.06, -d + 0.06            # the post lines
    k = (hf - hb) / (yf - yb)            # the roof's rise per metre toward the front

    def roof_z(y):
        return hb + (y - yb) * k

    # posts, plates, the side rails under the roof
    for x in (-px, px):
        b.box("RL_wood_dark", (x, yf, (hf - 0.01) / 2), (0.11, 0.11, hf - 0.01))
        b.box("RL_wood_dark", (x, yb, (hb - 0.01) / 2), (0.11, 0.11, hb - 0.01))
    b.box("RL_wood_dark", (0, yb, (hb - 0.01) / 2), (0.10, 0.10, hb - 0.01))
    b.box("RL_wood_dark", (0, yf, hf - 0.08), (w + 0.04, 0.12, 0.16))
    b.box("RL_wood_dark", (0, yb, hb - 0.08), (w + 0.04, 0.12, 0.16))
    tilt = math.atan(k)
    for x in (-px, px):
        yc = (yf + yb) / 2
        b.obox("RL_wood_dark", (x, yc, roof_z(yc) - 0.10), (0, 1, k), (1, 0, 0), (0, -k, 1),
               (abs(yf - yb) / math.cos(tilt) + 0.1, 0.10, 0.12))
    # knee braces from the front posts to the plate
    for x, sx in ((-px, 1), (px, -1)):
        b.obox("RL_wood_dark", (x + sx * 0.22, yf, hf - 0.38), (sx, 0, 1), (0, 1, 0), (-sx, 0, 1), (0.62, 0.08, 0.07))
    # rafters and the corrugated tin over them
    y0, y1 = 0.40, -d - 0.22
    for i in range(6):
        x = -w / 2 + 0.05 + i * (w - 0.1) / 5
        yc = (y0 + y1) / 2
        b.obox("RL_wood", (x, yc, roof_z(yc) + 0.035), (0, 1, k), (1, 0, 0), (0, -k, 1),
               ((y0 - y1) / math.cos(tilt), 0.06, 0.09))
    pitch, amp, seg = 0.076, 0.011, 6
    xs0, xs1 = -w / 2 - 0.16, w / 2 + 0.16
    n = int((xs1 - xs0) / pitch)
    zt = 0.085                           # the sheet's underside over the roof line
    for j in range(n * seg):
        xa = xs0 + j * pitch / seg
        xb = xs0 + (j + 1) * pitch / seg
        za = amp * math.cos(2 * math.pi * (xa - xs0) / pitch)
        zb = amp * math.cos(2 * math.pi * (xb - xs0) / pitch)
        p = [(xa, y1, roof_z(y1) + zt + za), (xb, y1, roof_z(y1) + zt + zb),
             (xb, y0, roof_z(y0) + zt + zb), (xa, y0, roof_z(y0) + zt + za)]
        b.face(p, "RL_tin")
        q = [(x, y, z - 0.004) for x, y, z in p]
        b.face([q[0], q[3], q[2], q[1]], "RL_tin")
    for yy in (y0, y1):
        pts = []
        for j in range(n * seg + 1):
            xa = xs0 + j * pitch / seg
            pts.append((xa, yy, roof_z(yy) + zt + amp * math.cos(2 * math.pi * (xa - xs0) / pitch)))
        for j in range(n * seg):
            a, c = pts[j], pts[j + 1]
            f = [a, c, (c[0], c[1], c[2] - 0.004), (a[0], a[1], a[2] - 0.004)]
            b.face(f if yy == y0 else list(reversed(f)), "RL_tin")
    # the front fascia and the barge boards along the slope
    b.box("RL_wood", (0, y0 - 0.01, roof_z(y0) + 0.02), (xs1 - xs0 + 0.04, 0.025, 0.15))
    for x in (xs0 - 0.012, xs1 + 0.012):
        yc = (y0 + y1) / 2
        b.obox("RL_wood", (x, yc, roof_z(yc) + 0.02), (0, 1, k), (1, 0, 0), (0, -k, 1),
               ((y0 - y1) / math.cos(tilt) + 0.02, 0.025, 0.15))
    # the gutter along the low edge and its downpipe to the deck
    gz = roof_z(y1) - 0.02
    b.cyl("RL_tin", (xs0, y1 - 0.06, gz), (xs1, y1 - 0.06, gz), 0.055, n=10)
    b.cyl("RL_tin", (xs1 - 0.15, y1 - 0.06, gz), (xs1 - 0.15, y1 - 0.06, 0.12), 0.035, n=8)
    b.cyl("RL_tin", (xs1 - 0.15, y1 - 0.06, 0.12), (xs1 - 0.15, y1 + 0.08, 0.03), 0.035, n=8)

    # weatherboard: lapped boards 21 cm, each leaning out 5 degrees; battens over them on the outside
    def clad(x0, x1, y, out, ztop_at, windows=()):
        """Boards along X (or along Y when x0 is a tuple: a side wall at x = x0[0] from y = x1[0] to x1[1])."""
        z, row = 0.02, 0
        while True:
            ztop = z + 0.21
            e = 0.004 * (row % 2)        # every other row a hair shorter: the lapped ends never coincide
            row += 1
            side = isinstance(x0, tuple)
            if side:
                xw, (ya, yb2) = x0[0], x1
                lo, hi = min(ya, yb2), max(ya, yb2)
                spans = [(lo, hi)]
            else:
                spans = [(x0, x1)]
            for wa, wb, wz0, wz1 in windows:
                if ztop > wz0 and z < wz1:
                    spans = [s for sp in spans for s in ((sp[0], wa), (wb, sp[1])) if s[1] - s[0] > 0.02]
            for a, c in spans:
                a, c = a + e, c - e
                zz = min(ztop, ztop_at((a + c) / 2))
                if zz - z < 0.04:
                    continue
                h = zz - z
                if side:
                    b.obox("RL_wood", (xw + out * 0.012, (a + c) / 2, z + h / 2), (0, 1, 0), (1, 0, 0),
                           (out * math.sin(0.09), 0, 1), (c - a, 0.022, h + 0.02))
                else:
                    b.obox("RL_wood", ((a + c) / 2, y + out * 0.012, z + h / 2), (1, 0, 0), (0, 1, 0),
                           (0, out * math.sin(0.09), 1), (c - a, 0.022, h + 0.02))
            z = ztop
            if z > ztop_at(0 if not isinstance(x0, tuple) else (x1[0] + x1[1]) / 2) - 0.02:
                break

    clad(-px + 0.055, px - 0.055, yb, -1, lambda u: hb - 0.16)
    for xside, sgn in ((-px, -1), (px, 1)):
        win = [(-1.0, -0.55, 1.25, 1.75)]
        clad((xside,), (yb + 0.055, yf - 0.055), None, sgn, lambda u: roof_z(u) - 0.16, win)
        # a sloping head board under the side rail, closing the cladding's stepped top
        yc = (yf + yb) / 2
        b.obox("RL_wood", (xside + sgn * 0.048, yc, roof_z(yc) - 0.27), (0, 1, k), (1, 0, 0), (0, -k, 1),
               (abs(yf - yb) / math.cos(tilt) - 0.12, 0.022, 0.26))
        # the window's frame: sill, head, jambs; a cross bar
        wy0, wy1, wz0, wz1 = win[0]
        for zz in (wz0, wz1):
            b.box("RL_wood_dark", (xside, (wy0 + wy1) / 2, zz), (0.10, wy1 - wy0 + 0.12, 0.05))
        for yy in (wy0, wy1):
            b.box("RL_wood_dark", (xside, yy, (wz0 + wz1) / 2), (0.10, 0.05, wz1 - wz0))
        b.box("RL_wood_dark", (xside, (wy0 + wy1) / 2, (wz0 + wz1) / 2), (0.05, 0.035, wz1 - wz0))
    for x in (-0.95, -0.48, 0.48, 0.95):
        b.box("RL_wood_dark", (x, yb - 0.045, (hb - 0.16) / 2 + 0.01), (0.05, 0.022, hb - 0.18))
    # the inside: a rail along the back (the cladding's nailer) and the bench
    b.box("RL_wood_dark", (0, yb + 0.07, 1.02), (w - 0.25, 0.04, 0.09))
    for x in (-1.1, 0.0, 1.1):
        # the bracket: a leg and an arm under the seat back to the wall
        b.box("RL_wood_dark", (x, -d + 0.52, 0.2), (0.06, 0.06, 0.40))
        b.box("RL_wood_dark", (x, -d + 0.31, 0.385), (0.05, 0.40, 0.05))
    for i in range(4):
        b.box("RL_wood", (0, -d + 0.15 + i * 0.105, 0.43), (w - 0.36, 0.085, 0.03))
    for zz in (0.72, 0.86):
        b.box("RL_wood", (0, yb + 0.115, zz), (w - 0.36, 0.03, 0.09))
    # the timetable board on the back wall, framed, its rows ruled (the words are the game's)
    tx, tz = 0.95, 1.62
    b.box("RL_wood_dark", (tx, yb + 0.11, tz), (0.64, 0.025, 0.50))
    b.box("RL_white", (tx, yb + 0.125, tz), (0.56, 0.008, 0.42))
    for i in range(5):
        b.box("RL_wood_dark", (tx, yb + 0.13, tz + 0.15 - i * 0.07), (0.50, 0.004, 0.006))
    return b.to_object("SM_RL_Shelter")


def nameboard():
    """A Japanese halt's nameboard: a white board (2.2 x 0.75 m) on two posts; the names go on it in the game (a
    widget per language). Origin on the deck, the board's face toward +Y."""
    b = Builder()
    for x in (-0.95, 0.95):
        # square posts (as the railing's), a cap, a black foot band against the deck's dirt
        b.box("RL_white", (x, -0.06, 1.15), (0.08, 0.07, 2.06))
        b.box("RL_white", (x, -0.06, 2.195), (0.10, 0.09, 0.03))
        b.box("RL_black", (x, -0.06, 0.06), (0.09, 0.08, 0.12))
    b.box("RL_white", (0, 0, 1.75), (2.3, 0.05, 0.8))
    b.box("RL_black", (0, 0.027, 1.4), (2.2, 0.002, 0.012))
    # a slim black frame round the board, outside the widget's face (2.18 x 0.74 m)
    for z in (1.335, 2.165):
        b.box("RL_black", (0, 0, z), (2.36, 0.064, 0.03))
    for x in (-1.165, 1.165):
        b.box("RL_black", (x, 0, 1.75), (0.03, 0.064, 0.80))
    return b.to_object("SM_RL_NameBoard")


def mast():
    """A catenary mast: a tapering concrete pole (origin at the rail head's level beside the track, 3.5 m sunk into
    the bank), a steel cantilever reaching over the track (-Y) with insulators and the contact wire's holder at
    5.3 m over the rail."""
    b = Builder()
    b.cyl("RL_concrete", (0, 0, -3.5), (0, 0, 7.2), 0.17, n=10, r2=0.11)
    b.cyl("RL_steel", (0, 0, 6.6), (0, -3.2, 6.25), 0.035, n=6)
    b.cyl("RL_steel", (0, 0, 5.75), (0, -3.2, 5.75), 0.04, n=6)
    b.cyl("RL_steel", (0, -0.25, 6.55), (0, -0.25, 5.75), 0.025, n=6)
    for yy in (-0.25, -3.15):
        b.cyl("RL_insulator", (0, yy, 5.85), (0, yy, 5.6), 0.05, n=8)
    b.cyl("RL_steel", (0, -2.9, 5.75), (0, -2.9, 5.32), 0.012, n=6)
    return b.to_object("SM_RL_Mast")


def sleeper():
    b = Builder()
    b.box("RL_wood_dark", (0, 0, -0.07), (0.22, 2.1, 0.14))
    return b.to_object("SM_RL_Sleeper")


def island():
    """The island's ground (map metres -> the island's own frame: origin at its centre at sea level, X west, Y north
    in map terms; the game places it), from tools/railway.py's island_height, 2 m grid; sand, wet sand, turf, rock by
    height and slope."""
    import railway as RW
    src = RW.load()
    isl = src["island"]
    sea = -43.0
    cx, cy = isl["x"], isl["y"]
    rx, ry = isl["rx"] * 1.3, isl["ry"] * 1.3
    step = 1.25
    nx, ny = int(2 * rx / step) + 1, int(2 * ry / step) + 1
    H = {}
    for j in range(ny):
        for i in range(nx):
            x, y = cx - rx + i * step, cy - ry + j * step
            h = RW.island_height(src, x, y)
            H[(i, j)] = (h if h is not None else sea - 3.5) - sea
    bm = bmesh.new()
    V = {}
    for (i, j), h in H.items():
        # map (x west, y north) -> Blender (x, -y) as the rest of the project (UE gets x, -(-y)) = map y
        V[(i, j)] = bm.verts.new(((-rx + i * step), -(-ry + j * step), h))
    mats = ["RL_sand", "RL_wetsand", "RL_grass", "RL_rock"]
    for j in range(ny - 1):
        for i in range(nx - 1):
            hs = [H[(i, j)], H[(i + 1, j)], H[(i + 1, j + 1)], H[(i, j + 1)]]
            if max(hs) < -3.0:
                continue
            f = bm.faces.new([V[(i, j)], V[(i, j + 1)], V[(i + 1, j + 1)], V[(i + 1, j)]])
            hm = sum(hs) / 4
            slope = (max(hs) - min(hs)) / step
            # the seed's rocky west knoll and steep bits are rock, the crown turf, the rim wet and dry sand
            k = 3 if slope > 0.55 else (2 if hm > 1.9 else (0 if hm > 0.2 else 1))
            f.material_index = k
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for f in bm.faces:
        if f.normal.z < 0:          # an open sheet: make sure it faces the sky
            f.normal_flip()
    # UVs in metres over the plan (the game tiles its textures by the metre)
    uv = bm.loops.layers.uv.new("UVMap")
    for f in bm.faces:
        for lp in f.loops:
            lp[uv].uv = (lp.vert.co.x, lp.vert.co.y)
    me = bpy.data.meshes.new("SM_RL_Island")
    bm.to_mesh(me)
    bm.free()
    for m in mats:
        me.materials.append(material(m))
    for p in me.polygons:
        p.use_smooth = True
    o = bpy.data.objects.new("SM_RL_Island", me)
    bpy.context.scene.collection.objects.link(o)
    return o


def bake_ao(o, occluders, reach=0.55, rays=24, skip=("RL_lamp", "ad_atlas", "RL_glass")):
    """Ambient occlusion baked into the mesh's face-corner colour (exported as COLOR_0; the game's M_TR_Surface
    multiplies its base colour by it where VertexAO = 1, the train's inside: the dust under the benches, the dark
    seams, the corners). The car moves, so it is out of Lumen and its inside casts no shadows: without this the inside
    reads flat. Rays from each corner (a little inside its face) over the hemisphere, against the car's own pieces."""
    from mathutils.bvhtree import BVHTree
    verts, polys = [], []
    for oc in occluders:
        mw = oc.matrix_world
        base = len(verts)
        verts += [mw @ v.co for v in oc.data.vertices]
        names = [m.name for m in oc.data.materials]
        polys += [[base + i for i in p.vertices] for p in oc.data.polygons
                  if not (names and names[p.material_index] in ("RL_glass",))]
    bvh = BVHTree.FromPolygons(verts, polys, epsilon=0.0)
    # a fixed cosine-weighted hemisphere (golden spiral), the same on every build
    dirs = []
    for i in range(rays):
        r = math.sqrt((i + 0.5) / rays)
        a = i * 2.399963
        dirs.append(Vector((r * math.cos(a), r * math.sin(a), math.sqrt(max(0.0, 1 - r * r)))))
    me = o.data
    attr = me.color_attributes.new("Col", "BYTE_COLOR", "CORNER")
    names = [m.name for m in me.materials]
    mw = o.matrix_world
    cache = {}
    for p in me.polygons:
        n = (mw.to_3x3() @ p.normal).normalized()
        c = mw @ p.center
        basis = n.to_track_quat("Z", "Y").to_matrix()
        for li in p.loop_indices:
            if names[p.material_index] in skip:
                attr.data[li].color = (1, 1, 1, 1)
                continue
            v = mw @ me.vertices[me.loops[li].vertex_index].co
            key = (round(v.x, 3), round(v.y, 3), round(v.z, 3), round(n.x, 2), round(n.y, 2), round(n.z, 2))
            if key not in cache:
                start = v + (c - v) * 0.04 + n * 0.004
                occ = 0.0
                for d in dirs:
                    hit = bvh.ray_cast(start, basis @ d, reach)
                    if hit[0] is not None:
                        occ += 1.0 - (hit[3] / reach) ** 0.5
                ao = 1.0 - 0.85 * occ / rays
                cache[key] = max(0.3, min(1.0, ao))
            a = cache[key]
            attr.data[li].color = (a, a, a, 1.0)
    me.color_attributes.active_color = attr
    return attr


def lin(v):
    """A vertex-colour value as the game's material reads it (the bytes) -> what Blender's colour attribute takes (linear:
    the glTF carries linear, the engine packs it back to sRGB bytes)."""
    return srgb_to_lin(max(0.0, min(1.0, v)))


def shelter_weather(mat, p, n):
    """The shelter's weathering (unreal/scripts/railway_weather_hlsl.py channels, white = untouched): (shade factor,
    1 - rust, 1 - wear, 1 - deposits) by where a corner sits (origin on the deck, the open front +Y, the back -1.5 m)."""
    g = b = a = 1.0
    r = 1.0
    up = n.z > 0.5
    if mat == "RL_tin":
        # rust weeping down the corrugations to the gutter at the back, the paint worn to grey, the gulls on it
        t = max(0.0, min(1.0, (0.40 - p.y) / 2.1))
        g = 0.75 - 0.4 * t if p.z > 1.9 else 0.4
        b = 0.72
        a = 0.45 if up else 1.0
        if p.z < 1.9:
            r = 0.7 if p.z < 0.4 else 0.9          # the downpipe's foot
    elif mat == "RL_wood":
        if p.z < 0.32:
            r, g = 0.68, 0.78                      # splashes off the deck along the bottom boards
        if up and 0.40 < p.z < 0.47:
            b = 0.55                               # the bench's slats rubbed pale where people sit
        elif 0.68 < p.z < 0.92 and p.y < -1.2:
            b = 0.7                                # the backrest rails
        if up and p.z > 2.0:
            a = 0.6
    elif mat == "RL_wood_dark":
        if p.z < 0.25:
            r, g = 0.6, 0.6                        # the posts' feet
        elif p.z > 2.0:
            g = 0.62                               # the plates' and the braces' bolts
        if up and 1.2 < p.z < 1.8:
            a, g = 0.8, 0.7                        # the window sills
        b = 0.92
    elif mat == "RL_white":
        b = 0.75
        g = 0.7 if p.z < 1.45 else 0.9             # the timetable's pins rusting at its foot
        r = 0.93
    return r, g, b, a


def nameboard_weather(mat, p, n):
    """The nameboard's (the board's face is under the game's widget: the posts, the frame and the caps show)."""
    g = b = a = 1.0
    r = 1.0
    up = n.z > 0.5
    if mat == "RL_white":
        if p.z < 0.35:
            r, g = 0.66, 0.6                       # the posts' feet over the black band
        elif p.z > 2.1:
            g = 0.6                                # under the caps
        b = 0.7 if abs(p.x) > 1.0 or p.z > 2.1 else 0.86
        a = 0.4 if up and p.z > 2.15 else 1.0      # the caps: the gulls' perch
    elif mat == "RL_black":
        g, b = 0.5, 0.72
        a = 0.55 if up else 1.0
        if p.z < 0.2:
            r = 0.7
    return r, g, b, a


def weather_colours(o, rule, ao_floor=0.5):
    """The halt pieces' vertex colour: the baked shade (bake_ao) times the rule's grime in R, its G B A (M_RL_Weather
    reads them; the game puts the piece's RL_* paints on that master, RailMaterials.cpp Weather)."""
    attr = bake_ao(o, [o], reach=0.4, rays=16, skip=())
    me = o.data
    names = [m.name for m in me.materials]
    for poly in me.polygons:
        mat = names[poly.material_index]
        for li in poly.loop_indices:
            v = me.vertices[me.loops[li].vertex_index].co
            ao = max(ao_floor, attr.data[li].color[0])
            r, g, b, a = rule(mat, v, poly.normal)
            attr.data[li].color = (lin(ao * r), lin(g), lin(b), a)
    return attr


def clear():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)


def preview(objs, out_dir, cycles=False, only_inside=False):
    """Quick renders of the car from outside and inside (for docs and checking): EEVEE, or Cycles on the CPU with
    --cycles (a machine without a GPU). Inside: a seated passenger's eye across, along to the cab and back to the
    gangway end, a rack close up, the ceiling, the aisle; a low sun through the windows; the baked shade shown."""
    os.makedirs(out_dir, exist_ok=True)
    scn = bpy.context.scene
    if cycles:
        scn.render.engine = "CYCLES"
        scn.cycles.device = "CPU"
        scn.cycles.samples = 32
        scn.cycles.use_denoising = True
    else:
        scn.render.engine = "BLENDER_EEVEE" if "BLENDER_EEVEE" in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items] else "BLENDER_EEVEE_NEXT"
    scn.render.resolution_x, scn.render.resolution_y = 1280, 720
    scn.render.image_settings.file_format = "JPEG"
    scn.render.image_settings.quality = 88
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.6, 0.7, 0.8, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 1.0
    scn.world = world
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3.5
    sun.rotation_euler = Vector((-0.25, -0.7, -0.55)).normalized().to_track_quat("-Z", "Y").to_euler()
    scn.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scn.collection.objects.link(cam)
    scn.camera = cam
    shown = {o.name for o in objs}
    temp = []
    for o in bpy.data.objects:
        if o.type == "MESH":
            o.hide_render = o.name not in shown
            if "Col" not in o.data.color_attributes:
                a = o.data.color_attributes.new("Col", "BYTE_COLOR", "CORNER")
                for d in a.data:
                    d.color = (1, 1, 1, 1)
                temp.append(o)
    # the baked shade into every material's base colour, for the renders only (undone below: the export's materials
    # keep their plain base colours)
    added = []
    for m in bpy.data.materials:
        if not m.node_tree or m.name in ("RL_lamp", "ad_atlas"):
            continue
        nt = m.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        if not bsdf:
            continue
        ca = nt.nodes.new("ShaderNodeVertexColor")
        ca.layer_name = "Col"
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.blend_type = "MULTIPLY"
        mix.inputs["Factor"].default_value = 1.0
        src = bsdf.inputs["Base Color"].links[0].from_socket if bsdf.inputs["Base Color"].links else None
        if src is not None:
            nt.links.new(src, mix.inputs["A"])
        else:
            mix.inputs["A"].default_value = bsdf.inputs["Base Color"].default_value
        nt.links.new(ca.outputs["Color"], mix.inputs["B"])
        nt.links.new(mix.outputs["Result"], bsdf.inputs["Base Color"])
        added.append((nt, bsdf, src, ca, mix))
    def shot(name, loc, look, lens=30):
        cam.location = loc
        d = Vector(look) - Vector(loc)
        cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
        cam.data.lens = lens
        scn.render.filepath = os.path.join(out_dir, name + ".jpg")
        bpy.ops.render.render(write_still=True)
    if not only_inside:
        shot("car_front", (14.0, -7.0, 2.6), (6.0, 0.0, 2.0))
        shot("car_side", (0.0, -14.0, 2.4), (0.0, 0.0, 2.2), lens=24)
    eye = (-1.0, -1.02, FLOOR_Z + 1.18)        # seated on the right bench between the doors (its seat at x ~-1)
    shot("seat_across", eye, (-1.0, 1.4, FLOOR_Z + 1.05), lens=20)
    shot("seat_to_cab", eye, (6.6, 0.25, FLOOR_Z + 1.1), lens=22)
    shot("seat_to_gangway", (1.0, 1.02, FLOOR_Z + 1.18), (-8.0, -0.2, FLOOR_Z + 1.1), lens=22)
    shot("rack", (0.6, -0.35, 2.75), (1.6, 1.25, 3.1), lens=24)
    shot("ceiling", (-0.5, -0.5, FLOOR_Z + 0.9), (2.5, 0.3, 3.85), lens=20)
    shot("aisle", (-6.5, 0.3, FLOOR_Z + 1.55), (4.0, -0.2, FLOOR_Z + 0.9), lens=18)
    for o in temp:
        o.data.color_attributes.remove(o.data.color_attributes["Col"])
    for nt, bsdf, src, ca, mix in added:
        nt.nodes.remove(mix)
        nt.nodes.remove(ca)
        if src is not None:
            nt.links.new(src, bsdf.inputs["Base Color"])


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    prev = argv[argv.index("--preview") + 1] if "--preview" in argv else None
    cycles, only_inside = "--cycles" in argv, "--inside" in argv
    clear()
    car = car_body()
    details = car_details()
    inside, seats, lamps = car_interior()
    bake_ao(inside, [car, inside])
    leaf = door_leaf()
    gang = gangway()
    bog = bogie()
    pan = pantograph()
    xpost, xlamps = crossing_post()
    xgate = crossing_gate()
    shel = shelter()
    nb = nameboard()
    weather_colours(shel, shelter_weather)
    weather_colours(nb, nameboard_weather)
    ms = mast()
    sl = sleeper()
    isl = island()
    # park the pieces apart (each keeps its own origin; the export uses their local frames)
    objs = [car, *details, inside, leaf, gang, bog, pan, *xpost, *xgate, shel, nb, ms, sl, isl]
    if prev:
        # a preview train: the bogies and the pantograph in place
        b1 = bog.copy(); b1.location = (5.6, 0, 0); scn = bpy.context.scene; scn.collection.objects.link(b1)
        b2 = bog.copy(); b2.location = (-5.6, 0, 0); scn.collection.objects.link(b2)
        p1 = pan.copy(); p1.location = (2.8, 0, ROOF_Z); scn.collection.objects.link(p1)
        lv = []
        for dx in DOOR_X:
            for side in (-1, 1):
                for e in (-1, 1):
                    l = leaf.copy(); l.location = (dx + e * DOOR_W / 4, side * (HALF_W - 0.03), FLOOR_Z)
                    l.rotation_euler = (0, 0, 0 if side > 0 else math.pi)
                    scn.collection.objects.link(l); lv.append(l)
        preview([car, *details, inside, b1, b2, p1] + lv[:4], prev, cycles, only_inside)
        for o in [b1, b2, p1] + lv:
            bpy.data.objects.remove(o, do_unlink=True)
    # glitch checks (blender/railway/kit_lint.py): the car as the game assembles it (body, glass, trim, inside, the
    # door leaves shut in their doorways), then every other piece on its own
    sys.path.insert(0, HERE)
    import kit_lint
    scn = bpy.context.scene
    shut = []
    for dx in DOOR_X:
        for side in (-1, 1):
            for e in (-1, 1):
                l = leaf.copy(); l.location = (dx + e * 0.31, side * (HALF_W - 0.03), FLOOR_Z)
                l.rotation_euler = (0, 0, 0 if side > 0 else math.pi)
                scn.collection.objects.link(l); shut.append(l)
    bpy.context.view_layer.update()
    problems = kit_lint.lint([car, *details, inside] + shut, "car")
    for o in shut:
        bpy.data.objects.remove(o, do_unlink=True)
    for o in [gang, bog, pan, *xpost, *xgate, shel, nb, ms, sl]:
        problems += kit_lint.lint([o], o.name)
    if "--strict" in argv and problems:
        raise SystemExit("RAILKIT: %d glitch findings (KITLINT lines above)" % len(problems))
    os.makedirs(os.path.dirname(OUT_GLB), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.location = (0, 0, 0)
        o.select_set(True)
    # no images in the file: the game puts its own textures on the tx_* and ad_* slots (the preview's are only for looking)
    bpy.ops.export_scene.gltf(filepath=OUT_GLB, use_selection=True, export_format="GLB", export_yup=True, export_apply=True,
                              export_image_format="NONE", export_vertex_color="ACTIVE", export_all_vertex_colors=False)
    kit = {
        "_doc": "Made by blender/railway/rail_kit.py; metres, the car's frame (X along it, +X its cab end, Y left, Z up from the rail head).",
        "car": {"length": L, "half_width": HALF_W, "floor": FLOOR_Z, "roof": ROOF_Z, "sill": SILL_Z,
                "doors": [{"x": dx, "width": DOOR_W, "top": DOOR_TOP} for dx in DOOR_X],
                "bogies": [-5.6, 5.6], "pantograph": [2.8, 0.0, ROOF_Z], "pantograph_up": 1.35,
                "headlamps": [[L / 2 + 0.1, -0.95, 1.55], [L / 2 + 0.1, 0.95, 1.55]],
                "taillamps": [[L / 2 + 0.06, -0.95, 1.86], [L / 2 + 0.06, 0.95, 1.86]],
                "sign": [L / 2 + 0.06, 0.0, 3.22],
                "lamps": lamps, "seats": seats, "seat_height": 0.42},
        "crossing": {"lamps": xlamps, "arm_hinge": [0.0, 0.25, 0.85], "arm_length": 4.85},
        "pieces": [o.name for o in objs],
    }
    with open(OUT_JSON, "w") as f:
        json.dump(kit, f, indent=1)
    print("RAILKIT: %d pieces, %d seats, %d lamps -> %s" % (len(objs), len(seats), len(lamps), OUT_GLB))
    for o in objs:
        print("RAILKIT  %-20s %6d tris" % (o.name, sum(len(p.vertices) - 2 for p in o.data.polygons)))


if __name__ == "__main__":
    main()
