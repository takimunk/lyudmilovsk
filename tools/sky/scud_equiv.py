#!/usr/bin/env python3
"""Proves M_LyudClouds' two "Scud" permutations draw the same clouds (cloud_hlsl.py VOLUME_HLSL, VOLUME_HLSL_NOSCUD):
compiles both as C++ (tools/hlslcxx, the noise volume stood in as tools/rainfog/rain_view.py does) and samples random
cloud skies (heaps, decks, raining decks with shafts, two layers, lenses, flashes) at random points round the slab.

  python3 tools/sky/scud_equiv.py [old_cloud_hlsl.py]

1. every layer's scud weight E.w = 0: the full volume == the one without scud, bit for bit (all four outputs), so
   ALyudSky can swap MI_LyudClouds_NoScud in whenever no layer has scud and back without a visible step;
2. with an old cloud_hlsl.py given (e.g. `git show origin/main:tools/sky/cloud_hlsl.py > /tmp/old.py`): the full
   volume == the old one for any E.w (scud on), bit for bit.
Exit 1 on any difference.
"""
import importlib.util
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "hlslcxx"))
sys.path.insert(0, os.path.join(REPO, "tools", "rainfog"))
import hlslcxx as HC  # noqa: E402
import cloud_hlsl as CH  # noqa: E402
import rain_view as RV  # noqa: E402

MAIN = r"""
#include <cstring>
static unsigned s = 4242u;
static float rnd() { s = s * 1664525u + 1013904223u; return (s >> 8) * (1.0f / 16777216.0f); }
static float4 V4(float a, float b, float c, float d) { return float4{a, b, c, d}; }
int main()
{
    long n0 = 0, d0 = 0, n1 = 0, d1 = 0, hit = 0;
    Texture3D T;
    SamplerState S;
    for (int sky = 0; sky < 4000; ++sky)
    {
        float4 L[2][5];
        for (int l = 0; l < 2; ++l)
        {
            float base = l == 0 ? 0.3f + rnd() * 1.5f : 2.0f + rnd() * 3.0f;
            float top = base + 0.2f + rnd() * (rnd() < 0.2f ? 8.f : 2.f);
            float rain = rnd() < 0.5f ? rnd() : 0.f;
            L[l][0] = V4(rnd() < 0.15f ? 0.f : rnd(), base, top, 0.3f + rnd() * 0.7f);
            L[l][1] = V4(0.4f + rnd() * 3.f, rnd() < 0.4f ? 1.f : rnd(), rnd(), rnd() < 0.2f ? rnd() : 0.f);
            L[l][2] = V4(rnd(), 1.f + rnd() * 2.f, rnd() * 0.4f, rnd() * 0.6f);
            float a = rnd() * 6.2831853f;
            L[l][3] = V4(rnd() * 40.f, rnd() * 40.f, std::cos(a), std::sin(a));
            L[l][4] = V4(rain, rnd(), rnd() * 2.f, rnd() < 0.6f ? rnd() : 1.f);
        }
        float4 Lens = rnd() < 0.2f ? V4(rnd(), 3.f, 4.5f, 2.f + rnd() * 6.f) : V4(0.f, 3.5f, 4.5f, 6.f);
        float4 LensDir = V4(0.6f, 0.8f, 0.f, 0.f);
        float4 Misc = V4(rnd() * 90000.f, 40.f + rnd() * 40.f, rnd() < 0.1f ? rnd() * 40.f : 0.f, 0.f);
        float4 Flash = V4(rnd() * 20.f, rnd() * 20.f, 1.f + rnd() * 3.f, 1.f + rnd() * 4.f);
        float3 Cam = float3{rnd() * 2e6f, rnd() * 2e6f, 200.f + rnd() * 5000.f};
        for (int i = 0; i < 100; ++i)
        {
            // the low layer's scud band and shafts get most of the samples
            float h = rnd() < 0.6f ? L[0][0].y - rnd() * 0.8f : rnd() * 10.f;
            Parameters.AltitudeCm = h * 1e5f;
            float r = rnd() * 7e6f, az = rnd() * 6.2831853f;
            float3 P = float3{Cam.x + r * std::cos(az), Cam.y + r * std::sin(az), h * 1e5f};
            float4 E0 = L[0][4], E1 = L[1][4];
            // 1: no scud anywhere, full == without scud
            float4 Z0 = V4(E0.x, E0.y, E0.z, 0.f), Z1 = V4(E1.x, E1.y, E1.z, 0.f);
            float4 a = Full(P, Cam, T, S, T, S, L[0][0], L[0][1], L[0][2], L[0][3], Z0, L[1][0], L[1][1], L[1][2], L[1][3], Z1, Lens, LensDir, Misc, Flash);
            float4 b = NoScud(P, Cam, T, S, T, S, L[0][0], L[0][1], L[0][2], L[0][3], Z0, L[1][0], L[1][1], L[1][2], L[1][3], Z1, Lens, LensDir, Misc, Flash);
            n0++;
            if (std::memcmp(&a, &b, sizeof(float) * 4) != 0) d0++;
#ifdef HAVE_OLD
            // 2: scud on, full == the old volume
            float4 c = Full(P, Cam, T, S, T, S, L[0][0], L[0][1], L[0][2], L[0][3], E0, L[1][0], L[1][1], L[1][2], L[1][3], E1, Lens, LensDir, Misc, Flash);
            float4 o = Old(P, Cam, T, S, T, S, L[0][0], L[0][1], L[0][2], L[0][3], E0, L[1][0], L[1][1], L[1][2], L[1][3], E1, Lens, LensDir, Misc, Flash);
            n1++;
            if (std::memcmp(&c, &o, sizeof(float) * 4) != 0) d1++;
            if (c.w < 1.f) hit++;
#endif
        }
    }
    std::printf("scud off: %ld samples, %ld differ (full vs without scud)\n", n0, d0);
#ifdef HAVE_OLD
    std::printf("scud on: %ld samples (%ld inside scud), %ld differ (full vs old)\n", n1, hit, d1);
#endif
    return (d0 || d1) ? 1 : 0;
}
"""


def load(path, name):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def vol(name, code):
    return "static float4 %s(%s)\n{\n%s\n}\n" % (name, ", ".join(RV.VOL_ARGS), RV.cxx(code))


def main():
    body = [HC.PRELUDE, RV.EXTRA, vol("Full", CH.VOLUME_HLSL), vol("NoScud", CH.VOLUME_HLSL_NOSCUD)]
    if len(sys.argv) > 1:
        body.insert(0, "#define HAVE_OLD 1")
        body.append(vol("Old", load(sys.argv[1], "cloud_old").VOLUME_HLSL))
    body.append(MAIN)
    exe = HC.build("\n".join(body), os.path.join(REPO, "Saved", "HlslCheck", "scud_equiv"))
    sys.exit(subprocess.run([exe]).returncode)


if __name__ == "__main__":
    main()
