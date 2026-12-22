#!/usr/bin/env python3
"""Checks the rain's and the clouds' Custom HLSL (rain_hlsl.py, sky/cloud_hlsl.py VOLUME_HLSL) by compiling it as C++
(tools/hlslcxx) and previews main's rainy-day look beside this one.

  python3 tools/rainfog/rain_view.py check
  python3 tools/rainfog/rain_view.py puddles out.png   main's wet ground | this one: eye 1.7 m up, a grey rainy sky
  python3 tools/rainfog/rain_view.py scud out.png      a raining nimbostratus from the beach: scud off | on

`puddles` lays the wet decal (WET_HLSL's own WetLayer for this branch; main's blend kept here) over a terrain of
tilted 2 m triangles (as the landscape's facets are) and shades it simply: diffuse under an overcast, the specular
mirror of a sky with a brighter horizon, a row of dark houses and a few lit windows, blurred by the roughness, with
water's Fresnel. It judges where the ground shines and how the puddles mirror, not the engine's exposure.
`scud` ray-marches VOLUME_HLSL itself with a procedural stand-in for the cloud noise volume (the real one is an LFS
texture), lit flat: the shapes under the deck, not the light.
"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "hlslcxx"))
sys.path.insert(0, os.path.join(REPO, "tools", "sky"))
import hlslcxx as HC  # noqa: E402
import rain_hlsl as R  # noqa: E402
import cloud_hlsl as CH  # noqa: E402

# what a cloud material needs beyond hlslcxx's prelude
EXTRA = r"""
static inline float2 sin(float2 a) { return vmap(a, std::sin); }
static inline float3 sin(float3 a) { return vmap(a, std::sin); }
static inline float3 cos(float3 a) { return vmap(a, std::cos); }
static inline float2 lerp(float2 a, float2 b, float2 t) { return a + (b - a) * t; }
struct float2x2 { float m[4]; float2x2(float a, float b, float c, float d) : m{a, b, c, d} {} };
static inline float2 min(float2 a, float2 b) { return vmap2(a, b, min); }
static inline float2 mul(float2x2 M, float2 v) { return float2{M.m[0] * v.x + M.m[1] * v.y, M.m[2] * v.x + M.m[3] * v.y}; }
struct FMaterialPixelParameters { float AltitudeCm = 0.f; };
static FMaterialPixelParameters Parameters;
static inline float MaterialExpressionCloudSampleAltitude(const FMaterialPixelParameters& P) { return P.AltitudeCm; }
// a stand-in for the cloud noise volumes: tiling value noise, two octaves, 0..1
static float VH(int x, int y, int z) { unsigned h = (unsigned)(x * 374761393 + y * 668265263 + z * 2147483647u); h = (h ^ (h >> 13)) * 1274126177u; return (h & 0xffffff) / 16777215.f; }
static float VN(float3 p)
{
    float3 f = floor(p), u = p - f; u = u * u * (3.f - 2.f * u);
    int x = (int)f.x & 15, y = (int)f.y & 15, z = (int)f.z & 15, x1 = (x + 1) & 15, y1 = (y + 1) & 15, z1 = (z + 1) & 15;   // wraps with the volume (16 cells)
    float a = lerp(lerp(VH(x, y, z), VH(x1, y, z), u.x), lerp(VH(x, y1, z), VH(x1, y1, z), u.x), u.y);
    float b = lerp(lerp(VH(x, y, z1), VH(x1, y, z1), u.x), lerp(VH(x, y1, z1), VH(x1, y1, z1), u.x), u.y);
    return lerp(a, b, u.z);
}
struct Texture3D
{
    float4 SampleLevel(SamplerState, float3 p, float) const
    {
        float3 q = fmod(fmod(p, 1.f) + 1.f, 1.f) * 16.f;
        float v = VN(q) * 0.65f + VN(fmod(q * 2.f + 5.f, 16.f)) * 0.35f;
        return float4{v, v, v, v};
    }
};
"""
VOL_ARGS = ["float3 P", "float3 Cam", "Texture3D Shape", "SamplerState ShapeSampler", "Texture3D Erosion", "SamplerState ErosionSampler"]
VOL_ARGS += ["float4 L%d%s" % (i, k) for i in (0, 1) for k in "ABCDE"]
VOL_ARGS += ["float4 Lens", "float4 LensDir", "float4 Misc", "float4 Flash"]

# main's wet blend (before the level puddles), for the left half of `puddles`
MAIN_WET = r"""
float puddle = smoothstep(th, th + 0.12, nz) * flat * step(0.01, Wet.y);
float op = lerp(Wet.x * lerp(0.32, 0.55, flat), 0.93, puddle);
Rough = lerp(0.16, 0.04, puddle);
Up = 0.0;
return float4(0.0, 0.0, 0.0, op);
"""

NODES = [
    ("Wet", R.WET_HLSL, "float", [("float3", "P"), ("float3", "V"), ("float", "T"), ("float4", "Wet"), ("float4", "RoofP"), ("Texture2D", "Roof")]),
    ("DropWpo", R.DROP_WPO, "float3", [("float2", "C"), ("float2", "R1"), ("float2", "R2"), ("float3", "Cam"), ("float3", "Pos"), ("float", "T"),
                                       ("float4", "Box"), ("float4", "Wind"), ("float4", "RoofP"), ("Texture2D", "Roof")]),
    ("SplashWpo", R.SPLASH_WPO, "float3", [("float2", "C"), ("float2", "R1"), ("float2", "R2"), ("float3", "Cam"), ("float3", "Pos"), ("float", "T"),
                                           ("float4", "Box"), ("float4", "RoofP"), ("Texture2D", "Roof")]),
    ("SeaRings", R.SEA_RINGS, "float3", [("float3", "N"), ("float2", "XY"), ("float", "T"), ("float4", "Rain")]),
]


LIBS = [R.ROOF_LIB, R.RINGS_LIB, R.WET_LIB]


def cxx(code):
    """hlslcxx's rewrite, the libraries taken out (compiled once) and HLSL's out parameters as references"""
    for lib in LIBS:
        code = code.replace(lib, "")
    return re.sub(r"\bout (float\w*) ", r"\1& ", HC.cxx(code))


def wet_node():
    # the Wet node's additional outputs (Rough, Nrm, Col) are out parameters in C++
    code = cxx(R.WET_HLSL)
    return "static float Wet(float3 P, float3 V, float T, float4 Wet, float4 RoofP, Texture2D Roof, SamplerState RoofSampler, " \
           "float& Rough, float3& Nrm, float3& Col)\n{\n%s\n}\n" % code


def main_wet_node():
    return "static float4 MainWet(float nz, float th, float flat, float4 Wet, float& Rough, float& Up)\n{\n%s\n}\n" % cxx(MAIN_WET)


def src(view=None):
    body = [HC.PRELUDE, EXTRA] + [re.sub(r"\bout (float\w*) ", r"\1& ", HC.cxx(lib)) for lib in LIBS]
    body.append(wet_node())
    body.append(main_wet_node())
    for n in NODES[1:]:
        node = HC.node(n[0], "@@", n[2], n[3])
        body.append(node.replace("@@", cxx(n[1])))
    body.append("static float4 Volume(%s)\n{\n%s\n}\n" % (", ".join(VOL_ARGS), cxx(CH.VOLUME_HLSL)))
    body.append(view if view else "int main() { return 0; }\n")
    return "\n".join(body)


VIEW = r"""
static void save(const char* path, const std::vector<float>& img, int W, int H, float expo)
{
    FILE* f = fopen(path, "wb");
    fprintf(f, "P6 %%d %%d 255\n", W, H);
    for (size_t i = 0; i < img.size(); ++i)
    {
        float l = img[i] * expo;
        float m = l * (2.51f * l + 0.03f) / (l * (2.43f * l + 0.59f) + 0.14f);
        fputc((int)(powf(saturate(m), 1.f / 2.2f) * 255.f + 0.5f), f);
    }
    fclose(f);
}
// the environment a puddle mirrors: an overcast brighter toward the horizon, a row of dark houses 60 m off with a few
// lit windows; rough = how blurred (mixes toward the mean)
static float3 env(float3 r, float rough)
{
    float up = saturate(r.z);
    float3 sky = lerp(float3{0.62f, 0.64f, 0.66f}, float3{0.38f, 0.40f, 0.44f}, powf(up, 0.6f));
    float az = atan2f(r.x, r.y);
    float roofH = 0.06f + 0.03f * floorf(fmodf(fabsf(az) * 9.f, 3.f));
    float3 c = sky;
    if (r.z < roofH && r.z > -0.02f && fabsf(az) < 1.1f)
    {
        c = float3{0.05f, 0.05f, 0.055f};
        float wx = fmodf(fabsf(az) * 40.f, 1.f), wz = fmodf(r.z * 60.f + 0.2f, 1.f);
        if (wx > 0.35f && wx < 0.65f && wz > 0.3f && wz < 0.7f && fmodf(floorf(fabsf(az) * 40.f) * 7.f, 5.f) < 1.f) c = float3{1.6f, 1.1f, 0.6f};
    }
    float3 mean = {0.42f, 0.43f, 0.45f};
    return lerp(c, mean, saturate(rough * 2.2f));
}
static float hsh(float x, float y) { float v = sinf(x * 127.1f + y * 311.7f) * 43758.5453f; return v - floorf(v); }
// the terrain: 2 m triangles, each tilted a little (the landscape's facets)
static float3 facet(float2 p)
{
    float2 c = floor(p / 2.f);
    float2 f = p / 2.f - c;
    float tri = f.x > f.y ? 1.f : 0.f;
    float a = (hsh(c.x + tri * 0.37f, c.y) - 0.5f) * 0.09f, b = (hsh(c.x, c.y + 0.71f + tri) - 0.5f) * 0.09f;
    return normalize(float3{a, b, 1.f});
}
// WET_HLSL's puddle noise at a ground point (m)
static float hh(float2 q, float a, float b) { float s = sinf(q.x * a + q.y * b) * 43758.5453f; return s - floorf(s); }
static float puddleNoise(float2 p)
{
    float2 g = p * 100.f / 260.f, gi = floor(g), gf = g - gi; gf = gf * gf * (3.f - 2.f * gf);
    float nz = lerp(lerp(hh(gi, 127.1f, 311.7f), hh(gi + float2{1, 0}, 127.1f, 311.7f), gf.x), lerp(hh(gi + float2{0, 1}, 127.1f, 311.7f), hh(gi + float2{1, 1}, 127.1f, 311.7f), gf.x), gf.y);
    float2 g2 = p * 100.f / 70.f, g2i = floor(g2), g2f = g2 - g2i; g2f = g2f * g2f * (3.f - 2.f * g2f);
    return nz * 0.7f + 0.3f * lerp(lerp(hh(g2i, 269.5f, 183.3f), hh(g2i + float2{1, 0}, 269.5f, 183.3f), g2f.x), lerp(hh(g2i + float2{0, 1}, 269.5f, 183.3f), hh(g2i + float2{1, 1}, 269.5f, 183.3f), g2f.x), g2f.y);
}
static void puddles(const char* path)
{
    const int Wt = 480, H = 320, W = Wt * 2;
    std::vector<float> img(W * H * 3, 0.f);
    const float4 wetp = {1.f, 1.f, 0.f, 0.f};   // soaked, puddles full, the rain stopped (calm mirrors)
    // stand 7 m short of the strongest puddle in a 300 m square, looking at it
    float2 best = {0.f, 0.f}; float bv = -1.f;
    for (int i = 0; i < 300; ++i) for (int j = 0; j < 300; ++j) { float2 q = float2{(float)i, (float)j}; float v = puddleNoise(q); if (v > bv) { bv = v; best = q; } }
    const float2 eye = best - float2{0.f, 7.f};
    for (int half = 0; half < 2; ++half)
    for (int y = 0; y < H; ++y)
    for (int x = 0; x < Wt; ++x)
    {
        float3 v = normalize(float3{(x / (float)Wt * 2.f - 1.f) * 0.6f, 1.f, (1.f - y / (float)H * 2.f) * 0.6f * H / (float)Wt - 0.14f});
        float3 c;
        if (v.z > -0.002f) c = env(v, 0.f);
        else
        {
            float t = 1.7f / -v.z;
            if (t > 400.f) t = 400.f;
            float2 p = eye + float2{v.x * t, v.y * t};
            float3 n = facet(p);
            float alb = 0.2f + 0.08f * hsh(floorf(p.x * 1.3f), floorf(p.y * 1.3f));     // packed earth and gravel
            float3 ground = float3{1.1f, 1.f, 0.85f} * alb;
            float nz = puddleNoise(p);
            float th = 1.f - 0.3f * wetp.y, flat = smoothstep(0.86f, 0.97f, n.z);
            float rough, up;
            float4 L = half ? WetLayer.Layer(nz, th, flat, wetp.x, wetp.y, 0.f, 1.f, rough, up) : MainWet(nz, th, flat, wetp, rough, up);
            float3 nn = normalize(lerp(n, float3{0.f, 0.f, 1.f}, up));
            float3 base = lerp(ground, float3{L.x, L.y, L.z}, L.w);
            float R = lerp(0.8f, rough, L.w);
            float3 nb = normalize(lerp(n, nn, L.w));
            float3 vv = -v;
            float3 r = 2.f * dot(nb, vv) * nb - vv;
            float cosv = saturate(dot(nb, vv));
            float F = 0.02f + 0.98f * powf(1.f - cosv, 5.f);
            // a rough surface spreads its mirror: less of it at grazing angles (a GGX-ish loss), all of it blurred
            float spec = F * (1.f - R) * (1.f - R);
            float3 amb = float3{0.42f, 0.43f, 0.46f} * (0.6f + 0.4f * nb.z);
            c = base * amb * (1.f - spec) + env(r.z < 0.f ? float3{r.x, r.y, 0.001f} : r, R) * spec;
        }
        for (int k = 0; k < 3; ++k) img[(y * W + x + half * Wt) * 3 + k] = c[k];
    }
    save(path, img, W, H, 1.1f);
}
static void scud(const char* path)
{
    const int Wt = 360, H = 240, W = Wt * 2;
    std::vector<float> img(W * H * 3, 0.f);
    Texture3D tex;
    SamplerState ss;
    for (int half = 0; half < 2; ++half)
    {
        // a nimbostratus 1.0-3.0 km in steady rain (ShapeOf: Ns row), drifting with a 10 m/s low wind from the west
        float4 A = {0.95f, 0.7f, 2.8f, 0.9f}, B = {5.f, 0.85f, 0.2f, 0.f}, C = {0.25f, 1.3f, 0.45f, 0.f}, D = {0.f, 0.f, 1.f, 0.f};
        float4 E = {1.f, 0.85f, 0.5f, half ? 1.f : 0.f};
        float4 Z = {0.f, 0.f, 0.f, 0.f}, Misc = {400.f, 60.f, 0.f, 0.f};
        float3 cam = {0.f, 0.f, 200.f};
        for (int y = 0; y < H; ++y)
        for (int x = 0; x < Wt; ++x)
        {
            float3 v = normalize(float3{(x / (float)Wt * 2.f - 1.f) * 0.7f, 1.f, (1.f - y / (float)H * 2.f) * 0.7f * H / (float)Wt + 0.32f});
            float3 sky = float3{0.30f, 0.31f, 0.33f};
            float3 col = {0.f, 0.f, 0.f};
            float T = 1.f;
            if (v.z > 0.01f)
            {
                // march from the ground to the deck's base and a little into it (km)
                float s0 = 0.f, s1 = 1.6f / v.z;
                const int N = 120;
                for (int i = 0; i < N && T > 0.02f; ++i)
                {
                    float s = s0 + (s1 - s0) * (i + 0.5f) / N;
                    float3 pk = float3{v.x * s, v.y * s, 0.002f + v.z * s};
                    Parameters.AltitudeCm = pk.z * 1e5f;
                    float4 d = Volume(pk * 1e5f, cam, tex, ss, tex, ss, A, B, C, D, E, Z, Z, Z, Z, Z, Z, Z, Misc, Z);
                    float st = d.x * 0.04f * 1000.f * (s1 - s0) / N * 0.25f;
                    float3 lit = float3{0.36f, 0.37f, 0.39f} * d.w + float3{0.05f, 0.05f, 0.055f} * d.y;   // the deck's glow (its share), the dim light under it
                    float tr = expf(-st);
                    col += T * lit * (1.f - tr);
                    T *= tr;
                }
            }
            else sky = float3{0.16f, 0.17f, 0.17f};   // the sea
            float3 c = col + sky * T;
            for (int k = 0; k < 3; ++k) img[(y * W + x + half * Wt) * 3 + k] = c[k];
        }
    }
    save(path, img, W, H, 1.5f);
}
int main(int argc, char** argv)
{
    if (argc < 3) return 0;
    if (argv[1][0] == 'p') puddles(argv[2]);
    else scud(argv[2]);
    return 0;
}
"""


def main():
    what = sys.argv[1] if len(sys.argv) > 1 else "check"
    base = os.path.join(REPO, "Saved", "HlslCheck", "rain")
    if what == "check":
        HC.build(src(), base)
        print("rain hlsl: wet, drops, splash, sea rings and the cloud volume compile")
        return
    if what in ("puddles", "scud"):
        exe = HC.build(src(VIEW.replace("%%", "%")), base + "_view")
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
