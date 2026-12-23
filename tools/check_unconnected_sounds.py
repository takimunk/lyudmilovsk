#!/usr/bin/env python3
"""Sounds the C++ names that can never play (a check: exits 1 on a finding not in the allow-list).

tools/city/silent_sounds_audit.py is the report of every sound id and how it plays; its C++ scan reads the first literal of
a PlayEffect / AttachLoop / PlayAt call and `Sound = "x"` lines. This check reads every C++ source and plain-C++ model
header under Source/ (comments stripped) and follows a sound id from wherever it is written to where it is played:

  - every literal in a sound call's sound argument (both sides of a ternary, FName(TEXT("x")), a const char* model header);
  - a file's own wrappers: any function with a FName/TCHAR*/char*/FString parameter named *Pool*/*Sound*/*Shot*/*Loop*
    (at any position) whose body hands it on to a sound call or another wrapper; the literal at that position of each call;
  - a name the sound argument reads (TopiHeartPool, LoopNames[I], LyudSail::Sound::EventPool(Bit), CreakPool): the
    literals of its definition (`X = ...;`, `X(TEXT(..))`, `X[] = {...};`) or of the function's body;
  - /Game/Audio path templates in a loader function (S_%s.S_%s) filled with the literal of each call;
  - every literal /Game/Audio/... asset path.

Each id must be a sound the soundscape plays: a pool of LyudSoundscape.cpp's table with an imported asset (or its wav in
audio/sfx waiting for unreal/scripts/import_audio.py), a line of the C++ stand-in table (Content/City/sound_alias.json)
whose stand-in plays, or a lazy pool (LoadPool) with its asset; each path an asset in git (LFS pointers count: the name is
enough) or a C++ table stand-in where it loads through LoadOrStandIn. And of the right kind: a loop (its sidecar
audio/sfx/<group>/<id>_01.json or audio/sounds.json says "loop") never goes through PlayEffect, a one-shot never through
AttachLoop.

The town's data is read too, as the game reads it: Content/City/interiors.json (acts' sounds and games' hit/miss/end and
tones' shots are one-shots, tones' loops are loops; sound_alias already applied by tools/city/interiors.py) and the other
data JSON silent_sounds_audit.scan_json reads (silent-data: a data id that plays nothing).

Allow-list: tools/check_unconnected_sounds_allow.json, {"<kind> <id or path>": "reason"} (kinds: silent, silent-data,
loop-as-shot, shot-as-loop, path). An allowed line that no longer finds anything is reported (drop it).

Usage: python3 tools/check_unconnected_sounds.py [-v]     (-v lists every id found and where)
"""
import collections
import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
sys.path.insert(0, os.path.join(ROOT, "tools", "city"))
import silent_sounds_audit as A  # noqa: E402

SRC = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source")
ALLOW = os.path.join(ROOT, "tools", "check_unconnected_sounds_allow.json")

SINKS = {"PlayEffect": ("shot", 0), "AttachLoop": ("loop", 0), "PlayAt": ("shot", 0), "LoadPool": ("lazy", 1)}
SOUNDY = r"(?:Pool|Sound|Shot|Loop|Creak|Snd)"
LIT = re.compile(r'(?:TEXT\(\s*)?"((?:[^"\\]|\\.)*)"')
ID = re.compile(r"^[a-z][a-z0-9_]*$")
PATH = re.compile(r'"(/Game/Audio/[^"]+)"')
ASSIGN = re.compile(r"\b((?:\w+\.)?\w*%s\w*)\s*(?:=(?!=)|\((?=\s*TEXT\())" % SOUNDY)
TABLE = re.compile(r'\{\s*TEXT\("\w+"\)\s*,\s*TEXT\("\w+"\)\s*\}')
TEMPLATE = re.compile(r'"(/Game/Audio/[^"]*%s[^"]*)"')


def strip_comments(text):
    """The source with // and /* */ comments blanked (newlines kept, so line numbers stay), string literals kept."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if c == '"' or c == "'":
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        elif text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            i = j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join("\n" if ch == "\n" else " " for ch in text[i:j]))
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def call_args(text, open_paren):
    """The top-level arguments of the call whose '(' is at open_paren: [(start, end)], and the index after ')'."""
    depth, i, start, args = 0, open_paren, open_paren + 1, []
    n = len(text)
    while i < n:
        c = text[i]
        if c == '"':
            i += 1
            while i < n and text[i] != '"':
                i += 2 if text[i] == "\\" else 1
        elif c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
            if depth == 0:
                args.append((start, i))
                return args, i + 1
        elif c == "," and depth == 1:
            args.append((start, i))
            start = i + 1
        elif c == ";" and depth <= 1:
            break
        i += 1
    return args, i


def block_end(text, brace):
    depth, i = 0, brace
    while i < len(text):
        c = text[i]
        if c == '"':
            i += 1
            while i < len(text) and text[i] != '"':
                i += 2 if text[i] == "\\" else 1
        elif c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    return len(text)


def literals(expr):
    """Sound-id literals of an expression: not the side of a comparison (Kind == TEXT("booth") ? ..)."""
    out = []
    for m in LIT.finditer(expr):
        before = expr[:m.start()].rstrip()
        after = expr[m.end():].lstrip()
        if after.startswith(")") and m.group(0).startswith("TEXT"):
            after = after[1:].lstrip()
        if before.endswith(("==", "!=")) or after.startswith(("==", "!=")):
            continue
        if ID.match(m.group(1)):
            # "food_bite_" + Texture: a family of pools, at least one of which must play
            out.append(m.group(1) + ("*" if after.startswith("+") and m.group(1).endswith("_") else ""))
    return out


def top_level(expr):
    """The expression less what is inside a call's or a subscript's brackets (X["hit"], Loop(TEXT("motor_01"), ..)), the
    TEXT()/FName() around a literal kept."""
    out, depth = [], 0
    for tok in re.split(r'("(?:[^"\\]|\\.)*")', expr):
        if tok.startswith('"'):
            if depth == 0:
                out.append(tok)
            continue
        tok = re.sub(r"\b(?:TEXT|FName)\s*\(", " ", tok)
        for ch in tok:
            if ch in "([{":
                depth += 1
            elif ch in ")]}":
                depth = max(0, depth - 1) if depth else 0
            elif depth == 0:
                out.append(ch)
    return "".join(out)


def names(expr):
    """Identifiers the expression reads (the last of a.b / a::b / a->b), less the macros and casts."""
    skip = {"TEXT", "FName", "FString", "true", "false", "nullptr", "const", "TCHAR", "static_cast", "Str", "LyudStr",
            "IsNone", "IsValid", "Get", "Num", "Clamp", "FMath", "Min", "Max", "ToString"}
    stripped = LIT.sub(" ", expr)
    return [w for w in re.findall(r"[A-Za-z_]\w*", stripped) if w not in skip and not w.startswith("b")]


class Source:
    def __init__(self, rel, text):
        self.rel = rel
        self.text = text
        self.code = strip_comments(text)
        self.funcs = None
        self.lines = [0]
        for m in re.finditer("\n", self.code):
            self.lines.append(m.end())

    def line_of(self, pos):
        lo, hi = 0, len(self.lines) - 1
        while lo < hi:
            mid = (lo + hi + 1) // 2
            if self.lines[mid] <= pos:
                lo = mid
            else:
                hi = mid - 1
        return lo + 1

    def where(self, pos):
        return "%s:%d" % (self.rel, self.line_of(pos))


FUNC = re.compile(r"(?:\b(\w+)::)?\b(\w+)\s*\(([^()]*(?:\([^()]*\)[^()]*)*)\)\s*(?:const\s*)?(?:->\s*[\w:*&<> ]+)?\s*\{")
PARAM_T = re.compile(r"(?:FName|TCHAR\s*\*|char\s*\*|FString)\s*&?\s*(\w+)\s*(?:=.*)?$")


def find_wrappers(srcs):
    """[(name, kind, arg index, defining source, class)] for every function with a sound-named string parameter that its
    body hands to a sound call or another wrapper (at any position)."""
    wrappers = [(n, k, i, None, "") for n, (k, i) in SINKS.items()]
    known = set()
    changed = True
    while changed:
        changed = False
        for s in srcs:
            usable = [w for w in wrappers if applies(w, s)]
            pat = re.compile(r"\b(%s)\s*\(" % "|".join(sorted({w[0] for w in usable})))
            by_name = {w[0]: w for w in usable}
            for m in FUNC.finditer(s.code):
                fname, cls = m.group(2), m.group(1) or ""
                if (s.rel, cls, fname) in known or fname in ("if", "for", "while", "switch", "return", "catch"):
                    continue
                params = [p.strip() for p in m.group(3).split(",")]
                if not any(PARAM_T.search(p) and re.search(SOUNDY, PARAM_T.search(p).group(1)) for p in params):
                    continue
                body = s.code[m.end() - 1:block_end(s.code, m.end() - 1)]
                for idx, p in enumerate(params):
                    pm = PARAM_T.search(p)
                    if not pm or not re.search(SOUNDY, pm.group(1)):
                        continue
                    hit = None
                    for c in pat.finditer(body):
                        args, _ = call_args(body, c.end() - 1)
                        kind, ai = by_name[c.group(1)][1:3]
                        if ai < len(args) and re.search(r"\b%s\b" % pm.group(1), body[args[ai][0]:args[ai][1]]):
                            hit = kind
                            break
                    if hit:
                        known.add((s.rel, cls, fname))
                        wrappers.append((fname, hit, idx, s, cls))
                        changed = True
                        break
    return wrappers


def applies(w, s):
    """A wrapper is called in its own file; a class's method also in a file that names the class; a header's free function
    in every file."""
    home, cls = w[3], w[4]
    if home is None or home is s:
        return True
    if cls:
        return cls in s.code
    return home.rel.endswith(".h")


def definitions(srcs, name, home, qualified, depth=0, scope=None):
    """Literals of the definitions of `name`: X = ...; X(TEXT("..")); X[] = {...}; X{...}; a function X's body; a range-for
    `for (.. X : Y)` resolves Y. The sound call's own file; a qualified name (Ns::X) in every file."""
    if depth > 3:
        return []
    pat = re.compile(r"\b%s\s*(?:\[[^\]]*\]\s*)?(=|\(|\{|:)" % re.escape(name))
    group = srcs if qualified else [home]
    found = []
    for s in group:
        for m in pat.finditer(s.code):
            before = s.code[max(0, m.start() - 80):m.start()]
            kind = m.group(1)
            if kind == ":":
                if s.code[m.end():m.end() + 1] == ":" or not re.search(r"for\s*\([^;()]*$", before):
                    continue
                if scope and s is home and not scope[0] <= m.start() < scope[1]:
                    continue       # another function's loop variable of the same name
                end = s.code.find(")", m.end())
                expr = s.code[m.end():end]
                lits = literals(expr)
                if not lits:
                    for nm in names(expr)[-1:]:
                        lits = [x for x, w, at in definitions(srcs, nm, s, False, depth + 1)]
                found += [(x, s.where(m.start()), m.start()) for x in lits]
                continue
            # a definition, not a use: a type right before it (const TCHAR* X = / FName X( / static const char* const X[])
            if not re.search(r"(?:FName|TCHAR\s*\*|char\s*\*|FString|auto|const)\s*(?:const\s*)?$", before.rstrip() + " "):
                continue
            if kind == "(":
                args, end = call_args(s.code, m.end() - 1)
                tail = s.code[end:end + 40].lstrip()
                if tail.startswith("{") or tail.startswith("const"):     # a function: its body's literals
                    b = s.code.find("{", end)
                    body = s.code[b:block_end(s.code, b)]
                    found += [(x, s.where(m.start()), m.start()) for x in literals(body)]
                else:
                    found += [(x, s.where(m.start()), m.start()) for x in literals(s.code[m.end() - 1:end])]
            else:
                end = s.code.find(";", m.end())
                found += [(x, s.where(m.start()), m.start()) for x in literals(s.code[m.end():end])]
    return found


def functions(s):
    """[(start of the body, end of the body, parameter names)] of a source's function definitions, once."""
    if s.funcs is None:
        s.funcs = []
        for m in FUNC.finditer(s.code):
            if m.group(2) in ("if", "for", "while", "switch", "return", "catch"):
                continue
            b = m.end() - 1
            ps = [PARAM_T.search(p.strip()) or re.search(r"(\w+)\s*(?:=[^,]*)?$", p.strip()) for p in m.group(3).split(",")]
            s.funcs.append((b, block_end(s.code, b), {p.group(1) for p in ps if p}))
    return s.funcs


def enclosing(s, pos):
    best = None
    for b, e, ps in functions(s):
        if b <= pos < e and (best is None or b > best[0]):
            best = (b, e, ps)
    return best


def params_of(s, pos):
    f = enclosing(s, pos)
    return f[2] if f else set()


def scope_of(s, pos):
    f = enclosing(s, pos)
    return (f[0], f[1]) if f else (0, len(s.code))


def resolve(srcs, expr, s, pos):
    """The sound ids an argument expression can hold: its literals; else what the bare or qualified names it reads were
    defined as (not a field: a .Pool or ->Sound comes from data)."""
    lits = literals(expr)
    if lits:
        return [(x, None) for x in lits]
    out = []
    for m in re.finditer(r"((?:\w+::)*)([A-Za-z_]\w*)", LIT.sub(" ", expr)):
        nm = m.group(2)
        bare = LIT.sub(" ", expr)
        pre, post = bare[:m.start()].rstrip(), bare[m.end():].lstrip()
        # an object (B.First.Pool, L->Pool) or a field (a .Pool from data) is not followed; a name, an array, a function is
        if nm in NOT_NAMES or pre.endswith((".", "->")) or post.startswith((".", "->")) or nm.startswith("b") and nm[1:2].isupper():
            continue
        if not m.group(1) and nm in params_of(s, pos):
            continue           # the enclosing function's parameter: its callers are read as a wrapper's
        lo, hi = scope_of(s, pos)
        out += [(x, w) for x, w, at in definitions(srcs, nm, s, bool(m.group(1)), scope=(lo, hi))]
    return out


NOT_NAMES = {"TEXT", "FName", "FString", "true", "false", "nullptr", "const", "TCHAR", "static_cast", "Str", "LyudStr",
             "IsNone", "IsValid", "Get", "Num", "Clamp", "FMath", "Min", "Max", "ToString", "Name"}


def scan(srcs):
    wrappers = find_wrappers(srcs)
    ids = []                       # (id, kind, where, how)
    for s in srcs:
        usable = {}
        for w in wrappers:
            if applies(w, s):
                usable.setdefault(w[0], w)
        call = re.compile(r"\b(%s)\s*\(" % "|".join(sorted(usable)))
        for m in call.finditer(s.code):
            if re.search(r"(?:void|UAudioComponent\s*\*|USoundBase\s*\*|bool)\s+(?:\w+::)?$", s.code[max(0, m.start() - 40):m.start()]):
                continue           # a declaration or definition
            w = usable[m.group(1)]
            kind, ai = w[1], w[2]
            args, _ = call_args(s.code, m.end() - 1)
            if ai >= len(args):
                continue
            expr = s.code[args[ai][0]:args[ai][1]]
            if re.match(r"\s*(?:const\s+)?(?:FName|TCHAR|char|FString)\b\s*[*&]?\s*\w+\s*$", expr):
                continue           # a parameter list
            for x, dw in resolve(srcs, expr, s, m.start()):
                ids.append((x, kind, dw or s.where(m.start()), m.group(1) if not dw else "%s at %s" % (m.group(1), s.where(m.start()))))
        # a sound-named variable or field given a literal (Pool = TEXT("dog_growl"); X.Sound = "radio_pips" in a model
        # header; FName TopiHeartPool(TEXT("topi_heart"))): played somewhere, its kind unknown here
        for m in ASSIGN.finditer(s.code):
            if TABLE.search(s.code[max(0, m.start() - 5):m.end() + 60]):
                continue
            last = m.group(1).split(".")[-1]
            if last.startswith("b") and last[1:2].isupper():
                continue           # a bool
            if s.code[m.end() - 1] == "(" and not re.search(r"\bFName\s+$", s.code[max(0, m.start() - 20):m.start()]):
                continue           # a call (BikeSound(TEXT("brake_01")), Loop(..)), not FName X(TEXT(".."))
            end = s.code.find(";", m.end())
            for x in literals(top_level(s.code[m.end():end if end > 0 else m.end() + 200])):
                ids.append((x, "any", s.where(m.start()), m.group(1)))
    # path templates in a loader (RailSound, BikeSound, ShipSound): one string parameter, the literal of each call fills them
    paths = []
    for s in srcs:
        for m in FUNC.finditer(s.code):
            params = [p.strip() for p in m.group(3).split(",") if p.strip()]
            if len(params) != 1 or not PARAM_T.search(params[0]):
                continue
            b = m.end() - 1
            body = s.code[b:block_end(s.code, b)]
            t = TEMPLATE.search(body)
            if not t or len(body) > 400:
                continue
            fname = m.group(2)
            for c in re.finditer(r"\b%s\s*\(" % fname, s.code):
                if c.start() == m.start(2):
                    continue
                args, _ = call_args(s.code, c.end() - 1)
                if not args:
                    continue
                expr = s.code[args[0][0]:args[0][1]]
                vals = literals(expr)
                if not vals:
                    # a range-for over a brace list feeding it, or a lambda's parameter called with literals
                    for nm in names(expr)[-1:]:
                        fm = re.search(r"for\s*\([^:;]*\b%s\s*:\s*\{([^}]*)\}" % nm, s.code[max(0, c.start() - 400):c.start()])
                        if fm:
                            vals = literals(fm.group(1))
                        lam = re.search(r"auto\s+(\w+)\s*=\s*\[[^\]]*\]\s*\([^)]*\b%s\b" % nm, s.code[max(0, c.start() - 600):c.start()])
                        if lam:
                            for lc in re.finditer(r"\b%s\s*\(" % lam.group(1), s.code[c.start():]):
                                la, _ = call_args(s.code, c.start() + lc.end() - 1)
                                if la:
                                    vals += literals(s.code[c.start() + la[0][0]:c.start() + la[0][1]])
                for v in vals:
                    paths.append((t.group(1).replace("%s", v), s.where(c.start())))
        for m in PATH.finditer(s.code):
            if "%" not in m.group(1):
                paths.append((m.group(1), s.where(m.start())))
    return ids, paths



def main():
    verbose = "-v" in sys.argv
    srcs = []
    for f in A.git_files("unreal/Lyudmilovsk/Source/*.cpp", "unreal/Lyudmilovsk/Source/*.h"):
        try:
            srcs.append(Source(f.split("/Source/", 1)[-1], open(os.path.join(ROOT, f), encoding="utf-8", errors="replace").read()))
        except OSError:
            continue
    reg = A.I.sound_registry()
    assets = A.imported_assets()
    calias = A.cpp_aliases()
    files = {p.replace("unreal/Lyudmilovsk/Content/", "/Game/").rsplit(".", 1)[0] for p in A.git_files("unreal/Lyudmilovsk/Content/Audio/*")}
    ids, paths = scan(srcs)
    # a file that loads its paths through the soundscape's LoadOrStandIn gets the C++ table's stand-in for a missing one
    standin_files = {s.rel for s in srcs if "LoadOrStandIn(" in s.code}
    lazy = {x for x, k, w, h in ids if k == "lazy"}     # the pools a feature loads itself (LoadPool's literals)

    def plays(sid):
        if sid.endswith("*"):
            return any(plays(k) for k in list(reg) + list(calias) if k.startswith(sid[:-1]))
        if A.I.playable(reg, sid):
            return True
        if sid in calias and A.I.playable(reg, calias[sid]):
            return True
        return sid in lazy and sid in assets

    findings = collections.OrderedDict()   # key -> [where]
    seen = collections.defaultdict(list)
    for sid, kind, where, how in ids:
        seen[sid].append("%s %s (%s)" % (kind, where, how))
        if kind == "lazy":
            if sid not in assets:
                findings.setdefault("silent " + sid, []).append(where + " LoadPool: no asset")
            continue
        if not plays(sid):
            st = reg[sid][1] if sid in reg else "unpooled"
            findings.setdefault("silent " + sid, []).append("%s %s (%s)" % (where, how, st))
            continue
        heard = sid if A.I.playable(reg, sid) or sid in lazy else calias.get(sid, sid)
        lp = None if sid.endswith("*") else A.loop_of(heard)
        if kind == "shot" and lp:
            findings.setdefault("loop-as-shot " + sid, []).append("%s %s (%s is a loop)" % (where, how, heard))
        elif kind == "loop" and lp is False:
            findings.setdefault("shot-as-loop " + sid, []).append("%s %s (%s is a one-shot)" % (where, how, heard))
    # the town's data as the game reads it (Content/City/interiors.json, its sound_alias already applied): an act's sound and
    # a game's hit/miss/end and a tone's shot are PlayEffect one-shots, a tone's loop an AttachLoop-style loop; and the other
    # data JSON that names sounds (silent_sounds_audit.scan_json: sound points, music, ..)
    data = []
    try:
        built = json.load(open(os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "City", "interiors.json"), encoding="utf-8"))
    except (OSError, ValueError):
        built = {}
    for aid, a in sorted(built.get("acts", {}).items()):
        for k, x in [("sound", a.get("sound"))] + sorted(((a.get("game") or {}).get("sounds") or {}).items()):
            if x:
                data.append((x, "shot", "act %s%s" % (aid, "" if k == "sound" else "#" + k)))
    for tid, t in sorted(built.get("tones", {}).items()):
        if t.get("loop"):
            data.append((t["loop"], "loop", "tone %s loop" % tid))
        for x in t.get("shots") or []:
            data.append((x, "shot", "tone %s shot" % tid))
    for x, where in A.scan_json():
        data.append((x, "any", where))
    for sid, kind, where in data:
        seen[sid].append("%s %s (data)" % (kind, where))
        if not plays(sid):
            st = reg[sid][1] if sid in reg else "unpooled"
            findings.setdefault("silent-data " + sid, []).append("%s (%s)" % (where, st))
            continue
        heard = sid if A.I.playable(reg, sid) else calias.get(sid, sid)
        lp = A.loop_of(heard)
        if kind == "shot" and lp:
            findings.setdefault("loop-as-shot " + sid, []).append("%s (%s is a loop)" % (where, heard))
        elif kind == "loop" and lp is False:
            findings.setdefault("shot-as-loop " + sid, []).append("%s (%s is a one-shot)" % (where, heard))
    for p, where in paths:
        if "." not in p.rsplit("/", 1)[-1] or p.rsplit(".", 1)[0] in files:
            continue
        pid = A.path_id(p)
        if pid in calias and A.I.playable(reg, calias[pid]) and where.split(":")[0] in standin_files:
            continue
        findings.setdefault("path " + p, []).append(where)

    allow = {}
    if os.path.exists(ALLOW):
        allow = {k: v for k, v in json.load(open(ALLOW, encoding="utf-8")).items() if not k.startswith("_")}
    if verbose:
        for sid in sorted(seen):
            print("%-28s %s" % (sid, "; ".join(seen[sid][:3]) + (" +%d" % (len(seen[sid]) - 3) if len(seen[sid]) > 3 else "")))
        print()
    bad = 0
    for k, w in findings.items():
        tag = "allowed" if k in allow else "FINDING"
        bad += k not in allow
        print("%s %s: %s%s%s" % (tag, k, "; ".join(w[:3]), " +%d" % (len(w) - 3) if len(w) > 3 else "",
                                ("  [" + allow[k] + "]") if k in allow else ""))
    stale = [k for k in allow if k not in findings]
    for k in stale:
        print("stale allow-list line (finds nothing now, drop it): %s" % k)
    print("check_unconnected_sounds: %d ids (%d uses in C++), %d paths; problems: %d findings, %d allowed, %d stale allow lines" % (
        len(seen), len(ids), len(paths), bad, len(findings) - bad, len(stale)))
    return 1 if bad or stale else 0


if __name__ == "__main__":
    sys.exit(main())
