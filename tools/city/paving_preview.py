"""Offline look at M_CityProp's paving (unreal/scripts/make_city_materials.py COLOR, kinds 1 slabs and 2 setts): a
numpy port, old and new, on a patch of promenade seen from above and at a raking street-level angle (a simple
perspective resample of the top view). Keep the constants in step with the HLSL. Called by surface_preview.py.
"""
import os

import numpy as np
from surface_preview import pair, smooth


def Hs(c):
    v = np.sin(c[..., 0] * 127.1 + c[..., 1] * 311.7) * 43758.5453
    return v - np.floor(v)


def Ns(p):
    i = np.floor(p)
    f = p - i
    f = f * f * (3 - 2 * f)
    a, b, c, d = Hs(i), Hs(i + [1, 0]), Hs(i + [0, 1]), Hs(i + [1, 1])
    x0 = a + (b - a) * f[..., 0]
    x1 = c + (d - c) * f[..., 0]
    return x0 + (x1 - x0) * f[..., 1]


def edge(uv, c, o):
    g = uv / np.array(c)
    g = np.stack([g[..., 0] + o * np.floor(g[..., 1]), g[..., 1]], -1)
    cell = np.floor(g)
    f = g - cell
    d = np.minimum(f, 1 - f) * np.array(c)
    return np.minimum(d[..., 0], d[..., 1]), cell, f


def crack(f, c, k, k2):
    a = k2 * 6.2832
    n = np.stack([np.cos(a), np.sin(a)], -1)
    p0 = np.stack([0.3 + 0.4 * ((k * 13.7) % 1.0), 0.3 + 0.4 * ((k * 71.3) % 1.0)], -1)
    wob = (Ns(f * 9.0 + (k * 50.0)[..., None]) - 0.5) * 0.06 + (Ns(f * 31.0 + (k2 * 40.0)[..., None]) - 0.5) * 0.015
    d = np.abs((((f - p0) * np.array(c)) * n).sum(-1) + wob)
    return np.where(k < 0.86, 0.0, 1.0 - smooth(0.0012, 0.0035, d))


def colour(vc_lin, kind, t, UV, WP, after=True):
    c = np.broadcast_to(vc_lin, UV.shape[:-1] + (3,)).copy()
    wp = WP[..., :2] * 0.01
    life = smooth(0.42, 0.78, Ns(wp * 0.35 + 21.0))
    moss = np.array([0.045, 0.07, 0.02]) + (np.array([0.10, 0.12, 0.035]) - np.array([0.045, 0.07, 0.02])) * Ns(UV * 11.0)[..., None]
    if kind == 1:
        e, cell, f = edge(UV, (t, t), 0.0 if t >= 1.0 else 0.5)
        j = 1.0 - smooth(0.012 * 0.4, 0.012, e)
        idd = cell + np.floor(wp * 0.001)
        tone = Hs(idd) - 0.5
        c *= (1.0 + tone * 0.14)[..., None]
        if after:
            hw = Hs(idd + 5.3)[..., None]
            c *= np.array([0.985, 1.0, 1.015]) + (np.array([1.04, 1.0, 0.95]) - np.array([0.985, 1.0, 1.015])) * hw
            c *= np.where(Hs(idd + 9.1) > 0.93, 1.09, 1.0)[..., None]
            c *= (0.955 + 0.09 * Ns(UV * 23.0 + idd * 7.0))[..., None]
        c *= (1.0 - 0.07 * smooth(0.55, 0.9, Ns(UV * 3.1 + 7.0)))[..., None]
        if after:
            c *= (1.0 + 0.10 * (1.0 - smooth(0.012, 0.035, e)) * smooth(0.62, 0.70, Ns(UV * 18.0)))[..., None]
            c *= (1.0 - 0.45 * crack(f, (t, t), Hs(idd + 2.7), Hs(idd + 4.4)))[..., None]
            jc = c * 0.45 + (moss - c * 0.45) * life[..., None]
            c = c + (jc - c) * j[..., None]
        else:
            c *= (1.0 - 0.55 * j)[..., None]
    else:
        e, cell, f = edge(UV, (t * 1.6, t), 0.5)
        j = 1.0 - smooth(0.012 * 0.4, 0.012, e)
        c *= (1.0 + (Hs(cell) - 0.5) * 0.35)[..., None]
        if after:
            hw = Hs(cell + 3.3)[..., None]
            c *= np.array([0.97, 1.0, 1.03]) + (np.array([1.05, 0.99, 0.96]) - np.array([0.97, 1.0, 1.03])) * hw
            c *= (0.9 + 0.2 * Ns(UV * 41.0))[..., None]
            jc = c * 0.4 + (moss - c * 0.4) * life[..., None]
            c = c + (jc - c) * j[..., None]
        else:
            c *= (1.0 - 0.6 * j)[..., None]
    c *= (0.94 + 0.12 * Ns(wp * 0.13 + 3.0))[..., None]
    return c


def lin(rgb):
    c = np.array(rgb, float)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def main(out):
    ppm = 60
    # a promenade patch from above: 1 m slabs (pale concrete) with a granite sett band through it
    size = (16.0, 12.0)
    w, h = int(size[0] * ppm), int(size[1] * ppm)
    U, V = np.meshgrid((np.arange(w) + 0.5) / ppm, (np.arange(h)[::-1] + 0.5) / ppm)
    UV = np.stack([U, V], -1)
    WP = np.stack([U * 100 + 125000, V * 100 + 90000, np.zeros_like(U)], -1)
    slab = lin((0.72, 0.70, 0.66))
    granite = lin((0.55, 0.52, 0.50))
    band = (V > 5.0) & (V < 7.4)
    imgs = []
    for after in (False, True):
        a = colour(slab, 1, 1.0, UV, WP, after)
        b = colour(granite, 2, 0.12, UV, WP, after)
        c = np.where(band[..., None], b, a) * 1.6
        imgs.append(c)
    pair(imgs, ["promenade from above, before", "after"], os.path.join(out, "paving_top.png"))
    # street level: the same ground in perspective (eye 1.7 m, looking along +y)
    W2, H2 = 960, 420
    imgs2 = []
    for c in imgs:
        src = c
        xs = (np.arange(W2) - W2 / 2) / (W2 / 2)
        ys = (np.arange(H2) + 1) / H2 * 0.55              # screen rows below the horizon
        X, Yr = np.meshgrid(xs, ys)
        dist = 1.7 / np.maximum(Yr, 1e-3)                 # metres ahead
        gx = 8.0 + X * dist * 0.9
        gy = 0.2 + dist
        ok = (gx >= 0) & (gx < size[0]) & (gy >= 0) & (gy < size[1])
        ix = np.clip((gx * ppm).astype(int), 0, w - 1)
        iy = np.clip(h - 1 - (gy * ppm).astype(int), 0, h - 1)
        img = np.where(ok[..., None], src[iy, ix], np.array([0.55, 0.65, 0.8]))
        fog = smooth(4.0, 14.0, dist)[..., None] * 0.25
        imgs2.append(img * (1 - fog) + np.array([0.6, 0.65, 0.72]) * fog)
    pair(imgs2, ["street level, before", "after"], os.path.join(out, "paving_street.png"))
