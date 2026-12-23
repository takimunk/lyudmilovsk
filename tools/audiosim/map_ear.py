#!/usr/bin/env python3
"""The map by ear (tools/audiosim/run.sh map; docs/audits/sound_places_1223.md): every place the game has data for, what
it sounds like by day, at night and in the rain, from the data the game reads, and what is wrong with it.

    python3 tools/audiosim/map_ear.py              the working tree
    python3 tools/audiosim/map_ear.py --rev HEAD   the data and code as committed at a revision (before / after)
    python3 tools/audiosim/map_ear.py --brief      the findings only

What it reads: the room tones (Content/City/interiors.json "tones", "plot_tones"; the hero's places and the town's
rooms), the city plan (each plot's kind and building, the promenade units' variants, Content/City/city_plan.json), the
stand-ins (Content/City/sound_alias.json), the committed takes (audio/sfx/<group>/<id>_NN.wav and their sidecars: a
loop's length, its LUFS), the level trims (Content/City/sound_gain.json), and every AttachLoop in the C++ sources (which
loop, whether it starts at a random point of its take: the Vary argument).

What it reports:
  SILENT   a room with things in it and no tone at all (only the weather through the walls), or a tone with no sound
  LOOP     a room whose only sound is one loop shorter than 30 s with nothing over it (heard round every few seconds)
  ALIKE    two kinds of place with the same signature (the same loop and the same one-shots): walk from one to the other
           and nothing changes; and the beds (loops) most shared between kinds of place
  STEP     a loop started by several things at once (a field of vents, the vending machines) from its take's first
           second at one pitch: in step, one loop heard twice; and a room tone started at its loop's first second
"""
import argparse
import collections
import json
import math
import os
import re
import subprocess
import sys
import wave

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
SRC = "unreal/Lyudmilovsk/Source/Lyudmilovsk"
CONTENT = "unreal/Lyudmilovsk/Content"
LOOP_SHORT_S = 30.0


def read(rel, rev):
    if rev:
        try:
            return subprocess.run(["git", "-C", ROOT, "show", "%s:%s" % (rev, rel)], check=True, capture_output=True).stdout.decode("utf-8")
        except subprocess.CalledProcessError:
            return None
    p = os.path.join(ROOT, rel)
    return open(p, encoding="utf-8").read() if os.path.exists(p) else None


def sources(rev):
    if rev:
        names = subprocess.run(["git", "-C", ROOT, "ls-tree", "-r", "--name-only", rev, SRC], check=True, capture_output=True).stdout.decode().split()
    else:
        names = []
        for d, _, fs in os.walk(os.path.join(ROOT, SRC)):
            names += [os.path.relpath(os.path.join(d, f), ROOT) for f in fs]
    return [n for n in names if n.endswith(".cpp")]


def take_info():
    """{pool id: (seconds, loop, lufs or None)} of the committed first takes."""
    out = {}
    sfx = os.path.join(ROOT, "audio", "sfx")
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    try:
        import audio_levels  # noqa: E402  (BS.1770-style loudness of a wav)
    except Exception:
        audio_levels = None
    for group in sorted(os.listdir(sfx)):
        gd = os.path.join(sfx, group)
        if not os.path.isdir(gd):
            continue
        for f in sorted(os.listdir(gd)):
            m = re.match(r"(.+)_01\.wav$", f)
            if not m:
                continue
            sid = m.group(1)
            side = os.path.join(gd, f)[:-4] + ".json"
            path = audio_levels.lfs_object_path(os.path.join(gd, f)) if audio_levels else os.path.join(gd, f)
            if not path:
                continue      # an LFS pointer whose object is not here
            try:
                with wave.open(path) as w:
                    secs = w.getnframes() / float(w.getframerate())
            except (wave.Error, EOFError):
                continue
            loop = False
            if os.path.exists(side):
                try:
                    loop = bool(json.load(open(side, encoding="utf-8")).get("loop"))
                except ValueError:
                    pass
            lufs = None
            if audio_levels:
                try:
                    x, rate = audio_levels.read_wav(path)
                    lufs = audio_levels.loudness(x, rate)
                except Exception:
                    lufs = None
            out[sid] = (secs, loop, lufs)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rev", default="")
    ap.add_argument("--brief", action="store_true")
    a = ap.parse_args()
    rev = a.rev
    inter = json.loads(read(CONTENT + "/City/interiors.json", rev))
    plan = json.loads(read(CONTENT + "/City/city_plan.json", rev))
    alias = {k: v for k, v in json.loads(read(CONTENT + "/City/sound_alias.json", rev) or "{}").items() if not k.startswith("_")}
    gains = json.loads(read(CONTENT + "/City/sound_gain.json", rev) or "{}").get("gains", {})
    takes = take_info()
    tones = inter["tones"]
    plot_tones = inter["plot_tones"]

    def sound(sid):
        """As the game plays it: itself when it has a take, else its stand-in."""
        if sid in takes:
            return sid
        return alias.get(sid, sid)

    def loop_db(t):
        sid = sound(t.get("loop", ""))
        info = takes.get(sid)
        if not info or info[2] is None:
            return None
        trim = gains.get(sid, 0.0) if isinstance(gains.get(sid, 0.0), (int, float)) else 0.0
        return info[2] + trim + 20.0 * math.log10(max(t.get("volume", 0.3), 1e-4))

    # what each plot is
    kinds = {}
    for p in plan["plots"]:
        # a kind of place by what it is for (the town's blocks of flats are one kind, whatever their architecture)
        kinds[p["id"]] = p["kind"] if p["kind"] == "residential" else "%s/%s" % (p["kind"], p.get("building") or "-")
    for u in plan.get("promenade_units", []):
        kinds[u["id"]] = "unit/%s" % u.get("variant", u["kind"])
    for d in plan.get("wall_dwellings", []):
        kinds[d["id"]] = "wall_flat"
    things = collections.Counter(t.get("plot") for t in inter["things"])

    def sig(tid):
        t = tones.get(tid)
        if not t:
            return None
        return (sound(t.get("loop", "")), tuple(sorted(set(sound(x) for x in t.get("shots", [])))))

    def conditions(tid):
        """day / night / rain / shut: the tone heard."""
        t = tones.get(tid, {})
        return {"day": tid, "night": t.get("night", tid), "rain": (t.get("weather") or {}).get("rain", tid), "shut": t.get("closed")}

    def describe(tid):
        if not tid:
            return "silence (the weather through the walls)"
        t = tones[tid]
        loop = sound(t.get("loop", ""))
        parts = []
        if loop:
            info = takes.get(loop)
            lv = loop_db(t)
            parts.append("%s %s%s" % (loop, "%.0f s" % info[0] if info else "no take", ", %.1f LUFS" % lv if lv is not None else ""))
        if t.get("shots"):
            sh = collections.Counter(sound(x) for x in t["shots"])
            ev = t.get("every", [12, 30])
            parts.append("+ %s every %g..%g s" % (", ".join("%s%s" % (k, " x%d" % n if n > 1 else "") for k, n in sh.items()), ev[0], ev[1]))
        return "%s: %s" % (tid, " ".join(parts) if parts else "nothing")

    rows = []
    silent, loop_only = [], []
    for plot, n in sorted(things.items(), key=lambda x: str(x[0])):
        if not plot or n < 10 or plot == "P-HOME":
            continue      # a street machine, a stall, the hero's room (SetPlace: the club behind the wall)
        tid = plot_tones.get(plot)
        kind = kinds.get(plot, "?")
        if not tid:
            silent.append((plot, kind, n))
            rows.append((plot, kind, {"day": None, "night": None, "rain": None, "shut": None}))
            continue
        c = conditions(tid)
        rows.append((plot, kind, c))
        seen = set()
        for cond in ("day", "night", "rain"):
            if c[cond] in seen:
                continue
            seen.add(c[cond])
            t = tones.get(c[cond], {})
            loop = sound(t.get("loop", ""))
            info = takes.get(loop)
            if loop and not t.get("shots") and info and info[0] < LOOP_SHORT_S:
                loop_only.append((plot, kind, cond, c[cond], loop, info[0]))

    # the signatures: which kinds of place share one
    by_sig = collections.defaultdict(set)
    by_loop = collections.defaultdict(set)
    for plot, kind, c in rows:
        for cond in ("day", "rain"):
            s = sig(c[cond])
            if s:
                by_sig[s].add(kind)
                if s[0]:
                    by_loop[s[0]].add(kind)
    alike = sorted(((s, k) for s, k in by_sig.items() if len(k) > 1), key=lambda x: -len(x[1]))

    # loops in the code: AttachLoop(pool, parent, volume, close, fade, vary)
    step = []
    def calls(text):
        """The argument lists of every AttachLoop( ... ) call, split at the top level's commas."""
        for m in re.finditer(r"AttachLoop\(", text):
            depth, k, args, cur = 1, m.end(), [], ""
            while k < len(text) and depth:
                ch = text[k]
                depth += 1 if ch in "([" else (-1 if ch in ")]" else 0)
                if depth == 1 and ch == ",":
                    args.append(cur.strip())
                    cur = ""
                elif depth:
                    cur += ch
                k += 1
            args.append(cur.strip())
            yield args

    for rel in sources(rev):
        if rel.endswith("Private/Audio/LyudSoundscape.cpp"):
            continue      # AttachLoop itself, and the crowds' loops (faded in from a random point by DriveCrowd)
        text = read(rel, rev) or ""
        for args in calls(text):
            if len(args) < 2:
                continue
            pool = re.sub(r'^(?:TEXT|FName)\((?:TEXT\()?"?([^")]+)"?\)?\)$', r"\1", args[0])
            vary = len(args) >= 6 and not re.match(r"0(\.0*)?f?$", args[5])
            step.append((os.path.basename(rel), pool, vary))
    tone_start = None
    cthings = read(SRC + "/Private/City/LyudCityThings.cpp", rev) or ""
    tone_start = "LoopStart(" in cthings

    print("The map by ear%s: %d rooms with things, %d tones" % (" at " + rev if rev else "", len(rows), len(tones)))
    print("")
    print("SILENT (no tone: only the weather through the walls): %d" % len(silent))
    for plot, kind, n in silent:
        print("  %-14s %-28s %3d things" % (plot, kind, n))
    print("")
    print("LOOP (one loop under %d s, nothing over it): %d place-tones" % (LOOP_SHORT_S, len(loop_only)))
    for plot, kind, cond, tid, loop, secs in loop_only:
        print("  %-14s %-28s %-5s %-16s %s %.1f s (round %d times in 5 min)" % (plot, kind, cond, tid, loop, secs, int(300 / secs)))
    print("")
    print("ALIKE (one signature, several kinds of place): %d signatures" % len(alike))
    for s, k in alike:
        print("  %s + [%s]: %s" % (s[0] or "-", ", ".join(s[1]), ", ".join(sorted(k))))
    print("  beds shared most: " + "; ".join("%s %d kinds" % (l, len(k)) for l, k in sorted(by_loop.items(), key=lambda x: -len(x[1]))[:6]))
    print("")
    many = collections.Counter(p for _, p, _ in step)
    fixed = [(f, p) for f, p, v in step if not v and many[p] > 0]
    print("STEP (loops started from the take's first second at pitch 1: fine for a thing of its own, in step where many things share the take): %d of %d AttachLoop calls; room tones from a random point: %s"
          % (len(fixed), len(step), "yes" if tone_start else "no"))
    if not a.brief:
        for f, p, v in sorted(step):
            print("  %-28s %-28s %s" % (f, p, "any point, own pitch" if v else "first second"))
        print("")
        print("By place (day | night | rain | shut):")
        for plot, kind, c in rows:
            print("  %-14s %-28s" % (plot, kind))
            for cond in ("day", "night", "rain", "shut"):
                if cond != "day" and c[cond] == c["day"] and cond != "shut":
                    continue
                if cond == "shut" and not c["day"]:
                    continue
                print("      %-5s %s" % (cond, describe(c[cond])))
    print("")
    print("summary: silent %d, loop-only %d, alike signatures %d (kinds sharing them %d), in-step loops %d, room tones from a random point %s"
          % (len(silent), len(loop_only), len(alike), sum(len(k) for _, k in alike), len(fixed), "yes" if tone_start else "no"))


if __name__ == "__main__":
    main()
