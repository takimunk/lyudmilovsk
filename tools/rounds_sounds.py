"""Makes the bicycle rounds' sounds procedurally (numpy only, seeded: the same files every run), docs/rounds.md:

  audio/sfx/rounds/door_bell_01..02.wav   a flat's electric doorbell as heard on the landing: the trembler's hammer
                                          buzzing on a small steel gong for about a second, then the gong ringing out,
                                          a little dulled by the door (01 a short press, 02 a longer one)
  audio/sfx/rounds/paper_land_01..03.wav  a folded newspaper landing on a doorstep: the flat slap, the weight's soft
                                          thump, the pages' rustle as it settles (01 on concrete, 02 on a rubber mat with
                                          a short slide, 03 a glancing hit on the door's lower panel, then the step)

    python3 tools/rounds_sounds.py                  # into audio/sfx/rounds (same bytes every run)
    python3 tools/rounds_sounds.py --out /tmp/snd   # into /tmp/snd/rounds/ to listen first
then on the Mac unreal/scripts/import_audio.py with IMPORT_ONLY=audio/sfx/rounds/ (/Game/Audio/Rounds/S_<id>_<nn>; the
pools door_bell and paper_land in LyudSoundscape.cpp; ULyudRounds plays them). Until then Content/City/sound_alias.json
gives them stand-ins. Each wav gets a .json sidecar (generator, seed, sha256, loop). Released under CC BY 4.0 with the
project's assets.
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


def door_bell(rng, press):
    """A trembler bell: the hammer strikes the gong ~24 times a second while the button is held (press s), each strike
    exciting the gong's inharmonic modes; the strikes jitter a little; when the button is let go the gong rings out."""
    secs = press + 1.4
    n = int(secs * RATE)
    t = np.arange(n) / RATE
    f0 = 2240.0 * (1 + rng.normal(0, 0.01))
    modes = ((1.0, 1.0, 0.35), (1.47, 0.55, 0.22), (2.09, 0.4, 0.14), (2.56, 0.25, 0.09), (3.38, 0.15, 0.05), (0.52, 0.18, 0.5))
    # the strikes: an impulse train with a slightly uneven rate (the armature's flutter)
    exc = np.zeros(n)
    at = 0.01
    while at < press:
        i = int(at * RATE)
        exc[i] += 0.8 + 0.2 * rng.random()
        at += 1.0 / (24.0 + rng.normal(0, 0.8))
    # each mode is a decaying resonator driven by the strikes (convolution with its impulse response)
    ir_n = int(1.2 * RATE)
    tt = np.arange(ir_n) / RATE
    x = np.zeros(n + ir_n)
    for r, g, d in modes:
        ir = g * np.sin(2 * np.pi * f0 * r * tt + rng.random() * 6.28) * np.exp(-tt / d)
        m = n + ir_n
        x += np.fft.irfft(np.fft.rfft(exc, m) * np.fft.rfft(ir, m), m)      # the convolution, by FFT
    x = x[:n]
    # the hammer's buzz on the armature and the contact's rattle while it is held
    held = (t < press).astype(float)
    buzz = band(rng.standard_normal(n), 300, 2500) * held * (0.5 + 0.5 * np.sin(2 * np.pi * 24.0 * t) ** 2) * 0.08
    x = x + buzz
    # heard through the door from the landing: the top dulled, a little of the hall's ring
    x = band(x, 180, 6500)
    tail = np.zeros(n)
    for delay, g in ((0.023, 0.22), (0.041, 0.14), (0.067, 0.08)):
        k = int(delay * RATE)
        tail[k:] += x[:-k] * g
    x = x + band(tail, 400, 4000)
    return fade(norm(x, -4.0), 0.001, 0.25)


def paper_land(rng, kind):
    """A folded paper landing: kind 0 concrete step, 1 rubber mat with a slide, 2 the door's panel first, then the step."""
    secs = 0.75
    n = int(secs * RATE)
    t = np.arange(n) / RATE
    x = np.zeros(n)

    def hit(at, slap_amp, thump_amp, thump_f, slap_lo, slap_hi):
        a = int(at * RATE)
        ln = n - a
        tt = np.arange(ln) / RATE
        # the flat slap: broadband, very short; the paper's weight: a soft low thump
        slap = band(rng.standard_normal(ln), slap_lo, slap_hi) * np.exp(-tt / 0.006) * slap_amp
        thump = np.sin(2 * np.pi * thump_f * tt * (1 - 0.25 * np.minimum(1, tt / 0.05))) * np.exp(-tt / 0.03) * thump_amp
        x[a:] += (slap + thump) * np.minimum(1, tt / 0.0004)

    start = 0.03 + 0.01 * rng.random()
    if kind == 0:
        hit(start, 1.0, 0.7, 120.0, 400, 9000)
    elif kind == 1:
        hit(start, 0.45, 0.9, 95.0, 250, 5000)          # the mat eats the slap
    else:
        hit(start, 0.6, 0.5, 210.0, 300, 6000)          # the door's panel: a hollow knock
        a = int(start * RATE)
        knock = np.sin(2 * np.pi * 180.0 * (t[a:] - t[a])) * np.exp(-(t[a:] - t[a]) / 0.05) * 0.35
        x[a:] += knock
        hit(start + 0.16 + 0.03 * rng.random(), 0.8, 0.6, 115.0, 400, 8000)
    # the pages: a rustle that fades as it settles (a scrape across the mat for kind 1)
    land = start + (0.18 if kind == 2 else 0.0)
    a = int(land * RATE)
    tt = np.arange(n - a) / RATE
    rustle_len = 0.32 if kind == 1 else 0.2
    grain = rng.standard_normal(n - a) * (0.6 + 0.4 * (rng.random(n - a) > 0.97))
    rustle = band(grain, 1500, 9000) * np.exp(-tt / rustle_len * 3.0) * (0.18 if kind != 1 else 0.28)
    x[a:] += rustle * np.minimum(1, tt / 0.01)
    if kind == 1:
        slide = band(rng.standard_normal(n - a), 600, 4000) * np.exp(-tt / 0.12) * np.minimum(1, tt / 0.03) * 0.12
        x[a:] += slide
    return fade(norm(x, -5.0), 0.001, 0.2)


def write(name, x, seed, loop=False):
    out = os.path.join(SFX, "rounds")
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, name + ".wav")
    write_pcm16(path, x, RATE)
    with open(path, "rb") as f:
        sha = hashlib.sha256(f.read()).hexdigest()
    side = {"id": name.rsplit("_", 1)[0], "kind": "sfx", "file": "audio/sfx/rounds/%s.wav" % name, "generator": "tools/rounds_sounds.py",
            "seed": seed, "seconds": round(len(x) / RATE, 3), "sha256": sha, "loop": loop,
            "license": "Procedural (tools/rounds_sounds.py); released by the project under CC BY 4.0."}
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
    write("door_bell_01", door_bell(np.random.default_rng(8101), 0.7), 8101)
    write("door_bell_02", door_bell(np.random.default_rng(8102), 1.3), 8102)
    for i in (1, 2, 3):
        write("paper_land_%02d" % i, paper_land(np.random.default_rng(8200 + i), i - 1), 8200 + i)


if __name__ == "__main__":
    main()
