"""Proof that a change to tools/world_map.py touches only the cable car's sight line strip to the Akademgorodok
(world_map.academ_view_cover, docs/south.md "The cable car's sight line"): dump what world_map gives the builds in two
checkouts and compare them outside the strip (ACADEM_VIEW_OUT metres of the line).

  python3 tools/world_map_strip_compare.py snapshot <base checkout>/tools before.pkl     # ~1.5 min each
  python3 tools/world_map_strip_compare.py snapshot tools after.pkl
  python3 tools/world_map_strip_compare.py compare before.pkl after.pkl tools            # exits 1 on a difference outside

Both checkouts need Content/Transport/network_built.json (python3 tools/transport.py) for the same pylons.
"""
import pickle
import sys

PLAIN = ("tracks", "woods", "path_points", "south_trails", "grass_patches", "coast_plants", "alley_trees", "plots",
         "tree_strips", "cable_car", "academ")


def snapshot(tools, out_path):
    sys.path.insert(0, tools)
    import world_map as W
    import forest_cover as F
    import terrain as T
    import city_plan as C
    import south as S
    out = {"forests": W.forests(), "forest_mix": {k: list(v) for k, v in W.FOREST_MIX.items()}, "fcv": F.grid()}
    out["height_keepflat"] = [(x, y, W.height(x, y), W.keep_flat(x, y))
                              for y in range(int(W.Y_MIN), int(W.Y_MAX) + 1, 10)
                              for x in range(int(W.X_MIN), int(W.X_MAX) + 1, 10)]
    for k, f in (("tracks", T.tracks), ("woods", T._woods), ("path_points", W.path_points), ("south_trails", S.trails),
                 ("grass_patches", W.grass_patches), ("coast_plants", W.coast_plants), ("alley_trees", W.alley_trees),
                 ("plots", C.plots), ("tree_strips", C.tree_strips), ("cable_car", W.cable_car)):
        out[k] = f()
    out["academ"] = (W.academ(), W.academ_z(), W.diner())
    with open(out_path, "wb") as f:
        pickle.dump(out, f)
    print("snapshot %s: %d forest tiles" % (out_path, len(out["forests"])))


def compare(before, after, tools):
    sys.path.insert(0, tools)
    import world_map as W
    with open(before, "rb") as f:
        B = pickle.load(f)
    with open(after, "rb") as f:
        A = pickle.load(f)

    def in_strip(x, y):
        return W.academ_view_dist(x, y) < W.ACADEM_VIEW_OUT

    def rect_in_strip(t):
        x, y, hx, hy = t[:4]
        return any(in_strip(x - hx + 2 * hx * i / 8, y - hy + 2 * hy * j / 8) for i in range(9) for j in range(9))

    bad = 0
    fb = [t for t in B["forests"] if not rect_in_strip(t)]
    fa = [t for t in A["forests"] if not rect_in_strip(t)]
    print("forests(): %d tiles before, %d after; outside the strip %d vs %d, identical (every field, seed too): %s; "
          "their counts %d vs %d" % (len(B["forests"]), len(A["forests"]), len(fb), len(fa), fb == fa,
                                     sum(t[5] for t in fb), sum(t[5] for t in fa)))
    bad += fb != fa
    for name, src in (("before", B), ("after", A)):
        print("  in the strip, %-6s (x, y, hx, hy, mix, count, seed): %s" % (name, [
            (round(t[0]), round(t[1]), round(t[2]), round(t[3]), t[4], t[5], t[9])
            for t in src["forests"] if rect_in_strip(t)]))
    same = B["forest_mix"] == A["forest_mix"]
    print("FOREST_MIX identical: %s" % same)
    bad += not same
    nx, ny, x0, y0, vb = B["fcv"]
    va = A["fcv"][4]
    if B["fcv"][:4] != A["fcv"][:4]:
        print("forest_cover.fcv: the grid itself changed")
        bad += 1
    else:
        n = [0, 0, 0, 0]                                  # outside: samples, differing; inside: samples, differing
        for j in range(ny):
            for i in range(nx):
                k = j * nx + i
                o = 2 if in_strip(x0 + i * 8.0, y0 + j * 8.0) else 0
                n[o] += 1
                n[o + 1] += vb[k] != va[k]
        print("forest_cover.fcv (%d x %d, 8 m): outside the strip %d samples, %d differ; in the strip %d samples, "
              "%d differ" % (nx, ny, n[0], n[1], n[2], n[3]))
        bad += n[1] > 0
    hd = sum(1 for p, q in zip(B["height_keepflat"], A["height_keepflat"]) if p != q)
    print("height / keep_flat, %d samples every 10 m over the whole map: %d differ" % (len(B["height_keepflat"]), hd))
    bad += hd > 0
    for k in PLAIN:
        eq = B[k] == A[k]
        print("%-14s identical: %s" % (k, eq))
        bad += not eq
    print("RESULT: %s (%d failing checks outside the strip)" % ("PASS" if bad == 0 else "FAIL", bad))
    return bad


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "snapshot":
        snapshot(sys.argv[2], sys.argv[3])
    elif len(sys.argv) == 5 and sys.argv[1] == "compare":
        sys.exit(1 if compare(*sys.argv[2:5]) else 0)
    else:
        sys.exit(__doc__)
