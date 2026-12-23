# Packaged build audit 2026-12-22 (what behaves differently outside the editor)

Read in code only: nothing was compiled, cooked or packaged. Details with file:line evidence:
[packaging_1222_files.md](packaging_1222_files.md) (files, paths, cooking, case) and
[packaging_1222_runtime.md](packaging_1222_runtime.md) (interface, text, sound, saves).

## Open, by severity
- **Blocker** B2: `network_built.json` / `railway_built.json` are made per checkout and git-ignored; without them a package logs `Transport: OFF` / `Railway: OFF`. Build them on the packaging machine first (`check_packaging.py --strict` fails without them).
- **Blocker** B3: LFS world `.bin` files and the hero's import must be present (`git lfs pull`, imports per README).
- **High** R2: Japanese text and ★♂♀✓▶ signs use the engine's default font and its fallbacks; Shipping may show Chinese-style glyphs or boxes. Plan: composite font from `fonts/MPLUS1p` under `/Game/UI/Fonts` (needs an editor import; changes text metrics).
- **High** H1: folders staged as loose files also hold `.uasset`s; check none ship twice.
- **High** H2: 108 town sounds (City, Ship, Winter, Fishing, Diary, North, Nature, Rounds) are found via the asset registry and none is in git: a package from a fresh checkout is silent there.
- **High** H3/H4: books, films, cinema materials and 49 path-loaded assets exist only after fetch/import scripts.
- **Medium** M2 forest mask per checkout; M3 string tables found by folder listing (verify on Android); M4 films by full path (not on phones; Linux has no default mp4 player).
- **Decision for Dima** R10: the package probably mutes when its window loses focus (`UnfocusedVolumeMultiplier`).
- Low items, engine keys in Development packages, Shipping cheats: see the two detail docs.

## Fixed in this PR
- Town game mode `/Game/FirstPerson/Blueprints` always cooked (it is named only in DefaultEngine.ini).
- ICU `InternationalizationPreset=All`, cultures en/ru/ja staged.
- `lyud.Language` lower-cased and trimmed (case-sensitive file systems).
- Esc during a procedure (pour, breath, sip) ends it instead of opening the pause menu.
- Library with no fetched books says so; a borrowed book with a missing text says so (`ui.books.shelf_empty`, `ui.books.none_found`, ru/en/ja).
- AirPods head-tilt row hidden when its helper cannot run.
- `import_scene01.py` tags the wake-up PlayerStart `WakeUp` (was found by editor-only label).

## Offline checks
- `tools/check_packaging.py` (1.5 s; row in run_all_suites): runtime reads vs staging, path-loaded folders vs cook list, path case vs git, writes under Content, language completeness, game mode. `--strict` on the packaging machine.
- `tools/check_editor_only.py`: editor-only APIs/includes outside `WITH_EDITOR`, PIE-only tests, engine Content file reads, engine console commands from game code. 0 problems, 17 listed exceptions.

## First packaged run (when the Mac is free)
Follow docs/packaging.md "Checklist: the first cooked Mac build" (game target compile, `RunUAT.sh BuildCookRun ... -platform=Mac -clientconfig=Development`, staged-file counts, run with `-log`). Before it run `python3 tools/check_packaging.py --strict` (0 problems wanted). Then, in this order, look at:
1. Log: `Transport: ON`, `Railway: ON`, no `Failed to find` for sounds/fonts.
2. `find "$APP" -path '*Content*' -name '*.uasset' | wc -l` → 0; `find "$APP" -path '*Engine/Content/Slate/Fonts*' -name '*.ttf'` → present.
3. Switch to Japanese (F10 → Settings → Language): menus, quest box, diary, map; look for boxes or Chinese-style kanji; ★ in the bird book, ♂♀ in the diary, ₽ on the restaurant card.
4. Esc in a talk, during a nap, on the ceiling after sleep, during a sanatorium procedure: none opens the pause menu; F10 still does.
5. Library desk on a build without fetched books: the empty-shelf line shows; cinema without films: `city.film.missing`.
6. Alt-tab away: does the sound go quiet (R10)?
