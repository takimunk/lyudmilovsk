"""The stations' outsides dressed with real architecture: a mesh of its own laid over the vestibule's room in the
vestibule's own frame, so the room, its doors, its windows' panes and everything inside stay exactly as vestibules.py
made them (docs/transport.md, "Exteriors").

  Blender -b -P blender/transport/exteriors.py [-- style ...] [--preview <dir>]

Dima / the owner (2026-12-22): Aton seen from the club's alley was a plain white box. Now, in the town's 1960s seaside
modernism (the stations' ivory enamel, amber, concrete and mosaic; tools/transport_textures.py), round the room:
- a concrete plinth with a dark drip flashing over it (the damp line), stopped at the door;
- enamel pilasters in a steady rhythm (square columns at the corners), the bays between them faced in mosaic up to a
  concrete window sill;
- the ribbon window's glazing split by slim steel mullions set in its reveal (the panes stay vestibules.py's);
- the cornice: a concrete soffit, an amber fascia over the roof slab's edge, a low parapet and a concrete coping;
- the entrance: an amber door surround and a cantilevered concrete canopy with an amber edge over the door;
- a signboard on the face toward the approach (a dark field in an amber frame), where the game hangs the station's own
  name sign (SLyudStationSign: the string tables' words, never letters in a texture);
- four drainpipes with hopper heads, brackets and shoes at the corners.
Every surface is one of the game's tiled textures on metre UVs (slots TR_Tx_<Concrete|Enamel|Amber|Mosaic|Steel|Dark>,
KitMaterials -> tx_<name>), so the weathering is the textures' own (the concrete's stains, the enamel's wear).

Writes design/transport/game/SM_TR_Exterior_<Style>.glb (pack.py packs it with the kit) and
Content/Transport/exteriors.json (UE cm in the vestibule's frame: mesh, tris, the sign's place). The game
(LyudStationBuild.cpp, PlaceVestibule) puts the mesh on the vestibule's frame and the name sign on the board.
Frame: Blender (x, y, z) m -> Unreal (x*100, -y*100, z*100), as vestibules.py.

--preview <dir>: Cycles pictures before (the room as it was: its shell from vestibules.json's numbers) and after.
"""
import bpy  # noqa: I001 (first: with pip's bpy, bmesh comes with it)
import bmesh
import json
import math
import os
import sys
from mathutils import Matrix, Vector

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "design", "transport", "game")
VEST = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "Transport", "vestibules.json")
JSON = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "Transport", "exteriors.json")
TEXTURES = os.path.join(ROOT, "design", "transport", "textures")

# The room as vestibules.py builds it (its STYLES "wing": a box room_half, 20 cm walls, the ceiling, the ribbon of
# windows, the roof slab R + 0.15 over min(room_half)); checked against vestibules.json below.
STYLES = {
    "wing": {"room_half": (4.95, 4.1), "wall": 0.2, "height": 3.6, "roof_t": 0.18, "ribbon": (2.55, 3.3),
             # the face toward the way in from the club's alley (the line's back end, where the turn wheel is)
             "approach": "-x"},
}
DOOR_W, DOOR_H = 1.64, 2.33          # tools/character_standard.py door_hole_for("Double"); checked against the json
SLOTS = ["TR_Tx_Concrete", "TR_Tx_Enamel", "TR_Tx_Amber", "TR_Tx_Mosaic", "TR_Tx_Steel", "TR_Tx_Dark"]
CON, ENA, AMB, MOS, STL, DRK = range(len(SLOTS))
PREVIEW_COL = {"TR_Tx_Concrete": (0.6, 0.6, 0.58), "TR_Tx_Enamel": (0.9, 0.87, 0.8), "TR_Tx_Amber": (0.85, 0.5, 0.15),
               "TR_Tx_Mosaic": (0.5, 0.45, 0.6), "TR_Tx_Steel": (0.75, 0.76, 0.78), "TR_Tx_Dark": (0.18, 0.19, 0.21)}
TEX_OF = {"TR_Tx_Concrete": ("concrete", 2.4), "TR_Tx_Enamel": ("enamel", 2.4), "TR_Tx_Amber": ("amber", 1.0),
          "TR_Tx_Mosaic": ("mosaic", 0.8), "TR_Tx_Steel": ("steel", 1.0), "TR_Tx_Dark": ("steel", 1.0)}
TRI_BUDGET = 6000


def log(*a):
    print("EXTERIOR", *a, flush=True)


# --- geometry ------------------------------------------------------------------------------------------------------

def box(bm, centre, size, mi, rot=None):
    """A closed box (size x, y, z) at centre, turned by the 3x3 matrix rot."""
    r = rot or Matrix.Identity(3)
    h = Vector(size) / 2
    cs = [centre + r @ Vector((sx * h.x, sy * h.y, sz * h.z)) for sz in (-1, 1) for sy in (-1, 1) for sx in (-1, 1)]
    v = [bm.verts.new(c) for c in cs]
    for ids in ((0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)):
        f = bm.faces.new([v[i] for i in ids])
        f.material_index = mi


def rod(bm, a, b, r, mi, n=8):
    """An n-sided pipe from a to b, capped."""
    d = b - a
    x = d.normalized()
    up = Vector((0, 0, 1)) if abs(x.z) < 0.95 else Vector((1, 0, 0))
    u = up.cross(x).normalized()
    w = x.cross(u)
    ring = lambda c: [bm.verts.new(c + (u * math.cos(2 * math.pi * (i + 0.5) / n) + w * math.sin(2 * math.pi * (i + 0.5) / n)) * r)
                      for i in range(n)]
    ra, rb = ring(a), ring(b)
    for i in range(n):
        j = (i + 1) % n
        f = bm.faces.new((ra[i], ra[j], rb[j], rb[i]))
        f.material_index = mi
    for vs in (ra[::-1], rb):
        f = bm.faces.new(vs)
        f.material_index = mi


class Walls:
    """The room's four outer faces. A wall's frame: u along it (counterclockwise seen from above), o out from its outer
    face, z up from the terrace."""

    def __init__(self, rc, hx, hy):
        self.rc, self.h = rc, {"+x": (hx, hy), "-x": (hx, hy), "+y": (hy, hx), "-y": (hy, hx)}
        self.n = {"+x": Vector((1, 0, 0)), "-x": Vector((-1, 0, 0)), "+y": Vector((0, 1, 0)), "-y": Vector((0, -1, 0))}

    def frame(self, s):
        n = self.n[s]
        t = Vector((-n.y, n.x, 0))
        return n, t, self.h[s][0], self.h[s][1]      # normal, tangent, distance of the outer face, half length

    def box(self, bm, s, u0, u1, o0, o1, z0, z1, mi):
        n, t, d, _ = self.frame(s)
        c = self.rc + t * ((u0 + u1) / 2) + n * (d + (o0 + o1) / 2) + Vector((0, 0, (z0 + z1) / 2))
        rot = Matrix((t, n, Vector((0, 0, 1)))).transposed()
        box(bm, c, (u1 - u0, o1 - o0, z1 - z0), mi, rot)

    def at(self, s, u, o, z):
        n, t, d, _ = self.frame(s)
        return self.rc + t * u + n * (d + o) + Vector((0, 0, z))

    def ring(self, bm, o0, o1, z0, z1, mi, skip=None):
        """A band round the room between offsets o0..o1: the x walls run over the corners, the y walls stop at them
        (no two boxes share a face). skip(s) -> [(u0, u1)] gaps (the door)."""
        for s in ("+x", "-x", "+y", "-y"):
            _, _, _, half = self.frame(s)
            ext = half + (o1 if s[1] == "x" else o0)
            runs = [(-ext, ext)]
            for g0, g1 in (skip(s) if skip else []):
                runs = [r for a, b in runs for r in ((a, min(b, g0)), (max(a, g1), b)) if r[1] - r[0] > 0.01]
            for a, b in runs:
                self.box(bm, s, a, b, o0, o1, z0, z1, mi)


def build(style, cfg, vest):
    hx, hy = cfg["room_half"]
    W_, H = cfg["wall"], cfg["height"]
    room = vest["room"]
    rc = Vector((room["centre"][0] / 100.0, -room["centre"][1] / 100.0, 0.0))
    # the json's checks: the room's y range and height, the door on the +y (Blender) wall's inner face, its hole
    by = sorted(-v / 100.0 for v in (room["box"][0][1], room["box"][1][1]))
    assert abs((by[1] - by[0]) / 2 - hy) < 0.03 and abs(room["height"] / 100.0 - H) < 0.03, (by, room["height"])
    door = vest["doors"][0]
    dp = Vector((door["at"][0] / 100.0, -door["at"][1] / 100.0, 0.0))
    assert abs(dp.y - (rc.y + hy - W_)) < 0.03 and abs(door["hole"][0] / 100.0 - DOOR_W) < 0.02, (dp, door)
    door_side, door_u = "+y", -(dp.x - rc.x)        # +y wall's tangent is -x
    walls = Walls(rc, hx, hy)
    bm = bmesh.new()
    app = cfg["approach"]
    R = min(hx, hy)
    roof_over = {s: (walls.h[s][0]) * ((R + 0.15) / R) - walls.h[s][0] for s in walls.h}   # vestibules.py's slab

    # the door's zone: the surround's outer edge
    d_half = DOOR_W / 2
    jamb0, jamb1 = d_half + 0.04, d_half + 0.16
    door_gap = lambda s: [(door_u - jamb1, door_u + jamb1)] if s == door_side else []

    # 1. the plinth, its drip flashing
    walls.ring(bm, -0.02, 0.07, 0.0, 0.45, CON, door_gap)
    walls.ring(bm, -0.02, 0.10, 0.45, 0.48, DRK, door_gap)

    # 2. pilasters: per wall their middles (the corner columns are the x walls'), the bays between
    def pilasters(s):
        _, _, _, half = walls.frame(s)
        if s == door_side:
            ps = [door_u - 1.15, door_u + 1.15, -(half - 1.05), half - 1.05]
        elif s == app:
            ps = [-2.05, 2.05]                      # a wide middle bay for the signboard
        elif s[1] == "x":
            ps = [-1.4, 1.4]
        else:
            ps = [-3.0, -1.0, 1.0, 3.0]
        return sorted(ps)
    PW = 0.18
    for s in ("+x", "-x", "+y", "-y"):
        _, _, _, half = walls.frame(s)
        ps = pilasters(s)
        for u in ps:
            walls.box(bm, s, u - PW / 2, u + PW / 2, -0.03, 0.20, 0.48, 3.50, ENA)
        if s[1] == "x":
            for sg in (-1, 1):                      # the corner columns, over the y walls' ends
                walls.box(bm, s, *sorted((sg * (half - 0.02), sg * (half + 0.20))), -0.03, 0.20, 0.48, 3.50, ENA)
        # the bays: edges between corner columns / pilasters
        inner = half - 0.02                          # every wall's bays stop at the corner columns' faces
        edges = [-inner] + [e for u in ps for e in (u - PW / 2, u + PW / 2)] + [inner]
        bays = [(edges[i], edges[i + 1]) for i in range(0, len(edges), 2)]
        for a, b in bays:
            if s == door_side and a < door_u + jamb1 and b > door_u - jamb1:
                continue                             # the door's bay: the surround and the wall
            if s == app and a < 0 < b:
                # the signboard's bay: mosaic under, the board over it
                walls.box(bm, s, a, b, -0.02, 0.025, 0.48, 1.72, MOS)
                walls.box(bm, s, a, b, -0.035, 0.07, 1.72, 2.42, AMB)            # the board's frame
                walls.box(bm, s, a + 0.05, b - 0.05, 0.07, 0.085, 1.77, 2.37, DRK)  # its field
                continue
            walls.box(bm, s, a, b, -0.02, 0.025, 0.48, 2.42, MOS)

    # 3. the window sill under the ribbon (concrete, a drip under its nose)
    walls.ring(bm, -0.01, 0.13, 2.42, 2.52, CON)
    # 4. mullions in the ribbon's reveal (panes at the wall's middle, o = -W/2), every bay split to lites <= 0.9 m
    z0, z1 = cfg["ribbon"]
    for s in ("+x", "-x", "+y", "-y"):
        _, _, _, half = walls.frame(s)
        lim = half - 0.4                             # vestibules.py: the ribbon is 2 * half - 0.8 long
        stops = sorted([-lim] + [u for u in pilasters(s) if -lim < u < lim] + [lim])
        for a, b in zip(stops, stops[1:]):
            n = max(1, math.ceil((b - a) / 0.9))
            for k in range(1, n):
                u = a + (b - a) * k / n
                walls.box(bm, s, u - 0.025, u + 0.025, -W_ / 2 + 0.015, 0.03, z0, z1 - 0.04, STL)
        # the transom bar: a steel head in the reveal
        walls.box(bm, s, -lim, lim, -W_ / 2 + 0.015, 0.02, z1 - 0.04, z1, STL)

    # 5. the cornice: soffit, amber fascia over the roof slab's edge, the parapet on the roof, the coping
    fo = max(roof_over.values()) + 0.04
    walls.ring(bm, -0.02, fo + 0.08, 3.50, 3.54, CON)
    walls.ring(bm, fo, fo + 0.08, 3.54, H + cfg["roof_t"] + 0.08, AMB)
    walls.ring(bm, -0.30, fo, H + cfg["roof_t"], H + cfg["roof_t"] + 0.08, ENA)
    walls.ring(bm, -0.34, fo + 0.14, H + cfg["roof_t"] + 0.08, H + cfg["roof_t"] + 0.16, CON)

    # 6. the entrance: the amber surround, the canopy with its amber edge
    for sg in (-1, 1):
        walls.box(bm, door_side, *sorted((door_u + sg * jamb0, door_u + sg * jamb1)), -0.025, 0.05, 0.0, DOOR_H + 0.14, AMB)
    walls.box(bm, door_side, door_u - jamb0, door_u + jamb0, -0.025, 0.05, DOOR_H + 0.02, DOOR_H + 0.14, AMB)
    CAN_D, CAN_W = 0.95, 3.2
    walls.box(bm, door_side, door_u - CAN_W / 2, door_u + CAN_W / 2, 0.13, CAN_D, 2.47, 2.58, CON)
    walls.box(bm, door_side, door_u - CAN_W / 2 - 0.03, door_u + CAN_W / 2 + 0.03, CAN_D, CAN_D + 0.05, 2.44, 2.62, AMB)
    for sg in (-1, 1):                               # the canopy's side edges
        walls.box(bm, door_side, *sorted((door_u + sg * CAN_W / 2, door_u + sg * (CAN_W / 2 + 0.03))), 0.13, CAN_D, 2.44, 2.62, AMB)

    # 7. drainpipes at the corners of the y walls: a hopper head under the soffit, brackets, a shoe kicking out
    for s in ("+y", "-y"):
        _, _, _, half = walls.frame(s)
        for sg in (-1, 1):
            u = sg * (half - 0.35)
            if s == door_side and abs(u - door_u) < CAN_W / 2 + 0.3:
                continue
            walls.box(bm, s, u - 0.12, u + 0.12, 0.02, 0.24, 3.26, 3.50, DRK)
            rod(bm, walls.at(s, u, 0.13, 0.18), walls.at(s, u, 0.13, 3.32), 0.055, DRK)       # (its ends inside
            rod(bm, walls.at(s, u, 0.13, 0.27), walls.at(s, u, 0.33, 0.06), 0.055, DRK)       # the head and the shoe)
            for z in (0.9, 1.9, 2.95):
                walls.box(bm, s, u - 0.03, u + 0.03, 0.025, 0.10, z - 0.03, z + 0.03, STL)

    me = bpy.data.meshes.new("SM_TR_Exterior_" + style.capitalize())
    bm.to_mesh(me)
    bm.free()
    for name in SLOTS:
        m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
        me.materials.append(m)
    o = bpy.data.objects.new(me.name, me)
    bpy.context.scene.collection.objects.link(o)
    metre_uv(o)
    sign_c = walls.at(app, 0.0, 0.09, (1.77 + 2.37) / 2)
    n = walls.n[app]
    sign = {"at": [round(sign_c.x * 100, 1), round(-sign_c.y * 100, 1), round(sign_c.z * 100, 1)],
            "yaw": round(math.degrees(math.atan2(-n.y, n.x)), 1), "w": 310.0}
    return o, sign


def metre_uv(o):
    """Metre UVs (a box projection, as vestibules.py's), on every face: the game's textures tile by the metre."""
    me = o.data
    uv = me.uv_layers.get("UVMap") or me.uv_layers.new(name="UVMap")
    for poly in me.polygons:
        n = poly.normal
        ax = max(range(3), key=lambda i: abs(n[i]))
        for li in poly.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            uv.data[li].uv = (co.x, co.y) if ax == 2 else (co.x, co.z) if ax == 1 else (co.y, co.z)


def uv_lint(o):
    """Stretch: each face's UV area over its area (metre UVs: 1; a box projection of a slanted face: its cosine);
    flipped (negative) UV winding is fine for a tiling texture, zero area is not."""
    me = o.data
    uv = me.uv_layers["UVMap"].data
    worst, zero, n = 1.0, 0, 0
    for p in me.polygons:
        if p.area < 1e-6:
            zero += 1
            continue
        pts = [uv[li].uv for li in p.loop_indices]
        a = 0.0
        for i in range(len(pts)):
            x0, y0 = pts[i]
            x1, y1 = pts[(i + 1) % len(pts)]
            a += x0 * y1 - x1 * y0
        r = abs(a) / 2 / p.area
        worst = min(worst, r) if r <= 1 else min(worst, 1 / r)
        n += 1
    return {"faces": n, "worst_ratio": round(worst, 3), "zero_area": zero}


def export(o, name):
    os.makedirs(OUT, exist_ok=True)
    for x in bpy.context.selected_objects:
        x.select_set(False)
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, name + ".glb"), use_selection=True, export_format="GLB",
                              export_yup=True, export_apply=True)


# --- the preview: the room's shell as it was (from the json's numbers) and the dressing --------------------------

def shell(style, cfg, vest):
    """The vestibule's room as vestibules.py makes it (box, ribbon window, door, roof slab) and its terrace and tower,
    plain: what the game showed from outside. Only for the pictures."""
    hx, hy = cfg["room_half"]
    H, W_ = cfg["height"], cfg["wall"]
    room = vest["room"]
    rc = Vector((room["centre"][0] / 100.0, -room["centre"][1] / 100.0, 0.0))
    bm = bmesh.new()
    z0, z1 = cfg["ribbon"]
    # walls below, between and above the ribbon (the ribbon dark glass), the door a dark hole
    box(bm, rc + Vector((0, 0, z0 / 2)), (2 * hx, 2 * hy, z0), 0)
    box(bm, rc + Vector((0, 0, (z0 + z1) / 2)), (2 * hx - 0.02, 2 * hy - 0.02, z1 - z0), 1)
    box(bm, rc + Vector((0, 0, (z1 + H) / 2)), (2 * hx, 2 * hy, H - z1), 0)
    for sx in (-1, 1):
        for sy in (-1, 1):
            # the ribbon stops 0.4 m short of each corner
            box(bm, rc + Vector((sx * (hx - 0.2), sy * (hy - 0.2), (z0 + z1) / 2)), (0.4, 0.4, z1 - z0), 0)
    R = min(hx, hy)
    k = (R + 0.15) / R
    box(bm, rc + Vector((0, 0, H + 0.09)), (2 * hx * k, 2 * hy * k, 0.18), 0)
    door = vest["doors"][0]
    dp = Vector((door["at"][0] / 100.0, -door["at"][1] / 100.0, 0.0))
    box(bm, Vector((dp.x, rc.y + hy + 0.001, DOOR_H / 2)), (DOOR_W, 0.02, DOOR_H), 1)
    # the terrace slab (its footprint) and the tower under it, the ground 6.5 m down (Aton)
    fp = [Vector((p[0] / 100.0, -p[1] / 100.0, 0)) for p in vest["footprint"]]
    top = [bm.verts.new(p) for p in fp]
    bot = [bm.verts.new(p + Vector((0, 0, -0.6))) for p in fp]
    f = bm.faces.new(top)
    f.normal_update()
    if f.normal.z < 0:
        f.normal_flip()
    bm.faces.new(bot[::-1] if f.normal.z > 0 else bot)
    for i in range(len(fp)):
        j = (i + 1) % len(fp)
        bm.faces.new((bot[i], bot[j], top[j], top[i]) if f.normal.z > 0 else (top[i], top[j], bot[j], bot[i]))
    box(bm, Vector((0, 0, -3.55)), (6.6, 6.6, 5.9), 0)
    me = bpy.data.meshes.new("shell")
    bm.to_mesh(me)
    bm.free()
    for nm, col in (("SHELL_ivory", (0.86, 0.85, 0.82)), ("SHELL_glass", (0.08, 0.1, 0.12))):
        m = bpy.data.materials.new(nm)
        m.use_nodes = True
        b = m.node_tree.nodes["Principled BSDF"]
        b.inputs["Base Color"].default_value = col + (1,)
        b.inputs["Roughness"].default_value = 0.6 if nm.endswith("ivory") else 0.08
        me.materials.append(m)
    o = bpy.data.objects.new("shell", me)
    bpy.context.scene.collection.objects.link(o)
    return o


def preview_materials(o):
    for i, m in enumerate(o.data.materials):
        name = m.name.split(".")[0]
        m.use_nodes = True
        nt = m.node_tree
        b = nt.nodes["Principled BSDF"]
        tex, tile = TEX_OF[name]
        path = os.path.join(TEXTURES, "T_TR_%s_C.png" % tex)
        col = PREVIEW_COL[name]
        if os.path.isfile(path) and open(path, "rb").read(4) == b"\x89PNG":
            t = nt.nodes.new("ShaderNodeTexImage")
            t.image = bpy.data.images.load(path, check_existing=True)
            mp = nt.nodes.new("ShaderNodeMapping")
            mp.inputs["Scale"].default_value = (1 / tile, 1 / tile, 1)
            tc = nt.nodes.new("ShaderNodeTexCoord")
            nt.links.new(tc.outputs["UV"], mp.inputs["Vector"])
            nt.links.new(mp.outputs["Vector"], t.inputs["Vector"])
            if name == "TR_Tx_Dark":
                mix = nt.nodes.new("ShaderNodeMix")
                mix.data_type = "RGBA"
                mix.blend_type = "MULTIPLY"
                mix.inputs["Factor"].default_value = 1.0
                mix.inputs[7].default_value = (0.25, 0.26, 0.28, 1)
                nt.links.new(t.outputs["Color"], mix.inputs[6])
                nt.links.new(mix.outputs[2], b.inputs["Base Color"])
            else:
                nt.links.new(t.outputs["Color"], b.inputs["Base Color"])
        else:
            b.inputs["Base Color"].default_value = col + (1,)
        b.inputs["Metallic"].default_value = 0.8 if name == "TR_Tx_Steel" else 0.0
        b.inputs["Roughness"].default_value = 0.35 if name in ("TR_Tx_Steel", "TR_Tx_Amber") else 0.75


def render(dirn, tag, objs):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 48
    sc.cycles.use_denoising = True
    sc.render.resolution_x, sc.render.resolution_y = 1280, 720
    sc.view_settings.view_transform = "AgX"
    if not sc.world:
        sc.world = bpy.data.worlds.new("w")
    sc.world.use_nodes = True
    sk = sc.world.node_tree.nodes.new("ShaderNodeTexSky")
    if hasattr(sk, "sky_type"):
        try:
            sk.sky_type = "HOSEK_WILKIE"
        except TypeError:
            pass
    sk.sun_elevation = math.radians(28)
    sk.sun_rotation = math.radians(200)
    bg = sc.world.node_tree.nodes["Background"]
    sc.world.node_tree.links.new(sk.outputs["Color"], bg.inputs["Color"])
    bg.inputs["Strength"].default_value = 0.6
    sun = bpy.data.objects.get("sun") or bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    if sun.name not in sc.collection.objects:
        sc.collection.objects.link(sun)
    sun.data.energy = 3.5
    sun.data.angle = math.radians(1.5)
    sun.rotation_euler = (math.radians(55), 0, math.radians(-135))
    g = bpy.data.objects.get("ground")
    if not g:
        bpy.ops.mesh.primitive_plane_add(size=200, location=(0, 0, -6.5))
        g = bpy.context.active_object
        g.name = "ground"
        gm = bpy.data.materials.new("grass")
        gm.use_nodes = True
        gm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.16, 0.24, 0.09, 1)
        g.data.materials.append(gm)
    cam = bpy.data.objects.get("cam") or bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    if cam.name not in sc.collection.objects:
        sc.collection.objects.link(cam)
    sc.camera = cam
    # the views: from the approach (the club's alley, low, -x), three quarters on the door's side, the entrance close,
    # the cornice and the drainpipe close (Blender frame; the deck at z 0, the ground at -6.5)
    shots = [("approach", Vector((-30, -6, -4.8)), Vector((0, 0, 1.6)), 35),
             ("door34", Vector((-11, 17, 2.4)), Vector((0, 2, 1.8)), 28),
             ("entrance", Vector((-2.4, 9.0, 1.7)), Vector((0, 4.2, 1.9)), 24),
             ("corner", Vector((-8.5, -8.0, 3.0)), Vector((-4.9, -4.2, 2.6)), 30)]
    for k, frm, to, lens in shots:
        cam.location = frm
        cam.rotation_euler = (to - frm).to_track_quat("-Z", "Y").to_euler()
        cam.data.lens = lens
        cam.data.clip_start = 0.05
        sc.render.filepath = os.path.join(dirn, "%s_%s.png" % (tag, k))
        bpy.ops.render.render(write_still=True)
        log("preview", sc.render.filepath)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    prev = None
    if "--preview" in argv:
        i = argv.index("--preview")
        prev = argv[i + 1]
        argv = argv[:i] + argv[i + 2:]
    vest_all = json.load(open(VEST))
    data = json.load(open(JSON)) if os.path.isfile(JSON) else {}
    for style in argv or sorted(STYLES):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        cfg = STYLES[style]
        o, sign = build(style, cfg, vest_all[style])
        tri = sum(len(p.vertices) - 2 for p in o.data.polygons)
        lint = uv_lint(o)
        log(style, "triangles", tri, "uv", lint)
        assert tri <= TRI_BUDGET, tri
        assert lint["zero_area"] == 0 and lint["worst_ratio"] > 0.6, lint
        export(o, o.name)
        data[style] = {"mesh": o.name, "tris": tri, "sign": sign}
        if prev:
            os.makedirs(prev, exist_ok=True)
            sh = shell(style, cfg, vest_all[style])
            o.hide_render = True
            render(prev, style + "_before", [sh])
            o.hide_render = False
            preview_materials(o)
            render(prev, style + "_after", [sh, o])
    data["_doc"] = ("Made by blender/transport/exteriors.py: per vestibule style the dressing of its outside (mesh, "
                    "triangles) and the station's name sign on it (at: UE cm in the vestibule's frame, yaw: the way "
                    "the sign faces, w: its width in cm).")
    json.dump(data, open(JSON, "w"), indent=1, sort_keys=True)


main()
