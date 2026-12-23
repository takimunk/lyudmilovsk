"""Interior previews by the hour: a wrapper of shoot_interior.py that shows a room as the game lights it at a moment.

    python3 blender/city/shoot_moods_homes.py -- <type>[:<plot>] --mood morning|evening|night [--hours 8,21] [--sun-az DEG]
                                          (and shoot_interior's own options: --cam, --lens, --res, --samples, --out, ...)

morning: 8:30, a low warm sun (14 deg) travelling toward kit yaw --sun-az (0 = toward -y, 180 = toward +y: into a
         street front), a pale sky; "public" lamps burn if the hour is in --hours (plot buildings 8..21, the open wall
         flats 6..24: unreal/scripts/import_city.py), "lobby"/"stair" and "closed" are off (the sun is up).
evening: 20:00, a dusk sky, no sun, window panes left out; public lamps (in hours), lobby/stair on, closed off.
night:   3:00, a dim cool sky and a faint moon; public lamps off (out of hours), lobby/stair on, closed on.
As in the game the lamps cast no shadow and fade out at their radius ((1 - (d/r)^4)^2, Unreal's attenuation), and CT_Opal
glows to the eye but lights the room at OPAL_GI (env, default 0.25) of Cycles' strength. Dress: --dress "hour=H,open=0/1"
of the mood unless given.
"""
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
argv = sys.argv
A = argv[argv.index("--") + 1:]
def _opt(n, d):
    v = [A[i + 1] for i, a in enumerate(A) if a == n and i + 1 < len(A)]
    return v[-1] if v else d
MOOD = _opt("--mood", "evening")
HRS = [float(t) for t in _opt("--hours", "8,21").split(",")]
SUNAZ = float(_opt("--sun-az", "180"))
HOUR = {"morning": 8.5, "evening": 20.0, "night": 3.0}[MOOD]
# strip own options, add dress
own = {"--mood", "--hours", "--sun-az"}
B2 = []
i = 0
while i < len(A):
    if A[i] in own:
        i += 2; continue
    B2.append(A[i]); i += 1
if "--dress" not in B2:
    B2 += ["--dress", "hour=%g,open=%d" % (HOUR, 1 if HRS[0] <= HOUR < HRS[1] else 0)]
sys.argv = argv[:argv.index("--") + 1] + B2
import bpy
from mathutils import Vector
import shoot_interior as si
si.ARGS = B2
_orig = si.shoot
RADII = {}
WINDOW = '--no-window' not in sys.argv
OPAL_GI = float(os.environ.get('OPAL_GI', '0.25'))
def on(l):
    k = l["kind"]
    open_ = HRS[0] <= HOUR < HRS[1]
    nightish = MOOD != "morning"
    if k == "public": return open_
    if k == "closed": return (not open_) and nightish
    return nightish                     # stair / lobby / any other: dusk to dawn
def shoot(B, out_id, cams, **kw):
    keep = [l for l in B.lamps if on(l)]
    RADII.clear()
    RADII.update({"lamp%d" % i: l.get("radius", 7.0) for i, l in enumerate(keep)})
    print("LAMPS ON %d/%d: %s" % (len(keep), len(B.lamps), ", ".join("%s %d" % (l["kind"], l["lumens"]) for l in keep)))
    allL = B.lamps
    B.lamps = keep
    kw["night"] = False
    kw["sun"] = 0.0
    # build the scene with the original, but intercept render to set the sky
    state = {"done": False}
    def setup():
        scn = bpy.context.scene
        bg = scn.world.node_tree.nodes["Background"]
        sun = bpy.data.objects.get("sun")
        if MOOD == "morning":
            bg.inputs["Color"].default_value = (0.72, 0.78, 0.9, 1); bg.inputs["Strength"].default_value = 0.8
            sun.data.energy = 4.0; sun.data.color = (1.0, 0.80, 0.58); sun.data.angle = math.radians(1.5)
            el, az = math.radians(14), math.radians(SUNAZ)
        elif MOOD == "evening":
            bg.inputs["Color"].default_value = (0.05, 0.07, 0.16, 1); bg.inputs["Strength"].default_value = 0.25
            sun.data.energy = 0.0; el, az = 0.5, 0.0
        else:
            bg.inputs["Color"].default_value = (0.03, 0.045, 0.10, 1); bg.inputs["Strength"].default_value = 0.12
            sun.data.energy = 0.06; sun.data.color = (0.7, 0.8, 1.0)
            el, az = math.radians(35), math.radians(SUNAZ)
        d = Vector((math.sin(az) * math.cos(el), -math.cos(az) * math.cos(el), -math.sin(el)))
        sun.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
        for i, ld in enumerate(bpy.data.lights):
            if ld.name.startswith("lamp"):
                ld.use_shadow = False        # the game's lamps cast no shadow (citykit.lamp)
                r = RADII.get(ld.name, 7.0)
                if WINDOW:
                    # Unreal's attenuation radius: inverse square times (1 - (d/r)^4)^2 (Light Path ray length = d)
                    ld.use_nodes = True
                    nt = ld.node_tree
                    em = [n for n in nt.nodes if n.type == "EMISSION"][0]
                    lp = nt.nodes.new("ShaderNodeLightPath")
                    m1 = nt.nodes.new("ShaderNodeMath"); m1.operation = "DIVIDE"; m1.inputs[1].default_value = r
                    m2 = nt.nodes.new("ShaderNodeMath"); m2.operation = "POWER"; m2.inputs[1].default_value = 4.0
                    m3 = nt.nodes.new("ShaderNodeMath"); m3.operation = "SUBTRACT"; m3.inputs[0].default_value = 1.0; m3.use_clamp = True
                    m4 = nt.nodes.new("ShaderNodeMath"); m4.operation = "POWER"; m4.inputs[1].default_value = 2.0
                    nt.links.new(lp.outputs["Ray Length"], m1.inputs[0]); nt.links.new(m1.outputs[0], m2.inputs[0])
                    nt.links.new(m2.outputs[0], m3.inputs[1]); nt.links.new(m3.outputs[0], m4.inputs[0])
                    nt.links.new(m4.outputs[0], em.inputs["Strength"])
        if OPAL_GI is not None:
            # CT_Opal (fixtures, linings): full glow to the eye, OPAL_GI of it as light on the room (Lumen picks up a
            # little emissive, nothing like Cycles' area light)
            for mat in bpy.data.materials:
                if not mat.name.startswith("CT_Opal") or not mat.use_nodes:
                    continue
                nt = mat.node_tree
                bs = [n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"]
                if not bs:
                    continue
                lp = nt.nodes.new("ShaderNodeLightPath")
                mx = nt.nodes.new("ShaderNodeMath"); mx.operation = "MULTIPLY_ADD"
                mx.inputs[1].default_value = 3.0 * (1.0 - OPAL_GI); mx.inputs[2].default_value = 3.0 * OPAL_GI
                nt.links.new(lp.outputs["Is Camera Ray"], mx.inputs[0])
                nt.links.new(mx.outputs[0], bs[0].inputs["Emission Strength"])
        if MOOD != "morning":
            for o in list(bpy.data.objects):
                if o.name.endswith("_Windows"):
                    bpy.data.objects.remove(o)
    real = bpy
    class _Render:
        def render(self, *a, **k):
            if not state["done"]:
                setup(); state["done"] = True
            return real.ops.render.render(*a, **k)
    class _Ops:
        render = _Render()
        def __getattr__(self, n): return getattr(real.ops, n)
    class _Bpy:
        ops = _Ops()
        def __getattr__(self, n): return getattr(real, n)
    si.bpy = _Bpy()
    try:
        return _orig(B, out_id, cams, **kw)
    finally:
        si.bpy = real
        B.lamps = allL
si.shoot = shoot
si.main()
