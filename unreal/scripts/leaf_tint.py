"""The leaves' colour per tree, shared by M_PlantLeaf (make_plant_materials.py) and M_PlantNeedle (make_needle_material.py).

A forest draws all its trees of a kind (species, seed, age) with one baked mesh and one material instance
(UTreeBakeCache), so before this a birch wood turned gold as one tree. UTreeBakeCache::ApplyColours
(PlantModel::FarColours) sets, every quarter of a game day and without touching the mesh:
  Color       the kind's crown today, ColorEarly / ColorLate the crown of a tree FarSpreadDays behind / ahead
  PerTree     1: the tree is the mesh instance (a forest's, the forest floor's seedlings, a lone plant's far tree):
              a hash of where it stands picks its place; 0: PerInstanceRandom as before (a live plant's leaf clusters)
  Spread      0..1 how far between Early and Late the trees go (0: everyone Color)
  Variety     0..1 per-tree hue: yellower or bluer greens in summer, orange or lemon in autumn
  Thin        0..1 of the leaves baked on the bake's day that have fallen since: the cards' coverage is cut by as much
              (M_PlantNeedle only, Keep), trees ahead in the season losing theirs first
Every default (Spread, Variety, PerTree, Thin = 0) gives exactly the old look: Color x the 0.8..1.2 shade by
PerInstanceRandom. Cost: a few ALU per pixel, one hash of the object's position; nothing per frame on the CPU.

tools/plantsim/run.sh tint <out.png> compiles TINT_HLSL as C++ and draws a wood of every kind through the year.
"""
import unreal

TINT_HLSL = """
float h = Rnd;
if (PerTree > 0.5)
{
    // where the tree stands, on a 50 cm grid: the same tree the same on every frame and machine, near or far
    float2 g = floor(O.xy * 0.02);
    float3 p = frac(float3(g.x, g.y, g.x) * 0.1031);
    p += dot(p, p.yzx + 33.33);
    h = frac((p.x + p.y) * p.z);
}
float j = (h * 2.0 - 1.0) * Spread;
float3 col = j < 0.0 ? lerp(Color.rgb, Early.rgb, -j) : lerp(Color.rgb, Late.rgb, j);
float r2 = frac(h * 7.31 + 0.17);
float3 tint = lerp(float3(1.10, 0.98, 0.80), float3(0.90, 1.02, 1.12), r2);
col *= lerp(float3(1.0, 1.0, 1.0), tint, Variety);
Shade = 0.8 + 0.4 * (PerTree > 0.5 ? frac(h * 13.7 + 0.53) : Rnd);
Keep = saturate(1.0 - Thin * (1.0 + 0.6 * j));
return col;
"""


def tint(m, node, link, x, y):
    """The per-tree leaf colour node: output 0 the colour (float3), Shade (the old 0.8..1.2 shade), Keep (card coverage).
    Makes its own parameters: Color, ColorEarly, ColorLate, PerTree, Spread, Variety, Thin."""
    c = node(m, unreal.MaterialExpressionCustom, x, y, code=TINT_HLSL, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3,
             description="LeafTint")
    names = ("Color", "Early", "Late", "Rnd", "O", "PerTree", "Spread", "Variety", "Thin")
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    outs = []
    for n in ("Shade", "Keep"):
        o = unreal.CustomOutput()
        o.set_editor_property("output_name", n)
        o.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
        outs.append(o)
    c.set_editor_property("additional_outputs", outs)
    V = unreal.MaterialExpressionVectorParameter
    S = unreal.MaterialExpressionScalarParameter
    green = unreal.LinearColor(0.1, 0.2, 0.04, 1)
    link(node(m, V, x - 400, y - 300, parameter_name="Color", default_value=green), "", c, "Color")
    link(node(m, V, x - 400, y - 200, parameter_name="ColorEarly", default_value=green), "", c, "Early")
    link(node(m, V, x - 400, y - 100, parameter_name="ColorLate", default_value=green), "", c, "Late")
    link(node(m, unreal.MaterialExpressionPerInstanceRandom, x - 400, y), "", c, "Rnd")
    link(node(m, unreal.MaterialExpressionObjectPositionWS, x - 400, y + 100), "", c, "O")
    for i, n in enumerate(("PerTree", "Spread", "Variety", "Thin")):
        link(node(m, S, x - 400, y + 200 + i * 100, parameter_name=n, default_value=0.0), "", c, n)
    return c


# --- rain on the plants: they draw no decals (the rain's wet decal never reaches them), so before this a forest in a
# downpour looked as dry as in August. MPC_LyudWeather.FloorWeather.x is the wetness AForestFloor eases toward the
# rain's (ULyudRainFogSubsystem Wet, 3 s); Outdoor 0 keeps a house plant dry (AProceduralPlant sets it from bIndoor).
WET_HLSL = """
float w = saturate(Wx.x) * Outdoor;
Rough = lerp(RDry, RWet, w);
return C * lerp(1.0, Dark, w);
"""


def wet(m, node, link, colour, dark, r_dry, r_wet, x, y):
    """colour (a node's float3) -> darker by up to dark when wet; output Rough: r_dry .. r_wet."""
    c = node(m, unreal.MaterialExpressionCustom, x, y, code=WET_HLSL, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3,
             description="PlantWet")
    names = ("C", "Wx", "Outdoor", "Dark", "RDry", "RWet")
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    o = unreal.CustomOutput()
    o.set_editor_property("output_name", "Rough")
    o.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    c.set_editor_property("additional_outputs", [o])
    link(colour, "", c, "C")
    link(node(m, unreal.MaterialExpressionCollectionParameter, x - 300, y + 100, collection=unreal.load_asset("/Game/Weather/MPC_LyudWeather"),
              parameter_name="FloorWeather"), "", c, "Wx")
    link(node(m, unreal.MaterialExpressionScalarParameter, x - 300, y + 200, parameter_name="Outdoor", default_value=1.0), "", c, "Outdoor")
    for i, (n, v) in enumerate((("Dark", dark), ("RDry", r_dry), ("RWet", r_wet))):
        link(node(m, unreal.MaterialExpressionConstant, x - 300, y + 300 + i * 80, r=v), "", c, n)
    return c
