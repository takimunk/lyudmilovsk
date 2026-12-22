#!/usr/bin/env python3
"""First-person view checks of a drink at the mouth and a book read in the hands (docs/audits/fp_drink_read_1222.md).

A numeric copy of where UHeroReachComponent::MouthKey puts the pocket bottle (BottleItem.cpp's lathe profile) and where
ULyudBookScreen::HoldBook puts the open book (props.py book(): two 12.5 x 19 cm halves leaning 12 degrees about the spine),
projected through the hero's camera: horizontal FOV 90 (AHeroCharacter::Fov), near plane 4 cm (HeroCharacterNearClip),
16:9 unless said. Exits 1 if an "after" placement fails: any glass of the bottle nearer than 10 cm in depth, its neck
nearer than 14 cm to the eye, or the book's face less than 80% in a 16:9 view, turned more than 15 degrees off the eye
line, or leaning outside 55..65 degrees from the level.
"""
import math
import sys

import numpy as np

NEAR = 4.0
HALF_TAN_X = 1.0             # tan(90 / 2)


def nrm(v):
    v = np.array(v, float)
    return v / np.linalg.norm(v)


def make_zx(z, x):
    z = nrm(z)
    x = np.array(x, float)
    x = nrm(x - z * np.dot(x, z))
    return np.column_stack([x, np.cross(z, x), z])


def make_xz(x, z):
    x = nrm(x)
    z = np.array(z, float)
    z = nrm(z - x * np.dot(z, x))
    return np.column_stack([x, np.cross(z, x), z])


def pitch_rot(deg):
    """The look frame's rotation (x forward, y right, z up) pitched up by deg."""
    p = math.radians(deg)
    return np.array([[math.cos(p), 0, -math.sin(p)], [0, 1, 0], [math.sin(p), 0, math.cos(p)]])


def to_view(world, pitch):
    """World points in the eye's (yaw) frame -> depth along the view and screen x, y in tan units."""
    p = math.radians(pitch)
    f = np.array([math.cos(p), 0, math.sin(p)])
    u = np.array([-math.sin(p), 0, math.cos(p)])
    d = world @ f
    return d, world[:, 1] / d, (world @ u) / d


# ---------------------------------------------------------------- the bottle
HALF = 11.2                  # ABottleItem::BottleHalfLength
PROFILE = [(0, 0), (2.3, 0), (2.9, .3), (3.2, 1.1), (3.2, 13), (3.1, 14), (2.7, 15.2), (2.0, 16.4), (1.5, 17.6), (1.3, 18.6),
           (1.25, 21.2), (1.5, 21.5), (1.5, 21.9), (1.1, 22.0)]
BOTTLE = np.array([(r * math.cos(a), r * math.sin(a), z - HALF) for r, z in PROFILE
                   for a in np.linspace(0, 2 * math.pi, 32, endpoint=False)])
MOUTH_DISTANCE = HALF + 3.6 - 0.4      # ABottleItem::MakeReachItem
UPRIGHT = nrm((-0.1, -0.5, 0.85))


def bottle_at(tilt, neck_pos, tipped, frame_pitch):
    neck = nrm(UPRIGHT * (1 - tilt) + nrm(tipped) * tilt)
    grip = np.array(neck_pos) - neck * (MOUTH_DISTANCE - 1)
    middle = grip + neck * 3.6
    pts = (make_zx(neck, (-1, 0, 0)) @ BOTTLE.T).T + middle
    tip = grip + neck * (3.6 + HALF)
    R = pitch_rot(frame_pitch)
    return (R @ pts.T).T, R @ tip


def drink_rows():
    bad = []
    print("Drink at the mouth: the pocket bottle (tilt 0 upright on its way up, 1 tipped at the sip)")
    print(f"{'':10s}{'look':>6s}{'motion':>7s}{'tilt':>5s}{'view':>6s} | {'nearest':>8s} {'min depth':>9s} {'neck from eye':>13s} | in view  near-clipped")
    cases = []
    for look in (0, -38, 15):
        for tilt in (0, 1):
            cases.append(("before", look, None, tilt, look, (8, 1.5, -8.5), (-0.25, -0.55, -0.8), 0))
    for look in (0, -38, 15):
        for motion in (1.0, 0.0):
            for tilt in (0, 1):
                share = 0.6 + 0.4 * tilt
                up = look + (8 - look) * motion
                view = look + (up - look) * share
                frame = max(-45, min(20, view))
                cases.append(("after", look, motion, tilt, view, (15, 2, -10.5), (-0.45, -0.45, -0.75), frame))
    for name, look, motion, tilt, view, neck_pos, tipped, frame in cases:
        pts, tip = bottle_at(tilt, neck_pos, tipped, frame)
        d, x, y = to_view(pts, view)
        ins = np.mean((d > NEAR) & (np.abs(x) <= HALF_TAN_X) & (np.abs(y) <= 9 / 16))
        clipped = np.mean(d < NEAR)
        nearest = np.linalg.norm(pts, axis=1).min()
        neck = np.linalg.norm(tip)
        m = "-" if motion is None else f"{motion:.1f}"
        print(f"{name:10s}{look:6.0f}{m:>7s}{tilt:5d}{view:6.0f} | {nearest:7.1f}  {d.min():8.1f}  {neck:12.1f} | {ins*100:5.0f}%  {clipped*100:5.0f}%")
        if name == "after" and (d.min() < 10 or neck < 14):
            bad.append(f"drink look {look} motion {motion} tilt {tilt}")
    return bad


# ---------------------------------------------------------------- the book
C12, S12 = math.cos(math.radians(12)), math.sin(math.radians(12))


def book_face():
    pts = []
    for side in (1, -1):
        for a in np.linspace(0, 12.5, 13):
            for b in np.linspace(-9.5, 9.5, 13):
                pts.append((side * a * C12, b, a * S12))
    return np.array(pts)


FACE = book_face()
CORNERS = np.array([(s * 12.5 * C12, b, 12.5 * S12) for s in (1, -1) for b in (9.5, -9.5)])


def book_rows():
    bad = []
    print("\nBook read in the hands (the look frame follows the view's pitch, held to -45..20)")
    print(f"{'':22s}{'look':>6s} | {'dist':>5s} {'lean':>5s} {'off eye':>7s} | screen y (edge -0.56)  x          | face in 16:9  21:9")
    cases = [("before standing", (36, 0, -27), (-0.8, 0, 0.6)), ("before seated", (37, 0, -31), (-0.8, 0, 0.6)),
             ("after standing", (39, 0, -13), (-0.883, 0, 0.469)), ("after seated", (42, 0, -16), (-0.848, 0, 0.530))]
    for name, at, face in cases:
        R = make_xz((0, -1, 0), face)
        for look in (0, -38):
            P = pitch_rot(max(-45, min(20, look)))
            w = (P @ (R @ FACE.T + np.array(at)[:, None])).T
            c = (P @ (R @ CORNERS.T + np.array(at)[:, None])).T
            d, x, y = to_view(w, look)
            dc, xc, yc = to_view(c, look)
            share = np.mean((np.abs(x) <= 1) & (np.abs(y) <= 9 / 16))
            share219 = np.mean((np.abs(x) <= 1) & (np.abs(y) <= 9 / 21))
            normal = P @ R[:, 2]
            centre = P @ np.array(at, float)
            off = math.degrees(math.acos(np.clip(np.dot(normal, -nrm(centre)), -1, 1)))
            lean = math.degrees(math.asin(R[2, 1]))
            print(f"{name:22s}{look:6d} | {np.linalg.norm(at):5.1f} {lean:5.1f} {off:7.1f} | {yc.min():+.2f}..{yc.max():+.2f}        "
                  f"{xc.min():+.2f}..{xc.max():+.2f} | {share*100:6.0f}%  {share219*100:4.0f}%")
            if name.startswith("after") and (share < 0.8 or off > 15 or not 55 <= lean <= 65 or np.min(d) < 20):
                bad.append(f"{name} look {look}")
    return bad


if __name__ == "__main__":
    bad = drink_rows() + book_rows()
    if bad:
        print("\nFAIL: " + ", ".join(bad))
        sys.exit(1)
    print("\nall after placements pass")
