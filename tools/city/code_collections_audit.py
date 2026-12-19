#!/usr/bin/env python3
"""Reachability audit of the collections the game's CODE stamps (the sets quest_audit.py skips: those with "by").

    python3 tools/city/code_collections_audit.py      # exit 1 on an error

quest_audit.py proves every piece of a town collection has a source in town; a set with "by" in
Content/City/interiors.json is stamped by C++ (ULyudCityThings::GiveStamp) and is not checked there. This script
matches each such set's declared pieces against what the code and its data can actually stamp:

* photo_birds: every species of Content/BirdsData/species.json (the camera stamps "bird:<Id>"), and every species has
  a row in the bird ecology table (Private/Birds/BirdEcology.cpp, else it never spawns) and at least one month;
* photo_sky: sunset_<regime> for every weather regime LyudPhoto.cpp's RegimeTag names, and aurora;
* photo_life: fest_<id> for every festival of Content/PeopleData/festivals.json, fish and maru;
* cook: every recipe id of Private/Kitchen/KitchenModel.cpp, and fine, burnt, veg;
* winter: the pieces of Content/City/winter_play.json, each passed to Stamp(TEXT("...")) in LyudWinterPlay.cpp;
* stations: every station of Content/Transport/network.json (each has a hall whose desk punches the card);
* rounds: t<N> for every paper route terrace of Content/City/rounds.json, and post;
* cups / fest_cups: the collect / fest_collect of every tournament of Content/City/tournaments.json;
* book_club: the club's books in Content/Reading/reading.json, each a work of tools/books/catalog.json;
* every other set with "by": each piece appears as a string literal in the source tree (a weak check: a warning).

It reads data and source text only; whether a stamp's in-game condition can be met (a bird close enough to the
camera, a festival day) is the job of the per-system sims.
"""
import glob
import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
GAME = os.path.join(ROOT, "unreal", "Lyudmilovsk")
SRC = os.path.join(GAME, "Source", "Lyudmilovsk", "Private")
ERRORS, WARNINGS = [], []


def load(*parts):
    with open(os.path.join(*parts), encoding="utf-8") as f:
        return json.load(f)


def text(*parts):
    with open(os.path.join(*parts), encoding="utf-8", errors="replace") as f:
        return f.read()


def compare(cid, declared, can, why):
    for p in sorted(set(declared) - set(can)):
        ERRORS.append("collection %s: piece %s: nothing stamps it (%s)" % (cid, p, why))
    for p in sorted(set(can) - set(declared)):
        WARNINGS.append("collection %s: %s can be stamped but is not declared (%s)" % (cid, p, why))


def main():
    colls = load(GAME, "Content", "City", "interiors.json")["collections"]
    checked = set()

    def pieces(cid):
        checked.add(cid)
        return (colls.get(cid) or {}).get("pieces") or []

    # photo_birds: the bird table
    species = load(GAME, "Content", "BirdsData", "species.json")["species"]
    ecology = text(SRC, "Birds", "BirdEcology.cpp")
    eco_ids = set(re.findall(r'^\s*\{\s*"(\w+)",\s*[\d.]+f', ecology, re.M))
    for s in species:
        if s["id"] not in eco_ids:
            ERRORS.append("bird %s: no row in BirdEcology.cpp: it never spawns" % s["id"])
        if not s.get("months"):
            ERRORS.append("bird %s: no month in species.json" % s["id"])
    compare("photo_birds", pieces("photo_birds"), [s["id"] for s in species], "species.json")

    # photo_sky: the regimes the camera names
    photo = text(SRC, "Photo", "LyudPhoto.cpp")
    body = photo.split("const TCHAR* RegimeTag", 1)[1].split("std::string Utf8", 1)[0]
    regimes = re.findall(r'TEXT\("(\w+)"\)', body)
    compare("photo_sky", pieces("photo_sky"), ["sunset_" + r for r in regimes] + ["aurora"], "LyudPhoto.cpp RegimeTag")

    # photo_life: festivals
    fests = load(GAME, "Content", "PeopleData", "festivals.json")["festivals"]
    # (and the weekend fair's sights and photo board: PhotoModel.cpp gives "photo_life/<tag>" for the wfair_* tags)
    can = ["fest_" + f["id"] for f in fests] + ["fish", "maru", "wfair_lights", "wfair_chain", "wfair_boats", "wfair_board"]
    declared = pieces("photo_life")
    for p in sorted(set(declared) - set(can)):
        ERRORS.append("collection photo_life: piece %s: no such festival" % p)
    for p in sorted(set(can) - set(declared)):
        WARNINGS.append("collection photo_life: %s photographed gives no stamp (not declared)" % p)

    # cook
    kitchen = text(SRC, "Kitchen", "KitchenModel.cpp")
    recipes = re.findall(r'^\s*\{\s*"(\w+)",\s*"(?:dish_|jam_)\w+"', kitchen, re.M)
    compare("cook", pieces("cook"), recipes + ["fine", "burnt", "veg"], "KitchenModel.cpp")

    # winter
    wp = load(GAME, "Content", "City", "winter_play.json")["stamps"]
    winter_src = text(SRC, "Winter", "LyudWinterPlay.cpp")
    stamped = set(re.findall(r'\bStamp\(TEXT\("(\w+)"\)\)', winter_src))
    for p in wp["pieces"]:
        if p not in stamped:
            ERRORS.append("winter_play.json piece %s: LyudWinterPlay.cpp never stamps it" % p)
    compare(wp["set"], pieces(wp["set"]), wp["pieces"], "winter_play.json")

    # stations
    net = load(GAME, "Content", "Transport", "network.json")
    compare("stations", pieces("stations"), [s["id"] for s in net["stations"]], "network.json")

    # rounds
    rounds = load(GAME, "Content", "City", "rounds.json")
    terr = ["t" + r["terrace"][1:] for r in rounds["paper"]["routes"]]
    compare("rounds", pieces("rounds"), terr + (["post"] if rounds.get("post") else []), "rounds.json")

    # cups
    tours = load(GAME, "Content", "City", "tournaments.json")["tournaments"]
    for key, cid in (("collect", "cups"), ("fest_collect", "fest_cups")):
        can = [t[key].split("/", 1)[1] for t in tours.values() if t.get(key, "").startswith(cid + "/")]
        compare(cid, pieces(cid), can, "tournaments.json " + key)

    # book club
    club = load(GAME, "Content", "Reading", "reading.json")["club"]["books"]
    works = load(ROOT, "tools", "books", "catalog.json")["works"]
    for w in club:
        if w not in works or not works[w].get("texts"):
            ERRORS.append("book_club: %s has no text in tools/books/catalog.json: it can't be read" % w)
    if len(club) != 12:
        WARNINGS.append("book_club: %d books for 12 months" % len(club))
    compare("book_club", pieces("book_club"), club, "reading.json club.books")

    # the rest: a literal in the source
    src = "\n".join(text(f) for f in glob.glob(os.path.join(GAME, "Source", "**", "*.*"), recursive=True)
                    if f.endswith((".cpp", ".h")))
    for cid, c in sorted(colls.items()):
        if not c.get("by") or cid in checked:
            continue
        for p in c.get("pieces") or []:
            if not re.search(r'"(?:%s/)?%s"' % (re.escape(cid), re.escape(p)), src):
                WARNINGS.append("collection %s: piece %s: not a literal in the source (check by hand)" % (cid, p))

    for w in WARNINGS:
        print("warn  ", w)
    for e in ERRORS:
        print("ERROR ", e)
    print("code_collections_audit: %d sets by code: %d errors, %d warnings"
          % (sum(1 for c in colls.values() if c.get("by")), len(ERRORS), len(WARNINGS)))
    return 1 if ERRORS else 0


if __name__ == "__main__":
    sys.exit(main())
