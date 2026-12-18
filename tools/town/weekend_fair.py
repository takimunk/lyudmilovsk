#!/usr/bin/env python3
"""The weekend fair on the promenade (docs/weekend_fair.md): on Friday evening a travelling fair is set up on the
promenade's north stretch (north of the beach, in front of the old fair's terrace), on Saturday and Sunday it is open
from ten till late, and on Sunday night it is gone. A lane of five striped tents (candy apples, candy floss, tea and
doughnuts, sweets, balloons), the hoopla at the lane's south end and a long table by the tea tent, and, across it under the trees, the ticket booth, the chain swing, the tin cans, the swing
boats, the barrel organ, the wheel of luck and a painted photo board with holes for faces; garlands of bulbs over the lane. The old fair's carousel and Ferris wheel
(P-FAIR, on the terrace above) get riders too.

Like tools/town/town_promenade.py this adds to the town generator's output and is idempotent (tools/town/town_life.py
runs it last):
    python3 tools/town/weekend_fair.py            add or refresh
    python3 tools/town/weekend_fair.py --check    exit 1 when the files are not as this script makes them

What it writes:
  Content/City/funfair.json             what ULyudFunfairSubsystem builds and turns: the props (tents, booths, poles, arches), the
                                        rides (their kind, place, cycle and seat geometry: the ONE source for the game's
                                        ride and the town's seats), the garlands, the pooled lights, the music's place
  Content/PeopleData/town_places.json   P-WFAIR (the lane: strolling, watching and snack spots), P-WFAIR-<stall> (a vendor
                                        and a line), P-WFAIR-CASH, P-WFAIR-CANS, P-WFAIR-LUCK, P-WFAIR-RINGS, P-WFAIR-ORGAN, P-WFAIR-CHAIN and
                                        P-WFAIR-BOATS (an operator, the seats: slots with "seat" and the gate as "approach"),
                                        P-WFAIR-PHOTO (the photo board: two pose spots behind its holes, two before it),
                                        P-RIDE-CAROUSEL and P-RIDE-WHEEL (the old fair's rides' seats)
  Content/PeopleData/activities.json    its rows (each "when" a condition of ULyudStreetLife: wfair_setup, wfair_open,
                                        wfair_eve, fair_rides; the rides' rows carry "cycle": [run, stand, offset] s)
  Content/PeopleData/townsfolk.json     the fair's twelve: residents with a weekend duty ("wfair_job")
  Content/PeopleData/manners.json       what the twelve do with their hands at work (rows marked "from": "weekend_fair")
  Content/Localization/town/strings_<lang>.json   their roles
  tools/city/extra_places.json          the hero's city things (P-WFAIR-*, P-RIDE-WHEEL)
  Content/Dev/teleports/wfair.json      developer mode's points (group "wfair")

The frame: a = metres north along the kerb from the fair's middle, i = metres inland from the kerb. The promenade here is
45 m wide: the stroll paths run at i 4.6 (by the sea), 14.6 (the middle: the fair's lane) and 31.6 (by the town), trees
stand at i 20 every 20 m, the town's lamp row at i 26.6.
"""
import json
import math
import os
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import town_activities as TA  # noqa: E402

OD = TA.OD
ROOT = TA.ROOT
CONTENT = TA.CONTENT
PUBLIC = os.path.join(CONTENT, "City", "public_spaces.json")
FUNFAIR = os.path.join(CONTENT, "City", "funfair.json")
EXTRA = os.path.join(ROOT, "tools", "city", "extra_places.json")
TELEPORTS = os.path.join(CONTENT, "Dev", "teleports", "wfair.json")
MANNERS = os.path.join(CONTENT, "PeopleData", "manners.json")
r2 = TA.r2

# --- the frame ---------------------------------------------------------------------------------------------------
K0 = (170.46, 1217.9)       # the kerb at the fair's middle (Unreal metres)
Z = -39.5                   # the promenade's paving
SEA_YAW = -6.1              # the way to the sea
SEA = (math.cos(math.radians(SEA_YAW)), math.sin(math.radians(SEA_YAW)))
ALONG = (-SEA[1], SEA[0])   # north along the kerb
IN_YAW = round(SEA_YAW + 180.0, 1)      # facing the town
NORTH_YAW = round(SEA_YAW + 90.0, 1)
LANE_I = 14.6               # the lane's middle (the promenade's middle stroll path)
STALL_I = 9.6               # the tents' middle (they face the town, their backs to the sea)
POLE_I = (11.3, 17.7)       # the garland poles' two rows
POLE_A = (-66.0, -50.0, -30.0, -10.0, 10.0, 30.0, 50.0, 66.0)
POLE_H = 4.4
SPACING = 0.85              # between two in a line (docs/counters.md)
STAND = 1.2                 # a customer before a counter, a game, a gate (the plots' street side: developer mode's points)


def W(a, i, dz=0.0):
    return [K0[0] + a * ALONG[0] - i * SEA[0], K0[1] + a * ALONG[1] - i * SEA[1], Z + dz]


def off(p, yaw, fwd, left=0.0, dz=0.0):
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return [p[0] + fwd * c - left * s, p[1] + fwd * s + left * c, p[2] + dz]


def yaw360(y):
    return round(y % 360.0, 1)


# --- the fair's things -------------------------------------------------------------------------------------------
# tents: (tag, a, the shop's role, style)
STALLS = [("apple", -40.0), ("cotton", -20.0), ("tea", 0.0), ("sweets", 20.0), ("balloon", 40.0)]
QUEUE_N = 3
CASH = (-52.0, 19.3)
CANS = (-12.0, 19.6)
ORGAN = (28.0, 20.0)
LUCK = (48.0, 19.6)
RINGS = (-57.0, STALL_I)    # the hoopla on the sea side between the poles at a -66 and -50, facing the town like the tents
TABLE = (5.0, 9.2)          # the long table with two benches beside the tea tent, along the kerb
CHAIN_AT = (-16.0, 30.0)    # clear of P-KIOSK5 (the bus-stop kiosk at a -32.8, i 24.5 on the inland deck)
CHAIN_GATE_I = CHAIN_AT[1] - 6.1
BOATS_AT = (8.0, 23.6)
LOOK = (58.0, 2.6)           # the look-out over the lane; its user stands 1.2 m nearer the kerb
# the painted face-in-hole photo board (a sailor and a mermaid on a sea, CityKitFair's PhotoBoard) on the sea side of the lane
# between the poles at a 50 and 66 (across the lane a tree stands at a 58), its painted face to the lane like the tents;
# whoever poses stands behind it with the real sea at his back, the face in a hole; a picture is taken from the lane
PHOTO = (62.0, STALL_I)
PHOTO_FACE = IN_YAW
PHOTO_HOLES = (-0.45, 0.45)     # the holes' middles along the board (its +Y, the mesh's), metres
PHOTO_BEHIND = 0.32             # where the poser stands behind the board's face
PHOTO_LENS = 3.2                # where a friend with a camera stands before it
ARCH_A = (-70.0, 70.0)
# Sunday's closing firework (docs/weekend_fair.md "The closing firework"; its hours and weather: StreetLifeModel.h
# wfair_fireworks): the festival fireworks' barge 120 m out to sea from SKY_WATCH, the townsfolk gathered on the lane (P-WFAIR)
# facing it; the hero anywhere on the lane (a, i within LANE_BOX: kerb to the rides, arch to arch) gets the stamp
SKY_WATCH = (0.0, 4.6)
LANE_BOX = ((-72.0, 72.0), (-3.0, 36.0))
SKY_WATCH_PULL = 0.6

# the rides' cycles and geometry (Private/City/FunfairModel.h turns them by these numbers; metres, seconds)
CHAIN = OD([("seats", 12), ("arm", 3.0), ("chain", 3.3), ("top", 3.95), ("lift", 1.5), ("turns", 16), ("ramp", 15.0),
            ("cycle", [110.0, 70.0, 30.0]), ("seat_h", 0.45)])
BOATS = OD([("boats", 3), ("gap", 2.4), ("beam", 3.9), ("hang", 3.15), ("seat_off", 0.62), ("swing", 34.0),
            ("cycle", [100.0, 50.0, 60.0]), ("seat_h", 0.4)])
CAROUSEL = OD([("price", 3), ("seats", 8), ("seat_r", 3.2), ("seat_z", 1.18), ("turns", 10), ("ramp", 8.0), ("cycle", [150.0, 90.0, 0.0]), ("seat_h", 0.45)])
WHEEL = OD([("price", 5), ("gondolas", 12), ("radius", 7.5), ("hub", 9.2), ("bottom", 9), ("seat_x", 0.4), ("seat_y", 0.25), ("seat_z", -0.94),
            ("turns", 1), ("ramp", 10.0), ("cycle", [150.0, 90.0, 120.0]), ("seat_h", 0.36)])

# --- activities ("when": ULyudStreetLife's conditions, StreetLifeModel.h) -----------------------------------------
ACTIVITIES_ROWS = [
    '{"id": "wfair_set_up", "places": ["wfair_stall", "wfair_cash", "wfair_game", "wfair_organ", "wfair_chain", "wfair_boats"], "slots": ["staff"], "pose": "stand", "minutes": [60, 60], "meets": {"social": 0.4, "mind": 0.1}, "costs": {"tired": 0.05}, "free": 0, "staff": 1, "rain": "ok"}',
    '{"id": "wfair_vend", "places": ["wfair_stall", "wfair_cash", "wfair_game", "wfair_organ", "wfair_chain", "wfair_boats"], "slots": ["staff"], "pose": "stand", "minutes": [60, 60], "meets": {"social": 0.5, "hunger": 0.15}, "free": 0, "staff": 1, "rain": "ok"}',
    '{"id": "wfair_stroll", "places": ["wfair"], "slots": ["stand"], "pose": "walk", "minutes": [25, 70], "hours": [10.0, 21.4], "ages": [3, 200], "meets": {"fun": 0.8, "social": 0.6, "sun": 0.2}, "costs": {"tired": 0.02, "hunger": 0.04}, "base": 0.3, "trait": "social", "when": "wfair_open", "wander": 1, "wander_m": [4, 40], "wander_pause": [15, 70]}',
    '{"id": "wfair_eve_stroll", "places": ["wfair"], "slots": ["stand"], "pose": "walk", "minutes": [30, 80], "hours": [16.5, 21.6], "ages": [3, 200], "meets": {"fun": 0.9, "social": 0.7, "nature": 0.3}, "costs": {"tired": 0.02, "hunger": 0.04}, "base": 0.55, "trait": "social", "when": "wfair_eve", "wander": 1, "wander_m": [4, 40], "wander_pause": [20, 80]}',
    '{"id": "wfair_buy", "places": ["wfair_stall"], "slots": ["visit"], "pose": "stand", "minutes": [2, 5], "hours": [10.2, 21.6], "ages": [5, 200], "meets": {"hunger": 0.6, "fun": 0.5, "social": 0.2}, "base": 0.3, "trait": "social", "when": "wfair_open", "gives": "sweet"}',
    '{"id": "wfair_ticket", "places": ["wfair_cash"], "slots": ["visit"], "pose": "stand", "minutes": [1, 3], "hours": [10.2, 21.4], "ages": [7, 200], "meets": {"fun": 0.8, "social": 0.3}, "base": 0.25, "trait": "active", "when": "wfair_open"}',
    '{"id": "wfair_snack", "places": ["wfair"], "slots": ["snack_spot"], "pose": "stand", "minutes": [5, 12], "hours": [10.3, 21.7], "ages": [4, 200], "meets": {"hunger": 0.7, "fun": 0.4, "social": 0.4}, "base": 0.1, "trait": "social", "when": "wfair_open", "talk": 1}',
    '{"id": "wfair_watch", "places": ["wfair"], "slots": ["watch_spot"], "pose": "look", "minutes": [5, 20], "hours": [10.2, 21.7], "ages": [3, 200], "meets": {"fun": 0.6, "social": 0.4}, "base": 0.1, "trait": "social", "when": "wfair_open", "talk": 1}',
    '{"id": "wfair_ride_chain", "places": ["wfair_chain"], "slots": ["ride_seat"], "pose": "sit", "minutes": [3, 3], "hours": [10.2, 21.6], "ages": [7, 62], "meets": {"fun": 1.0, "social": 0.3}, "costs": {"tired": 0.03}, "base": 0.3, "trait": "active", "when": "wfair_open", "cycle": [110, 70, 30]}',
    '{"id": "wfair_ride_boats", "places": ["wfair_boats"], "slots": ["ride_seat"], "pose": "sit", "minutes": [3, 3], "hours": [10.2, 21.6], "ages": [8, 50], "meets": {"fun": 1.0, "social": 0.4}, "costs": {"tired": 0.05}, "base": 0.25, "trait": "active", "when": "wfair_open", "cycle": [100, 50, 60]}',
    '{"id": "wfair_game", "places": ["wfair_game"], "slots": ["game_spot"], "pose": "stand", "minutes": [4, 10], "hours": [10.2, 21.6], "ages": [6, 200], "meets": {"fun": 0.9, "social": 0.3}, "base": 0.1, "trait": "gamer", "when": "wfair_open"}',
    '{"id": "wfair_listen", "places": ["wfair_organ"], "slots": ["listen_spot"], "pose": "look", "minutes": [6, 20], "hours": [10.2, 21.7], "ages": [3, 200], "meets": {"fun": 0.7, "social": 0.4, "mind": 0.2}, "base": 0.1, "trait": "studious", "when": "wfair_open"}',
    # a friend at the fair with the hero (docs/weekend_fair.md "With a friend", ULyudFriends::TickFair): never chosen by
    # anybody ("free": 0), only ordered by the game: walk the lane at the hero's side, take the seat next to his on the chain
    # swing (seat 1) or the place across his boat (seat 1), sit beside him at the long table
    '{"id": "wfair_with", "places": ["wfair"], "slots": ["friend_spot"], "pose": "stand", "minutes": [4, 6], "ages": [5, 200], "meets": {"fun": 0.8, "social": 0.8}, "free": 0, "when": "wfair_open"}',
    '{"id": "wfair_with_chain", "places": ["wfair_chain"], "slots": ["friend_seat"], "pose": "sit", "minutes": [3, 3], "ages": [5, 200], "meets": {"fun": 1.0, "social": 0.6}, "free": 0, "when": "wfair_open", "cycle": [110, 70, 30]}',
    '{"id": "wfair_with_boats", "places": ["wfair_boats"], "slots": ["friend_seat"], "pose": "sit", "minutes": [3, 3], "ages": [5, 200], "meets": {"fun": 1.0, "social": 0.6}, "free": 0, "when": "wfair_open", "cycle": [100, 50, 60]}',
    '{"id": "wfair_with_table", "places": ["wfair_table"], "slots": ["table_seat"], "pose": "sit", "minutes": [10, 10], "ages": [5, 200], "meets": {"hunger": 0.6, "social": 0.8}, "free": 0, "when": "wfair_open"}',
    '{"id": "fair_ride_carousel", "places": ["fair_carousel"], "slots": ["ride_seat"], "pose": "sit", "minutes": [4, 4], "hours": [10.2, 20.6], "ages": [3, 70], "meets": {"fun": 1.0, "social": 0.3}, "base": 0.1, "trait": "active", "when": "fair_rides", "cycle": [150, 90, 0]}',
    '{"id": "wfair_pose", "places": ["wfair_photo"], "slots": ["pose_spot", "photo_spot"], "pose": "stand", "minutes": [3, 6], "hours": [10.2, 21.6], "ages": [13, 200], "meets": {"fun": 0.7, "social": 0.5}, "base": 0.2, "trait": "social", "when": "wfair_open", "talk": 1}',
    '{"id": "fair_ride_wheel", "places": ["fair_wheel"], "slots": ["ride_seat"], "pose": "sit", "minutes": [4, 4], "hours": [10.2, 20.6], "ages": [5, 200], "meets": {"fun": 0.9, "nature": 0.5, "social": 0.3}, "base": 0.1, "trait": "nature", "when": "fair_rides", "cycle": [150, 90, 120]}',
]
ACT_IDS = [json.loads(r)["id"] for r in ACTIVITIES_ROWS]

# --- the crew at work: manners (Private/People/PeopleManners.h, docs/town_manners.md), only gestures the game has -------
# "at" takes the place's id as well as its kind (FManners::Fits), so each tent's seller works in their own way.
# The ride operators' wave as a go starts and point as it ends are React calls from ALyudFunfair (the keeper's bell).
TENTS_STIR = ["P-WFAIR-APPLE", "P-WFAIR-COTTON", "P-WFAIR-TEA"]
TENTS_GOODS = ["P-WFAIR-SWEETS", "P-WFAIR-BALLOON"]
MANNER_ROWS = [
    # the set-up crew (Friday 17-20): a bag of tools carried in, the spot swept, pegs picked up, the work looked over
    '{"id": "carry_bag", "poses": ["walk"], "going": ["wfair_set_up"], "force": 1, "prop": "bag"}',
    '{"id": "mop", "poses": ["stand"], "doing": ["wfair_set_up"], "seconds": [20, 50], "weight": 4.0, "cooldown": 40, "prop": "broom"}',
    '{"id": "weed", "poses": ["stand"], "doing": ["wfair_set_up"], "seconds": [6, 12], "weight": 3.0, "cooldown": 15}',
    '{"id": "point", "poses": ["stand"], "doing": ["wfair_set_up"], "seconds": [2, 4], "weight": 1.5, "cooldown": 30}',
    '{"id": "hands_hips", "poses": ["stand"], "doing": ["wfair_set_up"], "seconds": [5, 10], "weight": 1.2, "cooldown": 60}',
    '{"id": "scratch_head", "poses": ["stand"], "doing": ["wfair_set_up"], "seconds": [3, 5], "weight": 0.5, "cooldown": 300}',
    '{"id": "stretch", "poses": ["stand"], "doing": ["wfair_set_up"], "hours": [18.5, 20], "seconds": [4, 6], "weight": 0.6, "cooldown": 600}',
    # the tents: the apple turned in the caramel pan, the floss wound on the stick, the tea poured; goods set out on the counter
    '{"id": "water", "poses": ["stand"], "doing": ["wfair_vend"], "at": %s, "seconds": [8, 20], "weight": 5.0, "cooldown": 12}' % json.dumps(TENTS_STIR),
    '{"id": "dominoes", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_stall"], "seconds": [2.4, 3.2], "weight": 4.0, "cooldown": 8}',
    '{"id": "point", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_stall"], "seconds": [2, 4], "weight": 1.5, "cooldown": 40}',
    '{"id": "wave", "poses": ["stand"], "doing": ["wfair_vend"], "at": %s, "seconds": [3, 5], "weight": 1.5, "cooldown": 50}' % json.dumps(TENTS_GOODS),
    '{"id": "point_sky", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["P-WFAIR-BALLOON"], "outdoors": 1, "seconds": [3, 5], "weight": 0.4, "cooldown": 900}',
    # the cash booth: tickets torn off and put down, the way to the rides pointed out, an eye on the clock
    '{"id": "dominoes", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_cash"], "seconds": [2.4, 3.2], "weight": 4.0, "cooldown": 8}',
    '{"id": "point", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_cash"], "seconds": [2, 4], "weight": 1.5, "cooldown": 30}',
    '{"id": "check_watch", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_cash"], "seconds": [3, 4], "weight": 0.8, "cooldown": 240}',
    # the games' barkers: calling people over, pointing at the cans and the wheel, a clap for whoever won
    '{"id": "wave", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_game"], "seconds": [3, 6], "weight": 3.0, "cooldown": 20}',
    '{"id": "point", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_game"], "seconds": [2, 4], "weight": 2.5, "cooldown": 15}',
    '{"id": "clap", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_game"], "seconds": [3, 5], "weight": 1.0, "cooldown": 90}',
    '{"id": "hands_hips", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_game"], "seconds": [6, 12], "weight": 1.0, "cooldown": 60}',
    # the organ grinder: sways to his own tune, nods and waves to the listeners
    '{"id": "sway", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_organ"], "seconds": [15, 40], "weight": 6.0, "cooldown": 6}',
    '{"id": "wave", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_organ"], "seconds": [3, 5], "weight": 1.0, "cooldown": 80}',
    '{"id": "point", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_organ"], "seconds": [2, 3], "weight": 0.5, "cooldown": 180}',
    # the ride operators between goes (the go's start and end are ALyudFunfair's React): timing, watching the riders
    '{"id": "ice_cream", "poses": ["sit"], "doing": ["wfair_with_table"], "force": 1, "prop": "candy_apple"}',
    '{"id": "check_watch", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_chain", "wfair_boats"], "seconds": [3, 4], "weight": 1.5, "cooldown": 45}',
    '{"id": "hands_back", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_chain", "wfair_boats"], "seconds": [15, 40], "weight": 2.0, "cooldown": 30}',
    '{"id": "fold_arms", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_chain", "wfair_boats"], "seconds": [10, 25], "weight": 1.5, "cooldown": 40}',
    '{"id": "shade_eyes", "poses": ["stand"], "doing": ["wfair_vend"], "at": ["wfair_chain", "wfair_boats"], "outdoors": 1, "sun_low": 1, "seconds": [4, 8], "weight": 1.0, "cooldown": 60}',
]
MANNER_MARK = ', "from": "weekend_fair"}'
PLACE_IDS = (["P-WFAIR"] + ["P-WFAIR-" + t.upper() for t, _ in STALLS]
             + ["P-WFAIR-CASH", "P-WFAIR-CANS", "P-WFAIR-LUCK", "P-WFAIR-RINGS", "P-WFAIR-ORGAN", "P-WFAIR-CHAIN", "P-WFAIR-BOATS", "P-WFAIR-PHOTO", "P-WFAIR-TABLE",
                "P-RIDE-CAROUSEL", "P-RIDE-WHEEL"])
EXTRA_IDS = (["P-WFAIR-" + t.upper() for t, _ in STALLS]
             + ["P-WFAIR-CASH", "P-WFAIR-CANS", "P-WFAIR-LUCK", "P-WFAIR-RINGS", "P-WFAIR-TABLE", "P-WFAIR-ORGAN", "P-WFAIR-CHAIN",
                "P-WFAIR-BOATS", "P-WFAIR-LOOK", "P-WFAIR-PHOTO", "P-RIDE-WHEEL"])

# the fair's people: (job, place, the slot's tag, ages, a woman / a man / either)
JOBS = [
    ("apple", "P-WFAIR-APPLE", "vendor", (30, 70), True), ("cotton", "P-WFAIR-COTTON", "vendor", (20, 60), None),
    ("tea", "P-WFAIR-TEA", "vendor", (40, 74), True), ("sweets", "P-WFAIR-SWEETS", "vendor", (30, 74), None),
    ("balloon", "P-WFAIR-BALLOON", "vendor", (18, 66), None), ("cash", "P-WFAIR-CASH", "cashier", (35, 72), True),
    ("cans", "P-WFAIR-CANS", "barker", (20, 66), False), ("luck", "P-WFAIR-LUCK", "barker", (26, 70), None),
    ("organ", "P-WFAIR-ORGAN", "organ_grinder", (50, 80), False), ("chain", "P-WFAIR-CHAIN", "ride_operator", (24, 66), False),
    ("boats", "P-WFAIR-BOATS", "ride_operator", (22, 66), False), ("rings", "P-WFAIR-RINGS", "barker", (18, 66), None),
]
ROLE = {
    "apple": {"ru": ("продавец карамельных яблок", "продавщица карамельных яблок"), "en": ("candy apple seller", "candy apple seller"), "ja": ("りんご飴売り", "りんご飴売り")},
    "cotton": {"ru": ("продавец сахарной ваты", "продавщица сахарной ваты"), "en": ("candy floss seller", "candy floss seller"), "ja": ("綿あめ売り", "綿あめ売り")},
    "tea": {"ru": ("хозяин чайной палатки", "хозяйка чайной палатки"), "en": ("tea tent keeper", "tea tent keeper"), "ja": ("お茶の屋台の主", "お茶の屋台の主")},
    "sweets": {"ru": ("продавец леденцов", "продавщица леденцов"), "en": ("sweets seller", "sweets seller"), "ja": ("飴売り", "飴売り")},
    "balloon": {"ru": ("продавец воздушных шаров", "продавщица воздушных шаров"), "en": ("balloon seller", "balloon seller"), "ja": ("風船売り", "風船売り")},
    "cash": {"ru": ("кассир ярмарки", "кассирша ярмарки"), "en": ("fair cashier", "fair cashier"), "ja": ("縁日の切符係", "縁日の切符係")},
    "cans": {"ru": ("зазывала у жестянок", "зазывала у жестянок"), "en": ("tin can alley barker", "tin can alley barker"), "ja": ("缶当ての呼び込み", "缶当ての呼び込み")},
    "luck": {"ru": ("хозяин колеса удачи", "хозяйка колеса удачи"), "en": ("wheel of luck keeper", "wheel of luck keeper"), "ja": ("運試しの輪の係", "運試しの輪の係")},
    "organ": {"ru": ("шарманщик", "шарманщица"), "en": ("organ grinder", "organ grinder"), "ja": ("手回しオルガン弾き", "手回しオルガン弾き")},
    "chain": {"ru": ("карусельщик цепочной карусели", "карусельщица цепочной карусели"), "en": ("chain swing operator", "chain swing operator"), "ja": ("回転ブランコの係", "回転ブランコの係")},
    "boats": {"ru": ("смотритель качелей-лодочек", "смотрительница качелей-лодочек"), "en": ("swing boats attendant", "swing boats attendant"), "ja": ("舟ブランコの係", "舟ブランコの係")},
    "rings": {"ru": ("зазывала у колечек", "зазывала у колечек"), "en": ("hoopla barker", "hoopla barker"), "ja": ("輪投げの呼び込み", "輪投げの呼び込み")},
}
SETUP = ([17.0, 20.0], [4])
SHIFTS = (([9.75, 22.2], [5]), ([9.75, 21.2], [6]))
FREE_JOBS = ("unemployed", "homemaker", "pensioner")


# --- the places --------------------------------------------------------------------------------------------------

def slot(kind, pos, yaw, **kw):
    s = OD([("kind", kind), ("pos", r2(pos)), ("yaw", yaw360(yaw))])
    for k, v in kw.items():
        s[k] = v
    return s


def place(pid, kind, pos, yaw, slots, roles=None):
    p = OD([("id", pid), ("kind", kind), ("pos", r2(pos)), ("yaw", round(yaw, 1)), ("island", 0)])
    if roles:
        p["roles"] = roles
    p["slots"] = slots
    return p


def counter_place(pid, kind, at, face, role, back=0.25, first=1.75):
    """A tent or a booth at `at` facing `face`: its keeper behind the counter, a line of QUEUE_N going out from it."""
    slots = [slot("staff", off(at, face, -back), face, tag=role)]
    for q in range(QUEUE_N):
        s = slot("visit", off(at, face, first + q * SPACING), face + 180.0)
        s["queue"] = pid
        s["q"] = q
        slots.append(s)
    return place(pid, kind, at, face, slots, [role])


def chain_seats():
    """The chain swing's seats at rest: world points, the way each sitter faces (the way it turns: counter-clockwise)."""
    c = W(*CHAIN_AT)
    out = []
    for k in range(CHAIN["seats"]):
        ang = SEA_YAW + 360.0 * k / CHAIN["seats"]
        p = off(c, ang, CHAIN["arm"], 0.0, CHAIN["top"] - CHAIN["chain"])
        out.append((p, ang + 90.0))
    return c, out


def boat_seats():
    """The swing boats' seats at rest: boat b hangs under the beam (which runs along the kerb) at (b - 1) * gap; in each two
    seats face each other across the boat's middle, along the swing (toward the sea and away). Seat = b * 2 + k."""
    c = W(*BOATS_AT)
    out = []
    for b in range(BOATS["boats"]):
        mid = off(c, NORTH_YAW, (b - (BOATS["boats"] - 1) / 2.0) * BOATS["gap"], 0.0, BOATS["beam"] - BOATS["hang"])
        for k in range(2):
            # as ALyudFunfair::SeatOf seats them: the even seat at -seat_off facing +X (the frame's yaw), the odd one opposite
            sgn = -1.0 if k == 0 else 1.0
            out.append((off(mid, SEA_YAW, sgn * BOATS["seat_off"]), SEA_YAW + (0.0 if k == 0 else 180.0)))
    return c, out


def carousel_seats(ride):
    c = ride["at"]
    out = []
    for k in range(CAROUSEL["seats"]):
        ang = ride["yaw"] + 360.0 * k / CAROUSEL["seats"]
        out.append((off(c, ang, CAROUSEL["seat_r"], 0.0, CAROUSEL["seat_z"]), ang + 90.0))
    return out


def wheel_seats(ride):
    """The bottom gondola's four seats (two benches facing each other along the wheel's plane)."""
    c = ride["at"]
    piv = [c[0], c[1], c[2] + WHEEL["hub"] - WHEEL["radius"]]
    out = []
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            out.append((off(piv, ride["yaw"], sx * WHEEL["seat_x"], sy * WHEEL["seat_y"], WHEEL["seat_z"]), ride["yaw"] + (0.0 if sx < 0 else 180.0)))
    return out


def ride_place(pid, kind, at, seats, gate, seat_h, staff=None, first=1, friend=None):
    """A ride's seats (seat 0 is the hero's: the town takes the others), everyone's way on through the gate. Seat `friend` is
    kept for a friend who came with the hero (kind friend_seat: only the game's order sends anybody there)."""
    slots = []
    if staff:
        slots.append(slot("staff", staff[0], staff[1], tag="ride_operator"))
    for n, (p, yaw) in enumerate(seats):
        if n < first and n != friend:
            continue
        s = slot("friend_seat" if n == friend else "ride_seat", p, yaw)
        s["height"] = seat_h
        s["seat"] = n
        s["approach"] = r2(gate)
        slots.append(s)
    return place(pid, kind, at, 0.0, slots, ["ride_operator"] if staff else None)


def lane_place(taken):
    """The lane: strolling spots along its middle, watchers by the rides' fences, snack spots by the tents."""
    slots = []
    for k in range(17):
        a = -64.0 + k * 8.0
        i = LANE_I + (1.1 if k % 2 else -1.1)
        s = slot("stand", W(a, i), NORTH_YAW if k % 2 else NORTH_YAW + 180.0)
        s["capacity"] = 3
        slots.append(s)
    # a friend who came with the hero keeps to his side at spots of their own (the town's crowd fills the stand spots), one
    # beside each stand spot and one by the cash booth where they wait for him
    for k in range(17):
        s = slot("friend_spot", W(-64.0 + k * 8.0, LANE_I + (1.9 if k % 2 else -1.9)), NORTH_YAW if k % 2 else NORTH_YAW + 180.0)
        slots.append(s)
    slots.append(slot("friend_spot", W(CASH[0] + 3.2, CASH[1] - 2.7), IN_YAW + 30.0))
    watch = [(CHAIN_AT[0] + d, CHAIN_AT[1] - 7.0, IN_YAW) for d in (-5.2, -3.6, 3.6, 5.2)] + [(BOATS_AT[0] + d, 17.4, IN_YAW) for d in (-4.6, -3.2, 3.2, 4.6)]
    for a, i, yaw in watch:
        slots.append(slot("watch_spot", W(a, i), yaw))
    for _, a in STALLS:
        for d, turn in ((-2.6, -35.0), (2.6, 35.0), (-3.5, -60.0)):
            slots.append(slot("snack_spot", W(a + d, 12.4), SEA_YAW + turn))
    for s in slots:
        if s["kind"] != "stand" and min(math.hypot(s["pos"][0] - q[0], s["pos"][1] - q[1]) for q in taken) < 0.7:
            sys.exit("weekend_fair: a %s at %s stands on a prop" % (s["kind"], s["pos"]))
    return place("P-WFAIR", "wfair", W(0.0, LANE_I), NORTH_YAW, slots)


def table_place():
    """The long table for the people's life: only a friend who came with the hero sits there (wfair_with_table, by the game's
    order beside him: UPeopleLifeSubsystem::SitBeside). Each bench has a seat either side of its middle, where the hero sits
    (the city thing's seats table_town and table_sea)."""
    at = W(*TABLE)
    slots = []
    for face, side in ((SEA_YAW, 0.62), (IN_YAW, -0.62)):
        mid = off(at, IN_YAW, side)
        for d in (-0.62, 0.62):
            s = slot("table_seat", off(mid, NORTH_YAW, d), face)
            s["height"] = 0.45
            s["approach"] = r2(off(off(mid, NORTH_YAW, d), IN_YAW, 0.55 if side > 0 else -0.55))     # behind the bench, away from the table
            slots.append(s)
    return place("P-WFAIR-TABLE", "wfair_table", at, NORTH_YAW, slots)


# --- the game's file ---------------------------------------------------------------------------------------------

def funfair_doc(old_rides):
    props = []

    def prop(kind, at, yaw, **kw):
        it = OD([("kind", kind), ("at", r2(at)), ("yaw", yaw360(yaw))])
        it.update(kw)
        props.append(it)
    for n, (tag, a) in enumerate(STALLS):
        prop("tent", W(a, STALL_I), IN_YAW, style=tag, variant=n)
    prop("cash_booth", W(*CASH), SEA_YAW)
    prop("poster", off(W(*CASH), SEA_YAW, 0.9, -2.3), SEA_YAW)
    prop("cans_booth", W(*CANS), SEA_YAW)
    prop("organ", W(*ORGAN), SEA_YAW)
    prop("luck_booth", W(*LUCK), SEA_YAW)
    prop("rings_booth", W(*RINGS), IN_YAW)
    prop("bench_table", W(*TABLE), IN_YAW)
    prop("photo_board", W(*PHOTO), PHOTO_FACE)
    prop("ride_hut", off(W(*CHAIN_AT), SEA_YAW, 6.0, 4.3), SEA_YAW, variant=0)
    prop("ride_hut", off(W(*BOATS_AT), SEA_YAW, 5.0, -5.0), SEA_YAW, variant=1)
    for a in ARCH_A:
        prop("arch", W(a, LANE_I), NORTH_YAW, text="wfair.arch")
    poles = []
    for a in POLE_A:
        for i in POLE_I:
            poles.append((a, i))
            prop("pole", W(a, i), 0.0)
    # the garlands: along both rows from pole to pole, and across the lane at every pair
    garlands = []

    def string(p, q, sag, step=0.55):
        garlands.append(OD([("from", r2(p)), ("to", r2(q)), ("sag", sag), ("step", step)]))
    for i in POLE_I:
        for a0, a1 in zip(POLE_A, POLE_A[1:]):
            string(W(a0, i, POLE_H), W(a1, i, POLE_H), round(0.035 * (a1 - a0) + 0.2, 2))
    for a in POLE_A:
        string(W(a, POLE_I[0], POLE_H), W(a, POLE_I[1], POLE_H), 0.45, 0.45)
    # zigzags over the lane between the pairs (every second span, so the sky stays in sight)
    for n, (a0, a1) in enumerate(zip(POLE_A[1:-1], POLE_A[2:-1])):
        if n % 2 == 0:
            string(W(a0, POLE_I[0], POLE_H), W(a1, POLE_I[1], POLE_H), 0.9)
        else:
            string(W(a0, POLE_I[1], POLE_H), W(a1, POLE_I[0], POLE_H), 0.9)
    # six warm lights (shadowless; the town's lamp budget is the city's): one before each tent's counter, where the queue
    # stands and the goods are, and one before the cash booth at the lane's south end, which no other pool reaches. (On the
    # lane's middle between the tents they lit the counters from 11 m, at a third of their strength; the bulbs and the
    # booths' own lamps carry the lane between the pools.)
    lights = [OD([("at", r2(W(a, STALL_I + 3.0, 3.3))), ("radius", 12.0)]) for _, a in STALLS]
    lights.append(OD([("at", r2(W(CASH[0], CASH[1] - 2.6, 3.3))), ("radius", 12.0)]))
    # the lane's sounds while it is open (ALyudFunfair's emitters: a loop of the soundscape pool at each point, at gain by
    # day and gain_eve once the bulbs are lit; close: heard only round the stall): the crowd's murmur along the lane's
    # middle, the caramel pan and the floss drum at their counters (WATCH)
    emitters = [OD([("loop", "wfair_crowd"), ("at", r2(W(a, LANE_I, 1.6))), ("gain", 0.4), ("gain_eve", 0.65)]) for a in (-40.0, 0.0, 40.0)]
    for tag, loop, gain in (("apple", "wfair_sizzle", 0.55), ("cotton", "wfair_floss", 0.45)):
        a = dict(STALLS)[tag]
        fwd, left, z = WATCH[tag]
        emitters.append(OD([("loop", loop), ("at", r2(off(W(a, STALL_I), IN_YAW, fwd, left, z))), ("gain", gain), ("gain_eve", gain), ("close", True)]))
    c_chain, _ = chain_seats()
    c_boats, _ = boat_seats()
    car = next(r for r in old_rides if r["kind"] == "carousel")
    whl = next(r for r in old_rides if r["kind"] == "wheel")

    def ride(rid, kind, at, yaw, plc, thing, gate, when, ticket, spec):
        d = OD([("id", rid), ("kind", kind), ("at", r2(at)), ("yaw", yaw360(yaw)), ("place", plc), ("thing", thing), ("gate", r2(gate)),
                ("when", when), ("ticket", ticket)])
        d.update(spec)
        return d
    rides = [
        ride("chain", "chain", c_chain, SEA_YAW, "P-WFAIR-CHAIN", "P-WFAIR-CHAIN/chain_gate", chain_gate(), "wfair_open", "fair_ticket", CHAIN),
        ride("boats", "boats", c_boats, SEA_YAW, "P-WFAIR-BOATS", "P-WFAIR-BOATS/boats_gate", boats_gate(), "wfair_open", "fair_ticket", BOATS),
        ride("carousel", "carousel", car["at"], car["yaw"], "P-RIDE-CAROUSEL", "P-FAIR/fair_carousel", carousel_gate(car), "fair_rides", "", CAROUSEL),
        ride("wheel", "wheel", whl["at"], whl["yaw"], "P-RIDE-WHEEL", "P-RIDE-WHEEL/wheel_gate", wheel_gate(whl), "fair_rides", "", WHEEL),
    ]
    return OD([("_doc", "Written by tools/town/weekend_fair.py (docs/weekend_fair.md): do not edit by hand. The weekend fair on the "
                        "promenade: props (CityKitFair meshes; shown while wfair_out), rides (ALyudFunfairRides and the old fair's "
                        "ALyudFairRides: cycle = [run, stand, offset] game seconds, the seats' geometry in metres; the town's seats in "
                        "PeopleData/town_places.json are made from the same numbers), garlands (catenaries of bulbs: from, to, sag m, a "
                        "bulb every step m), lights (warm lights at dusk), music (the organ's loop, its evening tune loop_eve), emitters (the lane's loops while open: "
                        "the crowd, the caramel pan, the floss drum; gain by day, gain_eve in the evening, close: a stall's "
                        "small reach), fireworks (Sunday's closing firework: its condition, where the "
                        "watchers stand on the kerb, the gathering's place and pull, the lane's box in the frame's a and i for the stamp). Unreal metres, yaw Unreal degrees."),
               ("version", 1), ("when", "wfair_out"), ("open", "wfair_open"), ("evening", "wfair_eve"),
               ("frame", OD([("kerb", [K0[0], K0[1], Z]), ("sea_yaw", SEA_YAW), ("lane", LANE_I)])),
               ("props", props), ("rides", rides), ("garlands", garlands), ("lights", lights),
               ("music", OD([("at", r2(W(ORGAN[0], ORGAN[1], 1.2))), ("loop", "wfair_organ"), ("loop_eve", "wfair_organ_eve"), ("radius", 55.0)])),
               ("emitters", emitters),

               ("fireworks", OD([("when", "wfair_fireworks"), ("watch", r2(W(*SKY_WATCH))), ("place", "P-WFAIR"), ("pull", SKY_WATCH_PULL),
                                 ("a", list(LANE_BOX[0])), ("i", list(LANE_BOX[1])), ("stamp", "wfair/fireworks")]))]), poles


def chain_gate():
    return W(CHAIN_AT[0], CHAIN_GATE_I)


def boats_gate():
    return W(BOATS_AT[0], 18.6)


def carousel_gate(car):
    # the old fair's lane runs east of the carousel (toward the wall over the promenade): on from that side
    return [car["at"][0] + 5.3, car["at"][1], car["at"][2]]


def wheel_gate(whl):
    # the platform's side away from the frame's legs (the wheel's plane runs along its yaw; on from across it)
    return off(whl["at"], whl["yaw"] - 90.0, 2.4)


# --- the hero's things (tools/city/extra_places.json) -------------------------------------------------------------

def to_local(front, yaw, w):
    a = math.radians(yaw)
    dx, dy = w[0] - front[0], w[1] - front[1]
    return [round(dx * math.sin(a) - dy * math.cos(a), 3), round(-dx * math.cos(a) - dy * math.sin(a), 3)]


def extra(pid, building, front, name_ru, name_en, things, staff=None, stand=None):
    """An extra place at front with its things: (id, kind, world point, rise over the paving, world yaw, props).
    stand: (world point, yaw) where a customer stands and which way they look. The plot is turned so that its street side is
    there (interiors.py puts the place's teleport 1.5 m inside its street entrance, facing into the plot: the plot's yaw - 180),
    so developer mode's city.p_wfair_* points land before the counter, the gate or the bench, not inside the tent or on the
    table. The things' world points and yaws do not depend on the plot's turn."""
    pyaw = round((stand[1] + 180.0) % 360.0, 1) if stand else 0.0
    out = []
    for tid, kind, at, z, wyaw, props in things:
        lx, ly = to_local(front, pyaw, at)
        out.append(OD([("id", tid), ("kind", kind), ("pos", [lx, ly, z]), ("yaw", round((pyaw - wyaw) % 360.0, 1)), ("props", props)]))
    door = [0.0, -1.2]
    if stand:
        sx, sy = to_local(front, pyaw, stand[0])
        door = [sx, round(sy - 1.5, 3)]
    xs = [t["pos"][0] for t in out] + [0.0]
    ys = [t["pos"][1] for t in out] + [0.0]
    x0, x1, y0, y1 = min(xs) - 1.5, max(xs) + 1.5, min(ys) - 1.5, max(ys) + 1.5
    fp = [[round(x0, 2), round(y0, 2)], [round(x1, 2), round(y0, 2)], [round(x1, 2), round(y1, 2)], [round(x0, 2), round(y1, 2)]]
    d = OD([("id", pid), ("kind", "stall" if staff else "yard"), ("building", building), ("front", r2(front)), ("yaw", pyaw), ("w", 3.0), ("d", 3.0),
            ("name_ru", name_ru), ("name_en", name_en)])
    if staff:
        d["staff"] = [[staff, 1, [10, 22], "sat-sun"]]
    d["export"] = OD([("footprint", fp), ("entrances", [OD([("id", "front"), ("pos", [door[0], door[1], 0.0]), ("kind", "street")])]), ("things", out)])
    return d


# the tents where the hero may stand and watch the goods made: (forward, left of the tent's middle, height) of the pan / drum
WATCH = {"apple": (0.72, 0.7, 1.15), "cotton": (0.72, 0.55, 1.15)}
STALL_NAMES = {"apple": ("Карамельные яблоки", "Candy apples"), "cotton": ("Сахарная вата", "Candy floss"), "tea": ("Чай и пончики", "Tea and doughnuts"),
               "sweets": ("Леденцы и орехи", "Sweets and nuts"), "balloon": ("Шары и вертушки", "Balloons and pinwheels")}


def extras(whl):
    out = []
    for tag, a in STALLS:
        at = W(a, STALL_I)
        things = [(tag + "_counter", "counter", off(at, IN_YAW, 0.75), 0.98, IN_YAW, OD([("shop", "wfair_" + tag), ("role", "vendor")]))]
        if tag in WATCH:
            # what is made at the counter (CityKitFair's Tent: the caramel pan, the floss drum), to watch the seller at work
            fwd, left, z = WATCH[tag]
            things.append((tag + "_watch", "machine", off(at, IN_YAW, fwd, left), z, IN_YAW, OD([("what", "wfair_" + tag + "_watch")])))
        out.append(extra("P-WFAIR-" + tag.upper(), "wfair_" + tag, at, STALL_NAMES[tag][0], STALL_NAMES[tag][1], things, "vendor",
                         (off(things[0][2], IN_YAW, STAND), SEA_YAW)))
    at = W(*CASH)
    out.append(extra("P-WFAIR-CASH", "wfair_cash", at, "Касса ярмарки", "The fair's ticket booth", [
        ("cash_window", "counter", off(at, SEA_YAW, 0.75), 1.05, SEA_YAW, OD([("shop", "wfair_tickets"), ("role", "cashier")])),
        ("wfair_poster", "board", off(at, SEA_YAW, 0.95, -2.3), 1.5, SEA_YAW, OD([("topic", "timetable")]))], "cashier",
        (off(at, SEA_YAW, 0.75 + STAND), IN_YAW)))
    at = W(*CANS)
    out.append(extra("P-WFAIR-CANS", "wfair_cans", at, "Жестянки", "Tin can alley", [
        ("cans_shelf", "play", off(at, SEA_YAW, 1.0), 1.0, SEA_YAW, OD([("what", "cans")]))], "barker", (off(at, SEA_YAW, 1.0 + STAND), IN_YAW)))
    at = W(*LUCK)
    out.append(extra("P-WFAIR-LUCK", "wfair_luck", at, "Колесо удачи", "The wheel of luck", [
        ("luck_wheel", "play", off(at, SEA_YAW, 0.9), 1.3, SEA_YAW, OD([("what", "luck")]))], "barker", (off(at, SEA_YAW, 0.9 + STAND), IN_YAW)))
    at = W(*RINGS)
    out.append(extra("P-WFAIR-RINGS", "wfair_rings", at, "Колечки", "Hoopla", [
        ("rings_counter", "play", off(at, IN_YAW, 0.95), 0.98, IN_YAW, OD([("what", "rings")]))], "barker", (off(at, IN_YAW, 0.95 + STAND), SEA_YAW)))
    at = W(*TABLE)
    # the two benches' middles (the hero sits on either and faces across the table)
    out.append(extra("P-WFAIR-TABLE", "wfair_table", at, "Стол у чайной палатки", "The table by the tea tent", [
        ("table_town", "seat", off(at, IN_YAW, 0.62), 0.45, SEA_YAW, OD([("what", "fair_table"), ("height", 0.45)])),
        ("table_sea", "seat", off(at, IN_YAW, -0.62), 0.45, IN_YAW, OD([("what", "fair_table"), ("height", 0.45)]))],
        stand=(off(at, IN_YAW, 0.62 + 0.9), SEA_YAW)))     # behind the town's bench, the table ahead
    at = W(*ORGAN)
    out.append(extra("P-WFAIR-ORGAN", "wfair_organ", at, "Шарманка", "The barrel organ", [
        ("organ_box", "machine", off(at, SEA_YAW, 0.7), 1.0, SEA_YAW, OD([("what", "organ")]))], "organ_grinder",
        (off(at, SEA_YAW, 0.7 + STAND), IN_YAW)))
    g = chain_gate()
    out.append(extra("P-WFAIR-CHAIN", "wfair_chain", g, "Цепочная карусель", "The chain swing", [
        ("chain_gate", "machine", g, 1.0, SEA_YAW, OD([("what", "ride")]))], "ride_operator", (off(g, SEA_YAW, STAND), IN_YAW)))
    g = boats_gate()
    out.append(extra("P-WFAIR-BOATS", "wfair_boats", g, "Качели-лодочки", "The swing boats", [
        ("boats_gate", "machine", g, 1.0, SEA_YAW, OD([("what", "ride")]))], "ride_operator", (off(g, SEA_YAW, STAND), IN_YAW)))
    # the look-out faces the sea, so whoever uses it stands at the kerb with the fair before them (facing the town it put
    # them on the lane looking out to sea, the fair behind their back)
    at = W(*LOOK)
    out.append(extra("P-WFAIR-LOOK", "wfair_look", at, "Огни ярмарки", "The fair's lights", [
        ("wfair_view", "board", at, 1.5, SEA_YAW, OD([("topic", "view")]))], stand=(off(at, SEA_YAW, STAND), IN_YAW)))
    at = W(*PHOTO)
    # the board's painted face: E before it, and a passer-by takes the hero with his own camera, his face in a hole (ULyudPhoto)
    out.append(extra("P-WFAIR-PHOTO", "wfair_photo", at, "Фотостенд «Привет с моря»", "The seaside photo board", [
        ("photo_board", "machine", off(at, PHOTO_FACE, 0.4), 1.2, PHOTO_FACE, OD([("what", "photo_board")]))],
        stand=(off(at, PHOTO_FACE, 0.4 + STAND), PHOTO_FACE + 180.0)))
    g = wheel_gate(whl)
    out.append(extra("P-RIDE-WHEEL", "ride_wheel", g, "Колесо обозрения", "The Ferris wheel", [
        ("wheel_gate", "machine", g, 1.0, whl["yaw"] - 90.0, OD([("what", "ride")]))], stand=(off(g, whl["yaw"] - 90.0, STAND), whl["yaw"] + 90.0)))
    return out


# --- people ------------------------------------------------------------------------------------------------------

# a job picked again after the first town was made (the pick is a hash: a salt gives the next candidate)
PICK_SALT = {"balloon": "2"}


def own_calling(p):
    """Somebody the town already knows by what they do with their days (the beekeeper at the hives on a warm Saturday: a
    like this strong is a role another generator gave): not taken from it for a weekend at the fair."""
    return any(v >= 2.0 for v in (p.get("likes") or {}).values())


def free(p, ages, female, taken):
    if own_calling(p):
        return False
    late = p.get("bed", 23.0) >= 22.4 or p.get("bed", 23.0) < 5.0
    return (p.get("occupation") in FREE_JOBS and not p.get("duties") and not p.get("night_job") and not p.get("street_job")
            and not p.get("band_job") and p.get("stay") is None and p.get("town", 1) and ages[0] <= p["age"] <= ages[1]
            and p.get("wake", 7.5) <= 9.2 and late and p["key"] not in taken and (female is None or bool(p.get("female")) == female))


def later_rows():
    """The rows of the generators that run after the town's add-ons and keep theirs at the list's end (the sailing school)."""
    sys.path.insert(0, os.path.join(ROOT, "tools", "sailing"))
    try:
        import sailing_people as SP
        return list(SP.ACT_IDS)
    except Exception:
        return []


def put_rows(text):
    lines = text.split("\n")
    have = {a: next((i for i, l in enumerate(lines) if '"id": "%s"' % a in l), -1) for a in ACT_IDS}
    if all(i >= 0 for i in have.values()):
        for a, r in zip(ACT_IDS, ACTIVITIES_ROWS):
            comma = "," if lines[have[a]].rstrip().endswith(",") else ""
            lines[have[a]] = "    " + r + comma
    else:
        lines = [l for l in lines if not any('"id": "%s"' % x in l for x in ACT_IDS)]
        rows = ["    " + r + "," for r in ACTIVITIES_ROWS]
        later = later_rows()
        at = next((i for i, l in enumerate(lines) if any('"id": "%s"' % x in l for x in later)), None)
        if at is not None:
            lines[at:at] = rows
        else:
            end = max(i for i, l in enumerate(lines) if l.strip() == "]")
            last = max(i for i in range(end) if lines[i].strip())
            if not lines[last].rstrip().endswith(","):
                lines[last] = lines[last].rstrip() + ","
            rows[-1] = rows[-1][:-1]
            lines[last + 1:end] = rows
    out = "\n".join(lines)
    json.loads(out)
    return out


def manners_text():
    """manners.json with the crew's rows (marked "from": "weekend_fair") just before the ship's block (tools/ship/cruise_people.py
    puts its own before the reactions at the end), so that each generator leaves the other's rows where they are."""
    lines = [l for l in open(MANNERS, encoding="utf-8").read().split("\n") if MANNER_MARK not in l]
    at = next((i for i, l in enumerate(lines) if '"from": "cruise_people"' in l), None)
    if at is None:
        at = next(i for i, l in enumerate(lines) if '"id": "wave", "react": 1' in l)
        while at > 0 and not lines[at - 1].strip():
            at -= 1
    lines[at:at] = ["    " + r[:-1] + MANNER_MARK + "," for r in MANNER_ROWS]
    text = "\n".join(lines)
    json.loads(text)
    return text


def check_clear(doc, pub, places):
    """Nothing of the fair on a lamp, a tree, a bench or a bin of the promenade, and no tent on a stroll path."""
    solid = [(p["at"][0], p["at"][1], 2.2 if p["kind"] == "tree_grate" else 0.9) for p in pub["props"]
             if p["kind"] in ("lamp", "tree_grate", "bench_promenade", "bin", "flowerbed") and abs(p["at"][1] - K0[1]) < 110]
    size = {"tent": 2.0, "cash_booth": 1.3, "cans_booth": 1.7, "organ": 1.0, "luck_booth": 1.5, "rings_booth": 1.7, "bench_table": 1.2, "ride_hut": 0.9,
            "pole": 0.2, "arch": 0.3, "poster": 0.6, "photo_board": 1.2}
    for it in doc["props"]:
        for x, y, r in solid:
            if math.hypot(it["at"][0] - x, it["at"][1] - y) < r + size[it["kind"]]:
                sys.exit("weekend_fair: the %s at %s stands on a promenade prop at %.1f, %.1f" % (it["kind"], it["at"], x, y))
    for rd, reach in ((doc["rides"][0], 6.2), (doc["rides"][1], 4.6)):
        for x, y, r in solid:
            if math.hypot(rd["at"][0] - x, rd["at"][1] - y) < r + reach:
                sys.exit("weekend_fair: the %s reaches a promenade prop at %.1f, %.1f" % (rd["id"], x, y))
    # the town's plots (kiosks, the lifeguards' towers, buildings): a square of the footprint's longer side about the plot's
    # middle, turned by its yaw (Unreal metres in "ue"; which of w and d runs along the yaw differs between kinds)
    plan = TA.load(os.path.join(CONTENT, "City", "city_plan.json"))
    plots = [(q["ue"][0] / 100.0, q["ue"][1] / 100.0, 0.5 * max(q.get("w", 4), q.get("d", 4)), q.get("yaw", 0.0), q["id"]) for q in plan["plots"]
             if q.get("ue") and abs(q["ue"][1] / 100.0 - K0[1]) < 160]

    def outside(at, x, y, half, yaw):
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        dx, dy = at[0] - x, at[1] - y
        u, v = abs(dx * c + dy * s) - half, abs(-dx * s + dy * c) - half
        return math.hypot(max(u, 0.0), max(v, 0.0)) if max(u, v) > 0 else min(u, v)
    things = [(it["at"], size[it["kind"]], it["kind"]) for it in doc["props"]] + [(rd["at"], reach, rd["id"]) for rd, reach in
                                                                                  ((doc["rides"][0], 6.6), (doc["rides"][1], 4.6))]
    for at, r0, what in things:
        for x, y, half, yaw, pid in plots:
            if outside(at, x, y, half, yaw) < r0:
                sys.exit("weekend_fair: the %s at %.1f, %.1f stands on the plot %s" % (what, at[0], at[1], pid))
    return [(x, y) for x, y, _ in solid] + [(it["at"][0], it["at"][1]) for it in doc["props"] if it["kind"] in ("pole", "poster", "ride_hut", "bench_table", "photo_board")]


def build():
    out = {}
    pub = TA.load(PUBLIC)
    doc, _poles = funfair_doc(pub["rides"])
    pd = TA.load(TA.PLACES)
    taken_xy = check_clear(doc, pub, pd["places"])
    out[FUNFAIR] = TA.dump(doc)
    car = next(r for r in pub["rides"] if r["kind"] == "carousel")
    whl = next(r for r in pub["rides"] if r["kind"] == "wheel")

    new = [lane_place(taken_xy)]
    for tag, a in STALLS:
        new.append(counter_place("P-WFAIR-" + tag.upper(), "wfair_stall", W(a, STALL_I), IN_YAW, "vendor"))
    new.append(counter_place("P-WFAIR-CASH", "wfair_cash", W(*CASH), SEA_YAW, "cashier", back=0.2, first=1.7))
    for pid, at, face in (("P-WFAIR-CANS", CANS, SEA_YAW), ("P-WFAIR-LUCK", LUCK, SEA_YAW), ("P-WFAIR-RINGS", RINGS, IN_YAW)):
        c = W(*at)
        new.append(place(pid, "wfair_game", c, face, [slot("staff", off(c, face, 0.5, 1.5), face - 35.0, tag="barker"),
                                                     slot("game_spot", off(c, face, 1.9, -0.7), face + 180.0), slot("game_spot", off(c, face, 2.1, -1.5), face + 180.0)], ["barker"]))
    c = W(*ORGAN)
    listen = [slot("listen_spot", off(c, SEA_YAW + d, 3.3 + 0.5 * (n % 2)), SEA_YAW + d + 180.0) for n, d in enumerate((-50.0, -30.0, -10.0, 10.0, 30.0, 50.0))]
    listen = [s for s in listen if min(math.hypot(s["pos"][0] - q[0], s["pos"][1] - q[1]) for q in taken_xy) >= 0.8]
    new.append(place("P-WFAIR-ORGAN", "wfair_organ", c, SEA_YAW, [slot("staff", off(c, SEA_YAW, 0.45, 0.95), SEA_YAW - 20.0, tag="organ_grinder")] + listen, ["organ_grinder"]))
    cc, cs = chain_seats()
    # seat 1, the chair next to the hero's, is a friend's who came with him
    new.append(ride_place("P-WFAIR-CHAIN", "wfair_chain", cc, cs, chain_gate(), CHAIN["seat_h"], (off(cc, SEA_YAW, 6.0, 3.2), IN_YAW + 60.0), friend=1))
    bc, bs = boat_seats()
    # boat 0 is the hero's (both its seats; the one across from him, seat 1, a friend's who came with him): the town takes boats 1 and 2
    new.append(ride_place("P-WFAIR-BOATS", "wfair_boats", bc, bs, boats_gate(), BOATS["seat_h"], (off(bc, SEA_YAW, 5.0, -3.9), IN_YAW - 60.0), first=2, friend=1))
    # the photo board: two behind it with their faces in the holes, two before it with a camera (one activity, wfair_pose)
    c = W(*PHOTO)
    new.append(place("P-WFAIR-PHOTO", "wfair_photo", c, PHOTO_FACE, [slot("pose_spot", off(c, PHOTO_FACE, -PHOTO_BEHIND, y), PHOTO_FACE) for y in PHOTO_HOLES]
                     + [slot("photo_spot", off(c, PHOTO_FACE, PHOTO_LENS, y), PHOTO_FACE + 180.0) for y in (-0.7, 0.7)]))
    new.append(table_place())
    new.append(ride_place("P-RIDE-CAROUSEL", "fair_carousel", car["at"], carousel_seats(car), carousel_gate(car), CAROUSEL["seat_h"]))
    new.append(ride_place("P-RIDE-WHEEL", "fair_wheel", whl["at"], wheel_seats(whl), wheel_gate(whl), WHEEL["seat_h"]))
    assert [p["id"] for p in new] == PLACE_IDS, [p["id"] for p in new]
    fresh = {p["id"]: p for p in new}
    had = [p["id"] for p in pd["places"]]
    if all(i in had for i in PLACE_IDS):
        pd["places"] = [fresh.get(p["id"], p) for p in pd["places"]]
    else:
        pd["places"] = [p for p in pd["places"] if p["id"] not in PLACE_IDS] + new
    out[TA.PLACES] = TA.dump(pd)
    out[TA.ACTIVITIES] = put_rows(open(TA.ACTIVITIES, encoding="utf-8").read())
    out[MANNERS] = manners_text()

    fd = TA.load(TA.FOLK)
    people = fd["people"]
    had_job = {}
    for p in people:
        if p.get("wfair_job"):
            p["duties"] = [d for d in p.get("duties", []) if d.get("activity") not in ACT_IDS]
            if own_calling(p):
                p.pop("wfair_job")      # (picked before the rule: the job goes to somebody else)
                continue
            had_job[p["wfair_job"]] = p
    taken = {p["key"] for p in had_job.values()}
    crew = OD()
    for job, plc, role, ages, female in JOBS:
        p = had_job.get(job)
        if p is None:
            fit = [q for q in people if free(q, ages, female, taken)]
            if not fit:
                sys.exit("weekend_fair: nobody free for the %s job" % job)
            p = sorted(fit, key=lambda q: zlib.crc32(("wfair" + PICK_SALT.get(job, "") + job + q["key"]).encode()))[0]
        taken.add(p["key"])
        crew[job] = p
        p["wfair_job"] = job
        mine = [OD([("activity", "wfair_set_up"), ("place", plc), ("role", role), ("hours", list(SETUP[0])), ("days", list(SETUP[1]))])]
        mine += [OD([("activity", "wfair_vend"), ("place", plc), ("role", role), ("hours", list(h)), ("days", list(d))]) for h, d in SHIFTS]
        p["duties"] = mine + p.get("duties", [])
    for job, p in had_job.items():
        if job not in crew:
            p.pop("wfair_job", None)
    out[TA.FOLK] = TA.dump(fd)
    for lang in ("ru", "en", "ja"):
        sd = TA.load(TA.STRINGS % lang)
        for job, p in crew.items():
            sd["npc.%s.role" % p["key"]] = ROLE[job][lang][1 if p.get("female") else 0]
        out[TA.STRINGS % lang] = TA.dump(sd)

    ex = TA.load(EXTRA)
    mine = extras(whl)
    assert [e["id"] for e in mine] == EXTRA_IDS
    have = [e["id"] for e in ex["places"]]
    if all(i in have for i in EXTRA_IDS):
        fresh = {e["id"]: e for e in mine}
        ex["places"] = [fresh.get(e["id"], e) for e in ex["places"]]
    else:
        rest = [e for e in ex["places"] if e["id"] not in EXTRA_IDS]
        # before town_promenade.py's and street_life.py's blocks (each puts its own after whatever stands before them)
        at = next((i for i, e in enumerate(rest) if e["id"].startswith(("P-PROM-", "P-STREET-"))), len(rest))
        ex["places"] = rest[:at] + mine + rest[at:]
    out[EXTRA] = json.dumps(ex, ensure_ascii=False, indent=1) + "\n"

    # Dev.Tp reads map metres (ULyudQuests::Frame: Unreal y = map y + the portal's face_y), the fair is built in Unreal metres
    face_y = pub.get("face_y", 7.9)

    def tp(i, at, yaw, time=None):
        t = OD([("id", "wfair." + i), ("group", "wfair"), ("name", "dev.tp.wfair." + i), ("x", round(at[0], 1)), ("y", round(at[1] - face_y, 1)),
                ("yaw", yaw360(yaw))])
        if time:
            t["time"] = time
        return t
    out[TELEPORTS] = TA.dump(OD([("teleports", [
        tp("lane", W(-62.0, LANE_I), NORTH_YAW, "12:00"),
        tp("evening", W(60.0, LANE_I), NORTH_YAW + 180.0, "20:30"),
        tp("apples", W(STALLS[0][1] + 1.5, 13.6), SEA_YAW, "12:00"),
        tp("cash", W(CASH[0] + 1.5, 16.2), IN_YAW, "12:00"),
        tp("rings", W(RINGS[0] + 1.5, 13.4), SEA_YAW, "12:00"),
        tp("table", W(TABLE[0] - 2.5, 12.0), SEA_YAW, "12:00"),
        tp("chain", W(CHAIN_AT[0] + 2.0, CHAIN_GATE_I - 1.7), IN_YAW, "12:00"),
        tp("boats", W(BOATS_AT[0] + 2.0, 16.6), IN_YAW, "12:00"),
        tp("organ", W(ORGAN[0], 16.0), IN_YAW, "18:00"),
        tp("photo", off(W(*PHOTO), PHOTO_FACE, PHOTO_LENS + 1.0), PHOTO_FACE + 180.0, "12:00"),
        tp("fireworks", W(SKY_WATCH[0] + 3.0, SKY_WATCH[1]), SEA_YAW, "20:44"),
        tp("carousel", [car["at"][0] + 7.0, car["at"][1]], 180.0, "12:00"),
        tp("wheel", off(whl["at"], whl["yaw"] - 90.0, 5.0), whl["yaw"] + 90.0, "12:00"),
    ])]))
    return out, new, crew


def main():
    out, new, crew = build()
    stale = [p for p, t in out.items() if not os.path.exists(p) or open(p, encoding="utf-8").read() != t]
    if "--check" in sys.argv:
        for p in stale:
            print("weekend_fair: %s is not up to date (python3 tools/town/weekend_fair.py)" % os.path.relpath(p, ROOT))
        sys.exit(1 if stale else 0)
    for p in stale:
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "w", encoding="utf-8") as f:
            f.write(out[p])
        print("wrote", os.path.relpath(p, ROOT))
    print("weekend fair: %d places, %d slots; the crew %s" % (len(new), sum(len(p["slots"]) for p in new),
                                                               ", ".join("%s %s" % (j, p["key"]) for j, p in crew.items())))


if __name__ == "__main__":
    main()
