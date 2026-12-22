#!/usr/bin/env python3
"""Where the poplar fluff lies in drifts (docs/festivals.md "Poplar fluff"): the lines it gathers along in June.

The down settles where the air stops: against the kerb of the lanes at the foot of W2..W5 (on the asphalt side, the
kerb's 10 cm step) and in the corner where the lane meets the wall's face. Built from the city plan's own bays
(tools/city_plan.py wall_bays, LANE_W: exactly where tools/city_mesh.py lays the lanes and their kerbs), so it runs
anywhere; rerun it after tools/city_plan.py moved the walls.

Writes Content/City/fluff_drifts.json: {"lines": [{"a": [Unreal cm], "b": [Unreal cm], "out": [x, y], "kind"}]}: a
segment on the ground (the asphalt's top) and the way away from the step it lies against (the fluff spreads that way).
ULyudPoplarFluffSubsystem lays tufts along the lines near the camera.

  python3 tools/town_fluff.py            writes the file
  python3 tools/town_fluff.py --check    exits 1 if the file is not what the plan gives now
"""
import json
import math
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import city_plan as C  # noqa: E402

CITY = os.path.join(ROOT, "unreal/Lyudmilovsk/Content/City")
OUT = os.path.join(CITY, "fluff_drifts.json")
ASPHALT_TOP = 0.05     # the lane's top over the bay's lower level (tools/city_mesh.py lanes())


def build():
    with open(os.path.join(CITY, "city_plan.json"), encoding="utf-8") as f:
        face_y = json.load(f)["portal_face_y"]
    lines = []
    for i in range(1, len(C.WALLS)):
        for b in C.wall_bays(i):
            if b["mask"] < 0.999 or b["kind"] == "plot":
                continue
            ax, ay = b["p1"][0] - b["p0"][0], b["p1"][1] - b["p0"][1]
            l = math.hypot(ax, ay) or 1.0
            ax, ay = ax / l, ay / l
            nx, ny = ay, -ax                          # seaward (tools/city_mesh.py _frame)
            z = b["lower"] + ASPHALT_TOP

            def at(u, s):
                return C.ue((b["mid"][0] + ax * u + nx * s, b["mid"][1] + ay * u + ny * s, z), face_y)

            half = l / 2.0
            # against the kerb on the lane's side: it spreads back toward the wall
            lines.append({"a": at(-half, C.LANE_W), "b": at(half, C.LANE_W), "out": [round(-nx, 4), round(-ny, 4)], "kind": "kerb"})
            # in the corner at the wall's foot (not where a stair comes down to the lane): it spreads seaward
            if b["kind"] not in ("stair", "grand"):
                lines.append({"a": at(-half, 0.0), "b": at(half, 0.0), "out": [round(nx, 4), round(ny, 4)], "kind": "wall"})
    return {"_doc": "tools/town_fluff.py: where the poplar fluff drifts in June (Unreal cm; out = the way it spreads from "
                    "the step it lies against). Read by ULyudPoplarFluffSubsystem.", "lines": lines}


def main():
    data = build()
    text = json.dumps(data, ensure_ascii=False, separators=(",", ":")) + "\n"
    if "--check" in sys.argv:
        try:
            with open(OUT, encoding="utf-8") as f:
                old = f.read()
        except OSError:
            old = ""
        if old != text:
            print("town_fluff: %s is not what the plan gives (python3 tools/town_fluff.py)" % OUT)
            return 1
        print("town_fluff: ok (%d lines)" % len(data["lines"]))
        return 0
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(text)
    km = sum(math.dist(x["a"][:2], x["b"][:2]) for x in data["lines"]) / 1e5
    print("town_fluff: %d lines, %.2f km -> %s" % (len(data["lines"]), km, OUT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
