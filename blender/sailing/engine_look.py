"""Preview ports of the engine's sail and hull shading (unreal/scripts/make_sailing_materials.py), for the review
renders only (shots.py `afloat`): what the engine draws is not what the plain preview materials draw.

  sail(obj, camber, luff, t, normals)   moves a placed sail's vertices as M_Sail_Cloth's SAIL_WPO does (the belly, the
                                        luffing wave, the leech's tremble; along the part's local +Y) and sets its
                                        normals: normals=False = the undisplaced plane's (what the engine drew before
                                        2026-12-23: WPO without a normal), True = SAIL_NORMAL's sums
  hull_wet(obj, t)                      adds HULL_WET (the wet band, the scum line, green-dark under the water) to a
                                        placed hull's SL_Hull material, as math nodes (no OSL in pip bpy)
The sums are copied from the HLSL; tools/sailing/look_check.py checks the HLSL itself.
"""
import math

from mathutils import Vector


def _sail_f(s, h, chord_cm, camber, luff, t):
    shape = 4.0 * s * (1.0 - s) * (1.0 - 0.35 * s)
    hfac = min(max(h * 6.0, 0.0), 1.0) * (1.0 - 0.35 * h)
    depth = camber * 0.10 * chord_cm * shape * hfac
    w = math.sin(t * 9.0 - s * 7.0 + h * 3.0) + 0.5 * math.sin(t * 15.3 - s * 11.0 + h * 5.0)
    flut = luff * chord_cm * 0.035 * w * math.sqrt(s)
    trem = abs(camber) * chord_cm * 0.004 * s ** 4 * math.sin(t * 21.0 - s * 30.0 + h * 13.0)
    return depth + flut + trem


def _sail_slope(s, h, camber, luff, t):
    hfac = min(max(h * 6.0, 0.0), 1.0) * (1.0 - 0.35 * h)
    dshape = 4.0 * (1.0 - 2.7 * s + 1.05 * s * s)
    a1 = t * 9.0 - s * 7.0 + h * 3.0
    a2 = t * 15.3 - s * 11.0 + h * 5.0
    w = math.sin(a1) + 0.5 * math.sin(a2)
    dw = -7.0 * math.cos(a1) - 5.5 * math.cos(a2)
    sq = math.sqrt(max(s, 0.02))
    a3 = t * 21.0 - s * 30.0 + h * 13.0
    return (camber * 0.10 * hfac * dshape + luff * 0.035 * (dw * sq + 0.5 * w / sq)
            + abs(camber) * 0.004 * (4.0 * s ** 3 * math.sin(a3) - 30.0 * s ** 4 * math.cos(a3)))


def sail(o, camber, luff, t, normals):
    me = o.data
    uv1 = me.uv_layers.get("UV1")
    uv2 = me.uv_layers.get("UV2")
    if uv1 is None or uv2 is None:
        return
    flat = [Vector(n.vector) for n in me.corner_normals]
    col = me.color_attributes.get("Col")
    edge = [False] * len(me.loops)
    if col is not None and col.domain == "CORNER":
        edge = [abs(c.color[2] - 0.5) < 0.25 for c in col.data]
    per_v = {}
    for li, lp in enumerate(me.loops):
        per_v.setdefault(lp.vertex_index, (uv1.data[li].uv[0], uv1.data[li].uv[1], uv2.data[li].uv[0]))
    for vi, (s, h, ch) in per_v.items():
        s, h = min(max(s, 0.0), 1.0), min(max(h, 0.0), 1.0)
        me.vertices[vi].co.y += _sail_f(s, h, max(ch, 0.05) * 100.0, camber, luff, t) / 100.0
    out = []
    for li, lp in enumerate(me.loops):
        vn = flat[li]
        if not normals or edge[li] or abs(vn.y) < 0.3:
            out.append(tuple(vn))
            continue
        s, h = min(max(uv1.data[li].uv[0], 0.0), 1.0), min(max(uv1.data[li].uv[1], 0.0), 1.0)
        n = Vector((_sail_slope(s, h, camber, luff, t), 1.0, 0.0)).normalized()
        out.append(tuple(n if vn.y > 0 else -n))
    me.update()
    me.normals_split_custom_set(out)


class _G:
    """A few math nodes at a time: n.m('ADD', a, b) with sockets or numbers."""

    def __init__(self, nt):
        self.nt = nt

    def m(self, op, a, b=0.0, c=None):
        n = self.nt.nodes.new("ShaderNodeMath")
        n.operation = op
        for i, v in enumerate((a, b) if c is None else (a, b, c)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                self.nt.links.new(v, n.inputs[i])
        return n.outputs[0]

    def smooth(self, lo, hi, x):
        n = self.nt.nodes.new("ShaderNodeMapRange")
        n.interpolation_type = "SMOOTHSTEP"
        n.clamp = True
        for i, v in ((0, x), (1, lo), (2, hi)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                self.nt.links.new(v, n.inputs[i])
        n.inputs[3].default_value = 0.0
        n.inputs[4].default_value = 1.0
        return n.outputs[0]

    def mixc(self, fac, a, b):
        n = self.nt.nodes.new("ShaderNodeMix")
        n.data_type = "RGBA"
        for i, v in ((0, fac), (6, a), (7, b)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            elif isinstance(v, tuple):
                n.inputs[i].default_value = v + (1.0,) if len(v) == 3 else v
            else:
                self.nt.links.new(v, n.inputs[i])
        return n.outputs[2]


def _hull_wet_nodes(mat, t):
    nt = mat.node_tree
    bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    g = _G(nt)
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    obj = nt.nodes.new("ShaderNodeObjectInfo")
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sp = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(geo.outputs["Position"], sp.inputs[0])
    so = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(obj.outputs["Location"], so.inputs[0])
    sl = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Object"], sl.inputs[0])
    vc = nt.nodes.new("ShaderNodeVertexColor")
    vc.layer_name = "Col"
    sv = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(vc.outputs[0], sv.inputs[0])
    zr = g.m("MULTIPLY", g.m("SUBTRACT", sp.outputs[2], so.outputs[2]), 100.0)
    lx = g.m("MULTIPLY", sl.outputs[0], 100.0)
    lap = g.m("ADD", 3.0, g.m("MULTIPLY", 2.0, g.m("SINE", g.m("ADD", g.m("MULTIPLY", lx, 0.07), t * 2.1))))
    lap = g.m("ADD", lap, g.m("MULTIPLY", 1.2, g.m("SINE", g.m("SUBTRACT", g.m("MULTIPLY", lx, 0.19), t * 3.3))))
    lap = g.m("ADD", lap, g.m("MULTIPLY", 0.6, g.m("SINE", g.m("ADD", g.m("MULTIPLY", lx, 0.41), t * 5.0))))
    wet = g.m("SUBTRACT", 1.0, g.smooth(lap, g.m("ADD", lap, 2.5), zr))
    dry = g.smooth(g.m("ADD", lap, 2.5), g.m("ADD", lap, 9.0), zr)
    under = g.m("SUBTRACT", 1.0, g.smooth(-6.0, 0.0, zr))
    zs = g.m("DIVIDE", g.m("SUBTRACT", zr, 0.6), 0.9)
    scum = g.m("MULTIPLY", g.m("EXPONENT", g.m("MULTIPLY", g.m("MULTIPLY", zs, zs), -1.0)), 0.35)
    afloat = g.m("MINIMUM", g.m("MAXIMUM", g.m("SUBTRACT", g.m("MULTIPLY", sv.outputs[0], 2.0), 1.0), 0.0), 1.0)
    f = g.mixc(wet, (1.0, 1.0, 1.0), (0.86, 0.86, 0.85))
    f = g.mixc(under, f, (0.38, 0.50, 0.48))
    sc = g.mixc(scum, (1.0, 1.0, 1.0), (0.55, 0.58, 0.70))      # 1 - scum * (0.45, 0.42, 0.30)
    vm = nt.nodes.new("ShaderNodeVectorMath")
    vm.operation = "MULTIPLY"
    nt.links.new(f, vm.inputs[0])
    nt.links.new(sc, vm.inputs[1])
    f = g.mixc(afloat, (1.0, 1.0, 1.0), vm.outputs[0])
    base = bsdf.inputs["Base Color"]
    vm2 = nt.nodes.new("ShaderNodeVectorMath")
    vm2.operation = "MULTIPLY"
    if base.is_linked:
        nt.links.new(base.links[0].from_socket, vm2.inputs[0])
    else:
        vm2.inputs[0].default_value = base.default_value[:3]
    nt.links.new(f, vm2.inputs[1])
    nt.links.new(vm2.outputs[0], base)
    r = g.m("MULTIPLY", g.m("ADD", 1.0, g.m("MULTIPLY", -0.75, g.m("MULTIPLY", wet, g.m("SUBTRACT", 1.0, g.m("MULTIPLY", under, 0.5))))),
            g.m("SUBTRACT", 1.0, g.m("MULTIPLY", 0.15, g.m("SUBTRACT", 1.0, dry))))
    r = g.m("ADD", 1.0, g.m("MULTIPLY", afloat, g.m("SUBTRACT", r, 1.0)))
    nt.links.new(g.m("MULTIPLY", r, bsdf.inputs["Roughness"].default_value), bsdf.inputs["Roughness"])


def hull_wet(o, t=0.4):
    for i, m in enumerate(o.data.materials):
        if m is None or m.name.split(".")[0] not in ("SL_Hull", "SL_HullDeck"):
            continue
        nm = m.copy()
        nm.name = m.name + ".wet"
        o.data.materials[i] = nm
        _hull_wet_nodes(nm, t)
