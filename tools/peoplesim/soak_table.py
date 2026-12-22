#!/usr/bin/env python3
"""The soak's rows as a table (tools/peoplesim/soak_people.h): python3 tools/peoplesim/soak_table.py DIR [DIR2]

DIR holds the soak's outputs (one file a part, run.sh soak <part> > DIR/<part>.txt). With DIR2 too, each cell is
"DIR -> DIR2" (main against a branch, say)."""
import glob
import os
import sys

METRICS = ["overlap", "overlap_still", "overlap_max", "furniture_stand", "furniture_walk", "seat_twin", "seat_close",
           "releases", "release_max", "release_mean"]
PARTS = ["winter1", "winter2", "spring1", "spring2", "summer1", "summer2", "autumn1", "autumn2", "storm",
         "fest1", "fest2", "fest3", "fest4"]


def rows(d):
    out = {}
    for f in glob.glob(os.path.join(d, "*.txt")):
        for line in open(f, encoding="utf-8", errors="replace"):
            w = line.split()
            if len(w) == 4 and w[0] == "SOAK":
                out[(w[1], w[2])] = w[3]
    return out


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    a = rows(sys.argv[1])
    b = rows(sys.argv[2]) if len(sys.argv) > 2 else None
    parts = [p for p in PARTS if any((p, m) in a for m in METRICS)] + sorted({k[0] for k in a} - set(PARTS))
    print("| part | " + " | ".join(METRICS) + " |")
    print("|---" * (len(METRICS) + 1) + "|")
    for p in parts:
        cells = []
        for m in METRICS:
            x = a.get((p, m), "-")
            cells.append(x if b is None else "%s → %s" % (x, b.get((p, m), "-")))
        print("| %s | %s |" % (p, " | ".join(cells)))


if __name__ == "__main__":
    main()
