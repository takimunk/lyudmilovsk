"""Seated idles for the townsfolk: six ways of sitting, slow loops posed on the clips' body (Guy_a) with poser.py, carried
over to A_Human_Sit_* by retarget_clips.py (clips.json source "sit"). Who sits which way is the game's choice (by age,
sex, persona, mood); these are only the clips.

    Blender -b -P blender/humans/sit_idles.py -- [--only Sit_Upright,Sit_Lean] [--standin] [--no-export]
                                                 [--preview DIR] [--loops] [--loop-step 1]

    --only      clip names (the glb then holds only those: re-run without it before the bake)
    --standin   pose on standin_rig.py's body instead of Guy_a's glb (the cloud; check only, never import that bake)
    --preview   DIR/<Clip>.png: a contact sheet, 8 moments of the loop on the four stand-in bodies (child, slim, heavy,
                old: the clip played as the game plays it, pelvis translation scaled) from three-quarters front, and
                the adult from the side; with --loops also DIR/<Clip>.webp, the four bodies side by side, looping
                (every --loop-step'th frame, at 30 / step fps). The stand-in bodies need standin_rig.py (always here).
    --no-export skip Saved/ClipSources/sit_idles.glb

    Sit_Upright  12 s  upright, knees ~90 deg, feet flat side by side, hands palms-down on the thighs; once the weight
                       goes a little onto the left buttock and back, once the right hand slides toward the knee and back
    Sit_Lean     12 s  leaning back against the backrest, the legs a little forward, the hands loosely in the lap; once
                       the right hand goes over to the left knee, rests there and comes back
    Sit_Forward  11 s  leaning forward, the forearms on the thighs near the knees, the hands loosely together between
                       the knees, the head up and looking around
    Sit_Cross    12 s  the right leg crossed over the left knee, its foot off the floor bobbing slowly, the left foot
                       flat; the hands on the top knee
    Sit_Prim     12 s  an older woman's tidy sit: knees and ankles together, the back straight, the hands folded in the
                       lap (the right over the left), small turns of the head
    Sit_Kid      10 s  a child's sit (meant for child bodies, posed on the adult): the hands on the seat's front edge
                       beside the thighs, the lower legs swinging in turn, the feet off the floor (the floor check is
                       waived for this clip ONLY), a fidgety turn of the head and the body

    Sit_<X>_Heavy  Upright, Lean, Forward, Cross, Prim again for a heavy build: posed on the same rig against
                   standin_rig's heavy body (scaled to the rig's pelvis height, as talk_clips.heavy_surface): its
                   thighs' top for the hands' height, audit_clips' proxies of its torso/thighs (carried on the rig's
                   bones) to keep the forearms off the belly (the elbow swung out) and the hands off the thighs (the
                   wrist lifted); the hands further toward the knees, the elbows out, the feet wider
    Sit_Prim_Old   Sit_Prim with the folded hands 2.8 cm higher: an old body's shorter spine lowers the shoulders and
                   so the hands into its thighs (the plain clip would hover them ~5 cm over an adult's lap)

The chair is the house's (seat_anims.py, sit_pc.py): the actor origin on the floor under the seat's centre, facing -Y,
seat top 0.47 m, the seat's front edge 0.22 m ahead, a backrest at its back edge (0.22 m behind) 0.40 m tall, tilted
back 10 deg. The pelvis is the shared seated pelvis (0, -0.01, 0.567) of SitIdle/SitDown/StandUp (and sit_pc's), the
ankles where sit_pc's are (0.12 m out, 0.44 m ahead), so a 0.7 s cross-fade from SitDown into any of these loops and out
of them into StandUp shows no jump: each loop starts and ends on its own base pose with the pelvis within ~1.5 cm of
that point and (but for Sit_Cross's top foot and Sit_Kid's) the feet within a few cm of those spots.

Every motion is a periodic function of the loop's time (calm_idles.wave / pkeys), so the last frame is the first's pose
with the same velocity. Planted feet: the ankle fixed, the sole flat at the rest ankle height, the knee by IK with the
thigh rolled so the knee folds as a hinge. Hands rest ON the thighs/lap/knees: their height comes from the thigh's own
surface measured on the body's mesh (the 95th percentile of its front at that point along the bone, the seated thigh's
top) plus a clearance, so a heavier body played with the same clip sinks them less than it would. Lengths are measured
on the rig (no stand-in numbers). Blender character space: faces -Y, its left is +X, up +Z; metres. In place, 30 fps.
"""
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import poser  # noqa: E402
from poser import X, Y, Z, FPS, ROOT, Poser  # noqa: E402
from calm_idles import wave, pkeys, rot, set_rot, trunk, breathe, shoulders, head_to, arm_ik, measure  # noqa: E402

PREFIX = "Seat_"                              # actions Seat_Sit_<Name> (clips.json source "sit")
TAU = 2 * math.pi
SEAT = 0.47
SEAT_FRONT, SEAT_HALF = -0.22, 0.22
PELVIS = Vector((0.0, -0.01, 0.567))          # the shared seated pelvis (SitIdle/SitDown/StandUp, sit_pc.py)
FEET = (0.12, -0.44)                          # the ankles' spots: out, ahead (sit_pc.py)
BACK_Y, BACK_H, BACK_TILT = 0.22, 0.40, 10.0  # the backrest: its foot at the seat's back edge, tall, tilted back (deg)
LEAN_PELVIS = -16.0                            # deg: Sit_Lean's pelvis rolled back onto the sacrum
ELBOW_U = 0.80                                # Sit_Forward: the elbows this far along the thighs to the knees
FWD_PELVIS = 22.0                             # deg: Sit_Forward's pelvis tipped forward over the hips
CLEAR = 0.013                                 # a resting forearm over the surface it rests on (m)
FORE_CLEAR = 0.02                             # a forearm resting on a thigh
HAND_CLEAR = 0.025                            # a resting palm over a thigh: the same clip sinks it ~2 cm into a heavy
                                              # or an old body's thighs (audit_clips.py --body heavy|old)
FWD_ELBOW_U = {False: ELBOW_U, True: 0.86}     # Sit_Forward's elbows along the thighs (a heavy build's nearer the knees)
LEAN_HEAVY_U, LEAN_HEAVY_OUT = 0.50, 0.05       # Sit_Lean_Heavy's hands: along the thighs, out on their outer top
HEAVY_FEET = 0.035                            # a heavy build's feet this much further out (m), its knees out over them
# the resting left hand higher: an old body's shorter spine lowers the shoulders (and so the hands, by local turns) ~2 cm
# toward the thighs. Sit_Cross takes it in the shared clip (the hands on the knee still touch on the adult); Sit_Prim's
# folded hands would hover ~5 cm over an adult's lap, so it has a Sit_Prim_Old variant instead
OLD_LIFT = {"Sit_Cross": 0.010, "Sit_Prim": 0.028}
RELAX = {"index": 14.0, "middle": 18.0, "ring": 22.0, "pinky": 26.0}


def log(m):
    print("SIT " + m, flush=True)


def lerp(a, b, t):
    return a + (b - a) * t


# ---------------------------------------------------------------------------------------------- the body

class Body:
    """Lengths, rest joints, rest bone orientations and the thighs' surface, measured on the rig and its mesh."""

    def __init__(self, p):
        p.reset()
        self.p = p
        arm = p.arm
        bones = arm.data.bones
        self.rest_q = {b.name: b.matrix_local.to_quaternion() for b in bones}
        self.ankle = {s: p.head("foot_" + s) for s in "lr"}
        self.ball = {s: p.head("ball_" + s) for s in "lr"}
        self.thigh = (p.head("calf_l") - p.head("thigh_l")).length
        self.shin = (p.head("foot_l") - p.head("calf_l")).length
        self.upper = (p.head("lowerarm_l") - p.head("upperarm_l")).length
        self.fore = (p.head("hand_l") - p.head("lowerarm_l")).length
        self.hand = (p.head("middle_01_l") - p.head("hand_l")).length
        self.pelvis = p.head("pelvis")
        self.toe0 = {}
        for s, sign in (("l", 1), ("r", -1)):
            d = self.ball[s] - self.ankle[s]
            self.toe0[s] = math.degrees(math.atan2(sign * d.x, -d.y))
        # the thighs' front (the seated thigh's top) and outer side, per tenth along the bone; the palm's half
        # thickness and the forearm's radius: the 95th percentile of the rest mesh around the bone
        body = max((o for o in bpy.data.objects if o.type == "MESH" and o.parent == arm), key=lambda o: len(o.data.vertices))
        gi = {g.index: g.name for g in body.vertex_groups}
        owned = {}
        for v in body.data.vertices:
            best, w = None, 0.0
            for g in v.groups:
                if g.weight > w:
                    best, w = gi.get(g.group), g.weight
            if best:
                owned.setdefault(best, []).append(body.matrix_world @ v.co)

        def pc(v, f):
            v = sorted(v)
            return v[min(len(v) - 1, int(len(v) * f))] if v else 0.0
        from mathutils.bvhtree import BVHTree
        bvh = BVHTree.FromObject(body, bpy.context.evaluated_depsgraph_get())
        self.front = thigh_fronts(bvh, {s: (p.head("thigh_" + s), p.head("calf_" + s)) for s in "lr"})
        self.palm_half, self.fore_r = hand_sizes(owned, {n: p.head(n) for n in ("hand_l", "lowerarm_l")})
        self.surf = None                                         # the heavy build's proxies (a _Heavy variant)
        self.heavy = False
        self.old = False                                         # posing the _Old variant
        log("leg %.3f+%.3f, arm %.3f+%.3f, hand %.3f, pelvis %.3f, ankle %.3f, thigh top r %.3f..%.3f, palm %.3f, "
            "forearm r %.3f" % (self.thigh, self.shin, self.upper, self.fore, self.hand, self.pelvis.z, self.ankle["l"].z,
                                self.front["l"][1], self.front["l"][8], self.palm_half, self.fore_r))

    def wear(self, sf):
        """Pose against another build's surface (None: the rig's own): its thighs' front, palm, forearm, proxies."""
        if not hasattr(self, "own"):
            self.own = (self.front, self.palm_half, self.fore_r)
        if sf is None:
            self.front, self.palm_half, self.fore_r = self.own
            self.surf, self.heavy = None, False
        else:
            self.front, self.palm_half, self.fore_r = sf["front"], sf["palm_half"], sf["fore_r"]
            self.surf, self.heavy = sf["proxy"], True

    def thigh_top(self, s, u, lift=0.0):
        """The seated thigh's top surface `u` (0 hip .. 1 knee) along the thigh as posed now, `lift` m above it."""
        h, k = self.p.head("thigh_" + s), self.p.head("calf_" + s)
        ax = (k - h).normalized()
        up = Vector((0, 0, 1)) - ax * ax.z
        up.normalize()
        i = min(9, max(0, int(u * 10)))
        return h + (k - h) * u + up * (self.front[s][i] + lift)


def _pc(v, f):
    v = sorted(v)
    return v[min(len(v) - 1, int(len(v) * f))] if v else 0.0


def thigh_fronts(bvh, legs):
    """The thighs' front (the seated thigh's top) per tenth along the bone: a ray from the front onto the rest mesh."""
    out = {}
    for s, (h, k) in legs.items():
        ax = (k - h).normalized()
        ln = (k - h).length
        prof = []
        for i in range(10):
            c = h + ax * (ln * (i + 0.5) / 10)
            hit = bvh.ray_cast(c + Vector((0, -0.5, 0)), Vector((0, 1, 0)), 0.6)
            prof.append(c.y - hit[0].y if hit[0] is not None else 0.07)
        out[s] = prof
    return out


def hand_sizes(owned, heads):
    """The palm's half thickness and the forearm's radius: the 95th/90th percentile of the rest mesh around the bone."""
    hv = owned.get("hand_l", [])
    w0 = heads["hand_l"]
    palm = _pc([abs(q.z - w0.z) for q in hv], 0.95) if hv else 0.016
    fv = owned.get("lowerarm_l", [])
    e0, ax = heads["lowerarm_l"], (heads["hand_l"] - heads["lowerarm_l"]).normalized()
    fore = _pc([((q - e0) - ax * (q - e0).dot(ax)).length for q in fv], 0.9) if fv else 0.04
    return palm, fore


class Proxy:
    """Another build's torso and thighs as audit_clips.Body's solid proxies (per bone, 4 bins along it: an ellipse
    across), carried on the posing rig's bones: a point's depth inside them as the clip played on that build puts it
    (the same local turns). Sizes scaled to the posing rig's pelvis height."""

    def __init__(self, segs, k):
        self.segs = [(region, bone, ln * k, [(cx * k, cz * k, hx * k, hz * k) for cx, cz, hx, hz in bins])
                     for region, bone, ln, bins in segs if region != "head"]

    def depth(self, p, q, r=0.0, regions=None):
        """The deepest a ball of radius r at q goes into the proxies (m; 0 outside), and the region."""
        best, where = 0.0, None
        for region, bone, ln, bins in self.segs:
            if regions and region not in regions:
                continue
            ql = (p.arm.matrix_world @ p.pb[bone].matrix).inverted() @ Vector(q)
            if ql.y < 0.0 or ql.y >= ln:
                continue
            # between the bins' middles the ellipse is interpolated (the audit's steps would make the posing jump)
            fi = min(len(bins) - 1.0, max(0.0, ql.y / ln * len(bins) - 0.5))
            i0 = int(fi)
            i1 = min(len(bins) - 1, i0 + 1)
            cx, cz, hx, hz = (a + (c - a) * (fi - i0) for a, c in zip(bins[i0], bins[i1]))
            hx, hz = hx + r, hz + r
            e = math.sqrt(((ql.x - cx) / hx) ** 2 + ((ql.z - cz) / hz) ** 2)
            if e < 1.0:
                d = (1.0 - e) * min(hx, hz)
                if d > best:
                    best, where = d, region
        return best, where


def build_surface(b, kind="heavy"):
    """standin_rig's `kind` body (scaled to the posing rig's pelvis height, as talk_clips.heavy_surface) measured as
    Body measures the rig: its thighs' front profile, palm and forearm, and audit_clips' proxies of its torso/thighs."""
    import standin_rig
    import audit_clips
    before = set(bpy.data.objects)
    arm = standin_rig.build(kind)
    bpy.context.view_layer.update()
    k = b.pelvis.z / standin_rig.J["pelvis"][2]
    mesh = max((o for o in bpy.data.objects if o.type == "MESH" and o.parent == arm), key=lambda o: len(o.data.vertices))
    from mathutils.bvhtree import BVHTree
    bvh = BVHTree.FromObject(mesh, bpy.context.evaluated_depsgraph_get())
    hd = {bn.name: arm.matrix_world @ bn.head_local for bn in arm.data.bones}
    front = thigh_fronts(bvh, {s: (hd["thigh_" + s], hd["calf_" + s]) for s in "lr"})
    gi = {g.index: g.name for g in mesh.vertex_groups}
    owned = {}
    for v in mesh.data.vertices:
        best, w = None, 0.0
        for g in v.groups:
            if g.weight > w:
                best, w = gi.get(g.group), g.weight
        if best:
            owned.setdefault(best, []).append(mesh.matrix_world @ v.co)
    palm, fore = hand_sizes(owned, hd)
    proxy = Proxy(audit_clips.Body(mesh, arm).segs, k)
    for o in set(bpy.data.objects) - before:
        bpy.data.objects.remove(o, do_unlink=True)
    sf = {"front": {s: [v * k for v in front[s]] for s in "lr"}, "palm_half": palm * k, "fore_r": fore * k,
          "proxy": proxy}
    log("the %s build's surface (x%.3f): thigh top %.3f..%.3f, palm %.3f, forearm r %.3f" % (
        kind, k, sf["front"]["l"][1], sf["front"]["l"][8], sf["palm_half"], sf["fore_r"]))
    return sf


BUILD_CLEAR = (0.014, 0.012)                  # posing against a heavy build: the forearm kept this far off its torso,
                                              # the hand off its thighs (the proxies are a few mm thinner than the skin)


def arm_depth(p, b, s, extra=(0.0, 0.0)):
    """How deep the forearm and the hand go into the worn build's proxies (m): (forearm into the torso, hand or
    forearm into the thighs); `extra` inflates the arm for each."""
    if b.surf is None:
        return 0.0, 0.0
    e, w, m = p.head("lowerarm_" + s), p.head("hand_" + s), p.head("middle_01_" + s)
    tip = p.arm.matrix_world @ p.pb["middle_03_" + s].tail
    tips = [p.arm.matrix_world @ p.pb[f + "_03_" + s].tail for f in ("thumb", "index", "pinky")]
    knuck = [p.head(f + "_01_" + s) for f in ("index", "pinky")]
    fore = [e.lerp(w, f) for f in (0.15, 0.35, 0.55, 0.75, 0.95)]
    a, c = extra
    torso = max(b.surf.depth(p, q, b.fore_r * 0.9 + a, ("torso",))[0] for q in fore)
    torso = max(torso, max(b.surf.depth(p, q, b.palm_half + a, ("torso",))[0] for q in (w, m)))
    th = max(b.surf.depth(p, q, b.fore_r * 0.9 + c, ("thigh_l", "thigh_r"))[0] for q in fore[2:])
    th = max(th, max(b.surf.depth(p, q, b.palm_half + c, ("thigh_l", "thigh_r"))[0] for q in [w, w.lerp(m, 0.5), m, tip] + tips + knuck))
    return torso, th


# ---------------------------------------------------------------------------------------------- the seated body

def heavy_knees(b):
    """A heavy build's knees a little out over the wider feet (None: the default)."""
    if not b.heavy:
        return None
    return {s: Vector((sign * 0.22, -1.0, 0.45)) for s, sign in (("l", 1), ("r", -1))}


def leg_ik(p, s, ankle, knee_dir):
    """Two-bone IK for a leg (the knee toward knee_dir from the hip-ankle line), then the thigh rolled about its own
    length so the knee folds as a hinge: the calf in the plane of the thigh's back (its rest +Y), never twisted."""
    th, ca, ft = "thigh_" + s, "calf_" + s, "foot_" + s
    p.ik(th, ca, ft, ankle, knee_dir)
    h, k = p.head(th), p.head(ca)
    ax = (k - h).normalized()
    n = Vector(ankle) - k
    n = n - ax * n.dot(ax)
    R = p.pb[th].matrix.to_3x3() @ p.arm.data.bones[th].matrix_local.to_3x3().inverted()
    f = R @ Vector((0, 1, 0))                                  # the thigh's back: where the calf folds to
    f = f - ax * f.dot(ax)
    if n.length > 1e-4 and f.length > 1e-4:
        a = math.degrees(f.angle(n))
        if f.cross(n).dot(ax) < 0:
            a = -a
        p.turn(th, a, ax)
        p.aim(ca, ft, Vector(ankle) - p.head(ca))


def plant(b, s, x, y, toe=8.0, heel=0.0, pitch=0.0):
    """A foot's (ankle, foot rotation, ball rotation): the ankle at (x, y), the foot turned out `toe` deg; heel lifts
    it that many deg about the ball (the ball stays down); pitch tips the whole foot toes-down about the ankle (a
    foot in the air)."""
    sign = 1 if s == "l" else -1
    R = rot(sign * (toe - b.toe0[s]), Z)
    a0 = Vector((x, y, b.ankle[s].z))
    ball = a0 + R @ (b.ball[s] - b.ankle[s])
    Rh = rot(heel, R @ X)
    ankle = ball + Rh @ R @ (b.ankle[s] - b.ball[s])
    Rp = rot(pitch, R @ X)
    return ankle, (Rp @ Rh @ R).to_quaternion(), (Rp @ R).to_quaternion()


def seat(p, b, feet, dx=0.0, dy=0.0, dz=0.0, pitch=0.0, roll=0.0, yaw=0.0, knees=None):
    """The pelvis at the seated point (+ dx, dy, dz: a shift of the weight), tipped `pitch` deg (+ forward, - rolled
    back onto the sacrum), rolled (+ drops the left hip) and yawed (+ to the left); the legs to `feet`
    {side: (ankle, foot rot, ball rot)} with the knees toward knees[side] (a world direction; default forward, up)."""
    p.reset()
    for s in "lr":                                              # start the IK near the seated pose
        p.turn("thigh_" + s, -88, X)
        p.turn("calf_" + s, 86, X)
    p.place("pelvis", PELVIS + Vector((dx, dy, dz)))
    p.turn("pelvis", pitch, X)
    p.turn("pelvis", roll, Y)
    p.turn("pelvis", yaw, Z)
    for s, sign in (("l", 1), ("r", -1)):
        ankle, qf, qb = feet[s]
        kd = (knees or {}).get(s, Vector((sign * 0.08, -1.0, 0.45)))
        leg_ik(p, s, ankle, kd)
        set_rot(p, "foot_" + s, qf @ b.rest_q["foot_" + s])
        set_rot(p, "ball_" + s, qb @ b.rest_q["ball_" + s])


def rest_hand(p, b, s, at, fing, palm, pole, curl=None, thumb=12.0, share=0.5, clear=HAND_CLEAR):
    """A hand resting with its palm's middle at `at` (a point ON the surface, the palm's thickness added along -palm),
    fingers along `fing`, the palm toward `palm`, the elbow toward `pole`."""
    fing, palm = Vector(fing).normalized(), Vector(palm).normalized()
    fing = (fing - palm * fing.dot(palm)).normalized()
    wrist = Vector(at) - fing * (b.hand * 0.55) - palm * (b.palm_half + clear)
    # never at the arm's full stretch: eased onto 98.5% of its reach (the elbow keeps ~20 deg), not stopped at it
    sh = p.head("upperarm_" + s)
    d, full = (wrist - sh).length, b.upper + b.fore
    r0, r1 = 0.93 * full, 0.985 * full
    if d > r0:
        wrist = sh + (wrist - sh).normalized() * (r0 + (r1 - r0) * math.tanh((d - r0) / (r1 - r0)))

    def pose(wrist, pole):
        arm_ik(p, s, wrist, pole)
        p.hand(s, fing, palm, share)
        p.curl(s, curl or RELAX, thumb=thumb)
    pole = Vector(pole).normalized()
    pose(wrist, pole)
    clear_build(p, b, s, wrist, pole, pose)


def clear_build(p, b, s, wrist, pole, pose, margin=0.002, tries=20):
    """Posing against another build (b.surf): the elbow swung out while the forearm is in its belly, the wrist lifted
    while the hand is in its thighs (smooth in the inputs: the same steps every frame, the amounts from the depths)."""
    if b.surf is None:
        return
    sign = 1 if s == "l" else -1
    out = Vector((sign, 0.0, 0.0))
    # the steps are continuous in the depths (zero at the margin), so the corrected pose moves smoothly frame to frame
    for _ in range(tries):
        torso, th = arm_depth(p, b, s, BUILD_CLEAR)
        dt, dh = max(0.0, torso - margin), max(0.0, th - margin)
        if dt < 2e-4 and dh < 2e-4:
            return
        wrist = wrist + Vector((0, 0, 1.2 * dh)) + out * (0.4 * dt)
        pole = (pole + out * (2.0 * dt / 0.05)).normalized()
        pose(wrist, pole)


def chest_fwd(p, b):
    """The chest's forward (horizontal) and left."""
    m = (p.arm.matrix_world @ p.pb["spine_03"].matrix).to_3x3() @ b.rest_q["spine_03"].to_matrix().inverted()
    f = m @ Vector((0, -1, 0))
    f.z = 0
    f.normalize()
    return f, Vector((-f.y, f.x, 0.0))


def back_gap(p, b):
    """How far the back is in front of the backrest (m, - into it): the torso's skin (the posed mesh's spine
    vertices) against the backrest's plane, below its top."""
    n = Vector((0.0, -math.cos(math.radians(BACK_TILT)), math.sin(math.radians(BACK_TILT))))   # the plane's front
    o = Vector((0.0, BACK_Y, SEAT))
    dg = bpy.context.evaluated_depsgraph_get()
    ev = b.body.evaluated_get(dg)
    me = ev.to_mesh()
    mw = b.body.matrix_world
    g = 1.0
    for i in b.back_verts:
        q = mw @ me.vertices[i].co
        if SEAT + 0.08 < q.z < SEAT + BACK_H:
            g = min(g, (q - o).dot(n))
    ev.to_mesh_clear()
    return g


# ---------------------------------------------------------------------------------------------- the clips

CLIPS = {}


def clip(name, T, heavy=False, old=False):
    """heavy: also a <name>_Heavy variant, posed against a heavy build's surface (b.heavy, b.surf); old: also a
    <name>_Old variant (b.old) for an old body's lower shoulders."""
    def deco(fn):
        CLIPS[name] = (fn, T, heavy, old)
        return fn
    return deco


def std_feet(b, x=FEET[0], y=FEET[1], toe=8.0, heel=(0.0, 0.0), dy=(0.0, 0.0), dx=(0.0, 0.0)):
    return {s: plant(b, s, sign * x + dx[i], y + dy[i], toe, heel[i]) for i, (s, sign) in enumerate((("l", 1), ("r", -1)))}


@clip("Sit_Upright", 12.0, heavy=True)
def sit_upright(p, b, t, T):
    # the weight: once onto the left buttock (the right hip lifts a hair), back
    H = b.heavy
    w = pkeys(t, T, [(0.0, 0.0), (3.0, 0.0), (4.0, 1.0), (6.2, 0.9), (7.3, 0.0)])
    br = wave(t, T, 3, 0.15)
    seat(p, b, std_feet(b, x=FEET[0] + (HEAVY_FEET if H else 0.0), heel=(0.0, 2.0 * w), toe=12.0 if H else 8.0),
         dx=0.008 * w, roll=-2.5 * w, yaw=1.0 * w, pitch=1.0 + 0.4 * wave(t, T, 1, 0.2), knees=heavy_knees(b))
    trunk(p, pitch=2.0 + 0.5 * wave(t, T, 2, 0.3), roll=3.2 * w, yaw=-1.0 * w + 0.8 * wave(t, T, 1, 0.7))
    breathe(p, br)
    shoulders(p, up=0.5 * w, fwd=2.0)
    head_to(p, b, yaw=4.0 * wave(t, T, 1, 0.35) + 1.5 * wave(t, T, 3, 0.1), pitch=3.0 + 1.5 * wave(t, T, 2, 0.6),
            roll=-1.0 * w)
    # the hands on the thighs; once the right one slides toward the knee, its fingers lifting, and back
    slide = pkeys(t, T, [(0.0, 0.0), (8.0, 0.0), (8.8, 1.0), (9.9, 1.0), (10.9, 0.0)])
    tap = pkeys(t, T, [(0.0, 0.0), (9.0, 0.0), (9.25, 1.0), (9.5, 0.0), (9.7, 1.0), (9.95, 0.0)])
    for s, sign in (("l", 1), ("r", -1)):
        # a heavy build: the hands further toward the knees, the elbows out (the forearms clear of the belly)
        u = (0.76 if H else 0.66) + ((0.10 if H else 0.14) * slide if s == "r" else 0.0) + \
            0.01 * wave(t, T, 1, 0.3 if s == "l" else 0.8)
        at = b.thigh_top(s, u) + Vector((sign * (0.022 if H else 0.012), 0.0, 0.0))
        fing = Vector((-sign * (0.22 if H else 0.10), -1.0, -0.12))
        curl = {k: v - (12.0 * tap if s == "r" and k in ("index", "middle") else 0.0) for k, v in RELAX.items()}
        rest_hand(p, b, s, at, fing, (0, 0, -1), (sign * 1.0, 0.2, -0.15) if H else (sign * 0.9, 0.5, -0.2), curl=curl)


@clip("Sit_Lean", 12.0, heavy=True)
def sit_lean(p, b, t, T):
    if b.heavy:
        return sit_lean_heavy(p, b, t, T)
    reach = pkeys(t, T, [(0.0, 0.0), (5.0, 0.0), (6.1, 1.0), (8.4, 1.0), (9.6, 0.0)])     # the right hand to the left knee
    br = wave(t, T, 3, 0.4)
    feet = std_feet(b, x=FEET[0] + 0.01, y=FEET[1] - 0.06, toe=11.0, dy=(0.0, -0.015))
    seat(p, b, feet, dz=-0.005, pitch=LEAN_PELVIS, roll=-0.8 * reach, yaw=-1.0 * reach)
    trunk(p, pitch=-b.lean_back + 0.6 * wave(t, T, 1, 0.1) + 9.0 * reach, roll=1.5 * reach, yaw=4.0 * reach,
          w=(0.45, 0.35, 0.2))
    breathe(p, br, 1.2)
    shoulders(p, up=-0.5, fwd=0.5 + 5.0 * reach)
    head_to(p, b, yaw=5.0 * wave(t, T, 1, 0.6) + 4.0 * reach, pitch=6.0 + 2.0 * wave(t, T, 2, 0.2) + 6.0 * reach,
            roll=1.0 * wave(t, T, 1, 0.1))
    # hands loosely in the lap: on the thighs near the hips, the fingers in toward the middle
    al = b.thigh_top("l", 0.60)
    rest_hand(p, b, "l", al, (-0.40, -0.9, -0.12), (0.05, 0, -1), (1.0, 0.35, -0.2), curl={k: v + 6 for k, v in RELAX.items()})
    ar = b.thigh_top("r", 0.62)
    knee_l = b.thigh_top("l", 0.86) + Vector((0.01, 0.0, 0.0))
    at = ar.lerp(knee_l, reach) + Vector((0, 0, 0.05 * math.sin(math.pi * reach)))
    fr = Vector((0.40, -0.9, -0.12)).lerp(Vector((0.35, -1.0, -0.35)), reach)
    pole = Vector((-1.0, 0.35, -0.2)).lerp(Vector((-0.45, -0.5, -0.6)), reach)     # the elbow forward over the thighs
    rest_hand(p, b, "r", at, fr, (-0.05, 0, -1), pole, curl={k: v + 6 - 4 * reach for k, v in RELAX.items()})


def sit_lean_heavy(p, b, t, T):
    """Sit_Lean for a heavy build: the hands on the thighs (no lap before a belly), and the right hand goes to its own
    knee instead of across the belly to the left one."""
    reach = pkeys(t, T, [(0.0, 0.0), (5.0, 0.0), (6.1, 1.0), (8.4, 1.0), (9.6, 0.0)])
    br = wave(t, T, 3, 0.4)
    feet = std_feet(b, x=FEET[0] + 0.01 + HEAVY_FEET, y=FEET[1] - 0.06, toe=13.0, dy=(0.0, -0.015))
    seat(p, b, feet, dz=-0.005, pitch=LEAN_PELVIS, roll=-0.5 * reach, yaw=-0.6 * reach, knees=heavy_knees(b))
    trunk(p, pitch=-b.lean_back + 0.6 * wave(t, T, 1, 0.1) + 6.0 * reach, roll=0.8 * reach, yaw=-1.5 * reach,
          w=(0.45, 0.35, 0.2))
    breathe(p, br, 1.2)
    shoulders(p, up=-0.5, fwd=0.5 + 3.0 * reach)
    head_to(p, b, yaw=5.0 * wave(t, T, 1, 0.6) - 3.0 * reach, pitch=6.0 + 2.0 * wave(t, T, 2, 0.2) + 6.0 * reach,
            roll=1.0 * wave(t, T, 1, 0.1))
    # the hands on the thighs' outer top toward the hips, the forearms down the belly's sides, the elbows back and out
    al = b.thigh_top("l", LEAN_HEAVY_U) + Vector((LEAN_HEAVY_OUT, 0.0, 0.0))
    rest_hand(p, b, "l", al, (-0.2, -0.95, -0.2), (0.25, 0, -1), (1.0, 0.7, -0.3), curl={k: v + 8 for k, v in RELAX.items()})
    ar = b.thigh_top("r", LEAN_HEAVY_U) + Vector((-LEAN_HEAVY_OUT, 0.0, 0.0))
    knee_r = b.thigh_top("r", 0.86) + Vector((-0.02, 0.0, 0.0))
    at = ar.lerp(knee_r, reach) + Vector((0, 0, 0.03 * math.sin(math.pi * reach)))
    fr = Vector((0.2, -0.95, -0.2)).lerp(Vector((0.15, -1.0, -0.35)), reach)
    rest_hand(p, b, "r", at, fr, Vector((-0.25, 0, -1)).lerp(Vector((-0.05, 0, -1)), reach),
              Vector((-1.0, 0.7, -0.3)).lerp(Vector((-1.0, 0.2, -0.2)), reach), curl={k: v + 8 - 6 * reach for k, v in RELAX.items()})


@clip("Sit_Forward", 11.0, heavy=True)
def sit_forward(p, b, t, T):
    br = wave(t, T, 3, 0.7)
    YAW = [(0.0, 0.0), (1.5, 0.0), (2.6, 24.0), (4.4, 22.0), (5.4, 0.0), (6.6, -4.0), (7.6, -30.0), (8.8, -28.0),
           (9.8, 0.0)]
    hy = pkeys(t, T, YAW)
    sway = 0.18 * pkeys(t - 0.35, T, YAW)
    H = b.heavy
    feet = std_feet(b, x=FEET[0] + 0.02 + (HEAVY_FEET if H else 0.0), y=FEET[1] + 0.03, toe=14.0 if H else 12.0)
    seat(p, b, feet, dy=-0.008, pitch=FWD_PELVIS, yaw=0.1 * sway, knees=heavy_knees(b))
    trunk(p, pitch=b.lean_fwd + 0.8 * wave(t, T, 1, 0.3), yaw=0.6 * sway, w=(0.35, 0.35, 0.3))
    breathe(p, br, 1.1)
    shoulders(p, up=2.0, fwd=4.0)
    # the head up, looking about (it undoes the lean)
    head_to(p, b, yaw=hy, pitch=-8.0 + 3.0 * wave(t, T, 2, 0.4) - 0.1 * abs(hy), roll=0.06 * hy, neck=0.5)
    # forearms along the thighs' tops near the knees, the hands loosely together between the knees
    for s, sign in (("l", 1), ("r", -1)):
        # a heavy build: the elbows on the thighs' outer top near the knees, the hands out past the knees (the belly
        # between the thighs)
        el = b.thigh_top(s, FWD_ELBOW_U[H], b.fore_r + FORE_CLEAR) + Vector((sign * (0.02 if H else 0.0), 0.0, 0.0))
        mid = Vector((0.0, (p.head("calf_l").y + p.head("calf_r").y) / 2 - (0.10 if H else 0.05), 0.0))
        wr = Vector((sign * (0.075 if H else 0.052), mid.y + 0.012 * wave(t, T, 2, 0.2 if s == "l" else 0.7),
                     el.z - (0.04 if H else 0.055)))
        d = (wr - el)
        wr = el + d.normalized() * min(d.length, b.fore)
        sh = p.head("upperarm_" + s)
        pole = (el - sh) - (wr - sh).normalized() * (el - sh).dot((wr - sh).normalized())

        def pose(wr, pole, s=s, sign=sign):
            arm_ik(p, s, wr, pole)
            fd = (wr - p.head("lowerarm_" + s)).normalized()
            fing = (fd + Vector((-sign * 0.22, 0.0, -0.55))).normalized()
            p.hand(s, fing, Vector((-sign * 0.85, 0.15, -0.35)), 0.5)
            p.curl(s, {"index": 22.0, "middle": 28.0, "ring": 33.0, "pinky": 38.0}, thumb=14.0)
        pose(wr, pole)
        clear_build(p, b, s, wr, pole.normalized(), pose)


@clip("Sit_Cross", 12.0, heavy=True)
def sit_cross(p, b, t, T):
    br = wave(t, T, 3, 0.9)
    bob = wave(t, T, 9, 0.0)                                     # the top foot's slow bob, ~0.75 Hz
    bob2 = wave(t, T, 18, 0.15)
    look = pkeys(t, T, [(0.0, 0.0), (2.5, 0.0), (3.6, 14.0), (5.6, 12.0), (6.6, 0.0), (9.0, -6.0), (10.6, 0.0)])
    # the left (bottom) foot flat a little inward; the right knee on the left knee, its shin down past the left one
    H = b.heavy
    lf = plant(b, "l", FEET[0] - 0.01 + (HEAVY_FEET if H else 0.0), FEET[1], 10.0)
    # where the knees go: the left knee forward as usual; the right over it
    seat(p, b, {"l": lf, "r": plant(b, "r", -FEET[0], FEET[1], 8.0)}, dx=0.012, roll=2.0, yaw=-4.0, pitch=0.0,
         knees=heavy_knees(b))
    kl = p.head("calf_l")
    knee_r = kl + Vector((-0.01, 0.02, 0.0)) + Vector((0, 0, 1)) * (b.front["l"][9] + b.front["r"][9] * 0.9)
    hip_r = p.head("thigh_r")
    kd = knee_r - hip_r
    knee_r = hip_r + kd.normalized() * b.thigh
    sw = math.radians(4.0 * bob + 0.8 * bob2)
    shin = Vector((0.24, -0.62, -0.78)).normalized()            # forward and across: the foot ~20 cm off the floor
    shin = rot(math.degrees(sw), Vector((0.55, -0.15, 0.0)).normalized()) @ shin
    ankle_r = knee_r + shin * b.shin
    leg_ik(p, "r", ankle_r, knee_r - hip_r - (ankle_r - hip_r).normalized() * (knee_r - hip_r).dot((ankle_r - hip_r).normalized()))
    # the dangling foot: relaxed, toes down, flexing with the bob
    fdir = (shin * 0.25 + Vector((0.15, -1.0, -0.15)) * 0.75).normalized()
    p.aim("foot_r", "ball_r", fdir + Vector((0, 0, -0.25 - 0.08 * bob)))
    trunk(p, pitch=1.5 + 0.5 * wave(t, T, 1, 0.5), roll=-2.0, yaw=4.0 + 0.4 * look)
    breathe(p, br)
    shoulders(p, up=0.0, fwd=2.0)
    head_to(p, b, yaw=look + 2.0 * wave(t, T, 2, 0.3), pitch=3.0 + 1.5 * wave(t, T, 1, 0.8), roll=0.05 * look)
    # the hands on the top knee, clasped: the left over the knee's top, the right over the left's back
    # (OLD_LIFT: an old body's shorter spine lowers the shoulders and so the hands ~2 cm onto the knee; a heavy build:
    # the hands on the knee's front, the elbows out over the belly's sides)
    ktop = p.head("calf_r") + Vector((0, 0, b.front["r"][9]))
    rest_hand(p, b, "l", ktop + (Vector((0.035, -0.045, 0.0)) if H else Vector((0.03, -0.01, OLD_LIFT["Sit_Cross"]))),
              (-0.75, -0.55, -0.3), (0.05, 0.0, -1.0), (0.9, 0.3, -0.2) if H else (0.7, 0.5, -0.2),
              curl={"index": 20.0, "middle": 26.0, "ring": 30.0, "pinky": 34.0})
    r_on = p.head("hand_l") + (p.head("middle_01_l") - p.head("hand_l")) * 0.4 + Vector((-0.02, -0.03, 0.0))
    r_on.z = p.head("hand_l").z + b.palm_half
    rest_hand(p, b, "r", r_on, (0.8, -0.5, -0.3), (0.0, 0.0, -1.0), (-1.0, 0.25, -0.3) if H else (-0.7, 0.5, -0.3),
              curl={"index": 24.0, "middle": 28.0, "ring": 32.0, "pinky": 36.0}, clear=0.022)


@clip("Sit_Prim", 12.0, heavy=True, old=True)
def sit_prim(p, b, t, T):
    br = wave(t, T, 4, 0.25)
    YAW = [(0.0, 0.0), (2.0, 0.0), (2.9, 14.0), (4.6, 13.0), (5.4, 0.0), (7.6, 0.0), (8.4, -11.0), (9.8, -10.0),
           (10.6, 0.0)]
    hy = pkeys(t, T, YAW)
    H = b.heavy
    # a heavy build: the knees can't meet; the feet together-ish, the knees apart over them
    feet = {s: plant(b, s, sign * (0.10 if H else 0.055), FEET[1] + 0.03, 6.0 if H else 3.0) for s, sign in (("l", 1), ("r", -1))}
    knees = {s: Vector((sign * 0.05 if H else -sign * 0.25, -1.0, 0.45)) for s, sign in (("l", 1), ("r", -1))}
    seat(p, b, feet, dy=-0.005, pitch=2.0, knees=knees)
    trunk(p, pitch=-1.0 + 0.3 * wave(t, T, 1, 0.2), yaw=0.08 * hy)
    breathe(p, br, 0.8)
    shoulders(p, up=0.5, fwd=-1.0)
    head_to(p, b, yaw=hy + 1.0 * wave(t, T, 2, 0.6), pitch=2.0 + 1.0 * wave(t, T, 1, 0.4) - 0.05 * abs(hy),
            roll=0.08 * hy)
    # the hands folded in the lap: the left resting across both thighs, the right over it
    # (a heavy build: folded further toward the knees, the elbows out past the belly; the _Old variant: OLD_LIFT)
    u = 0.80 if H else 0.68
    l_on = (b.thigh_top("l", u) + b.thigh_top("r", u)) / 2
    l_on.z = max(b.thigh_top("l", u).z, b.thigh_top("r", u).z) + 0.004 + (OLD_LIFT["Sit_Prim"] if b.old else 0.0)
    rest_hand(p, b, "l", l_on + Vector((0.055 if H else 0.035, -0.01, 0.0)), (-1.0, -0.35, -0.02), (0.0, 0.0, -1.0),
              (1.0, 0.15, -0.2) if H else (1.0, 0.3, -0.3),
              curl={"index": 12.0, "middle": 15.0, "ring": 18.0, "pinky": 21.0}, thumb=8.0)
    r_on = p.head("hand_l") + Vector((-0.045, -0.035, 0.0))
    r_on.z = p.head("hand_l").z + b.palm_half
    rest_hand(p, b, "r", r_on, (1.0, -0.25, -0.05), (0.0, 0.0, -1.0),
              (-1.0, 0.15, -0.2) if H else (-1.0, 0.3, -0.3),
              curl={"index": 14.0, "middle": 17.0, "ring": 20.0, "pinky": 23.0}, thumb=10.0, clear=0.006)


@clip("Sit_Kid", 10.0)
def sit_kid(p, b, t, T):
    br = wave(t, T, 4, 0.5)
    k_sw = 7                                                     # swings over the loop, ~0.7 Hz
    YAW = [(0.0, 0.0), (1.4, 0.0), (1.9, 32.0), (3.0, 28.0), (3.6, 0.0), (5.6, 0.0), (6.0, -26.0), (6.5, -38.0),
           (7.5, -30.0), (8.2, 0.0)]
    hy = pkeys(t, T, YAW)
    body_yaw = 0.3 * pkeys(t - 0.2, T, YAW)
    seat(p, b, std_feet(b, x=0.10), dy=-0.005, pitch=3.0, yaw=0.15 * body_yaw)
    # the lower legs: each swinging about the knee, in turn (antiphase), the feet pointed a little
    for s, sign in (("l", 1), ("r", -1)):
        ph = 0.0 if s == "l" else 0.5
        a = 26.0 + 13.0 * wave(t, T, k_sw, ph) + 2.0 * wave(t, T, 2 * k_sw, ph + 0.1)      # deg from straight down, + forward
        knee = p.head("calf_" + s)
        hip = p.head("thigh_" + s)
        d = Vector((sign * 0.04, -math.sin(math.radians(a)), -math.cos(math.radians(a)))).normalized()
        ankle = knee + d * b.shin
        kd = knee - hip
        line = (ankle - hip).normalized()
        leg_ik(p, s, ankle, kd - line * kd.dot(line))
        # the foot hangs pointed, flicking a little further down as the swing turns back (it trails)
        p.turn("foot_" + s, 18.0 + 8.0 * max(0.0, wave(t, T, k_sw, ph + 0.2)), X)
    trunk(p, pitch=12.0 + 1.5 * wave(t, T, 2, 0.3), yaw=body_yaw * 0.7, roll=1.5 * wave(t, T, 2, 0.6))
    breathe(p, br, 0.9)
    shoulders(p, up=5.0 + 1.5 * wave(t, T, 4, 0.2), fwd=3.0)
    head_to(p, b, yaw=hy, pitch=2.0 + 4.0 * wave(t, T, 2, 0.15), roll=0.1 * hy + 2.0 * wave(t, T, 3, 0.3), neck=0.45)
    # the hands on the seat's front edge beside the thighs, the fingers curled over it
    for s, sign in (("l", 1), ("r", -1)):
        out = p.head("thigh_" + s).x + sign * (b.front[s][2] + 0.085)
        # the heel of the hand on the edge, the fingers down over its front (gripping it): the palm's middle on the
        # edge's corner, the palm facing down and back
        at = Vector((out, SEAT_FRONT + 0.01, SEAT + 0.005))
        rest_hand(p, b, s, at, (-sign * 0.10, -0.55, -0.85), (0.0, 0.55, -0.85), (sign * 0.6, 0.8, 0.0),
                  curl={"index": 30.0, "middle": 36.0, "ring": 38.0, "pinky": 40.0}, thumb=6.0)


# ---------------------------------------------------------------------------------------------- the body's fits

def fit(p, b):
    """Per rig: the back's depth behind spine_02/03, the lean back that rests the upper back on the backrest, and
    the forward lean that brings the shoulders over the elbows resting on the thighs."""
    body = max((o for o in bpy.data.objects if o.type == "MESH" and o.parent == p.arm), key=lambda o: len(o.data.vertices))
    gi = {g.index: g.name for g in body.vertex_groups}
    b.body = body
    b.back_verts = [v.index for v in body.data.vertices
                    if any(gi.get(g.group) in ("pelvis", "spine_01", "spine_02", "spine_03") and g.weight > 0.5 for g in v.groups)
                    and (body.matrix_world @ v.co).y > p.head("spine_02").y]
    feet = std_feet(b, x=FEET[0] + 0.01, y=FEET[1] - 0.06, toe=11.0)
    lo, hi = 0.0, 45.0
    for _ in range(12):
        mid = (lo + hi) / 2
        seat(p, b, feet, dz=-0.005, pitch=LEAN_PELVIS)
        trunk(p, pitch=-mid, w=(0.45, 0.35, 0.2))
        if back_gap(p, b) > 0.004:
            lo = mid
        else:
            hi = mid
    b.lean_back = lo
    fit_forward(p, b)
    log("lean back %.1f deg (to the backrest), lean forward %.1f deg" % (b.lean_back, b.lean_fwd))


def fit_forward(p, b):
    """Sit_Forward's lean: the shoulders over the elbows resting on the (worn build's) thighs."""
    H = b.heavy
    lo, hi = 0.0, 60.0
    for _ in range(14):
        mid = (lo + hi) / 2
        seat(p, b, std_feet(b, x=FEET[0] + 0.02 + (HEAVY_FEET if H else 0.0), y=FEET[1] + 0.03, toe=12.0), dy=-0.008,
             pitch=FWD_PELVIS, knees=heavy_knees(b))
        trunk(p, pitch=mid, w=(0.35, 0.35, 0.3))
        shoulders(p, up=2.0, fwd=4.0)
        el = b.thigh_top("l", FWD_ELBOW_U[H], b.fore_r + FORE_CLEAR) + Vector((0.02 if H else 0.0, 0.0, 0.0))
        if (p.head("upperarm_l") - el).length > b.upper * 0.97:
            lo = mid
        else:
            hi = mid
    b.lean_fwd = hi


# ---------------------------------------------------------------------------------------------- checks

def seated_measure(p, b):
    m = measure(p, b)
    m["pelvis"] = p.head("pelvis").copy()
    m["ankle"] = {s: p.head("foot_" + s).copy() for s in "lr"}
    m["foot_low"] = {s: min(p.head("foot_" + s).z - b.ankle[s].z, p.head("ball_" + s).z - b.ball[s].z) for s in "lr"}
    d = [arm_depth(p, b, s) for s in "lr"]
    m["build"] = (max(x[0] for x in d), max(x[1] for x in d))
    return m


# ---------------------------------------------------------------------------------------------- preview

def chair(sc, name, x, k, mat):
    """The house chair at x, scaled by k (as the game's pelvis scale puts a smaller body lower)."""
    import bmesh
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()

    def box(c, s, tilt=0.0):
        g = bmesh.ops.create_cube(bm, size=1.0)
        m = Matrix.Translation(Vector(c) * k + Vector((x, 0, 0))) @ Matrix.Rotation(math.radians(tilt), 4, "X") @ \
            Matrix.Diagonal((s[0] * k, s[1] * k, s[2] * k, 1.0))
        bmesh.ops.transform(bm, matrix=m, verts=g["verts"])
    box((0, 0, SEAT - 0.02), (0.44, 0.44, 0.04))
    tb = math.radians(BACK_TILT)
    box((0, BACK_Y + 0.015 + 0.2 * math.sin(tb), SEAT + 0.2 * math.cos(tb) + 0.01), (0.42, 0.03, BACK_H), -BACK_TILT)
    for lx in (-0.2, 0.2):
        for ly in (-0.2, 0.2):
            box((lx, ly, (SEAT - 0.04) / 2), (0.03, 0.03, SEAT - 0.04))
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat)
    o = bpy.data.objects.new(name, me)
    sc.collection.objects.link(o)
    return o


KINDS = ("child", "slim", "heavy", "old")


def preview(arm, acts, out, loops=False, step=2):
    """Plays each baked clip on the four stand-in bodies (as the game would) and renders a contact sheet and a loop."""
    from PIL import Image, ImageDraw
    import standin_rig
    import audit_clips
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"                                   # headless: no GPU, no EGL
    sc.cycles.device = "CPU"
    sc.cycles.samples = 6
    sc.cycles.use_denoising = False
    sc.render.resolution_x, sc.render.resolution_y = 880, 330
    sc.view_settings.view_transform = "Standard"
    wo = bpy.data.worlds.new("pv_w")
    wo.use_nodes = True
    wo.node_tree.nodes["Background"].inputs[0].default_value = (0.62, 0.66, 0.7, 1)
    sc.world = wo
    sun = bpy.data.objects.new("pv_sun", bpy.data.lights.new("pv_sun", "SUN"))
    sun.data.energy = 3.5
    sun.rotation_euler = (math.radians(40), math.radians(15), math.radians(-35))
    sc.collection.objects.link(sun)

    def mat(nm, col):
        m = bpy.data.materials.new(nm)
        m.use_nodes = True
        m.node_tree.nodes["Principled BSDF"].inputs[0].default_value = col + (1.0,)
        return m
    clay, wood, ground = mat("clay", (0.8, 0.58, 0.47)), mat("wood", (0.33, 0.24, 0.17)), mat("ground", (0.45, 0.42, 0.37))
    me = bpy.data.meshes.new("pv_floor")
    me.from_pydata([(-12, -12, 0), (12, -12, 0), (12, 12, 0), (-12, 12, 0)], [], [(0, 1, 2, 3)])
    me.materials.append(ground)
    sc.collection.objects.link(bpy.data.objects.new("pv_floor", me))
    # the camera: three-quarters from the front-left, orthographic; the bodies in a row across its view
    yaw = math.radians(-40.0)
    fwd = Vector((math.sin(-yaw), -math.cos(yaw), 0.0))           # toward the camera, horizontal
    right = Vector((-fwd.y, fwd.x, 0.0))                         # the camera's right
    cam = bpy.data.objects.new("pv_cam", bpy.data.cameras.new("pv_cam"))
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = 4.4
    sc.collection.objects.link(cam)
    sc.camera = cam
    rigs = []
    gap = 1.05
    for i, kind in enumerate(KINDS):
        before = set(bpy.data.objects)
        a = standin_rig.build(kind)
        off = right * ((i - 1.5) * gap)
        a.location = off
        for o in set(bpy.data.objects) - before:
            if o.type == "MESH":
                o.data.materials.clear()
                o.data.materials.append(clay)
        k = standin_rig.pelvis_scale(kind)
        ch = chair(sc, "chair_" + kind, 0.0, k, wood)
        ch.location = off
        a.animation_data_create()
        rigs.append((kind, a, k))
    # the posing body (the adult) aside, for the side row
    arm.location = (0.0, 6.0, 0.0)
    for o in bpy.data.objects:
        if o.type == "MESH" and o.parent == arm:
            o.data.materials.clear()
            o.data.materials.append(clay)
    ch = chair(sc, "chair_adult", 0.0, 1.0, wood)
    ch.location = (0.0, 6.0, 0.0)
    W, H = sc.render.resolution_x, sc.render.resolution_y

    def front_cam():
        cam.data.ortho_scale = 4.4
        sc.render.resolution_x, sc.render.resolution_y = 880, 330
        c = Vector((0.0, 0.0, 0.62))
        cam.location = c + fwd * 6.0 + Vector((0, 0, 2.2))
        cam.rotation_euler = (c - cam.location).to_track_quat("-Z", "Y").to_euler()

    os.makedirs(out, exist_ok=True)
    for act in acts:
        name = act.name[len(PREFIX):] if act.name.startswith(PREFIX) else act.name
        n = int(round(act.frame_range[1] - act.frame_range[0])) + 1
        for kind, a, k in rigs:
            cp = act.copy()
            audit_clips.scale_pelvis({"x": cp}, k)
            audit_clips.set_action(a, cp)
        audit_clips.set_action(arm, act)
        # the contact sheet: 8 moments, the four bodies from three-quarters over the adult from the side
        front_cam()
        tiles = []
        for j in range(8):
            f = 1 + int(round((n - 1) * j / 8))
            sc.frame_set(f)
            fp = os.path.join(out, "_%s_%d.png" % (name, j))
            sc.render.filepath = fp
            bpy.ops.render.render(write_still=True)
            tiles.append(Image.open(fp).convert("RGB"))
            os.remove(fp)
        sc.render.resolution_x, sc.render.resolution_y = 260, 330
        cam.data.ortho_scale = 1.7
        side = []
        for j in range(8):
            f = 1 + int(round((n - 1) * j / 8))
            sc.frame_set(f)
            cam.location = (3.0, 5.85, 0.75)
            cam.rotation_euler = (math.radians(90), 0, math.radians(90))
            fp = os.path.join(out, "_%s_side_%d.png" % (name, j))
            sc.render.filepath = fp
            bpy.ops.render.render(write_still=True)
            side.append(Image.open(fp).convert("RGB"))
            os.remove(fp)
        sh = Image.new("RGB", (W * 2, 4 * (H + 20) + 350), (40, 40, 44))
        d = ImageDraw.Draw(sh)
        for j in range(8):
            x, y = (j % 2) * W, (j // 2) * (H + 20)
            sh.paste(tiles[j], (x, y + 20))
            d.text((x + 6, y + 4), "%s  t=%.1f s   child / slim / heavy / old" % (name, (n - 1) / FPS * j / 8),
                   fill=(230, 230, 230))
        for j in range(8):
            sh.paste(side[j].crop((20, 0, 240, 330)), (j * 220, 4 * (H + 20) + 20))
        d.text((6, 4 * (H + 20) + 4), "the adult (the posed body) from its left, the same 8 moments", fill=(230, 230, 230))
        sh.save(os.path.join(out, name + ".png"))
        log("sheet " + os.path.join(out, name + ".png"))
        if loops:
            front_cam()
            frames = []
            for i in range(0, n - 1, step):
                sc.frame_set(i + 1)
                fp = os.path.join(out, "_loop_%s_%d.png" % (name, i))
                sc.render.filepath = fp
                bpy.ops.render.render(write_still=True)
                im = Image.open(fp).convert("RGB")
                ImageDraw.Draw(im).text((6, 6), "%s  %.1f s" % (name, i / FPS), fill=(40, 40, 40))
                frames.append(im)
                os.remove(fp)
            fp = os.path.join(out, name + ".webp")
            frames[0].save(fp, save_all=True, append_images=frames[1:], duration=int(1000 * step / FPS), loop=0, quality=75)
            log("loop " + fp)
    arm.location = (0, 0, 0)


# ---------------------------------------------------------------------------------------------- main

def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = argv[argv.index("--only") + 1].split(",") if "--only" in argv else None
    out_dir = argv[argv.index("--preview") + 1] if "--preview" in argv else None
    step = int(argv[argv.index("--loop-step") + 1]) if "--loop-step" in argv else 2
    if "--standin" in argv:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.context.scene.render.fps = FPS
        import standin_rig
        arm = standin_rig.build()
    else:
        arm = poser.load()
    p = Poser(arm)
    b = Body(p)
    fit(p, b)
    acts = []
    jobs = []
    for name, (fn, T, heavy, old) in CLIPS.items():
        jobs.append((name, fn, T, False, False))
        if heavy:
            jobs.append((name + "_Heavy", fn, T, True, False))
        if old:
            jobs.append((name + "_Old", fn, T, False, True))
    heavy_sf = None
    for name, fn, T, heavy, old in jobs:
        if only and name not in only:
            continue
        if heavy and heavy_sf is None:
            heavy_sf = build_surface(b, "heavy")
        b.wear(heavy_sf if heavy else None)
        b.old = old
        if name.startswith("Sit_Forward"):
            fit_forward(p, b)
            log("%s: lean forward %.1f deg" % (name, b.lean_fwd))
        n = int(round(T * FPS))
        frames, ms = [], []
        for i in range(n + 1):
            fn(p, b, i / FPS, T)
            frames.append(p.snapshot())
            ms.append(seated_measure(p, b))
        m0 = ms[0]
        pel = max((m["pelvis"] - PELVIS).length for m in ms) * 100
        feet = max((m0["ankle"][s] - Vector((FEET[0] * (1 if s == "l" else -1), FEET[1], b.ankle[s].z))).length
                   for s in "lr") * 100
        log("%s: %.1f s, %d frames; knee >= %.1f deg, elbow >= %.1f deg, hands into each other %.1f cm; pelvis off the "
            "seat point <= %.1f cm; start ankles off the house spots %.1f cm; lowest foot %+.1f/%+.1f cm%s" % (
                name, T, n + 1, min(m["knee"] for m in ms), min(m["elbow"] for m in ms), max(m["hands"] for m in ms),
                pel, feet, min(m["foot_low"]["l"] for m in ms) * 100, min(m["foot_low"]["r"] for m in ms) * 100,
                "; into the heavy build: forearm/belly %.1f, hand/thighs %.1f cm" % (
                    max(m["build"][0] for m in ms) * 100, max(m["build"][1] for m in ms) * 100) if heavy else ""))
        acts.append(poser.bake(arm, p, name, frames, prefix=PREFIX))
        arm.animation_data.action = None
    p.reset()
    if "--no-export" not in argv and acts:
        poser.export(arm, acts, os.path.join(ROOT, "Saved", "ClipSources", "sit_idles.glb"))
    if out_dir:
        preview(arm, acts, out_dir if os.path.isabs(out_dir) else os.path.join(ROOT, out_dir), "--loops" in argv, step)


if __name__ == "__main__":
    main()
