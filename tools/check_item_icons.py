#!/usr/bin/env python3
"""Every item shows its own picture, and every item the game hands out exists (docs/audits/unconnected_k_1222.md).

    python3 tools/check_item_icons.py [-v]      exit 1 on a problem; allow-listed cases are listed, not failed

The item table is LyudInventory.cpp's MakeDefs (read by tools/city/interiors.py item_ids) and FishingModel.cpp's fish.
The pocket, the shop, the diary and a labelled pack show /Game/Inventory/Localized/<lang>/T_Icon_<id> (LyudText::LoadTexture
through ULyudInventoryUI::IconBrush): an item has no other way to name its picture, so a "wrong picture" is a picture
file that is another item's, or none at all. Checked:

  defined   every item given or sold by the data (the acts' give and prizes, the shops, quests' rewards and dev gives, the
            quest scenes, the counters, the fair, festival menus, the garden, the circles, the friends, the cruise, the
            winter play, the sailing card, the town paper, the records ...) and every item the C++ names to the pocket or the
            hand (Add / Equip / Wear / Remove / Count, NpcGives / HeroGives / SpawnHeld / IconBrush / IconTexture with a
            TEXT literal, or a constant that is one literal) is an item of the table;
  icon      every item has its icon asset (localization/assets.json icon_<id>), its picture (textures/localized/ru/icon_<id>.jpg)
            and its imported texture (Content/Inventory/Localized/ru/T_Icon_<id>.uasset), else it is allow-listed below with
            why (the grey square shows until then);
  distinct  no two items share a picture: the jpgs (sha256, per language), the imported textures (their LFS oid) and the icon
            prompts are all different, unless allow-listed as shared on purpose;
  stray     a T_Icon_ or icon_ of no item is a note (an item renamed or dropped).

It reads data and source text only (no engine, no LFS objects: an imported texture is compared by its pointer's oid).
"""
import glob
import hashlib
import json
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
GAME = os.path.join(ROOT, "unreal", "Lyudmilovsk")
CONTENT = os.path.join(GAME, "Content")
SRC = os.path.join(GAME, "Source", "Lyudmilovsk")
ICONS_RU = os.path.join(CONTENT, "Inventory", "Localized", "ru")
PICTURES = os.path.join(ROOT, "textures", "localized")
sys.path.insert(0, os.path.join(ROOT, "tools", "city"))
import interiors as I  # noqa: E402  (main() is guarded; only its readers)

VERBOSE = "-v" in sys.argv

# --- allow-lists: each entry says why ----------------------------------------------------------------------------------
# the picture is made and committed (textures/localized/ru/icon_<id>.jpg) but not imported yet: the Mac's import makes the
# texture (ICONS=icon_<id>,... UnrealEditor-Cmd ... -script=unreal/scripts/import_hall_assets.py, .claude/skills/game-items)
RS_DISHES = ("baltic_fish blini_caviar borscht bread coffee draniki fest_kulebyaka fest_sbiten fest_ukha fried_flounder golubtsy "
             "khachapuri medovik mors olivier pasta pelmeni plombir ramen shashlik solyanka steak sushi_set syrniki tea water").split()
NOT_IMPORTED = {"rs_" + d: "the restaurant's dish (Restaurant/menu.json): picture committed, import on the Mac" for d in RS_DISHES}
# no picture yet: a paid generation that is pinned or owed (never generated here, the game-assets rule); the grey square
# shows in the pocket until the lead makes it
NO_PICTURE = {
    "kite_delta": "pinned in design/kites/icon_kites_grid_2.json, not generated yet (paid)",
    "kite_stunt": "pinned in design/kites/icon_kites_grid_2.json, not generated yet (paid)",
    "kite_dragon": "pinned in design/kites/icon_kites_grid_2.json, not generated yet (paid)",
    "keeper_whistle": "owed: the lead generates it (docs/quests.md tq3_whistle)",
    "cabin_key": "the cruise's (tools/ship/cruise_talk.py): prompt in assets.json, not generated yet (paid)",
    "cruise_ticket": "the cruise's: prompt in assets.json, not generated yet (paid)",
    "cruise_ticket_hold": "the cruise's: prompt in assets.json, not generated yet (paid)",
    "cruise_ticket_lux": "the cruise's: prompt in assets.json, not generated yet (paid)",
    "cruise_diploma": "the cruise's: prompt in assets.json, not generated yet (paid)",
    "ship_postcard": "the cruise's: prompt in assets.json, not generated yet (paid)",
    "milk_cocktail": "the ship's bar: prompt in assets.json, not generated yet (paid); no other glass is this one "
                     "(milkshake is white, plain glass, no shaker)",
}
# pictures shared on purpose: (ids sorted) -> why. None today; a new entry needs a reason a player would accept.
SHARED = {}
# C++ names that look like a pocket call but are not item ids (a test's own, a generic lookup)
CODE_NOT_ITEMS = set()

problems, allowed, notes = [], [], []


def bad(msg):
    problems.append(msg)


def load_json(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def item_table():
    ids = set(I.item_ids())
    with open(os.path.join(SRC, "Private", "Fishing", "FishingModel.cpp"), encoding="utf-8") as f:
        fm = f.read()
    gfish = fm[fm.index("GFish[] = {"):]
    gfish = gfish[:gfish.index("};")]
    ids |= {"fish_" + x.lower() for x in re.findall(r'\{\s*"(\w+)",', gfish)}
    return ids


# --- the items the data hands out ------------------------------------------------------------------------------------
# (file under Content, key): the key's string values (or, with "{}", the keys of its object) are item ids
DATA_KEYS = [
    ("City/interiors.json", "give"), ("City/interiors.json", "prize"), ("City/interiors.json", "free"),
    ("City/interiors.json", "item"), ("City/interiors.json", "needs_item"),
    ("City/fair_goods.json", "item"), ("City/public_spaces.json", "item"), ("City/music.json", "id"),
    ("City/sailing.json", "card_item"), ("City/town_paper.json", "item"), ("City/winter_play.json", "banya_shop"),
    ("Cruise/cruise.json", "item"), ("Garden/garden.json", "seed"), ("Garden/garden.json", "yield"),
    ("PeopleData/circle_guest.json", "back"), ("PeopleData/circle_guest.json", "item"), ("PeopleData/circle_guest.json", "prize"),
    ("PeopleData/counters.json", "item"), ("PeopleData/festivals.json", "menu"), ("PeopleData/festivals.json", "foods"),
    ("PeopleData/friends.json", "item"), ("Restaurant/menu.json", "id"), ("UI/quest_scenes.json", "item"),
    ("UI/quests.json", "give{}"), ("UI/quests.json", "items{}"), ("Transport/lobby.json", "item"),
]
# values under those keys that are not items: an empty slot, the lobby's furniture kinds (a "kind" list beside the stock)
NOT_ITEM_VALUES = {"", "AmberCase", "Aquarium", "CoffeeBar", "Stove", "Vending"}


def data_items():
    """[(where, id)] of every item the data names under DATA_KEYS."""
    out = []

    def walk(o, rel, want, key):
        if isinstance(o, dict):
            for k, v in o.items():
                if want.endswith("{}") and k == want[:-2] and isinstance(v, dict):
                    out.extend(("%s %s" % (rel, k), i) for i in v)
                walk(v, rel, want, k)
        elif isinstance(o, list):
            for v in o:
                walk(v, rel, want, key)
        elif isinstance(o, str) and key == want and o not in NOT_ITEM_VALUES:
            out.append(("%s %s" % (rel, key), o))

    for rel, key in DATA_KEYS:
        path = os.path.join(CONTENT, rel)
        if os.path.isfile(path):
            walk(load_json(path), rel, key, None)
    return out


# --- the items the C++ names -----------------------------------------------------------------------------------------
POCKET_CALL = re.compile(r"\b(?:Inv|Inventory|Pocket|Bag|Purse|LoadedInv|Back)\w*\s*->\s*(?:Add|Equip|Wear|Remove|Count)\(\s*"
                         r"(?:FName\(\s*)?(TEXT\(\"(\w+)\"\)|[A-Za-z_][\w:]*)")
HAND_CALL = re.compile(r"(?:->|\.)(?:NpcGives|HeroGives|SpawnHeld|IconBrush|IconTexture)\(\s*(?:[\w.>()-]+,\s*)?"
                       r"(?:FName\(\s*)?(TEXT\(\"(\w+)\"\)|[A-Za-z_][\w:]*)")
GENERIC = {"Id", "Item", "FName", "P", "Name", "Key", "It", "G", "Def", "Sold", "Target"}


def code_items():
    """[(where, id)]: literal ids, and named constants that are one literal, passed to the pocket or the hand."""
    files = [f for f in glob.glob(os.path.join(SRC, "**", "*.*"), recursive=True) if f.endswith((".cpp", ".h"))]
    text = {f: open(f, encoding="utf-8", errors="replace").read() for f in files}
    consts = {}
    for t in text.values():
        for m in re.finditer(r"\b(\w+)\s*(?:=\s*|\(\s*|\{\s*)(?:FName\()?TEXT\(\"([a-z][a-z0-9_]*)\"\)", t):
            consts.setdefault(m.group(1), set()).add(m.group(2))
    out = []
    for f, t in text.items():
        # developer consoles hand out what a test needs; they name real items too, and are checked like the rest
        for rx in (POCKET_CALL, HAND_CALL):
            for m in rx.finditer(t):
                if m.group(2):
                    ids = {m.group(2)}
                else:
                    name = m.group(1).split("::")[-1]
                    ids = consts.get(name)
                    if not ids or len(ids) > 1 or name in GENERIC:
                        continue
                where = "%s:%d" % (os.path.relpath(f, ROOT), t.count("\n", 0, m.start()) + 1)
                out.extend((where, i) for i in ids if i not in CODE_NOT_ITEMS)
    return out


# --- pictures ----------------------------------------------------------------------------------------------------------
def sha(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def lfs_oid(path):
    """The LFS pointer's oid of a texture (or the file's own sha256 when it was pulled)."""
    with open(path, "rb") as f:
        head = f.read(200)
    m = re.search(rb"oid sha256:([0-9a-f]{64})", head) if head.startswith(b"version https://git-lfs") else None
    return m.group(1).decode() if m else sha(path)


def shared_ok(ids):
    return tuple(sorted(ids)) in SHARED


def main():
    items = item_table()
    # 1. every item named is an item
    named = data_items() + code_items()
    unknown = {}
    for where, i in named:
        if i not in items:
            unknown.setdefault(i, []).append(where)
    for i, wheres in sorted(unknown.items()):
        bad("defined: %r is given or named but is no item of LyudInventory.cpp (%s)" % (i, ", ".join(sorted(set(wheres))[:3])))

    # 2. every item has its icon asset, picture and texture
    assets = load_json(os.path.join(ROOT, "localization", "assets.json"))["assets"]
    textures = {os.path.basename(p)[len("T_Icon_"):-len(".uasset")]: p for p in glob.glob(os.path.join(ICONS_RU, "T_Icon_*.uasset"))}
    pictures = {}
    for lang_dir in sorted(glob.glob(os.path.join(PICTURES, "*"))):
        lang = os.path.basename(lang_dir)
        pictures[lang] = {os.path.basename(p)[len("icon_"):-len(".jpg")]: p for p in glob.glob(os.path.join(lang_dir, "icon_*.jpg"))}
    for i in sorted(items):
        missing = []
        if "icon_" + i not in assets:
            missing.append("no icon_%s in localization/assets.json" % i)
        if i not in pictures.get("ru", {}):
            missing.append("no textures/localized/ru/icon_%s.jpg" % i)
        if i not in textures:
            missing.append("no Content/Inventory/Localized/ru/T_Icon_%s.uasset" % i)
        if not missing:
            if i in NOT_IMPORTED or i in NO_PICTURE:
                notes.append("allow-list: %s has its picture and texture now: take it off the list" % i)
            continue
        why = NOT_IMPORTED.get(i) if missing == ["no Content/Inventory/Localized/ru/T_Icon_%s.uasset" % i] else NO_PICTURE.get(i)
        if why:
            allowed.append("%s: %s (%s)" % (i, "; ".join(missing), why))
        else:
            bad("icon: %s: %s (the pocket shows a grey square; .claude/skills/game-items)" % (i, "; ".join(missing)))

    # 3. no two items share a picture
    def same(kind, by):
        groups = {}
        for i, key in by.items():
            groups.setdefault(key, []).append(i)
        for ids in groups.values():
            if len(ids) > 1 and not shared_ok(ids):
                bad("distinct: %s %s are the same (one item would show another's picture)" % (kind, " = ".join(sorted(ids))))

    for lang, pics in sorted(pictures.items()):
        same("pictures (%s)" % lang, {i: sha(p) for i, p in pics.items() if i in items})
    same("imported textures (LFS oid)", {i: lfs_oid(p) for i, p in textures.items() if i in items})
    same("icon prompts", {k[len("icon_"):]: " ".join(v.get("prompt", "").lower().split())
                          for k, v in assets.items() if k.startswith("icon_") and v.get("kind") == "icon" and k[len("icon_"):] in items})

    # 4. strays
    for i in sorted(set(textures) - items):
        notes.append("stray: T_Icon_%s is no item's (renamed or dropped?)" % i)
    for k in sorted(a for a in assets if a.startswith("icon_") and assets[a].get("kind") == "icon"):
        if k[len("icon_"):] not in items:
            notes.append("stray: %s in assets.json is no item's" % k)

    for p in problems:
        print("PROBLEM " + p)
    if VERBOSE:
        for a in allowed:
            print("allowed " + a)
        for n in notes:
            print("note    " + n)
    print("check_item_icons: %d items, %d named by the data and the code, %d allowed without a picture or texture, %d notes, %d problems"
          % (len(items), len(named), len(allowed), len(notes), len(problems)))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
