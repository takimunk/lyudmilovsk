"""Swim preview: the game's swimming wave (M_LyudFish's world position offset) played on an exported mesh, offline.

    python3 blender/fish/swim_preview.py <Id> [<Id> ...] [--beat 0.6] [--phases 8] [--old]   (bpy as a module, or Blender -b --python ... -- <Id>)
    python3 blender/fish/swim_preview.py <Id> [...] --model     # export/<Id>_sheet.png: side, top, front, 3/4, below (fins masked as in the game)

Reads export/<Id>.glb, takes the species' Waves / Bend / way from the game's table
(unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Sea/FishModel.cpp) and the per-species look (LOOK below, the same numbers
as UnderwaterLookOf in LyudUnderwater.cpp), moves the vertices with SWIM (a numpy copy of FISH_WPO in
unreal/scripts/make_underwater_materials.py) at `--phases` phases of one beat, and renders export/<Id>_swim.png:
one row per phase, the animal from above (left) and from its left side (right), a faint copy of the rest pose behind.
`--old` plays the shader as it was before 2026-12-22 (sideways for everything, rigid paired fins), for a before/after.
"""
import math
import os
import re
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(HERE, "export")
TABLE = os.path.join(ROOT, "unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Sea/FishModel.cpp")


def _split(row):
    out, depth, cur = [], 0, ""
    for ch in row:
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
        if ch == "," and depth == 0:
            out.append(cur.strip())
            cur = ""
        else:
            cur += ch
    if cur.strip():
        out.append(cur.strip())
    return out


def species_table():
    """Id -> dict(way, length, waves, bend, breathes, bird) from FishModel.cpp's table rows."""
    rows = {}
    for m in re.finditer(r'\{\s*"(\w+)",\s*EWay::(\w+),([^}]*)\}', open(TABLE).read()):
        f = _split(m.group(3))
        num = lambda s: float(s.rstrip("f"))
        rows[m.group(1)] = dict(way=m.group(2), length=num(f[0]), waves=num(f[18]), bend=num(f[19]),
                                breathes=len(f) > 21 and f[21] == "true", bird=len(f) > 25 and f[25] == "true")
    return rows


def look(sid, t):
    """The per-species shader parameters (keep in step with UnderwaterLookOf in LyudUnderwater.cpp)."""
    L = dict(amp=0.11, eel=1.0 if t["bend"] > 0.8 else 0.0, flat=1.0 if t["way"] == "Flat" else 0.0,
             dorsal=0.0, paddle=1.0, padrate=0.5, gait=0.0)
    if t["bend"] > 0.8:
        L["amp"] = 0.07
    if t["way"] == "Crawler":
        L.update(amp=0.02, paddle=1.6, padrate=1.0, gait=1.0)
    elif t["way"] == "Swarm":
        L.update(amp=0.05, paddle=1.6, padrate=1.0, gait=1.0)
    elif t["bird"]:
        L.update(amp=0.012, paddle=2.6, padrate=1.0)
    elif sid == "Porpoise":
        L.update(amp=0.1, dorsal=1.0, paddle=0.35)
    elif t["breathes"]:
        L.update(amp=0.09, paddle=0.35)
    return L


def swim(V, C, Len, phase, beat, bend, P, old=False):
    """numpy copy of FISH_WPO (metres, local axes: +X nose, +Y left, +Z back)."""
    u, g, b = C[:, 0], C[:, 1], C[:, 2]
    tau = 2 * math.pi
    if old:
        env = (0.03 + 0.97 * u * u) * (1 - P["eel"]) + (0.3 + 0.7 * u) * P["eel"]
        lat = beat * P["amp"] * Len * env * np.sin(tau * P["waves"] * u - phase)
        s = u - 0.3
        turn = bend * Len * 0.1 * s * np.abs(s)
        fin = b * np.sin(phase * 0.5 + u * 2.0) * 0.035 * Len * (0.4 + beat) + g * (1 - b) * np.sin(phase * 1.3 + u * 9.0) * 0.006 * Len
        D = np.zeros_like(V)
        if P["flat"] > 0.5:
            D[:, 2] = g * Len * 0.035 * beat * np.sin(tau * 2 * u - phase) + lat * 0.15
            return V + D
        D[:, 1] = lat + turn
        D[:, 2] = fin
        return V + D
    # --- the 2026-12-22 shader
    env = (0.08 - 0.4 * u + 1.32 * u * u) * (1 - P["eel"]) + (0.3 + 0.7 * u) * P["eel"]
    lat = beat * P["amp"] * Len * env * np.sin(tau * P["waves"] * u - phase)
    s = u - 0.3
    turn = bend * Len * 0.1 * s * np.abs(s)
    side = np.where(V[:, 1] >= 0, 1.0, -1.0)
    ph = phase * P["padrate"] + u * 2.0 + P["gait"] * (side * 1.5707963 + u * tau)
    pad = b * P["paddle"] * 0.035 * Len * (0.4 + beat)
    limb_x = -np.cos(ph) * pad * P["gait"] * 0.6
    limb_z = np.sin(ph) * pad
    edge = g * (1 - b) * np.sin(phase * 1.25 + u * 9.0) * 0.006 * Len
    D = np.zeros_like(V)
    if P["flat"] > 0.5:
        D[:, 2] = g * Len * 0.035 * beat * np.sin(tau * 2 * u - phase) + lat * 0.15
        return V + D
    D[:, 0] = limb_x
    if P["dorsal"] > 0.5:
        D[:, 1] = turn
        D[:, 2] = lat + limb_z + edge
    else:
        D[:, 1] = lat + turn
        D[:, 2] = limb_z + edge
    return V + D


def load(sid):
    """The exported LOD0 in an empty scene: (object, vertices, Col rgb)."""
    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(OUT, sid + ".glb"))
    ob = [o for o in bpy.context.scene.objects if o.type == "MESH"][0]
    me = ob.data
    V0 = np.array([ob.matrix_world @ v.co for v in me.vertices])
    ca = me.color_attributes[0]
    if ca.domain == "POINT":
        C = np.array([d.color for d in ca.data])[:, :3]
    else:
        C = np.zeros((len(V0), 3))
        for li, l in enumerate(me.loops):
            C[l.vertex_index] = ca.data[li].color[:3]
    for m in me.materials:          # the importer multiplies the texture by COLOR_0: show the texture alone
        nt = m.node_tree if m and m.use_nodes else None
        if not nt:
            continue
        bsdf = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None)
        tex = next((n for n in nt.nodes if n.type == "TEX_IMAGE"), None)
        if bsdf and tex:
            nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
            if bsdf.inputs["Alpha"].is_linked:      # the game's mask at 0.3 (M_LyudFishFin)
                cut = nt.nodes.new("ShaderNodeMath")
                cut.operation = "GREATER_THAN"
                cut.inputs[1].default_value = 0.3
                nt.links.new(tex.outputs["Alpha"], cut.inputs[0])
                nt.links.new(cut.outputs[0], bsdf.inputs["Alpha"])
    ob.hide_render = True
    return ob, V0, C


def place(ob, V, name, loc, rot=None):
    """A copy of the mesh with its vertices at V (rotated by the 3x3 rot), placed at loc."""
    import bpy
    m2 = ob.data.copy()
    W = V if rot is None else V @ np.asarray(rot).T
    m2.vertices.foreach_set("co", W.astype(np.float32).ravel())
    m2.update()
    o2 = bpy.data.objects.new(name, m2)
    o2.location = loc
    bpy.context.scene.collection.objects.link(o2)
    return o2


def stage(cx, cz, width, height, px_w, path):
    """Water-grey world, a sun, an orthographic camera looking along +Y at (cx, cz); renders to path."""
    import bpy
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_EEVEE"
    try:
        sc.eevee.taa_render_samples = 12
    except Exception:
        pass
    sc.view_settings.view_transform = "Standard"
    w = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.13, 0.2, 0.22, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 1.6
    sc.world = w
    cam_d = bpy.data.cameras.new("cam")
    cam_d.type = "ORTHO"
    cam_d.ortho_scale = max(width, height) * 1.04
    cam_d.clip_start, cam_d.clip_end = 0.001, 1000
    cam = bpy.data.objects.new("cam", cam_d)
    cam.location = (cx, -50 * max(width, height), cz)
    cam.rotation_euler = (math.radians(90), 0, 0)
    cam_d.clip_end = 200 * max(width, height)
    sc.collection.objects.link(cam)
    sc.camera = cam
    sun_d = bpy.data.lights.new("sun", "SUN")
    sun_d.energy = 3.0
    sun = bpy.data.objects.new("sun", sun_d)
    sun.rotation_euler = (math.radians(60), 0, math.radians(-30))
    sc.collection.objects.link(sun)
    sc.render.resolution_x = px_w
    sc.render.resolution_y = max(int(px_w * height / width), 64)
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


def _rz(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])


def _rx(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])


def model_sheet(sid, path=None):
    """The model at rest: left side, from above, from the front, 3/4 from the front-left above, from below."""
    ob, V0, C = load(sid)
    V0 = V0 - (V0.max(0) + V0.min(0)) / 2
    L = V0[:, 0].max() - V0[:, 0].min()
    views = [("side", np.eye(3) @ _rz(math.pi)),           # camera at -Y: turn the animal so its left (+Y) faces it
             ("top", _rx(math.pi / 2)),
             ("front", _rz(-math.pi / 2)),
             ("34", _rx(math.radians(-25)) @ _rz(math.radians(-140))),
             ("below", _rx(-math.pi / 2))]
    ext = []
    for _, R in views:
        W = V0 @ R.T
        ext.append((W[:, 0].max() - W[:, 0].min(), W[:, 2].max() - W[:, 2].min()))
    cw = max(e[0] for e in ext) * 1.08
    ch = max(e[1] for e in ext) * 1.15
    slots = [(0, 0), (1, 0), (0, 1), (1, 1), (0, 2), (1, 2)]
    for (name, R), (i, j) in zip(views, slots):
        place(ob, V0, sid + "_" + name, (i * cw, 0, -j * ch), R)
    stage(cw / 2, -ch, 2 * cw, 3 * ch, 1000, path or os.path.join(OUT, sid + "_sheet.png"))


def main():
    import bpy
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    ids = [a for a in argv if not a.startswith("--") and not re.match(r"^[0-9.]+$", a)]
    beat = float(argv[argv.index("--beat") + 1]) if "--beat" in argv else 0.6
    nph = int(argv[argv.index("--phases") + 1]) if "--phases" in argv else 8
    old = "--old" in argv
    table = species_table()
    for sid in ids:
        if "--model" in argv:
            model_sheet(sid)
            print("SHEET", sid)
            continue
        t = table[sid]
        P = look(sid, t)
        P["waves"] = t["waves"]
        ob, V0, C = load(sid)
        L = V0[:, 0].max() - V0[:, 0].min()
        H = V0[:, 2].max() - V0[:, 2].min()
        W = V0[:, 1].max() - V0[:, 1].min()
        gap = 1.25 * L
        row = max(H, W) * 1.0 + 0.35 * L
        for k in range(nph):
            Vk = swim(V0, C, L, 2 * math.pi * k / nph, beat, 0.0, P, old)
            place(ob, Vk, "%s_%d_top" % (sid, k), (0, 0, -k * row), _rx(math.pi / 2))   # from above (back to the camera)
            place(ob, Vk, "%s_%d_side" % (sid, k), (gap, 0, -k * row), _rz(math.pi))     # its left side
        path = os.path.join(OUT, sid + ("_swim_old.png" if old else "_swim.png"))
        stage(gap / 2, -(nph - 1) * row / 2, gap + L * 1.15, nph * row, 900, path)
        print("SWIM", sid, path, P)


if __name__ == "__main__":
    main()
