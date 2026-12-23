#!/usr/bin/env python3
"""Compiles a material's Custom-node HLSL as C++ (clang's ext_vector_type stands in for HLSL's vectors and swizzles,
the vector constructors and float literals are rewritten), so a typo, a type clash or an undeclared name fails here
as it would in the editor, and the code can be run on the CPU for previews. Not the real shader compiler: HLSL-only
syntax the rewrite does not know fails too (then extend PRELUDE). Shared by tools/sea, tools/sky, tools/rainfog
(after tools/topi/hlsl_view.py).

  import hlslcxx as HC
  src = HC.source([lib_code], [("Name", code, "float3", [("float2", "UV"), ...])], main_code)
  exe = HC.build(src, "Saved/HlslCheck/name")     # clang++ -Wall -Werror; exits with the errors on failure

Texture2D / SamplerState are stubs: SampleLevel / Sample / Load call a function pointer the caller may set
(HlslTex::Fn), returning 0 by default. ddx / ddy / fwidth return 0 (fwidth 1e-3): previews that need screen
derivatives pass them in themselves.
"""
import os
import re
import subprocess
import sys

PRELUDE = r"""
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <vector>
typedef unsigned int uint;
typedef float float2 __attribute__((ext_vector_type(2)));
typedef float float3 __attribute__((ext_vector_type(3)));
typedef float float4 __attribute__((ext_vector_type(4)));
typedef int int2 __attribute__((ext_vector_type(2)));
typedef int int3 __attribute__((ext_vector_type(3)));
typedef uint uint2 __attribute__((ext_vector_type(2)));
typedef uint uint3 __attribute__((ext_vector_type(3)));
static inline float2 mk_float2(float a, float b) { return float2{a, b}; }
static inline float2 mk_float2(float a) { return float2{a, a}; }
static inline float2 mk_float2(int2 a) { return __builtin_convertvector(a, float2); }
static inline float3 mk_float3(float a, float b, float c) { return float3{a, b, c}; }
static inline float3 mk_float3(float2 a, float b) { return float3{a.x, a.y, b}; }
static inline float3 mk_float3(float a, float2 b) { return float3{a, b.x, b.y}; }
static inline float3 mk_float3(float a) { return float3{a, a, a}; }
static inline float3 mk_float3(float4 a) { return float3{a.x, a.y, a.z}; }
static inline float4 mk_float4(float3 a, float b) { return float4{a.x, a.y, a.z, b}; }
static inline float4 mk_float4(float2 a, float2 b) { return float4{a.x, a.y, b.x, b.y}; }
static inline float4 mk_float4(float2 a, float b, float c) { return float4{a.x, a.y, b, c}; }
static inline float4 mk_float4(float a, float b, float c, float d) { return float4{a, b, c, d}; }
static inline float4 mk_float4(float a) { return float4{a, a, a, a}; }
static inline int2 mk_int2(float2 a) { return __builtin_convertvector(a, int2); }
static inline int2 mk_int2(int a, int b) { return int2{a, b}; }
static inline int3 mk_int3(int a, int b, int c) { return int3{a, b, c}; }
static inline uint2 mk_uint2(int2 a) { return __builtin_convertvector(a, uint2); }
static inline uint3 mk_uint3(float3 a) { return __builtin_convertvector(a, uint3); }
static inline uint3 mk_uint3(uint a, uint b, uint c) { return uint3{a, b, c}; }
// the element count (sizeof(float3) is 16: a loop to sizeof / 4 would write a 4th lane, undefined behaviour that -O2
// turns into wrong branches)
template <class V> struct VLen;
template <> struct VLen<float2> { static constexpr int N = 2; };
template <> struct VLen<float3> { static constexpr int N = 3; };
template <> struct VLen<float4> { static constexpr int N = 4; };
template <class V> static inline V vmap(V a, float (*f)(float)) { V r = a; for (int i = 0; i < VLen<V>::N; ++i) r[i] = f(a[i]); return r; }
template <class V> static inline V vmap2(V a, V b, float (*f)(float, float)) { V r = a; for (int i = 0; i < VLen<V>::N; ++i) r[i] = f(a[i], b[i]); return r; }
static inline float saturate(float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }
static inline float2 saturate(float2 x) { return vmap(x, saturate); }
static inline float3 saturate(float3 x) { return vmap(x, saturate); }
static inline float4 saturate(float4 x) { return vmap(x, saturate); }
static inline float frac(float x) { return x - std::floor(x); }
static inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
static inline float2 lerp(float2 a, float2 b, float t) { return a + (b - a) * t; }
static inline float3 lerp(float3 a, float3 b, float t) { return a + (b - a) * t; }
static inline float3 lerp(float3 a, float3 b, float3 t) { return a + (b - a) * t; }
static inline float4 lerp(float4 a, float4 b, float t) { return a + (b - a) * t; }
static inline float smoothstep(float a, float b, float x) { float t = saturate((x - a) / (b - a)); return t * t * (3.f - 2.f * t); }
static inline float step(float e, float x) { return x >= e ? 1.f : 0.f; }
static inline float dot(float2 a, float2 b) { return a.x * b.x + a.y * b.y; }
static inline float dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float dot(float4 a, float4 b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
static inline float3 cross(float3 a, float3 b) { return float3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static inline float length(float2 a) { return std::sqrt(dot(a, a)); }
static inline float length(float3 a) { return std::sqrt(dot(a, a)); }
static inline float distance(float2 a, float2 b) { return length(a - b); }
static inline float distance(float3 a, float3 b) { return length(a - b); }
static inline float2 normalize(float2 a) { return a / length(a); }
static inline float3 normalize(float3 a) { return a / length(a); }
static inline float2 floor(float2 a) { return vmap(a, std::floor); }
static inline float3 floor(float3 a) { return vmap(a, std::floor); }
static inline float2 frac(float2 a) { return a - floor(a); }
static inline float3 frac(float3 a) { return a - floor(a); }
static inline float fmod(float a, float b) { return std::fmod(a, b); }
static inline float2 fmod(float2 a, float b) { return float2{std::fmod(a.x, b), std::fmod(a.y, b)}; }
static inline float3 fmod(float3 a, float b) { return float3{std::fmod(a.x, b), std::fmod(a.y, b), std::fmod(a.z, b)}; }
using std::abs; using std::sin; using std::cos; using std::exp; using std::pow; using std::sqrt; using std::floor; using std::atan2; using std::log;
static inline float2 abs(float2 a) { return vmap(a, std::fabs); }
static inline float3 abs(float3 a) { return vmap(a, std::fabs); }
static inline float3 exp(float3 a) { return vmap(a, std::exp); }
static inline float3 pow(float3 a, float b) { float3 r = a; for (int i = 0; i < 3; ++i) r[i] = std::pow(a[i], b); return r; }
static inline float3 sqrt(float3 a) { return vmap(a, std::sqrt); }
static inline float2 sqrt(float2 a) { return vmap(a, std::sqrt); }
static inline float max(float a, float b) { return a > b ? a : b; }
static inline float min(float a, float b) { return a < b ? a : b; }
static inline float2 max(float2 a, float b) { return vmap2(a, float2{b, b}, max); }
static inline float3 max(float3 a, float b) { return vmap2(a, float3{b, b, b}, max); }
static inline float3 max(float3 a, float3 b) { return vmap2(a, b, max); }
static inline float3 min(float3 a, float3 b) { return vmap2(a, b, min); }
static inline float2 min(float2 a, float b) { return vmap2(a, float2{b, b}, min); }
static inline float clamp(float x, float a, float b) { return min(max(x, a), b); }
static inline float rcp(float x) { return 1.f / x; }
static inline bool any(int2 m) { return m.x || m.y; }
static inline void sincos(float a, float& s, float& c) { s = std::sin(a); c = std::cos(a); }
static inline float ddx(float) { return 0.f; }
static inline float ddy(float) { return 0.f; }
static inline float2 ddx(float2) { return float2{0.f, 0.f}; }
static inline float2 ddy(float2) { return float2{0.f, 0.f}; }
static inline float3 ddx(float3) { return float3{0.f, 0.f, 0.f}; }
static inline float3 ddy(float3) { return float3{0.f, 0.f, 0.f}; }
static inline float fwidth(float) { return 1e-3f; }
struct SamplerState {};
struct HlslTex { static float4 (*Fn)(const HlslTex*, float2); int Id = 0; };
float4 (*HlslTex::Fn)(const HlslTex*, float2) = nullptr;
struct Texture2D : HlslTex
{
    float4 SampleLevel(SamplerState, float2 uv, float) const { return Fn ? Fn(this, uv) : float4{0.f, 0.f, 0.f, 0.f}; }
    float4 Sample(SamplerState, float2 uv) const { return Fn ? Fn(this, uv) : float4{0.f, 0.f, 0.f, 0.f}; }
    float4 Load(int3 p) const { return Fn ? Fn(this, float2{(float)p.x, (float)p.y}) : float4{0.f, 0.f, 0.f, 0.f}; }
};
"""


def cxx(code):
    # flow-control attributes ([branch], [flatten], [unroll], [loop]) only steer the GPU compiler
    code = re.sub(r"\[(branch|flatten|unroll|loop)\]\s*", "", code)
    code = re.sub(r"\b(float|int|uint)([234])\(", r"mk_\1\2(", code)
    code = re.sub(r"(?<![\w.])(\d+\.\d*(?:[eE][-+]?\d+)?|\d+[eE][-+]?\d+)(?![\w.])", r"\1f", code)
    return code


def node(name, code, ret, ins):
    """a Custom node as a static C++ function; a Texture2D input T also gets its sampler TSampler"""
    args = []
    for t, n in ins:
        args.append("%s %s" % (t, n))
        if t == "Texture2D":
            args.append("SamplerState %sSampler" % n)
    return "static %s %s(%s)\n{\n%s\n}\n" % (ret, name, ", ".join(args), cxx(code))


def source(libs, nodes, main=None):
    out = [PRELUDE] + [cxx(l) for l in libs] + [node(*n) for n in nodes]
    out.append(main if main else "int main() { return 0; }\n")
    return "\n".join(out)


def build(src, base):
    d = os.path.dirname(base)
    os.makedirs(d, exist_ok=True)
    with open(base + ".cpp", "w") as f:
        f.write(src)
    flags = ["-Wall", "-Werror", "-Wno-unused-variable", "-Wno-unused-but-set-variable", "-Wno-unused-function", "-Wshadow"]
    r = subprocess.run(["clang++", "-std=c++17", "-O2"] + flags + ["-o", base, base + ".cpp"], capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(r.stderr[:6000])
        sys.exit("HLSL check failed (the C++ stand-in is %s.cpp)" % base)
    return base
