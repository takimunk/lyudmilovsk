#!/usr/bin/env python3
"""Checks and previews the sea's HLSL (tools/sea/sea_hlsl.py) without the engine (tools/hlslcxx).

  python3 tools/sea/hlsl_view.py check
  python3 tools/sea/hlsl_view.py shallows out.png    main's water | this water, from the cliff, at low and high tide
  python3 tools/sea/hlsl_view.py contact out.png     the foam round a row of pier piles and a boulder, from above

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
]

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


def vec(v):
    return ", ".join("%gf" % x for x in v)


def main():
    what = sys.argv[1] if len(sys.argv) > 1 else "check"
    base = os.path.join(REPO, "Saved", "HlslCheck", "sea")
    if what == "check":
        HC.build(HC.source([H.GUST_LIB], NODES), base)
        print("sea hlsl: %d custom nodes compile" % len(NODES))
        return
    if what in ("shallows", "contact"):
        view = VIEW % {"na": vec(H.ABSORPTION), "ns": vec(H.SCATTERING), "ma": vec(MAIN_ABS), "ms": vec(MAIN_SCA)}
        exe = HC.build(HC.source([H.GUST_LIB], NODES, view), base + "_view")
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
