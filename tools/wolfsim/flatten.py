"""wolves.json -> a flat text file the engine-free wolf pack test reads (tools/wolfsim/run.sh)."""
import json
import sys

d = json.load(open(sys.argv[1], encoding="utf-8"))
out = open(sys.argv[2], "w")
out.write("den %f %f %f\n" % (d["den"]["x"], d["den"]["y"], d["den"]["r"]))
for r in d["rocks"]:
    out.write("rock %s %f %f %f\n" % (r["id"], r["x"], r["y"], r["z"]))
for k, pts in d["routes"].items():
    a, b = k.split("-")
    out.write("route %s %s %d %s\n" % (a, b, len(pts), " ".join("%f %f" % (p[0], p[1]) for p in pts)))
for w in d["pack"]:
    out.write("wolf %s %s %d %f %s %f\n" % (w["id"], w["role"], w["coat"], w["size"], w["voice"], w["pitch"]))
