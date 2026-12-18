#!/usr/bin/env python3
"""Sink audit of the item table: items the hero can get but can never do anything with.

    python3 tools/city/item_sinks_audit.py        # the list; exit 0 (a report, not a gate)
    python3 tools/city/item_sinks_audit.py -v     # also every item's sources and uses

The reverse of quest_audit.py's "nothing gives it": for every item of the item table (LyudInventory.cpp MakeDefs, read by
interiors.item_ids) that has a SOURCE, find a USE. Sources:

* a town act's give, a shop's goods, a game prize (Content/City/interiors.json); a quest reward (Content/UI/quests.json);
* a counter's goods (PeopleData/counters.json), a station's stock (Transport/lobby.json), the allotment's shop items and
  harvest (Garden/garden.json), the winter shops (City/winter_play.json), the fair's and the festivals' foods, the restaurant's menu;
* the corvids' finds (find_*) and the catch (fish_*), handed over by code;
* any literal of the id in the source tree outside the table (a weak check: code that gives or uses it).

Uses (any one is enough):

* eat or drink, feed, wear, hold, put down: the item's kind or hand slot in the table (Food, Drink, Feed, Wear, Place, Hand);
* a quest's have / use / wear / bring objective (Content/UI/quests.json);
* a town act's needs_item (Content/City/interiors.json);
* a recipe's input or a selling price: a literal in the source tree (KitchenModel.cpp's recipes, LyudBeach's sale ...),
  the market scales' prices (Garden/garden.json sell), the grocer's buys_fish (fish_*);
* a record played on the record players (City/music.json records);
* a gift the townsfolk take (PeopleData/friends.json gifts), a bird's feed (BirdsData/feeds.json);
* the allotment's seeds and seedlings (Garden/garden.json crops' seed);
* a collection piece of the same name (Content/City/interiors.json collections);
* the id as a literal in the source tree outside the table and the files that are no use (SOURCE_ONLY, *Dev): an equip,
  hold or consume use in C++ (weak: read the hit with -v when in doubt).

Souvenirs and keepsakes are fine by design (KEEPSAKE: postcards, stamps, photos, letters, medals, diplomas, tickets kept
after use, pennants, the souvenir badge) and are not listed. It reads data and source text only.
"""
import collections
import glob
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import interiors as I  # noqa: E402  (main() is guarded; we only use its readers)

SRC = os.path.join(I.CONTENT, "..", "Source")
# kept for the keeping: their use is to be had (the diary shows them)
KEEPSAKE = re.compile(r"postcard|stamp|photo|letter|medal|diploma|pennant|badge|ticket_stub|_punched")
# source files whose literal is no use by the hero: they only hand the item out (the corvids' finds), put it in the pocket for
# a test (the Dev consoles, *Dev.cpp) or name a townsman's prop of the same id (the manners)
SOURCE_ONLY = {"CorvidLife.cpp", "CorvidLife.h", "PeopleManners.cpp", "PeopleManners.h"}


def source_only(f):
    return f in SOURCE_ONLY or re.search(r"Dev\.(cpp|h)$", f)
# the table's kinds and slot that are a use by themselves
USE_KINDS = {"Food": "eat", "Drink": "drink", "Feed": "feed", "Wear": "wear", "Place": "put down"}


def load(*parts):
    with open(os.path.join(I.CONTENT, *parts), encoding="utf-8") as f:
        return json.load(f)


def strings_in(o):
    """Every string value and dict key of a JSON tree."""
    if isinstance(o, dict):
        for k, v in o.items():
            yield k
            yield from strings_in(v)
    elif isinstance(o, list):
        for v in o:
            yield from strings_in(v)
    elif isinstance(o, str):
        yield o


def table_kinds():
    """id -> the uses its row gives by itself (kind, hand slot), from MakeDefs' helpers and explicit rows."""
    src = open(I.INVENTORY_CPP, encoding="utf-8").read()
    body = src[src.index("MakeDefs()"):src.index("const TArray<FLyudItemDef>& ULyudInventory::AllDefs")]
    out = collections.defaultdict(set)
    for m in re.finditer(r'\bGood\(TEXT\("(\w+)"\),\s*K::(\w+)', body):
        if m.group(2) in USE_KINDS:
            out[m.group(1)].add(USE_KINDS[m.group(2)])
    for helper, use in (("Drink", "drink"), ("FeedGood", "feed"), ("Wear", "wear"), ("Bait", "hold (bait)")):
        for i in re.findall(r'\b%s\(TEXT\("(\w+)"\)' % helper, body):
            out[i].add(use)
    # explicit rows: `X.Id = TEXT("id")` then its Kind / Slot lines up to the next row; a copied row keeps the original's
    rows = re.split(r"\n\s*FLyudItemDef ", body)
    for r in rows[1:]:
        var = re.match(r"(\w+)", r).group(1)
        m = re.search(r'%s\.Id = TEXT\("(\w+)"\)' % var, r)
        if not m:
            continue
        base = re.match(r"\w+\s*=\s*(\w+);", r)
        if base:
            for ur in rows[1:]:
                bm = re.match(r"%s\b" % base.group(1), ur)
                bid = bm and re.search(r'%s\.Id = TEXT\("(\w+)"\)' % base.group(1), ur)
                if bid:
                    out[m.group(1)] |= out[bid.group(1)]
        k = re.search(r"%s\.Kind = ELyudItemKind::(\w+)" % var, r)
        if k and k.group(1) in USE_KINDS:
            out[m.group(1)].add(USE_KINDS[k.group(1)])
        if re.search(r"%s\.Slot = ELyudEquipSlot::Hand" % var, r):
            out[m.group(1)].add("hold")
    return out


def code_literals(items):
    """id -> the source files (outside the table) naming it as a literal "id"."""
    out = collections.defaultdict(set)
    pat = re.compile(r'"(\w+)"')
    for f in glob.glob(os.path.join(SRC, "**", "*.*"), recursive=True):
        if not f.endswith((".cpp", ".h")) or os.path.abspath(f) == os.path.abspath(I.INVENTORY_CPP):
            continue
        with open(f, encoding="utf-8", errors="replace") as fh:
            for s in set(pat.findall(fh.read())):
                if s in items:
                    out[s].add(os.path.basename(f))
    return out


def main():
    verbose = "-v" in sys.argv
    items = I.item_ids()
    data = load("City", "interiors.json")
    quests = load("UI", "quests.json")["quests"]
    src, use = collections.defaultdict(set), collections.defaultdict(set)

    # ---- sources
    for a in data["acts"].values():
        for g in a["give"]:
            src[g[0]].add("act")
        for g in (a.get("game") or {}).get("prize", []):
            src[g[0]].add("prize")
    for sid, s in data["shops"].items():
        for g in s.get("goods", []):
            src[g["item"]].add("shop " + sid)
    for q in quests:
        for st in q.get("stages", []):
            for it in (st.get("reward") or {}).get("items", {}):
                src[it].add("reward " + q["id"])
    for c in load("PeopleData", "counters.json")["counters"]:
        for g in c.get("goods", []):
            src[g["item"]].add("counter " + c["person"])
    for name, parts in (("lobby", ("Transport", "lobby.json")), ("fair", ("City", "fair_goods.json")),
                        ("festival", ("PeopleData", "festivals.json")), ("winter", ("City", "winter_play.json"))):
        for s in strings_in(load(*parts)):
            if s in items:
                src[s].add(name)
    for s in strings_in(load("Restaurant", "menu.json")):
        if s in items:
            src[s].add("restaurant")
    garden = load("Garden", "garden.json")
    for it in garden.get("items", []):      # (older data: the shop's own list; now the shop sells through interiors.json)
        src[it["id"]].add("garden shop")
    for c in garden["crops"]:
        src[c["yield"]].add("garden bed")
    for c in data["collections"].values():          # a completed collection's reward
        it = (c.get("reward") or {}).get("item")
        if it:
            src[it].add("collection reward")
    for pk in load("UI", "quest_scenes.json").get("pickups", []):   # a quest's pickup lying in the world
        src[pk["item"]].add("pickup " + pk.get("quest", ""))
    reset = re.search(r"void ULyudInventory::Reset\(\)(.*?)\n}", open(I.INVENTORY_CPP, encoding="utf-8").read(), re.S)
    for s in re.findall(r'TEXT\("(\w+)"\)', reset.group(1) if reset else ""):   # the clothes he starts in
        if s in items:
            src[s].add("start")
    for i in items:
        if i.startswith(("find_", "fish_")):
            src[i].add("code (corvids, catch)")
    lits = code_literals(items)
    for i, files in lits.items():
        src[i].add("code " + ", ".join(sorted(files)))

    # ---- uses
    for i, u in table_kinds().items():
        use[i] |= u
    for q in quests:
        objs = [q.get("start_on") or {}] + [o for st in q.get("stages", []) for o in st.get("objectives", [])]
        for o in objs:
            if o.get("event") in ("have", "use", "wear", "bring"):
                use[o.get("target", "").split("@", 1)[0]].add("quest %s %s" % (o["event"], q["id"]))
    for aid, a in data["acts"].items():
        if a.get("needs_item"):
            use[a["needs_item"]].add("act " + aid)
    for i in garden["sell"]:
        use[i].add("sold at the market scales")
    for c in garden["crops"]:
        use[c["seed"]].add("sown")
    if any(c.get("buys_fish") for c in load("PeopleData", "counters.json")["counters"]):
        for i in items:
            if i.startswith("fish_"):
                use[i].add("sold to the grocer")
    for g in load("PeopleData", "friends.json")["gifts"]:
        use[g["item"]].add("gift")
    for s in strings_in(load("BirdsData", "feeds.json")):
        if s in items:
            use[s].add("bird feed")
    for r in load("City", "music.json")["records"]:
        use[r["id"]].add("played on a record player")
    pieces = {p for c in data["collections"].values() for p in c.get("pieces") or []}
    for i in items & pieces:
        use[i].add("collection piece")
    for i, files in lits.items():
        files = {f for f in files if not source_only(f)}
        if files:
            use[i].add("code " + ", ".join(sorted(files)))

    useless = sorted(i for i in items if src.get(i) and not use.get(i) and not KEEPSAKE.search(i))
    if verbose:
        for i in sorted(items):
            print("%-24s src: %s\n%-24s use: %s" % (i, "; ".join(sorted(src.get(i, ()))) or "-", "", "; ".join(sorted(use.get(i, ()))) or "-"))
    for i in useless:
        print("no use  %-22s (from %s)" % (i, "; ".join(sorted(src[i]))))
    nosrc = sorted(i for i in items if not src.get(i))
    print("item_sinks_audit: %d items, %d with no source, %d with a source and no use" % (len(items), len(nosrc), len(useless)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
