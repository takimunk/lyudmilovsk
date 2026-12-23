#!/usr/bin/env python3
"""The pursuits of the town's life (docs/town_pursuits.md): things people carry and what they do with them, the circles
that meet every week, and what is worth stopping to watch.

Like tools/town/town_days.py this works on the generated files as they stand and is idempotent (tools/town/town_life.py
runs it after town_days.py):
    python3 tools/town/town_pursuits.py            add or refresh
    python3 tools/town/town_pursuits.py --check    exit 1 when the files are not as this script makes them
    python3 tools/town/town_pursuits.py --summary  who is in which circle

What it writes:
  Content/PeopleData/activities.json   the "things" list and the "pursuit_keys" block (before "activities"), the rows of
                                       ROWS (after town_days.py's last row, one a line) and the keys of PATCH on rows
                                       written by hand
  Content/PeopleData/circles.json      the circles and their members (chosen from townsfolk.json: the same people while
                                       the town is the same)
  Content/PeopleData/manners.json      the rows marked "from": "town_pursuits" (flowers in the hand of whoever has
                                       them; the rod, the brush, the knitting and the binoculars at the circles)

The keys are read by FWorld::LoadActivities / LoadCircles (Private/People/PeopleSim.cpp, PeoplePursuits.cpp).
Rows of other add-ons that take part (library_return, visit_home, chess_bench) are written by tools/town/town_days.py.
"""
import collections
import hashlib
import json
import math
import os
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DATA = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "PeopleData")
ACTIVITIES = os.path.join(DATA, "activities.json")
FOLK = os.path.join(DATA, "townsfolk.json")
PLACES = os.path.join(DATA, "town_places.json")
CIRCLES = os.path.join(DATA, "circles.json")
MANNERS = os.path.join(DATA, "manners.json")
OD = collections.OrderedDict

# what people carry. max: how many at most; keep: days it keeps; due: [min, max] days till it is due back; done_minutes:
# minutes of use after which it is done with; seed: the share who have one when the world begins (of whoever its errand
# is for, or of those with a like for seed_likes); daily: the share of those its errand is for who have one every
# morning without going for it (the town paper taken by post, which the hero's paper round carries: docs/rounds.md)
THINGS = [
    '{"id": "bread", "max": 2, "keep": 2, "seed": 0.45, "seed_likes": "feed_birds"}',
    '{"id": "book", "max": 1, "due": [7, 21], "done_minutes": 600, "seed": 0.7}',
    '{"id": "flowers", "max": 1, "keep": 1}',
    '{"id": "catch", "max": 1, "keep": 1}',
    '{"id": "sweet", "max": 1, "keep": 1}',     # a sweet from the weekend fair's tents (wfair_sweet, the fair's own wfair_buy)
    '{"id": "paper", "max": 1, "keep": 1, "daily": 0.4}',
]

ROWS = [
    # errands for a thing: "get" (its point is the thing), "for_want" (never for itself: a step on the way to what needs it)
    '{"id": "buy_bread", "places": ["shop", "market"], "slots": ["visit"], "pose": "stand", "minutes": [4, 9], "hours": [7, 19], "ages": [7, 200], "meets": {"hunger": 0.2, "social": 0.2}, "base": 0.3, "trait": "", "gives": {"thing": "bread", "n": 2}, "get": 1, "for_want": 1}',
    '{"id": "library_borrow", "places": ["library"], "slots": ["visit"], "pose": "stand", "minutes": [8, 16], "hours": [10, 19], "days": [0, 1, 2, 3, 4, 5], "ages": [8, 200], "meets": {"mind": 0.5, "social": 0.2}, "base": 0.15, "trait": "studious", "regulars": 0.5, "own_day": 0.4, "gives": "book", "get": 1}',
    '{"id": "buy_flowers", "places": ["market", "kiosk"], "slots": ["visit"], "pose": "stand", "minutes": [4, 9], "hours": [8, 18.5], "ages": [14, 200], "meets": {"social": 0.3}, "base": 1.2, "trait": "", "once": 1, "today": ["guest"], "gives": "flowers", "get": 1}',
    # a fish from the catch for the yard cats at their bowls
    '{"id": "treat_cats", "places": ["cat_feeder"], "slots": ["stand"], "pose": "stand", "minutes": [4, 9], "hours": [7, 21], "meets": {"nature": 0.5, "fun": 0.3}, "base": 0.25, "trait": "nature", "needs": "catch", "uses": "catch", "draws": 0.3}',
    # the circles' meetings: "circle" (only as their circle's meeting, round its hour, at its place)
    '{"id": "circle_anglers", "places": ["pier"], "slots": ["stand"], "pose": "look", "minutes": [100, 150], "hours": [5.5, 9], "meets": {"nature": 0.6, "social": 0.5, "fun": 0.3}, "base": 0.2, "trait": "nature", "circle": 1, "rain": "ok", "temp": [-8, 40], "gives": {"thing": "catch", "chance": 0.6}, "draws": 0.3}',
    '{"id": "circle_knit", "places": ["pond"], "slots": ["bench"], "pose": "sit", "minutes": [60, 100], "hours": [10, 13], "meets": {"social": 0.9, "fun": 0.4, "nature": 0.2}, "base": 0.2, "trait": "social", "circle": 1, "temp": [8, 40], "draws": 0.15}',
    '{"id": "circle_paint", "places": ["pier"], "slots": ["stand"], "pose": "look", "minutes": [80, 130], "hours": [9.5, 13], "daylight": 1, "meets": {"mind": 0.4, "nature": 0.5, "sun": 0.3, "fun": 0.3}, "base": 0.2, "trait": "nature", "circle": 1, "temp": [6, 40], "draws": 0.6}',
    '{"id": "circle_naturalists", "places": ["park"], "slots": ["stand"], "pose": "look", "minutes": [50, 80], "hours": [10, 13], "daylight": 1, "meets": {"nature": 0.8, "mind": 0.5, "fun": 0.4}, "base": 0.2, "trait": "nature", "circle": 1, "temp": [0, 40], "draws": 0.25}',
    '{"id": "circle_guitar", "places": ["bonfire"], "slots": ["fire_ring"], "pose": "stand", "minutes": [70, 120], "hours": [19, 22], "meets": {"social": 1.0, "fun": 0.8}, "base": 0.2, "trait": "social", "circle": 1, "face": "place", "temp": [7, 40], "draws": 0.5}',
    '{"id": "circle_choir", "places": ["choir_stand"], "slots": ["choir_seat"], "pose": "sit", "minutes": [80, 100], "hours": [18, 20.5], "meets": {"social": 0.9, "fun": 0.7, "mind": 0.3}, "base": 0.2, "trait": "social", "circle": 1, "rain": "ok"}',
]

# ---- company, gatherings and the birds' other feeders (docs/town_pursuits.md "Company", "Gatherings", "The birds' other
# feeders"). A block of its own, written after ROWS (the rows above keep their places; another block may follow this one).
#   seeds: sunflower seeds and millet from the market or a kiosk, for the pigeons on the square and the old ones' benches;
#   the swans at the pond: a grown-up who has a child of theirs (3 to 10) by takes them along ("company_kids"), with a bag
#   of grain from the market (the same "seeds": bought first);
#   lard: a piece of salo for the yard's bird feeders in a frost. "feed": the birds' feed (BirdsData/feeds.json) the game
#   throws before whoever does it (crumbs as somebody else's: no trust for the player); "company": how likely whoever sets
#   out for it asks one or two of theirs along (FWorld::FormCompany); "huddle": a gathering's chat only (FWorld::Socials).
COMPANY_THINGS = [
    '{"id": "seeds", "max": 2, "keep": 10}',
    '{"id": "lard", "max": 1, "keep": 6}',
]
COMPANY_ROWS = [
    '{"id": "buy_seeds", "places": ["market", "kiosk"], "slots": ["visit"], "pose": "stand", "minutes": [3, 7], "hours": [7, 18], "ages": [10, 200], "meets": {"social": 0.2}, "base": 0.3, "trait": "", "gives": {"thing": "seeds", "n": 2}, "get": 1, "for_want": 1}',
    '{"id": "feed_pigeons", "places": ["square"], "slots": ["stand"], "pose": "stand", "minutes": [8, 20], "hours": [8, 19], "ages": [6, 200], "daylight": 1, "temp": [-8, 40], "meets": {"nature": 0.6, "fun": 0.5, "social": 0.1}, "base": 0.25, "trait": "nature", "needs": "seeds", "uses": "seeds", "company": 0.3, "draws": 0.5, "feed": "feed_grain"}',
    '{"id": "seeds_bench", "places": ["bench", "fountain", "pond"], "slots": ["bench"], "pose": "sit", "minutes": [20, 40], "hours": [8, 12.5], "ages": [60, 200], "daylight": 1, "temp": [-10, 40], "meets": {"nature": 0.6, "sun": 0.2, "social": 0.1}, "base": 0.6, "trait": "nature", "regulars": 0.25, "once": 1, "needs": "seeds", "uses": "seeds", "draws": 0.4, "feed": "bird_feed"}',
    '{"id": "feed_swans", "places": ["pond"], "slots": ["bench"], "pose": "stand", "minutes": [10, 20], "hours": [9.5, 18.5], "ages": [20, 200], "daylight": 1, "temp": [2, 40], "meets": {"fun": 0.5, "nature": 0.6, "social": 0.2}, "base": 0.6, "trait": "nature", "once": 1, "needs": "seeds", "uses": "seeds", "company": 1, "company_kids": 1, "draws": 0.4, "feed": "feed_grain"}',
    '{"id": "toss_scraps", "places": ["pier", "stone_shore"], "slots": ["stand"], "pose": "stand", "minutes": [4, 9], "hours": [6, 20], "ages": [12, 200], "meets": {"fun": 0.3, "nature": 0.4}, "base": 0.3, "trait": "nature", "once": 1, "needs": "catch", "draws": 0.4, "feed": "scraps_fish"}',
    '{"id": "buy_lard", "places": ["market", "shop"], "slots": ["visit"], "pose": "stand", "minutes": [3, 7], "hours": [8, 18], "ages": [16, 200], "temp": [-40, 3], "meets": {"social": 0.1}, "base": 0.3, "trait": "", "gives": "lard", "get": 1, "for_want": 1}',
    '{"id": "hang_feeder", "places": ["laundry_line"], "slots": ["stand"], "pose": "stand", "minutes": [5, 12], "hours": [8.5, 16], "ages": [25, 200], "daylight": 1, "temp": [-30, 2], "meets": {"nature": 0.8, "fun": 0.3}, "base": 0.7, "trait": "nature", "regulars": 0.3, "once": 1, "needs": "lard", "uses": "lard", "draws": 0.3, "feed": "feed_suet"}',
    '{"id": "huddle_chat", "places": [], "pose": "talk", "minutes": [5, 18], "hours": [0, 24], "meets": {"social": 1.0, "fun": 0.3}, "base": 0.0, "trait": "social", "huddle": 1}',
    '{"id": "huddle_sit", "places": [], "pose": "sit", "minutes": [5, 18], "hours": [0, 24], "meets": {"social": 1.0, "fun": 0.3, "tired": 0.1}, "base": 0.0, "trait": "social", "huddle": 1}',
]
# keys put on the walks written by hand: whoever sets out on one may ask theirs along
COMPANY_PATCH = {
    "walk": {"company": 0.3},
    "stroll": {"company": 0.4},
    "night_walk": {"company": 0.3},
    "prom_evening_walk": {"company": 0.5},
}
# the toss of crumbs (seeds, grain, a fish's scraps) at the new feeders, stood or sat
COMPANY_MANNERS = [
    '{"id": "feed_birds", "poses": ["stand", "look", "sit"], "doing": ["feed_pigeons", "seeds_bench", "feed_swans", "toss_scraps"], "force": 1' + ', "from": "town_pursuits"}',
]
# ---- (the block ends)

IDS = [json.loads(r)["id"] for r in ROWS]
COMPANY_IDS = [json.loads(r)["id"] for r in COMPANY_ROWS]

# ======================================================================================================================
# circles-deeper: the circles over the weeks (docs/town_pursuits.md "The circles over the weeks"). Rows of their own,
# kept just after the last row of ROWS (circle_choir) in this order; and what each circle does in bad weather, on its
# day of the month, and with members who stop coming (CIRCLE_LIFE, written into circles.json by build_circles).
# ======================================================================================================================
CIRCLE_LIFE_ROWS = [
    # the weather's places ("weather" in CIRCLE_LIFE): under a roof, rain or no rain
    '{"id": "circle_anglers_tackle", "places": ["dance_floor"], "slots": ["watch_seat"], "pose": "sit", "minutes": [70, 110], "hours": [5.5, 10], "meets": {"social": 0.7, "mind": 0.3, "nature": 0.2}, "base": 0.2, "trait": "nature", "circle": 1, "rain": "ok"}',
    '{"id": "circle_knit_in", "places": ["dance_floor"], "slots": ["watch_seat"], "pose": "sit", "minutes": [60, 100], "hours": [10, 13.5], "meets": {"social": 0.9, "fun": 0.4}, "base": 0.2, "trait": "social", "circle": 1, "rain": "ok"}',
    '{"id": "circle_paint_in", "places": ["dance_floor"], "slots": ["watch_seat"], "pose": "sit", "minutes": [80, 120], "hours": [9.5, 13.5], "meets": {"mind": 0.5, "fun": 0.3, "social": 0.2}, "base": 0.2, "trait": "nature", "circle": 1, "rain": "ok"}',
    '{"id": "circle_naturalists_in", "places": ["school"], "slots": ["visit"], "pose": "stand", "minutes": [50, 80], "hours": [10, 13], "meets": {"mind": 0.7, "nature": 0.3, "fun": 0.4}, "base": 0.2, "trait": "nature", "circle": 1, "rain": "ok"}',
    '{"id": "circle_guitar_in", "places": ["choir_stand"], "slots": ["choir_seat"], "pose": "sit", "minutes": [70, 110], "hours": [19, 22.5], "meets": {"social": 1.0, "fun": 0.8}, "base": 0.2, "trait": "social", "circle": 1, "talk": 1, "rain": "ok"}',
    # the month's occasions ("occasion" in CIRCLE_LIFE): the anglers' contest, the knitters' scarves for the little ones at
    # the playground after school, the painters' show on the promenade, the naturalists' outing to the stony shore, the
    # guitar's long evening, the choir's concert at the Vaults
    '{"id": "circle_anglers_contest", "places": ["pier"], "slots": ["stand"], "pose": "look", "minutes": [150, 200], "hours": [5.5, 9], "meets": {"nature": 0.6, "social": 0.6, "fun": 0.5}, "base": 0.2, "trait": "nature", "circle": 1, "rain": "ok", "temp": [-8, 40], "gives": {"thing": "catch", "chance": 0.8}, "draws": 0.6}',
    '{"id": "circle_knit_scarves", "places": ["playground"], "slots": ["stand"], "pose": "stand", "minutes": [50, 80], "hours": [13.5, 16], "meets": {"social": 1.0, "fun": 0.5}, "base": 0.2, "trait": "social", "circle": 1, "temp": [-15, 40], "draws": 0.4}',
    '{"id": "circle_paint_show", "places": ["evening_promenade"], "slots": ["stand"], "pose": "stand", "minutes": [150, 200], "hours": [9.5, 13], "daylight": 1, "meets": {"social": 0.6, "mind": 0.4, "fun": 0.4, "sun": 0.2}, "base": 0.2, "trait": "nature", "circle": 1, "temp": [6, 40], "draws": 1.2}',
    '{"id": "circle_naturalists_trip", "places": ["stone_shore"], "slots": ["stand"], "pose": "look", "minutes": [100, 150], "hours": [10, 13], "daylight": 1, "meets": {"nature": 1.0, "mind": 0.5, "fun": 0.6}, "base": 0.2, "trait": "nature", "circle": 1, "temp": [0, 40], "draws": 0.25}',
    '{"id": "circle_guitar_long", "places": ["bonfire"], "slots": ["stand"], "pose": "stand", "minutes": [150, 200], "hours": [19, 22.5], "meets": {"social": 1.0, "fun": 0.9}, "base": 0.2, "trait": "social", "circle": 1, "talk": 1, "temp": [2, 40], "draws": 0.7}',
    '{"id": "circle_choir_concert", "places": ["choir_stand"], "slots": ["choir_seat"], "pose": "sit", "minutes": [100, 120], "hours": [17, 20], "meets": {"social": 1.0, "fun": 0.8, "mind": 0.3}, "base": 0.2, "trait": "social", "circle": 1, "rain": "ok"}',
    # who comes to look and listen while an occasion is on ("when": its condition, FWorld::CirclesNow sets it)
    '{"id": "circle_crowd_contest", "places": ["pier"], "slots": ["stand"], "pose": "look", "minutes": [20, 60], "hours": [6.5, 10.5], "ages": [6, 200], "meets": {"fun": 0.7, "social": 0.5, "nature": 0.4}, "base": 0.5, "trait": "nature", "when": "circle_contest", "rain": "ok"}',
    '{"id": "circle_crowd_scarves", "places": ["playground"], "slots": ["stand"], "pose": "stand", "minutes": [20, 45], "hours": [13.5, 16.5], "ages": [3, 9], "meets": {"fun": 0.8, "social": 0.6}, "base": 1.0, "trait": "social", "when": "circle_scarves"}',
    '{"id": "circle_crowd_show", "places": ["evening_promenade"], "slots": ["stand"], "pose": "look", "minutes": [10, 30], "hours": [10.5, 13.5], "ages": [8, 200], "meets": {"mind": 0.5, "fun": 0.6, "social": 0.3}, "base": 0.5, "trait": "studious", "when": "circle_show"}',
    '{"id": "circle_crowd_bonfire", "places": ["bonfire"], "slots": ["stand"], "pose": "stand", "minutes": [30, 90], "hours": [20, 23], "ages": [14, 45], "meets": {"social": 0.9, "fun": 0.8}, "base": 0.5, "trait": "social", "when": "circle_bonfire_night", "talk": 1, "temp": [2, 40]}',
    '{"id": "circle_crowd_concert", "places": ["dance_floor"], "slots": ["watch_seat"], "pose": "sit", "minutes": [60, 100], "hours": [17.75, 19.5], "ages": [10, 200], "meets": {"fun": 0.9, "social": 0.6, "mind": 0.3}, "base": 0.8, "trait": "social", "when": "circle_concert", "rain": "ok"}',
    '{"id": "circle_crowd_concert_stand", "places": ["dance_floor"], "slots": ["dance_spot"], "pose": "look", "minutes": [40, 90], "hours": [17.75, 19.5], "ages": [10, 70], "meets": {"fun": 0.9, "social": 0.6}, "base": 0.6, "trait": "social", "when": "circle_concert", "rain": "ok"}',
]
CIRCLE_LIFE_IDS = [json.loads(r)["id"] for r in CIRCLE_LIFE_ROWS]

# keys of ROWS' circle rows changed for the circles' life (the guitar keeps to the fire down to 2 C: the fire warms)
CIRCLE_LIFE_PATCH = {
    "circle_guitar": {"temp": [2, 40]},
}

# per circle (CIRCLE_DEFS' ids): "weather": where it meets instead when it rains at least "rain" mm/h, the wind blows
# at least "wind" m/s, or it is colder than "below" C (the first that fits; FWorld::CirclesNow decides it once its
# members are about to set out, and only ever sends a meeting under way indoors, never back out)
#
# "occasion": once a month, on the circle's last meeting day of the month ("day": "last"), or for the choir on the last
# festival day of the month's last ten days, else its last Thursday ("day": "festival"; the festivals the game's calendar
# has, weekly and triggered ones aside): "activity" at "place" from "hour" (the circle's own if none); "crowd" is the
# condition its onlookers' rows wait for, on from "crowd_hours"[0] to [1] hours after it begins. The weather's place
# comes first (by the occasion's own "rain", "wind", "below" when it has them: scarves are given out in the cold too):
# in a storm there is no contest that month.
# "months": the months it is held in (none: every month; the scarves in the cold months, the show and the long evening
# in the warm ones, as the circles' notices hang). "longer": minutes the occasion keeps them past a meeting's usual hour and a quarter (they stay to its end).
# "festival_more": minutes a meeting lasts longer when a festival is less than a week away (the choir rehearses).
CIRCLE_LIFE = {
    "anglers": {"weather": [{"rain": 4.0, "wind": 13.0, "below": -8.0, "activity": "circle_anglers_tackle", "place": "P-HALL-DANCE"}],
                "occasion": {"id": "contest", "day": "last", "longer": 90, "activity": "circle_anglers_contest", "place": "S-PIER-HEAD", "crowd": "circle_contest", "crowd_hours": [0.25, 3.0]}},
    "knitters": {"weather": [{"rain": 0.25, "below": 8.0, "activity": "circle_knit_in", "place": "P-HALL-DANCE"}],
                 "occasion": {"id": "scarves", "day": "last", "months": [9, 10, 11, 12, 1, 2, 3, 4], "activity": "circle_knit_scarves", "place": "S-PLAYGROUND", "hour": 14.0, "crowd": "circle_scarves", "crowd_hours": [0.0, 1.5],
                              "rain": 0.25, "below": -15.0}},
    "painters": {"weather": [{"rain": 0.25, "wind": 14.0, "below": 6.0, "activity": "circle_paint_in", "place": "P-HALL-DANCE"}],
                 "occasion": {"id": "show", "day": "last", "longer": 90, "months": [4, 5, 6, 7, 8, 9, 10], "activity": "circle_paint_show", "place": "S-PROM-EVENING", "crowd": "circle_show", "crowd_hours": [0.25, 3.0]}},
    "naturalists": {"weather": [{"rain": 1.0, "wind": 15.0, "below": 0.0, "activity": "circle_naturalists_in", "place": "P-SCHOOL"}],
                    "occasion": {"id": "trip", "day": "last", "longer": 60, "activity": "circle_naturalists_trip", "place": "S-BEACH-STONES"}},
    "guitar": {"weather": [{"rain": 0.1, "wind": 14.0, "below": 2.0, "activity": "circle_guitar_in", "place": "P-HALL-CHOIR"}],
               "occasion": {"id": "long", "day": "last", "longer": 100, "months": [5, 6, 7, 8, 9], "activity": "circle_guitar_long", "place": "S-BONFIRE", "crowd": "circle_bonfire_night", "crowd_hours": [0.0, 3.0]}},
    "choir": {"occasion": {"id": "concert", "day": "festival", "longer": 45, "activity": "circle_choir_concert", "place": "P-HALL-CHOIR", "hour": 18.0, "crowd": "circle_concert", "crowd_hours": [-0.25, 1.75]},
              "festival_more": 40},
}
# Who takes a place in a circle that falls free (PeopleSim's roster, docs/town_pursuits.md "Absent members"): so many
# of the town who fit the circle and are in none, in turn; a member who drops out goes to the end of the line.
CIRCLE_RESERVES = 3


def circle_reserves(circles, folk, old):
    """Each circle's "reserves": who would come in, those of the town made before first while they still fit."""
    people = [p for p in folk if p.get("town") and "stay" not in p and not p.get("night_job") and p.get("home")]
    by_key = {p["key"]: p for p in people}
    taken = set(k for c in circles for k in c["members"])
    old_res = {c["id"]: c.get("reserves", []) for c in old}
    acts = {json.loads(r)["id"]: json.loads(r) for r in ROWS}
    for c, (cid, act, place, days, hour, count, who, more) in zip(circles, CIRCLE_DEFS):
        length = acts[act]["minutes"][1] / 60.0
        fits = lambda p: p["key"] not in taken and who(p) and not busy(p, days, hour, length) and (cid != "naturalists" or p["age"] <= 14)
        res = [k for k in old_res.get(cid, []) if k in by_key and fits(by_key[k])][:CIRCLE_RESERVES]
        taken.update(res)
        for p in sorted((p for p in people if fits(p)), key=lambda p: (-(more(p) + 0.8 * rank(cid, p["key"])), p["key"])):
            if len(res) >= CIRCLE_RESERVES:
                break
            res.append(p["key"])
            taken.add(p["key"])
        c["reserves"] = res
    return circles


# ================================================================================================ end of circles-deeper

# the weekend fair's (one a line, at the very end of the list, after circles-deeper's: rows put in the middle move every
# later row's index, and the town's hashes with them)
FAIR_ROWS = [
    # the weekend fair on the promenade (tools/town/weekend_fair.py, docs/weekend_fair.md; "when": StreetLifeModel.h's
    # conditions): a sweet from one of its tents while it is open (an errand only on the way to eating it; a child of
    # 8 to 13 only with a grown-up of theirs by; "treat": the grown-up's sweet comes with one for each child of theirs by),
    # eaten on a promenade bench while the fair stands
    '{"id": "wfair_sweet", "places": ["wfair_stall"], "slots": ["visit"], "pose": "stand", "minutes": [2, 4], "hours": [10.2, 21.6], "ages": [8, 200], "meets": {"hunger": 0.3, "fun": 0.3}, "base": 0.2, "trait": "", "when": "wfair_open", "gives": "sweet", "get": 1, "for_want": 1, "kids_with": 1, "treat": 1, "gives_at": ["P-WFAIR-APPLE", "P-WFAIR-COTTON", "P-WFAIR-SWEETS"]}',
    '{"id": "eat_sweet", "places": ["promenade"], "slots": ["bench"], "pose": "sit", "minutes": [6, 14], "hours": [10.3, 22.4], "ages": [3, 200], "meets": {"hunger": 0.3, "fun": 0.5, "social": 0.3, "sun": 0.2}, "base": 0.3, "trait": "social", "when": "wfair_out", "needs": "sweet", "uses": "sweet", "talk": 1}',
    # the household's afternoon and evening at the fair ("family": a grown-up of a home with children takes them along,
    # they walk the lane together; under the garlands from dusk), and friends met there ("friends")
    '{"id": "wfair_family_day", "places": ["wfair"], "slots": ["stand"], "pose": "walk", "minutes": [40, 90], "hours": [11, 16.5], "ages": [3, 200], "meets": {"fun": 0.9, "social": 0.7, "sun": 0.2}, "costs": {"tired": 0.02}, "base": 0.25, "trait": "social", "when": "wfair_open", "wander": 1, "wander_m": [4, 30], "wander_pause": [20, 80], "family": 1}',
    '{"id": "wfair_family_eve", "places": ["wfair"], "slots": ["stand"], "pose": "walk", "minutes": [40, 80], "hours": [16.5, 21.3], "ages": [3, 200], "meets": {"fun": 0.9, "social": 0.8, "nature": 0.3}, "costs": {"tired": 0.02}, "base": 0.5, "trait": "social", "when": "wfair_eve", "wander": 1, "wander_m": [4, 30], "wander_pause": [20, 80], "family": 1}',
    '{"id": "wfair_friends", "places": ["wfair"], "slots": ["snack_spot"], "pose": "stand", "minutes": [20, 45], "hours": [12, 21.5], "ages": [14, 75], "meets": {"social": 1.0, "fun": 0.6}, "base": 0.1, "trait": "social", "when": "wfair_open", "talk": 1, "friends": 1}',
]
FAIR_IDS = [json.loads(r)["id"] for r in FAIR_ROWS]

# the morning paper (docs/town_paper.md "Residents' morning paper"): bought at a kiosk by those who don't take it by post
# (the thing "paper", "daily": their share has it every morning). At the very end, after the fair's, for the same reason.
PAPER_ROWS = [
    '{"id": "buy_paper", "places": ["kiosk"], "slots": ["visit"], "pose": "stand", "minutes": [2, 5], "hours": [6.5, 11.5], "ages": [30, 200], "meets": {"social": 0.25, "mind": 0.1}, "base": 0.2, "trait": "", "gives": "paper", "get": 1, "for_want": 1}',
]
PAPER_IDS = [json.loads(r)["id"] for r in PAPER_ROWS]

# keys put on rows written by hand (never on another add-on's rows: it would write them back)
PATCH = {
    "feed_birds": {"needs": "bread", "uses": "bread", "draws": 0.5},
    "read_bench": {"with": {"book": 0.3}},
    "read_home": {"with": {"book": 0.0}},
    "fish_shore": {"gives": {"thing": "catch", "chance": 0.35}, "draws": 0.3},
    "eat_home": {"uses": "catch"},
    "sketch_yard": {"draws": 0.5},
    "paint_island": {"draws": 0.5},
    "fly_kite": {"draws": 0.5},
    "beach_castle": {"draws": 0.3},
}

# keys on rows another add-on writes (tools/town/weekend_fair.py runs after this script and writes its rows whole): one
# block "pursuit_keys" before "activities", read by FWorld::LoadActivities. The fair's rides and games draw passers-by to
# stop and watch; nobody under 14 rides, plays or buys at a tent there without a grown-up of their home by, and a grown-up
# buying at a tent gets one for each child of theirs by ("treat"); a sweet comes only from the tents that sell them
# ("gives_at": weekend_fair.py's STALLS candy apples, candy floss, lollipops and nuts; not the tea tent nor the balloons')
SWEET_TENTS = ["P-WFAIR-APPLE", "P-WFAIR-COTTON", "P-WFAIR-SWEETS"]
PURSUIT_KEYS = OD([
    ("wfair_ride_chain", {"draws": 0.5, "kids_with": 1}),
    ("wfair_ride_boats", {"draws": 0.4, "kids_with": 1}),
    ("fair_ride_carousel", {"draws": 0.4, "kids_with": 1}),
    ("fair_ride_wheel", {"draws": 0.3, "kids_with": 1}),
    ("wfair_game", {"draws": 0.4, "kids_with": 1}),
    ("wfair_buy", {"kids_with": 1, "treat": 1, "gives_at": SWEET_TENTS}),
])

# the circles: who (a predicate and what counts for more), how many, when and where
#   id, activity, place, weekdays (0 Monday), hour, how many, who
CIRCLE_DEFS = [
    ("anglers", "circle_anglers", "S-PIER-HEAD", [5], 6.5, 7,
     lambda p: p["age"] >= 30 and p.get("occupation") != "fisherman" and p["wake"] <= 6.6,
     lambda p: p.get("likes", {}).get("fish_shore", 0) + p["temper"]["nature"]),
    ("knitters", "circle_knit", "S-POND", [1, 4], 11.0, 6,
     lambda p: p.get("female") and p["age"] >= 55,
     lambda p: p["temper"]["social"]),
    ("painters", "circle_paint", "S-PIER-HEAD", [6], 10.5, 5,
     lambda p: p["age"] >= 16,
     lambda p: (3 if p.get("occupation") == "artist" else 0) + p["temper"]["nature"] + p["temper"]["studious"]),
    ("naturalists", "circle_naturalists", "S-PARK", [5], 11.0, 7,
     lambda p: 8 <= p["age"] <= 14 or (p.get("occupation") in ("teacher", "researcher") and 28 <= p["age"] <= 65),
     lambda p: p["temper"]["nature"]),
    ("guitar", "circle_guitar", "S-BONFIRE", [4, 5], 20.0, 7,
     lambda p: 15 <= p["age"] <= 28 and p["bed"] >= 22.5,
     lambda p: (2 if p.get("occupation") in ("student", "musician") else 0) + p["temper"]["social"]),
    # (the Surf choir of the club boards' notice: "rehearsals on Thursdays at seven", tools/paper/strings_src.py)
    ("choir", "circle_choir", "P-HALL-CHOIR", [3], 19.0, 12,
     lambda p: 25 <= p["age"] <= 75,
     lambda p: (2 if p.get("occupation") in ("musician", "teacher") else 0) + p["temper"]["social"]),
]

MANNER_MARK = ', "from": "town_pursuits"}'
# flowers go first among the things carried (a forced row: the first that fits wins); the circles' own before the reactions
MANNERS_FIRST = [
    '{"id": "carry_bag", "poses": ["walk", "stand", "look"], "has": "flowers", "going": ["visit_home"], "ages": [14, 200], "force": 1, "prop": "flowers"' + MANNER_MARK,
]
MANNERS_LAST = [
    '{"id": "fish", "poses": ["look"], "doing": ["circle_anglers"], "force": 1, "prop": "rod"' + MANNER_MARK,
    '{"id": "paint", "poses": ["look"], "doing": ["circle_paint"], "force": 1, "prop": "brush"' + MANNER_MARK,
    '{"id": "guitar", "poses": ["stand"], "doing": ["circle_guitar", "busk"], "lead": 1, "force": 1, "prop": "guitar"' + MANNER_MARK,
    '{"id": "sway", "poses": ["stand"], "doing": ["circle_guitar"], "seconds": [20, 60], "weight": 6.0, "cooldown": 20' + MANNER_MARK,
    '{"id": "clap", "poses": ["stand"], "doing": ["circle_guitar"], "seconds": [6, 14], "weight": 2.0, "cooldown": 60' + MANNER_MARK,
    '{"id": "knit", "poses": ["sit"], "doing": ["circle_knit"], "rain": 0, "seconds": [240, 700], "weight": 9.0, "cooldown": 40, "prop": "knitting"' + MANNER_MARK,
    '{"id": "binoculars", "poses": ["look"], "doing": ["circle_naturalists"], "seconds": [10, 30], "weight": 8.0, "cooldown": 12, "prop": "binoculars"' + MANNER_MARK,
]


def build_activities(text):
    lines = text.split("\n")
    # the things: one block before "activities"
    lines = [l for l in lines if not l.startswith('  "things": [') and not l.startswith('  "pursuit_keys": {')]
    start = next(n for n, l in enumerate(lines) if l.startswith('  "activities": ['))
    things = ['  "things": [' + ", ".join(THINGS + COMPANY_THINGS) + "],", '  "pursuit_keys": ' + json.dumps(PURSUIT_KEYS) + ","]
    lines[start:start] = things
    have = {i: next((n for n, l in enumerate(lines) if l.lstrip().startswith('{"id": "%s"' % i)), -1) for i in IDS}
    if all(n >= 0 for n in have.values()):
        # each row stays where it stands, with its comma as it is
        for i, r in zip(IDS, ROWS):
            lines[have[i]] = "    " + r + ("," if lines[have[i]].rstrip().endswith(",") else "")
    else:
        # after town_days.py's last row (the birthday's cake): never the last row of the file
        lines = [l for l in lines if not any(l.lstrip().startswith('{"id": "%s"' % i) for i in IDS)]
        at = next(n for n, l in enumerate(lines) if '"id": "buy_cake"' in l)
        if not lines[at].rstrip().endswith(","):
            raise SystemExit("town_pursuits: buy_cake is the file's last row (run tools/town/town_days.py first)")
        lines[at + 1:at + 1] = ["    " + r + "," for r in ROWS]
    # the company block: after the last of ROWS, each row where it stands once it is there
    have = {i: next((n for n, l in enumerate(lines) if l.lstrip().startswith('{"id": "%s"' % i)), -1) for i in COMPANY_IDS}
    if all(n >= 0 for n in have.values()):
        for i, r in zip(COMPANY_IDS, COMPANY_ROWS):
            lines[have[i]] = "    " + r + ("," if lines[have[i]].rstrip().endswith(",") else "")
    else:
        lines = [l for l in lines if not any(l.lstrip().startswith('{"id": "%s"' % i) for i in COMPANY_IDS)]
        at = next(n for n, l in enumerate(lines) if l.lstrip().startswith('{"id": "%s"' % IDS[-1]))
        lines[at + 1:at + 1] = ["    " + r + "," for r in COMPANY_ROWS]
    # circles-deeper: the circles' own rows, each where it stands, else all of them at the end of the list (so no row
    # already there changes its index: the life hashes some choices by it)
    have = {i: next((n for n, l in enumerate(lines) if l.lstrip().startswith('{"id": "%s"' % i)), -1) for i in CIRCLE_LIFE_IDS}
    if all(n >= 0 for n in have.values()):
        for i, r in zip(CIRCLE_LIFE_IDS, CIRCLE_LIFE_ROWS):
            lines[have[i]] = "    " + r + ("," if lines[have[i]].rstrip().endswith(",") else "")
    else:
        lines = [l for l in lines if not any(l.lstrip().startswith('{"id": "%s"' % i) for i in CIRCLE_LIFE_IDS)]
        start = next(n for n, l in enumerate(lines) if l.startswith('  "activities": ['))
        end = next(n for n in range(start, len(lines)) if lines[n].startswith("  ]"))
        last = end - 1
        if not lines[last].rstrip().endswith(","):
            lines[last] = lines[last].rstrip() + ","
        lines[end:end] = ["    " + r + ("," if k + 1 < len(CIRCLE_LIFE_ROWS) else "") for k, r in enumerate(CIRCLE_LIFE_ROWS)]
    # the weekend fair's: each where it stands, else all of them at the very end of the list (after circles-deeper's;
    # so no row already there changes its index)
    have = {i: next((n for n, l in enumerate(lines) if l.lstrip().startswith('{"id": "%s"' % i)), -1) for i in FAIR_IDS}
    if all(n >= 0 for n in have.values()):
        for i, r in zip(FAIR_IDS, FAIR_ROWS):
            lines[have[i]] = "    " + r + ("," if lines[have[i]].rstrip().endswith(",") else "")
    else:
        lines = [l for l in lines if not any(l.lstrip().startswith('{"id": "%s"' % i) for i in FAIR_IDS)]
        start = next(n for n, l in enumerate(lines) if l.startswith('  "activities": ['))
        end = next(n for n in range(start, len(lines)) if lines[n].startswith("  ]"))
        last = end - 1
        if not lines[last].rstrip().endswith(","):
            lines[last] = lines[last].rstrip() + ","
        lines[end:end] = ["    " + r + ("," if k + 1 < len(FAIR_ROWS) else "") for k, r in enumerate(FAIR_ROWS)]
    # the morning paper's: each where it stands, else at the very end (after the fair's)
    have = {i: next((n for n, l in enumerate(lines) if l.lstrip().startswith('{"id": "%s"' % i)), -1) for i in PAPER_IDS}
    if all(n >= 0 for n in have.values()):
        for i, r in zip(PAPER_IDS, PAPER_ROWS):
            lines[have[i]] = "    " + r + ("," if lines[have[i]].rstrip().endswith(",") else "")
    else:
        lines = [l for l in lines if not any(l.lstrip().startswith('{"id": "%s"' % i) for i in PAPER_IDS)]
        start = next(n for n, l in enumerate(lines) if l.startswith('  "activities": ['))
        end = next(n for n in range(start, len(lines)) if lines[n].startswith("  ]"))
        last = end - 1
        if not lines[last].rstrip().endswith(","):
            lines[last] = lines[last].rstrip() + ","
        lines[end:end] = ["    " + r + ("," if k + 1 < len(PAPER_ROWS) else "") for k, r in enumerate(PAPER_ROWS)]
    for n, l in enumerate(lines):
        s = l.strip()
        if not s.startswith('{"id": '):
            continue
        comma = s.endswith(",")
        row = json.loads(s[:-1] if comma else s, object_pairs_hook=OD)
        patch = dict(PATCH.get(row["id"], CIRCLE_LIFE_PATCH.get(row["id"], {})), **COMPANY_PATCH.get(row["id"], {}))
        if patch:
            row.update(patch)
            lines[n] = "    " + json.dumps(row, ensure_ascii=False) + ("," if comma else "")
    return "\n".join(lines)


def rank(circle, key):
    return int(hashlib.sha1((circle + "/" + key).encode()).hexdigest()[:8], 16) / 0xFFFFFFFF


def busy(p, days, hour, hours_len):
    """A duty on one of the days that cuts into the meeting, or the meeting outside their waking day."""
    lo, hi = hour - 0.75, hour + hours_len
    if p["wake"] > lo or (p["bed"] if p["bed"] > 12 else p["bed"] + 24) < hi + 0.5:
        return True
    for d in p.get("duties", []):
        if "stay_day" in d or not set(d.get("days", range(7))) & set(days):
            continue
        a, b = d["hours"]
        if "sun" in d:
            # hours counted from the sunrise or the sunset: wherever that falls in the year (the Baltic's 54 N)
            a, b = (a + 3.5, b + 8.75) if d["sun"] == "rise" else (a + 15.5, b + 21.5)
        if b < a:
            b += 24
        if a < hi and b > lo:
            return True
    return False


def build_circles(folk, places, old):
    """The circles with their members. Whoever was a member stays one while they still fit (a town made again keeps what
    it can); free places go to the best of the rest by the circle's own order."""
    ids = set(p["id"] for p in places)
    acts = {json.loads(r)["id"]: json.loads(r) for r in ROWS}
    taken = set()
    out = []
    people = [p for p in folk if p.get("town") and "stay" not in p and not p.get("night_job") and p.get("home")]
    by_key = {p["key"]: p for p in people}
    old_members = {c["id"]: c.get("members", []) for c in old}
    for cid, act, place, days, hour, count, who, more in CIRCLE_DEFS:
        if place not in ids:
            raise SystemExit("town_pursuits: no place %s for the circle %s" % (place, cid))
        length = acts[act]["minutes"][1] / 60.0
        fits = lambda p: p["key"] not in taken and who(p) and not busy(p, days, hour, length)
        members = [k for k in old_members.get(cid, []) if k in by_key and fits(by_key[k])][:count]
        taken.update(members)
        rest = sorted((p for p in people if fits(p)), key=lambda p: (-(more(p) + 0.8 * rank(cid, p["key"])), p["key"]))
        if cid == "naturalists":
            # a grown-up leads the children: one leader, the rest children
            have_leader = any(by_key[k]["age"] > 14 for k in members)
            kids = [p for p in rest if p["age"] <= 14]
            leaders = [p for p in rest if p["age"] > 14]
            members = [k for k in members if by_key[k]["age"] <= 14 or have_leader]
            add = ([] if have_leader or not leaders else [leaders[0]]) + kids
            for p in add:
                if len(members) >= count:
                    break
                members.append(p["key"])
        else:
            for p in rest:
                if len(members) >= count:
                    break
                members.append(p["key"])
        taken.update(members)
        out.append(OD([("id", cid), ("activity", act), ("place", place), ("days", days), ("hour", hour), ("members", members)]))
    # circles-deeper: what each circle does over the weeks (CIRCLE_LIFE)
    life_ids = set(IDS) | set(CIRCLE_LIFE_IDS)
    for c in out:
        for k, v in CIRCLE_LIFE.get(c["id"], {}).items():
            for alt in v if k == "weather" else [v] if k == "occasion" else []:
                if alt["place"] not in ids or alt["activity"] not in life_ids:
                    raise SystemExit("town_pursuits: %s: no place %s or activity %s" % (c["id"], alt["place"], alt["activity"]))
            c[k] = v
    return circle_reserves(out, folk, old)


def book_titles():
    """The library's works a resident may be seen with (tools/books/catalog.json): those whose title is short enough to be
    said in a line in every language, and has its words (book.title.<work>, tools/reading/build_reading.py)."""
    works = json.load(open(os.path.join(ROOT, "tools", "books", "catalog.json"), encoding="utf-8"))["works"]
    words = json.load(open(os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "Localization", "reading", "strings_ru.json"), encoding="utf-8"))
    out = []
    for w in sorted(works):
        t = works[w]["canon"]["title"]
        if all(t.get(l) for l in ("ru", "en", "ja")) and len(t["ru"]) <= 26 and len(t["en"]) <= 28 and len(t["ja"]) <= 13 and "book.title." + w in words:
            out.append(w)
    return out


def build_places(text):
    """The bonfire place gets a ring to stand in round the fire (kind fire_ring: nine spots 2.4 m from its middle, each
    turned to it, each off the crowd's spots), for the guitar's circle; the place's own spots (the holidays' crowd) stay."""
    pd = json.loads(text, object_pairs_hook=OD)
    for p in pd["places"]:
        if p["id"] != "S-BONFIRE":
            continue
        p["slots"] = [sl for sl in p["slots"] if sl.get("kind") != "fire_ring"]
        cx, cy, cz = p["pos"]
        crowd = [sl["pos"] for sl in p["slots"] if sl.get("pos")]
        for k in range(9):
            # (a little round the ring off the crowd's spots: two on one point stand in one body, check_slot_spacing.py)
            for turn in (0.0, 6.0, -6.0, 12.0, -12.0, 18.0, -18.0):
                a = math.radians(20.0 + k * 40.0 + turn)
                x, y = cx + 2.4 * math.cos(a), cy + 2.4 * math.sin(a)
                if all(math.hypot(x - q[0], y - q[1]) >= 0.5 for q in crowd):
                    break
            p["slots"].append(OD([("kind", "fire_ring"), ("yaw", round(math.degrees(math.atan2(cy - y, cx - x)), 1)), ("height", 0.0),
                                  ("pos", [round(x, 3), round(y, 3), cz]), ("capacity", 1)]))
    return json.dumps(pd, ensure_ascii=False, indent=1) + "\n"


def circles_text(circles):
    doc = ("The circles (docs/town_pursuits.md; written by tools/town/town_pursuits.py): people who meet every week at the same "
           "place for the same thing. days: weekdays (0 Monday); hour: when they meet; members: townsfolk.json keys. "
           "titles: what a thing somebody carries is (a library book: one of these works, its title the text book.title.<id>).")
    lines = ["{", '  "_doc": %s,' % json.dumps(doc), '  "circles": [']
    lines += ["    " + json.dumps(c, ensure_ascii=False) + ("," if n + 1 < len(circles) else "") for n, c in enumerate(circles)]
    lines += ["  ],", '  "titles": {"book": {"key": "book.title.", "ids": %s}}' % json.dumps(book_titles()), "}", ""]
    return "\n".join(lines)


def build_manners(text):
    lines = [l for l in text.split("\n") if not l.rstrip().rstrip(",").endswith(MANNER_MARK)]
    first = next(n for n, l in enumerate(lines) if l.lstrip().startswith('{"id": "carry_bag"'))
    lines[first:first] = ["    " + r + "," for r in MANNERS_FIRST + COMPANY_MANNERS]
    # (before the weekend fair's rows, which tools/town/weekend_fair.py keeps just before the ship's, which
    # tools/ship/cruise_people.py keeps just before the reactions at the end: so neither moves the other's)
    last = next(n for n, l in enumerate(lines) if '"from": "weekend_fair"' in l or '"from": "cruise_people"' in l
                or l.lstrip().startswith('{"id": "wave", "react": 1'))
    lines[last:last] = ["    " + r + "," for r in MANNERS_LAST]
    # the habit feeder on a bench throws crumbs only with bread in the pocket
    for n, l in enumerate(lines):
        if '"id": "feed_birds"' in l and '"habit": "feeder", ' in l and '"has"' not in l:
            lines[n] = l.replace('"habit": "feeder", ', '"habit": "feeder", "has": "bread", ')
    return "\n".join(lines)


def main():
    acts = open(ACTIVITIES, encoding="utf-8").read()
    acts_out = build_activities(acts)
    json.loads(acts_out)
    folk = json.load(open(FOLK, encoding="utf-8"), object_pairs_hook=OD)["people"]
    places = json.load(open(PLACES, encoding="utf-8"))["places"]
    old_text = open(CIRCLES, encoding="utf-8").read() if os.path.exists(CIRCLES) else ""
    old = json.loads(old_text)["circles"] if old_text else []
    circles = build_circles(folk, places, old)
    circles_out = circles_text(circles)
    manners = open(MANNERS, encoding="utf-8").read()
    manners_out = build_manners(manners)
    json.loads(manners_out)
    places_text = open(PLACES, encoding="utf-8").read()
    places_out = build_places(places_text)
    if "--summary" in sys.argv:
        by_key = {p["key"]: p for p in folk}
        for c in circles:
            print("%s (%s at %s, days %s, %.2f):" % (c["id"], c["activity"], c["place"], c["days"], c["hour"]))
            for k in c["members"]:
                p = by_key[k]
                print("    %-28s %2d %s %s" % (k, p["age"], "f" if p.get("female") else "m", p.get("occupation", "")))
    changed = [n for n, a, b in (("activities.json", acts, acts_out), ("circles.json", old_text, circles_out), ("manners.json", manners, manners_out),
                                    ("town_places.json", places_text, places_out)) if a != b]
    if "--check" in sys.argv:
        if changed:
            print("town_pursuits: %s not up to date (python3 tools/town/town_pursuits.py)" % ", ".join(changed))
            sys.exit(1)
        print("town_pursuits: activities.json, circles.json, manners.json, town_places.json are up to date")
        return
    for path, text, out in ((ACTIVITIES, acts, acts_out), (CIRCLES, old_text, circles_out), (MANNERS, manners, manners_out), (PLACES, places_text, places_out)):
        if text != out:
            with open(path, "w", encoding="utf-8") as f:
                f.write(out)
    print("town pursuits: %d things, %d rows, %d rows patched, %d circles (%s)" % (
        len(THINGS), len(ROWS) + len(FAIR_ROWS), len(PATCH), len(circles), ", ".join("%s %d" % (c["id"], len(c["members"])) for c in circles)))


if __name__ == "__main__":
    main()
