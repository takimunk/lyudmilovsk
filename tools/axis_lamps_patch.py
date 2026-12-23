#!/usr/bin/env python3
"""Patch only the axis's lamps (tools/public_spaces.py axis(): the pairs across T1..T4 and at the W1 flight's top) into
Content/City/public_spaces.json, leaving every other entry as it is (the pattern of tools/sanatorium_grounds_patch.py:
the file is one generated line several branches regenerate, and a full run here without the built terrain would move
every other height). The axis's lamps are the lights of area "axis" and the "lamp" props standing under them; they are
dropped and made again, after everything else, as build() makes them. Idempotent.

  python3 tools/axis_lamps_patch.py           write
  python3 tools/axis_lamps_patch.py --check   fail if the file differs from what it would write
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import public_spaces as PS  # noqa: E402

LAMP_H = 4.7


def ours(doc):
    """The axis's lights and the lamp props under them, as (light indices, prop indices)."""
    heads = {tuple(round(v, 2) for v in l["at"]) for l in doc["lights"] if l.get("area") == "axis"}
    li = [i for i, l in enumerate(doc["lights"]) if l.get("area") == "axis"]
    pi = [i for i, p in enumerate(doc["props"]) if p["kind"] == "lamp"
          and (round(p["at"][0], 2), round(p["at"][1], 2), round(p["at"][2] + LAMP_H, 2)) in heads]
    return li, pi


def patched(doc):
    li, pi = ours(doc)
    out = dict(doc)
    out["lights"] = [l for i, l in enumerate(doc["lights"]) if i not in set(li)]
    out["props"] = [p for i, p in enumerate(doc["props"]) if i not in set(pi)]
    L = PS.Layout(PS.Plan())
    L.d["props"] = list(out["props"])
    L.d["lights"] = list(out["lights"])
    PS.axis(L)
    out["props"], out["lights"] = L.d["props"], L.d["lights"]
    return out


def main():
    check = "--check" in sys.argv
    with open(PS.OUT, encoding="utf-8") as f:
        raw = f.read()
    doc = json.loads(raw)
    out = patched(doc)
    text = json.dumps(out, ensure_ascii=False, separators=(",", ":")) + "\n"
    n = sum(1 for l in out["lights"] if l.get("area") == "axis")
    if check:
        if text != raw:
            print("axis_lamps_patch: public_spaces.json differs (run tools/axis_lamps_patch.py)")
            return 1
        print("axis_lamps_patch: up to date (%d axis lamps)" % n)
        return 0
    if text != raw:
        with open(PS.OUT, "w", encoding="utf-8") as f:
            f.write(text)
    print("axis_lamps_patch: %d axis lamps -> %s" % (n, PS.OUT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
