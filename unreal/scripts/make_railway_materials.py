"""The sea railway's own masters under /Game/Railway/Materials (docs/railway.md "The halts", weathering): the halts'
timber, paint and enamel weathered by their vertex colour and their place in the world (unreal/scripts/
railway_weather_hlsl.py: grime, rust streaks, chipped paint, droppings, the deck's worn lanes, the piles' tide marks).

  M_RL_Weather     a paint: Color, Roughness, Metallic (as M_TR_Paint) + the weathering
  M_RL_WeatherTex  a texture tiled in metres: BaseTex * Tint, NormalTex, RoughTex * RoughMul, Tile (as M_TR_Surface)
                   + the weathering
Their parameters (LyudRailMat sets them per slot): Rust, Bare (colours), Opt (x Wet, y Walk, z chip size cm),
Deck (x the line's world Y, y the platform's edge, z its width, cm). Tide from MPC_LyudWeather (ALyudSea).

The Low material quality (r.MaterialQualityLevel 0) takes the plain paint path: no weathering cost there.

Run by unreal/scripts/import_railway.sh before the kit's import; alone:
  UnrealEditor-Cmd <uproject> -run=pythonscript -script=unreal/scripts/make_railway_materials.py -unattended
"""
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import make_sea_materials as S  # noqa: E402
import railway_weather_hlsl as RW  # noqa: E402

DEST = "/Game/Railway/Materials"
TEX_DIR = "/Game/Transport/Textures"
X = unreal
MP = unreal.MaterialProperty
F3, F4 = unreal.CustomMaterialOutputType.CMOT_FLOAT3, unreal.CustomMaterialOutputType.CMOT_FLOAT4


def _mask(g, src, rgb):
    m = g.node(X.MaterialExpressionComponentMask, -200, r=rgb, g=rgb, b=rgb, a=not rgb)
    g.link(src, m)
    return m


def _weather(g, coll, base, rough):
    ins = {
        "Base": base, "Rough": rough, "VC": g.node(X.MaterialExpressionVertexColor),
        "Wp": g.node(X.MaterialExpressionWorldPosition), "N": g.node(X.MaterialExpressionVertexNormalWS),
        "Tide": g.mpc(coll, "Tide"), "Rust": (g.vparam("Rust", (0.22, 0.09, 0.04, 1.0)), "RGB"),
        "Bare": (g.vparam("Bare", (0.30, 0.28, 0.25, 1.0)), "RGB"),
        "Opt": g.vparam("Opt", (0.0, 0.0, 1.5, 0.0)), "Deck": g.vparam("Deck", (0.0, 155.0, 320.0, 0.0)),
    }
    w = g.custom(RW.WEATHER, [(n, ins[n]) for n, _ in RW.INPUTS], out=F4, desc="HaltWeather")
    # the Low material quality draws the plain paint (as M_TR_Paint / M_TR_Surface did): the weathering costs nothing there
    for prop, weathered, plain in ((MP.MP_BASE_COLOR, _mask(g, w, True), base), (MP.MP_ROUGHNESS, _mask(g, w, False), rough)):
        q = g.node(X.MaterialExpressionQualitySwitch, -100)
        g.link(weathered, q, "Default")
        src, pin = plain if isinstance(plain, tuple) else (plain, "")
        g.link(src, q, "Low", pin)
        g.out(q, prop)


def paint(coll):
    g = S.Graph("M_RL_Weather", dest=DEST)
    _weather(g, coll, (g.vparam("Color", (0.5, 0.5, 0.5, 1.0)), "RGB"), g.param("Roughness", 0.6))
    g.out(g.param("Metallic", 0.0), MP.MP_METALLIC)
    return g.finish()


def textured(coll):
    g = S.Graph("M_RL_WeatherTex", dest=DEST)
    uv = g.node(X.MaterialExpressionTextureCoordinate)
    div = g.op(X.MaterialExpressionDivide, uv, g.param("Tile", 1.0))

    def tex(name, kind, sampler):
        t = g.node(X.MaterialExpressionTextureSampleParameter2D, parameter_name=name, sampler_type=sampler)
        d = S.eal.load_asset(TEX_DIR + "/T_TR_concrete_" + kind)
        if d:
            t.set_editor_property("texture", d)
        g.link(div, t, "UVs")
        return t
    base = tex("BaseTex", "C", X.MaterialSamplerType.SAMPLERTYPE_COLOR)
    nrm = tex("NormalTex", "N", X.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    rgh = tex("RoughTex", "R", X.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    col = g.mul(base, g.vparam("Tint", (1.0, 1.0, 1.0, 1.0)), a_pin="RGB")
    rough = g.mul(rgh, g.param("RoughMul", 1.0), a_pin="R")
    _weather(g, coll, col, rough)
    g.out(nrm, MP.MP_NORMAL, "RGB")
    g.out(g.param("Metallic", 0.0), MP.MP_METALLIC)
    return g.finish()


def build():
    if not S.eal.does_directory_exist(DEST):
        S.eal.make_directory(DEST)
    coll = S.collection()
    out = {"paint": paint(coll), "textured": textured(coll)}
    unreal.log_warning("RAILWAY materials: M_RL_Weather, M_RL_WeatherTex built")
    return out


if __name__ == "__main__":
    build()
