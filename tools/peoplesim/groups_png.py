#!/usr/bin/env python3
"""Draws a GROUPS_DUMP file (tools/peoplesim/run.sh groups, spacing_people.h) as pictures, one per window:
python3 tools/peoplesim/groups_png.py dump.txt out_prefix [x0 y0 size] [scene]. Slots grey crosses, their spots grey dots,
standers blue (followers green, a gathering's ring orange), walkers red, each with a line the way they face."""
import math
import sys
from PIL import Image, ImageDraw


def main():
    src, out = sys.argv[1], sys.argv[2]
    win = [float(v) for v in sys.argv[3:6]] if len(sys.argv) >= 6 else None
    want = sys.argv[6] if len(sys.argv) >= 7 else None
    scenes, cur = {}, None
    for line in open(src):
        f = line.split()
        if not f:
            continue
        if f[0] == 'scene':
            cur = ' '.join(f[1:])
            scenes[cur] = {'slots': [], 'people': []}
        elif f[0] == 'slot':
            scenes[cur]['slots'].append(f)
        elif f[0] == 'person':
            scenes[cur]['people'].append(f)
    for name, sc in scenes.items():
        if want and want not in name:
            continue
        x0, y0, size = win if win else (100.0, 1150.0, 40.0)
        px = 1000
        k = px / size
        img = Image.new('RGB', (px, px), 'white')
        d = ImageDraw.Draw(img)

        def to(x, y):
            return ((x - x0) * k, px - (y - y0) * k)

        for i in range(int(size) + 1):
            d.line([(i * k, 0), (i * k, px)], fill=(235, 235, 235))
            d.line([(0, i * k), (px, i * k)], fill=(235, 235, 235))
        for f in sc['slots']:
            x, y = to(float(f[1]), float(f[2]))
            d.line([(x - 4, y), (x + 4, y)], fill=(150, 150, 150))
            d.line([(x, y - 4), (x, y + 4)], fill=(150, 150, 150))
            for st in f[6:]:
                sx, sy = st.split(',')
                a, b = to(float(sx), float(sy))
                d.ellipse([a - 2, b - 2, a + 2, b + 2], fill=(190, 190, 190))
        for f in sc['people']:
            x, y, yaw = float(f[1]), float(f[2]), float(f[3])
            pose, act, walkwith, huddle = f[4], f[6], int(f[8]), int(f[9])
            col = (220, 40, 40) if pose == 'walk' and float(f[12]) > 0.05 else (40, 90, 220)
            if walkwith >= 0:
                col = (30, 160, 60)
            elif huddle >= 0:
                col = (240, 140, 20)
            a, b = to(x, y)
            r = 0.21 * k
            d.ellipse([a - r, b - r, a + r, b + r], outline=col, width=2)
            t = math.radians(yaw)
            d.line([(a, b), (a + math.cos(t) * r * 1.8, b - math.sin(t) * r * 1.8)], fill=col, width=2)
        safe = name.replace(' ', '_')
        img.save('%s_%s.png' % (out, safe))
        print('%s_%s.png' % (out, safe), len(sc['people']))


if __name__ == '__main__':
    main()
