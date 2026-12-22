"""Contact sheets of the animal clips: a body built by build_animal.py (saved with --blend=), posed by gaits.py at several
frames of each clip, side by side over a 10 cm ground grid, rendered with Workbench (no GPU needed: Mesa's EGL).

    python3 build_animal.py -- Cat --quick --no-shells --no-export --clips=Idle --blend=/tmp/Cat.blend   (bpy as a module:
        run it through a two-line runner that imports bpy first; inside Blender: Blender -b --python ...)
    python3 tools/animalsim/clip_sheet.py /tmp/Cat.blend Cat out_dir [--gaits=<dir with gaits.py>] [--clips=Walk,Trot]
        [--frames=8] [--top]

Writes out_dir/<Breed>_<Clip>.png (one row per clip; --top adds a row seen from above), then the caller stitches them.
"""
import math
import os
import sys

import bpy
import mathutils
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
args = [a for a in sys.argv[1:] if not a.startswith("--")]
flags = {a.split("=", 1)[0]: (a.split("=", 1)[1] if "=" in a else True) for a in sys.argv[1:] if a.startswith("--")}
BLEND, BREED, OUT = args[0], args[1], args[2]
GAITS = flags.get("--gaits", os.path.join(ROOT, "blender", "animals"))
sys.path.insert(0, os.path.join(ROOT, "blender", "animals"))
sys.path.insert(0, GAITS)
import anatomy as AN  # noqa: E402
import gaits as GA  # noqa: E402

NF = int(flags.get("--frames", 8))
os.makedirs(OUT, exist_ok=True)

bpy.ops.wm.open_mainfile(filepath=BLEND)
arm = bpy.data.objects["Armature"]
skinned = [o for o in bpy.data.objects if o.type == "MESH" and any(m.type == "ARMATURE" and m.object == arm for m in o.modifiers)
           and not o.name.startswith(("LOD1", "LOD2", "LOD3"))]
for o in list(bpy.data.objects):
    if o is not arm and o not in skinned:
        bpy.data.objects.remove(o)
arm.animation_data_clear()
for a in list(bpy.data.actions):
    bpy.data.actions.remove(a)

B = AN.BREEDS[BREED]
B["name"] = BREED
rig = GA.Rig(B)
lib = GA.Library(rig)
H = rig.H
J = B["joints"]
length = float(J["head_end"][0] - J["tail"][-1][0])
SP = length * 1.05

def mat(name, rgb):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.diffuse_color = (*rgb, 1.0)
    return m


body_m = mat("SheetBody", (0.62, 0.52, 0.40))
for o in skinned:
    o.data.materials.clear()
    o.data.materials.append(body_m)

# copies of the body, one per frame
copies = [(arm, skinned)]
for i in range(1, NF):
    a2 = arm.copy()
    bpy.context.collection.objects.link(a2)
    ms = []
    for o in skinned:
        o2 = o.copy()
        bpy.context.collection.objects.link(o2)
        for m in o2.modifiers:
            if m.type == "ARMATURE":
                m.object = a2
        ms.append(o2)
    copies.append((a2, ms))
for i, (a, ms) in enumerate(copies):
    a.location = (i * SP, 0, 0)
    for o in ms:
        o.parent = None
        o.location = (i * SP, 0, 0)

# the ground and its grid (10 cm lines, every metre darker)
W = NF * SP + 0.6
bpy.ops.mesh.primitive_plane_add(size=1)
g = bpy.context.active_object
g.scale = (W + 1, 4 * H + 1, 1)
g.location = ((NF - 1) * SP / 2, 0, -0.0015)
g.data.materials.append(mat("SheetGround", (0.80, 0.80, 0.76)))
line_m = mat("SheetLine", (0.45, 0.45, 0.45))
line_m2 = mat("SheetLine2", (0.15, 0.15, 0.15))
x0 = -SP / 2
for k in range(int((W + 1) / 0.1) + 1):
    x = round(x0 + k * 0.1 - 0.3, 3)
    bpy.ops.mesh.primitive_cube_add(size=1)
    c = bpy.context.active_object
    c.scale = (0.003 if k % 10 else 0.006, 4 * H, 0.001)
    c.location = (x, 0, -0.0005)
    c.data.materials.append(line_m2 if k % 10 == 0 else line_m)
for y in (-0.1, 0.0, 0.1) if H > 0.3 else (-0.05, 0.0, 0.05):
    bpy.ops.mesh.primitive_cube_add(size=1)
    c = bpy.context.active_object
    c.scale = (W + 1, 0.003, 0.001)
    c.location = ((NF - 1) * SP / 2, y, -0.0004)
    c.data.materials.append(line_m2 if y == 0 else line_m)
# the withers' height in the bind pose: a thin rod behind each body
for i in range(NF):
    bpy.ops.mesh.primitive_cube_add(size=1)
    c = bpy.context.active_object
    c.scale = (SP * 0.9, 0.002, 0.002)
    c.location = (i * SP, 3 * H, H)
    c.data.materials.append(line_m)

sc = bpy.context.scene
sc.render.engine = "BLENDER_WORKBENCH"
sh = sc.display.shading
sh.light = "STUDIO"
sh.color_type = "MATERIAL"
sh.show_shadows = True
sh.show_cavity = True
sh.cavity_type = "WORLD"
sc.display.shadow_focus = 0.9
sc.render.film_transparent = False
sc.world = sc.world or bpy.data.worlds.new("W")
sc.world.color = (0.93, 0.93, 0.95)
sc.view_settings.view_transform = "Standard"
cd = bpy.data.cameras.new("SheetCam")
cd.type = "ORTHO"
cam = bpy.data.objects.new("SheetCam", cd)
bpy.context.collection.objects.link(cam)
sc.camera = cam
PX = int(flags.get("--px", 1800))

rest = {b.name: np.array(b.matrix_local) for b in arm.data.bones}
rest_inv = {k: np.linalg.inv(v) for k, v in rest.items()}


def apply(a, pose):
    D, Pp = rig.solve(pose)
    T = {}
    for bn in rig.head0:
        M = np.eye(4)
        M[:3, :3] = D[bn]
        M[:3, 3] = Pp[bn] - D[bn] @ rig.head0[bn]
        T[bn] = M
    for bn in rig.head0:
        pb = a.pose.bones[bn]
        pb.rotation_mode = "QUATERNION"
        par = rig.parent[bn]
        Tp = T[par] if par else np.eye(4)
        basis = rest_inv[bn] @ np.linalg.inv(Tp) @ T[bn] @ rest[bn]
        loc, q, _ = mathutils.Matrix(basis.tolist()).decompose()
        pb.location = loc
        pb.rotation_quaternion = q
        sc_ = pose["scale"].get(bn, 1.0)
        psc = pose["scale"].get(par, 1.0) if par else 1.0
        rel = sc_ / psc if psc else 1.0
        pb.scale = (rel, 1.0, rel)


clips = flags.get("--clips")
clips = clips.split(",") if isinstance(clips, str) else list(lib.clips)
for name in clips:
    if name not in lib.clips:
        continue
    T, looped, fn = lib.clips[name]
    ts = [T * i / NF for i in range(NF)] if looped else [T * i / (NF - 1) for i in range(NF)]
    for (a, ms), t in zip(copies, ts):
        apply(a, fn(t))
    bpy.context.view_layer.update()
    views = [("side", (0, -1, 0))] + ([("top", (0, 0, 1))] if "--top" in flags else [])
    for vn, d in views:
        cx = (NF - 1) * SP / 2
        if vn == "side":
            # from a little above (12 deg) so the grid on the ground shows
            el = math.radians(12)
            cam.rotation_euler = (math.pi / 2 - el, 0, 0)
            cam.location = (cx, -10.0 * math.cos(el), H * 1.05 + 10.0 * math.sin(el))
            cd.ortho_scale = NF * SP
            sc.render.resolution_x, sc.render.resolution_y = PX, int(PX * (2.5 * H) / (NF * SP))
        else:
            cam.location = (cx, 0, 10.0)
            cam.rotation_euler = (0, 0, 0)
            cd.ortho_scale = NF * SP
            sc.render.resolution_x, sc.render.resolution_y = PX, int(PX * (1.0 * H) / (NF * SP))
        sc.render.filepath = os.path.join(OUT, "%s_%s_%s.png" % (BREED, name, vn))
        bpy.ops.render.render(write_still=True)
    print("SHEET", name, flush=True)
