"""Interior preview shots of a town building (no Unreal needed): what the hero sees inside.

    python3 blender/city/shoot_interior.py -- <type>[:<plot>] [--cam x,y,z,yaw[,pitch]]... [--auto N] [--samples N]
                                              [--res WxH] [--lens MM] [--out DIR] [--top Z0,Z1] [--gpu]

Building frame (docs/city_buildings.md): x along the street front, y into the plot, z up; yaw in the kit's convention
(0 = looking toward -y, the street; 90 = +x; 180 = +y, into the plot). z of --cam is the eye (floor + 1.6).
--rooms N: N wide room views instead (eye up to 7 m back from a spot along its longest free line, looking back at it).
--auto N (default 4 when no --cam): N cameras picked from the building's own spots (kind counter, work, table, seat,
stand), standing 2.5 m in front of the spot and looking at it; falls back to the entrances looking inward.
--top Z0,Z1: one more orthographic plan view from above with everything over Z1 clipped away (furniture layout
check); Z0 is the floor of the storey.
Lights: the building's own lamps (B.lamp), as in the game; day sky outside. Writes renders/city/interior/<type>_<n>.jpg.
--dress NOW: which swappable dressing sets (B.dress, docs/city_dress.md) are in the shot: "none" (default), "all", or a
game moment "month=1,weekday=2,hour=9,since=4,weather=rain+wet,festival=new_year,open=1" (the sets whose condition holds
then; the names go into the file name as _d<tag> when --dress-tag is given). visit=H: every set with a visit condition
had its visit end H hours ago (docs/city_dress.md "Traces of a visit"); without it no trace shows.
--open F: the moving parts (wardrobe leaves, cupboard doors, sashes, drawers: moving_parts.py) opened by F (0 shut, 1 open).
--night: a dark sky and no sun, and only the lamps a shut building keeps (kinds other than "public": the "closed" night
lamp, the stairs); pair it with --dress "hour=23,open=0" (docs/city_night.md).
"""
import math
import os
import sys

import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
_argv = sys.argv
ARGS = _argv[_argv.index("--") + 1:] if "--" in _argv else []
sys.argv = [_argv[0], "--", "--no-render"]          # build_city parses its own options at import
import build_city as bc  # noqa: E402
import citykit  # noqa: E402

sys.argv = _argv


def opts(name):
    return [ARGS[i + 1] for i, a in enumerate(ARGS) if a == name and i + 1 < len(ARGS)]


def opt(name, default):
    v = opts(name)
    return v[-1] if v else default


def look_dir(yaw, pitch=0.0):
    """Kit yaw (0 = -y, 90 = +x) and pitch (degrees up) -> a unit vector."""
    a, p = math.radians(yaw), math.radians(pitch)
    return Vector((math.sin(a) * math.cos(p), -math.cos(a) * math.cos(p), math.sin(p)))


def shell_tree(B):
    """BVH of the building's shell mesh (walls, floors, ceilings and the hidden collision boxes) for free-space tests."""
    return BVHTree.FromPolygons([tuple(v) for v in B.m.verts], [tuple(f[1]) for f in B.m.faces])


def _hit_dist(tree, o, d, maxd):
    h = tree.ray_cast(o, d, maxd)
    return h[3] if h[0] is not None else None


def free_eye(tree, spot, eye, name=""):
    """Pull the camera `eye` (looking back at `spot`) in so it stays in free space: the segment spot -> eye is
    cast against the shell, the camera stops 0.3 m before the first hit (never closer than 0.8 m to the spot).
    Returns the eye, or None when it is still enclosed (a wall / furniture right around it)."""
    dv = eye - spot
    dist = dv.length
    if dist < 1e-6:
        return None
    d = dv / dist
    hd = _hit_dist(tree, spot, d, dist + 0.3)
    note = ""
    if hd is not None and hd < dist + 0.3:
        new = max(0.8, hd - 0.3)
        if new < dist:
            note = "pulled in %.1f -> %.1f m" % (dist, new)
            eye, dist = spot + d * new, new
    # still enclosed: walls within 0.35 m on every side horizontally, or no way out of 1 m anywhere
    free = []
    for k in range(8):
        a = k * math.pi / 4
        hdist = _hit_dist(tree, eye, Vector((math.cos(a), math.sin(a), 0.0)), 1.0)
        free.append(hdist if hdist is not None else 9.0)
    inside = _hit_dist(tree, eye, Vector((0, 0, 1)), 0.2) is not None
    if max(free) < 0.9 or sum(1 for t in free if t < 0.25) >= 5 or inside:
        print("NOTE camera %s skipped: eye (%.1f, %.1f, %.1f) is enclosed%s" % (name, eye.x, eye.y, eye.z,
                                                                                 "; " + note if note else ""))
        return None
    if note:
        print("NOTE camera %s adjusted: %s" % (name, note))
    return eye


def room_cams(B, n, back=7.0, sep=8.0):
    """--rooms N: wide views of whole rooms, for judging a room's composition rather than one spot. For spots at
    least `sep` m apart (every storey), the eye goes up to `back` m from the spot along its longest free horizontal
    line (16 directions, the shell only), at eye height; spots with no ceiling within 8 m are outdoors and skipped, and looks back at the spot a little downward."""
    cams = []
    tree = shell_tree(B)
    picked = []
    for s in sorted(B.spots, key=lambda s: (round(s["pos"][2]), s["id"])):
        p = s["pos"]
        if any(math.dist(p, q) < sep for q in picked):
            continue
        o = Vector((p[0], p[1], p[2] + 1.6))
        if _hit_dist(tree, o, Vector((0, 0, 1)), 8.0) is None:
            continue                                # an outdoor spot (terrace, street front): no room to show
        best = None
        for k in range(16):
            a = 2 * math.pi * k / 16
            d = Vector((math.cos(a), math.sin(a), 0.0))
            h = _hit_dist(tree, o, d, back + 0.5)
            free = back + 0.5 if h is None else h
            if best is None or free > best[0]:
                best = (free, d)
        free, d = best
        dist = min(back, free - 0.5)
        if dist < 2.5:
            continue
        eye = o + d * dist
        picked.append(p)
        yaw = math.degrees(math.atan2(-d.x, d.y)) % 360.0      # look along -d (kit yaw: 0 = -y, 90 = +x)
        cams.append((eye.x, eye.y, eye.z, yaw, -10.0, "room_" + s["id"]))
        if len(cams) >= n:
            break
    return cams


def auto_cams(B, n):
    cams = []
    tree = shell_tree(B)
    order = {"counter": 0, "work": 1, "table": 2, "stand": 3, "seat": 4, "stall": 5, "view": 6, "bench": 7}
    spots = sorted(B.spots, key=lambda s: order.get(s["kind"], 9))
    picked = []
    for s in spots:
        p = s["pos"]
        if any(math.dist(p, q) < 6.0 for q in picked):
            continue
        d = look_dir(s.get("yaw", 0.0))
        target = Vector((p[0], p[1], p[2] + 1.6))
        eye = free_eye(tree, target, target + d * 2.5, s["id"])      # stand where the spot's user looks
        if eye is None:
            continue
        picked.append(p)
        yaw = (s.get("yaw", 0.0) + 180.0) % 360.0
        cams.append((eye.x, eye.y, eye.z, yaw, -8.0, s["id"]))
        if len(cams) >= n:
            break
    for e in B.entrances:
        if len(cams) >= n:
            break
        d = look_dir(e["yaw"])
        p = Vector(e["pos"]) - d * 1.5
        eye = Vector((p.x, p.y, p.z + 1.6))
        tgt = Vector((e["pos"][0], e["pos"][1], e["pos"][2] + 1.6))
        eye = free_eye(tree, tgt, eye, "door_" + e["id"])
        if eye is None:
            continue
        cams.append((eye.x, eye.y, eye.z, (e["yaw"] + 180.0) % 360.0, -5.0, "door_" + e["id"]))
    return cams


def main():
    names = [a for i, a in enumerate(ARGS) if not a.startswith("--") and (i == 0 or not ARGS[i - 1].startswith("--"))]
    if not names:
        print(__doc__)
        return
    type_id, _, plot = names[0].partition(":")
    mod = bc.importlib.import_module(type_id)
    variants = getattr(mod, "VARIANTS", {})
    out_id = type_id
    if plot or variants:
        plot = plot or next(iter(variants))
        for k, v in variants[plot].items():
            setattr(mod, k, v)
        out_id = bc.variant_name(type_id, plot)
    B = citykit.Building(type_id)
    mod.build(B)
    B.cut_parts()
    bc.lint(B)
    cams = []
    for c in opts("--cam"):
        v = [float(t) for t in c.split(",")]
        cams.append((v[0], v[1], v[2], v[3], v[4] if len(v) > 4 else -5.0, "cam%d" % len(cams)))
    if not cams and opts("--rooms"):
        cams = room_cams(B, int(opt("--rooms", 6)))
    if not cams:
        cams = auto_cams(B, int(opt("--auto", 4)))
    top = opt("--top", "")
    show = dress_filter(B, out_id, opt("--dress", "none"))
    tag = opt("--dress-tag", "")
    if tag:
        out_id = "%s_d%s" % (out_id, tag)
    shoot(B, out_id, cams, dress=show, samples=int(opt("--samples", 32)), res=opt("--res", "1120x700"), lens=float(opt("--lens", 20)),
          out=opt("--out", os.path.join(bc.ROOT, "renders", "city", "interior")), exposure=float(opt("--exposure", 0.6)),
          top=[float(t) for t in top.split(",")] if top else None, night="--night" in ARGS)


def dress_now(text):
    """"month=1,weekday=2,hour=9,since=4,weather=rain+wet,festival=new_year,open=1" -> the `now` of citykit.dress_visible."""
    now = {"since": 0, "day": 0, "hour": 12.0, "weekday": 0, "month": 6, "weather": set(), "festivals": set(),
           "festival_today": False, "open": True}
    for part in [t for t in text.split(",") if t]:
        k, v = part.split("=", 1)
        if k == "weather":
            now["weather"] = set(v.split("+"))
        elif k == "festival":
            now["festivals"] = set(v.split("+"))
            now["festival_today"] = True
        elif k == "open":
            now["open"] = v not in ("0", "false")
        elif k == "hour":
            now["hour"] = float(v)
        elif k == "visit":
            now["visit_hours"] = float(v)
        else:
            now[k] = int(v)
    now["day"] = now["day"] or 20000 + now["since"]
    return now


def dress_filter(B, plot, text):
    """The ids of B's dressing sets in the shot (see --dress)."""
    if text == "none":
        return set()
    if text == "all":
        return {d["id"] for d in B.dresses}
    now = dress_now(text)
    if "visit_hours" in now:
        now["visit_ago"] = {d["id"]: now["visit_hours"] for d in B.dresses if "visit" in d["when"]}
    return {d["id"] for d in B.dresses if citykit.dress_visible(d["when"], plot, d["id"], now)}


def shoot(B, out_id, cams, samples=32, res="1120x700", lens=20.0, out=None, exposure=0.6, top=None, sun=3.0, dress=(), night=False):
    """Render the Building B (already built and linted) from cams [(x, y, z, yaw, pitch, name)] to
    out/<out_id>_<n>_<name>.jpg; top = (z0, z1) adds the plan view. Returns the written paths."""
    bc.clear_scene()
    bc._MATS.clear()
    bc.to_object("SM_" + out_id, B.m)
    if B.detail.faces:
        bc.to_object("SM_%s_Detail" % out_id, B.detail)
    if B.win.faces and not night:     # at night the panes are left out: the dark sky shows through
        bc.to_object("SM_%s_Windows" % out_id, B.win, slots=B.win_slot, lit=set())
    for d in B.dresses:
        if d["id"] in (dress or ()):
            bc.to_object("SM_%s_Dress_%s" % (out_id, d["id"]), d["mesh"])
    if B.parts:                     # the moving parts (moving_parts.py), shut or --open 0..1
        bc.to_object("Parts_%s" % out_id, bc.moving_parts.posed(B, float(opt("--open", 0.0))))

    scn = bpy.context.scene
    scn.render.engine = "CYCLES"
    bc.cycles_device(scn)          # --gpu: Metal
    scn.cycles.samples = int(samples)
    scn.cycles.use_denoising = True
    scn.cycles.max_bounces = 6
    res = res.split("x")
    scn.render.resolution_x, scn.render.resolution_y = int(res[0]), int(res[1])
    scn.render.image_settings.file_format = "JPEG"
    scn.render.image_settings.quality = 86
    scn.view_settings.view_transform = "AgX"
    scn.view_settings.exposure = exposure
    world = bpy.data.worlds.new("w")
    scn.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.04, 0.06, 0.12, 1) if night else (0.55, 0.68, 0.9, 1)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.15 if night else 1.0
    if night:
        sun = 0.0
    sunob = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sunob.data.energy = sun
    sunob.rotation_euler = (math.radians(55), 0, math.radians(35))
    scn.collection.objects.link(sunob)
    for i, l in enumerate(B.lamps):
        if night and l["kind"] == "public":
            continue                  # a shut building at night: only its night lamps ("closed") and the stair lights
        ld = bpy.data.lights.new("lamp%d" % i, "POINT")
        ld.energy = l["lumens"] / 15.0 * 4.0
        ld.shadow_soft_size = 0.25
        hx = l["colour"]
        ld.color = tuple(int(hx[k:k + 2], 16) / 255.0 for k in (1, 3, 5))
        lo = bpy.data.objects.new("lamp%d" % i, ld)
        lo.location = (l["pos"][0], l["pos"][1], l["pos"][2] - 0.2)
        scn.collection.objects.link(lo)
    me = bpy.data.meshes.new("ground")
    s = 300
    me.from_pydata([(-s, -s, -0.02), (s, -s, -0.02), (s, s, -0.02), (-s, s, -0.02)], [], [[0, 1, 2, 3]])
    g = bpy.data.objects.new("ground", me)
    me.materials.append(bc.material("CT_Paving"))
    scn.collection.objects.link(g)

    out = out or os.path.join(bc.ROOT, "renders", "city", "interior")
    os.makedirs(out, exist_ok=True)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.lens = float(lens)
    cam.data.clip_start = 0.05
    scn.collection.objects.link(cam)
    scn.camera = cam
    written = []
    for i, (x, y, z, yaw, pitch, name) in enumerate(cams):
        cam.location = (x, y, z)
        cam.rotation_euler = look_dir(yaw, pitch).to_track_quat("-Z", "Y").to_euler()
        scn.render.filepath = os.path.join(out, "%s_%d_%s.jpg" % (out_id, i, name.replace("/", "_")))
        bpy.ops.render.render(write_still=True)
        written.append(scn.render.filepath)
        print("SHOT %s  eye (%.1f, %.1f, %.1f) yaw %.0f" % (os.path.relpath(scn.render.filepath, bc.ROOT), x, y, z, yaw))
    if top:
        z0, z1 = top
        xs = [v[0] for v in B.m.verts]
        ys = [v[1] for v in B.m.verts]
        cam.data.type = "ORTHO"
        cam.data.ortho_scale = max(max(xs) - min(xs), (max(ys) - min(ys)) * 1.6) + 2
        cam.location = ((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, z1)
        cam.rotation_euler = (0, 0, 0)
        cam.data.clip_start = 0.01
        cam.data.clip_end = z1 - z0 + 0.5
        # the ceiling lamps sit above the cut: light the plan evenly instead
        world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.2
        fill = bpy.data.objects.new("fill", bpy.data.lights.new("fill", "SUN"))
        fill.data.energy = 4.0
        fill.data.use_shadow = False
        scn.collection.objects.link(fill)
        scn.view_settings.exposure = -1.2
        scn.render.filepath = os.path.join(out, "%s_top_%g.jpg" % (out_id, z0))
        bpy.ops.render.render(write_still=True)
        written.append(scn.render.filepath)
        print("SHOT %s  plan of z %.1f..%.1f (x right, y up)" % (os.path.relpath(scn.render.filepath, bc.ROOT), z0, z1))
    return written


if __name__ == "__main__":
    main()
