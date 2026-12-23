"""The sea railway's halts weathered (docs/railway.md "The halts", weathering): the Custom-node HLSL that
M_RL_Weather / M_RL_WeatherTex run (unreal/scripts/make_railway_materials.py), kept here without `unreal` so the check
(tools/railsim/weather_check.py, through tools/hlslcxx) and the Blender port (blender/railway/halt_preview.py) read the
same numbers.

Vertex colour (white = untouched, so a mesh without colours looks as it did; ALyudRailTrack::BuildHalt and
blender/railway/rail_kit.py paint it):
  R  shade: grime and the baked shade (1 clean .. ~0.5 dark: under the railing, at the posts' feet, the deck's corners)
  G  1 - rust/salt streaks (under the fixings, the lamp brackets, the posts' heads; streaked down the face here)
  B  1 - wear (paint chipped or worn through to Bare: the platform's edge, the shades' rims, the board's corners)
  A  1 - deposits on the faces looking up (gulls on the railing's top, the lamps' caps, the shelter's roof)
World position (cm), no vertex data:
  Opt.x  Wet: the piles' and the braces' tide marks from MPC Tide (x water now, z the wet line, world cm): a pale salt
         line over the splash zone, dark wet timber, green weed down to the water, mussel-dark under it
  Opt.y  Walk: the deck's boards worn pale where people wait (a lane 0.4..1.7 m from the edge, patchy along), a white
         edge line scuffed, grime along the railing's foot (Deck: x = the line's world Y, y = the edge, z = the width, cm)
  Opt.z  the chips' size, cm
Out: rgb colour, a roughness.
"""

WEATHER = r"""
struct RW
{
    float h(float2 p) { p = frac(p * float2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return frac((p.x + p.y) * p.x); }
    float vn(float2 p)
    {
        float2 i = floor(p);
        float2 f = frac(p);
        float2 u = f * f * (3.0 - 2.0 * f);
        float a = h(i), b = h(i + float2(1.0, 0.0)), c = h(i + float2(0.0, 1.0)), d = h(i + float2(1.0, 1.0));
        return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
    }
};
RW W;
float3 n = normalize(N);
float3 an = abs(n);
// the face's own 2D frame: u across it (horizontal), v up it (z) on walls, the plan on tops
float up = saturate((n.z - 0.55) * 3.0);
float u = an.x > an.y ? Wp.y : Wp.x;
float2 pw = an.z > 0.7 ? Wp.xy : float2(u, Wp.z);
float3 col = Base;
float rough = Rough;
// R: grime and shade
col *= saturate(VC.r);
// G: rust and salt running down from the fixings (thin streaks, patchy along the face)
// (each channel's noise only where the vertex colour asks for it: white is most of the halt, and there each block
// below gives exactly what it was given, so skipping it changes no pixel)
float rust = 1.0 - VC.g;
if (rust > 0.0)
{
    float st = W.vn(float2(u * 0.2, Wp.z * 0.01)) * 0.7 + W.vn(float2(u * 0.65, Wp.z * 0.03)) * 0.3;
    float patch = smoothstep(0.3, 0.7, W.vn(float2(u * 0.025, 7.0)));
    float streak = saturate(rust * (0.2 + 1.1 * smoothstep(0.45, 0.8, st) * patch) * (1.0 - up * 0.6));
    col = lerp(col, Rust, streak * 0.85);
    rough = lerp(rough, 0.9, streak * 0.6);
}
// B: paint chipped to what is under it
float wear = 1.0 - VC.b;
if (wear >= 0.01)
{
    float cs = max(Opt.z, 0.3);
    float cn = W.vn(pw / cs) * 0.6 + W.vn(pw / (cs * 0.37) + 17.0) * 0.4;
    float chip = smoothstep(1.03 - wear, 1.08 - wear, cn);
    float halo = smoothstep(0.98 - wear, 1.03 - wear, cn);
    col = lerp(col, Rust, halo * 0.45);
    col = lerp(col, Bare, chip);
    rough = lerp(rough, 0.88, chip);
}
// A: droppings and salt crust on what looks up
if (VC.a < 1.0)
{
    float dep = (1.0 - VC.a) * up;
    float2 cell = floor(Wp.xy / 7.0);
    float2 cf = frac(Wp.xy / 7.0) - 0.5;
    float2 off = float2(W.h(cell + 3.1), W.h(cell + 7.7)) - 0.5;
    float rr = 0.15 + 0.27 * W.h(cell + 11.3);
    float spot = (1.0 - smoothstep(rr * 0.6, rr, length(cf - off * 0.5))) * step(1.0 - dep * 0.85, W.h(cell));
    float haze = dep * 0.22 * W.vn(Wp.xy * 0.08);
    // and their runs down the sides under a perch (thin, patchy)
    float drip = (1.0 - VC.a) * (1.0 - up) * (1.0 - an.z) * smoothstep(0.7, 0.85, W.vn(float2(u * 0.3, Wp.z * 0.02)))
               * smoothstep(0.55, 0.75, W.vn(float2(u * 0.04, 3.0))) * 0.75;
    col = lerp(col, float3(0.80, 0.79, 0.74), saturate(spot + haze + drip));
    rough = lerp(rough, 0.7, spot);
}
// the deck: worn lanes where people wait, the railing's foot grimy, the white line scuffed
if (Opt.y > 0.5)
{
    float d = abs(Wp.y - Deck.x) - Deck.y;
    float lane = smoothstep(30.0, 60.0, d) * (1.0 - smoothstep(120.0, 175.0, d));
    float pn = W.vn(float2(Wp.x / 160.0, d / 70.0)) * 0.7 + W.vn(float2(Wp.x / 37.0, d / 23.0)) * 0.3;
    float worn = lane * smoothstep(0.32, 0.72, pn);
    float lum = dot(col, float3(0.3, 0.59, 0.11));
    col = lerp(col, lerp(col, float3(lum, lum, lum) * 1.5 + 0.035, 0.8), worn * 0.85);
    rough = lerp(rough, 0.95, worn * 0.5);
    float back = smoothstep(Deck.z - 75.0, Deck.z - 10.0, d);
    float bn = W.vn(float2(Wp.x / 25.0, d / 12.0));
    col *= lerp(1.0, 0.45 + 0.2 * bn, back);
    float edge = 1.0 - smoothstep(6.0, 28.0, d);
    col *= lerp(1.0, 0.82, edge * W.vn(float2(Wp.x / 11.0, 3.0)));
}
// the piles: the tide's marks
if (Opt.x > 0.5)
{
    float z = Wp.z;
    float water = Tide.x;
    float top = max(Tide.z, water) + 22.0;
    float lap = 5.0 * W.vn(float2(Wp.x * 0.02 + Wp.y * 0.03, 1.0)) + 3.0 * sin(Wp.x * 0.05 + Wp.y * 0.07);
    float wet = 1.0 - smoothstep(top + lap - 6.0, top + lap + 4.0, z);
    float zs = (z - (top + lap + 10.0)) / 7.0;
    float salt = exp(-zs * zs) * 0.45 * W.vn(float2(u * 0.2, z * 0.05));
    col = lerp(col, float3(0.62, 0.61, 0.56), salt);
    col *= lerp(1.0, 0.55, wet);
    rough = lerp(rough, 0.28, wet * (1.0 - smoothstep(water + 15.0, top, z)));
    float wn = W.vn(float2(u * 0.12, z * 0.08)) * 0.6 + W.vn(float2(u * 0.4, z * 0.25)) * 0.4;
    float weed = (1.0 - smoothstep(top - 25.0 + lap, top - 5.0 + lap, z)) * smoothstep(0.3, 0.6, wn);
    col = lerp(col, float3(0.035, 0.075, 0.025), weed * 0.85);
    rough = lerp(rough, 0.35, weed);
    float under = 1.0 - smoothstep(water - 25.0, water - 5.0, z);
    float2 bc = floor(float2(u, z) / 2.5);
    float barn = step(0.72, W.h(bc)) * under;
    col = lerp(col, float3(0.05, 0.05, 0.045), under * 0.7);
    col = lerp(col, float3(0.42, 0.40, 0.36), barn * 0.6);
}
return float4(col, saturate(rough));
"""

# the inputs, in order (name, HLSL type): the material wires these, the check declares them
INPUTS = [("Base", "float3"), ("Rough", "float"), ("VC", "float4"), ("Wp", "float3"), ("N", "float3"), ("Tide", "float4"),
          ("Rust", "float3"), ("Bare", "float3"), ("Opt", "float4"), ("Deck", "float4")]
