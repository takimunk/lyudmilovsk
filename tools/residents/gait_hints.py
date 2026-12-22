#!/usr/bin/env python3
"""What the game needs of a townsperson's generated look to pick how they walk and stand (docs/people_gaits.md):
their build (MakeHuman's weight macro) and what their model carries in the right hand (a shopping bag, a string bag,
a cane: blender/residents/accessories.py skins these to hand_r, so the body walks with Walk_Bag or leans on the cane).

    python3 tools/residents/gait_hints.py [--check]

Reads the looks exactly as blender/residents/looks.py makes them (same seed, same inputs) and writes
unreal/Lyudmilovsk/Content/PeopleData/town_gaits.json: {"people": {key: {"w": weight, "c": "bag"|"cane"}}} with the
townsfolk.json / people.json key (t_ prefix kept). Run it again whenever looks.py or the town's people change (it is
cheap: no Blender). --check: exit 1 when the committed file differs from what would be written.
"""
import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "blender", "residents"))
import looks as L  # noqa: E402

OUT = os.path.join(L.PEOPLE, "town_gaits.json")
CARRY = {"shopping_bag": "bag", "string_bag": "bag", "cane": "cane"}


def hints():
    names = L.load_names(os.path.join(ROOT, "tools", "town", "names.json"))
    looks = L.make_all(L.load_json(os.path.join(L.PEOPLE, "townsfolk.json"))["people"], L.SEED, names)
    cast = L.make_cast(L.load_json(os.path.join(L.PEOPLE, "people.json"))["people"], L.SEED, names)
    out = {}
    for key, lk in list(looks.items()) + list(cast.items()):
        h = {"w": round(float(lk["macro"]["weight"]), 2)}
        carry = [CARRY[a] for a in lk.get("accessories") or [] if a in CARRY]
        if carry:
            h["c"] = "cane" if "cane" in carry else carry[0]
        out[key] = h
    return {"_doc": "Made by tools/residents/gait_hints.py from blender/residents/looks.py (do not edit): each "
                    "generated person's build (w: MakeHuman weight 0..1) and what their model carries in the right "
                    "hand (c). UPeopleLifeSubsystem picks their walk and idles by it (docs/people_gaits.md).",
            "people": dict(sorted(out.items()))}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    text = json.dumps(hints(), indent=0, sort_keys=False, ensure_ascii=False) + "\n"
    if a.check:
        old = open(OUT, encoding="utf-8").read() if os.path.isfile(OUT) else ""
        if old != text:
            print("gait_hints: %s is stale: run tools/residents/gait_hints.py" % os.path.relpath(OUT, ROOT))
            sys.exit(1)
        print("gait_hints: up to date")
        return
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(text)
    d = json.loads(text)["people"]
    heavy = sum(1 for v in d.values() if v["w"] >= 0.72)
    print("gait_hints: %d people (%d heavy, %d bags, %d canes) -> %s" % (
        len(d), heavy, sum(1 for v in d.values() if v.get("c") == "bag"), sum(1 for v in d.values() if v.get("c") == "cane"),
        os.path.relpath(OUT, ROOT)))


if __name__ == "__main__":
    main()
