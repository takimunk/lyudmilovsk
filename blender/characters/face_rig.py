"""Eyes that blink and look about, and a mouth that opens, on a generated character (rig_character.py calls build()).

The generated models (hi3d) are one textured shell: the eyes and the lips are painted on it. Cutting the painted eye
out for a real eyeball was tried and looked like a ping-pong ball in a hole (the openings the pictures paint are big,
the shell has no lids). So the paint stays and moves:

  1. Landmarks: the face is rendered front-on, unlit, and face_marks.py (numpy/scipy, run by the system python) finds
     the irises, the eye openings and the lip line (blender/characters/<id>/face_marks.json, debug picture
     renders/characters/<id>_face.png). character.json "face": {"eyes": false} leaves the eyes alone (glasses),
     "marks": {...} overrides what was found.
  2. The face round the eyes and the mouth is subdivided twice (the 24k-triangle budget leaves an eye ~10 vertices).
  3. Shape keys (morph targets in UE, driven by ULyudBodyAnimInstance):
       eyeBlinkLeft/Right  the painted eye is squeezed down into the lower lid line and the upper lid's skin
                           follows it down, so the lashes close over it
       jawOpen             the lower lip and chin turn about a hinge under the ears; the face parts along the lip
                           line and the painted line between the lips stretches into the open mouth
       mouthFunnel (o, u), mouthSmile (e, i, a smile), browUp
  4. Looking about: since 2026-10-27 the painted eye is cut away at run time and a real eyeball sits behind it
     (blender/characters/eyes.py, M_HumanFace, ULyudBodyAnimInstance); the EyeMask vertex colour and face_marks.json
     "uv" made here for the old iris slide are no longer read.
"""
import json
import math
import os
import subprocess

import bpy
import bmesh
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.interpolate import poly_3d_calc

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
SHOT = 0.2                                        # metres across the face picture


def log(m):
    print("FACE " + m, flush=True)


# ---------------------------------------------------------------------------------------------- landmarks

def face_shot(model, arm, path):
    """Front orthographic picture of the face, base colour only; returns the picture's centre height."""
    eye = (arm.matrix_world @ arm.data.bones["eye_l"].head_local + arm.matrix_world @ arm.data.bones["eye_r"].head_local) / 2
    sc = bpy.context.scene
    keep = (sc.render.engine, sc.render.resolution_x, sc.render.resolution_y, sc.camera, sc.view_settings.view_transform,
            sc.render.filepath)
    hidden = [o for o in bpy.data.objects if o.type == "MESH" and o != model and not o.hide_render]
    for o in hidden:
        o.hide_render = True
    sc.render.engine = "BLENDER_EEVEE"
    sc.render.resolution_x = sc.render.resolution_y = 1024
    sc.view_settings.view_transform = "Standard"
    nt = model.material_slots[0].material.node_tree
    bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    base = next(l.from_node for l in nt.links if l.to_socket == bsdf.inputs["Base Color"])
    outn = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL")
    was = next(l.from_socket for l in nt.links if l.to_socket == outn.inputs["Surface"])
    em = nt.nodes.new("ShaderNodeEmission")
    nt.links.new(base.outputs["Color"], em.inputs["Color"])
    nt.links.new(em.outputs["Emission"], outn.inputs["Surface"])
    cam = bpy.data.objects.new("facecam", bpy.data.cameras.new("facecam"))
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = SHOT
    sc.collection.objects.link(cam)
    sc.camera = cam
    cz = eye.z + 0.005
    cam.location = (0.0, -1.0, cz)
    cam.rotation_euler = (math.radians(90), 0, 0)
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)
    nt.links.new(was, outn.inputs["Surface"])
    nt.nodes.remove(em)
    bpy.data.objects.remove(cam)
    for o in hidden:
        o.hide_render = False
    sc.render.engine, sc.render.resolution_x, sc.render.resolution_y, sc.camera, sc.view_settings.view_transform, \
        sc.render.filepath = keep
    return cz


def landmarks(model, arm, cid, spec):
    face = spec.get("face", {})
    os.makedirs(os.path.join(ROOT, "renders", "characters"), exist_ok=True)
    shot = os.path.join(ROOT, "Saved", "FaceShots", cid + ".png")
    os.makedirs(os.path.dirname(shot), exist_ok=True)
    cz = face_shot(model, arm, shot)
    dbg = os.path.join(ROOT, "renders", "characters", cid + "_face.png")
    out = subprocess.run(["python3", os.path.join(HERE, "face_marks.py"), shot, "%.5f" % cz, str(SHOT), dbg],
                         capture_output=True, text=True)
    if out.returncode != 0:
        raise RuntimeError("face_marks failed: " + out.stderr[-800:])
    marks = json.loads(out.stdout.strip().splitlines()[-1])
    marks.update(face.get("marks", {}))
    json.dump(marks, open(os.path.join(HERE, cid, "face_marks.json"), "w"), indent=1)
    log("marks %s" % marks)
    return marks


# ---------------------------------------------------------------------------------------------- mesh helpers

def front_hit(tree, x, z):
    """Where a ray from the front (Blender -Y, the face's side) meets the model at x, z."""
    loc, nor, idx, d = tree.ray_cast(Vector((x, -2.0, z)), Vector((0, 1, 0)))
    return loc, idx


def uv_at(me, bm_faces_uv, tree, x, z):
    loc, idx = front_hit(tree, x, z)
    if loc is None:
        return None
    co, uvs = bm_faces_uv[idx]
    w = poly_3d_calc(co, loc)
    return sum((u * wi for u, wi in zip(uvs, w)), Vector((0, 0)))


def faces_uv(me):
    uv = me.uv_layers.active.data
    out = []
    for p in me.polygons:
        out.append(([me.vertices[v].co.copy() for v in p.vertices], [uv[l].uv.copy() for l in p.loop_indices]))
    return out


def subdivide_near(model, centres, front_y, levels=2, smooth=0.0):
    """Subdivides (`levels` times) the front faces whose centre is near any of `centres` [(x, z, rx, rz)]; smooth > 0
    rounds the new vertices onto the surface's curve (the face's low-poly facets)."""
    for _ in range(levels):
        bm = bmesh.new()
        bm.from_mesh(model.data)
        sel = set()
        for f in bm.faces:
            c = f.calc_center_median()
            if c.y > front_y(c.x, c.z):
                continue
            for (x, z, rx, rz) in centres:
                if ((c.x - x) / rx) ** 2 + ((c.z - z) / rz) ** 2 < 1.0:
                    for e in f.edges:
                        sel.add(e)
                    break
        bmesh.ops.subdivide_edges(bm, edges=list(sel), cuts=1, use_grid_fill=True, use_single_edge=False, smooth=smooth)
        bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
        bm.to_mesh(model.data)
        bm.free()
    model.data.update()


# ---------------------------------------------------------------------------------------------- eyes

def eye_uv(me, fuv, tree, e):
    """The eye opening in texture space: UV at the iris and d(UV)/d(face metres) by finite differences."""
    h = 0.003
    c = uv_at(me, fuv, tree, e["x"], e["z"])
    px = uv_at(me, fuv, tree, e["x"] + h, e["z"])
    pz = uv_at(me, fuv, tree, e["x"], e["z"] + h)
    if c is None or px is None or pz is None:
        return None
    j = [[(px.x - c.x) / h, (pz.x - c.x) / h], [(px.y - c.y) / h, (pz.y - c.y) / h]]
    return {"centre": [round(c.x, 5), round(c.y, 5)], "j": [[round(v, 4) for v in r] for r in j]}


def build(model, arm, cid, spec):
    face = spec.get("face", {})
    marks = landmarks(model, arm, cid, spec)
    ipd = marks["ipd"]
    k = ipd / 0.063
    with_eyes = face.get("eyes", True)
    me = model.data
    tree0 = BVHTree.FromObject(model, bpy.context.evaluated_depsgraph_get(), deform=False)

    def surf_y(x, z):
        loc, _ = front_hit(tree0, x, z)
        return loc.y if loc is not None else 0.0
    eyes = marks["eyes"]
    m = marks["mouth"]
    for e in eyes:
        e["surface_y"] = round(surf_y(e["x"], e["z"]), 4)
    regions = [(m["x"], m["z"], m["w"] * 0.7, 0.016 * k)]
    if with_eyes:
        regions += [(e["x"], e["z"], e["w"] * 0.8, e["h"] * 1.5 + 0.004) for e in eyes]
    face_y = surf_y(m["x"], (eyes[0]["z"] + m["z"]) / 2) + 0.05
    # the whole face once (24k triangles leave facets a key light shows; rounding them with smooth > 0 puffed up the
    # lids), then the eyes and the mouth once more; the normal map is baked afterwards, on this final face
    mid_z = (eyes[0]["z"] + m["z"]) / 2
    # whole face once more: off by default since 2026-12-22 (it quadrupled the face's protected triangles: Nao's head
    # was 37k of her 57k; the normal map, baked after, carries the roundness); "subdivide": true brings it back
    if face.get("subdivide", False):
        subdivide_near(model, [(m["x"], mid_z, 0.075 * k, 0.095 * k)], lambda x, z: face_y, levels=1)
    subdivide_near(model, regions, lambda x, z: face_y, levels=1)
    if with_eyes:
        smooth_eyes(model, eyes, iterations=2)
    lower = part_lips(model, m, k, face_y)
    mouth_bag(model, m, k, surf_y(m["x"], m["z"]))
    tree = BVHTree.FromObject(model, bpy.context.evaluated_depsgraph_get(), deform=False)
    if with_eyes and face.get("repaint_eyes"):
        repaint_eyes(model, eyes, k, face, tree)
    if with_eyes:
        fuv = faces_uv(me)
        for e in eyes:
            e["uv"] = eye_uv(me, fuv, tree, e)
            e["surface_y"] = round(surf_y(e["x"], e["z"]), 4)
        json.dump(marks, open(os.path.join(HERE, cid, "face_marks.json"), "w"), indent=1)
    if with_eyes:
        eye_mask(model, eyes)
    shape_keys(model, marks, k, tree0, with_eyes, lower, face)
    seam_normals(model, m, lower)
    return marks


def repaint_eyes(model, eyes, k, face, tree):
    """Paints clean eyes over the generated ones in the model's own texture (character.json face.repaint_eyes, for a
    model whose eyes came out torn: Kid_boy): a light eyeball in an almond opening, the iris (face.iris or the sampled
    colour) with a pupil, a limbal ring and a catchlight, a dark upper lash line, a soft lower lid, and the ragged
    painted lids round it eased toward the skin's colour. Every triangle of the eye area is drawn into its own texels
    (barycentric), so the UV islands packed next to the eye are left alone."""
    me = model.data
    mat = me.materials[0]
    img = next(n.image for n in mat.node_tree.nodes if n.type == "TEX_IMAGE" and n.image and "normal" not in n.image.name.lower())
    W, H = img.size
    px = np.empty(W * H * 4, np.float32)
    img.pixels.foreach_get(px)
    px = px.reshape(H, W, 4)
    uvl = me.uv_layers.active.data
    fuv = faces_uv(me)
    for e in eyes:
        a = 0.72 * e["w"] / 2                              # the measured opening includes the smudged lids
        b = 0.38 * a
        cx, cz, sy = e["x"], e["z"], e["surface_y"]
        ri = 0.0057 * k                                     # the iris's radius
        iris = np.array(face.get("iris", e.get("iris", (0.3, 0.3, 0.3))), np.float32)
        skin = []
        for dx in (-0.6, 0.0, 0.6):                         # the skin under the eye
            uv = uv_at(me, fuv, tree, cx + dx * a, cz - 3.2 * b)
            if uv is not None:
                skin.append(px[min(H - 1, int(uv.y * H)), min(W - 1, int(uv.x * W)), :3])
        skin = np.median(np.array(skin), 0) if skin else np.array([0.8, 0.65, 0.58], np.float32)
        n = 0
        for poly in me.polygons:
            vs = [me.vertices[i].co for i in poly.vertices]
            if not all(abs(v.x - cx) < 1.6 * a and abs(v.z - cz) < 4.0 * b and abs(v.y - sy) < 0.015 for v in vs):
                continue
            uvs = [uvl[l].uv for l in poly.loop_indices]
            for t in range(1, len(vs) - 1):                 # fan into triangles
                tri = (0, t, t + 1)
                n += paint_triangle(px, W, H, [vs[i] for i in tri], [uvs[i] for i in tri],
                                    lambda x, z: eye_paint(x, z, cx, cz, a, b, ri, iris, skin))
        log("eye %s repainted: %d texels" % ("l" if e is eyes[0] else "r", n))
    img.pixels.foreach_set(px.ravel())
    img.update()
    img.pack()


def paint_triangle(px, W, H, co, uv, paint):
    """Rasterises one triangle in texture space; paint(x, z) -> (rgb, alpha) or None at each texel's face point."""
    P = np.array([[u.x * W, u.y * H] for u in uv])
    x0, y0 = np.floor(P.min(0)).astype(int)
    x1, y1 = np.ceil(P.max(0)).astype(int)
    if x1 - x0 > 400 or y1 - y0 > 400:
        return 0
    xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
    d = (P[1, 1] - P[2, 1]) * (P[0, 0] - P[2, 0]) + (P[2, 0] - P[1, 0]) * (P[0, 1] - P[2, 1])
    if abs(d) < 1e-9:
        return 0
    l0 = ((P[1, 1] - P[2, 1]) * (xs - P[2, 0]) + (P[2, 0] - P[1, 0]) * (ys - P[2, 1])) / d
    l1 = ((P[2, 1] - P[0, 1]) * (xs - P[2, 0]) + (P[0, 0] - P[2, 0]) * (ys - P[2, 1])) / d
    l2 = 1 - l0 - l1
    inside = (l0 >= -0.02) & (l1 >= -0.02) & (l2 >= -0.02)
    X = l0 * co[0].x + l1 * co[1].x + l2 * co[2].x
    Z = l0 * co[0].z + l1 * co[1].z + l2 * co[2].z
    rgb, alpha = paint(X, Z)
    ix = np.clip(xs.astype(int), 0, W - 1)
    iy = np.clip(ys.astype(int), 0, H - 1)
    m = inside & (alpha > 0)
    if not m.any():
        return 0
    cur = px[iy[m], ix[m], :3]
    px[iy[m], ix[m], :3] = cur * (1 - alpha[m][:, None]) + rgb[m] * alpha[m][:, None]
    return int(m.sum())


def eye_paint(X, Z, cx, cz, a, b, ri, iris, skin):
    """Colour and coverage of a painted eye at face points X, Z (arrays)."""
    u = (X - cx) / a
    t = (Z - cz) / b
    q = np.clip(1 - u * u, 0, 1)
    up = 0.95 * q ** 0.7 + 0.05                             # the upper lid's edge, the lower's
    lo = -0.85 * q ** 0.9 - 0.02
    aa = 0.06
    inside = smooth((up - t) / aa) * smooth((t - lo) / aa) * smooth((1.0 - np.abs(u)) / 0.04)
    shape = X.shape
    rgb = np.zeros(shape + (3,), np.float32)
    alpha = np.zeros(shape, np.float32)
    # the cleaned skin round the eye: the ragged painted lids eased toward the skin's colour
    ring = smooth((1.4 - np.abs(u)) / 0.3) * smooth((up + 1.5 - t) / 0.6) * smooth((t - lo + 1.2) / 0.5)
    rgb[:] = skin
    alpha = 0.75 * ring
    # the lids' crease: a soft shadow just above the upper lid
    crease = smooth(1 - np.abs(t - (up + 0.75)) / 0.35) * smooth((1.15 - np.abs(u)) / 0.3)
    rgb = rgb * (1 - 0.18 * crease[..., None])
    # the eyeball: white, shaded under the lid and toward the corners, a little pink at the inner corner
    white = np.array([0.86, 0.83, 0.80], np.float32)
    shade = (1 - 0.30 * smooth((t - 0.1) / 0.8)) * (1 - 0.30 * np.abs(u) ** 3)
    eye = white[None, None] * shade[..., None] if X.ndim == 2 else white * shade[..., None]
    # the iris, a little up and partly under the lid
    dr = np.sqrt((u * a) ** 2 + ((t - 0.12) * b) ** 2)
    ang = np.arctan2((t - 0.12) * b, u * a)
    streak = 0.88 + 0.12 * np.sin(ang * 31.0)
    limbal = 1 - 0.45 * smooth((dr / ri - 0.75) / 0.25)
    iris_c = iris * streak[..., None] * limbal[..., None] * (1 - 0.25 * smooth((t - 0.3) / 0.6))[..., None]
    in_iris = smooth((ri - dr) / (0.08 * ri))
    eye = eye * (1 - in_iris[..., None]) + iris_c * in_iris[..., None]
    in_pupil = smooth((0.40 * ri - dr) / (0.08 * ri))
    eye = eye * (1 - in_pupil[..., None]) + np.array([0.02, 0.02, 0.025]) * in_pupil[..., None]
    glint = smooth((0.16 * ri - np.sqrt((u * a - 0.32 * ri) ** 2 + ((t - 0.12) * b - 0.32 * ri) ** 2)) / (0.06 * ri))
    eye = eye * (1 - glint[..., None]) + 0.95 * glint[..., None]
    rgb = rgb * (1 - inside[..., None]) + eye * inside[..., None]
    alpha = np.maximum(alpha, inside)
    # the upper lash line (thicker toward the outer corner) and a soft lower lid edge
    thick = 0.20 + 0.12 * np.clip(u * np.sign(cx), 0, 1)
    lash = smooth((t - up + 0.04) / 0.05) * smooth((up + thick - t) / 0.05) * smooth((1.05 - np.abs(u)) / 0.08)
    rgb = rgb * (1 - 0.9 * lash[..., None]) + np.array([0.10, 0.07, 0.06]) * 0.9 * lash[..., None]
    lower = smooth((lo + 0.03 - t) / 0.04) * smooth((t - lo + 0.14) / 0.05) * smooth((0.95 - np.abs(u)) / 0.1)
    rgb = rgb * (1 - 0.45 * lower[..., None]) + skin * 0.72 * 0.45 * lower[..., None]
    alpha = np.maximum(alpha, np.maximum(lash, lower))
    return rgb, alpha


def smooth_eyes(model, eyes, iterations=4, factor=0.5, grow=1.5):
    """Irons the relief out of the eye openings and the lids (hi3d sculpts ragged ridges there that a key light turns
    into torn lids and hard rings); the painted eye carries the look. Also run on the bake's high copy, so the normal
    map doesn't bring the ridges back."""
    bm = bmesh.new()
    bm.from_mesh(model.data)
    verts = []
    for v in bm.verts:
        for e in eyes:
            sy = e.get("surface_y")
            if ((v.co.x - e["x"]) / (e["w"] / 2 * grow)) ** 2 + ((v.co.z - e["z"]) / (e["h"] / 2 * grow + 0.004)) ** 2 < 1.0 \
                    and (sy is None or abs(v.co.y - sy) < 0.015):
                verts.append(v)
                break
    for _ in range(iterations):
        bmesh.ops.smooth_vert(bm, verts=verts, factor=factor, use_axis_x=True, use_axis_y=True, use_axis_z=True)
    bm.to_mesh(model.data)
    bm.free()
    model.data.update()
    log("eyes: %d vertices smoothed (%s)" % (len(verts), model.name))


def eye_mask(model, eyes):
    """Vertex colour EyeMask: red = the left eye's opening, green = the right's (1 inside, fading out to the lids), for
    M_HumanFace's iris slide. A mask in texture space caught the neighbouring UV islands too (a crease over the nose)."""
    me = model.data
    attr = me.color_attributes.new("EyeMask", "BYTE_COLOR", "POINT")
    co = np.array([v.co[:] for v in me.vertices])
    col = np.zeros((len(co), 4), np.float32)
    col[:, 3] = 1.0
    for ch, e in enumerate(eyes):
        r = np.sqrt(((co[:, 0] - e["x"]) / (e["w"] / 2)) ** 2 + ((co[:, 2] - e["z"]) / (e["h"] / 2)) ** 2)
        front = np.abs(co[:, 1] - e["surface_y"]) < 0.01
        col[:, ch] = np.where(front, 1.0 - smooth((r - 0.55) / 0.4), 0.0)
    attr.data.foreach_set("color", col.ravel())
    me.color_attributes.active_color = attr
    me.color_attributes.render_color_index = me.color_attributes.find("EyeMask")
    log("eye mask: %d / %d vertices" % (int((col[:, 0] > 0.01).sum()), int((col[:, 1] > 0.01).sum())))


def part_lips(model, m, k, face_y):
    """Cuts the face along the lip line (a horizontal plane through it, across the mouth's width) and splits it, so
    jawOpen opens a real gap. Returns a mask of the vertices on the lower side of the cut."""
    bm = bmesh.new()
    bm.from_mesh(model.data)
    mw = m["w"] / 2
    faces = [f for f in bm.faces if f.calc_center_median().y < face_y
             and abs(f.calc_center_median().x - m["x"]) < mw * 1.05 and abs(f.calc_center_median().z - m["z"]) < 0.008 * k]
    geom = list({v for f in faces for v in f.verts}) + list({e for f in faces for e in f.edges}) + faces
    res = bmesh.ops.bisect_plane(bm, geom=geom, plane_co=(0, 0, m["z"]), plane_no=(0, 0, 1), dist=0.0002)
    cut = [e for e in res["geom_cut"] if isinstance(e, bmesh.types.BMEdge)
           and all(abs(v.co.x - m["x"]) < mw * 0.92 and abs(v.co.z - m["z"]) < 0.0004 for v in e.verts)
           and all(f.calc_center_median().y < face_y for f in e.link_faces)]
    bmesh.ops.split_edges(bm, edges=cut)
    bm.verts.ensure_lookup_table()
    lower = np.zeros(len(bm.verts), bool)
    for v in bm.verts:
        if abs(v.co.z - m["z"]) < 0.0004 and abs(v.co.x - m["x"]) < mw and v.link_faces:
            lower[v.index] = np.mean([f.calc_center_median().z for f in v.link_faces]) < m["z"]
    # the two copies a hair apart: an importer welding duplicate positions would join the lips again
    for v in bm.verts:
        if lower[v.index]:          # back, not down (2026-12-22): seen from the front no gap shows the dark sheet
            v.co.y += 0.0004
    bm.to_mesh(model.data)
    bm.free()
    model.data.update()
    log("lips parted along %d edges" % len(cut))
    return lower


def mouth_bag(model, m, k, sy):
    """A dark curved sheet behind the lips, seen when the mouth opens; textured with the darkest bit of the model's
    own texture (no new material), skinned to the head."""
    me = model.data
    mat = me.materials[0]
    img = next(n.image for n in mat.node_tree.nodes if n.type == "TEX_IMAGE" and n.image and "normal" not in n.image.name.lower())
    w, h = img.size
    px = np.empty(w * h * 4, np.float32)
    img.pixels.foreach_get(px)
    px = px.reshape(h, w, 4)
    # its own dark block in a free corner of the atlas (2026-12-22: the gutters are filled now, so there is no black
    # left to borrow, and a light-clothed person's darkest cloth made a grey mouth): 16 x 16 texels, mips keep it dark
    import texfill
    x0, y0, n = texfill.free_square(texfill.covered(me, w, h, 2), 16)
    px[y0:y0 + n, x0:x0 + n, :3] = (0.045, 0.02, 0.02)
    texfill.KEEP.append((x0, y0, x0 + n, y0 + n))
    img.pixels.foreach_set(px.ravel())
    img.update()
    uv = Vector(((x0 + n / 2) / w, (y0 + n / 2) / h))
    blk = np.array([0.03])
    mw = m["w"] / 2
    tree = BVHTree.FromObject(model, bpy.context.evaluated_depsgraph_get(), deform=False)
    bm = bmesh.new()
    nx, nz = 8, 4
    grid = {}
    for a in range(nx + 1):
        for b in range(nz + 1):
            x = m["x"] + (a / nx * 2 - 1) * mw * 0.95
            z = m["z"] - 0.013 * k + b / nz * 0.017 * k
            y = sy + 0.009 * k + 0.012 * k * ((x - m["x"]) / mw) ** 2
            hit, _ = front_hit(tree, x, z)                 # always behind the skin (a beard, a fuller lip)
            if hit is not None:
                y = max(y, hit.y + 0.004 * k)
            grid[a, b] = bm.verts.new((x, y, z))
    for a in range(nx):
        for b in range(nz):
            bm.faces.new((grid[a, b], grid[a + 1, b], grid[a + 1, b + 1], grid[a, b + 1]))
    uvl = bm.loops.layers.uv.new(me.uv_layers.active.name)
    for f in bm.faces:
        for l in f.loops:
            l[uvl].uv = uv
    bag = bpy.data.meshes.new("mouth_bag")
    bm.to_mesh(bag)
    bm.free()
    o = bpy.data.objects.new("mouth_bag", bag)
    bpy.context.scene.collection.objects.link(o)
    bag.materials.append(mat)
    o.vertex_groups.new(name="head").add(list(range(len(bag.vertices))), 1.0, "REPLACE")
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    model.select_set(True)
    bpy.context.view_layer.objects.active = model
    bpy.ops.object.join()
    log("mouth: a dark sheet behind the lips (texel %.0f%% luminance)" % (100 * blk.min()))


# ---------------------------------------------------------------------------------------------- shape keys

def smooth(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3 - 2 * x)


def blink_squeeze(co, e, k):
    """eyeBlink (the original key, the default): the painted eye is squeezed down into the lower lid line and the
    upper lid's skin follows it down, so the lashes close over it. The sheet lid (blink_delta, face.blink "sheet") keeps
    the lid's texture unstretched but only works where the hand-fitted opening covers the whole painted eye (Nao); on a
    face whose paint is bigger than the opening (Crowd_12) the paint folds onto the closed lid."""
    a, b = e["w"] / 2, e["h"] / 2
    u = (co[:, 0] - e["x"]) / a
    t = (co[:, 2] - e["z"]) / b
    sy = e["surface_y"]
    near = (np.abs(u) < 1.3) & (np.abs(co[:, 1] - sy) < 0.012) & (t > -1.6) & (t < 3.0) & (co[:, 2] < e["z"] + 0.022)
    rim = 0.25 + 0.75 * np.sqrt(np.clip(1 - u * u, 0.0, 1.0))
    g = smooth((1.3 - np.abs(u)) / 0.3)
    t2 = t.copy()
    inside = near & (np.abs(t) <= rim)
    t2[inside] = -0.85 * rim[inside] + (t[inside] + rim[inside]) * 0.075     # the eye squeezed into a line
    lid = near & (t > rim)
    f = np.clip(1 - (t - rim) / 1.3, 0, 1)
    t2[lid] = t[lid] - 1.7 * rim[lid] * f[lid]                               # the upper lid's skin follows
    low = near & (t < -rim)
    f = np.clip(1 - (-t - rim) / 0.6, 0, 1)
    t2[low] = t[low] + 0.1 * rim[low] * f[low]                               # the lower lid lifts a little
    d = np.zeros_like(co)
    d[:, 2] = (t2 - t) * b * g
    d[:, 1] = -0.0008 * k * g * near * (np.abs(t2 - t) > 1e-6)                # the lid is a touch in front
    return d


def blink_delta(co, e, op, k):
    """eyeBlink: the upper lid comes down over the opening as a sheet (2026-12-22). The old key squeezed the painted eye
    into a line and stretched the lid down by an amount that grew toward the lid's edge, so the triangles along the
    edge sheared by different amounts and the cut (M_HumanFace, in the reference pose) came out as a torn, ragged line
    (Kid_girl, Crowd_12). Now everything from the lid's edge down moves by the same amount at each x (the opening's
    own height there, so the corners hardly move), the skin above stretches smoothly up to the crease, the lower lid
    rises a little to meet it, and the lid rides a hair in front of the lower lid instead of fighting with it.
    `op` is the hand-fitted opening (character.json face.eye_open: the same almond the material cuts); without it, the
    face marks' ellipse."""
    if op:
        cx, cz, hw, up, lo, tilt = op["cx"], op["cz"], op["hw"], op["up"], op["lo"], op.get("tilt", 0.0)
    else:
        cx, cz, hw, up, lo, tilt = e["x"], e["z"], e["w"] / 2, e["h"] / 2, e["h"] / 2, 0.0
    sy = e["surface_y"]
    u = (co[:, 0] - cx) / hw
    q = np.clip(1 - u * u, 0, 1) ** 0.75
    top = cz + up * q + tilt * u
    bot = cz - lo * q + tilt * u
    hgt = top - bot                                              # the opening's height at this x (0 past the corners)
    near = (np.abs(u) < 1.45) & (np.abs(co[:, 1] - sy) < 0.012)
    z = co[:, 2]
    crease = 0.0085 * k                                          # how far above the edge the lid's skin stretches
    # 1 from the lid's edge down, easing to 0 at the crease
    band = 0.0025 * k                                            # the lid's edge moves whole this far up
    lid = smooth((top + band + crease - z) / crease)
    # inside the opening (cut away in the game): from the full drop at the top down to none at the lower lid, so
    # the triangles across the lower lid's edge stay where they are and those across the upper one move whole
    inside = smooth((z - bot) / np.maximum(0.5 * hgt, 1e-5))
    lid = np.where(z <= top, inside, lid)
    lid = np.where(z <= bot, 0.0, lid)                           # the lower lid and the cheek don't come down
    side = smooth((1.45 - np.abs(u)) / 0.45)                     # past the corners, nothing
    drop = 1.08 * hgt * lid * side * near
    # the lower lid rises a little to meet it (from the edge down, fading in 3 mm)
    low = near & (z < bot + 0.0004) & (z > bot - 0.004 * k)
    rise = np.where(low, 0.12 * hgt * smooth((z - (bot - 0.004 * k)) / (0.004 * k)) * side, 0.0)
    d = np.zeros_like(co)
    d[:, 2] = -drop + rise
    d[:, 1] = -0.0006 * k * smooth(drop / np.maximum(hgt.max(), 1e-6) * 2) * near     # the closing lid in front
    return d


def seam_normals(model, m, lower):
    """The lips are cut apart (part_lips) and each side of the cut shades from its own faces only: a dark crease
    across the mouth in the game (Crowd_11). Both copies of each cut vertex get the normal the unbroken face had
    (the average of the pair's), as custom normals."""
    me = model.data
    n = len(lower)
    co = np.array([v.co[:] for v in me.vertices[:n]])
    vn = np.array([v.normal[:] for v in me.vertices])
    on = np.nonzero(lower[:n])[0]
    if not len(on):
        return
    from mathutils.kdtree import KDTree
    kd = KDTree(n)
    for i in range(n):
        kd.insert(Vector(co[i]), i)
    kd.balance()
    fix = {}
    for i in on:
        best = None
        for (p, j, dist) in kd.find_n(Vector(co[i]) + Vector((0, -0.0004, 0.0)), 4):
            if j != i and not lower[j] and (best is None or dist < best[1]):
                best = (j, dist)
        if best is None or best[1] > 0.0015:
            continue
        nn = vn[i] + vn[best[0]]
        nn /= max(np.linalg.norm(nn), 1e-9)
        fix[i] = fix[best[0]] = nn
    cn = np.empty(len(me.loops) * 3)
    me.corner_normals.foreach_get("vector", cn)
    cn = cn.reshape(-1, 3)
    li = np.empty(len(me.loops), int)
    me.loops.foreach_get("vertex_index", li)
    for l, v in enumerate(li):
        if v in fix:
            cn[l] = fix[v]
    me.normals_split_custom_set([tuple(x) for x in cn])
    log("lip seam: %d vertices share their pair's normal" % len(fix))


def shape_keys(model, marks, k, tree0, with_eyes, lower, spec_face=None):
    me = model.data
    if not me.shape_keys:
        model.shape_key_add(name="Basis", from_mix=False)
    co = np.array([v.co[:] for v in me.vertices])
    body = np.ones(len(co), bool)

    def add(name, delta):
        sk = model.shape_key_add(name=name, from_mix=False)
        sk.data.foreach_set("co", (co + delta).ravel())
        sk.value = 0.0                  # Blender 5.3 starts a new key at 1 (every morph on in the previews and the glTF)
        log("key %s: %d vertices move (max %.1f mm)" % (name, int((np.abs(delta).sum(1) > 1e-6).sum()), 1000 * np.abs(delta).max()))

    opens = (spec_face or {}).get("eye_open") or []
    for i, (side, e) in enumerate(zip("lr", marks["eyes"])):
        if not with_eyes:
            add("eyeBlinkLeft" if side == "l" else "eyeBlinkRight", np.zeros_like(co))
            continue
        if (spec_face or {}).get("blink") == "sheet":
            add("eyeBlinkLeft" if side == "l" else "eyeBlinkRight", blink_delta(co, e, opens[i] if i < len(opens) else None, k))
        else:
            add("eyeBlinkLeft" if side == "l" else "eyeBlinkRight", blink_squeeze(co, e, k))
    m = marks["mouth"]
    mw = m["w"] / 2
    front_m, _ = front_hit(tree0, m["x"], m["z"])
    fy = front_m.y if front_m is not None else co[:, 1].min()
    dx = co[:, 0] - m["x"]
    dz = co[:, 2] - m["z"]
    facing = co[:, 1] < fy + 0.045 * k
    # jawOpen: under the lip line, the chin and the lower lip turn about a hinge under the ears
    side_fade = smooth((mw * 1.9 + 0.012 * k - np.abs(dx)) / (0.025 * k))
    cut = np.abs(dx) < mw * 0.92                         # across the parted lips the lower side moves whole
    lw = np.zeros(len(co))
    lw[: len(lower)] = lower
    on_line = np.abs(dz) < 0.0004                        # the cut's two copies: the lower one goes
    below = np.where(cut, np.where(on_line, lw, (dz < 0).astype(float)), smooth((-dz) / 0.0025))
    # an oval opening: the lower lip drops most in the middle, the corners hardly (deeper down the chin moves whole)
    taper = np.sqrt(np.clip(1 - (dx / (mw * 0.98)) ** 2, 0, 1))
    deep = smooth((-dz) / (0.012 * k))
    below = below * (taper + (1 - taper) * deep)
    chin = smooth((dz + 0.085 * k) / (0.02 * k))
    w = facing * side_fade * below * chin
    hinge = np.array([m["x"], fy + 0.085 * k, m["z"] + 0.022 * k])
    ang = math.radians(14.0) * w
    y, z = co[:, 1] - hinge[1], co[:, 2] - hinge[2]
    d = np.zeros_like(co)
    d[:, 1] = (y * np.cos(ang) - z * np.sin(ang)) - y
    d[:, 2] = (y * np.sin(ang) + z * np.cos(ang)) - z
    add("jawOpen", d)
    lips = facing * smooth(1 - np.sqrt((dx / (mw * 1.25)) ** 2 + (dz / (0.014 * k)) ** 2))
    d = np.zeros_like(co)
    d[:, 0] = -0.32 * dx * lips
    d[:, 1] = -0.003 * k * lips
    add("mouthFunnel", d)
    corner = lips * np.clip(np.abs(dx) / mw, 0, 1.2)
    d = np.zeros_like(co)
    d[:, 0] = np.sign(dx) * 0.0022 * k * corner
    d[:, 2] = 0.003 * k * corner
    d[:, 1] = 0.0008 * k * corner
    add("mouthSmile", d)
    d = np.zeros_like(co)
    for e in marks["eyes"]:
        bz = e["z"] + e["h"] * 0.5 + 0.008 * k
        br = facing * smooth(1 - np.abs(co[:, 0] - e["x"]) / (e["w"] * 0.85)) * smooth(1 - np.abs(co[:, 2] - bz - 0.006 * k) / (0.014 * k))
        d[:, 2] += 0.0035 * k * br
    add("browUp", d)
