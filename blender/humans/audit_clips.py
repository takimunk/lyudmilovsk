"""Measures every baked human clip for the defects people notice, numerically, on the clips' body (Guy_a).

    Blender -b -P blender/humans/audit_clips.py -- [--glb Saved/LifeAnims/life_anims.glb] [--out Saved/LifeAnims/audit]
                                                   [--only Walk,Talk] [--sheets fail|all|none] [--tag before]
                                                   [--standin] [--prefix Life_]

Reads the clips retarget_clips.py baked (actions Life_<Clip> in the glb), plays each on the target body of
blender/humans/clips.json (its skinned mesh too) and measures, frame by frame:

    slide      a planted ball of the foot (within 2 cm of its lowest, 3+ frames) moving over the ground, cm/s
               (walks/runs: against the clip's own belt speed, the planted feet's median)
    speed      a walk's/run's belt speed against the game's constants (ANpcBody: walk 93 cm/s, run 260 cm/s)
    floor      the lower foot under the floor (penetration) or never down on it (float), cm (standing and seated clips)
    seam       a loop's last frame against its first: the jump in pose (deg, cm) and in velocity (x the clip's own p95)
    pops       a bone's angular acceleration spiking (deg/frame^2 over 6x its median and over 4)
    clip       hands, forearms and fingers inside the torso, head or thighs (the skinned mesh, nearest-face test), cm
    joints     elbows/knees bent backward (hyperextended, deg), arms locked straight (share of frames)
    fingers    flat 'paddle' hands (all four fingers' bend under 12 deg) and finger joints bent backward (deg)
    stance     a standing clip's ankles apart (across/along, cm) and toe-out (deg)
    shrug      a clavicle raised against its rest in the chest's frame (deg)
    drift      an in-place clip's pelvis wandering over the floor (cm range) and a loop's start-to-end drift (cm)

--standin audits a hand-made source glb directly on standin_rig.py's body (the cloud, where Guy_a's glb isn't): the
stand-in is built instead of loading clips.json's target, and the actions taken are those named --prefix<Clip> (e.g.
`--standin --glb Saved/ClipSources/gaits.glb --prefix Gait_`); the source must have been posed on the stand-in
(the same bone rests). `--body KIND` (implies --standin; adult | child | slim | heavy | old) plays the clips on
standin_rig.build(kind)'s body instead, as the game plays a shared clip on every body: the bones' local turns as they
are, the pelvis' translation scaled by the kind's pelvis height (UE's AnimationScaled); the floor is judged against that
body's own feet. Give each body its own --tag (e.g. `--tag heavy`). A walking clip's belt: Walk/Run/Push from MOVING; any other clips.json clip with "walk": true
is judged against its own "belt" (m/s at rate 1; "stride" there is retarget_clips' step scale, not a speed).

Writes <out>/audit_<tag>.json and .md (the clips sorted by severity) and, for clips with a defect, contact sheets
(8 moments, front and side) <out>/sheets_<tag>/<Clip>.png. Blender character space: faces -Y, left +X, up +Z, m.
"""
import json
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
FPS = 30
WALK, RUN = 0.93, 2.60
FINGERS = ("index", "middle", "ring", "pinky")

# what each clip is: how it's judged
TRANSITIONS = {"SitDown", "StandUp", "LieDown", "GetUp"}
MOVING = {"Walk": WALK, "Run": RUN, "Push": None}
STANDING = {"StandIdle", "Talk", "Nod", "ShakeHead", "FoldArms", "Phone", "Idle_Shift", "Idle_Look", "Idle_Cold",
            "Idle_Back"}
# our folded arms (stand_holds.py) and the calm idles' _Heavy variants (posed for a heavy build's surface)
STANDING |= {"Fold_Arms", "Fold_Arms_Heavy", "Idle_Cold_Heavy", "Idle_Back_Heavy"}
# the conversation clips (talk_clips.py), the _Heavy variants posed for a heavy build's surface
TALKS = ("Talk_Calm", "Talk_Lively", "Talk_Explain", "Listen_Clasp", "Listen_Hip", "Listen_Chin")
STANDING |= set(TALKS) | {n + "_Heavy" for n in TALKS}
SEATED = {"SitIdle", "SitTalk", "Eat", "Read", "PC_Type", "PC_Game", "PC_Scroll", "PC_Read", "PC_LeanBack",
          "PC_Stretch", "PC_Gamepad", "Sit_Upright", "Sit_Lean", "Sit_Forward", "Sit_Cross", "Sit_Prim", "Sit_Kid"}
# the seated idles' _Heavy variants (sit_idles.py, posed against a heavy build's thighs and belly)
SIT_HEAVY = ("Sit_Upright", "Sit_Lean", "Sit_Forward", "Sit_Cross", "Sit_Prim")
SEATED |= {n + "_Heavy" for n in SIT_HEAVY} | {"Sit_Prim_Old"}
# Sit_Kid: a child's legs swing off a seat that's high for it (no planted foot, no floor contact: waived)
NO_FLOOR = {"LieDown", "Sleep", "GetUp", "SwimIdle", "SwimFwd", "Sit_Kid"}
# a foot meant to be off the floor (crossed legs' top foot): no planted runs, no slide
FREE_FOOT = {"Sit_Cross": "r", "Sit_Cross_Heavy": "r"}
# hands meant to rest on the body: contact there isn't a defect below this depth (cm)
TOUCH_OK = {"Idle_Back": 3.0, "Idle_Cold": 2.5, "Walk_Pockets": 2.5, "Walk_Back": 2.5, "FoldArms": 3.5, "Eat": 2.5, "Read": 2.5, "PC_LeanBack": 3.0, "Sleep": 4.0, "LieDown": 4.0, "GetUp": 4.0,
            "SitIdle": 2.5, "SitTalk": 2.5, "SitDown": 2.5, "StandUp": 2.5, "Phone": 2.5,
            "Sit_Upright": 2.5, "Sit_Lean": 2.5, "Sit_Forward": 2.5, "Sit_Cross": 2.5, "Sit_Prim": 2.5, "Sit_Kid": 2.5}
for _n in SIT_HEAVY:
    TOUCH_OK[_n + "_Heavy"] = 2.5
TOUCH_OK["Sit_Prim_Old"] = 2.5
# hands on/behind the body (a coat's 2-4 cm over it: touching, not sunk), the forearms of the folded arms resting on it
for _n in ("Fold_Arms", "Fold_Arms_Heavy", "Idle_Back_Heavy", "Idle_Cold_Heavy", "Walk_Pockets_Heavy", "Walk_Back_Heavy"):
    TOUCH_OK[_n] = 2.5
for _n in ("Talk_Explain", "Listen_Clasp", "Listen_Hip", "Listen_Chin"):
    TOUCH_OK[_n] = TOUCH_OK[_n + "_Heavy"] = 2.5


def log(m):
    print("AUDIT " + str(m), flush=True)


def resolve(p):
    p = os.path.expanduser(p)
    return p if os.path.isabs(p) else os.path.join(ROOT, p)


def set_action(arm, act):
    if not arm.animation_data:
        arm.animation_data_create()
    arm.animation_data.action = act
    if act is not None and hasattr(act, "slots") and len(act.slots):
        arm.animation_data.action_slot = act.slots[0]


def fcurves(act):
    """An action's F-curves, the legacy list or (Blender 4.4+ layered actions) every channelbag's."""
    if getattr(act, "fcurves", None) is not None and len(act.fcurves):
        return list(act.fcurves)
    out = []
    for ly in getattr(act, "layers", []):
        for st in ly.strips:
            for cb in getattr(st, "channelbags", []):
                out.extend(cb.fcurves)
    return out


def scale_pelvis(acts, k):
    """UE's AnimationScaled on the pelvis (life_retarget.py): the clip's pelvis translation times the target's pelvis
    height over the clip body's (the stand-in kinds keep the pelvis right over the root, so its pose offset scales
    the same way)."""
    for act in acts.values():
        for fc in fcurves(act):
            if fc.data_path == 'pose.bones["pelvis"].location':
                for kp in fc.keyframe_points:
                    kp.co.y *= k
                    kp.handle_left.y *= k
                    kp.handle_right.y *= k
                fc.update()


def load(target, glb, prefix="Life_", kind="adult"):
    """target None: standin_rig.py's body (of `kind`) instead of a glb's."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = FPS
    if target is None:
        sys.path.insert(0, HERE)
        import standin_rig
        standin_rig.build(kind)
    else:
        bpy.ops.import_scene.gltf(filepath=target, bone_heuristic="BLENDER")
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    body = max((o for o in bpy.data.objects if o.type == "MESH"), key=lambda o: len(o.data.vertices))
    for o in bpy.data.objects:
        if o.type == "MESH" and o is not body:
            o.hide_render = True
            o.hide_viewport = True
    if arm.animation_data:
        arm.animation_data_clear()
    for a in list(bpy.data.actions):
        bpy.data.actions.remove(a)
    for b in arm.pose.bones:
        b.matrix_basis = Matrix()
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=glb, bone_heuristic="BLENDER")
    clips_arm = None
    for o in set(bpy.data.objects) - before:
        if o.type == "ARMATURE":
            clips_arm = o
        o.hide_render = True
        o.hide_viewport = True
    acts = {}
    for a in bpy.data.actions:
        n = a.name.split("|")[-1]
        if n.startswith(prefix):
            acts[n[len(prefix):]] = a
    if target is None and kind != "adult":
        scale_pelvis(acts, standin_rig.pelvis_scale(kind))
    return arm, body, clips_arm, acts


def frame_count(act):
    return int(round(act.frame_range[1] - act.frame_range[0])) + 1


def joints(arm):
    mw = arm.matrix_world
    return {b.name: (mw @ b.matrix) for b in arm.pose.bones}


def ang(a, b):
    """Angle (deg) between two vectors."""
    if a.length < 1e-9 or b.length < 1e-9:
        return 0.0
    return math.degrees(a.angle(b))


def palm_frame(J, s):
    """(fingers' way, out of the palm) as BodyGestures.cpp's PalmFrame: the palm side is the side the thumb's tip is on."""
    wr, kn = J["hand_" + s].translation, J["middle_01_" + s].translation
    fd = (kn - wr).normalized()
    across = J["thumb_01_" + s].translation - J["pinky_01_" + s].translation
    across = (across - fd * across.dot(fd)).normalized()
    pn = across.cross(fd)
    tip = J["thumb_03_" + s].translation
    if (tip - (wr + (kn - wr) * 0.6)).dot(pn) < 0:
        pn = -pn
    return fd, pn


def finger_bends(J, s, tails):
    """Per finger the signed bend (deg, + toward the palm) of each of its three joints."""
    fd, pn = palm_frame(J, s)
    out = {}
    for f in FINGERS:
        pts = [J["hand_" + s].translation, J["%s_01_%s" % (f, s)].translation, J["%s_02_%s" % (f, s)].translation,
               J["%s_03_%s" % (f, s)].translation, tails["%s_03_%s" % (f, s)]]
        bends = []
        for i in range(1, 4):
            d1, d2 = (pts[i] - pts[i - 1]).normalized(), (pts[i + 1] - pts[i]).normalized()
            a = ang(d1, d2)
            # sign: a bend toward the palm turns about the knuckles' axis (fingers' way x out of the palm)
            sgn = 1.0 if d1.cross(d2).dot(fd.cross(pn)) >= 0.0 else -1.0
            bends.append(a * sgn)
        out[f] = bends
    return out


def bone_tails(arm):
    mw = arm.matrix_world
    return {b.name: mw @ b.tail for b in arm.pose.bones}


class Body:
    """Self-penetration: the arm's own skinned surface (forearm, hand and finger vertices of the posed mesh) tested
    against solid proxies of the torso, head and thighs fitted to the rest mesh: along each bone, in 4 bins, an
    ellipse (centre, half-extents: the 5th..95th percentiles of the bone's own vertices across it). An ellipse inside
    the box is a little thinner than the body: depths are conservative. The skin's own faces aren't used (clothes
    have inner faces, regions are open tubes: nearest-face tests misfire)."""
    SEGS = {"torso": [("pelvis", "spine_02"), ("spine_01", "spine_02"), ("spine_02", "spine_03"), ("spine_03", "neck_01")],
            "head": [("head", None)], "thigh_l": [("thigh_l", "calf_l")], "thigh_r": [("thigh_r", "calf_r")]}
    BINS = 4

    def __init__(self, body, arm):
        self.obj, self.arm = body, arm
        names = {g.index: g.name for g in body.vertex_groups}
        owner = []
        for v in body.data.vertices:
            best, w = None, 0.0
            for g in v.groups:
                if g.weight > w:
                    best, w = names.get(g.group), g.weight
            owner.append(best)
        mw = body.matrix_world
        rest_co = [mw @ v.co for v in body.data.vertices]
        torso_bones = {"pelvis", "spine_01", "spine_02", "spine_03", "neck_01"}
        self.segs = []                                    # (region, bone, length, [(cx, cz, hx, hz) per bin])
        for region, segs in self.SEGS.items():
            if region == "torso":
                pts = [rest_co[i] for i, b in enumerate(owner) if b in torso_bones]
            elif region == "head":
                pts = [rest_co[i] for i, b in enumerate(owner) if b in ("head", "jaw")]
            else:
                pts = [rest_co[i] for i, b in enumerate(owner) if b == region]
            for bone, to in segs:
                B = arm.data.bones[bone]
                M = B.matrix_local
                inv = M.inverted()
                ln = (arm.data.bones[to].head_local - B.head_local).length if to else B.length * 1.6
                loc = [inv @ p for p in pts]
                loc = [q for q in loc if -0.02 <= q.y <= ln + 0.02]
                bins = []
                for k in range(self.BINS):
                    a, b = ln * k / self.BINS, ln * (k + 1) / self.BINS
                    sel = [q for q in loc if a <= q.y < b] or loc
                    xs, zs = sorted(q.x for q in sel), sorted(q.z for q in sel)
                    pc = lambda v, f: v[min(len(v) - 1, int(len(v) * f))]
                    x0, x1, z0, z1 = pc(xs, 0.05), pc(xs, 0.95), pc(zs, 0.05), pc(zs, 0.95)
                    bins.append(((x0 + x1) / 2, (z0 + z1) / 2, max(0.02, (x1 - x0) / 2), max(0.02, (z1 - z0) / 2)))
                self.segs.append((region, bone, ln, bins))
        self.probe = {}
        for i, b in enumerate(owner):
            if b is None:
                continue
            if b.startswith("lowerarm_"):
                r = "fore_" + b[-1]
            elif b.startswith("hand_") or any(b.startswith(f + "_0") for f in FINGERS + ("thumb",)):
                r = "hand_" + b[-1]
            else:
                continue
            self.probe.setdefault(r, []).append(i)
        for r in self.probe:
            self.probe[r] = self.probe[r][::2]

    def check(self):
        """Deepest probe vertex inside each proxy now: {(probe, region): cm}."""
        dg = bpy.context.evaluated_depsgraph_get()
        ev = self.obj.evaluated_get(dg)
        me = ev.to_mesh()
        mw = self.obj.matrix_world
        co = me.vertices
        out = {}
        mats = {}
        for region, bone, ln, bins in self.segs:
            if bone not in mats:
                mats[bone] = (self.arm.matrix_world @ self.arm.pose.bones[bone].matrix).inverted()
        for pr, idx in self.probe.items():
            pts = [mw @ co[i].co for i in idx]
            for region, bone, ln, bins in self.segs:
                if region == "thigh_" + pr[-1] and False:
                    continue
                inv = mats[bone]
                deep = out.get((pr, region), 0.0)
                for p in pts:
                    q = inv @ p
                    if q.y < 0.0 or q.y >= ln:
                        continue
                    cx, cz, hx, hz = bins[min(self.BINS - 1, int(q.y / ln * self.BINS))]
                    r = math.sqrt(((q.x - cx) / hx) ** 2 + ((q.z - cz) / hz) ** 2)
                    if r < 1.0:
                        deep = max(deep, (1.0 - r) * min(hx, hz) * 100.0)
                out[(pr, region)] = deep
        ev.to_mesh_clear()
        return out


def audit(arm, body, name, act, rest):
    n = frame_count(act)
    set_action(arm, act)
    sc = bpy.context.scene
    J, T = [], []
    for i in range(n):
        sc.frame_set(i + 1)
        bpy.context.view_layer.update()
        J.append(joints(arm))
        T.append(bone_tails(arm))
    loop = name not in TRANSITIONS
    res = {"frames": n, "seconds": round((n - 1) / FPS, 3), "loop": loop, "defects": []}

    def flag(kind, sev, msg):
        res["defects"].append({"kind": kind, "sev": round(sev, 2), "msg": msg})

    P = {b: [J[i][b].translation for i in range(n)] for b in J[0]}

    # --- feet: planted runs, slide, belt speed ---
    moving = name in MOVING or name.startswith("Swim")
    belt = None
    planted = {}
    # the ball of the foot: planted within 1 cm of its lowest for 3+ frames
    for s in "lr":
        if FREE_FOOT.get(name) == s:
            planted[s] = []
            continue
        zs = [p.z for p in P["ball_" + s]]
        lo = min(zs)
        pl = [z < lo + 0.01 for z in zs]
        runs, i = [], 0
        while i < n:
            if pl[i]:
                j = i
                while j + 1 < n and pl[j + 1]:
                    j += 1
                if j - i + 1 >= 3:
                    runs.append((i, j))
                i = j + 1
            else:
                i += 1
        planted[s] = runs
    vels = []
    for s in "lr":
        for a, b in planted[s]:
            for i in range(a, b):
                d = P["ball_" + s][i + 1] - P["ball_" + s][i]
                vels.append((s, i, Vector((d.x, d.y)) * FPS))
    if name in MOVING and vels:
        ys = [v.y for _, _, v in vels]
        belt = sum(ys) / len(ys)
        res["belt_m_s"] = round(belt, 3)
        want = MOVING[name]
        if want:
            err = abs(belt - want) / want
            res["speed_err_pct"] = round(err * 100, 1)
            if err > 0.04:
                flag("speed", min(10, err * 60), "belt %.2f m/s vs game %.2f (%.0f%%): feet skate" % (belt, want, err * 100))
    slides = []
    if name not in NO_FLOOR and not name.startswith("Swim"):
        for s, i, v in vels:
            ref = Vector((0.0, belt)) if belt is not None else Vector((0.0, 0.0))
            slides.append((v - ref).length * 100.0)
    if slides:
        slides.sort()
        res["slide_cm_s_p50"] = round(slides[len(slides) // 2], 1)
        res["slide_cm_s_p95"] = round(slides[min(len(slides) - 1, int(len(slides) * 0.95))], 1)
        res["slide_cm_s_max"] = round(slides[-1], 1)
        p95 = res["slide_cm_s_p95"]
        lim = 12.0 if name in MOVING else 3.0
        if p95 > lim:
            flag("slide", min(10, (p95 - lim) / (4.0 if name in MOVING else 1.5)),
                 "planted foot slides %.1f cm/s p95 (max %.1f)" % (p95, res["slide_cm_s_max"]))

    # --- floor: the lower foot on the ground (z = 0) ---
    if name not in NO_FLOOR and (name in STANDING or name in SEATED or name in MOVING or name in TRANSITIONS):
        cont = []
        for i in range(n):
            c = min(min(P["foot_" + s][i].z - rest["foot_" + s], P["ball_" + s][i].z - rest["ball_" + s]) for s in "lr")
            cont.append(c * 100.0)
        res["floor_min_cm"] = round(min(cont), 1)
        res["floor_med_cm"] = round(sorted(cont)[n // 2], 1)
        if min(cont) < -1.5:
            flag("floor", min(10, -min(cont) / 1.0), "foot %.1f cm under the floor" % -min(cont))
        if sorted(cont)[n // 2] > 1.5 and name not in TRANSITIONS:
            flag("floor", min(10, sorted(cont)[n // 2] / 1.0), "feet float %.1f cm (median lowest point)" % sorted(cont)[n // 2])

    # --- seam ---
    if loop and n > 4:
        keyb = ["pelvis", "head", "hand_l", "hand_r", "foot_l", "foot_r", "ball_l", "ball_r", "lowerarm_l", "lowerarm_r"]
        jump = max((P[b][-1] - P[b][0]).length for b in keyb) * 100.0
        steps = sorted(max((P[b][i + 1] - P[b][i]).length for b in keyb) * 100.0 for i in range(n - 1))
        step50 = steps[len(steps) // 2]
        acc = []
        for i in range(1, n - 1):
            acc.append(max((P[b][i + 1] - 2 * P[b][i] + P[b][i - 1]).length for b in keyb) * 100.0)
        acc.sort()
        acc95 = acc[int(len(acc) * 0.95)] if acc else 0.0
        # last == first (a duplicated end frame): the wrap goes n-2 -> 0 -> 1; else n-1 -> 0
        dup = jump < max(0.2, 0.3 * step50)
        if dup:
            seam_acc = max((P[b][1] - 2 * P[b][0] + P[b][-2]).length for b in keyb) * 100.0
        else:
            seam_acc = max((P[b][0] - 2 * P[b][-1] + P[b][-2]).length for b in keyb) * 100.0
        res["seam_jump_cm"] = round(jump, 2)
        res["seam_dup"] = dup
        res["seam_acc_x95"] = round(seam_acc / max(acc95, 0.05), 2)
        rot, rotb = 0.0, None
        for b in J[0]:
            if b in ("eye_l", "eye_r", "jaw"):                       # the face's: the game drives them
                continue
            q0, q1 = J[0][b].to_quaternion(), J[-1][b].to_quaternion()
            a = math.degrees(q0.rotation_difference(q1).angle)
            a = min(a, 360.0 - a)
            if a > rot:
                rot, rotb = a, b
        res["seam_rot_deg"] = round(rot, 1)
        res["seam_rot_bone"] = rotb
        if not dup and jump > 2.0 * max(step50, 0.3):
            flag("seam", min(10, jump / max(step50, 0.3)), "loop seam jumps %.1f cm (median step %.2f)" % (jump, step50))
        elif res["seam_acc_x95"] > 2.5:
            flag("seam", min(10, res["seam_acc_x95"] * 1.5), "loop seam velocity snap %.1fx the clip's p95 accel" % res["seam_acc_x95"])
        if dup and rot > 3.0:
            flag("seam", min(10, rot / 2), "loop seam turns %s %.1f deg" % (rotb, rot))

    # --- pops: angular acceleration spikes per bone (local rotations) ---
    pops = []
    for b in J[0]:
        if b in ("root", "eye_l", "eye_r", "jaw"):
            continue
        par = arm.pose.bones[b].parent
        loc = []
        for i in range(n):
            m = (J[i][par.name].inverted() @ J[i][b]) if par else J[i][b]
            loc.append(m.to_quaternion())
        dq = [loc[i].rotation_difference(loc[i + 1]) for i in range(n - 1)]
        a2 = []
        for i in range(len(dq) - 1):
            a2.append(math.degrees(dq[i].rotation_difference(dq[i + 1]).angle))
        if loop and n > 4:
            dlast = loc[-2].rotation_difference(loc[-1]) if not res.get("seam_dup") else loc[-2].rotation_difference(loc[0])
            dfirst = loc[0].rotation_difference(loc[1])
            a2.append(math.degrees(dlast.rotation_difference(dfirst).angle))
        if not a2:
            continue
        a2 = [min(x, 360.0 - x) for x in a2]
        med = sorted(a2)[len(a2) // 2]
        mx = max(a2)
        if mx > 4.0 and mx > 6.0 * max(med, 0.3):
            pops.append((round(mx, 1), b, a2.index(mx) + 1))
    pops.sort(reverse=True)
    res["pops"] = pops[:6]
    if pops:
        flag("pops", min(10, pops[0][0] / 3.0), "pop %.1f deg/frame^2 at %s frame %d (+%d bones)" % (pops[0][0], pops[0][1], pops[0][2], len(pops) - 1))

    # --- joints: hyperextension and locked arms ---
    hyper, locked = {}, {}
    for s in "lr":
        for up, lo, end, kind in (("upperarm", "lowerarm", "hand", "elbow"), ("thigh", "calf", "foot", "knee")):
            u, l, e = up + "_" + s, lo + "_" + s, end + "_" + s
            worst, lk = 0.0, 0
            for i in range(n):
                a, k, w = P[u][i], P[l][i], P[e][i]
                inner = 180.0 - ang(k - a, w - k)
                if inner > 176.0:
                    lk += 1
                # the forward of the upper bone (rest: knee forward -Y; elbow: front of the arm, the palm side when
                # the arm hangs: the bend goes toward where the rest pose's forearm would fold)
                fwd = rest["bendaxis_" + kind + "_" + s]
                R = J[i][u].to_3x3()
                f = (R @ fwd).normalized()
                line = (w - a)
                if line.length < 1e-6:
                    continue
                ld = line.normalized()
                off = (k - a) - ld * (k - a).dot(ld)
                # knee: should sit forward of the hip-ankle line; elbow: behind (outside) the shoulder-wrist line
                d = off.dot(f) * (1.0 if kind == "knee" else -1.0)
                if d < 0:
                    deg = math.degrees(math.asin(min(1.0, -d / max(1e-6, (k - a).length))))
                    worst = max(worst, deg)
            hyper[kind + "_" + s] = round(worst, 1)
            locked[kind + "_" + s] = round(lk / n, 2)
    res["hyperext_deg"] = hyper
    res["locked_share"] = locked
    for k, v in hyper.items():
        if v > 4.0:
            flag("hyperext", min(10, v / 2.5), "%s bent backward %.0f deg" % (k, v))
    for s in "lr":
        if locked["elbow_" + s] > 0.5 and name not in ("SwimFwd", "SwimIdle", "PC_Stretch"):
            flag("locked", 2.0, "elbow_%s locked straight %.0f%% of frames" % (s, locked["elbow_" + s] * 100))

    # --- fingers ---
    flat, back = {}, {}
    for s in "lr":
        fl, bk, fist = 0, 0.0, 0
        for i in range(0, n, 2):
            fb = finger_bends(J[i], s, T[i])
            total = [sum(max(0.0, x) for x in fb[f]) for f in FINGERS]
            if max(total) < 12.0:
                fl += 1
            if sum(total) / 4.0 > 200.0:
                fist += 1
            bk = max(bk, max(-min(fb[f]) for f in FINGERS))
        flat[s] = round(fl / len(range(0, n, 2)), 2)
        res.setdefault("fist_share", {})[s] = round(fist / len(range(0, n, 2)), 2)
        back[s] = round(bk, 1)
    res["paddle_share"] = flat
    res["finger_back_deg"] = back
    for s in "lr":
        if flat[s] > 0.3:
            flag("fingers", 2.0 + 3.0 * flat[s], "hand_%s flat (paddle) in %.0f%% of frames" % (s, flat[s] * 100))
        if res["fist_share"][s] > 0.3:
            flag("fingers", 3.0 + 3.0 * res["fist_share"][s], "hand_%s clenched into a crumpled fist (>200 deg a finger) in %.0f%% of frames" % (s, res["fist_share"][s] * 100))
        if back[s] > 15.0:
            flag("fingers", min(10, back[s] / 6.0), "hand_%s a finger bent backward %.0f deg" % (s, back[s]))

    # --- stance ---
    if name in STANDING:
        ac, al, to = [], [], []
        for i in range(n):
            fl, fr = P["foot_l"][i], P["foot_r"][i]
            ac.append(abs(fl.x - fr.x) * 100)
            al.append(abs(fl.y - fr.y) * 100)
            for s in "lr":
                d = P["ball_" + s][i] - P["foot_" + s][i]
                d.z = 0
                out = d.x if s == "l" else -d.x
                to.append(math.degrees(math.atan2(out, -d.y)))
        res["stance_across_cm"] = round(sum(ac) / n, 1)
        res["stance_along_cm"] = round(sum(al) / n, 1)
        res["toe_out_deg"] = round(sum(to) / len(to), 1)
        if res["stance_across_cm"] > 32 or res["stance_across_cm"] < 8:
            flag("stance", 3.0, "ankles %.0f cm apart across" % res["stance_across_cm"])
        if res["stance_along_cm"] > 20:
            flag("stance", 3.0, "ankles %.0f cm apart front-back (lunge)" % res["stance_along_cm"])
        if res["toe_out_deg"] > 25 or res["toe_out_deg"] < -5:
            flag("stance", 2.0, "toe-out %.0f deg" % res["toe_out_deg"])

    # --- shrug: clavicle elevation in the chest's frame against rest ---
    sh = {}
    for s in "lr":
        worst = 0.0
        for i in range(0, n, 2):
            ch = J[i]["spine_03"].to_3x3().inverted()
            d = (ch @ (P["upperarm_" + s][i] - P["clavicle_" + s][i])).normalized()
            r = rest["clav_" + s]
            elev = math.degrees(math.asin(max(-1, min(1, d.z)))) - math.degrees(math.asin(max(-1, min(1, r.z))))
            worst = max(worst, elev)
        sh[s] = round(worst, 1)
    res["shrug_deg"] = sh
    for s in "lr":
        if sh[s] > 20.0 and name not in ("PC_Stretch",):
            flag("shrug", min(10, (sh[s] - 20) / 3 + 2), "clavicle_%s raised %.0f deg" % (s, sh[s]))

    # --- drift ---
    if name in STANDING or name in SEATED:
        xs = [p.x for p in P["pelvis"]]
        ys = [p.y for p in P["pelvis"]]
        rng = math.hypot(max(xs) - min(xs), max(ys) - min(ys)) * 100
        res["pelvis_range_cm"] = round(rng, 1)
        net = (P["pelvis"][-1] - P["pelvis"][0]).length * 100
        res["pelvis_net_cm"] = round(net, 2)
        if rng > 8.0:
            flag("drift", min(10, rng / 4), "pelvis wanders %.0f cm over the floor" % rng)
    return res


def clip_check(body_obj, arm, name, act, step):
    """Self-penetration over the clip (every step frames): deepest per (probe, obstacle) pair and in how many frames."""
    n = frame_count(act)
    set_action(arm, act)
    sc = bpy.context.scene
    body = clip_check.body
    deep = {}
    frames = {}
    for i in range(0, n, step):
        sc.frame_set(i + 1)
        bpy.context.view_layer.update()
        for k, v in body.check().items():
            if v > deep.get(k, (0, 0))[0]:
                deep[k] = (v, i + 1)
            if v > 2.0:
                frames[k] = frames.get(k, 0) + 1
    m = len(range(0, n, step))
    out = {}
    for k, (v, f) in deep.items():
        if v > 0.5:
            out["%s>%s" % k] = {"cm": round(v, 1), "frame": f, "share": round(frames.get(k, 0) / m, 2)}
    return out


def sheet(arm, body, name, act, out_dir):
    """8 moments of the clip, front and side, on the body (workbench), one png per view row; joined by the caller."""
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"
    sc.display.shading.light = "STUDIO"
    sc.display.shading.color_type = "MATERIAL"
    sc.render.resolution_x, sc.render.resolution_y = 260, 380
    sc.render.film_transparent = False
    if "cam" not in bpy.data.objects:
        cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
        cam.data.type = "ORTHO"
        sc.collection.objects.link(cam)
        sc.camera = cam
        # a floor line
        me = bpy.data.meshes.new("floor")
        me.from_pydata([(-1.5, -1.5, 0), (1.5, -1.5, 0), (1.5, 1.5, 0), (-1.5, 1.5, 0)], [], [(0, 1, 2, 3)])
        fl = bpy.data.objects.new("floor", me)
        sc.collection.objects.link(fl)
    cam = bpy.data.objects["cam"]
    n = frame_count(act)
    set_action(arm, act)
    lying = name in ("LieDown", "Sleep", "GetUp")
    files = []
    for view, yaw in (("front", 20.0), ("side", 90.0)):
        y = math.radians(yaw)
        cx, cy, cz = (0.0, -0.4, 0.75) if lying else (0.0, 0.0, 0.92)
        cam.data.ortho_scale = 2.6 if lying else 2.1
        cam.location = (cx + 5 * math.sin(y), cy - 5 * math.cos(y), cz)
        cam.rotation_euler = (math.radians(90), 0, y)
        for j in range(8):
            f = 1 + int(round((n - 1) * j / 7))
            sc.frame_set(f)
            p = os.path.join(out_dir, "_%s_%s_%d.png" % (name, view, j))
            sc.render.filepath = p
            bpy.ops.render.render(write_still=True)
            files.append((view, j, f, p))
    return files


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []

    def opt(k, d=None):
        return argv[argv.index(k) + 1] if k in argv else d
    cfg = json.load(open(os.path.join(HERE, "clips.json")))
    glb = resolve(opt("--glb", "Saved/LifeAnims/life_anims.glb"))
    out = resolve(opt("--out", "Saved/LifeAnims/audit"))
    tag = opt("--tag", "now")
    sheets = opt("--sheets", "fail")
    only = opt("--only")
    only = set(only.split(",")) if only else None
    os.makedirs(out, exist_ok=True)
    # walking clips judged against their own belt (clips.json "walk": true with "belt" m/s)
    for n, c in cfg["clips"].items():
        if c.get("walk") and c.get("belt") and n not in MOVING:
            MOVING[n] = float(c["belt"])
    kind = opt("--body", "adult")
    standin = "--standin" in argv or "--body" in argv
    arm, body_obj, clips_arm, acts = load(None if standin else resolve(cfg["target"]), glb, opt("--prefix", "Life_"), kind)
    log("%s body, %d clips from %s" % ("stand-in (%s)" % kind if standin else cfg["target"], len(acts),
                                       os.path.relpath(glb, ROOT)))
    rest = {}
    for b in ("foot_l", "foot_r", "ball_l", "ball_r"):
        rest[b] = arm.data.bones[b].head_local.z
    for s in "lr":
        f, b = arm.data.bones["foot_" + s], arm.data.bones["ball_" + s]
        heel = Vector((f.head_local.x, f.head_local.y + 0.045, 0.0))
        rest["sole_heel_" + s] = f.matrix_local.inverted() @ heel
        rest["sole_ball_" + s] = b.matrix_local.inverted() @ Vector((b.head_local.x, b.head_local.y, 0.0))
        rest["sole_toe_" + s] = b.matrix_local.inverted() @ Vector((b.tail_local.x, b.tail_local.y, 0.0))
    for s in "lr":
        # knee: rest forward (-Y) in the thigh's own frame; elbow: the side the forearm folds to. The T-pose's
        # forearm folds forward (-Y) toward the chest: the elbow pokes out behind (+Y in rest)
        for up, kind in (("thigh", "knee"), ("upperarm", "elbow")):
            R = arm.data.bones[up + "_" + s].matrix_local.to_3x3()
            rest["bendaxis_%s_%s" % (kind, s)] = (R.inverted() @ Vector((0, -1, 0))).normalized()
        R = arm.data.bones["spine_03"].matrix_local.to_3x3()
        d = arm.data.bones["upperarm_" + s].head_local - arm.data.bones["clavicle_" + s].head_local
        rest["clav_" + s] = (R.inverted() @ d).normalized()
    clip_check.body = Body(body_obj, arm)
    names = [n for n in acts if (not only or n in only)]
    order = list(cfg["clips"].keys())
    names.sort(key=lambda n: order.index(n) if n in order else 999)
    report = {}
    for name in names:
        act = acts[name]
        r = audit(arm, body_obj, name, act, rest)
        cc = clip_check(body_obj, arm, name, act, 2 if frame_count(act) < 150 else 4)
        r["clip"] = cc
        ok = TOUCH_OK.get(name, 1.5)
        for k, v in sorted(cc.items(), key=lambda kv: -kv[1]["cm"]):
            if v["cm"] > ok and v["share"] > 0.0:
                r["defects"].append({"kind": "clip", "sev": round(min(10, (v["cm"] - ok) / 1.0 + 3 * v["share"]), 2),
                                     "msg": "%s %.1f cm deep (frame %d, %.0f%% of frames)" % (k, v["cm"], v["frame"], v["share"] * 100)})
        r["severity"] = round(sum(d["sev"] for d in r["defects"]), 2)
        report[name] = r
        log("%-12s sev %5.1f  %s" % (name, r["severity"], "; ".join(d["msg"] for d in r["defects"])))
    json.dump(report, open(os.path.join(out, "audit_%s.json" % tag), "w"), indent=1)
    with open(os.path.join(out, "audit_%s.md" % tag), "w") as f:
        f.write("| Clip | Sev | Defects |\n|---|---|---|\n")
        for name, r in sorted(report.items(), key=lambda kv: -kv[1]["severity"]):
            f.write("| %s | %.1f | %s |\n" % (name, r["severity"], "<br>".join(d["msg"] for d in sorted(r["defects"], key=lambda d: -d["sev"])) or "ok"))
    if sheets != "none":
        sd = os.path.join(out, "sheets_" + tag)
        os.makedirs(sd, exist_ok=True)
        idx = {}
        for name, r in report.items():
            if sheets == "all" or r["severity"] > 0:
                idx[name] = sheet(arm, body_obj, name, acts[name], sd)
        json.dump({k: [list(x) for x in v] for k, v in idx.items()}, open(os.path.join(sd, "_index.json"), "w"))
    log("wrote %s" % os.path.join(out, "audit_%s.md" % tag))


if __name__ == "__main__":
    main()
