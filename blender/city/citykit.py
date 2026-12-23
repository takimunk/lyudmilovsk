"""The kit every town building of Lyudmilovsk is built with (pure Python, no bpy: test with python3).

A building type is a module in blender/city/buildings/<type>.py with
    INFO = {"name_ru": ..., "name_en": ..., "inspired_by": ..., "style": ..., "use": "residential"|"public"|"mixed"}
    def build(B): ...            # fills the Building B
build_city.py (Blender) turns a Building into the game meshes, blender/export/city/<type>.glb and <type>.json.

Frame of a building: metres, x along the street front (to the right seen from the street), y INTO the plot
(away from the street), z up, origin on the street front line at the middle of the frontage, z 0 = the ground
at the main entrance. Plots in docs/city_plan.md say where that origin goes and which way the street is.

Meshes (geom.Mesh, metre UVs, one material slot per face, citymats.MATERIALS names):
    B.m          the opaque shell (walls, slabs, roofs, columns, stairs) - Nanite, exact collision
    B.detail     small things with no collision (mullions, railings, louvres, signs)
Windows are NOT modelled into B.m as glass: B.window() puts a recessed card (material CT_Window, one shader that
is dark reflective glass by day and a lit room with a curtain at night) into its own mesh, with its light slot.
Seen from a room, a window is a second card just behind it facing in (material CT_WindowIn: a bright daylight pane by
day, dark blue at night, after the sun's height; no light comes through, lamps stay B.lamp's job). Which windows get
one: B.inside_windows ("all", the default; "public": public/shop/stair windows only; None; or a set of window ids),
or per call B.window(..., inside=True/False). Behind a closed inner wall the room-side card is simply never seen.

Lights (the town-life thread's contract): each window has a slot (0..4095) and an id "<flat>/w<n>"; a flat id is
"<storey>-<n>" (local; the plot id is prefixed in the game: "T2-05/3-02/w1"). ULyudWindowLights lights a slot by
writing one texel of a 64x64 texture; UV channel 1 of the window card points at that texel. Stair and public
windows have flat None and ids "stair/w<n>", "pub/w<n>": they are lit by the building's own hours.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "academgorodok"))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
import geom  # noqa: E402,F401  - re-exported for the building modules
from geom import Mesh, Facade, Frame, box, prism, wall_with_holes, reveal, triangulate, extrude_profile  # noqa: E402,F401

try:
    from character_standard import MIN_DOOR_CLEAR_HEIGHT_M, MIN_DOOR_CLEAR_WIDTH_M  # noqa: E402
except Exception:  # noqa: BLE001
    MIN_DOOR_CLEAR_WIDTH_M, MIN_DOOR_CLEAR_HEIGHT_M = 1.08, 2.10

LIGHT_TEX = 64                 # the light texture is LIGHT_TEX x LIGHT_TEX texels: 4096 slots a building
WINDOW_INSET = 0.10            # the card sits this far behind the wall face at least (in its reveal)
INSIDE_GAP = 0.012             # the room-side card (CT_WindowIn) sits this far behind the outer card, facing in
DOOR_W, DOOR_H = max(1.10, MIN_DOOR_CLEAR_WIDTH_M), max(2.20, MIN_DOOR_CLEAR_HEIGHT_M)   # hole of a street door
STEP_RISE, STEP_GOING = 0.16, 0.30        # comfortable stairs: the hero climbs 0.45 m steps, NPCs need gentle ones


def slot_uv(slot):
    return ((slot % LIGHT_TEX + 0.5) / LIGHT_TEX, (slot // LIGHT_TEX + 0.5) / LIGHT_TEX)


class Building:
    def __init__(self, type_id):
        self.type = type_id
        self.m = Mesh()
        self.detail = Mesh()
        self.win = Mesh()                  # window cards
        self.win_slot = []                 # per face of self.win: its light slot
        self.windows = []                  # {slot, id, flat, kind, centre, normal, size}
        self.flats = {}                    # flat id -> {flat, storey, beds, door, entrance, windows[]}
        self.entrances = []                # {id, pos, yaw, width, height, kind, leaves, to}
        self.spots = []                    # {id, kind, pos, yaw}: benches, counters, stalls... for the life sim
        self.lamps = []                    # {pos, lumens, colour, kind, radius}: real lights inside enterable rooms
        self.things = []                   # {id, kind, pos, yaw, props}: what the hero can use inside (docs/city_interiors.md)
        self.footprint = []                # outline [(x, y)] on the ground, CCW
        self.height = 0.0
        self.notes = []
        self.inside_windows = "all"        # which windows get a room-side card: "all" | "public" | None | {ids}
        self.dresses = []                  # {id, when, mesh}: swappable room dressing (B.dress, docs/city_dress.md)
        self.parts = []                    # {id, thing, type, pos, yaw, swing|tilt|slide, grip}: moving parts (moving_parts.py)
        self.part_meshes = {}              # part type -> Mesh in the part's own frame (pivot at 0): SM_CityPart_<type>
        self.part_cuts = []                # (mesh, [face records]) to take out of the detail: the parts drawn there before
        self._wn = {}
        self._dressing = None

    # ---------------------------------------------------------------- windows and flats
    def window(self, corners, flat=None, kind=None, inset=WINDOW_INSET, cols=1, rows=1, frame=0.05, shape="rect",
               inside=None):
        """A window card on the quad `corners` (4 points CCW seen from OUTSIDE, in the wall's face plane:
        bottom-left, bottom-right, top-right, top-left). The card is pushed `inset` along the inward normal.
        cols x rows: mullion grid drawn as thin frame bars into B.detail (0 = none). shape "round": the card is the
        circle's bounding square and the shader cuts the circle (UV0 runs 2..3 instead of 0..1). inside: also the
        room-side card (None: after B.inside_windows). Returns its id."""
        kind = kind or ("flat" if flat else "stair")
        p0, p1, p2, p3 = corners
        n = geom.norm(geom.cross(geom.sub(p1, p0), geom.sub(p3, p0)))         # outward
        ins = [(p[0] - n[0] * inset, p[1] - n[1] * inset, p[2] - n[2] * inset) for p in corners]
        slot = len(self.windows)
        key = flat if flat else {"stair": "stair", "public": "pub", "shop": "pub"}.get(kind, kind)
        k = self._wn.get(key, 0) + 1
        self._wn[key] = k
        wid = "%s/w%d" % (key, k)
        o = 2.0 if shape == "round" else 0.0
        self.win.face("CT_Window", ins, [(o, 0), (o + 1, 0), (o + 1, 1), (o, 1)])
        self.win_slot.append(slot)
        if self._wants_inside(inside, kind, wid):
            # the same quad INSIDE_GAP further in, wound the other way (faces the room); u runs left to right as seen
            # from the room, v up; the same light texel (UV1) and the same round flag
            g = inset + INSIDE_GAP
            q0, q1, q2, q3 = [(p[0] - n[0] * g, p[1] - n[1] * g, p[2] - n[2] * g) for p in corners]
            self.win.face("CT_WindowIn", [q1, q0, q3, q2], [(o, 0), (o + 1, 0), (o + 1, 1), (o, 1)])
            self.win_slot.append(slot)
        c = tuple(sum(p[i] for p in corners) / 4 for i in range(3))
        w = math.dist(p0, p1)
        h = math.dist(p0, p3)
        self.windows.append({"slot": slot, "id": wid, "flat": flat, "kind": kind,
                             "centre": [round(v, 3) for v in c], "normal": [round(v, 3) for v in n],
                             "size": [round(w, 3), round(h, 3)], "shape": shape})
        if flat:
            self.flat(flat)["windows"].append(wid)
        if frame and (cols > 1 or rows > 1 or frame):
            self._mullions(ins, n, cols, rows, frame)
        return wid

    def _wants_inside(self, inside, kind, wid):
        if inside is not None:
            return bool(inside)
        pol = self.inside_windows
        if pol == "all":
            return True
        if pol == "public":
            return kind in ("public", "shop", "stair")
        if not pol:
            return False
        return wid in pol

    def _mullions(self, q, n, cols, rows, t):
        """Thin frame bars (into B.detail) around and across the card, standing 3 cm proud of it."""
        p0, p1, p2, p3 = q
        off = 0.03

        def P(a, b):           # a along bottom edge 0..1, b up 0..1
            x = [p0[i] + (p1[i] - p0[i]) * a + (p3[i] - p0[i]) * b + n[i] * off for i in range(3)]
            return tuple(x)
        w = math.dist(p0, p1) or 1.0
        h = math.dist(p0, p3) or 1.0
        ta, tb = t / w, t / h
        bars = [(0, 0, 1, tb), (0, 1 - tb, 1, 1), (0, 0, ta, 1), (1 - ta, 0, 1, 1)]
        for i in range(1, cols):
            a = i / cols
            bars.append((a - ta / 2, 0, a + ta / 2, 1))
        for j in range(1, rows):
            b = j / rows
            bars.append((0, b - tb / 2, 1, b + tb / 2))
        for a0, b0, a1, b1 in bars:
            pts = [P(a0, b0), P(a1, b0), P(a1, b1), P(a0, b1)]
            self.detail.face("CT_Frame", pts)

    def flat(self, fid, storey=None, beds=None, door=None, entrance=None):
        """Declare / update a flat (storey: 0 = ground; beds: how many sleep there; door: the flat's door
        (local xyz); entrance: the id of the street entrance its people use)."""
        f = self.flats.setdefault(fid, {"flat": fid, "storey": None, "beds": 2, "door": None,
                                        "entrance": None, "windows": []})
        if storey is None and f["storey"] is None:
            try:
                storey = int(fid.split("-")[0])
            except ValueError:
                storey = 0
        for k, v in (("storey", storey), ("beds", beds), ("door", door), ("entrance", entrance)):
            if v is not None:
                f[k] = [round(c, 3) for c in v] if k == "door" else v
        return f

    # ---------------------------------------------------------------- facade helpers
    def facade(self, p0, p1, z0, z1, mat, holes=(), depth=0.30, reveal_mat=None, back=True):
        """A straight wall from p0 to p1 (2D, outside on the right walking p0->p1, i.e. a CCW footprint),
        between z0 and z1, `depth` thick, with rectangular holes [(u0, u1, h0, h1)] in facade coordinates
        (u along the wall from p0, h = z). Reveals line the holes. back: also the inner face.
        Returns the Facade (F.to_building((u, y, z)) maps facade coords; y > 0 is outside)."""
        F = Facade(p0, p1)
        m = Mesh()
        wall_with_holes(m, mat, F.length, z0, z1, list(holes))
        for (u0, u1, h0, h1) in holes:
            reveal(m, reveal_mat or mat, u0, u1, h0, h1, depth)
        if back:
            inner = Mesh()
            wall_with_holes(inner, mat, F.length, z0, z1, list(holes))
            # the inner face: mirrored onto y = -depth and facing in
            inner.verts = [(u, -depth, z) for (u, _, z) in inner.verts]
            inner.faces = [(mt, list(reversed(i)), list(reversed(uv))) for mt, i, uv in inner.faces]
            m.extend(inner)
        self.m.extend(F.apply(m))
        return F

    def facade_window(self, F, u0, u1, z0, z1, flat=None, kind=None, cols=1, rows=1, inset=0.18):
        """A window card in the hole (u0, u1, z0, z1) of facade F (made by B.facade)."""
        pts = [F.to_building((u, 0.0, z)) for u, z in ((u0, z0), (u1, z0), (u1, z1), (u0, z1))]
        # seen from outside u runs to the viewer's right, so (u0, z0) is the bottom-left
        return self.window(pts, flat=flat, kind=kind, cols=cols, rows=rows, inset=inset)

    def entrance(self, eid, pos, yaw, width=DOOR_W, height=DOOR_H, kind="street", leaves=1, to=None):
        """A doorway for ALyudDoor (placed by the import): pos = middle of the threshold on the outer wall
        face, yaw = degrees of the outward direction (0 = -y, toward the street; 90 = +x)."""
        self.entrances.append({"id": eid, "pos": [round(v, 3) for v in pos], "yaw": yaw, "width": width,
                               "height": height, "kind": kind, "leaves": leaves, "to": to})

    def spot(self, sid, kind, pos, yaw=0.0):
        """A place for the life simulation: pos on the floor; yaw = degrees of the way the person using it FACES
        (0 = -y, toward the street; 90 = +x), the same convention as entrances."""
        self.spots.append({"id": sid, "kind": kind, "pos": [round(v, 3) for v in pos], "yaw": yaw})

    THING_KINDS = ("seat", "bed", "shelf", "board", "counter", "machine", "play", "sport", "craft", "screen", "take", "door")

    def thing(self, tid, kind, pos, yaw=0.0, **props):
        """Something the hero can use with E (docs/city_interiors.md): pos = the middle of the object (the point the
        hero looks at), yaw = degrees of the way the object FACES (0 = -y, toward the street; 90 = +x). props: free
        fields of the kind (height, topic, role, service, what, item, to). Ids are unique in the building and stable."""
        if kind not in self.THING_KINDS:
            raise ValueError("thing kind %r (one of %s)" % (kind, ", ".join(self.THING_KINDS)))
        if any(t["id"] == tid for t in self.things):
            raise ValueError("thing id %r used twice in %s" % (tid, self.type))
        self.things.append({"id": tid, "kind": kind, "pos": [round(v, 3) for v in pos], "yaw": round(yaw, 1),
                            "props": props})

    def _things_out(self):
        """The things as exported: a kit clock's own thing (kit_clock_<n>) gives way to a thing the module declared at
        the same clock (closer than 0.35 m)."""
        own = [t for t in self.things if not t["id"].startswith("kit_clock_")]
        return [t for t in self.things if not t["id"].startswith("kit_clock_")
                or all(math.dist(t["pos"], o["pos"]) >= 0.35 for o in own)]

    # ---------------------------------------------------------------- swappable dressing (docs/city_dress.md)
    def dress(self, did, **when):
        """A set of small props that comes and goes with the days (a cup left after breakfast, wet umbrellas on rain days,
        coats on the rack in winter, a jigsaw that grows): use as a context manager,

            with B.dress("cafe_paper", hours=(7, 20), chance=0.8):
                kit.newspaper(B, 1.2, 4.0, 0.75)

        Everything the kit puts into B.detail inside the block goes into the set's own mesh instead
        (SM_<type>_Dress_<id>, no collision); the game shows or hides that mesh as a whole when the condition changes
        (ALyudCityBuilding, never per frame). Nothing may go into B.m (no collision: pass solid=False), no lamps, no things.
        when: see dress_when() (weather, months/season, weekdays, hours, festival, chance, phase, open). Ids are unique
        in the building, [a-z0-9_]."""
        return _DressBlock(self, did, dress_when(when))

    # ---------------------------------------------------------------- lights
    def lamp(self, pos, lumens=900.0, colour="#FFD9A8", kind="public", radius=7.0, fixture=True, aim=None):
        """A real light inside an enterable room (Unreal: a point light, no shadow, drawn within ~40 m). pos = the
        light's centre (put it ~0.3 m under the ceiling). kind "public": on in the building's open hours (all day
        long: interiors need it; a home's room lamp keeps its people's waking hours instead, tools/city/lamp_data.py),
        "stair"/"lobby": dusk to dawn, "closed": the one lamp left burning in a shut public room
        (on from dusk to dawn while the building is closed; its public windows then glow faintly; see docs/city_night.md
        and night_kit.night_lamp). fixture: a small opal globe/pendant into B.detail, its glass by the lamp's kind
        (CT_OpalOpen for "public", CT_OpalClosed for "closed", CT_Opal for the rest), which the game lights only while
        lamps of that kind burn. aim: a street pole's (x, y, z) the way its head shines (out of the wall and down): the
        game gives it a spot light, so it does not light the rooms behind the wall it stands at."""
        self.lamps.append({"pos": [round(v, 3) for v in pos], "lumens": lumens, "colour": colour, "kind": kind,
                           "radius": radius})
        if aim is not None:
            self.lamps[-1]["aim"] = [round(float(v), 3) for v in aim]
        if fixture:
            x, y, z = pos
            glass = {"public": "CT_OpalOpen", "closed": "CT_OpalClosed"}.get(kind, "CT_Opal")
            box(self.detail, glass, x - 0.18, x + 0.18, y - 0.18, y + 0.18, z - 0.08, z + 0.08)

    # ---------------------------------------------------------------- solids
    def slab(self, poly, z0, z1, mat="CT_Concrete", m=None):
        prism(m or self.m, mat, poly, z0, z1, top=True, bottom=True)

    def column_round(self, x, y, z0, z1, r, mat="CT_Concrete", segs=12, m=None):
        poly = [(x + r * math.cos(2 * math.pi * k / segs), y + r * math.sin(2 * math.pi * k / segs)) for k in range(segs)]
        prism(m or self.m, mat, poly, z0, z1, top=False, bottom=False)

    def stairs(self, x0, x1, y0, z0, z1, direction=1, mat="CT_Concrete", going=STEP_GOING, m=None):
        """A straight flight across x0..x1 climbing from (y0, z0) along +y (direction 1) or -y (-1) to z1,
        solid to the ground (z0). Returns the y where it ends."""
        m = m or self.m
        rise = z1 - z0
        n = max(1, int(math.ceil(rise / STEP_RISE)))
        r = rise / n
        y = y0
        for i in range(n):
            ya, yb = sorted((y, y + direction * going))
            box(m, mat, x0, x1, ya, yb, z0, z0 + r * (i + 1))
            y += direction * going
        return y

    def railing(self, pts, z, h=1.05, mat="CT_Steel", post=1.2, bar=0.04):
        """A simple rail along the polyline pts [(x, y)] standing on z: top rail, mid rail, posts (B.detail)."""
        d = self.detail
        for (ax, ay), (bx, by) in zip(pts, pts[1:]):
            L = math.hypot(bx - ax, by - ay)
            if L < 1e-6:
                continue
            ux, uy = (bx - ax) / L, (by - ay) / L
            nx, ny = -uy * bar / 2, ux * bar / 2
            for zz in (z + h - bar, z + h * 0.5):
                quad_bar(d, mat, (ax + nx, ay + ny), (bx + nx, by + ny), (ax - nx, ay - ny), (bx - nx, by - ny), zz, zz + bar)
            k = max(1, int(L / post))
            for i in range(k + 1):
                px, py = ax + ux * L * i / k, ay + uy * L * i / k
                box(d, mat, px - bar / 2, px + bar / 2, py - bar / 2, py + bar / 2, z, z + h)

    def note(self, s):
        self.notes.append(s)

    def cut_parts(self):
        """Takes the faces of the moving parts (moving_parts.make_part) out of the meshes they were drawn into, by
        identity (whatever was drawn, filtered or moved after them). build_city.py calls it once the type is built."""
        by_mesh = {}
        for mesh, faces in self.part_cuts:
            by_mesh.setdefault(id(mesh), (mesh, set()))[1].update(id(f) for f in faces)
        for mesh, ids in by_mesh.values():
            mesh.faces = [f for f in mesh.faces if id(f) not in ids]
        self.part_cuts = []

    # ---------------------------------------------------------------- export data
    def data(self, info):
        return {
            "type": self.type, "info": info, "frame": "x along the street front, y into the plot, z up; origin "
            "on the front line, mid-frontage, z 0 = ground at the main entrance",
            "footprint": [[round(x, 3), round(y, 3)] for x, y in self.footprint], "height": round(self.height, 2),
            "entrances": self.entrances, "spots": self.spots, "lamps": self.lamps, "things": self._things_out(),
            "flats": sorted(self.flats.values(), key=lambda f: f["flat"]),
            "windows": self.windows, "light_tex": LIGHT_TEX, "notes": self.notes,
            "dress": [{"id": d["id"], "when": d["when"], "tris": d["mesh"].tri_count(), "bounds": d["bounds"]}
                      for d in self.dresses],
            "tris": {"shell": self.m.tri_count(), "detail": self.detail.tri_count(), "windows": self.win.tri_count(),
                     "dress": sum(d["mesh"].tri_count() for d in self.dresses)},
            **self._parts_out(),
        }

    def _parts_out(self):
        """The moving parts (docs/city_interiors.md "Doors, drawers and sashes that move"), only when there are some."""
        if not self.parts:
            return {}
        return {"parts": self.parts,
                "part_types": {k: {"tris": m.tri_count()} for k, m in sorted(self.part_meshes.items())}}


# ------------------------------------------------------------------------------------------------ dressing conditions
WEATHER_WORDS = ("rain", "snow", "fog", "cold", "warm", "clear", "wet", "dry")   # LyudCity::WeatherBits, same order
SEASONS = {"winter": (12, 1, 2), "spring": (3, 4, 5), "summer": (6, 7, 8), "autumn": (9, 10, 11),
           "cold_months": (11, 12, 1, 2, 3)}
DRESS_KEYS = ("weather", "weather_not", "months", "season", "weekdays", "hours", "festival", "chance", "phase", "open",
              "visit", "at", "keep", "who")
_ACTIVITY_IDS = []


def activity_ids():
    """The people's activity ids (unreal/Lyudmilovsk/Content/PeopleData/activities.json): what a visit= may name."""
    if not _ACTIVITY_IDS:
        import json
        p = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "unreal", "Lyudmilovsk", "Content",
                         "PeopleData", "activities.json")
        try:
            _ACTIVITY_IDS.extend(a["id"] for a in json.load(open(p, encoding="utf-8"))["activities"])
        except (OSError, ValueError, KeyError):
            pass
    return _ACTIVITY_IDS


def dress_when(w):
    """Checks and normalises a dressing condition (all given keys must hold):
        weather=("rain", "wet")   any of these weather words now (WEATHER_WORDS: wet = the ground is still wet after rain)
        weather_not=("snow",)     none of these
        months=(11, 12, 1)        or season="winter" | "spring" | "summer" | "autumn" | "cold_months" (Nov..Mar)
        weekdays=(0, 1, 2, 3, 4)  Monday = 0
        hours=(8, 10.5)           from..to on a 24 h clock (to may pass midnight: (22, 6))
        festival="any" | "none" | "<festival id>"
        chance=0.6                shown on that share of days (a stable die per plot, set and day)
        phase=(7, 3, 7)           (period, from, to) in days since the game began: shown when days % period is in
                                  [from, to). Weekly drawings: four sets phase=(28, 0, 7), (28, 7, 14)...; a jigsaw that
                                  grows one stage a day for six days: stage k phase=(9, k, 9)
        open=True | False         the building's public open hours (ALyudCityBuilding OpenHour..CloseHour)
        visit=("eat_home",)       a trace somebody left: shown for `keep` hours (default 3) after a townsperson ended one of
                                  these activities (activities.json ids) at the place `at` of this plot: "" (default) any place
                                  of the building, "/0-03" its flat 0-03 (people place id <plot>/0-03), "-LOUNGE" the place
                                  <plot>-LOUNGE. who=("t_key" | occupation, ...): only these people. Not saved: after a load
                                  the trace comes with the next visit (docs/city_dress.md "Traces of a visit")
    Returns a plain dict with only lists and numbers (the export json; the game's LyudCity::FDressWhen reads the same)."""
    bad = [k for k in w if k not in DRESS_KEYS]
    if bad:
        raise ValueError("dress condition: unknown %s (one of %s)" % (bad, ", ".join(DRESS_KEYS)))
    out = {}
    for k in ("weather", "weather_not"):
        if k in w:
            v = [w[k]] if isinstance(w[k], str) else list(w[k])
            for x in v:
                if x not in WEATHER_WORDS:
                    raise ValueError("dress %s: %r (one of %s)" % (k, x, ", ".join(WEATHER_WORDS)))
            out[k] = v
    months = set()
    if "season" in w:
        for sname in ([w["season"]] if isinstance(w["season"], str) else w["season"]):
            months |= set(SEASONS[sname])
    if "months" in w:
        months |= {int(m) for m in w["months"]}
    if months:
        if not all(1 <= m <= 12 for m in months):
            raise ValueError("dress months 1..12: %r" % sorted(months))
        out["months"] = sorted(months)
    if "weekdays" in w:
        d = sorted({int(x) for x in w["weekdays"]})
        if not all(0 <= x <= 6 for x in d):
            raise ValueError("dress weekdays 0..6: %r" % d)
        out["weekdays"] = d
    if "hours" in w:
        a, b = w["hours"]
        if not (0 <= a <= 24 and 0 <= b <= 24):
            raise ValueError("dress hours 0..24: %r" % (w["hours"],))
        out["hours"] = [float(a), float(b)]
    if "festival" in w:
        out["festival"] = str(w["festival"])
    if "chance" in w:
        c = float(w["chance"])
        if not 0.0 < c <= 1.0:
            raise ValueError("dress chance (0, 1]: %r" % c)
        out["chance"] = c
    if "phase" in w:
        per, a, b = (int(x) for x in w["phase"])
        if not (per >= 1 and 0 <= a < b <= per):
            raise ValueError("dress phase (period, from, to) with 0 <= from < to <= period: %r" % (w["phase"],))
        out["phase"] = [per, a, b]
    if "open" in w:
        out["open"] = bool(w["open"])
    if any(k in w for k in ("at", "keep", "who")) and "visit" not in w:
        raise ValueError("dress at/keep/who need visit=")
    if "visit" in w:
        acts = [w["visit"]] if isinstance(w["visit"], str) else list(w["visit"])
        known = activity_ids()
        bad = [a for a in acts if known and a not in known]
        if not acts or bad:
            raise ValueError("dress visit: unknown activities %r (activities.json ids)" % (bad or acts))
        at = str(w.get("at", ""))
        if at and at[0] not in "/-":
            raise ValueError("dress at %r: \"\" (the building), \"/<flat>\" or \"-<PLACE>\"" % at)
        keep = float(w.get("keep", 3.0))
        if not 0.0 < keep <= 48.0:
            raise ValueError("dress keep (0, 48] hours: %r" % keep)
        out["visit"] = acts
        out["at"] = at
        out["keep"] = keep
        if "who" in w:
            out["who"] = [w["who"]] if isinstance(w["who"], str) else list(w["who"])
    return out


def dress_hash01(plot, did, day):
    """The stable die of a dressing set on a day (FNV-1a over "<plot>/<id>@<day>"): mirrors LyudCity::DressHash01."""
    h = 2166136261
    for ch in ("%s/%s@%d" % (plot, did, day)).encode("utf-8"):
        h ^= ch
        h = (h * 16777619) & 0xFFFFFFFF
    h ^= h >> 15
    h = (h * 2246822519) & 0xFFFFFFFF
    h ^= h >> 13
    return (h & 0xFFFFFF) / float(1 << 24)


def dress_in_hours(h, o, c):
    """LyudCity::InHours: is h in [o, c) on a 24 h clock (c below o runs past midnight; a full day or o == c is always)."""
    if c - o >= 24 or (o <= 0 and c >= 24):
        return True
    o, c = math.fmod(o + 48.0, 24.0), math.fmod(c + 48.0, 24.0)
    if o == c:
        return True
    return (o <= h < c) if o < c else (h >= o or h < c)


def dress_visible(when, plot, did, now):
    """Is a set with condition `when` shown? now: {"since": days since the game began, "day": absolute day number,
    "hour", "weekday", "month", "weather": set of WEATHER_WORDS, "festivals": set of ids, "festival_today": bool,
    "open": bool, "visit_ago": {set id: hours since the last matching visit ended}}. Mirrors LyudCity::DressVisible
    (tools/citydress checks they agree)."""
    wx = now.get("weather", set())
    if "weather" in when and not any(x in wx for x in when["weather"]):
        return False
    if "weather_not" in when and any(x in wx for x in when["weather_not"]):
        return False
    if "months" in when and now["month"] not in when["months"]:
        return False
    if "weekdays" in when and now["weekday"] not in when["weekdays"]:
        return False
    if "hours" in when and not dress_in_hours(now["hour"], when["hours"][0], when["hours"][1]):
        return False
    if "festival" in when:
        f = when["festival"]
        today = now.get("festival_today", False)
        if f == "any" and not today:
            return False
        if f == "none" and today:
            return False
        if f not in ("any", "none") and f not in now.get("festivals", set()):
            return False
    if "phase" in when:
        per, a, b = when["phase"]
        k = now["since"] % per
        if not (a <= k < b):
            return False
    if "open" in when and bool(now.get("open", True)) != when["open"]:
        return False
    if "chance" in when and dress_hash01(plot, did, now["day"]) >= when["chance"]:
        return False
    if "visit" in when:
        ago = now.get("visit_ago", {}).get(did)
        if ago is None or not (0.0 <= ago < when["keep"]):
            return False
    return True


class _DressBlock:
    def __init__(self, B, did, when):
        import re
        if not re.fullmatch(r"[a-z0-9_]+", did):
            raise ValueError("dress id %r: [a-z0-9_] only" % did)
        if any(d["id"] == did for d in B.dresses):
            raise ValueError("dress id %r used twice in %s" % (did, B.type))
        self.B, self.did, self.when = B, did, when

    def __enter__(self):
        B = self.B
        if B._dressing is not None:
            raise RuntimeError("B.dress blocks do not nest (%s inside %s)" % (self.did, B._dressing))
        B._dressing = self.did
        self._keep = (B.detail, B.m, len(B.lamps), len(B.things), len(B.spots))
        self.mesh = Mesh()
        self._shell = Mesh()
        B.detail, B.m = self.mesh, self._shell
        return self.mesh

    def __exit__(self, et, ev, tb):
        B = self.B
        detail, shell, nl, nt, ns = self._keep
        B.detail, B.m = detail, shell
        B._dressing = None
        if et is not None:
            return False
        if self._shell.faces:
            raise ValueError("dress %r: %d faces went to the shell (collision): pass solid=False" % (self.did, len(self._shell.faces)))
        if (len(B.lamps), len(B.things), len(B.spots)) != (nl, nt, ns):
            raise ValueError("dress %r: no lamps, things or spots inside a dress block" % self.did)
        if not self.mesh.faces:
            raise ValueError("dress %r is empty" % self.did)
        vs = self.mesh.verts
        bounds = [[round(min(v[i] for v in vs), 3) for i in range(3)], [round(max(v[i] for v in vs), 3) for i in range(3)]]
        B.dresses.append({"id": self.did, "when": self.when, "mesh": self.mesh, "bounds": bounds})
        return False


def quad_bar(m, mat, a0, a1, b0, b1, z0, z1):
    """A bar of quadrilateral section between the edge a0-a1 and b0-b1 (2D), z0..z1."""
    poly = [a0, a1, b1, b0]
    area = sum(poly[i][0] * poly[(i + 1) % 4][1] - poly[(i + 1) % 4][0] * poly[i][1] for i in range(4))
    if area < 0:
        poly = poly[::-1]
    prism(m, mat, poly, z0, z1, top=True, bottom=True)


def ring(cx, cy, r, segs=32, a0=0.0, a1=2 * math.pi, closed=True):
    """Points on a circle (CCW)."""
    n = segs if closed else segs + 1
    return [(cx + r * math.cos(a0 + (a1 - a0) * k / segs), cy + r * math.sin(a0 + (a1 - a0) * k / segs)) for k in range(n)]


def offset_polyline(pts, d):
    """The polyline pts [(x, y)] moved d to its left (mitred)."""
    out = []
    n = len(pts)
    for i in range(n):
        if i == 0:
            dx, dy = pts[1][0] - pts[0][0], pts[1][1] - pts[0][1]
        elif i == n - 1:
            dx, dy = pts[-1][0] - pts[-2][0], pts[-1][1] - pts[-2][1]
        else:
            ax, ay = pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1]
            bx, by = pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1]
            la, lb = math.hypot(ax, ay) or 1, math.hypot(bx, by) or 1
            dx, dy = ax / la + bx / lb, ay / la + by / lb
        L = math.hypot(dx, dy) or 1
        nx, ny = -dy / L, dx / L
        if 0 < i < n - 1:            # mitre
            ax, ay = pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1]
            la = math.hypot(ax, ay) or 1
            c = (nx * -ay / la + ny * ax / la)
            nx, ny = nx / max(c, 0.3), ny / max(c, 0.3)
        out.append((pts[i][0] + nx * d, pts[i][1] + ny * d))
    return out


def ribbon_wall(m, mat, pts, z0, z1, uv_off=0.0):
    """Vertical faces along the polyline pts, facing to its RIGHT (walk the outline CCW for an outside face)."""
    u = uv_off
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        L = math.hypot(bx - ax, by - ay)
        m.face(mat, [(ax, ay, z0), (bx, by, z0), (bx, by, z1), (ax, ay, z1)],
               [(-u, z0), (-u - L, z0), (-u - L, z1), (-u, z1)])
        u += L
    return u


def band(m, mat, outer, inner, z):
    """A horizontal strip at height z between two polylines of equal length (outer, inner), facing up."""
    for i in range(len(outer) - 1):
        q = [outer[i], outer[i + 1], inner[i + 1], inner[i]]
        area = sum(q[k][0] * q[(k + 1) % 4][1] - q[(k + 1) % 4][0] * q[k][1] for k in range(4))
        if area < 0:
            q = q[::-1]
        m.face(mat, [(x, y, z) for x, y in q])


def band_down(m, mat, outer, inner, z):
    for i in range(len(outer) - 1):
        q = [outer[i], outer[i + 1], inner[i + 1], inner[i]]
        area = sum(q[k][0] * q[(k + 1) % 4][1] - q[(k + 1) % 4][0] * q[k][1] for k in range(4))
        if area > 0:
            q = q[::-1]
        m.face(mat, [(x, y, z) for x, y in q])
