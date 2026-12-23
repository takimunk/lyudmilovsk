"""Coast seats vs the built ground: how far each bench, landmark and place of south.json sits below the ground round it
(4-8 m ring, upper quartile). Build the window first: python3 tools/north_sim/river_window.py OUT -200 260 -540 320
    python3 tools/north_sim/coast_seats.py OUT [grid]
"""
import sys, os, math
sys.path.insert(0, os.path.join(os.environ.get("ROOT", os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))), "tools"))
import terrain as T, world_map as W
d = sys.argv[1]
T.GRID_X0, T.GRID_Y0 = -200, -540
T.GRID_NX, T.GRID_NY = 461, 861
T.HOLE_Y = (0, 0)
T.load(d)
def z(x, y): return T.ground_z(x, y)
if len(sys.argv) > 2 and sys.argv[2] == "grid":
    for y in range(-440, -405, 3):
        print(y, " ".join("%5.1f" % z(x, y) for x in range(100, 140, 3)))
    sys.exit()
# every seat / place on the coast: compare built ground with the mean of a ring 4-8 m round it (a cut = ground well below)
import json
sj = json.load(open(os.path.join(os.environ.get("ROOT", os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))), "unreal/Lyudmilovsk/Content/South/south.json")))
rows = []
for t in sj["things"]:
    x, y = t["x"], t["y"]
    if not (-190 < x < 250 and -530 < y < 310): continue
    if t["kind"] not in ("park_bench", "brow_bench", "picnic_table", "lighthouse", "meteo_screen", "viewer", "belvedere", "bunker", "halt_shelter", "info_board", "cliff_stair", "erratic", "litter_urn", "park_lamp", "trail_sign"): continue
    g = z(x, y)
    ring = [z(x + r * math.cos(a), y + r * math.sin(a)) for r in (4.0, 6.0, 8.0) for a in [k * math.pi / 6 for k in range(12)]]
    ring.sort()
    upper = ring[len(ring) * 3 // 4]
    rows.append((upper - g, t["id"], x, y, g, W.height(x, y), upper))
for p in sj.get("places", []):
    x, y = p.get("x"), p.get("y")
    if x is None or not (-190 < x < 250 and -530 < y < 310): continue
    g = z(x, y)
    ring = sorted(z(x + r * math.cos(a), y + r * math.sin(a)) for r in (4.0, 6.0, 8.0) for a in [k * math.pi / 6 for k in range(12)])
    rows.append((ring[len(ring) * 3 // 4] - g, "place:" + str(p.get("id")), x, y, g, W.height(x, y), ring[len(ring) * 3 // 4]))
rows.sort(reverse=True)
for r in rows[:15]:
    print("%5.2f m below ring  %-22s (%.1f, %.1f) built %.2f macro %.2f ring75 %.2f" % r)
