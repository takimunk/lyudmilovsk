"""Runs a Blender script with the pip bpy module (no Blender app, no GPU): renders go to Cycles on the CPU.
    python3 tools/birds/bpy_run.py blender/birds/build_bird.py -- Rook --no-export --anim-check   (BB_SAMPLES=12)
"""
import sys, runpy, os
script = sys.argv[1]
sys.argv = [script] + sys.argv[2:]
sys.path.insert(0, os.path.dirname(os.path.abspath(script)))
import bird_common as C
def set_engine(scene, prefer=None):
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = int(os.environ.get("BB_SAMPLES", 12))
    scene.cycles.use_denoising = True
    try: scene.cycles.denoiser = "OPENIMAGEDENOISE"
    except Exception: pass
    scene.cycles.max_bounces = 3
    scene.render.threads_mode = "FIXED"; scene.render.threads = 4
    return "CYCLES"
C.set_engine = set_engine
runpy.run_path(script, run_name="__main__")
