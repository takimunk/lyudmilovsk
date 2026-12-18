"""Makes seven of the town's silent act sounds procedurally (numpy only, seeded: the same bytes every run), the gym's,
the games room's, the workbench's, the easel's and the pool's (docs/sound_backlog.md section 1 and 4):

  audio/sfx/city/bag_punch_01..03.wav        a heavy leather bag taking a punch (a slap, the thud of the fill, the chain)
  audio/sfx/city/weights_clank_01..03.wav    iron plates knocking on a barbell set down on its rack
  audio/sfx/city/foosball_rattle_01..03.wav  rods spun, the ball cracking off plastic men and into the goal
  audio/sfx/city/plane_wood_01..03.wav       a hand plane shaving a board: a long curling hiss, the iron's chatter
  audio/sfx/city/brush_strokes_01..03.wav    a soft brush laying paint on canvas, two or three strokes
  audio/sfx/city/pool_splash_01..03.wav      a swimmer going into an indoor pool, the hall's echo
  audio/sfx/city/footsteps_run_01..03.wav    trainers running a few strides on a gym floor (a cinder track for 03)

    python3 tools/acts_sounds.py                 # into audio/sfx/city (same bytes every run)
    python3 tools/acts_sounds.py --out /tmp/snd  # into /tmp/snd/city/ to listen first
then on the Mac unreal/scripts/import_audio.py with IMPORT_ONLY=audio/sfx/city/ (/Game/Audio/City/S_<id>_<nn>; the
pools are the "City" rows of LyudSoundscape.cpp; docs/sound_backlog.md has the Mac commands). Each wav gets a .json sidecar (generator, seed, sha256, loop).
Released under CC BY 4.0 with the project's assets. The wavs are made, listened to and committed on the Mac (LFS, once
Dima approves), not from the cloud: the cloud commits only this recipe.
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
GROUP = "city"   # the ids are pooled as City (LyudSoundscape.cpp), like audio/sounds.json's prompts for them


def secs(n):
    return np.arange(n) / RATE


def modes(n, spec, rng):
    """A struck body: damped sines (freq Hz, gain, decay s), each with a random phase and a hair of detune."""
    t = secs(n)
    return sum(g * np.sin(2 * np.pi * f * (1 + rng.uniform(-0.004, 0.004)) * t + rng.random() * 6.28) * np.exp(-t / d)
               for f, g, d in spec)


def burst(rng, n, lo, hi, attack, decay):
    t = secs(n)
    return band(rng.standard_normal(n), lo, hi) * np.minimum(1.0, t / max(attack, 1e-4)) * np.exp(-t / decay)


def place(x, seg, at, gain=1.0):
    a = int(at * RATE)
    if a >= len(x):
        return
    m = min(len(seg), len(x) - a)
    x[a:a + m] += seg[:m] * gain


def room(x, size, wet, top):
    """A plain room: a few dulled, spread echoes (size: the first one's delay in s)."""
    y = x.copy()
    dry = band(x, 60, top)
    for k, (d, g) in enumerate(((1.0, 0.5), (1.37, 0.38), (1.83, 0.3), (2.51, 0.22), (3.3, 0.15), (4.4, 0.1))):
        s = int(size * d * RATE)
        if s < len(x):
            y[s:] += dry[:len(x) - s] * g * wet
    return y


# --- the gym ---

def bag_punch(rng, hard):
    n = int(1.6 * RATE)
    x = np.zeros(n)
    m = int(0.5 * RATE)
    # the glove's leather slap on leather, then the fill's deep, dead thud
    slap = burst(rng, m, 600, 5000, 0.0004, 0.008) * 0.9
    thud = np.sin(2 * np.pi * (70 + 50 * np.exp(-secs(m) / 0.02)) * secs(m)) * np.exp(-secs(m) / 0.07)
    thud += burst(rng, m, 60, 400, 0.001, 0.05) * 0.8
    place(x, slap + thud * (1.3 if hard else 1.0), 0.03)
    # the bag swinging: its chain and the hook jingle a moment later, small and bright
    for k in range(5 if hard else 3):
        at = 0.12 + k * rng.uniform(0.04, 0.09) + rng.random() * 0.02
        c = modes(int(0.25 * RATE), ((2400 * rng.uniform(0.9, 1.1), 1.0, 0.04), (3900, 0.6, 0.03), (6100, 0.3, 0.02)), rng)
        place(x, c, at, 0.10 * (0.7 ** k))
    # the creak of the ceiling hook on the swing back
    cr = burst(rng, int(0.3 * RATE), 300, 1100, 0.05, 0.08)
    place(x, cr * (1 + 0.6 * np.sin(2 * np.pi * 37 * secs(len(cr)))), 0.45, 0.06)
    return fade(norm(room(x, 0.045, 0.25, 3000), -3.0))


def plate_knock(rng, n, f0, amp):
    """Two cast-iron plates knocking: a dull clank, a few inharmonic rings that die fast (the plates damp each other)."""
    spec = [(f0, 1.0, 0.18), (f0 * 2.32, 0.7, 0.11), (f0 * 3.9, 0.45, 0.07), (f0 * 5.6, 0.3, 0.04), (f0 * 7.1, 0.2, 0.03)]
    return (modes(n, spec, rng) + burst(rng, n, 800, 7000, 0.0003, 0.006) * 0.8) * amp


def weights_clank(rng, kind):
    n = int(2.0 * RATE)
    x = np.zeros(n)
    m = int(0.8 * RATE)
    if kind == 0:     # the bar set down on its rack: steel on steel, the plates clank and settle
        place(x, modes(m, ((520, 1, 0.5), (1430, 0.6, 0.35), (2780, 0.4, 0.2), (4300, 0.2, 0.1)), rng)
              + burst(rng, m, 1500, 9000, 0.0002, 0.004), 0.04, 0.8)
        for k, at in enumerate((0.05, 0.11, 0.2, 0.33)):
            place(x, plate_knock(rng, m, rng.uniform(260, 340), 0.9 * 0.6 ** k), at)
    elif kind == 1:   # a plate slid onto the bar and knocked home
        sc = band(rng.standard_normal(int(0.35 * RATE)), 1800, 7000) * np.linspace(0.2, 1.0, int(0.35 * RATE))
        place(x, sc, 0.02, 0.12)
        place(x, plate_knock(rng, m, 280, 1.0), 0.38)
        place(x, plate_knock(rng, m, 300, 0.35), 0.47)
    else:             # dumbbells put down on the rubber floor, a muffled pair
        for at, f in ((0.03, 230), (0.09, 250)):
            seg = plate_knock(rng, m, f, 0.6)
            seg = band(seg, 60, 2500)
            seg += np.sin(2 * np.pi * 90 * secs(m)) * np.exp(-secs(m) / 0.05)
            place(x, seg, at)
    return fade(norm(room(x, 0.05, 0.3, 4000), -3.0))


def footsteps_run(rng, track):
    n = int(2.4 * RATE)
    x = np.zeros(n)
    m = int(0.25 * RATE)
    stride = rng.uniform(0.29, 0.33)
    at = 0.05
    k = 0
    while at < 2.2:
        g = 0.75 + 0.25 * rng.random()
        heel = burst(rng, m, 70, 600, 0.001, 0.02) * 1.0 + np.sin(2 * np.pi * 85 * secs(m)) * np.exp(-secs(m) / 0.025) * 0.6
        if track:   # cinder: a crunching scuff, grit spraying
            grit = sum(np.roll(burst(rng, m, 2000, 8000, 0.0002, 0.003), int(rng.uniform(0.0, 0.06) * RATE)) for _ in range(9))
            seg = heel * 0.6 + band(rng.standard_normal(m), 1200, 6000) * np.exp(-secs(m) / 0.04) * 0.4 + grit * 0.25
        else:       # a sprung wooden floor: the thump, the rubber sole's little squeak now and then
            seg = heel + burst(rng, m, 1500, 6000, 0.0005, 0.006) * 0.3
            if rng.random() < 0.35:
                sq = np.sin(2 * np.pi * (rng.uniform(1700, 2600) + 400 * secs(m)) * secs(m)) * np.exp(-secs(m) / 0.03)
                seg += np.roll(sq * np.minimum(1, secs(m) / 0.01), int(0.03 * RATE)) * 0.12
        place(x, seg, at + rng.uniform(-0.01, 0.01), g * (0.85 if k % 2 else 1.0))
        at += stride
        k += 1
    # the runner's breath under it all, two in, two out
    br = band(rng.standard_normal(n), 500, 3000) * (0.5 + 0.5 * np.sin(2 * np.pi * secs(n) / (stride * 2))) ** 3
    x += br * 0.03
    x *= np.minimum(1.0, secs(n) / 0.3) * np.minimum(1.0, (2.4 - secs(n)) / 0.4)    # passes by: in and away
    return fade(norm(room(x, 0.06 if not track else 0.0, 0.0 if track else 0.28, 3000), -4.0))


# --- the games room ---

def foosball_rattle(rng, goal):
    n = int(2.2 * RATE)
    x = np.zeros(n)
    m = int(0.3 * RATE)
    at = 0.05
    while at < (1.5 if goal else 1.9):
        kind = rng.random()
        if kind < 0.5:   # the cork ball cracked by a hard plastic man: a sharp tick with a hollow body
            seg = modes(m, ((rng.uniform(1600, 2100), 1.0, 0.012), (rng.uniform(3500, 4200), 0.5, 0.008)), rng)
            seg += burst(rng, m, 2000, 9000, 0.0002, 0.002) * 0.8
            place(x, seg, at, rng.uniform(0.6, 1.0))
        elif kind < 0.8:  # a rod spun: the men whirring round, their feet ticking the table, the rod clacking its bumper
            spin = np.zeros(int(0.3 * RATE))
            for j in range(int(rng.integers(4, 8))):
                place(spin, burst(rng, m, 900, 5000, 0.0002, 0.004), j * 0.035, 0.5 * 0.85 ** j)
            place(x, spin, at)
            place(x, modes(m, ((700, 1, 0.03), (1900, 0.4, 0.02)), rng) + burst(rng, m, 200, 3000, 0.0003, 0.01), at + 0.27, 0.5)
        else:            # the ball off the wooden side wall: duller
            place(x, modes(m, ((420, 1, 0.04), (1150, 0.5, 0.02)), rng) + burst(rng, m, 300, 3500, 0.0003, 0.006), at, 0.7)
        at += rng.uniform(0.08, 0.22)
    if goal:   # into the goal: the bang on the back plate, the ball rolling down the chute and dropping in the tray
        place(x, modes(m * 2, ((310, 1, 0.12), (820, 0.6, 0.06), (1500, 0.3, 0.04)), rng) + burst(rng, m * 2, 100, 4000, 0.0005, 0.02), 1.6, 1.2)
        roll = band(rng.standard_normal(int(0.35 * RATE)), 300, 2500) * np.hanning(int(0.35 * RATE))
        place(x, roll, 1.68, 0.25)
        place(x, modes(m, ((600, 1, 0.05), (1400, 0.4, 0.03)), rng), 2.03, 0.6)
    return fade(norm(room(x, 0.03, 0.2, 5000), -4.0))


# --- the workbench and the easel ---

def plane_wood(rng, strokes, pitch):
    n = int((strokes * 1.15 + 0.3) * RATE)
    x = np.zeros(n)
    for s in range(strokes):
        ln = rng.uniform(0.75, 0.95)
        m = int(ln * RATE)
        t = secs(m)
        # the shaving curling off: a hiss whose grain follows the fibres, brighter in the middle of the stroke
        shape = np.sin(np.pi * np.minimum(1.0, t / ln)) ** 0.6
        grain = 1 + 0.5 * np.sin(2 * np.pi * rng.uniform(18, 30) * t + rng.random() * 6) * rng.uniform(0.6, 1)
        hiss = band(rng.standard_normal(m), 1500 * pitch, 7500 * pitch) * shape * grain
        # the iron's chatter and the sole sliding: a low rough rumble
        chatter = band(rng.standard_normal(m), 120, 700) * shape * (1 + 0.8 * np.sin(2 * np.pi * rng.uniform(60, 90) * t))
        # the bench taking the push: a soft body resonance of the board
        body = band(rng.standard_normal(m), 180 * pitch, 400 * pitch) * shape * 0.5
        seg = hiss * 0.6 + chatter * 0.25 + body
        # the plane's toe catching at the start and the shaving breaking off at the end
        seg[:int(0.03 * RATE)] += burst(rng, int(0.03 * RATE), 400, 4000, 0.0005, 0.006) * 1.2
        place(seg, burst(rng, int(0.1 * RATE), 1500, 6000, 0.0005, 0.01), ln - 0.08, 0.6)
        place(x, seg, 0.05 + s * 1.15)
        # lifting it back: a light knock of the wood sole on the board
        place(x, modes(int(0.2 * RATE), ((330, 1, 0.03), (900, 0.4, 0.02)), rng), 0.05 + s * 1.15 + ln + 0.12, 0.3)
    return fade(norm(room(x, 0.035, 0.15, 3500), -5.0))


def brush_strokes(rng, strokes):
    n = int((strokes * 0.75 + 0.4) * RATE)
    x = np.zeros(n)
    at = 0.08
    for s in range(strokes):
        ln = rng.uniform(0.35, 0.6)
        m = int(ln * RATE)
        t = secs(m)
        # soft bristles dragging wet paint over a primed canvas: a gentle band of noise, a faint sticky crackle
        shape = np.sin(np.pi * t / ln) ** 1.5
        drag = band(rng.standard_normal(m), 900, 5500) * shape
        tack = np.zeros(m)
        for _ in range(int(ln * 60)):
            place(tack, burst(rng, int(0.01 * RATE), 3000, 9000, 0.0002, 0.0012), rng.random() * ln * 0.9, rng.uniform(0.1, 0.4))
        # the canvas a drum: its stretched cloth answering low
        drum = band(rng.standard_normal(m), 140, 320) * shape * 0.35
        place(x, drag * 0.5 + tack * shape * 0.5 + drum, at)
        at += ln + rng.uniform(0.15, 0.3)
    # dipping the brush at the end: a little tap on the jar's rim
    place(x, modes(int(0.3 * RATE), ((2900, 1, 0.06), (5200, 0.4, 0.04)), rng), min(at, n / RATE - 0.3), 0.12)
    return fade(norm(x, -9.0))


# --- the pool ---

def pool_splash(rng, kind):
    n = int(3.0 * RATE)
    x = np.zeros(n)
    m = int(1.6 * RATE)
    t = secs(m)
    if kind == 0:    # a dive: a crisp entry, the plume, the water falling back
        entry = burst(rng, m, 200, 9000, 0.002, 0.06) * 1.0
        plume = band(rng.standard_normal(m), 600, 8000) * np.minimum(1, t / 0.05) * np.exp(-t / 0.35) * 0.6
        place(x, entry + plume, 0.05)
    elif kind == 1:  # a jump: a heavy flat smack, a deep plunge, a lot of water raining back
        smack = burst(rng, m, 80, 6000, 0.0005, 0.03) * 1.3
        plunge = np.sin(2 * np.pi * (90 + 60 * np.exp(-t / 0.05)) * t) * np.exp(-t / 0.12) * 0.7
        rain = band(rng.standard_normal(m), 800, 9000) * np.minimum(1, t / 0.1) * np.exp(-t / 0.55) * 0.7
        place(x, smack + plunge + rain, 0.05)
    else:            # a swimmer slipping in from the edge, then a few strokes
        place(x, burst(rng, m, 300, 6000, 0.02, 0.15) * 0.6, 0.05)
        for k in range(4):
            s = band(rng.standard_normal(int(0.4 * RATE)), 400, 6000) * np.hanning(int(0.4 * RATE))
            place(x, s, 0.7 + k * 0.5, 0.35)
    # the droplets and bubbles: tiny rising chirps (a bubble's pitch climbs as it closes)
    for _ in range(80 if kind != 2 else 50):
        at = 0.1 + rng.random() ** 1.6 * 1.8
        ln = int(rng.uniform(0.006, 0.02) * RATE)
        f0 = rng.uniform(700, 3000)
        tt = secs(ln)
        chirp = np.sin(2 * np.pi * f0 * (1 + 4 * tt / (ln / RATE)) * tt) * np.exp(-tt / (ln / RATE / 3))
        place(x, chirp, at, rng.uniform(0.05, 0.25))
    # the tiled hall: a long, bright echo
    return fade(norm(room(x, 0.09, 0.55, 6000), -3.0), 0.002, 0.4)


def write(name, x, seed, loop=False):
    out = os.path.join(SFX, GROUP)
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, name + ".wav")
    write_pcm16(path, x, RATE)
    with open(path, "rb") as f:
        sha = hashlib.sha256(f.read()).hexdigest()
    side = {"id": name.rsplit("_", 1)[0], "kind": "sfx", "file": "audio/sfx/%s/%s.wav" % (GROUP, name), "generator": "tools/acts_sounds.py",
            "seed": seed, "seconds": round(len(x) / RATE, 3), "sha256": sha, "loop": loop,
            "license": "Procedural (tools/acts_sounds.py); released by the project under CC BY 4.0."}
    with open(path[:-4] + ".json", "w", encoding="utf-8") as f:
        json.dump(side, f, indent=1)
        f.write("\n")
    print("%s  %.2f s  peak %.2f  rms %.3f" % (os.path.relpath(path, ROOT) if path.startswith(ROOT + os.sep) else path,
                                              len(x) / RATE, np.max(np.abs(x)), np.sqrt(np.mean(x ** 2))))


# (file, seed, recipe): every variant pinned to its own seed
RECIPES = [
    ("bag_punch_01", 7301, lambda r: bag_punch(r, False)),
    ("bag_punch_02", 7302, lambda r: bag_punch(r, True)),
    ("bag_punch_03", 7303, lambda r: bag_punch(r, False)),
    ("weights_clank_01", 7311, lambda r: weights_clank(r, 0)),
    ("weights_clank_02", 7312, lambda r: weights_clank(r, 1)),
    ("weights_clank_03", 7313, lambda r: weights_clank(r, 2)),
    ("foosball_rattle_01", 7321, lambda r: foosball_rattle(r, False)),
    ("foosball_rattle_02", 7322, lambda r: foosball_rattle(r, True)),
    ("foosball_rattle_03", 7323, lambda r: foosball_rattle(r, False)),
    ("plane_wood_01", 7331, lambda r: plane_wood(r, 2, 1.0)),
    ("plane_wood_02", 7332, lambda r: plane_wood(r, 3, 0.85)),
    ("plane_wood_03", 7333, lambda r: plane_wood(r, 1, 1.15)),
    ("brush_strokes_01", 7341, lambda r: brush_strokes(r, 3)),
    ("brush_strokes_02", 7342, lambda r: brush_strokes(r, 2)),
    ("brush_strokes_03", 7343, lambda r: brush_strokes(r, 3)),
    ("pool_splash_01", 7351, lambda r: pool_splash(r, 0)),
    ("pool_splash_02", 7352, lambda r: pool_splash(r, 1)),
    ("pool_splash_03", 7353, lambda r: pool_splash(r, 2)),
    ("footsteps_run_01", 7361, lambda r: footsteps_run(r, False)),
    ("footsteps_run_02", 7362, lambda r: footsteps_run(r, False)),
    ("footsteps_run_03", 7363, lambda r: footsteps_run(r, True)),
]


def main():
    global SFX
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", default=SFX, help="the audio/sfx folder to write into (default: the repo's); /tmp to listen first")
    ap.add_argument("--only", default="", help="only the files whose name has this text (e.g. pool_splash)")
    a = ap.parse_args()
    SFX = os.path.abspath(a.out)
    for name, seed, make in RECIPES:
        if a.only in name:
            write(name, make(np.random.default_rng(seed)), seed)


if __name__ == "__main__":
    main()
