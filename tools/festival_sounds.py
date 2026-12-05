"""Makes the festivals' sounds procedurally (numpy only, seeded: the same files every run), docs/festivals.md:

  audio/sfx/festival/firework_launch_01..02.wav   a mortar's thump and the shell's rising hiss
  audio/sfx/festival/firework_boom_01..03.wav     a shell bursting high over the sea: the crack, the boom, its echo off
                                                  the shore (03 with a crackling tail)
  audio/sfx/festival/bonfire_loop_01.wav          a beach bonfire: a low roar and popping logs, a seamless 10 s loop
  audio/sfx/festival/firecrackers_01..02.wav      a string of firecrackers going off: a fast ragged rattle of cracks (4-6 s)
  audio/sfx/festival/drums_loop_01.wav            festival drums (Lunar New Year, Holi): big drum, small drums, a cymbal, a
                                                  seamless 8-bar loop at 120 BPM
  audio/sfx/festival/bells_01.wav                 handbells ringing changes for the Christmas carols (12 s)
  audio/sfx/festival/crowd_loop_01.wav            a crowd talking on a square, nobody's words, a seamless 12 s loop
  audio/sfx/festival/cheer_01.wav                 a crowd cheering and clapping after the fireworks (5 s)

and the town's acts that a few lines of numpy make well enough (audio/sounds.json group "city", pools in LyudSoundscape.cpp):

  audio/sfx/city/pingpong_ball_01..03.wav         a table tennis rally, four hits, the last ball bouncing away (2.5 s)
  audio/sfx/city/chalk_01..03.wav                 chalk writing a word on a blackboard, the full stop tapped (2.5 s)
  audio/sfx/city/pencil_scratch_01..03.wav        a pencil writing a line in a notebook on a desk (3 s)
  audio/sfx/city/scissors_01..03.wav              three or four snips (2 s)
  audio/sfx/city/kettle_whistle_01..02.wav        a kettle coming to the boil, the whistle rising (5 s)
  audio/sfx/city/phone_dial_01..02.wav            a rotary dial: digits wound and whirring back, pulse clicks (3.5 s)
  audio/sfx/city/projector_whirr_01.wav           a film projector running: claw at 24 fps, shutter, motor, a seamless 6 s loop
  audio/sfx/city/music_box_01..02.wav             a music box, Brahms's Lullaby / "Twinkle, twinkle" (public domain),
                                                  slowing as the spring runs down (7 s)
  audio/sfx/city/sewing_rattle_01..03.wav         a sewing machine running a seam, speeding up and stopping (3.5 s)

    python3 tools/festival_sounds.py                    # all of it into audio/sfx (same bytes every run)
    python3 tools/festival_sounds.py --out /tmp/snd     # into /tmp/snd/<group>/ to listen before committing
    python3 tools/festival_sounds.py --only city        # one group
then unreal/scripts/import_audio.py with IMPORT_ONLY=festival (/Game/Audio/Festival/S_<id>_<nn>), and for the town's
IMPORT_ONLY=city (/Game/Audio/City/S_<id>_<nn>). Each wav gets a .json sidecar (generator, seed, sha256, loop). Released
under CC BY 4.0 with the project's assets.
"""
import argparse
import hashlib
import json
import os
import wave

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
SFX = os.path.join(ROOT, "audio", "sfx")
RATE = 48000


def band(x, lo, hi):
    """Keeps lo..hi Hz (FFT mask with soft edges)."""
    n = len(x)
    f = np.fft.rfftfreq(n, 1.0 / RATE)
    m = np.clip((f - lo * 0.7) / (lo * 0.3 + 1e-9), 0, 1) if lo > 0 else np.ones_like(f)
    m *= np.clip((hi * 1.3 - f) / (hi * 0.3), 0, 1)
    return np.fft.irfft(np.fft.rfft(x) * m, n)


def env(n, attack, decay):
    t = np.arange(n) / RATE
    return np.minimum(1.0, t / max(attack, 1e-4)) * np.exp(-t / decay)


def norm(x, peak_db):
    x = x - np.mean(x)
    return x / (np.max(np.abs(x)) + 1e-9) * 10 ** (peak_db / 20.0)


def fade(x, a=0.005, b=0.04):
    na, nb = int(a * RATE), int(b * RATE)
    x[:na] *= np.linspace(0, 1, na)
    x[-nb:] *= np.linspace(1, 0, nb)
    return x


def launch(rng):
    n = int(2.0 * RATE)
    t = np.arange(n) / RATE
    thump = np.sin(2 * np.pi * (55 + 40 * np.exp(-t / 0.03)) * t) * env(n, 0.002, 0.09)
    thump += band(rng.standard_normal(n), 80, 900) * env(n, 0.001, 0.04) * 0.6
    # the hiss rising as the shell climbs and goes away: noise in a narrow band sliding up, swelling then fading
    hiss = np.zeros(n)
    noise = rng.standard_normal(n)
    for k in range(8):
        a, b = int(n * k / 8), int(n * (k + 1) / 8)
        seg = np.zeros(n)
        seg[a:b] = noise[a:b]
        c = 1400 + 2200 * (k / 7.0)
        hiss += band(seg, c * 0.8, c * 1.25)
    shape = np.clip((t - 0.05) / 0.25, 0, 1) * np.exp(-np.maximum(t - 0.4, 0) / 0.55)
    x = thump * 1.0 + hiss * shape * 0.35
    return fade(norm(x, -4.0))


def boom(rng, crackle):
    n = int(3.6 * RATE)
    t = np.arange(n) / RATE
    crack = rng.standard_normal(n) * env(n, 0.0005, 0.025)
    low = band(rng.standard_normal(n), 25, 260) * env(n, 0.004, 0.55)
    thud = np.sin(2 * np.pi * (38 + 30 * np.exp(-t / 0.08)) * t) * env(n, 0.003, 0.7)
    x = crack * 0.7 + low * 1.4 + thud * 0.9
    # the echo off the shore and the cliff: late, duller copies
    dry = x.copy()
    for delay, gain, top in ((0.33, 0.45, 1800), (0.82, 0.3, 900), (1.45, 0.18, 500)):
        d = int(delay * RATE)
        x[d:] += band(dry, 20, top)[: n - d] * gain
    if crackle:
        # a glittering tail: hundreds of tiny pops scattered over a second and a half
        pops = np.zeros(n)
        for _ in range(420):
            at = int((0.35 + rng.random() ** 0.7 * 1.6) * RATE)
            ln = int(0.004 * RATE)
            if at + ln < n:
                pops[at:at + ln] += rng.standard_normal(ln) * np.exp(-np.arange(ln) / (0.0012 * RATE)) * (0.3 + rng.random())
        x += band(pops, 1500, 9000) * 0.5
    return fade(norm(x, -2.0), 0.0005, 0.3)


def bonfire(rng):
    secs = 10.5
    n = int(secs * RATE)
    roar = band(np.cumsum(rng.standard_normal(n)) * 0.02 + rng.standard_normal(n) * 0.3, 40, 700)
    flutter = 1.0 + 0.25 * band(rng.standard_normal(n), 0.2, 3.0) / 0.01
    roar *= np.clip(flutter, 0.4, 1.6)
    pops = np.zeros(n)
    for _ in range(int(secs * 9)):
        at = rng.integers(0, n - 4000)
        ln = int((0.003 + rng.random() * 0.02) * RATE)
        pops[at:at + ln] += rng.standard_normal(ln) * np.exp(-np.arange(ln) / (ln * 0.25)) * (0.2 + rng.random() ** 2 * 1.5)
    x = roar / (np.max(np.abs(roar)) + 1e-9) * 0.5 + band(pops, 700, 7000) * 0.8
    # seamless: the last half second cross-faded into the start
    k = int(0.5 * RATE)
    head, tail = x[:k].copy(), x[-k:].copy()
    w = np.linspace(0, 1, k)
    x = x[:-k]
    x[:k] = head * np.sin(w * np.pi / 2) + tail * np.cos(w * np.pi / 2)
    # loops by loudness (RMS -24 dBFS like the game's other loops), the pops softly limited
    x = x - np.mean(x)
    x = x / (np.sqrt(np.mean(x ** 2)) + 1e-9) * 10 ** (-24 / 20.0)
    return np.tanh(x * 2.0) / 2.0


def firecrackers(rng):
    secs = 4.0 + rng.random() * 2.0
    n = int(secs * RATE)
    x = np.zeros(n)
    t = 0.05
    while t < secs - 0.3:
        at = int(t * RATE)
        ln = int(0.03 * RATE)
        # a crack: a hard noise burst with a little body, each a bit different
        k = rng.standard_normal(ln) * np.exp(-np.arange(ln) / (0.0025 * RATE)) * (0.5 + rng.random() * 0.7)
        body = np.sin(2 * np.pi * (180 + rng.random() * 220) * np.arange(ln) / RATE) * np.exp(-np.arange(ln) / (0.006 * RATE)) * 0.4
        x[at:at + ln] += k + body
        # ragged: bursts of fast ones, now and then a gap
        t += rng.exponential(0.035) + (0.18 if rng.random() < 0.04 else 0.0)
    x = band(x, 300, 12000) + band(x, 60, 300) * 0.6
    # the smoky echo off the buildings round the square
    dry = x.copy()
    for d, g in ((0.09, 0.35), (0.21, 0.2), (0.37, 0.1)):
        k = int(d * RATE)
        x[k:] += band(dry, 200, 4000)[: n - k] * g
    return fade(norm(x, -3.0), 0.001, 0.4)


def drums(rng):
    bpm, bars = 120.0, 8
    beat = 60.0 / bpm
    n = int(bars * 4 * beat * RATE)
    # rendered with room for the last hits' ring, which is then folded back onto the start
    x = np.zeros(n + int(2.5 * RATE))

    def hit(at, f0, decay, amp, noise=0.0, hi=4000):
        a = max(0, int(at * RATE))
        ln = int(decay * 6 * RATE)
        tt = np.arange(ln) / RATE
        tone = np.sin(2 * np.pi * (f0 + f0 * 0.6 * np.exp(-tt / 0.02)) * tt) * np.exp(-tt / decay)
        if noise:
            tone += band(rng.standard_normal(ln), 200, hi) * np.exp(-tt / (decay * 0.3)) * noise
        x[a:a + ln] += tone * amp

    for b in range(bars * 4):
        t0 = b * beat
        # the big drum on one and three, the small ones in eighths with accents, a cymbal crash every two bars
        if b % 2 == 0:
            hit(t0, 55, 0.35, 1.0, 0.2, 800)
        for e in range(2):
            acc = 1.0 if e == 0 else 0.55
            hit(t0 + e * beat / 2 + rng.normal(0, 0.004), 190 + rng.random() * 15, 0.08, 0.45 * acc, 0.5, 3000)
        if b % 8 == 0:
            a = int(t0 * RATE)
            ln = int(2.0 * RATE)
            x[a:a + ln] += band(rng.standard_normal(ln), 3000, 12000) * np.exp(-np.arange(ln) / (0.6 * RATE)) * 0.35
    # seamless: the tail of the last bar folded back onto the start (no fades: the wrap is the next bar's downbeat)
    tail = x[n:]
    x = x[:n]
    x[:len(tail)] += tail
    return norm(x, -4.0)


def bells(rng):
    n = int(12.0 * RATE)
    x = np.zeros(n)
    # six handbells (D major), rung in rounds and a few changes
    notes = [587.33, 659.25, 739.99, 783.99, 880.0, 987.77]
    order = list(range(6))
    t = 0.1
    for row in range(14):
        if row >= 2:
            i = rng.integers(0, 5)
            order[i], order[i + 1] = order[i + 1], order[i]
        for k in order:
            a = int(t * RATE)
            ln = min(int(3.0 * RATE), n - a)
            if ln <= 0:
                break
            tt = np.arange(ln) / RATE
            f = notes[5 - k]
            # a bell's partials: hum, prime, tierce, quint, nominal
            tone = sum(g * np.sin(2 * np.pi * f * r * tt) * np.exp(-tt / d) for r, g, d in
                       ((0.5, 0.35, 1.6), (1.0, 1.0, 1.1), (1.2, 0.45, 0.7), (1.5, 0.3, 0.5), (2.0, 0.5, 0.4)))
            x[a:a + ln] += tone * (0.7 + rng.random() * 0.3) * np.minimum(1.0, tt / 0.002)
            t += 0.135
        t += 0.135
    return fade(norm(x, -6.0), 0.005, 1.0)


def crowd(rng):
    secs = 12.5
    n = int(secs * RATE)
    x = np.zeros(n)
    # dozens of voices: each a babble of formant-shaped noise syllables at its own pitch and pace
    for v in range(40):
        f0 = rng.uniform(95, 260)
        t = rng.random()
        while t < secs:
            ln = int(rng.uniform(0.08, 0.25) * RATE)
            a = int(t * RATE)
            if a + ln >= n:
                break
            tt = np.arange(ln) / RATE
            syl = np.sin(2 * np.pi * f0 * (1 + 0.05 * rng.standard_normal()) * tt) + 0.6 * rng.standard_normal(ln)
            x[a:a + ln] += syl * np.sin(np.pi * tt / tt[-1]) * rng.uniform(0.2, 1.0) / (1 + v * 0.05)
            t += ln / RATE + rng.exponential(0.12) + (rng.uniform(0.5, 2.0) if rng.random() < 0.08 else 0)
    x = band(x, 250, 900) * 1.0 + band(x, 900, 3200) * 0.45
    # a few laughs and calls standing out
    for _ in range(4):
        a = int(rng.uniform(0.5, secs - 1.5) * RATE)
        ln = int(0.6 * RATE)
        tt = np.arange(ln) / RATE
        f = rng.uniform(220, 380)
        x[a:a + ln] += band(np.sin(2 * np.pi * f * tt * (1 + 0.08 * np.sin(2 * np.pi * 7 * tt))) + 0.3 * rng.standard_normal(ln), 300, 3000) * \
            np.abs(np.sin(2 * np.pi * 4.5 * tt)) * np.exp(-tt / 0.4) * 0.5 * np.std(x) * 6
    k = int(0.5 * RATE)
    head, tail = x[:k].copy(), x[-k:].copy()
    w = np.linspace(0, 1, k)
    x = x[:-k]
    x[:k] = head * np.sin(w * np.pi / 2) + tail * np.cos(w * np.pi / 2)
    x = x - np.mean(x)
    return x / (np.sqrt(np.mean(x ** 2)) + 1e-9) * 10 ** (-26 / 20.0)


def cheer(rng):
    n = int(5.0 * RATE)
    t = np.arange(n) / RATE
    swell = np.minimum(1.0, t / 0.4) * np.exp(-np.maximum(t - 1.2, 0) / 1.4)
    roar = band(rng.standard_normal(n), 300, 3500) * swell
    # "woo" calls: gliding voices
    for _ in range(14):
        a = int(rng.uniform(0.0, 1.5) * RATE)
        ln = min(int(rng.uniform(0.5, 1.2) * RATE), n - a)
        tt = np.arange(ln) / RATE
        f = rng.uniform(300, 700) * (1 + 0.4 * tt / tt[-1])
        roar[a:a + ln] += np.sin(2 * np.pi * np.cumsum(f) / RATE) * np.sin(np.pi * tt / tt[-1]) * 0.25
    # clapping: many hands, each a short burst
    claps = np.zeros(n)
    for _ in range(900):
        a = int(rng.uniform(0.3, 4.6) ** 1.0 * RATE)
        ln = int(0.012 * RATE)
        if a + ln < n:
            claps[a:a + ln] += rng.standard_normal(ln) * np.exp(-np.arange(ln) / (0.002 * RATE)) * (1.4 - a / n)
    x = roar + band(claps, 800, 9000) * 0.5
    return fade(norm(x, -5.0), 0.01, 0.8)


def write(name, x, seed, loop=False, group="festival"):
    out = os.path.join(SFX, group)
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, name + ".wav")
    pcm = (np.clip(x, -1, 1) * 32767).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pcm.tobytes())
    with open(path, "rb") as f:
        sha = hashlib.sha256(f.read()).hexdigest()
    side = {"id": name.rsplit("_", 1)[0], "kind": "sfx", "file": "audio/sfx/%s/%s.wav" % (group, name), "generator": "tools/festival_sounds.py",
            "seed": seed, "seconds": round(len(x) / RATE, 3), "sha256": sha, "loop": loop,
            "license": "Procedural (tools/festival_sounds.py); released by the project under CC BY 4.0."}
    with open(path[:-4] + ".json", "w", encoding="utf-8") as f:
        json.dump(side, f, indent=1)
        f.write("\n")
    print("%s  %.2f s" % (os.path.relpath(path, ROOT) if path.startswith(ROOT + os.sep) else path, len(x) / RATE))


def festival():
    for i in (1, 2):
        write("firework_launch_%02d" % i, launch(np.random.default_rng(5100 + i)), 5100 + i)
    for i in (1, 2, 3):
        write("firework_boom_%02d" % i, boom(np.random.default_rng(5200 + i), crackle=(i == 3)), 5200 + i)
    write("bonfire_loop_01", bonfire(np.random.default_rng(5301)), 5301, loop=True)
    for i in (1, 2):
        write("firecrackers_%02d" % i, firecrackers(np.random.default_rng(5400 + i)), 5400 + i)
    write("drums_loop_01", drums(np.random.default_rng(5501)), 5501, loop=True)
    write("bells_01", bells(np.random.default_rng(5601)), 5601)
    write("crowd_loop_01", crowd(np.random.default_rng(5701)), 5701, loop=True)
    write("cheer_01", cheer(np.random.default_rng(5801)), 5801)


# ---- the town's acts (ULyudCityThings, audio/sounds.json group "city"): the ones a few lines of numpy make believably.
# A choir, a piano chord, morning birds want recordings (or the paid generator, Dima's OK): not here.

def click(rng, n, at, modes, amp=1.0, burst=0.0015):
    """A struck small object at `at` s: a noise burst exciting a few resonances (Hz, decay s, gain)."""
    a = int(at * RATE)
    ln = min(int(0.25 * RATE), n - a)
    if ln <= 0 or a < 0:
        return np.zeros(0), a
    tt = np.arange(ln) / RATE
    exc = rng.standard_normal(ln) * np.exp(-tt / burst)
    out = exc * 0.3
    for f, d, g in modes:
        f *= 1 + rng.normal(0, 0.015)
        out = out + g * np.sin(2 * np.pi * f * tt + rng.random() * 6.28) * np.exp(-tt / d) * np.minimum(1, tt / 0.0003)
    return out * amp, a


def put(x, seg_at):
    seg, a = seg_at
    if len(seg):
        x[a:a + len(seg)] += seg


def pingpong(rng):
    n = int(2.5 * RATE)
    x = np.zeros(n)
    bat = ((1150, 0.012, 1.0), (2300, 0.008, 0.5), (420, 0.02, 0.4))       # rubber on wood: duller, a body
    table = ((2900, 0.018, 1.0), (4100, 0.01, 0.6), (180, 0.03, 0.5))      # the ball on the table top: the bright pock
    t = 0.08 + rng.random() * 0.05
    hits = 4
    for h in range(hits):
        put(x, click(rng, n, t, bat, 0.8 + rng.random() * 0.3))
        gap = rng.uniform(0.2, 0.28)
        put(x, click(rng, n, t + gap, table, 0.7 + rng.random() * 0.3))
        t += gap + rng.uniform(0.18, 0.26)
    # the last ball missed: bouncing away on the floor, faster and quieter
    d, amp = 0.22, 0.5
    while amp > 0.03 and t < 2.4:
        put(x, click(rng, n, t, table, amp))
        t += d
        d *= 0.72
        amp *= 0.7
    return fade(norm(x, -4.0), 0.0005, 0.05)


def scrape(rng, n, at, secs, lo, hi, grain_hz, amp):
    """A dry stroke: band noise roughened by a grain of tiny catches, swelling in and out."""
    a = int(at * RATE)
    ln = min(int(secs * RATE), n - a)
    if ln < int(0.01 * RATE):
        return np.zeros(0), a
    tt = np.arange(ln) / RATE
    grains = np.clip(band(rng.standard_normal(ln), grain_hz * 0.5, grain_hz * 1.5) * 25, 0, None) + 0.35
    shape = np.abs(np.sin(np.pi * tt / tt[-1])) ** 0.6
    return band(rng.standard_normal(ln), lo, hi) * grains * shape * amp, a


def chalk(rng):
    n = int(2.5 * RATE)
    x = np.zeros(n)
    t = 0.1
    while t < 1.8:
        ln = rng.uniform(0.12, 0.35)
        put(x, scrape(rng, n, t, ln, 1200, 7000, rng.uniform(180, 320), rng.uniform(0.6, 1.0)))
        # the stick knocking the board where a stroke starts: a small dull tap
        put(x, click(rng, n, t, ((210, 0.03, 0.6), (900, 0.01, 0.4)), 0.25))
        t += ln + rng.uniform(0.03, 0.15)
    # the full stop: a tap and a second one
    for k in range(2):
        put(x, click(rng, n, t + 0.08 + k * 0.17, ((230, 0.04, 1.0), (1100, 0.008, 0.6), (2600, 0.004, 0.3)), 1.4 - 0.5 * k))
    return fade(norm(x, -8.0), 0.002, 0.1)


def pencil(rng):
    n = int(3.0 * RATE)
    x = np.zeros(n)
    t = 0.12
    while t < 2.6:
        # a word: a run of short strokes, then the pencil lifted
        for _ in range(rng.integers(3, 8)):
            ln = rng.uniform(0.05, 0.16)
            put(x, scrape(rng, n, t, ln, 2200, 9000, rng.uniform(400, 700), rng.uniform(0.4, 1.0)))
            t += ln + rng.uniform(0.0, 0.05)
        t += rng.uniform(0.15, 0.35)
    x += band(x, 120, 500) * 0.8  # the desk under the paper
    return fade(norm(x, -10.0), 0.002, 0.1)


def scissors(rng):
    n = int(2.0 * RATE)
    x = np.zeros(n)
    t = 0.12
    for k in range(rng.integers(3, 5)):
        # the blades sliding shut through hair or cloth (a rising swish), then meeting at the pivot (a small ring)
        sl = rng.uniform(0.06, 0.11)
        put(x, scrape(rng, n, t, sl, 3000, 11000, 900, 0.5))
        put(x, click(rng, n, t + sl * 0.9, ((3150, 0.03, 1.0), (5350, 0.02, 0.6), (7900, 0.012, 0.4)), 0.8))
        # opening again: a softer, shorter one
        put(x, click(rng, n, t + sl + 0.12, ((3150, 0.015, 0.4), (6200, 0.01, 0.3)), 0.25))
        t += sl + rng.uniform(0.3, 0.42)
    return fade(norm(x, -6.0), 0.001, 0.08)


def kettle(rng):
    secs = 5.0
    n = int(secs * RATE)
    t = np.arange(n) / RATE
    # the water near the boil: a low seething that thickens
    boil = band(rng.standard_normal(n), 80, 1500) * (0.15 + 0.5 * np.clip(t / 2.5, 0, 1))
    pops = np.zeros(n)
    for _ in range(140):
        a = int(rng.uniform(0, secs - 0.05) * RATE)
        ln = int(0.012 * RATE)
        f = rng.uniform(300, 1200)
        pops[a:a + ln] += np.sin(2 * np.pi * f * np.arange(ln) / RATE) * np.exp(-np.arange(ln) / (0.003 * RATE)) * rng.random()
    # the whistle: breathy at first, then a clear tone rising in pitch and strength, a second whistle a little sharp
    on = np.clip((t - 1.4) / 1.8, 0, 1) ** 1.5
    f = 1550 + 650 * np.clip((t - 1.4) / 3.0, 0, 1) + 15 * band(rng.standard_normal(n), 0.5, 6) * 50
    ph = 2 * np.pi * np.cumsum(f) / RATE
    tone = np.sin(ph) + 0.6 * np.sin(ph * 1.012) + 0.12 * np.sin(2 * ph)
    breath = band(rng.standard_normal(n), 1300, 2800)
    whistle = (tone * on + breath * np.clip((t - 1.0) / 1.0, 0, 1) * (1.2 - on) * 0.5) * np.clip((t - 1.0) / 0.4, 0, 1)
    x = boil * 0.4 + band(pops, 200, 2000) * 0.25 + whistle * 0.5
    return fade(norm(x, -6.0), 0.05, 0.8)


def phone_dial(rng):
    n = int(3.5 * RATE)
    x = np.zeros(n)
    t = 0.15
    for digit in rng.integers(1, 10, size=3):
        # winding the dial round to the finger stop: a soft ratchet
        wind = 0.15 + digit * 0.045
        k = t
        while k < t + wind:
            put(x, click(rng, n, k, ((1800, 0.006, 1.0), (3600, 0.004, 0.4)), 0.12))
            k += 0.025
        put(x, click(rng, n, t + wind, ((700, 0.02, 1.0), (1500, 0.01, 0.6)), 0.5))   # the finger stop
        # let go: the governor whirrs it back, the pulse contacts clicking ten times a second, a clack at rest
        r0, r1 = t + wind + 0.05, t + wind + 0.05 + digit * 0.1 + 0.05
        a, b = int(r0 * RATE), int(r1 * RATE)
        tt = np.arange(b - a) / RATE
        x[a:b] += (np.sign(np.sin(2 * np.pi * 145 * tt)) * 0.06 + band(rng.standard_normal(b - a), 1500, 5000) * 0.12) * \
            np.minimum(1, tt / 0.01) * np.minimum(1, (tt[-1] - tt) / 0.01)
        for p in range(int(digit)):
            put(x, click(rng, n, r0 + 0.03 + p * 0.1, ((2400, 0.008, 1.0), (5200, 0.004, 0.5)), 0.5))
        put(x, click(rng, n, r1, ((600, 0.03, 1.0), (1300, 0.015, 0.5), (3000, 0.006, 0.3)), 0.8))
        t = r1 + rng.uniform(0.25, 0.4)
        if t > 3.0:
            break
    x = band(x, 250, 9000)   # through a bakelite case
    return fade(norm(x, -6.0), 0.002, 0.08)


def projector(rng):
    # a seamless loop by construction: 6 s = 144 frames at 24 fps, every tone a whole number of cycles in 6 s, the noise
    # shaped by circular (FFT) filters, so the last sample runs straight into the first
    secs = 6.0
    n = int(secs * RATE)
    t = np.arange(n) / RATE
    x = np.zeros(n)
    claw = ((1900, 0.006, 1.0), (3700, 0.004, 0.5), (650, 0.012, 0.6))
    for fr in range(144):
        at = fr / 24.0
        seg, a = click(rng, n, at, claw, 0.55 + rng.random() * 0.1)   # the claw pulling a frame down
        seg2, a2 = click(rng, n, at + 1 / 48.0, ((1200, 0.005, 1.0),), 0.2)  # the gate letting go
        for sg, aa in ((seg, a), (seg2, a2)):
            ln = min(len(sg), int(0.03 * RATE))
            idx = (aa + np.arange(ln)) % n
            x[idx] += sg[:ln]
    hum = sum(g * np.sin(2 * np.pi * f * t) for f, g in ((50, 0.25), (100, 0.35), (150, 0.12), (300, 0.06)))
    fan = band(rng.standard_normal(n), 150, 2500) * (1 + 0.25 * np.sin(2 * np.pi * 24 * t))  # the shutter chopping the air
    sprocket = band(rng.standard_normal(n), 2500, 6000) * (0.5 + 0.5 * np.sin(2 * np.pi * 72 * t)) * 0.3
    x = x + hum * 0.12 + fan * 0.25 + sprocket
    x = x - np.mean(x)
    x = x / (np.sqrt(np.mean(x ** 2)) + 1e-9) * 10 ** (-24 / 20.0)
    return np.tanh(x * 2.0) / 2.0


MELODIES = {
    # Brahms's Lullaby and "Twinkle, twinkle" (both public domain): semitones above the box's C, beats
    1: [(4, .5), (4, .5), (7, 2), (4, .5), (4, .5), (7, 2), (4, .5), (7, .5), (12, 1), (11, 1.5), (9, .5), (9, 1), (7, 2)],
    2: [(0, 1), (0, 1), (7, 1), (7, 1), (9, 1), (9, 1), (7, 2), (5, 1), (5, 1), (4, 1), (4, 1), (2, 1), (2, 1), (0, 2)],
}


def music_box(rng, tune):
    secs = 7.0
    n = int(secs * RATE)
    x = np.zeros(n)
    c = 1046.5   # C6: a small box's comb sits high
    beat, t = 0.24, 0.15
    for semi, beats in MELODIES[tune]:
        f = c * 2 ** (semi / 12.0)
        a = int(t * RATE)
        ln = min(int(2.5 * RATE), n - a)
        tt = np.arange(ln) / RATE
        # a steel tine: the fundamental, its inharmonic overtones dying fast, the pin's pluck
        tone = sum(g * np.sin(2 * np.pi * f * r * tt) * np.exp(-tt / d) for r, g, d in ((1, 1.0, 1.1), (2.76, 0.35, 0.25), (5.4, 0.2, 0.08), (8.9, 0.1, 0.03)))
        tone += rng.standard_normal(ln) * np.exp(-tt / 0.0015) * 0.3
        x[a:a + ln] += tone * (0.75 + rng.random() * 0.25)
        # a chord tone under the long notes, as the boxes do
        if beats >= 2:
            g2 = c * 2 ** ((semi - 12) / 12.0)
            x[a:a + ln] += np.sin(2 * np.pi * g2 * tt) * np.exp(-tt / 1.3) * 0.4
        t += beats * beat
        beat *= 1.035   # the spring running down
    t_end = int(min(t + 0.2, secs) * RATE)
    x += band(rng.standard_normal(n), 3000, 8000) * 0.01 * (np.arange(n) < t_end)   # the governor's faint whirr
    return fade(norm(x, -6.0), 0.002, 0.8)


def sewing(rng):
    secs = 3.5
    n = int(secs * RATE)
    t = np.arange(n) / RATE
    # the treadle: the speed picks up, holds, and runs down to a stop
    stop = rng.uniform(2.7, 3.0)
    top = rng.uniform(11, 14)
    speed = top * np.clip(t / 0.7, 0, 1) ** 0.7 * np.clip((stop - t) / 0.4, 0, 1)
    phase = np.cumsum(speed) / RATE
    x = np.zeros(n)
    k = 1
    while True:
        idx = np.searchsorted(phase, k)
        if idx >= n:
            break
        at = idx / RATE
        put(x, click(rng, n, at, ((1600, 0.008, 1.0), (3300, 0.005, 0.5), (420, 0.02, 0.5)), 0.6 + rng.random() * 0.2))  # needle bar
        put(x, click(rng, n, at + 0.35 / max(speed[idx], 1), ((2500, 0.004, 1.0),), 0.25))   # the feed dog
        k += 1
    whirr = band(rng.standard_normal(n), 200, 1800) * (speed / top) * 0.25
    belt = np.sin(2 * np.pi * np.cumsum(speed * 6) / RATE) * (speed / top) * 0.08
    x += whirr + belt
    put(x, click(rng, n, stop + 0.05, ((300, 0.05, 1.0), (900, 0.02, 0.5)), 0.6))   # the presser foot lifted
    return fade(norm(x, -5.0), 0.002, 0.1)


def city():
    for i in (1, 2, 3):
        write("pingpong_ball_%02d" % i, pingpong(np.random.default_rng(6100 + i)), 6100 + i, group="city")
        write("chalk_%02d" % i, chalk(np.random.default_rng(6200 + i)), 6200 + i, group="city")
        write("pencil_scratch_%02d" % i, pencil(np.random.default_rng(6300 + i)), 6300 + i, group="city")
        write("scissors_%02d" % i, scissors(np.random.default_rng(6400 + i)), 6400 + i, group="city")
        write("sewing_rattle_%02d" % i, sewing(np.random.default_rng(6900 + i)), 6900 + i, group="city")
    for i in (1, 2):
        write("kettle_whistle_%02d" % i, kettle(np.random.default_rng(6500 + i)), 6500 + i, group="city")
        write("phone_dial_%02d" % i, phone_dial(np.random.default_rng(6600 + i)), 6600 + i, group="city")
        write("music_box_%02d" % i, music_box(np.random.default_rng(6800 + i), i), 6800 + i, group="city")
    write("projector_whirr_01", projector(np.random.default_rng(6701)), 6701, loop=True, group="city")


def main():
    global SFX
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", default=SFX, help="the audio/sfx folder to write into (default: the repo's); /tmp to listen first")
    ap.add_argument("--only", choices=("festival", "city"), help="one group only")
    a = ap.parse_args()
    SFX = os.path.abspath(a.out)
    if a.only in (None, "festival"):
        festival()
    if a.only in (None, "city"):
        city()


if __name__ == "__main__":
    main()
