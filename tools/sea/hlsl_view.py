#!/usr/bin/env python3
"""Checks and previews the sea's HLSL (tools/sea/sea_hlsl.py) without the engine (tools/hlslcxx).

  python3 tools/sea/hlsl_view.py check
  python3 tools/sea/hlsl_view.py shallows out.png    main's water | this water, from the cliff, at low and high tide
  python3 tools/sea/hlsl_view.py contact out.png     the foam round a row of pier piles and a boulder, from above
  python3 tools/sea/hlsl_view.py rocks out.png       M_SeaRock before | now: stones, cobbles and shells on the sand, 4 m down
  python3 tools/sea/hlsl_view.py under out.png       main's underwater look | this one (PP_LyudUnderwater), a diver's views
                                                     by day, at dusk, under cloud and in summer's murk

`shallows` shades a sloping sandy bed with bars through the water the way the single-layer water does
(transmittance exp(-sigma L) over the bed, in-scattering s / sigma (1 - T) of the sun and sky, the sky mirrored by
Fresnel), using the Absorption/Scattering Custom node itself (main's code kept here for the left half). It judges the
water's hue by depth, not the engine's exact exposure. `contact` runs the Surf and Lace nodes over a synthetic
water-thickness field (piles 0.4 m across in 3 m of water, a boulder awash at 0.3 m).
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "hlslcxx"))
import hlslcxx as HC  # noqa: E402
import sea_hlsl as H  # noqa: E402

# main's water before the Baltic look (1659d1188), for the left half of `shallows`
MAIN_ABS, MAIN_SCA = (0.42, 0.085, 0.13), (0.016, 0.03, 0.03)
MAIN_CLEAR = ("float k = saturate((B.x - 0.25) / 5.75); float3 g = dot(K, 1.0 / 3.0);"
              " return lerp(lerp(g, K, saturate(B.x / 1.2)) * 0.03, K, pow(k, 1.3)) * 0.01;")

# PP_LyudUnderwater as it was (look/combined-1222, make_sea_materials.py, with #127's Baltic water), for the left half of `under`
MAIN_UNDERWATER = r"""
float3 dir = normalize(P - Cam);
float camDepth = max((Sea.x - Cam.z) * 0.01, 0.0);
float3 absorb = float3(%f, %f, %f);
float3 sigma = absorb + float3(%f, %f, %f);
float3 lightDown = exp(-absorb * (camDepth + 0.5));
float3 fogc = WaterColor.rgb * Bright * Light * lightDown;
float3 sw = refract(View.DirectionalLightDirection.xyz, float3(0.0, 0.0, 1.0), 1.0 / 1.33);
float cg = dot(dir, -sw);
float hg = (1.0 - 0.5625) / pow(1.5625 - 1.5 * cg, 1.5) - 0.11;
fogc *= 1.0 + 0.35 * max(hg, 0.0) * saturate(View.DirectionalLightDirection.z * -4.0);
float d = length(P - Cam) * 0.01;
float3 T = exp(-sigma * d);
float3 col = Scene.rgb;
if (abs(SM.x - 10.0) > 0.5)
{
    float bed = max((Sea.x - P.z) * 0.01, 0.0);
    float2 q = P.xy * 0.01;
    float c1 = sin(q.x * 3.1 + Sea.y * 1.7 + sin(q.y * 2.3 + Sea.y)) * sin(q.y * 2.9 - Sea.y * 1.3 + sin(q.x * 1.9 - Sea.y * 0.7));
    float c2 = sin(q.x * 4.7 - Sea.y * 1.1 + sin(q.y * 3.7 - Sea.y * 0.9)) * sin(q.y * 5.3 + Sea.y * 1.4);
    float caustic = (pow(1.0 - abs(c1), 8.0) + 0.6 * pow(1.0 - abs(c2), 10.0)) * 1.4 * exp(-0.25 * bed) * saturate(N.z) * Light;
    col *= 1.0 + caustic;
}
return col * T + fogc * (1.0 - T);
""" % (H.ABSORPTION + H.SCATTERING)

# the engine's View in the previews (the underwater nodes read the directional light from it) and HLSL's refract
VIEW_LIB = r"""
struct FViewStub { float4 DirectionalLightDirection; float4 DirectionalLightColor; uint StateFrameIndexMod8; };
static FViewStub View;
static inline float3 refract(float3 i, float3 n, float eta)
{
    float c = -dot(n, i), k = 1.f - eta * eta * (1.f - c * c);
    return k < 0.f ? float3{0.f, 0.f, 0.f} : eta * i + (eta * c - std::sqrt(k)) * n;
}
"""

UNDER_INS = [("float4", "Scene"), ("float4", "N"), ("float4", "SM"), ("float3", "P"), ("float3", "Cam"), ("float4", "Sea"),
             ("float4", "WaterColor"), ("float", "Bright"), ("float", "Light")]

PIX = [("float2", "XY"), ("float3", "V"), ("Texture2D", "Tab"), ("Texture2D", "Dep"), ("float4", "Clock"), ("float4", "SP"),
       ("float4", "Rect"), ("float", "LandX"), ("float", "Tide"), ("float4", "Wind"), ("float4", "Drift"), ("float4", "Glit"),
       ("float4", "CalmA"), ("float4", "CalmB")]
NODES = [
    ("Vertex", H.VERTEX_HLSL, "float3", [("float3", "Pos"), ("float3", "Cam"), ("Texture2D", "Tab"), ("Texture2D", "Dep"), ("float4", "Clock"),
                                        ("float4", "SP"), ("float4", "Rect"), ("float", "LandX"), ("float", "Tide"), ("float4", "CalmA"),
                                        ("float4", "CalmB")]),
    ("Pixel", H.PIXEL_HLSL, "float4", PIX),
    ("Surf", H.SURF_HLSL, "float", [("float3", "Pos"), ("float4", "Clock"), ("float", "Depth"), ("float2", "Bed"), ("float4", "SP"), ("float4", "Rect")]),
    ("Foam", "float2 p = Pos.xy * 0.01; return Lyud.Lace(p, Clock.x, saturate(max(S, W) * 1.6 * (1.0 + 0.8 * Look.y)), Foot);",
     "float", [("float", "S"), ("float", "W"), ("float3", "Pos"), ("float4", "Clock"), ("float4", "Look"), ("float", "Foot")]),
    ("ClearNew", H.clear_hlsl(), "float3", [("float3", "K"), ("float2", "B")]),
    ("ClearMain", MAIN_CLEAR, "float3", [("float3", "K"), ("float2", "B")]),
    ("UnderRay", H.UNDER_RAY_HLSL, "float4", [("float3", "N"), ("float3", "V"), ("float", "Slope")]),
    ("UnderMain", MAIN_UNDERWATER, "float3", UNDER_INS),
    ("UnderNew", H.UNDERWATER_HLSL % (H.ABSORPTION + H.SCATTERING), "float3",
     UNDER_INS + [("float4", "Tint"), ("float4", "UK"), ("float", "Open"), ("float2", "Pix")]),
]
# M_SeaRock before round 11 (make_sea_materials.rock_material), for the left half of `rocks`
MAIN_ROCK = r"""
float3 p = P * 0.08;
float s = frac(sin(dot(floor(p), float3(12.9898, 78.233, 37.719))) * 43758.5453);
float3 base = Tint.rgb * (0.6 + 0.8 * G) * (0.75 + 0.5 * s) * (0.85 + 0.3 * Rnd);
float film = saturate(N.z) * 0.5 * Film;
return lerp(base, float3(0.09, 0.11, 0.04), film);
"""
ROCK_INS = [("float3", "P"), ("float3", "N"), ("float4", "Tint"), ("float", "G"), ("float", "Rnd"), ("float", "Film")]
NODES += [
    ("RockMain", MAIN_ROCK, "float3", ROCK_INS),
    # (the preview passes the pixel's footprint: its ddx / ddy are stubs)
    ("RockNew", H.ROCK_HLSL.replace("max(length(ddx(q)), length(ddy(q)))", "Foot"), "float3",
     ROCK_INS + [("float", "Silt"), ("float", "Crust"), ("float", "Stone"), ("float", "Foot")]),
]
LIBS = [H.GUST_LIB, VIEW_LIB, H.UNDERWATER_LIB]

VIEW = r"""
static void put(std::vector<float>& img, int W, int x, int y, float3 c) { img[(y * W + x) * 3] = c.x; img[(y * W + x) * 3 + 1] = c.y; img[(y * W + x) * 3 + 2] = c.z; }
static void save(const char* path, const std::vector<float>& img, int W, int H)
{
    FILE* f = fopen(path, "wb");
    fprintf(f, "P6 %%d %%d 255\n", W, H);
    for (size_t i = 0; i < img.size(); ++i)
    {
        float l = img[i];
        float m = l * (2.51f * l + 0.03f) / (l * (2.43f * l + 0.59f) + 0.14f);   // ACES fit
        fputc((int)(powf(saturate(m), 1.f / 2.2f) * 255.f + 0.5f), f);
    }
    fclose(f);
}
static float3 skyc(float dz) { float h = 1.f - saturate(dz); return float3{0.20f + 0.16f * h, 0.30f + 0.12f * h, 0.52f + 0.02f * h}; }

// the cliff view: eye 22 m up, the shore along x at y = 20 m, the bed falling offshore with two bars; tide lifts the water
static void shallows(const char* path)
{
    const int W = 480, Hh = 270;
    std::vector<float> img(W * 2 * Hh * 2 * 3, 0.f);
    const float3 sun = float3{1.0f, 0.95f, 0.85f} * 1.3f, amb = float3{0.30f, 0.38f, 0.52f}, sand = float3{0.42f, 0.36f, 0.26f};
    for (int half = 0; half < 2; ++half)
    for (int tideRow = 0; tideRow < 2; ++tideRow)
    {
        const float tide = tideRow ? 0.f : -1.2f;
        const float3 KA = half ? float3{%(na)s} : float3{%(ma)s};
        const float3 KS = half ? float3{%(ns)s} : float3{%(ms)s};
        for (int y = 0; y < Hh; ++y)
        for (int x = 0; x < W; ++x)
        {
            float3 d = normalize(float3{(x / (float)W * 2.f - 1.f) * 0.7f, 1.f, (1.f - y / (float)Hh * 2.f) * 0.7f * (float)Hh / W - 0.1f});
            float3 c;
            if (d.z > -1e-3f) c = skyc(d.z);
            else
            {
                float t = 22.f / -d.z;
                float px = d.x * t, py = d.y * t;
                float off = py - 20.f;
                float bed = off * 0.05f + 0.7f * powf(sinf(off / 22.f), 2.f) * saturate(off / 40.f) + 0.25f * sinf(px / 11.f + off / 29.f);
                float B = bed + tide;
                if (B <= 0.f) c = sand * (sun * 0.75f + amb) * (B > -0.4f ? 0.75f : 1.f);   // wet sand near the line
                else
                {
                    float2 b2 = float2{B, 1.f};
                    float3 a = half ? ClearNew(KA, b2) : ClearMain(KA, b2);
                    float3 s = half ? ClearNew(KS, b2) : ClearMain(KS, b2);
                    a *= 100.f; s *= 100.f;   // back to per metre
                    float3 e = a + s;
                    float sinT = -d.z, sinR = sqrtf(1.f - (1.f - sinT * sinT) / (1.33f * 1.33f));
                    float3 T = exp(-e * (B / sinR));
                    float3 Ts = exp(-e * B);
                    float3 ins = s / max(e, 1e-6f) * (float3{1.f, 1.f, 1.f} - T) * (sun * 0.35f + amb);
                    float3 floor_ = sand * (sun * 0.75f * Ts + amb) * T;
                    float F = 0.02f + 0.98f * powf(1.f - sinT, 5.f);
                    c = (ins + floor_) * (1.f - F) + skyc(-d.z * 0.5f) * F;
                }
            }
            put(img, W * 2, x + half * W, y + tideRow * Hh, c * 0.55f);
        }
    }
    save(path, img, W * 2, Hh * 2);
}

// from 6 m above: a row of piles (0.4 m) in 3 m of water and a boulder awash; the scene's water thickness under each
// pixel, the depth map's 3 m everywhere (it knows only the landscape)
static void contact(const char* path)
{
    const int W = 640, Hh = 360;
    std::vector<float> img(W * Hh * 3, 0.f);
    const float foot = 16.f / W;
    for (int y = 0; y < Hh; ++y)
    for (int x = 0; x < W; ++x)
    {
        float2 p = float2{(x - W * 0.5f) * foot, (y - Hh * 0.5f) * foot};
        float th = 3.f, solid = 0.f;
        for (int i = -3; i <= 3; ++i)
        {
            float r = length(p - float2{i * 2.2f, -1.5f}) - 0.2f;
            if (r < 0.f) solid = 1.f;
            th = min(th, max(r, 0.f) * 1.4f);   // a view ray at ~55 deg meets the pile that far down
        }
        float rb = length(p - float2{3.f, 2.6f}) - 1.1f;
        if (rb < 0.f) th = min(th, 0.3f + 0.4f * (1.f + rb / 1.1f) * 0.f + 0.3f * (-rb));   // awash: 0.3 m over its crown
        else th = min(th, 0.3f + rb * 1.6f);
        float3 water = float3{0.035f, 0.06f, 0.06f};
        float3 c = water;
        if (solid > 0.f) c = float3{0.12f, 0.1f, 0.08f};
        else
        {
            float3 pos = float3{p.x * 100.f, p.y * 100.f, 0.f};
            float4 clock = float4{40.f, 128.f, 0.25f, 25.f}, sp = float4{0.8f, 1.2f, 64.f, 48.f};
            float s = Surf(pos, clock, th * 100.f, float2{3.f, 1.f}, sp, float4{0.f, 0.f, 1.f, 1.f});
            float f = Foam(s, 0.f, pos, clock, float4{0.f, 0.f, 0.f, 0.f}, foot);
            c = lerp(water, float3{0.8f, 0.82f, 0.8f}, f * 0.9f);
        }
        put(img, W, x, y, c);
    }
    save(path, img, W, Hh);
}

int main(int argc, char** argv)
{
    if (argc < 3) return 0;
    if (argv[1][0] == 's') shallows(argv[2]);
    else contact(argv[2]);
    return 0;
}
"""

# A diver's views of a sandy bed falling offshore (sand ripples, boulders with a green film, a few eelgrass blades),
# the flat surface overhead drawn as the sea material's underside would be (Snell's window, total reflection). The
# scene is lit as the engine lights it (as if in air: sun x N.L with the boulders' shadows, the sky's ambient) and
# then handed to the two post-process nodes. Rows: (sun altitude, eye depth, yaw from the sun, pitch, weather).
UNDER_VIEW = r"""
static void put(std::vector<float>& img, int W, int x, int y, float3 c) { img[(y * W + x) * 3] = c.x; img[(y * W + x) * 3 + 1] = c.y; img[(y * W + x) * 3 + 2] = c.z; }
static void save(const char* path, const std::vector<float>& img, int W, int H)
{
    FILE* f = fopen(path, "wb");
    fprintf(f, "P6 %%d %%d 255\n", W, H);
    for (size_t i = 0; i < img.size(); ++i)
    {
        float l = img[i];
        float m = l * (2.51f * l + 0.03f) / (l * (2.43f * l + 0.59f) + 0.14f);
        fputc((int)(powf(saturate(m), 1.f / 2.2f) * 255.f + 0.5f), f);
    }
    fclose(f);
}
static const float EXPOSURE = %(exposure)s;
struct Rock { float3 c; float r; };
static const Rock rocks[] = {{{-2.5f, 9.f, -6.9f}, 1.1f}, {{3.f, 14.f, -7.2f}, 1.4f}, {{0.8f, 6.5f, -6.55f}, 0.5f},
                             {{-6.f, 18.f, -7.8f}, 1.6f}, {{6.5f, -6.f, -6.0f}, 1.0f}, {{-3.f, -9.f, -5.6f}, 0.9f},
                             {{1.f, 87.f, -9.1f}, 0.8f}, {{-1.8f, 84.f, -9.0f}, 0.6f}};
static float bedZ(float x, float y)
{
    float z = -6.4f - 0.03f * y + 0.35f * sinf(x * 0.11f + y * 0.05f);
    z += 0.05f * sinf(x * 1.3f + 0.4f * sinf(y * 0.6f)) + 0.025f * sinf(x * 2.9f - y * 0.8f);
    return z;
}
static bool hitSphere(float3 o, float3 d, const Rock& k, float& t)
{
    float3 oc = o - k.c; float b = dot(oc, d), c = dot(oc, oc) - k.r * k.r, h = b * b - c;
    if (h < 0.f) return false;
    t = -b - sqrtf(h);
    return t > 0.f;
}
static bool shadowed(float3 p, float3 s)
{
    float t;
    for (const Rock& k : rocks) if (hitSphere(p + s * 0.02f, s, k, t)) return true;
    return false;
}
struct Cond { float alt, depth, yaw, pitch; int weather; float cy; };   // weather 0 clear, 1 overcast, 2 dusk, 3 summer murk
static void under(const char* path)
{
    // the bed lies ~6.4 m down at y = 0, 0.3 m deeper every 10 m of y
    const Cond rows[] = {{45.f, 4.f, 25.f, -4.f, 0, 0.f}, {45.f, 3.5f, 160.f, -25.f, 0, 0.f}, {45.f, 3.f, 5.f, 38.f, 0, 0.f},
                         {45.f, 7.5f, 120.f, -55.f, 0, 80.f}, {45.f, 5.f, 25.f, -8.f, 1, 0.f}, {6.f, 4.f, 10.f, 6.f, 2, 0.f},
                         {40.f, 4.f, 25.f, -4.f, 3, 0.f}};
    const int NR = sizeof(rows) / sizeof(rows[0]);
    const int W = 400, Hh = 225;
    std::vector<float> img(W * 2 * Hh * NR * 3, 0.f);
    const float3 sand = float3{0.42f, 0.36f, 0.26f}, stone = float3{0.22f, 0.22f, 0.2f};
    const float3 baseWC = float3{%(wc)s};
    for (int r = 0; r < NR; ++r)
    {
        const Cond C = rows[r];
        float ea = C.alt * 3.14159f / 180.f;
        float3 S = float3{0.f, cosf(ea), sinf(ea)};
        View.DirectionalLightDirection = float4{-S.x, -S.y, -S.z, 0.f};
        float3 sunE = float3{1.0f, 0.95f, 0.85f} * 2.2f, amb = float3{0.30f, 0.38f, 0.52f} * 0.55f;
        float light = 1.f;
        float4 wc = float4{baseWC.x, baseWC.y, baseWC.z, 1.f}, tint = float4{1.f, 1.f, 1.f, 1.f}, uk = float4{0.f, %(shafts)d.f, 1.f, 0.35f};
        if (C.weather == 1) { sunE *= 0.f; amb = float3{0.42f, 0.44f, 0.47f} * 0.75f; float g = dot(baseWC, float3{0.33f, 0.33f, 0.34f});
                              float3 w = lerp(baseWC, float3{g, g, g}, 0.35f) * 0.75f; wc = float4{w.x, w.y, w.z, 1.f}; tint.w = 0.f; }
        if (C.weather == 2) { sunE = float3{1.0f, 0.62f, 0.32f} * 1.4f; amb = float3{0.36f, 0.30f, 0.34f} * 0.45f; light = 0.75f;
                              float3 w = baseWC * float3{1.17f, 1.f, 0.82f}; wc = float4{w.x, w.y, w.z, 1.f}; tint = float4{1.14f, 0.97f, 0.79f, 1.f}; }
        if (C.weather == 3) { float3 w = lerp(baseWC, float3{0.17f, 0.27f, 0.17f}, 0.35f); wc = float4{w.x, w.y, w.z, 1.f}; uk.x = 0.06f; }
        float yaw = C.yaw * 3.14159f / 180.f, pitch = C.pitch * 3.14159f / 180.f;
        float3 fwd = float3{sinf(yaw) * cosf(pitch), cosf(yaw) * cosf(pitch), sinf(pitch)};
        float3 right = normalize(cross(fwd, float3{0.f, 0.f, 1.f}));
        float3 up = cross(right, fwd);
        float3 cam = float3{0.f, C.cy, -C.depth};
        for (int half = 0; half < 2; ++half)
        for (int y = 0; y < Hh; ++y)
        for (int x = 0; x < W; ++x)
        {
            float u = (x + 0.5f) / W * 2.f - 1.f, v = 1.f - (y + 0.5f) / Hh * 2.f;
            float3 d = normalize(fwd + right * u * 0.75f + up * v * 0.75f * Hh / W);
            float t = 1e9f, tt; float3 n = float3{0.f, 0.f, 1.f}; int what = -1;
            for (const Rock& k : rocks) if (hitSphere(cam, d, k, tt) && tt < t) { t = tt; what = 1; n = normalize(cam + d * tt - k.c); }
            // the bed: march, then bisect
            float tb = 0.f, prev = 0.f;
            for (float s = 0.05f; s < 90.f; s *= 1.02f)
            {
                float3 q = cam + d * s;
                if (q.z > 0.f) break;
                if (q.z < bedZ(q.x, q.y)) { float a = prev, b = s; for (int i = 0; i < 20; ++i) { float m = 0.5f * (a + b); float3 qm = cam + d * m; if (qm.z < bedZ(qm.x, qm.y)) b = m; else a = m; } tb = b; break; }
                prev = s;
            }
            if (tb > 0.f && tb < t)
            {
                t = tb; what = 0;
                float3 q = cam + d * t; float e = 0.02f;
                n = normalize(float3{bedZ(q.x - e, q.y) - bedZ(q.x + e, q.y), bedZ(q.x, q.y - e) - bedZ(q.x, q.y + e), 2.f * e});
            }
            float ts = d.z > 0.f ? -cam.z / d.z : 1e9f;
            float4 sm = float4{1.f, 0.f, 0.f, 0.f};
            float3 sc, P;
            if (ts < t || what < 0)
            {
                // the surface's underside: the window (sky x n^2 x transmission, the sun's glitter) or the deep mirrored
                t = ts < 1e8f ? ts : 300.f;
                P = cam + d * t;
                sm.x = 10.f;
                float ci = max(d.z, 0.f), s2 = 1.7689f * (1.f - ci * ci);
                float3 down = wc.xyz * light * exp(-float3{%(ab)s} * 0.5f) * 0.6f;
                if (s2 < 1.f)
                {
                    float ct = sqrtf(1.f - s2), rs = (1.33f * ci - ct) / (1.33f * ci + ct), rp = (1.33f * ct - ci) / (1.33f * ct + ci);
                    float tr = 1.f - 0.5f * (rs * rs + rp * rp);
                    float3 ta = normalize(float3{d.x * 1.33f, d.y * 1.33f, ct});
                    float h = 1.f - saturate(ta.z);
                    float3 sky = (C.weather == 1 ? float3{0.5f, 0.52f, 0.55f} : float3{0.20f + 0.16f * h, 0.30f + 0.12f * h, 0.52f + 0.02f * h}) * light;
                    float cs = saturate(dot(ta, S)), w = 0.06f;
                    float lobe = expf(-(1.f - cs) * 2.f / (w * w)) / (3.14159f * w * w);
                    sc = (sky * 1.7689f + sunE * min(lobe, 200.f) * 0.05f) * tr + down * (1.f - tr);
                }
                else sc = down;
            }
            else
            {
                P = cam + d * t;
                float3 alb;
                if (what == 0) { float pat = 0.85f + 0.15f * sinf(P.x * 0.7f) * sinf(P.y * 0.53f); alb = sand * pat; }
                else alb = lerp(stone, float3{0.09f, 0.12f, 0.04f}, saturate(n.z) * 0.6f);
                float nl = max(dot(n, S), 0.f) * (shadowed(P, S) ? 0.f : 1.f);
                sc = alb * (sunE * nl + amb * (0.6f + 0.4f * n.z)) * light;
            }
            float4 scene = float4{sc.x, sc.y, sc.z, 1.f}, nn = float4{n.x, n.y, n.z, 0.f}, sea = float4{0.f, 37.f, 0.6f, 25.f};
            float3 Pc = P * 100.f, Cc = cam * 100.f;
            float3 o = half ? UnderNew(scene, nn, sm, Pc, Cc, sea, wc, 1.f, light, tint, uk, 1.f, float2{(float)x, (float)y})
                            : UnderMain(scene, nn, sm, Pc, Cc, sea, float4{baseWC.x, baseWC.y, baseWC.z, 1.f}, 1.f, light);
            put(img, W * 2, x + half * W, y + r * Hh, o * EXPOSURE);
        }
    }
    save(path, img, W * 2, Hh * NR);
}

int main(int argc, char** argv)
{
    if (argc < 3) return 0;
    under(argv[2]);
    return 0;
}
"""

# A diver 4 m down, 3-7 m from a few stones on the sand (the seabed's boulders, a slab, cobbles and a shell patch):
# M_SeaRock before (left) and now (right), lit by the sun as the engine lights it, through PP_LyudUnderwater (now's).
ROCK_VIEW = UNDER_VIEW.split("struct Rock {")[0] + r"""
struct Stone { float3 c; float3 r; float key; float kind; };   // kind 0 boulder, 1 cobble, 2 shell
static const Stone st[] = {{{-1.6f, 5.0f, -6.55f}, {0.9f, 0.8f, 0.6f}, 0.05f, 0.f}, {{0.9f, 6.2f, -6.6f}, {1.1f, 0.75f, 0.55f}, 0.42f, 0.f},
                           {{2.9f, 8.0f, -6.7f}, {0.8f, 0.7f, 0.5f}, 0.63f, 0.f}, {{-3.8f, 9.5f, -6.8f}, {1.4f, 1.0f, 0.5f}, 0.8f, 0.f},
                           {{0.1f, 3.6f, -6.45f}, {0.35f, 0.3f, 0.2f}, 0.95f, 0.f}, {{-0.6f, 3.0f, -6.47f}, {0.12f, 0.1f, 0.07f}, 0.3f, 1.f},
                           {{-0.3f, 2.8f, -6.47f}, {0.09f, 0.08f, 0.05f}, 0.7f, 1.f}, {{-0.9f, 3.3f, -6.47f}, {0.1f, 0.09f, 0.06f}, 0.52f, 1.f},
                           {{0.6f, 2.7f, -6.43f}, {0.04f, 0.035f, 0.012f}, 0.2f, 2.f}, {{0.75f, 2.9f, -6.43f}, {0.03f, 0.03f, 0.01f}, 0.6f, 2.f}};
static float bedZ(float x, float y) { return -6.4f - 0.03f * y + 0.05f * sinf(x * 1.3f + 0.4f * sinf(y * 0.6f)); }
// a stone: an ellipsoid with lumps and a flat fracture face or two
static float sdf(const Stone& k, float3 p)
{
    float3 q = (p - k.c) / k.r;
    float lump = 0.08f * sinf(q.x * 3.1f + k.key * 9.f) * sinf(q.y * 2.7f) * cosf(q.z * 3.3f - k.key * 5.f);
    float d = (length(q) - 1.f - lump) * min(k.r.x, min(k.r.y, k.r.z));
    if (k.kind < 0.5f)
    {
        float3 n1 = normalize(float3{cosf(k.key * 20.f), sinf(k.key * 20.f), 0.5f});
        d = max(d, (dot(p - k.c, n1) - 0.55f * length(k.r * n1)));
        d = max(d, (p.z - k.c.z - 0.75f * k.r.z));
    }
    return d;
}
static void rocks(const char* path)
{
    const int W = 480, Hh = 270, NR = 2;
    std::vector<float> img(W * 2 * Hh * NR * 3, 0.f);
    const float3 sand = float3{0.42f, 0.36f, 0.26f};
    const float3 baseWC = float3{%(wc)s};
    for (int r = 0; r < NR; ++r)
    {
        float ea = 45.f * 3.14159f / 180.f;
        float3 S = normalize(float3{0.3f, r == 0 ? cosf(ea) : -cosf(ea), sinf(ea)});
        View.DirectionalLightDirection = float4{-S.x, -S.y, -S.z, 0.f};
        float3 sunE = float3{1.0f, 0.95f, 0.85f} * 2.2f, amb = float3{0.30f, 0.38f, 0.52f} * 0.55f;
        float4 wc = float4{baseWC.x, baseWC.y, baseWC.z, 1.f}, tint = float4{1.f, 1.f, 1.f, 1.f}, uk = float4{0.f, 0.f, 1.f, 0.35f};
        float3 cam = r == 0 ? float3{0.f, -0.5f, -4.f} : float3{0.2f, 1.2f, -5.6f};
        float3 at = r == 0 ? float3{0.f, 6.5f, -6.6f} : float3{-0.2f, 3.8f, -6.5f};
        float3 fwd = normalize(at - cam);
        float3 right = normalize(cross(fwd, float3{0.f, 0.f, 1.f}));
        float3 up = cross(right, fwd);
        const float fov = r == 0 ? 0.75f : 0.6f;
        for (int half = 0; half < 2; ++half)
        for (int y = 0; y < Hh; ++y)
        for (int x = 0; x < W; ++x)
        {
            float u = (x + 0.5f) / W * 2.f - 1.f, v = 1.f - (y + 0.5f) / Hh * 2.f;
            float3 d = normalize(fwd + right * u * fov + up * v * fov * Hh / W);
            float t = 0.02f; int hit = -1; float3 p = cam;
            for (int i = 0; i < 260 && t < 60.f; ++i)
            {
                p = cam + d * t;
                float best = p.z - bedZ(p.x, p.y);
                int w = -2;
                for (int k = 0; k < (int)(sizeof(st) / sizeof(st[0])); ++k) { float e = sdf(st[k], p); if (e < best) { best = e; w = k; } }
                if (best < 0.002f) { hit = w; break; }
                t += max(best * 0.7f, 0.004f);
            }
            float3 n = float3{0.f, 0.f, 1.f};
            float3 sc;
            float4 sm = float4{1.f, 0.f, 0.f, 0.f};
            if (hit == -1) { sm.x = 10.f; p = cam + d * 60.f; sc = wc.xyz * exp(-float3{%(ab)s} * 0.5f) * 0.6f; }
            else
            {
                const float e = 0.003f;
                if (hit >= 0)
                {
                    const Stone& k = st[hit];
                    n = normalize(float3{sdf(k, p + float3{e, 0, 0}) - sdf(k, p - float3{e, 0, 0}), sdf(k, p + float3{0, e, 0}) - sdf(k, p - float3{0, e, 0}),
                                         sdf(k, p + float3{0, 0, e}) - sdf(k, p - float3{0, 0, e})});
                }
                // the sun's shadow: a short march toward it
                float sh = 1.f, ts = 0.03f;
                for (int i = 0; i < 40 && ts < 4.f; ++i)
                {
                    float3 q = p + S * ts; float best = 1e9f;
                    for (int k = 0; k < (int)(sizeof(st) / sizeof(st[0])); ++k) best = min(best, sdf(st[k], q));
                    if (best < 0.001f) { sh = 0.f; break; }
                    ts += max(best, 0.01f);
                }
                float3 alb;
                if (hit < 0) alb = sand * (0.9f + 0.1f * sinf(p.x * 9.f) * sinf(p.y * 7.f));
                else
                {
                    const Stone& k = st[hit];
                    float3 P = p * 100.f;
                    float foot = t * 100.f * fov * 2.f / W;
                    bool shell = k.kind > 1.5f;
                    float4 tn = shell ? float4{0.75f, 0.68f, 0.58f, 1.f} : (k.kind > 0.5f ? float4{0.26f, 0.24f, 0.21f, 1.f} : float4{0.21f, 0.2f, 0.19f, 1.f});
                    float G = k.kind > 0.5f ? 0.3f + 0.7f * k.key : 0.5f;
                    alb = half ? RockNew(P, n, tn, G, k.key, shell ? 0.f : 1.f, k.kind > 0.5f ? 0.3f : 0.6f, shell ? 0.f : 1.f, shell ? 0.f : 1.f, foot)
                               : RockMain(P, n, tn, G, k.key, shell ? 0.f : 1.f);
                }
                sc = alb * (sunE * max(dot(n, S), 0.f) * sh + amb * (0.6f + 0.4f * n.z));
            }
            float4 scene = float4{sc.x, sc.y, sc.z, 1.f}, nn = float4{n.x, n.y, n.z, 0.f}, sea = float4{0.f, 37.f, 0.6f, 25.f};
            float3 o = UnderNew(scene, nn, sm, p * 100.f, cam * 100.f, sea, wc, 1.f, 1.f, tint, uk, 1.f, float2{(float)x, (float)y});
            put(img, W * 2, x + half * W, y + r * Hh, o * EXPOSURE);
        }
    }
    save(path, img, W * 2, Hh * NR);
}

int main(int argc, char** argv)
{
    if (argc < 3) return 0;
    rocks(argv[2]);
    return 0;
}
"""


def vec(v):
    return ", ".join("%gf" % x for x in v)


def main():
    what = sys.argv[1] if len(sys.argv) > 1 else "check"
    base = os.path.join(REPO, "Saved", "HlslCheck", "sea")
    if what == "check":
        HC.build(HC.source(LIBS, NODES), base)
        print("sea hlsl: %d custom nodes compile" % len(NODES))
        return
    if what == "under":
        view = UNDER_VIEW % {"wc": vec(H.UNDER_WATER_COLOR), "ab": vec(H.ABSORPTION), "shafts": int(os.environ.get("UNDER_SHAFTS", "4")),
                             "exposure": os.environ.get("UNDER_EXPOSURE", "0.55f")}
        exe = HC.build(HC.source(LIBS, NODES, view), base + "_under")
        out = sys.argv[2] if len(sys.argv) > 2 else base + "_under.png"
        subprocess.run([exe, what, out + ".ppm"], check=True)
        from PIL import Image
        Image.open(out + ".ppm").save(out)
        os.remove(out + ".ppm")
        print(out)
        return
    if what == "rocks":
        view = ROCK_VIEW % {"wc": vec(H.UNDER_WATER_COLOR), "ab": vec(H.ABSORPTION), "exposure": os.environ.get("UNDER_EXPOSURE", "0.55f")}
        exe = HC.build(HC.source(LIBS, NODES, view), base + "_rocks")
        out = sys.argv[2] if len(sys.argv) > 2 else base + "_rocks.png"
        subprocess.run([exe, what, out + ".ppm"], check=True)
        from PIL import Image
        Image.open(out + ".ppm").save(out)
        os.remove(out + ".ppm")
        print(out)
        return
    if what in ("shallows", "contact"):
        view = VIEW % {"na": vec(H.ABSORPTION), "ns": vec(H.SCATTERING), "ma": vec(MAIN_ABS), "ms": vec(MAIN_SCA)}
        exe = HC.build(HC.source(LIBS, NODES, view), base + "_view")
        out = sys.argv[2] if len(sys.argv) > 2 else base + "_" + what + ".png"
        subprocess.run([exe, what, out + ".ppm"], check=True)
        from PIL import Image
        Image.open(out + ".ppm").save(out)
        os.remove(out + ".ppm")
        print(out)
        return
    sys.exit(__doc__)


if __name__ == "__main__":
    main()
