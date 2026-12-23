#!/usr/bin/env python3
"""Compiles the halts' weathering HLSL (unreal/scripts/railway_weather_hlsl.py, M_RL_Weather) as C++ through
tools/hlslcxx and checks it on the CPU: white vertex colour with no deck or tide work leaves the paint as it was (a mesh
without colours looks as before), every channel only darkens or tints within range, no NaNs, the tide's band sits at
the water (wet and weedy under the wet line, dry 40 cm over it), the deck's lane is paler than its railing foot.

  python3 tools/railsim/weather_check.py
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "hlslcxx"))
sys.path.insert(0, os.path.join(REPO, "unreal", "scripts"))
import hlslcxx as HC  # noqa: E402
import railway_weather_hlsl as RW  # noqa: E402

MAIN = r"""
static float lum(float4 c) { return 0.3f * c.x + 0.59f * c.y + 0.11f * c.z; }
int main()
{
    int bad = 0;
    const float3 base = float3{0.28f, 0.17f, 0.09f};
    const float3 rust = float3{0.25f, 0.10f, 0.04f};
    const float3 bare = float3{0.30f, 0.28f, 0.25f};
    const float4 tide = float4{-4300.f, -4300.f, -4280.f, 0.f};
    const float4 off = float4{0.f, 0.f, 1.5f, 0.f};
    const float4 deck = float4{-1000.f, 155.f, 320.f, 0.f};
    const float4 white = float4{1.f, 1.f, 1.f, 1.f};
    // untouched
    for (int i = 0; i < 200; ++i)
    {
        const float3 p = float3{34000.f + i * 13.7f, -1000.f - i * 3.1f, -4200.f + i * 1.3f};
        const float3 n = (i % 3 == 0) ? float3{0.f, 0.f, 1.f} : ((i % 3 == 1) ? float3{1.f, 0.f, 0.f} : float3{0.f, -1.f, 0.f});
        const float4 o = Weather(base, 0.85f, white, p, n, tide, rust, bare, off, deck);
        if (std::fabs(o.x - base.x) > 1e-5f || std::fabs(o.y - base.y) > 1e-5f || std::fabs(o.z - base.z) > 1e-5f || std::fabs(o.w - 0.85f) > 1e-5f) ++bad;
    }
    std::printf("white vertex colour, no deck/tide: %s\n", bad ? "CHANGED" : "unchanged");
    // every channel: in range, no NaN; how much of a face each one touches
    int rusty = 0, chipped = 0, spots = 0;
    for (int i = 0; i < 4000; ++i)
    {
        const float3 p = float3{34000.f + (i % 63) * 2.3f, -1000.f + (i / 63) * 1.9f, -4100.f + (i % 17) * 7.f};
        const float3 n = (i & 1) ? float3{0.f, 0.f, 1.f} : float3{0.f, -1.f, 0.f};
        const float4 o = Weather(base, 0.85f, float4{0.8f, 0.3f, 0.4f, 0.3f}, p, n, tide, rust, bare, float4{1.f, 1.f, 1.5f, 0.f}, deck);
        if (!(o.x == o.x) || !(o.w == o.w) || o.x < 0.f || o.x > 1.f || o.w < 0.f || o.w > 1.f) ++bad;
        const float4 r = Weather(base, 0.85f, float4{1.f, 0.f, 1.f, 1.f}, p, float3{0.f, -1.f, 0.f}, tide, rust, bare, off, deck);
        if (std::fabs(r.x - base.x) > 0.02f) ++rusty;
        const float4 c = Weather(base, 0.85f, float4{1.f, 1.f, 0.4f, 1.f}, p, float3{0.f, -1.f, 0.f}, tide, rust, bare, off, deck);
        if (std::fabs(c.x - base.x) > 0.005f) ++chipped;
        const float4 s = Weather(base, 0.85f, float4{1.f, 1.f, 1.f, 0.f}, p, float3{0.f, 0.f, 1.f}, tide, rust, bare, off, deck);
        if (s.x > base.x + 0.2f) ++spots;
    }
    std::printf("rust streaks %.0f %%, chips at wear 0.6 %.0f %%, droppings %.0f %% of the samples\n", rusty / 40.f, chipped / 40.f, spots / 40.f);
    if (rusty < 150 || rusty > 3900 || chipped < 200 || chipped > 3600 || spots < 40 || spots > 2400) ++bad;
    // the tide on a pile: under the wet line wet and dark, 60 cm over it dry
    const float4 pile = float4{1.f, 0.f, 0.f, 0.f};
    float dry = 0.f, wet = 0.f, deep = 0.f;
    for (int i = 0; i < 64; ++i)
    {
        const float3 n = float3{1.f, 0.f, 0.f};
        dry += lum(Weather(base, 0.85f, white, float3{34000.f, -1000.f + i * 3.f, -4220.f}, n, tide, rust, bare, pile, deck)) / 64.f;
        wet += lum(Weather(base, 0.85f, white, float3{34000.f, -1000.f + i * 3.f, -4290.f}, n, tide, rust, bare, pile, deck)) / 64.f;
        deep += lum(Weather(base, 0.85f, white, float3{34000.f, -1000.f + i * 3.f, -4360.f}, n, tide, rust, bare, pile, deck)) / 64.f;
    }
    std::printf("pile luminance: dry %.3f, at the water %.3f, under it %.3f (paint %.3f)\n", dry, wet, deep, 0.3f * base.x + 0.59f * base.y + 0.11f * base.z);
    if (!(wet < dry * 0.75f && deep < dry * 0.75f)) ++bad;
    // the deck: the waiting lane paler than the railing's foot
    float lane = 0.f, back = 0.f;
    const float4 walk = float4{0.f, 1.f, 1.5f, 0.f};
    for (int i = 0; i < 400; ++i)
    {
        const float x = 34000.f + i * 11.f;
        lane += lum(Weather(base, 0.85f, white, float3{x, -1000.f - 155.f - 90.f, -4150.f}, float3{0.f, 0.f, 1.f}, tide, rust, bare, walk, deck)) / 400.f;
        back += lum(Weather(base, 0.85f, white, float3{x, -1000.f - 155.f - 310.f, -4150.f}, float3{0.f, 0.f, 1.f}, tide, rust, bare, walk, deck)) / 400.f;
    }
    std::printf("deck luminance: waiting lane %.3f, railing foot %.3f\n", lane, back);
    if (!(lane > back * 1.2f)) ++bad;
    std::printf("%s\n", bad ? "FAIL" : "OK");
    return bad ? 1 : 0;
}
"""


def main():
    nodes = [("Weather", RW.WEATHER, "float4", [(t, n) for n, t in RW.INPUTS])]
    exe = HC.build(HC.source([], nodes, MAIN), os.path.join(REPO, "Saved", "HlslCheck", "rail_weather"))
    sys.exit(subprocess.run([exe]).returncode)


if __name__ == "__main__":
    main()
