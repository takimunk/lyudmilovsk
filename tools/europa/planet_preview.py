"""Pictures of the planet over Europa from its textures (docs/europa.md), without the engine: what M_EU_Planet draws.

    python3 tools/europa/planet_preview.py [out dir] [--sun lon,lat] [--size px] [--diameter deg]

  planet_disc.png       the disc as from Europa, the island toward us (orthographic, sunlit, clouds, the air's blue
                        toward the limb, the sun's glint off the sea and not off the land: M_EU_Planet's sums), on black
  planet_disc_view.png  the same at the size it has on a 1920 x 1080 screen with a 70-degree lens (diameter 26 deg)
  island_texels.png     the island's corner of T_EU_planet_C itself, each texel 8 x 8 pixels
  island_closeup.png    the island drawn from its generator straight (europa_textures.island_colour), 1 px = 0.01 deg

Reads textures/europa/T_EU_planet_C.png and T_EU_clouds.png (run tools/europa/europa_textures.py planet first).
"""
import math
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import europa_textures as ET  # noqa: E402

TEX = os.path.join(REPO, "textures", "europa")


def lin(a):
    return (a.astype(np.float32) / 255.0) ** 2.2


def sample(img, lon, lat):
    """Bilinear sample of an equirectangular image (lon 0 at the middle)."""
    h, w = img.shape[:2]
    u = (lon / (2 * math.pi) + 0.5) * w - 0.5
    v = (0.5 - lat / math.pi) * h - 0.5
    u0 = np.floor(u).astype(int)
    v0 = np.clip(np.floor(v).astype(int), 0, h - 2)
    fu, fv = (u - u0)[..., None], np.clip(v - v0, 0, 1)[..., None]
    u0 %= w
    u1 = (u0 + 1) % w
    return (img[v0, u0] * (1 - fu) * (1 - fv) + img[v0, u1] * fu * (1 - fv) + img[v0 + 1, u0] * (1 - fu) * fv
            + img[v0 + 1, u1] * fu * fv)


def disc(alb, clo, n, sun_lonlat):
    """The disc n x n, the island at the middle; returns linear rgb."""
    s = (np.arange(n) + 0.5) / n * 2 - 1
    X, Y = np.meshgrid(s, -s)
    r2 = X * X + Y * Y
    inside = r2 < 1
    Z = np.sqrt(np.clip(1 - r2, 0, 1))
    # the view frame: toward us = the island's direction, up = north
    ilon, ilat = math.radians(ET.ISLAND_LON), math.radians(ET.ISLAND_LAT - 20.0)     # the island a little above the middle
    I = np.array([math.cos(ilat) * math.cos(ilon), math.cos(ilat) * math.sin(ilon), math.sin(ilat)])
    E = np.array([-math.sin(ilon), math.cos(ilon), 0.0])
    N = np.cross(I, E)
    P = X[..., None] * E + Y[..., None] * N + Z[..., None] * I
    lon = np.arctan2(P[..., 1], P[..., 0])
    lat = np.arcsin(np.clip(P[..., 2], -1, 1))
    a = sample(alb, lon, lat)
    c4 = sample(clo, lon, lat)
    c, town, land = c4[..., 0], c4[..., 1], c4[..., 2]
    slon, slat = (math.radians(v) for v in sun_lonlat)
    L = np.array([math.cos(slat) * math.cos(slon), math.cos(slat) * math.sin(slon), math.sin(slat)])
    ndl = (P * L).sum(-1)
    V = I
    surf = a * (1 - c[..., None]) + np.array([0.93, 0.94, 0.96]) * c[..., None]
    sun = np.array([12.7, 10.5, 8.6]) / 12.7
    col = surf * sun * np.clip(ndl, 0, 1)[..., None]
    mu = np.clip((P * V).sum(-1), 0, 1)
    col += np.array([0.05, 0.11, 0.26]) * sun * np.clip(ndl + 0.1, 0, 1)[..., None] * (0.6 + 0.8 * (1 - mu))[..., None]
    H = (L + V) / np.linalg.norm(L + V)
    col += sun * (np.clip((P * H).sum(-1), 0, 1) ** 160 * (1 - c) * (1 - land) * 0.35 * (ndl > 0))[..., None]
    night = 1 - ET.smooth(-0.12, 0.04, ndl)
    col += np.array([1.0, 0.62, 0.3]) * (town * night * (1 - c) * 0.05)[..., None]
    return col * inside[..., None]


def tonemap(x, expo=1.4):
    x = x * expo
    m = x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14)
    return (np.clip(m, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype(np.uint8)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    out = args[0] if args else os.path.join(REPO, "Saved", "Europa")
    os.makedirs(out, exist_ok=True)
    sun = (ET.ISLAND_LON - 35.0, ET.ISLAND_LAT - 30.0)
    if "--sun" in sys.argv:
        sun = tuple(float(v) for v in sys.argv[sys.argv.index("--sun") + 1].split(","))
    alb = lin(np.asarray(Image.open(os.path.join(TEX, "T_EU_planet_C.png")).convert("RGB")))
    clo = np.asarray(Image.open(os.path.join(TEX, "T_EU_clouds.png")).convert("RGB")).astype(np.float32) / 255.0
    Image.fromarray(tonemap(disc(alb, clo, 1000, sun))).save(os.path.join(out, "planet_disc.png"))
    # on screen: 26 degrees of a 70-degree lens over 1920 px
    px = int(round(1920 * math.tan(math.radians(13)) / math.tan(math.radians(35))))
    Image.fromarray(tonemap(disc(alb, clo, px, sun))).save(os.path.join(out, "planet_disc_view.png"))
    # the island's texels
    h, w = alb.shape[:2]
    cx = int((ET.ISLAND_LON / 360.0 + 0.5) * w)
    cy = int((0.5 - ET.ISLAND_LAT / 180.0) * h)
    half_w = int(ET.ISLAND_SIZE * 1.1 / math.cos(math.radians(ET.ISLAND_LAT)) / 360.0 * w)
    half_h = int(ET.ISLAND_SIZE * 1.1 / 180.0 * h)
    crop = np.asarray(Image.open(os.path.join(TEX, "T_EU_planet_C.png")).convert("RGB"))[cy - half_h:cy + half_h, cx - half_w:cx + half_w]
    Image.fromarray(crop).resize((crop.shape[1] * 8, crop.shape[0] * 8), Image.NEAREST).save(os.path.join(out, "island_texels.png"))
    # the generator itself
    n = 800
    s = np.linspace(-4.0, 4.0, n)
    X, Y = np.meshgrid(s, -s)
    deep = np.broadcast_to(ET.srgb(ET.OCEAN), X.shape + (3,))
    rgb, _, _ = ET.island_colour(X, Y, deep)
    Image.fromarray((np.clip(rgb, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, "island_closeup.png"))
    print("wrote", out)


if __name__ == "__main__":
    main()
