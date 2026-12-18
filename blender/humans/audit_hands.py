"""Close-ups of both hands at 4 moments of each clip (front and outside views): the fingers' look by eye.

    Blender -b -P blender/humans/audit_hands.py -- --glb Saved/LifeAnims/life_anims.glb --out DIR --only Talk,Eat
Then: python3 blender/humans/audit_hands.py --join DIR (system python, PIL).
"""
import math
import os
import sys


def render(argv):
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import audit_clips as A
    import bpy
    import json

    def opt(k, d=None):
        return argv[argv.index(k) + 1] if k in argv else d
    cfg = json.load(open(os.path.join(A.HERE, "clips.json")))
    arm, body, _, acts = A.load(A.resolve(cfg["target"]), A.resolve(opt("--glb", "Saved/LifeAnims/life_anims.glb")))
    out = opt("--out")
    os.makedirs(out, exist_ok=True)
    only = opt("--only").split(",")
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"
    sc.display.shading.light = "STUDIO"
    sc.render.resolution_x = sc.render.resolution_y = 300
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = 0.32
    for nm in only:
        act = acts[nm]
        A.set_action(arm, act)
        n = A.frame_count(act)
        for j in range(4):
            f = 1 + int((n - 1) * j / 4)
            sc.frame_set(f)
            bpy.context.view_layer.update()
            J = A.joints(arm)
            for s in "lr":
                h = (J["hand_" + s].translation + J["middle_02_" + s].translation) * 0.5
                for v, yaw in (("f", 0.0), ("o", 90.0 if s == "l" else -90.0)):
                    y = math.radians(yaw)
                    cam.location = (h.x + 2 * math.sin(y), h.y - 2 * math.cos(y), h.z)
                    cam.rotation_euler = (math.radians(90), 0, y)
                    sc.render.filepath = os.path.join(out, "%s__%d_%d_%s%s.png" % (nm, j, f, s, v))
                    bpy.ops.render.render(write_still=True)


def join(d):
    from PIL import Image, ImageDraw
    files = sorted(f for f in os.listdir(d) if f.endswith(".png") and "__" in f)
    clips = sorted({f.split("__")[0] for f in files})
    for c in clips:
        fs = sorted(f for f in files if f.startswith(c + "__"))
        sheet = Image.new("RGB", (300 * 4, 300 * 4 + 20), "white")
        dr = ImageDraw.Draw(sheet)
        dr.text((4, 4), c + "  (columns: L front, L outside, R front, R outside; rows: moments)", fill="black")
        for f in fs:
            j, fr, sv = f[len(c) + 2:-4].split("_")
            col = {"lf": 0, "lo": 1, "rf": 2, "ro": 3}[sv]
            im = Image.open(os.path.join(d, f)).convert("RGB")
            sheet.paste(im, (col * 300, 20 + int(j) * 300))
            dr.text((col * 300 + 4, 24 + int(j) * 300), "f" + fr, fill="yellow")
        sheet.save(os.path.join(d, c + "_hands.jpg"), quality=85)
        for f in fs:
            os.remove(os.path.join(d, f))


if __name__ == "__main__":
    if "--join" in sys.argv:
        join(sys.argv[sys.argv.index("--join") + 1])
    else:
        render(sys.argv[sys.argv.index("--") + 1:])
