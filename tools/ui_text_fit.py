#!/usr/bin/env python3
"""Do the words fit their boxes? (docs/audits/ui_polish_1222.md, Round 2 "Text fit")

For the fixed-width, non-wrapping (or few-line) text of the screens listed in WIDGETS, measures the longest string of
each language for the keys the widget shows and says whether it fits. An estimate: the UI's Roboto (and the engine's
CJK fallback) are not in the repo, so Latin and Cyrillic are measured in DejaVu Sans scaled to Roboto's narrower advance
and Japanese in M PLUS 1p (fonts/, full-width like the fallback); the diary's hands are measured in their own faces
(fonts/Caveat, fonts/Yomogi, at the sizes LyudDiary::Hand gives them). Slate font sizes are points at 96 dpi.

  python3 tools/ui_text_fit.py            # every widget, the ones that do not fit first
  python3 tools/ui_text_fit.py --all      # also list the longest string of each widget that fits
  python3 tools/ui_text_fit.py --ja       # only the Japanese wrap check (JA_WRAP), with every string it flags
  python3 tools/ui_text_fit.py --small    # small screens: the pixels each UI font size of the busiest screens gets at
                                          # 1280x720, 1334x750 and 1920x1080 under the DPI curve in Config (and the engine's)

Small screens (--small): Slate lays every screen out in units and scales them to pixels by the DPI curve
(DefaultEngine.ini [/Script/Engine.UserInterfaceSettings], shortest side). A box that fits at 1080p fits at 720p as long as
the screen is as many units tall as it needs (1080 / scale at 720p), so widths are checked once (above) and the small-screen
check is about the pixels a letter gets (an em under 11 px is reported) and the units of height there are.

Japanese wrap check (JA_WRAP): Slate breaks Japanese between any two characters (ICU), so a label in a narrow box can
come out as "目覚 / め" or "Tabまたは / I". For the short Japanese texts of narrow boxes (keys card, HUD quest box, toasts,
hint plates, menu rows, the diary's to-do list) the line is wrapped as Slate would (greedy: a Latin word whole, any
CJK character on its own) and a break that falls inside a run (not after a space or Japanese punctuation such as
、。・：）」) is reported: such a box needs room, a fixed wrap width or a shorter string.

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
    # the shop (LyudInventory.cpp SLyudShop: a 700 box), the talk panel (NpcDialogue.cpp: 800 less the bar and padding)
    ("shop: keys line", "ui", 14, False, 700, 2, r"^ui\.shop\.(keys|close)$"),
    ("shop: bought / no money", "ui", 18, False, 700, 2, r"^ui\.shop\.(bought|nomoney)$"),
    ("shop: buy button", "ui", 18, False, 140, 1, r"^ui\.shop\.buy$"),
    ("talk: E next / end", "ui", 13, False, 800 - 33 - 24 - 120, 1, r"^ui\.talk\.(next|end)$"),
]

# Japanese wrap check: (screen, face, size, bold, width, key pattern, part[, smallest size]); part "left" = the keys
# before " — " / "：" (the keys card's column), None = the whole string; smallest size: the box shrinks its font down to
# that before it wraps (LyudHudFit::Fit). {0} is filled with the longest quest title. Every flagged string is a word
# broken in two on screen.
JA_WRAP = [
    ("keys card: keys column (no wrap, <=178)", "ui", 13, True, 190 - 12, r"^ui\.help\.(?!title|help).*$", "left"),
    ("HUD quest box: title", "ui", 15, True, 420 - 24, r"^quest\.[a-z0-9_]+\.title$", None, 12),
    # a sentence wraps where it must (Japanese has no spaces): only a last line of one or two characters is reported
    ("HUD quest box: step", "ui", 14, False, 420 - 24, r"^quest\.[a-z0-9_]+\.[a-z0-9_]+\.obj$", "sentence"),
    ("HUD toast: headline", "ui", 16, True, 500 - 40, r"^ui\.toast\.(quest_new|quest_stage|quest_done)$", None, 13),
    ("hint plate: chip", "ui", 16, False, 900, r"^ui\.hint\..*$", None),
    ("menu: settings toggle", "ui", 18, False, 580 - 64 - 36 - 6, r"^ui\.settings\.(hud|sun_glare|hints|head_steer)_(on|off)$", None),
    # ja: the row's label takes 0.62 of the row, the value 0.38 (SLyudGameMenu::MakeCycler)
    ("menu: row label", "ui", 15, False, 262, r"^ui\.(settings\.(ship_sway|cabin_shake|diary_speed|bird_hints|sail_help)|gfx\.(preset|resolution|fps|vsync|window|window_size|power|motion_blur|brightness|fov|group\.[a-z_]+))$", None),
    ("menu: row value", "ui", 15, False, 160, r"^ui\.(gfx\.(level\.\d|preset\.(auto|custom)|on|off|percent|resolution\.auto|fps\.(value|none)|window\.[a-z]+|brightness\.(default|value)|fov\.value)|settings\.(sail_help\.\d|speed_value|seconds_value))$", None),
    ("menu: button", "ui", 20, False, 580 - 64 - 42, r"^ui\.menu\.(?!.*(hint|desc|note|confirm_text|slot|time|title)).*$", None),
    ("diary to-do: quest title", "hand", 34, True, 840 - 128 - 82, r"^quest\.[a-z0-9_]+\.title$", None),
]

# a break after these (or before the closing ones) is where Japanese text may break
JA_BREAK_AFTER = set(" \u3000、。・：，！？）」』】〕…—")
JA_BREAK_BEFORE = set("（「『【〔")
JA_NO_BREAK_BEFORE = set("、。・：，！？）」』】〕…ーっゃゅょぁぃぅぇぉッャュョァィゥェォ")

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


def ja_tokens(text):
    """Slate's (ICU's) break units for Japanese: a run of Latin letters/digits stays whole, every other character is one."""
    return re.findall(r"[A-Za-z0-9.:+\-'/]+|.", text, re.S)


def ja_wrap(text, face, size, bold, width):
    """The lines a greedy wrap at width gives, and the breaks that fall inside a run (a word broken in two)."""
    lines, cur, cur_w, bad = [], "", 0.0, []
    for tok in ja_tokens(text):
        w = measure(tok, face, size, bold, "ja")
        if cur and cur_w + w > width and not tok.isspace():
            # kinsoku as ICU does it: no line starts with a closing mark or a small kana, none ends with an opening one
            # (the character before goes down with it)
            carry = ""
            while len(cur) > 1 and (tok[0] in JA_NO_BREAK_BEFORE or (carry and carry[0] in JA_NO_BREAK_BEFORE)
                                    or cur[-1] in JA_BREAK_BEFORE) and len(carry) < 3:
                run = re.search(r"[A-Za-z0-9.:+\-'/]+$", cur)
                n = len(run.group(0)) if run and len(run.group(0)) < len(cur) else 1
                carry, cur = cur[-n:] + carry, cur[:-n]
                if cur[-1] not in JA_BREAK_BEFORE and carry[0] not in JA_NO_BREAK_BEFORE:
                    break
            prev, nxt = cur[-1], (carry + tok)[0]
            if prev not in JA_BREAK_AFTER and nxt not in JA_BREAK_BEFORE and nxt not in JA_NO_BREAK_BEFORE and not nxt.isspace():
                bad.append("%s / %s" % (cur[-6:], (carry + tok)[:6]))
            lines.append(cur)
            cur = carry + tok
            cur_w = measure(cur, face, size, bold, "ja")
        else:
            cur += tok
            cur_w += w
    lines.append(cur)
    return lines, bad


def ja_check(verbose):
    ja = load("ja")
    flagged = 0
    titles = [v for k, v in ja.items() if re.match(r"^quest\.[a-z0-9_]+\.title$", k)]
    longest = max(titles, key=len) if titles else "12"
    for entry in JA_WRAP:
        name, face, size, bold, width, pattern, part = entry[:7]
        smallest = entry[7] if len(entry) > 7 else size
        rx = re.compile(pattern)
        keys = sorted(k for k in ja if rx.search(k))
        hits = []
        for k in keys:
            text = ja[k].replace("{0}", longest) if name.startswith("HUD toast") else ja[k]
            text = re.sub(r"\{(\d)\}", lambda m: FILL.get(m.group(1), "00"), text)
            if part == "left":
                m = re.split(r" \u2014 |\uff1a", text, maxsplit=1)
                if len(m) < 2 or len(m[0]) > 12:
                    continue
                text = m[0]
            fit = size
            while fit > smallest and measure(text, face, fit, bold, "ja") > width:
                fit -= 1
            lines, bad = ja_wrap(text, face, fit, bold, width)
            if part == "sentence":
                bad = ["... / %s" % lines[-1]] if len(lines) > 1 and len(lines[-1].strip()) <= 2 else []
            if bad:
                hits.append((k, text, bad))
        if part == "sentence":
            print("info %-40s %d keys, %d with a lone last character or two" % (name, len(keys), len(hits)))
            for k, text, bad in hits[: (len(hits) if verbose else 3)]:
                print("       %s: %s  [%s]" % (k, text[:60], bad[0]))
            continue
        flagged += len(hits)
        print("%s %-40s %d keys, %d broken mid-word" % ("ok  " if not hits else "WRAP", name, len(keys), len(hits)))
        for k, text, bad in hits[: (len(hits) if verbose else 5)]:
            print("       %s: %s  [%s]" % (k, text[:60], "; ".join(bad[:3])))
    print("Japanese wrap check: %d strings broken mid-word" % flagged)
    return flagged


ENGINE_CURVE = [(480, 0.444), (720, 0.666), (1080, 1.0), (8640, 8.0)]   # BaseEngine.ini, the engine's default


def config_curve():
    """The DPI curve's keys from DefaultEngine.ini (the engine's when it sets none)."""
    path = os.path.join(ROOT, "unreal/Lyudmilovsk/Config/DefaultEngine.ini")
    with open(path, encoding="utf-8") as f:
        text = f.read()
    m = re.search(r"^UIScaleCurve=.*$", text, re.M)
    if not m:
        return ENGINE_CURVE, "engine default"
    keys = [(float(t), float(v)) for t, v in re.findall(r"Time=([\d.]+),Value=([\d.]+)", m.group(0))]
    return sorted(keys), "DefaultEngine.ini"


def scale_at(curve, side):
    if side <= curve[0][0]:
        return curve[0][1]
    for (t0, v0), (t1, v1) in zip(curve, curve[1:]):
        if side <= t1:
            return v0 + (v1 - v0) * (side - t0) / (t1 - t0)
    return curve[-1][1]


# the UI fonts of the busiest screens (smallest first) and what wears them
SMALL_FONTS = [
    (11, "map (bird guide's map) walk times, name plate role (now 12), restaurant card notes (x1.1-1.24 by its scale box)"),
    (12, "talk count and key cap, map labels, bird guide notes"),
    (13, "talk 'next', map places, HUD lines"),
    (14, "shop descriptions and keys line, HUD quest step, bird guide hint"),
    (16, "talk speaker, map areas, guide headings"),
    (18, "talk line, shop names and prices, menu buttons"),
]


def small_check():
    curve, src = config_curve()
    screens = [("1280x720", 720), ("1334x750 (phone)", 750), ("1920x1080", 1080), ("2560x1440", 1440)]
    print("DPI curve (%s): %s" % (src, ", ".join("%g -> %.3g" % k for k in curve)))
    for name, side in screens:
        s_new, s_eng = scale_at(curve, side), scale_at(ENGINE_CURVE, side)
        print("  %-18s scale %.3f (engine %.3f): %4.0f units tall (engine %4.0f)" % (name, s_new, s_eng, side / s_new, side / s_eng))
    low = 0
    print("em in pixels (Slate pt x 96/72 x scale); under 11 px reported")
    for size, what in SMALL_FONTS:
        cells = []
        for name, side in screens[:3]:
            px, px_eng = size * PX * scale_at(curve, side), size * PX * scale_at(ENGINE_CURVE, side)
            cells.append("%s %4.1f (%4.1f)" % (name.split(" ")[0], px, px_eng))
            if px < 11.0:
                low += 1
        print("  %2d pt  %s  %s" % (size, "  ".join(cells), what))
    print("small-screen check: %d font/screen pairs under 11 px" % low)
    return low


def main():
    show_all = "--all" in sys.argv
    if "--small" in sys.argv:
        small_check()
        return
    if "--ja" in sys.argv:
        ja_check(True)
        return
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
    ja_check(False)


if __name__ == "__main__":
    main()
