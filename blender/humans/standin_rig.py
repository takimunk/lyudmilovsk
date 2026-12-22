"""A stand-in for the clips' body (Guy_a) where its glb isn't there (the cloud: blender/characters/*/export is local
only): SK_Human_Skeleton's 56 bone names and hierarchy, a T-pose, an adult man's proportions (1.78 m, the hips 0.885 m,
the pelvis bone 0.94 m like Guy_a's 93.7 cm), and a clay body of capsules, each part bound rigidly to its bone, so a
hand-made clip (sail_clips.py, poser.py) can be posed, looked at and checked for limbs through things before it is
baked on the real body on the Mac.

Finger bones are rolled so a turn about their local +X curls them toward the palm (poser.Poser.curl), like the cast's.
Blender character space: faces -Y, its left is +X, up +Z; metres.

    import standin_rig; arm = standin_rig.build()      (in an empty scene)
    arm = standin_rig.build(kind="heavy")                  # adult (default) | child | slim | heavy | old

Body kinds, to play a shared clip on the bodies the game plays it on (a clip is posed ONCE on the adult and played on
the others: that's where hands sink into a heavy belly or float off a slim one): the same 56 bones, names, rolls and
bone DIRECTIONS (only lengths, the hips' and shoulders' spread and the clay change), so a pose's local rotations mean
the same turn on every kind, as in UE where the shared skeleton plays the clips with root = Animation, pelvis =
AnimationScaled, every other bone = Skeleton (unreal/scripts/life_retarget.py). Playing a clip on a kind, scale its
pelvis translation by pelvis_scale(kind) (audit_clips.py --body does): AnimationScaled.
    child  ~0.62 of the adult (1.1 m), a child's proportions: shorter legs, a bigger head, slight limbs
    slim   thinner capsules everywhere, the hips and shoulders a little narrower
    heavy  torso/belly/thigh/upper-arm capsules ~1.5-1.8x wider, the belly forward, wider hips
    old    a little shorter, a rounder upper back, a thicker waist, a lower chest
"""

import bpy
import bmesh
from mathutils import Matrix, Vector

# joint positions (left side; the right is mirrored), metres
J = {
    "root": (0.0, 0.0, 0.0),
    "pelvis": (0.0, 0.0, 0.94),
    "spine_01": (0.0, 0.0, 0.99),
    "spine_02": (0.0, 0.005, 1.10),
    "spine_03": (0.0, 0.01, 1.24),
    "neck_01": (0.0, 0.015, 1.45),
    "head": (0.0, 0.0, 1.55),
    "head_end": (0.0, 0.0, 1.76),
    "jaw": (0.0, -0.03, 1.56),
    "eye_l": (0.032, -0.085, 1.635),
    "clavicle_l": (0.03, -0.0, 1.40),
    "upperarm_l": (0.175, 0.01, 1.42),
    "lowerarm_l": (0.46, 0.01, 1.42),
    "hand_l": (0.715, 0.01, 1.42),
    "thigh_l": (0.09, 0.0, 0.885),
    "calf_l": (0.095, -0.005, 0.48),
    "foot_l": (0.10, 0.03, 0.08),
    "ball_l": (0.105, -0.11, 0.022),
    "ball_end_l": (0.105, -0.17, 0.02),
}
# fingers: base offset from the wrist (x out along the hand, y toward the back (+Y), z up) and segment lengths
FING = {
    "index": ((0.092, -0.026, 0.0), (0.042, 0.026, 0.021)),
    "middle": ((0.095, -0.006, 0.002), (0.046, 0.029, 0.023)),
    "ring": ((0.091, 0.013, 0.0), (0.043, 0.027, 0.021)),
    "pinky": ((0.084, 0.03, -0.004), (0.034, 0.021, 0.018)),
}
THUMB = ((0.025, -0.03, -0.012), (0.038, 0.032, 0.026))
THUMB_DIR = Vector((0.55, -0.75, -0.3)).normalized()


def _mirror(v):
    return Vector((-v[0], v[1], v[2]))


# per kind: s = overall scale; seg = segment length factors (on top of s); hip/sh = the hips' and shoulders' spread;
# w = capsule radius factors (on top of s); thigh_flat = the thigh's front-back over its width (a heavy thigh is
# wider than it is deep: ~+3 cm seated thigh height for 1.5x the width, as measured on obese sitters); torso = per blob (size x, size y, shift y) factors; belly = an extra blob
KINDS = {
    "adult": {},
    "child": {"s": 0.62, "seg": {"leg": 0.86, "foot": 0.95, "spine": 1.08, "neck": 0.9, "head": 1.42, "arm": 0.94,
                                 "hand": 0.95},
              "w": {"thigh": 0.95, "calf": 0.95, "upperarm": 0.95, "forearm": 0.95, "neck": 1.05, "head": 1.42,
                    "hand": 1.0},
              "torso": {"pelvis": (1.0, 1.05, 0.0), "spine_01": (0.98, 1.1, -0.005), "spine_02": (0.95, 1.05, 0.0),
                        "spine_03": (0.92, 1.0, 0.0)}},
    "slim": {"s": 1.01, "hip": 0.93, "sh": 0.96,
             "w": {"thigh": 0.78, "calf": 0.82, "upperarm": 0.78, "forearm": 0.85, "neck": 0.85, "hand": 0.95},
             "torso": {"pelvis": (0.85, 0.8, 0.0), "spine_01": (0.8, 0.72, 0.008), "spine_02": (0.82, 0.78, 0.0),
                       "spine_03": (0.88, 0.82, 0.0)}},
    "heavy": {"s": 1.0, "hip": 1.15, "sh": 1.05,
              "thigh_flat": 0.9,
              "w": {"thigh": 1.5, "calf": 1.35, "upperarm": 1.6, "forearm": 1.3, "neck": 1.35, "hand": 1.15,
                    "head": 1.06},
              "torso": {"pelvis": (1.35, 1.55, -0.02), "spine_01": (1.4, 1.8, -0.055), "spine_02": (1.3, 1.65, -0.045),
                        "spine_03": (1.15, 1.45, -0.02)},
              "belly": ("spine_01", (0.0, -0.075, -0.03), (0.19, 0.15, 0.15))},
    "old": {"s": 0.97, "seg": {"spine": 0.95, "neck": 0.92},
            "w": {"thigh": 0.92, "calf": 0.9, "upperarm": 0.92, "forearm": 0.95},
            "torso": {"pelvis": (1.08, 1.1, 0.0), "spine_01": (1.18, 1.25, -0.015), "spine_02": (1.1, 1.18, 0.0),
                      "spine_03": (1.0, 1.25, 0.03)},
            "hump": ("spine_03", (0.0, 0.055, 0.03), (0.13, 0.09, 0.1))},
}
# each joint's parent joint and the segment factor that scales the offset to it (attach: per-axis, not a bone line)
TREE = {
    "spine_01": ("pelvis", "spine"), "spine_02": ("spine_01", "spine"), "spine_03": ("spine_02", "spine"),
    "neck_01": ("spine_03", "spine"), "head": ("neck_01", "neck"), "head_end": ("head", "head"),
    "jaw": ("head", "head"), "eye_l": ("head", "head"), "clavicle_l": ("spine_03", "attach_sh"),
    "upperarm_l": ("clavicle_l", "sh"), "lowerarm_l": ("upperarm_l", "arm"), "hand_l": ("lowerarm_l", "arm"),
    "thigh_l": ("pelvis", "attach_hip"), "calf_l": ("thigh_l", "leg"), "foot_l": ("calf_l", "leg"),
    "ball_l": ("foot_l", "foot"), "ball_end_l": ("ball_l", "foot"),
}


def _kind(kind):
    if kind not in KINDS:
        raise ValueError("standin_rig: kind %r not in %s" % (kind, sorted(KINDS)))
    k = KINDS[kind]
    seg = dict(k.get("seg", {}))
    return k, k.get("s", 1.0), (lambda r: k.get("s", 1.0) * seg.get(r, 1.0))


def joints(kind="adult"):
    """The kind's joint positions (left side), the feet on the floor as the adult's."""
    if kind == "adult":
        return {n: Vector(v) for n, v in J.items()}
    k, s, sc = _kind(kind)
    out = {"root": Vector(J["root"]), "pelvis": Vector((0.0, 0.0, 0.0))}
    for n in TREE:                                     # parents come first in TREE's order
        par, r = TREE[n]
        d = Vector(J[n]) - Vector(J[par])
        if r == "attach_hip":
            d = Vector((d.x * k.get("hip", 1.0) * s, d.y * sc("leg"), d.z * sc("spine")))
        elif r == "attach_sh":
            d = Vector((d.x * k.get("sh", 1.0) * s, d.y * sc("spine"), d.z * sc("spine")))
        elif r == "sh":
            d = d * sc("arm") * k.get("sh", 1.0)
        else:
            d = d * sc(r)
        out[n] = out[par] + d
    lift = J["ball_l"][2] * sc("foot") - out["ball_l"].z
    for n in out:
        if n != "root":
            out[n] = out[n] + Vector((0.0, 0.0, lift))
    return out


def pelvis_scale(kind="adult"):
    """The kind's pelvis height over the adult's: UE's AnimationScaled factor for the pelvis' translation."""
    return joints(kind)["pelvis"].z / J["pelvis"][2]


def build(kind="adult"):
    arm_data = bpy.data.armatures.new("SK_Standin")
    arm = bpy.data.objects.new("Standin", arm_data)
    bpy.context.scene.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    eb = arm_data.edit_bones
    J = joints(kind)
    k, s, sc = _kind(kind)
    hs = sc("hand")

    def bone(name, head, tail, parent=None, roll_z=None):
        b = eb.new(name)
        b.head, b.tail = Vector(head), Vector(tail)
        if roll_z is not None:
            b.align_roll(Vector(roll_z))
        if parent:
            b.parent = eb[parent]
            b.use_connect = False
        return b

    up = Vector((0, 0, 0.08))
    bone("root", J["root"], Vector(J["root"]) + Vector((0, 0.1, 0)))
    bone("pelvis", J["pelvis"], J["spine_01"], "root", roll_z=(0, -1, 0))
    bone("spine_01", J["spine_01"], J["spine_02"], "pelvis", roll_z=(0, -1, 0))
    bone("spine_02", J["spine_02"], J["spine_03"], "spine_01", roll_z=(0, -1, 0))
    bone("spine_03", J["spine_03"], J["neck_01"], "spine_02", roll_z=(0, -1, 0))
    bone("neck_01", J["neck_01"], J["head"], "spine_03", roll_z=(0, -1, 0))
    bone("head", J["head"], J["head_end"], "neck_01", roll_z=(0, -1, 0))
    bone("jaw", J["jaw"], Vector(J["jaw"]) + Vector((0, -0.08, -0.03)), "head")
    for s, mir in (("l", lambda v: Vector(v)), ("r", _mirror)):
        side = 1.0 if s == "l" else -1.0
        bone("eye_" + s, mir(J["eye_l"]), mir(J["eye_l"]) + Vector((0, -0.02, 0)), "head")
        bone("clavicle_" + s, mir(J["clavicle_l"]), mir(J["upperarm_l"]), "spine_03", roll_z=(0, -1, 0))
        bone("upperarm_" + s, mir(J["upperarm_l"]), mir(J["lowerarm_l"]), "clavicle_" + s, roll_z=(0, -1, 0))
        bone("lowerarm_" + s, mir(J["lowerarm_l"]), mir(J["hand_l"]), "upperarm_" + s, roll_z=(0, -1, 0))
        wrist = mir(J["hand_l"])
        bone("hand_" + s, wrist, wrist + Vector((side * 0.095, -0.006, 0.002)) * hs, "lowerarm_" + s, roll_z=(0, 0, -1))
        for f, (base, segs) in FING.items():
            p = wrist + Vector((side * base[0], base[1], base[2])) * hs
            parent = "hand_" + s
            d = Vector((side, 0.0, 0.0))
            for i, ln in enumerate(segs):
                # local X = d x palm(-Z): a turn about +X curls toward the palm; Z = X x Y
                x = d.cross(Vector((0, 0, -1))).normalized()
                z = x.cross(d)
                nm = "%s_0%d_%s" % (f, i + 1, s)
                bone(nm, p, p + d * ln * hs, parent, roll_z=z)
                parent = nm
                p = p + d * ln * hs
        p = wrist + Vector((side * THUMB[0][0], THUMB[0][1], THUMB[0][2])) * hs
        d = Vector((side * THUMB_DIR.x, THUMB_DIR.y, THUMB_DIR.z))
        bend = Vector((side * 0.15, 0.55, -0.8)).normalized()          # toward the palm's middle, under the hand
        parent = "hand_" + s
        for i, ln in enumerate(THUMB[1]):
            x = d.cross(bend).normalized()
            z = x.cross(d)
            nm = "thumb_0%d_%s" % (i + 1, s)
            bone(nm, p, p + d * ln * hs, parent, roll_z=z)
            parent = nm
            p = p + d * ln * hs
        bone("thigh_" + s, mir(J["thigh_l"]), mir(J["calf_l"]), "pelvis", roll_z=(0, -1, 0))
        bone("calf_" + s, mir(J["calf_l"]), mir(J["foot_l"]), "thigh_" + s, roll_z=(0, -1, 0))
        bone("foot_" + s, mir(J["foot_l"]), mir(J["ball_l"]), "calf_" + s, roll_z=(0, 0, 1))
        bone("ball_" + s, mir(J["ball_l"]), mir(J["ball_end_l"]), "foot_" + s, roll_z=(0, 0, 1))
    bpy.ops.object.mode_set(mode="OBJECT")
    _body(arm, kind)
    arm["standin_kind"] = kind
    return arm


def _body(arm, kind="adult"):
    """Clay capsules on the bones, one mesh, each part weighted wholly to its bone."""
    bm = bmesh.new()
    dl = bm.verts.layers.deform.verify()
    names = [b.name for b in arm.data.bones]
    heads = {b.name: b.head_local.copy() for b in arm.data.bones}
    tails = {b.name: b.tail_local.copy() for b in arm.data.bones}

    def add(geom_verts, bone):
        gi = names.index(bone)
        for v in geom_verts:
            v[dl][gi] = 1.0

    def capsule(a, b, r0, r1, bone, flat=1.0, seg=12):
        a, b = Vector(a), Vector(b)
        d = b - a
        g = bmesh.ops.create_cone(bm, cap_ends=True, segments=seg, radius1=r0, radius2=r1, depth=max(d.length, 1e-3))
        q = d.to_track_quat("Z", "Y")
        m = Matrix.Translation((a + b) * 0.5) @ q.to_matrix().to_4x4() @ Matrix.Diagonal((1.0, flat, 1.0, 1.0))
        bmesh.ops.transform(bm, matrix=m, verts=g["verts"])
        add(g["verts"], bone)
        for c, r in ((a, r0), (b, r1)):
            s = bmesh.ops.create_uvsphere(bm, u_segments=seg, v_segments=seg // 2, radius=r)
            bmesh.ops.transform(bm, matrix=Matrix.Translation(c) @ q.to_matrix().to_4x4() @ Matrix.Diagonal((1.0, flat, 1.0, 1.0)), verts=s["verts"])
            add(s["verts"], bone)

    def blob(c, size, bone, seg=14):
        s = bmesh.ops.create_uvsphere(bm, u_segments=seg, v_segments=seg // 2, radius=1.0)
        bmesh.ops.transform(bm, matrix=Matrix.Translation(Vector(c)) @ Matrix.Diagonal((size[0], size[1], size[2], 1.0)), verts=s["verts"])
        add(s["verts"], bone)

    k, s, sc = _kind(kind)
    W = k.get("w", {})
    TO = k.get("torso", {})

    def wr(part, r):
        return r * s * W.get(part, 1.0)

    def tblob(bone, c, size):
        """a torso/head blob given in the adult's space: kept at its offset from the bone's joint, scaled."""
        J0 = Vector(J["head" if bone == "head" else bone])
        f = sc("head") if bone == "head" else sc("spine")
        fx, fy, dy = TO.get(bone, (1.0, 1.0, 0.0))
        if bone == "head":
            fx = fy = 1.0
        hx = s * W.get("head", 1.0) if bone == "head" else s
        cc = heads[bone] + (Vector(c) - J0) * f + Vector((0.0, dy * s, 0.0))
        blob(cc, (size[0] * hx * fx, size[1] * hx * fy, size[2] * (hx if bone == "head" else f)), bone)

    tblob("pelvis", (0, 0.01, 0.92), (0.165, 0.11, 0.11))
    tblob("spine_01", (0, 0.0, 1.05), (0.15, 0.10, 0.10))
    tblob("spine_02", (0, 0.0, 1.19), (0.16, 0.105, 0.12))
    tblob("spine_03", (0, 0.01, 1.33), (0.175, 0.11, 0.12))
    for extra in ("belly", "hump"):
        if extra in k:
            bn, off, size = k[extra]
            blob(heads[bn] + Vector(off) * s, Vector(size) * s, bn)
    capsule(heads["neck_01"] + Vector((0, 0, -0.02)) * sc("spine"), heads["head"] + Vector((0, 0.01, 0)) * s,
            wr("neck", 0.055), wr("neck", 0.05), "neck_01")
    tblob("head", (0, -0.005, 1.65), (0.085, 0.105, 0.115))
    tblob("head", (0, -0.105, 1.63), (0.016, 0.03, 0.02))                  # the nose: which way the face looks
    for s_ in "lr":
        sign = 1.0 if s_ == "l" else -1.0
        capsule(heads["clavicle_" + s_] + Vector((0, 0.01, 0)) * s, heads["upperarm_" + s_], wr("upperarm", 0.05), wr("upperarm", 0.055), "clavicle_" + s_)
        capsule(heads["upperarm_" + s_], heads["lowerarm_" + s_], wr("upperarm", 0.055), wr("forearm", 0.042), "upperarm_" + s_)
        capsule(heads["lowerarm_" + s_], heads["hand_" + s_], wr("forearm", 0.04), wr("hand", 0.03), "lowerarm_" + s_, flat=0.85)
        w = heads["hand_" + s_]
        hs = sc("hand")
        hw = s * W.get("hand", 1.0)
        blob(w + Vector((sign * 0.05, -0.004, 0.0)) * hs, (0.05 * hs, 0.042 * hs, 0.016 * hw), "hand_" + s_)
        for f in ("index", "middle", "ring", "pinky", "thumb"):
            for i in (1, 2, 3):
                nm = "%s_0%d_%s" % (f, i, s_)
                r = 0.0095 if f != "pinky" else 0.008
                if f == "thumb":
                    r = 0.011
                r = wr("hand", r)
                capsule(heads[nm], tails[nm], r, r * 0.92, nm, seg=8)
        capsule(heads["thigh_" + s_], heads["calf_" + s_], wr("thigh", 0.08), max(wr("calf", 0.055), wr("thigh", 0.055) * 0.8), "thigh_" + s_,
                flat=k.get("thigh_flat", 1.0))
        capsule(heads["calf_" + s_], heads["foot_" + s_], wr("calf", 0.05), wr("calf", 0.035), "calf_" + s_)
        fs = sc("foot")
        capsule(heads["foot_" + s_] + Vector((0, 0.03, -0.03)) * fs, heads["ball_" + s_], 0.04 * fs, 0.03 * fs, "foot_" + s_, flat=0.7)
        capsule(heads["ball_" + s_], tails["ball_" + s_], 0.03 * fs, 0.025 * fs, "ball_" + s_, flat=0.7)
    me = bpy.data.meshes.new("StandinBody")
    o = bpy.data.objects.new("StandinBody", me)
    for n in names:
        o.vertex_groups.new(name=n)
    bm.to_mesh(me)
    bm.free()
    for p in me.polygons:
        p.use_smooth = True
    bpy.context.scene.collection.objects.link(o)
    o.parent = arm
    o.modifiers.new("Armature", "ARMATURE").object = arm
    return o
