"""A look at a railway halt without the engine (docs/railway.md "The halts"): the kit's shelter and nameboard from
rail_kit.py, the deck on its piles, the railing and the lamps rebuilt here as ALyudRailTrack::BuildHalt builds them
(the same measures; flat track), the beach halt's water and sand round them. Cycles on the CPU.

  python3 blender/railway/halt_preview.py OUT_DIR [--old]     (pip bpy; --old: the deck as it was before 2026-12-22)

Blender frame: X along the line (the halt's middle s = 0), the platform on +Y (as the beach halt, side -1, seen in
Unreal's mirrored Y), Z up from the rail head.
"""
import math
import os
import sys

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rail_kit as rk  # noqa: E402

EDGE, WD, UP = 1.55, 3.2, 1.10
P0, P1 = -39.0, 7.0          # the beach halt's platform (railway.json: 143..189, the halt at 182)
SEA, BED = -0.47, -1.1


def deck_old(b):
    s = P0
    while s < P1 - 0.01:
        e = min(s + 1.0, P1)
        b.box("RL_wood", ((s + e) / 2, EDGE + WD / 2, UP - 0.06), (e - s - 0.02, WD, 0.12))
        b.box("RL_white", ((s + e) / 2, EDGE + 0.12, UP + 0.005), (e - s, 0.12, 0.012))
        s = e
    x = P0 + 0.5
    while x <= P1:
        for yo in (EDGE + 0.3, EDGE + WD - 0.3):
            b.cyl("RL_wood_dark", (x, yo, UP - 0.12), (x, yo, BED - 0.5), 0.12, n=8, caps=False)
        b.cyl("RL_wood", (x, EDGE + WD - 0.08, UP), (x, EDGE + WD - 0.08, UP + 1.0), 0.03, n=6)
        x += 3.0
    for hr in (0.55, 1.0):
        b.cyl("RL_wood", (P0 + 0.5, EDGE + WD - 0.08, UP + hr), (P1, EDGE + WD - 0.08, UP + hr), 0.03, n=6, caps=False)
    for ls in (P0 + 3.0, P1 - 3.0):
        y = EDGE + WD - 0.25
        b.cyl("RL_wood", (ls, y, UP), (ls, y, UP + 3.3), 0.06, n=8)
        b.cyl("RL_black", (ls, y, UP + 3.2), (ls, y - 0.6, UP + 3.2), 0.025, n=6, caps=False)
        b.sphere("RL_lamp", (ls, y - 0.6, UP + 2.9 + 0.15), 0.13, n=12, m=6)


def deck_new(b):
    """The halt as BuildHalt builds it now (keep the two in step)."""
    s = P0
    while s < P1 - 0.01:
        e = min(s + 1.0, P1)
        b.box("RL_wood", ((s + e) / 2, EDGE + WD / 2, UP - 0.06), (e - s - 0.02, WD, 0.12))
        b.box("RL_white", ((s + e) / 2, EDGE + 0.12, UP + 0.005), (e - s, 0.12, 0.012))
        s = e
    ln, mid = P1 - P0, (P0 + P1) / 2
    # fascia boards along both long edges, the deck's ends boxed in
    b.box("RL_wood_dark", (mid, EDGE - 0.02, UP - 0.16), (ln, 0.04, 0.28))
    b.box("RL_wood_dark", (mid, EDGE + WD + 0.02, UP - 0.16), (ln, 0.04, 0.28))
    for x in (P0 - 0.02, P1 + 0.02):
        b.box("RL_wood_dark", (x, EDGE + WD / 2, UP - 0.16), (0.04, WD + 0.08, 0.28))
    # stringers under the boards over the pile rows, headstocks across on every pile pair, the piles braced
    for yo in (EDGE + 0.3, EDGE + WD - 0.3):
        b.box("RL_wood_dark", (mid, yo, UP - 0.22), (ln, 0.16, 0.20))
    x = P0 + 0.5
    while x <= P1:
        b.box("RL_wood_dark", (x, EDGE + WD / 2, UP - 0.42), (0.22, WD - 0.1, 0.20))
        for yo in (EDGE + 0.3, EDGE + WD - 0.3):
            b.cyl("RL_wood_dark", (x, yo, UP - 0.52), (x, yo, BED - 0.5), 0.12, n=8, caps=False)
            b.cyl("RL_wood_dark", (x, yo, UP - 0.52), (x, yo, UP - 0.62), 0.14, n=8, caps=False)
        top, bot = UP - 0.6, max(SEA - 0.2, BED)
        if top - bot > 0.6:
            for a, c in (((EDGE + 0.3, top), (EDGE + WD - 0.3, bot)), ((EDGE + 0.3, bot), (EDGE + WD - 0.3, top))):
                b.cyl("RL_wood_dark", (x + 0.15, a[0], a[1]), (x + 0.15, c[0], c[1]), 0.05, n=6, caps=False)
        x += 3.0
    # the railing: square posts every 1.5 m, a flat handrail, a mid rail, a kick board
    yr = EDGE + WD - 0.06
    x = P0 + 0.05
    while x <= P1 - 0.04:
        b.box("RL_wood", (x, yr, UP + 0.53), (0.09, 0.09, 1.06))
        x += 1.5
    b.box("RL_wood", (mid, yr, UP + 1.08), (ln + 0.1, 0.13, 0.045))
    b.box("RL_wood", (mid, yr - 0.05, UP + 0.58), (ln, 0.035, 0.09))
    b.box("RL_wood_dark", (mid, yr - 0.05, UP + 0.09), (ln, 0.03, 0.16))
    # lamps: a square post, a bent bracket over the track, an enamel shade over a bare globe
    for ls in (P0 + 3.0, min(P1 - 1.0, max(P1 - 3.0, 5.8))):
        y = EDGE + WD - 0.25
        b.box("RL_wood", (ls, y, UP + 1.65), (0.13, 0.13, 3.3))
        b.box("RL_wood_dark", (ls, y, UP + 3.33), (0.17, 0.17, 0.06))
        b.cyl("RL_black", (ls, y - 0.07, UP + 3.15), (ls, y - 0.5, UP + 3.15), 0.022, n=6, caps=False)
        b.cyl("RL_black", (ls, y - 0.5, UP + 3.15), (ls, y - 0.62, UP + 3.05), 0.022, n=6, caps=False)
        b.cyl("RL_black", (ls, y - 0.07, UP + 2.8), (ls, y - 0.4, UP + 3.15), 0.016, n=6, caps=False)
        c = Vector((ls, y - 0.62, UP + 3.05))
        b.cyl("RL_green", c, c - Vector((0, 0, 0.12)), 0.05, n=12, r2=0.24, caps=False)
        b.cyl("RL_white", c - Vector((0, 0, 0.12)), c - Vector((0, 0, 0.005)), 0.235, n=12, r2=0.045, caps=False)
        b.sphere("RL_lamp", c - Vector((0, 0, 0.17)), 0.07, n=12, m=6)


def ticket_box(old):
    """LyudTrainPassenger.cpp BuildTicketBox (CityKit, front +X, metres), mirrored for a look (CityKit's Y is Unreal's)."""
    b = rk.Builder()
    G, C, D, I, Ch, Br, Lp = "RL_green", "RL_cream", "RL_black", "RL_under", "RL_chrome", "RL_yellow", "RL_lamp"
    def bx(mat, c, h):
        b.box(mat, (c[0], -c[1], c[2]), (h[0] * 2, h[1] * 2, h[2] * 2))
    if old:
        bx(I, (0, 0, 0.45), (0.06, 0.06, 0.45)); bx(I, (0, 0, 0.02), (0.2, 0.2, 0.02)); bx(G, (0, 0, 1.22), (0.17, 0.27, 0.34))
        bx(C, (0.172, 0, 1.28), (0.004, 0.22, 0.22)); bx(D, (0.178, 0.12, 1.36), (0.004, 0.03, 0.006))
        bx(D, (0.178, -0.08, 1.02), (0.006, 0.07, 0.012)); bx(Br, (0.18, 0, 1.18), (0.01, 0.025, 0.025))
        bx(G, (0.03, 0, 1.6), (0.24, 0.33, 0.025)); b.sphere(Lp, (0, 0, 1.69), 0.06, n=10, m=6)
        return b.to_object("ticket")
    bx(I, (0, 0, 0.03), (0.17, 0.25, 0.03)); bx(G, (0, 0, 0.47), (0.08, 0.13, 0.41)); bx(G, (0, 0, 0.9), (0.15, 0.25, 0.02))
    bx(G, (0, 0, 1.22), (0.17, 0.27, 0.34)); b.cyl(G, (0, -0.272, 1.56), (0, 0.272, 1.56), 0.17, n=16)
    bx(C, (0.172, 0, 1.25), (0.004, 0.22, 0.25))
    for zf in (0.995, 1.505):
        bx(Ch, (0.178, 0, zf), (0.006, 0.235, 0.01))
    for yf in (-0.228, 0.228):
        bx(Ch, (0.178, yf, 1.25), (0.006, 0.01, 0.265))
    bx("RL_sign", (0.179, 0, 1.44), (0.003, 0.16, 0.035)); bx(Ch, (0.178, 0.12, 1.34), (0.002, 0.05, 0.035))
    bx(D, (0.182, 0.12, 1.345), (0.002, 0.028, 0.005))
    for yb in (-0.1, 0.0, 0.1):
        b.cyl(Br, (0.176, -yb, 1.2), (0.192, -yb, 1.2), 0.018, n=10, r2=0.016)
    bx(D, (0.179, -0.06, 1.05), (0.003, 0.08, 0.012)); bx(Ch, (0.2, -0.06, 1.03), (0.025, 0.09, 0.006))
    bx(D, (0.19, 0.13, 1.04), (0.016, 0.04, 0.028))
    b.cyl(I, (0, 0, 1.70), (0, 0, 1.74), 0.045, n=10, r2=0.04); b.sphere(Lp, (0, 0, 1.79), 0.055, n=10, m=6)
    b.cyl(I, (0, 0, 1.835), (0, 0, 1.87), 0.07, n=10, r2=0.015)
    return b.to_object("ticket")


def scene_round(b):
    """The track, the sand and the water for context."""
    b.box("RL_rock", (-15, 0, -0.35), (80, 5.2, 0.5))
    x = -55.0
    while x < 25:
        b.box("RL_wood_dark", (x, 0, -0.07), (0.22, 2.1, 0.14))
        x += 0.6
    for y in (-0.7175, 0.7175):
        b.box("RL_steel", (-15, y, 0.0), (80, 0.07, 0.14))


def main():
    argv = sys.argv[1:]
    out = argv[0]
    old = "--old" in argv
    rk.clear()
    os.makedirs(out, exist_ok=True)
    b = rk.Builder()
    (deck_old if old else deck_new)(b)
    scene_round(b)
    deck = b.to_object("halt")
    shel = rk.shelter()
    nb = rk.nameboard()
    for o, s, y in ((shel, 3.5, EDGE + WD - 1.6), (nb, -9.0, EDGE + WD - 0.45)):
        o.location = (s, y, UP)
        o.rotation_euler = (0, 0, math.pi)
    tb = ticket_box(old)
    tb.location = (-4.5, EDGE + WD - 0.45, UP)
    tb.rotation_euler = (0, 0, -math.pi / 2)
    scn = bpy.context.scene
    sea = bpy.data.meshes.new("sea")
    sea.from_pydata([(-200, -200, SEA), (200, -200, SEA), (200, 200, SEA), (-200, 200, SEA)], [], [(0, 1, 2, 3)])
    so = bpy.data.objects.new("sea", sea)
    m = bpy.data.materials.new("sea")
    m.use_nodes = True
    bs = m.node_tree.nodes["Principled BSDF"]
    bs.inputs["Base Color"].default_value = (0.02, 0.07, 0.08, 1)
    bs.inputs["Roughness"].default_value = 0.08
    sea.materials.append(m)
    scn.collection.objects.link(so)
    scn.render.engine = "CYCLES"
    scn.cycles.device = "CPU"
    scn.cycles.samples = 24
    scn.cycles.use_denoising = True
    scn.render.resolution_x, scn.render.resolution_y = 1280, 720
    scn.render.image_settings.file_format = "JPEG"
    w = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.66, 0.8, 1)
    scn.world = w
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 4.0
    sun.data.angle = 0.02
    sun.rotation_euler = Vector((0.5, -0.6, -0.45)).normalized().to_track_quat("-Z", "Y").to_euler()
    scn.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scn.collection.objects.link(cam)
    scn.camera = cam
    tag = "old" if old else "new"
    shots = {
        "platform": ((-14, 3.0, UP + 1.6), (8, 3.3, UP + 1.0), 26),
        "shelter": ((0.2, 1.2, UP + 1.6), (4.0, 4.0, UP + 1.0), 20),
        "from_sea": ((-6, -16, 1.2), (-4, 3, 0.6), 28),
        "ticket": ((-3.4, 2.2, UP + 1.55), (-4.5, 4.3, UP + 1.15), 30),
        "lamp": ((9.0, 1.2, UP + 1.6), (5.8, 4.2, UP + 2.7), 24),
    }
    only = [a for a in argv[1:] if not a.startswith("--")]
    for name, (loc, look, lens) in shots.items():
        if only and name not in only:
            continue
        cam.location = loc
        cam.rotation_euler = (Vector(look) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        cam.data.lens = lens
        scn.render.filepath = os.path.join(out, "%s_%s.jpg" % (name, tag))
        bpy.ops.render.render(write_still=True)
        print("HALTPREVIEW", scn.render.filepath)
    import kit_lint
    bpy.context.view_layer.update()
    n = len(kit_lint.lint([shel], shel.name)) + len(kit_lint.lint([nb], nb.name))
    print("HALTPREVIEW lint findings:", n, "shelter tris", sum(len(p.vertices) - 2 for p in shel.data.polygons),
          "board tris", sum(len(p.vertices) - 2 for p in nb.data.polygons))


main()
