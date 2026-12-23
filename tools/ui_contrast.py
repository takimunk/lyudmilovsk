#!/usr/bin/env python3
"""Is the text dark or light enough on its panel? (docs/audits/screens_1223.md)

WCAG 2 contrast of the text colours of the most-opened screens on the panels they are drawn on. The colours are read from
LyudUIStyle.h (LyudUI::...) and LyudDiaryStyle.h (LyudDiary::...); the few screen-local ones (the talk panel's, the
restaurant card's) are listed below with their source. FLinearColor is linear: Slate turns it into sRGB for the screen and
blends a translucent colour over what is under it in sRGB (gamma) space, as modelled here. A translucent panel over the
world is measured over the worst world behind it: black for dark text, white (snow, a lit sky) for light text.

  python3 tools/ui_contrast.py          every pair, worst first; exit 1 if a body pair is under 4.5 or a large one under 3
  python3 tools/ui_contrast.py --all    also the pairs that pass

Body text: under 18 pt (14 pt bold) at the size the player sees, 4.5:1; large: at least that, 3:1. "secondary" (a label or
a date next to darker text that says the same thing) is held to 3:1, "inactive" (a step or quest done, struck) is shown and
not marked, as WCAG leaves inactive text out. The diary's sizes are design units
of a spread drawn ~0.76 of its size (84 % of the screen's height over 1188), so a hand of 30 is ~23 Slate pt.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
UI = os.path.join(ROOT, "unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/UI")


def read_colours(path, ns):
    out = {}
    with open(path, encoding="utf-8") as f:
        for m in re.finditer(r"inline const FLinearColor (\w+)\(([^)]*)\)", f.read()):
            v = [float(x.strip().rstrip("f")) for x in m.group(2).split(",")]
            out[ns + "::" + m.group(1)] = tuple(v + [1.0] * (4 - len(v)))
    return out


C = {}
C.update(read_colours(os.path.join(UI, "LyudUIStyle.h"), "LyudUI"))
C.update(read_colours(os.path.join(UI, "LyudDiaryStyle.h"), "LyudDiary"))
# screen-local colours (where they are defined)
C.update({
    "talk.Paper": (0.96, 0.94, 0.9, 1.0),          # NpcDialogue.cpp NpcDialoguePaper (the line)
    "talk.Warm": (1.0, 0.78, 0.45, 1.0),           # NpcDialogue.cpp NpcDialogueWarm (speaker)
    "rest.Ink": (0.11, 0.07, 0.04, 1.0),           # Restaurant/SLyudRestMenu.cpp
    "rest.InkSoft": (0.17, 0.12, 0.08, 1.0),
    "rest.Amber": (0.72, 0.36, 0.04, 1.0),
    "rest.AmberDeep": (0.42, 0.17, 0.02, 1.0),
    "rest.Warn": (0.45, 0.06, 0.03, 1.0),
    "bubble.Ink": (0.97, 0.95, 0.91, 1.0),         # People/TownTalk.cpp BubbleInk
    "bubble.Name": (1.0, 0.78, 0.45, 1.0),         # BubbleNameInk
})

WHITE = (1.0, 1.0, 1.0, 1.0)
BLACK = (0.0, 0.0, 0.0, 1.0)
# tools/ui_diary_paper.py PAPER (243, 237, 221) in linear, darkened a little for the yellower edges and the dot grid
PAPER_TEX = (0.87, 0.82, 0.70, 1.0)

# panels: (name, colour, what is behind it)
PANELS = {
    "LyudUI::PanelBrush": (C["LyudUI::Panel"], "world"),
    "LyudUI::CellBrush": (C["LyudUI::Cell"], None),
    "LyudUI::CellBrush(selected)": ((0.2, 0.13, 0.06, 1.0), None),
    "LyudUI::Button hovered": ((0.22, 0.15, 0.07, 1.0), None),
    "LyudUI::KeyCapBrush": ((0.13, 0.1, 0.065, 1.0), "world"),
    "talk panel (0.88)": ((0.02, 0.017, 0.014, 0.88), "world"),
    "LyudUI::HudBrush": ((0.02, 0.017, 0.014, 0.72), "world"),
    "town bubble (0.74)": ((0.02, 0.02, 0.025, 0.74), "world"),
    "name plate shade (0.62)": ((0.0, 0.0, 0.0, 0.62), "world"),
    "diary paper (texture)": (PAPER_TEX, None),
    "restaurant card paper": (PAPER_TEX, None),          # SLyudRestMenu: the diary's right page
    "LyudUI::Button disabled": ((0.05, 0.045, 0.04, 1.0), None),
}

# (screen, text colour, panel, size the player sees in Slate pt, bold)
PAIRS = [
    ("shop: title", "LyudUI::Bright", "LyudUI::PanelBrush", 26, True),
    ("shop: money", "LyudUI::Text", "LyudUI::PanelBrush", 18, False),
    ("shop: row name", "LyudUI::Bright", "LyudUI::CellBrush", 19, True),
    ("shop: row description", "LyudUI::Body", "LyudUI::CellBrush", 14, False),
    ("shop: row price", "LyudUI::Text", "LyudUI::CellBrush", 18, False),
    ("shop: selected row description", "LyudUI::Body", "LyudUI::CellBrush(selected)", 14, False),
    ("shop: bought line", "LyudUI::Good", "LyudUI::PanelBrush", 18, False),
    ("shop: keys line", "LyudUI::Dim", "LyudUI::PanelBrush", 14, False),
    ("shop: price he can't pay", "LyudUI::Bad", "LyudUI::CellBrush", 18, False),
    ("shop: 'buy' he can't pay", "LyudUI::Faint", "LyudUI::Button disabled", 18, False),
    ("shop / menus: faint note", "LyudUI::Faint", "LyudUI::PanelBrush", 14, False),
    ("button: hovered label", "LyudUI::Bright", "LyudUI::Button hovered", 18, False),
    ("talk: line", "talk.Paper", "talk panel (0.88)", 18, False),
    ("talk: speaker", "talk.Warm", "talk panel (0.88)", 16, True),
    ("talk: hero speaker", "LyudUI::Dim", "talk panel (0.88)", 16, True),
    ("talk: '2 / 5' count", "LyudUI::Dim", "talk panel (0.88)", 12, False),
    ("talk: 'next' words", "LyudUI::Body", "talk panel (0.88)", 13, False),
    ("talk: key cap", "LyudUI::Text", "LyudUI::KeyCapBrush", 12, True),
    ("HUD: body", "LyudUI::Body", "LyudUI::HudBrush", 14, False),
    ("HUD: quest box, a step done", "LyudUI::Faint", "LyudUI::HudBrush", 14, False, "inactive"),
    ("name plate: role", "talk.Paper@0.92", "name plate shade (0.62)", 12, False),
    ("town bubble: line", "bubble.Ink", "town bubble (0.74)", 13, False),
    ("town bubble: name", "bubble.Name", "town bubble (0.74)", 12, True),
    ("diary: ink", "LyudDiary::Ink", "diary paper (texture)", 23, False),
    ("diary: soft ink", "LyudDiary::InkSoft", "diary paper (texture)", 18, True),
    ("diary: pencil (notes, steps, descriptions)", "LyudDiary::Pencil", "diary paper (texture)", 18, False),
    ("diary: faint pencil, empty pages (26-30 units)", "LyudDiary::PencilFaint", "diary paper (texture)", 21, False),
    ("diary: faint pencil, slot names and dates", "LyudDiary::PencilFaint", "diary paper (texture)", 17, False, "secondary"),
    ("diary: faint pencil, a quest done (struck)", "LyudDiary::PencilFaint", "diary paper (texture)", 24, False, "inactive"),
    ("diary: hints (map, birds, friends: pencil)", "LyudDiary::Pencil", "diary paper (texture)", 17, False),
    ("diary / map: red", "LyudDiary::Red", "diary paper (texture)", 18, False),
    ("diary: green", "LyudDiary::Green", "diary paper (texture)", 17, False),
    ("restaurant: ink", "rest.Ink", "restaurant card paper", 17, False),
    ("restaurant: soft ink", "rest.InkSoft", "restaurant card paper", 13, False),
    ("restaurant: amber price", "rest.AmberDeep", "restaurant card paper", 15, True),
    ("restaurant: warning", "rest.Warn", "restaurant card paper", 14, False),
]


def to_srgb(c):
    return 12.92 * c if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055


def to_lin(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def over(top, under):
    """top (linear, with alpha) over an opaque under, blended in sRGB; the result is linear and opaque."""
    a = top[3]
    return tuple(to_lin(a * to_srgb(t) + (1 - a) * to_srgb(u)) for t, u in zip(top[:3], under[:3])) + (1.0,)


def lum(c):
    return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]


def ratio(a, b):
    la, lb = lum(a), lum(b)
    return (max(la, lb) + 0.05) / (min(la, lb) + 0.05)


def colour(name):
    if "@" in name:
        base, a = name.split("@")
        c = C[base]
        return c[:3] + (c[3] * float(a),)
    return C[name]


def main():
    show_all = "--all" in sys.argv
    rows = []
    for entry in PAIRS:
        screen, text, panel, size, bold = entry[:5]
        kind = entry[5] if len(entry) > 5 else ""
        pc, behind = PANELS[panel]
        tc = colour(text)
        worst = None
        for bg in ([BLACK, WHITE] if behind == "world" else [WHITE]):
            p = over(pc, bg) if pc[3] < 1 else pc
            t = over(tc, p) if tc[3] < 1 else tc
            r = ratio(t, p)
            worst = r if worst is None else min(worst, r)
        large = size >= 18 or (bold and size >= 14)
        need = 0.0 if kind == "inactive" else 3.0 if large or kind == "secondary" else 4.5
        rows.append((worst / need if need else 99.0, screen, text, panel, size, worst, need))
    rows.sort()
    bad = 0
    for _, screen, text, panel, size, r, need in rows:
        ok = r >= need
        bad += 0 if ok else 1
        if show_all or not ok:
            print("%-5s %5.2f:1 (%s)  %-48s %s on %s, %d pt" % ("ok" if ok else "LOW", r, "needs %.1f" % need if need else "inactive ", screen, text, panel, size))
    print("%d pairs, %d under the mark" % (len(rows), bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
