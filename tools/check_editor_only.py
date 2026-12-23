#!/usr/bin/env python3
"""Offline check: game code that behaves differently, or does not build, outside the editor.

The game has only ever run in the editor (PIE and `UnrealEditor ... -game`), where WITH_EDITOR is 1, the editor's own
fonts and content are on disk and the console takes every command. A cooked Development or Shipping build has none of
that. This walks Source/Lyudmilovsk (comments skipped, the #if nesting followed) and reports:

  editor-api   an editor-only API (GEditor, FEditorDelegates, asset tools, actor labels and folders, property metadata,
               PostEditChange..., Editor/UnrealEd includes) outside an #if WITH_EDITOR / WITH_EDITORONLY_DATA branch:
               the game target does not compile, or the call does nothing useful at run time;
  meta-text    UEnum/UField display names or tool tips: they come from metadata, which a cooked game does not have
               (the enumerator's bare name is shown instead);
  pie-only     a test of the PIE world type alone (not EWorldType::Game beside it): that branch never runs in a package;
  engine-file  a file under the engine's Content read by path (FPaths::EngineContentDir()): only Slate's own folders are
               staged, never Editor/ or SlateDebug/ (the latter is left out of Shipping);
  engine-ed    an /Engine/Editor*, /Engine/VREditor or /Engine/EditorResources asset path: not cooked into a game;
  exec         an engine console command run from game code (GEngine->Exec / ConsoleCommand) that is not one of the
               game's own lyud.* commands: cheat commands are not registered in Shipping.

Known, reviewed uses are listed in KNOWN below (file, kind, a piece of the line, why it is fine); they are printed as
"known" and do not fail the check. Anything else exits 1.

  python3 tools/check_editor_only.py           # problems and known exceptions
  python3 tools/check_editor_only.py --quiet   # problems only

docs/audits/packaging_1222_runtime.md is the audit this came from."""
import glob, os, re, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'unreal', 'Lyudmilovsk', 'Source', 'Lyudmilovsk')

EDITOR_API = [
    r'\bGEditor\b', r'\bFEditorDelegates\b', r'\bUEditor\w*(?:Library|Subsystem)\b', r'\bUUnrealEditorSubsystem\b',
    r'\bFAssetToolsModule\b', r'\bIAssetTools\b', r'\bUAssetToolsHelpers\b', r'\bFScopedTransaction\b',
    r'\bGetActorLabel\s*\(', r'\bSetActorLabel\s*\(', r'\bSetFolderPath\w*\s*\(', r'\bGetFolderPath\s*\(',
    r'\bPostEditChange(?:Chain)?Property\b', r'\bPreEditChange\b', r'\bPostEditUndo\b', r'\bPostEditMove\b',
    r'\bCanEditChange\b', r'\bPostEditImport\b',
    r'\b(?:Get|Has|Find|Set|Remove)MetaData\s*\(', r'\bGetMetaDataText\s*\(', r'\bMipGenSettings\b',
    r'\bAssetImportData\b', r'\bFKismetEditorUtilities\b', r'\bFBlueprintEditorUtils\b', r'\bUMaterialEditingLibrary\b',
    r'\bFLevelEditorModule\b', r'\bFEditorFileUtils\b', r'\bUEditorEngine\b', r'\bGUnrealEd\b',
]
EDITOR_INCLUDE = re.compile(r'#\s*include\s*[<"](?:Editor/|UnrealEd|Editor\.h|EditorFramework|AssetToolsModule|IAssetTools|'
                            r'Subsystems/Editor|EditorAssetLibrary|LevelEditor|Kismet2/|Factories/|ScopedTransaction)')
META_TEXT = [r'\bGetDisplayNameText(?:ByValue|ByIndex)?\s*\(', r'\bGetToolTipText(?:ByIndex)?\s*\(',
             r'\bGetDisplayValueAsText\s*\(']
PIE_ONLY = re.compile(r'EWorldType::PIE|GIsPlayInEditorWorld|\bIsPlayInEditor\s*\(|bIsPlayInEditorViewport')
ENGINE_FILE = re.compile(r'EngineContentDir\s*\(\s*\)')
ENGINE_ED = re.compile(r'"/Engine/(?:Editor\w*|VREditor|EditorResources|EditorLandscapeResources|Tutorial)/')
EXEC = re.compile(r'(?:GEngine\s*->\s*Exec|->\s*ConsoleCommand|ExecuteConsoleCommand)\s*\(')

# (file relative to Source/Lyudmilovsk, kind, a piece of the line, why it is fine)
KNOWN = [
    ('Private/LyudGameMenu.cpp', 'pie-only', 'bEsc && World->WorldType == EWorldType::PIE',
     'in the editor Esc stops PIE, so there the menu opens with F10; a package takes Esc (the preprocessor then leaves Esc to '
     'the pages, the bed and a procedure that read it themselves)'),
    ('Private/LyudGameMenu.cpp', 'pie-only', "Key == EKeys::Escape && (It->IsOSMenuOpen() || World->WorldType == EWorldType::PIE)",
     'at a lab terminal Esc stops PIE in the editor (Tab gets up there); in a package Esc, B and Back get up'),
    ('Private/UI/LyudGraphics.cpp', 'pie-only', 'bWorldIsPIE = World && World->WorldType == EWorldType::PIE',
     'PIE keeps the editor\'s own scalability: a package always takes the player\'s stored levels'),
    ('Private/Restaurant/SLyudRestMenu.cpp', 'engine-file', 'Slate/Fonts/Roboto-Medium.ttf',
     'Engine/Content/Slate is staged with every Slate game (FCoreStyle reads its Roboto faces from there); verify ₽ on the '
     'menu card in the first package'),
    ('Private/UI/LyudDiaryStyle.cpp', 'engine-file', 'Slate/Fonts/Roboto-Regular.ttf',
     'Engine/Content/Slate is staged with every Slate game; only the Vietnamese letters of a few names use it'),
    ('Private/HeroCharacter.cpp', 'exec', 'r.SetNearClipPlane',
     'the near plane 4 cm over the ini\'s 5: if the command is a cheat (absent in Shipping) the plane stays at 5 cm; '
     'verify in a Shipping run (docs/audits/packaging_1222_runtime.md R12)'),
    ('Private/Doors/LyudDoorTest.cpp', 'exec', 'HighResShot', 'a door test run from the console (dev only)'),
    ('Private/Dev/LyudDevQA.cpp', 'exec', '"quit"', 'dev QA command'),
    ('Private/Dev/LyudDevQA.cpp', 'exec', '"shot showui"', 'dev QA command'),
    ('Private/Birds/BirdFlightSubsystem.cpp', 'exec', '"quit"', 'a scripted flight test'),
    ('Private/Bench/LyudBenchmark.cpp', 'exec', '*Cmd', 'the benchmark\'s own script (-LyudBench), engine stat commands'),
    ('Private/Dev/LyudDev.cpp', 'exec', '', 'dev actions: whatever a dev action names (dev mode only)'),
    ('Private/Dev/LyudDevPanel.cpp', 'exec', '', 'the F7 panel\'s console line (dev mode only)'),
    ('Private/BirdTame.cpp', 'exec', 'GEngine->Exec(T.World.Get(), Cmd)', 'a scripted taming test (lyud.* commands)'),
    ('Private/Dev/LyudInteractRun.cpp', 'exec', 'GEngine->Exec(World, *Cmd',
     'the engine runs of the Mac lists (lyud.Run.Interact, not in Shipping): the list\'s own setup, prep and query lines'),
]


def strip_comments(text):
    """Comments and string contents blanked (same length and line breaks); returns (code, code_with_strings)."""
    out, keep = [], []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith('//', i):
            j = text.find('\n', i)
            j = n if j < 0 else j
            out.append(' ' * (j - i)); keep.append(' ' * (j - i)); i = j
        elif text.startswith('/*', i):
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            blank = re.sub(r'[^\n]', ' ', text[i:j])
            out.append(blank); keep.append(blank); i = j
        elif c == '"' or (c == "'" and not (i > 0 and (text[i - 1].isalnum()))):
            q = c
            j = i + 1
            while j < n and text[j] != q and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            j = min(j + 1, n)
            out.append(q + ' ' * (j - i - 2) + q if j - i >= 2 else text[i:j]); keep.append(text[i:j]); i = j
        else:
            out.append(c); keep.append(c); i += 1
    return ''.join(out), ''.join(keep)


def editor_cond(cond):
    """+1: the branch only exists with editor data; -1: only without; 0: either."""
    c = cond.strip()
    m = re.fullmatch(r'\(?\s*(!?)\s*(?:defined\s*\(?\s*)?(WITH_EDITOR(?:ONLY_DATA)?)\s*\)?\s*\)?', c)
    if m:
        return -1 if m.group(1) else 1
    if '||' not in c:
        if re.search(r'(?<![!\w])(?:defined\s*\(\s*)?WITH_EDITOR(?:ONLY_DATA)?\b', c) and not re.search(r'!\s*(?:defined\s*\(\s*)?WITH_EDITOR', c):
            return 1     # WITH_EDITOR && something
    return 0


def guarded_lines(code):
    """For each line (1-based): True when it sits in a branch that exists only in an editor build."""
    lines = code.split('\n')
    flags = [False] * (len(lines) + 2)
    stack = []      # per #if: [this branch's sense, list of senses seen]
    for no, line in enumerate(lines, 1):
        s = line.strip()
        m = re.match(r'#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)', s)
        if m:
            kind, rest = m.group(1), m.group(2)
            if kind in ('if', 'ifdef', 'ifndef'):
                sense = editor_cond(rest if kind != 'ifndef' else '!' + rest.strip())
                stack.append([sense, [sense]])
            elif kind == 'elif' and stack:
                sense = editor_cond(rest)
                if any(x == 1 for x in stack[-1][1]) and sense == 0:
                    sense = 0
                stack[-1][0] = sense
                stack[-1][1].append(sense)
            elif kind == 'else' and stack:
                prev = stack[-1][1]
                stack[-1][0] = 1 if prev == [-1] else (-1 if prev == [1] else 0)
            elif kind == 'endif' and stack:
                stack.pop()
        flags[no] = any(e[0] == 1 for e in stack)
    return flags


def known(rel, kind, line):
    for f, k, piece, why in KNOWN:
        if f == rel and k == kind and piece in line:
            return why
    return None


def main():
    quiet = '--quiet' in sys.argv
    problems, seen_known = [], []
    files = sorted(glob.glob(os.path.join(ROOT, '**', '*.cpp'), recursive=True) + glob.glob(os.path.join(ROOT, '**', '*.h'), recursive=True))
    api = [re.compile(p) for p in EDITOR_API]
    meta = [re.compile(p) for p in META_TEXT]
    for path in files:
        rel = os.path.relpath(path, ROOT).replace(os.sep, '/')
        raw = open(path, encoding='utf-8', errors='replace').read()
        code, code_str = strip_comments(raw)
        flags = guarded_lines(code)
        code_lines, str_lines, raw_lines = code.split('\n'), code_str.split('\n'), raw.split('\n')
        for no, (cl, sl) in enumerate(zip(code_lines, str_lines), 1):
            hits = []
            if not flags[no]:
                if any(p.search(cl) for p in api) or EDITOR_INCLUDE.search(sl):
                    hits.append('editor-api')
                if any(p.search(cl) for p in meta):
                    hits.append('meta-text')
            if PIE_ONLY.search(cl) and 'EWorldType::Game' not in cl:
                hits.append('pie-only')
            if ENGINE_FILE.search(cl):
                hits.append('engine-file')
            if ENGINE_ED.search(sl):
                hits.append('engine-ed')
            if EXEC.search(cl) and not re.search(r'TEXT\(\s*"lyud\.', sl):
                hits.append('exec')
            for kind in hits:
                # a path or command may sit on the next line or two of the same call
                ctx = ' '.join(str_lines[no - 1:no + 2])
                why = known(rel, kind, ctx)
                where = '%s:%d' % (rel, no)
                text = raw_lines[no - 1].strip()[:150]
                if why:
                    seen_known.append((where, kind, text, why))
                else:
                    problems.append((where, kind, text))
    if not quiet:
        for where, kind, text, why in seen_known:
            print('known    %-11s %s\n           %s\n           (%s)' % (kind, where, text, why))
    for where, kind, text in problems:
        print('PROBLEM  %-11s %s\n           %s' % (kind, where, text))
    print('%d files, %d problems, %d known exceptions' % (len(files), len(problems), len(seen_known)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
