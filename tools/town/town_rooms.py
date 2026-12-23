#!/usr/bin/env python3
"""The public buildings' rooms lived in (docs/town_rooms.md): the library, the café «Тарелка», the department store, both
clubs, the sports block, the clinic, the hall «Своды», the sanatorium, and after them the school, the bridge house's
lobby and the two commune canteens were shells for the town's life: whoever went in
vanished at the door, and the hero found furnished rooms with nobody in them. This add-on makes each a walked interior
(like the restaurant and the promenade's units): the staff stand at their work spots behind the counters, the visitors
sit on the real seats and stand at the shelves and counters, and everybody walks in by the street door along the room's
own ways (up the stairs too).

Like tools/town/town_night.py it works on the generator's output and is idempotent (tools/town/town_life.py runs it
before counters.py; after a building's export changed, run --ways and then it again):

    python3 tools/town/town_rooms.py            rewrite the rooms' places in Content/PeopleData/town_places.json
                                                (and the chores' rows of Content/PeopleData/manners.json)
    python3 tools/town/town_rooms.py --check    exit 1 when the file is not as this script makes it, or the ways are stale
    python3 tools/town/town_rooms.py --ways     work the ways out again from the buildings' collision shells
                                                (--ways P-SCHOOL,P-STORE: only those rooms, the others kept)
                                                (needs numpy and blender/export/city/<type>.glb:
                                                 python3 blender/city/build_city.py -- <types,comma> --no-render)
    python3 tools/town/town_rooms.py --summary  a table of the rooms

The ways (tools/town/rooms_ways.json, building frame, committed) are a tree from the street door to every spot: the
shortest walk on the 0.2 m grid tools/city/reach_audit.py builds from the shell (floors, stairs, door holes; furniture
with a collision core is walked round), kept off the walls, straightened where the straight line is walkable. Two slots'
ways share their first points exactly, so a walk from one slot to another (FWorld::Route) goes back only to where they
part. A spot no way reaches (a lift-only floor, a counter closed all round) is left out and listed by --summary.

Slots:
  staff, tag <role>     a work spot of the role (ROOMS[...]["staff"]); "t:<thing>" stands for the staff's side of a counter
                        thing. A role with nowhere to stand in sight gets a back slot.
  the visitors'         by the place's kind (VISITORS): the real seats (with their height, holding the hero's thing of the
                        same seat: "thing") and the standing spots
  "via": n              the slot's way in: the place's own way ("path": just inside the door), then down the place's tree of
                        ways ("ways": [x, y, z, parent]; -1: from the place's way) to point n, then the slot
  "back": 1             a slot out of sight (the back room, the hall beyond a door): whoever is at it is not drawn
                        (FWorld::InsideShell), as in a shell. The staff without a spot and the crowd a hall holds.
  "chore": "<what>"     (kind chore, tag <role>) where the staff go for a few minutes of their shift (PeopleShift.cpp,
                        docs/town_rooms.md "Chores")
Spots another walked place of the same building already uses (the cinema's seats, the book club's armchairs, the
sanatorium's tables) are left to it.
"""
import heapq
import json
import math
import os
import re
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import counters as CO  # noqa: E402
import town_activities as TA  # noqa: E402

OD = TA.OD
ROOT = TA.ROOT
WAYS = os.path.join(ROOT, "tools", "town", "rooms_ways.json")
EXPORTS = os.path.join(ROOT, "blender", "export", "city")

# how the visitors' spots become slots, by the place's kind: (slot kind, spot kinds, seated)
VISITORS = {
    "library": [("read_seat", ("seat",), True), ("visit", ("stand", "counter"), False)],
    "cafe": [("seat", ("seat",), True), ("visit", ("counter", "stand"), False)],
    "shop": [("visit", ("counter", "stand"), False)],
    "culture_club": [("visit", ("seat", "bench"), True)],
    "hall": [("visit", ("seat", "bench"), True)],
    "culture": [("visit", ("stand", "view"), False)],
    "clinic": [("visit", ("seat", "bench"), True)],
    "hotel": [("visit", ("stand", "counter"), False)],
    "school": [("visit", ("bench",), True)],
    "office": [("visit", ("counter", "stand"), False)],
    # (a canteen's own kind has no visitors' activity yet: the cook alone)
}

# the rooms. staff: role -> spots (regexes on spot ids; "t:<thing id>" the staff's side of that counter thing); a role
# not named, or with no spot reached, gets a back slot. skip: visitors' spots left out (regex). back: where whoever is
# out of sight goes ("s:<spot>", "e:<entrance>", "t:<thing>"; none: just inside the door). crowd: the back slot for the
# visitors a hall beyond holds (slot kind, capacity). seats: the share of the seats the townsfolk use (0.6). chores: (what, roles, spots regex or "t:<thing regex>")
# counts: how many of a role the place holds where the city plan does not say (the school's pupils, who are no role of its
# staff; a canteen's two cooks). seated: the roles that sit on the seats and benches among their posts (the pupils at
# their desks: the seats' share of them). things: {thing id: floor z}: the floor by a thing as a point "x:<thing id>" (a
# blackboard to wipe). door: the street entrance the room is come into by ("main"). shared_posts: a post two roles name
# is a slot of each (shifts that never meet). post_capacity: how many a post holds (a canteen's two cooks have the one
# counter: the late shift's comes as the early one's goes, and is not sent to the back for the whole shift).
ROOMS = OD([
    ("P-LIBRARY", {
        "staff": {"librarian": [r"librarian(_2)?$"]},
        "back": "s:office_desk",
        "skip": r"office_tea$|stair_foot$",
        "chores": [("shelve", ["librarian"], r"stack_\d+_[a-d]$|returned_shelf$|stack_ladder_stand$|new_books_stand$"), ("cards", ["librarian"], r"catalogue"),
                   ("tidy", ["librarian"], r"returns_box$|kids_corner$"), ("notice", ["librarian"], r"notice_board_day$"),
                   ("tea", ["librarian"], r"office_tea$")],
    }),
    ("P-CAFE", {
        "staff": {"barista": [r"barista_\d$"], "cook": [r"cook$"]},
        "skip": r"chess_seat_|telescope_view$",
        "seats": 0.7,
        "chores": [("wipe", ["barista"], r"table_\d+$"), ("ice", ["barista"], r"work_ice$"), ("hatch", ["barista", "cook"], r"hatch$"),
                   ("window", ["barista", "cook"], r"view_\d$")],
    }),
    ("P-STORE", {
        "staff": {"seller": [r"g_seller_\d$", r"f1_seller_\d$", r"g_shoes_seller$"], "cashier": [r"cashier_work_\d$", r"f1_cashier_work$"]},
        "skip": r"g_delivery_queue_|g_window_watch$",
        "chores": [("dress_window", ["seller"], r"g_window_dresser$"), ("stock", ["seller"], r"g_stand_\d$|f1_stand_\d$|g_toy_look$|f1_bike_look$|f1_tent_look$"),
                   ("cloak", ["cashier"], r"g_cloak_work$"), ("lost", ["cashier"], r"f1_lost_work$"), ("cafe", ["seller"], r"f1_cafe_work$|f1_cakes_work$")],
    }),
    ("P-CLUB2", {
        "staff": {"clerk": [r"ticket_work$"]},
        "back": "e:hall_e",
        "skip": r"seat\d+$|piano_stool$",
        "seats": 1.0,
        "crowd": ("visit", 60),
        "chores": [("cloak", ["clerk"], r"coat_work$"), ("buffet", ["clerk"], r"buffet_work$"), ("wipe", ["clerk"], r"buffet_table_\d$"),
                   ("posters", ["clerk", "projectionist"], r"chess_ladder_stand$|rehearsal_listen$|foyer_honours_stand$|photo_screen_stand$"), ("dance", ["dance_teacher"], r"dance_stand_\d$")],
    }),
    ("P-CLUB3", {
        "staff": {"clerk": [r"cloak_staff$", r"buffet_staff$"]},
        "back": "s:stage_wing",
        "skip": r"photo_seat_|bench_seat_",
        "crowd": ("visit", 40),
        "chores": [("shelve", ["clerk"], r"librarian$|cart_stand$|swap_stand$"), ("wipe", ["clerk"], r"buffet_t\d$"),
                   ("games", ["clerk", "projectionist"], r"games_stand_\d$"), ("stage", ["projectionist", "dance_teacher"], r"stage_wing$")],
    }),
    ("P-T3SPORT", {
        "staff": {"cashier": ["t:reception$", "t:cafe_counter$"], "coach": [r"coach_table$", r"ref_chair$"]},
        "back": "s:sauna_bench",
        "skip": r"coach_table$|ref_chair$",
        "crowd": ("visit", 24),
        "chores": [("court", ["coach"], r"court_free$|pingpong_[ab]$"), ("results", ["coach", "cashier"], r"results_view$|schedule_view$"),
                   ("wipe", ["cashier"], r"cafe_table_\d$")],
    }),
    ("P-CLINIC", {
        "staff": {"nurse": [r"nurse_desk$", r"pharmacist$", r"vaccine_nurse$"], "doctor": [r"doctor_\d$"]},
        "skip": r"porter_chair$|patient_\d$|eye_seat$|inhaler_stool$|vaccine_stool$",
        "seats": 1.0,
        "seated_staff": 0.45,
        "chores": [("cards", ["nurse"], r"card_file$"), ("rota", ["nurse", "doctor"], r"rota_read$"), ("water", ["nurse"], r"aquarium_watch$"),
                   ("call", ["nurse"], r"door_wait_\d$"), ("chart", ["doctor"], r"eye_pointer$|growth_chart$")],
    }),
    ("P-HALL", {
        "staff": {"caretaker": [r"cloak_clerk$", r"bar_barman\d?$"], "choir_leader": [r"choir_leader$"]},
        "back": "s:backstage_stand",
        "skip": r"quartet_|sound_seat$|checkers_",
        "crowd": ("visit", 30),
        "chores": [("wipe", ["caretaker"], r"c_table_\d$"), ("stage", ["caretaker", "choir_leader"], r"stage_edge$|stage_wing_[we]$|sound_operator$"),
                   ("tea", ["caretaker"], r"staff_break$"), ("watch", ["caretaker"], r"watch_lobby$|watch_stage$")],
    }),
    ("P-SANATORIUM", {
        "staff": {"receptionist": ["t:reception$"], "doctor": [r"doctor$"], "cleaner": [r"trolley$"]},
        "back": "s:hydro_robes",
        "skip": r"dance_floor$|exercise_|hydro_charcot$|oxygen_bar$|trolley$",
        "chores": [("keys", ["receptionist"], "t:cloakroom$"), ("brochure", ["receptionist"], r"brochure$"),
                   ("mop", ["cleaner"], r"dance_floor$|exercise_\d$|oxygen_bar$"), ("rounds", ["doctor"], r"pump_attendant$|inhale_nurse$")],
    }),
    ("P-SCHOOL", {
        "staff": {"teacher": [r"teacher$", r"bio_teacher$", r"music_teacher$", r"gym_whistle$", r"canteen_duty$"], "director": [r"staff_table$"],
                  "janitor": [r"hall_watch_spot$"],
                  "pupil": [r"seat_\d_\d$", r"canteen_bench_\d$", r"court_bench_\d$", r"class_chess_[ab]$"]},
        "counts": {"pupil": 600},
        "seated": ["pupil"],
        "seats": 0.8,
        "skip": r"hall_duty$",
        "things": {"teacher": 0.0, "bio_blackboard": 0.0, "music_blackboard": 0.0},
        "chores": [("board", ["teacher"], r"x:(teacher|bio_blackboard|music_blackboard)$"), ("water", ["teacher"], r"bio_plants_stand$|yard_garden_stand$|class_plants_stand$"),
                   ("rota", ["teacher", "director"], r"staff_rota_stand$|staff_journal_stand$"),
                   ("rota", ["teacher"], r"class_desk_marking$"),
                   ("watch", ["teacher", "director"], r"yard_hop_stand$|canteen_return_stand$|gym_vault_run$"),
                   ("rounds", ["director"], r"hall_lost_stand$|canteen_drawings_stand$|gym_records_stand$|hall_honours_[ew]_stand$"),
                   ("cloak", ["janitor"], r"hall_cloak_work$"), ("mop", ["janitor"], r"canteen_tea_stand$|gym_lockers_stand$|canteen_queue_1$"),
                   ("tidy", ["janitor"], r"canteen_dishes_stand$|gym_balls_stand$|yard_bikes_stand$"),
                   ("look", ["pupil"], r"bio_hamster_stand$|bio_scope_stand$|class_pendulum_stand$|yard_weather_stand$|yard_feeder_stand$|music_glock_stand$"
                                       r"|gym_pingpong_[ab]$|class_aquarium_stand$|hall_bust_stand$|hall_photos_stand$"),
                   ("tea", ["pupil"], r"canteen_kompot_stand$")],
    }),
    ("P-BRIDGEHOUSE", {
        "staff": {"clerk": [r"lobby_clerk_post$", r"x:lobby_radio$"], "guard": [r"lobby_clerk_post$"]},
        "shared_posts": True,
        "skip": r"gallery_|hargreaves_|view$|lobby_chess_",
        "things": {"lobby_radio": 0.0, "lobby_swap_shelf": 0.0, "lobby_board_lost": 0.0, "lobby_board_map": 0.0, "lobby_switch": 0.0},
        "chores": [("notice", ["clerk", "guard"], r"x:lobby_board_lost$"), ("water", ["clerk"], r"lobby_plants_stand$"),
                   ("shelve", ["clerk"], r"x:lobby_swap_shelf$"), ("mail", ["clerk"], r"lobby_mail_stand$"),
                   ("rounds", ["guard"], r"x:(lobby_switch|lobby_board_map)$")],
    }),
    ("P-T2H2", {
        "door": "hall",
        "staff": {"cook": ["t:canteen_counter$"]},
        "counts": {"cook": 2},
        "post_capacity": 2,
        "things": {"hall_samovar": 0.0, "canteen_bread": 0.0},
        "chores": [("wipe", ["cook"], r"table\d$"), ("tea", ["cook"], r"x:hall_samovar$"), ("stock", ["cook"], r"x:canteen_bread$")],
    }),
    ("P-T3H3", {
        "door": "hall",
        "staff": {"cook": ["t:canteen_counter$"]},
        "counts": {"cook": 2},
        "post_capacity": 2,
        "things": {"hall_samovar": 0.0, "canteen_bread": 0.0},
        "chores": [("wipe", ["cook"], r"table\d$"), ("tea", ["cook"], r"x:hall_samovar$"), ("stock", ["cook"], r"x:canteen_bread$")],
    }),
])
PLOT_IDS = list(ROOMS)
MIN_VISITORS = 12       # a shell held this many of each kind of visitor: a room holds no fewer
SEAT_H = 0.45
FRONT = 0.55            # m: a seat is come up to from this far in front of it
ENTER = 1.2             # m inside the street door: where every way begins
TAKEN_NEAR = 0.5        # m: a spot this near another walked place's slot is that place's
APART = 0.45            # m: two of the room's slots nearer than this put two people in one body (check_slot_spacing.py)
OFF_SEAT = 0.4          # m: a seat's approach this near another seat walks into its sitter


def load(path):
    return TA.load(path)


def facing(yaw):
    """The unit vector an object of this yaw faces (kit convention: 0 = -y toward the street, 90 = +x)."""
    a = math.radians(yaw)
    return math.sin(a), -math.cos(a)


def street_door(plot, export):
    """The street door a room is come into by: "main", or the one its ROOMS entry names ("door")."""
    ents = [e for e in export.get("entrances", []) if e.get("kind") == "street"]
    return next((e for e in ents if e["id"] == ROOMS[plot].get("door", "main")), ents[0])


def wanted(plot, export):
    """Every point of a room a way is wanted to: key -> {pos, yaw, seat}. Keys: s:<spot>, t:<thing> (the staff's side of a
    counter), e:<entrance>, x:<thing> (the floor by a thing the room's "things" names: a blackboard, a samovar)."""
    out = OD()
    for s in export.get("spots", []):
        out["s:" + s["id"]] = {"pos": [float(v) for v in s["pos"]], "yaw": float(s.get("yaw", 0.0)),
                               "seat": s["kind"] in ("seat", "bench")}
    for t in export.get("things", []):
        if t["kind"] == "counter":
            fx, fy = facing(t.get("yaw", 0.0))
            x, y, _z = t["pos"]
            out["t:" + t["id"]] = {"pos": [round(x - fx * 0.9, 3), round(y - fy * 0.9, 3), None], "yaw": float(t.get("yaw", 0.0)),
                                   "seat": False, "thing": [float(v) for v in t["pos"]]}
    floors = ROOMS[plot].get("things", {})
    for t in export.get("things", []):
        if t["id"] in floors:
            out["x:" + t["id"]] = {"pos": [float(t["pos"][0]), float(t["pos"][1]), float(floors[t["id"]])], "yaw": float(t.get("yaw", 0.0)), "seat": False}
    for e in export.get("entrances", []):
        if e.get("kind") != "street":
            fx, fy = facing(e.get("yaw", 0.0))
            x, y, z = e["pos"]
            out["e:" + e["id"]] = {"pos": [round(x - fx * 0.8, 3), round(y - fy * 0.8, 3), float(z)], "yaw": float(e.get("yaw", 0.0)), "seat": False}
    return out


# --- the ways (numpy, the shells' glb) -------------------------------------------------------------------------------

def build_ways(plan, only=None, keep=None):
    """The ways of every room, or (only: plot ids) of those rooms alone, the others kept as they are in keep (the file)."""
    import numpy as np
    sys.path.insert(0, os.path.join(ROOT, "tools", "city"))
    import reach_audit as RA

    out = OD([("_doc", "tools/town/town_rooms.py --ways: the ways inside the public buildings, building frame (x along the front, "
                       "y into the plot, z up; metres). root: where every way begins, inside the street door; points: the standing "
                       "point (at) of a spot (s:), of the staff's side of a counter thing (t:), of an inner door (e:), with the way "
                       "to it from the root, or reach 0 when no way leads there on foot."), ("plots", OD())])
    for plot in PLOT_IDS:
        if only and plot not in only:
            out["plots"][plot] = keep["plots"][plot]
            continue
        btype = TA.export_name(plot, next(p["building"] for p in plan["plots"] if p["id"] == plot))
        export = load(os.path.join(EXPORTS, btype + ".json"))
        glb = os.path.join(EXPORTS, btype + ".glb")
        if not os.path.exists(glb):
            sys.exit("town_rooms: %s is missing: python3 blender/city/build_city.py -- %s --no-render" % (os.path.relpath(glb, ROOT), btype))
        G = RA.Grid(RA.load_shell(glb))
        n = len(G.n_cell)
        ix, iy = G.n_cell // G.ny, G.n_cell % G.ny
        nb = np.full((n, 4), -1, np.int64)
        for d, (dx, dy) in enumerate(((1, 0), (-1, 0), (0, 1), (0, -1))):
            nx_, ny_ = ix + dx, iy + dy
            ok = G.n_walk & (nx_ >= 0) & (ny_ >= 0) & (nx_ < G.nx) & (ny_ < G.ny)
            tc = nx_ * G.ny + ny_
            lo = np.searchsorted(G.n_key, tc * 10000.0 + (G.n_z - RA.STEP - G.z0), "left")
            hi = np.searchsorted(G.n_key, tc * 10000.0 + (G.n_z + RA.STEP - G.z0), "right")
            best = np.full(n, 9.0)
            for off in range(3):
                jx = lo + off
                m = ok & (jx < hi)
                jx = np.minimum(jx, n - 1)
                m &= G.n_walk[jx]
                dz = np.abs(G.n_z[jx] - G.n_z)
                m &= dz < best
                nb[m, d] = jx[m]
                best[m] = dz[m]
        # off the walls: a node with a side it cannot step to costs more to cross, and its neighbours a little more
        edge = G.n_walk & (nb < 0).any(axis=1)
        nbs = np.where(nb >= 0, nb, 0)
        ring = G.n_walk & ~edge & (edge[nbs] & (nb >= 0)).any(axis=1)
        ring2 = G.n_walk & ~edge & ~ring & (ring[nbs] & (nb >= 0)).any(axis=1)
        cost = np.ones(n)
        cost[edge] = 5.0
        cost[ring] = 2.5
        cost[ring2] = 1.4
        nbl = nb.tolist()
        costl = cost.tolist()
        zl = G.n_z.tolist()
        walk = G.n_walk.tolist()

        def node_xy(i):
            return G.x0 + (int(ix[i]) + 0.5) * RA.CELL, G.y0 + (int(iy[i]) + 0.5) * RA.CELL

        def nodes_near(x, y, z, r, ztol):
            c = []
            k = int(math.ceil(r / RA.CELL))
            cx, cy = G.cell_of(x, y)
            for ax in range(cx - k, cx + k + 1):
                for ay in range(cy - k, cy + k + 1):
                    if not (0 <= ax < G.nx and 0 <= ay < G.ny):
                        continue
                    px, py = G.x0 + (ax + 0.5) * RA.CELL, G.y0 + (ay + 0.5) * RA.CELL
                    dd = math.hypot(px - x, py - y)
                    if dd > r:
                        continue
                    cc = ax * G.ny + ay
                    lo_, hi_ = int(np.searchsorted(G.n_cell, cc, "left")), int(np.searchsorted(G.n_cell, cc, "right"))
                    for i in range(lo_, hi_):
                        if walk[i] and (z is None or abs(zl[i] - z) <= ztol):
                            c.append((dd, i))
            return c

        ent = street_door(plot, export)
        fx, fy = facing(ent.get("yaw", 0.0))
        ex, ey, ez = ent["pos"]
        c = nodes_near(ex - fx * ENTER, ey - fy * ENTER, ez, 0.7, 0.4)
        if not c:
            sys.exit("town_rooms: %s: no floor inside the street door" % plot)
        root = min(c)[1]
        dist = [1e18] * n
        par = [-1] * n
        dist[root] = 0.0
        heap = [(0.0, root)]
        while heap:
            d0, i = heapq.heappop(heap)
            if d0 > dist[i]:
                continue
            for j in nbl[i]:
                if j < 0:
                    continue
                nd = d0 + RA.CELL * 0.5 * (costl[i] + costl[j]) + abs(zl[j] - zl[i])
                if nd < dist[j] - 1e-9:
                    dist[j] = nd
                    par[j] = i
                    heapq.heappush(heap, (nd, j))

        def clear_line(a, b):
            """Whether the straight walk from node a to node b keeps to the floor (and off the walls but at its ends)."""
            (x0, y0), (x1, y1) = node_xy(a), node_xy(b)
            z0, z1 = zl[a], zl[b]
            L = math.hypot(x1 - x0, y1 - y0)
            steps = max(1, int(L / 0.08))
            for k in range(1, steps):
                t = k / steps
                x, y, z = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, z0 + (z1 - z0) * t
                cx, cy = G.cell_of(x, y)
                cc = cx * G.ny + cy
                lo_, hi_ = int(np.searchsorted(G.n_cell, cc, "left")), int(np.searchsorted(G.n_cell, cc, "right"))
                hit = None
                for i in range(lo_, hi_):
                    if walk[i] and abs(zl[i] - z) <= 0.3:
                        hit = i
                if hit is None:
                    return False
                near_end = min(t, 1 - t) * L < 0.45
                if costl[hit] >= 5.0 and not near_end:
                    return False
                if costl[hit] >= 2.5 and not near_end and costl[a] < 2.5 and costl[b] < 2.5:
                    return False
            return True

        fp = export["footprint"]

        def inside(x, y):
            hit = False
            for k in range(len(fp)):
                (x0, y0), (x1, y1) = fp[k], fp[(k + 1) % len(fp)]
                if (y0 > y) != (y1 > y) and x < x0 + (y - y0) / (y1 - y0) * (x1 - x0):
                    hit = not hit
            return hit

        want = wanted(plot, export)
        target = OD()
        for key, w in want.items():
            x, y, z = w["pos"]
            cands = []
            if w["seat"]:
                ux, uy = facing(w["yaw"])
                for fwd, side, pen in ((FRONT, 0.0, 0.0), (FRONT + 0.2, 0.0, 0.2), (FRONT, 0.3, 0.3), (FRONT, -0.3, 0.3), (0.2, 0.6, 1.0), (0.2, -0.6, 1.0),
                                       (FRONT + 0.4, 0.0, 0.6), (0.0, 0.75, 1.3), (0.0, -0.75, 1.3), (-0.55, 0.0, 1.6),
                                       (-0.4, 0.7, 1.8), (-0.4, -0.7, 1.8)):
                    px, py = x + ux * fwd - uy * side, y + uy * fwd + ux * side
                    for dd, i in nodes_near(px, py, z, 0.15, 0.5):
                        if dist[i] < 1e17:
                            cands.append((pen + dd + (2.0 if costl[i] >= 5.0 else 0.0), i))
            else:
                # (a table's middle is its collision core: the floor beside it, a little further out)
                for r in (0.45, 0.8, 1.15):
                    for dd, i in nodes_near(x, y, z, r, 0.45 if z is not None else 9.0):
                        if dist[i] < 1e17:
                            # a counter's staff side: on the floor the counter stands on
                            if z is None and abs(zl[i] - (w["thing"][2] - 1.05)) > 0.6:
                                continue
                            cands.append((dd + (0.3 if costl[i] >= 5.0 else 0.0), i))
                    if cands or z is None:
                        break
            if cands:
                best = min(cands)[1]
                # a spot out of doors (a bench by the entrance) is the street's, not the room's
                if inside(*node_xy(best)):
                    target[key] = best
        # the tree of the ways used, and its key nodes: the root, the targets, where the ways part
        used_kids = {}
        on = set()
        for i in target.values():
            while i != root and i not in on:
                on.add(i)
                used_kids.setdefault(par[i], set()).add(i)
                i = par[i]
        keyn = {root} | set(target.values()) | {i for i, k in used_kids.items() if len(k) > 1}
        chain_cache = {}

        def chain_to(i):
            """The straightened points from the key node before i (not included) to key node i (included)."""
            if i in chain_cache:
                return chain_cache[i]
            nodes = [i]
            j = par[i]
            while j not in keyn:
                nodes.append(j)
                j = par[j]
            nodes.append(j)
            nodes.reverse()         # from the key node before to i
            pts, a = [], 0
            while a < len(nodes) - 1:
                b = len(nodes) - 1
                while b > a + 1 and not clear_line(nodes[a], nodes[b]):
                    b -= 1
                pts.append(nodes[b])
                a = b
            chain_cache[i] = (nodes[0], pts)
            return chain_cache[i]

        def pt(i):
            x, y = node_xy(i)
            return [round(x, 2), round(y, 2), round(zl[i], 2)]

        points = OD()
        for key, w in want.items():
            rec = OD([("pos", w["pos"])])
            if key not in target:
                rec["reach"] = 0
            else:
                way, i = [], target[key]
                while i != root:
                    before, pts = chain_to(i)
                    way = pts + way
                    i = before
                rec["at"] = pt(target[key])
                rec["path"] = [pt(k) for k in way]
            points[key] = rec
        out["plots"][plot] = OD([("type", btype), ("root", pt(root)), ("points", points)])
        lost = [k for k, v in points.items() if v.get("reach") == 0]
        print("town_rooms: %-13s %-18s %3d ways, %d not reached%s" % (plot, btype, len(points) - len(lost), len(lost),
                                                                      (": " + ", ".join(lost[:12]) + (" ..." if len(lost) > 12 else "")) if lost else ""))
    return out


# --- the places ------------------------------------------------------------------------------------------------------

class Room:
    def __init__(self, plot, plan, things, ways, places):
        self.plot, self.cfg = plot, ROOMS[plot]
        self.f = TA.Frame(plot, plan, things)
        self.export = self.f.export
        self.w = ways["plots"].get(plot) or sys.exit("town_rooms: no ways for %s: run --ways" % plot)
        self.want = wanted(plot, self.export)
        self.stale = [k for k, v in self.want.items() if k not in self.w["points"]
                      or any(a is not None and abs(a - b) > 0.011 for a, b in zip(v["pos"], self.w["points"][k]["pos"]) if b is not None)]
        self.plan_plot = next(p for p in plan["plots"] if p["id"] == plot)
        self.things = things
        # the spots other walked places of the building hold (the cinema's seats, the book club's armchairs)
        self.taken = [s["pos"] for p in places if p.get("building") == plot and p["id"] != plot and not p.get("shell") and p.get("kind") != "flat"
                      for s in p["slots"] if "pos" in s and p.get("kind") not in ("clean_round", "watch_round")]
        self.left = []          # what was wanted and not reached
        self.used = set()
        self.nodes, self.node_of = [], {}

    def node(self, way):
        """The index of the last point of a way in the room's tree of ways (the place's "ways": [x, y, z, parent])."""
        at = -1
        for p in way:
            k = tuple(p)
            if k not in self.node_of:
                self.node_of[k] = len(self.nodes)
                self.nodes.append([p[0], p[1], p[2], at])
            elif self.nodes[self.node_of[k]][3] != at:
                sys.exit("town_rooms: %s: the ways are not a tree at %s" % (self.plot, p))
            at = self.node_of[k]
        return at

    def reached(self, key):
        v = self.w["points"].get(key)
        return v if v and "at" in v else None

    def is_taken(self, world):
        return any(math.hypot(world[0] - t[0], world[1] - t[1]) < TAKEN_NEAR and abs(world[2] - t[2]) < 1.0 for t in self.taken)

    def keys_for(self, pat):
        """The wanted keys a config pattern names, in the export's order."""
        if pat.startswith(("t:", "e:", "x:")):
            pre, rx = pat[:2], re.compile(pat[2:])
        else:
            pre, rx = "s:", re.compile(pat)
        return [k for k in self.want if k.startswith(pre) and rx.match(k[2:])]

    def slot(self, kind, key, seated=False, among=None, **more):
        """The slot at a wanted key, on the way the tree reaches it; None when not reached, or (among: the room's slots so
        far) when it would crowd one of them (Room.crowds)."""
        v, w = self.reached(key), self.want[key]
        if not v:
            self.left.append(key)
            return None
        s = OD([("kind", kind)])
        for k in ("tag",):
            if k in more:
                s[k] = more.pop(k)
        at = self.f.world(v["at"])
        if seated:
            x, y, z = w["pos"]
            floor = v["at"][2] if abs(v["at"][2] - z) < 0.5 else z
            s["pos"] = self.f.world((x, y, floor))
            s["yaw"] = self.f.wyaw(w["yaw"])
            s["height"] = more.pop("height", SEAT_H)
            s["approach"] = at
        else:
            s["pos"] = at
            s["yaw"] = self.f.wyaw(w["yaw"])
            if more.pop("face", False):
                # stood beside the thing (a table's edge, a shelf's front): turned to it
                spot = self.f.world([w["pos"][0], w["pos"][1], v["at"][2]])
                if math.hypot(spot[0] - at[0], spot[1] - at[1]) > (0.05 if key.startswith("x:") else 0.25):
                    s["yaw"] = round(math.degrees(math.atan2(spot[1] - at[1], spot[0] - at[0])) % 360.0, 1)
        if among is not None and self.crowds(s, among, key):
            return None
        way = [self.f.world(p) for p in v["path"]]
        if way and way[-1] == at and not seated:
            way = way[:-1]          # the slot's own point ends its way (FWorld::LoadTownPlaces adds the approach)
        if way:
            s["via"] = self.node(way)
        s.update(more)
        self.used.add(key)
        return s

    def seat_thing(self, key):
        """The hero's seat thing at a seat spot, and its height."""
        x, y, z = self.want[key]["pos"]
        for t in self.export.get("things", []):
            if t["kind"] == "seat" and math.hypot(t["pos"][0] - x, t["pos"][1] - y) < 0.35 and -0.2 < t["pos"][2] - z < 1.0:
                tid = "%s/%s" % (self.plot, t["id"])
                if tid in self.things:
                    return tid, float((t.get("props") or {}).get("height", SEAT_H))
        return None, SEAT_H

    def crowds(self, s, slots, key=None):
        """Whether slot s would put its person in somebody of the room's slots already there: its point nearer than APART to
        another's (on one floor: the bodies' bottoms within 1 m), or a seat's approach on another's seat, or its seat on
        another's approach. A post two roles share (the same key) is one post, held by day and by night."""
        def body(t):
            return t["pos"][2] + t.get("height", 0.0)

        def near(a, b, d):
            return math.hypot(a[0] - b[0], a[1] - b[1]) < d

        for t in slots:
            if t.get("back") or (key is not None and t.get("_key") == key):
                continue
            if abs(body(s) - body(t)) < 1.0 and near(s["pos"], t["pos"], APART):
                return True
            if s.get("height") and t.get("height"):
                if "approach" in s and near(s["approach"], t["pos"], OFF_SEAT) and abs(s["approach"][2] - body(t)) < 1.0:
                    return True
                if "approach" in t and near(t["approach"], s["pos"], OFF_SEAT) and abs(t["approach"][2] - body(s)) < 1.0:
                    return True
        return False

    def build(self, base):
        cfg, kind = self.cfg, base["kind"]
        slots = []
        staff_keys = set()
        counts = {r[0]: int(r[1]) for r in self.plan_plot.get("staff") or []}
        counts.update(cfg.get("counts", {}))
        # (the pupils are no role of the school's staff, but they have their slots there)
        roles = list(base["roles"]) + [r for r in cfg.get("counts", {}) if r not in base["roles"]]
        share = int(cfg.get("seats", 0.6) * 100)
        back_key = cfg.get("back")
        back_v = self.reached(back_key) if back_key else None
        back_at = self.f.world(back_v["at"]) if back_v else self.f.world(self.w["root"])
        back_way = [self.f.world(p) for p in back_v["path"]][:-1] if back_v else []

        def back(slot_kind, cap, **more):
            s = OD([("kind", slot_kind)])
            if "tag" in more:
                s["tag"] = more.pop("tag")
            s.update([("pos", back_at), ("yaw", base["yaw"]), ("capacity", cap), ("back", 1)])
            if back_way:
                s["via"] = self.node(back_way)
            return s

        for role in roles:
            mine, mine_keys = [], set()
            for pat in cfg.get("staff", {}).get(role, []):
                for key in self.keys_for(pat):
                    # (a post two roles name is both's: the clerk's desk by day, the guard's by night)
                    if key in mine_keys or key in staff_keys and not cfg.get("shared_posts"):
                        continue
                    more = {"tag": role}
                    if cfg.get("seated_staff") and key.startswith("s:"):
                        more["height"] = cfg["seated_staff"]
                    elif role in cfg.get("seated", ()) and self.want[key]["seat"]:
                        # the pupils' desks and benches: the townsfolk's share of them, each holding the hero's seat thing
                        staff_keys.add(key)
                        if zlib.crc32(("%s/%s" % (self.plot, key[2:])).encode()) % 100 >= share or self.is_taken(self.f.world(self.want[key]["pos"])):
                            continue
                        tid, more["height"] = self.seat_thing(key)
                        if tid:
                            more["thing"] = tid
                    # (on another's post: none; the role's own count is made up in the back)
                    s = self.slot("staff", key, seated=bool(more.get("height")), among=slots + mine, **more)
                    if s:
                        s["_key"] = key
                        if key.startswith("t:"):
                            s["yaw"] = self.f.wyaw(self.want[key]["yaw"])
                        if cfg.get("post_capacity"):
                            s["capacity"] = cfg["post_capacity"]
                        mine.append(s)
                        staff_keys.add(key)
                        mine_keys.add(key)
            n = counts.get(role, 1)
            slots += mine
            have = sum(s.get("capacity", 1) for s in mine)
            if have < n:
                slots.append(back("staff", n - have, tag=role))
        # the chores: where the staff go for a few minutes of their shift
        chore_keys = set()
        for what, who, pat in cfg.get("chores", []):
            for key in self.keys_for(pat):
                if key in staff_keys or key in chore_keys:
                    continue
                w = self.want[key]
                if key.startswith("s:") and self.is_taken(self.f.world(w["pos"])):
                    continue
                mine = [r for r in who if r in roles]
                if not mine:
                    continue
                # (a table is stood by, not sat at); the tag: the roles it is for
                s = self.slot("chore", key, tag=",".join(mine), chore=what, face=True, among=slots)
                if s:
                    slots.append(s)
                    chore_keys.add(key)
        skip = re.compile(cfg["skip"]) if cfg.get("skip") else None
        by_kind = {}
        for s in self.export.get("spots", []):
            by_kind.setdefault(s["kind"], []).append(s)
        for slot_kind, spot_kinds, seated in VISITORS.get(kind, []):
            for sk in spot_kinds:
                for sp in by_kind.get(sk, []):
                    key = "s:" + sp["id"]
                    if key in staff_keys or key in chore_keys and not seated or (skip and skip.search(sp["id"])):
                        continue
                    if self.is_taken(self.f.world(sp["pos"])):
                        continue
                    # a share of the seats is the townsfolk's (always the same ones); the rest stay free: room for the
                    # hero, and a room is never full to the last chair
                    if seated and zlib.crc32(("%s/%s" % (self.plot, sp["id"])).encode()) % 100 >= share:
                        continue
                    more = {}
                    if seated:
                        tid, h = self.seat_thing(key)
                        if h < 0.2:
                            continue        # a floor cushion (the library's top pods): the hero's, no chair for a seated pose
                        more["height"] = h
                        if tid:
                            more["thing"] = tid
                    s = self.slot(slot_kind, key, seated=seated, among=slots, **more)
                    if s:
                        slots.append(s)
        if cfg.get("crowd"):
            slots.append(back(cfg["crowd"][0], cfg["crowd"][1]))
        # a room holds at least what its shell did (12 of each kind of visitor): whoever finds no spot in sight waits in
        # the back (the sanatorium's newcomers beyond the one at the reception, the clinic's thirteenth patient)
        for slot_kind in OD((v[0], 1) for v in VISITORS.get(kind, [])):
            have = sum(s.get("capacity", 1) for s in slots if s["kind"] == slot_kind)
            if have < MIN_VISITORS:
                slots.append(back(slot_kind, MIN_VISITORS - have))
        for s in slots:
            s.pop("_key", None)
        pl = OD([("id", base["id"]), ("kind", kind), ("door", list(base["door"])), ("yaw", base["yaw"]), ("island", base.get("island", 0)),
                 ("slots", slots), ("roles", list(base["roles"])), ("building", base["building"]), ("path", [self.f.world(self.w["root"])]), ("ways", self.nodes)])
        CO.queues(pl)
        return pl


MANNERS = os.path.join(TA.CONTENT, "PeopleData", "manners.json")
# what the hands do at a chore (manners.json "chore": FWorld::ChoreOf; PeopleManners.h Shelve, Wipe, Sort)
MANNER_ROWS = [
    '{"id": "shelve", "poses": ["stand"], "chore": ["shelve"], "force": 1, "prop": "book", "from": "town_rooms"}',
    '{"id": "wipe", "poses": ["stand"], "chore": ["wipe", "board"], "force": 1, "from": "town_rooms"}',
    '{"id": "mop", "poses": ["stand"], "chore": ["mop"], "force": 1, "prop": "mop", "from": "town_rooms"}',
    '{"id": "drink", "poses": ["stand"], "chore": ["tea"], "seconds": [20, 60], "weight": 6.0, "cooldown": 15, "prop": "cup", "from": "town_rooms"}',
    '{"id": "sort", "poses": ["stand"], "chore": ["cards", "stock", "keys", "lost", "cloak", "ice", "buffet", "cafe", "tidy", "notice", "posters", "results", "games", "dress_window", "chart", "rota", "brochure", "hatch", "mail"], "force": 1, "from": "town_rooms"}',
    '{"id": "hands_back", "poses": ["stand"], "chore": ["window", "watch", "court", "stage", "rounds", "dance", "water", "call", "look"], "seconds": [15, 50], "weight": 4.0, "cooldown": 20, "from": "town_rooms"}',
    '{"id": "fold_arms", "poses": ["stand"], "chore": ["window", "watch", "court", "stage", "dance", "look"], "seconds": [15, 50], "weight": 3.0, "cooldown": 20, "from": "town_rooms"}',
]


def chore_words():
    return sorted({c[0] for cfg in ROOMS.values() for c in cfg.get("chores", [])})


def manners_text(old):
    """manners.json with our rows: before the cruise's rows (tools/ship/cruise_people.py wants its own last)."""
    # (our rows where they are, if they are all there before the cruise's: other add-ons put theirs after ours)
    was = old.split("\n")
    ours = [i for i, ln in enumerate(was) if '"from": "town_rooms"' in ln]
    first_cruise = next((i for i, ln in enumerate(was) if '"from": "cruise_people"' in ln), len(was))
    if [was[i].strip().rstrip(",") for i in ours] == MANNER_ROWS and ours and ours[-1] < first_cruise and ours[-1] - ours[0] == len(ours) - 1:
        return old
    lines = [ln for ln in old.split("\n") if '"from": "town_rooms"' not in ln]
    at = next((i for i, ln in enumerate(lines) if '"from": "cruise_people"' in ln), None)
    if at is None:
        at = max(i for i, ln in enumerate(lines) if ln.strip().startswith("{")) + 1
        if not lines[at - 1].rstrip().endswith(","):
            lines[at - 1] = lines[at - 1].rstrip() + ","
        rows = ["    " + r + "," for r in MANNER_ROWS[:-1]] + ["    " + MANNER_ROWS[-1]]
    else:
        rows = ["    " + r + "," for r in MANNER_ROWS]
    named = {c for r in MANNER_ROWS for c in json.loads(r)["chore"]}
    lost = [c for c in chore_words() if c not in named]
    if lost:
        sys.exit("town_rooms: no manner row for the chores %s" % ", ".join(lost))
    text = "\n".join(lines[:at] + rows + lines[at:])
    json.loads(text)
    return text


def build():
    plan = load(TA.PLAN)
    things = {t["id"]: t for t in load(TA.INTERIORS)["things"]}
    pd = load(TA.PLACES)
    if not os.path.exists(WAYS):
        sys.exit("town_rooms: %s is missing: run --ways" % os.path.relpath(WAYS, ROOT))
    ways = load(WAYS)
    rooms, stale = OD(), []
    for i, p in enumerate(pd["places"]):
        if p["id"] in ROOMS:
            r = Room(p["id"], plan, things, ways, pd["places"])
            stale += ["%s/%s" % (p["id"], k) for k in r.stale]
            pd["places"][i] = r.build(p)
            rooms[p["id"]] = r
    missing = [p for p in PLOT_IDS if p not in rooms]
    if missing:
        sys.exit("town_rooms: no place %s in town_places.json" % ", ".join(missing))
    return pd, rooms, stale


def summary(pd, rooms):
    by_id = {p["id"]: p for p in pd["places"]}
    print("%-13s %5s %5s %5s %5s %5s  not reached" % ("room", "staff", "chore", "seats", "stand", "back"))
    for pid, r in rooms.items():
        sl = by_id[pid]["slots"]
        n = lambda f: sum(1 for s in sl if f(s))   # noqa: E731
        left = sorted(set(r.left))
        print("%-13s %5d %5d %5d %5d %5d  %s" % (pid, n(lambda s: s["kind"] == "staff" and not s.get("back")), n(lambda s: s["kind"] == "chore"),
                                                 n(lambda s: s["kind"] not in ("staff", "chore") and s.get("height")),
                                                 n(lambda s: s["kind"] not in ("staff", "chore") and not s.get("height") and not s.get("back")),
                                                 sum(s.get("capacity", 1) for s in sl if s.get("back")), ", ".join(k[2:] for k in left)))


def main():
    if "--ways" in sys.argv:
        # --ways P-SCHOOL,P-STORE: only those rooms (their buildings' glb), the others' ways kept as they are
        at = sys.argv.index("--ways") + 1
        only = sys.argv[at].split(",") if at < len(sys.argv) and sys.argv[at].startswith("P-") else None
        unknown = [p for p in only or () if p not in ROOMS]
        if unknown:
            sys.exit("town_rooms: no room %s" % ", ".join(unknown))
        ways = build_ways(load(TA.PLAN), only, load(WAYS) if only else None)
        with open(WAYS, "w", encoding="utf-8") as f:
            f.write(json.dumps(ways, ensure_ascii=False, indent=None, separators=(",", ":")).replace('"P-', '\n"P-').replace('"s:', '\n "s:').replace('"t:', '\n "t:').replace('"e:', '\n "e:') + "\n")
        print("town_rooms: wrote %s" % os.path.relpath(WAYS, ROOT))
        return
    old = open(TA.PLACES, encoding="utf-8").read()
    pd, rooms, stale = build()
    text = TA.dump(pd)
    mold = open(MANNERS, encoding="utf-8").read()
    mtext = manners_text(mold)
    if stale:
        print("ERROR: the ways are older than the buildings (%s%s): python3 tools/town/town_rooms.py --ways"
              % (", ".join(stale[:8]), " ..." if len(stale) > 8 else ""))
        sys.exit(1)
    if "--summary" in sys.argv:
        summary(pd, rooms)
    if "--check" in sys.argv:
        for was, now, path in ((old, text, TA.PLACES), (mold, mtext, MANNERS)):
            if was != now:
                print("ERROR: %s is not what tools/town/town_rooms.py makes of it: run it" % os.path.relpath(path, ROOT))
                sys.exit(1)
        print("town_rooms: ok (%d rooms, %d slots)" % (len(rooms), sum(len(p["slots"]) for p in pd["places"] if p["id"] in ROOMS)))
        return
    for was, now, path in ((old, text, TA.PLACES), (mold, mtext, MANNERS)):
        if was != now:
            with open(path, "w", encoding="utf-8") as f:
                f.write(now)
    print("town_rooms: %d rooms, %d slots in %s" % (len(rooms), sum(len(p["slots"]) for p in pd["places"] if p["id"] in ROOMS),
                                                    os.path.relpath(TA.PLACES, ROOT)))


if __name__ == "__main__":
    main()
