#!/usr/bin/env python3
"""Silent sounds: every sound id the game names, where, and whether it plays (a report; exits 0).

How a sound id plays (docs/sound.md): ULyudSoundscapeSubsystem::PlayEffect / AttachLoop / Pick look the id up among its pools,
the {group, id} table in Private/Audio/LyudSoundscape.cpp, each pool the assets /Game/Audio/<Group>/S_<id>_NN. An id with no
pool, or a pool with no asset, plays nothing and says nothing. The town's acts and room tones go through
tools/city/content "sound_alias" first (interiors.py writes the alias into Content/City/interiors.json). Whatever reaches
the soundscape (a C++ literal, or a town sound the data leaves as it is) then goes through Content/City/sound_alias.json:
a pool with no sound plays its stand-in's (ULyudSoundscapeSubsystem::Pick), and a literal /Game/Audio path with no asset
that goes through LoadOrStandIn plays the stand-in of the id it names (S_<id>_NN -> <id>, Music/MU_<name>_<n> -> MU_<name>).

Statuses:
  ok        pooled, the asset is imported
  file      pooled, the wav is in audio/sfx but not imported yet (unreal/scripts/import_audio.py): plays once imported
  alias     no sound of its own; plays its sound_alias (a stand-in, docs/sound_backlog.md): the town's list for the data's
            uses, the C++ table (Content/City/sound_alias.json, marked "C++ table") for what reaches the soundscape as it is
  missing   pooled, but no asset and no wav: silent (audio/sounds.json may already describe it)
  unpooled  no pool at all: silent even when an asset exists (the asset column says so)
  lazy      a pool its feature loads itself while it runs (ULyudSoundscapeSubsystem::LoadPool: the spacecraft)
  (literal /Game/Audio asset paths in C++ are checked against the files in git, listed after the table)

Then the stand-ins themselves, as the game plays them (only an imported asset makes a sound: a wav in audio/sfx is not
heard until unreal/scripts/import_audio.py has run): a stand-in with no imported asset plays nothing; and a loop never
stands in for a one-shot, nor a one-shot for a loop (an act's sound and a tone's shot are one-shots, PlayEffect, fire and
forget: a looping asset there plays on with nothing to stop it; a tone's loop, AttachLoop and a loop's LoadOrStandIn
want a loop). A sound is a loop when its sidecar (audio/sfx/<group>/<id>_01.json) or audio/sounds.json says "loop".
The act sounds and tone shots in Content/City/interiors.json that are loops are listed too (content to fix, not aliases).

Usage: python3 tools/city/silent_sounds_audit.py [--all] [--strict]   (--all lists the ids that play too; --strict exits 1
       when a stand-in, in either alias table, is a loop for a one-shot or a one-shot for a loop: of the kind of neither its
       callers nor the id's own sound; or when Content/City/interiors.json has an act's or a tone shot's one-shot that is a
       loop, or a tone's loop that is a one-shot; the C++ side and the data's silent ids are checked by
       tools/check_unconnected_sounds.py)
"""
import collections
import contextlib
import glob
import io
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import interiors as I  # noqa: E402

ROOT = I.ROOT
SRC = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source")


def git_files(*pats):
    out = subprocess.run(["git", "ls-files", "--"] + list(pats), cwd=ROOT, capture_output=True, text=True).stdout
    return [l for l in out.splitlines() if l]


def imported_assets():
    """{asset id (S_<id>_NN without the take): group} for every sound asset in git (LFS pointers count: the name is enough)."""
    out = {}
    for f in git_files("unreal/Lyudmilovsk/Content/Audio/*.uasset"):
        parts = f.split("/")
        m = re.match(r"S_(\w+?)_\d\d\.uasset$", parts[-1])
        if m:
            out.setdefault(m.group(1), parts[-2])
    return out


def capture_city():
    """Run interiors.py's own check, recording every act's and game's sound before the alias, and the room tones."""
    refs = []
    real = I.resolve_sounds

    def spy(acts, reg):
        for aid in sorted(acts):
            a = acts[aid]
            if a.get("sound"):
                refs.append((a["sound"], "act " + aid))
            g = a.get("game")
            if g:
                for k in ("hit", "miss", "end"):
                    if g["sounds"].get(k):
                        refs.append((g["sounds"][k], "act %s#%s" % (aid, k)))
        return real(acts, reg)

    I.resolve_sounds = spy
    argv = sys.argv
    sys.argv = ["interiors.py", "--check"]
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf):
            I.main()
    except SystemExit:
        pass
    finally:
        sys.argv = argv
        I.resolve_sounds = real
    used_silent = set()
    for line in buf.getvalue().splitlines():
        if line.startswith("sounds: "):
            used_silent = set(line.split(": ", 2)[-1].split())
    for tid, t in sorted(I.CONTENT_EXTRA["tones"].items()):
        if tid.startswith("_") or not isinstance(t, dict):
            continue
        if t.get("loop"):
            refs.append((t["loop"], "tone %s loop" % tid))
        for s in t.get("shots") or []:
            refs.append((s, "tone %s shot" % tid))
    return refs, used_silent


TABLE = re.compile(r'\{\s*TEXT\("\w+"\)\s*,\s*TEXT\("\w+"\)\s*\}')
CALL = re.compile(r'\b(?:PlayEffect|AttachLoop|PlayAt)\(\s*(?:TEXT\()?"([a-z][a-z0-9_]*)"')
WRAPPER = re.compile(r'::(\w+)\(\s*FName\s+\w+')       # a file's own Play(FName Pool, ..) that hands the pool to PlayEffect
LAZY = re.compile(r'LoadPool\(\s*TEXT\("(\w+)"\)')     # a group whose pools a feature loads itself while it runs
ASSIGN = re.compile(r'\b\w*(?:Sound|Pool)\w*\s*=\s*(?:TEXT\()?"([a-z][a-z0-9_]*)"')
ARRAY = re.compile(r'\b\w*(?:Pools|PoolNames|SoundNames|LoopPools)\w*\s*\[[^\]]*\]\s*=\s*\{')
LIT = re.compile(r'(?:TEXT\()?"([a-z][a-z0-9_]*)"')
PATH = re.compile(r'"(/Game/Audio/[^"]+)"')
LAZY_GROUPS = set()
CPP_LOOPS = set()                                      # ids a C++ line hands to AttachLoop
CPP_ALIAS_FILE = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "City", "sound_alias.json")


def cpp_aliases():
    """Content/City/sound_alias.json: {id the code names: the pool that stands in} (ULyudSoundscapeSubsystem::LoadAliases)."""
    try:
        d = json.load(open(CPP_ALIAS_FILE, encoding="utf-8"))
    except (OSError, ValueError):
        return {}
    return {k: v for k, v in d.items() if not k.startswith("_") and isinstance(v, str)}


def loop_of(sid, manifest_loops={}):
    """True / False when the sound's sidecar or audio/sounds.json says whether it loops, None when nothing says."""
    for f in sorted(glob.glob(os.path.join(ROOT, "audio", "sfx", "*", "%s_01.json" % sid))):
        try:
            return bool(json.load(open(f, encoding="utf-8")).get("loop"))
        except (OSError, ValueError):
            pass
    if not manifest_loops:
        for e in json.load(open(os.path.join(ROOT, "audio", "sounds.json"), encoding="utf-8"))["sfx"]:
            manifest_loops[e["id"]] = bool(e.get("loop"))
    return manifest_loops.get(sid)


def path_id(p):
    """The id LoadOrStandIn looks up for a /Game/Audio path: S_cheer_01 -> cheer, MU_festival_2 -> MU_festival."""
    name = p.rsplit("/", 1)[-1].split(".", 1)[0]
    m = re.match(r"(.+)_(\d+)$", name)
    if m:
        name = m.group(1)
    return name[2:] if name.startswith("S_") else name


def scan_cpp():
    """Sound ids in C++ string literals: passed to the soundscape, a Sound/Pool default, a pool-name array; and literal asset paths."""
    ids, paths = [], []
    for f in git_files("unreal/Lyudmilovsk/Source/*.cpp", "unreal/Lyudmilovsk/Source/*.h"):
        rel = f.split("/Source/", 1)[-1]
        try:
            lines = open(os.path.join(ROOT, f), encoding="utf-8", errors="replace").read().splitlines()
        except OSError:
            continue
        in_array = False
        text = "\n".join(lines)
        wrappers = set(WRAPPER.findall(text)) if "PlayEffect" in text or "AttachLoop" in text else set()
        if rel.endswith("Audio/LyudSoundscape.cpp"):
            wrappers.add("Pick")
        call = re.compile(r'\b(?:%s)\(\s*(?:TEXT\()?"([a-z][a-z0-9_]*)"' % "|".join(["PlayEffect", "AttachLoop", "PlayAt"] + sorted(wrappers)))
        LAZY_GROUPS.update(LAZY.findall(text))
        for n, line in enumerate(lines, 1):
            code = line.split("//", 1)[0]
            if TABLE.search(code):
                continue
            where = "%s:%d" % (rel, n)
            found = set(call.findall(code)) | set(ASSIGN.findall(code))
            if ARRAY.search(code):
                in_array = True
            if in_array:
                found |= set(LIT.findall(code))
                if "};" in code:
                    in_array = False
            for s in sorted(found):
                ids.append((s, where))
                if "AttachLoop(" in code:
                    CPP_LOOPS.add(s)
            for p in PATH.findall(code):
                paths.append((p, where))
    return ids, paths


def scan_json():
    """"sound"/"sounds"/"shots"/"loop" strings in tracked data JSON other than the town's content (read through interiors.py)
    and the sound manifests themselves."""
    out = []
    skip = ("audio/", "tools/city/content/", "unreal/Lyudmilovsk/Content/City/interiors.json", "tools/citysim/fixture.json")

    def walk(o, f, path):
        if isinstance(o, dict):
            for k, v in o.items():
                if k in ("sound", "sounds", "shots") or (k == "loop" and isinstance(v, str)):
                    vals = [v] if isinstance(v, str) else (v if isinstance(v, list) else list(v.values()) if isinstance(v, dict) else [])
                    for x in vals:
                        if isinstance(x, str) and re.match(r"^[a-z][a-z0-9_]*$", x):
                            out.append((x, "%s %s" % (f, "/".join(path + [k]))))
                walk(v, f, path + [str(k)])
        elif isinstance(o, list):
            for i, x in enumerate(o):
                walk(x, f, path + [str(i)])

    for f in git_files("*.json"):
        if f.startswith(skip):
            continue
        try:
            walk(json.load(open(os.path.join(ROOT, f), encoding="utf-8")), f, [])
        except (OSError, ValueError):
            continue
    return out


def main():
    show_all = "--all" in sys.argv
    reg = I.sound_registry()
    assets = imported_assets()
    files = {p.replace("unreal/Lyudmilovsk/Content/", "/Game/").rsplit(".", 1)[0] for p in git_files("unreal/Lyudmilovsk/Content/Audio/*")}
    city_refs, used_silent = capture_city()
    alias = I.sound_aliases()
    calias = cpp_aliases()
    cpp_ids, cpp_paths = scan_cpp()
    json_refs = scan_json()
    manifest = {s["id"] for s in json.load(open(os.path.join(ROOT, "audio", "sounds.json"), encoding="utf-8"))["sfx"]}

    def status(sid, aliased):
        if I.playable(reg, sid):
            return reg[sid][1]
        if aliased and sid in alias and I.playable(reg, alias[sid]):
            return "alias"
        if sid in calias and I.playable(reg, calias[sid]):
            return "alias (C++ table)"
        if sid in assets and assets[sid] in LAZY_GROUPS:
            return "lazy"
        return reg[sid][1] if sid in reg else "unpooled"

    rows = collections.OrderedDict()   # id -> {"where": [...], "status": ..}
    for sid, where in city_refs:
        rows.setdefault(sid, {"where": [], "aliased": True})["where"].append(where)
    for sid, where in cpp_ids:
        # a C++ literal in a pool-name array or a Sound field only counts when it looks like a sound the game knows of
        if sid not in reg and sid not in assets and sid not in manifest and sid not in alias and sid not in calias:
            continue
        r = rows.setdefault(sid, {"where": [], "aliased": False})
        r["where"].append("C++ " + where)
        r["cpp"] = True
    for sid, where in json_refs:
        rows.setdefault(sid, {"where": [], "aliased": False})["where"].append(where)

    counts = collections.Counter()
    silent = []
    print("| id | status | asset | used by | where |")
    print("|---|---|---|---|---|")
    for sid in sorted(rows):
        r = rows[sid]
        # the town's alias only reaches the town's data: a C++ literal plays the id itself, or its C++ table stand-in
        st = status(sid, r["aliased"] and not r.get("cpp"))
        if r.get("cpp") and r["aliased"] and st != status(sid, True):
            st += " (C++; the data's uses: %s)" % status(sid, True)
        counts[st.split()[0]] += 1
        asset = "/Game/Audio/%s/S_%s_NN" % (assets[sid], sid) if sid in assets else ("audio/sounds.json" if sid in manifest else "-")
        if st.split()[0] in ("missing", "unpooled"):
            silent.append(sid)
        if st.split()[0] in ("ok", "file", "lazy") and not show_all:
            continue
        w = r["where"]
        if st.startswith("alias (C++"):
            note = " -> " + calias[sid]
            if r["aliased"] and sid in alias and alias[sid] != calias[sid] and I.playable(reg, alias[sid]):
                note += " (the data's uses -> %s)" % alias[sid]
        else:
            note = " -> " + alias[sid] if st.startswith("alias") or "data's uses: alias" in st else ""
        used = "yes" if sid in used_silent else ""
        print("| `%s` | %s%s | %s | %s | %s%s |" % (sid, st, note, asset, used, ", ".join(w[:4]), " +%d" % (len(w) - 4) if len(w) > 4 else ""))
    print()
    bad_paths = []
    stand_ins = 0
    for p, w in cpp_paths:
        if "%" in p or "." not in p or p.rsplit(".", 1)[0] in files:
            continue   # a folder, a pattern, or an asset that is there
        g, name = p.rsplit(".", 1)[0].split("/")[-2:]
        m = re.match(r"S_(\w+)_(\d\d)$", name)
        wav = m and os.path.exists(os.path.join(ROOT, "audio", "sfx", g.lower(), "%s_%s.wav" % (m.group(1), m.group(2))))
        what = "file: the wav is there, not imported" if wav else "missing: no asset, no wav"
        pid = path_id(p)
        if pid in calias and I.playable(reg, calias[pid]):
            # LoadOrStandIn: only where the code loads it through the soundscape (a plain LoadObject has no stand-in)
            what += "; stand-in %s (C++ table %s) where it loads through LoadOrStandIn" % (calias[pid], pid)
            stand_ins += 1
        bad_paths.append((p, w, what))
    print("literal /Game/Audio asset paths: %d, %d point at no imported asset (%d have a C++ table stand-in)%s" % (
        len(cpp_paths), len(bad_paths), stand_ins, "".join("\n  %s (%s) %s" % x for x in bad_paths)))
    # the C++ table itself: every stand-in must be a pool that plays; an id that now plays itself no longer needs one
    bad_alias = ["%s -> %s (not a pool that plays)" % (k, v) for k, v in sorted(calias.items()) if not I.playable(reg, v)]
    # only an imported asset makes a line droppable: an id whose wav is in audio/sfx but not imported yet still plays its
    # stand-in through the table until the Mac imports it (tools/town_sounds.py's ids, docs/sound_backlog.md)
    done_alias = [k for k in sorted(calias) if (k in reg and reg[k][1] == "ok") or k in assets]
    wait_alias = [k for k in sorted(calias) if k not in done_alias and I.playable(reg, k)]
    print("C++ stand-in table (Content/City/sound_alias.json): %d ids, %d bad%s; %d now have a sound of their own%s; %d wait for "
          "the import (a wav, no asset yet: keep the line until then)%s" % (
              len(calias), len(bad_alias), "".join("\n  " + x for x in bad_alias), len(done_alias),
              (": " + " ".join(done_alias) + " (drop them from the table)") if done_alias else "", len(wait_alias),
              (": " + " ".join(wait_alias)) if wait_alias else ""))
    pooled_no_asset = sorted(s for s, (g, st) in reg.items() if st == "missing" and g[0].isupper())
    unused_pool = [s for s in pooled_no_asset if s not in rows]
    print("pools with no sound, referenced by nothing found here: %s" % (" ".join(unused_pool) or "none"))
    print("ids: %d referenced; %s; silent now: %d (%s)" % (
        len(rows), ", ".join("%s %d" % kv for kv in sorted(counts.items())), len(silent), " ".join(silent) or "none"))
    print("(the backlog of sounds to make: docs/sound_backlog.md)")

    # the stand-ins as the game hears them: imported, and a loop for a loop, a one-shot for a one-shot
    pooled = set(reg)
    heard = lambda v: v in assets and (v in pooled or assets[v] in LAZY_GROUPS)
    modes = collections.defaultdict(set)
    for sid, where in city_refs:
        modes[sid].add("loop" if where.endswith(" loop") else "one-shot")
    for sid, where in cpp_ids:
        modes[sid].add("loop" if sid in CPP_LOOPS else "one-shot")
    for p, w in cpp_paths:
        if "%" not in p and "." in p and loop_of(path_id(p)) is not None:
            modes[path_id(p)].add("loop" if loop_of(path_id(p)) else "one-shot")
    clash, unheard = [], []
    for table, pairs in (("Content/City/sound_alias.json", calias), ("talk.json sound_alias", alias)):
        for k, v in sorted(pairs.items()):
            if table.startswith("talk"):
                want = {"loop" if w.endswith(" loop") else "one-shot" for sid, w in city_refs if sid == k}
            else:
                want = modes.get(k, set())
            lv, own = loop_of(v), loop_of(k)
            bad = [m for m in sorted(want) if lv is not None and (m == "loop") != lv]
            # a stand-in of the id's own kind is right even where the content plays that id the wrong way (clock_tick, a
            # loop, as an act's one-shot: listed below as content); one of the callers' kind is right for an id whose own
            # sound is the other kind (ship_creak: only the acts' one-shots reach the soundscape)
            if bad and (own is None or own != lv):
                clash.append("%s: %s -> %s (a %s, used as a %s)" % (table, k, v, "loop" if lv else "one-shot", "/".join(bad)))
            # the town's alias is written into interiors.json and then goes through the C++ table like any id (one step)
            if not heard(v) and not (table.startswith("talk") and (heard(k) or heard(calias.get(v, "")))):
                unheard.append("%s: %s -> %s" % (table, k, v))
    print("stand-ins of the wrong kind (a loop for a one-shot or the reverse): %d%s" % (len(clash), "".join("\n  " + x for x in clash)))
    print("stand-ins with no imported asset (silent until imported): %d%s" % (len(unheard), "".join("\n  " + x for x in unheard)))
    baked = []
    try:
        built = json.load(open(os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "City", "interiors.json"), encoding="utf-8"))
        shots = collections.defaultdict(list)
        for aid, a in sorted(built.get("acts", {}).items()):
            for x in [a.get("sound")] + list(((a.get("game") or {}).get("sounds") or {}).values()):
                if x:
                    shots[x].append("act " + aid)
        for tid, t in sorted(built.get("tones", {}).items()):
            for x in t.get("shots") or []:
                shots[x].append("tone %s shot" % tid)
            if t.get("loop") and loop_of(t["loop"]) is False:
                baked.append("%s: tone %s loop is a one-shot" % (t["loop"], tid))
        for x, w in sorted(shots.items()):
            if loop_of(x):
                baked.append("%s (a loop) played as a one-shot by %d: %s%s" % (x, len(w), ", ".join(w[:4]), " +%d" % (len(w) - 4) if len(w) > 4 else ""))
    except (OSError, ValueError):
        pass
    print("interiors.json one-shots that are loops (content to fix: an act or a tone's shot names a loop): %d%s" % (
        len(baked), "".join("\n  " + x for x in baked)))
    if "--strict" in sys.argv and (clash or baked):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
