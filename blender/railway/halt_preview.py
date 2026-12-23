"""A look at a railway halt without the engine (docs/railway.md "The halts"): the kit's shelter and nameboard from
rail_kit.py, the deck on its piles, the railing and the lamps rebuilt here as ALyudRailTrack::BuildHalt builds them
(the same measures; flat track), the beach halt's water and sand round them. Cycles on the CPU.

  python3 blender/railway/halt_preview.py OUT_DIR [--old | --plain] [shot ...]
      (pip bpy; --old: the deck as it was before 2026-12-22; --plain: no weathering, as the game was before 2026-12-23)

The weathering (2026-12-23) is ported here: the game's paints (RailMaterials.cpp) on the deck, BuildHalt's VertexPaint
rules (paint_deck, keep the two in step) and rail_kit.py's shelter / nameboard colours, read by a node port of
M_RL_Weather (unreal/scripts/railway_weather_hlsl.py: Blender's noise and Voronoi stand in for its hashes, so the
pattern differs, the amounts and the places match). The sea at a mid tide: the wet line 20 cm over the water.

Blender frame: X along the line (the halt's middle s = 0), the platform on +Y (as the beach halt, side -1, seen in
Unreal's mirrored Y), Z up from the rail head.
"""
import math
import os
import sys

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rail_kit as rk  # noqa: E402

EDGE, WD, UP = 1.55, 3.2, 1.10
P0, P1 = -39.0, 7.0          # the beach halt's platform (railway.json: 143..189, the halt at 182)
SEA, BED = -0.47, -1.1

# the game's paints (RailMaterials.cpp Palette, linear) and their weathering (HaltWeatherOf: rust, bare, opt)
GAME = {
    "G_pile": ((0.12, 0.10, 0.08), 0.8, 0.0, (0.05, 0.03, 0.02), (0.20, 0.18, 0.15), (1, 0, 3.0)),
    "G_wood": ((0.28, 0.17, 0.09), 0.85, 0.0, (0.06, 0.035, 0.02), (0.30, 0.28, 0.25), (0, 0, 3.0)),
    "G_white": ((0.85, 0.85, 0.82), 0.6, 0.0, (0.30, 0.15, 0.06), (0.06, 0.045, 0.035), (0, 0, 3.5)),
    "G_green": ((0.02, 0.08, 0.04), 0.5, 0.0, (0.20, 0.085, 0.04), (0.02, 0.018, 0.016), (0, 0, 1.2)),
    "G_black": ((0.015, 0.015, 0.015), 0.7, 0.0, (0.24, 0.10, 0.04), (0.20, 0.09, 0.04), (0, 0, 0.8)),
    "tx_planks": ((1, 1, 1), 0.9, 0.0, (0.16, 0.08, 0.045), (0.30, 0.28, 0.25), (0, 1, 3.0)),
}
KIT_WX = {
    "RL_wood": ((0.06, 0.035, 0.02), (0.30, 0.28, 0.25), 3.0), "RL_wood_dark": ((0.04, 0.03, 0.02), (0.14, 0.12, 0.10), 3.0),
    "RL_tin": ((0.14, 0.05, 0.025), (0.24, 0.24, 0.25), 1.2), "RL_white": ((0.32, 0.15, 0.06), (0.05, 0.045, 0.04), 1.5),
    "RL_black": ((0.24, 0.10, 0.04), (0.20, 0.09, 0.04), 0.8),
}


def _to_srgb(c):
    return c * 12.92 if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055


for _k, _v in GAME.items():
    if _k not in rk.PALETTE:
        rk.PALETTE[_k] = (tuple(_to_srgb(c) for c in _v[0]), _v[1], _v[2], 0.0)


def paint_deck(mat, p, n):
    """ALyudRailTrack::BuildHalt's VertexPaint (keep in step): (R grime, G 1 - rust, B 1 - wear, A 1 - deposits)."""
    sv, out, hz = p.x, (p.y - EDGE) * 100.0, (p.z - UP) * 100.0
    on = P0 - 0.06 < sv < P1 + 0.06
    up = n.z > 0.5
    r = g = b = a = 1.0
    if mat == "tx_planks":
        r = 0.72 if abs(n.z) < 0.5 else (0.84 if on and (sv - P0 < 0.7 or P1 - sv < 0.7) else 1.0)
    elif mat == "G_white":
        r, b = (0.8, 0.78) if hz > 200 else (0.92, 0.66)
    elif mat == "G_green":
        b, g, a = 0.62, (0.55 if hz < 296 else 0.85), (0.5 if n.z > 0.3 else 1.0)
    elif mat == "G_black":
        g, b, a = 0.45, 0.8, (0.75 if up else 1.0)
    elif mat == "G_wood":
        if not on:
            a, b, g = (0.7 if up else 1.0), (0.75 if up else 1.0), 0.85
        elif hz < 15:
            r, g = 0.6, 0.62
        elif hz > 290:
            g, a = 0.5, (0.4 if up else 1.0)
        elif 98 < hz < 120:
            a, b, g = (0.35 if up else 0.6), (0.62 if up else 0.85), 0.6
        elif 48 < hz < 68:
            g = 0.75
    elif mat == "G_pile":
        if hz > 320:
            a, g = (0.3 if up else 1.0), 0.6
        elif hz > 0:
            r = 0.6 if hz < 5 else 0.85
        elif hz > -34:
            face = out < 6 or out > 314 or not on or sv - P0 < 0.1 or P1 - sv < 0.1
            b = 0.68 if face and hz > -8 else 1.0
            g = 0.6 if face and hz > -8 else 0.9
            r = 0.92 if face else 0.7
        elif hz > -75:
            r, g = 0.72, 0.45
        else:
            r = 0.86
    return r, g, b, a


def set_wx(o, rule=None):
    """The weathering channels as the shader reads them (FLOAT_COLOR "Wx"): from a rule (the deck), or decoded from the
    kit's colour attribute (rail_kit.py stores them for the glTF: linear, the game's bytes are sRGB)."""
    me = o.data
    wx = me.color_attributes.new("Wx", "FLOAT_COLOR", "CORNER")
    names = [m.name for m in me.materials]
    src = me.color_attributes.get("Col")
    for poly in me.polygons:
        for li in poly.loop_indices:
            if rule:
                c = rule(names[poly.material_index], me.vertices[me.loops[li].vertex_index].co, poly.normal)
            elif src is not None:
                q = src.data[li].color
                c = (_to_srgb(q[0]), _to_srgb(q[1]), _to_srgb(q[2]), q[3])
            else:
                c = (1, 1, 1, 1)
            wx.data[li].color = c


class N:
    """A few node helpers for the port."""

    def __init__(self, nt):
        self.nt = nt

    def node(self, kind, **ins):
        n = self.nt.nodes.new(kind)
        for k, v in ins.items():
            self.set(n, k, v)
        return n

    def set(self, n, k, v):
        sock = n.inputs[k] if not isinstance(k, int) else n.inputs[k]
        if hasattr(v, "bl_idname") or isinstance(v, bpy.types.NodeSocket):
            self.nt.links.new(v if isinstance(v, bpy.types.NodeSocket) else v.outputs[0], sock)
        else:
            sock.default_value = v

    def m(self, op, a, b=0.0, clamp=False):
        n = self.nt.nodes.new("ShaderNodeMath")
        n.operation = op
        n.use_clamp = clamp
        self.set(n, 0, a)
        self.set(n, 1, b)
        return n.outputs[0]

    def ss(self, x, lo, hi):
        n = self.nt.nodes.new("ShaderNodeMapRange")
        n.interpolation_type = "SMOOTHSTEP"
        self.set(n, "Value", x)
        n.inputs["From Min"].default_value = lo
        n.inputs["From Max"].default_value = hi
        return n.outputs[0]

    def ssv(self, x, lo, hi):
        """smoothstep with socket edges"""
        t = self.m("DIVIDE", self.m("SUBTRACT", x, lo), self.m("SUBTRACT", hi, lo))
        t = self.m("MINIMUM", self.m("MAXIMUM", t, 0.0), 1.0)
        return self.m("MULTIPLY", self.m("MULTIPLY", t, t), self.m("SUBTRACT", 3.0, self.m("MULTIPLY", t, 2.0)))

    def vec(self, x, y, z=0.0):
        n = self.nt.nodes.new("ShaderNodeCombineXYZ")
        self.set(n, 0, x)
        self.set(n, 1, y)
        self.set(n, 2, z)
        return n.outputs[0]

    def noise(self, v):
        """value-noise-like 0..1 (Blender's noise is narrower round 0.5: widened)"""
        n = self.nt.nodes.new("ShaderNodeTexNoise")
        n.noise_dimensions = "3D"
        n.inputs["Scale"].default_value = 1.0
        n.inputs["Detail"].default_value = 0.0
        self.set(n, "Vector", v)
        return self.m("ADD", self.m("MULTIPLY", self.m("SUBTRACT", n.outputs["Fac"], 0.5), 1.7), 0.5, clamp=True)

    def mixc(self, a, b, f):
        n = self.nt.nodes.new("ShaderNodeMix")
        n.data_type = "RGBA"
        n.clamp_factor = True
        self.set(n, "Factor", f)
        self.set(n, 6, a)
        self.set(n, 7, b)
        return n.outputs[2]

    def mixf(self, a, b, f):
        return self.m("ADD", a, self.m("MULTIPLY", self.m("SUBTRACT", b, a), f))

    def mulc(self, a, f):
        n = self.nt.nodes.new("ShaderNodeMix")
        n.data_type = "RGBA"
        n.blend_type = "MULTIPLY"
        n.inputs["Factor"].default_value = 1.0
        self.set(n, 6, a)
        self.set(n, 7, f)
        return n.outputs[2]

    def grey(self, f):
        n = self.nt.nodes.new("ShaderNodeCombineColor")
        for i in range(3):
            self.set(n, i, f)
        return n.outputs[0]


def weather_material(m, rust, bare, opt, deck=(0.0, EDGE * 100, WD * 100), tide=(SEA * 100, SEA * 100 + 20)):
    """M_RL_Weather's node port on a preview material (its base colour and roughness go through it)."""
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    h = N(nt)
    base = bsdf.inputs["Base Color"].links[0].from_socket if bsdf.inputs["Base Color"].links else None
    if base is None:
        base = h.node("ShaderNodeRGB").outputs[0]
        base.node.outputs[0].default_value = bsdf.inputs["Base Color"].default_value
    rough0 = bsdf.inputs["Roughness"].default_value
    vc = h.node("ShaderNodeVertexColor")
    vc.layer_name = "Wx"
    sep = h.node("ShaderNodeSeparateColor")
    h.set(sep, "Color", vc.outputs["Color"])
    R, G, B, A = sep.outputs[0], sep.outputs[1], sep.outputs[2], vc.outputs["Alpha"]
    geo = h.node("ShaderNodeNewGeometry")
    wp = h.node("ShaderNodeVectorMath", Vector=geo.outputs["Position"])
    wp.operation = "SCALE"
    wp.inputs["Scale"].default_value = 100.0
    ps = h.node("ShaderNodeSeparateXYZ", Vector=wp.outputs[0])
    px, py, pz = ps.outputs
    ns = h.node("ShaderNodeSeparateXYZ", Vector=geo.outputs["True Normal"])
    nx, ny, nz = ns.outputs
    up = h.m("MINIMUM", h.m("MAXIMUM", h.m("MULTIPLY", h.m("SUBTRACT", nz, 0.55), 3.0), 0.0), 1.0)
    side_x = h.m("GREATER_THAN", h.m("ABSOLUTE", nx), h.m("ABSOLUTE", ny))
    u = h.mixf(px, py, side_x)
    top = h.m("GREATER_THAN", h.m("ABSOLUTE", nz), 0.7)
    pwx, pwy = h.mixf(u, px, top), h.mixf(pz, py, top)
    col = h.mulc(base, h.grey(R))
    rough = h.m("ADD", rough0, 0.0)
    # rust streaks
    rustamt = h.m("SUBTRACT", 1.0, G)
    st = h.mixf(h.noise(h.vec(h.m("MULTIPLY", u, 0.2), h.m("MULTIPLY", pz, 0.01))),
                h.noise(h.vec(h.m("MULTIPLY", u, 0.65), h.m("MULTIPLY", pz, 0.03), 5.0)), 0.3)
    patch = h.ss(h.noise(h.vec(h.m("MULTIPLY", u, 0.025), 7.0, 2.0)), 0.3, 0.7)
    streak = h.m("MULTIPLY", h.m("MULTIPLY", rustamt, h.m("ADD", 0.2, h.m("MULTIPLY", h.m("MULTIPLY", h.ss(st, 0.45, 0.8), patch), 1.1))),
                 h.m("SUBTRACT", 1.0, h.m("MULTIPLY", up, 0.6)), clamp=True)
    col = h.mixc(col, (*rust, 1), h.m("MULTIPLY", streak, 0.85))
    rough = h.mixf(rough, 0.9, h.m("MULTIPLY", streak, 0.6))
    # chips
    wear = h.m("SUBTRACT", 1.0, B)
    cs = max(opt[2], 0.3)
    cn = h.mixf(h.noise(h.vec(h.m("DIVIDE", pwx, cs), h.m("DIVIDE", pwy, cs))),
                h.noise(h.vec(h.m("ADD", h.m("DIVIDE", pwx, cs * 0.37), 17.0), h.m("ADD", h.m("DIVIDE", pwy, cs * 0.37), 17.0), 9.0)), 0.4)
    chip = h.m("MULTIPLY", h.ssv(cn, h.m("SUBTRACT", 1.03, wear), h.m("SUBTRACT", 1.08, wear)), h.m("GREATER_THAN", wear, 0.01))
    halo = h.m("MULTIPLY", h.ssv(cn, h.m("SUBTRACT", 0.98, wear), h.m("SUBTRACT", 1.03, wear)), h.m("GREATER_THAN", wear, 0.01))
    col = h.mixc(col, (*rust, 1), h.m("MULTIPLY", halo, 0.45))
    col = h.mixc(col, (*bare, 1), chip)
    rough = h.mixf(rough, 0.88, chip)
    # droppings
    dep = h.m("MULTIPLY", h.m("SUBTRACT", 1.0, A), up)
    vor = h.node("ShaderNodeTexVoronoi", Vector=h.vec(h.m("DIVIDE", px, 7.0), h.m("DIVIDE", py, 7.0), 0.0))
    vor.inputs["Scale"].default_value = 1.0
    vor.inputs["Randomness"].default_value = 0.5
    vrs = h.node("ShaderNodeSeparateColor", Color=vor.outputs["Color"])
    rr = h.m("ADD", 0.15, h.m("MULTIPLY", vrs.outputs[1], 0.27))
    spot = h.m("MULTIPLY", h.m("SUBTRACT", 1.0, h.ssv(vor.outputs["Distance"], h.m("MULTIPLY", rr, 0.6), rr)),
               h.m("GREATER_THAN", vrs.outputs[0], h.m("SUBTRACT", 1.0, h.m("MULTIPLY", dep, 0.85))))
    haze = h.m("MULTIPLY", h.m("MULTIPLY", dep, 0.22), h.noise(h.vec(h.m("MULTIPLY", px, 0.08), h.m("MULTIPLY", py, 0.08))))
    drip = h.m("MULTIPLY", h.m("MULTIPLY", h.m("MULTIPLY", h.m("SUBTRACT", 1.0, A), h.m("SUBTRACT", 1.0, up)), h.m("SUBTRACT", 1.0, h.m("ABSOLUTE", nz))),
               h.m("MULTIPLY", h.m("MULTIPLY", h.ss(h.noise(h.vec(h.m("MULTIPLY", u, 0.3), h.m("MULTIPLY", pz, 0.02), 11.0)), 0.7, 0.85),
                                   h.ss(h.noise(h.vec(h.m("MULTIPLY", u, 0.04), 3.0, 4.0)), 0.55, 0.75)), 0.75))
    col = h.mixc(col, (0.80, 0.79, 0.74, 1), h.m("ADD", h.m("ADD", spot, haze), drip, clamp=True))
    rough = h.mixf(rough, 0.7, spot)
    if opt[1] > 0.5:
        d = h.m("SUBTRACT", h.m("ABSOLUTE", h.m("SUBTRACT", py, deck[0])), deck[1])
        lane = h.m("MULTIPLY", h.ss(d, 30, 60), h.m("SUBTRACT", 1.0, h.ss(d, 120, 175)))
        pn = h.mixf(h.noise(h.vec(h.m("DIVIDE", px, 160.0), h.m("DIVIDE", d, 70.0))),
                    h.noise(h.vec(h.m("DIVIDE", px, 37.0), h.m("DIVIDE", d, 23.0), 3.0)), 0.3)
        worn = h.m("MULTIPLY", lane, h.ss(pn, 0.32, 0.72))
        bw = h.node("ShaderNodeRGBToBW", Color=col).outputs[0]
        pale = h.mixc(col, h.grey(h.m("ADD", h.m("MULTIPLY", bw, 1.5), 0.035)), 0.8)
        col = h.mixc(col, pale, h.m("MULTIPLY", worn, 0.85))
        rough = h.mixf(rough, 0.95, h.m("MULTIPLY", worn, 0.5))
        back = h.ss(d, deck[2] - 75.0, deck[2] - 10.0)
        bn = h.noise(h.vec(h.m("DIVIDE", px, 25.0), h.m("DIVIDE", d, 12.0)))
        col = h.mulc(col, h.grey(h.mixf(1.0, h.m("ADD", 0.45, h.m("MULTIPLY", bn, 0.2)), back)))
        edge = h.m("SUBTRACT", 1.0, h.ss(d, 6.0, 28.0))
        col = h.mulc(col, h.grey(h.mixf(1.0, 0.82, h.m("MULTIPLY", edge, h.noise(h.vec(h.m("DIVIDE", px, 11.0), 3.0))))))
    if opt[0] > 0.5:
        water, wetl = tide
        topz = max(wetl, water) + 22.0
        lap = h.m("ADD", h.m("MULTIPLY", h.noise(h.vec(h.m("ADD", h.m("MULTIPLY", px, 0.02), h.m("MULTIPLY", py, 0.03)), 1.0)), 5.0),
                  h.m("MULTIPLY", h.m("SINE", h.m("ADD", h.m("MULTIPLY", px, 0.05), h.m("MULTIPLY", py, 0.07))), 3.0))
        tl = h.m("ADD", lap, topz)
        wet = h.m("SUBTRACT", 1.0, h.ssv(pz, h.m("SUBTRACT", tl, 6.0), h.m("ADD", tl, 4.0)))
        zs = h.m("DIVIDE", h.m("SUBTRACT", pz, h.m("ADD", tl, 10.0)), 7.0)
        salt = h.m("MULTIPLY", h.m("MULTIPLY", h.m("EXPONENT", h.m("MULTIPLY", h.m("MULTIPLY", zs, zs), -1.0)), 0.45),
                   h.noise(h.vec(h.m("MULTIPLY", u, 0.2), h.m("MULTIPLY", pz, 0.05))))
        col = h.mixc(col, (0.62, 0.61, 0.56, 1), salt)
        col = h.mulc(col, h.grey(h.mixf(1.0, 0.55, wet)))
        rough = h.mixf(rough, 0.28, h.m("MULTIPLY", wet, h.m("SUBTRACT", 1.0, h.ss(pz, water + 15.0, topz))))
        wn = h.mixf(h.noise(h.vec(h.m("MULTIPLY", u, 0.12), h.m("MULTIPLY", pz, 0.08))),
                    h.noise(h.vec(h.m("MULTIPLY", u, 0.4), h.m("MULTIPLY", pz, 0.25), 7.0)), 0.4)
        weed = h.m("MULTIPLY", h.m("SUBTRACT", 1.0, h.ssv(pz, h.m("ADD", lap, topz - 25.0), h.m("ADD", lap, topz - 5.0))), h.ss(wn, 0.3, 0.6))
        col = h.mixc(col, (0.035, 0.075, 0.025, 1), h.m("MULTIPLY", weed, 0.85))
        rough = h.mixf(rough, 0.35, weed)
        under = h.m("SUBTRACT", 1.0, h.ss(pz, water - 25.0, water - 5.0))
        col = h.mixc(col, (0.05, 0.05, 0.045, 1), h.m("MULTIPLY", under, 0.7))
    nt.links.new(col, bsdf.inputs["Base Color"])
    nt.links.new(h.m("MINIMUM", h.m("MAXIMUM", rough, 0.0), 1.0), bsdf.inputs["Roughness"])


def weather_all(objs):
    done = set()
    for o in objs:
        for m in o.data.materials:
            if m is None or m.name in done:
                continue
            done.add(m.name)
            if m.name in GAME:
                g = GAME[m.name]
                weather_material(m, g[3], g[4], g[5])
            elif m.name in KIT_WX:
                k = KIT_WX[m.name]
                weather_material(m, k[0], k[1], (0, 0, k[2]))


def deck_old(b):
    s = P0
    while s < P1 - 0.01:
        e = min(s + 1.0, P1)
        b.box("RL_wood", ((s + e) / 2, EDGE + WD / 2, UP - 0.06), (e - s - 0.02, WD, 0.12))
        b.box("RL_white", ((s + e) / 2, EDGE + 0.12, UP + 0.005), (e - s, 0.12, 0.012))
        s = e
    x = P0 + 0.5
    while x <= P1:
        for yo in (EDGE + 0.3, EDGE + WD - 0.3):
            b.cyl("RL_wood_dark", (x, yo, UP - 0.12), (x, yo, BED - 0.5), 0.12, n=8, caps=False)
        b.cyl("RL_wood", (x, EDGE + WD - 0.08, UP), (x, EDGE + WD - 0.08, UP + 1.0), 0.03, n=6)
        x += 3.0
    for hr in (0.55, 1.0):
        b.cyl("RL_wood", (P0 + 0.5, EDGE + WD - 0.08, UP + hr), (P1, EDGE + WD - 0.08, UP + hr), 0.03, n=6, caps=False)
    for ls in (P0 + 3.0, P1 - 3.0):
        y = EDGE + WD - 0.25
        b.cyl("RL_wood", (ls, y, UP), (ls, y, UP + 3.3), 0.06, n=8)
        b.cyl("RL_black", (ls, y, UP + 3.2), (ls, y - 0.6, UP + 3.2), 0.025, n=6, caps=False)
        b.sphere("RL_lamp", (ls, y - 0.6, UP + 2.9 + 0.15), 0.13, n=12, m=6)


def deck_new(b):
    """The halt as BuildHalt builds it now (keep the two in step), in the game's paints."""
    s = P0
    while s < P1 - 0.01:
        e = min(s + 1.0, P1)
        b.box("tx_planks", ((s + e) / 2, EDGE + WD / 2, UP - 0.06), (e - s - 0.02, WD, 0.12))
        b.box("G_white", ((s + e) / 2, EDGE + 0.12, UP + 0.005), (e - s, 0.12, 0.012))
        s = e
    ln, mid = P1 - P0, (P0 + P1) / 2
    # fascia boards along both long edges, the deck's ends boxed in
    b.box("G_pile", (mid, EDGE - 0.02, UP - 0.16), (ln, 0.04, 0.28))
    b.box("G_pile", (mid, EDGE + WD + 0.02, UP - 0.16), (ln, 0.04, 0.28))
    for x in (P0 - 0.02, P1 + 0.02):
        b.box("G_pile", (x, EDGE + WD / 2, UP - 0.16), (0.04, WD + 0.08, 0.28))
    # stringers under the boards over the pile rows, headstocks across on every pile pair, the piles braced
    for yo in (EDGE + 0.3, EDGE + WD - 0.3):
        b.box("G_pile", (mid, yo, UP - 0.22), (ln, 0.16, 0.20))
    x = P0 + 0.5
    while x <= P1:
        b.box("G_pile", (x, EDGE + WD / 2, UP - 0.42), (0.22, WD - 0.1, 0.20))
        for yo in (EDGE + 0.3, EDGE + WD - 0.3):
            # in two lengths as BuildHalt: the top 1.2 m carries the bolts' rust
            b.cyl("G_pile", (x, yo, UP - 0.52), (x, yo, UP - 1.72), 0.12, n=8, caps=False)
            b.cyl("G_pile", (x, yo, UP - 1.72), (x, yo, BED - 0.5), 0.12, n=8, caps=False)
            b.cyl("G_pile", (x, yo, UP - 0.52), (x, yo, UP - 0.62), 0.14, n=8, caps=False)
        top, bot = UP - 0.6, max(SEA - 0.2, BED)
        if top - bot > 0.6:
            for a, c in (((EDGE + 0.3, top), (EDGE + WD - 0.3, bot)), ((EDGE + 0.3, bot), (EDGE + WD - 0.3, top))):
                b.cyl("G_pile", (x + 0.15, a[0], a[1]), (x + 0.15, c[0], c[1]), 0.05, n=6, caps=False)
        x += 3.0
    # the railing: square posts every 1.5 m, a flat handrail, a mid rail, a kick board
    yr = EDGE + WD - 0.06
    x = P0 + 0.05
    while x <= P1 - 0.04:
        b.box("G_wood", (x, yr, UP + 0.53), (0.09, 0.09, 1.06))
        x += 1.5
    b.box("G_wood", (mid, yr, UP + 1.08), (ln + 0.1, 0.13, 0.045))
    b.box("G_wood", (mid, yr - 0.05, UP + 0.58), (ln, 0.035, 0.09))
    b.box("G_pile", (mid, yr - 0.05, UP + 0.09), (ln, 0.03, 0.16))
    # lamps: a square post, a bent bracket over the track, an enamel shade over a bare globe
    for ls in (P0 + 3.0, min(P1 - 1.0, max(P1 - 3.0, 5.8))):
        y = EDGE + WD - 0.25
        b.box("G_wood", (ls, y, UP + 1.65), (0.13, 0.13, 3.3))
        b.box("G_pile", (ls, y, UP + 3.33), (0.17, 0.17, 0.06))
        b.cyl("G_black", (ls, y - 0.07, UP + 3.15), (ls, y - 0.5, UP + 3.15), 0.022, n=6, caps=False)
        b.cyl("G_black", (ls, y - 0.5, UP + 3.15), (ls, y - 0.62, UP + 3.05), 0.022, n=6, caps=False)
        b.cyl("G_black", (ls, y - 0.07, UP + 2.8), (ls, y - 0.4, UP + 3.15), 0.016, n=6, caps=False)
        c = Vector((ls, y - 0.62, UP + 3.05))
        b.cyl("G_green", c, c - Vector((0, 0, 0.12)), 0.05, n=12, r2=0.24, caps=False)
        b.cyl("G_white", c - Vector((0, 0, 0.12)), c - Vector((0, 0, 0.005)), 0.235, n=12, r2=0.045, caps=False)
        b.sphere("RL_lamp", c - Vector((0, 0, 0.17)), 0.07, n=12, m=6)


def ticket_box(old):
    """LyudTrainPassenger.cpp BuildTicketBox (CityKit, front +X, metres), mirrored for a look (CityKit's Y is Unreal's)."""
    b = rk.Builder()
    G, C, D, I, Ch, Br, Lp = "RL_green", "RL_cream", "RL_black", "RL_under", "RL_chrome", "RL_yellow", "RL_lamp"
    def bx(mat, c, h):
        b.box(mat, (c[0], -c[1], c[2]), (h[0] * 2, h[1] * 2, h[2] * 2))
    if old:
        bx(I, (0, 0, 0.45), (0.06, 0.06, 0.45)); bx(I, (0, 0, 0.02), (0.2, 0.2, 0.02)); bx(G, (0, 0, 1.22), (0.17, 0.27, 0.34))
        bx(C, (0.172, 0, 1.28), (0.004, 0.22, 0.22)); bx(D, (0.178, 0.12, 1.36), (0.004, 0.03, 0.006))
        bx(D, (0.178, -0.08, 1.02), (0.006, 0.07, 0.012)); bx(Br, (0.18, 0, 1.18), (0.01, 0.025, 0.025))
        bx(G, (0.03, 0, 1.6), (0.24, 0.33, 0.025)); b.sphere(Lp, (0, 0, 1.69), 0.06, n=10, m=6)
        return b.to_object("ticket")
    bx(I, (0, 0, 0.03), (0.17, 0.25, 0.03)); bx(G, (0, 0, 0.47), (0.08, 0.13, 0.41)); bx(G, (0, 0, 0.9), (0.15, 0.25, 0.02))
    bx(G, (0, 0, 1.22), (0.17, 0.27, 0.34)); b.cyl(G, (0, -0.272, 1.56), (0, 0.272, 1.56), 0.17, n=16)
    bx(C, (0.172, 0, 1.25), (0.004, 0.22, 0.25))
    for zf in (0.995, 1.505):
        bx(Ch, (0.178, 0, zf), (0.006, 0.235, 0.01))
    for yf in (-0.228, 0.228):
        bx(Ch, (0.178, yf, 1.25), (0.006, 0.01, 0.265))
    bx("RL_sign", (0.179, 0, 1.44), (0.003, 0.16, 0.035)); bx(Ch, (0.178, 0.12, 1.34), (0.002, 0.05, 0.035))
    bx(D, (0.182, 0.12, 1.345), (0.002, 0.028, 0.005))
    for yb in (-0.1, 0.0, 0.1):
        b.cyl(Br, (0.176, -yb, 1.2), (0.192, -yb, 1.2), 0.018, n=10, r2=0.016)
    bx(D, (0.179, -0.06, 1.05), (0.003, 0.08, 0.012)); bx(Ch, (0.2, -0.06, 1.03), (0.025, 0.09, 0.006))
    bx(D, (0.19, 0.13, 1.04), (0.016, 0.04, 0.028))
    b.cyl(I, (0, 0, 1.70), (0, 0, 1.74), 0.045, n=10, r2=0.04); b.sphere(Lp, (0, 0, 1.79), 0.055, n=10, m=6)
    b.cyl(I, (0, 0, 1.835), (0, 0, 1.87), 0.07, n=10, r2=0.015)
    return b.to_object("ticket")


def scene_round(b):
    """The track, the sand and the water for context."""
    b.box("RL_rock", (-15, 0, -0.35), (80, 5.2, 0.5))
    x = -55.0
    while x < 25:
        b.box("RL_wood_dark", (x, 0, -0.07), (0.22, 2.1, 0.14))
        x += 0.6
    for y in (-0.7175, 0.7175):
        b.box("RL_steel", (-15, y, 0.0), (80, 0.07, 0.14))


def main():
    argv = sys.argv[1:]
    out = argv[0]
    old = "--old" in argv
    plain = "--plain" in argv
    rk.clear()
    os.makedirs(out, exist_ok=True)
    b = rk.Builder()
    (deck_old if old else deck_new)(b)
    scene_round(b)
    deck = b.to_object("halt")
    shel = rk.shelter()
    nb = rk.nameboard()
    if not old and not plain:
        rk.weather_colours(shel, rk.shelter_weather)
        rk.weather_colours(nb, rk.nameboard_weather)
        set_wx(deck, paint_deck)
        set_wx(shel)
        set_wx(nb)
        weather_all([deck, shel, nb])
    for o, s, y in ((shel, 3.5, EDGE + WD - 1.6), (nb, -9.0, EDGE + WD - 0.45)):
        o.location = (s, y, UP)
        o.rotation_euler = (0, 0, math.pi)
    tb = ticket_box(old)
    if not old and not plain:
        # LyudTrainPassenger.cpp WeatherTicketBox (in the game its own vertex colours): grime rising from the deck, the foot rusty
        def tb_rule(mat, p, n):
            t = max(0.0, min(1.0, p.z / 1.1))
            return (0.55 + 0.45 * t * t * (3 - 2 * t), 0.3 if p.z < 0.07 else 1.0, 1.0, 1.0)
        set_wx(tb, tb_rule)
        for name in ("RL_green", "RL_cream", "RL_under"):
            m = bpy.data.materials.get(name)
            if m:
                weather_material(m, (0.11, 0.045, 0.02), (0.075, 0.075, 0.07), (0, 0, 1.0))
    tb.location = (-4.5, EDGE + WD - 0.45, UP)
    tb.rotation_euler = (0, 0, -math.pi / 2)
    scn = bpy.context.scene
    sea = bpy.data.meshes.new("sea")
    sea.from_pydata([(-200, -200, SEA), (200, -200, SEA), (200, 200, SEA), (-200, 200, SEA)], [], [(0, 1, 2, 3)])
    so = bpy.data.objects.new("sea", sea)
    m = bpy.data.materials.new("sea")
    m.use_nodes = True
    bs = m.node_tree.nodes["Principled BSDF"]
    bs.inputs["Base Color"].default_value = (0.02, 0.07, 0.08, 1)
    bs.inputs["Roughness"].default_value = 0.08
    sea.materials.append(m)
    scn.collection.objects.link(so)
    scn.render.engine = "CYCLES"
    scn.cycles.device = "CPU"
    scn.cycles.samples = 24
    scn.cycles.use_denoising = True
    scn.render.resolution_x, scn.render.resolution_y = 1280, 720
    scn.render.image_settings.file_format = "JPEG"
    w = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.66, 0.8, 1)
    scn.world = w
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 4.0
    sun.data.angle = 0.02
    sun.rotation_euler = Vector((0.5, -0.6, -0.45)).normalized().to_track_quat("-Z", "Y").to_euler()
    scn.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scn.collection.objects.link(cam)
    scn.camera = cam
    tag = "old" if old else ("before" if plain else "after")
    shots = {
        "platform": ((-14, 3.0, UP + 1.6), (8, 3.3, UP + 1.0), 26),
        "shelter": ((0.2, 1.2, UP + 1.6), (4.0, 4.0, UP + 1.0), 20),
        "from_sea": ((-6, -16, 1.2), (-4, 3, 0.6), 28),
        "ticket": ((-3.4, 2.2, UP + 1.55), (-4.5, 4.3, UP + 1.15), 30),
        "lamp": ((9.0, 1.2, UP + 1.6), (5.8, 4.2, UP + 2.7), 24),
        # close: the handrail by the board, a shade from under it, the piles at the water from the sea side
        "rail": ((-10.6, 3.4, UP + 1.45), (-13.5, 4.75, UP + 1.0), 30),
        "shade": ((-37.2, 2.6, UP + 2.2), (-36.0, 3.85, UP + 3.0), 30),
        "piles": ((-24.0, 10.5, 0.15), (-19.0, 4.2, -0.15), 26),
    }
    only = [a for a in argv[1:] if not a.startswith("--")]
    for name, (loc, look, lens) in shots.items():
        if only and name not in only:
            continue
        cam.location = loc
        cam.rotation_euler = (Vector(look) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        cam.data.lens = lens
        scn.render.filepath = os.path.join(out, "%s_%s.jpg" % (name, tag))
        bpy.ops.render.render(write_still=True)
        print("HALTPREVIEW", scn.render.filepath)
    import kit_lint
    bpy.context.view_layer.update()
    n = len(kit_lint.lint([shel], shel.name)) + len(kit_lint.lint([nb], nb.name))
    print("HALTPREVIEW lint findings:", n, "shelter tris", sum(len(p.vertices) - 2 for p in shel.data.polygons),
          "board tris", sum(len(p.vertices) - 2 for p in nb.data.polygons))


main()
