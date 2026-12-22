"""Retargets clips from other humanoid rigs onto SK_Human_Skeleton, in world space, for the generated cast.

    Blender -b -P blender/humans/retarget_clips.py -- [--only Walk,Talk] [--preview]

Reads blender/humans/clips.json (which clip comes from which file and action, how its pelvis is placed) and bakes
every clip on the reference body (`target` there: a cast member's export glb, the body the clips' retarget source
SK_<Name> is made from) into Saved/LifeAnims/life_anims.glb as actions Life_<Clip>, which
unreal/scripts/import_life_anims.py imports as /Game/Characters/Humans/Anims/A_Human_<Clip>.

Why world space: SK_Human_Skeleton's bone frames (rolls) are MakeHuman's, posed rigidly from the donor's A-pose into
each model's T-pose. A clip made on another rig (or on the old A-pose donor) can't be copied as local rotations: the
wrists roll and the legs cross. Here every bone gets the source's rotation *relative to the source's reference pose*
(UAL: its A_TPose action; our old clips: the rig's rest), applied to the target's reference pose:

    Q_target(f) = Q_source(f) * Q_source_ref^-1 * Q_target_ref

where Q_target_ref is the target's rest rotation turned (shortest arc) so each bone points where the source's
reference bone points (T-pose to T-pose that is almost identity; old A-pose clips swing the arms down).
Bone lengths stay the target's; only root and pelvis translate:
    pelvis "scale": the source's pelvis offset from its reference, times hip height ratio (standing, walking)
    calm [action, w]: every bone's rotation only w of the way from that (calmer) clip toward this one
    calm_keep [bones]: these bones keep all of the clip's own motion (Nod: the head nods over the idle's body)
    stance [across, along]: a standing clip's ankles re-planted that far apart (m), the legs by IK, the body raised to
                    keep the legs' stretch (plant_feet: UAL's idles stand in a wide 'ready' lunge)
    pelvis "seat":  the seated pelvis lands on the house's chair point (UE (0, 1, 56.7) cm for a body like Guy_a,
                    seat top 47 cm, docs in life_anims.py); offsets from the source's seated pelvis are scaled.
Clips are in place (root stays at the origin), 30 fps, Blender character space faces -Y.
"""
import json
import math
import os
import sys

import bpy
from mathutils import Matrix, Quaternion, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import clip_fix  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(ROOT, "Saved", "LifeAnims")
FPS = 30
SEAT_PELVIS = Vector((0.0, -0.01, 0.567))      # Blender m, the seated pelvis of the house's chair (Guy_a's size)


def log(m):
    print("RETARGET " + str(m), flush=True)


def resolve(p):
    p = os.path.expanduser(p)
    return p if os.path.isabs(p) else os.path.join(ROOT, p)


def imp(path):
    before_o, before_a = set(bpy.data.objects), set(bpy.data.actions)
    if path.lower().endswith(".fbx"):
        bpy.ops.import_scene.fbx(filepath=path, automatic_bone_orientation=False)
    else:
        bpy.ops.import_scene.gltf(filepath=path, bone_heuristic="BLENDER")
    objs = [o for o in bpy.data.objects if o not in before_o]
    arm = next(o for o in objs if o.type == "ARMATURE")
    acts = {a.name.split("|")[-1]: a for a in bpy.data.actions if a not in before_a}
    for o in objs:
        o.hide_render = o.type != "MESH" or o.parent != arm
    return arm, objs, acts


def strip_object_curves(act):
    """FBX takes key the armature object's own transform (UE's axis conversion) next to the bones: drop those, so the
    reference pose (no action) and the clip share one object transform."""
    bags = []
    try:
        for layer in act.layers:
            for st in layer.strips:
                for slot in act.slots:
                    cb = st.channelbag(slot)
                    if cb:
                        bags.append(cb.fcurves)
    except AttributeError:
        bags.append(act.fcurves)
    n = 0
    for fcs in bags:
        for fc in [f for f in fcs if not f.data_path.startswith("pose.bones")]:
            fcs.remove(fc)
            n += 1
    return n


def set_action(arm, act):
    if not arm.animation_data:
        arm.animation_data_create()
    arm.animation_data.action = act
    if act is not None and hasattr(act, "slots") and len(act.slots):
        arm.animation_data.action_slot = act.slots[0]


def world_mats(arm):
    mw = arm.matrix_world
    return {b.name: mw @ b.matrix for b in arm.pose.bones}


def find_bone(arm, name, names_map):
    n = names_map.get(name, name)
    if n in arm.pose.bones:
        return n
    low = {b.name.lower(): b.name for b in arm.pose.bones}
    return low.get(n.lower())


class Source:
    def __init__(self, spec):
        self.path = resolve(spec["file"])
        self.arm, self.objs, self.acts = imp(self.path)
        for k, a in self.acts.items():                          # our own baked clips are named Life_* too
            a.name = "src_" + k
            if self.path.lower().endswith(".fbx"):
                strip_object_curves(a)
        self.names = spec.get("names", {})
        ref = spec.get("ref", "rest")
        if ref == "rest":
            set_action(self.arm, None)
            for b in self.arm.pose.bones:
                b.matrix_basis = Matrix()
        else:
            set_action(self.arm, self.acts[ref])
            bpy.context.scene.frame_set(int(self.acts[ref].frame_range[0]))
        bpy.context.view_layer.update()
        self.ref = world_mats(self.arm)
        self.dir = bone_dirs(self.ref, self.bone)

        for o in self.objs:                                      # only the target shows in the previews
            o.hide_render = True
        h = self.ref[self.bone("thigh_l")].translation.z
        log("source %s: %d actions, hip height %.3f" % (os.path.basename(self.path), len(self.acts), h))
        self.hip = h

    def bone(self, name):
        return find_bone(self.arm, name, self.names)

    def pose(self, act, frame):
        set_action(self.arm, act)
        bpy.context.scene.frame_set(int(math.floor(frame)), subframe=frame - math.floor(frame))
        bpy.context.view_layer.update()
        return world_mats(self.arm)


# which joint each bone points at: bone frames differ between importers (FBX joints aren't along Y), joints don't
AIM = {"spine_01": "spine_02", "spine_02": "spine_03", "spine_03": "neck_01", "neck_01": "head"}
for _s in "lr":
    AIM.update({"clavicle_" + _s: "upperarm_" + _s, "upperarm_" + _s: "lowerarm_" + _s, "lowerarm_" + _s: "hand_" + _s,
                "hand_" + _s: "middle_01_" + _s, "thigh_" + _s: "calf_" + _s, "calf_" + _s: "foot_" + _s,
                "foot_" + _s: "ball_" + _s})
    for _f in ("thumb", "index", "middle", "ring", "pinky"):
        AIM.update({"%s_01_%s" % (_f, _s): "%s_02_%s" % (_f, _s), "%s_02_%s" % (_f, _s): "%s_03_%s" % (_f, _s)})


def bone_dirs(mats, name_of=lambda n: n):
    """Unit vectors from each bone's joint to the joint it aims at (AIM), in the pose `mats` (world matrices by bone)."""
    out = {}
    for b, c in AIM.items():
        sb, sc = name_of(b), name_of(c)
        if sb in mats and sc in mats:
            d = mats[sc].translation - mats[sb].translation
            if d.length > 1e-5:
                out[sb] = d.normalized()
    return out


def rest_local(arm, name):
    b = arm.data.bones[name]
    return (b.parent.matrix_local.inverted() @ b.matrix_local) if b.parent else b.matrix_local.copy()


def ordered(arm):
    out = []

    def walk(b):
        out.append(b.name)
        for c in b.children:
            walk(c)
    for b in arm.data.bones:
        if b.parent is None:
            walk(b)
    return out


def twist_y(rel):
    """The twist (deg) of a relative rotation about the bone's own axis (Y, along the bone)."""
    return math.degrees(rel.to_swing_twist("Y")[1])


def wrist(pose, b, q, flip, rl, trest):
    """Forearms have no twist bones, so a wrist turned far about the arm wrings the sleeve like a towel:
    - a hand twisted past 120 deg against the forearm was baked upside down (seat_anims' right hand on the mouse):
      turn it, and its fingers, the other way round;
    - half of what twist is left goes to the forearm, spreading the wringing between the elbow and the wrist."""
    lower = "lowerarm_" + b[-1]
    ql = pose[lower].to_quaternion()
    rest_rel = (trest[lower].inverted() @ trest[b]).to_quaternion()
    t = twist_y(rest_rel.inverted() @ (ql.inverted() @ q))
    if abs(t) > 120.0:
        r = q @ Quaternion((0, 1, 0), math.radians(-180.0 if t > 0 else 180.0)) @ q.inverted()
        flip[b[-1]] = r
        q = r @ q
        t = twist_y(rest_rel.inverted() @ (ql.inverted() @ q))
    ql2 = ql @ Quaternion((0, 1, 0), math.radians(0.5 * t))
    pose[lower] = Matrix.Translation(pose[lower].translation) @ ql2.to_matrix().to_4x4()
    return q


def two_bone(pose, upper, lower, end, target, bend=None):
    """Bends upper/lower (armature-space mats in pose) so end's joint lands on target, the knee turning the way it
    already bends (or toward `bend`); end keeps its rotation. Returns {bone: new matrix}."""
    H, K, A = (pose[b].translation for b in (upper, lower, end))
    a, b = (K - H).length, (A - K).length
    to = target - H
    d = max(abs(a - b) + 1e-4, min(to.length, (a + b) * 0.9999))
    u = to.normalized()
    if bend is not None:
        bend = Vector(bend) - u * Vector(bend).dot(u)
    else:
        bend = (K - H) - u * (K - H).dot(u)
        if upper.startswith("thigh") and upper[-1] in KNEE_FWD:
            # a knee never bends backward: the body's forward (the pelvis's rest -Y, turned with it: right for a
            # body lying or leaning too); the bend's way eases onto it as the knee turns sideways or back (a sign
            # test on world Y flipped the knees of raised or lying legs and popped)
            f = pose["pelvis"].to_3x3() @ KNEE_FWD[upper[-1]]
            f = f - u * f.dot(u)
            if f.length > 1e-4:
                f.normalize()
                c = bend.normalized().dot(f) if bend.length > 1e-4 else -1.0
                w = max(0.0, min(1.0, (c + 0.3) / 0.6))
                w = w * w * (3 - 2 * w)                          # bent clearly forward: its own way; sideways or
                bend = f * (1.0 - w) + (bend.normalized() if w > 0.0 else f) * w     # back: eased onto forward
    if bend.length < 1e-4:
        bend = Vector((0.0, -1.0, 0.0)) + u * u.y                   # straight leg: the knee forward (-Y)
    v = bend.normalized()
    ca = (a * a + d * d - b * b) / (2 * a * d)
    k2 = H + u * (a * ca) + v * (a * math.sqrt(max(0.0, 1 - ca * ca)))
    r1 = (K - H).rotation_difference(k2 - H)
    r2 = (r1 @ (A - K)).rotation_difference(H + u * d - k2)
    q_up, q_lo = pose[upper].to_quaternion(), pose[lower].to_quaternion()
    return {upper: Matrix.Translation(H) @ (r1 @ q_up).to_matrix().to_4x4(),
            lower: Matrix.Translation(k2) @ (r2 @ r1 @ q_lo).to_matrix().to_4x4(),
            end: Matrix.Translation(H + u * d) @ pose[end].to_quaternion().to_matrix().to_4x4()}


def foot_contact(pose, trest, s):
    """How far (m) the foot's lowest point (the heel under the ankle, or the ball) is over the floor, against the rest
    pose's (negative: under it)."""
    return min(pose["foot_" + s].translation.z - trest["foot_" + s].translation.z,
               pose["ball_" + s].translation.z - trest["ball_" + s].translation.z)


def knee_reach(pose, s, knee_min):
    """Hip-to-ankle distance of leg s with the knee bent knee_min deg (0: straight)."""
    h, k, a = (pose[b + "_" + s].translation for b in ("thigh", "calf", "foot"))
    t, c = (k - h).length, (a - k).length
    return math.sqrt(t * t + c * c + 2 * t * c * math.cos(math.radians(knee_min)))


def plant_feet(pose, names, parent_of, stance, trest=None, knee_min=None, knee_keep=1.0):
    """A standing clip's feet set to a calm stance (stance [across, along] m between the ankles), the body raised so the
    legs stay as straight as in the clip. UAL's idles all stand in a wide, staggered 'ready' stance (ankles 36 cm apart
    across and 40 cm front to back): on a shop assistant or a pensioner it reads as a lunge, the legs broken.
    trest given: the feet go down onto the floor here, the body coming down with them (the floor pass after it lifted
    the sunk feet by bending the knees: every standing idle stood in a 27 deg crouch). knee_min (deg): no leg straighter
    than that (each leg's own limit: the mean of both let one leg lock straight or bend backward); knee_keep: the share
    of the clip's own bend past knee_min the legs keep (UAL's Idle_Loop stands with its straighter knee 14-21 deg bent,
    a 'ready' crouch; 0.3 leaves 8-10 deg and some of its sway)."""
    across, along = stance
    al, ar = pose["foot_l"].translation, pose["foot_r"].translation
    mid = (al + ar) * 0.5
    front = 1.0 if al.y < ar.y else -1.0                         # -Y is forward: which foot the clip has ahead
    cz = {s: (foot_contact(pose, trest, s) if trest is not None else 0.0) for s in "lr"}
    want = {"l": Vector((mid.x + across / 2, mid.y - front * along / 2, al.z - cz["l"])),
            "r": Vector((mid.x - across / 2, mid.y + front * along / 2, ar.z - cz["r"]))}
    # the pelvis up by as much as keeps each leg's hip-to-ankle reach (never past a straight leg)
    rise, most = [], []
    for s in "lr":
        h, a = pose["thigh_" + s].translation, pose["foot_" + s].translation
        reach = (a - h).length
        horiz = (want[s] - h).to_2d().length
        full = (pose["calf_" + s].translation - h).length + (a - pose["calf_" + s].translation).length
        cap = knee_reach(pose, s, knee_min) if knee_min is not None else full * 0.995
        if knee_min is not None and knee_keep < 1.0:
            k_ = pose["calf_" + s].translation
            bent = math.degrees((k_ - h).angle(a - k_)) if (k_ - h).length > 1e-6 and (a - k_).length > 1e-6 else 0.0
            reach = knee_reach(pose, s, knee_min + knee_keep * max(0.0, bent - knee_min))
        r = math.sqrt(max(0.0, min(reach, cap) ** 2 - horiz ** 2)) - (h.z - want[s].z)
        rise.append(r)
        most.append(math.sqrt(max(0.0, cap ** 2 - horiz ** 2)) - (h.z - want[s].z))
    if knee_min is not None:
        # as high as the straighter leg keeps its stretch, never higher than either leg allows at knee_min
        dz = min(max(rise), min(most))
    else:
        dz = max(0.0, sum(rise) / 2)
    lift = Matrix.Translation((0.0, 0.0, dz))
    for b in names:
        if b != "root":
            pose[b] = lift @ pose[b]
    old = dict(pose)
    delta = {}
    for s in "lr":
        for b, m in two_bone(pose, "thigh_" + s, "calf_" + s, "foot_" + s, want[s]).items():
            delta[b] = m @ old[b].inverted()
            pose[b] = m
    for b in names:                                              # what hangs below a moved bone (ball, toes) follows it
        p = parent_of.get(b)
        if b not in delta and p in delta:
            delta[b] = delta[p]
            pose[b] = delta[b] @ old[b]


# hand shapes (deg of bend toward the palm added to the rest pose's, per joint 01/02/03): the donors' fingers don't
# carry over (UAL's idles clench crumpled fists through the rig's already curled rest fingers; the old MakeHuman clips
# bend them backward), so clips.json `hands` [left, right] sets each hand's shape for the whole clip
HAND_SHAPES = {
    "relax": {"index": (10, 14, 8), "middle": (13, 17, 10), "ring": (16, 20, 10), "pinky": (19, 22, 12),
              "thumb": (0, 8, 8), "thumb_in": 22},
    "book": {"index": (6, 10, 6), "middle": (8, 12, 6), "ring": (10, 14, 8), "pinky": (12, 16, 8), "thumb": (0, 4, 4)},
    "pinch": {"index": (30, 38, 22), "middle": (36, 46, 26), "ring": (44, 52, 28), "pinky": (50, 54, 28),
              "thumb": (8, 22, 18), "thumb_in": 18},
    "phone": {"index": (22, 30, 18), "middle": (28, 36, 20), "ring": (34, 40, 22), "pinky": (40, 44, 22),
              "thumb": (6, 16, 12), "thumb_in": 15},
    "grip": {"index": (44, 52, 32), "middle": (48, 56, 34), "ring": (52, 58, 34), "pinky": (56, 58, 34),
             "thumb": (10, 24, 20), "thumb_in": 15},
}


def palm_normal(mats, s):
    """Out of the palm (the side the thumb's tip is on) in armature space, as BodyGestures.cpp's PalmFrame."""
    wr, kn = mats["hand_" + s].translation, mats["middle_01_" + s].translation
    fd = (kn - wr).normalized()
    across = mats["thumb_01_" + s].translation - mats["pinky_01_" + s].translation
    across = (across - fd * across.dot(fd)).normalized()
    pn = across.cross(fd)
    if (mats["thumb_03_" + s].translation - (wr + (kn - wr) * 0.6)).dot(pn) < 0:
        pn = -pn
    return pn


def hand_curls(trest, shapes):
    """{finger bone: local rotation matrix} bending each finger joint toward the palm by its shape's angle."""
    out = {}
    for s, shape in zip("lr", shapes):
        if not shape:
            continue
        pn = palm_normal(trest, s)
        fd = (trest["middle_01_" + s].translation - trest["hand_" + s].translation).normalized()
        for f, angs in HAND_SHAPES[shape].items():
            if f == "thumb_in":                                      # the thumb drawn in alongside the index
                R = trest["thumb_01_" + s].to_3x3()
                axis = R.col[1].normalized().cross(fd)
                if axis.length > 1e-6:
                    local = (R.inverted() @ axis.normalized()).normalized()
                    b = "thumb_01_" + s
                    out[b] = Matrix.Rotation(math.radians(angs), 4, local) @ out.get(b, Matrix())
                continue
            for j, a in enumerate(angs):
                b = "%s_0%d_%s" % (f, j + 1, s)
                R = trest[b].to_3x3()
                d = R.col[1].normalized()                            # the bone's own Y, along it
                axis = d.cross(pn)
                if axis.length < 1e-6:
                    continue
                local = (R.inverted() @ axis.normalized()).normalized()
                out[b] = Matrix.Rotation(math.radians(a), 4, local)
    return out


def arms_out(pose, names, parent_of, deg):
    """Both arms swung out from the body by deg at the shoulder (the arm and the hand with it): UAL's idles hang the
    hands against the thighs, which relaxed fingers then poke into."""
    for s, sign in (("l", 1.0), ("r", -1.0)):
        root = "upperarm_" + s
        piv = pose[root].translation.copy()
        R = Matrix.Translation(piv) @ Matrix.Rotation(math.radians(-sign * deg), 4, "Y") @ Matrix.Translation(-piv)
        moved = {root}
        for b in names:                                          # names are parents first
            if b == root or parent_of.get(b) in moved:
                moved.add(b)
                pose[b] = R @ pose[b]


def on_floor(pose, names, parent_of, trest):
    """Each foot of a standing or seated clip down onto the floor (z 0): its lowest point (the heel under the ankle, or
    the ball) as low as the rest pose's, by leg IK. The donors' feet hover 1.5-2 cm over the floor when seated and sink
    2.4 cm into it when standing (UAL's idles re-planted), and nothing in the game puts a seated foot down."""
    for s in "lr":
        c = min(pose["foot_" + s].translation.z - trest["foot_" + s].translation.z,
                pose["ball_" + s].translation.z - trest["ball_" + s].translation.z)
        if c > 0.0:                                              # a foot lifted on purpose stays lifted: the pull
            c *= max(0.0, min(1.0, (0.06 - c) / 0.03))           # fades out from 3 to 6 cm up (a cut-off popped)
        elif c < -0.05:
            continue
        if abs(c) < 1e-3:
            continue
        old = dict(pose)
        want = pose["foot_" + s].translation - Vector((0.0, 0.0, c))
        delta = {}
        for b, m in two_bone(pose, "thigh_" + s, "calf_" + s, "foot_" + s, want).items():
            delta[b] = m @ old[b].inverted()
            pose[b] = m
        for b in names:
            p = parent_of.get(b)
            if b not in delta and p in delta:
                delta[b] = delta[p]
                pose[b] = delta[b] @ old[b]


def close_loop(rows, k):
    """A loop whose end doesn't come back to its start: over its last k frames the gap between its last frame and its
    first is added in, eased (rotations and translations), so the last frame lands on the first and the clip keeps its
    own motion up to the wrap (easing the pose itself onto frame 0 stopped it dead before the wrap: a velocity snap)."""
    for b, fr in rows.items():
        n = len(fr)
        if n < k + 2 or k < 1:
            continue
        t0, r0 = fr[0]
        tl, rl_ = fr[-1]
        if rl_.dot(r0) < 0:
            rl_ = -rl_
        dt = t0 - tl
        dr = rl_.inverted() @ r0
        for i in range(n - k, n):
            x = (i - (n - k - 1)) / k
            w = x * x * (3 - 2 * x)
            t, r = fr[i]
            fr[i] = (t + dt * w, r @ Quaternion().slerp(dr, w))


def bake(target, src, name, spec):
    act = src.acts[spec["action"]] if spec.get("action") else next(iter(src.acts.values()))
    tarm = target
    f0, f1 = act.frame_range
    if spec.get("range"):                                        # seconds into the source action
        a, b = spec["range"]
        f0, f1 = f0 + a * FPS, f0 + b * FPS
    n = int(round(f1 - f0)) + 1
    names = [b for b in ordered(tarm)]
    rl = {b: rest_local(tarm, b) for b in names}
    trest = {b: tarm.data.bones[b].matrix_local for b in names}
    sb = {b: (None if b in ("eye_l", "eye_r", "jaw") else src.bone(b)) for b in names}    # the face is the game's
    # the target's reference rotations, each bone turned to point where the source's reference bone points
    tref = {}
    tdir = bone_dirs(trest)
    for b in names:
        q = trest[b].to_quaternion()
        s = sb[b]
        if s and spec.get("align", True) and b in tdir and s in src.dir:
            q = tdir[b].rotation_difference(src.dir[s]) @ q
        tref[b] = q
    k = target_hip / src.hip
    pel = src.bone("pelvis")
    ref_pel = src.ref[pel].translation
    trest_pel = trest["pelvis"].translation
    seat_src = None
    if spec.get("pelvis") == "seat":
        # the source's seated pelvis: the lowest pelvis over the clip
        zs = []
        for i in range(n):
            f = f0 + (f1 - f0) * i / max(1, n - 1)
            zs.append(src.pose(act, f)[pel].translation.copy())
        seat_src = min(zs, key=lambda v: v.z)
    calm = (src.acts[spec["calm"][0]], spec["calm"][1]) if spec.get("calm") else None
    calm_keep = set(spec.get("calm_keep", ()))                   # bones that keep all of this clip's motion
    hand_of = {c.name for s_ in "lr" for c in tarm.data.bones["hand_" + s_].children_recursive}
    curls = hand_curls(trest, spec.get("hands", (None, None)))
    parent_of = {b: tarm.data.bones[b].parent.name for b in names if tarm.data.bones[b].parent}
    new = bpy.data.actions.new("Life_" + name)
    set_action(tarm, new)
    rows = {}
    poses = []
    for i in range(n):
        f = f0 + (f1 - f0) * i / max(1, n - 1)
        P = src.pose(act, f)
        flip = {}
        if calm:                                                     # the calmer clip at the same moment of its loop
            ca, cw = calm
            g0, g1 = ca.frame_range
            # stretched over this clip's loop: wrapping it by its own length (Idle_Loop 2.5 s under Talk's 2.93 s) left
            # its pose of 0.4 s in at Talk's seam, a jump every loop (audit_clips.py)
            C = src.pose(ca, g0 + (f - f0) / max(1e-6, f1 - f0) * (g1 - g0))
        pose = {}
        for b in names:
            parent = tarm.data.bones[b].parent
            s = sb[b]
            if s:
                qs = P[s].to_quaternion()
                d = qs @ src.ref[s].to_quaternion().inverted()
                if calm:                                             # toned down: part of the way toward the calm clip
                    dc = C[s].to_quaternion() @ src.ref[s].to_quaternion().inverted()
                    if dc.dot(d) < 0:
                        dc = -dc
                    d = dc.slerp(d, 1.0 if b in calm_keep else cw)
                q = d @ tref[b]
            else:                                                    # jaw, eyes: ride on the parent
                q = (pose[parent.name] @ rl[b]).to_quaternion() if parent else trest[b].to_quaternion()
            if b in curls:                                           # the clip's hand shape: the rest bent by it
                q = (pose[parent.name] @ rl[b] @ curls[b]).to_quaternion()
            side = b[-1]
            if b in hand_of and side in flip and b not in curls:     # a finger of a flipped hand turns with it
                q = flip[side] @ q
            if b in ("hand_l", "hand_r"):
                q = wrist(pose, b, q, flip, rl, trest)
            if b == "root":
                loc = Vector((0, 0, 0))
            elif b == "pelvis":
                p = P[pel].translation
                if spec.get("pelvis") == "abs":                    # beds: the old clips' absolute layout
                    loc = p.copy()
                elif seat_src is not None:
                    loc = SEAT_PELVIS * (target_hip / GUY_HIP) + (p - seat_src) * k
                else:
                    loc = trest_pel + (p - ref_pel) * k
                loc = loc + Vector(spec.get("pelvis_offset", (0, 0, 0)))
            else:
                loc = (pose[parent.name] @ rl[b]).translation
            pose[b] = Matrix.Translation(loc) @ q.to_matrix().to_4x4()
        if spec.get("stance"):
            km = spec.get("knee_min")
            plant_feet(pose, names, parent_of, spec["stance"], trest if km is not None else None, km,
                       spec.get("knee_keep", 1.0))
        if spec.get("arms_out"):
            arms_out(pose, names, parent_of, spec["arms_out"])
        if spec.get("floor"):
            on_floor(pose, names, parent_of, trest)
        poses.append(pose)
    loop = name not in ONCE
    if spec.get("stride"):
        clip_fix.stride(poses, names, parent_of, two_bone, spec["stride"])
    if spec.get("pin_feet"):
        pf = spec["pin_feet"]                                    # true, or the belt (m/s) a walking clip's feet go back at
        clip_fix.pin_feet(poses, names, parent_of, two_bone, loop, belt=0.0 if pf is True else float(pf),
                           edge=spec.get("pin_edge", 3))
    if spec.get("clear") is not None or spec.get("elbows"):
        bend = None
        if spec.get("elbows") or (spec.get("clear") is not None and spec.get("elbows") is not False):
            # the side the elbow folds to, in the upper arm's frame (with clear always: its pushes by arm IK bent
            # elbows backward 17 deg in SitDown)
            bend = {s_: (trest["upperarm_" + s_].to_3x3().inverted() @ Vector((0, -1, 0))).normalized() for s_ in "lr"}
        allow = spec["clear"] / 100.0 if spec.get("clear") is not None else None
        fits = FIT_BODIES if (allow is not None and spec.get("fit", True)) else ()
        clip_fix.clear_arms(poses, names, parent_of, two_bone, body_proxy if allow is not None else None, allow, loop,
                            bend, fits=fits, base_rl={b: rl[b].translation.copy() for b in names})
    for pose in poses:
        for b in names:
            parent = tarm.data.bones[b].parent
            local = (pose[parent.name].inverted() @ pose[b]) if parent else pose[b]
            basis = rl[b].inverted() @ local
            t, r, _ = basis.decompose()
            rows.setdefault(b, []).append((t, r))
    if spec.get("loop_blend"):
        close_loop(rows, int(round(spec["loop_blend"] * FPS)))
    for b in names:
        pb = tarm.pose.bones[b]
        pb.rotation_mode = "QUATERNION"
        last = None
        for i, (t, r) in enumerate(rows[b]):
            if last is not None and last.dot(r) < 0:
                r = -r
            last = r
            pb.rotation_quaternion = r
            pb.keyframe_insert("rotation_quaternion", frame=i + 1, group=b)
            if b in ("root", "pelvis") or t.length > 1e-4:
                pb.location = t
                pb.keyframe_insert("location", frame=i + 1, group=b)
    new.use_fake_user = True
    report = {"frames": n, "seconds": round((n - 1) / FPS, 3), "source": os.path.basename(src.path), "action": act.name}
    if spec.get("walk"):
        report["speed_m_s"] = measure_walk(tarm, new, n)
    log("%s <- %s: %s" % (name, os.path.basename(src.path), report))
    return new, report


def measure_walk(arm, act, n):
    """How fast the feet move backward while planted: the actor must move forward at that speed."""
    set_action(arm, act)
    zs, ys = {"l": [], "r": []}, {"l": [], "r": []}
    for i in range(n):
        bpy.context.scene.frame_set(i + 1)
        bpy.context.view_layer.update()
        for s in "lr":
            p = (arm.matrix_world @ arm.pose.bones["ball_" + s].matrix).translation
            zs[s].append(p.z)
            ys[s].append(p.y)
    v = []
    for s in "lr":
        lo = min(zs[s])
        for i in range(n - 1):
            if zs[s][i] < lo + 0.02 and zs[s][i + 1] < lo + 0.02:
                v.append((ys[s][i + 1] - ys[s][i]) * FPS)
    return round(sum(v) / len(v), 3) if v else None


def preview(arm, clips, out):
    """A contact sheet: each clip at 6 moments, front three-quarter view."""
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_EEVEE"
    sc.render.resolution_x, sc.render.resolution_y = 300, 420
    w = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.6, 0.6, 0.62, 1)
    sc.world = w
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3
    sun.rotation_euler = (math.radians(50), 0, math.radians(30))
    sc.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = 2.1
    sc.collection.objects.link(cam)
    sc.camera = cam
    yaw = math.radians(float(os.environ.get("PREVIEW_YAW", "35")))
    cam.location = (4 * math.sin(yaw), -4 * math.cos(yaw), 0.95)
    cam.rotation_euler = (math.radians(90), 0, yaw)
    os.makedirs(out, exist_ok=True)
    files = []
    for name, act in clips:
        set_action(arm, act)
        n = int(act.frame_range[1])
        for j in range(6):
            sc.frame_set(1 + int((n - 1) * j / 6))
            sc.render.filepath = os.path.join(out, "%s_%d.png" % (name, j))
            bpy.ops.render.render(write_still=True)
            files.append(sc.render.filepath)
    return files


def proxy(arm):
    """One triangle on the pelvis: the glb needs a skinned mesh for the importer to bind the clips to the skeleton."""
    me = bpy.data.meshes.new("LifeProxy")
    me.from_pydata([(0, 0, 0.9), (0.01, 0, 0.9), (0, 0.01, 0.9)], [], [(0, 1, 2)])
    o = bpy.data.objects.new("LifeProxy", me)
    bpy.context.scene.collection.objects.link(o)
    g = o.vertex_groups.new(name="pelvis")
    g.add([0, 1, 2], 1.0, "REPLACE")
    o.parent = arm
    o.modifiers.new("Armature", "ARMATURE").object = arm
    return o


target_hip = None
GUY_HIP = None
body_proxy = None
FIT_BODIES = []                                                  # clip_fix.FitBody's: clips.json fit_bodies
KNEE_FWD = {}                                                    # side -> the knees' forward in the pelvis's frame
ONCE = {"SitDown", "StandUp", "LieDown", "GetUp"}               # not loops: the rest are


def own_config(cid):
    """A character's own seated loops (bake_own_clips.py on its old MakeHuman body) onto its generated body."""
    new = "blender/characters/%s/export/human_%s.glb" % (cid, cid)
    src = "Saved/ClipSources/own_%s.glb" % cid
    cfg = {"target": new, "sources": {"old": {"file": src, "ref": "rest"}}, "clips": {}}
    import struct
    with open(resolve(src), "rb") as f:                       # the glb's animation names, without importing it twice
        f.read(12)
        n, _ = struct.unpack("<II", f.read(8))
        names = [a["name"] for a in json.loads(f.read(n)).get("animations", [])]
    for a in names:
        cfg["clips"][a.split(".")[0]] = {"source": "old", "action": a, "pelvis": "abs"}
    return cfg, "own_" + cid


def main():
    global target_hip, GUY_HIP, body_proxy
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    cfg = json.load(open(os.path.join(HERE, "clips.json")))
    out_name = "life_anims"
    if "--own" in argv:
        cfg, out_name = own_config(argv[argv.index("--own") + 1])
    if "--name" in argv:                                         # a trial bake beside life_anims.glb
        out_name = argv[argv.index("--name") + 1]
    only = None
    if "--only" in argv:
        only = argv[argv.index("--only") + 1].split(",")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.fps = FPS
    tarm, tobjs, _ = imp(resolve(cfg["target"]))
    for a in list(bpy.data.actions):
        bpy.data.actions.remove(a)
    if tarm.animation_data:
        tarm.animation_data_clear()
    for b in tarm.pose.bones:
        b.matrix_basis = Matrix()
    bpy.context.view_layer.update()
    target_hip = tarm.data.bones["thigh_l"].head_local.z
    for s_ in "lr":
        KNEE_FWD[s_] = (tarm.data.bones["pelvis"].matrix_local.to_3x3().inverted() @ Vector((0, -1, 0))).normalized()
    if any("clear" in c for n, c in cfg["clips"].items() if not only or n in only):
        import audit_clips
        body = max((o for o in tobjs if o.type == "MESH"), key=lambda o: len(o.data.vertices))
        log("arm clearance proxies from %s (%d verts), armature world identity: %s" % (
            body.name, len(body.data.vertices), tarm.matrix_world == Matrix()))
        trest0 = {b.name: b.matrix_local.copy() for b in tarm.data.bones}
        body_proxy = clip_fix.Proxy(audit_clips.Body(body, tarm), body, tarm, trest0)
        # the other bodies the arms are cleared of (the clips are shared: the widest townsfolk and cast, not only
        # the bake body). A missing file is skipped with a warning (they are git-ignored exports)
        for fp in cfg.get("fit_bodies", []):
            if not os.path.isfile(resolve(fp)):
                log("WARNING fit body %s missing: skipped" % fp)
                continue
            farm, fobjs, _ = imp(resolve(fp))
            if farm.animation_data:
                farm.animation_data_clear()
            for b in farm.pose.bones:
                b.matrix_basis = Matrix()
            for o in fobjs:
                o.hide_render = True
            fmesh = max((o for o in fobjs if o.type == "MESH"), key=lambda o: len(o.data.vertices))
            ftrest = {b.name: b.matrix_local.copy() for b in farm.data.bones}
            fprox = clip_fix.Proxy(audit_clips.Body(fmesh, farm), fmesh, farm, ftrest)
            FIT_BODIES.append(clip_fix.FitBody(os.path.basename(fp), farm, fprox, trest0))
            log("fit body %s: pelvis x%.3f, %d verts" % (fp, FIT_BODIES[-1].k, len(fmesh.data.vertices)))
    GUY_HIP = cfg.get("seat_hip", target_hip)
    log("target %s, hip %.3f" % (cfg["target"], target_hip))
    # only the sources the clips being made use (a hand-made source may not exist yet: push_clip.py makes its own)
    used = {c["source"] for n, c in cfg["clips"].items() if not only or n in only}
    sources = {k: Source(v) for k, v in cfg["sources"].items() if k in used}
    made, report = [], {}
    for name, spec in cfg["clips"].items():
        if only and name not in only:
            continue
        act, rep = bake(tarm, sources[spec["source"]], name, spec)
        made.append((name, act))
        report[name] = rep
    os.makedirs(OUT, exist_ok=True)
    # each clip as its own NLA track so the glTF exporter writes them all
    set_action(tarm, None)
    tarm.animation_data_create()
    for name, act in made:
        tr = tarm.animation_data.nla_tracks.new()
        tr.name = act.name
        st = tr.strips.new(act.name, 1, act)
        tr.mute = True
    for b in tarm.pose.bones:
        b.matrix_basis = Matrix()
    if "--preview" in argv:
        files = preview(tarm, made, os.path.join(OUT, "frames"))
        report["_frames"] = [os.path.relpath(f, ROOT) for f in files]
    for o in list(bpy.data.objects):
        if o not in (tarm,):
            bpy.data.objects.remove(o)
    p = proxy(tarm)
    bpy.ops.object.select_all(action="DESELECT")
    tarm.select_set(True)
    p.select_set(True)
    bpy.context.view_layer.objects.active = tarm
    glb = os.path.join(OUT, out_name + ".glb")
    bpy.ops.export_scene.gltf(filepath=glb, use_selection=True, export_format="GLB", export_skins=True,
                              export_animations=True, export_animation_mode="NLA_TRACKS", export_force_sampling=True,
                              export_frame_range=False, export_def_bones=False, export_yup=True, export_morph=False,
                              # keys from t=0: written from frame 1 (t=1/30) Interchange held the first pose over 0..1/30
                              # (A_Human_Walk 1.367 s for 41 frames), a frozen frame at every loop's start
                              export_anim_slide_to_zero=cfg.get("slide_to_zero", True))
    json.dump(report, open(os.path.join(OUT, out_name + "_report.json"), "w"), indent=1)
    log("wrote %s (%d clips)" % (os.path.relpath(glb, ROOT), len(made)))


if __name__ == "__main__":
    main()
