"""Makes the weekend fair's sounds procedurally (numpy only, seeded: the same files every run), docs/weekend_fair.md:

  audio/sfx/funfair/wfair_organ_01.wav    the barrel organ's waltz (our own tune, 16 bars in 3/4): flute pipes with a
                                          chiff, an oom-pah-pah of stopped pipes, the crank's uneven wind; a seamless loop
  audio/sfx/funfair/wfair_organ_eve_01.wav the evening's tune once the bulbs are lit (our own, 32 bars of a slow waltz in A
                                          minor turning to C major and back): soft stopped pipes with a tremulant, a
                                          celesta rank, held chords; a seamless loop of ~63 s
  audio/sfx/funfair/wfair_bell_01..02.wav the keeper's brass bell (one stroke; the swing boats' bell rings the same)
  audio/sfx/funfair/wfair_crowd_01..02.wav the lane's murmur (formant babble of two dozen voices, no words; laughs, feet):
                                          seamless loops of 24 and 27 s
  audio/sfx/funfair/wfair_motor_01.wav    the chain swing's drive (motor hum, gear whine): a seamless 4 s loop, pitched by speed
  audio/sfx/funfair/wfair_chains_01.wav   its chains and hooks jingling: a seamless 6 s loop, faded by speed
  audio/sfx/funfair/wfair_creak_01..03.wav a swing boat's beam creaking at the end of a swing (one-shots)
  audio/sfx/funfair/wfair_sizzle_01.wav   the caramel pan (bubbles, crackle, hiss): a seamless 5 s loop
  audio/sfx/funfair/wfair_floss_01.wav    the candy floss drum's whirr: a seamless 4 s loop
  audio/sfx/funfair/wfair_rings_01..03.wav the hoopla: a wooden ring on the bottles' necks (one-shots)
  audio/sfx/funfair/wfair_cans_01..03.wav the tin can alley: a rag ball into the pyramid, the cans clattering down

    python3 tools/funfair_sounds.py                 # into audio/sfx/funfair (same bytes every run)
    python3 tools/funfair_sounds.py --out /tmp/snd  # into /tmp/snd/funfair/ to listen first
then on the Mac unreal/scripts/import_audio.py with IMPORT_ONLY=funfair (/Game/Audio/Funfair/S_<id>_<nn>; pools in
LyudSoundscape.cpp). Each wav gets a .json sidecar (generator, seed, sha256, loop). Released under CC BY 4.0 with the
project's assets. The wavs are committed through LFS (.gitattributes); a run anywhere gives the same bytes.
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


# --- the lane's life (docs/weekend_fair.md "Sounds"): every loop is built on a circle (events wrap round the end, noise is
# filtered by FFT, every steady tone and swell has a whole number of cycles in the loop), so it has no seam

def _ring(total):
    """A loop's buffer and a put(seg, at_seconds, gain) that wraps a tail past the end round to the start."""
    x = np.zeros(total)

    def put(seg, at, gain=1.0):
        a = int(round(at * RATE)) % total
        idx = (a + np.arange(len(seg))) % total
        np.add.at(x, idx, seg * gain)
    return x, put


def _snap(f, secs):
    """f rounded to a whole number of cycles in secs (a steady tone that meets itself at the loop's seam)."""
    return max(1.0, round(f * secs)) / secs


# vowels' formants (Hz): a o u e i y; the babble is built of them, never of words
VOWELS = ((700, 1150, 2500), (520, 880, 2400), (360, 780, 2300), (500, 1750, 2500), (310, 2150, 2900), (420, 1450, 2400))


def syllable(rng, f0, secs, vowel, scale, dark, breath=0.08):
    """One sung-spoken syllable, additive: the glottal source's harmonics shaped by three formants (a vowel, sized by the
    speaker), a pitch that slides, a soft consonant's puff at the start; dark: the top's roll-off (distance)."""
    n = int(secs * RATE)
    t = np.arange(n) / RATE
    glide = f0 * (1.0 + rng.uniform(-0.12, 0.1) * t / secs)
    phase = 2 * np.pi * np.cumsum(glide) / RATE
    F = [v * scale * rng.uniform(0.92, 1.08) for v in vowel]
    bw = (90.0, 120.0, 180.0)
    y = np.zeros(n)
    for k in range(1, int(4200 / f0) + 1):
        f = k * f0
        a = sum(1.0 / (1.0 + ((f - Fi) / b) ** 2) for Fi, b in zip(F, bw)) * (f0 / f) ** 0.5 * np.exp(-f / dark)
        if a > 1e-3:
            y += a * np.sin(k * phase)
    e = np.sin(np.pi * np.minimum(1.0, t / secs)) ** 1.5
    y *= e
    m = int(rng.uniform(0.02, 0.05) * RATE)
    if m < n and rng.random() < 0.6:
        y[:m] += band(rng.standard_normal(m), 1800, min(7000, dark * 2.5)) * np.linspace(1, 0, m) * 0.25
    y += band(rng.standard_normal(n), 400, min(5000, dark * 1.5)) * e * breath
    return y


def crowd(rng, secs):
    """A murmuring crowd on the lane: two dozen voices near and far talking in turns (formant babble, no words), now and
    then a laugh or a child, shuffling feet and the open air's hum under it. A seamless loop."""
    total = int(secs * RATE)
    x, put = _ring(total)
    for v in range(26):
        kind = rng.choice(3, p=(0.45, 0.4, 0.15))           # a man, a woman, a child
        f0 = (rng.uniform(95, 140), rng.uniform(175, 245), rng.uniform(250, 320))[kind]
        scale = (1.0, 1.14, 1.3)[kind]
        dist = rng.uniform(3.0, 26.0)
        gain = 1.0 / dist
        dark = 1400 + 3600 / (1.0 + dist / 6.0)
        at = rng.uniform(0, secs)
        end = at + secs
        while at < end:
            talk = rng.uniform(1.2, 4.5)
            stop = at + talk
            pitch = f0 * rng.uniform(1.0, 1.12)
            while at < stop:
                d = rng.uniform(0.09, 0.24)
                put(syllable(rng, pitch, d, VOWELS[rng.integers(len(VOWELS))], scale, dark), at, gain * rng.uniform(0.6, 1.0))
                pitch *= rng.uniform(0.975, 1.01)              # the phrase falls
                at += d * rng.uniform(0.85, 1.05)
            at += rng.uniform(0.8, 5.0)
    # a few laughs: a falling ha-ha-ha
    for _ in range(int(secs / 8) + 1):
        at, f0, dist = rng.uniform(0, secs), rng.uniform(190, 300), rng.uniform(5, 18)
        for k in range(int(rng.integers(3, 7))):
            put(syllable(rng, f0 * (1.0 - 0.04 * k), 0.11, VOWELS[0], 1.15, 3000, breath=0.35), at + k * 0.17, 0.9 / dist)
    # feet on the paving: soft scuffs
    for _ in range(int(secs * 6)):
        m = int(rng.uniform(0.04, 0.12) * RATE)
        put(band(rng.standard_normal(m), 150, 1800) * np.hanning(m), rng.uniform(0, secs), rng.uniform(0.004, 0.012))
    # the open air under it (circular noise)
    x += band(rng.standard_normal(total), 120, 900) * 0.006
    return norm(band(x, 90, 6500), -6.0)


def motor(rng, secs):
    """The chain swing's drive under the crown: an electric motor's hum, its reduction gears' whine, the brushes' hiss and
    a low rumble through the mast. A seamless loop; the game pitches it with the ride's speed."""
    total = int(secs * RATE)
    t = np.arange(total) / RATE
    rot = _snap(24.0, secs)
    x = sum((0.9 / k ** 0.8) * np.sin(2 * np.pi * rot * k * t + rng.random() * 6.28) for k in range(1, 14))
    x += 0.6 * np.sin(2 * np.pi * _snap(50.0, secs) * t) + 0.25 * np.sin(2 * np.pi * _snap(100.0, secs) * t)
    mesh = rot * 17
    x += 0.22 * np.sin(2 * np.pi * mesh * t + rng.random() * 6.28) + 0.08 * np.sin(2 * np.pi * mesh * 2 * t + rng.random() * 6.28)
    brush = band(rng.standard_normal(total), 1200, 4500) * (1.0 + 0.5 * np.sin(2 * np.pi * rot * t))
    x += brush * 0.05
    x += band(rng.standard_normal(total), 30, 180) * 0.35
    x *= 1.0 + 0.06 * np.sin(2 * np.pi * _snap(0.5, secs) * t)
    return norm(band(x, 25, 8000), -6.0)


def clink(rng, lo, hi, decay, parts=4):
    """A small metal strike: a few inharmonic partials and a tick."""
    n = int(decay * 6 * RATE)
    t = np.arange(n) / RATE
    y = sum(rng.uniform(0.4, 1.0) * np.sin(2 * np.pi * rng.uniform(lo, hi) * t + rng.random() * 6.28) * np.exp(-t / (decay * rng.uniform(0.5, 1.2)))
            for _ in range(parts))
    y[:48] += rng.standard_normal(48) * np.linspace(1, 0, 48) * 0.5
    return y


def chains(rng, secs):
    """The chain swing's chains and seat hooks jingling as the crown turns: light clinks in waves (the chairs pass round),
    a rattle under them. A seamless loop; the game fades it with the ride's speed."""
    total = int(secs * RATE)
    x, put = _ring(total)
    t = np.arange(total) / RATE
    wave = _snap(0.75, secs)
    for _ in range(int(secs * 22)):
        at = rng.uniform(0, secs)
        dens = 0.55 + 0.45 * np.sin(2 * np.pi * wave * at)
        if rng.random() < dens:
            put(clink(rng, 1900, 7200, rng.uniform(0.012, 0.05)), at, rng.uniform(0.15, 1.0))
    x += band(rng.standard_normal(total), 2500, 9000) * 0.03 * (1.0 + 0.6 * np.sin(2 * np.pi * wave * t))
    return norm(band(x, 900, 12000), -8.0)


def creak(rng):
    """A swing boat's wooden beam and iron hanger at the end of a swing: stick and slip, a glide of the ticks through the
    wood's resonances, swelling and dying."""
    secs = rng.uniform(0.9, 1.3)
    n = int(secs * RATE)
    t = np.arange(n) / RATE
    rate = rng.uniform(28, 45) + rng.uniform(25, 55) * np.sin(np.pi * t / secs) ** 2
    ph = np.cumsum(rate * (1.0 + 0.15 * rng.standard_normal(n))) / RATE
    ticks = np.zeros(n)
    ticks[np.nonzero(np.diff(np.floor(ph)) > 0)[0]] = 1.0
    ticks *= rng.uniform(0.5, 1.0, n)
    m = int(0.06 * RATE)
    tm = np.arange(m) / RATE
    ir = sum(g * np.sin(2 * np.pi * f * rng.uniform(0.9, 1.1) * tm) * np.exp(-tm / d)
             for f, g, d in ((310, 1.0, 0.018), (640, 0.8, 0.012), (1180, 0.5, 0.008), (2300, 0.25, 0.004)))
    y = np.fft.irfft(np.fft.rfft(ticks, n + m) * np.fft.rfft(ir, n + m), n + m)[:n]
    y *= np.minimum(1.0, t / 0.12) * np.minimum(1.0, (secs - t) / 0.35)
    y += band(rng.standard_normal(n), 200, 1200) * 0.02 * np.sin(np.pi * t / secs)
    return fade(norm(band(y, 120, 6000), -4.0), 0.003, 0.08)


def sizzle(rng, secs):
    """Caramel cooking in a pan: thick bubbles plopping (a rising little tone each), fine crackle, the hiss of the heat.
    A seamless loop."""
    total = int(secs * RATE)
    x, put = _ring(total)
    t = np.arange(total) / RATE
    for _ in range(int(secs * 22)):
        d = rng.uniform(0.008, 0.03)
        m = int(d * 5 * RATE)
        tm = np.arange(m) / RATE
        f = rng.uniform(260, 950)
        put(np.sin(2 * np.pi * f * (tm + 0.8 * tm * tm / (2 * d * 5))) * np.exp(-tm / d) * np.minimum(1.0, tm / 0.001), rng.uniform(0, secs),
            rng.uniform(0.1, 0.6))
    for _ in range(int(secs * 140)):
        m = int(rng.uniform(0.0004, 0.002) * RATE) + 2
        put(rng.standard_normal(m) * np.hanning(m), rng.uniform(0, secs), rng.lognormal(-2.6, 0.7))
    x = band(x, 180, 11000)
    x += band(rng.standard_normal(total), 3000, 10000) * 0.05 * (1.0 + 0.3 * np.sin(2 * np.pi * _snap(0.4, secs) * t))
    return norm(x, -6.0)


def floss(rng, secs):
    """The candy floss machine: the spinning head's motor whirr, the air it throws round the bowl (a whoosh beating with
    the head), the drum's soft rattle. A seamless loop."""
    total = int(secs * RATE)
    t = np.arange(total) / RATE
    rot = _snap(57.0, secs)
    x = sum((0.7 / k) * np.sin(2 * np.pi * rot * k * t + rng.random() * 6.28) for k in range(1, 10))
    x += 0.15 * np.sin(2 * np.pi * _snap(rot * 11.3, secs) * t)
    air = band(rng.standard_normal(total), 350, 2600) * (1.0 + 0.35 * np.sin(2 * np.pi * rot * t)) * (1.0 + 0.25 * np.sin(2 * np.pi * _snap(1.5, secs) * t))
    x += air * 0.9
    x += band(rng.standard_normal(total), 3000, 7000) * 0.08
    x *= 1.0 + 0.05 * np.sin(2 * np.pi * _snap(0.5, secs) * t)
    return norm(band(x, 45, 9000), -6.0)


def glass(rng, decay=0.18):
    """A bottle's neck struck: glassy partials, a short bright tick."""
    n = int(decay * 5 * RATE)
    t = np.arange(n) / RATE
    f = rng.uniform(1700, 2600)
    y = sum(g * np.sin(2 * np.pi * f * r * rng.uniform(0.98, 1.02) * t + rng.random() * 6.28) * np.exp(-t / (decay * dd))
            for r, g, dd in ((1.0, 1.0, 1.0), (2.32, 0.6, 0.6), (4.1, 0.35, 0.35), (6.3, 0.15, 0.2)))
    y[:40] += rng.standard_normal(40) * np.linspace(1, 0, 40) * 0.6
    return y


def knock(rng, f=700.0, decay=0.012):
    """Painted wood knocking on wood."""
    n = int(decay * 8 * RATE)
    t = np.arange(n) / RATE
    y = sum(g * np.sin(2 * np.pi * f * r * rng.uniform(0.93, 1.07) * t) * np.exp(-t / (decay * dd)) for r, g, dd in ((1.0, 1.0, 1.0), (1.9, 0.6, 0.6), (3.3, 0.3, 0.35)))
    return y + band(rng.standard_normal(n), 800, 5000) * np.exp(-t / 0.003) * 0.4


def hoopla(rng, take):
    """A wooden hoopla ring on the bottles: 1 lands on a neck and spins down it to settle (clinks quickening), 2 bounces
    off a neck onto the counter, 3 clinks two necks and drops flat."""
    secs = 1.5
    x, put = _ring(int(secs * RATE) * 2)
    if take == 1:
        put(glass(rng), 0.02, 1.0)
        put(knock(rng), 0.025, 0.5)
        at, gap = 0.2, 0.13
        for k in range(7):
            put(glass(rng, 0.06), at, 0.45 * 0.8 ** k)
            put(knock(rng, 900, 0.006), at + 0.003, 0.2 * 0.8 ** k)
            at += gap
            gap *= 0.72
    elif take == 2:
        put(glass(rng), 0.02, 1.0)
        put(knock(rng), 0.024, 0.6)
        at, gap = 0.3, 0.22
        for k in range(5):
            put(knock(rng, 480, 0.02), at, 0.9 * 0.6 ** k)
            at += gap
            gap *= 0.6
    else:
        put(glass(rng), 0.02, 0.9)
        put(glass(rng), 0.11, 0.7)
        put(knock(rng), 0.115, 0.4)
        put(knock(rng, 520, 0.018), 0.32, 0.8)
        put(knock(rng, 540, 0.012), 0.42, 0.3)
    x = x[:int(secs * RATE)]
    return fade(norm(band(x, 200, 14000), -4.0), 0.001, 0.15)


def tin(rng, decay):
    """A dented tin can struck: a cluster of inharmonic partials, a buzz of the loose seam."""
    n = int(decay * 5 * RATE)
    t = np.arange(n) / RATE
    y = clink(rng, 450, 3800, decay, parts=7)[:n]
    y += band(rng.standard_normal(n), 1500, 7000) * np.exp(-t / (decay * 0.4)) * 0.4
    return y


def cans(rng, take):
    """The tin can alley: a sand-stuffed rag ball thumps into the pyramid, the cans clatter down onto the shelf and the
    boards, a last one rolls; the takes differ in how many fall."""
    secs = 2.0
    x, put = _ring(int(secs * RATE) * 2)
    n = int(0.25 * RATE)
    tm = np.arange(n) / RATE
    put(np.sin(2 * np.pi * (70 + 90 * np.exp(-tm / 0.02)) * tm) * np.exp(-tm / 0.05) + band(rng.standard_normal(n), 100, 1500) * np.exp(-tm / 0.02) * 0.5,
        0.01, 0.9)
    falls = (6, 4, 3)[take - 1]
    for k in range(falls):
        at = 0.02 + rng.uniform(0.0, 0.08) + k * rng.uniform(0.03, 0.09)
        put(tin(rng, rng.uniform(0.06, 0.14)), at, rng.uniform(0.6, 1.0))
        land = at + rng.uniform(0.25, 0.55)
        gap = rng.uniform(0.09, 0.16)
        for b in range(int(rng.integers(2, 5))):
            put(tin(rng, 0.04), land, 0.5 * 0.55 ** b)
            put(knock(rng, 380, 0.015), land, 0.4 * 0.55 ** b)
            land += gap
            gap *= 0.65
    # the last one rolling on the boards
    m = int(0.6 * RATE)
    tr = np.arange(m) / RATE
    put(band(rng.standard_normal(m), 600, 3000) * (0.5 + 0.5 * np.sin(2 * np.pi * 9 * tr) ** 2) * np.sin(np.pi * tr / 0.6) * 0.12, 1.05, 1.0)
    x = x[:int(secs * RATE)]
    return fade(norm(band(x, 50, 14000), -4.0), 0.001, 0.2)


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
    # the lane's life: the crowd (two takes for the three emitters), the chain swing's drive and chains, the boats' creaks,
    # the caramel pan and the floss drum, the hoopla's rings and the tin cans
    write("wfair_crowd_01", crowd(np.random.default_rng(7301), 24.0), 7301, loop=True)
    write("wfair_crowd_02", crowd(np.random.default_rng(7302), 27.0), 7302, loop=True)
    write("wfair_motor_01", motor(np.random.default_rng(7311), 4.0), 7311, loop=True)
    write("wfair_chains_01", chains(np.random.default_rng(7321), 6.0), 7321, loop=True)
    for k in (1, 2, 3):
        write("wfair_creak_%02d" % k, creak(np.random.default_rng(7330 + k)), 7330 + k)
    write("wfair_sizzle_01", sizzle(np.random.default_rng(7341), 5.0), 7341, loop=True)
    write("wfair_floss_01", floss(np.random.default_rng(7351), 4.0), 7351, loop=True)
    for k in (1, 2, 3):
        write("wfair_rings_%02d" % k, hoopla(np.random.default_rng(7360 + k), k), 7360 + k)
        write("wfair_cans_%02d" % k, cans(np.random.default_rng(7370 + k), k), 7370 + k)


if __name__ == "__main__":
    main()
