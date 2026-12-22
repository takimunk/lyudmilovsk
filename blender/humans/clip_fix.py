"""Whole-clip fixes retarget_clips.py runs on a clip's poses after they are made (clips.json options):

    stride f      a walk's steps shortened (or lengthened) by f about the clip's middle, so the planted feet move at
                  the game's constant (ANpcBody: walk 93 cm/s): UAL's Walk_Loop's planted ball goes 1.02 m/s
    pin_feet      a planted foot (ball within 1 cm of its lowest for 3+ frames, as audit_clips.py finds it) held where
                  it stands for the whole contact, the leg by IK, eased in and out over 3 frames: the donors' standing
                  and seated feet creep 5-19 cm/s
    clear cm      the arms out of the body: the forearm's and hand's skinned surface pushed out of the torso/head/thigh
                  proxies (audit_clips.Body, fitted on the target mesh) to at most cm deep, the hand by arm IK or the
                  whole arm about the shoulder; elbows bent backward put right; the corrections then smoothed over time
                  (held over their peak +-2 frames, blurred) so they ease in rather than pop

Poses: {bone: armature-space matrix} per frame (retarget_clips.bake's), changed in place.
"""
import math

import numpy as np
from mathutils import Matrix, Quaternion, Vector

FPS = 30


def subtree(names, parent_of, root):
    out, moved = [], set()
    for b in names:                                          # names: parents first
        if b == root or parent_of.get(b) in moved:
            moved.add(b)
            out.append(b)
    return out


def rotate_about(pose, bones, piv, q):
    M = Matrix.Translation(piv) @ q.to_matrix().to_4x4() @ Matrix.Translation(-piv)
    for b in bones:
        pose[b] = M @ pose[b]


def solve(pose, names, parent_of, two_bone, chain, target, bend=None):
    """chain (upper, lower, end) bent so end's joint lands on target, what hangs below following."""
    old = dict(pose)
    delta = {}
    for b, m in two_bone(pose, *chain, target, bend=bend).items():
        delta[b] = m @ old[b].inverted()
        pose[b] = m
    for b in names:
        p = parent_of.get(b)
        if b not in delta and p in delta:
            delta[b] = delta[p]
            pose[b] = delta[b] @ old[b]


# --- feet ------------------------------------------------------------------------------------------------------------

def contacts(zs, loop):
    """Runs (i, j) of frames where z is within 1 cm of its lowest, 3+ frames (a loop's run may wrap: j < i)."""
    n = len(zs)
    lo = min(zs)
    pl = [z < lo + 0.01 for z in zs]
    if all(pl):
        return [(0, n - 1)]
    runs, i = [], 0
    while i < n:
        if pl[i]:
            j = i
            while j + 1 < n and pl[j + 1]:
                j += 1
            runs.append([i, j])
            i = j + 1
        else:
            i += 1
    if loop and len(runs) > 1 and runs[0][0] == 0 and runs[-1][1] == n - 1:
        last = runs.pop()
        runs[0] = [last[0], runs[0][1]]                     # wraps: from last[0] through the end to runs[0][1]
    out = []
    for a, b in runs:
        ln = (b - a + 1) if b >= a else (n - a + b + 1)
        if ln >= 3:
            out.append((a, b))
    return out


def ease(x):
    x = max(0.0, min(1.0, x))
    return x * x * (3 - 2 * x)


def pin_feet(poses, names, parent_of, two_bone, loop, belt=0.0, edge=3):
    """Each planted foot held still (moving back at belt m/s for a walk) through its contact."""
    n = len(poses)
    for s in "lr":
        balls = [p["ball_" + s].translation.copy() for p in poses]
        runs = contacts([b.z for b in balls], loop)
        shift = [Vector((0.0, 0.0, 0.0)) for _ in range(n)]
        weight = [0.0] * n
        for a, b in runs:
            idx = list(range(a, b + 1)) if b >= a else list(range(a, n)) + list(range(0, b + 1))
            # where the foot stands: the mean over the contact (a walk's: carried back by the belt)
            ref = Vector((0.0, 0.0, 0.0))
            for k, i in enumerate(idx):
                ref += balls[i] - Vector((0.0, belt * k / FPS, 0.0))
            ref /= len(idx)
            for k, i in enumerate(idx):
                want = ref + Vector((0.0, belt * k / FPS, 0.0))
                d = want - balls[i]
                shift[i] = Vector((d.x, d.y, 0.0))
                weight[i] = 1.0
            # eased in before and out after the contact
            for e in range(1, edge + 1):
                w = ease(1.0 - e / (edge + 1))
                for i, j in ((idx[0] - e, idx[0]), (idx[-1] + e, idx[-1])):
                    if not loop and not (0 <= i < n):
                        continue
                    i %= n
                    if weight[i] < w:
                        weight[i] = w
                        shift[i] = shift[j] * w
        for i in range(n):
            if shift[i].length > 1e-4:
                pose = poses[i]
                solve(pose, names, parent_of, two_bone, ("thigh_" + s, "calf_" + s, "foot_" + s),
                      pose["foot_" + s].translation + shift[i])


def stride(poses, names, parent_of, two_bone, f):
    """A walk's steps scaled by f along the walk (Y) about the clip's mean ankle position."""
    for s in "lr":
        c = sum(p["foot_" + s].translation.y for p in poses) / len(poses)
        for pose in poses:
            a = pose["foot_" + s].translation
            solve(pose, names, parent_of, two_bone, ("thigh_" + s, "calf_" + s, "foot_" + s),
                  Vector((a.x, c + (a.y - c) * f, a.z)))


# --- arms out of the body ---------------------------------------------------------------------------------------------

class Proxy:
    """audit_clips.Body's torso/head/thigh proxies, and its forearm/hand probe vertices skinned rigidly to their main
    bone (enough to push by: the audit measures on the real skinned mesh)."""

    def __init__(self, fit, body_obj, arm, trest):
        self.segs = []
        for region, bone, ln, bins in fit.segs:
            self.segs.append((region, bone, ln, np.array(bins)))
        self.bins = fit.BINS
        names = {g.index: g.name for g in body_obj.vertex_groups}
        M = arm.matrix_world.inverted() @ body_obj.matrix_world
        self.groups = {}                                     # probe -> [(bone, Nx4 rest-local points, Nx1 along)]
        for pr, idx in fit.probe.items():
            by = {}
            for i in idx:
                v = body_obj.data.vertices[i]
                best, w = None, 0.0
                for g in v.groups:
                    if g.weight > w:
                        best, w = names.get(g.group), g.weight
                if best in trest:
                    by.setdefault(best, []).append(M @ v.co)
            s = pr[-1]
            el, wr = trest["lowerarm_" + s].translation, trest["hand_" + s].translation
            fl = (wr - el).length
            out = []
            for bone, pts in by.items():
                inv = trest[bone].inverted()
                loc = np.array([list(inv @ p) + [1.0] for p in pts])
                along = np.array([max(0.0, min(1.0, (p - el).dot((wr - el) / fl) / fl)) for p in pts])
                out.append((bone, loc, along))
            self.groups[pr] = out

    def worst(self, pose, pr, allow):
        """The probe point that needs the biggest push out of any proxy to be at most `allow` m deep:
        (push Vector, point Vector, how far along the forearm 0..1) or None."""
        P, A = [], []
        for bone, loc, along in self.groups[pr]:
            M = np.array(pose[bone])
            P.append(loc @ M.T)
            A.append(along)
        P, A = np.concatenate(P), np.concatenate(A)
        best, bl = None, 1e-4
        for region, bone, ln, bins in self.segs:
            if region == "head" and pr.startswith("hand"):
                continue                                     # hands to the face (phone, chin) are meant
            inv = np.array(pose[bone].inverted())
            Q = P @ inv.T
            ok = (Q[:, 1] >= 0.0) & (Q[:, 1] < ln)
            k = np.clip((Q[:, 1] / ln * self.bins).astype(int), 0, self.bins - 1)
            cx, cz, hx, hz = bins[k, 0], bins[k, 1], bins[k, 2], bins[k, 3]
            dx, dz = Q[:, 0] - cx, Q[:, 2] - cz
            r = np.sqrt((dx / hx) ** 2 + (dz / hz) ** 2)
            m = np.minimum(hx, hz)
            depth = (1.0 - r) * m
            inside = ok & (depth > allow) & (r > 1e-3)
            if not inside.any():
                continue
            rt = 1.0 - np.maximum(0.0, allow - 0.003) / m      # 3 mm under the allowance
            sc = np.where(inside, rt / np.maximum(r, 1e-3) - 1.0, 0.0)
            push = np.sqrt((dx * sc) ** 2 + (dz * sc) ** 2)
            j = int(np.argmax(push))
            if push[j] > bl:
                bl = push[j]
                R = pose[bone].to_3x3()
                best = (R @ Vector((dx[j] * sc[j], 0.0, dz[j] * sc[j])), Vector(P[j, :3]), float(A[j]))
        return best


def unbend_elbow(pose, names, parent_of, two_bone, s, bend_local):
    """An elbow bent backward (past straight, against the way it folds) set a little bent the right way."""
    u, l, h = ("upperarm_" + s, "lowerarm_" + s, "hand_" + s)
    a, k, w = (pose[b].translation for b in (u, l, h))
    f = (pose[u].to_3x3() @ bend_local).normalized()        # the elbow should poke out along -f
    line = w - a
    if line.length < 1e-6:
        return False
    ld = line.normalized()
    off = (k - a) - ld * (k - a).dot(ld)
    if off.dot(f) <= 0.0:
        return False
    la, lb = (k - a).length, (w - k).length
    want = a + ld * min(line.length, (la + lb) * 0.99)
    solve(pose, names, parent_of, two_bone, (u, l, h), want, bend=-f)
    return True


def arm_pass(pose, names, parent_of, two_bone, proxy, s, allow, bend_local, iters=8):
    """One frame's arm on side s: the elbow unbent, then pushed out of the body. Returns how many pushes it took."""
    if bend_local is not None:
        unbend_elbow(pose, names, parent_of, two_bone, s, bend_local)
    if proxy is None or allow is None:
        return 0
    up_tree = subtree(names, parent_of, "upperarm_" + s)
    for it in range(iters):
        cands = []
        for pr in ("hand_" + s, "fore_" + s):
            w = proxy.worst(pose, pr, allow)
            if w:
                cands.append((w[0].length, pr, w))
        if not cands:
            return it
        _, pr, (d, pt, t) = max(cands, key=lambda c: c[0])
        if d.length < 0.0015:
            return it
        d = d * 1.2
        if pr.startswith("hand") or t > 0.6:
            wr = pose["hand_" + s].translation + (d if pr.startswith("hand") else d / max(t, 0.6))
            solve(pose, names, parent_of, two_bone, ("upperarm_" + s, "lowerarm_" + s, "hand_" + s), wr)
            if bend_local is not None:                       # the push may straighten the arm past its elbow
                unbend_elbow(pose, names, parent_of, two_bone, s, bend_local)
        else:
            sh = pose["upperarm_" + s].translation
            q = (pt - sh).rotation_difference(pt + d - sh)
            rotate_about(pose, up_tree, sh.copy(), q)
    return iters


def rotvec(q):
    if q.w < 0:
        q = -q
    ax, an = q.to_axis_angle()
    return Vector(ax) * an


def from_rotvec(v):
    a = v.length
    return Quaternion() if a < 1e-9 else Quaternion(v / a, a)


def smooth(vs, loop, hold=2, sigma=1.5):
    """Per-frame correction vectors held at their biggest over +-hold frames, then blurred (wrapping for a loop)."""
    n = len(vs)
    def at(i):
        return vs[i % n] if loop else vs[max(0, min(n - 1, i))]
    held = []
    for i in range(n):
        held.append(max((at(i + k) for k in range(-hold, hold + 1)), key=lambda v: v.length))
    r = int(math.ceil(sigma * 3))
    ws = [math.exp(-0.5 * (k / sigma) ** 2) for k in range(-r, r + 1)]
    out = []
    for i in range(n):
        acc, tw = Vector((0.0, 0.0, 0.0)), 0.0
        for k, w in zip(range(-r, r + 1), ws):
            j = i + k
            if not loop and not (0 <= j < n):
                continue
            acc += (held[j % n] if loop else held[j]) * w
            tw += w
        out.append(acc / tw)
    return out


class FitBody:
    """Another body playing the clip as the game does (SK_Human_Skeleton: every bone's rotation is the clip's, the
    translations are this body's own rest offsets, the pelvis's scaled by its length against the bake body's), so the
    arms can be cleared of *its* torso and thighs too: the clips are shared by bodies from a child to a heavy pensioner,
    and a clear fitted on the bake body alone left their hands in the belly and the hips."""

    def __init__(self, name, arm, proxy, base_rest):
        self.name, self.proxy = name, proxy
        self.rl = {}
        for b in arm.data.bones:
            self.rl[b.name] = (b.parent.matrix_local.inverted() @ b.matrix_local).translation.copy() if b.parent else None
        p0 = base_rest["pelvis"].translation - base_rest["root"].translation
        p1 = arm.data.bones["pelvis"].head_local - arm.data.bones["root"].head_local
        self.k = p1.length / max(1e-6, p0.length)

    def pose_of(self, pose, names, parent_of):
        out = {}
        for b in names:
            q = pose[b].to_quaternion().to_matrix().to_4x4()
            if b == "root" or b not in self.rl:
                loc = pose[b].translation.copy()
            elif b == "pelvis":
                loc = pose["root"] @ ((pose["root"].inverted() @ pose[b]).translation * self.k)
            else:
                loc = out[parent_of[b]] @ self.rl[b]
            out[b] = Matrix.Translation(loc) @ q
        return out


def copy_arm(dst, src, tree, parent_of, base_rl):
    """The arm's rotations from src (another body's pose) onto dst (the bake body's), dst's own offsets kept."""
    for b in tree:
        q = src[b].to_quaternion().to_matrix().to_4x4()
        loc = dst[b].translation.copy() if b == tree[0] else dst[parent_of[b]] @ base_rl[b]
        dst[b] = Matrix.Translation(loc) @ q


def clear_arms(poses, names, parent_of, two_bone, proxy, allow, loop, bend_local, rounds=3, fits=(), base_rl=None):
    """Every frame's arms fixed (arm_pass), the corrections as rotations of the upper arm, forearm and hand in the
    clavicle's frame, smoothed over time and put back on the clip's own poses. A few rounds: what the smoothing gave
    back is fixed again. fits: FitBody's checked after the bake body, the arm's rotations they need carried back (twice
    round, so a push for one body is checked on the others)."""
    n = len(poses)
    for rnd in range(rounds):
        worst = 0
        for s in "lr":
            chain = ("upperarm_" + s, "lowerarm_" + s, "hand_" + s)
            trees = [subtree(names, parent_of, b) for b in chain]
            offs = []
            for pose in poses:
                fixed = dict(pose)
                worst = max(worst, arm_pass(fixed, names, parent_of, two_bone, proxy, s, allow,
                                            bend_local[s] if bend_local else None))
                for sweep in range(2 if fits else 0):
                    for fb in fits:
                        bp = fb.pose_of(fixed, names, parent_of)
                        it = arm_pass(bp, names, parent_of, two_bone, fb.proxy, s, allow,
                                      bend_local[s] if bend_local else None)
                        if it:
                            worst = max(worst, it)
                            copy_arm(fixed, bp, trees[0], parent_of, base_rl)
                    if proxy is not None:
                        arm_pass(fixed, names, parent_of, two_bone, proxy, s, allow,
                                 bend_local[s] if bend_local else None)
                C = pose["clavicle_" + s].to_quaternion()
                acc = Quaternion()
                row = []
                for b in chain:                                  # world delta of each, after its parents'
                    qo = acc @ pose[b].to_quaternion()
                    d = fixed[b].to_quaternion() @ qo.inverted()
                    acc = d @ acc
                    row.append(rotvec(C.inverted() @ d @ C))
                offs.append(row)
            sm = [smooth([offs[i][j] for i in range(n)], loop) for j in range(3)]
            for i, pose in enumerate(poses):
                C = pose["clavicle_" + s].to_quaternion()
                for j, b in enumerate(chain):
                    q = C @ from_rotvec(sm[j][i]) @ C.inverted()
                    rotate_about(pose, trees[j], pose[b].translation.copy(), q)
        if worst == 0:
            break
