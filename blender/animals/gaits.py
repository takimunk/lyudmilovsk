"""Poses and clips of the cats and dogs (pure numpy): a small pose solver over the breed's skeleton (anatomy.bones) and
the clip library. A pose says how the body is carried (root offset and turn about the body's middle, the back's bend,
the neck and head, the jaw, the ears, the tail) and where each foot is; the legs are solved by IK (front: shoulder blade
swing + two-bone humerus/forearm with the pastern; hind: two-bone with the metatarsus kept parallel to the femur, the
quadruped's rule) or set by joint angles (sitting, lying). The result is, per bone, its rotation from the bind pose in
the armature's space; build_animal.py turns those into pose-bone rotations.

Locomotion clips are one stride cycle in place: the feet slide back at the clip's speed while on the ground, so the
game plays them at rate = speed / clip speed (Walk, Trot, Run, Stalk report their speeds in <Breed>_rig.json).
Footfalls: walk = lateral sequence (LH, LF, RH, RF a quarter apart, duty 0.62), trot = diagonal pairs (duty 0.42),
gallop = rotary for dogs and a half-bound for cats (duty 0.3, with the back flexing and stretching).
"""
import math

import numpy as np

import anatomy as AN

LEGS = ("LF", "RF", "LH", "RH")


def rx(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])


def ry(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])


def rz(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])


def rot_between(a, b):
    a = a / np.linalg.norm(a)
    b = b / np.linalg.norm(b)
    v = np.cross(a, b)
    c = float(np.dot(a, b))
    if c < -0.999999:
        axis = np.cross(a, (1, 0, 0))
        if np.linalg.norm(axis) < 1e-6:
            axis = np.cross(a, (0, 1, 0))
        axis = axis / np.linalg.norm(axis)
        return axis_angle(axis, math.pi)
    vx = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + vx + vx @ vx * (1.0 / (1.0 + c))


def axis_angle(axis, ang):
    a = np.asarray(axis, float)
    a = a / np.linalg.norm(a)
    c, s = math.cos(ang), math.sin(ang)
    x, y, z = a
    return np.array([[c + x * x * (1 - c), x * y * (1 - c) - z * s, x * z * (1 - c) + y * s],
                     [y * x * (1 - c) + z * s, c + y * y * (1 - c), y * z * (1 - c) - x * s],
                     [z * x * (1 - c) - y * s, z * y * (1 - c) + x * s, c + z * z * (1 - c)]])


def two_bone(a, t, l1, l2, pole, soft=0.0):
    """Joint position of a two-bone chain from a to t (lengths l1, l2), bending toward pole (a direction). soft: the
    last share of the reach eased in (soft IK: a leg straightening onto its target swung its middle joint through the
    last degrees in a frame or two, the elbow snapping forward as a fore paw reached for the ground)."""
    d = t - a
    L = float(np.linalg.norm(d))
    if soft > 0.0:
        Lm = l1 + l2
        da = Lm * (1.0 - soft)
        if L > da:
            L = da + Lm * soft * (1.0 - math.exp(-(L - da) / (Lm * soft)))
    L = min(max(L, abs(l1 - l2) + 1e-4), l1 + l2 - 1e-4)
    dn = d / max(np.linalg.norm(d), 1e-9)
    x = (l1 * l1 - l2 * l2 + L * L) / (2 * L)
    h = math.sqrt(max(l1 * l1 - x * x, 0.0))
    p = pole - dn * np.dot(pole, dn)
    if np.linalg.norm(p) < 1e-6:
        p = np.cross(dn, (0, 1, 0))
    p = p / np.linalg.norm(p)
    return a + dn * x + p * h


def smoothstep(t):
    t = min(max(t, 0.0), 1.0)
    return t * t * (3 - 2 * t)


def lerp(a, b, t):
    return a + (b - a) * t


class Rig:
    def __init__(self, breed):
        self.b = breed
        self.bones = AN.bones(breed)
        self.idx = {n: i for i, (n, h, t, p) in enumerate(self.bones)}
        self.head0 = {n: np.array(h) for n, h, t, p in self.bones}
        self.tail0 = {n: np.array(t) for n, h, t, p in self.bones}
        self.parent = {n: p for n, h, t, p in self.bones}
        self.dir0 = {n: (self.tail0[n] - self.head0[n]) for n in self.head0}
        self.len = {n: float(np.linalg.norm(self.dir0[n])) for n in self.head0}
        self.tails = sorted([n for n in self.head0 if n.startswith("tail_")])
        J = breed["joints"]
        self.cat = breed["kind"] == "cat"
        self.H = J["chest"][2]
        # the body's middle: rotations of the body turn about it
        self.pivot = (J["pelvis"] + J["chest"]) * 0.5
        self.drop_ears = breed["ear"]["kind"] == "drop"
        # each eye's lid axis (anatomy.lid_axis), for the bodies that have the lid bones
        self.lid_axes = {s: AN.lid_axis(look) for s, c, r, look in AN.lid_eyes(breed) if "lid_" + s in self.head0}

    # ------------------------------------------------------------------ solve
    def solve(self, pose):
        """pose: dict (see neutral()). Returns {bone: (delta 3x3, head position)}."""
        D, Pp = {}, {}
        b = self.b
        R0 = rz(pose["yaw"]) @ ry(pose["pitch"]) @ rx(pose["roll"])
        t = np.asarray(pose["offset"], float)
        piv = self.pivot + np.asarray(pose.get("pivot", (0, 0, 0)), float)
        root_pos = piv + t - R0 @ piv
        D["root"], Pp["root"] = R0, root_pos

        def place(n, delta):
            p = self.parent[n]
            Pp[n] = Pp[p] + D[p] @ (self.head0[n] - self.head0[p])
            D[n] = delta

        def rel(n, R):
            """bone n turned by R (in its parent's turned frame)."""
            p = self.parent[n]
            place(n, D[p] @ R)

        # the back: pelvis, two loin bones, the chest; bends (pitch: + arches the back up) and side bends spread over them
        flex, side, twist = pose["spine_flex"], pose["spine_side"], pose["spine_twist"]
        # an arch (flex > 0): the pelvis tips its front up, then each joint turns the back down again (a hump)
        rel("pelvis", rz(side * 0.15) @ ry(-flex * 0.55) @ rx(twist * 0.3))
        rel("spine_01", rz(side * 0.3) @ ry(flex * 0.4))
        rel("spine_02", rz(side * 0.3) @ ry(flex * 0.4) @ rx(-twist * 0.3))
        rel("chest", rz(side * 0.25) @ ry(flex * 0.3) @ rx(-twist * 0.4))
        # neck and head: pitch + = nose up
        rel("neck_01", rz(pose["neck_yaw"] * 0.5) @ ry(-pose["neck_pitch"] * 0.55 - flex * 0.6))
        rel("neck_02", rz(pose["neck_yaw"] * 0.5) @ ry(-pose["neck_pitch"] * 0.45))
        rel("head", rz(pose["head_yaw"]) @ ry(-pose["head_pitch"]) @ rx(pose["head_roll"]))
        rel("jaw", ry(pose["jaw"]))
        # the upper lids: 0 open .. 1 shut, turned down about the head's side axis through the eyeball's middle, half
        # by each of the two lid bones (anatomy.bones)
        lid = pose.get("lid", 0.0) * b.get("lid_close", AN.LID_CLOSE["cat" if self.cat else "dog"])
        for s, ax in self.lid_axes.items():
            R = axis_angle(ax, lid * 0.5)
            rel("lid_" + s, R)
            rel("lid2_" + s, R)
        for s, k in AN.SIDES:
            e = pose["ears"][s]      # (back: + turns the ear back, flat: + lays it out sideways, droop)
            ear_R = rz(-k * e[0] * 0.9) @ rx(k * e[1]) @ ry(e[0] * 0.5)
            rel("ear_" + s, ear_R)
            if self.drop_ears:
                rel("eartip_" + s, ry(e[2] if len(e) > 2 else 0.0))
        # tail: base lift, a curl along it, a side curve and a wave
        nt = len(self.tails)
        floor = pose.get("tail_floor", 0.0)      # the ground's height (None: up a tree, the tail hangs free)
        tr = b.get("tail_r", (0.02, 0.012))
        for i, n in enumerate(self.tails):
            u = i / max(nt - 1, 1)
            lift = pose["tail_lift"] if i == 0 else 0.0
            curl = pose["tail_curl"] * (0.4 + 1.2 * u) / nt * 2.0
            sidec = pose["tail_side"] / nt + pose["tail_wave"] * math.sin(pose["tail_phase"] - u * 2.2) * (0.4 + u) / nt * 2.0
            # an up-and-down wave running out along it (the body's bounce followed through, the tip lagging)
            lift += pose["tail_vwave"] * math.sin(pose["tail_vphase"] - u * 2.0) * (0.5 + u) / nt * 2.0
            rel(n, rz(sidec) @ ry(lift + curl))      # the tail points back: + lifts it
            if floor is not None:
                # the ground stops it: a joint that would go under lies along the ground instead (round 2: a sitting
                # dog's tail went 6-11 cm into the ground, a crouching cat's 10 cm, the tip coming up between the legs)
                d = D[n] @ self.dir0[n]
                g = floor + (tr[0] + (tr[1] - tr[0]) * (i + 1) / nt) * 1.4
                L = float(np.linalg.norm(d))
                if Pp[n][2] + d[2] < g:
                    h = math.hypot(d[0], d[1])
                    sz = max(min((g - Pp[n][2]) / L, 0.6), -0.2)
                    hd = (d[0] / h, d[1] / h) if h > 1e-6 else (-1.0, 0.0)
                    want = np.array([hd[0] * math.sqrt(1 - sz * sz), hd[1] * math.sqrt(1 - sz * sz), sz]) * L
                    D[n] = rot_between(d, want) @ D[n]
        # legs
        for leg in LEGS:
            self.solve_leg(leg, pose["legs"][leg], D, Pp)
        return D, Pp

    def solve_leg(self, leg, L, D, Pp):
        s = "l" if leg[0] == "L" else "r"
        front = leg[1] == "F"
        k = 1.0 if s == "l" else -1.0
        if front:
            sc, ua, fa, ha, pa = "scapula_" + s, "upperarm_" + s, "forearm_" + s, "hand_" + s, "paw_" + s
            p = self.parent[sc]
            Pp[sc] = Pp[p] + D[p] @ (self.head0[sc] - self.head0[p])
            D[sc] = D[p] @ ry(L.get("scap", 0.0))
            shoulder = Pp[sc] + D[sc] @ (self.head0[ua] - self.head0[sc])
            pts = self.leg_points(L, front, shoulder, D[p], s)
            if pts is not None:
                self.aim_chain([ua, fa, ha, pa], sc, shoulder, pts, D, Pp)
                return
            if "fk" in L:
                # joint angles (pitch, + folds the joint): humerus, elbow, carpus, toes
                a_ua, a_el, a_ca, a_to = L["fk"]
                self.fk_chain([ua, fa, ha, pa], [ry(a_ua), ry(-a_el), ry(a_ca), ry(a_to)], D, Pp, sc, shoulder)
                return
            paw_t = np.asarray(L["foot"], float)
            if L.get("frame") == "body":
                paw_t = D["root"] @ paw_t + Pp["root"]
            hdir = np.asarray(L.get("hand", (0.12, 0, -1.0)), float)
            hdir = hdir / np.linalg.norm(hdir)
            wrist = paw_t - hdir * self.len[ha]
            elbow = two_bone(shoulder, wrist, self.len[ua], self.len[fa], D[sc] @ np.array([-1.0, 0.15 * k, 0.0]),
                             soft=L.get("soft", 0.0))
            self.aim(ua, sc, shoulder, elbow, D, Pp)
            self.aim(fa, ua, elbow, wrist, D, Pp)
            self.aim(ha, fa, wrist, paw_t, D, Pp)
            tdir = np.asarray(L.get("toes", (1.0, 0, -0.1)), float)
            self.aim(pa, ha, paw_t, paw_t + tdir / np.linalg.norm(tdir) * self.len[pa], D, Pp)
        else:
            th, sh, ft, to = "thigh_" + s, "shin_" + s, "foot_" + s, "toe_" + s
            p = self.parent[th]
            hip = Pp[p] + D[p] @ (self.head0[th] - self.head0[p])
            pts = self.leg_points(L, front, hip, D[p], s)
            if pts is not None:
                self.aim_chain([th, sh, ft, to], p, hip, pts, D, Pp)
                return
            if "fk" in L:
                a_th, a_kn, a_ho, a_to = L["fk"]   # femur pitch (+ forward), stifle, hock, toes
                self.fk_chain([th, sh, ft, to], [ry(-a_th), ry(a_kn), ry(-a_ho), ry(a_to)], D, Pp, p, hip)
                return
            toe_t = np.asarray(L["foot"], float)
            if L.get("frame") == "body":
                toe_t = D["root"] @ toe_t + Pp["root"]
            lt, ls, lf = self.len[th], self.len[sh], self.len[ft]
            # the femur and the metatarsus parallel: a two-bone chain of (femur + metatarsus) and the tibia
            hock_flex = L.get("hock", 0.0)
            mid = two_bone(hip, toe_t, lt + lf, ls, D[p] @ np.array([1.0, 0.1 * k, 0.0]))
            u = (mid - hip) / np.linalg.norm(mid - hip)
            knee = hip + u * lt
            w = (toe_t - (knee + u * lf))
            hock = knee + w / np.linalg.norm(w) * ls if np.linalg.norm(w) > 1e-6 else knee
            if hock_flex:
                # turn the metatarsus about the hock (toe target is then approximate)
                v = toe_t - hock
                ax = np.cross(v, (0, 0, 1))
                if np.linalg.norm(ax) > 1e-6:
                    toe_t = hock + axis_angle(ax, hock_flex) @ v
            self.aim(th, p, hip, knee, D, Pp)
            self.aim(sh, th, knee, hock, D, Pp)
            self.aim(ft, sh, hock, toe_t, D, Pp)
            tdir = np.asarray(L.get("toes", (1.0, 0, -0.1)), float)
            self.aim(to, ft, toe_t, toe_t + tdir / np.linalg.norm(tdir) * self.len[to], D, Pp)

    def leg_points(self, L, front, top, Dp, side):
        """World targets of the leg's joints (elbow/knee, wrist/hock, paw/toe, toes' end) for the posed modes, or None."""
        s = self.H / (0.25 if self.cat else 0.55)
        if "body" in L:
            # joints given in the bind pose's frame relative to the leg's top joint, in cat-sized metres (scaled to the
            # animal by its height at the withers), the side's sign mirrored; they move with the body
            k = 1.0 if side == "l" else -1.0
            sb = self.H / 0.25
            return [top + Dp @ (np.asarray(q, float) * np.array([1.0, k, 1.0]) * sb) for q in L["body"]]
        mode = L.get("mode")
        if mode is None:
            return None
        names = (("upperarm", "forearm", "hand", "paw") if front else ("thigh", "shin", "foot", "toe"))
        ln = [self.len[n + "_" + side] for n in names]
        gz = L.get("ground", 0.012 * s)
        fwd = np.array([math.cos(L.get("yaw", 0.0)), math.sin(L.get("yaw", 0.0)), 0.0])
        if mode == "sit" or mode == "tuck":
            # hind: the thigh forward (a little down), the hock and the metatarsus on the ground pointing forward
            a = math.radians(L.get("thigh", 10.0))
            knee = top + fwd * ln[0] * math.cos(a) - np.array([0, 0, 1.0]) * ln[0] * math.sin(a)
            dz = max(min(knee[2] - gz, ln[1] * 0.98), -ln[1] * 0.98)
            hock = knee - fwd * math.sqrt(max(ln[1] ** 2 - dz ** 2, 1e-8)) - np.array([0, 0, dz])
            toe = hock + fwd * ln[2] + np.array([0, 0, 0.002])
            return [knee, hock, toe, toe + fwd * ln[3]]
        if mode == "sphinx":
            # front: the elbow on the ground under the shoulder, the forearm and the paw forward along the ground
            dz = max(min(top[2] - gz * 1.6, ln[0] * 0.98), -ln[0] * 0.98)
            elbow = top - fwd * math.sqrt(max(ln[0] ** 2 - dz ** 2, 1e-8)) * L.get("back", 1.0) - np.array([0, 0, dz])
            elbow[2] = max(elbow[2], gz * 1.6)
            wrist = elbow + fwd * ln[1]
            paw = wrist + fwd * ln[2] - np.array([0, 0, 0.003])
            return [elbow, wrist, paw, paw + fwd * ln[3]]
        if mode == "loaf":
            # front, a cat's loaf: the elbow on the ground behind the shoulder, the forearm forward under the chest, the
            # wrist folded right back so the paw and the toes lie tucked back under it (nothing sticks out in front)
            dz = max(min(top[2] - gz * 1.6, ln[0] * 0.98), -ln[0] * 0.98)
            elbow = top - fwd * math.sqrt(max(ln[0] ** 2 - dz ** 2, 1e-8)) * L.get("back", 1.0) - np.array([0, 0, dz])
            elbow[2] = max(elbow[2], gz * 1.6)
            wrist = elbow + fwd * ln[1] * L.get("reach", 0.9)
            wrist[2] = max(wrist[2], gz * 1.4)
            inward = np.array([-fwd[1], fwd[0], 0.0]) * (-0.25 if side == "l" else 0.25)     # the paw turned in a little
            hb = -fwd + inward
            hb = hb / np.linalg.norm(hb)
            paw = wrist + hb * ln[2] + np.array([0, 0, -0.35 * gz])
            return [elbow, wrist, paw, paw + hb * ln[3]]
        return None

    def aim_chain(self, names, parent, start, pts, D, Pp):
        pos = start
        prev = parent
        for n, t in zip(names, pts):
            d = np.asarray(t, float) - pos
            if np.linalg.norm(d) < 1e-6:
                d = D[prev] @ self.dir0[n]
            self.aim(n, prev, pos, pos + d, D, Pp)
            pos = pos + d / np.linalg.norm(d) * self.len[n]
            prev = n

    def aim(self, n, parent, head, tail, D, Pp):
        Pp[n] = head
        inherited = D[parent] @ self.dir0[n]
        D[n] = rot_between(inherited, tail - head) @ D[parent]

    def fk_chain(self, names, rots, D, Pp, parent, start):
        prev = parent
        pos = start
        for n, R in zip(names, rots):
            Pp[n] = pos
            D[n] = D[prev] @ R
            pos = pos + D[n] @ self.dir0[n]
            prev = n

    # ------------------------------------------------------------------ the neutral stance
    def rest_foot(self, leg):
        s = "l" if leg[0] == "L" else "r"
        if leg[1] == "F":
            return self.head0["paw_" + s].copy()
        return self.head0["toe_" + s].copy()

    def toe_bone(self, leg):
        s = "l" if leg[0] == "L" else "r"
        return ("paw_" if leg[1] == "F" else "toe_") + s

    def rest_toes(self, leg):
        """The toes' direction in the bind pose (flat on the ground: the pads' contact as modelled)."""
        d = self.dir0[self.toe_bone(leg)].copy()
        d[1] = 0.0
        return d / np.linalg.norm(d)

    def rest_hand(self, leg):
        s = "l" if leg[0] == "L" else "r"
        hd = self.head0["paw_" + s] - self.head0["hand_" + s]
        return hd / np.linalg.norm(hd)

    def neutral(self):
        legs = {}
        for leg in LEGS:
            f = self.rest_foot(leg)
            # (the toes as in the bind pose: a flatter (1, 0, -0.08) lifted a big dog's pads 1-3 cm off the ground)
            legs[leg] = dict(foot=f, toes=self.rest_toes(leg))
            if leg[1] == "F":
                legs[leg]["hand"] = self.rest_hand(leg)
        return dict(offset=(0.0, 0.0, 0.0), yaw=0.0, pitch=0.0, roll=0.0, spine_flex=0.0, spine_side=0.0, spine_twist=0.0,
                    neck_pitch=0.0, neck_yaw=0.0, head_pitch=0.0, head_yaw=0.0, head_roll=0.0, jaw=0.0, lid=0.0,
                    ears=dict(l=[0.0, 0.0, 0.0], r=[0.0, 0.0, 0.0]),
                    tail_lift=0.0, tail_curl=0.0, tail_side=0.0, tail_wave=0.0, tail_phase=0.0, tail_vwave=0.0,
                    tail_vphase=0.0, legs=legs, scale=dict())


def copy_pose(p):
    import copy
    return copy.deepcopy(p)


def blend(a, b, t):
    """Pose between a and b (numbers and arrays mixed; leg modes taken from b when t > 0.5)."""
    out = copy_pose(a)
    for k, v in b.items():
        if k == "legs":
            for leg in LEGS:
                la, lb = a["legs"][leg], b["legs"][leg]
                if set(la) != set(lb) or la.get("mode") != lb.get("mode"):
                    out["legs"][leg] = copy_pose(lb if t > 0.5 else la)
                    continue
                for kk in lb:
                    out["legs"][leg][kk] = lerp(np.asarray(la[kk], float), np.asarray(lb[kk], float), t)
        elif k == "ears":
            for s in ("l", "r"):
                out["ears"][s] = list(lerp(np.asarray(a["ears"][s], float), np.asarray(v[s], float), t))
        elif k == "scale":
            out["scale"] = {n: lerp(a["scale"].get(n, 1.0), v.get(n, 1.0), t) for n in set(a["scale"]) | set(v)}
        elif v is None or (k in a and a[k] is None):
            out[k] = v if t > 0.5 else a.get(k)
        elif isinstance(v, (int, float)):
            out[k] = lerp(a.get(k, 0.0), v, t)
        else:
            out[k] = tuple(lerp(np.asarray(a.get(k, np.zeros(len(v))), float), np.asarray(v, float), t))
    return out


# ====================================================================== clips
class Library:
    """Clip name -> (seconds, loop, fn(t) -> pose); speeds of the locomotion clips (m/s).

    Every looping clip is periodic over its whole length (a whole number of frames at FPS: build_animal bakes the
    closing frame too, so the engine's wrap is seamless), and every rhythm inside one (breaths, flicks, wags) fits a
    whole number of times into it."""

    FPS = 30

    def __init__(self, rig):
        self.r = rig
        self.cat = rig.cat
        self.H = rig.H
        self.clips = {}
        self.speeds = {}
        # footfalls (phase of each foot's touch-down): every gait starts with the left hind landing, so the engine's
        # hand-over between gaits (the incoming clip takes the outgoing one's normalised time) keeps the feet in step
        walk = dict(LH=0.0, LF=0.25, RH=0.5, RF=0.75)
        trot = dict(LH=0.0, RF=0.0, RH=0.5, LF=0.5)
        if self.cat:
            # (2026-12-22 pets: a cat's walk, not a small dog's: the head carried low, about level with the back, the
            # shoulder blades rolling up over it with each step, the hind paw set in the fore paw's print (direct
            # register), the tail carried low in a gentle curve with the tip curled up and flicking; was held up in a
            # hook over the back like a dog's)
            self.gait("Walk", period=0.73, stride=0.40, duty=0.62, phases=walk, lift=0.2, bob=0.006, track=0.55, side=0.10,
                      neck=-0.34, head=0.36, nod=0.04, tail=(-0.3, 0.42), tail_amp=(0.12, 0.06), register=True, scap=0.6,
                      tail_tip=0.25)
            # (round 2: the trot 0.78 -> 0.64 a stride (2.6 -> 2.1 x the withers) and duty 0.45, the gallop 1.35 -> 1.15
            # with duty 0.32: a planted paw swept +-35-40 deg under the body, a rocking horse)
            self.gait("Trot", period=0.43, stride=0.64, duty=0.45, phases=trot, lift=0.26, bob=0.010, track=0.45, side=0.05,
                      neck=-0.22, head=0.24, tail=(-0.1, 0.3), tail_amp=(0.1, 0.12), scap=0.5, tail_tip=0.15)
            # a half-bound: the hind feet land almost together, then the fore feet one after the other (a short flight
            # after the fore feet: the gathered suspension)
            self.gait("Run", period=0.30, stride=1.15, duty=0.32, phases=dict(LH=0.0, RH=0.06, LF=0.46, RF=0.56), lift=0.3,
                      bob=0.02, gallop=1.0, track=0.2, side=0.02, flex=0.38, neck=-0.2, head=0.3, tail=(0.1, -0.2),
                      tail_amp=(0.06, 0.15))
            # the stalk: belly near the ground, the shoulder blades high over the back, the head pushed forward low and
            # level, the eyes held still (steady), slow deliberate steps in the fore paws' prints, the tail straight out
            # low along the ground (the engine freezes it in Crouch whenever its life holds it up)
            self.gait("Stalk", period=1.6, stride=0.45, duty=0.78, phases=walk, lift=0.12, bob=0.002, low=0.4, track=0.45,
                      side=0.05, neck=-0.42, head=0.44, nod=0.0, tail=(-0.25, 0.12), tail_amp=(0.05, 0.02), steady=1.0,
                      register=True, scap=0.9)
        else:
            # (round 2: strides by the leg, not a rocking horse: walk 1.82 -> 1.45 x the withers, trot 2.44 -> 1.55 with
            # duty 0.45, gallop 4.0 -> 2.8 with short suspensions; a planted paw sweeps +-20-25 deg in the walk and the
            # trot, +-30 in the gallop, as filmed)
            self.gait("Walk", period=0.86, stride=0.8, duty=0.62, phases=walk, lift=0.16, bob=0.012, track=0.25, side=0.09,
                      neck=-0.06, head=0.08, nod=0.05)
            self.gait("Trot", period=0.53, stride=0.85, duty=0.45, phases=trot, lift=0.22, bob=0.016, track=0.4, side=0.045,
                      neck=-0.1, head=0.1, nod=0.025)
            # a rotary gallop: the hind pair, then the fore pair, round the body (LH, RH, RF, LF); the fore feet leave
            # 0.18 of a cycle before the next hind lands (the gathered flight), the extended one is all but gone
            self.gait("Run", period=0.40, stride=1.55, duty=0.3, phases=dict(LH=0.0, RH=0.12, RF=0.40, LF=0.52), lift=0.26,
                      bob=0.026, gallop=1.0, track=0.25, side=0.02, flex=0.22, neck=-0.18, head=0.25,
                      tail_amp=(0.08, 0.22))
        self.statics()

    def leg_local(self, pose, leg):
        """The leg's joints (elbow/knee, wrist/hock, paw/toe joint, toes' end) as a "body" leg's points: in its parent's
        frame from its top joint, cat-sized (Rig.leg_points), the left side's convention."""
        r = self.r
        D, Pp = r.solve(pose)
        s = "l" if leg[0] == "L" else "r"
        k = 1.0 if s == "l" else -1.0
        front = leg[1] == "F"
        names = [n + "_" + s for n in (("upperarm", "forearm", "hand", "paw") if front else ("thigh", "shin", "foot", "toe"))]
        par = "chest" if front else "pelvis"
        top = Pp[names[0]]
        sb = self.H / 0.25
        Dinv = D[par].T
        out = []
        for n in names:
            q = Dinv @ (Pp[n] + D[n] @ r.dir0[n] - top) / sb
            out.append(np.array([q[0], q[1] * k, q[2]]))
        return out

    def morph(self, pa, pb, e, local=(), legs_e=None, la=None, lb=None):
        """A pose between pa and pb at e (0..1): the body's numbers eased across, each leg in `local` swung through its
        joints' places in its parent's frame (between two different leg modes: a stand's IK and a sit's folded hind
        leg), the rest blended as blend() does; legs_e: a leg's own progress (a paw stepping after the body)."""
        p = blend(pa, pb, e)
        legs_e = legs_e or {}
        for leg in local:
            el = legs_e.get(leg, e)
            A = la[leg] if la else self.leg_local(pa, leg)
            B = lb[leg] if lb else self.leg_local(pb, leg)
            pts = [tuple(lerp(x, y, el)) for x, y in zip(A, B)]
            sa, sb_ = pa["legs"][leg].get("scap", 0.0), pb["legs"][leg].get("scap", 0.0)
            p["legs"][leg] = dict(body=pts, scap=lerp(sa, sb_, el)) if leg[1] == "F" else dict(body=pts)
        for leg, el in legs_e.items():
            if leg not in local:
                la_, lb_ = pa["legs"][leg], pb["legs"][leg]
                if set(la_) == set(lb_) and la_.get("mode") == lb_.get("mode"):
                    p["legs"][leg] = {kk: (lb_[kk] if isinstance(lb_[kk], str) else
                                           lerp(np.asarray(la_[kk], float), np.asarray(lb_[kk], float), el)) for kk in lb_}
        return p

    def leg_world(self, pose, leg):
        """(the paw joint (front: the hand's end; hind: the metatarsus' end), the distal bone's direction (hand /
        metatarsus), the toes' direction), in the world"""
        r = self.r
        D, Pp = r.solve(pose)
        s = "l" if leg[0] == "L" else "r"
        d, t = (("hand_", "paw_") if leg[1] == "F" else ("foot_", "toe_"))
        d, t = d + s, t + s
        dd = D[d] @ r.dir0[d]
        td = D[t] @ r.dir0[t]
        return Pp[t].copy(), dd / np.linalg.norm(dd), td / np.linalg.norm(td)

    def ik_morph(self, body, legs_w, scaps=None, elbow_down=0.0):
        """A pose with its legs solved onto world targets: body is the pose of the body (its legs ignored); legs_w:
        leg -> (paw joint, distal direction, toes direction) in the world. Two-bone IK of the upper bones onto the
        wrist / hock (the elbow back, the knee forward), given as "body" legs. elbow_down: the elbows' pole tipped toward
        the ground in the world (a chest pitched down onto its forelegs, lying down front first: the chest's own back
        pointed up and folded the elbows the wrong way)."""
        r = self.r
        p = copy_pose(body)
        for leg in LEGS:
            p["legs"][leg] = dict(body=[(0, 0, -0.1)] * 4, scap=(scaps or {}).get(leg, 0.0)) if leg[1] == "F" else dict(body=[(0, 0, -0.1)] * 4)
        D, Pp = r.solve(p)
        sb = self.H / 0.25
        for leg, (paw, dd, td) in legs_w.items():
            s = "l" if leg[0] == "L" else "r"
            k = 1.0 if s == "l" else -1.0
            front = leg[1] == "F"
            names = [n + "_" + s for n in (("upperarm", "forearm", "hand", "paw") if front else ("thigh", "shin", "foot", "toe"))]
            par = "chest" if front else "pelvis"
            top = Pp[names[0]]
            mid = paw - dd * r.len[names[2]]
            pole = D[par] @ (np.array([-1.0, 0.15 * k, 0.0]) if front else np.array([1.0, 0.1 * k, 0.0]))
            if front and elbow_down > 0.0:
                pole = pole / np.linalg.norm(pole) + np.array([0.0, 0.0, -elbow_down])
            j1 = two_bone(top, mid, r.len[names[0]], r.len[names[1]], pole)
            pts = [j1, mid, paw, paw + td * r.len[names[3]]]
            Dinv = D[par].T
            out = []
            for q in pts:
                q = Dinv @ (q - top) / sb
                out.append((q[0], q[1] * k, q[2]))
            p["legs"][leg] = dict(body=out, scap=(scaps or {}).get(leg, 0.0)) if front else dict(body=out)
        return p

    def chain(self, front, dirs):
        """A leg's posed joints for a "body" leg (Rig.leg_points) from the directions of its four bones in the body's
        frame (forward, left/outward, up; the left side's, mirrored for the right), each bone at its own length: the
        points then fall where the bones end (points at made-up distances overshot and bent the next bone back)."""
        names = ("upperarm", "forearm", "hand", "paw") if front else ("thigh", "shin", "foot", "toe")
        sb = self.H / 0.25
        pos = np.zeros(3)
        pts = []
        for n, d in zip(names, dirs):
            d = np.asarray(d, float)
            pos = pos + d / np.linalg.norm(d) * self.r.len[n + "_l"] / sb
            pts.append(tuple(pos))
        return pts

    @staticmethod
    def ang(deg, out=0.0):
        """a direction in the side view, deg above forward (-90 straight down), with a little outward"""
        a = math.radians(deg)
        return (math.cos(a), out, math.sin(a))

    # --------------------------------------------------------------- gaits
    def frames(self, seconds, minimum=4):
        """seconds rounded to a whole number of frames"""
        return max(int(round(seconds * self.FPS)), minimum) / self.FPS

    def gait(self, name, period, stride, duty, phases, lift, bob, gallop=0.0, low=0.0, track=0.3, side=0.08, flex=0.0,
             neck=-0.05, head=0.08, nod=0.03, tail=None, tail_amp=(0.1, 0.1), steady=0.6, register=False, scap=0.35,
             tail_tip=0.0):
        """One stride cycle in place. stride: the ground the body covers in a cycle (cat- or laika-sized metres, scaled
        by the withers); duty: the part of the cycle a foot is down; track: how far the feet come in under the body (0
        as they stand, 1 on the centre line); side: the back's side bend (rad); flex: the back's flexion and extension
        (galloping); neck, head: their carriage; nod: the head's nod with the fore feet (walk, trot); tail: (lift, curl)
        for a cat; tail_amp: (side sway, up-and-down) of the tail; steady: how much of the body's pitch the head takes
        back out (the eyes kept level); register: the hind paw lands in the print its fore paw left (a cat's walk: the
        hind feet's stance moved so they meet it exactly); scap: how far the shoulder blades swing with the legs (a cat's
        roll above the back as it walks); tail_tip: a cat's tip flicking up a moment after each sway.

        A planted paw moves back under the body exactly at the clip's speed (no slide once played at rate = speed /
        clip speed): it is down for duty * period and travels stride * duty. It lands flat, takes the weight (the
        carpus giving a little), then rolls over its toes (heel first up) and leaves the ground at the ground's speed,
        swings forward folded (a Hermite curve that leaves and meets the ground at the ground's speed: a reach and a
        little pull back before the touch-down) and lands flat again. The body rises and falls by the load on the legs
        (the walk vaults over a planted leg, the trot and the gallop sink into it), pitches by the load fore against
        hind, rolls and sways towards the loaded side; the back bends sideways by where the feet are (concave on the
        side whose fore and hind feet are closest), and galloping flexes and stretches with the hind feet reaching
        under and the fore feet reaching out. The neck nods with the fore feet, the head keeps the eyes level, the
        ears and the tail follow through, a little late."""
        r, H = self.r, self.H
        size = H / (0.25 if self.cat else 0.55)
        period = self.frames(period)
        stride *= size
        speed = stride / period
        self.speeds[name] = speed
        base = r.neutral()
        step = stride * duty
        walking = duty >= 0.5
        lowz = -low * H
        peel = 0.22                     # the last part of the stance: rolling over the toes
        legs = {}
        for leg in LEGS:
            front = leg[1] == "F"
            f0 = r.rest_foot(leg)
            if low:
                # stalking: the legs flexed under a low body, the feet a little wider and further under
                f0 = f0 + np.array([(-0.02 if front else 0.025) * size, 0.006 * np.sign(f0[1]) * size, 0])
            d0 = r.rest_toes(leg)
            lp = r.len[r.toe_bone(leg)]
            a0 = math.atan2(-d0[2], d0[0])
            a1 = a0 + (1.0 if front else 0.8)
            xc = f0[0] + (0.0 if not gallop else (0.06 if front else -0.04) * step)
            y = f0[1] * (1.0 - track)
            tipz = f0[2] - lp * math.sin(a0)
            hd0 = r.rest_hand(leg) if front else None
            s_ = "l" if leg[0] == "L" else "r"
            hgt = float(r.head0[("upperarm_" if front else "thigh_") + s_][2] - f0[2])
            legs[leg] = dict(front=front, f0=f0, d0=d0, lp=lp, a0=a0, a1=a1, xc=xc, y=y, tipz=tipz, hd0=hd0, hgt=hgt)
        if register:
            # direct register (2026-12-22 pets): a hind paw lands where the fore paw of its side landed (the print
            # carried back by the ground in between); the hind stance is moved by the miss (a cm or two)
            for hl, fl in (("LH", "LF"), ("RH", "RF")):
                lag = (phases[hl] - phases[fl]) % 1.0
                print_x = legs[fl]["xc"] + step * 0.5 - stride * lag
                legs[hl]["xc"] += print_x - (legs[hl]["xc"] + step * 0.5)
                legs[hl]["y"] = legs[fl]["y"]

        def toes_at(a):
            return np.array([math.cos(a), 0.0, -math.sin(a)])

        def track_at(leg, ph):
            """(paw target, toes, hand, fore-aft place in -0.5..0.5, load 0..1)"""
            g = legs[leg]
            front = g["front"]
            q = (ph - phases[leg]) % 1.0
            lp, a0, a1 = g["lp"], g["a0"], g["a1"]
            if q < duty:
                u = q / duty
                tipx = g["xc"] + step * (0.5 - u) + g["d0"][0] * lp
                k = max(0.0, (u - (1.0 - peel)) / peel)
                a = a0 + (a1 - a0) * k * k
                pos = np.array([tipx - lp * math.cos(a), g["y"], g["tipz"] + lp * math.sin(a)])
                hand = None
                if front:
                    # the pastern leans with the leg over the planted paw, the carpus gives under the load, then flexes
                    # as the paw rolls over
                    phi = math.atan2((0.5 - u) * step, g["hgt"])
                    hand = ry(-0.8 * phi) @ g["hd0"] + np.array([0.18 * math.sin(math.pi * u) * (1.3 if gallop else 1.0)
                                                                  - 0.45 * k * k - 0.9 * low, 0, 0])
                    hand = hand / np.linalg.norm(hand)
                return pos, toes_at(a), hand, 0.5 - u, math.sin(math.pi * u)
            u = (q - duty) / (1.0 - duty)
            xs = g["xc"] - step * 0.5 + g["d0"][0] * lp - lp * math.cos(a1)
            zs = g["tipz"] + lp * math.sin(a1)
            xe = g["xc"] + step * 0.5
            m = -stride * (1.0 - duty)          # the ground's speed, in the swing's time
            h00, h10 = 2 * u ** 3 - 3 * u ** 2 + 1, u ** 3 - 2 * u ** 2 + u
            h01, h11 = -2 * u ** 3 + 3 * u ** 2, u ** 3 - u ** 2
            x = h00 * xs + h10 * m + h01 * xe + h11 * m
            # (to the power 1.25: the paw comes down onto the ground softly instead of slamming into it at ~1 m/s)
            bump = math.sin(math.pi * u ** (0.8 if front else 0.95)) ** 1.25
            z = g["f0"][2] + (zs - g["f0"][2]) * h00 + lift * H * bump
            e = smoothstep(u)
            # (squared: the leg unfolds into the landing smoothly; the plain sine's kink snapped the elbow open)
            fold = math.sin(math.pi * min(u * 1.2, 1.0)) ** 2
            toes = toes_at(a1) * (1 - e) + g["d0"] * e + (np.array([-0.8, 0, -0.9]) if front else np.array([-0.2, 0, -0.7])) * fold
            toes = toes / np.linalg.norm(toes)
            hand = None
            if front:
                phi = math.atan2(-0.5 * step, g["hgt"])
                hs = ry(-0.8 * phi) @ g["hd0"] + np.array([-0.45, 0, 0])
                hs = hs / np.linalg.norm(hs)
                # (it lands as the stance takes it: leaning with the leg reaching forward; landing on the bind pose's
                # pastern snapped it over at the touch-down, a jolt on every step)
                hl = ry(-0.8 * math.atan2(0.5 * step, g["hgt"])) @ g["hd0"]
                hand = hs * (1 - e) + hl * e + np.array([-1.3, 0, 0.55]) * fold * (1.15 if gallop else 1.0)
                hand = hand / np.linalg.norm(hand)
            xn = (x - g["xc"]) / max(step, 1e-6)
            return np.array([x, g["y"], z]), toes, hand, max(-0.5, min(0.5, xn)), 0.0

        # the body's signals over a cycle, for their scale and phase
        NS = 120
        ss = [i / NS for i in range(NS)]

        def raw(ph):
            T = {leg: track_at(leg, ph) for leg in LEGS}
            fl = T["LF"][4] + T["RF"][4]
            hl = T["LH"][4] + T["RH"][4]
            lat = (T["LF"][4] + T["LH"][4]) - (T["RF"][4] + T["RH"][4])
            bend = (T["LH"][3] - T["RH"][3]) - (T["LF"][3] - T["RF"][3])
            reach = (T["LH"][3] + T["RH"][3]) - (T["LF"][3] + T["RF"][3])
            twist = (T["LF"][4] - T["RF"][4]) - (T["LH"][4] - T["RH"][4])
            return T, np.array([fl, hl, lat, bend, reach, twist])

        S = np.array([raw(x)[1] for x in ss])
        mean = S.mean(axis=0)
        amp = np.maximum((S.max(axis=0) - S.min(axis=0)) * 0.5, 1e-6)

        def first_phase(col):
            c = S[:, col] - mean[col]
            z_ = np.sum(c * np.exp(-2j * np.pi * np.arange(NS) / NS))
            return float(np.angle(z_))

        bend_ph = first_phase(3)
        sgn = 1.0 if walking else -1.0
        body_len = float(np.linalg.norm(r.head0["chest"] - r.head0["pelvis"]))
        hb = 0.5 * float((amp[0] + amp[1]) * 0.5 + 1e-6)

        def sig(ph):
            return (raw(ph % 1.0)[1] - mean) / amp

        def fn(t):
            ph = (t / period) % 1.0
            w = 2 * math.pi * ph
            T, _ = raw(ph)
            n = (raw(ph)[1] - mean) / amp
            p = copy_pose(base)
            for leg in LEGS:
                pos, toes, hand, xn, load = T[leg]
                L = p["legs"][leg]
                L["foot"] = pos
                L["toes"] = toes
                if legs[leg]["front"]:
                    L["hand"] = hand
                    L["soft"] = 0.03
                    # the shoulder blade swings with the leg
                    L["scap"] = -scap * xn * (1.0 + gallop * 0.6)
            # up and down: each end of the body by the load on its legs (the walk rises over a planted leg, the
            # running gaits sink into it), the pitch from the two ends
            zf = sgn * bob * size * n[0]
            zh = sgn * bob * size * n[1]
            ylat = (0.004 if walking else 0.002) * size * n[2]
            p["offset"] = (0.0, ylat, lowz + (zf + zh) * 0.5)
            pitch = (zh - zf) / body_len * (0.5 if walking else 1.0)
            p["pitch"] = pitch
            # the body leans away from a lifted leg, the shoulders roll against the hips
            p["roll"] = (0.025 if walking else 0.012) * n[2] * (1 - gallop)
            p["spine_twist"] = 0.04 * n[5] * (1 - gallop)
            p["spine_side"] = side * n[3]
            if gallop:
                p["spine_flex"] = flex * n[4]
            else:
                # a little give in the back with each step
                p["spine_flex"] = 0.025 * (n[0] + n[1]) * 0.5 * (-sgn)
            # the neck: carried, a nod with the fore feet (a little late), the head kept level and looking ahead
            nl = sig(ph - 0.06)
            p["neck_pitch"] = neck + nod * nl[0] * sgn - (0.0 if gallop else 0.0)
            if gallop:
                p["neck_pitch"] = neck - 0.06 * nl[4]
            p["head_pitch"] = head + steady * (pitch + p["spine_flex"] * 0.6) - 0.5 * (p["neck_pitch"] - neck)
            p["neck_yaw"] = -0.45 * p["spine_side"]
            p["head_yaw"] = -0.35 * p["spine_side"]
            if low:
                p["ears"] = dict(l=[0.1, 0.0, 0.0], r=[0.1, 0.0, 0.0])
            # the ears follow the head's bounce a moment late (a drop ear's tip flops)
            el = sig(ph - 0.14)
            eb = (0.04 if walking else 0.08 + 0.08 * gallop) * (el[0] + el[1]) * 0.5
            for s_ in ("l", "r"):
                e = p["ears"][s_]
                p["ears"][s_] = [e[0] + eb, e[1], e[2] + (3.0 * eb if r.drop_ears else 0.0)]
            # the tail: its carriage, a side sway against the hips and an up-and-down wave, both running out to the tip
            if self.cat:
                tl, tc = tail
                p["tail_lift"], p["tail_curl"] = tl, tc
            else:
                self.dog_tail(p, 0.0, 0.0, moving=1.0 + gallop)
            p["tail_wave"] = tail_amp[0]
            p["tail_phase"] = w + bend_ph + math.pi * 0.85
            p["tail_vwave"] = tail_amp[1]
            p["tail_vphase"] = (w if gallop else 2 * w) - 0.9
            if tail_tip:
                # the tip's own flick up and back each step, late (a cat walking: the curl at the end of a low tail)
                p["tail_curl"] += tail_tip * (0.5 + 0.5 * math.sin(2 * w - 2.0))
            return p
        self.clips[name] = (period, True, fn)

    def dog_tail(self, p, w, wag, moving=0.0):
        breed = self.r.b.get("name", "")
        if breed == "Maru":
            # her plume is carried up in a loose curve: her generated tail hangs at rest, and bending it much further
            # than this shears the mesh into a flat fan
            p["tail_lift"] = 0.75
            p["tail_curl"] = 0.7
        elif breed in ("Laika", "Mutt"):
            p["tail_lift"] = 1.05
            p["tail_curl"] = 2.4 if breed == "Laika" else 1.2
        else:
            # a shepherd's tail hangs low (a generated body's rest tail already hangs: lift it a little off the legs)
            p["tail_lift"] = (0.35 if self.r.b.get("gen") else -0.55) + 0.15 * min(moving, 1.0)
            p["tail_curl"] = -0.4
        p["tail_wave"] = wag
        p["tail_phase"] = w * 1.5

    # --------------------------------------------------------------- still poses and one-shots
    def statics(self):
        r, H, cat = self.r, self.H, self.cat
        size = H / (0.25 if cat else 0.55)
        J = r.b["joints"]
        stand = r.neutral()
        if cat:
            stand["tail_lift"], stand["tail_curl"] = 0.25, 0.6
        else:
            self.dog_tail(stand, 0.0, 0.05)
        hip_z = J["thigh"][2]
        TAU = 2 * math.pi

        def loop(name, seconds, fn):
            # a whole number of frames; fn is periodic over exactly that
            self.clips[name] = (self.frames(seconds), True, fn)

        def once(name, seconds, fn):
            self.clips[name] = (seconds, False, fn)

        def pulse(t, T, at, width):
            """a bump at `at` seconds, width ~ seconds, repeating every T (no seam)"""
            d = ((t - at + T * 0.5) % T) - T * 0.5
            return math.exp(-(d / width) ** 2)

        def breathe(p, ph, amp=1.0):
            """a breath (ph 0..1 over one): the ribs widen and the back lifts a little as it breathes in"""
            b = 0.5 - 0.5 * math.cos(TAU * ph)
            b = b ** 1.4                     # in quicker than out
            p["scale"] = dict(p.get("scale") or {})
            p["scale"]["chest"] = p["scale"].get("chest", 1.0) * (1.0 + 0.022 * amp * b)
            p["scale"]["spine_02"] = p["scale"].get("spine_02", 1.0) * (1.0 + 0.016 * amp * b)
            p["spine_flex"] = p.get("spine_flex", 0.0) + 0.012 * amp * b
            return p

        def flick(p, t, T, at, side, amp=0.35):
            k = pulse(t, T, at, 0.07)
            e = list(p["ears"][side])
            e[0] += amp * k
            if r.drop_ears and len(e) > 2:
                e[2] += amp * 0.6 * k
            p["ears"][side] = e

        def wag(p, t, T, cycles, amp):
            """the tail's own sway, a whole number of times over the clip"""
            p["tail_wave"] = amp
            p["tail_phase"] = TAU * cycles * t / T

        # Idle: standing at ease: three breaths, the weight shifting round the four feet (they stay put), a look round,
        # an ear flicked now and then, the tail's slow sway
        T_IDLE = 6.0

        def idle(t):
            p = copy_pose(stand)
            k = TAU * t / T_IDLE
            sx = 0.006 * size * math.sin(k)
            sy = 0.005 * size * math.sin(k + 1.3)
            p["offset"] = (sx, sy, -0.002 * size * (0.5 - 0.5 * math.cos(2 * k)))
            p["roll"] = 2.5 * sy / size * (0.25 if cat else 0.55) / max(H, 1e-3) * 0.1
            p["spine_side"] = -0.6 * sy / size
            breathe(p, 3 * t / T_IDLE)
            p["head_yaw"] = 0.22 * math.sin(k) + 0.1 * math.sin(2 * k + 0.7)
            p["neck_yaw"] = 0.3 * p["head_yaw"]
            p["head_pitch"] = 0.05 + 0.04 * math.sin(2 * k + 2.0)
            p["head_roll"] = 0.04 * math.sin(k + 0.5)
            for s_ in ("l", "r"):
                p["ears"][s_] = [0.08 * math.sin(k + (1.0 if s_ == "l" else 2.4)), 0.0, 0.0]
            flick(p, t, T_IDLE, 1.7, "l")
            flick(p, t, T_IDLE, 4.3, "r")
            if cat:
                wag(p, t, T_IDLE, 1, 0.18)
            else:
                wag(p, t, T_IDLE, 2, 0.08)
            p["tail_vwave"] = 0.04
            p["tail_vphase"] = k
            return p
        loop("Idle", T_IDLE, idle)

        # Watch: alert, head up and forward, ears pricked and turning to a sound, held still; the tail tip twitches (cats)
        def watch(t):
            p = copy_pose(stand)
            k = TAU * t / 2.0
            p["neck_pitch"] = 0.2
            p["head_pitch"] = -0.05
            p["head_yaw"] = 0.05 * math.sin(k)
            p["ears"] = dict(l=[-0.15, 0.0, 0.0], r=[-0.15 + 0.2 * pulse(t, 2.0, 1.1, 0.25), 0.0, 0.0])
            p["offset"] = (0.003 * size, 0.0, 0.01 * size)
            breathe(p, t / 2.0, 0.6)
            if cat:
                p["tail_lift"], p["tail_curl"] = -0.1, -0.3
                p["tail_wave"] = 0.06 + 0.1 * math.sin(k) ** 2
                p["tail_phase"] = 3 * k
            else:
                wag(p, t, 2.0, 2, 0.05)
            return p
        loop("Watch", 2.0, watch)

        def nose_to(p, z, head_deg):
            """the neck lowered and the head tipped so the muzzle (the lower of the nose and the chin) is z over the
            ground, the head held head_deg below the horizon (the head turns with the neck: for each neck pitch the
            head's own pitch is set back to head_deg, so the muzzle's height goes down steadily with the neck and a
            bisection finds it; the neck no steeper than 72 deg down: past that the skin crumples at the withers)"""
            ha = math.radians(head_deg)

            def at(npitch):
                p["neck_pitch"], p["head_pitch"] = npitch, 0.0
                D, Pp = r.solve(p)
                hd = D["head"] @ r.dir0["head"]
                p["head_pitch"] = -ha - math.atan2(hd[2], hd[0])
                D, Pp = r.solve(p)
                nd = Pp["head"] - Pp["neck_01"]
                steep = math.atan2(-nd[2], nd[0]) > math.radians(72)
                return min((Pp["head"] + D["head"] @ r.dir0["head"])[2], (Pp["jaw"] + D["jaw"] @ r.dir0["jaw"])[2]), steep

            lo, hi = -3.0, 0.6
            for _ in range(26):
                mid = (lo + hi) * 0.5
                nz, steep = at(mid)
                if nz > z and not steep:
                    hi = mid
                else:
                    lo = mid
            at(hi)
            return p

        # Sniff: the neck right down and the nose working along the ground just ahead of the forepaws (quick sniffs,
        # moving a little side to side), the chest lowered over forelegs a little bent and splayed, the back sloping
        # down to the shoulders, the tail going. (round 2: the nose had stopped 25-37 cm over the ground: the neck
        # stayed level and the head hung straight down off it)
        def sniff_base(eat):
            p = copy_pose(stand)
            p["pitch"] = 0.17 if eat else 0.14
            p["offset"] = (0.01 * size, 0.0, -(0.03 if eat else 0.022) * size)
            for leg in ("LF", "RF"):
                f = r.rest_foot(leg)
                p["legs"][leg]["foot"] = f + np.array([0.015 * size, 0.008 * size * np.sign(f[1]), 0])
                p["legs"][leg]["hand"] = r.rest_hand(leg) + np.array([0.12, 0, 0])
            p["spine_flex"] = -0.05
            p["head_pitch"] = 0.0
            z, hdeg = (0.055 if eat else 0.06) * H, (74.0 if eat else 64.0)
            half = 0.5 * float(np.linalg.norm(r.head0["chest"] - r.head0["pelvis"]))
            for _ in range(12):
                nose_to(p, z, hdeg)
                D, Pp = r.solve(p)
                miss = min((Pp["head"] + D["head"] @ r.dir0["head"])[2], (Pp["jaw"] + D["jaw"] @ r.dir0["jaw"])[2]) - z
                if miss < 0.002 * size:
                    break
                # a short neck (the laika's, a cat's): the forelegs bend more, the chest going down and the back
                # tipping forward, until the muzzle gets there
                o = p["offset"]
                p["offset"] = (o[0], o[1], o[2] - 0.22 * miss)
                p["pitch"] += 0.2 * miss / half
            return p
        sniff0, eat0 = sniff_base(False), sniff_base(True)

        def sniff(t):
            p = copy_pose(sniff0)
            k = TAU * t / 2.0
            # the nose sweeping side to side, quick sniffs bobbing it (up only: it never goes into the ground)
            p["head_pitch"] += 0.06 * (0.5 + 0.5 * math.sin(6 * k)) + 0.04 * (0.5 - 0.5 * math.cos(k))
            p["head_yaw"] = 0.22 * math.sin(k)
            p["neck_yaw"] = 0.14 * math.sin(k)
            p["head_roll"] = -0.1 * math.sin(k)
            p["ears"] = dict(l=[-0.1, 0.0, 0.0], r=[-0.1, 0.0, 0.0])
            if cat:
                wag(p, t, 2.0, 1, 0.1)
            else:
                wag(p, t, 2.0, 3, 0.18)
            return p
        loop("Sniff", 2.0, sniff)

        # Eat: the muzzle down in the bowl (on the ground), chewing (four bites, the head lifting a little with each),
        # the ears back a little
        def eat(t):
            p = copy_pose(eat0)
            k = TAU * t / 2.0
            p["head_pitch"] += 0.07 * (0.5 + 0.5 * math.sin(4 * k))
            p["neck_pitch"] += 0.03 * (0.5 + 0.5 * math.sin(4 * k - 0.6))
            p["head_yaw"] = 0.05 * math.sin(k)
            p["jaw"] = 0.13 * max(0.0, math.sin(4 * k))
            p["ears"] = dict(l=[0.25, 0.1, 0.0], r=[0.25, 0.1, 0.0])
            if not cat:
                wag(p, t, 2.0, 2, 0.08)
            return p
        loop("Eat", 2.0, eat)

        # SniffHand: the nose put out to a hand held low in front (the overlay turns the head onto the hand itself):
        # the weight forward over the forepaws, the neck stretched out, quick sniffs (the nose bobbing), the ears
        # forward; a dog's tail going slowly, a cat's held still with the tip turning
        T_SH = 2.0

        def sniff_hand(t):
            p = copy_pose(stand)
            k = TAU * t / T_SH
            p["offset"] = (0.022 * size, 0.0, -0.01 * size)
            p["pitch"] = 0.05
            for leg in ("LH", "RH"):
                p["legs"][leg]["foot"] = r.rest_foot(leg) + np.array([0.0, 0, 0])
            p["neck_pitch"] = -0.05
            p["head_pitch"] = -0.02 + 0.035 * max(0.0, math.sin(5 * k)) + 0.02 * math.sin(k)
            p["head_yaw"] = 0.04 * math.sin(k)
            p["ears"] = dict(l=[-0.18, 0.0, 0.0], r=[-0.18, 0.0, 0.0])
            breathe(p, 2 * t / T_SH, 0.5)
            if cat:
                p["tail_lift"], p["tail_curl"] = 0.2, 0.5
                p["tail_wave"] = 0.06
                p["tail_phase"] = k
            else:
                wag(p, t, T_SH, 3, 0.25)
            return p
        loop("SniffHand", T_SH, sniff_hand)

        # Sit: haunches down, the hind legs folded, the front legs straight; tail round the feet (cats) or on the ground
        def sit_pose():
            p = copy_pose(stand)
            ang = 0.62 if cat else 0.55
            p["pitch"] = -ang
            p["pivot"] = (J["pelvis"][0] - r.pivot[0], 0, 0)
            # drop so the haunches touch the ground; the body settles back over the hind paws (round 2: it went
            # forward and the hind paws reached far out in front, 0.4 x the withers' shuffle sitting down)
            p["offset"] = (0.0 if cat else -0.02 * size, 0.0, -(hip_z * (0.62 if cat else 0.5)))
            p["spine_flex"] = 0.12
            p["neck_pitch"] = -0.05 if cat else 0.1
            p["head_pitch"] = -0.35 if cat else -0.3
            for leg in ("LH", "RH"):
                # the thigh forward and down, the stifle low, the hock on the ground under the haunch, the metatarsus
                # flat forward (a thigh level with the hip put the hock 19 cm in front of it)
                p["legs"][leg] = dict(mode="sit", thigh=12.0 if cat else 30.0)
            for leg in ("LF", "RF"):
                f = r.rest_foot(leg)
                p["legs"][leg]["foot"] = f + np.array([-0.045 * size, 0.0, 0.0])
                p["legs"][leg]["hand"] = (0.15, 0, -1.0)
            if cat:
                p["tail_lift"], p["tail_curl"], p["tail_side"] = -1.2, 0.0, 2.4
            else:
                # the tail out behind and round to one side on the ground (-1.1 tucked it forward under the haunches)
                p["tail_lift"], p["tail_curl"], p["tail_side"] = -0.4, 0.0, 0.6
            return p
        sit = sit_pose()

        # (sitting: three breaths, a look round, the weight settling side to side, an ear flicked, the tail tip)
        def sitf(t):
            p = copy_pose(sit)
            k = TAU * t / 6.0
            p["head_yaw"] = 0.3 * math.sin(k) + 0.08 * math.sin(3 * k + 1.0)
            p["neck_yaw"] = 0.25 * p["head_yaw"]
            p["head_pitch"] += 0.04 * math.sin(2 * k + 0.4)
            p["roll"] = 0.012 * math.sin(k + 2.0)
            breathe(p, 3 * t / 6.0)
            flick(p, t, 6.0, 3.6, "l", 0.3)
            p["tail_wave"] = 0.05 if not cat else 0.08 + 0.06 * math.sin(k) ** 2
            p["tail_phase"] = TAU * 2 * t / 6.0
            return p
        loop("Sit", 6.0, sitf)

        # Rest: lying with the head up (a cat's loaf, paws tucked; a dog on its chest with the forelegs out)
        def rest_pose():
            p = copy_pose(stand)
            belly = r.b["trunk"][5][2] if cat else r.b["trunk"][6][2]
            p["offset"] = (0.0, 0.0, -belly * 0.92)
            p["neck_pitch"] = 0.0 if cat else 0.18
            p["head_pitch"] = 0.05
            for leg in ("LF", "RF"):
                # (a cat: the forepaws folded back under the chest, a loaf; 2026-12-22 pets: they lay out in front, a
                # dog's sphinx)
                p["legs"][leg] = dict(mode="loaf", scap=0.1, back=0.75, reach=0.85) if cat else dict(mode="sphinx", scap=0.0, back=0.8)
            for leg in ("LH", "RH"):
                p["legs"][leg] = dict(mode="tuck", thigh=30.0)
            if cat:
                p["neck_pitch"] = -0.08
                p["tail_lift"], p["tail_curl"], p["tail_side"] = -0.5, 0.0, 1.6
            else:
                p["tail_lift"], p["tail_curl"], p["tail_side"] = -0.5, 0.0, 0.8
                p["spine_side"] = 0.15
            # (lying at ease the lids hang a little: the engine blinks over it, slower lying)
            p["lid"] = 0.15
            return p
        rest = rest_pose()

        # (lying: four slow breaths, the head turning to look and dipping, an ear flicked at a fly, the tail tip)
        def restf(t):
            p = copy_pose(rest)
            k = TAU * t / 8.0
            breathe(p, 4 * t / 8.0, 1.2)
            p["head_yaw"] = 0.28 * math.sin(k) + 0.06 * math.sin(3 * k)
            p["neck_yaw"] = 0.3 * p["head_yaw"]
            p["head_pitch"] += -0.05 * (0.5 - 0.5 * math.cos(2 * k))
            p["neck_pitch"] += -0.04 * (0.5 - 0.5 * math.cos(2 * k))
            flick(p, t, 8.0, 5.2, "r", 0.3)
            flick(p, t, 8.0, 5.45, "r", 0.2)
            p["tail_wave"] = 0.06 if cat else 0.03
            p["tail_phase"] = TAU * 2 * t / 8.0
            return p
        loop("Rest", 8.0, restf)

        # Transitions (one-shots the engine plays between a standing clip and Sit or Rest, AAnimalActor::UpdateClip):
        # they start on the first frame of Idle and end on the first frame of Sit / Rest, so the hand-overs are short.
        # The body moves between the two poses; each paw goes from where it stands to where it will be, on the ground,
        # lifted only when it steps (IK onto it: no paw through the ground)
        idle0, sit0, rest0 = idle(0.0), sitf(0.0), restf(0.0)
        W = {nm: {leg: self.leg_world(q, leg) for leg in LEGS} for nm, q in (("idle", idle0), ("sit", sit0), ("rest", rest0))}

        def window(u, a, b):
            return smoothstep((u - a) / (b - a))

        def nlerp(a, b, e):
            v = lerp(a, b, e)
            return v / np.linalg.norm(v)

        def legs_between(A, B, prog, lift):
            """each paw from A to B in steps (round 2: it slid along the ground with a little hop in the middle, the
            planted toes dragging 8-23 cm/s): a step lifts the paw first, carries it and puts it down from above; a
            long way (over a third of the withers) goes in two steps. The paw's angles turn with the steps."""
            out = {}
            for leg in LEGS:
                e = prog[leg]
                pa, da, ta = A[leg]
                pb, db, tb = B[leg]
                dist = float(np.linalg.norm((pb - pa)[:2]))
                n = 1 if dist < 0.36 * H else 2
                k = min(int(e * n), n - 1)
                sub = e * n - k
                hx = (k + smoothstep((sub - 0.18) / 0.64)) / n
                up = lift.get(leg, 0.0) * H * math.sin(math.pi * sub) ** 0.7 if dist > 0.01 * H else 0.0
                paw = lerp(pa, pb, hx) + np.array([0, 0, up])
                out[leg] = (paw, nlerp(da, db, e), nlerp(ta, tb, e))
            return out

        def body_between(a, b, e, eh, et):
            p = blend(a, b, e)
            for k_ in ("neck_pitch", "head_pitch", "head_yaw", "neck_yaw"):
                p[k_] = lerp(a[k_], b[k_], eh)
            for k_ in ("tail_lift", "tail_curl", "tail_side"):
                p[k_] = lerp(a[k_], b[k_], et)
            return p

        def scaps(a, b, e):
            return {leg: lerp(a["legs"][leg].get("scap", 0.0), b["legs"][leg].get("scap", 0.0), e) for leg in ("LF", "RF")}

        # (2026-12-23) The body no longer blends linearly between the two poses: the hips' and the withers' heights each
        # follow a curve of their own (body_arc solves the body's height and pitch onto them), so the haunches go down
        # and back first while the front stays, then the chest settles; standing up the front pushes and the hind
        # legs then extend; a dog lies down front first (the forelegs fold, the chest goes down, then the hips), a cat
        # sinks as a loaf. Each ends with a slight overshoot and settle (ease_back), the head keeps its line through
        # the body's pitch (counter-turned) and leads or lags it a little.
        def ease_back(x, c=1.0):
            """0..1 smooth in, overshooting by ~3.7% x c (c 1: 3.7%, 0.5: ~1%) and settling, still at both ends"""
            t_ = smoothstep(x) - 1.0
            return 1.0 + (c + 1.0) * t_ ** 3 + c * t_ ** 2

        def bump(u, a, b):
            """0 -> 1 -> 0 over u in a..b"""
            x = min(max((u - a) / (b - a), 0.0), 1.0)
            return math.sin(math.pi * x) ** 2

        def heights(p):
            _D, P_ = r.solve(p)
            return np.array([P_["pelvis"][2], P_["neck_01"][2]])

        HT = {nm: heights(q) for nm, q in (("idle", idle0), ("sit", sit0), ("rest", rest0))}

        def body_arc(a, b, e, eh, et, hip, front, A, B_, dx=0.0, head=0.0):
            """body_between(a, b, ...), then the body's height and pitch solved (Newton, two steps) so the hips are at
            hip and the withers at front of the way from pose A's heights to pose B_'s; dx moves the body along (m),
            head turns the head and neck (+ nose up) on top of keeping their line through the change of pitch"""
            p = body_between(a, b, e, eh, et)
            p["offset"] = (p["offset"][0] + dx, p["offset"][1], p["offset"][2])
            want = np.array([lerp(HT[A][0], HT[B_][0], hip), lerp(HT[A][1], HT[B_][1], front)])
            pitch_lin = p["pitch"]
            h0 = heights(p)
            for it in range(2):
                if it == 0:
                    q = copy_pose(p)
                    q["offset"] = (q["offset"][0], q["offset"][1], q["offset"][2] + 0.01)
                    jz = (heights(q) - h0) / 0.01
                    q = copy_pose(p)
                    q["pitch"] += 0.02
                    jp = (heights(q) - h0) / 0.02
                    Jm = np.stack([jz, jp], axis=1)
                if abs(np.linalg.det(Jm)) < 1e-6:
                    break
                dz, dp = np.linalg.solve(Jm, want - h0)
                p["offset"] = (p["offset"][0], p["offset"][1], p["offset"][2] + dz)
                p["pitch"] += dp
                h0 = heights(p)
            # the head keeps most of its line while the body pitches off its plain blend (pitch + = nose down)
            turn = p["pitch"] - pitch_lin
            p["neck_pitch"] += 0.35 * turn + 0.4 * head
            p["head_pitch"] += 0.35 * turn + 0.6 * head
            return p

        # SitDown: the haunches go down and back first, the hind paws shuffling forward under them, while the withers
        # stay; then the chest settles back onto straightened forelegs, the fore paws stepping back under it, the hips
        # sinking a touch past and settling; the head dips forward as the hips go back, then comes up
        T_SD = 1.1

        def sit_down(t):
            u = t / T_SD
            e = window(u, 0.0, 0.85)
            hip = ease_back((u - 0.08) / 0.66, 0.6 if cat else 1.0)
            front = ease_back((u - 0.28) / 0.64, 0.6)
            p = body_arc(idle0, sit0, e, window(u, 0.2, 1.0), window(u, 0.3, 1.0), hip, front, "idle", "sit",
                         dx=-0.035 * size * bump(u, 0.0, 0.75), head=-0.12 * bump(u, 0.05, 0.6))
            prog = {"LH": window(u, 0.0, 0.42), "RH": window(u, 0.1, 0.52), "LF": window(u, 0.28, 0.56), "RF": window(u, 0.36, 0.66)}
            return self.ik_morph(p, legs_between(W["idle"], W["sit"], prog, {"LH": 0.06, "RH": 0.06, "LF": 0.06, "RF": 0.06}),
                                 scaps(idle0, sit0, e))
        once("SitDown", T_SD, sit_down)

        # StandUp: the weight goes forward and the front pushes up (the fore paws step out), then the hind legs extend
        # and the hips rise past and settle; the head goes forward and down with the push, then up
        T_SU = 0.85

        def stand_up(t):
            u = t / T_SU
            e = window(u, 0.0, 0.8)
            front = ease_back((u - 0.06) / 0.5, 0.5)
            hip = ease_back((u - 0.22) / 0.6, 1.0)
            p = body_arc(sit0, idle0, e, window(u, 0.0, 0.9), window(u, 0.2, 1.0), hip, front, "sit", "idle",
                         dx=0.03 * size * bump(u, 0.12, 0.85), head=-0.14 * bump(u, 0.0, 0.55))
            prog = {"LF": window(u, 0.0, 0.3), "RF": window(u, 0.04, 0.36), "LH": window(u, 0.3, 0.75), "RH": window(u, 0.4, 0.85)}
            return self.ik_morph(p, legs_between(W["sit"], W["idle"], prog, {"LH": 0.05, "RH": 0.05, "LF": 0.06, "RF": 0.06}),
                                 scaps(sit0, idle0, e))
        once("StandUp", T_SU, stand_up)

        # LieDown: a dog goes down front first: the fore paws walk out, the forelegs fold and the chest goes down onto
        # the elbows (a bow), then the hips lower and the hind legs fold in under them; a cat sinks as a loaf, the
        # whole body at once (the hips a beat first), the paws drawn in under it. Both settle with a slight overshoot,
        # the head lowering a little with the chest and coming back up
        T_LD = 1.3 if cat else 1.7
        ELB = 0.0 if cat else 1.0          # (the elbows kept down under a chest pitched onto them)

        def lie_down(t):
            u = t / T_LD
            e = window(u, 0.05, 0.9)
            if cat:
                front = ease_back((u - 0.08) / 0.8, 0.6)
                hip = ease_back((u - 0.0) / 0.78, 0.6)
                prog = {"LF": window(u, 0.1, 0.55), "RF": window(u, 0.18, 0.63), "LH": window(u, 0.08, 0.6), "RH": window(u, 0.16, 0.68)}
                head = -0.06 * bump(u, 0.1, 0.8)
            else:
                front = ease_back((u - 0.1) / 0.52, 0.8)
                hip = ease_back((u - 0.4) / 0.53, 1.0)
                prog = {"LF": window(u, 0.04, 0.4), "RF": window(u, 0.12, 0.48), "LH": window(u, 0.42, 0.82), "RH": window(u, 0.5, 0.9)}
                head = -0.1 * bump(u, 0.1, 0.7)
            p = body_arc(idle0, rest0, e, window(u, 0.2, 1.0), window(u, 0.3, 1.0), hip, front, "idle", "rest", head=head)
            return self.ik_morph(p, legs_between(W["idle"], W["rest"], prog, {"LF": 0.05, "RF": 0.05, "LH": 0.04, "RH": 0.04}),
                                 scaps(idle0, rest0, e), elbow_down=ELB * bump(u, 0.0, 1.0))
        once("LieDown", T_LD, lie_down)

        # GetUp: the forelegs push the chest up first (the fore paws come back under it), then the hind legs extend and
        # the hips rise; a cat rises from its loaf more evenly; the head comes up with the push
        T_GU = 1.0 if cat else 1.1

        def get_up(t):
            u = t / T_GU
            e = window(u, 0.0, 0.85)
            if cat:
                front = ease_back(u / 0.7, 0.5)
                hip = ease_back((u - 0.1) / 0.7, 0.8)
                prog = {"LF": window(u, 0.0, 0.45), "RF": window(u, 0.08, 0.53), "LH": window(u, 0.15, 0.65), "RH": window(u, 0.22, 0.72)}
            else:
                front = ease_back(u / 0.5, 0.6)
                hip = ease_back((u - 0.28) / 0.58, 1.0)
                prog = {"LF": window(u, 0.0, 0.35), "RF": window(u, 0.08, 0.43), "LH": window(u, 0.3, 0.75), "RH": window(u, 0.38, 0.83)}
            p = body_arc(rest0, idle0, e, window(u, 0.0, 0.8), window(u, 0.2, 1.0), hip, front, "rest", "idle",
                         head=0.08 * bump(u, 0.0, 0.5))
            return self.ik_morph(p, legs_between(W["rest"], W["idle"], prog, {"LF": 0.05, "RF": 0.05, "LH": 0.05, "RH": 0.05}),
                                 scaps(rest0, idle0, e), elbow_down=ELB * bump(u, 0.0, 1.0))
        once("GetUp", T_GU, get_up)

        # Sleep: curled up nose to tail (round 2: rolled flat onto its side with the back flexed it read as a lump):
        # lying on the belly, the back bent round in a ring, the head turned
        # back along the flank and laid down on the ground by the hind feet, the forepaws and the hind legs drawn in
        # inside the ring, the tail wrapped round over the nose; two slow breaths, an ear twitching in a dream
        SL = dict(roll=0.0, spine_side=1.7 if cat else 1.5, neck_yaw=1.3, head_yaw=0.8, neck_pitch=-0.7 if cat else -1.1,
                  head_pitch=0.8, head_roll=0.45, tail_side=-3.2 if cat else -2.8)

        # (the legs fold along the bent body: the chest's and the hips' headings, for the leg modes' world forward)
        _p = copy_pose(rest)
        _p.update(roll=SL["roll"], spine_side=SL["spine_side"])
        _D, _ = r.solve(_p)
        for k_, bn in (("chest_yaw", "chest"), ("hip_yaw", "pelvis")):
            v_ = _D[bn] @ np.array([1.0, 0.0, 0.0])
            SL[k_] = math.atan2(v_[1], v_[0])

        def sleepf(t):
            p = copy_pose(rest)
            p["roll"] = SL["roll"]
            # (lying flat on the belly: a roll of the hips, turned round the ring, tipped the chest nose-down onto its
            # shoulders and folded the elbows shut)
            p["offset"] = rest["offset"]
            p["spine_side"] = SL["spine_side"]
            p["spine_flex"] = 0.15
            breathe(p, t / 3.0, 1.3)
            p["neck_pitch"] = SL["neck_pitch"]
            p["neck_yaw"] = SL["neck_yaw"]
            p["head_yaw"] = SL["head_yaw"]
            p["head_pitch"] = SL["head_pitch"] + 0.015 * math.sin(TAU * t / 3.0 - 0.6)
            p["head_roll"] = SL["head_roll"]
            p["lid"] = 1.0
            p["ears"] = dict(l=[0.3, 0.2, 0.0], r=[0.3, 0.2, 0.0])
            flick(p, t, 6.0, 4.4, "l", 0.15)
            p["tail_lift"], p["tail_curl"], p["tail_side"] = -0.3, 0.0, SL["tail_side"]
            p["tail_wave"] = 0.0
            for leg in ("LF", "RF"):
                p["legs"][leg] = dict(mode="sphinx", scap=0.15, back=0.5, yaw=SL["chest_yaw"] + 0.35)
            for leg in ("LH", "RH"):
                p["legs"][leg] = dict(mode="tuck", thigh=20.0, yaw=SL["hip_yaw"] + 0.7)
            return p
        # the head laid down on the flank and the hind legs: the neck lowered until the skull is about as high as the
        # hip joint lying (its height in the ring varies with the breed's neck and the curl)
        D_, P_ = r.solve(rest)
        hz = 0.8 * float(P_["thigh_l"][2])
        lo, hi = -2.2, 0.4
        for _ in range(22):
            SL["neck_pitch"] = (lo + hi) * 0.5
            D_, P_ = r.solve(sleepf(0.0))
            if P_["head"][2] > hz:
                hi = SL["neck_pitch"]
            else:
                lo = SL["neck_pitch"]
        SL["neck_pitch"] = hi
        loop("Sleep", 6.0, sleepf)

        # Groom: a cat washing (2026-12-22 pets: the paw only bobbed at the mouth): sitting, it raises the right forepaw
        # to its mouth and licks it (five licks, the head working down the paw, the tongue out), then washes its face
        # with it: three wipes, each from behind the ear down over the eye to the nose, the head turned and tipped into
        # the paw, the ear flattened as the paw goes over it; then back to licking
        if cat:
            LICK = [(0.03, 0.005, -0.05), (0.075, -0.004, 0.0), (0.085, -0.004, 0.025), (0.09, -0.004, 0.045)]
            # the paw up by the ear (the wrist high, the paw curled over), and down at the nose
            EAR = [(0.035, 0.012, -0.035), (0.07, 0.006, 0.025), (0.072, 0.004, 0.05), (0.066, 0.004, 0.07)]
            NOSE = [(0.032, 0.006, -0.048), (0.08, -0.006, -0.008), (0.095, -0.008, 0.012), (0.105, -0.008, 0.03)]
            T_GR = 4.8

            def pts_lerp(A_, B_, e):
                return [tuple(lerp(np.asarray(a_, float), np.asarray(b_, float), e)) for a_, b_ in zip(A_, B_)]

            def groom(t):
                p = copy_pose(sit)
                p["neck_pitch"] = -0.1
                p["neck_yaw"] = -0.15
                if t < 2.0:
                    # licking: the head bobs down along the paw with each lick, the jaw opening (the tongue) on the way
                    env = math.sin(math.pi * t / 2.0) ** 0.5
                    lk = math.sin(TAU * 5 * t / 2.0)
                    p["legs"]["RF"] = dict(body=LICK, scap=-0.3)
                    p["head_pitch"] = -0.55 - 0.1 * env * max(0.0, lk)
                    p["head_yaw"] = -0.25
                    p["head_roll"] = -0.1 * env
                    p["jaw"] = 0.14 * env * max(0.0, lk)
                    p["ears"] = dict(l=[0.2, 0.0, 0.0], r=[0.2, 0.0, 0.0])
                elif t < 4.4:
                    # three wipes of 0.8 s: up behind the ear (a quick lift), down over the face (the slow stroke)
                    c = ((t - 2.0) % 0.8) / 0.8
                    if c < 0.3:
                        e = smoothstep(c / 0.3)
                        pts = pts_lerp(NOSE if t >= 2.8 else LICK, EAR, e)
                        down = 0.0
                    else:
                        e = smoothstep((c - 0.3) / 0.7)
                        pts = pts_lerp(EAR, NOSE, e)
                        down = math.sin(math.pi * e)
                    p["legs"]["RF"] = dict(body=pts, scap=-0.35 - 0.1 * down)
                    p["head_pitch"] = -0.45 - 0.12 * down
                    p["head_yaw"] = -0.45
                    p["neck_yaw"] = -0.3
                    p["head_roll"] = -0.35 - 0.1 * down
                    p["ears"] = dict(l=[0.2, 0.0, 0.0], r=[0.25 + 0.6 * down, 0.4 * down, 0.0])
                else:
                    # back to the mouth for the next licks
                    e = smoothstep((t - 4.4) / 0.4)
                    p["legs"]["RF"] = dict(body=pts_lerp(NOSE, LICK, e), scap=lerp(-0.35, -0.3, e))
                    p["head_pitch"] = lerp(-0.45, -0.55, e)
                    p["head_yaw"] = lerp(-0.45, -0.25, e)
                    p["neck_yaw"] = lerp(-0.3, -0.15, e)
                    p["head_roll"] = lerp(-0.35, 0.0, e)
                    p["ears"] = dict(l=[0.2, 0.0, 0.0], r=[0.2, 0.0, 0.0])
                breathe(p, 2 * t / T_GR, 0.5)
                p["tail_wave"] = 0.04
                p["tail_phase"] = TAU * t / T_GR
                return p
            loop("Groom", T_GR, groom)
        else:
            # a dog sitting and scratching behind its ear: the hind leg drawn up and forward (the hip, stifle and hock
            # all folded), the paw going fast, the head tipped down to it, the eyes half shut (the jaw a little open)
            def scratch(t):
                p = copy_pose(sit)
                a = math.sin(TAU * t * 6.0)
                th = 52 + 7 * a                      # the thigh drawn up forward (in the sitting pelvis' frame)
                sh = th - (112 + 4 * a)              # the stifle folded
                me = sh + (118 + 6 * a)              # the hock folded the other way: the paw up by the ear
                A = self.ang
                p["legs"]["RH"] = dict(body=self.chain(False, [A(th, 0.3), A(sh, 0.1), A(me), A(me + 25)]))
                p["head_roll"] = -0.38
                p["head_yaw"] = -0.32
                p["neck_yaw"] = -0.22
                p["neck_pitch"] = -0.05
                p["head_pitch"] = -0.4 + 0.03 * a
                p["roll"] = 0.12
                p["jaw"] = 0.06
                p["ears"] = dict(l=[0.2, 0.1, 0.0], r=[0.35 + 0.1 * a, 0.2, 0.0])
                return p
            loop("Groom", 1.5, scratch)

        if cat:
            # Crouch: a cat ready to pounce: low, the hind feet drawn under, the rear wiggling side to side as the hind
            # paws tread (2026-12-22 pets: the wiggle was a sway of the whole body with the feet still), the eyes held
            # on the bird, the tail out low along the ground with the tip twitching
            def crouch_pose(t):
                p = copy_pose(stand)
                p["offset"] = (-0.02 * size, 0.0, -0.4 * H)
                p["pitch"] = 0.06
                for leg in ("LF", "RF"):
                    f = r.rest_foot(leg) + np.array([0.02 * size, 0, 0])
                    p["legs"][leg]["foot"] = f
                    p["legs"][leg]["hand"] = (0.35, 0, -1.0)
                w = TAU * t * 2.5
                for leg, ph in (("LH", 0.0), ("RH", math.pi)):
                    # treading: each hind paw lifted a little in turn, the rear over the one that stays down
                    up = max(0.0, math.sin(w + ph)) ** 2
                    p["legs"][leg]["foot"] = r.rest_foot(leg) + np.array([0.05 * size, 0, 0.012 * size * up])
                p["neck_pitch"] = -0.2
                p["head_pitch"] = 0.25
                p["ears"] = dict(l=[-0.2, 0.0, 0.0], r=[-0.2, 0.0, 0.0])
                p["spine_side"] = 0.07 * math.sin(w)
                p["spine_twist"] = 0.08 * math.sin(w)
                p["roll"] = 0.03 * math.sin(w)
                p["offset"] = (-0.02 * size, 0.004 * size * math.sin(w), -0.4 * H)
                p["head_yaw"] = -0.04 * math.sin(w)          # the eyes stay on the bird
                p["neck_yaw"] = -0.03 * math.sin(w)
                # the tail straight out behind, low along the ground, the tip twitching (curled down, -0.4/-0.6, it
                # went in under the body between the hind legs)
                p["tail_lift"], p["tail_curl"] = -0.12, 0.3
                p["tail_wave"] = 0.3
                p["tail_phase"] = w
                return p
            loop("Crouch", 1.2, crouch_pose)

            # Pounce: the leap (its life carries the body forward and up over the 0.55 s, an arc 0.35 m high): out of
            # the crouch the hind legs drive (the body stretched, nose up), in the air the forelegs reach out together
            # and the hind legs trail, then the forepaws come down first, together, pinning, the hind feet landing
            # behind them and the body low over them (2026-12-22 pets: the hind feet slid back 12 cm on the ground,
            # the body rose 0.25 x the withers on top of its life's own arc, and it landed standing tall)
            T_PO = 0.55

            def pounce(t):
                u = min(t / T_PO, 1.0)
                p = crouch_pose(0.0)
                push = smoothstep(min(u / 0.2, 1.0))           # the drive off the hind legs
                fly = smoothstep(min(max((u - 0.03) / 0.3, 0.0), 1.0))
                land = smoothstep(max((u - 0.62) / 0.38, 0.0))
                ext = push * (1.0 - land)
                # (its life's arc already lifts the root: the clip only stretches and tips the body)
                p["offset"] = (lerp(-0.02, 0.02, push) * size, 0.0, lerp(-0.4 * H, -0.05 * H, push) + lerp(0.0, -0.3 * H, land))
                p["pitch"] = lerp(0.06, -0.3, push) * (1.0 - land) + 0.22 * land * (1.0 - 0.4 * smoothstep(max((u - 0.85) / 0.15, 0.0)))
                p["spine_flex"] = -0.35 * ext + 0.12 * land
                p["spine_side"] = p["spine_twist"] = p["roll"] = 0.0
                # in the air the legs are aimed from their tops (the forelegs out ahead, 35 deg under the level, the
                # hind legs trailing back): ground targets would have the leg stand on nothing
                D_, P_ = r.solve(p)
                air = fly * (1.0 - land)
                for leg in ("LF", "RF"):
                    s_ = "l" if leg[0] == "L" else "r"
                    f = r.rest_foot(leg) + np.array([lerp(0.02, 0.07, land) * size, 0, 0])
                    top = P_["upperarm_" + s_]
                    ln = 0.92 * sum(r.len[n + "_" + s_] for n in ("upperarm", "forearm", "hand"))
                    a_ = math.radians(-35.0)
                    out = top + np.array([math.cos(a_), 0, math.sin(a_)]) * ln
                    ft = lerp(f, out, air)
                    ft[2] = max(ft[2], f[2] + 0.015 * H * math.sin(math.pi * min(air * 2.0, 1.0)))
                    p["legs"][leg]["foot"] = ft
                    p["legs"][leg]["hand"] = tuple(nlerp(np.array([0.35, 0, -1.0]), np.array([1.0, 0, -0.5]), air))
                    p["legs"][leg]["toes"] = tuple(nlerp(r.rest_toes(leg), np.array([0.7, 0, -0.7]), air))
                for leg in ("LH", "RH"):
                    s_ = "l" if leg[0] == "L" else "r"
                    f = r.rest_foot(leg) + np.array([lerp(0.05, 0.03, land) * size, 0, 0])
                    top = P_["thigh_" + s_]
                    ln = 0.9 * sum(r.len[n + "_" + s_] for n in ("thigh", "shin", "foot"))
                    a_ = math.radians(-160.0)
                    out = top + np.array([math.cos(a_), 0, math.sin(a_)]) * ln
                    e_ = smoothstep(min(u / 0.3, 1.0)) * (1.0 - land)
                    ft = lerp(f, out, e_)
                    ft[2] = max(ft[2], f[2] + 0.12 * H * e_)
                    p["legs"][leg]["foot"] = ft
                    p["legs"][leg]["toes"] = tuple(nlerp(r.rest_toes(leg), np.array([-0.85, 0, -0.5]), e_))
                p["neck_pitch"] = lerp(-0.2, 0.05, push) * (1.0 - land) - 0.3 * land
                p["head_pitch"] = 0.25 * (1.0 - land) + 0.45 * land - 0.6 * (p["pitch"] - 0.06) * 0.5
                p["ears"] = dict(l=[-0.25, 0.0, 0.0], r=[-0.25, 0.0, 0.0])
                p["tail_lift"], p["tail_curl"] = lerp(-0.12, 0.15, ext), lerp(0.3, -0.1, ext)
                p["tail_wave"] = 0.0
                return p
            once("Pounce", T_PO, pounce)

            # Hiss: the Halloween cat (2026-12-22 pets: the chest sank between the shoulders and it hunched like a
            # hare): up on stiff straight legs, the feet drawn in under it, the back arched high in an even bow, the
            # coat along the back and the tail fluffed out, the tail up in an inverted U, broadside to the threat with
            # the head turned to face it low (to the right), ears flat, the mouth open, each hiss a jolt of the chest
            T_HI = 2.0

            def hiss(t):
                p = copy_pose(stand)
                k = TAU * t / T_HI
                hs = pulse(t, T_HI, 0.3, 0.12) + pulse(t, T_HI, 1.3, 0.12)        # two hisses
                p["offset"] = (0.0, -0.004 * size, 0.05 * size - 0.004 * size * hs)
                p["pitch"] = -0.04
                p["spine_flex"] = 0.68 + 0.03 * math.sin(k) - 0.04 * hs
                p["roll"] = -0.05                       # leaning a little away from it
                for leg in LEGS:
                    front = leg[1] == "F"
                    p["legs"][leg]["foot"] = r.rest_foot(leg) + np.array([(-0.045 if front else 0.05) * size, 0, 0])
                    if front:
                        p["legs"][leg]["hand"] = (0.0, 0, -1.0)
                p["neck_pitch"] = -0.12 + 0.04 * hs
                p["neck_yaw"] = -0.55
                p["head_pitch"] = 0.02
                p["head_yaw"] = -0.75
                p["head_roll"] = 0.1
                p["jaw"] = 0.42 + 0.12 * hs
                p["ears"] = dict(l=[0.9, 0.85, 0.0], r=[0.9, 0.85, 0.0])
                p["tail_lift"], p["tail_curl"], p["tail_side"] = 1.25, -0.75, 0.0
                p["tail_wave"] = 0.05
                p["tail_phase"] = k
                p["tail_vwave"] = 0.04 * hs
                p["tail_vphase"] = k
                p["scale"] = {n: 1.6 for n in r.tails}
                p["scale"].update({"chest": 1.1 + 0.03 * hs, "spine_02": 1.16, "spine_01": 1.16, "pelvis": 1.06})
                return p
            loop("Hiss", T_HI, hiss)

            # Climb: bounding up a trunk (its life lifts it and holds it on the bark; the body's "ground" is the bark):
            # the hind pair drives together, the fore pair reaches up together and hooks in, the back gathering and
            # stretching between them, the head up looking where it goes, the tail hanging down the trunk for balance
            # (2026-12-22 pets: the four legs paddled out of step in the air off the bark)
            T_CL = 0.5

            def climb(t):
                p = copy_pose(stand)
                w = TAU * t / T_CL
                p["pitch"] = -1.35
                p["pivot"] = (0.0, 0.0, 0.0)
                p["offset"] = (-0.12 * size, 0.0, 0.18 * size)
                # gathered (hind up under, fore down by the chest) at w = pi, stretched (fore up, hind down) at 0
                g = 0.5 - 0.5 * math.cos(w)
                p["spine_flex"] = 0.3 * g - 0.12 * (1.0 - g)
                for leg in LEGS:
                    front = leg[1] == "F"
                    sd = 0.008 if leg[0] == "L" else -0.008     # the pair a beat apart, the left leading
                    ph = w + (sd * 20.0)
                    if front:
                        x = 0.07 * math.cos(ph) * size             # up the trunk when stretched
                        lift = max(0.0, -math.sin(ph))             # off the bark while it reaches up
                    else:
                        x = -0.06 * math.cos(ph) * size + 0.02 * size
                        lift = max(0.0, math.sin(ph))              # off the bark while it is drawn up
                    f = r.rest_foot(leg)
                    p["legs"][leg]["foot"] = f + np.array([x, 0.004 * size * (1 if leg[0] == "L" else -1), 0.018 * size + 0.025 * size * lift])
                    p["legs"][leg]["frame"] = "body"
                    if front:
                        p["legs"][leg]["hand"] = (0.5, 0, -1.0)
                p["neck_pitch"] = 0.55 - 0.1 * g
                p["head_pitch"] = 0.1
                p["ears"] = dict(l=[0.1, 0.0, 0.0], r=[0.1, 0.0, 0.0])
                p["tail_lift"], p["tail_curl"] = -0.6, 0.0
                p["tail_floor"] = None
                p["tail_wave"] = 0.18
                p["tail_phase"] = w - 0.8
                return p
            loop("Climb", T_CL, climb)

            # Perch: loafed up a tree (the forepaws tucked under), the tail hanging straight down and its tip swinging
            def perch(t):
                p = restf(t)
                p["tail_lift"], p["tail_curl"], p["tail_side"] = -1.3, -0.2, 0.0
                p["tail_floor"] = None
                p["tail_wave"] = 0.08
                p["tail_phase"] = TAU * 2 * t / 8.0
                return p
            loop("Perch", 8.0, perch)

            # Rub: walking along the player's legs (the walk at half its pace), head rolled into them, the tail up with
            # its tip hooked
            walk_T, _, walk = self.clips["Walk"]

            def rub(t):
                p = walk(t * 0.5)
                p["head_roll"] = 0.55 + 0.15 * math.sin(TAU * t / (2 * walk_T))
                p["head_yaw"] = 0.35
                p["neck_yaw"] = 0.25
                p["neck_pitch"] = -0.1
                p["head_pitch"] = 0.15
                p["roll"] = 0.12
                p["tail_lift"], p["tail_curl"] = 1.2, 1.3
                p["tail_vwave"] = 0.0
                p["ears"] = dict(l=[0.15, 0.1, 0.0], r=[0.15, 0.1, 0.0])
                return p
            loop("Rub", 2 * walk_T, rub)

            # RubStand: rubbing the legs it stands at (its life keeps it on the spot): the feet planted, the body leans
            # in and slides along them forward and back, the cheek, then the flank pressed in, the back arching up
            # into the touch, the tail straight up with its tip hooked and quivering (the engine played the walk on the
            # spot: the feet skated)
            T_RS = 2.4

            def rub_stand(t):
                p = copy_pose(stand)
                k = TAU * t / T_RS
                along = math.sin(k)
                p["offset"] = (0.03 * size * along, 0.012 * size, -0.004 * size * (0.5 - 0.5 * math.cos(2 * k)))
                p["roll"] = 0.13 + 0.03 * math.sin(2 * k)
                p["spine_side"] = 0.08 + 0.05 * along
                p["spine_flex"] = 0.12 * (0.5 - 0.5 * math.cos(k))
                p["neck_pitch"] = -0.05
                p["neck_yaw"] = 0.3 + 0.1 * along
                p["head_yaw"] = 0.35
                p["head_roll"] = 0.6 + 0.15 * along
                p["head_pitch"] = 0.12
                for leg in ("LF", "RF"):
                    p["legs"][leg]["hand"] = tuple(r.rest_hand(leg) + np.array([0.15 * along, 0, 0]))
                p["ears"] = dict(l=[0.2, 0.15, 0.0], r=[0.2, 0.15, 0.0])
                p["tail_lift"], p["tail_curl"] = 1.25, 1.2
                p["tail_wave"] = 0.06
                p["tail_phase"] = 4 * k
                p["tail_vwave"] = 0.03
                p["tail_vphase"] = 8 * k
                breathe(p, 2 * t / T_RS, 0.6)
                return p
            loop("RubStand", T_RS, rub_stand)

            # Petted: sitting under the hand, the head pushed up into it and rolled to the side the hand goes, the ears
            # eased out sideways, the forepaws kneading (each pressed down and lifted in turn, the toes spreading), the
            # tail tip curling slowly
            T_PE = 3.2

            def petted(t):
                p = copy_pose(sit)
                k = TAU * t / T_PE
                p["neck_pitch"] = sit["neck_pitch"] + 0.22
                p["head_pitch"] = sit["head_pitch"] + 0.3 + 0.05 * math.sin(k)
                p["head_roll"] = 0.25 * math.sin(k)
                p["head_yaw"] = 0.08 * math.sin(k + 0.6)
                p["lid"] = 0.5 + 0.1 * math.sin(k)
                p["ears"] = dict(l=[0.25, 0.35, 0.0], r=[0.25, 0.35, 0.0])
                for leg, ph in (("LF", 0.0), ("RF", math.pi)):
                    kn = max(0.0, math.sin(4 * k + ph))
                    f = sit["legs"][leg]["foot"]
                    p["legs"][leg]["foot"] = np.asarray(f, float) + np.array([0.004 * size * kn, 0, 0.014 * size * kn])
                    p["legs"][leg]["toes"] = tuple(nlerp(r.rest_toes(leg), np.array([0.6, 0, -0.8]), kn))
                breathe(p, 2 * t / T_PE, 0.8)
                p["tail_wave"] = 0.1
                p["tail_phase"] = k
                return p
            loop("Petted", T_PE, petted)
        else:
            # (a dog's Crouch, Pounce and Hiss are its PlayBow, Play and Bark: AAnimalActor::ClipFor; none are baked)
            # Bark: braced, the head forward, two barks a cycle, each a jolt from the chest
            def bark(t):
                p = copy_pose(stand)
                c = (t % 0.7) / 0.7
                k = math.exp(-((c - 0.2) / 0.08) ** 2)
                kl = math.exp(-((c - 0.28) / 0.1) ** 2)       # the ears and the tail a moment late
                p["offset"] = (-0.01 * size - 0.012 * size * k, 0, -0.01 * size + 0.004 * size * k)
                p["pitch"] = -0.03 * k
                p["neck_pitch"] = 0.1 + 0.08 * k
                p["head_pitch"] = 0.1 + 0.12 * k
                p["jaw"] = 0.5 * k
                p["ears"] = dict(l=[-0.2 + 0.25 * kl, 0.0, 0.1 * kl], r=[-0.2 + 0.25 * kl, 0.0, 0.1 * kl])
                for leg in ("LF", "RF"):
                    p["legs"][leg]["foot"] = r.rest_foot(leg) + np.array([0.03 * size, 0, 0])
                p["scale"] = {"chest": 1.0 + 0.03 * (1 - k) * (1 - c)}
                p["tail_lift"] = stand["tail_lift"] + 0.2
                p["tail_wave"] = 0.1
                p["tail_phase"] = TAU * t * 2.0 / 1.4 * 2
                return p
            loop("Bark", 1.4, bark)

            # PlayBow: elbows down, the rear up and bouncing, the tail wagging high
            def bow(t):
                p = copy_pose(stand)
                k = TAU * t
                p["pitch"] = 0.42
                p["pivot"] = (J["pelvis"][0] - r.pivot[0], 0, 0)
                p["offset"] = (-0.02 * size, 0, -0.03 * size)

                for leg in ("LF", "RF"):
                    p["legs"][leg] = dict(mode="sphinx", scap=-0.2, back=0.5)
                p["neck_pitch"] = 0.55
                p["head_pitch"] = 0.15 - 0.02 * math.sin(2 * k)
                p["head_roll"] = 0.12 * math.sin(k)
                p["jaw"] = 0.15
                self.dog_tail(p, TAU * t * 2.0, 0.8)
                p["tail_lift"] += 0.3
                return p
            loop("PlayBow", 1.0, bow)

            # Play: bounces on the spot, turning side to side (between rushes)
            def play(t):
                p = copy_pose(stand)
                w = TAU * t / 0.8
                hop = max(0.0, math.sin(w))
                p["offset"] = (0.0, 0.0, 0.06 * size * hop)
                p["yaw"] = 0.35 * math.sin(w * 0.5)
                p["pitch"] = -0.15 * hop
                for leg in ("LF", "RF"):
                    p["legs"][leg]["foot"] = r.rest_foot(leg) + np.array([0.04 * size * hop, 0, 0.08 * size * hop])
                    p["legs"][leg]["hand"] = (0.2 - 0.6 * hop, 0, -1.0)
                p["jaw"] = 0.25
                p["ears"] = dict(l=[0.15 * hop, 0.0, 0.3 * hop], r=[0.15 * hop, 0.0, 0.3 * hop])
                self.dog_tail(p, w * 2.0, 0.7)
                return p
            loop("Play", 1.6, play)

            # Beg: sitting up, one forepaw raised and pawing the air, the head tilted. The upper arm swings forward
            # and down off the shoulder, the elbow folds (the forearm up and forward, as a dog's elbow bends), the wrist
            # curls the pastern right down and the toes under (round 2: the elbow and the wrist were all but straight,
            # the forearm and the paw held out level like a pole)
            Dsit, _ = r.solve(sit)
            cx = Dsit["chest"] @ np.array([1.0, 0.0, 0.0])
            c_up = math.degrees(math.atan2(cx[2], cx[0]))      # the chest's frame is pitched up this much sitting

            def beg(t):
                p = copy_pose(sit)
                a = math.sin(TAU * t / 1.0)
                b_ = math.sin(TAU * t / 1.0 - 0.7)                # the paw a moment behind the arm
                A = self.ang
                # world directions (deg over the horizon), into the chest's frame
                w = [-62 + 8 * a, 24 + 10 * a, -66 + 12 * b_, -112 + 12 * b_]
                p["legs"]["RF"] = dict(body=self.chain(True, [A(w[0] - c_up, 0.04), A(w[1] - c_up), A(w[2] - c_up),
                                                              A(w[3] - c_up)]), scap=-0.3 - 0.06 * a)
                p["head_roll"] = 0.25 * math.sin(TAU * t / 3.0)
                p["head_pitch"] = -0.12
                p["neck_pitch"] = 0.18
                p["ears"] = dict(l=[0.35, 0.1, 0.0], r=[0.35, 0.1, 0.0])
                p["tail_lift"], p["tail_curl"], p["tail_side"] = -0.4, 0.0, 0.3
                p["tail_wave"] = 0.4
                p["tail_phase"] = TAU * t * 3.0
                return p
            loop("Beg", 3.0, beg)

            # Maru's moments (and any friendly dog's): docs/animals.md "Maru's moments", AAnimalLifeRenderer::Drive
            # picks these by the moment (2026-12-22 pets: she greeted him with Sniff, sat for the gift and lay under
            # the porch with her head up, as in any other sit)

            # Wiggle: the whole-body wag of a dog glad to see you (Welcome): the hips swing from side to side with the
            # tail, the body bending into a C each way, the head low and turned the other way, the ears soft and
            # back, the mouth open, the forepaws prancing
            T_WI = 1.0

            def wiggle(t):
                p = copy_pose(stand)
                w = TAU * 2 * t / T_WI
                sw = math.sin(w)
                p["spine_side"] = 0.24 * sw
                p["spine_twist"] = 0.1 * sw
                p["roll"] = 0.03 * math.sin(w - 0.4)
                p["offset"] = (0.0, -0.008 * size * sw, -0.012 * size + 0.006 * size * abs(math.sin(w + 0.5)))
                p["pitch"] = 0.04
                p["neck_pitch"] = -0.12
                p["neck_yaw"] = -0.2 * sw
                p["head_yaw"] = -0.12 * sw
                p["head_pitch"] = 0.18
                p["head_roll"] = 0.1 * math.sin(w + 0.8)
                p["jaw"] = 0.22
                for leg, ph in (("LF", 0.0), ("RF", math.pi)):
                    up = max(0.0, math.sin(w + ph)) ** 2
                    p["legs"][leg]["foot"] = r.rest_foot(leg) + np.array([0.008 * size * up, 0, 0.03 * size * up])
                    p["legs"][leg]["hand"] = tuple(r.rest_hand(leg) + np.array([-0.5 * up, 0, 0.2 * up]))
                p["ears"] = dict(l=[0.35, 0.25, 0.2], r=[0.35, 0.25, 0.2])
                self.dog_tail(p, w, 0.85, moving=0.4)
                p["tail_lift"] += 0.15
                p["tail_phase"] = w + 0.6        # the tail's sweep and the hips' swing together
                return p
            loop("Wiggle", T_WI, wiggle)

            # SitWag: sitting before him looking up (the gift laid down, waiting to be told she is good): the head
            # tipped up and a little to one side, the ears soft, the tail sweeping the ground behind her, a forepaw
            # lifted and set down now and then
            T_SW = 3.0

            def sit_wag(t):
                p = copy_pose(sit)
                k = TAU * t / T_SW
                p["neck_pitch"] = sit["neck_pitch"] + 0.15
                p["head_pitch"] = sit["head_pitch"] + 0.38 + 0.04 * math.sin(2 * k)
                p["head_roll"] = 0.22 * math.sin(k)
                p["ears"] = dict(l=[0.3, 0.15, 0.1], r=[0.3, 0.15, 0.1])
                p["jaw"] = 0.08 + 0.06 * (0.5 - 0.5 * math.cos(6 * k))      # a soft pant
                tap = pulse(t, T_SW, 1.9, 0.12)
                f = np.asarray(sit["legs"]["LF"]["foot"], float)
                p["legs"]["LF"]["foot"] = f + np.array([0.01 * size * tap, 0, 0.03 * size * tap])
                p["legs"]["LF"]["hand"] = tuple(np.asarray(sit["legs"]["LF"]["hand"], float) + np.array([-0.4 * tap, 0, 0]))
                breathe(p, 3 * t / T_SW, 0.8)
                p["tail_lift"], p["tail_curl"], p["tail_side"] = -0.4, 0.0, 0.0
                p["tail_wave"] = 0.7
                p["tail_phase"] = TAU * 4 * t / T_SW
                return p
            loop("SitWag", T_SW, sit_wag)

            # Nestle: sitting pressed against his side (Comfort; he is on her right): the body leaning into him,
            # the head turned up to him and resting, the ears down, slow breaths, an ear twitching, the tail still
            T_NE = 6.0

            def nestle(t):
                p = copy_pose(sit)
                k = TAU * t / T_NE
                p["roll"] = 0.1
                p["offset"] = (sit["offset"][0], -0.01 * size, sit["offset"][2])
                p["spine_side"] = -0.06
                p["neck_yaw"] = -0.3
                p["head_yaw"] = -0.4 + 0.03 * math.sin(k)
                p["neck_pitch"] = sit["neck_pitch"] - 0.05
                p["head_pitch"] = sit["head_pitch"] + 0.2
                p["head_roll"] = -0.25
                p["lid"] = 0.45
                p["ears"] = dict(l=[0.4, 0.2, 0.2], r=[0.4, 0.2, 0.2])
                flick(p, t, T_NE, 4.1, "l", 0.25)
                breathe(p, 3 * t / T_NE, 1.2)
                p["tail_lift"], p["tail_curl"], p["tail_side"] = -0.4, 0.0, -0.4
                p["tail_wave"] = 0.04
                p["tail_phase"] = k
                return p
            loop("Nestle", T_NE, nestle)

            # ChinRest: lying with the chin down on her forepaws (under the porch in the rain, the long wait at the
            # door late, by him in a storm), the eyes the only thing still watching; slow breaths, a sigh (the chest
            # heaving, the head lifting a little and settling), the ears twitching, the tail laid round
            T_CR = 8.0

            def chin_rest(t):
                p = copy_pose(rest)
                k = TAU * t / T_CR
                sigh = pulse(t, T_CR, 5.0, 0.45)
                breathe(p, 4 * t / T_CR, 1.1)
                p["scale"]["chest"] = p["scale"].get("chest", 1.0) * (1.0 + 0.03 * sigh)
                p["neck_pitch"], p["head_pitch"] = CR["neck"] + 0.06 * sigh, CR["head"] + 0.05 * sigh
                p["head_yaw"] = 0.05 * math.sin(k)
                p["lid"] = 0.4 - 0.15 * sigh
                p["ears"] = dict(l=[0.2, 0.15, 0.1], r=[0.2, 0.15, 0.1])
                flick(p, t, T_CR, 2.3, "r", 0.3)
                flick(p, t, T_CR, 6.6, "l", 0.25)
                p["tail_wave"] = 0.03
                p["tail_phase"] = k
                return p
            # the chin onto the forepaws: the neck lowered till the muzzle (the lower of the nose and the chin) lies
            # just over them, the head about level (a few degrees down: nose_to keeps the head's own angle)
            D_, P_ = r.solve(rest)
            pz = float(max(P_["paw_l"][2], P_["hand_l"][2])) + 0.035 * H
            q = nose_to(copy_pose(rest), pz, 8.0)
            CR = dict(neck=q["neck_pitch"], head=q["head_pitch"])
            loop("ChinRest", T_CR, chin_rest)

            # Petted (a dog): sitting under the hand, leaning into it, the head pushed up and rolled, the eyes half
            # shut (the jaw relaxed), the tail sweeping the ground slowly
            T_DP = 3.0

            def dog_petted(t):
                p = copy_pose(sit)
                k = TAU * t / T_DP
                p["neck_pitch"] = sit["neck_pitch"] + 0.12
                p["head_pitch"] = sit["head_pitch"] + 0.28 + 0.05 * math.sin(k)
                p["head_roll"] = 0.2 * math.sin(k)
                p["roll"] = 0.04 * math.sin(k)
                p["jaw"] = 0.05
                p["lid"] = 0.5 + 0.08 * math.sin(k)
                p["ears"] = dict(l=[0.45, 0.25, 0.25], r=[0.45, 0.25, 0.25])
                breathe(p, 2 * t / T_DP, 1.0)
                p["tail_lift"], p["tail_curl"], p["tail_side"] = -0.4, 0.0, 0.0
                p["tail_wave"] = 0.5
                p["tail_phase"] = TAU * 3 * t / T_DP
                return p
            loop("Petted", T_DP, dog_petted)

    def sample(self, name, fps=30):
        T, looped, fn = self.clips[name]
        # every clip ends on its closing frame: a loop's last key is its first again (the engine wraps at the length,
        # (frames - 1) / fps: without it the last frame jumped to the first in no time, and the clip ran fast)
        n = int(round(T * fps))
        return [fn((i % n) / fps if looped else i / fps) for i in range(n + 1)]
