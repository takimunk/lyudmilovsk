"""Gives a rigged character glb the feet's rest orientation of SK_Guy_a (blender/characters/feet_rest.json), in place.

Why: in the game every body plays the shared A_Human_* clips through SK_Human_Skeleton with the clips' *absolute*
local rotations (translations: the body's own, unreal/scripts/life_retarget.py), so a bone's skin follows
clip-world x inverse(the body's own rest). rig_character.py fits the MakeHuman donor's joints into the hi3d model and
the donor's foot/ball frames end up 13-21 deg (foot) and 66-150 deg (ball) off Guy_a's, on which the clips are baked.
Played UE-like (people-1222_tools/clips/uep.py), every hi3d body stood with its soles 3.7-5.9 cm under the floor
(Guy_a 0.1) and the toes pitched off Guy_a's. With Guy_a's foot/ball orientation (joint positions kept, the mesh not
moved: the inverse bind matrices follow) the soles stand on the floor (-1.1..0.0 cm) and the knees keep their bend.
Thigh and calf are left alone: aligning them too changed the walk's knee bend (20-34 -> 11-24 deg).

    python3 tools/characters/feet_rest.py blender/characters/<id>/export/human_<id>.glb [...]
(fix_hi3d.sh runs it right after rig_character.py)
"""
import json
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REF = os.path.join(HERE, "..", "..", "blender", "characters", "feet_rest.json")
BONES = ("foot_l", "foot_r", "ball_l", "ball_r")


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


def fix(path, ref):
    data = open(path, "rb").read()
    n = struct.unpack("<I", data[12:16])[0]
    j = json.loads(data[20:20 + n])
    binc = bytearray(data[20 + n + 8:])
    nodes = j["nodes"]
    parent = {c: i for i, nd in enumerate(nodes) for c in nd.get("children", [])}

    def world(i):
        m = local(nodes[i])
        return m if i not in parent else world(parent[i]) @ m
    byname = {nd.get("name"): i for i, nd in enumerate(nodes)}
    if any(b not in byname for b in BONES):
        print("FEETREST %s: no feet bones, left" % path)
        return
    old = {i: world(i) for i in range(len(nodes))}
    new = dict(old)
    report = []
    for b in BONES:
        i = byname[b]
        R = np.array(ref[b], float)
        cur = old[i][:3, :3]
        sc = np.linalg.norm(cur, axis=0)
        m = old[i].copy()
        m[:3, :3] = R @ np.diag(sc)
        new[i] = m
        d = R.T @ (cur / sc)
        report.append("%s %.0f" % (b, np.degrees(np.arccos(np.clip((np.trace(d) - 1) / 2, -1, 1)))))
    # new locals for the changed bones and their children (the children's worlds stay)
    touched = set(byname[b] for b in BONES)
    redo = touched | {c for i in touched for c in nodes[i].get("children", [])}
    for i in redo:
        P = new[parent[i]] if i in parent else np.eye(4)
        L = np.linalg.inv(P) @ new[i]
        sc = np.linalg.norm(L[:3, :3], axis=0)
        nd = nodes[i]
        nd.pop("matrix", None)
        nd["translation"] = [float(v) for v in L[:3, 3]]
        nd["rotation"] = [float(v) for v in m2q(L[:3, :3] / sc)]
        if np.abs(sc - 1).max() > 1e-5:
            nd["scale"] = [float(v) for v in sc]
        else:
            nd.pop("scale", None)
    # the skins' inverse binds: the rest skinning matrices stay what they were (the mesh does not move)
    for sk in j.get("skins", []):
        if "inverseBindMatrices" not in sk:
            continue
        a = j["accessors"][sk["inverseBindMatrices"]]
        bv = j["bufferViews"][a["bufferView"]]
        off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
        ibm = np.frombuffer(bytes(binc[off:off + 64 * a["count"]]), dtype=np.float32).reshape(-1, 4, 4).transpose(0, 2, 1).astype(np.float64)
        for k, ni in enumerate(sk["joints"]):
            if ni in touched:
                ibm[k] = np.linalg.inv(new[ni]) @ old[ni] @ ibm[k]
        binc[off:off + 64 * a["count"]] = ibm.transpose(0, 2, 1).astype(np.float32).tobytes()
    js = json.dumps(j, separators=(",", ":")).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    out = bytearray(struct.pack("<III", 0x46546C67, 2, 0))
    out += struct.pack("<II", len(js), 0x4E4F534A) + js
    out += struct.pack("<II", len(binc), 0x004E4942) + binc
    out[8:12] = struct.pack("<I", len(out))
    open(path, "wb").write(bytes(out))
    print("FEETREST %s: turned to Guy_a's rest (deg) %s" % (os.path.basename(path), ", ".join(report)))


if __name__ == "__main__":
    ref = json.load(open(REF))["world"]
    for p in sys.argv[1:]:
        fix(p, ref)
