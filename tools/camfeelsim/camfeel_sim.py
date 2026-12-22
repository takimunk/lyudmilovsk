#!/usr/bin/env python3
"""Offline check of the hero's camera feel (AHeroCharacter::FeelCamera, docs/audits/hero_camera_feel_1222.md).

Mirrors the C++ springs (LyudMotion::Damp) and the defaults of the lyud.Camera.* variables, and prints the numbers the doc
quotes: the bob kept at walking and running cadences, a stair's glide, the landing dips by fall height, the stop's settle,
the ladder's rhythm. Exits 1 if a bound the design promises is broken (no overshoot, ladder never goes back, the view
inside the hidden head)."""
import math, sys

DT = 1 / 60

def damp(cur, target, vel, t, dt):
    if t <= 1e-4 or dt <= 0:
        return (cur if dt <= 0 else target), vel
    om = 2 / t
    x = om * dt
    e = 1 / (1 + x + 0.48 * x * x + 0.235 * x * x * x)
    ch = cur - target
    tmp = (vel + ch * om) * dt
    vel = (vel - tmp * om) * e
    return target + (ch + tmp) * e, vel

fails = []

# 1. bob kept: eye height = A sin(2 pi f t); camera = low + (raw - low) * keep
def bob_kept(freq, keep, filt=0.2, motion=1.0):
    low, v, peak_raw, peak_cam = 0.0, 0.0, 0.0, 0.0
    for i in range(int(6 / DT)):
        t = i * DT
        raw = math.sin(2 * math.pi * freq * t)
        low, v = damp(low, raw, v, filt, DT)
        k = keep * motion
        cam = low + (raw - low) * k
        cam = raw + max(-5, min(5, cam - raw))
        if t > 3:
            peak_raw = max(peak_raw, abs(raw)); peak_cam = max(peak_cam, abs(cam))
    return peak_cam / peak_raw

print('bob kept (share of the clip\'s amplitude), lyud.Camera.Bob 0.6 / Sway 0.4, BobFilter 0.2 s / SwayFilter 0.45 s')
for name, f in (('walk vertical ~3.6 Hz', 3.6), ('run vertical ~5 Hz', 5.0), ('walk side ~1.8 Hz', 1.8), ('run side ~2.5 Hz', 2.5)):
    keep, filt = (0.6, 0.2) if 'vertical' in name else (0.4, 0.45)
    row = [bob_kept(f, keep, filt, motion=m) for m in (1.0, 0.5, 0.0)]
    print('  %-22s full %.2f  reduced %.2f  off %.2f' % (name, *row))
    if row[2] > 0.25:
        fails.append('off keeps %.2f of %s' % (row[2], name))

# 2. a stair: 17 cm steps every 0.45 s while walking (feet jump; capsule already up)
def stair(step=17.0, every=0.45, t_step=0.1, maxlag=14.0, speed=290.0):
    off, v, worst, t = 0.0, 0.0, 0.0, 0.0
    nxt = 0.2
    trace = []
    while t < 2.0:
        dz = 0.0
        if t >= nxt:
            dz = step; nxt += every
        allow = 2.5 + 0.25 * speed * DT
        off -= dz - max(-allow, min(allow, dz))
        off = max(-maxlag, min(maxlag, off))
        off, v = damp(off, 0.0, v, t_step, DT)
        worst = min(worst, off)
        if off > 0.05:
            fails.append('stair offset overshoots above the eyes (%.2f)' % off)
        trace.append(off)
        t += DT
    # time for a single step's glide to fall under 1 cm
    first = trace[int(0.2 / DT):int(0.65 / DT)]
    settle = next((i for i, o in enumerate(first) if i > 2 and abs(o) < 1.0), len(first)) * DT
    return worst, settle

w, s = stair()
print('stairs 17 cm, walk: the view at most %.1f cm under the eyes, a step glided in %.2f s (lyud.Camera.StepSmooth 0.1)' % (-w, s))

# 3. landing dip by fall height
def dip(peak_cm, land_t=0.16):
    kick = 2 / land_t * math.e
    d, v = 0.0, -peak_cm * kick
    lo, t_lo, back = 0.0, 0.0, None
    for i in range(int(2 / DT)):
        d, v = damp(d, 0.0, v, land_t, DT)
        if d < lo: lo, t_lo = d, (i + 1) * DT
        if d > 1e-3:
            fails.append('dip overshoots (%.3f)' % d); break
        if back is None and lo < -0.5 and d > lo * 0.1:
            back = (i + 1) * DT
    return lo, t_lo, back

print('landing dip (lyud.Camera.Land 1, LandMax 8, LandTime 0.16):')
for name, v in (('jump on the flat (420 cm/s)', 420.0), ('off 1 m', math.sqrt(2 * 980 * 100)), ('off 2 m', math.sqrt(2 * 980 * 200)), ('off 4 m', math.sqrt(2 * 980 * 400))):
    peak = min(max(0.0, (v - 250) / 80), 8.0)
    lo, tl, back = dip(peak)
    print('  %-28s %.0f cm/s: %.1f cm at %.2f s, 90%% back by %.2f s, nod %.2f deg' % (name, v, -lo, tl, back or 0, lo * 0.12))

# 4. the stop's settle (braking 2048 cm/s^2 from walk and run)
for name, sp in (('walk', 290.0), ('run', 600.0)):
    recent, speed = sp, sp
    while speed >= 15:
        speed = max(0.0, speed - 2048 * DT)
        recent = max(speed, recent - 900 * DT)
    peak = 1.2 * max(0.0, min(1.0, (recent - 60) / 440))
    lo, tl, back = dip(peak)
    print('settle after a %s stops: %.2f cm' % (name, -lo))

# 5. ladder rhythm: z = feet - A sin(2 pi phase), A = spacing / 2pi * k
for k in (0.3,):
    sp = 30.0
    a = sp / (2 * math.pi) * k
    prev, minrate = None, 1e9
    for i in range(1000):
        feet = i * sp / 250
        z = feet - a * math.sin(2 * math.pi * feet / sp)
        if prev is not None:
            minrate = min(minrate, (z - prev) / (sp / 250))
        prev = z
    print('ladder rhythm %.1f: +-%.1f cm per rung, the climb\'s pace between %.0f%% and %.0f%%' % (k, a, (1 - k) * 100, (1 + k) * 100))
    if minrate <= 0:
        fails.append('ladder goes back')

for f in fails:
    print('FAIL', f)
print('camfeel: %d failures' % len(fails))
sys.exit(1 if fails else 0)
