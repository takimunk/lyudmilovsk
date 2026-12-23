#!/usr/bin/env python3
"""Patch only the sanatorium's grounds (tools/public_spaces.py sanatorium_grounds) into Content/City/public_spaces.json
the spots of Content/PeopleData/town_plan.json and their places in Content/PeopleData/town_places.json (as
tools/town/town_life.py makes them from town_plan's spots), leaving every other entry as it is.

public_spaces.json is one generated line that several branches regenerate, and a full run here (no built terrain:
Saved/World/terrain_out.bin) would move every other height. This runs the one function, drops whatever lay in the
grounds' box before (Unreal metres SAN_BOX, the T5 strip from the W5 edge to behind the sanatorium) and splices the
new entries in. Idempotent: run it again after a change and only the grounds change.

  python3 tools/sanatorium_grounds_patch.py           write
  python3 tools/sanatorium_grounds_patch.py --check   fail if the files differ from what it would write
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import public_spaces as PS  # noqa: E402
sys.path.insert(0, os.path.join(HERE, "town"))
import town_life as TL  # noqa: E402
import axis_lamps_patch as AX  # noqa: E402

PLACES = os.path.join(PS.CONTENT, "PeopleData", "town_places.json")
PREFIX = "S-BENCH-SAN"

SAN_BOX = (-800.0, -600.0, 1170.0, 1345.0, -12.0, 10.0)   # x0, x1, y0, y1, z0, z1 (Unreal metres; T5 is at z -8)
KEYS = ("boxes", "props", "plants", "trees", "spots", "lights")


def _pos(e):
    for k in ("c", "at", "pos"):
        if k in e:
            return e[k]
    return None


def inside(e):
    q = _pos(e)
    x0, x1, y0, y1, z0, z1 = SAN_BOX
    return q is not None and x0 <= q[0] <= x1 and y0 <= q[1] <= y1 and z0 <= q[2] <= z1


def grounds():
    L = PS.Layout(PS.Plan())
    PS.sanatorium_grounds(L)
    for k in KEYS:
        for e in L.d[k]:
            assert inside(e), (k, e)
    return L.d


def patched(doc, new):
    """The grounds' entries where build() puts them: at the end, but before the axis's lamps (made after the grounds,
    tools/axis_lamps_patch.py), so the two patches agree whichever runs last."""
    out = dict(doc)
    li, pi = AX.ours(doc)
    tail = {"lights": {id(doc["lights"][i]) for i in li}, "props": {id(doc["props"][i]) for i in pi}}
    for k in KEYS:
        kept = [e for e in doc.get(k, []) if not inside(e)]
        last = [e for e in kept if id(e) in tail.get(k, ())]
        out[k] = [e for e in kept if id(e) not in tail.get(k, ())] + new[k] + last
    return out


def main():
    check = "--check" in sys.argv
    with open(PS.OUT, encoding="utf-8") as f:
        raw = f.read()
    doc = json.loads(raw)
    new = grounds()
    out = patched(doc, new)
    text = json.dumps(out, ensure_ascii=False, separators=(",", ":")) + "\n"
    with open(PS.TOWN_PLAN, encoding="utf-8") as f:
        traw = f.read()
    tp = json.loads(traw)
    tp["spots"] = [s for s in tp.get("spots", []) if not inside(s)] + new["spots"]
    ttext = json.dumps(tp, ensure_ascii=False, indent=1) + "\n"
    with open(PLACES, encoding="utf-8") as f:
        praw = f.read()
    pl = json.loads(praw)
    mine = {s_["id"] for s_ in new["spots"]}
    keep = [q for q in pl["places"] if not q["id"].startswith(PREFIX) and q["id"] not in mine]
    at_ = max([i + 1 for i, q in enumerate(keep) if q["id"].startswith("S-BENCH-")] or [len(keep)])
    ours = [{"id": s_["id"], "kind": s_["kind"], "pos": s_["pos"], "yaw": s_.get("yaw", 0.0), "island": 0,
             "slots": TL.spot_slots(s_, s_["pos"], s_)} for s_ in new["spots"]]
    pl["places"] = keep[:at_] + ours + keep[at_:]
    ptext = json.dumps(pl, ensure_ascii=False, indent=1) + "\n"
    if check:
        bad = [p for p, a, b in ((PS.OUT, raw, text), (PS.TOWN_PLAN, traw, ttext), (PLACES, praw, ptext)) if a != b]
        if bad:
            print("sanatorium_grounds_patch: stale: %s" % ", ".join(bad))
            return 1
        print("sanatorium_grounds_patch: up to date (%s)" % ", ".join("%d %s" % (len(new[k]), k) for k in KEYS))
        return 0
    with open(PS.OUT, "w", encoding="utf-8") as f:
        f.write(text)
    with open(PS.TOWN_PLAN, "w", encoding="utf-8") as f:
        f.write(ttext)
    with open(PLACES, "w", encoding="utf-8") as f:
        f.write(ptext)
    print("sanatorium_grounds_patch: wrote %s" % ", ".join("%d %s" % (len(new[k]), k) for k in KEYS))
    return 0


if __name__ == "__main__":
    sys.exit(main())
