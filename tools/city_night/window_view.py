#!/usr/bin/env python3
"""The town's wall flats at night, offline: the lit windows (M_City_WindowGlow), the street lamps' lenses and their
fake light pools (M_City_LampPool) drawn from unreal/scripts/city_night_hlsl.py compiled as C++ (the rewrite of
tools/topi/hlsl_view.py), with the windows' kinds and the schedule ported from ALyudCityWindows.

  python3 tools/city_night/window_view.py check                  -> compiles the HLSL (clang -Wall -Werror), checks kinds
  python3 tools/city_night/window_view.py gallery OUT.png [--expo 0.3] [--before]   -> every kind, six windows each
  python3 tools/city_night/window_view.py view OUT.png [--wall W3] [--y 400] [--hour 21.5] [--day 355] [--before]
                                                       [--eye lane|front] [--expo 0.45]

`--before` draws what main draws: every lit pane one flat colour per tint (M_TR_Glow), no pools. The eye `lane` stands
on the lane 1.7 m up, looking along the wall; `front` looks straight at the facade from across the lane (an elevation
of ~40 m). Rough judging of colour and variety, not of the game's exposure.
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "topi"))
sys.path.insert(0, os.path.join(REPO, "unreal", "scripts"))
import hlsl_view as HV  # noqa: E402
import city_night_hlsl as N  # noqa: E402

PLAN = os.path.join(REPO, "unreal", "Lyudmilovsk", "Content", "City", "city_plan.json")

# ALyudCityWindows: CityWindowsTints
TINTS = [((1.0, 0.58, 0.24), 3.2), ((1.0, 0.82, 0.6), 2.6), ((0.38, 0.5, 1.0), 1.2), ((1.0, 0.92, 0.78), 4.5), ((1.0, 0.72, 0.42), 8.0)]
POOL_INT = 0.55       # ALyudCityWindows: PoolIntensity


def hash_name(s):
    h = 2166136261
    for ch in s:
        h = ((h ^ ord(ch)) * 16777619) & 0xffffffff
    return h


def frac(h, salt):
    x = (h ^ ((salt * 0x9E3779B9) & 0xffffffff)) & 0xffffffff
    x ^= x >> 16
    x = (x * 0x7feb352d) & 0xffffffff
    x ^= x >> 15
    x = (x * 0x846ca68b) & 0xffffffff
    x ^= x >> 16
    return float(x & 0xffffff) / float(0xffffff)


def window_look(win_id, flat_id, shop, upper):
    """(tint, kind, level) as ALyudCityWindows::Build assigns them."""
    wh, fh = hash_name(win_id), hash_name(flat_id)
    if shop:
        return 3, 4, 0.85 + 0.3 * frac(wh, 29)
    if frac(wh, 7) < 0.15:
        return 2, 3, 0.8 + 0.4 * frac(wh, 29)
    tint = 0 if frac(fh, 3) < 0.7 else 1
    if not upper and frac(wh, 21) < 0.5:
        return 1, 2, 0.85 + 0.3 * frac(wh, 29)
    k = frac(wh, 23)
    kind = 0 if k < 0.5 else (1 if k < 0.8 else 6)
    level = 0.55 + 0.7 * frac(wh, 29)
    if frac(wh, 31) < 0.1:
        level = 0.3          # only the hall light left on, through the room's open door
    return tint, kind, level


def schedule_lit(flat_id, win_id, upper, hour, day):
    """ALyudCityWindows::ScheduleLit for a flat's window, the sun down."""
    fh, wh = hash_name(flat_id), hash_name(win_id)
    evening = day if hour >= 12 else day - 1
    if frac(fh, 100 + evening) < 0.12:
        return False
    bed = 21.5 + frac(fh, 200 + evening) * 4.0
    home = 14.5 if frac(fh, 350 + day) < 0.33 else 16.5 + frac(fh, 300 + day) * 3.0
    rise = 5.75 + frac(fh, 400 + day) * 2.0
    if hour >= 12:
        awake = hour >= home and (bed >= 24 or hour < bed)
    else:
        awake = (bed > 24 and hour < bed - 24) or (rise <= hour < 9)
    if not awake:
        return False
    p = 0.55 if upper else 0.85
    return frac(wh, day * 7 + int(hour + frac(wh, 17))) < p


VIEW = r"""
struct FWin { float cx, cy, cz, nx, ny, w, h; int kind, tint; float level, hash; bool lit; };
struct FLamp { float hx, hy, hz, fz, ax, ay; };
int main(int argc, char** argv)
{
    // argv: out.ppm data.txt before(0/1) eyex eyey eyez fx fy fz expo time
    FILE* in = fopen(argv[2], "r");
    int nw, nl; fscanf(in, "%d %d", &nw, &nl);
    std::vector<FWin> ws(nw); std::vector<FLamp> ls(nl);
    for (auto& W : ws) { int lit; fscanf(in, "%f %f %f %f %f %f %f %d %d %f %f %d", &W.cx, &W.cy, &W.cz, &W.nx, &W.ny, &W.w, &W.h, &W.kind, &W.tint, &W.level, &W.hash, &lit); W.lit = lit; }
    for (auto& L : ls) fscanf(in, "%f %f %f %f %f %f", &L.hx, &L.hy, &L.hz, &L.fz, &L.ax, &L.ay);
    float tints[5][4]; for (int i = 0; i < 5; ++i) fscanf(in, "%f %f %f %f", &tints[i][0], &tints[i][1], &tints[i][2], &tints[i][3]);
    float wallA, wallB, groundZ, poolR, poolInt; fscanf(in, "%f %f %f %f %f", &wallA, &wallB, &groundZ, &poolR, &poolInt);
    fclose(in);
    const bool before = atoi(argv[3]) != 0;
    const float3 E = {(float)atof(argv[4]), (float)atof(argv[5]), (float)atof(argv[6])};
    float3 F = normalize(float3{(float)atof(argv[7]), (float)atof(argv[8]), (float)atof(argv[9])});
    const float expo = (float)atof(argv[10]), T = (float)atof(argv[11]);
    const int W = 960, H = 540;
    const float3 R = normalize(float3{F.y, -F.x, 0.f});
    const float3 U = float3{R.y * F.z - R.z * F.y, R.z * F.x - R.x * F.z, R.x * F.y - R.y * F.x};
    const float fov = 0.62f;
    std::vector<float> img(W * H * 3, 0.f);
    for (int py = 0; py < H; ++py)
        for (int px = 0; px < W; ++px)
        {
            float3 d = normalize(F + R * (((px + 0.5f) / W * 2.f - 1.f) * fov) + U * ((1.f - (py + 0.5f) / H * 2.f) * fov * H / W));
            float3 c = {0.006f, 0.008f, 0.016f};                              // night sky
            float tg = d.z < -1e-5f ? (groundZ - E.z) / d.z : 1e9f;
            // the wall: x = wallA + wallB * y, facing +x; solve along the ray
            float denom = d.x - wallB * d.y;
            float tw = fabsf(denom) > 1e-6f ? (wallA + wallB * E.y - E.x) / denom : 1e9f;
            if (tw < 0.f) tw = 1e9f;
            if (tg < tw && tg < 3000.f)
            {
                float3 p = E + d * tg;
                c = float3{0.010f, 0.010f, 0.011f};                           // asphalt by starlight and the windows' spill
                if (!before)
                    for (const auto& L : ls)
                    {
                        float dx = p.x - L.hx, dy = p.y - L.hy;
                        float al = (dx * L.ax + dy * L.ay) / poolR, ac = (-dx * L.ay + dy * L.ax) / (poolR * 0.8f);
                        if (fabsf(al) > 1.f || fabsf(ac) > 1.f) continue;
                        float2 uv = float2{al * 0.5f + 0.5f, ac * 0.5f + 0.5f};
                        float3 col = float3{tints[4][0], tints[4][1], tints[4][2]};
                        c += LampPool(uv, col, poolInt, p * 100.f, E * 100.f, 0.f, 0.f);
                    }
            }
            else if (tw < 3000.f)
            {
                float3 p = E + d * tw;
                c = float3{0.012f, 0.012f, 0.013f};                           // the concrete face
                if (p.z < groundZ) c = float3{0.f, 0.f, 0.f};
                if (p.z > groundZ + 9.5f) c = float3{0.006f, 0.008f, 0.016f};  // over the wall: sky
                for (const auto& Wn : ws)
                {
                    float ax = -Wn.ny, ay = Wn.nx;                            // along the wall
                    float lx = (p.x - Wn.cx) * ax + (p.y - Wn.cy) * ay, lz = p.z - Wn.cz;
                    if (fabsf(lx) > Wn.w * 0.5f || fabsf(lz) > Wn.h * 0.5f) continue;
                    if (!Wn.lit) { c = float3{0.004f, 0.005f, 0.008f}; break; }   // dark glass
                    float3 col = float3{tints[Wn.tint][0], tints[Wn.tint][1], tints[Wn.tint][2]};
                    float in = tints[Wn.tint][3];
                    if (before) { c = col * in; break; }
                    float2 uv = float2{lx / Wn.w + 0.5f, 0.5f - lz / Wn.h};
                    c = WindowGlow(uv, (float)Wn.kind, Wn.hash, Wn.level, Wn.w, Wn.h, Wn.cz * 100.f, p * 100.f, T, col, in);
                    break;
                }
            }
            // the lamps' lenses: a 0.4 x 0.55 m plane 9 cm under the head, facing down
            if (d.z > 1e-5f || d.z < -1e-5f)
                for (const auto& L : ls)
                {
                    float tl = (L.hz - 0.09f - E.z) / d.z;
                    if (tl <= 0.f || tl > fminf(tg, tw)) continue;
                    float3 p = E + d * tl;
                    float dx = p.x - L.hx, dy = p.y - L.hy;
                    float al = (dx * L.ax + dy * L.ay) / 0.275f, ac = (-dx * L.ay + dy * L.ax) / 0.2f;
                    if (fabsf(al) > 1.f || fabsf(ac) > 1.f) continue;
                    float3 col = float3{tints[4][0], tints[4][1], tints[4][2]};
                    c = before ? col * tints[4][3] : WindowGlow(float2{ac * 0.5f + 0.5f, al * 0.5f + 0.5f}, 5.f, 0.f, 1.f, 0.4f, 0.55f, 0.f, p * 100.f, T, col, tints[4][3]);
                }
            for (int k = 0; k < 3; ++k) img[(py * W + px) * 3 + k] = c[k] * expo;
        }
    std::vector<float> b(img.size()), tmp(img.size());
    for (size_t i = 0; i < img.size(); ++i) b[i] = img[i] > 0.6f ? (img[i] - 0.6f) : 0.f;
    for (int pass = 0; pass < 3; ++pass)
    {
        const int r = 5;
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
        float l = img[i] + 0.4f * b[i];
        float m = l * (2.51f * l + 0.03f) / (l * (2.43f * l + 0.59f) + 0.14f);
        m = powf(saturate(m), 1.f / 2.2f);
        fputc((int)(m * 255.f + 0.5f), f);
    }
    fclose(f);
    return 0;
}
"""

GALLERY = r"""
int main(int argc, char** argv)
{
    // argv: out.ppm expo before(0/1): rows = kinds (curtains, open room, kitchen, TV, blinds, shop open, shop shut),
    // columns = six windows of that kind (hashes), each 1.52 x 1.32 m (the shop 6 x 2.2 m squeezed into the cell)
    const float expo = (float)atof(argv[2]);
    const bool before = argc > 3 && atoi(argv[3]) != 0;
    const int CW = 150, CH = 130, GAP = 14, COLS = 6, ROWS = 7;
    const int W = COLS * (CW + GAP) + GAP, H = ROWS * (CH + GAP) + GAP;
    const float kinds[ROWS] = {0.f, 1.f, 2.f, 3.f, 6.f, 4.f, 4.f};
    const int tint[ROWS] = {0, 0, 1, 2, 0, 3, 3};
    float tints[5][4] = {TINTS_INIT};
    std::vector<float> img(W * H * 3, 0.f);
    for (int i = 0; i < W * H; ++i) { img[i * 3] = 0.012f * expo; img[i * 3 + 1] = 0.012f * expo; img[i * 3 + 2] = 0.013f * expo; }
    for (int r = 0; r < ROWS; ++r)
        for (int cI = 0; cI < COLS; ++cI)
        {
            const float hash = (cI * 0.161f + r * 0.071f + 0.05f) - floorf(cI * 0.161f + r * 0.071f + 0.05f);
            const bool shop = kinds[r] > 3.5f && kinds[r] < 4.5f;
            const float w = shop ? 6.f : 1.52f, h = shop ? 2.12f : 1.32f;
            const float level = r == 6 ? -0.4f : (cI == 5 && !shop ? 0.3f : 0.6f + 0.12f * cI);
            const float3 col = float3{tints[tint[r]][0], tints[tint[r]][1], tints[tint[r]][2]};
            for (int y = 0; y < CH; ++y)
                for (int x = 0; x < CW; ++x)
                {
                    float2 uv = float2{(x + 0.5f) / CW, (y + 0.5f) / CH};
                    float3 wp = float3{0.f, 0.f, (0.5f - uv.y) * h * 100.f};
                    float3 c = before ? col * tints[tint[r]][3] : WindowGlow(uv, kinds[r], hash, level, w, h, 0.f, wp, 3.f + cI, col, tints[tint[r]][3]);
                    if (before && r == 6) c = float3{0.004f, 0.005f, 0.008f};
                    const int px = GAP + cI * (CW + GAP) + x, py = GAP + r * (CH + GAP) + y;
                    for (int k = 0; k < 3; ++k) img[(py * W + px) * 3 + k] = c[k] * expo;
                }
        }
    FILE* f = fopen(argv[1], "wb");
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (size_t i = 0; i < img.size(); ++i)
    {
        float l = img[i];
        float m = l * (2.51f * l + 0.03f) / (l * (2.43f * l + 0.59f) + 0.14f);
        m = powf(saturate(m), 1.f / 2.2f);
        fputc((int)(m * 255.f + 0.5f), f);
    }
    fclose(f);
    return 0;
}
"""

EXTRA = r"""
static inline float ddy(float) { return 0.f; }
static inline float2 abs(float2 a) { return float2{std::fabs(a.x), std::fabs(a.y)}; }
static inline float atan2(float y, float x) { return std::atan2(y, x); }
"""


def source(with_view, main=None):
    parts = [HV.PRELUDE, "#include <cstdlib>\n#include <cstring>\n", EXTRA]
    sig = [("WindowGlow", N.WINDOW_GLOW, "float3", [("float2", "UV"), ("float", "Kind"), ("float", "Hash"), ("float", "Level"),
                                                   ("float", "Wm"), ("float", "Hm"), ("float", "Cz"), ("float3", "WP"),
                                                   ("float", "T"), ("float3", "Col"), ("float", "Int")]),
           ("BuildingTone", N.BUILDING_TONE, "float3", [("float3", "Lc"), ("float", "G"), ("float2", "Seed"), ("float", "T")]),
           ("FountainGlow", N.FOUNTAIN_GLOW, "float3", [("float2", "UV"), ("float2", "A"), ("float", "T"), ("float3", "L"), ("float", "Glow")]),
           ("DropGlow", N.DROP_GLOW, "float3", [("float3", "L"), ("float", "Glow")]),
           ("LampPool", N.LAMP_POOL, "float3", [("float2", "UV"), ("float3", "Col"), ("float", "Int"), ("float3", "WP"),
                                                ("float3", "Cam"), ("float", "FadeFrom"), ("float", "FadeTo")])]
    for name, code, ret, ins in sig:
        args = ", ".join("%s %s" % (t, n) for t, n in ins)
        parts.append("static %s %s(%s)\n{\n%s\n}\n" % (ret, name, args, HV.cxx(code)))
    if main is not None:
        parts.append(main.replace("TINTS_INIT", ", ".join("{%g, %g, %g, %g}" % (c[0], c[1], c[2], i) for c, i in TINTS)))
    elif with_view:
        parts.append(VIEW)
    else:
        parts.append("int main() { return 0; }\n")
    return "\n".join(parts)


def build(with_view, out_dir, main=None):
    src = os.path.join(out_dir, "night_view.cpp")
    exe = os.path.join(out_dir, "night_view")
    with open(src, "w") as f:
        f.write(source(with_view, main))
    r = subprocess.run(["clang++", "-std=c++17", "-O2", "-Wall", "-Werror", "-Wno-unused-function", "-Wno-unused-result",
                        "-o", exe, src], capture_output=True, text=True)
    if r.returncode:
        sys.stdout.write(r.stderr[-6000:])
        sys.exit(1)
    return exe


def scene(args):
    plan = json.load(open(PLAN))
    # a stretch of the wall round the view (the walls curve: the plane is fitted to this stretch only)
    flats = [f for f in plan["wall_dwellings"] if f["wall"] == args.wall and abs(f["door"][1] - args.y) < 90.0]
    lamps = [lp for lp in plan["lamps"] if lp["wall"] == args.wall and abs(lp["foot"][1] - args.y) < 90.0]
    ws = []
    pts = []
    import math
    for f in flats:
        yaw = math.radians(f["yaw"])
        nx, ny = math.cos(yaw), math.sin(yaw)
        for w in f["windows"]:
            upper = w["storey"] > 0
            tint, kind, level = window_look(w["id"], f["id"], False, upper)
            lit = args.all or schedule_lit(f["id"], w["id"], upper, args.hour, args.day)
            x, y, z = w["map"]
            pts.append((x, y))
            ws.append((x + nx * 0.01, y + ny * 0.01, z, nx, ny, w["size"][0] - 0.08, w["size"][1] - 0.08, kind, tint, level,
                       frac(hash_name(w["id"]), 5), 1 if lit else 0))
    # the wall's line x = a + b y (least squares over the windows)
    n = len(pts)
    my = sum(p[1] for p in pts) / n
    mx = sum(p[0] for p in pts) / n
    b = sum((p[1] - my) * (p[0] - mx) for p in pts) / max(1e-6, sum((p[1] - my) ** 2 for p in pts))
    a = mx - b * my
    ground = flats[0]["door"][2]
    ls = []
    for lp in lamps:
        yaw = math.radians(lp["yaw"])
        ls.append((lp["head"][0], lp["head"][1], lp["head"][2], lp["foot"][2], -math.sin(yaw), math.cos(yaw)))
    lines = ["%d %d" % (len(ws), len(ls))]
    lines += [" ".join(str(v) for v in w) for w in ws]
    lines += [" ".join(str(v) for v in lp) for lp in ls]
    lines += ["%f %f %f %f" % (c[0], c[1], c[2], i) for c, i in TINTS]
    lines.append("%f %f %f %f %f" % (a, b, ground, 4.6, POOL_INT))
    return "\n".join(lines) + "\n", (a, b, ground)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mode", choices=("check", "view", "gallery"))
    ap.add_argument("out", nargs="?")
    ap.add_argument("--wall", default="W3")
    ap.add_argument("--y", type=float, default=420.0)
    ap.add_argument("--hour", type=float, default=21.0)
    ap.add_argument("--day", type=int, default=355)
    ap.add_argument("--before", action="store_true")
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--eye", default="lane")
    ap.add_argument("--expo", type=float, default=0.45)
    ap.add_argument("--time", type=float, default=12.0)
    args = ap.parse_args()
    tmp = tempfile.mkdtemp(prefix="city_night_")
    if args.mode == "check":
        build(False, tmp)
        kinds = {}
        plan = json.load(open(PLAN))
        for f in plan["wall_dwellings"]:
            for w in f["windows"]:
                k = window_look(w["id"], f["id"], False, w["storey"] > 0)[1]
                kinds[k] = kinds.get(k, 0) + 1
        print("HLSL compiles; wall-flat windows by kind:", dict(sorted(kinds.items())))
        bad = [k for k in kinds if kinds[k] < 30]
        if bad:
            print("FAIL: kinds with almost no windows", bad)
            sys.exit(1)
        return
    if args.mode == "gallery":
        exe = build(False, tmp, GALLERY)
        ppm = os.path.join(tmp, "out.ppm")
        subprocess.run([exe, ppm, str(args.expo), "1" if args.before else "0"], check=True)
        from PIL import Image
        Image.open(ppm).save(args.out)
        print("wrote", args.out)
        return
    exe = build(True, tmp)
    data, (a, b, ground) = scene(args)
    dpath = os.path.join(tmp, "scene.txt")
    with open(dpath, "w") as f:
        f.write(data)
    wx = a + b * args.y
    if args.eye == "front":
        eye, fwd = (wx + 24.0, args.y, ground + 4.5), (-1.0, 0.0, 0.0)
    else:
        eye, fwd = (wx + 11.0, args.y - 20.0, ground + 1.7), (-0.42 + b, 1.0, 0.07)
    ppm = os.path.join(tmp, "out.ppm")
    subprocess.run([exe, ppm, dpath, "1" if args.before else "0"] + [str(v) for v in eye + fwd] +
                   [str(args.expo), str(args.time)], check=True)
    from PIL import Image
    Image.open(ppm).save(args.out)
    print("wrote", args.out)


if __name__ == "__main__":
    main()
