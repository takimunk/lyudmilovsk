#!/usr/bin/env python3
"""How loud the committed sound effects are, and whether their loops wrap cleanly (docs/sound.md "Making and checking").

Reads every audio/sfx/<group>/<id>_<nn>.wav (through git-lfs: a pointer file in the work tree is read from
.git/lfs/objects, so `git lfs fetch -I 'audio/sfx/**'` is enough, nothing is checked out or rewritten) and prints per
take: peak dBFS, RMS dBFS and an integrated loudness close to LUFS (ITU-R BS.1770 K-weighting applied in the frequency
domain, 400 ms blocks, -70 LUFS absolute and -10 LU relative gates); per pool (one id's takes) the mean, and how far the
pool is from its group's median. Loops (sidecar "loop": true) get a seam check: the jump from the last sample to the
first against the take's typical step, and the level of the last 50 ms against the first 50 ms.

  python3 tools/audio_levels.py                 the pools, the outliers and the loop seams
  python3 tools/audio_levels.py --takes         every take
  python3 tools/audio_levels.py --gains         also the pool trims the outliers would want (Content/City/sound_gain.json)
  python3 tools/audio_levels.py --write-gains   writes them there (the soundscape reads it once: LoadSounds)
  python3 tools/audio_levels.py --voices        also every speaker's level over audio/voice/<lang>/ (git lfs fetch -I
                                                'audio/voice/**'), and with --write-gains their trims ("voices")
  python3 tools/audio_levels.py --birds         also the birds' calls (audio/birds/<Species>/S_*.wav), and with
                                                --write-gains their trims by asset name ("assets")

Measuring only: never re-encode or rewrite a wav; a level fix goes in code or data (docs/audits/sound_polish_1222.md).
"""
import argparse
import json
import math
import os
import re
import sys
import wave

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SFX = os.path.join(ROOT, "audio", "sfx")
VOICE = os.path.join(ROOT, "audio", "voice")
BIRDS = os.path.join(ROOT, "audio", "birds")
GAINS = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "City", "sound_gain.json")

# a pool this far (LU) from its group's median gets a trim, at most MAX_TRIM_DB either way: the callers' own volume
# arguments were set by ear against the sounds as they are, so only the plain outliers are pulled in
OUTLIER_LU = 6.0
MAX_TRIM_DB = 6.0
# groups whose pools are meant to differ (a far horn vs a near click) are judged against the whole set, not each other
WHOLE_SET_GROUPS = {"far"}
# loud or quiet on purpose, left as they are: a train's horn is the loudest thing in town, the club's room tone sits under
# its typing, the radio's static and the stopwatch are beds under other things
KEEP = {"horn", "club_room_tone", "radio_static", "sail_stopwatch", "swim_underwater"}
# The pool trims actually written (dB), chosen from the outliers above by where and how each pool is heard: the town's
# stand-ins for its acts (sail_flag_light is wind_soft in 53 acts, sail_sail_roll sheets_rustle in 31, radio_pips
# morse_beep, the whistles whistle_short, the megaphone's squeal mic_feedback) and the pools played straight through
# PlayEffect. Left out on purpose: the yacht school's own mix (LyudSail::Sound, tuned in tools/sailsoundsim), the
# spacecraft's and the funfair's loops (their owners drive their levels every frame), and the ids a feature loads by path
# (the festival, the train, the bikes): a pool trim never reaches those.
POOL_TRIMS_DB = {
    "kettle_whistle": -6.0, "music_box": -4.0, "radio_tune": -5.0, "pencil_scratch": +5.0, "scissors": +3.0,
    "vinyl_crackle": +4.0, "airlock_beep": -4.0, "foghorn_far": -4.0, "radio_chime": -5.0, "radio_pips": -5.0,
    "door_bell": -5.0, "sail_megaphone_squeal": -6.0, "sail_whistle_short": -5.0, "sail_whistle_long": -5.0,
    "sail_whistle_recall": -5.0, "sail_horn_short": -3.0, "sail_horn_long": -3.0, "sail_sail_roll": +5.0,
    "sail_flag_light": +6.0, "sail_megaphone_click": +6.0, "sail_mast_creak": +4.0, "pack_open": +4.0,
    "cabin_door": +3.0,
}
# a take this far (LU) from its pool's median is pulled to TAKE_TARGET_LU of it: the diary's two "take" sounds were 9 LU
# apart, so one in two openings was all but silent
TAKE_OUTLIER_LU = 3.0
TAKE_TARGET_LU = 1.5
# a boost never takes a take's peak over this (LUFS understates a click: sail_start_clap reads -34 LUFS at -1 dBFS)
PEAK_CEILING_DB = -1.0
# The voices (audio/voice/<lang>/line.<speaker>.<line>.<n>.wav): the speakers were generated 10 LU apart (-23.5 the
# quietest, -13 the loudest, the same in every language), so a talk went from a murmur to a shout between two people.
# Each speaker is trimmed toward VOICE_TARGET_LUFS (its median over the three languages), at most VOICE_MAX_CUT_DB down
# and VOICE_MAX_BOOST_DB up, a boost never past PEAK_CEILING_DB on its loudest line. The public-address voices (the cable
# car's announcer, the spacecraft's automaton) stay a little louder than a person in the room.
VOICE_TARGET_LUFS = -20.0
VOICE_TARGETS = {"transport": -16.0, "flightauto": -16.0}
VOICE_MAX_CUT_DB = 8.0
VOICE_MAX_BOOST_DB = 3.0


# The birds' calls (tools/birdsim/bird_calls.py, each peak-normalised to -3 dBFS): the tonal songs came out at -5 LUFS,
# 18 LU over the town's sounds and 15 over a voice, while the clicks and chacks sit at -16..-22; a robin singing on the
# fence drowned a talk. Each call is trimmed toward BIRD_TARGET_LUFS, at most BIRD_MAX_CUT_DB down and BIRD_MAX_BOOST_DB up
# (a boost never past PEAK_CEILING_DB; LUFS understates a short click, so they are hardly raised).
BIRD_TARGET_LUFS = -13.0
BIRD_MAX_CUT_DB = 8.0
BIRD_MAX_BOOST_DB = 3.0


def bird_trims():
    """({asset name: linear} for the calls away from the target by more than a dB, missing LFS objects, the levels)."""
    out, levels, missing = {}, [], 0
    for species in sorted(os.listdir(BIRDS)) if os.path.isdir(BIRDS) else []:
        sdir = os.path.join(BIRDS, species)
        for name in sorted(os.listdir(sdir)) if os.path.isdir(sdir) else []:
            if not (name.startswith("S_") and name.endswith(".wav")):
                continue
            p = lfs_object_path(os.path.join(sdir, name))
            if not p:
                missing += 1
                continue
            x, rate = read_wav(p)
            lu, peak = loudness(x, rate), db(float(np.max(np.abs(x))))
            levels.append((lu, peak, name[:-4]))
            trim = BIRD_TARGET_LUFS - lu
            trim = max(-BIRD_MAX_CUT_DB, min(BIRD_MAX_BOOST_DB, trim, PEAK_CEILING_DB - peak if trim > 0 else trim))
            if abs(trim) >= 1.0:
                out[name[:-4]] = round(10 ** (trim / 20.0), 3)
    return out, missing, sorted(levels)


def voice_levels():
    """{speaker: (median LUFS over every language, loudest peak dBFS, lines)} of the committed voice lines; missing: how
    many have no LFS object here."""
    per = {}
    missing = 0
    for lang in sorted(os.listdir(VOICE)) if os.path.isdir(VOICE) else []:
        ldir = os.path.join(VOICE, lang)
        for name in sorted(os.listdir(ldir)):
            m = re.match(r"line\.([^.]+)\..+\.wav$", name)
            if not m:
                continue
            p = lfs_object_path(os.path.join(ldir, name))
            if not p:
                missing += 1
                continue
            x, rate = read_wav(p)
            lu = loudness(x, rate)
            if lu > -90.0:
                per.setdefault(m.group(1), []).append((lu, db(float(np.max(np.abs(x))))))
    out = {}
    for spk, v in per.items():
        out[spk] = (float(np.median([a for a, _ in v])), max(b for _, b in v), len(v))
    return out, missing


def voice_trims(levels):
    """{speaker: linear} for the speakers away from their target by more than half a dB."""
    out = {}
    for spk, (lu, peak, _) in sorted(levels.items()):
        trim = VOICE_TARGETS.get(spk, VOICE_TARGET_LUFS) - lu
        trim = max(-VOICE_MAX_CUT_DB, min(VOICE_MAX_BOOST_DB, trim, PEAK_CEILING_DB - peak if trim > 0 else trim))
        if abs(trim) >= 0.5:
            out[spk] = round(10 ** (trim / 20.0), 3)
    return out


def lfs_object_path(path):
    with open(path, "rb") as f:
        head = f.read(200)
    if not head.startswith(b"version https://git-lfs"):
        return path
    m = re.search(rb"oid sha256:([0-9a-f]{64})", head)
    if not m:
        return None
    oid = m.group(1).decode()
    git_dir = os.path.join(ROOT, ".git")
    if os.path.isfile(git_dir):
        # a worktree: .git is "gitdir: <main>/.git/worktrees/<name>"; the objects are the main repo's
        with open(git_dir) as f:
            g = f.read().split(":", 1)[1].strip()
        git_dir = os.path.normpath(os.path.join(g, "..", ".."))
    p = os.path.join(git_dir, "lfs", "objects", oid[:2], oid[2:4], oid)
    return p if os.path.exists(p) else None


def read_wav(path):
    with wave.open(path, "rb") as w:
        ch, width, rate, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    if width == 2:
        x = np.frombuffer(raw, dtype="<i2").astype(np.float64) / 32768.0
    elif width == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3)
        v = (b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16))
        v = np.where(v & 0x800000, v - 0x1000000, v)
        x = v.astype(np.float64) / 8388608.0
    elif width == 4:
        x = np.frombuffer(raw, dtype="<i4").astype(np.float64) / 2147483648.0
    else:
        x = (np.frombuffer(raw, dtype=np.uint8).astype(np.float64) - 128.0) / 128.0
    return x.reshape(-1, ch), rate


def k_weight_power(freqs, rate):
    """|H(f)|^2 of BS.1770's two K-weighting stages (the 48 kHz coefficients' analogue shapes, good at any rate)."""
    f = np.maximum(freqs, 1e-3)
    # high shelf, +4 dB above ~1.5 kHz
    shelf_db = 4.0 / (1.0 + (1681.97 / f) ** 2)
    # high pass, 2nd order at ~38 Hz
    hp = (f / 38.13) ** 4 / (1.0 + (f / 38.13) ** 4)
    return 10 ** (shelf_db / 10.0) * hp


def loudness(x, rate):
    block = int(0.4 * rate)
    hop = int(0.1 * rate)
    if len(x) < block:
        pad = np.zeros((block - len(x), x.shape[1]))
        x = np.vstack([x, pad])
    w = k_weight_power(np.fft.rfftfreq(block, 1.0 / rate), rate)
    powers = []
    for s in range(0, len(x) - block + 1, hop):
        p = 0.0
        for c in range(x.shape[1]):
            X = np.fft.rfft(x[s:s + block, c])
            p += np.sum(np.abs(X) ** 2 * w) * 2.0 / (block * block)
        powers.append(p)
    powers = np.array(powers)
    lk = -0.691 + 10 * np.log10(np.maximum(powers, 1e-12))
    gated = powers[lk > -70.0]
    if len(gated) == 0:
        return -99.0
    rel = -0.691 + 10 * np.log10(np.mean(gated)) - 10.0
    gated = powers[(lk > -70.0) & (lk > rel)]
    return float(-0.691 + 10 * np.log10(np.mean(gated))) if len(gated) else -99.0


def db(v):
    return 20 * math.log10(max(v, 1e-9))


def seam(x, rate):
    m = x.mean(axis=1)
    steps = np.abs(np.diff(m))
    typical = float(np.percentile(steps, 99)) + 1e-9
    jump = abs(float(m[0] - m[-1]))
    k = max(int(0.05 * rate), 1)
    head = db(float(np.sqrt(np.mean(m[:k] ** 2))))
    tail = db(float(np.sqrt(np.mean(m[-k:] ** 2))))
    return jump / typical, tail - head


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--takes", action="store_true")
    ap.add_argument("--gains", action="store_true")
    ap.add_argument("--write-gains", action="store_true")
    ap.add_argument("--voices", action="store_true")
    ap.add_argument("--birds", action="store_true")
    a = ap.parse_args()

    takes = []
    missing = 0
    for group in sorted(os.listdir(SFX)):
        gdir = os.path.join(SFX, group)
        if not os.path.isdir(gdir):
            continue
        for name in sorted(os.listdir(gdir)):
            if not name.endswith(".wav"):
                continue
            m = re.match(r"(.+)_(\d\d)\.wav$", name)
            pool = m.group(1) if m else name[:-4]
            p = lfs_object_path(os.path.join(gdir, name))
            if not p:
                missing += 1
                continue
            side = os.path.join(gdir, name[:-4] + ".json")
            loop = False
            if os.path.exists(side):
                try:
                    loop = bool(json.load(open(side, encoding="utf-8")).get("loop"))
                except ValueError:
                    pass
            x, rate = read_wav(p)
            peak = db(float(np.max(np.abs(x)))) if len(x) else -99.0
            rms = db(float(np.sqrt(np.mean(x ** 2)))) if len(x) else -99.0
            t = dict(group=group, pool=pool, take=name, peak=peak, rms=rms, lufs=loudness(x, rate), loop=loop,
                     seconds=len(x) / rate)
            if loop:
                t["seam_jump"], t["seam_db"] = seam(x, rate)
            takes.append(t)
    if missing:
        print("(%d takes have no LFS object here: git lfs fetch -I 'audio/sfx/**')" % missing)

    if a.takes:
        print("%-12s %-34s %7s %7s %7s %6s" % ("group", "take", "peak", "rms", "lufs", "sec"))
        for t in takes:
            print("%-12s %-34s %7.1f %7.1f %7.1f %6.1f%s" % (t["group"], t["take"], t["peak"], t["rms"], t["lufs"], t["seconds"],
                                                       "  loop" if t["loop"] else ""))

    pools = {}
    for t in takes:
        pools.setdefault((t["group"], t["pool"]), []).append(t)
    rows = []
    for (group, pool), ts in pools.items():
        rows.append(dict(group=group, pool=pool, n=len(ts), lufs=float(np.mean([t["lufs"] for t in ts])),
                         peak=max(t["peak"] for t in ts), spread=max(t["lufs"] for t in ts) - min(t["lufs"] for t in ts),
                         loop=any(t["loop"] for t in ts)))
    every = float(np.median([r["lufs"] for r in rows]))
    by_group = {}
    for r in rows:
        by_group.setdefault(r["group"], []).append(r["lufs"])
    print("\nall pools: %d takes in %d pools, median %.1f LUFS; per group (median, min..max):" % (len(takes), len(rows), every))
    for g, v in sorted(by_group.items()):
        print("  %-12s %3d pools  %6.1f  (%6.1f .. %6.1f)" % (g, len(v), float(np.median(v)), min(v), max(v)))

    print("\noutliers (a pool over %.0f LU from its group's median; loops and one-shots apart):" % OUTLIER_LU)
    gains = {}
    for r in sorted(rows, key=lambda q: (q["group"], q["pool"])):
        same = [q["lufs"] for q in rows if q["group"] == r["group"] and q["loop"] == r["loop"]]
        ref = every if r["group"] in WHOLE_SET_GROUPS or len(same) < 3 else float(np.median(same))
        off = r["lufs"] - ref
        if abs(off) >= OUTLIER_LU:
            trim = max(-MAX_TRIM_DB, min(MAX_TRIM_DB, -(abs(off) - OUTLIER_LU / 2) * math.copysign(1, off)))
            trim = min(trim, PEAK_CEILING_DB - r["peak"])
            note = "kept" if r["pool"] in KEEP else ("trim %+.1f dB" % trim if abs(trim) >= 1.0 else "no headroom")
            if r["pool"] not in KEEP and abs(trim) >= 1.0:
                gains[r["pool"]] = round(10 ** (trim / 20.0), 3)
            print("  %-12s %-28s %6.1f LUFS  %+5.1f LU  peak %5.1f  %s-> %s" % (
                r["group"], r["pool"], r["lufs"], off, r["peak"], "loop " if r["loop"] else "", note))
    print("\ntakes within a pool far apart (over 6 LU):")
    for r in rows:
        if r["spread"] > 6.0:
            print("  %-12s %-28s spread %.1f LU over %d takes" % (r["group"], r["pool"], r["spread"], r["n"]))
    print("\nhot peaks (over -0.5 dBFS):")
    for t in takes:
        if t["peak"] > -0.5:
            print("  %-12s %-34s peak %.2f" % (t["group"], t["take"], t["peak"]))
    print("\nloop seams (jump over 3x the take's 99th-percentile step, or the ends over 3 dB apart):")
    for t in takes:
        if t["loop"] and (t["seam_jump"] > 3.0 or abs(t["seam_db"]) > 3.0):
            print("  %-12s %-34s jump %.1fx  ends %+.1f dB" % (t["group"], t["take"], t["seam_jump"], t["seam_db"]))

    take_gains = {}
    for (group, pool), ts in pools.items():
        if len(ts) < 2 or group == "sailing":
            continue
        med = float(np.median([t["lufs"] for t in ts]))
        for t in ts:
            off = t["lufs"] - med
            if abs(off) > TAKE_OUTLIER_LU:
                trim = -(abs(off) - TAKE_TARGET_LU) * math.copysign(1, off)
                trim = min(trim, PEAK_CEILING_DB - t["peak"])
                if abs(trim) >= 1.0:
                    take_gains[t["take"][:-4]] = round(10 ** (trim / 20.0), 3)
    pool_peak = {r["pool"]: r["peak"] for r in rows}
    chosen = {}
    for pool, trim in POOL_TRIMS_DB.items():
        if pool in pool_peak:
            trim = min(trim, PEAK_CEILING_DB - pool_peak[pool])
        chosen[pool] = round(10 ** (trim / 20.0), 3)
    if a.gains or a.write_gains:
        print("\nthe trims written (pools, chosen in POOL_TRIMS_DB): %s" % json.dumps(chosen, sort_keys=True))
        print("takes pulled toward their pool: %s" % json.dumps(take_gains, sort_keys=True))
        gains = dict(chosen)
        gains.update(take_gains)
        print("\npool trims: %s" % json.dumps(gains, sort_keys=True))
    voices = None
    if a.voices:
        levels, vmissing = voice_levels()
        print("\nvoices (median LUFS over every language, loudest peak, lines; %d lines have no LFS object here):" % vmissing)
        for spk, (lu, peak, n) in sorted(levels.items(), key=lambda kv: kv[1][0]):
            print("  %-22s %6.1f LUFS  peak %5.1f  %4d lines" % (spk, lu, peak, n))
        if levels and not vmissing:
            voices = voice_trims(levels)
            print("voice trims: %s" % json.dumps(voices, sort_keys=True))
        else:
            print("(not every voice line is here: the voices' trims are left as they are)")
    assets = None
    if a.birds:
        birds, bmissing, blevels = bird_trims()
        print("\nbird calls (%d, %d have no LFS object here): median %.1f LUFS, %.1f .. %.1f" % (
            len(blevels), bmissing, float(np.median([l for l, _, _ in blevels])) if blevels else 0.0,
            blevels[0][0] if blevels else 0.0, blevels[-1][0] if blevels else 0.0))
        if blevels and not bmissing:
            assets = birds
            print("bird trims: %s" % json.dumps(birds, sort_keys=True))
        else:
            print("(not every call is here: their trims are left as they are)")
    if a.write_gains:
        # measured without the voices or the birds: keep the trims the file has for them
        try:
            old_doc = json.load(open(GAINS, encoding="utf-8"))
        except (OSError, ValueError):
            old_doc = {}
        if voices is None:
            voices = old_doc.get("voices", {})
        if assets is None:
            assets = old_doc.get("assets", {})
        doc = {"_comment": "Level trims (linear) for committed sounds far from their group's or pool's level: a key is a pool "
                           "(every take of it) or one take (<pool>_<nn>). Generated by tools/audio_levels.py --write-gains "
                           "(edit POOL_TRIMS_DB there, not this file); ULyudSoundscapeSubsystem reads it once (LoadSounds) and "
                           "multiplies every PlayEffect and AttachLoop of the sound by it. The wavs themselves are never rewritten. "
                           "\"voices\": a speaker's trim (audio/voice/<lang>/line.<speaker>.*, --voices, VOICE_TARGET_LUFS), "
                           "on every line of theirs the soundscape, the talks and the quests play. \"assets\": a sound by its "
                           "asset name that a feature loads itself (the birds' calls, --birds), on its every play.",
               "gains": dict(sorted(gains.items())),
               "voices": dict(sorted(voices.items())),
               "assets": dict(sorted(assets.items()))}
        with open(GAINS, "w", encoding="utf-8") as f:
            json.dump(doc, f, indent=1, ensure_ascii=False)
            f.write("\n")
        print("wrote %s (%d pools)" % (os.path.relpath(GAINS, ROOT), len(gains)))


if __name__ == "__main__":
    sys.exit(main())
