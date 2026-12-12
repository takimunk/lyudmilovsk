"""Makes the weekend fair's sounds procedurally (numpy only, seeded: the same files every run), docs/weekend_fair.md:

  audio/sfx/funfair/wfair_organ_01.wav    the barrel organ's waltz (our own tune, 16 bars in 3/4): flute pipes with a
                                          chiff, an oom-pah-pah of stopped pipes, the crank's uneven wind; a seamless loop
  audio/sfx/funfair/wfair_organ_eve_01.wav the evening's tune once the bulbs are lit (our own, 32 bars of a slow waltz in A
                                          minor turning to C major and back): soft stopped pipes with a tremulant, a
                                          celesta rank, held chords; a seamless loop of ~63 s
  audio/sfx/funfair/wfair_bell_01..02.wav the keeper's brass bell (one stroke; the swing boats' bell rings the same)

    python3 tools/funfair_sounds.py                 # into audio/sfx/funfair (same bytes every run)
    python3 tools/funfair_sounds.py --out /tmp/snd  # into /tmp/snd/funfair/ to listen first
then on the Mac unreal/scripts/import_audio.py with IMPORT_ONLY=funfair (/Game/Audio/Funfair/S_<id>_<nn>; pools in
LyudSoundscape.cpp). Each wav gets a .json sidecar (generator, seed, sha256, loop). Released under CC BY 4.0 with the
project's assets. The wavs are made and committed on the Mac (LFS), not from the cloud.
"""
import argparse
import hashlib
import json
import os

import numpy as np

from festival_sounds import RATE, band, fade, norm
from food_sounds import write_pcm16

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
SFX = os.path.join(ROOT, "audio", "sfx")

BPM = 138.0
BEAT = 60.0 / BPM
# The tune: (semitones from C5, beats) per bar, 16 bars of 3/4. Ours, written for the game.
TUNE = [
    [(4, 1), (7, 1), (12, 1)], [(11, 2), (9, 1)], [(7, 1), (5, 1), (4, 1)], [(2, 3)],
    [(5, 1), (9, 1), (14, 1)], [(12, 2), (11, 1)], [(9, 1), (7, 1), (5, 1)], [(4, 3)],
    [(4, 1), (7, 1), (12, 1)], [(16, 2), (14, 1)], [(12, 1), (9, 1), (5, 1)], [(9, 3)],
    [(14, 1), (12, 1), (11, 1)], [(7, 2), (11, 1)], [(14, 1), (11, 1), (7, 1)], [(12, 3)],
]
# The bass and the chord of each bar (semitones from C3): C G/B C G | F C G C | C C7 F F | G G G C
CHORDS = [
    (0, (4, 7, 12)), (-1, (2, 7, 11)), (0, (4, 7, 12)), (-5, (2, 5, 11)),
    (5, (9, 12, 17)), (0, (4, 7, 12)), (-5, (2, 5, 11)), (0, (4, 7, 12)),
    (0, (4, 7, 12)), (0, (4, 10, 12)), (5, (9, 12, 17)), (5, (9, 12, 17)),
    (-5, (2, 7, 11)), (-5, (2, 5, 11)), (-5, (2, 5, 11)), (0, (4, 7, 12)),
]


def pipe(f, secs, rng, stopped=False, chiff=0.5, attack=0.025, release=0.1, trem=0.0):
    """An organ pipe speaking for secs: a flute's few harmonics (a stopped pipe: the odd ones), a breathy chiff at the
    start, a short release; trem: the tremulant's depth (a 5.6 Hz flutter of the wind)."""
    n = int((secs + release + 0.02) * RATE)
    t = np.arange(n) / RATE
    parts = ((1, 1.0), (3, 0.28), (5, 0.1)) if stopped else ((1, 1.0), (2, 0.42), (3, 0.2), (4, 0.08))
    x = sum(g * np.sin(2 * np.pi * f * k * t + rng.random() * 6.28) for k, g in parts)
    x += band(rng.standard_normal(n), f * 2, f * 6) * np.exp(-t / 0.03) * chiff      # the chiff
    x += band(rng.standard_normal(n), 1500, 6000) * 0.03                             # the wind
    if trem:
        x *= 1.0 + trem * np.sin(2 * np.pi * 5.6 * t + rng.random() * 6.28)
    e = np.minimum(1.0, t / attack) * np.minimum(1.0, np.maximum(0.0, (secs + release - t) / release))
    return x * e


def organ(rng):
    total = int(round(len(TUNE) * 3 * BEAT * RATE))
    x = np.zeros(total)

    def put(seg, at, gain):
        a = int(round(at * RATE)) % total
        idx = (a + np.arange(len(seg))) % total      # a tail past the end wraps to the start: the loop has no seam
        np.add.at(x, idx, seg * gain)

    for bar, notes in enumerate(TUNE):
        at = bar * 3 * BEAT
        for semi, beats in notes:
            f = 523.25 * 2 ** (semi / 12.0)
            put(pipe(f, beats * BEAT * 0.92, rng), at, 0.5)
            put(pipe(f * 2, beats * BEAT * 0.92, rng), at, 0.12)       # the piccolo rank an octave up
            at += beats * BEAT
        bass, chord = CHORDS[bar]
        at = bar * 3 * BEAT
        put(pipe(130.81 * 2 ** (bass / 12.0), BEAT * 0.8, rng, stopped=True), at, 0.6)
        for b in (1, 2):
            for semi in chord:
                put(pipe(130.81 * 2 ** (semi / 12.0), BEAT * 0.42, rng, stopped=True), at + b * BEAT, 0.2)
    # the crank's uneven wind: one slow swell a turn (two beats), the same at both ends of the loop
    t = np.arange(total) / RATE
    x *= 1.0 + 0.08 * np.sin(2 * np.pi * t / (2 * BEAT))
    # a wooden box's voice
    x = band(x, 110, 7000)
    return norm(x, -7.0)


# The evening's tune: a slow waltz, ours, written for the game (semitones from C5, beats per note; 32 bars of 3/4).
# A: A minor, the line climbs and sighs; B: the same turned to C major; A': higher; coda: home to A.
EVE_BPM = 92.0
EVE_TUNE = [
    [(-3, 1), (0, 1), (4, 1)], [(9, 2), (7, 1)], [(5, 1), (4, 1), (2, 1)], [(5, 3)],
    [(2, 1), (4, 1), (5, 1)], [(8, 2), (11, 1)], [(9, 1), (4, 1), (0, 1)], [(4, 3)],
    [(4, 1), (7, 1), (12, 1)], [(11, 2), (12, 1)], [(9, 1), (12, 1), (16, 1)], [(14, 3)],
    [(11, 1), (14, 1), (17, 1)], [(16, 2), (14, 1)], [(12, 1), (11, 1), (9, 1)], [(8, 3)],
    [(-3, 1), (0, 1), (4, 1)], [(9, 2), (11, 1)], [(12, 1), (9, 1), (5, 1)], [(2, 3)],
    [(2, 1), (7, 1), (11, 1)], [(12, 2), (7, 1)], [(9, 1), (5, 1), (2, 1)], [(4, 2), (8, 1)],
    [(9, 2), (12, 1)], [(14, 2), (12, 1)], [(9, 1), (5, 1), (9, 1)], [(4, 3)],
    [(2, 1), (5, 1), (9, 1)], [(11, 2), (8, 1)], [(14, 1), (11, 1), (8, 1)], [(9, 3)],
]
# bass and chord per bar (semitones from C3): Am Am Dm Dm | E7 E7 Am Am | C C F F | G G C E7 | Am Am Dm Dm |
# G C F E7 | Am Dm Dm Am | Dm E7 E7 Am
_AM, _DM, _E7, _C, _F, _G = (-3, (4, 9, 12)), (2, (5, 9, 14)), (-8, (2, 8, 11)), (0, (4, 7, 12)), (5, (9, 12, 17)), (-5, (2, 7, 11))
EVE_CHORDS = [_AM, _AM, _DM, _DM, _E7, _E7, _AM, _AM, _C, _C, _F, _F, _G, _G, _C, _E7,
              _AM, _AM, _DM, _DM, _G, _C, _F, _E7, _AM, _DM, _DM, _AM, _DM, _E7, _E7, _AM]


def organ_eve(rng):
    beat = 60.0 / EVE_BPM
    total = int(round(len(EVE_TUNE) * 3 * beat * RATE))
    x = np.zeros(total)

    def put(seg, at, gain):
        a = int(round(at * RATE)) % total
        idx = (a + np.arange(len(seg))) % total      # a tail past the end wraps to the start: the loop has no seam
        np.add.at(x, idx, seg * gain)

    def celesta(f, rng_):
        n = int(1.6 * RATE)
        t = np.arange(n) / RATE
        y = sum(g * np.sin(2 * np.pi * f * k * t + rng_.random() * 6.28) * np.exp(-t / d) for k, g, d in ((1, 1.0, 0.55), (4, 0.18, 0.12), (6.8, 0.05, 0.05)))
        return y * np.minimum(1.0, t / 0.003)

    for bar, notes in enumerate(EVE_TUNE):
        at = bar * 3 * beat
        for semi, beats in notes:
            f = 523.25 * 2 ** (semi / 12.0)
            # the tune on soft stopped pipes with a tremulant, legato (the release overlaps the next note)
            put(pipe(f, beats * beat * 0.97, rng, stopped=True, chiff=0.15, attack=0.06, release=0.22, trem=0.07), at, 0.5)
            put(pipe(f / 2, beats * beat * 0.97, rng, chiff=0.1, attack=0.06, release=0.22, trem=0.07), at, 0.16)   # an octave under
            if bar % 8 >= 4:
                put(celesta(f * 2, rng), at, 0.1)      # the celesta joins in the second half of each phrase
            at += beats * beat
        bass, chord = EVE_CHORDS[bar]
        at = bar * 3 * beat
        put(pipe(130.81 * 2 ** (bass / 12.0), beat * 1.6, rng, stopped=True, chiff=0.2, attack=0.04, release=0.3), at, 0.55)
        # the chord held over beats two and three, soft, swelling a little
        for semi in chord:
            put(pipe(130.81 * 2 ** (semi / 12.0), beat * 1.9, rng, stopped=True, chiff=0.05, attack=0.12, release=0.3, trem=0.05), at + beat, 0.13)
    # the crank's wind: one slow swell a bar (a whole number of them in the loop)
    t = np.arange(total) / RATE
    x *= 1.0 + 0.06 * np.sin(2 * np.pi * t / (3 * beat))
    # a wooden box's voice, darker than by day
    x = band(x, 90, 5200)
    return norm(x, -8.0)


def bell(rng, f):
    secs = 2.6
    n = int(secs * RATE)
    t = np.arange(n) / RATE
    # a small brass bell: the hum, the strike tone and its inharmonic partials, the clapper's knock
    x = sum(g * np.sin(2 * np.pi * f * r * t + rng.random() * 6.28) * np.exp(-t / d)
            for r, g, d in ((0.5, 0.25, 1.4), (1.0, 1.0, 0.9), (1.19, 0.35, 0.6), (1.5, 0.3, 0.45), (2.0, 0.5, 0.35), (2.74, 0.3, 0.2), (4.07, 0.2, 0.09)))
    x += band(rng.standard_normal(n), 2000, 9000) * np.exp(-t / 0.004) * 0.8
    return fade(norm(x, -5.0), 0.001, 0.3)


def write(name, x, seed, loop=False):
    out = os.path.join(SFX, "funfair")
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, name + ".wav")
    write_pcm16(path, x, RATE)
    with open(path, "rb") as f:
        sha = hashlib.sha256(f.read()).hexdigest()
    side = {"id": name.rsplit("_", 1)[0], "kind": "sfx", "file": "audio/sfx/funfair/%s.wav" % name, "generator": "tools/funfair_sounds.py",
            "seed": seed, "seconds": round(len(x) / RATE, 3), "sha256": sha, "loop": loop,
            "license": "Procedural (tools/funfair_sounds.py); released by the project under CC BY 4.0."}
    with open(path[:-4] + ".json", "w", encoding="utf-8") as f:
        json.dump(side, f, indent=1)
        f.write("\n")
    print("%s  %.2f s" % (os.path.relpath(path, ROOT) if path.startswith(ROOT + os.sep) else path, len(x) / RATE))


def main():
    global SFX
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", default=SFX, help="the audio/sfx folder to write into (default: the repo's); /tmp to listen first")
    a = ap.parse_args()
    SFX = os.path.abspath(a.out)
    write("wfair_organ_01", organ(np.random.default_rng(7101)), 7101, loop=True)
    write("wfair_organ_eve_01", organ_eve(np.random.default_rng(7111)), 7111, loop=True)
    write("wfair_bell_01", bell(np.random.default_rng(7201), 1318.5), 7201)
    write("wfair_bell_02", bell(np.random.default_rng(7202), 1244.5), 7202)


if __name__ == "__main__":
    main()
