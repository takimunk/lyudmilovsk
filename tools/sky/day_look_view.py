#!/usr/bin/env python3
"""Checks the day sky's Custom HLSL (sky_hlsl.py DAY_SKY_HLSL, DAY_SKY_CAPTURE_HLSL) by compiling it as C++
(tools/hlslcxx) and previews main's day look beside this one: the dome's gradient and a cumulus heap ray-marched in
the red dwarf's light.

  python3 tools/sky/day_look_view.py check
  python3 tools/sky/day_look_view.py view out.png [sun altitude deg, default 20]

The atmosphere's luminance is not computed here: the dome's gradient is main's as measured off an in-game shot
(clouds_sheet.png, cumulus at 16:00: zenith sRGB ~(30, 50, 80), horizon ~(140, 140, 130)), and the cloud is lit as
the engine's volumetric cloud lights it, roughly: the sun (SunColor x the air's reddening x
CloudScatteredLuminanceScale) through the cloud's optical depth with the multiple-scattering octaves (contribution a^o,
occlusion b^o, eccentricity c^o of a two-lobe phase), plus the sky light (the captured dome's mean over the upper
hemisphere) x the cloud's ambient occlusion. Main: octaves 0.55 / 0.45 / 0.6, no silver, the dome as is. This branch:
0.7 / 0.35 / 0.55, CloudSilver 0.8, DaySky (1.5, 0.3, capture 0.5). It judges hue and contrast, not exposure.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "hlslcxx"))
import hlslcxx as HC  # noqa: E402
import sky_hlsl as SH  # noqa: E402

NODES = [("DaySky", SH.DAY_SKY_HLSL, "float3", [("float3", "L"), ("float3", "V"), ("float4", "D")]),
         ("DaySkyCapture", SH.DAY_SKY_CAPTURE_HLSL, "float3", [("float3", "L"), ("float3", "Lift"), ("float4", "D")])]

VIEW = r"""
static float3 srgb2lin(float r, float g, float b)
{
    auto f = [](float c) { c /= 255.f; return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); };
    return float3{f(r), f(g), f(b)};
}
// main's dome as measured (linear), by elevation
static float3 dome(float3 v)
{
    float up = saturate(v.z);
    float3 zen = srgb2lin(30, 50, 80), hor = srgb2lin(140, 140, 130);
    return lerp(hor, zen, powf(up, 0.45f));
}
static float hg(float c, float g) { return (1.f - g * g) / powf(1.f + g * g - 2.f * g * c, 1.5f) / (4.f * 3.14159f); }
// a cumulus heap: a flat base at z 0, rounded billows up to 1.2 km, ~1.6 km across (metres)
static float density(float3 p)
{
    if (p.z < 0.f || p.z > 1300.f) return 0.f;
    float d = 0.f;
    const float3 B[7] = {{0, 0, 350}, {-380, 60, 300}, {360, -40, 320}, {-120, 20, 700}, {180, 50, 650}, {30, -30, 1000}, {-420, -30, 120}};
    const float R[7] = {520, 360, 380, 380, 340, 280, 260};
    for (int i = 0; i < 7; ++i)
    {
        float3 q = p - B[i];
        q.z *= 1.15f;
        float n = sinf(p.x * 0.021f + 1.3f) * sinf(p.y * 0.019f) * sinf(p.z * 0.023f + 0.7f) * 60.f + sinf(p.x * 0.07f) * sinf(p.z * 0.06f + p.y * 0.05f) * 25.f;
        d = max(d, (R[i] + n - length(q)) / 120.f);
    }
    d = saturate(d) * saturate(p.z / 60.f);
    return d;
}
static float tauTo(float3 p, float3 l)
{
    float t = 0.f;
    for (int i = 1; i <= 12; ++i) t += density(p + l * (i * 70.f)) * 70.f;
    return t * 0.04f;
}
struct Look { float a, b, c; bool silver; bool lift; };
static void render(std::vector<float>& img, int W, int H, int ox, int Wt, const Look& L, float alt)
{
    const float3 sunColor = {1.f, 0.83f, 0.68f};
    float salt = alt * 3.14159f / 180.f;
    float3 l = normalize(float3{0.f, cosf(salt) * 0.7f, sinf(salt)});
    l = normalize(float3{-0.75f, -0.45f, sinf(salt) * 1.2f});   // from behind the viewer's left: the lit sides face us
    // the air's reddening of the light at this altitude (the engine's atmosphere does it, roughly)
    float am = 1.f / (sinf(salt) + 0.15f * powf(alt + 3.885f, -1.253f));
    float3 air = exp(-float3{0.03f, 0.06f, 0.13f} * (am - 1.f));
    float silverK = L.silver ? 0.8f * smoothstep(4.f, 14.f, alt) : 0.f;
    float Y = 0.2126f * sunColor.x + 0.7152f * sunColor.y + 0.0722f * sunColor.z;
    float3 silver = {lerp(1.f, Y / sunColor.x, silverK), lerp(1.f, Y / sunColor.y, silverK), lerp(1.f, Y / sunColor.z, silverK)};
    float3 sun = sunColor * air * silver * 5.f;
    float4 D = {L.lift ? smoothstep(3.f, 12.f, alt) : 0.f, 1.5f, 0.3f, 0.5f};
    // the sky light: the captured dome's mean over the upper hemisphere (cosine-weighted)
    float3 amb = {0.f, 0.f, 0.f};
    float wsum = 0.f;
    for (int i = 0; i < 64; ++i)
    {
        float z = (i + 0.5f) / 64.f;
        float3 v = {sqrtf(1.f - z * z), 0.f, z};
        float3 Ls = dome(v);
        float3 c = L.lift ? DaySkyCapture(Ls, DaySky(Ls, v, D), D) : Ls;
        amb += c * z; wsum += z;
    }
    amb = amb / wsum * 3.14159f * 0.55f;
    const float3 eye = {0.f, -5200.f, -1500.f};
    for (int y = 0; y < H; ++y)
    for (int x = 0; x < Wt; ++x)
    {
        float3 v = normalize(float3{(x / (float)Wt * 2.f - 1.f) * 0.55f, 1.f, (1.f - y / (float)H * 2.f) * 0.55f * H / (float)Wt + 0.42f});
        float3 sky = dome(v);
        if (L.lift) sky = DaySky(sky, v, D);
        float3 col = {0.f, 0.f, 0.f};
        float T = 1.f;
        for (int s = 0; s < 140 && T > 0.01f; ++s)
        {
            float3 p = eye + v * (3600.f + s * 22.f);
            float d = density(p);
            if (d <= 0.f) continue;
            float st = d * 0.04f * 22.f;
            float tau = tauTo(p, l);
            float cth = dot(v, l);
            float3 S = {0.f, 0.f, 0.f};
            float ak = 1.f, bk = 1.f, ck = 1.f;
            for (int o = 0; o < 3; ++o)
            {
                float ph = lerp(hg(cth, 0.6f * ck), hg(cth, -0.25f * ck), 0.3f);
                S += sun * (ak * ph * expf(-tau * bk));
                ak *= L.a; bk *= L.b; ck *= L.c;
                if (o == 1) break;   // two octaves, as the material
            }
            float h = saturate(p.z / 1200.f);
            float ao = lerp(1.f - 0.75f * 0.3f, 1.f, h);
            S += amb * ao * (0.35f + 0.65f * h) * 0.93f / 3.14159f;
            float tr = expf(-st);
            col += T * S * (1.f - tr);
            T *= tr;
        }
        float3 c = col + sky * T;
        for (int k = 0; k < 3; ++k) img[(y * W + ox + x) * 3 + k] = c[k];
    }
}
int main(int argc, char** argv)
{
    const int Wt = 400, H = 300, W = Wt * 2;
    float alt = argc > 2 ? (float)atof(argv[2]) : 20.f;
    std::vector<float> img(W * H * 3, 0.f);
    render(img, W, H, 0, Wt, Look{0.55f, 0.45f, 0.6f, false, false}, alt);
    render(img, W, H, Wt, Wt, Look{0.7f, 0.35f, 0.55f, true, true}, alt);
    FILE* f = fopen(argv[1], "wb");
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (size_t i = 0; i < img.size(); ++i)
    {
        float l = img[i] * 1.2f;
        float m = l * (2.51f * l + 0.03f) / (l * (2.43f * l + 0.59f) + 0.14f);
        fputc((int)(powf(saturate(m), 1.f / 2.2f) * 255.f + 0.5f), f);
    }
    fclose(f);
    return 0;
}
"""


def main():
    what = sys.argv[1] if len(sys.argv) > 1 else "check"
    base = os.path.join(REPO, "Saved", "HlslCheck", "day_look")
    if what == "check":
        HC.build(HC.source([], NODES), base)
        print("day sky hlsl: %d custom nodes compile" % len(NODES))
        return
    if what == "view":
        exe = HC.build(HC.source([], NODES, VIEW), base + "_view")
        out = sys.argv[2] if len(sys.argv) > 2 else base + ".png"
        subprocess.run([exe, out + ".ppm"] + sys.argv[3:], check=True)
        from PIL import Image
        Image.open(out + ".ppm").save(out)
        os.remove(out + ".ppm")
        print(out)
        return
    sys.exit(__doc__)


if __name__ == "__main__":
    main()
