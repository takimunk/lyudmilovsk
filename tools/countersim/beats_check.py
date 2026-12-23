#!/usr/bin/env python3
"""The first hours' hand-over beats, checked outside the engine (docs/audits/first_hours_b_1222.md).

The vending machine, the change on a counter, the ticket box, the conductor's punch and the thrown seeds are timed by
constants in their C++ files: what the hand does, when each sound lands and when the thing moves. This reads those
constants and checks that the beats come in the right order and meet (the goods hit the tray on the drop's thud, the
coins are heard once the fingers are at the slot, the ticket is out before the hand comes for it, the seeds leave the
palm after the swing began...). When the drop's take is in the checkout as a real wav (git lfs), the thud's moment in it
is measured too.

Usage: python3 tools/countersim/beats_check.py   (exit 1 on a failed check)
"""
import array
import os
import re
import sys
import wave

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source", "Lyudmilovsk", "Private")
FAILS = []
CHECKS = 0


def consts(rel):
    text = open(os.path.join(SRC, rel), encoding="utf-8").read()
    out = {}
    for m in re.finditer(r"constexpr\s+(?:float|double)\s+(\w+)\s*=\s*([^;]+);", text):
        out[m.group(1)] = m.group(2).strip()
    return out, text


def value(table, name, seen=None):
    expr = table[name]
    expr = re.sub(r"(\d+(?:\.\d*)?)f\b", r"\1", expr)
    for ident in set(re.findall(r"[A-Za-z_]\w*", expr)):
        if ident in table:
            expr = re.sub(r"\b%s\b" % ident, "(%r)" % value(table, ident), expr)
    return float(eval(expr, {"__builtins__": {}}))  # noqa: S307 (our own source's arithmetic)


def check(ok, what):
    global CHECKS
    CHECKS += 1
    if not ok:
        FAILS.append(what)


def thud_seconds(path):
    """The loudest 50 ms of a wav, in seconds from its start; None for an LFS pointer or no file."""
    if not os.path.exists(path) or os.path.getsize(path) < 1000:
        return None
    w = wave.open(path)
    n, rate, ch = w.getnframes(), w.getframerate(), w.getnchannels()
    a = array.array("h", w.readframes(n))
    if ch > 1:
        a = a[::ch]
    step = rate // 20
    env = [max((abs(x) for x in a[i:i + step]), default=0) for i in range(0, len(a), step)]
    return env.index(max(env)) * step / rate


# the vending machine: coins at the slot, the motor, the goods on the tray with the thud
v, vtext = consts("VendingMachine.cpp")
touch_blend = 0.24          # UHeroReachComponent::TickTouch's BlendTime: the palm is at the thing by then
land = value(v, "VendPayTime") + value(v, "VendFallEnd") * value(v, "DispenseTime")
thud = value(v, "VendMotorAt") + value(v, "VendThudIn")
check(abs(land - thud) < 0.02, "vending: the goods land %.2f s after E, the drop's thud %.2f s" % (land, thud))
check(value(v, "VendCoinsAt") >= touch_blend, "vending: the coins are heard before the fingers reach the slot")
check(value(v, "VendMotorAt") > value(v, "VendCoinsAt") + 0.15, "vending: the motor starts on top of the coins")
check(value(v, "VendPayTime") > 0.0, "vending: the goods set off before E")
check("VendMotorAt + 0.05f" in vtext, "vending: the touch at the slot lasts until the motor starts")
take = thud_seconds(os.path.join(ROOT, "audio", "sfx", "club", "vending_drop_01.wav"))
if take is not None:
    check(abs(take - value(v, "VendThudIn")) <= 0.12, "vending: vending_drop_01's loudest moment is %.2f s in, VendThudIn %.2f" % (take, value(v, "VendThudIn")))

# the change: counted onto the counter, then swept up within the time the coins stay
h, _ = consts("People/LyudHandOff.cpp")
check(3 * value(h, "CoinEvery") + value(h, "SweepAfter") + value(h, "SweepReach") + value(h, "SweepSlide") < value(h, "CoinsStay"),
      "change: three coins laid and swept take longer than the coins stay")
check(value(h, "SweepReach") >= touch_blend - 0.01, "change: the coins slide before the palm is over them")
check(value(h, "CoinsAfter") > 0.45, "change: the server's hand has no time to go down before the first coin")
# the catch paid for: the seller's hand is back from the fish (ReachToward 1.2 s) before it goes down for the coins
t, ttext = consts("People/CounterTrade.cpp")
m = re.search(r"ShowChange\(Payer, CounterAt, [^;]*, ([\d.]+)f\)", ttext)
check(m is not None and float(m.group(1)) - 0.45 >= 1.2, "fish: the coins' reach starts while the hand is still out for the fish")

# the ticket box: coins at the slot, the ticket printed, then the hand
p, ptext = consts("Railway/LyudTrainPassenger.cpp")
check(value(p, "BuyCoinsAt") >= touch_blend, "ticket box: the coins are heard before the fingers reach the slot")
check(value(p, "BuyPrintAt") > value(p, "BuyCoinsAt") + 0.2, "ticket box: the ticket comes out on top of the coins")
check(value(p, "BuyPrintAt") + value(p, "BuyPrintFor") + 1.6 < value(p, "BuyGiveUp"),
      "ticket box: the card is given up before the hand could take it (Take ~1.55 s)")
check("BuyBox < 0 && UI->PromptAllows(this)" in ptext, "ticket box: E again while a ticket comes out buys another")
check("Now < PhaseUntil + 3.5" in ptext, "conductor: the verdict may wait for the held-out ticket for ever")

# the thrown seeds: the pinch, the swing, the release, the landing
b, _ = consts("BirdTame.cpp")
check(0.25 < value(b, "TossSwingAt") < value(b, "TossReleaseAt") < value(b, "TossHandEnd"),
      "toss: the seeds leave the palm outside the swing")
check(value(b, "TossReleaseAt") + value(b, "TossFlight") < 1.5, "toss: the seeds are in the air too long (the birds wait for them)")
check(value(b, "TossFlight") >= 0.35, "toss: the arc is too quick to be seen")

print("first-hours beats: %d checks, %d failed" % (CHECKS, len(FAILS)))
for f in FAILS:
    print("  FAIL", f)
sys.exit(1 if FAILS else 0)
