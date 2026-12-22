"""Imports the interface's Japanese font (docs/ui.md "Fonts"):

  /Game/UI/Fonts/FF_MPLUS1p_Regular, FF_MPLUS1p_Bold    fonts/MPLUS1p-Regular.ttf, -Bold.ttf (M PLUS 1p, OFL: fonts/OFL-MPLUS1p.txt)

The game puts them together with the engine's default font into one composite font in code (Private/UI/LyudFonts.cpp):
Roboto keeps Latin, Cyrillic and Greek, M PLUS 1p takes kana, kanji, full-width forms and the signs Roboto lacks (★ ♂ ♀ ✓
▶ ◀ ↖). No hand work in the editor: the faces are made by unreal.LyudFontTools (the .ttf factory asserts in a commandlet),
with the font file held inline (about 1.8 MB each, loaded once when the first text is drawn). Without them the game draws as
it did before (the engine's fallback fonts).

Run with the editor closed, from the repository root:
  UnrealEditor-Cmd "$PWD/unreal/Lyudmilovsk/Lyudmilovsk.uproject" -run=pythonscript -script="$PWD/unreal/scripts/import_ui_fonts.py"

Safe to run again: a face already holding its font is left as it is. To replace one with a newer .ttf, delete the uasset first.
"""
import os

import unreal

eal = unreal.EditorAssetLibrary
ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
FOLDER = "/Game/UI/Fonts"
FACES = (("MPLUS1p-Regular.ttf", "FF_MPLUS1p_Regular"), ("MPLUS1p-Bold.ttf", "FF_MPLUS1p_Bold"))


def log(msg):
    unreal.log_warning("UIFONTS " + msg)


def main():
    made = 0
    for src, name in FACES:
        path = os.path.join(ROOT, "fonts", src)
        if not os.path.isfile(path):
            log("missing %s" % path)
            continue
        face = unreal.LyudFontTools.make_font_face(path, FOLDER + "/" + name)
        if face is None:
            log("could not import %s" % src)
            continue
        eal.save_loaded_asset(face, False)
        made += 1
        log("font %s (%s) from %s" % (name, face.get_class().get_name(), src))
    log("done: %d of %d faces" % (made, len(FACES)))


main()
