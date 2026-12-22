"""Quick look at a generated body source (gen/<Breed>/ue/SK_<Breed>.obj + coat + normal map) before the full build:
the bare skin in its bind pose from the side, 3/4 front, front and a head close-up, plus a UV check (the coat laid
over a checker of the UV layout's stretch: texels per centimetre per face, red = stretched, blue = squashed).

    Blender -b --python blender/animals/body_look.py -- <ue folder> <Breed> <out folder> [--uv]

Seconds instead of the builder's minutes, for iterating on a warp (wolf_from_laika.py) by eye.
"""
import math
import os
import sys

import bpy
import mathutils
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
argv = sys.argv[sys.argv.index("--") + 1:]
SRC, BREED, OUT = argv[0], argv[1], argv[2]
os.makedirs(OUT, exist_ok=True)


def link(ob):
    bpy.context.scene.collection.objects.link(ob)
    return ob


def load():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.obj_import(filepath=os.path.join(SRC, "SK_%s.obj" % BREED), forward_axis="Y", up_axis="Z")
    ob = [o for o in bpy.data.objects if o.type == "MESH"][0]
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    names = [m.name.split(".")[0] if m else "" for m in ob.data.materials]
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if names[f.material_index] != "Body"], context="FACES")
    for v in bm.verts:
        v.co = (v.co.x * 0.01, -v.co.y * 0.01, v.co.z * 0.01)
    bm.to_mesh(ob.data)
    bm.free()
    P = np.array([v.co[:] for v in ob.data.vertices])
    feet = P[P[:, 2] < P[:, 2].min() + 0.04]
    sh = mathutils.Vector(((feet[:, 0].min() + feet[:, 0].max()) / 2, 0, P[:, 2].min()))
    for v in ob.data.vertices:
        v.co -= sh
    for p in ob.data.polygons:
        p.use_smooth = True
    ob.data.materials.clear()
    m = bpy.data.materials.new("Coat")
    m.use_nodes = True
    nt = m.node_tree
    bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Roughness"].default_value = 0.85
    if "--uv" in argv:
        # the UV check: a fine checker on the UVs over the coat (squares that stretch or shear show the texels doing so)
        ck = nt.nodes.new("ShaderNodeTexChecker")
        ck.inputs["Scale"].default_value = 160.0
        ck.inputs["Color1"].default_value = (0.9, 0.9, 0.9, 1)
        ck.inputs["Color2"].default_value = (0.1, 0.1, 0.12, 1)
        uvn = nt.nodes.new("ShaderNodeUVMap")
        nt.links.new(uvn.outputs["UV"], ck.inputs["Vector"])
        nt.links.new(ck.outputs["Color"], bsdf.inputs["Base Color"])
    else:
        tex = [f for f in os.listdir(SRC) if f.startswith("T_%s_" % BREED) and "Normal" not in f][0]
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(os.path.join(SRC, tex))
        nt.links.new(t.outputs["Color"], bsdf.inputs["Base Color"])
    nm = os.path.join(SRC, "T_%s_Normal.png" % BREED)
    if os.path.exists(nm):
        tn = nt.nodes.new("ShaderNodeTexImage")
        tn.image = bpy.data.images.load(nm)
        tn.image.colorspace_settings.name = "Non-Color"
        nn = nt.nodes.new("ShaderNodeNormalMap")
        nt.links.new(tn.outputs["Color"], nn.inputs["Color"])
        nt.links.new(nn.outputs["Normal"], bsdf.inputs["Normal"])
    ob.data.materials.append(m)
    return ob, np.array([v.co[:] for v in ob.data.vertices])


def scene(P):
    sc = bpy.context.scene
    for e in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE"):
        try:
            sc.render.engine = e
            break
        except TypeError:
            pass
    sc.view_settings.view_transform = "AgX"
    w = bpy.data.worlds.new("W")
    sc.world = w
    w.use_nodes = True
    bg = next(n for n in w.node_tree.nodes if n.type == "BACKGROUND")
    bg.inputs["Color"].default_value = (0.55, 0.6, 0.66, 1)
    bg.inputs["Strength"].default_value = 0.8
    sd = bpy.data.lights.new("Sun", "SUN")
    sd.energy = 3.2
    sd.color = (1.0, 0.93, 0.84)
    sun = link(bpy.data.objects.new("Sun", sd))
    sun.rotation_euler = mathutils.Vector((-0.5, 0.6, -0.65)).to_track_quat("-Z", "Y").to_euler()
    bpy.ops.mesh.primitive_plane_add(size=8)
    g = bpy.context.active_object
    gm = bpy.data.materials.new("G")
    gm.use_nodes = True
    next(n for n in gm.node_tree.nodes if n.type == "BSDF_PRINCIPLED").inputs["Base Color"].default_value = (0.32, 0.3, 0.26, 1)
    g.data.materials.append(gm)
    cd = bpy.data.cameras.new("C")
    cd.clip_start = 0.01
    co = link(bpy.data.objects.new("C", cd))
    sc.camera = co
    return sc, co


def shoot(sc, co, name, cam, tgt, lens, res):
    co.data.lens = lens
    co.location = cam
    co.rotation_euler = (mathutils.Vector(tgt) - mathutils.Vector(cam)).to_track_quat("-Z", "Y").to_euler()
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.filepath = os.path.join(OUT, name + ".png")
    bpy.ops.render.render(write_still=True)


def main():
    ob, P = load()
    sc, co = scene(P)
    H = P[:, 2].max()
    head = P[P[:, 0] > P[:, 0].max() - 0.22]
    hc = mathutils.Vector((float(head[:, 0].mean()), 0, float(np.quantile(head[:, 2], 0.55))))
    shoot(sc, co, "side", (0.0, -2.5 * H, 0.5 * H), (0.0, 0.0, 0.45 * H), 50, (1000, 750))
    shoot(sc, co, "34", (1.7 * H, -1.8 * H, 0.75 * H), (0.03, 0.0, 0.45 * H), 50, (1000, 750))
    shoot(sc, co, "front", (2.6 * H, 0.0, 0.55 * H), (0.0, 0.0, 0.45 * H), 50, (750, 750))
    shoot(sc, co, "head", tuple(hc + mathutils.Vector((0.75 * H, -0.5 * H, 0.08 * H))), tuple(hc), 70, (700, 600))
    shoot(sc, co, "head_front", tuple(hc + mathutils.Vector((0.9 * H, 0.0, 0.05 * H))), tuple(hc), 70, (700, 600))
    shoot(sc, co, "back", (-2.2 * H, -1.0 * H, 0.75 * H), (0.0, 0.0, 0.4 * H), 50, (1000, 750))
    print("LOOK done", OUT)


main()
