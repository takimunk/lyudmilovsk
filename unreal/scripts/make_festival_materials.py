"""The festivals' materials, committed under /Game/Festival (small; docs/festivals.md "Cloth in the wind", "Poplar fluff"):

  M_FestivalCloth  pennants, flags and ribbons moved by the wind in the vertex shader (FLyudCloth, FestivalParts.h):
                   a pennant's tip swings out downwind on the arc of its own length, a flag turns downwind and droops
                   in a calm, everything ripples harder the harder it blows. Reads /Game/Weather/MPC_LyudWeather
                   (Wind, WindDrift: ULyudWindSubsystem), so the whole town's bunting follows the day's real wind.
  M_PoplarFluff    the poplars' fluff (ULyudPoplarFluffSubsystem): a box of tufts that lives round the camera, drifting
                   with the local wind at the camera (its drift integrated by the subsystem: the lee of a house holds
                   it hanging, a gap between the blocks hurries it) and sinking slowly, wrapped at the box's faces;
                   two-sided foliage, so the low sun shines through it, and a glint when it hangs against the sun.
  M_PoplarFluffLying  the fluff lying in drifts along the lanes' kerbs and at the walls' feet (cards on the ground,
                   Content/City/fluff_drifts.json): ragged clumps, ruffled by the wind, shown by how much has fallen.

Run headless:
  UnrealEditor-Cmd <uproject> -run=pythonscript -script=unreal/scripts/make_festival_materials.py -unattended
"""
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import make_sea_materials as S  # noqa: E402

DEST = "/Game/Festival"
X = unreal
MP = unreal.MaterialProperty
F1, F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3

# UV = (free 0..1, phase 0..1), P1 = (hang cm, flutter cm), P2 = (arm cm, 0); Wind = (dir x, dir y, m/s, gustiness)
CLOTH_WPO = r"""
float sp = Wind.z * Blow;
float k = saturate(sp / 10.0);
float ph = UV.y * 6.2831853;
float2 d = Wind.xy;
// slow gusts riding downwind over the town
float gust = 0.5 + 0.5 * sin(dot(Pos.xy, d) * 0.004 - T * (0.6 + 0.12 * sp) + ph * 0.3);
float blow = k * (0.55 + 0.45 * gust);
// what hangs swings out downwind and up, on the arc of its own length
float th = (0.10 + 1.15 * blow) + 0.22 * (0.3 + blow) * sin(T * (3.0 + 9.0 * k) + ph * 5.0);
float3 off = float3(d * sin(th), 1.0 - cos(th)) * P1.x;
// a flag (built along +X) turns downwind and droops in a calm
float fly = saturate(sp / 5.0) * (0.6 + 0.4 * gust);
float3 dirNow = normalize(float3(d * (0.25 + 0.75 * fly), -(1.0 - fly) * 0.95));
off += (dirNow - float3(1.0, 0.0, 0.0)) * P2.x;
// the ripple: a wave running out along the cloth, across it
float3 side = P2.x > 0.0 ? float3(-d.y, d.x, 0.0) : normalize(N);
float w = sin(T * (6.0 + 14.0 * k) - UV.x * 5.0 + ph) + 0.5 * sin(T * (11.0 + 9.0 * k) + UV.x * 9.0 + ph * 1.7);
off += side * (P1.y * (0.25 + 0.75 * blow) * w * 0.6);
return off;
"""

# C = corner (-1..1), P1 = seed xy, P2 = (seed z, size cm), P3 = (phase, threshold);
# Fluff = (box xy cm, box z cm, amount 0..1, sink cm/s); Drift = how far the local air at the camera has carried the
# fluff x, y cm and lifted it z cm (ULyudPoplarFluffSubsystem integrates it, wrapped at a whole number of boxes, so the
# wrap never shows), w = the air's tumbling 0..1 (the tufts wander wider in gusty, turbulent air)
FLUFF_WPO = r"""
float3 box = float3(Fluff.x, Fluff.x, Fluff.y);
float ph = P3.x * 6.2831853;
float3 wander = float3(sin(T * 0.31 + ph) * 70.0 + sin(T * 0.93 + ph * 3.0) * 18.0,
                       cos(T * 0.27 + ph * 1.7) * 70.0 + cos(T * 1.07 + ph * 2.3) * 18.0,
                       sin(T * 0.45 + ph * 2.9) * 35.0) * (0.7 + 0.8 * Drift.w);
float3 home = float3(P1, P2.x) * box + float3(Drift.xy, Drift.z - T * Fluff.w * (0.6 + 0.8 * P3.y)) + wander;
float3 rel = frac((home - Cam) / box);
float3 p = Cam + (rel - 0.5) * box;
// nothing pops at the box's faces
float3 e = saturate(min(rel, 1.0 - rel) * 7.0);
float alive = (P3.y < Fluff.z ? 1.0 : 0.0) * e.x * e.y * e.z;
float3 view = normalize(p - Cam);
float3 right = cross(view, float3(0.0, 0.0, 1.0));
right = length(right) > 1e-3 ? normalize(right) : float3(1.0, 0.0, 0.0);
float3 up = cross(right, view);
float spin = T * (0.4 + P3.x) + ph;
float2 c = float2(C.x * cos(spin) - C.y * sin(spin), C.x * sin(spin) + C.y * cos(spin));
return p + (right * c.x + up * c.y) * P2.y * alive - Pos;
"""

FLUFF_MASK = r"""
// a ragged tuft: a soft core with wisps
float r = length(C);
float a = atan2(C.y, C.x);
float wisp = 0.72 + 0.28 * sin(a * 5.0 + P3.x * 40.0) * sin(a * 3.0 - P3.x * 17.0);
return saturate((wisp - r) * 4.0);
"""


# the low sun through the down: a tuft hanging between the eye and the sun glints (L = the sun's direction, I = its light)
FLUFF_GLINT = r"""
float3 v = normalize(WP - Cam);
float back = pow(saturate(dot(v, normalize(L))), 8.0);
// only a sun over the horizon (and fading in as it clears it)
float up = saturate(L.z * 6.0 + 0.3);
return I * float3(1.0, 0.95, 0.82) * (0.15 * back * up);
"""

# the fluff lying in a drift: UV over the card (its long side along U), R = (threshold, look) per instance,
# Lying = (how much has fallen 0..1, ...)
LYING_MASK = r"""
if (R.x > Lying.x) return 0.0;
float2 p = UV * 2.0 - 1.0;
float m = 0.0;
for (int i = 0; i < 5; i++)
{
    float fi = float(i);
    float h1 = frac(sin(R.y * 91.7 + fi * 13.1) * 43758.5453);
    float h2 = frac(sin(R.y * 47.3 + fi * 7.7) * 24634.6345);
    float2 c = float2(-0.72 + 0.36 * fi + 0.12 * (h1 - 0.5), 0.45 * (h2 - 0.5));
    float rr = 0.24 + 0.16 * h1;
    float2 q = (p - c) * float2(1.0, 1.5);
    float d = length(q) / rr;
    float a = atan2(q.y, q.x);
    float wisp = 0.74 + 0.26 * sin(a * 7.0 + fi * 3.0 + R.y * 20.0) * sin(a * 3.0 - R.y * 11.0);
    m = max(m, saturate((wisp - d) * 3.0) * (0.6 + 0.4 * h2));
}
// thinner where there is less of it: the drift fills in as the season goes on
return m * saturate(Lying.x * 3.0 - R.x * 2.0 + 0.4);
"""

# the wind trembles a lying drift (a centimetre or two along the wind, each clump to its own beat; the engine's plane
# card has only its four corners, so the clump shivers whole rather than bending), harder the harder it blows
LYING_WPO = r"""
float k = saturate(Wind.z / 8.0);
float s = sin(T * (5.0 + 4.0 * k) + R.y * 40.0) + 0.5 * sin(T * 11.0 + R.y * 17.0);
return float3(Wind.xy * (k * 1.2 * s), 0.0);
"""


def _uv(g, i):
    return g.node(X.MaterialExpressionTextureCoordinate, coordinate_index=i)


def _props(g, **props):
    for k, v in props.items():
        try:
            g.m.set_editor_property(k, v)
        except Exception as e:  # noqa: BLE001
            unreal.log_warning("FESTIVAL MATERIALS %s: %s" % (k, e))


def cloth(coll):
    g = S.Graph("M_FestivalCloth", dest=DEST)
    _props(g, two_sided=True)
    pos = g.node(X.MaterialExpressionWorldPosition, world_position_shader_offset=S.EXCL)
    ins = [("UV", _uv(g, 0)), ("P1", _uv(g, 1)), ("P2", _uv(g, 2)), ("Pos", pos),
           ("N", g.node(X.MaterialExpressionVertexNormalWS)), ("T", g.node(X.MaterialExpressionTime)),
           ("Wind", g.mpc(coll, "Wind")), ("Blow", g.param("Blow", 1.0))]
    g.out(g.custom(CLOTH_WPO, ins, out=F3, desc="ClothInWind"), MP.MP_WORLD_POSITION_OFFSET)
    col = g.custom("return float3(RG, B.x);", [("RG", _uv(g, 3)), ("B", _uv(g, 4))], out=F3, desc="ClothColour")
    g.out(col, MP.MP_BASE_COLOR)
    g.out(g.const(0.85), MP.MP_ROUGHNESS)
    g.out(g.const(0.2), MP.MP_SPECULAR)
    return g.finish()


def fluff(coll):
    # two-sided foliage: the low sun shines through the down (backlit it glows), as through a leaf
    g = S.Graph("M_PoplarFluff", shading=unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE, dest=DEST)
    _props(g, two_sided=True, blend_mode=unreal.BlendMode.BLEND_MASKED, opacity_mask_clip_value=0.35)
    pos = g.node(X.MaterialExpressionWorldPosition, world_position_shader_offset=S.EXCL)
    cam = g.node(X.MaterialExpressionCameraPositionWS)
    t = g.node(X.MaterialExpressionTime)
    ins = [("C", _uv(g, 0)), ("P1", _uv(g, 1)), ("P2", _uv(g, 2)), ("P3", _uv(g, 3)), ("Pos", pos), ("Cam", cam), ("T", t),
           ("Fluff", g.vparam("Fluff", (6400.0, 2400.0, 0.0, 9.0))), ("Drift", g.vparam("Drift", (0.0, 0.0, 0.0, 0.3)))]
    g.out(g.custom(FLUFF_WPO, ins, out=F3, desc="FluffDrift"), MP.MP_WORLD_POSITION_OFFSET)
    g.out(g.custom(FLUFF_MASK, [("C", _uv(g, 0)), ("P3", _uv(g, 3))], desc="FluffTuft"), MP.MP_OPACITY_MASK)
    g.out(g.const((0.9, 0.9, 0.86)), MP.MP_BASE_COLOR)
    g.out(g.const((0.95, 0.92, 0.8)), MP.MP_SUBSURFACE_COLOR)
    g.out(g.const(0.95), MP.MP_ROUGHNESS)
    g.out(g.const(0.1), MP.MP_SPECULAR)
    wp = g.node(X.MaterialExpressionWorldPosition)
    sun = g.node(X.MaterialExpressionSkyAtmosphereLightDirection, light_index=0)
    lux = g.node(X.MaterialExpressionSkyAtmosphereLightIlluminance, light_index=0)
    g.out(g.custom(FLUFF_GLINT, [("WP", wp), ("Cam", g.node(X.MaterialExpressionCameraPositionWS)), ("L", sun), ("I", lux)],
                   out=F3, desc="FluffGlint"), MP.MP_EMISSIVE_COLOR)
    return g.finish()


def fluff_lying(coll):
    g = S.Graph("M_PoplarFluffLying", shading=unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE, dest=DEST)
    _props(g, two_sided=True, blend_mode=unreal.BlendMode.BLEND_MASKED, opacity_mask_clip_value=0.33)
    uv = _uv(g, 0)
    cd0 = g.node(X.MaterialExpressionPerInstanceCustomData, data_index=0)
    cd1 = g.node(X.MaterialExpressionPerInstanceCustomData, data_index=1)
    r = g.node(X.MaterialExpressionAppendVector)
    g.link(cd0, r, "A")
    g.link(cd1, r, "B")
    lying = g.vparam("Lying", (0.0, 0.0, 0.0, 0.0))
    g.out(g.custom(LYING_MASK, [("UV", uv), ("R", r), ("Lying", lying)], desc="FluffDriftClumps"), MP.MP_OPACITY_MASK)
    g.out(g.custom(LYING_WPO, [("UV", uv), ("R", r), ("Wind", g.mpc(coll, "Wind")), ("T", g.node(X.MaterialExpressionTime))],
                   out=F3, desc="FluffDriftRuffle"), MP.MP_WORLD_POSITION_OFFSET)
    # a creamy white, a little grey where it is matted (the look's random), the sun through it
    col = g.custom("return lerp(float3(0.78, 0.77, 0.72), float3(0.9, 0.89, 0.84), R.y);", [("R", r)], out=F3, desc="FluffDriftColour")
    g.out(col, MP.MP_BASE_COLOR)
    g.out(g.const((0.9, 0.86, 0.74)), MP.MP_SUBSURFACE_COLOR)
    g.out(g.const(0.97), MP.MP_ROUGHNESS)
    g.out(g.const(0.08), MP.MP_SPECULAR)
    return g.finish()


def build():
    if not S.eal.does_directory_exist(DEST):
        S.eal.make_directory(DEST)
    coll = S.collection()
    cloth(coll)
    fluff(coll)
    fluff_lying(coll)
    unreal.log_warning("FESTIVAL MATERIALS done")


build()
