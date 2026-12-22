#!/usr/bin/env python3
"""The pocket drink's level across a cut, a finish and a save (docs/audits/robust_hands_1222.md).

A copy of ULyudInventoryUI's drink (LyudInventory.cpp: Use, OnSip, SwallowsDue, the Consumed callback) and of the reach's
sip step (UHeroReachComponent::Drink: the level goes 1 -> 0 over 4.5 s x max(start, 0.3)), at 60 frames a second. A save
reads the pocket (ULyudInventory::Started, Counts) as it is on that frame; a load starts the next drink from it.

Checks (exit 1 on a failure):
  - saved at any frame of a drink, the level the pocket keeps is never more than one swallow (0.25) above the truth;
    before this round it kept the level from before the drink (a save at the lips loaded the bottle full again);
  - Tab at any frame of the sip keeps the exact level (put back open), or finishes it when 0.15 or less is left;
  - a finished drink takes the bottle out of the pocket, leaves the empty one and forgets the open level;
  - an open bottle taken out again starts at its level and the swallows heard before are not heard again (four in all).
"""
import math
import sys

FPS = 60.0
FAILS = []


def check(ok, what):
    print(("  ok   " if ok else "  FAIL ") + what)
    if not ok:
        FAILS.append(what)


def swallows_due(level):
    return max(0, min(4, math.floor((1.0 - level) * 4.0 - 0.2) + 1))


class Pocket:
    def __init__(self):
        self.counts = {"soda": 1}
        self.started = {}


def drink(pocket, cut_at=None, save_at=None, fixed=True):
    """One drink of "soda" from the pocket. cut_at / save_at: seconds into the sip step. Returns (pocket after, the
    level the hero had at save_at and what the pocket said then, swallows heard)."""
    start = min(max(pocket.started.get("soda", 1.0), 0.05), 1.0)
    drink_left = start
    gulps = swallows_due(start)
    heard = 0
    seconds = 4.5 * max(start, 0.3)
    saved = None
    cut = False
    t = 0.0
    while True:
        t += 1.0 / FPS
        u = min(t / seconds, 1.0)
        if cut_at is not None and t >= cut_at:
            cut = True
            break
        level = start * (1.0 - u)
        # OnSip
        drink_left = level
        due = swallows_due(level)
        if due > gulps:
            gulps = due
            heard += 1
            if fixed and pocket.counts.get("soda", 0) > 0 and 0.0 < level < 0.999:
                pocket.started["soda"] = level
        if save_at is not None and saved is None and t >= save_at:
            saved = (level, pocket.started.get("soda", 1.0))
        if u >= 1.0:
            break
    # the Consumed callback
    if cut and drink_left > 0.15:
        if pocket.counts.get("soda", 0) > 0:
            if drink_left < 0.999:
                pocket.started["soda"] = drink_left
            else:
                pocket.started.pop("soda", None)
    else:
        if pocket.counts.get("soda", 0) > 0:
            pocket.started.pop("soda", None)
        pocket.counts["soda"] -= 1
        if pocket.counts["soda"] <= 0:
            del pocket.counts["soda"]
            pocket.started.pop("soda", None)
        pocket.counts["empty_bottle"] = pocket.counts.get("empty_bottle", 0) + 1
    return pocket, saved, heard, drink_left


def main():
    print("pocket drink: the level across a save, a cut and a finish")
    for fixed in (False, True):
        worst = 0.0
        for i in range(1, 270):
            _, saved, _, _ = drink(Pocket(), save_at=i / FPS, fixed=fixed)
            if saved:
                worst = max(worst, saved[1] - saved[0])
        label = "after" if fixed else "before"
        if fixed:
            check(worst <= 0.25 + 1e-6, "%s: saved mid-drink, the pocket's level is at most one swallow above the truth (worst %.2f)" % (label, worst))
        else:
            print("  (%s: saved mid-drink, the pocket kept the level from before the drink: up to %.2f too full)" % (label, worst))
    bad = 0
    for i in range(1, 270):
        p, _, _, left = drink(Pocket(), cut_at=i / FPS)
        if left > 0.15:
            bad += abs(p.started.get("soda", 1.0) - left) > 1e-6 or p.counts.get("soda", 0) != 1
        else:
            bad += p.counts.get("soda", 0) != 0 or p.counts.get("empty_bottle", 0) != 1
    check(bad == 0, "Tab at any frame keeps the exact level, or finishes it at 0.15 or less (%d wrong)" % bad)
    p, _, heard, _ = drink(Pocket())
    check(p.counts.get("soda", 0) == 0 and p.counts.get("empty_bottle") == 1 and "soda" not in p.started and heard == 4,
          "a whole drink: the bottle gone, the empty one in the pocket, four swallows (%d)" % heard)
    worst_heard = 0
    for i in range(30, 260, 7):
        p, _, h1, left = drink(Pocket(), cut_at=i / FPS)
        if left <= 0.15:
            continue
        p, _, h2, _ = drink(p)
        worst_heard = max(worst_heard, abs(h1 + h2 - 4))
    check(worst_heard == 0, "an open bottle drunk on later: four swallows in all, none heard twice (off by %d)" % worst_heard)
    two = Pocket()
    two.counts["soda"] = 2
    two, _, _, _ = drink(two, cut_at=1.5)
    two, _, _, _ = drink(two)
    check(two.counts.get("soda") == 1 and "soda" not in two.started,
          "two bottles: the open one finished, the next one comes out full")
    if FAILS:
        print("%d failed" % len(FAILS))
        sys.exit(1)
    print("all ok")


if __name__ == "__main__":
    main()
