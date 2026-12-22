"""Every hold the hero's fingers close on, before and after the 2026-12-22 grip pass (docs/audits/hero_grips_1222.md),
solved by hand.py's copy of HandReach's finger closing. Palm frame: X the fingers, Z out of the palm, Y the thumb's side
(right hand), origin on the bone line, skin 1.7 cm out. Prints the table; exits 1 if an 'after' is not good.

    python3 tools/gripsim/holds.py [--json]
"""
import json
import math
import sys

import numpy as np

import hand as H

S, C, B = H.sphere, H.capsule, H.box
Y = (0, 1, 0)
Z = (0, 0, 1)


def lift(shape):
    return H.moved(shape, (0, 0, H.palm_sink(shape)))


def case_rows():
    rows = []

    def add(item, where, before, after, why=""):
        rows.append((item, where, before, after, why))

    # ---- ULyudHandUse (bone-attached): food, sweets, the pack
    apple_box = [B((0, -1, 4.5), (4, 4, 4))]
    apple_ball = [S((0, -1, 4.5), 4)]
    add("apple / tomato / plain ball food (PlainGrip, Half 4)", "LyudFood.cpp PlainGrip + LyudHandUse.cpp Hold",
        H.solve("before", apple_box, 1.0, visible=apple_ball, attached=True),
        H.solve("after", lift(apple_ball), 1.0, attached=True))
    pack_box = [B((0, -1, 4.5), (2.5, 3.5, 4))]
    add("snack pack (chips, cookies: Pack look 5x7x8)", "LyudFood.cpp PlainGrip",
        H.solve("before", pack_box, 1.0, attached=True), H.solve("after", lift(pack_box), 1.0, attached=True))
    cob_vis = [C((0.5, -5.5, 2.7), Y, 9.5 - 2.2, 2.2)]
    cob_box = [B((0.5, -5.5, 2.7), (2.45, 9.5, 2.45))]
    add("corn cob (stage mesh in the palm frame)", "blender/food/build_food.py CORN",
        H.solve("before", cob_box, 1.0, visible=cob_vis, attached=True),
        H.solve("after", lift(cob_vis) if H.REFINE[0] else lift(cob_box), 1.0, attached=True))
    stick = [C((1, 0, 0.35 + 1.1), Y, 3, 0.35)]
    add("candy apple / candy floss stick (fair Stick look)", "LyudFairGoods.cpp Grip ThumbUp(R+1.1)",
        H.solve("before", stick, 1.0, attached=True), H.solve("after", lift(stick), 1.0, attached=True))
    cone = [C((1, 0, 1.3 + 1.1), Y, 1.8, 1.3)]
    add("sugared nuts paper cone", "LyudFairGoods.cpp PaperCone",
        H.solve("before", cone, 1.0, attached=True), H.solve("after", lift(cone), 1.0, attached=True))
    pk = [B((1, 0, 0.9 + 4.4), (0.9, 2.1, 4.4))]
    add("cigarette pack (shown on the palm)", "LyudSmoking.cpp PackInPalm",
        H.solve("before", pk, 1.0, attached=True), H.solve("after", lift(pk), 1.0, attached=True))

    # ---- the cigarette between two fingers (Curl 0.32, OuterCurl 0.8)
    def cig(y):
        return [C((5.2, y, 1.7 - 4.2), Z, 4.2 - 0.39, 0.39)]
    add("cigarette (carry and at the lips)", "LyudSmoking.cpp CigInPalm",
        H.solve("before", cig(-1.05), 0.32, outer=0.8, attached=True, note="between middle and ring"),
        H.solve("after", cig(1.05), 0.32, outer=0.8, attached=True, note="between index and middle"))

    # ---- the rod, the reel
    add("fishing rod (reel seat r 1.08)", "LyudFishing.cpp RodInPalm / RodPose",
        H.solve("before", [C((0, 0, 1.7), Y, 5, 1.1)], 0.9, attached=True),
        H.solve("after", [C((0, 0, 2.8), Y, 5, 1.1)], 0.9, attached=True))
    reel_vis_b = [C((1, -4.5, 1.8), Y, 4.5, 1.2), B((1, 1.9, 1.8), (4.6, 1.9, 4.6))]
    reel_after = [C((1, 3.4 - 4.5, 2.9), Y, 4.5 - 1.2, 1.2), B((1, 3.4 + 1.9, 2.9), (4.6, 1.9, 4.6))]
    add("kite reel", "LyudKite.cpp ReelInPalm / ReelPose",
        H.solve("before", [B((1, 0, 1.6), (4.5, 1.2, 1.2))], 1.0, visible=reel_vis_b, attached=True),
        H.solve("after", reel_after, 1.0, attached=True))
    hb = [C((1, 0, 1.8), Y, 5.5 - 1.3, 1.3)]
    add("stunt kite handle (right)", "LyudKite.cpp ReelInPalm",
        H.solve("before", [B((1, 0, 1.6), (4.5, 1.2, 1.2))], 1.0, visible=hb, attached=True),
        H.solve("after", [C((1, -0.7, 3.0), Y, 4.2, 1.3)], 1.0, attached=True))
    bag = [B((1.5, 0, 2.6 + 1.7), (4.5, 7, 2.6))]
    add("bird feed bag at the hip", "BirdTame.cpp CarryPose", H.solve("before", bag, 1.0, attached=True),
        H.solve("after", bag, 1.0, attached=True))

    # ---- props in both hands (FLyudHeldProp: placed in the look frame, the hands adapt)
    cam = [B((0, 0.15, 0), (6.8, 4.15, 2))]
    top, back, leftax = np.array([0, 1, 0.0]), np.array([0, 0, 1.0]), np.array([1.0, 0, 0])
    cam_r = H.in_palm(cam, (-7.6, -0.5, 0), top * 0.75 - back * 0.65, leftax)
    cam_l = H.in_palm(cam, (7.6, -0.8, 0), top * 0.6 - back * 0.8, -leftax)
    add("film camera, right hand", "LyudPhoto.cpp HoldCamera", H.solve("before", cam_r, 0.8), H.solve("after", cam_r, 0.8))
    add("film camera, left hand", "LyudPhoto.cpp HoldCamera",
        H.solve("before", [], 0.6, visible=cam_l, fixed_fold=0.8 * 0.6, left=True), H.solve("after", cam_l, 0.85, left=True))
    # the open book as the fingers know it (one slab) and as it is drawn (props.py book(): two halves 12.5 x 19 cm, 1.6 cm
    # thick, each leaning 12 degrees up about the spine)
    book = [B((0, 0, 0.2), (12.5, 9.5, 1))]
    c12, s12 = math.cos(math.radians(12)), math.sin(math.radians(12))
    halves = [B((6.28, 0, 0.517), (6.25, 9.5, 0.8), R=np.column_stack([[c12, 0, s12], [0, 1, 0], [-s12, 0, c12]])),
              B((-6.28, 0, 0.517), (6.25, 9.5, 0.8), R=np.column_stack([[c12, 0, -s12], [0, 1, 0], [s12, 0, c12]]))]
    up, across, pages = np.array([0, 1.0, 0]), np.array([1.0, 0, 0]), np.array([0, 0, 1.0])
    frame_r = ((-9, -3.5, -1.2), up * 0.8 - across * 0.35, pages)
    frame_l = ((9, -3.5, -1.2), up * 0.8 + across * 0.35, pages)
    book_r, seen_r = H.in_palm(book, *frame_r), H.in_palm(halves, *frame_r)
    book_l, seen_l = H.in_palm(book, *frame_l), H.in_palm(halves, *frame_l)
    # after: the halves themselves, each palm leaning with its half
    after_r = H.in_palm(halves, (-9, -3.5, -1.2), up * 0.8 - across * 0.35, pages * c12 + across * s12)
    after_l = H.in_palm(halves, (9, -3.5, -1.2), up * 0.8 + across * 0.35, pages * c12 - across * s12)
    add("library book, right hand", "LyudBooks.cpp", H.solve("before", book_r, 0.45, visible=seen_r),
        H.solve("after", after_r, 0.45))
    add("library book, left hand", "LyudBooks.cpp",
        H.solve("before", [], 0.4, visible=seen_l, fixed_fold=0.8 * 0.4, left=True),
        H.solve("after", after_l, 0.4, left=True))
    neck = [B((15.4, 0, -0.9), (18.4, 2.7, 1.95))]
    body = [B((-27.6, 0, -4.6), (27.4, 15, 4.8))]
    nk, ac, bd = np.array([1.0, 0, 0]), np.array([0, 1.0, 0]), np.array([0, 0, 1.0])
    gl = H.in_palm(neck + body, (17, 4.5, -1), bd * 0.8 - ac * 0.2, -ac)
    gr = H.in_palm(neck + body, (-19, 0, 4.25), ac * 0.8 - bd * 0.3 + nk * 0.2, -bd)
    add("guitar, fretting (left) hand", "LyudInstruments.cpp",
        H.solve("before", [], 0.7, visible=gl, fixed_fold=0.8 * 0.7, left=True), H.solve("after", gl, 0.7, left=True))
    add("guitar, strumming (right) hand", "LyudInstruments.cpp",
        H.solve("before", [], 0.55, visible=gr), H.solve("after", gr, 0.55))
    lighter_b = [B((2.5, 0, 1.45), (0.55, 3.65, 1.2))]
    lighter_a = [B((2.5, 0, 2.25), (1.2, 3.65, 0.55))]
    add("lighter, left fist", "LyudSmoking.cpp LighterInLeftPalm / LighterHandPose",
        H.solve("before", [], 0.85, visible=lighter_b, fixed_fold=0.8 * 0.85, left=True, attached=True),
        H.solve("after", lighter_a, 0.85, left=True, attached=True))
    chain = [C((0, 0, 1.8), Y, 6, 1.4)]
    add("funfair chain / rail / bar, left hand", "LyudFunfair.cpp HoldOn",
        H.solve("before", [], 0.85, visible=chain, fixed_fold=0.8 * 0.85, left=True), H.solve("after", chain, 0.85, left=True))
    add("funfair chain / rail / bar, right hand", "LyudFunfair.cpp HoldOn", H.solve("before", chain, 0.85), H.solve("after", chain, 0.85))
    return rows


def main():
    H.REFINE[0] = False
    before = case_rows()
    H.REFINE[0] = True
    after = case_rows()
    rows = [(b[0], b[1], b[2], a[3], b[4]) for b, a in zip(before, after)]
    bad = 0
    out = []
    for item, where, b, a, why in rows:
        vb, va = H.judge(b), H.judge(a)
        bad += va != "good"
        out.append(dict(item=item, where=where, before=vb, after=va, b=b, a=a))
        print("%-48s %-34s | %-28s | %s" % (item[:48], where[:34], vb[:28], va))
    if "--json" in sys.argv:
        print(json.dumps(out, indent=1))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
