"""Builds /Game/Plants/M_PlantGrass, the material AProceduralGrass draws its tufts with (the tuft mesh is
made in code per grass; vertex colour R = how far up the blade, G = a random per blade):

  colour   GreenBase -> GreenTip up the blade, DryBase -> DryTip when dry; Dryness (0 green .. 1 straw) spread into
           patches by the tuft's dry-proneness (instance custom data 0); Summer's hay spots and the weather's drought,
           rain (darker, glossier) and hoar frost (MPC_LyudWeather.FloorWeather); Snow whitens it (COLOUR_HLSL)
  wind     blades swing by SwayAmp cm at the tip, weight R^2, in the same wind field as the trees
  height   HeightScale squashes the tuft toward its root (winter, new spring growth) and the instance cull
           fade (PerInstanceFadeAmount) shrinks it into the ground at the end of its ring

  UnrealEditor-Cmd Lyudmilovsk.uproject -run=pythonscript -script=<this file>
"""

import unreal


mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
MP = unreal.MaterialProperty
PATH = "/Game/Plants/M_PlantGrass"


def node(mat, cls, x, y, **props):
    e = mel.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def link(a, a_out, b, b_in):
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("could not connect %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def custom_input(name):
    c = unreal.CustomInput()
    c.set_editor_property("input_name", name)
    return c


def custom(m, code, inputs, x, y, desc, extra=()):
    """A Custom HLSL node (float3); inputs: [(name, node or (node, pin))], extra outputs: [(name, type)]."""
    c = node(m, unreal.MaterialExpressionCustom, x, y, code=code, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, description=desc)
    c.set_editor_property("inputs", [custom_input(n) for n, _ in inputs])
    outs = []
    for n, t in extra:
        o = unreal.CustomOutput()
        o.set_editor_property("output_name", n)
        o.set_editor_property("output_type", t)
        outs.append(o)
    if outs:
        c.set_editor_property("additional_outputs", outs)
    for n, src in inputs:
        a, p = src if isinstance(src, tuple) else (src, "")
        link(a, p, c, n)
    return c


# the colour (tools/plantsim/run.sh grass previews it): green -> straw up the blade by Dryness, with the tuft's place on
# the ground's dry-prone patches (custom data 0, AProceduralGrass: 0.7 a ~9 m / 3 m noise + 0.3 its own) spreading the
# turn in spring and autumn into patches; late summer's hay spots (Summer) and a dry spell (FloorWeather.z, drought) on
# the dry-prone ground first, the tips first; rain (FloorWeather.x) darkens and glosses it; hoar frost (y) greys the
# upper blades; snow whitens it. FloorWeather: MPC_LyudWeather (wet, rime, drought, rain), eased by AForestFloor.
COLOUR_HLSL = """
float3 green = lerp(GB.rgb, GT.rgb, VC.r);
float3 dry = lerp(DB.rgb, DT.rgb, VC.r);
float p = D0 - 0.5;
float tr = 4.0 * Dryness * (1.0 - Dryness);
float d = Dryness + p * (0.35 + 0.6 * tr);
float hay = saturate(Summer + Wx.z * 0.3) * saturate(0.2 + p * 2.2) * (0.55 + 0.45 * VC.r);
d = saturate(max(d, hay));
// last year's dead leaves in a tussock (vertex colour B, FGrassSpecies::DeadShare): straw whatever the season
d = max(d, VC.b);
float3 col = lerp(green, dry, d) * (0.8 + 0.4 * VC.g);
col *= lerp(1.0, 0.7, saturate(Wx.x));
col = lerp(col, float3(0.6, 0.64, 0.7), saturate(Wx.y) * (0.15 + 0.85 * VC.r) * 0.6);
col = lerp(col, float3(0.8, 0.84, 0.9), Snow * 0.9);
Rough = lerp(0.6, 0.32, saturate(Wx.x));
return col;
"""


def vec(m, name, x, y, col):
    return node(m, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(*col, 1))


def scalar(m, name, x, y, v):
    return node(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=v)


if eal.does_asset_exist(PATH):
    eal.delete_asset(PATH)
m = tools.create_asset("M_PlantGrass", "/Game/Plants", unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property("two_sided", True)
m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)

vc = node(m, unreal.MaterialExpressionVertexColor, -1500, 0)
# --- colour
g_base = vec(m, "GreenBase", -1500, -400, (0.02, 0.06, 0.012))
g_tip = vec(m, "GreenTip", -1500, -250, (0.08, 0.19, 0.035))
d_base = vec(m, "DryBase", -1500, 250, (0.1, 0.075, 0.03))
d_tip = vec(m, "DryTip", -1500, 400, (0.34, 0.25, 0.09))
_mpc = unreal.load_asset("/Game/Weather/MPC_LyudWeather")
tuft = node(m, unreal.MaterialExpressionPerInstanceCustomData, -1500, 700, data_index=0)
link(node(m, unreal.MaterialExpressionConstant, -1700, 700, r=0.5), "", tuft, "DefaultValue")
colour = custom(m, COLOUR_HLSL, [
    ("GB", (g_base, "RGBA")), ("GT", (g_tip, "RGBA")), ("DB", (d_base, "RGBA")), ("DT", (d_tip, "RGBA")), ("VC", vc),
    ("Dryness", scalar(m, "Dryness", -1500, 600, 0.0)), ("D0", tuft), ("Summer", scalar(m, "Summer", -1500, 800, 0.0)),
    ("Snow", scalar(m, "Snow", -1500, 900, 0.0)),
    ("Wx", node(m, unreal.MaterialExpressionCollectionParameter, -1500, 1000, collection=_mpc, parameter_name="FloorWeather"))],
    -500, 0, "GrassColour", extra=[("Rough", unreal.CustomMaterialOutputType.CMOT_FLOAT1)])
mel.connect_material_property(colour, "", MP.MP_BASE_COLOR)
sss = node(m, unreal.MaterialExpressionMultiply, -300, 200, const_b=0.6)
link(colour, "", sss, "A")
mel.connect_material_property(sss, "", MP.MP_SUBSURFACE_COLOR)
mel.connect_material_property(colour, "Rough", MP.MP_ROUGHNESS)

# --- wind and height
WPO_HLSL = """
float2 dir = dot(Wd.xy, Wd.xy) > 1e-4 ? normalize(Wd.xy) : float2(1, 0);
float2 side = float2(-dir.y, dir.x);
float2 q = P.xy * 0.01 - Dr.xy;
float gust = clamp(1.0 + Wd.w * 1.4 * (0.7 * sin(q.x * 0.011 + q.y * 0.0083 + Dr.z * 0.09) + 0.5 * sin(q.x * 0.043 - q.y * 0.037 + Dr.z * 0.21)), 0.15, 2.4);
float x = max(Wd.z, 0.0) * (1.0 / 7.0);
float local = min(x * sqrt(x) * gust, 4.5);
float a = sin(T * (1.3 + 0.5 * local) + P.x * 0.011 + P.y * 0.007);
float b = sin(T * 0.83 + P.y * 0.013 - P.x * 0.005);
float w = Amp * H * H * (0.25 + 0.75 * local);
// leaning downwind more in a stronger wind, the blades' own waves on top
float3 sway = float3(dir * (0.55 + 0.5 * a) * w * 1.3 + side * 0.35 * b * w, -0.15 * abs(a) * w);
float k = Scale * Fade;
return sway + float3(0, 0, (k - 1.0) * (P.z - O.z));
"""
wpo = node(m, unreal.MaterialExpressionCustom, -300, 900, code=WPO_HLSL, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3,
           description="GrassWind", inputs=[custom_input(n) for n in ("P", "O", "T", "H", "Amp", "Scale", "Fade", "Wd", "Dr")])
link(node(m, unreal.MaterialExpressionWorldPosition, -700, 900,
          world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS), "", wpo, "P")
link(node(m, unreal.MaterialExpressionObjectPositionWS, -700, 1000), "", wpo, "O")
link(node(m, unreal.MaterialExpressionTime, -700, 1100), "", wpo, "T")
link(vc, "R", wpo, "H")
link(scalar(m, "SwayAmp", -700, 1200, 6.0), "", wpo, "Amp")
link(scalar(m, "HeightScale", -700, 1300, 1.0), "", wpo, "Scale")
link(node(m, unreal.MaterialExpressionPerInstanceFadeAmount, -700, 1400), "", wpo, "Fade")
_mpc = unreal.load_asset("/Game/Weather/MPC_LyudWeather")
link(node(m, unreal.MaterialExpressionCollectionParameter, -700, 1500, collection=_mpc, parameter_name="Wind"), "", wpo, "Wd")
link(node(m, unreal.MaterialExpressionCollectionParameter, -700, 1600, collection=_mpc, parameter_name="WindDrift"), "", wpo, "Dr")
mel.connect_material_property(wpo, "", MP.MP_WORLD_POSITION_OFFSET)
m.set_editor_property("used_with_instanced_static_meshes", True)
mel.recompile_material(m)
eal.save_asset(m.get_path_name())
unreal.log_warning("GRASS material saved")
