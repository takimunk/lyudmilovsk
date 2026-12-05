#!/usr/bin/env python3
"""Checks the graphics levels (docs/graphics.md): Config/DefaultScalability.ini over the engine's BaseScalability.ini.

Scalability only sets the keys a level's section lists, so a key that one level of a group sets and another does not
keeps, at that other level, the value of whatever level came before: Epic's shadows stay on Low until the game restarts.
This lists every such key, and the merged value of every key the project sets, level by level. A gap is the project's
when the project sets the key at a level the engine leaves it out of; the engine's own (it leaves most Lumen keys out of
the levels that turn Lumen off) stay the engine's when the project only changes their values.

    tools/check_scalability.py                       engine at $UE_ROOT (default /Users/Shared/Epic Games/UE_5.8)
    tools/check_scalability.py --engine <UE root>
    tools/check_scalability.py --cvars <file>        also flag keys that are not console variables of this engine:
                                                     the file has a variable name first on each line (`DumpCVars`)
    tools/check_scalability.py --platform IOS        a platform's levels: the engine's and the project's
                                                     Config/<platform>/<platform>Scalability.ini on top (IOS, Android)
The game's own variables (lyud.*) a level sets must carry ECVF_Scalability where Source defines them: the engine drops
a Scalability.ini line for any variable without it (with an ensure; UE::ConfigUtilities::OnSetCVarFromIniEntry).
Without the engine's file (no --engine, nothing at $UE_ROOT) the check is partial: the lyud.* keys in full (all five
levels, a variable of Source, ECVF_Scalability), the engine's r.* keys not at all; it says so and exits 0 or 1 by the rest.
Exit status 1 when the project leaves a key it adds out of a level (the engine's own gaps are only listed), or a lyud.*
key is not a variable of Source with ECVF_Scalability.
"""
import argparse
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PROJECT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Config", "DefaultScalability.ini")
SOURCE = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source")
LEVELS = ["0", "1", "2", "3", "Cine"]
GROUPS = ["ViewDistanceQuality", "AntiAliasingQuality", "ShadowQuality", "GlobalIlluminationQuality",
          "ReflectionQuality", "PostProcessQuality", "TextureQuality", "EffectsQuality", "FoliageQuality",
          "ShadingQuality", "LandscapeQuality"]


def read_ini(path):
    """{section: {key (lower case): (key, value)}} in file order; later lines win."""
    sections = {}
    current = None
    with open(path, encoding="utf-8-sig") as f:
        for raw in f:
            line = raw.strip()
            if not line or line.startswith(";") or line.startswith("#"):
                continue
            m = re.match(r"^\[(.+)\]$", line)
            if m:
                current = sections.setdefault(m.group(1).strip(), {})
                continue
            if current is None or "=" not in line:
                continue
            key, value = line.split("=", 1)
            key = key.strip().lstrip("+-.!")
            current[key.lower()] = (key, value.split(";")[0].strip())
    return sections


def game_variables(source_root):
    """{name (lower case): its definition from the name to the `);` ending it} of the game's lyud.* variables in Source."""
    found = {}
    for dirpath, _, files in os.walk(source_root):
        for name in files:
            if not name.endswith((".cpp", ".h")):
                continue
            with open(os.path.join(dirpath, name), encoding="utf-8", errors="replace") as f:
                text = f.read()
            for m in re.finditer(r'\b(?:TAutoConsoleVariable\s*<[^>]*>|FAutoConsoleVariableRef|FAutoConsoleVariable)\s+\w+\s*'
                                 r'\(\s*TEXT\("(lyud\.[\w.]+)"\)(.*?\)\s*;)[ \t]*(?://[^\n]*)?$', text, re.S | re.M):
                found.setdefault(m.group(1).lower(), m.group(2))
    return found


def merge(into, more):
    """The sections of `more` over `into` (a platform's file over the general one)."""
    for name, keys in more.items():
        into.setdefault(name, {}).update(keys)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--engine", default=os.environ.get("UE_ROOT", "/Users/Shared/Epic Games/UE_5.8"))
    ap.add_argument("--project", default=PROJECT)
    ap.add_argument("--cvars", help="a list of this engine's console variables, one name first on each line")
    ap.add_argument("--platform", help="IOS, Android: merge the engine's and the project's <platform>Scalability.ini too")
    args = ap.parse_args()

    base_path = os.path.join(args.engine, "Engine", "Config", "BaseScalability.ini")
    partial = not os.path.exists(base_path)
    if partial:
        # a machine without the engine (the cloud): the game's own lyud.* keys can still be checked in full, since the
        # engine's file sets none of them; the engine's r.* keys cannot (which levels the engine sets them at is unknown)
        print(f"no {base_path}: PARTIAL check, the game's lyud.* keys only (pass --engine <UE root> for the r.* keys)",
              file=sys.stderr)
        base = {}
    else:
        base = read_ini(base_path)
    project = read_ini(args.project)
    if args.platform:
        p = args.platform
        engine_platform = os.path.join(args.engine, "Engine", "Config", p, f"{p}Scalability.ini")
        project_platform = os.path.join(os.path.dirname(args.project), p, f"{p}Scalability.ini")
        for path, into in ((engine_platform, base), (project_platform, project)):
            if os.path.exists(path):
                merge(into, read_ini(path))
                print(f"(+ {path})")
    known = None
    if args.cvars:
        known = set()
        with open(args.cvars, encoding="utf-8", errors="replace") as f:
            for line in f:
                m = re.match(r"\s*([A-Za-z][\w.]*)", line)
                if m:
                    known.add(m.group(1).lower())

    game = game_variables(SOURCE)
    failed = False
    for section in project:
        group = section.split("@")[0]
        if "@" in section and (group not in GROUPS or section.split("@", 1)[1] not in LEVELS):
            print(f"! [{section}]: not a scalability level section (groups {', '.join(GROUPS)}; levels @0..@3, @Cine)")
            failed = True

    for group in GROUPS:
        merged = {}
        for level in LEVELS:
            name = f"{group}@{level}"
            values = dict(base.get(name, {}))
            values.update(project.get(name, {}))
            merged[level] = values
        keys = {}
        for level in LEVELS:
            for low, (key, _) in merged[level].items():
                keys.setdefault(low, key)
        if not keys:
            continue
        own = {low for level in LEVELS for low in project.get(f"{group}@{level}", {})}
        gaps = []
        for low, key in sorted(keys.items()):
            missing = [level for level in LEVELS if low not in merged[level]]
            if not missing or (partial and not low.startswith("lyud.")):
                continue
            in_project = [level for level in LEVELS if low in project.get(f"{group}@{level}", {})]
            ours = any(low not in base.get(f"{group}@{level}", {}) for level in in_project)
            gaps.append((ours, key, missing, in_project))
        if own:
            print(f"[{group}]  {'  '.join('@' + l for l in LEVELS)}")
            for low in sorted(own):
                cells = []
                for level in LEVELS:
                    v = merged[level].get(low)
                    mark = "*" if low in project.get(f"{group}@{level}", {}) else ""
                    cells.append((v[1] if v else "-") + mark)
                flag = ""
                if known is not None and low not in known:
                    flag = "   <- not a console variable of this engine"
                    failed = True
                if low.startswith("lyud."):
                    if low not in game:
                        flag += "   <- not a variable of the game's Source"
                        failed = True
                    elif "ECVF_Scalability" not in game[low]:
                        flag += "   <- no ECVF_Scalability in Source: the engine drops this line"
                        failed = True
                print(f"  {keys[low]:<62} {'  '.join(c.rjust(6) for c in cells)}{flag}")
        for ours, key, missing, in_project in gaps:
            where = ", ".join("@" + m for m in missing)
            if ours:
                print(f"  ! PROJECT key {key} is not set at {where}")
            else:
                also = f" (the project sets it at {', '.join('@' + l for l in in_project)})" if in_project else ""
                print(f"  . engine key {key} is not set at {where}{also}")
            failed = failed or ours
    print("(* = set by the project's Config/DefaultScalability.ini%s; '.' lines are the engine's own gaps)"
          % (f" or Config/{args.platform}/{args.platform}Scalability.ini" if args.platform else ""))
    if partial:
        print("PARTIAL: without the engine's BaseScalability.ini the r.* keys' levels were not checked")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
