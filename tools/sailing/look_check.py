#!/usr/bin/env python3
"""Checks the sailing masters' Custom-node HLSL (unreal/scripts/make_sailing_materials.py) without the editor:

  python3 tools/sailing/look_check.py

1. compiles SAIL_WPO, SAIL_NORMAL and HULL_WET as C++ (tools/hlslcxx: a typo or a type clash fails here);
2. SAIL_NORMAL against the WPO surface itself: a flat sail 2.2 m of chord in the part's XZ plane (chord along -X) is
   moved by SAIL_WPO and its normal taken by finite differences along the chord; the analytic normal must agree
   (the up-the-sail slope is left out of SAIL_NORMAL on purpose: compared where it is small, h > 0.2);
3. HULL_WET's factors through the waterline afloat and ashore (ashore: all 1).
Exit code 1 on a failure. Writes the C++ stand-in under Saved/HlslCheck/ (not committed).
"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "hlslcxx"))
import hlslcxx as HC  # noqa: E402


def strings():
    src = open(os.path.join(REPO, "unreal", "scripts", "make_sailing_materials.py")).read()
    return {m.group(1): m.group(2) for m in re.finditer(r'^([A-Z_]+) = r"""\n(.*?)"""', src, re.S | re.M)}


MAIN = r"""
int main()
{
    int bad = 0;
    float worst = 0.f;
    const float chord = 2.2f;                       // m
    const float3 Side = float3{0.f, 1.f, 0.f}, Fwd = float3{1.f, 0.f, 0.f};
    const float cambers[3] = {-1.f, 0.6f, 1.f}, luffs[3] = {0.f, 0.35f, 1.f}, times[3] = {0.f, 0.77f, 3.1f};
    for (float Camber : cambers) for (float Luff : luffs) for (float T : times)
    for (int j = 2; j <= 38; ++j) for (int i = 5; i <= 18; ++i)
    {
        const float s = j / 40.f, h = i / 20.f, e = 1e-3f;
        float3 p[2];
        for (int k = 0; k < 2; ++k)
        {
            const float sk = s + (k ? e : -e);
            const float3 off = SailWpo(float2{sk, h}, float2{chord, sk * chord}, Camber, Luff, T, Side);
            p[k] = float3{-sk * chord * 100.f, 0.f, 0.f} + off;   // cm
        }
        const float3 t = p[1] - p[0];               // along the chord (toward -X)
        float3 fd = float3{t.y, -t.x, 0.f};         // in the XY plane, perpendicular to t, toward +Y
        fd = fd / std::sqrt(fd.x * fd.x + fd.y * fd.y);
        if (fd.y < 0.f) fd = -fd;
        const float3 n = SailNormal(float2{s, h}, Camber, Luff, T, Side, Fwd, Side, float4{0.f, 1.f, 0.f, 1.f});
        const float c = n.x * fd.x + n.y * fd.y + n.z * fd.z;
        const float deg = std::acos(c > 1.f ? 1.f : c) * 57.29578f;
        if (deg > worst) worst = deg;
        if (deg > 1.0f) ++bad;
        const float3 nb = SailNormal(float2{s, h}, Camber, Luff, T, Side, Fwd, -Side, float4{0.f, 1.f, 1.f, 1.f});
        const float3 ne = SailNormal(float2{s, h}, Camber, Luff, T, Side, Fwd, Side, float4{0.f, 1.f, 0.5f, 1.f});
        if (ne.x != 0.f || ne.y != 1.f) ++bad;     // an edge / the sleeve keeps its own normal
        if (nb.y > -0.2f) ++bad;                    // the starboard face must look to starboard
    }
    std::printf("sail normal vs the WPO surface: worst %.3f deg, %d bad\n", worst, bad);
    // the hull: a part whose origin is at the water (afloat) and 1.5 m over it (ashore), outside skin
    const float4 Tide = float4{-4300.f, -4300.f, -4300.f, 0.f};
    for (int a = 0; a < 2; ++a)
    {
        const float3 Obj = float3{0.f, 0.f, a ? -4150.f : -4300.f};
        std::printf("%s:", a ? "ashore" : "afloat");
        for (float zr = -10.f; zr <= 16.f; zr += 2.f)
        {
            const float4 w = HullWet(float4{1.f, 1.f, 0.f, 1.f}, Obj + float3{30.f, 60.f, zr}, float3{30.f, 60.f, zr}, float3{30.f, -60.f, zr}, Tide, 0.4f);
            std::printf(" %+.0f:%.2f/%.2f", zr, w.x, w.w);
            if (a && (w.x != 1.f || w.w != 1.f)) ++bad;
            if (!(w.x == w.x) || !(w.w == w.w)) ++bad;
        }
        std::printf("\n");
        const float4 inside = HullWet(float4{0.f, 1.f, 0.f, 1.f}, Obj + float3{0.f, 0.f, -5.f}, float3{0.f, 0.f, -5.f}, float3{0.f, 0.f, -5.f}, Tide, 0.f);
        if (inside.x != 1.f) ++bad;                 // the untinted inside stays dry
    }
    std::printf("%s\n", bad ? "FAIL" : "OK");
    return bad ? 1 : 0;
}
"""


def main():
    S = strings()
    nodes = [("SailWpo", S["SAIL_WPO"], "float3", [("float2", "UV1"), ("float2", "UV2"), ("float", "Camber"), ("float", "Luff"),
                                                   ("float", "T"), ("float3", "Side")]),
             ("SailNormal", S["SAIL_NORMAL"], "float3", [("float2", "UV1"), ("float", "Camber"), ("float", "Luff"), ("float", "T"),
                                                         ("float3", "Side"), ("float3", "Fwd"), ("float3", "VN"), ("float4", "VC")]),
             ("HullWet", S["HULL_WET"], "float4", [("float4", "VC"), ("float3", "Wp"), ("float3", "Lw"), ("float3", "Lp"),
                                                   ("float4", "Tide"), ("float", "T")])]
    exe = HC.build(HC.source([], nodes, MAIN), os.path.join(REPO, "Saved", "HlslCheck", "sailing_look"))
    sys.exit(subprocess.run([exe]).returncode)


if __name__ == "__main__":
    main()
