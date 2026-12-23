#!/usr/bin/env python3
"""One HTML page for an interact run (docs/interact_run.md): per item its name, PR, what must happen, PASS / FAIL / SKIP /
NOT RUN, the reason and its screenshot. Reads the run's log (the "InteractRun: <item> PASS|FAIL|SKIP <reason>" lines and
the per-check detail lines) and the item list; writes <out>/index.html next to the pictures (<out>/<item>.png).

  tools/interact_run_report.py <run.log> <list.json> <out dir> [--only a,b]

Exit 1 when any item FAILed, or an item of the list (or of --only) has no line (the run stopped before it), or the log has
no "InteractRun: done" line; 0 otherwise. The log may be a UE log (prefixes are skipped) or the run's results.txt.
"""
import argparse
import html
import json
import os
import re
import sys

ITEM = re.compile(r"InteractRun: (\S+) (PASS|FAIL|SKIP|LOOK) ?(.*)$")
DETAIL = re.compile(r"InteractRun:\s+(\S+) check (\d+) (ok|FAILED) (.*)$")
DONE = re.compile(r"InteractRun: done (.*)$")
COLOURS = {"PASS": "#1f7a3a", "FAIL": "#b3261e", "SKIP": "#8a6d00", "LOOK": "#1a5fb4", "NOT RUN": "#5f6368"}


def read_log(path):
    results, details, done = {}, {}, None
    if not os.path.exists(path):
        return results, details, done
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.rstrip("\n")
            m = DETAIL.search(line)
            if m:
                details.setdefault(m.group(1), []).append((int(m.group(2)), m.group(3), m.group(4)))
                continue
            m = ITEM.search(line)
            if m and not line.split("InteractRun: ", 1)[1].startswith(("item ", "start ", "py ")):
                results[m.group(1)] = (m.group(2), m.group(3))
                continue
            m = DONE.search(line)
            if m:
                done = m.group(1)
    return results, details, done


def page(run, about, items, results, details, done, out):
    counts = {}
    rows = []
    by_pr = {}
    for it in items:
        by_pr.setdefault(it.get("pr", 0), []).append(it)
    for pr in sorted(by_pr):
        rows.append('<h2>PR #%s</h2>' % html.escape(str(pr)))
        for it in by_pr[pr]:
            iid = it["id"]
            status, reason = results.get(iid, ("NOT RUN", "the run never reached it"))
            counts[status] = counts.get(status, 0) + 1
            pic = iid + ".png"
            img = ('<a href="%s"><img src="%s" loading="lazy"></a>' % (html.escape(pic), html.escape(pic))
                   if os.path.exists(os.path.join(out, pic)) else '<div class="nopic">no picture</div>')
            det = "".join('<li class="%s">%s</li>' % ("ok" if ok == "ok" else "bad", html.escape(text))
                          for _, ok, text in sorted(details.get(iid, [])))
            rows.append(
                '<div class="item"><div class="pic">%s</div><div class="txt">'
                '<div class="head"><span class="badge" style="background:%s">%s</span> <b>%s</b></div>'
                '<div class="title">%s</div><div class="reason">%s</div><ul>%s</ul></div></div>'
                % (img, COLOURS.get(status, "#555"), status, html.escape(iid), html.escape(it.get("title", "")),
                   html.escape(reason), det))
    summary = ", ".join("%d %s" % (n, s.lower()) for s, n in sorted(counts.items()))
    finished = ("finished: " + html.escape(done)) if done else "<b>the run did not finish</b> (no 'InteractRun: done' line)"
    doc = """<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>Interact run %(run)s</title>
<style>
body{font:14px/1.45 -apple-system,Helvetica,Arial,sans-serif;margin:24px;color:#202124;background:#fafafa}
h1{font-size:22px;margin:0 0 4px} h2{font-size:17px;margin:28px 0 8px;border-bottom:1px solid #ddd;padding-bottom:4px}
.sub{color:#5f6368;margin-bottom:12px}
.item{display:flex;gap:16px;background:#fff;border:1px solid #e0e0e0;border-radius:6px;padding:10px;margin:8px 0}
.pic img{width:480px;border-radius:4px;display:block} .nopic{width:480px;height:120px;display:flex;align-items:center;
justify-content:center;background:#eee;color:#888;border-radius:4px}
.badge{color:#fff;border-radius:3px;padding:1px 7px;font-size:12px;font-weight:600}
.title{margin:4px 0} .reason{color:#3c4043;font-family:Menlo,monospace;font-size:12px;white-space:pre-wrap}
ul{margin:6px 0 0 18px;padding:0;font-family:Menlo,monospace;font-size:12px} li.ok{color:#1f7a3a} li.bad{color:#b3261e}
</style></head><body>
<h1>Interact run %(run)s</h1>
<div class="sub">%(about)s</div>
<div class="sub">%(summary)s &middot; %(finished)s</div>
%(rows)s
</body></html>
""" % {"run": html.escape(run), "about": html.escape(about), "summary": summary, "finished": finished, "rows": "\n".join(rows)}
    with open(os.path.join(out, "index.html"), "w", encoding="utf-8") as f:
        f.write(doc)
    return counts


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("log")
    ap.add_argument("list")
    ap.add_argument("out")
    ap.add_argument("--only", default="")
    a = ap.parse_args()
    with open(a.list, encoding="utf-8") as f:
        data = json.load(f)
    items = data.get("items", [])
    only = [s for s in a.only.split(",") if s and s != "all"]
    if only:
        items = [it for it in items if it.get("id") in only]
    results, details, done = read_log(a.log)
    if not results:
        # the run's own file (written per item as it goes) when the log was not kept
        results2, details2, done2 = read_log(os.path.join(a.out, "results.txt"))
        results, done = results2, done or done2
        details = details or details2
    os.makedirs(a.out, exist_ok=True)
    run = data.get("run") or os.path.splitext(os.path.basename(a.list))[0]
    counts = page(run, data.get("about", ""), items, results, details, done, a.out)
    print("interact_run_report: %s -> %s (%s)" % (run, os.path.join(a.out, "index.html"),
                                                  ", ".join("%d %s" % (n, s) for s, n in sorted(counts.items()))))
    bad = counts.get("FAIL", 0) + counts.get("NOT RUN", 0) + (0 if done else 1)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
