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
if os.environ.get("TOPI_HLSL"):          # another copy of topi_hlsl.py (e.g. main's, for before/after pictures)
    sys.path.insert(0, os.path.dirname(os.path.abspath(os.environ["TOPI_HLSL"])))
else:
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
static inline float clamp(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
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
// the pixel's footprint on the ground, m: the `sand` view sets it per pixel (ddx/ddy of a position in metres)
static thread_local float g_foot = 0.f;
static inline float ddx(float) { return 0.f; }
static inline float2 ddx(float2) { return float2{g_foot, 0.f}; }
static inline float2 ddy(float2) { return float2{0.f, g_foot}; }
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
                                  ("float3", "V"), ("float", "Depth")]),
    ("WaterDepth", T.WATER_DEPTH, "float", [("float", "Scene"), ("float", "Pixel"), ("float3", "V")]),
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
                    // the bed (TopiModel): RiverDeep in the middle, shoaling to nothing at the edge
                    float4 r = River(uv, t, look, vc, foot, 1.8f, v, 2.6f * (1.f - uv.y * uv.y));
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

SAND_VIEW = r"""
#include "TopiModel.h"
#include <cstdlib>
#include <cstring>
#include <thread>
using namespace LyudTopi;

static bool LoadModel(FModel& M, const char* Path)
{
    FILE* F = std::fopen(Path, "rb");
    if (!F) return false;
    std::vector<uint8_t> Bytes;
    uint8_t Buf[65536];
    size_t N;
    while ((N = std::fread(Buf, 1, sizeof(Buf), F)) > 0) Bytes.insert(Bytes.end(), Buf, Buf + N);
    std::fclose(F);
    const bool bOk = M.Edge.Read(Bytes.data(), Bytes.size());
    M.Prepare();
    return bOk;
}

struct FRect { float3 C, U, V, N; float HU, HV; float3 Alb; bool bLetters; };

// argv: out.ppm mode(day|night) eye(bank|path|sign|dunes|low) exposure fill
int main(int argc, char** argv)
{
    const int W = 960, H = 540;
    const bool night = argc > 2 ? std::strcmp(argv[2], "night") == 0 : true;
    const char* eye = argc > 3 ? argv[3] : "bank";
    const float expo = argc > 4 ? (float)atof(argv[4]) : 1.f;
    const float fill = argc > 5 ? (float)atof(argv[5]) : 0.f;       // the bank props' night fill (ULyudTopiProps NightFill)
    FModel M;
    if (!LoadModel(M, "unreal/Lyudmilovsk/Content/Topi/topi_edge.tbl")) { std::printf("no topi_edge.tbl\n"); return 1; }
    const FVec2 Mid = FModel::RiverPoint(0.0), Flow = FModel::RiverDirection(0.0);
    // the side of the river toward the town: the path comes out there (ULyudTopiProps::PlaceRiverBank)
    const double SideX = -Flow.Y, SideY = Flow.X;
    auto Bank = [&](double Down, double Back) { double Near = 0.0, Far = 0.0, Thw = 0.0; FModel::RiverEdges(Down, Near, Far, Thw); const double Off = Near + Back; return FVec2{Mid.X + Flow.X * Down + SideX * Off, Mid.Y + Flow.Y * Down + SideY * Off}; };
    double EX, EY, TX, TY, EH = 1.7, Pitch = -0.06;
    const FVec2 Sign = Bank(2.0, 9.0);
    if (eye[0] == 'p')        // on the path 40 m before its end, looking at the sign and the water beyond it
    {
        const FVec2 A = FModel::PathPoint(FModel::PathLength() - 40.0);
        EX = A.X; EY = A.Y; TX = Sign.X; TY = Sign.Y; Pitch = -0.04;
    }
    else if (eye[0] == 's')   // 7 m in front of the Ural sign, the water behind it
    {
        EX = Sign.X + SideX * 7.0; EY = Sign.Y + SideY * 7.0; TX = Sign.X; TY = Sign.Y; Pitch = -0.02;
    }
    else if (eye[0] == 'd')   // among the first dunes, 200 m along the path, looking on along it
    {
        const FVec2 A = FModel::PathPoint(200.0), B = FModel::PathPoint(320.0);
        EX = A.X; EY = A.Y; TX = B.X; TY = B.Y; Pitch = -0.05;
    }
    else if (eye[0] == 'l')   // crouched by the bank, looking along the sand at the water (the ripples)
    {
        const FVec2 A = Bank(-30.0, 22.0);
        EX = A.X; EY = A.Y; TX = Mid.X + Flow.X * 10.0; TY = Mid.Y + Flow.Y * 10.0; EH = 1.0; Pitch = -0.12;
    }
    else                      // standing on the bank 25 m from the water, looking out over it
    {
        const FVec2 A = Bank(-6.0, 25.0);
        EX = A.X; EY = A.Y; TX = Mid.X; TY = Mid.Y; Pitch = -0.08;
    }
    const double EZ = M.Height(EX, EY) + EH;
    float3 F = normalize(float3{(float)(TX - EX), (float)(TY - EY), 0.f});
    F = normalize(F + float3{0.f, 0.f, (float)Pitch});
    const float3 R = normalize(float3{F.y, -F.x, 0.f});
    const float3 U = float3{R.y * F.z - R.z * F.y, R.z * F.x - R.x * F.z, R.x * F.y - R.y * F.x};
    const float fov = 0.62f, pix = 2.f * fov / W;
    const float3 E = float3{(float)EX, (float)EY, (float)EZ};
    // the Ural sign (props.py ural_sign, turned to face the town: its front looks along +Side): the boards and two posts
    std::vector<FRect> Rects;
    {
        const float3 S = float3{(float)Sign.X, (float)Sign.Y, (float)M.Height(Sign.X, Sign.Y)};
        const float3 Out = normalize(float3{(float)SideX, (float)SideY, 0.f});
        const float3 Along = float3{-Out.y, Out.x, 0.f};
        Rects.push_back({S + float3{0.f, 0.f, 1.06f} + Out * 0.075f, Along, float3{0.f, 0.f, 1.f}, Out, 0.56f, 0.175f, float3{0.30f, 0.28f, 0.25f}, true});
        Rects.push_back({S + float3{0.f, 0.f, 1.06f} + Out * 0.05f, Along, float3{0.f, 0.f, 1.f}, Out * -1.f, 0.56f, 0.175f, float3{0.30f, 0.28f, 0.25f}, false});
        for (int k = -1; k <= 1; k += 2)
        {
            const float3 P = S + Along * (0.48f * k) + float3{0.f, 0.f, 0.7f};
            Rects.push_back({P + Out * 0.045f, Along, float3{0.f, 0.f, 1.f}, Out, 0.045f, 0.7f, float3{0.42f, 0.41f, 0.38f}, false});
            Rects.push_back({P - Out * 0.045f, Along, float3{0.f, 0.f, 1.f}, Out * -1.f, 0.045f, 0.7f, float3{0.42f, 0.41f, 0.38f}, false});
        }
    }
    // the three lights by the path's end (ALyudTopi::BuildRiver): 650 cd at night, 6 m over the water
    float3 Lights[3];
    for (int L = 0; L < 3; ++L) { const FVec2 P = FModel::RiverPoint((L - 1) * 110.0); Lights[L] = float3{(float)P.X, (float)P.Y, (float)(RiverZ + 6.0)}; }
    const float Cd = night ? 650.f : 0.f;
    const float3 SunD = normalize(float3{0.55f, -0.6f, 0.45f});
    const float4 look = {0.f, night ? 1.f : 0.f, 0.f, 1.f};
    const float4 wind = {0.8f, 0.6f, 5.f, 0.3f};
    const float4 riverLook = {night ? 1.f : 0.f, 0.f, 0.f, 0.f};
    std::vector<float> img(W * H * 3, 0.f);
    const int Threads = (int)std::fmax(1.0, (double)std::thread::hardware_concurrency());
    std::vector<std::thread> Pool;
    for (int Th = 0; Th < Threads; ++Th) Pool.emplace_back([&, Th]()
    {
    for (int y = Th; y < H; y += Threads)
        for (int x = 0; x < W; ++x)
        {
            const float3 d = normalize(F + R * ((x + 0.5f) / W * 2.f - 1.f) * fov + U * ((1.f - (y + 0.5f) / H * 2.f) * fov * H / W));
            float3 c = night ? float3{0.003f, 0.0035f, 0.005f} : float3{0.35f, 0.45f, 0.62f} * (1.f - 0.4f * fmaxf(d.z, 0.f));
            // the sign first (it is near)
            float tRect = 1e9f; int hitRect = -1; float ru = 0, rv = 0;
            for (int k = 0; k < (int)Rects.size(); ++k)
            {
                const FRect& Q = Rects[k];
                const float dn = dot(d, Q.N);
                if (dn >= 0.f) continue;                 // its back: the other rect of the pair
                const float t = dot(Q.C - E, Q.N) / dn;
                if (t <= 0.f || t >= tRect) continue;
                const float3 P = E + d * t - Q.C;
                const float u = dot(P, Q.U), v = dot(P, Q.V);
                if (fabsf(u) > Q.HU || fabsf(v) > Q.HV) continue;
                tRect = t; hitRect = k; ru = u / Q.HU; rv = v / Q.HV;
            }
            // the ground, ray-marched; the water plane
            double t = 0.3, Hit = -1.0;
            while (t < 6000.0)
            {
                const double X = E.x + d.x * t, Y = E.y + d.y * t, Z = E.z + d.z * t;
                const double G = M.Height(X, Y, t * 0.0015);
                if (Z <= G) { Hit = t; break; }
                t += std::fmax(0.03, std::fmin((Z - G) * 0.6, t * 0.01 + 0.2));
                if (d.z > 0.f && Z > 200.0) break;
            }
            float tWater = d.z < 0.f ? (float)((RiverZ - E.z) / d.z) : -1.f;
            float3 sandC = c;
            if (hitRect >= 0 && (Hit < 0.0 || tRect < Hit))
            {
                const FRect& Q = Rects[hitRect];
                float3 alb = Q.Alb;
                if (Q.bLetters)
                {
                    // УРАЛ in pale paint: four blocky letters across the boards
                    const float u = (ru * 0.5f + 0.5f) * 4.f, fu = u - floorf(u);
                    if (u > 0.3f && u < 3.7f && fu > 0.2f && fu < 0.8f && fabsf(rv) < 0.62f && (fabsf(rv) > 0.4f || fu < 0.34f || fu > 0.66f))
                        alb = float3{0.72f, 0.71f, 0.68f};
                }
                const float3 P = E + d * tRect;
                float3 lit = {0.f, 0.f, 0.f};
                for (int L = 0; L < 3; ++L)
                {
                    float3 l = Lights[L] - P;
                    const float dd = dot(l, l);
                    l = l / sqrtf(dd);
                    lit = lit + float3{0.80f, 0.90f, 1.f} * (Cd * fmaxf(0.f, dot(l, Q.N)) / dd);
                }
                if (!night) lit = float3{1.f, 0.97f, 0.9f} * 25000.f * fmaxf(0.f, dot(SunD, Q.N)) + float3{0.6f, 0.7f, 0.9f} * 8000.f;
                else lit = lit + float3{0.002f, 0.0025f, 0.004f} * 3.14159f;
                c = alb * lit * (1.f / 3.14159f);
                // the props' night fill (M_TP_Baked NightFill): the river's light given back by the pale sand all round
                c = c + alb * float3{0.80f, 0.88f, 1.f} * fill * (0.6f + 0.4f * fmaxf(Q.N.z, 0.f));
                if (!night) c = c * 1e-4f;
            }
            else if (Hit > 0.0)
            {
                const double X = E.x + d.x * Hit, Y = E.y + d.y * Hit;
                const double e = std::fmax(0.05, Hit * 0.0015);
                const double HX = (M.Height(X + e, Y, e) - M.Height(X - e, Y, e)) / (2 * e);
                const double HY = (M.Height(X, Y + e, e) - M.Height(X, Y - e, e)) / (2 * e);
                const float3 Nv = normalize(float3{(float)-HX, (float)-HY, 1.f});
                const double Z = M.Height(X, Y, e);
                FSample S;
                M.Sample(X, Y, e, S);
                const float4 vc = {(float)S.Grass, (float)S.River, (float)S.Strand, (float)S.Region};
                const float3 Pos = float3{(float)X * 100.f, (float)Y * 100.f + 790.f, (float)Z * 100.f};
                const float3 Cam = float3{E.x * 100.f, E.y * 100.f + 790.f, E.z * 100.f};
                g_foot = (float)Hit * pix / fmaxf(0.12f, fabsf(dot(d, Nv)));
                const float3 n = SandNormal(Pos, Cam, 20.f, look, vc, Nv, wind);
                const float4 col = SandColor(Pos, Cam, 20.f, look, vc, Nv, wind);
                const float3 alb = float3{col.x, col.y, col.z};
                const float3 P = float3{(float)X, (float)Y, (float)Z};
                float3 lit = {0.f, 0.f, 0.f};
                if (night)
                {
                    for (int L = 0; L < 3; ++L)
                    {
                        float3 l = Lights[L] - P;
                        const float dd = dot(l, l);
                        l = l / sqrtf(dd);
                        lit = lit + float3{0.80f, 0.90f, 1.f} * (Cd * fmaxf(0.f, dot(l, n)) / dd);
                    }
                    lit = lit + float3{0.002f, 0.0025f, 0.004f} * 3.14159f * (0.5f + 0.5f * n.z);
                }
                else
                {
                    float sh = 1.f;
                    double st = 0.5;
                    while (st < 300.0)
                    {
                        const double G = M.Height(X + SunD.x * st, Y + SunD.y * st, st * 0.02);
                        if (Z + 0.05 + SunD.z * st < G) { sh = 0.f; break; }
                        st += std::fmax(0.3, (Z + SunD.z * st - G) * 0.7);
                    }
                    lit = float3{1.f, 0.97f, 0.9f} * 25000.f * fmaxf(0.f, dot(SunD, n)) * sh + float3{0.6f, 0.7f, 0.9f} * 8000.f * (0.6f + 0.4f * n.z);
                }
                sandC = alb * lit * (1.f / 3.14159f) + SandEmissive(Pos, Cam, 20.f, look, vc, Nv, wind);
                if (!night) sandC = sandC * 1e-4f;
                c = sandC;
            }
            if (night && tWater > 0.f && (Hit < 0.0 || tWater < Hit + 0.5) && (hitRect < 0 || tWater < tRect))
            {
                const float3 P = E + d * tWater;
                const float along = (P.x - (float)Mid.X) * (float)Flow.X + (P.y - (float)Mid.Y) * (float)Flow.Y;
                // across as the ribbon has it (ALyudTopi::BuildRiver): 0 over the thalweg, -1 / 1 at the water's edge
                // near / far; the depth under the water as the material reads it from the scene's depth
                const double Off = FModel::RiverOffset(P.x, P.y);
                double Near = 0.0, Far = 0.0, Thalweg = 0.0;
                FModel::RiverEdges(along, Near, Far, Thalweg);
                const float across = (float)((Off - Thalweg) / (Off < Thalweg ? Near + Thalweg : Far - Thalweg));
                const float depth = (float)(RiverZ - M.Height(P.x, P.y, tWater * 0.0015));
                if (fabsf(across) <= 1.25f && depth > 0.f)
                {
                    const float foot = tWater * pix / fmaxf(0.05f, fabsf(d.z));
                    const float4 r = River(float2{along, across}, 20.f, riverLook, float4{0.f, 0.f, 0.f, 1.f}, foot, 1.8f, d * -1.f, depth);
                    c = float3{r.x, r.y, r.z} * r.w + c * (1.f - r.w);
                }
            }
            img[(y * W + x) * 3 + 0] = c.x * expo; img[(y * W + x) * 3 + 1] = c.y * expo; img[(y * W + x) * 3 + 2] = c.z * expo;
        }
    });
    for (std::thread& T : Pool) T.join();
    std::vector<float> b(img.size()), tmp(img.size());
    for (size_t i = 0; i < img.size(); ++i) b[i] = img[i] > 0.8f ? (img[i] - 0.8f) : 0.f;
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
        float m = l * (2.51f * l + 0.03f) / (l * (2.43f * l + 0.59f) + 0.14f);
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
    if with_view == "sand":
        out.append(SAND_VIEW)
    elif with_view:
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
    extra = []
    if with_view == "sand":
        topi = os.path.join(REPO, "unreal", "Lyudmilovsk", "Source", "Lyudmilovsk", "Private", "Topi")
        extra = ["-I" + topi, os.path.join(topi, "TopiModel.cpp"), "-pthread"]
        exe += "_sand"
    r = subprocess.run(["clang++", "-std=c++17", "-O2"] + flags + ["-o", exe, src] + extra, capture_output=True, text=True)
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
    if what == "sand":
        exe = build("sand")
        out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(REPO, "Saved", "Topi", "sand.png")
        ppm = out + ".ppm"
        subprocess.run([exe, ppm] + sys.argv[3:], check=True, cwd=REPO)
        from PIL import Image
        Image.open(ppm).save(out)
        os.remove(ppm)
        print(out)
        return
    sys.exit(__doc__)


if __name__ == "__main__":
    main()
