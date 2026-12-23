#!/usr/bin/env python3
"""Proves M_LyudClouds' static-switch permutations (cloud_hlsl.py VOLUME_HLSL, VOLUME_HLSL_NOSCUD and the A/B ones,
VOLUME_HLSL_SCUDTEX, _NOGLOWW, _SCUDTEX_NOGLOWW) draw what they should: compiles them as C++ (tools/hlslcxx, the noise
volume stood in as tools/rainfog/rain_view.py does) and samples random cloud skies (heaps, decks, raining decks with
shafts, two layers, lenses, flashes) at random points round the slab.

  python3 tools/sky/scud_equiv.py [old_cloud_hlsl.py]

1. every layer's scud weight E.w = 0: the full volume and every A/B one == the one without scud, bit for bit (all four
   outputs), so ALyudSky can swap MI_LyudClouds_NoScud in whenever no layer has scud and back without a visible step;
2. scud on: NoGlowW == the full volume in density, occlusion and flash bit for bit, its glow share 1; ScudTex differs
   only where there is scud (counted, the mean scud density of both printed);
3. with an old cloud_hlsl.py given (e.g. `git show a1f6bf25a:tools/sky/cloud_hlsl.py > /tmp/old.py`): its VOLUME_HLSL
   and VOLUME_HLSL_NOSCUD == today's, character for character, and the full volume == the old one for any E.w, bit for
   bit;
4. "stats": the shreds' noise, K.Fbm2 (the default) against ScudTex's one fetch of the committed Shape volume
   (textures/sky/cloud_shape128.png, an LFS file: `git lfs pull --include textures/sky/cloud_shape128.png`, trilinear
   and wrapping as the GPU samples it), at a million random points: mean and variance within 5 %, the correlation at
   0.25..1 units within 0.05 (the shreds' size).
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
    long n0 = 0, d0 = 0, n1 = 0, d1 = 0, hit = 0, dv = 0, ng = 0, nt = 0, nth = 0;
    double scudFull = 0.0, scudTex = 0.0;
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
            // the A/B permutations without scud: the same as without scud too
            float4 v1 = ScudTex(P, Cam, T, S, T, S, L[0][0], L[0][1], L[0][2], L[0][3], Z0, L[1][0], L[1][1], L[1][2], L[1][3], Z1, Lens, LensDir, Misc, Flash);
            float4 v2 = NoGlowW(P, Cam, T, S, T, S, L[0][0], L[0][1], L[0][2], L[0][3], Z0, L[1][0], L[1][1], L[1][2], L[1][3], Z1, Lens, LensDir, Misc, Flash);
            float4 v3 = ScudTexNoGlowW(P, Cam, T, S, T, S, L[0][0], L[0][1], L[0][2], L[0][3], Z0, L[1][0], L[1][1], L[1][2], L[1][3], Z1, Lens, LensDir, Misc, Flash);
            if (std::memcmp(&v1, &b, sizeof(float) * 4) != 0 || std::memcmp(&v2, &b, sizeof(float) * 4) != 0 || std::memcmp(&v3, &b, sizeof(float) * 4) != 0) dv++;
            // 2: scud on
            float4 f = Full(P, Cam, T, S, T, S, L[0][0], L[0][1], L[0][2], L[0][3], E0, L[1][0], L[1][1], L[1][2], L[1][3], E1, Lens, LensDir, Misc, Flash);
            float4 g = NoGlowW(P, Cam, T, S, T, S, L[0][0], L[0][1], L[0][2], L[0][3], E0, L[1][0], L[1][1], L[1][2], L[1][3], E1, Lens, LensDir, Misc, Flash);
            if (std::memcmp(&f, &g, sizeof(float) * 3) != 0 || g.w != 1.f) ng++;
            float4 x = ScudTex(P, Cam, T, S, T, S, L[0][0], L[0][1], L[0][2], L[0][3], E0, L[1][0], L[1][1], L[1][2], L[1][3], E1, Lens, LensDir, Misc, Flash);
            const bool inScud = f.w < 1.f || x.w < 1.f;
            if (inScud) { nth++; scudFull += f.x * (1.f - f.w) / 0.7f; scudTex += x.x * (1.f - x.w) / 0.7f; }
            if (!inScud && std::memcmp(&f, &x, sizeof(float) * 4) != 0) nt++;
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
    std::printf("scud off: %ld samples, %ld differ (full vs without scud), %ld differ (ScudTex / NoGlowW / both vs without scud)\n", n0, d0, dv);
    std::printf("scud on: NoGlowW vs full: %ld differ in density/occlusion/flash or glow share != 1\n", ng);
    std::printf("scud on: ScudTex vs full: %ld samples inside scud (mean scud density full %.5f, ScudTex %.5f), %ld outside it differ\n",
        nth, nth ? scudFull / nth : 0.0, nth ? scudTex / nth : 0.0, nt);
#ifdef HAVE_OLD
    std::printf("scud on: %ld samples (%ld inside scud), %ld differ (full vs old)\n", n1, hit, d1);
#endif
    return (d0 || d1 || dv || ng || nt) ? 1 : 0;
}
"""


def load(path, name):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def vol(name, code):
    return "static float4 %s(%s)\n{\n%s\n}\n" % (name, ", ".join(RV.VOL_ARGS), RV.cxx(code))


STATS = r"""
// the committed Shape volume as the GPU samples it: trilinear, wrapping, texel centres at (i + 0.5) / n
struct ShapeVol
{
    int n = 0;
    std::vector<float> v;
    float at(int x, int y, int z) const { return v[((size_t)(((z % n) + n) % n) * n + (((y % n) + n) % n)) * n + (((x % n) + n) % n)]; }
    float4 SampleLevel(SamplerState, float3 p, float) const
    {
        float qx = p.x * n - 0.5f, qy = p.y * n - 0.5f, qz = p.z * n - 0.5f;
        int x = (int)std::floor(qx), y = (int)std::floor(qy), z = (int)std::floor(qz);
        float fx = qx - x, fy = qy - y, fz = qz - z;
        float r = 0.f;
        for (int k = 0; k < 8; ++k)
        {
            int dx = k & 1, dy = (k >> 1) & 1, dz = k >> 2;
            r += (dx ? fx : 1.f - fx) * (dy ? fy : 1.f - fy) * (dz ? fz : 1.f - fz) * at(x + dx, y + dy, z + dz);
        }
        return float4{r, r, r, r};
    }
};
static float ShredFbm(float2 qf) { %FBM% }
static float ShredTex(float2 qf, const ShapeVol& Shape, SamplerState ShapeSampler) { %TEX% }
static unsigned s = 77u;
static float rnd() { s = s * 1664525u + 1013904223u; return (s >> 8) * (1.0f / 16777216.0f); }
int main(int argc, char** argv)
{
    ShapeVol V;
    V.n = 128;
    V.v.resize((size_t)128 * 128 * 128);
    FILE* f = argc > 1 ? std::fopen(argv[1], "rb") : nullptr;
    if (!f || std::fread(V.v.data(), sizeof(float), V.v.size(), f) != V.v.size()) { std::printf("no volume\n"); return 2; }
    std::fclose(f);
    SamplerState S;
    const int N = 1000000;
    double m[2] = {0, 0}, q[2] = {0, 0}, t62[2] = {0, 0}, t48[2] = {0, 0};
    for (int i = 0; i < N; ++i)
    {
        float2 p = float2{rnd() * 1000.f, rnd() * 1000.f};
        float a = ShredFbm(p), b = ShredTex(p, V, S);
        m[0] += a; q[0] += (double)a * a; t62[0] += a > 0.62f; t48[0] += a > 0.48f;
        m[1] += b; q[1] += (double)b * b; t62[1] += b > 0.62f; t48[1] += b > 0.48f;
    }
    double mu[2], var[2];
    for (int k = 0; k < 2; ++k) { mu[k] = m[k] / N; var[k] = q[k] / N - mu[k] * mu[k]; }
    std::printf("shreds Fbm2:    mean %.4f variance %.5f (sd %.4f), above 0.62 %.3f, above 0.48 %.3f\n", mu[0], var[0], std::sqrt(var[0]), t62[0] / N, t48[0] / N);
    std::printf("shreds ScudTex: mean %.4f variance %.5f (sd %.4f), above 0.62 %.3f, above 0.48 %.3f\n", mu[1], var[1], std::sqrt(var[1]), t62[1] / N, t48[1] / N);
    const double dm = std::fabs(mu[1] - mu[0]) / mu[0], dvv = std::fabs(var[1] - var[0]) / var[0];
    std::printf("  mean off by %.2f %%, variance by %.2f %%\n", dm * 100.0, dvv * 100.0);
    int bad = dm > 0.05 || dvv > 0.05;
    // the shreds' size: the correlation of two points d apart (random direction)
    const float D[4] = {0.25f, 0.5f, 0.75f, 1.f};
    for (int j = 0; j < 4; ++j)
    {
        double sx[2] = {0, 0}, sy[2] = {0, 0}, sxx[2] = {0, 0}, syy[2] = {0, 0}, sxy[2] = {0, 0};
        const int M = 300000;
        for (int i = 0; i < M; ++i)
        {
            float2 p = float2{rnd() * 1000.f, rnd() * 1000.f};
            float an = rnd() * 6.2831853f;
            float2 r = float2{p.x + D[j] * std::cos(an), p.y + D[j] * std::sin(an)};
            float v[2][2] = {{ShredFbm(p), ShredFbm(r)}, {ShredTex(p, V, S), ShredTex(r, V, S)}};
            for (int k = 0; k < 2; ++k) { sx[k] += v[k][0]; sy[k] += v[k][1]; sxx[k] += v[k][0] * v[k][0]; syy[k] += v[k][1] * v[k][1]; sxy[k] += v[k][0] * v[k][1]; }
        }
        double c[2];
        for (int k = 0; k < 2; ++k)
        {
            double mx = sx[k] / M, my = sy[k] / M;
            c[k] = (sxy[k] / M - mx * my) / std::sqrt((sxx[k] / M - mx * mx) * (syy[k] / M - my * my));
        }
        std::printf("  correlation at %.2f: Fbm2 %.3f, ScudTex %.3f\n", D[j], c[0], c[1]);
        bad |= std::fabs(c[0] - c[1]) > 0.05;
    }
    return bad;
}
"""


def stats():
    """Step 4: the shreds' noise statistics, Fbm2 against ScudTex's fetch of the real Shape volume."""
    import numpy as np
    from PIL import Image
    png = os.path.join(REPO, "textures", "sky", "cloud_shape128.png")
    with open(png, "rb") as f:
        if f.read(8) != b"\x89PNG\r\n\x1a\n":
            sys.exit("stats: %s is an LFS pointer: git lfs pull --include textures/sky/cloud_shape128.png" % png)
    img = np.asarray(Image.open(png)).astype(np.float32) / 65535.0
    n = img.shape[0]
    # the strip's tile = z, its column = x, its row = y (tools/sky/cloud_noise.py strip()) -> [z][y][x]
    vol = np.stack([img[:, z * n:(z + 1) * n] for z in range(n)], axis=0)
    base = os.path.join(REPO, "Saved", "HlslCheck", "scud_stats")
    os.makedirs(os.path.dirname(base), exist_ok=True)
    vol.astype(np.float32).tofile(base + ".f32")
    fn = lambda e: RV.cxx(CH.LIB + "FLyudCloudLib K;\nreturn %s;" % e)
    src = "\n".join([HC.PRELUDE, RV.EXTRA, STATS.replace("%FBM%", fn(CH.SCUD_FBM)).replace("%TEX%", fn(CH.SCUD_TEX))])
    exe = HC.build(src, base)
    return subprocess.run([exe, base + ".f32"]).returncode


def main():
    body = [HC.PRELUDE, RV.EXTRA, vol("Full", CH.VOLUME_HLSL), vol("NoScud", CH.VOLUME_HLSL_NOSCUD),
            vol("ScudTex", CH.VOLUME_HLSL_SCUDTEX), vol("NoGlowW", CH.VOLUME_HLSL_NOGLOWW),
            vol("ScudTexNoGlowW", CH.VOLUME_HLSL_SCUDTEX_NOGLOWW)]
    rc = 0
    if len(sys.argv) > 1:
        old = load(sys.argv[1], "cloud_old")
        same = old.VOLUME_HLSL == CH.VOLUME_HLSL and getattr(old, "VOLUME_HLSL_NOSCUD", CH.VOLUME_HLSL_NOSCUD) == CH.VOLUME_HLSL_NOSCUD
        print("text: VOLUME_HLSL and VOLUME_HLSL_NOSCUD %s the old ones" % ("==" if same else "DIFFER from"))
        rc |= 0 if same else 1
        body.insert(0, "#define HAVE_OLD 1")
        body.append(vol("Old", old.VOLUME_HLSL))
    body.append(MAIN)
    exe = HC.build("\n".join(body), os.path.join(REPO, "Saved", "HlslCheck", "scud_equiv"))
    rc |= subprocess.run([exe]).returncode
    rc |= stats()
    sys.exit(1 if rc else 0)


if __name__ == "__main__":
    main()
