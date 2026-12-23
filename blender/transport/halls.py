"""The cable-car stations' halls, v3 (Dima 2026-11-20: "inside it is crude, dark, empty, a cafe with nobody to buy from").

Each vestibule's hall (blender/transport/vestibules.py) is a ring 1.5..2.8 m wide round the tower's core: the lift and
the stair come up through a railed opening in the middle. This script dresses that ring as a real station hall with
the town's interior kit (blender/city/interior_kit.py, the CT_* materials and the picture atlas):

  * the exit side (where the lift and the stair arrive and the door to the platforms is) stays a clear concourse; the
    station attendant's desk stands at the old kiosk spot, the live route diagram (code) at its spot;
  * a buffet: a counter with a brass top, a samovar, cups and a till, shelves and the menu on the wall behind it,
    a sign hung over it, two lamps; the barista stands behind it (the game sells over it: T);
  * a waiting corner: rows of moulded seats along the wall, planters at their ends, a clock;
  * a cafe corner: small round tables with chairs, newspapers, a magazine rack;
  * a wooden wainscot and a skirting along every solid stretch of the wall, posters and mosaic panels between the
    windows, lamps over each corner and round the stairwell.
  * (2026-12-22, "a station that lives", Dresser.life() with blender/transport/_hallskit.py) after every gameplay place is
    decided, decor only: the attendant's thermos, tea, papers and geranium on her desk (the punch's corner kept clear),
    her coat on a hook, the KASSA sign over the desk (not at Aton: the departures board hangs there), the cable car's
    and the buses' timetables either side, the lost property cubby (not at Aton: the game's rack), tea in glass
    holders, a cake under glass and a string of glass globes over the buffet with one warm lamp over its shelves, a
    family's luggage by the seats, the porter's trolley, the flower seller's buckets, an umbrella bin, newspapers, the
    two-faced station clock over the way out, mats at the doors, a painted frieze with a picture rail, four posters
    more. Each piece is placed only where nothing of the hall's is (seats and their fronts, stands, staff, the counter
    and its morning line, the diagram, the doors, the kept pieces) and the walk to the railing stays clear.
  * (2026-12-22, round 5, "a station a traveller remembers": mural(), terrazzo(), sconces(), leap(), decor only) the wall
    painted in the hall's colour over the dado with stone pilasters and opal sconces, the centrepiece (the town's plan,
    the coast chart or a mosaic) curved along the wall nearest the core's exit under a picture light (+1 real lamp),
    terrazzo bays between brass strips on the ring's floor, a compass star where the lift comes up, black and white
    squares before the buffet; the ring's lamps lower and warmer so the buffet, the desk and the mural are the pools.
    Previews: HALL_AUTOCAMS=1 (the player's views), HALL_NIGHT=1, HALL_CAMS="x,y,z,yaw,pitch;...", HALL_TAG.
  * the wall samples are kept in hall_walls.json: without the vestibule models (the cloud) the hall dresses the same;
    the wainscot, frieze and floor band follow the room's straight facets (merged samples: a third of the faces).
The hall's vending machine and its signature piece (vestibules.json "furniture": Vending, CoffeeBar, Stove, AmberCase,
Aquarium) and the route diagram keep their places and are kept clear.

Writes (station frame of vestibules.json; Blender metres x, y, z -> UE cm x*100, -y*100, z*100):
  blender/export/city/tr_hall__<style>.glb    SM_tr_hall__<style> (the hidden collision cores) and
                                              SM_tr_hall__<style>_Detail (the furniture), imported like a town
                                              building (unreal/scripts/import_city.sh, TYPES=tr_hall__<style>)
  blender/export/city/tr_hall__<style>.json   the lint numbers
  unreal/Lyudmilovsk/Content/Transport/halls.json   per style: the meshes, lamps, the planters (live plants),
                                              staff (barista, attendant), seats and standing spots for the waiting
                                              passengers, the counter (ALyudStationHall, LyudStationHall.cpp)
  renders/transport/halls/<style>_<n>.jpg     with the vestibule model (HALL_VEST=<dir with <Style>.vglb|glb>)

  python3 blender/transport/halls.py -- [styles,comma] [--no-render] [--samples N]     (pip's bpy, or blender -b -P)
"""
import json
import math
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
CITY = os.path.join(ROOT, "blender", "city")
sys.path.insert(0, CITY)
sys.path.insert(0, os.path.join(CITY, "buildings"))
_argv = sys.argv[:]
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
sys.argv = [sys.argv[0], "--", "--no-render"]           # build_city reads its own flags at import
import citykit  # noqa: E402
import interior_kit as kit  # noqa: E402
sys.path.insert(0, HERE)
import _hallskit as hk  # noqa: E402
try:
    import bpy  # noqa: E402
    from mathutils import Vector  # noqa: E402
    import build_city as BC  # noqa: E402
except ImportError:                                     # plain python3: the layout and halls.json only
    bpy = None
sys.argv = _argv

VEST_JSON = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "Transport", "vestibules.json")
OUT_JSON = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "Transport", "halls.json")
EXPORT = os.path.join(ROOT, "blender", "export", "city")
RENDERS = os.environ.get("HALL_RENDERS", os.path.join(ROOT, "renders", "transport", "halls"))
STYLES = ["arches", "dome", "folded", "lantern", "saucer", "star", "wing"]
KEEP = ("Vending", "CoffeeBar", "Stove", "AmberCase", "Aquarium")
# the signature pieces' footprint radius (m) to keep clear round them (lobby_props.py sizes)
KEEP_R = {"Vending": 0.75, "CoffeeBar": 1.6, "Stove": 1.0, "AmberCase": 0.9, "Aquarium": 1.0}
# species of the plant library (PlantSpeciesHerbs.cpp Indoor): an unknown name grows the default tree
PLANTS = ["Monstera", "KentiaPalm", "Aspidistra", "RubberPlant", "Dracaena", "SnakePlant"]
RAIL = 0.12          # the railing round the stairwell's opening, its thickness and a hand's clearance
WALK = 0.95          # the narrowest walk left between anything and the railing

# per style: the hall's colours (the buffet's front, the seats, the wainscot) so the seven halls differ
LOOK = {
    "wing":    {"front": "CT_Leather", "seat": "CT_PlasterRed", "panel": "CT_Wood", "tile": "tile_1", "pend": "cone"},
    "dome":    {"front": "CT_PlasterBlue", "seat": "CT_PlasterBlue", "panel": "CT_WoodLight", "tile": "tile_2", "pend": "opal"},
    "saucer":  {"front": "CT_PlasterYellow", "seat": "CT_PlasterYellow", "panel": "CT_Wood", "tile": "tile_3", "pend": "opal"},
    "star":    {"front": "CT_PlasterGreen", "seat": "CT_PlasterGreen", "panel": "CT_Wood", "tile": "tile_4", "pend": "cone"},
    "lantern": {"front": "CT_PlasterRed", "seat": "CT_PlasterRed", "panel": "CT_WoodLight", "tile": "tile_5", "pend": "opal"},
    "arches":  {"front": "CT_Leather", "seat": "CT_PlasterYellow", "panel": "CT_Wood", "tile": "tile_6", "pend": "cone"},
    "folded":  {"front": "CT_PlasterPink", "seat": "CT_PlasterBlue", "panel": "CT_WoodLight", "tile": "tile_7", "pend": "opal"},
}
# round 5 (2026-12-22, "a station a traveller remembers"): the wall's painted field between the dado and the frieze
# (only colours the hall's detail already has: no new material slot), the hall's centrepiece on the wall the arriving
# traveller sees first (cell, width, height: a curved panel following the wall, under a picture light), the compass
# star's short points
LEAP = {
    "wing":    {"field": "CT_PlasterBlue", "mural": ("map_town", 1.9, 1.42), "short": "CT_PlasterRed"},
    "dome":    {"field": "CT_PlasterYellow", "mural": ("tile_6", 1.55, 1.55), "short": "CT_PlasterBlue"},
    "saucer":  {"field": "CT_PlasterGreen", "mural": ("map_coast", 1.9, 1.42), "short": "CT_PlasterYellow"},
    "star":    {"field": "CT_PlasterYellow", "mural": ("tile_9", 1.5, 1.5), "short": "CT_PlasterGreen"},
    "lantern": {"field": "CT_PlasterYellow", "mural": ("tile_6", 1.5, 1.5), "short": "CT_PlasterRed"},
    "arches":  {"field": "CT_PlasterPink", "mural": ("tile_9", 1.5, 1.5), "short": "CT_PlasterYellow"},
    "folded":  {"field": "CT_PlasterBlue", "mural": ("tile_6", 1.5, 1.5), "short": "CT_PlasterPink"},
}
TERRAZZO = "tile_7"         # the speckled terrazzo cell: the ring's floor in bays between brass strips
CHECKER = "tile_2"          # black and white squares: the floor before the buffet


def log(*a):
    print("HALLS", *a, flush=True)


def ue_xy(v):
    return (v[0] / 100.0, -v[1] / 100.0)


def to_ue(p, z=None):
    return [round(p[0] * 100.0, 1), round(-p[1] * 100.0, 1), round((p[2] if z is None else z) * 100.0, 1)]


def ue_yaw(kit_yaw):
    """The kit's yaw (0 faces -y, 90 faces +x) -> UE yaw of the facing (degrees)."""
    return round(((90.0 - kit_yaw) + 180.0) % 360.0 - 180.0, 1)


def facing_yaw(dx, dy):
    """The kit's yaw that faces the direction (dx, dy) (Blender)."""
    return math.degrees(math.atan2(dx, -dy)) % 360.0


def adiff(a, b):
    return abs(((a - b + math.pi) % (2 * math.pi)) - math.pi)


# ------------------------------------------------------------------------------------------------ the hall's shape
class Hall:
    """The ring between the stairwell's railing and the room's wall, in Blender metres (station frame)."""

    def __init__(self, style, V, walls=None):
        self.style = style
        self.V = V
        room = V["room"]
        self.rc = ue_xy(room["centre"])
        self.H = room["height"] / 100.0
        self.R = room["radius"] / 100.0
        b0, b1 = room["box"]
        xs = sorted((b0[0] / 100.0, b1[0] / 100.0))
        ys = sorted((-b0[1] / 100.0, -b1[1] / 100.0))
        self.box = (xs[0], xs[1], ys[0], ys[1])
        self.kind = {"wing": "box"}.get(style, "cyl")
        fh = V["floor_hole"]
        self.hole = (fh[0] / 100.0, fh[2] / 100.0, -fh[3] / 100.0, -fh[1] / 100.0)
        ce = V.get("core_exit", "-x")
        self.exit = {"-x": (-1, 0), "+x": (1, 0), "-y": (0, 1), "+y": (0, -1)}[ce]
        self.doors = [ue_xy(d["at"]) for d in V.get("doors", [])]
        self.walls = walls          # [(angle rad, distance m, solid bool)] from the vestibule model, or None
        # the hall's own things kept where they are (UE furniture records) and the code's spots
        self.keep = [f for f in V.get("furniture", []) if f["item"] in KEEP]
        self.spots = {k: (ue_xy(s["at"]), s["yaw"]) for k, s in V.get("spots", {}).items()}

    # distance from the room's centre to the wall along angle a (rad)
    def wall(self, a):
        if self.walls:
            best = min(self.walls, key=lambda w: adiff(w[0], a))
            return best[1]
        if self.kind == "box":
            x0, x1, y0, y1 = self.box
            c, s = math.cos(a), math.sin(a)
            tx = ((x1 if c > 0 else x0) - self.rc[0]) / c if abs(c) > 1e-6 else 1e9
            ty = ((y1 if s > 0 else y0) - self.rc[1]) / s if abs(s) > 1e-6 else 1e9
            return min(tx, ty)
        return self.R

    def wall_i(self, a):
        """The distance to the wall along a, on the straight line between the two samples either side (the nearest
        sample's distance, wall(), steps along a flat wall)."""
        if not self.walls:
            return self.wall(a)
        ws = getattr(self, "_ws", None)
        if ws is None:
            ws = self._ws = sorted(self.walls)
        n = len(ws)
        aa = a % (2 * math.pi)
        k = 0
        while k < n and ws[k][0] % (2 * math.pi) <= aa:
            k += 1
        a0, r0, _ = ws[(k - 1) % n]
        a1, r1, _ = ws[k % n]
        p0 = (math.cos(a0) * r0, math.sin(a0) * r0)
        p1 = (math.cos(a1) * r1, math.sin(a1) * r1)
        dx, dy = math.cos(a), math.sin(a)
        ex, ey = p1[0] - p0[0], p1[1] - p0[1]
        den = dx * ey - dy * ex
        if abs(den) < 1e-9:
            return self.wall(a)
        t = (p0[0] * ey - p0[1] * ex) / den
        return t if t > 0 else self.wall(a)

    def core_off(self, a, off):
        """The distance along a to the outline `off` m outside the stairwell's opening."""
        x0, x1, y0, y1 = self.hole
        x0, x1, y0, y1 = x0 - off, x1 + off, y0 - off, y1 + off
        c, s = math.cos(a), math.sin(a)
        ox, oy = self.rc
        ts = [t for t in ((x1 - ox) / c if c > 1e-6 else None, (x0 - ox) / c if c < -1e-6 else None,
                          (y1 - oy) / s if s > 1e-6 else None, (y0 - oy) / s if s < -1e-6 else None) if t is not None and t > 0]
        return min(ts) if ts else 0.0

    def solid(self, a, half=0.0):
        """Is the wall solid (no window, no door) over the angles a +- half?"""
        if not self.walls:
            return False
        n = max(1, int(half / math.radians(2.5)))
        for k in range(-n, n + 1):
            aa = a + (half * k / n if n else 0.0)
            w = min(self.walls, key=lambda w: adiff(w[0], aa))
            if not w[2]:
                return False
        for d in self.doors:
            if adiff(self.ang(d), a) < half + math.atan2(1.2, self.wall(a)):
                return False
        return True

    # distance from the room's centre to the railing round the stairwell along angle a
    def core(self, a):
        x0, x1, y0, y1 = self.hole
        x0, x1, y0, y1 = x0 - RAIL, x1 + RAIL, y0 - RAIL, y1 + RAIL
        c, s = math.cos(a), math.sin(a)
        ox, oy = self.rc
        ts = []
        for t in ((x1 - ox) / c if c > 1e-6 else None, (x0 - ox) / c if c < -1e-6 else None,
                  (y1 - oy) / s if s > 1e-6 else None, (y0 - oy) / s if s < -1e-6 else None):
            if t is not None and t > 0:
                ts.append(t)
        return min(ts) if ts else 0.0

    def ang(self, p):
        return math.atan2(p[1] - self.rc[1], p[0] - self.rc[0])

    def at(self, a, r):
        return (self.rc[0] + math.cos(a) * r, self.rc[1] + math.sin(a) * r)

    def inward(self, a):
        """The kit yaw facing the room's centre from angle a."""
        return facing_yaw(-math.cos(a), -math.sin(a))


# ------------------------------------------------------------------------------------------------ dressing
class Dresser:
    def __init__(self, style, V, walls=None):
        self.h = Hall(style, V, walls)
        self.B = citykit.Building("tr_hall__" + style)
        self.look = LOOK[style]
        self.rnd = random.Random(sum(map(ord, style)) * 7)
        self.taken = []            # (angle, half-angle) spans of the wall used
        self.rail_taken = []       # (angle, half-width m) along the railing
        self.rail_keep = []        # (angle, why): the railing kept clear (the core's exit)
        self.big_wall = []         # (angle, half-angle, z0, z1): the centrepiece's wall
        self.out = {"lamps": [], "planters": [], "staff": [], "seats": [], "stands": [], "counter": None,
                    "keep": [k["item"] for k in self.h.keep], "notes": []}
        h = self.h
        # the clear ways: the core's exit concourse, the doors, the diagram, the kept things
        ea = math.atan2(h.exit[1], h.exit[0])
        self.exit_a = ea
        self.block(ea, math.radians(38), "exit")
        self.rail_keep.append((ea, "exit"))
        for d in h.doors:
            self.block(h.ang(d), math.atan2(1.0, h.wall(h.ang(d))), "door")
        for k in ("diagram", "kiosk"):
            if k in h.spots:
                p = h.spots[k][0]
                self.block(h.ang(p), math.atan2(1.0 if k == "diagram" else 0.9, max(1.0, math.dist(p, h.rc))), k)
        for f in h.keep:
            p = ue_xy(f["at"])
            self.block(h.ang(p), math.atan2(KEEP_R.get(f["item"], 0.8), max(1.0, math.dist(p, h.rc))), f["item"])

    def free_rail(self, a, half_m):
        r = self.h.core(a)
        return not any(adiff(a, b) < math.atan2(half_m + hb, r) for b, hb in self.rail_taken) and \
            not any(adiff(a, b) < math.radians(30) for b, why in self.rail_keep)

    def block(self, a, half, why=""):
        self.taken.append((a, half, why))

    def free(self, a, half):
        return not any(adiff(a, b) < half + hb for b, hb, _ in self.taken)

    def depth(self, a):
        """The free depth between the railing and the wall at angle a."""
        return self.h.wall(a) - self.h.core(a)

    # -------------------------------------------------------------- choosing where each corner goes
    def sides(self):
        """The three sides of the core away from its exit, best (deepest, least blocked) first."""
        ea = self.exit_a
        out = []
        for k in (1, 2, 3):
            a = ea + k * math.pi / 2
            # the free angular room round a, and the depth there
            span = 0.0
            for step in range(1, 30):
                d = math.radians(step * 2)
                if self.free(a + d, 0.0) and self.free(a - d, 0.0):
                    span = d
                else:
                    break
            out.append((a, span, self.depth(a)))
        return out

    # -------------------------------------------------------------- pieces along the wall
    def wall_point(self, a, off):
        r = self.h.wall(a) - off
        return self.h.at(a, r)

    def lamp(self, x, y, lumens, colour="#FFD9A8", radius=6.0, kind=None, drop=0.55):
        """A pendant under the ceiling (a real light in the game), its drop longer in a tall hall."""
        ceil = self.h.H
        drop = drop if ceil < 4.5 else ceil - 2.9
        r = kit.pendant(self.B, x, y, ceil, drop=drop, kind=kind or self.look["pend"], light=False)
        self.out["lamps"].append({"at": to_ue((x, y, 0), ceil - drop - 0.12), "lumens": lumens, "colour": colour,
                                  "radius": round(radius * 100)})
        return r

    def planter(self, a, off=0.3):
        p = self.wall_point(a, off)
        self.out["planters"].append({"at": to_ue((p[0], p[1], 0)), "yaw": ue_yaw(self.h.inward(a)) + 180.0,
                                     "plant": PLANTS[self.rnd.randrange(len(PLANTS))]})
        self.block(a, math.atan2(0.4, self.h.wall(a)), "planter")

    # -------------------------------------------------------------- the buffet
    def coffee_bar(self):
        """The hall already has the coffee bar (Aton, LyudLobby.cpp CoffeeBar: the counter faces its +X, 2.3 m long): the
        barista stands behind it; its menu and sign go on the wall behind."""
        h = self.h
        rec = next((f for f in h.keep if f["item"] == "CoffeeBar"), None)
        if rec is None:
            return False
        p = ue_xy(rec["at"])
        yu = rec["yaw"]
        f = (math.cos(math.radians(yu)), -math.sin(math.radians(yu)))         # Blender facing of its +X
        yaw = facing_yaw(*f)
        st = (p[0] - f[0] * 0.62, p[1] - f[1] * 0.62)
        cu = (p[0] + f[0] * 0.75, p[1] + f[1] * 0.75)
        self.out["staff"].append({"role": "barista", "at": to_ue((st[0], st[1], 0)), "yaw": ue_yaw(yaw)})
        self.out["counter"] = {"at": to_ue((p[0], p[1], 0), 1.05), "customer": to_ue((cu[0], cu[1], 0)), "yaw": ue_yaw(yaw),
                               "shop": "buffet", "lobby": "CoffeeBar"}
        self.out["stands"].append({"at": to_ue((cu[0], cu[1], 0)), "yaw": ue_yaw((yaw + 180) % 360), "kind": "counter"})
        a = h.ang(p)
        R = h.wall(a)
        if h.solid(a, math.atan2(0.5, R)) or not h.walls:
            bx, by = self.wall_point(a, 0.03)
            kit.menu_board(self.B, bx, by, 0.0, h.inward(a), name="menu", w=0.9, zc=2.1, seed=4)
        return True

    def buffet(self, a):
        h, B, look = self.h, self.B, self.look
        dep = self.depth(a)
        R = h.wall(a)
        d = 0.6 if dep >= 2.45 else 0.52
        staff = 0.8 if dep >= 2.45 else 0.7
        w = 2.0 if dep >= 2.45 else 1.6
        if dep < d + staff + WALK:
            self.out["notes"].append("buffet: no room (%.2f m)" % dep)
            return False
        hw = w / 2
        # never over a kept piece, a door or the diagram (Horizon's buffet stood in the aquarium, Amber's in the amber
        # case): slide along the ring to the nearest free angle, else no buffet on this side
        for k in range(15):
            da = math.radians(6 * ((k + 1) // 2)) * (1 if k % 2 else -1)
            if self.free(a + da, math.atan2(hw + 0.25, h.wall(a + da))):
                break
        else:
            self.out["notes"].append("buffet: side %d deg taken" % round(math.degrees(a)))
            return False
        if da:
            a += da
            dep, R = self.depth(a), h.wall(a)
            if dep < d + staff + WALK:
                self.out["notes"].append("buffet: no room (%.2f m)" % dep)
                return False
        # the counter's back line: the staff's gap to the wall at least `staff` at its ends too
        if h.kind == "cyl" and not h.walls:
            r_back = min(math.sqrt(max(0.0, (R - staff) ** 2 - hw ** 2)), R - staff)
        else:
            r_back = min(h.wall(a + math.atan2(hw, R)), h.wall(a - math.atan2(hw, R)), R) - staff
        r_c = r_back - d / 2
        if r_c - d / 2 - h.core(a) < WALK - 0.05:
            self.out["notes"].append("buffet: too tight")
            return False
        x, y = h.at(a, r_c)
        yaw = h.inward(a)
        c = kit.bar_counter(B, x, y, 0.0, yaw, w=w, d=d, front=look["front"], taps=0, back=False, seed=3)
        top = c["top"]
        fx, fy = math.cos(a), math.sin(a)                  # outward
        tx, ty = -fy, fx                                   # along the counter
        def on(u, v):                                      # a point on the top: u along, v toward the customer
            return (x + tx * u - fx * v, y + ty * u - fy * v)
        sx, sy = on(-0.55, 0.0)
        kit.samovar(B, sx, sy, top, yaw)
        for k, u in enumerate((-0.15, 0.05, 0.25)):
            px, py = on(u, -0.12)
            hk.glass_tea(B, px, py, top, yaw + 20 * k)            # tea in glass holders, as a station buffet pours it
        px, py = on(0.6, 0.05)
        kit.cash_register(B, px, py, top, yaw)
        px, py = on(0.35, 0.1)
        kit.teapot(B, px, py, top, yaw)
        self.buffet_at = {"on": on, "top": top, "yaw": yaw, "a": a, "w": w}
        # behind: two shelves of goods and the menu on the wall (on a window only the low shelf)
        span = math.atan2(hw + 0.2, R)
        solid = h.solid(a, span) or not h.walls
        bx, by = self.wall_point(a, 0.03)
        if solid:
            kit.wall_shelf(B, *self.wall_point(a - math.atan2(0.5, R), 0.03), 0.0, yaw, w=0.9, zt=1.45, seed=1)
            kit.wall_shelf(B, *self.wall_point(a + math.atan2(0.5, R), 0.03), 0.0, yaw, w=0.9, zt=1.45, seed=2)
            kit.menu_board(B, bx, by, 0.0, yaw, name="menu", w=0.9, zc=2.05, seed=4)
        else:
            kit.shop_counter(B, *self.wall_point(a, 0.25), 0.0, yaw, w=1.4, d=0.4, h=0.9) if hasattr(kit, "shop_counter") else None
        # the sign hung over the counter, two lamps
        if h.H > 2.9:
            sx, sy = on(0.0, -0.05)
            kit.sign_plate(B, sx, sy, 0.0, yaw, name="sign_buffet", w=1.0, zc=min(2.55, h.H - 0.45), hang=True)
        for u in (-0.6, 0.6):
            lx, ly = on(u, 0.15)
            self.lamp(lx, ly, 900, "#FFD49A", 4.5, kind="cone", drop=0.75)
        st = c["staff"]
        cu = c["customer"]
        self.out["staff"].append({"role": "barista", "at": to_ue((st[0], st[1], 0)), "yaw": ue_yaw(yaw)})
        self.out["counter"] = {"at": to_ue((x, y, 0), top), "customer": to_ue((cu[0], cu[1], 0)), "yaw": ue_yaw(yaw),
                               "shop": "buffet"}
        self.out["stands"].append({"at": to_ue((cu[0], cu[1], 0)), "yaw": ue_yaw((yaw + 180) % 360), "kind": "counter"})
        self.block(a, math.atan2(hw + 0.35, R), "buffet")
        for e in (a - math.atan2(hw + 0.7, R), a + math.atan2(hw + 0.7, R)):
            if self.free(e, math.atan2(0.3, R)) and self.depth(e) > 0.6 + WALK:
                self.planter(e)
        return True

    # -------------------------------------------------------------- the waiting corner
    def waiting(self, a):
        h, B = self.h, self.B
        R = h.wall(a)
        made = 0
        for k, n in ((0, 4), (1, 3), (-1, 3), (2, 2), (-2, 2)):
            seg = n * 0.52
            # rows on a polygon round the wall, each tangent at its own angle
            da = 2 * math.atan2(seg / 2 + 0.12, R - 0.4) * k
            aa = a + da
            if not self.free(aa, math.atan2(seg / 2 + 0.05, R)):
                continue
            off = 0.36 + (R - math.sqrt(max(0.0, R * R - (seg / 2) ** 2)) if h.kind == "cyl" else 0.0)
            dep = self.depth(aa)
            if dep < off + 0.3 + WALK:
                continue
            x, y = self.wall_point(aa, off)
            yaw = h.inward(aa)
            r = kit.waiting_row(B, x, y, 0.0, yaw, n=n, mat=self.look["seat"])
            for s in r["seats"]:
                self.out["seats"].append({"at": to_ue((s[0], s[1], 0)), "yaw": ue_yaw(s[3]), "height": round(s[2] * 100)})
            self.block(aa, math.atan2(seg / 2 + 0.05, R), "seats")
            made += 1
        # a row with its back to the stairwell's railing, looking at the windows (where the ring is deep enough)
        for k in (0, 1, -1):
            aa = a + k * math.radians(24)
            dep = self.depth(aa)
            if dep < 0.6 + WALK + 0.65 or not self.free_rail(aa, 0.9):
                continue
            r0 = h.core(aa) + 0.34
            x, y = h.at(aa, r0)
            yaw = facing_yaw(math.cos(aa), math.sin(aa))
            r = kit.waiting_row(B, x, y, 0.0, yaw, n=3, mat=self.look["seat"])
            for s_ in r["seats"]:
                self.out["seats"].append({"at": to_ue((s_[0], s_[1], 0)), "yaw": ue_yaw(s_[3]), "height": round(s_[2] * 100)})
            self.rail_taken.append((aa, 0.9))
            made += 1
            break
        if made:
            if h.solid(a, math.atan2(0.3, R)) or not h.walls:
                kit.wall_clock(B, *self.wall_point(a, 0.02), 0.0, h.inward(a), zc=min(2.45, h.H - 0.5))
            lx, ly = h.at(a, (h.core(a) + R) / 2)
            self.lamp(lx, ly, 1000)
            if all(math.dist((lx, ly), ue_xy(f["at"])) > 1.9 for f in h.keep) and \
                    all(math.dist((lx, ly), (pl["at"][0] / 100.0, -pl["at"][1] / 100.0)) > 1.4 for pl in self.out["planters"]):
                kit.rug(B, lx, ly, 0.0, h.inward(a), w=2.4, d=max(1.2, min(1.8, self.depth(a) - 0.5)), seed=3)
            for e in (a - 0.62, a + 0.62):
                if self.free(e, math.atan2(0.3, R)) and self.depth(e) > 0.6 + WALK:
                    self.planter(e)
        return made > 0

    # -------------------------------------------------------------- the cafe corner
    def cafe(self, a):
        h, B = self.h, self.B
        R = h.wall(a)
        made = 0
        placed = []
        for k in (0, -2, 2, -1, 1):
            aa = a + k * math.atan2(0.9, R)
            if not self.free(aa, math.atan2(0.75, R)):
                continue
            off = 0.62
            if self.depth(aa) < off + 0.35 + WALK:
                continue
            x, y = self.wall_point(aa, off)
            kit.table_round(B, x, y, 0.0, 0.0, r=0.32)
            placed.append(aa)
            # two chairs either side along the wall, facing the table
            tx, ty = -math.sin(aa), math.cos(aa)
            for sgn in (-1, 1):
                cx, cy = x + tx * 0.55 * sgn, y + ty * 0.55 * sgn
                yaw = facing_yaw(-tx * sgn, -ty * sgn)
                r = kit.chair(B, cx, cy, 0.0, yaw, kind="tube", mat=self.look["seat"])
                for s in r["seats"]:
                    self.out["seats"].append({"at": to_ue((s[0], s[1], 0)), "yaw": ue_yaw(s[3]), "height": round(s[2] * 100),
                                              "table": True})
            if made == 0:
                kit.newspaper(B, x + 0.08, y - 0.05, 0.75, 20)
            else:
                kit.cup(B, x - 0.1, y + 0.05, 0.75, 0)
            if h.H > 2.9 and made < 2:
                self.lamp(x, y, 650, "#FFDCA8", 3.5, kind="opal", drop=0.9)
            self.block(aa, math.atan2(0.85, R), "cafe")
            made += 1
            if made == 3:
                break
        if made:
            # a rug under the tables (only as wide as they spread)
            am = math.atan2(sum(math.sin(q) for q in placed), sum(math.cos(q) for q in placed))
            span = max([adiff(q, am) for q in placed]) * 2 * (R - 0.62) + 1.6
            rx, ry = self.wall_point(am, 0.7)
            kit.rug(B, rx, ry, 0.0, h.inward(am), w=min(3.4, span), d=1.3, seed=9)
        if made and self.depth(a) > 0.7 + WALK + 0.7 and self.free_rail(a, 0.5):
            x, y = h.at(a, h.core(a) + 0.45)
            r = kit.high_table(B, x, y, 0.0, 0.0)
            for sp in r.get("spots", [])[:2]:
                self.out["stands"].append({"at": to_ue((sp[0], sp[1], 0)), "yaw": ue_yaw(facing_yaw(x - sp[0], y - sp[1])), "kind": "table"})
            self.rail_taken.append((a, 0.5))
        if made:
            for e in (a - 0.7, a + 0.7):
                if self.free(e, math.atan2(0.5, R)) and self.depth(e) > 0.4 + WALK and (h.solid(e, math.atan2(0.5, R)) or not h.walls):
                    kit.magazine_rack(B, *self.wall_point(e, 0.02), 0.0, h.inward(e), w=0.8, seed=5)
                    self.block(e, math.atan2(0.5, R), "rack")
                    self.out["stands"].append({"at": to_ue((*self.wall_point(e, 0.7), 0)), "yaw": ue_yaw((h.inward(e) + 180) % 360),
                                               "kind": "read"})
                    break
        return made > 0

    # -------------------------------------------------------------- the attendant at the old kiosk spot
    def attendant(self):
        h, B = self.h, self.B
        if "kiosk" not in h.spots:
            return
        p, yaw_ue = h.spots["kiosk"]
        # the spot's +X faces the visitor (code's kiosk): kit yaw facing that way
        f = (math.cos(math.radians(yaw_ue)), -math.sin(math.radians(yaw_ue)))
        yaw = facing_yaw(*f)
        x, y = p[0] - f[0] * 0.35, p[1] - f[1] * 0.35
        # the attendant stands 0.76 m behind the desk's middle: keep that spot 0.35 m off the wall (the kiosk stood
        # against it, and a desk set back from it put her inside the wall)
        for _ in range(8):
            sx, sy = x - f[0] * 0.76, y - f[1] * 0.76
            rs = math.hypot(sx - h.rc[0], sy - h.rc[1])
            lim = h.wall(h.ang((sx, sy))) - 0.35
            if rs <= lim:
                break
            x, y = x + f[0] * (rs - lim + 0.02), y + f[1] * (rs - lim + 0.02)
        r = kit.reception_desk(B, x, y, 0.0, yaw, w=1.3, d=0.62, front=self.look["front"] if self.look["front"] != "CT_Leather" else "CT_PlasterBlue")
        # the telephone on her work top (it stood inside the raised front), the desk kept for its things (life())
        F = citykit.geom.Frame(x, y, math.radians(yaw))
        self.desk = {"x": x, "y": y, "yaw": yaw, "w": 1.3, "d": 0.62, "F": F, "f": f}
        tx, ty, _ = F((0.4, 0.1, 0.0))
        kit.telephone(B, tx, ty, 0.75, yaw + 8)
        st = r["staff"]
        self.out["staff"].append({"role": "attendant", "at": to_ue((st[0], st[1], 0)), "yaw": ue_yaw(yaw)})
        if h.H > 2.9:
            self.lamp(x - f[0] * 0.2, y - f[1] * 0.2, 700, "#FFE2B8", 3.5, kind="cone", drop=0.8)

    # -------------------------------------------------------------- walls: wainscot, skirting, posters
    def walls(self):
        h, B, look = self.h, self.B, self.look
        if not h.walls:
            return
        m = B.detail
        n = len(h.walls)
        ws = sorted(h.walls)
        posters = 0
        run = []
        frieze = look["front"] if look["front"] != "CT_Leather" else look["seat"]
        zf = min(h.H - 0.36, 3.0)
        field = LEAP[h.style]["field"]
        pil = []                   # the pilasters: (the point on the wall, the normal into the room)
        moulds = []                # the field's framed panels: (facet ends, length, normal, from, to along it)

        def simplify(run, tol=0.008):
            """Drop the samples that lie on the straight stretch between their neighbours (the room is a polygon of
            9-10 degree facets sampled every 2.5: the same wainscot in a third of the faces)."""
            pts = [h.at(a, r) for a, r, _ in run]
            keep = [0]
            i = 0
            while i < len(run) - 1:
                j = i + 1
                while j + 1 < len(run):
                    (x0, y0), (x1, y1) = pts[i], pts[j + 1]
                    L = math.hypot(x1 - x0, y1 - y0) or 1e-9
                    if max(abs((x1 - x0) * (pts[k][1] - y0) - (y1 - y0) * (pts[k][0] - x0)) / L for k in range(i + 1, j + 1)) > tol:
                        break
                    j += 1
                keep.append(j)
                i = j
            return [run[k] for k in keep]

        def flush(run):
            if len(run) < 2:
                return
            run = simplify(run)
            acc = [0.0, 0.9]                # the run's length so far, where the next pilaster goes
            pil0 = len(pil)
            for (a0, r0, _), (a1, r1, _) in zip(run, run[1:]):
                p0 = h.at(a0, r0 - 0.012)
                p1 = h.at(a1, r1 - 0.012)
                q0 = h.at(a0, r0 - 0.035)
                q1 = h.at(a1, r1 - 0.035)
                # panel 0..0.95 (front face toward the room), a rail on top, a dark skirting at the foot
                m.face(look["panel"], [(q1[0], q1[1], 0.1), (q0[0], q0[1], 0.1), (q0[0], q0[1], 0.95), (q1[0], q1[1], 0.95)])
                m.face(look["panel"], [(q0[0], q0[1], 0.95), (p0[0], p0[1], 0.95), (p1[0], p1[1], 0.95), (q1[0], q1[1], 0.95)])
                s0, s1 = h.at(a0, r0 - 0.05), h.at(a1, r1 - 0.05)
                m.face("CT_ConcreteDark", [(s1[0], s1[1], 0.0), (s0[0], s0[1], 0.0), (s0[0], s0[1], 0.1), (s1[0], s1[1], 0.1)])
                m.face("CT_ConcreteDark", [(s0[0], s0[1], 0.1), (q0[0], q0[1], 0.1), (q1[0], q1[1], 0.1), (s1[0], s1[1], 0.1)])
                # a painted frieze under the ceiling in the hall's colour, a thin brass picture rail under it
                f0, f1 = h.at(a0, r0 - 0.008), h.at(a1, r1 - 0.008)
                m.face(frieze, [(f1[0], f1[1], zf), (f0[0], f0[1], zf), (f0[0], f0[1], zf + 0.32), (f1[0], f1[1], zf + 0.32)])
                g0, g1 = h.at(a0, r0 - 0.025), h.at(a1, r1 - 0.025)
                m.face(kit.BRASS, [(g1[0], g1[1], zf - 0.03), (g0[0], g0[1], zf - 0.03), (g0[0], g0[1], zf), (g1[0], g1[1], zf)])
                t0, t1 = h.at(a0, r0 - 0.06), h.at(a1, r1 - 0.06)
                m.face(kit.BRASS, [(t1[0], t1[1], 0.95), (t0[0], t0[1], 0.95), (t0[0], t0[1], 0.99), (t1[0], t1[1], 0.99)])
                m.face(kit.BRASS, [(t0[0], t0[1], 0.99), (p0[0], p0[1], 0.99), (p1[0], p1[1], 0.99), (t1[0], t1[1], 0.99)])
                # (round 5) the wall painted in the hall's colour between the dado's rail and the picture rail, and
                # slim pilasters in the panel's wood every ~1.7 m: the white stretches read as a finished wall
                e0, e1 = h.at(a0, r0 - 0.005), h.at(a1, r1 - 0.005)
                m.face(field, [(e1[0], e1[1], 0.99), (e0[0], e0[1], 0.99), (e0[0], e0[1], zf - 0.03), (e1[0], e1[1], zf - 0.03)])
                L = math.dist(e0, e1)
                if L > 0.05:
                    nx, ny = -(e1[1] - e0[1]) / L, (e1[0] - e0[0]) / L        # the segment's normal toward the room
                    mx, my = (e0[0] + e1[0]) / 2, (e0[1] + e1[1]) / 2
                    if (h.rc[0] - mx) * nx + (h.rc[1] - my) * ny < 0:
                        nx, ny = -nx, -ny
                    # a pilaster every 1.7 m along the run (counted over its facets), never within 0.15 m of a facet's end
                    while acc[0] + L >= acc[1]:
                        tm = (acc[1] - acc[0]) / L
                        if 0.15 / L < tm < 1 - 0.15 / L:
                            ta, tb = tm - 0.06 / L, tm + 0.06 / L
                            A = (e0[0] + (e1[0] - e0[0]) * ta + nx * 0.012, e0[1] + (e1[1] - e0[1]) * ta + ny * 0.012)
                            Bq = (e0[0] + (e1[0] - e0[0]) * tb + nx * 0.012, e0[1] + (e1[1] - e0[1]) * tb + ny * 0.012)
                            m.face("CT_Stone", [(Bq[0], Bq[1], 0.99), (A[0], A[1], 0.99), (A[0], A[1], zf - 0.03), (Bq[0], Bq[1], zf - 0.03)])
                            pil.append(((e0[0] + (e1[0] - e0[0]) * tm, e0[1] + (e1[1] - e0[1]) * tm), (nx, ny)))
                            acc[1] += 1.7
                        else:
                            acc[1] += 0.2
                    acc[0] += L
                    # brass panel mouldings in the field: one framed panel per stretch between pilasters and facet ends
                    ux_, uy_ = (e1[0] - e0[0]) / L, (e1[1] - e0[1]) / L
                    cuts_t = [0.0] + sorted(math.dist(e0, q_) / L for q_, nn in pil[pil0:]
                                            if abs((q_[0] - e0[0]) * uy_ - (q_[1] - e0[1]) * ux_) < 0.01 and
                                            0.0 < (q_[0] - e0[0]) * ux_ + (q_[1] - e0[1]) * uy_ < L) + [1.0]
                    for ta, tb in zip(cuts_t, cuts_t[1:]):
                        ia = 0.1 if ta == 0.0 else 0.14
                        ib = 0.1 if tb == 1.0 else 0.14
                        u0, u1 = ta * L + ia, tb * L - ib
                        if u1 - u0 < 0.45:
                            continue
                        moulds.append((e0, e1, L, nx, ny, u0, u1))
        for i in range(n):
            a, r, s = ws[i]
            door = any(adiff(h.ang(d), a) < math.atan2(1.0, r) for d in h.doors)
            if s and not door:
                run.append(ws[i])
            else:
                flush(run)
                run = []
        if run and ws[0][2] and len(run) < n:
            flush(run + [ws[0]])
        else:
            flush(run)
        zb_, zt_ = 1.13, zf - 0.17
        for e0, e1, L, nx, ny, u0, u1 in moulds:
            tx, ty = (e1[0] - e0[0]) / L, (e1[1] - e0[1]) / L
            P = lambda u, z, o=0.009: (e0[0] + tx * u + nx * o, e0[1] + ty * u + ny * o, z)
            w_ = 0.022
            for (ua, za, ub, zb2) in ((u0, zb_, u1, zb_ + w_), (u0, zt_ - w_, u1, zt_), (u0, zb_, u0 + w_, zt_), (u1 - w_, zb_, u1, zt_)):
                m.face(kit.BRASS, [P(ub, za), P(ua, za), P(ua, zb2), P(ub, zb2)])
        # posters and mosaic panels on solid wall over the wainscot, where nothing stands in front
        cells = ["travel", "map", look["tile"], "poster_birds", "travel", "poster_sun"]
        used = set()
        mc = self.mural(zf)
        if mc:
            used.add(mc)
        rx = random.Random(sum(map(ord, h.style)) * 31)
        extra = ["travel_2", "travel_0", "travel_1", "travel_3", "travel_4", "poster_cons_0", "poster_cons_2",
                 "poster_sun_1", "poster_sun_0", "poster_birds_0", "poster_birds_1", "poster_birds_2", "map_coast"]
        extra = extra[:1] + rx.sample(extra[1:], len(extra) - 1)
        for k in range(36):
            a = self.exit_a + math.pi + k * math.radians(10) * (1 if k % 2 else -1) * 0.5
            R = h.wall(a)
            if not h.solid(a, math.atan2(0.45, R)):
                continue
            if any(adiff(a, b) < math.atan2(0.4, R) + hb for b, hb, why in self.taken if why in ("buffet", "rack", "door", "exit")):
                continue
            if any(adiff(a, b) < math.atan2(0.9, R) for b in getattr(self, "_hung", [])):
                continue
            if any(adiff(a, b) < hb + math.atan2(0.45, R) for b, hb, z0_, z1_ in self.big_wall):
                continue
            x, y = self.wall_point(a, 0.04)
            if posters < 6:
                name = cells[posters % len(cells)]
                if name.startswith("tile"):
                    r_ = kit.mosaic_panel(B, x, y, 0.0, h.inward(a), name=name, w=0.8, h=0.8, zc=1.75, seed=k)
                else:
                    if kit.cell(name, kit._rng(k + 11, x, y, "poster")) in used:      # never the same picture twice
                        name = next((c for c in sorted(kit.ATLAS) if c.startswith(name + "_") and c not in used), name)
                    r_ = kit.poster(B, x, y, 0.0, h.inward(a), name=name, w=0.55, zc=1.7, seed=k + 11)
                used.add(r_.get("cell"))
            else:
                # and four framed pictures more (2026-12-22: the walls read bare): station posters and town views,
                # never a cell twice in the hall
                name = next((c for c in extra if c in kit.ATLAS and c not in used), None)
                if name is None:
                    break
                used.add(name)
                kit.poster(B, x, y, 0.0, h.inward(a), name=name, w=0.55, zc=1.7)
            self._hung = getattr(self, "_hung", []) + [a]
            posters += 1
            if posters >= 10:
                break
        self.sconces(pil, zf)

    def sconces(self, pil, zf):
        """(round 5) An opal sconce on every other pilaster that has the wall free over the pictures (decor: no light)."""
        h, B = self.h, self.B
        zc = min(2.28, zf - 0.32)
        busy = []
        for it in getattr(B, "kit_items", []):
            if it["kind"] == "ceiling" or it["z1"] < zc - 0.2 or it["z0"] > zc + 0.2:
                continue
            busy.append([tuple(q[:2]) for q in it["foot"]])
        n = 0
        for k, (q, (nx, ny)) in enumerate(pil):
            a = h.ang(q)
            if any(adiff(a, b) < hb for b, hb, z0, z1 in self.big_wall if z0 < zc + 0.2 and z1 > zc - 0.2):
                continue
            if any(adiff(a, b) < hb + 0.03 for b, hb, why in self.taken if why in ("door", "exit", "diagram", "kiosk", "buffet") or why in KEEP):
                continue
            probe = [(q[0] + nx * 0.1 + ny * t, q[1] + ny * 0.1 - nx * t) for t in (-0.2, 0.0, 0.2)]
            if any(self._in_poly(pp, f) for pp in probe for f in busy):
                continue
            hk.sconce(B, q[0] + nx * 0.013, q[1] + ny * 0.013, 0.0, facing_yaw(nx, ny), zc=zc)
            self.big_wall.append((a, math.atan2(0.12, h.wall(a)), zc - 0.15, zc + 0.18))
            n += 1
        if n:
            log(h.style, "sconces", n)

    # -------------------------------------------------------------- (round 5) the hall's centrepiece
    def mural(self, zf):
        """The hall's centrepiece on the solid wall nearest the way the traveller arrives (the core's exit; outside its
        concourse): a big panel of an atlas cell (the town's plan at Aton, a sea mosaic, the coast chart) curved along
        the wall in strips, a brass frame, a gallery light over it with one real lamp (the hall's one new light).
        Returns the cell (the posters never repeat it)."""
        h, B = self.h, self.B
        self.big_wall = []
        if not h.walls:
            return None
        cell, W, Hm = LEAP[h.style]["mural"]
        if cell not in kit.ATLAS:
            return None
        z1 = min(zf - 0.26, 2.75)
        z0 = z1 - Hm
        if z0 < 1.08:
            z0 = 1.08
            Hm = z1 - z0
            W = Hm * (LEAP[h.style]["mural"][1] / LEAP[h.style]["mural"][2])
        busy = []
        for it in getattr(B, "kit_items", []):
            if it["kind"] == "ceiling" or it["z1"] < z0 - 0.1 or it["z0"] > z1 + 0.15 or it["name"] in ("rug",):
                continue
            xs = [q[0] for q in it["foot"]]
            ys = [q[1] for q in it["foot"]]
            cx, cy = sum(xs) / len(xs), sum(ys) / len(ys)
            if math.dist((cx, cy), h.rc) < h.wall(h.ang((cx, cy))) - 1.0:
                continue
            busy.append((h.ang((cx, cy)), max(adiff(h.ang(q[:2]), h.ang((cx, cy))) for q in it["foot"]) + 0.03))
        best = None
        for k in range(144):
            a = 2 * math.pi * k / 144
            R = h.wall(a)
            half = math.atan2(W / 2 + 0.12, R)
            if not h.solid(a, half):
                continue
            if any(adiff(a, b) < half + hb for b, hb, why in self.taken
                   if why in ("exit", "door", "diagram", "kiosk", "buffet", "rack", "planter") or why in KEEP):
                continue
            if any(adiff(a, b) < half + hb for b, hb in busy):
                continue
            sc = adiff(a, self.exit_a)
            if best is None or sc < best[0]:
                best = (sc, a, half)
        if best is None:
            self.out["notes"].append("mural: no free wall")
            return None
        _, a, half = best
        hw = math.atan2(W / 2, h.wall(a))
        n = max(2, int(math.ceil(W / 0.35)))
        m = B.detail
        angs = [a + hw - 2 * hw * j / n for j in range(n + 1)]        # left to right seen from the room
        pts = [h.at(q, h.wall_i(q) - 0.02) for q in angs]
        for j in range(n):
            pL, pR = pts[j], pts[j + 1]
            hk.atlas_quad(m, cell, [(pL[0], pL[1], z0), (pR[0], pR[1], z0), (pR[0], pR[1], z1), (pL[0], pL[1], z1)],
                          rect=(j / n, 0.0, (j + 1) / n, 1.0))
        # the frame: brass bands over and under it, a brass edge either side, 1 cm proud of the picture
        fr = [h.at(q, h.wall_i(q) - 0.03) for q in angs]
        bk = [h.at(q, h.wall_i(q) - 0.006) for q in angs]
        for j in range(n):
            for za, zb in ((z0 - 0.06, z0), (z1, z1 + 0.06)):
                m.face(kit.BRASS, [(fr[j][0], fr[j][1], za), (fr[j + 1][0], fr[j + 1][1], za), (fr[j + 1][0], fr[j + 1][1], zb), (fr[j][0], fr[j][1], zb)])
            hk.two_sided(m, kit.BRASS, [(bk[j][0], bk[j][1], z1 + 0.06), (fr[j][0], fr[j][1], z1 + 0.06), (fr[j + 1][0], fr[j + 1][1], z1 + 0.06), (bk[j + 1][0], bk[j + 1][1], z1 + 0.06)])
        for q, sgn in ((angs[0], 1), (angs[-1], -1)):
            R = h.wall_i(q)
            t = (-math.sin(q) * sgn, math.cos(q) * sgn)                  # outward along the wall
            pA, pB = h.at(q, R - 0.03), h.at(q, R - 0.006)
            o = (pA[0] + t[0] * 0.05, pA[1] + t[1] * 0.05)
            hk.two_sided(m, kit.BRASS, [(o[0], o[1], z0 - 0.06), (pA[0], pA[1], z0 - 0.06), (pA[0], pA[1], z1 + 0.06), (o[0], o[1], z1 + 0.06)])
            ob = (pB[0] + t[0] * 0.05, pB[1] + t[1] * 0.05)
            hk.two_sided(m, kit.BRASS, [(o[0], o[1], z0 - 0.06), (o[0], o[1], z1 + 0.06), (ob[0], ob[1], z1 + 0.06), (ob[0], ob[1], z0 - 0.06)])
        # the picture light and its lamp: a warm wash down the mural
        pc, n_, yw = self.wall_frame(a)
        zl = min(z1 + 0.2, zf - 0.06)
        hk.picture_light(B, pc[0] + n_[0] * 0.01, pc[1] + n_[1] * 0.01, 0.0, yw, w=min(1.3, W * 0.7), zc=zl)
        self.out["lamps"].append({"at": to_ue((pc[0] + n_[0] * 0.55, pc[1] + n_[1] * 0.55, 0), zl - 0.15), "lumens": 520,
                                  "colour": "#FFC98C", "radius": 380})
        self.big_wall.append((a, half, z0 - 0.1, zl + 0.08))
        self._hung = getattr(self, "_hung", []) + [a]
        self.mural_at = (a, W, z0, z1)
        log(h.style, "mural", cell, "at %d deg" % round(math.degrees(a)))
        return cell

    # -------------------------------------------------------------- floor and ceiling: a stone border round the stairwell, a
    # dark band along the wall, a wooden cove with a glowing strip round the opening under a low ceiling
    def finish(self):
        h, m = self.h, self.B.detail
        x0, x1, y0, y1 = h.hole
        def ring_band(o0, o1, z, mat, up=True):
            pts0 = [(x0 - o0, y0 - o0), (x1 + o0, y0 - o0), (x1 + o0, y1 + o0), (x0 - o0, y1 + o0)]
            pts1 = [(x0 - o1, y0 - o1), (x1 + o1, y0 - o1), (x1 + o1, y1 + o1), (x0 - o1, y1 + o1)]
            for i in range(4):
                j = (i + 1) % 4
                q = [(pts0[i][0], pts0[i][1], z), (pts1[i][0], pts1[i][1], z), (pts1[j][0], pts1[j][1], z), (pts0[j][0], pts0[j][1], z)]
                m.face(mat, q if not up else q[::-1] if False else q)
        # the floor's stone border round the railing (faces up: CCW seen from above)
        for i, (o0, o1, mat) in enumerate(((RAIL + 0.02, RAIL + 0.30, "CT_Stone"), (RAIL + 0.30, RAIL + 0.34, kit.BRASS))):
            pts0 = [(x0 - o0, y0 - o0), (x1 + o0, y0 - o0), (x1 + o0, y1 + o0), (x0 - o0, y1 + o0)]
            pts1 = [(x0 - o1, y0 - o1), (x1 + o1, y0 - o1), (x1 + o1, y1 + o1), (x0 - o1, y1 + o1)]
            for k in range(4):
                j = (k + 1) % 4
                m.face(mat, [(pts1[k][0], pts1[k][1], 0.004), (pts1[j][0], pts1[j][1], 0.004),
                             (pts0[j][0], pts0[j][1], 0.004), (pts0[k][0], pts0[k][1], 0.004)][::-1])
        # a dark band along the wall
        # (along the wall's own samples, the straight stretches in one face: a third of the faces of every 3.75 degrees)
        n = 96
        angs = [2 * math.pi * k / n for k in range(n)] if not h.walls else sorted(w[0] for w in h.walls)
        pts = [h.at(a, h.wall(a)) for a in angs]
        keep = []
        for i in range(len(angs)):
            p_, c_, n_ = pts[i - 1], pts[i], pts[(i + 1) % len(angs)]
            L = math.dist(p_, n_) or 1e-9
            if abs((n_[0] - p_[0]) * (c_[1] - p_[1]) - (n_[1] - p_[1]) * (c_[0] - p_[0])) / L > 0.008:
                keep.append(angs[i])
        if len(keep) < 8:
            keep = angs
        for k in range(len(keep)):
            a0, a1 = keep[k], keep[(k + 1) % len(keep)]
            if a1 <= a0:
                a1 += 2 * math.pi
            if any(adiff(h.ang(d), (a0 + a1) / 2) < math.atan2(0.9, h.wall(a0)) + (a1 - a0) / 2 for d in h.doors):
                continue
            p0, p1 = h.at(a0, h.wall(a0) - 0.06), h.at(a1, h.wall(a1) - 0.06)
            q0, q1 = h.at(a0, h.wall(a0) - 0.36), h.at(a1, h.wall(a1) - 0.36)
            m.face("CT_ConcreteDark", [(q0[0], q0[1], 0.004), (q1[0], q1[1], 0.004), (p1[0], p1[1], 0.004), (p0[0], p0[1], 0.004)])
        self.terrazzo(keep)
        # the cove round the opening under a low ceiling: a wooden fascia, its underside glowing
        if h.H < 4.5:
            zt, zb = h.H - 0.02, h.H - 0.32
            o0, o1 = RAIL + 0.05, RAIL + 0.45
            c0 = [(x0 - o0, y0 - o0), (x1 + o0, y0 - o0), (x1 + o0, y1 + o0), (x0 - o0, y1 + o0)]
            c1 = [(x0 - o1, y0 - o1), (x1 + o1, y0 - o1), (x1 + o1, y1 + o1), (x0 - o1, y1 + o1)]
            for k in range(4):
                j = (k + 1) % 4
                # outer face (toward the room), inner face (toward the stairwell), the glowing underside
                m.face(self.look["panel"], [(c1[k][0], c1[k][1], zb), (c1[j][0], c1[j][1], zb), (c1[j][0], c1[j][1], zt), (c1[k][0], c1[k][1], zt)][::-1])
                m.face(self.look["panel"], [(c0[k][0], c0[k][1], zb), (c0[j][0], c0[j][1], zb), (c0[j][0], c0[j][1], zt), (c0[k][0], c0[k][1], zt)])
                m.face("CT_Opal", [(c0[k][0], c0[k][1], zb), (c1[k][0], c1[k][1], zb), (c1[j][0], c1[j][1], zb), (c0[j][0], c0[j][1], zb)][::-1])

    # -------------------------------------------------------------- (round 5) the floor a traveller remembers
    def terrazzo(self, keep):
        """The ring's floor as terrazzo bays (the speckled atlas cell, under everything else: 2 mm) from the stone border
        round the railing to the dark band along the wall, brass strips between the bays (every ~1.3 m along the wall
        and at the stairwell's corners), stone dots along the dark band."""
        h, m = self.h, self.B.detail
        x0, x1, y0, y1 = h.hole
        inner = RAIL + 0.30
        corners = [h.ang(q) % (2 * math.pi) for q in ((x0 - inner, y0 - inner), (x1 + inner, y0 - inner),
                                                     (x1 + inner, y1 + inner), (x0 - inner, y1 + inner))]
        base = sorted({round(a % (2 * math.pi), 5) for a in keep} | {round(c, 5) for c in corners})
        cuts = []
        for k in range(len(base)):
            a0, a1 = base[k], base[(k + 1) % len(base)]
            if a1 <= a0:
                a1 += 2 * math.pi
            L = math.dist(h.at(a0, h.wall_i(a0)), h.at(a1, h.wall_i(a1)))
            nsub = max(1, int(round(L / 1.3)))
            for j in range(nsub):
                cuts.append(a0 + (a1 - a0) * j / nsub)
        strips = set(round(c % (2 * math.pi), 5) for c in corners)
        nb = len(cuts)
        for k in range(nb):
            a0, a1 = cuts[k], cuts[(k + 1) % nb]
            if a1 <= a0:
                a1 += 2 * math.pi
            i0, i1 = h.at(a0, h.core_off(a0, inner)), h.at(a1, h.core_off(a1, inner))
            o0, o1 = h.at(a0, h.wall_i(a0) - 0.34), h.at(a1, h.wall_i(a1) - 0.34)
            hk.atlas_quad(m, TERRAZZO, [(i0[0], i0[1], 0.002), (o0[0], o0[1], 0.002), (o1[0], o1[1], 0.002), (i1[0], i1[1], 0.002)])
        # brass strips across the ring at every second cut and the corners (a bay of two cells between them)
        for k, a in enumerate(cuts):
            if k % 2 and round(a % (2 * math.pi), 5) not in strips:
                continue
            i0, o0 = h.at(a, h.core_off(a, inner + 0.04)), h.at(a, h.wall_i(a) - 0.34)
            L = math.dist(i0, o0) or 1.0
            tx, ty = -(o0[1] - i0[1]) / L * 0.012, (o0[0] - i0[0]) / L * 0.012
            m.face(kit.BRASS, [(i0[0] - tx, i0[1] - ty, 0.003), (o0[0] - tx, o0[1] - ty, 0.003), (o0[0] + tx, o0[1] + ty, 0.003),
                               (i0[0] + tx, i0[1] + ty, 0.003)])
        # a brass line along the inner edge of the dark band, stone dots in it every ~0.9 m (not at the doors)
        nk = len(keep)
        for k in range(nk):
            a0, a1 = keep[k], keep[(k + 1) % nk]
            if a1 <= a0:
                a1 += 2 * math.pi
            if any(adiff(h.ang(d), (a0 + a1) / 2) < math.atan2(0.9, h.wall(a0)) + (a1 - a0) / 2 for d in h.doors):
                continue
            p0, p1 = h.at(a0, h.wall(a0) - 0.36), h.at(a1, h.wall(a1) - 0.36)
            q0, q1 = h.at(a0, h.wall(a0) - 0.385), h.at(a1, h.wall(a1) - 0.385)
            m.face(kit.BRASS, [(q0[0], q0[1], 0.005), (q1[0], q1[1], 0.005), (p1[0], p1[1], 0.005), (p0[0], p0[1], 0.005)])
            c0, c1 = h.at(a0, h.wall(a0) - 0.21), h.at(a1, h.wall(a1) - 0.21)
            L = math.dist(c0, c1)
            nd = int(L / 0.9)
            for j in range(nd):
                t = (j + 0.5) / nd
                cx, cy = c0[0] + (c1[0] - c0[0]) * t, c0[1] + (c1[1] - c0[1]) * t
                ux, uy = (c1[0] - c0[0]) / L * 0.06, (c1[1] - c0[1]) / L * 0.06
                m.face("CT_Stone", [(cx - uy, cy + ux, 0.006), (cx - ux, cy - uy, 0.006), (cx + uy, cy - ux, 0.006), (cx + ux, cy + uy, 0.006)])

    def leap(self):
        """(round 5, decor only, after everything of the game's is decided): the compass star in the floor of the core's
        exit concourse, black and white squares before the buffet, a seat pad left on a row; the light given a mood
        (the ring's lamps lower, the pools over the buffet, the desk and the mural warm)."""
        h, B, m = self.h, self.B, self.B.detail
        made = []
        flats = []
        for it in getattr(B, "kit_items", []):
            if it["kind"] == "flat" or it["name"] in ("rug",):
                flats.append([tuple(q[:2]) for q in it["foot"]])
        def clear(pts, pad_doors=1.1, out=0.4):
            for q in pts:
                a = h.ang(q)
                r = math.dist(q, h.rc)
                if r < h.core_off(a, RAIL + 0.36) or r > h.wall_i(a) - out:
                    return False
                if any(self._in_poly(q, f) for f in flats):
                    return False
                if any(math.dist(q, h.at(h.ang(d), h.wall(h.ang(d)) - 0.55)) < pad_doors for d in h.doors):
                    return False
            return True
        # the compass star where the lift and the stair come up: the concourse's middle (else a little round the ring)
        ea = self.exit_a
        for da in (0.0, 0.12, -0.12, 0.24, -0.24):
            a = ea + da
            dep = h.wall_i(a) - h.core_off(a, RAIL + 0.36) - 0.4
            r = min(0.85, dep / 2 - 0.04)
            if r < 0.32:
                continue
            c = h.at(a, h.core_off(a, RAIL + 0.36) + dep / 2)
            ring = [(c[0] + math.cos(t) * r, c[1] + math.sin(t) * r) for t in [2 * math.pi * k / 12 for k in range(12)]]
            if not clear(ring + [c]):
                continue
            hk.compass_star(m, c[0], c[1], 0.007, r, rot=math.atan2(h.exit[1], h.exit[0]), short=LEAP[h.style]["short"])
            flats.append(ring)
            made.append("compass star r%.2f" % r)
            break
        # the black and white squares on the floor before the buffet (the counter's customer side)
        cnt = self.out["counter"]
        if cnt:
            ca = (cnt["at"][0] / 100.0, -cnt["at"][1] / 100.0)
            cu = (cnt["customer"][0] / 100.0, -cnt["customer"][1] / 100.0)
            fx, fy = cu[0] - ca[0], cu[1] - ca[1]
            n = math.hypot(fx, fy) or 1.0
            fx, fy = fx / n, fy / n
            tx, ty = -fy, fx
            wdt = 2.4 if cnt.get("lobby") else (self.buffet_at["w"] + 0.4 if getattr(self, "buffet_at", None) else 2.0)
            tries = [(d_, c_, w_, sh) for d_, c_, w_ in ((1.6, 0.8, 1.0), (1.2, 0.6, 1.0), (0.9, 0.45, 1.0), (0.9, 0.3, 1.0),
                                                       (0.9, 0.3, 0.75), (0.6, 0.3, 0.75)) for sh in (0.0, -0.3, 0.3, -0.6, 0.6)]
            for dep, cs, wk, sh in tries:
                nu = max(1, int(round(wdt * wk / cs)))
                nv = max(1, int(round(dep / cs)))
                u0 = -nu * cs / 2
                s0 = n - 0.45 if not cnt.get("lobby") else 0.45    # from the counter's front
                P = lambda u, v: (ca[0] + tx * (u + sh) + fx * v, ca[1] + ty * (u + sh) + fy * v)
                box = [P(u0, s0), P(-u0, s0), P(-u0, s0 + nv * cs), P(u0, s0 + nv * cs)]
                if not clear(box, pad_doors=1.0, out=0.08):
                    continue
                for i in range(nu):
                    for j in range(nv):
                        q = [P(u0 + i * cs, s0 + j * cs), P(u0 + (i + 1) * cs, s0 + j * cs),
                             P(u0 + (i + 1) * cs, s0 + (j + 1) * cs), P(u0 + i * cs, s0 + (j + 1) * cs)]
                        hk.atlas_quad(m, CHECKER, [(x, y, 0.006) for x, y in q])
                # a brass edge round the squares
                for (ax, ay), (bx, by) in zip(box, box[1:] + box[:1]):
                    L = math.dist((ax, ay), (bx, by)) or 1.0
                    ox, oy = (by - ay) / L * 0.03, -(bx - ax) / L * 0.03          # outward (the box is CCW)
                    m.face(kit.BRASS, [(ax, ay, 0.0065), (ax + ox, ay + oy, 0.0065), (bx + ox, by + oy, 0.0065), (bx, by, 0.0065)][::-1])
                flats.append(box)
                made.append("checker %dx%d" % (nu, nv))
                break
        # the light's mood: the ring's lamps lower and warmer (darker edges), the pools stay
        for l in self.out["lamps"]:
            if l["lumens"] == 800:                       # round the stairwell
                l["lumens"], l["colour"] = 480, "#FFD6A0"
            elif l["lumens"] == 1000:                    # over the waiting seats
                l["lumens"], l["colour"] = 780, "#FFD3A0"
            elif l["lumens"] == 700:                     # the attendant's desk
                l["lumens"], l["colour"] = 760, "#FFD8A8"
        log(h.style, "leap:", ", ".join(made))

    # -------------------------------------------------------------- lamps round the stairwell and spots by the railing
    def ring(self):
        h = self.h
        x0, x1, y0, y1 = h.hole
        for k, (cx, cy) in enumerate(((x0, y0), (x1, y0), (x1, y1), (x0, y1))):
            a = h.ang((cx, cy))
            r = (h.core(a) + h.wall(a)) / 2
            x, y = h.at(a, r)
            self.lamp(x, y, 800, "#FFE0B0", 5.0)
        # people stand at the railing looking down the stairwell, and at the windows
        for k in range(4):
            a = self.exit_a + math.pi / 2 * k + math.pi / 4
            r = h.core(a) + 0.35
            x, y = h.at(a, r)
            self.out["stands"].append({"at": to_ue((x, y, 0)), "yaw": ue_yaw(h.inward(a)), "kind": "rail"})
        if h.walls:
            for k in range(24):
                a = k * math.pi / 12
                if not h.solid(a, 0.0) and self.free(a, math.atan2(0.4, h.wall(a))) and self.depth(a) > 1.4:
                    x, y = self.wall_point(a, 0.45)
                    self.out["stands"].append({"at": to_ue((x, y, 0)), "yaw": ue_yaw((h.inward(a) + 180) % 360), "kind": "window"})
        if "diagram" in h.spots:
            p, yaw_ue = h.spots["diagram"]
            f = (math.cos(math.radians(yaw_ue)), -math.sin(math.radians(yaw_ue)))
            x, y = p[0] + f[0] * 1.1, p[1] + f[1] * 1.1
            self.out["stands"].append({"at": to_ue((x, y, 0)), "yaw": round((yaw_ue + 180) % 360 - 180, 1), "kind": "diagram"})

    # -------------------------------------------------------------- a station that lives (decor only: after every gameplay
    # place is decided, so halls.json's staff, seats and stands never move; nothing here is solid)
    def _life_setup(self):
        h = self.h
        bl = lambda q: (q[0] / 100.0, -q[1] / 100.0)
        ob = []                                         # ("disc", (x, y), r) | ("poly", [(x, y)...])
        for it in getattr(self.B, "kit_items", []):
            if it["kind"] == "ceiling" or it["name"] in ("rug",) or it["z0"] > 1.6:
                continue
            ob.append(("poly", [tuple(q[:2]) for q in it["foot"]]))
        for s in self.out["seats"]:
            p = bl(s["at"])
            ob.append(("disc", p, 0.3))
            yk = math.radians(90.0 - s["yaw"])        # UE yaw -> Blender facing
            ob.append(("disc", (p[0] + math.cos(yk) * 0.45, p[1] + math.sin(yk) * 0.45), 0.3))
        for s in self.out["stands"]:
            ob.append(("disc", bl(s["at"]), 0.42))
        for s in self.out["staff"]:
            ob.append(("disc", bl(s["at"]), 0.45))
        for s in self.out["planters"]:
            ob.append(("disc", bl(s["at"]), 0.42))
        for f in h.keep:
            ob.append(("disc", ue_xy(f["at"]), KEEP_R.get(f["item"], 0.8)))
        if "diagram" in h.spots:
            p, yu = h.spots["diagram"]
            fx, fy = math.cos(math.radians(yu)), -math.sin(math.radians(yu))
            for k in range(4):
                ob.append(("disc", (p[0] + fx * 0.35 * k, p[1] + fy * 0.35 * k), 1.45))
        for d in h.doors:
            a = h.ang(d)
            for k in range(4):
                ob.append(("disc", h.at(a, h.wall(a) - 0.4 - 0.4 * k), 0.95))
        c = self.out["counter"]
        if c:
            cu, ca = bl(c["customer"]), bl(c["at"])
            ob.append(("disc", cu, 0.9))
            ax, ay = cu[0] - ca[0], cu[1] - ca[1]
            n = math.hypot(ax, ay) or 1.0
            ax, ay = ax / n, ay / n
            for wx, wy in ((ax, ay), (-ay, ax), (ay, -ax), ((ax - ay) * 0.707, (ay + ax) * 0.707), ((ax + ay) * 0.707, (ay - ax) * 0.707)):
                for k in (1, 2, 3):
                    ob.append(("disc", (cu[0] + wx * 0.85 * k, cu[1] + wy * 0.85 * k), 0.32))
        if self.h.style == "wing" and getattr(self, "desk", None):
            # Aton is the front door: the code's lost and found rack goes beside the attendant (LyudStationHall.cpp)
            st = bl(next(s["at"] for s in self.out["staff"] if s["role"] == "attendant"))
            f = self.desk["f"]
            rx, ry = -f[1], f[0]                        # UE Right in Blender: the facing turned clockwise
            rx, ry = f[1], -f[0]
            for u, v in ((1.2, 0), (-1.2, 0), (1.6, -0.2), (-1.6, -0.2), (1.2, 1.4)):
                ob.append(("disc", (st[0] + rx * u + f[0] * v, st[1] + ry * u + f[1] * v), 0.6))
        self.life_ob = ob
        self.life_wall = []                             # (angle, half-angle, z0, z1) of wall pieces
        for it in getattr(self.B, "kit_items", []):
            if it["kind"] != "wall" and it["z1"] < 1.3:
                continue
            if it["kind"] == "ceiling":
                continue
            xs = [q[0] for q in it["foot"]]
            ys = [q[1] for q in it["foot"]]
            cx, cy = sum(xs) / len(xs), sum(ys) / len(ys)
            if math.dist((cx, cy), h.rc) < h.wall(h.ang((cx, cy))) - 0.7:
                continue
            half = max(adiff(h.ang(q[:2]), h.ang((cx, cy))) for q in it["foot"]) + 0.02
            self.life_wall.append((h.ang((cx, cy)), half, it["z0"], it["z1"]))
        for b, hb, why in self.taken:
            if why in ("door", "diagram"):
                self.life_wall.append((b, hb, 0.0, 9.0))
        for b, hb, z0, z1 in getattr(self, "big_wall", []):
            self.life_wall.append((b, hb, z0, z1))

    @staticmethod
    def _in_poly(p, poly):
        inside = False
        n = len(poly)
        for i in range(n):
            (x0, y0), (x1, y1) = poly[i], poly[(i + 1) % n]
            if (y0 > p[1]) != (y1 > p[1]) and p[0] < x0 + (p[1] - y0) * (x1 - x0) / (y1 - y0):
                inside = not inside
        return inside

    def _free_pt(self, p, pad=0.0):
        for kind, a, b in ((o[0], o[1], o[2] if len(o) > 2 else None) for o in self.life_ob):
            if kind == "disc":
                if math.dist(p, a) < b + pad:
                    return False
            elif self._in_poly(p, a):
                return False
        return True

    def wall_frame(self, a):
        """The wall at angle a: (the point on its face, the inward normal, the kit yaw facing the room)."""
        h = self.h
        d = math.radians(4)
        p0, p1 = h.at(a - d, h.wall(a - d)), h.at(a + d, h.wall(a + d))
        tx, ty = p1[0] - p0[0], p1[1] - p0[1]
        n = math.hypot(tx, ty) or 1.0
        nx, ny = -ty / n, tx / n                         # CCW chord: its left is the room
        pc = h.at(a, h.wall(a))
        if (h.rc[0] - pc[0]) * nx + (h.rc[1] - pc[1]) * ny < 0:
            nx, ny = -nx, -ny
        return pc, (nx, ny), facing_yaw(nx, ny)

    def floor_place(self, a0, w, d, span=40, off=0.03, walk=0.9, pad=0.05):
        """A free spot for a w x d piece against the wall near angle a0 (searched +-span degrees): (x, y, yaw, a) of its
        middle, or None. The ring keeps `walk` m clear to the railing; nothing of the hall's is in its way."""
        h = self.h
        for k in range(0, 2 * span + 1):
            a = a0 + math.radians(((k + 1) // 2) * (1 if k % 2 else -1))
            if any(adiff(a, b) < hb + math.atan2(w / 2, h.wall(a)) for b, hb, why in self.taken if why == "door"):
                continue
            # the core's exit is a concourse: along its wall only where 1.9 m stay clear to the railing
            wk = max(walk, 1.9) if any(adiff(a, b) < hb + math.atan2(w / 2, h.wall(a)) for b, hb, why in self.taken
                                       if why == "exit") else walk
            pc, (nx, ny), yaw = self.wall_frame(a)
            tx, ty = -ny, nx
            cx, cy = pc[0] + nx * (off + d / 2), pc[1] + ny * (off + d / 2)
            ok = True
            for i in range(5):
                for j in range(3):
                    u = -w / 2 + w * i / 4
                    v = -d / 2 + d * j / 2
                    q = (cx + tx * u + nx * v, cy + ty * u + ny * v)
                    aq = h.ang(q)
                    rq = math.dist(q, h.rc)
                    if rq > h.wall(aq) - 0.01 or rq < h.core(aq) + wk or not self._free_pt(q, pad):
                        ok = False
                        break
                if not ok:
                    break
            if ok:
                return cx, cy, yaw, a
        return None

    def wall_place(self, a0, w, z0, z1, span=40, need_solid=True):
        h = self.h
        for k in range(0, 2 * span + 1):
            a = a0 + math.radians(((k + 1) // 2) * (1 if k % 2 else -1))
            R = h.wall(a)
            half = math.atan2(w / 2 + 0.05, R)
            if need_solid and h.walls and not h.solid(a, half):
                continue
            if any(adiff(a, b) < half + hb and z0 < bz1 and z1 > bz0 for b, hb, bz0, bz1 in self.life_wall):
                continue
            return a
        return None

    def take(self, x, y, w, d, yaw):
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        pts = [(x + u * c - v * s, y + u * s + v * c) for u, v in ((-w / 2, -d / 2), (w / 2, -d / 2), (w / 2, d / 2), (-w / 2, d / 2))]
        self.life_ob.append(("poly", pts))

    def take_wall(self, a, w, z0, z1):
        self.life_wall.append((a, math.atan2(w / 2, self.h.wall(a)), z0, z1))

    def life(self):
        h, B = self.h, self.B
        self._life_setup()
        rnd = random.Random(sum(map(ord, h.style)) * 13)
        made = []
        ea = self.exit_a
        front = h.style == "wing"
        bl = lambda q: (q[0] / 100.0, -q[1] / 100.0)
        # ---- the attendant's desk: her things on the work top (the punch's corner, her right, stays clear), the ticket
        # office's sign over it (not at Aton: the departures board hangs there), the timetables either side
        dk = getattr(self, "desk", None)
        if dk:
            F, yaw = dk["F"], dk["yaw"]
            def at(u, v):
                q = F((u, v, 0.0))
                return q[0], q[1]
            hk.thermos(B, *at(0.55, 0.18), 0.75, yaw + 30, mat=rnd.choice(("CT_PlasterRed", "CT_PlasterGreen", "CT_PlasterBlue")))
            hk.glass_tea(B, *at(0.18, 0.06), 0.75, yaw)
            hk.papers(B, *at(-0.08, 0.14), 0.75, yaw + 6, n=3, seed=3)
            hk.pot_plant(B, *at(0.52, -0.2), 1.1, yaw, kind="flower", seed=rnd.randrange(99))
            made.append("desk things")
            a_d = h.ang((dk["x"], dk["y"]))
            if not front and h.H > 2.9:
                sx, sy = at(0.0, 0.05)
                kit.sign_plate(B, sx, sy, 0.0, yaw, name="sign_till", w=0.7, zc=min(2.5, h.H - 0.5), hang=True)
                made.append("till sign")
            # her coat on a hook on the wall behind her
            a = self.wall_place(a_d, 0.5, 0.8, 1.9, span=8)
            if a is not None:
                pc, n_, yw = self.wall_frame(a)
                hk.coat_hook(B, pc[0] + n_[0] * 0.01, pc[1] + n_[1] * 0.01, 0.0, yw, coat=rnd.choice(("CT_PlasterBlue", "CT_Leather", "CT_PlasterGreen")))
                self.take_wall(a, 0.5, 0.8, 1.9)
                made.append("coat")
            # the lost property beside her (Aton has the game's own rack there)
            if not front:
                for sgn in (-1, 1):
                    r = self.floor_place(a_d + sgn * math.atan2(1.5, h.wall(a_d)), 0.95, 0.36, span=25, walk=0.85)
                    if r and self.wall_place(r[3], 0.95, 0.0, 1.55, span=0, need_solid=False) is not None:
                        x, y, yw, a = r
                        pc, n_, _ = self.wall_frame(a)
                        hk.lost_found(B, pc[0] + n_[0] * 0.01, pc[1] + n_[1] * 0.01, 0.0, yw, seed=rnd.randrange(99))
                        self.take(x, y, 0.95, 0.36, yw)
                        self.take_wall(a, 0.95, 0.0, 1.55)
                        a2 = self.wall_place(a, 0.8, 1.75, 2.3, span=4)
                        if a2 is not None:
                            pc, n_, yw2 = self.wall_frame(a2)
                            hk.timetable_board(B, pc[0] + n_[0] * 0.01, pc[1] + n_[1] * 0.01, 0.0, yw2, cell="notice_1", head="CT_PlasterYellow", w=0.66, h=0.52, zc=2.0)
                            self.take_wall(a2, 0.8, 1.75, 2.3)
                        made.append("lost and found")
                        break
                else:
                    # no floor for it: a cubby hung on the wall beside her, over hip height
                    for sgn in (-1, 1):
                        a = self.wall_place(a_d + sgn * math.atan2(1.4, h.wall(a_d)), 0.95, 0.8, 1.95, span=14)
                        pc_ = self.wall_frame(a)[0:2] if a is not None else None
                        if a is not None and self.depth(a) > 0.32 + 0.9 and all(
                                self._free_pt((pc_[0][0] + pc_[1][0] * 0.18 - pc_[1][1] * t, pc_[0][1] + pc_[1][1] * 0.18 + pc_[1][0] * t))
                                for t in (-0.45, 0.0, 0.45)):
                            pc, n_, yw = self.wall_frame(a)
                            hk.lost_found(B, pc[0] + n_[0] * 0.01, pc[1] + n_[1] * 0.01, 0.8, yw, h=1.1, seed=rnd.randrange(99))
                            self.take_wall(a, 0.95, 0.8, 1.95)
                            made.append("lost and found (wall)")
                            break
        if dk:
            for k, (cell_, head) in enumerate((("chart_timetable_cable", "CT_PlasterBlue"), ("chart_timetable_bus", "CT_PlasterRed"))):
                sgn = 1 if k == 0 else -1
                zc = 1.95 if front else 1.65
                a = None
                for start in (1.4, 2.0, 2.6):
                    a0 = a_d + sgn * math.atan2(start, h.wall(a_d))
                    a = self.wall_place(a0, 0.85, zc - 0.35, zc + 0.35, span=6)
                    if a is not None:
                        break
                if a is None:
                    continue
                pc, n_, yw = self.wall_frame(a)
                hk.timetable_board(B, pc[0] + n_[0] * 0.01, pc[1] + n_[1] * 0.01, 0.0, yw, cell=cell_, head=head, zc=zc)
                self.take_wall(a, 0.85, zc - 0.35, zc + 0.35)
                made.append(cell_)
        # ---- the buffet: a cake under its glass cover and a glass of tea on the counter, a string of small glass globes
        # over it and a warm lamp over the shelves behind (the one new real light of the hall)
        bf = getattr(self, "buffet_at", None)
        if bf:
            on, top, yw = bf["on"], bf["top"], bf["yaw"]
            hk.cake_dome(B, *on(-0.17, 0.15), top, yw)
            if h.H > 2.9:
                ceil = h.H
                for u in (-0.22, 0.22):
                    hk.globe_pendant(B, *on(u, 0.12), ceil, drop=min(ceil - 2.15, 1.6) - (0.08 if u > 0 else 0.0))
                lx, ly = self.wall_point(bf["a"], 0.45)
                self.lamp(lx, ly, 550, "#FFB870", 3.5, kind="opal", drop=min(0.9, h.H - 2.35))
                made.append("buffet light")
            made.append("buffet things")
        # ---- a waiting family's luggage at the end of each waiting row (by the wall), the day's paper on the floor
        rows = []
        for s in self.out["seats"]:
            if s.get("table"):
                continue
            p = bl(s["at"])
            if rows and abs(rows[-1][-1][1] - s["yaw"]) < 0.5 and math.dist(rows[-1][-1][0], p) < 0.6:
                rows[-1].append((p, s["yaw"]))
            else:
                rows.append([(p, s["yaw"])])
        piles = 0
        for row in sorted(rows, key=lambda r: -len(r)):
            if piles >= 2:
                break
            ends = [row[0][0], row[-1][0]]
            for e in ends:
                a_e = h.ang(e)
                if math.dist(e, h.rc) < h.wall(a_e) - 1.0:
                    continue                            # a row by the railing: its ends are the walkway
                ae = a_e + (math.atan2(0.75, h.wall(a_e)) if e is ends[-1] else -math.atan2(0.75, h.wall(a_e)))
                r = self.floor_place(ae, 1.0, 0.45, span=50, walk=0.85, pad=0.0)
                if r:
                    x, y, yw, a = r
                    hk.luggage_pile(B, x, y, 0.0, yw, seed=rnd.randrange(999))
                    self.take(x, y, 1.0, 0.45, yw)
                    piles += 1
                    made.append("luggage")
                    break
        # ---- the porter's trolley, the flower seller and the umbrella bin near the way in (door or core's exit)
        ways = [h.ang(d) for d in h.doors] + [ea]
        for name, w, d, fn in (("trolley", 0.62, 0.56, lambda x, y, yw: hk.porter_trolley(B, x, y - 0.0, 0.0, yw)),
                               ("flowers", 1.05, 0.4, lambda x, y, yw: hk.flower_buckets(B, x + 0.0, y, 0.0, yw, n=2, seed=rnd.randrange(9))),
                               ("umbrellas", 0.32, 0.32, lambda x, y, yw: hk.umbrella_bin(B, x, y, 0.0, yw, seed=rnd.randrange(9)))):
            for wa in ways:
                done = False
                for sgn in (1, -1) if rnd.random() < 0.5 else (-1, 1):
                    r = self.floor_place(wa + sgn * math.radians(30), w, d, span=120, walk=0.95)
                    if r:
                        x, y, yw, a = r
                        if name == "trolley":
                            pc, n_, _ = self.wall_frame(a)
                            fn(pc[0] + n_[0] * 0.25, pc[1] + n_[1] * 0.25, yw)
                        else:
                            fn(x, y, yw)
                        self.take(x, y, w, d, yw)
                        made.append(name)
                        done = True
                        break
                if done:
                    break
        # ---- the shoe-shine stand on a free stretch of wall, its chair facing the hall
        for k in range(12):
            a0 = ea + math.pi + math.radians(30 * ((k + 1) // 2) * (1 if k % 2 else -1))
            r = self.floor_place(a0, 1.45, 0.92, span=14, walk=0.85, pad=0.0)
            if r:
                x, y, yw, a = r
                pc, n_, _ = self.wall_frame(a)
                hk.shoe_shine(B, pc[0] + n_[0] * 0.02, pc[1] + n_[1] * 0.02, 0.0, yw, mat=self.look["seat"])
                self.take(x, y, 1.45, 0.92, yw)
                made.append("shoe shine")
                break
        # ---- newspapers: a tied bundle by the magazine rack or the desk
        for it in getattr(B, "kit_items", []):
            if it["name"] in ("magazine_rack",):
                a = h.ang(it["pos"][:2])
                r = self.floor_place(a, 0.42, 0.3, span=12, walk=0.9, pad=0.0)
                if r:
                    x, y, yw, a = r
                    hk.newspaper_bundle(B, x, y, 0.0, yw, n=2, cell="news_1")
                    self.take(x, y, 0.42, 0.3, yw)
                    made.append("newspapers")
                break
        # ---- the station clock on its bracket over the way to the platforms
        a = self.wall_place(ea, 0.9, 2.1, 2.9, span=50)
        if a is not None and h.H > 2.95:
            pc, n_, yw = self.wall_frame(a)
            zc = min(2.45, h.H - 0.45) if h.H < 4.5 else 2.7
            hk.station_clock(B, pc[0] + n_[0] * 0.01, pc[1] + n_[1] * 0.01, 0.0, yw, zc=zc)
            self.take_wall(a, 0.9, zc - 0.3, zc + 0.4)
            made.append("station clock")
        # ---- a mat at every door
        for dd in h.doors:
            ad = h.ang(dd)
            pc, n_, _ = self.wall_frame(ad)
            hk.door_mat(B.detail, pc[0] + n_[0] * 0.55, pc[1] + n_[1] * 0.55, 0.0, math.atan2(n_[1], n_[0]) + math.pi / 2, w=1.5, d=0.9)
            made.append("door mat")
        self.out["notes"] = self.out["notes"]
        log(h.style, "life:", ", ".join(made))
        return made

    def run(self):
        sides = self.sides()
        log(self.h.style, "sides", [(round(math.degrees(a)), round(math.degrees(s)), round(d, 2)) for a, s, d in sides])
        order = sorted(sides, key=lambda t: (-(t[1] > math.radians(14)), -t[2]))
        done = set()
        if self.coffee_bar():
            done.add("buffet")
        for a, s, d in order:
            if "buffet" not in done and self.buffet(a):
                done.add("buffet")
                continue
            if "waiting" not in done and self.waiting(a):
                done.add("waiting")
                continue
            if "cafe" not in done and self.cafe(a):
                done.add("cafe")
                continue
        # what found no side of its own: anywhere free
        for name, fn in (("waiting", self.waiting), ("cafe", self.cafe)):
            if name not in done:
                for k in range(16):
                    a = self.exit_a + math.pi + (k // 2 + 1) * math.radians(22) * (1 if k % 2 else -1)
                    if fn(a):
                        done.add(name)
                        break
        self.attendant()
        # live plants in the corners of the ring (the core's diagonals), against the wall
        for k in range(4):
            a = self.exit_a + math.pi / 4 + k * math.pi / 2
            for da in (0.0, 0.12, -0.12):
                if self.free(a + da, math.atan2(0.35, self.h.wall(a + da))) and self.depth(a + da) > 0.5 + WALK:
                    self.planter(a + da, 0.28)
                    break
        self.walls()
        self.finish()
        self.ring()
        self.life()
        self.leap()
        self.out["zones"] = sorted(done)
        notes = kit.check(self.B) if hasattr(kit, "check") else []
        self.out["notes"] += [str(n) for n in notes][:20]
        log(self.h.style, "zones", sorted(done), "lamps", len(self.out["lamps"]), "seats", len(self.out["seats"]),
            "stands", len(self.out["stands"]), "detail tris", self.B.detail.tri_count(),
            "mats", len({f[0] for f in self.B.detail.faces}), "notes", self.out["notes"][:6])
        return self


# ------------------------------------------------------------------------------------------------ Blender side
def find_vest(style):
    d = os.environ.get("HALL_VEST", os.path.join(ROOT, "docs", "station_halls_baseline", "vest"))
    for name in (style.capitalize() + ".vglb", style.capitalize() + ".glb", "SM_TR_Vestibule_%s.glb" % style.capitalize()):
        p = os.path.join(d, name)
        if os.path.isfile(p):
            return p
    return None


def load_vest(style):
    """The vestibule model (and its glass) into the scene, in the station frame (Blender metres)."""
    p = find_vest(style)
    if not p or bpy is None:
        return []
    obs = []
    for path in (p, p.replace(style.capitalize() + ".", style.capitalize() + "_Glass.")):
        if not os.path.isfile(path) or (path == p and "_Glass" in path):
            continue
        tmp = path
        if path.endswith(".vglb"):
            tmp = os.path.join("/tmp", os.path.basename(path)[:-5] + ".glb")
            if not os.path.isfile(tmp):
                import shutil
                shutil.copy(path, tmp)
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=tmp)
        obs += [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
    return obs


def wall_samples(style, obs, H):
    """Rays from the room's middle at 1.2 m: the distance to the room's wall every 2.5 degrees and whether it is solid
    (TR_Interior) or glass. None without the model."""
    if not obs:
        return None
    from mathutils.bvhtree import BVHTree
    import bmesh
    V = json.load(open(VEST_JSON))[style]
    rc = ue_xy(V["room"]["centre"])
    bm = bmesh.new()
    mats = []
    for o in obs:
        me = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
        me.transform(o.matrix_world)
        base = len(mats)
        mats += [m.name if m else "" for m in o.data.materials] or [""]
        tmp = bmesh.new()
        tmp.from_mesh(me)
        for f in tmp.faces:
            f.material_index += base
        me2 = bpy.data.meshes.new("t")
        tmp.to_mesh(me2)
        bm.from_mesh(me2)
        tmp.free()
    bm.faces.ensure_lookup_table()
    fmat = [f.material_index for f in bm.faces]
    tree = BVHTree.FromBMesh(bm)
    out = []
    for k in range(144):
        a = 2 * math.pi * k / 144
        d = Vector((math.cos(a), math.sin(a), 0.0))
        hits = []
        for z in (0.5, 1.2, 2.0):
            loc, nor, idx, dist = tree.ray_cast(Vector((rc[0], rc[1], z)) + d * 2.4, d, 12.0)
            hits.append((loc, idx, dist))
        loc, idx, dist = hits[1]
        if loc is None:
            out.append((a, 6.0, False))
            continue
        mname = mats[fmat[idx]] if idx is not None and fmat[idx] < len(mats) else ""
        solid = all(h[0] is not None and "Glass" not in (mats[fmat[h[1]]] if fmat[h[1]] < len(mats) else "Glass") and
                    abs(h[2] - dist) < 0.25 for h in hits) and "Glass" not in mname
        out.append((a, dist + 2.4, solid))
    return out


WALLS_JSON = os.path.join(HERE, "hall_walls.json")


def cached_walls(style):
    """The wall samples kept in hall_walls.json (the last run with the vestibule models, or the reconstruction), so a
    checkout without the models (the cloud) dresses the same hall: same seats, staff and stands as the Mac."""
    try:
        rec = json.load(open(WALLS_JSON))[style]
    except (OSError, ValueError, KeyError):
        return None
    log(style, "walls from hall_walls.json:", rec.get("source", "?")[:60])
    return [(float(a), float(d), bool(s)) for a, d, s in rec["walls"]]


def save_walls(style, walls):
    try:
        data = json.load(open(WALLS_JSON))
    except (OSError, ValueError):
        data = {}
    data[style] = {"source": "the vestibule model (%s)" % os.path.basename(find_vest(style) or "?"),
                   "walls": [[round(a, 6), round(d, 6), bool(s)] for a, d, s in walls]}
    with open(WALLS_JSON, "w") as f:
        json.dump(data, f, separators=(",", ":"), sort_keys=True)


def preview_shell(h, D):
    """Without the vestibule model: a plain room from the wall samples for the previews (never exported): the wall with
    its windows left open, the floor, the ceiling, the stairwell's railing."""
    import bmesh
    bm = bmesh.new()
    ws = sorted(h.walls) if h.walls else [(2 * math.pi * k / 96, h.wall(2 * math.pi * k / 96), True) for k in range(96)]
    n = len(ws)
    H = h.H
    fl = []
    def quad(ps):
        bm.faces.new([bm.verts.new(p) for p in ps])
    for i in range(n):
        a0, r0, s0 = ws[i]
        a1, r1, s1 = ws[(i + 1) % n]
        if a1 < a0:
            a1 += 2 * math.pi
        p0, p1 = h.at(a0, r0 + 0.01), h.at(a1, r1 + 0.01)
        door = any(adiff(h.ang(d), (a0 + a1) / 2) < math.atan2(0.82, r0) for d in h.doors)
        bands = [(0.0, H)] if s0 and not door else ([(2.33, H)] if door else [(0.0, 0.62), (2.3, H)])
        for z0, z1 in bands:
            quad([(p1[0], p1[1], z0), (p0[0], p0[1], z0), (p0[0], p0[1], z1), (p1[0], p1[1], z1)])
        # the floor and the ceiling as fans from the middle (the stairwell's hole cut by a dark square below)
        c = h.rc
        quad([(c[0], c[1], H), (p0[0], p0[1], H), (p1[0], p1[1], H)][::-1])
        fl.append((p0[0], p0[1], -0.002))
    me = bpy.data.meshes.new("shell")
    bm.to_mesh(me)
    o = bpy.data.objects.new("shell", me)
    me.materials.append(BC.material("CT_Interior"))
    bpy.context.scene.collection.objects.link(o)
    bm = bmesh.new()
    quad(fl)
    me = bpy.data.meshes.new("floor")
    bm.to_mesh(me)
    o = bpy.data.objects.new("floor", me)
    me.materials.append(BC.material("CT_Floor"))
    bpy.context.scene.collection.objects.link(o)
    # the stairwell: a dark well and a steel railing round it
    x0, x1, y0, y1 = h.hole
    bm = bmesh.new()
    quad([(x0, y0, 0.001), (x1, y0, 0.001), (x1, y1, 0.001), (x0, y1, 0.001)])
    me = bpy.data.meshes.new("well")
    bm.to_mesh(me)
    o = bpy.data.objects.new("well", me)
    me.materials.append(BC.material("CT_ConcreteDark"))
    bpy.context.scene.collection.objects.link(o)
    bm = bmesh.new()
    for (ax, ay), (bx, by) in (((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))):
        for z0, z1 in ((0.98, 1.05), (0.45, 0.5)):
            quad([(ax, ay, z0), (bx, by, z0), (bx, by, z1), (ax, ay, z1)])
    me = bpy.data.meshes.new("rail")
    bm.to_mesh(me)
    o = bpy.data.objects.new("rail", me)
    me.materials.append(BC.material("CT_Steel"))
    bpy.context.scene.collection.objects.link(o)


def render(style, B, obs, D, samples):
    scn = bpy.context.scene
    scn.render.engine = "CYCLES"
    BC.cycles_device(scn)
    scn.cycles.samples = samples
    scn.cycles.use_denoising = True
    rx, ry = (int(v) for v in os.environ.get("HALL_RES", "1280x720").split("x"))
    scn.render.resolution_x, scn.render.resolution_y = rx, ry
    scn.render.image_settings.file_format = "JPEG"
    scn.render.image_settings.quality = 86
    scn.view_settings.view_transform = "AgX"
    scn.view_settings.exposure = float(os.environ.get("HALL_EXPOSURE", "0.4"))
    world = bpy.data.worlds.new("w")
    scn.world = world
    world.use_nodes = True
    night = os.environ.get("HALL_NIGHT") == "1"          # preview only: a dark sky, the hall's own lamps
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.05, 0.07, 0.16, 1) if night else (0.55, 0.68, 0.85, 1)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.08 if night else 0.6
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 0.0 if night else 2.5
    sun.rotation_euler = (math.radians(55), 0, math.radians(30))
    scn.collection.objects.link(sun)
    for i, l in enumerate(D.out["lamps"]):
        ld = bpy.data.lights.new("lamp%d" % i, "POINT")
        ld.energy = l["lumens"] / 15.0
        ld.shadow_soft_size = 0.15
        hx = l["colour"]
        ld.color = tuple(int(hx[k:k + 2], 16) / 255.0 for k in (1, 3, 5))
        lo = bpy.data.objects.new("lamp%d" % i, ld)
        lo.location = (l["at"][0] / 100.0, -l["at"][1] / 100.0, l["at"][2] / 100.0)
        scn.collection.objects.link(lo)
    h = D.h
    if not obs:
        preview_shell(h, D)
    # stand-ins for what the game places itself (preview only, never exported): the kept lobby things, the diagram, the
    # live plants in the planters
    PB = citykit.Building("preview")
    SIZES = {"Vending": (0.8, 1.0, 1.9, "CT_SteelRed"), "CoffeeBar": (0.7, 2.3, 1.1, "CT_Wood"),
             "Stove": (1.0, 1.2, 2.2, "CT_Brick"), "AmberCase": (0.6, 1.4, 1.6, "CT_Brass"), "Aquarium": (0.5, 1.6, 1.3, "CT_Tile")}
    def pbox(cx, cy, sx, sy, sz, yaw_ue, mat, z0=0.0):
        q = kit._P(PB, cx, cy, z0, -yaw_ue, "proxy")
        q.bev(mat, -sx / 2, sx / 2, -sy / 2, sy / 2, 0.0, sz, b=0.03)
        q.done()
    for f in h.keep:
        p = ue_xy(f["at"])
        sx, sy, sz, mat = SIZES.get(f["item"], (0.6, 0.6, 1.5, "CT_PlasterGrey"))
        pbox(p[0], p[1], sx, sy, sz, f["yaw"], mat)
    if "diagram" in h.spots:
        p, yu = h.spots["diagram"]
        pbox(p[0], p[1], 0.12, 2.6, 1.7, yu, "CT_PlasterBlue", z0=0.55)
        pbox(p[0], p[1], 0.16, 0.1, 0.6, yu, "CT_Steel")
    for k, pl in enumerate(D.out["planters"]):
        kit.plant(PB, pl["at"][0] / 100.0, -pl["at"][1] / 100.0, 0.0, 0.0, kind=("palm", "ficus", "monstera")[k % 3],
                  pot="CT_ConcreteWhite", h=1.4, seed=k)
    po = BC.to_object("proxies", PB.detail)
    if po.name not in scn.collection.objects:
        scn.collection.objects.link(po)
    shots = []
    ea = D.exit_a
    cams = os.environ.get("HALL_CAMS")                   # "x,y,z,yaw,pitch;..." (kit yaw: 0 looks toward -y, 90 toward +x)
    if os.environ.get("HALL_AUTOCAMS") == "1":          # the player's views: off the lift, in at the door, at the counter, the mural
        cl = []
        def add(p, q, pitch=-4.0):
            cl.append("%.3f,%.3f,1.6,%.2f,%.1f" % (p[0], p[1], facing_yaw(q[0] - p[0], q[1] - p[1]), pitch))
        a = ea
        p0 = h.at(a, h.core(a) + 0.35)
        add(p0, h.at(a + 0.9, (h.core(a + 0.9) + h.wall(a + 0.9)) / 2))
        add(p0, h.at(a - 0.9, (h.core(a - 0.9) + h.wall(a - 0.9)) / 2))
        for d in h.doors[:1]:
            ad = h.ang(d)
            p1 = h.at(ad, h.wall(ad) - 0.7)
            add(p1, h.at(ad + 1.0, h.core(ad + 1.0) + 0.3))
        c = D.out["counter"]
        if c and c.get("lobby"):
            sts = [st_ for st_ in D.out["seats"] if not st_.get("table")]
            if sts:
                sp = (sts[0]["at"][0] / 100.0, -sts[0]["at"][1] / 100.0)
                asp = h.ang(sp)
                add(h.at(asp - 0.7, h.core(asp - 0.7) + 0.3), h.at(asp + 0.1, h.wall(asp + 0.1)), -6.0)
        elif c:
            cu = (c["customer"][0] / 100.0, -c["customer"][1] / 100.0)
            ca = (c["at"][0] / 100.0, -c["at"][1] / 100.0)
            ux, uy = cu[0] - ca[0], cu[1] - ca[1]
            back = (cu[0] + ux * 0.6 - uy * 1.1, cu[1] + uy * 0.6 + ux * 1.1)
            add(back, ca, -8.0)
        mu = getattr(D, "mural_at", None)
        if mu:
            am = mu[0]
            pm = h.at(am + 0.55, h.core(am + 0.55) + 0.3)
            add(pm, h.at(am, h.wall(am)), 2.0)
        cams = ";".join(cl)
        log(style, "cams", cams)
    if cams:
        tag = os.environ.get("HALL_TAG", "")
        for k, c in enumerate(cams.split(";")):
            x, y, z, yw, pt = (float(v) for v in c.split(","))
            cam = bpy.data.objects.new("vc%d" % k, bpy.data.cameras.new("vc%d" % k))
            cam.data.lens = float(os.environ.get("HALL_LENS", "16"))
            cam.location = Vector((x, y, z))
            cam.rotation_euler = (math.radians(90 + pt), 0.0, math.radians(180 + yw))
            scn.collection.objects.link(cam)
            scn.camera = cam
            os.makedirs(RENDERS, exist_ok=True)
            scn.render.filepath = os.path.join(RENDERS, "%s%s_c%d.jpg" % (style, tag, k))
            bpy.ops.render.render(write_still=True)
            shots.append(scn.render.filepath)
        if os.environ.get("HALL_PLAN") != "1":
            return shots
        views = []
    else:
        views = None
    # eye-height views along the ring (it is 1.2..2.8 m wide: across the stairwell one sees little): from the four
    # corners of the core, each way round, turned a little toward the wall
    if views is None:
        views = []
        for k in range(4):
            a_from = ea + math.pi / 4 + k * math.pi / 2
            for sgn in (1, -1):
                views.append((a_from, sgn))
    for k, (a_from, sgn) in enumerate(views):
        r0 = h.core(a_from) + 0.35
        p0 = h.at(a_from, r0)
        tx, ty = -math.sin(a_from) * sgn, math.cos(a_from) * sgn
        ox, oy = math.cos(a_from), math.sin(a_from)
        tgt = (p0[0] + tx * 5.0 + ox * 0.6, p0[1] + ty * 5.0 + oy * 0.6)
        cam = bpy.data.objects.new("cam%d" % k, bpy.data.cameras.new("cam%d" % k))
        cam.data.lens = 14
        cam.location = Vector((p0[0], p0[1], 1.6))
        look = (Vector((tgt[0], tgt[1], 1.2)) - cam.location).normalized()
        cam.rotation_euler = look.to_track_quat("-Z", "Y").to_euler()
        scn.collection.objects.link(cam)
        scn.camera = cam
        os.makedirs(RENDERS, exist_ok=True)
        scn.render.filepath = os.path.join(RENDERS, "%s_%d.jpg" % (style, k))
        bpy.ops.render.render(write_still=True)
        shots.append(scn.render.filepath)
    # from above, the roof off (a plan view of the ring)
    cam = bpy.data.objects.new("top", bpy.data.cameras.new("top"))
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = 2 * max(h.wall(a) for a in [i * math.pi / 8 for i in range(16)]) + 1.0
    cam.data.clip_end = 100
    cam.location = Vector((h.rc[0], h.rc[1], min(h.H - 0.15, 3.0)))
    cam.rotation_euler = (0, 0, 0)
    scn.collection.objects.link(cam)
    scn.camera = cam
    scn.render.resolution_x = scn.render.resolution_y = min(900, ry + 150)
    scn.render.filepath = os.path.join(RENDERS, "%s_plan.jpg" % style)
    bpy.ops.render.render(write_still=True)
    shots.append(scn.render.filepath)
    return shots


def models(style_index):
    """Bodies for the hall's people: townsfolk who are away from the town (townsfolk.json occupation "away": they are never
    shown in the town, so nobody meets them twice); each with its fallback pool model. Staff: two adults; passengers: 14."""
    p = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "PeopleData", "townsfolk.json")
    try:
        people = json.load(open(p))["people"]
    except (OSError, ValueError, KeyError):
        return {}
    away = [q for q in people if q.get("occupation") == "away" and q.get("body")]
    away.sort(key=lambda q: q["key"])
    adults = [q for q in away if 22 <= q.get("age", 30) <= 62]
    rest = [q for q in away if q not in adults[:len(STYLES) * 2]]
    def rec(q):
        return {"body": q["body"], "mesh": q.get("mesh", "Crowd_11"), "female": q.get("female", 0)}
    k = style_index
    staff = adults[2 * k: 2 * k + 2]
    pas = rest[14 * k: 14 * k + 14]
    return {"barista": [rec(q) for q in staff[:1]], "attendant": [rec(q) for q in staff[1:2]],
            "passengers": [rec(q) for q in pas]}


def main():
    names = [a for a in ARGS if not a.startswith("--") and not (ARGS.index(a) > 0 and ARGS[ARGS.index(a) - 1] == "--samples")]
    styles = names[0].split(",") if names else STYLES
    samples = int(ARGS[ARGS.index("--samples") + 1]) if "--samples" in ARGS else 24
    do_render = "--no-render" not in ARGS and bpy is not None
    VJ = json.load(open(VEST_JSON))
    data = json.load(open(OUT_JSON)) if os.path.isfile(OUT_JSON) else {}
    for style in styles:
        V = VJ[style]
        obs = []
        walls = None
        if bpy is not None:
            BC.clear_scene()
            BC._MATS.clear()
            obs = load_vest(style)
            walls = wall_samples(style, obs, V["room"]["height"] / 100.0)
            if walls:
                log(style, "walls from the model:", sum(1 for w in walls if w[2]), "solid of", len(walls))
                save_walls(style, walls)
        if not walls:
            walls = cached_walls(style)
        D = Dresser(style, V, walls).run()
        B = D.B
        rec = dict(D.out)
        rec["mesh"] = "/Game/City/Buildings/tr_hall__%s/SM_tr_hall__%s" % (style, style)
        rec["detail"] = rec["mesh"] + "_Detail"
        rec["walls_from_model"] = bool(walls)
        rec["models"] = models(STYLES.index(style))
        data[style] = rec
        if bpy is not None:
            os.makedirs(EXPORT, exist_ok=True)
            report = BC.lint(B)
            with open(os.path.join(EXPORT, "tr_hall__%s.json" % style), "w") as f:
                json.dump({"type": "tr_hall__" + style, "lint": report, "tris": B.detail.tri_count()}, f, indent=1)
            mine = [BC.to_object("SM_tr_hall__" + style, B.m)]
            if B.detail.faces:
                mine.append(BC.to_object("SM_tr_hall__%s_Detail" % style, B.detail))
            BC.export("tr_hall__" + style, mine)
            log(style, "export", report)
            if do_render:
                for s in render(style, B, obs, D, samples):
                    log(style, "shot", os.path.relpath(s, ROOT))
    data["_doc"] = ("Made by blender/transport/halls.py (docs/transport.md 'Halls v3'). Station frame of vestibules.json, UE cm "
                    "and yaw. lamps: real lights (lumens); planters: live plants; staff: barista / attendant spots; seats and "
                    "stands: where waiting passengers sit or stand; counter: the buffet the barista sells over.")
    with open(OUT_JSON, "w") as f:
        json.dump(data, f, indent=1, sort_keys=True, ensure_ascii=False)
    log("wrote", os.path.relpath(OUT_JSON, ROOT))


main()
