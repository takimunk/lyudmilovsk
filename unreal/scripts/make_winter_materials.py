"""The winter's assets under /Game/Winter (docs/winter.md), and its pieces in the ground's and the plants' materials:

  /Game/Winter/MPC_LyudWinter                      what ULyudWinterSubsystem tells the materials
  /Game/Winter/RT_SnowDepth, RT_SnowCover, RT_SeaIce  its data textures (written from the CPU at run time)
  /Game/Winter/M_SnowDecal                         one decal over the map: the snow on the ground and on everything
                                                   under the open sky
  /Game/Winter/M_SeaIce                            the sea's ice sheet (ALyudSeaIce)
  /Game/Scene01/Terrain/M_Ground                   lifted by the snow (winter_snow.ground_wpo; import_terrain.py adds it
                                                   when it builds the ground, this patches an existing one)
  /Game/Plants/M_PlantLeaf, M_PlantNeedle          rebuilt by their scripts with snow on the branches

HLSL in tools/winter/winter_hlsl.py. Headless:
  UnrealEditor-Cmd <uproject> -run=pythonscript -script=unreal/scripts/make_winter_materials.py -unattended
"""
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import winter_snow as W  # noqa: E402

H = W.H
X = unreal
MP = unreal.MaterialProperty
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3


def new_material(name):
    path = W.WINTER + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, W.WINTER, unreal.Material, unreal.MaterialFactoryNew())


def decal_material(mpc, rts):
    m = new_material("M_SnowDecal")
    m.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("tangent_space_normal", False)
    pos = W._node(m, X.MaterialExpressionWorldPosition, -1200, 0)
    cam = W._node(m, X.MaterialExpressionCameraPositionWS, -1200, 120)
    dep = W._node(m, X.MaterialExpressionTextureObject, -1200, 240, texture=rts["RT_SnowDepth"])
    cov = W._node(m, X.MaterialExpressionTextureObject, -1200, 360, texture=rts["RT_SnowCover"])
    ins = [("WP", pos), ("Cam", cam), ("Dep", dep), ("Cov", cov)]
    for i, (pin, name) in enumerate((("FRect", "FieldRect"), ("FT", "FieldTexel"), ("CRect", "CoverRect"), ("CT", "CoverTexel"),
                                     ("S", "Snow"), ("B", "SnowB"), ("N", "NearRect"), ("TR", "NearTrail"),
                                     ("Bl", "Blow"), ("Sp", "Spring"))):
        ins.append((pin, W.mpc_node(m, mpc, name, -1200, 480 + i * 120)))
    ins.append(("Tt", W._node(m, X.MaterialExpressionTextureObject, -1200, 1800, texture=rts["RT_SnowTrail"])))
    c = W._custom(m, H.DECAL, ins, -500, 0, "WinterSnowDecal", out=F3,
                  extra=(("Opacity", F1), ("Normal", F3), ("Roughness", F1)))
    mel.connect_material_property(c, "", MP.MP_BASE_COLOR)
    mel.connect_material_property(c, "Opacity", MP.MP_OPACITY)
    mel.connect_material_property(c, "Normal", MP.MP_NORMAL)
    mel.connect_material_property(c, "Roughness", MP.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    W._log("M_SnowDecal built")


def ice_material(mpc, rts):
    m = new_material("M_SeaIce")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("opacity_mask_clip_value", 0.5)
    pos = W._node(m, X.MaterialExpressionWorldPosition, -1200, 0)
    tex = W._node(m, X.MaterialExpressionTextureObject, -1200, 120, texture=rts["RT_SeaIce"])
    ins = [("P", pos), ("Tex", tex)]
    for i, (pin, name) in enumerate((("R", "IceRect"), ("I", "Ice"), ("Rail", "IceRail"), ("Dr", "IceDrift"), ("S", "Snow"))):
        ins.append((pin, W.mpc_node(m, mpc, name, -1200, 240 + i * 120)))
    c = W._custom(m, H.ICE, ins, -500, 0, "WinterSeaIce", out=F3, extra=(("Mask", F1), ("Roughness", F1), ("Normal", F3)))
    mel.connect_material_property(c, "", MP.MP_BASE_COLOR)
    mel.connect_material_property(c, "Mask", MP.MP_OPACITY_MASK)
    mel.connect_material_property(c, "Roughness", MP.MP_ROUGHNESS)
    mel.connect_material_property(c, "Normal", MP.MP_NORMAL)
    # the sheet is too big for Lumen's cards (it would get no sky light and look like dark water): the sky's light
    # on an upward face, from the sky light's map, as emissive (ALyudSky's capture), a share of the albedo
    env = W._node(m, X.MaterialExpressionSkyLightEnvMapSample, -500, 400)
    up = W._node(m, X.MaterialExpressionConstant3Vector, -700, 400, constant=unreal.LinearColor(0, 0, 1, 1))
    mel.connect_material_expressions(up, "", env, "Direction")
    one = W._node(m, X.MaterialExpressionConstant, -700, 500, r=1.0)
    mel.connect_material_expressions(one, "", env, "Roughness")
    amb = W._node(m, X.MaterialExpressionMultiply, -300, 400)
    mel.connect_material_expressions(env, "", amb, "A")
    mel.connect_material_expressions(c, "", amb, "B")
    amb2 = W._node(m, X.MaterialExpressionMultiply, -150, 400, const_b=0.35)
    mel.connect_material_expressions(amb, "", amb2, "A")
    mel.connect_material_property(amb2, "", MP.MP_EMISSIVE_COLOR)
    spec = W._node(m, X.MaterialExpressionConstant, -300, 300, r=0.5)
    mel.connect_material_property(spec, "", MP.MP_SPECULAR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    W._log("M_SeaIce built")


def near_material(mpc, rts):
    m = new_material("M_SnowNear")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    # seen from under it (an eye low in a deep drift) it is the snow's underside, not a thin floating sheet
    m.set_editor_property("two_sided", True)
    m.set_editor_property("opacity_mask_clip_value", 0.5)
    m.set_editor_property("tangent_space_normal", False)
    vpos = W._node(m, X.MaterialExpressionWorldPosition, -1400, 0, world_position_shader_offset=W.EXCL)
    pos = W._node(m, X.MaterialExpressionWorldPosition, -1400, 900)
    def common(y0):
        out = []
        for i, (pin, tex) in enumerate((("Gt", "RT_NearGround"), ("Dep", "RT_SnowDepth"), ("Tt", "RT_SnowTrail"))):
            out.append((pin, W._node(m, X.MaterialExpressionTextureObject, -1400, y0 + i * 120, texture=rts[tex])))
        for i, (pin, name) in enumerate((("NG", "NearGround"), ("Rect", "FieldRect"), ("TR", "NearTrail"), ("N", "NearRect"),
                                         ("S", "Snow"), ("B", "SnowB"))):
            out.append((pin, W.mpc_node(m, mpc, name, -1400, y0 + 360 + i * 120)))
        return out
    wpo = W._custom(m, H.NEAR_WPO, [("P", vpos)] + common(120), -600, 0, "WinterNearWPO", out=F3)
    mel.connect_material_property(wpo, "", MP.MP_WORLD_POSITION_OFFSET)
    ps = W._custom(m, H.NEAR_PS, [("P", pos)] + common(1100), -600, 900, "WinterNearSurface", out=F3,
                   extra=(("Mask", F1), ("Normal", F3), ("Roughness", F1)))
    mel.connect_material_property(ps, "", MP.MP_BASE_COLOR)
    mel.connect_material_property(ps, "Mask", MP.MP_OPACITY_MASK)
    mel.connect_material_property(ps, "Normal", MP.MP_NORMAL)
    mel.connect_material_property(ps, "Roughness", MP.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    W._log("M_SnowNear built")


def flakes_material(mpc, rts):
    m = new_material("M_SnowFlakes")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    m.set_editor_property("two_sided", True)
    vpos = W._node(m, X.MaterialExpressionWorldPosition, -1400, 0, world_position_shader_offset=W.EXCL)
    uv = [W._node(m, X.MaterialExpressionTextureCoordinate, -1400, 120 + i * 120, coordinate_index=i) for i in range(3)]
    t = W._node(m, X.MaterialExpressionTime, -1400, 480)
    box = W._node(m, X.MaterialExpressionVectorParameter, -1400, 600, parameter_name="Box", default_value=unreal.LinearColor(2600, 2600, 1600, 0))
    # Drift: how far the air has carried the flakes and how far they have fallen (integrated by ALyudSnowFx, wrapped);
    # Air: the wind now, its gustiness and the fall's speed (the eddies and the streaks)
    drift = W._node(m, X.MaterialExpressionVectorParameter, -1400, 720, parameter_name="Drift", default_value=unreal.LinearColor(0, 0, 0, 0))
    air = W._node(m, X.MaterialExpressionVectorParameter, -1800, 720, parameter_name="Air", default_value=unreal.LinearColor(0, 0, 0, 100))
    style = W._node(m, X.MaterialExpressionVectorParameter, -1600, 720, parameter_name="Style", default_value=unreal.LinearColor(1, 1, 1, 0))
    ins = [("P", vpos), ("C", (uv[0], "")), ("R1", (uv[1], "")), ("R2", (uv[2], "")), ("T", t), ("Box", (box, "RGBA")),
           ("Drift", (drift, "RGBA")), ("Air", (air, "RGBA")), ("Style", (style, "RGBA")),
           ("Cov", W._node(m, X.MaterialExpressionTextureObject, -1400, 840, texture=rts["RT_SnowCover"])),
           ("Dep", W._node(m, X.MaterialExpressionTextureObject, -1400, 960, texture=rts["RT_SnowDepth"])),
           ("CRect", W.mpc_node(m, mpc, "CoverRect", -1400, 1080)), ("FRect", W.mpc_node(m, mpc, "FieldRect", -1400, 1200)),
           ("B", W.mpc_node(m, mpc, "SnowB", -1400, 1320))]
    wpo = W._custom(m, H.FLAKES_WPO, ins, -600, 0, "WinterFlakesWPO", out=F3)
    mel.connect_material_property(wpo, "", MP.MP_WORLD_POSITION_OFFSET)
    pos = W._node(m, X.MaterialExpressionWorldPosition, -1400, 1500)
    cam = W._node(m, X.MaterialExpressionCameraPositionWS, -1400, 1620)
    uv0 = W._node(m, X.MaterialExpressionTextureCoordinate, -1400, 1740, coordinate_index=0)
    a = W._custom(m, H.FLAKES_PS, [("C", uv0), ("WP", pos), ("Cam", cam)], -600, 1500, "WinterFlakesAlpha", out=F1)
    mel.connect_material_property(a, "", MP.MP_OPACITY)
    col = W._node(m, X.MaterialExpressionConstant3Vector, -300, 1300, constant=unreal.LinearColor(0.9, 0.92, 0.95, 1))
    mel.connect_material_property(col, "", MP.MP_BASE_COLOR)
    # the translucency lighting volume is coarse and dark round the camera: the sky's light on the flakes too, so a near
    # flake is a pale fleck, not a dark blot
    env = W._node(m, X.MaterialExpressionSkyLightEnvMapSample, -600, 1800)
    up = W._node(m, X.MaterialExpressionConstant3Vector, -800, 1800, constant=unreal.LinearColor(0, 0, 1, 1))
    mel.connect_material_expressions(up, "", env, "Direction")
    one = W._node(m, X.MaterialExpressionConstant, -800, 1900, r=1.0)
    mel.connect_material_expressions(one, "", env, "Roughness")
    em = W._node(m, X.MaterialExpressionMultiply, -300, 1800, const_b=0.55)
    mel.connect_material_expressions(env, "", em, "A")
    mel.connect_material_property(em, "", MP.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    W._log("M_SnowFlakes built")


def patch_ground():
    path = "/Game/Scene01/Terrain/M_Ground"
    if not eal.does_asset_exist(path):
        W._log("no M_Ground (build the terrain first)")
        return
    m = unreal.load_asset(path)
    old = mel.get_material_property_input_node(m, MP.MP_WORLD_POSITION_OFFSET)
    if old:
        # an older lift: rebuilt with the current code and inputs
        mel.delete_material_expression(m, old)
    W.ground_wpo(m)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    W._log("M_Ground lifted by the snow")


def rebuild_plants():
    # the plants' own scripts build the leaves and needles with leaf_snow
    for name in ("make_plant_materials.py", "make_needle_material.py"):
        with open(os.path.join(HERE, name)) as f:
            code = compile(f.read(), name, "exec")
        exec(code, {"__name__": "__winter__", "__file__": os.path.join(HERE, name)})
        W._log("%s rebuilt" % name)


mpc = W.collection()
rts = W.render_targets()
decal_material(mpc, rts)
ice_material(mpc, rts)
near_material(mpc, rts)
flakes_material(mpc, rts)
patch_ground()
if os.environ.get("WINTER_PLANTS", "1") == "1":
    rebuild_plants()
W._log("done")
