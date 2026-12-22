#!/usr/bin/env python3
"""Looks for the town's residents: one seeded appearance per townsperson (no bpy; build_residents.py builds them).

    python3 blender/residents/looks.py [--townsfolk PATH] [--names PATH] [--people [PATH]] [--seed N] [--out PATH] [--summary]

Input: Content/PeopleData/townsfolk.json (tools/town/town_life.py: key, age, female, household, occupation, temper) and
tools/town/names.json (the origin of every given name and surname). Output: blender/residents/cache/looks.json (every
look, what build_residents.py reads) and Content/PeopleData/town_looks.json (key -> model, what the game reads).

A look is fixed by the generator seed and the person's key, so regenerating the town keeps everybody's face as long as
they keep their key, age and sex. What it decides:
- body: MakeHuman macros (sex, the real age, weight, muscle, height, proportions) and ancestry (the african/asian/
  caucasian mix of MakeHuman), loosely after the origins of their surname and given name, with plenty of chance;
- face: ~30 "genes" (nose, mouth, chin, cheeks, eyes, ears, head shape...) mapped to MakeHuman's modelling targets;
  children are their parents' mix (same household and surname) plus a little of their own, so families look alike;
- skin (MakeHuman skins by age band, ancestry and sex) with a small tone shift, iris colour, eyebrows, eyelashes;
- hair style and colour (greying with age, now and then dyed), beard or moustache, glasses;
- clothes by job, age and style (blender/residents/wardrobe.py) with colours from palettes, a coat now and then;
- accessories (blender/residents/accessories.py: caps, headscarves, bags, string bags, aprons, a cane).

Named people of Content/PeopleData/people.json get models from the generator too, drawn the same way from their key:
- those listed in CAST (nobody made one by hand), with what their story fixes (origin, hair, clothes, accessories); the
  model takes the name of their "body" (Khuazhev_aslan: /Game/Characters/Humans/Khuazhev_aslan), so the game, their lines
  and their quests find them as before;
- those whose "mesh" is Town/R_<key>: a free stand-in until their own "body" is made (the North's people, docs/north.md).
Both go into town_looks.json under their key (no t_), so the build, check_export and the import take them.
"""
import argparse
import hashlib
import json
import os
import random
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import wardrobe as W  # noqa: E402

PEOPLE = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "PeopleData")
SEED = 20261106
VERSION = 1            # bump when the meaning of a look changes (forces a rebuild of every model)

# ------------------------------------------------------------------------------------------- ancestry

# name origin -> MakeHuman ancestry mix (african, asian, caucasian) and a skin tone shift (1 = the skin as painted)
ORIGIN_MIX = {
    **{o: ((0.0, 0.02, 0.98), 1.0) for o in ("ru", "ua", "by", "pl", "cz", "lt", "lv", "fi", "ee", "se", "no", "dk",
                                             "de", "nl", "gb", "ie", "sc", "hu")},
    **{o: ((0.02, 0.0, 0.98), 0.96) for o in ("fr", "it", "es", "pt", "gr", "ar")},
    **{o: ((0.0, 0.95, 0.05), 1.0) for o in ("jp", "cn", "kr")},
    "vn": ((0.0, 0.9, 0.1), 0.95), "ph": ((0.05, 0.85, 0.1), 0.9),
    "kz": ((0.0, 0.6, 0.4), 0.97),
    **{o: ((0.08, 0.02, 0.9), 0.88) for o in ("ge", "am", "az", "tr", "ir", "il")},
    "eg": ((0.15, 0.0, 0.85), 0.82), "in": ((0.25, 0.1, 0.65), 0.75),
    "ng": ((0.95, 0.0, 0.05), 1.0), "gh": ((0.95, 0.0, 0.05), 1.0), "et": ((0.8, 0.0, 0.2), 1.0),
    "br": ((0.35, 0.1, 0.55), 0.9), "mx": ((0.1, 0.35, 0.55), 0.88), "us": None,   # us: anyone
}
WORLD = [((0.0, 0.02, 0.98), 1.0), ((0.0, 0.95, 0.05), 1.0), ((0.95, 0.0, 0.05), 1.0), ((0.35, 0.1, 0.55), 0.9),
         ((0.08, 0.02, 0.9), 0.88), ((0.25, 0.1, 0.65), 0.75), ((0.0, 0.6, 0.4), 0.97)]

# ------------------------------------------------------------------------------------------------ face

SYM = "SYM"            # a target with l-/r- halves: both get the same weight
GENES = [
    # name, decr target, incr target, strength, symmetric
    ("head_fat", "head/head-fat-decr", "head/head-fat-incr", 0.6, False),
    ("head_width", "head/head-scale-horiz-decr", "head/head-scale-horiz-incr", 0.45, False),
    ("head_height", "head/head-scale-vert-decr", "head/head-scale-vert-incr", 0.4, False),
    ("nose_width", "nose/nose-scale-horiz-decr", "nose/nose-scale-horiz-incr", 0.7, False),
    ("nose_length", "nose/nose-scale-vert-decr", "nose/nose-scale-vert-incr", 0.6, False),
    ("nose_hump", "nose/nose-hump-decr", "nose/nose-hump-incr", 0.7, False),
    ("nose_tip", "nose/nose-point-width-decr", "nose/nose-point-width-incr", 0.6, False),
    ("nose_flare", "nose/nose-flaring-decr", "nose/nose-flaring-incr", 0.6, False),
    ("nose_up", "nose/nose-point-down", "nose/nose-point-up", 0.5, False),
    ("mouth_width", "mouth/mouth-scale-horiz-decr", "mouth/mouth-scale-horiz-incr", 0.55, False),
    ("upper_lip", "mouth/mouth-upperlip-volume-decr", "mouth/mouth-upperlip-volume-incr", 0.6, False),
    ("lower_lip", "mouth/mouth-lowerlip-volume-decr", "mouth/mouth-lowerlip-volume-incr", 0.6, False),
    ("mouth_corners", "mouth/mouth-angles-down", "mouth/mouth-angles-up", 0.35, False),
    ("chin_width", "chin/chin-width-decr", "chin/chin-width-incr", 0.6, False),
    ("chin_out", "chin/chin-prominent-decr", "chin/chin-prominent-incr", 0.6, False),
    ("chin_height", "chin/chin-height-decr", "chin/chin-height-incr", 0.5, False),
    ("jaw", "chin/chin-jaw-drop-decr", "chin/chin-jaw-drop-incr", 0.5, False),
    ("cheekbones", "cheek/%s-cheek-bones-decr", "cheek/%s-cheek-bones-incr", 0.6, True),
    ("cheeks", "cheek/%s-cheek-volume-decr", "cheek/%s-cheek-volume-incr", 0.6, True),
    ("eye_size", "eyes/%s-eye-scale-decr", "eyes/%s-eye-scale-incr", 0.4, True),
    ("eye_height", "eyes/%s-eye-height2-decr", "eyes/%s-eye-height2-incr", 0.4, True),
    ("eye_slant", "eyes/%s-eye-corner1-down", "eyes/%s-eye-corner1-up", 0.4, True),
    ("ears", "ears/%s-ear-scale-decr", "ears/%s-ear-scale-incr", 0.5, True),
    ("ear_wing", "ears/%s-ear-wing-decr", "ears/%s-ear-wing-incr", 0.5, True),
    ("forehead", "forehead/forehead-scale-vert-decr", "forehead/forehead-scale-vert-incr", 0.5, False),
    ("brow_ridge", "forehead/forehead-nubian-decr", "forehead/forehead-nubian-incr", 0.4, False),
    ("brows", "eyebrows/eyebrows-angle-down", "eyebrows/eyebrows-angle-up", 0.5, False),
    ("neck", "neck/neck-scale-horiz-decr", "neck/neck-scale-horiz-incr", 0.4, False),
    ("shoulders", "torso/measure-shoulder-dist-decr", "torso/measure-shoulder-dist-incr", 0.4, False),
    ("hips", "hip/hip-scale-horiz-decr", "hip/hip-scale-horiz-incr", 0.4, False),
]
HEAD_SHAPES = ["head/head-oval", "head/head-round", "head/head-square", "head/head-rectangular", "head/head-triangular",
               "head/head-diamond", "head/head-invertedtriangular"]


def mh_age(years):
    """MakeHuman's age slider: 0 = 1 year, 0.1875 = 11, 0.5 = 25, 1 = 90."""
    y = max(1.0, min(90.0, float(years)))
    if y <= 11:
        return 0.1875 * (y - 1) / 10
    if y <= 25:
        return 0.1875 + 0.3125 * (y - 11) / 14
    return 0.5 + 0.5 * (y - 25) / 65


def rng_for(seed, key, what=""):
    h = hashlib.sha256(("%s|%s|%s" % (seed, key, what)).encode()).digest()
    return random.Random(int.from_bytes(h[:8], "big"))


def pick(rnd, weighted):
    """[(value, weight), ...] -> value."""
    tot = sum(w for _, w in weighted)
    x = rnd.random() * tot
    for v, w in weighted:
        x -= w
        if x <= 0:
            return v
    return weighted[-1][0]


def clamp(x, lo, hi):
    return max(lo, min(hi, x))


def gauss(rnd, mu, sd, lo=None, hi=None):
    v = rnd.gauss(mu, sd)
    if lo is not None:
        v = max(lo, v)
    if hi is not None:
        v = min(hi, v)
    return v


def palette(rnd, name):
    return [round(c, 3) for c in pick(rnd, W.PALETTES[name])]


def jitter(rnd, rgb, amount=0.06):
    return [round(clamp(c * (1 + rnd.uniform(-amount, amount)), 0.0, 1.0), 3) for c in rgb]


# ----------------------------------------------------------------------------------------------- heredity

def ancestry(rnd, sur_origin, given_origin):
    """(african, asian, caucasian), tone: mostly after the surname, sometimes the given name, often anything."""
    r = rnd.random()
    src = sur_origin if r < 0.55 else (given_origin if r < 0.75 else None)
    base = ORIGIN_MIX.get(src) if src else None
    if base is None:
        base = rnd.choice(WORLD)
    mix, tone = base
    if rnd.random() < 0.25:                  # a grandparent from elsewhere
        other, otone = rnd.choice(WORLD)
        k = rnd.uniform(0.15, 0.5)
        mix = tuple(a * (1 - k) + b * k for a, b in zip(mix, other))
        tone = tone * (1 - k) + otone * k
    return [round(x, 3) for x in mix], round(tone, 3)


def fresh_genes(rnd):
    g = {name: round(clamp(rnd.gauss(0, 0.38), -1, 1), 3) for name, *_ in GENES}
    g["head_shape"] = rnd.randrange(len(HEAD_SHAPES))
    g["head_shape_w"] = round(rnd.uniform(0.1, 0.5), 3)
    return g


def child_genes(rnd, parents):
    g = {}
    for name, *_ in GENES:
        vals = [p[name] for p in parents]
        g[name] = round(clamp(sum(vals) / len(vals) * 0.85 + rnd.gauss(0, 0.2), -1, 1), 3)
    src = rnd.choice(parents)
    g["head_shape"] = src["head_shape"]
    g["head_shape_w"] = round(clamp(src["head_shape_w"] + rnd.gauss(0, 0.08), 0.05, 0.6), 3)
    return g


def natural_hair(rnd, mix):
    af, asn, ca = mix
    if af + asn > 0.6:
        return pick(rnd, [("black", 6), ("darkbrown", 3), ("brown", 0.5)])
    return pick(rnd, [("black", 1.5), ("darkbrown", 3), ("brown", 3), ("lightbrown", 2.2), ("dirtyblonde", 1.6),
                      ("blonde", 1.2), ("red", 0.35), ("auburn", 0.45), ("platinum", 0.2)])


def natural_iris(rnd, mix):
    af, asn, ca = mix
    if af + asn > 0.6:
        return pick(rnd, [("brown", 8), ("brownlight", 2)])
    k = ca ** 2                                               # light eyes: rarer the less european the mix
    return pick(rnd, [("brown", 3), ("brownlight", 2), ("blue", 2 * k), ("lightblue", 1 * k), ("deepblue", 0.6 * k),
                      ("green", 1 * k), ("bluegreen", 1 * k), ("grey", 1.2 * k), ("ice", 0.3 * k)])


# ----------------------------------------------------------------------------------------------- outfits

WORK_OUTFITS = {
    # occupation: (style, extras)   extras: accessories / forced garments / palette overrides
    "waiter": ("waiter", {"acc": ["waist_apron"]}),
    "cook": ("cook", {"acc": ["chef_toque", "bib_apron"]}),
    "barista": ("casual", {"acc": ["waist_apron"]}),
    "seller": ("casual", {"acc_p": [("bib_apron", 0.5)]}),
    "cashier": ("casual", {"acc_p": [("bib_apron", 0.4)]}),
    "vendor": ("casual", {"acc_p": [("bib_apron", 0.5)]}),
    "butcher": ("work", {"acc": ["bib_apron"]}),
    "fishmonger": ("work", {"acc": ["bib_apron"], "acc_p": [("knit_beanie", 0.5)]}),
    "fisherman": ("work", {"acc_p": [("knit_beanie", 0.4), ("flat_cap", 0.25), ("mindfront_fishing_hat_01", 0.2)], "boots": 0.7}),
    "lighthouse_keeper": ("work", {"acc_p": [("knit_beanie", 0.5)], "boots": 0.6}),
    "doctor": ("smart", {"coat": "white_coat"}),
    "nurse": ("casual", {"coat": "white_coat"}),
    "clerk": ("smart", {}), "manager": ("smart", {}), "director": ("smart", {}), "receptionist": ("smart", {}),
    "teacher": ("smart", {}), "dance_teacher": ("casual", {}), "projectionist": ("casual", {}),
    "repairman": ("work", {"acc_p": [("baseball_cap", 0.4)]}), "janitor": ("work", {}), "cleaner": ("work", {}),
    "guard": ("smart", {"acc_p": [("baseball_cap", 0.3)]}), "lifeguard": ("summer", {"acc_p": [("baseball_cap", 0.5), ("sun_hat", 0.2)]}),
    "coach": ("sport", {}), "carousel_operator": ("casual", {"acc_p": [("baseball_cap", 0.4)]}),
    "programmer": ("casual", {}), "musician": ("casual", {}), "artist": ("casual", {}), "writer": ("casual", {}),
    "student": ("casual", {"acc_p": [("backpack", 0.5), ("shoulder_bag", 0.3)]}),
    "pupil": ("kid", {"acc": ["backpack"]}),
    # the North's people (people.json, docs/north.md People): the free stand-in models until their own exist
    "ranger": ("work", {"acc": ["knit_beanie"], "boots": 1.0}),
    "photographer": ("casual", {"acc": ["backpack"], "boots": 0.8}),
    "geology_student": ("work", {"acc": ["backpack"], "acc_p": [("knit_beanie", 0.4)], "boots": 0.9}),
}


# named people of people.json whose body the generator makes, and what their story fixes about their look; the rest is
# drawn from their key like anybody's. mix/tone: ancestry; acc replaces every drawn accessory (facial hair included).
CAST = {
    # the Adyghe cheese seller at the tent by the club (docs/food.md), 56: brings his family's cheese from Adygea;
    # sturdy, short grey hair under a flat cap, a moustache, a white apron over a work shirt and trousers
    "khuazhev_aslan": dict(mix=[0.08, 0.02, 0.9], tone=0.88, weight=0.64, muscle=0.52, iris="brown",
                           hair="short02", hair_color="grey", brow_color="darkbrown",
                           clothes=["male_casualsuit05", "shoes03"], acc=["flat_cap", "bib_apron", "mustache"],
                           acc_tints={"bib_apron": [0.93, 0.93, 0.92]}),
}


# the motor ship's people (Content/PeopleData/ship_people.json, tools/ship/cruise_people.py; docs/ship.md): the crew's
# uniforms and the band's black. The wardrobe has no striped vest, so the bosun's and the helmsman's is a pale blue
# work top; the tourists and the entertainer are drawn like anybody. tints: garment:slot -> colour, over the drawn ones.
NAVY, WHITE, BLACK = [0.07, 0.09, 0.17], [0.93, 0.93, 0.91], [0.05, 0.05, 0.06]
SHIP_CAST = {
    # the captain: a dark jacket, a white flat cap, a short grey beard
    "ship_gromov": dict(clothes=["male_elegantsuit01", "shoes03"], tints={"male_elegantsuit01:top": NAVY},
                        acc=["flat_cap", "short_beard"], acc_tints={"flat_cap": WHITE}, hair_color="grey"),
    # the mate: the same dark jacket and white cap
    "ship_vais": dict(clothes=["female_elegantsuit01", "shoes03"], tints={"female_elegantsuit01:top": NAVY, "female_elegantsuit01:bottom": NAVY},
                      acc=["flat_cap"], acc_tints={"flat_cap": WHITE}),
    # the bosun and the helmsman: a sailor's pale blue top over dark trousers (a striped vest when the wardrobe has one)
    "ship_taras": dict(clothes=["male_casualsuit05", "punkduck_winter_boots"],
                       tints={"male_casualsuit05:top": [0.72, 0.80, 0.90], "male_casualsuit05:bottom": NAVY}, acc=["mustache"]),
    "ship_vitya": dict(clothes=["male_casualsuit05", "shoes02"],
                       tints={"male_casualsuit05:top": [0.72, 0.80, 0.90], "male_casualsuit05:bottom": NAVY}, acc=[]),
    # the purser: a dark suit
    "ship_nonna": dict(clothes=["female_elegantsuit01", "shoes01"], tints={"female_elegantsuit01:top": NAVY, "female_elegantsuit01:bottom": NAVY},
                       acc=["glasses:rect"]),
    # the barman and the steward: a white jacket over black
    "ship_givi": dict(clothes=["male_casualsuit03", "shoes03"], tints={"male_casualsuit03:top": WHITE, "male_casualsuit03:bottom": BLACK},
                      acc=["mustache"]),
    "ship_zoya": dict(clothes=["female_elegantsuit01", "shoes01"], tints={"female_elegantsuit01:top": WHITE, "female_elegantsuit01:bottom": BLACK},
                      acc=["waist_apron"], acc_tints={"waist_apron": WHITE}),
    # the cook: whites, a white apron and a headscarf
    "ship_pasha": dict(clothes=["male_worksuit01", "shoes02"], tints={"male_worksuit01:top": WHITE, "male_worksuit01:bottom": [0.80, 0.80, 0.78]},
                       acc=["headscarf", "bib_apron"], acc_tints={"headscarf": WHITE, "bib_apron": WHITE}),
    # the radio operator: a dark jacket, glasses
    "ship_lev": dict(clothes=["male_casualsuit03", "shoes03"], tints={"male_casualsuit03:top": NAVY, "male_casualsuit03:bottom": NAVY},
                     acc=["glasses:round"]),
    # the engineer: dark blue overalls, a knitted cap
    "ship_einar": dict(clothes=["male_worksuit01", "punkduck_winter_boots"],
                       tints={"male_worksuit01:top": [0.20, 0.27, 0.40], "male_worksuit01:bottom": [0.13, 0.17, 0.27]},
                       acc=["knit_beanie", "short_beard"], acc_tints={"knit_beanie": NAVY}),
    # the quartet: black
    "ship_blum": dict(clothes=["male_elegantsuit01", "shoes04"], tints={"male_elegantsuit01:top": BLACK}, acc=["glasses:round"]),
    "ship_otar": dict(clothes=["male_elegantsuit01", "shoes04"], tints={"male_elegantsuit01:top": BLACK}, acc=["mustache"]),
    "ship_kostya": dict(clothes=["male_elegantsuit01", "shoes04"], tints={"male_elegantsuit01:top": BLACK}, acc=[]),
    "ship_asta": dict(clothes=["mindfront_f_dress_01", "shoes01"], tints={"mindfront_f_dress_01:top": BLACK}, acc=[]),
}


def wearable(name, sex, age, styles):
    g = W.GARMENTS[name]
    return (g["sex"] in ("u", sex)) and g["ages"][0] <= age <= g["ages"][1] and any(s in g["styles"] for s in styles)


def garments_of(kind, sex, age, styles):
    return [n for n, g in W.GARMENTS.items() if g["kind"] == kind and wearable(n, sex, age, styles)]


def choose_outfit(rnd, sex, age, occupation, temper):
    """-> (garment list, style name, extras dict)."""
    style, extras = WORK_OUTFITS.get(occupation, (None, {}))
    if age < 12:
        style = "kid"
    elif style is None:
        if occupation == "pensioner" or age >= 66:
            style = "elder"
        elif temper.get("active", 0.5) > 0.72 and age < 45 and rnd.random() < 0.5:
            style = "sport"
        elif temper.get("studious", 0.5) > 0.65 and rnd.random() < 0.5:
            style = "smart"
        else:
            style = "casual"
    styles = {"waiter": ["smart"], "cook": ["work"]}.get(style, [style])
    if style == "elder":
        styles = ["elder", "casual"] if rnd.random() < 0.4 else ["elder"]
    out = []
    # body: a dress (women, not at work in overalls) or a suit, or a top + bottom
    dresses = garments_of("dress", sex, age, styles) if sex == "f" and style not in ("work", "cook", "waiter") else []
    suits = garments_of("suit", sex, age, styles) or garments_of("suit", sex, age, ["casual"])
    tops = garments_of("top", sex, age, styles)
    bottoms = garments_of("bottom", sex, age, styles)
    r = rnd.random()
    if style == "cook":
        out.append("male_worksuit01")
    elif style == "waiter":
        out.append("male_casualsuit03" if sex == "m" else "female_elegantsuit01")
    elif dresses and r < (0.45 if style in ("elder", "summer") else 0.25):
        out.append(rnd.choice(dresses))
    elif tops and bottoms and sex == "f" and r < 0.55:
        out += [rnd.choice(tops), rnd.choice(bottoms)]
    else:
        out.append(rnd.choice(suits))
    out = [AUTUMN_SWAP.get(g, g) for g in out]
    # coat over it: the town is on the Baltic and the game begins in late October
    p_coat = {"elder": 0.45, "smart": 0.3, "casual": 0.22, "work": 0.12, "kid": 0.08, "sport": 0.03}.get(style, 0.0)
    bare = any(g in BARE_ARMS for g in out)
    if bare:                                                  # straps or no sleeves in October: always a coat over it,
        p_coat = 1.0                                          # children's sundresses too
    if extras.get("coat"):
        out.append("punkduck_coat")
    elif (age >= 14 or bare) and rnd.random() < p_coat:
        out.append("punkduck_coat")
    # shoes
    boots = extras.get("boots", 0.15 if style in ("elder", "work") else 0.05)
    if rnd.random() < boots:
        out.append("punkduck_winter_boots")
    else:
        shoes = garments_of("shoes", sex, age, styles) or garments_of("shoes", sex, age, ["casual"])
        out.append(rnd.choice(shoes))
    return out, style, extras


FRINGE_OVER_EYE = {"bob01", "bob02"}    # glasses would show through the hair over one eye
BARE_ARMS = {"punkduck_sleeveless", "punkduck_vneck_top", "wolgade_female_top_01", "mindfront_tank_top_01",
             "mindfront_f_dress_02", "mindfront_f_beach_dress_01", "female_sportsuit01"}   # (its top shows the belly)
# summer clothes swapped for their autumn sibling after the draw (late October; the swap keeps everybody else's draws)
AUTUMN_SWAP = {"female_casualsuit02": "female_casualsuit01"}      # a tee and denim shorts -> a tee and jeans


def tint_for(rnd, garment, slot, style, extras, age):
    pal = W.GARMENTS[garment].get("palettes", {}).get(slot)
    if pal is None:
        return None
    if garment == "punkduck_coat" and extras.get("coat"):
        pal = extras["coat"]
    elif style == "elder" and slot in ("top", "outer") and pal in ("tee", "shirt", "blouse", "jacket", "dress", "coat") and rnd.random() < 0.7:
        pal = "elder_top"
    elif style == "kid" and slot == "top" and pal in ("tee", "shirt", "dress"):
        pal = "kid_top"
    elif style == "waiter":
        pal = {"top": "white_coat", "bottom": "suit"}.get(slot, pal)
    elif style == "cook":
        pal = "white_coat"
    return jitter(rnd, palette(rnd, pal))


# ------------------------------------------------------------------------------------------------ a look

def skin_undertone(rnd, anc, age):
    """The person's own undertone: a multiplier of the skin's tone per channel (linear RGB), riding the skin tint, so
    two people with one skin tile don't look the same: light skins warm (peach to olive), dark skins a little golden
    or a little cool, kids and the old a touch rosier. Its own random stream: the look's other draws stay put."""
    if anc == "african":
        w, g = rnd.uniform(-0.03, 0.03), rnd.uniform(-0.01, 0.03)
    elif anc == "asian":
        w, g = rnd.uniform(0.0, 0.05), rnd.uniform(0.0, 0.035)
    else:
        w, g = rnd.uniform(0.025, 0.075), rnd.uniform(-0.01, 0.03)
    if age < 12 or age >= 70:
        w += 0.015
    return [round(1 + w, 3), round(1 + g * 0.5, 3), round(1 - w * 1.1 - g * 0.6, 3)]


# eyebrow proxies (wardrobe.EYEBROWS) by how full they are, after atlases.brow_fill: a man or an elder mostly gets a
# full one (the drawn one stays one choice of several); young women and kids keep the draw.
BROWS_FULL_M = [("eyebrow004", 3), ("eyebrow010", 3), ("eyebrow002", 2.5), ("eyebrow005", 2), ("eyebrow001", 2),
                ("eyebrow011", 1), ("eyebrow007", 0.4), ("eyebrow006", 0.25)]
BROWS_FULL_F = [("eyebrow008", 3), ("eyebrow012", 2), ("eyebrow002", 2), ("eyebrow003", 1.5), ("eyebrow009", 1),
                ("eyebrow007", 0.5)]


def fuller_brows(rnd, sex, age, drawn):
    if age < 13 or (sex == "f" and age < 55):
        return drawn
    table = BROWS_FULL_M if sex == "m" else BROWS_FULL_F
    return pick(rnd, [(b, w * (1.5 if b == drawn else 1.0)) for b, w in table])


def make_look(person, seed, names, parents_looks=None, fixed=None):
    """fixed: a CAST entry; each value replaces its draw after the draw (the order of the draws stays)."""
    fixed = fixed or {}
    key = person["key"]
    rnd = rng_for(seed, key, "look%d" % VERSION)
    sex = "f" if person.get("female") else "m"
    age = int(person.get("age", 30))
    sur_id, given_id = split_key(key)
    sur_o = names["sur"].get(sur_id)
    given_o = names["given"].get(given_id)
    if parents_looks:
        mixes = [p["ancestry"] for p in parents_looks]
        mix = [round(sum(m[i] for m in mixes) / len(mixes), 3) for i in range(3)]
        tone = round(sum(p["tone"] for p in parents_looks) / len(parents_looks) * rnd.uniform(0.98, 1.02), 3)
        genes = child_genes(rnd, [p["genes"] for p in parents_looks])
        hair_nat = rnd.choice(parents_looks)["hair_natural"] if rnd.random() < 0.8 else natural_hair(rnd, mix)
        r_iris = rnd.random()
        if r_iris < 0.75:
            iris = rnd.choice(parents_looks)["iris"]
            dark = [p["iris"] for p in parents_looks if p["iris"] in ("brown", "brownlight")]
            if dark and r_iris < 0.7:                         # brown is dominant
                iris = dark[0]
        else:
            iris = natural_iris(rnd, mix)
    else:
        mix, tone = ancestry(rnd, sur_o, given_o)
        genes = fresh_genes(rnd)
        hair_nat = natural_hair(rnd, mix)
        iris = natural_iris(rnd, mix)
    mix, tone, iris = fixed.get("mix", mix), fixed.get("tone", tone), fixed.get("iris", iris)
    temper = person.get("temper", {})

    # body
    if age < 13:
        weight, muscle = gauss(rnd, 0.5, 0.07, 0.38, 0.65), gauss(rnd, 0.45, 0.05, 0.35, 0.55)
    elif age < 30:
        weight, muscle = gauss(rnd, 0.48, 0.1, 0.3, 0.75), gauss(rnd, 0.5 + 0.08 * temper.get("active", 0.5), 0.09, 0.3, 0.75)
    elif age < 60:
        weight, muscle = gauss(rnd, 0.58, 0.12, 0.35, 0.9), gauss(rnd, 0.48, 0.09, 0.28, 0.72)
    else:
        weight, muscle = gauss(rnd, 0.56, 0.11, 0.35, 0.85), gauss(rnd, 0.38, 0.07, 0.22, 0.55)
    height = gauss(rnd, 0.5, 0.13, 0.15, 0.85)
    weight, muscle, height = fixed.get("weight", weight), fixed.get("muscle", muscle), fixed.get("height", height)
    if age >= 70:
        height -= 0.06
    macro = dict(gender=round(rnd.uniform(0.0, 0.08) if sex == "f" else rnd.uniform(0.92, 1.0), 3),
                 age=round(mh_age(age), 4), muscle=round(muscle, 3), weight=round(weight, 3),
                 height=round(clamp(height, 0.1, 0.9), 3), proportions=round(gauss(rnd, 0.5, 0.06, 0.38, 0.62), 3),
                 cupsize=round(gauss(rnd, 0.5, 0.12, 0.25, 0.8) if sex == "f" and age >= 13 else 0.5, 3),
                 firmness=round(gauss(rnd, 0.5 if age < 45 else 0.35, 0.08, 0.2, 0.7), 3),
                 race=dict(african=mix[0], asian=mix[1], caucasian=mix[2]))
    targets = {}
    for name, lo, hi, strength, sym in GENES:
        v = genes[name] * strength
        if age < 10:
            v *= 0.5                           # children's faces differ less
        t = hi if v > 0 else lo
        w = round(min(0.6, abs(v)), 3)
        if w < 0.03:
            continue
        for side in (("l", "r") if sym else (None,)):
            targets[t % side if side else t] = w
    targets[HEAD_SHAPES[genes["head_shape"]]] = genes["head_shape_w"]
    if age >= 45:
        a = clamp((age - 45) / 40, 0, 1)
        targets["head/head-age-incr"] = round(0.3 + 0.6 * a, 3)
        for s in ("l", "r"):
            targets["eyes/%s-eye-bag-incr" % s] = round(0.2 + 0.5 * a, 3)
        if weight > 0.6:
            targets["neck/neck-double-incr"] = round(min(0.6, (weight - 0.6) * 2 + 0.2 * a), 3)
    if sex == "m" and age >= 35 and weight > 0.55 and rnd.random() < 0.6:
        targets["stomach/stomach-pregnant-incr"] = round(min(0.5, (weight - 0.5) * 1.5), 3)

    # skin
    band = "young" if age < 33 else ("middleage" if age < 58 else "old")
    anc = pick(rnd, [("african", mix[0] ** 2 + 1e-6), ("asian", mix[1] ** 2 + 1e-6), ("caucasian", mix[2] ** 2 + 1e-6)])
    skin = rnd.choice(W.SKINS[(band, anc, sex)])
    # darker for a caucasian or asian skin on a mixed body, lighter for an african one
    shade = tone * (1.0 - 0.45 * mix[0] if anc != "african" else 1.0 + 0.9 * (mix[1] + mix[2])) * rnd.uniform(0.94, 1.06)
    if anc == "caucasian":                # MakeHuman's light skins brightened past 1 read white-grey, not fair
        shade *= 0.95
    skin_tint = round(clamp(shade, 0.5, 1.7 if anc == "african" else 1.08), 3)
    skin_rgb = skin_undertone(rng_for(seed, key, "skin"), anc, age)

    # hair
    grey_p = 0.0 if age < 35 else clamp((age - 35) / 40, 0, 0.92)
    hair_color = hair_nat
    if rnd.random() < grey_p:
        hair_color = pick(rnd, [("grey", 3), ("silver", 2), ("white", 1 + (age > 75) * 2)])
        if sex == "f" and age < 80 and rnd.random() < 0.4:            # dyed
            hair_color = pick(rnd, [("auburn", 2), ("brown", 2), ("lightbrown", 1), ("blonde", 1), ("dyed_purple", 0.3)])
    elif sex == "f" and 15 <= age < 35 and rnd.random() < 0.06:
        hair_color = rnd.choice(["dyed_purple", "dyed_blue", "dyed_pink", "platinum"])
    styles_ok = [h for h, d in W.HAIR.items() if d["sex"] in ("u", sex) and d["ages"][0] <= age <= d["ages"][1]]
    weights = []
    for h in styles_ok:
        w = 1.0
        if h == "afro01":
            w = 3.0 if mix[0] > 0.6 else 0.05
        if sex == "f" and age >= 60 and h in ("bob02", "short02"):
            w = 4.0
        if sex == "f" and age >= 60 and h in ("braid01", "ponytail01", "bob01"):
            w = 0.3
        if sex == "m":
            # by age and temper within the men's styles: young men the longer, messier tops (short02, short03),
            # older men the short back and sides (short01) and the swept-back short04; afro by ancestry (above)
            w *= {"short01": 0.6 + 0.9 * clamp((age - 30) / 35, 0, 1),
                  "short02": 1.6 - 0.8 * clamp((age - 25) / 40, 0, 1),
                  "short03": 1.4 - 0.9 * clamp((age - 30) / 30, 0, 1),
                  "short04": 0.5 + 1.1 * clamp((age - 40) / 30, 0, 1)}.get(h, 1.0)
            if h in ("short02", "short03"):              # the social and the gamers grow it out a bit
                w *= 0.8 + 0.6 * max(temper.get("social", 0.5), temper.get("gamer", 0.5))
            if h in ("short01", "short04"):              # the outdoor and the studious keep it short
                w *= 0.8 + 0.6 * max(temper.get("active", 0.5), temper.get("studious", 0.5))
        weights.append((h, w))
    hair = pick(rnd, weights)
    bald_p = 0.0 if sex == "f" or age < 30 else clamp((age - 30) / 50, 0, 0.5)
    if rnd.random() < bald_p:
        hair = None
    hair_color, hair = fixed.get("hair_color", hair_color), fixed.get("hair", hair)
    # brows, lashes, eyes
    brows = fuller_brows(rng_for(seed, key, "brows"), sex, age, rnd.choice(W.EYEBROWS_F if sex == "f" else W.EYEBROWS_M))
    lashes = rnd.choice(W.EYELASHES_F if sex == "f" else W.EYELASHES_M)
    brow_color = hair_nat if hair_color in ("dyed_purple", "dyed_blue", "dyed_pink", "platinum") else hair_color
    if brow_color in ("white", "silver") and rnd.random() < 0.5:
        brow_color = "grey"
    brow_color = fixed.get("brow_color", brow_color)

    # clothes and accessories
    outfit, style, extras = choose_outfit(rnd, sex, age, person.get("occupation", ""), temper)
    outfit = list(fixed.get("clothes", outfit))
    tints = {}
    for g in outfit:
        for slot in sorted(set(s for _, s in W.GARMENTS[g]["slots"])):
            if slot.startswith("keep"):
                continue
            t = tint_for(rnd, g, slot, style, extras, age)
            if t:
                tints["%s:%s" % (g, slot)] = t
    tints.update(fixed.get("tints", {}))                      # a uniform's colours (SHIP_CAST)
    acc = list(extras.get("acc", []))
    for a, p in extras.get("acc_p", []):
        if rnd.random() < p:
            acc.append(a)
    if style == "elder":
        if sex == "f" and rnd.random() < 0.3 and "headscarf" not in acc:
            acc.append("headscarf")
        if sex == "m" and rnd.random() < 0.4:
            acc.append(rnd.choice(["flat_cap", "flat_cap", "sun_hat", "knit_beanie"]))
        if rnd.random() < 0.15:
            acc.append(rnd.choice(["string_bag", "shopping_bag"]))
        if age >= 78 and rnd.random() < 0.3:
            acc.append("cane")
    elif age >= 13:
        if rnd.random() < 0.08:
            acc.append(rnd.choice(["baseball_cap", "knit_beanie"]))
        if rnd.random() < 0.12:
            acc.append(rnd.choice(["shoulder_bag", "backpack", "shopping_bag"]))
        if rnd.random() < 0.08:
            acc.append("scarf")
    gl_p = 0.05 if age < 13 else (0.15 if age < 45 else 0.38)
    if rnd.random() < gl_p:
        acc.append("glasses:" + pick(rnd, [("round", 1.2), ("rect", 1.5)]))
    elif 16 <= age < 60 and rnd.random() < 0.04:
        acc.append("glasses:sun")
    if hair in FRINGE_OVER_EYE:
        acc = [a for a in acc if not a.startswith("glasses")]
    if sex == "m" and age >= 17:
        fh = pick(rnd, [(None, 6.5), ("mustache", 1.0 + (age > 50)), ("short_beard", 1.3), ("full_beard", 0.8)])
        if fh:
            acc.append(fh)
    # hats and headscarves cover hair: only one thing on the head
    heads = [a for a in acc if a in ("flat_cap", "knit_beanie", "baseball_cap", "sun_hat", "headscarf", "chef_toque",
                                     "mindfront_fishing_hat_01")]
    for extra in heads[1:]:
        acc.remove(extra)
    acc = list(fixed.get("acc", acc))
    acc_tints = {}
    for a in acc:
        base = a.split(":")[0]
        if base in ("glasses", "mustache", "short_beard", "full_beard", "cane"):
            continue
        acc_tints[a] = jitter(rnd, palette(rnd, {"headscarf": "dress", "scarf": "kid_top" if age < 13 else "coat",
                                                 "chef_toque": "white_coat", "bib_apron": "white_coat" if style == "cook" else "jacket",
                                                 "waist_apron": "suit" if style == "waiter" else "jacket",
                                                 "backpack": "kid_top" if age < 16 else "jacket"}.get(base, "coat")))
    acc_tints.update(fixed.get("acc_tints", {}))

    look = dict(key=key, model=model_name(key), sex=sex, age=age, occupation=person.get("occupation", ""),
                style=style, ancestry=mix, tone=tone, genes=genes, macro=macro, targets=targets,
                skin=skin, skin_tint=skin_tint, skin_rgb=skin_rgb, iris=iris, eyebrows=brows, eyelashes=lashes,
                hair=hair, hair_natural=hair_nat, hair_color=hair_color, brow_color=brow_color,
                hair_rgb=list(W.HAIR_COLORS[hair_color]), brow_rgb=list(W.HAIR_COLORS[brow_color]),
                clothes=outfit, tints=tints, accessories=acc, accessory_tints=acc_tints)
    if fixed.get("model"):
        look["model"] = fixed["model"]
    look["hash"] = hashlib.sha1(json.dumps({k: v for k, v in look.items() if k not in ("genes", "hash")},
                                           sort_keys=True).encode()).hexdigest()[:12]
    return look


def split_key(key):
    k = key[2:] if key.startswith("t_") else key
    parts = k.split("_")
    if len(parts) < 2:
        return k, ""
    given = parts[-1].rstrip("0123456789")
    return "_".join(parts[:-1]), given


def model_name(key):
    k = key[2:] if key.startswith("t_") else key
    return "R_" + "".join(ch if ch.isalnum() or ch == "_" else "_" for ch in k)


def load_json(path_or_ref):
    """A path in the working tree, or <git ref>:<path> (a branch not merged yet)."""
    if os.path.isfile(path_or_ref):
        with open(path_or_ref, encoding="utf-8") as f:
            return json.load(f)
    ref, _, path = path_or_ref.partition(":")
    out = subprocess.run(["git", "-C", ROOT, "show", "%s:%s" % (ref, path)], capture_output=True, check=True)
    return json.loads(out.stdout.decode("utf-8"))


def load_names(src):
    d = load_json(src)
    return {"given": {g["id"]: g.get("origin") for g in d["given"]},
            "sur": {s["id"]: s.get("origin") for s in d["surnames"]}}


def make_all(people, seed, names):
    by_key = {p["key"]: p for p in people}
    households = {}
    for p in people:
        households.setdefault(p.get("household", p["key"]), []).append(p)
    looks = {}
    # adults first, then children from their parents (same household, same surname, 16+ years older)
    order = sorted(people, key=lambda p: -int(p.get("age", 30)))
    for p in order:
        parents = []
        if int(p.get("age", 30)) < 18:
            sur, _ = split_key(p["key"])
            for q in households.get(p.get("household", p["key"]), []):
                if q["key"] != p["key"] and int(q.get("age", 30)) >= int(p.get("age", 30)) + 16 \
                        and split_key(q["key"])[0] == sur and q["key"] in looks:
                    parents.append(looks[q["key"]])
            parents = parents[:2]
        looks[p["key"]] = make_look(p, seed, names, parents or None)
    return looks


def handmade(body):
    """A model in git under the body's name (the cast's are made by hand and committed; the generator's never are)."""
    rel = "unreal/Lyudmilovsk/Content/Characters/Humans/%s/SK_%s.uasset" % (body, body)
    return subprocess.run(["git", "-C", ROOT, "ls-files", "--error-unmatch", rel], capture_output=True).returncode == 0


def make_cast(people, seed, names):
    """Looks for people.json's named people: the CAST (the model is named after their "body") and those whose stand-in
    "mesh" is Town/R_<key> (the model is that stand-in)."""
    by_key = {p["key"]: p for p in people}
    looks = {}
    for p in people:
        if p["key"] not in CAST and p.get("mesh") == "Town/" + model_name(p["key"]):
            looks[p["key"]] = make_look(p, seed, names)
    for key, fixed in sorted(CAST.items()):
        p = by_key.get(key)
        if p is None or not p.get("body"):
            print("looks: %s (CAST) isn't in people.json or has no body: left out" % key)
            continue
        if handmade(p["body"]):          # the import would replace it: never
            print("looks: %s (CAST) has a hand-made model %s in git: left out" % (key, p["body"]))
            continue
        looks[key] = make_look(p, seed, names, None, dict(fixed, model=p["body"]))
    return looks


def make_ship(people, seed, names):
    """Looks for the motor ship's crew, band and tourists (ship_people.json: mesh Town/R_<key>); the cruising
    townsfolk's twins wear the townsperson's own model and the patches are nobody."""
    looks = {}
    for p in people:
        if p.get("patch") or p.get("twin_of") or p.get("mesh") != "Town/" + model_name(p["key"]):
            continue
        looks[p["key"]] = make_look(p, seed, names, None, SHIP_CAST.get(p["key"]))
    return looks


def game_model(look):
    """The model as the game names it: Town/R_<key> for a townsperson or a stand-in, the people.json body for the CAST."""
    return look["model"] if look["key"] in CAST else "Town/" + look["model"]


def summary(looks):
    from collections import Counter
    c = Counter()
    for lk in looks.values():
        for g in lk["clothes"]:
            c["clothes " + g] += 1
        for a in lk["accessories"]:
            c["acc " + a.split(":")[0]] += 1
        c["hair " + str(lk["hair"])] += 1
        c["skin " + lk["skin"]] += 1
        c["style " + lk["style"]] += 1
    for k, v in sorted(c.items()):
        print("%5d  %s" % (v, k))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--townsfolk", default=os.path.join(PEOPLE, "townsfolk.json"))
    ap.add_argument("--names", default=os.path.join(ROOT, "tools", "town", "names.json"))
    ap.add_argument("--people", nargs="?", default=os.path.join(PEOPLE, "people.json"), const=os.path.join(PEOPLE, "people.json"),
                    help="people.json (read always): its CAST and the people whose mesh is Town/R_<key> get looks too")
    ap.add_argument("--ship", default=os.path.join(PEOPLE, "ship_people.json"),
                    help="ship_people.json (read when there): the motor ship's crew, band and tourists get looks too")
    ap.add_argument("--ref", help="read townsfolk.json and names.json from this git ref (e.g. origin/town-life)")
    ap.add_argument("--seed", type=int, default=SEED)
    ap.add_argument("--out", default=os.path.join(HERE, "cache", "looks.json"))
    ap.add_argument("--game-out", default=os.path.join(PEOPLE, "town_looks.json"))
    ap.add_argument("--summary", action="store_true")
    a = ap.parse_args()
    tf = a.townsfolk
    nm = a.names
    if a.ref:
        tf = "%s:unreal/Lyudmilovsk/Content/PeopleData/townsfolk.json" % a.ref
        nm = "%s:tools/town/names.json" % a.ref
    people = load_json(tf)["people"]
    names = load_names(nm)
    looks = make_all(people, a.seed, names)
    looks.update(make_cast(load_json(a.people)["people"], a.seed, names))
    if os.path.isfile(a.ship):
        looks.update(make_ship(load_json(a.ship)["people"], a.seed, names))
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    with open(a.out, "w", encoding="utf-8") as f:
        json.dump({"seed": a.seed, "version": VERSION, "looks": looks}, f, indent=1, sort_keys=True)
    game = {"_doc": "Each townsperson's own model, made by blender/residents (docs/residents.md). tools/town/town_life.py "
                    "copies it into townsfolk.json 'body'; the pool model stays as 'mesh' until the model is imported. "
                    "Keys without t_ are named people of people.json (looks.py CAST): their model is their 'body'. "
                    "Keys ship_* are the motor ship's people (ship_people.json): their model is their 'mesh'.",
            "seed": a.seed, "version": VERSION,
            "people": {k: {"model": game_model(lk), "hash": lk["hash"]} for k, lk in sorted(looks.items())}}
    with open(a.game_out, "w", encoding="utf-8") as f:
        json.dump(game, f, indent=1, sort_keys=True)
    print("looks: %d people -> %s, %s" % (len(looks), os.path.relpath(a.out, ROOT), os.path.relpath(a.game_out, ROOT)))
    if a.summary:
        summary(looks)


if __name__ == "__main__":
    main()
