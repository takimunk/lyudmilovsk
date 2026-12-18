"""Joins audit_clips.py's frames into one contact sheet per clip (front row over side row, frame numbers, defects).

    python3 blender/humans/audit_sheets.py Saved/LifeAnims/audit before [--jpg-to DIR]
"""
import json
import os
import sys

from PIL import Image, ImageDraw


def main():
    out, tag = sys.argv[1], sys.argv[2]
    dst = sys.argv[sys.argv.index("--jpg-to") + 1] if "--jpg-to" in sys.argv else None
    sd = os.path.join(out, "sheets_" + tag)
    idx = json.load(open(os.path.join(sd, "_index.json")))
    rep = json.load(open(os.path.join(out, "audit_%s.json" % tag)))
    for name, files in idx.items():
        ims = {(v, j): (f, p) for v, j, f, p in files}
        w, h = Image.open(files[0][3]).size
        top = 46
        sheet = Image.new("RGB", (w * 8, h * 2 + top), "white")
        d = ImageDraw.Draw(sheet)
        msgs = "; ".join(x["msg"] for x in sorted(rep[name]["defects"], key=lambda x: -x["sev"])[:4])
        d.text((6, 4), "%s [%s] sev %.1f" % (name, tag, rep[name]["severity"]), fill="black")
        d.text((6, 20), msgs[:260], fill=(150, 0, 0))
        for r, v in enumerate(("front", "side")):
            for j in range(8):
                f, p = ims[(v, j)]
                sheet.paste(Image.open(p).convert("RGB"), (j * w, top + r * h))
                d.text((j * w + 4, top + r * h + 4), "f%d" % f, fill="black")
        p = os.path.join(sd, name + ".png")
        sheet.save(p)
        if dst:
            os.makedirs(dst, exist_ok=True)
            sheet.save(os.path.join(dst, "%s_%s.jpg" % (name, tag)), quality=85)
    print("sheets: %d" % len(idx))


if __name__ == "__main__":
    main()
