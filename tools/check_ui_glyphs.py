#!/usr/bin/env python3
"""Every character the game can print has a glyph in the interface's font (docs/ui.md "Fonts").

The interface draws text with one composite font (unreal/.../Private/UI/LyudFonts.cpp): the engine's Roboto for Latin,
Cyrillic and Greek, and M PLUS 1p (fonts/MPLUS1p-Regular.ttf, -Bold.ttf) for the ranges listed between the
LYUD_FONT_RANGES_BEGIN/END marks there. This reads every string table (Content/Localization/**/strings_{ru,en,ja}.json)
and the non-ASCII text in the C++ source's TEXT("...") literals, and fails when a character
  - falls in M PLUS 1p's ranges but neither M PLUS 1p face has it, or
  - falls outside them and is not in ROBOTO below (the engine's Roboto; its file is not in the repository).
Standard library only (reads the fonts' cmap itself).

  python3 tools/check_ui_glyphs.py            # check
  python3 tools/check_ui_glyphs.py --list     # also print each character outside ASCII and where it goes
"""
import glob
import json
import os
import re
import struct
import sys
import unicodedata

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
SRC = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source", "Lyudmilovsk")
FONTS_CPP = os.path.join(SRC, "Private", "UI", "LyudFonts.cpp")
TABLES = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "Localization")
FACES = [os.path.join(ROOT, "fonts", "MPLUS1p-Regular.ttf"), os.path.join(ROOT, "fonts", "MPLUS1p-Bold.ttf")]

# What the engine's Roboto (Engine/Content/Slate/Fonts/Roboto-*.ttf) is trusted to draw: Latin with its extensions and
# Vietnamese, Greek, Cyrillic, general punctuation, currency (not ₽: the engine's Roboto Regular and Bold lack it), №, ™ and
# a few maths signs. Conservative: a character outside this needs to go to M PLUS 1p (LyudFonts.cpp ranges) or to KNOWN.
ROBOTO = [(0x20, 0x7E), (0xA0, 0x24F), (0x370, 0x3FF), (0x400, 0x4FF), (0x1E00, 0x1EFF), (0x2010, 0x2027),
          (0x2030, 0x205E), (0x20A0, 0x20BC), (0x2116, 0x2116), (0x2122, 0x2122), (0x2212, 0x2212), (0x221E, 0x221E),
          (0x2248, 0x2248), (0x2260, 0x2260), (0x2264, 0x2265)]
# Characters drawn by a font of their own where they are used.
KNOWN = {0x20BD: "₽: only the restaurant's menu card prints it, in the engine's Roboto-Medium (Restaurant/SLyudRestMenu.cpp)"}
SKIP = {0x9, 0xA, 0xD, 0x200B, 0x200C, 0x200D, 0x2060, 0xFE0F, 0xFEFF}


def cmap(path):
    """The Unicode code points a TrueType/OpenType font maps (cmap 3/10 format 12, else 3/1 or 0/x format 4)."""
    data = open(path, "rb").read()
    n = struct.unpack(">H", data[4:6])[0]
    off = None
    for i in range(n):
        tag, _, o, _ = struct.unpack(">4sIII", data[12 + 16 * i:28 + 16 * i])
        if tag == b"cmap":
            off = o
    if off is None:
        raise SystemExit("%s: no cmap" % path)
    count = struct.unpack(">H", data[off + 2:off + 4])[0]
    subs = {}
    for i in range(count):
        pid, eid, so = struct.unpack(">HHI", data[off + 4 + 8 * i:off + 12 + 8 * i])
        subs[(pid, eid)] = off + so
    out = set()
    for key in ((3, 10), (0, 4), (0, 6)):
        if key in subs and struct.unpack(">H", data[subs[key]:subs[key] + 2])[0] == 12:
            s = subs[key]
            groups = struct.unpack(">I", data[s + 12:s + 16])[0]
            for g in range(groups):
                a, b, gid = struct.unpack(">III", data[s + 16 + 12 * g:s + 28 + 12 * g])
                out.update(range(a, b + 1))
            return out
    for key in ((3, 1), (0, 3), (0, 1), (0, 0)):
        if key in subs and struct.unpack(">H", data[subs[key]:subs[key] + 2])[0] == 4:
            s = subs[key]
            segx2 = struct.unpack(">H", data[s + 6:s + 8])[0]
            seg = segx2 // 2
            ends = struct.unpack(">%dH" % seg, data[s + 14:s + 14 + segx2])
            starts = struct.unpack(">%dH" % seg, data[s + 16 + segx2:s + 16 + 2 * segx2])
            deltas = struct.unpack(">%dh" % seg, data[s + 16 + 2 * segx2:s + 16 + 3 * segx2])
            ro_at = s + 16 + 3 * segx2
            ros = struct.unpack(">%dH" % seg, data[ro_at:ro_at + segx2])
            for i in range(seg):
                for c in range(starts[i], ends[i] + 1):
                    if c == 0xFFFF:
                        continue
                    if ros[i] == 0:
                        gid = (c + deltas[i]) & 0xFFFF
                    else:
                        at = ro_at + 2 * i + ros[i] + 2 * (c - starts[i])
                        gid = struct.unpack(">H", data[at:at + 2])[0]
                        if gid:
                            gid = (gid + deltas[i]) & 0xFFFF
                    if gid:
                        out.add(c)
            return out
    raise SystemExit("%s: no Unicode cmap this script reads" % path)


def font_ranges():
    text = open(FONTS_CPP, encoding="utf-8").read()
    m = re.search(r"LYUD_FONT_RANGES_BEGIN(.*?)LYUD_FONT_RANGES_END", text, re.S)
    if not m:
        raise SystemExit("%s: no LYUD_FONT_RANGES_BEGIN/END block" % FONTS_CPP)
    ranges = [(int(a, 16), int(b, 16)) for a, b in re.findall(r"\{\s*0x([0-9A-Fa-f]+)\s*,\s*0x([0-9A-Fa-f]+)\s*\}", m.group(1))]
    if not ranges:
        raise SystemExit("%s: the ranges block is empty" % FONTS_CPP)
    return ranges


def inside(c, ranges):
    return any(a <= c <= b for a, b in ranges)


def gather():
    """{code point: [where, ...]} for every character in the tables and the source's TEXT literals."""
    seen = {}
    for path in sorted(glob.glob(os.path.join(TABLES, "**", "strings_*.json"), recursive=True)):
        rel = os.path.relpath(path, ROOT)
        for key, value in json.load(open(path, encoding="utf-8")).items():
            if not isinstance(value, str):
                continue
            for ch in value:
                c = ord(ch)
                if c > 0x7E and c not in SKIP:
                    w = seen.setdefault(c, [])
                    if len(w) < 3:
                        w.append("%s %s" % (rel, key))
    # TEXT("...") and TEXT('x'), with their escapes (\u25B8, \x2605) read as the characters they make
    lit = re.compile(r'TEXT\(\s*(?:"((?:[^"\\]|\\.)*)"|\'((?:[^\'\\]|\\.)+)\')\s*\)')
    esc = re.compile(r'\\(?:u([0-9A-Fa-f]{4})|U([0-9A-Fa-f]{8})|x([0-9A-Fa-f]{1,8}))')
    for path in sorted(glob.glob(os.path.join(SRC, "**", "*.*"), recursive=True)):
        if not path.endswith((".cpp", ".h")):
            continue
        text = open(path, encoding="utf-8", errors="replace").read()
        if all(ord(ch) < 0x80 for ch in text) and not esc.search(text):
            continue
        rel = os.path.relpath(path, ROOT)
        for m in lit.finditer(text):
            body = m.group(1) if m.group(1) is not None else m.group(2)
            body = esc.sub(lambda e: chr(min(int(next(g for g in e.groups() if g), 16), 0x10FFFF)), body)
            for ch in body:
                c = ord(ch)
                if c > 0x7E and c not in SKIP:
                    w = seen.setdefault(c, [])
                    if len(w) < 3:
                        w.append("%s:%d" % (rel, text.count("\n", 0, m.start()) + 1))
    return seen


def main():
    listing = "--list" in sys.argv
    ranges = font_ranges()
    faces = [cmap(p) for p in FACES]
    seen = gather()
    problems, routed, roboto, known = [], 0, 0, 0
    for c in sorted(seen):
        name = unicodedata.name(chr(c), "U+%04X" % c)
        if inside(c, ranges):
            missing = [os.path.basename(p) for p, f in zip(FACES, faces) if c not in f]
            if missing:
                problems.append("%s %s (U+%04X): not in %s; used in %s" % (chr(c), name, c, ", ".join(missing), "; ".join(seen[c])))
            routed += 1
            where = "M PLUS 1p"
        elif inside(c, ROBOTO):
            roboto += 1
            where = "Roboto"
        elif c in KNOWN:
            known += 1
            where = "known: " + KNOWN[c]
        else:
            problems.append("%s %s (U+%04X): Roboto may not have it and LyudFonts.cpp does not send it to M PLUS 1p; used in %s"
                            % (chr(c), name, c, "; ".join(seen[c])))
            where = "?"
        if listing and c >= 0x80:
            print("U+%04X %s  %-40s -> %s" % (c, chr(c), name[:40], where))
    for p in problems:
        print("PROBLEM " + p)
    print("check_ui_glyphs: %d characters outside ASCII (%d M PLUS 1p, %d Roboto, %d known), %d problems"
          % (len(seen), routed, roboto, known, len(problems)))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
