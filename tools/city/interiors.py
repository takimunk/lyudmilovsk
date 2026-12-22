#!/usr/bin/env python3
"""Town interiors: what every thing in every building does (docs/city_interiors.md, section 2).

Reads the plan (Content/City/city_plan.json), every building export (blender/export/city/<type>[__<plot>].json: its
`things`, or while a building declares none, things derived from its `spots`), the content tables
tools/city/content/*.json and the strings tools/city/content/strings/*.json, and writes:

    unreal/Lyudmilovsk/Content/City/interiors.json            things (world terms), acts, shops
    unreal/Lyudmilovsk/Content/Dev/teleports/interiors.json   developer-mode teleports into every enterable building
    unreal/Lyudmilovsk/Content/Localization/city/strings_<lang>.json
    unreal/Lyudmilovsk/Content/UI/quests.json                 the side quests of every content file's "quests" section
                                                              (quests.json first, then the others by name: quests_*.json,
                                                              x_*.json...) merged in (the other quests are kept byte for byte)

    python3 tools/city/interiors.py            write everything
    python3 tools/city/interiors.py --check    write nothing; fail on broken content; print a per-plot summary

Stdlib only, deterministic.
"""
import collections
import fnmatch
import glob
import json
import math
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
CONTENT = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content")
PLAN = os.path.join(CONTENT, "City", "city_plan.json")
EXPORTS = os.path.join(ROOT, "blender", "export", "city")
SRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "content")
INVENTORY_CPP = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source", "Lyudmilovsk", "Private", "LyudInventory.cpp")
# the soundscape's pools (ULyudSoundscapeSubsystem::LoadSounds: /Game/Audio/<Group>/S_<id>_<nn>): the sound ids that can play
SOUNDSCAPE_CPP = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source", "Lyudmilovsk", "Private", "Audio", "LyudSoundscape.cpp")
AUDIO_CONTENT = os.path.join(CONTENT, "Audio")
AUDIO_FILES = os.path.join(ROOT, "audio", "sfx")
OUT_THINGS = os.path.join(CONTENT, "City", "interiors.json")
OUT_TELEPORTS = os.path.join(CONTENT, "Dev", "teleports", "interiors.json")
OUT_CUPS = os.path.join(CONTENT, "City", "tournaments.json")
OUT_STRINGS = os.path.join(CONTENT, "Localization", "city")
QUESTS = os.path.join(CONTENT, "UI", "quests.json")
MAP = os.path.join(CONTENT, "UI", "map.json")
# the residents (FPersonInfo::Key of the people sim: the hand-made people and the townsfolk) a quest's photo may be of
PEOPLE_FILES = (os.path.join(CONTENT, "PeopleData", "people.json"), os.path.join(CONTENT, "PeopleData", "townsfolk.json"))
# what a quest's `photo <target>` may be besides a map place: the dog Maru, a resident's key (photo_subjects)
PHOTO_ANIMALS = ("maru",)
# the weekend fair's sights a sharp frame tells of (ULyudPhoto::TellPlaces, ALyudFunfair::PhotoSights; docs/weekend_fair.md
# "Photographs"): the lit lane in the evening, the chain swing running, a swing boat at the top, a face in the photo board
PHOTO_FAIR = ("wfair_lights", "wfair_chain", "wfair_boats", "wfair_board")
FESTIVALS = os.path.join(CONTENT, "PeopleData", "festivals.json")
RUMOURS = os.path.join(CONTENT, "PeopleData", "rumours.json")   # the talk of the town's kinds (tools/rumours/rumours.py)
LANGS = ("ru", "en", "ja")

KINDS = ("seat", "bed", "shelf", "board", "counter", "machine", "play", "sport", "craft", "screen", "take", "door")
# a derived thing's look point over the spot's floor point (m) and whether it faces its user (object yaw = user yaw + 180)
KIND_LOOK = {"seat": (0.45, False), "bed": (0.5, False), "shelf": (1.3, True), "board": (1.5, True), "counter": (1.0, True),
             "machine": (1.1, True), "play": (0.8, True), "sport": (1.0, True), "craft": (0.9, True), "screen": (1.6, True),
             "take": (0.8, True), "door": (1.2, True)}
# the kinds whose floor estimate (thing_floor) is trusted to mark an upper storey for its teleport (not wall-mounted things)
STOREY_KINDS = {"seat", "bed", "counter", "shelf", "craft", "play"}
# spots that become things by themselves while a building declares none (the rest only when a content rule gives them a kind)
SPOT_KIND = {"seat": "seat", "bench": "seat", "counter": "counter", "table": "seat", "view": "board"}
# staff who sell over a counter, best first (a derived counter gets the plot's first of them)
SELLING = ("seller", "cashier", "barista", "waiter", "bartender", "bookseller", "fishmonger", "baker", "librarian", "receptionist",
           "clerk", "vendor", "renter", "repairman", "barber", "photographer", "nurse", "caretaker", "master", "cook",
           "lighthouse_keeper", "lifeguard", "guard")
# staff whose hours do not open a building to the public
SERVICE = ("cleaner", "janitor", "guard")
DAYS = ("mon", "tue", "wed", "thu", "fri", "sat", "sun")
PUBLIC_KINDS_SKIP = ("residential", "square", "park", "pool")
# places that are walked outdoors first (the pier and its lighthouse tower: the deck is the place, the tower a room on it):
# their teleport is OUTSIDE_TP_M metres out in front of the street door, facing it, not inside it
OUTSIDE_TP_KINDS = ("pier",)
OUTSIDE_TP_M = 2.5
# kinds out at sea with no street door (the cruise's motor ship, the Far Light's rock): their teleport stands aboard
AFLOAT_KINDS = ("ship",)
QUEST_EVENTS = ("do", "win", "visit", "get", "use", "have", "wear", "reach", "talk", "bird", "walk", "leave_computer", "ask",
               "round_start", "round_done", "photo")  # round_*: the bicycle rounds (ULyudRounds, docs/rounds.md); photo: the film camera
# (photo <map place | maru | resident key>: a sharp developed frame taken there, or of the dog, or of that resident)
# the telescopes' own quest event (ULyudTelescope, docs/telescopes.md): observe <sight> | jupiter_night
QUEST_EVENTS += ("observe",)
# bring <item>@<resident key>: the item handed to a resident in a talk (docs/town_talk.md; the open wall flats' errands)
QUEST_EVENTS += ("bring",)
# the motor ship's cruise (ULyudCruise, docs/ship.md): cruise_event aboard | ashore | overboard | <programme event id> (it began
# while the hero is aboard: cruise_event concert1, cruise_event isl_birds...)
QUEST_EVENTS += ("cruise_event",)
# the kites' (ULyudKiteFlying, docs/kites.md): kite flown | high | loop | eight | low_pass | landed | helper_launch | rescue
QUEST_EVENTS += ("kite",)
# the yacht school's quest event (ULyudSailing, docs/yacht_school.md): sail <join | lesson <id> | rank <id> | certificate | ...>
QUEST_EVENTS += ("sail",)
ACT_FIELDS = ("prompt", "minutes", "price", "lines", "pose", "sound", "event", "target", "give", "daily", "needs_staff",
              "needs_item", "fade", "shop", "screen", "until", "title", "any_hour", "rotate", "collect", "closed", "game", "read",
              "sleep", "topics", "to", "floors", "oneway", "stay", "needs_stay", "no_stay", "open",
              "window", "proc", "flag", "no_flag")
# named waits an act's "until" may give instead of an hour: the act lasts to what the game says (docs/ship.md: the cruise's
# next programme event, ULyudCruise -> ULyudCityThings::SetWaitMinutes); with none set the act's own minutes pass
UNTIL_NAMES = ("cruise_event",)
# screens of other systems an act may open instead of its page ("open"; ULyudCityThings::OnOpen): the library's classics, the
# photo studio's counter service, the darkroom where the hero develops his own film, the photo club's monthly contest (its
# table: hand a print in, hear the result) and the wall of its winners (Private/Photo/LyudPhoto.cpp, docs/photo.md), the
# weekend fair's photo board, where a passer-by takes the hero with his own camera (photo_pose, docs/weekend_fair.md)
OPEN_SCREENS = ("books", "piano", "photo_lab", "photo_darkroom", "photo_contest", "photo_wall", "photo_pose",
                "poker")   # the ship's card table (ULyudShipPoker, docs/ship.md "Poker")
# the beach's own quest event (ULyudBeach, docs/beach.md): beach shell | amber | skip3 | skip5 | skip_record | castle | swim ...
QUEST_EVENTS += ("beach",)
# the kitchen (ULyudKitchen, docs/kitchen.md): a hot plate opens its recipes; its quest event: cook dish | ukha | fried_potatoes | fried_fish | salad | jam
OPEN_SCREENS += ("cook",)
# the hero's room (docs/hero_room.md): his guitar in the corner (ULyudInstruments) and his books on the shelf (ULyudBookScreen: the
# books he has on loan, or a word that there are none)
OPEN_SCREENS += ("guitar", "books_home")
QUEST_EVENTS += ("cook",)
# a stamp of a collection given (ULyudCityThings::GiveStamp tells the quests stamp <set/piece>; docs/promenade.md: the band's whole
# programme, the lighthouse coming on)
QUEST_EVENTS += ("stamp",)
# the bird feeder (UBirdFeederSubsystem::Fill, ULyudQuestDirector): feeder_fill_at <feed>@<map place the hero stands in>,
# feeder_visit <Species | *> (a bird came down onto a feeder within 60 m of the hero); x_place_quests.json's alley_feeder
QUEST_EVENTS += ("feeder_fill_at", "feeder_visit")
# a line's conditions (docs/city_interiors.md "Lines by the day and the hour"): hours [from, to), weekdays, a calendar date or
# range ("MM-DD" or ["MM-DD", "MM-DD"], wrapping the year), days since the game began (after N), every [n, r] game days
# festival ("any", "none", an id of PeopleData/festivals.json or a list of ids), weather (a word of WEATHER or a list: any of
# them), have ("set/piece"), count (["set", n]); "collect" ("set/piece") is no condition: the stamp the line gives when shown
# them), have ("set/piece"), count (["set", n]), read (a text read to its end), did (an act's target the hero has done), heard
# (a staff talk topic asked about), rumour (a kind of the talk of the town about the hero going round now, "any", "!kind":
# docs/town_rumours.md)
LINE_CONDS = ("h", "d", "date", "after", "before", "once", "every", "festival", "weather", "have", "count", "collect", "read", "did",
              "heard", "pay", "stay", "rumour", "flag", "quest")
# "quest": where a quest is (ULyudQuests): "<quest>" on, "<quest>.<stage>" on at that stage, "<quest>.done" finished; "!...": not
# so. A topic whose asking moves a quest on (an "ask" objective) names the stage it moves, so that a stamp or a flag got before
# the quest began does not offer it at another stage (docs/city_interiors.md "Lines by the day and the hour").
# "flag": a flag of the game ("name": set, "!name": not set) or a list of them (all must hold): docs/city_interiors.md "Flags".
# The cruise sets cruise_* (docs/ship.md); a flag nobody sets is off.
FLAG_RE = r"^!?[a-z][a-z0-9_]*$"


def flag_ok(v):
    """Is v a "flag" value: a name, "!name", or a non-empty list of them?"""
    names = v if isinstance(v, list) else [v]
    return bool(names) and all(isinstance(n, str) and re.match(FLAG_RE, n) for n in names)
WEATHER = ("rain", "snow", "fog", "cold", "warm", "clear", "wet", "dry")
# the content sections a content file may have
SECTIONS = ("acts", "shops", "rules", "defaults", "defaults_by_plot_kind", "quests", "collections", "closed_by", "regulars",
            "texts", "topics", "topic_sets", "tones", "tone_by", "sound_alias", "stays", "tournaments", "rewards", "dev_points", "places", "piece_names",
            "after")
# "after": {"<quest id>": [{"act": "<act id>" | "topic": "<topic id>", "k": "<line key>", "once": true?}]}: what the town
# remembers of a finished quest (docs/city_interiors.md "After a quest"): each line is put at the end of that act's (or staff
# topic's) lines with the condition "quest": "<quest id>.done", so a thing of the quest's place shows it once the quest is done
# what a complete collection gives (docs/city_interiors.md "A complete set pays"): a reward's fields
REWARD_FIELDS = ("name", "note", "pay", "item", "count", "item_from", "like", "free", "days")
# the staff talk (docs/city_interiors.md "Staff talk"): a topic's fields besides its line conditions (when it is offered)
# the hero's look (ULyudLook, docs/look.md): the barber's chair, the clothes rail and the fitting room open its pages
OPEN_SCREENS += ("barber", "clothes", "fitting")
TOPIC_FIELDS = ("id", "k", "lines", "once", "gives", "everywhere")
MAX_TOPICS = 8
# room tones (docs/city_interiors.md "Room tones")
TONE_FIELDS = ("loop", "volume", "shots", "every", "shot_volume", "closed", "weather", "night", "night_hours", "windows", "floor", "about")
# what the hero's steps sound on in a room of the tone (ULyudSoundscapeSubsystem::SetIndoorFloor; no floor: linoleum)
TONE_FLOORS = ("wood", "tile", "lino", "carpet")
# the reading view (docs/city_interiors.md "The reading page"): what a text is, how long a page takes, the kinds a reading act is for
TEXT_KINDS = ("book", "notice", "ledger", "newspaper")
TEXT_FIELDS = ("title", "kind", "minutes", "pages", "collect", "gen")
# texts the game sets itself each day (docs/town_paper.md): their pages are only shown while the game cannot set them
TEXT_GENS = ("town_paper", "paper_archive")
# ... and the prefixes of the pages other systems set: a tournament's bracket (cup:<id>), the yacht school's timetable and
# results sheets (sail:timetable, sail:results: ULyudSailing, docs/yacht_school.md part G), the regulars found at a plot
# (regulars:<plot>: ULyudCityThings::RegularsPages)
TEXT_GEN_PREFIXES = ("cup:", "sail:", "regulars:")
READ_THING_KINDS = ("shelf", "board", "seat", "take")
ROTATE = ("use", "daily")
# a seat's or bed's surface over its own floor (m): a bigger "height" was measured from the building's base
SEAT_HEIGHT = (0.05, 1.2)
SEAT_USUAL = {"seat": 0.45, "bed": 0.5}
# a sitting thing that is not a seat gets the nearest seat spot of its building (its "seat"): within this across (m), the thing
# this much over or under the spot's floor (m), and no seat thing within SEAT_SPOT_TAKEN (m) of the spot (that one is used)
SEAT_SPOT_RADIUS = 1.6
SEAT_SPOT_DZ = (-0.5, 1.5)
SEAT_SPOT_TAKEN = 0.5
MAIN_STRINGS = os.path.join(CONTENT, "Localization", "strings_ru.json")
# the townsfolk's names (npc.<key>.name, written by the town tools; merged by the game at load): a regular may be a resident
TOWN_STRINGS = os.path.join(CONTENT, "Localization", "town", "strings_ru.json")
MIN_GAP = 0.3
# rooms that stand on no plot of the plan (the hero's room in the club, docs/hero_room.md): [{"id", "kind", "building", "front"
# (Unreal metres), "yaw", "name_ru", "name_en"}]; their things, acts and teleports are made like a plot's
EXTRA_PLACES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "extra_places.json")
# the places of the hero's room are his own screen too (Private/Home/LyudHeroRoom.cpp); kept apart from the list above
# so that the two do not collide in merges
OPEN_SCREENS += ("home",)
# the fair's rides (ULyudFunfairSubsystem, docs/weekend_fair.md): a ride's gate seats the hero while the ride stands (the ticket or
# the fare is taken then, not by the act), a whole go gives the stamp wfair/<ride>
OPEN_SCREENS += ("ride",)
UNIT_TYPE = "promenade_unit"   # the promenade units' rooms (exports promenade_unit__<variant>.json)
FLAT_TYPE = "wall_flat"        # the open wall flats' rooms (exports wall_flat__<variant>.json, docs/wall_flats.md)
FOOTPRINT_SLACK = 3.0

errors = []
warnings = []
SOURCE_ONLY_NAMES = set()  # string keys whose words are copied into dev.tp.* (dev_points names, promenade trade names): the keys themselves ship only if something else uses them
RULES_USED = set()  # the id rules (<plot|type>/<id glob>) that matched a thing: --check fails on the others
FESTIVAL_IDS = set()  # PeopleData/festivals.json
STAMPS_USED = []  # (where, "set/piece") every collect of the content (acts, lines, things): checked against the collections
DID_USED = []  # (where, target) every "did" line condition: checked against the acts' targets once they are built
STAY_USED = []  # (where, stay id) every "stay" line condition, act stay and needs_stay: checked against the stays
HEARD_USED = []  # (where, topic id) every "heard" line condition: checked against the topics
QUEST_USED = []  # (where, value) every "quest" line condition: checked against the quests and their stages
ACT_LIFTS = {}  # act id -> {"to"/"floors"/"oneway"} of an act's storey link (docs "Lifts and storey links"), per thing in build_things
MAX_FLOORS = 9
# a shop or a talk that needs a role the plot has no staff at all for (the ground-floor shops of a residential block): it
# runs without staff in these hours (a rule may give its own)
NO_STAFF_HOURS = ([9, 20], "mon-sat")


def err(msg):
    errors.append(msg)


def load(path):
    """A JSON file; a key twice in one object is an error (json would keep the last one silently: a rule or a string lost)."""
    def pairs(items):
        seen = set()
        for k, _v in items:
            if k in seen:
                err("%s: key %s twice in one object (the first is lost)" % (os.path.relpath(path, ROOT), k))
            seen.add(k)
        return dict(items)
    with open(path, encoding="utf-8") as f:
        return json.load(f, object_pairs_hook=pairs)


# ------------------------------------------------------------------ geometry (tools/town/town_life.py conventions)

def ue_m(plan, p):
    """Map metres (X west, Y north, Z up) -> Unreal metres."""
    return [p[0], p[1] + plan["portal_face_y"] / 100.0, p[2]]


def local_to_world(front, yaw, local):
    """Building frame (x along the front, y into the plot, z up; metres from the plot's front point) -> Unreal metres."""
    a = math.radians(yaw)
    x, y, z = local
    return [front[0] + x * math.sin(a) - y * math.cos(a), front[1] - x * math.cos(a) - y * math.sin(a), front[2] + z]


def world_yaw(plot_yaw, local_yaw):
    """Kit yaw (0 = toward the street, -y; 90 = +x) -> Unreal degrees, in (-180, 180]."""
    w = (plot_yaw - local_yaw) % 360.0
    return round(w - 360.0 if w > 180.0 else w, 1)


PART_MOTIONS = ("swing", "tilt", "slide")


def part_record(pl, q):
    """A moving part of a thing (blender/city/moving_parts.py, the export's "parts") in Unreal terms: its mesh type
    (/Game/City/Parts/SM_CityPart_<type>), the pivot (cm), the mesh's yaw (Unreal degrees: the building's yaw - 90 less
    the kit yaw; the glTF import turns Blender y into Unreal -Y), the motion in the part's own frame (swing: degrees about
    its Z, tilt: about its X, both of Unreal's sense; slide: cm along its +Y, the piece's front) and where the hand takes it
    (cm). ULyudCityParts reads it."""
    w = local_to_world(pl["front"], pl["yaw"], q["pos"])
    y = (pl["yaw"] - 90.0 - q["yaw"]) % 360.0
    out = {"type": q["type"], "ue": [round(v * 100, 1) for v in w], "yaw": round(y - 360.0 if y > 180.0 else y, 2)}
    motions = [k for k in PART_MOTIONS if k in q]
    if len(motions) != 1:
        err("%s/%s: part %s needs one of swing, tilt, slide" % (pl["id"], q.get("thing"), q.get("id")))
        return out
    k = motions[0]
    out[k] = round(q[k] * 100, 1) if k == "slide" else round(-q[k], 2)
    if "grip" in q:
        g = local_to_world(pl["front"], pl["yaw"], q["grip"])
        out["grip"] = [round(v * 100, 1) for v in g]
    return out


def step(p, yaw, d):
    a = math.radians(yaw)
    return [p[0] + math.cos(a) * d, p[1] + math.sin(a) * d, p[2]]


def inside_poly(pt, poly):
    x, y = pt
    c = False
    j = len(poly) - 1
    for i in range(len(poly)):
        xi, yi = poly[i]
        xj, yj = poly[j]
        if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / ((yj - yi) or 1e-9) + xi:
            c = not c
        j = i
    return c


def dist_poly(pt, poly):
    """0 inside, else the distance to the outline (m)."""
    if inside_poly(pt, poly):
        return 0.0
    best = 1e9
    for i in range(len(poly)):
        ax, ay = poly[i]
        bx, by = poly[(i + 1) % len(poly)]
        dx, dy = bx - ax, by - ay
        t = max(0.0, min(1.0, ((pt[0] - ax) * dx + (pt[1] - ay) * dy) / ((dx * dx + dy * dy) or 1e-9)))
        best = min(best, math.hypot(pt[0] - ax - t * dx, pt[1] - ay - t * dy))
    return best


# ------------------------------------------------------------------ hours

def day_index(d):
    return DAYS.index(d)


def days_set(spec):
    a, _, b = spec.partition("-")
    a, b = day_index(a), day_index(b or a)
    out, d = set(), a
    while True:
        out.add(d)
        if d == b:
            return out
        d = (d + 1) % 7


def days_spec(s):
    """A set of day indices -> 'mon-sun', a wrapping range 'tue-sun', or a list 'mon,wed'."""
    if len(s) == 7:
        return "mon-sun"
    for start in range(7):
        if start in s and (start - 1) % 7 not in s:
            run, d = [], start
            while d in s:
                run.append(d)
                d = (d + 1) % 7
            if len(run) == len(s):
                return DAYS[run[0]] if len(run) == 1 else "%s-%s" % (DAYS[run[0]], DAYS[run[-1]])
    return ",".join(DAYS[d] for d in sorted(s))


def role_hours(staff, role):
    for r, _n, hours, days in staff or []:
        if r == role:
            return list(hours), days
    return None


def plot_hours(staff):
    """The public hours of a place: the earliest start and the latest end of its public staff, the union of their days."""
    pub = [s for s in staff or [] if s[0] not in SERVICE] or list(staff or [])
    if not pub:
        return [0, 24], "mon-sun"
    starts, ends, days = [], [], set()
    for _r, _n, (h0, h1), d in pub:
        if h1 <= h0:  # a night shift or round the clock
            return [0, 24], days_spec(set().union(*[days_set(x[3]) for x in pub]))
        starts.append(h0)
        ends.append(h1)
        days |= days_set(d)
    return [min(starts), max(ends)], days_spec(days)


# ------------------------------------------------------------------ inputs

def item_ids():
    """Every item id of the item table (LyudInventory.cpp MakeDefs); fish_<species> come from LyudFishing and are not listed."""
    src = open(INVENTORY_CPP, encoding="utf-8").read()
    body = src[src.index("MakeDefs()"):src.index("const TArray<FLyudItemDef>& ULyudInventory::AllDefs")]
    ids = set(re.findall(r'\b(?:Good|FeedGood|Drink|Wear|Bait)\(TEXT\("(\w+)"\)', body))
    ids |= set(re.findall(r'\.Id = TEXT\("(\w+)"\)', body))
    # the corvids' finds: their loops (`for (const TCHAR* Find : {...})`, the edible ones `FindFeed`)
    for m in re.finditer(r"for \(const TCHAR\* Find\w* : \{(.*?)\}\)", body, re.S):
        ids |= set(re.findall(r'TEXT\("(\w+)"\)', m.group(1)))
    return ids


MAIN = {}  # the hand-written table (Content/Localization/strings_ru.json): its keys may be used, never redefined here


def load_strings():
    MAIN.update(load(MAIN_STRINGS))
    table, where = {}, {}
    for path in sorted(glob.glob(os.path.join(SRC, "strings", "*.json"))):
        for k, v in load(path).items():
            if k.startswith("_"):
                continue
            if k in table:
                err("string %s is in both %s and %s" % (k, where[k], os.path.basename(path)))
            if k in MAIN:
                err("string %s (%s) is already in the hand-written table, which would win: drop it here" % (k, os.path.basename(path)))
            table[k], where[k] = v, os.path.basename(path)
            for l in LANGS:
                if not isinstance(v, dict) or not str(v.get(l, "")).strip():
                    err("string %s (%s): no %s" % (k, os.path.basename(path), l))
            if isinstance(v, dict):
                ph = sorted(re.findall(r"\{\d+\}", v.get("ru", "")))
                for l in LANGS[1:]:
                    if sorted(re.findall(r"\{\d+\}", v.get(l, ""))) != ph:
                        err("string %s: placeholders differ in %s" % (k, l))
    return table


CONTENT_EXTRA = {"places": {}, "collections": {}, "closed_by": {}, "quests": [], "regulars": {}, "texts": {}, "topics": {}, "topic_sets": {},
                 "tones": {}, "tone_by": {}, "sound_alias": {}, "stays": {}, "tournaments": {}, "rewards": {},
                 "dev_points": {}, "piece_names": {}, "after": {}}


def content_files():
    """Every content table: quests.json first (its quests keep their place), then the others by name (x_*.json last)."""
    paths = sorted(glob.glob(os.path.join(SRC, "*.json")))
    return sorted(paths, key=lambda p: (os.path.basename(p) != "quests.json", os.path.basename(p)))


def load_content():
    """Merge the content tables: acts, shops, rules, defaults, collections, closed_by, quests (a key defined twice is an error:
    one owner per thing). Any file may have any section, so a building's own file (x_<building>.json) brings its acts, rules,
    collections and side quests together."""
    acts, shops, rules, defaults, by_plot_kind = {}, {}, {}, {}, {}
    origin = {}
    quest_from = {}
    for path in content_files():
        name = os.path.basename(path)
        try:
            data = load(path)
        except ValueError as e:
            err("%s: not JSON (%s)" % (name, e))
            continue
        for k in data:
            if not k.startswith("_") and k not in SECTIONS:
                err("%s: unknown section %s (%s)" % (name, k, ", ".join(SECTIONS)))
        for q in data.get("quests") or []:
            if not isinstance(q, dict) or not q.get("id") or not isinstance(q.get("stages"), list) or not q["stages"] \
                    or not all(isinstance(st, dict) and st.get("id") and isinstance(st.get("objectives"), list) for st in q["stages"]):
                err("%s: a quest needs an id and stages, each with an id and objectives: %s" % (name, str(q)[:80]))
                continue
            if q.get("id") in quest_from:
                err("quest %s is in both %s and %s" % (q.get("id"), quest_from[q.get("id")], name))
                continue
            quest_from[q.get("id")] = name
            CONTENT_EXTRA["quests"].append(q)
        for section, into in (("acts", acts), ("shops", shops), ("rules", rules), ("defaults", defaults),
                              ("collections", CONTENT_EXTRA["collections"]), ("closed_by", CONTENT_EXTRA["closed_by"]),
                              ("regulars", CONTENT_EXTRA["regulars"]), ("texts", CONTENT_EXTRA["texts"]),
                              ("topics", CONTENT_EXTRA["topics"]), ("topic_sets", CONTENT_EXTRA["topic_sets"]),
                              ("tones", CONTENT_EXTRA["tones"]), ("tone_by", CONTENT_EXTRA["tone_by"]),
                              ("sound_alias", CONTENT_EXTRA["sound_alias"]), ("stays", CONTENT_EXTRA["stays"]),
                              ("tournaments", CONTENT_EXTRA["tournaments"]), ("rewards", CONTENT_EXTRA["rewards"]),
                              ("dev_points", CONTENT_EXTRA["dev_points"]), ("piece_names", CONTENT_EXTRA["piece_names"]),
                              ("after", CONTENT_EXTRA["after"]),
                              ("places", CONTENT_EXTRA["places"])):
            for k, v in (data.get(section) or {}).items():
                if k.startswith("_doc"):
                    continue
                if (section, k) in origin:
                    err("%s %s is in both %s and %s" % (section[:-1], k, origin[(section, k)], name))
                origin[(section, k)] = name
                into[k] = v
        for pk, d in (data.get("defaults_by_plot_kind") or {}).items():
            for k in d:
                if ("defaults_by_plot_kind", pk, k) in origin:
                    err("defaults_by_plot_kind %s.%s is in both %s and %s" % (pk, k, origin[("defaults_by_plot_kind", pk, k)], name))
                origin[("defaults_by_plot_kind", pk, k)] = name
            by_plot_kind.setdefault(pk, {}).update(d)
    return acts, shops, rules, defaults, by_plot_kind


def building_export(btype, plot_id):
    for name in ("%s__%s.json" % (btype, plot_id.lower().replace("-", "_")), "%s.json" % btype):
        p = os.path.join(EXPORTS, name)
        if os.path.exists(p):
            return load(p)
    return None


# ------------------------------------------------------------------ things

def thing_props(t):
    if isinstance(t.get("props"), dict):
        return dict(t["props"])
    return {k: v for k, v in t.items() if k not in ("id", "kind", "pos", "yaw", "props")}


def id_rules(rules, plot, btype, tid):
    """The rules naming this thing, low to high priority: type globs, type exact, plot globs, plot exact."""
    out = []
    for scope in (btype, plot):
        exact, globs = None, []
        for k, v in rules.items():
            if "/" not in k:
                continue
            s, _, pat = k.partition("/")
            if s != scope:
                continue
            if pat == tid:
                exact = v
                RULES_USED.add(k)
            elif any(c in pat for c in "*?[") and fnmatch.fnmatchcase(tid, pat):
                globs.append((pat, v))
                RULES_USED.add(k)
        out += [v for _p, v in sorted(globs)] + ([exact] if exact else [])
    return out


def prop_rule(rules, kind, props):
    """The best kind+prop rule: the one with the most conditions, all met (`shelf:topic=birds`, `counter:service=bar,role=clerk`);
    a rule for any kind (`*:what=piano`) counts a little less than one for this kind. A value may be a glob, and `id` is the
    thing's id (`machine:what=jukebox,id=*radio*`: the hall radios declared as jukeboxes)."""
    best, best_n = None, 0
    for k in sorted(rules):
        v = rules[k]
        if "/" in k or ":" not in k:
            continue
        rk, _, cond = k.partition(":")
        if rk not in (kind, "*"):
            continue
        conds = [c.partition("=") for c in cond.split(",")]
        n = len(conds) - (0.5 if rk == "*" else 0.0)
        if all(fnmatch.fnmatchcase(str(props.get(a)), b) for a, _, b in conds) and n > best_n:
            best, best_n = v, n
    return best


def photo_subjects():
    """The subjects a quest's `photo <target>` may name besides a place of map.json (Private/Photo/LyudPhoto.cpp sends the
    event for a sharp developed frame of them): the dog Maru, the weekend fair's sights and every resident's key."""
    out = set(PHOTO_ANIMALS) | set(PHOTO_FAIR)
    for path in PEOPLE_FILES:
        if os.path.exists(path):
            out |= {p["key"] for p in load(path).get("people", []) if p.get("key")}
    return out


def spot_things(export, rules, plot, btype):
    """Things a rule makes of a spot in a building that declares its own things: a rule naming the spot (<plot>/<spot id> or
    <type>/<spot id>) with "spot": "<thing id>" and a "kind" puts a thing of that id at the spot's look point (KIND_LOOK); the
    thing's act and props come from the rules naming the new id. For a use the building's model has a prop for but its
    script declared no thing (the photo club's table with the box of contest prints, by the stool photo_seat_2)."""
    out = []
    for sp in export.get("spots", []):
        patch = {}
        for r in id_rules(rules, plot, btype, sp["id"]):
            patch.update(r)
        if not patch.get("spot"):
            continue
        kind = patch.get("kind")
        if kind not in KIND_LOOK:
            err("%s/%s: a rule with \"spot\" needs a \"kind\" (%s)" % (plot, sp["id"], ", ".join(KINDS)))
            continue
        rise, faces_user = KIND_LOOK[kind]
        x, y, z = sp["pos"]
        uyaw = sp.get("yaw", 0.0) or 0.0
        out.append({"id": str(patch["spot"]), "kind": kind, "pos": [x, y, z + rise],
                    "yaw": (uyaw + 180.0) % 360.0 if faces_user else uyaw, "props": {}})
    return out


def derive_things(export, rules, plot, btype):
    """Things from the spots while the building declares none (flagged auto): seats, counters, views; other spots only when
    a rule (<plot>/<spot id> or <type>/<spot id>) gives them a kind."""
    out = []
    for sp in export.get("spots", []):
        patch = {}
        for r in id_rules(rules, plot, btype, sp["id"]):
            patch.update(r)
        kind = patch.get("kind") or SPOT_KIND.get(sp["kind"])
        if not kind or patch.get("skip"):
            continue
        rise, faces_user = KIND_LOOK[kind]
        x, y, z = sp["pos"]
        uyaw = sp.get("yaw", 0.0) or 0.0
        out.append({"id": sp["id"], "kind": kind, "pos": [x, y, z + rise], "yaw": (uyaw + 180.0) % 360.0 if faces_user else uyaw,
                    "props": {"topic": "view"} if sp["kind"] == "view" and kind == "board" else {}, "spot": sp["kind"], "auto": 1})
    return out


def resolve(thing, rules, defaults, by_plot_kind, plot, acts):
    """kind, props, act and its own hours for a thing: id rules (plot over type), then kind+prop, then the kind's default."""
    kind, props = thing["kind"], dict(thing.get("props") or {})
    act, hours, days = None, None, None
    extra = {}
    for r in id_rules(rules, plot["id"], plot["building"], thing["id"]):
        kind = r.get("kind", kind)
        props.update(r.get("props") or {})
        act = r.get("act", act)
        hours, days = r.get("hours", hours), r.get("days", days)
        for k in ("collect", "closed", "months", "broken"):
            if r.get(k):
                extra[k] = r[k]
        if r.get("topics"):
            extra.setdefault("topics", []).extend(r["topics"] if isinstance(r["topics"], list) else [r["topics"]])
    thing["extra"] = extra
    if not act and props.get("shop"):
        act = "buy_" + props["shop"]
    if not act:
        r = prop_rule(rules, kind, dict(props, id=thing["id"]))
        if r:
            act = r.get("act")
            if r.get("topics"):
                extra.setdefault("topics", []).extend(r["topics"] if isinstance(r["topics"], list) else [r["topics"]])
            hours, days = r.get("hours", hours), r.get("days", days)
    if not act and kind == "take" and props.get("item"):
        act = "take_" + props["item"] if "take_" + props["item"] in acts else "take_any"
    if not act:
        act = by_plot_kind.get(plot["kind"], {}).get(kind) or defaults.get(kind)
    if kind == "counter" and not props.get("role"):
        role = next((s for s in SELLING if any(r[0] == s for r in plot.get("staff") or [])), "")
        if role:
            props["role"] = role
    return kind, props, act, hours, days


# ------------------------------------------------------------------ acts

def line_key(line):
    """The string key of an act's line as written: a plain key, or {"k": key, <conditions>}."""
    return line["k"] if isinstance(line, dict) else line


def check_line_conds(where, cond):
    for k, v in cond.items():
        if k not in LINE_CONDS:
            err("%s: unknown line condition %s" % (where, k))
        elif k == "h" and not (isinstance(v, list) and len(v) == 2 and all(isinstance(x, (int, float)) and 0 <= x <= 24 for x in v)):
            err("%s: h must be [from, to] hours" % where)
        elif k == "d" and not (isinstance(v, str) and re.match(r"^(%s)(-(%s))?(,(%s)(-(%s))?)*$" % ((("|".join(DAYS)),) * 4), v)):
            err("%s: d must be a weekday list (mon-fri, sat,sun)" % where)
        elif k == "date":
            ds = v if isinstance(v, list) else [v]
            if len(ds) not in (1, 2) or not all(isinstance(x, str) and re.match(r"^(0?[1-9]|1[0-2])-(0?[1-9]|[12]\d|3[01])$", x) for x in ds):
                err("%s: date must be \"MM-DD\" or [\"MM-DD\", \"MM-DD\"]" % where)
        elif k in ("after", "before") and not (isinstance(v, int) and not isinstance(v, bool) and v >= 0):
            err("%s: %s must be whole days since the game began" % (where, k))
        elif k == "before" and isinstance(cond.get("after"), int) and v <= cond["after"]:
            err("%s: before %s is not after %s: the line would never show" % (where, v, cond["after"]))
        elif k == "once" and not isinstance(v, bool):
            err("%s: once must be true or false" % where)
        elif k == "every" and not (isinstance(v, list) and len(v) == 2 and all(isinstance(x, int) for x in v) and v[0] > 1 and 0 <= v[1] < v[0]):
            err("%s: every must be [n > 1, 0 <= r < n]" % where)
        elif k == "festival":
            fs = v if isinstance(v, list) else [v]
            if not fs or not all(isinstance(x, str) for x in fs) or (isinstance(v, list) and any(x in ("any", "none") for x in fs)):
                err("%s: festival must be \"any\", \"none\", a festival id or a list of ids" % where)
            for x in fs:
                if isinstance(x, str) and x not in ("any", "none") and FESTIVAL_IDS and x not in FESTIVAL_IDS:
                    err("%s: festival %s is not in PeopleData/festivals.json" % (where, x))
        elif k == "weather":
            ws = v if isinstance(v, list) else [v]
            if not ws or not all(isinstance(w, str) and w.lstrip("!") in WEATHER for w in ws):
                err("%s: weather must be one of %s (\"!word\": not so now) or a list of them" % (where, ", ".join(WEATHER)))
        elif k in ("have", "collect") and not (isinstance(v, str) and re.match(r"^[\w.-]+/[\w.*{}-]+$", v)):
            err("%s: %s must be \"set/piece\"" % (where, k))
        elif k == "count" and not (isinstance(v, list) and len(v) == 2 and isinstance(v[0], str) and isinstance(v[1], int) and v[1] > 0):
            err("%s: count must be [\"set\", n > 0]" % where)
        elif k == "have":
            STAMPS_USED.append((where + " (have)", v))
        elif k == "count":
            STAMPS_USED.append((where + " (count)", v[0] + "/*"))
        elif k == "read" and not (isinstance(v, str) and v in CONTENT_EXTRA["texts"]):
            err("%s: read %r is not a text of any \"texts\" section" % (where, v))
        elif k == "did":
            if isinstance(v, str) and v:
                DID_USED.append((where, v))
            else:
                err("%s: did must be an act's target (what the quests hear as do)" % where)
        elif k == "heard":
            if isinstance(v, str) and v:
                HEARD_USED.append((where, v))
            else:
                err("%s: heard must be a topic id" % where)
        elif k == "pay" and not (isinstance(v, int) and not isinstance(v, bool) and 1 <= v <= 500):
            err("%s: pay must be whole roubles 1..500" % where)
        elif k == "stay":
            if isinstance(v, str) and v.lstrip("!"):
                STAY_USED.append((where, v.lstrip("!")))
            else:
                err("%s: stay must be a stay id (or \"!id\": not on it)" % where)
        elif k == "quest":
            if isinstance(v, str) and re.match(r"^!?[a-z][a-z0-9_]*(\.[a-z][a-z0-9_]*)?$", v):
                QUEST_USED.append((where, v.lstrip("!")))
            else:
                err("%s: quest must be \"<quest>\", \"<quest>.<stage>\" or \"<quest>.done\" (\"!...\": not so)" % where)
        elif k == "flag" and not flag_ok(v):
            err("%s: flag must be a flag name, \"!name\" (not set) or a list of them" % where)
        elif k == "rumour":
            kinds = set(load(RUMOURS).get("kinds", {})) if os.path.exists(RUMOURS) else set()
            if not (isinstance(v, str) and (v.lstrip("!") == "any" or v.lstrip("!") in kinds)):
                err("%s: rumour must be a kind of PeopleData/rumours.json, \"any\" (or \"!kind\")" % where)


def expand_lines(spec, strings, where="lines"):
    """A prefix (all <prefix>.<n> strings, in order) or a list of keys, where an entry '<prefix>.*' stands for that prefix's
    strings (a board's generic notices followed by a building's own: ["city.look.club.*", "city.reg.cog.*"]). An entry may
    be {"k": key or "<prefix>.*", <conditions>}: each line it gives is written as {"k": key, <conditions>} (the game shows it
    only while they hold); plain keys stay plain strings, so old data reads the same."""
    if isinstance(spec, list):
        out = []
        for s in spec:
            if isinstance(s, dict):
                cond = {k: v for k, v in s.items() if k != "k"}
                check_line_conds(where, cond)
                keys = expand_lines(s["k"][:-2], strings) if s.get("k", "").endswith(".*") else [s.get("k", "")]
                for k in keys:
                    c = dict(cond)
                    if c.get("collect", "").endswith("/*"):
                        # one stamp per line: "films/*" on city.do.cinema.* gives films/1, films/2... (the key's last part)
                        c["collect"] = c["collect"][:-1] + k.rsplit(".", 1)[-1]
                    out.append(dict({"k": k}, **c) if c else k)
            else:
                out += expand_lines(s[:-2], strings) if s.endswith(".*") else [s]
        return out
    if not spec:
        return []
    pat = re.compile(re.escape(spec) + r"\.(\d+)$")
    found = sorted((int(m.group(1)), k) for k in strings for m in [pat.match(k)] if m)
    if not found:
        err("act lines %s.<n>: no such strings" % spec)
    return [k for _n, k in found]


# mini-games (docs/city_interiors.md "Mini-games"): an act's "game" plays instead of showing its lines
GAME_TYPES = ("aim", "rally", "duel")
GAME_FIELDS = ("type", "title", "keys", "rounds", "need", "speed", "zone", "shrink", "pace", "vs", "moves", "win", "lose", "draw",
               "collect", "prize", "daily", "sounds", "pay")
GAME_DEFAULTS = {"aim": {"rounds": 5, "need": 5, "speed": 0.6, "zone": 0.2},
                 "rally": {"rounds": 1, "need": 3, "speed": 0.9, "zone": 0.45},
                 "duel": {"rounds": 3, "need": 1, "speed": 0.6, "zone": 0.2}}
GAME_RANGES = {"rounds": (1, 9), "need": (1, 20), "speed": (0.1, 3.0), "shrink": (0.5, 1.0), "pace": (1.0, 1.5), "daily": (0, 20)}
GAME_ZONE = {"aim": (0.03, 0.9), "rally": (0.1, 1.5), "duel": (0.0, 1.5)}
# sounds that exist (ULyudSoundscapeSubsystem pools): a hit, a miss (none), the end of a won game
GAME_SOUNDS = {"aim": {"hit": "rest_clink", "miss": "", "end": "rest_bell"}, "rally": {"hit": "mouse_clicks", "miss": "", "end": "rest_bell"},
               "duel": {"hit": "mouse_clicks", "miss": "", "end": "rest_bell"}}
REG_STYLES = ("bold", "careful", "tricky", "steady")
REG_FIELDS = ("name", "style", "skill", "plays", "plots", "hello", "win", "lose")
TOWN = {}  # the townsfolk's names (Localization/town): keys a regular may use


def has_string(key, strings):
    return key in strings or key in MAIN or key in TOWN


def build_game(where, g, strings, items):
    """An act's "game" with every field (defaults by type), or None (an error is recorded)."""
    if not isinstance(g, dict):
        err("%s: game must be an object" % where)
        return None
    for k in g:
        if k not in GAME_FIELDS:
            err("%s: game: unknown field %s" % (where, k))
    t = g.get("type")
    if t not in GAME_TYPES:
        err("%s: game type must be one of %s" % (where, ", ".join(GAME_TYPES)))
        return None
    d = GAME_DEFAULTS[t]
    out = {"type": t, "title": g.get("title") or "city.game.title", "keys": g.get("keys") or "city.game.keys.%s" % t}
    for k in ("rounds", "need", "daily"):
        v = g.get(k, d.get(k, 0))
        if not isinstance(v, int) or isinstance(v, bool) or not GAME_RANGES[k][0] <= v <= GAME_RANGES[k][1]:
            err("%s: game %s must be a whole number %s..%s" % (where, k, GAME_RANGES[k][0], GAME_RANGES[k][1]))
            v = d.get(k, 0)
        out[k] = v
    for k, dv in (("speed", d["speed"]), ("zone", d["zone"]), ("shrink", 0.88), ("pace", 1.05)):
        v = g.get(k, dv)
        lo, hi = GAME_ZONE[t] if k == "zone" else GAME_RANGES[k]
        if not isinstance(v, (int, float)) or isinstance(v, bool) or not lo <= v <= hi:
            err("%s: game %s must be %s..%s" % (where, k, lo, hi))
            v = dv
        out[k] = float(v)
    out["vs"] = g.get("vs", "")
    if t == "duel" and not out["vs"]:
        err("%s: a duel needs \"vs\" (the regulars' game it is)" % where)
    moves = g.get("moves", [])
    if t == "duel":
        if not (isinstance(moves, list) and len(moves) == 3 and all(isinstance(m, dict) and m.get("k") and m.get("tell") for m in moves)):
            err("%s: a duel needs three moves {\"k\", \"power\", \"tell\"}" % where)
            moves = []
        for m in moves:
            for key in (m["k"], m["tell"]):
                if not has_string(key, strings):
                    err("%s: game move string %s is missing" % (where, key))
            if not isinstance(m.get("power", 1), int) or not 1 <= m.get("power", 1) <= 5:
                err("%s: a move's power is 1..5" % where)
        out["moves"] = [{"k": m["k"], "power": int(m.get("power", 1)), "tell": m["tell"]} for m in moves]
    elif moves:
        err("%s: only a duel has moves" % where)
    for res in ("win", "lose", "draw"):
        lines = expand_lines(g.get(res) or [], strings, "%s game %s" % (where, res))
        if not lines:
            err("%s: game needs %s lines" % (where, res))
        for l in lines:
            if not has_string(line_key(l), strings):
                err("%s: game %s line %s is missing" % (where, res, line_key(l)))
            if isinstance(l, dict) and l.get("collect"):
                STAMPS_USED.append(("%s game %s line %s" % (where, res, l["k"]), l["collect"]))
        out[res] = lines
    for key in (out["title"], out["keys"]):
        if not has_string(key, strings):
            err("%s: game string %s is missing" % (where, key))
    out["collect"] = g.get("collect", "")
    if out["collect"]:
        check_line_conds(where + " game", {"collect": out["collect"]})
        STAMPS_USED.append((where + " game", out["collect"]))
        if "{opponent}" in out["collect"] and not out["vs"]:
            err("%s: game collect names {opponent} but nobody plays against the hero (no vs)" % where)
    prize = []
    for p_ in g.get("prize", []):
        if not (isinstance(p_, list) and len(p_) == 2 and isinstance(p_[1], int) and p_[1] > 0):
            err("%s: game prize is [[\"item\", n]]" % where)
            continue
        if p_[0] not in items:
            err("%s: game prize %s is not an item" % (where, p_[0]))
        prize.append([p_[0], p_[1]])
    out["prize"] = prize
    pay = g.get("pay", 0)
    if not isinstance(pay, int) or isinstance(pay, bool) or not 0 <= pay <= 100:
        err("%s: game pay (roubles a point) must be 0..100" % where)
        pay = 0
    if pay:
        out["pay"] = pay
    snd = dict(GAME_SOUNDS[t])
    for k, v in (g.get("sounds") or {}).items():
        if k not in snd or not isinstance(v, str):
            err("%s: game sounds are {\"hit\", \"miss\", \"end\"}: ids" % where)
            continue
        snd[k] = v
    out["sounds"] = snd
    return out


def build_regulars(src, strings, plot_ids):
    """The regulars of the clubs who play against the hero (a real resident's npc.<key>.name, or a name of our own)."""
    out = collections.OrderedDict()
    for rid in sorted(src):
        if rid.startswith("_"):
            continue
        r = src[rid]
        if not re.match(r"^[\w.-]+$", rid):
            err("regular %s: the id is letters, digits, _ . - only" % rid)
        for k in r:
            if k not in REG_FIELDS:
                err("regular %s: unknown field %s" % (rid, k))
        if not r.get("name") or not has_string(r["name"], strings):
            err("regular %s: name string %s is missing (a resident's npc.<key>.name, or one of ours)" % (rid, r.get("name")))
        if r.get("style", "steady") not in REG_STYLES:
            err("regular %s: style must be one of %s" % (rid, ", ".join(REG_STYLES)))
        skill = r.get("skill", 0.5)
        if not isinstance(skill, (int, float)) or not 0 <= skill <= 1:
            err("regular %s: skill is 0..1" % rid)
            skill = 0.5
        plays = r.get("plays") or []
        if not plays:
            err("regular %s plays nothing" % rid)
        for w in plays:
            if not has_string("city.game.vs.%s" % w, strings):
                err("regular %s: no word city.game.vs.%s for the game %s" % (rid, w, w))
        for pl in r.get("plots") or []:
            if pl not in plot_ids:
                err("regular %s: plot %s is not in the plan" % (rid, pl))
        for k in ("hello", "win", "lose"):
            if r.get(k) and not has_string(r[k], strings):
                err("regular %s: %s string %s is missing" % (rid, k, r[k]))
        out[rid] = {"name": r.get("name", ""), "style": r.get("style", "steady"), "skill": float(skill), "plays": list(plays),
                    "plots": list(r.get("plots") or []), "hello": r.get("hello", ""), "win": r.get("win", ""), "lose": r.get("lose", "")}
    return out


def opponents_at(regs, vs, plot):
    """The regulars who may play vs at plot (the game's rule, CityThingsModel.h Opponents): those found there or anywhere,
    else everybody who plays it."""
    if not vs:
        return []
    here = [rid for rid, r in regs.items() if vs in r["plays"] and (not r["plots"] or plot in r["plots"])]
    return here or [rid for rid, r in regs.items() if vs in r["plays"]]


# procedures (docs/sanatorium_procedures.md): an act's "proc" is played as a short hands-on scene before the act runs
PROC_STEPS = ("say", "pick", "pour", "sip", "breathe", "tap", "cut", "measure", "guest", "news")
PROC_FIELDS = ("id", "title", "keys", "when", "steps", "good", "fair", "poor", "good_share", "fair_share", "collect", "vitals", "scene")
PROC_STEP_FIELDS = ("do", "lines", "guests", "by_pick", "secs", "count", "every", "window", "in", "out", "mark", "minutes",
                    "chance", "stop_below")
# chance: the step is played by the scene's die, at most once a game day at a thing (FProcStep::Chance); stop_below: a
# hands-on step scoring under it ends the scene (FProcStep::StopBelow)
PROC_RANGES = {"secs": (0.5, 60), "count": (1, 24), "every": (0.4, 4.0), "window": (0.05, 1.8), "in": (1.0, 10.0), "out": (1.0, 12.0),
               "minutes": (0, 120), "chance": (0.01, 1.0), "stop_below": (0.05, 1.0)}
# hands-on steps (the scene's result is the share of them done well)
PROC_SCORED = ("pour", "sip", "breathe", "tap")


def build_proc(where, pr, strings):
    """An act's "proc" as the game reads it (CityThingsModel FProcDef), or None (an error is recorded)."""
    if not isinstance(pr, dict):
        err("%s: proc must be an object" % where)
        return None
    for k in pr:
        if k not in PROC_FIELDS:
            err("%s: proc: unknown field %s" % (where, k))
    out = {"title": pr.get("title") or "city.proc.title", "keys": pr.get("keys", "")}
    if pr.get("id"):
        out["id"] = pr["id"]
    for key in [out["title"]] + ([out["keys"]] if out["keys"] else []):
        if not has_string(key, strings):
            err("%s: proc string %s is missing" % (where, key))
    if pr.get("when"):
        if not isinstance(pr["when"], dict):
            err("%s: proc when must be line conditions {\"h\": ..., \"festival\": ...}" % where)
        else:
            check_line_conds(where + " proc when", pr["when"])
            out["when"] = dict({"k": "when"}, **pr["when"])
    for k, dv in (("good_share", 0.7), ("fair_share", 0.35)):
        v = pr.get(k, dv)
        if isinstance(v, bool) or not isinstance(v, (int, float)) or not 0 <= v <= 1:
            err("%s: proc %s must be 0..1" % (where, k))
            v = dv
        out[k] = float(v)
    if out["fair_share"] > out["good_share"]:
        err("%s: proc fair_share is over good_share" % where)
    steps = []
    scored = 0
    for i, st in enumerate(pr.get("steps") or []):
        w = "%s proc step %d" % (where, i + 1)
        if not isinstance(st, dict) or st.get("do") not in PROC_STEPS:
            err("%s: a step is {\"do\": one of %s, ...}" % (w, ", ".join(PROC_STEPS)))
            continue
        for k in st:
            if k not in PROC_STEP_FIELDS:
                err("%s: unknown field %s" % (w, k))
        o = {"do": st["do"]}
        lines = expand_lines(st.get("lines") or [], strings, w)
        for l in lines:
            if not has_string(line_key(l), strings):
                err("%s: line %s is missing" % (w, line_key(l)))
        if lines:
            o["lines"] = lines
        if st["do"] in ("say", "cut", "measure", "pick") and not lines:
            err("%s: a %s step needs lines" % (w, st["do"]))
        if st["do"] == "pick" and len(lines) < 3:
            err("%s: a pick needs a prompt and two or three options (lines)" % w)
        if st["do"] == "guest":
            g = st.get("guests")
            if not isinstance(g, dict) or "" not in g:
                err("%s: a guest step needs \"guests\": {\"<guest key>\": lines, \"\": lines for anyone ({0} the name)}" % w)
                g = {}
            o["guests"] = {}
            for gk, gl in g.items():
                gl2 = expand_lines(gl, strings, w + " guest " + gk)
                for l in gl2:
                    if not has_string(line_key(l), strings):
                        err("%s: guest line %s is missing" % (w, line_key(l)))
                o["guests"][gk] = gl2
        if st.get("by_pick"):
            o["by_pick"] = True
        for k, (lo, hi) in PROC_RANGES.items():
            if k in st:
                v = st[k]
                if isinstance(v, bool) or not isinstance(v, (int, float)) or not lo <= v <= hi:
                    err("%s: %s must be %s..%s" % (w, k, lo, hi))
                    continue
                o[k] = int(v) if k in ("count", "minutes") else float(v)
        if "mark" in st:
            m = st["mark"]
            if not (isinstance(m, list) and len(m) == 2 and all(isinstance(x, (int, float)) for x in m) and 0.2 <= m[0] < m[1] <= 0.98):
                err("%s: mark must be [low, high] of the cup, 0.2..0.98" % w)
            else:
                o["mark"] = [float(m[0]), float(m[1])]
        if "stop_below" in st and st["do"] not in PROC_SCORED:
            err("%s: stop_below is for a hands-on step (%s)" % (w, ", ".join(PROC_SCORED)))
        if st["do"] == "sip" and o.get("window", 0.3) > o.get("every", 1.0) * 0.45:
            err("%s: the sip window must be under half the tick" % w)
        scored += st["do"] in PROC_SCORED
        steps.append(o)
    if not steps:
        err("%s: proc needs steps" % where)
        return None
    out["steps"] = steps
    for res in ("good", "fair", "poor"):
        lines = expand_lines(pr.get(res) or [], strings, "%s proc %s" % (where, res))
        if not lines and (res == "fair" or scored):
            err("%s: proc needs %s lines" % (where, res))
        for l in lines:
            if not has_string(line_key(l), strings):
                err("%s: proc %s line %s is missing" % (where, res, line_key(l)))
            if isinstance(l, dict) and l.get("collect"):
                STAMPS_USED.append(("%s proc %s line %s" % (where, res, l["k"]), l["collect"]))
        out[res] = lines
    out["collect"] = pr.get("collect", "")
    if out["collect"]:
        check_line_conds(where + " proc", {"collect": out["collect"]})
        STAMPS_USED.append((where + " proc", out["collect"]))
    if pr.get("vitals"):
        out["vitals"] = True
    if pr.get("scene"):
        if pr.get("vitals"):
            err("%s: a scene of the town measures no cure: not both scene and vitals" % where)
        out["scene"] = True
    return out


def build_acts(acts_src, shops, strings, items):
    """Every act with all its fields (inheriting from `like`), plus buy_<shop> for every shop and take_any."""
    src = dict(acts_src)
    for sid, s in shops.items():
        src.setdefault("buy_" + sid, {"like": "_buy", "shop": sid, "needs_staff": s.get("role", ""),
                                      "title": s.get("title", "city.shop.%s.title" % sid)})
    out = {}

    def full(aid, seen=()):
        if aid in seen:
            err("act %s: `like` loops" % aid)
            return {}
        a = src.get(aid)
        if a is None:
            return None
        base = full(a["like"], seen + (aid,)) if a.get("like") else {}
        if base is None:
            err("act %s: like unknown act %s" % (aid, a["like"]))
            base = {}
        merged = dict(base)
        merged.update({k: v for k, v in a.items() if k != "like"})
        return merged

    for aid in sorted(src):
        if aid.startswith("_"):
            continue
        a = full(aid)
        act = {"prompt": a.get("prompt", "city.act.use.prompt"), "minutes": int(a.get("minutes", 0)), "price": int(a.get("price", 0)),
               "lines": expand_lines(a.get("lines", []), strings, "act " + aid), "pose": a.get("pose", "stand"), "sound": a.get("sound", ""),
               "event": a.get("event", "do"), "target": a.get("target", aid), "give": [list(g) for g in a.get("give", [])],
               "daily": int(a.get("daily", 0)), "needs_staff": a.get("needs_staff", ""), "needs_item": a.get("needs_item", ""),
               "fade": bool(a.get("fade", False)), "shop": a.get("shop", ""), "screen": a.get("screen", ""),
               "until": a["until"] if a.get("until") in UNTIL_NAMES else -1}
        if act["until"] == -1 and a.get("until", -1) != -1:
            if isinstance(a["until"], bool) or not isinstance(a["until"], int) or not 0 <= a["until"] <= 23:
                err("act %s: until must be an hour 0..23 or one of %s" % (aid, ", ".join(UNTIL_NAMES)))
            else:
                act["until"] = a["until"]
        if "flag" in a:
            if not flag_ok(a["flag"]):
                err("act %s: flag must be a flag name, \"!name\" (not set) or a list of them" % aid)
            else:
                act["flag"] = a["flag"]
                if a.get("no_flag"):
                    act["no_flag"] = a["no_flag"]  # resolved by build_stays (an act id or a line key, like closed)
        elif a.get("no_flag"):
            err("act %s: no_flag without flag" % aid)
        if a.get("title"):
            act["title"] = a["title"]
        if a.get("open"):
            if a["open"] not in OPEN_SCREENS:
                err("act %s: open must be one of %s" % (aid, ", ".join(OPEN_SCREENS)))
            act["open"] = a["open"]
        act["rotate"] = a.get("rotate", "use")
        if act["rotate"] not in ROTATE:
            err("act %s: rotate must be one of %s" % (aid, ", ".join(ROTATE)))
        act["any_hour"] = bool(a.get("any_hour", False))  # explicit: the game's default is true for sit/lie poses
        if a.get("collect"):
            act["collect"] = a["collect"]
            check_line_conds("act " + aid, {"collect": a["collect"]})
            STAMPS_USED.append(("act " + aid, a["collect"]))
        if a.get("closed"):
            act["closed"] = a["closed"]  # resolved per thing (closed_act)
        if a.get("game"):
            g = build_game("act " + aid, a["game"], strings, items)
            if g:
                act["game"] = g
        if a.get("proc"):
            if a.get("game"):
                err("act %s: an act has a game or a proc, not both" % aid)
            pr = build_proc("act " + aid, a["proc"], strings)
            if pr:
                act["proc"] = pr
        if a.get("read"):
            r = a["read"]
            texts = r.get("texts") if isinstance(r, dict) else None
            if not isinstance(texts, list) or not texts or not all(isinstance(t, str) for t in texts):
                err("act %s: read must be {\"texts\": [text ids], \"rotate\": \"use\" | \"daily\"}" % aid)
            else:
                for t in texts:
                    if t not in CONTENT_EXTRA["texts"]:
                        err("act %s: read: no text %s in any \"texts\" section" % (aid, t))
                for k in r:
                    if k not in ("texts", "rotate"):
                        err("act %s: read: unknown field %s" % (aid, k))
                if r.get("rotate", "use") not in ROTATE:
                    err("act %s: read rotate must be one of %s" % (aid, ", ".join(ROTATE)))
                act["read"] = {"texts": list(texts), "rotate": r.get("rotate", "use")}
        if a.get("topics"):
            act["topics"] = list(a["topics"]) if isinstance(a["topics"], list) else [a["topics"]]  # resolved by build_topics
        if a.get("stay"):
            st = a["stay"]
            if not (isinstance(st, dict) and isinstance(st.get("id"), str) and st["id"] and isinstance(st.get("days"), int)
                    and not isinstance(st.get("days"), bool) and 1 <= st["days"] <= 60 and set(st) <= {"id", "days"}):
                err("act %s: stay must be {\"id\": stay id, \"days\": 1..60}" % aid)
            else:
                act["stay"] = {"id": st["id"], "days": st["days"]}
                STAY_USED.append(("act " + aid, st["id"]))
        if a.get("needs_stay"):
            if not isinstance(a["needs_stay"], str):
                err("act %s: needs_stay must be a stay id" % aid)
            else:
                act["needs_stay"] = a["needs_stay"]
                STAY_USED.append(("act " + aid + " needs_stay", a["needs_stay"]))
                if a.get("no_stay"):
                    act["no_stay"] = a["no_stay"]  # resolved by build_stays (an act id or a line key, like closed)
        elif a.get("no_stay"):
            err("act %s: no_stay without needs_stay" % aid)
        lift = {k: a[k] for k in ("to", "floors", "oneway") if k in a}
        if lift:
            ACT_LIFTS[aid] = lift
        if "window" in a:
            # a window that opens (docs/city_interiors.md "Windows that open"): how wide, the open air let into the room
            w = a["window"]
            if isinstance(w, bool) or not isinstance(w, (int, float)) or not 0.1 <= w <= 1.0:
                err("act %s: window must be a number 0.1..1 (how wide it opens: a vent 0.3, a casement 0.5, a balcony door 0.8)" % aid)
            else:
                act["window"] = round(float(w), 2)
        if "sleep" in a:
            if not isinstance(a["sleep"], bool):
                err("act %s: sleep must be true or false" % aid)
            elif a["sleep"]:
                if act["pose"] != "lie":
                    err("act %s: sleep needs pose lie (the hero lies down and chooses the hour)" % aid)
                act["sleep"] = True
        for l in act["lines"]:
            if isinstance(l, dict) and l.get("collect"):
                STAMPS_USED.append(("act %s line %s" % (aid, l["k"]), l["collect"]))
        for k in a:
            if k not in ACT_FIELDS and k not in ("like",):
                err("act %s: unknown field %s" % (aid, k))
        for key in [act["prompt"]] + [line_key(l) for l in act["lines"]] + ([act["title"]] if act.get("title") else []):
            if key not in strings and key not in MAIN:
                err("act %s: string %s is missing" % (aid, key))
        if "{" in (strings.get(act["prompt"]) or {}).get("ru", MAIN.get(act["prompt"], "")):
            err("act %s: a prompt takes no placeholder (the game adds the price with city.act.prompt_price)" % aid)
        for it, _n in act["give"]:
            if it not in items:
                err("act %s gives unknown item %s" % (aid, it))
        if act["needs_item"] and act["needs_item"] not in items:
            err("act %s needs unknown item %s" % (aid, act["needs_item"]))
        if act["shop"] and act["shop"] not in shops:
            err("act %s opens unknown shop %s" % (aid, act["shop"]))
        out[aid] = act
    return out


def build_texts(src, strings):
    """The texts of the reading view: {"<id>": {"title": key, "kind": book|notice|ledger|newspaper, "minutes": n per page,
    "collect": "set/piece" (reading it to the end), "pages": [page]}}, a page a key, {"k": key, <conditions>} or a list of them
    (the alternatives: of those whose conditions hold, one by the days since the game began). Written with every field, each page
    as a list of lines."""
    out = collections.OrderedDict()
    for tid in sorted(src):
        if tid.startswith("_"):
            continue
        t = src[tid]
        where = "text " + tid
        if not re.match(r"^[\w.-]+$", tid):
            err("%s: the id is letters, digits, _ . - only" % where)
        if not isinstance(t, dict):
            err("%s must be an object" % where)
            continue
        for k in t:
            if k not in TEXT_FIELDS:
                err("%s: unknown field %s (%s)" % (where, k, ", ".join(TEXT_FIELDS)))
        title = t.get("title", "")
        if not title or not has_string(title, strings):
            err("%s: title string %s is missing" % (where, title))
        kind = t.get("kind", "book")
        if kind not in TEXT_KINDS:
            err("%s: kind must be one of %s" % (where, ", ".join(TEXT_KINDS)))
        minutes = t.get("minutes", 2)
        if not isinstance(minutes, int) or isinstance(minutes, bool) or not 0 <= minutes <= 30:
            err("%s: minutes (a page) must be 0..30" % where)
            minutes = 2
        pages = []
        for n, p in enumerate(t.get("pages") or [], 1):
            alts = p if isinstance(p, list) else [p]
            if not alts:
                err("%s: page %d is empty" % (where, n))
                continue
            page = []
            for e in alts:
                if isinstance(e, dict):
                    cond = {k: v for k, v in e.items() if k != "k"}
                    check_line_conds("%s page %d" % (where, n), cond)
                    if cond.get("collect"):
                        STAMPS_USED.append(("%s page %d" % (where, n), cond["collect"]))
                    page.append(dict({"k": e.get("k", "")}, **cond) if cond else e.get("k", ""))
                elif isinstance(e, str):
                    page.append(e)
                else:
                    err("%s: page %d: a page is a key, {\"k\": key, <conditions>} or a list of them" % (where, n))
                    continue
                if not has_string(line_key(page[-1]), strings):
                    err("%s: page %d: string %s is missing" % (where, n, line_key(page[-1])))
            pages.append(page)
        if not 1 <= len(pages) <= 12:
            err("%s: a text has 1..12 pages (%d)" % (where, len(pages)))
        if not any(all(isinstance(e, str) for e in p) for p in pages):
            err("%s: no page always shows (every page has conditions): the view could open on nothing" % where)
        rec = {"title": title, "kind": kind, "minutes": minutes, "pages": pages}
        if t.get("gen"):
            if t["gen"] not in TEXT_GENS and not t["gen"].startswith(TEXT_GEN_PREFIXES):
                err("%s: gen must be one of %s, cup:<tournament>, sail:<sheet> or regulars:<plot>" % (where, ", ".join(TEXT_GENS)))
            else:
                rec["gen"] = t["gen"]
        if t.get("collect"):
            check_line_conds(where, {"collect": t["collect"]})
            STAMPS_USED.append((where, t["collect"]))
            rec["collect"] = t["collect"]
        out[tid] = rec
    return out


def build_shops(shops, strings, items):
    out = {}
    for sid in sorted(shops):
        s = shops[sid]
        if not s.get("role"):
            err("shop %s has no staff role" % sid)
        title = s.get("title", "city.shop.%s.title" % sid)
        if title not in strings:
            err("shop %s: title string %s is missing" % (sid, title))
        goods = []
        for g in s.get("goods", []):
            if g["item"] not in items:
                err("shop %s sells unknown item %s" % (sid, g["item"]))
            goods.append({"item": g["item"], "price": int(g["price"]), "count": int(g.get("count", 1))})
        if not goods:
            err("shop %s sells nothing" % sid)
        out[sid] = {"title": title, "role": s.get("role", ""), "goods": goods}
    return out


# ------------------------------------------------------------------ the staff talk

TOPICS = collections.OrderedDict()  # topic id -> the record written to interiors.json
TOPIC_ORIGIN = {}  # topic id -> the normalised source (a topic defined twice must say the same)


def topic_id(t):
    """A topic's id: its "id", else its title key without "city.talk." (city.talk.kiosk_news.film -> kiosk_news.film)."""
    if t.get("id"):
        return str(t["id"])
    k = str(t.get("k", ""))
    return k[len("city.talk."):] if k.startswith("city.talk.") else k


def build_topic(where, t, strings):
    """One topic as written: {"k", "lines", <conditions>, "once"?, "collect"?}, or None (an error is recorded)."""
    if not isinstance(t, dict) or not isinstance(t.get("k"), str) or not t["k"]:
        err("%s: a topic is {\"k\": title key, \"lines\": [...], <conditions>, \"once\", \"gives\"}" % where)
        return None
    tid = topic_id(t)
    where = "%s topic %s" % (where, tid)
    if not re.match(r"^[\w.-]+$", tid):
        err("%s: the id is letters, digits, _ . - only" % where)
    cond = {}
    for k, v in t.items():
        if k in TOPIC_FIELDS:
            continue
        if k in LINE_CONDS and k not in ("collect", "once"):
            cond[k] = v
        else:
            err("%s: unknown field %s (%s, or line conditions)" % (where, k, ", ".join(TOPIC_FIELDS)))
    check_line_conds(where, cond)
    if not has_string(t["k"], strings):
        err("%s: title string %s is missing" % (where, t["k"]))
    lines = expand_lines(t.get("lines") or [], strings, where)
    if not lines:
        err("%s: no answer lines" % where)
    if not any(isinstance(l, str) for l in lines):
        err("%s: every answer line has conditions: at least one must always hold" % where)
    for l in lines:
        if not has_string(line_key(l), strings):
            err("%s: line string %s is missing" % (where, line_key(l)))
        if isinstance(l, dict) and l.get("collect"):
            STAMPS_USED.append(("%s line %s" % (where, l["k"]), l["collect"]))
    rec = dict({"k": t["k"]}, **cond)
    rec["lines"] = lines
    if "everywhere" in t:
        if not isinstance(t["everywhere"], bool):
            err("%s: everywhere must be true or false" % where)
        elif t["everywhere"]:
            rec["everywhere"] = True   # offered by every counter with staff talk (the talk of the town)
    if "once" in t:
        if not isinstance(t["once"], bool):
            err("%s: once must be true or false" % where)
        elif t["once"]:
            rec["once"] = True
    gives = t.get("gives") or {}
    if not isinstance(gives, dict) or any(k != "collect" for k in gives):
        err("%s: gives is {\"collect\": \"set/piece\"} (asking always reports the quest event ask/<topic id>)" % where)
    elif gives.get("collect"):
        check_line_conds(where, {"collect": gives["collect"]})
        STAMPS_USED.append((where, gives["collect"]))
        rec["collect"] = gives["collect"]
    return tid, rec


def topics_of(spec, where, strings):
    """A list of topics (objects, or "@<set>" for a "topic_sets" list) -> their ids (each once), the records into TOPICS."""
    out = []
    for e in spec if isinstance(spec, list) else [spec]:
        if isinstance(e, str) and e.startswith("@"):
            ts = CONTENT_EXTRA["topic_sets"].get(e[1:])
            if ts is None:
                err("%s: no topic set %s (a \"topic_sets\" section)" % (where, e[1:]))
                continue
            out += [x for x in topics_of(ts, "%s %s" % (where, e), strings) if x not in out]
            continue
        if isinstance(e, str):
            if e in TOPICS:
                out += [e] if e not in out else []
            else:
                err("%s: topic %s is not defined (write the topic object, or \"@<set>\")" % (where, e))
            continue
        r = build_topic(where, e, strings)
        if not r:
            continue
        tid, rec = r
        norm = json.dumps(rec, sort_keys=True, ensure_ascii=False)
        if tid in TOPIC_ORIGIN and TOPIC_ORIGIN[tid][0] != norm:
            err("%s: topic %s is defined twice differently (also in %s)" % (where, tid, TOPIC_ORIGIN[tid][1]))
            continue
        TOPIC_ORIGIN.setdefault(tid, (norm, where))
        TOPICS[tid] = rec
        if tid not in out:
            out.append(tid)
    return out


def TOPICS_RESOLVE(spec, where):
    return topics_of(spec, where, STRINGS_FOR_TOPICS)


STRINGS_FOR_TOPICS = {}


def build_topics(acts, strings):
    """The staff talk: an act's own "topics", and a "topics" section {"<act id>": [topics]} (any content file: a topic for an act
    that some other file defines, a building's x_ file included), resolved to ids on the act; the topic records into TOPICS. The
    staff copies of an act (<act>@<role>, made later per plot) inherit them."""
    STRINGS_FOR_TOPICS.update(strings)
    for aid in sorted(acts):
        a = acts[aid]
        if a.get("topics"):
            a["topics"] = topics_of(a["topics"], "act " + aid, strings)
    for aid in sorted(CONTENT_EXTRA["topics"]):
        if aid.startswith("_"):
            continue
        if aid not in acts:
            err("topics for %s: no such act (a topics section is keyed by act id: buy_<shop>, cloakroom...)" % aid)
            continue
        ids = topics_of(CONTENT_EXTRA["topics"][aid], "topics of " + aid, strings)
        acts[aid]["topics"] = list(acts[aid].get("topics") or []) + [x for x in ids if x not in (acts[aid].get("topics") or [])]
    for aid, a in acts.items():
        if not a.get("topics"):
            a.pop("topics", None)
        elif len(a["topics"]) > MAX_TOPICS:
            err("act %s: %d topics (at most %d: the chooser shows them all)" % (aid, len(a["topics"]), MAX_TOPICS))
    for sid, ts in CONTENT_EXTRA["topic_sets"].items():
        if not sid.startswith("_"):
            topics_of(ts, "topic set " + sid, strings)


AFTER_FIELDS = ("act", "topic", "k", "once", "hide", "show")


def apply_after(acts, strings):
    """The "after" section: a line for a finished quest at the end of an act's or a staff topic's lines, shown while
    "quest": "<quest>.done" holds (the quest itself is checked with the other quest conditions, QUEST_USED). Only an act that
    shows its lines: not a game, a procedure, a reading view, a screen or another system's screen."""
    for qid in sorted(CONTENT_EXTRA["after"]):
        entries = CONTENT_EXTRA["after"][qid]
        for e in entries if isinstance(entries, list) else [entries]:
            where = "after %s" % qid
            if not isinstance(e, dict) or not isinstance(e.get("k", ""), str) or bool(e.get("act")) == bool(e.get("topic")):
                err("%s: an entry is {\"act\" or \"topic\": id, \"k\": line key, \"once\": true?}" % where)
                continue
            for k in e:
                if k not in AFTER_FIELDS:
                    err("%s: unknown field %s (%s)" % (where, k, ", ".join(AFTER_FIELDS)))
            if e.get("k") and not has_string(e["k"], strings):
                err("%s: line string %s is missing" % (where, e["k"]))
            line = {"k": e.get("k", ""), "quest": qid + ".done"}
            if e.get("once"):
                line["once"] = True
            QUEST_USED.append((where, line["quest"]))
            if any(e.get(f) and (not e.get("act") or not isinstance(e[f], list)) for f in ("hide", "show")):
                err("%s: hide and show are lists of the act's line keys (an act's entry only)" % where)
                continue
            if not e.get("k") and not e.get("show") and not e.get("hide"):
                err("%s: an entry needs its own line (k), or lines of the act to show or hide" % where)
                continue
            if e.get("act"):
                a = acts.get(e["act"])
                if a is None:
                    err("%s: no act %s" % (where, e["act"]))
                    continue
                if a.get("game") or a.get("proc") or a.get("read") or a.get("open") or a.get("screen"):
                    err("%s: act %s does not show its lines (a game, procedure, reading view or screen)" % (where, e["act"]))
                    continue
                if e.get("k") and any(line_key(l) == e["k"] for l in a["lines"]):
                    err("%s: act %s already has the line %s" % (where, e["act"], e["k"]))
                    continue
                # "hide": the act's lines that the quest made untrue (the clock that stood still, the empty saucer): shown
                # only while the quest is not done
                # "show": the act's lines of a running story that the quest's deed settles (the sandal back with its owner, the
                # second fish in the tank): shown once the quest is done instead of on a day of the calendar ("after"/"before"
                # are dropped), so the town answers what the hero did, not the date
                for sk in e.get("show") or []:
                    at = [i for i, l in enumerate(a["lines"]) if line_key(l) == sk]
                    if not at:
                        err("%s: act %s has no line %s to show" % (where, e["act"], sk))
                    for i in at:
                        l = a["lines"][i]
                        if isinstance(l, dict) and "quest" in l:
                            err("%s: line %s of act %s already has a quest condition" % (where, sk, e["act"]))
                            continue
                        c = {k: v for k, v in (l.items() if isinstance(l, dict) else []) if k not in ("k", "after", "before")}
                        a["lines"][i] = dict({"k": sk}, **c, quest=qid + ".done")
                for hk in e.get("hide") or []:
                    at = [i for i, l in enumerate(a["lines"]) if line_key(l) == hk]
                    if not at:
                        err("%s: act %s has no line %s to hide" % (where, e["act"], hk))
                    for i in at:
                        l = a["lines"][i]
                        if isinstance(l, dict) and "quest" in l:
                            err("%s: line %s of act %s already has a quest condition" % (where, hk, e["act"]))
                            continue
                        a["lines"][i] = dict({"k": hk}, **{k: v for k, v in (l.items() if isinstance(l, dict) else []) if k != "k"},
                                             quest="!" + qid + ".done")
                if e.get("k"):
                    a["lines"].append(line)
            else:
                t = TOPICS.get(e["topic"])
                if t is None:
                    err("%s: no staff topic %s" % (where, e["topic"]))
                    continue
                if not e.get("k"):
                    err("%s: a topic's entry needs its line (k)" % where)
                    continue
                t["lines"].append(line)


# ------------------------------------------------------------------ sounds and room tones

def sound_registry():
    """Every sound id the game can play through the soundscape (PlayEffect, a tone's loop): {id: (group, status)}; status "ok"
    (the asset is imported: /Game/Audio/<Group>/S_<id>_01), "file" (the wav is in audio/sfx, not imported yet: it plays once
    unreal/scripts imports it), "missing" (in the pool list, no sound at all)."""
    out = {}
    if not os.path.exists(SOUNDSCAPE_CPP):
        return out
    src = open(SOUNDSCAPE_CPP, encoding="utf-8").read()
    for group, sid in re.findall(r'\{\s*TEXT\("(\w+)"\)\s*,\s*TEXT\("(\w+)"\)\s*\}', src):
        if os.path.exists(os.path.join(AUDIO_CONTENT, group, "S_%s_01.uasset" % sid)):
            status = "ok"
        elif os.path.exists(os.path.join(AUDIO_FILES, group.lower(), "%s_01.wav" % sid)):
            status = "file"
        else:
            status = "missing"
        out[sid] = (group, status)
    return out


def sound_asset(reg, sid):
    """The loop's asset path (the pool's first take) for a tone: the game loads it once at start."""
    g = reg.get(sid)
    return "/Game/Audio/%s/S_%s_01.S_%s_01" % (g[0], sid, sid) if g else ""


def playable(reg, sid):
    return sid in reg and reg[sid][1] in ("ok", "file")


def sound_aliases():
    return {k: v for k, v in CONTENT_EXTRA["sound_alias"].items() if not k.startswith("_")}


def alias_sound(reg, sid):
    """A sound id as the game will play it: itself when the soundscape has it, else its sound_alias when that plays."""
    if sid and not playable(reg, sid):
        a = sound_aliases().get(sid)
        if a and playable(reg, a):
            return a
    return sid


def resolve_sounds(acts, reg):
    """Every act's (and game's) sound: kept when the soundscape has it; else the content's "sound_alias" (an existing sound of
    the same kind: coin -> rest_coins) when there is one; else kept as written (the game plays nothing) and listed. Returns
    {id: [where...]} of the ids that play nothing."""
    alias = sound_aliases()
    for k, v in alias.items():
        if not playable(reg, v):
            err("sound_alias %s -> %s: %s is not a sound the soundscape has" % (k, v, v))
    unknown = collections.defaultdict(list)

    def fix(sid, where):
        if not sid or playable(reg, sid):
            return sid
        if sid in alias and playable(reg, alias[sid]):
            return alias[sid]
        unknown[sid].append(where)
        return sid

    for aid in sorted(acts):
        a = acts[aid]
        a["sound"] = fix(a["sound"], aid)
        g = a.get("game")
        if g:
            for k in ("hit", "miss", "end"):
                g["sounds"][k] = fix(g["sounds"][k], "%s#%s" % (aid, k))
    return unknown


def build_tones(plan_places, reg):
    """The room tones: "tones" {"<id>": {"loop": sound id, "volume": 0..1, "shots": [sound ids], "every": [min, max] s,
    "shot_volume": 0..1, "closed": tone id}} and "tone_by" {"<plot id | unit:<variant> | building type | plot kind>": tone id}
    (first found in that order) -> the tones written (with the loop's asset) and plot -> tone. A loop or shot the soundscape
    lacks goes through "sound_alias" like an act's sound; one with no alias is a warning (the data may wait for it: docs
    "Room tones" names the missing ones)."""
    src = {k: v for k, v in CONTENT_EXTRA["tones"].items() if not k.startswith("_")}
    out = collections.OrderedDict()
    missing = collections.defaultdict(list)
    for tid in sorted(src):
        t = src[tid]
        where = "tone " + tid
        if not isinstance(t, dict):
            err("%s must be an object" % where)
            continue
        for k in t:
            if k not in TONE_FIELDS:
                err("%s: unknown field %s (%s)" % (where, k, ", ".join(TONE_FIELDS)))
        rec = {}
        loop = alias_sound(reg, t.get("loop", ""))
        if loop:
            if not playable(reg, loop):
                missing[loop].append(where + " loop")
            rec["loop"] = loop
            rec["asset"] = sound_asset(reg, loop)
        vol = t.get("volume", 0.3)
        if not isinstance(vol, (int, float)) or not 0 <= vol <= 1:
            err("%s: volume is 0..1" % where)
            vol = 0.3
        rec["volume"] = float(vol)
        shots = t.get("shots") or []
        if not isinstance(shots, list) or not all(isinstance(x, str) and x for x in shots):
            err("%s: shots is a list of sound ids" % where)
            shots = []
        shots = [alias_sound(reg, x) for x in shots]
        for x in shots:
            if not playable(reg, x):
                missing[x].append(where + " shot")
        if shots:
            every = t.get("every", [12, 30])
            if not (isinstance(every, list) and len(every) == 2 and all(isinstance(x, (int, float)) for x in every) and 2 <= every[0] <= every[1] <= 600):
                err("%s: every is [min, max] seconds, 2 <= min <= max <= 600" % where)
                every = [12, 30]
            sv = t.get("shot_volume", 0.5)
            if not isinstance(sv, (int, float)) or not 0 <= sv <= 1:
                err("%s: shot_volume is 0..1" % where)
                sv = 0.5
            rec.update({"shots": shots, "every": every, "shot_volume": float(sv)})
        if not loop and not shots:
            err("%s: neither a loop nor shots" % where)
        if t.get("closed"):
            if t["closed"] not in src:
                err("%s: closed tone %s is not a tone" % (where, t["closed"]))
            rec["closed"] = t["closed"]
        # the room at night (docs/audits/sound_places_1222.md): "night": tone id plays instead between "night_hours"
        # [from, to] (default 23 .. 7): a neighbour's radio off, the house asleep
        if t.get("night"):
            if t["night"] not in src or t["night"] == tid:
                err("%s: night tone %s is not another tone" % (where, t["night"]))
            else:
                rec["night"] = t["night"]
                hours = t.get("night_hours", [23, 7])
                if not (isinstance(hours, list) and len(hours) == 2 and all(isinstance(x, (int, float)) and 0 <= x <= 24 for x in hours)):
                    err("%s: night_hours is [from, to] hours 0..24" % where)
                    hours = [23, 7]
                rec["night_hours"] = [float(hours[0]), float(hours[1])]
        elif "night_hours" in t:
            err("%s: night_hours without a night tone" % where)
        # the room in a weather (docs/indoor_weather.md): {"rain": tone id, ...} plays instead while open and so
        wx = t.get("weather") or {}
        if not isinstance(wx, dict):
            err("%s: weather is {word: tone id}" % where)
            wx = {}
        for word, alt in wx.items():
            if word not in WEATHER:
                err("%s: weather word %s is not one of %s" % (where, word, ", ".join(WEATHER)))
            elif alt not in src or alt == tid:
                err("%s: weather %s: %s is not another tone" % (where, word, alt))
        if wx:
            rec["weather"] = collections.OrderedDict((w, wx[w]) for w in WEATHER if w in wx)
        win = t.get("windows", 0)
        if not isinstance(win, (int, float)) or not 0 <= win <= 1:
            err("%s: windows is 0..1" % where)
            win = 0
        if win:
            rec["windows"] = float(win)
        floor = t.get("floor")
        if floor is not None:
            if floor not in TONE_FLOORS:
                err("%s: floor %s is not one of %s" % (where, floor, ", ".join(TONE_FLOORS)))
            else:
                rec["floor"] = floor
        out[tid] = rec
    by = {k: v for k, v in CONTENT_EXTRA["tone_by"].items() if not k.startswith("_")}
    for k, v in by.items():
        if v not in out:
            err("tone_by %s: %s is not a tone" % (k, v))
    plot_tones = collections.OrderedDict()
    for pl in plan_places:
        for key in (pl["id"], "unit:%s" % pl.get("variant", ""), pl["building"], pl["kind"]):
            if by.get(key) in out:
                plot_tones[pl["id"]] = by[key]
                break
    return out, plot_tones, missing


# ------------------------------------------------------------------ the plots

def places(plan):
    """Every plot with a building, the promenade units (a room behind the sea wall's face, dressed as its variant; a unit
    whose variant is not built yet: one counter at its door) and the plan's street machines (a building on no plot)."""
    out = []
    for p in plan["plots"]:
        if not p.get("building"):
            continue
        out.append({"id": p["id"], "kind": p["kind"], "building": p["building"], "front": ue_m(plan, p["front"]), "yaw": p["yaw"],
                    "staff": p.get("staff") or [], "name_ru": p.get("name_ru", ""), "name_en": p.get("name_en", ""),
                    "export": building_export(p["building"], p["id"]), "w": p["w"], "d": p["d"]})
    for u in plan.get("promenade_units", []):
        w = u.get("w", 10.0)
        # the unit's room: promenade_unit__<variant> (blender/city/buildings/promenade_unit.py), its origin at the unit's
        # "front" (the bay's middle on the wall's face); rules name its things as promenade_unit/<thing id>
        export = building_export(UNIT_TYPE, u["variant"]) if u.get("variant") and u.get("front") else None
        if export:
            out.append({"id": u["id"], "kind": u["kind"], "building": UNIT_TYPE, "front": ue_m(plan, u["front"]), "yaw": u["yaw"],
                        "staff": u.get("staff") or [], "name_ru": u.get("name_ru", ""), "name_en": u.get("name_en", ""),
                        "export": export, "w": w, "d": 6.5, "unit": 1, "variant": u["variant"]})
            continue
        # no room built yet: one counter at its door
        fp = [[-w / 2, 0.0], [w / 2, 0.0], [w / 2, 6.0], [-w / 2, 6.0]]
        export = {"footprint": fp, "entrances": [{"id": "door", "pos": [0.0, 0.0, 0.0], "kind": "street"}],
                  "spots": [{"id": "counter", "kind": "counter", "pos": [0.0, 0.6, 0.0], "yaw": 180.0}]}
        out.append({"id": u["id"], "kind": u["kind"], "building": "unit_" + u["kind"], "front": ue_m(plan, u["door"]), "yaw": u["yaw"],
                    "staff": u.get("staff") or [], "name_ru": u.get("name_ru", ""), "name_en": u.get("name_en", ""),
                    "export": export, "w": w, "d": 6.0, "unit": 1})
    for d in plan.get("wall_dwellings", []):
        # an open wall flat (docs/wall_flats.md): wall_flat__<variant> (blender/city/buildings/wall_flat.py) behind the
        # dwelling's bay, its origin at the dwelling's "front"; rules name its things as wall_flat/<thing id>
        export = building_export(FLAT_TYPE, d["variant"]) if d.get("variant") and d.get("front") else None
        if export:
            out.append({"id": d["id"], "kind": "wall_flat", "building": FLAT_TYPE, "front": ue_m(plan, d["front"]), "yaw": d["yaw"],
                        "staff": [], "name_ru": "", "name_en": "", "export": export, "w": 7.5, "d": 5.2})
    for m in plan.get("street_machines", []):
        # a street machine (the soda-water automats, docs/soda_machines.md): a building type of its own on no plot, its
        # origin at the plan's "front" (the paving in front of it); rules name its things <type>/<thing id>
        out.append({"id": m["id"], "kind": m["kind"], "building": m["building"], "front": ue_m(plan, m["front"]), "yaw": m["yaw"],
                    "staff": [], "name_ru": m.get("name_ru", ""), "name_en": m.get("name_en", ""),
                    "export": building_export(m["building"], m["id"]), "w": 1.0, "d": 1.0, "street": 1})
    for e in extra_places():
        # an entry may bring its own staff (the street's vendors, docs/street_life.md) and its export inline (a stall with
        # one thing: no building module behind it)
        out.append({"id": e["id"], "kind": e["kind"], "building": e["building"], "front": list(e["front"]), "yaw": e["yaw"],
                    "staff": [list(r) for r in e.get("staff", [])], "name_ru": e.get("name_ru", ""), "name_en": e.get("name_en", ""),
                    "export": e.get("export") or building_export(e["building"], e["id"]), "w": e.get("w", 6.0), "d": e.get("d", 6.0), "extra": 1})
    # places that are not in the plan (a content file's "places": the yacht school's boathouse, built in code and placed by
    # tools/sailing): the same record as a plot's, "front" already in Unreal metres, its things in "export"
    for pid in sorted(CONTENT_EXTRA["places"]):
        e = CONTENT_EXTRA["places"][pid]
        out.append({"id": pid, "kind": e.get("kind", "place"), "building": e.get("building", pid.lower()), "front": list(e["front"]),
                    "yaw": e.get("yaw", 0.0), "staff": e.get("staff") or [], "name_ru": e.get("name_ru", ""),
                    "name_en": e.get("name_en", ""), "export": e.get("export") or {}, "w": e.get("w", 10.0), "d": e.get("d", 10.0)})
    return out


def extra_places():
    return load(EXTRA_PLACES).get("places", []) if os.path.exists(EXTRA_PLACES) else []


def all_plot_ids(plan):
    return {p["id"] for p in plan["plots"]} | {u["id"] for u in plan.get("promenade_units", [])} | {e["id"] for e in extra_places()} | \
        {d["id"] for d in plan.get("wall_dwellings", []) if d.get("variant")} | \
        {m["id"] for m in plan.get("street_machines", [])} | set(CONTENT_EXTRA["places"])


def staff_variant(pl, props, kind, act, acts, tid):
    """An act whose needs_staff role does not work at this plot: the same act for the role that does (the counter's own
    `role`, else for a counter or a shop the plot's first selling role), or, at a plot with no staff at all, without staff
    (`<act>@open`, NO_STAFF_HOURS). Its `target` stays the original act's, so the quests still see it. None: no fix (an error)."""
    roles = [r[0] for r in pl["staff"]]
    if props.get("role") in roles and props["role"] not in SERVICE:
        alt = props["role"]
    elif (kind == "counter" or acts[act]["shop"]) and any(s in roles for s in SELLING if s not in SERVICE):
        alt = next(s for s in SELLING if s in roles and s not in SERVICE)
    elif not roles:
        alt = ""
    else:
        return None
    vid = "%s@%s" % (act, alt or "open")
    if vid not in acts:
        acts[vid] = dict(acts[act], needs_staff=alt)
    return vid


def normalise_height(tid, kind, props):
    """A seat's or bed's `height` is its surface over its own floor (m). Some building modules passed the absolute z (6..33 m
    over the building's base, equal to the thing's own z): the game would seat the hero metres under the floor and stand him
    up there. Such a height becomes the usual one (with a warning); anything still outside SEAT_HEIGHT is an error."""
    if "height" not in props:
        return
    try:
        h = float(props["height"])
    except (TypeError, ValueError):
        err("%s: height %r is not a number" % (tid, props["height"]))
        return
    if h > SEAT_HEIGHT[1]:
        usual = SEAT_USUAL.get(kind, 0.45)
        warnings.append("%s: height %.2f m is over the building's base, not the floor: %.2f used (fix the module's B.thing)" % (tid, h, usual))
        props["height"] = usual
        h = usual
    if not SEAT_HEIGHT[0] <= h <= SEAT_HEIGHT[1]:
        err("%s: height %.2f m is outside %.2f..%.1f (the seat's surface over its own floor)" % (tid, h, SEAT_HEIGHT[0], SEAT_HEIGHT[1]))


def line_pays(lines):
    return [l for l in lines if isinstance(l, dict) and l.get("pay")]


def check_pay(acts, texts, topics, things):
    """A small job's pay (docs/city_interiors.md "Small jobs"): only an act's own lines (with a daily limit, so a shift is paid
    once a day or so many times) and a game's result lines or its pay a point (with a daily game limit); never a closed thing's
    words, a topic or a text."""
    closed = {t["closed"] for t in things if t.get("closed")}
    for aid, a in acts.items():
        paid = line_pays(a["lines"])
        if paid and aid in closed:
            err("act %s: a closed thing's words never pay" % aid)
        elif paid and not a.get("daily"):
            err("act %s: a line pays (%s) but the act has no daily limit: the hero could earn without end" % (aid, line_key(paid[0])))
        g = a.get("game")
        if g and (g.get("pay") or any(line_pays(g[r]) for r in ("win", "lose", "draw"))) and not g.get("daily"):
            err("act %s: the game pays but has no daily limit" % aid)
    for tid, t in texts.items():
        if any(line_pays(page) for page in t.get("pages", [])):
            err("text %s: a page never pays (only an act's lines do)" % tid)
    for tid, tp in topics.items():
        if line_pays(tp.get("lines", [])):
            err("topic %s: an answer never pays (only an act's lines do)" % tid)


def closed_act(value, acts, strings, where):
    """A thing's "closed": an act id, or a line key (or "<prefix>.*"): an act of its own that only shows the words."""
    if value in acts:
        return value
    keys = expand_lines([value], strings, where + " closed")
    missing = [k for k in keys if k not in strings and k not in MAIN]
    if missing or not keys:
        err("%s: closed %s is neither an act nor a string" % (where, value))
        return None
    aid = "_closed:" + value
    if aid not in acts:
        acts[aid] = {"prompt": "city.act.look.prompt", "minutes": 0, "price": 0, "lines": keys, "pose": "stand", "sound": "",
                     "event": "look", "target": "closed", "give": [], "daily": 0, "needs_staff": "", "needs_item": "", "fade": False,
                     "shop": "", "screen": "", "until": -1, "rotate": "use", "any_hour": True}
    return aid


def act_targets(acts, aid):
    """What a thing doing act aid can report as "do": its target, and its no_stay act's (a voucher sold to those without one)."""
    a = acts[aid]
    out = [a["target"]]
    if a.get("no_stay") in acts and acts[a["no_stay"]]["target"] != "closed":
        out.append(acts[a["no_stay"]]["target"])
    return out


def build_stays(src, acts, strings, plot_ids):
    """The stays (docs/city_interiors.md "Stays"): {"<id>": {"plot", "curfew": [from, to), "act": act id or line key, "allow":
    [act ids]}}; resolves every act's no_stay (an act id or a line key, made like a closed act). Checks every use of a stay."""
    out = collections.OrderedDict()
    for sid in sorted(src):
        if sid.startswith("_"):
            continue
        d = src[sid]
        where = "stay " + sid
        if not isinstance(d, dict):
            err("%s: must be an object" % where)
            continue
        for k in d:
            if k not in ("plot", "curfew", "act", "allow", "title"):
                err("%s: unknown field %s" % (where, k))
        st = collections.OrderedDict()
        if d.get("plot") not in plot_ids:
            err("%s: plot %s is no plot of the plan" % (where, d.get("plot")))
        st["plot"] = d.get("plot", "")
        if d.get("title"):
            if d["title"] not in strings and d["title"] not in MAIN:
                err("%s: title %s is missing" % (where, d["title"]))
            st["title"] = d["title"]
        if "curfew" in d:
            c = d["curfew"]
            if not (isinstance(c, list) and len(c) == 2 and all(isinstance(x, (int, float)) and 0 <= x <= 24 for x in c)):
                err("%s: curfew must be [from, to] hours" % where)
            else:
                aid = closed_act(d.get("act", ""), acts, strings, where) if d.get("act") else None
                if not aid:
                    err("%s: a curfew needs an act (an act id or a line key: the duty nurse's words)" % where)
                else:
                    st["curfew"] = list(c)
                    st["act"] = aid
        allow = d.get("allow", [])
        if not isinstance(allow, list) or not all(isinstance(x, str) and x in acts for x in allow):
            err("%s: allow must be a list of act ids (%s)" % (where, ", ".join(x for x in allow if isinstance(x, str) and x not in acts)))
        else:
            st["allow"] = sorted(set(allow))
        out[sid] = st
    for aid, a in list(acts.items()):
        if a.get("no_stay"):
            r = closed_act(a["no_stay"], acts, strings, "act " + aid + " no_stay")
            if r:
                a["no_stay"] = r
            else:
                del a["no_stay"]
        if a.get("no_flag"):
            r = closed_act(a["no_flag"], acts, strings, "act " + aid + " no_flag")
            if r and r != aid:
                a["no_flag"] = r
            else:
                del a["no_flag"]
    for where, v in STAY_USED:
        if v not in out:
            err("%s: stay %s is not in any \"stays\" section" % (where, v))
    return out


def lift_spec(props, act):
    """A thing's storey link (docs "Lifts and storey links"): its props' "floors" / "oneway" (taken out of the props) and a
    "to" that names a thing (has a slash or is resolved later; a plain word like "roof" stays the old caption), else its
    act's. None: not a link."""
    spec = {}
    if "floors" in props:
        spec["floors"] = props.pop("floors")
    if "oneway" in props:
        spec["oneway"] = props.pop("oneway")
    if "to" in props and "floors" not in spec:
        spec["to"] = props["to"]
    base = ACT_LIFTS.get(act) or ACT_LIFTS.get(act.split("@")[0]) or ACT_LIFTS.get(act.replace("_seated", "")) or {}
    for k, v in base.items():
        spec.setdefault(k, v)
    return spec or None


def build_lifts(things, strings):
    """Resolves every thing's storey link into "floors": [{"k", "to": <full thing id>}] (+ "oneway": 1) and checks it: every
    stop exists, captions are strings, at most MAX_FLOORS, and every stop can bring the hero back (through the links) unless
    "oneway". A props "to" that names no thing and has no slash is the old caption word: no link. Returns the links' count."""
    ids = {t["id"]: t for t in things}

    def target(plot, to):
        if not isinstance(to, str) or not to:
            return None
        if "%s/%s" % (plot, to) in ids:
            return "%s/%s" % (plot, to)
        return to if to in ids else None

    links = {}
    for t in things:
        spec = t.pop("_lift", None)
        if not spec:
            continue
        where = t["id"]
        oneway = spec.get("oneway", False)
        if not isinstance(oneway, (bool, int)):
            err("%s: oneway must be true or false" % where)
        floors = []
        if "floors" in spec:
            fl = spec["floors"]
            if not isinstance(fl, list) or not fl:
                err("%s: floors must be a list of {\"k\": caption key, \"to\": thing id}" % where)
                continue
            for f in fl:
                if not isinstance(f, dict) or set(f) - {"k", "to"} or "to" not in f:
                    err("%s: a floor must be {\"k\": caption key, \"to\": thing id}: %r" % (where, f))
                    continue
                if not f.get("k"):
                    err("%s: a floor of a chooser needs its caption key k" % where)
                elif f["k"] not in strings:
                    err("%s: floor caption %s is not a string" % (where, f["k"]))
                floors.append((f.get("k", ""), f["to"]))
        else:
            to = spec.get("to")
            if not isinstance(to, str) or (target(t["plot"], to) is None and "/" not in to):
                continue  # the old caption word ("roof", "staff"): a door that only says where it leads
            floors.append(("", to))
        if len(floors) > MAX_FLOORS:
            err("%s: %d floors (at most %d)" % (where, len(floors), MAX_FLOORS))
        out = []
        for k, to in floors:
            full = target(t["plot"], to)
            if full is None:
                err("%s: lift stop %s is no thing (an id in %s or <plot>/<id>)" % (where, to, t["plot"]))
            elif full == t["id"]:
                err("%s: a lift stop to itself" % where)
            else:
                out.append({"k": k, "to": full} if k else {"to": full})
        if out:
            t["floors"] = out
            if oneway:
                t["oneway"] = 1
            links[t["id"]] = [f["to"] for f in out]
    for door, stops in links.items():
        if ids[door].get("oneway"):
            continue
        for dest in stops:
            seen, todo, back = {dest}, [dest], False
            while todo and not back:
                for nxt in links.get(todo.pop(), []):
                    back = back or nxt == door
                    if nxt not in seen:
                        seen.add(nxt)
                        todo.append(nxt)
            if not back:
                err("%s: lift stop %s has no way back (give it a door to %s, or \"oneway\": true)" % (door, dest, door))
    return len(links)


def build_things(plan, rules, defaults, by_plot_kind, acts, strings=None, closed_by=None):
    things, summary, skipped = [], collections.OrderedDict(), collections.Counter()
    strings = strings or {}
    closed_by = closed_by or {}
    for pl in places(plan):
        ex = pl["export"]
        if not ex:
            continue
        declared = ex.get("things") or []
        if declared:
            raw = [{"id": t["id"], "kind": t["kind"], "pos": list(t["pos"]), "yaw": t.get("yaw", 0.0) or 0.0, "props": thing_props(t)} for t in declared]
            raw += spot_things(ex, rules, pl["id"], pl["building"])
        else:
            raw = derive_things(ex, rules, pl["id"], pl["building"])
        fp = ex.get("footprint") or []
        kept_local, to_seat, seat_local = [], [], []
        seen = set()
        for t in raw:
            tid = "%s/%s" % (pl["id"], t["id"])
            auto = t.get("auto", 0)
            if t["kind"] not in KINDS:
                err("%s: unknown kind %s" % (tid, t["kind"]))
                continue
            if tid in seen:
                err("%s: duplicate thing id" % tid)
                continue
            seen.add(tid)
            if fp and dist_poly(t["pos"][:2], fp) > FOOTPRINT_SLACK:
                if auto:
                    skipped["outside"] += 1
                    continue
                err("%s: outside the building's footprint by %.1f m" % (tid, dist_poly(t["pos"][:2], fp)))
            near = next((o for o in kept_local if math.dist(o["pos"], t["pos"]) < MIN_GAP), None)
            if near:
                if auto:
                    skipped["crowded"] += 1
                    continue
                err("%s: %.2f m from %s (min %.1f)" % (tid, math.dist(near["pos"], t["pos"]), near["id"], MIN_GAP))
            kind, props, act, hours, days = resolve(t, rules, defaults, by_plot_kind, pl, acts)
            extra = t.pop("extra", {})
            if kind not in KINDS:
                err("%s: a rule gives unknown kind %s" % (tid, kind))
                continue
            if act not in acts:
                err("%s: unknown act %s" % (tid, act))
                continue
            if kind == "seat" and acts[act]["pose"] == "stand":
                # read in a reading pod, a check-up in a chair: the same act seated, still reported as the original
                seated = act + "_seated"
                if seated not in acts:
                    acts[seated] = dict(acts[act], pose="sit")
                act = seated
            a = acts[act]
            if a["needs_staff"] not in ("", "*") and not role_hours(pl["staff"], a["needs_staff"]):
                vid = staff_variant(pl, props, kind, act, acts, tid)
                if vid:
                    act, a = vid, acts[vid]
                    skipped["staff variant"] += 1
                    if not a["needs_staff"] and hours is None:
                        hours, days = NO_STAFF_HOURS
            if hours is None:
                rh = role_hours(pl["staff"], a["needs_staff"]) if a["needs_staff"] else None
                if a["needs_staff"] and not rh:
                    err("%s: act %s needs staff %s, who do not work at %s" % (tid, act, a["needs_staff"], pl["id"]))
                hours, days = rh or plot_hours(pl["staff"])
            elif days is None:
                days = plot_hours(pl["staff"])[1]
            if kind in SEAT_USUAL or "height" in props:
                normalise_height(tid, kind, props)
            if "switch" in props and not (props["switch"] in ("room", "hall") or re.match(r"^\d+(\.\d+)?$", str(props["switch"]))
                                          and 1 <= float(props["switch"]) <= 30):
                err("%s: switch must be room, hall or metres 1..30 (the lamps it turns on and off)" % tid)
            if a.get("read") and kind not in READ_THING_KINDS:
                err("%s: act %s opens the reading view, which is for %s (not %s)" % (tid, act, ", ".join(READ_THING_KINDS), kind))
            if kind == "counter" and a["shop"] and a["needs_staff"] and props.get("role") != a["needs_staff"]:
                props["role"] = a["needs_staff"]
            w = local_to_world(pl["front"], pl["yaw"], t["pos"])
            lift = lift_spec(props, act)
            rec = {"id": tid, "plot": pl["id"], "kind": kind, "ue": [round(w[0] * 100, 1), round(w[1] * 100, 1), round(w[2] * 100, 1)],
                   "yaw": world_yaw(pl["yaw"], t["yaw"]), "props": {k: props[k] for k in sorted(props)}, "act": act,
                   "hours": list(hours), "days": days}
            parts = [part_record(pl, q) for q in ex.get("parts") or [] if q.get("thing") == t["id"]]
            if parts:
                rec["parts"] = parts
            if auto:
                rec["auto"] = 1
            if extra.get("collect"):
                rec["collect"] = extra["collect"].replace("{plot}", pl["id"])
                STAMPS_USED.append((tid, rec["collect"]))
            if extra.get("topics"):
                ids = [x for x in TOPICS_RESOLVE(extra["topics"], tid) if x not in a.get("topics", [])]
                if ids:
                    rec["topics"] = ids
                if len(set(ids) | set(a.get("topics", []))) > MAX_TOPICS:
                    err("%s: more than %d topics (the act's and the rule's)" % (tid, MAX_TOPICS))
            season_shut = season_rules(tid, extra, ex, rec)
            # what it says while its plot is shut: the thing's rule, its act's "closed", the closed_by of its plot, type or plot kind
            closed = extra.get("closed") or a.get("closed")
            for scope in (pl["id"], pl["building"], pl["kind"]):
                cb = closed_by.get(scope) or {}
                closed = closed or cb.get(kind) or cb.get("*")
            if season_shut and not closed:
                err("%s: shut by months / broken days but says nothing then (give it a \"closed\")" % tid)
            if closed and (list(hours) != [0, 24] or season_shut):
                rec["closed"] = closed_act(closed, acts, strings, tid)
                if not rec["closed"]:
                    del rec["closed"]
            if lift:
                rec["_lift"] = lift
            things.append(rec)
            if a["pose"] == "sit" and not a["screen"] and kind not in SEAT_USUAL and "height" not in props:
                to_seat.append((rec, t["pos"]))
            elif kind in SEAT_USUAL or "height" in props:
                seat_local.append(t["pos"])
            kept_local.append({"id": t["id"], "pos": t["pos"], "z": t["pos"][2]})
            s = summary.setdefault(pl["id"], {"auto": 0, "declared": 0, "kinds": collections.Counter(), "acts": set(), "lines": 0})
            s["auto" if auto else "declared"] += 1
            s["kinds"][kind] += 1
            if act not in s["acts"]:
                s["acts"].add(act)
                s["lines"] += len(a["lines"])
        for rec, pos in to_seat:
            seat = seat_spot(pl, ex.get("spots") or [], seat_local, pos)
            if seat:
                rec["seat"] = seat
                skipped["seat spot"] += 1
            else:
                skipped["sits standing"] += 1
    return things, summary, skipped


def season_rules(tid, extra, export, rec):
    """A rule's "months" ([1..12]: it works only then) and "broken" (0..0.5: the share of days it stands broken, by the die of
    its building's dressing set "broken", which must show on the same days: the same chance and months). Written into the
    thing's record; True when the thing may be shut by them (its closed act is needed then)."""
    shut = False
    if "months" in extra:
        m = extra["months"]
        if not (isinstance(m, list) and m and all(isinstance(v, int) and not isinstance(v, bool) and 1 <= v <= 12 for v in m)
                and len(set(m)) == len(m) < 12):
            err("%s: months must be a list of month numbers 1..12 (not all twelve)" % tid)
        else:
            rec["months"] = sorted(m)
            shut = True
    if "broken" in extra:
        b = extra["broken"]
        if isinstance(b, bool) or not isinstance(b, (int, float)) or not 0 < b <= 0.5:
            err("%s: broken must be a share of days 0..0.5" % tid)
        else:
            rec["broken"] = float(b)
            shut = True
            sign = next((d for d in (export or {}).get("dress", []) if d.get("id") == "broken"), None)
            if not sign:
                err("%s: broken days but its building has no dressing set \"broken\" (the sign the game shows those days)" % tid)
            else:
                when = sign.get("when") or {}
                if abs(float(when.get("chance", 1.0)) - float(b)) > 1e-6:
                    err("%s: broken %.3f but the building's \"broken\" set shows on %.3f of the days" % (tid, b, when.get("chance", 1.0)))
                if rec.get("months") and sorted(when.get("months") or []) != rec["months"]:
                    err("%s: months %s but the building's \"broken\" set is for months %s" % (tid, rec["months"], when.get("months")))
    return shut


def seat_spot(pl, spots, seat_local, pos):
    """Where the hero sits to use a sitting thing that is not a seat (a sewing machine, a barber's chair, a piano with a kit
    stool): the nearest export spot of kind seat or bench within SEAT_SPOT_RADIUS (m) across, on the thing's floor (the thing
    SEAT_SPOT_DZ over or under it), that is not a seat thing already (those the game finds and holds itself). [x, y, z of the
    cushion (cm), yaw (the way he faces), height (m)]; None: none, he uses it standing unless a seat thing is free by it."""
    best, best_d = None, SEAT_SPOT_RADIUS
    for sp in spots:
        if sp.get("kind") not in ("seat", "bench") or "pos" not in sp:
            continue
        p = sp["pos"]
        dz = pos[2] - p[2]
        if not (SEAT_SPOT_DZ[0] <= dz <= SEAT_SPOT_DZ[1]):
            continue
        d = math.hypot(pos[0] - p[0], pos[1] - p[1])
        if d > best_d or any(math.hypot(q[0] - p[0], q[1] - p[1]) < SEAT_SPOT_TAKEN and abs(q[2] - p[2]) < 1.5 for q in seat_local):
            continue
        if d == best_d and best is not None and sp.get("id", "") >= best.get("id", ""):
            continue
        best, best_d = sp, d
    if not best:
        return None
    h = SEAT_USUAL["seat"]
    p = best["pos"]
    w = local_to_world(pl["front"], pl["yaw"], [p[0], p[1], p[2] + h])
    return [round(w[0] * 100, 1), round(w[1] * 100, 1), round(w[2] * 100, 1), world_yaw(pl["yaw"], best.get("yaw", 0.0) or 0.0), h]


# ------------------------------------------------------------------ collections

ALL_KEYS = set()  # every key of every table the game merges (LyudText: Content/Localization/strings_ru.json and its subfolders)


def load_all_keys(strings):
    """The keys a piece's name may point at: the hand-written table, every generated table but this script's own, and ours."""
    ALL_KEYS.clear()
    for path in [MAIN_STRINGS] + sorted(glob.glob(os.path.join(CONTENT, "Localization", "*", "strings_ru.json"))):
        if os.path.abspath(os.path.dirname(path)) == os.path.abspath(OUT_STRINGS):
            continue
        ALL_KEYS.update(k for k in load(path) if not k.startswith("_"))
    ALL_KEYS.update(strings)


class GivenPieces(set):
    """The pieces of one set something in town gives, remembering the plot of the first thing seen giving each (the diary's
    hint for a piece not found yet: where to look)."""

    def __init__(self, sid, at):
        set.__init__(self)
        self.sid, self.at = sid, at

    def add(self, piece):
        if self.at.get("plot") and piece not in self:
            self.at["first"].setdefault((self.sid, piece), self.at["plot"])
        set.add(self, piece)

    def update(self, pieces):
        for piece in pieces:
            self.add(piece)


class GivenSets(dict):
    def __init__(self):
        dict.__init__(self)
        self.at = {"plot": "", "first": {}}

    def __missing__(self, sid):
        self[sid] = GivenPieces(sid, self.at)
        return self[sid]


# a piece name's sources besides a key pattern (docs/city_interiors.md "Piece names")
PIECE_SOURCES = ("regular", "text", "plot")


def piece_key(spec, sid, piece, regs, text_titles):
    """A piece's name key from one spec: a source word, or a pattern ({piece}, {snake}: CamelCase as snake_case, {rest}: after
    the first "_", {tail}: after the last ".")."""
    if spec == "regular":
        return ((regs or {}).get(piece) or {}).get("name", "")
    if spec == "text":
        return text_titles.get("%s/%s" % (sid, piece), "")
    if spec == "plot":
        return "city.plot.%s.name" % piece.lower().replace("-", "_")
    if not isinstance(spec, str):
        return ""
    return spec.replace("{piece}", piece).replace("{snake}", re.sub(r"(?<!^)(?=[A-Z])", "_", piece).lower()) \
        .replace("{rest}", piece.partition("_")[2] or piece).replace("{tail}", piece.rsplit(".", 1)[-1])


def piece_names(sid, pieces, spec, regs, text_titles):
    """Every piece's name key (docs/city_interiors.md "Piece names"): the set's "piece_names" entry for the piece (it must exist),
    else its "*" (a source word or a pattern), else city.coll.<set>.<piece>; a piece none of them names is an error."""
    if spec is not None and not isinstance(spec, (str, dict)):
        err("piece_names %s: a source word, a pattern or {piece: key, \"*\": ...}" % sid)
        spec = None
    out = []
    for p in pieces:
        own = spec.get(p) if isinstance(spec, dict) else None
        fallback = spec.get("*") if isinstance(spec, dict) else spec
        key = ""
        if own is not None:
            key = piece_key(own, sid, p, regs, text_titles)
            if key not in ALL_KEYS:
                err("piece_names %s/%s: %s is no string" % (sid, p, key or own))
                key = ""
        if not key and fallback:
            key = piece_key(fallback, sid, p, regs, text_titles)
            key = key if key in ALL_KEYS else ""
        if not key:
            key = "city.coll.%s.%s" % (sid, p) if "city.coll.%s.%s" % (sid, p) in ALL_KEYS else ""
        if not key:
            err("collection %s: piece %s has no name (a piece_names entry, or the string city.coll.%s.%s)" % (sid, p, sid, p))
        out.append(key)
    return out


def given_topic(given, tp):
    """A topic some thing offers gives its stamp (heard the first time) and its lines' stamps."""
    rec = TOPICS.get(tp) or {}
    for c in [rec.get("collect", "")] + [l.get("collect", "") for l in rec.get("lines", []) if isinstance(l, dict)]:
        if c:
            given[c.partition("/")[0]].add(c.partition("/")[2])


CUP_FIELDS = ("title", "venue", "game", "plot", "days", "start", "step", "collect", "fest_title", "fest_collect")
DOW = ("mon", "tue", "wed", "thu", "fri", "sat", "sun")


def build_tournaments(src, strings, regs, things, acts, texts, plot_ids):
    """The clubs' weekly tournaments (docs/city_interiors.md "Tournaments", Private/City/CityCupsModel.h): {"<id>": {"title":
    key, "venue": key, "game": vs, "plot": P-, "days": "sat", "start": hour, "step": hours a round, "collect": "cups/<id>"}}.
    Eight are drawn from every regular who plays the game, so at least eight must; the plot must have a table with its game,
    open through the three rounds on that day; a text with "gen": "cup:<id>" must be read on some thing of the town."""
    out = collections.OrderedDict()
    read_texts = {tx for t in things for tx in (acts[t["act"]].get("read") or {}).get("texts", [])}
    gens = {texts[tx].get("gen") for tx in read_texts if tx in texts}
    for cid in sorted(src):
        if cid.startswith("_"):
            continue
        c = src[cid]
        where = "tournament " + cid
        for k in c:
            if k not in CUP_FIELDS:
                err("%s: unknown field %s" % (where, k))
        for k in ("title", "venue"):
            if not has_string(c.get(k, ""), strings):
                err("%s: %s string %s is missing" % (where, k, c.get(k)))
        game, plot = c.get("game", ""), c.get("plot", "")
        if plot not in plot_ids:
            err("%s: plot %s is not in the plan" % (where, plot))
        players = [rid for rid, r in regs.items() if game in r["plays"]]
        if len(players) < 8:
            err("%s: %d regulars play %s, a bracket needs 8" % (where, len(players), game))
        if c.get("days") not in DOW:
            err("%s: days is one weekday (%s)" % (where, ", ".join(DOW)))
        wd = DOW.index(c["days"]) if c.get("days") in DOW else 5
        start, step = c.get("start", 13), c.get("step", 1.5)
        if not (isinstance(start, (int, float)) and isinstance(step, (int, float)) and 0 <= start and 0.25 <= step <= 4 and start + 3 * step <= 24):
            err("%s: start 0..24 and step 0.25..4 hours, the final over by midnight" % where)
        tables = [t for t in things if t["plot"] == plot and (acts[t["act"]].get("game") or {}).get("vs") == game]
        if not tables:
            err("%s: no table of %s on %s" % (where, game, plot))
        for t in tables:
            h = t.get("hours") or [0, 24]
            days = t.get("days", "mon-sun")
            if not (h[0] <= start and start + 3 * step <= (h[1] if h[1] > h[0] else h[1] + 24)):
                err("%s: %s is shut during the rounds (%s, rounds %s..%s)" % (where, t["id"], h, start, start + 3 * step))
            if not day_in(days, wd):
                err("%s: %s is shut on %s (%s)" % (where, t["id"], c.get("days"), days))
        if "cup:" + cid not in gens:
            err("%s: no thing of the town reads a text with \"gen\": \"cup:%s\" (the bracket board)" % (where, cid))
        if c.get("collect"):
            check_line_conds(where, {"collect": c["collect"]})
            STAMPS_USED.append((where, c["collect"]))
        out[cid] = {"title": c.get("title", ""), "venue": c.get("venue", ""), "game": game, "plot": plot, "weekday": wd,
                    "start": float(start), "step": float(step), "collect": c.get("collect", "")}
        # a holiday's cup (docs/festivals.md "The new toys"): the board's heading and the champion's second stamp on a holiday
        if c.get("fest_title"):
            if not has_string(c["fest_title"], strings):
                err("%s: fest_title string %s is missing" % (where, c["fest_title"]))
            out[cid]["fest_title"] = c["fest_title"]
        if c.get("fest_collect"):
            check_line_conds(where, {"collect": c["fest_collect"]})
            STAMPS_USED.append((where, c["fest_collect"]))
            out[cid]["fest_collect"] = c["fest_collect"]
    for tx, t in texts.items():
        g = t.get("gen", "")
        if g.startswith("cup:") and g[4:] not in out:
            err("text %s: gen %s: no such tournament" % (tx, g))
    return out


def day_in(days, wd):
    """Is weekday wd (mon 0) in a things's "days" ("mon-sun", "sat,sun", "fri")?"""
    for part in str(days).split(","):
        a, _, b = part.strip().partition("-")
        if a not in DOW:
            return True
        ia, ib = DOW.index(a), DOW.index(b) if b in DOW else DOW.index(a)
        if (ia <= wd <= ib) if ia <= ib else (wd >= ia or wd <= ib):
            return True
    return False


def build_reward(sid, r, strings, items, shops):
    """A collection's reward (the "rewards" section: {"<set>": {"name": key, "note": key, and one thing to hold: "pay": roubles |
    "item": id ("count": n) | "item_from": shop id (the first of its goods the hero has none of, with "like": only those whose id begins so; "pay" is
    given when he has them all) | "free": item id for "days" days}}). The keys default to city.coll.reward.<set>.name / .note."""
    out = collections.OrderedDict()
    if not isinstance(r, dict):
        err("reward %s: an object" % sid)
        return out
    for k in r:
        if k not in REWARD_FIELDS:
            err("reward %s: unknown field %s (%s)" % (sid, k, ", ".join(REWARD_FIELDS)))
    for f in ("name", "note"):
        key = r.get(f, "city.coll.reward.%s.%s" % (sid, f))
        if key not in strings and key not in MAIN:
            err("reward %s: %s string %s is missing" % (sid, f, key))
        out[f] = key
    held = [f for f in ("item", "item_from", "free") if r.get(f)]
    if len(held) > 1 or (not held and not r.get("pay")):
        err("reward %s: one thing to hold: pay, item, item_from or free" % sid)
    for f in ("pay", "count", "days"):
        if f in r and (not isinstance(r[f], int) or isinstance(r[f], bool) or r[f] <= 0):
            err("reward %s: %s is a whole number above 0" % (sid, f))
    if r.get("pay"):
        if held and held != ["item_from"]:
            err("reward %s: pay goes alone, or with item_from as what is given when he has every good" % sid)
        out["pay"] = r["pay"]
    for f in ("item", "free"):
        if r.get(f):
            if r[f] not in items:
                err("reward %s: %s %s is not an item" % (sid, f, r[f]))
            out[f] = r[f]
    if r.get("item"):
        out["count"] = r.get("count", 1)
    elif "count" in r:
        err("reward %s: count goes with item" % sid)
    if r.get("free"):
        if not r.get("days"):
            err("reward %s: free needs days" % sid)
        elif not any(g["item"] == r["free"] for sh in shops.values() for g in sh["goods"]):
            err("reward %s: no shop sells %s" % (sid, r["free"]))
        out["days"] = r.get("days", 0)
    elif "days" in r:
        err("reward %s: days goes with free" % sid)
    if r.get("item_from"):
        if r["item_from"] not in shops:
            err("reward %s: item_from %s is not a shop" % (sid, r["item_from"]))
        elif not r.get("pay"):
            err("reward %s: item_from needs pay (given when he has every good of the shop)" % sid)
        out["item_from"] = r["item_from"]
        if r.get("like"):
            # only the goods whose id begins so (the Wave's records, not its guitar)
            if r["item_from"] in shops and not any(g["item"].startswith(r["like"]) for g in shops[r["item_from"]]["goods"]):
                err("reward %s: no good of %s begins with %s" % (sid, r["item_from"], r["like"]))
            out["like"] = r["like"]
    elif "like" in r:
        err("reward %s: like goes with item_from" % sid)
    return out


def build_collections(src, things, acts, strings, regs=None, texts=None, cups=None, rewards=None, items=(), shops=None, names=None):
    """The collections (docs/city_interiors.md "Collections"): {"<set>": {"title": key, "pieces": [...]}}. Pieces omitted: every
    piece something in town gives. Every stamp named anywhere must be of a declared set (and a declared piece), and every
    declared piece must be given by some thing in town (or the set could never be complete); a set with "by": "code" names
    its pieces itself and the game's code gives them (ULyudCityThings::GiveStamp: the photo album's sets), so nothing in town
    has to."""
    given = GivenSets()
    seen_acts = set()
    for t in things:
        given.at["plot"] = t.get("plot", "")
        if t.get("collect"):
            given[t["collect"].partition("/")[0]].add(t["collect"].partition("/")[2])
        g = acts[t["act"]].get("game") or {}
        if g.get("collect"):
            # a game's win: "chess_wins/{opponent}" is every regular who may sit down at this thing
            gset, _, gpiece = g["collect"].partition("/")
            if "{opponent}" in gpiece:
                given[gset].update(gpiece.replace("{opponent}", o) for o in opponents_at(regs or {}, g["vs"], t["plot"]))
            else:
                given[gset].add(gpiece)
        for res in ("win", "lose", "draw"):
            for l in g.get(res, []):
                if isinstance(l, dict) and l.get("collect"):
                    given[l["collect"].partition("/")[0]].add(l["collect"].partition("/")[2])
        for tp in t.get("topics", []):
            given_topic(given, tp)
        if t["act"] in seen_acts:
            continue
        seen_acts.add(t["act"])
        a = acts[t["act"]]
        for tp in a.get("topics", []):
            given_topic(given, tp)
        for tx in (a.get("read") or {}).get("texts", []):
            # a text read to the end gives its stamp (only a text some thing in town opens counts)
            txt = (texts or {}).get(tx) or {}
            if txt.get("collect"):
                given[txt["collect"].partition("/")[0]].add(txt["collect"].partition("/")[2])
            for page in txt.get("pages", []):
                for l in page:
                    if isinstance(l, dict) and l.get("collect"):
                        given[l["collect"].partition("/")[0]].add(l["collect"].partition("/")[2])
        pr = a.get("proc") or {}
        proc_collects = [pr.get("collect", "")] + [l.get("collect", "") for res in ("good", "fair", "poor")
                                                    for l in pr.get(res, []) if isinstance(l, dict)]
        for c in [a.get("collect", "")] + [l.get("collect", "") for l in a["lines"] if isinstance(l, dict)] + proc_collects:
            if c.endswith("/{line}"):
                # every line it shows is a piece of its own (the films of a programme, the records of a jukebox)
                given[c.partition("/")[0]].update(line_key(l) for l in a["lines"])
            elif c:
                given[c.partition("/")[0]].add(c.partition("/")[2])
    given.at["plot"] = ""
    for c in (cups or {}).values():
        for st in (c.get("collect"), c.get("fest_collect")):
            if st:
                given[st.partition("/")[0]].add(st.partition("/")[2])
    text_titles = {t["collect"]: t["title"] for t in (texts or {}).values() if t.get("collect") and t.get("title")}
    for sid in sorted(names or {}):
        if not sid.startswith("_") and sid not in src:
            err("piece_names %s: no such collection" % sid)
    out = collections.OrderedDict()
    for sid in sorted(src):
        if sid.startswith("_"):
            continue
        c = src[sid]
        if not re.match(r"^[\w.-]+$", sid):
            err("collection %s: the id is letters, digits, _ . - only" % sid)
        title = c.get("title", "city.coll.%s.title" % sid)
        if title not in strings and title not in MAIN:
            err("collection %s: title string %s is missing" % (sid, title))
        for k in c:
            if k not in ("title", "pieces", "by", "code", "bonus"):
                err("collection %s: unknown field %s" % (sid, k))
        if c.get("by") and not c.get("pieces"):
            err("collection %s: given by %s: list its pieces" % (sid, c["by"]))
        pieces = [str(p) for p in c["pieces"]] if c.get("pieces") else sorted(given.get(sid, ()), key=lambda p: (len(p), p))
        if len(set(pieces)) != len(pieces):
            err("collection %s: a piece twice" % sid)
        # "code": [source files]: the engine gives these pieces itself (ULyudCityThings::GiveStamp); each piece must be
        # named in one of the files (as "<piece>" or "<set>/<piece>")
        code_text = None
        if c.get("code"):
            code_text = ""
            for rel in c["code"]:
                path = os.path.join(ROOT, rel)
                if not os.path.exists(path):
                    err("collection %s: code file %s is missing" % (sid, rel))
                    continue
                with open(path, encoding="utf-8") as f:
                    code_text += f.read()
            if not c.get("pieces"):
                err("collection %s: a collection given by code lists its pieces" % sid)
        for p in pieces:
            if code_text is not None:
                if '"%s"' % p not in code_text and '"%s/%s"' % (sid, p) not in code_text:
                    err("collection %s: piece %s is not named in its code files" % (sid, p))
            # "by": the engine gives its pieces (the kites': ULyudKiteFlying stamps a flight), not a thing in town
            elif p not in given.get(sid, ()) and not c.get("by"):
                err("collection %s: nothing in town gives piece %s" % (sid, p))
        if not pieces:
            err("collection %s: no pieces (nothing in town gives one)" % sid)
        out[sid] = {"title": title, "pieces": pieces}
        # "bonus": pieces shown and stamped but not needed for the set to be whole (the sky set's comet)
        if c.get("bonus"):
            bonus = [str(b) for b in c["bonus"]]
            for b in bonus:
                if b not in pieces:
                    err("collection %s: bonus piece %s is not one of its pieces" % (sid, b))
            if len(bonus) >= len(pieces):
                err("collection %s: every piece is a bonus" % sid)
            out[sid]["bonus"] = bonus
        # every piece's name (the diary names what was found) and, for one not found, a hint: its own clue string
        # (city.coll.<set>.<piece>.hint) or the place of the thing that gives it (never for a set of places)
        spec = (names or {}).get(sid)
        out[sid]["names"] = piece_names(sid, pieces, spec, regs, text_titles)
        hints = ["city.coll.%s.%s.hint" % (sid, p) if "city.coll.%s.%s.hint" % (sid, p) in ALL_KEYS else "" for p in pieces]
        if any(hints):
            out[sid]["hints"] = hints
        plots = ["" if spec == "plot" else given.at["first"].get((sid, p), "") for p in pieces]
        plots = [pl if pl and ("city.plot.%s.name" % pl.lower().replace("-", "_") in ALL_KEYS) else "" for pl in plots]
        if any(plots):
            out[sid]["where"] = plots
        cup_given = sorted(cid for cid, cup in (cups or {}).items()
                           if sid in ((cup.get("collect") or "").partition("/")[0], (cup.get("fest_collect") or "").partition("/")[0]))
        if c.get("by"):
            out[sid]["by"] = str(c["by"])
        elif c.get("code"):
            # given by the game's code (its files named in "code"): no thing in town has to give the pieces (quest_audit.py)
            out[sid]["by"] = "code"
        elif cup_given:
            out[sid]["by"] = "the clubs' tournaments (Private/City/CityCupsModel.h): the champion's cup"
        if rewards is not None:
            # every set pays when it is complete (backlog P4: a complete set gave nothing)
            # (a set another branch brings without one still pays: roubles by its size, under the default words)
            if sid not in rewards:
                print("warning: collection %s has no reward of its own (a \"rewards\" section): it pays the default" % sid)
                out[sid]["reward"] = collections.OrderedDict([("name", "city.coll.reward.default.name"), ("note", "city.coll.reward.default.note"),
                                                              ("pay", max(30, min(150, 10 * len(pieces))))])
            else:
                out[sid]["reward"] = build_reward(sid, rewards[sid], strings, items, shops or {})
    for sid in sorted(rewards or {}):
        if sid not in out and not sid.startswith("_"):
            # its collection may live on a branch not merged yet (fest_cups): the words wait for it
            print("warning: reward %s: no such collection yet" % sid)
    for where, st in STAMPS_USED:
        sid, _, piece = st.partition("/")
        if sid not in out:
            err("%s: stamp %s of an undeclared collection (add it to a \"collections\" section)" % (where, st))
        elif piece not in ("*", "{line}") and "{plot}" not in piece and "{opponent}" not in piece and piece not in out[sid]["pieces"]:
            err("%s: stamp %s is not a piece of %s" % (where, st, sid))
    return out


# ------------------------------------------------------------------ teleports

def storey_name(n, lang):
    return {"ru": "%d-й этаж" % n, "en": "floor %d" % n, "ja": "%d階" % n}[lang]


def spot_floors(pl):
    """The floor points of a place's export (its spots), world [x m, y m, z cm]."""
    out = []
    for sp in (pl["export"] or {}).get("spots") or []:
        if len(sp.get("pos") or []) >= 3:
            w = local_to_world(pl["front"], pl["yaw"], sp["pos"])
            out.append((w[0], w[1], w[2] * 100))
    return out


def thing_floor(t, floors):
    """The floor (world cm) under a thing: its seat height or its kind's usual rise under it, put on the floor of an export spot
    within 8 m when one is 0.3 m under to 1.2 m over that (a lost-property box 0.2 m over the deck: the deck, not 0.9 m under
    it, where a teleport would sink the hero into the slab)."""
    base = t["ue"][2] - (float(t["props"]["height"]) if "height" in t["props"] else KIND_LOOK[t["kind"]][0]) * 100
    x, y = t["ue"][0] / 100.0, t["ue"][1] / 100.0
    near = [f[2] for f in floors if math.hypot(f[0] - x, f[1] - y) <= 8.0 and -30.0 <= f[2] - base <= 120.0]
    return min(near, key=lambda z: (abs(z - base), z)) if near else base


# a teleport this high (m) over its building's ground stands on an upper storey: off its floor is a fall
UPPER_TP_M = 1.5


def dist_poly_edge(pt, poly):
    """The distance to the outline (m), inside or out."""
    best = 1e9
    for i in range(len(poly)):
        ax, ay = poly[i]
        bx, by = poly[(i + 1) % len(poly)]
        dx, dy = bx - ax, by - ay
        k = max(0.0, min(1.0, ((pt[0] - ax) * dx + (pt[1] - ay) * dy) / ((dx * dx + dy * dy) or 1e-9)))
        best = min(best, math.hypot(pt[0] - ax - k * dx, pt[1] - ay - k * dy))
    return best


def floor_marks(pls, things):
    """Per plot: (x m, y m, floor cm) of every thing (where a storey's floor reaches), and its footprint in world metres."""
    floors_of = {pl["id"]: spot_floors(pl) for pl in pls}
    marks = collections.defaultdict(list)
    for t in things:
        marks[t["plot"]].append((t["ue"][0] / 100.0, t["ue"][1] / 100.0, thing_floor(t, floors_of.get(t["plot"], []))))
    feet = {pl["id"]: [local_to_world(pl["front"], pl["yaw"], [p[0], p[1], 0.0])[:2] for p in (pl["export"] or {}).get("footprint") or []]
            for pl in pls}
    return marks, feet


def stand_point(t, floor, d, pl, marks, feet):
    """Where the hero stands to use thing t on an upper storey: d m in front of it (the caller's own spot) unless that is off
    the storey's floor - outside the building's footprint, or farther out from the middle of the storey's things than the
    farthest of them (a gallery bench facing the sea: 0.8 m in front was over the pier tower's rail; the lifeguard's
    deck ring: in front of the cabin in mid-air) - then half as far, behind it, or toward the middle. [x, y, z m] and the
    yaw facing the thing, or None: the caller's spot stands."""
    if pl is None or floor / 100.0 - pl["front"][2] < UPPER_TP_M:
        return None
    x, y = t["ue"][0] / 100.0, t["ue"][1] / 100.0
    fp = feet.get(pl["id"]) or []
    same = [(mx, my) for mx, my, mf in marks.get(pl["id"], []) if abs(mf - floor) <= 100.0]
    mid = reach = None
    if len(same) >= 3:
        mid = (sum(p[0] for p in same) / len(same), sum(p[1] for p in same) / len(same))
        reach = max(math.dist(mid, p) for p in same)

    def on_floor(p):
        return (not fp or (inside_poly(p, fp) and dist_poly_edge(p, fp) >= 0.3)) and (mid is None or math.dist(mid, p) <= reach)

    base = [x, y, floor / 100.0]
    if on_floor(step(base, t["yaw"], d)[:2]):
        return None
    tries = [step(base, t["yaw"], d / 2.0) if d / 2.0 >= 0.5 else None, step(base, t["yaw"], -d)]
    if mid is not None and math.dist(mid, (x, y)) > 0.1:
        tries.append(step(base, math.degrees(math.atan2(mid[1] - y, mid[0] - x)), d))
    for p in tries:
        if p is not None and on_floor(p[:2]):
            yaw = math.degrees(math.atan2(y - p[1], x - p[0]))
            return p, round(yaw - 360.0 if yaw > 180.0 else yaw, 1)
    return None


def build_teleports(plan, things, strings, gen_strings):
    """One teleport per enterable building (inside its street door, facing in) and one per upper storey that has things."""
    tps = []
    by_plot = collections.defaultdict(list)
    for t in things:
        by_plot[t["plot"]].append(t)
    pf = plan["portal_face_y"] / 100.0
    marks, feet = floor_marks(places(plan), things)
    for pl in places(plan):
        if (pl.get("unit") and not pl.get("variant")) or pl["kind"] in PUBLIC_KINDS_SKIP or not pl["export"]:
            continue
        ex = pl["export"]
        key = pl["id"].lower().replace("-", "_")
        name_key = "city.plot.%s.name" % key
        if pl.get("variant"):
            # a promenade unit: "<its trade> W1-U07" (the trades' names are in strings/promenade.json)
            tkey = "city.unit.%s.name" % pl["variant"]
            if tkey not in strings:
                err("teleport %s: no trade name %s" % (pl["id"], tkey))
                continue
            strings = dict(strings)
            strings[name_key] = {l: "%s %s" % (strings[tkey][l], pl["id"]) for l in LANGS}
            SOURCE_ONLY_NAMES.add(tkey)
        if name_key not in strings:
            err("teleport %s: no place name %s" % (pl["id"], name_key))
            continue
        ent = next((e for e in ex.get("entrances", []) if e.get("kind") == "street" and e.get("id") == "main"), None) or \
            next((e for e in ex.get("entrances", []) if e.get("kind") == "street"), None)
        if ent and pl["kind"] in OUTSIDE_TP_KINDS:
            local = [ent["pos"][0], ent["pos"][1] - OUTSIDE_TP_M, ent["pos"][2]]
        elif ent:
            local = [ent["pos"][0], ent["pos"][1] + 1.5, ent["pos"][2]]
        else:  # an open hall or a kiosk: in front of it, facing it
            local = [0.0, -2.0, 0.0]
        yaw = world_yaw(pl["yaw"], 180.0)
        board = sorted((sp for sp in ex.get("spots", []) if sp.get("kind") == "stand" and sp["pos"][2] >= 0.0),
                       key=lambda sp: (sp["pos"][2], sp["id"])) if pl["kind"] in AFLOAT_KINDS and not ent else []
        if board:
            # no street door: 2 m "in front" was the open sea beside the hull or the rock (the cruise's launch fished him out
            # as a man overboard); the lowest standing spot aboard or on the jetty instead
            local = list(board[0]["pos"])
            yaw = world_yaw(pl["yaw"], board[0].get("yaw", 180.0))
        w = local_to_world(pl["front"], pl["yaw"], local)
        tid = "city." + key
        tps.append({"id": tid, "group": "interiors", "name": "dev.tp." + tid, "x": round(w[0], 2), "y": round(w[1] - pf, 2),
                    "z": round(w[2] * 100, 1), "yaw": yaw})
        gen_strings["dev.tp." + tid] = {l: strings[name_key][l] for l in LANGS}
        ground = pl["front"][2] * 100
        storeys = collections.OrderedDict()
        floors = spot_floors(pl)
        for t in sorted(by_plot.get(pl["id"], []), key=lambda t: (t["ue"][2], t["id"])):
            # only things that stand on a floor prove a storey: a clock, a scoreboard or a hoop high on a gym's wall made
            # a "floor 2" in mid-air (city.p_school.2), and its teleport fell to the ground floor facing the wall
            if t["kind"] not in STOREY_KINDS:
                continue
            floor = thing_floor(t, floors)
            if floor - ground > 250:
                storeys.setdefault(int(round((floor - ground) / 100.0)), (t, floor))
        merged = []
        for h, (t, floor) in storeys.items():
            if merged and h - merged[-1][0] < 3:
                continue
            merged.append((h, t, floor))
        for i, (h, t, floor) in enumerate(merged):
            n = i + 2
            # 1.2 m in front of the thing, 0.8 m in front of a seat (2.1 m off a gallery's bench was over the pier's void)
            d = 1.2 if t["kind"] != "seat" else 0.8
            p = step([t["ue"][0] / 100.0, t["ue"][1] / 100.0, floor / 100.0], t["yaw"], d)
            yaw = round(((t["yaw"] + 180.0) % 360.0) - (360.0 if (t["yaw"] + 180.0) % 360.0 > 180 else 0), 1)
            p, yaw = stand_point(t, floor, d, pl, marks, feet) or (p, yaw)
            sid = "%s.%d" % (tid, n)
            tps.append({"id": sid, "group": "interiors", "name": "dev.tp." + sid, "x": round(p[0], 2), "y": round(p[1] - pf, 2),
                        "z": round(floor, 1), "yaw": yaw})
            gen_strings["dev.tp." + sid] = {l: "%s: %s" % (strings[name_key][l], storey_name(n, l)) if l != "ja"
                                            else "%s・%s" % (strings[name_key][l], storey_name(n, l)) for l in LANGS}
    return tps


# ------------------------------------------------------------------ quests

QUEST_MARK = '"from": "tools/city/interiors.py"'


def quest_line(q):
    body = {"id": q["id"], "kind": q.get("kind", "side")}
    for k in ("auto_start", "start_on"):
        if k in q:
            body[k] = q[k]
    body["stages"] = q["stages"]
    s = json.dumps(body, ensure_ascii=False, separators=(", ", ": "))
    return "  " + s[:-1] + ", " + QUEST_MARK + "}"


def check_quests(quests, acts, strings, items, plot_ids, map_places, existing_ids):
    keys = []
    photo_of = photo_subjects()
    for q in quests:
        qid = q["id"]
        if qid in existing_ids:
            err("quest %s already exists in quests.json (not ours)" % qid)
        keys += ["quest.%s.title" % qid, "quest.%s.desc" % qid, "quest.%s.done" % qid]
        evs = [q["start_on"]] if q.get("start_on") else []
        for st in q["stages"]:
            keys.append("quest.%s.%s.log" % (qid, st["id"]))
            for o in st["objectives"]:
                keys.append("quest.%s.%s.obj" % (qid, o["id"]))
                evs.append(o)
                if o.get("place") and o["place"] not in map_places:
                    err("quest %s: objective %s: place %s is not in map.json" % (qid, o["id"], o["place"]))
            rw = st.get("reward") or {}
            for it in (rw.get("items") or {}):
                if it not in items:
                    err("quest %s rewards unknown item %s" % (qid, it))
        for e in evs:
            for ev in e["event"].split("|"):
                tgt = e.get("target", "")
                if ev not in QUEST_EVENTS:
                    err("quest %s: unknown event %s" % (qid, ev))
                pref = tgt[:-1] if tgt.endswith("*") else None
                if ev in ("do", "win") and not (any(a.startswith(pref) for a in acts) if pref is not None else tgt in acts):
                    err("quest %s: %s %s: no such act" % (qid, ev, tgt))
                if ev == "visit" and tgt not in plot_ids:
                    err("quest %s: visit %s: no such plot" % (qid, tgt))
                if ev in ("get", "use", "have", "wear") and not (any(i.startswith(pref) for i in items) if pref is not None else tgt in items):
                    err("quest %s: %s %s: unknown item" % (qid, ev, tgt))
                if ev == "bring" and (tgt.count("@") != 1 or tgt.split("@")[0] not in items or tgt.split("@")[1] not in photo_subjects()):
                    err("quest %s: bring %s: wants <item>@<resident key of townsfolk.json>" % (qid, tgt))
                if ev == "reach" and tgt not in map_places:
                    err("quest %s: reach %s: not a map place" % (qid, tgt))
                if ev == "photo" and tgt not in map_places and tgt not in photo_of:
                    err("quest %s: photo %s: not a map place, maru or a resident's key (a developed frame is of a place of "
                        "map.json, of the dog Maru or of a resident of people.json/townsfolk.json)" % (qid, tgt))
                if ev == "ask" and tgt not in TOPICS:
                    err("quest %s: ask %s: no such topic" % (qid, tgt))
    for k in keys:
        if k not in strings and k not in MAIN:
            err("quest string %s is missing" % k)


def dev_points(points, things, plan, strings, gen_strings):
    """Developer mode: a teleport in front of a thing a content file names ("dev_points": {"<id>": {"thing": "<plot>/<id>",
    "name": "<string key>"[, "time": "HH:MM"][, "behind": true]}}), "city.pt.<id>" in the interiors group, the clock an hour after
    the thing opens (or its "time"); "behind": behind the thing facing its way (a bench at a table). For a small
    mechanic on one thing that no quest stage reaches (docs/city_interiors.md "Coins, scales and strips")."""
    pf = plan["portal_face_y"] / 100.0
    by_id = {t["id"]: t for t in things}
    floors_of = {pl["id"]: spot_floors(pl) for pl in places(plan)}
    pl_of = {pl["id"]: pl for pl in places(plan)}
    marks, feet = floor_marks(places(plan), things)
    tps = []
    for pid, pt in sorted(points.items()):
        if not isinstance(pt, dict) or not pt.get("thing") or not pt.get("name"):
            err("dev point %s: needs {\"thing\": \"<plot>/<id>\", \"name\": \"<string key>\"}" % pid)
            continue
        t = by_id.get(pt["thing"])
        if not t:
            err("dev point %s: no thing %s" % (pid, pt["thing"]))
            continue
        if pt["name"] not in strings:
            err("dev point %s: string %s is missing" % (pid, pt["name"]))
            continue
        floor = thing_floor(t, floors_of.get(t["plot"], []))
        d = 1.2 if t["kind"] not in ("seat", "bed") else 0.9
        if pt.get("behind"):
            # behind the thing, facing the way it faces: a bench at a table (in front of it is the table's top)
            p = step([t["ue"][0] / 100.0, t["ue"][1] / 100.0, floor / 100.0], t["yaw"], -d)
            yaw = t["yaw"] % 360.0
        else:
            p = step([t["ue"][0] / 100.0, t["ue"][1] / 100.0, floor / 100.0], t["yaw"], d)
            yaw = (t["yaw"] + 180.0) % 360.0
            p, yaw = stand_point(t, floor, d, pl_of.get(t["plot"]), marks, feet) or (p, yaw)
        tid = "city.pt." + pid
        tp = {"id": tid, "group": "interiors", "name": "dev.tp." + tid, "x": round(p[0], 2), "y": round(p[1] - pf, 2),
              "z": round(floor, 1), "yaw": round(yaw - 360.0 if yaw > 180.0 else yaw, 1)}
        if pt.get("time"):
            tp["time"] = pt["time"]     # its own hour ("HH:MM"): a thing open for one hour only (the Vaults' ladies' choice)
        elif t["hours"] != [0, 24]:
            tp["time"] = "%02d:00" % ((int(t["hours"][0]) + 1) % 24)
        tps.append(tp)
        gen_strings["dev.tp." + tid] = {l: strings[pt["name"]][l] for l in LANGS}
        SOURCE_ONLY_NAMES.add(pt["name"])
    return tps


def quest_dev(quests, things, acts, shops, plan, strings, gen_strings):
    """Developer mode (docs/dev_mode.md): a "dev" block for every stage of our quests, so a jump to the stage lands where it is
    played and when it can be: a teleport in front of a thing that makes the stage's first objective ("city.q.<quest>.<n>"),
    the clock an hour after that thing opens, a weekday it is open (lyud.City.Weekday), the roubles its acts cost
    (Inventory.Earn) and the items a later step only checks (`have`, `use`, and what an earlier stage got that this or a later
    one checks; never the item of a stage that is nothing but `have`: the jump would finish it). A stage's own "dev" in the
    content wins, key by key. Returns the teleports to add."""
    pf = plan["portal_face_y"] / 100.0
    tps = []
    things_of_plot = collections.defaultdict(list)
    for t in things:
        things_of_plot[t["plot"]].append(t)
    staff_of, floors_of = {}, {}
    for pl in places(plan):
        staff_of[pl["id"]] = {r[0] for r in pl["staff"]}
        floors_of[pl["id"]] = spot_floors(pl)
    pl_of = {pl["id"]: pl for pl in places(plan)}
    marks, feet = floor_marks(places(plan), things)

    def staffed(t):
        a = acts[t["act"]]
        return a["needs_staff"] in ("", "*") or a["needs_staff"] in staff_of.get(t["plot"], ())

    def makers(o, home):
        ev, tgt = o["event"].split("|")[0], o.get("target", "")
        match = (lambda x: x.startswith(tgt[:-1])) if tgt.endswith("*") else (lambda x: x == tgt)
        if ev == "do":
            by = [t for t in things if any(match(x) for x in act_targets(acts, t["act"])) and staffed(t)]
        elif ev == "visit":
            by = list(things_of_plot.get(tgt, []))
        elif ev in ("have", "get"):
            by = [t for t in things if staffed(t) and (any(g[0] == tgt for g in acts[t["act"]]["give"])
                                                         or any(g["item"] == tgt for g in shops.get(acts[t["act"]]["shop"], {}).get("goods", [])))]
        else:
            by = []
        # the quest's own building first, then things without hours, then by id
        return sorted(by, key=lambda t: (t["plot"] != home, t["kind"] == "seat", t["id"]))

    for q in quests:
        home = (q.get("start_on") or {}).get("target", "")
        title = "quest.%s.title" % q["id"]
        last_tp = None
        got_before = {}   # what earlier stages' have/get objectives put in the pocket
        for n, st in enumerate(q["stages"], 1):
            dev = {}
            give, earn, hours, days = {}, 0, None, None
            first = first_have = None
            # a stage of nothing but have/get is that item's own step: given, the jump would finish it at once
            own_goal = {o.get("target", "") for o in st["objectives"] if o["event"].split("|")[0] in ("have", "get")} \
                if all(o["event"].split("|")[0] in ("have", "get") for o in st["objectives"]) else set()
            # what an earlier stage got that this or a later stage still checks (a jump past the step that got it)
            for later in q["stages"][n - 1:]:
                for o in later["objectives"]:
                    ev, tgt = o["event"].split("|")[0], o.get("target", "")
                    if ev in ("have", "use") and tgt in got_before and tgt not in own_goal:
                        give[tgt] = max(give.get(tgt, 0), min(got_before[tgt], int(o.get("need", 1))))
            for o in st["objectives"]:
                ev, tgt = o["event"].split("|")[0], o.get("target", "")
                if ev in ("have", "get") and not tgt.endswith("*"):
                    got_before[tgt] = max(got_before.get(tgt, 0), int(o.get("need", 1)))
            for o in st["objectives"]:
                ev, tgt = o["event"].split("|")[0], o.get("target", "")
                if ev in ("have", "use") and not tgt.endswith("*") and (ev == "use" or n > 1) and tgt not in own_goal:
                    # a check of the pocket (or using a thing from it) in a later stage: what an earlier stage would have got
                    give[tgt] = max(give.get(tgt, 0), int(o.get("need", 1)))
                    continue
                by = makers(o, home)
                if not by:
                    continue
                t = by[0]
                # an action step wins over a `have`: the stage is played at the hand-over, not at the shop
                if ev in ("have", "get"):
                    first_have = first_have or t
                else:
                    first = first or t
                a = acts[t["act"]]
                earn += a["price"] * int(o.get("need", 1))
                if ev in ("have", "get"):
                    earn += max([g["price"] for g in shops.get(a["shop"], {}).get("goods", []) if g["item"] == tgt] or [0]) * int(o.get("need", 1))
                if a["needs_item"]:
                    give[a["needs_item"]] = max(give.get(a["needs_item"], 0), 1)
                if not a["any_hour"] and t["hours"] != [0, 24]:
                    hours = hours or t["hours"]
                    days = days or t["days"]
            first = first or first_have
            if first:
                kind = first["kind"]
                floor = thing_floor(first, floors_of.get(first["plot"], []))
                d = 1.2 if kind not in ("seat", "bed") else 0.9
                p = step([first["ue"][0] / 100.0, first["ue"][1] / 100.0, floor / 100.0], first["yaw"], d)
                tid = "city.q.%s.%d" % (q["id"], n)
                yaw = (first["yaw"] + 180.0) % 360.0
                p, yaw = stand_point(first, floor, d, pl_of.get(first["plot"]), marks, feet) or (p, yaw)
                tps.append({"id": tid, "group": "interiors", "name": "dev.tp." + tid, "x": round(p[0], 2), "y": round(p[1] - pf, 2),
                            "z": round(floor, 1), "yaw": round(yaw - 360.0 if yaw > 180.0 else yaw, 1)})
                if title in strings:
                    gen_strings["dev.tp." + tid] = {l: "%s: %d" % (strings[title][l], n) for l in LANGS}
                else:
                    gen_strings["dev.tp." + tid] = {l: "%s: %d" % (q["id"], n) for l in LANGS}
                last_tp = tid
            if last_tp:
                dev["tp"] = last_tp
            if give:
                dev["give"] = give
            exec_ = []
            if hours:
                h = int(hours[0]) + 1 if hours[1] - hours[0] > 1 or hours[1] < hours[0] else int(hours[0])
                dev["time"] = "%02d:00" % (h % 24)
                if days and days != "mon-sun":
                    open_days = days_of(days)
                    exec_.append("lyud.City.Weekday %s" % DAYS[2 if 2 in open_days else min(open_days)])
            if earn:
                exec_.append("Inventory.Earn %d" % earn)
            if exec_:
                dev["exec"] = exec_
            own = st.get("dev") or {}
            dev.update(own)
            if dev:
                st["dev"] = dev
    return tps


def days_of(spec):
    """'mon-sun', 'tue-sun', 'fri-mon', 'mon,wed' -> the set of day indices (0 = Monday)."""
    out = set()
    for part in spec.split(","):
        a, _, b = part.partition("-")
        if a not in DAYS or (b and b not in DAYS):
            continue
        i, j = DAYS.index(a), DAYS.index(b or a)
        while True:
            out.add(i)
            if i == j:
                break
            i = (i + 1) % 7
    return out or set(range(7))


def merge_quests(text, quests):
    """Drop our previous lines (marked), then append ours before the closing bracket of "quests"; the rest stays as it was."""
    lines = text.split("\n")
    lines = [l for l in lines if QUEST_MARK not in l]
    end = max(i for i, l in enumerate(lines) if l.strip() == "]")
    prev = end - 1
    while not lines[prev].strip():
        prev -= 1
    if lines[prev].rstrip().endswith(","):
        lines[prev] = lines[prev].rstrip()[:-1]
    if quests:
        lines[prev] = lines[prev] + ","
        ours = [quest_line(q) + ("," if i < len(quests) - 1 else "") for i, q in enumerate(quests)]
        lines = lines[:prev + 1] + ours + lines[prev + 1:]
    return "\n".join(lines)


# ------------------------------------------------------------------ output

def dump_things(data):
    """Compact but readable: one thing, act, shop or teleport per line."""
    out = ["{"]
    sections = list(data.items())
    for si, (name, val) in enumerate(sections):
        comma = "," if si < len(sections) - 1 else ""
        if isinstance(val, list):
            out.append(' "%s": [' % name)
            out += ["  " + json.dumps(v, ensure_ascii=False) + ("," if i < len(val) - 1 else "") for i, v in enumerate(val)]
            out.append(" ]" + comma)
        elif isinstance(val, dict):
            out.append(' "%s": {' % name)
            items = list(val.items())
            out += ["  %s: %s%s" % (json.dumps(k), json.dumps(v, ensure_ascii=False), "," if i < len(items) - 1 else "") for i, (k, v) in enumerate(items)]
            out.append(" }" + comma)
        else:
            out.append(" %s: %s%s" % (json.dumps(name), json.dumps(val, ensure_ascii=False), comma))
    out.append("}")
    return "\n".join(out) + "\n"


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    old = open(path, encoding="utf-8").read() if os.path.exists(path) else None
    if old != text:
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)
        print("wrote", os.path.relpath(path, ROOT))
    else:
        print("same ", os.path.relpath(path, ROOT))


def main():
    check = "--check" in sys.argv
    plan = load(PLAN)
    FESTIVAL_IDS.update(f["id"] for f in load(FESTIVALS).get("festivals", []) if f.get("id"))
    items = item_ids()
    strings = load_strings()
    if os.path.exists(TOWN_STRINGS):
        TOWN.update(load(TOWN_STRINGS))
    acts_src, shops_src, rules, defaults, by_plot_kind = load_content()
    for k in defaults:
        if k not in KINDS:
            err("default for unknown kind %s" % k)
    for k in KINDS:
        if k not in defaults:
            err("no default act for kind %s" % k)
    shops = build_shops(shops_src, strings, items)
    texts = build_texts(CONTENT_EXTRA["texts"], strings)
    acts = build_acts(acts_src, shops_src, strings, items)
    build_topics(acts, strings)
    apply_after(acts, strings)
    reg = sound_registry()
    unknown_sounds = resolve_sounds(acts, reg)
    for k, a in list(defaults.items()) + [(k, a) for d in by_plot_kind.values() for k, a in d.items()]:
        if a not in acts:
            err("default act %s for %s is unknown" % (a, k))
    for k, r in rules.items():
        if r.get("act") and r["act"] not in acts:
            err("rule %s: unknown act %s" % (k, r["act"]))
        if r.get("kind") and r["kind"] not in KINDS:
            err("rule %s: unknown kind %s" % (k, r["kind"]))
    things, summary, skipped = build_things(plan, rules, defaults, by_plot_kind, acts, strings, CONTENT_EXTRA["closed_by"])
    stays = build_stays(CONTENT_EXTRA["stays"], acts, strings,
                        all_plot_ids(plan))
    n_lifts = build_lifts(things, strings)
    all_plots = all_plot_ids(plan)
    regs = build_regulars(CONTENT_EXTRA["regulars"], strings, all_plots)
    for tx, t in sorted(texts.items()):
        g = t.get("gen", "")
        if g.startswith("regulars:") and not any(g[9:] in r["plots"] for r in regs.values()):
            err("text %s: gen %s: no regular is found at %s" % (tx, g, g[9:]))
    for aid, a in sorted(acts.items()):
        g = a.get("game")
        if g and g["vs"] and not opponents_at(regs, g["vs"], ""):
            err("act %s: game vs %s: no regular plays it" % (aid, g["vs"]))
    cups = build_tournaments(CONTENT_EXTRA["tournaments"], strings, regs, things, acts, texts, all_plots)
    load_all_keys(strings)
    colls = build_collections(CONTENT_EXTRA["collections"], things, acts, strings, regs, texts, cups, CONTENT_EXTRA["rewards"], items, shops,
                              CONTENT_EXTRA["piece_names"])
    if "--list-bare" in sys.argv:
        # the pieces a missing one can only show as «№ N из M» (no clue string, no place): they want a
        # city.coll.<set>.<piece>.hint (docs/city_interiors.md "Piece names")
        main_ru = load(MAIN_STRINGS)
        bare = 0
        for sid, c in colls.items():
            hints, where = c.get("hints") or [""] * len(c["pieces"]), c.get("where") or [""] * len(c["pieces"])
            for i, p in enumerate(c["pieces"]):
                if not hints[i] and not where[i]:
                    nk = c["names"][i]
                    nm = strings.get(nk, {}).get("ru") if isinstance(strings.get(nk), dict) else main_ru.get(nk, nk)
                    print("%s\t%s\t%d/%d\t%s" % (sid, p, i + 1, len(c["pieces"]), nm or nk))
                    bare += 1
        print("bare pieces: %d" % bare)
        return
    tones, plot_tones, missing_tone_sounds = build_tones(places(plan), reg)
    targets = {a["target"] for a in acts.values()} | set(acts)
    for where, v in DID_USED:
        if v.lstrip("!") not in targets:
            err("%s: did %s is no act's target" % (where, v))
    for where, v in HEARD_USED:
        if v.lstrip("!") not in TOPICS:
            err("%s: heard %s is not a topic" % (where, v))
    offered = {tp for t in things for tp in t.get("topics", []) + acts[t["act"]].get("topics", [])}
    if offered:
        offered |= {tp for tp, rec in TOPICS.items() if rec.get("everywhere")}
    things.sort(key=lambda t: t["id"])
    used = {t["act"] for t in things}
    gen_strings = {}
    teleports = build_teleports(plan, things, strings, gen_strings)

    quests = CONTENT_EXTRA["quests"]
    qtext = open(QUESTS, encoding="utf-8").read()
    existing = [q["id"] for q in json.loads(qtext)["quests"]]
    ours = {q["id"] for q in quests}
    map_places = {p["id"] for p in load(MAP)["places"]}
    plot_ids = all_plot_ids(plan)
    check_quests(quests, acts, strings, items, plot_ids, map_places, [q for q in existing if q not in ours])
    stages_of = {q["id"]: [st["id"] for st in q.get("stages", [])] for q in json.loads(qtext)["quests"] + quests}
    for where, v in QUEST_USED:
        qid, _, st = v.partition(".")
        if qid not in stages_of:
            err("%s: quest %s is no quest" % (where, qid))
        elif st and st != "done" and st not in stages_of[qid]:
            err("%s: quest %s has no stage %s" % (where, qid, st))
    # every quest step a thing must make must have a thing in town that makes it, with its staff on that plot
    staff_of = {pl["id"]: {r[0] for r in pl["staff"]} for pl in places(plan)}
    things_in = collections.Counter(t["plot"] for t in things)
    for q in quests:
        for o in ([q["start_on"]] if q.get("start_on") else []) + [o for st in q["stages"] for o in st["objectives"]]:
            tgt = o.get("target", "")
            if o["event"] == "visit" and not things_in[tgt]:
                err("quest %s: visit %s: that plot has no things, nothing can report the visit" % (q["id"], tgt))
            if o["event"] != "do":
                continue
            match = (lambda x: x.startswith(tgt[:-1])) if tgt.endswith("*") else (lambda x: x == tgt)
            by = [t for t in things if any(match(x) for x in act_targets(acts, t["act"]))]
            ok = [t for t in by if acts[t["act"]]["needs_staff"] in ("", "*") or acts[t["act"]]["needs_staff"] in staff_of.get(t["plot"], ())]
            if not by:
                err("quest %s: no thing in town does %s" % (q["id"], tgt))
            elif not ok:
                err("quest %s: do %s: every thing that does it needs staff its plot does not have" % (q["id"], tgt))
    for k, r in sorted(rules.items()):
        if "/" in k and k not in RULES_USED:
            err("rule %s matches no thing (the id changed? fix or drop it)" % k)

    teleports += quest_dev(quests, things, acts, shops, plan, strings, gen_strings)
    teleports += dev_points(CONTENT_EXTRA["dev_points"], things, plan, strings, gen_strings)
    all_strings = dict(strings)
    for k, v in gen_strings.items():
        if k in all_strings:
            err("generated string %s clashes with a written one" % k)
        all_strings[k] = v

    # the summary
    print("%-14s %5s %5s  %-44s %4s %5s" % ("plot", "auto", "decl", "things by kind", "acts", "lines"))
    for pid, s in summary.items():
        kinds = " ".join("%s:%d" % (k, n) for k, n in sorted(s["kinds"].items()))
        print("%-14s %5d %5d  %-44s %4d %5d" % (pid, s["auto"], s["declared"], kinds[:44], len(s["acts"]), s["lines"]))
    n_auto = sum(1 for t in things if t.get("auto"))
    line_keys = {line_key(k) for a in acts.values() for k in a["lines"]}
    print("things %d (auto %d, declared %d; derived spots skipped: %s), acts %d (%d used), shops %d, teleports %d, strings %d "
          "(%d act lines), quests %d, collections %s, closed %d, games %d (things %d), regulars %d, texts %d (read on %d things)" % (len(things), n_auto, len(things) - n_auto, dict(skipped) or "none", len(acts), len(used),
                                         len(shops), len(teleports), len(all_strings), len(line_keys), len(quests),
                                         " ".join("%s:%d" % (k, len(v["pieces"])) for k, v in colls.items()) or "none",
                                         sum(1 for t in things if t.get("closed")), sum(1 for a in acts.values() if a.get("game")),
                                         sum(1 for t in things if acts[t["act"]].get("game")), len(regs), len(texts),
                                         sum(1 for t in things if acts[t["act"]].get("read"))))
    n_talk = sum(1 for t in things if t.get("topics") or acts[t["act"]].get("topics"))
    topic_lines = {line_key(l) for tp in TOPICS.values() for l in tp["lines"]}
    print("staff talk: %d topics (%d offered somewhere), %d answer lines, on %d things; tones %d on %d plots" % (
        len(TOPICS), len(offered), len(topic_lines), n_talk, len(tones), len(plot_tones)))
    print("lifts: %d doors with storey links" % n_lifts)
    check_pay(acts, texts, TOPICS, things)
    for tp in sorted(set(TOPICS) - offered):
        warnings.append("topic %s is offered by no thing in town" % tp)
    used_unknown = {sid: w for sid, w in unknown_sounds.items() if any(x.split("#")[0] in used for x in w)}
    print("sounds: %d ids the acts use play nothing (no soundscape pool): %s" % (len(used_unknown), " ".join(sorted(used_unknown))))
    for sid, w in sorted(missing_tone_sounds.items()):
        warnings.append("sound %s (%s) is not in the soundscape: silent until it exists" % (sid, ", ".join(w)))
    if "--sounds" in sys.argv:
        print("| id | status | where used (acts) |")
        print("|---|---|---|")
        for sid in sorted(set(used_unknown) | set(missing_tone_sounds)):
            w = used_unknown.get(sid, []) + missing_tone_sounds.get(sid, [])
            print("| `%s` | %s | %s%s |" % (sid, reg.get(sid, ("", "not in the soundscape"))[1], ", ".join(w[:5]), " +%d" % (len(w) - 5) if len(w) > 5 else ""))
    for w in warnings:
        print("warning:", w)
    for e in errors:
        print("ERROR:", e)
    if errors:
        print("%d errors" % len(errors))
        sys.exit(1)
    if check:
        print("check ok")
        return

    data = collections.OrderedDict()
    data["about"] = "Written by tools/city/interiors.py from the plan, the building exports and tools/city/content: do not edit by hand (docs/city_interiors.md)."
    data["things"] = things
    data["acts"] = collections.OrderedDict(sorted(acts.items()))
    data["shops"] = collections.OrderedDict(sorted(shops.items()))
    data["collections"] = colls
    data["regulars"] = regs
    data["texts"] = texts
    data["topics"] = collections.OrderedDict((k, TOPICS[k]) for k in sorted(TOPICS) if k in offered)
    data["tones"] = tones
    data["plot_tones"] = plot_tones
    if stays:
        data["stays"] = stays
    write(OUT_THINGS, dump_things(data))
    write(OUT_CUPS, json.dumps(collections.OrderedDict([
        ("about", "Written by tools/city/interiors.py from tools/city/content (\"tournaments\"): the clubs' weekly tournaments (Private/City/CityCupsModel.h)."),
        ("tournaments", cups)]), ensure_ascii=False, indent=1) + "\n")
    tp = collections.OrderedDict([("about", "Written by tools/city/interiors.py: x/y map metres (docs/world_map.md), z world cm (the floor, feet), yaw Unreal degrees."),
                                  ("teleports", teleports)])
    write(OUT_TELEPORTS, dump_things(tp))
    # a dev point's name key or a promenade trade's name is only the source of a teleport's words (dev.tp.city.*): the game
    # never asks for it, so it stays out of the table unless the data written here names it too
    written = dump_things(data) + json.dumps(cups, ensure_ascii=False) + dump_things(tp)
    for k in SOURCE_ONLY_NAMES:
        if '"%s"' % k not in written:
            all_strings.pop(k, None)
    for l in LANGS:
        table = collections.OrderedDict((k, all_strings[k][l]) for k in sorted(all_strings))
        write(os.path.join(OUT_STRINGS, "strings_%s.json" % l), json.dumps(table, ensure_ascii=False, indent=1) + "\n")
    new = merge_quests(qtext, quests)
    json.loads(new)
    write(QUESTS, new)


if __name__ == "__main__":
    main()
