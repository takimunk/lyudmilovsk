"""Rigs a generated character model (one textured mesh from hi3d, T-pose) on the shared human skeleton.

    Blender -b -P blender/characters/rig_character.py -- nao [--preview]

Reads blender/characters/<id>/character.json (height, donor body, face budget, skirt) and gen/model.glb; writes
blender/characters/<id>/export/human_<id>.glb (armature root/pelvis/... exactly as SK_Human_Skeleton, one skinned mesh,
material <id>.body) for unreal/scripts/import_character.py, and --preview renders renders/characters/<id>_*.png.

How (the standard, docs/characters.md):
  1. The donor is a MakeHuman human of the cast (blender/humans/export/human_<donor>.glb, built by build_humans.py):
     its skeleton is SK_Human_Skeleton's bone for bone, and its skin weights are the house's.
  2. The donor's arms are posed into the generated T-pose by rotating the bones rigidly (frames and rolls kept, so every
     shared clip, which stores local rotations, moves the new body the same way) and that pose becomes the rest pose.
  3. The donor (bones and body) is fitted to the model: uniform scale to the height, then the arm chains stretched along
     X to the model's arm span; knees and ankles moved into the middle of the model's legs (fit_legs).
  4. The model is cleaned (one mesh, feet on the floor at the origin, facing -Y) and decimated to the face budget, then
     takes the donor's weights (nearest surface). Cloth far from the body below the hips (a skirt) is blended toward
     the pelvis so it doesn't split between the legs.
"""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
ARM_CHAINS = {s: ["upperarm_" + s, "lowerarm_" + s, "hand_" + s] for s in ("l", "r")}


def log(m):
    print("RIG " + m, flush=True)


def import_glb(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path, bone_heuristic="BLENDER")
    return [o for o in bpy.data.objects if o not in before]


def world_co(o):
    n = len(o.data.vertices)
    co = np.empty(n * 3)
    o.data.vertices.foreach_get("co", co)
    co = co.reshape(n, 3)
    m = np.array(o.matrix_world)
    return co @ m[:3, :3].T + m[:3, 3]


def set_world_co(o, co):
    m = np.array(o.matrix_world.inverted())
    o.data.vertices.foreach_set("co", (co @ m[:3, :3].T + m[:3, 3]).ravel())
    o.data.update()


# ---------------------------------------------------------------------------------------------- the model

def load_model(path, height):
    objs = [o for o in import_glb(path) if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    m = bpy.context.view_layer.objects.active
    bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    co = world_co(m)
    lo, hi = co.min(0), co.max(0)
    s = height / (hi[2] - lo[2])
    centre = np.array([(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2]])
    set_world_co(m, (co - centre) * s)
    log("model: %d verts, %d faces, raw height %.3f -> %.3f m" % (len(m.data.vertices), len(m.data.polygons), hi[2] - lo[2], height))
    return m


def decimate(m, faces, protect=None):
    n = len(m.data.polygons)
    if n <= faces:
        return
    mod = m.modifiers.new("decimate", "DECIMATE")
    mod.ratio = faces / n
    mod.use_collapse_triangulate = True
    if protect:
        mod.vertex_group = protect_group(m, protect)
    bpy.context.view_layer.objects.active = m
    bpy.ops.object.modifier_apply(modifier=mod.name)
    log("decimated %d -> %d faces" % (n, len(m.data.polygons)))


def protect_group(m, zones):
    """Thin parts the collapse would cut to polygons (round glasses became octagons): vertices in each zone's box
    (x0, x1, y0, y1, z0, z1, metres), optionally only the dark warm ones (a brown frame, not the skin round it), get a
    lower decimation weight (1 = decimated as usual)."""
    co = world_co(m)
    w = np.ones(len(co))
    col = None
    for z in zones:
        x0, x1, y0, y1, z0, z1 = z["box"]
        sel = (co[:, 0] > x0) & (co[:, 0] < x1) & (co[:, 1] > y0) & (co[:, 1] < y1) & (co[:, 2] > z0) & (co[:, 2] < z1)
        if z.get("dark_warm"):
            if col is None:
                img = base_image(m)
                W, H = img.size
                px = np.empty(W * H * 4, np.float32)
                img.pixels.foreach_get(px)
                col = vertex_colours(m, img, px.reshape(H, W, 4))
            sel &= (col[:, 0] < 0.5) & (col[:, 0] - col[:, 2] > 0.08)
        if z.get("dark"):                                  # black frames
            if col is None:
                img = base_image(m)
                W, H = img.size
                px = np.empty(W * H * 4, np.float32)
                img.pixels.foreach_get(px)
                col = vertex_colours(m, img, px.reshape(H, W, 4))
            sel &= col.mean(1) < (z["dark"] if z["dark"] is not True else 0.2)
        w[sel] = np.minimum(w[sel], z.get("weight", 0.8))
        log("protect: %d vertices at weight %.2f" % (sel.sum(), z.get("weight", 0.8)))
    g = m.vertex_groups.new(name="protect")
    for val in np.unique(w):
        g.add([int(i) for i in np.nonzero(w == val)[0]], float(val), "REPLACE")
    return g.name


def fix_flipped(m):
    """The collapse leaves single faces turned over (normal against all its neighbours'): with the two-sided M_HumanFace
    they are lit from behind, a dark speck in the game (Tanya Orlova's apron). Flip each back."""
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(m.data)
    bm.faces.ensure_lookup_table()
    flip = []
    for f in bm.faces:
        nb = {g for e in f.edges for g in e.link_faces if g is not f}
        if len(nb) >= 2:
            avg = sum((g.normal for g in nb), Vector())
            if avg.length > 1e-6 and f.normal.dot(avg.normalized()) < -0.5:
                flip.append(f)
    bmesh.ops.reverse_faces(bm, faces=flip)
    bm.to_mesh(m.data)
    bm.free()
    log("flipped faces turned back: %d" % len(flip))


def clean(m, min_island=40, weld=0.0005):
    """Welds duplicate vertices and drops tiny loose islands (specks the generator leaves around the model)."""
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(m.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=weld)
    bm.verts.ensure_lookup_table()
    seen, drop = set(), []
    for v in bm.verts:
        if v.index in seen:
            continue
        stack, island = [v], []
        seen.add(v.index)
        while stack:
            a = stack.pop()
            island.append(a)
            for e in a.link_edges:
                b = e.other_vert(a)
                if b.index not in seen:
                    seen.add(b.index)
                    stack.append(b)
        if len(island) < min_island:
            drop.extend(island)
    bmesh.ops.delete(bm, geom=drop, context="VERTS")
    bm.to_mesh(m.data)
    bm.free()
    log("cleaned: %d specks' vertices removed, %d verts left" % (len(drop), len(m.data.vertices)))


def optimize(m, spec):
    """Game budget (docs/characters.md): the generator's ~2M faces become `faces` triangles, smooth shaded; the detail
    lost is baked from a 400k copy into a `texture`-sized normal map; the base colour is scaled to the same size."""
    # character.json min_island: bigger loose shells to drop (Masha's model has floating lid and lash shells by her eyes)
    # character.json weld: a model with cracks the collapse tears open (Sorokin: 75 cm slivers at 0.5 mm, none at 2 mm)
    clean(m, spec.get("min_island", 40), spec.get("weld", 0.0005))
    tex = spec.get("texture", 2048)
    high = None
    if spec.get("bake_normal", True):
        decimate(m, 400000)
        high = m.copy()
        high.data = m.data.copy()
        bpy.context.scene.collection.objects.link(high)
        high.data.materials[0] = m.data.materials[0].copy()      # the bake target lives only in the low one's material
    zones = list(spec.get("protect", []))
    if spec.get("face_protect"):                  # the face's front keeps more of the budget (lips and lids in shards)
        h = world_co(m)[:, 2].max()
        zones.append({"box": [-0.085 * h / 1.7, 0.085 * h / 1.7, -1, -0.03, 0.83 * h, 0.95 * h], "weight": 0.9})
    decimate(m, spec.get("faces", 24000), zones)
    if "protect" in m.vertex_groups:
        m.vertex_groups.remove(m.vertex_groups["protect"])
    fix_flipped(m)
    for p in m.data.polygons:
        p.use_smooth = True
    mat = m.data.materials[0]
    nodes = mat.node_tree.nodes
    bsdf = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    base = next((l.from_node for l in mat.node_tree.links if l.to_socket == bsdf.inputs["Base Color"]), None)
    if base is not None and base.image and base.image.size[0] > tex:
        downscale(base.image, m, tex)
    for l in list(mat.node_tree.links):                      # metal/roughness: the master has fixed values
        if l.to_socket in (bsdf.inputs["Metallic"], bsdf.inputs["Roughness"]):
            mat.node_tree.links.remove(l)
    bsdf.inputs["Metallic"].default_value = 0.0
    if high is not None:                                     # baked at the end, on the final face (face_rig.py
        high.hide_render = True                              # subdivides and rounds it)
        PENDING_BAKE[:] = [high, mat, bsdf, tex]


def downscale(img, m, tex):
    """8K -> `tex`: each texel the average of the covered big texels under it only (the gutter's black or a
    neighbouring island never enters an island's edge), then the gutter filled from the nearest island (texfill.py)."""
    import texfill
    W, H = img.size
    f = W // tex
    px = texfill.image_px(img)
    mask = texfill.covered(m.data, W, H)
    small, ok = texfill.masked_downscale(px, mask, f)
    del px
    small[..., 3] = 1.0
    texfill.fill(small, ok)
    small[..., 3] = 1.0
    img.scale(tex, tex)
    texfill.set_px(img, small)
    log("base colour %d -> %d over the islands only (%.0f%% gutter refilled)" % (W, tex, 100 * (1 - ok.mean())))


PENDING_BAKE = []
HAND_NORMALS = []   # (x0, y0, normals) of the grafted hands' own texels (replace_hands): pasted over the baked map


def bake_pending(m):
    if PENDING_BAKE:
        high, mat, bsdf, tex = PENDING_BAKE
        high.hide_render = False
        bake_normal(m, high, mat, bsdf, tex)
        bpy.data.objects.remove(high)
        PENDING_BAKE.clear()


def bake_normal(low, high, mat, bsdf, size):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.samples = 1
    sc.cycles.device = "CPU"
    img = bpy.data.images.new(low.name + "_normal", size, size, alpha=False, float_buffer=False)
    img.colorspace_settings.name = "Non-Color"
    nodes = mat.node_tree.nodes
    tn = nodes.new("ShaderNodeTexImage")
    tn.image = img
    nodes.active = tn
    bpy.ops.object.select_all(action="DESELECT")
    high.select_set(True)
    low.select_set(True)
    bpy.context.view_layer.objects.active = low
    bpy.ops.object.bake(type="NORMAL", use_selected_to_active=True, cage_extrusion=0.006, max_ray_distance=0.02,
                        margin=16, normal_space="TANGENT")
    # rays that hit the wrong surface (layered cloth, the cut-off mittens) leave texels pointing sideways (yellow-green
    # in the map, blue under 0.6): dark blotches under a low sun in the game (Tanya Orlova's apron) -> refilled from
    # the good texels round them (2026-12-22; were set flat, which left shards on a bent knee where the neighbours lean)
    px = np.empty(size * size * 4, np.float32)
    img.pixels.foreach_get(px)
    px = px.reshape(size, size, 4)
    bad = px[:, :, 2] < 0.6
    log("normal map: %d sideways texels refilled" % bad.sum())
    # the grafted hands' texels: their own relief (replace_hands), not whatever the rays found round the cut
    for x0, y0, nrm in HAND_NORMALS:
        px[y0:y0 + nrm.shape[0], x0:x0 + nrm.shape[1], :3] = nrm
    # the gutter: the nearest island's normals (mips of the edge texels stay the island's own)
    import texfill
    m = texfill.covered(low.data, size, size, 1) & ~bad
    for x0, y0, nrm in HAND_NORMALS:
        m[y0:y0 + nrm.shape[0], x0:x0 + nrm.shape[1]] = True
    px[..., 3] = 1.0
    texfill.fill(px, m)
    v = px[..., :3] * 2 - 1
    v /= np.maximum(np.linalg.norm(v, axis=2, keepdims=True), 1e-6)
    px[..., :3] = v * 0.5 + 0.5
    img.pixels.foreach_set(px.ravel())
    img.file_format = "PNG"
    nm = nodes.new("ShaderNodeNormalMap")
    mat.node_tree.links.new(tn.outputs["Color"], nm.inputs["Color"])
    mat.node_tree.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    img.pack()
    log("normal map baked %dx%d" % (size, size))


def silhouette(co):
    """Arm span at shoulder height, and the stance: what the fit needs from the model."""
    h = co[:, 2].max()
    arms = co[(co[:, 2] > 0.70 * h) & (co[:, 2] < 0.86 * h)]
    feet = co[co[:, 2] < 0.04 * h]
    return {"span_l": arms[:, 0].max(), "span_r": -arms[:, 0].min(), "arm_z": float(np.median(arms[np.abs(arms[:, 0]) > 0.3 * h][:, 2])),
            "foot_l": float(feet[feet[:, 0] > 0][:, 0].mean()), "foot_r": float(-feet[feet[:, 0] < 0][:, 0].mean()), "height": h}


# ---------------------------------------------------------------------------------------------- the donor

def load_donor(path):
    new = import_glb(path)
    arm = next(o for o in new if o.type == "ARMATURE")
    body = next(o for o in new if o.type == "MESH" and o.parent == arm)
    for o in new:
        if o not in (arm, body):
            bpy.data.objects.remove(o)
    if body.data.shape_keys:
        body.shape_key_clear()
    for o in (arm, body):                                    # the donor's own clips are not needed
        if o.animation_data:
            o.animation_data_clear()
    for a in list(bpy.data.actions):
        bpy.data.actions.remove(a)
    for b in arm.pose.bones:                                 # the importer leaves the first clip's frame posed
        b.matrix_basis = Matrix()
    bpy.context.view_layer.update()
    return arm, body


def apply_pose_as_rest(arm, body):
    """Bakes the current pose into the body and makes it the armature's rest pose."""
    bpy.context.view_layer.update()
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = body
    mod = next(md for md in body.modifiers if md.type == "ARMATURE")
    keep = mod.name
    bpy.ops.object.modifier_copy(modifier=keep)
    bpy.ops.object.modifier_apply(modifier=keep)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="POSE")
    bpy.ops.pose.select_all(action="SELECT")
    bpy.ops.pose.armature_apply(selected=False)
    bpy.ops.object.mode_set(mode="OBJECT")


def t_pose(arm, body, arm_z=None):
    """Rotates each arm chain rigidly so it points straight out along +-X (bone frames and rolls ride along)."""
    pb = arm.pose.bones
    for side, chain in ARM_CHAINS.items():
        out = Vector((1 if side == "l" else -1, 0, 0))
        for name in chain:
            bpy.context.view_layer.update()
            b = pb[name]
            mw = arm.matrix_world @ b.matrix
            head = mw.translation
            child = [c for c in b.children if c.name in chain]
            tail = (arm.matrix_world @ child[0].matrix).translation if child else (arm.matrix_world @ b.tail)
            d = (tail - head).normalized()
            q = d.rotation_difference(out)
            rot = Matrix.Translation(head) @ q.to_matrix().to_4x4() @ Matrix.Translation(-head)
            b.matrix = arm.matrix_world.inverted() @ rot @ mw
    apply_pose_as_rest(arm, body)


def bone_points(arm):
    return {b.name: (arm.matrix_world @ b.head_local, arm.matrix_world @ b.tail_local) for b in arm.data.bones}


def warp_donor(arm, body, fn):
    """Moves the donor's bone joints and body vertices by the same point map fn (Nx3 -> Nx3).
    Bones are moved in edit mode by their heads/tails; only lengths along each arm change, so the frames keep their rolls."""
    set_world_co(body, fn(world_co(body)))
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    inv = arm.matrix_world.inverted()
    mw = arm.matrix_world
    for e in arm.data.edit_bones:
        roll = e.roll
        h = fn(np.array([tuple(mw @ e.head)]))[0]
        t = fn(np.array([tuple(mw @ e.tail)]))[0]
        e.head = inv @ Vector(h)
        e.tail = inv @ Vector(t)
        e.roll = roll
    bpy.ops.object.mode_set(mode="OBJECT")


def fit_donor(arm, body, target):
    co = world_co(body)
    h = co[:, 2].max()
    s = target["height"] * target.get("donor_height_share", 0.985) / h      # the model's hair stands a little higher
    warp_donor(arm, body, lambda p: p * s)
    src = silhouette(world_co(body))
    pts = bone_points(arm)
    for side, sign in (("l", 1), ("r", -1)):
        sx = abs(pts["upperarm_" + side][0].x)
        k = (target["span_" + side] - sx) / (src["span_" + side] - sx)
        dz = target["arm_z"] - src["arm_z"]

        def f(p, sx=sx, k=k, sign=sign, dz=dz):
            q = p.copy()
            m = (q[:, 0] * sign) > sx
            q[m, 0] = sign * (sx + (q[m, 0] * sign - sx) * k)
            q[m, 2] += dz * np.clip((q[m, 0] * sign - sx) / 0.15, 0, 1)
            return q
        warp_donor(arm, body, f)
        log("arm %s: span %.3f -> %.3f (x%.3f), height %+.3f" % (side, src["span_" + side], target["span_" + side], k, dz))


def leg_centre(co, z, sign, h):
    """The middle of one leg's cross-section at height z (bounding box centre, x, y), or None where it isn't a
    clean leg (a skirt or a coat joins both legs there)."""
    s = co[(np.abs(co[:, 2] - z) < 0.012) & (co[:, 0] * sign > 0.012)]
    if len(s) < 12:
        return None
    w = s[:, 0].max() - s[:, 0].min()
    if w > 0.13 * h or s[:, 0].min() * sign < 0.0:
        return None
    return np.array([(s[:, 0].max() + s[:, 0].min()) / 2, (s[:, 1].max() + s[:, 1].min()) / 2])


def unbend_arms(model, spec):
    """Some generated models stand in an A-pose (Dasha Kimura: arms ~30 deg down) and the rig wants a T. On a 400k copy:
    the donor in the model's own A (its arms turned down by the model's angle, scaled, centred) lends its weights, its
    arms are raised to the horizontal and the model follows (an armature applied as a shape), so the shoulder bends as a
    body does instead of a rigid swing. The donor goes away again; everything after sees a T-posed model."""
    clean(model)
    decimate(model, 400000)
    h = world_co(model)[:, 2].max()
    arm, body = load_donor(os.path.join(ROOT, spec["donor"]))
    t_pose(arm, body)
    s = h * spec.get("donor_height_share", 0.985) / world_co(body)[:, 2].max()
    warp_donor(arm, body, lambda p: p * s)
    centre_body(arm, body, world_co(model))
    co = world_co(model)
    pts = bone_points(arm)
    pb = arm.pose.bones
    angles = {}
    for side, sign in (("l", 1), ("r", -1)):
        sh = pts["upperarm_" + side][0]
        tip = co[np.argmax(sign * co[:, 0])]
        angles[side] = math.atan2(sh.z - tip[2], sign * (tip[0] - sh.x))
        log("A-pose: arm %s %.1f deg below the horizontal" % (side, math.degrees(angles[side])))

    def swing(down):
        for side, sign in (("l", 1), ("r", -1)):
            bpy.context.view_layer.update()
            b = pb["upperarm_" + side]
            mw = b.matrix.copy()
            head = mw.translation.copy()
            a = sign * angles[side] * (1 if down else -1)
            b.matrix = Matrix.Translation(head) @ Matrix.Rotation(a, 4, "Y") @ Matrix.Translation(-head) @ mw
    swing(True)
    apply_pose_as_rest(arm, body)
    for g in body.vertex_groups:
        if g.name not in model.vertex_groups:
            model.vertex_groups.new(name=g.name)
    mod = model.modifiers.new("weights", "DATA_TRANSFER")
    mod.object = body
    mod.use_vert_data = True
    mod.data_types_verts = {"VGROUP_WEIGHTS"}
    mod.vert_mapping = "POLYINTERP_NEAREST"
    mod.layers_vgroup_select_src = "ALL"
    mod.layers_vgroup_select_dst = "NAME"
    bpy.context.view_layer.objects.active = model
    bpy.ops.object.modifier_apply(modifier=mod.name)
    md = model.modifiers.new("unbend", "ARMATURE")
    md.object = arm
    swing(False)
    bpy.context.view_layer.update()
    bpy.context.view_layer.objects.active = model
    bpy.ops.object.modifier_apply(modifier=md.name)
    model.vertex_groups.clear()
    for o in (body, arm):
        bpy.data.objects.remove(o)
    log("A-pose: arms raised to the T")


def centre_body(arm, body, mco):
    """The generated model is centred on its bounding box (hair, a bag, the arms' T), the donor on its own feet: shift
    the donor so its hips' cross-section has the same middle as the model's (front/back and sideways)."""
    z = bone_points(arm)["thigh_l"][0].z + 0.03
    dco = world_co(body)
    ms, ds = (c[np.abs(c[:, 2] - z) < 0.015] for c in (mco, dco))
    ms = ms[np.abs(ms[:, 0]) < 0.3]
    d = np.array([(ms[:, i].max() + ms[:, i].min() - ds[:, i].max() - ds[:, i].min()) / 2 for i in (0, 1)] + [0.0])
    warp_donor(arm, body, lambda p: p + d)
    log("body centred on the model's hips: %+.3f %+.3f m" % (d[0], d[1]))


def fit_legs(arm, body, mco, h):
    """Moves the donor's knees and ankles into the middle of the model's legs (the generated stance is wider than
    the MakeHuman donor's): rotations then swing the model's legs about their own joints, so they don't cross.
    The hip joint stays; below it each leg is shifted sideways and front/back, growing to the knee's and the ankle's
    offsets, faded out toward the body's midline."""
    pts = bone_points(arm)
    dco = world_co(body)
    for side, sign in (("l", 1), ("r", -1)):
        hip, knee, ankle = (pts[b + "_" + side][0].z for b in ("thigh", "calf", "foot"))
        off = {}
        for nm, z in (("knee", knee), ("ankle", ankle + 0.02)):
            m, d = leg_centre(mco, z, sign, h), leg_centre(dco, z, sign, h)
            off[nm] = None if m is None or d is None else m - d
        if off["ankle"] is None:
            log("legs %s: no clean ankle section, kept" % side)
            continue
        if off["knee"] is None:                                  # under a skirt: halfway, as a straight leg would be
            off["knee"] = off["ankle"] * (hip - knee) / (hip - ankle)
        dk, da = off["knee"], off["ankle"]

        def f(p, hip=hip, knee=knee, ankle=ankle, dk=dk, da=da, sign=sign):
            q = p.copy()
            z = q[:, 2]
            t_k = np.clip((hip - z) / (hip - knee), 0, 1)
            t_a = np.clip((knee - z) / (knee - ankle), 0, 1)
            d = dk[None, :] * t_k[:, None] + (da - dk)[None, :] * t_a[:, None]
            fade = np.clip(q[:, 0] * sign / 0.05, 0, 1) * (z < hip)
            q[:, 0] += d[:, 0] * fade
            q[:, 1] += d[:, 1] * fade
            return q
        warp_donor(arm, body, f)
        log("legs %s: knee %+.3f %+.3f, ankle %+.3f %+.3f m" % (side, dk[0], dk[1], da[0], da[1]))


# ---------------------------------------------------------------------------------------------- weights

def select_beyond(o, cut, sign, mat_name=None):
    """Vertex indices of `o` past x = cut on the arm's side (sign*x > sign*cut), optionally only `mat_name`'s faces."""
    co = world_co(o)
    far = sign * co[:, 0] > sign * cut
    if mat_name is not None:
        slot = next(i for i, s in enumerate(o.material_slots) if s.material and s.material.name == mat_name)
        keep = np.zeros(len(co), bool)
        for p in o.data.polygons:
            if p.material_index == slot:
                keep[list(p.vertices)] = True
        far &= keep
    return far


def delete_verts(o, mask):
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bm.verts.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.verts[i] for i in np.nonzero(mask)[0]], context="VERTS")
    bm.to_mesh(o.data)
    bm.free()


def base_image(m):
    mat = m.data.materials[0]
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    return next(l.from_node for l in mat.node_tree.links if l.to_socket == bsdf.inputs["Base Color"]).image


def vertex_colours(m, img, px):
    """Each vertex's base colour (the texel under its first loop's UV)."""
    W, H = img.size
    uv = np.empty(len(m.data.loops) * 2)
    m.data.uv_layers[0].data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2)
    li = np.empty(len(m.data.loops), int)
    m.data.loops.foreach_get("vertex_index", li)
    vuv = np.zeros((len(m.data.vertices), 2))
    vuv[li] = uv
    x = np.clip((vuv[:, 0] % 1) * W, 0, W - 1).astype(int)
    y = np.clip((vuv[:, 1] % 1) * H, 0, H - 1).astype(int)
    return px[y, x, :3]


ARM_STATS = {}                        # sign -> (forearm hue off the face's skin, brightness ratio), for the pair
SKIN_CUFF = set()                     # sides whose cuff was found where the hand's own skin starts (measured, not guessed)


def find_cuff(m, sign, px, img, step=0.005, bare=None, wrist=None):
    """Where the sleeve ends, walking in from the fingertips: the first slice where under half the vertices are
    skin-coloured (warm: red over blue; a grey jacket or a green cuff is not, the painted finger gaps are only darker),
    if that lies 12-28 cm from the tips; otherwise (a beige cardigan is as warm as skin) where the arm's thickness jumps
    most from one slice to the next (the sleeve's open edge stands off the wrist)."""
    co = world_co(m)
    col = vertex_colours(m, img, px)
    a = sign * co[:, 0]
    tip = a.max()
    like = (col[:, 0] - col[:, 2] > 0.07) & (col[:, 0] > 0.3)
    skin = np.median(col[(a > tip - 0.06) & like], 0)
    # 2026-12-22: skin = the fingertips' own hue (chromaticity within 0.018), not just "warm": a cream cardigan is warm
    # too (Crowd_12, Galina), and the walk ran past its cuff up the forearm
    chroma = lambda c: c[..., :2] / np.maximum(c.sum(-1, keepdims=True), 1e-4)
    like = like & (np.linalg.norm(chroma(col) - chroma(skin), axis=-1) < 0.025)
    # the skin reference is the face's (cheeks and nose: the projected portrait); the fingertips are a mitten's paint,
    # often another hue (Girl_b, Crowd_13: no skin found on the hand at all, the cut went 10 cm into the hand)
    top = co[:, 2].max()
    face = (np.abs(co[:, 0]) < 0.035) & (co[:, 2] < top - 0.11) & (co[:, 2] > top - 0.2)
    face &= co[:, 1] < np.percentile(co[face, 1], 30) if face.any() else face
    face &= (col[:, 0] - col[:, 2] > 0.05) & (col[:, 0] > 0.25)
    fskin = np.median(col[face], 0) if face.sum() > 10 else skin
    vl = col.sum(1) / max(fskin.sum(), 1e-4)
    like_tip = like                    # the fingertips' own hue: the hand's skin when walking out onto the hand
    like = (np.linalg.norm(chroma(col) - chroma(fskin), axis=-1) < 0.035) & (vl > 0.55) & (vl < 1.7)
    lo, hi = tip - 0.28, tip - 0.12
    if wrist is not None:              # the fitted donor's wrist joint (sign * x): the cuff lies 9 cm up to 1.5 cm past it
        lo, hi = wrist - 0.09, wrist + 0.015
    # a bare forearm (Nao's short sleeves): no sleeve to cut at -> None. Told by character.json hands.bare, else:
    # the forearm is the fingertips' own colour nearly all the way, and its thickness never steps (a cuff stands off)
    if bare is None:
        # the forearm itself (12 cm up to 1 cm short of the wrist joint) against the face's skin (cheeks and nose: the
        # projected portrait, reliable), by hue: skin -> bare; a cream cardigan (Galina, Crowd_12) is warm too but
        # yellower. The fingertips are no reference (a mitten's paint), nor is thickness (the mitten bulges).
        w0 = wrist if wrist is not None else tip - 0.17
        fore = (a > w0 - 0.12) & (a < w0 - 0.01)
        # measured 2026-12-22: bare forearms (Streamer, Guy_a, Kid_boy) 0.022-0.029 from the face's hue, paler or as
        # bright; cream cardigans (Galina, Crowd_12) 0.045-0.050; a dark brown sweater (Owner) has a skin-like hue but a
        # quarter of the face's brightness
        fc = col[fore]
        dist = float(np.median(np.linalg.norm(chroma(fc) - chroma(fskin), axis=-1))) if len(fc) else 1.0
        lum = float(np.median(fc.sum(1)) / max(fskin.sum(), 1e-4)) if len(fc) else 0.0
        bare = bool(dist < 0.036 and 0.7 < lum < 1.5)
        ARM_STATS[sign] = (dist, lum)
        log("arm %s: forearm %s vs face skin %s: hue off %.3f, brightness x%.2f -> %s" % (
            "l" if sign > 0 else "r", np.round(np.median(fc, 0), 2).tolist() if len(fc) else None,
            np.round(fskin, 2).tolist(), dist, lum, "bare" if bare else "sleeve"))
    if bare:
        return None, fskin
    x = min(tip - 0.03, hi)            # from the wrist up (the mitten's painted gaps are not skin either)
    prof = []
    seen = False
    while x > lo:
        s = (a > x - step) & (a <= x)
        prof.append("%.0f" % (100 * like[s].mean()) if s.sum() > 3 else "-")
        if s.sum() > 3 and like[s].mean() >= 0.5:
            seen = True
        elif s.sum() > 3 and seen:                       # skin first, then the sleeve
            log("cuff by colour at %.3f (skin %% from the wrist up: %s)" % (x, " ".join(prof)))
            return sign * x, fskin
        x -= step
    log("no cuff by colour (skin %% from the wrist up: %s)" % " ".join(prof))
    if wrist is not None and not seen:   # no skin anywhere up the forearm: the sleeve reaches the hand (Crowd_12, Galina)
        # the sleeve ends where the hand's skin starts, walking out from the wrist joint (Crowd_11's ribbed cuff
        # reaches over the back of the hand: cut at the joint, it was lost)
        x = wrist
        while x < tip - 0.03:
            s = (a > x) & (a <= x + step)
            if s.sum() > 3 and (like | like_tip)[s].mean() >= 0.5:
                break
            x += step
        if x > wrist + 0.05:           # no skin on the hand either: keep the cut at the joint
            x = wrist + 0.005
        log("cuff at the hand's skin, %.0f mm past the wrist joint" % (1000 * (x - wrist)))
        SKIN_CUFF.add(sign)
        return sign * max(x, wrist - 0.005), fskin
    step = max(step, 0.01)                               # a decimated forearm has few vertices per 5 mm
    xs = np.arange(tip - 0.03, lo - step, -step)
    th = []
    for x in xs:
        s = (a > x - step) & (a <= x)
        th.append(np.percentile(co[s, 2], 95) - np.percentile(co[s, 2], 5) if s.sum() > 4 else np.nan)
    th = np.array(th)
    for i in range(1, len(th)):                          # an empty slice takes its neighbour's (no fake 0 -> 5 cm jump)
        if np.isnan(th[i]):
            th[i] = th[i - 1]
    th = np.nan_to_num(th, nan=np.nanmin(th) if not np.isnan(th).all() else 0.0)
    jump = np.diff(th)                                   # inward: positive where the next slice is thicker
    ok = (xs[1:] <= hi) & (xs[1:] >= lo)
    k = int(np.argmax(np.where(ok, jump, -1)))
    log("cuff by thickness: %.3f -> %.3f m at %.3f" % (th[k], th[k + 1], xs[k + 1]))
    return sign * xs[k], fskin


def paint_uv_tris(px, uv_tris, colour, grow=4):
    """Fills the texels under UV triangles (n x 3 x 2, 0..1) with one colour, `grow` texels wider."""
    H, W = px.shape[:2]
    mask = np.zeros((H, W), bool)
    for t in uv_tris:
        p = t * (W, H)
        x0, y0 = np.floor(p.min(0)).astype(int) - grow
        x1, y1 = np.ceil(p.max(0)).astype(int) + grow
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, W - 1), min(y1, H - 1)
        if x1 < x0 or y1 < y0:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        (ax, ay), (bx, by), (cx, cy) = p
        d = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(d) < 1e-9:
            continue
        l1 = ((by - cy) * (gx - cx) + (cx - bx) * (gy - cy)) / d
        l2 = ((cy - ay) * (gx - cx) + (ax - cx) * (gy - cy)) / d
        l3 = 1 - l1 - l2
        e = grow / max(abs(d) ** 0.5, 1.0)
        mask[y0:y1 + 1, x0:x1 + 1] |= (l1 > -e) & (l2 > -e) & (l3 > -e)
    px[mask, :3] = colour
    return mask


def replace_hands(model, body, arm, spec):
    """The generator fuses the fingers into mittens (hi3d, every adult so far): each hand is cut off at the wrist and
    the donor's own hand (MakeHuman skin, five fingers, its 15 finger bones) is set in its place, a few centimetres of
    its wrist reaching back into the sleeve. Its weights come from the donor like the rest (transfer_weights).

    Its look (2026-12-22; before, every corner pointed at one texel of flat skin: rubber gloves): the hand keeps the
    donor's own UV layout, moved into the biggest free square of the model's atlas (the mittens' islands are free
    now), and that square is painted with the donor's skin picture (nails, knuckles, palm lines, the palm lighter than
    the back) re-toned to this model's wrist (the skin the model shows just past its cuff, so the seam carries on in
    the same colour); its normal map texels are a relief from the same picture (HAND_NORMALS, pasted over the bake).
    The cut is made at the cuff itself (`cut` 0 by default), so the sleeve's own edge hides the join. The high copy for
    the normal bake loses the mitten too, so the fingers don't take its folds."""
    import re                                    # "<donor>.body", or ".body.001" when a donor was loaded before
    import texfill
    slot = next(s for s in body.material_slots if s.material and re.search(r"\.body(\.\d+)?$", s.material.name))
    skin = slot.material.name
    dimg = next(n.image for n in slot.material.node_tree.nodes if n.type == "TEX_IMAGE" and n.image
                and n.image.colorspace_settings.name != "Non-Color")
    dpx = texfill.image_px(dimg)[..., :3]
    cutoff, overlap = spec.get("cut", 0.0), spec.get("overlap", 0.04)
    high = PENDING_BAKE[0] if PENDING_BAKE else None
    img = base_image(model)
    W, H = img.size
    px = texfill.image_px(img)
    sides = []
    pts = bone_points(arm)
    found = {}
    for side, sign in (("l", 1), ("r", -1)):
        found[side] = find_cuff(model, sign, px, img, bare=spec.get("bare"), wrist=sign * pts["hand_" + side][0].x)
    # the sleeves are a pair: where the two cuffs (measured from each wrist joint) disagree by over 2.5 cm, both take
    # the one nearer its wrist (a stray colour or thickness step sent one up the forearm: Galina, Crowd_12)
    if all(found[s][0] is not None for s in "lr") and len(SKIN_CUFF) == 2:
        # both sleeves reach over the hands: a pair, both end where the hand's skin shows on the side that sees it later
        off = {s: abs(found[s][0]) - abs(pts["hand_" + s][0].x) for s in "lr"}
        far = max(off.values())
        for s, sign in (("l", 1), ("r", -1)):
            found[s] = (sign * (abs(pts["hand_" + s][0].x) + far), found[s][1])
        log("both sleeves over the hands: cut %+.3f m past the wrists" % far)
    elif all(found[s][0] is not None for s in "lr"):
        off = {s: abs(found[s][0]) - abs(pts["hand_" + s][0].x) for s in "lr"}
        if abs(off["l"] - off["r"]) > 0.025:
            keep = min("lr", key=lambda s: abs(off[s]))
            for s, sign in (("l", 1), ("r", -1)):
                found[s] = (sign * (abs(pts["hand_" + s][0].x) + off[keep]), found[s][1])
            log("cuffs disagreed (%+.3f / %+.3f m from the wrists): both at %+.3f" % (off["l"], off["r"], off[keep]))
    # the arms are a pair: one bare and one sleeved means a borderline hue on one side (Hayashi's pale forearms, 0.036
    # and 0.047 off her face) -> both bare if the pair's mean is skin-like, else both sleeved
    if (found["l"][0] is None) != (found["r"][0] is None) and len(ARM_STATS) == 2 and spec.get("bare") is None:
        d = np.mean([v[0] for v in ARM_STATS.values()])
        lum_ok = all(0.5 < v[1] < 1.5 for v in ARM_STATS.values())     # a forearm's underside in shade (Girl_a 0.58)
        both = bool(d < 0.042 and lum_ok)
        log("arms disagreed (bare/sleeve): mean hue off %.3f -> both %s" % (d, "bare" if both else "sleeved"))
        SKIN_CUFF.clear()
        for side, sign in (("l", 1), ("r", -1)):
            found[side] = find_cuff(model, sign, px, img, bare=both, wrist=sign * pts["hand_" + side][0].x)
    if os.environ.get("CUFF_ONLY"):                      # a check of the cuff search only (no files written)
        log("CUFF_ONLY %s" % {k: (None if v[0] is None else round(float(v[0]), 3)) for k, v in found.items()})
        os._exit(0)
    for side, sign in (("l", 1), ("r", -1)):
        cuff, tone = found[side]
        bare = cuff is None
        if bare:                       # no sleeve: cut on the forearm 2 cm short of the wrist joint, the rings matched
            cuff = pts["hand_" + side][0].x - sign * spec.get("bare_back", 0.02)
        cut = cuff + sign * cutoff
        # the wrist's colour: warm texels of the model's own skin just past the cuff
        co = world_co(model)
        col = vertex_colours(model, img, px)
        a = sign * co[:, 0]
        hue = lambda c: c[..., :2] / np.maximum(c.sum(-1, keepdims=True), 1e-4)
        near = (a > sign * cut) & (a < sign * cut + 0.035)
        if bare:                       # past a bare cut it is all skin, whatever its hue (Nao's pale arm vs pink mitten),
            vl = col.sum(1) / max(float(tone.sum()), 1e-4)            # but not a watch's leather strap (Girl_a)
            near &= (col[:, 0] - col[:, 2] > 0.05) & (col[:, 0] > 0.25) & (vl > 0.75) & (vl < 1.6)
        else:                          # past a cuff: only the face skin's hue and brightness, not the cuff's wool
            vl = col.sum(1) / max(float(tone.sum()), 1e-4)
            near &= (np.linalg.norm(hue(col) - hue(tone), axis=-1) < 0.035) & (vl > 0.55) & (vl < 1.7)
        wrist = np.median(col[near], 0) if near.sum() > 8 else tone      # not the cuff's cream wool (Galina)
        if bare:
            bisect_x(model, cut, sign)
        gone = select_beyond(model, cut + sign * 0.0002, sign)
        if not bare and sign in SKIN_CUFF:   # the mitten's wrist under a cuff over the hand (Owner): skin bits 7 cm in
            vl = col.sum(1) / max(float(tone.sum()), 1e-4)
            under = (a > sign * cut - 0.07) & (a <= sign * cut + 0.0002)
            under &= (np.linalg.norm(hue(col) - hue(tone), axis=-1) < 0.035) & (vl > 0.55) & (vl < 1.7)
            if under.any():
                log("hand %s: %d skin-coloured vertices under the cuff dropped" % (side, int(under.sum())))
            gone |= under
        delete_verts(model, gone)
        if high is not None:
            delete_verts(high, select_beyond(high, cut, sign))
        sides.append((side, sign, cuff, cut, wrist, bare))
    # room for the two hands' texels where the mittens were (or any other gap in the atlas)
    taken = texfill.covered(model.data, W, H, 2)
    squares = []
    for _ in sides:
        x0, y0, n = texfill.free_square(taken, spec.get("texels", 256))
        squares.append((x0, y0, n))
        taken[max(y0 - 3, 0):y0 + n + 3, max(x0 - 3, 0):x0 + n + 3] = True
    for (side, sign, cuff, cut, wrist, bare), (x0, y0, n) in zip(sides, squares):
        hand = body.copy()
        hand.data = body.data.copy()
        bpy.context.scene.collection.objects.link(hand)
        for md in list(hand.modifiers):
            hand.modifiers.remove(md)
        hand.parent = None
        hand.matrix_world = body.matrix_world.copy()
        if bare:
            bisect_x(hand, cut, sign)
        delete_verts(hand, ~select_beyond(hand, cut - sign * (0.0002 if bare else overlap), sign, skin))
        if bare:
            match_ring(hand, model, cut, sign)
        n_hand = len(hand.data.vertices)
        for p in hand.data.polygons:
            p.material_index = 0
            p.use_smooth = True
        hand.data.materials.clear()
        hand.data.materials.append(model.data.materials[0])
        for g in list(hand.vertex_groups):
            hand.vertex_groups.remove(g)
        while len(hand.data.uv_layers) > 1:
            hand.data.uv_layers.remove(hand.data.uv_layers[-1])
        hand.data.uv_layers[0].name = model.data.uv_layers[0].name
        # the donor's UVs of this hand -> the free square (one scale, aspect kept, a 3-texel border)
        huv = np.empty(len(hand.data.loops) * 2)
        hand.data.uv_layers[0].data.foreach_get("uv", huv)
        huv = huv.reshape(-1, 2)
        B = 8                          # the tile's own border: the fingertips' islands never touch the atlas's neighbours
        inner = n - 2 * B
        # the donor's islands of this hand, packed into the square (one scale for all: the hand's proportions kept)
        tuv = pack_islands(hand.data, huv) * inner                    # tile pixels
        sq = np.array([x0 + B, y0 + B], float)
        hand.data.uv_layers[0].data.foreach_set("uv", ((sq + tuv) / (W, H)).ravel())
        # the square's texels: each triangle drawn from the donor's picture under its own donor UVs, re-toned to the wrist
        samp, hmask = draw_tile(hand.data, tuv, huv, dpx, inner)
        t4 = np.concatenate([samp, np.ones(samp.shape[:2] + (1,), np.float32)], 2)
        texfill.fill(t4, hmask, rings=6)
        # keep the donor's detail (nails, knuckles, palm lines: the picture over its own ~1 cm average), drop its
        # tone (the MakeHuman forearm is darker than its hand: a band at the wrist) and give it the model's wrist
        low = texfill.blur(t4[..., :3], max(2, inner // 24))
        detail = np.clip(t4[..., :3] / np.maximum(low, 1e-3), 0.55, 1.4)
        tile = np.clip(detail * np.asarray(wrist, np.float32), 0, 1).astype(np.float32)
        # the border carries the tile's edge on (no dark sweater or gutter beside a nail at any mip)
        px[y0:y0 + n, x0:x0 + n, :3] = np.pad(tile, ((B, B), (B, B), (0, 0)), mode="edge")[:n, :n]
        texfill.KEEP.append((x0, y0, x0 + n, y0 + n))
        samp = tile
        # relief from the picture: creases and the nails' edges darker = lower (a gentle height)
        lum = samp.mean(2)
        blur = lum.copy()
        for _ in range(3):
            blur = (np.roll(blur, 1, 0) + np.roll(blur, -1, 0) + np.roll(blur, 1, 1) + np.roll(blur, -1, 1) + blur) / 5
        hgt = (lum - blur) * spec.get("relief", 6.0)
        gxh = (np.roll(hgt, -1, 1) - np.roll(hgt, 1, 1)) / 2
        gyh = (np.roll(hgt, -1, 0) - np.roll(hgt, 1, 0)) / 2
        nrm = np.stack([-gxh, -gyh, np.ones_like(hgt)], 2)
        nrm /= np.linalg.norm(nrm, axis=2, keepdims=True)
        nrm = np.pad(nrm, ((B, B), (B, B), (0, 0)), mode="edge")[:n, :n]
        HAND_NORMALS.append((x0, y0, (nrm * 0.5 + 0.5).astype(np.float32)))
        bpy.ops.object.select_all(action="DESELECT")
        hand.select_set(True)
        model.select_set(True)
        bpy.context.view_layer.objects.active = model
        bpy.ops.object.join()
        log("hand %s: sleeve ends at x=%.3f, cut at %.3f, donor hand set in (%d verts), its own %d px square at "
            "(%d, %d), wrist tone %s" % (side, cuff, cut, n_hand, n, x0, y0, np.round(wrist, 3).tolist()))
    px[..., 3] = 1.0
    texfill.set_px(img, px)


def bisect_x(o, cut, sign):
    """Cuts `o` by the plane x = cut (near the arm's end only), so deleting past it leaves a clean ring."""
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(o.data)
    mw = o.matrix_world
    inv = mw.inverted()
    geom = [f for f in bm.faces if any(sign * (mw @ v.co).x > sign * cut - 0.05 for v in f.verts)]
    geom = list({v for f in geom for v in f.verts}) + list({e for f in geom for e in f.edges}) + geom
    p = inv @ Vector((cut, 0, 0))
    n = (inv.to_3x3() @ Vector((1, 0, 0))).normalized()
    bmesh.ops.bisect_plane(bm, geom=geom, plane_co=p, plane_no=n, dist=0.0001)
    bm.to_mesh(o.data)
    bm.free()


def match_ring(hand, model, cut, sign, blend=0.035):
    """A bare forearm shows the join: both meshes are cut on the same plane, and the donor's wrist ring is fitted onto
    the model's (radius by angle round the arm, from the ring's centre), fading back to the donor's own shape over
    `blend` toward the fingers; so the two rings lie on each other."""
    mco = world_co(model)
    hco = world_co(hand)
    a_m = sign * mco[:, 0]
    a_h = sign * hco[:, 0]
    c0 = sign * cut
    ring_m = mco[np.abs(a_m - c0) < 0.0015]
    ring_h = hco[np.abs(a_h - c0) < 0.0015]
    if len(ring_m) < 6 or len(ring_h) < 6:
        log("ring match skipped (%d / %d vertices)" % (len(ring_m), len(ring_h)))
        return
    cm = ring_m[:, 1:].mean(0)
    ch = ring_h[:, 1:].mean(0)

    def polar(pts, c):
        d = pts[:, 1:] - c
        return np.arctan2(d[:, 1], d[:, 0]), np.linalg.norm(d, axis=1)

    def interp(ang, r, at):
        o = np.argsort(ang)
        return np.interp(at, ang[o], r[o], period=2 * np.pi)
    am, rm = polar(ring_m, cm)
    ah, rh = polar(ring_h, ch)
    d = hco[:, 1:] - ch
    ang = np.arctan2(d[:, 1], d[:, 0])
    k = interp(am, rm, ang) / np.maximum(interp(ah, rh, ang), 1e-4)
    w = np.clip(1 - (a_h - c0) / blend, 0, 1)
    w = w * w * (3 - 2 * w)
    k = 1 + (np.clip(k, 0.6, 1.6) - 1) * w
    new = hco.copy()
    new[:, 1:] = ch + (cm - ch) * w[:, None] + d * k[:, None]
    set_world_co(hand, new)
    log("ring matched: donor wrist %.1f mm -> model %.1f mm across, centre moved %.1f mm"
        % (2000 * np.median(rh), 2000 * np.median(rm), 1000 * np.linalg.norm(cm - ch)))


def uv_islands(me, uv):
    """Face islands of `me` under per-loop uv (faces joined across an edge whose two corners match on both sides)."""
    import bmesh
    edge_faces = {}
    for p in me.polygons:
        li = list(p.loop_indices)
        vs = list(p.vertices)
        for k in range(len(vs)):
            a, b = vs[k], vs[(k + 1) % len(vs)]
            ua, ub = uv[li[k]], uv[li[(k + 1) % len(vs)]]
            key = (min(a, b), max(a, b))
            edge_faces.setdefault(key, []).append((p.index, {a: tuple(np.round(ua, 6)), b: tuple(np.round(ub, 6))}))
    parent = list(range(len(me.polygons)))

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x
    for key, fs in edge_faces.items():
        if len(fs) == 2 and fs[0][1] == fs[1][1]:
            parent[find(fs[0][0])] = find(fs[1][0])
    return np.array([find(i) for i in range(len(me.polygons))])


def pack_islands(me, uv, margin=0.012):
    """Per-loop positions (0..1 of a square) for `me`'s UV islands, shelf-packed at one common scale (the largest that
    fits), no rotation; returns (n_loops, 2)."""
    isl = uv_islands(me, uv)
    loop_isl = np.empty(len(me.loops), int)
    for p in me.polygons:
        loop_isl[list(p.loop_indices)] = isl[p.index]
    ids = np.unique(isl)
    box = {i: (uv[loop_isl == i].min(0), uv[loop_isl == i].max(0)) for i in ids}
    order = sorted(ids, key=lambda i: -(box[i][1][1] - box[i][0][1]))

    def place(sc):
        x = y = shelf = 0.0
        at = {}
        for i in order:
            w, h = (box[i][1] - box[i][0]) * sc
            if x + w > 1.0:
                x, y, shelf = 0.0, y + shelf + margin, 0.0
            at[i] = (x, y)
            x += w + margin
            shelf = max(shelf, h)
        return at, y + shelf <= 1.0
    lo, hi = 0.1, 200.0
    for _ in range(40):
        mid = (lo + hi) / 2
        lo, hi = (mid, hi) if place(mid)[1] else (lo, mid)
    at, _ = place(lo)
    out = np.empty_like(uv)
    for i in ids:
        m = loop_isl == i
        out[m] = (uv[m] - box[i][0]) * lo + at[i]
    return out


def draw_tile(me, tuv, duv, dpx, n):
    """An n x n tile: every triangle of `me` rasterised at its tile position tuv (pixels), coloured from the donor
    picture dpx at the matching donor UVs duv (bilinear). Returns (rgb, covered mask)."""
    DH, DW = dpx.shape[:2]
    out = np.zeros((n, n, 3), np.float32)
    mask = np.zeros((n, n), bool)
    for p in me.polygons:
        li = list(p.loop_indices)
        for t in range(1, len(li) - 1):
            tri = [li[0], li[t], li[t + 1]]
            P = tuv[tri]
            D = duv[tri]
            x0, y0 = np.floor(P.min(0)).astype(int) - 1
            x1, y1 = np.ceil(P.max(0)).astype(int) + 1
            x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, n - 1), min(y1, n - 1)
            if x1 < x0 or y1 < y0:
                continue
            (ax, ay), (bx, by), (cx, cy) = P
            d = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
            if abs(d) < 1e-12:
                continue
            gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            l1 = ((by - cy) * (gx - cx) + (cx - bx) * (gy - cy)) / d
            l2 = ((cy - ay) * (gx - cx) + (ax - cx) * (gy - cy)) / d
            l3 = 1 - l1 - l2
            ins = (l1 >= -0.05) & (l2 >= -0.05) & (l3 >= -0.05)
            if not ins.any():
                continue
            du = l1 * D[0, 0] + l2 * D[1, 0] + l3 * D[2, 0]
            dv = l1 * D[0, 1] + l2 * D[1, 1] + l3 * D[2, 1]
            fx = np.clip(du * DW - 0.5, 0, DW - 1.001)
            fy = np.clip(dv * DH - 0.5, 0, DH - 1.001)
            ix, iy = fx.astype(int), fy.astype(int)
            tx, ty = (fx - ix)[..., None], (fy - iy)[..., None]
            c = (dpx[iy, ix] * (1 - tx) * (1 - ty) + dpx[iy, ix + 1] * tx * (1 - ty) +
                 dpx[iy + 1, ix] * (1 - tx) * ty + dpx[iy + 1, ix + 1] * tx * ty)
            sub = out[y0:y1 + 1, x0:x1 + 1]
            sub[ins] = c[ins]
            mask[y0:y1 + 1, x0:x1 + 1] |= ins
    return out, mask


def uv_tris_of(me, uv, span, inner):
    """(n, 3, 2) triangles of mesh `me` with per-loop uv (already shifted), in 0..1 of an inner x inner tile."""
    out = []
    for p in me.polygons:
        li = list(p.loop_indices)
        for t in range(1, len(li) - 1):
            out.append(uv[[li[0], li[t], li[t + 1]]] / span)
    return np.array(out)


def transfer_weights(model, body, arm, skirt):
    for g in body.vertex_groups:
        if g.name not in model.vertex_groups:
            model.vertex_groups.new(name=g.name)
    mod = model.modifiers.new("weights", "DATA_TRANSFER")
    mod.object = body
    mod.use_vert_data = True
    mod.data_types_verts = {"VGROUP_WEIGHTS"}
    mod.vert_mapping = "POLYINTERP_NEAREST"
    mod.layers_vgroup_select_src = "ALL"
    mod.layers_vgroup_select_dst = "NAME"
    bpy.context.view_layer.objects.active = model
    bpy.ops.object.modifier_apply(modifier=mod.name)
    if skirt:
        relax_skirt(model, body, arm, skirt)
    relax_hem(model, body, arm)
    smooth_shoulders(model, arm)
    lock_head(model, arm)
    bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
    bpy.ops.object.vertex_group_normalize_all(group_select_mode="ALL", lock_active=False)
    model.parent = arm
    md = model.modifiers.new("Armature", "ARMATURE")
    md.object = arm


def lock_head(model, arm):
    """The generated head is one shell (hair, bangs, face): it must turn with the head bone as a whole. Nearest-surface
    weights give the bangs and the bob some neck/spine (from the donor's own hair) and the eyelids the donor's eye bones,
    so a nod slid the bangs down over the eyes. Above the jaw everything goes to `head` (eyes merged in), with a 6 cm
    blend down to the neck."""
    pts = bone_points(arm)
    top = pts["head"][0].z                      # the head joint (skull base)
    names = [g.name for g in model.vertex_groups]
    head = model.vertex_groups["head"]
    co = world_co(model)
    n = 0
    for v, p in zip(model.data.vertices, co):
        t = min(1.0, max(0.0, (p[2] - (top - 0.06)) / 0.06))
        w = {names[g.group]: g.weight for g in v.groups}
        eyes = w.pop("eye_l", 0.0) + w.pop("eye_r", 0.0)
        if t <= 0 and not eyes:
            continue
        keep = 1.0 - t
        new = {k: x * keep for k, x in w.items()}
        new["head"] = new.get("head", 0.0) + eyes * keep + t * (sum(w.values()) + eyes)
        for k in ("eye_l", "eye_r"):
            if k in model.vertex_groups:
                model.vertex_groups[k].remove([v.index])
        for k, x in new.items():
            if x > 1e-4:
                model.vertex_groups[k].add([v.index], x, "REPLACE")
            elif k in w:
                model.vertex_groups[k].remove([v.index])
        n += 1
    log("head locked: %d vertices follow the head bone" % n)


def smooth_shoulders(model, arm, radius=0.13):
    """Arms come down 60-80 degrees from the T-pose in every clip; the donor's shoulder weights, copied onto a thicker
    clothed shell, pinch it into a ridge there. Smoothing the weights round each shoulder joint spreads the turn over
    the deltoid and the shirt's yoke."""
    pts = bone_points(arm)
    co = world_co(model)
    sel = np.zeros(len(co), bool)
    for s in "lr":
        sel |= np.linalg.norm(co - np.array(pts["upperarm_" + s][0]), axis=1) < radius
    model.data.vertices.foreach_set("select", sel)
    bpy.context.view_layer.objects.active = model
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_mode(type="VERT")
    bpy.ops.object.mode_set(mode="OBJECT")
    model.data.vertices.foreach_set("select", sel)
    bpy.ops.object.mode_set(mode="WEIGHT_PAINT")
    model.data.use_paint_mask_vertex = True
    bpy.ops.object.vertex_group_smooth(group_select_mode="ALL", factor=0.5, repeat=6, expand=0.0)
    model.data.use_paint_mask_vertex = False
    bpy.ops.object.mode_set(mode="OBJECT")
    log("shoulders: weights of %d vertices smoothed" % int(sel.sum()))


def relax_hem(model, body, arm, gap=0.015, blend=0.04):
    """Loose cloth round the hips (a shirt's or a jacket's hem standing off the body) follows the pelvis, not the
    thighs: nearest-surface weights gave the hem the buttocks' thigh share, so sitting dragged the shirt's back out
    like a bag. Only cloth farther than `gap` from the donor's skin, from 12 cm under the hip joints up."""
    from mathutils.bvhtree import BVHTree
    dg = bpy.context.evaluated_depsgraph_get()
    tree = BVHTree.FromObject(body, dg)
    co = world_co(model)
    hip = bone_points(arm)["thigh_l"][0].z
    names = [g.name for g in model.vertex_groups]
    legs = [n for n in names if n.split("_")[0] in ("thigh", "calf", "foot", "ball")]
    n = 0
    for v, p in zip(model.data.vertices, co):
        if not (hip - 0.12 < p[2] < hip + 0.2):
            continue
        w = {names[g.group]: g.weight for g in v.groups}
        leg = sum(w.get(k, 0) for k in legs)
        if leg <= 0:
            continue
        hit = tree.find_nearest(Vector(p))
        if hit[0] is None:
            continue
        t = min(1.0, max(0.0, (hit[3] - gap) / blend))
        if t <= 0:
            continue
        for k in legs:
            if k in w:
                x = w[k] * (1 - t)
                if x > 1e-4:
                    model.vertex_groups[k].add([v.index], x, "REPLACE")
                else:
                    model.vertex_groups[k].remove([v.index])
        model.vertex_groups["pelvis"].add([v.index], w.get("pelvis", 0) + leg * t, "REPLACE")
        n += 1
    log("hem: %d loose cloth vertices moved from the thighs to the pelvis" % n)


def relax_skirt(model, body, arm, skirt):
    """Skirt cloth (below the hips, away from the legs) follows the pelvis more than either thigh."""
    from mathutils.bvhtree import BVHTree
    dg = bpy.context.evaluated_depsgraph_get()
    tree = BVHTree.FromObject(body, dg)
    co = world_co(model)
    pts = bone_points(arm)
    hip = pts["thigh_l"][0].z
    hem = skirt["hem_z"]
    names = [g.name for g in model.vertex_groups]
    idx = {n: i for i, n in enumerate(names)}
    legs = [n for n in names if n.split("_")[0] in ("thigh", "calf", "foot", "ball")]
    n = 0
    for v, p in zip(model.data.vertices, co):
        if not (hem - 0.02 < p[2] < hip + skirt.get("top", 0.0)):     # top: a skirt rigid on the pelvis from above the hips
            continue
        hit = tree.find_nearest(Vector(p))
        if hit[0] is None:
            continue
        t = max(skirt.get("min", 0.0), min(1.0, max(0.0, (hit[3] - skirt["gap"]) / skirt["blend"])))   # min: cloth lying on
        t *= min(1.0, (hip + skirt.get("top", 0.0) - p[2]) / skirt.get("ramp", 0.12))                  # the thighs too
        if t <= 0:
            continue
        w = {names[g.group]: g.weight for g in v.groups}
        leg = sum(w.get(k, 0) for k in legs)
        keep = 1 - t
        new = {k: x * keep for k, x in w.items()}
        new["pelvis"] = new.get("pelvis", 0) + t * (1 - leg) + t * leg * skirt["pelvis"]
        for s in ("l", "r"):
            new["thigh_" + s] = new.get("thigh_" + s, 0) + t * leg * (1 - skirt["pelvis"]) / 2
        for k, x in new.items():
            if x > 1e-4:
                model.vertex_groups[idx[k]].add([v.index], x, "REPLACE")
            elif k in w:
                model.vertex_groups[idx[k]].remove([v.index])
        n += 1
    log("skirt: %d vertices relaxed toward the pelvis" % n)
    sm = skirt.get("smooth")
    if sm:
        smooth_skirt_weights(model, hem, hip + skirt.get("top", 0.0), sm.get("radius", 0.05), sm.get("iterations", 6))


def smooth_skirt_weights(model, z0, z1, radius, iterations):
    """A wrap skirt's two layers lie on each other unconnected; nearest-surface weights give the top flap one leg and
    the layer under it the other, so a step or a wide stance opens the wrap and shows the leg (Aya Nishimura). The
    weights of the skirt's vertices are averaged through space (all neighbours within `radius`), so what lies together
    moves together."""
    from mathutils.kdtree import KDTree
    co = world_co(model)
    idx = np.nonzero((co[:, 2] > z0 - 0.02) & (co[:, 2] < z1))[0]
    names = [g.name for g in model.vertex_groups]
    W = np.zeros((len(idx), len(names)))
    pos = {v: i for i, v in enumerate(idx)}
    for v in idx:
        for g in model.data.vertices[v].groups:
            W[pos[v], g.group] = g.weight
    kd = KDTree(len(idx))
    for i, v in enumerate(idx):
        kd.insert(Vector(co[v]), i)
    kd.balance()
    nb = [[j for (_, j, _) in kd.find_range(Vector(co[v]), radius)] for v in idx]
    for _ in range(iterations):
        W = np.array([W[n].mean(0) for n in nb])
    W /= np.maximum(W.sum(1, keepdims=True), 1e-6)
    for i, v in enumerate(idx):
        for gi, name in enumerate(names):
            w = W[i, gi]
            if w > 1e-3:
                model.vertex_groups[gi].add([int(v)], float(w), "REPLACE")
            else:
                model.vertex_groups[gi].remove([int(v)])
    log("skirt weights smoothed through space: %d vertices, %.0f cm" % (len(idx), radius * 100))


# ---------------------------------------------------------------------------------------------- export

def no_shadow(model, zones):
    """Vertices in `zones` (as "protect": a box, optionally only dark warm ones) get vertex colour alpha 0: M_HumanFace
    leaves them out of the shadow pass (glasses' frames cast a hard ring of shade on the cheek)."""
    me = model.data
    attr = me.color_attributes.get("EyeMask") or me.color_attributes.new("EyeMask", "BYTE_COLOR", "POINT")
    col = np.empty(len(me.vertices) * 4, np.float32)
    if attr.domain == "POINT":
        attr.data.foreach_get("color", col)
    col = col.reshape(-1, 4)
    co = world_co(model)
    img = base_image(model)
    W, H = img.size
    px = np.empty(W * H * 4, np.float32)
    img.pixels.foreach_get(px)
    vcol = vertex_colours(model, img, px.reshape(H, W, 4))
    sel = np.zeros(len(co), bool)
    for z in zones:
        x0, x1, y0, y1, z0, z1 = z["box"]
        s = (co[:, 0] > x0) & (co[:, 0] < x1) & (co[:, 1] > y0) & (co[:, 1] < y1) & (co[:, 2] > z0) & (co[:, 2] < z1)
        if z.get("dark_warm"):
            s &= (vcol[:, 0] < 0.5) & (vcol[:, 0] - vcol[:, 2] > 0.08)
        if z.get("dark"):
            s &= vcol.mean(1) < (z["dark"] if z["dark"] is not True else 0.2)
        sel |= s
    col[:, 3] = np.where(sel, 0.0, 1.0)
    attr.data.foreach_set("color", col.ravel())
    me.color_attributes.active_color = attr
    log("no shadow: %d vertices" % sel.sum())


def drop_hidden(model, zones, body=None):
    """Removes what a long skirt hides and an idle stance pushes through it (Aya Nishimura's legs under her ankle-long
    wrap skirt): vertices in each zone's box, only the warm skin-coloured ones if "skin"."""
    co = world_co(model)
    img = base_image(model)
    W, H = img.size
    px = np.empty(W * H * 4, np.float32)
    img.pixels.foreach_get(px)
    col = vertex_colours(model, img, px.reshape(H, W, 4))
    sel = np.zeros(len(co), bool)
    for z in zones:
        x0, x1, y0, y1, z0, z1 = z["box"]
        s = (co[:, 0] > x0) & (co[:, 0] < x1) & (co[:, 1] > y0) & (co[:, 1] < y1) & (co[:, 2] > z0) & (co[:, 2] < z1)
        if z.get("skin"):
            s &= (col[:, 0] - col[:, 1] > 0.06) & (col[:, 0] - col[:, 2] > 0.1) & (col[:, 0] > 0.45)   # not olive cloth
        if z.get("near_donor") and body is not None:      # on the donor's own legs, where the skirt stands off them
            from mathutils.bvhtree import BVHTree
            tree = BVHTree.FromObject(body, bpy.context.evaluated_depsgraph_get())
            near = np.array([tree.find_nearest(Vector(p))[3] or 1.0 for p in co])
            s &= near < z["near_donor"]
        if z.get("not_olive"):                            # skin, even in the skirt's shade, is redder than green
            s &= col[:, 0] - col[:, 1] > 0.03
        sel |= s
    delete_verts(model, sel)
    log("dropped %d hidden vertices" % sel.sum())


def inner_follow(model, zones, body):
    """What a long skirt hides moves with the skirt: in each zone (drop_hidden's selection: on the donor's legs, not
    the skirt's colour) every hidden vertex takes the weights of the nearest skirt vertex, so a step or sitting can't
    push the leg out through the cloth, and the leg is still there (Aya Nishimura's ankle-long wrap skirt)."""
    from mathutils.kdtree import KDTree
    from mathutils.bvhtree import BVHTree
    co = world_co(model)
    img = base_image(model)
    W, H = img.size
    px = np.empty(W * H * 4, np.float32)
    img.pixels.foreach_get(px)
    col = vertex_colours(model, img, px.reshape(H, W, 4))
    tree = BVHTree.FromObject(body, bpy.context.evaluated_depsgraph_get())
    names = [g.name for g in model.vertex_groups]
    n = 0
    for z in zones:
        x0, x1, y0, y1, z0, z1 = z["box"]
        box = (co[:, 0] > x0) & (co[:, 0] < x1) & (co[:, 1] > y0) & (co[:, 1] < y1) & (co[:, 2] > z0) & (co[:, 2] < z1)
        near = np.array([tree.find_nearest(Vector(p))[3] or 1.0 for p in co])
        inner = box & (near < z.get("near_donor", 0.025))
        if z.get("not_olive", True):                      # skin under an olive skirt; off for dark tights
            inner &= col[:, 0] - col[:, 1] > 0.03
        if z.get("dark"):                                 # black leggings under a blue apron (not the apron itself)
            inner &= col.mean(1) < z["dark"]
        cloth = np.nonzero(box & ~inner)[0]
        kd = KDTree(len(cloth))
        for i, v in enumerate(cloth):
            kd.insert(Vector(co[v]), i)
        kd.balance()
        fade = z.get("fade", 0.0)          # from the box's bottom up: own weights -> the cloth's over `fade` metres
        for v in np.nonzero(inner)[0]:
            _, j, _ = kd.find(Vector(co[v]))
            src = {g.group: g.weight for g in model.data.vertices[int(cloth[j])].groups}
            t = 1.0 if fade <= 0 else float(np.clip((co[v, 2] - z0) / fade, 0, 1))
            t = t * t * (3 - 2 * t)
            own = {g.group: g.weight for g in model.data.vertices[int(v)].groups}
            for gi in range(len(names)):
                w = (1 - t) * own.get(gi, 0.0) + t * src.get(gi, 0.0)
                if w > 1e-4:
                    model.vertex_groups[gi].add([int(v)], w, "REPLACE")
                else:
                    model.vertex_groups[gi].remove([int(v)])
            n += 1
    log("inner: %d hidden vertices move with the cloth over them" % n)


def finish(model, arm, cid):
    model.name = "SK_" + cid.capitalize()
    for i, slot in enumerate(model.material_slots):
        if slot.material:
            slot.material.name = "%s.body%s" % (cid, "" if i == 0 else str(i))
    bpy.data.objects.remove(bpy.data.objects[BODY_NAME])
    arm.name = "Armature_" + cid
    out = os.path.join(HERE, cid, "export", "human_%s.glb" % cid)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    arm.select_set(True)
    model.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.export_scene.gltf(filepath=out, use_selection=True, export_format="GLB", export_skins=True,
                              export_morph=True, export_morph_normal=True, export_animations=False,
                              export_vertex_color="ACTIVE", export_all_vertex_colors=False, export_def_bones=False, export_yup=True,
                              export_apply=False, export_image_format="AUTO", export_jpeg_quality=90)
    log("wrote %s (%d verts, %d faces, %d groups)" % (os.path.relpath(out, ROOT), len(model.data.vertices),
                                                        len(model.data.polygons), len(model.vertex_groups)))
    return out


def preview(model, arm, cid):
    """Rest pose front/side and a test pose (arms down, a step) rendered with Eevee."""
    out = os.path.join(ROOT, "renders", "characters")
    os.makedirs(out, exist_ok=True)
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_EEVEE"
    sc.render.resolution_x, sc.render.resolution_y = 900, 1200
    w = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.6, 0.6, 0.62, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 1.0
    sc.world = w
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3.0
    sun.rotation_euler = (math.radians(50), 0, math.radians(30))
    sc.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = 2.0
    sc.collection.objects.link(cam)
    sc.camera = cam

    def shot(name, yaw):
        a = math.radians(yaw)
        cam.location = (4 * math.sin(a), -4 * math.cos(a), 0.85)
        cam.rotation_euler = (math.radians(90), 0, a)
        sc.render.filepath = os.path.join(out, "%s_%s.png" % (cid, name))
        bpy.ops.render.render(write_still=True)
    shot("front", 0)
    shot("side", 90)
    pb = arm.pose.bones
    # the hands close up (replace_hands): from the front and from above, at rest
    cam.data.ortho_scale = 0.32
    for side in ("l", "r"):
        h = arm.matrix_world @ arm.data.bones["hand_" + side].head_local
        c = h + Vector((0.08 if side == "l" else -0.08, 0, 0))
        cam.location, cam.rotation_euler = (c.x, c.y - 2, c.z), (math.radians(90), 0, 0)
        sc.render.filepath = os.path.join(out, "%s_hand_%s.png" % (cid, side))
        bpy.ops.render.render(write_still=True)
        cam.location, cam.rotation_euler = (c.x, c.y, c.z + 2), (0, 0, 0)
        sc.render.filepath = os.path.join(out, "%s_hand_%s_top.png" % (cid, side))
        bpy.ops.render.render(write_still=True)
    # the face close up, from the front and three-quarters
    cam.data.ortho_scale = 0.32
    f = arm.matrix_world @ arm.data.bones["head"].head_local + Vector((0, 0, 0.09))
    for name, yaw in (("closeup", 0), ("closeup_34", 35)):
        a = math.radians(yaw)
        cam.location = (f.x + 2 * math.sin(a), f.y - 2 * math.cos(a), f.z)
        cam.rotation_euler = (math.radians(90), 0, a)
        sc.render.filepath = os.path.join(out, "%s_%s.png" % (cid, name))
        bpy.ops.render.render(write_still=True)
    cam.data.ortho_scale = 2.0

    def turn(name, deg, axis):
        """Rotates a pose bone about an armature-space axis through its head."""
        bpy.context.view_layer.update()
        b = pb[name]
        mw = b.matrix.copy()
        head = mw.translation.copy()
        b.matrix = Matrix.Translation(head) @ Matrix.Rotation(math.radians(deg), 4, axis) @ Matrix.Translation(-head) @ mw
    turn("upperarm_l", 70, "Y")          # arms down
    turn("upperarm_r", -70, "Y")
    turn("lowerarm_l", -30, "Z")         # forearms forward a little
    turn("lowerarm_r", 30, "Z")
    turn("thigh_l", -30, "X")            # a step: the left leg forward, the knee bent
    turn("calf_l", 40, "X")
    turn("thigh_r", 12, "X")
    turn("spine_02", 8, "Z")
    turn("head", -15, "Z")
    turn("head", 20, "X")                # a nod: the bangs must stay on the forehead
    shot("posed", 30)
    shot("posed_side", 90)
    # seated (benches, the train): thighs forward, shins down
    for b in pb:
        b.matrix_basis = Matrix()
    turn("thigh_l", -85, "X")
    turn("thigh_r", -85, "X")
    turn("calf_l", 85, "X")
    turn("calf_r", 85, "X")
    turn("upperarm_l", 70, "Y")
    turn("upperarm_r", -70, "Y")
    shot("sit", 30)
    shot("sit_side", 90)


BODY_NAME = None


def main():
    global BODY_NAME
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    cid = [a for a in argv if not a.startswith("--")][0]
    spec = json.load(open(os.path.join(HERE, cid, "character.json")))
    bpy.ops.wm.read_factory_settings(use_empty=True)
    model = load_model(os.path.join(HERE, cid, "gen", spec.get("model", "model") + ".glb"), spec["height"])
    if spec.get("a_pose"):
        unbend_arms(model, spec)
    optimize(model, spec)
    target = silhouette(world_co(model))
    target["donor_height_share"] = spec.get("donor_height_share", 0.985)
    log("model silhouette %s" % {k: round(v, 3) for k, v in target.items()})
    arm, body = load_donor(os.path.join(ROOT, spec["donor"]))
    BODY_NAME = body.name
    t_pose(arm, body)
    fit_donor(arm, body, target)
    centre_body(arm, body, world_co(model))
    fit_legs(arm, body, world_co(model), target["height"])
    if "drop" in spec:
        drop_hidden(model, spec["drop"], body)
    if "hands" in spec:
        replace_hands(model, body, arm, spec["hands"])
    transfer_weights(model, body, arm, spec.get("skirt"))
    if "inner" in spec:
        inner_follow(model, spec["inner"], body)
    if spec.get("face", {}).get("rig", True):
        import face_rig
        marks = face_rig.build(model, arm, cid, spec)
        if PENDING_BAKE and spec.get("face", {}).get("eyes", True):
            face_rig.smooth_eyes(PENDING_BAKE[0], marks["eyes"], iterations=8)
    bake_pending(model)
    import texfill                     # the final gutter: hands, the mouth's spot and the repainted eyes are in now
    texfill.fill_image(base_image(model), model.data, log=log)
    base_image(model).pack()
    if "no_shadow" in spec:
        no_shadow(model, spec["no_shadow"])
    if "--preview" in argv:
        body.hide_render = True
        preview(model, arm, cid)
        for b in arm.pose.bones:
            b.matrix_basis = Matrix()
    os.makedirs(os.path.join(HERE, cid, "export"), exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, cid, "export", cid + ".blend"))
    finish(model, arm, cid)


if __name__ == "__main__":
    main()
