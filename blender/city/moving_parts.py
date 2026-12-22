"""Doors, drawers and sashes that move (docs/city_interiors.md "Doors, drawers and sashes that move").

A kit piece draws the leaf that may open inside `with p.group(name):` (interior_kit: the wardrobe's two leaves, a kitchen
cupboard's door); a thing that opens it (_homekit.wardrobe_thing, cupboard_thing, window_latch, a building's own drawer)
calls one of the functions here, which

  * takes those faces out of the building's detail mesh (B.part_cuts, swept by B.cut_parts() once the type is built) and
    puts an inside behind them (the hanging rail and the coats of a wardrobe, the shelf and the jars of a cupboard), so the
    room shows what the leaf uncovers;
  * keeps the leaf as a small mesh of its own, in its own frame with the pivot at the origin (the hinge's line, the slide's
    start): one mesh per part TYPE, named after its geometry's hash, so every wardrobe of the same size and wood shares
    SM_CityPart_<type> (build_city.py writes blender/export/city/parts/<type>.glb; import_city.py imports it to
    /Game/City/Parts);
  * records the instance in B.parts (the building's json "parts"): its thing, type, pivot (building frame), kit yaw, the
    motion (swing: degrees about the part's z, + counter-clockwise from above; tilt: degrees about its x; slide: metres
    toward its front, -y) and the grip (where the hand takes it, building frame). tools/city/interiors.py carries them
    onto the thing in Content/City/interiors.json in Unreal terms; ULyudCityParts places and moves them.

Part frame = the piece's frame (front -y, z up) moved to the pivot; the instance's yaw is the piece's.
"""
import hashlib
import math
import random

import interior_kit as kit
from citykit import Mesh, geom

WARDROBE_SWING = 100.0      # degrees a wardrobe's leaf opens
CUPBOARD_SWING = 100.0
CASEMENT_SWING = 78.0       # an inner casement, into the room
BALCONY_SWING = 88.0
VENT_TILT = 16.0            # a bottom-hung vent, its top into the room
DRAWER_SLIDE = 0.32


# ------------------------------------------------------------------------------------------------ records
def find_piece(B, name, x, y, z, yaw, tol=0.02):
    """The kit piece `name` placed at (x, y, z, yaw) that drew groups (the latest one), or None."""
    for it in reversed(getattr(B, "kit_items", [])):
        if it["name"] != name or "at" not in it:
            continue
        ax, ay, az, ayaw = it["at"]
        if abs(ax - x) < tol and abs(ay - y) < tol and abs(az - z) < tol and abs((ayaw - yaw + 180.0) % 360.0 - 180.0) < 0.5:
            return it
    return None


def _type_name(base, m):
    """base + a short hash of the geometry: the same leaf anywhere in town is one mesh, a different one never shares."""
    h = hashlib.sha1()
    for mat, idx, uv in m.faces:
        h.update(mat.encode())
        for i, t in zip(idx, uv):
            v = m.verts[i]
            h.update(("%.4f,%.4f,%.4f,%.3f,%.3f;" % (v[0], v[1], v[2], t[0], t[1])).encode())
    return "%s_%s" % (base, h.hexdigest()[:6])


def _shifted(faces, verts, pivot):
    """A Mesh of faces (records of a local mesh with `verts`) moved so that `pivot` is the origin."""
    m = Mesh()
    px, py, pz = pivot
    for mat, idx, uv in faces:
        m.face(mat, [(verts[i][0] - px, verts[i][1] - py, verts[i][2] - pz) for i in idx], list(uv))
    return m


def add_part(B, tid, pid, base, m, at, pivot, motion, grip=None):
    """Records one moving part: m = its mesh in the piece's local frame moved to the pivot (pivot at 0), at = the piece's
    (x, y, z, yaw), pivot / grip = local points of the piece, motion = {"swing" | "tilt" | "slide": amount}."""
    x, y, z, yaw = at
    fr = geom.Frame(x, y, math.radians(yaw), oz=z)
    ptype = _type_name(base, m)
    B.part_meshes.setdefault(ptype, m)
    rec = {"id": "%s/%s" % (tid, pid), "thing": tid, "type": ptype,
           "pos": [round(v, 4) for v in fr(pivot)], "yaw": round(yaw % 360.0, 3)}
    for k, v in motion.items():
        rec[k] = round(v, 3)
    if grip is not None:
        rec["grip"] = [round(v, 3) for v in fr(grip)]
    if any(p["id"] == rec["id"] for p in B.parts):
        raise ValueError("part %s twice in %s" % (rec["id"], B.type))
    B.parts.append(rec)
    return rec


def _take(B, it, tid, pid, group, base, pivot, motion, grip=None):
    """A group of a placed piece becomes a part: its faces are cut from the detail, its mesh kept and recorded."""
    loc = it["local"]
    recs = it["groups"].get(group)
    if not recs:
        raise ValueError("%s: piece %s has no group %s" % (tid, it["name"], group))
    faces = [loc.faces[i] for i, _ in recs]
    B.part_cuts.append((it["target"], [f for _, f in recs]))
    return add_part(B, tid, pid, base, _shifted(faces, loc.verts, pivot), it["at"], pivot, motion, grip)


def _cut(B, it, group):
    recs = it["groups"].get(group) or []
    B.part_cuts.append((it["target"], [f for _, f in recs]))


def _recore(B, it, boxes):
    """The piece's collision boxes are replaced by `boxes` (local): an open leaf must not show the hidden box behind it.
    The shut leaves block the hero themselves (ULyudCityParts gives the parts a pawn-only collision)."""
    B.part_cuts.append((B.m, list(it.get("core_faces") or [])))
    if it.get("solid"):
        for bx in boxes:
            if bx[1] - bx[0] > 0.005 and bx[3] - bx[2] > 0.005:
                kit.add_core(B, it["frame"], it["at"][2], bx)


def _hollow(p, mat, x0, x1, y0, y1, z0, z1, faces="xXYzZ"):
    """The inside faces of a box (wound to face in): the open side is the one left out of `faces` (default the front)."""
    tmp = Mesh()
    geom.box(tmp, mat, x0, x1, y0, y1, z0, z1, faces=faces)
    for mt, idx, _ in tmp.faces:
        p.face(mt, [tmp.verts[i] for i in reversed(idx)])


# ------------------------------------------------------------------------------------------------ wardrobe
def wardrobe_doors(B, tid, x, y, z, yaw):
    """The kit.wardrobe at (x, y, z, yaw) opens: its two leaves become parts (hinged at the outer edges, swinging out),
    the carcass's face behind them an inside: a back, a hanging rail with coats, a shelf with a hat box. False (and nothing
    changed) when no such wardrobe was drawn there."""
    it = find_piece(B, "wardrobe", x, y, z, yaw)
    if it is None or it.get("moved"):
        return False
    prm = it["params"]
    w, h, d, mat = prm["size_w"], prm["size_h"], prm["size_d"], prm["mat"]
    yf = -d - 0.012                                   # the leaves' front face: the hinge on its outer corner
    _take(B, it, tid, "door_l", "door_l", "wardrobe_leaf_l", (-w / 2 + 0.02, yf, 0.0), {"swing": -WARDROBE_SWING},
          grip=(-0.045, -d - 0.032, 1.0))
    _take(B, it, tid, "door_r", "door_r", "wardrobe_leaf_r", (w / 2 - 0.02, yf, 0.0), {"swing": WARDROBE_SWING},
          grip=(0.045, -d - 0.032, 1.0))
    _cut(B, it, "front")
    it["moved"] = True
    # collision: a slab behind the inside's back and one behind each inner side (the shut leaves block the front)
    _recore(B, it, [(-w / 2 + 0.02, w / 2 - 0.02, -0.028, -0.004, 0.15, h - 0.1),
                    (-w / 2 + 0.002, -w / 2 + 0.018, -d + 0.004, -0.004, 0.15, h - 0.1),
                    (w / 2 - 0.018, w / 2 - 0.002, -d + 0.004, -0.004, 0.15, h - 0.1)])
    # the inside: a plywood box open to the front, the rail under a shelf, coats on hangers, a hat box and a folded blanket
    p = kit._P(B, x, y, z, yaw, "wardrobe_inside")
    p.kind = "prop"
    xi0, xi1, zi0, zi1, yb = -w / 2 + 0.02, w / 2 - 0.02, 0.13, h - 0.09, -0.03
    _hollow(p, kit.WOODL, xi0, xi1, -d, yb, zi0, zi1)
    hs = h - 0.42
    p.box(kit.WOODL, xi0, xi1, -d + 0.02, yb, hs, hs + 0.02, f="yZz")
    ym = (-d + yb) / 2
    p.rod(kit.ALU, (xi0, ym, hs - 0.07), (xi1, ym, hs - 0.07), 0.02, 5)
    rnd = random.Random("%s|%.2f|%.2f" % (tid, x, y))
    n = max(2, int((xi1 - xi0) / 0.17))
    cols = ["CT_PlasterBlue", "CT_Leather", "CT_PlasterGreen", "CT_PlasterRed", "CT_Paper", "CT_PlasterYellow", "CT_Rubber"]
    rnd.shuffle(cols)
    for k in range(n):
        xc = xi0 + (k + 0.5) * (xi1 - xi0) / n
        top = hs - 0.11
        low = top - (0.7 + 0.35 * rnd.random())
        hw, t = 0.19 + 0.03 * rnd.random(), 0.03 + 0.02 * rnd.random()
        # a coat seen from its side: a neck under the hanger's hook, sloping shoulders, a fuller chest, the hem a little wider
        rings = [kit._ring_rect(xc - t * 0.8, xc + t * 0.8, ym - hw - 0.02, ym + hw + 0.02, low),
                 kit._ring_rect(xc - t, xc + t, ym - hw, ym + hw, top - 0.12),
                 kit._ring_rect(xc - t * 0.8, xc + t * 0.8, ym - hw + 0.04, ym + hw - 0.04, top - 0.04),
                 kit._ring_rect(xc - 0.012, xc + 0.012, ym - 0.06, ym + 0.06, top)]
        p.loft(cols[k % len(cols)], rings, top=True, bottom=True)
        # the hanger: a bar across the shoulders and the hook up to the rail
        p.rod(kit.WOOD, (xc, ym - hw + 0.03, top - 0.035), (xc, ym + hw - 0.03, top - 0.035), 0.012, 4)
        p.rod(kit.STEEL, (xc, ym, top), (xc, ym, hs - 0.06), 0.006, 3)
    p.cyl("CT_PlasterPink", xi0 + 0.2, ym, hs + 0.02, hs + 0.2, 0.15, 8)
    p.cushion("CT_PlasterYellow", xi1 - 0.42, xi1 - 0.06, -d + 0.08, yb - 0.04, hs + 0.02, hs + 0.14, 0.015)
    p.done()
    return True


# ------------------------------------------------------------------------------------------------ kitchen cupboard
def cupboard_door(B, tid, x, y, z, yaw, k):
    """Module k (a cupboard) of the kit.kitchen_unit at (x, y, z, yaw) opens: its door becomes a part (hinged on the side
    away from its handle), the carcass's face behind it an inside with a shelf, jars and a pan. False when no such unit."""
    it = find_piece(B, "kitchen_unit", x, y, z, yaw)
    if it is None or ("door_%d" % k) not in it["groups"] or it.get("moved_%d" % k):
        return False
    mods = it["params"]["modules"].split(",")
    mat = it["params"]["mat"]
    a = -0.3 * len(mods) + 0.6 * k
    b = a + 0.6
    _take(B, it, tid, "door", "door_%d" % k, "cupboard_door", (b - 0.03, -0.592, 0.0), {"swing": CUPBOARD_SWING},
          grip=(a + 0.1, -0.61, 0.76))
    _cut(B, it, "front_%d" % k)
    it["moved_%d" % k] = True
    # collision: the run's box less this module, whose own is a slab behind its inside's back (the shut door blocks the
    # front); a second cupboard of the same run that opens too narrows these again (its own call)
    x0r = -0.3 * len(mods)
    left = [c for c in (it.get("cores_now") or [(x0r + 0.02, -x0r - 0.02, -0.56, -0.02, 0.15, 0.84)])]
    boxes = []
    for c in left:
        if c[1] <= a or c[0] >= b or c[2] > -0.1:
            boxes.append(c)
            continue
        boxes += [(c[0], a + 0.01, c[2], c[3], c[4], c[5]), (b - 0.01, c[1], c[2], c[3], c[4], c[5])]
    boxes.append((a + 0.03, b - 0.03, -0.048, -0.02, 0.15, 0.84))
    it["cores_now"] = boxes
    _recore(B, it, boxes)
    it["core_faces"] = B.m.faces[len(B.m.faces) - sum(6 for bx in boxes if bx[1] - bx[0] > 0.005 and bx[3] - bx[2] > 0.005):] \
        if it.get("solid") else []
    p = kit._P(B, x, y, z, yaw, "cupboard_inside")
    p.kind = "prop"
    _hollow(p, mat, a + 0.03, b - 0.03, -0.58, -0.05, 0.14, 0.82)
    p.box(mat, a + 0.03, b - 0.03, -0.57, -0.06, 0.47, 0.49, f="yZz")
    rnd = random.Random("%s|%.2f|%.2f" % (tid, x, y))
    jars = [("CT_PlasterYellow", "CT_PlasterRed"), ("CT_TileWhite", "CT_PlasterBlue"), ("CT_PlasterGreen", "CT_SteelWhite"),
            ("CT_Paper", "CT_PlasterRed")]
    rnd.shuffle(jars)
    for j in range(3):
        cx = a + 0.12 + j * 0.17 + 0.02 * rnd.random()
        hj = 0.12 + 0.07 * rnd.random()
        body, lid = jars[j]
        cy = -0.3 + 0.08 * rnd.random()
        p.cyl(body, cx, cy, 0.49, 0.49 + hj, 0.045, 8, top=False)
        p.cyl(lid, cx, cy, 0.49 + hj, 0.49 + hj + 0.02, 0.048, 8)
    # a pan and a stack of plates on the bottom
    p.cyl(kit.ALU, a + 0.2, -0.32, 0.14, 0.26, 0.11, 10, top=False)
    p.cyl(kit.ALU, a + 0.2, -0.32, 0.14, 0.141, 0.105, 10)
    p.cyl("CT_TileWhite", b - 0.17, -0.3, 0.14, 0.2, 0.1, 10)
    p.done()
    return True


# ------------------------------------------------------------------------------------------------ window sash
def _ring(p, mat, x0, x1, z0, z1, fw, y0, y1, bar=False):
    """A painted frame ring (four bars fw wide, y0..y1 deep) round x0..x1 x z0..z1; bar: a glazing bar a third down."""
    p.box(mat, x0, x0 + fw, y0, y1, z0, z1, f="xXyYzZ")
    p.box(mat, x1 - fw, x1, y0, y1, z0, z1, f="xXyYzZ")
    p.box(mat, x0 + fw, x1 - fw, y0, y1, z0, z0 + fw, f="yYZ")
    p.box(mat, x0 + fw, x1 - fw, y0, y1, z1 - fw, z1, f="yYz")
    if bar:
        zb = z1 - (z1 - z0 - 2 * fw) / 3
        p.box(mat, x0 + fw, x1 - fw, y0 + 0.012, y1 - 0.012, zb - 0.015, zb + 0.015, f="yYzZ")


def sash(B, tid, x, y, z, yaw, ww, wh, zc, what="window"):
    """The inner window of a window that opens (_homekit.window_latch), in the reveal just behind the wall's inner face,
    as the double windows of the town's flats have it: a fixed painted frame (detail) and one leaf that opens (a part):
    a casement up to 0.65 m wide and 1.6 m high on the left of a window (seen from the room), a balcony door up to 0.8 m
    wide over the whole height, a vent (the fortochka) up to 0.7 x 0.55 m at the top left. The leaf has a pane that shows
    the room-side sky (CT_WindowIn, as the card behind it) and its lever on the free stile (a vent's on its top rail).
    (x, y, z, yaw): the inner face's point at the window's middle, on the floor z, facing into the room (local +y toward
    the glass); ww x wh the window's size, zc its middle over z. A casement and a balcony door hinge on the left and swing
    in, a vent is bottom-hung and tilts its top in."""
    ox0, ox1, oz0, oz1 = -ww / 2 + 0.004, ww / 2 - 0.004, zc - wh / 2 + 0.004, zc + wh / 2 - 0.004
    W, H = ox1 - ox0, oz1 - oz0
    if what == "balcony_door":
        cw, ch, top = min(W, 0.8), H, False
    elif what == "vent":
        cw, ch, top = min(W, 0.7), min(H, 0.55), True
    else:
        cw, ch, top = (W if W <= 0.9 else min(0.65, W / 2)), min(H, 1.6), False
    cx0, cx1 = ox0, ox0 + cw
    cz0, cz1 = (oz1 - ch, oz1) if top else (oz0, oz0 + ch)
    fm = "CT_SteelWhite"
    fw = min(0.055, cw * 0.12, ch * 0.12)
    y0, y1 = 0.005, 0.05
    # the fixed frame round what the leaf leaves of the opening (a little thinner: never a face in the leaf's planes)
    rest = []
    if cx1 < ox1 - 0.05:
        rest.append((cx1, ox1, oz0, oz1))
    if cz1 < oz1 - 0.05 and not top:
        rest.append((cx0, cx1, cz1, oz1))
    if cz0 > oz0 + 0.05 and top:
        rest.append((cx0, cx1, oz0, cz0))
    if rest:
        f = kit._P(B, x, y, z, yaw, "window_frame")
        f.kind = "prop"
        for (a0, a1, b0, b1) in rest:
            _ring(f, fm, a0, a1, b0, b1, min(fw, (a1 - a0) * 0.2, (b1 - b0) * 0.2), y0 + 0.006, y1 - 0.006,
                  bar=(b1 - b0) > 1.0)
        f.done()
    # the leaf
    p = kit._P(B, x, y, z, yaw, "window_sash")
    p.kind = "prop"
    _ring(p, fm, cx0, cx1, cz0, cz1, fw, y0, y1, bar=what != "vent" and ch > 1.0)
    # the pane, both ways (it is seen edge-on and from behind when open): u left to right from the room, v up
    ym = (y0 + y1) / 2
    a0, a1, b0, b1 = cx0 + fw, cx1 - fw, cz0 + fw, cz1 - fw
    p.m.face("CT_WindowIn", [(a0, ym, b0), (a1, ym, b0), (a1, ym, b1), (a0, ym, b1)], [(0, 0), (1, 0), (1, 1), (0, 1)])
    p.m.face("CT_WindowIn", [(a1, ym, b0), (a0, ym, b0), (a0, ym, b1), (a1, ym, b1)], [(0, 0), (1, 0), (1, 1), (0, 1)])
    # the lever: on the free stile (a casement, a door), on the top rail's middle (a vent)
    if what == "vent":
        hx, hz = (cx0 + cx1) / 2, cz1 - fw / 2
        p.box(kit.ALU, hx - 0.04, hx + 0.04, y0 - 0.02, y0, hz - 0.015, hz + 0.015, f="xXyzZ")
        p.box(kit.ALU, hx - 0.012, hx + 0.012, y0 - 0.05, y0 - 0.02, hz - 0.07, hz - 0.04, f="xXyzZ")
        grip = (hx, y0 - 0.04, hz - 0.05)
        pivot, motion = ((cx0 + cx1) / 2, y0, cz0), {"tilt": VENT_TILT}
    else:
        hx, hz = cx1 - fw / 2, min(cz0 + ch * 0.55, max(cz0 + 0.3, 1.45))
        p.box(kit.ALU, hx - 0.015, hx + 0.015, y0 - 0.02, y0, hz - 0.04, hz + 0.04, f="xXyzZ")
        p.box(kit.ALU, hx - 0.012, hx + 0.012, y0 - 0.05, y0 - 0.02, hz - 0.11, hz - 0.08, f="xXyzZ")
        grip = (hx, y0 - 0.04, hz - 0.06)
        pivot = (cx0, y0, 0.0)
        motion = {"swing": -(BALCONY_SWING if what == "balcony_door" else CASEMENT_SWING)}
    m = p.part_only()
    px, py, pz = pivot
    m.verts = [(v[0] - px, v[1] - py, v[2] - pz) for v in m.verts]
    return add_part(B, tid, "sash", "window_sash", m, (x, y, z, yaw), pivot, motion, grip)


# ------------------------------------------------------------------------------------------------ drawer
def drawer(B, tid, it, group, pivot, w, depth, z0, z1, contents="CT_PlasterBlue", slide=DRAWER_SLIDE, grip=None):
    """A drawer front drawn in `group` of the placed piece `it` (front face toward -y local) slides out toward the front:
    the front and a drawer box behind it (w wide, `depth` deep, z0..z1) are the part; a dark opening is left in the piece's
    face behind the front (a few mm proud of it, so the drawer's gap reads as dark, never the face it was drawn on)."""
    loc = it["local"]
    recs = it["groups"][group]
    m = _shifted([loc.faces[i] for i, _ in recs], loc.verts, pivot)
    # the box behind the front: outer and inner sides, the bottom, the back; open on top; a folded cloth inside
    q = kit._P(B, 0.0, 0.0, 0.0, 0.0, "drawer_box")
    px, py, pz = pivot
    bx0, bx1, by0, by1 = -w / 2 + 0.02 - px, w / 2 - 0.02 - px, 0.0 - py, depth - py
    bz0, bz1 = z0 - pz, z1 - pz
    geom.box(q.m, kit.WOODL, bx0, bx1, by0, by1, bz0, bz1, faces="xXYz")
    _hollow(q, kit.WOODL, bx0 + 0.012, bx1 - 0.012, by0, by1 - 0.012, bz0 + 0.012, bz1, faces="xXYz")
    q.cushion(contents, bx0 + 0.05, bx1 - 0.05, by0 + 0.06, by1 - 0.06, bz0 + 0.012, bz0 + 0.09, 0.012)
    m.extend(q.part_only())
    B.part_cuts.append((it["target"], [f for _, f in recs]))
    # the dark of the opening, behind the front
    x, y, zz, yaw = it["at"]
    r = kit._P(B, x, y, zz, yaw, "drawer_gap")
    r.kind = "prop"
    r.face("CT_Lacquer", [(-w / 2 + 0.01, -0.004, z0 + 0.01), (w / 2 - 0.01, -0.004, z0 + 0.01), (w / 2 - 0.01, -0.004, z1 - 0.01),
                          (-w / 2 + 0.01, -0.004, z1 - 0.01)])
    r.done()
    return add_part(B, tid, "drawer", "drawer", m, it["at"], pivot, {"slide": slide}, grip)


# ------------------------------------------------------------------------------------------------ previews
def posed(B, openness=0.0):
    """Every part of B at `openness` (0 shut, 1 open) as one Mesh in the building's frame: the previews and shots."""
    out = Mesh()
    for rec in B.parts:
        m = B.part_meshes[rec["type"]]
        s = openness
        sw = math.radians(rec.get("swing", 0.0) * s)
        tl = math.radians(rec.get("tilt", 0.0) * s)
        sl = rec.get("slide", 0.0) * s
        yaw = math.radians(rec["yaw"])
        ox, oy, oz = rec["pos"]

        def tf(v, sw=sw, tl=tl, sl=sl, yaw=yaw, ox=ox, oy=oy, oz=oz):
            a, b, c = v
            b, c = b * math.cos(tl) - c * math.sin(tl), b * math.sin(tl) + c * math.cos(tl)   # tilt about x
            a, b = a * math.cos(sw) - b * math.sin(sw), a * math.sin(sw) + b * math.cos(sw)   # swing about z
            b -= sl                                                                          # slide toward -y
            return (ox + a * math.cos(yaw) - b * math.sin(yaw), oy + a * math.sin(yaw) + b * math.cos(yaw), oz + c)
        moved = Mesh()
        moved.verts = [tf(v) for v in m.verts]
        moved.faces = [(mt, list(i), list(uv)) for mt, i, uv in m.faces]
        out.extend(moved)
    return out
