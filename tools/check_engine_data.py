#!/usr/bin/env python3
"""Cheap checks of rules the engine code and its data must keep, where the engine itself cannot be built (the cloud has no
Unreal). Each guards a bug found in the engine on the Mac (2026-12-11) so it does not come back:

  poses     ANpcBody::Drive called with a seated clip (Sit, Read, Eat, Computer; Work is the clerk's seated typing) and a
            seat height of literally 0: the body sits on the air (the restaurant's cook at the range, the station hall's
            readers at the paper rack). Also: every station hall seat has a seat's height, every stand none.
  radios    an interior's act taken for a broadcast radio only through a wildcard of City/music.json roles.radio
            ("*_radio") and not named in roles.radio or roles.auto_on must be a machine: the radio club's note was switched
            on as a radio.
  vest      the life jacket is worn in a slot of its own (Vest), not over the coat's (Outer); every slot has its name key.

  python3 tools/check_engine_data.py        exit 1 on a problem
"""
import fnmatch
import glob
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source", "Lyudmilovsk")
CONTENT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content")
problems = []


def bad(what):
    problems.append(what)
    print("PROBLEM", what)


def args_of(text, start):
    """The top-level arguments of the call whose '(' is at start, and where it ends."""
    depth, cur, out, i = 0, [], [], start
    while i < len(text):
        c = text[i]
        if c in "([{":
            depth += 1
            if depth > 1:
                cur.append(c)
        elif c in ")]}":
            depth -= 1
            if depth == 0:
                out.append("".join(cur).strip())
                return out, i
            cur.append(c)
        elif c == "," and depth == 1:
            out.append("".join(cur).strip())
            cur = []
        else:
            cur.append(c)
        i += 1
    return out, i


SEATED = re.compile(r"EPersonPose::(Sit|Read|Eat|Computer|Work)\b")
ZERO = re.compile(r"^0(\.0*)?f?$")


def check_poses():
    calls = 0
    for base, _, files in os.walk(SRC):
        for name in files:
            if not name.endswith(".cpp"):
                continue
            path = os.path.join(base, name)
            text = open(path, encoding="utf-8", errors="replace").read()
            for m in re.finditer(r"(->|\.)Drive\(", text):
                args, _ = args_of(text, m.end() - 1)
                if len(args) != 8:
                    continue        # not ANpcBody::Drive (Location, Yaw, Pose, Transit, Speed, SeatHeight, Dt, bSnap)
                calls += 1
                pose, seat = args[2], args[5]
                if SEATED.search(pose) and ZERO.match(seat):
                    line = text.count("\n", 0, m.start()) + 1
                    bad("%s:%d: Drive(%s) at seat height %s: a seated clip with no seat under it (sits on the air)"
                        % (os.path.relpath(path, ROOT), line, pose, seat))
    if calls < 10:
        bad("only %d ANpcBody::Drive calls found: the check no longer sees them" % calls)
    halls = json.load(open(os.path.join(CONTENT, "Transport", "halls.json"), encoding="utf-8"))
    for key, hall in halls.items():
        if key.startswith("_"):
            continue
        for i, s in enumerate(hall.get("seats", [])):
            if "height" in s and not 20.0 <= float(s["height"]) <= 130.0:
                bad("Transport/halls.json %s seat %d: height %s cm is not a seat's" % (key, i, s["height"]))
        for i, s in enumerate(hall.get("stands", [])):
            if float(s.get("height", 0.0)) > 0.0:
                bad("Transport/halls.json %s stand %d has a seat height: a standing place sits" % (key, i))
    return calls


def check_radios():
    roles = json.load(open(os.path.join(CONTENT, "City", "music.json"), encoding="utf-8"))["roles"]

    def matches(role, act, wild=None):
        for g in roles.get(role, []):
            is_wild = any(ch in g for ch in "*?[")
            if wild is not None and is_wild != wild:
                continue
            if fnmatch.fnmatchcase(act, g):
                return True
        return False

    acts = {}

    def walk(o):
        if isinstance(o, dict):
            if isinstance(o.get("act"), str):
                acts.setdefault(o["act"], set()).add((o.get("kind"), o.get("id")))
            for v in o.values():
                walk(v)
        elif isinstance(o, list):
            for x in o:
                walk(x)

    walk(json.load(open(os.path.join(CONTENT, "City", "interiors.json"), encoding="utf-8")))
    radios = 0
    for act, where in sorted(acts.items()):
        a = act.split("@")[0]
        if any(matches(r, a) for r in ("request", "jukebox", "player")):
            continue
        if not matches("radio", a) or matches("not_radio", a):
            continue
        radios += 1
        kinds = {k for k, _ in where}
        named = matches("radio", a, wild=False) or matches("auto_on", a, wild=False)
        if not named and kinds != {"machine"}:
            bad("City/music.json: act %s (%s) is a radio only by a wildcard of roles.radio but is a %s, not a machine: "
                "add it to roles.not_radio, or to roles.radio by name if it is one" % (act, ", ".join(sorted(i for _, i in where if i)), "/".join(sorted(k or "?" for k in kinds))))
    if radios < 20:
        bad("only %d radios among the interiors' acts: the check no longer sees them" % radios)
    return radios


def check_vest():
    inv = open(os.path.join(SRC, "Private", "LyudInventory.cpp"), encoding="utf-8").read()
    head = open(os.path.join(SRC, "Public", "LyudInventory.h"), encoding="utf-8").read()
    if not re.search(r'Wear\(TEXT\("life_jacket"\),\s*ELyudEquipSlot::Vest\)', inv):
        bad("LyudInventory.cpp: the life jacket is not worn in its own Vest slot (over the coat it took the coat off)")
    m = re.search(r"enum class ELyudEquipSlot[^{]*\{(.*?)\};", head, re.S)
    slots = [re.sub(r"=.*", "", x).strip() for x in re.sub(r"/\*.*?\*/|//[^\n]*", "", m.group(1), flags=re.S).split(",")] if m else []
    slots = [s for s in slots if s]
    k = re.search(r"SlotName\(ELyudEquipSlot Slot\)\s*\{\s*static const TCHAR\* Keys\[\] = \{(.*?)\};", inv, re.S)
    keys = re.findall(r'TEXT\("(\w+)"\)', k.group(1)) if k else []
    if not slots or len(keys) != len(slots):
        bad("LyudInventory.cpp SlotName: %d name keys for the %d slots of ELyudEquipSlot (%s)" % (len(keys), len(slots), ", ".join(slots)))
    else:
        for i, s in enumerate(slots):
            if keys[i] != s.lower():
                bad("LyudInventory.cpp SlotName: slot %s is named ui.slot.%s" % (s, keys[i]))
    for lang in ("ru", "en", "ja"):
        table = json.load(open(os.path.join(CONTENT, "Localization", "strings_%s.json" % lang), encoding="utf-8"))
        for key in keys[1:]:
            if "ui.slot." + key not in table:
                bad("Localization/strings_%s.json has no ui.slot.%s" % (lang, key))
    return len(slots)


def check_leave_key():
    """Every page or scene that closes on Esc reads "leave" through LyudLeave (UI/LyudLeaveKey.h): Esc, the gamepad's B and
    Android's Back, so the three always do the same. A raw Esc poll here would leave B and Back doing nothing on it."""
    n = 0
    for path in glob.glob(os.path.join(SRC, "**", "*.cpp"), recursive=True):
        rel = os.path.relpath(path, SRC)
        text = open(path, encoding="utf-8", errors="replace").read()
        n += text.count("LyudLeave::")
        for m in re.finditer(r"WasInputKeyJustPressed\(\s*EKeys::Escape\s*\)|Pressed\(\s*EKeys::Escape\s*\)", text):
            bad("%s:%d: polls Esc alone; use LyudLeave::Pressed(PC) (Esc, B, Back)" % (rel, text.count("\n", 0, m.start()) + 1))
    return n


def main():
    calls = check_poses()
    radios = check_radios()
    slots = check_vest()
    leaves = check_leave_key()
    print("%d Drive calls, %d radios, %d equip slots, %d leave-key reads: %s" % (calls, radios, slots, leaves, "all ok" if not problems else "%d problems" % len(problems)))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
