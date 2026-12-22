#!/usr/bin/env python3
"""A built resident's rest made right for the game's clips (plain numpy: no Blender, no engine), in place.

    python3 blender/residents/rest_fix.py [--only R_a,R_b] [--export DIR] [--dry]
    (build_residents.py runs fix_glb() on every model it exports; this CLI upgrades models built before it: 899 in
    about 10 s)

Every body plays the shared A_Human_* clips through SK_Human_Skeleton with the clips' absolute local rotations (the
translations are the body's own, the pelvis's scaled; unreal/scripts/life_retarget.py). A bone whose rest frame is not
SK_Guy_a's (on which the clips are baked) turns its skin by the difference. Found on the residents (2026-12-22,
people-1222_tools/town, 16 residents played UE-like, StandIdle frame 0):

0. eyes and jaw: the clips hold eye_l/eye_r/jaw still at Guy_a's local rest, and MPFB's eye bones are 3-177 deg off it
   (worst on women and girls): in the game the eyeballs rolled back in their sockets, the red-painted socket of the
   MakeHuman skin showing ("red eyes"), the jaw 0.4-7.7 deg open or shut. They get the clips' local rotation
   (face_rest.json), relative to `head`: joint positions kept, mesh not moved, inverse binds follow, so the rest looks
   the same and in the clips the eyeballs stay where they are modelled.

Two things of the rig decide where the soles end up (soles 1.8-6.5 cm under the floor, mean 3.7; Guy_a +0.1):

1. the feet's rest orientation: MPFB's foot/ball frames are 1-21 deg (foot) and 13-117 deg (ball) off SK_Guy_a's,
   so the clip's foot rotation tilts the shoe into the floor. They get Guy_a's (blender/characters/feet_rest.json, the
   reference tools/characters/feet_rest.py gives the hi3d cast): joint positions kept, the mesh not moved, the inverse
   binds follow, so the rest looks the same and only the clips play differently.
2. the shoes: MPFB stands the *body* on the floor and fits the shoes round its feet, so soles (winter boots most) went
   up to 3.2 cm under the origin in the rest itself. The model goes up (mesh and every joint but `root`, which stays
   on the floor for root motion) until the lowest point of the shoes is at the floor. The pelvis's rest height grows
   with it, and so does the clip's pelvis translation, which the game scales by it.

The model's sidecar records it ("rest_fix": REST_VERSION, "lift_cm") and its "build" becomes build_residents.BUILD_VERSION,
so the import (tag hash/build/atlas) takes the fixed model again and the build does not redo it.
"""
import argparse
import glob
import json
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
REF = os.path.join(ROOT, "blender", "characters", "feet_rest.json")     # Guy_a's feet (world), shared with the cast
FACE_REF = os.path.join(HERE, "face_rest.json")                         # the clips' eye/jaw locals (relative to head)
EXPORT = os.path.join(HERE, "export")
REST_VERSION = 1
BUILD_FROM, BUILD_TO = 4, 5          # sidecars of build 4 become 5 (= 4 + this); build_residents.BUILD_VERSION is 5
BONES = ("foot_l", "foot_r", "ball_l", "ball_r")
FACE = ("eye_l", "eye_r", "jaw")
SOLE_ZONE = BONES                    # the vertices these own (most weight) are the shoes' soles
LIFT_MIN = 0.002                     # m: soles less than 2 mm under the floor are left as they are
LIFT_MAX = 0.06                      # m: more is not a shoe under the floor but something wrong: stop


def q2m(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def m2q(R):
    t = np.trace(R)
    if t > 0:
        s = 0.5 / np.sqrt(t + 1)
        q = [(R[2, 1] - R[1, 2]) * s, (R[0, 2] - R[2, 0]) * s, (R[1, 0] - R[0, 1]) * s, 0.25 / s]
    elif R[0, 0] > R[1, 1] and R[0, 0] > R[2, 2]:
        s = 2 * np.sqrt(1 + R[0, 0] - R[1, 1] - R[2, 2])
        q = [0.25 * s, (R[0, 1] + R[1, 0]) / s, (R[0, 2] + R[2, 0]) / s, (R[2, 1] - R[1, 2]) / s]
    elif R[1, 1] > R[2, 2]:
        s = 2 * np.sqrt(1 + R[1, 1] - R[0, 0] - R[2, 2])
        q = [(R[0, 1] + R[1, 0]) / s, 0.25 * s, (R[1, 2] + R[2, 1]) / s, (R[0, 2] - R[2, 0]) / s]
    else:
        s = 2 * np.sqrt(1 + R[2, 2] - R[0, 0] - R[1, 1])
        q = [(R[0, 2] + R[2, 0]) / s, (R[1, 2] + R[2, 1]) / s, 0.25 * s, (R[1, 0] - R[0, 1]) / s]
    q = np.array(q)
    return q / np.linalg.norm(q)


def local(nd):
    if "matrix" in nd:
        return np.array(nd["matrix"], float).reshape(4, 4).T
    m = np.eye(4)
    m[:3, :3] = q2m(nd.get("rotation", [0, 0, 0, 1])) @ np.diag(nd.get("scale", [1, 1, 1]))
    m[:3, 3] = nd.get("translation", [0, 0, 0])
    return m


def set_local(nd, L):
    sc = np.linalg.norm(L[:3, :3], axis=0)
    nd.pop("matrix", None)
    nd["translation"] = [float(v) for v in L[:3, 3]]
    nd["rotation"] = [float(v) for v in m2q(L[:3, :3] / sc)]
    if np.abs(sc - 1).max() > 1e-5:
        nd["scale"] = [float(v) for v in sc]
    else:
        nd.pop("scale", None)


class Glb:
    def __init__(self, path):
        data = open(path, "rb").read()
        n = struct.unpack("<I", data[12:16])[0]
        self.j = json.loads(data[20:20 + n])
        self.bin = bytearray(data[20 + n + 8:])

    def view(self, ai, dtype, width):
        a = self.j["accessors"][ai]
        bv = self.j["bufferViews"][a["bufferView"]]
        off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
        n = a["count"] * width * np.dtype(dtype).itemsize
        if bv.get("byteStride") not in (None, width * np.dtype(dtype).itemsize):
            raise RuntimeError("interleaved accessor %d" % ai)
        return off, n

    def read(self, ai, dtype, width):
        off, n = self.view(ai, dtype, width)
        return np.frombuffer(bytes(self.bin[off:off + n]), dtype=dtype).reshape(-1, width).copy()

    def write(self, ai, arr):
        off, n = self.view(ai, arr.dtype, arr.shape[1])
        self.bin[off:off + n] = arr.tobytes()

    def save(self, path):
        js = json.dumps(self.j, separators=(",", ":")).encode()
        js += b" " * ((4 - len(js) % 4) % 4)
        out = bytearray(struct.pack("<III", 0x46546C67, 2, 0))
        out += struct.pack("<II", len(js), 0x4E4F534A) + js
        out += struct.pack("<II", len(self.bin), 0x004E4942) + self.bin
        out[8:12] = struct.pack("<I", len(out))
        tmp = path + ".feet_tmp"
        open(tmp, "wb").write(bytes(out))
        os.replace(tmp, path)


def fix_glb(path, ref, face=None):
    """Eyes/jaw to the clips' locals, feet rest to ref (Guy_a's), then the model up so its soles stand on the floor.
    Returns ({bone: degrees turned}, lift m)."""
    face = face if face is not None else face_reference()
    g = Glb(path)
    nodes = g.j["nodes"]
    parent = {c: i for i, nd in enumerate(nodes) for c in nd.get("children", [])}
    byname = {nd.get("name"): i for i, nd in enumerate(nodes)}
    if any(b not in byname for b in BONES + FACE) or "root" not in byname:
        raise RuntimeError("no feet/face bones or root")

    def worlds():
        memo = {}

        def w(i):
            if i not in memo:
                memo[i] = local(nodes[i]) if i not in parent else w(parent[i]) @ local(nodes[i])
            return memo[i]
        return {i: w(i) for i in range(len(nodes))}
    sk = g.j["skins"][0]
    joints = sk["joints"]
    ibm_acc = sk["inverseBindMatrices"]
    ibm = g.read(ibm_acc, np.float32, 16).reshape(-1, 4, 4).transpose(0, 2, 1).astype(np.float64)

    def reorient(targets):
        """{node: new world 3x3 rotation}: positions and scale kept, the children's worlds kept, inverse binds
        follow (the rest skinning stays what it was). Returns the angles turned (deg)."""
        old = worlds()
        new = dict(old)
        degs = {}
        for i, R in targets.items():
            cur = old[i][:3, :3]
            sc = np.linalg.norm(cur, axis=0)
            m = old[i].copy()
            m[:3, :3] = R @ np.diag(sc)
            new[i] = m
            d = R.T @ (cur / sc)
            degs[nodes[i]["name"]] = float(np.degrees(np.arccos(np.clip((np.trace(d) - 1) / 2, -1, 1))))
        touched = set(targets)
        for i in touched | {c for i in touched for c in nodes[i].get("children", [])}:
            P = new[parent[i]] if i in parent else np.eye(4)
            set_local(nodes[i], np.linalg.inv(P) @ new[i])
        for k, ni in enumerate(joints):
            if ni in touched:
                ibm[k] = np.linalg.inv(new[ni]) @ old[ni] @ ibm[k]
        return degs

    # 0. eyes and jaw: the clips' local rotation under the model's own head
    w0 = worlds()
    degs = reorient({byname[b]: w0[parent[byname[b]]][:3, :3] / np.linalg.norm(w0[parent[byname[b]]][:3, :3], axis=0)
                     @ q2m(face[b]) for b in FACE if b in byname and b in face})
    # 1. feet rest (tools/characters/feet_rest.py's way): Guy_a's world orientation
    degs.update(reorient({byname[b]: np.array(ref[b], float) for b in BONES}))

    # 2. the lift: the lowest point of the soles (rest, glTF Y up) to the floor
    J = {ni: k for k, ni in enumerate(joints)}
    zone = [J[byname[b]] for b in SOLE_ZONE if byname[b] in J]
    prims = [pr for nd in nodes if "mesh" in nd and nd.get("skin") is not None
             for pr in g.j["meshes"][nd["mesh"]]["primitives"]]
    low = np.inf
    for pr in prims:
        at = pr["attributes"]
        P = g.read(at["POSITION"], np.float32, 3)
        jo = g.read(at["JOINTS_0"], np.uint8 if g.j["accessors"][at["JOINTS_0"]]["componentType"] == 5121 else np.uint16, 4)
        wt = g.read(at["WEIGHTS_0"], np.float32, 4) if g.j["accessors"][at["WEIGHTS_0"]]["componentType"] == 5126 else None
        if wt is None:
            raise RuntimeError("weights not float")
        owner = jo[np.arange(len(jo)), np.argmax(wt, 1)]
        sel = np.isin(owner, zone)
        if sel.any():
            low = min(low, float(P[sel, 1].min()))
    lift = -low if np.isfinite(low) and low < -LIFT_MIN else 0.0
    if lift > LIFT_MAX:
        raise RuntimeError("soles %.1f cm under the floor: not lifting that far" % (lift * 100))
    if lift:
        T = np.eye(4)
        T[1, 3] = lift
        Ti = np.eye(4)
        Ti[1, 3] = -lift
        r = byname["root"]
        moved = [ni for ni in joints if ni != r]
        w2 = worlds()                       # after step 1
        w3 = dict(w2)
        for ni in moved:
            w3[ni] = T @ w2[ni]
        for ni in moved:                    # only the root's children get new locals; below them nothing changes
            if parent.get(ni) not in moved:
                P = w3[parent[ni]] if ni in parent else np.eye(4)
                set_local(nodes[ni], np.linalg.inv(P) @ w3[ni])
        for k, ni in enumerate(joints):     # skinning S' = T S T^-1: the mesh moved up with its joints
            ibm[k] = np.linalg.inv(w3[ni]) @ T @ w2[ni] @ ibm[k] @ Ti
        done = set()
        for pr in prims:
            ai = pr["attributes"]["POSITION"]
            if ai in done:
                continue
            done.add(ai)
            P = g.read(ai, np.float32, 3)
            P[:, 1] += np.float32(lift)
            g.write(ai, P)
            a = g.j["accessors"][ai]
            if "min" in a:
                a["min"] = [float(v) for v in P.min(0)]
                a["max"] = [float(v) for v in P.max(0)]
    g.write(ibm_acc, ibm.transpose(0, 2, 1).reshape(-1, 16).astype(np.float32))
    g.save(path)
    return degs, lift


_REF = None
_FACE = None


def face_reference():
    """{bone: local quaternion} the clips hold the face bones at, read once."""
    global _FACE
    if _FACE is None:
        with open(FACE_REF, encoding="utf-8") as f:
            _FACE = json.load(f)["local"]
    return _FACE


def reference():
    """SK_Guy_a's feet rest (glTF world rotations), read once."""
    global _REF
    if _REF is None:
        with open(REF, encoding="utf-8") as f:
            _REF = json.load(f)["world"]
    return _REF


def fix(path, ref=None, side=None):
    """fix_glb plus the sidecar's record; returns (sidecar dict or None, feet degrees, lift m)."""
    ref = ref or reference()
    degs, lift = fix_glb(path, ref)
    side = side or path[:-4] + ".json"
    st = None
    if os.path.isfile(side):
        with open(side, encoding="utf-8") as f:
            st = json.load(f)
        st["rest_fix"] = REST_VERSION
        st["lift_cm"] = round(lift * 100, 2)
        if st.get("build") == BUILD_FROM:
            st["build"] = BUILD_TO
        with open(side, "w", encoding="utf-8") as f:
            json.dump(st, f, indent=1)
    return st, degs, lift


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--export", default=EXPORT)
    ap.add_argument("--only", default="")
    ap.add_argument("--dry", action="store_true")
    a = ap.parse_args()
    ref = reference()
    want = set(x for x in a.only.split(",") if x)
    n = done = failed = 0
    lifts = []
    for side in sorted(glob.glob(os.path.join(a.export, "*.json"))):
        model = os.path.basename(side)[:-5]
        glb = side[:-5] + ".glb"
        if want and model not in want or not os.path.isfile(glb):
            continue
        n += 1
        st = json.load(open(side, encoding="utf-8"))
        if st.get("rest_fix") == REST_VERSION:
            continue
        if a.dry:
            print("would fix", model)
            continue
        try:
            st, degs, lift = fix(glb, ref, side)
            done += 1
            lifts.append(lift * 100)
            print("REST %-34s eye %.0f jaw %.0f foot %.0f ball %.0f deg, lift %.1f cm" % (
                model, degs["eye_l"], degs["jaw"], degs["foot_l"], degs["ball_l"], lift * 100), flush=True)
        except Exception as e:                              # noqa: BLE001
            failed += 1
            print("REST FAILED %s: %s" % (model, e), flush=True)
    if lifts:
        print("rest_fix: %d models, %d fixed (lift mean %.1f, max %.1f cm), %d failed" %
              (n, done, float(np.mean(lifts)), float(np.max(lifts)), failed))
    else:
        print("rest_fix: %d models, %d fixed, %d failed" % (n, done, failed))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
