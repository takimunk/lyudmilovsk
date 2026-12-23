"""Builds the residents' models: blender/residents/cache/looks.json -> one skinned glb per townsperson.

    Blender -b -P blender/residents/build_residents.py -- [--only key,key] [--limit N] [--shard I/N] [--force]
    (or python3 with pip bpy; docs/residents.md has the whole pipeline)

Needs: the MPFB2 extension with the assets (tools/residents/mhdata_assets.py), the wardrobe scan (wardrobe_scan.py)
and the atlases (atlases.py: layout.json). Writes blender/residents/export/<Model>.glb + <Model>.json (what was built,
triangles, height; local only, like the atlases: unreal/scripts/import_residents.py takes them into the game).

One person:
1. MakeHuman body from the look's macros and modelling targets (looks.py), no taller than MAX_BODY_M;
2. the game rig (56 bones, SK_Human_Skeleton: blender/humans/mpfb_pipeline.add_ue_rig);
3. eyes, eyebrows, eyelashes, teeth, tongue, hair, garments, shoes fitted by MPFB, accessories by accessories.py;
4. every shape key folded into the mesh, the body under the clothes and the helper geometry deleted;
5. the budget: the body away from the face and the heavy garments decimated to BUDGET triangles (kids KID_BUDGET),
   teeth always (nobody looks at 7000 triangles of teeth);
6. six face morphs for ULyudBodyAnimInstance (eyeBlinkLeft/Right, jawOpen, mouthFunnel, mouthSmile, browUp) from
   MakeHuman's expression units in the person's ancestry mix, carried over to brows, lashes, teeth, tongue, beards;
7. UVs into the atlas tiles and the tint in UV channels 1-2 (TintRG, TintBA: r, g | b, amount; linear colour);
8. all joined into one mesh with four material sections Skin, Cloth, Hair, Eyes and exported as glb (no images).
"""
import argparse
import hashlib
import json
import math
import os
import sys
import time

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "blender", "humans"))
import wardrobe as W  # noqa: E402

LOOKS = os.path.join(HERE, "cache", "looks.json")
SCAN = os.path.join(HERE, "cache", "wardrobe")
ATLASES = os.path.join(HERE, "atlases")
EXPORT = os.path.join(HERE, "export")
# the close-up pass (docs/residents.md "Close-up pass") is the next build, off by default so the October models (build 7)
# stay exactly reproducible: RES_NEXT=1 (or --next) turns it on, and every model rebuilds as build 8
NEXT = os.environ.get("RES_NEXT", "") == "1" or "--next" in sys.argv
BUILD_VERSION = 8 if NEXT else 7   # bump when the build itself changes (forces every model to rebuild)
#                            5: rest_fix.py after the export (eyes/jaw/feet rest as the clips expect, soles lifted
#                            onto the floor); it
#                            upgrades models of build 4 in place (sidecar build 4 -> 5), so 4 -> 5 needs no rebuild
#                            6: look pass 2026-12-22 (hair shaped off the eyes and under hats, coat cuts, skin undertone
#                            in the tint, beard colour): every model rebuilds
#                            7: look pass round 2 (open eyes, resting expression, feathered beards, hats on the
#                            skull, autumn coats and tights for everyone, even hems)
#                            8 (NEXT only): close-up pass (resting lids, light brows and beards, lower lashes, wrists in
#                            the cuffs; atlases.py --next: the lids round the eyes); round 2: bob01/bob02 hug the
#                            head, finer beards, the fishing hat built (atlases.py --next: bob tiles, beard tile);
#                            round 3: the scalp under the hair / a hat in the hair's / the hat's section (the LODs)
#                            round 4: the jaw turns the lower teeth about its hinge, the skin under beards in their
#                            colour (atlases.py --next: bob02's strips grow into their fringe)

MAX_BODY_M = 1.88          # CharacterStandard.h MaxNpcHeight 195 cm with hair, shoes and headroom
BUDGET = 24000             # docs/characters.md: 24k triangles for an adult (18k for a hi3d child; MakeHuman children
KID_BUDGET = 24000         # have the adults' topology, the face alone is ~9k)
SECTIONS = ("Skin", "Cloth", "Hair", "Eyes")
LASH_RGB = (0.012, 0.010, 0.009)

# face morph name -> [(expression unit, weight)]  (data/targets/expression/units/<race>/<unit>.target.gz)
FACE = {
    "eyeBlinkLeft": [("eye-left-closure", 1.0)],
    "eyeBlinkRight": [("eye-right-closure", 1.0)],
    "jawOpen": [("mouth-open", 1.0)],
    "mouthFunnel": [("mouth-protusion", 0.8), ("mouth-pursing", 0.4)],
    "mouthSmile": [("mouth-corner-puller", 1.0)],
    "browUp": [("eyebrows-left-up", 1.0), ("eyebrows-right-up", 1.0)],
}
MORPH_TO = ("eyebrows", "eyelashes", "teeth", "tongue", "facial_hair")
HEAD_BONES = ("head", "neck_01", "jaw", "eye_l", "eye_r")
CAPS = {"suit": 5500, "dress": 5000, "outer": 4500, "top": 3500, "bottom": 3500, "shoes": 1600, "hat": 1500,
        "glasses": 1200, "hair": 4000}   # triangles per part before the body is touched


_P = None


def P():
    """blender/humans/mpfb_pipeline, with its rig files written once per process into a folder of its own (it
    rewrites them on every add_ue_rig: parallel builds read each other's half-written JSON)."""
    global _P
    if _P is None:
        import mpfb_pipeline
        mpfb_pipeline.CACHE = os.path.join(HERE, "cache", "rig_%d" % os.getpid())
        files = mpfb_pipeline._ue_rig_files()
        mpfb_pipeline._ue_rig_files = lambda: files
        _P = mpfb_pipeline
    return _P


def srgb_to_linear(c):
    c = float(c)
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def lin(rgb):
    return tuple(srgb_to_linear(c) for c in rgb[:3])


# ------------------------------------------------------------------------------------------------ scene

def ctx_override(active, selected):
    return bpy.context.temp_override(active_object=active, object=active, selected_objects=selected,
                                     selected_editable_objects=selected)


def clear_scene(keep_materials):
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    for coll in (bpy.data.meshes, bpy.data.armatures, bpy.data.materials, bpy.data.images, bpy.data.node_groups,
                 bpy.data.shape_keys if hasattr(bpy.data, "shape_keys") else []):
        for d in list(coll):
            if d.users == 0 and d not in keep_materials:
                try:
                    coll.remove(d)
                except Exception:
                    pass


def section_materials():
    mats = {}
    for s in SECTIONS:
        m = bpy.data.materials.get(s) or bpy.data.materials.new(s)
        m.use_fake_user = True
        mats[s] = m
    return mats


# ------------------------------------------------------------------------------------------------ data

class Data:
    def __init__(self, atlases=ATLASES):
        with open(os.path.join(atlases, "layout.json"), encoding="utf-8") as f:
            self.layout = json.load(f)
        self.dir = atlases
        # the layout's id: the tiles the UVs point into (an atlas repainted in place needs no rebuild, a moved tile does)
        tiles = {s: sec["tiles"] for s, sec in self.layout["sections"].items()}
        self.layout_id = hashlib.sha1(json.dumps(tiles, sort_keys=True).encode("utf-8")).hexdigest()[:10]
        self.tile = {}
        for s, sec in self.layout["sections"].items():
            for key, rect in sec["tiles"].items():
                self.tile[key] = (s, rect)
        self.scan = {}
        for fn in os.listdir(SCAN):
            if fn.endswith(".json"):
                with open(os.path.join(SCAN, fn), encoding="utf-8") as f:
                    d = json.load(f)
                self.scan["%s/%s" % (d["subdir"], d["name"])] = d
        self.units = {}            # (unit, race) -> deltas (N, 3) in basemesh space

    def unit_deltas(self, bm, unit, race):
        key = (unit, race)
        if key not in self.units:
            s = P().services()
            path = os.path.join(s["LocationService"].get_mpfb_data("targets"), "expression", "units", race, unit + ".target.gz")
            sk = bm.data.shape_keys
            basis = sk.key_blocks[0]
            n = len(basis.data)
            b = np.empty(n * 3)
            basis.data.foreach_get("co", b)
            s["TargetService"].load_target(bm, path, weight=0.0, name="x_" + unit + "_" + race)
            k = bm.data.shape_keys.key_blocks["x_" + unit + "_" + race]
            c = np.empty(n * 3)
            k.data.foreach_get("co", c)
            self.units[key] = (c - b).reshape(-1, 3)
            bm.shape_key_remove(k)
        return self.units[key]


# ----------------------------------------------------------------------------------------------- body

def make_body(look, name):
    s = P().services()
    macro = dict(s["TargetService"].get_default_macro_info_dict())
    macro.update({k: v for k, v in look["macro"].items() if k != "race"})
    macro["race"] = dict(look["macro"]["race"])
    troot = s["LocationService"].get_mpfb_data("targets")
    for attempt in range(4):
        bm = s["HumanService"].create_human(macro_detail_dict=macro)
        bm.name = name
        for rel, w in sorted(look["targets"].items()):
            s["TargetService"].load_target(bm, os.path.join(troot, rel + ".target.gz"), weight=float(w))
        add_expression(bm, look, troot)
        h = body_height(bm)
        if h <= MAX_BODY_M or attempt == 3:
            return bm, h
        macro["height"] = max(0.0, macro["height"] - 0.1 * (1 + attempt))
        mesh = bm.data
        bpy.data.objects.remove(bm, do_unlink=True)
        bpy.data.meshes.remove(mesh)
    return bm, h


def expression_units(look):
    """[(unit, race, weight)] of the person's resting expression (looks.py `expression`, MakeHuman expression units in
    their ancestry mix): baked into the base shape like the modelling targets, so the six morphs work on top of it."""
    race = look["macro"]["race"]
    expr = look.get("expression", {})
    if NEXT:
        expr = {u: next_lid(u, float(w)) for u, w in expr.items()}
    return [(u, r, float(w) * rw) for u, w in sorted(expr.items())
            for r, rw in sorted(race.items()) if rw > 1e-3 and abs(float(w)) > 1e-4]


# NEXT: the resting lids of build 7 (opened-up 0.3-0.55 and the closure run backwards) showed white above the iris
# all round on 4 in 10 faces at close range, a stare: the lift kept at about half
NEXT_LIDS = {"eye-opened-up": 0.5, "eye-closure": 0.4}


def next_lid(unit, w):
    k = NEXT_LIDS.get(unit.replace("left-", "").replace("right-", ""))
    return w * k if k is not None and (w < 0 or "opened" in unit) else w


# NEXT: the face's mean linear luminance of every skin tile (atlases.py's Skin atlas round the eyes, measured once on
# the build 7 atlases), for light_hair_tint
SKIN_FACE_LUM = {
    "middleage_african_female": 0.05, "middleage_african_male": 0.049, "middleage_asian_female": 0.437,
    "middleage_asian_male": 0.374, "middleage_caucasian_female": 0.396, "middleage_caucasian_male": 0.372,
    "old_african_female": 0.033, "old_african_male": 0.047, "old_asian_female": 0.342, "old_asian_male": 0.222,
    "old_caucasian_female": 0.39, "old_caucasian_male": 0.409, "young_african_female": 0.052,
    "young_african_male": 0.041, "young_asian_female": 0.445, "young_asian_male": 0.364,
    "young_caucasian_female": 0.464, "young_caucasian_female2": 0.433, "young_caucasian_male": 0.458,
    "young_caucasian_male2": 0.365}
_LUM = (0.2126, 0.7152, 0.0722)


def light_hair_tint(rgb, look, knee, rest, skin_cap):
    """NEXT: light brows and beards (blond, grey, white) read as pale bars and white paint spatter at close range,
    worst on dark skin: the strands are opaque (masked Hair) and their tint is a solid light shape on the face.
    Above a luminance of `knee` the tint keeps `rest` of what is over it, and never ends up lighter than `skin_cap`
    times the face's own colour (the strands' grey detail is about half white, so a tint equal to the skin's
    albedo draws them about as light as the skin): light, but reading as hair. Grey ones are warmed a little."""
    rgb = np.array(rgb, dtype=np.float64)
    lum = float(rgb @ np.array(_LUM))
    if lum <= knee:
        return rgb
    skin = SKIN_FACE_LUM.get(look.get("skin", ""), 0.35) * float(look.get("skin_tint", 1.0)) * \
        float(np.array(look.get("skin_rgb", (1.0, 1.0, 1.0)), dtype=np.float64) @ np.array(_LUM))
    target = min(knee + rest * (lum - knee), max(skin_cap * skin, 0.02))
    if target >= lum:
        return rgb
    out = rgb * (target / lum)
    if rgb.max() - rgb.min() < 0.05:
        out = out * np.array([1.06, 1.0, 0.90])
    return out


def brow_tint(look):
    """The brows' tint (NEXT: light_hair_tint, no lighter than the face)."""
    rgb = tuple(float(c) for c in look["brow_rgb"])
    if not NEXT:
        return rgb
    return tuple(float(c) for c in light_hair_tint(rgb, look, 0.10, 0.30, 1.0))


def add_expression(bm, look, troot):
    s = P().services()
    for unit, r, w in expression_units(look):
        name = "expr_%s_%s" % (unit, r)
        s["TargetService"].load_target(bm, os.path.join(troot, "expression", "units", r, unit + ".target.gz"),
                                       weight=0.0, name=name)
        kb = bm.data.shape_keys.key_blocks[name]
        kb.slider_min = -1.0             # a negative weight is the unit run backwards (a closure opens the lids)
        kb.value = w


def body_height(bm):
    dg = bpy.context.evaluated_depsgraph_get()
    ev = bm.evaluated_get(dg)
    me = ev.to_mesh()
    co = np.empty(len(me.vertices) * 3)
    me.vertices.foreach_get("co", co)
    ev.to_mesh_clear()
    z = co.reshape(-1, 3)[:, 2]
    return float(z.max() - z.min()) * bm.matrix_world.to_scale()[2]


def mixed_coords(obj):
    """Vertex positions with every shape key mixed in (what the eye sees), shape (N, 3)."""
    me = obj.data
    n = len(me.vertices)
    co = np.empty(n * 3)
    if not me.shape_keys:
        me.vertices.foreach_get("co", co)
        return co.reshape(-1, 3)
    blocks = me.shape_keys.key_blocks
    blocks[0].data.foreach_get("co", co)
    base = co.copy()
    tot = base.copy()
    c = np.empty(n * 3)
    for k in blocks[1:]:
        if k.value == 0.0 or k.mute:
            continue
        k.data.foreach_get("co", c)
        tot += (c - base) * k.value
    return tot.reshape(-1, 3)


def fold_keys(obj):
    co = mixed_coords(obj)
    if obj.data.shape_keys:
        obj.shape_key_clear()
    obj.data.vertices.foreach_set("co", co.reshape(-1))
    obj.data.update()


def apply_modifiers(obj, kinds):
    for m in list(obj.modifiers):
        if m.type in kinds:
            with ctx_override(obj, [obj]):
                bpy.ops.object.modifier_apply(modifier=m.name)


# --------------------------------------------------------------------------------------------- budget

def tris(obj):
    return sum(len(p.vertices) - 2 for p in obj.data.polygons)


def protected_faces(obj, bones):
    gi = {g.index: g.name for g in obj.vertex_groups}
    prot = np.zeros(len(obj.data.vertices), bool)
    for v in obj.data.vertices:
        for g in v.groups:
            if gi.get(g.group) in bones and g.weight > 0.05:
                prot[v.index] = True
                break
    n = 0
    for p in obj.data.polygons:
        if any(prot[i] for i in p.vertices):
            n += len(p.vertices) - 2
    return n


def decimate(obj, ratio, protect=None, soft=()):
    """Collapse-decimates obj to ratio of its faces; vertices in the bone groups `protect` are kept (as far as the
    collapse lets them: their edges cost twenty times more), those in `soft` partly."""
    if ratio >= 0.98:
        return
    vg = None
    if protect:
        weights = np.ones(len(obj.data.vertices))
        gi = {g.index: g.name for g in obj.vertex_groups}
        for v in obj.data.vertices:
            for g in v.groups:
                name = gi.get(g.group)
                if name in protect and g.weight > 0.05:
                    weights[v.index] = 0.0
                elif name in soft and g.weight > 0.3:
                    weights[v.index] = min(weights[v.index], 0.6)
        vg = obj.vertex_groups.new(name="_decimate")
        for i, w in enumerate(weights):
            vg.add([i], float(w), "REPLACE")
    mod = obj.modifiers.new("_dec", "DECIMATE")
    mod.decimate_type = "COLLAPSE"
    mod.ratio = ratio
    mod.use_collapse_triangulate = False
    if vg is not None:
        mod.vertex_group = vg.name
        mod.vertex_group_factor = 10.0
    # the decimate must run before the armature
    while obj.modifiers.find(mod.name) > 0:
        with ctx_override(obj, [obj]):
            bpy.ops.object.modifier_move_up(modifier=mod.name)
    with ctx_override(obj, [obj]):
        bpy.ops.object.modifier_apply(modifier=mod.name)
    g = obj.vertex_groups.get("_decimate")
    if g is not None:
        obj.vertex_groups.remove(g)


# ---------------------------------------------------------------------------------------------- morphs

def body_morphs(data, bm, look):
    """{morph: deltas (N, 3)} for the basemesh as built (before any vertex is deleted)."""
    race = look["macro"]["race"]
    out = {}
    for morph, units in FACE.items():
        d = None
        for unit, w in units:
            for r, rw in race.items():
                if rw <= 1e-3:
                    continue
                part = data.unit_deltas(bm, unit, r) * (w * rw)
                d = part if d is None else d + part
        out[morph] = d
    # a blink closes the lids from where the resting expression put them: its eye units are taken off the closure
    # (eye-left-closure lands where it lands on a neutral face), so a wider or narrower resting eye still shuts
    for morph, side in (("eyeBlinkLeft", "eye-left-"), ("eyeBlinkRight", "eye-right-")):
        for unit, r, w in expression_units(look):
            if unit.startswith(side):
                out[morph] = out[morph] - data.unit_deltas(bm, unit, r) * w
    return out


def world(obj, co):
    m = np.array(obj.matrix_world)
    return co @ m[:3, :3].T + m[:3, 3]


def transfer_morphs(src_co, src_morphs, obj, k=4, exact=False):
    """Gives obj the morphs of the nearest source vertices (inverse distance weights; world space)."""
    from mathutils import kdtree
    tree = kdtree.KDTree(len(src_co))
    for i, c in enumerate(src_co):
        tree.insert(c, i)
    tree.balance()
    n = len(obj.data.vertices)
    co = np.empty(n * 3)
    obj.data.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    wco = world(obj, co)
    idx = np.zeros((n, k), int)
    wts = np.zeros((n, k))
    for i, c in enumerate(wco):
        found = tree.find_n(c, k)
        if exact and found and found[0][2] < 1e-5:
            idx[i, 0], wts[i, 0] = found[0][1], 1.0
            continue
        for j, (_, fi, dist) in enumerate(found):
            idx[i, j] = fi
            wts[i, j] = 1.0 / (dist + 1e-4) ** 2
    wts /= np.maximum(wts.sum(1, keepdims=True), 1e-12)
    inv = np.linalg.inv(np.array(obj.matrix_world)[:3, :3])
    if obj.data.shape_keys is None:
        obj.shape_key_add(name="Basis", from_mix=False)
    for name, d in src_morphs.items():
        dd = (d[idx] * wts[..., None]).sum(1) @ inv.T          # world delta -> object space
        if not np.any(np.abs(dd) > 1e-6):
            continue
        key = obj.shape_key_add(name=name, from_mix=False)
        key.data.foreach_set("co", (co + dd).reshape(-1))
        key.value = 0.0


def proxy_bindings(name, subdir):
    """[(refs (3,), weights (3,))] per vertex of a proxy's .mhclo (basemesh vertex indices), in MPFB's load order."""
    mhclo = P().find_mhclo(name, subdir)
    refs, wts, on = [], [], False
    for line in open(mhclo, encoding="utf-8", errors="replace"):
        t = line.split()
        if not t:
            continue
        if t[0] == "verts":
            on = True
            continue
        if on:
            if not t[0].lstrip("-").isdigit():
                break
            if len(t) == 1:
                refs.append((int(t[0]),) * 3), wts.append((1.0, 0.0, 0.0))
            else:
                refs.append(tuple(int(x) for x in t[:3])), wts.append(tuple(float(x) for x in t[3:6]))
    return np.array(refs, int), np.array(wts)


def bound_morphs(obj, morphs_full, bm_full_co):
    """The morphs of a proxy through its own .mhclo bindings (the basemesh vertices MPFB fitted it to, helpers
    included): exact for the eyelashes, whose nearest skin vertex changes when the resting expression moves the lids.
    False (nothing done) when the proxy's vertices don't match its bindings."""
    try:
        refs, w = proxy_bindings(obj["res_name"], obj["res_kind"])
    except Exception:                                       # noqa: BLE001
        return False
    n = len(obj.data.vertices)
    if len(refs) != n or refs.max() >= len(bm_full_co):
        return False
    co = np.empty(n * 3)
    obj.data.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    fit = (bm_full_co[refs] * w[..., None]).sum(1)
    if os.environ.get("RES_DEBUG"):
        print("bound_morphs %s: fit error %.5f m" % (obj["res_name"], np.abs(world(obj, co) - fit).max()))
    if np.abs(world(obj, co) - fit).max() > 0.008:        # offsets are tiny for lashes; anything else: not ours
        return False
    inv = np.linalg.inv(np.array(obj.matrix_world)[:3, :3])
    if obj.data.shape_keys is None:
        obj.shape_key_add(name="Basis", from_mix=False)
    for name, d in morphs_full.items():
        dd = (d[refs] * w[..., None]).sum(1) @ inv.T
        if not np.any(np.abs(dd) > 1e-6):
            continue
        key = obj.shape_key_add(name=name, from_mix=False)
        key.data.foreach_set("co", (co + dd).reshape(-1))
        key.value = 0.0
    return True


def jaw_rigid(src_co, src_morphs, obj, lower_only=True, share=1.0):
    """Teeth and tongue only ride the jaw: jawOpen moves each lower piece (connected part below the bite) by the
    mean of what the nearest skin does; the upper teeth stay. (Per vertex the tips took the lower lip along and
    turned the teeth into fangs.)"""
    import bmesh
    if "jawOpen" not in src_morphs:
        return
    tmp = {"jawOpen": src_morphs["jawOpen"]}
    transfer_morphs(src_co, tmp, obj, k=6)
    keys = obj.data.shape_keys
    if keys is None or "jawOpen" not in keys.key_blocks:
        return
    n = len(obj.data.vertices)
    base = np.empty(n * 3)
    keys.key_blocks[0].data.foreach_get("co", base)
    base = base.reshape(-1, 3)
    jaw = np.empty(n * 3)
    keys.key_blocks["jawOpen"].data.foreach_get("co", jaw)
    d = jaw.reshape(-1, 3) - base
    b = bmesh.new()
    b.from_mesh(obj.data)
    b.verts.ensure_lookup_table()
    comp = np.full(n, -1)
    c = 0
    for v in b.verts:
        if comp[v.index] >= 0:
            continue
        stack = [v]
        comp[v.index] = c
        while stack:
            cur = stack.pop()
            for e in cur.link_edges:
                o = e.other_vert(cur)
                if comp[o.index] < 0:
                    comp[o.index] = c
                    stack.append(o)
        c += 1
    b.free()
    mid = np.median(base[:, 2])
    out = np.zeros_like(d)
    for i in range(c):
        m = comp == i
        if lower_only and base[m, 2].mean() > mid:
            continue
        out[m] = d[m].mean(0) * share
    keys.key_blocks["jawOpen"].data.foreach_set("co", (base + out).reshape(-1))


TEETH_NEXT_RATIO = 0.2     # build 8: the teeth keep 20 % of their triangles (7: 12 %, each tooth a shrunken lump with
#                            dark gaps between them)
JAW_BAND = 0.0015          # build 8: the gum (one mesh, upper and lower) turns with the jaw below the bite, +-1.5 mm


def jaw_hinge(src_co, src_morphs, obj, arm, kind, share=1.0):
    """Build 8's jaw for the teeth and the tongue: jawOpen turns the lower set about the jaw bone's head, one rotation
    fitted (least squares, about the left-right axis) to what the nearest skin does at the lower teeth.

    Build 7's jaw_rigid moved each connected piece by its own mean: MakeHuman's gums are one mesh (upper and lower),
    so the whole gum, the upper one too, slid down with the jaw over the upper teeth, and each lower tooth dropped by
    its own amount, out of the gum; a mouth a little open (talking, chatter 0.1-0.4) showed the gum's inside and the
    dark cavity instead of the edges of the teeth. Here a tooth below the bite turns whole, the gum per vertex (below
    the bite, blended over JAW_BAND), the tongue whole by `share` of the angle."""
    import bmesh
    if "jawOpen" not in src_morphs or "jaw" not in arm.data.bones:
        return None
    n = len(obj.data.vertices)
    co = np.empty(n * 3)
    obj.data.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    wco = world(obj, co)
    # what the skin does at each vertex (as build 7's transfer, k=6), to fit the angle to
    from mathutils import kdtree
    tree = kdtree.KDTree(len(src_co))
    for i, c in enumerate(src_co):
        tree.insert(c, i)
    tree.balance()
    d = src_morphs["jawOpen"]
    want = np.zeros((n, 3))
    for i, c in enumerate(wco):
        found = tree.find_n(c, 6)
        w = np.array([1.0 / (f[2] + 1e-4) ** 2 for f in found])
        want[i] = (d[[f[1] for f in found]] * w[:, None]).sum(0) / w.sum()
    hinge = np.array(arm.matrix_world @ arm.data.bones["jaw"].head_local)
    # pieces
    b = bmesh.new()
    b.from_mesh(obj.data)
    b.verts.ensure_lookup_table()
    comp = np.full(n, -1)
    c = 0
    for v in b.verts:
        if comp[v.index] >= 0:
            continue
        stack = [v]
        comp[v.index] = c
        while stack:
            cur = stack.pop()
            for e in cur.link_edges:
                o = e.other_vert(cur)
                if comp[o.index] < 0:
                    comp[o.index] = c
                    stack.append(o)
        c += 1
    b.free()
    weight = np.zeros(n)
    if kind == "teeth":
        sizes = np.bincount(comp, minlength=c)
        gum = sizes > max(60, 4 * np.median(sizes))           # the gums: pieces far bigger than a tooth
        teeth = [i for i in range(c) if not gum[i]]
        cz = np.array([wco[comp == i, 2].mean() for i in teeth])
        if len(teeth) < 4:
            return None
        mid = np.median(cz)
        upper = [i for i, z in zip(teeth, cz) if z > mid]
        lower = [i for i, z in zip(teeth, cz) if z <= mid]
        # the bite: between the lowest points of the upper teeth and the highest of the lower ones
        bite = 0.5 * (np.median([wco[comp == i, 2].min() for i in upper]) +
                      np.median([wco[comp == i, 2].max() for i in lower]))
        for i in lower:
            weight[comp == i] = 1.0
        for i in np.nonzero(gum)[0]:
            m = comp == i
            weight[m] = np.clip((bite + JAW_BAND - wco[m, 2]) / (2 * JAW_BAND), 0.0, 1.0)
        fit = np.isin(comp, lower)
    else:
        weight[:] = share
        fit = np.ones(n, bool)
    # small-angle least squares about the x axis through the hinge: d = theta * (x cross r) = theta * (0, -rz, ry)
    r = wco - hinge
    t = np.stack([np.zeros(n), -r[:, 2], r[:, 1]], 1)
    theta = float((want[fit] * t[fit]).sum() / max((t[fit] ** 2).sum(), 1e-12))
    ang = theta * weight
    cs, sn = np.cos(ang), np.sin(ang)
    new = wco.copy()
    new[:, 1] = hinge[1] + r[:, 1] * cs - r[:, 2] * sn
    new[:, 2] = hinge[2] + r[:, 1] * sn + r[:, 2] * cs
    inv = np.linalg.inv(np.array(obj.matrix_world)[:3, :3])
    dd = (new - wco) @ inv.T
    if obj.data.shape_keys is None:
        obj.shape_key_add(name="Basis", from_mix=False)
    key = obj.data.shape_keys.key_blocks.get("jawOpen") or obj.shape_key_add(name="jawOpen", from_mix=False)
    key.data.foreach_set("co", (co + dd).reshape(-1))
    key.value = 0.0
    return math.degrees(theta)


# ------------------------------------------------------------------------------------------- uvs/tints

def set_uvs(obj, data, tile_key, face_tints):
    """UVs into the atlas tile; TintRG/TintBA from face_tints: per face (r, g, b, amount)."""
    section, rect = data.tile[tile_key]
    me = obj.data
    uvl = me.uv_layers.active or me.uv_layers.new(name="UVMap")
    uvl.name = "UVMap"
    n = len(me.loops)
    uv = np.empty(n * 2)
    uvl.data.foreach_get("uv", uv)
    uv = np.clip(uv.reshape(-1, 2), 0.0, 1.0)
    u0, v0, u1, v1 = rect
    uv[:, 0] = u0 + uv[:, 0] * (u1 - u0)
    uv[:, 1] = v0 + uv[:, 1] * (v1 - v0)
    uvl.data.foreach_set("uv", uv.reshape(-1))
    # per-loop tint from per-face tint
    loop_face = np.empty(n, int)
    for p in me.polygons:
        loop_face[p.loop_start:p.loop_start + p.loop_total] = p.index
    ft = np.asarray(face_tints, dtype=np.float64).reshape(-1, 4)
    lt = ft[loop_face]
    for name, cols in (("TintRG", (0, 1)), ("TintBA", (2, 3))):
        lay = me.uv_layers.get(name) or me.uv_layers.new(name=name)
        lay.data.foreach_set("uv", lt[:, cols].reshape(-1))
    # drop any other UV layer (keep the three in order)
    for lay in list(me.uv_layers):
        if lay.name not in ("UVMap", "TintRG", "TintBA"):
            me.uv_layers.remove(lay)
    return section


def assign(obj, mats, section):
    me = obj.data
    me.materials.clear()
    me.materials.append(mats[section])
    me.polygons.foreach_set("material_index", [0] * len(me.polygons))


def uniform(n, rgb, amount):
    return [tuple(rgb) + (amount,)] * n


# ----------------------------------------------------------------------------------------------- build

def add(bm, folder, subdir, atype):
    obj = P().add_asset(bm, folder, subdir, atype)
    obj["res_kind"] = subdir
    obj["res_name"] = folder
    return obj


def build_one(look, data, mats, out_dir):
    t0 = time.time()
    name = look["model"]
    clear_scene(set(mats.values()))
    bm, height = make_body(look, name)
    morph_src = body_morphs(data, bm, look)
    arm = P().add_ue_rig(bm)
    arm.name = arm.data.name = "Armature_" + name

    parts = []          # (obj, kind)
    eyes = add(bm, "low-poly", "eyes", "Eyes")
    parts.append((eyes, "eyes"))
    parts.append((add(bm, look["eyebrows"], "eyebrows", "Eyebrows"), "eyebrows"))
    parts.append((add(bm, look["eyelashes"], "eyelashes", "Eyelashes"), "eyelashes"))
    parts.append((add(bm, "teeth_base", "teeth", "Teeth"), "teeth"))
    parts.append((add(bm, "tongue01", "tongue", "Tongue"), "tongue"))
    if look.get("hair"):
        parts.append((add(bm, look["hair"], "hair", "Hair"), "hair"))
    for g in look["clothes"]:
        cut = look.get("cuts", {}).get(g)
        before = delete_members(bm) if cut else None
        obj = add(bm, g, "clothes", "Clothes")
        if cut:
            cut_garment(obj, bm, g, cut, before)
        parts.append((obj, "clothes"))
    parts += add_accessories(look, bm, arm)

    # the body as the face morphs see it: positions (world) of every basemesh vertex, before deletions
    full_co = world(bm, mixed_coords(bm))
    in_body = body_group_mask(bm)
    src_idx = np.nonzero(in_body)[0]
    src_co = full_co[src_idx]
    full_morphs = {m: world_delta(bm, d) for m, d in morph_src.items()}
    src_morphs = {m: d[src_idx] for m, d in full_morphs.items()}
    from mathutils.bvhtree import BVHTree
    body_tree = BVHTree.FromPolygons(full_co.tolist(), [tuple(pp.vertices) for pp in bm.data.polygons
                                                        if all(in_body[v] for v in pp.vertices)])

    # fold everything, delete the hidden body and the helpers
    for o in [bm] + [p for p, _ in parts]:
        fold_keys(o)
    shape_hair(parts, body_tree)
    if NEXT:
        shorten_lower_lashes(parts, body_tree)
    oidx = bm.data.attributes.new("oidx", "INT", "POINT")
    oidx.data.foreach_set("value", np.arange(len(bm.data.vertices)))
    if NEXT:
        wrist_masks(bm)
    apply_modifiers(bm, {"MASK"})
    if len(bm.data.vertices) and not hasattr(bm.data.attributes.get("oidx"), "data"):
        raise RuntimeError("lost the vertex index attribute")
    remove_loose(bm)
    hide_body_under(bm, [p for p, k in parts if k == "clothes"])
    kept = np.empty(len(bm.data.vertices) * 3)
    bm.data.vertices.foreach_get("co", kept)
    kept_tree = BVHTree.FromPolygons(world(bm, kept.reshape(-1, 3)).tolist(), [tuple(pp.vertices) for pp in bm.data.polygons])
    for p, k in parts:
        if k == "clothes" and W.GARMENTS.get(p["res_name"], {}).get("kind") in ("dress", "top"):
            relax_garment(p, arm, W.GARMENTS[p["res_name"]]["kind"], kept_tree)
        elif k == "clothes" and p["res_name"] in SKIRT_SUITS:
            relax_garment(p, arm, "skirt", kept_tree)

    # tights: the visible legs under a skirt or a dress become a knit garment of their own (Cloth section)
    tights = split_tights(bm, look)
    if tights is not None:
        parts.append((tights, "tights"))

    # UVs, tints, materials (before the budget: the decimation carries UVs and tints along, island by island)
    skin_t = float(look["skin_tint"]) * 0.5
    skin_rgb = tuple(skin_t * k for k in look.get("skin_rgb", (1.0, 1.0, 1.0)))     # the person's undertone
    sec = set_uvs(bm, data, "skins/" + look["skin"], uniform(len(bm.data.polygons), skin_rgb, 1.0))
    assign(bm, mats, sec)
    for p, k in parts:
        me = p.data
        nf = len(me.polygons)
        if k == "eyes":
            sec = set_uvs(p, data, "eyes/" + look["iris"], uniform(nf, (0.5, 0.5, 0.5), 0.0))
        elif k in ("teeth", "tongue"):
            sec = set_uvs(p, data, "%s/%s" % (k, p["res_name"]), uniform(nf, (0.5, 0.5, 0.5), 0.0))
        elif k == "eyebrows":
            sec = set_uvs(p, data, "eyebrows/" + p["res_name"], uniform(nf, brow_tint(look), 1.0))
        elif k == "eyelashes":
            sec = set_uvs(p, data, "eyelashes/" + p["res_name"], uniform(nf, LASH_RGB, 1.0))
        elif k == "hair":
            sec = set_uvs(p, data, "hair/" + p["res_name"], uniform(nf, look["hair_rgb"], 1.0))
        elif k == "clothes" and p.get("kind") == "fishing_hat":
            t = look.get("accessory_tints", {}).get(p["res_name"])
            sec = set_uvs(p, data, "clothes/" + p["res_name"], uniform(nf, lin(t) if t else (0.5, 0.5, 0.5), 1.0 if t else 0.0))
        elif k == "clothes":
            sec = set_uvs(p, data, "clothes/" + p["res_name"], garment_tints(p, look, data))
        elif k == "tights":
            sec = set_uvs(p, data, TIGHTS_TILE["kid" if look["age"] < 13 or look.get("tights_knit") else "adult"],
                          uniform(nf, lin(look["tights"]), 1.0))
        else:
            sec = accessory_uvs(p, look, data)
        assign(p, mats, sec)

    # garments under garments (after the tints: the slot scan counts the faces of the whole garment)
    # (winter looks: the scarf is the top layer, so the coat's collar never pokes through it)
    covers = [p for p, k in parts if k == "accessory" and p.get("kind") == "scarf"] if look.get("season") == "winter" else []
    hide_under_layers(parts, body_tree, height, covers=covers)

    # budget: teeth always, then caps per part, then the body away from the face and hands
    budget = int(os.environ.get("RES_BUDGET", KID_BUDGET if look["age"] < 13 else BUDGET))
    for p, k in parts:
        if k == "teeth":
            decimate(p, TEETH_NEXT_RATIO if NEXT else 0.12)
        elif k == "clothes":
            kind = W.GARMENTS.get(p["res_name"], {}).get("kind")
            cap = CAPS.get(kind, 5000)
            if tris(p) > cap:
                decimate(p, cap / tris(p))
        elif k == "hair" and tris(p) > CAPS["hair"]:
            decimate(p, CAPS["hair"] / tris(p))
    total = tris(bm) + sum(tris(p) for p, _ in parts)
    over = total - budget
    if over > 200:
        # the body: never below its head plus 55 % of the rest (thin arms and fingers collapse to nothing below that)
        head_f = protected_faces(bm, HEAD_BONES)
        floor = head_f + 0.55 * (tris(bm) - head_f)
        cut = min(over, tris(bm) - floor)
        if cut > 200:
            before = tris(bm)
            decimate(bm, (before - cut) / before, protect=HEAD_BONES, soft=("hand_l", "hand_r"))
            over -= before - tris(bm)
    for _ in range(3):
        # then clothes and hair (the budget is a hard cap), each by its share, never below 55 % of what it has in one
        # round; another round when a floor held some back
        over = tris(bm) + sum(tris(p) for p, _ in parts) - budget      # measured, not estimated
        if over <= 0:
            break
        cl = [p for p, k in parts if k in ("clothes", "hair", "tights") and tris(p) > 400]
        tot_cl = sum(tris(p) for p in cl) or 1
        before = sum(tris(p) for p in cl)
        for p in cl:
            t = tris(p)
            target = max(0.55 * t, t - over * 1.02 * t / tot_cl)
            decimate(p, target / t)
        done = before - sum(tris(p) for p in cl)
        if done <= 0:
            break
    if os.environ.get("RES_DEBUG"):
        print("budget %s: %d -> %d (budget %d)" % (name, total, tris(bm) + sum(tris(p) for p, _ in parts), budget))
    hide_under_layers(parts, body_tree, height, delete=False, covers=covers)   # decimation flattened the covers: again
    if NEXT:
        scalp = hair_scalp(bm, parts, look, data, mats)
        if os.environ.get("RES_DEBUG"):
            print("scalp %s: %d faces to Hair, %d to Cloth" % ((name,) + scalp))
        hair_normals(parts)
        shade = beard_shadow(bm, parts, look, data)
        if os.environ.get("RES_DEBUG"):
            print("beard shadow %s: %d vertices" % (name, shade))

    # face morphs: the body from its own (kept) vertices, the rest from the nearest body vertices
    bco = np.empty(len(bm.data.vertices) * 3)
    bm.data.vertices.foreach_get("co", bco)
    transfer_morphs(src_co, src_morphs, bm, k=4, exact=True)
    for p, k in parts:
        kind = k if k != "accessory" else ("facial_hair" if p.get("tint_slot") == "facial_hair" else "accessory")
        if kind in ("teeth", "tongue") and NEXT:
            deg = jaw_hinge(src_co, src_morphs, p, arm, kind, share=0.8)
            if os.environ.get("RES_DEBUG"):
                print("jaw %s %s: %s deg" % (name, kind, deg))
        elif kind in ("teeth", "tongue"):
            jaw_rigid(src_co, src_morphs, p, lower_only=(kind == "teeth"), share=1.0 if kind == "teeth" else 0.8)
        elif kind == "eyelashes" and bound_morphs(p, full_morphs, full_co):
            pass
        elif kind in MORPH_TO:
            transfer_morphs(src_co, src_morphs, p, k={"eyelashes": 1, "eyebrows": 2}.get(kind, 4))

    # one mesh
    mesh = join([bm] + [p for p, _ in parts], bm)
    clean_groups(mesh, arm)
    triangulate(mesh)           # the exporter's own split of n-gons gave a zero-area triangle now and then
    drop_flat_faces(mesh)
    uv0_into_tiles(mesh, data)
    mesh.name = mesh.data.name = "SK_" + name
    for poly in mesh.data.polygons:
        poly.use_smooth = True
    stats = dict(key=look["key"], model=name, hash=look["hash"], build=BUILD_VERSION, atlas=data.layout_id,
                 height_m=round(height, 3),
                 tris=tris(mesh), verts=len(mesh.data.vertices),
                 sections={s: 0 for s in SECTIONS if s in data.layout["sections"]},
                 morphs=[k.name for k in mesh.data.shape_keys.key_blocks[1:]] if mesh.data.shape_keys else [])
    for p in mesh.data.polygons:
        stats["sections"][mesh.data.materials[p.material_index].name] += len(p.vertices) - 2
    path = os.path.join(out_dir, name + ".glb")
    export(arm, mesh, path)
    import rest_fix
    _, lift = rest_fix.fix_glb(path, rest_fix.reference())
    stats["rest_fix"] = rest_fix.REST_VERSION
    stats["lift_cm"] = round(lift * 100, 2)
    stats["seconds"] = round(time.time() - t0, 2)
    with open(os.path.join(out_dir, name + ".json"), "w", encoding="utf-8") as f:
        json.dump(stats, f, indent=1)
    return stats


SCARF_LAYER = 4      # the winter looks' scarf covers the coat's collar (October scarves are not a layer: unchanged)
LAYER = {"shoes": 0.5, "bottom": 1, "suit": 1, "dress": 1, "top": 2, "outer": 3}
LAYER_BY_NAME = {"punkduck_winter_boots": 1.5}    # tall boots go over the trousers (tucked in), shoes under them


def garment_layer(name):
    return LAYER_BY_NAME.get(name, LAYER.get(W.GARMENTS.get(name, {}).get("kind"), 0))


def hide_under_layers(parts, body, height, delete=True, covers=()):
    """Garments under other garments (shoes under trousers, trousers under tall boots, a shirt under a coat).

    MakeHuman's clothes are each fitted to the body, so a bulky shirt pokes out of a slim coat and a sock out of a
    trouser leg. Measured from the body: for each vertex of the inner garment, its nearest point on the (whole) body
    and a ray from there along the body's normal to the cover's lowest layer; a vertex higher than 5 mm under that
    layer goes down to it (rays from the inner garment itself got lost in folded lapels and pockets). With delete,
    faces go whose vertices all see the cover in five directions around their normal (a ray straight out alone hid
    the trousers just under a flared hem). Called again without delete after the budget: decimation flattens the
    cover's shoulders."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    import bmesh
    cl = [(p, garment_layer(p["res_name"])) for p, k in parts if k == "clothes"]
    cl = [(p, l) for p, l in cl if l > 0] + [(p, SCARF_LAYER) for p in covers]
    sink = 0.005
    for inner, li in cl:
        outers = [p for p, l in cl if l > li]
        if not outers or not len(inner.data.vertices):
            continue
        trees = []
        for o in outers:
            n = len(o.data.vertices)
            co = np.empty(n * 3)
            o.data.vertices.foreach_get("co", co)
            co = world(o, co.reshape(-1, 3))
            trees.append(BVHTree.FromPolygons(co.tolist(), [tuple(pp.vertices) for pp in o.data.polygons]))
        me = inner.data
        n = len(me.vertices)
        co = np.empty(n * 3)
        me.vertices.foreach_get("co", co)
        co = co.reshape(-1, 3)
        nr = np.empty(n * 3)
        me.vertices.foreach_get("normal", nr)
        mw = np.array(inner.matrix_world)
        wco = world(inner, co)
        wn = nr.reshape(-1, 3) @ mw[:3, :3].T
        wn /= np.maximum(np.linalg.norm(wn, axis=1, keepdims=True), 1e-9)
        shoes = W.GARMENTS.get(inner["res_name"], {}).get("kind") == "shoes"
        reach = 0.04 if shoes else 0.08
        z_min = 0.055 * height if shoes else -1.0      # shoes: only the sock above the ankle, never the shoe itself
        new = wco.copy()
        hidden = np.zeros(n, bool)
        under = np.full((n, 2), -1)          # (cover, cover polygon) right above the vertex
        pushed = 0
        for i in range(n):
            v = wco[i]
            if v[2] < z_min:
                continue
            q, nq, _f, _d = body.find_nearest(Vector(v), 0.3)
            if q is None:
                continue
            q, nq = np.array(q), np.array(nq)
            h = float((v - q) @ nq)
            H = None
            for ti, t in enumerate(trees):
                hit = t.ray_cast(Vector(q + nq * 0.0005), Vector(nq), 0.25)
                if hit[0] is not None and (H is None or hit[3] < H):
                    H = hit[3]
                    under[i] = (ti, hit[2])
            if H is None:
                continue
            target = max(min(h, H - sink), min(h, 0.5 * H))
            if target < h - 1e-5:
                new[i] = v - nq * (h - target)
                pushed += 1
            if not delete:
                continue
            d = wn[i]
            t1 = np.cross(d, (0.0, 0.0, 1.0) if abs(d[2]) < 0.9 else (1.0, 0.0, 0.0))
            t1 /= np.linalg.norm(t1)
            t2 = np.cross(d, t1)
            c = Vector(new[i])
            ok = True
            for r in (d, d + 0.84 * t1, d - 0.84 * t1, d + 0.84 * t2, d - 0.84 * t2):   # straight out and 40 deg off
                r = Vector(r / np.linalg.norm(r))
                if not any(t.ray_cast(c, r, reach)[0] is not None for t in trees):
                    ok = False
                    break
            hidden[i] = ok
        inv = np.linalg.inv(mw)
        loc = new @ inv[:3, :3].T + inv[:3, 3]
        me.vertices.foreach_set("co", loc.reshape(-1))
        if delete:
            recolour_under(inner, outers, under)
        gone = []
        if delete and hidden.any():
            b = bmesh.new()
            b.from_mesh(me)
            b.verts.ensure_lookup_table()
            gone = [f for f in b.faces if all(hidden[v.index] for v in f.verts)]
            if gone:
                bmesh.ops.delete(b, geom=gone, context="FACES")
            loose = [v for v in b.verts if not v.link_faces]
            if loose:
                bmesh.ops.delete(b, geom=loose, context="VERTS")
            b.to_mesh(me)
            b.free()
        me.update()
        if os.environ.get("RES_DEBUG"):
            print("layers%s: %s under %s: %d faces hidden, %d vertices pushed under" % (
                "" if delete else " (after budget)", inner["res_name"], [o["res_name"] for o in outers], len(gone),
                pushed))


def _hull2d(P):
    """Convex hull (counter-clockwise) of 2D points: Andrew's monotone chain."""
    P = sorted(set(map(tuple, np.round(P, 6))))
    if len(P) < 3:
        return np.array(P)

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lo, up = [], []
    for q in P:
        while len(lo) >= 2 and cross(lo[-2], lo[-1], q) <= 0:
            lo.pop()
        lo.append(q)
    for q in reversed(P):
        while len(up) >= 2 and cross(up[-2], up[-1], q) <= 0:
            up.pop()
        up.append(q)
    return np.array(lo[:-1] + up[:-1])


def _to_hull(xy, c, hull):
    """xy pushed out from c along c->xy to the hull's boundary (if inside it)."""
    d = xy - c
    r = np.linalg.norm(d)
    if r < 1e-6 or len(hull) < 3:
        return xy
    d = d / r
    best = None
    for k in range(len(hull)):
        a, b = hull[k], hull[(k + 1) % len(hull)]
        e = b - a
        den = d[0] * (-e[1]) + d[1] * e[0]
        if abs(den) < 1e-12:
            continue
        w = a - c
        t = (w[0] * (-e[1]) + w[1] * e[0]) / den
        u = (d[0] * w[1] - d[1] * w[0]) / den
        if t > 0 and -1e-6 <= u <= 1 + 1e-6 and (best is None or t < best):
            best = t
    if best is None or best <= r:
        return xy
    return c + d * best


NO_SKIRT_RELAX = {"mindfront_f_beach_dress_01"}     # a two-layer skirt: one convex slice would merge the layers
SKIRT_SUITS = {"female_elegantsuit01"}              # a blouse and a skirt in one: the skirt hangs like a dress's


def relax_garment(obj, arm, kind, body):
    """MakeHuman fits a garment to the body vertex by vertex, so a dress shows the nipples, the navel and the crotch
    (on a girl's body the hem went down between the legs in a spike). Dresses and tops: a light Taubin smoothing
    (no shrinking) away from the garment's edges; dresses also hang below the hips as a convex skirt (each horizontal
    slice pushed out to its convex hull) with heights smoothed along the hem. body: the body that is left (not under
    the clothes), which nothing comes closer to than it was or than 6 mm."""
    from mathutils import Vector
    import bmesh
    me = obj.data
    n = len(me.vertices)
    if n < 20:
        return
    mw = np.array(obj.matrix_world)
    co = np.empty(n * 3)
    me.vertices.foreach_get("co", co)
    P = world(obj, co.reshape(-1, 3))
    b = bmesh.new()
    b.from_mesh(me)
    b.verts.ensure_lookup_table()
    nb = [[e.other_vert(v).index for e in v.link_edges] for v in b.verts]
    edge = np.array([v.is_boundary for v in b.verts])
    b.free()
    ring = np.where(edge, 0, 99)
    for r in range(1, 3):
        for i in np.nonzero(ring == 99)[0]:
            if any(ring[j] == r - 1 for j in nb[i]):
                ring[i] = r
    zt = None
    if kind in ("dress", "skirt") and "thigh_l" in arm.data.bones and obj["res_name"] not in NO_SKIRT_RELAX:
        am = np.array(arm.matrix_world)
        hip = np.array(arm.data.bones["thigh_l"].head_local)
        zt = float((am[:3, :3] @ hip + am[:3, 3])[2]) + 0.02

    def lap(P, mask, f, axes=slice(0, 3)):
        Q = P.copy()
        for i in np.nonzero(mask)[0]:
            if nb[i]:
                Q[i, axes] = P[i, axes] + f * (P[nb[i]].mean(0)[axes] - P[i, axes])
        return Q

    def taubin(P, mask, it):
        for _ in range(it):
            P = lap(lap(P, mask, 0.5), mask, -0.53)
        return P

    def convex_skirt(P):
        sk = np.nonzero(P[:, 2] < zt)[0]
        if not len(sk):
            return P
        Q = P.copy()
        for zc in np.arange(P[sk, 2].min(), zt + 0.01, 0.01):
            sl = sk[np.abs(P[sk, 2] - zc) <= 0.0075]
            if len(sl) < 6:
                continue
            xy = P[sl, :2]
            hull = _hull2d(xy)
            c = xy.mean(0)
            for i in sl:
                Q[i, :2] = _to_hull(P[i, :2], c, hull)
        return Q

    def level_hem(Q, hem):
        """An even hem: every hem vertex to the hem's median height, and the skirt above it stretched or squeezed
        with it, column by column (by the angle around the skirt's axis), fading out towards the hips. MakeHuman's
        skirts hang in points between the legs, and the convex slices tore such a hem into a zigzag."""
        hi = np.nonzero(hem)[0]
        if len(hi) < 8:
            return Q
        Q = Q.copy()
        target = float(np.median(Q[hi, 2]))
        c = Q[hi, :2].mean(0)
        ang = np.arctan2(Q[hi, 1] - c[1], Q[hi, 0] - c[0])
        dz = target - Q[hi, 2]
        o = np.argsort(ang)
        ang, dz = ang[o], dz[o]
        k = 3                                                   # a little smoothing of the deltas round the hem
        dzs = np.convolve(np.concatenate([dz[-k:], dz, dz[:k]]), np.ones(2 * k + 1) / (2 * k + 1), "valid")
        sk = np.nonzero(Q[:, 2] < zt)[0]
        a = np.arctan2(Q[sk, 1] - c[1], Q[sk, 0] - c[0])
        d = np.interp(a, ang, dzs, period=2 * np.pi)
        span = max(zt - target, 0.05)
        w = np.clip((zt - Q[sk, 2]) / span, 0.0, 1.0) ** 1.5
        Q[sk, 2] += w * d
        Q[hi, 2] = target
        return Q

    if kind == "skirt":                                         # a suit's skirt: the blouse above the hips stays
        Q = taubin(P, (ring >= 2) & (P[:, 2] < (zt if zt is not None else -1e9)), 20)
    else:
        Q = taubin(P, ring >= 2, 20)                            # the body's bumps, away from the edges
    if zt is not None:
        skirt = (P[:, 2] < zt) & ~edge
        hem = edge & (P[:, 2] < zt - 0.05)
        Q = level_hem(Q, hem)
        for _ in range(2):
            Q = convex_skirt(Q)
            for _ in range(3):
                Q = lap(Q, skirt, 0.5, axes=slice(2, 3))       # heights only: a hem pulled down between the legs
            for _ in range(4):
                R = Q.copy()
                for i in np.nonzero(hem)[0]:
                    e = [j for j in nb[i] if edge[j]]
                    if e:
                        R[i, 2] = Q[i, 2] + 0.5 * (Q[e, 2].mean() - Q[i, 2])
                Q = R
        Q = level_hem(Q, hem)
        Q = convex_skirt(Q)
        w = np.clip((zt - P[:, 2]) / 0.06, 0.0, 1.0)[:, None]    # fade in below the hips
        sm = taubin(P, (ring >= 2) & ((P[:, 2] < zt) if kind == "skirt" else True), 20)
        Q = sm + w * (Q - sm)
    # where the body is still there (MakeHuman deletes it only well under the garment): never closer to it than
    # before or than 6 mm
    for i in range(n):
        q, nq, _f, _d = body.find_nearest(Vector(Q[i]), 0.03)
        if q is None:
            continue
        q, nq = np.array(q), np.array(nq)
        h = float((Q[i] - q) @ nq)
        q0, nq0, _f0, _d0 = body.find_nearest(Vector(P[i]), 0.2)
        h0 = float((P[i] - np.array(q0)) @ np.array(nq0)) if q0 is not None else 0.006
        want = max(0.002, min(h0, 0.006))
        if h < want:
            Q[i] = Q[i] + nq * (want - h)
    inv = np.linalg.inv(mw)
    loc = Q @ inv[:3, :3].T + inv[:3, 3]
    me.vertices.foreach_set("co", loc.reshape(-1))
    me.update()


TIGHTS_TILE = {"adult": "acc/canvas", "kid": "acc/knit"}     # a fine weave for women, ribbed knit for children
LEG_BONES = ("thigh_", "calf_", "foot_", "ball_")
TIGHTS_UV_SCALE = 0.25


def split_tights(bm, look):
    """look["tights"] (sRGB): the body's leg faces that are still there (under a skirt or a dress, above the shoes) go
    to an object of their own, skinned like the body, that build_one maps into a fabric tile of the Cloth atlas and
    tints: dark tights instead of bare legs in October. None without tights."""
    import bmesh
    if not look.get("tights"):
        return None
    me = bm.data
    n = len(me.vertices)
    arm = next((m.object for m in bm.modifiers if m.type == "ARMATURE" and m.object), None)
    bones = set(arm.data.bones.keys()) if arm else set()
    bone_gi = {g.index for g in bm.vertex_groups if g.name in bones}
    leg_gi = {g.index for g in bm.vertex_groups if g.name in bones and g.name.startswith(LEG_BONES)}
    if not n or not leg_gi:
        return None
    share = np.zeros(n)
    for v in me.vertices:
        tot = leg = 0.0
        for g in v.groups:
            if g.group not in bone_gi:                          # skinning only (not Left/Mid/Right, helpers...)
                continue
            tot += g.weight
            if g.group in leg_gi:
                leg += g.weight
        share[v.index] = leg / tot if tot > 0 else 0.0
    legs = np.array([share[list(p.vertices)].mean() > 0.5 for p in me.polygons])
    if arm is not None and "thigh_l" in arm.data.bones:       # the hips stay skin (under the skirt anyway)
        am = np.array(arm.matrix_world)
        hip_z = float((am[:3, :3] @ np.array(arm.data.bones["thigh_l"].head_local) + am[:3, 3])[2])
        co = np.empty(n * 3)
        me.vertices.foreach_get("co", co)
        z = world(bm, co.reshape(-1, 3))[:, 2]
        legs &= np.array([z[list(p.vertices)].mean() < hip_z for p in me.polygons])
    if not legs.any():
        return None
    t = bm.copy()
    t.data = me.copy()
    for c in bm.users_collection:
        c.objects.link(t)
    t.name = t.data.name = "tights"
    t["res_kind"] = "tights"
    t["res_name"] = "tights"
    for obj, drop in ((t, ~legs), (bm, legs)):
        b = bmesh.new()
        b.from_mesh(obj.data)
        b.faces.ensure_lookup_table()
        bmesh.ops.delete(b, geom=[b.faces[i] for i in np.nonzero(drop)[0]], context="FACES")
        loose = [v for v in b.verts if not v.link_faces]
        if loose:
            bmesh.ops.delete(b, geom=loose, context="VERTS")
        b.to_mesh(obj.data)
        b.free()
        obj.data.update()
    if look["age"] >= 13:          # a woman's tights: the weave magnified to a soft, nearly plain cloth (the ribbed
        uvl = t.data.uv_layers.active     # knit of the children's keeps the body's UV scale)
        uv = np.empty(len(t.data.loops) * 2)
        uvl.data.foreach_get("uv", uv)
        uvl.data.foreach_set("uv", 0.5 + (uv - 0.5) * TIGHTS_UV_SCALE)
    if os.environ.get("RES_DEBUG"):
        print("tights: %d leg faces" % int(legs.sum()))
    return t


def hide_body_under(bm, garments):
    """Body faces that every one of five rays around their normal (straight out and 40 degrees off) finds under a
    garment within 5 cm go: MakeHuman's delete groups keep the body under some tight clothes (a dress's bodice), and
    that body pushed the smoothed dress back out over the nipples."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    import bmesh
    trees = []
    for o in garments:
        n = len(o.data.vertices)
        if not n:
            continue
        co = np.empty(n * 3)
        o.data.vertices.foreach_get("co", co)
        trees.append(BVHTree.FromPolygons(world(o, co.reshape(-1, 3)).tolist(), [tuple(pp.vertices) for pp in o.data.polygons]))
    if not trees:
        return
    me = bm.data
    n = len(me.vertices)
    co = np.empty(n * 3)
    me.vertices.foreach_get("co", co)
    wco = world(bm, co.reshape(-1, 3))
    nr = np.empty(n * 3)
    me.vertices.foreach_get("normal", nr)
    wn = nr.reshape(-1, 3) @ np.array(bm.matrix_world)[:3, :3].T
    wn /= np.maximum(np.linalg.norm(wn, axis=1, keepdims=True), 1e-9)
    hidden = np.zeros(n, bool)
    for i in range(n):
        d = wn[i]
        t1 = np.cross(d, (0.0, 0.0, 1.0) if abs(d[2]) < 0.9 else (1.0, 0.0, 0.0))
        t1 /= np.linalg.norm(t1)
        t2 = np.cross(d, t1)
        c = Vector(wco[i] + d * 0.0005)
        ok = True
        for r in (d, d + 0.84 * t1, d - 0.84 * t1, d + 0.84 * t2, d - 0.84 * t2):
            r = Vector(r / np.linalg.norm(r))
            if not any(t.ray_cast(c, r, 0.05)[0] is not None for t in trees):
                ok = False
                break
        hidden[i] = ok
    if NEXT:
        # the hidden body's edge zigzagged just inside the cuffs and collars (one vertex in, the next out): the
        # body under a garment is kept three edge rings deeper, so its torn edge sits out of sight
        ev = np.empty(len(me.edges) * 2, dtype=np.int64)
        me.edges.foreach_get("vertices", ev)
        ev = ev.reshape(-1, 2)
        for _ in range(3):
            vis = ~hidden
            grow = np.zeros(n, bool)
            grow[ev[vis[ev[:, 0]], 1]] = True
            grow[ev[vis[ev[:, 1]], 0]] = True
            hidden &= ~grow
    b = bmesh.new()
    b.from_mesh(me)
    b.verts.ensure_lookup_table()
    gone = [f for f in b.faces if all(hidden[v.index] for v in f.verts)]
    if gone:
        bmesh.ops.delete(b, geom=gone, context="FACES")
        loose = [v for v in b.verts if not v.link_faces]
        if loose:
            bmesh.ops.delete(b, geom=loose, context="VERTS")
        b.to_mesh(me)
        me.update()
    b.free()
    if os.environ.get("RES_DEBUG"):
        print("body: %d faces under the clothes go" % len(gone))


def recolour_under(inner, outers, under):
    """Faces of the inner garment with the cover right above every vertex take the cover's tint: what still shows
    through a seam of the cover (a coat's armpit) reads as the coat, not as a white shirt."""
    me = inner.data
    rg_i, ba_i = me.uv_layers.get("TintRG"), me.uv_layers.get("TintBA")
    if rg_i is None or ba_i is None:
        return
    tints = []
    for o in outers:
        rg, ba = o.data.uv_layers.get("TintRG"), o.data.uv_layers.get("TintBA")
        if rg is None or ba is None:
            tints.append(None)
            continue
        nl = len(o.data.loops)
        a = np.empty(nl * 2)
        b = np.empty(nl * 2)
        rg.data.foreach_get("uv", a)
        ba.data.foreach_get("uv", b)
        ls = np.empty(len(o.data.polygons), int)
        o.data.polygons.foreach_get("loop_start", ls)
        tints.append(np.concatenate([a.reshape(-1, 2)[ls], b.reshape(-1, 2)[ls]], axis=1))   # per polygon rgba
    nl = len(me.loops)
    a = np.empty(nl * 2)
    b = np.empty(nl * 2)
    rg_i.data.foreach_get("uv", a)
    ba_i.data.foreach_get("uv", b)
    a = a.reshape(-1, 2)
    b = b.reshape(-1, 2)
    n_done = 0
    for p in me.polygons:
        vs = p.vertices
        if any(under[v][0] < 0 for v in vs):
            continue
        ti, pi = under[vs[0]]
        if tints[ti] is None:
            continue
        t = tints[ti][pi]
        for li in range(p.loop_start, p.loop_start + p.loop_total):
            a[li] = t[:2]
            b[li] = t[2:]
        n_done += 1
    rg_i.data.foreach_set("uv", a.reshape(-1))
    ba_i.data.foreach_set("uv", b.reshape(-1))
    if os.environ.get("RES_DEBUG"):
        print("layers: %s: %d faces under the cover take its colour" % (inner["res_name"], n_done))


def body_group_mask(bm):
    """True for the basemesh's own vertices (not the helper geometry)."""
    n = len(bm.data.vertices)
    vg = bm.vertex_groups.get("body")
    if vg is None:
        return np.ones(n, bool)
    m = np.zeros(n, bool)
    gi = vg.index
    for v in bm.data.vertices:
        for g in v.groups:
            if g.group == gi and g.weight > 0.5:
                m[v.index] = True
                break
    return m


def world_delta(obj, d):
    m = np.array(obj.matrix_world)[:3, :3]
    return d @ m.T


def remove_loose(obj):
    import bmesh
    b = bmesh.new()
    b.from_mesh(obj.data)
    loose = [v for v in b.verts if not v.link_faces]
    if loose:
        bmesh.ops.delete(b, geom=loose, context="VERTS")
        b.to_mesh(obj.data)
    b.free()


def garment_tints(obj, look, data):
    g = obj["res_name"]
    scan = data.scan.get("clothes/" + g, {})
    slots = scan.get("slots")
    if slots and "res_face_keep" in obj:                      # a cut garment (cut_garment): the faces it kept
        keep = list(obj["res_face_keep"])
        slots = [slots[i] for i in keep] if len(slots) > max(keep, default=-1) else None
    nf = len(obj.data.polygons)
    if not slots or len(slots) != nf:
        print("build: %s: slot scan missing or stale (%s faces, scan %s): one tint" % (g, nf, len(slots or [])))
        slots = [W.GARMENTS[g]["slots"][-1][1]] * nf
    cache = {}
    out = []
    for s in slots:
        if s not in cache:
            rgb = look["tints"].get("%s:%s" % (g, s))
            cache[s] = (lin(rgb) + (1.0,)) if rgb and not s.startswith("keep") else (0.5, 0.5, 0.5, 0.0)
        out.append(cache[s])
    return out


# ---------------------------------------------------------------------------------------------- hair

HAT_KINDS = ("flat_cap", "knit_beanie", "baseball_cap", "sun_hat", "headscarf", "chef_toque", "fur_hat")


def _smooth(a, b, x):
    t = np.clip((np.asarray(x, dtype=np.float64) - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def _set_world(obj, co):
    m = np.linalg.inv(np.array(obj.matrix_world))
    loc = co @ m[:3, :3].T + m[:3, 3]
    obj.data.vertices.foreach_set("co", loc.reshape(-1))
    obj.data.update()


def shape_hair(parts, body_tree):
    """The hair after fitting (rest pose, keys folded): a fringe never hangs over the eyes (bob01/bob02 and short02
    on small heads covered one eye: it is lifted and swept to just above the brows), and hair under a hat is pressed
    in under the crown and rim (it poked through, and the hats were made big enough to hold it: helmets); faces that
    end up wholly under the crown go (fewer triangles)."""
    hair = next((p for p, k in parts if k == "hair"), None)
    eyes = next((p for p, k in parts if k == "eyes"), None)
    if hair is None or eyes is None or not len(hair.data.vertices):
        return
    n = len(hair.data.vertices)
    co = np.empty(n * 3)
    hair.data.vertices.foreach_get("co", co)
    co = world(hair, co.reshape(-1, 3))
    ne = len(eyes.data.vertices)
    ec = np.empty(ne * 3)
    eyes.data.vertices.foreach_get("co", ec)
    ec = world(eyes, ec.reshape(-1, 3))
    le, re = ec[ec[:, 0] > 0], ec[ec[:, 0] <= 0]
    moved = np.zeros(n, bool)
    if len(le) and len(re):
        ez = 0.5 * (le[:, 2].mean() + re[:, 2].mean())
        ex = 0.5 * (le[:, 0].mean() - re[:, 0].mean())
        ey = float(ec[:, 1].min())                      # the front of the eyeballs (front is -Y)
        brow = ez + 0.029
        x, y, z = co[:, 0], co[:, 1], co[:, 2]
        w = (1 - _smooth(ex + 0.020, ex + 0.036, np.abs(x))) * (1 - _smooth(ey + 0.022, ey + 0.045, y))
        below = np.maximum(brow - z, 0.0)
        # below the brow line: squeezed to a band of a few mm (the strand lies swept up against the forehead), with
        # a soft start above it so the fringe bends rather than folds
        w = w * _smooth(-0.004, 0.006, below)
        dz = w * below * 0.86
        moved = dz > 1e-5
        co[:, 2] = z + dz
    # out of the forehead: what moved stays 3 mm off the skin
    if moved.any():
        from mathutils import Vector
        for i in np.nonzero(moved)[0]:
            loc, nrm, _, dist = body_tree.find_nearest(Vector(co[i]), 0.06)
            if loc is None:
                continue
            loc, nrm = np.array(loc), np.array(nrm)
            if np.dot(co[i] - loc, nrm) < 0.003:
                co[i] = loc + nrm * 0.003
    if hair.get("res_name") in HAIR_SLIM:
        slim_hair(co, body_tree, *HAIR_SLIM[hair["res_name"]])
    if NEXT and hair.get("res_name") in HAIR_HUG and len(le) and len(re):
        hug_hair(co, body_tree, HAIR_HUG[hair["res_name"]], ez, ex, ey)
    culled = None
    if hair.get("res_name") in HAIR_ROUND and len(le) and len(re):
        head_c = np.array([0.5 * (le[:, 0].mean() + re[:, 0].mean()), ey + 0.085, ez + 0.025])
        culled = round_hair(hair, co, body_tree, head_c, *HAIR_ROUND[hair["res_name"]])
    gone = press_under_hat(parts, co, head_c=np.array([0.5 * (le[:, 0].mean() + re[:, 0].mean()), ey + 0.085, ez + 0.025])
                           if len(le) and len(re) else None)
    if culled is not None and culled.any():
        gone = culled if gone is None else (gone | culled)
    _set_world(hair, co)
    if gone is not None and gone.any():
        import bmesh
        b = bmesh.new()
        b.from_mesh(hair.data)
        b.verts.ensure_lookup_table()
        dead = [f for f in b.faces if all(gone[v.index] for v in f.verts)]
        if len(dead) == len(b.faces):
            dead = dead[1:]
        if dead:
            bmesh.ops.delete(b, geom=dead, context="FACES")
            loose = [v for v in b.verts if not v.link_faces]
            bmesh.ops.delete(b, geom=loose, context="VERTS")
            b.to_mesh(hair.data)
            hair.data.update()
        b.free()


def shorten_lower_lashes(parts, body_tree, keep=0.4):
    """NEXT: the lower lashes (MakeHuman's are as long as a third of the upper ones and stand out from the lid) caught
    the sky as a light grey fringe under every eye at close range (the Hair material's sheen on near-black strands):
    they are laid down onto the lid, so they read as the lower lid's lash line."""
    lash = next((p for p, k in parts if k == "eyelashes"), None)
    eyes = next((p for p, k in parts if k == "eyes"), None)
    if lash is None or eyes is None or not len(lash.data.vertices):
        return
    n = len(lash.data.vertices)
    co = np.empty(n * 3)
    lash.data.vertices.foreach_get("co", co)
    co = world(lash, co.reshape(-1, 3))
    ne = len(eyes.data.vertices)
    ec = np.empty(ne * 3)
    eyes.data.vertices.foreach_get("co", ec)
    ec = world(eyes, ec.reshape(-1, 3))
    for side in (ec[:, 0] > 0, ec[:, 0] <= 0):
        if not side.any():
            continue
        c = ec[side].mean(0)
        r = float(np.linalg.norm(ec[side] - c, axis=1).max())
        mine = (np.sign(co[:, 0]) == np.sign(c[0])) & (np.linalg.norm(co - c, axis=1) < 3 * r)
        lower = mine & (co[:, 2] < c[2] - 0.25 * r)
        if lower.sum() < 4:
            continue
        # each vertex keeps `keep` of its height over the lid's skin (never under 0.6 mm): the strip lies down along
        # the lid instead of standing out of it
        from mathutils import Vector
        for i in np.nonzero(lower)[0]:
            loc, nrm, _, dist = body_tree.find_nearest(Vector(co[i]), 0.02)
            if loc is None or dist < 0.0006:
                continue
            loc = np.array(loc)
            co[i] = loc + (co[i] - loc) * max(keep, 0.0006 / dist)
    _set_world(lash, co)


# styles that stood off the head like a helmet: (share of their height over the scalp kept, irregularity)
HAIR_SLIM = {"afro01": (0.86, 0.22), "short04": (0.85, 0.12)}


def slim_hair(co, body_tree, keep, rough):
    """Less bulk and an uneven outline: every vertex keeps `keep` of its height over the scalp, times a smooth
    lumpy field over the directions (+-rough), so the silhouette is no longer one hard dome."""
    from mathutils import Vector
    c = co.mean(0)
    for i in range(len(co)):
        loc, nrm, _, dist = body_tree.find_nearest(Vector(co[i]), 0.2)
        if loc is None:
            continue
        loc, nrm = np.array(loc), np.array(nrm)
        h = float(np.dot(co[i] - loc, nrm))
        if h <= 0.002:
            continue
        d = co[i] - c
        d = d / (np.linalg.norm(d) + 1e-9)
        lump = (math.sin(9.0 * d[0] + 1.3) * math.sin(8.0 * d[1] + 0.4) * math.sin(7.0 * d[2] + 2.1)
                + 0.5 * math.sin(17.0 * d[0] - 13.0 * d[2] + 0.7) * math.sin(15.0 * d[1] + 1.9))
        k = keep * (1.0 + rough * lump / 1.5)
        co[i] = co[i] - (co[i] - loc) + (co[i] - loc) * 1.0 - nrm * h * (1.0 - k)


# NEXT: bobs that stood off the head as a shell of layers (close-up pass round 2): (keep over the crown and back, keep
# low on the sides (cheeks, jaw, nape), keep at the front edge by the face, how far below the eyes "low" is full (m),
# how far behind the front of the eyes the side wall's front edge goes (m; None: not moved, bob01's fringe would notch))
HAIR_HUG = {"bob01": (0.80, 0.32, 0.15, 0.050, None), "bob02": (0.62, 0.50, 0.22, 0.045, 0.035)}


def hug_hair(co, body_tree, prm, ez, ex, ey):
    """NEXT: bob01 stood off the cheeks like a helmet's flaps (its dark inside a black slab in every 3/4 view), bob02's
    layers stood apart so the strips cast ribs of shadow over each other in a low sun (from behind it read as a knit
    hat) and its side wall's front edge hung as a flat strip in front of the outer eye corner. Every vertex's height
    over the body h (nearest point) becomes h0 + (h - h0) * keep: the order of the layers stays (the same keep for all
    of them at one place), only the gaps between them and the shell's stand-off shrink, the most low on the sides and
    at the front edge by the face; that front edge also goes back behind the outer eye corner. It moves along the direction away from the body smoothed over 2.5 cm (the nearest
    point jumps where the jaw meets the neck: moved along it as it is, the shell creased) and never closer than 2 mm."""
    from mathutils import Vector
    from mathutils.kdtree import KDTree
    k_top, k_low, k_front, low_d, tuck = prm
    n = len(co)
    h = np.zeros(n)
    u = np.zeros((n, 3))
    ok = np.zeros(n, bool)
    for i in range(n):
        loc, nrm, _, dist = body_tree.find_nearest(Vector(co[i]), 0.25)
        if loc is None:
            continue
        d = co[i] - np.array(loc)
        h[i] = float(np.linalg.norm(d))
        u[i] = d / h[i] if h[i] > 1e-5 else np.array(nrm)
        ok[i] = True
    kd = KDTree(n)
    for i in range(n):
        kd.insert(co[i], i)
    kd.balance()
    us = np.zeros((n, 3))
    r = 0.025
    for i in range(n):
        acc = np.zeros(3)
        for (_, j, dd) in kd.find_range(co[i], r):
            if ok[j]:
                acc += u[j] * (1.0 - dd / r) ** 2
        us[i] = _unit3(acc) if np.linalg.norm(acc) > 1e-9 else u[i]
    x, y, z = np.abs(co[:, 0]), co[:, 1], co[:, 2]
    low = _smooth(ez + 0.015, ez - low_d, z)                      # 0 above the eyes .. 1 low on the sides
    front = (_smooth(ey + 0.070, ey + 0.025, y) * _smooth(ez + 0.035, ez + 0.005, z)
             * _smooth(ex - 0.005, ex + 0.020, x))                # the side wall's front edge beside the eyes
    keep = k_top + (k_low - k_top) * low
    keep = keep + (np.minimum(keep, k_front) - keep) * front
    h0 = 0.003
    hn = np.where(h > h0, h0 + (h - h0) * keep, h)
    co[ok] = co[ok] - us[ok] * (h - hn)[ok, None]
    # the side wall's front edge beside the eyes goes back behind the outer eye corner (it lies along the temple)
    x, y, z = np.abs(co[:, 0]), co[:, 1], co[:, 2]
    w = 0.0 if tuck is None else (_smooth(ez + 0.040, ez + 0.015, z) * _smooth(ex - 0.005, ex + 0.012, x)
         * (1 - _smooth(ex + 0.050, ex + 0.075, x)))
    if tuck is not None:
        co[:, 1] = y + w * np.maximum(ey + tuck - y, 0.0)
    for i in np.nonzero(ok)[0]:
        loc, nrm, _, dist = body_tree.find_nearest(Vector(co[i]), 0.05)
        if loc is None:
            continue
        loc = np.array(loc)
        d = co[i] - loc
        if np.linalg.norm(d) < 0.002:
            co[i] = loc + _unit3(d if np.linalg.norm(d) > 1e-6 else us[i]) * 0.002


# NEXT: how far bob02's shading normals lean from their own towards the shell's outward direction (hair_normals;
# bob01's fringe side went darker with it: not used there)
_HAIR_ALPHA = {}


def hair_alpha(data):
    """The Hair atlas's alpha (rows from the bottom: row = v * height), read once per process."""
    if data.dir not in _HAIR_ALPHA:
        im = bpy.data.images.load(os.path.join(data.dir, data.layout["sections"]["Hair"]["file"]))
        w, h = im.size
        px = np.empty(w * h * 4, np.float32)
        im.pixels.foreach_get(px)
        _HAIR_ALPHA[data.dir] = px.reshape(h, w, 4)[..., 3].copy()
        bpy.data.images.remove(im)
    return _HAIR_ALPHA[data.dir]


def opaque_spot(alpha, rect, block=8):
    """The middle of the largest solid patch of a hair tile, solid at every mip down to the patch's size:
    -> (u, v, radius in UV) or None."""
    h, w = alpha.shape
    x0, x1 = int(round(rect[0] * w)), int(round(rect[2] * w))
    y0, y1 = int(round(rect[1] * h)), int(round(rect[3] * h))
    a = alpha[y0:y1, x0:x1]
    nb_y, nb_x = a.shape[0] // block, a.shape[1] // block
    a = a[:nb_y * block, :nb_x * block].reshape(nb_y, block, nb_x, block)
    m = (a.mean((1, 3)) > 0.985) & (a.min((1, 3)) > 0.6)
    if not m.any():
        return None
    k = 0
    while True:
        e = m.copy()
        e[1:] &= m[:-1]; e[:-1] &= m[1:]; e[:, 1:] &= m[:, :-1]; e[:, :-1] &= m[:, 1:]
        e[0] = e[-1] = False; e[:, 0] = e[:, -1] = False
        if not e.any():
            break
        m, k = e, k + 1
    ys, xs = np.nonzero(m)
    cy, cx = ys.mean(), xs.mean()
    j = int(np.argmin((ys - cy) ** 2 + (xs - cx) ** 2))
    u = (x0 + (xs[j] + 0.5) * block) / w
    v = (y0 + (ys[j] + 0.5) * block) / h
    return u, v, (k + 0.5) * block / w


def _ray_layers(tree, o, n, left, test, depth=4):
    """First hit along n (from o, within left m, up to depth layers) that test(loc, tri) accepts, or None."""
    for _ in range(depth):
        loc, _n, ti, dist = tree.ray_cast(o, n, left)
        if loc is None:
            return None
        if test(loc, ti):
            return loc, ti
        left -= dist + 0.0005
        o = loc + n * 0.0005
        if left <= 0:
            return None
    return None


class _Shell:
    """A part's triangles (world), their loops' UVs and tints, as a BVH to cast rays at."""
    def __init__(self, obj):
        from mathutils.bvhtree import BVHTree
        me = obj.data
        co = np.empty(len(me.vertices) * 3)
        me.vertices.foreach_get("co", co)
        self.co = world(obj, co.reshape(-1, 3))
        self.lay = {}
        for name in ("UVMap", "TintRG", "TintBA"):
            a = np.empty(len(me.loops) * 2)
            me.uv_layers[name].data.foreach_get("uv", a)
            self.lay[name] = a.reshape(-1, 2)
        self.tris, self.loops = [], []
        for p in me.polygons:
            ls = list(range(p.loop_start, p.loop_start + p.loop_total))
            for k in range(1, len(ls) - 1):
                t = (ls[0], ls[k], ls[k + 1])
                self.tris.append(tuple(me.loops[l].vertex_index for l in t))
                self.loops.append(t)
        self.tree = BVHTree.FromPolygons(self.co.tolist(), self.tris)

    def at(self, loc, ti, name):
        from mathutils import Vector
        from mathutils.geometry import barycentric_transform
        a_, b_, c_ = (Vector(self.co[v]) for v in self.tris[ti])
        la, lb, lc = self.loops[ti]
        L = self.lay[name]
        r = barycentric_transform(loc, a_, b_, c_, Vector((*L[la], 0)), Vector((*L[lb], 0)), Vector((*L[lc], 0)))
        return float(r[0]), float(r[1])


def hair_scalp(bm, parts, look, data, mats):
    """NEXT: the head skin under the hair reads as hair, under a hat as the hat. A ray along the skin's normal from
    each head vertex (within 6 cm, up to four layers deep): a hat over it, or a hair card whose texel there is solid.
    Body faces whose every vertex has the hair over it move to the Hair section with the hair's tint, their UVs in a
    solid patch of the style's own tile (solid down to the patch's mip); under a hat, to the Cloth section with the
    hat's UVs and tint where the ray met it (a face across one of the hat's UV seams takes its centre's). Up close
    nothing changes (they sat under solid hair or the hat); at the engine's lower LODs, where the cards and the hat thin
    out, the scalp no longer shows through as skin-coloured blotches. No triangle more, no section more.
    -> (faces to Hair, faces to Cloth)"""
    from mathutils import Vector
    hair = next((p for p, k in parts if k == "hair"), None)
    hat = next((p for p, k in parts if (k == "accessory" and p.get("kind") in HAT_KINDS) or
                (k == "clothes" and p.get("kind") == "fishing_hat")), None)
    hs = _Shell(hair) if hair is not None and len(hair.data.polygons) else None
    ts = _Shell(hat) if hat is not None and len(hat.data.polygons) else None
    spot = None
    if hs is not None:
        alpha = hair_alpha(data)
        ah, aw = alpha.shape
        spot = opaque_spot(alpha, data.tile["hair/" + hair["res_name"]][1])

        def solid(loc, ti):
            u, v = hs.at(loc, ti, "UVMap")
            return alpha[min(ah - 1, max(0, int(v * ah))), min(aw - 1, max(0, int(u * aw)))] > 0.5
    if spot is None:
        hs = None
    if hs is None and ts is None:
        return 0, 0
    me = bm.data
    nv = len(me.vertices)
    co = np.empty(nv * 3)
    me.vertices.foreach_get("co", co)
    co = world(bm, co.reshape(-1, 3))
    vn = np.empty(nv * 3)
    me.vertices.foreach_get("normal", vn)
    vn = vn.reshape(-1, 3) @ np.array(bm.matrix_world)[:3, :3].T
    vn /= np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-9)
    if ts is not None:
        a_, b_, c_ = (ts.co[np.array(ts.tris)[:, k]] for k in range(3))
        ts_n = np.cross(b_ - a_, c_ - a_)
        ts_n /= np.maximum(np.linalg.norm(ts_n, axis=1, keepdims=True), 1e-12)
    lo_z = min([s.co[:, 2].min() for s in (hs, ts) if s is not None]) - 0.01
    by = np.zeros(nv, np.int8)              # 1 hair, 2 hat
    hat_hit = {}
    for i in np.nonzero(co[:, 2] > lo_z)[0]:
        n = Vector(vn[i])
        o = Vector(co[i]) - n * 0.004
        if ts is not None:
            # the hat only where it lies on the skull (a cap's brim over the brow is no cover)
            h = _ray_layers(ts.tree, o, n, 0.034, lambda loc, ti: True, 1)
            if h is not None and abs(Vector(ts_n[h[1]]).dot(n)) > 0.6:
                by[i] = 2
                hat_hit[i] = h
                continue
        if hs is not None and _ray_layers(hs.tree, o, n, 0.064, solid) is not None:
            by[i] = 1
    names = [m.name for m in me.materials]
    for sec in ("Hair", "Cloth"):              # the section order stays Skin, Hair, Cloth after the join
        if sec in mats and mats[sec].name not in names:
            me.materials.append(mats[sec])
            names.append(mats[sec].name)
    uvl = me.uv_layers["UVMap"].data
    rg, ba = me.uv_layers["TintRG"].data, me.uv_layers["TintBA"].data
    nh = nc = 0
    if hs is not None:
        hi = names.index(mats["Hair"].name)
        c = co[by == 1].mean(0) if (by == 1).any() else co.mean(0)
        u0, v0, r = spot
        hr = look["hair_rgb"]
    ci = names.index(mats["Cloth"].name)
    for p in me.polygons:
        vs = list(p.vertices)
        kinds = set(int(by[v]) for v in vs)
        if kinds == {1}:
            p.material_index = hi
            for l in range(p.loop_start, p.loop_start + p.loop_total):
                d = co[me.loops[l].vertex_index] - c
                az = math.atan2(d[0], -d[1]) / math.pi                     # -1..1 round the head
                el = max(-1.0, min(1.0, d[2] / 0.12))
                uvl[l].uv = (u0 + 0.7 * r * az, v0 + 0.7 * r * (aw / ah) * el)
                rg[l].uv = (hr[0], hr[1])
                ba[l].uv = (hr[2], 1.0)
            nh += 1
        elif 0 not in kinds and 2 in kinds:
            # under the hat (a hair vertex among them sits under the hat as well): the hat's own texels
            hv = [v for v in vs if by[v] == 2]
            got = {v: (ts.at(*hat_hit[v], "UVMap"), ts.at(*hat_hit[v], "TintRG"), ts.at(*hat_hit[v], "TintBA")) for v in hv}
            uvs = np.array([g[0] for g in got.values()])
            if np.ptp(uvs, 0).max() > 0.01 or len(hv) < len(vs):
                ctr = Vector(co[vs].mean(0))
                nn = Vector(vn[vs].mean(0)).normalized()
                h = _ray_layers(ts.tree, ctr - nn * 0.004, nn, 0.034, lambda loc, ti: True, 1)
                if h is None or abs(Vector(ts_n[h[1]]).dot(nn)) <= 0.6:
                    continue
                one = (ts.at(*h, "UVMap"), ts.at(*h, "TintRG"), ts.at(*h, "TintBA"))
                got = {v: one for v in vs}
            p.material_index = ci
            for l in range(p.loop_start, p.loop_start + p.loop_total):
                g = got[me.loops[l].vertex_index]
                uvl[l].uv, rg[l].uv, ba[l].uv = g
            nc += 1
    return nh, nc


BEARD_SHADOW = 1.0         # NEXT: how far the skin under a beard goes toward the beard's colour (at full coverage)
BEARD_SHADOW_FULL = 0.35   # smoothed coverage that counts as full
BEARD_SHADOW_PASSES = 8    # smoothing passes over the skin's edges (it fades out ~1 cm past the shell)
BEARD_SHADOW_RATIO = (0.30, 1.00)   # ... per channel, as a factor on the skin's tint: never lighter (a grey or brown beard on
# dark skin lifted the skin under it by up to 1.3: pale patches, and the tint past 1, out of TEXCOORD_1's range)


def beard_shadow(bm, parts, look, data):
    """NEXT: the skin under a beard or a mustache in the beard's colour, by how dense the beard is over it.

    Up close the masked beard (0.5 clip) shows the skin between its strands and where a shell cell drops out, and at
    the cheek line and the mustache's lower edge that read as bare patches, skin-coloured holes in a painted beard.
    A ray along the skin's normal from each face vertex (within 1.6 cm) meets the beard's shell; the band of
    coverage that face draws is how dense the beard is there (none where a cell is left out), smoothed over the skin
    (so it fades out past the beard's edge and blurs the cells), and the skin's tint (TintRG/TintBA, per loop: it
    interpolates over the face) goes that far toward the beard's colour: the gaps read as the beard's own shadow,
    stubble, like a real beard's skin. Only the body's Skin loops change: no triangle, UV or section more.
    -> vertices tinted"""
    from mathutils import Vector
    import accessories as ACC
    beards = [p for p, k in parts if k == "accessory" and p.get("tint_slot") == "facial_hair" and len(p.data.polygons)]
    if not beards:
        return 0
    rect = data.tile.get("acc/beard")
    if rect is None:
        return 0
    v0, v1 = rect[1][1], rect[1][3]
    shells = [_Shell(p) for p in beards]
    cover = []
    for s in shells:
        uv = s.lay["UVMap"]
        v = np.array([uv[list(t)].mean(0)[1] for t in s.loops])
        k = np.clip(((v - v0) / max(v1 - v0, 1e-9) * ACC.BEARD_K).astype(int), 0, ACC.BEARD_K - 1)
        cover.append(np.array(ACC.BEARD_COVER)[k])
    me = bm.data
    nv = len(me.vertices)
    co = np.empty(nv * 3)
    me.vertices.foreach_get("co", co)
    co = world(bm, co.reshape(-1, 3))
    vn = np.empty(nv * 3)
    me.vertices.foreach_get("normal", vn)
    vn = vn.reshape(-1, 3) @ np.array(bm.matrix_world)[:3, :3].T
    vn /= np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-9)
    lo = np.min([s.co.min(0) for s in shells], 0) - 0.02
    hi = np.max([s.co.max(0) for s in shells], 0) + 0.02
    near = np.nonzero(((co >= lo) & (co <= hi)).all(1))[0]
    w = np.zeros(nv)
    for i in near:
        o = Vector(co[i]) - Vector(vn[i]) * 0.002
        n = Vector(vn[i])
        for s, cv in zip(shells, cover):
            h = s.tree.ray_cast(o, n, 0.016)
            if h[0] is not None:
                w[i] = max(w[i], float(cv[h[2]]))
    # smoothed over the skin round it (the shell's cells are ~1 cm: a few passes blur them, and fade past the edge)
    sel = np.zeros(nv, bool)
    sel[near] = True
    ed = np.empty(len(me.edges) * 2, int)
    me.edges.foreach_get("vertices", ed)
    ed = ed.reshape(-1, 2)
    ed = ed[sel[ed[:, 0]] & sel[ed[:, 1]]]
    deg = np.bincount(ed.ravel(), minlength=nv).astype(np.float64)
    for _ in range(BEARD_SHADOW_PASSES):
        acc = np.zeros(nv)
        np.add.at(acc, ed[:, 0], w[ed[:, 1]])
        np.add.at(acc, ed[:, 1], w[ed[:, 0]])
        avg = np.where(deg > 0, acc / np.maximum(deg, 1), w)
        w = np.where(sel, 0.5 * w + 0.5 * avg, w)
    w = np.clip(w / BEARD_SHADOW_FULL, 0.0, 1.0) ** 0.5       # the dense body full, the sparse edge still a shade
    if not (w > 0.01).any():
        return 0
    # the face's colour as the skin's tint draws it, and the beard's
    face = SKIN_FACE_LUM.get(look.get("skin", ""), 0.35) * float(look.get("skin_tint", 1.0)) * \
        np.array(look.get("skin_rgb", (1.0, 1.0, 1.0)), dtype=np.float64)
    ratio = np.clip(np.array(beard_rgb(look)) / np.maximum(face, 1e-4), *BEARD_SHADOW_RATIO)
    skin_i = {i for i, m in enumerate(me.materials) if m.name.split(".")[0] == "Skin"}
    rg, ba = me.uv_layers["TintRG"].data, me.uv_layers["TintBA"].data
    n = 0
    done = set()
    for p in me.polygons:
        if p.material_index not in skin_i:
            continue
        for l in range(p.loop_start, p.loop_start + p.loop_total):
            vi = me.loops[l].vertex_index
            a = BEARD_SHADOW * w[vi]
            if a <= 0.005:
                continue
            m = 1.0 + (ratio - 1.0) * a
            r, g = rg[l].uv
            b, amt = ba[l].uv
            rg[l].uv = (min(r * m[0], 0.998), min(g * m[1], 0.998))
            ba[l].uv = (min(b * m[2], 0.998), amt)
            done.add(vi)
    return len(done)


HAIR_NORMAL_BLEND = {"bob02": 0.7}


def hair_normals(parts):
    """NEXT: bob02 is layers of strips, each with its own normals, so every strip edge was a step in the
    shading as well (ribs, in a low sun most). Their shading normals lean towards the outward direction from the
    head's centre (the shell's, smooth over the whole style), as hair cards are usually shaded; the geometry is
    unchanged. (Custom normals: they go through the join and the glb as the mesh's normals.)"""
    hair = next((p for p, k in parts if k == "hair"), None)
    if hair is None or hair.get("res_name") not in HAIR_NORMAL_BLEND or not len(hair.data.vertices):
        return
    t = HAIR_NORMAL_BLEND[hair["res_name"]]
    me = hair.data
    n = len(me.vertices)
    co = np.empty(n * 3)
    me.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    vn = np.empty(n * 3)
    me.vertices.foreach_get("normal", vn)
    vn = vn.reshape(-1, 3)
    lo, hi = co.min(0), co.max(0)
    c = np.array([(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2] + 0.62 * (hi[2] - lo[2])])
    rad = co - c
    rad /= np.maximum(np.linalg.norm(rad, axis=1, keepdims=True), 1e-9)
    flip = np.sum(vn * rad, 1) < 0                       # a strip facing in: leans from its outward side
    vn = np.where(flip[:, None], -vn, vn)
    nn = (1 - t) * vn + t * rad
    nn /= np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-9)
    me.normals_split_custom_set_from_vertices([tuple(v) for v in nn])


# curly volumes that read as a box with a grid on it: (superellipse exponent of the outline, outline lumpiness,
# share of the curl cards' root length kept, their lean off the scalp normal in degrees)
HAIR_ROUND = {"afro01": (2.2, 0.05, 0.5, (10.0, 35.0))}


def round_hair(hair, co, body_tree, c, power, rough, card_len, lean):
    """afro01 after slim_hair: the slimmed volume kept its flat top and square shoulders (it had only been lowered
    along the scalp normal), and its ~340 curl cards stood upright on it in rows, short fences that read as a grid
    of lines from the front and from above. Here the volume is pulled radially (from the head centre c) inside a
    soft superellipsoid fitted to its own extent (a dome, the top corners rounded off, a slow lumpy outline), and
    every curl card (a one-quad island, root on its lowest UV row) is shortened along its root, turned about the
    scalp normal at random and leant over it, its two tips jittered, so it shows its curls rather than its edge.
    Cards that end up wholly inside the outer shell are culled. -> vertex mask of the culled cards."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    me = hair.data
    n = len(co)
    polys = [tuple(pp.vertices) for pp in me.polygons]
    uvd = me.uv_layers[0].data if me.uv_layers else None
    rng = np.random.default_rng(int(abs(float(co.sum())) * 1e4) % (2 ** 32))
    # islands: one-quad cards and the shells
    par = np.arange(n)

    def find(x):
        while par[x] != x:
            par[x] = par[par[x]]
            x = par[x]
        return x
    for vs in polys:
        r0 = find(vs[0])
        for v in vs[1:]:
            par[find(v)] = r0
    roots = np.array([find(i) for i in range(n)])
    face_root = np.array([roots[vs[0]] for vs in polys])
    _, inv, cnt = np.unique(face_root, return_inverse=True, return_counts=True)
    card_faces = [i for i in range(len(polys)) if cnt[inv[i]] == 1 and len(polys[i]) == 4]
    in_card = np.zeros(n, bool)
    for i in card_faces:
        in_card[list(polys[i])] = True

    # 1. the outline: a superellipsoid round the shell (front/back and up/down half-axes apart, sides symmetric)
    d = co - c
    sh = d[~in_card] if (~in_card).any() else d
    ax = max(float(np.percentile(np.abs(sh[:, 0]), 99.5)), 0.05)
    ayf = max(float(np.percentile(-sh[:, 1], 99.5)), 0.05)
    ayb = max(float(np.percentile(sh[:, 1], 99.5)), 0.05)
    azu = max(float(np.percentile(sh[:, 2], 99.5)), 0.05)

    def metric(dd):
        ay = np.where(dd[:, 1] < 0, ayf, ayb)
        zz = np.where(dd[:, 2] > 0, dd[:, 2] / azu, 0.0)
        return (np.abs(dd[:, 0] / ax) ** power + np.abs(dd[:, 1] / ay) ** power + np.abs(zz) ** power) ** (1 / power)
    u = d / (np.linalg.norm(d, axis=1, keepdims=True) + 1e-9)
    lump = (np.sin(5.0 * u[:, 0] + 1.3) * np.sin(4.0 * u[:, 1] + 0.4) * np.sin(6.0 * u[:, 2] + 2.1)
            + 0.6 * np.sin(9.0 * u[:, 0] - 7.0 * u[:, 2] + 0.7) * np.sin(8.0 * u[:, 1] + 1.9))
    m = metric(d) / (1.0 + rough * lump / 1.6)
    w = 0.12                                              # soft knee: inside 1 - w nothing moves
    f = np.where(m < 1 - w, m, (1 - w) + w * (1 - np.exp(-(m - (1 - w)) / w)))
    s = f / np.maximum(m, 1e-9)
    new = c + d * s[:, None]
    # never into the scalp: at least 3 mm off it (cards' roots may sit 1.5 mm in the volume)
    for i in range(n):
        loc, nrm, _, _ = body_tree.find_nearest(Vector(new[i]), 0.1)
        if loc is None:
            continue
        loc, nrm = np.array(loc), np.array(nrm)
        h = float(np.dot(new[i] - loc, nrm))
        if h < 0.003 and float(np.dot(co[i] - loc, nrm)) > h:
            new[i] = new[i] + nrm * (min(0.003, float(np.dot(co[i] - loc, nrm))) - h)
    co[:] = new

    # 2. the curl cards
    culled = np.zeros(n, bool)
    if not card_faces or uvd is None:
        return culled
    shell_polys = [polys[i] for i in range(len(polys)) if not in_card[polys[i][0]]]
    shell_r = np.linalg.norm(co[~in_card] - c, axis=1) if (~in_card).any() else None
    tree = BVHTree.FromPolygons(co.tolist(), shell_polys) if shell_polys else None
    lo, hi = math.radians(lean[0]), math.radians(lean[1])
    loops = {}
    for i, pp in enumerate(me.polygons):
        if cnt[inv[i]] == 1:
            loops[i] = [uvd[li].uv[1] for li in pp.loop_indices]
    for i in card_faces:
        vs = np.array(polys[i])
        v_uv = np.array(loops[i])
        order = np.argsort(v_uv, kind="stable")
        r_a, r_b = vs[order[0]], vs[order[1]]                 # root (lowest v: the dense band)
        # tips: the vertex across the long edge from each root vertex
        others = [v for v in vs if v not in (r_a, r_b)]
        t_a = min(others, key=lambda v: np.linalg.norm(co[v] - co[r_a]))
        t_b = others[1] if others[0] == t_a else others[0]
        rm = 0.5 * (co[r_a] + co[r_b])
        nrm = _unit3(rm - c)
        tip = 0.5 * ((co[t_a] - co[r_a]) + (co[t_b] - co[r_b]))
        hgt = max(float(np.linalg.norm(tip)), 0.004)
        along = co[r_b] - co[r_a]
        half = 0.5 * float(np.linalg.norm(along)) * card_len
        # turn about the normal: a random heading for the root line in the tangent plane
        t1 = _unit3(along - nrm * np.dot(along, nrm))
        t2 = np.cross(nrm, t1)
        ang = rng.uniform(-1.0, 1.0) * 1.1
        e = t1 * math.cos(ang) + t2 * math.sin(ang)
        side = np.cross(nrm, e)                               # the card leans this way (its face then looks out)
        if rng.random() < 0.5:
            side = -side
        tl = rng.uniform(lo, hi)
        tdir = nrm * math.cos(tl) + side * math.sin(tl)
        rm2 = rm + nrm * 0.001                                # roots on the volume
        co[r_a] = rm2 - e * half
        co[r_b] = rm2 + e * half
        for rv, tv, sgn in ((r_a, t_a, -1), (r_b, t_b, 1)):
            j = rng.normal(0, 0.25, 3)
            tdj = _unit3(tdir + j * 0.6)
            co[tv] = co[rv] + e * sgn * half * rng.uniform(-0.15, 0.25) + tdj * hgt * rng.uniform(1.0, 1.5)
        # culled when the whole card is inside the outer shell (rays from the centre)
        if tree is not None:
            inside = True
            for v in (r_a, r_b, t_a, t_b):
                dv = co[v] - c
                rv = float(np.linalg.norm(dv))
                hit = tree.ray_cast(Vector(c), Vector(dv / max(rv, 1e-9)), 0.5)
                # the farthest shell surface along the ray: cast again from just past the first hit
                far, k = None, 0
                while hit[0] is not None and k < 8:
                    k += 1
                    far = hit[3] if far is None else far + hit[3]
                    start = c + dv / max(rv, 1e-9) * (far + 1e-4)
                    far += 1e-4
                    hit = tree.ray_cast(Vector(start), Vector(dv / max(rv, 1e-9)), 0.5)
                if far is None or rv > far - 0.004:
                    inside = False
                    break
            if inside:
                culled[list(vs)] = True
    return culled


def press_under_hat(parts, co, head_c=None):
    """Hair vertices outside the hat (rays from the head centre) go 4 mm inside it; under the rim the hair may stand
    out a little more the further below it is (it comes out from under the hat). -> mask of vertices deep under the
    crown (their faces can go), or None without a hat."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    hat = next((p for p, k in parts if k == "accessory" and p.get("kind") in HAT_KINDS and "head_c" in p.keys()), None)
    if hat is None and head_c is not None:
        # NEXT's fishing hat (an MPFB garment): rays from the head centre the eyes give
        hat = next((p for p, k in parts if k == "clothes" and p.get("kind") == "fishing_hat"), None)
    if hat is None:
        return None
    nh = len(hat.data.vertices)
    hc = np.empty(nh * 3)
    hat.data.vertices.foreach_get("co", hc)
    hc = world(hat, hc.reshape(-1, 3))
    tree = BVHTree.FromPolygons(hc.tolist(), [tuple(pp.vertices) for pp in hat.data.polygons])
    c = np.array(hat["head_c"] if "head_c" in hat.keys() else head_c, dtype=np.float64)
    deep = np.zeros(len(co), bool)
    up = np.array([0.0, 0.0, 1.0])
    for i in range(len(co)):
        d = co[i] - c
        r = float(np.linalg.norm(d))
        if r < 1e-6:
            continue
        u = d / r
        lim = None
        for k, ang in enumerate((0.0, 0.10, 0.20, 0.32, 0.45)):
            v = u if ang == 0 else u * math.cos(ang) + _unit3(up - u * np.dot(up, u)) * math.sin(ang)
            hit = tree.ray_cast(Vector(c), Vector(v), 0.5)
            if hit[0] is not None:
                lim = hit[3] - 0.004 + 0.035 * ang          # below the rim: hair may stand out a little
                if k == 0:
                    # deep under the crown: the ray 0.25 rad lower hits the hat too
                    v2 = u * math.cos(0.25) - _unit3(up - u * np.dot(up, u)) * math.sin(0.25)
                    deep[i] = tree.ray_cast(Vector(c), Vector(v2), 0.5)[0] is not None and r <= hit[3] + 0.03
                break
        if lim is not None and r > lim:
            co[i] = c + u * max(lim, 0.02)
    return deep


def _unit3(v):
    nv = float(np.linalg.norm(v))
    return v / nv if nv > 1e-9 else np.array([0.0, 0.0, 1.0])


# ---------------------------------------------------------------------------------------------- garment cuts

_REST_Y = {}


def garment_rest_y(name):
    """Rest height (y up, the asset's .obj units) of every vertex of a garment's .obj, in the order MPFB loads them."""
    if name not in _REST_Y:
        mhclo = P().find_mhclo(name, "clothes")
        objf = None
        for line in open(mhclo, encoding="utf-8", errors="replace"):
            if line.startswith("obj_file"):
                objf = os.path.join(os.path.dirname(mhclo), line.split(None, 1)[1].strip())
                break
        ys = []
        if objf and os.path.isfile(objf):
            for line in open(objf, encoding="utf-8", errors="replace"):
                if line.startswith("v "):
                    ys.append(float(line.split()[2]))
        _REST_Y[name] = np.array(ys)
    return _REST_Y[name]


def wrist_masks(bm, rings=3):
    """NEXT: the garments' delete groups (MPFB's MASK modifiers) end in a zigzag at the forearm, and the torn skin edge
    showed inside the cuffs (side view, from below; kids' jackets most). On the forearms and hands the hidden body
    is kept `rings` edge rings further in under the sleeve, out of sight."""
    masks = [m for m in bm.modifiers if m.type == "MASK" and m.vertex_group and bm.vertex_groups.get(m.vertex_group)]
    if not masks:
        return
    me = bm.data
    n = len(me.vertices)
    gidx = {g.name: g.index for g in bm.vertex_groups}
    arm_g = {gidx[k] for k in ("lowerarm_l", "lowerarm_r", "hand_l", "hand_r", "lowerarm_twist_01_l",
                               "lowerarm_twist_01_r") if k in gidx}
    if not arm_g:
        return
    region = np.zeros(n, bool)
    member = {m.vertex_group: np.zeros(n, bool) for m in masks}
    mi = {gidx[k]: k for k in member}
    for v in me.vertices:
        for g in v.groups:
            if g.group in arm_g and g.weight > 0.3:
                region[v.index] = True
            if g.group in mi and g.weight > 0.5:
                member[mi[g.group]][v.index] = True
    hidden = np.zeros(n, bool)
    for m in masks:
        mem = member[m.vertex_group]
        hidden |= mem if m.invert_vertex_group else ~mem
    ev = np.empty(len(me.edges) * 2, dtype=np.int64)
    me.edges.foreach_get("vertices", ev)
    ev = ev.reshape(-1, 2)
    keep = np.zeros(n, bool)
    for _ in range(rings):
        vis = ~hidden | keep
        grow = np.zeros(n, bool)
        grow[ev[vis[ev[:, 0]], 1]] = True
        grow[ev[vis[ev[:, 1]], 0]] = True
        keep |= grow & hidden & region
    idx = np.nonzero(keep)[0].tolist()
    if not idx:
        return
    for m in masks:
        vg = bm.vertex_groups[m.vertex_group]
        if m.invert_vertex_group:
            vg.remove(idx)
        else:
            vg.add(idx, 1.0, "REPLACE")


def delete_members(bm):
    """Body vertices in the delete groups that the MASK modifiers hide: {group name: set of vertex indices}."""
    names = {m.vertex_group for m in bm.modifiers if m.type == "MASK" and m.vertex_group}
    names |= {g.name for g in bm.vertex_groups if g.name.lower().startswith("delete")}
    out = {}
    for n in names:
        vg = bm.vertex_groups.get(n)
        if vg is None:
            continue
        gi = vg.index
        out[n] = {v.index for v in bm.data.vertices if any(g.group == gi and g.weight > 0.5 for g in v.groups)}
    return out


def cut_garment(obj, bm, name, cut, before):
    """A shorter or beltless cut of a MakeHuman garment (wardrobe.CUTS): its faces under the hem's rest height go, and
    the loose belt pieces unless the cut keeps them. The body under what went comes back: the garment's delete group
    hid the legs under the whole coat. obj["res_face_keep"] lists the faces kept (the wardrobe scan's slots are per
    face of the whole garment)."""
    import bmesh
    spec = W.CUTS.get(name, {}).get(cut)
    if not spec:
        return
    me = obj.data
    ry = garment_rest_y(name)
    if len(ry) != len(me.vertices):
        print("build: %s: %d vertices, its .obj %d: not cut" % (name, len(me.vertices), len(ry)))
        return
    nf = len(me.polygons)
    drop = np.zeros(nf, bool)
    if spec.get("hem") is not None:
        for p in me.polygons:
            if float(np.mean(ry[list(p.vertices)])) < spec["hem"]:
                drop[p.index] = True
    if not spec.get("belt", True):
        # connected parts: the biggest is the garment, the others (belt, strap, buckle) go
        par = list(range(len(me.vertices)))

        def find(a):
            while par[a] != a:
                par[a] = par[par[a]]
                a = par[a]
            return a
        for e in me.edges:
            a, b = find(e.vertices[0]), find(e.vertices[1])
            if a != b:
                par[a] = b
        comp = np.array([find(p.vertices[0]) for p in me.polygons])
        ids, counts = np.unique(comp, return_counts=True)
        main = ids[np.argmax(counts)]
        drop |= comp != main
    keep = np.nonzero(~drop)[0]
    if drop.any():
        b = bmesh.new()
        b.from_mesh(me)
        b.faces.ensure_lookup_table()
        bmesh.ops.delete(b, geom=[b.faces[i] for i in np.nonzero(drop)[0]], context="FACES")
        loose = [v for v in b.verts if not v.link_faces]
        if loose:
            bmesh.ops.delete(b, geom=loose, context="VERTS")
        b.to_mesh(me)
        b.free()
        me.update()
    obj["res_face_keep"] = [int(i) for i in keep]
    obj["res_cut"] = cut
    # the body under the part that went: out of the delete group again (just under the hem it stays hidden)
    if spec.get("hem") is None or before is None:
        return
    after = delete_members(bm)
    co = world(obj, mixed_coords(obj))
    if not len(co):
        return
    hem_z = float(co[:, 2].min())
    bco = world(bm, mixed_coords(bm))
    freed = 0
    for gname, members in after.items():
        new = members - before.get(gname, set())
        back = [i for i in new if bco[i, 2] < hem_z + 0.03]
        if back:
            bm.vertex_groups[gname].remove(back)
            freed += len(back)
    if os.environ.get("RES_DEBUG"):
        print("cut %s %s: %d of %d faces kept, hem at %.2f m, %d body vertices back" % (
            name, cut, len(keep), nf, hem_z, freed))


# ---------------------------------------------------------------------------------------------- accessories

def add_accessories(look, bm, arm):
    """[(object, part kind)] for the look's accessories: accessories.py builds them fitted over the clothes (one
    fit of the body for all); the MakeHuman glasses (glasses:punkduck) are an MPFB asset."""
    acc = [a for a in look.get("accessories", []) if a != "mindfront_fishing_hat_01"]
    out = []
    if NEXT and "mindfront_fishing_hat_01" in look.get("accessories", []):
        # NEXT: the fishing hat is an MPFB asset (a garment with its own Cloth tile), not one of accessories.py's
        # kinds: it was left out, and its 4 wearers went bare-headed. Tinted with the look's accessory tint
        hat = add(bm, "mindfront_fishing_hat_01", "clothes", "Clothes")
        hat["kind"] = "fishing_hat"
        out.append((hat, "clothes"))
    if "glasses:punkduck" in acc:
        acc.remove("glasses:punkduck")
        out.append((add(bm, "punkduck_glasses", "clothes", "Clothes"), "clothes"))
    if not acc:
        return out
    try:
        import accessories as A
    except Exception as e:                                  # noqa: BLE001
        print("build: no accessories.py (%s)" % e)
        return out
    if hasattr(A, "_img_cache"):
        A._img_cache.clear()                               # its images went with the last person's scene
    hair_vol = W.HAIR.get(look.get("hair") or "", {}).get("volume", 0.0)
    ctx = dict(basemesh=bm, armature=arm, hair_volume=hair_vol, sex=look["sex"], age=look["age"])
    # the accessories' seed: the look's hash without the resting expression (as it was before looks had one), so a
    # change of expression doesn't recolour glasses or reshape hats
    seed = int(hashlib.sha1(json.dumps({k: v for k, v in look.items() if k not in ("genes", "hash", "expression")},
                                       sort_keys=True).encode()).hexdigest()[:6], 16)
    kinds, params = [], {}
    hands = ["r", "l"]                                     # a cane and a bag: one in each hand
    for a in acc:
        kind, _, style = a.partition(":")
        if kind not in getattr(A, "KINDS", []):
            print("build: unknown accessory %s" % a)
            continue
        p = {"seed": seed}
        if style:
            p["style"] = style
        t = look.get("accessory_tints", {}).get(a)
        if t:
            p["tint"] = tuple(t)
        if kind in ("cane", "string_bag", "shopping_bag"):
            if not hands:
                continue                                   # two hands full already
            p["hand"] = hands.pop(0)
        kinds.append(kind)
        params[kind] = p
    try:
        objs = A.add_many(kinds, ctx, params)
    except ImportError:
        # the environment, not this person (the Mac's Blender has no Pillow): every model would lose its hats,
        # glasses, bags and beards without a word, so the model fails instead
        raise
    except Exception:                                       # noqa: BLE001
        import traceback
        traceback.print_exc()
        print("build: accessories failed for %s: %s" % (look["key"], kinds))
        return out
    for kind, o in zip(kinds, objs):
        o["res_kind"] = "accessory"
        o["res_name"] = next(a for a in acc if a.partition(":")[0] == kind)
        out.append((o, "accessory"))
    return out


def beard_rgb(look):
    """Facial hair: the hair's colour where it is natural (the brows' where it is dyed, or gone), a touch darker and
    now and then warmer (beards often grow redder than the hair), drawn from the key."""
    nat = look.get("hair") and look.get("hair_color") == look.get("hair_natural")
    rgb = np.array(look["hair_rgb"] if nat else look["brow_rgb"], dtype=np.float64)
    h = int(hashlib.sha256(("beard|" + look["key"]).encode()).hexdigest()[:8], 16)
    dark = 0.84 + 0.14 * ((h & 0xFF) / 255.0)
    rgb = rgb * dark
    if (h >> 8) % 10 < 3 and rgb.max() > 0.12:          # warmer
        rgb = rgb * np.array([1.08, 0.99, 0.90])
    if NEXT:
        # salt and pepper rather than white flecks (round 2: no lighter than 1.25 times the face, was 1.6)
        rgb = light_hair_tint(rgb, look, 0.12, 0.35, 1.25)
    return [float(c) for c in np.clip(rgb, 0, 1)]


def accessory_uvs(obj, look, data):
    if obj.get("res_kind") == "clothes":                   # an MPFB asset among the accessories (glasses)
        return set_uvs(obj, data, "clothes/" + obj["res_name"], uniform(len(obj.data.polygons), (0.5, 0.5, 0.5), 0.0))
    nf = len(obj.data.polygons)
    tile = "acc/" + obj["tile"]
    a = obj["res_name"]
    if obj.get("tint_slot") == "facial_hair":
        f = [tuple(beard_rgb(look)) + (1.0,)] * nf
    elif obj.get("tintable"):
        t = look.get("accessory_tints", {}).get(a) or list(obj.get("tint_rgb", (0.5, 0.5, 0.5)))
        f = [lin(t) + (1.0,)] * nf
    else:
        f = uniform(nf, (0.5, 0.5, 0.5), 0.0)
    return set_uvs(obj, data, tile, f)


# ------------------------------------------------------------------------------------------------ join

def triangulate(obj):
    import bmesh
    b = bmesh.new()
    b.from_mesh(obj.data)
    bmesh.ops.triangulate(b, faces=[f for f in b.faces if len(f.verts) > 3], quad_method="BEAUTY", ngon_method="BEAUTY")
    b.to_mesh(obj.data)
    b.free()


def uv0_into_tiles(obj, data):
    """A UV0 point outside every tile of its section (1 in ~1000 people after the cuts and the decimation, a few mm
    past a tile's edge) goes to the nearest point of the nearest tile: the import shows a neighbour's texels there and
    check_export.py fails the model. -> points moved"""
    me = obj.data
    uvl = me.uv_layers["UVMap"]
    n = len(me.loops)
    uv = np.empty(n * 2)
    uvl.data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2)
    mi = np.empty(len(me.polygons), int)
    me.polygons.foreach_get("material_index", mi)
    loop_face = np.empty(n, int)
    me.polygons.foreach_get("loop_start", np.empty(len(me.polygons), int))
    for poly in me.polygons:
        loop_face[poly.loop_start:poly.loop_start + poly.loop_total] = poly.index
    lmat = mi[loop_face]
    moved = 0
    for k, m in enumerate(me.materials):
        sec = m.name.split(".")[0]
        rects = np.array([r for s, r in data.tile.values() if s == sec], float)
        if not len(rects):
            continue
        sel = np.nonzero(lmat == k)[0]
        u = uv[sel]
        inside = ((u[:, :1] >= rects[:, 0]) & (u[:, :1] <= rects[:, 2]) &
                  (u[:, 1:] >= rects[:, 1]) & (u[:, 1:] <= rects[:, 3])).any(1)
        for i in np.nonzero(~inside)[0]:
            cu = np.clip(u[i, 0], rects[:, 0], rects[:, 2])
            cv = np.clip(u[i, 1], rects[:, 1], rects[:, 3])
            j = int(np.argmin((cu - u[i, 0]) ** 2 + (cv - u[i, 1]) ** 2))
            uv[sel[i]] = (cu[j], cv[j])
            moved += 1
    if moved:
        uvl.data.foreach_set("uv", uv.reshape(-1))
    return moved


def drop_flat_faces(obj, eps=1e-9):
    """Triangles of no area go (an accessory pressed flat onto itself: backpacks, bag straps). Nobody sees them, but
    importers warn about them and check_export.py fails on them. Only polygons holding one are cut into triangles, so
    a quad with a collapsed edge keeps its other half. -> triangles removed"""
    import bmesh
    me = obj.data
    me.calc_loop_triangles()
    flat = sorted({t.polygon_index for t in me.loop_triangles if t.area < eps})
    if not flat:
        return 0
    b = bmesh.new()
    b.from_mesh(me)
    b.faces.ensure_lookup_table()
    bmesh.ops.triangulate(b, faces=[b.faces[i] for i in flat])
    gone = [f for f in b.faces if len(f.verts) == 3 and f.calc_area() < eps]
    bmesh.ops.delete(b, geom=gone, context="FACES")
    b.to_mesh(me)
    b.free()
    if os.environ.get("RES_DEBUG"):
        print("flat faces: %d triangles of no area go" % len(gone))
    return len(gone)


def join(objs, active):
    for o in objs:
        o.hide_set(False) if hasattr(o, "hide_set") else None
    with ctx_override(active, objs):
        bpy.ops.object.join()
    return active


def clean_groups(mesh, arm):
    bones = {b.name for b in arm.data.bones}
    for vg in list(mesh.vertex_groups):
        if vg.name not in bones:
            mesh.vertex_groups.remove(vg)
    for a in list(mesh.data.attributes):
        if a.name == "oidx":
            mesh.data.attributes.remove(a)
    # one armature modifier (compare by name: bpy hands out a new wrapper on every access)
    keep = next((m.name for m in mesh.modifiers if m.type == "ARMATURE"), None)
    for name in [m.name for m in mesh.modifiers if m.name != keep]:
        mesh.modifiers.remove(mesh.modifiers[name])
    if keep is None:
        mod = mesh.modifiers.new("Armature", "ARMATURE")
        keep = mod.name
    mesh.modifiers[keep].object = arm
    if len(mesh.vertex_groups) < 50:
        raise RuntimeError("%s has only %d bone groups left" % (mesh.name, len(mesh.vertex_groups)))


def export(arm, mesh, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    sel = [arm, mesh]
    for o in bpy.data.objects:
        o.select_set(o in sel)
    bpy.context.view_layer.objects.active = arm
    kw = dict(filepath=path, use_selection=True, export_format="GLB", export_skins=True, export_morph=True,
              export_morph_normal=False, export_animations=False, export_def_bones=False, export_yup=True,
              export_apply=False, export_texcoords=True, export_normals=True, export_tangents=False,
              export_materials="EXPORT", export_image_format="NONE", export_vertex_color="NONE")
    try:
        bpy.ops.export_scene.gltf(**kw, export_try_sparse_sk=True)
    except TypeError:
        bpy.ops.export_scene.gltf(**kw)


# ------------------------------------------------------------------------------------------------- main

def enable_mpfb(shard):
    if shard:
        time.sleep(3.0 * shard)        # MPFB writes its settings on enable: don't let processes collide
    try:
        bpy.ops.preferences.addon_enable(module="bl_ext.user_default.mpfb")
    except Exception as e:                                  # noqa: BLE001
        print("build: enabling MPFB:", e)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("--looks", default=LOOKS)
    ap.add_argument("--atlases", default=ATLASES)
    ap.add_argument("--out", default=EXPORT)
    ap.add_argument("--only", default="")
    ap.add_argument("--limit", type=int, default=0)
    ap.add_argument("--shard", default="0/1")
    ap.add_argument("--force", action="store_true")
    ap.add_argument("--next", action="store_true", help="the next build (8, the close-up pass): RES_NEXT=1 does the same")
    a = ap.parse_args(argv)
    shard, nshards = (int(x) for x in a.shard.split("/"))
    # the accessories' tiles (atlases.py writes them): stop here, once, rather than fail every model that wears one
    import accessories as A
    A.require_tiles()
    with open(a.looks, encoding="utf-8") as f:
        looks = json.load(f)["looks"]
    keys = sorted(looks)
    if a.only:
        want = set(a.only.split(","))
        keys = [k for k in keys if k in want or looks[k]["model"] in want]
    keys = [k for i, k in enumerate(keys) if i % nshards == shard]
    if a.limit:
        keys = keys[:a.limit]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    enable_mpfb(shard)
    data = Data(a.atlases)
    mats = section_materials()
    os.makedirs(a.out, exist_ok=True)
    built = skipped = failed = 0
    t0 = time.time()
    for k in keys:
        lk = looks[k]
        side = os.path.join(a.out, lk["model"] + ".json")
        if not a.force and os.path.isfile(side) and os.path.isfile(os.path.join(a.out, lk["model"] + ".glb")):
            try:
                with open(side, encoding="utf-8") as f:
                    old = json.load(f)
                if old.get("hash") == lk["hash"] and old.get("build") == BUILD_VERSION and \
                        old.get("atlas") == data.layout_id:
                    skipped += 1
                    continue
            except Exception:                               # noqa: BLE001
                pass
        try:
            st = build_one(lk, data, mats, a.out)
            built += 1
            print("built %-40s %6d tris %s %.1fs" % (st["model"], st["tris"], st["sections"], st["seconds"]), flush=True)
        except Exception:                                   # noqa: BLE001
            import traceback
            traceback.print_exc()
            failed += 1
            print("FAILED", k, flush=True)
    print("build_residents shard %d/%d: %d built, %d up to date, %d failed in %.0f s" %
          (shard, nshards, built, skipped, failed, time.time() - t0))
    import shutil
    shutil.rmtree(os.path.join(HERE, "cache", "rig_%d" % os.getpid()), ignore_errors=True)


if __name__ == "__main__":
    main()
