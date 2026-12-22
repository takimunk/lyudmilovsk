"""Writes the plant materials' HLSL as C++ function bodies for tools/plantsim/tint.cpp: leaf_tint.py's TINT_HLSL and
make_grass_material.py's COLOUR_HLSL (swizzles become calls or members)."""
import re
import sys


def body(path, name):
    src = open(path).read()
    code = re.search(name + r' = """(.*?)"""', src, re.S).group(1)
    code = re.sub(r"\.(rgb|xy|yzx)\b", r".\1()", code)
    code = re.sub(r"\.r\b", ".x", code)
    code = re.sub(r"\.g\b", ".y", code)
    code = re.sub(r"\.b\b", ".z", code)
    return code


scripts, out = sys.argv[1], sys.argv[2]
open(out + "/tint_hlsl.inc", "w").write(body(scripts + "/leaf_tint.py", "TINT_HLSL"))
open(out + "/grass_hlsl.inc", "w").write(body(scripts + "/make_grass_material.py", "COLOUR_HLSL"))
