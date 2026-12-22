"""Placement audit of a town building's furnishing: what a visitor's eye catches as wrong at once.

    python3 blender/city/place_audit.py -- <type>[,<type>...|all] [--verbose]       (pip's bpy, or blender -b -P)

Builds each type (every variant) in memory, no export, and prints per building:

    PLACE <type>  shell <t> tris, detail <t> tris, dress <t> tris; pieces <n>; lamps <n>
    PLACE   floating <n>: <piece> at (x, y, z) <gap> m over what is under it ...
    PLACE   in wall <n>:  floor / wall pieces whose body crosses a wall of the shell at waist height
    PLACE   kit <n>:      interior_kit.check (overlapping floor pieces, blocked entrances, spots in solids)

  * floating: a prop (kind "prop": cups, books, lamps on tables...) or a floor piece whose base has nothing under it
    within 3 cm (but something within 1.9 m: with nothing under it at all it stands outdoors, on the terrain, which is
    not part of the building). Hung and ceiling pieces are not tested.
  * in wall: from the middle of a floor or wall piece, at 0.9 m over its base, rays toward each corner of its footprint
    shrunk by 6 cm; a hit on the shell (without the kit's CT_Steel collision cores) before the corner means the piece goes through a wall (wall pieces stand with
    their backs on the wall face, so their back corners are shrunk by 6 cm too and only a real crossing counts).
The numbers are the baseline for "keep the building no heavier": compare tris before and after a furnishing pass.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
_argv = sys.argv
ARGS = _argv[_argv.index("--") + 1:] if "--" in _argv else []
sys.argv = [_argv[0], "--", "--no-render"]
import build_city as bc  # noqa: E402
import citykit  # noqa: E402
import interior_kit as kit  # noqa: E402
from mathutils import Vector  # noqa: E402
from mathutils.bvhtree import BVHTree  # noqa: E402

sys.argv = _argv


def tree_of(*meshes, skip=()):
    verts, faces = [], []
    for m in meshes:
        off = len(verts)
        verts += [tuple(v) for v in m.verts]
        faces += [tuple(i + off for i in f[1]) for f in m.faces if f[0] not in skip]
    return BVHTree.FromPolygons(verts, faces) if faces else None


def audit(B):
    items = getattr(B, "kit_items", [])
    shell = tree_of(B.m, skip=("CT_Steel",))        # the kit's hidden collision cores are CT_Steel boxes in B.m
    every = tree_of(B.m, B.detail, *[d["mesh"] for d in B.dresses])
    floating, inwall = [], []
    down = Vector((0, 0, -1))
    for it in items:
        if it["kind"] not in ("prop", "floor"):
            continue
        foot = it["foot"]
        cx = sum(p[0] for p in foot) / len(foot)
        cy = sum(p[1] for p in foot) / len(foot)
        z0 = it["z0"]
        # the ground under the piece: under its middle and its corners pulled 30 % in (legs stand inside the outline)
        gaps = []
        for px, py in [(cx, cy)] + [(cx + (x - cx) * 0.7, cy + (y - cy) * 0.7) for x, y in foot]:
            h = every.ray_cast(Vector((px, py, z0 + 0.02)), down, 2.0)
            gaps.append(h[3] - 0.02 if h[0] is not None else 2.0)
        if 0.03 < min(gaps) < 1.9:          # nothing at all under it: it stands outdoors on the terrain
            floating.append("%s at (%.2f, %.2f, %.2f) %.2f m up" % (it["name"], cx, cy, z0, min(gaps)))
        if it["kind"] == "floor" and shell is not None:
            o = Vector((cx, cy, z0 + 0.9))
            for x, y in foot:
                dx, dy = x - cx, y - cy
                L = math.hypot(dx, dy)
                if L < 0.15:
                    continue
                d = Vector((dx / L, dy / L, 0))
                h = shell.ray_cast(o, d, L - 0.06)
                if h[0] is not None:
                    inwall.append("%s at (%.2f, %.2f, %.2f) crosses the shell %.2f m from its middle" % (it["name"], cx, cy, z0, h[3]))
                    break
    for it in items:
        if it["kind"] != "wall" or shell is None:
            continue
        foot = it["foot"]
        cx = sum(p[0] for p in foot) / len(foot)
        cy = sum(p[1] for p in foot) / len(foot)
        o = Vector((cx, cy, it["z0"] + min(0.9, (it["z1"] - it["z0"]) / 2)))
        for x, y in foot:
            dx, dy = x - cx, y - cy
            L = math.hypot(dx, dy)
            if L < 0.15:
                continue
            d = Vector((dx / L, dy / L, 0))
            h = shell.ray_cast(o, d, max(0.0, L - 0.08))
            if h[0] is not None and h[3] < L - 0.25:
                inwall.append("%s at (%.2f, %.2f, %.2f) wall piece crosses the shell %.2f m from its middle" % (it["name"], cx, cy, it["z0"], h[3]))
                break
    return floating, inwall


def run(type_id, verbose=False):
    mod = bc.importlib.import_module(type_id)
    variants = getattr(mod, "VARIANTS", {}) or {None: {}}
    for plot, vals in variants.items():
        for k, v in vals.items():
            setattr(mod, k, v)
        B = citykit.Building(type_id)
        mod.build(B)
        bc.lint(B)
        name = bc.variant_name(type_id, plot) if plot else type_id
        floating, inwall = audit(B)
        kc = kit.check(B)
        dress = sum(d["mesh"].tri_count() for d in B.dresses)
        print("PLACE %s  shell %d tris, detail %d tris, dress %d tris; pieces %d; lamps %d" % (
            name, B.m.tri_count(), B.detail.tri_count(), dress, len(getattr(B, "kit_items", [])), len(B.lamps)))
        for label, lst in (("floating", floating), ("in wall", inwall), ("kit", kc)):
            if lst:
                print("PLACE   %s %d%s" % (label, len(lst), "" if verbose else ": " + "; ".join(lst[:6]) + (" ..." if len(lst) > 6 else "")))
                if verbose:
                    for t in lst:
                        print("PLACE     " + t)


def main():
    names = [a for a in ARGS if not a.startswith("--")]
    types = bc.all_types() if not names or names[0] == "all" else names[0].split(",")
    for t in types:
        try:
            run(t, "--verbose" in ARGS)
        except Exception as e:          # one broken module must not hide the others' numbers
            print("PLACE %s  FAILED: %s" % (t, e))


if __name__ == "__main__":
    main()
