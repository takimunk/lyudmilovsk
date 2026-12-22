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
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import wardrobe as W  # noqa: E402

SCAN = os.path.join(HERE, "cache", "wardrobe")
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
        d = grey_detail(work, tint)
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
    # strands and locks
    if curly:
        var = 0.12 * _hair_noise((h, w), seed, 2.5, 2.5) + 0.10 * _hair_noise((h, w), seed + 1, w / 40, w / 40)
    else:
        var = 0.10 * _hair_noise((h, w), seed, 0.8, w / 18) + 0.09 * _hair_noise((h, w), seed + 1, w / 60, w / 9)
    lin = np.clip(lin * (1 + var), 0, None)
    lin *= mean / max(float(lin[m].mean()), 1e-6)
    g = np.clip(lin, 0.0, 1.0) ** (1 / 2.2)
    out[..., 0] = out[..., 1] = out[..., 2] = np.where(m | (a > 0.05), g, tile[..., 0])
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
    paths = A.make_tiles(tmp)
    out = {}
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


def scans(subdir):
    out = {}
    for p in sorted(glob.glob(os.path.join(SCAN, "%s__*.json" % subdir))):
        info = json.load(open(p, encoding="utf-8"))
        out[info["name"]] = info
    return out


def build(size, pad, out_dir, skin_size=None):
    """skin_size: the Skin section's tile (default size): its pad scales with it, so every tile keeps its place in UV
    (layout.json's rects, which the models' UVs point into, stay the same: no model needs rebuilding)."""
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
    for name, tile in skins.items():
        sections["Skin"].append(("skins/" + name, tile))
    for name, info in scans("clothes").items():
        if name not in W.GARMENTS:
            continue
        sections["Cloth"].append(("clothes/" + name, garment_tile(info, size)))
    for sub in ("hair", "eyebrows", "eyelashes"):
        for name, info in scans(sub).items():
            tile = strands_tile(info["texture_abs"], size)
            if sub == "hair":
                tile = hair_tile_fix(name, tile)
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
        for iris in W.IRISES:
            p = os.path.join(tex_dir, "%s_eye.png" % iris)
            if os.path.isfile(p):
                tile = plain_tile(p, size)
                if iris in IRIS_FIX:
                    tile = iris_fix(tile, IRIS_FIX[iris])
                sections["Eyes"].append(("eyes/" + iris, tile))
    for sub, name in (("teeth", "teeth_base"), ("tongue", "tongue01")):
        info = scans(sub).get(name)
        if info:
            sections["Eyes"].append(("%s/%s" % (sub, name), gutter_fill(plain_tile(info["texture_abs"], size))))
    with tempfile.TemporaryDirectory() as tmp:
        for name, (rgba, section, tintable) in accessory_tiles(size, tmp).items():
            sections[section].append(("acc/" + name, rgba))
            meta["acc/" + name] = dict(tintable=tintable)
    layout = {"tile": size, "pad": pad, "sections": {}}
    for s in SECTIONS:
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
    a = ap.parse_args(argv)
    if a.skin_tile % a.tile:
        sys.exit("atlases: --skin-tile must be a multiple of --tile")
    build(a.tile, a.pad or max(4, a.tile // 32), a.out, a.skin_tile)


if __name__ == "__main__":
    main()
