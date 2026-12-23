#!/usr/bin/env python3
"""Words written and never said: string keys of a family the code says by name whose sibling nobody names.

    python3 tools/check_unused_lines.py        # errors (exit 1)
    python3 tools/check_unused_lines.py -v     # also the families looked at

Round 12 found line.yard.go in three languages and never said; round 13 reading.club.unread
(docs/audits/unconnected_j_1222.md). Every key of the string tables (Content/Localization/strings_ru.json and
<sub>/strings_ru.json) belongs to a family (the key less its last part: line.yard.go -> line.yard). When some keys of a
family are said by their full name in C++ (TEXT("line.yard.found")), the family is said key by key, and a sibling that
appears nowhere is very likely never said. A key counts as used when it appears anywhere in the source or the game's data
(Content/**/*.json, *.txt, Localization excluded), with or without its "line." (dialogue data names lines without it), as
the base of a numbered variant (x.1, x.2 of a key "x"), or under a prefix the code or data composes ("reading.club.hero.%s",
"wfair.ride.done." + Id). Families composed whole (quest.<id>.title, festival.<id>.today) never have a sibling said by
name and are not judged. ALLOW lists the words kept on purpose, each with its reason.
"""
import glob
import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
GAME = os.path.join(ROOT, "unreal", "Lyudmilovsk")
LOC = os.path.join(GAME, "Content", "Localization")

SUPERSEDED = "superseded by a later key of the same flow (the draft's word stayed in the table)"
NO_MOMENT = "the system has no moment for it yet (a feature, not a wire: left for the system's own thread)"
ALLOW = {
    "city.film.newsreel": "each film of the newsreel shows its own card (city.film.title / city.film.card): the one-line "
                          "list was the card's first draft",
    "dev.action.reading.quote": "a developer action never registered (LyudReading registers finish_month, club_now, overdue, "
                                "recommend): dev words, never shown to a player",
    "garden.look.grass": "the look line composes the soil from GardenModel's cell names by garden.look.crop; the per-cell "
                         "looks are the old wording",
    "garden.look.dug": "as garden.look.grass",
    "garden.look.weedy": "as garden.look.grass",
    "letters.mailbox.title": "the mailbox opens as a page titled by its letters; " + NO_MOMENT,
    "letters.menu.reread": "the post menu offers pen / card / leave; reading old letters again is " + NO_MOMENT,
    "music.player.stop": "a record player plays the next record on E (music.player.more), it has no stop: " + NO_MOMENT,
    "poker.act.allin": "PokerModel has no all-in event (a stake is capped by the chips: a call or a raise): " + NO_MOMENT,
    "sail.hire.done": SUPERSEDED + " (sail.hire.ok)",
    "sail.hire.no_cert": SUPERSEDED + " (sail.hire.no_certificate)",
    "sail.hire.offer": SUPERSEDED + " (the act's own prompt in sailing.json)",
    "sail.hire.returned": SUPERSEDED + " (the boat is handed back at the slip by the dinghy)",
    "sail.hire.taken": SUPERSEDED + " (sail.hire.left_elsewhere)",
    "sail.join.done": SUPERSEDED + " (sail.join.ok)",
    "sail.join.fee": SUPERSEDED + " (the act's own prompt in sailing.json)",
    "sail.join.offer": SUPERSEDED + " (sail.join.no_money names the fee)",
    "ui.books.keys": "the reader's keys are drawn as separate hints by SLyudBook; the one-line legend is the old one",
    "ui.hint.map": SUPERSEDED + " (first-use hints, 0f73751ff5: M is hinted once a quest's step moves on, by "
                   "ui.hint.map_quest; the diary's hint no longer names the map)",
    "ui.rest.bell": "the pass bell is a sound with no subtitle in the restaurant (sounds are another thread's kind)",
    "ui.sail.*": "the dinghy's HUD and the school's notes say these by ui.sail.hud.* / sail.* (LyudDinghy, LyudSailing): "
                 "the flat ui.sail.* words (but ui.sail.board) are their first draft",
    "ui.shop.title_fair": "town_life.py's fallback title for a fair stall without its own (today every stall has one)",
    "ui.smoke.take_lighter": "the lighter comes with the pack (ui.smoke.take_pack): " + NO_MOMENT,
    "wfair.ride.off": "a ride is left when it stands by walking off (no key of its own): " + NO_MOMENT,
}


def read(p):
    with open(p, encoding="utf-8", errors="replace") as f:
        return f.read()


def main():
    verbose = "-v" in sys.argv
    keys = {}
    for f in [os.path.join(LOC, "strings_ru.json")] + sorted(glob.glob(os.path.join(LOC, "*", "strings_ru.json"))):
        for k in json.load(open(f, encoding="utf-8")):
            keys.setdefault(k, os.path.relpath(f, LOC))
    cpp = "\n".join(read(p) for p in glob.glob(os.path.join(GAME, "Source", "**", "*.[ch]*"), recursive=True))
    data = "\n".join(read(p) for p in glob.glob(os.path.join(GAME, "Content", "**", "*.json"), recursive=True) +
                     glob.glob(os.path.join(GAME, "Content", "**", "*.txt"), recursive=True)
                     if os.sep + "Localization" + os.sep not in p)
    named_in_cpp = set(re.findall(r'"([\w.]+)"', cpp))
    words = set(re.findall(r"[\w.]+", cpp + "\n" + data))
    composed = set()
    for s in re.findall(r'"([^"\s]*)"', cpp + "\n" + data):
        for cut in ("%", "{"):
            s = s.split(cut)[0]
        s = s.lstrip("@")
        if (s.endswith(".") or s.endswith("_")) and len(s) > 3:
            composed.add(s)
    composed = sorted(composed)

    def used(k):
        if k in words or (k.startswith("line.") and k[5:] in words):
            return True
        m = re.match(r"^(.*)\.(\d+)$", k)
        if m:
            b = m.group(1)
            if b in words or (b.startswith("line.") and b[5:] in words):
                return True
        return any(k.startswith(c) for c in composed)

    fams = {}
    for k in keys:
        fams.setdefault(k.rsplit(".", 1)[0], []).append(k)
    errors, allowed, judged = [], set(), 0
    for fam, ks in sorted(fams.items()):
        said = [k for k in ks if k in named_in_cpp]
        if not said:
            continue
        judged += 1
        for k in ks:
            if used(k):
                continue
            hit = k if k in ALLOW else next((a for a in ALLOW if a.endswith("*") and k.startswith(a[:-1])), None)
            if hit:
                allowed.add(hit)
                continue
            errors.append("%s (%s): written, never said; its family %s is said key by key (%s, ...)" % (
                k, keys[k], fam, said[0]))
        if verbose:
            print("info   %s: %d keys, %d said by name" % (fam, len(ks), len(said)))
    for k in sorted(set(ALLOW) - allowed):
        print("warn   ALLOW %s is used now (or gone): drop it from the list" % k)
    # (a "x.*" entry covers every unsaid key of x)
    for e in errors:
        print("ERROR ", e)
    print("check_unused_lines: %d keys, %d families said key by key: %d errors, %d allowed" % (
        len(keys), judged, len(errors), len(allowed)))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
