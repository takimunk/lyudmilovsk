#!/usr/bin/env python3
"""Checks and previews Topi's HLSL (tools/topi/topi_hlsl.py) without the engine.

Each Custom node's code is turned into a C++ function (clang's ext_vector_type stands in for HLSL's vectors and
swizzles; the vector constructors and float literals are rewritten) and compiled with clang++ -Wall -Werror: a typo,
a type clash or an undeclared name in the HLSL fails here as it would in the editor. Not the real shader compiler:
HLSL-only syntax the rewrite does not know fails too (then extend PRELUDE).

  python3 tools/topi/hlsl_view.py check
  python3 tools/topi/hlsl_view.py river out.png [eye 'bank'|'air'|'along'] [time s] [exposure]

`river` draws M_TopiRiver at night from an eye on the bank (1.7 m up, 32 m from the stream's middle) over dark wet
sand, blended as the engine blends a translucent unlit material (rgb * a + under * (1 - a)), with a cheap bloom and a
filmic curve. It judges colour, the body's structure and the sparks, not the exact brightness of the game's exposure.
"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import topi_hlsl as T  # noqa: E402

PRELUDE = r"""
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <vector>
typedef unsigned int uint;
typedef float float2 __attribute__((ext_vector_type(2)));
typedef float float3 __attribute__((ext_vector_type(3)));
typedef float float4 __attribute__((ext_vector_type(4)));
typedef int int2 __attribute__((ext_vector_type(2)));
typedef uint uint2 __attribute__((ext_vector_type(2)));
static inline float2 mk_float2(float a, float b) { return float2{a, b}; }
static inline float2 mk_float2(float a) { return float2{a, a}; }
static inline float3 mk_float3(float a, float b, float c) { return float3{a, b, c}; }
static inline float3 mk_float3(float2 a, float b) { return float3{a.x, a.y, b}; }
static inline float3 mk_float3(float a) { return float3{a, a, a}; }
static inline float4 mk_float4(float3 a, float b) { return float4{a.x, a.y, a.z, b}; }
static inline float4 mk_float4(float a, float b, float c, float d) { return float4{a, b, c, d}; }
static inline int2 mk_int2(float2 a) { return __builtin_convertvector(a, int2); }
static inline int2 mk_int2(int a, int b) { return int2{a, b}; }
static inline uint2 mk_uint2(int2 a) { return __builtin_convertvector(a, uint2); }
template <class V> static inline V vmap(V a, float (*f)(float)) { V r = a; for (int i = 0; i < (int)(sizeof(V) / sizeof(float)); ++i) r[i] = f(a[i]); return r; }
static inline float saturate(float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }
static inline float frac(float x) { return x - std::floor(x); }
static inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
static inline float2 lerp(float2 a, float2 b, float t) { return a + (b - a) * t; }
static inline float3 lerp(float3 a, float3 b, float t) { return a + (b - a) * t; }
static inline float smoothstep(float a, float b, float x) { float t = saturate((x - a) / (b - a)); return t * t * (3.f - 2.f * t); }
static inline float step(float e, float x) { return x >= e ? 1.f : 0.f; }
static inline float dot(float2 a, float2 b) { return a.x * b.x + a.y * b.y; }
static inline float dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float length(float2 a) { return std::sqrt(dot(a, a)); }
static inline float length(float3 a) { return std::sqrt(dot(a, a)); }
static inline float2 normalize(float2 a) { return a / length(a); }
static inline float3 normalize(float3 a) { return a / length(a); }
static inline float2 floor(float2 a) { return vmap(a, std::floor); }
static inline float2 frac(float2 a) { return a - floor(a); }
using std::abs; using std::sin; using std::cos; using std::exp; using std::pow; using std::sqrt; using std::floor;
static inline float max(float a, float b) { return a > b ? a : b; }
static inline float min(float a, float b) { return a < b ? a : b; }
static inline float ddx(float) { return 0.f; }
static inline float2 ddx(float2) { return float2{0.f, 0.f}; }
static inline float2 ddy(float2) { return float2{0.f, 0.f}; }
"""


def cxx(code):
    code = re.sub(r"\b(float|int|uint)([234])\(", r"mk_\1\2(", code)
    code = re.sub(r"(?<![\w.])(\d+\.\d*(?:[eE][-+]?\d+)?|\d+[eE][-+]?\d+)(?![\w.])", r"\1f", code)
    return code


# Custom node: (name, code, return type, inputs as (type, name))
NODES = [
    ("SandWpo", T.SAND_WPO, "float3", [("float3", "Pos"), ("float3", "Cam"), ("float", "T"), ("float4", "Look"), ("float4", "VC")]),
    ("SandNormal", T.SAND_NORMAL, "float3", [("float3", "Pos"), ("float3", "Cam"), ("float", "T"), ("float4", "Look"), ("float4", "VC"),
                                              ("float3", "N"), ("float4", "Wind")]),
    ("SandColor", T.SAND_COLOR, "float4", [("float3", "Pos"), ("float3", "Cam"), ("float", "T"), ("float4", "Look"), ("float4", "VC"),
                                            ("float3", "N"), ("float4", "Wind")]),
    ("SandEmissive", T.SAND_EMISSIVE, "float3", [("float3", "Pos"), ("float3", "Cam"), ("float", "T"), ("float4", "Look"), ("float4", "VC"),
                                                  ("float3", "N"), ("float4", "Wind")]),
    ("River", T.RIVER, "float4", [("float2", "UV"), ("float", "T"), ("float4", "Look"), ("float4", "VC"), ("float", "Foot"), ("float", "Bright"),
                                  ("float3", "V")]),
    ("Glow", T.GLOW, "float3", [("float2", "UV"), ("float", "T"), ("float4", "Look"), ("float4", "VC"), ("float", "Dist"), ("float", "Bright")]),
    ("MoteWpo", T.MOTE_WPO, "float3", [("float2", "UV"), ("float", "T"), ("float4", "Look"), ("float4", "VC"), ("float4", "Wind"),
                                       ("float3", "Right"), ("float3", "Up"), ("float3", "Flow"), ("float", "Share")]),
    ("MoteLight", T.MOTE_LIGHT, "float3", [("float2", "UV"), ("float", "T"), ("float4", "Look"), ("float4", "VC"), ("float", "Bright")]),
]

VIEW = r"""
int main(int argc, char** argv)
{
    const int W = 960, H = 540;
    const char* eye = argc > 2 ? argv[2] : "bank";
    const float t = argc > 3 ? (float)atof(argv[3]) : 20.f;
    const float expo = argc > 4 ? (float)atof(argv[4]) : 1.f;
    // the stream runs along +x, across is y (half width 21.5 m: RiverHalfWidth + 1.5), water at z 0
    float3 E = {0.f, -32.f, 1.7f}, F = {0.6f, 1.f, -0.09f};
    if (eye[0] == 'a' && eye[1] == 'i') { E = float3{-40.f, -70.f, 40.f}; F = float3{0.6f, 1.f, -0.75f}; }
    if (eye[0] == 'a' && eye[1] == 'l') { E = float3{0.f, -26.f, 1.7f}; F = float3{1.f, 0.35f, -0.05f}; }
    F = normalize(F);
    float3 R = normalize(float3{F.y, -F.x, 0.f});
    float3 U = float3{R.y * F.z - R.z * F.y, R.z * F.x - R.x * F.z, R.x * F.y - R.y * F.x};
    const float fov = 0.62f;
    std::vector<float> img(W * H * 3, 0.f);
    const float4 look = {1.f, 0.f, 0.f, 0.f};
    auto hit = [&](float px, float py, float2& uv, float3& v) -> bool {
        float3 d = normalize(F + R * ((px / W * 2.f - 1.f) * fov) + U * ((1.f - py / H * 2.f) * fov * H / W));
        if (d.z >= -1e-4f) return false;
        float s = -E.z / d.z;
        float3 p = E + d * s;
        uv = float2{p.x, p.y / 21.5f};
        v = -d;
        return s < 4000.f;
    };
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
        {
            float2 uv, uv1, uv2; float3 v, v1;
            float3 c = {0.004f, 0.005f, 0.007f};                       // the night sky
            if (hit(x + 0.5f, y + 0.5f, uv, v))
            {
                float off = abs(uv.y) * 21.5f;
                float bed = 1.f - smoothstep(0.f, 1.f, (off - 23.f) / 9.f);
                float3 sand = float3{0.012f, 0.012f, 0.011f} + float3{0.19f, 0.21f, 0.24f} * 0.05f * bed;   // lit faintly
                sand += float3{0.75f, 0.86f, 1.f} * 0.025f * bed;     // SAND_EMISSIVE without its noise
                c = sand;
                if (abs(uv.y) <= 1.f)
                {
                    hit(x + 1.5f, y + 0.5f, uv1, v1); hit(x + 0.5f, y + 1.5f, uv2, v1);
                    float2 a = uv1 - uv, b = uv2 - uv;
                    a.y *= 21.5f; b.y *= 21.5f;
                    float foot = max(length(a), length(b)) * 0.0f + max(length(uv1 - uv), length(uv2 - uv));
                    float4 vc = {0.f, 0.f, 0.f, 1.f};
                    float4 r = River(uv, t, look, vc, foot, 1.8f, v);
                    c = float3{r.x, r.y, r.z} * r.w + c * (1.f - r.w);
                }
            }
            img[(y * W + x) * 3 + 0] = c.x * expo; img[(y * W + x) * 3 + 1] = c.y * expo; img[(y * W + x) * 3 + 2] = c.z * expo;
        }
    // a cheap bloom: what is over 1 spread by a few box blurs
    std::vector<float> b(img.size()), tmp(img.size());
    for (size_t i = 0; i < img.size(); ++i) b[i] = img[i] > 0.6f ? (img[i] - 0.6f) : 0.f;
    for (int pass = 0; pass < 3; ++pass)
    {
        const int r = 6;
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) for (int k = 0; k < 3; ++k) {
            float s = 0; int n = 0; for (int dx = -r; dx <= r; ++dx) { int xx = x + dx; if (xx < 0 || xx >= W) continue; s += b[(y * W + xx) * 3 + k]; ++n; }
            tmp[(y * W + x) * 3 + k] = s / n; }
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) for (int k = 0; k < 3; ++k) {
            float s = 0; int n = 0; for (int dy = -r; dy <= r; ++dy) { int yy = y + dy; if (yy < 0 || yy >= H) continue; s += tmp[(yy * W + x) * 3 + k]; ++n; }
            b[(y * W + x) * 3 + k] = s / n; }
    }
    FILE* f = fopen(argv[1], "wb");
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (size_t i = 0; i < img.size(); ++i)
    {
        float l = img[i] + 0.5f * b[i];
        float m = l * (2.51f * l + 0.03f) / (l * (2.43f * l + 0.59f) + 0.14f);   // ACES fit
        m = powf(saturate(m), 1.f / 2.2f);
        fputc((int)(m * 255.f + 0.5f), f);
    }
    fclose(f);
    return 0;
}
"""


def source(with_view):
    out = [PRELUDE, cxx(T.LIB)]
    for name, code, ret, ins in NODES:
        args = ", ".join("%s %s" % (t, n) for t, n in ins)
        out.append("static %s %s(%s)\n{\n%s\n}\n" % (ret, name, args, cxx(code)))
    if with_view:
        out.append("#include <cstdlib>\n" + VIEW)
    else:
        out.append("int main() { return 0; }\n")
    return "\n".join(out)


def build(with_view):
    d = os.path.join(REPO, "Saved", "Topi")
    os.makedirs(d, exist_ok=True)
    src = os.path.join(d, "hlsl_view.cpp")
    exe = os.path.join(d, "hlsl_view")
    with open(src, "w") as f:
        f.write(source(with_view))
    flags = ["-Wall", "-Werror", "-Wno-unused-variable", "-Wno-unused-but-set-variable", "-Wno-unused-function", "-Wshadow"]
    r = subprocess.run(["clang++", "-std=c++17", "-O2"] + flags + ["-o", exe, src], capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(r.stderr)
        sys.exit("HLSL check failed (the C++ stand-in is %s)" % src)
    return exe


def main():
    what = sys.argv[1] if len(sys.argv) > 1 else "check"
    if what == "check":
        build(False)
        print("topi hlsl: %d custom nodes compile" % len(NODES))
        return
    if what == "river":
        exe = build(True)
        out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(REPO, "Saved", "Topi", "river.png")
        ppm = out + ".ppm"
        subprocess.run([exe, ppm] + sys.argv[3:], check=True)
        from PIL import Image
        Image.open(ppm).save(out)
        os.remove(ppm)
        print(out)
        return
    sys.exit(__doc__)


if __name__ == "__main__":
    main()
