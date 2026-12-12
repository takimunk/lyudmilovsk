"""Makes the town's missing and stand-in sounds procedurally (numpy only, pinned seeds: the same bytes every run), the
sibling of tools/festival_sounds.py (docs/sound_backlog.md). Every recipe is the physics of the thing in a few lines:

  struck things (a stamp, a chess piece, iron plates, a dart, billiard balls, a tin target, a scale's pan) = a contact
      burst exciting the object's modes (decaying partials at plate / bar / tube ratios), its support's thud, a room;
  rubbing things (a plane, a brush, a rake in leaves, a drawer, paper, sheets) = band noise roughened by a grain of
      catches (stick-slip), swelling with the stroke;
  machines (a washing machine, a hood dryer, a TV, a slide projector, a split-flap board, a camera) = their motor's
      mains harmonics, a fan's blade tone and its noise, the mechanism's clicks on its own clock;
  music (an upright piano's chord, a choir humming, a store's tannoy chime, a radio through a wall) = additive synthesis:
      stiff-string partials f_k = k f0 sqrt(1 + B k^2) with a hammer's comb, glottal harmonics through a hummed "m",
      vibraphone-bar partials through a horn speaker, a little dance band low-passed by a brick wall;
  animals (bees round the hives, frogs in the reeds, birds at a feeder) = wingbeat buzzes with Doppler as they pass,
      pulsed croaks in bouts, chirps with fast falling FM.

Loops are built on a circular buffer: events wrap round, every tone holds a whole number of cycles in the loop, every
filter is an FFT (circular), so the last sample runs into the first (--check measures the seam). One-shots start and end
at zero. Levels match the procedural groups already in the game (festival, city, sailing, north): one-shots peak at -4 to
-12 dBFS by how loud the thing is, loops sit at -24 to -36 dBFS RMS like rest_room / vending_hum / the stopwatch.

    python3 tools/town_sounds.py                  # all of it into audio/sfx/<group>/ (same bytes every run), then checks
    python3 tools/town_sounds.py --out /tmp/snd   # into /tmp/snd/<group>/ to listen first
    python3 tools/town_sounds.py --only clock_tick piano_chord
    python3 tools/town_sounds.py --check          # only check the written files (levels, DC, clipping, edges, seams)
    python3 tools/town_sounds.py --list           # the ids, takes, seconds, targets

then unreal/scripts/import_audio.py with IMPORT_ONLY=audio/sfx/city/ (and audio/sfx/animals/ for the bees and the frogs):
/Game/Audio/<Group>/S_<id>_<nn>. Each wav has a .json sidecar (generator, seed, sha256, loop, measured levels). Released
under CC BY 4.0 with the project's assets.
"""
import argparse
import hashlib
import json
import math
import os
import sys
import wave

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from food_sounds import write_pcm16  # noqa: E402  (the repo's shared WAV writer)
from festival_sounds import band  # noqa: E402  (FFT band filter with soft edges: circular, so loops stay seamless)

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
SFX = os.path.join(ROOT, "audio", "sfx")
GEN = "tools/town_sounds.py"
RATE = 48000
TAU = 2 * math.pi

# the level windows, measured on the procedural groups the game already has (python3 tools/town_sounds.py --levels prints
# the same numbers for any folder): one-shots peak -2 .. -12 dBFS (festival -2..-5.5, city -4..-10, sailing knocks -6,
# food_wrap -10, rest_clink -3.5); loops RMS -24 .. -41 dBFS (rest_room/vending_hum -24, north_campfire -24.6,
# crowd -26, radio_static -35, the stopwatch -40.5, sail_flag_light -38)
ONESHOT_PEAK = (-12.5, -2.0)
LOOP_RMS = (-41.0, -22.0)
# loops of sparse events (a clock's ticks: a click a second and silence between) are set and checked by their peak, like
# the one-shots, not by RMS (sail_stopwatch, five ticks a second, peaks at -12 with RMS -40.5)
SPARSE_LOOPS = {"clock_tick"}


def N(sec):
    return int(round(sec * RATE))


def T(n):
    return np.arange(n) / RATE


# ------------------------------------------------------------------------------------------------------------ primitives

def dec(n, tau, attack=0.0005):
    t = T(n)
    return np.minimum(1.0, t / max(attack, 1e-5)) * np.exp(-t / tau)


def add(x, seg, a, wrap=False):
    """Adds seg into x at sample a (wrapping round the end for a loop, else cut). The segment's last 4 ms are faded out
    first, so a ringing partial cut at the segment's length never clicks."""
    seg = np.array(seg, dtype=np.float64)
    m = min(N(0.004), len(seg) // 4)
    if m > 1:
        seg[-m:] *= np.cos(np.linspace(0, np.pi / 2, m)) ** 2
    if a < 0 and not wrap:
        seg, a = seg[-a:], 0
    if wrap:
        idx = (a + np.arange(len(seg))) % len(x)
        np.add.at(x, idx, seg)
    else:
        m = min(len(seg), len(x) - a)
        if m > 0:
            x[a:a + m] += seg[:m]


def strike(rng, partials, secs=0.6, burst=0.0008, noise=0.25, lo=200, hi=12000, jitter=0.015):
    """An object struck: a contact burst (burst s, band lo..hi) and its modes [(Hz, decay s, gain)], each a little off."""
    n = N(secs)
    t = T(n)
    out = band(rng.standard_normal(n) * np.exp(-t / burst), lo, hi) * noise * 8
    for f, d, g in partials:
        f *= 1 + rng.normal(0, jitter)
        out += g * np.sin(TAU * f * t + rng.random() * TAU) * np.exp(-t / d) * np.minimum(1, t / 0.0003)
    # a long ring cut at secs would stop dead: the last 15% fades out
    m = max(2, int(n * 0.15))
    out[-m:] *= np.cos(np.linspace(0, np.pi / 2, m)) ** 2
    return out


def thud(rng, f0, secs=0.4, decay=0.06, drop=0.5, noise=0.3, hi=900):
    """A soft heavy contact: a low sine whose pitch falls as it settles, and a dull noise body."""
    n = N(secs)
    t = T(n)
    f = f0 * (1 + drop * np.exp(-t / 0.012))
    body = np.sin(TAU * np.cumsum(f) / RATE) * dec(n, decay, 0.001)
    body += band(rng.standard_normal(n), 40, hi) * dec(n, decay * 0.5, 0.0005) * noise
    return body


def rub(rng, secs, lo, hi, grain_hz, grain_depth=25.0, shape_pow=0.6, swell=None):
    """A dry stroke: band noise roughened by a grain of tiny catches (stick-slip), swelling in and out."""
    n = N(secs)
    t = T(n)
    grains = np.clip(band(rng.standard_normal(n), grain_hz * 0.5, grain_hz * 1.5) * grain_depth, 0, None) + 0.35
    shape = np.abs(np.sin(np.pi * t / t[-1])) ** shape_pow if swell is None else swell
    return band(rng.standard_normal(n), lo, hi) * grains * shape


def room(x, rng, rt60, mix, lo=150, hi=7000, early=((0.011, 0.5), (0.019, 0.35), (0.031, 0.25)), circular=False):
    """A room's reverb: early reflections and an exponentially dying band-limited noise tail (rt60 s), mixed in. For a
    loop the convolution is circular (the tail of the end rings over the start)."""
    ln = N(min(rt60 * 1.2, 4.0))
    t = T(ln)
    ir = band(rng.standard_normal(ln), lo, hi) * np.exp(-t * 6.9 / rt60) * np.minimum(1, t / 0.004)
    ir /= np.sqrt(np.sum(ir ** 2)) + 1e-12
    for d, g in early:
        k = N(d)
        if k < ln:
            ir[k] += g
    ir /= np.sqrt(np.sum(ir ** 2)) + 1e-12
    n = len(x)
    if circular:
        if ln > n:
            ir = ir[:n]
        h = np.zeros(n)
        h[:len(ir)] = ir
        wet = np.fft.irfft(np.fft.rfft(x) * np.fft.rfft(h), n)
    else:
        m = 1 << int(math.ceil(math.log2(n + ln)))
        wet = np.fft.irfft(np.fft.rfft(x, m) * np.fft.rfft(ir, m), m)[:n]
    wet *= np.sqrt(np.mean(x ** 2)) / (np.sqrt(np.mean(wet ** 2)) + 1e-12)
    return x * (1 - mix) + wet * mix


def eq(x, points):
    """A smooth EQ curve by FFT (circular): points [(Hz, dB)], linear in log-frequency between them."""
    n = len(x)
    f = np.maximum(np.fft.rfftfreq(n, 1.0 / RATE), 1.0)
    fs = np.log([p[0] for p in points])
    gs = [p[1] for p in points]
    g = np.interp(np.log(f), fs, gs)
    return np.fft.irfft(np.fft.rfft(x) * 10 ** (g / 20.0), n)


def edges(x, a=0.003, b=0.05):
    """One-shot fades: a quick rise and a longer tail fade so the file starts and ends at zero."""
    na, nb = max(1, N(a)), max(1, N(b))
    x = x.copy()
    x[:na] *= np.linspace(0, 1, na) ** 2
    x[-nb:] *= np.linspace(1, 0, nb) ** 2
    return x


def finish(x, db, a=0.003, b=0.05):
    """A one-shot's end: faded at both ends, then set to its peak (dBFS), the DC taken off, the very ends zeroed again."""
    return edges(peak_to(edges(x, a, b), db), 0.001, 0.002)


def peak_to(x, db):
    x = x - np.mean(x)
    return x / (np.max(np.abs(x)) + 1e-12) * 10 ** (db / 20.0)


def rms_to(x, db, limit=-3.0):
    """A loop set by loudness (RMS), its few peaks softly limited under `limit` dBFS."""
    x = x - np.mean(x)
    x = x / (np.sqrt(np.mean(x ** 2)) + 1e-12) * 10 ** (db / 20.0)
    lim = 10 ** (limit / 20.0)
    return np.tanh(x / lim) * lim


def wander(n, rng, cycles=(1, 2, 3, 5), depth=1.0):
    """A slow random curve that is periodic over n samples (whole cycles): a loop's drifts without a seam."""
    t = np.arange(n) / n
    out = np.zeros(n)
    for c in cycles:
        out += rng.normal(0, 1) / c * np.sin(TAU * c * t + rng.random() * TAU)
    return out / (np.max(np.abs(out)) + 1e-12) * depth


def loop_phase(f):
    """The phase of a tone whose frequency curve f (Hz, periodic over the loop) runs a whole number of cycles in the loop:
    the increments scaled by a hair so the phase after the last sample is the first sample's again."""
    inc = TAU * np.asarray(f, dtype=np.float64) / RATE
    total = float(np.sum(inc))
    inc = inc * (TAU * max(1, round(total / TAU)) / total)
    return np.concatenate([[0.0], np.cumsum(inc)[:-1]])


def whole(f, n):
    """The nearest frequency with a whole number of cycles in n samples (a loop's tones)."""
    return max(1, round(f * n / RATE)) * RATE / n


# ------------------------------------------------------------------------------------------- sport and games, the gym

def bag_punch(rng, k):
    """A glove into a heavy leather bag: the leather's slap, the sand's dead thump, the chains jingling as it swings."""
    n = N(1.4)
    x = np.zeros(n)
    hits = [0.05] if k == 0 else [0.05, 0.05 + rng.uniform(0.28, 0.36)]
    if k == 2:
        hits.append(hits[-1] + rng.uniform(0.18, 0.24))
    for i, at in enumerate(hits):
        a = N(at)
        g = 1.0 if i == len(hits) - 1 else 0.75
        add(x, thud(rng, rng.uniform(62, 75), 0.5, 0.07, 0.8, 0.6, 600) * g, a)
        slap = band(rng.standard_normal(N(0.05)), 500, 4500) * dec(N(0.05), 0.006, 0.0003)
        add(x, slap * 0.9 * g, a)
        # the chains on the ceiling hook: small steel links knocking a beat after the hit, dying away
        for c in range(rng.integers(4, 8)):
            at2 = at + 0.06 + c * rng.uniform(0.03, 0.07)
            add(x, strike(rng, ((rng.uniform(2800, 3600), 0.02, 1.0), (rng.uniform(5200, 6400), 0.012, 0.6)), 0.12, noise=0.1, lo=2000)
                * 0.05 * g * math.exp(-c * 0.35), N(at2))
    x = room(x, rng, 0.7, 0.18, 150, 5000)
    return finish(x, -4.0, 0.002, 0.1)


def foosball(rng, k):
    """Table football: the rods slid and spun, the cork ball cracking off the plastic men, the boards, and into the goal."""
    n = N(2.5)
    x = np.zeros(n)
    man = ((1650, 0.012, 1.0), (3300, 0.007, 0.6), (5200, 0.004, 0.3))     # hard plastic figure
    wall = ((420, 0.03, 1.0), (980, 0.02, 0.6), (2100, 0.01, 0.3))        # the cabinet's wooden side
    t = 0.08
    while t < 1.6:
        what = rng.random()
        if what < 0.55:
            add(x, strike(rng, man, 0.15, noise=0.4, lo=800) * rng.uniform(0.6, 1.0), N(t))
            # the rod knocking in its bushing as it is jerked
            add(x, strike(rng, ((900, 0.01, 1.0), (2600, 0.006, 0.4)), 0.1, noise=0.2) * 0.25, N(t - 0.01))
        elif what < 0.8:
            add(x, strike(rng, wall, 0.2, noise=0.5, lo=200, hi=5000) * rng.uniform(0.5, 0.8), N(t))
        else:
            # a spin: the row of men whirling, a fast ratchet of rod and figures
            for s in range(rng.integers(5, 9)):
                add(x, strike(rng, man, 0.08, noise=0.3, lo=1000) * 0.2, N(t + s * 0.022))
        t += rng.uniform(0.09, 0.26)
    # the goal: the ball thunks into the box and rattles down the chute
    g = N(t + 0.1)
    add(x, thud(rng, 140, 0.3, 0.04, 0.4, 0.5, 1500) * 0.9, g)
    rattle = band(rng.standard_normal(N(0.6)), 300, 3000) * dec(N(0.6), 0.18, 0.01) * \
        (0.5 + 0.5 * np.sign(np.sin(TAU * np.cumsum(np.linspace(26, 9, N(0.6))) / RATE)))
    add(x, rattle * 0.4, g + N(0.05))
    x = room(x, rng, 0.6, 0.15)
    return finish(x, -5.0, 0.002, 0.08)


def weights(rng, k):
    """Iron plates on a barbell: plate against plate (a clank of thick iron discs), the bar set down in its rack."""
    n = N(2.0)
    x = np.zeros(n)
    plate = [(f, d, g) for f, d, g in ((372, 0.35, 1.0), (596, 0.22, 0.7), (1086, 0.14, 0.55), (1710, 0.08, 0.4), (2650, 0.05, 0.3))]
    bar = ((165, 0.5, 0.6), (455, 0.35, 0.8), (892, 0.22, 0.5), (1474, 0.12, 0.3))   # a 28 mm steel tube: 1 : 2.76 : 5.40 : 8.93
    t = 0.06
    for i in range(2 if k != 1 else 1):
        add(x, strike(rng, plate, 1.2, noise=0.5, lo=300) * rng.uniform(0.7, 1.0), N(t))
        add(x, strike(rng, plate, 1.0, noise=0.3, lo=300) * 0.4, N(t + rng.uniform(0.012, 0.02)))   # the plates chatter
        t += rng.uniform(0.25, 0.4)
    # into the rack: the bar's ring and the upright's thud, both sides a hair apart
    add(x, thud(rng, 85, 0.4, 0.05, 0.6, 0.6, 1200) * 0.8, N(t))
    add(x, strike(rng, bar, 1.4, noise=0.3, lo=400) * 0.8, N(t))
    add(x, strike(rng, bar, 1.2, noise=0.2, lo=400) * 0.5, N(t + rng.uniform(0.02, 0.05)))
    add(x, strike(rng, plate, 0.9, noise=0.2, lo=300) * 0.35, N(t + 0.03))
    x = room(x, rng, 1.1, 0.22, 150, 6000)
    return finish(x, -4.0, 0.002, 0.15)


def footsteps_run(rng, k):
    """A few running strides going past: trainers on a sprung gym floor (take 1, a squeak on the turn), or spikes on a
    cinder track (take 2, the grit crunching)."""
    n = N(3.0)
    x = np.zeros(n)
    cadence = rng.uniform(2.8, 3.1)             # steps a second (about 170-185 a minute)
    t = 0.12
    i = 0
    while t < 2.7:
        a = N(t)
        near = math.exp(-((t - 1.4) / 0.9) ** 2)   # passing the listener
        g = 0.3 + 0.7 * near
        heel = thud(rng, rng.uniform(70, 95), 0.25, 0.035, 0.6, 0.6, 700) * 0.8
        if k == 0:
            sole = band(rng.standard_normal(N(0.06)), 600, 5000) * dec(N(0.06), 0.01, 0.002) * 0.7
            floor = strike(rng, ((180, 0.06, 1.0), (410, 0.03, 0.5)), 0.3, noise=0.0) * 0.4     # the hollow sprung floor
            add(x, (heel + np.pad(floor, (0, max(0, len(heel) - len(floor))))[:len(heel)]) * g, a)
            add(x, sole * g, a + N(0.025))
            if i == 4:   # the rubber squeaks once on the turn
                sq = N(0.09)
                f = rng.uniform(1700, 2300) * (1 + 0.2 * np.sin(np.pi * T(sq) / 0.09))
                add(x, np.sin(TAU * np.cumsum(f) / RATE) * np.sin(np.pi * T(sq) / 0.09) ** 2 * 0.35 * g, a + N(0.03))
        else:
            grit = np.zeros(N(0.09))
            for _ in range(60):
                p = rng.integers(0, len(grit) - 80)
                grit[p:p + 80] += rng.standard_normal(80) * np.exp(-np.arange(80) / 12.0) * rng.random()
            add(x, heel * 0.7 * g, a)
            add(x, band(grit, 1200, 9000) * 0.5 * g, a)
        # every stride a little different
        t += 1.0 / cadence * rng.uniform(0.95, 1.05)
        i += 1
    # the breath of the runner, faint, in time with every other step
    br = band(rng.standard_normal(n), 500, 2500) * (0.5 + 0.5 * np.sin(TAU * cadence / 2 * T(n))) ** 4 * \
        np.exp(-((T(n) - 1.4) / 0.8) ** 2) * 0.06
    x += br
    x = room(x, rng, 1.2 if k == 0 else 0.3, 0.2 if k == 0 else 0.06)
    return finish(x, -6.0, 0.003, 0.2)


def pool_splash(rng, k):
    """Someone jumping into the pool: the slap of the body, the plume of spray, the water falling back in drops and
    bubbles (Minnaert: f = 3.26 / r m Hz, rising as they collapse), in a tiled hall."""
    n = N(2.4)
    x = np.zeros(n)
    a = N(0.05)
    add(x, thud(rng, 55, 0.6, 0.12, 1.0, 1.0, 400) * 0.8, a)
    add(x, band(rng.standard_normal(N(0.15)), 300, 9000) * dec(N(0.15), 0.03, 0.0005) * 1.0, a)
    spray = band(rng.standard_normal(N(1.2)), 1500, 12000) * dec(N(1.2), 0.35, 0.03)
    add(x, spray * 0.4, a + N(0.02))
    # the plume falling back: hundreds of drops, each a little rising bubble tone
    for _ in range(420):
        at = 0.05 + rng.gamma(2.0, 0.18)
        if at > 2.1:
            continue
        r = rng.uniform(0.0008, 0.006)                 # bubble radius, m
        f0 = 3.26 / r
        ln = N(0.04)
        tt = T(ln)
        d = 0.0025 + r * 2
        f = f0 * (1 + 0.1 * tt / 0.04 * 3)
        add(x, np.sin(TAU * np.cumsum(f) / RATE) * np.exp(-tt / d) * rng.uniform(0.02, 0.12) * math.exp(-at), N(at))
    x += band(rng.standard_normal(n), 200, 3000) * dec(n, 0.5, 0.06) * 0.08     # the churned water
    x = room(x, rng, 1.6, 0.3, 200, 8000)
    return finish(x, -3.5, 0.001, 0.3)


def ball_bounce(rng, k):
    """A basketball dribbled on a hall floor: each bounce the shell's slap and the air inside ringing (~ 400 Hz for a
    24 cm ball), the boards' thump under it; a big echoing sports hall."""
    n = N(2.0)
    x = np.zeros(n)
    t = 0.06
    period = rng.uniform(0.42, 0.52)
    for b in range(4 if k != 2 else 3):
        a = N(t)
        amp = rng.uniform(0.8, 1.0)
        add(x, thud(rng, rng.uniform(110, 130), 0.3, 0.03, 0.4, 0.5, 2500) * amp, a)
        add(x, strike(rng, ((rng.uniform(380, 420), 0.05, 1.0), (rng.uniform(980, 1100), 0.02, 0.5), (2400, 0.008, 0.3)), 0.3,
                      burst=0.0006, noise=0.6, lo=400, hi=7000) * 0.7 * amp, a)
        t += period * rng.uniform(0.97, 1.03)
    if k == 2:
        # caught and let fall: bouncing away quicker and lower
        d, amp = 0.3, 0.6
        while amp > 0.05 and t < 1.85:
            add(x, strike(rng, ((400, 0.04, 1.0), (1050, 0.015, 0.4)), 0.2, noise=0.5) * amp, N(t))
            add(x, thud(rng, 120, 0.2, 0.025, 0.3, 0.4) * amp, N(t))
            t += d
            d *= 0.75
            amp *= 0.65
    x = room(x, rng, 1.8, 0.35, 150, 6000)
    return finish(x, -4.0, 0.001, 0.25)


def mat_thud(rng, k):
    """Landing on a gym mat: the foam's deep soft thump, the vinyl cover's slap, the air pushed out through its seams."""
    n = N(1.5)
    x = np.zeros(n)
    a = N(0.05)
    add(x, thud(rng, rng.uniform(45, 58), 0.8, 0.11, 0.9, 1.0, 300) * 1.0, a)
    add(x, band(rng.standard_normal(N(0.06)), 400, 3500) * dec(N(0.06), 0.008, 0.0008) * 0.6, a)
    puff = band(rng.standard_normal(N(0.5)), 200, 1800) * dec(N(0.5), 0.12, 0.02)
    add(x, puff * 0.25, a + N(0.01))
    if k == 1:   # a roll: a second, lighter contact
        add(x, thud(rng, 60, 0.6, 0.08, 0.7, 0.8, 300) * 0.5, a + N(0.32))
    x = room(x, rng, 1.2, 0.12)
    return finish(x, -4.0, 0.002, 0.15)


def dart_thud(rng, k):
    """A dart into a sisal bristle board: a short dry 'thock', the board's hollow body behind it, the flights buzzing."""
    n = N(1.2)
    x = np.zeros(n)
    a = N(0.08)
    add(x, strike(rng, ((420, 0.025, 1.0), (1350, 0.012, 0.7), (2900, 0.005, 0.4)), 0.3, burst=0.0004, noise=0.8, lo=600), a)
    add(x, thud(rng, 150, 0.3, 0.03, 0.3, 0.3, 1000) * 0.5, a)
    # the dart's shaft and flights shivering for a moment (a tiny buzz rattling against the board)
    ln = N(0.12)
    tt = T(ln)
    buzz = np.sign(np.sin(TAU * rng.uniform(170, 230) * tt)) * band(rng.standard_normal(ln), 800, 4000) * np.exp(-tt / 0.03)
    add(x, buzz * 0.15, a + N(0.005))
    # the throw's faint whoosh coming in
    w = N(0.08)
    add(x, band(rng.standard_normal(w), 1500, 6000) * np.linspace(0, 1, w) ** 2 * 0.06, a - w)
    x = room(x, rng, 0.5, 0.12)
    return finish(x, -6.0, 0.002, 0.1)


def billiard(rng, k):
    """Billiards: the cue's leather tip on the ball, the bright clack of phenolic balls meeting, a cushion, the roll."""
    n = N(2.0)
    x = np.zeros(n)
    t = 0.08
    add(x, strike(rng, ((1200, 0.006, 1.0), (2600, 0.003, 0.4)), 0.08, noise=0.4, lo=500) * 0.35, N(t))    # the cue
    t += rng.uniform(0.25, 0.45)
    ball = ((3900, 0.012, 1.0), (7600, 0.006, 0.5), (11200, 0.003, 0.25), (1800, 0.01, 0.3))
    add(x, strike(rng, ball, 0.15, burst=0.0002, noise=0.5, lo=1500), N(t))                               # the clack
    roll = band(rng.standard_normal(N(1.2)), 80, 600) * dec(N(1.2), 0.4, 0.05) * 0.12
    add(x, roll, N(t))
    t2 = t + rng.uniform(0.35, 0.5)
    add(x, thud(rng, 200, 0.2, 0.03, 0.3, 0.6, 1500) * 0.35, N(t2))                                       # a cushion
    if k != 0:
        add(x, strike(rng, ball, 0.15, burst=0.0002, noise=0.5, lo=1500) * rng.uniform(0.35, 0.6), N(t2 + rng.uniform(0.2, 0.35)))
    x = room(x, rng, 0.6, 0.12)
    return finish(x, -5.0, 0.002, 0.12)


def air_rifle(rng, k):
    """A fairground break-barrel air rifle: the spring's twang and the slap of air, then the tin duck pinged (or, the
    third take, a miss into the backboard's canvas)."""
    n = N(1.5)
    x = np.zeros(n)
    a = N(0.06)
    ln = N(0.35)
    tt = T(ln)
    twang = np.sin(TAU * np.cumsum(rng.uniform(230, 280) * (1 - 0.15 * tt / tt[-1])) / RATE) * np.exp(-tt / 0.06)
    twang += 0.5 * np.sin(TAU * np.cumsum(rng.uniform(610, 700) * (1 - 0.1 * tt / tt[-1])) / RATE) * np.exp(-tt / 0.03)
    add(x, twang * 0.5, a)
    add(x, band(rng.standard_normal(N(0.04)), 400, 9000) * dec(N(0.04), 0.004, 0.0002) * 1.2, a)
    add(x, thud(rng, 90, 0.2, 0.03, 0.3, 0.6, 1200) * 0.5, a)
    hit = a + N(rng.uniform(0.12, 0.2))
    if k < 2:
        tin = ((rng.uniform(1700, 1900), 0.25, 1.0), (2950, 0.16, 0.7), (4400, 0.09, 0.5), (6900, 0.05, 0.3))
        add(x, strike(rng, tin, 1.0, burst=0.0003, noise=0.4, lo=1000), hit)
        add(x, strike(rng, ((520, 0.04, 1.0), (1300, 0.02, 0.4)), 0.2, noise=0.3) * 0.4, hit + N(0.05))    # the duck tipping back
    else:
        add(x, thud(rng, 120, 0.2, 0.02, 0.2, 0.6, 1500) * 0.4, hit)
    x = room(x, rng, 0.5, 0.08)
    return finish(x, -4.5, 0.001, 0.15)


def chess(rng, k):
    """A weighted boxwood piece set down on a wooden board (felt under it softens the contact); a capture takes one off
    and sets another down; the last take slides a piece a square before setting it."""
    n = N(1.3)
    x = np.zeros(n)
    piece = ((rng.uniform(820, 980), 0.02, 1.0), (rng.uniform(1900, 2200), 0.01, 0.6), (3300, 0.005, 0.25))
    boardm = ((210, 0.05, 0.8), (520, 0.03, 0.5))
    t = 0.08
    if k == 1:   # the taken piece lifted off (a softer knock against the other piece)
        add(x, strike(rng, piece, 0.12, noise=0.3, lo=500) * 0.25, N(t))
        t += rng.uniform(0.3, 0.4)
    if k == 2:
        add(x, rub(rng, 0.18, 400, 3000, 300, 10) * 0.08, N(t))
        t += 0.18
    add(x, strike(rng, piece, 0.2, burst=0.0006, noise=0.3, lo=300, hi=8000), N(t))
    add(x, strike(rng, boardm, 0.3, burst=0.001, noise=0.2, lo=100, hi=2000) * 0.6, N(t))
    add(x, strike(rng, piece, 0.15, burst=0.0006, noise=0.2, lo=300) * 0.2, N(t + 0.012))   # the tiny rock settling
    x = room(x, rng, 0.5, 0.12)
    return finish(x, -7.0, 0.002, 0.1)


# --------------------------------------------------------------------------------------------- school, office, art

def brush_strokes(rng, k):
    """A soft hog-hair brush laying oil paint on canvas: the bristles' hush, the canvas drumming faintly on its stretcher."""
    n = N(3.0)
    x = np.zeros(n)
    t = 0.15
    while t < 2.6:
        ln = rng.uniform(0.35, 0.75)
        s = rub(rng, ln, 900, 7000, rng.uniform(60, 120), 12, 0.8) * rng.uniform(0.6, 1.0)
        add(x, s, N(t))
        # the canvas: a low papery drum under the stroke
        drum = band(rng.standard_normal(N(ln)), 120, 500) * np.sin(np.pi * T(N(ln)) / ln) * 0.3
        add(x, drum * rng.uniform(0.6, 1.0), N(t))
        add(x, strike(rng, ((180, 0.04, 1.0), (430, 0.02, 0.4)), 0.12, noise=0.1) * 0.06, N(t))   # the touch
        t += ln + rng.uniform(0.12, 0.35)
    x = room(x, rng, 0.5, 0.1)
    return finish(x, -11.0, 0.01, 0.2)


def plane_wood(rng, k):
    """A smoothing plane on a pine board: the iron catching, a long curling hiss as the shaving peels, the sole's rumble;
    lifted, set back, a shorter pass."""
    n = N(2.5)
    x = np.zeros(n)
    t = 0.08
    for p, ln in enumerate((rng.uniform(0.9, 1.15), rng.uniform(0.55, 0.75))):
        m = N(ln)
        tt = T(m)
        shape = np.clip(tt / 0.05, 0, 1) * np.clip((ln - tt) / 0.12, 0, 1) ** 0.5
        # the shaving: bright hiss with a fibre grain that speeds with the stroke
        hiss = rub(rng, ln, 1500, 9000, rng.uniform(150, 260), 18, swell=shape)
        sole = band(rng.standard_normal(m), 120, 700) * shape * 0.35
        sing = np.sin(TAU * rng.uniform(2700, 3300) * tt) * shape * 0.04 * (0.6 + 0.4 * np.sin(TAU * 7 * tt))
        add(x, (hiss + sole + sing) * (1.0 if p == 0 else 0.8), N(t))
        add(x, strike(rng, ((700, 0.02, 1.0), (1900, 0.01, 0.5)), 0.12, noise=0.4) * 0.3, N(t))    # the iron biting in
        add(x, strike(rng, ((300, 0.04, 1.0), (900, 0.02, 0.4)), 0.15, noise=0.3) * 0.2, N(t + ln + 0.02))  # the plane's heel down
        t += ln + rng.uniform(0.35, 0.5)
    x = room(x, rng, 0.6, 0.12)
    return finish(x, -6.0, 0.003, 0.15)


def stamp(rng, k):
    """A rubber stamp: dabbed on the ink pad (a soft tacky pat), then thumped on paper on a wooden counter (a dull
    wooden thud, the counter's ring, the paper's slap); the last take stamps twice."""
    n = N(1.4)
    x = np.zeros(n)
    t = 0.06
    pat = thud(rng, 260, 0.15, 0.015, 0.2, 0.8, 1500) * 0.3
    add(x, pat, N(t))
    # the pad's tacky release
    add(x, band(rng.standard_normal(N(0.03)), 1500, 6000) * dec(N(0.03), 0.006, 0.002) * 0.08, N(t + 0.06))
    t += rng.uniform(0.35, 0.45)
    for i in range(2 if k == 2 else 1):
        g = 1.0 if i == 0 else 0.85
        add(x, thud(rng, rng.uniform(130, 160), 0.35, 0.04, 0.4, 0.5, 1200) * g, N(t))
        add(x, strike(rng, ((340, 0.06, 1.0), (760, 0.03, 0.6), (1600, 0.015, 0.3)), 0.35, burst=0.0008, noise=0.6, lo=200, hi=6000) * 0.6 * g, N(t))
        add(x, band(rng.standard_normal(N(0.03)), 1000, 6000) * dec(N(0.03), 0.004, 0.0005) * 0.3 * g, N(t))
        t += rng.uniform(0.28, 0.34)
    x = room(x, rng, 0.6, 0.12)
    return finish(x, -5.0, 0.002, 0.1)


def drawer(rng, k):
    """A wooden drawer pulled open on wooden runners: the stick-slip judder (a ragged low squeal of wood on wood), the
    things inside sliding and clinking, the stop."""
    n = N(1.8)
    x = np.zeros(n)
    t0 = 0.08
    ln = rng.uniform(0.55, 0.8)
    m = N(ln)
    tt = T(m)
    speed = np.sin(np.pi * np.clip(tt / ln, 0, 1)) ** 0.7
    # stick-slip: a pulse each time the runner lets go; the rate follows the pull's speed
    rate = 60 + 140 * speed + 20 * band(rng.standard_normal(m), 1, 20) * 40
    ph = np.cumsum(np.maximum(rate, 10)) / RATE
    pulses = np.zeros(m)
    idx = np.searchsorted(ph, np.arange(1, int(ph[-1])))
    idx = idx[idx < m]
    pulses[idx] = rng.uniform(0.5, 1.0, len(idx))
    kern = band(rng.standard_normal(N(0.006)), 200, 3000) * np.exp(-T(N(0.006)) / 0.0015)
    judder = np.convolve(pulses, kern)[:m]
    rasp = band(rng.standard_normal(m), 300, 2500) * speed * 0.15
    add(x, (judder * 0.8 + rasp) * speed, N(t0))
    # the things in it: pencils, a spoon or two
    for _ in range(rng.integers(2, 5)):
        add(x, strike(rng, ((rng.uniform(1800, 3500), 0.03, 1.0), (rng.uniform(4000, 6000), 0.015, 0.5)), 0.12, noise=0.2, lo=1000) * 0.12,
            N(t0 + rng.uniform(0.1, ln)))
    # the stop at the end of the pull
    add(x, thud(rng, 150, 0.3, 0.035, 0.3, 0.6, 1600) * 0.6, N(t0 + ln))
    add(x, strike(rng, ((380, 0.05, 1.0), (850, 0.025, 0.5)), 0.25, noise=0.4) * 0.35, N(t0 + ln))
    x = room(x, rng, 0.5, 0.12)
    return finish(x, -6.0, 0.002, 0.12)


def paper_tear(rng, k):
    """Paper torn: the fibres giving way in a dense crackle whose rate follows the pull, the sheet's rustle round it; a
    ticket off a roll is quick, a lottery strip slower."""
    n = N(1.2)
    x = np.zeros(n)
    t0 = 0.08
    ln = (0.22, 0.4, 0.55)[k] * rng.uniform(0.9, 1.1)
    m = N(ln)
    tt = T(m)
    rate = 1500 * (0.4 + np.sin(np.pi * tt / ln) ** 0.5) * (1 + 0.5 * band(rng.standard_normal(m), 2, 30) * 30)
    p = np.clip(rate / RATE, 0, 1)
    cr = (rng.random(m) < p) * rng.pareto(2.5, m).clip(0, 8)
    cr = np.convolve(cr, np.exp(-np.arange(40) / 6.0))[:m]
    tear = band(cr * rng.choice([-1, 1], m), 1200, 10000) + band(rng.standard_normal(m), 600, 4000) * 0.15
    add(x, tear * np.minimum(1, tt / 0.01), N(t0))
    # the sheet flexing before and after
    add(x, rub(rng, 0.25, 400, 3000, 30, 6) * 0.08, N(t0 - 0.05) if t0 > 0.05 else 0)
    add(x, rub(rng, 0.3, 400, 3000, 30, 6) * 0.1, N(t0 + ln))
    x = room(x, rng, 0.35, 0.08)
    return finish(x, -8.0, 0.003, 0.1)


def scale(rng, k):
    """A shop's or a clinic's scale: the brass pan set down and swaying, a weight clinked on, the pointer settling."""
    n = N(1.8)
    x = np.zeros(n)
    pan = ((rng.uniform(560, 640), 0.18, 1.0), (1480, 0.09, 0.6), (2950, 0.05, 0.4), (4700, 0.025, 0.2))
    t = 0.07
    add(x, strike(rng, pan, 0.8, noise=0.4, lo=300) * 0.8, N(t))
    add(x, thud(rng, 110, 0.3, 0.04, 0.3, 0.4) * 0.5, N(t))
    t += rng.uniform(0.3, 0.45)
    weight = ((rng.uniform(2300, 2600), 0.08, 1.0), (5900, 0.03, 0.4))     # a brass weight on the other pan
    add(x, strike(rng, weight, 0.4, noise=0.4, lo=800) * 0.6, N(t))
    add(x, strike(rng, pan, 0.6, noise=0.2, lo=300) * 0.4, N(t + 0.005))
    # the pointer and the beam rocking to rest: a few small knocks dying away
    d, amp = 0.16, 0.25
    tt = t + 0.1
    for _ in range(4):
        add(x, strike(rng, ((1100, 0.02, 1.0), (2700, 0.01, 0.4)), 0.1, noise=0.3, lo=600) * amp, N(tt))
        tt += d
        d *= 0.8
        amp *= 0.6
    x = room(x, rng, 0.6, 0.12)
    return finish(x, -6.0, 0.002, 0.12)


def hangers(rng, k):
    """Wire hangers pushed along a steel rail: thin wire ringing high when they knock together, the hooks scraping."""
    n = N(1.8)
    x = np.zeros(n)
    t = 0.06
    slide = rng.uniform(0.3, 0.6)
    add(x, rub(rng, slide, 2000, 9000, 400, 20) * 0.15, N(t))
    for _ in range(rng.integers(5, 9)):
        f = rng.uniform(2200, 3400)
        wire = ((f, 0.15, 1.0), (f * 2.76, 0.08, 0.6), (f * 5.4, 0.04, 0.3), (f * 0.48, 0.1, 0.25))
        add(x, strike(rng, wire, 0.5, burst=0.0003, noise=0.2, lo=1500) * rng.uniform(0.25, 1.0), N(t + rng.uniform(0, slide + 0.25)))
    x = room(x, rng, 0.4, 0.1)
    return finish(x, -8.0, 0.002, 0.15)


def sheets(rng, k):
    """Bedding turned back: the cotton sheet's soft swish and crumple, a woollen blanket flopped over, the mattress."""
    n = N(2.5)
    x = np.zeros(n)
    t = 0.1
    for _ in range(rng.integers(2, 4)):
        ln = rng.uniform(0.35, 0.7)
        add(x, rub(rng, ln, 250, 6000, rng.uniform(15, 40), 8, 1.2) * rng.uniform(0.6, 1.0), N(t))
        # crumple: sparse soft cloth crinkles
        for _ in range(int(ln * 25)):
            add(x, band(rng.standard_normal(N(0.01)), 1500, 7000) * dec(N(0.01), 0.002) * rng.uniform(0.05, 0.25), N(t + rng.uniform(0, ln)))
        t += ln + rng.uniform(0.05, 0.25)
    add(x, thud(rng, 70, 0.4, 0.06, 0.3, 0.8, 600) * 0.3, N(min(t, 2.2)))      # the blanket's flop on the mattress
    x = room(x, rng, 0.4, 0.08)
    return finish(x, -10.0, 0.01, 0.2)


def leaves(rng, k):
    """A spring-tine rake drawn through dry fallen leaves: the leaves crackling (countless tiny crumples), the tines
    scraping the ground and twanging as they let go; two or three pulls."""
    n = N(3.0)
    x = np.zeros(n)
    t = 0.1
    while t < 2.4:
        ln = rng.uniform(0.6, 0.9)
        m = N(ln)
        tt = T(m)
        shape = np.sin(np.pi * tt / ln) ** 0.7
        p = 0.02 + 0.06 * shape
        cr = (rng.random(m) < p) * rng.pareto(2.0, m).clip(0, 10)
        cr = np.convolve(cr * rng.choice([-1, 1], m), np.exp(-np.arange(60) / 9.0))[:m]
        crackle = band(cr, 1500, 11000) * 0.25
        scrape = band(rng.standard_normal(m), 250, 2500) * shape * 0.15
        add(x, crackle + scrape, N(t))
        # the tines springing free at the end of the pull: a soft metallic flutter
        for j in range(rng.integers(3, 6)):
            add(x, strike(rng, ((rng.uniform(900, 1300), 0.04, 1.0), (rng.uniform(2500, 3200), 0.02, 0.4)), 0.12, noise=0.1) * 0.05,
                N(t + ln - 0.05 + j * 0.015))
        t += ln + rng.uniform(0.2, 0.45)
    x = room(x, rng, 0.25, 0.05, 300, 8000)   # outdoors: hardly any room
    return finish(x, -7.0, 0.01, 0.2)


# ----------------------------------------------------------------------------------------------- home and machines

def tv_hiss(rng, k):
    """An old valve TV between channels: the snow's hiss, the 15.625 kHz line whistle of the flyback, the speaker's
    50 Hz buzz; the second take with a far station drifting in and out."""
    n = N(4.0)
    t = T(n)
    x = eq(rng.standard_normal(n), [(100, -30), (400, -8), (2000, 0), (6000, -2), (11000, -12), (16000, -40)])
    x += np.sin(TAU * 15625 * t) * 0.12 * np.std(x)
    x += sum(np.sin(TAU * 50 * h * t) / h for h in (1, 2, 3, 4, 6)) * 0.06 * np.std(x)
    if k == 1:
        # a station fading in and out under the snow: a faint, very lo-fi tune and a voice-like formant
        swell = np.clip(np.sin(TAU * 0.35 * t) * 1.5, 0, 1)
        tune = np.sin(TAU * np.cumsum(330 * (1 + 0.003 * np.sin(TAU * 5 * t))) / RATE) + 0.4 * np.sin(TAU * 495 * t)
        x += band(tune * (0.5 + 0.5 * np.sin(TAU * 2 * t)) ** 2, 300, 2500) * swell * 0.4 * np.std(x)
    return finish(x, -11.0, 0.08, 0.3)


def washer(rng, k):
    """A twin-tub washing machine running: the motor's mains hum, the impeller churning the water one way and back, the
    water sloshing round the tub and the cabinet rattling on each reversal."""
    n = N(5.0)
    t = T(n)
    motor = sum(np.sin(TAU * f * t + rng.random() * TAU) * g for f, g in ((100, 1.0), (200, 0.4), (300, 0.25), (1450 / 60 * 4, 0.3)))
    churn_rate = 1.0 / 1.25        # one swing of the impeller a second and a quarter
    swing = 0.5 + 0.5 * np.sin(TAU * churn_rate * t)
    slosh = band(rng.standard_normal(n), 120, 1500) * (0.4 + 0.8 * swing ** 2)
    gurgle = np.zeros(n)
    for _ in range(160):
        at = rng.uniform(0, 4.9)
        r = rng.uniform(0.002, 0.008)
        ln = N(0.05)
        tt = T(ln)
        gurgle[N(at):N(at) + ln] += np.sin(TAU * 3.26 / r * (1 + tt * 2) * tt) * np.exp(-tt / (0.004 + r)) * rng.uniform(0.1, 0.4)
    x = motor * 0.25 + slosh * 0.6 + band(gurgle, 300, 3000) * 0.5
    for rv in np.arange(0.62, 5.0, 1.25):
        add(x, strike(rng, ((230, 0.06, 1.0), (610, 0.03, 0.5)), 0.2, noise=0.15, hi=2500) * 0.4, N(rv))   # the cabinet
    return finish(x, -7.0, 0.3, 0.6)


def dryer(rng, k):
    """A salon hood dryer: the blower's broad rush through the hood, its blade-pass tone and the motor's whine."""
    n = N(5.0)
    t = T(n)
    rush = eq(rng.standard_normal(n), [(80, -24), (300, -6), (900, 0), (2500, -3), (6000, -12), (12000, -30)])
    blade = 2850 / 60 * 7          # 2850 rpm, seven blades
    tone = sum(np.sin(TAU * blade * h * t + rng.random() * TAU) / h for h in (1, 2, 3)) * 0.3
    whine = np.sin(TAU * 2850 / 60 * 24 * t) * 0.05
    hum = np.sin(TAU * 100 * t) * 0.15
    x = rush / np.std(rush) * 0.4 + tone + whine + hum
    x *= 1 + 0.04 * np.sin(TAU * 0.7 * t)
    return finish(x, -9.0, 0.4, 0.6)


def morse(rng, k):
    """A morse key keying a 700 Hz tone at about 18 words a minute: each mark with soft 5 ms edges and the key's own
    click under it, a little receiver hiss."""
    code = {"А": ".-", "Б": "-...", "В": ".--", "Г": "--.", "Д": "-..", "Е": ".", "К": "-.-", "Л": ".-..", "М": "--", "Н": "-.",
            "О": "---", "П": ".--.", "Р": ".-.", "С": "...", "Т": "-", "У": "..-"}
    words = (["С", "О", "С"], ["Л", "У", "Н", "А"], ["М", "А", "К", "Е", "Т"])
    n = N(3.0)
    x = np.zeros(n)
    dot = 1.2 / 18 * rng.uniform(0.95, 1.05)
    f = rng.uniform(680, 720)
    t = 0.12
    for ch in words[k]:
        for sym in code[ch]:
            ln = dot * (3 if sym == "-" else 1)
            m = N(ln)
            tt = T(m)
            e = np.minimum(1, np.minimum(tt / 0.005, (ln - tt) / 0.005)).clip(0, 1)
            add(x, np.sin(TAU * f * tt) * np.sin(np.pi / 2 * e) ** 2, N(t))
            add(x, strike(rng, ((1500, 0.006, 1.0), (3800, 0.003, 0.4)), 0.05, noise=0.4) * 0.06, N(t))
            add(x, strike(rng, ((1300, 0.005, 1.0),), 0.05, noise=0.3) * 0.04, N(t + ln))
            t += ln + dot
        t += dot * 2
        if t > 2.7:
            break
    x += band(rng.standard_normal(n), 400, 3500) * 0.015
    return finish(x, -9.0, 0.005, 0.1)


def slide_click(rng, k):
    """A carousel slide projector advancing: the solenoid's chunk, the slide lifted out and the tray stepping round on
    its motor, the next slide dropped in with a plastic clack."""
    n = N(1.6)
    x = np.zeros(n)
    t = 0.06
    add(x, strike(rng, ((420, 0.04, 1.0), (1100, 0.02, 0.6), (2600, 0.01, 0.3)), 0.25, noise=0.6) * 0.8, N(t))        # solenoid
    add(x, thud(rng, 120, 0.2, 0.03, 0.3, 0.3) * 0.4, N(t))
    m = N(0.32)
    tt = T(m)
    whirr = (band(rng.standard_normal(m), 400, 3000) * 0.3 + np.sin(TAU * 180 * tt) * 0.2) * np.sin(np.pi * tt / tt[-1])
    add(x, whirr * 0.5, N(t + 0.08))
    add(x, strike(rng, ((1900, 0.015, 1.0), (3700, 0.008, 0.5), (800, 0.02, 0.4)), 0.15, noise=0.5, lo=500) * 0.7, N(t + 0.44))  # clack
    add(x, strike(rng, ((1600, 0.01, 1.0),), 0.1, noise=0.4, lo=500) * 0.25, N(t + 0.47))
    x = band(x, 120, 9000)
    x = room(x, rng, 0.5, 0.1)
    return finish(x, -6.0, 0.002, 0.12)


def camera_flash(rng, k):
    """A 1970s film camera with a flashgun: the shutter's double click and the mirror's slap, the bulb's pop, then the
    flash's capacitor recharging in a thin rising whine; the film wound on with the lever."""
    n = N(2.0)
    x = np.zeros(n)
    t = 0.06
    add(x, strike(rng, ((2900, 0.008, 1.0), (5200, 0.004, 0.5)), 0.06, burst=0.0003, noise=0.5, lo=1500) * 0.8, N(t))
    add(x, strike(rng, ((620, 0.02, 1.0), (1700, 0.01, 0.5)), 0.1, noise=0.5) * 0.6, N(t + 0.004))    # the mirror
    add(x, strike(rng, ((3100, 0.006, 1.0),), 0.05, burst=0.0003, noise=0.5, lo=1500) * 0.6, N(t + 0.018))
    add(x, band(rng.standard_normal(N(0.02)), 2000, 10000) * dec(N(0.02), 0.002) * 0.5, N(t + 0.006))    # the flash's pop
    m = N(1.3)
    tt = T(m)
    f = 2500 + 5500 * (tt / tt[-1]) ** 0.6
    whine = np.sin(TAU * np.cumsum(f) / RATE) * np.clip(tt / 0.1, 0, 1) * np.clip((tt[-1] - tt) / 0.15, 0, 1) * 0.08
    add(x, whine, N(t + 0.1))
    # the wind-on lever: a ratchet of small clicks
    for j in range(9):
        add(x, strike(rng, ((3400, 0.004, 1.0),), 0.03, noise=0.3, lo=1500) * 0.15, N(t + 1.3 + j * 0.022))
    x = room(x, rng, 0.4, 0.08)
    return finish(x, -8.0, 0.002, 0.1)


def board_flap(rng, k):
    """A split-flap departure board changing: dozens of modules flipping their flaps, each a small plastic snap on its
    own clock, settling one by one into the new line."""
    n = N(1.5)
    x = np.zeros(n)
    for mod in range(36):
        flips = rng.integers(2, 26)
        rate = rng.uniform(16, 22)
        t = 0.05 + rng.uniform(0, 0.03)
        f = rng.uniform(2200, 3400)
        for j in range(flips):
            if t > 1.35:
                break
            add(x, strike(rng, ((f, 0.006, 1.0), (f * 1.9, 0.003, 0.5), (900, 0.01, 0.3)), 0.04, burst=0.0003, noise=0.6, lo=600)
                * rng.uniform(0.15, 0.3), N(t))
            t += 1.0 / rate
    x = band(x, 300, 10000)
    x = room(x, rng, 1.4, 0.25)    # a station hall
    return finish(x, -6.0, 0.002, 0.15)


def wind_soft(rng, k):
    """A soft breeze at a high window or a viewpoint: a breathing rush rising and falling in gusts, a faint whistle at the
    frame's edge that rises with each gust."""
    n = N(6.0)
    t = T(n)
    gust = 0.55 + 0.45 * np.clip(band(rng.standard_normal(n), 0.1, 0.6) * 400, -1, 1)
    gust = np.convolve(gust, np.ones(N(0.2)) / N(0.2), mode="same")
    rush = eq(rng.standard_normal(n), [(40, -20), (150, -2), (500, 0), (1500, -8), (5000, -20), (12000, -40)])
    rush = rush / np.std(rush) * gust ** 1.5
    f = 640 + 260 * gust
    whistle = band(np.sin(TAU * np.cumsum(f) / RATE) * (1 + 0.6 * band(rng.standard_normal(n), 5, 60) * 40), 400, 1400)
    x = rush + whistle * 0.08 * np.clip(gust - 0.6, 0, 1) * 3
    return finish(x, -12.0, 1.0, 1.5)


# --------------------------------------------------------------------------------------------------- music and voices

def piano_note(rng, f0, secs, vel=0.8, detune_cents=2.5):
    """An upright piano's note: two or three strings a few cents apart (the beating of an old tuning), stiff-string
    partials, the hammer's comb (struck at 1/8 of the string), a two-stage decay (prompt sound, then aftersound), a felt
    thump at the start."""
    n = N(secs)
    t = T(n)
    B = 0.0004 * (f0 / 262.0) ** 0.5
    strings = 1 if f0 < 90 else (2 if f0 < 200 else 3)
    x = np.zeros(n)
    for s in range(strings):
        cents = 0 if s == 0 else rng.normal(0, detune_cents)
        f = f0 * 2 ** (cents / 1200.0)
        for kk in range(1, 40):
            fk = kk * f * math.sqrt(1 + B * kk * kk)
            if fk > 9000:
                break
            amp = abs(math.sin(math.pi * kk / 8.0)) / kk ** (1.15 - 0.3 * vel) * math.exp(-kk * (1 - vel) * 0.12)
            # the highs die fast (the hammer's felt and the string's losses grow with frequency), the aftersound is
            # mostly the low partials
            d_fast = 0.9 * (262.0 / f0) ** 0.6 / (1 + 0.2 * kk)
            d_slow = 5.0 * (262.0 / f0) ** 0.5 / (1 + 0.35 * kk)
            w_slow = 0.35 / (1 + 0.15 * kk)
            e = (1 - w_slow) * np.exp(-t / d_fast) + w_slow * np.exp(-t / d_slow)
            x += amp * np.sin(TAU * fk * t + rng.random() * TAU) * e
    x /= strings
    x *= np.minimum(1, t / 0.002)
    x += band(rng.standard_normal(n), 60, 1500) * np.exp(-t / 0.006) * 0.25 * vel     # the hammer's felt
    return x


def piano_chord(rng, k):
    """An upright piano, one warm chord played softly and let ring, a little out of tune, in a rehearsal room: C major
    (open voicing), F major, and A minor added-ninth; the notes not quite together, as hands play them."""
    chords = ([48, 55, 64, 67, 72], [41, 53, 57, 60, 65], [45, 52, 60, 64, 71])
    n = N(3.6)
    x = np.zeros(n)
    for i, m in enumerate(chords[k]):
        f0 = 440.0 * 2 ** ((m - 69) / 12.0)
        at = 0.05 + i * rng.uniform(0.004, 0.012) + rng.uniform(0, 0.006)
        vel = rng.uniform(0.55, 0.75) * (1.1 if i == len(chords[k]) - 1 else 1.0)   # the top voice a touch out
        add(x, piano_note(rng, f0, 3.6, vel) * (1.0 if m > 50 else 0.8), N(at))
    # the soundboard and the case: a gentle body EQ, then the room
    x = eq(x, [(40, -12), (90, 0), (250, 2), (900, 0), (3000, -3), (8000, -12)])
    x = room(x, rng, 1.1, 0.25, 100, 6000)
    return finish(x, -6.0, 0.002, 0.6)


def hum_voice(rng, f0, n, onset, release, breath=0.04):
    """One singer humming: glottal harmonics (-12 dB/oct) with a slow natural vibrato and drift, through a hummed "m"
    (a nasal low formant ~ 250 Hz, an anti-resonance near 1 kHz, little above 2 kHz)."""
    t = T(n)
    vib_on = np.clip((t - onset - 0.4) / 0.8, 0, 1)
    f = f0 * (1 + 0.0045 * vib_on * np.sin(TAU * rng.uniform(4.6, 5.6) * t + rng.random() * TAU)
              + 0.003 * band(rng.standard_normal(n), 0.1, 1.5) * 60 + rng.normal(0, 0.0035))
    ph = TAU * np.cumsum(f) / RATE
    v = np.zeros(n)
    for kk in range(1, 25):
        if kk * f0 > 5000:
            break
        v += np.sin(kk * ph) / kk ** 1.9
    v += band(rng.standard_normal(n), 300, 3000) * breath
    a = np.clip((t - onset) / rng.uniform(0.35, 0.7), 0, 1) ** 1.5 * np.clip((release - t) / rng.uniform(0.5, 0.9), 0, 1)
    a *= 1 + 0.06 * band(rng.standard_normal(n), 0.2, 2) * 80
    return v * a


def choir_hum(rng, k):
    """A small amateur choir humming one soft chord in a hall: eleven voices on four parts, each with its own pitch error,
    vibrato and breath, coming in a little apart; the hall's reverb."""
    chord = ([(41, 3), (48, 3), (57, 3), (65, 2)],            # F major: basses F2, tenors C3, altos A3, sopranos F4
             [(38, 3), (45, 3), (53, 3), (62, 2)])[k]          # D minor
    n = N(6.5)
    x = np.zeros(n)
    for m, cnt in chord:
        f0 = 440.0 * 2 ** ((m - 69) / 12.0)
        for _ in range(cnt):
            x += hum_voice(rng, f0, n, rng.uniform(0.05, 0.4), rng.uniform(5.3, 5.9)) * (1.15 if m < 45 else 1.0)
    x = eq(x, [(60, -10), (120, 0), (250, 4), (600, 0), (1000, -9), (1600, -4), (3000, -14), (8000, -40)])
    x = room(x, rng, 2.2, 0.45, 100, 5000)
    return finish(x, -7.0, 0.05, 0.7)


def tannoy_chime(rng, k):
    """The department store's tannoy chime before an announcement: a vibraphone-like bar chime (partials 1 : 3.98 : 9.1)
    ringing down G-E-C (take 1) or up C-E-G-C (take 2), through a ceiling horn speaker (300 Hz .. 4 kHz, a little
    edge), the shop floor's reverb."""
    seq = ([79, 76, 72], [72, 76, 79, 84])[k]
    n = N(3.5)
    x = np.zeros(n)
    t = 0.08
    for m in seq:
        f0 = 440.0 * 2 ** ((m - 69) / 12.0)
        bar = ((f0, 1.4, 1.0), (f0 * 3.98, 0.35, 0.22), (f0 * 9.1, 0.1, 0.06), (f0 * 2.0, 0.8, 0.08))
        add(x, strike(rng, bar, 2.6, burst=0.0008, noise=0.05, lo=500, jitter=0.0), N(t))
        t += 0.42 if k == 0 else 0.3
    x = band(x, 300, 4200)
    x = np.tanh(x / np.max(np.abs(x)) * 1.6)    # the horn's cone pushed a little
    x = band(x, 280, 5000)
    x = room(x, rng, 1.8, 0.4, 200, 5000)
    return finish(x, -6.0, 0.002, 0.5)


# ----------------------------------------------------------------------------------------------------------- loops

def clock_tick(rng, k):
    """A wall clock ticking once a second: the escapement's tick and its slightly duller tock, the pendulum box ringing
    faintly, a quiet room; 8 s = 8 beats, built on a circular buffer."""
    n = N(8.0)
    x = np.zeros(n)
    box = ((rng.uniform(480, 520), 0.03, 0.5), (1150, 0.015, 0.3))
    for b in range(8):
        tock = b % 2 == 1
        f = 3100 if not tock else 2650
        seg = strike(rng, ((f, 0.008, 1.0), (f * 1.73, 0.004, 0.5), (f * 0.41, 0.012, 0.35)), 0.12, burst=0.0002, noise=0.5,
                     lo=800, jitter=0.004) * (1.0 if not tock else 0.82)
        seg += strike(rng, box, 0.12, noise=0.0, jitter=0.004) * 0.6
        # the anchor's second, softer click a few ms later (the drop)
        seg2 = strike(rng, ((f * 1.1, 0.004, 1.0),), 0.05, burst=0.0002, noise=0.4, lo=1500, jitter=0.004) * 0.25
        a = N(b * 1.0 + rng.normal(0, 0.002))
        add(x, seg, a, wrap=True)
        add(x, seg2, a + N(0.012), wrap=True)
    x += band(rng.standard_normal(n), 100, 3000) * 0.0025        # the room's own air (circular filter: seamless)
    x = room(x, rng, 0.45, 0.15, 200, 7000, circular=True)
    return peak_to(x, -9.0)


def radio_wall(rng, k):
    """A neighbour's radio heard through a brick wall: a little dance band (bass, a vamping piano, a muted trumpet's
    tune, brushes) in a slow foxtrot, of which the wall lets through mostly the bass and the beat (a low-pass ~ 450 Hz
    with a faint leak of the mids). 16 bars at 128 BPM = exactly 30 s, rendered on a circular buffer: a seamless loop."""
    bpm = 128.0
    beat = 60.0 / bpm
    bars = 16
    n = N(bars * 4 * beat)
    x = np.zeros(n)
    prog = [(48, [60, 64, 67]), (45, [57, 60, 64]), (41, [57, 60, 65]), (43, [59, 62, 67])]   # C Am F G
    scale_ = [60, 62, 64, 67, 69, 72, 74, 76]
    note = 4
    for bar in range(bars):
        root, ch = prog[bar % 4]
        for bt in range(4):
            t0 = (bar * 4 + bt) * beat
            # the walking bass: root, fifth, octave, approach (plucked: a sine with fast-decaying harmonics)
            bm = [root, root + 7, root + 12, root + (4 if bt == 3 else 7)][bt]
            f = 440.0 * 2 ** ((bm - 12 - 69) / 12.0)
            m = N(beat * 0.95)
            tt = T(m)
            pl = (np.sin(TAU * f * tt) + 0.5 * np.sin(TAU * 2 * f * tt) * np.exp(-tt / 0.08)) * np.exp(-tt / 0.35) * np.minimum(1, tt / 0.004)
            add(x, pl * 0.9, N(t0), wrap=True)
            # the kick on 1 and 3, brushes on 2 and 4
            if bt % 2 == 0:
                add(x, thud(rng, 60, 0.3, 0.06, 1.0, 0.3, 300) * 0.6, N(t0), wrap=True)
            else:
                add(x, band(rng.standard_normal(N(0.12)), 2000, 8000) * dec(N(0.12), 0.04, 0.01) * 0.2, N(t0), wrap=True)
            # the piano's off-beat chord
            for cm in ch:
                add(x, piano_note(rng, 440.0 * 2 ** ((cm - 69) / 12.0), beat * 0.45, 0.5, 4) * 0.25, N(t0 + beat * 0.5), wrap=True)
        # the trumpet's tune: two notes a bar, stepping round the scale
        for h in range(2):
            note = int(np.clip(note + rng.choice([-2, -1, 1, 1, 2]), 0, len(scale_) - 1))
            f = 440.0 * 2 ** ((scale_[note] - 69) / 12.0)
            m = N(beat * 1.9)
            tt = T(m)
            env = np.clip(tt / 0.04, 0, 1) * np.clip((beat * 1.9 - tt) / 0.1, 0, 1)
            tone = sum(np.sin(TAU * f * kk * tt * (1 + 0.003 * np.sin(TAU * 5.5 * tt))) / kk ** 1.3 for kk in range(1, 9))
            add(x, tone * env * 0.35, N((bar * 4 + h * 2) * beat), wrap=True)
    # the wall: the bass and the beat through, the rest mostly gone; the flat's own quiet air
    wall = eq(x, [(30, -10), (60, 0), (180, 0), (350, -6), (600, -24), (1500, -36), (4000, -60)])
    x = wall + band(rng.standard_normal(n), 80, 2000) * np.std(wall) * 0.05
    return rms_to(x, -32.0, -10.0)


def bees(rng, k):
    """Honey bees round a row of old hives on a warm afternoon: the hive's steady hum (dozens of wingbeats near 230 Hz,
    each its own pitch), bees passing close now and then (louder, the pitch sliding with the Doppler shift as they go by).
    Every voice has a whole number of cycles in the 12 s loop and periodic drifts: seamless."""
    n = N(12.0)
    t = T(n)
    x = np.zeros(n)
    for b in range(48):
        f0 = whole(rng.uniform(205, 255), n)
        drift = wander(n, rng, (1, 2, 3, 4, 6), 1.0)
        ph = loop_phase(f0 * (1 + 0.015 * drift)) + rng.random() * TAU   # each its own phase (all at 0 would click at the seam)
        buzz = sum(np.sin(kk * ph) / kk ** 1.1 for kk in range(1, 12))
        am = 0.6 + 0.4 * (wander(n, rng, (2, 3, 5, 7, 9), 1.0) * 0.5 + 0.5)
        x += buzz * am * rng.uniform(0.3, 1.0) / 6
    # a few close passes: a bee approaching, by and away in a second or so (circular, so a pass may straddle the seam)
    for p in range(5):
        c = rng.uniform(0, 12.0)
        dt = ((t - c + 6.0) % 12.0) - 6.0
        g = 1.0 / (1 + (dt / rng.uniform(0.35, 0.6)) ** 2)
        ph = loop_phase(rng.uniform(215, 245) * (1 + 0.035 * np.tanh(-dt / 0.3))) + rng.random() * TAU
        x += sum(np.sin(kk * ph) / kk ** 1.0 for kk in range(1, 16)) * g * 1.2
    x = eq(x, [(80, -18), (180, 0), (700, -2), (2500, -10), (6000, -30)])
    x += band(rng.standard_normal(n), 200, 4000) * np.std(x) * 0.08     # the leaves and the grass round the hives
    return rms_to(x, -30.0, -8.0)


def frogs(rng, k):
    """Marsh frogs and common frogs in a reedbed on a warm spring night: the marsh frogs' rattling 'laugh' (pulse trains
    of 1-2 kHz croaks, the rate rising and falling), the common frogs' low purring grunts, at different distances; the
    reeds and the water under them. 12 s on a circular buffer: seamless."""
    n = N(12.0)
    x = np.zeros(n)
    for fr in range(7):
        dist = rng.uniform(0.3, 1.0)
        marsh = fr < 4
        t = rng.uniform(0, 12.0)
        for bout in range(rng.integers(2, 5)):
            pulses = rng.integers(8, 16) if marsh else rng.integers(4, 8)
            carrier = rng.uniform(1100, 1700) if marsh else rng.uniform(380, 560)
            a = t
            for p in range(int(pulses)):
                u = p / max(1, pulses - 1)
                gap = (1.0 / (9 + 8 * math.sin(math.pi * u))) if marsh else 1.0 / 26
                ln = N(gap * 0.7)
                tt = T(ln)
                body = np.sin(TAU * carrier * tt) + 0.5 * np.sin(TAU * carrier * 2.02 * tt) + 0.3 * rng.standard_normal(ln)
                shape = np.sin(np.pi * tt / tt[-1]) ** 2 * (0.6 + 0.4 * math.sin(math.pi * u))
                add(x, body * shape * dist, N(a), wrap=True)
                a += gap
            t = (t + rng.uniform(2.0, 5.0)) % 12.0
    # the farther, the duller: the whole chorus through a gentle low-pass; reeds hissing, the water lapping
    x = eq(x, [(150, -20), (400, 0), (2000, 0), (4000, -10), (9000, -30)])
    bed = band(rng.standard_normal(n), 300, 5000) * 0.05 + band(rng.standard_normal(n), 60, 400) * 0.03
    x = x + bed * np.std(x) * 1.5
    x = room(x, rng, 0.9, 0.25, 200, 5000, early=(), circular=True)
    return rms_to(x, -30.0, -8.0)


def birds_morning(rng, k):
    """Sparrows and tits at a school yard's feeder early on: sparrows' cheeps (short notes at 3-5 kHz with a fast falling
    sweep), a great tit's 'tea-cher tea-cher', wings fluttering on and off the feeder, the yard's quiet air."""
    n = N(6.0)
    x = np.zeros(n)
    t = 0.1
    while t < 5.6:
        if rng.random() < 0.75:
            ln = N(rng.uniform(0.05, 0.1))
            tt = T(ln)
            f = rng.uniform(3200, 4800) * (1.2 - 0.35 * tt / tt[-1]) + 600 * np.sin(np.pi * tt / tt[-1])
            ch = np.sin(TAU * np.cumsum(f) / RATE) * np.clip(np.sin(np.pi * tt / tt[-1]), 0, 1) ** 1.5
            add(x, ch * rng.uniform(0.3, 1.0), N(t))
            t += rng.exponential(0.18) + 0.06
        else:
            # wings: a quick burst of feather beats (~ 20 Hz) as one lands or leaves
            ln = N(rng.uniform(0.15, 0.3))
            tt = T(ln)
            beats = (0.5 + 0.5 * np.sin(TAU * rng.uniform(17, 24) * tt)) ** 3
            add(x, band(rng.standard_normal(ln), 400, 4000) * beats * np.sin(np.pi * tt / tt[-1]) * 0.3, N(t))
            t += rng.uniform(0.2, 0.5)
    # the great tit: two-note phrases, a few times, a little way off
    tt0 = rng.uniform(0.6, 1.5)
    for r in range(3 + k):
        for note, (fa, ln) in enumerate(((rng.uniform(6200, 6600), 0.09), (rng.uniform(4200, 4500), 0.12))):
            m = N(ln)
            tt = T(m)
            f = fa * (1 - 0.06 * tt / ln)
            add(x, np.sin(TAU * np.cumsum(f) / RATE) * np.sin(np.pi * tt / ln) ** 2 * 0.35, N(tt0 + note * 0.13))
        tt0 += 0.3
    x += band(rng.standard_normal(n), 100, 2500) * 0.01
    x = room(x, rng, 0.6, 0.1, 500, 9000)
    return finish(x, -9.0, 0.3, 0.6)


# --------------------------------------------------------------------------------------------------- the list

# id, group (audio/sfx/<group>), takes, seed base, loop, recipe, why (the stand-in it replaces or "silent")
REG = [
    ("bag_punch", "city", 3, 8100, False, bag_punch, "silent (no pool)"),
    ("foosball_rattle", "city", 3, 8110, False, foosball, "silent"),
    ("weights_clank", "city", 3, 8120, False, weights, "silent"),
    ("footsteps_run", "city", 2, 8130, False, footsteps_run, "silent"),
    ("pool_splash", "city", 3, 8140, False, pool_splash, "silent (no pool)"),
    ("ball_bounce", "city", 3, 8150, False, ball_bounce, "stand-in sail_bump_plastic"),
    ("mat_thud", "city", 3, 8160, False, mat_thud, "stand-in sail_bump_wood"),
    ("dart_thud", "city", 3, 8170, False, dart_thud, "stand-in sail_rudder_knock"),
    ("billiard_click", "city", 3, 8180, False, billiard, "stand-in rest_clink"),
    ("air_rifle", "city", 3, 8190, False, air_rifle, "stand-in sail_start_clap"),
    ("chess_piece", "city", 3, 8200, False, chess, "stand-in sail_block_click"),
    ("brush_strokes", "city", 2, 8210, False, brush_strokes, "silent"),
    ("plane_wood", "city", 3, 8220, False, plane_wood, "silent"),
    ("stamp_thump", "city", 3, 8230, False, stamp, "stand-in sail_rudder_knock"),
    ("drawer_slide", "city", 3, 8240, False, drawer, "stand-in lift_doors"),
    ("paper_tear", "city", 3, 8250, False, paper_tear, "stand-in food_wrap"),
    ("scale_clunk", "city", 3, 8260, False, scale, "stand-in rest_tray"),
    ("hanger_clink", "city", 3, 8270, False, hangers, "stand-in rest_clink"),
    ("sheets_rustle", "city", 3, 8280, False, sheets, "stand-in sail_sail_roll"),
    ("leaves_rustle", "city", 3, 8290, False, leaves, "silent (no pool)"),
    ("tv_hiss", "city", 2, 8300, False, tv_hiss, "stand-in radio_static"),
    ("washer_hum", "city", 1, 8310, False, washer, "stand-in vending_hum"),
    ("dryer_hum", "city", 1, 8320, False, dryer, "stand-in lift_hum"),
    ("morse_beep", "city", 3, 8330, False, morse, "stand-in radio_pips"),
    ("slide_click", "city", 3, 8340, False, slide_click, "stand-in sail_cleat_snap"),
    ("camera_flash", "city", 2, 8350, False, camera_flash, "C++ stand-in sail_megaphone_click"),
    ("board_flap", "city", 3, 8360, False, board_flap, "C++ stand-in sail_block_run"),
    ("wind_soft", "city", 2, 8370, False, wind_soft, "stand-in sail_flag_light"),
    ("piano_chord", "city", 3, 8380, False, piano_chord, "silent"),
    ("choir_hum", "city", 2, 8390, False, choir_hum, "silent"),
    ("tannoy_chime", "city", 2, 8400, False, tannoy_chime, "new: the department store's announcement chime"),
    ("birds_morning", "city", 2, 8410, False, birds_morning, "silent"),
    ("clock_tick", "city", 1, 8420, True, clock_tick, "stand-in sail_stopwatch (the clock_room tone's loop)"),
    ("radio_wall", "city", 1, 8430, True, radio_wall, "new: a radio heard behind a wall (the flats' tone)"),
    ("bees_hive", "animals", 1, 8440, True, bees, "silent (no pool; sound points have no reader yet)"),
    ("frogs_reed", "animals", 1, 8450, True, frogs, "silent (no pool; sound points have no reader yet)"),
]


def render(entry, k):
    sid, group, takes, seed0, loop, fn, _ = entry
    seed = seed0 + k + 1
    x = fn(np.random.default_rng(seed), k)
    return x, seed


def measure(x, loop, sparse=False):
    """Peak and RMS (dBFS), the active RMS (over the 50 ms windows within 20 dB of the loudest), DC, and the faults."""
    n = len(x)
    peak = float(np.max(np.abs(x)))
    rms = float(np.sqrt(np.mean(x ** 2)))
    w = N(0.05)
    k = n // w
    r = np.sqrt(np.mean(x[:k * w].reshape(k, w) ** 2, 1))
    act = float(np.sqrt(np.mean(r[r > r.max() * 0.1] ** 2)))
    db = lambda v: round(20 * math.log10(v + 1e-12), 2)  # noqa: E731
    out = {"peak_db": db(peak), "rms_db": db(rms), "active_rms_db": db(act), "dc": round(float(abs(np.mean(x))), 5)}
    faults = []
    if not np.all(np.isfinite(x)):
        faults.append("nan")
    if peak > 0.97:
        faults.append("clip (peak %.2f)" % peak)
    if out["dc"] > 2e-3:
        faults.append("DC %.4f" % out["dc"])
    if loop:
        d = np.abs(np.diff(x))
        typ = float(np.percentile(d, 99.9)) + 1e-9
        seam = float(abs(x[0] - x[-1]))
        out["seam"] = round(seam / typ, 3)
        if seam > typ * 1.5:
            faults.append("seam jump %.4f > %.4f" % (seam, typ))
        # the level across the seam (100 ms each side) against the level steps everywhere else
        h = N(0.1)
        rr = np.sqrt(np.convolve(np.concatenate([x[-h:], x, x[:h]]) ** 2, np.ones(h) / h, mode="valid"))
        lv = 20 * np.log10(rr + 1e-9)
        steps = np.abs(lv[h:] - lv[:-h])
        seam_step = float(abs(lv[h] - lv[0]))
        if seam_step > np.percentile(steps, 99) + 0.5:
            faults.append("seam level step %.1f dB" % seam_step)
        if sparse:
            if not ONESHOT_PEAK[0] <= out["peak_db"] <= ONESHOT_PEAK[1]:
                faults.append("sparse loop peak %.1f outside %s" % (out["peak_db"], ONESHOT_PEAK))
        elif not LOOP_RMS[0] <= out["rms_db"] <= LOOP_RMS[1]:
            faults.append("loop RMS %.1f outside %s" % (out["rms_db"], LOOP_RMS))
    else:
        if abs(x[0]) > 1e-3 or abs(x[-1]) > 1e-3:
            faults.append("edge click (%.4f, %.4f)" % (x[0], x[-1]))
        if not ONESHOT_PEAK[0] <= out["peak_db"] <= ONESHOT_PEAK[1]:
            faults.append("one-shot peak %.1f outside %s" % (out["peak_db"], ONESHOT_PEAK))
        if out["active_rms_db"] < -42:
            faults.append("too quiet (active RMS %.1f)" % out["active_rms_db"])
    return out, faults


def write(entry, k, x, seed):
    sid, group, takes, seed0, loop, fn, why = entry
    out = os.path.join(SFX, group)
    os.makedirs(out, exist_ok=True)
    name = "%s_%02d" % (sid, k + 1)
    path = os.path.join(out, name + ".wav")
    write_pcm16(path, x, RATE)
    with open(path, "rb") as f:
        sha = hashlib.sha256(f.read()).hexdigest()
    levels, faults = measure(read(path), loop, sid in SPARSE_LOOPS)
    side = {"id": sid, "kind": "sfx", "file": "audio/sfx/%s/%s.wav" % (group, name), "generator": GEN, "recipe": fn.__name__,
            "seed": seed, "seconds": round(len(x) / RATE, 3), "sha256": sha, "loop": loop, "levels": levels, "replaces": why,
            "license": "Procedural (%s); released by the project under CC BY 4.0." % GEN}
    with open(path[:-4] + ".json", "w", encoding="utf-8") as f:
        json.dump(side, f, indent=1)
        f.write("\n")
    rel = os.path.relpath(path, ROOT) if path.startswith(ROOT + os.sep) else path
    print("%-44s %5.2f s  %s  peak %6.1f  rms %6.1f%s" % (rel, len(x) / RATE, "loop" if loop else "    ", levels["peak_db"],
                                                       levels["rms_db"], ("  FAULT " + "; ".join(faults)) if faults else ""))
    return faults


def read(path):
    with wave.open(path) as w:
        return np.frombuffer(w.readframes(w.getnframes()), "<i2").astype(np.float64) / 32767.0


def check(only=None):
    bad = 0
    for e in REG:
        if only and e[0] not in only:
            continue
        for k in range(e[2]):
            path = os.path.join(SFX, e[1], "%s_%02d.wav" % (e[0], k + 1))
            if not os.path.exists(path):
                print("MISSING", path)
                bad += 1
                continue
            with open(path, "rb") as f:
                head = f.read(64)
            if head.startswith(b"version https://git-lfs"):
                print("LFS pointer (git lfs pull first):", path)
                continue
            levels, faults = measure(read(path), e[4], e[0] in SPARSE_LOOPS)
            side = json.load(open(path[:-4] + ".json", encoding="utf-8"))
            with open(path, "rb") as f:
                if hashlib.sha256(f.read()).hexdigest() != side.get("sha256"):
                    faults.append("sha256 differs from the sidecar")
            if faults:
                bad += 1
                print("FAULT %s: %s" % (os.path.relpath(path, ROOT), "; ".join(faults)))
    print("checked: %s" % ("%d fault(s)" % bad if bad else "all clean"))
    return bad


def main():
    global SFX
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", default=SFX, help="the audio/sfx folder to write into (default: the repo's); /tmp to listen first")
    ap.add_argument("--only", nargs="*", help="these ids only")
    ap.add_argument("--check", action="store_true", help="only check the written files")
    ap.add_argument("--list", action="store_true", help="print the ids, takes, groups and what each replaces")
    a = ap.parse_args()
    SFX = os.path.abspath(a.out)
    if a.list:
        for sid, group, takes, seed0, loop, fn, why in REG:
            print("%-16s %-8s %d %s  %s" % (sid, group, takes, "loop" if loop else "    ", why))
        return 0
    if a.check:
        return 1 if check(a.only) else 0
    faults = 0
    for e in REG:
        if a.only and e[0] not in a.only:
            continue
        for k in range(e[2]):
            x, seed = render(e, k)
            faults += bool(write(e, k, x, seed))
    print("written: %s" % ("%d fault(s)" % faults if faults else "all clean"))
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main())
