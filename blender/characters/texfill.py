"""Texture gutters for the generated people (numpy only, runs in Blender's python).

The hi3d atlases are a few dozen UV islands; face_project.py's bake wrote black round them (margin 8 px at 8K), and
rig_character.optimize scaled the 8K picture to 2K with a plain filter, so every island's edge took some of that black
(and of its neighbour across the gutter), and each mip down the chain took more: dark and light blotches on clothes
and faces in the game, worst far away (Dima, 2026-12-22: "camouflage"). Here:

  covered(me, W, H)          texels under the mesh's UV triangles (centre inside), optionally grown
  masked_downscale(...)      8K -> 2K averaging only covered texels (gutter colour never enters an island)
  fill(px, mask)             every uncovered texel takes the colour of the nearest island (rings of neighbour averages,
                             then pull-push for the far gutter), so no mip of the chain mixes in a foreign colour
  free_square(mask, ...)     the largest empty square of the atlas (for the grafted hands' own texels)
"""
import numpy as np

KEEP = []           # (x0, y0, x1, y1) texel rects that are content though no triangle covers them (mouth sheet's spot)


def uv_triangles(me, skip_vertices=None):
    """(n, 3, 2) UVs of the mesh's triangles (loop triangles), optionally leaving out those touching skip_vertices."""
    me.calc_loop_triangles()
    n = len(me.loop_triangles)
    loops = np.empty(n * 3, int)
    me.loop_triangles.foreach_get("loops", loops)
    uv = np.empty(len(me.loops) * 2, np.float32)
    me.uv_layers.active.data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2)
    tris = uv[loops].reshape(n, 3, 2)
    if skip_vertices is not None:
        vi = np.empty(n * 3, int)
        me.loop_triangles.foreach_get("vertices", vi)
        bad = skip_vertices[vi.reshape(n, 3)].any(1)
        tris = tris[~bad]
    return tris


def raster(tris, W, H):
    """Texels (row 0 = v 0, as Blender's pixels) whose centre lies in any triangle."""
    mask = np.zeros((H, W), bool)
    P = tris.astype(np.float64) * (W, H)
    lo = np.floor(P.min(1)).astype(int)
    hi = np.ceil(P.max(1)).astype(int)
    for t in range(len(P)):
        x0, y0 = max(lo[t, 0], 0), max(lo[t, 1], 0)
        x1, y1 = min(hi[t, 0], W - 1), min(hi[t, 1], H - 1)
        if x1 < x0 or y1 < y0:
            continue
        (ax, ay), (bx, by), (cx, cy) = P[t]
        d = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(d) < 1e-12:
            continue
        gx = np.arange(x0, x1 + 1) + 0.5
        gy = (np.arange(y0, y1 + 1) + 0.5)[:, None]
        l1 = ((by - cy) * (gx - cx) + (cx - bx) * (gy - cy)) / d
        l2 = ((cy - ay) * (gx - cx) + (ax - cx) * (gy - cy)) / d
        e = -1e-6
        mask[y0:y1 + 1, x0:x1 + 1] |= (l1 >= e) & (l2 >= e) & (1 - l1 - l2 >= e)
    return mask


def grow(mask, n):
    m = mask.copy()
    for _ in range(n):
        g = m.copy()
        g[1:] |= m[:-1]
        g[:-1] |= m[1:]
        g[:, 1:] |= m[:, :-1]
        g[:, :-1] |= m[:, 1:]
        m = g
    return m


def covered(me, W, H, grow_by=0, skip_vertices=None):
    m = raster(uv_triangles(me, skip_vertices), W, H)
    for x0, y0, x1, y1 in KEEP:
        m[y0:y1, x0:x1] = True
    return grow(m, grow_by) if grow_by else m


def masked_downscale(px, mask, f, rows=1024):
    """px (H, W, C) float32, mask (H, W): f x f blocks averaged over covered texels only; returns (px, mask) small."""
    H, W, C = px.shape
    h, w = H // f, W // f
    out = np.zeros((h, w, C), np.float32)
    cnt = np.zeros((h, w), np.float32)
    for r0 in range(0, H, rows):                          # in bands: an 8K float picture is 1 GB
        r1 = min(H, r0 + rows)
        m = mask[r0:r1].astype(np.float32)
        blk = (px[r0:r1] * m[..., None]).reshape((r1 - r0) // f, f, w, f, C).sum((1, 3))
        out[r0 // f:r1 // f] = blk
        cnt[r0 // f:r1 // f] = m.reshape((r1 - r0) // f, f, w, f).sum((1, 3))
    ok = cnt > 0
    out[ok] /= cnt[ok][:, None]
    return out, ok


def fill(px, mask, rings=12):
    """Fills the texels outside `mask` in place: first `rings` rings of neighbour averages (an island's edge colour
    carried straight out), then pull-push (half-size averages of what is known, pushed back down) for the rest."""
    known = mask.copy()
    C = px.shape[2]
    px[~known] = 0
    for _ in range(rings):
        acc = np.zeros_like(px)
        cnt = np.zeros(known.shape, np.float32)
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
            k = np.roll(known, (dy, dx), (0, 1))
            acc += np.roll(px, (dy, dx), (0, 1)) * k[..., None]
            cnt += k
        new = ~known & (cnt > 0)
        if not new.any():
            break
        px[new] = acc[new] / cnt[new][:, None]
        known |= new
    if known.all():
        return px
    # pull-push
    levels = [(px * known[..., None], known.astype(np.float32))]
    while min(levels[-1][1].shape) > 1:
        c, w = levels[-1]
        h2, w2 = c.shape[0] // 2, c.shape[1] // 2
        c2 = c[:h2 * 2, :w2 * 2].reshape(h2, 2, w2, 2, C).sum((1, 3))
        ww = w[:h2 * 2, :w2 * 2].reshape(h2, 2, w2, 2).sum((1, 3))
        levels.append((c2, ww))
    c, w = levels[-1]
    cur = np.where(w[..., None] > 0, c / np.maximum(w, 1e-9)[..., None], 0.5)
    for c, w in reversed(levels[:-1]):
        up = np.repeat(np.repeat(cur, 2, 0), 2, 1)
        if up.shape[0] < c.shape[0] or up.shape[1] < c.shape[1]:
            up = np.pad(up, ((0, c.shape[0] - up.shape[0]), (0, c.shape[1] - up.shape[1]), (0, 0)), mode="edge")
        own = c / np.maximum(w, 1e-9)[..., None]
        a = np.clip(w, 0, 1)[..., None]
        cur = own * a + up * (1 - a)
    px[~known] = cur[~known]
    # pull-push leaves blocks (each coarse texel pushed down whole): a few relaxation passes on the far gutter only
    far = ~known
    for _ in range(6):
        avg = (np.roll(px, 1, 0) + np.roll(px, -1, 0) + np.roll(px, 1, 1) + np.roll(px, -1, 1)) / 4
        px[far] = avg[far]
    return px


def free_square(mask, max_side=256):
    """(x0, y0, side) of the biggest square of uncovered texels (Chebyshev distance by erosion)."""
    free = ~mask
    free[0, :] = free[-1, :] = free[:, 0] = free[:, -1] = False
    d = 0
    cur = free
    while d < max_side // 2:
        nxt = cur.copy()
        nxt[1:] &= cur[:-1]
        nxt[:-1] &= cur[1:]
        nxt[:, 1:] &= cur[:, :-1]
        nxt[:, :-1] &= cur[:, 1:]
        nxt[1:, 1:] &= cur[:-1, :-1]
        nxt[:-1, :-1] &= cur[1:, 1:]
        nxt[1:, :-1] &= cur[:-1, 1:]
        nxt[:-1, 1:] &= cur[1:, :-1]
        if not nxt.any():
            break
        cur = nxt
        d += 1
    ys, xs = np.nonzero(cur)
    y, x = ys[len(ys) // 2], xs[len(xs) // 2]
    side = 2 * d + 1
    return int(x - d), int(y - d), int(side)


def image_px(img):
    W, H = img.size
    px = np.empty(W * H * 4, np.float32)
    img.pixels.foreach_get(px)
    return px.reshape(H, W, 4)


def set_px(img, px):
    img.pixels.foreach_set(px.ravel())
    img.update()


def fill_image(img, me, rings=12, log=print, skip_vertices=None):
    """The whole gutter of `img` (sized as it is) filled from the islands of `me`."""
    W, H = img.size
    px = image_px(img)
    m = covered(me, W, H, 1, skip_vertices)
    px[..., 3] = 1.0
    fill(px, m, rings)
    px[..., 3] = 1.0
    set_px(img, px)
    log("gutters filled: %s %dx%d, %.0f%% of texels were outside the islands" % (img.name, W, H, 100 * (1 - m.mean())))


def blur(a, r, passes=3):
    """Box blur of radius r (edges clamped), `passes` times (~ Gaussian), over the first two axes."""
    for _ in range(passes):
        for ax in (0, 1):
            pad = [(r + 1, r) if i == ax else (0, 0) for i in range(a.ndim)]
            c = np.cumsum(np.pad(a, pad, mode="edge"), axis=ax)
            n = a.shape[ax]
            a = (np.take(c, np.arange(2 * r + 1, 2 * r + 1 + n), axis=ax) - np.take(c, np.arange(0, n), axis=ax)) / (2 * r + 1)
    return a
