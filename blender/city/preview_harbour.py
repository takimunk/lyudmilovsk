"""Preview renders of the harbour on the pier (blender/city/buildings/_harbour.py, docs/city/harbour.md).

    python3 blender/city/preview_harbour.py -- [--out DIR] [--samples N] [--res WxH] [--shots a,b,...]

Builds hyperboloid_tower (the lighthouse with the harbour) like build_city.py does, adds a stand-in of the pier deck,
its piles and kerbs, railings, the sea bed and the sea at a chosen tide (tools/city_mesh.py pier() is the real deck),
and renders the shots below with Cycles. No game files are written but the building's own export.
"""
import math
import os
import sys

ARGV = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
sys.argv = [sys.argv[0], "--", "hyperboloid_tower", "--no-render"]
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_city as BC  # noqa: E402
import bpy  # noqa: E402
from mathutils import Vector  # noqa: E402

sys.path.insert(0, os.path.join(HERE, "buildings"))


def opt(name, default):
    return ARGV[ARGV.index(name) + 1] if name in ARGV else default


OUT = opt("--out", os.path.join(BC.ROOT, "renders", "city", "harbour"))
SAMPLES = int(opt("--samples", 40))
RES = tuple(int(v) for v in opt("--res", "1280x720").split("x"))


def _tex_real(name, suffix):
    for d in BC.TEX_DIRS:
        p = os.path.join(d, "%s_%s.jpg" % (name, suffix))
        if os.path.exists(p) and os.path.getsize(p) > 1024:      # LFS pointers are not pictures
            return p
    return None


BC._tex = _tex_real

import _harbour as H  # noqa: E402
import harbour_layout as HL  # noqa: E402

# (name, camera (u, d, z), target (u, d, z), lens, tide z (building), night)
SHOTS = {
    "overview": ((48.0, 95.0, 16.0), (0.0, 150.0, -1.0), 30, -4.6, False),
    "head_north": ((30.0, 186.0, 2.5), (11.0, 172.0, -0.5), 30, -4.2, False),
    "ladder_deck": ((-2.0, 52.5, 1.65), (5.5, 60.5, 0.2), 28, -4.4, False),
    "fish_corner": ((5.2, 178.0, 1.8), (10.6, 184.6, 0.2), 30, -4.2, False),
    "piles_low": ((17.0, 74.0, -2.4), (5.0, 86.0, -3.8), 24, -5.3, False),
    "deck_boats": ((-1.0, 74.0, 1.7), (-3.5, 89.0, 0.4), 30, -4.4, False),
    "upturned": ((0.5, 40.5, 1.7), (3.6, 47.0, 0.6), 30, -4.4, False),
    "head_south": ((-4.5, 170.5, 1.8), (-12.0, 174.0, 0.9), 30, -4.2, False),
    "davit_boat": ((22.0, 168.0, -1.2), (14.5, 173.0, -0.6), 40, -4.0, False),
    "cradle_side": ((2.0, 84.0, 1.6), (-3.75, 89.0, 0.9), 30, -4.4, False),
    "dusk": ((-3.0, 104.0, 1.7), (1.0, 140.0, 2.5), 26, -4.4, True),
    # round 10: the deck's wear, the gear up close, a pile's tide bands from the rowing boat
    "bollard_close": ((-2.6, 19.6, 1.45), (-5.4, 23.2, 0.15), 32, -4.4, False),
    "corner_close": ((7.9, 181.2, 1.55), (10.9, 185.4, 0.35), 34, -4.2, False),
    "pile_close": ((8.6, 46.5, -3.0), (4.8, 50.0, -3.3), 30, -4.6, False),
    "base_door": ((4.6, 187.6, 1.7), (-0.4, 180.6, 1.5), 30, -4.2, False),
}


def mat(slot, night=False):
    return BC.material(slot, night)


def add_mesh(name, verts, faces, slot, night=False, color=None):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    if color:
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        b = m.node_tree.nodes["Principled BSDF"]
        b.inputs["Base Color"].default_value = color[:4]
        b.inputs["Roughness"].default_value = color[4]
        if len(color) > 5:
            b.inputs["Transmission Weight"].default_value = color[5]
        me.materials.append(m)
    else:
        me.materials.append(mat(slot, night))
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def box_ud(P, u0, u1, d0, d1, z0, z1, acc):
    base = len(acc[0])
    for d in (d0, d1):
        for u in (u0, u1):
            for z in (z0, z1):
                x, y = P.xy(u, d)
                acc[0].append((x, y, z))
    # index: (d, u, z) bits
    idx = lambda di, ui, zi: base + di * 4 + ui * 2 + zi
    quads = [[idx(0, 0, 1), idx(0, 1, 1), idx(1, 1, 1), idx(1, 0, 1)], [idx(0, 0, 0), idx(1, 0, 0), idx(1, 1, 0), idx(0, 1, 0)],
             [idx(0, 0, 0), idx(0, 1, 0), idx(0, 1, 1), idx(0, 0, 1)], [idx(1, 0, 0), idx(1, 0, 1), idx(1, 1, 1), idx(1, 1, 0)],
             [idx(0, 0, 0), idx(0, 0, 1), idx(1, 0, 1), idx(1, 0, 0)], [idx(0, 1, 0), idx(1, 1, 0), idx(1, 1, 1), idx(0, 1, 1)]]
    acc[1].extend(quads)


def pier_standin(P, night):
    f = P.f
    W2, HH, hc, head0 = HL.PIER_W / 2, HL.PIER_HEAD / 2, f["hc"], f["head0"]
    conc, dark, rail = ([], []), ([], []), ([], [])
    box_ud(P, -W2, W2, -0.5, head0 + 0.2, -0.55, 0.015, conc)
    box_ud(P, -HH, HH, head0, hc + HH, -0.55, 0.0, conc)
    for side in (-1, 1):
        u = side * (W2 - 0.15)
        box_ud(P, u - 0.15, u + 0.15, 0.0, head0, 0.015, 0.2, conc)
    s = 8.0
    while s < f["ln"]:
        for side in (-1, 1):
            u = side * (W2 - 1.2)
            box_ud(P, u - 0.35, u + 0.35, s - 0.35, s + 0.35, P.bed(u, s) - 2.0, -0.55, dark)
        s += 7.0
    for du in (-1, 1):
        for ds in (-1, 1):
            u, d = du * (HH - 1.5), hc + ds * (HH - 1.5)
            box_ud(P, u - 0.5, u + 0.5, d - 0.5, d + 0.5, P.bed(u, d) - 2.0, -0.55, dark)
    # the kit railing (stand-in): posts every 2 m, a top rail and a middle one
    def rail_run(a, b, z):
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        n = max(1, int(L / 2.0))
        for k in range(n + 1):
            u = a[0] + (b[0] - a[0]) * k / n
            d = a[1] + (b[1] - a[1]) * k / n
            box_ud(P, u - 0.03, u + 0.03, d - 0.03, d + 0.03, z, z + 1.05, rail)
        for zz in (z + 1.0, z + 0.5):
            if abs(b[0] - a[0]) < 1e-6:
                box_ud(P, a[0] - 0.025, a[0] + 0.025, min(a[1], b[1]), max(a[1], b[1]), zz, zz + 0.05, rail)
            else:
                box_ud(P, min(a[0], b[0]), max(a[0], b[0]), a[1] - 0.025, a[1] + 0.025, zz, zz + 0.05, rail)
    for side in (-1, 1):
        rail_run((side * (W2 - 0.15), 1.0), (side * (W2 - 0.15), head0 - 0.5), 0.2)
        rail_run((side * (HH - 0.1), head0 + 0.1), (side * (HH - 0.1), hc + HH - 0.1), 0.0)
        rail_run((side * (W2 + 0.5), head0 + 0.1), (side * (HH - 0.1), head0 + 0.1), 0.0)
    rail_run((-HH + 0.1, hc + HH - 0.1), (-4.0, hc + HH - 0.1), 0.0)
    rail_run((4.6, hc + HH - 0.1), (HH - 0.1, hc + HH - 0.1), 0.0)
    # the kit benches (stand-ins) on the deck
    benches = ([], [])
    d, k = 12.0, 0
    while d < head0 - 4.0:
        for side in (-1, 1):
            if k % 2 == 1:
                u = side * (W2 - 1.1)
                box_ud(P, u - 0.3, u + 0.3, d - 0.9, d + 0.9, 0.4, 0.47, benches)
                box_ud(P, u + side * 0.25, u + side * 0.32, d - 0.9, d + 0.9, 0.47, 0.85, benches)
        d += 14.0
        k += 1
    add_mesh("deck", *conc, "CT_Concrete", night)
    add_mesh("piles", *dark, "CT_ConcreteDark", night)
    add_mesh("rails", *rail, "CT_Steel", night)
    add_mesh("benches", *benches, "CT_Wood", night)


def ground_and_sea(P, tide):
    vs, fs = [], []
    nu, nd = 40, 80
    for j in range(nd + 1):
        for i in range(nu + 1):
            u = -60.0 + 120.0 * i / nu
            d = -20.0 + 260.0 * j / nd
            x, y = P.xy(u, d)
            vs.append((x, y, P.bed(u, d)))
    for j in range(nd):
        for i in range(nu):
            a = j * (nu + 1) + i
            fs.append([a, a + 1, a + nu + 2, a + nu + 1])
    add_mesh("bed", vs, fs, None, color=(0.32, 0.29, 0.22, 1.0, 0.95))
    s = []
    for u, d in ((-300, -100), (300, -100), (300, 600), (-300, 600)):
        x, y = P.xy(u, d)
        s.append((x, y, tide))
    add_mesh("sea", s, [[0, 1, 2, 3]], None, color=(0.03, 0.09, 0.1, 1.0, 0.05, 0.6))


def world(night):
    scn = bpy.context.scene
    scn.render.engine = "CYCLES"
    BC.cycles_device(scn)
    scn.cycles.samples = SAMPLES
    scn.cycles.use_denoising = True
    scn.render.resolution_x, scn.render.resolution_y = RES
    scn.render.image_settings.file_format = "JPEG"
    scn.render.image_settings.quality = 88
    scn.view_settings.view_transform = "AgX"
    scn.view_settings.exposure = 0.6 if night else -1.4
    w = bpy.data.worlds.new("w")
    scn.world = w
    w.use_nodes = True
    sky = w.node_tree.nodes.new("ShaderNodeTexSky")
    for kind in ("NISHITA", "MULTIPLE_SCATTERING", "SINGLE_SCATTERING"):
        try:
            sky.sky_type = kind
            break
        except TypeError:
            continue
    try:
        sky.sun_elevation = math.radians(-2.0 if night else 24)
        sky.sun_rotation = math.radians(200)
    except AttributeError:
        pass
    bg = w.node_tree.nodes["Background"]
    bg.inputs["Strength"].default_value = 0.035 if night else 0.9
    w.node_tree.links.new(sky.outputs["Color"], bg.inputs["Color"])
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 0.0 if night else 3.0
    sun.data.angle = math.radians(1.0)
    sun.rotation_euler = (math.radians(60), 0, math.radians(25))
    scn.collection.objects.link(sun)


def lamp_lights(P):
    for i, (u, d, z) in enumerate(HL.lamp_points()):
        x, y = P.xy(u, d)
        ld = bpy.data.lights.new("pl%d" % i, "POINT")
        ld.energy = 260.0
        ld.color = (1.0, 0.72, 0.43)
        ld.shadow_soft_size = 0.15
        lo = bpy.data.objects.new("pl%d" % i, ld)
        lo.location = (x, y, z + 4.55)
        bpy.context.scene.collection.objects.link(lo)


def shoot(P, name, cam_p, tgt, lens, tide, night):
    BC.clear_scene()
    BC._MATS.clear()
    B = BC.citykit.Building("hyperboloid_tower")
    import hyperboloid_tower
    hyperboloid_tower.build(B)
    BC.to_object("SM_t", B.m, night=night)
    BC.to_object("SM_t_Detail", B.detail, night=night)
    pier_standin(P, night)
    ground_and_sea(P, tide)
    world(night)
    if night:
        lamp_lights(P)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.lens = lens
    cx, cy = P.xy(cam_p[0], cam_p[1])
    tx, ty = P.xy(tgt[0], tgt[1])
    cam.location = (cx, cy, cam_p[2])
    look = (Vector((tx, ty, tgt[2])) - cam.location).normalized()
    cam.rotation_euler = look.to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    os.makedirs(OUT, exist_ok=True)
    bpy.context.scene.render.filepath = os.path.join(OUT, "harbour_%s.jpg" % name)
    bpy.ops.render.render(write_still=True)
    print("SHOT", bpy.context.scene.render.filepath)


def main():
    P = H.Pier()
    names = opt("--shots", ",".join(SHOTS)).split(",")
    for n in names:
        shoot(P, n, *SHOTS[n])


if __name__ == "__main__":
    main()
