#!/usr/bin/env python3
"""Fades that can never show (a check: exits 1 on a finding not in the allow-list).

Slate's render opacity (SetRenderOpacity, and every fade built on it: UI/SLyudFade.h, a widget's own fade timer) reaches
what a widget draws only through the FWidgetStyle that Paint hands to OnPaint: a standard widget (STextBlock, SImage,
SBorder) multiplies its colours by InWidgetStyle.GetColorAndOpacityTint(); a custom OnPaint that makes its boxes, lines
and text with its own colours, never reading the style, stays fully drawn while its opacity runs to 0 (round 11: the book
reader's page fade did nothing). This check finds:

  painter   a class whose OnPaint never reads its FWidgetStyle parameter (unnamed, or only passed on to the base OnPaint
            for the children) nor GetRenderOpacity(): what it draws itself ignores every fade;
  self      such a painter that calls SetRenderOpacity on itself (its own fade does nothing);
  pointer   SetRenderOpacity / SetColorAndOpacity on a TSharedPtr/TSharedRef of such a painter;
  inside    such a painter made (SNew / SAssignNew) inside an SLyudFade's slot, or in the source of a class that fades
            itself: the fade around it does not reach it;
  zero      a FadeIn / FadeOut / AdjustVolume / SetRenderOpacity-style fade called with a literal 0 duration where a
            duration is the first argument (an audio component's FadeIn(0, ..), FadeOut(0, ..): a fade that never runs);
  param     a material parameter (Set*ParameterValue("Name")) that no material builder (*.py, *.json, *.usf under the repo,
            outside Source/) names: a fade, a glow or an opacity on a material without that parameter does nothing.

A painter that nothing fades is listed with -v only (it is right as long as nothing fades it). Allow-list:
tools/check_dead_fades_allow.json, {"<kind> <Class>" or "<kind> <file>:<Class>": "reason"}; a stale line fails.

Usage: python3 tools/check_dead_fades.py [-v]
"""
import json
import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SRC = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source")
ALLOW = os.path.join(ROOT, "tools", "check_dead_fades_allow.json")
sys.path.insert(0, os.path.join(ROOT, "tools"))
from check_unconnected_sounds import strip_comments, block_end, call_args  # noqa: E402

PAINT = re.compile(r"int32\s+(?:(\w+)::)?OnPaint\s*\(([^)]*)\)\s*const\s*(?:override\s*)?(?:final\s*)?\{")
CLASS = re.compile(r"\b(?:class|struct)\s+(?:\w+_API\s+)?(\w+)\s*(?:final\s*)?:\s*public\s+(S\w+)")


def git_files(*pats):
    out = subprocess.run(["git", "ls-files", "--"] + list(pats), cwd=ROOT, capture_output=True, text=True).stdout
    return [l for l in out.splitlines() if l]


def class_at(code, pos):
    """The class whose body holds pos (an inline OnPaint in a class body), or None."""
    best = None
    for m in CLASS.finditer(code, 0, pos):
        b = code.find("{", m.end())
        if b < 0 or b > pos:
            continue
        if block_end(code, b) > pos:
            best = m.group(1)
    return best


def main():
    verbose = "-v" in sys.argv
    srcs = {}
    for f in git_files("unreal/Lyudmilovsk/Source/*.cpp", "unreal/Lyudmilovsk/Source/*.h"):
        try:
            srcs[f.split("/Source/", 1)[-1]] = strip_comments(open(os.path.join(ROOT, f), encoding="utf-8", errors="replace").read())
        except OSError:
            pass
    # 1. the painters: OnPaint bodies, and whether they read the style
    painters = {}      # class -> (file:line, reads style)
    for rel, code in srcs.items():
        for m in PAINT.finditer(code):
            cls = m.group(1) or class_at(code, m.start())
            if not cls:
                continue
            params = [p.strip() for p in m.group(2).split(",")]
            style = ""
            for p in params:
                pm = re.match(r"const\s+FWidgetStyle\s*&\s*(\w+)?", p)
                if pm:
                    style = pm.group(1) or ""
            b = m.end() - 1
            body = code[b:block_end(code, b)]
            # the style passed on to the base OnPaint (the children) does not fade what this one draws itself
            own = re.sub(r"\b\w+::OnPaint\s*\([^;]*;", "", body)
            reads = bool(style and re.search(r"\b%s\b" % style, own)) or "GetRenderOpacity" in own \
                or "GetInheritedColorAndOpacity" in own
            line = code.count("\n", 0, m.start()) + 1
            painters[cls] = ("%s:%d" % (rel, line), reads)
    deaf = {c for c, (w, r) in painters.items() if not r}

    findings = {}

    def add(kind, cls, where):
        findings.setdefault("%s %s" % (kind, cls), []).append(where)

    # 2. who fades: SetRenderOpacity on itself (inside a method of the class), or on a pointer to a painter
    self_fading = set()
    for rel, code in srcs.items():
        for m in re.finditer(r"(?:(\w+)\s*(?:->|\.)\s*)?\b(SetRenderOpacity|SetColorAndOpacity)\s*\(", code):
            where = "%s:%d" % (rel, code.count("\n", 0, m.start()) + 1)
            obj = m.group(1)
            if obj:
                dm = re.search(r"TShared(?:Ptr|Ref)<\s*(\w+)\s*>\s+%s\b" % re.escape(obj), code) or \
                    re.search(r"TWeakPtr<\s*(\w+)\s*>\s+%s\b" % re.escape(obj), code)
                if dm and dm.group(1) in deaf:
                    add("pointer", dm.group(1), where)
                continue
            # a method's own call: the class of the method (Class::Method) or of the inline body
            head = code[:m.start()]
            dm = None
            for dm in re.finditer(r"\b(\w+)::\w+\s*\([^;{]*\)\s*(?:const\s*)?\{", head):
                pass
            cls = None
            if dm and block_end(code, head.find("{", dm.start())) > m.start():
                cls = dm.group(1)
            cls = cls or class_at(code, m.start())
            if cls:
                self_fading.add((cls, rel))
                if cls in deaf:
                    add("self", cls, where)
    # 3. painters made inside a fade: an SLyudFade's slot, or in the source of a class that fades itself
    fading_files = {rel for cls, rel in self_fading}
    for rel, code in srcs.items():
        spans = []
        for m in re.finditer(r"S(?:New|AssignNew)\s*\(\s*(?:\w+\s*,\s*)?SLyudFade\s*\)", code):
            s = code.find("[", m.end())
            if s < 0:
                continue
            depth, i = 0, s
            while i < len(code):
                depth += code[i] == "["
                depth -= code[i] == "]"
                if depth == 0:
                    break
                i += 1
            spans.append((s, i, "%s:%d" % (rel, code.count("\n", 0, m.start()) + 1)))
        if rel in fading_files:
            spans.append((0, len(code), "%s (fades itself)" % rel))
        for m in re.finditer(r"S(?:New|AssignNew)\s*\(\s*(?:[\w.\->]+\s*,\s*)?(\w+)\s*\)", code):
            p = m.group(1)
            if p not in deaf:
                continue
            for s, e, by in spans:
                if s <= m.start() < e and not (by.endswith("(fades itself)") and (p, rel) in self_fading):
                    add("inside", p, "%s:%d in the fade at %s" % (rel, code.count("\n", 0, m.start()) + 1, by))
                    break
    # 4. a fade of zero length: an audio component's FadeIn/FadeOut(0..)
    for rel, code in srcs.items():
        for m in re.finditer(r"(?:->|\.)\s*(FadeIn|FadeOut)\s*\(", code):
            args, _ = call_args(code, m.end() - 1)
            if args and re.fullmatch(r"\s*0(?:\.0*)?f?\s*", code[args[0][0]:args[0][1]]):
                add("zero", "%s:%d" % (rel, code.count("\n", 0, m.start()) + 1), "%s(0, ..) never fades" % m.group(1))

    # 5. a material parameter the code sets that no material builder names: SetScalarParameterValue on a material with no
    # such parameter changes nothing (a glow, an opacity, a brightness ramp that never shows). The builders: the editor
    # scripts and tools that make the materials (*.py), the data (*.json), the shaders (*.usf/*.ush)
    used = {}
    for rel, code in srcs.items():
        for m in re.finditer(r"Set(?:Scalar|Vector|Texture)ParameterValue(?:OnMaterials)?\s*\(\s*(?:TEXT\(\s*)?\"(\w+)\"", code):
            used.setdefault(m.group(1), "%s:%d" % (rel, code.count("\n", 0, m.start()) + 1))
    named = set()
    out = subprocess.run(["git", "grep", "-h", "-o", "-E", "[\"'][A-Za-z_][A-Za-z0-9_]*[\"']", "--", "*.py", "*.json", "*.usf", "*.ush",
                          ":!unreal/Lyudmilovsk/Source"], cwd=ROOT, capture_output=True, text=True).stdout
    for tok in out.split():
        named.add(tok.strip("\"'"))
    for name, where in sorted(used.items()):
        if name not in named:
            add("param", name, where + " (no builder names it)")

    allow = {}
    if os.path.exists(ALLOW):
        allow = {k: v for k, v in json.load(open(ALLOW, encoding="utf-8")).items() if not k.startswith("_")}
    if verbose:
        for c in sorted(painters):
            print("painter %-26s %-50s %s" % (c, painters[c][0], "reads the style" if painters[c][1] else "IGNORES the style"))
        print()
    bad = 0
    for k in sorted(findings):
        w = findings[k]
        ok = k in allow
        bad += not ok
        cls = k.split(" ", 1)[1]
        at = (" (OnPaint %s)" % painters[cls][0]) if cls in painters else ""
        print("%s %s%s: %s%s%s" % ("allowed" if ok else "FINDING", k, at, "; ".join(w[:3]), " +%d" % (len(w) - 3) if len(w) > 3 else "",
                                  "  [" + allow[k] + "]" if ok else ""))
    stale = [k for k in allow if k not in findings]
    for k in stale:
        print("stale allow-list line (finds nothing now, drop it): %s" % k)
    print("check_dead_fades: %d painters (%d ignore the widget style), %d self-fading classes; problems: %d findings, %d allowed, %d stale" % (
        len(painters), len(deaf), len(self_fading), bad, len(findings) - bad, len(stale)))
    return 1 if bad or stale else 0


if __name__ == "__main__":
    sys.exit(main())
