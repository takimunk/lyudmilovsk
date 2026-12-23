#!/usr/bin/env python3
"""A reward's "once a day" / "once" gate is saved, so a load does not give it again (docs/audits/unconnected_k_1222.md).

    python3 tools/check_reward_gates.py [-v]      exit 1 on a problem

For every function of the game's C++ (Source/Lyudmilovsk/Private, the developer consoles *Dev*.cpp left out) that gives
the hero something (an item into the pocket: Inv->Add, money: Inv->Earn, a collection's stamp: GiveStamp), every member
it both reads and writes whose name says it remembers a day or a once (...Day, ...Days, ...Week, ...Today, ...Taken,
...Given, ...Gave, ...Paid, ...Claimed, ...Rewarded, ...Once, ...Told) must outlive a load:

  * declared UPROPERTY(SaveGame) in its header, or
  * written into the owner's own save record: named in a function of that .cpp whose name has Sav/Store/Write/Persist,
    or on a line with "Save"/"Saved" (the subsystems that keep a TMap<FString, FString> Saved of "key" -> value).

Otherwise the gate resets on every load while the inventory (saved) keeps what it gave: save after it, load, and it gives
again (round 12's kind: daily limits that reset on load). A gate that is not a reward's (a note, a look) is allow-listed
below with why. It reads source text only; it is a lint, so a hit is read by hand before it is fixed or listed.

Second, a reward before the work (docs/audits/reward_after_work_1222.md): a function that passes game minutes itself
(JumpMinutes, a calendar SetNow, a camera fade to black) and gives something (the gives above, AnnounceStamps, a quest
Notify) before that jump must hold what it gives till the minutes have passed (ULyudCityThings: FModel::HoldRun, the
Pending lists told by TellPendingPay), or a save made in between keeps the reward with the clock not moved. A job's pay
(an Earn of a ...Pay) before the jump is a problem even with a hold in the function. JUMP_ALLOW lists the functions whose
give before a jump is not a reward for those minutes, with why.
"""
import glob
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
SRC = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source", "Lyudmilovsk")
VERBOSE = "-v" in sys.argv

# "<file under Private> <member>": why it need not be saved
ALLOW = {
    "Home/LyudHeroRoom.cpp MindDay": "TickAway: the owner looks in on the hero's plant at most once a day while he is out "
                                     "(HomeModel::Mind keeps its own saved state); not a reward. The pocket Add the lint "
                                     "sees beside it is the shelf's own thing given back (another function of the chunk)",
    "Books/LyudReading.cpp UnreadToldMonth": "the club's 'month's book unread' toast, said once per session each month on "
                                             "purpose (a reminder, not a reward); the GiveStamp the lint sees is the club "
                                             "meeting's own stamp further down, gated by Books->ClubMonths (saved)",
}

# "<file under Private> <Class::Function>": why its give before a jump of the clock is not a reward for those minutes
JUMP_ALLOW = {
    "City/LyudCityThings.cpp ULyudCityThings::Tick": "the load's refunds (a bed's chooser, a game not played, a held "
                                                     "session: money back for what the load does not bring back), not "
                                                     "a reward; the fade further down is an act's, begun in Run",
    "City/LyudCityThings.cpp ULyudCityThings::FinishGame": "a game's pay and stamps come at its end: the play (in real "
                                                           "time) was the work; its minutes after only bring the clock up "
                                                           "to it",
}

GIVES = re.compile(r"(?:Inv|Inventory|Pocket|Purse)\w*->(?:Add|Earn)\(|GiveStamp\(")
JUMP = re.compile(r"\bJumpMinutes\(|->SetNow\(|StartCameraFade\(0\.f, 1\.f")
EARLY_GIVES = re.compile(GIVES.pattern + r"|AnnounceStamps\(|ULyudQuests::Notify\(")
PAY_EARN = re.compile(r"->Earn\([^)]*\bPay\b")
HOLD = re.compile(r"\bHoldRun\(")
FUNC = re.compile(r"^[A-Za-z_][\w:<>\*&, ]*?\b(\w+::~?\w+)\(", re.M)
GATE = re.compile(r"\b([A-Z]\w*(?:Day|Days|Taken|Given|Gave|Paid|Claimed|Rewarded|Once|Told|Week|Today)\w*)\b")
SAVE_FUNC = re.compile(r"::\w*(?:Sav|Store|Write|Persist)\w*\(")


def headers():
    out = {}
    for h in glob.glob(os.path.join(SRC, "**", "*.h"), recursive=True):
        with open(h, encoding="utf-8", errors="replace") as f:
            out[h] = f.read().split("\n")
    return out


def property_above(lines, i):
    """The UPROPERTY(...) line standing alone right over line i (comments skipped), or ""."""
    j = i - 1
    while j >= 0 and (not lines[j].strip() or lines[j].strip().startswith(("//", "/*", "*"))):
        j -= 1
    above = lines[j].strip() if j >= 0 else ""
    return above if above.startswith("UPROPERTY") and not above.endswith(";") else ""


def declarations(hdrs, name, cpp):
    """[(header, line, saved)] of a member declaration of name; the cpp's own headers first."""
    found = []
    rx = re.compile(r"^\s*(?:UPROPERTY\([^)]*\)\s*)?(?:mutable\s+)?[\w:<>, ]+?\s+\b%s\b\s*(?:=[^;]*)?;" % re.escape(name))
    for h, lines in hdrs.items():
        for i, line in enumerate(lines):
            if rx.search(line):
                saved = "SaveGame" in line.split(name)[0] or "SaveGame" in property_above(lines, i)
                found.append((h, i + 1, saved))
    base = os.path.splitext(os.path.basename(cpp))[0][:8]
    own = [d for d in found if os.path.basename(d[0]).startswith(base)]
    return own or found


def main():
    hdrs = headers()
    problems, allowed, gates, jumps = [], [], 0, 0
    for cpp in sorted(glob.glob(os.path.join(SRC, "Private", "**", "*.cpp"), recursive=True)):
        if re.search(r"Dev\w*\.cpp$", cpp):
            continue
        rel = os.path.relpath(cpp, os.path.join(SRC, "Private"))
        with open(cpp, encoding="utf-8", errors="replace") as f:
            text = f.read()
        bodies = re.split(r"\n}\n", text)
        save_text = "\n".join(b for b in bodies if SAVE_FUNC.search(b)) + "\n" + \
            "\n".join(line for line in text.split("\n") if "Save" in line)
        seen = set()
        for body in bodies:
            if not GIVES.search(body):
                continue
            for m in GATE.finditer(body):
                name = m.group(1)
                if name in seen:
                    continue
                # written here (a gate it sets), and not a local of the function
                if not re.search(r"\b%s\s*(?:=[^=]|\+=|-=|\+\+|\.Add\(|\.Emplace\(|\.FindOrAdd\()" % name, body):
                    continue
                if re.search(r"\b(?:const\s+)?(?:int32|int64|int|uint8|uint32|auto|bool|float|double|FString|FName|long long)\s+%s\b" % name, body):
                    continue
                decl = declarations(hdrs, name, cpp)
                if not decl:
                    continue
                seen.add(name)
                gates += 1
                if any(d[2] for d in decl) or re.search(r"\b%s\b" % name, save_text):
                    if VERBOSE:
                        print("saved   %s %s" % (rel, name))
                    continue
                key = "%s %s" % (rel, name)
                where = "%s:%d" % (os.path.relpath(decl[0][0], ROOT), decl[0][1])
                if key in ALLOW:
                    allowed.append("%s (%s): %s" % (key, where, ALLOW[key]))
                else:
                    problems.append("%s gates a reward but is not saved (%s): UPROPERTY(SaveGame), or put it in the owner's save "
                                    "record, or allow-list it here with why" % (key, where))
        # a reward before the work: the gives ahead of the function's own first jump of the clock
        for body in bodies:
            jump = JUMP.search(body)
            if not jump:
                continue
            heads = list(FUNC.finditer(body, 0, jump.start()))
            if not heads:
                continue
            name, start = heads[-1].group(1), heads[-1].start()
            early = list(EARLY_GIVES.finditer(body, start, jump.start()))
            if not early:
                continue
            jumps += 1
            pay = [g for g in early if PAY_EARN.search(body[g.start():body.find("\n", g.start())])]
            if not pay and HOLD.search(body, start):
                if VERBOSE:
                    print("held    %s %s" % (rel, name))
                continue
            key = "%s %s" % (rel, name)
            line = text.count("\n", 0, text.find(body)) + body.count("\n", 0, (pay or early)[0].start()) + 1
            if key in JUMP_ALLOW:
                allowed.append("%s (Private/%s:%d): %s" % (key, rel, line, JUMP_ALLOW[key]))
            else:
                problems.append("%s gives at Private/%s:%d (%s) before its minutes pass (Private/%s:%d): hold it till they "
                                "have (FModel::HoldRun and the Pending lists), or allow-list it in JUMP_ALLOW with why"
                                % (key, rel, line, (pay or early)[0].group(0), rel,
                                   text.count("\n", 0, text.find(body)) + body.count("\n", 0, jump.start()) + 1))
    for p in problems:
        print("PROBLEM " + p)
    if VERBOSE:
        for a in allowed:
            print("allowed " + a)
    print("check_reward_gates: %d gates of rewards, %d gives before a jump of the clock, %d allowed, %d problems"
          % (gates, jumps, len(allowed), len(problems)))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
