#!/usr/bin/env python3
"""Proves M_City_Surface's distance fades (make_city_materials.py SURFACE, SURFACE_FADE) leave the near town as it was
and the far town the same colour on average: compiles the SURFACE Custom node and an older one as C++ (tools/hlslcxx).

  python3 tools/city/surface_fade_equiv.py OLD_make_city_materials.py   # e.g. git show origin/main:unreal/scripts/...
  python3 tools/city/surface_fade_equiv.py means                       # re-sample the means SURFACE_FADE holds

1. 400k random wall, roof, underside, tile and interior samples at pixel depths under the fades' start (250 m; the
   rings' 1371 m for faces looking up): the new and old outputs bit for bit (all four channels);
2. per outdoor slot, the mean over 1 M random points on faces looking up (and tiled walls) past the fades' end, the
   texture at its far mip (one colour): new vs old, linear base colour x 255 and the roughness offset; also inside
   the fade bands. Exit 1 on any near difference or a far mean off by 0.5/255 or more.
"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "hlslcxx"))
import hlslcxx as HC  # noqa: E402

EXTRA = ("#define BRANCH\nstatic inline float3 mk_float3(float3 a) { return a; }\n"
         "static inline float2 min(float2 a, float2 b) { return vmap2(a, b, min); }\n")
INS = [("float3", "D"), ("float3", "D2"), ("float4", "Tint"), ("float", "G"), ("float", "GA"), ("float4", "GC"),
       ("float3", "WP"), ("float3", "AP"), ("float3", "VN"), ("float2", "UV"), ("float4", "Wx")]


def surface(path):
    """SURFACE of a make_city_materials.py, without importing unreal: its constants and the string"""
    src = open(path).read()
    start = src.index("SURFACE_FADE = {") if "SURFACE_FADE = {" in src else src.index('SURFACE = r"""')
    i = src.index('SURFACE = ', start)
    end = src.index('"""', src.index('"""', i) + 3) + 3
    tail = src[end:end + 20]
    if tail.startswith(" % SURFACE_FADE)"):
        end += len(" % SURFACE_FADE)")
    ns = {}
    exec(src[start:i] + src[i:end], ns)
    return ns["SURFACE"]


MAIN = r"""
#include <cstring>
static unsigned s = 777u;
static float rnd() { s = s * 1664525u + 1013904223u; return (s >> 8) * (1.0f / 16777216.0f); }
static float4 W4(float a, float b, float c, float d) { return float4{a, b, c, d}; }
// the slots (SURFACE_WEATHER, WORLD_SURFACES)
static const float4 SLOTS[] = { W4(1, 1, 0, 1), W4(1, 0.9f, 0, 1), W4(1, 0.5f, 0, 1), W4(1, 0.4f, 0, 1), W4(1, 0.1f, 0.15f, 0.6f),
    W4(0.6f, 0, 0, 0.8f), W4(0, 0.2f, 0, 0.5f), W4(0, 0, 0, 0), W4(0, 0, 0, 0.3f), W4(1, 0.3f, 0, 1), W4(0, 0.9f, 0, 1), W4(0, 1, 0, 1) };
static const char* NAMES[] = { "CT_Roof", "CT_Gravel", "CT_Paving/Concrete", "CT_ConcreteWhite", "CT_Tile", "CT_Wood", "CT_Door",
    "CT_Interior", "CT_Floor", "(default)", "City_Concrete", "City_Asphalt" };
static float3 rdir()
{
    float u = rnd();
    if (u < 0.3f) return float3{0.f, 0.f, 1.f};
    if (u < 0.4f) return float3{0.f, 0.f, -1.f};
    float a = rnd() * 6.2831853f, z = rnd() * 2.f - 1.f, q = std::sqrt(1.f - z * z);
    return float3{q * std::cos(a), q * std::sin(a), z};
}
int main()
{
    int bad = 0;
    // 1. near
    long n = 0, diff = 0, nring = 0;
    for (int i = 0; i < 400000; ++i)
    {
        float4 Wx = SLOTS[i % 12];
        float3 D = float3{rnd(), rnd(), rnd()}, D2 = float3{rnd(), rnd(), rnd()};
        float4 Tint = W4(0.5f + rnd(), 0.5f + rnd(), 0.5f + rnd(), 1.f), GC = W4(0.22f, 0.2f, 0.17f, 1.f);
        float G = rnd(), GA = rnd() < 0.5f ? 0.f : rnd();
        float3 AP = float3{(rnd() - 0.5f) * 4e5f, (rnd() - 0.5f) * 4e5f, rnd() * 3000.f};
        float3 WP = AP + float3{(rnd() - 0.5f) * 4000.f, (rnd() - 0.5f) * 4000.f, (rnd() - 0.3f) * 1500.f};
        float3 VN = rdir();
        float2 UV = float2{rnd() * 40.f, rnd() * 40.f};
        float Z = (rnd() < 0.5f ? rnd() * 249.99f : rnd() * 1370.99f) * 100.f;
        // 250-1371 m: only the rings are still whole (on faces looking up), not the lichen dots or the tiles
        if (Z >= 25000.f && !(Wx.z == 0.f && (VN.z < 0.6f || Wx.y <= 0.7f))) Z = rnd() * 24999.f;
        if (Z >= 25000.f && VN.z > 0.6f) nring++;
        float4 a = Old(D, D2, Tint, G, GA, GC, WP, AP, VN, UV, Wx);
        float4 b = New(D, D2, Tint, G, GA, GC, WP, AP, VN, UV, Wx, Z);
        n++;
        if (std::memcmp(&a, &b, sizeof(float) * 4) != 0) diff++;
    }
    std::printf("near (< fade start): %ld samples (%ld faces up at 250-1371 m), %ld differ\n", n, nring, diff);
    if (diff) bad = 1;
    // a gate check of the test itself: past the start some must differ
    long dfar = 0;
    for (int i = 0; i < 20000; ++i)
    {
        float3 WP = float3{rnd() * 4e5f, rnd() * 4e5f, 500.f}, AP = float3{0.f, 0.f, 0.f};
        float4 a = Old(float3{0.5f, 0.5f, 0.5f}, float3{0.5f, 0.5f, 0.5f}, W4(1, 1, 1, 1), 0.f, 0.f, W4(1, 1, 1, 1), WP, AP, float3{0, 0, 1}, float2{rnd() * 40.f, rnd() * 40.f}, SLOTS[0]);
        float4 b = New(float3{0.5f, 0.5f, 0.5f}, float3{0.5f, 0.5f, 0.5f}, W4(1, 1, 1, 1), 0.f, 0.f, W4(1, 1, 1, 1), WP, AP, float3{0, 0, 1}, float2{rnd() * 40.f, rnd() * 40.f}, SLOTS[0], 2e5f);
        if (std::memcmp(&a, &b, sizeof(float) * 4) != 0) dfar++;
    }
    std::printf("(test's own check: %ld of 20000 far roof samples differ, as they should)\n", dfar);
    // 2. far means
    const float DEPTHS[] = { 280.f, 400.f, 1500.f, 3000.f };
    double worst = 0.0;
    for (int k = 0; k < 12; ++k)
    {
        float4 Wx = SLOTS[k];
        if (Wx.y == 0.f && Wx.z == 0.f) continue;           // nothing faded on it
        for (float Zm : DEPTHS)
        {
            double so[4] = {0, 0, 0, 0}, sn[4] = {0, 0, 0, 0};
            const int M = 1000000;
            for (int i = 0; i < M; ++i)
            {
                float3 D = float3{0.42f, 0.40f, 0.37f};
                float3 AP = float3{(rnd() - 0.5f) * 4e5f, (rnd() - 0.5f) * 4e5f, 0.f};
                float3 WP = AP + float3{(rnd() - 0.5f) * 8000.f, (rnd() - 0.5f) * 8000.f, 600.f + rnd() * 1500.f};
                float3 VN = Wx.z > 0.f && (i & 1) ? float3{0.7071f, -0.7071f, 0.f} : float3{0.f, 0.f, 1.f};
                float2 UV = float2{rnd() * 400.f, rnd() * 400.f};
                float4 a = Old(D, D, W4(1, 1, 1, 1), 0.3f, 0.f, W4(0.22f, 0.2f, 0.17f, 1), WP, AP, VN, UV, Wx);
                float4 b = New(D, D, W4(1, 1, 1, 1), 0.3f, 0.f, W4(0.22f, 0.2f, 0.17f, 1), WP, AP, VN, UV, Wx, Zm * 100.f);
                for (int c = 0; c < 4; ++c) { so[c] += a[c]; sn[c] += b[c]; }
            }
            double d[4];
            for (int c = 0; c < 4; ++c) d[c] = (sn[c] - so[c]) / M;
            double m = std::fmax(std::fabs(d[0]), std::fmax(std::fabs(d[1]), std::fabs(d[2]))) * 255.0;
            if (m > worst) worst = m;
            std::printf("far %-20s %5.0f m: mean base colour new - old = (%+.4f %+.4f %+.4f)/255, roughness %+.5f\n", NAMES[k], Zm,
                d[0] * 255.0, d[1] * 255.0, d[2] * 255.0, d[3]);
        }
    }
    std::printf("worst far mean difference: %.4f/255 (limit 0.5)\n", worst);
    if (worst >= 0.5) bad = 1;
    return bad;
}
"""

MEANS = r"""
static unsigned s = 99u;
static double rnd() { s = s * 1664525u + 1013904223u; return (s >> 8) * (1.0 / 16777216.0); }
int main()
{
    FCitySurf Sf;
    double sd = 0, sdl[3] = {0, 0, 0}, sr = 0, sh = 0;
    long n = 0;
    for (long k = 0; k < 40000000; k++)
    {
        float2 w = float2{(float)(rnd() * 4096.0), (float)(rnd() * 4096.0)};
        float dots = smoothstep(0.74f, 0.80f, Sf.N(w * 7.0f + 2.0f));
        float3 L = lerp(float3{0.22f, 0.23f, 0.13f}, float3{0.07f, 0.09f, 0.035f}, Sf.H(floor(w * 7.0f + 2.0f)));
        float st = Sf.F(w * 0.7f + 3.0f);
        float ring = smoothstep(0.50f, 0.56f, st) * (1.0f - smoothstep(0.58f, 0.66f, st));
        sd += dots;
        for (int c = 0; c < 3; c++) sdl[c] += dots * L[c];
        sr += ring;
        sh += Sf.H(floor(w * 6.67f) + 3.1f);
        n++;
    }
    std::printf("DOTS_MEAN %.6f  LICHEN_MEAN (%.6f, %.6f, %.6f)  RING_MEAN %.6f  E[H] %.6f  (%ld points)\n",
                sd / n, sdl[0] / sd, sdl[1] / sd, sdl[2] / sd, sr / n, sh / n, n);
}
"""


def main():
    new = surface(os.path.join(REPO, "unreal", "scripts", "make_city_materials.py"))
    base = os.path.join(REPO, "Saved", "HlslCheck", "surface_fade")
    if len(sys.argv) > 1 and sys.argv[1] == "means":
        lib = new[new.index("struct FCitySurf"):new.index("};") + 2]
        exe = HC.build(HC.source([EXTRA, lib], [], MEANS), base + "_means")
    else:
        old = surface(sys.argv[1])
        nodes = [("Old", old, "float4", INS), ("New", new, "float4", INS + [("float", "Z")])]
        # the two nodes each define FCitySurf: one per namespace
        src = HC.source([EXTRA], [], "@@")
        parts = []
        for name, code, ret, ins in nodes:
            parts.append("namespace N%s {\n%s}\n" % (name, HC.node(name, code, ret, ins)))
        main_src = MAIN.replace("Old(", "NOld::Old(").replace("New(", "NNew::New(")
        exe = HC.build(src.replace("@@", "\n".join(parts) + main_src), base)
    sys.exit(subprocess.run([exe]).returncode)


if __name__ == "__main__":
    main()
