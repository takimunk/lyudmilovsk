#!/usr/bin/env python3
"""The report of unreal/scripts/weekend_fair_verify.sh: reads the two runs' logs (weekend_fair_verify.py's "WFV" lines and
the console dumps between them) and the bench's csvprofile files, writes <out>/report.md next to the jpgs.

  python3 unreal/scripts/weekend_fair_report.py --out Saved/WeekendFair [--shots-log L] [--bench-log L] [--csv-dir D]
      [--preflight F] [--commit C]

Checks (PASS/FAIL in the report): the fair out and open at noon, the evening's glow up at sunset and at 21:30, nothing out
on Wednesday, the hero on a ride (FUNFAIR "hero ride" >= 0) at the aboard shot, every planned picture written, no log
problems of the fair's systems. Exit 1 when one fails.
"""
import argparse
import csv
import glob
import os
import re
import sys

PROBLEM = re.compile(r"ensure|error|warning|assert", re.I)
SYSTEMS = re.compile(r"Funfair|FairRides|wfair|FairGoods|FairToys|PeopleLife")
NOT_PROBLEM = re.compile(r"LogPython: Warning: WFV|Cmd: |DEV tp \S+ ok|lyud\.City\.Weekday: |WFV dump")
STAMP = re.compile(r"^\[[^\]]*\]\[[^\]]*\]")
CSV_COLS = ["FrameTime", "GameThreadTime", "RenderThreadTime", "RHIThreadTime", "GPUTime", "PhysicalUsedMB",
            "MemoryFreeMB"]


def lines_of(path):
    if not path or not os.path.exists(path):
        return []
    with open(path, encoding="utf-8", errors="replace") as f:
        return [STAMP.sub("", ln.rstrip("\n")) for ln in f]


def body(ln):
    """The message of a log line without its category and verbosity."""
    m = re.match(r"^\w+: (?:Display: |Warning: |Error: )?(.*)$", ln)
    return m.group(1) if m else ln


def funfair_blocks(lines):
    """(line index, [FUNFAIR line + its ride lines]) for every lyud.Funfair.Info in the log."""
    out = []
    for i, ln in enumerate(lines):
        if "FUNFAIR out" in ln:
            blk = [body(ln)]
            j = i + 1
            while j < len(lines) and lines[j].startswith("  "):
                blk.append(lines[j].strip())
                j += 1
            out.append((i, blk))
    return out


def fair_state(blk):
    m = re.search(r"FUNFAIR out (\d) open (\d) eve (\d) near (\d).*glow ([0-9.]+).*hero ride (-?\d+)", blk[0]) if blk else None
    if not m:
        return None
    return {"out": int(m.group(1)), "open": int(m.group(2)), "eve": int(m.group(3)), "near": int(m.group(4)),
            "glow": float(m.group(5)), "hero": int(m.group(6))}


def dumps(lines):
    """{what: [lines]} between "WFV dump begin <what>" and "WFV dump end <what>"."""
    out, cur = {}, None
    for ln in lines:
        if "WFV dump begin " in ln:
            cur = ln.split("WFV dump begin ", 1)[1].strip()
            out[cur] = []
        elif "WFV dump end " in ln:
            cur = None
        elif cur is not None and "Cmd: " not in ln:
            out[cur].append(body(ln) if not ln.startswith(" ") else ln)
    return out


def problems(lines):
    """Ensures, errors and warnings that name the fair's systems, outside the dumps (lyud.People.Report logs as a
    warning)."""
    out, inside = [], False
    for ln in lines:
        if "WFV dump begin " in ln:
            inside = True
        elif "WFV dump end " in ln:
            inside = False
        elif not inside and PROBLEM.search(ln) and SYSTEMS.search(ln) and not NOT_PROBLEM.search(ln):
            out.append(ln)
    return out


def csv_means(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        rows = list(csv.reader(f))
    if not rows:
        return {}
    head = rows[0]
    data = []
    for r in rows[1:]:
        if not r or r[0].startswith("[") or len(r) < len(head) // 2:
            break
        data.append(r)
    out = {}
    for c in CSV_COLS:
        if c not in head:
            continue
        k = head.index(c)
        v = []
        for r in data:
            try:
                v.append(float(r[k]))
            except (ValueError, IndexError):
                pass
        if v:
            v.sort()
            out[c] = (sum(v) / len(v), v[min(len(v) - 1, int(0.95 * len(v)))])
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--shots-log")
    ap.add_argument("--bench-log")
    ap.add_argument("--csv-dir")
    ap.add_argument("--preflight")
    ap.add_argument("--commit", default="")
    a = ap.parse_args()

    S = lines_of(a.shots_log)
    B = lines_of(a.bench_log)
    md = ["# Weekend fair: check on the Mac", "",
          "Commit %s. Made by `unreal/scripts/weekend_fair_verify.sh`; logs: `%s`, `%s`." % (
              a.commit, a.shots_log or "-", a.bench_log or "-"), ""]
    checks = []

    def check(ok, what):
        checks.append(("PASS" if ok else "FAIL", what))

    for label, path, L in (("shots", a.shots_log, S), ("bench", a.bench_log, B)):
        if path:
            check(bool(L), "the %s run wrote its log (%s)" % (label, path))
            if L:
                check(any("WFV done" in ln for ln in L), "the %s run got to its end (WFV done)" % label)

    if a.preflight and os.path.exists(a.preflight):
        with open(a.preflight, encoding="utf-8") as f:
            pre = [ln.rstrip() for ln in f if ln.strip()]
        md += ["## Imports this branch needs", ""] + ["- " + ln for ln in pre] + [""]

    # --- the shots ------------------------------------------------------------------------------------------------------
    blocks = funfair_blocks(S)
    shots = []
    for i, ln in enumerate(S):
        m = re.search(r"WFV shot (\S+) at (.*?), (\S+), pawn .*?: (.*)$", ln)
        if m:
            before = [b for j, b in blocks if j < i]
            shots.append((m.group(1), m.group(2), m.group(3), m.group(4), before[-1] if before else []))
    if S:
        md += ["## Pictures", ""]
        if not shots:
            md += ["No shot was taken: see the log (did the level open? `WFV step ... raised` lines?)", ""]
        for name, when, date, what, blk in shots:
            jpg = name + ".jpg" if os.path.exists(os.path.join(a.out, name + ".jpg")) else name + ".png"
            have = os.path.exists(os.path.join(a.out, jpg))
            check(have, "picture %s written" % name)
            fs = fair_state(blk)
            state = "no FUNFAIR line"
            if fs:
                state = "out %d open %d eve %d glow %.2f hero ride %d" % (
                    fs["out"], fs["open"], fs["eve"], fs["glow"], fs["hero"])
            md += ["### %s" % name, "", "%s, %s %s. Fair: %s." % (what, when, date, state), ""]
            md += ["![%s](%s)" % (name, jpg) if have else "(no picture)", ""]
            if fs:
                if name.startswith("day_") or name in ("tents", "tent_apples", "cash", "chain_running", "boats", "cans",
                                                       "luck", "organ", "hoopla", "table"):
                    check(fs["out"] == 1 and fs["open"] == 1, "%s: the fair out and open (%s)" % (name, state))
                if name.startswith(("evening_", "night_")):
                    check(fs["eve"] == 1 and fs["glow"] > 0.8, "%s: evening on, the bulbs up (%s)" % (name, state))
                if name.startswith("wed_"):
                    check(fs["out"] == 0, "%s: no fair on Wednesday (%s)" % (name, state))
                if name.startswith("chain_aboard"):
                    check(fs["hero"] >= 0, "%s: the hero on a ride (%s)" % (name, state))
            for r in blk[1:]:
                if name.startswith(("chain", "boats")) and r.startswith(name.split("_")[0]):
                    md += ["    " + r, ""]
        if not any(n.startswith("chain_aboard") for n, *_ in shots):
            check(False, "the hero aboard the chain swing: no shot")
        m = [ln for ln in S if "WFV sunset" in ln]
        if m:
            md += ["Sunset used: %s (the game's own: the STREET line below)." % m[-1].split("WFV sunset", 1)[1].strip(), ""]
        md += ["## Dumps", ""]
        for what, dl in dumps(S).items():
            keep = dl
            if what == "saturday noon":
                # lyud.People.Report is the whole town: keep the fair's people
                keep = [x for x in dl if not x.startswith("People:")] + \
                       [x for x in dl if x.startswith("People:") and re.search(r"wfair|fair_ride", x)][:80]
            md += ["### %s" % what, "", "```"] + keep[:200] + ["```", ""]
        raised = [ln for ln in S if "WFV step" in ln and "raised" in ln]
        for r in raised:
            check(False, "script step: " + body(r))

    # --- log problems -----------------------------------------------------------------------------------------------------
    md += ["## Log problems (ensure / error / warning of Funfair, FairRides, wfair, FairGoods, FairToys, PeopleLife)", ""]
    for label, L in (("shots", S), ("bench", B)):
        if not L:
            continue
        p = problems(L)
        check(not p, "%s run: %d log problems of the fair's systems" % (label, len(p)))
        uniq = []
        for x in p:
            if x not in uniq:
                uniq.append(x)
        md += ["%s run: %d lines (%d distinct)" % (label, len(p), len(uniq)), ""]
        if uniq:
            md += ["```"] + uniq[:80] + ["```", ""]
        ens = [ln for ln in L if "Ensure condition failed" in ln]
        if ens:
            md += ["All ensures of the %s run (any system): %d" % (label, len(ens)), "", "```"] + ens[:20] + ["```", ""]

    # --- the bench ------------------------------------------------------------------------------------------------------
    if B:
        md += ["## Bench (alone on the machine, one process)", "",
               "The look-out overview at noon: Saturday with the fair open (the chain swing turning through the measurement) "
               "vs Wednesday, same spot. Frame times from the Slate tick; thread and GPU times from csvprofile "
               "(`stat unit`'s numbers); memory after each measurement.", ""]
        cv = [body(ln).replace("WFV cvar ", "") for ln in B if "WFV cvar " in ln]
        if cv:
            md += ["Settings: " + "; ".join(cv), ""]
        rows = []
        for ln in B:
            m = re.search(r"WFVBENCH (\S+) round (\d+): (\d+) frames, mean ([0-9.]+) ms, median ([0-9.]+) ms, p95 ([0-9.]+) ms, "
                          r"p99 ([0-9.]+) ms, worst ([0-9.]+) ms, rss (-?[0-9.]+) MB, footprint (-?[0-9.]+) MB", ln)
            if m:
                rows.append(m.groups())
        csvs = sorted(glob.glob(os.path.join(a.csv_dir, "*.csv"))) if a.csv_dir else []
        md += ["| variant | round | frames | mean ms | median | p95 | p99 | game ms | render ms | RHI ms | GPU ms | RSS MB "
               "| footprint MB |", "|---|---|---|---|---|---|---|---|---|---|---|---|---|"]
        agg = {}
        for k, r in enumerate(rows):
            c = csv_means(csvs[k]) if k < len(csvs) else {}

            def col(name, c=c):
                return "%.2f" % c[name][0] if name in c else "-"
            md.append("| %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |" % (
                r[0], r[1], r[2], r[3], r[4], r[5], r[6], col("GameThreadTime"), col("RenderThreadTime"), col("RHIThreadTime"),
                col("GPUTime"), r[8], r[9]))
            g = agg.setdefault(r[0], {"mean": [], "p95": [], "rss": [], "fp": [], "gpu": []})
            g["mean"].append(float(r[3]))
            g["p95"].append(float(r[5]))
            g["rss"].append(float(r[8]))
            g["fp"].append(float(r[9]))
            if "GPUTime" in c:
                g["gpu"].append(c["GPUTime"][0])
        md.append("")
        if not rows:
            md += ["No WFVBENCH line: the bench did not finish (see the log).", ""]
            check(False, "the bench finished")
        if "saturday_fair" in agg and "wednesday" in agg:
            def av(x):
                return sum(x) / len(x) if x else float("nan")
            s, w = agg["saturday_fair"], agg["wednesday"]
            md += ["**The fair costs** %+.2f ms mean frame (%.2f vs %.2f), %+.2f ms p95, %+.0f MB RSS, %+.0f MB footprint%s "
                   "(Saturday minus Wednesday, averaged over the rounds; on Wednesday the fair's actor still exists, hidden, so "
                   "memory mostly shows the people and the open stalls)." % (
                       av(s["mean"]) - av(w["mean"]), av(s["mean"]), av(w["mean"]), av(s["p95"]) - av(w["p95"]),
                       av(s["rss"]) - av(w["rss"]), av(s["fp"]) - av(w["fp"]),
                       ", %+.2f ms GPU" % (av(s["gpu"]) - av(w["gpu"])) if s["gpu"] and w["gpu"] else ""), ""]
        if csvs:
            md += ["csvprofile files: " + ", ".join(os.path.basename(x) for x in csvs), ""]

    # --- summary --------------------------------------------------------------------------------------------------------
    fails = [c for c in checks if c[0] == "FAIL"]
    head = ["## Checks: %d passed, %d failed" % (len(checks) - len(fails), len(fails)), ""] + \
           ["- %s %s" % c for c in fails + [c for c in checks if c[0] == "PASS"]] + [""]
    md = md[:4] + head + md[4:]
    os.makedirs(a.out, exist_ok=True)
    with open(os.path.join(a.out, "report.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(md) + "\n")
    print("weekend_fair_report: %d checks, %d failed -> %s" % (len(checks), len(fails), os.path.join(a.out, "report.md")))
    for c in fails:
        print("  FAIL " + c[1])
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
