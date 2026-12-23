"""The public spaces' one material (docs/city/public_spaces.md), committed under /Game/City (small):

  M_CityProp   every code-built prop and paving block (Private/City/CityKit.cpp): colour from the vertex colour (stored
               sRGB, linearised here), roughness in its alpha; the surface pattern from UV1 (x = kind: 1 slabs, 2 setts,
               3 boards, 4 masonry courses, 5 gravel, 6 rubber; y = slab size m) drawn over UV0 (metres on the surface);
               lamp glass glows from UV2.x x the Glow parameter (the lamps' MID, 0 by day, 1 at night), warm white or,
               by UV2.y, the glass's own colour (the weekend fair's coloured bulbs)

  M_City_Atlas the interiors' picture atlas (blender/city/interior_kit.py, slot CT_Atlas): textures/city/atlas_D.jpg
               as T_City_Atlas_D (sRGB), untinted and untiled, under /Game/City/Materials; import_city.py makes it too

  M_City_WindowIn  a town window seen from its room (blender/city, slot CT_WindowIn: the second card of B.window, facing
               in): unlit, masked (round windows), emissive only. By day a bright sky pane (paler toward the horizon a
               third of the way up, a hint of sea blue under it), dark blue at night, after the sun's height from
               SkyAtmosphereLightDirection(0) (ALyudSky's sun): global, no parameter set per frame or per building.
               import_city.py makes it too.

  M_City_WindowGlow  the wall flats' and promenade shops' lit panes (ALyudCityWindows): unlit, opaque, Color x
               Intensity (the tint's MID) shaded as a room from per-instance custom data (kind, hash, lamp strength, size,
               centre height): curtains, an open room, a kitchen's strip light, a TV's jumping blue, blinds, a shop, a
               lamp's lens. HLSL in city_night_hlsl.py (checked offline by tools/city_night/window_view.py).

  M_City_LampPool  the fake pool of light on the ground under a lamp (ALyudCityWindows' lane lamps, ALyudPublicSpaces'
               far lamps past FadeFrom..FadeTo cm from the camera): additive, unlit, Color x Intensity x a soft
               ellipse; no light component.

  M_City_NightGlow the street-door lamps' and harbour lanterns' opal bowls (CT_OpalOut) and neon (CT_Neon) of the Blender buildings
               (import_city.py): M_Academ_Flat's inputs (Color, Roughness, Metallic, Emissive) but the emission is
               DayEmissive by day and Emissive x NightGain once the sun is down, after SkyAtmosphereLightDirection(0)
               (global, no parameter set per frame).

ALyudPublicSpaces sets Glow. Run headless:
  UnrealEditor-Cmd <uproject> -run=pythonscript -script=unreal/scripts/make_city_materials.py -unattended
"""
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import make_sea_materials as S  # noqa: E402
import city_night_hlsl as NH  # noqa: E402

DEST = "/Game/City"
X = unreal
MP = unreal.MaterialProperty
F1, F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3

COMMON = r"""
struct FCityNoise
{
    float H(float2 c) { return frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453); }
    float N(float2 p)
    {
        float2 i = floor(p), f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(H(i), H(i + float2(1, 0)), f.x), lerp(H(i + float2(0, 1)), H(i + float2(1, 1)), f.x), f.y);
    }
    // metres to the nearest joint on a grid of cells c (metres), rows offset by o (fraction); the cell and the place in it (0..1)
    float Edge(float2 uv, float2 c, float o, out float2 cell, out float2 f)
    {
        float2 g = uv / c;
        g.x += o * floor(g.y);
        cell = floor(g);
        f = frac(g);
        float2 d = min(f, 1.0 - f) * c;
        return min(d.x, d.y);
    }
    // 0 on a slab, 1 in a joint of width w (metres) on a grid of cells c (metres), rows offset by o (fraction)
    float Joint(float2 uv, float2 c, float w, float o, out float2 cell)
    {
        float2 f;
        return 1.0 - smoothstep(w * 0.4, w, Edge(uv, c, o, cell, f));
    }
    // a hairline crack across a cell (f 0..1, size c metres) in about one cell of seven, by the cell's hash k
    float Crack(float2 f, float2 c, float k, float k2)
    {
        if (k < 0.86) return 0.0;
        float a = k2 * 6.2832;
        float2 n = float2(cos(a), sin(a));
        float2 p0 = float2(0.3 + 0.4 * frac(k * 13.7), 0.3 + 0.4 * frac(k * 71.3));
        float wob = (N(f * 9.0 + k * 50.0) - 0.5) * 0.06 + (N(f * 31.0 + k2 * 40.0) - 0.5) * 0.015;
        float d = abs(dot((f - p0) * c, n) + wob);
        return 1.0 - smoothstep(0.0012, 0.0035, d);
    }
};
FCityNoise Nz;
"""

# out: linear colour; in: VC (vertex colour, sRGB rgb, roughness a), K (UV1: kind, tile), UV (UV0 metres), WP (world cm)
COLOR = COMMON + r"""
float3 c = pow(saturate(VC.rgb), 2.2);
float kind = K.x, t = max(K.y, 0.05);
float2 cell = 0;
float j = 0.0, tone = 0.0;
float2 wp = WP.xy * 0.01;
// moss and grass in the joints, in clusters along the slow world noise (shade, the edges of the walk); linear colours.
// only in a joint (j > 0): a slab's or a sett's face, most of the pixels, skips the two noises
if (kind > 0.5 && kind < 1.5)        // slabs: t x t, every other row half-offset when t >= 1
{
    float2 f;
    float e = Nz.Edge(UV, float2(t, t), t >= 1.0 ? 0.0 : 0.5, cell, f);
    j = 1.0 - smoothstep(0.012 * 0.4, 0.012, e);
    float2 id = cell + floor(wp * 0.001);
    tone = Nz.H(id) - 0.5;
    c *= 1.0 + tone * 0.14;
    c *= lerp(float3(0.985, 1.0, 1.015), float3(1.04, 1.0, 0.95), Nz.H(id + 5.3));    // each slab from its own pour, mostly warm
    c *= Nz.H(id + 9.1) > 0.93 ? 1.09 : 1.0;                                            // a slab laid new
    c *= 0.955 + 0.09 * Nz.N(UV * 23.0 + id * 7.0);                                     // aggregate
    c *= 1.0 - 0.07 * smoothstep(0.55, 0.9, Nz.N(UV * 3.1 + 7.0));                      // stains
    c *= 1.0 + 0.10 * (1.0 - smoothstep(0.012, 0.035, e)) * smoothstep(0.62, 0.70, Nz.N(UV * 18.0));   // chipped arrises
    c *= 1.0 - 0.45 * Nz.Crack(f, float2(t, t), Nz.H(id + 2.7), Nz.H(id + 4.4));
    BRANCH if (j > 0.0)
    {
        float life = smoothstep(0.42, 0.78, Nz.N(wp * 0.35 + 21.0));
        float3 moss = lerp(float3(0.045, 0.07, 0.02), float3(0.10, 0.12, 0.035), Nz.N(UV * 11.0));
        c = lerp(c, lerp(c * 0.45, moss, life), j);
    }
}
else if (kind > 1.5 && kind < 2.5)   // granite setts: t x 2t, rows offset by half
{
    j = Nz.Joint(UV, float2(t * 1.6, t), 0.012, 0.5, cell);
    tone = Nz.H(cell) - 0.5;
    c *= 1.0 + tone * 0.35;
    c *= lerp(float3(0.97, 1.0, 1.03), float3(1.05, 0.99, 0.96), Nz.H(cell + 3.3));     // grey and pinkish stones
    c *= 0.9 + 0.2 * Nz.N(UV * 41.0);                                                   // the granite's grain
    BRANCH if (j > 0.0)
    {
        float life = smoothstep(0.42, 0.78, Nz.N(wp * 0.35 + 21.0));
        float3 moss = lerp(float3(0.045, 0.07, 0.02), float3(0.10, 0.12, 0.035), Nz.N(UV * 11.0));
        c = lerp(c, lerp(c * 0.4, moss, life), j);
    }
}
else if (kind > 2.5 && kind < 3.5)   // boards along x, t wide, butt joints every ~3 m staggered
{
    float2 bc;
    j = Nz.Joint(UV.yx, float2(t, 3.1), 0.008, 0.37, bc);
    tone = Nz.H(bc) - 0.5;
    float grain = Nz.N(float2(UV.x * 1.5, UV.y * 40.0)) - 0.5;
    c *= (1.0 + tone * 0.25) * (1.0 + grain * 0.18);
    c *= 1.0 - 0.6 * j;
}
else if (kind > 3.5 && kind < 4.5)   // masonry courses: t high, blocks of 2.5 t staggered
{
    j = Nz.Joint(UV, float2(t * 2.5, t), 0.01, 0.5, cell);
    tone = Nz.H(cell) - 0.5;
    c *= 1.0 + tone * 0.12;
    c *= lerp(float3(0.98, 1.0, 1.02), float3(1.03, 1.0, 0.96), Nz.H(cell + 6.1));
    c *= 1.0 - 0.4 * j;
}
else if (kind > 4.5 && kind < 5.5)   // gravel: speckle
{
    float n = Nz.N(wp * 60.0) * 0.6 + Nz.N(wp * 180.0) * 0.4;
    c *= 0.82 + 0.36 * n;
    c *= 1.0 - 0.1 * smoothstep(0.6, 0.85, Nz.N(wp * 0.7));         // tracks and damp patches
}
else if (kind > 5.5 && kind < 6.5)   // poured rubber
{
    c *= 0.92 + 0.12 * Nz.N(wp * 120.0);
}
// every surface: slow weathering in world space so repeats don't read
c *= 0.94 + 0.12 * Nz.N(wp * 0.13 + 3.0);
return c;
"""

ROUGH = COMMON + r"""
float kind = K.x, t = max(K.y, 0.05);
float2 cell = 0;
float j = 0.0, v = 0.0;
if (kind > 0.5 && kind < 1.5)
{
    j = Nz.Joint(UV, float2(t, t), 0.012, t >= 1.0 ? 0.0 : 0.5, cell);
    v = (Nz.H(cell + floor(WP.xy * 0.00001)) - 0.5) * 0.08;      // each slab its own wear
}
else if (kind > 1.5 && kind < 2.5)
{
    j = Nz.Joint(UV, float2(t * 1.6, t), 0.012, 0.5, cell);
    v = (Nz.H(cell) - 0.5) * 0.12;                                // setts: some polished by feet
}
return saturate(VC.a + 0.15 * j + v);
"""


LAMP_GLOW = r"""
float3 warm = float3(1.0, 0.72, 0.42);
float3 c = pow(saturate(VC.rgb), 2.2);
float3 own = c / max(max(c.r, c.g), max(c.b, 0.001));
return UV2.x * Glow * Strength * lerp(warm, own, saturate(UV2.y));
"""


def prop():
    g = S.Graph("M_CityProp", dest=DEST)
    vc = g.node(X.MaterialExpressionVertexColor)
    uv0 = g.node(X.MaterialExpressionTextureCoordinate, coordinate_index=0)
    uv1 = g.node(X.MaterialExpressionTextureCoordinate, coordinate_index=1)
    uv2 = g.node(X.MaterialExpressionTextureCoordinate, coordinate_index=2)
    wp = g.node(X.MaterialExpressionWorldPosition, world_position_shader_offset=S.EXCL)
    # the vertex colour with its alpha: an Append of RGB and A (a Custom input takes one pin)
    rgba = g.node(X.MaterialExpressionAppendVector)
    g.link(vc, rgba, "A", "")
    g.link(vc, rgba, "B", "A")
    col = g.custom(COLOR, [("VC", rgba), ("K", uv1), ("UV", uv0), ("WP", wp)], out=F3, desc="CityColour")
    rough = g.custom(ROUGH, [("VC", rgba), ("K", uv1), ("UV", uv0), ("WP", wp)], out=F1, desc="CityRough")
    g.out(col, MP.MP_BASE_COLOR)
    g.out(rough, MP.MP_ROUGHNESS)
    # lamp glass: warm, a glow over the base colour; Glow (0..1) x GlowStrength. UV2.y blends the warm white toward the
    # glass's own colour at full brightness (the fair's coloured bulbs, CityKit FSkin::GlowTint); 0 on every other prop
    glow = g.param("Glow", 0.0)
    strength = g.param("GlowStrength", 30.0)
    em = g.custom(LAMP_GLOW, [("UV2", uv2), ("VC", rgba), ("Glow", glow), ("Strength", strength)], out=F3, desc="LampGlow")
    g.out(em, MP.MP_EMISSIVE_COLOR)
    m = g.m
    for k in ("used_with_instanced_static_meshes",):
        try:
            m.set_editor_property(k, True)
        except Exception as e:  # noqa: BLE001
            unreal.log_warning("CITY MATERIALS %s: %s" % (k, e))
    return g.finish()


REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
ATLAS = os.path.join(REPO, "textures", "city", "atlas_D.jpg")


def atlas(dest=DEST + "/Materials"):
    """M_City_Atlas: the picture atlas on UV0 as it is, no tint, no tiling, no flip. Orientation: the kit writes
    Blender UVs with v up from the image's bottom row (v = 1 - y / 4096); the glTF export stores 1 - v, and Unreal
    samples from the top row, so the cells land upright with no flip here. Cells have 6 px of edge padding: the
    default mips are fine at room distances (a little bleed from the neighbouring cell past ~20 m)."""
    import academ_materials as AM
    tex = AM.import_image(ATLAS, dest, "T_City_Atlas_D")
    tex.set_editor_property("srgb", True)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    S.eal.save_loaded_asset(tex, False)
    return AM.build_picture(dest + "/M_City_Atlas", tex)


# out: emissive (linear). UV = UV0 (0..1 over the pane, 2..3 round; glTF stored 1 - v, so the pane's top is UV.y 0),
# L = the direction toward the sun. The stops are build_city.WINDOW_IN_DAY / WINDOW_IN_NIGHT (keep in step).
WINDOW_IN = r"""
float2 p = float2(frac(UV.x), saturate(1.0 - UV.y));
float y = p.y;
float d = Daylight >= 0.0 ? saturate(Daylight) : smoothstep(SunLo, SunHi, L.z);
float3 day = y < 0.30 ? lerp(float3(0.50, 0.66, 0.78), float3(0.93, 0.96, 0.98), y / 0.30)
           : (y < 0.42 ? lerp(float3(0.93, 0.96, 0.98), float3(1.0, 1.0, 0.98), (y - 0.30) / 0.12)
                       : lerp(float3(1.0, 1.0, 0.98), float3(0.58, 0.76, 0.98), (y - 0.42) / 0.58));
float3 night = y < 0.35 ? lerp(float3(0.008, 0.012, 0.03), float3(0.03, 0.045, 0.10), y / 0.35)
                        : lerp(float3(0.03, 0.045, 0.10), float3(0.012, 0.02, 0.055), (y - 0.35) / 0.65);
// a low sun warms the horizon band a little
float dusk = saturate(d * (1.0 - d) * 4.0) * saturate(1.0 - abs(y - 0.36) * 2.0);
day *= lerp(float3(1.0, 1.0, 1.0), float3(1.0, 0.70, 0.48), dusk);
float e = min(min(p.x, 1.0 - p.x), min(p.y, 1.0 - p.y));
float frame = lerp(0.12, 1.0, smoothstep(Frame * 0.6, Frame, e));
return lerp(night * NightIntensity, day * DayIntensity, d) * frame;
"""

WINDOW_IN_MASK = r"""
float2 p = frac(UV);
return UV.x > 1.5 ? (distance(p, float2(0.5, 0.5)) < 0.5 ? 1.0 : 0.0) : 1.0;
"""


# ------------------------------------------------------------------------------------------------ M_City_Surface
# The town's textured walls, roofs and terrace concrete (docs/city_buildings.md "Weathering"): the Academgorodok master's
# inputs (BaseColor x Tint, Normal, Mask: R roughness, G AO; the world-aligned streak mask GrimeMask) plus weathering a
# flythrough reads from above and from the street, all from the world position, nothing per frame:
#   macro   two slow world noises (~5 m and ~20 m) so a 2 m texture tile never repeats across a slab or a roof
#   house   a per-building tone (hash of the actor's position): one block a shade warmer, the next a shade cooler
#   base    a damp, greenish splash band with a ragged top along the wall's foot (height over the actor's origin =
#           the plot's front point on the ground; Weather.x = 1 for buildings, 0 for the world's terrace concrete)
#   top     on faces looking up (roofs, terraces, sills, decks): tar and fresh-concrete repair patches, rings where
#           puddles dried (Weather.y = how much), clusters of lichen dots only past 0.7 (slots that are never indoors:
#           bitumen roofs 1, gravel 0.9; concrete and paving 0.5, as lobby stairs and floors use them too)
#   under   soffits and undersides a little sooty (pilotis, canopies, balconies seen from below)
#   tiles   Weather.z > 0: a grout grid of that size (m) on UV0 metres with a tone per tile (the glazed tile slots)
#   Weather.w scales the macro and house tones (0 = off).
#   (and a tiling breaker: the texture sampled a second time turned and scaled, faded in over ~3 m world blotches)
# Far off, the blocks whose features fall under a pixel fade to their mean over 1-1.25 x a start depth (Z = PixelDepth)
# and are skipped past it; nearer pixels get exactly the full blocks (tools/city/surface_fade_equiv.py proves both).
# A pixel at 1080p and 90 degrees spans depth x 2 tan(45) / 1920 = depth / 960, so a feature of size L m is under a
# pixel from L x 960 m:
#   lichen dots   N(w x 7): cells 1/7 = 0.143 m -> 137 m; started at 250 m (0.57 px), gone at 312 m
#   glazed tiles  cells Wx.z (CT_Tile 0.15 m) -> 144 m, grout lines 2.5-5.5 mm far sooner; from max(250, 960 Wx.z) m
#   dried rings   F(w x 0.7): coarsest octave cells 1.43 m -> 1371 m, gone at 1714 m
# Not faded: they stay over a pixel in any view of the town (cells: tiling breaker 3.3 m -> 3.2 km, macro tones 5.6 m
# (14 m down walls) and 22 m, repairs F(w x 0.33) 3 m -> 2.9 km, their tar/concrete pick 17 m, the house tone (one per
# building), the foot band's ragged top (a 0.3-1.6 m band, its fine octave only on its edge)).
# The means: the grout's share of a tile of size a is exactly 0.016 / a - 6.58e-5 / a^2 (min distance to an edge m
# uniform near the edge: P(m < t) = 4 t / a - 4 t^2 / a^2; the grout's 1 - smoothstep(2.5 mm, 5.5 mm, m) is a
# Beta(2, 2) over 3 mm: E[t] = 4 mm, E[t^2] = 16.45e-6); the tiles' tone 1 + (E[H] - 0.5) x 0.14 = 0.99995 is left at 1;
# the rest sampled from the hash itself over 40 M random points (tools/city/surface_fade_equiv.py means).
SURFACE_FADE = {
    "PX": "960.0", "FADE_NEAR": "250.0", "FADE_RING": "1371.0",
    "GROUT_A": "0.016", "GROUT_B": "6.58e-5",
    "RING_MEAN": "0.221214", "DOTS_MEAN": "0.120163", "LICHEN_MEAN": "(0.121806, 0.138352, 0.067810)",
}
# Out: rgb = linear base colour, a = roughness offset. In: D, D2 (the texture and its turned second look, linear), Tint, G (GrimeMask.R), GA (GrimeAmount),
# GC (GrimeColour), WP (world cm), AP (actor cm), VN (vertex normal WS), UV (UV0 raw), Wx (Weather), Z (pixel depth cm).
SURFACE = (r"""
struct FCitySurf
{
    // Hoskins' hash: steady at large coordinates (no sin of big numbers)
    float H(float2 p) { float3 q = frac(float3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
    float N(float2 p)
    {
        float2 i = floor(p), f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(H(i), H(i + float2(1, 0)), f.x), lerp(H(i + float2(0, 1)), H(i + float2(1, 1)), f.x), f.y);
    }
    float F(float2 p) { return N(p) * 0.5 + N(p * 2.03 + 17.0) * 0.3 + N(p * 4.01 + 31.0) * 0.2; }
    // a block's distance fade: 1 to s metres of pixel depth, 0 from 1.25 s (its finest features under a pixel)
    float Fade(float z, float s) { return saturate((1.25 * s - z) / (0.25 * s)); }
};
FCitySurf Sf;
float r = 0.0;
// pixel depth, m: a block whose features fall under a pixel fades to its mean there (FADE_* below) and is skipped
float zm = Z * 0.01;
float3 w = WP * 0.01;
w.xy -= floor(w.xy / 4096.0) * 4096.0;            // a seam every 4 km keeps the noise precise
float up = VN.z;
float wall = 1.0 - abs(up);
float top = smoothstep(0.6, 0.9, up);
float under = smoothstep(0.5, 0.9, -up);
float2 along = float2(w.x + w.y, w.z);             // on a wall: along it, up it
float2 plane = lerp(along, w.xy, top);
// Each block below is skipped (a coherent branch: one surface, one slot) exactly where it would add nothing: Weather's
// zeros (the interiors' slots pay for none of it), walls skip the faces-up block, roofs and walls over ~1.6 m the foot's.
// tiling breaker: a second look at the texture (turned, 0.73 x) faded in by a slow world noise
float3 c = D * Tint.rgb;
BRANCH if (Wx.w > 0.0)
    c = lerp(D, D2, smoothstep(0.35, 0.65, Sf.N(plane * 0.3 + 7.7)) * saturate(Wx.w)) * Tint.rgb;
// streaks (the Academgorodok master's grime), walls only
c = lerp(c, c * GC.rgb, saturate(G * wall * GA));
BRANCH if (Wx.w != 0.0)
{
    // macro tone
    float m1 = Sf.F(plane * float2(0.18, lerp(0.07, 0.18, top)) + 2.0);   // on walls stretched down: rain-washed bands
    float m2 = Sf.N(plane * 0.045 + 5.3);
    c *= 1.0 + ((m1 - 0.5) * 0.22 + (m2 - 0.5) * 0.10) * Wx.w;
    r += (m1 - 0.5) * 0.10 * Wx.w;
    // house tone
    float2 hc = floor(AP.xy * 0.01) + 0.5;
    float hb = Sf.H(hc), hw = Sf.H(hc + 13.7);
    c *= (1.0 + (hb - 0.5) * 0.10 * Wx.w) * lerp(float3(1.0, 1.0, 1.0), lerp(float3(0.975, 1.0, 1.035), float3(1.035, 1.0, 0.955), hw), Wx.w);
}
// glazed tiles; far off the grout's mean share and the tiles' mean tone (1)
if (Wx.z > 0.001)
{
    float ft = Sf.Fade(zm, max(%(FADE_NEAR)s, Wx.z * %(PX)s));
    float3 cn = c;
    float rn = r;
    BRANCH if (ft > 0.0)
    {
        float2 g = UV / Wx.z, f = frac(g);
        float2 d = min(f, 1.0 - f) * Wx.z;
        float j = 1.0 - smoothstep(0.0025, 0.0055, min(d.x, d.y));
        cn *= 1.0 + (Sf.H(floor(g) + 3.1) - 0.5) * 0.14;
        cn = lerp(cn, float3(0.30, 0.29, 0.27), j * 0.85);
        rn += j * 0.55;
    }
    if (ft < 1.0)
    {
        float j = %(GROUT_A)s / Wx.z - %(GROUT_B)s / (Wx.z * Wx.z);
        float3 cf = lerp(c, float3(0.30, 0.29, 0.27), j * 0.85);
        float rf = r + j * 0.55;
        cn = lerp(cf, cn, ft);
        rn = lerp(rf, rn, ft);
    }
    c = cn;
    r = rn;
}
// the foot of the wall: splash and damp (rag < 0.33: nothing of it from 1.63 m up, nor 0.6 m under the origin)
float h = (WP.z - AP.z) * 0.01;
BRANCH if (Wx.x != 0.0 && wall != 0.0 && h > -0.6 && h < 1.63)
{
    float rag = Sf.N(float2((w.x + w.y) * 2.3, 0.5)) * 0.25 + Sf.N(float2((w.x + w.y) * 9.0, 4.5)) * 0.08;
    float band = (1.0 - smoothstep(0.22 + rag, 0.32 + rag, h)) * smoothstep(-0.6, -0.4, h) * wall * Wx.x;
    c = lerp(c, c * float3(0.64, 0.64, 0.59), band * 0.75);   // neutral: a ground-floor room reads it as a scuffed skirting
    float damp = (1.0 - smoothstep(0.6, 1.3 + rag, h)) * smoothstep(-0.6, -0.4, h) * wall * Wx.x;
    c *= 1.0 - 0.06 * damp;
    r += band * 0.06;
}
// faces looking up: repair patches, dried puddles, lichen (none on a wall, none where Weather.y is 0)
float t = top * Wx.y;
BRANCH if (t != 0.0)
{
    float pn = Sf.F(w.xy * 0.33 + 11.0);
    float mend = smoothstep(0.615, 0.63, pn);
    float fresh = smoothstep(0.48, 0.52, Sf.N(w.xy * 0.06 + 61.0));     // tar (dark, smoother) or new concrete (paler), by district
    c = lerp(c, c * lerp(float3(0.55, 0.55, 0.56), float3(1.12, 1.11, 1.08), fresh), mend * t);
    r += mend * t * lerp(-0.18, -0.04, fresh);
    float fr = Sf.Fade(zm, %(FADE_RING)s);
    float ring = %(RING_MEAN)s;
    BRANCH if (fr > 0.0)
    {
        float st = Sf.F(w.xy * 0.7 + 3.0);
        float rg = smoothstep(0.50, 0.56, st) * (1.0 - smoothstep(0.58, 0.66, st));
        ring = fr < 1.0 ? lerp(ring, rg, fr) : rg;
    }
    c *= 1.0 - 0.14 * ring * t;
    BRANCH if (Wx.y > 0.7)                                          // lichen only where Weather.y > 0.7 (outdoor-only slots)
    {
        float clus = smoothstep(0.62, 0.86, Sf.N(w.xy * 0.22 + 40.0));
        // the dots (and their colours) far off: their mean share and mean colour in the clusters
        float fl = Sf.Fade(zm, %(FADE_NEAR)s);
        float3 cn = c;
        float rn = r;
        BRANCH if (fl > 0.0)
        {
            float dots = smoothstep(0.74, 0.80, Sf.N(w.xy * 7.0 + 2.0));
            float3 lichen = lerp(float3(0.22, 0.23, 0.13), float3(0.07, 0.09, 0.035), Sf.H(floor(w.xy * 7.0 + 2.0)));
            float lk = clus * dots * top * saturate((Wx.y - 0.7) * 4.0);
            cn = lerp(c, lichen, lk * 0.5);
            rn = r + lk * 0.08;
        }
        if (fl < 1.0)
        {
            float lk = clus * %(DOTS_MEAN)s * top * saturate((Wx.y - 0.7) * 4.0);
            cn = lerp(lerp(c, float3%(LICHEN_MEAN)s, lk * 0.5), cn, fl);
            rn = lerp(r + lk * 0.08, rn, fl);
        }
        c = cn;
        r = rn;
    }
}
// undersides
c *= 1.0 - 0.16 * under;
return float4(max(c, 0.0), r);
""" % SURFACE_FADE)


def city_surface(dest=DEST + "/Materials"):
    """M_City_Surface (see SURFACE above): the parameters of M_Academ_Master (BaseColor, Normal, Mask, Tint, Tiling,
    RoughnessScale, AOStrength, NormalStrength, GrimeMask, GrimeTileCm, GrimeAmount, GrimeColour, Metallic, Specular)
    so the same instance settings work, plus Weather (vector: base band, top weathering, tile grid m, macro/house
    tones). Needs the Academgorodok's textures (import_academgorodok.sh): their defaults are taken from there."""
    import academ_materials as AM
    tex = "/Game/Academgorodok/Materials/Textures/T_Academ_"
    for n in ("concrete_D", "concrete_N", "concrete_R", "GrimeMask"):
        if not S.eal.does_asset_exist(tex + n):
            raise RuntimeError("M_City_Surface: %s%s is missing (run import_academgorodok.sh import first)" % (tex, n))
    if not S.eal.does_directory_exist(dest):
        S.eal.make_directory(dest)
    g = _InPlace(AM.master(dest + "/M_City_Surface"))
    uv0 = g.node(X.MaterialExpressionTextureCoordinate, coordinate_index=0)
    uv = g.mul(uv0, g.param("Tiling", 1.0))
    T2 = X.MaterialExpressionTextureSampleParameter2D
    d = g.node(T2, parameter_name="BaseColor", texture=unreal.load_asset(tex + "concrete_D"),
               sampler_type=X.MaterialSamplerType.SAMPLERTYPE_COLOR)
    d2 = g.node(T2, parameter_name="BaseColor", texture=unreal.load_asset(tex + "concrete_D"),
                sampler_type=X.MaterialSamplerType.SAMPLERTYPE_COLOR)
    turned = g.node(X.MaterialExpressionComponentMask, r=True, g=True, b=False, a=False)
    g.link(uv, turned)
    swz = g.custom("return float2(UV.y * 0.73 + 0.37, UV.x * 0.73 + 0.11);", [("UV", turned)],
                   out=unreal.CustomMaterialOutputType.CMOT_FLOAT2, desc="TurnedUV")
    g.link(swz, d2, "UVs")
    n = g.node(T2, parameter_name="Normal", texture=unreal.load_asset(tex + "concrete_N"),
               sampler_type=X.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    r = g.node(T2, parameter_name="Mask", texture=unreal.load_asset(tex + "concrete_R"),
               sampler_type=X.MaterialSamplerType.SAMPLERTYPE_MASKS)
    for t in (d, n, r):
        g.link(uv, t, "UVs")
    wp = g.node(X.MaterialExpressionWorldPosition, world_position_shader_offset=S.EXCL)
    ap = g.node(X.MaterialExpressionActorPositionWS)
    vn = g.node(X.MaterialExpressionVertexNormalWS)
    # the streak mask, world-aligned as in M_Academ_Master: U along the wall (x + y), V down the height
    wx = g.node(X.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False)
    wy = g.node(X.MaterialExpressionComponentMask, r=False, g=True, b=False, a=False)
    wz = g.node(X.MaterialExpressionComponentMask, r=False, g=False, b=True, a=False)
    for cm in (wx, wy, wz):
        g.link(wp, cm)
    gu = g.add(wx, wy)
    gv = g.mul(wz, g.const(-1.0))
    guv = g.op(X.MaterialExpressionAppendVector, gu, gv)
    guv2 = g.op(X.MaterialExpressionDivide, guv, g.param("GrimeTileCm", 400.0))
    gm = g.node(T2, parameter_name="GrimeMask", texture=unreal.load_asset(tex + "GrimeMask"),
                sampler_type=X.MaterialSamplerType.SAMPLERTYPE_MASKS)
    g.link(guv2, gm, "UVs")
    out = g.custom(SURFACE, [("D", (d, "RGB")), ("D2", (d2, "RGB")), ("Tint", g.vparam("Tint", (1, 1, 1, 1))), ("G", (gm, "R")),
                             ("GA", g.param("GrimeAmount", 0.0)), ("GC", g.vparam("GrimeColour", (0.22, 0.2, 0.17, 1))),
                             ("WP", wp), ("AP", ap), ("VN", vn), ("UV", uv0),
                             ("Wx", g.vparam("Weather", (1.0, 0.5, 0.0, 1.0))), ("Z", g.node(X.MaterialExpressionPixelDepth))],
                   out=unreal.CustomMaterialOutputType.CMOT_FLOAT4, desc="CitySurface")
    base = g.node(X.MaterialExpressionComponentMask, r=True, g=True, b=True, a=False)
    g.link(out, base)
    roff = g.node(X.MaterialExpressionComponentMask, r=False, g=False, b=False, a=True)
    g.link(out, roff)
    g.out(base, MP.MP_BASE_COLOR)
    rough = g.node(X.MaterialExpressionSaturate)
    g.link(g.add(g.mul(r, g.param("RoughnessScale", 1.0), a_pin="R"), roff), rough)
    g.out(rough, MP.MP_ROUGHNESS)
    ao = g.node(X.MaterialExpressionLinearInterpolate)
    g.link(g.const(1.0), ao, "A")
    g.link(r, ao, "B", "G")
    g.link(g.param("AOStrength", 0.5), ao, "Alpha")
    g.out(ao, MP.MP_AMBIENT_OCCLUSION)
    nl = g.node(X.MaterialExpressionLinearInterpolate)
    g.link(g.const((0.0, 0.0, 1.0)), nl, "A")
    g.link(n, nl, "B", "RGB")
    g.link(g.param("NormalStrength", 1.0), nl, "Alpha")
    g.out(nl, MP.MP_NORMAL)
    g.out(g.param("Metallic", 0.0), MP.MP_METALLIC)
    g.out(g.param("Specular", 0.5), MP.MP_SPECULAR)
    AM.finish(g.m)
    return g.m


# The town's own weathering per slot of blender/city/citymats.py: Weather = (base band, top weathering, tile grid m,
# tones). Slots not listed: (1, 0.3, 0, 1). The world's terrace concrete (tools/city_mesh.py) has no base band (its
# meshes are chunks of the whole map, not one building on its ground).
SURFACE_WEATHER = {
    "CT_Roof": (1.0, 1.0, 0.0, 1.0), "CT_Gravel": (1.0, 0.9, 0.0, 1.0), "CT_Paving": (1.0, 0.5, 0.0, 1.0),
    "CT_Concrete": (1.0, 0.5, 0.0, 1.0), "CT_ConcreteDark": (1.0, 0.5, 0.0, 1.0), "CT_ConcreteWhite": (1.0, 0.4, 0.0, 1.0),
    "CT_Tile": (1.0, 0.1, 0.15, 0.6), "CT_Wood": (0.6, 0.0, 0.0, 0.8),
    "CT_Door": (0.0, 0.2, 0.0, 0.5), "CT_Interior": (0.0, 0.0, 0.0, 0.0), "CT_Floor": (0.0, 0.0, 0.0, 0.3),
    "CT_WoodLight": (0.0, 0.0, 0.0, 0.3), "CT_Atlas": (0.0, 0.0, 0.0, 0.0),
}
WORLD_SURFACES = {   # glTF material of tools/city_mesh.py -> (texture set, Tint (linear x texture), roughness, Weather)
    "City_Concrete": ("concrete", (1.033, 1.0, 0.933), 0.92, (0.0, 0.9, 0.0, 1.0)),
    "City_ConcreteDark": ("concrete", (0.70, 0.683, 0.65), 0.95, (0.0, 0.9, 0.0, 1.0)),
    "City_Asphalt": ("asphalt", (0.5, 0.5, 0.5), 0.9, (0.0, 1.0, 0.0, 1.0)),
}


def surface_weather(slot):
    return SURFACE_WEATHER.get(slot, (1.0, 0.3, 0.0, 1.0))


def world_surfaces(dest=DEST + "/Materials", world="/Game/Scene01/World"):
    """MI_CW_<name> on M_City_Surface for the terrace walls, stairs, seawall and lanes of tools/city_mesh.py, and
    each mesh under `world` (import_world.py's) pointed at them in place of Interchange's plain glTF materials.
    Their UV0 is already in texture tiles (Tiling 1). Safe to rerun; returns the number of slots changed."""
    import academ_materials as AM
    parent = unreal.load_asset(dest + "/M_City_Surface") if S.eal.does_asset_exist(dest + "/M_City_Surface") else None
    if parent is None:
        parent = city_surface(dest)
    tex = "/Game/Academgorodok/Materials/Textures/T_Academ_"
    mis = {}
    for name, (tset, tint, rough, wx) in WORLD_SURFACES.items():
        if not S.eal.does_asset_exist(tex + tset + "_D"):
            unreal.log_warning("CITY MATERIALS no %s%s_D: %s keeps its glTF material" % (tex, tset, name))
            continue
        mi = AM.instance("%s/MI_CW_%s" % (dest, name.split("_", 1)[1]), parent)
        AM._set(mi, "t", "BaseColor", unreal.load_asset(tex + tset + "_D"))
        AM._set(mi, "t", "Normal", unreal.load_asset(tex + tset + "_N"))
        AM._set(mi, "t", "Mask", unreal.load_asset(tex + tset + "_R"))
        AM._set(mi, "v", "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1))
        AM._set(mi, "s", "Tiling", 1.0)
        AM._set(mi, "s", "RoughnessScale", rough / 0.9)
        AM._set(mi, "s", "AOStrength", 0.5)
        AM._set(mi, "s", "GrimeAmount", 0.3)
        AM._set(mi, "v", "Weather", unreal.LinearColor(*wx))
        unreal.MaterialEditingLibrary.update_material_instance(mi)
        S.eal.save_loaded_asset(mi, False)
        mis[name] = mi
    changed = 0
    if not mis or not S.eal.does_directory_exist(world):
        return changed
    for path in S.eal.list_assets(world, True):
        sm = S.eal.load_asset(path)
        if not isinstance(sm, unreal.StaticMesh):
            continue
        hit = False
        for i, sl in enumerate(sm.get_editor_property("static_materials")):
            key = str(sl.material_slot_name)
            mi = mis.get(key) or next((mis[k] for k in sorted(mis, key=len, reverse=True) if key.startswith(k + "_")
                                       or key == k), None)
            if mi is not None:
                sm.set_material(i, mi)
                hit = True
                changed += 1
        if hit:
            S.eal.save_loaded_asset(sm, False)
    unreal.log_warning("CITY MATERIALS world: %d slots on M_City_Surface" % changed)
    return changed


class _InPlace(S.Graph):
    """S.Graph's helpers on a material emptied in place (academ_materials.master): meshes and instances that
    already point at it stay valid on a re-run."""

    def __init__(self, m):  # noqa: D401  (no super(): it would delete and recreate the asset)
        self.m = m
        self.y = 0


def window_in(dest=DEST + "/Materials"):
    """M_City_WindowIn (see the module doc). Emissive levels are parameters: DayIntensity (default 3: under the club-tuned manual exposure indoors 8 and up already clip to a white sheet; at
    3 the pale sky gradient still reads as a bright window) and NightIntensity; Daylight >= 0 overrides the sun (tests).
    The emission lights nothing: ALyudCityBuilding keeps its Windows component out of Lumen and the distance fields."""
    import academ_materials as AM
    if not S.eal.does_directory_exist(dest):
        S.eal.make_directory(dest)
    g = _InPlace(AM.master(dest + "/M_City_WindowIn"))
    uv0 = g.node(X.MaterialExpressionTextureCoordinate, coordinate_index=0)
    sun = g.node(X.MaterialExpressionSkyAtmosphereLightDirection, light_index=0)
    col = g.custom(WINDOW_IN, [("UV", uv0), ("L", sun), ("DayIntensity", g.param("DayIntensity", 3.0)),
                               ("NightIntensity", g.param("NightIntensity", 4.0)), ("Daylight", g.param("Daylight", -1.0)),
                               ("SunLo", g.param("SunLo", -0.05)), ("SunHi", g.param("SunHi", 0.10)),
                               ("Frame", g.param("Frame", 0.018))], out=F3, desc="WindowIn")
    mask = g.custom(WINDOW_IN_MASK, [("UV", uv0)], out=F1, desc="RoundCut")
    g.out(col, MP.MP_EMISSIVE_COLOR)
    g.out(mask, MP.MP_OPACITY_MASK)
    m = g.m
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("opacity_mask_clip_value", 0.5)
    m.set_editor_property("two_sided", False)
    AM.set_usage(m)
    return g.finish()


def window_glow(dest=DEST + "/Materials"):
    """M_City_WindowGlow (see the module doc). Emptied in place on a re-run, so ALyudCityWindows' MIDs stay valid."""
    import academ_materials as AM
    if not S.eal.does_directory_exist(dest):
        S.eal.make_directory(dest)
    g = _InPlace(AM.master(dest + "/M_City_WindowGlow"))
    uv0 = g.node(X.MaterialExpressionTextureCoordinate, coordinate_index=0)
    cd = [g.node(X.MaterialExpressionPerInstanceCustomData, data_index=i) for i in range(6)]
    wp = g.node(X.MaterialExpressionWorldPosition, world_position_shader_offset=S.EXCL)
    t = g.node(X.MaterialExpressionTime)
    col = g.custom(NH.WINDOW_GLOW, [("UV", uv0), ("Kind", cd[0]), ("Hash", cd[1]), ("Level", cd[2]), ("Wm", cd[3]),
                                    ("Hm", cd[4]), ("Cz", cd[5]), ("WP", wp), ("T", t),
                                    ("Col", (g.vparam("Color", (1.0, 0.58, 0.24, 1.0)), "RGB")),
                                    ("Int", g.param("Intensity", 3.2))], out=F3, desc="WindowGlow")
    g.out(col, MP.MP_EMISSIVE_COLOR)
    m = g.m
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    m.set_editor_property("two_sided", False)
    AM.set_usage(m)
    return g.finish()


def lamp_pool(dest=DEST + "/Materials"):
    """M_City_LampPool (see the module doc): additive, unlit, no depth write; it lights nothing."""
    import academ_materials as AM
    if not S.eal.does_directory_exist(dest):
        S.eal.make_directory(dest)
    g = _InPlace(AM.master(dest + "/M_City_LampPool"))
    uv0 = g.node(X.MaterialExpressionTextureCoordinate, coordinate_index=0)
    wp = g.node(X.MaterialExpressionWorldPosition, world_position_shader_offset=S.EXCL)
    cam = g.node(X.MaterialExpressionCameraPositionWS)
    col = g.custom(NH.LAMP_POOL, [("UV", uv0), ("Col", (g.vparam("Color", (1.0, 0.72, 0.42, 1.0)), "RGB")),
                                  ("Int", g.param("Intensity", 0.55)), ("WP", wp), ("Cam", cam),
                                  ("FadeFrom", g.param("FadeFrom", 0.0)), ("FadeTo", g.param("FadeTo", 0.0))],
                   out=F3, desc="LampPool")
    g.out(col, MP.MP_EMISSIVE_COLOR)
    m = g.m
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    m.set_editor_property("two_sided", False)
    AM.set_usage(m)
    return g.finish()


def night_glow(dest=DEST + "/Materials"):
    """M_City_NightGlow (see the module doc): lit, opaque; the parameters of M_Academ_Flat (Color, Roughness, Metallic,
    Emissive) so import_city.py sets it the same way, plus DayEmissive (an opal bowl by day is pale glass, not a lamp)
    and NightGain (Emissive x NightGain once the sun is down); import_city.NIGHT_GLOW_SLOTS sets both per slot."""
    import academ_materials as AM
    if not S.eal.does_directory_exist(dest):
        S.eal.make_directory(dest)
    g = _InPlace(AM.master(dest + "/M_City_NightGlow"))
    sun = g.node(X.MaterialExpressionSkyAtmosphereLightDirection, light_index=0)
    color = g.vparam("Color", (0.9, 0.88, 0.82, 1.0))
    emis = g.custom(NIGHT_GLOW, [("L", sun), ("Col", (color, "RGB")), ("Emissive", g.param("Emissive", 3.0)),
                                 ("DayEmissive", g.param("DayEmissive", 0.6)), ("NightGain", g.param("NightGain", 1.6))],
                    out=F3, desc="NightGlow")
    g.out(color, MP.MP_BASE_COLOR, "RGB")
    g.out(g.param("Roughness", 0.5), MP.MP_ROUGHNESS)
    g.out(g.param("Metallic", 0.0), MP.MP_METALLIC)
    g.out(emis, MP.MP_EMISSIVE_COLOR)
    m = g.m
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    AM.set_usage(m)
    return g.finish()


# the sun's height from its direction: by day (sun 6 degrees up) DayEmissive, from the sun 2 degrees under the horizon
# Emissive x NightGain; the colour is the glass's own (warm opal, the neon's tube)
NIGHT_GLOW = r"""
float night = 1.0 - smoothstep(-0.035, 0.10, L.z);
float k = lerp(DayEmissive, Emissive * NightGain, night);
return Col * k;
"""


def build():
    if not S.eal.does_directory_exist(DEST):
        S.eal.make_directory(DEST)
    prop()
    atlas()
    window_in()
    window_glow()
    lamp_pool()
    night_glow()
    unreal.log_warning("CITY MATERIALS done")


if __name__ == "__main__":
    build()
