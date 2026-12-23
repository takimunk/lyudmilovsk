"""Interior previews by time of day (round 9 of the interiors pass): one build per type, every camera in three moods.

    python3 blender/city/shoot_moods.py -- SPEC OUTDIR [labels,or,types] [--moods morning,evening,night] [--res 480x300]
                                         [--samples 12] [--threads 2]

SPEC lines: label | type[:variant] | cam ; cam ...   cam = door:<entrance>[:back] | spot:<id>[:back] | x,y,z,yaw,pitch
Moods (fixed exposure 0.6, AgX):
  morning: low warm sun (~8-9 h, elevation 14 deg, from the street side), pale sky, open-hours lamps (kind public) on
  evening: dark blue dusk sky, no sun, every lamp the open building burns at ~20 h (public, stair, lobby; not "closed")
  night:   lights out: a dim cool sky + faint moon; only stair/lobby and the "closed" night lamp (24 h buildings stay lit)
The windows are drawn as in the game (M_City_WindowIn: a sky pane by day, dark blue by night, casting no shadow and
lighting nothing), so the sun and the sky come in through the window holes as Lumen sees them. NOLAMPS=1 renders with
every lamp off (what the glowing CT_Opal fixtures alone give). ROOT=<repo> renders another checkout (a BEFORE).
Lamp hours as unreal/scripts/import_city.py HOURS (copied here; keep in step).
Out: OUTDIR/<label>_<n>_<mood>.jpg"""
import sys, os, math
argv = sys.argv[sys.argv.index("--") + 1:]
def opt(n, d):
    return argv[argv.index(n) + 1] if n in argv else d
pos = []
skip = False
for a in argv:
    if skip: skip = False; continue
    if a.startswith("--"): skip = True; continue
    pos.append(a)
spec, out = pos[0], pos[1]
only = set(pos[2].split(",")) if len(pos) > 2 else None
MOODS = opt("--moods", "morning,evening,night").split(",")
RES = opt("--res", "480x300"); SAMPLES = int(opt("--samples", 12)); THREADS = int(opt("--threads", 0))
sys.argv = [sys.argv[0], "--", "--no-render"]
ROOT = os.environ.get("ROOT", os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, ROOT + "/blender/city")
import shoot_interior as si
import bpy
from mathutils import Vector
bc, citykit = si.bc, si.citykit
HOURS = {"shell_market": (7, 19), "department_store": (9, 20), "saucer_pavilion": (8, 22), "workers_club": (10, 23),
         "school": (7.5, 17), "clinic": (8, 20), "bus_stop_kiosk": (8, 22), "culture_block": (8, 22),
         "hyperboloid_tower": (0, 24), "round_sanatorium": (0, 24), "lifeguard_tower": (9, 19),
         "cog_club": (10, 23), "capsule_library": (7, 21), "shell_chapel_hall": (9, 23),
         "motor_ship": (0, 24), "far_light": (0, 24)}

def mood_setup(t, mood):
    """-> (lamp filter(l)->bool, dress moment string, world colour, strength, sun energy, sun colour, sun rot)"""
    oh = HOURS.get(t, (8, 21))
    allday = oh == (0, 24)
    if mood == "morning":
        return (lambda l: l["kind"] == "public", "hour=9,open=1", (0.62, 0.70, 0.86), 0.7, 4.0, (1.0, 0.80, 0.58),
                (math.radians(76), 0, math.radians(-35)))
    if mood == "evening":
        return (lambda l: l["kind"] != "closed", "hour=20,open=1", (0.05, 0.07, 0.17), 0.3, 0.0, (1, 1, 1), (0, 0, 0))
    # night
    if allday:
        f = lambda l: l["kind"] != "closed"
        dress = "hour=2,open=1"
    else:
        f = lambda l: l["kind"] != "public"
        dress = "hour=2,open=0"
    return (f, dress, (0.03, 0.045, 0.10), 0.12, 0.05, (0.6, 0.7, 1.0), (math.radians(50), 0, math.radians(120)))

def shoot_mood(B, oid, t, cams, mood):
    f, dress, wc, ws, se, sc, sr = mood_setup(t, mood)
    show = si.dress_filter(B, oid, dress)
    bc.clear_scene(); bc._MATS.clear()
    bc.to_object("SM_" + oid, B.m)
    if B.detail.faces:
        bc.to_object("SM_%s_Detail" % oid, B.detail)
    if B.win.faces:
        # as the game: the panes show (a sky pane by day, dark blue at night) but cast no shadow and light nothing
        wo = bc.to_object("SM_%s_Windows" % oid, B.win, slots=B.win_slot, lit=set(), night=(mood != "morning"))
        for k in ("visible_shadow", "visible_diffuse", "visible_glossy", "visible_transmission", "visible_volume_scatter"):
            setattr(wo, k, False)
    for d in B.dresses:
        if d["id"] in show:
            bc.to_object("SM_%s_Dress_%s" % (oid, d["id"]), d["mesh"])
    scn = bpy.context.scene
    scn.render.engine = "CYCLES"
    bc.cycles_device(scn)
    if THREADS:
        scn.render.threads_mode = "FIXED"; scn.render.threads = THREADS
    scn.cycles.samples = SAMPLES; scn.cycles.use_denoising = True; scn.cycles.max_bounces = 6
    w, h = RES.split("x"); scn.render.resolution_x, scn.render.resolution_y = int(w), int(h)
    scn.render.image_settings.file_format = "JPEG"; scn.render.image_settings.quality = 86
    scn.view_settings.view_transform = "AgX"; scn.view_settings.exposure = 0.6
    world = bpy.data.worlds.new("w"); scn.world = world; world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = wc + (1,)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = ws
    if se > 0:
        sunob = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
        sunob.data.energy = se; sunob.data.color = sc; sunob.rotation_euler = sr
        scn.collection.objects.link(sunob)
    n = 0
    for i, l in enumerate(B.lamps):
        if not f(l) or os.environ.get("NOLAMPS"):
            continue
        n += 1
        ld = bpy.data.lights.new("lamp%d" % i, "POINT")
        ld.energy = l["lumens"] / 15.0 * 4.0; ld.shadow_soft_size = 0.25
        hx = l["colour"]; ld.color = tuple(int(hx[k:k + 2], 16) / 255.0 for k in (1, 3, 5))
        lo = bpy.data.objects.new("lamp%d" % i, ld)
        lo.location = (l["pos"][0], l["pos"][1], l["pos"][2] - 0.2)
        scn.collection.objects.link(lo)
    me = bpy.data.meshes.new("ground"); s = 300
    me.from_pydata([(-s, -s, -0.02), (s, -s, -0.02), (s, s, -0.02), (-s, s, -0.02)], [], [[0, 1, 2, 3]])
    g = bpy.data.objects.new("ground", me); me.materials.append(bc.material("CT_Paving")); scn.collection.objects.link(g)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); cam.data.lens = 18.0; cam.data.clip_start = 0.05
    scn.collection.objects.link(cam); scn.camera = cam
    for (x, y, z, yaw, pitch, name) in cams:
        cam.location = (x, y, z)
        cam.rotation_euler = si.look_dir(yaw, pitch).to_track_quat("-Z", "Y").to_euler()
        scn.render.filepath = os.path.join(out, "%s_%s.jpg" % (name, mood))
        bpy.ops.render.render(write_still=True)
        print("SHOT", scn.render.filepath, "lamps on", n, flush=True)

os.makedirs(out, exist_ok=True)
jobs = {}
for ln in open(spec):
    ln = ln.strip()
    if not ln or ln.startswith("#"):
        continue
    label, tv, cams = [x.strip() for x in ln.split("|")]
    if only and label not in only and tv.split(":")[0] not in only and tv not in only:
        continue
    jobs.setdefault(tv, []).append((label, [c.strip() for c in cams.split(";") if c.strip()]))
for tv, rows in jobs.items():
    t, _, var = tv.partition(":")
    mod = bc.importlib.import_module(t)
    vs = getattr(mod, "VARIANTS", {})
    oid = t
    if var or vs:
        var = var or next(iter(vs))
        for k, v in vs[var].items():
            setattr(mod, k, v)
        oid = bc.variant_name(t, var)
    B = citykit.Building(t)
    mod.build(B)
    spots = {s["id"]: s for s in B.spots}
    ents = {e["id"]: e for e in B.entrances}
    cl = []
    for label, cams in rows:
        for i, c in enumerate(cams):
            nm = "%s_%d" % (label, i)
            if c.startswith("door:") or c.startswith("spot:"):
                parts = c[5:].split(":")
                if c.startswith("door:"):
                    e = ents[parts[0]]; back = float(parts[1]) if len(parts) > 1 else 1.2
                    d = si.look_dir(e["yaw"]); p = Vector(e["pos"]) - d * back
                    cl.append((p.x, p.y, p.z + 1.6, (e["yaw"] + 180) % 360, -6.0, nm))
                else:
                    s = spots[parts[0]]; back = float(parts[1]) if len(parts) > 1 else 2.0
                    d = si.look_dir(s.get("yaw", 0.0)); p = Vector(s["pos"]) - d * back
                    cl.append((p.x, p.y, p.z + 1.6, (s.get("yaw", 0.0) + (180 if back < 0 else 0)) % 360, -6.0, nm))
            elif c.startswith("room:"):
                tree = si.shell_tree(B)
                sp = spots[c[5:]]["pos"]; o = Vector((sp[0], sp[1], sp[2] + 1.6)); best = None
                for k in range(16):
                    a = 2 * math.pi * k / 16; d = Vector((math.cos(a), math.sin(a), 0.0))
                    hh = si._hit_dist(tree, o, d, 7.5); fr = 7.5 if hh is None else hh
                    if best is None or fr > best[0]: best = (fr, d)
                fr, d = best; eye = o + d * max(0.8, min(7.0, fr - 0.5))
                cl.append((eye.x, eye.y, eye.z, math.degrees(math.atan2(-d.x, d.y)) % 360.0, -8.0, nm))
            else:
                v = [float(x) for x in c.split(",")]
                cl.append((v[0], v[1], v[2], v[3], v[4] if len(v) > 4 else -6.0, nm))
    for c in cl:
        print("CAM", tv, ["%.2f" % x for x in c[:5]], c[5])
    for mood in MOODS:
        shoot_mood(B, oid, t, cl, mood)
