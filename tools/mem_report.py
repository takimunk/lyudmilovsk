#!/usr/bin/env python3
"""Memory per graphics level (tools/bench_mem.sh, docs/benchmark.md "Memory per level").

  python3 tools/mem_report.py --build <dir> <level>   L<level>.json from the run's raw files in <dir>
  python3 tools/mem_report.py <dir>/L0.json ...        a Markdown table, one row per file (several runs compare)

Raw files of one level: L<n>.probe.json (unreal/scripts/mem_probe.py), L<n>.samples.csv (footprint / RSS sampled from
outside), L<n>.log (the "MEMPROBE capture" part: lyud.Gfx, rhi.DumpMemory, rhi.DumpResourceMemory), L<n>.memreport.gz,
L<n>.bench.json (the terrace segment). Every parse is best effort: a missing piece is null, never an error.
"""
import csv
import gzip
import json
import os
import re
import sys

LOG_PREFIX = re.compile(r"^\[[^\]]*\]\[[^\]]*\]\w+:\s*(?:(?:Display|Warning|Error|Log):\s*)?")
# rhi.DumpResourceMemory: "Name: Lumen.SceneDepth - Type: Texture2D - Size: 12.500000000 MB - Flags: ..."
RESOURCE = re.compile(r"Name:\s*(.+?)\s+-\s+Type:\s*(\S+)\s+-\s+Size:\s*([\d.]+)\s*MB")
MB_PAIR = re.compile(r"^\s*([A-Za-z][^:=]{1,80}?)\s*[:=]\s*([\d.]+)\s*MB\b")
# which pool a named GPU resource belongs to (first match wins)
POOLS = [
    ("vsm", re.compile(r"Shadow\.Virtual|VirtualShadowMap|\bVSM", re.I)),
    ("lumen", re.compile(r"Lumen", re.I)),
    ("distance_fields", re.compile(r"DistanceField|GlobalDistanceField|\bSDF\b|HeightField", re.I)),
    ("nanite", re.compile(r"Nanite", re.I)),
    ("virtual_texture", re.compile(r"VirtualTexture|PhysicalTexture|\bRVT\b|\bSVT\b", re.I)),
]


def load_json(path):
    try:
        with open(path) as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


def read_text(path):
    try:
        if path.endswith(".gz"):
            with gzip.open(path, "rt", errors="replace") as f:
                return f.read()
        with open(path, errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def clean(line):
    return LOG_PREFIX.sub("", line.rstrip("\r\n"))


def capture_section(log):
    lines, on = [], False
    for raw in log.splitlines():
        line = clean(raw)
        if "MEMPROBE capture begin" in line:
            on, lines = True, []
        elif "MEMPROBE capture end" in line:
            break
        elif on:
            lines.append(line)
    return lines


def parse_resources(lines):
    """Per pool and in all (MB) from rhi.DumpResourceMemory lines, plus the largest few."""
    seen, pools, total = {}, {}, 0.0
    for line in lines:
        m = RESOURCE.search(line)
        if not m:
            continue
        name, mb = m.group(1), float(m.group(3))
        key = (name, m.group(2), mb)
        if key in seen:  # the same dump in the log and in a memreport: count once
            continue
        seen[key] = True
        total += mb
        for pool, rx in POOLS:
            if rx.search(name):
                pools[pool] = pools.get(pool, 0.0) + mb
                break
    if not seen:
        return None
    top = sorted(seen, key=lambda k: -k[2])[:15]
    return {"listed_mb": round(total, 1), "entries": len(seen),
            "pools_mb": {k: round(v, 1) for k, v in pools.items()},
            "top": [{"name": n, "type": t, "mb": round(mb, 1)} for n, t, mb in top]}


def parse_section(lines, start, stop="MEMPROBE exec"):
    """'name: N MB' pairs printed by one command (from its MEMPROBE exec line to the next)."""
    out, on = {}, False
    for line in lines:
        if "MEMPROBE exec" in line:
            on = start in line
            continue
        if on:
            m = MB_PAIR.match(line)
            if m:
                out[m.group(1).strip()] = float(m.group(2))
    return out or None


def parse_memreport(text):
    if not text:
        return None
    r = {}
    m = re.search(r"Process Physical Memory:\s*([\d.]+)\s*MB used,\s*([\d.]+)\s*MB peak", text)
    if m:
        r["process_physical_mb"], r["process_physical_peak_mb"] = float(m.group(1)), float(m.group(2))
    m = re.search(r"Process Virtual Memory:\s*([\d.]+)\s*MB used,\s*([\d.]+)\s*MB peak", text)
    if m:
        r["process_virtual_mb"], r["process_virtual_peak_mb"] = float(m.group(1)), float(m.group(2))
    # ListTextures: "Total size: InMem= 1234.56 MB  OnDisk= ..." (several listings: keep the largest)
    tex = [float(x) for x in re.findall(r"Total size:\s*InMem=\s*([\d.]+)\s*MB", text)]
    if tex:
        r["textures_in_mem_mb"] = max(tex)
    # texture streaming summaries differ between versions: any "... pool ... N MB" line, raw
    pool = []
    for line in text.splitlines():
        if re.search(r"stream", line, re.I) and re.search(r"pool", line, re.I) and re.search(r"[\d.]+\s*MB", line):
            pool.append(line.strip()[:200])
    if pool:
        r["streaming_pool_lines"] = pool[:10]
    m = re.search(r"Pooled Render Targets?[^\n]*?([\d.]+)\s*MB", text, re.I)
    if m:
        r["render_target_pool_mb"] = float(m.group(1))
    res = parse_resources(text.splitlines())
    if res:
        r["resources"] = res
    return r or None


def samples(path, capture_epoch):
    rows = []
    try:
        with open(path) as f:
            for row in csv.DictReader(f):
                def num(k):
                    try:
                        return float(row.get(k, "-"))
                    except (TypeError, ValueError):
                        return None
                rows.append({"epoch": num("epoch"), "t_s": num("t_s"), "rss_mb": num("rss_mb"),
                             "footprint_mb": num("footprint_mb"), "peak_mb": num("peak_mb")})
    except OSError:
        return None
    if not rows:
        return None

    def mem(r):  # footprint where the OS gives it (macOS), else RSS
        return r["footprint_mb"] if r["footprint_mb"] is not None else r["rss_mb"]
    vals = [mem(r) for r in rows if mem(r) is not None]
    peaks = [r["peak_mb"] for r in rows if r["peak_mb"] is not None]
    before = [r for r in rows if capture_epoch and r["epoch"] is not None and r["epoch"] <= capture_epoch + 1]
    settled = before[-1] if before else None
    return {
        "count": len(rows), "source": "footprint" if any(r["footprint_mb"] is not None for r in rows) else "rss",
        "peak_mb": max(vals + peaks) if vals or peaks else None,
        "settled_mb": mem(settled) if settled else None,
        "settled_rss_mb": settled["rss_mb"] if settled else None,
        "rows": rows,
    }


def build(d, level):
    p = lambda ext: os.path.join(d, "L%s.%s" % (level, ext))
    probe = load_json(p("probe.json")) or {}
    lines = capture_section(read_text(p("log")))
    bench = load_json(p("bench.json"))
    b = None
    if bench and bench.get("presets"):
        pr, o = bench["presets"][0], bench["presets"][0]["overall"]
        b = {"segment": ",".join(pr.get("segments", {}).keys()), "frames": o["frames"],
             "frame_ms_median": o["frame_ms"]["median"], "frame_ms_p95": o["frame_ms"]["p95"],
             "gpu_ms_median": o["gpu_ms"]["median"], "game_ms_median": o["game_ms"]["median"],
             "render_ms_median": o["render_ms"]["median"], "memory_mb_max": o["memory_mb"]["max"],
             "screen_percentage": pr.get("screen_percentage"), "resolution": bench.get("resolution"),
             "machine": bench.get("machine"), "label": bench.get("label")}
    gfx = [l[l.index("GFXTEST") + 8:] for l in lines if "GFXTEST" in l]
    readback = [l for l in lines if re.match(r"r\.(Streaming\.PoolSize|ScreenPercentage)\s*=", l)]
    r = {
        "level": int(level), "spot": probe.get("spot"), "setup": probe.get("setup"), "settle_s": probe.get("settle_s"),
        "pawn": probe.get("pawn"), "probe_frame_ms": probe.get("frame_ms"), "cvars": probe.get("cvars"),
        "streaming_pool_size_mb": (probe.get("cvars") or {}).get("r.Streaming.PoolSize"),
        "gfx": gfx[0] if gfx else None, "cvar_readback": readback or None,
        "process": samples(p("samples.csv"), probe.get("capture_epoch")),
        "rhi_dump_memory": parse_section(lines, "rhi.DumpMemory"),
        "rhi_resources": parse_resources(lines),
        "memreport": parse_memreport(read_text(p("memreport.gz"))),
        "memreport_file": os.path.basename(p("memreport.gz")) if os.path.exists(p("memreport.gz")) else None,
        "bench": b,
    }
    if not probe and not r["process"]:
        print("mem_report: level %s has neither a probe nor samples in %s" % (level, d), file=sys.stderr)
        return 1
    with open(p("json"), "w") as f:
        json.dump(r, f, indent=1)
    print("mem_report: wrote %s" % p("json"))
    return 0


def fmt(v, f="%.0f"):
    return f % v if isinstance(v, (int, float)) else "-"


def pools(r):
    res = r.get("rhi_resources") or (r.get("memreport") or {}).get("resources") or {}
    return res.get("pools_mb", {}), res.get("listed_mb")


def table(paths):
    print("| run | level | settled MB | peak MB | src | textures MB | pool cvar | GPU listed MB | Lumen | VSM | DF "
          "| Nanite | probe frame ms | bench frame med | p95 | GPU ms | screen % |")
    print("|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|")
    for path in paths:
        r = load_json(path)
        if not r:
            continue
        run = os.path.basename(os.path.dirname(os.path.abspath(path)))
        pr, mr, b = r.get("process") or {}, r.get("memreport") or {}, r.get("bench") or {}
        pl, listed = pools(r)
        fm = (r.get("probe_frame_ms") or {}).get("median")
        print("| %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |" % (
            run, r["level"], fmt(pr.get("settled_mb") or mr.get("process_physical_mb")),
            fmt(pr.get("peak_mb") or mr.get("process_physical_peak_mb")), pr.get("source", "memreport" if mr else "-"),
            fmt(mr.get("textures_in_mem_mb")), fmt(r.get("streaming_pool_size_mb")), fmt(listed),
            fmt(pl.get("lumen")), fmt(pl.get("vsm")), fmt(pl.get("distance_fields")), fmt(pl.get("nanite")),
            fmt(fm, "%.1f"), fmt(b.get("frame_ms_median"), "%.1f"), fmt(b.get("frame_ms_p95"), "%.1f"),
            fmt(b.get("gpu_ms_median"), "%.1f"), fmt(b.get("screen_percentage"))))
    print()
    print("settled: the sample at the capture (after SETTLE s at the spot); peak: the whole run, loading included "
          "(footprint on macOS, RSS on Linux). textures: memreport ListTextures InMem; pools: rhi.DumpResourceMemory "
          "by name. Frame ms: probe = standing at the spot, bench = the terrace segment.")


if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) == 3 and a[0] == "--build":
        sys.exit(build(a[1], a[2]))
    if not a or a[0].startswith("-"):
        print(__doc__)
        sys.exit(2)
    table(a)
