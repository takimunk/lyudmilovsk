#!/usr/bin/env python3
"""Memory per graphics level (tools/bench_mem.sh, docs/benchmark.md "Memory per level").

  python3 tools/mem_report.py --build <dir> <level>   L<level>.json from the run's raw files in <dir>
  python3 tools/mem_report.py <dir>/L0.json ...        a Markdown table, one row per file (several runs compare)
  python3 tools/mem_report.py --selftest               the parsers against reconstructed fixtures (bottom of the file)

Raw files of one level: L<n>.probe.json (unreal/scripts/mem_probe.py), L<n>.samples.csv (footprint / RSS sampled from
outside), L<n>.log (the "MEMPROBE capture" part: lyud.Gfx, rhi.DumpMemory, rhi.DumpResourceMemory), L<n>.memreport.gz,
L<n>.bench.json (the terrace segment). Every parse is best effort: a missing piece is null, never an error, and the table names what was missing.
"""
import csv
import gzip
import json
import os
import re
import sys

LOG_PREFIX = re.compile(r"^\[[^\]]*\]\[[^\]]*\]\w+:\s*(?:(?:Display|Warning|Error|Log|Verbose):\s*)?")
LOG_PREFIX_BARE = re.compile(r"^\w+:\s*(?:Display|Warning|Error|Log|Verbose):\s*")  # "LogRHI: Display: ..." (no time)
# a size: "12.5 MB", "12.500MB", "1,234.56 KB", "5.0G", "524288 bytes"; the unit's absence means MB
NUM = r"(\d[\d,]*(?:\.\d+)?)"
UNIT = r"(GiB|MiB|KiB|GB|MB|KB|Bytes|bytes|B|G|M|K)?"
SIZE = NUM + r"\s*" + UNIT
UNIT_MB = {"G": 1024.0, "GB": 1024.0, "GIB": 1024.0, "M": 1.0, "MB": 1.0, "MIB": 1.0,
           "K": 1 / 1024.0, "KB": 1 / 1024.0, "KIB": 1 / 1024.0, "B": 1 / 1048576.0, "BYTES": 1 / 1048576.0}

# rhi.DumpResourceMemory (RHI.cpp): "Name: Lumen.SceneDepth - Type: Texture - Size: 12.500000000 MB - Flags: RT|..."
RESOURCE = re.compile(r"Name:\s*(.+?)\s*[-|,]\s*Type:\s*(\S+?)\s*[-|,]\s*Size:\s*" + SIZE, re.I)
# its last line: "Shown 50 entries. Size: 812.34/1534.12 MB (52.95% of total allocated memory)"
RESOURCE_SUMMARY = re.compile(r"Shown\s+(\d+)\s+entries.*?Size:\s*" + NUM + r"\s*" + UNIT + r"\s*/\s*" + SIZE, re.I)
# rhi.DumpMemory (stat group RHI, FStatsUtils::DebugPrint): "123.45KB - Render target memory 2D" (or "name: N MB",
# "name = N MB" elsewhere) and the last line "1234.567MB total"
RHIMEM_HEADER = re.compile(r"RHI resource memory", re.I)
RHIMEM_VALUE_FIRST = re.compile(r"^\s*" + SIZE + r"\s*[-:]\s+(.*\S)")
RHIMEM_NAME_FIRST = re.compile(r"^\s*([A-Za-z][^:=]{1,80}?)\s*[:=]\s*" + SIZE + r"\s*$")
RHIMEM_TOTAL = re.compile(r"^\s*" + SIZE + r"\s*total\s*$", re.I)
# r.DumpRenderTargetPoolMemory (RenderTargetPool.cpp): header "Pooled Render Targets:", per target
# "  12.500MB 1920x1080           1mip(s) Lumen.SceneDepth (PF_R32_FLOAT) Unused frames: 0", the end
# "310.123MB total, 290.000MB used, 20.123MB unused, 87 render targets", then "Deferred Render Targets:" likewise
RTPOOL_HEADER = re.compile(r"Pooled Render Targets", re.I)
RTPOOL_DEFERRED = re.compile(r"Deferred Render Targets", re.I)
RTPOOL_ENTRY = re.compile(r"^\s*" + SIZE + r"\s+\d+\s*x\s*\d+.*?\d+\s*mips?(?:\(s\))?\s+(\S.*?)\s+\((?:PF_)?\w+\)", re.I)
RTPOOL_TOTAL = re.compile(SIZE + r"\s*total\s*,\s*" + SIZE + r"\s*used(?:\s*,\s*" + SIZE + r"\s*unused)?"
                          r"(?:\s*,\s*(\d+)\s*render targets)?", re.I)
# memreport: "Process Physical Memory: 9512.31 MB used, 10240.55 MB peak" (FGenericPlatformMemory::DumpStats)
PROC_MEM = r"Process %s Memory:\s*" + SIZE + r"\s*used\s*,\s*" + SIZE + r"\s*peak"
# ListTextures: "Total size: InMem= 1234.56 MB  OnDisk= 2345.67 MB  Count=1234, ..." (older "Current= / Max=")
TEX_TOTAL = re.compile(r"^\s*Total size:\s*(?:InMem|Current)\s*=\s*" + SIZE, re.I | re.M)
MEMREPORT_CMD = re.compile(r"MemReport:\s*Begin command\s*\"?([^\"]+)\"?", re.I)

# which pool a named GPU resource belongs to (first match wins); names are RDG debug names: "Lumen.SceneDepth",
# "Shadow.Virtual.PhysicalPagePool", "DistanceFields.DistanceFieldBrickTexture", "GlobalDistanceField.PageAtlas",
# "Nanite.StreamingManager.ClusterPageData"
POOLS = [
    ("vsm", re.compile(r"^Shadow\.Virtual|VirtualShadowMap|\bVSM\b", re.I)),
    ("lumen", re.compile(r"^Lumen|Lumen\.", re.I)),
    ("distance_fields", re.compile(r"^DistanceField|GlobalDistanceField|DistanceFields\.|\bSDF\b|HeightField", re.I)),
    ("nanite", re.compile(r"^Nanite|Nanite\.", re.I)),
    ("virtual_texture", re.compile(r"VirtualTexture|PhysicalTexture|\bRVT\b|\bSVT\b", re.I)),
]
POOL_COLUMNS = [("lumen", "Lumen"), ("vsm", "VSM"), ("distance_fields", "DF"), ("nanite", "Nanite")]


def to_mb(num, unit):
    v = float(num.replace(",", ""))
    return v * UNIT_MB.get((unit or "MB").upper(), 1.0)


def pool_of(name):
    for pool, rx in POOLS:
        if rx.search(name):
            return pool
    return None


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
    line = line.rstrip("\r\n")
    out = LOG_PREFIX.sub("", line)
    return LOG_PREFIX_BARE.sub("", line) if out == line else out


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


def commands_seen(lines):
    """Console commands whose output the text holds: the probe's "MEMPROBE exec <cmd>" and memreport's
    "MemReport: Begin command "<cmd>"" markers, lower case."""
    seen = []
    for line in lines:
        m = MEMREPORT_CMD.search(line)
        if m:
            seen.append(m.group(1).strip().lower())
        elif "MEMPROBE exec" in line:
            seen.append(line.split("MEMPROBE exec", 1)[1].strip().lower())
    return seen


def parse_resources(lines):
    """Per pool and in all (MB) from rhi.DumpResourceMemory lines, plus the largest few."""
    seen, pools, total, summary = {}, {}, 0.0, None
    for line in lines:
        m = RESOURCE_SUMMARY.search(line)
        if m:
            summary = {"shown": int(m.group(1)), "shown_mb": round(to_mb(m.group(2), m.group(3) or m.group(5)), 1),
                       "total_mb": round(to_mb(m.group(4), m.group(5)), 1)}
            continue
        m = RESOURCE.search(line)
        if not m:
            continue
        name, mb = m.group(1).strip(), to_mb(m.group(3), m.group(4))
        key = (name, m.group(2), round(mb, 6))
        if key in seen:  # the same dump in the log and in a memreport: count once
            continue
        seen[key] = mb
        total += mb
        pool = pool_of(name)
        if pool:
            pools[pool] = pools.get(pool, 0.0) + mb
    if not seen and not summary:
        return None
    top = sorted(seen, key=lambda k: -seen[k])[:15]
    return {"listed_mb": round(total, 1) if seen else None, "entries": len(seen), "summary": summary,
            "pools_mb": {k: round(v, 1) for k, v in pools.items()},
            "top": [{"name": n, "type": t, "mb": round(seen[(n, t, mb)], 1)} for n, t, mb in top]}


def parse_rhi_memory(lines):
    """rhi.DumpMemory: {name: MB} after its "RHI resource memory" header and the "N MB total" line."""
    out, total, on = {}, None, False
    for line in lines:
        if RHIMEM_HEADER.search(line):
            on, out, total = True, {}, None
            continue
        if not on:
            continue
        m = RHIMEM_TOTAL.match(line)
        if m:
            total = to_mb(m.group(1), m.group(2))
            on = False
            continue
        m = RHIMEM_VALUE_FIRST.match(line)
        if m and m.group(2):  # a unit is required here, so that stray numbers do not count
            out[m.group(3).strip()] = round(to_mb(m.group(1), m.group(2)), 2)
            continue
        m = RHIMEM_NAME_FIRST.match(line)
        if m and m.group(3):
            out[m.group(1).strip()] = round(to_mb(m.group(2), m.group(3)), 2)
            continue
        if line.strip() and ("MEMPROBE" in line or "MemReport:" in line):
            on = False
    if not out and total is None:
        return None
    return {"total_mb": round(total if total is not None else sum(out.values()), 1),
            "total_from": "total line" if total is not None else "sum", "entries": out}


def parse_rt_pool(lines):
    """r.DumpRenderTargetPoolMemory: the pool's totals and its targets summed per pool by name."""
    entries, pools, deferred_mb, totals, on, deferred = 0, {}, 0.0, None, False, False
    top = []
    for line in lines:
        if RTPOOL_DEFERRED.search(line):
            on, deferred = True, True
            continue
        if RTPOOL_HEADER.search(line):
            on, deferred, entries, pools, top, deferred_mb = True, False, 0, {}, [], 0.0
            continue
        if not on:
            continue
        m = RTPOOL_TOTAL.search(line)
        if m and not deferred:
            totals = {"total_mb": round(to_mb(m.group(1), m.group(2)), 1),
                      "used_mb": round(to_mb(m.group(3), m.group(4)), 1)}
            if m.group(5):
                totals["unused_mb"] = round(to_mb(m.group(5), m.group(6)), 1)
            if m.group(7):
                totals["targets"] = int(m.group(7))
            continue
        m = RTPOOL_ENTRY.match(line)
        if m:
            mb, name = to_mb(m.group(1), m.group(2)), m.group(3).strip()
            if deferred:
                deferred_mb += mb
                continue
            entries += 1
            top.append((mb, name))
            pool = pool_of(name)
            if pool:
                pools[pool] = pools.get(pool, 0.0) + mb
    if not entries and not totals:
        return None
    r = {"entries": entries, "listed_mb": round(sum(mb for mb, _ in top), 1),
         "pools_mb": {k: round(v, 1) for k, v in pools.items()},
         "top": [{"name": n, "mb": round(mb, 1)} for mb, n in sorted(top, reverse=True)[:15]]}
    if totals:
        r.update(totals)
    if deferred_mb:
        r["deferred_mb"] = round(deferred_mb, 1)
    return r


def parse_memreport(text):
    if not text:
        return None
    r = {}
    lines = [clean(l) for l in text.splitlines()]
    for kind in ("Physical", "Virtual"):
        m = re.search(PROC_MEM % kind, text, re.I)
        if m:
            r["process_%s_mb" % kind.lower()] = round(to_mb(m.group(1), m.group(2)), 1)
            r["process_%s_peak_mb" % kind.lower()] = round(to_mb(m.group(3), m.group(4)), 1)
    # several listings (alpha sort, per group): keep the largest whole-list total
    tex = [to_mb(n, u) for n, u in TEX_TOTAL.findall(text)]
    if tex:
        r["textures_in_mem_mb"] = round(max(tex), 1)
    # texture streaming summaries differ between versions: any "... stream ... pool ... N MB" line, raw
    pool = [l.strip()[:200] for l in lines
            if re.search(r"stream", l, re.I) and re.search(r"pool", l, re.I) and re.search(r"[\d.]+\s*MB", l)]
    if pool:
        r["streaming_pool_lines"] = pool[:10]
    rt = parse_rt_pool(lines)
    if rt:
        r["render_target_pool"] = rt
        if rt.get("total_mb") is not None:
            r["render_target_pool_mb"] = rt["total_mb"]
    rm = parse_rhi_memory(lines)
    if rm:
        r["rhi_dump_memory"] = rm
    res = parse_resources(lines)
    if res:
        r["resources"] = res
    r["commands"] = commands_seen(lines) or None
    r["missing"] = missing_sections(r.get("resources"), r.get("rhi_dump_memory"), r.get("render_target_pool"),
                                    r.get("process_physical_mb"), r.get("textures_in_mem_mb"))
    return r


def missing_sections(res, rhimem, rtpool, physical="skip", textures="skip"):
    miss = []
    if not (res and res.get("entries")):
        miss.append("rhi.DumpResourceMemory")
    if not rhimem:
        miss.append("rhi.DumpMemory")
    if not rtpool:
        miss.append("r.DumpRenderTargetPoolMemory")
    if physical is None:
        miss.append("Process Physical Memory")
    if textures is None:
        miss.append("ListTextures")
    return miss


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
        "level": int(level), "start_at": probe.get("start_at"), "spot": probe.get("spot"), "setup": probe.get("setup"), "settle_s": probe.get("settle_s"),
        "pawn": probe.get("pawn"), "probe_frame_ms": probe.get("frame_ms"), "cvars": probe.get("cvars"),
        "streaming_pool_size_mb": (probe.get("cvars") or {}).get("r.Streaming.PoolSize"),
        "gfx": gfx[0] if gfx else None, "cvar_readback": readback or None,
        "process": samples(p("samples.csv"), probe.get("capture_epoch")),
        "rhi_dump_memory": parse_rhi_memory(lines),
        "rhi_resources": parse_resources(lines),
        "render_target_pool": parse_rt_pool(lines),
        "log_commands": commands_seen(lines) or None,
        "memreport": parse_memreport(read_text(p("memreport.gz"))),
        "memreport_file": os.path.basename(p("memreport.gz")) if os.path.exists(p("memreport.gz")) else None,
        "bench": b,
    }
    r["log_missing"] = missing_sections(r["rhi_resources"], r["rhi_dump_memory"], r["render_target_pool"])
    if not lines:
        r["log_missing"] = ["MEMPROBE capture (no L%s.log or no capture begin/end)" % level]
    if not probe and not r["process"]:
        print("mem_report: level %s has neither a probe nor samples in %s" % (level, d), file=sys.stderr)
        return 1
    with open(p("json"), "w") as f:
        json.dump(r, f, indent=1)
    print("mem_report: wrote %s" % p("json"))
    return 0


def fmt(v, f="%.0f"):
    return f % v if isinstance(v, (int, float)) else "-"


def first(*vals):
    for v in vals:
        if v is not None:
            return v
    return None


def gpu_views(r):
    """Where the GPU numbers come from, best first: rhi.DumpResourceMemory (every named resource; empty where the
    RHI does not track resources), then the render-target pool (pooled targets only: Lumen's surface cache, the VSM
    page pool, the distance-field atlases; no Nanite buffers). Log first, memreport second."""
    mr = r.get("memreport") or {}
    res = r.get("rhi_resources") or mr.get("resources")
    rt = r.get("render_target_pool") or mr.get("render_target_pool")
    rm = r.get("rhi_dump_memory") or mr.get("rhi_dump_memory")
    if isinstance(rm, dict) and "entries" not in rm:  # L<n>.json from the old parser: {name: MB}
        rm = {"total_mb": sum(rm.values()), "entries": rm}
    return res, rt, rm


def pool_cells(r):
    res, rt, _ = gpu_views(r)
    if res and res.get("entries"):
        src, pl = "rhires", res.get("pools_mb", {})
    elif rt and rt.get("entries"):
        src, pl = "rtpool", rt.get("pools_mb", {})
    else:
        return "", ["no rhires/rtpool"] * len(POOL_COLUMNS)
    cells = []
    for key, _ in POOL_COLUMNS:
        if key == "nanite" and src == "rtpool" and key not in pl:
            cells.append("n/a rtpool")  # Nanite's buffers are not pooled render targets
        else:
            cells.append(fmt(pl.get(key, 0.0)))
    return src, cells


def missing_of(r):
    """The sections no source had (the log's capture and the memreport both), for the note under the table."""
    mr = r.get("memreport")
    res, rt, rm = gpu_views(r)
    miss = missing_sections(res, rm, rt)
    if not r.get("memreport_file"):
        miss.append("memreport file")
    elif mr is not None:
        if mr.get("process_physical_mb") is None:
            miss.append("memreport Process Physical Memory")
        if mr.get("textures_in_mem_mb") is None:
            miss.append("memreport ListTextures total")
    if not (r.get("process") or {}).get("count"):
        miss.append("samples")
    if not r.get("bench"):
        miss.append("bench")
    return miss


def table(paths):
    print("| run | level | settled MB | peak MB | src | textures MB | pool cvar | GPU listed MB | RT pool MB "
          "| rhi.DumpMemory MB | Lumen | VSM | DF | Nanite | pools from | probe frame ms | bench frame med | p95 "
          "| GPU ms | screen % |")
    print("|" + "---|" * 20)
    notes = []
    for path in paths:
        r = load_json(path)
        if not r or "level" not in r:  # not an L<n>.json (a probe or bench file given by a glob)
            continue
        run = os.path.basename(os.path.dirname(os.path.abspath(path)))
        pr, mr, b = r.get("process") or {}, r.get("memreport") or {}, r.get("bench") or {}
        res, rt, rm = gpu_views(r)
        src, cells = pool_cells(r)
        # settled: memreport's own number is exact and taken at the capture; the sample at the capture otherwise
        settled = first(mr.get("process_physical_mb"), pr.get("settled_mb"))
        settled_src = "memreport" if mr.get("process_physical_mb") is not None else pr.get("source", "-")
        peaks = [v for v in (pr.get("peak_mb"), mr.get("process_physical_peak_mb")) if v is not None]
        peak = max(peaks) if peaks else None
        fm = (r.get("probe_frame_ms") or {}).get("median")
        listed = first((res or {}).get("listed_mb"), ((res or {}).get("summary") or {}).get("total_mb"))
        rt_mb = first((rt or {}).get("total_mb"), (rt or {}).get("listed_mb"))
        print("| %s |" % " | ".join(str(x) for x in [
            run, r["level"], fmt(settled, "%.1f"), fmt(peak, "%.1f"), settled_src,
            fmt(mr.get("textures_in_mem_mb")) if mr else "no memreport", fmt(r.get("streaming_pool_size_mb")),
            fmt(listed) if res else "no rhires", fmt(rt_mb) if rt else "no rtpool",
            fmt((rm or {}).get("total_mb")) if rm else "no rhimem"] + cells + [
            src or "-", fmt(fm, "%.1f"), fmt(b.get("frame_ms_median"), "%.1f"), fmt(b.get("frame_ms_p95"), "%.1f"),
            fmt(b.get("gpu_ms_median"), "%.1f"), fmt(b.get("screen_percentage"))]))
        miss = missing_of(r)
        if miss:
            notes.append("- %s L%s: not found: %s" % (run, r["level"], ", ".join(miss)))
    print()
    if notes:
        print("Missing sections (neither in the log's capture nor in the memreport):")
        print("\n".join(notes))
        print()
    print("settled: memreport's Process Physical Memory at the capture (else the sample at the capture: footprint on "
          "macOS, RSS on Linux); peak: the whole run, loading included. textures: memreport ListTextures InMem. "
          "GPU listed: rhi.DumpResourceMemory's sum; RT pool: r.DumpRenderTargetPoolMemory's total; Lumen / VSM / DF / "
          "Nanite: summed by name prefix from rhi.DumpResourceMemory (rhires) or else the render-target pool (rtpool; "
          "Nanite's buffers are not in it). Frame ms: probe = standing at the spot, bench = the terrace segment.")


# RECONSTRUCTED fixtures: written from the UE 5.x source's format strings (RHI.cpp rhi.DumpMemory /
# rhi.DumpResourceMemory, RenderTargetPool.cpp DumpMemoryUsage, GenericPlatformMemory.cpp DumpStats, ListTextures)
# and fragments pasted in Epic's forums ("SceneColorDeferred (FloatRGBA)", "Total size: InMem= 608.86 MB").
# Not captured from a real run: replace with real lines when a Mac run shows a format these miss.
SELFTEST_LOG = """\
[2026.12.05-10.00.00:000][900]LogPython: Warning: MEMPROBE capture begin
[2026.12.05-10.00.00:000][900]LogPython: Warning: MEMPROBE exec rhi.DumpMemory
[2026.12.05-10.00.00:001][900]LogTemp: RHI resource memory (not tracked by our allocator)
[2026.12.05-10.00.00:001][900]LogTemp: 524288.00KB - Render target memory 2D
[2026.12.05-10.00.00:001][900]LogTemp: 1024.00KB - Render target memory 3D
[2026.12.05-10.00.00:001][900]LogTemp: 307200.00KB - Texture memory 2D
[2026.12.05-10.00.00:001][900]LogTemp: Buffer memory = 100 MB
[2026.12.05-10.00.00:001][900]LogTemp: 931.000MB total
[2026.12.05-10.00.00:002][900]LogPython: Warning: MEMPROBE exec rhi.DumpResourceMemory all
[2026.12.05-10.00.00:002][900]LogRHI: Display: Name: Lumen.SceneDepth - Type: Texture - Size: 64.000000000 MB - Flags: RT|SRV
[2026.12.05-10.00.00:002][900]LogRHI: Display: Name: Lumen.SceneAlbedo - Type: Texture - Size: 32768.000 KB - Flags: RT
[2026.12.05-10.00.00:002][900]LogRHI: Display: Name: Shadow.Virtual.PhysicalPagePool - Type: Texture - Size: 0.125 GB - Flags: UAV
[2026.12.05-10.00.00:002][900]LogRHI: Display: Name: DistanceFields.DistanceFieldBrickTexture - Type: Texture - Size: 48.5 MB - Flags: UAV
[2026.12.05-10.00.00:002][900]LogRHI: Display: Name: GlobalDistanceField.PageAtlas - Type: Texture - Size: 16 MB - Flags: UAV
[2026.12.05-10.00.00:002][900]LogRHI: Display: Name: Nanite.StreamingManager.ClusterPageData - Type: Buffer - Size: 256.000000000 MB - Flags: UAV
[2026.12.05-10.00.00:002][900]LogRHI: Display: Name: SceneColor - Type: Texture - Size: 31.640625000 MB - Flags: RT
[2026.12.05-10.00.00:002][900]LogRHI: Display: Shown 7 entries. Size: 576.14/1534.12 MB (37.56% of total allocated memory)
[2026.12.05-10.00.00:003][900]LogPython: Warning: MEMPROBE exec r.DumpRenderTargetPoolMemory
[2026.12.05-10.00.00:003][900]LogRenderTargetPool: Display: Pooled Render Targets:
[2026.12.05-10.00.00:003][900]LogRenderTargetPool: Display:   64.000MB 4096x4096           1mip(s) Lumen.SceneDepth (PF_R32_FLOAT) Unused frames: 0
[2026.12.05-10.00.00:003][900]LogRenderTargetPool: Display:  128.000MB 16384x8192          1mip(s) Shadow.Virtual.PhysicalPagePool (R32_UINT)
[2026.12.05-10.00.00:003][900]LogRenderTargetPool: Display:   48.500MB  256x 256x 192      1mip(s) DistanceFields.DistanceFieldBrickTexture (G8)
[2026.12.05-10.00.00:003][900]LogRenderTargetPool: Display:   31.641MB 1920x1080           1mip(s) SceneColorDeferred (FloatRGBA)
[2026.12.05-10.00.00:003][900]LogRenderTargetPool: Display: 272.141MB total, 240.500MB used, 31.641MB unused, 4 render targets
[2026.12.05-10.00.00:003][900]LogRenderTargetPool: Display: Deferred Render Targets:
[2026.12.05-10.00.00:003][900]LogRenderTargetPool: Display:    8.000MB 1024x1024           1mip(s) Bloom.Temp (FloatRGBA)
[2026.12.05-10.00.00:003][900]LogRenderTargetPool: Display: 8.000MB Deferred total
[2026.12.05-10.00.00:004][900]LogPython: Warning: MEMPROBE capture end
"""
SELFTEST_MEMREPORT = """\
MemReport: Begin command "Mem FromReport"
Platform Memory Stats for Mac
Process Physical Memory: 12,345.67 MB used, 14.25 GB peak
Process Virtual Memory: 400123.00 MB used, 401000.00 MB peak
MemReport: End command "Mem FromReport"
MemReport: Begin command "r.DumpRenderTargetPoolMemory"
Pooled Render Targets:
   64.000MB 4096x4096           1mip(s) Lumen.SceneDepth (PF_R32_FLOAT) Unused frames: 0
  128.000MB 16384x8192          1mip(s) Shadow.Virtual.PhysicalPagePool (R32_UINT)
192.000MB total, 192.000MB used, 0.000MB unused, 2 render targets
MemReport: End command "r.DumpRenderTargetPoolMemory"
MemReport: Begin command "ListTextures -alphasort"
Total size: InMem= 608.86 MB  OnDisk= 1250.00 MB  Count=2048, CountApplicableToMin=1500
Total PF_DXT1 size: InMem= 100.00 MB  OnDisk= 200.00 MB
MemReport: End command "ListTextures -alphasort"
"""
# bench_mem.sh --parse-footprint (stdin -> "footprint_mb peak_mb"): footprint -f bytes, vmmap --summary, footprint
SELFTEST_FOOTPRINT = [
    ("footprint -f bytes", "UnrealEditor [4242]: 64-bit    Footprint: 13246909235 B (16384 bytes per page)\n"
                           "  phys_footprint:      13246909235 B\n  phys_footprint_peak: 15300000000 B\n",
     "12633.2 14591.2"),
    ("footprint -f bytes, bare", "  phys_footprint: 13246909235\n  phys_footprint_peak: 15300000000\n",
     "12633.2 14591.2"),
    ("vmmap --summary", "Physical footprint:         12.3G\nPhysical footprint (peak):  14.1G\n", "12595.2 14438.4"),
    ("footprint (whole units)", "UnrealEditor [4242]: 64-bit    Footprint: 12 GB (16384 bytes per page)\n"
                                "  phys_footprint:      12 GB\n  phys_footprint_peak: 14 GB\n", "12288.0 14336.0"),
    ("nothing", "usage: footprint [-p pid] ...\n", "- -"),
]


def selftest():
    import subprocess
    fails = []

    def check(what, got, want, tol=0.05):
        if isinstance(want, float):
            ok = isinstance(got, (int, float)) and abs(got - want) <= tol
        else:
            ok = got == want
        print("%s %s: %r%s" % ("ok  " if ok else "FAIL", what, got, "" if ok else " (want %r)" % (want,)))
        if not ok:
            fails.append(what)

    lines = capture_section(SELFTEST_LOG)
    rm = parse_rhi_memory(lines) or {}
    check("rhi.DumpMemory total line", rm.get("total_mb"), 931.0)
    check("rhi.DumpMemory 'N KB - name'", rm.get("entries", {}).get("Render target memory 2D"), 512.0)
    check("rhi.DumpMemory 'name = N MB'", rm.get("entries", {}).get("Buffer memory"), 100.0)
    res = parse_resources(lines) or {}
    pl = res.get("pools_mb", {})
    check("rhires entries", res.get("entries"), 7)
    check("rhires Lumen (MB + KB)", pl.get("lumen"), 96.0)
    check("rhires VSM (GB)", pl.get("vsm"), 128.0)
    check("rhires DF (two prefixes)", pl.get("distance_fields"), 64.5)
    check("rhires Nanite", pl.get("nanite"), 256.0)
    check("rhires summary total", (res.get("summary") or {}).get("total_mb"), 1534.1)
    rt = parse_rt_pool(lines) or {}
    check("rtpool total", rt.get("total_mb"), 272.1)
    check("rtpool entries", rt.get("entries"), 4)
    check("rtpool targets", rt.get("targets"), 4)
    check("rtpool DF (W x H x D)", rt.get("pools_mb", {}).get("distance_fields"), 48.5)
    check("rtpool deferred", rt.get("deferred_mb"), 8.0)
    check("log: nothing missing", missing_sections(res, rm, rt), [])
    check("log: commands", commands_seen(lines), ["rhi.dumpmemory", "rhi.dumpresourcememory all",
                                                 "r.dumprendertargetpoolmemory"])
    mr = parse_memreport(SELFTEST_MEMREPORT) or {}
    check("memreport physical (thousands comma)", mr.get("process_physical_mb"), 12345.7)
    check("memreport peak (GB)", mr.get("process_physical_peak_mb"), 14592.0)
    check("memreport textures", mr.get("textures_in_mem_mb"), 608.9)
    check("memreport rtpool", mr.get("render_target_pool_mb"), 192.0)
    check("memreport missing", mr.get("missing"), ["rhi.DumpResourceMemory", "rhi.DumpMemory"])
    check("empty memreport", parse_memreport(""), None)
    # only a memreport (an RHI without resource tracking): the pools come from the render-target pool
    r = {"level": 0, "memreport": mr, "memreport_file": "L0.memreport.gz"}
    check("table pools", pool_cells(r), ("rtpool", ["64", "128", "0", "n/a rtpool"]))
    check("table pools, nothing", pool_cells({"level": 0}), ("", ["no rhires/rtpool"] * 4))
    check("table missing", missing_of(r), ["rhi.DumpResourceMemory", "rhi.DumpMemory", "samples", "bench"])
    sh = os.path.join(os.path.dirname(os.path.abspath(__file__)), "bench_mem.sh")
    for name, text, want in SELFTEST_FOOTPRINT:
        try:
            p = subprocess.Popen(["sh", sh, "--parse-footprint"], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
            got = p.communicate(text.encode())[0].decode().strip()
        except OSError as e:
            got = "error: %s" % e
        check("bench_mem.sh footprint parse, %s" % name, got, want)
    print("selftest: %s (fixtures are reconstructed, not captured)" % (
        "all ok" if not fails else "%d failed" % len(fails)))
    return 1 if fails else 0


if __name__ == "__main__":
    a = sys.argv[1:]
    if a == ["--selftest"]:
        sys.exit(selftest())
    if len(a) == 3 and a[0] == "--build":
        sys.exit(build(a[1], a[2]))
    if not a or a[0].startswith("-"):
        print(__doc__)
        sys.exit(2)
    table(a)
