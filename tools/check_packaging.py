#!/usr/bin/env python3
"""Offline packaging check: what the game reads at run time against what a cooked, staged build will have.

The editor's -game on a Mac reads anything under the project with any letter case. A package has only the loose
files of the folders in DirectoriesToAlwaysStageAsNonUFS/AsUFS, only the assets the cooker found (the maps' references
plus DirectoriesToAlwaysCook), nothing outside Content, a read-only Content, and case-sensitive loose files on Linux,
Android and iOS. This script reads Source, Config/DefaultGame.ini, DefaultEngine.ini and `git ls-files` (the case that
ships is the case in git, not the Mac's case-insensitive disk) and checks:

  loose     every run-time read of a file or folder under Content: string literals "Folder/name.ext" (Folder a
            Content folder), `ProjectContentDir() / TEXT("A") / TEXT("b")` and `Combine(ProjectContentDir(), ...)`
            chains, `LyudSimFiles::ContentDir(TEXT("A"))`. The top folder must be staged; the file must be in git with
            exactly that case (a %s pattern must match some file), or be one of the PER_CHECKOUT files below.
  assets    every "/Game/..." / "/Engine/..." literal, LyudText::LoadTexture(TEXT("F")) (= /Game/F/Localized), the
            "/Game/..." strings inside Content/**/*.json and the game mode of DefaultEngine.ini: the folder must be
            under a DirectoriesToAlwaysCook (or be a map in MapsToCook), never under DirectoriesToNeverCook, and its
            folders must not differ from git's in case. Assets that are not in git at all (made by an import script
            on the cooking machine) are counted, not failed: tools/check_package_paths.py lists them.
  outside   ProjectDir() / RootDir() / EngineContentDir() / EngineDir() / LaunchDir() outside `#if WITH_EDITOR`:
            nothing outside Content is staged (KNOWN_OUTSIDE lists the accepted ones and why).
  writes    a file write, move, delete or MakeDirectory whose path comes from ProjectContentDir() (read-only in a
            package; use ProjectSavedDir()).
  case      `#include "..."` of the module that resolves only case-insensitively; backslashes in path literals and
            in json strings that look like paths.
  config    every staged / cooked folder exists in git with that case (or is PER_CHECKOUT_DIRS); ru/en/ja are
            complete (Voice/<lang>, Localization/**/strings_<lang>.json, Dialogue/lipsync_<lang>.json); the ICU data
            preset covers Russian and Japanese (InternationalizationPreset=All) and CulturesToStage has all three.

Notes (never failures): content made per checkout (built json, fetched books and films, the forest mask) and
whether it is present here; staged folders that also hold .uasset files (verify in the first package that UAT
did not stage them uncooked); loose data in folders that are not staged and that no code reads.

    python3 tools/check_packaging.py            exit 1 on any problem
    python3 tools/check_packaging.py --strict   on the cooking machine: per-checkout content must be present too
    python3 tools/check_packaging.py -v         also list every path that passed

Stdlib only, about a second. docs/packaging.md and docs/audits/packaging_1222_files.md have the background.
"""
import argparse
import os
import re
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PROJECT_REL = "unreal/Lyudmilovsk"
PROJECT = os.path.join(ROOT, PROJECT_REL)
SOURCE = os.path.join(PROJECT, "Source")
MODULE = os.path.join(SOURCE, "Lyudmilovsk")
GAME_INI = os.path.join(PROJECT, "Config", "DefaultGame.ini")
ENGINE_INI = os.path.join(PROJECT, "Config", "DefaultEngine.ini")
PACKAGING = "/Script/UnrealEd.ProjectPackagingSettings"

LANGS = ("ru", "en", "ja")
LOOSE_EXT = ("json", "txt", "bin", "tbl", "fcv", "csv", "mp4", "ini")

# Content files and folders that are not in git: made on each machine (they are git-ignored) and staged if present.
PER_CHECKOUT = {
    "Transport/network_built.json": "python3 tools/transport.py (build_scene01.sh)",
    "Railway/railway_built.json": "python3 tools/railway.py (build_scene01.sh)",
    "World/forest_cover.fcv": "tools/forest_cover.py (unreal/scripts/import_world.py)",
    "Books/books.json": "python3 tools/books/fetch_books.py fetch (docs/books.md)",
}
PER_CHECKOUT_DIRS = {
    "World": "tools/forest_cover.py (unreal/scripts/import_world.py)",
    "Books": "python3 tools/books/fetch_books.py fetch (docs/books.md)",
    "Films": "python3 tools/films/fetch_films.py (docs/cinema.md); leave out of a build shipped to Mexico",
}
# Asset folders that are not in git and come from the level build (cooked through Lvl_Scene01 or DirectoriesToAlwaysCook).
PER_CHECKOUT_ASSET_DIRS = ("/Game/Scene01", "/Game/Characters/Hero", "/Game/Characters/Humans/Town")

# Engine objects every cook has (UEngine loads them at start, BaseEngine.ini [/Script/Engine.Engine]).
ENGINE_ALWAYS = (
    "/Engine/EngineResources/WhiteSquareTexture",
    "/Engine/EngineMaterials/DefaultNormal",
    "/Engine/Maps/Entry",
)

# Reads outside Content that are accepted, by "path:function-ish substring" -> why. Matched on file + line text.
KNOWN_OUTSIDE = [
    ("Private/Birds/HeadTracker.cpp", "ProjectDir()",
     "Mac only and compiled out of Shipping (F3): runs tools/headtracker/build.sh in a working checkout; in a package "
     "the script is absent and the state is 'no helper'"),
    ("Private/Restaurant/SLyudRestMenu.cpp", "EngineContentDir()",
     "Slate/Fonts/Roboto-Medium.ttf: UAT stages Engine/Content/Slate for every client (fonts are audited elsewhere)"),
    ("Private/UI/LyudDiaryStyle.cpp", "EngineContentDir()",
     "Slate/Fonts/Roboto-Regular.ttf: UAT stages Engine/Content/Slate for every client (fonts are audited elsewhere)"),
]
# Asset patterns whose folder comes from the caller; the callers' folders are checked instead.
KNOWN_PATTERNS = {
    "/Game/%s/Localized/%s/%s.%s": "LyudText::LoadTexture: each LoadTexture(TEXT(\"Folder\")) is checked as /Game/Folder/Localized",
}

WRITE_RE = re.compile(r"\b(SaveStringToFile|SaveArrayToFile|SaveStringArrayToFile|CreateFileWriter|MakeDirectory|"
                      r"DeleteDirectory|Move|Copy|Delete)\s*\(")
OUTSIDE_RE = re.compile(r"\bFPaths::(ProjectDir|RootDir|EngineContentDir|EngineDir|LaunchDir|GameSourceDir)\s*\(\)")
CHAIN_RE = re.compile(r'ProjectContentDir\(\)((?:\s*/\s*TEXT\("[^"]*"\))+)')
COMBINE_RE = re.compile(r'Combine\(\s*FPaths::ProjectContentDir\(\)((?:\s*,\s*TEXT\("[^"]*"\))+)')
SIMDIR_RE = re.compile(r'LyudSimFiles::ContentDir\(\s*TEXT\("([^"]*)"\)')
LOADTEX_RE = re.compile(r'LyudText::LoadTexture\(\s*TEXT\("([^"]+)"\)')
SEG_RE = re.compile(r'TEXT\("([^"]*)"\)')
EXT_ALT = "|".join(LOOSE_EXT)
ASSET_LIT_RE = re.compile(r'"(/(?:Game|Engine)/[^"\s]*)"')
LOOSE_LIT_RE = re.compile(r'"((?:Content/)?([A-Za-z][A-Za-z0-9_]*)/[A-Za-z0-9_./%%-]*\.(?:%s))"' % EXT_ALT)
BACKSLASH_LIT_RE = re.compile(r'"([A-Za-z0-9_./%%-]*\\\\[A-Za-z0-9_./%%\\-]*\.(?:%s|uasset|png|wav))"' % EXT_ALT)
INCLUDE_RE = re.compile(r'^\s*#\s*include\s*"([^"]+)"')
FORMAT_RE = re.compile(r"%[-+ #0]*\d*(?:\.\d+)?(?:hs|ls|lld|llu|[sdiufc])")
CONTENT_ASSIGN_RE = re.compile(r"\b(\w+)\s*=\s*[^;]*ProjectContentDir\(\)")
CONTENT_FUNC_RE = re.compile(r"\b(\w+)\s*\([^()]*\)\s*(?:const\s*)?\{\s*return\s+[^;]*ProjectContentDir\(\)")


def git_files():
    out = subprocess.run(["git", "-C", ROOT, "ls-files", "-z", "--", PROJECT_REL + "/Content"],
                         stdout=subprocess.PIPE, check=True).stdout.decode("utf-8", "replace")
    pre = PROJECT_REL + "/Content/"
    return [p[len(pre):] for p in out.split("\0") if p.startswith(pre)]


class Content:
    """Content/ as git has it: files, folders, their lower-case twins, packages."""

    def __init__(self, files):
        self.files = set(files)
        self.dirs = set()
        for f in files:
            parts = f.split("/")
            for i in range(1, len(parts)):
                self.dirs.add("/".join(parts[:i]))
        self.lower = {}
        for p in self.files | self.dirs:
            self.lower.setdefault(p.lower(), p)
        self.top = {d for d in self.dirs if "/" not in d}
        self.top_lower = {d.lower(): d for d in self.top}
        self.packages = {f.rsplit(".", 1)[0] for f in files if f.endswith((".uasset", ".umap"))}

    def exists(self, rel):
        return rel in self.files or rel in self.dirs

    def real_case(self, rel):
        return self.lower.get(rel.lower())

    def case_of_dirs(self, rel):
        """The first folder of rel that git has in another case: (written, git's) or None."""
        parts = rel.split("/")
        for i in range(1, len(parts) + 1):
            head = "/".join(parts[:i])
            if head in self.files or head in self.dirs:
                continue
            real = self.lower.get(head.lower())
            if real:
                return head, real
            return None
        return None


def ini(path):
    """{section: [(key, value)]} keeping repeated keys in order (+Key and Key alike)."""
    out = {}
    cur = None
    if not os.path.isfile(path):
        return out
    with open(path, encoding="utf-8", errors="replace") as f:
        for raw in f:
            s = raw.strip()
            if not s or s.startswith(";"):
                continue
            if s.startswith("[") and s.endswith("]"):
                cur = out.setdefault(s[1:-1], [])
            elif cur is not None and "=" in s:
                k, v = s.split("=", 1)
                cur.append((k.lstrip("+-.!"), v.strip()))
    return out


def ini_list(sec, key, field="Path"):
    vals = []
    for k, v in sec:
        if k == key:
            m = re.search(r'%s="([^"]*)"' % field, v)
            vals.append((m.group(1) if m else v).rstrip("/"))
    return vals


TOKEN_RE = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)


def strip_comments(text):
    """The source with comments blanked (newlines and strings kept), so regexes see code only."""
    def blank(m):
        t = m.group(0)
        if t[0] != "/":
            return t
        return re.sub(r"[^\n]", " ", t)
    return TOKEN_RE.sub(blank, text)


def editor_only_lines(lines):
    """For each line: is it inside an `#if WITH_EDITOR...` branch (not its #else)."""
    stack = []
    flags = []
    for line in lines:
        s = line.strip()
        if s.startswith("#"):
            d = s[1:].strip()
            if d.startswith(("if ", "ifdef ", "ifndef ", "if(")):
                cond = d.split(None, 1)[1] if " " in d else d[3:]
                neg = d.startswith("ifndef") or bool(re.search(r"!\s*(defined\s*\(?\s*)?WITH_EDITOR", cond))
                ed = "WITH_EDITOR" in cond
                stack.append("editor" if ed and not neg else ("noteditor" if ed else "other"))
            elif d.startswith("elif") and stack:
                stack[-1] = "other"
            elif d.startswith("else") and stack:
                stack[-1] = {"editor": "noteditor", "noteditor": "editor"}.get(stack[-1], "other")
            elif d.startswith("endif") and stack:
                stack.pop()
        flags.append("editor" in stack)
    return flags


def pattern_re(fmt):
    out, pos = [], 0
    for m in FORMAT_RE.finditer(fmt):
        out.append(re.escape(fmt[pos:m.start()]))
        out.append(r"-?\d+" if m.group(0)[-1] in "diu" else r"[^/]+")
        pos = m.end()
    out.append(re.escape(fmt[pos:]))
    return "".join(out)


class Report:
    def __init__(self, verbose):
        self.problems = []
        self.notes = []
        self.passed = []
        self.counts = {}
        self.verbose = verbose

    def bad(self, kind, where, msg):
        self.problems.append((kind, where, msg))

    def note(self, kind, where, msg):
        self.notes.append((kind, where, msg))

    def ok(self, kind, where, msg):
        self.counts[kind] = self.counts.get(kind, 0) + 1
        if self.verbose:
            self.passed.append((kind, where, msg))


def under(path, roots):
    return any(path == r or path.startswith(r + "/") for r in roots)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--strict", action="store_true", help="per-checkout content must be present (cooking machine)")
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args()
    t0 = time.time()
    R = Report(args.verbose)

    C = Content(git_files())
    game = ini(GAME_INI)
    pk = game.get(PACKAGING, [])
    staged = ini_list(pk, "DirectoriesToAlwaysStageAsNonUFS") + ini_list(pk, "DirectoriesToAlwaysStageAsUFS")
    cook = ini_list(pk, "DirectoriesToAlwaysCook")
    never = ini_list(pk, "DirectoriesToNeverCook")
    maps = [m.split(".")[0] for m in ini_list(pk, "MapsToCook", "FilePath")]
    staged_set = set(staged)
    content_disk = os.path.join(PROJECT, "Content")

    def per_checkout_note(rel, where):
        why = PER_CHECKOUT.get(rel) or PER_CHECKOUT_DIRS.get(rel.split("/")[0], "")
        here = os.path.exists(os.path.join(content_disk, rel))
        msg = "%s: made per checkout by %s; %s here" % (rel, why, "present" if here else "ABSENT")
        if args.strict and not here:
            R.bad("checkout", where, msg)
        else:
            R.note("checkout", where, msg)

    # ---- config: staged / cooked folders --------------------------------------------------------------------------
    for d in staged:
        where = "DefaultGame.ini stage " + d
        if d in C.dirs:
            R.ok("config", where, "staged")
        elif d in PER_CHECKOUT_DIRS:
            per_checkout_note(d, where)
        elif C.real_case(d):
            R.bad("case", where, "git has the folder as Content/%s" % C.real_case(d))
        else:
            R.bad("config", where, "no folder Content/%s in git" % d)
    for d in cook + never:
        where = "DefaultGame.ini cook " + d
        if not d.startswith("/Game/"):
            continue
        rel = d[len("/Game/"):]
        if rel in C.dirs:
            R.ok("config", where, "cooked")
        elif under(d, PER_CHECKOUT_ASSET_DIRS):
            R.note("checkout", where, "folder made by the level/character imports, not in git")
        elif C.real_case(rel):
            R.bad("case", where, "git has the folder as /Game/%s" % C.real_case(rel))
        elif d in [n for n in never]:
            R.ok("config", where, "never-cook folder (absent is fine)")
        else:
            R.note("import", where, "no asset of this folder is in git (an import script makes them)")
    intl = [v for k, v in pk if k == "InternationalizationPreset"]
    if not intl or intl[-1] != "All":
        R.bad("config", "DefaultGame.ini InternationalizationPreset",
              "%s: the ICU data staged covers English only; ru and ja need All" % (intl[-1] if intl else "unset (English)"))
    else:
        R.ok("config", "DefaultGame.ini InternationalizationPreset", "All")
    cultures = set(ini_list(pk, "CulturesToStage"))
    for lang in LANGS:
        if lang not in cultures:
            R.bad("config", "DefaultGame.ini CulturesToStage", "%s is not staged" % lang)
    for d in staged:
        n = sum(1 for p in C.packages if p.startswith(d + "/"))
        if n:
            R.note("mixed", "DefaultGame.ini stage " + d, "the staged folder also holds %d assets in git: verify the package "
                   "has no loose .uasset there (find <app> -path '*Content/%s/*' -name '*.uasset')" % (n, d))
    # loose data that ships nowhere
    for f in sorted(C.files):
        top = f.split("/")[0]
        if "/" in f and f.rsplit(".", 1)[-1] in LOOSE_EXT and top not in staged_set:
            R.note("unstaged", "Content/" + f, "loose data in a folder that is not staged (fine only if no game code reads it)")

    # ---- languages ------------------------------------------------------------------------------------------------
    for lang in LANGS:
        for need in ("Voice/" + lang, "Inventory/Localized/" + lang):
            (R.ok if need in C.dirs else R.bad)("lang", "Content/" + need, "folder for %s" % lang)
        f = "Dialogue/lipsync_%s.json" % lang
        (R.ok if f in C.files else R.bad)("lang", "Content/" + f, "lip-sync table")
    loc_dirs = sorted({f.rsplit("/", 1)[0] for f in C.files if f.startswith("Localization/") and f.endswith(".json")})
    for d in loc_dirs:
        for lang in LANGS:
            f = "%s/strings_%s.json" % (d, lang)
            (R.ok if f in C.files else R.bad)("lang", "Content/" + f, "string table")

    # ---- engine ini: the game mode and maps -----------------------------------------------------------------------
    eng = ini(ENGINE_INI).get("/Script/EngineSettings.GameMapsSettings", [])
    for k, v in eng:
        if k not in ("GameDefaultMap", "GlobalDefaultGameMode", "ServerDefaultMap", "TransitionMap") or not v.startswith("/"):
            continue
        pkg = v.split(".")[0]
        where = "DefaultEngine.ini " + k
        if pkg in maps or under(pkg, cook) or pkg.startswith("/Script/") or pkg in ENGINE_ALWAYS:
            R.ok("assets", where, pkg)
        else:
            R.bad("cook", where, "%s is named only in config: add its folder to DirectoriesToAlwaysCook" % pkg)

    # ---- sources --------------------------------------------------------------------------------------------------
    content_funcs = set()
    sources = []
    for base, _, names in os.walk(SOURCE):
        for name in names:
            if name.endswith((".cpp", ".h")):
                p = os.path.join(base, name)
                with open(p, encoding="utf-8", errors="replace") as fh:
                    raw = fh.read()
                code = strip_comments(raw)
                sources.append((p, code))
                content_funcs.update(CONTENT_FUNC_RE.findall(code))
    module_files = {}
    for p, _ in sources:
        rel = os.path.relpath(p, MODULE).replace(os.sep, "/")
        module_files[rel] = True
    module_lower = {}
    for rel in module_files:
        module_lower.setdefault(rel.lower(), rel)

    asset_missing = 0
    seen_loose = set()

    def check_loose(rel, where, folder_only=False):
        if "\\" in rel:
            R.bad("case", where, '"%s": backslash in a path (Linux, Android, iOS, Mac read it as a name)' % rel)
            return
        rel = rel.strip("/")
        if not rel:
            return
        key = (rel, where)
        if key in seen_loose:
            return
        seen_loose.add(key)
        top = rel.split("/")[0]
        if top not in staged_set:
            if top.lower() in {s.lower() for s in staged_set}:
                R.bad("case", where, "Content/%s: staged as another case" % rel)
            else:
                R.bad("stage", where, "Content/%s is read at run time but %s is not in DirectoriesToAlwaysStageAsNonUFS/UFS"
                      % (rel, top))
            return
        if "%" in rel:
            rx = re.compile(pattern_re(rel) + "$")
            rxi = re.compile(pattern_re(rel) + "$", re.I)
            pool = C.files if not folder_only else C.dirs
            if any(rx.match(f) for f in pool):
                R.ok("loose", where, rel)
            elif any(rxi.match(f) for f in pool):
                R.bad("case", where, "Content/%s matches files only in another letter case" % rel)
            elif rel.split("/")[0] in PER_CHECKOUT_DIRS:
                per_checkout_note(rel, where)
            else:
                R.bad("missing", where, "Content/%s: no file in git matches" % rel)
            return
        if C.exists(rel):
            R.ok("loose", where, rel)
        elif C.real_case(rel):
            R.bad("case", where, "Content/%s: git has Content/%s" % (rel, C.real_case(rel)))
        elif rel in PER_CHECKOUT or top in PER_CHECKOUT_DIRS:
            per_checkout_note(rel, where)
        else:
            R.bad("missing", where, "Content/%s is not in git" % rel)

    def check_asset(lit, where):
        nonlocal asset_missing
        if lit in KNOWN_PATTERNS:
            R.ok("assets", where, lit)
            return
        if "\\" in lit:
            R.bad("case", where, '"%s": backslash in an asset path' % lit)
            return
        path = lit.split(":")[0]
        head = path[:path.find("%")] if "%" in path else path
        if head.endswith("/"):
            folder = head.rstrip("/")
        elif "%" in path:
            folder = head[:head.rindex("/")]
        else:
            last = path.rsplit("/", 1)[-1]
            # "/Game/A/B" may be a folder or a package; "/Game/A/B.B" is an object
            folder = path.rsplit("/", 1)[0] if "." in last or "/" + last.split(".")[0] in ("",) else path
            pkg = path.split(".")[0]
            if pkg[len("/Game/"):] in C.packages:
                folder = pkg.rsplit("/", 1)[0]
        if path.startswith("/Engine/"):
            pkg = path.split(".")[0]
            if under(folder, cook) or under(pkg, cook) or pkg in ENGINE_ALWAYS or pkg in maps:
                R.ok("assets", where, path)
            else:
                R.bad("cook", where, "%s: engine content loaded by path; add %s to DirectoriesToAlwaysCook" % (path, folder))
            return
        if under(folder, never):
            R.bad("cook", where, "%s is under DirectoriesToNeverCook" % path)
            return
        pkg = path.split(".")[0]
        if not (under(folder, cook) or pkg in maps or under(pkg, cook)):
            lower_cook = [c.lower() for c in cook]
            if under(folder.lower(), lower_cook) or under(pkg.lower(), lower_cook):
                R.bad("case", where, "%s: the always-cooked folder is written in another case" % path)
                return
            R.bad("cook", where, "%s: loaded by a path string only; %s is not under any DirectoriesToAlwaysCook" % (path, folder))
            return
        rel = folder[len("/Game/"):]
        mismatch = C.case_of_dirs(rel) if rel else None
        if mismatch:
            R.bad("case", where, "%s: folder %s is %s in git" % (path, mismatch[0], mismatch[1]))
            return
        if "%" not in pkg and "." in path.rsplit("/", 1)[-1]:
            prel = pkg[len("/Game/"):]
            if prel not in C.packages:
                real = C.real_case(prel + ".uasset") or C.real_case(prel + ".umap")
                if real:
                    R.bad("case", where, "%s: git has /Game/%s" % (path, real.rsplit(".", 1)[0]))
                    return
                asset_missing += 1
        R.ok("assets", where, path)

    for p, code in sources:
        rel_src = os.path.relpath(p, SOURCE).replace(os.sep, "/")
        lines = code.split("\n")
        editor = None
        line_starts = [0]
        for ln in lines:
            line_starts.append(line_starts[-1] + len(ln) + 1)

        def line_of(pos):
            lo, hi = 0, len(line_starts) - 1
            while lo < hi:
                mid = (lo + hi + 1) // 2
                if line_starts[mid] <= pos:
                    lo = mid
                else:
                    hi = mid - 1
            return lo + 1

        # includes
        for i, ln in enumerate(lines, 1):
            m = INCLUDE_RE.match(ln)
            if not m:
                continue
            inc = m.group(1)
            if "\\" in inc:
                R.bad("case", "%s:%d" % (rel_src, i), '#include "%s": backslash' % inc)
                continue
            here = os.path.relpath(os.path.dirname(p), MODULE).replace(os.sep, "/")
            cands = [os.path.normpath(os.path.join(here, inc)).replace(os.sep, "/"), "Public/" + inc, "Private/" + inc]
            if any(c in module_files for c in cands):
                continue
            for c in cands:
                real = module_lower.get(c.lower())
                if real:
                    R.bad("case", "%s:%d" % (rel_src, i), '#include "%s": the file is %s' % (inc, real))
                    break

        # string literals: asset paths, loose paths, backslashes
        for m in ASSET_LIT_RE.finditer(code):
            check_asset(m.group(1), "%s:%d" % (rel_src, line_of(m.start())))
        for m in LOOSE_LIT_RE.finditer(code):
            lit, top = m.group(1), m.group(2)
            if top.lower() in C.top_lower or top in PER_CHECKOUT_DIRS:
                check_loose(lit[len("Content/"):] if lit.startswith("Content/") else lit,
                            "%s:%d" % (rel_src, line_of(m.start())))
        for m in BACKSLASH_LIT_RE.finditer(code):
            R.bad("case", "%s:%d" % (rel_src, line_of(m.start())), '"%s": backslash in a path' % m.group(1))
        for m in LOADTEX_RE.finditer(code):
            check_asset("/Game/%s/Localized/" % m.group(1), "%s:%d" % (rel_src, line_of(m.start())))

        # ProjectContentDir() / TEXT("A") / TEXT("b") and Combine(ProjectContentDir(), TEXT("A"), ...)
        for rx in (CHAIN_RE, COMBINE_RE):
            for m in rx.finditer(code):
                segs = [s for s in SEG_RE.findall(m.group(1))]
                where = "%s:%d" % (rel_src, line_of(m.start()))
                joined = "/".join(s.strip("/") for s in segs if s)
                if not joined:
                    continue
                last = joined.rsplit("/", 1)[-1]
                # a chain that ends in a folder (the file name comes from data) checks the folder
                check_loose(joined, where, folder_only="." not in last)
        for m in SIMDIR_RE.finditer(code):
            check_loose(m.group(1), "%s:%d" % (rel_src, line_of(m.start())), folder_only=True)

        # reads outside Content
        for m in OUTSIDE_RE.finditer(code):
            ln = line_of(m.start())
            where = "%s:%d" % (rel_src, ln)
            if editor is None:
                editor = editor_only_lines(lines)
            if editor[ln - 1]:
                R.ok("outside", where, "editor only")
                continue
            known = [why for f, what, why in KNOWN_OUTSIDE if rel_src.endswith(f) and what.split("(")[0] in m.group(0)]
            if known:
                R.note("outside", where, "%s: %s" % (m.group(0), known[0]))
            else:
                R.bad("outside", where, "%s: nothing outside Content is staged in a package" % m.group(0))

        # writes under Content
        for m in WRITE_RE.finditer(code):
            end = code.find(";", m.end())
            call = code[m.start():end if end > 0 else m.end() + 200]
            ln = line_of(m.start())
            if m.group(1) in ("Move", "Copy", "Delete") and not re.search(r"(IFileManager|FileManager|PlatformFile|FM|Files)\s*(\.|->|\(\)\.)\s*$",
                                                                          code[max(0, m.start() - 40):m.start()]):
                continue
            window = "\n".join(lines[max(0, ln - 80):ln])
            tainted = set(CONTENT_ASSIGN_RE.findall(window)) | content_funcs
            names = set(re.findall(r"\b\w+\b", call))
            if "ProjectContentDir" in call or names & tainted:
                R.bad("writes", "%s:%d" % (rel_src, ln), "%s on a path under Content (read-only in a package; use "
                      "ProjectSavedDir())" % m.group(1))
            else:
                R.ok("writes", "%s:%d" % (rel_src, ln), m.group(1))

    # ---- sound pools found through the asset registry (no literal path): /Game/Audio/<Group>/S_<id>_<nn> -----------
    scape = os.path.join(MODULE, "Private", "Audio", "LyudSoundscape.cpp")
    if os.path.isfile(scape):
        with open(scape, encoding="utf-8", errors="replace") as fh:
            groups = {}
            for g, sid in re.findall(r'\{\s*TEXT\("([A-Z][A-Za-z]+)"\),\s*TEXT\("([a-z0-9_]+)"\)\s*\}', fh.read()):
                groups.setdefault(g, []).append(sid)
        for g, ids in sorted(groups.items()):
            rel = "Audio/" + g
            where = "Private/Audio/LyudSoundscape.cpp pools"
            if rel in C.dirs:
                R.ok("assets", where, rel)
                continue
            if C.real_case(rel):
                R.bad("case", where, "/Game/%s is /Game/%s in git" % (rel, C.real_case(rel)))
                continue
            here = os.path.isdir(os.path.join(content_disk, rel))
            src = "audio/sfx/" + g.lower()
            src = src if os.path.isdir(os.path.join(ROOT, src)) else "no %s in the repository" % src
            msg = ("/Game/%s: %d sound(s) the soundscape looks up in the registry, none in git (unreal/scripts/import_audio.py, "
                   "%s); %s here" % (rel, len(ids), src, "present" if here else "ABSENT"))
            (R.bad if args.strict and not here else R.note)("import", where, msg)

    # ---- data: "/Game/..." and path-looking strings in Content/**/*.json ------------------------------------------
    for f in sorted(C.files):
        if not f.endswith(".json"):
            continue
        fp = os.path.join(content_disk, f)
        try:
            with open(fp, encoding="utf-8", errors="replace") as fh:
                text = fh.read()
        except OSError:
            continue
        if text.startswith("version https://git-lfs"):
            continue
        for m in ASSET_LIT_RE.finditer(text):
            check_asset(m.group(1), "Content/%s:%d" % (f, text.count("\n", 0, m.start()) + 1))
        for m in BACKSLASH_LIT_RE.finditer(text):
            R.bad("case", "Content/%s:%d" % (f, text.count("\n", 0, m.start()) + 1), '"%s": backslash in a path' % m.group(1))

    # ---- report ---------------------------------------------------------------------------------------------------
    if args.verbose:
        for kind, where, msg in sorted(R.passed):
            print("  ok %-8s %-60s %s" % (kind, where, msg))
    if R.notes:
        print("Notes:")
        for kind, where, msg in sorted(set(R.notes)):
            print("  %-9s %-58s %s" % (kind, where, msg))
    if R.problems:
        print("Problems:")
        for kind, where, msg in sorted(set(R.problems)):
            print("  %-9s %-58s %s" % (kind.upper(), where, msg))
    fine = ", ".join("%s %d" % (k, v) for k, v in sorted(R.counts.items()))
    print("check_packaging: %s fine (%s); %d asset path(s) not in git (import-made: tools/check_package_paths.py); "
          "%d notes, %d problems in %.1f s" % (sum(R.counts.values()), fine, asset_missing, len(set(R.notes)),
                                                    len(set(R.problems)), time.time() - t0))
    return 1 if R.problems else 0


if __name__ == "__main__":
    sys.exit(main())
