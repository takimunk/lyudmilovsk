#!/usr/bin/env python3
"""Do the words fit their boxes? (docs/audits/ui_polish_1222.md, Round 2 "Text fit")

For the fixed-width, non-wrapping (or few-line) text of the screens listed in WIDGETS, measures the longest string of
each language for the keys the widget shows and says whether it fits. An estimate: the UI's Roboto (and the engine's
CJK fallback) are not in the repo, so Latin and Cyrillic are measured in DejaVu Sans scaled to Roboto's narrower advance
and Japanese in M PLUS 1p (fonts/, full-width like the fallback); the diary's hands are measured in their own faces
(fonts/Caveat, fonts/Yomogi, at the sizes LyudDiary::Hand gives them). Slate font sizes are points at 96 dpi.

  python3 tools/ui_text_fit.py            # every widget, the ones that do not fit first
  python3 tools/ui_text_fit.py --all      # also list the longest string of each widget that fits

Needs Pillow. Placeholders are filled with typical values ({0} -> a 2-digit number or a place name).
"""
import glob
import json
import os
import re
import sys

from PIL import ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOC = os.path.join(ROOT, "unreal/Lyudmilovsk/Content/Localization")
DEJAVU = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
DEJAVU_BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
ROBOTO_OVER_DEJAVU = 0.9   # Roboto's advance is about 10% narrower than DejaVu Sans's
PX = 96.0 / 72.0

# (screen, face, size, bold, width in Slate units, lines allowed, key pattern)
# face: "ui" (LyudUI::Font), "hand" (LyudDiary::Hand)
WIDGETS = [
    ("diary: index tab label", "hand", 26, True, 168, 1, r"^ui\.diary\.(things|quests|diary|birds|map)$"),
    ("diary: page title", "hand", 50, True, 840 - 2 * 64, 1, r"^ui\.diary\.(things|quests|diary|birds|map|people|days|books|collections|read|heard)$"),
    ("diary: subtitle", "hand", 34, True, 840 - 2 * 64, 1, r"^ui\.diary\.(pockets|worn|active|done|places|here)$"),
    ("diary: map hint", "hand", 24, False, 840 - 64 - 30, 1, r"^ui\.diary\.hint\.map$"),
    ("diary: map note heading", "hand", 30, True, 330 - 40, 1, r"^ui\.diary\.(here|places)$"),
    ("diary: map note count", "hand", 22, False, 330 - 40, 1, r"^ui\.map\.found$"),
    ("city page / talk / lift: keys", "ui", 13, False, 640 - 52, 1, r"^city\.(page\.(next|close|stop_watching)|film\.leave|lift\.keys|talk\.keys.*|sleep\.keys.*)$"),
    ("city work (proc): keys", "ui", 13, False, 680 - 52, 1, r"^city\.proc\.keys\..*$"),
    ("city game: keys", "ui", 13, False, 680 - 52, 1, r"^city\.game\.keys\..*$"),
    ("city page: title", "ui", 18, True, 640 - 52, 1, r"^city\.(sleep|lift)\.title$"),
    ("bird guide: subtitle", "ui", 16, False, 700 + 26 + 340, 1, r"^ui\.guide\.subtitle$"),
    ("bird guide: 'near' heading", "ui", 20, True, 340, 1, r"^ui\.guide\.near$"),
    ("bird guide: hint", "ui", 14, False, 700 + 26 + 340, 2, r"^ui\.guide\.hint$"),
    ("bird guide: n flying", "ui", 12, False, 110, 1, r"^ui\.guide\.n_flying$"),
    ("game menu: button", "ui", 18, False, 580 - 28, 1, r"^ui\.menu\.(?!.*(hint|desc|note|confirm_text)).*$"),
    ("photo album: keys", "hand", 18, False, 940 - 52 - 120, 2, r"^ui\.photo\.(album|contest\.pick)\.keys$"),
    ("photo album: title", "hand", 34, True, 940 - 52, 1, r"^ui\.photo\.(album\.title|contest\.wall\.title|contest\.pick\.title)$"),
    ("bird taming: meter label", "ui", 12, False, 80, 1, r"^ui\.tame\.(alert|trust)$"),
    ("fish book: list row name", "ui", 17, True, 270, 2, r"^item\.fish_[a-z_]*\.name$"),
    ("fish book: subtitle", "ui", 16, False, 380 + 2 + 560 + 40, 1, r"^ui\.fishbook\.subtitle$"),
    ("fish book: hint", "ui", 14, False, 380 + 2 + 560 + 40, 1, r"^ui\.fishbook\.hint$"),
    ("fish book: totals", "ui", 15, False, 380 + 2 + 560 + 40, 1, r"^ui\.fishbook\.totals$"),
    ("transit screen: footer", "ui", 16, False, 1280, 2, r"^transport\.diagram\..*$"),
]

FILL = {"0": "12", "1": "34", "2": "56", "3": "2026", "4": "78", "5": "90"}


def load(lang):
    out = {}
    for f in sorted(glob.glob(os.path.join(LOC, "**", "strings_%s.json" % lang), recursive=True)):
        with open(f, encoding="utf-8") as fh:
            for k, v in json.load(fh).items():
                if isinstance(v, str):
                    out[k] = v
    return out


_fonts = {}


def font(path, px):
    key = (path, round(px * 4))
    if key not in _fonts:
        _fonts[key] = ImageFont.truetype(path, max(1, int(round(px * 4))))  # measured at 4x, divided back
    return _fonts[key]


def is_cjk(ch):
    o = ord(ch)
    return 0x3000 <= o <= 0x9FFF or 0xFF00 <= o <= 0xFFEF


def measure(text, face, size, bold, lang):
    width = 0.0
    if face == "hand":
        if lang == "ja":
            em = size * 0.8 * PX
            return font(os.path.join(ROOT, "fonts/Yomogi-Regular.ttf"), em).getlength(text) / 4
        latin = os.path.join(ROOT, "fonts/Caveat-Bold.ttf" if bold else "fonts/Caveat-Regular.ttf")
        em = size * PX
        for ch in text:
            if is_cjk(ch):
                width += font(os.path.join(ROOT, "fonts/Yomogi-Regular.ttf"), em * 0.85).getlength(ch) / 4
            else:
                width += font(latin, em).getlength(ch) / 4
        return width
    em = size * PX
    for ch in text:
        if is_cjk(ch):
            width += font(os.path.join(ROOT, "fonts/MPLUS1p-Bold.ttf" if bold else "fonts/MPLUS1p-Regular.ttf"), em).getlength(ch) / 4
        else:
            width += font(DEJAVU_BOLD if bold else DEJAVU, em).getlength(ch) / 4 * ROBOTO_OVER_DEJAVU
    return width


def main():
    show_all = "--all" in sys.argv
    tables = {lang: load(lang) for lang in ("ru", "en", "ja")}
    rows = []
    for name, face, size, bold, width, lines, pattern in WIDGETS:
        rx = re.compile(pattern)
        keys = [k for k in tables["ru"] if rx.search(k)]
        if not keys:
            rows.append((False, name, "(no keys match %s)" % pattern))
            continue
        worst = None
        for lang, table in tables.items():
            for k in keys:
                if k not in table:
                    continue
                text = re.sub(r"\{(\d)\}", lambda m: FILL.get(m.group(1), "00"), table[k])
                w = measure(text, face, size, bold, lang)
                need = w / lines
                if worst is None or need > worst[0]:
                    worst = (need, lang, k, text, w)
        need, lang, k, text, w = worst
        fits = need <= width * 0.97   # a little room for the font estimate
        rows.append((fits, name, "%-4s %5.0f / %4.0f%s  %s: %s" % (lang, w, width * lines, "" if lines == 1 else " (%d lines)" % lines, k, text[:90])))
    rows.sort(key=lambda r: r[0])
    bad = 0
    for fits, name, info in rows:
        if not fits:
            bad += 1
        if fits and not show_all:
            continue
        print("%s %-34s %s" % ("ok  " if fits else "OVER", name, info))
    print("%d widgets, %d may not fit" % (len(rows), bad))


if __name__ == "__main__":
    main()
