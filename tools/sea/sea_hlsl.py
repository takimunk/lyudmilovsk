"""HLSL for the sea's and the wind's materials (unreal/scripts/make_sea_materials.py builds them).

These mirror the C++ in unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Weather (WindModel.cpp GustAt,
WaveModel.cpp Displace / SurfaceAt): keep both in step. The wave trains themselves are not here: ALyudSea
writes them into a 128 x 2 float texture (WaveTable), geometry trains in columns 0..63, detail trains in
64..127, row 0 = (dir x, dir y, k rad/m, amplitude m), row 1 = (omega rad/s, phase rad, wavelength m, 0),
sorted longest first, so a loop can stop at the first train too short to draw.

Parameters (ALyudSea sets them on its dynamic material):
  SeaClock  = (wave clock s wrapped to 1200, ring segments, finest mesh step m, open-sea depth m)
  SeaParams = (Gerstner choppiness, significant height m, geometry trains, detail trains)
  DepthRect = (min x m, min y m, 1/size x, 1/size y) of DepthMap (r = depth under the datum m, land < 0;
              g = water a hollow on the tidal flat keeps when the ebb leaves it, m: the ground draws those pools)
  LandSideX = world X (m) east of which there is no sea
  Tide      = the water over the datum now, m (0 at spring high water, negative below; the depth map is under the datum)
  Glitter   = (the capillary ripples' slope per train, the water's least roughness, 0, 0)
  CalmA     = (centre x m, centre y m, long axis x, long axis y) of the calm footprint (ALyudSea::SetCalmFootprint:
              the cruise ship's hull, which stands still in the water), CalmB = (half length m, half width m, soft
              edge m, share of the waves left inside); CalmB.x = 0 (the default): no footprint, nothing changes
and from /Game/Weather/MPC_LyudWeather: Wind = (dir x, dir y, speed m/s, gustiness),
WindDrift = (drift x m, drift y m, gust clock s, day stir).
"""

# Value noise, the gust field (WindModel.cpp: Hash, ValueNoise3, GustAt) and the depth map lookup
# (ALyudSea::DepthAtM). Pasted at the head of a Custom node's code; called as Lyud.Gust(...) etc.
GUST_LIB = r"""
struct FLyudNoise
{
    float Hash(uint3 p, uint s)
    {
        uint h = p.x * 0x8da6b343u ^ p.y * 0xd8163841u ^ p.z * 0xcb1ab31fu ^ s * 0x165667b1u;
        h = (h ^ (h >> 15)) * 0x2c1b3c6du;
        h = (h ^ (h >> 12)) * 0x297a2d39u;
        h ^= h >> 15;
        return float(h >> 8) * (1.0 / 16777215.0);
    }
    float Quintic(float t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); }
    // x, y wrap every per cells, z every 8 * per; all coordinates positive
    float Noise3(float3 x, uint s, uint per)
    {
        float3 f = floor(x);
        float3 u = x - f;
        u = float3(Quintic(u.x), Quintic(u.y), Quintic(u.z));
        uint3 i = uint3(f);
        uint pz = per * 8u;
        uint x0 = i.x % per, x1 = (i.x + 1u) % per, y0 = i.y % per, y1 = (i.y + 1u) % per, z0 = i.z % pz, z1 = (i.z + 1u) % pz;
        float c000 = Hash(uint3(x0, y0, z0), s), c100 = Hash(uint3(x1, y0, z0), s);
        float c010 = Hash(uint3(x0, y1, z0), s), c110 = Hash(uint3(x1, y1, z0), s);
        float c001 = Hash(uint3(x0, y0, z1), s), c101 = Hash(uint3(x1, y0, z1), s);
        float c011 = Hash(uint3(x0, y1, z1), s), c111 = Hash(uint3(x1, y1, z1), s);
        float a = lerp(lerp(c000, c100, u.x), lerp(c010, c110, u.x), u.y);
        float b = lerp(lerp(c001, c101, u.x), lerp(c011, c111, u.x), u.y);
        return lerp(a, b, u.z) * 2.0 - 1.0;
    }
    // where the air at world xy (m) is in the drifting gust field
    float2 Drifted(float2 xy, float4 drift) { return fmod(xy - drift.xy, 4096.0) + 4096.0; }
    // the gust factor on the mean wind (1 = mean); wind = (dir, speed, gustiness), drift = (offset, clock, day)
    float Gust(float2 xy, float4 wind, float4 drift)
    {
        float2 p = Drifted(xy, drift);
        float c = fmod(drift.z / 10.0, 1024.0);
        float n0 = Noise3(float3(p / 512.0, c * 0.25), 11u, 8u);
        float n1 = Noise3(float3(p / 128.0, c), 12u, 32u);
        float n2 = Noise3(float3(p / 32.0, c * 2.0), 13u, 128u);
        return clamp(1.0 + wind.w * (0.45 * n0 + 0.45 * n1 + 0.3 * n2) * 2.2, 0.05, 2.5);
    }
    // (depth now m, calm 0..1, lift m) at world xy: the depth map's depth under the datum (r, bilinear between
    // cell centres) plus the tide. The pools the ebb leaves in the flat's hollows (g) are drawn by the ground
    // (M_Ground), so the sea stays calm = 1, lift = 0 here; the slots are kept for the call sites.
    float3 Water(float2 xy, float4 rect, float openDepth, float landX, float tide, Texture2D dep, SamplerState depS)
    {
        if (xy.x < landX) return float3(-10.0, 1.0, 0.0);
        if (rect.z <= 0.0) return float3(openDepth + tide, 1.0, 0.0);
        float2 uv = (xy - rect.xy) * rect.zw;
        if (any(uv < 0.0) || any(uv > 1.0)) return float3(openDepth + tide, 1.0, 0.0);
        return float3(dep.SampleLevel(depS, uv, 0).r + tide, 1.0, 0.0);
    }
    // a patch of sea kept calm (WaveModel.cpp FCalmFootprint::At: a hull standing still at the cruise stage): the
    // share of the waves' height left at world xy. a = (centre x, y m, long axis x, y), b = (half length, half
    // width, edge m, share left inside); b.x <= 0 = none. Exactly 1 at the edge and beyond; the depth is untouched
    float Calm(float2 xy, float4 a, float4 b)
    {
        if (b.x <= 0.0) return 1.0;
        float2 r = xy - a.xy;
        float2 q = abs(float2(dot(r, a.zw), dot(r, float2(-a.w, a.z)))) - b.xy;
        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
        if (d >= b.z) return 1.0;
        float s = saturate(d / max(b.z, 1e-3));
        return b.w + (1.0 - b.w) * s * s * (3.0 - 2.0 * s);
    }
    // still-water depth at world xy now (m), the same as ALyudSea::WaterDepthAtM: the depth map's depth under
    // the datum (r, bilinear between cell centres) plus the tide
    float Depth(float2 xy, float4 rect, float openDepth, float landX, float tide, Texture2D dep, SamplerState depS)
    {
        return Water(xy, rect, openDepth, landX, tide, dep, depS).x;
    }
    // the surf (WaveModel.cpp SurfZone, SurfHeight): 0..1 into the shallows, and the breakers' height there (m)
    float SurfZone(float depth, float hs) { return depth <= 0.0 ? 0.0 : saturate(1.0 - depth / max(hs * 1.5 + 0.2, 0.25)); }
    float SurfPhase(float depth, float hs, float t) { return frac(depth * 2.2 / max(hs, 0.25) + t * 0.16); }
    float SurfHeight(float depth, float hs, float t)
    {
        float a = SurfZone(depth, hs) * min(0.3 * depth, 0.35 * hs) * saturate(hs * 3.0);
        float f = SurfPhase(depth, hs, t);
        return a * (f * f * f - 0.25) * 2.0;
    }
    float BreakCap(float depth, float hs) { return saturate(0.4 * max(depth, 0.0) / max(0.5 * hs, 1e-3)) * (1.0 - 0.6 * SurfZone(depth, hs)); }
    // cellular noise: (F1, F2), the distances to the nearest and second nearest of points jittered one per unit
    // cell, each circling slowly (bubbles shifting); x positive
    float2 Cells(float2 x, uint s, float t)
    {
        float2 f = floor(x), u = x - f;
        float d1 = 8.0, d2 = 8.0;
        for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++)
        {
            uint3 c = uint3(uint(f.x + i) % 4096u, uint(f.y + j) % 4096u, 0u);
            float hx = Hash(c, s), hy = Hash(c, s + 7u), hp = Hash(c, s + 13u);
            float2 o = float2(i, j) + 0.15 + 0.7 * float2(hx, hy) + 0.12 * float2(cos(t * 0.7 + hp * 6.28), sin(t * 0.6 + hp * 6.28)) - u;
            float d = dot(o, o);
            if (d < d1) { d2 = d1; d1 = d; } else if (d < d2) { d2 = d; }
        }
        return sqrt(float2(d1, d2));
    }
    // foam lace at p (m) for an amount of foam 0..1, foot = metres per pixel: a net of foam threads round open holes
    // (cell borders, F2 - F1 small), with finer bubbles in them. A little foam is thin broken threads and faint;
    // more thickens the threads until the holes close. Where a cell is smaller than a few pixels it turns into its
    // mean cover, a soft haze, never shimmer. Edges are smooth over at least a pixel, so nothing is hard-edged.
    float Lace(float2 p, float t, float amt, float foot)
    {
        if (amt <= 0.002) return 0.0;
        float2 q = fmod(p + float2(t * 0.05, t * 0.02), 2048.0) + 2048.0;
        // the cells warped at two sizes so the net is never a honeycomb, and a slow noise that varies the threads'
        // width and breaks them into pieces
        float2 wq = float2(Noise3(float3(q / 1.3, t * 0.03), 43u, 2048u), Noise3(float3(q / 1.3 + 57.0, t * 0.03), 44u, 2048u));
        float2 wr = float2(Noise3(float3(q / 0.4, t * 0.05), 45u, 2048u), Noise3(float3(q / 0.4 + 91.0, t * 0.05), 46u, 2048u));
        float br = Noise3(float3(q / 0.9, t * 0.04), 47u, 2048u) * 0.5 + 0.5;
        float2 c1 = Cells(q / 0.7 + wq * 0.55 + wr * 0.15, 41u, t);
        float2 c2 = Cells(q / 0.18 + 31.7 + wr * 0.6, 42u, t * 1.4);
        float a1 = foot / 0.7 * 1.5, a2 = foot / 0.18 * 1.5;
        float w1 = (0.02 + 0.45 * amt * amt) * (0.4 + 1.2 * br);  // thread half-width, in cells
        float w2 = 0.05 + 0.45 * amt;
        float s1 = 0.06 + a1, s2 = 0.06 + a2;
        float l1 = 1.0 - smoothstep(w1 - s1, w1 + s1, c1.y - c1.x);
        float l2 = 1.0 - smoothstep(w2 - s2, w2 + s2, c2.y - c2.x);
        // the threads fray: bubbles along them, gaps where the slow noise is low (less foam, more gaps)
        l1 *= (0.35 + 0.65 * l2) * smoothstep(0.55 - 0.5 * amt, 0.9 - 0.5 * amt, br + 0.25 * (c1.x - 0.5));
        float far1 = saturate(a1 * 1.5 - 0.3), far2 = saturate(a2 * 1.5 - 0.3);
        l1 = lerp(l1, saturate(w1 * 2.6 + 0.15) * smoothstep(0.0, 0.7, amt), far1);
        l2 = lerp(l2, saturate(w2 * 2.0), far2);
        float net = l1 + smoothstep(0.5, 1.0, amt) * l2 * 0.4 * (1.0 - far1 * 0.5);
        return saturate(net) * smoothstep(0.0, 0.4, amt) * (0.75 + 0.25 * amt);
    }
};
FLyudNoise Lyud;
"""

# World position offset of the sea surface (WaveModel.cpp Displace), cm. Trains shorter than ~6 mesh
# cells at this distance fade out of the geometry (their slopes stay in the pixel normals).
# Inputs: Pos (absolute world position, cm), Cam (camera position, cm), Tab, Dep, Clock, SP, Rect, LandX, Tide,
# CalmA, CalmB (the calm footprint, Lyud.Calm).
VERTEX_HLSL = r"""
float3 p = Pos * 0.01;
float2 xy = p.xy;
float spacing = max(length(p - Cam * 0.01) * 6.2831853 / Clock.y, Clock.z);
float3 w = Lyud.Water(xy, Rect, Clock.w, LandX, Tide, Dep, DepSampler);
w.y *= Lyud.Calm(xy, CalmA, CalmB);
float depth = w.x;
// no sea on land: tuck the surface away under the ground
if (depth < -0.3) return float3(0.0, 0.0, -3000.0);
// a pool left on the flat stands still at its own level
float cap = Lyud.BreakCap(depth, SP.y) * w.y;
float3 d = float3(0.0, 0.0, Lyud.SurfHeight(depth, SP.y, Clock.x) * w.y + w.z);
int n = (int)SP.z;
for (int i = 0; i < n; i++)
{
    float4 a = Tab.Load(int3(i, 0, 0));
    float4 b = Tab.Load(int3(i, 1, 0));
    float fade = saturate((b.z / spacing - 3.0) / 3.0);
    if (fade <= 0.0) break;
    float A = a.w * sqrt(saturate(a.z * depth * 4.0)) * cap * fade;
    float s, c;
    sincos(a.z * dot(a.xy, xy) - b.x * Clock.x + b.y, s, c);
    d.xy -= SP.x * A * a.xy * s;
    d.z += A * c;
}
return d * 100.0;
"""

# Per pixel: the surface normal of every train at the particle's rest point XY (m, from the vertex
# shader), detail trains scaled by the local gust (cat's paws; glassy where the air is still), trains
# finer than the pixel fading into roughness; whitecaps where the Gerstner surface pinches (Jacobian)
# in a fresh wind. Returns (normal x, normal y, roughness, whitecap); normal z = sqrt(1 - x^2 - y^2).
# Inputs: XY, V (camera vector), Tab, Dep, Clock, SP, Rect, LandX, Tide, Wind, Drift, Glit (capillary slope, least roughness),
# CalmA, CalmB (the calm footprint).
PIXEL_HLSL = r"""
float2 xy = XY;
float foot = max(length(ddx(xy)), length(ddy(xy))) + 1e-5;
float3 w = Lyud.Water(xy, Rect, Clock.w, LandX, Tide, Dep, DepSampler);
w.y *= Lyud.Calm(xy, CalmA, CalmB);
float depth = w.x;
float cap = Lyud.BreakCap(depth, SP.y) * w.y;
float t = Clock.x;
float Txx = 1.0, Txy = 0.0, Tyy = 1.0, Txz = 0.0, Tyz = 0.0, lost = 0.0, eta = 0.0;
int ng = (int)SP.z;
for (int i = 0; i < ng; i++)
{
    float4 a = Tab.Load(int3(i, 0, 0));
    float A = a.w * sqrt(saturate(a.z * depth * 4.0)) * cap;
    float fade = saturate(2.0 - a.z * foot * 1.5);
    lost += (a.z * A) * (a.z * A) * (1.0 - fade * fade);
    if (fade <= 0.0) continue;
    float4 b = Tab.Load(int3(i, 1, 0));
    A *= fade;
    float s, c;
    sincos(a.z * dot(a.xy, xy) - b.x * t + b.y, s, c);
    float KA = a.z * A;
    eta += A * c;
    Txx -= SP.x * KA * a.x * a.x * c;
    Txy -= SP.x * KA * a.x * a.y * c;
    Tyy -= SP.x * KA * a.y * a.y * c;
    Txz -= KA * a.x * s;
    Tyz -= KA * a.y * s;
}
float J = Txx * Tyy - Txy * Txy;
float g = Lyud.Gust(xy, Wind, Drift);
float U = Wind.z * g;
float rip = saturate((U - 0.7) / 1.8) * g * saturate(depth * 4.0) * (0.25 + 0.75 * w.y);
int nd = (int)SP.w;
for (int k = 0; k < nd; k++)
{
    float4 a = Tab.Load(int3(64 + k, 0, 0));
    float A = a.w * rip;
    float fade = saturate(2.0 - a.z * foot * 1.5);
    lost += (a.z * A) * (a.z * A) * (1.0 - fade * fade);
    if (fade <= 0.0) break;
    float4 b = Tab.Load(int3(64 + k, 1, 0));
    float s, c;
    sincos(a.z * dot(a.xy, xy) - b.x * t + b.y, s, c);
    float KA = a.z * A * fade;
    Txz -= KA * a.x * s;
    Tyz -= KA * a.y * s;
}
// capillary ripples: the sea is never a mirror; even in a calm a light air ruffles it into wavelets a few cm to two
// metres long (deep-water dispersion with surface tension), Glit.x = their slope. Near the camera they break the
// sun's and the sky's mirror images into glitter; far off they go into the roughness and the sun's mirror image
// stretches into a path
float2 wdir = normalize(Wind.xy + float2(1e-4, 0.0));
float wang = atan2(wdir.y, wdir.x);
float cap0 = Glit.x * saturate(depth * 4.0) * (0.6 + 0.4 * saturate(g));
for (int q = 0; q < 6; q++)
{
    float ang = wang + (q - 2.5) * 0.55 + sin(q * 2.4) * 0.3;
    float kq = 6.2831853 / (0.12 * pow(1.75, q));
    float KA = cap0 * (0.8 + 0.08 * q);
    float fade = saturate(2.0 - kq * foot * 1.5);
    lost += KA * KA * (1.0 - fade * fade);
    if (fade <= 0.0) continue;
    float2 dq = float2(cos(ang), sin(ang));
    float om = sqrt(9.81 * kq + 7.4e-5 * kq * kq * kq);
    float s, c;
    sincos(kq * dot(dq, xy) - om * t + q * 1.7, s, c);
    Txz -= KA * fade * dq.x * s;
    Tyz -= KA * fade * dq.y * s;
}
// the breakers' slope, from how their height changes across the pixel's neighbours
float sh = Lyud.SurfHeight(depth, SP.y, t) * w.y;
float2 dxy = ddx(xy), dyy = ddy(xy);
float2 dsh = float2(ddx(sh), ddy(sh));
float det = dxy.x * dyy.y - dxy.y * dyy.x;
float2 sg = abs(det) > 1e-8 ? float2(dsh.x * dyy.y - dsh.y * dxy.y, dsh.y * dxy.x - dsh.x * dyy.x) / det : 0.0;
Txz += sg.x;
Tyz += sg.y;
float3 n = normalize(float3(Txy * Tyz - Txz * Tyy, Txz * Txy - Txx * Tyz, Txx * Tyy - Txy * Txy));
// at grazing views a steep facet would mirror the water below the horizon (a black hole in the
// reflection): tilt such facets back toward flat until they mirror the sky
float3 v = normalize(V);
for (int j = 0; j < 4 && v.z > 0.0; j++)
{
    float3 r = 2.0 * dot(n, v) * n - v;
    if (r.z > 0.03) break;
    n = normalize(lerp(n, float3(0, 0, 1), 0.5));
}
float rough = saturate(Glit.y + sqrt(lost) * 0.9);
// whitecaps: crests that stand high (eta in sigmas of the sea) or pinch (Jacobian) break; the fresher the
// wind the lower the bar (a few % of the sea at 7 m/s, a white-flecked sea at gale force), broken up by noise
float2 p = Lyud.Drifted(xy, Drift);
float fn = 0.5 + 0.5 * Lyud.Noise3(float3(p / 2.0, fmod(Drift.z / 10.0, 1024.0) * 4.0), 15u, 512u);
float sigma = max(SP.y * 0.25, 0.02);
float score = eta / sigma + (1.0 - J) * 4.0;
float bar = lerp(3.0, 0.8, saturate((U - 4.0) / 10.0));
float wind = saturate((U - 3.0) / 3.0);
// broken into tufts a metre or so across, not whole crests; a soft amount of foam (the lace draws it), wide ramps so
// a pinching crest near the camera doesn't cut a hard edge
float fine = Lyud.Noise3(float3(p / 0.8, fmod(Drift.z / 10.0, 1024.0) * 8.0), 18u, 1024u) * 0.5 + 0.5;
float wc = smoothstep(bar - 0.6, bar + 1.8, score) * wind * saturate(0.25 + 1.1 * fn) * smoothstep(0.1, 0.85, fine) * w.y;
// old foam left behind the breakers, grey and drawn out along the wind in a gale
float2 wd = normalize(Wind.xy + 1e-4);
float2 sq = float2(dot(p, float2(-wd.y, wd.x)) * 0.35, dot(p, wd) * 0.09);
float st = Lyud.Noise3(float3(sq + 4096.0, 1.0), 16u, 4096u) * 0.5 + 0.5;
float patchy = Lyud.Noise3(float3(p / 9.0, 2.0), 17u, 512u) * 0.5 + 0.5;
float old = smoothstep(bar - 0.9, bar + 0.3, score) * st * patchy * w.y;
wc = max(wc, old * saturate((U - 8.0) / 6.0) * 0.4);
return float4(n.x, n.y, rough, saturate(wc));
"""

# The surface seen from under the water (the camera under: UnderLight.y = 1). From the water side the waves are the
# same mesh and normals as from above; the ray from the eye meets the surface going up and is refracted into the air
# (water to air, n = 1.33): inside Snell's window, 48.6 deg of straight up on still water, it leaves into the sky (the
# whole sky squeezed into the cone, brighter by n^2 as radiance is), outside it is wholly reflected back down: the dark
# deep water mirrored. The waves tilt every facet, so the window's edge ripples and breaks into patches, and on the
# window's rim the reflection's share rises steeply (Fresnel). Returns the refracted ray (to look the sky up in) and
# how much of the ray leaves (1 - R).
# The slopes are scaled by Slope (the material's UnderSlope): the capillary ripples that break the sun
# into glitter from above are steep enough that, seen from below, half the window would turn into totally reflecting
# holes; the eye under the surface sees them blurred.
# Inputs: N (the surface's upward normal), V (camera vector, from the surface to the eye), Slope.
UNDER_RAY_HLSL = r"""
float3 n = normalize(float3(N.xy * Slope, max(N.z, 0.05)));
float3 d = -normalize(V);                       // the eye's ray, travelling up through the water
float ci = dot(d, n);
// a facet the ray meets from behind (the far slope of a wave): seen edge-on, it mirrors
if (ci <= 0.0) { n = normalize(n - 2.0 * ci * d); ci = dot(d, n); }
ci = max(ci, 1e-3);
const float eta = 1.33;
float s2 = eta * eta * (1.0 - ci * ci);
if (s2 >= 1.0) return float4(0.0, 0.0, 1.0, 0.0);
float ct = sqrt(1.0 - s2);
float3 t = normalize(eta * d + (ct - eta * ci) * n);
float rs = (eta * ci - ct) / (eta * ci + ct);
float rp = (eta * ct - ci) / (eta * ct + ci);
return float4(t, 1.0 - 0.5 * (rs * rs + rp * rp));
"""

# The underside's light (emissive; the base layer is made opaque and black there, so the single-layer water adds
# nothing of its own: it assumes an eye in the air). Through the window: the sky along the refracted ray (Sky, from
# the sky light's capture), x n^2, and the sun (or the moon) where the refracted ray meets it, spread by the ripples'
# roughness: the sun's glitter dancing in the window. Reflected: the water under the surface, its upwelling light (the
# underwater fog's colour as the light at the surface makes it, dimmer looking down). Foam and bubbles from below:
# lit through, a soft grey-white. The underwater post process then fogs it all over the path from the eye.
# Inputs: Ray (UNDER_RAY_HLSL), Sky (sky light sample along Ray.xyz), Amb (sky light sample straight up, rough),
# Rough, Foam, UL = UnderLight (light 0..1 as the post process's, under 0/1), UK = UnderLook (sky gain, sun gain,
# reflection gain, foam gain), WC = the underwater fog's water colour.
UNDERSIDE_HLSL = r"""
float3 absorb = float3(%f, %f, %f);
float light = UL.x;
float3 down = WC.rgb * light * exp(-absorb * 0.5);
float tr = Ray.w;
float3 col = down * UK.z * (1.0 - tr);
if (tr > 0.0)
{
    float3 t = Ray.xyz;
    col += Sky * tr * 1.7689 * UK.x;
    // the sun: View.DirectionalLightDirection points from the light; its illuminance is colour x pi
    float3 s = -View.DirectionalLightDirection.xyz;
    float3 E = View.DirectionalLightColor.rgb * 3.14159265;
    float w = 0.012 + 0.2 * Rough;
    float c = saturate(dot(t, s));
    float lobe = exp(-(1.0 - c) * 2.0 / (w * w)) / (3.14159265 * w * w);
    col += E * min(lobe, 4000.0) * tr * 1.7689 * UK.y * step(0.0, s.z);
}
float3 foam = Amb * 0.6 + View.DirectionalLightColor.rgb * 3.14159265 * saturate(-View.DirectionalLightDirection.z) * 0.08;
return lerp(col, foam * UK.w, saturate(Foam * 0.85));
"""

# Surf over the shallows, as an amount of foam 0..1 (the Foam node draws it as lace, Lyud.Lace): a soft band on each
# spilling breaker's front that thins out behind it, and a band where the water runs up the sand; both broken into
# patches. Widths are held in metres, not in depth: over a flat (1:200) a band of depth or phase is tens of metres
# wide, which drew wide white bands. Depth = metres of water under the surface from the scene (SceneDepthWithoutWater),
# Bed = (still-water depth now from the depth map, calm: 0 in a pool the ebb left), Pos in cm, Wind for how big the
# surf is.
SURF_HLSL = r"""
float2 p = Pos.xy * 0.01;
float d = max(min(Depth * 0.01, Bed.x + 0.2), 0.0);
float hs = SP.y;
float t = Clock.x;
float foot = max(max(length(ddx(p)), length(ddy(p))), 1e-4);     // metres per pixel
float2 q = p * 0.35 + float2(t * 0.03, t * 0.012);
float n = 0, a = 0.5;
for (int o = 0; o < 3; o++)
{
    n += a * (Lyud.Noise3(float3(fmod(q, 2048.0) + 2048.0, 3.0 + t * 0.02), 21u + o, 2048u) * 0.5 + 0.5);
    q = q * 2.03 + 17.1;
    a *= 0.5;
}
n /= 0.875;
float patchy = smoothstep(0.25, 0.75, n);
// spilling breakers: the same bores the surface rises in (Lyud.SurfHeight); on the front a soft band ~0.6 m wide
// whatever the slope, thinning out behind it as the foam dissolves
float zone = Lyud.SurfZone(Bed.x, hs);
float raw = Bed.x * 2.2 / max(hs, 0.25);
float perM = length(float2(ddx(raw), ddy(raw))) / foot;          // phase per metre
float f = frac(Lyud.SurfPhase(Bed.x, hs, t) + (n - 0.5) * 0.1);
float lineW = max(0.6 * perM, fwidth(raw));
float df = f - 0.93;
float front = exp(-df * df / (lineW * lineW));
float behind = df < 0.0 ? f + 0.07 : df;                         // phase since the front passed
float trail = exp(-behind * 5.0) * (1.0 - front);
float breakers = (front * 0.85 + trail * 0.5) * (0.3 + 0.7 * patchy) * sqrt(zone) * saturate(hs * 3.0);
// the wash: a band ~0.3-2.5 m off the water's edge, measured on the smooth depth map (the mesh's own edge, where it
// tucks under the sand, is jagged: foam drawn along the scene's thickness traced its teeth), none in the last few cm
// of water so the jagged edge itself stays clear
float perD = max(length(float2(ddx(Bed.x), ddy(Bed.x))) / foot, 0.002);  // depth per metre (the smooth depth map's)
float off = max(Bed.x, 0.0) / perD;                                       // metres from the still-water edge
float wash = smoothstep(0.1, 0.6, off) * (1.0 - smoothstep(0.8, 2.5, off)) * (0.15 + 0.45 * patchy) * saturate(hs * 4.0 + 0.3);
// foam round what stands in the water (pier piles, boulders, the breakwater, a hull): the scene under the surface is
// much nearer than the bed the depth map knows (it holds only the landscape), so something solid rises there. The
// waves slap on it and leave a ring of foam that thins out ~0.5 m off it, more in a fresher sea, never at the
// shore's own edge (there the depth map is as shallow as the scene) and never in a mirror calm. th is measured under
// the moving surface and Bed.x from still water, so a trough over a shallow bar would read as "something standing":
// the gap needed grows with the wave height
float th = max(Depth * 0.01, 0.0);
float stand = (1.0 - smoothstep(0.04, 0.7, th)) * smoothstep(0.5 + hs, 1.2 + 1.5 * hs, Bed.x - th) * smoothstep(0.0, 0.015, th);
stand *= Rect.z > 0.0 ? 1.0 : 0.0;      // no depth map yet (ALyudSea reads it over the first seconds of play): Bed.x is the open sea's
float contact = stand * (0.3 + 0.55 * patchy) * saturate(hs * 1.5 + 0.1);
return saturate(max(max(breakers, wash) * smoothstep(0.005, 0.04, d), contact)) * Bed.y;
"""

# Weed on the bed swaying with the passing waves: the dominant train's orbital motion at this depth
# (horizontal excursion a / sinh(k h)), plus a flutter; R of the vertex colour = how far up the plant.
# Inputs: P (world position cm), R (vertex colour R), Rnd (per-instance random), Sea, SW, Om, Ph, Sway.
WEED_HLSL = r"""
float depth = max((Sea.x - P.z) * 0.01, 0.1);
float kh = clamp(SW.z * depth, 0.25, 8.0);
float A = min(SW.w / sinh(kh), 0.5);
float ph = SW.z * dot(SW.xy, P.xy * 0.01) - Om * Sea.y + Ph;
float w = R * R * Sway;
float2 across = float2(-SW.y, SW.x);
float fl = sin(Sea.y * 2.1 + Rnd * 6.2831853 + P.x * 0.03 + R * 2.0);
float2 off = (SW.xy * A * cos(ph) * 0.8 + across * 0.035 * fl + SW.xy * 0.03) * 100.0 * w;
return float3(off, -0.4 * length(off) * R);
"""

# A swimming fish's body wave, cm, across its side (Side = the instance's local Y in world space).
FISH_HLSL = r"""
float w = R * R * Wiggle;
return Side * sin(T * 13.0 + Rnd * 6.2831853 - R * 5.0) * 1.1 * w;
"""


# The water's body (M_LyudSea's single-layer water and PP_LyudUnderwater), per metre: a Baltic sea, greenish
# grey-blue. Red goes first (the water itself), blue well before green (the Baltic's yellow substance, CDOM), so
# deep water is a dark grey-green that the sky's reflection turns grey-blue at a distance; the scattering is low
# and nearly grey (silt, not plankton), so the deep stays dark and never glows aquamarine.
ABSORPTION = (0.42, 0.12, 0.17)
SCATTERING = (0.009, 0.014, 0.014)
UNDER_WATER_COLOR = (0.15, 0.25, 0.23)   # the underwater fog's colour (PP_LyudUnderwater WaterColor)
# Over the shallows the water thins to SHALLOW_CLARITY of the open sea's coefficients in the first SHALLOW_PALE_M,
# its hue (grey at the very edge, so no green film on the wet sand) reaching the full yellow-green by SHALLOW_HUE_M,
# and grows to the open sea's by SHALLOW_CLEAR_M: the sand shows through a sandy-green veil that deepens offshore.
# The depth is the depth map's plus the tide (Lyud.Water), so the shallows move with the tide.
SHALLOW_CLARITY = 0.12
SHALLOW_PALE_M = 0.25
SHALLOW_HUE_M = 1.0
SHALLOW_CLEAR_M = 6.0
SHALLOW_POW = 0.9


def clear_hlsl():
    """M_LyudSea's Absorption / Scattering Custom node: K (per metre, after the weather's SeaLook) by the depth B.x
    (m) to the water output's per-centimetre coefficients"""
    return ("float k = saturate((B.x - %g) / %g); float3 g = dot(K, 1.0 / 3.0);"
            " return lerp(lerp(g, K, saturate(B.x / %g)) * %g, K, pow(k, %g)) * 0.01;"
            % (SHALLOW_PALE_M, SHALLOW_CLEAR_M - SHALLOW_PALE_M, SHALLOW_HUE_M, SHALLOW_CLARITY, SHALLOW_POW))


# ---- under the water: PP_LyudUnderwater (make_sea_materials.underwater_material) ----------------------------------
# The light pattern the waves focus onto everything under them (caustics) and, blurred, into the water itself (the
# shafts). Two sums of three plane waves 120 degrees apart over a twice domain-warped plane, one turned and finer: their
# zero sets cross into a web of thin bright lines round darker cells, ~0.5-1 m across near the surface, drifting and
# rearranging with the waves' clock.
# Pasted at the head of PP_LyudUnderwater's Custom node; called as UW.Net(...).
UNDERWATER_LIB = r"""
struct FLyudCaustic
{
    // two wave sums at q (m on the surface plane, scaled), t the waves' clock (s): each is three plane waves 120 deg
    // apart over one shared, twice warped plane; the caustic lines lie on their zero sets
    float2 Warp(float2 q, float t)
    {
        q += 1.1 * float2(sin(q.y * 0.37 + t * 0.11), sin(q.x * 0.41 - t * 0.13));
        return q + 0.55 * float2(sin(q.y * 1.31 + t * 0.83), sin(q.x * 1.17 - t * 0.71))
                 + 0.25 * float2(sin(q.y * 2.9 - t * 1.3 + q.x * 0.7), sin(q.x * 2.7 + t * 1.1 - q.y * 0.6));
    }
    float First(float2 w, float t) { return cos(w.x * 2.0 + t * 0.9) + cos(-w.x + w.y * 1.732 - t * 0.7) + cos(-w.x - w.y * 1.732 + t * 0.5); }
    float2 Net(float2 q, float t)
    {
        float2 w = Warp(q, t);
        float a = First(w, t);
        // the second: turned 30 deg, 1.27 times finer
        float2 v = float2(w.x * 0.868 - w.y * 0.497, w.x * 0.497 + w.y * 0.868) * 1.27 + float2(1.7, -0.9);
        float b = cos(v.x * 2.0 + t * 0.99 + 1.3) + cos(-v.x + v.y * 1.732 - t * 0.77 + 2.6) + cos(-v.x - v.y * 1.732 + t * 0.55 - 1.3);
        return float2(a, b);
    }
    // a line's brightness 0..1 at a level offset (the colour fringes); Sharp 9 a crisp line .. 2 a broad glow
    float Line(float a, float off, float sharp) { return pow(saturate(1.0 - abs(a + off) * 0.6), sharp); }
    // (the web is both sets of lines: its mean is ~(1.3 + 0.15 Sharp) / Sharp)
};
"""

# The water's look round the eye, everything it sees (the surface's underside included: the sea material shades it,
# shading model 10) fading into the water's own light over the path. All per metre; P / Cam / Sea.x in world cm.
#  - Downwelling: the light reaching a thing came down through the water over it, red first, then blue (yellow
#    substance): the scene's own lighting (lit as if in air) is dimmed by its depth z (half the light's own dimming,
#    a quarter of its hue). A bed 10 m down is green-grey and dim, a frond near the surface keeps its colour.
#  - The water's light (in-scattering) along the ray, with the light at each depth on it, integrated in closed form:
#    brighter looking up toward the surface, darker looking down into the deep, the same as before looking level.
#  - Forward scattering round the sun's refracted direction: the water toward the sun glows.
#  - Caustics on whatever faces the sun, projected along the refracted sun ray to the surface (they slide over slopes
#    and stones as the sun moves), crisp and colour-fringed in the shallows, broad and faint deeper, weaker in a rough
#    sea, none under an overcast sky (Tint.a: the direct sun's share) or at night. Cells redistribute the light
#    (bright lines, darker cells), so the bed's mean brightness is kept.
#  - Shafts (UK.y samples, 0 = off; lyud.Underwater.Shafts by graphics level): the same pattern blurred, sampled at a
#    few jittered points along the ray as the light that comes down through each, so beams fan out from the sun's
#    side and sway with the waves.
#  - A diver's eye adapts: the whole picture is lifted by part of the eye depth's dimming (UK.w).
# Inputs: Scene, N (world normal), SM (shading model id), P, Cam, Sea (MPC Sea: level cm, waves' clock s, Hs m, peak
# wavelength m), WaterColor (ALyudSea::UnderFogColor: the weather, the season, the night), Bright, Light (the light
# coming down 0..1), Tint (rgb: the sun's colour on caustics and shafts; a: the direct sun's share 0..1),
# UK = (turbidity per metre, shaft samples, caustic gain, adaptation), Open (1 open water; 0 under the sea bed, the
# flooded airlock: lit by its lamps, no downwelling, adaptation, caustics or shafts: Tint.a is 0 there too), Pix (pixel
# position, for the shafts' jitter).
UNDERWATER_HLSL = r"""
FLyudCaustic UW;
float3 dv = P - Cam;
float dist = length(dv);
float3 dir = dv / max(dist, 1e-3);
float d = min(dist * 0.01, 400.0);
float lev = Sea.x * 0.01;
float z0 = max(lev - Cam.z * 0.01, 0.0);
float zp = max(lev - P.z * 0.01, 0.0);
float3 absorb = float3(%f, %f, %f);
float turb = UK.x;
float3 sigma = absorb + float3(%f, %f, %f) + turb;
// the light's own dimming per metre of depth (a little more than the absorption: its paths slant)
float3 kd = absorb * 1.1 + turb * 0.4;
// the sun (or the moon: the view's directional light) refracted into the water
float3 L = View.DirectionalLightDirection.xyz;
float2 lh = L.xy / 1.33;
float3 sw = float3(lh, -sqrt(saturate(1.0 - dot(lh, lh))));
float sun = Tint.a * saturate(-L.z * 4.0);
float cg = dot(dir, -sw);
float hg = max((1.0 - 0.5625) / pow(1.5625 - 1.5 * cg, 1.5) - 0.11, 0.0);
float3 fe = WaterColor.rgb * Bright * Light * exp(-kd * (z0 + 0.5));
// in-scattering over the path, the light at each depth on it: depth z0 + a t
float a = -dir.z;
float3 x = max(sigma + kd * a, 0.02);
float3 ins = fe * sigma * (1.0 - exp(-x * d)) / x * (1.0 + 0.35 * hg * sun);
float3 T = exp(-sigma * d);
float3 col = Scene.rgb;
float t = Sea.y;
if (abs(SM.x - 10.0) > 0.5)
{
    // (half the slant path's dimming and a quarter of its hue: the sky's light comes from all over the window, and the
    // eye adapts to the hue: the sand stays a greenish grey, not a green)
    col *= exp(-(0.5 * kd.g + 0.25 * (kd - kd.g)) * zp * Open);
    // caustics: only where they would show (lit by the sun, not lost in the water)
    float facing = saturate(dot(N.xyz, -sw));
    // (fading out by 30 m from the eye, where their lines would shimmer on a few pixels)
    float g = UK.z * sun * facing * exp(-0.1 * zp) / (1.0 + 0.6 * Sea.z) * saturate(1.5 - d / 20.0);
    if (g * T.g > 0.004)
    {
        float2 q = (P.xy * 0.01 + sw.xy * (zp / sw.z)) * (4.0 / (1.0 + 0.06 * zp));
        float2 n = UW.Net(q, t);
        float sharp = lerp(8.0, 2.5, saturate(max(zp / 10.0, d / 25.0)));
        float fr = 0.05 * saturate(1.0 - zp / 8.0);
        // (the colour fringes on the first set of lines only: four pows, not six)
        float3 c = float3(UW.Line(n.x, -fr, sharp), UW.Line(n.x, 0.0, sharp), UW.Line(n.x, fr, sharp)) + UW.Line(n.y, 0.0, sharp);
        // over the web's mean: lines over 1, cells under it, the bed's mean light kept
        col *= max(1.0 + g * (c * (sharp / (1.3 + 0.15 * sharp)) - 1.0) * 0.6 * Tint.rgb, 0.0);
    }
}
float3 shafts = 0.0;
if (UK.y > 0.5 && sun * Light > 0.02)
{
    int ns = (int)UK.y;
    // interleaved gradient noise, moved every frame so the temporal AA blends the few samples into a smooth beam
    float2 pj = Pix + 5.588238 * float(View.StateFrameIndexMod8);
    float jit = frac(52.9829189 * frac(dot(pj, float2(0.06711056, 0.00583715))));
    float tm = min(d, 22.0);
    float acc = 0.0;
    for (int i = 0; i < ns; ++i)
    {
        float s = tm * (i + jit) / ns;
        float3 X = Cam * 0.01 + dir * s;
        float zx = max(lev - X.z, 0.0);
        float2 q = (X.xy + sw.xy * (zx / sw.z)) * 1.2;
        float b = UW.Line(UW.First(UW.Warp(q, t * 0.6), t * 0.6), 0.0, 2.0);
        acc += b * exp(-kd.g * (zx - z0) - sigma.g * s);
    }
    acc *= tm / ns;
    shafts = fe * Tint.rgb * sigma * acc * sun * (0.15 + 1.2 * hg) * 0.6;
}
return (col * T + ins + shafts) * exp(UK.w * Open * kd.g * z0);
"""


# ---- the seabed's stones, shells and mussels: M_SeaRock (make_sea_materials.rock_material) ------------------------------
# Round 11 (2026-12-23): the stones were one flat grey with a speckle of 12 cm cubes (floor(P * 0.08): a voxel pattern,
# the same on every stone) and a flat green on their tops. Now each stone is one of the Baltic's erratics, picked per
# instance (and per cobble: the vertex colour's G is the cobble's own): grey granite with white feldspar and black mica,
# the pink-red rapakivi granite of the Aland and Vyborg ice streams, black diabase, banded grey gneiss, a pale sandstone.
# Over it the sea's growth: a brown-green film of diatoms and thread weed on the faces turned up (patchy, thinning down
# the sides), a dusting of silt and sand on the flattest tops, the rust-red crust of Hildenbrandia on the shaded sides,
# white specks of bay barnacles (Amphibalanus improvisus) on the sides in colonies, and the undersides darker (the light
# comes from the window above). Detail finer than a pixel's footprint is faded to its mean (no shimmer, and skipped).
# Stone 0 (shells, mussels) keeps only the tint with a little mottling and the film's faint tinge.
# Inputs: P (world cm), N (vertex normal, world), Tint (rgb: the kind's colour; its brightness scales the stone's),
# G (vertex colour: face shade / cobble key), Rnd (per instance), Film, Silt, Crust, Stone (0..1 each).
ROCK_HLSL = r"""
struct FLyudRock
{
    uint H(int3 c)
    {
        uint h = (uint)c.x * 73856093u ^ (uint)c.y * 19349663u ^ (uint)c.z * 83492791u;
        h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        return h;
    }
    float R(int3 c) { return (float)(H(c) & 0xffffu) / 65535.0; }
    // value noise 0..1
    float N(float3 p)
    {
        float3 i = floor(p);
        float3 f = p - i;
        f = f * f * (3.0 - 2.0 * f);
        int3 c = int3(i);
        float a = lerp(R(c), R(c + int3(1, 0, 0)), f.x), b = lerp(R(c + int3(0, 1, 0)), R(c + int3(1, 1, 0)), f.x);
        float e = lerp(R(c + int3(0, 0, 1)), R(c + int3(1, 0, 1)), f.x), g = lerp(R(c + int3(0, 1, 1)), R(c + int3(1, 1, 1)), f.x);
        return lerp(lerp(a, b, f.y), lerp(e, g, f.y), f.z);
    }
    // crystals: cells of a size, each one colour or not (a few % of the cells), soft by the footprint
    float Cells(float3 p, float share, float fade)
    {
        float r = R(int3(floor(p)));
        return lerp(step(1.0 - share, r), share, fade);
    }
};
FLyudRock RK;
float3 q = P;
float foot = max(length(ddx(q)), length(ddy(q)));          // cm a pixel
float fine = smoothstep(0.6, 2.5, foot);                    // 1: the crystals are under a pixel
float mid = smoothstep(3.0, 10.0, foot);
float3 n = normalize(N);
float up = saturate(n.z);
float key = frac(Rnd * 7.13 + G * 3.71);
float bright = dot(Tint.rgb, float3(0.3, 0.59, 0.11)) / 0.2;
// big weathering patches and the stone's own grain
float wz = RK.N(q * 0.045 + key * 17.0);
float w2 = RK.N(q * 0.17 + 5.0);
float3 c;
float lith = key * 5.0;
if (Stone < 0.5)
{
    c = Tint.rgb * (0.6 + 0.8 * G) * (0.85 + 0.3 * Rnd) * (0.8 + 0.4 * lerp(w2, 0.5, mid));
}
else
{
    float3 base, sp1, sp2;
    float s1, s2, band = 0.0;
    if (lith < 1.6)      { base = float3(0.19, 0.185, 0.175); sp1 = float3(0.46, 0.44, 0.40); sp2 = float3(0.03, 0.03, 0.03); s1 = 0.22; s2 = 0.16; }  // grey granite
    else if (lith < 2.7) { base = float3(0.30, 0.16, 0.12);   sp1 = float3(0.20, 0.20, 0.21); sp2 = float3(0.05, 0.04, 0.035); s1 = 0.30; s2 = 0.10; } // rapakivi
    else if (lith < 3.4) { base = float3(0.055, 0.058, 0.06); sp1 = float3(0.14, 0.14, 0.13); sp2 = float3(0.02, 0.02, 0.02); s1 = 0.10; s2 = 0.2; }   // diabase
    else if (lith < 4.4) { base = float3(0.17, 0.165, 0.16);  sp1 = float3(0.34, 0.33, 0.31); sp2 = float3(0.04, 0.04, 0.04); s1 = 0.12; s2 = 0.12; band = 1.0; } // gneiss
    else                 { base = float3(0.30, 0.26, 0.20);   sp1 = float3(0.36, 0.31, 0.24); sp2 = float3(0.20, 0.17, 0.12); s1 = 0.2; s2 = 0.2; }    // sandstone
    c = base;
    if (band > 0.5)
    {
        // folded bands a few cm thick, wandering
        float b = sin((q.z * 0.35 + q.x * 0.12 + (w2 - 0.5) * 9.0 + key * 40.0));
        c = lerp(c, lerp(float3(0.05, 0.05, 0.05), sp1, step(0.0, b)), smoothstep(0.55, 0.9, abs(b)) * (1.0 - mid * 0.6) * 0.7);
    }
    if (fine < 0.999)
    {
        float3 k = q * 0.42 + key * 31.0;
        c = lerp(c, sp1, RK.Cells(k, s1, fine) * 0.55);
        c = lerp(c, sp2, RK.Cells(k * 1.9 + 3.3, s2, fine) * 0.6);
    }
    else
    {
        c = lerp(c, sp1, s1 * 0.55);
        c = lerp(c, sp2, s2 * 0.6);
    }
    c *= (0.78 + 0.44 * wz) * (0.9 + 0.2 * Rnd) * (0.75 + 0.5 * G) * bright * 1.4;
}
// the undersides and the crevices darker: the light comes down from the window above
float crev = smoothstep(0.62, 0.8, RK.N(q * 0.09 + 2.0)) * (1.0 - mid * 0.5);
c *= lerp(0.55, 1.0, saturate(n.z * 0.6 + 0.6)) * (1.0 - 0.45 * crev);
// (each layer's noise only where its parameter is on: the mussels have none of them, the shells only the film; a layer
// at 0 gives back exactly what it was given, so skipping it changes no pixel)
// the growth: a brown-green film on the faces turned up, patchy, thinning down the sides
float film = 0.0;
if (Film > 0.0)
{
    float patchF = smoothstep(0.3, 0.7, RK.N(q * 0.03 + 9.0) * 0.7 + w2 * 0.3);
    film = smoothstep(0.05, 0.65, up) * Film * (0.35 + 0.65 * patchF);
    c = lerp(c, lerp(float3(0.11, 0.115, 0.045), float3(0.15, 0.11, 0.05), wz), film * 0.85);
}
if (Crust > 0.0)
{
    // Hildenbrandia's red crust on the sides in the shade, in patches
    float crust = Crust * smoothstep(0.55, 0.75, RK.N(q * 0.06 + key * 9.0)) * (1.0 - smoothstep(0.3, 0.8, up)) * (1.0 - film);
    c = lerp(c, float3(0.14, 0.035, 0.03), crust * 0.75);
    // bay barnacles: white specks a centimetre across on the sides, in colonies
    float colony = Crust * smoothstep(0.6, 0.8, RK.N(q * 0.05 + 21.0)) * (1.0 - smoothstep(0.55, 0.9, up));
    if (colony > 0.01 && fine < 0.999)
    {
        float3 k = q * 0.9;
        float3 f = frac(k) - 0.5;
        float r = RK.R(int3(floor(k)) + int3(7, 3, 1));
        float dot1 = step(0.55, r) * saturate(1.0 - length(f) * 3.2);
        c = lerp(c, float3(0.52, 0.5, 0.44), lerp(dot1, 0.08, fine) * colony);
    }
}
if (Silt > 0.0)
{
    // silt and sand on the flattest tops
    float silt = Silt * smoothstep(0.6, 0.95, up) * smoothstep(0.3, 0.6, RK.N(q * 0.07 + 13.0) * 0.75 + wz * 0.25);
    c = lerp(c, float3(0.36, 0.31, 0.23), silt * 0.85);
}
return max(c, 0.0);
"""
