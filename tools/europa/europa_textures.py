"""The Europa hatch's textures (docs/europa.md): procedural, no outside source, the same seed gives the same pictures.

    python3 tools/europa/europa_textures.py            -> textures/europa/*.png

  T_EU_<name>_C.png   tiling surfaces of the airlock kit (blender/europa/europa_kit.py's tx_* slots, metre UVs):
                      RGB colour, A roughness. paint (the Soviet teal-green of the room and the hatches, chipped,
                      rust-streaked), steel (worn dark steel of the ladders, rims, grating), concrete (the room's floor
                      and the collar), algae (the sea collar's crust)
  T_EU_ice_C.png      Europa's ice, tiling 16 m: bluish white with fine cracks and frost; T_EU_ice_N.png its normal
  T_EU_planet_C.png   the planet over Europa: ocean all round and one small island, Lyudmilovsk (equirectangular,
                      lon 0 at the centre): a volcanic island of the Mauritius kind, ~5 degrees long, an irregular
                      coast of bays and headlands, a fringing reef (turquoise lagoon, white surf), a green interior
                      with darker ridges and river valleys, islets; T_EU_clouds.png R its clouds (cover; a clear patch
                      over the island with cumulus on its mountains), G the island's night lights, B its land

Noise: tiling surfaces from periodic FFT noise; the planet's from 3D value noise on the sphere (tools/sky/europa_bake.py's,
so the poles and the seam are whole). Pure numpy + PIL.
"""
import math
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(REPO, "textures", "europa")
sys.path.insert(0, os.path.join(REPO, "tools", "sky"))
import europa_bake as EB  # noqa: E402  (vnoise / fbm on 3D points)

SEED = 4417
# the island on the planet (degrees): where the town really is (ALyudSky's place), so the planet seen from Europa turns
# it into view only while Europa stands over the town's horizon (ALyudEuropaSite::SkyAt)
ISLAND_LON, ISLAND_LAT = 20.40, 54.96
# its shape: a volcanic island of the Mauritius kind (an old shield worn to a central plateau, a rim of ridges, a massif
# and a hooked peninsula to the south-west, a fringing reef with a wide lagoon on the east, a few islets), in degrees
# of the planet: semi-axes, and the long axis turned this far clockwise of north (negative: toward the north-west)
ISLAND_A, ISLAND_B, ISLAND_TILT = 2.6, 1.62, math.radians(-14.0)
ISLAND_SIZE = 2 * ISLAND_A  # degrees across along its long axis (was a 9-degree blot); M_SC_PlanetNear and the flight
                            # (tools/spacecraft/textures.json planet_texture_island, site.py's island start_km) follow it
ISEED = SEED
# the ocean: deep blue; over the island's submarine bank a little lighter, out to SHELF_DEG (the flight's M_SC_PlanetNear
# paints the same, in linear, where it covers the texture's island: unreal/scripts/import_spacecraft.py sea0)
OCEAN, SHELF, SHELF_AMOUNT, SHELF_DEG = (0.035, 0.11, 0.24), (0.06, 0.21, 0.36), 0.45, ISLAND_SIZE * 1.1


def periodic_noise(n, beta, seed):
    """Tiling noise n x n with a 1/f^beta spectrum, normalised to 0..1."""
    rng = np.random.default_rng(seed)
    f = np.fft.fftfreq(n)
    fx, fy = np.meshgrid(f, f)
    r = np.sqrt(fx * fx + fy * fy)
    r[0, 0] = 1.0
    spec = (rng.normal(size=(n, n)) + 1j * rng.normal(size=(n, n))) / r ** beta
    spec[0, 0] = 0
    a = np.real(np.fft.ifft2(spec))
    a -= a.min()
    return a / a.max()


def band(n, lo, hi, seed):
    """Tiling noise with only the frequencies lo..hi (cycles per tile): blotches of one size."""
    rng = np.random.default_rng(seed)
    f = np.fft.fftfreq(n) * n
    fx, fy = np.meshgrid(f, f)
    r = np.sqrt(fx * fx + fy * fy)
    keep = (r >= lo) & (r <= hi)
    spec = (rng.normal(size=(n, n)) + 1j * rng.normal(size=(n, n))) * keep
    a = np.real(np.fft.ifft2(spec))
    a -= a.min()
    return a / max(a.max(), 1e-9)


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def srgb(c):
    return np.array(c, dtype=np.float32)


def save_rgba(name, rgb, rough):
    img = np.concatenate([np.clip(rgb, 0, 1), np.clip(rough, 0, 1)[..., None]], axis=-1)
    Image.fromarray((img * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, name))
    print("wrote", name)


def save_rgb(name, rgb):
    Image.fromarray((np.clip(rgb, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, name))
    print("wrote", name)


def streaks(n, seed, count, length):
    """Tiling vertical runs (rust weeping down from rivets and seams): 0..1."""
    rng = np.random.default_rng(seed)
    a = np.zeros((n, n), np.float32)
    for _ in range(count):
        x = rng.integers(0, n)
        y0 = rng.integers(0, n)
        ln = int(length * (0.4 + rng.random()))
        w = rng.uniform(1.5, 5.0)
        ys = (y0 + np.arange(ln)) % n
        fade = np.linspace(1.0, 0.0, ln) ** 1.5 * rng.uniform(0.4, 1.0)
        xs = np.arange(-8, 9)
        prof = np.exp(-(xs / w) ** 2)
        for k, dx in enumerate(xs):
            a[ys, (x + dx) % n] = np.maximum(a[ys, (x + dx) % n], fade * prof[k])
    return a


def paint(n=1024):
    """The teal-green paint over steel, one tile = 2 m: chips down to the primer and the metal, rust weeping from them."""
    base = srgb((0.20, 0.36, 0.33))
    tone = periodic_noise(n, 1.4, SEED + 1)
    chip_field = band(n, 6, 40, SEED + 2) * 0.7 + periodic_noise(n, 0.9, SEED + 3) * 0.3
    chips = smooth(0.80, 0.83, chip_field)
    primer = smooth(0.77, 0.79, chip_field) - chips
    rust = streaks(n, SEED + 4, 40, n * 0.35)
    rust = np.maximum(rust * 0.55, chips * 0.5)
    col = base[None, None, :] * (0.82 + 0.3 * tone[..., None])
    col = col * (1 - primer[..., None]) + srgb((0.36, 0.24, 0.19))[None, None, :] * primer[..., None]
    col = col * (1 - chips[..., None]) + srgb((0.30, 0.28, 0.26))[None, None, :] * chips[..., None]
    col = col * (1 - 0.65 * rust[..., None]) + srgb((0.38, 0.17, 0.07))[None, None, :] * (0.65 * rust[..., None])
    rough = 0.55 + 0.25 * tone + 0.2 * rust - 0.15 * chips
    save_rgba("T_EU_paint_C.png", col, rough)


def steel(n=1024):
    """Worn dark steel, one tile = 1 m: brushed along U, darker grime in the low places, bright wear."""
    rng = np.random.default_rng(SEED + 10)
    tone = periodic_noise(n, 1.6, SEED + 11)
    brush = np.real(np.fft.ifft(np.fft.fft(rng.normal(size=(n, n)), axis=1) * (np.abs(np.fft.fftfreq(n)) < 0.02)[None, :], axis=1))
    brush = (brush - brush.min()) / (brush.max() - brush.min())
    grime = smooth(0.55, 0.85, periodic_noise(n, 1.2, SEED + 12))
    v = 0.30 + 0.10 * tone + 0.06 * brush - 0.12 * grime
    col = np.stack([v, v * 1.01, v * 1.03], -1)
    col = col * (1 - 0.3 * grime[..., None]) + srgb((0.25, 0.14, 0.08))[None, None, :] * (0.3 * grime[..., None])
    rough = 0.38 + 0.2 * grime + 0.1 * tone
    save_rgba("T_EU_steel_C.png", col, rough)


def concrete(n=1024):
    """Grey concrete, one tile = 2 m: mottled, small pores, a damp darker lower band is the material's (not here)."""
    rng = np.random.default_rng(SEED + 20)
    tone = periodic_noise(n, 1.3, SEED + 21)
    fine = periodic_noise(n, 0.4, SEED + 22)
    pores = (rng.random((n, n)) > 0.9985).astype(np.float32)
    pores = np.maximum(pores, np.roll(pores, 1, 0) * 0.7)
    v = 0.46 + 0.12 * tone + 0.06 * (fine - 0.5) - 0.25 * pores
    col = np.stack([v * 1.02, v, v * 0.96], -1)
    save_rgba("T_EU_concrete_C.png", col, 0.85 + 0.1 * fine)


def algae(n=1024):
    """The sea collar's crust, one tile = 1 m: olive-brown film with darker tufts and pale barnacle dots."""
    rng = np.random.default_rng(SEED + 30)
    tone = periodic_noise(n, 1.5, SEED + 31)
    tufts = smooth(0.55, 0.8, band(n, 20, 70, SEED + 32))
    dots = (rng.random((n, n)) > 0.9993).astype(np.float32)
    for _ in range(3):
        dots = np.maximum(dots, np.maximum(np.roll(dots, 1, 0), np.roll(dots, 1, 1)))
    col = srgb((0.18, 0.21, 0.12))[None, None, :] * (0.7 + 0.5 * tone[..., None])
    col = col * (1 - 0.5 * tufts[..., None]) + srgb((0.08, 0.11, 0.05))[None, None, :] * (0.5 * tufts[..., None])
    col = col * (1 - dots[..., None]) + srgb((0.62, 0.60, 0.52))[None, None, :] * dots[..., None]
    save_rgba("T_EU_algae_C.png", col, 0.7 + 0.2 * tone)


def ice(n=2048):
    """Europa's surface ice, one tile = 16 m: bluish white, frost, fine red-brown cracks; with its normal map."""
    rng = np.random.default_rng(SEED + 40)
    tone = periodic_noise(n, 1.5, SEED + 41)
    fine = periodic_noise(n, 0.6, SEED + 42)
    # cracks: long gently wandering lines in a few directions, as the lineae run (tile-safe: integer directions
    # over the tile, a tiling warp); each family shows only in places
    u, v = np.meshgrid(np.arange(n) / n, np.arange(n) / n)
    warp = periodic_noise(n, 2.4, SEED + 43) - 0.5
    crack = np.zeros((n, n), np.float32)
    for k, (a, b) in enumerate(((3, 1), (1, -4), (-2, 5), (5, 2))):
        f = (a * u + b * v) + warp * (0.6 + 0.2 * k)
        line = np.abs(np.sin(f * math.pi * (2 + k)))
        width = 0.012 + 0.01 * band(n, 2, 5, SEED + 46 + k)
        c = 1.0 - smooth(0.0, 1.0, line / width)
        crack = np.maximum(crack, c * smooth(0.45, 0.65, band(n, 1, 4, SEED + 50 + k)))
    frost = smooth(0.6, 0.9, fine) * 0.6
    col = srgb((0.80, 0.85, 0.90))[None, None, :] * (0.86 + 0.18 * tone[..., None])
    col = col * (1 - 0.55 * crack[..., None]) + srgb((0.55, 0.36, 0.25))[None, None, :] * (0.55 * crack[..., None])
    col = col * (1 - frost[..., None]) + srgb((0.95, 0.96, 0.98))[None, None, :] * frost[..., None]
    rough = 0.35 + 0.35 * frost + 0.2 * crack
    save_rgba("T_EU_ice_C.png", col, rough)
    # normal from a height: cracks are grooves, frost a little raised, the rest gently lumpy
    h = 0.6 * tone + 0.25 * fine - 0.8 * crack + 0.2 * frost
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * n / 16.0 * 0.04
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5 * n / 16.0 * 0.04
    nrm = np.stack([-dx, dy, np.ones_like(dx)], -1)
    nrm /= np.linalg.norm(nrm, axis=-1, keepdims=True)
    save_rgb("T_EU_ice_N.png", nrm * 0.5 + 0.5)
    _ = rng


def sphere_points(w, h):
    lon = (np.arange(w) + 0.5) / w * 2 * math.pi - math.pi          # -180..180, 0 at the centre
    lat = math.pi / 2 - (np.arange(h) + 0.5) / h * math.pi
    LON, LAT = np.meshgrid(lon, lat)
    P = np.stack([np.cos(LAT) * np.cos(LON), np.cos(LAT) * np.sin(LON), np.sin(LAT)], -1)
    return P, LON, LAT


def _n2(x, y, freq, seed, octaves=4, gain=0.5):
    P = np.stack([x, y, np.full_like(x, 0.37)], -1).astype(np.float64)
    return EB.fbm(P, freq, seed, octaves=octaves, gain=gain)


def _bump(x, y, cx, cy, r):
    return np.exp(-((x - cx) ** 2 + (y - cy) ** 2) / (r * r))


def island_shape(x, y):
    """e: < 1 on land (a warped egg), and the island frame (along, across)."""
    c, s = math.cos(ISLAND_TILT), math.sin(ISLAND_TILT)
    al = x * s + y * c          # along the long axis (north-ish)
    ac = x * c - y * s          # across (east-ish)
    # domain warp: two scales, so the coast has big bays and headlands and small coves
    wx = (_n2(x, y, 0.5, ISEED + 1, 2) - 0.5) * 0.7 + (_n2(x, y, 1.2, ISEED + 6, 2) - 0.5) * 0.36 + (_n2(x, y, 2.8, ISEED + 3, 3) - 0.5) * 0.16
    wy = (_n2(x, y, 0.5, ISEED + 2, 2) - 0.5) * 0.7 + (_n2(x, y, 1.2, ISEED + 7, 2) - 0.5) * 0.36 + (_n2(x, y, 2.8, ISEED + 4, 3) - 0.5) * 0.16
    al, ac = al + wy, ac + wx
    # an egg: broader to the south, the north end tapering to a low cape
    b = ISLAND_B * (1.0 - 0.13 * al / ISLAND_A)
    e = np.sqrt((ac / b) ** 2 + (al / ISLAND_A) ** 2)
    e = e + (_n2(x, y, 5.0, ISEED + 5, 4) - 0.5) * 0.09
    # bays: a deep harbour on the north-west, a broad bay on the south-east; a peninsula with its peak to the south-west
    e = e + 0.20 * _bump(al, ac, 1.05, -1.42, 0.38) + 0.16 * _bump(al, ac, -1.5, 1.25, 0.5) + 0.10 * _bump(al, ac, 0.3, 1.62, 0.3)
    e = e - 0.17 * _bump(al, ac, -2.45, -1.25, 0.42) - 0.08 * _bump(al, ac, 2.45, 0.35, 0.35)
    # smaller coves and points all round (from the seed)
    rng = np.random.default_rng(ISEED + 9)
    th = np.arctan2(al / ISLAND_A, ac / b)
    for k in range(14):
        a0 = rng.uniform(-math.pi, math.pi)
        w = rng.uniform(0.10, 0.22)
        dth = np.angle(np.exp(1j * (th - a0)))
        e = e + (rng.uniform(0.05, 0.11) if k % 2 == 0 else -rng.uniform(0.04, 0.08)) * np.exp(-(dth / w) ** 2) * _bump(e, 0, 1.0, 0, 0.35)
    return e, al, ac


def island_height(x, y):
    e, al, ac = island_shape(x, y)
    inland = np.clip(1.0 - e, 0.0, 1.0)
    # the old shield: a central plateau, steeper toward the coast
    h = 0.32 * smooth(0.0, 0.45, inland) + 0.12 * _n2(x, y, 3.0, ISEED + 11, 3) * smooth(0.0, 0.3, inland)
    # mountain ranges: the eroded rim of the old caldera (ridged noise on a ring), and the south-west massif
    rid = 1.0 - np.abs(_n2(x * 1.0, y * 1.0, 1.6, ISEED + 10, 4) * 2.0 - 1.0)
    ring = _bump(inland, 0, 0.32, 0, 0.18)
    h = h + 0.55 * rid ** 3 * ring
    h = h + 0.6 * _bump(al, ac, -1.2, -0.75, 0.55) * (0.6 + 0.4 * rid)
    h = h + 0.55 * _bump(al, ac, -2.35, -1.2, 0.18)          # the peak on the peninsula
    h = h + 0.35 * _bump(al, ac, 0.7, -0.3, 0.45) * rid       # the northern range
    # valleys cut by the rivers that run off the plateau to every side
    th = np.arctan2(ac, al)
    t = th * 9.0 / (2 * math.pi) + 1.3 * (_n2(x, y, 0.9, ISEED + 12, 3) - 0.5) + 0.25 * (_n2(x, y, 3.0, ISEED + 13, 2) - 0.5)
    v = np.abs(t - np.round(t))
    valley = np.exp(-(v / 0.06) ** 2) * smooth(0.02, 0.25, inland) * (1.0 - smooth(0.45, 0.75, inland))
    h = h * (1.0 - 0.35 * valley)
    return h * (e < 1.15), e, al, ac, valley


def island_fields(x, y, d=0.01):
    h, e, al, ac, valley = island_height(x, y)
    hx = (island_height(x + d, y)[0] - island_height(x - d, y)[0]) / (2 * d)
    hy = (island_height(x, y + d)[0] - island_height(x, y - d)[0]) / (2 * d)
    return h, e, al, ac, valley, hx, hy


ISLETS = [  # (along, across, radius deg): north-eastern rocks, the east lagoon's islet, one off the peninsula, one west
    (2.95, 0.55, 0.13), (3.45, 1.05, 0.085), (3.15, 1.45, 0.06), (-0.35, 1.9, 0.075), (-2.95, -0.55, 0.05), (0.6, -1.95, 0.045)]


def island_colour(x, y, deep_ocean):
    """sRGB colour, land mask (0..1) and shallows mask at local degrees x east, y north. deep_ocean: (..., 3)."""
    h, e, al, ac, valley, hx, hy = island_fields(x, y)
    # the coast's distance in degrees (outside: > 0), the islets folded in
    d = (e - 1.0) * 1.8
    hi = np.zeros_like(x)
    for ia, ic, r in ISLETS:
        dd = np.sqrt((al - ia) ** 2 + (ac - ic) ** 2)
        wob = (_n2(x * 3.0 + ia, y * 3.0 + ic, 4.0, ISEED + 30, 3) - 0.5) * r * 0.8
        di = dd - r + wob
        hi = np.maximum(hi, np.clip(1.0 - dd / r, 0, 1) * 0.6)
        d = np.minimum(d, di)
    land = smooth(0.012, -0.012, d)
    # the fringing reef: narrow to the west, wide lagoons on the east and south-east, passes where rivers come out
    east = smooth(-0.6, 1.0, ac / ISLAND_B)
    dmain = (e - 1.0) * 1.8
    rw = 0.07 + 0.26 * east * (0.6 + 0.8 * _n2(x, y, 1.1, ISEED + 20, 2)) + 0.04 * _n2(x, y, 4.0, ISEED + 21, 2)
    rw = rw * (0.35 + 0.65 * smooth(0.7, 0.2, dmain))     # the islets out at sea: a narrow reef of their own
    passes = smooth(0.66, 0.74, _n2(x, y, 2.6, ISEED + 22, 3))
    crest = np.exp(-((d - rw) / 0.022) ** 2) * (1.0 - passes)
    # the sea: shallows in the lagoon (sand near the shore, turquoise further out, darker coral heads), the reef's
    # white surf, the reef front falling to blue and then to the ocean's deep
    # (the reef front falls steeply: deep water right off the narrow western reef, a wider blue apron only off the
    # broad eastern lagoon; was one 0.26-degree halo all round, a soft cyan glow round the island seen from Europa)
    out = smooth(rw, rw + 0.05 + 0.15 * east, d)
    reefblue = srgb((0.05, 0.27, 0.47))
    sea = reefblue[None, :] * (1 - out[..., None]) + deep_ocean * out[..., None]
    lag_t = smooth(0.0, 1.0, d / np.maximum(rw, 1e-3))
    lagoon = srgb((0.50, 0.80, 0.74))[None, :] * (1 - lag_t[..., None]) + srgb((0.15, 0.56, 0.62))[None, :] * lag_t[..., None]
    coral = smooth(0.55, 0.8, _n2(x, y, 14.0, ISEED + 23, 3)) * lag_t
    lagoon = lagoon * (1 - 0.35 * coral[..., None])
    inl = smooth(rw + 0.01, rw - 0.01, d) * (d > -0.02)
    sea = sea * (1 - inl[..., None]) + lagoon * inl[..., None]
    sea = sea * (1 - 0.85 * crest[..., None]) + srgb((0.86, 0.90, 0.92))[None, :] * (0.85 * crest[..., None])
    shallow = np.clip(inl + crest, 0, 1)
    # the land: cane fields on the lowlands, forest above, dark ridges, bare rock on the peaks; towns; rivers; relief
    hh = np.maximum(h, hi)
    fieldsn = _n2(x, y, 22.0, ISEED + 40, 2)
    # cane: a patchwork of fresh green and cut (straw-brown) fields on the lowlands
    cut = smooth(0.62, 0.70, _n2(x, y, 16.0, ISEED + 43, 2))
    cane = srgb((0.36, 0.47, 0.19))[None, :] * (0.8 + 0.4 * fieldsn[..., None])
    cane = cane * (1 - 0.6 * cut[..., None]) + srgb((0.52, 0.47, 0.30))[None, :] * (0.6 * cut[..., None])
    forest = srgb((0.15, 0.27, 0.10))
    ridge = srgb((0.08, 0.15, 0.07))
    rock = srgb((0.33, 0.30, 0.24))
    mix = smooth(0.3, 0.6, hh + 0.25 * (_n2(x, y, 6.0, ISEED + 42, 3) - 0.5))
    lc = cane * (1 - mix[..., None]) + forest[None, :] * mix[..., None]
    # the gorges' forest: the south-west massif and its slopes dark and unbroken; the plateau olive and settled
    gorge = np.clip(_bump(al, ac, -1.35, -0.85, 0.75) * 1.3, 0, 1) * smooth(0.05, 0.25, hh)
    lc = lc * (1 - 0.8 * gorge[..., None]) + forest[None, :] * (0.8 * gorge[..., None])
    plateau = smooth(0.30, 0.55, np.clip(1.0 - e, 0, 1)) * (1 - gorge) * (1 - smooth(0.5, 0.8, hh))
    lc = lc * (1 - 0.55 * plateau[..., None]) + srgb((0.31, 0.37, 0.21))[None, :] * (0.55 * plateau[..., None])
    lc = lc * (1 - smooth(0.55, 0.85, hh)[..., None]) + ridge[None, :] * smooth(0.55, 0.85, hh)[..., None]
    lc = lc * (1 - smooth(1.0, 1.25, hh)[..., None]) + rock[None, :] * smooth(1.0, 1.25, hh)[..., None]
    town = 0.65 * (_bump(al, ac, 1.0, -1.05, 0.22) + 0.7 * _bump(al, ac, -0.45, -0.35, 0.2) + 0.5 * plateau * smooth(0.55, 0.75, _n2(x, y, 9.0, ISEED + 44, 2))) \
        * smooth(0.5, 0.8, _n2(x, y, 30.0, ISEED + 41, 2))
    lc = lc * (1 - town[..., None]) + srgb((0.50, 0.47, 0.42))[None, :] * town[..., None]
    lc = lc * (1 - 0.45 * valley[..., None]) + srgb((0.07, 0.15, 0.08))[None, :] * (0.45 * valley[..., None])
    beach = smooth(-0.03, -0.005, d) * (1 - smooth(0.25, 0.6, hh))
    lc = lc * (1 - beach[..., None]) + srgb((0.80, 0.75, 0.60))[None, :] * beach[..., None]
    # relief: lit from the north-west, so the ridges' far sides are in shade
    shade = np.clip(1.0 + (hx * 0.6 - hy * 0.6) * 0.55, 0.55, 1.35)
    lc = lc * shade[..., None]
    rgb = sea * (1 - land[..., None]) + lc * land[..., None]
    return rgb, land, shallow


def planet(w=2048, h=1024, ss=4):
    """The planet: open ocean everywhere, one small island; clouds. The island's pixels are supersampled ss x ss."""
    P, LON, LAT = sphere_points(w, h)
    ilon, ilat = math.radians(ISLAND_LON), math.radians(ISLAND_LAT)
    I = np.array([math.cos(ilat) * math.cos(ilon), math.cos(ilat) * math.sin(ilon), math.sin(ilat)])
    E = np.array([-math.sin(ilon), math.cos(ilon), 0.0])
    N = np.cross(I, E)
    ang = np.degrees(np.arccos(np.clip((P * I).sum(-1), -1, 1)))          # degrees from the island
    # the ocean: deep blue with broad slow variations (basins and rises), lighter over the island's bank
    deep = EB.fbm(P, 2.0, SEED + 50, octaves=5)
    shelf = SHELF_AMOUNT * np.exp(-(ang / SHELF_DEG) ** 2)
    col = srgb(OCEAN) * (0.85 + 0.3 * deep[..., None])
    col = col * (1 - shelf[..., None]) + srgb(SHELF) * shelf[..., None]
    land = np.zeros(ang.shape, np.float32)
    # the island, its reef and islets: every pixel within ISLAND_SIZE of it, supersampled (averaged in linear light)
    rows, cols = np.nonzero(ang < ISLAND_SIZE * 0.95)
    col = col.copy()
    acc = np.zeros((len(rows), 3))
    acc_land = np.zeros(len(rows))
    for sy in range(ss):
        for sx in range(ss):
            lon = (cols + (sx + 0.5) / ss) / w * 2 * math.pi - math.pi
            lat = math.pi / 2 - (rows + (sy + 0.5) / ss) / h * math.pi
            Q = np.stack([np.cos(lat) * np.cos(lon), np.cos(lat) * np.sin(lon), np.sin(lat)], -1)
            qi = Q @ I
            x = np.degrees((Q @ E) / qi)                       # gnomonic: degrees east and north of the island
            y = np.degrees((Q @ N) / qi)
            rgb, lnd, _ = island_colour(x, y, col[rows, cols])
            acc += np.clip(rgb, 0, 1) ** 2.2
            acc_land += lnd
    col[rows, cols] = (acc / (ss * ss)) ** (1 / 2.2)
    land[rows, cols] = acc_land / (ss * ss)
    save_rgb("T_EU_planet_C.png", col)

    # clouds: swirls by latitude (a calm band at the equator, storm tracks at mid latitudes), thinned round the island;
    # over the island a few clouds of its own: cumulus caught on its mountains.
    # (M_EU_Planet lets the cover drift but holds the island's neighbourhood still, so it stays as drawn here)
    warp = np.stack([EB.fbm(P, 3.0, SEED + 60 + k, octaves=3) - 0.5 for k in range(3)], -1)
    Q = P + warp * 0.35
    c = EB.fbm(Q * np.array([1.0, 1.0, 2.2]), 4.0, SEED + 63, octaves=6)
    latd = np.degrees(LAT)
    belt = 0.45 + 0.25 * np.exp(-((np.abs(latd) - 45) / 18) ** 2) + 0.15 * np.exp(-(latd / 8) ** 2)
    cover = smooth(0.62 - 0.25 * belt, 0.85 - 0.2 * belt, c)
    cover *= smooth(ISLAND_SIZE * 0.55, ISLAND_SIZE * 2.0, ang)
    near = ang < ISLAND_SIZE * 1.2
    x = np.degrees((P[near] @ E) / np.maximum(P[near] @ I, 0.2))
    y = np.degrees((P[near] @ N) / np.maximum(P[near] @ I, 0.2))
    hgt = island_height(x, y)[0]
    puffs = smooth(0.58, 0.78, _n2(x, y, 7.0, ISEED + 80, 3))
    oro = puffs * smooth(0.45, 0.8, hgt) * 0.6                        # on the mountains
    cover[near] = np.maximum(cover[near], np.clip(oro, 0, 1))
    # G: the lights on the island's night side: the harbour town on the north-west coast, smaller towns round the
    # coast and on the plateau, a faint glow over the settled lowlands; nothing at sea. B: land (M_EU_Planet: no glint)
    lights = np.zeros_like(cover)
    al = x * math.sin(ISLAND_TILT) + y * math.cos(ISLAND_TILT)
    ac = x * math.cos(ISLAND_TILT) - y * math.sin(ISLAND_TILT)
    towns = ((1.0, -1.05, 0.30, 1.0), (-0.45, -0.35, 0.25, 0.7), (1.9, 0.1, 0.18, 0.5), (-1.7, 1.0, 0.18, 0.5), (0.2, 1.25, 0.16, 0.45),
             (-2.1, -0.4, 0.15, 0.4), (1.3, 0.75, 0.14, 0.4), (-0.9, -1.35, 0.15, 0.45))
    lit = 0.12 * np.ones_like(al)
    for ta, tc, r, k in towns:
        lit = np.maximum(lit, k * np.exp(-((al - ta) ** 2 + (ac - tc) ** 2) / (r * r)))
    lights[near] = lit * land[near] * (1.0 - smooth(0.6, 1.0, hgt) * 0.8)
    save_rgb("T_EU_clouds.png", np.stack([cover, np.clip(lights, 0, 1), land], -1))


def main():
    os.makedirs(OUT, exist_ok=True)
    only = sys.argv[1:]
    for f in (paint, steel, concrete, algae, ice, planet):
        if not only or f.__name__ in only:
            f()


if __name__ == "__main__":
    main()
