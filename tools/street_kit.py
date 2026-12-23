"""The lanes' eye-level street kit (round 10; docs/city_plan.md "At eye level"): the footway of precast flags, the
yellow gas main with its clips and a riser into each flat, the downpipes with hoppers, shoes and splash blocks, the
ground floor's window bars, the doorsteps and the lamp poles' plates, feeder boxes and conduits.

Round 9 drew all of it into the City_Lamps_* chunk meshes (one copy per bay: 41k -> 168k triangles, ~6 MB of
geometry and complex collision). Every lane bay is the same 7.5 m dwelling bay, so here each piece is ONE small mesh
(a kit), placed per bay as an instance: Content/City/street_kit.json carries the kits as vertex arrays (map metres
along +X, seaward -Y, up +Z; in the CityKit's vertex format: colour linear RGB + roughness, UV0 metres for the
material's pattern, UV1 = pattern, tile) and the instances (kit, x, y, z (Unreal metres), yaw, scale x, scale z).
ALyudPublicSpaces builds them at play like the city kit's props: M_CityProp (one material, the slabs pattern draws
the flags' joints, their tone and cracks), one instanced set per kit, a short draw distance, no collision, no
distance fields.

  python3 tools/street_kit.py            # writes unreal/Lyudmilovsk/Content/City/street_kit.json
  python3 tools/street_kit.py --check    # fails if the committed file is not what the plan gives
  python3 tools/street_kit.py --obj DIR  # the kits as .obj, for a look in Blender
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import city_mesh as M  # noqa: E402
import city_plan as C  # noqa: E402
import world_mesh as WM  # noqa: E402

OUT = os.path.join(HERE, "..", "unreal", "Lyudmilovsk", "Content", "City", "street_kit.json")
BAY_L = 7.5             # every lane bay (C.wall_bays, kind dwelling) is 7.42..7.5 m: the kits are drawn for 7.5, scaled in x
WALL_H = 7.0            # the downpipe's wall (7.0 or 7.2): scaled in z
GAS_U = -0.6            # the riser's place along the bay (round 9 drew it at -0.75..-0.45 by the bay's hash)

# skins: (linear rgb, roughness, pattern (CityKit EPattern: 0 none, 1 slabs), tile) -- the chunks' glTF colours
SKINS = {
    "gas": ((0.6, 0.42, 0.14), 0.5, 0, 0.0),          # City_Door_Ochre
    "steel": ((0.18, 0.2, 0.22), 0.55, 0, 0.0),       # City_Door
    "flags": ((0.40, 0.385, 0.355), 0.9, 1, 0.9),     # precast flags: slabs pattern, 0.9 cells (UV0 scaled to the flags)
    "edging": ((0.36, 0.35, 0.33), 0.92, 1, 1.0),     # the edging stone: a joint every metre
    "conc": ((0.40, 0.385, 0.355), 0.92, 1, 2.0),     # doorsteps, splash blocks: the slabs' tone and grain, no joint on them
}
SKIN_IDS = {k: i for i, k in enumerate(SKINS)}

# the kits: name -> (draw distance m, casts shadow). Their geometry is per kit, not per bay, so the pipes are rounder
# than round 9 could afford in the chunks (the main 6-sided, the downpipe 6, the riser 5)
KITS = {
    "bay": (150.0, True),         # footway + gas main with its clips + riser and tap + doorstep (a shut flat's bay)
    "bay_open": (150.0, True),    # the same without the doorstep (an open flat's doorway)
    "gas_rise": (90.0, True),     # a run's first bay: the main's riser out of the ground with its stop valve
    "downpipe": (90.0, True),     # hopper, pipe, two clamps, shoe, splash block
    "grille": (70.0, False),      # the ground-floor window's bars with a rising-sun fan
    "lamp_box": (70.0, False),    # pole number plate + the street lighting's feeder box + its cable
    "lamp_conduit": (70.0, False),  # pole number plate + a conduit up the pole
}

O, A, N = (0.0, 0.0), (1.0, 0.0), (0.0, -1.0)    # the kit's bay frame: u along +X, s seaward = -Y


class KitPrim(WM.Prim):
    """A Prim in map space (no glTF swizzle) with a skin per vertex; the pattern skins get UV0 in pattern cells."""

    def __init__(self):
        super().__init__()
        self.skin = []
        self.cur = "steel"
        self.uvfn = None

    def vert(self, p, n, uv):
        self.pos.extend(p)
        self.nrm.extend(n)
        self.uv.extend(self.uvfn(p, n) if self.uvfn else (0.0, 0.0))
        self.skin.append(SKIN_IDS[self.cur])
        return len(self.pos) // 3 - 1


class Kit:
    def __init__(self):
        self.prim = KitPrim()

    def p(self, skin, uvfn=None):
        self.prim.cur = skin
        self.prim.uvfn = uvfn
        return self.prim


def _plain_uv(off_u=0.0, off_v=0.0, su=1.0, sv=1.0):
    """UV0 for a pattern face: tops (u, s), the faces along the bay (u, z), the end faces (s, z); scaled to cells."""
    def f(p, n):
        u, s, z = p[0], -p[1], p[2]
        if abs(n[2]) > 0.7:
            return ((u + off_u) * su, (s + off_v) * sv)
        if abs(n[0]) > 0.7:
            return ((s + off_v) * sv, z * su)
        return ((u + off_u) * su, z * sv + off_v * sv)
    return f


# --- the kits, drawn after round 9's city_mesh._footway / _wall_pipes / _lamp_fittings (z = the bay's lower level 0)

def kit_footway(k):
    """The flags 2.5 cm proud of the asphalt from the plinth to the edging: one top (the material's slabs pattern
    draws two rows of ~1 m flags laid half a flag apart, their joints, tones and cracks), the edging stone with its
    rounded edge, both ends closed (where a run meets a stair the end shows; between two bays it is hidden)."""
    half = BAY_L / 2 + 0.03
    zt = C.FOOTWAY_TOP
    s_in, s_out = 0.065, C.FOOTWAY_W - M.EDGE_W
    row = (s_out - s_in) / 2
    nf = max(1, int(round(2 * half / M.FLAG)))
    fl = 2 * half / nf
    t = SKINS["flags"][3]
    flags = k.p("flags", _plain_uv(half, -s_in, t / fl, t / row))
    # the cells are t x t in UV: u scaled to a flag's length, s to a row's width
    M._quad(flags, O, A, N, [(-half, s_in, zt), (half, s_in, zt), (half, s_out, zt), (-half, s_out, zt)], (0, 0, 1))
    S_, N_ = (0.0, 1.0, 0.0), (0.0, -1.0, 0.0)
    e0, e1, et = s_out + 0.004, C.FOOTWAY_W, 0.1
    ed = k.p("edging", _plain_uv(half + 0.5, 0.4 - e0))
    M._quad(ed, O, A, N, [(-half, e0, et), (half, e0, et), (half, e1 - 0.02, et), (-half, e1 - 0.02, et)], (0, 0, 1))
    ch = (0.0, -0.7071, 0.7071)
    M._quad(ed, O, A, N, [(half, e1 - 0.02, et), (-half, e1 - 0.02, et), (-half, e1, et - 0.02), (half, e1, et - 0.02)], ch)
    M._quad(ed, O, A, N, [(-half, e1, 0.04), (half, e1, 0.04), (half, e1, et - 0.02), (-half, e1, et - 0.02)], N_)
    M._quad(ed, O, A, N, [(half, e0, zt - 0.002), (-half, e0, zt - 0.002), (-half, e0, et), (half, e0, et)], S_)
    for sgn in (-1.0, 1.0):
        u = sgn * half
        M._quad(ed, O, A, N, [(u, s_in, 0.04), (u, e1, 0.04), (u, e1, et), (u, s_in, zt)], (sgn, 0.0, 0.0))


ZG, SG, RG = 2.85, 0.1, 0.032    # the gas main: height, off the wall, radius


def kit_gas(k):
    """The main through the bay (capped: a run's last bay ends it; between bays the caps are inside the next one's
    tube), two clips on brackets, the riser into the flat with its tap."""
    half = BAY_L / 2 + 0.02
    gas = k.p("gas")
    M._tube(gas, O, A, N, [(-half - 0.01, SG, ZG), (half + 0.01, SG, ZG)], RG, 6, caps=(True, True))
    for u in (-half + 1.6, half - 1.6):
        M._bar(gas, O, A, N, u - 0.025, u + 0.025, 0.0, SG - RG + 0.004, ZG - 0.035, ZG + 0.035)
    riser = M._bend_path([(GAS_U, SG, ZG), (GAS_U, SG, 2.35), (GAS_U, 0.0, 2.35)], 0.07, 1)
    M._tube(gas, O, A, N, riser, 0.016, 5)
    M._bar(gas, O, A, N, GAS_U - 0.03, GAS_U + 0.03, SG - 0.03, SG + 0.03, 2.55, 2.62)
    steel = k.p("steel")
    M._bar(steel, O, A, N, GAS_U - 0.002, GAS_U + 0.1, SG - 0.008, SG + 0.008, 2.6, 2.615, bottom=False)


def kit_doorstep(k):
    conc = k.p("conc", _plain_uv(0.9, 0.5))
    for kind, u, sill, ww, wh in C.DWELLING_OPENINGS:
        if kind == "door":
            M._bar(conc, O, A, N, u - ww / 2 - 0.2, u + ww / 2 + 0.2, -0.02, 0.42, 0.0, 0.17, bottom=False)


def kit_gas_rise(k):
    """A run's start: the main comes up out of the footway into a tee on it, a stop valve at hand height."""
    half = BAY_L / 2 + 0.02
    u = -half + 0.35
    gas = k.p("gas")
    M._tube(gas, O, A, N, [(u, SG, C.FOOTWAY_TOP - 0.05), (u, SG, ZG)], RG, 6)
    M._bar(gas, O, A, N, u - 0.06, u + 0.06, SG - 0.05, SG + 0.05, 1.15, 1.27)
    M._bar(gas, O, A, N, u - 0.05, u + 0.05, SG - RG - 0.008, SG + RG + 0.008, ZG - 0.06, ZG + 0.045, bottom=True)   # the tee
    steel = k.p("steel")
    M._bar(steel, O, A, N, u - 0.15, u + 0.15, SG - 0.012, SG + 0.012, 1.29, 1.31)


def kit_downpipe(k):
    """At u = 0 of its own frame, for a 7 m wall (scaled in z for a 7.2 one)."""
    steel = k.p("steel")
    up, sd, rd = WALL_H, 0.2, 0.05
    M._bar(steel, O, A, N, -0.13, 0.13, 0.02, 0.3, up - 0.42, up - 0.16)              # the hopper
    path = M._bend_path([(0.0, sd, up - 0.42), (0.0, sd, 0.32), (0.0, sd + 0.2, C.FOOTWAY_TOP + 0.08)], 0.1, 2)
    M._tube(steel, O, A, N, path, rd, 6, caps=(False, True))
    for zc in (3.95, 1.6):
        M._bar(steel, O, A, N, -0.06, 0.06, 0.0, sd - rd + 0.005, zc - 0.02, zc + 0.02, top=False, bottom=False)
        M._tube(steel, O, A, N, [(0.0, sd, zc - 0.03), (0.0, sd, zc + 0.03)], rd + 0.01, 6, caps=(True, False))
    zt = C.FOOTWAY_TOP
    conc = k.p("conc", _plain_uv(0.9, 0.5))
    M._bar(conc, O, A, N, -0.14, 0.14, sd + 0.1, sd + 0.62, zt - 0.01, zt + 0.03, bottom=False)
    # its seaward end (the _bar has no back: the block lies on the footway, its wall side faces the pipe)
    M._quad(conc, O, A, N, [(0.14, sd + 0.1, zt - 0.01), (-0.14, sd + 0.1, zt - 0.01), (-0.14, sd + 0.1, zt + 0.03),
                            (0.14, sd + 0.1, zt + 0.03)], (0.0, 1.0, 0.0))


def kit_grille(k):
    steel = k.p("steel")
    u0, u1, zb, ztp = 0.78, 2.42, 0.88, 2.32
    sb0, sb1 = 0.005, 0.03
    M._bar(steel, O, A, N, u0, u1, sb0, sb1, zb, zb + 0.03)
    M._bar(steel, O, A, N, u0, u1, sb0, sb1, ztp - 0.03, ztp)
    M._bar(steel, O, A, N, u0, u0 + 0.03, sb0, sb1, zb + 0.03, ztp - 0.03, top=False, bottom=False)
    M._bar(steel, O, A, N, u1 - 0.03, u1, sb0, sb1, zb + 0.03, ztp - 0.03, top=False, bottom=False)
    zm = zb + (ztp - zb) * 0.62
    M._bar(steel, O, A, N, u0 + 0.03, u1 - 0.03, sb0, sb1 - 0.006, zm - 0.012, zm + 0.012, bottom=False)
    nb = 8
    for j in range(1, nb):
        uu = u0 + (u1 - u0) * j / nb
        M._bar(steel, O, A, N, uu - 0.009, uu + 0.009, sb0 + 0.003, sb1 - 0.003, zb + 0.03, ztp - 0.03, bottom=False, top=False)
    for j in range(1, 6):
        t = math.pi * j / 6
        uc, zc = (u0 + u1) / 2, zm
        ex, ez = uc + math.cos(t) * 0.75, zc + math.sin(t) * (ztp - 0.03 - zc)
        M._tube(steel, O, A, N, [(uc, sb1 - 0.004, zc), (ex, sb1 - 0.004, ez)], 0.008, 3)


S_POLE = C.LANE_W + 0.5
R_POLE = 0.122


def _pole_plate(steel):
    zz = 2.55 + 0.08
    M._bar(steel, O, A, N, -0.07, 0.07, S_POLE - R_POLE - 0.012, S_POLE - R_POLE + 0.01, zz, zz + 0.2)


def kit_lamp_box(k):
    steel = k.p("steel")
    _pole_plate(steel)
    s0 = S_POLE
    M._bar(steel, O, A, N, -0.11, 0.11, s0 + 0.11, s0 + 0.24, 1.05, 1.5)
    M._bar(steel, O, A, N, -0.135, 0.135, s0 + 0.10, s0 + 0.255, 1.5, 1.53)
    M._tube(steel, O, A, N, [(0.0, s0 + 0.18, -0.05), (0.0, s0 + 0.18, 1.05)], 0.022, 5)


def kit_lamp_conduit(k):
    steel = k.p("steel")
    _pole_plate(steel)
    s0 = S_POLE
    M._tube(steel, O, A, N, [(0.125, s0, 0.4), (0.105, s0, 3.0), (0.075, s0, C.LAMP_H - 0.3)], 0.014, 4)


BUILDERS = {
    "bay": (kit_footway, kit_gas, kit_doorstep),
    "bay_open": (kit_footway, kit_gas),
    "gas_rise": (kit_gas_rise,),
    "downpipe": (kit_downpipe,),
    "grille": (kit_grille,),
    "lamp_box": (kit_lamp_box,),
    "lamp_conduit": (kit_lamp_conduit,),
}


def build_kits():
    out = {}
    for name in KITS:
        k = Kit()
        for fn in BUILDERS[name]:
            fn(k)
        out[name] = k.prim
    return out


# --- where they go: the same bays and choices as round 9's lane_detail / lane_lamps

def _yaw(a):
    return math.degrees(math.atan2(a[1], a[0]))


def placements():
    """[(kit, map x, y, z, yaw deg, scale x, scale z)]."""
    items = []
    for i in range(1, len(C.WALLS)):
        bays = C.wall_bays(i)
        for k, b in enumerate(bays):
            if b["mask"] < 0.999 or b["kind"] in ("plot", "grand", "stair") or b["kind"] != "dwelling":
                continue
            prev = bays[k - 1] if k else None
            nxt = bays[k + 1] if k + 1 < len(bays) else None
            o, a, n, l = M._frame(b)
            z = b["lower"]
            yaw = _yaw(a)
            sx = (l + 0.06) / (BAY_L + 0.06)
            h = M._hash(b["id"])
            flat_open = bool(C._bay_flat(i, b))
            items.append(("bay_open" if flat_open else "bay", o[0], o[1], z, yaw, sx, 1.0))
            p_dw = prev is not None and prev["kind"] == "dwelling" and prev["mask"] >= 0.999
            if not p_dw:
                p = M._P(o, a, n, -(l / 2 + 0.02) + (BAY_L / 2 + 0.02), 0.0, z)   # the kit's -half on this bay's -half
                items.append(("gas_rise", p[0], p[1], z, yaw, 1.0, 1.0))
            if h % 4 != 3:
                half = l / 2 + 0.02
                ud = half - 0.16 if h % 2 else -half + 0.16
                p = M._P(o, a, n, ud, 0.0, z)
                items.append(("downpipe", p[0], p[1], z, yaw, 1.0, (b["upper"] - z) / WALL_H))
            if not flat_open and h % 3 == 1:
                items.append(("grille", o[0], o[1], z, yaw, 1.0, 1.0))
    for lp in C.lamps():
        b = next(x for x in C.wall_bays(int(lp["wall"][1]) - 1) if x["id"] == lp["bay"])
        o, a, n, l = M._frame(b)
        h = M._hash(b["id"])
        items.append(("lamp_box" if h % 3 == 0 else "lamp_conduit", o[0], o[1], b["lower"], _yaw(a), 1.0, 1.0))
    return items


def _r(v, d=4):
    return round(float(v), d)


def kit_colliders(name):
    """The boxes a walker stands on (Unreal m in the kit's frame: x along, y = -s, z up; centre then half sizes): the
    footway's flags and, on a shut flat's bay, its doorstep. Only the bays have them; the pipes stay collision-free."""
    if name not in ("bay", "bay_open"):
        return []
    half = BAY_L / 2 + 0.03
    s0, s1 = 0.065, C.FOOTWAY_W
    out = [(0.0, -(s0 + s1) / 2, C.FOOTWAY_TOP / 2, half, (s1 - s0) / 2, C.FOOTWAY_TOP / 2)]
    if name == "bay":
        for kind, u, sill, ww, wh in C.DWELLING_OPENINGS:
            if kind == "door":
                out.append((u, -(0.42 - 0.02) / 2, 0.085, ww / 2 + 0.2, (0.42 + 0.02) / 2, 0.085))
    return out


def document():
    with open(os.path.join(HERE, "..", "unreal", "Lyudmilovsk", "Content", "City", "city_plan.json")) as f:
        face_y = json.load(f)["portal_face_y"] / 100.0        # Unreal Y = map y + the portal's face (public_spaces.py)
    kits = build_kits()
    names = list(KITS)
    meshes = []
    for name in names:
        pr = kits[name]
        meshes.append({
            "name": name, "cull": KITS[name][0], "shadow": KITS[name][1],
            "p": [_r(v * 100.0, 2) for v in pr.pos],          # cm
            "n": [_r(v, 3) for v in pr.nrm],
            "s": list(pr.skin),
            "uv": [_r(v, 3) for v in pr.uv],
            "i": list(pr.idx),
        })
        cols = kit_colliders(name)
        if cols:
            meshes[-1]["col"] = [[_r(v, 3) for v in c] for c in cols]
    items = [[names.index(kn), _r(x, 3), _r(y + face_y, 3), _r(z, 3), _r(yaw, 2), _r(sx, 4), _r(sz, 4)]
             for kn, x, y, z, yaw, sx, sz in placements()]
    return {
        "_doc": "tools/street_kit.py (do not edit): the lanes' eye-level kit for ALyudPublicSpaces. skins [r g b (linear) "
                "roughness pattern tile]; meshes: p cm (+X along the bay, -Y seaward, +Z up), n, s skin per vertex, uv UV0, "
                "i triangles (counterclockwise round the normal); items [mesh, x, y, z (Unreal m), yaw deg, scale x, scale z].",
        "skins": [[_r(c[0], 3), _r(c[1], 3), _r(c[2], 3), r, p, t] for c, r, p, t in SKINS.values()],
        "meshes": meshes,
        "items": items,
    }


def dumps(doc):
    return json.dumps(doc, separators=(",", ":"), ensure_ascii=False) + "\n"


def write_obj(dirname):
    os.makedirs(dirname, exist_ok=True)
    for name, pr in build_kits().items():
        with open(os.path.join(dirname, "SK_%s.obj" % name), "w") as f:
            nv = len(pr.pos) // 3
            for v in range(nv):
                f.write("v %.4f %.4f %.4f\n" % tuple(pr.pos[3 * v:3 * v + 3]))
            for v in range(nv):
                f.write("vt %.4f %.4f\n" % tuple(pr.uv[2 * v:2 * v + 2]))
            for v in range(nv):
                f.write("vn %.4f %.4f %.4f\n" % tuple(pr.nrm[3 * v:3 * v + 3]))
            cur = None
            for t in range(0, len(pr.idx), 3):
                sk = list(SKINS)[pr.skin[pr.idx[t]]]
                if sk != cur:
                    f.write("usemtl %s\n" % sk)
                    cur = sk
                a, b, c = (pr.idx[t + j] + 1 for j in range(3))
                f.write("f %d/%d/%d %d/%d/%d %d/%d/%d\n" % (a, a, a, b, b, b, c, c, c))


def stats(doc):
    out = []
    for m in doc["meshes"]:
        cnt = sum(1 for it in doc["items"] if doc["meshes"][it[0]] is m)
        out.append((m["name"], len(m["i"]) // 3, len(m["p"]) // 3, cnt))
    return out


if __name__ == "__main__":
    if len(sys.argv) > 2 and sys.argv[1] == "--obj":
        write_obj(sys.argv[2])
        sys.exit(0)
    doc = document()
    text = dumps(doc)
    if "--check" in sys.argv:
        with open(OUT, encoding="utf-8") as f:
            ok = f.read() == text
        print("street_kit.json %s" % ("ok" if ok else "OUT OF DATE: run python3 tools/street_kit.py"))
        sys.exit(0 if ok else 1)
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(text)
    for name, tris, verts, cnt in stats(doc):
        print("  %-13s %5d tris %5d verts x %4d" % (name, tris, verts, cnt))
    print("%s: %d kits, %d instances, %d bytes" % (OUT, len(doc["meshes"]), len(doc["items"]), len(text)))
