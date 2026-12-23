#!/usr/bin/env python3
"""Texture atlases of the residents: every skin, garment, hairstyle, eye and accessory texture in four shared maps.

    Blender -b -P blender/residents/atlases.py -- [--tile 512] [--skin-tile 1024] [--out blender/residents/atlases]
    python3 blender/residents/atlases.py [...]       (the Mac: Blender's python has no Pillow; accessories.py's tiles
                                                     are numpy + Pillow, its Blender imports get stand-ins)
    (needs the scan: wardrobe_scan.py; the accessories' tiles come from accessories.py.make_tiles. If accessories.py
    doesn't import this stops rather than write atlases with no accessory tiles)

All residents share four materials, one per atlas: Skin, Cloth, Hair (alpha-tested strands, beards, string bags) and
Eyes (irises, teeth, tongue). Each source texture gets a tile (tile px square, pad px of its own colour around it); a
mesh's UVs are squeezed into its tile (layout.json: tile rect u0 v0 u1 v1, UV origin bottom left).

What the game shader does with a texel T (docs/residents.md): colour = lerp(T, T * 2 * tint, amount * mask) with tint
and amount from the mesh's UV channels 1-2 and mask = T.a on Cloth (1 elsewhere). So:
- tinted cloth (wardrobe.py slots with a palette): grey detail, linear luminance with mean 0.5 per slot, alpha 255;
  logos/prints painted out first where the garment says `clean`; texels of the `keep_texels` family keep their colour
  with alpha 0;
- kept cloth (slots "keep*", shoes as painted): the original colour, alpha 0;
- hair, eyebrows, eyelashes, beards: grey detail, alpha = the strands;
- skin, eyes, teeth, tongue: the original colour (skin's tone comes from the tint).
Texels no face uses are filled from their neighbours, so mip maps don't bleed the sources' magenta/black backgrounds in.
"""
import argparse
import glob
import json
import hashlib
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import wardrobe as W  # noqa: E402

SCAN = os.path.join(HERE, "cache", "wardrobe")
# the close-up pass (build 8, docs/residents.md "Close-up pass"): RES_NEXT=1 or --next repaints the lids; the layout
# (and so the layout id the models point into) is the same either way, the default atlases are build 7's
NEXT = os.environ.get("RES_NEXT", "") == "1" or "--next" in sys.argv
SECTIONS = ("Skin", "Cloth", "Hair", "Eyes")


# ---------------------------------------------------------------------------------------------- colour

def to_linear(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def to_srgb(c):
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)


def luminance(lin):
    return lin[..., 0] * 0.2126 + lin[..., 1] * 0.7152 + lin[..., 2] * 0.0722


def hsv(rgb):
    mx = rgb.max(-1)
    mn = rgb.min(-1)
    d = mx - mn
    s = np.where(mx > 1e-6, d / np.maximum(mx, 1e-6), 0.0)
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    dd = np.maximum(d, 1e-6)
    h = np.where(mx == r, (60 * (g - b) / dd) % 360, np.where(mx == g, 60 * (b - r) / dd + 120, 60 * (r - g) / dd + 240))
    return h, s, mx


def from_hsv(h, s, v):
    """hsv() back: h in degrees, s and v 0..1 -> rgb."""
    h = (h % 360) / 60.0
    i = np.floor(h).astype(int) % 6
    f = h - np.floor(h)
    p, q, t = v * (1 - s), v * (1 - s * f), v * (1 - s * (1 - f))
    r = np.choose(i, [v, q, p, p, t, v])
    g = np.choose(i, [t, v, v, q, p, p])
    b = np.choose(i, [p, p, t, v, v, q])
    return np.stack([r, g, b], -1)


# irises whose MakeHuman colour reads wrong in the game: (hue the iris turns to, saturation x, value x). MakeHuman's
# "brown" is a saturated red (hue 8, saturation 0.98): 378 of the 899 townsfolk had red, albino-like eyes in the
# close-ups (2026-12-22, people-1222_tools/town); "deepblue" is violet (hue 251).
IRIS_FIX = {"brown": (24.0, 0.72, 0.85), "deepblue": (222.0, 1.0, 1.0)}


def iris_fix(tile, rule):
    """Turns the iris (the saturated texels; the sclera has saturation ~0.03) of an eye tile to the rule's hue."""
    hue, ks, kv = rule
    rgb = tile[..., :3]
    h, s, v = hsv(rgb)
    w = np.clip((s - 0.2) / 0.15, 0.0, 1.0) * (v > 0.03)
    if not (w > 0.5).any():
        return tile
    # rotate the iris's hues so their median lands on the rule's hue (keeps the fibres' variation)
    hh = h[w > 0.5]
    med = float(np.degrees(np.arctan2(np.sin(np.radians(hh)).mean(), np.cos(np.radians(hh)).mean())))
    new = from_hsv(h + (hue - med), np.clip(s * ks, 0, 1), np.clip(v * kv, 0, 1))
    out = tile.copy()
    out[..., :3] = rgb * (1 - w[..., None]) + new * w[..., None]
    return out


def gutter_fill(tile, thresh=0.1):
    """A plain tile's black background (teeth: islands on black) filled from its islands, so mips don't darken them."""
    used = soft_blur((tile[..., :3].max(-1) > thresh).astype(np.float32), 1) > 0.5     # no lone dark specks
    if used.all() or not used.any():
        return tile
    out = tile.copy()
    out[..., :3] = fill_empty(tile[..., :3], grow(used, 1) & used)
    return out


def grey_detail(rgb, mask):
    """sRGB texels -> sRGB grey whose linear value has mean 0.5 over mask (relative contrast kept, tamed when dark)."""
    L = luminance(to_linear(rgb))
    m = float(L[mask].mean()) if mask.any() else 0.5
    d = 0.5 * L / max(m, 1e-4)
    if m < 0.03:                                   # a near-black source: its noise would turn into stripes
        d = 0.5 + (d - 0.5) * (m / 0.03)
    d = np.clip(d, 0.12, 1.0)
    g = to_srgb(d)
    return np.stack([g, g, g], -1)


# --------------------------------------------------------------------------------------------- filters

def box_blur(a, r):
    """Box blur of radius r along both axes (edges clamped); a is HxW or HxWxC."""
    if r <= 0:
        return a
    out = a
    for axis in (0, 1):
        pad = [(0, 0)] * out.ndim
        pad[axis] = (r + 1, r)
        p = np.pad(out, pad, mode="edge")
        c = np.cumsum(p, axis=axis)
        n = out.shape[axis]
        hi = np.take(c, np.arange(2 * r + 1, 2 * r + 1 + n), axis=axis)
        lo = np.take(c, np.arange(0, n), axis=axis)
        out = (hi - lo) / (2 * r + 1)
    return out


def soft_blur(a, r):
    for _ in range(3):
        a = box_blur(a, r)
    return a


def norm_blur(rgb, good, r):
    """Blur of rgb over the good texels only (normalised convolution)."""
    w = good.astype(np.float32)
    num = soft_blur(rgb * w[..., None], r)
    den = soft_blur(w, r)
    return num / np.maximum(den[..., None], 1e-6), den


def grow(mask, px):
    m = mask.copy()
    for _ in range(px):
        m = m | np.roll(m, 1, 0) | np.roll(m, -1, 0) | np.roll(m, 1, 1) | np.roll(m, -1, 1)
    return m


def fill_empty(rgb, filled, iters=48):
    """Pushes colours of filled texels out into the empty ones (then the mean)."""
    rgb = rgb.copy()
    f = filled.copy()
    for _ in range(iters):
        if f.all():
            break
        acc = np.zeros_like(rgb)
        cnt = np.zeros(f.shape, np.float32)
        ff = f.astype(np.float32)
        for sh in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            acc += np.roll(rgb * ff[..., None], sh, (0, 1))
            cnt += np.roll(ff, sh, (0, 1))
        new = (cnt > 0) & ~f
        rgb[new] = acc[new] / cnt[new][:, None]
        f = f | new
    if (~f).any() and f.any():
        rgb[~f] = rgb[f].mean(0)
    return rgb


def clean_prints(rgb, mask):
    """Paints logos and prints out of a slot: texels far from the slot's usual colour get the colour around them."""
    if not mask.any():
        return rgb
    med = np.median(rgb[mask], axis=0)
    dev = np.abs(rgb - med).max(-1)
    out = grow(mask & (dev > 0.16), 3) & mask
    good = mask & ~out
    if not out.any() or not good.any():
        return rgb
    fill, _ = norm_blur(rgb, good, 6)
    far, den = norm_blur(rgb, good, 24)
    fill = np.where((soft_blur(good.astype(np.float32), 6) > 0.05)[..., None], fill, far)
    rgb = rgb.copy()
    rgb[out] = fill[out]
    return rgb


def keep_mask(rgb, rule):
    h, s, v = hsv(rgb)
    if rule == "white":
        m = (s < 0.25) & (v > 0.55)
    elif rule == "maroon":
        m = ((h < 25) | (h > 315)) & (s > 0.25) & (v > 0.08)
    else:
        raise ValueError("keep_texels rule %s" % rule)
    # whole pieces, not speckles: close the gaps between stripes, drop lone texels
    m = soft_blur(m.astype(np.float32), 4) > 0.3
    return m


# ---------------------------------------------------------------------------------------------- tiles

def load(path, size=None):
    im = Image.open(path).convert("RGBA")
    if size and im.size != (size, size):
        rgb = im.convert("RGB").resize((size, size), Image.LANCZOS)
        a = im.getchannel("A").resize((size, size), Image.LANCZOS)
        rgb.putalpha(a)
        im = rgb
    return np.asarray(im, dtype=np.float32) / 255.0


def load_mask(path, size):
    im = Image.open(path).convert("L")
    if im.size != (size, size):
        im = im.resize((size, size), Image.BILINEAR)
    return np.asarray(im) > 96


def cloth_wear(grey, mask, seed_name, seam=0.22, fade=0.07):
    """Worn cloth in a tinted slot's grey detail (no new texture memory): darker seams and hems (the edges of the UV
    islands, where the pieces are sewn: up to `seam` darker a few texels in) and a slow, uneven fading over the
    pieces (+-`fade`); the slot's linear mean stays 0.5, so the tint still is the garment's mean colour."""
    if not mask.any():
        return grey
    h, w = mask.shape
    L = to_linear(grey[..., 0])
    m = mask.astype(np.float32)
    r = max(1, int(round(h / 256)))                 # ~2 texels at 512 px
    inner = soft_blur(m, r)                          # 1 deep inside a piece, falling towards its edges
    edge = np.clip(1.0 - (inner - 0.5) * 2.0, 0.0, 1.0) * m
    rs = np.random.RandomState(int(hashlib.sha1(seed_name.encode()).hexdigest()[:8], 16))
    noise = soft_blur(rs.rand(h, w).astype(np.float32), max(2, h // 48))
    noise = (noise - noise.mean()) / max(noise.std(), 1e-6)
    out = L * (1.0 - seam * edge) * (1.0 + fade * np.clip(noise, -2.5, 2.5) / 2.5)
    mean = float(out[mask].mean())
    if mean > 1e-4:
        out = out * (float(L[mask].mean()) / mean)
    g = to_srgb(np.clip(out, 0.0, 1.0))
    res = grey.copy()
    res[mask] = np.stack([g, g, g], -1)[mask]
    return res


def garment_tile(info, size):
    g = W.GARMENTS[info["name"]]
    src = load(info["texture_abs"], size)
    rgb = src[..., :3].copy()
    out_rgb = rgb.copy()
    alpha = np.zeros(rgb.shape[:2], np.float32)
    used = np.zeros(rgb.shape[:2], bool)
    pal = g.get("palettes", {})
    clean = g.get("clean", {})
    for slot, mp in sorted(info.get("masks", {}).items()):
        m = grow(load_mask(os.path.join(SCAN, mp), size), 2) & ~used
        used |= m
        if slot.startswith("keep") or slot not in pal:
            continue                                      # as painted, alpha 0
        work = clean_prints(rgb, m) if clean.get(slot) else rgb
        keep = keep_mask(work, g["keep_texels"]) & m if g.get("keep_texels") else np.zeros_like(m)
        tint = m & ~keep
        d = cloth_wear(grey_detail(work, tint), tint, info["name"] + ":" + slot)
        out_rgb[tint] = d[tint]
        alpha[tint] = 1.0
    out_rgb = fill_empty(out_rgb, used)
    alpha = np.where(used, alpha, fill_empty(alpha[..., None].repeat(3, -1), used)[..., 0])
    return np.concatenate([out_rgb, alpha[..., None]], -1)


def strands_tile(path, size):
    src = load(path, size)
    a = src[..., 3]
    m = a > 0.05
    d = grey_detail(src[..., :3], m & (a > 0.5)) if m.any() else src[..., :3]
    rgb = fill_empty(np.where(m[..., None], d, 0.0), m)
    return np.concatenate([rgb, a[..., None]], -1)


# ---------------------------------------------------------------------------------------------- hair tiles

# UV rects (u0, v0 from the top, u1, v1) of curl patches that many square cards of a style share: their solid
# corners showed as a grid of squares (afro01's outer curls)
HAIR_CARD_PATCHES = {"afro01": [(0.035, 0.530, 0.130, 0.672)]}
# strips that every upright card of a style maps whole (u0, v0 from the top, u1, v1): their solid root band and cut
# ends showed as a grid of dark lines over the head (afro01: 338 cards on its bottom strip)
HAIR_CARD_STRIPS = {"afro01": [(0.0, 0.69, 1.0, 1.0)]}


# NEXT: styles whose tile's own low-frequency shading is evened out (share of it taken away), hair_tile_fix
HAIR_EVEN = {"bob02": 0.85, "bob01": 0.6}
# NEXT: styles whose strips' solid area grows into their own soft fringe (px at a 512 tile; the grey from the solid
# neighbours): bob02's strips ended at the 0.5 clip a few texels short of their polygons, and the gap between two
# strips showed the layer under them in their shadow, a dark line along every strip edge (ribs from behind in a low
# sun, a seam along the crown parting where the strips meet). (Growing only into texels with some alpha left short
# dashes of the line where the fringe is cut off hard.)
HAIR_DILATE = {"bob02": 4}


def _hair_noise(shape, seed, sx, sy):
    """Zero-mean unit-std noise blurred by gaussian sigmas sx (columns) and sy (rows), in px."""
    r = np.random.default_rng(seed)
    a = r.standard_normal(shape)
    fy = np.fft.fftfreq(shape[0])[:, None]
    fx = np.fft.fftfreq(shape[1])[None, :]
    g = np.exp(-2 * np.pi ** 2 * ((sx * fx) ** 2 + (sy * fy) ** 2))
    a = np.fft.ifft2(np.fft.fft2(a) * g).real
    return (a - a.mean()) / (a.std() + 1e-9)


def hair_tile_fix(name, tile):
    """A hairstyle's grey-detail tile, less like a helmet: strand-to-strand variation (thin streaks along the strands
    and broad lighter/darker locks, mean kept, so the tint reads as hair rather than paint), more of the source's own
    detail where it is near-flat (afro01's dark cap), and card patches shared by many square cards faded to an
    irregular edge (no grid of squares)."""
    out = tile.copy()
    h, w = tile.shape[:2]
    a = tile[..., 3]
    m = a > 0.5
    if not m.any():
        return out
    lin = np.clip(tile[..., 0], 0, 1) ** 2.2
    mean = float(lin[m].mean())
    seed = sum(map(ord, name))
    curly = name.startswith("afro")
    # local contrast where the source is near-flat
    base = norm_blur(lin[..., None], m, max(2, w // 128))[0][..., 0]
    det = lin - base
    sd = float(det[m].std()) / max(mean, 1e-4)
    if sd < 0.22:
        lin = base + det * min(3.0, 0.22 / max(sd, 1e-3))
    if NEXT and name in HAIR_EVEN:
        # NEXT: the source's own shading (dark roots on bob02's strips, so a dark seam along the crown parting where
        # they meet; dark lows in bob01's shell) evened out to the mean over ~1/20 of the tile: the engine shades
        lo = norm_blur(lin[..., None], m, max(4, w // 20))[0][..., 0]
        gain = np.clip(mean / np.maximum(lo, 1e-4), 0.7, 2.5)
        lin = lin * (1 + HAIR_EVEN[name] * (gain - 1))
    # strands and locks
    if curly:
        var = 0.12 * _hair_noise((h, w), seed, 2.5, 2.5) + 0.10 * _hair_noise((h, w), seed + 1, w / 40, w / 40)
    else:
        var = 0.10 * _hair_noise((h, w), seed, 0.8, w / 18) + 0.09 * _hair_noise((h, w), seed + 1, w / 60, w / 9)
    lin = np.clip(lin * (1 + var), 0, None)
    lin *= mean / max(float(lin[m].mean()), 1e-6)
    g = np.clip(lin, 0.0, 1.0) ** (1 / 2.2)
    out[..., 0] = out[..., 1] = out[..., 2] = np.where(m | (a > 0.05), g, tile[..., 0])
    if NEXT and name in HAIR_DILATE:
        solid = out[..., 3] > 0.5
        for _ in range(max(1, int(round(HAIR_DILATE[name] * w / 512)))):
            acc = np.zeros((h, w))
            cnt = np.zeros((h, w))
            for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                ss = np.roll(np.roll(solid, dy, 0), dx, 1)
                acc += np.where(ss, np.roll(np.roll(out[..., 0], dy, 0), dx, 1), 0.0)
                cnt += ss
            new = ~solid & (cnt > 0)
            g = acc / np.maximum(cnt, 1)
            for c in range(3):
                out[..., c] = np.where(new, g, out[..., c])
            out[..., 3] = np.where(new, np.maximum(out[..., 3], 0.75), out[..., 3])
            solid |= new
    for (u0, v0, u1, v1) in HAIR_CARD_PATCHES.get(name, []):
        y0, y1, x0, x1 = int(v0 * h), int(v1 * h), int(u0 * w), int(u1 * w)
        yy, xx = np.mgrid[y0:y1, x0:x1]
        ny = (yy - y0 + 0.5) / max(y1 - y0, 1)
        nx = (xx - x0 + 0.5) / max(x1 - x0, 1)
        edge = np.minimum(np.minimum(nx, 1 - nx), np.minimum(ny, 1 - ny))          # 0 at the border, 0.5 centre
        n = _hair_noise((h, w), seed + 7, 1.5, 1.5)[y0:y1, x0:x1]
        k = np.clip((edge + 0.06 * n - 0.04) / 0.20, 0, 1)
        out[y0:y1, x0:x1, 3] = a[y0:y1, x0:x1] * k * k * (3 - 2 * k)
    for (u0, v0, u1, v1) in HAIR_CARD_STRIPS.get(name, []):
        y0, y1, x0, x1 = int(v0 * h), int(v1 * h), int(u0 * w), int(u1 * w)
        yy, xx = np.mgrid[y0:y1, x0:x1]
        ny = (yy - y0 + 0.5) / max(y1 - y0, 1)                    # 0 tips (top) .. 1 roots (bottom)
        nx = (xx - x0 + 0.5) / max(x1 - x0, 1)
        n1 = _hair_noise((h, w), seed + 11, 2.0, 2.0)[y0:y1, x0:x1]
        n2 = _hair_noise((h, w), seed + 12, 6.0, 6.0)[y0:y1, x0:x1]
        ends = np.clip((np.minimum(nx, 1 - nx) + 0.03 * n2) / 0.10, 0, 1)        # card ends: ragged, not cut
        root = np.clip((1.0 - ny + 0.05 * n2) / 0.14, 0, 1)                      # the root band: thins out
        holes = np.clip(0.75 + 0.55 * n1 - 0.45 * _smooth_np(ny), 0, 1)          # the dense lower half: tufts
        k = ends * root * np.where(ny > 0.35, holes, 1.0)
        out[y0:y1, x0:x1, 3] = out[y0:y1, x0:x1, 3] * k
    return out


def _smooth_np(t):
    t = np.clip(t, 0, 1)
    return t * t * (3 - 2 * t)


def plain_tile(path, size, alpha=1.0):
    src = load(path, size)
    src[..., 3] = alpha
    return src


def accessory_tiles(size, tmp):
    """{tile: (rgba, section, tintable)} from accessories.py (bpy must import)."""
    try:
        import accessories as A
    except ImportError as e:
        if "bpy" not in str(e) and "mathutils" not in str(e) and "bmesh" not in str(e):
            sys.exit("atlases: accessories.py doesn't import (%s)" % e)
        # a python with Pillow but no bpy (the Mac: Blender's own python has no Pillow): make_tiles is numpy and
        # Pillow only, so accessories.py is imported with stand-ins for the Blender modules it imports at the top
        import types

        class _Stub(types.ModuleType):
            def __getattr__(self, n):
                return _Stub(n)

            def __call__(self, *a, **k):
                return _Stub("call")
        saved = {n: sys.modules.get(n) for n in ("bpy", "bmesh", "mathutils", "mathutils.bvhtree")}
        for n in saved:
            sys.modules[n] = _Stub(n)
        try:
            sys.modules.pop("accessories", None)
            import accessories as A
        finally:
            for n, m in saved.items():
                if m is None:
                    sys.modules.pop(n, None)
                else:
                    sys.modules[n] = m
            sys.modules.pop("accessories", None)        # never leave the stubbed module for a real bpy user
    except Exception as e:                                  # noqa: BLE001
        # atlases without them would drop the accessories' tiles and could move every other tile of a section
        sys.exit("atlases: accessories.py doesn't import (%s): run this with Blender (Blender -b -P atlases.py)" % e)
    # into the build's own folder too (accessories.TILE_DIR): the build reads them there, never makes them (Blender's
    # Python may have no Pillow)
    paths = A.make_tiles(A.TILE_DIR)
    out = {}
    if NEXT:
        # build 8's finer beard (accessories.beard_tile_next): the same place, its own file (the build's
        # cache/acc_tiles keep build 7's)
        from PIL import Image
        nd = os.path.join(os.path.dirname(A.TILE_DIR), "acc_tiles_next")
        os.makedirs(nd, exist_ok=True)
        a = A.beard_tile_next()
        paths["beard"] = os.path.join(nd, "acc_beard.png")
        Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(paths["beard"])
    for name, p in sorted(paths.items()):
        tintable = A.TILE_TINTABLE.get(name, True)
        src = load(p, size)
        has_alpha = float(src[..., 3].min()) < 0.99
        section = "Hair" if has_alpha else "Cloth"
        if tintable:
            m = src[..., 3] > 0.05
            rgb = grey_detail(src[..., :3], m)
            rgb = fill_empty(np.where(m[..., None], rgb, 0.0), m) if has_alpha else rgb
            src = np.concatenate([rgb, src[..., 3:4] if has_alpha else np.ones_like(src[..., 3:4])], -1)
        elif section == "Cloth":
            src[..., 3] = 0.0
        out[name] = (src, section, tintable)
    return out


# --------------------------------------------------------------------------------------------- packing

def grid(n):
    cols = 1
    while cols * cols < n:
        cols *= 2
    rows = 1
    while cols * rows < n:
        rows *= 2
    return cols, rows


def pack(tiles, size, pad):
    """tiles: [(key, rgba)] -> (atlas rgba, {key: [u0, v0, u1, v1]})."""
    cols, rows = grid(len(tiles))
    W_, H_ = cols * size, rows * size
    atlas = np.zeros((H_, W_, 4), np.float32)
    rects = {}
    inner = size - 2 * pad
    for i, (key, rgba) in enumerate(tiles):
        c, r = i % cols, i // cols
        u8 = (np.clip(rgba, 0, 1) * 255 + 0.5).astype(np.uint8)
        # colour and alpha apart: Pillow premultiplies RGBA when resampling (kept texels have alpha 0)
        rgb = Image.fromarray(u8[..., :3], "RGB").resize((inner, inner), Image.LANCZOS)
        a = Image.fromarray(u8[..., 3], "L").resize((inner, inner), Image.LANCZOS)
        small = np.concatenate([np.asarray(rgb, dtype=np.float32), np.asarray(a, dtype=np.float32)[..., None]], -1) / 255.0
        t = np.pad(small, ((pad, pad), (pad, pad), (0, 0)), mode="edge")
        atlas[r * size:(r + 1) * size, c * size:(c + 1) * size] = t
        x0, y0 = c * size + pad, r * size + pad
        rects[key] = [round(x0 / W_, 6), round(1 - (y0 + inner) / H_, 6), round((x0 + inner) / W_, 6), round(1 - y0 / H_, 6)]
    return atlas, rects


# skins whose colour balance is off next to the rest of their family: their chromaticity (mean linear colour at
# their own luminance) is matched to a sibling. MakeHuman's old african female is far redder than the other african
# skins (mean R/G 4.9 against 3.1): a lobster-red face in the previews.
SKIN_BALANCE = {"old_african_female": "middleage_african_female", "old_asian_male": "middleage_asian_male"}


def balance_to(tile, ref):
    """tile's linear colour scaled per channel so that its mean has ref's chromaticity at tile's own luminance."""
    lin, rl = to_linear(tile[..., :3]), to_linear(ref[..., :3])
    m, mr = lin.reshape(-1, 3).mean(0), rl.reshape(-1, 3).mean(0)
    gain = mr / np.maximum(m, 1e-6) * (float(luminance(m)) / max(float(luminance(mr)), 1e-6))
    out = tile.copy()
    out[..., :3] = to_srgb(np.clip(lin * gain, 0.0, 1.0))
    return out


# ----------------------------------------------------------------------------------- skin paint-over
# MakeHuman's skins are flat 512 px paintings: the same pink everywhere, lips barely there, no blush, no pores; in the
# game they read as wax. Every skin tile gets a soft, painted-looking layer baked in UV space: warmth on the cheeks, the
# nose tip, the ears and the chin, lip colour, shading in the eyelid creases and under the eyes, pores and mottling at
# low amplitude, for grown men a cooler jaw (stubble shadow), for old skins age spots and deeper creases, freckles on
# two young skins, a couple of moles. Places are found in 3D: every texel gets the base mesh's position (MakeHuman's
# base.obj, whose UV layout all MakeHuman skins share), the regions are blobs and curves around landmarks of the base
# mesh (decimetres, y up, +z the face's front, x to the left). Defined in 3D, the layer crosses the UV seams (neck,
# behind the ears, the scalp) with no line. The atlas is shared, so this is per skin tile, not per person: a person's
# own warmth and tone ride the tint (looks.py skin_tint/skin_warm).

SKIN_LM = dict(eye=(0.31, 7.29), cheek=(0.52, 6.97, 1.30), nose=(0.0, 6.93, 1.66), chin=(0.0, 6.41, 1.48),
               mouth_y=6.628, mouth_w=0.27, lip_h=0.085)


def base_obj_path():
    """MakeHuman's base mesh (MPFB's data/3dobjs/base.obj): MPFB's services with bpy, else the usual places."""
    cands = []
    try:
        sys.path.insert(0, os.path.join(HERE, "..", "humans"))
        import mpfb_pipeline as P
        cands.append(os.path.join(P.services()["LocationService"].get_mpfb_data("3dobjs"), "base.obj"))
    except Exception:                                               # noqa: BLE001 (no bpy: python3 atlases.py)
        pass
    home = os.path.expanduser("~")
    cands += sorted(glob.glob(os.path.join(home, ".config", "blender", "*", "extensions", "*", "mpfb", "data", "3dobjs", "base.obj")))
    cands += sorted(glob.glob(os.path.join(home, "Library", "Application Support", "Blender", "*", "extensions", "*", "mpfb",
                                           "data", "3dobjs", "base.obj")))
    cands += sorted(glob.glob(os.path.join(HERE, "..", "..", "..", "vendor", "mpfb2", "src", "mpfb", "data", "3dobjs", "base.obj")))
    for p in cands:
        if os.path.isfile(p):
            return p
    return None


def skin_pos_map(n):
    """(pos HxWx3, covered HxW): the base mesh's body position at every texel of an n px skin texture."""
    path = base_obj_path()
    if not path:
        sys.exit("atlases: MakeHuman's base.obj not found (MPFB data/3dobjs): the skin paint-over needs it")
    V, VT, F, g = [], [], [], None
    with open(path, encoding="utf-8") as f:
        for line in f:
            if line.startswith("v "):
                V.append(line.split()[1:4])
            elif line.startswith("vt "):
                VT.append(line.split()[1:3])
            elif line.startswith("g "):
                g = line.split()[1]
            elif line.startswith("f ") and g == "body":
                F.append([tuple(int(a) for a in c.split("/")[:2]) for c in line.split()[1:]])
    V, VT = np.array(V, np.float64), np.array(VT, np.float64)
    pos = np.zeros((n, n, 3), np.float32)
    cov = np.zeros((n, n), bool)
    for f in F:
        for i in range(1, len(f) - 1):
            a, b, c = f[0], f[i], f[i + 1]
            uv = np.array([VT[a[1] - 1], VT[b[1] - 1], VT[c[1] - 1]]) * n
            uv[:, 1] = n - uv[:, 1]
            p = np.array([V[a[0] - 1], V[b[0] - 1], V[c[0] - 1]])
            x0, y0 = np.maximum(np.floor(uv.min(0) - 0.5).astype(int), 0)
            x1, y1 = np.minimum(np.ceil(uv.max(0) + 0.5).astype(int), n - 1)
            if x1 < x0 or y1 < y0:
                continue
            d = (uv[1, 0] - uv[0, 0]) * (uv[2, 1] - uv[0, 1]) - (uv[2, 0] - uv[0, 0]) * (uv[1, 1] - uv[0, 1])
            if abs(d) < 1e-12:
                continue
            xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            w1 = ((xs - uv[0, 0]) * (uv[2, 1] - uv[0, 1]) - (uv[2, 0] - uv[0, 0]) * (ys - uv[0, 1])) / d
            w2 = ((uv[1, 0] - uv[0, 0]) * (ys - uv[0, 1]) - (xs - uv[0, 0]) * (uv[1, 1] - uv[0, 1])) / d
            w0 = 1 - w1 - w2
            m = (w0 >= -0.02) & (w1 >= -0.02) & (w2 >= -0.02)
            if m.any():
                p3 = w0[..., None] * p[0] + w1[..., None] * p[1] + w2[..., None] * p[2]
                pos[y0:y1 + 1, x0:x1 + 1][m] = p3[m]
                cov[y0:y1 + 1, x0:x1 + 1][m] = True
    return pos, cov


def _hash3(ix, iy, iz, seed):
    h = (ix.astype(np.int64) * 73856093) ^ (iy.astype(np.int64) * 19349663) ^ (iz.astype(np.int64) * 83492791) ^ (seed * 2654435761)
    h = (h ^ (h >> 13)) * 1274126177
    h = h ^ (h >> 16)
    return (h & 0xFFFFFF).astype(np.float32) / float(0xFFFFFF)


def noise3(p, scale, seed):
    """Smooth value noise 0..1 of 3D positions (deterministic; seamless because it lives in 3D, not in UV)."""
    q = p * scale
    i = np.floor(q)
    f = q - i
    f = f * f * (3 - 2 * f)
    i = i.astype(np.int64)
    out = 0.0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (f[..., 0] if dx else 1 - f[..., 0]) * (f[..., 1] if dy else 1 - f[..., 1]) * (f[..., 2] if dz else 1 - f[..., 2])
                out = out + w * _hash3(i[..., 0] + dx, i[..., 1] + dy, i[..., 2] + dz, seed)
    return out


def _ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def _blob(p, c, r):
    q = (p - np.array(c, np.float32)) / np.array(r, np.float32)
    return np.exp(-(q * q).sum(-1))


def _seg_dist(x, y, a, b):
    """distance of the points (x, y) from the segment a-b (2D)."""
    ax, ay = a
    bx, by = b
    vx, vy = bx - ax, by - ay
    t = np.clip(((x - ax) * vx + (y - ay) * vy) / (vx * vx + vy * vy), 0, 1)
    return np.hypot(x - ax - t * vx, y - ay - t * vy)


def skin_paint(tile, name, pos, cov):
    """tile (HxWx4 sRGB 0..1) of the skin `name` (age_ancestry_sex[2]) with the paint-over baked in."""
    band, anc, sex = name.split("_")[:3]
    sex = "m" if sex.startswith("male") else "f"
    seed = sum(ord(c) * (i + 1) for i, c in enumerate(name))
    dark = anc == "african"
    old, mid = band == "old", band == "middleage"
    lin = to_linear(tile[..., :3]).astype(np.float32)
    P = pos
    p = pos.copy()
    p[..., 0] = np.abs(p[..., 0])                    # mirrored: both sides of the face alike
    x, y, z = p[..., 0], p[..., 1], p[..., 2]
    head = _ss(5.95, 6.25, y)                        # face/head layer fades out on the neck
    front = _ss(0.75, 1.15, z) * head
    one = np.ones_like(lin)

    def mul(field, k, col):
        """lin *= lerp(1, col, k * field) (col: linear multiplier)"""
        nonlocal lin
        lin = lin * (1 + (np.array(col, np.float32) - 1) * (k * field)[..., None])

    # ---- light skins: a little deeper and warmer overall (MakeHuman's read as white-grey under a bright sky)
    if not dark:
        overall = np.array([1.0, 0.94, 0.86] if anc == "asian" else [1.0, 0.95, 0.91], np.float32)
        lin = lin * overall
        one = one * overall                          # the gutters too: no rim around the islands
    # ---- around the eyes the paintings go orange (old_caucasian_male): the chroma there evened to the face's own
    ex, ey = SKIN_LM["eye"]
    r = np.hypot((x - ex) / 0.20, (y - ey) / 0.14)
    zone = (1 - _ss(1.3, 2.0, r)) * _ss(1.0, 1.25, z) * head
    facem = cov & (front > 0.5)
    if facem.any():
        mc = lin[facem].mean(0)
        chroma = mc / max(float(luminance(mc)), 1e-6)
        even = luminance(lin)[..., None] * chroma[None, None, :]
        lin = lin + (even - lin) * (0.6 * zone)[..., None]

    # ---- warmth: cheeks, nose tip, ears, chin, a touch on the forehead's brow ridge. Flushed, not painted on.
    cheek = _blob(p, SKIN_LM["cheek"], (0.24, 0.2, 0.45)) * front
    nose = _blob(p, SKIN_LM["nose"], (0.13, 0.12, 0.2)) * head
    chin = _blob(p, SKIN_LM["chin"], (0.2, 0.12, 0.3)) * head
    ear = _ss(0.73, 0.79, x) * _ss(6.82, 6.95, y) * (1 - _ss(7.52, 7.64, y)) * _ss(-0.3, -0.12, z) * (1 - _ss(0.68, 0.82, z))
    mottle = noise3(P, 9.0, seed + 1)                # the flush is uneven
    blush = np.clip(cheek * 1.0 + nose * 0.9 + ear * 1.0 + chin * 0.55, 0, 1.2) * (0.75 + 0.5 * mottle)
    kb = (0.25 if dark else 0.55) * (0.85 if old else 1.0) * (0.85 if sex == "m" else 1.0)
    mul(blush, kb, (1.0, 0.74, 0.70) if not dark else (1.0, 0.80, 0.78))
    # rosy warmth is also light: a soft lift of red where the flush is (subsurface feel)
    mul(blush, kb * 0.5, (1.10, 1.0, 0.98))

    # ---- lips
    lx = np.clip(x / SKIN_LM["mouth_w"], 0, 1)
    ry = SKIN_LM["lip_h"] * np.sqrt(np.clip(1 - lx ** 2, 0.03, 1))
    dy = y - SKIN_LM["mouth_y"]
    lips = (1 - _ss(0.7, 1.05, np.abs(dy) / ry)) * (1 - _ss(0.8, 1.0, lx)) * _ss(1.3, 1.42, z) * head
    lips = lips * (1 + 0.12 * (dy < 0))                                   # the lower lip a little fuller in colour
    if dark:
        mul(lips, 0.75, (0.78, 0.60, 0.64))
    else:
        mul(lips, 0.7 if sex == "f" else 0.55, (0.92, 0.62, 0.68))
    # the line between the lips and the corners: a bit of shadow
    gap = np.exp(-(dy / 0.012) ** 2) * (1 - _ss(0.85, 1.05, lx)) * _ss(1.3, 1.42, z) * head
    mul(gap, 0.35, (0.75, 0.68, 0.68))

    # ---- eyes: lid crease above, soft shadow below, darker inner corner
    ddx, ddy = (x - ex) / 0.20, (y - ey) / 0.14
    r = np.hypot(ddx, ddy)
    eyez = _ss(1.0, 1.25, z) * head
    crease = np.exp(-((r - 1.05) / 0.2) ** 2) * _ss(-0.1, 0.5, ddy) * eyez
    under = np.exp(-((r - 1.15) / 0.35) ** 2) * _ss(0.1, -0.6, ddy) * eyez
    inner = _blob(p, (0.13, 7.26, 1.45), (0.08, 0.08, 0.3)) * head
    kc = 1.6 if old else (1.25 if mid else 1.0)
    mul(crease, 0.22 * kc, (0.80, 0.78, 0.80))
    mul(under, 0.18 * kc, (0.86, 0.80, 0.86) if not dark else (0.85, 0.82, 0.86))
    mul(inner, 0.25, (0.85, 0.75, 0.75))
    # the lid margins (the skin that meets the eyeball, inside the lash line): MakeHuman paints them a raw orange-red
    # that read as an orange rim round a dark socket; a muted rose-brown, a touch deeper than the lid
    margin = (1 - _ss(0.55, 0.85, r)) * eyez
    if margin.any():
        lum_m = luminance(lin)[..., None]
        muted = lum_m * np.array([1.12, 0.97, 0.93], np.float32)
        lin = lin + (muted - lin) * (0.75 * margin)[..., None]
        mul(margin, 0.12, (0.85, 0.82, 0.84))
    if NEXT:
        # the close-up pass (build 8): MakeHuman's lids round the opening are a pale blue-grey, and muted to their own
        # luminance they stayed pale: a light grey ring round every eye at close range (more since build 7 opened
        # the lids). The lid inside r 0.7-1.1 takes the colour of the lid skin round it, a little deeper and rosier.
        ring = cov & (r > 1.15) & (r < 1.5) & (eyez > 0.5)
        if ring.any():
            target = lin[ring].mean(0) * np.array([0.88, 0.78, 0.78], np.float32)
            lid = (1 - _ss(0.7, 1.1, r)) * eyez
            lin = lin + (target[None, None, :] - lin) * (0.85 * lid)[..., None]

    # ---- creases of the face (smile lines for every adult skin, deeper and more of them on old ones)
    young = band == "young"
    nl = np.exp(-(_seg_dist(x, y, (0.17, 6.86), (0.31, 6.57)) / 0.025) ** 2) * _ss(1.15, 1.3, z) * head
    mul(nl, 0.06 if young else (0.18 if mid else 0.32), (0.85, 0.78, 0.78))
    if old or mid:
        k = 1.0 if old else 0.45
        brk = 0.6 + 0.8 * noise3(P, 14.0, seed + 2)
        lines = 0.0
        for fy in (7.80, 7.88, 7.97):                                     # forehead
            wy = fy + 0.012 * np.sin(x * 9.0 + fy * 7)
            lines = lines + np.exp(-((y - wy) / 0.010) ** 2) * (1 - _ss(0.32, 0.5, x))
        lines = lines * _ss(1.1, 1.3, z) * head
        for ang in (-28, -8, 14):                                          # crow's feet
            a = np.radians(ang)
            o = (0.47, 7.28)
            e = (o[0] + 0.13 * np.cos(a), o[1] + 0.13 * np.sin(a))
            lines = lines + 0.8 * np.exp(-(_seg_dist(x, y, o, e) / 0.012) ** 2) * _ss(0.6, 1.0, z) * head
        lines = lines + 0.7 * np.exp(-(_seg_dist(x, y, (0.0, 6.47), (0.12, 6.50)) / 0.02) ** 2) * front * (old * 1.0)
        mul(np.clip(lines * brk, 0, 1.5), 0.22 * k, (0.80, 0.74, 0.74))

    # ---- pores, flecks and mottling: everywhere, quiet (kids share the young skins: young is the softest)
    pores = noise3(P, 110.0, seed + 3) - 0.5
    fleck = noise3(P, 40.0, seed + 4) - 0.5
    blot = noise3(P, 6.0, seed + 5) - 0.5
    a_p = 0.05 if young else (0.07 if mid else 0.09)
    lin = lin * (1 + a_p * pores * 2 * (0.4 + 0.6 * head))[..., None]
    lin = lin * (1 + 0.05 * fleck * 2)[..., None]
    lin = lin * (1 + np.stack([0.06, -0.02, -0.04]).astype(np.float32) * (blot * 2)[..., None])   # warm/cool patches

    # ---- grown men: a cooler, slightly darker jaw and upper lip (shaved stubble)
    if sex == "m" and not young:
        jaw = (_ss(6.18, 6.3, y) * (1 - _ss(6.85, 6.97, y)) * _ss(0.3, 0.75, z) * (1 - _ss(0.62, 0.74, x)) +
               _blob(p, (0.0, 6.73, 1.6), (0.2, 0.05, 0.25)))
        jaw = np.clip(jaw, 0, 1) * (1 - np.clip(lips * 1.5, 0, 1)) * (1 - _ss(6.8, 6.9, y) * cheek * 2).clip(0, 1)
        stub = 0.7 + 0.6 * noise3(P, 140.0, seed + 6)
        mul(jaw * stub, 0.16 if not dark else 0.12, (0.86, 0.88, 0.92))

    # ---- freckles (two of the young light skins) and moles
    if anc == "caucasian" and name.endswith("2"):
        zone = np.clip(_blob(p, (0.25, 7.02, 1.5), (0.36, 0.2, 0.5)) + _blob(p, (0, 7.05, 1.6), (0.1, 0.25, 0.3)), 0, 1) * front
        fr = _ss(0.70, 0.80, noise3(P, 70.0, seed + 7)) * zone
        mul(fr, 0.45, (0.82, 0.70, 0.60))
    rnd = np.random.RandomState(seed % 2 ** 31)
    facepts = np.argwhere(cov & (front > 0.6) & (lips < 0.05) & (r > 1.4))
    for _ in range(2 if young else 3):
        if not len(facepts):
            break
        c = pos[tuple(facepts[rnd.randint(len(facepts))])]
        mole = _blob(P, c, (0.012, 0.012, 0.012))
        mul(mole, 0.55, (0.55, 0.42, 0.36))

    # ---- age spots: old skins, a few on middle-aged light ones (face, hands, arms)
    if old or (mid and not dark):
        spots = _ss(0.68, 0.78, noise3(P, 16.0, seed + 8)) * (0.5 + 0.5 * noise3(P, 50.0, seed + 9))
        mul(spots, 0.35 if old else 0.15, (0.86, 0.76, 0.66) if not dark else (0.8, 0.76, 0.74))

    # where no face of the body is (gutters, the MakeHuman logo): the layer fades out from the islands' edge
    ratio = lin / np.maximum(to_linear(tile[..., :3]).astype(np.float32), 1e-4)
    ratio = np.where(cov[..., None], ratio, one)
    ext, den = norm_blur(ratio, cov, 4)
    ratio = np.where(cov[..., None], ratio, np.where((den > 0.02)[..., None], ext, one))
    out = tile.copy()
    out[..., :3] = to_srgb(np.clip(to_linear(tile[..., :3]) * ratio, 0, 1))
    return out


def brow_fill(tile):
    """Eyebrow tile (grey detail + alpha strands) made fuller: the strands' own blur fills the gaps between them, so
    the brow keeps its hairy edge and its shape but reads as a brow, not a pencil line (more for the thin ones:
    MakeHuman's eyebrow006/007 have 1-2 % of their tile above the alpha test)."""
    a = tile[..., 3]
    cover = float((a > 0.5).mean())
    k = float(np.clip((0.07 - cover) / 0.05, 0.0, 1.0))         # 0 for the full brows, 1 for the plucked ones
    r = max(1, tile.shape[0] // 170)
    b = soft_blur(a, r)
    body = np.clip(b * (1.15 + 1.5 * k), 0, 1) * _ss(0.03, 0.12, b)
    wide = soft_blur(a, 2 * r)
    halo = np.clip(wide * (0.9 + 1.0 * k), 0, 1) * _ss(0.08, 0.22, wide) * 0.6  # a soft, thinner rim
    na = np.maximum(a, np.maximum(body * 0.97, halo))
    out = tile.copy()
    out[..., 3] = na
    # where the fill adds hair, the grey under it gets the strands' own grain (darker roots in the middle)
    g = out[..., :3]
    out[..., :3] = np.clip(g * (1 - 0.12 * np.clip(body - a, 0, 1))[..., None], 0, 1)
    return out


def eye_geometry(tile):
    """[(cy, cx, R, Rp)] of the irises of a MakeHuman eye texture (centre, iris radius, pupil radius, px). Every iris
    texture shares the eye's UV layout, so this is measured once on a saturated one (brown) and used for all."""
    H, Wd = tile.shape[:2]
    h, s, v = hsv(tile[..., :3])
    pts = np.argwhere((s > 0.2) & (v > 0.03))
    if len(pts) < 50:
        return []
    # two eyes in a MakeHuman eye texture: 2-means on the iris texels' places
    c = np.array([pts[pts[:, 1].argmin()], pts[pts[:, 1].argmax()]], np.float64)
    for _ in range(8):
        lab = ((pts[:, None, :] - c[None]) ** 2).sum(-1).argmin(1)
        c = np.array([pts[lab == j].mean(0) if (lab == j).any() else c[j] for j in range(2)])
    yy, xx = np.mgrid[0:H, 0:Wd].astype(np.float32)
    out = []
    for j in range(2):
        pj = pts[lab == j]
        if len(pj) < 20:
            continue
        cy, cx = pj.mean(0)
        d = np.hypot(yy - cy, xx - cx)
        R = float(np.percentile(np.hypot(pj[:, 0] - cy, pj[:, 1] - cx), 97))
        dark = (d < R * 0.7) & (v < 0.1)
        Rp = float(np.sqrt(dark.sum() / np.pi)) if dark.any() else R * 0.3
        out.append((float(cy), float(cx), R, Rp))
    return out


IRIS_SCALE = 0.9                  # eye_polish: iris radius on the eyeball
SCLERA_MUL = (1.08, 1.05, 0.98)   # eye_polish: sclera colour multiplier (linear)


def eye_polish(tile, geom):
    """Iris tile less glassy: smaller pupils, a dark limbal ring, more radial grain, an off-white warm sclera."""
    if not geom:
        return tile
    rgb = tile[..., :3].copy()
    H, Wd = rgb.shape[:2]
    h, s, v = hsv(rgb)
    yy, xx = np.mgrid[0:H, 0:Wd].astype(np.float32)
    ring_all = np.zeros((H, Wd), np.float32)
    in_iris = np.zeros((H, Wd), np.float32)
    not_iris = np.ones((H, Wd), np.float32)
    iris_body = np.zeros((H, Wd), np.float32)
    for cy, cx, R0, Rp0 in geom:
        d = np.hypot(yy - cy, xx - cx)
        # MakeHuman's iris is wide for the eye's opening on these faces (it filled the lids, no white showed at a few
        # metres): the iris 10 % smaller, the pupil 22 % smaller than that, the sclera stretched in to meet it
        R, Rp, Rout = R0 * IRIS_SCALE, Rp0, R0 * 1.3
        Rn = Rp0 * 0.78 * IRIS_SCALE
        src_r = np.where(d < Rn, d * Rp / max(Rn, 1e-3),
                         np.where(d < R, Rp + (d - Rn) * (R0 - Rp) / max(R - Rn, 1e-3),
                                  R0 + (d - R) * (Rout - R0) / max(Rout - R, 1e-3)))
        k = np.where(d < Rout, src_r / np.maximum(d, 1e-3), 1.0)
        sy = np.clip(cy + (yy - cy) * k, 0, H - 1)
        sx = np.clip(cx + (xx - cx) * k, 0, Wd - 1)
        y0, x0 = np.floor(sy).astype(int), np.floor(sx).astype(int)
        y1, x1 = np.minimum(y0 + 1, H - 1), np.minimum(x0 + 1, Wd - 1)
        fy, fx = (sy - y0)[..., None], (sx - x0)[..., None]
        samp = (rgb[y0, x0] * (1 - fy) * (1 - fx) + rgb[y0, x1] * (1 - fy) * fx +
                rgb[y1, x0] * fy * (1 - fx) + rgb[y1, x1] * fy * fx)
        rgb = np.where((d < Rout)[..., None], samp, rgb)
        ring_all = np.maximum(ring_all, _ss(0.80, 0.98, d / R) * (1 - _ss(1.0, 1.1, d / R)))
        # radial grain: fibres (angle noise) brighten and darken the iris, more towards the ring
        ang = np.arctan2(yy - cy, xx - cx)
        fib = (np.sin(ang * 37 + np.sin(ang * 5) * 2) * 0.5 + np.sin(ang * 71 + 1.3) * 0.5) * _ss(Rn, Rn * 1.6, d)
        in_iris = in_iris + (d < R * 0.95).astype(np.float32) * fib
        iris_body = np.maximum(iris_body, _ss(Rn * 1.05, Rn * 1.4, d) * (1 - _ss(R * 0.85, R, d)))
        not_iris = not_iris * _ss(0.97, 1.08, d / R)
    lin = to_linear(rgb)
    lin = lin * (1 - 0.5 * ring_all)[..., None]                            # limbal ring
    lin = lin * (1 + 0.16 * in_iris)[..., None]
    # a dark iris (brown) read as a black hole at a few metres: its body lifted where it is darkest
    lum = luminance(lin)
    lin = lin * (1 + 0.8 * iris_body * (1 - _ss(0.03, 0.12, lum)))[..., None]
    # sclera: a clean warm white (the lids shade it; the old 0.8 grey-beige read as a dark socket)
    h2, s2, v2 = hsv(to_srgb(np.clip(lin, 0, 1)))
    scl = soft_blur(((s2 < 0.25) & (v2 > 0.3)).astype(np.float32), 2) * not_iris
    lin = lin * (1 + (np.array(SCLERA_MUL, np.float32) - 1) * scl[..., None])
    out = tile.copy()
    out[..., :3] = to_srgb(np.clip(lin, 0, 1))
    return out


def scans(subdir):
    out = {}
    for p in sorted(glob.glob(os.path.join(SCAN, "%s__*.json" % subdir))):
        info = json.load(open(p, encoding="utf-8"))
        out[info["name"]] = info
    return out


EYES_IN_SKIN = True    # irises, teeth and tongue in the Skin atlas (alpha 0 = "eye" texel): three sections per resident
#                        instead of four, one draw and one texture fewer. --eyes-apart goes back to four.


def build(size, pad, out_dir, skin_size=None, eyes_in_skin=EYES_IN_SKIN):
    """skin_size: the Skin section's tile (default size): its pad scales with it, so every tile keeps its place in UV
    (layout.json's rects, which the models' UVs point into, stay the same: no model needs rebuilding).
    eyes_in_skin: the Eyes tiles go into the Skin atlas's free cells (20 skins + 11 = 31 of its 32 cells, size
    unchanged) with alpha 0 there and 1 on the skins: M_Resident_Opaque's static switch AlphaIsEyeMask reads it as
    the Eyes material's roughness and no subsurface. layout.json then has no Eyes section and the build puts eyes,
    teeth and tongue into Skin (set_uvs takes a tile's section from the layout)."""
    import tempfile
    os.makedirs(out_dir, exist_ok=True)
    sections = {s: [] for s in SECTIONS}
    meta = {}
    skin_size = skin_size or size
    tile_px = {s: (skin_size if s == "Skin" else size) for s in SECTIONS}
    skins = {name: plain_tile(info["texture_abs"], skin_size) for name, info in scans("skins").items()}
    for name, ref in SKIN_BALANCE.items():
        if name in skins and ref in skins:
            skins[name] = balance_to(skins[name], skins[ref])
    pos_cov = skin_pos_map(skin_size)
    for name, tile in skins.items():
        sections["Skin"].append(("skins/" + name, skin_paint(tile, name, *pos_cov)))
    for name, info in scans("clothes").items():
        if name not in W.GARMENTS:
            continue
        sections["Cloth"].append(("clothes/" + name, garment_tile(info, size)))
    for sub in ("hair", "eyebrows", "eyelashes"):
        for name, info in scans(sub).items():
            tile = strands_tile(info["texture_abs"], size)
            if sub == "hair":
                tile = hair_tile_fix(name, tile)
            if sub == "eyebrows":
                tile = brow_fill(tile)
            sections["Hair"].append(("%s/%s" % (sub, name), tile))
    eyes = scans("eyes").get("high-poly") or scans("eyes").get("low-poly")
    if eyes:
        if eyes.get("texture_abs"):
            tex_dir = os.path.dirname(eyes["texture_abs"])
        else:
            # the original MakeHuman packs (the UE Mac): the eyes carry no .mhmat, their irises sit in eyes/materials
            try:
                sys.path.insert(0, os.path.join(HERE, "..", "humans"))
                import mpfb_pipeline as P
                tex_dir = os.path.join(P.services()["LocationService"].get_user_data("eyes"), "materials")
            except ImportError:
                # no bpy (python3 atlases.py): MPFB's user data is the folder the skins' textures sit in
                # (<data>/skins/<skin>/<texture>.png)
                skin = next(iter(scans("skins").values()))["texture_abs"]
                tex_dir = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(skin))), "eyes", "materials")
        eye_geom = eye_geometry(plain_tile(os.path.join(tex_dir, "brown_eye.png"), size)) \
            if os.path.isfile(os.path.join(tex_dir, "brown_eye.png")) else []
        for iris in W.IRISES:
            p = os.path.join(tex_dir, "%s_eye.png" % iris)
            if os.path.isfile(p):
                tile = plain_tile(p, size)
                if iris in IRIS_FIX:
                    tile = iris_fix(tile, IRIS_FIX[iris])
                tile = eye_polish(tile, eye_geom)
                sections["Eyes"].append(("eyes/" + iris, tile))
    for sub, name in (("teeth", "teeth_base"), ("tongue", "tongue01")):
        info = scans(sub).get(name)
        if info:
            sections["Eyes"].append(("%s/%s" % (sub, name), gutter_fill(plain_tile(info["texture_abs"], size))))
    with tempfile.TemporaryDirectory() as tmp:
        for name, (rgba, section, tintable) in accessory_tiles(size, tmp).items():
            sections[section].append(("acc/" + name, rgba))
            meta["acc/" + name] = dict(tintable=tintable)
    if eyes_in_skin:
        for key, rgba in sections.pop("Eyes"):
            rgba = rgba.copy()
            rgba[..., 3] = 0.0
            sections["Skin"].append((key, rgba))
        for key, rgba in sections["Skin"]:
            if not key.startswith(("eyes/", "teeth/", "tongue/")):
                rgba[..., 3] = 1.0
    layout = {"tile": size, "pad": pad, "sections": {}, "eyes_in_skin": bool(eyes_in_skin)}
    for s in SECTIONS:
        if s not in sections:
            continue
        k = tile_px[s] // size
        atlas, rects = pack(sections[s], tile_px[s], pad * k)
        fn = "T_Resident_%s.png" % s
        Image.fromarray((np.clip(atlas, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(os.path.join(out_dir, fn), optimize=False)
        layout["sections"][s] = dict(file=fn, size=[atlas.shape[1], atlas.shape[0]], tiles=rects, tile=tile_px[s], pad=pad * k)
        print("atlas %-5s %d tiles -> %s %dx%d" % (s, len(rects), fn, atlas.shape[1], atlas.shape[0]))
    layout["meta"] = meta
    with open(os.path.join(out_dir, "layout.json"), "w", encoding="utf-8") as f:
        json.dump(layout, f, indent=1, sort_keys=True)
    return layout


def main():
    if "--" in sys.argv:
        argv = sys.argv[sys.argv.index("--") + 1:]
    elif "-P" in sys.argv or "--python" in sys.argv:       # Blender -b -P atlases.py with no arguments
        argv = []
    else:
        argv = sys.argv[1:]
    ap = argparse.ArgumentParser()
    ap.add_argument("--tile", type=int, default=512)
    ap.add_argument("--skin-tile", type=int, default=1024, help="the Skin atlas's tile (a multiple of --tile): faces "
                    "are the closest thing anyone looks at; MakeHuman's skins are 2048 px")
    ap.add_argument("--pad", type=int, default=0, help="default: tile / 32")
    ap.add_argument("--out", default=os.path.join(HERE, "atlases"))
    ap.add_argument("--next", action="store_true", help="the close-up pass's lids (build 8): RES_NEXT=1 does the same")
    ap.add_argument("--eyes-apart", action="store_true", help="the old four atlases: irises/teeth/tongue in their own "
                    "Eyes atlas and section (a fourth draw per resident); every model rebuilds after a switch")
    a = ap.parse_args(argv)
    if a.skin_tile % a.tile:
        sys.exit("atlases: --skin-tile must be a multiple of --tile")
    build(a.tile, a.pad or max(4, a.tile // 32), a.out, a.skin_tile, eyes_in_skin=not a.eyes_apart)


if __name__ == "__main__":
    main()
