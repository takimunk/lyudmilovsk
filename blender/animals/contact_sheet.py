"""Contact sheets of a breed's clips for review (2026-12-22): build_animal.py <Breed> --gen --previews --sheet renders
every clip at 4 phases over a 10 cm grid (the body carried at the clip's speed, the camera following) and measures the
foot slide and loop seams into previews/sheet.json; this lays them out, 6 clips to a JPEG (1600 px wide, under 300 KB),
each row labelled with the clip, its speed, the worst paw slide while down and the loop seam.

    python3 blender/animals/contact_sheet.py <Breed> [out_dir=renders/animals-1222] [prefix]

Slide: centimetres a paw moves over the ground while it is down (0-1 cm is fine, over ~3 cm shows as skating).
Seam: the jump from the last frame to the first in median frame steps (~1 is seamless, over ~3 pops).
"""
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
ORDER = ["Idle", "Watch", "Walk", "Trot", "Run", "Sit", "Rest", "Sleep", "Eat", "Sniff", "Howl", "HowlStand", "Bark",
         "PlayBow", "Play", "Beg", "Groom", "Crouch", "Pounce", "Hiss"]
COLS, W, ROWS = 4, 400, 6


def font(sz):
    for f in ("/System/Library/Fonts/Supplemental/Arial Bold.ttf", "/System/Library/Fonts/Helvetica.ttc"):
        if os.path.exists(f):
            return ImageFont.truetype(f, sz)
    return ImageFont.load_default()


def save_small(im, path, limit=300_000):
    for q in (82, 75, 68, 60, 52, 45):
        im.save(path, "JPEG", quality=q, optimize=True, progressive=True)
        if os.path.getsize(path) <= limit:
            return q
    return q


def main():
    breed = sys.argv[1]
    out_dir = os.path.join(ROOT, sys.argv[2] if len(sys.argv) > 2 else "renders/animals-1222")
    prefix = sys.argv[3] if len(sys.argv) > 3 else breed
    prev = os.path.join(ROOT, "blender", "animals", "export", breed, "previews")
    info = json.load(open(os.path.join(prev, "sheet.json")))
    clips = [c for c in ORDER if c in info] + sorted(c for c in info if c not in ORDER)
    os.makedirs(out_dir, exist_ok=True)
    f1, f2 = font(20), font(15)
    pages = [clips[i:i + ROWS] for i in range(0, len(clips), ROWS)]
    made = []
    for pi, page in enumerate(pages):
        th = None
        rows = []
        for c in page:
            ims = []
            k = 0
            while os.path.exists(os.path.join(prev, "sheet_%s_%d.png" % (c, k))):
                im = Image.open(os.path.join(prev, "sheet_%s_%d.png" % (c, k))).convert("RGB")
                ims.append(im.resize((W, int(im.height * W / im.width)), Image.LANCZOS))
                k += 1
            th = th or ims[0].height
            rows.append((c, ims))
        sheet = Image.new("RGB", (COLS * W, len(rows) * th), (30, 30, 30))
        d = ImageDraw.Draw(sheet)
        for ri, (c, ims) in enumerate(rows):
            for ci, im in enumerate(ims[:COLS]):
                sheet.paste(im, (ci * W, ri * th))
                d.line([(ci * W, ri * th), (ci * W, (ri + 1) * th)], fill=(20, 20, 20), width=2)
            i = info[c]
            worst = max(i["slide_cm"].values()) if i["slide_cm"] else 0
            seam_cm = i.get("seam_cm", 0.0)
            bad = worst > 3 or (i["seam_steps"] > 3 and seam_cm > 1.0)
            txt = "%s  %.2fs%s  %s cm/s" % (c, i["seconds"], " loop" if i["loop"] else "", i["speed_cms"])
            d.rectangle([0, ri * th, COLS * W, ri * th + 26], fill=(0, 0, 0))
            d.text((8, ri * th + 3), txt, fill=(255, 255, 255), font=f1)
            t2 = "slide max %.1f cm  seam %.1f cm" % (worst, seam_cm) if "seam_cm" in i else "slide max %.1f cm  seam %.1f" % (worst, i["seam_steps"])
            d.text((COLS * W - 280, ri * th + 5), t2, fill=(255, 120, 90) if bad else (150, 230, 150), font=f2)
        path = os.path.join(out_dir, "%s_clips_%d.jpg" % (prefix, pi + 1))
        q = save_small(sheet, path)
        made.append(path)
        print("SHEET", path, sheet.size, os.path.getsize(path), "q", q)
    return made


if __name__ == "__main__":
    main()
