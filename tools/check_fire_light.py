#!/usr/bin/env python3
"""Are the open fires lit on the game's light scale? An offline check, no engine (tools/run_all_suites.sh row
check_fire_light; the numbers: Public/World/LyudFireLight.h).

  python3 tools/check_fire_light.py

Reads each fire's light (candelas) and flame emissive from the C++ (the North camp's ALyudCampfire, the festivals' and
the circles' ALyudBonfire), the sky's sun, moon and night exposure (Public/Sky/LyudSky.h) and the town's street lamp
(ALyudPublicSpaces::LampBaseIntensity, lumens), and checks:
  - the ground a few metres from the fire gets about a street lamp's pool, not more than half the noon sun
    (the campfire at 2.8 m, a bonfire at 5 m);
  - the flames' emissive is held back as the night's exposure opens, so at the darkest night a flame shows no more than
    twice as bright as at dusk (it is not a white blob with a halo of bloom).
Exit 1 on a problem.
"""
import math
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
SRC = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source", "Lyudmilovsk")


def read(rel):
    with open(os.path.join(SRC, rel), encoding="utf-8") as f:
        return f.read()


def floats(text):
    return {k: float(v) for k, v in re.findall(r"\b(\w+) = (-?[\d.]+)f\b", text)}


problems = []
fire_h = os.path.join(SRC, "Public", "World", "LyudFireLight.h")
FL = floats(open(fire_h, encoding="utf-8").read()) if os.path.exists(fire_h) else {}
SKY = floats(read("Public/Sky/LyudSky.h"))
sun = SKY["SunIlluminance"]
night_ev = SKY["NightExposureEV"] + SKY.get("MoonlessExposureEV", 0.0)
m = re.search(r"LampBaseIntensity\(const FName Kind\)\s*\{\s*return [^?]+\? ([\d.]+)f : \([^?]+\? ([\d.]+)f : ([\d.]+)f\)", read(
    "Private/City/LyudPublicSpaces.cpp"))
lamp_lm = float(m.group(3)) if m else 1800.0
lamp_lux = lamp_lm / (4 * math.pi) / 4.7 ** 2            # under a street lamp's head (4.7 m, public_spaces.py)


def value(expr):
    """A number written in the C++: a literal or a LyudFireLight:: constant."""
    expr = expr.strip()
    if expr.startswith("LyudFireLight::"):
        name = expr.split("::")[1]
        if name not in FL:
            problems.append("%s is not in LyudFireLight.h" % expr)
            return float("nan")
        return FL[name]
    return float(expr.rstrip("f"))


camp_h, camp_cpp = read("Public/North/LyudCampfire.h"), read("Private/North/LyudCampfire.cpp")
fest_cpp = read("Private/Festival/LyudFestival.cpp")
bonfire_tick = fest_cpp[fest_cpp.index("void ALyudBonfire::Tick"):]
bonfire_setup = fest_cpp[fest_cpp.index("void ALyudBonfire::Setup"):fest_cpp.index("void ALyudBonfire::Tick")]


def grab(pattern, text, what):
    mm = re.search(pattern, text)
    if not mm:
        problems.append("cannot find %s" % what)
        return float("nan")
    return value(mm.group(1))


fires = [
    ("the North camp fire", grab(r"float LightCandelas = ([\w:.]+);", camp_h, "the campfire's LightCandelas"),
     grab(r"Light->SetRelativeLocation\(FVector\(0\.f, 0\.f, ([\w:.]+)\)\);", camp_cpp, "the campfire's light height") / 100.0,
     2.8, grab(r'FlameMat->SetScalarParameterValue\(TEXT\("Intensity"\), ([\w:.]+)\);', camp_cpp, "the campfire's flame"),
     "EmissiveFor(LyudFireLight::CampfireFlameEmissive" in camp_cpp),
    ("a bonfire", grab(r"Light->SetIntensity\(([\w:.]+) \* Flick \* (?:Life|FMath::Max\(Life)", bonfire_tick, "the bonfire's candelas"),
     grab(r"Light->SetRelativeLocation\(FVector\(0\.f, 0\.f, ([\w:.]+)\)\);", bonfire_setup, "the bonfire's light height") / 100.0,
     5.0, grab(r'FlameMat->SetScalarParameterValue\(TEXT\("Intensity"\), ([\w:.]+)\);', bonfire_setup, "the bonfire's flame"),
     "EmissiveFor(LyudFireLight::BonfireFlameEmissive" in bonfire_tick),
]
print("scale: the noon sun %.0f lux, under a street lamp %.1f lux, the night opens the exposure by up to %.1f stops"
      % (sun, lamp_lux, night_ev))
hold = FL.get("NightHoldBack", 0.0)
for name, cd, h, d, flame, held in fires:
    e = cd / (d * d + h * h)                                                 # on a face turned to it
    ground = cd * h / (d * d + h * h) ** 1.5                                 # on the ground (cosine)
    near = cd / (1.0 + h * h)                                                # facing it 1 m away
    print("%-20s %6.0f cd: %5.1f lux facing it %.1f m away (%.1f on the ground), %5.0f lux 1 m away; flame %.1f, held back "
          "at night: %s" % (name, cd, e, d, ground, near, flame, "yes" if held else "no"))
    if e > 0.5 * sun:
        problems.append("%s: %.0f cd puts %.0f lux on a face %.1f m away, %.1fx the noon sun (%.0f lux) before the night's "
                        "%.1f stops: the frame burns out round it" % (name, cd, e, d, e / sun, sun, night_ev))
    if e < 0.25 * lamp_lux:
        problems.append("%s: %.0f cd is %.1f lux at %.1f m, too dim to light anything round it" % (name, cd, e, d))
    shown_night = (2 ** (-hold * night_ev) if held else 1.0) * 2 ** night_ev
    if shown_night > 2.0:
        problems.append("%s: its flames show %.0fx brighter at the darkest night than by day (the exposure opens %.1f stops "
                        "and the emissive does not give them back): a white blob with a halo" % (name, shown_night, night_ev))
for p in problems:
    print("PROBLEM", p)
print("check_fire_light: %d problems" % len(problems))
sys.exit(1 if problems else 0)
