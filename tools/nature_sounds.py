"""Makes the gentle nature and music sounds the game names but has no take of (docs/sound_backlog.md), procedurally:
numpy only, pinned seeds (the same bytes every run), nothing paid.

  audio/sfx/nature/bees_hive_0N.wav      (loop, 2) a hive's hum in an orchard: many wings a hair apart, a few bees passing
  audio/sfx/nature/frogs_reed_0N.wav     (loop, 2) marsh frogs in the reeds at night: croaking trains over a soft hush
  audio/sfx/nature/leaves_rustle_0N.wav  (3) dry leaves raked: a rake's long strokes through a heap, the leaves settling
  audio/sfx/city/choir_hum_0N.wav        (loop, 2) a small choir humming a slow chord progression on "mm"
  audio/sfx/city/piano_chord_0N.wav      (3) an upright's chord struck and let ring (the instruments' synth: stretched
                                         partials, a second string a hair sharp, two-stage decay, a felt hammer's thump)
  audio/sfx/city/birds_morning_0N.wav    (loop, 2) a yard's morning: a robin-like warble, a tit's two notes, sparrows'
                                         chirps, far and near, over a quiet air

Loops are seamless by construction (circular filtering, events wrapped round the end). Mono, 48 kHz.
Each wav gets a .json sidecar (generator, seed, sha256, loop).

    python3 tools/nature_sounds.py [--out DIR]
then unreal/scripts/import_audio.py with IMPORT_ONLY=audio/sfx/nature/ and IMPORT_ONLY=audio/sfx/city/ (docs/sound_backlog.md):
/Game/Audio/Nature/S_<id>_<nn> (the pools bees_hive, frogs_reed, leaves_rustle in ULyudSoundscapeSubsystem::LoadSounds) and
/Game/Audio/City/S_<id>_<nn> (choir_hum, piano_chord, birds_morning: City pools already).
The wavs are not committed until Dima has listened (LFS: finished assets only). Released under CC BY 4.0 with the project's assets.
"""
import argparse
import hashlib
import json
import os

import numpy as np

from food_sounds import write_pcm16  # the repo's shared 16-bit writer

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
RATE = 48000


def band(x, lo, hi):
    """Keeps lo..hi Hz (circular FFT mask with soft edges: a loop stays a loop)."""
    n = len(x)
    f = np.fft.rfftfreq(n, 1.0 / RATE)
    m = np.clip((f - lo * 0.7) / (lo * 0.3 + 1e-9), 0, 1) if lo > 0 else np.ones_like(f)
    m *= np.clip((hi * 1.3 - f) / (hi * 0.3), 0, 1)
    return np.fft.irfft(np.fft.rfft(x) * m, n)


def slow(rng, n, hz):
    w = band(rng.standard_normal(n), 0.0, hz)
    return w / (np.std(w) + 1e-9)


def place(x, at, ev, wrap=True):
    n = len(x)
    idx = at + np.arange(len(ev))
    if wrap:
        np.add.at(x, idx % n, ev)
    else:
        keep = idx < n
        x[idx[keep]] += ev[keep]


def level(x, rms_db, drive=2.0):
    x = x - np.mean(x)
    x = x / (np.sqrt(np.mean(x ** 2)) + 1e-9) * 10 ** (rms_db / 20.0)
    return np.tanh(x * drive) / drive


def one_shot(x, peak_db=-4.0):
    """A one-shot by peak; a short fade in and a fade out so nothing clicks."""
    x = x - np.mean(x)
    n = len(x)
    x[: int(0.003 * RATE)] *= np.linspace(0, 1, int(0.003 * RATE))
    fo = int(0.08 * RATE)
    x[n - fo:] *= np.linspace(1, 0, fo)
    return x / (np.max(np.abs(x)) + 1e-9) * 10 ** (peak_db / 20.0)


def tone(freq, n, phase=0.0):
    """A sine whose frequency may vary per sample (array) or be fixed."""
    f = np.broadcast_to(np.asarray(freq, float), (n,))
    return np.sin(2 * np.pi * np.cumsum(f) / RATE + phase)


# ---- bees: a hive's hum
def bees(rng, secs=6.0):
    n = int(secs * RATE)
    t = np.arange(n) / RATE
    x = np.zeros(n)
    # the hive: many wings near 220-250 Hz, each a buzz (a sawtooth-ish harmonic stack) wandering a little
    for _ in range(24):
        f0 = rng.uniform(205, 260)
        wob = f0 * (1 + 0.012 * slow(rng, n, 1.5))
        ph = 2 * np.pi * np.cumsum(wob) / RATE + rng.uniform(0, 6.28)
        v = sum(np.sin(k * ph) / k ** 1.3 for k in range(1, 9))
        x += v * (0.6 + 0.4 * np.clip(1 + 0.4 * slow(rng, n, 0.8), 0, 2))
    x = band(x, 120, 3500)
    # a few bees passing near: one louder buzz swelling and fading (Doppler-ish pitch slide)
    for _ in range(int(rng.integers(2, 4))):
        ln = int(rng.uniform(1.2, 2.2) * RATE)
        tt = np.arange(ln) / ln
        f = rng.uniform(230, 290) * (1.04 - 0.08 * tt)
        ph = 2 * np.pi * np.cumsum(f) / RATE
        ev = sum(np.sin(k * ph) / k ** 1.1 for k in range(1, 12)) * np.sin(np.pi * tt) ** 2
        place(x, int(rng.integers(0, n)), ev * np.std(x) * 0.25)
    air = band(rng.standard_normal(n), 300, 6000) * 0.15 * np.std(x)
    _ = t
    return level(x + air, -26.0)


# ---- frogs: marsh frogs in the reeds at night
def frogs(rng, secs=8.0):
    n = int(secs * RATE)
    x = np.zeros(n)
    voices = [(rng.uniform(380, 700), rng.uniform(9, 16), rng.uniform(0.5, 1.0)) for _ in range(5)]
    for f0, pulse, loud in voices:
        t = rng.uniform(0, 1.5)
        while t < secs:
            # a croak train: a few pulses (the "kre-kre-kre"), each a nasal tone burst
            k = int(rng.integers(3, 9))
            for i in range(k):
                ln = int(rng.uniform(0.035, 0.06) * RATE)
                tt = np.arange(ln) / RATE
                f = f0 * (1 + 0.15 * tt / tt[-1]) * rng.uniform(0.97, 1.03)
                ph = 2 * np.pi * np.cumsum(f) / RATE
                ev = sum(np.sin(h * ph) * (0.7 ** h) for h in range(1, 7))
                ev *= np.sin(np.pi * np.arange(ln) / ln) ** 1.5
                place(x, int((t + i / pulse) * RATE), ev * loud * (0.7 + 0.3 * np.sin(np.pi * (i + 0.5) / k)))
            t += k / pulse + rng.exponential(1.6) + 0.4
    x = band(x, 200, 5000)
    hush = band(rng.standard_normal(n), 80, 2500) * 0.08 * np.std(x)
    # crickets far behind, very soft
    cr = tone(4300 + 40 * slow(rng, n, 0.3), n) * (0.5 + 0.5 * np.sign(np.sin(2 * np.pi * np.arange(n) / RATE * 4.0))) * 0.04 * np.std(x)
    return level(x + hush + cr, -25.0)


# ---- leaves: a rake through dry leaves
def leaves(rng):
    secs = rng.uniform(2.4, 3.2)
    n = int(secs * RATE)
    x = np.zeros(n)
    t = 0.15
    while t < secs - 0.6:
        ln = int(rng.uniform(0.45, 0.75) * RATE)
        env = np.sin(np.pi * np.arange(ln) / ln) ** 0.8
        # crisp crackle: dense tiny clicks of dry leaf on leaf, through a mid-high band
        cr = (rng.random(ln) < 0.06) * rng.standard_normal(ln)
        cr = band(np.concatenate([cr, np.zeros(2048)]), 1200, 9000)[:ln]
        hiss = band(np.concatenate([rng.standard_normal(ln), np.zeros(2048)]), 500, 7000)[:ln] * 0.35
        scrape = band(np.concatenate([rng.standard_normal(ln), np.zeros(2048)]), 150, 900)[:ln] * 0.25  # the tines on the ground
        place(x, int(t * RATE), (cr / (np.std(cr) + 1e-9) + hiss / (np.std(hiss) + 1e-9) * 0.5
                                 + scrape / (np.std(scrape) + 1e-9) * 0.3) * env * rng.uniform(0.7, 1.0), wrap=False)
        t += ln / RATE + rng.uniform(0.12, 0.3)
    # the heap settling: a few sparse crackles after
    for _ in range(14):
        at = int(rng.uniform(secs - 0.6, secs - 0.15) * RATE)
        ln = int(0.01 * RATE)
        place(x, at, rng.standard_normal(ln) * np.exp(-np.arange(ln) / 80) * 0.6, wrap=False)
    return one_shot(band(x, 120, 12000), -6.0)


# ---- choir: a small choir humming
CHOIR_PROGS = [
    [[48, 55, 64, 67], [45, 57, 64, 69], [41, 57, 65, 69], [43, 55, 62, 67]],   # C  Am  F  G
    [[50, 57, 65, 69], [46, 58, 65, 70], [43, 58, 62, 67], [45, 57, 64, 69]],   # Dm Bb Gm A
]


def choir(rng, prog, secs=12.0):
    n = int(secs * RATE)
    x = np.zeros(n)
    seg = n // len(prog)
    t = np.arange(n) / RATE
    for vi in range(4):
        for singer in range(3):
            # each singer's pitch: the chord's note, the glide between chords, a slow vibrato, a few cents off the others
            hz = np.zeros(n)
            for ci, chord in enumerate(prog):
                hz[ci * seg:(ci + 1) * seg] = 440.0 * 2 ** ((chord[vi] - 69) / 12.0)
            hz[len(prog) * seg:] = hz[len(prog) * seg - 1]
            # glide: smooth the steps (circular), so each chord change is sung, not switched
            k = int(0.12 * RATE)
            hz = np.real(np.fft.ifft(np.fft.fft(hz) * np.fft.fft(np.r_[np.ones(k) / k, np.zeros(n - k)])))
            hz *= 2 ** (rng.uniform(-8, 8) / 1200.0) * (1 + 0.004 * np.sin(2 * np.pi * rng.uniform(4.6, 5.6) * t + rng.uniform(0, 6.28)))
            ph = 2 * np.pi * np.cumsum(hz) / RATE
            # a hum through closed lips: a strong fundamental, few soft harmonics
            v = np.sin(ph) + 0.35 * np.sin(2 * ph) + 0.12 * np.sin(3 * ph) + 0.05 * np.sin(4 * ph)
            amp = 0.8 + 0.2 * np.clip(slow(rng, n, 0.4), -2, 2) * 0.5
            x += v * amp * (1.0 if vi in (0, 3) else 0.8)
    # breath between phrases: a soft swell per chord
    sw = np.ones(n)
    for ci in range(len(prog)):
        a = ci * seg
        sw[a:a + seg] = 0.75 + 0.25 * np.sin(np.pi * np.arange(seg) / seg)
    x *= sw
    x = band(x, 70, 4000) + band(rng.standard_normal(n), 200, 3000) * 0.004 * np.std(x)
    # a little room: three soft circular echoes
    for d, g in ((0.031, 0.25), (0.053, 0.18), (0.089, 0.12)):
        x = x + g * np.roll(x, int(d * RATE))
    return level(x, -24.0, 1.5)


# ---- piano: the instruments' synth, struck once and let ring
def piano_note(midi, vel, n):
    f = 440.0 * 2 ** ((midi - 69) / 12.0)
    b = 0.00008 * (f / 261.6)
    ring = min(9.0, max(0.9, 7.0 * (261.6 / f) ** 0.65))
    bright = 0.55 + 0.45 * vel
    t = np.arange(n) / RATE
    out = np.zeros(n)
    for k in range(1, 15):
        hz = k * f * np.sqrt(1 + b * k * k)
        if hz > RATE * 0.42:
            break
        amp = bright ** (k - 1) / k ** 0.9 * (1.0 if k == 1 else 0.8)
        env = 0.65 * np.exp(-t / (ring * 0.12 / (1 + 0.5 * (k - 1)))) + 0.35 * np.exp(-t / (ring / (1 + 0.35 * (k - 1))))
        out += amp * env * np.sin(2 * np.pi * hz * t)
        if k <= 3:   # the second string, a hair sharp: the slow beat
            out += 0.7 * amp * env * np.sin(2 * np.pi * hz * 2 ** ((0.9 + 0.3 * k) / 1200.0) * t + 0.3)
    return out * vel


PIANO_CHORDS = [[48, 55, 60, 64, 67], [45, 52, 57, 60, 64], [41, 53, 57, 60, 65]]   # C major, A minor, F major


def piano(rng, chord):
    n = int(4.5 * RATE)
    x = np.zeros(n)
    for i, m in enumerate(chord):
        lag = int(rng.uniform(0, 0.012) * RATE)   # the fingers never land quite together
        v = rng.uniform(0.55, 0.75) * (1.1 if i == len(chord) - 1 else 1.0)
        x[lag:] += piano_note(m, v, n - lag)
    # the hammer's felt thump and the case
    th = band(np.r_[rng.standard_normal(int(0.03 * RATE)) * np.exp(-np.arange(int(0.03 * RATE)) / (0.006 * RATE)), np.zeros(n - int(0.03 * RATE))], 60, 900)
    x += th / (np.max(np.abs(th)) + 1e-9) * 0.25 * np.max(np.abs(x))
    # the damper falls near the end
    fall = int(3.8 * RATE)
    x[fall:] *= np.exp(-np.arange(n - fall) / (0.12 * RATE))
    # a small room
    for d, g in ((0.023, 0.18), (0.041, 0.12), (0.067, 0.08)):
        x[int(d * RATE):] += g * x[: n - int(d * RATE)]
    return one_shot(x, -5.0)


# ---- morning birds
def warble(rng):
    """A robin-like phrase: quick thin notes gliding up and down."""
    parts = []
    for _ in range(int(rng.integers(5, 10))):
        ln = int(rng.uniform(0.04, 0.12) * RATE)
        tt = np.linspace(0, 1, ln)
        f = rng.uniform(2600, 6200) * (1 + rng.uniform(-0.25, 0.25) * tt)
        ev = tone(f + 150 * np.sin(2 * np.pi * rng.uniform(20, 60) * tt * ln / RATE), ln) * np.sin(np.pi * tt) ** 1.2
        parts += [ev, np.zeros(int(rng.uniform(0.01, 0.05) * RATE))]
    return np.concatenate(parts)


def tit(rng):
    """A great tit's "tea-cher tea-cher": two notes, high then lower, repeated."""
    hi, lo = rng.uniform(5200, 6200), rng.uniform(3600, 4300)
    parts = []
    for _ in range(int(rng.integers(2, 4))):
        for f, d in ((hi, 0.08), (lo, 0.11)):
            ln = int(d * RATE)
            tt = np.linspace(0, 1, ln)
            parts += [tone(f * (1 - 0.06 * tt), ln) * np.sin(np.pi * tt) ** 0.8, np.zeros(int(0.03 * RATE))]
        parts.append(np.zeros(int(0.06 * RATE)))
    return np.concatenate(parts)


def chirp(rng):
    """A sparrow's chirp: a short down-swept harmonic note."""
    ln = int(rng.uniform(0.05, 0.09) * RATE)
    tt = np.linspace(0, 1, ln)
    f = rng.uniform(3200, 4200) * (1.15 - 0.35 * tt)
    ph = 2 * np.pi * np.cumsum(f) / RATE
    return (np.sin(ph) + 0.4 * np.sin(2 * ph)) * np.sin(np.pi * tt) ** 0.7


def birds(rng, secs=10.0):
    n = int(secs * RATE)
    x = np.zeros(n)
    t = rng.uniform(0, 0.5)
    while t < secs:
        kind = rng.random()
        if kind < 0.3:
            ev, d = warble(rng), rng.uniform(0.25, 0.9)
        elif kind < 0.5:
            ev, d = tit(rng), rng.uniform(0.3, 1.0)
        else:
            k = int(rng.integers(1, 4))
            ev = np.concatenate([np.r_[chirp(rng), np.zeros(int(rng.uniform(0.06, 0.15) * RATE))] for _ in range(k)])
            d = rng.uniform(0.2, 1.0)
        far = rng.random() < 0.45
        if far:   # a far bird: softer and duller
            ev = band(np.r_[ev, np.zeros(2048)], 1500, 5000)[: len(ev)] * 0.3
        place(x, int(t * RATE), ev * d)
        t += len(ev) / RATE + rng.exponential(0.5) + 0.1
    x = band(x, 1200, 11000)
    air = band(rng.standard_normal(n), 60, 1500) * (1 + 0.2 * slow(rng, n, 0.3))
    x = x / (np.std(x) + 1e-9) + air / (np.std(air) + 1e-9) * 0.18
    return level(x, -27.0)


def seam_error(x):
    d = np.abs(np.diff(x))
    return float(abs(x[0] - x[-1]) / (np.percentile(d, 99) + 1e-9))


def write(out_root, group, name, x, seed, loop):
    folder = os.path.join(out_root, group)
    os.makedirs(folder, exist_ok=True)
    path = os.path.join(folder, name + ".wav")
    write_pcm16(path, x, RATE)
    sha = hashlib.sha256(open(path, "rb").read()).hexdigest()
    side = {"id": name.rsplit("_", 1)[0], "kind": "sfx", "file": "audio/sfx/%s/%s.wav" % (group, name),
            "generator": "tools/nature_sounds.py", "seed": seed, "seconds": round(len(x) / RATE, 3), "sha256": sha,
            "loop": loop, "license": "Procedural (tools/nature_sounds.py); released by the project under CC BY 4.0."}
    with open(path[:-4] + ".json", "w", encoding="utf-8") as f:
        json.dump(side, f, indent=1)
        f.write("\n")
    pk = np.max(np.abs(x))
    print("%s/%s  %.2f s  rms %.1f dBFS  peak %.1f dBFS%s" % (
        group, name, len(x) / RATE, 20 * np.log10(np.sqrt(np.mean(x ** 2)) + 1e-9), 20 * np.log10(pk + 1e-9),
        "  seam %.2f" % seam_error(x) if loop else ""))
    assert pk < 1.0, name + " clips"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(ROOT, "audio", "sfx"), help="where the <group>/ folders go (listen first)")
    out = ap.parse_args().out
    for i in range(2):
        s = 8101 + i
        write(out, "nature", "bees_hive_%02d" % (i + 1), bees(np.random.default_rng(s)), s, True)
    for i in range(2):
        s = 8201 + i
        write(out, "nature", "frogs_reed_%02d" % (i + 1), frogs(np.random.default_rng(s)), s, True)
    for i in range(3):
        s = 8301 + i
        write(out, "nature", "leaves_rustle_%02d" % (i + 1), leaves(np.random.default_rng(s)), s, False)
    for i in range(2):
        s = 8401 + i
        write(out, "city", "choir_hum_%02d" % (i + 1), choir(np.random.default_rng(s), CHOIR_PROGS[i]), s, True)
    for i in range(3):
        s = 8501 + i
        write(out, "city", "piano_chord_%02d" % (i + 1), piano(np.random.default_rng(s), PIANO_CHORDS[i]), s, False)
    for i in range(2):
        s = 8601 + i
        write(out, "city", "birds_morning_%02d" % (i + 1), birds(np.random.default_rng(s)), s, True)


if __name__ == "__main__":
    main()
