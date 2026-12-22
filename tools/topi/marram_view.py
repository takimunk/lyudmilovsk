"""Topi's marram without the engine: a patch of the real dunes (TopiModel's ground and marram density through
`tools/topi/run.sh grid`) with the tufts AProceduralGrass would grow there, each built as PlantMeshes::BuildGrassTuft
builds it and coloured as M_PlantGrass colours it in high summer, rendered with Cycles (pip install bpy).

  python3 tools/topi/marram_view.py out.png [before|after|both][_close] [x0 y0 size]

before: the beach's MarramGrass at ALyudTopi's old DensityScale 2.6; after: TopiMarram (GrassSpecies.cpp) at 1.2. Prints
the tufts and triangles each draws over the patch (the two must cost about the same). Keep the presets here in step with
GrassSpecies.cpp.
"""
import math
import os
import subprocess
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))

MASK = (1 << 64) - 1
GOLDEN = 2.39996323

# GrassSpecies.cpp (only what the tuft and its colour need)
SPECIES = {
    "MarramGrass": dict(Height=0.8, HeightVariation=0.25, BladeWidth=0.007, Blades=12, TuftRadius=0.1, Lean=8.0, Arch=35.0,
                        Density=2.5, DeadShare=0.0, GreenBase=(0.03, 0.06, 0.03), GreenTip=(0.11, 0.17, 0.07),
                        DryBase=(0.13, 0.1, 0.05), DryTip=(0.45, 0.37, 0.17)),
    "TopiMarram": dict(Height=0.8, HeightVariation=0.3, BladeWidth=0.010, Blades=34, BladeRows=4, TuftRadius=0.2, Lean=18.0, Arch=60.0,
                       Density=2.5, DeadShare=0.3, GreenBase=(0.04, 0.06, 0.045), GreenTip=(0.17, 0.21, 0.15),
                       DryBase=(0.14, 0.115, 0.075), DryTip=(0.47, 0.41, 0.27)),
}
SCALE = {"MarramGrass": 2.6, "TopiMarram": 1.2}      # ALyudTopi::GrowGrass DensityScale, before and after


def splitmix(x):
    x = (x + 0x9E3779B97F4A7C15) & MASK
    x = ((x ^ (x >> 30)) * 0xBF58476D1CE4E5B9) & MASK
    x = ((x ^ (x >> 27)) * 0x94D049BB133111EB) & MASK
    return x ^ (x >> 31)


def hash01(seed, a, b=0, c=0):
    """PlantModel::Hash01."""
    h = splitmix(splitmix(splitmix(((seed & 0xFFFFFFFF) << 32) ^ (a & 0xFFFFFFFF)) ^ (b & 0xFFFFFFFF)) ^ (c & 0xFFFFFFFF))
    return (h >> 40) * (1.0 / 16777216.0)


def tuft(G):
    """PlantMeshes::BuildGrassTuft: positions (m), triangles, vertex colours (T up the blade, shade, dead)."""
    rows = G.get("BladeRows") or (3 if G["Height"] < 0.3 else 5)
    count = max(3, min(40, G["Blades"]))
    pos, col, tris = [], [], []
    for b in range(count):
        around = b * GOLDEN
        r0 = G["TuftRadius"] * math.sqrt((b + 0.5) / count) * (0.6 + 0.4 * hash01(5, b, 1))
        heading = around + (hash01(5, b, 2) - 0.5) * 1.4
        dead = hash01(5, b, 9) < G["DeadShare"]
        ln = G["Height"] * (0.55 + 0.45 * hash01(5, b, 3)) * (0.8 if dead else 1.0)
        lean0 = math.radians(G["Lean"] * (0.4 + 0.9 * hash01(5, b, 4)) * (1.9 if dead else 1.0))
        arch = math.radians(G["Arch"] * (0.4 + 0.8 * hash01(5, b, 5)) * (1.6 if dead else 1.0))
        width = G["BladeWidth"] * (0.8 + 0.4 * hash01(5, b, 6))
        twist = (hash01(5, b, 7) - 0.5) * 1.6
        shade = hash01(5, b, 8)
        out = np.array([math.cos(heading), math.sin(heading), 0.0])
        p = np.array([math.cos(around) * r0, math.sin(around) * r0, 0.0])
        base = len(pos)
        for k in range(rows):
            t = k / (rows - 1)
            a = lean0 + arch * t ** 1.5
            d = np.array([out[0] * math.sin(a), out[1] * math.sin(a), math.cos(a)])
            flat = np.array([-out[1], out[0], 0.0])
            n0 = np.cross(flat, d)
            n0 /= max(np.linalg.norm(n0), 1e-9)
            side = flat * math.cos(twist * t) + n0 * math.sin(twist * t)
            half = 0.5 * width * (0.0 if k == rows - 1 else 1.0 - t ** 1.4)
            c = (t, shade, 1.0 if dead else 0.0)
            if k == rows - 1:
                pos.append(p.copy()); col.append(c)
            else:
                pos.append(p - side * half); col.append(c)
                pos.append(p + side * half); col.append(c)
            p = p + d * (ln / (rows - 1))
        for k in range(rows - 2):
            l0 = base + 2 * k
            tris += [(l0, l0 + 1, l0 + 2), (l0 + 1, l0 + 3, l0 + 2)]
        last = base + 2 * (rows - 2)
        tris.append((last, last + 1, last + 2))
    return np.array(pos), np.array(tris), np.array(col)


def colour(G, vc, d0):
    """M_PlantGrass COLOUR_HLSL in July (Dryness 0, no hay, dry weather)."""
    gb, gt, db, dt = (np.array(G[k]) for k in ("GreenBase", "GreenTip", "DryBase", "DryTip"))
    green = gb + (gt - gb) * vc[:, :1]
    dry = db + (dt - db) * vc[:, :1]
    d = np.clip((d0 - 0.5) * 0.35, 0, 1)
    d = np.maximum(d, vc[:, 2:3])
    return (green + (dry - green) * d) * (0.8 + 0.4 * vc[:, 1:2])


def grid(x0, y0, size, step=0.5):
    r = subprocess.run([os.path.join(HERE, "run.sh"), "grid", str(x0), str(y0), str(size), str(step)], capture_output=True, text=True,
                       check=True, cwd=ROOT)
    a = np.array([[float(v) for v in ln.split()] for ln in r.stdout.split("\n") if ln.strip()])
    n = int(round(size / step)) + 1
    return a[:, 2].reshape(n, n), a[:, 3].reshape(n, n), step


def sample(field, step, x, y):
    n = field.shape[0]
    u, v = np.clip(x / step, 0, n - 1.001), np.clip(y / step, 0, n - 1.001)
    i, j = u.astype(int), v.astype(int)
    fu, fv = u - i, v - j
    a = field[j, i] * (1 - fu) + field[j, i + 1] * fu
    b = field[j + 1, i] * (1 - fu) + field[j + 1, i + 1] * fu
    return a * (1 - fv) + b * fv


def scatter(name, z, grass, step, x0, y0, size, seed=1234):
    """AProceduralGrass::Regrow for one patch with DensityAt = marram squared (ALyudTopi::GrowGrass)."""
    G = SPECIES[name]
    cell = 1.0 / math.sqrt(G["Density"] * SCALE[name])          # m
    out = []
    for cy in range(int(math.floor(y0 / cell)), int(math.ceil((y0 + size) / cell))):
        for cx in range(int(math.floor(x0 / cell)), int(math.ceil((x0 + size) / cell))):
            x = (cx + hash01(seed, cx, cy, 1)) * cell - x0
            y = (cy + hash01(seed, cx, cy, 2)) * cell - y0
            if not (0.5 < x < size - 0.5 and 0.5 < y < size - 0.5):
                continue
            g = float(sample(grass, step, np.array(x), np.array(y)))
            lush = min(max(g * g, 0.0), 1.0)
            if hash01(seed, cx, cy, 3) >= lush:
                continue
            gz = float(sample(z, step, np.array(x), np.array(y)))
            size_k = 0.7 + 0.6 * lush
            wide = (0.8 + 0.45 * hash01(seed, cx, cy, 5)) * size_k
            tall = (1 + G["HeightVariation"] * (hash01(seed, cx, cy, 6) * 2 - 1)) * size_k
            yaw = hash01(seed, cx, cy, 4) * 2 * math.pi
            d0 = 0.7 * 0.5 + 0.3 * hash01(seed, cx, cy, 7)
            out.append((x, y, gz, wide, tall, yaw, d0))
    return out


def build_patch(name, z, grass, step, x0, y0, size):
    G = SPECIES[name]
    P, T, C = tuft(G)
    tufts = scatter(name, z, grass, step, x0, y0, size)
    verts, faces, cols = [], [], []
    for k, (x, y, gz, wide, tall, yaw, d0) in enumerate(tufts):
        c, s = math.cos(yaw), math.sin(yaw)
        q = P * np.array([wide, wide, tall])
        q = np.stack([q[:, 0] * c - q[:, 1] * s, q[:, 0] * s + q[:, 1] * c, q[:, 2]], axis=1) + np.array([x, y, gz - 0.03])
        verts.append(q)
        faces.append(T + k * len(P))
        cols.append(colour(G, C, d0))
    print("MARRAM %s: %d tufts, %d triangles over %.0f m2 (%d a tuft)" % (name, len(tufts), len(tufts) * len(T), size * size, len(T)))
    return np.concatenate(verts), np.concatenate(faces), np.concatenate(cols)


def mesh_object(name, verts, faces, cols, mat):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts.tolist(), [], faces.tolist())
    attr = me.color_attributes.new("Col", "FLOAT_COLOR", "POINT")
    rgba = np.concatenate([cols, np.ones((len(cols), 1))], axis=1).astype(np.float32)
    attr.data.foreach_set("color", rgba.ravel())
    me.materials.append(mat)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def material(name, rough, translucent):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    a = nt.nodes.new("ShaderNodeVertexColor")
    a.layer_name = "Col"
    nt.links.new(a.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = rough
    if translucent:
        tr = nt.nodes.new("ShaderNodeBsdfTranslucent")
        nt.links.new(a.outputs["Color"], tr.inputs["Color"])
        mix = nt.nodes.new("ShaderNodeMixShader")
        mix.inputs["Fac"].default_value = 0.35
        out = nt.nodes["Material Output"]
        nt.links.new(bsdf.outputs[0], mix.inputs[1])
        nt.links.new(tr.outputs[0], mix.inputs[2])
        nt.links.new(mix.outputs[0], out.inputs["Surface"])
    return m


def render(name, z, grass, step, x0, y0, size, path, close=False):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.samples = 48
    sc.cycles.use_denoising = True
    sc.render.resolution_x, sc.render.resolution_y = 960, 540
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.exposure = -0.6
    # the sand: TopiSandColour's mid tone, darkened by the marram's litter (VC.r)
    n = z.shape[0]
    xs = np.arange(n) * step
    gx, gy = np.meshgrid(xs, xs)
    verts = np.stack([gx.ravel(), gy.ravel(), z.ravel()], axis=1)
    faces = [(j * n + i, j * n + i + 1, (j + 1) * n + i + 1, (j + 1) * n + i) for j in range(n - 1) for i in range(n - 1)]
    sand = np.array([0.57, 0.55, 0.485])
    lit = (0.5 * grass.ravel() * 0.67)[:, None]
    cols = sand + (np.array([0.30, 0.29, 0.20]) - sand) * lit
    me = bpy.data.meshes.new("sand")
    me.from_pydata(verts.tolist(), [], faces)
    attr = me.color_attributes.new("Col", "FLOAT_COLOR", "POINT")
    attr.data.foreach_set("color", np.concatenate([cols, np.ones((len(cols), 1))], axis=1).astype(np.float32).ravel())
    me.materials.append(material("sand", 0.9, False))
    sc.collection.objects.link(bpy.data.objects.new("sand", me))
    v, f, c = build_patch(name, z, grass, step, x0, y0, size)
    mesh_object(name, v, f, c, material("grass", 0.6, True))
    # a July sun 38 degrees up, over the eye's shoulder, and the sky
    sun = bpy.data.lights.new("sun", "SUN")
    sun.energy = 2.6
    sun.angle = math.radians(0.6)
    so = bpy.data.objects.new("sun", sun)
    so.rotation_euler = (math.radians(52), 0, math.radians(330))
    sc.collection.objects.link(so)
    w = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs["Color"].default_value = (0.42, 0.55, 0.78, 1)
    w.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.55
    sc.world = w
    # a standing eye at the patch's edge, looking across it
    cam = bpy.data.cameras.new("cam")
    cam.lens = 28
    co = bpy.data.objects.new("cam", cam)
    ex, ey = size * 0.5, (8.0 if close else 1.0)
    ez = float(sample(z, step, np.array(ex), np.array(ey))) + (1.1 if close else 1.7)
    co.location = (ex, ey, ez)
    co.rotation_euler = (math.radians(78 if close else 83), 0, math.radians(0))
    sc.collection.objects.link(co)
    sc.camera = co
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


def main():
    args = sys.argv[1:]
    out = args[0] if args else os.path.join(ROOT, "Saved", "Topi", "marram.png")
    which = args[1] if len(args) > 1 else "both"
    close = which.endswith("_close")
    which = which.replace("_close", "")
    x0, y0, size = (float(a) for a in args[2:5]) if len(args) > 4 else (-1340.0, 860.0, 40.0)
    z, grass, step = grid(x0, y0, size)
    z = z - z.min()
    names = {"before": ["MarramGrass"], "after": ["TopiMarram"], "both": ["MarramGrass", "TopiMarram"]}[which]
    paths = []
    for nm in names:
        p = out if len(names) == 1 else out.replace(".png", "_%s.png" % nm)
        render(nm, z, grass, step, x0, y0, size, p, close)
        paths.append(p)
    if len(paths) == 2:
        from PIL import Image
        ims = [Image.open(p) for p in paths]
        sheet = Image.new("RGB", (ims[0].width, ims[0].height * 2))
        for k, im in enumerate(ims):
            sheet.paste(im.convert("RGB"), (0, k * ims[0].height))
        sheet.save(out)
    print(out)


if __name__ == "__main__":
    main()
