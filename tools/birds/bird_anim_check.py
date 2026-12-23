"""Numbers and contact sheets for a bird's clips, run inside build_bird.py's Blender process:

    Blender -b --python blender/birds/build_bird.py -- Rook --no-export --anim-check [--anim-sheet] [--model-sheet]
    (cloud, no GPU: python3 tools/birds/bpy_run.py blender/birds/build_bird.py -- Rook --no-export --anim-check --anim-sheet)

--anim-check writes <out>/<Id>_anim.json and prints ANIM lines:
    seam      loops: the largest bone-tip jump (cm) from the clip's last frame back to its first, the velocity change
              across the seam (cm/frame, % of the bird's length) and kink = that change over the clip's own largest
              (<= 1: the seam is as smooth as the rest)
    pop       every clip: the largest one-frame bone-tip move against the clip's typical move (a pose switch / flip)
    slide     Walk: how far a planted foot moves on the ground (cm) while the body travels strideCm per clip (the
              engine plays Walk at speed / strideCm); Hop: planted feet against the root (in place)
    float     planted feet above / below the ground (cm)
    headhold  head-bobbing walkers: how far the head moves in the world during its hold (cm)
    join      ends that must meet: Takeoff starts at Idle 0 and ends at Flap 0, Land starts at Glide 0 and ends at Idle 0
    inside    wing and tail feather vertices inside the body skin (count, deepest mm) at a few frames of each clip
    headin    Sleep / Preen / Idle: head, bill and eye vertices inside the trunk's skin (the head turned back into the
              shoulder), beyond Idle frame 0
--anim-sheet renders <out>/sheets/<Id>_clips_side.png and _front.png: rows = clips, columns = phases.
--model-sheet renders <out>/sheets/<Id>_model.png: perched side, 3/4, front, back, open wings from above and below.
"""
import json
import math
import os

import bpy
import mathutils
import numpy as np
from mathutils.bvhtree import BVHTree

LOOPS = ("Idle", "Look", "Alert", "Hop", "Walk", "Flap", "Glide", "Bound", "Sleep")
CLIPS = ("Idle", "Look", "Alert", "Hop", "Walk", "Peck", "Eat", "Preen", "Call", "Takeoff", "Flap", "Glide", "Bound", "Land", "Sleep")
WINGISH = ("primary", "secondary", "tertial", "humeral", "gcovert", "mcovert", "lcovert", "pcovert", "covert", "alula", "tail",
           "underwing", "scapular", "p", "s")


def _frames(act):
    a, b = act.frame_range
    return int(round(a)), int(round(b))


def _tips(arm):
    mw = arm.matrix_world
    return {pb.name: np.array(mw @ pb.tail) for pb in arm.pose.bones}, {pb.name: np.array(mw @ pb.head) for pb in arm.pose.bones}


def _sample(arm, act):
    arm.animation_data.action = act
    f0, f1 = _frames(act)
    out = []
    for f in range(f0, f1 + 1):
        bpy.context.scene.frame_set(f)
        out.append(_tips(arm))
    return out


def check(G, arm, ob, acts):
    """G: build_bird's globals (SP, S, M, SPECIES, OUTDIR, names of the mesh parts)."""
    SP, SPECIES = G["SP"], G["SPECIES"]
    L = SP["lengthCm"]
    res = {"species": SPECIES, "lengthCm": L}
    samples = {n: _sample(arm, acts[n]) for n in CLIPS if n in acts}
    names = [pb.name for pb in arm.pose.bones]

    def jump(a, b):
        d = [np.linalg.norm(a[0][n] - b[0][n]) for n in names]
        i = int(np.argmax(d))
        return d[i] * 100, names[i]

    # seams
    seam = {}
    for n in LOOPS:
        if n not in samples:
            continue
        s = samples[n]
        j, bn = jump(s[-1], s[0])
        # velocity across the seam: (f1 - f0) vs (fn - fn-1)
        dv = max(np.linalg.norm((s[1][0][k] - s[0][0][k]) - (s[-1][0][k] - s[-2][0][k])) for k in names) * 100
        # against the clip's own largest frame-to-frame velocity change (a fast smooth beat turns hard at its top too):
        # <= 1 is as smooth as the rest of the clip, > 1 a kink at the seam
        inner = max(np.linalg.norm(s[i + 1][0][k] - 2 * s[i][0][k] + s[i - 1][0][k]) for i in range(1, len(s) - 1) for k in names) * 100
        seam[n] = dict(jump_cm=round(j, 3), bone=bn, dvel_cm=round(dv, 3), jump_pct=round(100 * j / L, 2), dvel_pct=round(100 * dv / L, 2),
                       kink=round(dv / max(inner, 1e-6), 2))
    res["seam"] = seam
    # pops: the largest one-frame move vs the clip's 90th percentile move
    pops = {}
    for n, s in samples.items():
        mv = []
        for a, b in zip(s, s[1:]):
            d = [np.linalg.norm(a[0][k] - b[0][k]) for k in names]
            i = int(np.argmax(d))
            mv.append((d[i] * 100, names[i]))
        top = max(mv)
        p90 = float(np.percentile([m[0] for m in mv], 90)) if mv else 0
        jumps = [m[0] for m in mv]
        # second difference (acceleration spikes): a pose switch shows as one frame far off its neighbours
        acc = 0.0
        accb = ""
        for i in range(1, len(s) - 1):
            for k in names:
                a_ = np.linalg.norm(s[i + 1][0][k] - 2 * s[i][0][k] + s[i - 1][0][k]) * 100
                if a_ > acc:
                    acc, accb = a_, k
                    if os.environ.get("BB_POP_DEBUG") == n:
                        print("POPDBG", n, i, k, round(a_, 2))
        pops[n] = dict(max_cm=round(top[0], 3), bone=top[1], p90_cm=round(p90, 3), acc_cm=round(acc, 3), acc_bone=accb,
                       acc_pct=round(100 * acc / L, 2), frames=len(jumps))
    res["pop"] = pops
    # feet
    stride = SP.get("strideCm", 0) / 100.0
    feet = {}
    for n in ("Walk", "Hop"):
        if n not in samples:
            continue
        s = samples[n]
        nf = len(s) - 1
        ground = min(min(fr[1][f"toes.{sd}"][2] for sd in "LR") for fr in s)
        out = {}
        for sd in "LR":
            pos = []
            for i, fr in enumerate(s):
                p = fr[1][f"toes.{sd}"].copy()
                if n == "Walk":
                    p[0] += stride * i / nf     # the body travels forward (+X) strideCm per clip
                pos.append(p)
            pos = np.array(pos)
            planted = pos[:, 2] < ground + 0.0015 * L / 20
            # runs of planted frames
            runs, cur = [], []
            for i, pl in enumerate(planted):
                if pl:
                    cur.append(i)
                elif cur:
                    runs.append(cur)
                    cur = []
            if cur:
                if runs and runs[0][0] == 0 and n == "Walk":   # wraps round the loop
                    runs[0] = cur + runs[0]
                else:
                    runs.append(cur)
            slide = 0.0
            for r in runs:
                pr = pos[r]
                if n == "Walk" and r[0] > r[-1]:   # wrapped: undo one stride on the wrapped half
                    pr = pr.copy()
                    k = r.index(0)
                    pr[k:, 0] += stride
                slide = max(slide, float(np.ptp(pr[:, 0])) * 100, float(np.ptp(pr[:, 1])) * 100)
            out[sd] = dict(slide_cm=round(slide, 3), planted_frac=round(float(planted.mean()), 2), runs=len(runs),
                           float_cm=round(float(pos[:, 2].min() - 0.0) * 100, 3))
        feet[n] = out
        if n == "Walk" and G["M"].get("head_bob"):
            hp = np.array([fr[1]["head"][0] + stride * i / nf for i, fr in enumerate(s)])
            vel = np.abs(np.diff(hp)) * 100
            hold = vel < np.percentile(vel, 50)
            feet["headhold_cm_per_frame"] = round(float(vel[hold].mean()), 4)
            feet["headthrust_cm_per_frame"] = round(float(vel[~hold].mean()), 4)
            feet["body_cm_per_frame"] = round(stride * 100 / nf, 4)
    res["feet"] = feet
    # joins between clips
    join = {}
    pairs = (("Idle", 0, "Takeoff", 0), ("Takeoff", -1, "Flap", 0), ("Glide", 0, "Land", 0), ("Land", -1, "Idle", 0))
    for a, ia, b, ib in pairs:
        if a in samples and b in samples:
            j, bn = jump(samples[a][ia], samples[b][ib])
            join[f"{a}[{ia}]-{b}[{ib}]"] = dict(cm=round(j, 3), bone=bn, pct=round(100 * j / L, 2))
    res["join"] = join
    # the wingtip's path in Flap, seen from the side (forward, up; cm from the shoulder): a figure-eight, not a line
    if "Flap" in samples:
        tip = []
        for fr in samples["Flap"]:
            d = fr[0]["p%d.L" % G["M"]["n_prim"]] - fr[1]["humerus.L"]
            tip.append((round(float(d[0]) * 100, 1), round(float(d[2]) * 100, 1)))
        res["flap_tip"] = tip
        xs = [t[0] for t in tip]
        res["flap_tip_fwd_range_cm"] = round(max(xs) - min(xs), 1)
    # body pitch (deg, nose up +) and height (cm) through Takeoff and Land: a jump rising at 20-40 deg, a flare that
    # only stands the body up at the end
    for n in ("Takeoff", "Land"):
        if n in samples:
            tr = []
            for fr in samples[n]:
                d = fr[0]["body"] - fr[1]["body"]
                tr.append((round(math.degrees(math.atan2(d[2], d[0])), 1), round(float(fr[1]["body"][2]) * 100, 1)))
            res[f"pitch_{n}"] = tr
    res["strays"] = strays(G, arm, ob, acts)
    res["inside"] = inside(G, arm, ob, acts)
    res["headin"] = headin(G, arm, ob, acts)
    path = os.path.join(G["OUTDIR"], f"{SPECIES}_anim.json")
    os.makedirs(G["OUTDIR"], exist_ok=True)
    json.dump(res, open(path, "w"), indent=1, default=float)
    for k in ("seam", "pop", "feet", "join", "strays", "inside", "headin", "pitch_Takeoff", "pitch_Land"):
        print("ANIM", SPECIES, k, json.dumps(res.get(k), default=float))
    return res


def strays(G, arm, ob, acts, far=0.22):
    """Cards standing off the folded bird (Idle frame 0): parts with a vertex farther than `far` x length from the body
    skin (the tail and the legs excepted). Names the part and the bone that carries its farthest vertex."""
    names = G["names"]
    if "lint_part" not in ob.data.attributes:
        return {}
    pp = _parts(ob, names)
    me = ob.data
    L = G["SP"]["lengthCm"] / 100
    arm.animation_data.action = acts["Idle"]
    bpy.context.scene.frame_set(_frames(acts["Idle"])[0])
    dg = bpy.context.evaluated_depsgraph_get()
    ev = ob.evaluated_get(dg)
    em = ev.to_mesh()
    co = [mathutils.Vector(v.co) for v in em.vertices]
    ev.to_mesh_clear()
    if os.environ.get("BB_STRAY_DEBUG"):
        for b in ("humerus.R", "s10.R", "s11.R", "s12.R", "p1.R"):
            pb = arm.pose.bones[b]
            print("BONE", b, "parent", pb.parent.name, "head", tuple(round(x, 4) for x in pb.head), "tail", tuple(round(x, 4) for x in pb.tail),
                  "rest", tuple(round(x, 4) for x in pb.bone.head_local), "q", tuple(round(x, 3) for x in pb.rotation_quaternion), "loc", tuple(round(x, 4) for x in pb.location))
    body = {k for k, v in names.items() if v in ("body", "scanbody")}
    polys = [tuple(p.vertices) for p, part in zip(me.polygons, pp) if part in body]
    bvh = BVHTree.FromPolygons(co, polys, all_triangles=False)
    out = {}
    for poly, part in zip(me.polygons, pp):
        nm = names.get(int(part), "?")
        base = nm.replace("_R", "")
        if part in body or base.startswith(("tail", "tube", "web", "beak", "mouth", "eye", "lid", "claw", "toe")):
            continue
        for v in poly.vertices:
            hit = bvh.find_nearest(co[v])
            if hit[0] is not None and hit[3] > far * L:
                g = max(me.vertices[v].groups, key=lambda g: g.weight, default=None)
                bn = ob.vertex_groups[g.group].name if g else "?"
                key = f"{nm}#{int(part)}"
                d = round(hit[3] / L, 2)
                if key not in out or out[key][0] < d:
                    out[key] = (d, bn)
                    if os.environ.get("BB_STRAY_DEBUG"):
                        print("STRAY", key, "bind", tuple(round(x, 4) for x in me.vertices[v].co), "posed", tuple(round(x, 4) for x in co[v]),
                              [(ob.vertex_groups[g.group].name, round(g.weight, 3)) for g in me.vertices[v].groups],
                              "sb", G["sb"].verts[v] if "sb" in G else None, G["sb"].weights[v] if "sb" in G else None, "S", G["S"])
    return dict(sorted(out.items(), key=lambda x: -x[1][0])[:12])


def _parts(ob, names):
    me = ob.data
    pp = np.empty(len(me.polygons), int)
    me.attributes["lint_part"].data.foreach_get("value", pp)
    return pp


UP = mathutils.Vector((0, 0, 1))


def _odd(bvh, p, d):
    """Ray parity: an odd number of body surfaces crossed going from p along d = p is inside the (closed) body."""
    n, o = 0, p.copy()
    for _ in range(12):
        hit = bvh.ray_cast(o, d)
        if hit[0] is None:
            break
        n += 1
        o = hit[0] + d * 1e-5
    return n % 2 == 1


def inside(G, arm, ob, acts, phases=(0.0, 0.25, 0.5, 0.75)):
    """Wing / tail card vertices inside the body skin (ray parity up and down), depth = distance to the skin."""
    names = G["names"]
    if "lint_part" not in ob.data.attributes:
        return {}
    pp = _parts(ob, names)
    me = ob.data
    body_parts = {k for k, v in names.items() if v in ("body", "scanbody")}
    wing_parts = {k for k, v in names.items() if v.rstrip("_R").split("_")[0] in WINGISH or v.startswith(("p", "s")) and v[1:2].isdigit()}
    poly_part = pp
    body_polys = [i for i, p in enumerate(poly_part) if p in body_parts]
    wing_verts = set()
    for i, p in enumerate(poly_part):
        if p in wing_parts:
            wing_verts.update(me.polygons[i].vertices)
    wing_verts = np.array(sorted(wing_verts))
    out = {}
    if not len(body_polys) or not len(wing_verts):
        return {"note": "no body or wing parts"}
    tag = {k: names[k] for k in wing_parts}
    vpart = {}
    for i, p in enumerate(poly_part):
        if p in wing_parts:
            for v in me.polygons[i].vertices:
                vpart[v] = tag[p]
    # the head and neck tucked into the plumage (preening, sleeping) cover the wing by design: not counted
    dom = {}
    for poly_i in body_polys:
        for v in me.polygons[poly_i].vertices:
            if v not in dom:
                g = max(me.vertices[v].groups, key=lambda g: g.weight, default=None)
                dom[v] = ob.vertex_groups[g.group].name if g else ""
    headish = {i for i, poly_i in enumerate(body_polys)
               if sum(dom[v].startswith(("neck", "head", "jaw")) for v in me.polygons[poly_i].vertices) * 2 > len(me.polygons[poly_i].vertices)}

    def probe(act, fr, skip_head=True):
        arm.animation_data.action = act
        bpy.context.scene.frame_set(fr)
        dg = bpy.context.evaluated_depsgraph_get()
        ev = ob.evaluated_get(dg)
        em = ev.to_mesh()
        co = np.empty(len(em.vertices) * 3)
        em.vertices.foreach_get("co", co)
        co = co.reshape(-1, 3)
        polys = [tuple(em.polygons[i].vertices) for i in body_polys]
        ev.to_mesh_clear()
        bvh = BVHTree.FromPolygons([mathutils.Vector(c) for c in co], polys, all_triangles=False)
        got = {}
        for v in wing_verts:
            p = mathutils.Vector(co[v])
            hit = bvh.find_nearest(p)
            if hit[0] is None or hit[3] < 0.001 or (skip_head and hit[2] in headish):
                continue
            if _odd(bvh, p, UP) and _odd(bvh, p, -UP):
                got[int(v)] = hit[3]
        if os.environ.get("BB_CHK_KEY") == f"{act.name}:{fr}":
            for v in sorted((v for v in got if v not in REST), key=lambda v: -got[v])[:4]:
                g = max(me.vertices[v].groups, key=lambda g: g.weight)
                print("CHKKEY", v, ob.vertex_groups[g.group].name, "bind", tuple(round(c, 4) for c in me.vertices[v].co), "posed",
                      tuple(round(float(c), 4) for c in co[v]), "dep mm", round(got[v] * 1000, 2))
        return got

    REST = {}
    # inside at rest by design (roots under the skin; the folded wrist tucked against the neck's base counts here
    # too, or a head turned off it would "push" those in)
    rest = probe(acts["Idle"], _frames(acts["Idle"])[0], skip_head=False)
    REST.update(rest)
    out["rest"] = dict(verts=len(rest), deepest_mm=round(max(rest.values(), default=0) * 1000, 2), of=int(len(wing_verts)))
    for n in CLIPS:
        if n not in acts:
            continue
        f0, f1 = _frames(acts[n])
        worst = (0, 0.0, [], None)
        for ph in phases:
            got = probe(acts[n], int(round(f0 + ph * (f1 - f0))))
            # what this pose pushes in beyond the folded rest (roots under the skin are by design)
            extra = {v: d for v, d in got.items() if v not in rest and d > 0.002}
            if len(extra) > worst[0]:
                who = {}
                for v in extra:
                    who[vpart[v]] = who.get(vpart[v], 0) + 1
                worst = (len(extra), max(extra.values()), sorted(who.items(), key=lambda x: -x[1])[:4], ph)
        out[n] = dict(verts=worst[0], deepest_mm=round(worst[1] * 1000, 2), parts=worst[2], phase=worst[3])
        if os.environ.get("BB_INSIDE_DEBUG") in (n, "all") and worst[3] is not None:   # where: part, bone, depth, phase
            for ph in phases:
                got = probe(acts[n], int(round(f0 + ph * (f1 - f0))))
                extra = {v: d for v, d in got.items() if v not in rest and d > 0.002}
                byb = {}
                for v, dd in extra.items():
                    g = max(me.vertices[v].groups, key=lambda g: g.weight, default=None)
                    bn = ob.vertex_groups[g.group].name if g else "?"
                    k = (vpart[v], bn)
                    c, m = byb.get(k, (0, 0.0))
                    byb[k] = (c + 1, max(m, dd))
                print("INSIDE", n, ph, sorted(((k, c, round(m * 1000, 1)) for k, (c, m) in byb.items()), key=lambda x: -x[2])[:10])
    return out


def headin(G, arm, ob, acts, clips=("Sleep", "Preen", "Idle"), phases=tuple(i / 16 for i in range(16))):
    """The head turned back (Sleep, Preen) pushed into the shoulders: vertices carried mostly by head / jaw / eye bones
    (skin, head feathers, bill) inside the body skin that is not the head's or the neck's own (ray parity up and down),
    beyond what Idle frame 0 has there. Deepest mm, count, phase."""
    names = G["names"]
    if "lint_part" not in ob.data.attributes:
        return {}
    pp = _parts(ob, names)
    me = ob.data
    body_parts = {k for k, v in names.items() if v in ("body", "scanbody")}
    body_polys = [i for i, p in enumerate(pp) if p in body_parts]
    dom = {}
    for v in me.vertices:
        g = max(v.groups, key=lambda g: g.weight, default=None)
        dom[v.index] = ob.vertex_groups[g.group].name if g else ""
    headv = np.array([i for i, b in dom.items() if b.startswith(("head", "jaw", "eye"))])
    trunk = [i for i in body_polys if sum(not dom[v].startswith(("neck", "head", "jaw", "eye")) for v in me.polygons[i].vertices) * 2
             > len(me.polygons[i].vertices)]
    if not len(headv) or not trunk:
        return {"note": "no head or trunk"}

    def probe(act, fr):
        arm.animation_data.action = act
        bpy.context.scene.frame_set(fr)
        dg = bpy.context.evaluated_depsgraph_get()
        ev = ob.evaluated_get(dg)
        em = ev.to_mesh()
        co = np.empty(len(em.vertices) * 3)
        em.vertices.foreach_get("co", co)
        co = co.reshape(-1, 3)
        polys = [tuple(em.polygons[i].vertices) for i in trunk]
        ev.to_mesh_clear()
        bvh = BVHTree.FromPolygons([mathutils.Vector(c) for c in co], polys, all_triangles=False)
        got = {}
        for v in headv:
            pv = mathutils.Vector(co[v])
            hit = bvh.find_nearest(pv)
            if hit[0] is None or hit[3] < 0.001:
                continue
            if _odd(bvh, pv, UP) and _odd(bvh, pv, -UP):
                got[int(v)] = hit[3]
        return got

    # the bill apart (preening, its tip works in the plumage at the skin): vertices ahead of the jaw bone's root
    jb = arm.data.bones.get("jaw")
    bill = set()
    if jb is not None:
        mw = ob.matrix_world.inverted() @ arm.matrix_world
        jx = (mw @ jb.head_local).x
        bill = {int(v) for v in headv if me.vertices[v].co.x > jx}
    rest = probe(acts["Idle"], _frames(acts["Idle"])[0])
    out = {"rest": len(rest)}
    for n in clips:
        if n not in acts:
            continue
        f0, f1 = _frames(acts[n])
        worst = (0, 0.0, None)
        skull = (0.0, None)
        for ph in phases:
            got = probe(acts[n], int(round(f0 + ph * (f1 - f0))))
            extra = {v: d for v, d in got.items() if v not in rest and d > 0.002}
            if extra and max(extra.values()) > worst[1]:
                worst = (len(extra), max(extra.values()), ph)
            if os.environ.get("BB_HEADIN_DEBUG") == n and extra:
                top = sorted(extra.items(), key=lambda x: -x[1])[:6]
                hb = arm.pose.bones["head"]
                print("HEADPOSE", n, int(round(f0 + ph * (f1 - f0))), tuple(round(c, 4) for c in arm.matrix_world @ hb.head),
                      tuple(round(c, 4) for c in arm.matrix_world @ arm.pose.bones["jaw"].tail))
                print("HEADIN", n, ph, [(v, dom[v], tuple(round(c, 3) for c in me.vertices[v].co), round(d * 1000, 1)) for v, d in top])
            sk = [d for v, d in extra.items() if v not in bill]
            if sk and max(sk) > skull[0]:
                skull = (max(sk), ph)
        out[n] = dict(verts=worst[0], deepest_mm=round(worst[1] * 1000, 2), phase=worst[2],
                      skull_mm=round(skull[0] * 1000, 2), skull_phase=skull[1])
    return out


# ------------------------------------------------------------------------------------------------ sheets
def _cam(name="ACam"):
    sc = bpy.context.scene
    cd = bpy.data.cameras.get(name) or bpy.data.cameras.new(name)
    cd.type = "ORTHO"
    cd.clip_start, cd.clip_end = 0.001, 50
    co = bpy.data.objects.get(name) or bpy.data.objects.new(name, cd)
    if co.name not in sc.collection.objects:
        sc.collection.objects.link(co)
    sc.camera = co
    return co, cd


def _light():
    sc = bpy.context.scene
    if not bpy.data.objects.get("ASun"):
        sd = bpy.data.lights.new("ASun", "SUN")
        sd.energy = 3.5
        sd.angle = 0.2
        sun = bpy.data.objects.new("ASun", sd)
        sc.collection.objects.link(sun)
        sun.rotation_euler = mathutils.Vector((-0.5, 0.6, -0.75)).to_track_quat("-Z", "Y").to_euler()
    w = sc.world or bpy.data.worlds.new("W")
    sc.world = w
    try:
        w.use_nodes = True
        b = next(n for n in w.node_tree.nodes if n.type == "BACKGROUND")
        b.inputs["Color"].default_value = (0.62, 0.66, 0.72, 1)
        b.inputs["Strength"].default_value = 1.0
    except Exception:
        pass
    sc.view_settings.view_transform = "AgX"


def _shot(G, path, loc, look, scale, res):
    sc = bpy.context.scene
    G["C"].set_engine(sc)
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.film_transparent = False
    co, cd = _cam()
    cd.ortho_scale = scale
    co.location = loc
    d = mathutils.Vector(look) - mathutils.Vector(loc)
    if abs(d.normalized().z) < 0.95:
        co.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    else:   # straight down / up: the bird's forward (+X) to the top of the frame
        co.rotation_euler = (0, 0, -math.pi / 2) if d.z < 0 else (math.pi, 0, -math.pi / 2)
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


def _ground(G, on):
    sc = bpy.context.scene
    g = bpy.data.objects.get("AGround")
    if on and not g:
        me = bpy.data.meshes.new("AGround")
        r = 5.0
        me.from_pydata([(-r, -r, 0), (r, -r, 0), (r, r, 0), (-r, r, 0)], [], [(0, 1, 2, 3)])
        g = bpy.data.objects.new("AGround", me)
        m = bpy.data.materials.new("AGroundM")
        m.use_nodes = True
        G["C"].principled(m).inputs["Base Color"].default_value = (0.36, 0.38, 0.33, 1)
        me.materials.append(m)
        sc.collection.objects.link(g)
    if g:
        g.hide_render = not on


def _grid(files, rows, cols, cw, ch, labels_r, labels_c, out):
    from PIL import Image, ImageDraw
    lab = 70
    sheet = Image.new("RGB", (lab + cols * cw, 18 + rows * ch), "white")
    dr = ImageDraw.Draw(sheet)
    for c, t in enumerate(labels_c):
        dr.text((lab + c * cw + 4, 3), t, fill="black")
    for r, t in enumerate(labels_r):
        dr.text((3, 18 + r * ch + ch // 2), t, fill="black")
    for (r, c), f in files.items():
        if os.path.exists(f):
            im = Image.open(f).convert("RGB").resize((cw, ch))
            sheet.paste(im, (lab + c * cw, 18 + r * ch))
    sheet.save(out)
    print("SHEET", out)


def anim_sheet(G, arm, acts, phases=(0.0, 0.17, 0.33, 0.5, 0.67, 0.83), clips=None, views=("side", "front")):
    SP = G["SP"]
    L = SP["lengthCm"] / 100
    span = SP["wingspanCm"] / 100
    d = os.path.join(G["OUTDIR"], "sheets")
    tmp = os.path.join(d, "tmp")
    os.makedirs(tmp, exist_ok=True)
    _light()
    _ground(G, True)
    if os.environ.get("BB_CLIPS"):   # a closer look: BB_CLIPS=Takeoff,Land BB_PHASES=8
        clips = os.environ["BB_CLIPS"].split(",")
    if os.environ.get("BB_PHASES"):
        k = int(os.environ["BB_PHASES"])
        phases = [i / k for i in range(k)] + ([1.0] if clips and set(clips) & {"Takeoff", "Land"} else [])
    clips = clips or [c for c in CLIPS if c in acts]
    cw, ch = (320, 240) if os.environ.get("BB_PHASES") else (240, 180)
    if os.environ.get("BB_CELL"):
        cw, ch = (int(x) for x in os.environ["BB_CELL"].split("x"))
    views = os.environ.get("BB_VIEWS", ",".join(views)).split(",")
    for view in views:
        files = {}
        _ground(G, view != "below")   # (the ground hid everything from under it)
        for r, n in enumerate(clips):
            arm.animation_data.action = acts[n]
            f0, f1 = _frames(acts[n])
            fly = n in ("Takeoff", "Flap", "Glide", "Bound", "Land")
            sc_ = (max(span * 1.08, L * 1.5) if fly else L * 1.5) * float(os.environ.get("BB_ZOOM", 1.0))
            cz = L * 0.35 if not fly else L * 0.45
            for c, ph in enumerate(phases):
                fr = int(round(f0 + ph * (f1 - f0)))
                bpy.context.scene.frame_set(fr)
                if view == "side":
                    loc, look = (0.0, 6.0, cz), (0.0, 0.0, cz)   # from the bird's left
                elif view == "top":
                    loc, look = (0.0, 0.0, 6.0), (0.0, 0.0, 0.0)
                elif view == "q":    # three-quarter from the front left, above
                    loc, look = (4.0, 4.0, cz + 2.5), (0.0, 0.0, cz)
                elif view == "qb":   # three-quarter from behind on the left, above (a sleeping bird's head on its back)
                    loc, look = (-4.0, 4.0, cz + 3.0), (0.0, 0.0, cz)
                elif view == "below":   # straight from under the bird (the underwing)
                    loc, look = (0.0, 0.0, cz - 6.0), (0.0, 0.0, cz)
                else:
                    loc, look = (6.0, 0.0, cz + 0.6), (0.0, 0.0, cz)
                f = os.path.join(tmp, f"{n}_{view}_{c}.png")
                _shot(G, f, loc, look, sc_, (cw, ch))
                files[(r, c)] = f
        _grid(files, len(clips), len(phases), cw, ch, clips, [f"t={p:.2f}" for p in phases],
              os.path.join(d, f"{G['SPECIES']}_clips_{view}.png"))
    _ground(G, False)


def model_sheet(G, arm, acts):
    SP = G["SP"]
    L = SP["lengthCm"] / 100
    span = SP["wingspanCm"] / 100
    d = os.path.join(G["OUTDIR"], "sheets")
    tmp = os.path.join(d, "tmp")
    os.makedirs(tmp, exist_ok=True)
    _light()
    cw, ch = 360, 270
    files = {}
    shots = [("Idle", 0, (0.0, 6.0, L * 0.35), (0, 0, L * 0.35), L * 1.4, "side"),
             ("Idle", 0, (4.0, 4.0, 2.5), (0, 0, L * 0.3), L * 1.4, "3/4"),
             ("Idle", 0, (6.0, 0.0, L * 0.5), (0, 0, L * 0.35), L * 1.2, "front"),
             ("Idle", 0, (-4.0, 2.5, 3.5), (0, 0, L * 0.3), L * 1.4, "back"),
             ("Glide", 0, (-L * 0.1, 0.0, 6.0), (0, 0, L * 0.3), span * 1.08, "glide top"),
             ("Glide", 0, (-L * 0.1, 0.0, -6.0), (0, 0, L * 0.3), span * 1.08, "glide below")]
    for c, (clipn, fr, loc, look, scl, lab) in enumerate(shots):
        arm.animation_data.action = acts[clipn]
        bpy.context.scene.frame_set(fr)
        f = os.path.join(tmp, f"model_{c}.png")
        _shot(G, f, loc, look, scl, (cw, ch))
        files[(c // 3, c % 3)] = f
    _grid(files, 2, 3, cw, ch, [G["SPECIES"], ""], [s[5] for s in shots[:3]], os.path.join(d, f"{G['SPECIES']}_model.png"))


def wing_sheet(G, arm, acts):
    """<out>/sheets/<Id>_wing.png: the left wing spread (Glide 0) from above and below, close, and the whole bird from
    above in Flap's upstroke and downstroke (BB_WING_RES=WxH per cell)."""
    SP = G["SP"]
    L = SP["lengthCm"] / 100
    span = SP["wingspanCm"] / 100
    d = os.path.join(G["OUTDIR"], "sheets")
    tmp = os.path.join(d, "tmp")
    os.makedirs(tmp, exist_ok=True)
    _light()
    cw, ch = (int(x) for x in os.environ.get("BB_WING_RES", "640x400").split("x"))
    half = span * 0.5
    # the left wing is +Y in Blender (the bird looks along +X): centre on it
    shots = [("Glide", 0.0, (0.0, half * 0.48, 6.0), (0.0, half * 0.48, 0.0), half * 1.15, "left wing, above"),
             ("Glide", 0.0, (0.0, half * 0.48, -6.0), (0.0, half * 0.48, 0.0), half * 1.15, "left wing, below"),
             ("Flap", 0.0, (0.0, 0.0, 6.0), (0.0, 0.0, 0.0), span * 1.08, "Flap 0, above"),
             ("Flap", 0.5, (0.0, 0.0, 6.0), (0.0, 0.0, 0.0), span * 1.08, "Flap 0.5, above"),
             ("Glide", 0.0, (-3.0, 4.0, 3.5), (0.0, half * 0.45, L * 0.3), half * 1.5, "glide, behind left above"),
             ("Glide", 0.0, (3.0, 4.0, -2.5), (0.0, half * 0.45, L * 0.3), half * 1.5, "glide, front left below")]
    files = {}
    for c, (clipn, ph, loc, look, scl, lab) in enumerate(shots):
        arm.animation_data.action = acts[clipn]
        f0, f1 = _frames(acts[clipn])
        bpy.context.scene.frame_set(int(round(f0 + ph * (f1 - f0))))
        f = os.path.join(tmp, f"wing_{c}.png")
        _shot(G, f, loc, look, scl, (cw, ch))
        files[(c // 2, c % 2)] = f
    _grid(files, 3, 2, cw, ch, [G["SPECIES"], "", ""], [s[5] for s in shots[:2]], os.path.join(d, f"{G['SPECIES']}_wing.png"))
